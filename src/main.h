#ifndef MAIN_H
#define MAIN_H

#include <stdint.h>
#include <stdbool.h>

enum INPUT
{
    INPUT_UP,
    INPUT_DOWN,
    INPUT_LEFT,
    INPUT_RIGHT,
    INPUT_A,
    INPUT_B,
    INPUT_X,
    INPUT_Y,
    INPUT_START,
    INPUT_SELECT,
    INPUT_L,
    INPUT_R,
    MAX_INPUT
};

// Which input device was observed last - drives the on-screen help text.
enum INPUT_DEVICE {
    DEVICE_NONE,        // No input yet: show controls for both devices.
    DEVICE_KEYBOARD,
    DEVICE_CONTROLLER
};
extern uint8_t input_device;

#define SPRITE_FLAG_PRIORITY 0x02
#define SPRITE_FLAG_FLIP_Y 0x04
#define SPRITE_FLAG_FLIP_X 0x08

void set_game_state(enum GameState new_state);
/// Fill off-screen sprites table to their default state
void reset_sprite(void);
/// Render all sprites to the screen from the off-screen sprites table
void render_sprites(void);
/// Clear all sprites from the screen and off-screen sprites table
void clear_sprites(void);
/// Add a sprite to the screen with the given parameters
void add_sprite(uint16_t x, uint8_t y, uint8_t sprite, uint16_t flags);

/// Show map on layer 0
void show_map(uint8_t *map,uint8_t width,uint8_t height);
/// Show message on layer 0 (zero terminated)
void draw_message_xy(const uint8_t *message, uint8_t x,uint8_t y);
/// Show tile on layer 0
void draw_tile_xy(uint8_t tile,uint8_t x,uint8_t y);

/// @brief Handle input from keyboard and game controller
/// @param key input key code
void debug_log(const char *message);
/// @brief  Log a formatted message to the debug output
/// @param format The format string (printf-style)
/// @param ... The values to format
void debug_logf(const char *format, ...);


#endif