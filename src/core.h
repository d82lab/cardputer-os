// D82 Air for Cardputer - alaprendszer (bemenet, rajzolas, beallitasok)
// (c) 2026 Dudik Laszlo / .D82lab
#pragma once
#include <Arduino.h>
#include <M5Cardputer.h>
#include <SPI.h>
#include <SD.h>
#include <WiFi.h>
#include <Preferences.h>
#include <time.h>
#include <sys/time.h>
#include <math.h>
#include <vector>
#include <algorithm>
#include "theme.h"

#define SCR_W  240
#define SCR_H  135
#define BAR_H  14
#define HINT_Y 121

// Cardputer / Cardputer ADV microSD labak
#define D82_SD_SCK  40
#define D82_SD_MISO 39
#define D82_SD_MOSI 14
#define D82_SD_CS   12

#define TZ_BUDAPEST "CET-1CEST,M3.5.0,M10.5.0/3"

static M5Canvas cv(&M5Cardputer.Display);
static Preferences prefs;
static bool sdOk = false;
static int  battLevel = -1;
static bool ntpStarted = false;
static String toastMsg;
static uint32_t toastUntil = 0;

static const lgfx::IFont* F_UI   = &fonts::efontJA_12;
static const lgfx::IFont* F_MONO = &fonts::AsciiFont8x16;

// ---------------------------------------------------------------- beallitasok
struct Settings {
  uint8_t  bright   = 3;     // 0..4
  bool     click    = true;
  bool     autoWifi = true;
  bool     autoMesh = true;    // C6L automatikus csatlakozas
  bool     flip     = false;   // kep 180 fokos forgatasa
  uint8_t  sleepIdx = 1;     // 0..3
  uint8_t  volume   = 2;     // 0..3
  uint16_t snakeHi  = 0;
  uint8_t  theme    = 0;     // THEMES index
  uint8_t  wall     = 0;     // asztali háttér
  bool     dashHome = true;  // kezdőlap widgetekkel
  float    lat = 47.687f, lon = 17.635f;   // időjárás helye (alap: Győr)
  String   city = "Győr";
  String   ssid, pass;
};
static Settings S;
static const uint8_t  BRIGHT_LV[5] = {25, 60, 110, 170, 255};
static const uint32_t SLEEP_MS[4]  = {30000, 60000, 300000, 0};
static const char*    SLEEP_TXT[4] = {"30 mp", "1 perc", "5 perc", "Soha"};
static const uint8_t  VOL_LV[4]    = {0, 40, 90, 160};
static const char*    VOL_TXT[4]   = {"Néma", "Halk", "Közepes", "Hangos"};

static void loadSettings() {
  prefs.begin("d82air", false);
  S.bright   = prefs.getUChar("br", 3);
  S.click    = prefs.getBool("cl", true);
  S.autoWifi = prefs.getBool("aw", true);
  S.autoMesh = prefs.getBool("am", true);
  S.flip     = prefs.getBool("fl", false);
  S.sleepIdx = prefs.getUChar("sl", 1);
  S.volume   = prefs.getUChar("vo", 2);
  S.snakeHi  = prefs.getUShort("sh", 0);
  S.theme    = prefs.getUChar("th", 0);
  S.wall     = prefs.getUChar("wa", 0);
  S.dashHome = prefs.getBool("dh", true);
  S.lat      = prefs.getFloat("la", 47.687f);
  S.lon      = prefs.getFloat("lo", 17.635f);
  S.city     = prefs.getString("ci", "Győr");
  if (S.theme >= N_THEMES) S.theme = 0;
  S.ssid     = prefs.getString("ss", "");
  S.pass     = prefs.getString("pw", "");
  if (S.bright > 4) S.bright = 3;
  if (S.sleepIdx > 3) S.sleepIdx = 1;
  if (S.volume > 3) S.volume = 2;
}
static void saveSettings() {
  prefs.putUChar("br", S.bright);
  prefs.putBool("cl", S.click);
  prefs.putBool("aw", S.autoWifi);
  prefs.putBool("am", S.autoMesh);
  prefs.putBool("fl", S.flip);
  prefs.putUChar("sl", S.sleepIdx);
  prefs.putUChar("vo", S.volume);
  prefs.putUShort("sh", S.snakeHi);
  prefs.putUChar("th", S.theme);
  prefs.putUChar("wa", S.wall);
  prefs.putBool("dh", S.dashHome);
  prefs.putFloat("la", S.lat);
  prefs.putFloat("lo", S.lon);
  prefs.putString("ci", S.city);
  prefs.putString("ss", S.ssid);
  prefs.putString("pw", S.pass);
}
static void applyBrightness() { M5Cardputer.Display.setBrightness(BRIGHT_LV[S.bright]); }
static void applyVolume()     { M5Cardputer.Speaker.setVolume(VOL_LV[S.volume]); }
static void beep(float f = 3200, uint32_t ms = 10) {
  if (S.volume > 0) M5Cardputer.Speaker.tone(f, ms);
}

// ---------------------------------------------------------------- bemenet
// Navigacio: ;=fel  .=le  ,=balra  /=jobbra  `=esc (vissza)  - fn-nel is mukodnek.
// Szovegmezoben a nyilak csak fn-nel mukodnek (fn + ; . , /).
// A beolvasas a .D82 Ghostline-bol atvett, konyvtarverzio-fuggetlen modszer.
struct Key {
  char ch = 0;                 // az elso uj karakter (fn-reteg nelkul)
  std::vector<char> chars;     // minden uj karakter
  bool enter = false, del = false, esc = false, tab = false;
  bool fn = false, shift = false, ctrl = false, opt = false, optAlone = false;
  bool up = false, down = false, left = false, right = false;  // sima vagy fn-es nyil
  bool fnArrow = false;        // a nyil fn-reteggel jott
  bool printable() const { return ch >= 32 && ch < 127 && !esc && !ctrl; }
};

static std::vector<Point2D_t> prevKeys;
static Key readKeys(bool onlyNew) {
  Key k;
  auto& kb = M5Cardputer.Keyboard;
  const auto& ks = kb.keysState();
  auto list = kb.keyList();
  k.fn = ks.fn;
  k.ctrl = ks.ctrl;
  k.shift = ks.shift || kb.capslocked();
  bool optNew = false;
  for (auto& pos : list) {
    bool isNew = true;
    for (auto& p : prevKeys) if (p.x == pos.x && p.y == pos.y) { isNew = false; break; }
    if (onlyNew && !isNew) continue;
    KeyValue_t v = kb.getKeyValue(pos);
    uint8_t first = (uint8_t)v.value_first;
    if (first == KEY_FN || first == KEY_LEFT_SHIFT || first == KEY_LEFT_CTRL || first == KEY_LEFT_ALT) continue;
    if (first == KEY_OPT) { optNew = true; continue; }
    if (ks.fn) {
      switch (first) {
        case '`': k.esc = true; break;
        case ';': k.up = true; k.fnArrow = true; break;
        case '.': k.down = true; k.fnArrow = true; break;
        case ',': k.left = true; k.fnArrow = true; break;
        case '/': k.right = true; k.fnArrow = true; break;
        case KEY_BACKSPACE: k.del = true; break;
        case KEY_ENTER: k.enter = true; break;
        default: break;
      }
      continue;
    }
    switch (first) {
      case KEY_TAB:       k.tab = true; continue;
      case KEY_BACKSPACE: k.del = true; continue;
      case KEY_ENTER:     k.enter = true; continue;
    }
    char ch = (k.shift && !k.ctrl) ? v.value_second : v.value_first;
    if (ch == '`' || ch == '~') { k.esc = true; continue; }
    if (ch == ';') k.up = true;
    if (ch == '.') k.down = true;
    if (ch == ',') k.left = true;
    if (ch == '/') k.right = true;
    k.chars.push_back(ch);
  }
  if (!k.chars.empty()) k.ch = k.chars[0];
  k.opt = ks.opt;
  k.optAlone = optNew && k.chars.empty();
  if (onlyNew) prevKeys = list;
  return k;
}

static uint32_t kPress = 0, kRepeat = 0;
static bool pollKey(Key& k) {
  auto& kb = M5Cardputer.Keyboard;
  uint32_t now = millis();
  if (kb.isChange()) {
    kPress = now;
    k = readKeys(true);
    if (!kb.isPressed()) return false;
    return k.ch || k.enter || k.del || k.esc || k.tab || k.up || k.down || k.left || k.right || k.optAlone;
  }
  if (kb.isPressed() && now - kPress > 420 && now - kRepeat > 80) {
    Key r = readKeys(false);
    if (r.up || r.down || r.left || r.right || r.del) {   // ismetles: nyilak es torles
      kRepeat = now;
      k = Key();
      k.fn = r.fn; k.fnArrow = r.fnArrow;
      k.up = r.up; k.down = r.down; k.left = r.left; k.right = r.right; k.del = r.del;
      return true;
    }
  }
  return false;
}

// ---------------------------------------------------------------- szoveg
static String hu(const char* s) {
#if D82_HU_FALLBACK
  String o;
  for (const unsigned char* p = (const unsigned char*)s; *p; p++) {
    if (p[0] == 0xC5 && (p[1] == 0x91 || p[1] == 0x90 || p[1] == 0xB1 || p[1] == 0xB0)) {
      switch (p[1]) {
        case 0x91: o += "ö"; break;
        case 0x90: o += "Ö"; break;
        case 0xB1: o += "ü"; break;
        default:   o += "Ü"; break;
      }
      p++;
    } else {
      o += (char)*p;
    }
  }
  return o;
#else
  return String(s);
#endif
}

static void txt(const char* s, int x, int y, uint16_t col,
                const lgfx::IFont* f = F_UI, lgfx::textdatum_t d = lgfx::textdatum_t::top_left) {
  cv.setFont(f);
  cv.setTextSize(1);
  cv.setTextDatum(d);
  cv.setTextColor(col);
  cv.drawString(hu(s).c_str(), x, y);
}
static void txt(const String& s, int x, int y, uint16_t col,
                const lgfx::IFont* f = F_UI, lgfx::textdatum_t d = lgfx::textdatum_t::top_left) {
  txt(s.c_str(), x, y, col, f, d);
}
static int txtW(const char* s, const lgfx::IFont* f = F_UI) {
  cv.setFont(f);
  cv.setTextSize(1);
  return cv.textWidth(hu(s).c_str());
}

static std::vector<String> wrapText(const String& s, int maxW, const lgfx::IFont* f = F_UI) {
  cv.setFont(f);
  cv.setTextSize(1);
  std::vector<String> out;
  int n = s.length(), i = 0;
  while (i <= n) {
    int e = s.indexOf('\n', i);
    if (e < 0) e = n;
    String para = s.substring(i, e);
    String line;
    int p = 0;
    while (p < (int)para.length()) {
      int sp = para.indexOf(' ', p);
      if (sp < 0) sp = para.length();
      String word = para.substring(p, sp);
      String test = line.length() ? line + " " + word : word;
      if (line.length() == 0 || cv.textWidth(test.c_str()) <= maxW) line = test;
      else { out.push_back(line); line = word; }
      p = sp + 1;
    }
    out.push_back(line);
    i = e + 1;
  }
  return out;
}

// ---------------------------------------------------------------- ido
static bool timeValid() { return time(nullptr) > 1700000000; }
static bool nowTm(struct tm& t) {
  if (!timeValid()) return false;
  time_t n = time(nullptr);
  localtime_r(&n, &t);
  return true;
}

static void toast(const char* m, uint32_t ms = 1400) { toastMsg = hu(m); toastUntil = millis() + ms; }

// ---------------------------------------------------------------- UI elemek
static uint16_t bgLine[SCR_H];
static void buildBg() {
  uint8_t r0, g0, b0, r1, g1, b1;
  themeRGB(S.theme, 0, r0, g0, b0);
  themeRGB(S.theme, 1, r1, g1, b1);
  for (int y = 0; y < SCR_H; y++)
    bgLine[y] = rgb(r0 + (r1 - r0) * y / SCR_H, g0 + (g1 - g0) * y / SCR_H, b0 + (b1 - b0) * y / SCR_H);
}
static void setTheme(int i) { S.theme = i; applyTheme(i); buildBg(); }
static void drawBg() {
  for (int y = 0; y < SCR_H; y++) cv.drawFastHLine(0, y, SCR_W, bgLine[y]);
}

static void drawWifiMini(int x, int y, bool on) {
  for (int i = 0; i < 3; i++) {
    int h = 3 + i * 3;
    cv.fillRect(x + i * 4, y + 9 - h, 3, h, on ? C::ACC : C::LINE);
  }
}
static void drawBatt(int x, int y, int lv) {
  cv.drawRect(x, y, 15, 8, C::DIM);
  cv.fillRect(x + 15, y + 2, 2, 4, C::DIM);
  if (lv >= 0) {
    int w = (11 * lv + 50) / 100;
    uint16_t c = lv > 50 ? C::OK : (lv > 20 ? C::ACC2 : C::BAD);
    cv.fillRect(x + 2, y + 2, w, 4, c);
  }
}

static void drawStatus(const char* title) {
  cv.fillRect(0, 0, SCR_W, BAR_H, C::PANEL);
  cv.drawFastHLine(0, BAR_H, SCR_W, C::LINE);
  cv.fillCircle(6, 7, 2, C::ACC);
  txt(title, 12, 1, C::TEXT);
  int x = SCR_W - 20;
  drawBatt(x, 3, battLevel);
  x -= 15;
  drawWifiMini(x, 2, WiFi.status() == WL_CONNECTED);
  char tb[8] = "--:--";
  struct tm t;
  if (nowTm(t)) snprintf(tb, sizeof(tb), "%02d:%02d", t.tm_hour, t.tm_min);
  txt(tb, x - 5, 1, C::TEXT, F_UI, lgfx::textdatum_t::top_right);
}
static void drawStatus(const String& title) { drawStatus(title.c_str()); }

static void drawHint(const char* h) {
  cv.fillRect(0, HINT_Y, SCR_W, SCR_H - HINT_Y, C::PANEL);
  cv.drawFastHLine(0, HINT_Y, SCR_W, C::LINE);
  txt(h, SCR_W / 2, HINT_Y + 1, C::DIM, F_UI, lgfx::textdatum_t::top_center);
}

// Gorgetheto lista. R = jobb oldali ertekek (opcionalis)
static void drawList(const std::vector<String>& L, int sel, int& top, int y0, int rows,
                     const std::vector<String>* R = nullptr) {
  int n = L.size();
  if (sel < top) top = sel;
  if (sel >= top + rows) top = sel - rows + 1;
  if (top < 0) top = 0;
  for (int i = 0; i < rows && top + i < n; i++) {
    int idx = top + i, y = y0 + i * 16;
    bool s = idx == sel;
    if (s) {
      cv.fillRoundRect(3, y, 232, 15, 4, C::PANEL2);
      cv.fillRoundRect(3, y + 2, 3, 11, 1, C::ACC);
    }
    txt(L[idx], 10, y + 1, s ? C::TEXT : C::DIM);
    if (R && idx < (int)R->size()) txt((*R)[idx], 230, y + 1, s ? C::ACC : C::DIM, F_UI, lgfx::textdatum_t::top_right);
  }
  if (n > rows) {
    int h = rows * 16;
    int bh = std::max(8, h * rows / n);
    int by = y0 + (h - bh) * top / std::max(1, n - rows);
    cv.fillRect(237, by, 2, bh, C::LINE);
  }
}

static void drawPanelBox(int x, int y, int w, int h) {
  cv.fillRoundRect(x, y, w, h, 6, C::PANEL);
  cv.drawRoundRect(x, y, w, h, 6, C::LINE);
}

static void drawToast() {
  if (!toastMsg.length() || (int32_t)(millis() - toastUntil) > 0) return;
  cv.setFont(F_UI);
  int w = cv.textWidth(toastMsg.c_str()) + 20;
  int x = (SCR_W - w) / 2, y = 96;
  cv.fillRoundRect(x, y, w, 18, 8, C::PANEL2);
  cv.drawRoundRect(x, y, w, 18, 8, C::ACC);
  cv.setTextDatum(lgfx::textdatum_t::middle_center);
  cv.setTextColor(C::TEXT);
  cv.drawString(toastMsg.c_str(), SCR_W / 2, y + 9);
}

// Egysoros szovegbevitel
struct LineInput {
  String s;
  bool masked = false;
  int maxLen = 64;
  // true, ha a billentyut feldolgozta
  bool key(const Key& k) {
    if (k.del) { if (s.length()) s.remove(s.length() - 1); return true; }
    if (k.printable() && (int)s.length() < maxLen) { s += k.ch; return true; }
    return false;
  }
  void draw(int x, int y, int w, bool showMasked) {
    cv.fillRoundRect(x, y, w, 20, 5, C::BG0);
    cv.drawRoundRect(x, y, w, 20, 5, C::ACC);
    String v = s;
    if (masked && !showMasked) { v = ""; for (unsigned i = 0; i < s.length(); i++) v += '*'; }
    int maxc = (w - 12) / 8;
    if ((int)v.length() > maxc) v = v.substring(v.length() - maxc);
    cv.setFont(F_MONO);
    cv.setTextDatum(lgfx::textdatum_t::top_left);
    cv.setTextColor(C::TEXT);
    cv.drawString(v.c_str(), x + 6, y + 2);
    if ((millis() / 500) % 2) cv.fillRect(x + 6 + v.length() * 8, y + 3, 2, 14, C::ACC);
  }
};

static String fmtSize(uint64_t b) {
  char t[24];
  if (b < 1024) snprintf(t, sizeof(t), "%u B", (unsigned)b);
  else if (b < 1024ULL * 1024) snprintf(t, sizeof(t), "%.1f KB", b / 1024.0);
  else if (b < 1024ULL * 1024 * 1024) snprintf(t, sizeof(t), "%.1f MB", b / 1048576.0);
  else snprintf(t, sizeof(t), "%.2f GB", b / 1073741824.0);
  return String(t);
}

static String baseName(const String& p) {
  int s = p.lastIndexOf('/');
  return s >= 0 ? p.substring(s + 1) : p;
}

// ---------------------------------------------------------------- app alap
struct App {
  virtual const char* title() = 0;
  virtual void enter() {}
  virtual void leave() {}
  virtual bool onKey(const Key& k) = 0;   // false = vissza az asztalra
  virtual void update() {}
  virtual void draw() = 0;
  virtual bool keepAwake() { return false; }
  virtual ~App() {}
};
static App* g_next = nullptr;   // app-valtas kerese
