#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdbool.h>

#include<zos_sys.h>
#include<zos_time.h>
#include<zos_vfs.h>
#include<zos_keyboard.h>
#include<zos_video.h>
#include<zvb_hardware.h>
#include<zvb_gfx.h>
#include<zvb_sprite.h>
#include<zvb_sound.h>

#ifndef __SDCC_VERSION_MAJOR
#define __at(addr)
#define __naked
#define __sfr
#define __banked
#define va_list struct {int dummy; }
#define va_start(ap, last)
#define va_end(ap)
#endif

//#include "Raven.h"
#include "img.h"
#include "main.h"
#include "game.h"

gfx_context ctx;
uint8_t sprite_count=0;
uint8_t last_sprite_count=0;
gfx_sprite sprites[128];

bool done;

zos_dev_t ser;

void debug_log(const char *message)
{
    size_t size=strlen(message);

    write(ser, message, &size);
    size=2;
    write(ser, "\r\n", &size);
}

void debug_logf(const char *format, ...)
{
    char buffer[256];
    va_list args;
    va_start(args, format);
    vsprintf(buffer, format, args);
    va_end(args);
    debug_log(buffer);
}

void initialize_graphics() {
    ser = open("#SER0",O_WRONLY);
    if (ser < 0) {
        printf("Failed to open serial port\n");
	    exit(1);
    }
    debug_log("Initializing...");

    // Initialize the graphics context
    // Set to tiled 640x320 mode
    gfx_initialize(ZVB_CTRL_VID_MODE_GFX_640_8BIT, &ctx);

    char mapline[80];
    memset(mapline,0,sizeof(mapline));
    for(int layer=0;layer<2;layer++) {
        for(int y=0;y<40;y++)
        {
            gfx_tilemap_load(&ctx, mapline, sizeof(mapline), layer, 0, y);
        }
    }
    gfx_tileset_add_color_tile(&ctx,254,254);
    gfx_tileset_add_color_tile(&ctx,255,255);
    for(int x=0;x<20;x++) gfx_tilemap_place(&ctx,254,0,x,7);
    debug_log("Clear sprites");
    clear_sprites();
    for(int x=0;x<5;x++) gfx_tilemap_place(&ctx,255,0,x,7);
    
    gfx_tileset_options options0 = {TILESET_COMP_LZ, 0*256, 0, 0};
    gfx_palette_load(&ctx, gfx_palette, gfx_palette_len, 0);
    const uint16_t solid_color[2]={0xf800,0x07e0}; // Red and Green
    gfx_palette_load(&ctx,solid_color,4,254);
    for(int x=5;x<10;x++) gfx_tilemap_place(&ctx,255,0,x,7);
    debug_log("Loading tiles");
    decompress_tiles();

    for(int x=10;x<15;x++) gfx_tilemap_place(&ctx,255,0,x,7);
    debug_log("Initalized.");
    for(int x=15;x<20;x++) gfx_tilemap_place(&ctx,255,0,x,7);
}

void reset_sprite(void)
{
    last_sprite_count = sprite_count;
    sprite_count=0;
    memset(sprites, 0, sizeof(sprites));
}

void add_sprite(uint16_t x, uint8_t y, uint8_t sprite, uint16_t flags)
{
    if(sprite_count >= 128) return;
    sprites[sprite_count].x = x+16; // Note sprites are displayed anchored the bottom right corner
    sprites[sprite_count].y = y+16;
    sprites[sprite_count].tile = sprite;
    sprites[sprite_count].flags = flags;
    sprite_count++;
}

void render_sprites(void)
{
    uint8_t count = sprite_count;
    if(count < last_sprite_count) count = last_sprite_count;
    gfx_sprite_render_array(&ctx, 0, sprites, count);
}

void clear_sprites(void)
{
    reset_sprite();
    sprite_count=128;
    render_sprites();
    sprite_count=0;
}

void draw_map(const uint8_t *buffer, uint16_t width, uint16_t height)
{
    uint16_t y;
    uint16_t offset=0;

    for(y=0; y<height; y++) {
        gfx_tilemap_load(&ctx,buffer+offset,width,0,0,y);
        offset+=y;
    }
}

void draw_message_xy(const uint8_t *message, uint8_t x,uint8_t y)
{
    size_t size = strlen(message);
    gfx_tilemap_load(&ctx,message,size,0,x,y);
}

void draw_tile_xy(uint8_t tile, uint8_t x, uint8_t y)
{
    gfx_tilemap_place(&ctx,tile,0,x,y);
}

uint8_t handle_input(uint8_t key)
{
    switch(key)
    {
        case KB_ESC:
            done = true;
            return MAX_INPUT;
        case KB_KEY_W:
        case KB_UP_ARROW:
            return INPUT_UP;
        case KB_KEY_S:
        case KB_DOWN_ARROW:
            return INPUT_DOWN;
        case KB_KEY_A:
        case KB_LEFT_ARROW:
            return INPUT_LEFT;
        case KB_KEY_D:
        case KB_RIGHT_ARROW:
            return INPUT_RIGHT;
        case KB_KEY_V:
        case KB_KEY_SPACE:
            return INPUT_A;
        case KB_KEY_BACKSPACE:
        case KB_KEY_B:
            return INPUT_B;
        case KB_KEY_COMMA:
        case KB_KEY_X:
            return INPUT_X;
        case KB_KEY_PERIOD:
        case KB_KEY_Y:
            return INPUT_Y;
        case KB_KEY_ENTER:
            return INPUT_START;
        case KB_KEY_QUOTE:
        case KB_RIGHT_SHIFT:
            return INPUT_SELECT;
        case KB_KEY_LEFT_BRACKET:
        case KB_KEY_Q:
            return INPUT_L;
        case KB_KEY_RIGHT_BRACKET:
        case KB_KEY_E:
            return INPUT_R;
        default:
            return MAX_INPUT;
    }
}

void send_input(uint8_t input, bool down)
{
    game_handle_input(input, down);
}

void process_input(void)
{
    unsigned char keys[32];
    int size;
    bool pressed = true;

    do {
        size=32;
        read(DEV_STDIN, &keys, &size);
        for(int i=0;i<size;i++) {
            char key = keys[i];
           //debug_logf("Processing input key %02x.", key);
           if(key == KB_RELEASED) {
                pressed = false;
            } else {
                uint8_t input = handle_input(key);
                if(input >= MAX_INPUT) {
                    pressed = true;
                    continue;
                }
                send_input(input, pressed);
                pressed=true;
            }
        }
    } while(size>0);
#if 0
    // Scan for game controller
    uint16_t value = controller_read();
    uint16_t changed = value ^ controller_state;
    if(changed) debug_logf("Ctrl: %04x, %04x", value, changed);
    controller_state = value;
    // Edge triggered
    for(uint8_t i=0;i<12;i++) {
        if(changed & (1<<i)) {
            uint8_t input = map_controller[i];
            bool down = (value & (1<<i)) == 0;
            send_input(input, down);
        }
    }
#endif
}


int main() {
    initialize_graphics();
    /* Initialize the keyboard by setting it to raw and non-blocking */
    void* arg = (void*) (KB_READ_NON_BLOCK | KB_MODE_RAW);
    ioctl(DEV_STDIN, KB_CMD_SET_MODE, arg);
    game_init();

    done=false;
    while(!done) {
        process_input();
        game_update();
        // Wait for VBlank
        gfx_wait_vblank(&ctx);
        game_render();
        // Update sprites if needed
        if(sprite_count!=last_sprite_count) {
            gfx_sprite_render_array(&ctx,0,sprites,sprite_count);
            last_sprite_count=sprite_count;
        }
        // Wait for end of VBlank
        gfx_wait_end_vblank(&ctx);
    }

    debug_log("Quitting.");

    // Clear out sprites
    memset(sprites, 0, sizeof(sprites));
    render_sprites();
    zvb_sound_reset();
    ioctl(DEV_STDOUT, CMD_RESET_SCREEN, NULL);
    printf("Exiting...\n");

    printf("Goodbye!\n");
    close(ser);

    exit(0);

    return 0;
}
