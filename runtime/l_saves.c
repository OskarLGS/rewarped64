/* The games kept, in the extra code file (docs/11, "The code of the level files"): the record they are in, four games
 * and the best times; taking the game being played there and back, their sum, and what the scripts ask for. */
#include "saves.h"

/* Four functions left empty. 80070EF4, 80070EFC, 80070F04, 80071C54 */
uint32_t nothing(uint32_t pc) { (void)pc; return R[RA]; }

/* The small ones of saves.h, for whoever calls them from outside. 80070F0C */
uint32_t saves_wait_for(uint32_t pc) { (void)pc; wait_for(R[A0]); R[V0] = 0; return R[RA]; }
/* 80070F28 */
uint32_t saves_waited(uint32_t pc) { (void)pc; R[V0] = (uint32_t)waited(); return R[RA]; }
/* 80071500 */
uint32_t saves_nothing_known(uint32_t pc) { (void)pc; nothing_known(R[A0]); R[V0] = 0; return R[RA]; }
/* 80071564 */
uint32_t saves_flags_on(uint32_t pc) { (void)pc; flags_on(R[A0]); R[V0] = 0; return R[RA]; }
/* 80071590 */
uint32_t saves_flags_off(uint32_t pc) { (void)pc; flags_off(R[A0]); R[V0] = 0; return R[RA]; }
/* 800715B4 */
uint32_t saves_now(uint32_t pc) { (void)pc; now(R[A0]); R[V0] = 0; return R[RA]; }
/* 80071630 */
uint32_t saves_errand(uint32_t pc) { (void)pc; R[V0] = errand(); return R[RA]; }
/* 80071648 */
uint32_t saves_flags(uint32_t pc) { (void)pc; R[V0] = flags(); return R[RA]; }
/* 80071660 */
uint32_t saves_from_nothing(uint32_t pc) { (void)pc; from_nothing(R[A0]); R[V0] = 0; return R[RA]; }

/* The record is made. 800716A0 */
uint32_t saves_made(uint32_t pc)
{
    switch (pc) {
    case 0:
        frame_in(0x18, 0x10, 0);
        R[A0] = 1; R[A1] = C_ALL;
        CALL(800115D0, 2, 800716B4);
        w32(SAVES, R[V0]);
        w32(0x80069070, R[V0] + C_GAMES);
        if (r32(0x8006090C)) flags_on(F_CHANGED); else flags_off(F_CHANGED); /* left there by saves_freed */
        from_nothing(F_NO_CARD);
        CALL_AT(0x80071A64, 0, 800716FC);
        R[V0] = 0;
        return frame_out(0x18, 0x10, 0);
    default: return leave_it(pc);
    }
}

/* And let go. 8007170C */
uint32_t saves_freed(uint32_t pc)
{
    switch (pc) {
    case 0:
        frame_in(0x18, 0x10, 1);
        w32(0x8006090C, r32(or_low(saves() + C_FLAGS)) >> 4 & 1); /* there may be no record */
        if (saves()) {
            R[S0] = 0x80060000; R[A0] = saves();
            CALL(8001152C, 1, 80071740);
            w32(SAVES, 0);
        }
        R[V0] = 0;
        return frame_out(0x18, 0x10, 1);
    default: return leave_it(pc);
    }
}

/* Everything as if there were no card, if the record is there. 80071930 */
uint32_t saves_forgotten(uint32_t pc)
{
    (void)pc;
    R[V0] = !saves();
    if (!R[V0]) from_nothing((flags() & F_CHANGED) | F_NO_CARD);
    return R[RA];
}

/* The games are looked for again, unless something is under way. 800714AC */
uint32_t saves_looked_for(uint32_t pc)
{
    switch (pc) {
    case 0:
        frame_in(0x18, 0x10, 0);
        R[V0] = 1;
        if (!(flags() & F_NOT_NOW)) {
            CALL_AT(0x80071A64, 0, 800714D0);
            now(LOOK); wait_for(0x40);
            w32(saves() + C_TRIES, 0);
            R[V0] = 0;
        }
        return frame_out(0x18, 0x10, 0);
    default: return leave_it(pc);
    }
}

/* The games are to be written: over this game's own file, or as the slot after the last. 800717D8 */
uint32_t saves_write(uint32_t pc)
{
    uint32_t n = 0;
    (void)pc;
    if (flags() & F_NOT_NOW) { flags_on(F_FAILED); R[V0] = 1; return R[RA]; }
    while (!r32(slot(n) + S_OURS))
        if ((int32_t)++n >= i32(saves() + C_SLOTS)) { n = r32(saves() + C_SLOTS); break; }
    now(WRITE); wait_for(0x20);
    w32(saves() + C_CHOSEN, n);
    R[V0] = 0;
    return R[RA];
}

/* The card is to be formatted. 800718D0 */
uint32_t saves_format(uint32_t pc)
{
    (void)pc;
    R[V0] = errand() != NONE && errand() != NEW_CARD;
    if (R[V0]) flags_on(F_FAILED); else { now(FORMAT); wait_for(6); }
    return R[RA];
}

/* The slots' titles: none. 8007152C */
uint32_t saves_no_titles(uint32_t pc)
{
    (void)pc;
    no_titles();
    R[V0] = 0;
    return R[RA];
}

/* A game (a0) with nothing in it; a1: its best times go as well. 80071ABC */
uint32_t saves_empty(uint32_t pc)
{
    uint32_t i;
    SPARE(COMPILED | NO_V0);
    switch (pc) {
    case 0:
        frame_in(0x18, 0x10, 1);
        R[S0] = R[A0];
        if (R[A1]) {
            R[A1] = 0; R[A2] = GAME_KEPT;
            CALL(80048100, 3, 80071ADC);
        } else for (i = 0; i < K_TIMES; i += 4) w32(R[S0] + i, 0);
        w32(R[S0] + K_MARK, MARK_OF_OURS); w32(R[S0] + K_EMPTY, 1);
        w32(R[S0] + K_NAME, r32(0x8006EB08)); mem_w16(R[S0] + K_NAME + 4, mem_r16(0x8006EB0C));
        w32(R[S0] + 0x20, 99); w32(R[S0] + 0x2C, 5);
        w32(R[S0] + 0x70, 255); w32(R[S0] + 0x74, 255);
        return frame_out(0x18, 0x10, 1);
    default: return leave_it(pc);
    }
}

/* The four. 80071A64 */
uint32_t saves_all_empty(uint32_t pc)
{
    SPARE(COMPILED | NO_V0);
    switch (pc) {
    case 0:
        frame_in(0x20, 0x10, 3);
        R[S2] = 0x80060000;
        for (R[S1] = 0, R[S0] = C_GAMES; R[S1] < 4; R[S0] += GAME_KEPT) {
            R[S1]++;
            R[A0] = saves() + R[S0]; R[A1] = 1;
            CALL_AT(0x80071ABC, 2, 80071A98);
        }
        return frame_out(0x20, 0x10, 3);
    default: return leave_it(pc);
    }
}

/* The four games' names are written where the pictures are, 40 letters each. 800719D8 */
uint32_t saves_names_drawn(uint32_t pc)
{
    SPARE(COMPILED | NO_V0);
    switch (pc) {
    case 0:
        frame_in(0x30, 0x18, 4);
        if (r32(G_PICTURES)) {
            R[S3] = GAME; R[S2] = 0x80060000;
            for (R[S0] = 0, R[S1] = C_GAMES; R[S0] < 4; R[S1] += GAME_KEPT) {
                R[A0] = r32(G_PICTURES); R[A1] = R[S0] << 8; R[A2] = saves() + R[S1] + K_NAME; R[A3] = 0x28;
                w32(R[SP] + 0x10, 1);
                R[S0]++;
                CALL(800185C8, 4, 80071A3C);
            }
        }
        return frame_out(0x30, 0x18, 4);
    default: return leave_it(pc);
    }
}

static uint32_t sum_of(uint32_t from, uint32_t words)
{
    uint32_t sum = 0x12345678;
    for (; words; words--, from += 4) sum += r32(from);
    return sum;
}
/* 80071C5C */
uint32_t saves_sum(uint32_t pc) { (void)pc; R[V0] = sum_of(R[A0], R[A1]); return R[RA]; }

/* Before they are written: their sum, with a number at random among them. 80071B5C */
uint32_t saves_summed(uint32_t pc)
{
    switch (pc) {
    case 0:
        frame_in(0x20, 0x10, 2);
        R[S0] = saves() + C_GAMES;
        w32(R[S0] + K_MARK, MARK_OF_OURS);
        R[A0] = 999999;
        CALL(80032160, 1, 80071B8C);
        w32(R[S0] + K_SALT, R[V0]); w32(R[S0] + K_SUM, 0);
        R[V0] = sum_of(R[S0], GAME_KEPT); /* so many words, all four */
        w32(R[S0] + K_SUM, R[V0]);
        return frame_out(0x20, 0x10, 2);
    default: return leave_it(pc);
    }
}

/* And when they are read: 0 if they are right; 1, the sum is not, or 2, they are not games of ours: then all are emptied. 80071BD0 */
uint32_t saves_right(uint32_t pc)
{
    uint32_t sum;
    switch (pc) {
    case 0:
        frame_in(0x20, 0x10, 2);
        R[S1] = saves(); R[S0] = r32(R[S1] + C_GAMES + K_SUM);
        w32(R[S1] + C_GAMES + K_SUM, 0);
        sum = sum_of(R[S1] + C_GAMES, GAME_KEPT);
        R[V0] = 0;
        if (sum != R[S0] || r32(R[S1] + C_GAMES + K_MARK) != MARK_OF_OURS) {
            R[S0] = sum != R[S0] ? 1 : 2;
            CALL_AT(0x80071A64, 0, 80071C3C);
            R[V0] = R[S0];
        }
        return frame_out(0x20, 0x10, 2);
    default: return leave_it(pc);
    }
}

/* The best times: three for each of forty levels, nine bytes each: the time in three, the lowest first, whose it is, and
 * what goes with it. Those of the game being played and those of the card become the three best of both, in both places.
 * After the three, nine bytes more, which are only taken to the card. 80071E14 */
enum { TIME = 9, LEVEL_TIMES = 0x24 };
static uint32_t time_at(uint32_t a) { return mem_r8(a) | mem_r8(a + 1) << 8 | mem_r8(a + 2) << 16; }
static void copied(uint32_t to, uint32_t from) { int i; for (i = 0; i < TIME; i++) mem_w8(to + i, mem_r8(from + i)); }
static void put_among(uint32_t best, uint32_t one)
{
    const int32_t time = (int32_t)time_at(one);
    int place, k;
    if (!time) return;
    for (place = 0; place < 3; place++) {
        const uint32_t other = best + place * TIME;
        const int32_t its = (int32_t)time_at(other);
        if (!its || time < its) break;
        if (time > its) continue;
        for (k = 3; k < TIME && mem_r8(one + k) == mem_r8(other + k); k++) ;
        if (k == TIME) return; /* it is there */
    }
    if (place == 3) return;
    for (k = 2; k > place; k--) copied(best + k * TIME, best + (k - 1) * TIME);
    copied(best + place * TIME, one);
}
static void times_of_both(void)
{
    int level, k;
    for (level = 0; level < 40; level++) {
        const uint32_t ours = TIMES_NOW + level * LEVEL_TIMES;
        const uint32_t kept_ = saves() + C_GAMES + K_TIMES + level * LEVEL_TIMES + (level < 20 ? 0 : TIMES_OF_HALF); /* the last twenty's are farther on */
        copied(kept_ + 3 * TIME, ours + 3 * TIME);
        for (k = 0; k < 3; k++) put_among(kept_, ours + k * TIME);
        for (k = 0; k < 3; k++) copied(ours + k * TIME, kept_ + k * TIME);
    }
}
uint32_t saves_times(uint32_t pc)
{
    (void)pc;
    times_of_both();
    R[V0] = 0;
    return R[RA];
}

/* The game being played goes to the kept one a0. 80071C8C */
uint32_t saves_put(uint32_t pc)
{
    uint32_t i, k;
    switch (pc) {
    case 0:
        frame_in(0x18, 0x10, 0);
        R[V0] = 1;
        if (saves()) {
            k = kept(R[A0]);
            w32(k + K_EMPTY, 0);
            for (i = 0; i < VALUES; i++) w32(k + K_VALUES + i * 4, r32(VALUES_NOW + i * 4));
            times_of_both();
            CALL_AT(0x800719D8, 0, 80071D24);
            R[V0] = 0;
        }
        return frame_out(0x18, 0x10, 0);
    default: return leave_it(pc);
    }
}

/* The name of the kept game a0 is the name now. 80071D38 */
uint32_t saves_name_got(uint32_t pc)
{
    switch (pc) {
    case 0:
        frame_in(0x18, 0x10, 1);
        R[V0] = 1;
        if (saves()) {
            R[S0] = NAME_NOW;
            R[A1] = kept(R[A0]) + K_NAME; R[A0] = NAME_NOW;
            CALL(800480B0, 2, 80071D84);
            w32(NAME_SHOWN, NAME_NOW);
            R[V0] = 0;
        }
        return frame_out(0x18, 0x10, 1);
    default: return leave_it(pc);
    }
}

/* The other way. 80071DA8 */
uint32_t saves_name_put(uint32_t pc)
{
    switch (pc) {
    case 0:
        frame_in(0x18, 0x10, 0);
        R[V0] = 1;
        if (saves()) {
            R[A0] = kept(R[A0]) + K_NAME; R[A1] = NAME_NOW;
            CALL(800480B0, 2, 80071DF0);
            CALL_AT(0x800719D8, 0, 80071DF8);
            R[V0] = 0;
        }
        return frame_out(0x18, 0x10, 0);
    default: return leave_it(pc);
    }
}

/* Has the kept game a0 the name of now? 80071880 */
uint32_t saves_same_name(uint32_t pc)
{
    switch (pc) {
    case 0:
        frame_in(0x18, 0x10, 0);
        R[A1] = kept(R[A0]) + K_NAME; R[A0] = NAME_NOW;
        CALL(80048090, 2, 800718C0);
        R[V0] = !R[V0];
        return frame_out(0x18, 0x10, 0);
    default: return leave_it(pc);
    }
}

/* The kept game a0 is the one to play; when it is the one being played already, only its name and the times. 80072094 */
uint32_t saves_got(uint32_t pc)
{
    uint32_t i;
    switch (pc) {
    case 0:
        frame_in(0x20, 0x10, 2);
        R[V0] = 1;
        if (saves()) {
            R[S1] = kept(R[A0]);
            R[V0] = 0;
            if (r32(WHICH_NOW) && r32(WHICH_NOW) == r32(R[S1] + K_WHICH)) { CALL_AT(0x80071880, 1, 80072100); }
            if (!R[V0]) for (i = 0; i < VALUES; i++) w32(VALUES_NOW + i * 4, r32(R[S1] + K_VALUES + i * 4));
            R[S0] = NAME_NOW;
            R[A0] = NAME_NOW; R[A1] = R[S1] + K_NAME;
            CALL(800480B0, 2, 80072170);
            w32(NAME_SHOWN, NAME_NOW);
            times_of_both();
            R[V0] = 0;
        }
        return frame_out(0x20, 0x10, 2);
    default: return leave_it(pc);
    }
}

/* Everything is stopped and another program of the disc takes the place of this one. 80072194 */
uint32_t another_program(uint32_t pc)
{
    switch (pc) {
    case 0:
#ifdef R64_JPN
        frame_in(0x18, 0x10, 1);
        R[S0] = R[A0]; /* that disc has two to choose from */
#else
        frame_in(0x18, 0x10, 0);
#endif
        R[A0] = 0x80061030; CALL(80015110, 1, 800721A8);
        CALL(80015658, 0, 800721B0);
        CALL(80048BC0, 0, 800721B8);
        CALL(80048BA8, 0, 800721C0);
#ifdef R64_JPN
        R[A0] = R[S0] == 1 ? THERE(0x8006EF70) : THERE(0x8006EF88); R[A1] = 0x801FFF00; R[A2] = 0; CALL(80048B88, 3, THERE(800724F4));
        return frame_out(0x18, 0x10, 1);
#else
        R[A0] = 0x8006EB10; R[A1] = 0x801FFF00; R[A2] = 0; CALL(80048B88, 3, 800721D8);
        return frame_out(0x18, 0x10, 0);
#endif
    default: return leave_it(pc);
    }
}
