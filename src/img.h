#ifndef IMG_H
#define IMG_H

#include <stdint.h>

extern uint16_t gfx_palette[256];
extern uint16_t gfx_palette_len;
extern uint16_t *gfx_tiles_aa;
extern uint16_t gfx_tiles_aa_len;
extern uint16_t *gfx_tiles_ab;
extern uint16_t gfx_tiles_ab_len;
extern uint16_t *gfx_tiles_ac;
extern uint16_t gfx_tiles_ac_len;
extern uint16_t *gfx_tiles_ad;
extern uint16_t gfx_tiles_ad_len;

void decompress_tiles(void);

#endif
