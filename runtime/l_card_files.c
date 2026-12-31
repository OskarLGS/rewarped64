/* The files of the memory card: reading what each is and the games of ours, a file each step, and writing them, in the extra
 * code file (docs/11, "The code of the level files"). Everything is tried three times. */
#include "saves.h"

enum {
    ICONS_KEPT = PAL(3, 1),   /* the European disc keeps one of the three */
    JOINED = 0x8006EAA4, NEW_NAME = 0x8006EAD0, TITLE = 0x8006EAF0, NO_TITLE = 0x8006EAC0, ANOTHER_NAME = 0x8006EAAC, /* texts */
    WIDE = 0x8005C028,        /* pairs: a sign and the second byte of its wide letter; 0xFF, the end */
    WRITING = 0x80072218, FILLING = 0x8007221C, /* a file of ours has just been made, or is half written */
    TURN = 0x80072220,
    WHOLE_TITLE = 0x40,
};

/* The file whose handle is where a0 says is closed, if it was open. 80071408 */
uint32_t card_closed(uint32_t pc)
{
    switch (pc) {
    case 0:
        frame_in(0x18, 0x10, 1);
        R[S0] = R[A0];
        if (i32(R[S0]) >= 0) { R[A0] = r32(R[S0]); CALL(80048C88, 1, 80071430); }
        R[V0] = 0xFFFFFFFFu;
        w32(R[S0], R[V0]);
        return frame_out(0x18, 0x10, 1);
    default: return leave_it(pc);
    }
}

/* After trying a0 times of a1 at most: were they all, a2 is called with a3, and the answer is 1. 8006FE28 */
uint32_t card_tried(uint32_t pc)
{
    switch (pc) {
    case 0:
        frame_in(0x18, 0x10, 0);
        R[V0] = 0;
        if ((int32_t)R[A0] >= (int32_t)R[A1]) {
            uint32_t then = R[A2];
            R[A0] = R[A3];
            CALL_AT(then, 1, 8006FE48);
            R[V0] = 1;
        }
        return frame_out(0x18, 0x10, 0);
    default: return leave_it(pc);
    }
}
#define THREE_TRIED(tries, then, what, ret) R[A0] = (tries); R[A1] = 3; R[A2] = (then); R[A3] = (what); CALL_AT(0x8006FE28, 4, ret)
enum { NOT_READ = 0x8006FE5C, NOT_WRITTEN = 0x8006FF00 };

/* It could not be read (a0: where the handle is, and the slot): again the next picture, until patience is over. 8006FE5C */
uint32_t card_not_read(uint32_t pc)
{
    SPARE(COMPILED | NO_V0);
    switch (pc) {
    case 0:
        frame_in(0x20, 0x10, 2);
        R[S1] = R[A0];
        if (waited()) {
            R[S0] = 0x80060000;
            w32(saves() + C_SLOTS, 0);
            flags_on(F_FAILED); now(NONE);
            if (r32(slot(r32(R[S1] + 4)) + S_OURS)) {
                flags_on(F_LOADED);
                CALL_AT(0x80071A64, 0, 8006FED8);
                CALL_AT(0x800719D8, 0, 8006FEE0);
            }
        }
        R[S0] = 0x80060000;
        R[A0] = r32(R[S1]); CALL_AT(0x80071408, 1, 8006FEEC);
        return frame_out(0x20, 0x10, 2);
    default: return leave_it(pc);
    }
}

/* It could not be written (a0: where the handle is; is it a file just made; are the games half written; its name). One just made
 * is deleted again. 8006FF00 */
uint32_t card_not_written(uint32_t pc)
{
    SPARE(COMPILED | NO_V0);
    switch (pc) {
    case 0:
        frame_in(0x28, 0x10, 4);
        R[S2] = R[A0];
        if (r32(r32(R[S2] + 0xC))) { w32(r32(R[S2] + 0xC), 0); CALL_AT(0x80071BD0, 0, 8006FF3C); }
        if (waited()) { flags_on(F_FAILED); now(NONE); }
        R[A0] = r32(R[S2]); CALL_AT(0x80071408, 1, 8006FF68);
        if (r32(r32(R[S2] + 8))) {
            R[A0] = 60; CALL(8004B2A8, 1, 8006FF88);
            R[S3] = 1;
            for (R[S1] = 0; R[S1] < 9; R[S1]++) {
                R[A0] = r32(R[S2] + 0x10); CALL(80048CC8, 1, 8006FF9C);
                R[S0] = R[V0];
                R[A0] = 20; CALL(8004B2A8, 1, 8006FFA8);
                if (R[S0] == 1) break;
            }
            if (R[S1] < 3) w32(r32(R[S2] + 8), 0);
        }
        return frame_out(0x28, 0x10, 4);
    default: return leave_it(pc);
    }
}

/* Small letters into capitals. 80071470 */
static void in_capitals(uint32_t text) { uint32_t c; for (; (c = mem_r8(text)); text++) if (c - 'a' < 26) mem_w8(text, c - 0x20); }
uint32_t text_in_capitals(uint32_t pc)
{
    (void)pc;
    SPARE(COMPILED | NO_V0);
    in_capitals(R[A0]);
    return R[RA];
}

#ifndef R64_JPN /* that disc keeps the titles as they are in the files, and writes its own ready made */
/* A file's title, in the wide letters of the card's own screen (two bytes each), into plain ones, where it is: 4 bytes after
 * a0; 32 at most. 8007060C */
static void in_plain_letters(uint32_t file)
{
    uint32_t from = file + 4, to = file + 4, n, p;
    for (n = 0; n < 32; n++, from += 2, to++) {
        const uint32_t a = mem_r8(from), b = mem_r8(from + 1);
        uint32_t c = '?';
        if (a < 0x81) { c = a; from--; } /* it was a plain one */
        else if (a == 0xA0) { c = ' '; from--; }
        else if (a == 0x81) {
            c = '.';
            for (p = WIDE; mem_r8(p) != 0xFF; p += 2) if (mem_r8(p + 1) == b) { c = mem_r8(p); break; }
        } else if (a == 0x82) {
            if (b - 0x60 < 26 || b - 0x4F < 10) c = b - 0x1F;
            else if (b - 0x81 < 26) c = b - 0x20;
        } else if (a >= 0xA1 && a < 0xE0) from--; /* one of a single byte that we do not have */
        if (c && c - 0x20 >= 0x5F) c = ' ';
        mem_w8(to, c);
        if (!c) break;
    }
}
uint32_t text_plain(uint32_t pc)
{
    (void)pc;
    SPARE(COMPILED | NO_V0);
    in_plain_letters(R[A0]);
    return R[RA];
}

/* The other way: the text a0, where it is, in a1 wide letters, the rest spaces after its end. 80070760 */
uint32_t text_wide(uint32_t pc)
{
    uint32_t i, p, ended;
    SPARE(COMPILED | NO_V0);
    switch (pc) {
    case 0:
        frame_in(0x60, 0x50, 3);
        R[S2] = R[A0]; R[S1] = R[A1]; R[S0] = 0;
        R[A0] = R[SP] + 0x10; R[A1] = R[S2]; CALL(800480B0, 2, 8007078C);
        for (i = ended = 0; (int32_t)i < (int32_t)R[S1]; i++) {
            const uint32_t c = mem_r8(R[SP] + 0x10 + i);
            uint32_t wide = 0x8140; /* a space */
            if (ended) {}
            else if (c - 'a' < 26) wide = c + 0x8220;
            else if (c - 'A' < 26 || c - '0' < 10) wide = c + 0x821F;
            else {
                for (p = WIDE; mem_r8(p) != 0xFF; p += 2) if (mem_r8(p) == c) { wide = 0x8100 | mem_r8(p + 1); break; }
                if (!c) { ended = 1; wide = 0; }
            }
            mem_w8(R[S2] + i * 2, wide >> 8); mem_w8(R[S2] + i * 2 + 1, wide);
        }
        return frame_out(0x60, 0x50, 3);
    default: return leave_it(pc);
    }
}
#endif

/* Reads the next file of the list. Another game's: its title and how many slots it takes. This game's own, which is the last one
 * in the list: the games kept as well. 8006FFF0 */
uint32_t card_file_read(uint32_t pc)
{
    enum { NAME = 0x10, ICONS = 0x50, HEAD = 0x1D0, FAILS = 0x250, TEXT = 0x268, /* in the stack; FAILS is what card_not_read gets */
#ifdef R64_JPN
           HANDLE = 0x288, FRAME = 0x2B8, UNKNOWN = S7, MANY = S5, PIECE = S6 };
#else
           HANDLE = 0x268, FRAME = 0x298, UNKNOWN = S6, MANY = S7, PIECE = S5 };
#endif
    uint32_t c, k, i, n;
    SPARE(COMPILED | NO_V0);
    switch (pc) {
    case 0: /* s3: the slot; s2: which file; UNKNOWN: its title is not; MANY: how many slots */
        c = saves();
        frame_in(FRAME, FRAME - 0x28, 8);
        R[S1] = 0x80060000; R[UNKNOWN] = 0; R[S3] = r32(c + C_SLOTS);
        w32(R[SP] + FAILS, R[SP] + HANDLE); w32(R[SP] + FAILS + 4, R[S3]);
        w32(R[SP] + HANDLE, 0xFFFFFFFFu);
        if (i32(c + C_FILE) >= i32(c + C_FILES)) { /* that was all */
            flags_off(F_FAILED);
            CALL_AT(0x8007134C, 0, 8007005C);
            now(NONE);
            goto out;
        }
        R[S2] = r32(c + C_FILE); R[S0] = C_LIST + R[S2] * FILE_;
        R[A0] = R[SP] + NAME; R[A1] = JOINED; R[A2] = THE_CARD; R[A3] = c + R[S0]; CALL(80048120, 4, 8007009C);
        R[V0] = 0;
        if (R[S2] == r32(saves() + C_FILES) - 1) { R[A0] = saves() + R[S0]; CALL_AT(0x800713DC, 1, 800700C0); }
        w32(slot(R[S3]) + S_OURS, R[V0] ? 1 : 0);
        R[S0] = 0;
        do {
            R[A0] = R[SP] + NAME; R[A1] = 1; CALL(80048C58, 2, 80070120); /* opened to read */
            w32(R[SP] + HANDLE, R[V0]);
        } while ((int32_t)R[V0] < 0 && ++R[S0] < 3);
        THREE_TRIED(R[S0], NOT_READ, R[SP] + FAILS, 80070150);
        if (R[V0]) goto out;
        R[S1] = BLOCK_; R[S0] = 0;
        do {
            R[A0] = r32(R[SP] + HANDLE); R[A1] = R[SP] + HEAD; R[A2] = BLOCK_; CALL(80048C68, 3, 8007016C);
        } while (R[V0] != BLOCK_ && ++R[S0] < 3);
        THREE_TRIED(R[S0], NOT_READ, R[SP] + FAILS, 80070198);
        if (R[V0]) goto out;
        n = mem_r8(R[SP] + HEAD + 2); /* 0x11 to 0x13: that it has from 1 to 3 icons */
        w32(slot(R[S3]) + S_ICONS, n - 0x10);
        if (n - 0x11 >= 3) {
            R[UNKNOWN] = 1;
            if (n == 3) { /* a file of the same authors' */
                R[A0] = ANOTHER_NAME; R[A1] = saves() + C_LIST + R[S2] * FILE_; CALL(80048090, 2, 80070200);
                if (!R[V0]) w32(0x80069074, 42);
            }
            w32(slot(R[S3]) + S_ICONS, 1);
            if (r32(slot(R[S3]) + S_OURS) && still_waiting()) goto fails;
        }
        R[MANY] = R[UNKNOWN] ? 1 : mem_r8(R[SP] + HEAD + 3);
        k = slot(R[S3]);
        w32(k + S_FILE, R[S2]);
#ifdef R64_JPN
        if (R[UNKNOWN]) {
            for (i = 0; i < 25; i++) mem_w8(R[SP] + TEXT + i, mem_r8(THERE(0x8006EF10) + i));
            R[A0] = k + S_TITLE; R[A1] = R[SP] + TEXT; CALL(800480B0, 2, THERE(80070790));
        } else for (R[S1] = 0; (int32_t)R[S1] < (int32_t)R[MANY]; R[S1]++) /* as it is, and in all the slots it takes */
            for (R[S0] = 0; R[S0] < WHOLE_TITLE; R[S0]++) mem_w8(slot(R[S3] + R[S1]) + S_TITLE + R[S0], mem_r8(R[SP] + HEAD + 4 + R[S0]));
#else
        R[S1] = 0x80060000; R[S0] = R[S3] * SLOT;
        if (!R[UNKNOWN]) {
            mem_w8(k + S_TITLE, 0);
            if (mem_r8(R[SP] + HEAD + 4) & 0x80) in_plain_letters(R[SP] + HEAD);
            mem_w8(R[SP] + HEAD + 0x23, 0);
            R[A0] = k + S_TITLE; R[A1] = R[SP] + HEAD + 4; CALL(800480B0, 2, 800702C4);
        } else for (i = 0; i < 13; i++) mem_w8(k + S_TITLE + i, mem_r8(NO_TITLE + i));
        R[S0] = R[S3] * SLOT; R[S1] = 0x80060000;
        in_capitals(slot(R[S3]) + S_TITLE);
#endif
        if (r32(slot(R[S3]) + S_OURS) && R[UNKNOWN]) R[S2] = saves() + C_GAMES; /* nobody uses it: only to leave what the original leaves */
        if (r32(slot(R[S3]) + S_OURS) && !R[UNKNOWN]) {
            if (i32(slot(R[S3]) + S_ICONS) > 0) {
                R[S4] = R[SP] + ICONS; R[PIECE] = BLOCK_; /* they are read only to go past them */
                for (R[S1] = 0; (int32_t)R[S1] < i32(slot(R[S3]) + S_ICONS); R[S1]++) {
                    R[S0] = 0; R[S2] = R[S1] * BLOCK_;
                    do {
                        R[A0] = r32(R[SP] + HANDLE); R[A1] = R[S4] + R[S2]; R[A2] = BLOCK_; CALL(80048C68, 3, 80070378);
                    } while (R[V0] != BLOCK_ && ++R[S0] < 3);
                    THREE_TRIED(R[S0], NOT_READ, R[SP] + FAILS, 800703A4);
                    if (R[V0]) goto out;
                }
            }
            R[S2] = saves() + C_GAMES; R[S4] = BLOCK_;
            for (R[S1] = 0; R[S1] < BLOCKS; R[S2] += BLOCK_) {
                R[S0] = 0;
                do {
                    R[A0] = r32(R[SP] + HANDLE); R[A1] = R[S2]; R[A2] = BLOCK_; CALL(80048C68, 3, 80070430);
                } while (R[V0] != BLOCK_ && ++R[S0] < 3);
                THREE_TRIED(R[S0], NOT_READ, R[SP] + FAILS, 8007045C);
                if (R[V0]) goto out;
                R[S1]++;
            }
            CALL_AT(0x80071BD0, 0, 80070478);
            if (R[V0]) {
                R[UNKNOWN] = 1;
                if (still_waiting()) goto fails;
            } else { CALL_AT(0x800719D8, 0, 800704B8); }
        }
        R[A0] = R[SP] + HANDLE; CALL_AT(0x80071408, 1, 800704C0);
        if (R[UNKNOWN]) {
            if (r32(slot(R[S3]) + S_OURS)) {
                flags_on(F_LOADED);
                CALL_AT(0x80071A64, 0, 80070504);
                CALL_AT(0x800719D8, 0, 8007050C);
            }
        } else for (n = 1; (int32_t)n < (int32_t)R[MANY]; n++) /* the others it takes, the same */
            for (i = 0; i < SLOT; i += 4) w32(slot(R[S3] + n) + i, r32(slot(R[S3]) + i));
        c = saves();
        w32(c + C_FILE, r32(c + C_FILE) + 1); w32(c + C_SLOTS, r32(c + C_SLOTS) + R[MANY]);
        goto out;
fails:
        R[A0] = R[SP] + FAILS; CALL_AT(0x8006FE5C, 1, 800704A8);
out:    return frame_out(FRAME, FRAME - 0x28, 8);
    default: return leave_it(pc);
    }
}

#ifdef R64_JPN
/* Its title in wide letters, whose two bytes are the other way round in a file; after its end, spaces. */
static void title_put(uint32_t to)
{
    enum { TITLE_THERE = THERE(0x8005C3DC), SPACE_ = 0x8140 };
    uint32_t n = 0, v;
    do { v = mem_r16(TITLE_THERE + 2 * n); mem_w16(to + 2 * n, v); n++; } while (v);
    for (; n < 32; n++) mem_w16(to + 2 * n, SPACE_);
    for (n = 0; n < 32; n++) { v = mem_r16(to + 2 * n); mem_w16(to + 2 * n, (v >> 8 | v << 8) & 0xFFFF); }
}
#endif

/* Writes the games (a0: the errand). First the file of ours there was is deleted, then a new one is made, then it is filled: a head
 * with a title and the icon, and the games. 800708C0 */
uint32_t card_file_written(uint32_t pc)
{
    enum { FAILS = 0x18, NAME = 0x30, ICON = 0x70, HEAD = 0x1F0, COLOURS_ = 0x250, HANDLE = 0x270 }; /* in the stack */
    uint32_t c, i;
    SPARE(COMPILED | NO_V0);
    switch (pc) {
    case 0: /* s4: the errand; s3: the slot chosen, 0 if a new one */
        frame_in(0x298, 0x278, 6);
        c = saves();
        R[S4] = R[A0];
        w32(R[SP] + HANDLE, 0xFFFFFFFFu);
        R[S3] = i32(c + C_SLOTS) > 0 && i32(c + C_CHOSEN) < i32(c + C_SLOTS) ? slot(r32(c + C_CHOSEN)) : 0;
        R[S0] = WRITE;
        if (R[S4] == WRITE) { w32(TURN, 0); w32(WRITING, 0); w32(FILLING, 0); }
        w32(R[SP] + FAILS, R[SP] + HANDLE); w32(R[SP] + FAILS + 8, WRITING); w32(R[SP] + FAILS + 0xC, FILLING); w32(R[SP] + FAILS + 0x10, R[SP] + NAME);
        if (R[S3] && !r32(R[S3] + S_OURS)) { /* over another game's file: that one goes */
            R[A0] = R[SP] + NAME; R[A1] = JOINED; R[A2] = THE_CARD; R[A3] = saves() + C_LIST + r32(R[S3] + S_FILE) * FILE_; CALL(80048120, 4, 800709C0);
            if (R[S4] == R[S0]) {
                R[A0] = 20; CALL(8004B2A8, 1, 800709D0);
                R[S2] = 1; R[S1] = 0;
                do {
                    R[A0] = R[SP] + NAME; CALL(80048CC8, 1, 800709E0);
                    R[S0] = R[V0];
                    R[A0] = 20; CALL(8004B2A8, 1, 800709EC);
                } while (R[S0] != 1 && ++R[S1] < 3);
                THREE_TRIED(R[S1], NOT_WRITTEN, R[SP] + FAILS, 80070A18);
                if (!R[V0]) now(WRITE_NEW);
                goto out;
            }
        } else if (R[S4] == WRITE) { now(WRITE_NEW); R[S4] = WRITE_NEW; }
        R[S5] = 0x80060000;
        if (R[S3] && r32(R[S3] + S_OURS)) {
            R[A0] = R[SP] + NAME; R[A1] = JOINED; R[A2] = THE_CARD; R[A3] = saves() + C_LIST + r32(R[S3] + S_FILE) * FILE_; CALL(80048120, 4, 80070A94);
        } else { /* a new name: with a number, one more than the last of ours */
            R[S1] = r32(saves() + C_FILES) - 1; R[S2] = 0;
            if ((int32_t)R[S1] >= 0) {
                R[S0] = C_LIST + R[S1] * FILE_;
                R[A0] = saves() + R[S0]; CALL_AT(0x800713DC, 1, 80070AD0);
                if (R[V0]) R[S2] = (mem_r8(saves() + R[S0] + 12) - '0') * 10 + mem_r8(saves() + R[S0] + 13) - '0' + 1;
            }
            if ((int32_t)R[S2] >= 100) R[S2] = 99;
            R[A0] = R[SP] + NAME; R[A1] = NEW_NAME; R[A2] = THE_CARD; R[A3] = IS_OURS;
            w32(R[SP] + 0x10, R[S2]); w32(R[SP] + 0x14, r32(TURN));
            CALL(80048120, 4, 80070B44);
        }
        if (R[S4] == WRITE_NEW && !(R[S3] && r32(R[S3] + S_OURS))) {
            R[S1] = 0;
            R[A0] = 20; CALL(8004B2A8, 1, 80070B6C);
            do {
                R[A0] = R[SP] + NAME; R[A1] = 0x10200; CALL(80048C58, 2, 80070B80); /* made, of one slot */
                w32(R[SP] + HANDLE, R[V0]);
            } while ((int32_t)R[V0] < 0 && ++R[S1] < 3);
            THREE_TRIED(R[S1], NOT_WRITTEN, R[SP] + FAILS, 80070BB0);
            if (R[V0]) goto out;
            R[A0] = R[SP] + HANDLE; CALL_AT(0x80071408, 1, 80070BC0);
            w32(WRITING, 1);
            now(WRITE_OVER);
            goto out;
        }
        if (R[S4] == WRITE_NEW) now(WRITE_OVER);
        R[S1] = 0;
        do {
            R[A0] = R[SP] + NAME; R[A1] = 2; CALL(80048C58, 2, 80070BFC); /* opened to write */
            w32(R[SP] + HANDLE, R[V0]);
        } while ((int32_t)R[V0] < 0 && ++R[S1] < 3);
        THREE_TRIED(R[S1], NOT_WRITTEN, R[SP] + FAILS, 80070C2C);
        if (R[V0]) goto out;
        for (i = 0; i < BLOCK_; i += 4) w32(R[SP] + HEAD + i, 0);
        R[S1] = 0xFFFFFFFFu; R[S0] = R[SP] + HEAD + 4;
        mem_w8(R[SP] + HEAD, 'S'); mem_w8(R[SP] + HEAD + 1, 'C'); mem_w8(R[SP] + HEAD + 2, 0x10 + ICONS_KEPT); mem_w8(R[SP] + HEAD + 3, 1); /* so many icons, one slot */
#ifdef R64_JPN
        title_put(R[SP] + HEAD + 4);
#else
        R[A0] = R[S0]; R[A1] = TITLE; CALL(80048120, 2, 80070C7C);
        R[A0] = R[S0]; R[A1] = 32; CALL_AT(0x80070760, 2, 80070C88);
#endif
        R[S1] = 0; R[S2] = BLOCK_; R[S0] = GAME;
        R[A0] = 2; R[A1] = r32(G_ICON); R[A2] = 0; R[A3] = R[SP] + COLOURS_; w32(R[SP] + 0x10, R[SP] + ICON); w32(R[SP] + 0x14, 0);
        CALL(80018820, 4, 80070CB8);
        R[A0] = 2; R[A1] = r32(G_ICON); R[A2] = 0; R[A3] = 0; w32(R[SP] + 0x10, R[SP] + ICON + BLOCK_); w32(R[SP] + 0x14, 0);
        CALL(80018820, 4, 80070CD8);
        R[A0] = 2; R[A1] = r32(G_ICON); R[A2] = 0x100; R[A3] = 0; w32(R[SP] + 0x10, R[SP] + ICON + 2 * BLOCK_); w32(R[SP] + 0x14, 0);
        CALL(80018820, 4, 80070CF8);
        do {
            R[A0] = r32(R[SP] + HANDLE); R[A1] = R[SP] + HEAD; R[A2] = BLOCK_; CALL(80048C78, 3, 80070D08);
        } while (R[V0] != BLOCK_ && ++R[S1] < 3);
        THREE_TRIED(R[S1], NOT_WRITTEN, R[SP] + FAILS, 80070D34);
        if (R[V0]) goto out;
        R[S2] = R[SP] + ICON; R[S4] = BLOCK_;
        for (R[S3] = 0; R[S3] < ICONS_KEPT; R[S3]++) {
            R[S1] = 0; R[S0] = R[S3] * BLOCK_;
            do {
                R[A0] = r32(R[SP] + HANDLE); R[A1] = R[S2] + R[S0]; R[A2] = BLOCK_; CALL(80048C78, 3, 80070D5C);
            } while (R[V0] != BLOCK_ && ++R[S1] < 3);
            THREE_TRIED(R[S1], NOT_WRITTEN, R[SP] + FAILS, 80070D88);
            if (R[V0]) goto out;
        }
        R[S1] = 0; R[S3] = 0;
        CALL_AT(0x80071B5C, 0, 80070DA4);
        w32(FILLING, 1);
        R[S4] = BLOCK_; R[S0] = saves() + C_GAMES;
        for (R[S2] = 0; R[S2] < BLOCKS; R[S0] += BLOCK_) {
            R[S1] = 0;
            do {
                R[A0] = r32(R[SP] + HANDLE); R[A1] = R[S0]; R[A2] = BLOCK_; CALL(80048C78, 3, 80070DD8);
            } while (R[V0] != BLOCK_ && ++R[S1] < 3);
            THREE_TRIED(R[S1], NOT_WRITTEN, R[SP] + FAILS, 80070E04);
            if (R[V0]) goto out;
            R[S2]++;
        }
        R[S3] = 1;
        CALL_AT(0x80071BD0, 0, 80070E2C); /* the sum out of them again */
        w32(FILLING, 0);
        R[A0] = R[SP] + HANDLE; CALL_AT(0x80071408, 1, 80070E3C);
        flags_off(F_FAILED); now(NONE);
        CALL_AT(0x800714AC, 0, 80070E54); /* and what the card has is looked at anew */
        flags_off(F_CHANGED);
out:    return frame_out(0x298, 0x278, 6);
    default: return leave_it(pc);
    }
}
