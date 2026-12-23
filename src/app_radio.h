// D82 Air - BLE radar (Bluetooth eszközkereső) és IR távirányító (Samsung TV)
#pragma once
#include "soc/gpio_reg.h"
#include "core.h"
#include <NimBLEDevice.h>
#include <mutex>
#include "mesh.h"
#include "app_mesh.h"

// ------------------------------------------------------------ BLE radar
struct BleDev { std::string addr, name; int rssi; uint32_t seen; uint16_t mfg; };
static std::vector<BleDev> s_ble;
static std::mutex s_bleMx;

class RadarCB : public NimBLEScanCallbacks {
  void onResult(const NimBLEAdvertisedDevice* d) override {
    std::lock_guard<std::mutex> lk(s_bleMx);
    std::string a = d->getAddress().toString();
    std::string n = d->getName();
    uint16_t mfg = 0;
    if (d->haveManufacturerData()) {
      std::string m = d->getManufacturerData();
      if (m.size() >= 2) mfg = (uint8_t)m[0] | ((uint8_t)m[1] << 8);
    }
    for (auto& x : s_ble) {
      if (x.addr == a) {
        x.rssi = d->getRSSI(); x.seen = millis();
        if (!n.empty()) x.name = n;
        if (mfg) x.mfg = mfg;
        return;
      }
    }
    if (s_ble.size() < 120) s_ble.push_back({a, n, d->getRSSI(), millis(), mfg});
  }
  void onScanEnd(const NimBLEScanResults&, int) override {}
};
static RadarCB s_radarCB;

static const char* mfgName(uint16_t id) {
  switch (id) {
    case 0x004C: return "Apple";
    case 0x0075: return "Samsung";
    case 0x0006: return "Microsoft";
    case 0x00E0: return "Google";
    case 0x0157: return "Huami";
    case 0x038F: return "Xiaomi";
    case 0x0059: return "Nordic";
    case 0x02E5: return "Espressif";
    case 0x0087: return "Garmin";
    case 0x00D2: return "Bose";
    case 0x012D: return "Sony";
    case 0x0310: return "JBL";
    default: return nullptr;
  }
}

struct BleRadarApp : App {
  int sel = 0, top = 0;
  bool scanning = false;
  uint32_t lastStart = 0;
  const char* title() override { return "BLE radar"; }

  void startScan() {
    if (mesh::state() == mesh::L_SCANNING) mesh::stopScan();
    NimBLEScan* sc = NimBLEDevice::getScan();
    if (sc->isScanning()) sc->stop();
    sc->setScanCallbacks(&s_radarCB, true);   // ismetlodo talalatok: frissul az RSSI
    sc->setActiveScan(true);
    sc->setInterval(100);
    sc->setWindow(90);
    sc->start(6000, false, true);
    scanning = true;
    lastStart = millis();
  }
  void enter() override {
    meshStart();
    { std::lock_guard<std::mutex> lk(s_bleMx); s_ble.clear(); }
    sel = top = 0;
    startScan();
  }
  void leave() override {
    NimBLEScan* sc = NimBLEDevice::getScan();
    if (sc->isScanning()) sc->stop();
    scanning = false;
  }
  void update() override {
    // folyamatos radar: 6 mp-es korok
    if (scanning && millis() - lastStart > 6500) startScan();
  }
  bool onKey(const Key& k) override {
    if (k.esc) return false;
    if (k.ch == ' ' || k.tab) { scanning = !scanning; if (scanning) startScan(); else NimBLEDevice::getScan()->stop(); }
    if (k.del) { std::lock_guard<std::mutex> lk(s_bleMx); s_ble.clear(); sel = top = 0; }
    int n;
    { std::lock_guard<std::mutex> lk(s_bleMx); n = s_ble.size(); }
    if (n) {
      if (k.up) sel = (sel + n - 1) % n;
      if (k.down) sel = (sel + 1) % n;
    }
    return true;
  }
  void draw() override {
    drawBg();
    std::vector<BleDev> v;
    { std::lock_guard<std::mutex> lk(s_bleMx); v = s_ble; }
    std::sort(v.begin(), v.end(), [](const BleDev& a, const BleDev& b) { return a.rssi > b.rssi; });
    char t[40];
    snprintf(t, sizeof(t), "BLE radar  %u eszköz", (unsigned)v.size());
    drawStatus(t);
    if (v.empty()) {
      txt(scanning ? "Keresés..." : "Szünetel (space: indít)", SCR_W / 2, 50, C::DIM, F_UI, lgfx::textdatum_t::top_center);
    } else {
      if (sel >= (int)v.size()) sel = v.size() - 1;
      std::vector<String> L, R;
      for (auto& d : v) {
        String nm = d.name.length() ? String(d.name.c_str()) : String(d.addr.c_str());
        const char* m = mfgName(d.mfg);
        if (m && !d.name.length()) nm = String(m) + " " + String(d.addr.c_str()).substring(9);
        bool old = millis() - d.seen > 15000;
        L.push_back(nm + (old ? "  (régi)" : ""));
        R.push_back(String(d.rssi) + " dBm");
      }
      drawList(L, sel, top, BAR_H + 4, 6, &R);
      // radar-szerű erosseg-csik a kijelolt eszkozhoz
    }
    int t2 = (millis() / 10) % 240;
    if (scanning) cv.fillRect(t2, HINT_Y - 2, 30, 2, C::ACC);
    drawHint(scanning ? "space szünet   del lista törlés   esc" : "space indít   del lista törlés   esc");
  }
};

// ------------------------------------------------------------ IR tavirányito
// Cardputer / Cardputer ADV IR LED: GPIO44. Samsung32 protokoll (Samsung TV, cím 0x07).
#define D82_IR_PIN 44

// Az IR jelet GPIO bit-bang adja (ciklusszámlálós időzítéssel), nem LEDC-vel:
// a LEDC csatorna ütközhetett a kijelző háttérvilágítás-PWM-jével / az UART0 RX lábbal,
// ami lefagyasztotta a rendszert. Így nincs semmilyen periféria-foglalás.
static bool irReady = false;
static uint32_t irPeriod = 0, irOn = 0, irCpm = 240;
static void irBegin() {
  if (irReady) return;
  pinMode(D82_IR_PIN, OUTPUT);
  digitalWrite(D82_IR_PIN, LOW);
  irCpm = ESP.getCpuFreqMHz();
  irPeriod = irCpm * 1000000UL / 38000UL;   // 38 kHz vivő
  irOn = irPeriod / 3;                       // ~33% kitöltés
  irReady = true;
}
static inline void irHi() { REG_WRITE(GPIO_OUT1_W1TS_REG, 1UL << (D82_IR_PIN - 32)); }
static inline void irLo() { REG_WRITE(GPIO_OUT1_W1TC_REG, 1UL << (D82_IR_PIN - 32)); }
static inline void irMark(uint32_t us) {
  uint32_t start = ESP.getCycleCount(), total = us * irCpm, t = 0;
  while (t < total) {
    irHi();
    while (ESP.getCycleCount() - start < t + irOn) {}
    irLo();
    t += irPeriod;
    while (ESP.getCycleCount() - start < t) {}
  }
}
static inline void irSpace(uint32_t us) {
  irLo();
  if (!us) return;
  uint32_t start = ESP.getCycleCount(), total = us * irCpm;
  while (ESP.getCycleCount() - start < total) {}
}

static void irSamsung(uint8_t addr, uint8_t cmd) {
  irBegin();
  uint32_t data = (uint32_t)addr | ((uint32_t)addr << 8) | ((uint32_t)cmd << 16) | ((uint32_t)(uint8_t)~cmd << 24);
  irMark(4500); irSpace(4500);
  for (int i = 0; i < 32; i++) {
    irMark(560);
    irSpace((data >> i) & 1 ? 1690 : 560);
  }
  irMark(560);
  irSpace(0);
}
// NEC protokoll (sok olcsó TV, LED-szalag, hangprojektor)
static void irNEC(uint8_t addr, uint8_t cmd) {
  irBegin();
  uint32_t data = (uint32_t)addr | ((uint32_t)(uint8_t)~addr << 8) | ((uint32_t)cmd << 16) | ((uint32_t)(uint8_t)~cmd << 24);
  irMark(9000); irSpace(4500);
  for (int i = 0; i < 32; i++) {
    irMark(560);
    irSpace((data >> i) & 1 ? 1690 : 560);
  }
  irMark(560);
  irSpace(0);
}

struct IrBtn { const char* label; char key; uint8_t cmd; };
static const IrBtn SAMSUNG_BTNS[] = {
  {"Be/Ki", 'p', 0x02}, {"Forrás", 's', 0x01}, {"Hang+", '=', 0x07}, {"Hang-", '-', 0x0B},
  {"Némít", 'm', 0x0F}, {"Csat+", ']', 0x12}, {"Csat-", '[', 0x10}, {"Menü", 'n', 0x1A},
  {"Fel", ';', 0x60}, {"Le", '.', 0x61}, {"Bal", ',', 0x65}, {"Jobb", '/', 0x62},
  {"OK", '\n', 0x68}, {"Vissza", 'b', 0x58}, {"Hub", 'h', 0x79}, {"Kilép", 'x', 0x2D},
};
static const int N_IR = sizeof(SAMSUNG_BTNS) / sizeof(SAMSUNG_BTNS[0]);

struct IrApp : App {
  int sel = 0;
  int flash = -1;
  uint32_t flashUntil = 0;
  const char* title() override { return "IR távirányító"; }
  uint32_t lastSend = 0;
  void send(int i) {
    // nyomva tartott gombnál (ismétlés) ne küldjön sorozatban – ettől akadt meg minden
    if (millis() - lastSend < 300) return;
    irSamsung(0x07, SAMSUNG_BTNS[i].cmd);
    lastSend = millis();
    flash = i; flashUntil = millis() + 180;
  }
  bool onKey(const Key& k) override {
    if (k.esc) return false;
    // tab + nyilak: kijeloles mozgatasa a racson; kozvetlen gombok: lasd lent
    if (k.fn && k.fnArrow) {
      int c = sel % 4, r = sel / 4;
      if (k.left) c = (c + 3) % 4;
      if (k.right) c = (c + 1) % 4;
      if (k.up) r = (r + 3) % 4;
      if (k.down) r = (r + 1) % 4;
      sel = r * 4 + c;
      return true;
    }
    if (k.enter) {
      if (k.fn) send(sel);            // fn+enter: a kijelolt gomb
      else { sel = 12; send(12); }    // enter: OK
      return true;
    }
    if (k.del) { sel = 13; send(13); return true; }   // backspace: Vissza
    for (int i = 0; i < N_IR; i++) {
      if (SAMSUNG_BTNS[i].key == k.ch && k.ch) { sel = i; send(i); return true; }
    }
    return true;
  }
  void draw() override {
    drawBg();
    drawStatus("IR távirányító: Samsung TV");
    for (int i = 0; i < N_IR; i++) {
      int x = 4 + (i % 4) * 58, y = BAR_H + 4 + (i / 4) * 25;
      bool f = (i == flash && millis() < flashUntil);
      uint16_t bg = f ? C::ACC : (i == sel ? C::PANEL2 : C::PANEL);
      cv.fillRoundRect(x, y, 55, 22, 5, bg);
      cv.drawRoundRect(x, y, 55, 22, 5, i == 0 ? C::BAD : C::LINE);
      txt(SAMSUNG_BTNS[i].label, x + 27, y + 2, f ? C::BLACK : C::TEXT, F_UI, lgfx::textdatum_t::top_center);
      char kb[4];
      char kc = SAMSUNG_BTNS[i].key;
      if (kc == '\n') snprintf(kb, sizeof(kb), "ent"); else snprintf(kb, sizeof(kb), "%c", kc);
      if (i == 13) snprintf(kb, sizeof(kb), "del");
      txt(kb, x + 52, y + 13, C::DIM, &fonts::Font0, lgfx::textdatum_t::top_right);
    }
    drawHint("gomb = küldés   fn+nyíl választ   fn+enter küld");
  }
};
