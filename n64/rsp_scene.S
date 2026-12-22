# The scenery's geometry and triangles, on the console's second processor (docs/09).
#
# The main processor says which polygons, from far to near (Scene in runtime/r64.h), and keeps a record of
# each, as it is in the level: corners, colours, texture. Here each record is turned towards the camera,
# projected, dropped if it falls outside the screen, its texture loaded if it is not the last one's, and its
# triangles handed to the graphics hardware with the SDK's own routine for that.
#
# The sums are the original coprocessor's, four corners at a time, with one difference: places on the
# screen come out in quarters of a pixel where the original cut them to whole ones.
#
# While one record is worked on, the next is already on its way from main memory.
#
# Among the scenery go the triangles of the objects, which rsp_object.S has left ready, in chains: one for
# each place of the game's table, from far to near. In each place, first its chain and then its scenery.

#include <rsp_queue.inc>

	.set noreorder
	.set at

#define RECORD      64
#define VERTEX      24            /* as the SDK's triangle routine wants it */
#define PRIMITIVE   0xB0          /* the longest command it writes */
#define HELD        16            /* items brought in at a time */
#define READY       48            /* an object's triangle: the last 48 bytes of a record, with its places on the screen in what is free */
#define MODE        24            /* bytes in each of the modes */

	.data
	RSPQ_BeginOverlayHeader
		RSPQ_DefineCommand Scene_Draw, 20
	RSPQ_EndOverlayHeader
	RSPQ_EmptySavedState

	.align 4
LIMITS:  .half -4096, 4092        # where the original cuts a place on the screen, in quarters of a pixel
DELTA:   .half 0, 0, 0, 0, 0, 0   # from there to the picture being drawn

	# place (2), depth and flags (nothing to clip), colour, texture coordinate, distance and its inverse: both 1
VERTICES:
	.rept 4
	.long 0, 0xFF, 0, 0, 0x10000, 0x10000
	.endr

	# For each kind of tile (see kinds in draw.c): how to point at its texels, how to load them, how to
	# load its palette (0: it has none), and where that is, from the texels
#define KIND(bytes, pitch, colours, after) \
	.long 0xFD000000 | 2 << 19 | (bytes / 64 - 1) << 10 | 31, 6 << 24 | (bytes / 2 - 1) << 12 | 16384 / pitch, colours, after
	.align 4
KINDS:
	KIND(2048, 32, 7 << 24 | 15 << 14, 2048)
	KIND(2048, 64, 7 << 24 | 255 << 14, 2048)
	KIND(2048, 64, 0, 0)
	KIND(512, 16, 7 << 24 | 15 << 14, 512)
	KIND(1024, 32, 7 << 24 | 255 << 14, 2048)
	KIND(2048, 64, 0, 0)

	.align 3
LOADING:                          # wait, wait, then the palette (or the two waits again, and begin there), and the texels
	.long 0xE6000000, 0, 0xE7000000, 0
PALETTE: .long 0, 0, 0, 0
TEXELS:  .long 0, 0, 0xF3000000, 0
LOADING_END:

	.bss
	.align 4
MODE_NOW: .ds.l 1                 # as in the records, -1: any
PLACE:   .ds.l 1                  # of the table, where it is
LAST:    .ds.l 1                  # and where it stops
	.align 4
MOVE:    .ds.b 16                 # DELTA, four times
HEADS:   .ds.b 64                 # a piece of the table: the first triangle of each chain, 0: none
VIEW:    .ds.b 32                 # the rotation's nine numbers; nearest distance; scale, whole and fraction; centre; screen's end
PLACES:  .ds.b 64                 # of the eight pieces of scenery
#ifdef R64_FIRST_GAMES
MODES:   .ds.b MODE * 10          # what sets up the hardware for each (8-9: 2-cycle doubled brightness)
#else
MODES:   .ds.b MODE * 8           # what sets up the hardware for each
#endif
HEADS_AT: .ds.l 1                 # the table, 0: no objects
READY_AT: .ds.l 1                 # and the triangles
VIEW_END:
ITEMS:   .ds.b HELD * 4 + 16
RECORDS: .ds.b RECORD * 2
OUTPUT:  .ds.b PRIMITIVE * 2      # one being sent while the next is written

	.text

#define items       s1            /* those still in main memory */
#define left        s2            /* how many to fetch */
#define item        s5            /* the next one here */
#define record      s6            /* the one at hand */
#define coming      s7            /* where the next is arriving */
#define this        k0            /* its item, 0: no more */
#define after       k1
#define texture     v1            /* the texels the hardware holds */
#define palette     fp
#define output      t8
#define held        t9            /* items here */

#define v_m         $v01
#define v_n         $v02          /* m33, nearest, scale (2), centre (2), end (2) */
#define v_place     $v03
#define v_x         $v04
#define v_y         $v05
#define v_z         $v06
#define v_xi        $v07
#define v_xf        $v08
#define v_yi        $v09
#define v_yf        $v10
#define v_zi        $v11
#define v_zf        $v12
#define v_di        $v13          /* sixteen times the distance, as a 32-bit number */
#define v_df        $v14
#define v_ri        $v15          /* its inverse */
#define v_rf        $v16
#define v_ti        $v17
#define v_tf        $v18
#define v_limits    $v19
#define v__         $v20

	# a0: view and all that follows it   a1: items   a2: how many   a3: from the game's screen to the picture, x and y
	# and a fifth word: the last place of the table already drawn, and the last to draw now
	.func Scene_Draw
Scene_Draw:
	sw a3, %lo(DELTA)
	sw a3, %lo(MOVE) + 0
	sw a3, %lo(MOVE) + 4
	sw a3, %lo(MOVE) + 8
	lw t0, CMD_ADDR(16, 20)
	sra t1, t0, 16
	andi t0, 0xFFFF
	sw t1, %lo(PLACE)
	sw t0, %lo(LAST)
	li t0, -1
	sw t0, %lo(MODE_NOW)
	move items, a1
	move left, a2
	move held, zero
	move after, zero
	move texture, zero
	move palette, zero
	li output, %lo(OUTPUT)
	li record, %lo(RECORDS) + RECORD
	li coming, %lo(RECORDS)
	move s0, a0
	li t0, DMA_SIZE(VIEW_END - VIEW, 1)
	jal DMAIn
	li s4, %lo(VIEW)
	lw t0, %lo(HEADS_AT)
	bnez t0, 1f
	lw t1, %lo(LAST)
	sw t1, %lo(PLACE)               # no objects: straight to the end, all the scenery is behind it
1:	jal Heads
	nop
	jal Fetch
	nop

Next:
	move t0, record
	move record, coming
	jal Fetch
	move coming, t0
	beqz this, Finished
	nop
	bltz this, Object
	andi t0, this, 7
	sll t0, 3
	li t1, %lo(VIEW)
	lqv v_m, 0x00,t1
	lqv v_n, 0x10,t1
	addiu t1, t0, %lo(PLACES)
	ldv v_place.e0, 0x00,t1
	ldv v_x.e0, 0x00,record
	ldv v_y.e0, 0x08,record
	ldv v_z.e0, 0x10,record
	li t1, %lo(LIMITS)
	vaddc v_x, v_x, v_place.e0
	lqv v_limits, 0x00,t1
	vaddc v_y, v_y, v_place.e1
	vaddc v_z, v_z, v_place.e2

	# turned: the sums have 12 bits of fraction; times 16, they have 16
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

	# nearer than half the distance to the screen (or behind) counts as just there: the original's rule
	vge v_zi, v_zi, v_n.e1
	vmrg v_zf, v_zf, vzero

	# the inverse: the hardware's, good to 9 bits, then one round of Newton's, which leaves it halved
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
	vrcph v_ri.e3, vzero.e0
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

	# times the distance to the screen, then onto it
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

	# outside, if every corner is beyond the same side
	li t5, 0xF
	vlt v__, v_x, vzero
	cfc2 t0, COP2_CTRL_VCC
	vge v__, v_x, v_n.e6
	cfc2 t1, COP2_CTRL_VCC
	vlt v__, v_y, vzero
	cfc2 t2, COP2_CTRL_VCC
	vge v__, v_y, v_n.e7
	cfc2 t3, COP2_CTRL_VCC
	andi t0, 0xF
	beq t0, t5, Next
	andi t1, 0xF
	beq t1, t5, Next
	andi t2, 0xF
	beq t2, t5, Next
	andi t3, 0xF
	beq t3, t5, Next
	li t0, %lo(VERTICES)

	vadd v_x, v_x, v_limits.e2
	vadd v_y, v_y, v_limits.e3
	ssv v_x.e0, 0,t0
	ssv v_y.e0, 2,t0
	ssv v_x.e1, 24,t0
	ssv v_y.e1, 26,t0
	ssv v_x.e2, 48,t0
	ssv v_y.e2, 50,t0
	ssv v_x.e3, 72,t0
	ssv v_y.e3, 74,t0
Colours:
	lw t1, 32(record)
	lw t2, 36(record)
	lw t3, 40(record)
	lw t4, 44(record)
	sw t1, 8 + VERTEX * 0(t0)
	sw t2, 8 + VERTEX * 1(t0)
	sw t3, 8 + VERTEX * 2(t0)
	sw t4, 8 + VERTEX * 3(t0)
	lw t1, 48(record)
	lw t2, 52(record)
	lw t3, 56(record)
	lw t4, 60(record)
	sw t1, 12 + VERTEX * 0(t0)
	sw t2, 12 + VERTEX * 1(t0)
	sw t3, 12 + VERTEX * 2(t0)
	sw t4, 12 + VERTEX * 3(t0)

	lhu t4, 26(record)              # how to draw it: first, the mode
	lw t1, %lo(MODE_NOW)
#ifdef R64_FIRST_GAMES
	andi t4, 0x78
#else
	andi t4, 0x38
#endif
	beq t4, t1, Same_mode
	sll t1, t4, 1
	sw t4, %lo(MODE_NOW)
	addu s4, t1, t4                 # 24 bytes each
	addiu s4, %lo(MODES)
	jal RDPQ_Send
	addiu s3, s4, MODE
Same_mode:
	lhu t4, 26(record)              # the triangle's command: has it a texture, and in which tile
	andi t0, t4, 0x200
	beqz t0, Draw
	lw t1, 28(record)
	beq t1, texture, Draw
	andi t2, t4, 7
	move texture, t1
	sll t2, 4
	lw t3, %lo(KINDS) + 0(t2)
	lw t4, %lo(KINDS) + 4(t2)
	sw t1, %lo(TEXELS) + 4
	sw t3, %lo(TEXELS) + 0
	sw t4, %lo(TEXELS) + 12
	lw t3, %lo(KINDS) + 8(t2)
	lw t4, %lo(KINDS) + 12(t2)
	beqz t3, Same_palette
	lhu t5, 24(record)
	srl t5, 1
	li t6, 0x7FFF                   # this one is to be loaded always
	beq t5, t6, 1f
	xor t5, t3
	beq t5, palette, Same_palette
1:	move palette, t5
	addu t4, t1
	lui t5, 0xFD10                  # SET_TEXTURE_IMAGE, 16-bit texels, 256 across
	ori t5, 255
	sw t5, %lo(PALETTE) + 0
	sw t4, %lo(PALETTE) + 4
	lui t5, 0xF000                  # LOAD_TLUT
	sw t5, %lo(PALETTE) + 8
	sw t3, %lo(PALETTE) + 12
	j Load
	li s4, %lo(LOADING)
Same_palette:
	lui t5, 0xE600
	sw t5, %lo(PALETTE) + 0
	sw zero, %lo(PALETTE) + 4
	lui t5, 0xE700
	sw t5, %lo(PALETTE) + 8
	sw zero, %lo(PALETTE) + 12
	li s4, %lo(PALETTE)
Load:
	jal RDPQ_Send
	li s3, %lo(LOADING_END)

Draw:
	li a1, %lo(VERTICES) + VERTEX * 0
	li a2, %lo(VERTICES) + VERTEX * 1
	jal Triangle
	li a3, %lo(VERTICES) + VERTEX * 2
	lhu t0, 24(record)
	andi t0, 1
	beqz t0, Next
	li a1, %lo(VERTICES) + VERTEX * 3
	li a2, %lo(VERTICES) + VERTEX * 1
	li ra, Next
	li a3, %lo(VERTICES) + VERTEX * 2
	# fallthrough: and from there to Next

Triangle:
	lhu a0, 26(record)
	andi a0, 0xFF07
	move s3, output
	li t0, %lo(OUTPUT)
	beq output, t0, 1f
	addiu output, PRIMITIVE
	move output, t0
1:	j RDPQ_Triangle_Send_Async
	li v0, 2                        # no side is the back

	# a triangle of an object: it only has to be moved to where the picture is being drawn
Object:
	li t0, %lo(MOVE)
	lqv v_y, 0x00,t0
	ldv v_x.e0, 16,record
	llv v_x.e4, 44,record
	li t0, %lo(VERTICES)
	vaddc v_x, v_x, v_y
	vadd v__, vzero, vzero          # no carry left over
	slv v_x.e0, VERTEX * 0,t0
	slv v_x.e2, VERTEX * 1,t0
	j Colours
	slv v_x.e4, VERTEX * 2,t0

Finished:
	jal_and_j RDPQ_Triangle_Send_End, RSPQ_Loop

RDPQ_Triangle_Clip:               # never: no corner says so
RDPQ_Triangle_Cull:
	jr ra
	nop
	.endfunc

	# The piece of the table with the place where we are.
	.func Heads
Heads:
	lw s0, %lo(HEADS_AT)
	lw t0, %lo(PLACE)
	beqz s0, JrRa
	srl t0, 5                       # (before the first one, -1, whatever comes is not looked at)
	sll t0, 6
	addu s0, t0
	li t0, DMA_SIZE(64, 1)
	j DMAIn
	li s4, %lo(HEADS)
	.endfunc

	# The item that was next is now this one, and its record is here; the one after it is chosen and sent for.
	# What is next: the rest of the chain, the scenery up to this place, or whatever the next places have.
	.func Fetch
Fetch:
	move t3, ra
	move this, after
	bgez this, Scenery
	move after, zero
1:	mfc0 t0, COP0_DMA_BUSY          # an object's triangle: which is the next in its chain, it says itself
	bnez t0, 1b
	nop
	lw t4, 60(record)
	bnez t4, Chain
	nop
Scenery:
	li t5, 0x7FFFFFFF               # the place of the next item
	blez left, Places
	nop
	bnez held, 1f
	move s0, items
	li t0, DMA_SIZE(HELD * 4 + 8, 1)
	jal DMAIn
	li s4, %lo(ITEMS)
	addiu items, HELD * 4
	move item, s4                   # (4 bytes on, if they do not start at a multiple of 8)
	li held, HELD
1:	lw t6, 0(item)
	srl t5, t6, 21                  # its eleven bits: eight at the top, three after the number of the piece
	andi t5, 0x7F8
	srl t0, t6, 3
	andi t0, 7
	or t5, t0
Places:
	lw t1, %lo(PLACE)
	lw t2, %lo(LAST)
	ble t5, t1, Item
	nop
2:	beq t1, t2, Nothing
	addiu t1, 1
	andi t0, t1, 31
	bnez t0, 3f
	sll t0, 1
	sw t1, %lo(PLACE)
	jal Heads
	nop
	lw t1, %lo(PLACE)
	lw t2, %lo(LAST)
	move t0, zero
3:	lhu t4, %lo(HEADS)(t0)
	bnez t4, 4f
	nop
	bgt t5, t1, 2b
	nop
	sw t1, %lo(PLACE)
Item:
	addiu item, 4
	addiu held, -1
	addiu left, -1
	li t0, 0x00FFFFC7               # without the place
	and after, t6, t0
	srl s0, after, 3
	sll s0, 3
	li t0, DMA_SIZE(RECORD, 1)
	b Send_for
	move s4, coming
Nothing:
	b Arrived
	sw t2, %lo(PLACE)
4:	sw t1, %lo(PLACE)
Chain:
	addiu t4, -1                    # they count from 1
	sll t0, t4, 5
	sll t4, 4
	addu t4, t0
	lw s0, %lo(READY_AT)
	addu s0, t4
	li after, 0x80000000
	li t0, DMA_SIZE(READY, 1)
	addiu s4, coming, RECORD - READY
Send_for:
	jal DMAInAsync
	nop
Arrived:
5:	mfc0 t0, COP0_DMA_FULL          # the hardware holds two transfers: once this one is no longer waiting, those before are done
	bnez t0, 5b
	nop
	jr t3
	nop
	.endfunc

#include <rsp_rdpq.inc>
