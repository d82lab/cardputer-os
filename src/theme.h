// D82 Air for Cardputer - arculat (szinek, verzio)
// (c) 2026 Dudik Laszlo / .D82lab - d82lab.hu
#pragma once
#include <stdint.h>

#define D82_NAME    "D82 Air"
#define D82_VERSION "1.0.2"

// 1 = az ő/ű betuket ö/ü-re cseréli kijelzéskor (tartalek, ha a font nem tartalmazna ő/ű-t).
#ifndef D82_HU_FALLBACK
#define D82_HU_FALLBACK 0
#endif

static constexpr uint16_t rgb(uint8_t r, uint8_t g, uint8_t b) {
  return (uint16_t)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
}

namespace C {
  constexpr uint16_t BG0    = rgb(4, 8, 18);      // hatter teteje
  constexpr uint16_t BG1    = rgb(12, 24, 46);    // hatter alja
  constexpr uint16_t PANEL  = rgb(16, 26, 46);    // savok
  constexpr uint16_t PANEL2 = rgb(30, 48, 82);    // kijeloles
  constexpr uint16_t LINE   = rgb(48, 70, 110);
  constexpr uint16_t TEXT   = rgb(236, 242, 255);
  constexpr uint16_t DIM    = rgb(140, 158, 194);
  constexpr uint16_t ACC    = rgb(0, 196, 255);   // D82 cian
  constexpr uint16_t ACC2   = rgb(255, 138, 36);  // D82 narancs
  constexpr uint16_t OK     = rgb(60, 220, 130);
  constexpr uint16_t BAD    = rgb(255, 78, 90);
  constexpr uint16_t BLACK  = 0x0000;
}
