#ifndef SAVE_H
#define SAVE_H

#include <stdint.h>
#include <stdbool.h>

// Persistent storage for 128 Alchemy: a single autosave slot holding the
// inventory + element count, with a ".bak" copy for corruption recovery.
//
// save_init() picks the save filename (the guest-shell launch parameter when
// given, else the default) and resolves one writable save location by probing
// the current directory, then H:/, then B:/ - the first candidate that can be
// opened for writing wins.  If no candidate is writable, save_possible() is
// false and the game shows an on-screen "saving is impossible" warning.
//
// save_load() restores a previous session (primary save, falling back to the
// .bak copy) and save_save() persists the inventory, rotating the existing
// save into the .bak file first.

/// Resolve the save filename and a writable location. Call once at boot,
/// before save_load()/save_save(). `param` is the launch parameter string
/// (argv[0]) or NULL when the program was started without one.
void save_init(const char *param);

/// Restore the inventory from the save file (primary, then .bak). Returns
/// true when a valid save was loaded; `inventory`/`count` are filled in.
/// Returns false (inventory/count untouched) when there is no usable save.
bool save_load(uint8_t *inventory, uint8_t *count);

/// Persist `count` element ids from `inventory`, backing the previous save up
/// to the .bak file first. Returns true when the save was written.
bool save_save(const uint8_t *inventory, uint8_t count);

/// True when a writable save location was resolved at boot.
bool save_possible(void);

#endif
