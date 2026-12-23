#pragma once
// Sega Master System / Game Gear / SG-1000: VDP mode 4 и режимы TMS9918, SN76489, мапперы Sega и Codemasters.
#include <stdint.h>
#include <string.h>
#include "z80.h"

struct Psg {
  uint16_t tone[3] = {0, 0, 0}, lfsr = 0x8000;
  uint8_t vol[4] = {15, 15, 15, 15}, noise = 0, latch = 0;
  int32_t cnt[4] = {0, 0, 0, 0};
  bool out[4] = {false, false, false, false};

  void write(uint8_t v) {
    if (v & 0x80) latch = (v >> 4) & 7;
    const int ch = latch >> 1;
    if (latch & 1) vol[ch] = v & 15;
    else if (ch == 3) { noise = v & 7; lfsr = 0x8000; }
    else if (v & 0x80) tone[ch] = (tone[ch] & 0x3F0) | (v & 15);
    else tone[ch] = (tone[ch] & 15) | ((v & 0x3F) << 4);
  }
  // 128 = тишина
  uint8_t sample() {
    static const uint8_t level[16] = {31, 25, 20, 16, 12, 10, 8, 6, 5, 4, 3, 2, 2, 1, 1, 0};
    const int32_t step = 664771;       // 3579545/16/22056 в формате 16.16
    int sum = 0;
    for (int i = 0; i < 3; i++) {
      if (tone[i] <= 1) out[i] = true;  // так игры играют оцифрованный звук
      else {
        cnt[i] -= step;
        while (cnt[i] <= 0) { cnt[i] += (int32_t)tone[i] << 16; out[i] = !out[i]; }
      }
      if (out[i]) sum += level[vol[i]];
    }
    int per = (noise & 3) == 3 ? tone[2] : 0x10 << (noise & 3);
    if (per < 1) per = 1;
    cnt[3] -= step;
    while (cnt[3] <= 0) {
      cnt[3] += per << 16;
      out[3] = !out[3];
      if (out[3]) {
        const unsigned fb = (noise & 4) ? ((lfsr ^ (lfsr >> 3)) & 1) : (lfsr & 1);
        lfsr = (lfsr >> 1) | (fb << 15);
      }
    }
    if (lfsr & 1) sum += level[vol[3]];
    return (uint8_t)(128 + sum);
  }
};

struct Sms {
  static constexpr int CART_RAM = 8192;

  Z80<Sms> cpu{*this};
  Psg psg;
  uint8_t ram[8192], cart[CART_RAM];
  uint8_t vram[16384];
  uint8_t cram[64];
  uint16_t lut[48];                    // 0..31 — CRAM, 32..47 — цвета TMS9918
  uint8_t reg[16];
  const uint8_t *rom = nullptr;
  uint32_t romSize = 0;
  const uint8_t *page[48];             // $0000-$BFFF окнами по 1 КБ
  uint8_t bank[3];
  uint8_t mapCtrl = 0;
  bool gg = false, sg = false, codemasters = false, sramDirty = false;

  uint16_t addr = 0;
  uint8_t code = 0, first = 0, readBuf = 0, status = 0, cramLatch = 0;
  uint8_t lineCounter = 0xFF, vscroll = 0, ioCtrl = 0xFF;
  bool second = false, linePending = false, pauseHeld = false;
  int line = 0, budget = 0;
  uint8_t pad = 0xFF;                  // порт $DC, активный уровень — 0
  bool start = false;

  static uint16_t rgb(int r, int g, int b) {   // формат gfx.h: RGB565, байты переставлены
    return (uint16_t)((r & 0xF8) | (g >> 5) | ((g & 0x1C) << 11) | ((b & 0xF8) << 5));
  }

  void load(const uint8_t *data, uint32_t size, bool gameGear, bool sg1000 = false) {
    if (size % 16384 == 512) { data += 512; size -= 512; }    // заголовок копировщика
    rom = data; romSize = size; gg = gameGear; sg = sg1000;
    codemasters = false;
    if (size >= 0x8000 && !sg) {
      const unsigned sum = data[0x7FE6] | data[0x7FE7] << 8, inv = data[0x7FE8] | data[0x7FE9] << 8;
      codemasters = sum && sum + inv == 0x10000;
    }
    memset(cart, 0, sizeof(cart));
    sramDirty = false;
    reset();
  }

  void reset() {
    cpu.a = cpu.f = 0xFF; cpu.pc = 0; cpu.sp = 0xDFF0; cpu.im = 1;
    cpu.iff1 = cpu.iff2 = cpu.halted = cpu.eiDelay = false;
    cpu.setBC(0); cpu.setDE(0); cpu.setHL(0); cpu.ix = cpu.iy = 0;
    psg = Psg();
    memset(ram, 0, sizeof(ram)); memset(vram, 0, sizeof(vram)); memset(cram, 0, sizeof(cram));
    memset(lut, 0, sizeof(lut)); memset(reg, 0, sizeof(reg));
    if (!sg) { reg[0] = 0x36; reg[1] = 0x80; reg[2] = 0xFF; reg[5] = 0xFF; reg[6] = 0xFB; reg[10] = 0xFF; }
    static const uint32_t tms[16] = {
      0x000000, 0x000000, 0x21C842, 0x5EDC78, 0x5455ED, 0x7D76FC, 0xD4524D, 0x42EBF5,
      0xFC5554, 0xFF7978, 0xD4C154, 0xE6CE80, 0x21B03B, 0xC95BBA, 0xCCCCCC, 0xFFFFFF};
    for (int i = 0; i < 16; i++) lut[32 + i] = rgb(tms[i] >> 16, (tms[i] >> 8) & 255, tms[i] & 255);
    addr = 0; code = first = readBuf = status = cramLatch = vscroll = 0;
    lineCounter = 0xFF; ioCtrl = 0xFF; second = linePending = pauseHeld = false;
    budget = 0; mapCtrl = 0;
    bank[0] = 0; bank[1] = 1; bank[2] = codemasters ? 0 : 2;
    updateMap();
  }

  void updateMap() {
    for (int i = 0; i < 48; i++) {
      const uint32_t off = (uint32_t)bank[i / 16] * 16384 + (i % 16) * 1024;
      page[i] = rom + off % romSize;
    }
    if (!codemasters) page[0] = rom;   // первый килобайт всегда из начала ROM
    // на некоторых картриджах SG-1000 есть ОЗУ в $8000-$BFFF
    if ((mapCtrl & 0x08) || (sg && romSize <= 0x8000))
      for (int i = 32; i < 48; i++) page[i] = cart + ((i - 32) % (CART_RAM / 1024)) * 1024;
  }

  // ---- шина Z80 ----
  uint8_t rd(uint16_t a) {
    if (a >= 0xC000) return ram[a & (sg ? 0x3FF : 0x1FFF)];
    return page[a >> 10][a & 0x3FF];
  }
  void wr(uint16_t a, uint8_t v) {
    if (a >= 0xC000) {
      ram[a & (sg ? 0x3FF : 0x1FFF)] = v;
      if (a >= 0xFFFC && !codemasters && !sg) {
        if (a == 0xFFFC) mapCtrl = v; else bank[a - 0xFFFD] = v;
        updateMap();
      }
    } else if (codemasters && (a == 0x0000 || a == 0x4000 || a == 0x8000)) {
      bank[a >> 14] = v;
      updateMap();
    } else if (a >= 0x8000 && ((mapCtrl & 0x08) || (sg && romSize <= 0x8000))) {
      uint8_t &cell = cart[(a - 0x8000) % CART_RAM];
      if (cell != v) { cell = v; sramDirty = true; }
    }
  }
  uint8_t in(uint8_t port) {
    if (gg && port == 0) return (start ? 0x00 : 0x80) | 0x40;
    switch (port & 0xC1) {
      case 0x40: {                                     // счётчик строк (NTSC)
        const int v = line <= 0xDA ? line : line - 6;
        return (uint8_t)v;
      }
      case 0x41: return 0;
      case 0x80: {
        second = false;
        const uint8_t v = readBuf;
        readBuf = vram[addr]; addr = (addr + 1) & 0x3FFF;
        return v;
      }
      case 0x81: {
        const uint8_t v = status | 0x1F;
        status = 0; linePending = false; second = false;
        return v;
      }
      case 0xC0: return pad;
      case 0xC1: {
        uint8_t v = 0xFF;
        if (!(ioCtrl & 0x02)) v = (v & ~0x40) | ((ioCtrl << 1) & 0x40);
        if (!(ioCtrl & 0x08)) v = (v & ~0x80) | (ioCtrl & 0x80);
        return v;
      }
    }
    return 0xFF;
  }
  void out(uint8_t port, uint8_t v) {
    if (gg && port < 7) return;                        // связь и стерео не эмулируются
    switch (port & 0xC1) {
      case 0x01: ioCtrl = v; break;
      case 0x40: case 0x41: psg.write(v); break;
      case 0x80: vdpData(v); break;
      case 0x81: vdpControl(v); break;
    }
  }

  void vdpData(uint8_t v) {
    second = false;
    readBuf = v;
    if (code == 3 && !sg) {
      if (!gg) {
        const int i = addr & 31;
        cram[i] = v;
        lut[i] = rgb((v & 3) * 85, ((v >> 2) & 3) * 85, ((v >> 4) & 3) * 85);
      } else if (!(addr & 1)) cramLatch = v;
      else {
        const int i = (addr >> 1) & 31;
        lut[i] = rgb((cramLatch & 15) * 17, (cramLatch >> 4) * 17, (v & 15) * 17);
      }
    } else vram[addr] = v;
    addr = (addr + 1) & 0x3FFF;
  }
  void vdpControl(uint8_t v) {
    if (!second) {
      first = v; second = true;
      addr = (addr & 0x3F00) | v;
      return;
    }
    second = false;
    addr = ((v & 0x3F) << 8) | first;
    code = v >> 6;
    if (code == 0) { readBuf = vram[addr]; addr = (addr + 1) & 0x3FFF; }
    else if (code == 2 && (v & 15) < 11) reg[v & 15] = first;
  }

  // ---- картинка ----
  static uint32_t planes(const uint8_t *p) { uint32_t v; memcpy(&v, p, 4); return v; }
  static int pixel(uint32_t p, int bit) {
    return ((p >> bit) & 1) | (((p >> (bit + 8)) & 1) << 1) | (((p >> (bit + 16)) & 1) << 2) |
           (((p >> (bit + 24)) & 1) << 3);
  }

  // Режимы TMS9918 (SG-1000 и редкие игры Master System)
  void renderTms(int y, uint8_t *px) {
    const uint8_t back = reg[7] & 15;
    if (!(reg[1] & 0x40)) { memset(px, 32 + back, 256); return; }
    const int nt = (reg[2] & 0x0F) << 10;
    const int row = y >> 3;
    const bool text = reg[1] & 0x10, multi = reg[1] & 0x08, g2 = reg[0] & 0x02;
    auto colour = [back](int c) { return (uint8_t)(32 + (c ? c : back)); };

    if (text) {                                        // 40 символов по 6 точек
      memset(px, 32 + back, 256);
      const int pg = (reg[4] & 7) << 11;
      for (int col = 0; col < 40; col++) {
        const uint8_t bits = vram[pg + vram[(nt + row * 40 + col) & 0x3FFF] * 8 + (y & 7)];
        for (int k = 0; k < 6; k++) px[8 + col * 6 + k] = colour((bits & (0x80 >> k)) ? reg[7] >> 4 : back);
      }
      return;                                          // спрайтов в этом режиме нет
    }
    for (int col = 0; col < 32; col++) {
      const int ch = vram[(nt + row * 32 + col) & 0x3FFF];
      uint8_t bits, col2;
      if (multi) {
        bits = 0xF0;
        col2 = vram[((reg[4] & 7) << 11) + ch * 8 + ((y >> 2) & 7)];
      } else if (g2) {
        const int idx = (y >> 6) * 256 + ch;
        bits = vram[(((reg[4] & 4) << 11) + (idx & (((reg[4] & 3) << 8) | 0xFF)) * 8 + (y & 7)) & 0x3FFF];
        col2 = vram[(((reg[3] & 0x80) << 6) + (idx & (((reg[3] & 0x7F) << 3) | 7)) * 8 + (y & 7)) & 0x3FFF];
      } else {
        bits = vram[((reg[4] & 7) << 11) + ch * 8 + (y & 7)];
        col2 = vram[((reg[3] << 6) + (ch >> 3)) & 0x3FFF];
      }
      const uint8_t fg = colour(col2 >> 4), bg = colour(col2 & 15);
      for (int k = 0; k < 8; k++) px[col * 8 + k] = (bits & (0x80 >> k)) ? fg : bg;
    }

    const int sat = (reg[5] & 0x7F) << 7, patterns = (reg[6] & 7) << 11;
    const int size = (reg[1] & 0x02) ? 16 : 8, zoom = reg[1] & 1;
    uint32_t taken[8] = {0}, shown[8] = {0};
    int count = 0;
    for (int i = 0; i < 32; i++) {
      const uint8_t *s = vram + sat + i * 4;
      if (s[0] == 0xD0) break;
      const int top = (s[0] > 0xD0 ? s[0] - 256 : s[0]) + 1;
      if (y < top || y >= top + (size << zoom)) continue;
      if (++count > 4) {
        if (!(status & 0x40)) status = (status & 0xA0) | 0x40 | i;
        break;
      }
      const int line_ = (y - top) >> zoom;
      const int name = size == 16 ? s[2] & ~3 : s[2];
      unsigned bits = vram[(patterns + name * 8 + line_) & 0x3FFF] << 8;
      if (size == 16) bits |= vram[(patterns + name * 8 + line_ + 16) & 0x3FFF];
      const int x0 = s[1] - ((s[3] & 0x80) ? 32 : 0), c = s[3] & 15;
      for (int k = 0; k < (size << zoom); k++) {
        const int x = x0 + k;
        if (x < 0 || x > 255 || !(bits & (0x8000 >> (k >> zoom)))) continue;
        const uint32_t m = 1u << (x & 31);
        if (taken[x >> 5] & m) status |= 0x20;
        taken[x >> 5] |= m;
        if (c && !(shown[x >> 5] & m)) { px[x] = 32 + c; shown[x >> 5] |= m; }
      }
    }
  }

  // Индексы строки y в px[0..255]; 0x40 — тайл поверх спрайтов
  void renderLine(int y, uint8_t *px, bool draw) {
    if (sg || (!gg && !(reg[0] & 0x04))) { renderTms(y, px); return; }
    uint8_t buf[8 + 256 + 8];
    memset(buf, 0, sizeof(buf));
    uint8_t *bg = buf + 8;
    const uint8_t backdrop = 16 + (reg[7] & 15);
    if (!(reg[1] & 0x40)) { memset(px, backdrop, 256); return; }

    if (draw) {
      const int nt = (reg[2] & 0x0E) << 10;
      const int hs = ((reg[0] & 0x40) && y < 16) ? 0 : reg[8];
      for (int col = -1; col < 32; col++) {
        const int vs = ((reg[0] & 0x80) && col >= 24) ? 0 : vscroll;
        const int ly = (y + vs) % 224;
        const int nc = (col - (hs >> 3)) & 31;
        const uint8_t *en = vram + ((nt + ((ly >> 3) * 32 + nc) * 2) & 0x3FFF);
        const int e = en[0] | en[1] << 8;
        const int fy = (e & 0x400) ? 7 - (ly & 7) : (ly & 7);
        const uint32_t p = planes(vram + (e & 0x1FF) * 32 + fy * 4);
        const uint8_t pal = (e & 0x800) ? 16 : 0;
        const uint8_t prio = (e & 0x1000) ? 0x40 : 0;
        uint8_t *dst = bg + col * 8 + (hs & 7);
        for (int k = 0; k < 8; k++) {
          const int c = p ? pixel(p, (e & 0x200) ? k : 7 - k) : 0;
          dst[k] = pal | c | (c ? prio : 0);
        }
      }
    }

    const int sat = (reg[5] & 0x7E) << 7;
    const int height = (reg[1] & 0x02) ? 16 : 8;
    const int base = (reg[6] & 0x04) << 11;
    const int shift = (reg[0] & 0x08) ? 8 : 0;
    uint32_t taken[8] = {0};
    int count = 0;
    for (int i = 0; i < 64; i++) {
      const int sy = vram[sat + i];
      if (sy == 0xD0) break;
      int top = sy + 1;
      if (top > 240) top -= 256;
      if (y < top || y >= top + height) continue;
      if (++count > 8) { status |= 0x40; break; }
      const int x0 = vram[sat + 0x80 + i * 2] - shift;
      int tile = vram[sat + 0x81 + i * 2];
      if (height == 16) tile &= ~1;
      const uint32_t p = planes(vram + ((base + tile * 32 + (y - top) * 4) & 0x3FFF));
      if (!p) continue;
      for (int k = 0; k < 8; k++) {
        const int x = x0 + k;
        if (x < 0 || x > 255) continue;
        const int c = pixel(p, 7 - k);
        if (!c) continue;
        if (taken[x >> 5] & (1u << (x & 31))) { status |= 0x20; continue; }
        taken[x >> 5] |= 1u << (x & 31);
        if (!(bg[x] & 0x40)) bg[x] = 16 + c;
      }
    }
    if (!draw) return;
    if (reg[0] & 0x20) memset(bg, backdrop, 8);
    for (int x = 0; x < 256; x++) px[x] = bg[x] & 31;
  }

  // Окно Game Gear 160x144 растягивается в 1,5 раза: 240x216
  template <class Line, class Done>
  void emit(int y, const uint8_t *px, Line lineBuf, Done done) {
    if (!gg) {
      uint16_t *o = lineBuf(y);
      for (int x = 0; x < 256; x++) o[x] = lut[px[x]];
      done(y);
      return;
    }
    const int ly = y - 24;
    for (int oy = (ly * 3 + 1) / 2; oy < ((ly + 1) * 3 + 1) / 2; oy++) {
      uint16_t *o = lineBuf(oy);
      const uint8_t *s = px + 48;
      for (int k = 0; k < 80; k++, s += 2, o += 3) {
        o[0] = lut[s[0]];
        o[1] = lut[s[(oy & 1) ? 1 : 0]];
        o[2] = lut[s[1]];
      }
      done(oy);
    }
  }

  // Кадр NTSC: 262 строки по 228 тактов
  template <class Line, class Done>
  void runFrame(bool draw, Line lineBuf, Done done, uint8_t *audio, int samples) {
    if (start && !pauseHeld && !gg) cpu.nmi();         // кнопка Pause
    pauseHeld = start;
    vscroll = reg[9];
    int made = 0;
    uint8_t px[256];
    for (line = 0; line < 262; line++) {
      if (line < 192) {
        const bool visible = draw && (!gg || (line >= 24 && line < 168));
        renderLine(line, px, visible);
        if (visible) emit(line, px, lineBuf, done);
      }
      if (line <= 192) {
        if (lineCounter-- == 0) { lineCounter = reg[10]; linePending = true; }
      } else lineCounter = reg[10];
      if (line == 192) status |= 0x80;

      budget += 228;
      while (budget > 0) {
        if (((status & 0x80) && (reg[1] & 0x20)) || (!sg && linePending && (reg[0] & 0x10))) {
          if (cpu.irq()) budget -= 13;
        }
        budget -= cpu.step();
      }
      for (const int upto = samples * (line + 1) / 262; made < upto; made++) audio[made] = psg.sample();
    }
  }
};
