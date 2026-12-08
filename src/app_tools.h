// D82 Air - Számológép, Óra/Stopper
#pragma once
#include "core.h"

// ------------------------------------------------------------ kifejezes-kiertekelo
struct Expr {
  const char* p;
  double ans;
  bool ok = true;
  Expr(const char* s, double a) : p(s), ans(a) {}
  void ws() { while (*p == ' ') p++; }
  double expr() {
    double v = term();
    for (;;) {
      ws();
      if (*p == '+') { p++; v += term(); }
      else if (*p == '-') { p++; v -= term(); }
      else break;
    }
    return v;
  }
  double term() {
    double v = factor();
    for (;;) {
      ws();
      if (*p == '*' || *p == 'x') { p++; v *= factor(); }
      else if (*p == '/' || *p == ':') { p++; v /= factor(); }
      else if (*p == '%') { p++; v = fmod(v, factor()); }
      else break;
    }
    return v;
  }
  double factor() {
    double b = unary();
    ws();
    if (*p == '^') { p++; return pow(b, factor()); }
    return b;
  }
  double unary() {
    ws();
    if (*p == '-') { p++; return -unary(); }
    if (*p == '+') { p++; return unary(); }
    return primary();
  }
  double primary() {
    ws();
    if (*p == '(') {
      p++;
      double v = expr();
      ws();
      if (*p == ')') p++; else ok = false;
      return v;
    }
    if (isdigit((unsigned char)*p) || *p == '.') {
      char* e;
      double v = strtod(p, &e);
      if (e == p) { ok = false; return 0; }
      p = e;
      return v;
    }
    if (isalpha((unsigned char)*p)) {
      String id;
      while (isalpha((unsigned char)*p)) id += (char)tolower(*p++);
      if (id == "pi") return PI;
      if (id == "e") return M_E;
      if (id == "ans") return ans;
      double a = primary();
      const double D = PI / 180.0;  // fokban szamol
      if (id == "sqrt" || id == "gyok") return sqrt(a);
      if (id == "sin") return sin(a * D);
      if (id == "cos") return cos(a * D);
      if (id == "tan") return tan(a * D);
      if (id == "ln") return log(a);
      if (id == "log") return log10(a);
      if (id == "abs") return fabs(a);
      ok = false;
      return 0;
    }
    ok = false;
    return 0;
  }
  bool eval(double& out) {
    out = expr();
    ws();
    if (*p) ok = false;
    return ok && !isnan(out);
  }
};

static String fmtNum(double v) {
  char t[32];
  if (isinf(v)) return String(v > 0 ? "végtelen" : "-végtelen");
  if (fabs(v - llround(v)) < 1e-9 && fabs(v) < 1e15) snprintf(t, sizeof(t), "%lld", (long long)llround(v));
  else snprintf(t, sizeof(t), "%.10g", v);
  return String(t);
}

struct CalcApp : App {
  LineInput in;
  std::vector<String> hist;
  double ans = 0;
  String err;
  const char* title() override { return "Számológép"; }
  void enter() override { in.maxLen = 60; err = ""; }
  bool onKey(const Key& k) override {
    if (k.esc) return false;
    err = "";
    if (k.enter) {
      if (!in.s.length()) return true;
      double v;
      Expr e(in.s.c_str(), ans);
      if (e.eval(v)) {
        hist.push_back(in.s + " = " + fmtNum(v));
        if (hist.size() > 20) hist.erase(hist.begin());
        ans = v;
        in.s = "";
      } else {
        err = "Hibás kifejezés";
      }
      return true;
    }
    if (k.tab) { in.s = ""; return true; }
    in.key(k);
    return true;
  }
  void draw() override {
    drawBg();
    drawStatus("Számológép");
    cv.setFont(F_UI);
    int y = 82;
    for (int i = (int)hist.size() - 1; i >= 0 && y > BAR_H + 2; i--) {
      y -= 15;
      txt(hist[i], 234, y, i == (int)hist.size() - 1 ? C::TEXT : C::DIM, F_UI, lgfx::textdatum_t::top_right);
    }
    in.draw(4, 86, 232, false);
    if (err.length()) txt(err, 6, 107, C::BAD);
    else txt("ans = " + fmtNum(ans), 6, 107, C::DIM);
    drawHint("+ - * / ^ ( ) sqrt sin cos ln  tab törlés");
  }
};

// ------------------------------------------------------------ ora + stopper
static const char* HU_MONTH[12] = {"január", "február", "március", "április", "május", "június",
                                   "július", "augusztus", "szeptember", "október", "november", "december"};
static const char* HU_DAY[7] = {"vasárnap", "hétfő", "kedd", "szerda", "csütörtök", "péntek", "szombat"};

struct ClockApp : App {
  bool stopwatch = false, running = false;
  uint32_t startMs = 0, acc = 0;
  const char* title() override { return "Óra"; }
  bool keepAwake() override { return true; }   // asztali ora mod
  uint32_t elapsed() { return acc + (running ? millis() - startMs : 0); }
  bool onKey(const Key& k) override {
    if (k.esc) return false;
    if (k.tab || k.left || k.right) { stopwatch = !stopwatch; return true; }
    if (stopwatch) {
      if (k.enter || k.ch == ' ') {
        if (running) { acc += millis() - startMs; running = false; }
        else { startMs = millis(); running = true; }
      }
      if (k.del && !running) acc = 0;
    }
    return true;
  }
  void draw() override {
    drawBg();
    drawStatus(stopwatch ? "Stopper" : "Óra");
    char b[16];
    if (!stopwatch) {
      struct tm t;
      if (nowTm(t)) {
        snprintf(b, sizeof(b), "%02d:%02d", t.tm_hour, t.tm_min);
        txt(b, 104, 62, C::TEXT, &fonts::Font7, lgfx::textdatum_t::middle_center);
        snprintf(b, sizeof(b), "%02d", t.tm_sec);
        txt(b, 214, 70, C::ACC, &fonts::FreeSansBold12pt7b, lgfx::textdatum_t::middle_center);
        char d[64];
        snprintf(d, sizeof(d), "%d. %s %d., %s", t.tm_year + 1900, HU_MONTH[t.tm_mon], t.tm_mday, HU_DAY[t.tm_wday]);
        txt(d, SCR_W / 2, 99, C::DIM, F_UI, lgfx::textdatum_t::top_center);
      } else {
        txt("--:--", SCR_W / 2, 58, C::LINE, &fonts::Font7, lgfx::textdatum_t::middle_center);
        txt("Csatlakozz WiFi-hez a pontos időhöz", SCR_W / 2, 99, C::DIM, F_UI, lgfx::textdatum_t::top_center);
      }
      drawHint("tab stopper   esc vissza");
    } else {
      uint32_t e = elapsed();
      uint32_t m = e / 60000, s = (e / 1000) % 60, ds = (e / 100) % 10;
      snprintf(b, sizeof(b), "%02u:%02u", (unsigned)m, (unsigned)s);
      txt(b, 104, 62, running ? C::ACC : C::TEXT, &fonts::Font7, lgfx::textdatum_t::middle_center);
      snprintf(b, sizeof(b), ".%u", (unsigned)ds);
      txt(b, 214, 70, C::ACC2, &fonts::FreeSansBold12pt7b, lgfx::textdatum_t::middle_center);
      txt(running ? "Fut..." : (e ? "Megállítva" : "Kész az indításra"), SCR_W / 2, 99, C::DIM, F_UI, lgfx::textdatum_t::top_center);
      drawHint("space indít/állít   del nulláz   tab óra");
    }
  }
};
