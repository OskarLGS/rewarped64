/* Finishing a page that has been read, and the state machine that moves a page record along (USA 800126D0, 800132F8).
 * Both work on the page manager's second pool (n_page_slots.c, 0x2C bytes a record from 0x8006105C) and its ten buffers
 * (0x80060BB8, the same size of record). Both have a jump table, whose cases the analysis made functions of their own;
 * natives.txt lists the places where their calls return wherever they lie. Names are guesses.
 *
 * A record: +0 the entry it holds (+2 its kind, +8 how many items, the items' records from +0x10, +0x10 of it the level
 * file's header, whose word at +4 picks the hash bucket), +4 its state, +0xC its handle, +0xE and +0xF pins and references,
 * +0x14 the page, +0x18 which buffer or file offset, +0x1C how long a run it heads, +0x24 the buffer record it reads into.
 *
 * States met here: 2 asked, 3 being read, 4 read, 0xA and 0xB waiting for the sound chip, 0xD read and marked, 0x14 loaded,
 * 0x1E being finished, 0x1F released. */
#include "parts.h"
#include "n_object.h"

enum { PM = 0x80061030u, TABLE_OF_KINDS = 0x8005BC98u, LOADED = 0x14, FINISHING = 0x1E };

/* The first word of the hash bucket an entry's items are listed in: {data, id} pairs, the ids at +4. */
static uint32_t bucket_of(uint32_t entry)
{
    return r32(r32(PM + 8u) + ((r32(r32(entry + 0x10u) + 4u) >> 13) & 0x3FCu));
}

/* What page_unload wants to know of each page, written down here, where its items are looked at anyway. It used to read them again, and in a
 * memory by pieces most of a page that leaves is not there any more (docs/14, "Pieces brought to be thrown away"). */
FinishedPage finished_pages[FINISHED_PAGES];
static FinishedPage *finished_of(uint32_t rec) { uint32_t k = (rec - (PM + 0x2Cu)) / 0x2Cu; return k < FINISHED_PAGES ? &finished_pages[k] : 0; }
static void item_noted(FinishedPage *f, uint32_t page, uint32_t k, uint32_t page_at, uint32_t item, uint32_t record) /* the k-th; the comparison with the original comes by here several times for each */
{
    const uint32_t leaves = r32(TABLE_OF_KINDS + r32(item + 8u) * 28u + 0x14u), flag = r32(item + 0x10u) + 0x2BCu - page_at;
    uint32_t i;
    if (!k) { f->page = page; f->first = record; f->look = f->n_flags = 0; }
    f->last = record; f->items = (uint16_t)(k + 1);
    if (!leaves) return;
    if (leaves == 0x80021474u && flag < 0x10000u) { /* type_unmark_swapped: the word at +0x2BC of what the item's first word points at. It is 0 on the three discs */
        for (i = 0; i < f->n_flags && f->flag[i] != flag; i++) {}
        if (i < f->n_flags) return;
        if (i < FLAGS_MOST) { f->flag[f->n_flags++] = (uint16_t)flag; return; }
    }
    f->look = 1;
}

/* Finishes the page of the record whose handle is a0, by the kind of its entry: kinds 0 and 5 give each of the entry's
 * items to its own data word in the hash bucket and let the item's kind do what it needs (the function at +0x10 of the
 * kind's row); kind 1 puts the page's items into the buffer records and has them loaded (the library prints a line,
 * asks for the record, and the sound buffer's pointer is written into it); kinds 3 and 4 give each item its encoded
 * address in the buffer. Every way ends with the record loaded (0x14), but kind 1 which frees the record. Answers the
 * entry (and for kind 1 and 3 and 4 what the way ended with). */
uint32_t page_finished(uint32_t pc)
{
    uint32_t entry, child, kind, fn, idx;
    switch (pc) {
    case 0:
        frame_in(0x30, 0x10, 7);
        R[S1] = PM + 0x2Cu + R[A0] * 0x2Cu;
        if (r32(PM + 0xA2Cu) == R[S1]) w32(PM + 0xA2Cu, 0);
        mem_w16(R[S1] + 4u, FINISHING);
        kind = mem_r16(r32(R[S1]) + 2u);
        if (kind >= 6 || kind == 2) goto out;
        if (kind == 1) goto first_way;
        if (kind == 3 || kind == 4) goto encoded_way;
        /* kinds 0 and 5 */
        entry = r32(R[S1]);
        R[S3] = bucket_of(entry);
        R[S2] = 0;
        if (r32(entry + 8u) == 0) goto out;
        R[S4] = TABLE_OF_KINDS;
        R[S0] = R[S3] + 4u;
        do {
            entry = r32(R[S1]);
            child = r32(entry + 0x10u + R[S2] * 4u);
            R[A1] = child;
            kind = r32(child + 4u);
            while (r32(R[S0]) != kind) { R[S0] += 8u; R[S3] += 8u; }
            w32(R[S3], child);
            { FinishedPage *f = finished_of(R[S1]); if (f) item_noted(f, r32(R[S1] + 0x14u), R[S2], entry, child, R[S3]); }
            mem_w8(R[S1] + 0xFu, mem_r8(R[S1] + 0xFu) + 1u);
            fn = r32(R[S4] + r32(child + 8u) * 28u + 0x10u);
            if (fn != 0) {
                R[A0] = child;
                DEAD(NO_V0);
                CALL_AT(fn, 1, 8001281C);
            }
            mem_w8(R[S1] + 0xFu, mem_r8(R[S1] + 0xFu) - 1u);
            R[S2]++;
        } while (R[S2] < r32(r32(R[S1]) + 8u));
        goto out;

    first_way:
        R[A0] = r32(R[S1] + 0x18u);
        DEAD(NO_V0);
        CALL(8001395C, 1, 80012854);
        R[S2] = R[V0];
        if (R[S2] == 0xFFFFFFF4u) {
            R[A0] = R[S1];
            DEAD(NO_V0);
            CALL(80012B00, 1, 8001286C);
            R[V0] = FINISHING;
            goto done;
        }
        R[S3] = R[S2] << 1;
        R[S0] = R[S2] * 0x2Cu + 0x80060D70u;
        {
            int32_t n = (int32_t)R[S2];
            int32_t q = (n + (n < 0 ? 3 : 0)) >> 2;
            mem_w16(R[GP] + 0x40u, (uint32_t)(n - q * 4) << 8);
            mem_w16(R[GP] + 0x42u, (uint32_t)q << 7);
        }
        R[A0] = 0x800608B8u;
        R[A1] = r32(R[S1]);
        DEAD(NO_V0);
        CALL(8004C8AC, 2, 800128CC);
        mem_w16(R[S0] + 4u, LOADED);
        w32(R[S0] + 0x18u, r32(r32(R[S1]) + 4u));
        w32(R[S0] + 0x14u, r32(R[S1] + 0x14u));
        R[A0] = r32(r32(R[S1]) + 4u);
        DEAD(NO_V0);
        CALL(80014B04, 1, 800128F8);
        w32(R[S0] + 0x20u, R[V0]);
        mem_w8(R[S0] + 0xFu, mem_r8(R[S1] + 0xFu));
        mem_w8(R[S0] + 0xEu, mem_r8(R[S1] + 0xEu));
        w32(r32(R[S0] + 0x20u), r32(R[S0] + 0x1Cu));
        mem_w16(R[S1] + 4u, 1);
        mem_w8(R[S1] + 0xFu, 0);
        w32(r32(PM + 0xA3Cu) + ((uint32_t)((int32_t)r32(R[S1] + 0x14u) >> 1) << 2), R[S0]);
        R[A0] = r32(r32(R[S1]) + 4u);
        R[A1] = 1;
        DEAD(NO_V0);
        CALL(800181E0, 2, 80012954);
        R[V0] = R[S3];
        goto done;

    encoded_way:
        entry = r32(R[S1]);
        R[S3] = bucket_of(entry);
        R[S4] = r32(R[S1] + 0x24u);
        R[S2] = 0;
        if (r32(entry + 8u) != 0) {
            R[S5] = 0x80060B90u;
            R[S6] = TABLE_OF_KINDS;
            R[S0] = R[S3] + 4u;
            do {
                entry = r32(R[S1]);
                child = r32(entry + 0x10u + R[S2] * 4u);
                R[A1] = child;
                kind = r32(child + 4u);
                while (r32(R[S0]) != kind) { R[S0] += 8u; R[S3] += 8u; }
                if (R[S2] == 0) {
                    idx = (uint32_t)(int32_t)(int16_t)mem_r16(R[S4] + 0xCu) << 2;
                    w32(R[S5] + idx, mem_r16(r32(R[S1]) + 2u) == 4 ? r32(R[S0]) : 0x6396347Fu);
                }
                w32(R[S3], ((r32(child + 0x10u) - r32(R[S1]) + r32(R[S4] + 0x1Cu)) << 2) | 0xC0000002u);
                fn = r32(TABLE_OF_KINDS + r32(child + 8u) * 28u + 0x10u);
                if (fn != 0) {
                    R[A0] = child;
                    DEAD(NO_V0);
                    CALL_AT(fn, 1, 80012A74);
                }
                R[S2]++;
            } while (R[S2] < r32(r32(R[S1]) + 8u));
        }
        mem_w16(R[S4] + 4u, LOADED);
        mem_w16(R[S1] + 4u, 1);
        mem_w8(R[S1] + 0xFu, 0);
        w32(r32(PM + 0xA3Cu) + ((uint32_t)((int32_t)r32(R[S1] + 0x14u) >> 1) << 2), R[S4]);
        R[V0] = r32(R[S4] + 0x1Cu);
        goto done;
    out:
        R[V0] = r32(R[S1]);
        mem_w16(R[S1] + 4u, LOADED);
    done:
        SPARE(COMPILED);
        return frame_out(0x30, 0x10, 7);
    default:
        return leave_it(pc);
    }
}

/* Moves a page record on by its state (USA 800132F8); a0 the record, a1 the position the disc is at, or -1 for any.
 *   2  asked: when nothing else is being read and the position is within the window, starts the read of the run it heads
 *      (the run's last record first, settled by 800131CC) and goes on with that one; with no disc, it is let go;
 *   3  being read: when the drive says the read is done the run is settled and the record goes on to 4, and when it
 *      says it failed the game complains and tries again; no disc, let go;
 *   4  read: a kind 3 or 4 entry waits for the sound chip (state 10), any other is finished (page_finished);
 *   10 waiting for the sound: when the chip is free, a buffer is picked, the sound chip is told to take the page (11),
 *      the way it is told depends on the kind of the entry;
 *   11 the sound chip has it: when it is done the record is finished or, for kind 5, put into the buffer's own record;
 *   13 read in a file that was cut short: settled, and when it is wrong the game complains;
 *   31 released.
 * Whatever the state is, the record goes on by itself until it comes to rest. */
uint32_t page_advanced(uint32_t pc)
{
    uint32_t kind, entry, count, v;
    switch (pc) {
    case 0:
        frame_in(0x28, 0x10, 4);
        R[S0] = R[A0];
        R[S3] = R[A1];
    again:
        v = (uint32_t)(int32_t)(int16_t)(mem_r16(R[S0] + 4u) - 2u);
        if (v >= 0x1E) goto out;
        if (v == 0) goto asked;
        if (v == 1) goto being_read;
        if (v == 2) goto read;
        if (v == 8) goto waiting_sound;
        if (v == 9) goto sound_has_it;
        if (v == 11) goto cut_short;
        if (v == 29) { mem_w16(R[S0] + 4u, 1); mem_w8(R[S0] + 0xFu, 0); }
        goto out;

    asked:
        R[S2] = PM;
        if (r32(PM + 0xA2Cu) != 0) goto out;
        R[S1] = 0xFFFFFFFFu;
        if (R[S3] != R[S1]) {
            R[A0] = R[S0]; R[A1] = R[S3];
            DEAD(NO_V0);
            CALL(80013158, 2, 800133CC);
            if (R[V0] == 0) goto out;
        }
        w32(PM + 0xA38u, r32(R[S0] + 0x14u));
        if (r32(R[GP] + 0x2Cu) == 0) goto let_go;
        R[A0] = 1; R[A1] = 0;
        DEAD(NO_V0);
        CALL(800459AC, 2, 800133F4);
        if (R[V0] != 2 && R[S3] == R[S1]) goto out;
        R[A0] = R[S0];
        DEAD(NO_V0);
        CALL(800131CC, 1, 80013410);
        R[S1] = R[V0];
        w32(R[S2] + 0xA2Cu, R[S0]);
        do {
            R[A0] = R[S1];
            R[A1] = r32(R[S0] + 0x1Cu);
            DEAD(NO_V0);
            CALL(80013050, 2, 80013424);
        } while ((int32_t)R[V0] >= -0xFE);
        R[S0] = R[S1];
        goto again;

    being_read:
        if (r32(R[GP] + 0x2Cu) == 0) goto let_go;
        R[S1] = PM;
        if (r32(PM + 0xA2Cu) != R[S0]) goto let_go;
        R[A0] = 0;
        DEAD(NO_V0);
        CALL(80013000, 1, 80013464);
        v = R[V0];
        if (v == 1) {
            R[A0] = R[S0];
            DEAD(NO_V0);
            CALL(800131CC, 1, 8001347C);
            if (R[V0] != 0xFFFFFFF0u) { w32(R[S1] + 0xA2Cu, 0); goto read; }
            R[A0] = r32(R[S0] + 0x14u);
            DEAD(NO_V0);
            CALL(80012054, 1, 80013494);
            R[A0] = 0x80010088u; R[A1] = R[V0];
            DEAD(NO_V0);
            CALL(80048110, 2, 800134A4);
            w32(R[S1] + 0xA2Cu, 0);
            goto again;
        }
        if (v != 0xFFFFFFF0u) goto out;
        R[A0] = 0x800608C8u;
        DEAD(NO_V0);
        CALL(80048110, 1, 800134C4);
        w32(R[S1] + 0xA2Cu, 0);
        R[A0] = R[S0];
        DEAD(NO_V0);
        CALL(800131B0, 1, 800134D0);
        goto again;

    let_go:
        R[A0] = R[S0];
        DEAD(NO_V0);
        CALL(80013F74, 1, 800134E0);
        w32(PM + 0xA2Cu, 0);
        w32(PM + 0xA28u, r32(PM + 0xA28u) - 1u);
        goto out;

    cut_short:
        v = mem_r16(r32(R[S0] + 0x10u));
        if (v == 0x8765) goto out;
        R[A0] = R[S0];
        DEAD(NO_V0);
        CALL(800131CC, 1, 80013374);
        if (R[V0] != 0xFFFFFFF0u) goto read;
        R[A0] = r32(R[S0] + 0x14u);
        DEAD(NO_V0);
        CALL(80012054, 1, 8001338C);
        R[A0] = 0x80010068u; R[A1] = R[V0];
        DEAD(NO_V0);
        CALL(80048110, 2, 8001339C);
        goto again;

    read:
        kind = mem_r16(r32(R[S0]) + 2u);
        if (kind < 5 && kind >= 3) { mem_w16(R[S0] + 4u, 0xA); goto waiting_sound; }
        R[A0] = (uint32_t)i16(R[S0] + 0xC);
        DEAD(NO_V0);
        CALL(800126D0, 1, 8001352C);
        w32(PM + 0xA28u, r32(PM + 0xA28u) - 1u);
        goto out;

    waiting_sound:
        R[S1] = PM;
        if (r32(PM + 0xA34u) != 0) goto out;
        R[A0] = 0;
        DEAD(NO_V0);
        CALL(800519C4, 1, 80013560);
        R[S2] = 4;
        if (R[V0] == 0) goto out;
        entry = r32(R[S0]);
        R[A0] = mem_r16(entry + 2u);
        R[A1] = 0xFFFFFFFFu;
        if (R[A0] == R[S2]) R[A1] = r32(r32(r32(entry + 0x10u) + 0x10u));
        DEAD(NO_V0);
        CALL(80013B8C, 2, 8001359C);
        R[A1] = 0xB;
        if (R[V0] == 0xFFFFFFF4u) {
            if (mem_r16(r32(R[S0]) + 2u) == 5) goto out;
            R[A0] = R[S0];
            DEAD(NO_V0);
            CALL(80013F74, 1, 800135CC);
            w32(R[S1] + 0xA28u, r32(R[S1] + 0xA28u) - 1u);
            goto out;
        }
        {
            uint32_t buf = R[V0] * 0x2Cu + 0x80060BB8u;
            mem_w16(R[S0] + 4u, 0xB);
            w32(R[S0] + 0x24u, buf);
            w32(R[S1] + 0xA34u, R[S0]);
            mem_w16(buf + 4u, 0xB);
            w32(buf + 0x14u, r32(R[S0] + 0x14u));
            R[A0] = r32(buf + 0x1Cu);
            mem_w8(buf + 0xFu, 0);
            mem_w8(buf + 0xEu, 0);
            w32(buf + 0x18u, r32(R[S0] + 0x18u));
        }
        DEAD(NO_V0);
        CALL(80051934, 1, 80013630);
        entry = r32(R[S0]);
        kind = mem_r16(entry + 2u);
        if (kind == 4) {
            uint32_t file = r32(entry + 0x10u);
            R[A0] = r32(file + 0x14u);
            R[A1] = r32(r32(file + 0x10u) + 4u);
            goto tell_sound;
        }
        if (kind == 3) { R[A0] = entry; R[A1] = 0x10000u; goto tell_sound; }
        if (kind != 5) goto sound_has_it;
        count = r32(entry + 8u);
        if (count == 0) goto sound_has_it_here;
        R[A3] = r32(R[S0] + 0x18u);
        R[A2] = count;
        R[A1] = entry;
        R[V1] = 0;
        for (;;) {
            R[A0] = r32(R[A1] + 0x10u);
            R[S1] = R[V1] << 2;
            if (r32(R[A0] + 4u) == R[A3]) break;
            R[V1]++;
            R[A1] += 4u;
            if (!(R[V1] < R[A2])) goto sound_has_it;
        }
        R[A1] = 0;
        DEAD(NO_V0);
        CALL(800123F4, 2, 800136E4);
        R[A0] = r32(r32(r32(R[S0]) + R[S1] + 0x10u) + 0x10u);
        R[A1] = R[V0];
    tell_sound:
        DEAD(NO_V0);
        CALL(800518D4, 2, 80013710);
    sound_has_it_here:
    sound_has_it:
        if (r32(PM + 0xA34u) != R[S0]) goto out;
        R[A0] = 0;
        DEAD(NO_V0);
        CALL(800519C4, 1, 8001372C);
        if (R[V0] == 0) goto out;
        if (mem_r16(r32(R[S0]) + 2u) == 5) {
            mem_w16(R[S0] + 4u, LOADED);
            mem_w16(r32(R[S0] + 0x24u) + 4u, LOADED);
        } else {
            R[A0] = (uint32_t)i16(R[S0] + 0xC);
            DEAD(NO_V0);
            CALL(800126D0, 1, 80013768);
        }
        w32(PM + 0xA34u, 0);
        w32(PM + 0xA28u, r32(PM + 0xA28u) - 1u);
    out:
        SPARE(COMPILED | NO_V0);
        return frame_out(0x28, 0x10, 4);
    default:
        return leave_it(pc);
    }
}
