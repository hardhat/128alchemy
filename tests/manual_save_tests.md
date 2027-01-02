# Manual save-feature test cases

Interactive tests for the save feature, run from the init.bin shell in
`zeal-native.exe`.  The automated halves live in `make test` (warning
path) and `make test-save` (save/reload/rotate/fallback); these cases
cover what only a real session can reach: the CLI filename override and
the exit-path save.  The zshell-autoexec section below drives the CLI
cases non-interactively, with the boot logs captured headlessly.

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

## Driving the CLI cases through zshell autoexec

Cases 3 and 4 need a command line, but a plain headless `--uprog`
boot always arrives argc=0.  A zshell `autoexec.zs` supplies the
missing link: zshell's `run_external()` (`src/process.c`) passes the
command's remainder to `exec()` as the single argv string, the kernel
hands it over as `argv[0]`, and `save_init()` resolves the filename
from it.  The `Save:` lines are logged before the input loop starts,
so the boot-time half of the CLI cases runs with no keyboard input.

Setup (all four lines below verified 2027-01-01):

1. A fresh directory — the emulator mounts the launch dir as HostFS
   `H:/` — holding a copy of `bin/128alch.bin` plus an `autoexec.zs`
   (**LF** endings; zscript does not strip CRLF).  zshell looks for
   `h:/autoexec.zs` at boot (`CONFIG_AUTOEXEC_FILENAME` in its
   `src/config.h`).
2. One game line per variant, e.g. `H:/128alch.bin winsave` — the
   drive-qualified form the HostFS mount serves.
3. Launch zshell with the HostFS-capable ROM and stop it after the
   boot logs:

        ..\Zeal-NativeEmulator\build-win64\zeal-headless.exe --console
            --rom %APPDATA%\.zeal8bit\roms\default.img
            -u ..\zeal-zshell\bin\zshell

   Feed the console `run 60000000` then `quit` (pipe the two lines to
   stdin).  The game's UART log comes out on stdout; zshell's own
   output goes to video and is not captured.

Verified variants (fresh directory per run, so the location probe
starts with no save):

| `autoexec.zs` line             | Boot log                                        |
|--------------------------------|-------------------------------------------------|
| `H:/128alch.bin`               | `Save: location H:/128alch.sav (H: fallback)`   |
| `H:/128alch.bin winsave`       | `Save: location H:/winsave (H: fallback)`       |
| `H:/128alch.bin winsavetest`   | 11 chars — accepted: `Save: location H:/winsavetest (H: fallback)` |
| `H:/128alch.bin winsavetest0`  | 12 chars — `Save: name rejected (1-11 chars), using default`, then the default location line |

Every run then adds `Save: no valid save - starting fresh` +
`(looked in ...)`: the location probe opens with `O_CREAT`
(`try_candidate` in `save.c`) and an empty file fails validation, so
expect a harmless zero-byte file named after the resolved name in the
host dir.

Two findings worth keeping:

- **No-arg is silent, not "rejected".**  zshell passes an empty string
  when a command has no arguments (`find_unquoted` returns the NUL
  pointer, not NULL — `src/common.c`); the kernel reports a parameter
  *size* of 0, and the SDK crt0 (`zos_crt0.asm`) then sets argc=0 with
  no argv pointer — the game sees `NULL` and takes the quiet default
  branch.  Both paths (argc=0 and empty/oversize param) converge on
  the default name, so the behavior holds either way.
- **Always "(H: fallback)"** under zshell: the guest's working
  directory is not the HostFS mount, so the first (relative) candidate
  never wins — same as direct `--uprog` runs.  The save still lands in
  the directory the emulator was launched from, which is what matters.

Scope: this covers the boot-time half of cases 1, 3 and 4 (location
resolution + name acceptance).  Save-on-discovery, `.bak` rotation and
the ESC exit-path save still need an interactive session.

## Notes

- `make test` (6 battery scripts) exercises case 6 exclusively — its
  ROM has no guest HostFS, so every run logs the "no writable location"
  line; all 6 logs were confirmed to contain it.
- `make test-save` (3 phases) automates cases 1, 2, 5 headlessly with
  host-side byte verification; case 6 is covered by the battery above.
- Cases 3 and 4 (CLI name, rejection) were manual-only under plain
  headless `--uprog`, which always boots argc=0; the zshell-autoexec
  section above now drives both non-interactively.  Case 7 (crash
  window) remains manual-only.
