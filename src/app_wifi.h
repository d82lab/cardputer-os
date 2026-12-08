// D82 Air - WiFi (keresés, csatlakozás, jelszó mentése)
#pragma once
#include "core.h"

struct WifiApp : App {
  enum Mode { LIST, PASS, CONNECTING } mode = LIST;
  struct N { String ssid; int rssi; bool lock; int ch; };
  std::vector<N> nets;
  int sel = 0, top = 0;
  bool scanning = false, showPw = false;
  LineInput pw;
  String target, targetPass;
  uint32_t t0 = 0;

  const char* title() override { return "WiFi"; }

  void scan() {
    WiFi.mode(WIFI_STA);
    WiFi.scanDelete();
    WiFi.scanNetworks(true);
    scanning = true;
  }
  void connect(const String& ssid, const String& pass) {
    target = ssid; targetPass = pass;
    WiFi.disconnect();
    delay(50);
    WiFi.begin(ssid.c_str(), pass.c_str());
    t0 = millis();
    mode = CONNECTING;
  }
  void enter() override {
    mode = LIST; pw.masked = true; pw.maxLen = 63;
    scan();
  }
  void update() override {
    if (scanning) {
      int n = WiFi.scanComplete();
      if (n >= 0) {
        nets.clear();
        for (int i = 0; i < n; i++) {
          String s = WiFi.SSID(i);
          if (!s.length()) continue;
          bool dup = false;
          for (auto& x : nets) if (x.ssid == s) { dup = true; if (WiFi.RSSI(i) > x.rssi) x.rssi = WiFi.RSSI(i); }
          if (!dup) nets.push_back({s, (int)WiFi.RSSI(i), WiFi.encryptionType(i) != WIFI_AUTH_OPEN, (int)WiFi.channel(i)});
        }
        std::sort(nets.begin(), nets.end(), [](const N& a, const N& b) { return a.rssi > b.rssi; });
        WiFi.scanDelete();
        scanning = false;
        if (sel >= (int)nets.size()) sel = 0;
      } else if (n == WIFI_SCAN_FAILED) {
        scanning = false;
      }
    }
    if (mode == CONNECTING) {
      if (WiFi.status() == WL_CONNECTED) {
        S.ssid = target; S.pass = targetPass; saveSettings();
        toast("Csatlakozva");
        mode = LIST;
      } else if (millis() - t0 > 15000) {
        toast("Nem sikerült csatlakozni");
        mode = LIST;
      }
    }
  }
  bool onKey(const Key& k) override {
    if (mode == CONNECTING) { if (k.esc) { WiFi.disconnect(); mode = LIST; } return true; }
    if (mode == PASS) {
      if (k.esc) { mode = LIST; return true; }
      if (k.enter) { connect(target, pw.s); return true; }
      if (k.tab) { showPw = !showPw; return true; }
      pw.key(k);
      return true;
    }
    if (k.esc) return false;
    if (k.tab || k.ch == 'r') { if (!scanning) scan(); return true; }
    int n = nets.size();
    if (!n) return true;
    if (k.up)   sel = (sel + n - 1) % n;
    if (k.down) sel = (sel + 1) % n;
    if (k.enter) {
      target = nets[sel].ssid;
      if (!nets[sel].lock) connect(target, "");
      else { pw.s = (target == S.ssid) ? S.pass : ""; showPw = false; mode = PASS; }
    }
    return true;
  }
  void drawBars(int x, int y, int rssi, bool hi) {
    int lv = rssi > -55 ? 4 : rssi > -67 ? 3 : rssi > -78 ? 2 : 1;
    for (int i = 0; i < 4; i++) cv.fillRect(x + i * 4, y + 10 - (i + 1) * 2 - 2, 3, (i + 1) * 2 + 2, i < lv ? (hi ? C::ACC : C::DIM) : C::LINE);
  }
  void draw() override {
    drawBg();
    drawStatus("WiFi");
    bool con = WiFi.status() == WL_CONNECTED;
    String st = con ? "Csatlakozva: " + WiFi.SSID() + "  " + WiFi.localIP().toString() : String("Nincs kapcsolat");
    txt(st, 6, BAR_H + 3, con ? C::OK : C::DIM);
    int y0 = BAR_H + 20, rows = 5;
    if (scanning && nets.empty()) {
      txt("Hálózatok keresése...", SCR_W / 2, 64, C::DIM, F_UI, lgfx::textdatum_t::top_center);
    } else if (nets.empty()) {
      txt("Nincs talált hálózat (tab: újra)", SCR_W / 2, 64, C::DIM, F_UI, lgfx::textdatum_t::top_center);
    } else {
      std::vector<String> L, R;
      for (auto& x : nets) { L.push_back(x.ssid + (x.lock ? "" : "  (nyílt)")); R.push_back("ch" + String(x.ch) + "  " + String(x.rssi) + "      "); }
      drawList(L, sel, top, y0, rows, &R);
      for (int i = 0; i < rows && top + i < (int)nets.size(); i++)
        drawBars(214, y0 + i * 16 + 2, nets[top + i].rssi, top + i == sel);
    }
    if (mode == PASS) {
      drawPanelBox(10, 34, 220, 66);
      txt("Jelszó: " + target, 18, 40, C::TEXT);
      pw.draw(18, 58, 204, showPw);
      txt(showPw ? "tab: elrejt" : "tab: mutat", 18, 82, C::DIM);
      drawHint("enter csatlakozás   esc mégse");
    } else if (mode == CONNECTING) {
      drawPanelBox(30, 44, 180, 40);
      txt("Csatlakozás...", SCR_W / 2, 50, C::TEXT, F_UI, lgfx::textdatum_t::top_center);
      txt(target, SCR_W / 2, 66, C::ACC, F_UI, lgfx::textdatum_t::top_center);
      drawHint("esc megszakít");
    } else {
      drawHint(scanning ? "keresés..." : "enter csatlakozás   tab újrakeres   esc");
    }
  }
};
