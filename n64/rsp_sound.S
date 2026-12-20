# The sound chip's mixing, on the console's second processor.
#
# The main processor keeps the voices (runtime/spu.c): envelopes, ends of blocks, everything the
# program can notice. What is left over is arithmetic, the same few multiplications for every sample of
# every voice, and it arrives here written down in a list (SoundList, Stretch: runtime/r64.h). The result
# is the same to the last bit as runtime/spu_list.h gives, which is the place to read what a list means.
#
# A stretch is done in two passes. Looking samples up cannot be done eight at a time, so the first pass
# does that one by one, and leaves what it found in four arrays. The second goes over those arrays eight
# samples at a time: in between two samples of the recording, by the envelope, by the two volumes, and
# onto the sums. The arrays and the sums are numbered alike, so nothing has to be shifted into line; the
# places of a group of eight that the stretch does not reach have an envelope of zero, and add nothing.
#
# ponytail: the first pass takes about 18 cycles a sample, a third of them for an envelope that usually
# stands still. A second loop without it would save those if this processor ever runs short of time.

#include <rsp_queue.inc>

	.set noreorder
	.set at

#define STRETCH     32            /* bytes in an entry */
#define FETCHED     8             /* entries brought in at a time */
#define PLACES      72            /* sums of a chunk: 64, one more when it starts at number 1, up to a multiple of 8 */

	.data
	RSPQ_BeginOverlayHeader
		RSPQ_DefineCommand Sound_Mix, 16
	RSPQ_EndOverlayHeader
	RSPQ_EmptySavedState

	.align 4
ONES:    .half 1, 0xFFFF, 0, 0, 0, 0, 0, 0

	.bss
	.align 4
ENTRIES: .ds.b STRETCH * FETCHED
BLOCK:   .ds.b 64
	# what the first pass finds for each sample, and the second reads as vectors
BEFORE:  .ds.b PLACES * 2         # the sample of the recording before the place we are at
AFTER:   .ds.b PLACES * 2         # the one after it
PART:    .ds.b PLACES * 2         # how far between the two, as a fraction of 0x10000
LEVEL:   .ds.b PLACES * 2         # the envelope, doubled: also a fraction of 0x10000
	# sums, 32 bits each in two halves: for every eight places left low, left high, right low, right high
SUMS:    .ds.b PLACES * 8
OUT:     .ds.b PLACES * 4

	.text

#define left        a1            /* entries still to do */
#define pool        a2
#define out         a3
#define entry       s7
#define entries_end s6
#define block       s5            /* the block that is in BLOCK */
#define last        k0            /* the last pair put out */

#define v_before    $v01
#define v_after     $v02
#define v_part      $v03
#define v_level     $v04
#define v_rest      $v05
#define v_x         $v06
#define v_l         $v07
#define v_lh        $v08
#define v_r         $v09
#define v_rh        $v10
#define v_suml      $v11
#define v_sumlh     $v12
#define v_sumr      $v13
#define v_sumrh     $v14
#define v_vol       $v15
#define v_ones      $v16
#define v_vol2      $v17

	# a0: list   a1: entries in it   a2: its blocks   a3: where the output goes
	.func Sound_Mix
Sound_Mix:
	li t0, %lo(ONES)
	lqv v_ones, 0x00,t0
	li t0, %lo(SUMS)
	li t1, %lo(SUMS) + PLACES * 8
1:	sqv vzero, 0x00,t0
	addiu t0, 16
	bne t0, t1, 1b
	nop
	li block, -1
	move last, zero
	move entry, zero
	move entries_end, zero

Next:
	blez left, Finished
	nop
	bne entry, entries_end, Have
	nop
	li t0, DMA_SIZE(STRETCH * FETCHED, 1)
	move s0, a0
	jal DMAIn
	li s4, %lo(ENTRIES)
	addiu a0, STRETCH * FETCHED
	li entry, %lo(ENTRIES)
	li entries_end, %lo(ENTRIES) + STRETCH * FETCHED
Have:
	addiu left, -1
	lbu t3, 11(entry)               # how many samples; 0: the chunk is complete
	lw s1, 0(entry)
	lqv v_vol, 0x10,entry
	lw t4, 4(entry)                 # where in the block
	beqz t3, Complete
	lbu t6, 10(entry)               # number of the first one

	beq s1, block, Fetch
	nop
	move block, s1
	addu s0, pool, s1
	li t0, DMA_SIZE(64, 1)
	jal DMAIn
	li s4, %lo(BLOCK)

Fetch:
	lhu t5, 8(entry)                # from one to the next
	lhu t7, 12(entry)               # the envelope: level, and how it falls
	lbu t8, 14(entry)
	lbu t9, 15(entry)
	lhu v0, 24(entry)
	lhu v1, 26(entry)
	sll t6, 1
	sll t3, 1
	addu t3, t6                     # from here on numbers are offsets into the arrays
	andi s1, t6, 0xF0
	addiu s2, s1, %lo(BEFORE)
	sqv vzero, LEVEL-BEFORE,s2      # places of the first eight that come before ours
1:
	srl s3, t4, 11
	andi s3, 0x3E
	lh s0, %lo(BLOCK)(s3)
	lh s4, %lo(BLOCK)+2(s3)
	sll t0, t4, 4
	sh t0, %lo(PART)(t6)
	srlv t0, v0, t8
	sllv t0, t0, t9
	subu t0, t7, t0
	sll t0, 1
	sh t0, %lo(LEVEL)(t6)
	sh s0, %lo(BEFORE)(t6)
	sh s4, %lo(AFTER)(t6)
	addu t4, t5
	addiu t6, 2
	bne t6, t3, 1b
	addu v0, v1

	addiu t0, t3, %lo(LEVEL)
	sqv vzero, 0x00,t0              # and those after: an unaligned store stops at the end of its sixteen bytes

	sll s3, s1, 2
	addiu s3, %lo(SUMS)
	vaddc v_vol2, v_vol, v_vol      # (vadd would cut it to 15 bits and a sign)
1:
	lqv v_part,   PART-BEFORE,s2
	lqv v_before, 0x00,s2
	lqv v_after,  AFTER-BEFORE,s2
	lqv v_level,  LEVEL-BEFORE,s2
	vxor v_rest, v_part, v_ones.e1  # before * (1 - part) + after * part, where 1 - part does not fit: one short, and one more
	lqv v_suml,  0x00,s3
	vmudm v_x, v_after, v_part
	lqv v_sumlh, 0x10,s3
	vmadm v_x, v_before, v_rest
	lqv v_sumr,  0x20,s3
	vmadm v_x, v_before, v_ones.e0
	lqv v_sumrh, 0x30,s3
	vmudm v_x, v_x, v_level
	vmudm v_l, v_x, v_vol2.e0       # the volume doubled, taken as positive: 0x10000 too much if it was not...
	vmadh v_l, v_x, v_vol.e1        # ...which this -1 takes back
	vsar v_lh, COP2_ACC_HI
	vmudm v_r, v_x, v_vol2.e2
	vmadh v_r, v_x, v_vol.e3
	vsar v_rh, COP2_ACC_HI
	vaddc v_suml, v_suml, v_l
	vadd v_sumlh, v_sumlh, v_lh
	vaddc v_sumr, v_sumr, v_r
	vadd v_sumrh, v_sumrh, v_rh
	sqv v_suml,  0x00,s3
	sqv v_sumlh, 0x10,s3
	sqv v_sumr,  0x20,s3
	sqv v_sumrh, 0x30,s3
	addiu s1, 16
	addiu s2, 16
	sltu t0, s1, t3
	bnez t0, 1b
	addiu s3, 64
	j Next
	addiu entry, STRETCH

	# The sums under the main volume, cut to 16 bits, left and right side by side, and out they go.
Complete:
	addu s0, out, s1
	li s3, %lo(SUMS)
	li s2, %lo(OUT)
	sll t4, 2                       # end, in bytes of output
	bnez t4, 1f
	addiu t5, t4, %lo(OUT)
	li t5, %lo(OUT) + PLACES * 4    # nothing to put out (there was no room for it): only clear all the sums
1:
	lqv v_suml,  0x00,s3
	lqv v_sumlh, 0x10,s3
	lqv v_sumr,  0x20,s3
	lqv v_sumrh, 0x30,s3
	vmudn v_x, v_suml, v_vol.e0     # twice, for the doubled volume
	vmadn v_x, v_suml, v_vol.e0
	vmadh v_x, v_sumlh, v_vol.e0
	vmadh v_l, v_sumlh, v_vol.e0
	vmudn v_x, v_sumr, v_vol.e1
	vmadn v_x, v_sumr, v_vol.e1
	vmadh v_x, v_sumrh, v_vol.e1
	vmadh v_r, v_sumrh, v_vol.e1
	sqv vzero, 0x00,s3
	sqv vzero, 0x10,s3
	sqv vzero, 0x20,s3
	sqv vzero, 0x30,s3
	addiu s3, 64
	ssv v_l.e0, 0x00,s2
	ssv v_r.e0, 0x02,s2
	ssv v_l.e1, 0x04,s2
	ssv v_r.e1, 0x06,s2
	ssv v_l.e2, 0x08,s2
	ssv v_r.e2, 0x0A,s2
	ssv v_l.e3, 0x0C,s2
	ssv v_r.e3, 0x0E,s2
	ssv v_l.e4, 0x10,s2
	ssv v_r.e4, 0x12,s2
	ssv v_l.e5, 0x14,s2
	ssv v_r.e5, 0x16,s2
	ssv v_l.e6, 0x18,s2
	ssv v_r.e6, 0x1A,s2
	ssv v_l.e7, 0x1C,s2
	ssv v_r.e7, 0x1E,s2
	addiu s2, 32
	sltu t0, s2, t5
	bnez t0, 1b
	nop
	beqz t4, Skip
	nop
	# Memory is written eight bytes at a time, two pairs. If ours start at the second of the two, the
	# first is the last of the chunk before: write it again.
	beqz t6, 2f
	nop
	sw last, %lo(OUT)
2:	lw last, %lo(OUT)-4(t4)
	addiu t0, t4, 7
	andi t0, 0xFF8
	addiu t0, -1
	jal DMAOut
	li s4, %lo(OUT)
Skip:
	j Next
	addiu entry, STRETCH

Finished:
	j RSPQ_Loop
	nop
	.endfunc
