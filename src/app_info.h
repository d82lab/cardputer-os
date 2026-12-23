// D82 Air - Időjárás és Árfolyam (+ pénzváltó)
// (c) 2026 Dudik László / .D82lab
#pragma once
#include "core.h"
#include "net.h"

static const char* HU_WDAY_S[7] = {"V", "H", "K", "Sze", "Cs", "P", "Szo"};

// ------------------------------------------------------------ Időjárás
struct WeatherApp : App {
  int page = 0;
  bool searching = false, listing = false;
  LineInput q;
  struct Hit { String name, region; float lat, lon; };
  std::vector<Hit> hits;
  int hsel = 0;
  String msg;
  const char* title() override { return "Időjárás"; }
  void enter() override { netStart(); searching = listing = false; if (!WX().ok) wxWant = true; }
  void search() {
    msg = "Keresés...";
    hits.clear();
    String body;
    if (WiFi.status() != WL_CONNECTED) { msg = "Nincs WiFi-kapcsolat."; return; }
    if (!httpGet("http://geocoding-api.open-meteo.com/v1/search?count=6&language=hu&name=" + urlEncode(q.s), body)) { msg = "Nincs találat"; return; }
    JsonDocument d;
    if (deserializeJson(d, body)) { msg = "Nincs találat"; return; }
    for (JsonObject r : d["results"].as<JsonArray>()) {
      Hit h; h.name = r["name"] | ""; h.region = String(r["admin1"] | "") + ", " + String(r["country_code"] | "");
      h.lat = r["latitude"] | 0.0f; h.lon = r["longitude"] | 0.0f;
      hits.push_back(h);
    }
    msg = hits.empty() ? "Nincs találat" : "";
    listing = !hits.empty(); hsel = 0;
  }
  bool onKey(const Key& k) override {
    if (listing) {
      if (k.esc) { listing = false; return true; }
      if (k.up && hsel > 0) hsel--;
      if (k.down && hsel < (int)hits.size() - 1) hsel++;
      if (k.enter) {
        S.city = hits[hsel].name; S.lat = hits[hsel].lat; S.lon = hits[hsel].lon; saveSettings();
        listing = searching = false; wxWant = true; toast("Hely mentve");
      }
      return true;
    }
    if (searching) {
      if (k.esc) { searching = false; return true; }
      if (k.enter && q.s.length()) { search(); return true; }
      q.key(k);
      return true;
    }
    if (k.esc) return false;
    if (k.left) page = (page + 2) % 3;
    if (k.right) page = (page + 1) % 3;
    if (k.ch == 'r') { wxWant = true; toast("Frissítés..."); }
    if (k.ch == 'v') { searching = true; q.s = ""; msg = ""; }
    return true;
  }
  void draw() override {
    drawBg();
    const WeatherData& w = WX();
    drawStatus(String("Időjárás · ") + (w.ok ? w.city : S.city));
    if (searching) {
      txt("Hely keresése", 8, 22, C::ACC, &fonts::FreeSansBold9pt7b);
      if (listing) {
        for (int i = 0; i < (int)hits.size(); i++) {
          int y = 40 + i * 13;
          if (i == hsel) cv.fillRoundRect(4, y - 1, 232, 13, 3, C::PANEL2);
          txt(hits[i].name + "  " + hits[i].region, 10, y, i == hsel ? C::TEXT : C::DIM, &fonts::efontJA_10);
        }
        drawHint("; . választ   enter kész   esc mégse");
      } else {
        txt("Település neve:", 8, 44, C::DIM);
        q.draw(8, 60, 224, false);
        if (msg.length()) txt(msg, 8, 86, C::ACC2);
        drawHint("enter keres   esc mégse");
      }
      return;
    }
    if (!w.ok) {
      txt(WiFi.status() == WL_CONNECTED ? "Letöltés..." : "Nincs WiFi-kapcsolat.", SCR_W / 2, 50, C::DIM, F_UI, lgfx::textdatum_t::top_center);
      if (WiFi.status() != WL_CONNECTED) txt("Csatlakozz a WiFi appban.", SCR_W / 2, 68, C::DIM, F_UI, lgfx::textdatum_t::top_center);
      else if (netErr.length()) txt(netErr, SCR_W / 2, 72, C::BAD, &fonts::efontJA_10, lgfx::textdatum_t::top_center);
      drawHint("v hely   esc vissza");
      return;
    }
    char b[48];
    if (page == 0) {
      drawWxIcon(w.code, 46, 58, 20);
      snprintf(b, sizeof(b), "%.0f°", w.temp);
      txt(b, 92, 30, C::TEXT, &fonts::FreeSansBold24pt7b);
      txt(wxText(w.code), 94, 72, C::ACC, &fonts::FreeSansBold9pt7b);
      snprintf(b, sizeof(b), "Hőérzet %d°", (int)lroundf(w.feels)); txt(b, 8, 92, C::DIM);
      snprintf(b, sizeof(b), "Pára %d%%", w.hum); txt(b, 90, 92, C::DIM);
      snprintf(b, sizeof(b), "Szél %d km/h", (int)lroundf(w.wind)); txt(b, 158, 92, C::DIM);
      txt("Napkelte " + w.sunrise + "   Napnyugta " + w.sunset, 8, 106, C::DIM, &fonts::efontJA_10);
      snprintf(b, sizeof(b), "%.0f° / %.0f°", w.dMax[0], w.dMin[0]);
      txt(b, 232, 30, C::ACC2, &fonts::FreeSansBold9pt7b, lgfx::textdatum_t::top_right);
    } else if (page == 1) {
      const int x0 = 22, y0 = 24, gw = 212, gh = 78;
      float mn = 99, mx = -99;
      for (int i = 0; i < 48; i++) { mn = std::min(mn, w.hT[i]); mx = std::max(mx, w.hT[i]); }
      if (mx - mn < 4) { mx += 2; mn -= 2; }
      for (int i = 0; i < 48; i++) {   // eső esélye oszlopok
        int x = x0 + i * gw / 48, hh = w.hP[i] * gh / 100;
        if (hh) cv.fillRect(x, y0 + gh - hh, gw / 48, hh, rgb(30, 90, 170));
      }
      for (int i = 0; i <= 4; i++) {
        int y = y0 + gh * i / 4;
        cv.drawFastHLine(x0, y, gw, C::LINE);
        snprintf(b, sizeof(b), "%.0f", mx - (mx - mn) * i / 4);
        txt(b, x0 - 2, y - 5, C::DIM, &fonts::Font0, lgfx::textdatum_t::top_right);
      }
      for (int i = 0; i < 48; i += 6) {
        int x = x0 + i * gw / 48;
        cv.drawFastVLine(x, y0, gh, C::LINE);
        snprintf(b, sizeof(b), "%02d", (w.hStart + i) % 24);
        txt(b, x, y0 + gh + 2, C::DIM, &fonts::Font0, lgfx::textdatum_t::top_center);
      }
      for (int i = 1; i < 48; i++) {
        int xa = x0 + (i - 1) * gw / 48 + 2, xb = x0 + i * gw / 48 + 2;
        int ya = y0 + gh - (int)((w.hT[i - 1] - mn) / (mx - mn) * gh);
        int yb = y0 + gh - (int)((w.hT[i] - mn) / (mx - mn) * gh);
        cv.drawWideLine(xa, ya, xb, yb, 1.4f, C::ACC2);
      }
      txt("— hőmérséklet   ▌ eső esélye", 120, 14 + 2, C::DIM, &fonts::efontJA_10, lgfx::textdatum_t::top_center);
    } else {
      for (int i = 0; i < 5; i++) {
        int x = 4 + i * 47;
        cv.fillRoundRect(x, 20, 44, 96, 6, i == 0 ? C::PANEL2 : C::PANEL);
        txt(i == 0 ? "Ma" : HU_WDAY_S[w.dWday[i]], x + 22, 24, i == 0 ? C::ACC : C::TEXT, F_UI, lgfx::textdatum_t::top_center);
        drawWxIcon(w.dCode[i], x + 22, 56, 9);
        snprintf(b, sizeof(b), "%.0f°", w.dMax[i]); txt(b, x + 22, 78, C::ACC2, &fonts::FreeSansBold9pt7b, lgfx::textdatum_t::top_center);
        snprintf(b, sizeof(b), "%.0f°", w.dMin[i]); txt(b, x + 22, 98, C::DIM, F_UI, lgfx::textdatum_t::top_center);
      }
    }
    for (int i = 0; i < 3; i++) cv.fillCircle(SCR_W / 2 - 8 + i * 8, HINT_Y - 4, 2, i == page ? C::ACC : C::LINE);
    drawHint(", / lapoz   v hely   r frissít   esc vissza");
  }
};

// ------------------------------------------------------------ Árfolyam + pénzváltó
struct FxApp : App {
  int page = 0;
  LineInput amt;
  const char* title() override { return "Árfolyam"; }
  void enter() override { netStart(); if (!FX().ok) fxWant = true; amt.maxLen = 12; if (!amt.s.length()) amt.s = "100"; }
  bool onKey(const Key& k) override {
    if (k.esc) return false;
    if (k.left) page = (page + 2) % 3;
    if (k.right) page = (page + 1) % 3;
    if (page == 2 && (k.del || (k.ch >= '0' && k.ch <= '9') || k.ch == '.')) { amt.key(k); return true; }
    if (k.ch == 'r') { fxWant = true; toast("Frissítés..."); }
    return true;
  }
  void draw() override {
    drawBg();
    drawStatus("Árfolyam");
    const FxData& f = FX();
    if (!f.ok) {
      txt(WiFi.status() == WL_CONNECTED ? "Letöltés..." : "Nincs WiFi-kapcsolat.", SCR_W / 2, 56, C::DIM, F_UI, lgfx::textdatum_t::top_center);
      if (netErr.length()) txt(netErr, SCR_W / 2, 74, C::BAD, &fonts::efontJA_10, lgfx::textdatum_t::top_center);
      drawHint("r újra   esc vissza");
      return;
    }
    char b[48];
    if (page == 0) {
      const char* nm[4] = {"EUR", "USD", "GBP", "CHF"};
      float v[4] = {f.eur, f.usd, f.gbp, f.chf};
      uint16_t col[4] = {C::ACC, C::OK, C::ACC2, C::BAD};
      for (int i = 0; i < 4; i++) {
        int y = 20 + i * 24;
        cv.fillRoundRect(4, y, 232, 21, 5, C::PANEL);
        cv.fillRoundRect(4, y, 5, 21, 2, col[i]);
        txt(nm[i], 16, y + 3, C::TEXT, &fonts::FreeSansBold9pt7b);
        snprintf(b, sizeof(b), "%.2f Ft", v[i]);
        txt(b, 228, y + 3, C::TEXT, &fonts::FreeSansBold9pt7b, lgfx::textdatum_t::top_right);
        if (i == 0 && f.histN > 1) {
          float d = f.eur - f.hist[f.histN - 2];
          snprintf(b, sizeof(b), "%s%.2f", d >= 0 ? "▲ +" : "▼ ", d);
          txt(b, 110, y + 5, d >= 0 ? C::BAD : C::OK, &fonts::efontJA_10);
        }
      }
      txt("Forrás: EKB (frankfurter.dev) · " + f.date, 120, 108, C::DIM, &fonts::efontJA_10, lgfx::textdatum_t::top_center);
    } else if (page == 1) {
      txt("EUR / HUF · 6 hét", 8, 18, C::ACC, F_UI);
      if (f.histN < 2) { txt("nincs előzmény", SCR_W / 2, 60, C::DIM, F_UI, lgfx::textdatum_t::top_center); }
      else {
        float mn = 1e9, mx = -1e9;
        for (int i = 0; i < f.histN; i++) { mn = std::min(mn, f.hist[i]); mx = std::max(mx, f.hist[i]); }
        if (mx - mn < 1) { mx += 0.5f; mn -= 0.5f; }
        const int x0 = 32, y0 = 36, gw = 200, gh = 66;
        for (int i = 0; i <= 2; i++) {
          int y = y0 + gh * i / 2; cv.drawFastHLine(x0, y, gw, C::LINE);
          snprintf(b, sizeof(b), "%.1f", mx - (mx - mn) * i / 2);
          txt(b, x0 - 2, y - 4, C::DIM, &fonts::Font0, lgfx::textdatum_t::top_right);
        }
        int px = 0, py = 0;
        for (int i = 0; i < f.histN; i++) {
          int x = x0 + i * gw / (f.histN - 1), y = y0 + gh - (int)((f.hist[i] - mn) / (mx - mn) * gh);
          if (i) {
            cv.drawWideLine(px, py, x, y, 1.4f, C::ACC);
            for (int yy = std::max(py, y); yy < y0 + gh; yy += 3) cv.drawPixel(x, yy, C::PANEL2);
          }
          px = x; py = y;
        }
        cv.fillCircle(px, py, 3, C::ACC2);
        float ch = f.hist[f.histN - 1] - f.hist[0];
        snprintf(b, sizeof(b), "%+.2f Ft / 6 hét", ch);
        txt(b, 232, 18, ch >= 0 ? C::BAD : C::OK, F_UI, lgfx::textdatum_t::top_right);
      }
    } else {
      txt("Pénzváltó (Ft)", 8, 18, C::ACC, F_UI);
      amt.draw(8, 34, 120, false);
      float a = amt.s.toFloat();
      const char* nm[4] = {"EUR", "USD", "GBP", "CHF"};
      float v[4] = {f.eur, f.usd, f.gbp, f.chf};
      for (int i = 0; i < 4; i++) {
        int y = 60 + i * 14;
        snprintf(b, sizeof(b), "%s %s = %.0f Ft", amt.s.c_str(), nm[i], a * v[i]);
        txt(b, 8, y, C::TEXT, &fonts::efontJA_10);
        snprintf(b, sizeof(b), "%s Ft = %.2f %s", amt.s.c_str(), v[i] > 0 ? a / v[i] : 0, nm[i]);
        txt(b, 232, y, C::DIM, &fonts::efontJA_10, lgfx::textdatum_t::top_right);
      }
    }
    for (int i = 0; i < 3; i++) cv.fillCircle(SCR_W / 2 - 8 + i * 8, HINT_Y - 4, 2, i == page ? C::ACC : C::LINE);
    drawHint(page == 2 ? "számok: összeg   , / lapoz   esc" : ", / lapoz   r frissít   esc vissza");
  }
};
