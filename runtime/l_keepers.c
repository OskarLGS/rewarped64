/* Things that keep to a stretch of depth beside the one they watch: from its place to a mark taken from it, they wait
 * there; when they leave it they take a new mark and the script goes on elsewhere (docs/11, "The code of the level
 * files"). Some numbers the script gives are bent by a fixed sum on the way, and the answers to its questions say where
 * it goes on. The piece is in one level file. Written by hand from piece 82C3E3D98DAEC1CF. */
#include "stretch.h"

enum { K_WATCHED = 0x54, K_DEPTH = 0x68, K_MARK = 0xA4, K_WAY = 0xE8 };

static inline uint32_t depth_of_watched(uint32_t o) { return r32(get(K_WATCHED) + K_DEPTH); }

/* From its place it asks whether it is between the watched one's depth and the mark, past the first and short of the second:
 * then it waits (the script goes on at 0x54); if not, it takes the watched one's depth for its mark, clears the way and
 * the script goes on at 0xAC. The last is all that is done at 0x8C. The first time, at 0x00, the mark is taken before */
void keeper_checks(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    const uint32_t here = get(K_DEPTH);
    if (at == 0x00) put(K_MARK, depth_of_watched(o));
    if (at != 0x8C && (int32_t)depth_of_watched(o) < (int32_t)here && (int32_t)here < (int32_t)get(K_MARK)) GO(0x54);
    put(K_MARK, depth_of_watched(o)); put(K_WAY, 0);
    GO(0xAC);
}

/* A number the script gave is bent: a little more than itself (0xB33), then times 64 over 256 in the first two, or times 75
 * over 256 in the third */
void keeper_bends(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    const uint32_t v = r32(TOP);
    if (at == 0x170) { w32(TOP, sar((0xB33 + v) * 0x4B, 8)); GO(0x198); }
    w32(TOP, sar((0xB33 + v) << 6, 8));
    if (at == 0x60) GO(0x80);
    GO(0x148);
}

/* What the script answered decides where it goes on; the way is cleared in some. Two of the places only forward the run */
void keeper_goes_on(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    switch (at) {
    case 0x0C8: case 0x1C0: GO(0xD4);
    case 0x0DC: if (!pop()) GO(0xF8); break;
    case 0x100: if (!pop()) GO(0x11C); GO(0x164);
    }
    put(K_WAY, 0);
    GO(0x1B8);
}
