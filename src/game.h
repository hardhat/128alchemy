#ifndef GAME_H
#define GAME_H
#include <stdint.h>
#include <stdbool.h>

#include "main.h"

void game_init(void);
void game_update(void);
void game_render(void);
void game_handle_input(uint8_t input, bool down);

#endif