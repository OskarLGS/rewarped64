/* What the player can choose (page.c), and what that needs from the others. */
#include <stdint.h>
enum { SIZES = 3 }; /* of the picture: main.c says which */
extern int picture_size, picture_wanted, wobble, smooth, filter, straight, lights, counter;
extern const char *const size_names[SIZES];
void options_load(void), options_save(void), options_draw(void);
int size_fits(int size);
void counter_draw(unsigned n); /* the pictures shown in the last second, in the game's digits */
uint16_t options_pad(uint16_t pad);
const uint8_t *load_sector(unsigned sector); /* main.c: the cartridge's memory for saved games */
void save_sector(unsigned sector, const uint8_t *data);
void draw_on_top(void), draw_wait(void); /* draw.c */
#ifdef R64_EUR
#define SCREEN_LINES 256 /* the European game's pictures are that tall */
#else
#ifdef R64_FOUR
#define SCREEN_LINES 216 /* only the game's: 48 KB less for the two (docs/14, "The build for 4 MB") */
#else
#define SCREEN_LINES 240 /* the USA one's have 216, in the middle */
#endif
#endif
extern int draw_wide, draw_tall;
void draw_keep(void), draw_let_go(void);
int draw_back(void);
extern void (*draw_under)(void);
extern int draw_hidden;
