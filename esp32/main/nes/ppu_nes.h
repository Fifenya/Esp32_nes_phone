#pragma once
#include <stdint.h>
#include <string.h>

// Построчный PPU с регистрами v/t/x (скроллинг и split-screen как на железе).
extern uint8_t* nesChrMap[8];          // 8 окон по 1 КБ

enum { MIR_H, MIR_V, MIR_ONE0, MIR_ONE1 };

struct PPU {
  uint8_t  nametable[2048];
  uint8_t  palette[32];
  uint8_t  oam[256];
  uint8_t  ctrl = 0, mask = 0, status = 0, oamAddr = 0, readBuf = 0, x = 0, w = 0;
  uint16_t v = 0, t = 0;
  uint8_t  mirror = MIR_H;
  bool     nmi = false, chrWritable = false;
  const uint16_t* rgb = nullptr;       // 64 цвета в формате дисплея

  void reset() {
    memset(nametable, 0, sizeof(nametable));
    memset(palette, 0x0F, sizeof(palette));
    memset(oam, 0xFF, sizeof(oam));
    ctrl = mask = status = oamAddr = readBuf = x = w = 0;
    v = t = 0; nmi = false;
  }
  bool rendering() const { return (mask & 0x18) != 0; }

  uint8_t chr(uint16_t a) const { return nesChrMap[(a >> 10) & 7][a & 0x3FF]; }
  uint16_t ntIndex(uint16_t a) const {
    a &= 0xFFF;
    switch (mirror) {
      case MIR_V:    return a & 0x7FF;
      case MIR_H:    return ((a & 0x800) >> 1) | (a & 0x3FF);
      case MIR_ONE0: return a & 0x3FF;
      default:       return 0x400 | (a & 0x3FF);
    }
  }
  static uint8_t palIdx(uint16_t i) {
    i &= 0x1F;
    if ((i & 0x13) == 0x10) i &= ~0x10;
    return (uint8_t)i;
  }
  uint8_t color(uint16_t i) const { return palette[palIdx(i)] & ((mask & 1) ? 0x30 : 0x3F); }

  void incAddr() { v = (v + ((ctrl & 4) ? 32 : 1)) & 0x7FFF; }

  uint8_t readReg(uint16_t a) {
    switch (a & 7) {
      case 2: { uint8_t r = status; status &= ~0x80; w = 0; return r; }
      case 4: return oam[oamAddr];
      case 7: {
        uint16_t p = v & 0x3FFF;
        uint8_t r;
        if (p >= 0x3F00) { r = color(p); readBuf = nametable[ntIndex(p)]; }
        else {
          r = readBuf;
          readBuf = p < 0x2000 ? chr(p) : nametable[ntIndex(p)];
        }
        incAddr();
        return r;
      }
    }
    return 0;
  }
  void writeReg(uint16_t a, uint8_t d) {
    switch (a & 7) {
      case 0:
        if (!(ctrl & 0x80) && (d & 0x80) && (status & 0x80)) nmi = true;
        ctrl = d;
        t = (t & ~0x0C00) | ((uint16_t)(d & 3) << 10);
        break;
      case 1: mask = d; break;
      case 3: oamAddr = d; break;
      case 4: oam[oamAddr++] = d; break;
      case 5:
        if (!w) { t = (t & ~0x001F) | (d >> 3); x = d & 7; }
        else t = (t & ~0x73E0) | ((uint16_t)(d & 7) << 12) | ((uint16_t)(d & 0xF8) << 2);
        w ^= 1; break;
      case 6:
        if (!w) t = (t & 0x00FF) | ((uint16_t)(d & 0x3F) << 8);
        else { t = (t & 0xFF00) | d; v = t; }
        w ^= 1; break;
      case 7: {
        uint16_t p = v & 0x3FFF;
        if (p < 0x2000) { if (chrWritable) nesChrMap[p >> 10][p & 0x3FF] = d; }
        else if (p < 0x3F00) nametable[ntIndex(p)] = d;
        else palette[palIdx(p)] = d & 0x3F;
        incAddr();
        break;
      }
    }
  }

  void startVBlank() { status |= 0x80; if (ctrl & 0x80) nmi = true; }
  void preRender() {
    status &= ~0xE0;
    if (rendering()) v = t;
  }
  // конец видимой строки: следующая строка тайлов + горизонтальный скролл из t
  void endLine() {
    if (!rendering()) return;
    if ((v & 0x7000) != 0x7000) v += 0x1000;
    else {
      v &= ~0x7000;
      int cy = (v >> 5) & 31;
      if (cy == 29) { cy = 0; v ^= 0x0800; }
      else if (cy == 31) cy = 0;
      else cy++;
      v = (v & ~0x03E0) | (cy << 5);
    }
    v = (v & ~0x041F) | (t & 0x041F);
  }

  // out=nullptr — пропуск кадра: считаем только то, что влияет на sprite 0 hit
  void renderLine(int y, uint16_t* out) {
    const int h = (ctrl & 0x20) ? 16 : 8;
    const bool need0 = !(status & 0x40) && (mask & 0x18) == 0x18 &&
                       y - 1 - oam[0] >= 0 && y - 1 - oam[0] < h;
    if (!out && !need0) return;

    uint8_t buf[8 + 256 + 16];         // 2 бита пикселя + номер палитры
    memset(buf, 0, sizeof(buf));
    uint8_t* bg = buf + 8;             // запас слева под fine X
    if (mask & 0x08) {
      uint16_t a = v;
      const int fineY = (a >> 12) & 7;
      const uint16_t base = (ctrl & 0x10) ? 0x1000 : 0;
      uint8_t* p = bg - x;
      for (int i = 0; i < 33; i++, p += 8) {
        const uint8_t tile = nametable[ntIndex(a)];
        const uint8_t at = nametable[ntIndex(0x3C0 | (a & 0x0C00) | ((a >> 4) & 0x38) | ((a >> 2) & 7))];
        const uint8_t pal = ((at >> (((a >> 4) & 4) | (a & 2))) & 3) << 2;
        const uint16_t pa = base + tile * 16 + fineY;
        const unsigned lo = chr(pa), hi = chr(pa + 8);
        if (lo | hi)
          for (int k = 0; k < 8; k++) {
            const unsigned c = ((lo >> (7 - k)) & 1) | (((hi >> (7 - k)) & 1) << 1);
            if (c) p[k] = pal | c;
          }
        if ((a & 31) == 31) a = (a & ~31) ^ 0x0400; else a++;
      }
      if (!(mask & 0x02)) memset(bg, 0, 8);
    }

    uint16_t lut[32];
    if (out) {
      for (int i = 0; i < 32; i++) lut[i] = rgb[color(i)];
      for (int i = 0; i < 256; i++) out[i] = lut[bg[i]];
    }
    if (!(mask & 0x10)) return;

    uint32_t taken[8] = {0};           // меньший индекс OAM имеет приоритет
    int onLine = 0;
    for (int i = 0; i < 64 && onLine < 8; i++) {
      const uint8_t* s = &oam[i * 4];
      int ty = y - 1 - s[0];
      if (ty < 0 || ty >= h) continue;
      onLine++;
      const uint8_t tile = s[1], attr = s[2];
      if (attr & 0x80) ty = h - 1 - ty;
      uint16_t pa;
      if (h == 16) pa = ((tile & 1) ? 0x1000 : 0) + ((tile & 0xFE) + (ty >> 3)) * 16 + (ty & 7);
      else         pa = ((ctrl & 0x08) ? 0x1000 : 0) + tile * 16 + ty;
      const unsigned lo = chr(pa), hi = chr(pa + 8);
      for (int k = 0; k < 8; k++) {
        const int b = (attr & 0x40) ? k : 7 - k;
        const int c = ((lo >> b) & 1) | (((hi >> b) & 1) << 1);
        const int sx = s[3] + k;
        if (!c || sx > 255 || (sx < 8 && !(mask & 0x04))) continue;
        if (taken[sx >> 5] & (1u << (sx & 31))) continue;
        taken[sx >> 5] |= 1u << (sx & 31);
        if (i == 0 && bg[sx] && sx != 255) status |= 0x40;
        if (out && !((attr & 0x20) && bg[sx])) out[sx] = lut[0x10 + (attr & 3) * 4 + c];
      }
      if (!out) break;
    }
  }
};
