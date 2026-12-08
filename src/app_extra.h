// D82 Air - Spektrum (mikrofon), Vízmérték (IMU), Mátrix (látvány)
#pragma once
#include "core.h"

// ------------------------------------------------------------ Spektrum
// Mikrofon -> FFT -> 24 savos, csúcsjelzős spektrum. Az ADV-n a mikrofon és a
// hangszóró egy kodeket használ, ezért amíg ez fut, a hangszóró szünetel.
struct SpectrumApp : App {
  enum { N = 256, BANDS = 24, RATE = 16000 };
  int16_t buf[3][N];
  int bi = 0;
  float re[N], im[N];
  float level[BANDS] = {0}, peak[BANDS] = {0};
  uint32_t peakT[BANDS] = {0};
  float db = 0;
  bool ok = false, waterfall = false;
  uint16_t wf[BANDS][40];   // vizeses nezet: 40 oszlop tortenet
  int wfPos = 0;
  const char* title() override { return "Spektrum"; }
  bool keepAwake() override { return true; }

  void enter() override {
    M5.Speaker.end();
    ok = M5.Mic.begin();
    memset(buf, 0, sizeof(buf));
    memset(wf, 0, sizeof(wf));
  }
  void leave() override {
    M5.Mic.end();
    M5.Speaker.begin();
    applyVolume();
  }
  static void fft(float* r, float* i, int n) {
    for (int j = 1, k = 0; j < n; j++) {
      int bit = n >> 1;
      for (; k & bit; bit >>= 1) k ^= bit;
      k ^= bit;
      if (j < k) { std::swap(r[j], r[k]); std::swap(i[j], i[k]); }
    }
    for (int len = 2; len <= n; len <<= 1) {
      float ang = -2 * PI / len, wr = cosf(ang), wi = sinf(ang);
      for (int s = 0; s < n; s += len) {
        float cr = 1, ci = 0;
        for (int j = 0; j < len / 2; j++) {
          float ur = r[s + j], ui = i[s + j];
          float vr = r[s + j + len / 2] * cr - i[s + j + len / 2] * ci;
          float vi = r[s + j + len / 2] * ci + i[s + j + len / 2] * cr;
          r[s + j] = ur + vr; i[s + j] = ui + vi;
          r[s + j + len / 2] = ur - vr; i[s + j + len / 2] = ui - vi;
          float nr = cr * wr - ci * wi; ci = cr * wi + ci * wr; cr = nr;
        }
      }
    }
  }
  void update() override {
    if (!ok) return;
    if (!M5.Mic.record(buf[bi], N, RATE)) return;
    int done = (bi + 1) % 3;   // a legregebbi, mar kesz puffer
    bi = (bi + 1) % 3;
    double sum = 0;
    for (int j = 0; j < N; j++) {
      float w = 0.5f - 0.5f * cosf(2 * PI * j / (N - 1));   // Hann-ablak
      re[j] = buf[done][j] * w; im[j] = 0;
      sum += (double)buf[done][j] * buf[done][j];
    }
    float rms = sqrt(sum / N);
    db = 20 * log10f(rms + 1);
    fft(re, im, N);
    // logaritmikus savok 2..127 bin kozott
    for (int b = 0; b < BANDS; b++) {
      int a = (int)(2 * powf(127.0f / 2, (float)b / BANDS));
      int e = (int)(2 * powf(127.0f / 2, (float)(b + 1) / BANDS));
      if (e <= a) e = a + 1;
      float m = 0;
      for (int k = a; k < e && k < N / 2; k++) m = std::max(m, sqrtf(re[k] * re[k] + im[k] * im[k]));
      float v = constrain((20 * log10f(m + 1) - 40) / 50.0f, 0.0f, 1.0f);
      level[b] = v > level[b] ? v : level[b] * 0.85f + v * 0.15f;
      if (level[b] >= peak[b]) { peak[b] = level[b]; peakT[b] = millis(); }
      else if (millis() - peakT[b] > 400) peak[b] = std::max(0.0f, peak[b] - 0.02f);
      wf[b][wfPos] = (uint16_t)(level[b] * 255);
    }
    wfPos = (wfPos + 1) % 40;
  }
  bool onKey(const Key& k) override {
    if (k.esc) return false;
    if (k.tab || k.ch == ' ') waterfall = !waterfall;
    return true;
  }
  static uint16_t heat(float v) {   // cian -> feher -> narancs
    v = constrain(v, 0.0f, 1.0f);
    if (v < 0.5f) { float t = v * 2; return rgb(0, 60 + 136 * t, 120 + 135 * t); }
    float t = (v - 0.5f) * 2;
    return rgb(255 * t, 196 - 58 * t, 255 - 219 * t);
  }
  void draw() override {
    cv.fillScreen(C::BG0);
    char t[40];
    snprintf(t, sizeof(t), "Spektrum   %d dB", (int)db);
    drawStatus(t);
    if (!ok) {
      txt("A mikrofon nem indult el", SCR_W / 2, 56, C::BAD, F_UI, lgfx::textdatum_t::top_center);
      drawHint("esc vissza");
      return;
    }
    const int x0 = 4, y0 = BAR_H + 4, h = HINT_Y - y0 - 4, bw = 9;
    if (!waterfall) {
      for (int i = 1; i < 5; i++) cv.drawFastHLine(0, y0 + h * i / 5, SCR_W, rgb(14, 24, 40));
      for (int b = 0; b < BANDS; b++) {
        int x = x0 + b * (bw + 1);
        int lh = (int)(level[b] * h);
        for (int y = 0; y < lh; y += 3)   // LED-szegmensek
          cv.fillRect(x, y0 + h - y - 2, bw, 2, heat((float)y / h));
        int py = y0 + h - (int)(peak[b] * h) - 2;
        cv.fillRect(x, py, bw, 2, C::TEXT);
      }
    } else {
      const int cw = 6;   // 40 oszlop * 6 px = 240
      for (int c = 0; c < 40; c++) {
        int col = (wfPos + c) % 40;
        for (int b = 0; b < BANDS; b++)
          cv.fillRect(c * cw, y0 + h - (b + 1) * h / BANDS, cw, h / BANDS + 1, heat(wf[b][col] / 255.0f));
      }
    }
    drawHint(waterfall ? "space oszlopok   esc vissza" : "space vízesés nézet   esc vissza");
  }
};

// ------------------------------------------------------------ Vizmertek (IMU)
struct LevelApp : App {
  float ax = 0, ay = 0, az = 1, ox = 0, oy = 0;
  bool ok = false;
  const char* title() override { return "Vízmérték"; }
  bool keepAwake() override { return true; }
  void enter() override {
    ok = M5.Imu.isEnabled();
    ox = prefs.getFloat("lx", 0); oy = prefs.getFloat("ly", 0);
  }
  void update() override {
    if (!ok) return;
    float x, y, z;
    if (M5.Imu.getAccel(&x, &y, &z)) {
      ax = ax * 0.8f + x * 0.2f; ay = ay * 0.8f + y * 0.2f; az = az * 0.8f + z * 0.2f;
    }
  }
  float angX() { return atan2f(ax, sqrtf(ay * ay + az * az)) * 180 / PI - ox; }
  float angY() { return atan2f(ay, sqrtf(ax * ax + az * az)) * 180 / PI - oy; }
  bool onKey(const Key& k) override {
    if (k.esc) return false;
    if (k.enter) {   // aktualis helyzet = vizszintes
      ox += angX(); oy += angY();
      prefs.putFloat("lx", ox); prefs.putFloat("ly", oy);
      toast("Nullázva");
    }
    if (k.del) { ox = oy = 0; prefs.putFloat("lx", 0); prefs.putFloat("ly", 0); toast("Gyári nulla"); }
    return true;
  }
  void draw() override {
    drawBg();
    drawStatus("Vízmérték");
    if (!ok) {
      txt("Nincs mozgásérzékelő (IMU)", SCR_W / 2, 50, C::BAD, F_UI, lgfx::textdatum_t::top_center);
      txt("Ez a funkció a Cardputer ADV-n működik.", SCR_W / 2, 68, C::DIM, F_UI, lgfx::textdatum_t::top_center);
      drawHint("esc vissza");
      return;
    }
    float x = angX(), y = angY();
    bool lvl = fabsf(x) < 1 && fabsf(y) < 1;
    const int cx = 68, cy = 68, R = 46;
    cv.fillCircle(cx, cy, R, C::BG0);
    cv.drawCircle(cx, cy, R, C::LINE);
    cv.drawCircle(cx, cy, R / 2, C::LINE);
    cv.drawCircle(cx, cy, 8, lvl ? C::OK : C::LINE);
    cv.drawFastHLine(cx - R, cy, 2 * R, C::LINE);
    cv.drawFastVLine(cx, cy - R, 2 * R, C::LINE);
    float bx = constrain(-x / 30.0f, -1.0f, 1.0f) * (R - 8), by = constrain(y / 30.0f, -1.0f, 1.0f) * (R - 8);
    uint16_t bc = lvl ? C::OK : C::ACC;
    cv.fillCircle(cx + bx, cy + by, 7, bc);
    cv.fillCircle(cx + bx - 2, cy + by - 2, 2, C::TEXT);
    char b[24];
    snprintf(b, sizeof(b), "X %+.1f°", x);
    txt(b, 128, 30, C::TEXT, &fonts::FreeSansBold12pt7b);
    snprintf(b, sizeof(b), "Y %+.1f°", y);
    txt(b, 128, 58, C::TEXT, &fonts::FreeSansBold12pt7b);
    txt(lvl ? "VÍZSZINTES" : "dönts...", 128, 90, lvl ? C::OK : C::DIM, &fonts::efontJA_12_b);
    drawHint("enter nulláz   del gyári nulla   esc");
  }
};

// ------------------------------------------------------------ Matrix (latvany)
struct MatrixApp : App {
  enum { COLS = 40, ROWS = 17 };
  int16_t head[COLS];
  uint8_t speed[COLS], tick[COLS];
  char glyph[COLS][ROWS];
  const char* title() override { return "Mátrix"; }
  bool keepAwake() override { return true; }
  static char rnd() { static const char G[] = "0123456789ABCDEF.D82<>/*+=#$%&@"; return G[random(sizeof(G) - 1)]; }
  void enter() override {
    for (int c = 0; c < COLS; c++) {
      head[c] = -random(ROWS * 2); speed[c] = 1 + random(3); tick[c] = 0;
      for (int r = 0; r < ROWS; r++) glyph[c][r] = rnd();
    }
  }
  void update() override {
    static uint32_t last = 0;
    if (millis() - last < 45) return;
    last = millis();
    for (int c = 0; c < COLS; c++) {
      if (++tick[c] < speed[c]) continue;
      tick[c] = 0;
      head[c]++;
      if (head[c] >= 0 && head[c] < ROWS) glyph[c][head[c]] = rnd();
      if (head[c] > ROWS + 12) { head[c] = -random(ROWS); speed[c] = 1 + random(3); }
      if (random(10) == 0) glyph[c][random(ROWS)] = rnd();
    }
  }
  bool onKey(const Key& k) override { return !(k.esc || k.enter); }
  void draw() override {
    cv.fillScreen(C::BLACK);
    cv.setFont(&fonts::Font0);
    cv.setTextDatum(lgfx::textdatum_t::top_left);
    char s[2] = {0, 0};
    for (int c = 0; c < COLS; c++) {
      for (int r = 0; r < ROWS; r++) {
        int d = head[c] - r;
        if (d < 0 || d > 12) continue;
        uint16_t col = d == 0 ? C::TEXT : rgb(0, 200 - d * 15, 255 - d * 17);
        s[0] = glyph[c][r];
        cv.setTextColor(col);
        cv.drawString(s, c * 6, r * 8);
      }
    }
    // kozepen a logo
    cv.fillRoundRect(70, 50, 100, 34, 8, C::BLACK);
    cv.drawRoundRect(70, 50, 100, 34, 8, C::ACC);
    txt(".D82 AIR", SCR_W / 2, 67, C::ACC, &fonts::FreeSansBold12pt7b, lgfx::textdatum_t::middle_center);
  }
};
