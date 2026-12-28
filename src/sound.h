// the sound of a stone on the board
#ifndef MOKU_SOUND_H
#define MOKU_SOUND_H

// opens the speakers, which takes a moment; playing does it too when this wasn't called
void moku_sound_init(void);
void moku_sound_shutdown(void);

// does nothing on a computer without sound
void moku_sound_play(void);

#endif
