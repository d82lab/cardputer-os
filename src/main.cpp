// =====================================================================
//  D82 Air for Cardputer  (M5Stack Cardputer / Cardputer ADV)
//  (c) 2026 Dudik László / .D82lab - d82lab.hu - info.d82lab@gmail.com
//  Ingyenes, nem üzleti célú hobbiprojekt.
// =====================================================================
#include "core.h"
#include "ui.h"
#include "app_notes.h"
#include "app_tools.h"
#include "app_files.h"
#include "app_wifi.h"
#include "app_snake.h"
#include "app_system.h"
#include "app_mesh.h"
#include "app_radio.h"
#include "app_extra.h"

static NotesApp    appNotes;
static CalcApp     appCalc;
static FilesApp    appFiles;
static WifiApp     appWifi;
static ClockApp    appClock;
static SnakeApp    appSnake;
static SettingsApp appSettings;
static AboutApp    appAbout;
static BleRadarApp appBle;
static IrApp       appIr;
static SpectrumApp appSpectrum;
static LevelApp    appLevel;
static MatrixApp   appMatrix;

struct Entry { const char* name; int icon; uint16_t col; App* app; };
#define N_APPS 14
static Entry ENTRIES[N_APPS] = {
  {"Mesh (C6L)",  IC_MESH,     rgb(200, 40, 90),  &appMesh},
  {"Jegyzet",     IC_NOTES,    rgb(34, 110, 230), &appNotes},
  {"Számológép",  IC_CALC,     rgb(230, 110, 30), &appCalc},
  {"Fájlok",      IC_FILES,    rgb(30, 160, 140), &appFiles},
  {"WiFi",        IC_WIFI,     rgb(0, 150, 220),  &appWifi},
  {"BLE radar",   IC_BLE,      rgb(30, 90, 210),  &appBle},
  {"IR távirányító", IC_IR,    rgb(170, 30, 40),  &appIr},
  {"Spektrum",    IC_SPECTRUM, rgb(0, 110, 130),  &appSpectrum},
  {"Vízmérték",   IC_LEVEL,    rgb(60, 130, 60),  &appLevel},
  {"Óra",         IC_CLOCK,    rgb(120, 80, 220), &appClock},
  {"Kígyó",       IC_SNAKE,    rgb(40, 170, 70),  &appSnake},
  {"Mátrix",      IC_MATRIX,   rgb(10, 40, 30),   &appMatrix},
  {"Beállítások", IC_SETTINGS, rgb(90, 100, 125), &appSettings},
  {"Névjegy",     IC_ABOUT,    rgb(20, 60, 120),  &appAbout},
};

// ------------------------------------------------------------ asztal (indító)
struct Star { float x, y, v; uint8_t b; };
static Star stars[48];
static void initStars() {
  for (auto& st : stars) { st.x = random(SCR_W); st.y = BAR_H + 1 + random(HINT_Y - BAR_H - 2); st.v = 0.2f + random(100) / 80.0f; st.b = 60 + random(180); }
}
static void drawStars() {
  for (auto& st : stars) {
    st.x -= st.v;
    if (st.x < 0) { st.x = SCR_W; st.y = BAR_H + 1 + random(HINT_Y - BAR_H - 2); }
    uint8_t b = st.b * (0.5f + st.v / 3);
    cv.drawPixel((int)st.x, (int)st.y, rgb(b / 2, b * 3 / 4, b));
    if (st.v > 1.2f) cv.drawPixel((int)st.x + 1, (int)st.y, rgb(b / 4, b / 3, b / 2));
  }
}

struct Launcher : App {
  int sel = 0, topRow = 0;
  float hx = 24, hy = 41;   // animalt kijelolo
  const char* title() override { return D82_NAME; }
  bool onKey(const Key& k) override {
    const int rows = (N_APPS + 4) / 5;
    int c = sel % 5, r = sel / 5;
    if (k.left)  { if (--sel < 0) sel = N_APPS - 1; }
    if (k.right) { if (++sel >= N_APPS) sel = 0; }
    if (k.up)    { r = (r + rows - 1) % rows; sel = std::min(r * 5 + c, N_APPS - 1); }
    if (k.down)  { r = (r + 1) % rows; sel = std::min(r * 5 + c, N_APPS - 1); }
    if (k.ch >= '1' && k.ch <= '9') { int i = k.ch - '1'; if (i < N_APPS) { sel = i; g_next = ENTRIES[sel].app; } }
    if (k.ch == '0' && N_APPS >= 10) { sel = 9; g_next = ENTRIES[sel].app; }
    if (k.enter) g_next = ENTRIES[sel].app;
    return true;
  }
  void draw() override {
    drawBg();
    drawStars();
    cv.setFont(&fonts::FreeSansBold24pt7b);
    cv.setTextDatum(lgfx::textdatum_t::middle_center);
    cv.setTextColor(rgb(18, 32, 58));
    cv.drawString("D82", SCR_W / 2, 68);
    drawStatus(D82_NAME);
    int r = sel / 5;
    if (r < topRow) topRow = r;
    if (r > topRow + 1) topRow = r - 1;
    // kijelolo csuszik a cel fele, es lufikent "lelegzik"
    float tx = 24 + (sel % 5) * 48, ty = 41 + (r - topRow) * 53;
    hx += (tx - hx) * 0.35f; hy += (ty - hy) * 0.35f;
    float pulse = (sinf(millis() / 220.0f) + 1) / 2;
    int g = 22 + (int)(pulse * 3);
    cv.fillRoundRect(hx - g, hy - g, 2 * g, 2 * g, 12, rgb(10, 50 + pulse * 30, 80 + pulse * 40));
    cv.drawRoundRect(hx - g, hy - g, 2 * g, 2 * g, 12, C::ACC);
    cv.drawRoundRect(hx - g + 1, hy - g + 1, 2 * g - 2, 2 * g - 2, 11, C::ACC);
    for (int i = topRow * 5; i < N_APPS && i < (topRow + 2) * 5; i++) {
      int cx = 24 + (i % 5) * 48;
      int cy = 41 + (i / 5 - topRow) * 53;
      drawIcon(ENTRIES[i].icon, cx, cy - (i == sel ? (int)(pulse * 2) : 0), ENTRIES[i].col, false);
      if (i == 0 && meshStarted) {
        uint16_t un = mesh::totalUnread();
        if (un) {
          char b[4]; snprintf(b, sizeof(b), "%u", (unsigned)(un > 99 ? 99 : un));
          cv.fillCircle(cx + 15, cy - 15, 7, C::ACC2);
          txt(b, cx + 15, cy - 15, C::BLACK, &fonts::Font0, lgfx::textdatum_t::middle_center);
        }
        mesh::LinkState st = mesh::state();
        uint16_t c = st == mesh::L_READY ? C::OK : (st == mesh::L_IDLE ? C::LINE : C::ACC2);
        cv.fillCircle(cx, cy + 22, 2, c);
      }
    }
    // gorgetes jelzo
    const int rows = (N_APPS + 4) / 5;
    if (rows > 2) {
      for (int i = 0; i < rows; i++) cv.fillCircle(SCR_W - 3, 50 + i * 8, 2, (i >= topRow && i < topRow + 2) ? C::ACC : C::LINE);
    }
    cv.fillRect(0, HINT_Y, SCR_W, SCR_H - HINT_Y, C::PANEL);
    cv.drawFastHLine(0, HINT_Y, SCR_W, C::LINE);
    txt(ENTRIES[sel].name, 8, HINT_Y + 1, C::TEXT);
    txt("enter megnyit", SCR_W - 6, HINT_Y + 1, C::DIM, F_UI, lgfx::textdatum_t::top_right);
  }
};
static Launcher launcher;
static App* cur = &launcher;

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
  findLandscape();
  applyRotation();
  applyVolume();
  setenv("TZ", TZ_BUDAPEST, 1);
  tzset();
  bootScreen();
  lastInput = millis();
  launcher.enter();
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
