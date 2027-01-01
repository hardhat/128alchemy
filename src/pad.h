#ifndef PAD_H
#define PAD_H

#include <stdint.h>

// Polled SNES-style pads on the Zeal user port (see pad.asm). Polled pad
// state survives DMA bus freezes, unlike keyboard event rings, so the pad
// is the primary device and is merged over the keyboard each tick.
extern uint16_t pad1, pad2;   // asserted bits from the last pad_poll()

void pad_init(void);          // program the user-port PIO once at boot
void pad_poll(void);          // one latch transaction samples both ports

// SNES serial bit order (pad.asm):
#define PAD_B      0x0001
#define PAD_Y      0x0002
#define PAD_SELECT 0x0004
#define PAD_START  0x0008
#define PAD_UP     0x0010
#define PAD_DOWN   0x0020
#define PAD_LEFT   0x0040
#define PAD_RIGHT  0x0080
#define PAD_A      0x0100
#define PAD_X      0x0200
#define PAD_L      0x0400
#define PAD_R      0x0800

// Game mapping lives in main.c (map_controller[]): d-pad move,
// A/B pick ingredients, START combine, SELECT quit.

#endif // PAD_H
