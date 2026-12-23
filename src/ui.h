// D82 Air for Cardputer - logo, ikonok
// (c) 2026 Dudik Laszlo / .D82lab
#pragma once
#include "core.h"

// .D82 logo: cian pont + "D82". baseline = a betuk alapvonala
static void drawLogo(int cx, int baseline, bool big) {
  const lgfx::IFont* f = big ? &fonts::FreeSansBold24pt7b : &fonts::FreeSansBold12pt7b;
  int dotR = big ? 5 : 3;
  cv.setFont(f);
  cv.setTextSize(1);
  int w = cv.textWidth("D82");
  int x = cx + dotR + 2;
  cv.setTextDatum(lgfx::textdatum_t::baseline_center);
  cv.setTextColor(C::TEXT);
  cv.drawString("D82", x, baseline);
  cv.fillCircle(x - w / 2 - dotR - 3, baseline - dotR, dotR, C::ACC);
}

static void drawAirMark(int cx, int y) {
  cv.drawFastHLine(cx - 52, y, 104, C::LINE);
  cv.drawFastHLine(cx - 14, y, 28, C::ACC);
  const char* L[3] = {"A", "I", "R"};
  for (int i = 0; i < 3; i++)
    txt(L[i], cx + (i - 1) * 16, y + 5, C::ACC, &fonts::FreeSansBold9pt7b, lgfx::textdatum_t::top_center);
}

enum IconId { IC_MESH, IC_NOTES, IC_CALC, IC_FILES, IC_WIFI, IC_CLOCK, IC_SNAKE, IC_SETTINGS, IC_ABOUT, IC_BLE, IC_IR, IC_SPECTRUM, IC_LEVEL, IC_MATRIX, IC_NETSCOPE, IC_WEATHER, IC_FX, IC_MAZE, IC_GATOR, IC_SCOPE };

static uint16_t lighten(uint16_t c, int amt) {
  int r = ((c >> 11) & 31) * 255 / 31, g = ((c >> 5) & 63) * 255 / 63, b = (c & 31) * 255 / 31;
  r = std::min(255, r + amt); g = std::min(255, g + amt); b = std::min(255, b + amt);
  return rgb(r, g, b);
}

static void drawIcon(int id, int cx, int cy, uint16_t col, bool sel) {
  const int h = 17;  // fel-meret (34x34 csempe)
  if (sel) {
    cv.drawRoundRect(cx - h - 4, cy - h - 4, 2 * h + 8, 2 * h + 8, 11, C::ACC);
    cv.drawRoundRect(cx - h - 3, cy - h - 3, 2 * h + 6, 2 * h + 6, 10, C::ACC);
  }
  cv.fillRoundRect(cx - h, cy - h, 2 * h, 2 * h, 8, col);
  cv.fillRoundRect(cx - h + 1, cy - h + 1, 2 * h - 2, h, 7, lighten(col, 28));
  cv.fillRect(cx - h + 1, cy - 4, 2 * h - 2, 6, col);
  const uint16_t W = C::TEXT;
  switch (id) {
    case IC_MESH:   // buborek + radiohullam
      cv.fillRoundRect(cx - 12, cy - 6, 20, 15, 5, W);
      cv.fillTriangle(cx - 8, cy + 8, cx - 2, cy + 8, cx - 10, cy + 13, W);
      for (int i = 0; i < 3; i++) cv.fillCircle(cx - 7 + i * 5, cy + 1, 1, col);
      cv.fillArc(cx + 6, cy - 6, 6, 4, 270, 360, W);
      cv.fillArc(cx + 6, cy - 6, 11, 9, 270, 360, W);
      break;
    case IC_NOTES:
      cv.fillRect(cx - 9, cy - 12, 18, 24, W);
      cv.fillTriangle(cx + 3, cy - 12, cx + 9, cy - 12, cx + 9, cy - 6, col);
      for (int i = 0; i < 4; i++) cv.drawFastHLine(cx - 6, cy - 5 + i * 5, 12, col);
      break;
    case IC_CALC:
      cv.fillRoundRect(cx - 10, cy - 12, 20, 24, 3, W);
      cv.fillRect(cx - 7, cy - 9, 14, 5, col);
      for (int r = 0; r < 3; r++)
        for (int c = 0; c < 3; c++) cv.fillRect(cx - 7 + c * 5, cy - 2 + r * 4, 3, 3, (r == 2 && c == 2) ? C::ACC2 : col);
      break;
    case IC_FILES:
      cv.fillRoundRect(cx - 12, cy - 9, 11, 6, 2, W);
      cv.fillRoundRect(cx - 12, cy - 6, 24, 17, 3, W);
      cv.drawFastHLine(cx - 9, cy - 2, 18, col);
      break;
    case IC_WIFI:
      cv.fillArc(cx, cy + 9, 17, 14, 225, 315, W);
      cv.fillArc(cx, cy + 9, 11, 8, 225, 315, W);
      cv.fillCircle(cx, cy + 7, 3, W);
      break;
    case IC_CLOCK:
      cv.fillCircle(cx, cy, 12, W);
      cv.drawWideLine(cx, cy, cx, cy - 8, 1.5f, col);
      cv.drawWideLine(cx, cy, cx + 6, cy + 2, 1.5f, col);
      cv.fillCircle(cx, cy, 2, C::ACC2);
      break;
    case IC_SNAKE: {
      const int8_t pts[7][2] = {{-10, 6}, {-5, 6}, {0, 6}, {0, 1}, {0, -4}, {5, -4}, {10, -4}};
      for (int i = 0; i < 7; i++) cv.fillRoundRect(cx + pts[i][0] - 2, cy + pts[i][1] - 2, 5, 5, 1, W);
      cv.fillCircle(cx - 9, cy - 8, 3, C::ACC2);
      break;
    }
    case IC_SETTINGS:
      for (int i = 0; i < 8; i++) {
        float a = i * PI / 4;
        cv.fillCircle(cx + cosf(a) * 10, cy + sinf(a) * 10, 3, W);
      }
      cv.fillCircle(cx, cy, 10, W);
      cv.fillCircle(cx, cy, 4, col);
      break;
    case IC_BLE:    // Bluetooth rúna + hullámok
      cv.drawWideLine(cx - 2, cy - 11, cx - 2, cy + 11, 1.5f, W);
      cv.drawWideLine(cx - 2, cy - 11, cx + 5, cy - 5, 1.5f, W);
      cv.drawWideLine(cx + 5, cy - 5, cx - 8, cy + 5, 1.5f, W);
      cv.drawWideLine(cx - 2, cy + 11, cx + 5, cy + 5, 1.5f, W);
      cv.drawWideLine(cx + 5, cy + 5, cx - 8, cy - 5, 1.5f, W);
      cv.fillArc(cx + 4, cy, 12, 10, -45.0f, 45.0f, W);
      break;
    case IC_IR:     // távirányító + infra sugár
      cv.fillRoundRect(cx - 6, cy - 6, 12, 20, 3, W);
      cv.fillCircle(cx, cy - 1, 2, C::BAD);
      for (int i = 0; i < 3; i++) cv.fillRect(cx - 3 + i * 2, cy + 5, 1, 1, col);
      cv.fillArc(cx, cy - 6, 7, 5, 230, 310, W);
      cv.fillArc(cx, cy - 6, 12, 10, 230, 310, W);
      break;
    case IC_SPECTRUM: {
      const int8_t hs[6] = {8, 16, 22, 13, 18, 9};
      for (int i = 0; i < 6; i++) cv.fillRect(cx - 12 + i * 4, cy + 11 - hs[i], 3, hs[i], i == 2 ? C::ACC2 : W);
      break;
    }
    case IC_LEVEL:
      cv.fillRoundRect(cx - 13, cy - 5, 26, 10, 5, W);
      cv.fillCircle(cx + 3, cy, 3, C::OK);
      cv.drawFastVLine(cx - 4, cy - 5, 10, col);
      cv.drawFastVLine(cx + 9, cy - 5, 10, col);
      break;
    case IC_MATRIX:
      txt("01", cx, cy - 6, C::OK, &fonts::Font0, lgfx::textdatum_t::middle_center);
      txt("D8", cx - 3, cy + 2, W, &fonts::Font0, lgfx::textdatum_t::middle_center);
      txt("2>", cx + 3, cy + 10, C::ACC, &fonts::Font0, lgfx::textdatum_t::middle_center);
      break;
    case IC_NETSCOPE:   // radar
      cv.drawCircle(cx, cy, 12, W); cv.drawCircle(cx, cy, 7, W);
      cv.fillArc(cx, cy, 12, 0, 300, 340, C::OK);
      cv.drawLine(cx, cy, cx + 9, cy - 8, W);
      cv.fillCircle(cx - 5, cy + 4, 2, C::ACC2); cv.fillCircle(cx + 6, cy + 5, 2, C::ACC2);
      break;
    case IC_WEATHER:
      cv.fillCircle(cx - 4, cy - 4, 7, rgb(255, 200, 40));
      cv.fillCircle(cx - 2, cy + 5, 5, W); cv.fillCircle(cx + 5, cy + 3, 7, W); cv.fillRoundRect(cx - 7, cy + 4, 20, 7, 3, W);
      break;
    case IC_FX:
      txt("Ft", cx - 2, cy + 1, W, &fonts::FreeSansBold12pt7b, lgfx::textdatum_t::middle_center);
      cv.drawLine(cx + 6, cy - 12, cx + 12, cy - 6, C::OK); cv.drawLine(cx + 12, cy - 12, cx + 12, cy - 6, C::OK); cv.drawLine(cx + 6, cy - 6, cx + 12, cy - 6, C::OK);
      break;
    case IC_MAZE:
      cv.drawRect(cx - 12, cy - 12, 24, 24, W);
      cv.drawFastHLine(cx - 12, cy - 4, 14, W); cv.drawFastVLine(cx + 2, cy - 4, 10, W);
      cv.drawFastHLine(cx - 6, cy + 5, 18, W); cv.drawFastVLine(cx - 6, cy - 12, 4, W);
      cv.fillCircle(cx - 8, cy + 8, 3, C::ACC2);
      break;
    case IC_GATOR:
      cv.fillRoundRect(cx - 13, cy - 4, 26, 12, 5, rgb(90, 200, 90));
      cv.fillRoundRect(cx - 2, cy - 9, 15, 9, 4, rgb(90, 200, 90));
      cv.fillCircle(cx + 3, cy - 7, 3, W); cv.fillCircle(cx + 3, cy - 7, 1, C::BLACK);
      for (int i = 0; i < 4; i++) cv.fillTriangle(cx - 1 + i * 3, cy, cx + 1 + i * 3, cy, cx + i * 3, cy + 2, W);
      break;
    case IC_SCOPE:
      cv.drawRect(cx - 13, cy - 10, 26, 20, W);
      for (int i = 0; i < 24; i++) { int y = cy + (int)(sinf(i * 0.55f) * 6); cv.drawPixel(cx - 12 + i, y, C::OK); cv.drawPixel(cx - 12 + i, y + 1, C::OK); }
      break;
    case IC_ABOUT:
      cv.fillCircle(cx, cy - 8, 3, W);
      cv.fillRoundRect(cx - 2, cy - 3, 5, 14, 2, W);
      break;
  }
}
