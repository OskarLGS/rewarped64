# Guest memory for translated code, in two ways. First, for the functions that talk to the hardware
# (talks_to_hardware, tools/recomp.py): routines to call. The same rules as mem_r32 and its family in runtime/r64.h, which
# everybody else uses; by hand because of what a call costs the caller. A C function may change fifteen
# registers and look at any variable, so around each access the compiler would have to write the
# program's registers back to memory and read them again. These promise to change only v0, a0, at (and
# ra), and to look at nothing: r64.h tells the compiler so (MEM_CALL).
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

# The other way to memory: the processor's own loads and stores, with the game's addresses, which the
# address translation set up by guest_map (guest.c) finds. What it does not find, and numbers at odd
# places, stop the instruction: an exception, which starts here. If the instruction belongs to
# translated code, no work is done now: the place is noted and the exception ends by "returning" to
# guest_fault, which is then like a call made by that instruction. Anything else is the SDK's affair.
    .section .text.guest_vector, "ax", @progbits
    .globl guest_vector
    .weak level_room, level_room_bytes  /* 0 in a program without them */
    .type guest_vector, @function
guest_vector:
    mfc0 k0, $13                /* why */
    andi k0, k0, 0x7C
    addiu k0, k0, -8            /* translation (2, 3) or address (4, 5) */
    sltiu k0, k0, 16
    beqz k0, 1f
    mfc0 k0, $14                /* where */
    lui k1, %hi(guest_code)
    addiu k1, k1, %lo(guest_code)
    subu k1, k0, k1
    srl k1, k1, 2
    sw k0, %gprel(guest_pc)(gp)
    lui k0, %hi(guest_code_words)
    addiu k0, k0, %lo(guest_code_words)
    sltu k1, k1, k0
    bnez k1, 2f
    lui k0, %hi(level_room)     /* or in a piece of level code, where those go (levels.c) */
    addiu k0, k0, %lo(level_room)
    lw k1, %gprel(guest_pc)(gp)
    subu k1, k1, k0
    lui k0, %hi(level_room_bytes)
    addiu k0, k0, %lo(level_room_bytes)
    sltu k1, k1, k0
    beqz k1, 1f
    nop
2:  mfc0 k1, $13                /* right after a jump: the place is the jump's, and the lowest bit says so (guest_access) */
    lw k0, %gprel(guest_pc)(gp)
    srl k1, k1, 31
    or k0, k0, k1
    sw k0, %gprel(guest_pc)(gp)
    mfc0 k0, $8                 /* what address */
    sw k0, %gprel(guest_bad)(gp)
    lui k0, %hi(guest_fault)
    addiu k0, k0, %lo(guest_fault)
    mtc0 k0, $14
    nop
    nop
    eret
    nop
1:  j inthandler
    nop
    .size guest_vector, . - guest_vector

#ifdef R64_PIECES
# With the bottom of the game's memory in pieces, exceptions start here. (In a section of its own: the other has its place.)
    .section .text.guest_first, "ax", @progbits
    .globl guest_first
    .type guest_first, @function
guest_first:
    mfc0 k0, $13                /* a piece of the game's memory that is not in the table, or written for the first time? (guest_piece, guest.c) */
    andi k0, k0, 0x7C
    addiu k0, k0, -4            /* 1, 2, 3 */
    sltiu k0, k0, 12
    beqz k0, 3f
    mfc0 k0, $8
    lui k1, %hi(ram)
    subu k0, k0, k1
    srl k0, k0, 21
    bnez k0, 3f
    nop
    j guest_missing             /* (not a branch: the placement may put it further than one reaches) */
    nop
3:  j guest_vector
    nop
    .size guest_first, . - guest_first

#ifdef R64_POOL
# The processor looks for an address among its 32 entries, and it is not there: from the table of all the pieces (pool.c) to a
# random one of them, two pieces at a time. If the piece is closed or missing the instruction stops again, elsewhere.
    .section .text.guest_refill, "ax", @progbits
    .globl guest_refill
    .type guest_refill, @function
guest_refill:
    mfc0 k0, $8
    lui k1, %hi(ram)
    subu k0, k0, k1
    srl k1, k0, 21
    bnez k1, 1f
    srl k0, k0, 13
    sll k0, k0, 3
    lui k1, %hi(guest_lo)
    addu k1, k1, k0
#ifdef COUNT_REFILLS            /* how many for each two pieces, after the table (pool.c) */
    lw k0, %lo(guest_lo + 2048)(k1)
    addiu k0, k0, 1
    sw k0, %lo(guest_lo + 2048)(k1)
#endif
    lw k0, %lo(guest_lo)(k1)
    lw k1, %lo(guest_lo + 4)(k1)
    mtc0 k0, $2
    mtc0 k1, $3
    nop
    nop
    tlbwr
    nop
    nop
    nop
    eret
    nop
1:  j guest_first
    nop
    .size guest_refill, . - guest_refill
#endif

# The piece is brought right here, with everything stopped, and the instruction is tried again: whoever it belongs to does
# not know. All the registers a C function may change are kept.
    .section .text.guest_missing, "ax", @progbits
    .type guest_missing, @function
guest_missing:
    addiu sp, sp, -208
    sd $1, 32(sp)
    sd $2, 40(sp)
    sd $3, 48(sp)
    sd $4, 56(sp)
    sd $5, 64(sp)
    sd $6, 72(sp)
    sd $7, 80(sp)
    sd $8, 88(sp)
    sd $9, 96(sp)
    sd $10, 104(sp)
    sd $11, 112(sp)
    sd $12, 120(sp)
    sd $13, 128(sp)
    sd $14, 136(sp)
    sd $15, 144(sp)
    sd $24, 152(sp)
    sd $25, 160(sp)
    sd $31, 168(sp)
    mfhi v0
    mflo v1
    sd v0, 176(sp)
    sd v1, 184(sp)
    mfc0 a1, $13
    mfc0 a0, $8
    andi a1, a1, 0x7C
#ifdef R64_POOL                 /* it may take several milliseconds (pool.c): interrupts go on meanwhile, if they were on */
    mfc0 v0, $12
    mfc0 v1, $14
    sw v0, 192(sp)
    sw v1, 196(sp)
    li AT, ~2                   /* no longer "in an exception" */
    and v0, v0, AT
    mtc0 v0, $12
    nop
    nop
    nop
#endif
    jal guest_piece
    srl a1, a1, 2
#ifdef R64_POOL
    lw v0, 192(sp)
    lw v1, 196(sp)
    mtc0 v0, $12
    nop
    nop
    nop
    mtc0 v1, $14
#endif
    ld v0, 176(sp)
    ld v1, 184(sp)
    mthi v0
    mtlo v1
    ld $2, 40(sp)
    ld $3, 48(sp)
    ld $4, 56(sp)
    ld $5, 64(sp)
    ld $6, 72(sp)
    ld $7, 80(sp)
    ld $8, 88(sp)
    ld $9, 96(sp)
    ld $10, 104(sp)
    ld $11, 112(sp)
    ld $12, 120(sp)
    ld $13, 128(sp)
    ld $14, 136(sp)
    ld $15, 144(sp)
    ld $24, 152(sp)
    ld $25, 160(sp)
    ld $31, 168(sp)
    ld $1, 32(sp)
    addiu sp, sp, 208
    eret
    nop
    .size guest_missing, . - guest_missing
#endif

# Every register is somebody's here. Only at is free: the compiler never keeps anything in it.
    .section .text.guest_fault, "ax", @progbits
    .type guest_fault, @function
guest_fault:
    addiu sp, sp, -304          /* 32 for the function called, 32 registers, hi, lo */
    .irp n, 2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18,19,20,21,22,23,24,25,30,31
    sd $\n, 32+8*\n(sp)
    .endr
    sd zero, 32(sp)
    mfhi v0
    mflo v1
    sd v0, 288(sp)
    sd v1, 296(sp)
    addiu a0, sp, 32
    lw a1, %gprel(guest_pc)(gp)
    jal guest_access            /* (registers, place, address); reads and changes the registers there */
    lw a2, %gprel(guest_bad)(gp)
    ld v0, 288(sp)
    ld v1, 296(sp)
    mthi v0
    mtlo v1
    lw AT, %gprel(guest_pc)(gp)
    .irp n, 2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18,19,20,21,22,23,24,25,30,31
    ld $\n, 32+8*\n(sp)
    .endr
    addiu AT, AT, 4
    jr AT
    addiu sp, sp, 304
    .size guest_fault, . - guest_fault

# From C into translated code: a2(a0, a1), with the countdown in s8 while it runs, and GUEST_HOME in s7.
    .section .text.mem_near, "ax", @progbits
    .globl enter_translated
    .type enter_translated, @function
enter_translated:
    addiu sp, sp, -48
    sd ra, 40(sp)
    sd $30, 32(sp)
    sd $23, 24(sp)
    lui $23, 0xC000             /* GUEST_HOME */
    jalr a2
    lw $30, %gprel(interp_until_tick)(gp)
    ld $23, 24(sp)
    ld ra, 40(sp)
    sw $30, %gprel(interp_until_tick)(gp)
    ld $30, 32(sp)
    jr ra
    addiu sp, sp, 48
    .size enter_translated, . - enter_translated
