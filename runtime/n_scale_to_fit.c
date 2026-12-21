/* Hand-written code of the objects' drawing (USA 80040CD4, called from 8003F4A0): before an object is
 * drawn, makes its numbers small enough for the 3D coprocessor. Its distance from the camera is estimated
 * from the coprocessor's translation (the largest of the three, plus a quarter of each other one); the
 * number of halvings that brings that under 15 bits, and then the object's scale (three 16-bit values of
 * the pose, at +0x14 of the block whose address is at sp+0x14) under 0x4000, is kept at +0xEC of the object
 * (in v1). Translation, scale and a depth (+0xFC) are halved that many times, and the rotation matrix too,
 * by multiplying it by a matching diagonal matrix in the coprocessor itself. Three depth biases (+0xF0 to
 * +0xF8) get 0x770 less a thirty-second of what the halving lost. A word at sp+0x1C with bit 28 set skips
 * all but the biases.
 *
 * It works on its caller's stack and hands back nearly every register it touches: the hand-written code
 * that runs next may read any of them, so all are set as the original leaves them and all are compared. */
#include "r64.h"

static uint32_t sra(uint32_t v, uint32_t n) { return (uint32_t)((int32_t)v >> (n & 31)); }
static uint32_t size(uint32_t v) { return (int32_t)v < 0 ? 0u - v : v; }

/* Halve all three while the first has more than 0x4000 either way; the last test is left in v0. */
static void fit(uint32_t *a, uint32_t *b, uint32_t *c, uint32_t *n)
{
    for (;;) {
        cpu.r[V0] = size(*a) - 0x4000;
        if ((int32_t)cpu.r[V0] <= 0) return;
        *a = sra(*a, 1); *b = sra(*b, 1); *c = sra(*c, 1); ++*n;
    }
}

static void biases(uint32_t t9)
{
    uint32_t sp = cpu.r[SP], o = cpu.r[V1];
    cpu.r[24] = mem_r32(cpu.r[GP] + 0x118) + t9;
    cpu.r[A1] = mem_r32(sp + 0x48) + t9;
    cpu.r[A2] = mem_r32(sp + 0x4C) + t9;
    cpu.r[25] = t9;
    mem_w32(o + 0xF0, cpu.r[24]);
    mem_w32(o + 0xF4, cpu.r[A1]);
    mem_w32(o + 0xF8, cpu.r[A2]);
}

int scale_to_fit(void)
{
    uint32_t sp = cpu.r[SP], o = cpu.r[V1], x, y, z, k, sum, n, pose, a, b, c, *r = cpu.r;

    native_also = 1u << A0 | 1u << A1 | 1u << A2 | 1u << A3 | 1u << T0 | 1u << T1 | 1u << T2 | 1u << 11 | 1u << 12 | 1u << 24 | 1u << 25;
    if ((int32_t)(mem_r32(sp + 0x1C) << 3) < 0) { biases(0x770); return 1; }
    x = size(gte_read(37)); y = size(gte_read(38)); z = size(gte_read(39));
    if ((int32_t)(x - y) <= 0) { k = x; x = y; y = k; }
    if ((int32_t)(x - z) <= 0) { k = x; x = z; z = k; }
    sum = x + (y >> 2) + (z >> 2);
    for (n = 0, k = sum >> 15; k; k = sra(k, 1)) n++;
    pose = mem_r32(sp + 0x14);
    a = sra((uint32_t)(int16_t)mem_r16(pose + 0x14), n);
    b = sra((uint32_t)(int16_t)mem_r16(pose + 0x18), n);
    c = sra((uint32_t)(int16_t)mem_r16(pose + 0x1C), n);
    fit(&a, &b, &c, &n);
    fit(&b, &a, &c, &n);
    fit(&c, &a, &b, &n);
    mem_w32(pose + 0x14, a); mem_w32(pose + 0x18, b); mem_w32(pose + 0x1C, c);
    r[A3] = c;
    mem_w32(o + 0xEC, n);
    gte_write(37, sra(gte_read(37), n));
    gte_write(38, sra(gte_read(38), n));
    gte_write(39, sra(gte_read(39), n));
    mem_w32(o + 0xFC, sra(mem_r32(o + 0xFC), n));
    biases(n ? 0x770 - sra(sum - sra(sum, n), 5) : 0x770);
    r[A0] = n;
    if (!n) return 1;

    /* The rotation matrix times a diagonal of 0x1000 halved n times, one column at a time (the tail at 80041F18). */
    {
        uint32_t t0 = sra(0x1000, n), t1 = 0, t2 = t0, t3 = 0, t4 = t0, t8, t9;
        r[A0] = 0xFFFF0000;
        gte_write(0, (t0 & 0xFFFF) | (t1 & 0xFFFF0000));
        gte_write(1, t3);
        t8 = t0 >> 16; t9 = t2 << 16;
        gte_command(0x4A486012);
        t8 |= t9; t9 = t3 >> 16;
        gte_write(2, t8); gte_write(3, t9);
        t8 = (t1 & 0xFFFF) | (t2 & 0xFFFF0000);
        t0 = gte_read(9); t1 = gte_read(10); t3 = gte_read(11);
        gte_command(0x4A48E012);
        gte_write(4, t8); gte_write(5, t4);
        t0 &= 0xFFFF; t1 <<= 16; t3 &= 0xFFFF;
        t8 = gte_read(9); t2 = gte_read(10); t9 = gte_read(11);
        gte_command(0x4A496012);
        t8 <<= 16; t0 |= t8; t2 &= 0xFFFF; t9 <<= 16; t3 |= t9;
        t8 = gte_read(9); t9 = gte_read(10); t4 = gte_read(11);
        t8 &= 0xFFFF; t1 |= t8; t9 <<= 16; t2 |= t9;
        gte_write(32, t0); gte_write(33, t1); gte_write(34, t2); gte_write(35, t3); gte_write(36, t4);
        r[T0] = t0; r[T1] = t1; r[T2] = t2; r[11] = t3; r[12] = t4; r[24] = t8; r[25] = t9;
    }
    return 1;
}
