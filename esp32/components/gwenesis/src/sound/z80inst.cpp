// FIFENYA: замена z80inst.c из Gwenesis. Вместо ядра Z80 М. Фаизуллина (запрещено коммерческое
// распространение) используется ядро проекта main/sms/z80.h. Интерфейс тот же.
#include <stdint.h>
#include "z80.h"

extern "C" {
#include "z80inst.h"
int m68k_cycles_master(void);
unsigned int m68k_read_memory_8(unsigned int address);
void m68k_write_memory_8(unsigned int address, unsigned int value);
unsigned int YM2612Read(int target);
void YM2612Write(unsigned int a, unsigned int v, int target);
void gwenesis_SN76489_Write(int data, int target);
int zclk = 0;
}

#define Z80_DIV 14                      // тактов мастер-генератора на такт Z80

namespace {
unsigned char *ram;
uint32_t bank;
int bus_ack, in_reset, reset_once;
bool irq_line;
int slice, done;                        // бюджет и выполненные такты текущего запуска

int now() { return zclk + done * Z80_DIV; }

struct Bus {
    uint8_t rd(uint16_t a)
    {
        if (a < 0x4000) return ram[a & 0x1FFF];
        if (a < 0x6000) return YM2612Read(now());
        if (a >= 0x8000) return m68k_read_memory_8(bank << 15 | (a & 0x7FFF));
        return 0xFF;
    }
    void wr(uint16_t a, uint8_t v)
    {
        if (a < 0x4000) ram[a & 0x1FFF] = v;
        else if (a < 0x6000) YM2612Write(a & 3, v, now());
        else if (a == 0x6000) bank = (bank >> 1) | ((v & 1u) << 8);
        else if (a == 0x7F11) gwenesis_SN76489_Write(v, now());
        else if (a >= 0x8000) m68k_write_memory_8(bank << 15 | (a & 0x7FFF), v);
    }
    uint8_t in(uint8_t) { return 0xFF; }
    void out(uint8_t, uint8_t) {}
};

Bus bus;
Z80<Bus> cpu(bus);

void cpu_reset()
{
    cpu.a = cpu.f = 0xFF;
    cpu.pc = 0;
    cpu.sp = 0xFFFF;
    cpu.i = cpu.r = 0;
    cpu.im = 1;
    cpu.iff1 = cpu.iff2 = cpu.halted = cpu.eiDelay = false;
}
}  // namespace

extern "C" {

void z80_set_memory(unsigned char *buffer) { ram = buffer; }

void z80_start(void)
{
    cpu_reset();
    in_reset = 1;
    reset_once = bus_ack = zclk = 0;
    bank = 0;
    irq_line = false;
}

void z80_pulse_reset(void) { cpu_reset(); }

void z80_run(int target)
{
    if (zclk >= target) return;
    if (reset_once && !bus_ack && !in_reset) {
        slice = (target - zclk) / Z80_DIV;
        done = 0;
        while (done < slice) {
            if (irq_line && cpu.irq()) done += 13;
            done += cpu.step();
        }
        zclk = target + (done - slice) * Z80_DIV;
        done = 0;
    } else {
        zclk = target;
    }
}

static void z80_sync(void) { z80_run(m68k_cycles_master()); }

void z80_write_ctrl(unsigned int address, unsigned int value)
{
    z80_sync();
    if (address == 0x1100) {            // BUSREQ
        bus_ack = value != 0;
    } else if (address == 0x1200) {     // RESET
        if (!value) {
            in_reset = 1;
        } else {
            cpu_reset();
            in_reset = 0;
            reset_once = 1;
        }
    }
}

unsigned int z80_read_ctrl(unsigned int address)
{
    z80_sync();
    if (address == 0x1100) return bus_ack ? 0 : 1;
    if (address == 0x1200) return in_reset;
    if (address == 0x1101 || address == 0x1201) return 0;
    return 0xFF;
}

void z80_irq_line(unsigned int value)
{
    if (reset_once) irq_line = value != 0;
}

// сохранения состояния в этой прошивке не используются
void gwenesis_z80inst_save_state(void) {}
void gwenesis_z80inst_load_state(void) {}

}  // extern "C"
