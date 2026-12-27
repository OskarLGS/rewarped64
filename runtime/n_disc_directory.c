/* Reading the disc's directory (USA 800322D0). The game wants to know where on the disc each of its level files is, and does
 * not keep the list: at the start it reads the disc's own table of contents, the way any program of the console can. A
 * sector of 0x800 bytes is taken from the memory pool; the disc's descriptor sector (number 0x10) says by its
 * five letters (the format's mark) that this is a disc of the usual kind, and where the root directory is (the word at +0x8C);
 * the directory's records are walked twice: records are a length byte, a place (a word at +2), a size (at +0xA), and a name
 * (its length at +0x20 and the name after it). The first walk looks for the records of names of two letters
 * (a letter S and a digit) and keeps their places for the second, which goes over each of the (up to four) directories they
 * lead to; every record there with a name starting with S and two hexadecimal digits (more of them: a letter D after) puts its
 * place and size into the game's table of files (12 bytes a file, from 0x8006C4D8): the place's 23 bits and size's 17 bits
 * in two words for those with a D, the place alone for the rest, and the one called as a fourth name has a record of
 * its own. Answers 1 when it all went well and 0 when a sector would not read or the disc's mark is not there. The sector's
 * space goes back to the pool either way. */
#include "parts.h"
#include "n_object.h"

int block_new(void);
int block_give_back(void);

enum { FILES = 0x8006C4D8, SECTOR = 0x800 };

/* A word anywhere, as the original reads it with its two halves of an unaligned load. */
static uint32_t word_at(uint32_t a) { return mem_r8(a) | mem_r8(a + 1) << 8 | mem_r8(a + 2) << 16 | (uint32_t)mem_r8(a + 3) << 24; }

/* The bits of a record's place and size put into the words of a file's entry. */
static void keep_place_size(uint32_t rec)
{
    w32(rec, (r32(rec) & 0xFF800000u) | (r32(R[SP] + 0x40) & 0x007FFFFFu));
    w32(rec + 4, (r32(rec + 4) & 0xFFFE0000u) | (r32(R[SP] + 0x48) & 0x0001FFFFu));
}

/* What each register has: the Japanese disc's compiler chose others. */
#ifdef R64_JPN
#define WHICH R[S3]
#define BLOCK R[S4]
#define LIST R[S2]
#define NAME R[S7]
#define PAST R[FP]
#define ANY r32(R[SP] + 0x4C)
#define ANY_SET(v) w32(R[SP] + 0x4C, v)
#define SAVED 9
#else
#define WHICH R[S2]
#define BLOCK R[S3]
#define LIST R[S4]
#define NAME R[S5]
#define PAST R[S6]
#define ANY R[S7]
#define ANY_SET(v) (R[S7] = (v))
#define SAVED 8
#endif

uint32_t disc_directory_read(uint32_t pc)
{
    uint32_t v, i, c1, c2, rec;
    switch (pc) {
    case 0:
        frame_in(0x78, 0x50, SAVED);
        R[A0] = SECTOR; block_new(); BLOCK = R[V0];
        R[A0] = 1; R[A1] = 0x10; R[A2] = BLOCK;
        DEAD(NO_V0);
        CALL(80032268, 3, 80032314);
        R[S0] = R[V0];
        if (R[S0] != 1) goto fail;
        R[A0] = BLOCK + 1; R[A1] = 0x800609DC; R[A2] = 5;
        DEAD(NO_V0);
        CALL(800480A0, 3, 80032334);
        if (R[V0] != 0) goto fail;
        R[A0] = 0x800609E4;
        DEAD(NO_V0);
        CALL(80048110, 1, 80032344);
        w32(R[SP] + 0x40, word_at(BLOCK + 0x8C));
        R[A0] = 1; R[A1] = r32(R[SP] + 0x40); R[A2] = BLOCK;
        DEAD(NO_V0);
        CALL(80032268, 3, 80032368);
        if (R[V0] != R[S0]) goto fail;
        R[S0] = BLOCK;
        for (i = 0; i < 4; i++) w32(R[SP] + 0x30 + i * 4, 0xFFFFFFFFu);
        WHICH = 0xFFFFFFFFu;
        R[S1] = 0;
        if (R[S0] < BLOCK + SECTOR) {
            R[S2] = R[SP] + 0x10;
            for (;;) {
                v = mem_r8(R[S0]);
                if (v == 0) break;
                R[A0] = R[S2]; R[A1] = R[S0] + 8; R[A2] = v;
                DEAD(NO_V0);
                CALL(800480F0, 3, 800323BC);
                mem_w8(R[S2] + mem_r8(R[S0]), 0);
                w32(R[SP] + 0x44, word_at(R[S0] + 2));
                R[A0] = R[S2];
                DEAD(NO_V0);
                CALL(800480C0, 1, 800323E8);
                if (R[V0] == 2) {
                    v = mem_r8(R[SP] + 0x10);
                    if (v == 0x53 || v == 0x73) w32(R[SP] + 0x30 + ((mem_r8(R[SP] + 0x11) - 0x30) << 2), r32(R[SP] + 0x44));
                }
                v = mem_r8(R[S0]);
                R[S1]++;
                R[S0] += v + 8 + (v & 1);
                if ((int32_t)R[S1] >= 0x80 || !(R[S0] < BLOCK + SECTOR)) break;
            }
        }
        WHICH = 0;
        PAST = BLOCK + SECTOR;
        ANY_SET(BLOCK < PAST);
        NAME = R[SP] + 0x10;
        LIST = FILES;
        for (;;) {
            v = r32(R[SP] + 0x30 + WHICH * 4);
            if (v != 0xFFFFFFFFu) {
                R[A0] = 1; R[A1] = v; R[A2] = BLOCK;
                DEAD(NO_V0);
                CALL(80032268, 3, 8003248C);
                if (R[V0] != 1) goto fail;
            }
            R[S0] = BLOCK;
            R[S1] = 0;
            if (ANY) {
#ifdef R64_JPN
                R[S5] = 0x7FFFFF; R[S6] = 0xFF800000;
#endif
                for (;;) {
                    if (mem_r8(R[S0]) == 0) break;
                    w32(R[SP] + 0x40, word_at(R[S0] + 2));
                    w32(R[SP] + 0x48, word_at(R[S0] + 0xA));
                    if (R[S1] == 0) mem_w16(R[SP] + 0x10, mem_r16(0x800609EC));
                    else if (R[S1] == 1) { mem_w16(R[SP] + 0x10, mem_r16(0x800609F0)); mem_w8(R[SP] + 0x12, mem_r8(0x800609F2)); }
                    else {
                        R[A0] = NAME; R[A1] = R[S0] + 0x21; R[A2] = mem_r8(R[S0] + 0x20);
                        DEAD(NO_V0);
                        CALL(800480F0, 3, 80032530);
                        mem_w8(NAME + mem_r8(R[S0] + 0x20), 0);
                    }
                    v = mem_r8(R[SP] + 0x10);
                    if (v == 0x53 || v == 0x73) {
                        c1 = mem_r8(R[SP] + 0x16); c2 = mem_r8(R[SP] + 0x17);
                        rec = LIST + ((c1 << 4) - (c2 < 0x41 ? 0x330 : 0x337) + c2) * 12;
                        v = mem_r8(R[SP] + 0x1B);
                        if (v == 0x44 || v == 0x64) keep_place_size(rec);
                        else w32(rec + 8, (r32(rec + 8) & 0xFF000000u) | (r32(R[SP] + 0x40) & 0x00FFFFFFu));
                    }
                    R[A0] = R[SP] + 0x10; R[A1] = 0x800609F4; R[A2] = 4;
                    DEAD(NO_V0);
                    CALL(800480A0, 3, 8003264C);
                    if (R[V0] == 0) keep_place_size(LIST + 0x2DC);
#ifdef R64_JPN /* and the file with its other letters */
                    R[A0] = R[SP] + 0x10; R[A1] = THERE(0x800104E0);
                    DEAD(NO_V0);
                    CALL(80048090, 2, THERE(80032960));
                    if (R[V0] == 0) keep_place_size(LIST + 0x2F4);
#endif
                    R[S1]++;
                    R[S0] += mem_r8(R[S0]);
                    if ((int32_t)R[S1] >= 0x40 || !(R[S0] < PAST)) break;
                }
            }
            WHICH++;
            if ((int32_t)WHICH >= 4) break;
        }
        R[A0] = BLOCK;
        block_give_back();
        R[V0] = 1;
        goto out;
    fail:
        R[A0] = BLOCK;
        block_give_back();
        R[V0] = 0;
    out:
        SPARE(COMPILED);
        return frame_out(0x78, 0x50, SAVED);
    default:
        return leave_it(pc);
    }
}
