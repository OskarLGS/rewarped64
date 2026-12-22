/* The game's controller library done by hand, and the rest of the hardware bypasses:
 * the eight calls the game makes to its pad library (runtime/natives.txt, the lines marked
 * "hw"), answered straight from pad_buttons, pad_sticks and pad_motors without the serial
 * port, its 300-instruction acknowledge delay, its I_STAT polling loop (80049B08), its
 * timer-2 wait helper (8004B1E4), or its interrupt handler (8004944C/800494B4).
 *
 * Timer 2's callback (which on the USA disc only increments the word at 8003AE8C) is also
 * stepped straight in hw.c when hw_direct is on, instead of raising IRQ 6 and entering the
 * interpreter through the kernel about 17 times a frame.
 *
 * Like n_cd.c, these are switched by hw_direct (R64_HW=direct on the PC; always on the N64
 * unless built with HW=1) and are never compared call by call with the original: the original
 * drives hardware registers and waits for interrupts, and ours does not. */
#include <stdio.h>
#include <string.h>
#include "r64.h"

#ifdef R64_NO_HW
int hw_direct = 1; /* the N64 default: no serial-port pad polling or timer-2 interrupt storms */
#else
int hw_direct;     /* R64_HW=direct in the trace and the window */
#endif

static uint32_t pad_buf1, pad_buf2;
static uint32_t pad_act_buf, pad_act_len;
static uint8_t pad_act_align[6];
static int pad_direct_active;
static unsigned long pad_direct_reads, motor_frames[2]; /* motor_frames: frames with each motor asked to move */

/* PadInitDirect(buf1, buf2): record both 34-byte buffers and mark them disconnected until the first frame. */
int pad_lib_init(void)
{
    uint32_t b1 = cpu.r[A0], b2 = cpu.r[A1];
    pad_buf1 = b1;
    pad_buf2 = b2;
    pad_act_buf = 0;
    pad_act_len = 0;
    memset(pad_act_align, 0xFF, sizeof pad_act_align);
    pad_direct_active = 0;
    pad_motors[0] = pad_motors[1] = 0;
    if (b1 && MEM_FAST(b1)) { mem_w8(b1, 0xFF); mem_w8(b1 + 1, 0x00); }
    if (b2 && MEM_FAST(b2)) { mem_w8(b2, 0xFF); mem_w8(b2 + 1, 0x00); }
    cpu.r[V0] = 1;
    return 1;
}

/* PadStartCom(): start filling the buffers on every vertical blank, without queuing the serial-port handler. */
int pad_lib_start(void)
{
    pad_direct_active = 1;
    cpu.r[V0] = 1;
    return 1;
}

/* PadStopCom(): stop filling the buffers and silence both motors. */
int pad_lib_stop(void)
{
    pad_direct_active = 0;
    pad_motors[0] = pad_motors[1] = 0;
    cpu.r[V0] = 1;
    return 1;
}

/* PadGetState(port): port 0 is always ready once started; port 1 is absent. */
int pad_lib_state(void)
{
    uint32_t port = cpu.r[A0];
    cpu.r[V0] = (!port && pad_direct_active) ? 6 /* PadStateStable */ : 0 /* PadStateDiscon */;
    return 1;
}

/* PadInfoMode(port, term, offs): report digital (4) or dual-motor analog (7) to match pad_kind. */
int pad_lib_info_mode(void)
{
    uint32_t port = cpu.r[A0], term = cpu.r[A1];
    int32_t offs = (int32_t)cpu.r[A2];
    uint32_t v = 0;
    if (!port && pad_direct_active) {
        switch (term) {
        case 1: v = pad_kind ? 7u : 4u; break; /* InfoModeCurID */
        case 2: v = pad_kind ? 7u : 0u; break; /* InfoModeCurExID */
        case 3: v = 0; break;                  /* InfoModeCurExOffs */
        case 4:                                /* InfoModeIdTable */
            if (offs < 0) v = pad_kind ? 2u : 1u;
            else if (offs == 0) v = 4u;
            else if (offs == 1 && pad_kind) v = 7u;
            break;
        default: break;
        }
    }
    cpu.r[V0] = v;
    return 1;
}

/* PadSetActAlign(port, data): record which bytes of the actuator buffer drive the small (0) and big (1) motors. */
int pad_lib_set_act_align(void)
{
    uint32_t port = cpu.r[A0], p = cpu.r[A1], i;
    if (port) { cpu.r[V0] = 0; return 1; }
    if (p && MEM_FAST(p))
        for (i = 0; i < 6; i++) pad_act_align[i] = (uint8_t)mem_r8(p + i);
    cpu.r[V0] = 1;
    return 1;
}

/* PadSetMainMode(port, type, lock): accepted; the platform's pad_kind decides digital vs analog. */
int pad_lib_set_main_mode(void)
{
    cpu.r[V0] = cpu.r[A0] ? 0u : 1u;
    return 1;
}

/* PadSetAct(port, data, len): remember the game's motor strength buffer; sampled on every vertical blank. */
int pad_lib_set_act(void)
{
    uint32_t port = cpu.r[A0], p = cpu.r[A1], len = cpu.r[A2];
    if (!port) {
        pad_act_buf = p;
        pad_act_len = len > 6 ? 6 : len;
    }
    cpu.r[V0] = 1;
    return 1;
}

#ifndef R64_SMALL
static int pad_vblank_owed;

void pad_lib_vblank_flush(void)
{
    if (pad_vblank_owed) { pad_vblank_owed = 0; pad_lib_vblank(); }
}
#endif

/* Called once per vertical blank from kernel_vblank() when hw_direct is on. */
void pad_lib_vblank(void)
{
    uint8_t m0 = 0, m1 = 0;
    uint32_t i;
#ifndef R64_SMALL
    if (mem_dirty_on) { pad_vblank_owed = 1; return; }
#endif
    if (!pad_direct_active) return;
    if (pad_buf1 && MEM_FAST(pad_buf1)) {
        mem_w8(pad_buf1, 0x00); /* ok */
        mem_w8(pad_buf1 + 1, pad_kind ? 0x73u : 0x41u);
        mem_w8(pad_buf1 + 2, (uint8_t)pad_buttons);
        mem_w8(pad_buf1 + 3, (uint8_t)(pad_buttons >> 8));
        if (pad_kind) {
            for (i = 0; i < 4; i++) mem_w8(pad_buf1 + 4 + i, pad_sticks[i]);
            if (pad_act_buf && MEM_FAST(pad_act_buf)) {
                for (i = 0; i < pad_act_len; i++) {
                    uint8_t v = (uint8_t)mem_r8(pad_act_buf + i);
                    if (pad_act_align[i] == 0) m0 = v & 1;
                    else if (pad_act_align[i] == 1) m1 = v;
                }
            }
        }
        pad_direct_reads++;
    }
    pad_motors[0] = m0;
    pad_motors[1] = m1;
    motor_frames[0] += m0 != 0; motor_frames[1] += m1 != 0;
    if (pad_buf2 && MEM_FAST(pad_buf2)) mem_w8(pad_buf2, 0xFF); /* slot 2 absent */
}

void hw_direct_report(void)
{
    if (hw_direct) printf("pad without the serial port: read %lu times\n", pad_direct_reads);
    if (hw_direct && pad_kind) printf("vibration: the small motor asked for in %lu frames, the big one in %lu\n", motor_frames[0], motor_frames[1]);
}

/* Snapshot support: keep the direct pad state consistent with the build mode. */
void hw_direct_snap(void)
{
    int direct = hw_direct;
    snap_tag("HWD ");
    SNAP(direct);
    if (snap_loading && direct != hw_direct)
        fatal("this snapshot was made %s direct hardware (use R64_HW=direct to match)", direct ? "with" : "without");
    if (!direct) return;
    SNAP(pad_buf1); SNAP(pad_buf2);
    SNAP(pad_act_buf); SNAP(pad_act_len);
    snap_bytes(pad_act_align, sizeof pad_act_align);
    SNAP(pad_direct_active);
}
