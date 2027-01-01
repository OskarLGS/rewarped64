# The land flown over and the sea, on the console's second processor (docs/09, "The land and the sea").
# Included by rsp_land.S and rsp_sea.S (SEA defined): two programs that differ in what a corner is made of and
# in what covers a cell.
#
# The main processor sends no corners: only where the maps are in the game's memory, where the camera is
# in them, and, for each of 26 lines of corners from far to near, which columns are wanted (surface_draw in
# draw.c). Here each line's piece of the maps is brought in, its corners made, turned and projected, eight at
# a time, and kept until the next line has been made too; then the cells between the two lines are
# looked at one by one, and the two triangles of each that shows are left in main memory as rsp_object.S leaves
# an object's, chained to their place of the picture's table.

#include <rsp_queue.inc>

	.set noreorder
	.set at

#define COLUMNS     56            /* 49, in groups of eight */
#define CORNER      16            /* place on the screen (x, y), texture coordinate, colour, depth, and whether the colour is over "as it is" */
#define RECORD      48            /* a triangle ready to be drawn: Ready in draw.c */
#define PATTERN     32
#ifdef SEA
#define CELL        8             /* its side, as a power of two */
#define MAP         32 * 8 + 8    /* bytes of map brought in for a line, at most */
#else
#define CELL        10
#define MAP         64 * 8 + 8
#endif

	.data
	RSPQ_BeginOverlayHeader
		RSPQ_DefineCommand Surface_Draw, 4
	RSPQ_EndOverlayHeader
	RSPQ_EmptySavedState

	.align 4
LIMITS:  .half -4096, 4092, 0, 0, 0, 0, 0, 0 # as in rsp_object.S
#ifndef SEA
DOUBLE:  .half -1, -1, -1, 0, 0, 0, 0, 0     # red, green and blue, not how much is left
LESS:    .half 0x600, 0x600, 0x600, 0, 0, 0, 0, 0 # what is taken off them, see paint in draw.c
#endif

	.bss
	.align 4
BLOCK:   .ds.b 128                # as surface_draw in draw.c writes it
#define RAMP        BLOCK + 0x20  /* the first eight columns' places along the line */
#define FADE        BLOCK + 0x30  /* the distance where nothing is left, eight times */
#define UP          BLOCK + 0x40  /* the height of the surface, twice; how much of the second waves, of 32,768 */
#define MIX         BLOCK + 0x42
#define FIRST       BLOCK + 0x44  /* the number of the last triangle before ours, from 1; and of the last there is room for */
#define LAST        BLOCK + 0x46
#define BEHIND      BLOCK + 0x48  /* in bytes, from a column's corners: those of the side of a cell the game begins with, and the other */
#define AHEAD       BLOCK + 0x4A
#define EACH        BLOCK + 0x4C  /* bytes from a column's corner to the next one's in what is brought in of a map, and where it begins again */
#define ROUND       BLOCK + 0x4E
#define HEADS_AT    BLOCK + 0x50
#define RECORDS     BLOCK + 0x54
#define SCREEN      BLOCK + 0x58
#define LINES       BLOCK + 0x5C
#define SIZE        BLOCK + 0x60  /* of a line's piece of a map, for the DMA, and from one row of the map to the next */
#define PITCH       BLOCK + 0x64
#define SECOND      BLOCK + 0x68  /* sea: from the first waves to the second; land: the patterns */
#define ALONG_X     BLOCK + 0x6C  /* sea only, to the end: 1 if lines run along x. The piece of coast of a cell is that of its corner with the bigger x and the smaller z */
#define HOW         BLOCK + 0x70
#define TILE        BLOCK + 0x74
#define COLOUR      BLOCK + 0x78
#define WHOSE       BLOCK + 0x7C  /* which line's piece of coast tells of a cell: 0 the one before, 1 the last made */
#define NEAREST     BLOCK + 0x7E  /* the least that a corner's depth counts for; 0: the textures by nobody's depth */
LINE:    .ds.b 16
#define MAP_AT      LINE + 0      /* the first column's corner in the map (column 0 of the map, or the line's row of it) */
#define FIXED       LINE + 4      /* the lines' place across */
#define BEGIN       LINE + 6      /* the first column to make, by eights, and the one after the last */
#define END         LINE + 7
#define FROM        LINE + 8      /* the cells to draw behind this line: columns */
#define TO          LINE + 9
#define INDEX       LINE + 10     /* column 0 in the piece of map, in bytes */
#define ROW         LINE + 12     /* land: which patterns, in bytes, and the first cell's */
#define COLUMN      LINE + 14
#define COAST       LINE + 12     /* sea: its piece of coast */
ROWS:    .ds.b COLUMNS * CORNER * 2
MAP_1:   .ds.b MAP
#ifdef SEA
MAP_2:   .ds.b MAP
COASTS:  .ds.b COLUMNS * 2
	.align 4
RAW_A:   .ds.b 32
RAW_B:   .ds.b 32
HIGH:    .ds.b 64                 # how high the waves are at each corner, in the first of every four halves
LIGHT:   .ds.b 16
#else
PATTERNS: .ds.b PATTERN * 8
RAW_A:   .ds.b 32
COLOURS: .ds.b 24
#endif
	.align 4                    # lqv stops at the next multiple of 16: 8 bytes off, and four corners of every eight kept the height of something else
HEIGHT:  .ds.b 16
ALPHA:   .ds.b 8
	.align 4
HEADS:   .ds.b 64                 # a piece of the table, as in rsp_object.S
OUTPUT:  .ds.b RECORD * 4
OUTPUT_END:

	.text

#define line        s1
#define lines       s2
#define corner      s3
#define before      s5            /* the line made before, and this one */
#define after       s6
#define record      s7
#define number      k0
#define piece       k1
#define slot        v1
#define screen      fp
#define output      t8
#define signs       t9
#define what        v0            /* of the cell at hand: its pattern or its byte of coast */
#define c0          a0            /* its corners */
#define c1          a1
#define c2          a2
#define c3          a3
#define cells       s3

#define v_m         $v01
#define v_n         $v02
#define v_1         $v03
#define v_limits    $v04
#define v_ones      $v05
#define v_2         $v06
#define v_3         $v07
#define v_x         $v08
#define v_y         $v09
#define v_z         $v10
#define v_xi        $v11
#define v_xf        $v12
#define v_yi        $v13
#define v_yf        $v14
#define v_zi        $v15
#define v_zf        $v16
#define v_di        $v17
#define v_df        $v18
#define v_ri        $v19
#define v_rf        $v20
#define v_ti        $v21
#define v_tf        $v22
#define v__         $v23
#define v_ramp      $v24
#define v_along     $v25
#define v_end       $v26
#define v_misc      $v27          /* up, mix */
#define v_light     $v28
#define v_depth     $v29
#define v_cap       $v11          /* land, among the cells: the most each colour can be over that texture; and whether the cell is in that mode */
#define v_bright    $v12

	.func Surface_Draw
Surface_Draw:
	move s0, a0
	li t0, DMA_SIZE(128, 1)
	jal DMAIn
	li s4, %lo(BLOCK)
	li t0, %lo(BLOCK)
	lqv v_m, 0x00,t0
	lqv v_n, 0x10,t0
	lqv v_ramp, 0x20,t0
	lqv v_end, 0x30,t0
	lqv v_misc, 0x40,t0
	li t0, %lo(LIMITS)
	lqv v_limits, 0x00,t0
	vor v_ones, vzero, K1
	lw line, %lo(LINES)
	li lines, 26
	li before, %lo(ROWS)
	li after, %lo(ROWS) + COLUMNS * CORNER
	lhu number, %lo(FIRST)
	li piece, -1
	li output, %lo(OUTPUT)
	li signs, 0x80008000
	lw screen, %lo(SCREEN)
	sll t0, number, 5               # 48 bytes each
	sll t1, number, 4
	addu t0, t1
	lw record, %lo(RECORDS)
	addu record, t0

Line:
	move s0, line
	addiu line, 16
	li t0, DMA_SIZE(16, 1)
	jal DMAIn
	li s4, %lo(LINE)
	lbu t0, %lo(BEGIN)
	lbu t1, %lo(END)
	beq t0, t1, Line_done           # nobody asks for this one
	nop
	lw s0, %lo(MAP_AT)
	lw t0, %lo(SIZE)
	lw t1, %lo(PITCH)
	jal DMAInAsync
	li s4, %lo(MAP_1)
	move a0, s4                     # (it may begin 4 bytes farther on)
#ifdef SEA
	lw s0, %lo(MAP_AT)
	lw t3, %lo(SECOND)
	addu s0, t3
	jal DMAInAsync
	li s4, %lo(MAP_2)
	move a1, s4
	lw s0, %lo(COAST)
	li t0, DMA_SIZE(COLUMNS, 1)
	andi t3, lines, 1
	beqz t3, 1f
	li s4, %lo(COASTS)
	addiu s4, COLUMNS
1:	jal DMAIn
	nop
	move a2, s4
#else
	lw s0, %lo(SECOND)
	lhu t0, %lo(ROW)
	addu s0, t0
	li t0, DMA_SIZE(PATTERN * 8, 1)
	jal DMAIn
	li s4, %lo(PATTERNS)
#endif

	lbu t0, %lo(BEGIN)
	sll t1, t0, 7                   # eight corners
	addu corner, after, t1
	sll t1, t0, 3 + CELL
	mtc2 t1, v_1.e0
	vadd v__, vzero, vzero          # no carry left over
	vadd v_along, v_ramp, v_1.e0    # (a line begins at column 19 at most: the sum fits)
	lh t1, %lo(FIXED)
	mtc2 t1, v_z.e0
	vadd v_z, vzero, v_z.e0
	lhu a3, %lo(INDEX)              # eight columns of a map are 32 or 64 bytes
	lhu t1, %lo(EACH)
	sll t2, t0, 3
#ifdef SEA
	addu a2, t2                     # its piece of coast
#endif
	sll t2, t2, 2
	andi t3, t1, 8
	beqz t3, 1f
	addu a3, t2
	addu a3, t2
1:

Eight:
	# what the maps say of the eight
	lhu t3, %lo(EACH)
	lhu t4, %lo(ROUND)
	li t5, 0
1:	and a3, t4
	addu t6, a0, a3
	lw t0, 0(t6)
#ifdef SEA
	addu t6, a1, a3
	lw t1, 0(t6)
	addu t6, a2, zero
	addiu a2, 1
	lbu t2, 0(t6)
	sw t0, %lo(RAW_A)(t5)
	sw t1, %lo(RAW_B)(t5)
	andi t2, 31
	sll t2, 5
	sll t6, t5, 1
	sh t2, %lo(HIGH)(t6)
#else
	sw t0, %lo(RAW_A)(t5)
	srl t0, 24
	sll t0, 3
	srl t6, t5, 1
	sh t0, %lo(HEIGHT)(t6)
#endif
	addiu t5, 4
	addiu t6, t5, -32
	bnez t6, 1b
	addu a3, t3

#ifdef SEA
	# two corners at a time: part of the first waves, part of the second. The bytes: height, light, texture's t and s
	li t0, %lo(RAW_A)
	li t1, %lo(HIGH)
	li t2, %lo(HEIGHT)
	move t3, corner
	li t4, %lo(LIGHT)
2:	luv v_1, 0x00,t0
	luv v_2, 0x20,t0
	lpv v_3, 0x00,t0                # the height has a sign
	lpv v_x, 0x20,t0
	lqv v_y, 0x00,t1
	vsub v_2, v_2, v_1
	vsub v_x, v_x, v_3
	vmulf v_2, v_2, v_misc.e1
	vmulf v_x, v_x, v_misc.e1
	vadd v_1, v_1, v_2
	vadd v_3, v_3, v_x
	vmudm v_3, v_3, v_y
	ssv v_1.e1, 0x00,t4
	ssv v_1.e5, 0x02,t4
	vmudm v_1, v_1, K16384
	vmudm v_2, v_1, K32768          # its tile has every other row
	ssv v_3.e0, 0x00,t2
	ssv v_3.e4, 0x02,t2
	ssv v_1.e3, 4,t3
	ssv v_2.e2, 6,t3
	ssv v_1.e7, CORNER + 4,t3
	ssv v_2.e6, CORNER + 6,t3
	addiu t0, 8
	addiu t1, 16
	addiu t2, 4
	addiu t4, 4
	li t5, %lo(RAW_A) + 32
	bne t0, t5, 2b
	addiu t3, CORNER * 2
#endif
	li t0, %lo(HEIGHT)
	lqv v_y, 0x00,t0
	vor v_x, v_along, vzero
	vadd v_y, v_y, v_misc.e0

	# how much is left of it at that distance: the longer way plus a quarter of the other, and 4,096 to go from all to nothing
	vabs v_1, v_x, v_x
	vabs v_2, v_z, v_z
	vge v_3, v_1, v_2
	vlt v_1, v_1, v_2
	vmudm v_1, v_1, K16384
	vadd v_3, v_3, v_1
	vsub v_3, v_end, v_3
	vge v_3, v_3, vzero
	vlt v_3, v_3, K4096
	vmudm v_1, v_3, K256
	vsub v_3, v_3, v_1
	vmudn v_3, v_3, K8
#ifdef SEA
	li t0, %lo(LIGHT)
	lqv v_light, 0x00,t0
	vmulf v_3, v_3, v_light
#endif
	li t0, %lo(ALPHA)
	suv v_3, 0x00,t0

	# turned, and projected: rsp_object.S explains it
	vmudh v__, v_x, v_m.e0
	vmadh v__, v_y, v_m.e1
	vmadh v__, v_z, v_m.e2
	vsar v_xf, COP2_ACC_MD
	vsar v_xi, COP2_ACC_HI
	vmudh v__, v_x, v_m.e3
	vmadh v__, v_y, v_m.e4
	vmadh v__, v_z, v_m.e5
	vsar v_yf, COP2_ACC_MD
	vsar v_yi, COP2_ACC_HI
	vmudh v__, v_x, v_m.e6
	vmadh v__, v_y, v_m.e7
	vmadh v__, v_z, v_n.e0
	vsar v_zf, COP2_ACC_MD
	vsar v_zi, COP2_ACC_HI
	vmudn v_xf, v_xf, K16
	vmadh v_xi, v_xi, K16
	vmudn v_yf, v_yf, K16
	vmadh v_yi, v_yi, K16
	vmudn v_zf, v_zf, K16
	vmadh v_zi, v_zi, K16
	vge v_depth, v_zi, vzero
	vge v_zi, v_zi, v_n.e1
	vmrg v_zf, v_zf, vzero
	vmudl v__, v_zf, K16
	vmadm v_di, v_zi, K16
	vmadn v_df, vzero, vzero
	vrcph v_ri.e0, v_di.e0
	vrcpl v_rf.e0, v_df.e0
	vrcph v_ri.e0, v_di.e1
	vrcpl v_rf.e1, v_df.e1
	vrcph v_ri.e1, v_di.e2
	vrcpl v_rf.e2, v_df.e2
	vrcph v_ri.e2, v_di.e3
	vrcpl v_rf.e3, v_df.e3
	vrcph v_ri.e3, v_di.e4
	vrcpl v_rf.e4, v_df.e4
	vrcph v_ri.e4, v_di.e5
	vrcpl v_rf.e5, v_df.e5
	vrcph v_ri.e5, v_di.e6
	vrcpl v_rf.e6, v_df.e6
	vrcph v_ri.e6, v_di.e7
	vrcpl v_rf.e7, v_df.e7
	vrcph v_ri.e7, vzero.e0
	vmudl v__, v_rf, v_df
	vmadm v__, v_ri, v_df
	vmadn v_tf, v_rf, v_di
	vmadh v_ti, v_ri, v_di
	vsubc v_tf, vzero, v_tf
	vsub v_ti, vzero, v_ti
	vadd v_ti, v_ti, K1
	vmudl v__, v_rf, v_tf
	vmadm v__, v_ri, v_tf
	vmadn v_rf, v_rf, v_ti
	vmadh v_ri, v_ri, v_ti
	vmudl v__, v_rf, v_n.e3
	vmadm v__, v_ri, v_n.e3
	vmadn v_rf, v_rf, v_n.e2
	vmadh v_ri, v_ri, v_n.e2
	vmudl v__, v_xf, v_rf
	vmadm v__, v_xi, v_rf
	vmadn v__, v_xf, v_ri
	vmadh v_x, v_xi, v_ri
	vmudl v__, v_yf, v_rf
	vmadm v__, v_yi, v_rf
	vmadn v__, v_yf, v_ri
	vmadh v_y, v_yi, v_ri
	vadd v_x, v_x, v_n.e4
	vadd v_y, v_y, v_n.e5
	vge v_x, v_x, v_limits.e0
	vge v_y, v_y, v_limits.e0
	vlt v_x, v_x, v_limits.e1
	vlt v_y, v_y, v_limits.e1

.macro put n
	ssv v_x.e\n, CORNER * \n + 0,corner
	ssv v_y.e\n, CORNER * \n + 2,corner
	ssv v_depth.e\n, CORNER * \n + 12,corner
.endm
	put 0
	put 1
	put 2
	put 3
	put 4
	put 5
	put 6
	put 7

	# their colours, with how much is left in the fourth byte
	li t3, 0
#ifdef SEA
	lw t5, %lo(COLOUR)              # one for all: what changes is how much
3:	lbu t1, %lo(ALPHA)(t3)
	sw t5, 8(corner)
	sb t1, 11(corner)
#else
	li t4, %lo(RAW_A)
	li t5, 0x7F7F7F
	li t6, 0x808080
3:	lw t0, 0(t4)                    # blue, green, red from the top
	lbu t1, %lo(ALPHA)(t3)
	addiu t4, 4
	and t2, t0, t5                  # is any of the three over 0x80?
	addu t2, t5
	and t2, t0
	and t2, t6
	sltu t2, zero, t2
	sh t2, 14(corner)
	sb t0, 8(corner)
	srl t0, 8
	sb t0, 9(corner)
	srl t0, 8
	sb t0, 10(corner)
	sb t1, 11(corner)
#endif
	addiu t3, 1
	addiu t0, t3, -8
	bnez t0, 3b
	addiu corner, CORNER

	li t0, 8 << CELL
	mtc2 t0, v_1.e0
	lbu t0, %lo(BEGIN)
	lbu t1, %lo(END)
	addiu t0, 1
	sb t0, %lo(BEGIN)
	vadd v__, vzero, vzero
	bne t0, t1, Eight
	vadd v_along, v_along, v_1.e0

	# the cells between the two lines
	lbu t0, %lo(FROM)
	lbu cells, %lo(TO)
	subu cells, t0
	blez cells, Line_done
	sll t1, t0, 4
	lhu t2, %lo(BEHIND)
	lhu t3, %lo(AHEAD)
	addu c0, before, t1
	addu c2, c0, t3
	addu c0, t2
	addu c1, after, t1
	addu c3, c1, t3
	addu c1, t2
#ifdef SEA
	lhu t1, %lo(WHOSE)
	addu t1, lines
	andi t1, 1
	lw t2, %lo(ALONG_X)
	addu t0, t2
	beqz t1, 1f
	addiu what, t0, %lo(COASTS) + COLUMNS
	addiu what, -COLUMNS
1:
#else
	lhu what, %lo(COLUMN)
#endif

Cell:
	# outside, if every corner is beyond the same side
	lw t0, 0(c0)
	lw t1, 0(c1)
	lw t2, 0(c2)
	lw t3, 0(c3)
	and t4, t0, t1
	and t4, t2
	and t4, t3
	subu t0, screen
	subu t1, screen
	or t0, t1
	subu t2, screen
	or t0, t2
	subu t3, screen
	or t0, t3
	nor t0, zero
	or t4, t0
	and t4, signs
	bnez t4, Next
	# nothing left of it?
	lbu t0, 11(c0)
	lbu t1, 11(c1)
	lbu t2, 11(c2)
	lbu t3, 11(c3)
	or t4, t0, t1
	or t4, t2
	or t4, t3
	beqz t4, Next
#ifdef SEA
	lbu t7, 0(what)
	srl t7, 5                       # which part of the cell is sea
	beqz t7, Next
#else
	and t5, t0, t1
	and t5, t2
	and t5, t3
#endif
	lhu t0, %lo(LAST)
	addiu t0, -2
	subu t0, number
	bltz t0, Next

	# its place in the table
	lhu t0, 12(c0)
	lhu t1, 12(c1)
	lhu t2, 12(c2)
	lhu t3, 12(c3)
	addu t0, t1
	addu t0, t2
	addu t0, t3
	srl t0, 5
	li slot, 0x770
	subu slot, t0
	bgez slot, 1f
	nop
	move slot, zero
1:	srl t3, slot, 5
	beq t3, piece, 3f
	sll s0, piece, 6
	bltz piece, 2f
	lw t1, %lo(HEADS_AT)
	addu s0, t1
	li t0, DMA_SIZE(64, 1)
	jal DMAOutAsync
	li s4, %lo(HEADS)
	lw t1, %lo(HEADS_AT)
2:	move piece, t3
	sll s0, piece, 6
	addu s0, t1
	li t0, DMA_SIZE(64, 1)
	jal DMAIn
	li s4, %lo(HEADS)
3:
#ifdef SEA
	li t0, 4
	beq t7, t0, Second              # corners 1, 2, 3
	move t3, c0
	li t0, 7
	beq t7, t0, One                 # 0, 2, 3
	move t4, c2
	li t0, 5
	beq t7, t0, One                 # 0, 1, 3
	move t4, c1
	jal Triangle                    # 0, 1, 2
	move t6, c2
	li t0, 6
	beq t7, t0, Next
Second:	                                # the other half: 3, 1, 2
	move t3, c3
	move t4, c1
	jal Triangle
	move t6, c2
	b Next
	nop
One:	jal Triangle
	move t6, c3
#else
	addiu t7, what, %lo(PATTERNS)
	luv v_cap, 0x00,t7
	lw t0, 16(t7)
	lw t1, 20(t7)
	lw t2, 24(t7)
	lw t3, 28(t7)
	sw t0, 4(c0)
	sw t1, 4(c1)
	sw t2, 4(c2)
	sw t3, 4(c3)
	xori t5, 255
	bnez t5, 5f                     # far: mixed with what is behind
	lw t4, 8(t7)
	lhu t0, 14(c0)                  # near: solid
	lhu t1, 14(c1)
	lhu t2, 14(c2)
	lhu t3, 14(c3)
	or t0, t1
	or t0, t2
	or t0, t3
	lw t4, 4(t7)
	beqz t0, 5f
	move t5, zero
	addiu t4, (8 - 1) << 3          # and brighter than its texture: from mode 1 to mode 8 (mode_code in draw.c), which doubles by itself
	li t5, -1
5:	sw t4, %lo(HOW)
	mtc2 t5, v_bright.e0
	lw t0, 12(t7)
	sw t0, %lo(TILE)
	move t3, c0
	move t4, c1
	jal Triangle
	move t6, c2
	move t3, c3
	move t4, c1
	jal Triangle
	move t6, c2
#endif

Next:
	addiu c0, CORNER
	addiu c1, CORNER
	addiu c2, CORNER
	addiu c3, CORNER
	addiu cells, -1
#ifdef SEA
	bnez cells, Cell
	addiu what, 1
#else
	addiu what, PATTERN
	bnez cells, Cell
	andi what, PATTERN * 8 - 1
#endif

Line_done:
	move t0, before
	move before, after
	addiu lines, -1
	bnez lines, Line
	move after, t0

	bltz piece, 1f
	sll s0, piece, 6
	lw t1, %lo(HEADS_AT)
	addu s0, t1
	li t0, DMA_SIZE(64, 1)
	jal DMAOut
	li s4, %lo(HEADS)
1:	j RSPQ_Loop
	nop
	.endfunc

	# One triangle, of the corners t3, t4 and t6
	.func Triangle
Triangle:
	# how near each corner is beside the nearest, which goes first: as in rsp_object.S
	lhu t0, %lo(NEAREST)
	li t5, 0
	beqz t0, 4f
	li t2, 0
	mtc2 t0, v_di.e4
	lsv v_di.e0, 12,t3
	lsv v_di.e1, 12,t4
	lsv v_di.e2, 12,t6
	vge v_di, v_di, v_di.e4
	vrcp v_rf.e0, v_di.e0
	vrcph v_ri.e0, v_di.e0
	vrcp v_rf.e1, v_di.e1
	vrcph v_ri.e1, v_di.e1
	vlt v_df, v_di, v_di.e1
	vrcp v_rf.e2, v_di.e2
	vrcph v_ri.e2, v_di.e2
	vlt v_df, v_df, v_di.e2
	vmudn v__, v_rf, v_df.e0
	vmadh v_ri, v_ri, v_df.e0
	mfc2 t0, v_ri.e0
	mfc2 t1, v_ri.e1
	mfc2 t2, v_ri.e2
	slt t5, t0, t1
	bnez t5, 1f
	slt t5, t0, t2
	beqz t5, 3f
	nop
2:	move t5, t3
	move t3, t6
	move t6, t5
	b 3f
	move t2, t0
1:	slt t5, t1, t2
	bnez t5, 2b
	move t5, t3
	move t3, t4
	move t4, t5
	move t1, t0
3:	addiu t1, 4
	addiu t2, 4
	sll t5, t1, 1
	andi t5, 0xFFF0
	srl t1, t2, 3
	andi t1, 15
	or t5, t1
	srl t2, 7
4:	sh t5, 44(output)
	sb t2, %lo(TILE)
	addiu number, 1
	andi t0, slot, 31
	sll t0, 1
	lhu t1, %lo(HEADS)(t0)
	sh number, %lo(HEADS)(t0)
	sh t1, 46(output)
	lw t0, 0(t3)
	lw t1, 0(t4)
	lw t2, 0(t6)
	sw t0, 0(output)
	sw t1, 4(output)
	sw t2, 28(output)
	lw t0, %lo(HOW)
	lw t1, %lo(TILE)
	sw t0, 8(output)
	sw t1, 12(output)
#ifdef SEA
	lw t0, 8(t3)
	lw t1, 8(t4)
	lw t2, 8(t6)
#else
	# the game's colours, 0x80 being "as it is": twice, and no more than 255; or, in the mode that doubles them, no more than
	# their texture bears, for past one and a half the hardware goes round to black
	luv v_x, 0x08,t3
	luv v_y, 0x08,t4
	luv v_z, 0x08,t6
	li t0, %lo(DOUBLE)
	lqv v_1, 0x00,t0
	mfc2 t1, v_bright.e0
	bltz t1, 2f
	li t0, %lo(COLOURS)
	vand v_2, v_x, v_1
	vand v_3, v_y, v_1
	vand v_1, v_z, v_1
	vadd v_x, v_x, v_2
	vadd v_y, v_y, v_3
	b 3f
	vadd v_z, v_z, v_1
2:	vlt v_x, v_x, v_cap
	vlt v_y, v_y, v_cap
	vlt v_z, v_z, v_cap
3:	li t1, %lo(LESS)
	lqv v_1, 0x00,t1
	vmudm v_2, v_x, v_1
	vmudm v_3, v_y, v_1
	vmudm v_1, v_z, v_1
	vsub v_x, v_x, v_2
	vsub v_y, v_y, v_3
	vsub v_z, v_z, v_1
	suv v_x, 0x00,t0
	suv v_y, 0x08,t0
	suv v_z, 0x10,t0
	lw t0, %lo(COLOURS) + 0
	lw t1, %lo(COLOURS) + 8
	lw t2, %lo(COLOURS) + 16
#endif
	sw t0, 16(output)
	sw t1, 20(output)
	sw t2, 24(output)
	lw t0, 4(t3)
	lw t1, 4(t4)
	lw t2, 4(t6)
	sw t0, 32(output)
	sw t1, 36(output)
	sw t2, 40(output)
	move s0, record
	addiu record, RECORD
	move s4, output
	addiu output, RECORD
	li t0, %lo(OUTPUT_END)
	bne output, t0, 1f
	li t0, DMA_SIZE(RECORD, 1)
	li output, %lo(OUTPUT)
1:	j DMAOutAsync
	nop
	.endfunc
