// D82 Air - .D82 GATOR: krokodilos virtuális kedvenc (fejlődés, érmék, 2 minijáték, bolt)
// Az idő csak bekapcsolt állapotban telik (a rendszer háttérben számol).
// (c) 2026 Dudik László / .D82lab
#pragma once
#include "core.h"

namespace gator {
struct Pet {
  char name[16] = "Gator";
  uint32_t ageSec = 0;
  float hunger = 80, happy = 80, clean = 90, health = 100, energy = 90;
  uint8_t stage = 0;          // 0 tojás, 1 bébi, 2 kölyök, 3 felnőtt, 4 öreg bölcs
  bool asleep = false, sick = false;
  uint8_t poops = 0;
  uint32_t coins = 20;
  uint16_t games = 0;
  uint16_t care = 0;          // gondozási pontok
  uint8_t bgOwned = 1, bg = 0; // hátterek (bitmaszk)
  float weight = 1.2f;
  uint8_t speed = 1;          // idő sebessége 1/2/4
  bool alert = true;
};
static Pet P;
static bool loaded = false;
static uint32_t lastTick = 0, lastSave = 0, lastAlert = 0;
static String note; static uint32_t noteUntil = 0;
static const char* STAGE_TXT[] = {"Tojás", "Bébi", "Kölyök", "Felnőtt", "Öreg bölcs"};
static const uint32_t STAGE_AT[] = {0, 120, 1800, 7200, 28800};   // mp (bekapcsolt idő)
static const char* BG_TXT[] = {"Mocsár", "Strand", "Éjszaka", "Dzsungel", "Űr"};
static const uint16_t BG_PRICE[] = {0, 30, 40, 60, 100};

static void say(const String& s) { note = s; noteUntil = millis() + 2500; }
static void load() {
  if (loaded) return;
  loaded = true;
  if (prefs.getBytesLength("gt_pet") == sizeof(Pet)) prefs.getBytes("gt_pet", &P, sizeof(Pet));
  lastTick = millis();
}
static void save() { prefs.putBytes("gt_pet", &P, sizeof(Pet)); lastSave = millis(); }

static void tick() {
  load();
  uint32_t now = millis();
  if (now - lastTick < 1000) return;
  uint32_t secs = (now - lastTick) / 1000 * P.speed;
  lastTick = now;
  for (uint32_t s = 0; s < secs; s++) {
    P.ageSec++;
    if (P.stage == 0) { if (P.ageSec >= STAGE_AT[1]) { P.stage = 1; say("Hurrá! Kikelt!"); } continue; }
    float k = P.asleep ? 0.4f : 1.0f;
    P.hunger = std::max(0.0f, P.hunger - 0.012f * k);
    P.happy = std::max(0.0f, P.happy - 0.010f * k);
    P.clean = std::max(0.0f, P.clean - 0.006f * (1 + P.poops));
    if (P.asleep) { P.energy = std::min(100.0f, P.energy + 0.06f); if (P.energy >= 100) { P.asleep = false; say("Jó reggelt! Kipihente magát."); } }
    else P.energy = std::max(0.0f, P.energy - 0.008f);
    if (!P.asleep && esp_random() % 2400 == 0 && P.poops < 3) { P.poops++; say("Hoppá! Kakilt egyet..."); }
    if (!P.sick && (P.clean < 25 || P.hunger < 10) && esp_random() % 900 == 0) { P.sick = true; say(String(P.name) + " beteg lett! Adj neki gyógyszert."); }
    if (P.sick || P.hunger < 5) P.health = std::max(0.0f, P.health - 0.02f);
    else P.health = std::min(100.0f, P.health + 0.005f);
    for (int st = 4; st > P.stage; st--) if (P.ageSec >= STAGE_AT[st] && P.care >= st * 15) { P.stage = st; say(String(P.name) + " fejlődött!"); break; }
  }
  if (P.alert && P.stage && now - lastAlert > 120000 && (P.hunger < 20 || P.sick || P.happy < 15)) { lastAlert = now; if (S.volume) { beep(1400, 60); } }
  if (now - lastSave > 60000) save();
}
}  // namespace gator
static void gatorTick() { gator::tick(); }

struct GatorApp : App {
  enum Scr { HOME, MENU, FISH, JUMP, SHOP, STATS, SETT, NEWPET, NAME };
  Scr scr = HOME;
  int sel = 0;
  int score = 0;
  float px = 120, py = 0, pv = 0;
  struct Obj { float x, y, v; uint8_t kind; } objs[8]; int nObj = 0;
  uint32_t gT = 0, lastUs = 0;
  bool over = false;
  LineInput nameIn;
  const char* title() override { return "Gator"; }
  bool keepAwake() override { return scr == FISH || scr == JUMP; }
  void enter() override { gator::load(); scr = HOME; sel = 0; }
  void leave() override { gator::save(); }

  static const int NM = 8;
  const char* MENUI[NM] = {"Etetés", "Játsszunk!", "Tisztítás", "Gyógyszer", "Alvás / Ébresztő", "Bolt", "Állapot", "Beállítások"};

  void act(int i) {
    using namespace gator;
    if (P.stage == 0) { say("Még tojás – várj, hamarosan kikel!"); return; }
    if (P.asleep && i != 4) { say("Pszt! Alszik. Ébreszd fel előbb (Alvás)."); return; }
    switch (i) {
      case 0:
        if (P.hunger > 95) { say("Már tele van a pocakja!"); break; }
        P.hunger = std::min(100.0f, P.hunger + 30); P.weight += 0.1f; P.care++;
        { char b[48]; snprintf(b, sizeof(b), "Hal!  ·  Éhség +30  Boldogság %+d", 3); say(b); P.happy = std::min(100.0f, P.happy + 3); }
        beep(2200, 40); break;
      case 1:
        if (P.energy < 15) { say("Túl fáradt a játékhoz..."); break; }
        scr = MENU; sel = 100; break;   // minijáték-választó
      case 2:
        P.poops = 0; P.clean = 100; P.care++; say("Kitakarítva!"); beep(2600, 40); break;
      case 3:
        if (!P.sick) { say("Nem beteg – nem kéri a gyógyszert!"); break; }
        P.sick = false; P.health = std::min(100.0f, P.health + 30); P.care++; say("Meggyógyult! Köszöni."); break;
      case 4:
        P.asleep = !P.asleep; say(P.asleep ? "Jó éjt, aludj jól!" : "Ébresztő!"); break;
      case 5: scr = SHOP; sel = 0; break;
      case 6: scr = STATS; break;
      case 7: scr = SETT; sel = 0; break;
    }
    save();
  }
  void startGame(bool fish) {
    score = 0; nObj = 0; over = false; gT = millis(); lastUs = 0;
    px = 120; py = 0; pv = 0;
    scr = fish ? FISH : JUMP;
  }
  void endGame() {
    using namespace gator;
    over = true;
    int c = score / (scr == FISH ? 2 : 3);
    P.coins += c; P.games++; P.care += 2;
    P.happy = std::min(100.0f, P.happy + 20); P.energy = std::max(0.0f, P.energy - 10); P.hunger = std::max(0.0f, P.hunger - 5);
    char b[40]; snprintf(b, sizeof(b), "%d pont! +%d érme", score, c); say(b);
    save();
  }
  void update() override {
    uint32_t now = micros();
    float dt = lastUs ? (now - lastUs) / 1e6f : 0.016f; lastUs = now;
    if (dt > 0.05f) dt = 0.05f;
    if (over) return;
    if (scr == FISH) {
      if (nObj < 6 && esp_random() % 30 == 0) objs[nObj++] = {(float)(20 + esp_random() % 200), 16, 40.0f + score * 1.5f, (uint8_t)(esp_random() % 5 == 0)};
      for (int i = 0; i < nObj; i++) {
        objs[i].y += objs[i].v * dt;
        if (objs[i].y > 100 && fabsf(objs[i].x - px) < 20) {
          if (objs[i].kind) { beep(200, 200); endGame(); return; }
          score++; beep(2400, 20);
          objs[i] = objs[--nObj]; i--; continue;
        }
        if (objs[i].y > 130) { objs[i] = objs[--nObj]; i--; }
      }
      if (millis() - gT > 40000) endGame();
    } else if (scr == JUMP) {
      pv += 900 * dt; py += pv * dt; if (py > 0) { py = 0; pv = 0; }
      float sp = 90 + score * 4;
      if ((nObj == 0 || objs[nObj - 1].x < 140 - esp_random() % 60) && nObj < 6) objs[nObj++] = {250, 0, sp, (uint8_t)(esp_random() % 2)};
      for (int i = 0; i < nObj; i++) {
        objs[i].x -= sp * dt;
        if (objs[i].x < 52 && objs[i].x > 26 && py > -14) { beep(200, 200); endGame(); return; }
        if (objs[i].x < -10) { score++; objs[i] = objs[--nObj]; i--; }
      }
    }
  }
  bool onKey(const Key& k) override {
    using namespace gator;
    switch (scr) {
      case HOME:
        if (k.esc) return false;
        if (k.enter || k.tab) { scr = MENU; sel = 0; }
        if (k.ch >= '1' && k.ch <= '8') act(k.ch - '1');
        break;
      case MENU:
        if (sel >= 100) {   // minijáték-választó
          if (k.esc) { scr = HOME; break; }
          if (k.up || k.down) sel = sel == 100 ? 101 : 100;
          if (k.enter) startGame(sel == 100);
          break;
        }
        if (k.esc) { scr = HOME; break; }
        if (k.up) sel = (sel + NM - 1) % NM;
        if (k.down) sel = (sel + 1) % NM;
        if (k.left) sel = (sel + NM - 4) % NM;
        if (k.right) sel = (sel + 4) % NM;
        if (k.enter) { int s = sel; scr = HOME; act(s); }
        break;
      case FISH: case JUMP:
        if (over) { if (k.enter || k.esc) scr = HOME; break; }
        if (k.esc) { endGame(); break; }
        if (scr == FISH) { if (k.left) px = std::max(14.0f, px - 18); if (k.right) px = std::min(226.0f, px + 18); }
        if (scr == JUMP && (k.ch == ' ' || k.up || k.enter) && py >= 0) { pv = -330; beep(1600, 15); }
        break;
      case SHOP:
        if (k.esc) { scr = HOME; break; }
        if (k.up) sel = (sel + 4) % 5;
        if (k.down) sel = (sel + 1) % 5;
        if (k.enter) {
          if (P.bgOwned & (1 << sel)) { P.bg = sel; say(String("Új háttér: ") + BG_TXT[sel]); }
          else if (P.coins >= BG_PRICE[sel]) { P.coins -= BG_PRICE[sel]; P.bgOwned |= 1 << sel; P.bg = sel; say(String("Új háttér: ") + BG_TXT[sel]); }
          else say("Nincs elég érméd – játssz többet!");
          save();
        }
        break;
      case STATS: if (k.esc || k.enter) scr = HOME; break;
      case SETT:
        if (k.esc) { scr = HOME; break; }
        if (k.up) sel = (sel + 2) % 3;
        if (k.down) sel = (sel + 1) % 3;
        if (sel == 0 && (k.left || k.right || k.enter)) { P.speed = P.speed == 1 ? 2 : (P.speed == 2 ? 4 : 1); save(); }
        if (sel == 1 && (k.left || k.right || k.enter)) { P.alert = !P.alert; save(); }
        if (sel == 2 && k.enter) scr = NEWPET;
        break;
      case NEWPET:
        if (k.enter) { scr = NAME; nameIn.s = ""; nameIn.maxLen = 12; }
        else if (k.esc) scr = SETT;
        break;
      case NAME:
        if (k.esc) { scr = SETT; break; }
        if (k.enter) {
          uint32_t keepCoins = 0;
          P = Pet(); P.coins = 20 + keepCoins;
          String n = nameIn.s.length() ? nameIn.s : String("Gator");
          strncpy(P.name, n.c_str(), sizeof(P.name) - 1);
          save(); scr = HOME; say("Egy új tojás! Vigyázz rá.");
          break;
        }
        nameIn.key(k);
        break;
    }
    return true;
  }

  // ---------------------------------------------------------------- rajz
  void drawBgScene() {
    using namespace gator;
    uint32_t t = millis();
    switch (P.bg) {
      case 0: for (int y = 0; y < 135; y++) cv.drawFastHLine(0, y, 240, y < 80 ? rgb(60 + y / 2, 110 + y / 3, 90) : rgb(40, 80 + (y % 6), 60)); break;
      case 1: for (int y = 0; y < 135; y++) cv.drawFastHLine(0, y, 240, y < 70 ? rgb(90 + y, 170 + y / 2, 240) : (y < 92 ? rgb(30, 120, 200) : rgb(240, 214, 150))); cv.fillCircle(200, 22, 12, rgb(255, 220, 80)); break;
      case 2: for (int y = 0; y < 135; y++) cv.drawFastHLine(0, y, 240, y < 92 ? rgb(10, 14, 40 + y / 3) : rgb(20, 40, 30)); for (int i = 0; i < 20; i++) cv.drawPixel((i * 53) % 240, (i * 29) % 80, C::TEXT); cv.fillCircle(40, 22, 9, rgb(240, 240, 220)); break;
      case 3: for (int y = 0; y < 135; y++) cv.drawFastHLine(0, y, 240, rgb(20, 70 + y / 3, 30)); for (int i = 0; i < 6; i++) cv.fillTriangle(i * 44, 92, i * 44 + 22, 30 + (i % 3) * 10, i * 44 + 44, 92, rgb(30, 110, 40)); break;
      case 4: cv.fillScreen(rgb(4, 4, 16)); for (int i = 0; i < 40; i++) cv.drawPixel((i * 97 + t / 80) % 240, (i * 41) % 135, C::TEXT); cv.fillCircle(190, 30, 14, rgb(200, 120, 60)); break;
    }
    if (P.bg != 4) cv.fillRect(0, 92, 240, 43, P.bg == 1 ? rgb(240, 214, 150) : rgb(40, 90, 50));
  }
  void drawGator(int x, int y, float sc, bool sleep, bool sick) {
    using namespace gator;
    uint32_t t = millis();
    uint16_t body = sick ? rgb(150, 170, 90) : rgb(70, 170, 80), belly = rgb(200, 230, 150), dark = rgb(40, 110, 50);
    if (P.stage == 0) {   // tojás, ringatózik
      int wob = (int)(sinf(t / 300.0f) * 3);
      cv.fillEllipse(x + wob, y - 14, 14, 18, rgb(240, 236, 220));
      cv.fillCircle(x - 5 + wob, y - 20, 3, rgb(120, 180, 100)); cv.fillCircle(x + 6 + wob, y - 10, 2, rgb(120, 180, 100));
      return;
    }
    float s = sc * (0.6f + P.stage * 0.15f);
    int bob = sleep ? 0 : (int)(sinf(t / 250.0f) * 2);
    int L = 34 * s, Hh = 12 * s;
    cv.fillTriangle(x - L, y - Hh / 2 + bob, x - L - 24 * s, y + bob, x - L, y + Hh / 2 + bob, body);   // farok
    cv.fillRoundRect(x - L, y - Hh + bob, 2 * L, 2 * Hh, Hh, body);                                       // test
    cv.fillRoundRect(x - L + 6, y + bob, 2 * L - 12, Hh - 2, Hh / 2, belly);
    for (int i = 0; i < 5; i++) cv.fillTriangle(x - L + 8 + i * 12 * s, y - Hh + bob, x - L + 14 + i * 12 * s, y - Hh - 5 * s + bob, x - L + 20 + i * 12 * s, y - Hh + bob, dark);  // pikkelyek
    cv.fillRoundRect(x - L / 2, y + Hh - 4 + bob, 7 * s, 9 * s, 2, dark); cv.fillRoundRect(x + L / 2 - 6, y + Hh - 4 + bob, 7 * s, 9 * s, 2, dark);   // lábak
    int hx = x + L - 6, hy = y - Hh / 2 + bob;
    bool open = !sleep && ((t / 1500) % 4 == 0);
    cv.fillRoundRect(hx, hy - 2, 30 * s, 9 * s, 4, body);                       // felső állkapocs
    cv.fillRoundRect(hx, hy + 7 * s + (open ? 4 : 0), 28 * s, 7 * s, 3, body);  // alsó
    for (int i = 0; i < 4; i++) cv.fillTriangle(hx + 6 + i * 6 * s, hy + 7 * s, hx + 9 + i * 6 * s, hy + 7 * s, hx + 7 + i * 6 * s, hy + 10 * s, C::TEXT);
    int ex = hx + 6 * s, ey = hy - 3 * s;
    cv.fillCircle(ex, ey, 6 * s, body);
    if (sleep) cv.drawFastHLine(ex - 3, ey, 7, C::BLACK);
    else { cv.fillCircle(ex, ey, 4 * s, C::TEXT); cv.fillCircle(ex + 1, ey, 2 * s, C::BLACK); }
    if (sleep) txt("z Z", hx + 20, hy - 22 - (t / 300) % 6, C::TEXT, F_UI);
    if (sick) txt("~", ex + 10, ey - 12, rgb(160, 255, 120), F_UI);
  }
  void bar(int x, int y, const char* n, float v, uint16_t c) {
    txt(n, x, y, C::TEXT, &fonts::efontJA_10);
    cv.fillRoundRect(x + 52, y + 2, 52, 7, 3, rgb(20, 30, 20));
    cv.fillRoundRect(x + 52, y + 2, std::max(2, (int)(v * 52 / 100)), 7, 3, v < 25 ? C::BAD : c);
  }
  void draw() override {
    using namespace gator;
    char b[64];
    if (scr == FISH || scr == JUMP) {
      drawBgScene();
      snprintf(b, sizeof(b), scr == FISH ? "Halfogó  ·  %d pont" : "Ugró Gator  ·  %d pont", score);
      cv.fillRect(0, 0, 240, 13, rgb(0, 0, 0));
      txt(b, 4, 1, C::TEXT, &fonts::efontJA_10);
      if (scr == FISH) {
        for (int i = 0; i < nObj; i++) {
          if (objs[i].kind) { cv.fillRect(objs[i].x - 5, objs[i].y - 8, 8, 12, rgb(90, 60, 40)); cv.fillRect(objs[i].x - 5, objs[i].y + 2, 13, 5, rgb(90, 60, 40)); }
          else { cv.fillEllipse(objs[i].x, objs[i].y, 9, 5, rgb(80, 160, 230)); cv.fillTriangle(objs[i].x - 8, objs[i].y, objs[i].x - 14, objs[i].y - 5, objs[i].x - 14, objs[i].y + 5, rgb(80, 160, 230)); cv.fillCircle(objs[i].x + 5, objs[i].y - 1, 1, C::BLACK); }
        }
        drawGator(px - 20, 112, 0.7f, false, false);
        if (!over) txt("Kapd el a halakat, kerüld a csizmát!", 120, 122, C::TEXT, &fonts::efontJA_10, lgfx::textdatum_t::top_center);
      } else {
        for (int i = 0; i < nObj; i++) {
          if (objs[i].kind) cv.fillRoundRect(objs[i].x - 6, 80, 12, 14, 3, rgb(120, 90, 60));
          else { cv.fillTriangle(objs[i].x - 8, 94, objs[i].x, 76, objs[i].x + 8, 94, rgb(110, 110, 120)); }
        }
        drawGator(40, 88 + py, 0.6f, false, false);
        if (!over && millis() - gT < 3000) txt("Szóköz: ugrás", 120, 20, C::TEXT, F_UI, lgfx::textdatum_t::top_center);
      }
      if (over) {
        drawPanelBox(50, 40, 140, 50);
        snprintf(b, sizeof(b), "%d pont!", score);
        txt(b, 120, 46, C::ACC, &fonts::FreeSansBold9pt7b, lgfx::textdatum_t::top_center);
        txt("Enter: tovább", 120, 70, C::DIM, F_UI, lgfx::textdatum_t::top_center);
      }
      return;
    }
    drawBgScene();
    // kakik
    for (int i = 0; i < P.poops; i++) { int x = 30 + i * 22; cv.fillCircle(x, 106, 5, rgb(110, 70, 30)); cv.fillCircle(x, 100, 3, rgb(110, 70, 30)); }
    drawGator(132, 96, 1.0f, P.asleep, P.sick);
    // fejléc
    cv.fillRect(0, 0, 240, 13, rgb(0, 0, 0));
    snprintf(b, sizeof(b), "%s · %s", P.name, STAGE_TXT[P.stage]);
    txt(b, 4, 1, C::TEXT, &fonts::efontJA_10);
    snprintf(b, sizeof(b), "%lu érme", (unsigned long)P.coins);
    txt(b, 236, 1, rgb(255, 210, 40), &fonts::efontJA_10, lgfx::textdatum_t::top_right);
    if (P.stage) {
      cv.fillRoundRect(2, 15, 108, 50, 5, rgb(0, 0, 0));
      bar(6, 17, "Éhség", P.hunger, C::ACC2); bar(6, 29, "Boldogság", P.happy, C::ACC);
      bar(6, 41, "Tisztaság", P.clean, C::OK); bar(6, 53, "Egészség", P.health, C::BAD);
    } else {
      uint32_t left = STAGE_AT[1] > P.ageSec ? STAGE_AT[1] - P.ageSec : 0;
      snprintf(b, sizeof(b), "Egy tojás! Kikel: %lu mp", (unsigned long)left);
      txt(b, 6, 18, C::TEXT, &fonts::efontJA_10);
    }
    if (scr == MENU) {
      if (sel >= 100) {
        drawPanelBox(40, 30, 160, 64);
        txt("Játsszunk!", 120, 34, C::ACC, F_UI, lgfx::textdatum_t::top_center);
        const char* G[2] = {"Halfogó", "Ugró Gator"};
        for (int i = 0; i < 2; i++) { int y = 52 + i * 18; if (sel - 100 == i) cv.fillRoundRect(48, y, 144, 16, 4, C::PANEL2); txt(G[i], 120, y + 1, sel - 100 == i ? C::TEXT : C::DIM, F_UI, lgfx::textdatum_t::top_center); }
      } else {
        cv.fillRoundRect(4, 20, 232, 72, 8, C::PANEL);
        cv.drawRoundRect(4, 20, 232, 72, 8, C::ACC);
        for (int i = 0; i < NM; i++) {
          int x = 8 + (i / 4) * 114, y = 24 + (i % 4) * 16;
          if (i == sel) cv.fillRoundRect(x, y, 110, 15, 4, C::PANEL2);
          snprintf(b, sizeof(b), "%d %s", i + 1, MENUI[i]);
          txt(b, x + 4, y + 1, i == sel ? C::TEXT : C::DIM, &fonts::efontJA_10);
        }
      }
    } else if (scr == SHOP) {
      drawPanelBox(30, 16, 180, 100);
      txt("Bolt · hátterek", 120, 19, C::ACC, F_UI, lgfx::textdatum_t::top_center);
      for (int i = 0; i < 5; i++) {
        int y = 36 + i * 15;
        if (i == sel) cv.fillRoundRect(36, y, 168, 14, 4, C::PANEL2);
        bool own = P.bgOwned & (1 << i);
        snprintf(b, sizeof(b), "%s", own ? (P.bg == i ? "használatban" : "megvan") : (String(BG_PRICE[i]) + " érme").c_str());
        txt(BG_TXT[i], 42, y, C::TEXT, &fonts::efontJA_10);
        txt(b, 198, y, own ? C::OK : rgb(255, 210, 40), &fonts::efontJA_10, lgfx::textdatum_t::top_right);
      }
    } else if (scr == STATS) {
      drawPanelBox(20, 20, 200, 90);
      snprintf(b, sizeof(b), "Kor: %lu nap %lu perc   Súly: %.1f kg", (unsigned long)(P.ageSec / 86400), (unsigned long)(P.ageSec / 60 % 1440), P.weight); txt(b, 28, 28, C::TEXT, &fonts::efontJA_10);
      snprintf(b, sizeof(b), "Gondozás: %u   Játékok: %u   Érme: %lu", P.care, P.games, (unsigned long)P.coins); txt(b, 28, 44, C::TEXT, &fonts::efontJA_10);
      snprintf(b, sizeof(b), "Energia: %d%%   %s", (int)P.energy, P.sick ? "Beteg!" : "Egészséges"); txt(b, 28, 60, C::TEXT, &fonts::efontJA_10);
      if (P.stage < 4) {
        uint32_t nx = STAGE_AT[P.stage + 1] > P.ageSec ? (STAGE_AT[P.stage + 1] - P.ageSec) / 60 : 0;
        snprintf(b, sizeof(b), "Következő fejlődés: %lu perc múlva (+gondozás)", (unsigned long)nx); txt(b, 28, 76, C::DIM, &fonts::efontJA_10);
      }
      txt("Az idő csak bekapcsolt állapotban telik.", 28, 92, C::DIM, &fonts::efontJA_10);
    } else if (scr == SETT || scr == NEWPET || scr == NAME) {
      drawPanelBox(30, 24, 180, 74);
      txt("MENÜ", 120, 27, C::ACC, F_UI, lgfx::textdatum_t::top_center);
      snprintf(b, sizeof(b), "%dx", P.speed);
      const char* L[3] = {"Idő sebessége", "Figyelmeztető hang", "Új kedvenc"};
      String R[3] = {b, P.alert ? "Be" : "Ki", ">"};
      for (int i = 0; i < 3; i++) {
        int y = 44 + i * 16;
        if (i == sel) cv.fillRoundRect(36, y, 168, 15, 4, C::PANEL2);
        txt(L[i], 42, y + 1, C::TEXT, &fonts::efontJA_10);
        txt(R[i], 198, y + 1, C::ACC, &fonts::efontJA_10, lgfx::textdatum_t::top_right);
      }
      if (scr == NEWPET) {
        drawPanelBox(36, 40, 168, 48);
        txt("Új kedvencet kezdesz?", 120, 44, C::TEXT, F_UI, lgfx::textdatum_t::top_center);
        snprintf(b, sizeof(b), "%s elvész.", P.name); txt(b, 120, 60, C::DIM, &fonts::efontJA_10, lgfx::textdatum_t::top_center);
        txt("Enter: igen   ` : mégse", 120, 74, C::DIM, &fonts::efontJA_10, lgfx::textdatum_t::top_center);
      }
      if (scr == NAME) {
        drawPanelBox(30, 40, 180, 54);
        txt("Új kedvenc neve:", 38, 44, C::TEXT, &fonts::efontJA_10);
        nameIn.draw(38, 58, 164, false);
        txt("Enter: kész (üresen: Gator)", 120, 82, C::DIM, &fonts::efontJA_10, lgfx::textdatum_t::top_center);
      }
    }
    if (millis() < noteUntil && scr == HOME) {
      cv.setFont(F_UI);
      int w = cv.textWidth(note.c_str()) + 16;
      cv.fillRoundRect(120 - w / 2, 66, w, 17, 7, C::PANEL2);
      txt(note, 120, 67, C::TEXT, F_UI, lgfx::textdatum_t::top_center);
    }
    if (scr == HOME) drawHint("enter menü   1-8 gyors   esc vissza");
  }
};
