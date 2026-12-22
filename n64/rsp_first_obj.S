# Geometry and per-corner lighting of a first-game object (SCUS-94900, 8003460C) on the RSP.
#
# Main CPU passes a 160-byte descriptor (view matrix, light/colour matrices, background colour,
# origin, ordering-table base, side, pointers to 8-byte-padded corners, 8-byte faces, 32-byte
# materials, 8-byte-per-corner light scratch buffer, and the shared ready buffer of rsp_scene.S).
#
# Pass 1 projects 8 corners at a time into PLACE (int16 x, y) and DEPTH (uint16 z), computes the
# PSX GTE lamp+colour lighting for all 8 corners in parallel, and writes the lights to LIGHTS_AT.
# Pass 2 reads 16 faces at a time, drops behind-camera and back-facing triangles, multiplies
# lit corners by the material colour (or uses flat_rgba directly), and chains 48-byte records
# into the shared ready buffer that rsp_scene.S draws alongside the scenery.

#include <rsp_queue.inc>

	.set noreorder
	.set at

#define CORNERS     480
#define DRAWN       2176
#define RECORD      48
#define FACE        8
#define FACES_HELD  16
#define EIGHT       64            /* 8 corners * 8 bytes (x,y,z,0, nx,ny,nz,0) */

	.data
	RSPQ_BeginOverlayHeader
		RSPQ_DefineCommand FirstObj_Draw, 4
	RSPQ_EndOverlayHeader
	RSPQ_BeginSavedState
NUMBER:  .half 0
	RSPQ_EndSavedState

	.align 4
LIMITS:  .half -4096, 4092, 0, 255, 2048, 32, 129, 0 # e0=-4096 e1=4092 e2=0 e3=255 e4=2048 e5=32 e6=129
FADE_K:  .half 0x0FF0, 16, 4096, 512, 0, 0, 0, 0 # e0=fc(4080) e1=16 e2=4096 e3=512

	.bss
	.align 4
OBJECT:  .ds.b 160
#define VIEW        OBJECT + 0x00 /* int16 view[16]: m[0..8], near, scale(2), centre(2), screen(2) */
#define ORIGIN      OBJECT + 0x20 /* int16 ox, oy, oz, pad */
#define LM          OBJECT + 0x28 /* int16 lm00,01,02, lm10,11,12, lm20,21,22, cm00,01,02, cm10,11,12, cm20,21,22, br,bg,bb,0 -> 48 bytes (0x28..0x57) */
#define CM          OBJECT + 0x3A
#define BG          OBJECT + 0x4C
#define BASE        OBJECT + 0x54 /* uint32 base (bias >> 2) */
#define SIDE        OBJECT + 0x58 /* uint32 side */
#define POSES       OBJECT + 0x5C /* uint32 pose_at */
#define FACES_AT    OBJECT + 0x60 /* uint32 faces_at */
#define TEXTURES    OBJECT + 0x64 /* uint32 tex_at */
#define LIGHTS_AT   OBJECT + 0x68 /* uint32 lights_at (480 * 8 bytes in RDRAM) */
#define HEADS_AT    OBJECT + 0x6C /* uint32 ready_heads_at */
#define RECORDS     OBJECT + 0x70 /* uint32 ready_records_at */
#define N_EIGHTS    OBJECT + 0x74 /* uint32 ceil(n_corners / 8) */
#define N_FACES     OBJECT + 0x78 /* uint32 n_faces */
#define FIRST       OBJECT + 0x7C /* uint32 !s->objects */
/* OBJECT + 0x80: int16 tr[3], pad; 0x88..0x9F unused */
#define TR          OBJECT + 0x80
#define IS_FADE     OBJECT + 0x88

PLACE:   .ds.b CORNERS * 4        # 1920 bytes: int16 x, y (in quarters of a pixel)
DEPTH:   .ds.b CORNERS * 2        # 960 bytes: uint16 z (0 if behind camera / overflow)
FACES:   .ds.b FACE * FACES_HELD  # 128 bytes
FACES_END:
HEADS:   .ds.b 64
TEXTURE: .ds.b 32
LIGHT_TMP: .ds.b 32
OUTPUT:  .ds.b RECORD * 2         # 96 bytes
OUTPUT_END:

/* Reuse FACES + HEADS + TEXTURE + LIGHT_TMP + OUTPUT (352 B) during Pass 1 for POSE_BUF (64 B) and LIGHT_OUT (64 B) */
#define POSE_BUF    FACES
#define LIGHT_OUT   (FACES + 64)

	.text

#define from_p      s1
#define to_l        s2
#define eights      s3
#define to_place    s5
#define to_depth    s6

#define v_m         $v01
#define v_n         $v02          /* m33, nearest, scale(2), centre(2), screen(2) */
#define v_o         $v03          /* ox, oy, oz, 0, ... */
#define v_limits    $v04          /* -4096, 4092, 0, 255, 2048, 32 */
#define v_ones      $v05
#define v_p         $v06
#define v_x         $v07
#define v_y         $v08
#define v_z         $v09
#define v_xi        $v10
#define v_xf        $v11
#define v_yi        $v12
#define v_yf        $v13
#define v_zi        $v14
#define v_zf        $v15
#define v_di        $v16
#define v_df        $v17
#define v_ri        $v18
#define v_rf        $v19
#define v_ti        $v20
#define v_tf        $v21
#define v_nx        $v22
#define v_ny        $v23
#define v_nz        $v24
#define v_l1        $v25
#define v_l2        $v26
#define v_l3        $v27
#define v_lm        $v28
#define v_cm        $v29
#define v_bg        $v30
#define v__         $v31

	.func FirstObj_Draw
FirstObj_Draw:
	move s0, a0
	li t0, DMA_SIZE(160, 1)
	jal DMAIn
	li s4, %lo(OBJECT)
	lw t0, %lo(FIRST)
	beqz t0, Corners
	lw s0, %lo(HEADS_AT)

	# First object of a picture: clear the 2048-slot table (4096 bytes)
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
	li t0, %lo(VIEW)
	lqv v_m, 0x00,t0
	lqv v_n, 0x10,t0
	ldv v_o.e0, 0x20,t0
	# Load LM (9 halfs) and CM (9 halfs) and BG (3 halfs) into vectors via temp loads
	li t1, %lo(LM)
	lsv v_lm.e0, 0x00,t1
	lsv v_lm.e1, 0x02,t1
	lsv v_lm.e2, 0x04,t1
	lsv v_lm.e3, 0x06,t1
	lsv v_lm.e4, 0x08,t1
	lsv v_lm.e5, 0x0A,t1
	lsv v_lm.e6, 0x0C,t1
	lsv v_lm.e7, 0x0E,t1
	lsv v_o.e3, 0x10,t1           # lm22
	li t2, %lo(CM)
	lsv v_cm.e0, 0x00,t2
	lsv v_cm.e1, 0x02,t2
	lsv v_cm.e2, 0x04,t2
	lsv v_cm.e3, 0x06,t2
	lsv v_cm.e4, 0x08,t2
	lsv v_cm.e5, 0x0A,t2
	lsv v_cm.e6, 0x0C,t2
	lsv v_cm.e7, 0x0E,t2
	lsv v_o.e7, 0x10,t2           # cm22
	li t3, %lo(BG)
	lsv v_bg.e0, 0x00,t3
	lsv v_bg.e1, 0x02,t3
	lsv v_bg.e2, 0x04,t3

	li t0, %lo(LIMITS)
	lqv v_limits, 0x00,t0
	vor v_ones, vzero, K1
	vadd v__, vzero, vzero

	lw from_p, %lo(POSES)
	lw to_l, %lo(LIGHTS_AT)
	lw eights, %lo(N_EIGHTS)
	li to_place, %lo(PLACE)
	li to_depth, %lo(DEPTH)

More_corners:
	move s0, from_p
	li s4, %lo(POSE_BUF)
	jal DMAIn
	li t0, DMA_SIZE(EIGHT, 1)
	addiu from_p, EIGHT

	# Unpack 8 corners (each 8 bytes: x,y,z,0, nx,ny,nz,0) via scalar/vector loads.
	# luv/lpv load 8 bytes spaced by 1 byte -> do 8 lsv? No, luv reads 8 consecutive bytes!
	# Even simpler: CPU writes pose transposed per 8 corners: 8x, 8y, 8z, 8nx, 8ny, 8nz (48 bytes = 6 qwords/8-byte chunks)!
	lw t0, %lo(IS_FADE)
	bnez t0, Fade_load
	li t0, %lo(POSE_BUF)
	luv v_x, 0x00,t0              # 8 x (ubyte << 7)
	luv v_y, 0x08,t0              # 8 y (ubyte << 7)
	luv v_z, 0x10,t0              # 8 z (ubyte << 7)
	lpv v_nx, 0x18,t0             # 8 nx (sbyte << 8)
	lpv v_ny, 0x20,t0             # 8 ny (sbyte << 8)
	b 1f
	lpv v_nz, 0x28,t0             # 8 nz (sbyte << 8)
Fade_load:
	luv v_x, 0x00,t0
	luv v_y, 0x08,t0
	luv v_z, 0x10,t0
	luv v_nx, 0x18,t0             # 8 r (ubyte << 7)
	luv v_ny, 0x20,t0             # 8 g (ubyte << 7)
	luv v_nz, 0x28,t0             # 8 b (ubyte << 7)
1:

	# Position: (byte * 4) + (origin * 4), where luv put byte << 7 and v_limits.e4 = 2048
	vmudm v__, v_x, v_limits.e4
	vmadh v_x, v_ones, v_o.e0
	vmudm v__, v_y, v_limits.e4
	vmadh v_y, v_ones, v_o.e1
	vmudm v__, v_z, v_limits.e4
	vmadh v_z, v_ones, v_o.e2

	# Fade mode: convert ubyte<<7 RGB straight to ubyte 0..255 (skip LM/CM/BG lighting)
	lw t0, %lo(IS_FADE)
	beqz t0, Do_light
	li t1, %lo(FADE_K)
	lqv $v16, 0x00,t1
	vmudm v_nx, v_nx, $v16.e3
	vmudm v_ny, v_ny, $v16.e3
	vmudm v_nz, v_nz, $v16.e3
	b Store_lights
	nop

Do_light:
	# Wait: lighting for these 8 corners!
	# lpv put sbyte << 8. GTE: (LM * (sbyte << 8)) >> 12 = (HI:MD) * 16 -> HI
	vmudh v__, v_nx, v_lm.e0
	vmadh v__, v_ny, v_lm.e1
	vmadh v__, v_nz, v_lm.e2
	vsar v_tf, COP2_ACC_MD
	vsar v_ti, COP2_ACC_HI
	vmudn v__, v_tf, K16
	vmadh v_l1, v_ti, K16
	vge v_l1, v_l1, vzero

	vmudh v__, v_nx, v_lm.e3
	vmadh v__, v_ny, v_lm.e4
	vmadh v__, v_nz, v_lm.e5
	vsar v_tf, COP2_ACC_MD
	vsar v_ti, COP2_ACC_HI
	vmudn v__, v_tf, K16
	vmadh v_l2, v_ti, K16
	vge v_l2, v_l2, vzero

	vmudh v__, v_nx, v_lm.e6
	vmadh v__, v_ny, v_lm.e7
	vmadh v__, v_nz, v_o.e3
	vsar v_tf, COP2_ACC_MD
	vsar v_ti, COP2_ACC_HI
	vmudn v__, v_tf, K16
	vmadh v_l3, v_ti, K16
	vge v_l3, v_l3, vzero

	# Color light: bg + ((LCM * l) >> 12) = bg + ((HI:MD) * 16 -> HI)
	vmudh v__, v_l1, v_cm.e0
	vmadh v__, v_l2, v_cm.e1
	vmadh v__, v_l3, v_cm.e2
	vsar v_tf, COP2_ACC_MD
	vsar v_ti, COP2_ACC_HI
	vmudn v__, v_tf, K16
	vmadh v_nx, v_ti, K16
	vadd v_nx, v_nx, v_bg.e0
	vge v_nx, v_nx, vzero

	vmudh v__, v_l1, v_cm.e3
	vmadh v__, v_l2, v_cm.e4
	vmadh v__, v_l3, v_cm.e5
	vsar v_tf, COP2_ACC_MD
	vsar v_ti, COP2_ACC_HI
	vmudn v__, v_tf, K16
	vmadh v_ny, v_ti, K16
	vadd v_ny, v_ny, v_bg.e1
	vge v_ny, v_ny, vzero

	vmudh v__, v_l1, v_cm.e6
	vmadh v__, v_l2, v_cm.e7
	vmadh v__, v_l3, v_o.e7
	vsar v_tf, COP2_ACC_MD
	vsar v_ti, COP2_ACC_HI
	vmudn v__, v_tf, K16
	vmadh v_nz, v_ti, K16
	vadd v_nz, v_nz, v_bg.e2
	vge v_nz, v_nz, vzero

Store_lights:
	# Store 8 corners' lights (8 bytes each: lr, lg, lb, 0) into LIGHT_OUT and DMA to RDRAM
	li t0, %lo(LIGHT_OUT)
	ssv v_nx.e0, 0x00,t0
	ssv v_ny.e0, 0x02,t0
	ssv v_nz.e0, 0x04,t0
	ssv v_nx.e1, 0x08,t0
	ssv v_ny.e1, 0x0A,t0
	ssv v_nz.e1, 0x0C,t0
	ssv v_nx.e2, 0x10,t0
	ssv v_ny.e2, 0x12,t0
	ssv v_nz.e2, 0x14,t0
	ssv v_nx.e3, 0x18,t0
	ssv v_ny.e3, 0x1A,t0
	ssv v_nz.e3, 0x1C,t0
	ssv v_nx.e4, 0x20,t0
	ssv v_ny.e4, 0x22,t0
	ssv v_nz.e4, 0x24,t0
	ssv v_nx.e5, 0x28,t0
	ssv v_ny.e5, 0x2A,t0
	ssv v_nz.e5, 0x2C,t0
	ssv v_nx.e6, 0x30,t0
	ssv v_ny.e6, 0x32,t0
	ssv v_nz.e6, 0x34,t0
	ssv v_nx.e7, 0x38,t0
	ssv v_ny.e7, 0x3A,t0
	ssv v_nz.e7, 0x3C,t0
	move s0, to_l
	li s4, %lo(LIGHT_OUT)
	jal DMAOut
	li t0, DMA_SIZE(64, 1)
	addiu to_l, 64

	# Project: turn by view matrix (same as rsp_object.S)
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
	li t0, %lo(TR)
	ldv v_ti.e0, 0x00,t0
	vadd v_xi, v_xi, v_ti.e0
	vadd v_yi, v_yi, v_ti.e1
	vadd v_zi, v_zi, v_ti.e2

	# Store depth (0 if z <= 0, else z)
	vge v_p, v_zi, vzero
	sqv v_p, 0x00,to_depth

	# Clamp z >= near, reciprocal + 1 Newton step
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

	addiu eights, -1
	addiu to_depth, 16
	bgtz eights, More_corners
	addiu to_place, 32

#undef from_p
#undef to_l
#undef eights
#undef to_place
#undef to_depth
#define more        s1
#define left        s2
#define face        s3
#define tex_idx     s5
#define output      s6
#define record      s7
#define number      k0
#define piece       k1
#define texture     t8
#define base        t9
#define flags       fp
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
#define v_lt        $v14
#define v_mt        $v15

Triangles:
	lw more, %lo(FACES_AT)
	lw left, %lo(N_FACES)
	li face, %lo(FACES_END)
	li output, %lo(OUTPUT)
	lhu number, %lo(NUMBER)
	li piece, -1
	li texture, -1
	lw base, %lo(BASE)
	sll t0, number, 5
	sll t1, number, 4
	addu t0, t1
	lw record, %lo(RECORDS)
	addu record, t0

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
	lhu t4, 0(face)               # c0 * 4
	lhu t5, 2(face)               # c1 * 4
	lhu t6, 4(face)               # c2 * 4
	lhu tex_idx, 6(face)          # texture index

	# Load depth first; skip if any corner is behind camera (0)
	srl t0, t4, 1
	srl t1, t5, 1
	srl t2, t6, 1
	lhu t0, %lo(DEPTH)(t0)
	lhu t1, %lo(DEPTH)(t1)
	lhu t2, %lo(DEPTH)(t2)
	beqz t0, Drop
	nop
	beqz t1, Drop
	nop
	beqz t2, Drop
	nop

	# Load texture if changed
	beq tex_idx, texture, 6f
	sll s0, tex_idx, 5
	move texture, tex_idx
	lw t3, %lo(TEXTURES)
	addu s0, t3
	li t0, DMA_SIZE(32, 1)
	jal DMAIn
	li s4, %lo(TEXTURE)
	# Reload depths (t0..t2 preserved? DMAIn may clobber t0..t2? Check: only s0, s4, t0, ra -> safe to recompute!)
	srl t0, t4, 1
	srl t1, t5, 1
	srl t2, t6, 1
	lhu t0, %lo(DEPTH)(t0)
	lhu t1, %lo(DEPTH)(t1)
	lhu t2, %lo(DEPTH)(t2)
6:
	lhu flags, %lo(TEXTURE) + 0x1E
	lw xy_1, %lo(PLACE)(t4)
	lw xy_2, %lo(PLACE)(t5)
	lw xy_3, %lo(PLACE)(t6)

	# Backface cull if one-sided (flags bit 2)
	andi t3, flags, 4
	beqz t3, Seen
	nop
	addiu t3, t4, %lo(PLACE)
	llv v_a.e0, 0,t3
	addiu t3, t5, %lo(PLACE)
	llv v_b.e0, 0,t3
	addiu t3, t6, %lo(PLACE)
	llv v_c.e0, 0,t3
	vsub v_ab, v_b, v_a
	vsub v_ac, v_c, v_a
	vsub v_ba, v_a, v_b
	vmudh v__, v_ab, v_ac.e1
	vmadh v__, v_ac, v_ba.e1
	vsar v_hi, COP2_ACC_HI
	vsar v_lo, COP2_ACC_MD
	lw t3, %lo(SIDE)
	mfc2 a0, v_hi.e0
	mfc2 s0, v_lo.e0
	xor t3, a0
	bltz t3, Drop
	or a0, s0
	beqz a0, Drop
	nop

Seen:
	li t3, DRAWN
	beq number, t3, Drop
	nop

	# Slot = base - ((d0 + d1 + d2) >> 5), clamped to [0, 0x7FF]
	addu t0, t1
	addu t0, t2
	srl t0, 5
	subu slot, base, t0
	bgez slot, 2f
	addiu t0, slot, -0x7FF
	move slot, zero
	move t0, zero
2:	blez t0, 3f
	srl t3, slot, 5
	li slot, 0x7FF
	li t3, 0x7FF >> 5
3:	beq t3, piece, 5f
	sll s0, piece, 6
	bltz piece, 4f
	lw t1, %lo(HEADS_AT)
	addu s0, t1
	li t0, DMA_SIZE(64, 1)
	jal DMAOut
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

	# Colors: flat (flags bit 1) or lit
	andi t0, flags, 2
	beqz t0, Lit_colors
	lw t0, %lo(TEXTURE) + 0x10
	lhu t3, %lo(TEXTURE) + 0x0E
	sw t0, 16(output)
	sw t0, 20(output)
	b Write_rec
	sw t0, 24(output)

Lit_colors:
	# DMA the 3 corners' lights (8 bytes each) into LIGHT_TMP + 0, 8, 16
	lw t1, %lo(LIGHTS_AT)
	sll s0, t4, 1                 # c0 * 8
	addu s0, t1
	li s4, %lo(LIGHT_TMP)
	jal DMAInAsync
	li t0, DMA_SIZE(8, 1)
	lw t1, %lo(LIGHTS_AT)
	sll s0, t5, 1                 # c1 * 8
	addu s0, t1
	li s4, %lo(LIGHT_TMP) + 8
	jal DMAInAsync
	li t0, DMA_SIZE(8, 1)
	lw t1, %lo(LIGHTS_AT)
	sll s0, t6, 1                 # c2 * 8
	addu s0, t1
	li s4, %lo(LIGHT_TMP) + 16
	jal DMAIn
	li t0, DMA_SIZE(8, 1)

	# Load rgb_x16 into v_mt: r,g,b,0, r,g,b,0
	li t0, %lo(TEXTURE)
	lsv v_mt.e0, 0x14,t0
	lsv v_mt.e1, 0x16,t0
	lsv v_mt.e2, 0x1C,t0
	lsv v_mt.e4, 0x14,t0
	lsv v_mt.e5, 0x16,t0
	lsv v_mt.e6, 0x1C,t0

	# Corners 0 & 1 and Corner 2
	li t0, %lo(LIGHT_TMP)
	ldv v_lt.e0, 0x00,t0
	ldv v_lt.e4, 0x08,t0
	ldv $v16.e0, 0x10,t0
	lw t1, %lo(IS_FADE)
	beqz t1, Do_mul_light
	nop
	# Fade mode: LIGHT_TMP holds raw 0..255 RGB. Skip if identity (flags bit 4).
	andi t1, flags, 16
	bnez t1, Done_color
	nop
	# c = v << 4; diff = fc - c; res = (c + ((diff * (ir0<<4)) >> 16)) >> 4
	li t0, %lo(FADE_K)
	lqv $v17, 0x00,t0             # e0=0xFF0, e1=16, e2=4096, e3=512
	vmudn v_lt, v_lt, $v17.e1
	vmudn $v16, $v16, $v17.e1
	# Build fc vector in $v18 from flags bits 5(r), 6(g), 7(b)
	li t0, %lo(LIGHT_TMP)
	li t1, 0x0FF0
	andi t2, flags, 32
	beqz t2, 2f
	move t4, zero
	move t4, t1
2:	sh t4, 0x18(t0)
	andi t2, flags, 64
	beqz t2, 3f
	move t4, zero
	move t4, t1
3:	sh t4, 0x1A(t0)
	andi t2, flags, 128
	beqz t2, 4f
	move t4, zero
	move t4, t1
4:	sh t4, 0x1C(t0)
	sh zero, 0x1E(t0)
	ldv $v18.e0, 0x18,t0
	ldv $v18.e4, 0x18,t0
	vsub $v19, $v18, v_lt
	vmudm $v19, $v19, v_mt
	vadd v_lt, v_lt, $v19
	vmudm v_lt, v_lt, $v17.e2
	vsub $v19, $v18, $v16
	vmudm $v19, $v19, v_mt
	vadd $v16, $v16, $v19
	vmudm $v16, $v16, $v17.e2
	b Done_color
	nop

Do_mul_light:
	vmudm v_lt, v_lt, v_mt
	vmudm $v16, $v16, v_mt
Done_color:
	lhu t3, %lo(TEXTURE) + 0x0E   # how
	andi t1, flags, 1             # textured?
	beqz t1, 7f
	andi t2, flags, 8             # alpha 127 (blended)?
	bnez t2, 11f
	nop
	# Non-blended textured: if any corner channel > 128 (>= 129), keep raw RGB and use 2x mode 8 (0x40) or 9 (0x48).
	vge v__, v_lt, v_limits.e6
	cfc2 t0, COP2_CTRL_VCC
	vge v__, $v16, v_limits.e6
	cfc2 t4, COP2_CTRL_VCC
	andi t0, 0x77
	andi t4, 0x07
	or t0, t4
	beqz t0, 11f
	nop
	andi t4, t3, 0x10             # mode 1 (0x08) -> 8 (0x40), mode 3 (0x18) -> 9 (0x48)
	andi t3, t3, 0xFF87
	beqz t4, 7f
	ori t3, 0x40
	b 7f
	ori t3, 0x08
11:	vadd v_lt, v_lt, v_lt
	vadd $v16, $v16, $v16
7:	vlt v_lt, v_lt, v_limits.e3   # clamp <= 255
	vlt $v16, $v16, v_limits.e3
	andi t2, flags, 8             # alpha 127?
	bnez t2, 8f
	li t2, 255
	b 9f
	nop
8:	li t2, 127
9:
	mfc2 a0, v_lt.e0
	sll a0, 24
	mfc2 s0, v_lt.e1
	sll s0, 16
	or a0, s0
	mfc2 s0, v_lt.e2
	sll s0, 8
	or a0, s0
	or a0, t2
	sw a0, 16(output)

	mfc2 a0, v_lt.e4
	sll a0, 24
	mfc2 s0, v_lt.e5
	sll s0, 16
	or a0, s0
	mfc2 s0, v_lt.e6
	sll s0, 8
	or a0, s0
	or a0, t2
	sw a0, 20(output)

	mfc2 a0, $v16.e0
	sll a0, 24
	mfc2 s0, $v16.e1
	sll s0, 16
	or a0, s0
	mfc2 s0, $v16.e2
	sll s0, 8
	or a0, s0
	or a0, t2
	sw a0, 24(output)

Write_rec:
	lw t0, %lo(TEXTURE) + 0x00
	lw t1, %lo(TEXTURE) + 0x04
	lw t2, %lo(TEXTURE) + 0x08
	lhu t4, %lo(TEXTURE) + 0x0C
	sw xy_1, 0(output)
	sw xy_2, 4(output)
	sh t4, 8(output)
	sh t3, 10(output)
	lw t4, %lo(TEXTURE) + 0x18
	sw t4, 12(output)
	sw xy_3, 28(output)
	sw t0, 32(output)
	sw t1, 36(output)
	sw t2, 40(output)
	move s0, record
	addiu record, RECORD
	li t0, DMA_SIZE(RECORD, 1)
	jal DMAOut
	move s4, output
	addiu output, RECORD
	li t0, %lo(OUTPUT_END)
	bne output, t0, Drop
	nop
	li output, %lo(OUTPUT)
Drop:
	j Next
	addiu face, FACE

Finished:
	bltz piece, 1f
	sh number, %lo(NUMBER)
	sll s0, piece, 6
	lw t1, %lo(HEADS_AT)
	addu s0, t1
	li t0, DMA_SIZE(64, 1)
	jal DMAOut
	li s4, %lo(HEADS)
1:	j RSPQ_Loop
	nop
	.endfunc
