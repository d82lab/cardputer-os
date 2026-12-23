// =====================================================================
//  D82 Air for Cardputer  (M5Stack Cardputer / Cardputer ADV)  v2.1
//  (c) 2026 Dudik László / .D82lab - d82lab.hu - info.d82lab@gmail.com
//  Ingyenes, nem üzleti célú hobbiprojekt.
// =====================================================================
#include "core.h"
#include "ui.h"
#include "net.h"
#include "app_notes.h"
#include "app_tools.h"
#include "app_files.h"
#include "app_wifi.h"
#include "app_system.h"
#include "app_mesh.h"
#include "app_radio.h"
#include "app_extra.h"
#include "app_info.h"
#include "app_netscope.h"
#include "app_maze.h"
#include "app_gator.h"
#include "app_scope.h"

static NotesApp    appNotes;
static CalcApp     appCalc;
static FilesApp    appFiles;
static WifiApp     appWifi;
static ClockApp    appClock;
static SettingsApp appSettings;
static AboutApp    appAbout;
static BleRadarApp appBle;
static IrApp       appIr;
static SpectrumApp appNoise;
static LevelApp    appLevel;
static MatrixApp   appMatrix;
static WeatherApp  appWeather;
static FxApp       appFx;
static NetScopeApp appNet;
static MazeApp     appMaze;
static GatorApp    appGator;
static ScopeApp    appScope;
App* aboutAppPtr() { return &appAbout; }

struct Entry { const char* name; int icon; uint16_t col; App* app; };
#define N_APPS 18
static Entry ENTRIES[N_APPS] = {
  {"Mesh (C6L)",     IC_MESH,     rgb(200, 40, 90),  &appMesh},
  {"NetScope",       IC_NETSCOPE, rgb(0, 120, 90),   &appNet},
  {"Időjárás",       IC_WEATHER,  rgb(40, 120, 220), &appWeather},
  {"Árfolyam",       IC_FX,       rgb(30, 140, 70),  &appFx},
  {"WiFi",           IC_WIFI,     rgb(0, 150, 220),  &appWifi},
  {"Jegyzet",        IC_NOTES,    rgb(34, 110, 230), &appNotes},
  {"Számológép",     IC_CALC,     rgb(230, 110, 30), &appCalc},
  {"Fájlok",         IC_FILES,    rgb(30, 160, 140), &appFiles},
  {"BLE radar",      IC_BLE,      rgb(30, 90, 210),  &appBle},
  {"IR távirányító", IC_IR,       rgb(170, 30, 40),  &appIr},
  {"Zajmérő",        IC_SPECTRUM, rgb(0, 110, 130),  &appNoise},
  {"Vízmérték",      IC_LEVEL,    rgb(60, 130, 60),  &appLevel},
  {"Óra",            IC_CLOCK,    rgb(120, 80, 220), &appClock},
  {"Labirintus 3D",  IC_MAZE,     rgb(150, 60, 200), &appMaze},
  {"Gator",          IC_GATOR,    rgb(20, 120, 60),  &appGator},
  {"Mátrix",         IC_MATRIX,   rgb(10, 40, 30),   &appMatrix},
  {"Beállítások",    IC_SETTINGS, rgb(90, 100, 125), &appSettings},
  {"Oszcilloszkóp",  IC_SCOPE,    rgb(20, 90, 50),   &appScope},
};

// ------------------------------------------------------------ élő háttérképek
const char* WALL_TXT[] = {"Csillagmező", "Hálózat", "Aurora", "Rács-szintwave", "Sima"};
static const int N_WALLS = 5;
struct Star { float x, y, v; uint8_t b; };
static Star stars[48];
static void initStars() {
  for (auto& st : stars) { st.x = random(SCR_W); st.y = random(SCR_H); st.v = 0.2f + random(100) / 80.0f; st.b = 60 + random(180); }
}
static void drawWall() {
  drawBg();
  uint32_t t = millis();
  uint8_t ar, ag, ab; themeRGB(S.theme, 7, ar, ag, ab);
  switch (S.wall) {
    case 0:
      for (auto& st : stars) {
        st.x -= st.v;
        if (st.x < 0) { st.x = SCR_W; st.y = random(SCR_H); }
        uint8_t b = st.b * (0.5f + st.v / 3);
        cv.drawPixel((int)st.x, (int)st.y, rgb(b / 2, b * 3 / 4, b));
        if (st.v > 1.2f) cv.drawPixel((int)st.x + 1, (int)st.y, rgb(b / 4, b / 3, b / 2));
      }
      break;
    case 1: {   // hálózat: mozgó pontok, közeliek összekötve
      static float px[18], py[18], vx[18], vy[18]; static bool init = false;
      if (!init) { for (int i = 0; i < 18; i++) { px[i] = random(SCR_W); py[i] = random(SCR_H); vx[i] = (random(100) - 50) / 80.0f; vy[i] = (random(100) - 50) / 80.0f; } init = true; }
      for (int i = 0; i < 18; i++) {
        px[i] += vx[i]; py[i] += vy[i];
        if (px[i] < 0 || px[i] > SCR_W) vx[i] = -vx[i];
        if (py[i] < 0 || py[i] > SCR_H) vy[i] = -vy[i];
      }
      for (int i = 0; i < 18; i++) for (int j = i + 1; j < 18; j++) {
        float d = hypotf(px[i] - px[j], py[i] - py[j]);
        if (d < 60) { int k = (60 - d) * 3; cv.drawLine(px[i], py[i], px[j], py[j], rgb(ar * k / 400, ag * k / 400, ab * k / 400)); }
      }
      for (int i = 0; i < 18; i++) cv.fillCircle(px[i], py[i], 1, rgb(ar / 2, ag / 2, ab / 2));
      break;
    }
    case 2:   // aurora szalagok
      for (int x = 0; x < SCR_W; x += 2) {
        for (int b = 0; b < 3; b++) {
          float y = 40 + b * 22 + sinf(x * 0.03f + t / (900.0f + b * 300) + b) * 12 + sinf(x * 0.011f - t / 1700.0f) * 8;
          int k = 60 - b * 15;
          cv.drawFastVLine(x, y, 10, rgb(ar * k / 255, ag * k / 255 + 10, ab * k / 255));
        }
      }
      break;
    case 3: {   // retró rács
      const int hz = 70;
      for (int i = 0; i < 9; i++) {
        float z = i + 1 - (t % 1000) / 1000.0f;
        int y = hz + (int)(65.0f / z * 0.9f);
        if (y < SCR_H) cv.drawFastHLine(0, y, SCR_W, rgb(ar / 3, ag / 3, ab / 3));
      }
      for (int i = -8; i <= 8; i++) cv.drawLine(120 + i * 8, hz, 120 + i * 40, SCR_H + 10, rgb(ar / 4, ag / 4, ab / 4));
      break;
    }
    default: break;
  }
}

// ------------------------------------------------------------ indító: kategóriák (3x2) -> appok (3x2), görgetés nélkül
struct Cat { const char* name; int icon; uint16_t col; int8_t apps[6]; };
static const Cat CATS[6] = {
  {"Kommunikáció", IC_MESH,     rgb(200, 40, 90),  {0, 4, -1, -1, -1, -1}},
  {"Hálózat",      IC_NETSCOPE, rgb(0, 120, 90),   {1, 8, 9, -1, -1, -1}},
  {"Infó",         IC_WEATHER,  rgb(40, 120, 220), {2, 3, 12, -1, -1, -1}},
  {"Eszközök",     IC_CALC,     rgb(230, 110, 30), {5, 6, 7, 10, 11, 17}},
  {"Játékok",      IC_MAZE,     rgb(150, 60, 200), {13, 14, 15, -1, -1, -1}},
  {"Beállítások",  IC_SETTINGS, rgb(90, 100, 125), {16, -1, -1, -1, -1, -1}},
};
static int catCount(int c) { int n = 0; for (int i = 0; i < 6; i++) if (CATS[c].apps[i] >= 0) n++; return n; }

struct Launcher : App {
  int cat = -1;        // -1 = kategóriák
  int sel = 0, csel = 0;
  float hx = 40, hy = 40;
  const char* title() override { return D82_NAME; }
  void enter() override { cat = -1; sel = csel; }
  bool onKey(const Key& k) override;
  void tile(int i, int icon, uint16_t col, const char* name, bool on, int badge) {
    int x = 4 + (i % 3) * 78, y = BAR_H + 4 + (i / 3) * 52;
    cv.fillRoundRect(x, y, 74, 48, 8, on ? C::PANEL2 : C::PANEL);
    if (on) { cv.drawRoundRect(x, y, 74, 48, 8, C::ACC); cv.drawRoundRect(x + 1, y + 1, 72, 46, 7, C::ACC); }
    float pulse = on ? (sinf(millis() / 220.0f) + 1) : 0;
    cv.setClipRect(x + 2, y + 2, 70, 44);
    drawIcon(icon, x + 37, y + 19 - (int)pulse, col, false);
    cv.clearClipRect();
    txt(name, x + 37, y + 36, on ? C::TEXT : C::DIM, &fonts::efontJA_10, lgfx::textdatum_t::top_center);
    if (badge > 0) {
      char b[4]; snprintf(b, sizeof(b), "%d", badge > 99 ? 99 : badge);
      cv.fillCircle(x + 66, y + 8, 6, C::ACC2);
      txt(b, x + 66, y + 8, C::BLACK, &fonts::Font0, lgfx::textdatum_t::middle_center);
    }
  }
  void draw() override {
    drawWall();
    int unread = meshStarted ? mesh::totalUnread() : 0;
    if (cat < 0) {
      drawStatus(D82_NAME);
      for (int i = 0; i < 6; i++) tile(i, CATS[i].icon, CATS[i].col, CATS[i].name, i == sel, i == 0 ? unread : 0);
      drawHint("enter megnyit   esc kezdőlap");
    } else {
      drawStatus(String(D82_NAME) + " · " + CATS[cat].name);
      for (int i = 0; i < 6; i++) {
        int e = CATS[cat].apps[i];
        if (e < 0) break;
        tile(i, ENTRIES[e].icon, ENTRIES[e].col, ENTRIES[e].name, i == sel, e == 0 ? unread : 0);
      }
      drawHint("enter megnyit   esc vissza");
    }
  }
};
static Launcher launcher;
struct Dashboard; extern Dashboard dashboard;

// ------------------------------------------------------------ kezdőlap (dashboard)
struct Dashboard : App {
  const char* title() override { return "Kezdőlap"; }
  bool onKey(const Key& k) override {
    if (k.ch >= '1' && k.ch <= '9') { int i = k.ch - '1'; if (i < N_APPS) g_next = ENTRIES[i].app; return true; }
    if (k.ch == 'w') { g_next = &appWeather; return true; }
    if (k.ch == 'a') { g_next = &appFx; return true; }
    if (k.ch == 'n') { g_next = &appNet; return true; }
    if (k.ch == 'm') { g_next = &appMesh; return true; }
    if (k.enter || k.tab || k.esc) { g_next = &launcher; return true; }
    return true;
  }
  void card(int x, int y, int w, int h, uint16_t acc) {
    cv.fillRoundRect(x, y, w, h, 6, C::PANEL);
    cv.drawRoundRect(x, y, w, h, 6, C::LINE);
    cv.fillRoundRect(x, y + 4, 3, h - 8, 1, acc);
  }
  void draw() override {
    drawWall();
    char b[48];
    struct tm t;
    bool tv = nowTm(t);
    // óra
    if (tv) snprintf(b, sizeof(b), "%02d:%02d", t.tm_hour, t.tm_min); else snprintf(b, sizeof(b), "--:--");
    txt(b, 6, 4, C::TEXT, &fonts::FreeSansBold24pt7b);
    if (tv) {
      snprintf(b, sizeof(b), "%02d", t.tm_sec);
      txt(b, 136, 12, C::ACC, &fonts::FreeSansBold9pt7b);
      // másodperc-gyűrű
      cv.fillArc(146, 39, 9, 7, 270, 270 + t.tm_sec * 6, C::ACC);
      static const char* MS[12] = {"jan.", "febr.", "márc.", "ápr.", "máj.", "jún.", "júl.", "aug.", "szept.", "okt.", "nov.", "dec."};
      static const char* WD[7] = {"vasárnap", "hétfő", "kedd", "szerda", "csütörtök", "péntek", "szombat"};
      snprintf(b, sizeof(b), "%s %d., %s", MS[t.tm_mon], t.tm_mday, WD[t.tm_wday]);
      txt(b, 8, 45, C::DIM);
    } else txt("Nincs pontos idő – csatlakozz WiFi-hez", 8, 45, C::DIM, &fonts::efontJA_10);
    // időjárás
    const WeatherData& w = WX();
    if (w.ok) {
      drawWxIcon(w.code, 192, 22, 10);
      snprintf(b, sizeof(b), "%.0f°", w.temp);
      txt(b, 234, 30, C::TEXT, &fonts::FreeSansBold12pt7b, lgfx::textdatum_t::top_right);
      txt(w.city, 234, 50, C::DIM, &fonts::efontJA_10, lgfx::textdatum_t::top_right);
    } else txt(WiFi.status() == WL_CONNECTED ? "betöltés..." : "nincs WiFi", 234, 20, C::DIM, &fonts::efontJA_10, lgfx::textdatum_t::top_right);
    // kártyák
    const int cy = 64, ch = 52;
    card(4, cy, 74, ch, C::ACC2);
    txt("EUR / HUF", 12, cy + 4, C::DIM, &fonts::efontJA_10);
    const FxData& f = FX();
    if (f.ok) {
      snprintf(b, sizeof(b), "%.1f", f.eur); txt(b, 12, cy + 17, C::TEXT, &fonts::FreeSansBold9pt7b);
      if (f.histN > 2) {   // mini grafikon
        float mn = 1e9, mx = -1e9;
        for (int i = 0; i < f.histN; i++) { mn = std::min(mn, f.hist[i]); mx = std::max(mx, f.hist[i]); }
        if (mx - mn < 0.5f) mx = mn + 0.5f;
        for (int i = 1; i < f.histN; i++)
          cv.drawLine(12 + (i - 1) * 60 / (f.histN - 1), cy + 47 - (int)((f.hist[i - 1] - mn) / (mx - mn) * 12),
                      12 + i * 60 / (f.histN - 1), cy + 47 - (int)((f.hist[i] - mn) / (mx - mn) * 12), C::ACC2);
      }
    } else {
      txt(WiFi.status() == WL_CONNECTED ? "betöltés..." : "nincs WiFi", 12, cy + 20, C::DIM, &fonts::efontJA_10);
      if (netErr.length()) txt(netErr.substring(0, 14), 12, cy + 34, C::BAD, &fonts::efontJA_10);
    }
    card(83, cy, 74, ch, C::ACC);
    txt("Mesh", 91, cy + 4, C::DIM, &fonts::efontJA_10);
    if (meshStarted) {
      mesh::LinkState st = mesh::state();
      uint16_t un = mesh::totalUnread();
      if (un) { snprintf(b, sizeof(b), "%u új üz.", (unsigned)un); txt(b, 91, cy + 17, C::ACC2, &fonts::FreeSansBold9pt7b); }
      else txt(st == mesh::L_READY ? "Online" : (st == mesh::L_IDLE ? "Nincs" : "Kapcs..."), 91, cy + 17, st == mesh::L_READY ? C::OK : C::DIM, &fonts::FreeSansBold9pt7b);
      txt(mesh::hasSaved() ? mesh::savedName() : String("—"), 91, cy + 36, C::DIM, &fonts::efontJA_10);
    }
    card(162, cy, 74, ch, C::OK);
    txt("Rendszer", 170, cy + 4, C::DIM, &fonts::efontJA_10);
    if (battLevel >= 0) snprintf(b, sizeof(b), "%d%%", battLevel); else snprintf(b, sizeof(b), "—");
    txt(b, 170, cy + 17, C::TEXT, &fonts::FreeSansBold9pt7b);
    drawBatt(212, cy + 21, battLevel);
    txt(WiFi.status() == WL_CONNECTED ? WiFi.localIP().toString() : String("WiFi ki"), 170, cy + 36, C::DIM, &fonts::efontJA_10);
    cv.fillRect(0, HINT_Y, SCR_W, SCR_H - HINT_Y, C::PANEL);
    cv.drawFastHLine(0, HINT_Y, SCR_W, C::LINE);
    txt("enter: appok   1-9: gyorsindítás", SCR_W / 2, HINT_Y + 1, C::DIM, F_UI, lgfx::textdatum_t::top_center);
  }
};
Dashboard dashboard;
static App* home() { return S.dashHome ? (App*)&dashboard : (App*)&launcher; }
static App* cur = &dashboard;

bool Launcher::onKey(const Key& k) {
  int n = cat < 0 ? 6 : catCount(cat);
  int c = sel % 3, r = sel / 3;
  if (k.left)  sel = (sel + n - 1) % n;
  if (k.right) sel = (sel + 1) % n;
  if (k.up || k.down) { int ns = (r == 0 ? 3 : 0) + c; if (ns < n) sel = ns; }
  if (k.enter) {
    if (cat < 0) {
      if (catCount(sel) == 1) g_next = ENTRIES[CATS[sel].apps[0]].app;
      else { csel = sel; cat = sel; sel = 0; }
    } else g_next = ENTRIES[CATS[cat].apps[sel]].app;
  }
  if (k.esc) {
    if (cat >= 0) { sel = cat; cat = -1; }
    else if (S.dashHome) g_next = &dashboard;
  }
  return true;
}

// ------------------------------------------------------------ hatterfeladatok
static uint32_t lastInput = 0, lastBg = 0, lastDraw = 0, lastBatt = 0;
static bool sleeping = false;

void wakeScreen() {
  lastInput = millis();
  if (sleeping) { sleeping = false; applyBrightness(); }
}

// Fekvo tajolas keresese (a Ghostline-bol: az ADV mas alap-tajolassal is indulhat)
static uint8_t landRot[2] = {1, 3};
static void findLandscape() {
  auto& d = M5Cardputer.Display;
  int n = 0;
  uint8_t found[4];
  for (uint8_t r = 0; r < 4; r++) { d.setRotation(r); if (d.width() > d.height()) found[n++] = r; }
  if (n >= 2) {
    if (found[1] == 1) { landRot[0] = found[1]; landRot[1] = found[0]; }
    else { landRot[0] = found[0]; landRot[1] = found[1]; }
  }
}
void applyRotation() { M5Cardputer.Display.setRotation(landRot[S.flip ? 1 : 0]); }

static void readBattery() {
  int lv = M5.Power.getBatteryLevel();
  battLevel = (lv >= 0 && lv <= 100) ? lv : -1;
}

static void background() {
  uint32_t now = millis();
  if (now - lastBg < 1000) return;
  lastBg = now;
  if (!ntpStarted && WiFi.status() == WL_CONNECTED) {
    configTzTime(TZ_BUDAPEST, "pool.ntp.org", "time.google.com");
    ntpStarted = true;
  }
  if (now - lastBatt > 10000) { readBattery(); lastBatt = now; }
  uint32_t lim = SLEEP_MS[S.sleepIdx];
  if (!sleeping && lim && !cur->keepAwake() && now - lastInput > lim) {
    sleeping = true;
    M5Cardputer.Display.setBrightness(0);
  }
}

// ------------------------------------------------------------ inditas
static void bootScreen() {
  cv.fillScreen(C::BLACK);
  drawLogo(SCR_W / 2, 72, true);
  drawAirMark(SCR_W / 2, 82);
  cv.pushSprite(0, 0);
  uint32_t t0 = millis();
  for (int i = 0; i <= 10; i++) {   // gyors felvilagositas
    M5Cardputer.Display.setBrightness(BRIGHT_LV[S.bright] * i / 10);
    delay(22);
  }
  // SD + WiFi inditasa, mikozben a logo latszik
  SPI.begin(D82_SD_SCK, D82_SD_MISO, D82_SD_MOSI, D82_SD_CS);
  sdOk = SD.begin(D82_SD_CS, SPI, 25000000);
  if (S.autoWifi && S.ssid.length()) {
    WiFi.mode(WIFI_STA);
    WiFi.begin(S.ssid.c_str(), S.pass.c_str());
  }
  readBattery();
  // C6L: ha van mentett node, a hatterben csatlakozik
  meshStart();
  if (S.autoMesh && mesh::hasSaved()) mesh::connectSaved();
  initStars();
  // gyors fenycsik a logo alatt, amig az inditas tart
  while (millis() - t0 < 750) {
    int p = (millis() - t0) * 160 / 750;
    cv.fillRect(SCR_W / 2 - 80, 104, 160, 2, rgb(16, 26, 46));
    cv.fillRect(SCR_W / 2 - 80, 104, p, 2, C::ACC);
    cv.pushSprite(0, 0);
    delay(15);
  }
}

void setup() {
  auto cfg = M5.config();
  M5Cardputer.begin(cfg, true);
  M5Cardputer.Display.setBrightness(0);
  cv.setColorDepth(16);
  cv.createSprite(SCR_W, SCR_H);
  loadSettings();
  setTheme(S.theme);
  findLandscape();
  applyRotation();
  applyVolume();
  setenv("TZ", TZ_BUDAPEST, 1);
  tzset();
  bootScreen();
  lastInput = millis();
  netStart();
  cur = home();
  cur->enter();
}

void loop() {
  M5Cardputer.update();
  Key k;
  if (pollKey(k)) {
    lastInput = millis();
    if (sleeping) {
      sleeping = false;
      applyBrightness();      // az ebreszto billentyu nem jut el az appig
    } else {
      if (S.click) beep(3600, 6);
      if (!cur->onKey(k)) {
        cur->leave();
        cur = &launcher;
        cur->enter();
      }
      if (g_next) {
        cur->leave();
        cur = g_next;
        g_next = nullptr;
        cur->enter();
      }
    }
  }
  meshBackground();
  gatorTick();
  cur->update();
  background();
  if (!sleeping && millis() - lastDraw >= 33) {
    lastDraw = millis();
    cur->draw();
    drawToast();
    cv.pushSprite(0, 0);
  }
  delay(1);
}
