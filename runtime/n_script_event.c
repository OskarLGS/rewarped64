/* Sending a script event to an object (USA 8001DB38).
 *
 * Checks that the target object exists and supports the event index (a2 >> 8), optionally runs
 * the target's pre-event hook (object + 0xCC), looks up the event's entry in the object type's
 * table, and either invokes a script handler (when bit 15 is set) or asks 8001D2D4 to change
 * state if the object's mask allows it. */
#include "parts.h"
#include "n_object.h"

int push_frame(void);

static inline void push_frame_args(uint32_t o, uint32_t nargs, uint32_t tag)
{
    R[A0] = o;
    R[A1] = nargs;
    R[A2] = tag;
    push_frame();
}

uint32_t script_event(uint32_t pc)
{
    switch (pc) {
    case 0: {
        uint32_t sender, target, event, count, type_info, hook;
        frame_in(0x80, 0x60, 6);
        R[S2] = sender = R[A0];
        R[S0] = target = R[A1];
        R[S3] = event = R[A2];
        R[S4] = count = R[A3];
        R[S5] = r32(R[SP] + 0x90u);

        if (!target || !r32(target)) goto fail;
        type_info = r32(r32(target + 0xCu) + 0x10u);
        if (((int32_t)event >> 8) >= i32(type_info + 0x10u)) goto fail;

        if (sender) w32(sender + 0xD4u, 1u);
        w32(target + 0x5Cu, sender);
        hook = r32(target + 0xCCu);
        if (hook) {
            uint32_t top = r32(target + O_TOP);
            w32(top, event);
            w32(top + 4u, R[S5]);
            w32(target + O_TOP, top + 8u);
            push_frame_args(target, 2u, 0xFFFFu);
            w32(target + O_PLACE, hook);
            R[A0] = target;
            R[A1] = 8u;
            R[A2] = R[SP] + 0x10u;
            DEAD(NO_V0);
            CALL(80038E28, 3, 8001DC08);
            {
                uint32_t res = R[V0];
                if (res != 0xFFFFFFE6u) {
                    if ((int32_t)res >= (int32_t)0xFFFFFF02u) {
                        R[V0] = res;
                        SPARE(COMPILED);
                        return frame_out(0x80, 0x60, 6);
                    }
                    R[S1] = r32(R[SP] + 0x10u);
                }
                if (R[S2]) w32(R[S2] + 0xD4u, r32(R[SP] + 0x14u));
                if ((int32_t)res < (int32_t)0xFFFFFF02u) goto dispatch_state;
            }
        }
    }

    {
        uint32_t target = R[S0], sender = R[S2], event = R[S3], entry, i, top;
        uint32_t code = r32(target + 0xCu);
        entry = mem_r16(r32(code + 0x1Cu) + ((uint32_t)((int32_t)event >> 8) << 1));
        R[S1] = entry;
        if (sender) w32(sender + 0xD4u, entry != 0xFFu);
        if (entry & 0x8000u) {
            uint32_t args = R[S5], count = R[S4];
            w32(target + 0x11Cu, event);
            top = r32(target + O_TOP);
            for (i = 0; (int32_t)i < (int32_t)count; i++, top += 4u)
                w32(top, r32(args + i * 4u));
            w32(target + O_TOP, top);
            push_frame_args(target, count, 0xFFFFu);
            w32(target + O_PLACE, r32(code + 0x14u) + ((entry & 0x3FFFu) << 2));
            R[A0] = target;
            R[A1] = 3u;
            R[A2] = 0u;
            DEAD(NO_V0);
            CALL(80038E28, 3, 8001DCE4);
            R[V0] = 0xFFFFFF01u;
            SPARE(COMPILED);
            return frame_out(0x80, 0x60, 6);
        }
    }

    dispatch_state: {
        uint32_t target = R[S0], entry = R[S1], event = R[S3], flags, mask, blocked;
        if (entry == 0xFFu) {
            R[V0] = 0xFFFFFF01u;
            SPARE(COMPILED);
            return frame_out(0x80, 0x60, 6);
        }
        flags = r32(target + 0xB0u);
        if (event == 0x1800u || event == 0x2600u || event == 0x1900u || event == 0x2500u)
            flags &= ~2u;
        mask = r32(r32(r32(target + 0xCu) + 0x20u) + (entry << 4));
        if (target == r32(HERO) && (r32(target + O_MODE) - 2u) < 3u)
            blocked = (flags | 0x402u) & mask;
        else
            blocked = flags & mask;
        if (blocked) goto fail;
        w32(target + 0x11Cu, event);
        if (event == 0x1800u || event == 0x1900u)
            w32(target + O_IS, r32(target + O_IS) | 0x10000u);
        R[A0] = target;
        R[A1] = entry;
        R[A2] = R[S4];
        R[A3] = R[S5];
        DEAD(NO_V0);
        CALL(8001D2D4, 4, 8001DDB0);
        R[V0] = 0xFFFFFF01u;
        SPARE(COMPILED);
        return frame_out(0x80, 0x60, 6);
    }

    fail:
        if (R[S2]) w32(R[S2] + 0xD4u, 0u);
        R[V0] = 0xFFFFFF01u;
        SPARE(COMPILED);
        return frame_out(0x80, 0x60, 6);

    default:
        return leave_it(pc);
    }
}
