#include "nes_core.h"
#include <assert.h>
static uint8_t prg[32768], chr[8192], fb[61440], au[370]; static Nes n;
int main(){
  memset(prg,0xEA,sizeof prg);
  // reset: ждать vblank x2, включить NMI и рендер; NMI считает кадры в $00
  const uint8_t code[]={0x78,0xD8,0xA2,0xFF,0x9A, 0x2C,2,0x20,0x10,0xFB, 0x2C,2,0x20,0x10,0xFB,
    0xA9,1,0x8D,0x15,0x40, 0xA9,0x8F,0x8D,0,0x40, 0x8D,2,0x40, 0x8D,3,0x40,
    0xA9,0x80,0x8D,0,0x20, 0xA9,0x1E,0x8D,1,0x20, 0x4C,0x29,0x80};
  memcpy(prg,code,sizeof code);
  const uint8_t nmi[]={0xE6,0,0x40}; memcpy(prg+0x100,nmi,3);
  prg[0x7FFA]=0; prg[0x7FFB]=0x81; prg[0x7FFC]=0; prg[0x7FFD]=0x80; prg[0x7FFE]=2; prg[0x7FFF]=0x81;
  memset(chr,0xFF,sizeof chr);
  NesRom r; r.prgBytes=32768; r.chrBytes=8192; n.ppu.framebuffer=fb; n.insert(r,prg,chr);
  n.ppu.oam[0]=30; n.ppu.oam[1]=1; n.ppu.oam[2]=0; n.ppu.oam[3]=40;
  for(int i=0;i<120;i++) n.runFrame(i&1,au,370,100,false);
  printf("nmi=%d status=%02x len=%d\n",n.ram[0],n.ppu.status,n.apu.p[0].length);
  assert(n.ram[0]>=115 && n.ram[0]<=119);
  // MMC3: запись в $A000 не должна менять банки
  static uint8_t big[65536], ch[16384]; r.mapper=4; r.prgBytes=65536; r.chrBytes=16384; n.insert(r,big,ch);
  n.write(0x8000,6); n.write(0x8001,3); n.write(0xA000,1); assert(nesPrgMap[0]==big+3*8192 && n.ppu.mirror==MIR_H);
  // MMC1 режим 2: банк 0 закреплён на $8000; control=2 -> вертикальное зеркало
  r.mapper=1; n.insert(r,big,ch);
  auto w=[&](uint16_t a,uint8_t v){for(int i=0;i<5;i++) n.write(a,v>>i);};
  w(0x8000,0x0A); w(0xE000,2);
  assert(n.ppu.mirror==MIR_V && nesPrgMap[0]==big && nesPrgMap[2]==big+2*16384);
  puts("OK");
}
