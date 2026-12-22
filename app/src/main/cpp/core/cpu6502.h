#pragma once
#include <stdint.h>

// Быстрые пути памяти (определяются в nes_core.h)
extern uint8_t* nesRamPtr;
extern const uint8_t* nesPrgMap[4];

static const uint8_t kCycles[256] = {
  7,6,2,8,3,3,5,5,3,2,2,2,4,4,6,6,
  2,5,2,8,4,4,6,6,2,4,2,7,4,4,7,7,
  6,6,2,8,3,3,5,5,4,2,2,2,4,4,6,6,
  2,5,2,8,4,4,6,6,2,4,2,7,4,4,7,7,
  6,6,2,8,3,3,5,5,3,2,2,2,3,4,6,6,
  2,5,2,8,4,4,6,6,2,4,2,7,4,4,7,7,
  6,6,2,8,3,3,5,5,4,2,2,2,5,4,6,6,
  2,5,2,8,4,4,6,6,2,4,2,7,4,4,7,7,
  2,6,2,6,3,3,3,3,2,2,2,2,4,4,4,4,
  2,6,2,6,4,4,4,4,2,5,2,5,5,5,5,5,
  2,6,2,6,3,3,3,3,2,2,2,2,4,4,4,4,
  2,5,2,5,4,4,4,4,2,4,2,4,4,4,4,4,
  2,6,2,8,3,3,5,5,2,2,2,2,4,4,6,6,
  2,5,2,8,4,4,6,6,2,4,2,7,4,4,7,7,
  2,6,2,8,3,3,5,5,2,2,2,2,4,4,6,6,
  2,5,2,8,4,4,6,6,2,4,2,7,4,4,7,7
};

struct Bus {
  uint8_t (*read)(uint16_t addr, void* ctx);
  void   (*write)(uint16_t addr, uint8_t val, void* ctx);
  void* ctx;
};

struct CPU6502 {
  uint8_t  A = 0, X = 0, Y = 0, SP = 0xFD, P = 0x24;
  uint16_t PC = 0;
  uint32_t cycles = 0;
  bool     nmi = false;
  Bus      bus;

  static constexpr uint8_t C=0x01, Z=0x02, I=0x04, D=0x08,
                           B=0x10, U=0x20, V=0x40, N=0x80;

  uint8_t rd(uint16_t a) {
    if (a >= 0x8000) return nesPrgMap[(a >> 13) & 3][a & 0x1FFF];
    else if (a < 0x2000) return nesRamPtr[a & 0x7FF];
    return bus.read(a, bus.ctx);
  }
  void wr(uint16_t a, uint8_t v) {
    if (a < 0x2000) { nesRamPtr[a & 0x7FF] = v; return; }
    bus.write(a, v, bus.ctx);
  }
  void    push(uint8_t v) { wr(0x100 + SP, v); SP--; }
  uint8_t pop() { SP++; return rd(0x100 + SP); }

  void setFlag(uint8_t f, bool on) { if (on) P |= f; else P &= ~f; }
  bool getFlag(uint8_t f) { return (P & f) != 0; }
  void setZN(uint8_t v) { setFlag(Z, v == 0); setFlag(N, v & 0x80); }

  void reset() {
    PC = rd(0xFFFC) | (rd(0xFFFD) << 8);
    SP = 0xFD; P = 0x24; cycles = 7; nmi = false;
  }
  void trigger_nmi() {
    nmi = false;
    push(PC >> 8); push(PC & 0xFF);
    push((P | U) & ~B);
    setFlag(I, true);
    PC = rd(0xFFFA) | (rd(0xFFFB) << 8);
    cycles += 7;
  }

  void irq() {
    push(PC >> 8); push(PC & 0xFF);
    push((P | U) & ~B);
    setFlag(I, true);
    PC = rd(0xFFFE) | (rd(0xFFFF) << 8);
    cycles += 7;
  }

  // неофициальные опкоды: RMW + операция с A, LAX/SAX
  bool illegal(uint8_t op) {
    const uint8_t low = op & 0x1F, grp = op >> 5;
    if ((op & 3) != 3) return false;
    if (low == 0x0B || (low == 0x1B && (grp == 4 || grp == 5))) return false;
    const bool useY = grp == 4 || grp == 5;       // SAX/LAX индексируются по Y
    uint16_t a;
    switch (low) {
      case 0x03: a = indx(); break;
      case 0x07: a = zp(); break;
      case 0x0F: a = abs_(); break;
      case 0x13: if (grp == 4) return false; a = indy(); break;
      case 0x17: a = useY ? zpy() : zpx(); break;
      case 0x1B: a = absy(); break;
      case 0x1F: if (grp == 4) return false; a = useY ? absy() : absx(); break;
      default: return false;
    }
    if (grp == 4) { wr(a, A & X); return true; }
    if (grp == 5) { A = X = rd(a); setZN(A); return true; }
    uint8_t v = rd(a); const uint8_t c = P & C;
    switch (grp) {
      case 0: setFlag(C, v & 0x80); v <<= 1; wr(a, v); A |= v; setZN(A); break;           // SLO
      case 1: setFlag(C, v & 0x80); v = (v << 1) | c; wr(a, v); A &= v; setZN(A); break;  // RLA
      case 2: setFlag(C, v & 1); v >>= 1; wr(a, v); A ^= v; setZN(A); break;              // SRE
      case 3: setFlag(C, v & 1); v = (v >> 1) | (c << 7); wr(a, v); adcv(v); break;       // RRA
      case 6: v--; wr(a, v); setFlag(C, A >= v); setZN(A - v); break;                     // DCP
      default: v++; wr(a, v); adcv(v ^ 0xFF); break;                                      // ISC
    }
    return true;
  }

  uint16_t imm()  { return PC++; }
  uint16_t zp()   { return rd(PC++); }
  uint16_t zpx()  { return (rd(PC++) + X) & 0xFF; }
  uint16_t zpy()  { return (rd(PC++) + Y) & 0xFF; }
  uint16_t abs_() { uint16_t lo = rd(PC++); uint16_t hi = rd(PC++); return lo | (hi << 8); }
  uint16_t absx() { return abs_() + X; }
  uint16_t absy() { return abs_() + Y; }
  uint16_t indx() { uint8_t p = (rd(PC++) + X) & 0xFF; return rd(p) | (rd((p + 1) & 0xFF) << 8); }
  uint16_t indy() { uint8_t p = rd(PC++); return (rd(p) | (rd((p + 1) & 0xFF) << 8)) + Y; }

  void lda(uint16_t a) { A = rd(a); setZN(A); }
  void ldx(uint16_t a) { X = rd(a); setZN(X); }
  void ldy(uint16_t a) { Y = rd(a); setZN(Y); }
  void adc(uint16_t a) {
    adcv(rd(a));
  }
  void adcv(uint8_t v) {
    uint16_t s = A + v + (P & C);
    setFlag(C, s > 0xFF);
    setFlag(V, (~(A ^ v)) & (A ^ (uint8_t)s) & 0x80);
    A = (uint8_t)s; setZN(A);
  }
  void sbc(uint16_t a) {
    uint8_t v = rd(a); uint16_t s = A - (int)v - ((P & C) ? 0 : 1);
    setFlag(C, s < 0x100);
    setFlag(V, ((A ^ v) & (A ^ (uint8_t)s)) & 0x80);
    A = (uint8_t)s; setZN(A);
  }
  void cmp(uint16_t a, uint8_t r) { uint8_t v = rd(a); setFlag(C, r >= v); setZN(r - v); }
  void bit_test(uint16_t a) {
    uint8_t v = rd(a);
    setFlag(Z, (A & v) == 0); setFlag(V, v & 0x40); setFlag(N, v & 0x80);
  }
  void branch(bool cond) {
    int8_t off = (int8_t)rd(PC++);
    if (cond) {
      uint16_t old = PC; PC += off; cycles++;
      if ((old & 0xFF00) != (PC & 0xFF00)) cycles++;
    }
  }

  void step() {
    uint8_t op = rd(PC++);
    cycles += kCycles[op];
    switch (op) {
    case 0xA9: lda(imm()); break;  case 0xA5: lda(zp()); break;
    case 0xB5: lda(zpx()); break;  case 0xAD: lda(abs_()); break;
    case 0xBD: lda(absx()); break; case 0xB9: lda(absy()); break;
    case 0xA1: lda(indx()); break; case 0xB1: lda(indy()); break;
    case 0xA2: ldx(imm()); break;  case 0xA6: ldx(zp()); break;
    case 0xB6: ldx(zpy()); break;  case 0xAE: ldx(abs_()); break;
    case 0xBE: ldx(absy()); break;
    case 0xA0: ldy(imm()); break;  case 0xA4: ldy(zp()); break;
    case 0xB4: ldy(zpx()); break;  case 0xAC: ldy(abs_()); break;
    case 0xBC: ldy(absx()); break;
    case 0x85: wr(zp(), A); break;   case 0x95: wr(zpx(), A); break;
    case 0x8D: wr(abs_(), A); break; case 0x9D: wr(absx(), A); break;
    case 0x99: wr(absy(), A); break; case 0x81: wr(indx(), A); break;
    case 0x91: wr(indy(), A); break;
    case 0x86: wr(zp(), X); break;   case 0x96: wr(zpy(), X); break;
    case 0x8E: wr(abs_(), X); break;
    case 0x84: wr(zp(), Y); break;   case 0x94: wr(zpx(), Y); break;
    case 0x8C: wr(abs_(), Y); break;
    case 0x69: adc(imm()); break; case 0x65: adc(zp()); break;
    case 0x75: adc(zpx()); break; case 0x6D: adc(abs_()); break;
    case 0x7D: adc(absx()); break;case 0x79: adc(absy()); break;
    case 0x61: adc(indx()); break;case 0x71: adc(indy()); break;
    case 0xE9: case 0xEB: sbc(imm()); break; case 0xE5: sbc(zp()); break;
    case 0xF5: sbc(zpx()); break; case 0xED: sbc(abs_()); break;
    case 0xFD: sbc(absx()); break;case 0xF9: sbc(absy()); break;
    case 0xE1: sbc(indx()); break;case 0xF1: sbc(indy()); break;
    case 0x29: A &= rd(imm()); setZN(A); break; case 0x25: A &= rd(zp()); setZN(A); break;
    case 0x35: A &= rd(zpx()); setZN(A); break; case 0x2D: A &= rd(abs_()); setZN(A); break;
    case 0x3D: A &= rd(absx()); setZN(A); break;case 0x39: A &= rd(absy()); setZN(A); break;
    case 0x09: A |= rd(imm()); setZN(A); break; case 0x05: A |= rd(zp()); setZN(A); break;
    case 0x15: A |= rd(zpx()); setZN(A); break; case 0x0D: A |= rd(abs_()); setZN(A); break;
    case 0x1D: A |= rd(absx()); setZN(A); break;case 0x19: A |= rd(absy()); setZN(A); break;
    case 0x49: A ^= rd(imm()); setZN(A); break; case 0x45: A ^= rd(zp()); setZN(A); break;
    case 0x55: A ^= rd(zpx()); setZN(A); break; case 0x4D: A ^= rd(abs_()); setZN(A); break;
    case 0x5D: A ^= rd(absx()); setZN(A); break;case 0x59: A ^= rd(absy()); setZN(A); break;
    case 0xC9: cmp(imm(), A); break; case 0xC5: cmp(zp(), A); break;
    case 0xD5: cmp(zpx(), A); break; case 0xCD: cmp(abs_(), A); break;
    case 0xDD: cmp(absx(), A); break;case 0xD9: cmp(absy(), A); break;
    case 0xE0: cmp(imm(), X); break; case 0xE4: cmp(zp(), X); break;
    case 0xEC: cmp(abs_(), X); break;
    case 0xC0: cmp(imm(), Y); break; case 0xC4: cmp(zp(), Y); break;
    case 0xCC: cmp(abs_(), Y); break;
    case 0xE6: { uint16_t a=zp();   uint8_t v=rd(a)+1; wr(a,v); setZN(v); } break;
    case 0xF6: { uint16_t a=zpx();  uint8_t v=rd(a)+1; wr(a,v); setZN(v); } break;
    case 0xEE: { uint16_t a=abs_(); uint8_t v=rd(a)+1; wr(a,v); setZN(v); } break;
    case 0xFE: { uint16_t a=absx(); uint8_t v=rd(a)+1; wr(a,v); setZN(v); } break;
    case 0xC6: { uint16_t a=zp();   uint8_t v=rd(a)-1; wr(a,v); setZN(v); } break;
    case 0xD6: { uint16_t a=zpx();  uint8_t v=rd(a)-1; wr(a,v); setZN(v); } break;
    case 0xCE: { uint16_t a=abs_(); uint8_t v=rd(a)-1; wr(a,v); setZN(v); } break;
    case 0xDE: { uint16_t a=absx(); uint8_t v=rd(a)-1; wr(a,v); setZN(v); } break;
    case 0xE8: X++; setZN(X); break; case 0xCA: X--; setZN(X); break;
    case 0xC8: Y++; setZN(Y); break; case 0x88: Y--; setZN(Y); break;
    case 0x0A: setFlag(C, A & 0x80); A <<= 1; setZN(A); break;
    case 0x06: { uint16_t a=zp();   uint8_t v=rd(a); setFlag(C,v&0x80); v<<=1; wr(a,v); setZN(v); } break;
    case 0x16: { uint16_t a=zpx();  uint8_t v=rd(a); setFlag(C,v&0x80); v<<=1; wr(a,v); setZN(v); } break;
    case 0x0E: { uint16_t a=abs_(); uint8_t v=rd(a); setFlag(C,v&0x80); v<<=1; wr(a,v); setZN(v); } break;
    case 0x1E: { uint16_t a=absx(); uint8_t v=rd(a); setFlag(C,v&0x80); v<<=1; wr(a,v); setZN(v); } break;
    case 0x4A: setFlag(C, A & 1); A >>= 1; setZN(A); break;
    case 0x46: { uint16_t a=zp();   uint8_t v=rd(a); setFlag(C,v&1); v>>=1; wr(a,v); setZN(v); } break;
    case 0x56: { uint16_t a=zpx();  uint8_t v=rd(a); setFlag(C,v&1); v>>=1; wr(a,v); setZN(v); } break;
    case 0x4E: { uint16_t a=abs_(); uint8_t v=rd(a); setFlag(C,v&1); v>>=1; wr(a,v); setZN(v); } break;
    case 0x5E: { uint16_t a=absx(); uint8_t v=rd(a); setFlag(C,v&1); v>>=1; wr(a,v); setZN(v); } break;
    case 0x2A: { uint8_t c=P&C; setFlag(C,A&0x80); A=(A<<1)|c; setZN(A); } break;
    case 0x26: { uint16_t a=zp();   uint8_t v=rd(a),c=P&C; setFlag(C,v&0x80); v=(v<<1)|c; wr(a,v); setZN(v); } break;
    case 0x36: { uint16_t a=zpx();  uint8_t v=rd(a),c=P&C; setFlag(C,v&0x80); v=(v<<1)|c; wr(a,v); setZN(v); } break;
    case 0x2E: { uint16_t a=abs_(); uint8_t v=rd(a),c=P&C; setFlag(C,v&0x80); v=(v<<1)|c; wr(a,v); setZN(v); } break;
    case 0x3E: { uint16_t a=absx(); uint8_t v=rd(a),c=P&C; setFlag(C,v&0x80); v=(v<<1)|c; wr(a,v); setZN(v); } break;
    case 0x6A: { uint8_t c=P&C; setFlag(C,A&1); A=(A>>1)|(c<<7); setZN(A); } break;
    case 0x66: { uint16_t a=zp();   uint8_t v=rd(a),c=P&C; setFlag(C,v&1); v=(v>>1)|(c<<7); wr(a,v); setZN(v); } break;
    case 0x76: { uint16_t a=zpx();  uint8_t v=rd(a),c=P&C; setFlag(C,v&1); v=(v>>1)|(c<<7); wr(a,v); setZN(v); } break;
    case 0x6E: { uint16_t a=abs_(); uint8_t v=rd(a),c=P&C; setFlag(C,v&1); v=(v>>1)|(c<<7); wr(a,v); setZN(v); } break;
    case 0x7E: { uint16_t a=absx(); uint8_t v=rd(a),c=P&C; setFlag(C,v&1); v=(v>>1)|(c<<7); wr(a,v); setZN(v); } break;
    case 0x24: bit_test(zp()); break; case 0x2C: bit_test(abs_()); break;
    case 0x4C: PC = abs_(); break;
    case 0x6C: { uint16_t a=abs_(); PC = rd(a) | (rd((a & 0xFF00) | ((a + 1) & 0xFF)) << 8); } break;
    case 0x20: { uint16_t a=abs_(); uint16_t r=PC-1; push(r>>8); push(r&0xFF); PC=a; } break;
    case 0x60: { uint8_t lo=pop(), hi=pop(); PC = (lo | (hi << 8)) + 1; } break;
    case 0x40: { P = (pop() & ~B) | U; uint8_t lo=pop(), hi=pop(); PC = lo | (hi << 8); } break;
    case 0x00: { PC++; push(PC>>8); push(PC&0xFF); push(P|B|U); setFlag(I,true);
                 PC = rd(0xFFFE) | (rd(0xFFFF) << 8); } break;
    case 0x10: branch(!getFlag(N)); break; case 0x30: branch(getFlag(N)); break;
    case 0x50: branch(!getFlag(V)); break; case 0x70: branch(getFlag(V)); break;
    case 0x90: branch(!getFlag(C)); break; case 0xB0: branch(getFlag(C)); break;
    case 0xD0: branch(!getFlag(Z)); break; case 0xF0: branch(getFlag(Z)); break;
    case 0x18: setFlag(C,false); break; case 0x38: setFlag(C,true); break;
    case 0x58: setFlag(I,false); break; case 0x78: setFlag(I,true); break;
    case 0xB8: setFlag(V,false); break;
    case 0xD8: setFlag(D,false); break; case 0xF8: setFlag(D,true); break;
    case 0xAA: X=A; setZN(X); break; case 0x8A: A=X; setZN(A); break;
    case 0xA8: Y=A; setZN(Y); break; case 0x98: A=Y; setZN(A); break;
    case 0xBA: X=SP; setZN(X); break; case 0x9A: SP=X; break;
    case 0x48: push(A); break; case 0x68: A=pop(); setZN(A); break;
    case 0x08: push(P|B|U); break; case 0x28: P=(pop()&~B)|U; break;
    case 0xEA: break;
    default:
      if (illegal(op)) break;
      // прочие неофициальные: пропускаем операнды, чтобы не сбился PC
      if ((op & 0x1F) == 0x0C || (op & 0x1F) == 0x1C || (op & 0x1F) == 0x1B || (op & 0x1F) == 0x1F ||
          op == 0x9E) PC += 2;
      else if (!((op & 0x1F) == 0x1A || (op & 0x1F) == 0x12)) PC += 1;
      break;
    }
  }
};