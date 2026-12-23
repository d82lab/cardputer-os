// D82 Air - Oszcilloszkóp a Grove-aljzaton (G1 / G2, 0–3,3 V!)
// FIGYELEM: a bemenetre csak 0–3,3 V közötti jel mehet. Nagyobb feszültséghez osztó/mérőfej kell.
// (c) 2026 Dudik László / .D82lab
#pragma once
#include "core.h"

struct ScopeApp : App {
  static const int NS = 200;          // minta / képernyő (200 px széles rács)
  uint16_t smp[NS * 2];               // 2x hossz: a trigger miatt
  uint16_t disp[NS];
  int nDisp = 0;
  int pin = 1;                         // GPIO1 = G1, GPIO2 = G2
  int tbIdx = 3;                       // időalap
  // minta-időköz mikroszekundumban (1 osztás = 25 minta)
  const uint32_t TB_US[11] = {20, 40, 80, 200, 400, 800, 2000, 4000, 8000, 20000, 40000};
  int trigMv = 1650;
  bool trigAuto = true, hold = false, rising = true;
  float vmin = 0, vmax = 0, vavg = 0, freq = 0;
  uint32_t lastRoll = 0; int rollPos = 0;
  int vScale = 3300;                   // függőleges tartomány mV (teljes magasság)
  const char* title() override { return "Oszcilloszkóp"; }
  bool keepAwake() override { return true; }
  void enter() override {
    analogReadResolution(12);
    analogSetPinAttenuation(1, ADC_11db);
    analogSetPinAttenuation(2, ADC_11db);
    pinMode(pin, INPUT);
  }
  static int mv(uint16_t raw) { return raw * 3150 / 4095; }
  bool roll() { return TB_US[tbIdx] >= 2000; }

  void capture() {
    uint32_t dt = TB_US[tbIdx];
    int n = NS * 2;
    uint32_t t0 = micros();
    for (int i = 0; i < n; i++) {
      smp[i] = analogRead(pin);
      uint32_t target = t0 + (uint32_t)(i + 1) * dt;
      while ((int32_t)(micros() - target) < 0) {}
    }
    // trigger keresés az első felében
    int trigRaw = trigMv * 4095 / 3150, start = -1;
    for (int i = 1; i < NS; i++) {
      bool hit = rising ? (smp[i - 1] < trigRaw && smp[i] >= trigRaw) : (smp[i - 1] > trigRaw && smp[i] <= trigRaw);
      if (hit) { start = i; break; }
    }
    if (start < 0) { if (!trigAuto) return; start = 0; }
    memcpy(disp, smp + start, NS * 2);
    nDisp = NS;
    analyze(dt);
  }
  void analyze(uint32_t dt) {
    int mn = 4095, mx = 0; uint32_t sum = 0;
    for (int i = 0; i < nDisp; i++) { mn = std::min(mn, (int)disp[i]); mx = std::max(mx, (int)disp[i]); sum += disp[i]; }
    vmin = mv(mn); vmax = mv(mx); vavg = nDisp ? mv(sum / nDisp) : 0;
    // frekvencia: középszint-átmenetek
    int mid = (mn + mx) / 2, hyst = std::max(20, (mx - mn) / 10);
    int first = -1, last = -1, cnt = 0; bool hi = disp[0] > mid;
    for (int i = 1; i < nDisp; i++) {
      if (!hi && disp[i] > mid + hyst) { hi = true; if (first < 0) first = i; else { last = i; cnt++; } }
      else if (hi && disp[i] < mid - hyst) hi = false;
    }
    freq = (cnt > 0 && mx - mn > 60) ? cnt * 1e6f / ((last - first) * (float)dt) : 0;
  }
  void update() override {
    if (hold) return;
    if (roll()) {
      if (micros() - lastRoll >= TB_US[tbIdx]) {
        lastRoll = micros();
        if (nDisp < NS) disp[nDisp++] = analogRead(pin);
        else { memmove(disp, disp + 1, (NS - 1) * 2); disp[NS - 1] = analogRead(pin); }
        if (++rollPos % 10 == 0) analyze(TB_US[tbIdx]);
      }
    } else capture();
  }
  bool onKey(const Key& k) override {
    if (k.esc) return false;
    if (k.left && tbIdx > 0) { tbIdx--; nDisp = 0; }
    if (k.right && tbIdx < 10) { tbIdx++; nDisp = 0; }
    if (k.up) trigMv = std::min(3150, trigMv + 100);
    if (k.down) trigMv = std::max(0, trigMv - 100);
    if (k.ch == ' ') hold = !hold;
    if (k.ch == 'c') { pin = pin == 1 ? 2 : 1; pinMode(pin, INPUT); nDisp = 0; }
    if (k.ch == 'a') trigAuto = !trigAuto;
    if (k.ch == 'e') rising = !rising;
    if (k.ch == 'v') vScale = vScale == 3300 ? 1100 : (vScale == 1100 ? 550 : 3300);
    return true;
  }
  static String fmtUs(uint32_t us) {
    char b[16];
    if (us < 1000) snprintf(b, sizeof(b), "%u µs", (unsigned)us); else snprintf(b, sizeof(b), "%u ms", (unsigned)(us / 1000));
    return b;
  }
  void draw() override {
    cv.fillScreen(rgb(2, 8, 6));
    const int gx = 2, gy = 2, gw = 200, gh = 116;
    // rács 8 x 4
    for (int i = 0; i <= 8; i++) for (int y = gy; y <= gy + gh; y += 3) cv.drawPixel(gx + i * 25, y, rgb(20, 60, 40));
    for (int j = 0; j <= 4; j++) for (int x = gx; x <= gx + gw; x += 3) cv.drawPixel(x, gy + j * gh / 4, rgb(20, 60, 40));
    cv.drawRect(gx, gy, gw + 1, gh + 1, rgb(30, 90, 60));
    // trigger szint
    int ty = gy + gh - trigMv * gh / vScale;
    if (ty >= gy && ty <= gy + gh) for (int x = gx; x < gx + gw; x += 6) cv.drawFastHLine(x, ty, 3, C::ACC2);
    // jel (foszfor-hatás: vastag + halvány kör)
    int px = -1, py = 0;
    for (int i = 0; i < nDisp; i++) {
      int y = gy + gh - mv(disp[i]) * gh / vScale;
      y = constrain(y, gy, gy + gh);
      int x = gx + i * gw / NS;
      if (px >= 0) { cv.drawLine(px, py + 1, x, y + 1, rgb(0, 90, 40)); cv.drawLine(px, py, x, y, rgb(60, 255, 140)); }
      px = x; py = y;
    }
    // jobb panel
    char b[32];
    int x = 206;
    txt(pin == 1 ? "G1" : "G2", x, 2, C::ACC, &fonts::FreeSansBold9pt7b);
    if (hold) txt("ÁLL", 236, 4, C::BAD, &fonts::efontJA_10, lgfx::textdatum_t::top_right);
    snprintf(b, sizeof(b), "%.2fV", (vmax - vmin) / 1000); txt("Vpp", x, 22, C::DIM, &fonts::efontJA_10); txt(b, x, 32, C::TEXT, &fonts::efontJA_10);
    snprintf(b, sizeof(b), "%.2fV", vmax / 1000); txt("max", x, 44, C::DIM, &fonts::efontJA_10); txt(b, x, 54, C::TEXT, &fonts::efontJA_10);
    snprintf(b, sizeof(b), "%.2fV", vavg / 1000); txt("átl", x, 66, C::DIM, &fonts::efontJA_10); txt(b, x, 76, C::TEXT, &fonts::efontJA_10);
    if (freq >= 1000) snprintf(b, sizeof(b), "%.2fk", freq / 1000); else if (freq > 0) snprintf(b, sizeof(b), "%.1f", freq); else snprintf(b, sizeof(b), "—");
    txt("Hz", x, 88, C::DIM, &fonts::efontJA_10); txt(b, x, 98, C::OK, &fonts::efontJA_10);
    // alsó sor
    cv.fillRect(0, HINT_Y, SCR_W, SCR_H - HINT_Y, C::PANEL);
    snprintf(b, sizeof(b), "%s/oszt", fmtUs(TB_US[tbIdx] * 25).c_str());
    txt(b, 4, HINT_Y + 1, C::TEXT, &fonts::efontJA_10);
    snprintf(b, sizeof(b), "%.1fV/oszt", vScale / 4000.0f);
    txt(b, 74, HINT_Y + 1, C::TEXT, &fonts::efontJA_10);
    snprintf(b, sizeof(b), "trig %s %.1fV %s", rising ? "↑" : "↓", trigMv / 1000.0f, trigAuto ? "auto" : "norm");
    txt(b, 236, HINT_Y + 1, C::ACC2, &fonts::efontJA_10, lgfx::textdatum_t::top_right);
  }
};
