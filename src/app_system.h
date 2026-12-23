// D82 Air - Beállítások, Rendszerinfó, Névjegy (Impresszum, ÁSZF)
#pragma once
#include "core.h"
#include "ui.h"
#include "mesh.h"
void applyRotation();
extern const char* WALL_TXT[];
App* aboutAppPtr();

struct SettingsApp : App {
  int sel = 0, top = 0;
  bool info = false;
  int iscroll = 0;
  bool confirmWipe = false;
  enum { THEME, WALL, DASH, BRIGHT, SLEEP, FLIP, VOLUME, CLICK, AUTOWIFI, AUTOMESH, FORGET, INFO, ABOUT, RESTART, COUNT };
  static const int PAGE1 = 6;   // 1. lap: megjelenés, 2. lap: rendszer

  const char* title() override { return "Beállítások"; }
  void enter() override { info = false; confirmWipe = false; }

  void change(int d) {
    switch (sel) {
      case BRIGHT:   S.bright = constrain((int)S.bright + d, 0, 4); applyBrightness(); break;
      case VOLUME:   S.volume = constrain((int)S.volume + d, 0, 3); applyVolume(); beep(2600, 30); break;
      case CLICK:    S.click = !S.click; break;
      case AUTOWIFI: S.autoWifi = !S.autoWifi; break;
      case AUTOMESH: S.autoMesh = !S.autoMesh; break;
      case FLIP:     S.flip = !S.flip; applyRotation(); break;
      case THEME:    setTheme((S.theme + N_THEMES + d) % N_THEMES); break;
      case WALL:     S.wall = (S.wall + 5 + d) % 5; break;
      case DASH:     S.dashHome = !S.dashHome; break;
      case SLEEP:    S.sleepIdx = (S.sleepIdx + 4 + d) % 4; break;
      default: return;
    }
    saveSettings();
  }
  std::vector<String> infoLines() {
    std::vector<String> v;
    char b[64];
    v.push_back(String("Rendszer: ") + D82_NAME + " v" D82_VERSION);
    snprintf(b, sizeof(b), "Chip: %s rev%d, %d mag, %u MHz", ESP.getChipModel(), ESP.getChipRevision(), ESP.getChipCores(), (unsigned)ESP.getCpuFreqMHz());
    v.push_back(b);
    v.push_back("Flash: " + fmtSize(ESP.getFlashChipSize()));
    v.push_back("Szabad RAM: " + fmtSize(ESP.getFreeHeap()));
    v.push_back("Program: " + fmtSize(ESP.getSketchSize()) + " / " + fmtSize(ESP.getSketchSize() + ESP.getFreeSketchSpace()));
    if (sdOk) v.push_back("SD: " + fmtSize(SD.usedBytes()) + " / " + fmtSize(SD.totalBytes()));
    else v.push_back("SD: nincs kártya");
    v.push_back("WiFi: " + (WiFi.status() == WL_CONNECTED ? WiFi.SSID() + " (" + WiFi.localIP().toString() + ")" : String("nincs kapcsolat")));
    v.push_back("MAC: " + WiFi.macAddress());
    v.push_back(String("C6L: ") + mesh::stateText() + (mesh::hasSaved() ? " (" + mesh::savedName() + ")" : String("")));
    v.push_back(battLevel >= 0 ? "Akkumulátor: " + String(battLevel) + "%" : String("Akkumulátor: ismeretlen"));
    uint32_t s = millis() / 1000;
    snprintf(b, sizeof(b), "Üzemidő: %u ó %u p %u mp", (unsigned)(s / 3600), (unsigned)(s / 60 % 60), (unsigned)(s % 60));
    v.push_back(b);
    return v;
  }
  bool onKey(const Key& k) override {
    if (info) {
      if (k.esc || k.enter) info = false;
      if (k.up && iscroll > 0) iscroll--;
      if (k.down) iscroll++;
      return true;
    }
    if (confirmWipe) {
      if (k.enter) { S.ssid = ""; S.pass = ""; saveSettings(); WiFi.disconnect(); toast("Mentett WiFi törölve"); }
      confirmWipe = false;
      return true;
    }
    if (k.esc) return false;
    if (k.up)   sel = (sel + COUNT - 1) % COUNT;
    if (k.down) sel = (sel + 1) % COUNT;
    if (k.tab)  sel = sel < PAGE1 ? PAGE1 : 0;
    if (k.left)  change(-1);
    if (k.right) change(+1);
    if (k.enter) {
      if (sel == INFO) { info = true; iscroll = 0; }
      else if (sel == ABOUT) { g_next = aboutAppPtr(); }
      else if (sel == FORGET) confirmWipe = true;
      else if (sel == RESTART) {
        cv.fillScreen(C::BLACK); cv.pushSprite(0, 0);
        delay(200);
        ESP.restart();
      } else change(+1);
    }
    return true;
  }
  void draw() override {
    drawBg();
    if (info) {
      drawStatus("Rendszerinfó");
      auto v = infoLines();
      int maxS = std::max(0, (int)v.size() - 6);
      if (iscroll > maxS) iscroll = maxS;
      for (int i = 0; i < 6 && iscroll + i < (int)v.size(); i++) txt(v[iscroll + i], 8, BAR_H + 5 + i * 17, i % 2 ? C::DIM : C::TEXT);
      drawHint("; . görget   esc vissza");
      return;
    }
    bool p1 = sel < PAGE1;
    drawStatus(p1 ? "Beállítások · Megjelenés" : "Beállítások · Rendszer");
    String br;
    for (int i = 0; i < 5; i++) br += (i <= S.bright) ? "#" : "-";
    const char* L[COUNT] = {"Téma", "Asztali háttér", "Kezdőlap widgetekkel", "Fényerő", "Képernyő kikapcsolás", "Kép forgatása",
                            "Hangerő", "Billentyűhang", "WiFi auto-csatlakozás", "C6L auto-csatlakozás", "Mentett WiFi törlése", "Rendszerinfó", "Névjegy · Impresszum · ÁSZF", "Újraindítás"};
    String R[COUNT] = {THEMES[S.theme].name, WALL_TXT[S.wall], S.dashHome ? "Be" : "Ki", br, SLEEP_TXT[S.sleepIdx], S.flip ? "180°" : "Normál",
                       VOL_TXT[S.volume], S.click ? "Be" : "Ki", S.autoWifi ? "Be" : "Ki", S.autoMesh ? "Be" : "Ki", S.ssid.length() ? S.ssid : String("nincs"), ">", ">", ">"};
    int a0 = p1 ? 0 : PAGE1, b0 = p1 ? PAGE1 : COUNT;
    for (int i = a0; i < b0; i++) {
      int y = BAR_H + 3 + (i - a0) * 13;
      bool s = i == sel;
      if (s) { cv.fillRoundRect(3, y, 232, 13, 3, C::PANEL2); cv.fillRoundRect(3, y + 2, 3, 9, 1, C::ACC); }
      txt(L[i], 10, y + 1, s ? C::TEXT : C::DIM, &fonts::efontJA_10);
      txt(R[i], 230, y + 1, s ? C::ACC : C::DIM, &fonts::efontJA_10, lgfx::textdatum_t::top_right);
    }
    if (p1) {   // téma-előnézet
      for (int k = 0; k < N_THEMES; k++) cv.fillRoundRect(150 + k * 14, 100, 12, 12, 3, k == S.theme ? C::TEXT : rgb(THEMES[k].c[7][0], THEMES[k].c[7][1], THEMES[k].c[7][2]));
    }
    if (confirmWipe) {
      drawPanelBox(30, 40, 180, 44);
      txt("Törlöd a mentett WiFi-t?", SCR_W / 2, 48, C::TEXT, F_UI, lgfx::textdatum_t::top_center);
      txt("enter igen / bármi más mégse", SCR_W / 2, 64, C::DIM, F_UI, lgfx::textdatum_t::top_center);
    }
    drawHint(", / állít  enter választ  tab lap  esc");
  }
};

// ------------------------------------------------------------ Névjegy
static const char* IMPRESSZUM_TXT =
  "Impresszum\n"
  "Készítő és üzemeltető: Dudik László (magánszemély)\n"
  "Lakóhely: Tényő\n"
  "E-mail: info.d82lab@gmail.com\n"
  "Web: d82lab.hu\n"
  "A D82 Air ingyenes, nem üzleti célú hobbiprojekt. Vállalkozás nem áll mögötte, ezért cégadatok nincsenek.";

static const char* ASZF_TXT =
  "Felhasználási feltételek (ÁSZF)\n"
  "1. A D82 Air díjmentesen, magáncélra használható.\n"
  "2. A szoftver \"ahogy van\" állapotban érhető el, garancia nélkül. Az esetleges adatvesztésért (pl. az SD-kártyán) a készítő nem vállal felelősséget.\n"
  "3. Adatkezelés: a program nem gyűjt és nem küld el semmilyen adatot. A jegyzetek az SD-kártyán, a beállítások és a WiFi-jelszó az eszköz belső memóriájában maradnak.\n"
  "4. Internetet csak a WiFi-kapcsolat és a pontos idő (NTP) lekérése használ. A Mesh app Bluetooth-on a saját Meshtastic node-oddal (pl. C6L) kommunikál; az üzenetek a LoRa rádióhálózaton mennek tovább.\n"
  "5. Kérdés, hibabejelentés: info.d82lab@gmail.com";

struct AboutApp : App {
  int page = 0, scroll = 0;
  const char* title() override { return "Névjegy"; }
  void enter() override { page = 0; scroll = 0; }
  bool onKey(const Key& k) override {
    if (k.esc) return false;
    if (k.right || k.tab) { page = (page + 1) % 3; scroll = 0; }
    if (k.left) { page = (page + 2) % 3; scroll = 0; }
    if (k.up && scroll > 0) scroll--;
    if (k.down) scroll++;
    return true;
  }
  void draw() override {
    drawBg();
    const char* names[3] = {"Névjegy", "Impresszum", "ÁSZF"};
    char t[40];
    snprintf(t, sizeof(t), "%s  (%d/3)", names[page], page + 1);
    drawStatus(t);
    if (page == 0) {
      drawLogo(SCR_W / 2, 52, true);
      drawAirMark(SCR_W / 2, 60);
      txt("for Cardputer  v" D82_VERSION, SCR_W / 2, 84, C::DIM, F_UI, lgfx::textdatum_t::top_center);
      txt("© 2026 Dudik László · .D82lab", SCR_W / 2, 100, C::TEXT, F_UI, lgfx::textdatum_t::top_center);
    } else {
      auto lines = wrapText(hu(page == 1 ? IMPRESSZUM_TXT : ASZF_TXT), 226);
      int rows = 6;
      int maxS = std::max(0, (int)lines.size() - rows);
      if (scroll > maxS) scroll = maxS;
      for (int i = 0; i < rows && scroll + i < (int)lines.size(); i++) {
        bool head = (scroll + i == 0);
        cv.setFont(F_UI);
        cv.setTextDatum(lgfx::textdatum_t::top_left);
        cv.setTextColor(head ? C::ACC : C::TEXT);
        cv.drawString(lines[scroll + i].c_str(), 7, BAR_H + 4 + i * 17);
      }
    }
    drawHint(", / lapoz   ; . görget   esc vissza");
  }
};
