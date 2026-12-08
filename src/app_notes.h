// D82 Air - Jegyzet (SD: /D82/jegyzetek)
#pragma once
#include "core.h"

struct NotesApp : App {
  enum Mode { LIST, EDIT, CONFIRM } mode = LIST;
  std::vector<String> files;
  int sel = 0, top = 0;
  String path, buf;
  int cur = 0, scroll = 0;
  bool dirty = false;
  const char* DIR = "/D82/jegyzetek";
  enum { COLS = 29, ROWS = 6 };

  const char* title() override { return "Jegyzet"; }

  void ensureDir() {
    if (!SD.exists("/D82")) SD.mkdir("/D82");
    if (!SD.exists(DIR)) SD.mkdir(DIR);
  }
  void refresh() {
    files.clear();
    if (!sdOk) return;
    ensureDir();
    File d = SD.open(DIR);
    if (!d) return;
    File f = d.openNextFile();
    while (f) {
      if (!f.isDirectory()) files.push_back(baseName(String(f.name())));
      f.close();
      f = d.openNextFile();
    }
    d.close();
    std::sort(files.begin(), files.end(), [](const String& a, const String& b) { return a.compareTo(b) < 0; });
    if (sel > (int)files.size()) sel = files.size();
  }
  String newPath() {
    char p[48];
    for (int i = 1; i < 1000; i++) {
      snprintf(p, sizeof(p), "%s/jegyzet%03d.txt", DIR, i);
      if (!SD.exists(p)) return String(p);
    }
    return String(DIR) + "/jegyzet.txt";
  }
  void open(const String& p, bool isNew) {
    path = p; buf = ""; cur = 0; scroll = 0; dirty = false;
    if (!isNew) {
      File f = SD.open(p, FILE_READ);
      if (f) {
        while (f.available() && buf.length() < 16000) buf += (char)f.read();
        f.close();
      }
      cur = buf.length();
    }
    mode = EDIT;
  }
  void save() {
    File f = SD.open(path, FILE_WRITE);
    if (!f) { toast("Mentés sikertelen"); return; }
    f.print(buf);
    f.close();
    dirty = false;
    toast("Mentve");
  }

  void enter() override { mode = LIST; refresh(); }

  // sortores-szamitas: ls[i] = i. megjelenitett sor elso karaktere
  void layout(std::vector<int>& ls) {
    ls.clear(); ls.push_back(0);
    int col = 0;
    for (int i = 0; i < (int)buf.length(); i++) {
      if (buf[i] == '\n') { ls.push_back(i + 1); col = 0; }
      else if (++col >= COLS) { ls.push_back(i + 1); col = 0; }
    }
  }
  int lineEnd(const std::vector<int>& ls, int r) {
    int e = (r + 1 < (int)ls.size()) ? ls[r + 1] : buf.length();
    if (e > ls[r] && e <= (int)buf.length() && buf[e - 1] == '\n') e--;
    return e;
  }
  int rowOf(const std::vector<int>& ls, int pos) {
    int r = 0;
    for (int i = 0; i < (int)ls.size(); i++) if (ls[i] <= pos) r = i;
    return r;
  }

  bool onKey(const Key& k) override {
    if (mode == CONFIRM) {
      if (k.enter) {
        SD.remove(String(DIR) + "/" + files[sel - 1]);
        toast("Törölve");
        refresh();
        if (sel > (int)files.size()) sel = files.size();
        mode = LIST;
      } else if (k.esc || k.del) mode = LIST;
      return true;
    }
    if (mode == LIST) {
      if (k.esc) return false;
      if (!sdOk) return true;
      int n = files.size() + 1;
      if (k.up)   sel = (sel + n - 1) % n;
      if (k.down) sel = (sel + 1) % n;
      if (k.enter) {
        if (sel == 0) open(newPath(), true);
        else open(String(DIR) + "/" + files[sel - 1], false);
      }
      if (k.del && sel > 0) mode = CONFIRM;
      return true;
    }
    // EDIT
    if (k.esc) {
      if (dirty) save();
      mode = LIST; refresh();
      return true;
    }
    if (k.ctrl && (k.ch == 's' || k.ch == 'S')) { save(); return true; }
    std::vector<int> ls;
    layout(ls);
    if (k.fnArrow) {
      if (k.left && cur > 0) cur--;
      if (k.right && cur < (int)buf.length()) cur++;
      if (k.up || k.down) {
        int r = rowOf(ls, cur), c = cur - ls[r];
        int nr = r + (k.up ? -1 : 1);
        if (nr >= 0 && nr < (int)ls.size()) cur = std::min(ls[nr] + c, lineEnd(ls, nr));
      }
      return true;
    }
    if (k.del) {
      if (cur > 0) { buf.remove(cur - 1, 1); cur--; dirty = true; }
      return true;
    }
    if (k.enter) { buf = buf.substring(0, cur) + "\n" + buf.substring(cur); cur++; dirty = true; return true; }
    if (k.tab)   { buf = buf.substring(0, cur) + "  " + buf.substring(cur); cur += 2; dirty = true; return true; }
    if (k.printable() && buf.length() < 16000) {
      buf = buf.substring(0, cur) + String(k.ch) + buf.substring(cur);
      cur++; dirty = true;
    }
    return true;
  }

  void draw() override {
    drawBg();
    if (mode == EDIT) {
      String t = "Jegyzet: " + baseName(path) + (dirty ? " *" : "");
      drawStatus(t);
      std::vector<int> ls;
      layout(ls);
      int cr = rowOf(ls, cur);
      if (cr < scroll) scroll = cr;
      if (cr >= scroll + ROWS) scroll = cr - ROWS + 1;
      cv.fillRect(0, BAR_H + 1, SCR_W, HINT_Y - BAR_H - 1, C::BG0);
      cv.setFont(F_MONO);
      cv.setTextDatum(lgfx::textdatum_t::top_left);
      cv.setTextColor(C::TEXT);
      for (int i = 0; i < ROWS && scroll + i < (int)ls.size(); i++) {
        int r = scroll + i;
        String line = buf.substring(ls[r], lineEnd(ls, r));
        for (unsigned j = 0; j < line.length(); j++) if ((uint8_t)line[j] >= 127 || (uint8_t)line[j] < 32) line.setCharAt(j, '?');
        cv.drawString(line.c_str(), 4, 18 + i * 16);
      }
      if ((millis() / 500) % 2) {
        int cc = cur - ls[cr];
        cv.fillRect(4 + cc * 8, 18 + (cr - scroll) * 16, 2, 16, C::ACC);
      }
      drawHint("fn+;.,/ mozgás  ctrl+s mentés  esc kész");
      return;
    }
    drawStatus("Jegyzet");
    if (!sdOk) {
      txt("Nincs SD-kártya", SCR_W / 2, 50, C::TEXT, F_UI, lgfx::textdatum_t::top_center);
      txt("Tegyél be egy FAT32 microSD-t,", SCR_W / 2, 70, C::DIM, F_UI, lgfx::textdatum_t::top_center);
      txt("majd indítsd újra az eszközt.", SCR_W / 2, 84, C::DIM, F_UI, lgfx::textdatum_t::top_center);
      drawHint("esc vissza");
      return;
    }
    std::vector<String> L;
    L.push_back("+ Új jegyzet");
    for (auto& f : files) L.push_back(f);
    drawList(L, sel, top, BAR_H + 4, 6);
    if (mode == CONFIRM) {
      drawPanelBox(30, 40, 180, 50);
      txt("Törlöd a jegyzetet?", SCR_W / 2, 48, C::TEXT, F_UI, lgfx::textdatum_t::top_center);
      txt(files[sel - 1], SCR_W / 2, 66, C::ACC2, F_UI, lgfx::textdatum_t::top_center);
      drawHint("enter igen   esc mégse");
    } else {
      drawHint("enter megnyit   del töröl   esc vissza");
    }
  }
};
