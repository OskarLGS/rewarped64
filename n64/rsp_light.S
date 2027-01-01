# The sum of the layer of lights and the picture, on the console's second processor (n64/light_layer.h, docs/09).
#
# A square of 64 by 16 dots of the picture is eight words of the graphics chip's: both pictures' piece loaded as textures, and a rectangle with
# the two. There are up to some 600 in a picture, more than the queue of commands holds: sent one command at a time, the main
# processor stood waiting for room. Now it says only which squares of a row, and the words are written here, a row in one go.
#
# It knows them by the box around each model, half of whose squares have no light. Those where there is some are known to rsp_object.S,
# which leaves them in main memory, a list for each group of lights; Light_Lists brings those of the groups that are on the layer.

#include <rsp_queue.inc>

	.set noreorder
	.set at

#define CELLS  10                 /* in a row, at most */
#define WORDS  64                 /* bytes of a square */
#define GROUPS 10                 /* light_layer.h too */

	.data
	RSPQ_BeginOverlayHeader
		RSPQ_DefineCommand Light_Sum, 8
		RSPQ_DefineCommand Light_Lists, 20
	RSPQ_EndOverlayHeader
	.align 4
	RSPQ_BeginSavedState            # the sound's program may come in between
LIT:     .ds.b 64                 # LIT in rsp_object.S
PICTURE: .ds.l 1
LAYER:   .ds.l 1
WIDTH:   .ds.l 1                  # of the picture, less 1; and under it 1, if it is twice as tall as the layer
	RSPQ_EndSavedState

	.bss
	.align 4
OUTPUT:  .ds.b CELLS * WORDS

	.text

#define from        t1            /* the square's corner, as LOAD_TILE wants it: 12 bits across and 12 down, in quarters */
#define st          t2            /* the same as the rectangle does: in 1/32 */
#define from_2      t4            /* and on the layer, half as wide, and as tall or half */
#define size_2      t5

	# What does not change from row to row. a0: a bit for each group   a1: where the lists are   a2, a3 and a fifth word: PICTURE, LAYER, WIDTH
	.func Light_Lists
Light_Lists:
	lw t0, CMD_ADDR(16, 20)
	sw a2, %lo(PICTURE)
	sw a3, %lo(LAYER)
	sw t0, %lo(WIDTH)
	move s0, a1
	li t0, DMA_SIZE(GROUPS * 64, 1)
	jal DMAIn
	li s4, %lo(OUTPUT)
	vxor $v01, $v01, $v01
	vxor $v02, $v02, $v02
	vxor $v03, $v03, $v03
	vxor $v04, $v04, $v04
	li t0, %lo(OUTPUT)
	li t1, %lo(OUTPUT) + GROUPS * 64
1:	andi t2, a0, 1
	beqz t2, 2f
	srl a0, 1
	lqv $v05, 0x00,t0
	lqv $v06, 0x10,t0
	lqv $v07, 0x20,t0
	lqv $v08, 0x30,t0
	vor $v01, $v01, $v05
	vor $v02, $v02, $v06
	vor $v03, $v03, $v07
	vor $v04, $v04, $v08
2:	addiu t0, 64
	bne t0, t1, 1b
	nop
	li t0, %lo(LIT)
	sqv $v01, 0x00,t0
	sqv $v02, 0x10,t0
	sqv $v03, 0x20,t0
	j RSPQ_Loop
	sqv $v04, 0x30,t0
	.endfunc

	# a0: the row, and a bit for each square that was made black: it is added if LIT says so too
	# a1: a bit for each square that is added in any case
	.func Light_Sum
Light_Sum:
	lw a3, %lo(WIDTH)
	lw a2, %lo(LAYER)
	srl t0, a0, 16
	andi t0, 0xFF
	sll from, t0, 6
	sll st, t0, 9
	andi t3, a3, 1
	bnez t3, 1f
	sll t0, 1
	sll t0, 1                       # a row of 16 lines of the layer: two of LIT
1:	lhu t5, %lo(LIT)(t0)
	bnez t3, 1f
	and t6, a0, t5
	lhu t5, %lo(LIT) + 2(t0)
	and t5, a0
	or t6, t5
1:	or a0, a1, t6
	beqz a0, None
	lw a1, %lo(PICTURE)
	srlv from_2, from, t3
	lui size_2, 31 << 14 >> 16
	beqz t3, 1f
	ori size_2, (31 << 14 & 0xFFFF) | 15 << 2
	addiu size_2, (7 - 15) << 2
1:	srl t3, a3, 16
	lui t6, 0xFD10                  # SET_TEXTURE_IMAGE, 16 bits a dot
	or t8, t6, 319                  # the layer's
	or t6, t3                       # and the picture's
	lui k0, 0xE600                  # SYNC_LOAD
	lui k1, 0xE800                  # SYNC_TILE
	lui v0, 0xF400                  # LOAD_TILE
	lui v1, 0x0200 | 63 << 14 >> 16 # for tile 2; the last dot
	ori v1, (63 << 14 & 0xFFFF) | 15 << 2
	lui t0, 0x0300                  # and tile 3
	addu size_2, t0
	lui s5, 0xE400 | 64 << 14 >> 16 # TEXTURE_RECTANGLE, and how big
	ori s5, 16 << 2
	lui s6, 0x0200
	lui s7, 0x0400                  # a texel for a dot, across
	ori s7, 0x0400                  # and down
	li s4, %lo(OUTPUT)
	move s3, s4
Square:
	andi t0, a0, 1
	beqz t0, Next
	srl a0, 1
	sw k0, 0x00(s3)
	sw zero, 0x04(s3)
	sw k1, 0x08(s3)
	sw zero, 0x0C(s3)
	sw t6, 0x10(s3)
	sw a1, 0x14(s3)
	or t0, v0, from
	sw t0, 0x18(s3)
	addu t0, v1, from
	sw t0, 0x1C(s3)
	sw t8, 0x20(s3)
	sw a2, 0x24(s3)
	or t0, v0, from_2
	sw t0, 0x28(s3)
	addu t0, size_2, from_2
	sw t0, 0x2C(s3)
	addu t0, s5, from
	sw t0, 0x30(s3)
	or t0, s6, from
	sw t0, 0x34(s3)
	sw st, 0x38(s3)
	sw s7, 0x3C(s3)
	addiu s3, WORDS
Next:
	lui t0, 64 << 14 >> 16
	addu from, t0
	lui t0, 32 << 14 >> 16
	addu from_2, t0
	lui t0, 64 << 5
	bnez a0, Square
	addu st, t0
	jal_and_j RDPQ_Send, RSPQ_Loop
None:
	j RSPQ_Loop
	nop
	.endfunc

#include <rsp_rdpq.inc>
