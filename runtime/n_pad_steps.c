/* The controller library's steps that run in the handler and in the calls above it: the pass of the handler, the start
 * of an exchange with a port, one step of the state table, the five calls that send a command byte through 80049978
 * (which waits for the serial port), and the loop that gives each port in turn its step (USA 800494B4, 80049774 falling into
 * 80049784, 800498F4, 8004A5A8, 8004A5C8, 8004A604, 8004A66C falling into 8004A674, 8004A69C falling into 8004A6A4,
 * 8004A900). The serial port's registers are written through chip_w16 (once only while checking). Names and meanings
 * are guesses from what the functions touch. */
#include "parts.h"
#include "n_object.h"

enum {
    PORTS = 0x8005E20C,     /* how many ports are asked (1 or 2) minus nothing: the first two words are the counts */
    PORTS_LAST = 0x8005E210,
    ARMED = 0x8005E21C,
    BUFFERS = 0x8005E1F0,   /* the library's two 0xF0-byte buffers */
    EVENTS_ON = 0x8005E1F8, RUNNING = 0x8005E1F4,
    PORT_NOW = 0x8005E1FC, STEP = 0x8005E200, SENT = 0x8005E204, DEFAULT_COMMAND = 0x8005E208,
    COMMAND_COUNT = 0x8005E228, ANSWER_AT = 0x8005E22C, STEPS = 0x8005E230, SERIAL_AT = 0x8005E248,
    LATE_1 = 0x8006D198, LATE_2 = 0x8006D19C, HOOK_A = 0x8006D1B0, HOOK_B = 0x8006D1B8, HOOK_END = 0x8006D1B4,
    HOOK_DONE = 0x8006D1A8, HOOK_NEXT = 0x8006D1C0, RECORDS = 0x8006D270
};

/* The pass of the handler: the two counters of lost passes go up (to 150), and the library's two hooks asked once if it
 * is on; then, if an exchange is running and the ports in turn are not past the last, the exchange is started again at the first
 * port and the buffers are handed to the end hook; and each port is stepped (USA 800494B4). */
uint32_t pad_pass(uint32_t pc)
{
    uint32_t v;
    switch (pc) {
    case 0:
        frame_in(0x18, 0x10, 0);
        w32(ARMED, 1);
        if (r32(PORTS) != 0) { v = r32(LATE_1); if ((int32_t)v < 0x96) w32(LATE_1, v + 1); }
        if (r32(PORTS_LAST) == 0) { v = r32(LATE_2); if ((int32_t)v < 0x96) w32(LATE_2, v + 1); }
        if (r32(EVENTS_ON) != 0) {
            R[V0] = r32(HOOK_A);
            CALL_AT(r32(HOOK_A), 0, 80049550);
            R[V0] = r32(HOOK_B);
            CALL_AT(r32(HOOK_B), 0, 80049564);
        }
        if (r32(RUNNING) != 0 && !((int32_t)r32(PORTS_LAST) < (int32_t)r32(PORTS))) {
            CALL(80049774, 0, 800495A0);
            w32(SENT, 0);
            if (r32(PORTS) == 0) {
                R[A0] = r32(BUFFERS);
                R[V0] = r32(HOOK_END);
                CALL_AT(r32(HOOK_END), 1, 800495D0);
            }
            if (r32(PORTS_LAST) != 0) {
                R[A0] = r32(BUFFERS) + 0xF0;
                R[V0] = r32(HOOK_END);
                CALL_AT(r32(HOOK_END), 1, 80049600);
            }
            while (!((int32_t)r32(PORTS_LAST) < (int32_t)r32(PORT_NOW))) {
                R[A0] = r32(BUFFERS) + r32(PORT_NOW) * 0xF0;
                CALL(800498F4, 1, 80049620);
            }
        }
        R[V0] = 0;
        SPARE(COMPILED);
        return frame_out(0x18, 0x10, 0);
    default:
        return leave_it(pc);
    }
}

/* Begins with the port a0 (the word at 0x8005E20C, hoisted before): the step is 0, the port in turn is that one, and
 * its first byte is sent (800497DC); if that is not accepted the end hook is asked with 0xFFFF (USA 80049774, falling into 80049784). */
uint32_t pad_port_started(uint32_t pc)
{
    uint32_t port, buffers;
    switch (pc) {
    case 0:
        port = r32(PORTS);
        buffers = r32(BUFFERS);
        frame_in(0x18, 0x10, 0);
        R[V0] = port; R[V1] = buffers;
        w32(STEP, 0);
        R[A0] = buffers + port * 0xF0;
        w32(PORT_NOW, port);
        CALL(800497DC, 1, 800497B0);
        if (R[V0] == 0) {
            R[A0] = 0xFFFF;
            R[V0] = r32(HOOK_DONE);
            CALL_AT(r32(HOOK_DONE), 1, 800497CC);
        }
        return frame_out(0x18, 0x10, 0);
    default:
        return leave_it(pc);
    }
}

/* One step of the table (0x8005E230, a word for each step) for the buffer a0: the step goes up, the step's call is
 * made; if it answers a negative number the done hook is asked with -1, else the step is kept to 4 or less (USA 800498F4). */
uint32_t pad_step_made(uint32_t pc)
{
    uint32_t step;
    switch (pc) {
    case 0:
        frame_in(0x18, 0x10, 0);
        step = r32(STEP);
        R[V0] = r32(STEPS + step * 4);
        w32(STEP, step + 1);
        CALL_AT(r32(STEPS + step * 4), 1, 80049928);
        if ((int32_t)R[V0] < 0) {
            R[A0] = 0xFFFFFFFFu;
            R[V0] = r32(HOOK_DONE);
            CALL_AT(r32(HOOK_DONE), 1, 80049968);
        } else if (r32(STEP) >= 5) w32(STEP, r32(STEP) - 1);
        SPARE(COMPILED | NO_V0);
        return frame_out(0x18, 0x10, 0);
    default:
        return leave_it(pc);
    }
}

/* Send a command byte through 80049978: -2 (USA 8004A5A8); the record's command or 0x42 (8004A5C8). */
uint32_t pad_send_minus_two(uint32_t pc)
{
    switch (pc) {
    case 0:
        frame_in(0x18, 0x10, 0);
        R[A0] = 0xFFFFFFFEu;
        CALL(80049978, 1, 8004A5B8);
        return frame_out(0x18, 0x10, 0);
    default:
        return leave_it(pc);
    }
}
uint32_t pad_send_command(uint32_t pc)
{
    switch (pc) {
    case 0:
        frame_in(0x18, 0x10, 0);
        R[A0] = mem_r8(R[A0] + 0x36) ? mem_r8(R[A0] + 0x36) : 0x42;
        CALL(80049978, 1, 8004A5F4);
        return frame_out(0x18, 0x10, 0);
    default:
        return leave_it(pc);
    }
}

/* The same with the record's command, or the library's default when there is none, and what comes back (when not
 * negative) turned into the count of commands to send: twice its low four bits, 0x20 for none (USA 8004A604). */
uint32_t pad_send_counted(uint32_t pc)
{
    uint32_t v;
    switch (pc) {
    case 0:
        frame_in(0x18, 0x10, 0);
        R[A0] = mem_r8(R[A0] + 0x36) ? 0 : r32(DEFAULT_COMMAND);
        CALL(80049978, 1, 8004A62C);
        if ((int32_t)R[V0] >= 0) {
            v = (R[V0] & 0xF) << 1;
            w32(COMMAND_COUNT, v);
            if (v == 0) w32(COMMAND_COUNT, 0x20);
            R[V0] = 0;
        }
        return frame_out(0x18, 0x10, 0);
    default:
        return leave_it(pc);
    }
}

/* Asks the hook for the next command byte and sends it (USA 8004A66C, falling into 8004A674). */
uint32_t pad_send_next(uint32_t pc)
{
    switch (pc) {
    case 0:
        R[V0] = r32(HOOK_NEXT);
        frame_in(0x18, 0x10, 0);
        CALL_AT(r32(HOOK_NEXT), 0, 8004A684);
        R[A0] = R[V0] & 0xFF;
        CALL(80049978, 1, 8004A68C);
        return frame_out(0x18, 0x10, 0);
    default:
        return leave_it(pc);
    }
}

/* One command byte of the count (USA 8004A69C, falling into 8004A6A4): the count goes down; while it stays above 0 the next
 * byte is asked for and sent, and what comes back is answered when negative; at 0 the byte at the word of 0x8005E22C is put in the
 * record's buffer and the done hook is asked with 0. */
uint32_t pad_send_counted_next(uint32_t pc)
{
    uint32_t count, p, i, v;
    switch (pc) {
    case 0:
        count = r32(COMMAND_COUNT);
        p = R[A0];
        frame_in(0x18, 0x10, 0);
        count--;
        w32(COMMAND_COUNT, count);
        if ((int32_t)count <= 0) {
            i = mem_r8(p + 0x44);
            mem_w8(p + 0x44, i + 1);
            v = mem_r8_slow(r32(ANSWER_AT)); /* the serial port's data register: read the slow way */
            mem_w8(r32(p + 0x3C) + i, v);
            R[A0] = 0;
            R[V0] = r32(HOOK_DONE);
            CALL_AT(r32(HOOK_DONE), 1, 8004A728);
            R[V0] = 0;
            goto out;
        }
        R[V0] = r32(HOOK_NEXT);
        CALL_AT(r32(HOOK_NEXT), 0, 8004A6D0);
        R[A0] = R[V0] & 0xFF;
        CALL(80049978, 1, 8004A6D8);
        R[V0] = (int32_t)R[V0] >= 0 ? 0 : R[V0];
    out:
        return frame_out(0x18, 0x10, 0);
    default:
        return leave_it(pc);
    }
}

/* Gives each port in turn its step: for the first the first of the two buffers' steps (by the argument a0: 0 for the
 * answer being taken in, anything else for the wait), and for the rest the wait; after each the serial port's control
 * half word is put to 0 and the next port begun (80049774's work with 800497DC); ends when one is not accepted or there is
 * no next (USA 8004A900). */
uint32_t pad_ports_stepped(uint32_t pc)
{
    uint32_t arg, s;
    switch (pc) {
    case 0:
        frame_in(0x20, 0x10, 2);
        R[S1] = RECORDS;
        arg = R[A0];
        R[A1] = arg;
        for (;;) {
            s = R[S1] + r32(PORT_NOW) * 0xF0;
            R[S0] = s;
            R[A0] = s;
            if (R[A1] == 0) { CALL(8004AE54, 1, 8004A944); }
            else { CALL(8004B0B8, 2, 8004A954); }
            s = R[S0];
            R[V0] = mem_r8(s + 0x36);
            mem_w8(s + 0x36, 0);
            mem_w8(s + 0x37, R[V0]);
            w32(STEP, 0);
            chip_w16(r32(SERIAL_AT) + 0xA, 0);
            w32(PORT_NOW, r32(PORT_NOW) + 1);
            if ((int32_t)r32(PORTS_LAST) < (int32_t)r32(PORT_NOW)) { R[V0] = 1; R[A1] = 0xFFFF; break; }
            R[A0] = R[S1] + r32(PORT_NOW) * 0xF0;
            CALL(800497DC, 1, 8004A9B0);
            R[A1] = 0xFFFF;
            if (R[V0] != 0) break;
        }
        return frame_out(0x20, 0x10, 2);
    default:
        return leave_it(pc);
    }
}
