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
#include "save.h"
#include "pad.h"
#include "sound.h"

gfx_context ctx;
uint8_t sprite_count=0;
uint8_t last_sprite_count=0;
gfx_sprite sprites[128];

bool done;

uint8_t input_device = DEVICE_NONE; // Last-observed input device (help text).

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

// Pad bit -> game input mapping (pad.h bit order). MAX_INPUT = unused.
// SELECT quits directly in poll_controller() (like KB_ESC in handle_input).
static const uint8_t map_controller[12] = {
    INPUT_B,       // bit 0:  B      - second ingredient
    MAX_INPUT,     // bit 1:  Y      - unused
    MAX_INPUT,     // bit 2:  SELECT - quit (poll_controller)
    INPUT_SELECT,  // bit 3:  START  - combine
    INPUT_UP,      // bit 4:  UP
    INPUT_DOWN,    // bit 5:  DOWN
    INPUT_LEFT,    // bit 6:  LEFT
    INPUT_RIGHT,   // bit 7:  RIGHT
    INPUT_A,       // bit 8:  A      - first ingredient
    MAX_INPUT,     // bit 9:  X      - unused
    MAX_INPUT,     // bit 10: L      - unused
    MAX_INPUT      // bit 11: R      - unused
};

static void poll_controller(void)
{
    // The polled pad is the primary device: a latch read has no events to
    // lose, unlike the keyboard ring (the OS ISR can starve during zvb
    // render windows). Press edges become one-shot inputs, like key latches.
    // A detached port reads 0x0000, so keyboard-only play (and the headless
    // CI) is unaffected. Only port 1 is read: the headless SNES mouse sits
    // on port 2 and its stray bits must not leak into game input.
    static uint16_t pad_prev = 0;
    pad_poll();
    uint16_t pad = pad1;
    uint16_t edge = pad & (uint16_t)~pad_prev;
    pad_prev = pad;
    if (edge & PAD_SELECT) {
        done = true;                      // SELECT quits, like KB_ESC.
    }
    if (edge) {
        input_device = DEVICE_CONTROLLER; // Help text follows the pad.
        for(uint8_t i=0;i<12;i++) {
            if(edge & (1<<i)) {
                send_input(map_controller[i], true);
            }
        }
    }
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
                input_device = DEVICE_KEYBOARD; // Help text follows keys.
                send_input(input, pressed);
                pressed=true;
            }
        }
    } while(size>0);
    poll_controller();
}


int main(int argc, char* argv[]) {
    initialize_graphics();
    /* Initialize the keyboard by setting it to raw and non-blocking */
    void* arg = (void*) (KB_READ_NON_BLOCK | KB_MODE_RAW);
    ioctl(DEV_STDIN, KB_CMD_SET_MODE, arg);
    pad_init();   // user-port PIO for polled SNES-style pads (pad.asm)
    sound_init(); // song-table player on the sound peripheral (sound.c)
    // Save filename: the guest-shell launch parameter (argv[0], e.g.
    // "128alch winsave" -> "winsave") when present, else the default
    // "128alch.sav".  Resolved once here, before game_init() loads.
    save_init(argc > 0 ? argv[0] : NULL);
    game_init();

    // Sound clock: wall time per frame in ms (the moviehangman pattern) -
    // timer 0 is re-based every frame and read back as the frame delta,
    // which sound_update() consumes to advance the song.
    zos_time_t delta;
    delta.t_millis = 0;
    settime(0,&delta);

    done=false;
    while(!done) {
        process_input();
        gettime(0,&delta);
        uint16_t elapsed = delta.t_millis;
        if(elapsed==0) elapsed=16;
        delta.t_millis = 0;
        settime(0,&delta);
        sound_update(elapsed);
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
    // Final save of this session (discovery saves already covered every
    // change; this rotates the previous save into .bak one last time).
    game_save();

    // Clear out sprites
    memset(sprites, 0, sizeof(sprites));
    render_sprites();
    sound_term();     // Silence + master volume 0 before the hardware reset.
    zvb_sound_reset();
    ioctl(DEV_STDOUT, CMD_RESET_SCREEN, NULL);
    printf("Exiting...\n");

    printf("Goodbye!\n");
    close(ser);

    exit(0);

    return 0;
}
