/* The camera put back to its starting state (USA 80026038), and the small function that does it and answers -0xFF (80026018).
 * Names are guesses. */
#include "parts.h"
#include "n_object.h"

enum { VIEW = 0x80065C90, STATE = 0x8005C634, SPOT = 0x80069120 };

uint32_t camera_reset(uint32_t pc);

/* Clears the camera's counters and flags, sets the two "mode" words to 0x1001 and the step words to 0x10, then asks for the
 * neighbour 1 (8002437C). */
uint32_t camera_reset(uint32_t pc)
{
    switch (pc) {
    case 0:
        frame_in(0x18, 0x10, 0);
        w32(VIEW + 0xF8u, 0);
        w32(STATE, 0x10);
        w32(STATE + 0x54u, 0);
        w32(STATE + 0x58u, 0);
        w32(STATE + 0x38u, 0);
        mem_w8(STATE + 0xAu, 0);
        w32(VIEW + 0x118u, 0x1001);
        w32(STATE + 0x20u, 0x1001);
        w32(STATE + 0x30u, 0);
        w32(STATE + 0x34u, 0);
        w32(VIEW + 0xF0u, 0x10);
        w32(STATE + 0x70u, 0);
        w32(STATE + 0x6Cu, 0);
        w32(STATE + 0x68u, 0);
        w32(SPOT, 0x100);
        R[A0] = 1;
        R[V0] = 0x100;
        R[A1] = 0x10; /* left as the original leaves them */
        R[V1] = 0x80070000u;
        DEAD(NO_V0);
        CALL(8002437C, 1, 800260A4);
        SPARE(COMPILED);
        return frame_out(0x18, 0x10, 0);
    default:
        return leave_it(pc);
    }
}

/* Resets the camera and answers -0xFF. */
uint32_t camera_reset_asked(uint32_t pc)
{
    switch (pc) {
    case 0:
        frame_in(0x18, 0x10, 0);
        DEAD(NO_V0);
        CALL(80026038, 0, 80026028);
        R[V0] = 0xFFFFFF01u;
        SPARE(COMPILED);
        return frame_out(0x18, 0x10, 0);
    default:
        return leave_it(pc);
    }
}
