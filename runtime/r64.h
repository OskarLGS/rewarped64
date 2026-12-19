/* Rewarped 64 runtime: PSX machine state shared by the interpreter, the
 * recompiled code and the hardware layer of each platform. */
#ifndef R64_H
#define R64_H

#include <stdint.h>

typedef struct {
    uint32_t r[32], hi, lo;
    uint32_t cop0[32];
} Cpu;

enum { V0 = 2, V1, A0, A1, A2, A3, T0, T1, T2, GP = 28, SP, FP, RA };

#define RAM_SIZE 0x200000
#define RETURN_TO_HOST 0xFFFFFFF0u /* fake return address: running into it ends interp_run */

extern Cpu cpu;
extern uint8_t ram[RAM_SIZE], scratch[0x400];

/* Guest memory. Addresses are PSX addresses in any segment. */
uint8_t *mem_ptr(uint32_t addr); /* host pointer into RAM/scratchpad, NULL for hardware */
uint32_t mem_r8(uint32_t addr), mem_r16(uint32_t addr), mem_r32(uint32_t addr);
void mem_w8(uint32_t addr, uint32_t v), mem_w16(uint32_t addr, uint32_t v), mem_w32(uint32_t addr, uint32_t v);

/* Runs guest code at pc until it returns to RETURN_TO_HOST or the budget runs out.
 * Returns the number of instructions executed. */
uint64_t interp_run(uint32_t pc, uint64_t budget);
extern uint32_t interp_pc; /* where the interpreter stopped */

/* Hardware registers. */
uint32_t hw_read(uint32_t addr, int size);
void hw_write(uint32_t addr, uint32_t v, int size);
void hw_tick(int cycles);  /* advances time: video frames, CD drive */
void hw_raise(int bit);    /* requests an interrupt (bit of the interrupt status register) */
extern int hw_irq;         /* non-zero while an enabled interrupt is waiting */
extern unsigned long hw_frames; /* video frames since power on */
int hw_take_irq(int bit);  /* if that interrupt is waiting and enabled, acknowledge it and return 1 */

/* CD-ROM drive, fed from a raw disc image. */
void cd_open(const char *path);
void cd_tick(int cycles);
uint32_t cd_read(int reg);
void cd_write(int reg, uint32_t v);
void cd_dma(uint32_t addr, uint32_t bytes);

/* Graphics chip. */
void gpu_gp0(uint32_t word); /* drawing commands and pixel data */
void gpu_gp1(uint32_t word); /* display control */
uint32_t gpu_read(void), gpu_status(void);
void gpu_report(void);
void gpu_dump(const char *path); /* raw video memory, for tools/vram2png.py */
enum { GPU_VRAM_W = 1024, GPU_VRAM_H = 512 };
const uint16_t *gpu_vram(void);                     /* 15-bit pixels, red in the low bits */
void gpu_display(int *x, int *y, int *w, int *h);   /* the part of video memory on screen */
extern unsigned long gpu_flips;                     /* times the program changed that part */

/* Controller port. */
uint32_t sio_read(uint32_t reg);
void sio_write(uint32_t reg, uint32_t v);
void sio_tick(int cycles);
uint32_t spu_read(uint32_t off);            /* sound chip registers, offset from 0x1F801C00 */
void spu_write(uint32_t off, uint32_t v);
void spu_dma(uint32_t addr, uint32_t bytes, int to_chip);
void spu_tick(int samples);
void spu_report(void);
void pad_report(void);
extern uint16_t pad_buttons; /* bit clear = pressed */

/* BIOS replacement. bios_call and exception_enter return the address to continue at. */
void kernel_init(void);
void kernel_vblank(void);
void kernel_report(void), hw_report(void), cd_report(void);
void hw_profile_reset(void), hw_profile_report(void); /* register access counts over a stretch of the run */ /* print state, for the trace */
uint32_t bios_call(uint32_t table); /* table is 0xA0, 0xB0 or 0xC0; function number in t1 */
uint32_t exception_enter(uint32_t pc);
void sys_call(void);

/* 3D coprocessor. */
uint32_t gte_read(int reg); /* 0-31 data registers, 32-63 control registers */
void gte_write(int reg, uint32_t v);
void gte_command(uint32_t opcode);
void gte_report(void);

/* Prints the message only the first time it is seen with this key. */
void log_once(uint32_t key, const char *fmt, ...);
void fatal(const char *fmt, ...);
uint32_t load_exe(const char *path); /* loads a PS-X EXE, sets up the registers, returns the entry point */

#endif
