// D82 Air - Kígyó játék
#pragma once
#include "core.h"

struct SnakeApp : App {
  enum { CELL = 8, GW = 30, GH = 13, OY = BAR_H + 2 };
  enum State { READY, PLAY, OVER } st = READY;
  struct P { int8_t x, y; };
  std::vector<P> body;
  P food{0, 0};
  int dx = 1, dy = 0, ndx = 1, ndy = 0;
  uint32_t last = 0, stepMs = 140;
  int score = 0;

  const char* title() override { return "Kígyó"; }
  bool keepAwake() override { return st == PLAY; }

  void placeFood() {
    for (int t = 0; t < 500; t++) {
      P f{(int8_t)random(GW), (int8_t)random(GH)};
      bool hit = false;
      for (auto& b : body) if (b.x == f.x && b.y == f.y) { hit = true; break; }
      if (!hit) { food = f; return; }
    }
  }
  void reset() {
    body.clear();
    for (int i = 0; i < 4; i++) body.push_back({(int8_t)(8 - i), (int8_t)(GH / 2)});
    dx = ndx = 1; dy = ndy = 0;
    score = 0; stepMs = 140;
    placeFood();
    st = PLAY;
    last = millis();
  }
  void enter() override { st = READY; }
  bool onKey(const Key& k) override {
    if (k.esc) return false;
    if (st != PLAY) { if (k.enter || k.ch == ' ') reset(); return true; }
    if (k.up && dy == 0)    { ndx = 0; ndy = -1; }
    if (k.down && dy == 0)  { ndx = 0; ndy = 1; }
    if (k.left && dx == 0)  { ndx = -1; ndy = 0; }
    if (k.right && dx == 0) { ndx = 1; ndy = 0; }
    return true;
  }
  void update() override {
    if (st != PLAY || millis() - last < stepMs) return;
    last = millis();
    dx = ndx; dy = ndy;
    P h{(int8_t)(body[0].x + dx), (int8_t)(body[0].y + dy)};
    bool dead = h.x < 0 || h.y < 0 || h.x >= GW || h.y >= GH;
    for (size_t i = 0; !dead && i + 1 < body.size(); i++) if (body[i].x == h.x && body[i].y == h.y) dead = true;
    if (dead) {
      st = OVER;
      beep(220, 250);
      if (score > S.snakeHi) { S.snakeHi = score; saveSettings(); }
      return;
    }
    body.insert(body.begin(), h);
    if (h.x == food.x && h.y == food.y) {
      score++;
      if (stepMs > 60) stepMs -= 4;
      beep(1800, 25);
      placeFood();
    } else {
      body.pop_back();
    }
  }
  void draw() override {
    drawBg();
    char t[40];
    snprintf(t, sizeof(t), "Kígyó   %d pont   rekord: %u", score, (unsigned)S.snakeHi);
    drawStatus(t);
    cv.fillRect(0, OY, GW * CELL, GH * CELL, C::BG0);
    cv.drawRect(0, OY - 1, GW * CELL, GH * CELL + 2, C::LINE);
    cv.fillCircle(food.x * CELL + 4, OY + food.y * CELL + 4, 3, C::ACC2);
    for (size_t i = 0; i < body.size(); i++)
      cv.fillRoundRect(body[i].x * CELL + 1, OY + body[i].y * CELL + 1, CELL - 2, CELL - 2, 2, i == 0 ? C::TEXT : C::ACC);
    if (st != PLAY) {
      drawPanelBox(40, 34, 160, 50);
      txt(st == READY ? "Kígyó" : "Vége a játéknak!", SCR_W / 2, 42, C::TEXT, F_UI, lgfx::textdatum_t::top_center);
      txt("enter: indítás   ; . , / irány", SCR_W / 2, 62, C::DIM, F_UI, lgfx::textdatum_t::top_center);
    }
    cv.fillRect(0, HINT_Y, SCR_W, SCR_H - HINT_Y, C::PANEL);
    txt("esc kilépés", SCR_W / 2, HINT_Y + 1, C::DIM, F_UI, lgfx::textdatum_t::top_center);
  }
};
