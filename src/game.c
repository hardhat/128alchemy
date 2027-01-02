#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "main.h"
#include "game.h"
#include "save.h"
#include "sound.h"

// Sentinel value meaning "no element" (no ingredient selected, no result).
#define NO_ELEMENT 0xFF

// Inventory scroll window: tilemap rows 4-26 (row 27 is the separator).
// game.top is the first visible inventory index; game_handle_input keeps
// the highlighted item inside the window.
#define INVENTORY_WINDOW 23

struct Game {
    uint8_t inventory[256]; // What elements are in the player's inventory.
    uint8_t count;  // How many elements we've found in the inventory.
    uint8_t old_active; // Which item was active last time
    uint8_t active; // Which item is active
    uint8_t top;    // Which item is top of inventory
    uint8_t ingredient_a;   // The first ingredient for a combination.
    uint8_t ingredient_b;   // The second ingredient for a combination.
    uint8_t last_result;    // Element index of the latest combine result, or NO_ELEMENT.
    bool combine_failed;    // True if the latest combine attempt matched no recipe.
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
    {"cotton", "cloud", "plant"}, {"grass", "earth", "plant"}, {"tobacco", "fire", "plant"}, {"seaweed", "sea", "plant"},
    {"garden", "plant", "plant"}, {"moss", "plant", "stone"}, {"coal", "plant", "pressure"}, {"ash", "energy", "volcano"},
    {"eruption", "fire", "volcano"}, {"hurricane", "energy", "wind"}, {"rust", "air", "metal"},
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
    {"mirror", "glass", "metal"}, {"telescope", "glass", "sky"},
    {"mute", "sound", "wall"}, {"unmute", "sound", "electricity"}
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
    // A valid save from a previous session replaces the fresh seed; on any
    // problem (no save location, no/corrupt save file) the seed stands.
    save_load(game.inventory, &game.count);
    game.old_active=0; // What was active last time
    game.active=0;  // Active inventory item
    game.top=0;    // Inventory item at the top
    game.ingredient_a=NO_ELEMENT;   // No ingredient selected yet.
    game.ingredient_b=NO_ELEMENT;   // No ingredient selected yet.
    game.last_result=NO_ELEMENT;    // No combine result yet.
    game.combine_failed=false;      // No failed combine yet.
}

// Final persist of this session (called from main's exit path).  Discovery
// saves already covered every change; this also rotates the previous save
// into .bak one last time.
void game_save(void)
{
    save_save(game.inventory, game.count);
}

void game_update(void)
{

}

// Draw a name padded with spaces to 16 characters so old text gets erased.
static void draw_name_field(const char *name, uint8_t x, uint8_t y)
{
    char buffer[17];
    uint8_t len=strlen(name);
    if(len>16) len=16;
    memcpy(buffer,name,len);
    memset(buffer+len,' ',16-len);
    buffer[16]='\0';
    draw_message_xy((const uint8_t *)buffer,x,y);
}

// Draw one help line padded to 38 characters so a shorter line erases
// the stale text (the help content switches with the input device).
static void draw_help_line(const char *text, uint8_t y)
{
    char buffer[40];
    uint8_t len=strlen(text);
    if(len>38) len=38;
    memcpy(buffer,text,len);
    memset(buffer+len,' ',38-len);
    buffer[38]='\0';
    draw_message_xy((const uint8_t *)buffer,0,y);
}

void game_render(void)
{
    char buffer[128];
    draw_message_xy("128 Alchemy",0,0);
    draw_message_xy("------------------------------------",0,1);
    sprintf(buffer,"Inventory %3d / 102",game.count);
    draw_message_xy(buffer,0,2);
    draw_message_xy("------------------------------------",0,3);
    // Panel separator column: the inventory window only (rows 4-26,
    // INVENTORY_WINDOW=23).  Row 27 is the horizontal separator and
    // rows 28-30 carry the help/victory banner - drawing "|" there
    // would leave a mid-frame artifact: the display samples VRAM live
    // while game_render writes it, and the banner (drawn later) has to
    // redraw over the pipe, so x=19 on those rows flickers between
    // "|" and the banner character (seen during the victory song).
    // Rows 31+ are off the 30-row display anyway.
    for(int i=4;i<27;i++) {
        draw_message_xy("|",19,i);
    }
    // Scroll window: only the INVENTORY_WINDOW items starting at game.top
    // are drawn, at window-relative rows.
    for(uint8_t i=game.top; i<game.count && i<game.top+INVENTORY_WINDOW; i++) {
        uint8_t row=i-game.top;
        uint8_t tile=game.inventory[i];
        // Padded to 16 chars (x=3..18, up to the x=19 separator) so a longer
        // name that passed through this row while scrolling is fully erased -
        // otherwise "air" over "water" renders as "airer".
        draw_name_field(elements[tile].name,3,row+4);
        draw_tile_xy(elements[tile].tile_number|128,1,row+4);
    }
    // Highlight markers are window-relative too. Both are always inside the
    // window: game_handle_input adjusts game.top on every move, and
    // old_active is adjacent to active, so the invariant
    // top <= old_active,active < top+INVENTORY_WINDOW holds.
    draw_tile_xy(' ',0,game.old_active-game.top+4);
    draw_tile_xy('>',0,game.active-game.top+4);
    draw_message_xy("Combine",20,4);
    // Ingredient A slot
    if(game.ingredient_a!=NO_ELEMENT) {
        uint8_t tile=game.inventory[game.ingredient_a];
        draw_tile_xy(elements[tile].tile_number|128,20,8);
        draw_tile_xy(' ',21,8); // Erase stale placeholder character.
        draw_name_field(elements[tile].name,22,8);
    } else {
        draw_name_field("????",20,8);
    }
    draw_message_xy("+",20,10);
    // Ingredient B slot
    if(game.ingredient_b!=NO_ELEMENT) {
        uint8_t tile=game.inventory[game.ingredient_b];
        draw_tile_xy(elements[tile].tile_number|128,20,12);
        draw_tile_xy(' ',21,12); // Erase stale placeholder character.
        draw_name_field(elements[tile].name,22,12);
    } else {
        draw_name_field("????",20,12);
    }
    draw_message_xy("=",20,14);
    // Result slot
    if(game.last_result!=NO_ELEMENT) {
        draw_tile_xy(elements[game.last_result].tile_number|128,20,16);
        draw_tile_xy(' ',21,16); // Erase stale placeholder character.
        draw_name_field(elements[game.last_result].name,22,16);
    } else if(game.combine_failed) {
        draw_tile_xy(' ',20,16); // Clear icon column and placeholder.
        draw_tile_xy(' ',21,16);
        draw_name_field("no recipe",22,16);
    } else {
        draw_name_field("????",20,16);
    }
    draw_message_xy("------------------------------------",0,27);
    // Win state: every element discovered. Derived from count, not a flag -
    // the owned-check in combine_ingredients() guarantees no duplicates, so
    // count==102 means all 102 elements are in the inventory. The banner
    // replaces the help lines; play continues (re-combining owned pairs is
    // idempotent) until the player quits.
    if(game.count>=102) {
        draw_help_line("All 102 elements discovered - YOU WIN!",28);
        draw_help_line("Keep combining, or ESC/Select to quit.",29);
        draw_help_line("",30);
    } else if(input_device==DEVICE_CONTROLLER) {
        draw_help_line("Pad: dpad, A/B pick, Start combine",28);
        draw_help_line("ESC or Select quits",29);
        draw_help_line("",30);
    } else if(input_device==DEVICE_KEYBOARD) {
        draw_help_line("Keys: arrows, V/B pick, ' combine",28);
        draw_help_line("ESC or Select quits",29);
        draw_help_line("",30);
    } else {
        draw_help_line("Pad: dpad, A/B pick, Start combine",28);
        draw_help_line("Keys: arrows, V/B pick, ' combine",29);
        draw_help_line("ESC or Select quits",30);
    }
    // Save-unavailable warning.  Not row 31: the tilemap is 80x40 tiles
    // but the 480px display only fits 30 rows of 16px, so rows 30+ are
    // off-screen.  Every visible row is taken (header 0-3, inventory
    // 4-26, separator 27, help 28-29), so the warning reuses the row 27
    // separator dashes - drawn above, overwritten here when saving is
    // impossible.  With a writable location the dashes stand, pixel-
    // identical to before the feature.  save_ready is set once at boot
    // and never changes, so there is nothing to erase.
    if(!save_possible()) {
        draw_help_line("Save unavailable - no writable drive",27);
    }
}

void combine_ingredients()
{
    // Nothing to do unless both ingredients are selected - and nothing
    // to play either: the empty slots already say "nothing selected",
    // so a sound would imply something happened.
    if(game.ingredient_a==NO_ELEMENT || game.ingredient_b==NO_ELEMENT) {
        return;
    }

    const char *name_a=elements[game.inventory[game.ingredient_a]].name;
    const char *name_b=elements[game.inventory[game.ingredient_b]].name;

    // Look for a recipe that matches this pair in either order.
    // If several recipes match, the first one in the table wins.
    for(uint16_t i=0;i<sizeof(recipes)/sizeof(recipes[0]);i++) {
        bool match=(strcmp(recipes[i].element1,name_a)==0 && strcmp(recipes[i].element2,name_b)==0)
                || (strcmp(recipes[i].element1,name_b)==0 && strcmp(recipes[i].element2,name_a)==0);
        if(match) {
            // Find the element index of the result.
            uint16_t result=NO_ELEMENT;
            for(uint16_t j=0;j<sizeof(elements)/sizeof(elements[0]);j++) {
                if(strcmp(elements[j].name,recipes[i].result)==0) {
                    result=j;
                    break;
                }
            }
            // Add the result to the inventory if we don't already own it.
            bool owned=false;
            for(uint8_t j=0;j<game.count;j++) {
                if(game.inventory[j]==result) {
                    owned=true;
                    break;
                }
            }
            if(result!=NO_ELEMENT && !owned) {
                game.inventory[game.count]=result;
                game.count++;
                // Autosave on every discovery: a crash loses at most this
                // one combine.  No-op (and unlogged) when no save location
                // was resolved at boot - the on-screen warning covers that.
                save_save(game.inventory, game.count);
                // Sound: the fanfare is for NEW discoveries only - and
                // the 102nd element is the win, so that one plays the
                // victory song instead (uninterruptible; the lock lives
                // in sound.c, so later combines can't cut it off).
                if(game.count>=102) {
                    sound_play(SOUND_VICTORY);
                } else {
                    sound_play(SOUND_RECIPE_SUCCESS);
                }
            } else if(owned) {
                // Recipe matched but the result is already owned: a very
                // short chirp, not the fanfare - most late-game combines
                // land here, so the fanfare stays meaningful.  (While the
                // victory song plays, this chirp is swallowed by the lock.)
                sound_play(SOUND_KNOWN_RECIPE);
            }
            game.last_result=result;
            game.combine_failed=false;
            debug_logf("Combine: %s + %s = %s",name_a,name_b,recipes[i].result);
            return;
        }
    }

    // No recipe for this pair.
    game.last_result=NO_ELEMENT;
    game.combine_failed=true;
    sound_play(SOUND_RECIPE_FAIL);   // Descending buzz with the "no recipe" text.
    debug_logf("Combine: %s + %s = no recipe",name_a,name_b);
}

void game_handle_input(uint8_t input, bool down)
{
    if(down) {
        if(input==INPUT_UP) {
            if(game.active>0) {
                game.old_active=game.active;
                game.active--;
                // Scroll the window up if the highlight left it.
                if(game.active<game.top) game.top=game.active;
                // Blip only when the highlight actually moved: at the top
                // boundary the press is a no-op and stays silent.
                sound_play(SOUND_MOVE_CURSOR);
            }
        } else if(input==INPUT_DOWN) {
            if(game.active<game.count-1) {
                game.old_active=game.active;
                game.active++;
                // Scroll the window down if the highlight left it.
                if(game.active>=game.top+INVENTORY_WINDOW) game.top=game.active-(INVENTORY_WINDOW-1);
                sound_play(SOUND_MOVE_CURSOR); // Silent at the bottom boundary.
            }
        } else if(input==INPUT_A) {
            game.ingredient_a=game.active;
            game.last_result=NO_ELEMENT; // Fresh attempt: clear the old result.
            game.combine_failed=false;
            sound_play(SOUND_SLOT_A);    // Clack: ingredient into slot A.
        } else if(input==INPUT_B) {
            game.ingredient_b=game.active;
            game.last_result=NO_ELEMENT; // Fresh attempt: clear the old result.
            game.combine_failed=false;
            sound_play(SOUND_SLOT_B);    // Clack: ingredient into slot B.
        } else if(input==INPUT_SELECT) {
            // Combine: the outcome inside picks the sound (fanfare /
            // chirp / buzz / victory); an empty-slot no-op stays silent.
            combine_ingredients();
        }
    }
}
