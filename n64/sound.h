/* The mixing done by the console's second processor (rsp_sound.S). */
void sound_open(void);  /* after audio_init; from here on the sound chip writes lists instead of mixing */
void sound_frame(void); /* the frame's list goes to be mixed, and what is ready to the speakers */
void sound_mix(const Stretch *l, int n, int16_t *out); /* one list, sent: not yet done when this returns. If it is in the ring (sound.c) it may go round it */
extern unsigned sound_made, sound_taken; /* samples */
extern int sound_peak;                   /* the loudest value */
#ifdef SOUND_CART
uint32_t sound_fetched(void); /* lines of recordings brought from the cartridge so far */
extern unsigned sound_late, sound_stood; /* lists that waited a frame for their recordings; times this processor did */
#endif
