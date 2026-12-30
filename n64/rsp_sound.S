# The sound chip's mixing, on the console's second processor.
#
# The main processor keeps the voices (runtime/spu.c): envelopes, ends of blocks, everything the
# program can notice. What is left over is arithmetic, the same few multiplications for every sample of
# every voice, and it arrives here written down in a list (SoundList, Stretch: runtime/r64.h). The result
# is the same to the last bit as runtime/spu_list.h gives, which is the place to read what a list means.
#
# The recordings are read here, straight from the sound chip's memory, a block of 16 bytes at a time as
# the samples asked for need them (Cross). Each voice has 64 bytes of its own in the pool: the block it
# is in, expanded (bytes 0 to 57), the blocks of its loop and how many are left of it (58, 59), and the address
# of the next one (60).
#
# A stretch goes in groups of eight samples, numbered like the sums, so nothing has to be shifted into line.
# Looking samples up cannot be done eight at a time: that takes eight instructions for each (Seek), straight
# into two vectors, the sample before the place we are at and the one after it. All the rest is done for the
# eight at once, and this processor can start an instruction of each kind together: so while the samples of
# a group are fetched (Group), those of the group before it are put in between, by the envelope, by the two
# volumes, and onto the sums. The first group and the last sum have code of their own (First, Last). The
# places of a group that the stretch does not reach have an envelope of zero, and add nothing.

#include <rsp_queue.inc>

	.set noreorder
	.set at

#define STRETCH     32            /* bytes in an entry */
#define FETCHED     8             /* entries brought in at a time */
#define PLACES      136           /* sums of a chunk: 128, one more when it starts at number 1, up to a multiple of 8 */

	.data
	RSPQ_BeginOverlayHeader
		RSPQ_DefineCommand Sound_Mix, 16
	RSPQ_EndOverlayHeader
	RSPQ_EmptySavedState

	.align 4
ONES:    .half 1, 0xFFFF, 2, 32, 0xF000, 16, 0, 0
UP_TO_7: .half 0, 1, 2, 3, 4, 5, 6, 7
MASKS:   .half 0, 0, 0, 0, 0, 0, 0, 0,  -1, -1, -1, -1, -1, -1, -1, -1,  0, 0, 0, 0, 0, 0, 0, 0   # read from any place of it
	# the sound chip's five ways of guessing a sample from the two before it, in 64ths: << 8 and << 9 (see Cross)
FILTERS: .half 0, 0,  60 << 8, 0,  115 << 8, -52 << 9,  98 << 8, -55 << 9,  122 << 8, -60 << 9,  0, 0,  0, 0,  0, 0

	.bss
	.align 4
TO_END:  .ds.b 16                 # (two bytes: what follows must start at a multiple of 16) fetches left up to the end of the ring
ENTRIES: .ds.b STRETCH * FETCHED
BLOCK:   .ds.b 64                 # the voice's 64 bytes from the pool
PACKED:  .ds.b 32                 # a block of a recording as it is stored
SAVE:    .ds.b 48                 # Cross keeps the registers of the stretch here (48: what follows must start at a multiple of 16)
#ifdef R64_FIRST_GAMES
	# for an envelope that falls ever slower (Falling): what the first pass finds for each sample, and the second reads as vectors
BEFORE:  .ds.b PLACES * 2         # the sample of the recording before the place we are at
AFTER:   .ds.b PLACES * 2         # the one after it
PART:    .ds.b PLACES * 2         # how far between the two, as a fraction of 0x10000
LEVEL:   .ds.b PLACES * 2         # the envelope, doubled: also a fraction of 0x10000
#endif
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
#define dirty       k1            /* BLOCK has changed since it came from the pool */
#define span        fp            /* 28 << 12: a block's samples, in the units of a stretch's place */
#define limit       v0            /* where the block ends, for t4 in Seek */
#define stop        v1            /* and from which place of the group on it does not matter: see Crossing */
#define stop_end    s2            /* the same for the last group */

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
#define v_f0        $v18
#define v_f1        $v19
#define v_scale     $v20
#define v_even      $v21
#define v_odd       $v22
#define v_s         $v23
#define v_one       $v24
#define v_other     $v25          /* $v18 to $v25 are Cross's */
#define v_nums      $v26          /* 0 to 7 */
#define v_line      $v27          /* what goes with the stretch: see Have */
#define v_time      $v28          /* the envelope's time, doubled */
#define v_top       $v29          /* its level at time 0, doubled */
#define v_mask      $v30          /* which places of the group are the stretch's */
#define v_mask_end  $v31          /* the same in its last group */

	# a0: list   a1: entries in it, and above them how many eights there are up to the end of the ring (0: it is in none)   a2: the voices'
	# blocks, and right after them the start of the ring   a3: where the output goes
	# One sample is Seek, Even, Two and Three; the rest's work goes between them. t4: where we are, in 4096ths, and above them BLOCK,
	# so that shifted it is the sample's address. At the end of the block, Crossing, which comes back to what follows Seek
	.macro Seek
	subu t0, t4, limit
	bgezal t0, Crossing
	srl s3, t4, 11
	.endm
	.macro Even
	andi s3, 0xFFE
	.endm
	.macro Two n
	lsv v_before.e\n, 0,s3
	.endm
	.macro Three n
	lsv v_after.e\n, 2,s3
	addu t4, t5
	.endm
	.func Sound_Mix
Sound_Mix:
	srl t0, left, 16
	andi left, 0xFFFF
	sh t0, %lo(TO_END)
	li t0, %lo(ONES)
	lqv v_ones, 0x00,t0
	lqv v_nums, 0x10,t0
	li t0, %lo(SUMS)
	li t1, %lo(SUMS) + PLACES * 8
1:	sqv vzero, 0x00,t0
	addiu t0, 16
	bne t0, t1, 1b
	nop
	li block, -1
	move dirty, zero
	lui span, 1
	ori span, 0xC000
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
	lh t1, %lo(TO_END)
	addiu a0, STRETCH * FETCHED
	addiu t1, -1
	bnez t1, 1f
	sh t1, %lo(TO_END)
	addiu a0, pool, 24 * 64         # the end of the ring: on from its start
1:	li entry, %lo(ENTRIES)
	li entries_end, %lo(ENTRIES) + STRETCH * FETCHED
Have:
	addiu left, -1
	lbu t3, 11(entry)               # how many samples; 0: the chunk is complete
	lw s1, 0(entry)
	lqv v_vol, 0x10,entry
	lw t4, 4(entry)                 # where in the block
	beqz t3, Complete
	lbu t6, 10(entry)               # number of the first one
	beq s1, block, 2f               # the voice's 64 bytes: those of another go back first
	nop
	beqz dirty, 1f
	addu s0, pool, block
	li t0, DMA_SIZE(64, 1)
	jal DMAOut
	li s4, %lo(BLOCK)
1:	move block, s1
	move dirty, zero
	addu s0, pool, s1
	li t0, DMA_SIZE(64, 1)
	jal DMAIn
	li s4, %lo(BLOCK)
2:	li t0, 0xFF
	beq t3, t0, Control
	nop

#ifdef R64_FIRST_GAMES
	lbu t8, 14(entry)
	andi t0, t8, 0x80
	bnez t0, Falling
	nop
#endif
	# v_line: 0 the number of the first sample in its group, 1 the fraction it is at, and for the envelope 2 one over
	# how slow and 3 how deep; from a group to the next, 4 the time that goes by and 5 the fraction that is added
	lhu t5, 8(entry)                # from one to the next
	vaddc v_vol2, v_vol, v_vol      # (vadd would cut it to 15 bits and a sign.) Also the time at the start and from one to the next, doubled
	lbu t8, 14(entry)
	andi t7, t6, 7
	lh t1, 28(entry)                # how far it falls each time; less than 0: it rises. All in 16 bits, where what goes round comes back
	mtc2 t7, v_line.e0
	sll t0, t4, 4
	mtc2 t0, v_line.e1
	li t0, 0x8000
	srlv t0, t0, t8
	mtc2 t0, v_line.e2
	sll t1, 1
	mtc2 t1, v_line.e3
	vsubc v_l, v_nums, v_line.e0    # each place's number, counted from the first sample
	lhu t0, 26(entry)
	sll t1, t5, 4
	mtc2 t1, v_x.e0
	sll t1, t5, 7
	mtc2 t1, v_line.e5
	sll t0, 4
	vmudh v_time, v_l, v_vol2.e5
	mtc2 t0, v_line.e4
	vor v_x, vzero, v_x.e0
	lhu t0, 12(entry)               # the level
	addu t3, t6
	addiu t3, -1                    # the last one's number
	vaddc v_time, v_time, v_vol2.e4
	sll t0, 1
	vmudn v_part, v_x, v_l
	mtc2 t0, v_top.e0
	srl s1, t6, 3
	srl t6, t3, 3
	subu t6, s1                     # groups after the first
	vmudl v_l, v_time, v_line.e2    # times it has fallen
	andi t3, 7
	vaddc v_part, v_part, v_line.e1
	addiu t3, 1                     # how many places the last group reaches
	sll s1, 6
	vor v_top, vzero, v_top.e0
	addiu s1, %lo(SUMS) - 64
	vmudn v_l, v_l, v_line.e3       # and how far
	sll t1, t7, 1
	li t0, %lo(MASKS) + 16
	vxor v_rest, v_part, v_ones.e1  # before * (1 - part) + after * part, where 1 - part does not fit: one short, and one more
	subu t0, t1
	lqv v_mask, 0x00,t0             # the places from the first sample on
	lrv v_mask, 0x10,t0
	vsubc v_level, v_top, v_l
	sll t1, t3, 1
	li t0, %lo(MASKS) + 32
	subu t0, t1
	lqv v_mask_end, 0x00,t0         # and those up to the last
	lrv v_mask_end, 0x10,t0
	vand v_level, v_level, v_mask
	sll t0, t3, 2                   # from what address on Crossing is called for a place that is not the stretch's
	sll t1, t3, 5
	bnez t6, 1f
	li stop, %lo(After)
	vand v_level, v_level, v_mask_end
	subu t1, t0                     # 28 bytes a place in First
	addiu stop, t1, %lo(First) + 12
1:	addu t1, t0                     # and 44 in Group
	sll t0, 1
	addu t1, t0
	addiu stop_end, t1, %lo(Lanes) + 12
	li t0, %lo(BLOCK)
	sll t0, 11
	addu t4, t0
	addu limit, t0, span
	sll t0, t7, 5
	sll t1, t7, 2
	subu t0, t1
	addiu t0, %lo(First)
	jr t0
	vor v_mask, vzero, v_ones.e1
First:
	.irp n, 0, 1, 2, 3, 4, 5, 6, 7
	Seek; Even; Two \n; Three \n
	.endr
Group:                                  # t6: groups to go. v_before to v_level: the one that is fetched; s1 + 64: its sums
	vmudm v_x, v_after, v_part
	addiu t6, -1
	vmadm v_x, v_before, v_rest
	addiu s1, 64
	vmadm v_x, v_before, v_ones.e0
	bltz t6, Last
	vmudm v_x, v_x, v_level
	bnez t6, Lanes
	nop
	move stop, stop_end
	vor v_mask, vzero, v_mask_end
Lanes:                                  # the volume doubled, taken as positive: 0x10000 too much if it was not, which the -1 takes back
	Seek; vaddc v_part, v_part, v_line.e5; Even; vaddc v_time, v_time, v_line.e4; Two 0; vnop; Three 0; lqv v_suml, 0x00,s1
	Seek; vmudm v_l, v_x, v_vol2.e0; Even; vmadh v_l, v_x, v_vol.e1; Two 1; vsar v_lh, COP2_ACC_HI; Three 1; lqv v_sumlh, 0x10,s1
	Seek; vmudm v_r, v_x, v_vol2.e2; Even; vmadh v_r, v_x, v_vol.e3; Two 2; vsar v_rh, COP2_ACC_HI; Three 2; lqv v_sumr, 0x20,s1
	Seek; vaddc v_suml, v_suml, v_l; Even; vadd v_sumlh, v_sumlh, v_lh; Two 3; vxor v_rest, v_part, v_ones.e1; Three 3; lqv v_sumrh, 0x30,s1
	Seek; vmudl v_l, v_time, v_line.e2; Even; vaddc v_sumr, v_sumr, v_r; Two 4; vadd v_sumrh, v_sumrh, v_rh; Three 4; sqv v_suml, 0x00,s1
	Seek; vmudn v_l, v_l, v_line.e3; Even; vnop; Two 5; vnop; Three 5; sqv v_sumlh, 0x10,s1
	Seek; vsubc v_level, v_top, v_l; Even; vnop; Two 6; vnop; Three 6; sqv v_sumr, 0x20,s1
	Seek; vand v_level, v_level, v_mask; Even; vnop; Two 7; vnop; Three 7; sqv v_sumrh, 0x30,s1
After:
	b Group
	nop
Last:                                   # the last group's, with nothing else to fetch
	lqv v_suml,  0x00,s1
	lqv v_sumlh, 0x10,s1
	lqv v_sumr,  0x20,s1
	vmudm v_l, v_x, v_vol2.e0
	lqv v_sumrh, 0x30,s1
	vmadh v_l, v_x, v_vol.e1
	vsar v_lh, COP2_ACC_HI
	vmudm v_r, v_x, v_vol2.e2
	vmadh v_r, v_x, v_vol.e3
	vsar v_rh, COP2_ACC_HI
	vaddc v_suml, v_suml, v_l
	vadd v_sumlh, v_sumlh, v_lh
	vaddc v_sumr, v_sumr, v_r
	vadd v_sumrh, v_sumrh, v_rh
	sqv v_suml,  0x00,s1
	sqv v_sumlh, 0x10,s1
	sqv v_sumr,  0x20,s1
	sqv v_sumrh, 0x30,s1
	j Next
	addiu entry, STRETCH

	# The place asked for is past the end of the block: on to the next one, or more than one. Unless the place is
	# past the end of the stretch: then nothing is brought, for the block after may not be there yet.
Crossing:
	subu t0, ra, stop
	sll t0, 20                      # (addresses of instructions have 12 bits)
	bgez t0, 2f
	sw ra, %lo(SAVE)+36
1:	jal Cross
	subu t4, span
	subu t0, t4, limit
	bgez t0, 1b
	lw ra, %lo(SAVE)+36
	jr ra
	srl s3, t4, 11
2:	lui limit, 0x7FFF
	jr ra
	srl s3, t4, 11

#ifdef R64_FIRST_GAMES
	# An envelope that falls ever slower, which has to be followed sample by sample: in two passes
Falling:
	lhu t5, 8(entry)                # from one to the next
	lhu t7, 12(entry)               # the envelope: level, and how it falls
	lbu t8, 14(entry)
	lbu t9, 15(entry)
	lhu v0, 24(entry)
	lhu v1, 26(entry)
	sll t6, 1
	sll t3, 1
	addu t3, t6                     # from here on numbers are offsets into the arrays
	andi s1, t6, 0x1F0
	addiu s2, s1, %lo(BEFORE)
	sqv vzero, LEVEL-BEFORE,s2      # places of the first eight that come before ours
	andi t8, 0x7F                   # slow
3:
	sltu t0, t4, span
	bnez t0, 4f
	nop
	jal Cross
	subu t4, span
	b 3b
	nop
4:	srl s3, t4, 11
	andi s3, 0x3E
	lh s0, %lo(BLOCK)(s3)
	lh s4, %lo(BLOCK)+2(s3)
	sll t0, t4, 4
	sh t0, %lo(PART)(t6)
	sll t0, t7, 1
	sh t0, %lo(LEVEL)(t6)
	sh s0, %lo(BEFORE)(t6)
	sh s4, %lo(AFTER)(t6)
	addu v0, v1                     # ph += turn
	srlv t0, v0, t8                 # steps = ph >> slow
	beqz t0, 6f
	nop
	li s0, 1
	sllv s0, s0, t8
	addiu s0, -1                    # mask = (1 << slow) - 1
	and v0, v0, s0                  # ph &= mask
5:	subu s0, zero, t7               # lvl += -lvl >> down
	srav s0, s0, t9
	addiu t0, -1
	bnez t0, 5b
	addu t7, s0
6:	addu t4, t5
	addiu t6, 2
	bne t6, t3, 3b
	nop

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
#endif

	# Something about the voice, by t4: MIX_JUMP (0) its next block is the one at the address in the entry,
	# MIX_START (1) the same, with nothing before it, MIX_ON (2) expand the next block now.
Control:
	lw t0, 16(entry)
	li t1, 2
	beq t4, t1, 2f
	li dirty, 1
	lbu t2, 21(entry)               # the blocks of its loop, if it has one: twice, the second to be counted
	sb t2, %lo(BLOCK)+58
	sb t2, %lo(BLOCK)+59
	beqz t4, 1f
	sw t0, %lo(BLOCK)+60
	sh zero, %lo(BLOCK)+54
	sh zero, %lo(BLOCK)+56
1:	j Next
	addiu entry, STRETCH
2:	jal Cross
	nop
	j Next
	addiu entry, STRETCH

	# The voice goes on to its next block. Every sample is four bits, scaled, plus a guess made from the two
	# samples before it, so they can only be made one after the other; but each takes four instructions:
	#     (older * f1 + old * f0 + 32) / 64 + bits * scale, cut to 16 bits
	# in the accumulator, where the results count from bit 16 up. vmulf and vmacf double, and vmulf adds the
	# half that rounds: so f1 goes in << 9. f0 would not fit like that: it goes in << 8, twice, and last, for the
	# sample it multiplies has only just been made. The two samples before take turns in v_one and v_other, each
	# in all of its register's places, and the new one goes over the older; the other is put in memory meanwhile.
	.macro Sample n, new, old, bits
	vmulf v_s, v_f1, \new\().e0
	vmadh v_s, v_scale, \bits
	ssv \old\().e0, 2 * (\n - 1),s3
	vmacf v_s, v_f0, \old\().e0
	vmacf \new, v_f0, \old\().e0
	.endm
	.macro Byte n                   # two from each, the low half first
	Sample 2 * \n, v_one, v_other, v_even.e\n
	Sample 2 * \n + 1, v_other, v_one, v_odd.e\n
	.endm
Cross:
	sw t5, %lo(SAVE)+4
	sw t6, %lo(SAVE)+8
#ifdef R64_FIRST_GAMES
	sw t3, %lo(SAVE)+0
	sw t7, %lo(SAVE)+12
	sw t8, %lo(SAVE)+16
	sw t9, %lo(SAVE)+20
#endif
	sw s2, %lo(SAVE)+24
	sw ra, %lo(SAVE)+28
	lw s0, %lo(BLOCK)+60
	lbu t1, %lo(BLOCK)+59
	beqz t1, 1f
	addiu t0, s0, 16                # the one after
	addiu t1, -1
	bnez t1, 2f                     # or, at the end of a loop, its first
	nop
	lbu t1, %lo(BLOCK)+58
	sll s3, t1, 4
	subu t0, s3
2:	sb t1, %lo(BLOCK)+59
1:	sw t0, %lo(BLOCK)+60
	li t0, DMA_SIZE(16, 1)
	jal DMAIn
	li s4, %lo(PACKED)
	li s3, %lo(BLOCK)
	lsv v_one.e0, 54,s3             # the last two samples of the block before
	lsv v_other.e0, 56,s3
	lbu t6, %lo(PACKED)             # how the block is packed: scale, filter
	andi t7, t6, 15
	sltiu t0, t7, 13
	bnez t0, 3f
	srl t6, 4
	li t7, 9                        # what the chip does with a scale that does not exist
3:	andi t6, 7
	sll t6, 2
	lh t8, %lo(FILTERS)(t6)
	lh t9, %lo(FILTERS)+2(t6)
	li t0, 12
	subu t0, t7
	li t1, 1
	sllv t0, t1, t0
	mtc2 t8, v_f0.e0
	mtc2 t9, v_f1.e0
	mtc2 t0, v_scale.e0
	li s2, %lo(PACKED)
	vor v_f0, vzero, v_f0.e0
	vor v_f1, vzero, v_f1.e0
	vor v_scale, vzero, v_scale.e0
	addiu s3, 2 - 8                 # the block's first two bytes are not samples: the first time in at Byte 2, whose
	li t3, 1                        # first store is the old last sample, the one kept before the block's own
4:	luv v_odd, 0x00,s2              # eight bytes, each << 7
	vmudn v_even, v_odd, v_ones.e3  # the low four bits to the top
	vmudn v_odd, v_odd, v_ones.e2
	vand v_odd, v_odd, v_ones.e4    # and the high four
	vmudm v_even, v_even, v_ones.e5 # with their sign, -8 to 7
	bnez t3, 5f
	vmudm v_odd, v_odd, v_ones.e5
	.irp n, 0, 1
	Byte \n
	.endr
5:	.irp n, 2, 3, 4, 5, 6, 7
	Byte \n
	.endr
	addiu s2, 8
	addiu s3, 32
	bnez t3, 4b
	li t3, 0
	ssv v_other.e0, -2,s3
	li dirty, 1
	lw t5, %lo(SAVE)+4
	lw t6, %lo(SAVE)+8
#ifdef R64_FIRST_GAMES
	lw t3, %lo(SAVE)+0
	lw t7, %lo(SAVE)+12
	lw t8, %lo(SAVE)+16
	lw t9, %lo(SAVE)+20
#endif
	lw s2, %lo(SAVE)+24
	lw ra, %lo(SAVE)+28
	jr ra
	nop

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
	beqz dirty, 1f
	addu s0, pool, block
	li t0, DMA_SIZE(64, 1)
	jal DMAOut
	li s4, %lo(BLOCK)
1:	j RSPQ_Loop
	nop
	.endfunc
