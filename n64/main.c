/* First N64 program of the project: proves that the compiler, libdragon, the ROM
 * builder and the emulators all work, before any of the game goes in.
 * It prints to the screen and to the emulator's debug channel, and says how much memory
 * the console has: the game needs the Expansion Pak (8 MB). */
#include <libdragon.h>

int main(void)
{
    debug_init_isviewer(); /* text for the emulator's terminal: lets a script check the ROM ran */
    console_init();
    printf("Rewarped 64\n\nmemory: %d MB%s\n", get_memory_size() >> 20,
           is_memory_expanded() ? " (Expansion Pak)" : " - Expansion Pak needed");
    debugf("rewarped64: alive, %d MB\n", get_memory_size() >> 20);
    while (1) {}
}
