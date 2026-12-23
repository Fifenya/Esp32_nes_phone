#pragma once
#include <stdint.h>
#include <math.h>

// 367 отсчётов на кадр NES: 367 * 60.0988 ≈ 22056 Гц
#define APU_SAMPLES 367

// Фиксированная точка: один отсчёт = 65536 единиц.
// CPU 1789773 Гц / 22050 = 81.17 тактов на отсчёт.
// Pulse тактируется вдвое медленнее CPU, triangle/noise — на частоте CPU.
#define APU_K_PULSE 1615      // 2 * 65536 / 81.17
#define APU_K_CPU    807      // 65536 / 81.17

static const uint8_t APU_LEN[32] = {
  10,254,20, 2,40, 4,80, 6,160, 8,60,10,14,12,26,14,
  12, 16,24,18,48,20,96,22,192,24,72,26,16,28,32,30
};

static const uint8_t APU_DUTY[4][8] = {
  {0,1,0,0,0,0,0,0},   // 12.5%
  {0,1,1,0,0,0,0,0},   // 25%
  {0,1,1,1,1,0,0,0},   // 50%
  {1,0,0,1,1,1,1,1}    // 75%
};

static const uint8_t APU_TRI[32] = {
  15,14,13,12,11,10,9,8,7,6,5,4,3,2,1,0,
  0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15
};

static const uint16_t APU_NOISE[16] = {
  4,8,16,32,64,96,128,160,202,254,380,508,762,1016,2034,4068
};

struct ApuPulse {
  uint8_t  duty = 0, vol = 0, envDiv = 0, envDecay = 0, length = 0, seq = 0;
  bool     envLoop = false, constVol = false, envReload = false;
  bool     lcHalt = false, enabled = false;
  bool     swEn = false, swNeg = false, swReload = false;
  uint8_t  swPeriod = 0, swShift = 0, swDiv = 0;
  uint16_t timer = 0;
  uint32_t phase = 0;
  uint8_t  level() const { return constVol ? vol : envDecay; }
};

struct APU {
  ApuPulse p[2];

  bool     triEnabled = false, triHalt = false, triReloadFlag = false;
  uint8_t  triLength = 0, triLinear = 0, triReload = 0, triSeq = 0;
  uint16_t triTimer = 0;
  uint32_t triPhase = 0;

  bool     nEnabled = false, nLoop = false, nConst = false, nMode = false, nEnvReload = false;
  uint8_t  nVol = 0, nEnvDiv = 0, nEnvDecay = 0, nLength = 0;
  uint16_t nTimer = 4, nLfsr = 1;
  uint32_t nPhase = 0;

  bool     mode5 = false, irqInhibit = false, frameIRQ = false;
  uint8_t  step = 0;

  uint16_t pulseTable[31];
  uint16_t tndTable[203];

  void init() {
    pulseTable[0] = 0;
    for (int n = 1; n < 31; n++)
      pulseTable[n] = (uint16_t)(95.52 / (8128.0 / n + 100.0) * 32512.0);
    tndTable[0] = 0;
    for (int n = 1; n < 203; n++)
      tndTable[n] = (uint16_t)(163.67 / (24329.0 / n + 100.0) * 32512.0);
    nLfsr = 1;
  }

  uint16_t sweepTarget(int i) const {
    const ApuPulse& c = p[i];
    int32_t change = (int32_t)c.timer >> c.swShift;
    if (c.swNeg) change = -change - (i == 0 ? 1 : 0);   // pulse 1 вычитает на 1 больше
    int32_t t = (int32_t)c.timer + change;
    return t < 0 ? 0 : (uint16_t)t;
  }

  void clockQuarter() {
    for (int i = 0; i < 2; i++) {
      ApuPulse& c = p[i];
      if (c.envReload) { c.envReload = false; c.envDecay = 15; c.envDiv = c.vol; }
      else if (c.envDiv == 0) {
        c.envDiv = c.vol;
        if (c.envDecay) c.envDecay--;
        else if (c.envLoop) c.envDecay = 15;
      } else c.envDiv--;
    }
    if (nEnvReload) { nEnvReload = false; nEnvDecay = 15; nEnvDiv = nVol; }
    else if (nEnvDiv == 0) {
      nEnvDiv = nVol;
      if (nEnvDecay) nEnvDecay--;
      else if (nLoop) nEnvDecay = 15;
    } else nEnvDiv--;

    if (triReloadFlag) triLinear = triReload;
    else if (triLinear) triLinear--;
    if (!triHalt) triReloadFlag = false;
  }

  void clockHalf() {
    for (int i = 0; i < 2; i++) {
      ApuPulse& c = p[i];
      if (c.length && !c.lcHalt) c.length--;
      bool muted = (c.timer < 8) || (sweepTarget(i) > 0x7FF);
      if (c.swDiv == 0 && c.swEn && c.swShift && !muted) c.timer = sweepTarget(i);
      if (c.swDiv == 0 || c.swReload) { c.swDiv = c.swPeriod; c.swReload = false; }
      else c.swDiv--;
    }
    if (triLength && !triHalt) triLength--;
    if (nLength && !nLoop) nLength--;
  }

  // шаг frame counter: вызывать 4 раза за кадр (240 Гц)
  void clockFrame() {
    if (!mode5) {
      clockQuarter();
      if (step == 1 || step == 3) clockHalf();
      if (step == 3 && !irqInhibit) frameIRQ = true;
      step = (step + 1) & 3;
    } else {
      if (step != 3) clockQuarter();
      if (step == 1 || step == 4) clockHalf();
      step = (step + 1) % 5;
    }
  }

  uint8_t readStatus() {
    uint8_t v = 0;
    if (p[0].length) v |= 0x01;
    if (p[1].length) v |= 0x02;
    if (triLength)   v |= 0x04;
    if (nLength)     v |= 0x08;
    if (frameIRQ)    v |= 0x40;
    frameIRQ = false;
    return v;
  }

  void writeReg(uint16_t a, uint8_t v) {
    switch (a) {
      case 0x4000: case 0x4004: {
        ApuPulse& c = p[(a >> 2) & 1];
        c.duty = (v >> 6) & 3;
        c.lcHalt = c.envLoop = (v & 0x20) != 0;
        c.constVol = (v & 0x10) != 0;
        c.vol = v & 0x0F;
        break;
      }
      case 0x4001: case 0x4005: {
        ApuPulse& c = p[(a >> 2) & 1];
        c.swEn = (v & 0x80) != 0;
        c.swPeriod = (v >> 4) & 7;
        c.swNeg = (v & 0x08) != 0;
        c.swShift = v & 7;
        c.swReload = true;
        break;
      }
      case 0x4002: case 0x4006: {
        ApuPulse& c = p[(a >> 2) & 1];
        c.timer = (c.timer & 0x700) | v;
        break;
      }
      case 0x4003: case 0x4007: {
        ApuPulse& c = p[(a >> 2) & 1];
        c.timer = (c.timer & 0x00FF) | ((uint16_t)(v & 7) << 8);
        if (c.enabled) c.length = APU_LEN[v >> 3];
        c.envReload = true;
        c.seq = 0;
        break;
      }
      case 0x4008:
        triHalt = (v & 0x80) != 0;
        triReload = v & 0x7F;
        break;
      case 0x400A:
        triTimer = (triTimer & 0x700) | v;
        break;
      case 0x400B:
        triTimer = (triTimer & 0x00FF) | ((uint16_t)(v & 7) << 8);
        if (triEnabled) triLength = APU_LEN[v >> 3];
        triReloadFlag = true;
        break;
      case 0x400C:
        nLoop = (v & 0x20) != 0;
        nConst = (v & 0x10) != 0;
        nVol = v & 0x0F;
        break;
      case 0x400E:
        nMode = (v & 0x80) != 0;
        nTimer = APU_NOISE[v & 0x0F];
        break;
      case 0x400F:
        if (nEnabled) nLength = APU_LEN[v >> 3];
        nEnvReload = true;
        break;
      case 0x4015:
        p[0].enabled = (v & 1) != 0;
        p[1].enabled = (v & 2) != 0;
        triEnabled   = (v & 4) != 0;
        nEnabled     = (v & 8) != 0;
        if (!p[0].enabled) p[0].length = 0;
        if (!p[1].enabled) p[1].length = 0;
        if (!triEnabled)   triLength = 0;
        if (!nEnabled)     nLength = 0;
        break;
      case 0x4017:
        mode5 = (v & 0x80) != 0;
        irqInhibit = (v & 0x40) != 0;
        if (irqInhibit) frameIRQ = false;
        step = 0;
        if (mode5) { clockQuarter(); clockHalf(); }
        break;
      default: break;   // $4009, $400D, $4010-$4013 (DMC) не эмулируем
    }
  }

  uint8_t sample(int volume, bool mute) {
    if (mute || volume <= 0) return 128;

    int ps = 0;
    for (int i = 0; i < 2; i++) {
      ApuPulse& c = p[i];
      uint32_t per = (uint32_t)(c.timer + 1) * APU_K_PULSE;
      c.phase += 65536;
      while (c.phase >= per) { c.phase -= per; c.seq = (c.seq + 1) & 7; }
      if (!c.enabled || !c.length || c.timer < 8) continue;
      if (!c.swNeg && sweepTarget(i) > 0x7FF) continue;
      if (!APU_DUTY[c.duty][c.seq]) continue;
      ps += c.level();
    }

    uint8_t tri = 0;
    if (triEnabled && triLength && triLinear && triTimer >= 2) {
      uint32_t per = (uint32_t)(triTimer + 1) * APU_K_CPU;
      triPhase += 65536;
      while (triPhase >= per) { triPhase -= per; triSeq = (triSeq + 1) & 31; }
      tri = APU_TRI[triSeq];
    }

    uint32_t nper = (uint32_t)nTimer * APU_K_CPU;
    nPhase += 65536;
    while (nPhase >= nper) {
      nPhase -= nper;
      uint16_t b = (nLfsr ^ (nLfsr >> (nMode ? 6 : 1))) & 1;
      nLfsr = (nLfsr >> 1) | (b << 14);
    }
    uint8_t nz = (nEnabled && nLength && !(nLfsr & 1)) ? (nConst ? nVol : nEnvDecay) : 0;

    if (ps > 30) ps = 30;
    int ti = 3 * tri + 2 * nz;
    if (ti > 202) ti = 202;

    uint32_t amp = (pulseTable[ps] + tndTable[ti]) >> 8;   // 0..127
    return (uint8_t)(128 + (amp * (uint32_t)volume) / 100);
  }
};