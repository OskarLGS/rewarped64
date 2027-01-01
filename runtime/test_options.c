/* What the N64's page of options keeps in the cartridge, and what it makes of it at the next start (options_load, options_save; docs/15). `make test`.
 * n64/page.c itself, without the page: of the SDK it then wants only whether the Expansion Pak is there. */
#include <stdio.h>
#include "r64.h"
#undef R64_FIRST_GAMES /* (on the PC one program runs all the games) */
#include "../n64/page.c"

static uint8_t sector[128];
static int box, bad;
bool is_memory_expanded(void) { return box; }
const uint8_t *load_sector(unsigned n) { (void)n; return sector; }
void save_sector(unsigned n, const uint8_t *data) { (void)n; memcpy(sector, data, sizeof sector); }

static int *const all[] = { &picture_size, &size_kept, &language, &wobble, &smooth, &filter, &straight, &lights, &counter };
enum { ALL = sizeof all / sizeof *all };
static int fresh[ALL];
static void start(int with_box) /* as the console switched on: the variables as built, what the cartridge keeps, and written back, as main.c does */
{
    int i;
    for (i = 0; i < ALL; i++) *all[i] = fresh[i];
    box = with_box;
    options_load(); options_save();
}
static void is(const char *what, int size, int look, int wobbly, int count)
{
    const int ok = picture_size == size && smooth == look && filter == look && straight == look && lights == look && wobble == wobbly && counter == count;
    if (!ok) bad++;
    printf("%s %s: size %d, smooth %d, filter %d, straight %d, lights %d, wobble %d, counter %d\n", ok ? "ok " : "BAD", what, picture_size, smooth, filter, straight, lights, wobble, counter);
}
static void old(int size, int flags) /* as a ROM of before 1-1-2027 wrote it */
{
    memset(sector, 0, sizeof sector);
    memcpy(sector, mark, 4);
    sector[4] = (uint8_t)size; sector[5] = (uint8_t)~size; sector[6] = 1; sector[7] = (uint8_t)~1; sector[8] = (uint8_t)flags; sector[9] = (uint8_t)~flags;
}

int main(void)
{
    int i;
    for (i = 0; i < ALL; i++) fresh[i] = *all[i];
    start(1); is("first start, 8 MB", 2, 1, 0, 0);
    picture_size = 0; smooth = filter = straight = lights = 0; wobble = counter = 1; options_save();
    start(1); is("all chosen the other way, and back", 0, 0, 1, 1);
    picture_size = 1; options_save();
    start(0); is("the box taken out", 0, 0, 1, 1);
    filter = smooth = straight = lights = 1; options_save(); /* something else chosen meanwhile */
    start(0); is("the same, once more", 0, 1, 1, 1);
    start(1); is("the box back: the size that was wanted", 1, 1, 1, 1);
    memset(sector, 0, sizeof sector);
    start(0); is("first start, 4 MB", 0, 1, 0, 0);
    start(1); is("and then with the box", 2, 1, 0, 0);
    memset(sector, 0xFF, sizeof sector);
    start(1); is("a memory with rubbish", 2, 1, 0, 0);
    old(0, 1 | 1 << 2); start(1); is("kept by an older ROM: only what started as now counts", 2, 1, 1, 1);
    if (language != 1) { bad++; puts("BAD its language"); }
    old(1, 0); start(1); is("the same, with a size that had to be chosen", 1, 1, 0, 0);
    printf("options: %d wrong\n", bad);
    return bad != 0;
}
