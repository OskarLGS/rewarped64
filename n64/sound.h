/* The mixing done by the console's second processor (rsp_sound.S). */
void sound_out(void);   /* the way to the loudspeakers, opened */
void sound_rate(void);  /* after the screen has changed: the two keep the same time */
void sound_less(void);  /* keep a little less sound made beforehand: the game then goes that much nearer to what is heard and seen */
extern int sound_keeps; /* pieces of 8 ms */
void sound_level_begins(void); /* (only in the program for 4 MB) */
extern unsigned sound_dry; /* times there was none */
extern uint32_t sound_silent; /* and for how long, in ticks */
int sound_has(void);    /* how many there are */
int sound_behind(void); /* the game has lost more than a picture's time, and is making up for it */
void sound_open(void);  /* after sound_out; from here on the sound chip writes lists instead of mixing */
void sound_frame(void); /* the frame's list goes to be mixed, and what is ready to the speakers */
void sound_mix(const Stretch *l, int n, int16_t *out); /* one list, sent: not yet done when this returns. If it is in the ring (sound.c) it may go round it */
extern unsigned sound_made, sound_taken; /* samples */
extern int sound_peak;                   /* the loudest value */
#ifdef SOUND_CART
uint32_t sound_fetched(void); /* lines of recordings brought from the cartridge so far */
extern unsigned sound_late, sound_stood; /* lists that waited a frame for their recordings; times this processor did */
#endif
