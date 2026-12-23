// D82 Air for Cardputer - arculat (szinek, verzio)
// (c) 2026 Dudik Laszlo / .D82lab - d82lab.hu
#pragma once
#include <stdint.h>

#define D82_NAME    "D82 Air"
#define D82_VERSION "2.1.1"

// 1 = az ő/ű betuket ö/ü-re cseréli kijelzéskor (tartalek, ha a font nem tartalmazna ő/ű-t).
#ifndef D82_HU_FALLBACK
#define D82_HU_FALLBACK 0
#endif

static constexpr uint16_t rgb(uint8_t r, uint8_t g, uint8_t b) {
  return (uint16_t)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
}

// A színek témánként változnak (Beállítások > Téma), ezért nem konstansok.
namespace C {
  static uint16_t BG0, BG1, PANEL, PANEL2, LINE, TEXT, DIM, ACC, ACC2, OK, BAD;
  constexpr uint16_t BLACK = 0x0000;
}

struct Theme { const char* name; uint8_t c[11][3]; };
// BG0, BG1, PANEL, PANEL2, LINE, TEXT, DIM, ACC, ACC2, OK, BAD
static const Theme THEMES[] = {
  {"D82 Cián",    {{4,8,18},{12,24,46},{16,26,46},{30,48,82},{48,70,110},{236,242,255},{140,158,194},{0,196,255},{255,138,36},{60,220,130},{255,78,90}}},
  {"Neon lila",   {{12,4,22},{30,10,52},{28,12,48},{62,24,98},{96,48,140},{246,236,255},{176,150,206},{214,80,255},{0,230,210},{80,230,150},{255,70,110}}},
  {"Mátrix",      {{0,8,2},{2,22,8},{4,20,8},{10,48,20},{20,90,40},{200,255,210},{90,170,110},{40,255,110},{200,255,60},{40,255,110},{255,80,60}}},
  {"Naplemente",  {{20,6,14},{52,14,30},{44,12,28},{90,28,52},{140,60,80},{255,240,230},{214,160,150},{255,120,60},{255,60,140},{120,230,120},{255,60,60}}},
  {"Jég",         {{6,14,22},{20,40,58},{18,34,50},{36,66,92},{70,110,140},{240,250,255},{150,180,200},{120,220,255},{255,255,255},{110,240,200},{255,100,120}}},
  {"Arany",       {{10,8,4},{30,24,10},{28,22,10},{60,48,20},{110,90,40},{255,248,230},{200,180,140},{255,196,40},{255,120,30},{140,220,90},{255,80,60}}},
};
static const int N_THEMES = sizeof(THEMES) / sizeof(THEMES[0]);
static void applyTheme(int i) {
  if (i < 0 || i >= N_THEMES) i = 0;
  uint16_t* dst[11] = {&C::BG0, &C::BG1, &C::PANEL, &C::PANEL2, &C::LINE, &C::TEXT, &C::DIM, &C::ACC, &C::ACC2, &C::OK, &C::BAD};
  for (int k = 0; k < 11; k++) *dst[k] = rgb(THEMES[i].c[k][0], THEMES[i].c[k][1], THEMES[i].c[k][2]);
}
static void themeRGB(int i, int k, uint8_t& r, uint8_t& g, uint8_t& b) {
  r = THEMES[i].c[k][0]; g = THEMES[i].c[k][1]; b = THEMES[i].c[k][2];
}
