/* Our own page of options (docs/14, "A choice for the player"), drawn on top of the finished picture and covering it all. Two ways in:
 * with the game paused, L; and in the title's menu a third line, one that the game has there already and does not show. While the page is
 * open the game goes on underneath, and is told that nobody touches the controller. The choice is kept in the cartridge.
 * The sky and the logo are ours; the letters are the game's, taken from the player's disc when the ROM is made (tools/page.py). */
#include <libdragon.h>
#include "r64.h"
#include "page.h"

#ifndef PICTURE_SIZE
#define PICTURE_SIZE 0
#endif
int picture_size = PICTURE_SIZE, picture_wanted = -1; /* wanted: main.c makes it so when a picture is over; -1: nothing to do */
const char *const size_names[SIZES] = { "512X240", "512X480", "640X480" }, *const size_words[SIZES] = { "AS THE ORIGINAL", "SHARPER. EXPANSION PAK", "SHARPEST, MAY SLOW DOWN. EXPANSION PAK" };

/* Kept in a sector of the saved games' card that its format leaves unused for ever: 56 to 62 of its first block. */
enum { SECTOR = 62 };
static const uint8_t mark[4] = { 'R', '6', '4', 'O' };
/* The big sizes need the Expansion Pak: without it they cannot be chosen, and one chosen before goes back to the original's. */
int size_fits(int size) { return !size || is_memory_expanded(); }
void options_load(void)
{
#if PICTURE_SIZE == 0
    const uint8_t *s = load_sector(SECTOR);
    if (!memcmp(s, mark, 4) && s[4] < SIZES && s[5] == (uint8_t)~s[4]) picture_size = s[4];
#endif
    if (!size_fits(picture_size)) picture_size = 0;
}
void options_save(void)
{
    uint8_t s[128];
    const uint8_t *was = load_sector(SECTOR);
    if (!memcmp(was, mark, 4) && was[4] == picture_size && was[5] == (uint8_t)~was[4]) return;
    memset(s, 0, sizeof s);
    memcpy(s, mark, 4); s[4] = (uint8_t)picture_size; s[5] = (uint8_t)~s[4];
    save_sector(SECTOR, s);
}

#ifdef PAUSED_AT /* where this disc's game says that it is paused (Makefile) */
enum { START = 1 << 3, UP = 1 << 4, RIGHT = 1 << 5, DOWN = 1 << 6, LEFT = 1 << 7, L = 1 << 10, CROSS = 1 << 14, SQUARE = 1 << 15 }; /* of the original's pad */
enum { PICTURE, BACK, ROWS };
static int paused, open, choice, row, letting_go, covered; /* paused: for how many frames; covered: pictures that still have the page in them */
enum { SETTLED = 30 }; /* frames after which the game has its own pause on the screen */

/* What tools/page.py made, as it lies in the cartridge. In memory only while it is needed. */
enum { SKY_W = 64, SKY_H = 48, LOGO_W = 192, LOGO_H = 136, FIRST = 32, GLYPHS = 64 };
typedef struct { uint8_t w, h, step, none; uint32_t at; } Glyph;
typedef struct { uint8_t sky[SKY_H * SKY_W * 4], logo[LOGO_H * LOGO_W * 4]; Glyph font[2][GLYPHS]; uint8_t dots[]; } Art;
static Art *art;
static void art_in(void)
{
    int size;
    if (art) return;
    size = dfs_rom_size("page.bin");
    if (size <= 0 || !(art = malloc_uncached((size_t)size + 16))) return; /* no memory: no page */
    dma_read(art, dfs_rom_addr("page.bin"), (unsigned)size);
}
static void art_out(void) { if (art) { draw_wait(); free_uncached(art); art = 0; } }

/* The title's menu. Its page comes from the disc to one of the places the game has for pages, 64 KB each; in it are the texts of the lines, one behind
 * another, and the third is that of the other game's demo, which the pack leaves out. A word of the game's says whether that line is
 * shown: it is looked at when the menu appears. */
enum { PAGES = 0x8006AC4C, TEXTS = 0xF754, THIRD = TEXTS + 19, THIRD_LONG = 21, THIRD_SHOWN = 0x800691EC, MENU = 0xCA74, END = 0x80200000 };
static uint32_t title_page(void)
{
    uint32_t p;
    for (p = PAGES; p + 0x10000 <= END; p += 0x10000)
        if (mem_r32(p + TEXTS) == 0x2057454E && mem_r32(p + TEXTS + 4) == 0x454D4147) return p;
    return 0;
}
/* Is the third line the one chosen? The object that is the menu is one whose code is that place of the page; it has the line in its stack, times 256.
 * All the memory is looked through (some 30 ms): only when the button is pressed. */
static int third_chosen(uint32_t page)
{
    uint32_t a;
    for (a = 0x80070000; a < END - 0x100; a += 4)
        if (mem_r32(a) == 1 && mem_r32(a + 0xC) == page + MENU && mem_r32(a + 0xE4) == 2 << 8) return 1;
    return 0;
}

/* What the game is to be told of the controller. Once a frame, with what it says: a clear bit is a pressed button. */
uint16_t options_pad(uint16_t pad)
{
    static unsigned before;
    static uint32_t title;
    static const char ours[THIRD_LONG + 1] = "OPTIONS";
    unsigned down = (uint16_t)~pad, fresh, i;
    uint32_t was = title;
    paused = mem_r32(PAUSED_AT) == 1 ? paused + (paused <= SETTLED) : 0;
    if (!paused) draw_let_go();
    title = title_page();
    if (title) {
        mem_w32(THIRD_SHOWN, 1);
        if (title != was || mem_r8(title + THIRD) != 'O') for (i = 0; i < THIRD_LONG; i++) mem_w8(title + THIRD + i, (uint8_t)ours[i]);
    } else if (was) mem_w32(THIRD_SHOWN, 0);
    if (pad_kind && (paused || title || open)) down |= (pad_sticks[2] < 64 ? LEFT : pad_sticks[2] > 192 ? RIGHT : 0) | (pad_sticks[3] < 64 ? UP : pad_sticks[3] > 192 ? DOWN : 0);
    fresh = down & ~before;
    before = down;
    if (!open) {
        if ((paused > SETTLED && (fresh & L)) || (title && (fresh & (CROSS | START)) && third_chosen(title))) {
            art_in();
            if (art) { open = 1; choice = picture_size; row = PICTURE; }
            letting_go = 1; /* and without memory for the page, that line does nothing */
        }
    } else if ((fresh & (L | SQUARE | START)) || (row == BACK && (fresh & CROSS))) { open = 0; letting_go = 1; }
    else if (fresh & (UP | DOWN)) row = (row + (fresh & DOWN ? 1 : ROWS - 1)) % ROWS;
    else if (row == PICTURE && (fresh & (LEFT | RIGHT))) choice = (choice + (fresh & RIGHT ? 1 : SIZES - 1)) % SIZES;
    else if (row == PICTURE && (fresh & CROSS) && choice != picture_size && size_fits(choice)) picture_wanted = choice;
    if (!open) { if (paused > SETTLED) art_in(); else art_out(); }
    if (letting_go && !down) letting_go = 0; /* the button that opened or closed it is not for the game's menu */
    if (open || letting_go) { memset(pad_sticks, 128, sizeof pad_sticks); return 0xFFFF; }
    return paused ? pad | L : pad;
}

typedef struct { uint8_t top[3], bottom[3]; } Ink; /* the game's letters are grey and it colours them, from top to bottom */
static const Ink ORANGE = { { 255, 176, 32 }, { 232, 40, 0 } }, BROWN = { { 176, 128, 64 }, { 104, 64, 24 } }, BLUE = { { 200, 232, 255 }, { 72, 136, 232 } };
static void text(int big, float x, float y, float w, float h, const Ink *ink, const char *s) /* w: from one letter to the next */
{
    const float wide = (float)draw_wide / 4, tall = (float)draw_tall;
    float v[4][9];
    int i, k;
    for (; *s; s++) {
        const Glyph *g = &art->font[big][(*s - FIRST) & (GLYPHS - 1)];
        if (g->w) {
            surface_t dots = surface_make_linear(art->dots + g->at, FMT_IA8, g->w, g->h);
            rdpq_tex_upload(TILE0, &dots, 0);
            for (i = 0; i < 4; i++) {
                const uint8_t *c = i & 2 ? ink->bottom : ink->top;
                v[i][0] = (x + (i & 1 ? w : 0)) * wide; v[i][1] = (y + (i & 2 ? h : 0)) * tall;
                for (k = 0; k < 3; k++) v[i][2 + k] = c[k] / 255.0f;
                v[i][5] = 1; v[i][6] = i & 1 ? g->w : 0; v[i][7] = i & 2 ? g->h : 0; v[i][8] = 1;
            }
            rdpq_triangle(&TRIFMT_SHADE_TEX, v[0], v[1], v[2]);
            rdpq_triangle(&TRIFMT_SHADE_TEX, v[1], v[3], v[2]);
        }
        x += w * g->step / 16;
    }
}
static float length(int big, float w, const char *s) { float n = 0; for (; *s; s++) n += w * art->font[big][(*s - FIRST) & (GLYPHS - 1)].step / 16; return n; }
static void middle(int big, float y, float w, float h, const Ink *ink, const char *s) { text(big, 256 - length(big, w, s) / 2, y, w, h, ink, s); }

/* The stars go slowly to the left, the bright ones faster, and each twinkles in its own time. */
static void stars(unsigned now)
{
    uint32_t r = 0x9E3779B9;
    int i;
    rdpq_set_mode_standard();
    rdpq_mode_combiner(RDPQ_COMBINER_FLAT);
    for (i = 0; i < 90; i++) {
        unsigned near, light;
        float x, y;
        r ^= r << 13; r ^= r >> 17; r ^= r << 5;
        near = r >> 28 & 3;
        x = (float)(((r & 0x1FF) * 16 + 8192 - now * (near + 1) / 4 % 8192) % 8192) / 16 * (float)draw_wide / 4;
        y = (float)(r >> 9 & 0xFF) * 240 / 256 * (float)draw_tall;
        light = now * 2 + (r >> 17 & 0xFF); light = light & 64 ? 63 - (light & 63) : light & 63;
        light += 50 + near * 40;
        rdpq_set_prim_color(RGBA32(light, light, light + 20 > 255 ? 255 : light + 20, 255));
        rdpq_fill_rectangle(x, y, x + (near == 3 ? 2 : 1) * (float)draw_wide / 4, y + (float)(near == 3 && draw_tall > 1 ? 2 : 1));
    }
}
static void picture(const uint8_t *px, int w, int h, float x, float y, float to_w, float to_h)
{
    surface_t s = surface_make_linear((void *)px, FMT_RGBA32, (uint16_t)w, (uint16_t)h);
    rdpq_tex_blit(&s, x * (float)draw_wide / 4, y * (float)draw_tall, &(rdpq_blitparms_t){ .scale_x = to_w * (float)draw_wide / 4 / (float)w, .scale_y = to_h * (float)draw_tall / (float)h, .filtering = true });
}
static void letters(void)
{
    rdpq_set_mode_standard();
    rdpq_mode_combiner(RDPQ_COMBINER_TEX_SHADE);
    rdpq_mode_blender(RDPQ_BLENDER_MULTIPLY);
    rdpq_mode_filter(FILTER_BILINEAR);
}

/* Before the game draws a picture: it does not draw everywhere (nothing above nor below its window; in its pause, not the corner with the scene),
 * and the page has been there. */
static void put_back(void)
{
    if (open) return;
    if (!--covered) draw_under = 0;
    draw_on_top();
    if (draw_back()) return;
    rdpq_set_mode_fill(RGBA32(0, 0, 0, 255));
    rdpq_fill_rectangle(0, 0, 512 * draw_wide / 4, 240 * draw_tall);
}
/* On top of a picture that has everything else in it. */
void options_draw(void)
{
    static unsigned now;
    char line[32];
    if (!art || (!open && paused <= SETTLED)) return;
    if (paused) draw_keep();
    draw_on_top();
    if (!open) { letters(); text(0, 16, 16, 12, 13, &BLUE, "L: MORE OPTIONS"); return; }
    covered = 3; draw_under = put_back;
    now++;
    rdpq_set_mode_standard();
    rdpq_mode_filter(FILTER_BILINEAR);
    rdpq_mode_dithering(DITHER_SQUARE_SQUARE);
    picture(art->sky, SKY_W, SKY_H, 0, 0, 512, 240);
    stars(now);
    rdpq_set_mode_standard();
    rdpq_mode_filter(FILTER_BILINEAR);
    rdpq_mode_blender(RDPQ_BLENDER_MULTIPLY);
    picture(art->logo, LOGO_W, LOGO_H, 256 - 102, 14, 204, 90);
    letters();
    middle(1, 110, 26, 26, &BLUE, "OPTIONS");
    text(0, 104, 148, 16, 16, row == PICTURE ? &ORANGE : &BROWN, "PICTURE");
    snprintf(line, sizeof line, "< %s >", size_names[choice]);
    text(0, 408 - length(0, 16, line), 148, 16, 16, row == PICTURE ? &ORANGE : &BROWN, line);
    middle(0, 166, 11, 12, &BLUE, size_fits(choice) ? size_words[choice] : "NEEDS THE EXPANSION PAK");
    middle(0, 186, 16, 16, row == BACK ? &ORANGE : &BROWN, "BACK");
    middle(0, 212, 11, 12, &BROWN, row == BACK ? "A: BACK" : choice == picture_size ? "IN USE     B: BACK" : !size_fits(choice) ? "B: BACK" : "A: USE IT     B: BACK");
}
#endif
