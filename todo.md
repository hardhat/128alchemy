# 128 Alchemy — TODO

Outstanding items from the 2026-12-31 progress review (zeal-headless 2.0.0-rc2).
Verified working: boot, graphics init, UI render, keyboard input, ESC quit,
game_init state, recipe/element tables (102/102 elements reachable, 98
recipes, zero duplicate pairs — see Recipe data below), win state
(count>=102 shows the banner — see Win state below).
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

## Recipe data — DONE 2026-12-31 (102/102 reachable)

- [x] Every ingredient pair now produces at most one result (unique paths).
      Verified with an analysis script over src/game.c: 98 recipes, zero
      duplicate pairs, all 102 elements reachable.
  - [x] Exact duplicate `air + steam -> cloud` (was listed twice): one
        deleted; first-match-wins resolution unchanged.
  - [x] seaweed rewire: `sea + plant -> seaweed` (new unique path);
        `ocean + plant` keeps producing *algae* (the old pair, now unshared).
  - [x] eruption rewire: `fire + volcano -> eruption`;
        `energy + volcano` keeps producing *ash*.
  - [x] mute / unmute now reachable: `sound + wall -> mute`,
        `sound + electricity -> unmute`. Nothing was dropped, so the
        hard-coded `/ 102` in game_render stays correct.
- Verified end-to-end headless (tests/recipes_headless.txt): all seven results
  (seaweed, eruption, mute, unmute, cloud, algae, ash) combine in attempt
  order, count 13 -> 20, inventory[13..19] = 50 1b 3b 5e 0f 01 03, each
  result added exactly once.

## Win state — DONE 2026-12-31

- [x] The game has an ending: at `game.count>=102` `game_render()` swaps the
      help lines (rows 28-30) for a win banner ("All 102 elements discovered -
      YOU WIN!" / "Keep combining, or ESC/Select to quit.").
  - Derived from count, not a flag: the owned-check in combine_ingredients()
    guarantees no duplicates, so count==102 means every element is discovered.
    No new Game field, no game_init change, nothing to drift; sticky (count
    never decreases) and play continues after the win (re-combining owned
    pairs is idempotent).
  - Both banner lines are exactly 38 chars = draw_help_line's cap.
  - game_update() stays empty: the win needs no per-frame state.
- Verified headless (tests/win_headless.txt): inventory seeded with all 101
  elements except wire(101); electricity+metal combined through the real
  path (20-press storm), count 101->102, wire lands in inventory[101],
  last_result=wire, and the pre/post frame CRCs differ. 5/5 green.

## Save feature — DONE 2027-01-01

- [x] Single-slot autosave with corruption fallback (src/save.c / save.h):
  - File format v1: magic `"128A"` (4B) + version byte + count byte +
    element ids + 16-bit little-endian checksum over all preceding bytes
    (max 110 bytes).  Version byte matters because element ids are
    positional — a version mismatch means the inventory can't be
    interpreted, so it's rejected instead of loaded.
  - Location chain resolved once at boot: current directory -> `H:/` ->
    `B:/` — first candidate that opens for writing wins (no drive-
    enumeration API, so probe by `open(O_WRONLY|O_CREAT)`; an empty
    probe file loads as "no save", harmless).  Nothing writable ->
    `save_possible()` false, saving disabled, on-screen warning shown.
  - Filename: launch parameter (guest shell `128alch winsave` ->
    `winsave`) when 1..11 chars, else default `128alch.sav`.  11 chars
    because ZealFS caps names at 15 usable chars and the `.bak` suffix
    (4 incl. dot) must fit — the default is exactly 11.  Rejected
    params: UART log + default (raw param not echoed: unbounded command
    line vs debug_logf's 256-byte vsprintf buffer).
  - Hooks: `save_load` in `game_init()` after the seed (valid save
    replaces it, any problem keeps the seed); `save_save` right after
    `game.count++` in `combine_ingredients()` (crash loses at most the
    one discovery in progress); `game_save()` on main's exit path.
  - `.bak` rotation: read-old -> write-bak -> write-new (the VFS has
    no rename); the primary is only truncated after the backup is
    safely written.  Load validates fully (magic, version, count<=102,
    every id <102, checksum) into a staging buffer before committing:
    corrupt/wrong-version primary -> `.bak` -> fresh start.  A failed
    load never rewrites or destroys either file.
  - Page rule: the kernel rejects VFS buffers crossing a 16KB virtual
    page boundary, so all transfers go through safe_read/safe_write,
    which split at boundaries.  Verified in the link map after every
    rebuild: staging/save_name/save_path/probe_path all sit in page 2
    (0xB0xx), inside `_DATA`.
- [x] On-screen warning when saving is impossible:
  "Save unavailable - no writable drive" (36 chars).  **Row 27**, not
  row 31: the tilemap is 80x40 tiles but the 480px display only fits
  30 rows of 16px, so rows 30+ are off-screen — verified by pixel-
  profiling screenshots.  Every visible row is taken (header 0-3,
  inventory 4-26, separator 27, help 28-29), so the warning reuses
  the row-27 separator dashes (drawn first, overwritten when saving
  is impossible).  With a writable location the dashes stand,
  pixel-identical to before the feature — verified by comparing the
  row-27 band of a no-drive frame (black text, 303 dark px) against
  an H:-mounted frame (amber dashes, same as rows 1/3).
- Verified headless: `make test` 6/6 (the battery ROM has no guest
  HostFS, so every test runs the warning path) and `make test-save`
  3/3 (new driver tools/run_save_test.py + tests/save_phase{1,2,3}.txt,
  HostFS ROM default.img, one H: tree shared by three emulator runs):
  fresh boot -> discover pressure -> 5-element save + no .bak; reload
  -> discover steam -> 6-element primary + 5-element .bak; corrupt the
  primary on the host -> guest loads the .bak (count=5 in-game proof)
  and neither file is rewritten.  Host-side checks validate magic,
  version, size, ids and checksum of both files.
- Limitations (by design, covered by tests/manual_save_tests.md):
  - headless `--uprog` boots argc=0; the CLI filename override was
    manual-only until 2027-01-01, when a zshell `autoexec.zs` proved it
    drivable non-interactively (see tests/manual_save_tests.md,
    "Driving the CLI cases through zshell autoexec").
  - the console `quit` command exits the emulator without running the
    guest exit path.  The exit-path `game_save()` is only a final
    safety net — the discovery save (after every successful recipe) is
    the primary persistence, so nothing is lost even if the exit path
    is never exercised.  Interactive ESC exits do run it (`Quitting.`
    -> `game_save()` -> exit).

## Sound effects — 2027-01-02

Port `moviehangman/src/sound.[ch]` (song-table player on the VideoBoard
sound peripheral: monophonic VOICE0, const Note/Song tables advanced by
`sound_update()` with per-frame wall time in ms).  Durations agreed with
the user 2027-01-02, plus the decisions: known-recipe re-combines get a
very short chirp (not silence, not the fanfare), the victory song is
uninterruptible and triggers only on the combine that discovers element
102, and no-ops (empty-slot combine, boundary moves, quit, boot) stay
silent.

- [x] `src/sound.h` / `src/sound.c` — DONE 2027-01-02: moviehangman's
      note/song player ported as-is (Note/Song structs, monophonic
      VOICE0, latest-sound-wins), plus the victory lock.  Sound IDs 1-7
      index `songs[]` (slot 0 unused placeholder).  Waveforms per plan:
      move=triangle, slots/known/victory=square 50% duty,
      discover/fail=sawtooth.
  - [x] Highlight move: **0.25 s** fading blip — FADE_NOTE(C5),
        4x64 ms = 256 ms (checker target 250, 10% tolerance).
  - [x] Ingredient into slot A / slot B: **0.25 s** clack each — slot A
        E5->G5, slot B G5->C6 (2x125 ms = 250 ms), two notes per slot,
        50% duty square.
  - [x] Recipe success, NEW element: **2 s** fanfare — five rising
        brass calls (sawtooth), each 64+16+64+16+64+16+128+32 =
        400 ms exactly (2000 ms total).  First draft's bursts were
        464 ms each (2320 ms) — check_songs.py caught it, rescaled.
  - [x] Recipe success, result already owned: **150 ms** quiet chirp
        (A5@VOL_75 + E5@VOL_50, 50% duty square).
  - [x] Recipe failure: **0.5 s** descending buzz (A4->F4->D4,
        150+150+200 = 500 ms exactly, sawtooth).
  - [x] Victory: **~29.6 s** song (fanfare, theme, sequenced-up-a-third,
        answer phrase, theme extended, finale), 120 entries <= 255
        (Song.length is uint8_t), 29550 ms vs 30 s target.  Uninterruptible:
        `snd_locked` flag, sound_play() returns early while set; lock
        clears in sound_silence() when the song ends.  Triggered only
        from combine_ingredients' new-discovery path when
        `game.count>=102` — save-load at boot never plays it, and every
        post-victory combine hits the owned/fail paths the lock swallows.
- [x] Silent by design (verified in the code paths): combine with an
      empty slot returns before any sound_play (comment added at the
      guard); boundary moves skip the blip (it's inside the
      `active>0` / `active<count-1` branches); quit resets hardware in
      the exit path; boot has no title screen.
- [x] Wire-up: `sound_init()` after `pad_init()` in main.c; the
      gettime/settime frame-delta pattern (moviehangman's, `if
      (elapsed==0) elapsed=16;`) feeds `sound_update(elapsed)` between
      `process_input()` and `game_update()`; `sound_term()` (silence +
      VOL_0) before the exit-path `zvb_sound_reset()`.  game.c hooks:
      move/slot sounds in `game_handle_input`, fanfare/chirp/buzz/
      victory in `combine_ingredients`.
- [x] Makefile: `obj/sound.rel` added to OBJ (line 4), dependency line
      `obj/sound.rel: src/sound.c src/sound.h`, and `src/sound.h`
      added to the obj/game.rel / obj/main.rel dep lines.
- [x] Victory-sound test kit: `tools/make_win_save.py` generates a
      101-element save missing one element (default wire, id 101 -
      `electricity + metal`, the final recipe) in the exact save.c v1
      format, mirroring save_valid(); `tools/verify_win_save.py` proves
      it end-to-end headless (save loads -> count 101, 20-press storm
      combine -> count 102 + wire in inventory[101] + "Combine:" log
      line, discovery autosave -> 102-element H: save + pre-win .bak).
      2027-01-02: PASS.  Listening to the anthem needs real hardware
      or an audio-capable emulator: copy ./winsave to H:/ (or the game
      directory), `128alch winsave`, combine the two rows the generator
      printed (26 / 53 for wire).
- [x] Rendering fix found while testing the anthem: the panel separator
      loop drew "|" at x=19 for rows 4-36, but the inventory window is
      only rows 4-26 (INVENTORY_WINDOW=23) and the display is 30 rows -
      rows 28-30 (help/victory banner) and 31+ (off-screen) should never
      get the pipe.  The tilemap is written to live VRAM (no double
      buffer, zvb_gfx core.c), and the banner is drawn AFTER the
      separator, so x=19 on rows 28-30 was written twice per frame
      ("|" then the banner char); game_render overruns the blank window,
      so the display sometimes sampled the "|" mid-frame -> the banner
      flickered between "di|covered" and "discovered" during the song.
      Fixed: separator loop now `i<27` (rows 4-26 only).  6/6 tests
      still green (win frame CRCs unchanged - off-screen rows and the
      final row-28/29 values are identical).
- [x] Verify: DONE 2027-01-02: `python tools/check_songs.py` — all 7
      songs check out (entries <=255, durations on spec: 256/250/250/
      2000/150/500/29550 ms, songs[] order matches sound.h IDs).
      `wsl zde make` builds clean (sound.rel compiled and linked into
      bin/128alch.bin).  Headless battery run on Windows (the podman
      container has no zeal-headless.exe): 6/6 PASS including `win`,
      which drives the count-102 combine through the victory-sound
      path; save battery 3/3 PASS (exercises the discovery->save hook).

## UI

- [x] Inventory scrolling — DONE 2026-12-31: `INVENTORY_WINDOW` (23 rows,
      tilemap rows 4-26, row 27 stays the separator) in game.c.
      `game_handle_input` scrolls `game.top` when the highlight leaves the
      window (up: `top=active`; down: `top=active-22`); `game_render` draws
      only items `[top, top+23)` at window-relative rows and both highlight
      markers relative to `top` (invariant `top <= old_active,active <
      top+23` holds because every move adjusts `top`). Verified headless in
      tests/scroll_headless.txt: 30 seeded items, DOWN storm clamps at
      active=29/top=7, UP storm returns to active=0/top=0 (exact `rb` dumps
      in the log).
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
- [ ] `game_update()` is empty — the next work (sprites) will add per-frame
      state (animation, timers) here; keep the hook (decided 2027-01-01)

## Code health

- [x] `draw_map()` removed (2027-01-01): dead code — no callers, not
      declared in main.h; removed rather than fixing `offset += y`
- [x] Removed unused font headers `src/Raven.h` and `src/Night in Tokyo.h`
      (2027-01-01, `git rm`; the Raven include was already commented out)
- [ ] Sprite infrastructure (`sprites[]`, `add_sprite`, `render_sprites`) —
      KEEP (decided 2027-01-01): the next work uses sprites.  Today
      `add_sprite()` has no callers and everything renders via the
      tilemap (`render_sprites()` runs on the boot clear and the exit
      path, always on an empty array); element icons move to sprites as
      part of that work.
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
- [x] Add `tests/scroll_headless.txt` (2026-12-31): scrolling-window check.
      Seeds 30 items, then DOWN/UP press storms (80 presses each — overshoot
      absorbs the ~70% scancode delivery, see notes) and verifies the clamped
      end states via `rb` dumps + `expect mem` on count/old_active/active/top
      (bottom clamp: active=29, top=7; top clamp: active=0, top=0).
- [x] Extend the scripts with the remaining keyboard paths — arrows now
      covered by tests/scroll_headless.txt (movement storms), V/B/' by
      tests/combine_headless.txt; the scancode-drop flakiness is worked
      around with overshoot storms (see notes below), not fixed
- [x] Add `tests/recipes_headless.txt` (2026-12-31): recipe-rewire regression
      cover. Seeds 13 elements via `wb`, then per combo seeds
      ingredient_a/b and fires a 20-press APOSTROPHE storm (500k T-states
      between presses + a drain run), then checks last_result /
      combine_failed / count after every combo and the final inventory tail.
      The first version (3 presses per combo at 300k spacing) lost combos
      5-6 entirely and ran combo 4 two checks late — see the scancode note.
- [x] Test addresses are no longer hardcoded: `tools/resolve_tests.py`
      expands `@game`, `@game.count`, `@game+13`, `@pad1`-style tokens from
      bin/128alch.map plus the struct layout parsed out of src/game.c;
      `tools/run_headless.py` does resolve + run + report in one step;
      `make test` wraps it (6/6 green as of 2026-12-31: combine, help,
      recipes, scroll, scrollfix, win).
- [x] Add `tests/win_headless.txt` (2026-12-31): win-state regression cover.
      Seeds element ids 0..100 (all except wire) in four chunked wb lines,
      combines electricity+metal through a 20-press storm, and checks
      count=102, inventory[101]=wire, last_result=wire, plus pre/post frame
      CRCs (banner + count line).  v1 wrote every chunk at @game+0 - the
      storm combined wind+air - and the chunk-boundary spot checks caught it.
- [x] Save-feature scenario: `make test-save` (2027-01-01) — three
      emulator runs (tests/save_phase1.txt, save_phase2.txt,
      save_phase3.txt) against one host dir mounted as H: via the
      HostFS ROM (%APPDATA%/.zeal8bit/roms/default.img), driven by
      tools/run_save_test.py: fresh save -> reload + .bak rotation ->
      corrupt-primary .bak fallback, with host-side byte verification
      of both save files and log assertions on the Save: messages.
      The plain `make test` battery (os_with_romdisk.img, no guest
      HostFS) covers the no-writable-drive warning path instead.
- [x] Fix the scroll render bug + add `tests/scrollfix_headless.txt`
      (2026-12-31): inventory names were drawn with draw_message_xy (no
      padding), so after a scroll excursion a short name landing on a row
      that held a longer name kept the tail ("air" over "water" -> "airer",
      "fire" over "pressure" -> "firesure").  The fix draws names with
      draw_name_field (padded to 16 chars, x=3..18, up to the x=19
      separator).  The test seeds the user's exact 24-item inventory, runs
      a full DOWN+UP excursion, and compares frame CRCs: equal with the
      fix, different without - both directions verified on real builds
      (clean e6179a4c; buggy after-frame a2a691d7, fixed after-frame
      e6179a4c).  The padding swap is size-neutral: symbol layout unmoved.

### Notes for future test sessions

- Test scripts carry address TOKENS, not numbers: `@game`, `@game.count`,
  `@game+13`, `@pad1` (any linker symbol, leading underscore stripped).
  `tools/resolve_tests.py` expands them from bin/128alch.map and the struct
  layout parsed out of src/game.c before every run — no more re-deriving
  addresses by hand after each rebuild (code growth in any linked file moves
  every data symbol; the linker lays out _TEXT before the data areas).
  `python tools/run_headless.py` resolves, runs and reports all tests in one
  step; `--table` dumps the token table; unknown tokens are a hard error, so
  a renamed symbol fails loudly instead of resolving to a stale address.
  Reference offsets at the win-banner build (parsed, never guessed):
  inventory[256] @ `0xA60B`, then `count` @ `0xA70B`, `old_active` `0xA70C`,
  `active` `0xA70D`, `top` `0xA70E`, `ingredient_a` `0xA70F`,
  `ingredient_b` `0xA710`, `last_result` `0xA711`, `combine_failed` `0xA712`
  (inventory[4] @ `0xA60F`; the win banner added code to game.c, shifting
  every post-_TEXT symbol +0x75 from the recipe-rewire build). Also:
  `input_device` @ `0xA15E`, `pad1` @ `0xA714`, `pad2` @ `0xA716`.
- `expect mem` / `wb` byte arguments must start with a digit and use `0x` for
  hex: bare `53` parses as decimal 53 (0x35), and `1d`/`ff` are rejected
  ("Invalid byte") which silently aborts the whole check. A trailing `#`
  comment on a command line is parsed as a byte too ("Invalid byte: #") and
  aborts the check — keep comments on their own lines. A passing `expect mem`
  prints nothing; a mismatch prints "Memory 0x....: expected/got" and ABORTS
  at the first bad byte — put an `rb ADDR COUNT` dump before each check so
  the log shows the actual state when one fails.
- Keyboard scancodes are **not reliably delivered**: the Zeal OS keyboard ISR
  occasionally misses a PS2 scancode edge (the device transmits each byte once,
  no retransmit), and a missed `0xF0` BREAK makes the driver treat the
  following scancode as a fresh press. Seed state with `wb` where possible and
  send the one needed keypress three times (combine is idempotent, so dropped
  or duplicated scancodes can't corrupt verified state). Measured delivery
  is ~70% (a 40-press storm delivered 28 moves): movement tests are NOT
  idempotent, so overshoot instead — 80 presses for the 29 needed moves
  leaves ~27 spare and tolerates drop rates up to ~64%; the clamped end
  state absorbs any extra presses.
- Drops are **phase-correlated, not random**: at a fixed press/run spacing
  every press of a combo can land inside a zvb render window and drop (the
  first recipes test — 3 presses at 300k spacing — lost combos 5-6 entirely
  and ran combo 4 two checks late). Use long storms with end-state checks,
  never exact-press assertions: the recipes test fires 20 APOSTROPHE presses
  per combo at 500k spacing plus a drain run, and only verifies
  last_result/combine_failed/count afterward (16-21 of 20 presses land;
  the surplus is harmless because re-combining an owned pair changes
  nothing).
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
- Tilemap visibility (2027-01-01, pixel-profiled screenshots): the tilemap
  is 80x40 tiles but rows are 16px tall, so a 480px display shows only
  rows 0-29 — rows 30+ are off-screen unless scrolled.  The game layout
  uses all 30 visible rows exactly (title/separator/count/separator 0-3,
  inventory 4-26, separator 27, help 28-29); there is no free visible row.
  Put anything new in rows 0-29 or reclaim a row (the save warning reuses
  row 27's separator dashes).  Dash glyphs render amber (189,134,16),
  text renders black (0,0,0) on a white background — pixel checks must
  use the right luminance threshold.
- `screenshot` right after `run 8000000` catches a mid-render partial
  frame (graphics init burns ~6.5M T-states, leaving ~1.5M for the game
  loop — often less than one frame).  Burn ~16M T-states total (the
  battery's 8M + 4x2M pattern) before screenshotting for pixel analysis.
