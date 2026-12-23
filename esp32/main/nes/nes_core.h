#pragma once
// Платформенно-независимое ядро NES: общее для ESP32 и Android.
// Подключать ровно из одного .cpp/.ino.
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "cpu6502.h"
#include "ppu_nes.h"
#include "apu_nes.h"

uint8_t*       nesRamPtr = nullptr;
const uint8_t* nesPrgMap[4];           // $8000-$FFFF окнами по 8 КБ
uint8_t*       nesChrMap[8];

struct NesRom {
  int      mapper = 0;
  uint32_t prgBytes = 0, chrBytes = 0;
  bool     trainer = false, mirrorV = false, battery = false;
};

static bool nesParseHeader(const uint8_t* h, NesRom& r, char* msg, size_t cap) {
  if (memcmp(h, "NES\x1A", 4) != 0) { snprintf(msg, cap, "Not a .nes file"); return false; }
  const bool nes2 = (h[7] & 0x0C) == 0x08;
  // старые дампы с мусором в байтах 7..15 ("DiskDude!")
  const bool junk = !nes2 && (h[12] | h[13] | h[14] | h[15]);
  uint32_t prg = h[4], chr = h[5];
  r.mapper = (h[6] >> 4) | (junk ? 0 : (h[7] & 0xF0));
  if (nes2) {
    prg |= (uint32_t)(h[9] & 0x0F) << 8;
    chr |= (uint32_t)(h[9] >> 4) << 8;
    r.mapper |= (h[8] & 0x0F) << 8;
  }
  r.prgBytes = prg * 16384; r.chrBytes = chr * 8192;
  r.trainer = (h[6] & 4) != 0; r.mirrorV = (h[6] & 1) != 0; r.battery = (h[6] & 2) != 0;
  const int m = r.mapper;
  static const int ok[] = {0, 1, 2, 3, 4, 7, 11, 34, 66, 71, 87, 94, 140, 180, 206};
  bool known = false;
  for (int id : ok) known |= id == m;
  if (!known || (m == 34 && r.chrBytes)) {   // из 34 поддерживается только BNROM
    snprintf(msg, cap, "Mapper %d not supported", m); return false;
  }
  if (!r.prgBytes) { snprintf(msg, cap, "Empty PRG"); return false; }
  return true;
}

struct Nes {
  CPU6502 cpu;
  PPU     ppu;
  APU     apu;
  uint8_t ram[2048];
  uint8_t sram[8192];
  bool    sramDirty = false, loaded = false;
  uint8_t pad = 0;                     // b7=A b6=B b5=SEL b4=START b3=UP b2=DOWN b1=LEFT b0=RIGHT

  NesRom   rom;
  uint8_t* prg = nullptr;
  uint8_t* chr = nullptr;              // CHR-ROM или 8 КБ CHR-RAM
  uint32_t prgSize = 0, chrSize = 0;

  uint8_t padShift = 0;
  bool    padStrobe = false;
  uint8_t latch = 0;
  uint8_t m1Shift = 0, m1Count = 0, m1Ctrl = 0x0C, m1Chr0 = 0, m1Chr1 = 0, m1Prg = 0;
  uint8_t m3Select = 0, m3Bank[8] = {0}, m3Latch = 0, m3Counter = 0;
  bool    m3Reload = false, m3IrqOn = false, m3Irq = false;
  int32_t budget = 0;                  // остаток такта в третях (1 строка = 341/3)

  // prgBuf/chrBuf принадлежат платформе и живут, пока идёт игра.
  void insert(const NesRom& r, uint8_t* prgBuf, uint8_t* chrBuf) {
    rom = r; prg = prgBuf; chr = chrBuf;
    prgSize = r.prgBytes; chrSize = r.chrBytes ? r.chrBytes : 8192;
    memset(sram, 0, sizeof(sram));
    sramDirty = false;
    loaded = true;
    reset();
  }

  void reset() {
    nesRamPtr = ram;
    memset(ram, 0, sizeof(ram));
    ppu.reset();
    ppu.chrWritable = rom.chrBytes == 0;
    ppu.mirror = rom.mirrorV ? MIR_V : MIR_H;
    apu = APU(); apu.init();
    latch = 0; padShift = 0; padStrobe = false; budget = 0;
    m1Shift = m1Count = m1Chr0 = m1Chr1 = m1Prg = 0; m1Ctrl = 0x0C;
    static const uint8_t def[8] = {0, 2, 4, 5, 6, 7, 0, 1};
    memcpy(m3Bank, def, 8);
    m3Select = m3Latch = m3Counter = 0; m3Reload = m3IrqOn = m3Irq = false;
    if (rom.mapper == 1) ppu.mirror = MIR_ONE0;
    updateBanks();
    cpu = CPU6502();
    cpu.bus.read = busRead; cpu.bus.write = busWrite; cpu.bus.ctx = this;
    cpu.reset();
  }

  void prg8(int slot, uint32_t bank)  { nesPrgMap[slot] = prg + (bank % (prgSize / 8192)) * 8192; }
  void prg16(int slot, uint32_t bank) { prg8(slot, bank * 2); prg8(slot + 1, bank * 2 + 1); }
  void prg32(uint32_t bank)           { prg16(0, bank * 2); prg16(2, bank * 2 + 1); }
  void chr1(int slot, uint32_t bank)  { nesChrMap[slot] = chr + (bank % (chrSize / 1024)) * 1024; }
  void chr4(int slot, uint32_t bank)  { for (int i = 0; i < 4; i++) chr1(slot + i, bank * 4 + i); }
  void chr8(uint32_t bank)            { chr4(0, bank * 2); chr4(4, bank * 2 + 1); }

  void updateBanks() {
    const uint32_t last16 = prgSize / 16384 - 1;
    switch (rom.mapper) {
      case 1: {
        const int mode = (m1Ctrl >> 2) & 3;
        // SUROM (512 КБ): бит 4 регистра CHR выбирает половину PRG
        const uint32_t hi = prgSize > 262144 ? (m1Chr0 & 0x10) : 0;
        const uint32_t bank = hi | (m1Prg & 0x0F);
        if (mode <= 1)      prg32(bank >> 1);
        else if (mode == 2) { prg16(0, hi); prg16(2, bank); }
        else                { prg16(0, bank); prg16(2, prgSize > 262144 ? hi | 0x0F : last16); }
        if (m1Ctrl & 0x10) { chr4(0, m1Chr0); chr4(4, m1Chr1); }
        else chr8(m1Chr0 >> 1);
      } break;
      case 2: prg16(0, latch); prg16(2, last16); chr8(0); break;
      case 3: prg16(0, 0); prg16(2, last16); chr8(latch); break;
      case 4: {
        const uint32_t n = prgSize / 8192;
        const bool swap = m3Select & 0x40;
        prg8(swap ? 2 : 0, m3Bank[6] & 0x3F);
        prg8(1, m3Bank[7] & 0x3F);
        prg8(swap ? 0 : 2, n - 2);
        prg8(3, n - 1);
        const int inv = (m3Select & 0x80) ? 4 : 0;
        for (int i = 0; i < 2; i++) {
          chr1(inv ^ (i * 2), m3Bank[i] & 0xFE);
          chr1(inv ^ (i * 2 + 1), m3Bank[i] | 1);
        }
        for (int i = 0; i < 4; i++) chr1(inv ^ (4 + i), m3Bank[2 + i]);
      } break;
      case 7: prg32(latch & 7); chr8(0); break;
      case 11: prg32(latch & 3); chr8(latch >> 4); break;
      case 34: prg32(latch); chr8(0); break;
      case 66: prg32((latch >> 4) & 3); chr8(latch & 3); break;
      case 71: prg16(0, latch & 15); prg16(2, last16); chr8(0); break;
      case 87: prg16(0, 0); prg16(2, last16); chr8(((latch & 1) << 1) | ((latch >> 1) & 1)); break;
      case 94: prg16(0, (latch >> 2) & 7); prg16(2, last16); chr8(0); break;
      case 140: prg32((latch >> 4) & 3); chr8(latch & 15); break;
      case 180: prg16(0, 0); prg16(2, latch & 7); chr8(0); break;
      case 206: {                     // упрощённый предок MMC3: без IRQ и режимов
        const uint32_t n = prgSize / 8192;
        prg8(0, m3Bank[6] & 0x0F); prg8(1, m3Bank[7] & 0x0F); prg8(2, n - 2); prg8(3, n - 1);
        for (int i = 0; i < 2; i++) { chr1(i * 2, m3Bank[i] & 0x3E); chr1(i * 2 + 1, (m3Bank[i] & 0x3E) | 1); }
        for (int i = 0; i < 4; i++) chr1(4 + i, m3Bank[2 + i] & 0x3F);
      } break;
      default: prg16(0, 0); prg16(2, last16); chr8(0); break;
    }
  }

  void mapperWrite(uint16_t a, uint8_t v) {
    switch (rom.mapper) {
      case 0: return;
      case 1: {
        if (v & 0x80) { m1Shift = m1Count = 0; m1Ctrl |= 0x0C; break; }
        m1Shift = (m1Shift >> 1) | ((v & 1) << 4);
        if (++m1Count < 5) return;
        switch ((a >> 13) & 3) {
          case 0: {
            static const uint8_t mir[4] = {MIR_ONE0, MIR_ONE1, MIR_V, MIR_H};
            m1Ctrl = m1Shift; ppu.mirror = mir[m1Ctrl & 3];
          } break;
          case 1: m1Chr0 = m1Shift; break;
          case 2: m1Chr1 = m1Shift; break;
          default: m1Prg = m1Shift & 0x0F; break;
        }
        m1Shift = m1Count = 0;
      } break;
      case 4:
        switch (a & 0xE001) {
          case 0x8000: m3Select = v; break;
          case 0x8001: m3Bank[m3Select & 7] = v; break;
          case 0xA000: ppu.mirror = (v & 1) ? MIR_H : MIR_V; return;
          case 0xC000: m3Latch = v; return;
          case 0xC001: m3Reload = true; return;
          case 0xE000: m3IrqOn = false; m3Irq = false; return;
          case 0xE001: m3IrqOn = true; return;
          default: return;
        }
        break;
      case 87: case 140: return;      // регистры этих мапперов ниже $8000
      case 71: if (a < 0xC000) return; latch = v; break;
      case 206:
        if ((a & 0xE001) == 0x8000) m3Select = v & 7;
        else if ((a & 0xE001) == 0x8001) m3Bank[m3Select & 7] = v;
        else return;
        break;
      case 7: latch = v; ppu.mirror = (v & 0x10) ? MIR_ONE1 : MIR_ONE0; break;
      default: latch = v; break;
    }
    updateBanks();
  }

  uint8_t read(uint16_t a) {
    if (a >= 0x8000) return nesPrgMap[(a >> 13) & 3][a & 0x1FFF];
    if (a < 0x2000) return ram[a & 0x7FF];
    if (a < 0x4000) return ppu.readReg(a);
    if (a == 0x4015) return apu.readStatus();
    if (a == 0x4016) {
      if (padStrobe) return 0x40 | (pad >> 7);
      uint8_t v = padShift >> 7;
      padShift = (padShift << 1) | 1;
      return 0x40 | v;
    }
    if (a == 0x4017) return 0x40;       // второй геймпад не подключён
    if (a >= 0x6000) return sram[a - 0x6000];
    return 0;
  }
  void write(uint16_t a, uint8_t v) {
    if (a >= 0x8000) mapperWrite(a, v);
    else if (a < 0x2000) ram[a & 0x7FF] = v;
    else if (a < 0x4000) ppu.writeReg(a, v);
    else if (a == 0x4014) {
      for (int i = 0; i < 256; i++) ppu.oam[(uint8_t)(ppu.oamAddr + i)] = read((v << 8) + i);
      cpu.cycles += 513;
    } else if (a == 0x4016) {
      if ((v & 1) || padStrobe) padShift = pad;
      padStrobe = v & 1;
    } else if (a <= 0x4017) apu.writeReg(a, v);
    else if (a >= 0x6000 && (rom.mapper == 87 || rom.mapper == 140)) { latch = v; updateBanks(); }
    else if (a >= 0x6000 && sram[a - 0x6000] != v) { sram[a - 0x6000] = v; sramDirty = true; }
  }
  static uint8_t busRead(uint16_t a, void* c) { return ((Nes*)c)->read(a); }
  static void busWrite(uint16_t a, uint8_t v, void* c) { ((Nes*)c)->write(a, v); }

  void runCpuLine() {
    budget += 341;
    while (budget > 0) {
      const uint32_t c0 = cpu.cycles;
      if (ppu.nmi) { ppu.nmi = false; cpu.trigger_nmi(); }
      else if ((m3Irq || apu.frameIRQ) && !(cpu.P & CPU6502::I)) cpu.irq();
      cpu.step();
      budget -= (int32_t)(cpu.cycles - c0) * 3;
    }
  }

  void clockScanlineIrq() {
    if (rom.mapper != 4 || !ppu.rendering()) return;
    if (m3Counter == 0 || m3Reload) { m3Counter = m3Latch; m3Reload = false; }
    else m3Counter--;
    if (m3Counter == 0 && m3IrqOn) m3Irq = true;
  }

  // Один кадр NTSC. audio — 8-битный моно-буфер (nullptr/0 — без звука). line(y) даёт буфер строки (или nullptr), done(y) — строка готова.
  template <class Line, class Done>
  void runFrame(bool draw, Line line_buf, Done done, uint8_t* audio, int samples) {
    if (!loaded) return;
    int made = 0;
    for (int line = 0; line < 262; line++) {
      if (line < 240) {
        uint16_t* out = draw ? line_buf(line) : nullptr;
        if (ppu.rendering()) ppu.renderLine(line, out);
        else if (out) { const uint16_t c = ppu.rgb[ppu.color(0)]; for (int i = 0; i < 256; i++) out[i] = c; }
        if (out) done(line);
      } else if (line == 241) ppu.startVBlank();
      else if (line == 261) ppu.preRender();

      runCpuLine();

      if (line < 240) { clockScanlineIrq(); ppu.endLine(); }
      else if (line == 261) clockScanlineIrq();

      // квартальные такты frame counter APU: 4 раза за кадр
      if (line == 65 || line == 130 || line == 195 || line == 261) apu.clockFrame();

      for (const int upto = samples * (line + 1) / 262; made < upto; made++)
        audio[made] = apu.sample(100, false);
    }
  }
};
