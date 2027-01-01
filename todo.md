# 128 Alchemy — TODO

Outstanding items from the 2026-12-31 progress review (zeal-headless 2.0.0-rc2).
Verified working: boot, graphics init, UI render, keyboard input, ESC quit,
game_init state, recipe/element tables (100/102 elements reachable).
Game controller (SNES pad, user port) added 2026-12-31: poll path verified
headless (stable idle reads, no phantom edges); button presses need real
hardware — the headless frontend detaches port 1 and has no pad injection.

## Core gameplay (biggest gap) — DONE 2026-12-31

- [x] Implement `combine_ingredients()` (src/game.c)
  - [x] Order-insensitive lookup of (`ingredient_a`, `ingredient_b`) in `recipes[]`
  - [x] On match: add result to inventory if not already present, increment `count`, redraw
  - [x] On no match: show "no recipe" feedback (`combine_failed` flag + cleared icon column)
  - [x] Deterministic policy for multi-match pairs: **first recipe in the table wins**
        (data rewiring for unique paths tracked under Recipe data below)
  - [x] Clearing policy: ingredients **retain** after an attempt (so the tried pair
        stays visible); `last_result`/`combine_failed` reset on the next V/B selection
  - [x] `NO_ELEMENT` (0xFF) sentinel for "nothing selected" — `game_init` seeds
        `ingredient_a/b` and `last_result` with it (old default 0 meant air+air at boot)
- [x] Show the two selected ingredients in the Combine panel: icon (`tile|128`) +
      16-char padded name (`draw_name_field`), with a blank tile at x=21 erasing
      the stale `?` placeholder character
- [x] Show the combine result (icon + name) or "no recipe" in the `=` slot
- [x] The "Recent:" line was **removed** — after implementation it would just
      duplicate the result slot
- Verified headless (see tests/combine_headless.txt): water+fire=steam adds steam
  (count 4->5, inventory[4]=0x53); water+steam shows "no recipe" (last_result=0xFF,
  combine_failed=1); initial-state sentinels confirmed; both paths log via debug_logf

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
- [x] Reconcile input mapping with the on-screen help text — DONE 2026-12-31
  via controller support + adaptive help (chose the help-text direction;
  remapping keys risked the scancode-drop flakiness):
  - Game controller is now the primary input: `src/pad.asm` / `src/pad.h`
    (ported from karatefight, polled SNES pad on user-port PIO 0xd0/0xd2),
    `poll_controller()` + `map_controller[]` in main.c merge pad edges over
    the keyboard each tick. Mapping: d-pad move, A/B pick ingredients,
    Start combine, Select quits (Y/X/L/R unused).
  - Help text follows the last-observed device (`input_device` in main.h):
    both control sets at boot, keyboard or pad lines after that device is
    seen; `draw_help_line()` pads to 38 chars so stale text is erased.
    The old mismatches ("Enter to select", "Backspace to clear") are gone —
    help now names the real keys (V/B pick, `'` combine, ESC/Select quit).
  - Verified headless: tests/combine_headless.txt (keyboard path unaffected,
    pad idle stable) + tests/help_headless.txt (boot vs keyboard switch via
    `frame` CRC32). Pad presses themselves: real hardware only.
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

- [x] Add a headless test script: `tests/combine_headless.txt` (zeal-headless
      --console). Covers boot, `run 8000000` first (graphics init takes
      ~6.5M T-states; earlier key events are dropped), state seeding via `wb`,
      `expect mem` checks instead of eyeballed `rb`, screenshots. ESC-to-quit
      was verified manually in an earlier session but isn't scripted.
- [x] Add `tests/help_headless.txt` (2026-12-31): adaptive-help check using
      `frame` (waits for a completed scanout, prints frame CRC32 — exact and
      immune to mid-render captures). Boot CRC != post-keypress CRC proves
      the device switch; two captures in the same state prove stability.
- [ ] Optional: extend the script with a full keyboard-driven session
      (arrows/V/B) once the ISR scancode-drop flakiness below is worked around

### Notes for future test sessions

- `game` struct (virtual addresses, from the link map — **re-derive after any
  rebuild that shifts BSS**: `Select-String -Path bin\128alch.map -Pattern '_game'`):
  inventory[256] @ `0xA52D`, then `count` @ `0xA62D`, `old_active` `0xA62E`,
  `active` `0xA62F`, `top` `0xA630`, `ingredient_a` `0xA631`,
  `ingredient_b` `0xA632`, `last_result` `0xA633`, `combine_failed` `0xA634`
  (shifted +0x1A0 on 2026-12-31: pad/input_device BSS added before `_game`).
  Also: `input_device` @ `0xA080`, `pad1` @ `0xA636`, `pad2` @ `0xA638`.
- `expect mem` / `wb` byte arguments must start with a digit and use `0x` for
  hex: bare `53` parses as decimal 53 (0x35), and `1d`/`ff` are rejected
  ("Invalid byte") which silently aborts the whole check. A trailing `#`
  comment on a command line is parsed as a byte too ("Invalid byte: #") and
  aborts the check — keep comments on their own lines. A passing `expect mem`
  prints nothing; only a mismatch prints "Memory 0x....: expected/got".
- Keyboard scancodes are **not reliably delivered**: the Zeal OS keyboard ISR
  occasionally misses a PS2 scancode edge (the device transmits each byte once,
  no retransmit), and a missed `0xF0` BREAK makes the driver treat the
  following scancode as a fresh press. Seed state with `wb` where possible and
  send the one needed keypress three times (combine is idempotent, so dropped
  or duplicated scancodes can't corrupt verified state)
- `screenshot` can catch a mid-render frame: `game_render` draws the x=19
  separator (rows 4-36) before the row 28-29 help text, so a partial frame
  shows `|` overwriting the `n` of "Enter". Verify state with `expect`, not a
  single screenshot
- Headless `mmu` output is misleading; the real map (GUI memory panel):
  virtual `0x4000` -> physical `0x80000` (ram_dev)
- In the headless console `rb` reads virtual addresses (matches the link map)
  while `u` disassembled physical — cross-check with the GUI debugger when
  probing state
- Run `zeal-headless` from a scratch directory with absolute paths; redirect
  output to a file (piping through PowerShell truncates and can report a
  bogus exit code)
