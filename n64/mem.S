# Guest memory for translated code. The same rules as mem_r32 and its family in runtime/r64.h, which
# everybody else uses; by hand because of what a call costs the caller. A C function may change fifteen
# registers and look at any variable, so around each access the compiler would have to write the
# program's registers back to memory and read them again. These promise to change only v0, a0, at (and
# ra), and to look at nothing: r64.h tells the compiler so (MEM_CALL). Translated code makes one such
# call for every four instructions of the game.
#
# In: a0 = address, a1 = value to write. Out: v0 = value read.

#include <regdef.h>

    .set noreorder
    .set noat

#define HOME (ram - 0x80000000)     /* add this to a guest address in main memory, as programs write it */

# Main memory by its usual name (80000000 to 801FFFFF) and, after that, the scratchpad. The other names
# of the same memory, the hardware, and numbers at odd places are for the C functions.
# flip: how a number smaller than a word moves inside its word (BX and HX in r64.h).
.macro access name, op, reg, align, flip, slow
    .section .text.\name, "ax", @progbits  /* a section each: code.ld says where they go */
    .balign 4
    .globl \name
    .type \name, @function
\name:
    srl v0, a0, 21
    xori v0, v0, 0x400
    .if \align
    andi AT, a0, \align
    or v0, v0, AT
    .endif
    bnez v0, 1f
    lui v0, %hi(HOME)
    .if \flip
    xori a0, a0, \flip
    .endif
    addu v0, v0, a0
    jr ra
    \op \reg, %lo(HOME)(v0)
1:  lui v0, 0x1F80
    xor v0, v0, a0
    sltiu AT, v0, 0x400
    beqz AT, 2f
    andi AT, v0, \align
    bnez AT, 2f
    .if \flip
    xori v0, v0, \flip
    .else
    nop
    .endif
    addu v0, v0, gp
    jr ra
    \op \reg, %gprel(scratch)(v0)
2:  lui v0, %hi(\slow)
    j far
    addiu v0, v0, %lo(\slow)
    .size \name, . - \name
.endm

    access near_r32, lw,  v0, 3, 0, mem_r32_slow
    access near_w32, sw,  a1, 3, 0, mem_w32_slow
    access near_r16, lhu, v0, 1, 2, mem_r16_slow
    access near_w16, sh,  a1, 1, 2, mem_w16_slow
    access near_r8,  lbu, v0, 0, 3, mem_r8_slow
    access near_w8,  sb,  a1, 0, 3, mem_w8_slow

# The C function at v0, keeping the promise above on its behalf. (hi and lo are declared as changed.)
    .section .text.mem_far, "ax", @progbits
    .type far, @function
far:
    addiu sp, sp, -160
    sd ra, 152(sp)
    sd v1, 32(sp)
    sd a1, 40(sp)
    sd a2, 48(sp)
    sd a3, 56(sp)
    sd $8, 64(sp)
    sd $9, 72(sp)
    sd $10, 80(sp)
    sd $11, 88(sp)
    sd $12, 96(sp)
    sd $13, 104(sp)
    sd $14, 112(sp)
    sd $15, 120(sp)
    sd $24, 128(sp)
    sd $25, 136(sp)
    jalr v0                     /* with the countdown where C looks for it (ENTER in r64.h) */
    sw $30, %gprel(interp_until_tick)(gp)
    lw $30, %gprel(interp_until_tick)(gp)
    ld ra, 152(sp)
    ld v1, 32(sp)
    ld a1, 40(sp)
    ld a2, 48(sp)
    ld a3, 56(sp)
    ld $8, 64(sp)
    ld $9, 72(sp)
    ld $10, 80(sp)
    ld $11, 88(sp)
    ld $12, 96(sp)
    ld $13, 104(sp)
    ld $14, 112(sp)
    ld $15, 120(sp)
    ld $24, 128(sp)
    ld $25, 136(sp)
    jr ra
    addiu sp, sp, 160
    .size far, . - far

# From C into translated code: a2(a0, a1), with the countdown in s8 while it runs.
    .section .text.mem_near, "ax", @progbits
    .globl enter_translated
    .type enter_translated, @function
enter_translated:
    addiu sp, sp, -48
    sd ra, 40(sp)
    sd $30, 32(sp)
    jalr a2
    lw $30, %gprel(interp_until_tick)(gp)
    ld ra, 40(sp)
    sw $30, %gprel(interp_until_tick)(gp)
    ld $30, 32(sp)
    jr ra
    addiu sp, sp, 48
    .size enter_translated, . - enter_translated
