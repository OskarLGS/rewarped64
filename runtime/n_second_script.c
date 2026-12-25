/* The second game's script interpreter (SCUS_941.54, 8003A014 and the handlers after it; docs/12). It is the third's, a year
 * younger: the same instructions but the last three, the same handlers in the same order. Only where things are is another, so this
 * file says that and n_script.c, included at the end, does the work. The one difference inside: before two of its last
 * instructions the original has two stores that nothing reaches, so the handlers after them are 8 bytes further (LATE). */
#include "r64.h"
#ifdef R64_FIRST_GAMES
#define SECOND_SCRIPT
#define P(place) ((place) + 0x11EC)
enum { CODE_END = 0x8003AE54u, CODE_SUM = 0x92B9E70Du, TABLE_ADDR = 0x8005C514u, TABLE_LEN = 79, TABLE_SUM = 0x17E3FBF0u, LATE = 8, SINES = 0x8005BCB0u, CHANCE = 0x8005F29Cu,
       BUTTONS = 0x80036FACu, DIRECTION = 0x8004F078u, TURNED = 0x8001EAD8u, SPAWNED = 0x8003981Cu };
#define QUESTION 80037698
#define SHOW_FRAME 800391D8
#define DOORS_LIST \
    { 0x3A, 0, 0x817C }, { 0x42, 0, 0x8D08 }, { 0x3C, 1, 0x9310 }, { 0x38, 1, 0x9104 }, { 0x43, 0, 0x8700 }, { 0x3F, 0, 0x8AFC }, { 0x41, 0, 0x8C14 }, \
    { 0x35, 1, 0x900C }, { 0x36, 1, 0x900C }, { 0x37, 1, 0x900C }, { 0x45, 1, 0x94C4 }, { 0x44, 1, 0x9684 }, { 0x46, 0, 0x8AFC }, { 0x48, 0, 0x8E14 }, { 0x40, 0, 0x8F00 }, \
    { 0x28, 0, 0x7448 }, { 0x29, 0, 0x756C }, { 0x30, 0, 0x7440 }, { 0x4A, 0, 0x9A14 }, { 0x4B, 0, 0x9AA4 }, { 0x4C, 0, 0x9B14 }, \
    { 0x4D, 0, 0x9C08 },
#define script_run second_script_run
#define script_back_call second_script_back_call
#define script_back_routine second_script_back_routine
#define script_back_code second_script_back_code
#define script_back_push second_script_back_push
#define script_back_reload second_script_back_reload
#define script_back_answer second_script_back_answer
#define script_back_flags second_script_back_flags
#define script_back_plain second_script_back_plain
#include "n_script.c"
#endif
