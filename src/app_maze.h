// D82 Air - Labirintus 3D: döntéssel irányított golyós labirintus (IMU), 30 pálya + végtelen mód
// (c) 2026 Dudik László / .D82lab
#pragma once
#include "core.h"

struct MazeApp : App {
  enum Scr { MENU, LEVELS, SETT, PLAY, PAUSE, DONE, CALIB, WIPE };
  Scr scr = MENU;
  int msel = 0, lsel = 0, ssel = 0, psel = 0;
  // pálya
  static const int MW = 12, MH = 6;
  uint8_t walls[MH][MW];      // bit0 = fel, bit1 = jobb, bit2 = le, bit3 = bal
  int W = 6, H = 3, level = 1;
  bool endless = false, dark = false;
  int cw = 20, ox = 0, oy = 15;
  struct Hole { int cx, cy; } holes[12]; int nHoles = 0;
  int gx = 0, gy = 0;
  // golyó
  float bx, by, vx, vy, br;
  uint32_t t0 = 0, tEnd = 0, fallT = 0;
  bool newRec = false; int stars = 0;
  // IMU + kalibráció
  bool imu = false;
  float sens = 1.0f;
  float n0[3] = {0, 0, 1}, rx[3] = {1, 0, 0}, ry[3] = {0, 1, 0};
  float ac[3] = {0, 0, 1};
  int calStep = 0;
  uint32_t lastUs = 0;
  bool kL = false, kR = false, kU = false, kD = false;
  uint32_t keyT = 0;
  int unlocked = 1;

  const char* title() override { return "Labirintus 3D"; }
  bool keepAwake() override { return scr == PLAY || scr == CALIB; }

  void loadCal() {
    sens = prefs.getFloat("mz_se", 1.0f);
    unlocked = prefs.getInt("mz_un", 1);
    if (prefs.getBool("mz_ca", false)) {
      prefs.getBytes("mz_n0", n0, sizeof(n0));
      prefs.getBytes("mz_rx", rx, sizeof(rx));
      prefs.getBytes("mz_ry", ry, sizeof(ry));
    }
  }
  void enter() override { imu = M5.Imu.isEnabled(); loadCal(); scr = MENU; msel = 0; }

  // ---------------------------------------------------------------- pálya-generálás
  uint32_t seed;
  uint32_t rnd() { seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5; return seed; }
  void gen(int lv, bool endl) {
    level = lv; endless = endl;
    seed = endl ? (esp_random() | 1) : (lv * 2654435761u + 12345);
    int sz = endl ? 12 : std::min(12, 5 + lv / 3);
    W = sz; H = std::min(6, 3 + (endl ? 3 : lv / 5));
    dark = !endl && lv % 5 == 0;
    cw = std::min(240 / W, 120 / H);
    ox = (240 - W * cw) / 2; oy = 15 + (120 - H * cw) / 2;
    for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) walls[y][x] = 15;
    // mélységi bejárás
    static uint8_t vis[MH][MW]; memset(vis, 0, sizeof(vis));
    int stx[MW * MH], sty[MW * MH], sp = 0;
    stx[sp] = 0; sty[sp] = 0; sp++; vis[0][0] = 1;
    const int DX[4] = {0, 1, 0, -1}, DY[4] = {-1, 0, 1, 0};
    while (sp) {
      int x = stx[sp - 1], y = sty[sp - 1];
      int opts[4], no = 0;
      for (int d = 0; d < 4; d++) { int nx = x + DX[d], ny = y + DY[d]; if (nx >= 0 && ny >= 0 && nx < W && ny < H && !vis[ny][nx]) opts[no++] = d; }
      if (!no) { sp--; continue; }
      int d = opts[rnd() % no];
      int nx = x + DX[d], ny = y + DY[d];
      walls[y][x] &= ~(1 << d); walls[ny][nx] &= ~(1 << ((d + 2) % 4));
      vis[ny][nx] = 1; stx[sp] = nx; sty[sp] = ny; sp++;
    }
    // néhány extra átjáró (több útvonal)
    for (int i = 0; i < W * H / 8; i++) {
      int x = rnd() % (W - 1), y = rnd() % H;
      walls[y][x] &= ~2; walls[y][x + 1] &= ~8;
    }
    gx = W - 1; gy = H - 1;
    // csapdák (lyukak) zsákutcákban
    nHoles = 0;
    int want = endl ? 6 : std::min(10, lv / 2);
    for (int tries = 0; tries < 200 && nHoles < want; tries++) {
      int x = rnd() % W, y = rnd() % H;
      if ((x < 2 && y < 2) || (x == gx && y == gy)) continue;
      bool dup = false; for (int i = 0; i < nHoles; i++) if (holes[i].cx == x && holes[i].cy == y) dup = true;
      if (dup) continue;
      int open = 0; for (int d = 0; d < 4; d++) if (!(walls[y][x] & (1 << d))) open++;
      if (open <= 1 || (rnd() % 4 == 0)) holes[nHoles++] = {x, y};
    }
    resetBall();
    t0 = millis(); scr = PLAY;
  }
  void resetBall() { br = cw * 0.27f; bx = ox + cw / 2; by = oy + cw / 2; vx = vy = 0; }

  // ---------------------------------------------------------------- dőlés
  void readImu() {
    float x, y, z;
    if (imu && M5.Imu.getAccel(&x, &y, &z)) { ac[0] = ac[0] * 0.6f + x * 0.4f; ac[1] = ac[1] * 0.6f + y * 0.4f; ac[2] = ac[2] * 0.6f + z * 0.4f; }
  }
  void tilt(float& tx, float& ty) {
    if (!imu) {
      tx = (kR ? 0.5f : 0) - (kL ? 0.5f : 0); ty = (kD ? 0.5f : 0) - (kU ? 0.5f : 0);
      if (millis() - keyT > 160) kL = kR = kU = kD = false;
      return;
    }
    float d[3] = {ac[0] - n0[0], ac[1] - n0[1], ac[2] - n0[2]};
    tx = d[0] * rx[0] + d[1] * rx[1] + d[2] * rx[2];
    ty = d[0] * ry[0] + d[1] * ry[1] + d[2] * ry[2];
  }
  static void norm(float* v) { float l = sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]); if (l > 0.05f) for (int i = 0; i < 3; i++) v[i] /= l; }

  // ---------------------------------------------------------------- fizika
  void collideRect(float x0, float y0, float x1, float y1) {
    float cx = constrain(bx, x0, x1), cy = constrain(by, y0, y1);
    float dx = bx - cx, dy = by - cy, d2 = dx * dx + dy * dy;
    if (d2 >= br * br) return;
    float d = sqrtf(d2);
    if (d < 0.01f) { dy = -1; d = 1; }
    float push = br - d;
    bx += dx / d * push; by += dy / d * push;
    float nx = dx / d, ny = dy / d, vn = vx * nx + vy * ny;
    if (vn < 0) {
      vx -= 1.35f * vn * nx; vy -= 1.35f * vn * ny;
      if (vn < -60) beep(900 + (int)(-vn), 8);
    }
  }
  void physics(float dt) {
    float tx, ty; tilt(tx, ty);
    float acc = 900.0f * sens;
    vx += tx * acc * dt; vy += ty * acc * dt;
    vx *= 1 - 0.9f * dt; vy *= 1 - 0.9f * dt;
    float sp = sqrtf(vx * vx + vy * vy), mx = cw * 9.0f;
    if (sp > mx) { vx *= mx / sp; vy *= mx / sp; }
    int steps = 3;
    for (int s = 0; s < steps; s++) {
      bx += vx * dt / steps; by += vy * dt / steps;
      int cx = (int)((bx - ox) / cw), cy = (int)((by - oy) / cw);
      const float th = 2;
      for (int y = std::max(0, cy - 1); y <= std::min(H - 1, cy + 1); y++)
        for (int x = std::max(0, cx - 1); x <= std::min(W - 1, cx + 1); x++) {
          float X0 = ox + x * cw, Y0 = oy + y * cw, X1 = X0 + cw, Y1 = Y0 + cw;
          uint8_t w = walls[y][x];
          if (w & 1) collideRect(X0 - th, Y0 - th, X1 + th, Y0 + th);
          if (w & 2) collideRect(X1 - th, Y0 - th, X1 + th, Y1 + th);
          if (w & 4) collideRect(X0 - th, Y1 - th, X1 + th, Y1 + th);
          if (w & 8) collideRect(X0 - th, Y0 - th, X0 + th, Y1 + th);
        }
      bx = constrain(bx, ox + br, ox + W * cw - br); by = constrain(by, oy + br, oy + H * cw - br);
    }
    // lyukak, cél
    for (int i = 0; i < nHoles; i++) {
      float hx = ox + holes[i].cx * cw + cw / 2, hy = oy + holes[i].cy * cw + cw / 2;
      if (hypotf(bx - hx, by - hy) < cw * 0.28f) { fallT = millis(); beep(300, 120); resetBall(); }
    }
    float gxp = ox + gx * cw + cw / 2, gyp = oy + gy * cw + cw / 2;
    if (hypotf(bx - gxp, by - gyp) < cw * 0.3f) finish();
  }
  void finish() {
    tEnd = millis() - t0;
    newRec = false; stars = 1;
    if (!endless) {
      char key[12]; snprintf(key, sizeof(key), "mz_r%d", level);
      uint32_t best = prefs.getUInt(key, 0);
      if (!best || tEnd < best) { prefs.putUInt(key, tEnd); newRec = true; }
      uint32_t par = W * H * 450;
      stars = tEnd < par ? 3 : (tEnd < par * 2 ? 2 : 1);
      char sk[12]; snprintf(sk, sizeof(sk), "mz_s%d", level);
      if (stars > prefs.getUChar(sk, 0)) prefs.putUChar(sk, stars);
      if (level + 1 > unlocked && level < 30) { unlocked = level + 1; prefs.putInt("mz_un", unlocked); }
    }
    beep(1800, 60); delay(60); beep(2400, 60); delay(60); beep(3200, 120);
    scr = DONE;
  }
  void update() override {
    uint32_t now = micros();
    float dt = lastUs ? (now - lastUs) / 1e6f : 0.016f;
    lastUs = now;
    if (dt > 0.05f) dt = 0.05f;
    readImu();
    if (scr == PLAY) physics(dt);
  }

  // ---------------------------------------------------------------- bemenet
  static String fmtT(uint32_t ms) { char b[16]; snprintf(b, sizeof(b), "%u:%02u.%u", (unsigned)(ms / 60000), (unsigned)(ms / 1000 % 60), (unsigned)(ms / 100 % 10)); return b; }
  bool onKey(const Key& k) override {
    switch (scr) {
      case MENU:
        if (k.esc) return false;
        if (k.up) msel = (msel + 3) % 4;
        if (k.down) msel = (msel + 1) % 4;
        if (k.enter) {
          if (msel == 0) gen(std::min(unlocked, 30), false);
          if (msel == 1) { scr = LEVELS; lsel = std::min(unlocked, 30) - 1; }
          if (msel == 2) { scr = SETT; ssel = 0; }
          if (msel == 3) return false;
        }
        break;
      case LEVELS:
        if (k.esc) scr = MENU;
        if (k.left) lsel = (lsel + 30) % 31;
        if (k.right) lsel = (lsel + 1) % 31;
        if (k.up) lsel = std::max(0, lsel - 8);
        if (k.down) lsel = std::min(30, lsel + 8);
        if (k.enter) { if (lsel == 30) gen(1, true); else if (lsel < unlocked) gen(lsel + 1, false); }
        break;
      case SETT:
        if (k.esc) scr = MENU;
        if (k.up) ssel = (ssel + 2) % 3;
        if (k.down) ssel = (ssel + 1) % 3;
        if (ssel == 0 && (k.left || k.right)) { sens = constrain(sens + (k.right ? 0.1f : -0.1f), 0.3f, 2.5f); prefs.putFloat("mz_se", sens); }
        if (k.enter && ssel == 1) { scr = CALIB; calStep = 0; }
        if (k.enter && ssel == 2) scr = WIPE;
        break;
      case WIPE:
        if (k.enter) {
          for (int i = 1; i <= 30; i++) { char a[12]; snprintf(a, sizeof(a), "mz_r%d", i); prefs.remove(a); snprintf(a, sizeof(a), "mz_s%d", i); prefs.remove(a); }
          prefs.putInt("mz_un", 1); unlocked = 1; toast("Haladás törölve");
        }
        if (k.enter || k.esc) scr = SETT;
        break;
      case CALIB:
        if (k.esc) { scr = SETT; break; }
        if (k.enter) {
          if (calStep == 0) { memcpy(n0, ac, sizeof(n0)); calStep = 1; }
          else if (calStep == 1) { for (int i = 0; i < 3; i++) rx[i] = ac[i] - n0[i]; norm(rx); calStep = 2; }
          else if (calStep == 2) {
            for (int i = 0; i < 3; i++) ry[i] = ac[i] - n0[i]; norm(ry);
            prefs.putBytes("mz_n0", n0, sizeof(n0)); prefs.putBytes("mz_rx", rx, sizeof(rx)); prefs.putBytes("mz_ry", ry, sizeof(ry));
            prefs.putBool("mz_ca", true); calStep = 3;
          } else scr = SETT;
        }
        break;
      case PLAY:
        if (k.esc || k.enter) { scr = PAUSE; psel = 0; break; }
        if (!imu) { keyT = millis(); kL = k.left; kR = k.right; kU = k.up; kD = k.down; }
        break;
      case PAUSE:
        if (k.esc) { scr = PLAY; lastUs = 0; break; }
        if (k.up) psel = (psel + 3) % 4;
        if (k.down) psel = (psel + 1) % 4;
        if (k.enter) {
          if (psel == 0) { scr = PLAY; lastUs = 0; }
          if (psel == 1) gen(level, endless);
          if (psel == 2) { memcpy(n0, ac, sizeof(n0)); prefs.putBytes("mz_n0", n0, sizeof(n0)); scr = PLAY; lastUs = 0; toast("Dőlés nullázva"); }
          if (psel == 3) scr = MENU;
        }
        break;
      case DONE:
        if (k.enter) { if (endless) gen(1, true); else if (level < 30) gen(level + 1, false); else scr = MENU; }
        if (k.ch == 'r') gen(level, endless);
        if (k.esc) scr = MENU;
        break;
    }
    return true;
  }

  // ---------------------------------------------------------------- rajz
  void drawBoard() {
    // padló: fa-hatású sávok
    for (int y = 0; y < H * cw; y++) {
      int v = 70 + ((y * 7) % 13) + (int)(sinf(y * 0.21f) * 4);
      cv.drawFastHLine(ox, oy + y, W * cw, rgb(v + 60, v + 30, v / 2));
    }
    // lyukak
    for (int i = 0; i < nHoles; i++) {
      int hx = ox + holes[i].cx * cw + cw / 2, hy = oy + holes[i].cy * cw + cw / 2, r = cw * 0.3f;
      cv.fillCircle(hx, hy, r + 1, rgb(60, 36, 18));
      cv.fillCircle(hx, hy, r, rgb(10, 6, 4));
      cv.fillCircle(hx + 1, hy + 1, r - 2, C::BLACK);
    }
    // cél
    int gxp = ox + gx * cw + cw / 2, gyp = oy + gy * cw + cw / 2;
    float p = (sinf(millis() / 200.0f) + 1) / 2;
    cv.fillCircle(gxp, gyp, cw * 0.34f, rgb(0, 60 + p * 60, 30));
    cv.fillCircle(gxp, gyp, cw * 0.24f, rgb(0, 20, 10));
    cv.drawCircle(gxp, gyp, cw * 0.34f + p * 2, C::OK);
    // falak: árnyék, oldal, tető (3D hatás)
    const int th = 2, hgt = 3;
    for (int pass = 0; pass < 3; pass++)
      for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) {
        int X0 = ox + x * cw, Y0 = oy + y * cw, X1 = X0 + cw, Y1 = Y0 + cw;
        uint8_t w = walls[y][x];
        auto seg = [&](int a0, int b0, int a1, int b1) {
          if (pass == 0) cv.fillRect(a0 + 3, b0 + 4, a1 - a0, b1 - b0, rgb(40, 24, 10));
          else if (pass == 1) cv.fillRect(a0, b0, a1 - a0, b1 - b0 + hgt, rgb(90, 52, 26));
          else { cv.fillRect(a0, b0 - 1, a1 - a0, b1 - b0, rgb(196, 130, 70)); cv.drawFastHLine(a0, b0 - 1, a1 - a0, rgb(240, 190, 120)); }
        };
        if (w & 1) seg(X0 - th, Y0 - th, X1 + th, Y0 + th);
        if (w & 8) seg(X0 - th, Y0 - th, X0 + th, Y1 + th);
        if (x == W - 1 && (w & 2)) seg(X1 - th, Y0 - th, X1 + th, Y1 + th);
        if (y == H - 1 && (w & 4)) seg(X0 - th, Y1 - th, X1 + th, Y1 + th);
      }
    // golyó: árnyék + fém fény
    cv.fillCircle(bx + 3, by + 4, br, rgb(30, 18, 8));
    cv.fillCircle(bx, by, br, rgb(150, 160, 175));
    cv.fillCircle(bx - br * 0.15f, by - br * 0.15f, br * 0.75f, rgb(200, 210, 225));
    cv.fillCircle(bx - br * 0.35f, by - br * 0.35f, br * 0.3f, C::TEXT);
    if (dark) {   // SÖTÉT pálya: csak a golyó körül látszik
      int R = cw * 1.6f;
      for (int y = 15; y < 135; y++) {
        int dy = y - (int)by;
        if (abs(dy) >= R) { cv.drawFastHLine(0, y, 240, C::BLACK); continue; }
        int dx = sqrtf(R * R - dy * dy);
        if (bx - dx > 0) cv.drawFastHLine(0, y, bx - dx, C::BLACK);
        if (bx + dx < 240) cv.drawFastHLine(bx + dx, y, 240 - (bx + dx), C::BLACK);
      }
    }
  }
  void menuBox(const char* ttl, const char* const* items, int n, int sel) {
    int h = 22 + n * 16;
    int y = (135 - h) / 2;
    cv.fillRoundRect(50, y, 140, h, 8, C::PANEL);
    cv.drawRoundRect(50, y, 140, h, 8, C::ACC);
    txt(ttl, 120, y + 4, C::ACC, F_UI, lgfx::textdatum_t::top_center);
    for (int i = 0; i < n; i++) {
      int iy = y + 20 + i * 16;
      if (i == sel) cv.fillRoundRect(56, iy, 128, 15, 4, C::PANEL2);
      txt(items[i], 120, iy + 1, i == sel ? C::TEXT : C::DIM, F_UI, lgfx::textdatum_t::top_center);
    }
  }
  void draw() override {
    char b[48];
    if (scr == PLAY || scr == PAUSE || scr == DONE) {
      cv.fillScreen(rgb(24, 14, 8));
      drawBoard();
      // állandó, kis fejléc (nincs felugró szöveg játék közben)
      cv.fillRect(0, 0, 240, 13, rgb(20, 12, 6));
      if (endless) snprintf(b, sizeof(b), "VÉGTELEN %d", level); else snprintf(b, sizeof(b), "%d. PÁLYA%s", level, dark ? " · SÖTÉT" : "");
      txt(b, 4, 1, rgb(240, 190, 120), &fonts::efontJA_10);
      txt(fmtT(scr == DONE ? tEnd : millis() - t0), 236, 1, C::TEXT, &fonts::efontJA_10, lgfx::textdatum_t::top_right);
      if (!imu) txt("gombos irányítás", 120, 1, C::DIM, &fonts::efontJA_10, lgfx::textdatum_t::top_center);
      if (scr == PAUSE) { static const char* P[] = {"Folytatás", "Újrakezdés", "Dőlés nullázása", "Kilépés"}; menuBox("SZÜNET", P, 4, psel); }
      if (scr == DONE) {
        cv.fillRoundRect(40, 30, 160, 76, 8, C::PANEL);
        cv.drawRoundRect(40, 30, 160, 76, 8, C::OK);
        txt(level == 30 && !endless ? "SIKERÜLT!" : "PÁLYA TELJESÍTVE!", 120, 36, C::OK, &fonts::FreeSansBold9pt7b, lgfx::textdatum_t::top_center);
        txt("Idő: " + fmtT(tEnd), 120, 56, C::TEXT, F_UI, lgfx::textdatum_t::top_center);
        for (int i = 0; i < 3; i++) {
          int sx = 100 + i * 20, sy = 78;
          uint16_t c = i < stars ? rgb(255, 210, 40) : C::LINE;
          cv.fillTriangle(sx, sy - 7, sx - 6, sy + 5, sx + 6, sy + 5, c); cv.fillTriangle(sx, sy + 8, sx - 6, sy - 3, sx + 6, sy - 3, c);
        }
        if (newRec) txt("ÚJ REKORD!", 120, 90, C::ACC2, F_UI, lgfx::textdatum_t::top_center);
        drawHint("Enter: tovább   R: újra");
      }
      return;
    }
    drawBg();
    // háttér: pörgő golyó a menü mögött
    float a = millis() / 600.0f;
    cv.fillCircle(120 + cosf(a) * 90, 75 + sinf(a * 1.3f) * 35, 6, C::PANEL2);
    if (scr == MENU) {
      txt(".D82 LAB  ·  3D GOLYÓS", 120, 8, C::DIM, &fonts::efontJA_10, lgfx::textdatum_t::top_center);
      txt("LABIRINTUS", 120, 22, C::ACC, &fonts::FreeSansBold12pt7b, lgfx::textdatum_t::top_center);
      static const char* M[] = {"Játék", "Pályák", "Beállítások", "Kilépés"};
      for (int i = 0; i < 4; i++) {
        int y = 52 + i * 17;
        if (i == msel) cv.fillRoundRect(60, y, 120, 16, 5, C::PANEL2);
        txt(M[i], 120, y + 1, i == msel ? C::TEXT : C::DIM, F_UI, lgfx::textdatum_t::top_center);
      }
      if (!imu) txt("Nem található mozgásérzékelő – gombos irányítás", 120, 122, C::ACC2, &fonts::efontJA_10, lgfx::textdatum_t::top_center);
    } else if (scr == LEVELS) {
      drawStatus("PÁLYÁK");
      for (int i = 0; i < 31; i++) {
        int x = 6 + (i % 8) * 29, y = 18 + (i / 8) * 25;
        bool lock = i < 30 && i >= unlocked;
        if (i == lsel) cv.fillRoundRect(x - 1, y - 1, 28, 24, 5, C::ACC);
        cv.fillRoundRect(x, y, 26, 22, 4, lock ? C::BG0 : C::PANEL);
        if (i == 30) txt("∞", x + 13, y + 3, C::ACC2, F_UI, lgfx::textdatum_t::top_center);
        else {
          snprintf(b, sizeof(b), "%d", i + 1);
          txt(b, x + 13, y + 1, lock ? C::LINE : C::TEXT, &fonts::efontJA_10, lgfx::textdatum_t::top_center);
          char sk[12]; snprintf(sk, sizeof(sk), "mz_s%d", i + 1);
          int st = prefs.getUChar(sk, 0);
          for (int s = 0; s < 3; s++) cv.fillCircle(x + 7 + s * 6, y + 16, 2, s < st ? rgb(255, 210, 40) : C::LINE);
        }
      }
      if (lsel == 30) snprintf(b, sizeof(b), "Végtelen mód · véletlen pályák");
      else { char key[12]; snprintf(key, sizeof(key), "mz_r%d", lsel + 1); uint32_t r = prefs.getUInt(key, 0); snprintf(b, sizeof(b), "%d. pálya · rekord %s", lsel + 1, r ? fmtT(r).c_str() : "—"); }
      drawHint(b);
    } else if (scr == SETT || scr == WIPE) {
      drawStatus("BEÁLLÍTÁSOK");
      snprintf(b, sizeof(b), "%.1fx", sens);
      std::vector<String> L = {"Érzékenység", "Dőlés-kalibrálás", "Haladás törlése"}, R = {b, ">", ">"};
      int top = 0; drawList(L, ssel, top, BAR_H + 6, 3, &R);
      if (scr == WIPE) {
        drawPanelBox(30, 40, 180, 52);
        txt("Törlöd a haladást?", 120, 46, C::TEXT, F_UI, lgfx::textdatum_t::top_center);
        txt("Csillagok, rekordok, feloldott pályák.", 120, 62, C::DIM, &fonts::efontJA_10, lgfx::textdatum_t::top_center);
        txt("Enter: igen, törlés   ` : mégse", 120, 76, C::DIM, &fonts::efontJA_10, lgfx::textdatum_t::top_center);
      }
      drawHint(", / : módosít   Enter: választ   ` : vissza");
    } else if (scr == CALIB) {
      drawStatus("DŐLÉS-KALIBRÁLÁS");
      static const char* T1[] = {"Tartsd kényelmesen", "Döntsd JOBBRA", "Döntsd MAGAD FELÉ", "Kész!"};
      static const char* T2[] = {"ahogy játszani szoktál, majd Enter.", "(jobb oldala lefelé), majd Enter.", "(a kijelző alja lefelé), majd Enter.", "Próbáld ki: a golyó a döntéssel gurul."};
      txt(T1[calStep], 120, 40, C::ACC, &fonts::FreeSansBold9pt7b, lgfx::textdatum_t::top_center);
      txt(T2[calStep], 120, 62, C::DIM, F_UI, lgfx::textdatum_t::top_center);
      cv.fillCircle(120 + ac[0] * 20, 98 + ac[1] * 12, 4, C::ACC2);
      drawHint(calStep == 3 ? "Enter: kész" : "Enter: tovább   ` : mégse");
    }
  }
};
