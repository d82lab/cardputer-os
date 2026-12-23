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
  bool ok = false;
  int view = 0;             // 0 zajszint, 1 oszlopok, 2 vízesés
  uint16_t wf[BANDS][40];   // vizeses nezet: 40 oszlop tortenet
  int wfPos = 0;
  float dbMax = 0, dbAvg = 0, dbHist[60] = {0}; int dbHN = 0; uint32_t dbT = 0;
  // felvétel SD-re (16 kHz, 16 bit, mono WAV)
  File rec; bool recOn = false; uint32_t recBytes = 0, recStart = 0; String recName;
  // felvételek listája + lejátszás
  bool listing = false; std::vector<String> files; int fsel = 0;
  File play; bool playing = false; int16_t pbuf[3][1024]; int pbi = 0;
  const char* title() override { return "Zajmérő"; }
  bool keepAwake() override { return true; }

  void enter() override {
    M5.Speaker.end();
    ok = M5.Mic.begin();
    memset(buf, 0, sizeof(buf));
    memset(wf, 0, sizeof(wf));
  }
  static void wavHeader(File& f, uint32_t data) {
    uint8_t h[44] = {'R','I','F','F',0,0,0,0,'W','A','V','E','f','m','t',' ',16,0,0,0,1,0,1,0,
                     0x80,0x3E,0,0, 0,0x7D,0,0, 2,0,16,0,'d','a','t','a',0,0,0,0};
    uint32_t r = data + 36;
    memcpy(h + 4, &r, 4); memcpy(h + 40, &data, 4);
    f.seek(0); f.write(h, 44);
  }
  void recStartF() {
    if (!sdOk) { toast("Nincs SD-kártya"); return; }
    SD.mkdir("/D82"); SD.mkdir("/D82/rec");
    for (int i = 1; i < 1000; i++) { char b[40]; snprintf(b, sizeof(b), "/D82/rec/zaj_%03d.wav", i); if (!SD.exists(b)) { recName = b; break; } }
    rec = SD.open(recName, FILE_WRITE);
    if (!rec) { toast("SD írási hiba"); return; }
    wavHeader(rec, 0);
    recOn = true; recBytes = 0; recStart = millis();
  }
  void recStopF() {
    if (!recOn) return;
    recOn = false;
    wavHeader(rec, recBytes);
    rec.close();
    toast("Felvétel mentve");
  }
  void loadFiles() {
    files.clear();
    File d = SD.open("/D82/rec");
    if (d) { for (File f = d.openNextFile(); f; f = d.openNextFile()) { String n = f.name(); if (n.endsWith(".wav")) files.push_back(baseName(n)); f.close(); } d.close(); }
    std::sort(files.begin(), files.end(), [](const String& a, const String& b) { return a > b; });
    fsel = 0;
  }
  void playStart(const String& n) {
    playStop();
    play = SD.open("/D82/rec/" + n);
    if (!play) return;
    play.seek(44);
    M5.Mic.end(); M5.Speaker.begin(); M5.Speaker.setVolume(200);
    playing = true; pbi = 0;
  }
  void playStop() {
    if (!playing) return;
    playing = false;
    M5.Speaker.stop(); play.close();
    M5.Speaker.end(); ok = M5.Mic.begin();
  }
  void leave() override {
    recStopF(); playStop();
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
    if (playing) {
      if (M5.Speaker.isPlaying(0) < 2) {
        int n = play.read((uint8_t*)pbuf[pbi], sizeof(pbuf[0]));
        if (n <= 0) { playStop(); return; }
        M5.Speaker.playRaw(pbuf[pbi], n / 2, RATE, false, 1, 0);
        pbi = (pbi + 1) % 3;
      }
      return;
    }
    if (!ok) return;
    if (!M5.Mic.record(buf[bi], N, RATE)) return;
    if (recOn) { int prev = (bi + 1) % 3; rec.write((uint8_t*)buf[prev], N * 2); recBytes += N * 2; if (recBytes > 60UL * RATE * 2 * 10) recStopF(); }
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
    dbMax = std::max(dbMax, db);
    dbAvg = dbAvg * 0.97f + db * 0.03f;
    if (millis() - dbT > 250) { dbT = millis(); if (dbHN < 60) dbHist[dbHN++] = db; else { memmove(dbHist, dbHist + 1, 59 * sizeof(float)); dbHist[59] = db; } }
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
    if (listing) {
      if (k.esc) { playStop(); listing = false; return true; }
      if (k.up && fsel > 0) fsel--;
      if (k.down && fsel < (int)files.size() - 1) fsel++;
      if (k.enter && files.size()) { if (playing) playStop(); else playStart(files[fsel]); }
      if (k.ch == 'd' && files.size() && !playing) { SD.remove("/D82/rec/" + files[fsel]); loadFiles(); toast("Törölve"); }
      return true;
    }
    if (k.esc) return false;
    if (k.tab || k.ch == ' ') view = (view + 1) % 3;
    if (k.ch == 'r') { if (recOn) recStopF(); else recStartF(); }
    if (k.ch == 'f') { recStopF(); if (!sdOk) toast("Nincs SD-kártya"); else { loadFiles(); listing = true; } }
    if (k.del) { dbMax = 0; }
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
    char t[48];
    if (listing) {
      drawStatus("Felvételek");
      if (!files.size()) {
        txt("Még nincs felvétel.", SCR_W / 2, 50, C::DIM, F_UI, lgfx::textdatum_t::top_center);
        txt("Nyomd meg az R gombot a felvételhez.", SCR_W / 2, 68, C::DIM, F_UI, lgfx::textdatum_t::top_center);
      } else {
        int pg = fsel / 6;
        for (int r = 0; r < 6; r++) {
          int i = pg * 6 + r; if (i >= (int)files.size()) break;
          int y = BAR_H + 4 + r * 16;
          if (i == fsel) cv.fillRoundRect(3, y, 232, 15, 4, C::PANEL2);
          txt((i == fsel && playing ? "▶ " : "") + files[i], 10, y + 1, i == fsel ? C::TEXT : C::DIM);
        }
      }
      drawHint("enter: lejátszás  d: törlés  esc: vissza");
      return;
    }
    snprintf(t, sizeof(t), "Zajmérő   %d dB", (int)db);
    drawStatus(t);
    if (!ok) {
      txt("A mikrofon nem indult el", SCR_W / 2, 56, C::BAD, F_UI, lgfx::textdatum_t::top_center);
      drawHint("esc vissza");
      return;
    }
    const int x0 = 4, y0 = BAR_H + 4, h = HINT_Y - y0 - 4, bw = 9;
    if (view == 0) {
      // nagy dB-kijelző + skála + történet
      float q = constrain((db - 20) / 70.0f, 0.0f, 1.0f);
      uint16_t col = q < 0.5f ? C::OK : (q < 0.75f ? C::ACC2 : C::BAD);
      snprintf(t, sizeof(t), "%d", (int)db);
      txt(t, 60, 48, col, &fonts::Font7, lgfx::textdatum_t::middle_center);
      txt("dB", 112, 62, C::DIM, &fonts::FreeSansBold9pt7b, lgfx::textdatum_t::middle_center);
      const char* lvl = db < 40 ? "Csend" : db < 55 ? "Halk" : db < 70 ? "Beszélgetés" : db < 85 ? "Hangos" : "Nagyon hangos!";
      txt(lvl, 60, 80, col, F_UI, lgfx::textdatum_t::top_center);
      snprintf(t, sizeof(t), "max %d  átl %d", (int)dbMax, (int)dbAvg);
      txt(t, 60, 96, C::DIM, &fonts::efontJA_10, lgfx::textdatum_t::top_center);
      const int gx = 128, gy = 22, gw = 108, gh = 80;
      cv.drawRect(gx, gy, gw, gh, C::LINE);
      for (int i = 0; i < dbHN; i++) {
        int hh = constrain((int)((dbHist[i] - 20) / 70.0f * (gh - 2)), 1, gh - 2);
        float qq = (dbHist[i] - 20) / 70.0f;
        cv.fillRect(gx + 1 + i * (gw - 2) / 60, gy + gh - 1 - hh, std::max(1, (gw - 2) / 60), hh, qq < 0.5f ? C::OK : (qq < 0.75f ? C::ACC2 : C::BAD));
      }
      txt("15 mp", gx + gw - 2, gy + 2, C::DIM, &fonts::Font0, lgfx::textdatum_t::top_right);
    } else if (view == 1) {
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
    if (recOn) {
      uint32_t s = (millis() - recStart) / 1000;
      snprintf(t, sizeof(t), "● FELVÉTEL %02u:%02u", (unsigned)(s / 60), (unsigned)(s % 60));
      if ((millis() / 500) % 2) cv.fillRoundRect(140, BAR_H + 3, 96, 13, 4, C::BAD);
      txt(t, 188, BAR_H + 3, C::TEXT, &fonts::efontJA_10, lgfx::textdatum_t::top_center);
    }
    drawHint(recOn ? "r: felvétel leállítása   space: nézet" : "r: felvétel  f: felvételek  space: nézet");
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
