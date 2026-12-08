// D82 Air - Fájlok (SD böngésző + szövegnézegető)
#pragma once
#include "core.h"

struct FilesApp : App {
  struct E { String n; bool dir; uint32_t sz; };
  String cwd = "/";
  std::vector<E> ents;
  int sel = 0, top = 0;
  bool viewing = false;
  String vname, vtext;
  std::vector<int> vls;
  int vscroll = 0;
  enum { COLS = 29, ROWS = 6 };

  const char* title() override { return "Fájlok"; }

  void load() {
    ents.clear();
    sel = 0; top = 0;
    if (!sdOk) return;
    File d = SD.open(cwd);
    if (!d) return;
    File f = d.openNextFile();
    while (f && ents.size() < 300) {
      String n = baseName(String(f.name()));
      if (n.length() && n[0] != '.') ents.push_back({n, f.isDirectory(), (uint32_t)f.size()});
      f.close();
      f = d.openNextFile();
    }
    d.close();
    std::sort(ents.begin(), ents.end(), [](const E& a, const E& b) {
      if (a.dir != b.dir) return a.dir;
      return a.n.compareTo(b.n) < 0;
    });
  }
  String join(const String& n) { return cwd == "/" ? "/" + n : cwd + "/" + n; }
  void up() {
    int s = cwd.lastIndexOf('/');
    cwd = s <= 0 ? "/" : cwd.substring(0, s);
    load();
  }
  static bool isText(const String& n) {
    String l = n; l.toLowerCase();
    const char* ex[] = {".txt", ".md", ".ini", ".cfg", ".json", ".csv", ".log", ".conf", ".xml", ".html", ".js", ".py", ".sh"};
    for (auto e : ex) if (l.endsWith(e)) return true;
    return false;
  }
  void openView(const E& e) {
    File f = SD.open(join(e.n), FILE_READ);
    if (!f) { toast("Nem nyitható meg"); return; }
    vtext = "";
    while (f.available() && vtext.length() < 12000) {
      char c = (char)f.read();
      if (c == '\r') continue;
      if (c == '\t') { vtext += "  "; continue; }
      vtext += ((uint8_t)c >= 127 || ((uint8_t)c < 32 && c != '\n')) ? '?' : c;
    }
    f.close();
    vls.clear(); vls.push_back(0);
    int col = 0;
    for (int i = 0; i < (int)vtext.length(); i++) {
      if (vtext[i] == '\n') { vls.push_back(i + 1); col = 0; }
      else if (++col >= COLS) { vls.push_back(i + 1); col = 0; }
    }
    vname = e.n; vscroll = 0; viewing = true;
  }

  void enter() override { viewing = false; load(); }

  bool onKey(const Key& k) override {
    if (viewing) {
      int maxS = std::max(0, (int)vls.size() - ROWS);
      if (k.esc || k.left) viewing = false;
      if (k.up && vscroll > 0) vscroll--;
      if (k.down && vscroll < maxS) vscroll++;
      if (k.ch == ' ') vscroll = std::min(maxS, vscroll + ROWS);
      return true;
    }
    if (k.esc) { if (cwd == "/") return false; up(); return true; }
    if (k.left && cwd != "/") { up(); return true; }
    int n = ents.size();
    if (!n) return true;
    if (k.up)   sel = (sel + n - 1) % n;
    if (k.down) sel = (sel + 1) % n;
    if (k.enter || k.right) {
      E e = ents[sel];
      if (e.dir) { cwd = join(e.n); load(); }
      else if (isText(e.n)) openView(e);
      else toast("Csak szöveges fájl nyitható meg");
    }
    return true;
  }

  void draw() override {
    drawBg();
    if (viewing) {
      drawStatus(vname);
      cv.fillRect(0, BAR_H + 1, SCR_W, HINT_Y - BAR_H - 1, C::BG0);
      cv.setFont(F_MONO);
      cv.setTextDatum(lgfx::textdatum_t::top_left);
      cv.setTextColor(C::TEXT);
      for (int i = 0; i < ROWS && vscroll + i < (int)vls.size(); i++) {
        int r = vscroll + i;
        int e = (r + 1 < (int)vls.size()) ? vls[r + 1] : vtext.length();
        if (e > vls[r] && vtext[e - 1] == '\n') e--;
        cv.drawString(vtext.substring(vls[r], e).c_str(), 4, 18 + i * 16);
      }
      drawHint("; . görget   space lapoz   esc vissza");
      return;
    }
    drawStatus(cwd == "/" ? String("Fájlok") : "Fájlok: " + baseName(cwd));
    if (!sdOk) {
      txt("Nincs SD-kártya", SCR_W / 2, 56, C::TEXT, F_UI, lgfx::textdatum_t::top_center);
      drawHint("esc vissza");
      return;
    }
    if (ents.empty()) {
      txt("Üres mappa", SCR_W / 2, 56, C::DIM, F_UI, lgfx::textdatum_t::top_center);
    } else {
      std::vector<String> L, R;
      for (auto& e : ents) {
        L.push_back(e.dir ? "[" + e.n + "]" : e.n);
        R.push_back(e.dir ? String("mappa") : fmtSize(e.sz));
      }
      drawList(L, sel, top, BAR_H + 4, 6, &R);
    }
    drawHint("enter megnyit   , fel   esc vissza");
  }
};
