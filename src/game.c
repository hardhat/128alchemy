#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "main.h"
#include "game.h"

struct Game {
    uint8_t inventory[256]; // What elements are in the player's inventory.
    uint8_t count;  // How many elements we've found in the inventory.
    uint8_t old_active; // Which item was active last time
    uint8_t active; // Which item is active
    uint8_t top;    // Which item is top of inventory
    uint8_t ingredient_a;   // The first ingredient for a combination.
    uint8_t ingredient_b;   // The second ingredient for a combination.
} game;

typedef struct {
    const char *result;
    const char *element1;
    const char *element2;
} Recipe;

const Recipe recipes[] = {
    {"pressure", "air", "air"}, {"energy", "air", "fire"}, {"dust", "air", "earth"}, {"lava", "earth", "fire"},
    {"rain", "air", "water"}, {"mud", "earth", "water"}, {"steam", "fire", "water"}, {"sea", "water", "water"},
    {"wind", "air", "energy"}, {"stone", "air", "lava"}, {"atmosphere", "air", "pressure"}, {"cloud", "air", "steam"},
    {"earthquake", "earth", "energy"}, {"gunpowder", "dust", "fire"}, {"salt", "fire", "sea"}, {"volcano", "earth", "lava"},
    {"granite", "lava", "pressure"}, {"obsidian", "lava", "water"}, {"brick", "fire", "mud"}, {"plant", "earth", "rain"},
    {"flood", "rain", "rain"}, {"ocean", "sea", "sea"}, {"geyser", "steam", "earth"}, {"sky", "air", "cloud"},
    {"sand", "air", "stone"}, {"wall", "brick", "brick"}, {"fog", "cloud", "earth"}, {"mountain", "earth", "earthquake"},
    {"storm", "cloud", "energy"}, {"metal", "fire", "stone"}, {"explosion", "fire", "gunpowder"}, {"swamp", "mud", "plant"},
    {"tsunami", "earthquake", "ocean"}, {"algae", "ocean", "plant"}, {"isle", "ocean", "volcano"}, {"wave", "ocean", "wind"},
    {"cotton", "cloud", "plant"}, {"grass", "earth", "plant"}, {"tobacco", "fire", "plant"}, {"seaweed", "ocean", "plant"},
    {"garden", "plant", "plant"}, {"moss", "plant", "stone"}, {"coal", "plant", "pressure"}, {"ash", "energy", "volcano"},
    {"cloud", "air", "steam"}, {"eruption", "energy", "volcano"}, {"hurricane", "energy", "wind"}, {"rust", "air", "metal"},
    {"sound", "air", "wave"}, {"atomic bomb", "energy", "explosion"}, {"grenade", "explosion", "metal"}, {"fireworks", "explosion", "sky"},
    {"glass", "fire", "sand"}, {"sun", "fire", "sky"}, {"dew", "fog", "grass"}, {"bullet", "gunpowder", "metal"},
    {"archipelago", "isle", "isle"}, {"steel", "coal", "metal"}, {"electricity", "energy", "metal"}, {"blade", "metal", "stone"},
    {"mountain range", "mountain", "mountain"}, {"river", "mountain", "water"}, {"beach", "ocean", "sand"},
    {"horizon", "ocean", "sky"}, {"flower", "garden", "plant"}, {"ivy", "plant", "wall"}, {"diamond", "coal", "pressure"},
    {"sandstorm", "energy", "sand"}, {"clay", "mud", "sand"}, {"cactus", "plant", "sand"}, {"desert", "sand", "sand"},
    {"quicksand", "sand", "swamp"}, {"dune", "sand", "wind"}, {"moon", "sky", "stone"}, {"boiler", "metal", "steam"},
    {"sandstone", "sand", "stone"}, {"life", "energy", "swamp"}, {"house", "wall", "wall"}, {"pond", "garden", "water"},
    {"bird", "air", "life"}, {"scissors", "blade", "blade"}, {"blender", "blade", "electricity"}, {"scythe", "blade", "grass"},
    {"sword", "blade", "metal"}, {"golem", "clay", "life"}, {"pyramid", "desert", "stone"}, {"oasis", "desert", "water"},
    {"ring", "diamond", "metal"}, {"human", "earth", "life"}, {"light bulb", "electricity", "glass"}, {"wire", "electricity", "metal"},
    {"pottery", "fire", "clay"}, {"water lily", "flower", "pond"}, {"sunflower", "flower", "sun"}, {"glasses", "glass", "glass"},
    {"mirror", "glass", "metal"}, {"telescope", "glass", "sky"}
};

typedef struct {
    const char *name;
    int tile_number;
} Element;

const Element elements[] = {
    {"air", 0}, {"algae", 1}, {"archipelago", 2}, {"ash", 3}, {"atmosphere", 4}, {"atomic bomb", 5}, {"beach", 6}, {"bird", 7},
    {"blade", 8}, {"blender", 9}, {"boiler", 10}, {"brick", 11}, {"bullet", 12}, {"cactus", 13}, {"clay", 14}, {"cloud", 15},
    {"coal", 16}, {"cotton", 17}, {"desert", 18}, {"dew", 19}, {"diamond", 20}, {"dune", 21}, {"dust", 22}, {"earth", 23},
    {"earthquake", 24}, {"electricity", 25}, {"energy", 26}, {"eruption", 27}, {"explosion", 28}, {"fire", 29}, {"fireworks", 30},
    {"flood", 31}, {"flower", 32}, {"fog", 33}, {"garden", 34}, {"geyser", 35}, {"glass", 36}, {"glasses", 37}, {"golem", 38},
    {"granite", 39}, {"grass", 40}, {"grenade", 41}, {"gunpowder", 42}, {"horizon", 43}, {"house", 44}, {"human", 45}, {"hurricane", 46},
    {"isle", 47}, {"ivy", 48}, {"lava", 49}, {"life", 50}, {"light bulb", 51}, {"metal", 52}, {"mirror", 53}, {"moon", 54},
    {"moss", 55}, {"mountain range", 56}, {"mountain", 57}, {"mud", 58}, {"mute", 59}, {"oasis", 60}, {"obsidian", 61}, {"ocean", 62},
    {"plant", 63}, {"pond", 64}, {"pottery", 65}, {"pressure", 66}, {"pyramid", 67}, {"quicksand", 68}, {"rain", 69}, {"ring", 70},
    {"river", 71}, {"rust", 72}, {"salt", 73}, {"sand", 74}, {"sandstone", 75}, {"sandstorm", 76}, {"scissors", 77}, {"scythe", 78},
    {"sea", 79}, {"seaweed", 80}, {"sky", 81}, {"sound", 82}, {"steam", 83}, {"steel", 84}, {"stone", 85}, {"storm", 86},
    {"sun", 87}, {"sunflower", 88}, {"swamp", 89}, {"sword", 90}, {"telescope", 91}, {"tobacco", 92}, {"tsunami", 93}, {"unmute", 94},
    {"volcano", 95}, {"wall", 96}, {"water lily", 97}, {"water", 98}, {"wave", 99}, {"wind", 100}, {"wire", 101}
};

// Screen design
// 128 Alchemy
// Inventory xxx/102
// --------------------------------------------
//   [] Air               |  COMBINE
// > [] Wind              |   ????
//   [] Water             |     +
//   [] Fire              |   ????
//                        |     =
//                        |   ????
// ---------------------------------------------
// Latest: [] air [] wind [] water [] fire
// ---------------------------------------------
// Arrow keys to highlight, space to select,
// backspace to drop, esc to quit.

void game_init(void)
{
    memset(game.inventory,0,sizeof(game.inventory)); // What elements are in the player's inventory.
    game.inventory[0]=0;    // air=0
    game.inventory[1]=98;   // water=98
    game.inventory[2]=23;   // earth=23
    game.inventory[3]=29;   // fire=29
    game.count=4;  // How many elements we've found in the inventory.
    game.old_active=0; // What was active last time
    game.active=0;  // Active inventory item
    game.top=0;    // Inventory item at the top
    game.ingredient_a=0;   // The first ingredient for a combination.
    game.ingredient_b=0;   // The second ingredient for a combination.
}

void game_update(void)
{

}

void game_render(void)
{
    char buffer[128];
    draw_message_xy("128 Alchemy",0,0);
    draw_message_xy("------------------------------------",0,1);
    sprintf(buffer,"Inventory %3d / 102",game.count);
    draw_message_xy(buffer,0,2);
    draw_message_xy("------------------------------------",0,3);
    for(int i=4;i<37;i++) {
        draw_message_xy("|",19,i);
    }
    for(int i=0;i<game.count;i++) {
        uint8_t tile=game.inventory[i];
        draw_message_xy(elements[tile].name,3,i+4);
        draw_tile_xy(elements[tile].tile_number|128,1,i+4);
    }
    draw_tile_xy(' ',0,game.old_active+4);
    draw_tile_xy('>',0,game.active+4);
    draw_message_xy("Combine",20,4);
    draw_message_xy("????            ",20,8);
    draw_message_xy("+",20,10);
    draw_message_xy("????             ",20,12);
    draw_message_xy("=",20,14);
    draw_message_xy("????             ",20,16);
    draw_message_xy("Recent: ",0,30);
    draw_message_xy("------------------------------------",0,27);
    draw_message_xy("Move with arrows, Enter to select",0,28);
    draw_message_xy("Backspace to clear, ESC to quit",0,29);
}

void combine_ingredients()
{
    // TODO
}

void game_handle_input(uint8_t input, bool down)
{
    if(down) {
        if(input==INPUT_UP) {
            if(game.active>0) {
                game.old_active=game.active;
                game.active--;
            }
        } else if(input==INPUT_DOWN) {
            if(game.active<game.count-1) {
                game.old_active=game.active;
                game.active++;
            }
        } else if(input==INPUT_A) {
            game.ingredient_a=game.active;
        } else if(input==INPUT_B) {
            game.ingredient_b=game.active;
        } else if(input==INPUT_SELECT) {
            combine_ingredients();
        }
    }
}
