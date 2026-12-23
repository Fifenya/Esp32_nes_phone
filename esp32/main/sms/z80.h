#pragma once
// Компактный интерпретатор Z80. Bus: rd(a), wr(a,v), in(port), out(port,v).
#include <stdint.h>

template <class Bus>
struct Z80 {
  enum { CF = 1, NF = 2, PF = 4, XF = 8, HF = 16, YF = 32, ZF = 64, SF = 128 };
  uint8_t a = 0xFF, f = 0xFF, b = 0, c = 0, d = 0, e = 0, h = 0, l = 0;
  uint16_t af2 = 0, bc2 = 0, de2 = 0, hl2 = 0;
  uint16_t ix = 0, iy = 0, sp = 0xDFF0, pc = 0;
  uint8_t i = 0, r = 0, im = 1;
  bool iff1 = false, iff2 = false, halted = false, eiDelay = false;
  Bus &bus;
  explicit Z80(Bus &bs) : bus(bs) {}

  uint16_t bc() const { return b << 8 | c; }
  uint16_t de() const { return d << 8 | e; }
  uint16_t hl() const { return h << 8 | l; }
  uint16_t af() const { return a << 8 | f; }
  void setBC(uint16_t v) { b = v >> 8; c = (uint8_t)v; }
  void setDE(uint16_t v) { d = v >> 8; e = (uint8_t)v; }
  void setHL(uint16_t v) { h = v >> 8; l = (uint8_t)v; }
  void setAF(uint16_t v) { a = v >> 8; f = (uint8_t)v; }

  uint8_t imm() { return bus.rd(pc++); }
  uint16_t imm16() { uint8_t lo = imm(); return lo | imm() << 8; }
  uint16_t rd16(uint16_t x) { uint8_t lo = bus.rd(x); return lo | bus.rd((uint16_t)(x + 1)) << 8; }
  void wr16(uint16_t x, uint16_t v) { bus.wr(x, (uint8_t)v); bus.wr((uint16_t)(x + 1), v >> 8); }
  void push(uint16_t v) { bus.wr(--sp, v >> 8); bus.wr(--sp, (uint8_t)v); }
  uint16_t pop() { uint16_t v = rd16(sp); sp += 2; return v; }

  static uint8_t parity(uint8_t v) { v ^= v >> 4; return (0x9669 >> (v & 15)) & 1 ? PF : 0; }
  static uint8_t szxy(uint8_t v) { return (v & (SF | YF | XF)) | (v ? 0 : ZF); }
  static uint8_t szp(uint8_t v) { return szxy(v) | parity(v); }

  void add8(uint8_t v, int cy) {
    unsigned x = a + v + cy;
    f = szxy((uint8_t)x) | ((x >> 8) & CF) | ((a ^ v ^ x) & HF) | (((~(a ^ v) & (a ^ x)) >> 5) & PF);
    a = (uint8_t)x;
  }
  uint8_t sub8(uint8_t v, int cy) {
    unsigned x = a - v - cy;
    f = szxy((uint8_t)x) | NF | ((x >> 8) & CF) | ((a ^ v ^ x) & HF) | ((((a ^ v) & (a ^ x)) >> 5) & PF);
    return (uint8_t)x;
  }
  void alu(int op, uint8_t v) {
    switch (op) {
      case 0: add8(v, 0); break;
      case 1: add8(v, f & CF); break;
      case 2: a = sub8(v, 0); break;
      case 3: a = sub8(v, f & CF); break;
      case 4: a &= v; f = szp(a) | HF; break;
      case 5: a ^= v; f = szp(a); break;
      case 6: a |= v; f = szp(a); break;
      default: sub8(v, 0); f = (f & ~(XF | YF)) | (v & (XF | YF)); break;   // CP
    }
  }
  uint8_t inc8(uint8_t v) {
    v++;
    f = (f & CF) | szxy(v) | ((v & 15) ? 0 : HF) | (v == 0x80 ? PF : 0);
    return v;
  }
  uint8_t dec8(uint8_t v) {
    v--;
    f = (f & CF) | NF | szxy(v) | ((v & 15) == 15 ? HF : 0) | (v == 0x7F ? PF : 0);
    return v;
  }
  uint16_t add16(uint16_t x, uint16_t v) {
    unsigned s = x + v;
    f = (f & (SF | ZF | PF)) | ((s >> 8) & (XF | YF)) | ((s >> 16) & CF) | (((x ^ v ^ s) >> 8) & HF);
    return (uint16_t)s;
  }
  void adchl(uint16_t v, bool sub) {
    unsigned x = hl(), cy = f & CF;
    unsigned s = sub ? x - v - cy : x + v + cy;
    unsigned ov = sub ? (x ^ v) & (x ^ s) : ~(x ^ v) & (x ^ s);
    f = ((s >> 8) & (SF | XF | YF)) | ((uint16_t)s ? 0 : ZF) | (((x ^ v ^ s) >> 8) & HF) |
        ((ov >> 13) & PF) | (sub ? NF : 0) | ((s >> 16) & CF);
    setHL((uint16_t)s);
  }
  uint8_t rot(int op, uint8_t v) {
    uint8_t cy;
    switch (op) {
      case 0: cy = v >> 7; v = v << 1 | cy; break;                 // RLC
      case 1: cy = v & 1; v = v >> 1 | cy << 7; break;             // RRC
      case 2: cy = v >> 7; v = v << 1 | (f & CF); break;           // RL
      case 3: cy = v & 1; v = v >> 1 | (f & CF) << 7; break;       // RR
      case 4: cy = v >> 7; v <<= 1; break;                         // SLA
      case 5: cy = v & 1; v = (v >> 1) | (v & 0x80); break;        // SRA
      case 6: cy = v >> 7; v = v << 1 | 1; break;                  // SLL
      default: cy = v & 1; v >>= 1; break;                         // SRL
    }
    f = szp(v) | cy;
    return v;
  }
  void daa() {
    uint8_t corr = 0, cy = f & CF;
    if ((f & HF) || (a & 15) > 9) corr = 6;
    if (cy || a > 0x99) { corr |= 0x60; cy = CF; }
    uint8_t v = (f & NF) ? a - corr : a + corr;
    f = szp(v) | (f & NF) | ((a ^ v) & HF) | cy;
    a = v;
  }
  bool cond(int y) const {
    static const uint8_t mask[4] = {ZF, CF, PF, SF};
    return ((f & mask[y >> 1]) != 0) == (y & 1);
  }

  // idx: nullptr или &ix / &iy при префиксах DD/FD
  uint16_t hlx(uint16_t *idx) const { return idx ? *idx : hl(); }
  void setHLx(uint16_t *idx, uint16_t v) { if (idx) *idx = v; else setHL(v); }
  uint8_t getR(int n, uint16_t *idx) {
    switch (n) {
      case 0: return b;
      case 1: return c;
      case 2: return d;
      case 3: return e;
      case 4: return idx ? *idx >> 8 : h;
      case 5: return idx ? (uint8_t)*idx : l;
      default: return a;
    }
  }
  void setR(int n, uint8_t v, uint16_t *idx) {
    switch (n) {
      case 0: b = v; break;
      case 1: c = v; break;
      case 2: d = v; break;
      case 3: e = v; break;
      case 4: if (idx) *idx = (*idx & 0x00FF) | v << 8; else h = v; break;
      case 5: if (idx) *idx = (*idx & 0xFF00) | v; else l = v; break;
      default: a = v; break;
    }
  }
  uint16_t getRP(int p, uint16_t *idx) { return p == 0 ? bc() : p == 1 ? de() : p == 2 ? hlx(idx) : sp; }
  void setRP(int p, uint16_t v, uint16_t *idx) {
    if (p == 0) setBC(v); else if (p == 1) setDE(v); else if (p == 2) setHLx(idx, v); else sp = v;
  }
  // адрес (HL) или (IX+d); extra — добавка тактов на смещение
  uint16_t mem(uint16_t *idx, int &t, int extra = 8) {
    if (!idx) return hl();
    t += extra;
    int8_t disp = (int8_t)imm();
    return (uint16_t)(*idx + disp);
  }

  void nmi() {
    halted = false; iff1 = false;
    push(pc); pc = 0x66;
  }
  // true, если прерывание принято
  bool irq() {
    if (!iff1 || eiDelay) return false;
    halted = false; iff1 = iff2 = false;
    push(pc); pc = 0x38;           // Master System работает в IM 1
    return true;
  }

  // одна инструкция; возвращает такты
  int step() {
    eiDelay = false;
    if (halted) return 4;
    uint16_t *idx = nullptr;
    int t = 0;
    uint8_t op = imm();
    r = (r & 0x80) | ((r + 1) & 0x7F);
    while (op == 0xDD || op == 0xFD) {
      idx = op == 0xDD ? &ix : &iy;
      t += 4;
      op = imm();
      r = (r & 0x80) | ((r + 1) & 0x7F);
    }
    if (op == 0xCB) return t + cb(idx);
    if (op == 0xED) return t + ed();

    const int x = op >> 6, y = (op >> 3) & 7, z = op & 7, p = y >> 1, q = y & 1;
    if (x == 1) {
      if (op == 0x76) { halted = true; return t + 4; }
      if (z == 6) { uint16_t m = mem(idx, t); setR(y, bus.rd(m), nullptr); return t + 7; }
      if (y == 6) { uint16_t m = mem(idx, t); bus.wr(m, getR(z, nullptr)); return t + 7; }
      setR(y, getR(z, idx), idx);
      return t + 4;
    }
    if (x == 2) {
      if (z == 6) { uint16_t m = mem(idx, t); alu(y, bus.rd(m)); return t + 7; }
      alu(y, getR(z, idx));
      return t + 4;
    }
    if (x == 0) {
      switch (z) {
        case 0:
          if (y == 0) return t + 4;
          if (y == 1) { uint16_t v = af(); setAF(af2); af2 = v; return t + 4; }
          {
            const int8_t disp = (int8_t)imm();
            if (y == 2) { if (--b) { pc += disp; return t + 13; } return t + 8; }
            if (y == 3 || cond(y - 4)) { pc += disp; return t + 12; }
            return t + 7;
          }
        case 1:
          if (!q) { setRP(p, imm16(), idx); return t + 10; }
          setHLx(idx, add16(hlx(idx), getRP(p, idx)));
          return t + 11;
        case 2: {
          if (p == 0) { if (q) a = bus.rd(bc()); else bus.wr(bc(), a); return t + 7; }
          if (p == 1) { if (q) a = bus.rd(de()); else bus.wr(de(), a); return t + 7; }
          const uint16_t m = imm16();
          if (p == 2) { if (q) setHLx(idx, rd16(m)); else wr16(m, hlx(idx)); return t + 16; }
          if (q) a = bus.rd(m); else bus.wr(m, a);
          return t + 13;
        }
        case 3: setRP(p, getRP(p, idx) + (q ? -1 : 1), idx); return t + 6;
        case 4:
        case 5: {
          if (y == 6) {
            uint16_t m = mem(idx, t);
            uint8_t v = bus.rd(m);
            bus.wr(m, z == 4 ? inc8(v) : dec8(v));
            return t + 11;
          }
          const uint8_t v = getR(y, idx);
          setR(y, z == 4 ? inc8(v) : dec8(v), idx);
          return t + 4;
        }
        case 6:
          if (y == 6) { uint16_t m = mem(idx, t, 5); bus.wr(m, imm()); return t + 10; }
          setR(y, imm(), idx);
          return t + 7;
        default:
          switch (y) {
            case 0: case 1: case 2: case 3: {       // RLCA RRCA RLA RRA
              const uint8_t keep = f & (SF | ZF | PF);
              a = rot(y, a);
              f = keep | (f & CF) | (a & (XF | YF));
              break;
            }
            case 4: daa(); break;
            case 5: a = ~a; f = (f & (SF | ZF | PF | CF)) | HF | NF | (a & (XF | YF)); break;
            case 6: f = (f & (SF | ZF | PF)) | CF | (a & (XF | YF)); break;
            default: f = (f & (SF | ZF | PF)) | ((f & CF) ? HF : CF) | (a & (XF | YF)); break;
          }
          return t + 4;
      }
    }
    // x == 3
    switch (z) {
      case 0: if (cond(y)) { pc = pop(); return t + 11; } return t + 5;
      case 1:
        if (!q) {
          const uint16_t v = pop();
          if (p == 3) setAF(v); else setRP(p, v, idx);
          return t + 10;
        }
        if (p == 0) { pc = pop(); return t + 10; }
        if (p == 1) {                                       // EXX
          uint16_t v = bc(); setBC(bc2); bc2 = v;
          v = de(); setDE(de2); de2 = v;
          v = hl(); setHL(hl2); hl2 = v;
          return t + 4;
        }
        if (p == 2) { pc = hlx(idx); return t + 4; }
        sp = hlx(idx); return t + 6;
      case 2: { const uint16_t m = imm16(); if (cond(y)) pc = m; return t + 10; }
      case 3:
        switch (y) {
          case 0: pc = imm16(); return t + 10;
          case 2: { const uint8_t port = imm(); bus.out(port, a); return t + 11; }
          case 3: { const uint8_t port = imm(); a = bus.in(port); return t + 11; }
          case 4: { const uint16_t v = rd16(sp); wr16(sp, hlx(idx)); setHLx(idx, v); return t + 19; }
          case 5: { const uint16_t v = de(); setDE(hl()); setHL(v); return t + 4; }
          case 6: iff1 = iff2 = false; return t + 4;
          default: iff1 = iff2 = true; eiDelay = true; return t + 4;
        }
      case 4: { const uint16_t m = imm16(); if (cond(y)) { push(pc); pc = m; return t + 17; } return t + 10; }
      case 5:
        if (!q) { push(p == 3 ? af() : getRP(p, idx)); return t + 11; }
        { const uint16_t m = imm16(); push(pc); pc = m; return t + 17; }   // CALL nn
      case 6: alu(y, imm()); return t + 7;
      default: push(pc); pc = y * 8; return t + 11;
    }
  }

  int cb(uint16_t *idx) {
    int t = 0;
    uint16_t m = 0;
    if (idx) { const int8_t disp = (int8_t)imm(); m = (uint16_t)(*idx + disp); }
    const uint8_t op = imm();
    if (!idx) r = (r & 0x80) | ((r + 1) & 0x7F);
    const int x = op >> 6, y = (op >> 3) & 7, z = op & 7;
    const bool inMem = idx || z == 6;
    if (!idx && z == 6) m = hl();
    uint8_t v = inMem ? bus.rd(m) : getR(z, nullptr);
    if (x == 1) {                                   // BIT
      const uint8_t bit = v & (1 << y);
      f = (f & CF) | HF | (bit ? (bit & SF) : (ZF | PF)) | ((inMem ? m >> 8 : v) & (XF | YF));
      return idx ? 16 : inMem ? 12 : 8;
    }
    if (x == 0) v = rot(y, v);
    else if (x == 2) v &= ~(1 << y);
    else v |= 1 << y;
    if (inMem) {
      bus.wr(m, v);
      if (z != 6) setR(z, v, nullptr);              // недокументированная копия в регистр
    } else setR(z, v, nullptr);
    t += idx ? 19 : inMem ? 15 : 8;
    return t;
  }

  int ed() {
    const uint8_t op = imm();
    r = (r & 0x80) | ((r + 1) & 0x7F);
    const int x = op >> 6, y = (op >> 3) & 7, z = op & 7, p = y >> 1, q = y & 1;
    if (x == 1) {
      switch (z) {
        case 0: {
          const uint8_t v = bus.in(c);
          if (y != 6) setR(y, v, nullptr);
          f = (f & CF) | szp(v);
          return 12;
        }
        case 1: bus.out(c, y == 6 ? 0 : getR(y, nullptr)); return 12;
        case 2: adchl(getRP(p, nullptr), !q); return 15;
        case 3: {
          const uint16_t m = imm16();
          if (q) setRP(p, rd16(m), nullptr); else wr16(m, getRP(p, nullptr));
          return 20;
        }
        case 4: { const uint8_t v = a; a = 0; a = sub8(v, 0); return 8; }        // NEG
        case 5: pc = pop(); iff1 = iff2; return 14;                              // RETN/RETI
        case 6: im = (y & 3) < 2 ? 0 : (y & 3) - 1; return 8;
        default:
          switch (y) {
            case 0: i = a; return 9;
            case 1: r = a; return 9;
            case 2: a = i; f = (f & CF) | szxy(a) | (iff2 ? PF : 0); return 9;
            case 3: a = r; f = (f & CF) | szxy(a) | (iff2 ? PF : 0); return 9;
            case 4: case 5: {                                                    // RRD RLD
              const uint8_t v = bus.rd(hl());
              if (y == 4) { bus.wr(hl(), (uint8_t)(a << 4 | v >> 4)); a = (a & 0xF0) | (v & 15); }
              else { bus.wr(hl(), (uint8_t)(v << 4 | (a & 15))); a = (a & 0xF0) | (v >> 4); }
              f = (f & CF) | szp(a);
              return 18;
            }
            default: return 8;
          }
      }
    }
    if (x != 2 || z > 3 || y < 4) return 8;         // пустые коды
    const int dir = (y & 1) ? -1 : 1;
    const bool repeat = y >= 6;
    bool again = false;
    if (z == 0) {                                   // LDI LDD LDIR LDDR
      const uint8_t v = bus.rd(hl());
      bus.wr(de(), v);
      setHL(hl() + dir); setDE(de() + dir); setBC(bc() - 1);
      const uint8_t n = v + a;
      f = (f & (SF | ZF | CF)) | (n & XF) | ((n << 4) & YF) | (bc() ? PF : 0);
      again = bc() != 0;
    } else if (z == 1) {                            // CPI CPD CPIR CPDR
      const uint8_t v = bus.rd(hl());
      const uint8_t res = a - v, hf = (a ^ v ^ res) & HF;
      setHL(hl() + dir); setBC(bc() - 1);
      const uint8_t n = res - (hf ? 1 : 0);
      f = (f & CF) | NF | (res & SF) | (res ? 0 : ZF) | hf | (n & XF) | ((n << 4) & YF) | (bc() ? PF : 0);
      again = bc() != 0 && res != 0;
    } else if (z == 2) {                            // INI IND INIR INDR
      bus.wr(hl(), bus.in(c));
      setHL(hl() + dir); b--;
      f = (f & CF) | szxy(b) | NF;
      again = b != 0;
    } else {                                        // OUTI OUTD OTIR OTDR
      const uint8_t v = bus.rd(hl());
      b--;
      bus.out(c, v);
      setHL(hl() + dir);
      f = (f & CF) | szxy(b) | NF;
      again = b != 0;
    }
    if (repeat && again) { pc -= 2; return 21; }
    return 16;
  }
};
