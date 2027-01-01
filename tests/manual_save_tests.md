# Manual save-feature test cases

Interactive tests for the save feature, run from the init.bin shell in
`zeal-native.exe`.  The automated halves live in `make test` (warning
path) and `make test-save` (save/reload/rotate/fallback); these cases
cover what only a real session can reach: the CLI filename override and
the exit-path save.

## Prerequisites

- `make` (produces `bin/128alch.bin` and the root copy `s`).
- A HostFS-capable ROM so a writable location exists:
  `%APPDATA%\.zeal8bit\roms\default.img`.  With this ROM the game's
  save-location chain is: the game's working directory first, then
  `H:/` (the `--hostfs` dir), then `B:/`.
- UART output visible (log window / captured console), since several
  cases are verified by the `Save: ...` messages.
- Combine keys: V/B pick, `'` combine, arrows scroll, ESC quits.
  (Recipe used below: air + air = pressure; water + fire = steam.)

Byte reference for host-side checks — save file layout, version 1:

    "128A" (31 32 38 41) | version (01) | count | ids... | checksum (16-bit LE)

Observed 5-element save (seed 4 + pressure): `31 32 38 41 01 05 00 62
17 1D 42 BA 01` — 13 bytes, checksum 0x01BA little-endian.

## Case 1 — default filename, save-on-discovery

1. Launch the game with **no** argument (plain `128alch` / `s`).
2. UART must show a location line, e.g. `Save: location 128alch.sav
   (current directory)` or `Save: location H:/128alch.sav (H: fallback)`.
3. On a fresh host dir also: `Save: no valid save - starting fresh`
   plus `(looked in ...)`.
4. Discover pressure (air + air).  Expect UART:
   `Combine: air + air = pressure` then
   `Save: wrote <path> (5 elements)`.
5. Host side: `128alch.sav` exists in the game's working directory (or
   under H:), 13 bytes, starts with `31 32 38 41 01 05`.
6. No `.bak` file yet — the first save has nothing to back up.

## Case 2 — reload + exit-path save (ESC quit)

1. Quit with **ESC in-game** (the natural exit path — *not* the
   emulator console `quit`, which bypasses the guest exit path and
   never runs `game_save()`).
2. UART: `Quitting.` then a final `Save: wrote <path> (...)`.
3. Relaunch the game the same way.
4. UART: `Save: loaded 5 elements` (or 6 if case 3 ran in between).
5. In-game: the inventory shows the discovered element(s).

## Case 3 — CLI filename override

1. Launch from the guest shell with a parameter: `128alch winsave`
   (or `s winsave` — whatever the shell invocation is).
2. UART: `Save: location <path>/winsave ...` — note the name has no
   extension; the parameter is used verbatim when 1..11 chars.
3. Discover something → `Save: wrote <path>/winsave (N elements)`.
4. Host side: a file named `winsave` exists; `128alch.sav` is
   untouched (the resolved name is fixed once at boot).

## Case 4 — invalid filename falls back to default

1. Launch with an argument longer than 11 chars, e.g.
   `128alch thisistoolong` (13 chars — `.bak` would exceed the
   15-char ZealFS name limit).
2. UART: `Save: name rejected (1-11 chars), using default` — the raw
   parameter is deliberately *not* echoed (unbounded command line vs
   the 256-byte debug_logf buffer) — then the normal default
   location line.
3. The game plays and saves to `128alch.sav` as usual.
4. (An empty parameter takes the same branch; hard to produce from a
   shell — the headless boot with argc=0 covers that path.)

## Case 5 — `.bak` rotation, then corrupt-primary fallback

1. With a save already existing (case 1/2 done), make another
   discovery (water + fire = steam).  Expect:
   `Save: wrote <path> (6 elements)`.
2. Host side: `128alch.sav.bak` now exists and holds the *previous*
   5-element save (13 bytes); the primary holds 6 elements (14 bytes).
3. Corrupt the primary on the host: overwrite its first bytes, e.g.
   change `31 32 38 41` to `FF FF FF FF` (magic check fails).
4. Relaunch.  Expect UART: `Save: loaded 5 elements (from .bak)` and
   the game starts with 5 elements — steam gone, pressure back.
5. Host side: after this load, **neither file was rewritten** — the
   corrupt primary is still corrupt and `.bak` is still the 5-element
   save.  (A failed load never touches the files.)

## Case 6 — no writable drive: on-screen warning

1. Run where no save location can be resolved — easiest is the
   automated battery (`make test`), which uses the non-HostFS ROM; or
   interactively with `os_with_romdisk.img`.
2. UART: `Save: no writable location - saving disabled`.
3. On-screen: row 27 (the separator-dashes row) shows
   `Save unavailable - no writable drive` in black text.
4. Gameplay is unaffected; combines work; no `Save:` activity, no
   crash.
5. Contrast: with a writable location the dashes stand at row 27,
   pixel-identical to before the feature existed.

## Case 7 — crash-window sanity (optional)

The autosave runs after every discovery (`game.count++`), so a crash
between combines loses at most the combine in progress.  To observe:
discover an element, then kill the emulator before pressing ESC — the
discovered element is still in the save file (case 1, step 5 proves
the write happened at discovery time, not at exit).

## Notes

- `make test` (6 battery scripts) exercises case 6 exclusively — its
  ROM has no guest HostFS, so every run logs the "no writable location"
  line; all 6 logs were confirmed to contain it.
- `make test-save` (3 phases) automates cases 1, 2, 5 headlessly with
  host-side byte verification; case 6 is covered by the battery above.
- Cases 3 and 7 (CLI name, crash window) are manual-only: headless
  `--uprog` always boots argc=0, and the console `quit` never runs the
  guest exit path.
