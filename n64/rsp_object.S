# The geometry of one object, on the console's second processor (docs/09, "The objects too").
#
# The main processor says which model, in which pose or between which two, and where (ObjectCall in
# runtime/r64.h). Here the corners are put together, turned and projected, eight at a time, and stay in this
# processor's memory. Then the triangles: those that face away or fall outside the screen are dropped, and
# the rest written to main memory ready but for one thing, their turn: each joins the chain of its place in
# the picture's table, as in the original. rsp_scene.S follows the chains when the picture is drawn.
#
# The sums are those of rsp_scene.S.
#
# R64_SECOND_GAME: that game's models are in units eight times bigger, its triangles go in the table by the sum
# of their depths over 32, and are left out if a corner is behind (docs/12).

# Objects reflected in water come twice, as any object, and with a height (CUT): of each triangle only what is over it
# is drawn. One that crosses it is cut here, on the screen: for each of the two edges that cross, how far along it that
# is, from the heights of its ends; and by that share place, colour and texture change. What is left has three corners
# or four, two triangles. The heights and what this needs go in the room of the corners an object like that cannot have:
# CUT_CORNERS (r64.h too) is the most.

# Objects that fade (FADE) have a fog for each corner, by its depth (DARK_FROM in r64.h). The depths kept for the table are
# those times two thirds (OBJECT_THIRD), and serve: nothing more is kept, and the sum is made for each triangle that is seen.

# The lights that are drawn on a layer (LIGHT) say as well which squares of it their triangles touch, in LIT: a bit for each 32 dots
# across, 16 for each 8 lines. rsp_light.S then adds no others to the picture (docs/09, "The heaviest seconds").

#include <rsp_queue.inc>

	.set noreorder
	.set at

#define CORNERS     448           /* OBJECT_CORNERS in r64.h */
#define RECORD      48            /* a triangle ready to be drawn */
#define FACE        20            /* ObjectFace */
#define FACES_HELD  16            /* brought in at a time */
#define EIGHT       24            /* eight corners of a pose */

/* 0xC00 and 0x800 of r64.h, as DEPTH has them: times 0x555 over 2,048 */
#define DARK_FROM   2047
#define FADES_IN    1365
#define FADED_AT    (DARK_FROM + FADES_IN)

#ifdef R64_SECOND_GAME
#define UNITS       K1024         /* a byte comes in times 128 */
#define DEPTHS      4
#else
#define UNITS       K8192
#define DEPTHS      6
#endif

	.data
	RSPQ_BeginOverlayHeader
		RSPQ_DefineCommand Object_Draw, 4
	RSPQ_EndOverlayHeader
	RSPQ_BeginSavedState
NUMBER:  .half 0                  # of the last triangle written for this picture, from 1
	RSPQ_EndSavedState

	.align 4
LIMITS:  .half -4096, 4092, 1024 * 4, 512 * 4, FADED_AT, 48, FADES_IN, 0 # where the original cuts a place on the screen, in quarters of a pixel; from what size it draws no triangle; and what fades: where it no longer does, 65,536 over FADES_IN, FADES_IN
MASK:    .half 0, 0, 0, -1, 0, 0, 0, -1 # what the fog changes of two colours: the zeros are written for each texture

	.bss
	.align 4
OBJECT:  .ds.b 112                # as object_draw in draw.c writes it
#define BASES       OBJECT + 0x30
#define SIDE        OBJECT + 0x38
#define SCREEN      OBJECT + 0x3C
#define POSES       OBJECT + 0x40
#define FACES_AT    OBJECT + 0x48
#define TEXTURES    OBJECT + 0x4C
#define HEADS_AT    OBJECT + 0x50
#define RECORDS     OBJECT + 0x54
#define N_EIGHTS    OBJECT + 0x58
#define N_FACES     OBJECT + 0x5C
#define FIRST       OBJECT + 0x62
#define LIGHT       OBJECT + 0x60 /* 0, or 1, and 2 more if the picture is 640 wide. What follows is in the room of UP, for there is no water then */
#define LIT_AT      OBJECT + 0x68
#define LIT_DOWN    OBJECT + 0x6C /* how far down the picture begins, in quarters of a line */
#define MOST        OBJECT + 0x66 /* triangles there is room for */
#define UP          OBJECT + 0x68 /* three numbers, of 4,096 */
#define FADE        OBJECT + 0x6E
#define NEAREST     OBJECT + 0x1E /* the least that a corner's depth counts for, as DEPTH has it; 0: the textures as the original's, by nobody's depth */
#define FOG         OBJECT + 0x2E /* not zero, if it fades */
PLACE:   .ds.b CORNERS * 4        # on the screen: x, y
DEPTH:   .ds.b CORNERS * 2        # times 32 thirds of what the table's places take: see average
POSE_1:                           # the corners of both poses while they are needed, then:
FACES:   .ds.b FACE * FACES_HELD
FACES_END:
HEADS:   .ds.b 64                 # a piece of the table: the last triangle that joined each place
TEXTURE: .ds.b 32                 # the last one needed
OUTPUT:  .ds.b RECORD * 4         # triangles on their way out
OUTPUT_END:
#ifndef R64_FIRST_GAMES
LIT:     .ds.b 64
#endif
#define POSE_2      POSE_1 + EIGHT * 4
#define CUT         OBJECT + 0x64
#define CUT_CORNERS 296
#define HEIGHT      PLACE + CUT_CORNERS * 4   /* of each corner over the water, 16 bits */
#define VERT        DEPTH + CUT_CORNERS * 2   /* the triangle to cut and the two new corners, 16 bytes each: colour, place, texture, height */
#define ALONE       VERT + 80                 /* which corner is alone on its side (0, 16, 32), and whether that is the side seen */
#define ALONE_SEEN  VERT + 84
#define TOO_BIG     VERT + 92                 /* the triangle at hand is bigger than the original's hardware draws */
#define CUTTING     VERT + 88                 /* the triangle at hand crosses it: 1, or the corner for its second one, plus 1 */

	.text

#define from_1      s1
#define from_2      s2
#define eights      s3
#define to_place    s5
#define to_depth    s6
#define here        t8
#define to_height   s7
#define height_step k0

#define v_m         $v01
#define v_n         $v02          /* m33, nearest, scale (2), centre (2) */
#define v_t         $v03          /* where it is (3), origin of its corners (3), average, fog */
#define v_limits    $v04
#define v_ones      $v05
#define v_1         $v06
#define v_2         $v07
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
#define v_up        $v24          /* UP */
#define v_d         $v24          /* among the triangles: the depths of the one at hand, and the least of them */
#define v_least     $v25

	.func Object_Draw
Object_Draw:
	move s0, a0
	li t0, DMA_SIZE(112, 1)
	jal DMAIn
	li s4, %lo(OBJECT)
	lhu t0, %lo(FIRST)
	beqz t0, Corners
	lw s0, %lo(HEADS_AT)

	# the first of a picture: an empty table
	li t0, %lo(PLACE)
1:	sqv vzero, 0x00,t0
	addiu t0, 16
	li t1, %lo(PLACE) + 512
	bne t0, t1, 1b
	nop
	li t3, 8
2:	li t0, DMA_SIZE(512, 1)
	jal DMAOut
	li s4, %lo(PLACE)
	addiu t3, -1
	bnez t3, 2b
	addiu s0, 512
	sh zero, %lo(NUMBER)

Corners:
	li t0, %lo(OBJECT)
	lqv v_m, 0x00,t0
	lqv v_n, 0x10,t0
	lqv v_t, 0x20,t0
	li t0, %lo(LIMITS)
	lqv v_limits, 0x00,t0
	li t0, %lo(OBJECT)
	lqv v_up, 0x60,t0
	vor v_ones, vzero, K1
	vadd v__, vzero, vzero          # no carry left over
	lw from_1, %lo(POSES) + 0
	lw from_2, %lo(POSES) + 4
	lw eights, %lo(N_EIGHTS)
	li to_place, %lo(PLACE)
	li to_depth, %lo(DEPTH)
	lhu t0, %lo(CUT)
	li to_height, %lo(TEXTURE)      # to nowhere
	beqz t0, More_corners
	li height_step, 0
	li to_height, %lo(HEIGHT)
	li height_step, 16

More_corners:
	move s0, from_1
	li s4, %lo(POSE_1)
	jal DMAInAsync
	li t0, DMA_SIZE(EIGHT * 4, 1)
	move s0, from_2
	li s4, %lo(POSE_2)
	jal DMAIn
	li t0, DMA_SIZE(EIGHT * 4, 1)
	addiu from_1, EIGHT * 4
	addiu from_2, EIGHT * 4
	li here, %lo(POSE_1)

Eight:
	# a corner: the sum of the two poses' (the same one twice, if there is only one), times 16, from the object's origin
	luv v_1, 0x00,here
	luv v_2, EIGHT * 4 + 0x00,here
	vmudm v__, v_1, UNITS
	luv v_1, 0x08,here
	vmadm v__, v_2, UNITS
	luv v_2, EIGHT * 4 + 0x08,here
	vmadh v_x, v_ones, v_t.e3
	vmudm v__, v_1, UNITS
	luv v_1, 0x10,here
	vmadm v__, v_2, UNITS
	luv v_2, EIGHT * 4 + 0x10,here
	vmadh v_y, v_ones, v_t.e4
	vmudm v__, v_1, UNITS
	vmadm v__, v_2, UNITS
	vmadh v_z, v_ones, v_t.e5
	vmudh v__, v_x, v_up.e4         # over the water, whose up may not be the object's
	vmadh v__, v_y, v_up.e5
	vmadh v__, v_z, v_up.e6
	vsar v_xf, COP2_ACC_MD
	vsar v_xi, COP2_ACC_HI
	vmudn v_xf, v_xf, K16
	vmadh v_1, v_xi, K16
	vsub v_1, v_1, v_n.e6
	sqv v_1, 0x00,to_height
	addu to_height, height_step

	# turned, and moved to its place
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
	vadd v_xi, v_xi, v_t.e0
	vadd v_yi, v_yi, v_t.e1
	vadd v_zi, v_zi, v_t.e2

	# how far, as the table counts it
	vge v_1, v_zi, vzero
	vmudm v_1, v_1, v_t.e6
	sqv v_1, 0x00,to_depth

	# the rest as in rsp_scene.S: not nearer than half the distance to the screen; the inverse, with a round of Newton's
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

	addiu here, EIGHT
	addiu eights, -1
	addiu to_depth, 16
	ssv v_x.e0, 0,to_place
	ssv v_y.e0, 2,to_place
	ssv v_x.e1, 4,to_place
	ssv v_y.e1, 6,to_place
	ssv v_x.e2, 8,to_place
	ssv v_y.e2, 10,to_place
	ssv v_x.e3, 12,to_place
	ssv v_y.e3, 14,to_place
	ssv v_x.e4, 16,to_place
	ssv v_y.e4, 18,to_place
	ssv v_x.e5, 20,to_place
	ssv v_y.e5, 22,to_place
	ssv v_x.e6, 24,to_place
	ssv v_y.e6, 26,to_place
	ssv v_x.e7, 28,to_place
	ssv v_y.e7, 30,to_place
	blez eights, Triangles
	addiu to_place, 32
	li t0, %lo(POSE_2)
	bne here, t0, Eight
	nop
	j More_corners
	nop

#undef from_1
#undef from_2
#undef eights
#undef to_place
#undef to_depth
#undef here
#undef to_height
#undef height_step
#define more        s1            /* triangles still in main memory: where */
#define left        s2            /* how many to go */
#define face        s3            /* the one at hand */
#define how         s5
#define output      s6
#define record      s7            /* where it goes */
#define number      k0
#define piece       k1            /* which 64 bytes of the table are here */
#define texture     t8
#define signs       t9
#define screen      fp
#define slot        v1
#define xy_1        a1
#define xy_2        a2
#define xy_3        a3

#define v_a         $v06
#define v_b         $v07
#define v_c         $v08
#define v_ab        $v09
#define v_ac        $v10
#define v_ba        $v11
#define v_hi        $v12
#define v_lo        $v13
#define v_far       $v14
#define v_mask      $v15
#define v_num       $v16
#define v_fog       $v17          /* the fog of the three corners: in each half, the first and the second for the first two (.h0), and the third (.h1) */

Triangles:
	lw more, %lo(FACES_AT)
	lw left, %lo(N_FACES)
	li face, %lo(FACES_END)
	li output, %lo(OUTPUT)
	lhu number, %lo(NUMBER)
	li piece, -1
	vor v_fog, vzero, v_t.e7        # the same for all, unless it fades
	li texture, -1
	li signs, 0x80008000
	lw screen, %lo(SCREEN)
	sll t0, number, 5               # 48 bytes each
	sll t1, number, 4
	addu t0, t1
	lw record, %lo(RECORDS)
	addu record, t0
#ifndef R64_FIRST_GAMES
	lhu t0, %lo(LIGHT)
	beqz t0, Next
	li t0, DMA_SIZE(64, 1)
	lw s0, %lo(LIT_AT)
	jal DMAIn
	li s4, %lo(LIT)
#endif

Next:
	beqz left, Finished
	li t0, %lo(FACES_END)
	bne face, t0, 1f
	addiu left, -1
	move s0, more
	addiu more, FACE * FACES_HELD
	li t0, DMA_SIZE(FACE * FACES_HELD, 1)
	jal DMAIn
	li s4, %lo(FACES)
	li face, %lo(FACES)
1:
	lhu t4, 0(face)
	lhu t5, 2(face)
	lhu t6, 4(face)
	lhu how, 6(face)
	lw xy_1, %lo(PLACE)(t4)
	lw xy_2, %lo(PLACE)(t5)
	lw xy_3, %lo(PLACE)(t6)

	# outside, if every corner is beyond the same side. Both coordinates in one subtraction
	and t0, xy_1, xy_2
	and t0, xy_3
	subu t1, xy_1, screen
	subu t2, xy_2, screen
	or t1, t2
	subu t2, xy_3, screen
	or t1, t2
	nor t1, zero
	or t0, t1
	and t0, signs
	bnez t0, Drop
#ifndef R64_FIRST_GAMES
	# so wide or so tall that the original's hardware leaves it out? (a flame near the camera, over the whole screen)
	addiu t0, t4, %lo(PLACE)
	llv v_a.e0, 0,t0
	addiu t0, t5, %lo(PLACE)
	llv v_b.e0, 0,t0
	addiu t0, t6, %lo(PLACE)
	llv v_c.e0, 0,t0
	vsub v_ab, v_a, v_b
	vsub v_ac, v_a, v_c
	vsub v_ba, v_b, v_c
	li t0, %lo(LIMITS) + 4
	ldv v_hi.e0, 0,t0
	vabs v_ab, v_ab, v_ab
	vabs v_ac, v_ac, v_ac
	vabs v_ba, v_ba, v_ba
	vge v_ab, v_ab, v_ac
	vge v_ab, v_ab, v_ba
	vge v__, v_ab, v_hi
	lhu t1, %lo(CUT)
	cfc2 t0, COP2_CTRL_VCC
	beqz t1, 1f
	andi t0, 3
	sw t0, %lo(TOO_BIG)             # one that crosses the water may be: the original cuts it first (a beach goes on under the sea)
	li t0, 0
1:	bnez t0, Drop
#endif
	andi t0, how, 1                 # FACE_ONE_SIDED
	beqz t0, Seen

	# which way does it face?
	addiu t0, t4, %lo(PLACE)
	llv v_a.e0, 0,t0
	addiu t0, t5, %lo(PLACE)
	llv v_b.e0, 0,t0
	addiu t0, t6, %lo(PLACE)
	llv v_c.e0, 0,t0
	vsub v_ab, v_b, v_a
	vsub v_ac, v_c, v_a
	vsub v_ba, v_a, v_b
	vmudh v__, v_ab, v_ac.e1
	vmadh v__, v_ac, v_ba.e1
	vsar v_hi, COP2_ACC_HI
	vsar v_lo, COP2_ACC_MD
	lw t2, %lo(SIDE)
	sll t3, how, 30                 # FACE_TURNED
	xor t2, t3
	mfc2 t0, v_hi.e0
	mfc2 t1, v_lo.e0
	xor t2, t0
	bltz t2, Drop
	or t0, t1
	beqz t0, Drop
Seen:
	lhu t0, %lo(MOST)
	beq number, t0, Drop
	lhu t0, %lo(CUT)
	beqz t0, Placed                 # and nothing written: without CUT the depths of a big model's corners are there
	li v0, 0                        # with CUT: not one to be cut, for now

	srl t0, t4, 1
	srl t1, t5, 1
	srl t2, t6, 1
	lh t0, %lo(HEIGHT)(t0)
	lh t1, %lo(HEIGHT)(t1)
	lh t2, %lo(HEIGHT)(t2)
	sw t0, %lo(VERT) + 12
	sw t1, %lo(VERT) + 28
	sw t2, %lo(VERT) + 44
	slt t0, zero, t0
	slt t1, zero, t1
	slt t2, zero, t2
	addu t3, t0, t1
	addu t3, t2                     # how many are over it
	beqz t3, Drop
	li a0, 3
	bne t3, a0, 1f
	nop
#ifndef R64_FIRST_GAMES
	lw t0, %lo(TOO_BIG)
	bnez t0, Drop
	nop
#endif
	j Whole
	nop
1:	andi t3, 1                      # one: it is alone. Two: the other is
	sw t3, %lo(ALONE_SEEN)
	li v0, 32
	beq t2, t3, 1f                  # the third is the one unlike the rest, if it is as the one alone has to be
	nop
	li v0, 16
	beq t1, t3, 1f
	nop
	li v0, 0
1:	sw v0, %lo(ALONE)
	li v0, 1
Whole:
	sw v0, %lo(CUTTING)
Placed:
#ifndef R64_FIRST_GAMES
	lhu t0, %lo(LIGHT)
	beqz t0, Not_light
	vlt v_ab, v_a, v_b              # the squares of the layer under it, and a dot more on each side
	vlt v_ab, v_ab, v_c
	vge v_ac, v_a, v_b
	vge v_ac, v_ac, v_c
	mfc2 a0, v_ab.e0
	mfc2 v0, v_ac.e0
	andi t0, 2
	beqz t0, 1f
	lh t0, %lo(LIT_DOWN)
	sra t1, a0, 2                   # 5 dots for 4
	addu a0, t1
	sra t1, v0, 2
	addu v0, t1
1:	mfc2 t1, v_ab.e1
	mfc2 t2, v_ac.e1
	addu t1, t0
	addu t2, t0
	addiu a0, -4
	addiu v0, 4
	addiu t1, -4
	addiu t2, 4
	bltz v0, Not_light
	sra a0, 7
	bltz t2, Not_light
	sra v0, 7
	bgez a0, 1f
	sra t1, 5
	li a0, 0
1:	bgez t1, 1f
	sra t2, 5
	li t1, 0
1:	slti t0, a0, 16
	beqz t0, Not_light
	slti t0, v0, 16
	bnez t0, 1f
	slti t0, t2, 32
	li v0, 15
1:	bnez t0, 1f
	li t3, 2
	li t2, 31
1:	sllv t3, t3, v0
	li t0, 1
	sllv t0, t0, a0
	subu t3, t0                     # from its first column to its last
	subu t2, t1                     # how many rows, less one
	bltz t2, Not_light
	sll t1, 1
2:	lhu t0, %lo(LIT)(t1)
	or t0, t3
	sh t0, %lo(LIT)(t1)
	addiu t1, 2
	bgtz t2, 2b
	addiu t2, -1
Not_light:
#endif

	# its place in the table
	srl t4, 1
	srl t5, 1
	srl t6, 1
	lhu t4, %lo(DEPTH)(t4)
	lhu t5, %lo(DEPTH)(t5)
	lhu t6, %lo(DEPTH)(t6)
#ifdef R64_SECOND_GAME
	beqz t4, Drop
	nop
	beqz t5, Drop
	nop
	beqz t6, Drop
	nop
#endif
#ifndef R64_FIRST_GAMES
	lhu t0, %lo(FADE)
	beqz t0, 1f
	slti t1, t4, DARK_FROM + 1
	slti t2, t5, DARK_FROM + 1
	slti t3, t6, DARK_FROM + 1
	and t1, t2
	and t1, t3
	bnez t1, Drop                   # nothing left of any corner's colour
	mtc2 t4, v_fog.e0
	mtc2 t5, v_fog.e4
	mtc2 t6, v_fog.e1
	vor v_hi, vzero, v_limits.e4
	vsub v_fog, v_hi, v_fog
	vge v_fog, v_fog, vzero
	vlt v_fog, v_fog, v_limits.e6
	vmudn v_fog, v_fog, v_limits.e5
1:
#endif
	addu t7, t4, t5                 # (the three are kept: for the texture, below)
	addu t7, t6
	srl t7, DEPTHS
	andi t0, how, 8                 # FACE_BASE_2
	srl t0, 1
#ifndef R64_FIRST_GAMES
	lh slot, %lo(BASES)(t0)
	lh t1, %lo(BASES) + 2(t0)       # the nearest place: for the far side of a polished thing, short of the table's end
	subu slot, t7
	bgez slot, 2f
	subu t0, slot, t1
	move slot, zero
	move t0, zero
2:	blez t0, 3f
	srl t3, slot, 5
	move slot, t1
#else
	lw slot, %lo(BASES)(t0)
	subu slot, t7
	bgez slot, 2f
	addiu t0, slot, -0x7FF
	move slot, zero
	move t0, zero
2:	blez t0, 3f
	srl t3, slot, 5
	li slot, 0x7FF
#endif
	li t3, 0x7FF >> 5
3:	beq t3, piece, 5f
	sll s0, piece, 6
	bltz piece, 4f
	lw t1, %lo(HEADS_AT)
	addu s0, t1
	li t0, DMA_SIZE(64, 1)
	jal DMAOutAsync
	li s4, %lo(HEADS)
	lw t1, %lo(HEADS_AT)
4:	move piece, t3
	sll s0, piece, 6
	addu s0, t1
	li t0, DMA_SIZE(64, 1)
	jal DMAIn
	li s4, %lo(HEADS)
5:
	addiu number, 1
	andi t0, slot, 31
	sll t0, 1
	lhu t1, %lo(HEADS)(t0)
	sh number, %lo(HEADS)(t0)
	sw t1, 44(output)

	srl t3, how, 5
	beq t3, texture, 6f
	sll s0, t3, 5
	move texture, t3
	lw t1, %lo(TEXTURES)
	addu s0, t1
	li t0, DMA_SIZE(32, 1)
	jal DMAIn
	li s4, %lo(TEXTURE)
	lw t0, %lo(TEXTURE) + 0x14      # all ones, or zero for light: there the fog takes from the amount (the fourth value), not from the colour
	lw t1, %lo(TEXTURE) + 0x10
	sw t0, %lo(MASK) + 0
	sh t0, %lo(MASK) + 4
	sw t0, %lo(MASK) + 8
	sh t0, %lo(MASK) + 12
	sw t1, %lo(TEXTURE) + 0x14      # the fog's colour twice: two corners are mixed at a time
6:
#ifndef R64_FIRST_GAMES
	# For its texture (docs/15, "Textures that do not bend"), how near each corner is beside the nearest of the three: twelve bits for
	# each of the other two, in what is free of a record. The nearest goes first (v0: in bytes, which colour changes places with the first's)
	lw t1, %lo(TEXTURE) + 24
	lhu t0, %lo(NEAREST)
	andi t1, 0x200                  # has it one?
	beqz t1, Flat
	srl t1, t6, 7                   # all three much the same?
	subu t2, t4, t6
	addu t2, t1
	subu t3, t5, t6
	addu t3, t1
	sll t1, 1
	sltu t2, t2, t1
	sltu t3, t3, t1
	beqz t0, Flat
	and t2, t3
	bnez t2, Flat
	mtc2 t4, v_d.e0
	mtc2 t5, v_d.e1
	mtc2 t6, v_d.e2
	mtc2 t0, v_d.e4
	vge v_d, v_d, v_d.e4
	vrcp v_rf.e0, v_d.e0            # 2 to the 31st over each
	vrcph v_ri.e0, v_d.e0
	vrcp v_rf.e1, v_d.e1
	vrcph v_ri.e1, v_d.e1
	vlt v_least, v_d, v_d.e1
	vrcp v_rf.e2, v_d.e2
	vrcph v_ri.e2, v_d.e2
	vlt v_least, v_least, v_d.e2
	vmudn v__, v_rf, v_least.e0
	vmadh v_ri, v_ri, v_least.e0    # and times the least: of 32,768
	mfc2 t1, v_ri.e0
	mfc2 t4, v_ri.e1
	mfc2 t5, v_ri.e2
	slt t0, t1, t4
	bnez t0, 1f
	slt t0, t1, t5
	beqz t0, 3f
	li v0, 0
2:	move t5, t1
	b 3f
	li v0, 8
1:	slt t0, t4, t5
	bnez t0, 2b
	nop
	move t4, t1
	li v0, 4
3:	addiu t4, 4                     # to the nearest of 4,096 parts, all of them being 0
	addiu t5, 4
	sll a0, t4, 1
	andi a0, 0xFFF0
	srl t0, t5, 3
	andi t0, 15
	or a0, t0
	srl t5, 7
	b 4f
	sll t5, 24
Flat:
	li v0, 0
	li a0, 0
	li t5, 0
4:
	sh a0, 44(output)
#endif
	lw t0, 8(face)
	lw t1, 12(face)
	lw t2, 16(face)
	sw t0, 16(output)
	sw t1, 20(output)
	sw t2, 24(output)
	lhu t0, %lo(FOG)
	beqz t0, 7f
	andi t0, how, 4                 # FACE_NO_FOG
	bnez t0, 7f
	li t0, %lo(TEXTURE)
	luv v_far, 0x10,t0
	li t0, %lo(MASK)
	lqv v_mask, 0,t0
	luv v_a, 0x10,output
	luv v_b, 0x18,output
	vsub v_ab, v_far, v_a
	vsub v_ba, v_far, v_b
	vand v_ab, v_ab, v_mask
	vand v_ba, v_ba, v_mask
	vmudm v_ab, v_ab, v_fog.h0
	vmudm v_ba, v_ba, v_fog.h1
	vadd v_a, v_a, v_ab
	vadd v_b, v_b, v_ba
	suv v_a, 0x10,output
	suv v_b, 0x18,output
7:
#ifndef R64_FIRST_GAMES
	lw t0, %lo(TEXTURE) + 24
	andi t0, 0x1000                 # light: its amounts are doubled now, no more than all of it (LATER in draw.c)
	beqz t0, 8f
	li t0, 0x88
	luv v_a, 0x10,output
	luv v_b, 0x18,output
	vadd v_ab, v_a, v_a
	vadd v_ba, v_b, v_b
	ctc2 t0, COP2_CTRL_VCC
	vmrg v_a, v_ab, v_a
	vmrg v_b, v_ba, v_b
	suv v_a, 0x10,output
	suv v_b, 0x18,output
8:
#endif
	lw t0, %lo(TEXTURE) + 0
	lw t1, %lo(TEXTURE) + 4
	lw t2, %lo(TEXTURE) + 8
	lw t3, %lo(TEXTURE) + 12
	lw t4, %lo(TEXTURE) + 24
	sw xy_1, 0(output)
	sw xy_2, 4(output)
	sw t4, 8(output)
#ifndef R64_FIRST_GAMES
	or t3, t5
#endif
	sw t3, 12(output)
	sw xy_3, 28(output)
	sw t0, 32(output)
	sw t1, 36(output)
	sw t2, 40(output)
	lhu t4, %lo(CUT)
#ifdef R64_FIRST_GAMES
	beqz t4, Send
#else
	beqz t4, Nearest_first
#endif
	lw t4, %lo(CUTTING)
	bnez t4, Cut
	nop
#ifndef R64_FIRST_GAMES
Nearest_first:
	beqz v0, Send
	addu t4, output, v0
	lw t3, 16(output)               # the colours, and the texture's places
	lw t5, 16(t4)
	sw t0, 32(t4)
	sw t3, 16(t4)
	sw t5, 16(output)
	andi t5, v0, 4
	bnez t5, 1f
	nop
	sw t2, 32(output)
	sw xy_3, 0(output)
	b Send
	sw xy_1, 28(output)
1:	sw t1, 32(output)
	sw xy_2, 0(output)
	sw xy_1, 4(output)
#endif
Send:
	move s0, record
	addiu record, RECORD
	li t0, DMA_SIZE(RECORD, 1)
	jal DMAOutAsync
	move s4, output
	addiu output, RECORD
	li t0, %lo(OUTPUT_END)
	bne output, t0, 8f
	lhu t0, %lo(CUT)
	li output, %lo(OUTPUT)
8:	beqz t0, Drop
	lw t0, %lo(CUTTING)
	bnez t0, More_of_it
	nop
Drop:
	j Next
	addiu face, FACE

	# what is seen of a triangle that crosses the water. The record has it whole: its corners out of there first
Cut:
#ifndef R64_FIRST_GAMES
	sh zero, 44(output)             # and its texture by nobody's depth
	sb zero, 12(output)
#endif
	sw xy_1, %lo(VERT) + 4
	sw xy_2, %lo(VERT) + 20
	sw xy_3, %lo(VERT) + 36
	sw t0, %lo(VERT) + 8
	sw t1, %lo(VERT) + 24
	sw t2, %lo(VERT) + 40
	lw t0, 16(output)
	lw t1, 20(output)
	lw t2, 24(output)
	sw t0, %lo(VERT) + 0
	sw t1, %lo(VERT) + 16
	sw t2, %lo(VERT) + 32
	lw v0, %lo(ALONE)
	li a0, 0
	bnez v0, 1f
	li t4, 32
	li a0, 16
1:	addiu t0, v0, -32
	bnez t0, 1f
	nop
	li t4, 16
1:	# v0 alone, a0 and t4 the other two, in their order: the diagonal of what has four corners goes as in the game
	lw t0, %lo(VERT) + 12(v0)
	lw t1, %lo(VERT) + 12(a0)
	lw t2, %lo(VERT) + 12(t4)
	subu t1, t0, t1                 # the whole of each edge, with the sign of the part
	subu t2, t0, t2
	bgez t0, 1f
	nop
	subu t0, zero, t0
	subu t1, zero, t1
	subu t2, zero, t2
1:	mtc2 t0, v_num.e0
	mtc2 t0, v_num.e1
	mtc2 t1, v_lo.e0
	mtc2 t2, v_lo.e1
	vrcph v_ri.e0, vzero.e0         # 2 to the 31st over each
	vrcpl v_rf.e0, v_lo.e0
	vrcph v_ri.e0, vzero.e0
	vrcpl v_rf.e1, v_lo.e1
	vrcph v_ri.e1, vzero.e0
	vmudm v__, v_num, v_rf
	vmadh v_num, v_num, v_ri        # the share, of 32,768
	addiu t0, v0, %lo(VERT)
	addiu t1, a0, %lo(VERT)
	addiu t2, t4, %lo(VERT)
	luv v_a, 0,t0
	luv v_b, 0,t1
	luv v_c, 0,t2
	vsub v_b, v_b, v_a
	vsub v_c, v_c, v_a
	vmulf v_b, v_b, v_num.e0
	vmulf v_c, v_c, v_num.e1
	vadd v_b, v_b, v_a
	vadd v_c, v_c, v_a
	li t3, %lo(VERT) + 48
	suv v_b, 0,t3
	suv v_c, 16,t3
	addiu t0, 4                     # place and texture
	addiu t1, 4
	addiu t2, 4
	ldv v_a, 0,t0
	ldv v_b, 0,t1
	ldv v_c, 0,t2
	vsub v_b, v_b, v_a
	vsub v_c, v_c, v_a
	vmulf v_b, v_b, v_num.e0
	vmulf v_c, v_c, v_num.e1
	vadd v_b, v_b, v_a
	vadd v_c, v_c, v_a
	slv v_b.e0, 4,t3
	slv v_b.e2, 8,t3
	slv v_c.e0, 20,t3
	slv v_c.e2, 24,t3
	lw t0, %lo(ALONE_SEEN)
	bnez t0, Corners_out            # alone and the two new ones
	sw zero, %lo(CUTTING)
	addiu t0, t4, 1                 # or, first, a new one and the other two
	sw t0, %lo(CUTTING)
	move v0, a0
	move a0, t4
	li t4, 48
	j Corners_in
	nop
Corners_out:
	li a0, 48
	li t4, 64
Corners_in:
	lw t0, %lo(VERT) + 4(v0)
	lw t1, %lo(VERT) + 4(a0)
	lw t2, %lo(VERT) + 4(t4)
	sw t0, 0(output)
	sw t1, 4(output)
	sw t2, 28(output)
	lw t0, %lo(VERT) + 0(v0)
	lw t1, %lo(VERT) + 0(a0)
	lw t2, %lo(VERT) + 0(t4)
	sw t0, 16(output)
	sw t1, 20(output)
	sw t2, 24(output)
	lw t0, %lo(VERT) + 8(v0)
	lw t1, %lo(VERT) + 8(a0)
	lw t2, %lo(VERT) + 8(t4)
	sw t0, 32(output)
	sw t1, 36(output)
	j Send
	sw t2, 40(output)

	# its second triangle: the same place in the table, another number; both new corners and the last of the old (t0, plus 1)
More_of_it:
	sw zero, %lo(CUTTING)
	lhu t1, %lo(MOST)
	beq number, t1, Drop
	addiu a0, t0, -1
	addiu number, 1
	andi t0, slot, 31
	sll t0, 1
	lhu t1, %lo(HEADS)(t0)
	sh number, %lo(HEADS)(t0)
	sw t1, 44(output)
	lw t3, %lo(TEXTURE) + 12
	lw t4, %lo(TEXTURE) + 24
	sw t3, 12(output)
	sw t4, 8(output)
	li v0, 48
	j Corners_in
	li t4, 64

Finished:
	bltz piece, 1f
	sh number, %lo(NUMBER)
	sll s0, piece, 6
	lw t1, %lo(HEADS_AT)
	addu s0, t1
	li t0, DMA_SIZE(64, 1)
	jal DMAOut
	li s4, %lo(HEADS)
1:
#ifndef R64_FIRST_GAMES
	lhu t0, %lo(LIGHT)
	beqz t0, 1f
	li t0, DMA_SIZE(64, 1)
	lw s0, %lo(LIT_AT)
	jal DMAOut
	li s4, %lo(LIT)
1:
#endif
	j RSPQ_Loop
	nop
	.endfunc
