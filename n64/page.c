/* Our own page of options (docs/15), drawn on top of the finished picture and covering it all. Two ways in:
 * with the game paused, L; and in the title's menu a third line, one that the game has there already and does not show. While the page is
 * open the game goes on underneath, and is told that nobody touches the controller. The choice is kept in the cartridge.
 * The sky and the logo are ours; the letters are the game's, taken from the player's disc when the ROM is made (tools/page.py). */
#include <libdragon.h>
#include "r64.h"
#include "page.h"
#define PAGE_TALL (SCREEN_LINES / 240.0f) /* everything here is worked out for 240 lines */

#ifdef PICTURE_SIZE
#define SIZE_GIVEN /* when the ROM was built */
#else
#define PICTURE_SIZE 0 /* until options_load */
#endif
#if defined WOBBLE || defined SMOOTH || defined LIGHTS || defined FILTER || defined STRAIGHT
#define LOOK_GIVEN /* when the ROM was built: what the cartridge keeps does not count */
#endif
#ifdef R64_FIRST_GAMES /* they have no page to choose it in: as the original */
#define ADDED 0
#else
#define ADDED 1 /* smooth textures and edges, no warping and rich lights from the first time (the author, 1-1-2027) */
#endif
#ifndef WOBBLE
#define WOBBLE 0
#endif
#ifdef SHOW_COUNTER /* on from the start, and in a replay too: for tests and videos */
int counter = 1;
#else
int counter;
#endif
#ifndef SMOOTH
#define SMOOTH ADDED
#endif
int picture_size = PICTURE_SIZE, picture_wanted = -1; /* wanted: main.c makes it so when a picture is over, and the two below; -1: nothing to do */
#ifndef LIGHTS
#define LIGHTS ADDED
#endif
#ifndef FILTER
#define FILTER ADDED
#endif
#ifndef STRAIGHT
#define STRAIGHT ADDED
#endif
int straight = STRAIGHT; /* textures by the depth of each corner: they do not bend */
int filter = FILTER; /* textures: 1: each dot mixed from the four texels around it (draw_look) */
int lights = LIGHTS; /* the big ones really added, nearer the original's (docs/09); it is more work for the drawing chip */
int wobble = WOBBLE, smooth = SMOOTH; /* corners on whole pixels, as the original; and the edges mixed with what is beside them (draw_look in draw.c) */
const char *const size_names[SIZES] = { "512X240", "512X480", "640X480" };

/* Kept in a sector of the saved games' card that its format leaves unused for ever: 56 to 62 of its first block. */
enum { SECTOR = 62 };
enum { CHOSEN = 1 << 6 }; /* in its ninth byte: written by a ROM where the four of ADDED start on and the size is the biggest. Before, they started off, with the original's size, and that was kept at every start, chosen or not */
static const uint8_t mark[4] = { 'R', '6', '4', 'O' };
/* The big sizes need the Expansion Pak: without it they cannot be chosen, and one chosen before goes back to the original's. And they need the memory
 * that a version gains by leaving its textures in the cartridge: not the first two games. Nor the program for 4 MB, which only runs without the box. */
int size_fits(int size)
{
#if defined TEXTURE_CART && !defined R64_FOUR && !defined NO_PAK /* -DNO_PAK: to see the page as a console without it would show it */
    return !size || is_memory_expanded();
#else
    return !size;
#endif
}
/* With the Expansion Pak the biggest, without asking (the author, 1-1-2027). It is what the cartridge says, or will: also while the box is out and the size is the original's, for
 * when it is back. The program for 4 MB keeps it in the same way for the other one. */
static int size_kept = SIZES - 1;
static int language = -1; /* as the game numbers them (European disc); -1: not chosen yet */
void options_load(void)
{
#ifndef SIZE_GIVEN
    const uint8_t *s = load_sector(SECTOR);
    if (!memcmp(s, mark, 4) && s[4] < SIZES && s[5] == (uint8_t)~s[4] && (s[4] || (s[9] == (uint8_t)~s[8] && s[8] & CHOSEN))) size_kept = s[4];
    picture_size = size_kept;
    if (!memcmp(s, mark, 4) && s[7] == (uint8_t)~s[6]) language = (int8_t)s[6];
#ifndef LOOK_GIVEN
    if (!memcmp(s, mark, 4) && s[9] == (uint8_t)~s[8]) {
        wobble = s[8] & 1;
        if (s[8] & CHOSEN) { smooth = s[8] >> 1 & 1; lights = s[8] >> 3 & 1; filter = s[8] >> 4 & 1; straight = s[8] >> 5 & 1; }
    }
#endif
#ifndef SHOW_COUNTER
    if (!memcmp(s, mark, 4) && s[9] == (uint8_t)~s[8]) counter = s[8] >> 2 & 1;
#endif
#endif
    if (!size_fits(picture_size)) picture_size = 0;
}
void options_save(void)
{
    uint8_t s[128] = { 0 };
    if (size_fits(SIZES - 1)) size_kept = picture_size;
    memcpy(s, mark, 4); s[4] = (uint8_t)size_kept; s[5] = (uint8_t)~s[4]; s[6] = (uint8_t)language; s[7] = (uint8_t)~s[6]; s[8] = (uint8_t)(wobble | smooth << 1 | counter << 2 | lights << 3 | filter << 4 | straight << 5 | CHOSEN); s[9] = (uint8_t)~s[8];
    if (memcmp(load_sector(SECTOR), s, sizeof s)) save_sector(SECTOR, s);
}

#ifdef OUR_PAGE /* the discs whose addresses are known: USA; Europe, with LANGUAGES; and Japan */
enum { START = 1 << 3, UP = 1 << 4, RIGHT = 1 << 5, DOWN = 1 << 6, LEFT = 1 << 7, L = 1 << 10, CROSS = 1 << 14, SQUARE = 1 << 15 }; /* of the original's pad */
enum { LOOK, PICTURE, TEXTURES, WARPING, EDGES, CORNERS, GLOW, COUNTER, LANGUAGE, BACK };
static uint8_t rows[10];
static int ROWS; /* which there are: rows_chosen */
static int paused, open, choice, row, letting_go, covered; /* paused: for how many frames; covered: pictures that still have the page in them */
enum { SETTLED = 30 }; /* frames after which the game has its own pause on the screen */

/* What tools/page.py made, as it lies in the cartridge. In memory only while it is needed. */
enum { SKY_W = 64, SKY_H = 48, FIRST = 32, GLYPHS = 64 };
#ifndef TEXTURE_CART
enum { LOGO_W = 160, LOGO_H = 90 }; /* that version has some 160 KB to spare in the title, and no picture bigger than that; also in the Makefile */
#else
enum { LOGO_W = 192, LOGO_H = 136 };
#endif
typedef struct { uint8_t w, h, step, none; uint32_t at; } Glyph;
#ifdef R64_JPN
enum { KANA_FIRST = 0x3041, KANA = 0xBE }; /* its other letters, in the order of Unicode; also in tools/page.py */
#endif
typedef struct {
    uint8_t sky[SKY_H * SKY_W * 4], logo[LOGO_H * LOGO_W * 4];
    Glyph font[2][GLYPHS];
#ifdef R64_JPN
    Glyph kana[KANA];
#endif
    uint8_t dots[];
} Art;
static Art *art;
static void art_in(void)
{
    int size;
    if (art) return;
    size = dfs_rom_size("page.bin");
#ifdef R64_FOUR
    if (size <= 0 || !(art = guest_lend_room((uint32_t)size + 16))) return;
#else
    if (size <= 0 || !(art = malloc_uncached((size_t)size + 16))) return; /* no memory: no page */
#endif
    dma_read(art, dfs_rom_addr("page.bin"), (unsigned)size);
}
#ifdef R64_FOUR /* it lives in the game's own memory meanwhile: pool.c */
#define art_free(a) guest_room_back()
#else
#define art_free(a) free_uncached(a)
#endif
static void art_out(void) { if (art) { draw_wait(); art_free(art); art = 0; } }

/* The title's menu. Its page comes from the disc to one of the places the game has for pages, 64 KB each; in it are the texts of the lines, one behind
 * another. The third is ours: on the USA's disc it was that of the other game's demo, which the pack leaves out, and a word of the
 * game's says whether it is shown (it is looked at when the menu appears); on the European one it was the language, which our page has instead.
 * On the Japanese one, the extras: two more programs, with films, that the cartridge has no room for.
 * MENU: the object that is the menu is one whose code is at that place of the page; it has the line chosen in its stack, times 256. */
#ifdef LANGUAGES
enum { PAGES = 0x8006AE58, TEXTS = 0x7C6C, TEXTS_LONG = 226, FIRST_WORD = 0x56554F4E, SECOND_WORD = 0x454C4C45, MENU = 0x4AD4, LANGUAGE_AT = 0x80069304, LANGUAGE_COUNT = 5 };
enum { PAUSED_AT = 0x800609E0 };
static const char *const names[LANGUAGE_COUNT] = { "ENGLISH", "ESPANOL", "FRANCAIS", "DEUTSCH", "ITALIANO" };
static const char *const headings[LANGUAGE_COUNT] = { "OPTIONS", "OPCIONES", "OPTIONS", "OPTIONEN", "OPZIONI" }, *const backs[LANGUAGE_COUNT] = { "BACK", "VOLVER", "RETOUR", "ZURUCK", "INDIETRO" };
static const char *const languages[LANGUAGE_COUNT] = { "LANGUAGE", "IDIOMA", "LANGUE", "SPRACHE", "LINGUA" };
static const uint8_t order[LANGUAGE_COUNT] = { 2, 3, 1, 4, 0 }; /* of the texts in the page */
static unsigned kept; /* the languages that this cartridge has, a bit each: a line at the end of the pack (tools/pack.py) */
#define SEVERAL (kept & (kept - 1))
static int now_in(void) { unsigned n = SEVERAL ? mem_r32(LANGUAGE_AT) >> 8 : (unsigned)language; return n < LANGUAGE_COUNT ? (int)n : 0; } /* with only one the game does not look at that word */
static void languages_known(void)
{
    static int asked;
    static uint8_t lines[48] __attribute__((aligned(16)));
    const uint8_t *end = lines;
    int i;
    if (asked) return;
    asked = 1;
    data_cache_hit_writeback_invalidate(lines, sizeof lines);
    dma_read(lines, dfs_rom_addr("disc.bin") + (unsigned)dfs_rom_size("disc.bin") - 48, 48);
    for (i = 0; i < 3 && memcmp(end, "R64L", 4); i++) end += 16; /* before the lines of textures and recordings, if the pack has those */
    if (i == 3) { language = 0; return; } /* not said: only one, or all of them, and no page */
    kept = end[4];
    if (language < 0 || !(kept >> language & 1)) language = end[8];
}
#elif defined R64_JPN
enum { PAUSED_AT = 0x80060C74, PAGES = 0x8006AF50, TEXTS = 0x7A54, TEXTS_LONG = 40, FIRST_WORD = 0x8BA68F80, SECOND_WORD = 0xB7CFCC87, MENU = 0x4A6C };
static const char *const headings[1] = { "オプション" }, *const backs[1] = { "もどる" }; /* options; back */
static const char third[] = "\xC4\xDB\xBC\xCB\xF5\xED"; /* options, as the game numbers its letters */
static int now_in(void) { return 0; }
#else
enum { PAUSED_AT = 0x8006087C, PAGES = 0x8006AC4C, TEXTS = 0xF754, TEXTS_LONG = 40, FIRST_WORD = 0x2057454E, SECOND_WORD = 0x454D4147, MENU = 0xCA74, THIRD_SHOWN = 0x800691EC };
static const char *const headings[1] = { "OPTIONS" }, *const backs[1] = { "BACK" };
static const uint8_t order[1] = { 0 };
static int now_in(void) { return 0; }
#endif
/* What the rows about the picture say; in the disc's languages, as it numbers them. The letters have no accents. */
enum { T_PICTURE, T_ORIGINAL, T_SHARPER, T_SHARPEST, T_NEEDS, T_EDGES, T_SHARP, T_SMOOTH, T_SOFTENED, T_SHAPES, T_STEADY, T_WOBBLY, T_STILL, T_COUNTER, T_OFF, T_ON, T_PER_SECOND, T_USE, T_IN_USE, T_MORE, T_LIGHTS, T_SIMPLE, T_RICH, T_NEARER, T_TEXTURES, T_BLENDED, T_WARPING, T_STRAIGHT, T_LOOK, T_AS_PSX, T_BEST, T_OWN, T_ALL_AS, T_ALL_ADDED, T_MIXED, T_SHARP_TEXTURES, T_SMOOTH_TEXTURES, TEXT_COUNT };
static const char *const texts[][TEXT_COUNT] = {
#ifdef R64_JPN /* the same, in the letters that the game has: no kanji */
    { "がめん", "オリジナルと おなじ", "くっきり  メモリーかくちょうパック", "いちばん くっきり おそいことも  メモリーかくちょうパック", "メモリーかくちょうパックが ひつよう", "りんかく", "くっきり", "なめらか", "がめんに だすとき なめらかにする",
      "かたち", "あんてい", "ゆらゆら", "うごいても ふるえない", "FPS カウンター", "オフ", "オン", "1びょうに うつる えのかず", "A: つかう", "しようちゅう", "L: オプション",
      "ひかり", "かんたん", "ゆたか", "オリジナルに もっと ちかい", "テクスチャ", "ドットが めだたない", "ゆがみ", "テクスチャが まがらない",
      "みため", "PSXと おなじ", "N64の さいこう", "じぶんごのみ", "ぜんぶ オリジナルと おなじ", "N64で できること ぜんぶ", "ふたつの まぜあわせ", "くっきり", "なめらか" },
#else
    { "PICTURE", "AS THE ORIGINAL", "SHARPER. EXPANSION PAK", "SHARPEST. EXPANSION PAK", "NEEDS THE EXPANSION PAK", "EDGES", "SHARP", "SMOOTH", "SOFTENED ON THEIR WAY TO THE SCREEN",
      "SHAPES", "STEADY", "WOBBLY", "THEY DO NOT TREMBLE AS THEY MOVE", "FPS COUNTER", "OFF", "ON", "PICTURES SHOWN EACH SECOND", "A: USE IT", "IN USE", "L: MORE OPTIONS",
      "LIGHTS", "SIMPLE", "RICH", "BIG LIGHTS NEARER TO THE ORIGINAL", "TEXTURES", "THEIR DOTS BLENDED TOGETHER", "WARPING", "TEXTURES DO NOT BEND",
      "LOOK", "AS ON THE PSX", "BEST OF N64", "YOUR OWN", "EVERYTHING AS THE ORIGINAL", "ALL THAT THIS CONSOLE CAN ADD", "A MIXTURE OF THE OTHER TWO", "SHARP", "SMOOTH" },
#ifdef LANGUAGES
    { "IMAGEN", "COMO EL ORIGINAL", "MAS NITIDA. EXPANSION PAK", "LA MAS NITIDA. EXPANSION PAK", "NECESITA EL EXPANSION PAK", "BORDES", "NITIDOS", "SUAVES", "SUAVIZADOS AL SALIR A PANTALLA",
      "FORMAS", "FIRMES", "INQUIETAS", "NO TIEMBLAN AL MOVERSE", "CONTADOR FPS", "NO", "SI", "IMAGENES POR SEGUNDO", "A: USARLA", "EN USO", "L: MAS OPCIONES",
      "LUCES", "SENCILLAS", "RICAS", "MAS PARECIDAS A LAS DEL ORIGINAL", "TEXTURAS", "SUS PUNTOS SE FUNDEN ENTRE SI", "DEFORMACION", "LAS TEXTURAS NO SE DOBLAN",
      "ASPECTO", "COMO EN PSX", "LO MEJOR", "A TU GUSTO", "TODO COMO EL ORIGINAL", "TODO LO QUE DA ESTA CONSOLA", "UNA MEZCLA DE LOS OTROS DOS", "NITIDAS", "SUAVES" },
    { "IMAGE", "COMME L'ORIGINAL", "PLUS NETTE. EXPANSION PAK", "LA PLUS NETTE. EXPANSION PAK", "EXPANSION PAK REQUIS", "BORDS", "NETS", "LISSES", "ADOUCIS EN ALLANT A L'ECRAN",
      "FORMES", "STABLES", "TREMBLANTES", "ELLES NE TREMBLENT PAS", "COMPTEUR FPS", "NON", "OUI", "IMAGES PAR SECONDE", "A: UTILISER", "ACTIF", "L: PLUS D'OPTIONS",
      "LUMIERES", "SIMPLES", "RICHES", "PLUS PROCHES DE L'ORIGINAL", "TEXTURES", "LEURS POINTS SE FONDENT", "DEFORMATION", "LES TEXTURES NE SE PLIENT PAS",
      "STYLE", "COMME SUR PSX", "LE MIEUX DE N64", "A VOTRE GOUT", "TOUT COMME L'ORIGINAL", "TOUT CE QUE CETTE CONSOLE AJOUTE", "UN MELANGE DES DEUX AUTRES", "NETTES", "LISSES" },
    { "BILD", "WIE DAS ORIGINAL", "SCHARFER. EXPANSION PAK", "AM SCHARFSTEN. EXPANSION PAK", "BRAUCHT DAS EXPANSION PAK", "KANTEN", "SCHARF", "GLATT", "AUF DEM WEG ZUM BILDSCHIRM GEGLATTET",
      "FORMEN", "RUHIG", "WACKELIG", "SIE ZITTERN NICHT", "FPS-ANZEIGE", "AUS", "AN", "BILDER PRO SEKUNDE", "A: BENUTZEN", "AKTIV", "L: MEHR OPTIONEN",
      "LICHTER", "EINFACH", "REICH", "NAHER AM ORIGINAL", "TEXTUREN", "IHRE PUNKTE GEHEN INEINANDER UBER", "VERZERRUNG", "TEXTUREN VERBIEGEN SICH NICHT",
      "OPTIK", "WIE AUF PSX", "DAS BESTE", "EIGENE", "ALLES WIE DAS ORIGINAL", "ALLES WAS DIESE KONSOLE BIETET", "EINE MISCHUNG DER BEIDEN", "SCHARF", "GLATT" },
    { "IMMAGINE", "COME L'ORIGINALE", "PIU NITIDA. EXPANSION PAK", "LA PIU NITIDA. EXPANSION PAK", "SERVE L'EXPANSION PAK", "BORDI", "NITIDI", "MORBIDI", "AMMORBIDITI VERSO LO SCHERMO",
      "FORME", "FERME", "TREMOLANTI", "NON TREMANO MUOVENDOSI", "CONTATORE FPS", "NO", "SI", "IMMAGINI AL SECONDO", "A: USALA", "IN USO", "L: ALTRE OPZIONI",
      "LUCI", "SEMPLICI", "RICCHE", "PIU VICINE ALL'ORIGINALE", "TEXTURE", "I PUNTI SI FONDONO TRA LORO", "DEFORMAZIONE", "LE TEXTURE NON SI PIEGANO",
      "ASPETTO", "COME SU PSX", "IL MEGLIO", "A TUO GUSTO", "TUTTO COME L'ORIGINALE", "TUTTO CIO CHE LA CONSOLE AGGIUNGE", "UN MISTO DEGLI ALTRI DUE", "NITIDE", "MORBIDE" },
#endif
#endif
};
static void rows_chosen(void)
{
    ROWS = 0;
#ifdef TEXTURE_CART
    rows[ROWS++] = LOOK; rows[ROWS++] = PICTURE; rows[ROWS++] = TEXTURES; rows[ROWS++] = WARPING; rows[ROWS++] = EDGES; rows[ROWS++] = CORNERS;
#ifdef LIGHT_LAYER
    rows[ROWS++] = GLOW;
#endif
    rows[ROWS++] = COUNTER;
#endif
#ifdef LANGUAGES
    if (SEVERAL) rows[ROWS++] = LANGUAGE;
#endif
    if (ROWS) rows[ROWS++] = BACK; /* none: no page */
}
/* The whole look at once. It is not kept: it is worked out from the other rows, and what fits neither of the two is the player's own. */
enum { AS_PSX, BEST, OWN };
static int best_size(void) { return size_fits(SIZES - 1) ? SIZES - 1 : 0; }
static int look_now(void)
{
    const int size = picture_wanted >= 0 ? picture_wanted : picture_size;
    int look;
    for (look = AS_PSX; look < OWN; look++)
        if (size == (look ? best_size() : 0) && filter == look && smooth == look && straight == look && wobble == !look
#ifdef LIGHT_LAYER /* without it they make no difference */
            && lights == look
#endif
            ) break;
    return look;
}
static void look_chosen(int look) /* AS_PSX or BEST */
{
    filter = smooth = straight = lights = look; wobble = !look;
    picture_wanted = choice = look ? best_size() : 0; /* main.c does the rest with it, in one go */
}
enum { END = 0x80200000 };
static uint32_t title_page(void)
{
#ifdef R64_POOL /* each page is looked at once, when it comes: looking at all in every frame would bring their pieces for nothing */
    return guest_page_with(TEXTS, FIRST_WORD, SECOND_WORD);
#endif
    uint32_t p;
    for (p = PAGES; p + 0x10000 <= END; p += 0x10000)
        if (mem_r32(p + TEXTS) == FIRST_WORD && mem_r32(p + TEXTS + 4) == SECOND_WORD) return p;
    return 0;
}
/* The third of the three texts of each language becomes ours, with spaces up to where it ended: the game takes them away. */
static void third_named(uint32_t page)
{
    uint32_t a = page + TEXTS, end = a + TEXTS_LONG;
#ifdef R64_JPN /* ours is longer than its own: it goes over the two texts that follow, which are of the wait for the extras */
    const char *ours = third;
    for (int n = 0; n < 2; a++) if (!mem_r8(a)) n++;
    for (; a < end; a++) mem_w8(a, *ours ? (uint8_t)*ours++ : 0);
#else
    int n = 0;
    for (; a < end && n < 3 * (int)sizeof order; n++) {
        const char *ours = n % 3 == 2 ? headings[order[n / 3]] : 0;
        for (; a < end && mem_r8(a); a++) if (ours) mem_w8(a, *ours ? (uint8_t)*ours++ : ' ');
        a++;
    }
#endif
}
/* Is the third line the one chosen? All the memory is looked through (some 30 ms): only when a button is pressed. */
static uint32_t menu = 0x80070000;
static int third_chosen(uint32_t page)
{
#define CHOSEN(a) (mem_r32(a) == 1 && mem_r32((a) + 0xC) == page + MENU && mem_r32((a) + 0xE4) == 2 << 8)
    if (CHOSEN(menu)) return 1; /* where it was the last time */
    for (menu = 0x80070000; menu < END - 0x100; menu += 4) {
#ifdef R64_POOL
        if (!(menu & 0xFFF) && !guest_heap_at(menu)) { menu += 0x1000 - 4; continue; } /* nothing there, and looking would make it be */
#endif
        if (CHOSEN(menu)) return 1;
    }
    menu = 0x80070000;
    return 0;
}
/* The title waits half a minute and plays its demo: its menu counts from the moment kept at +0xE0, and has the present one at +0xDC. While
 * our page is over it that moment is always now, so the half minute begins again when the page is closed. */
static void no_demo(uint32_t page)
{
    if (mem_r32(menu) == 1 && mem_r32(menu + 0xC) == page + MENU) mem_w32(menu + 0xE0, mem_r32(menu + 0xDC));
}

/* What the game is to be told of the controller. Once a frame, with what it says: a clear bit is a pressed button. */
uint16_t options_pad(uint16_t pad)
{
    static unsigned before;
    static uint32_t title;
    unsigned down = (uint16_t)~pad, fresh;
    uint32_t was = title;
    int step;
#ifdef LANGUAGES
    static unsigned turn;
    static int sideways; /* pressed on that line, and not let go yet */
    languages_known();
#endif
    if (!ROWS) { rows_chosen(); if (!ROWS) return pad; } /* nothing to choose */
#ifdef TEXTURE_CART /* elsewhere there is no memory for the page but in the title */
    paused = mem_r32(PAUSED_AT) == 1 ? paused + (paused <= SETTLED) : 0;
    if (!paused) draw_let_go();
#endif
    title = title_page();
#ifdef PACK_AHEAD
    pack_let_go(paused || open); /* the memory is for the page, and for changing the picture's size. (On the title, when it is opened: the opening is the title too) */
#endif
#ifdef LANGUAGES
    if (SEVERAL && (!open || !title) && now_in() != language) mem_w32(LANGUAGE_AT, (uint32_t)language << 8); /* before the menu appears; after loading a game saved in another; and from the pause */
#elif !defined R64_JPN /* where it is always shown */
    if (title) mem_w32(THIRD_SHOWN, 1);
    else if (was) mem_w32(THIRD_SHOWN, 0);
#endif
    if (title && title != was) third_named(title);
    if (pad_kind && (paused || title || open)) down |= (pad_sticks[2] < 64 ? LEFT : pad_sticks[2] > 192 ? RIGHT : 0) | (pad_sticks[3] < 64 ? UP : pad_sticks[3] > 192 ? DOWN : 0);
    fresh = down & ~before;
    before = down;
    step = fresh & RIGHT ? 1 : fresh & LEFT ? -1 : 0;
    if (!open) {
        if ((paused > SETTLED && (fresh & L)) || (title && (fresh & (CROSS | START)) && third_chosen(title))) {
#ifdef PACK_AHEAD
            pack_let_go(1);
#endif
            art_in();
            if (art) { open = 1; choice = picture_size; row = 0; }
            letting_go = 1; /* and without memory for the page, that line does nothing */
        }
    } else if ((fresh & (L | SQUARE | START)) || (rows[row] == BACK && (fresh & CROSS))) { open = 0; letting_go = 1; options_save(); }
    else if (fresh & (UP | DOWN)) row = (row + (fresh & DOWN ? 1 : ROWS - 1)) % ROWS;
    else if (rows[row] == LOOK && (step || (fresh & CROSS))) look_chosen(look_now() == OWN ? (step < 0 ? BEST : AS_PSX) : !look_now());
    else if (rows[row] == PICTURE && step) choice = (choice + SIZES + step) % SIZES;
    else if (rows[row] == PICTURE && (fresh & CROSS) && choice != picture_size && size_fits(choice)) picture_wanted = choice;
    else if (rows[row] == TEXTURES && (step || (fresh & CROSS))) { filter = !filter; picture_wanted = picture_size; }
    else if (rows[row] == WARPING && (step || (fresh & CROSS))) { straight = !straight; picture_wanted = picture_size; }
    else if (rows[row] == EDGES && (step || (fresh & CROSS))) { smooth = !smooth; picture_wanted = picture_size; }
    else if (rows[row] == CORNERS && (step || (fresh & CROSS))) { wobble = !wobble; picture_wanted = picture_size; }
    else if (rows[row] == GLOW && (step || (fresh & CROSS))) { lights = !lights; picture_wanted = picture_size; }
    else if (rows[row] == COUNTER && (step || (fresh & CROSS))) counter = !counter;
#ifdef LANGUAGES
    else if (rows[row] == LANGUAGE && step && now_in() == language) do language = (language + LANGUAGE_COUNT + step) % LANGUAGE_COUNT; while (!(kept >> language & 1));
#endif
    if (open && title) no_demo(title);
    if (!open && !draw_hidden) { if (paused > SETTLED) art_in(); else art_out(); }
    if (letting_go && !down) letting_go = 0; /* the button that opened or closed it is not for the game's menu */
#ifdef LANGUAGES
    /* The game's own menu changes the language, and writes its lines again: it is told that somebody presses left or right on its third line,
     * once for each language on the way. (Its word changed from outside would leave the lines as they were.) */
    if (open && title && SEVERAL && now_in() != language) { memset(pad_sticks, 128, sizeof pad_sticks); return turn++ % 8 < 3 ? (uint16_t)~(now_in() < language ? RIGHT : LEFT) : 0xFFFF; }
    if (!open && title && (down & (LEFT | RIGHT)) && ((sideways = sideways || third_chosen(title)))) { pad |= LEFT | RIGHT; pad_sticks[2] = 128; } /* that is done in our page now */
    if (!(down & (LEFT | RIGHT))) sideways = 0;
#endif
    if (open || letting_go) { memset(pad_sticks, 128, sizeof pad_sticks); return 0xFFFF; }
    return paused ? pad | L : pad;
}

typedef struct { uint8_t top[3], bottom[3]; } Ink; /* the game's letters are grey and it colours them, from top to bottom */
static const Ink ORANGE = { { 255, 176, 32 }, { 232, 40, 0 } }, BROWN = { { 176, 128, 64 }, { 104, 64, 24 } }, BLUE = { { 200, 232, 255 }, { 72, 136, 232 } };
static void letter(surface_t *dots, float x, float y, float w, float h, const Ink *ink)
{
    const float wide = (float)draw_wide / 4, tall = (float)draw_tall * PAGE_TALL;
    float v[4][9];
    int i, k;
    rdpq_tex_upload(TILE0, dots, 0);
    for (i = 0; i < 4; i++) {
        const uint8_t *c = i & 2 ? ink->bottom : ink->top;
        v[i][0] = (x + (i & 1 ? w : 0)) * wide; v[i][1] = (y + (i & 2 ? h : 0)) * tall;
        for (k = 0; k < 3; k++) v[i][2 + k] = c[k] / 255.0f;
        v[i][5] = 1; v[i][6] = i & 1 ? dots->width : 0; v[i][7] = i & 2 ? dots->height : 0; v[i][8] = 1;
    }
    rdpq_triangle(&TRIFMT_SHADE_TEX, v[0], v[1], v[2]);
    rdpq_triangle(&TRIFMT_SHADE_TEX, v[1], v[3], v[2]);
}
static const Glyph *next_glyph(int big, const char **s)
{
    const uint8_t *c = (const uint8_t *)*s;
#ifdef R64_JPN
    if (*c >= 0xE0) { *s += 3; return &art->kana[(((c[0] & 15) << 12 | (c[1] & 63) << 6 | (c[2] & 63)) - KANA_FIRST) % KANA]; }
#endif
    (*s)++;
    return &art->font[big][(*c - FIRST) & (GLYPHS - 1)];
}
static void text(int big, float x, float y, float w, float h, const Ink *ink, const char *s) /* w: from one letter to the next */
{
    while (*s) {
        const Glyph *g = next_glyph(big, &s);
        if (g->w) { surface_t dots = surface_make_linear(art->dots + g->at, FMT_IA8, g->w, g->h); letter(&dots, x, y, w, h, ink); }
        x += w * g->step / 16;
    }
}
static float length(int big, float w, const char *s) { float n = 0; while (*s) n += w * next_glyph(big, &s)->step / 16; return n; }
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
        y = (float)(r >> 9 & 0xFF) * SCREEN_LINES / 256 * (float)draw_tall;
        light = now * 2 + (r >> 17 & 0xFF); light = light & 64 ? 63 - (light & 63) : light & 63;
        light += 50 + near * 40;
        rdpq_set_prim_color(RGBA32(light, light, light + 20 > 255 ? 255 : light + 20, 255));
        rdpq_fill_rectangle(x, y, x + (near == 3 ? 2 : 1) * (float)draw_wide / 4, y + (float)(near == 3 && draw_tall > 1 ? 2 : 1));
    }
}
static void picture(const uint8_t *px, int w, int h, float x, float y, float to_w, float to_h)
{
    surface_t s = surface_make_linear((void *)px, FMT_RGBA32, (uint16_t)w, (uint16_t)h);
    rdpq_tex_blit(&s, x * (float)draw_wide / 4, y * (float)draw_tall * PAGE_TALL, &(rdpq_blitparms_t){ .scale_x = to_w * (float)draw_wide / 4 / (float)w, .scale_y = to_h * (float)draw_tall * PAGE_TALL / (float)h, .filtering = true });
}
static void letters(void)
{
    rdpq_set_mode_standard();
    rdpq_mode_combiner(RDPQ_COMBINER_TEX_SHADE);
    rdpq_mode_blender(RDPQ_BLENDER_MULTIPLY);
    rdpq_mode_filter(FILTER_BILINEAR);
}

/* The counter goes over the game, when the page and all its letters are not in memory: of those only the ten digits are brought,
 * 2.5 KB, the first time. Not with the game paused: there it does not draw again where the digits were, and they would stay. */
void counter_draw(unsigned n)
{
    static uint8_t *digits;
    static Glyph g[10];
    char line[4];
    int i;
    if (paused && !open) return;
    if (!digits) {
        const unsigned at = dfs_rom_size("page.bin") > 0 ? dfs_rom_addr("page.bin") : 0;
        if (!at) return;
        data_cache_hit_writeback_invalidate(g, sizeof g);
        dma_read(g, at + offsetof(Art, font[0]['0' - FIRST]), sizeof g);
        digits = malloc_uncached_aligned(16, 10u * g[0].w * g[0].h); /* one behind another, all as big */
        if (!digits) return;
        dma_read(digits, at + offsetof(Art, dots) + g[0].at, 10u * g[0].w * g[0].h);
    }
    draw_on_top();
    letters();
    snprintf(line, sizeof line, "%u", n > 999 ? 999 : n);
    for (i = 0; line[i]; i++) {
        surface_t dots = surface_make_linear(digits + (line[i] - '0') * g[0].w * g[0].h, FMT_IA8, g[0].w, g[0].h);
        letter(&dots, 16 + 14 * i, 16, 16, 16, &ORANGE);
    }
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
    rdpq_fill_rectangle(0, 0, 512 * draw_wide / 4, SCREEN_LINES * draw_tall);
}
static void page_still(void) /* the logo and all that is written */
{
    char line[96];
    const char *const *say;
    int i, in;
    const int many = ROWS > 2; /* the logo beside the heading, and smaller letters, or it does not all fit */
    const float wide = many ? 13 : 16, tall = many ? (ROWS > 9 ? 11 : 12) : 16;
    float x, y;
    in = now_in();
    say = texts[in];
    x = 256 - (132 + 12 + length(1, 25, headings[in])) / 2;
    rdpq_set_mode_standard();
    rdpq_mode_filter(FILTER_BILINEAR);
    rdpq_mode_blender(RDPQ_BLENDER_MULTIPLY);
    if (many) picture(art->logo, LOGO_W, LOGO_H, x, 13, 132, 58);
    else picture(art->logo, LOGO_W, LOGO_H, 256 - 102, 14, 204, 90);
    letters();
    if (many) text(1, x + 132 + 12, 32, 25, 25, &BLUE, headings[in]);
    else middle(1, 110, 26, 26, &BLUE, headings[in]);
    for (i = 0, y = many ? 79 : 148; i < ROWS; i++) {
        const Ink *ink = i == row ? &ORANGE : &BROWN;
        const char *label = say[T_PICTURE], *value = size_names[choice], *more = say[size_fits(choice) ? T_ORIGINAL + choice : T_NEEDS];
        if (rows[i] == BACK) { middle(0, many ? y : 174, wide, tall, ink, backs[in]); continue; }
        if (rows[i] == LOOK) { const int look = look_now(); label = say[T_LOOK]; value = say[T_AS_PSX + look]; more = say[T_ALL_AS + look]; }
        if (rows[i] == TEXTURES) { label = say[T_TEXTURES]; value = say[filter ? T_SMOOTH_TEXTURES : T_SHARP_TEXTURES]; more = say[filter ? T_BLENDED : T_ORIGINAL]; }
        if (rows[i] == WARPING) { label = say[T_WARPING]; value = say[straight ? T_OFF : T_ON]; more = say[straight ? T_STRAIGHT : T_ORIGINAL]; }
        if (rows[i] == EDGES) { label = say[T_EDGES]; value = say[smooth ? T_SMOOTH : T_SHARP]; more = say[smooth ? T_SOFTENED : T_ORIGINAL]; }
        if (rows[i] == CORNERS) { label = say[T_SHAPES]; value = say[wobble ? T_WOBBLY : T_STEADY]; more = say[wobble ? T_ORIGINAL : T_STILL]; }
        if (rows[i] == GLOW) { label = say[T_LIGHTS]; value = say[lights ? T_RICH : T_SIMPLE]; more = lights ? say[T_NEARER] : ""; }
        if (rows[i] == COUNTER) { label = say[T_COUNTER]; value = say[counter ? T_ON : T_OFF]; more = say[T_PER_SECOND]; }
#ifdef LANGUAGES
        if (rows[i] == LANGUAGE) { label = languages[in]; value = names[in]; more = ""; }
#endif
        text(0, 88, y, wide, tall, ink, label);
        snprintf(line, sizeof line, "< %s >", value);
        text(0, 424 - length(0, wide, line), y, wide, tall, ink, line);
        if (i == row) middle(0, 200, 11, 12, &BLUE, more);
        y += ROWS > 9 ? 12 : 13;
    }
    if (rows[row] == PICTURE && choice != picture_size && size_fits(choice)) snprintf(line, sizeof line, "%s     B: %s", say[T_USE], backs[in]);
    else snprintf(line, sizeof line, rows[row] == PICTURE && choice == picture_size ? "%s     B: %s" : "%.0sB: %s", say[T_IN_USE], backs[in]);
    middle(0, 215, 11, 12, &BROWN, line);
}
/* On top of a picture that has everything else in it. */
void options_draw(void)
{
    static unsigned now;
    const int shown = open || draw_hidden; /* closed in the middle of a picture: this one still, for there is nothing under it */
    if (!art || (!shown && paused <= SETTLED)) { draw_hidden = 0; return; }
    if (paused) draw_keep();
    draw_on_top();
    if (!shown) { letters(); text(0, 16, 16, 12, 13, &BLUE, texts[now_in()][T_MORE]); return; }
    covered = 3; draw_under = put_back;
    now++;
    rdpq_set_mode_standard();
    rdpq_mode_filter(FILTER_BILINEAR);
    rdpq_mode_dithering(DITHER_SQUARE_SQUARE);
    picture(art->sky, SKY_W, SKY_H, 0, 0, 512, 240);
    stars(now);
    page_still();
    draw_hidden = open; /* the next one: the page covers all of it */
}
#endif
