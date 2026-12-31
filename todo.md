# 128 Alchemy — TODO

Outstanding items from the 2026-12-31 progress review (zeal-headless 2.0.0-rc2).
Verified working: boot, graphics init, UI render, keyboard input, ESC quit,
game_init state, recipe/element tables (100/102 elements reachable).

## Core gameplay (biggest gap)

- [ ] Implement `combine_ingredients()` (src/game.c:139 — currently empty TODO)
  - [ ] Order-insensitive lookup of (`ingredient_a`, `ingredient_b`) in `recipes[]`
  - [ ] On match: add result to inventory if not already present, increment `count`, redraw
  - [ ] On no match: show "no recipe" feedback
  - [ ] Decide deterministic policy for pairs that match more than one recipe
        (see Recipe data below)
  - [ ] Decide when pending ingredients clear (after a combine attempt? on
        highlight move? on ESC?)
- [ ] Show the two selected ingredients in the Combine panel (currently static
      `????`): name + icon for `ingredient_a` and `ingredient_b`
- [ ] Show the combine result (name + icon) or failure message in the `=` slot
- [ ] The "Recent:" line (game.c:133) is drawn but never populated — wire it up
      or remove it

## Recipe data

- [ ] Make every ingredient pair produce at most one result (unique paths):
  - [ ] Exact duplicate: `air + steam -> cloud` appears twice (game.c:27 and
        game.c:36) — delete one
  - [ ] `ocean + plant` yields both *algae* (game.c:33) and *seaweed*
        (game.c:34) — candidates for a unique seaweed path: `sea + plant`,
        `ocean + grass`, or `swamp + ocean`
  - [ ] `energy + volcano` yields both *ash* (game.c:35) and *eruption*
        (game.c:36) — candidates: eruption = `fire + volcano` (fire exists),
        ash = `energy + volcano`; or rewire the other way
- [ ] mute / unmute (elements 59 and 94): currently unreachable — no recipe
      produces them. Investigate what could lead to them, e.g.:
  - `sound` already exists (`air + wave`, tile 82) — mute candidates:
    `sound + wall`, `sound + earth`, `sound + stone` (something that blocks
    or absorbs sound)
  - unmute candidates: `sound + electricity` (speaker), `sound + glass`,
    `metal + sound`
  - or tie them to zvb_sound hardware behavior (the game already links
    zvb_sound and calls `zvb_sound_reset()` on exit)
  - or drop both and target 100 items — then update the hard-coded `/ 102`
    in `game_render` (or compute it from `elements[]` size)

## UI

- [ ] Inventory scrolling: `game.top` is declared but never used; all `count`
      items draw at row `i+4`, so past ~23 items the list overruns the
      row-27 separator and the Recent/help area — implement a 23-row
      scrolling window
- [ ] Reconcile input mapping with the on-screen help text:
  - Help says "Enter to select" — Enter maps to `INPUT_START`, handled nowhere
  - Help says "Backspace to clear" — Backspace maps to `INPUT_B` (selects as
    second ingredient), never clears
  - The actual combine trigger is `'` / Right Shift (`INPUT_SELECT`),
    undocumented
  - Decide: remap keys (Enter = select, Backspace = clear) or update the help
    text; `INPUT_X` / `INPUT_Y` / `INPUT_L` / `INPUT_R` are mapped but unused
- [ ] `game_update()` is empty — add per-frame state (animation, timers) only
      if the game needs it

## Code health

- [ ] `draw_map()` bug: `offset += y` should be `offset += width`
      (currently unused — fix or remove)
- [ ] Remove unused font headers `src/Raven.h` and `src/Night in Tokyo.h`
      (the Raven include is already commented out in main.c:28)
- [ ] Sprite infrastructure (`sprites[]`, `add_sprite`, `render_sprites`) is
      unused — the game renders everything via the tilemap; decide whether
      element icons move to sprites or remove the dead code
- [ ] Typo: "Initalized." (src/main.c:97)
- [ ] `debug_logf` uses a 256-byte stack buffer with `vsprintf` — fine on Z80,
      but keep format strings short

## Testing

- [ ] Add a headless smoke-test script (zeal-headless --console): boot,
      `run 8000000` first (graphics init takes ~6.5M T-states; key events
      injected before the game's input loop is ready are dropped),
      press/release keys, `rb` checks on the `game` struct, ESC to quit

### Notes for future test sessions

- `game` struct (virtual addresses, from the link map): inventory @ `0xA2B6`
  (256 bytes), then `count` / `old_active` / `active` / `top` /
  `ingredient_a` / `ingredient_b` @ `0xA3B6`
- Headless `mmu` output is misleading; the real map (GUI memory panel):
  virtual `0x4000` -> physical `0x80000` (ram_dev)
- In the headless console `rb` reads virtual addresses (matches the link map)
  while `u` disassembled physical — cross-check with the GUI debugger when
  probing state
- Run `zeal-headless` from a scratch directory with absolute paths; redirect
  output to a file (piping through PowerShell truncates and can report a
  bogus exit code)
