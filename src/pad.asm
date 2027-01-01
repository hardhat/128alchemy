; alch_pad - polled SNES-style gamepad on the Zeal user port.
;
; Ported from karatefight src/pad.asm (code identical; module renamed).
;
; The polled pad is the primary device: a latch read has no events to
; lose, unlike the keyboard event ring (the OS keyboard ISR can be starved
; during zvb render windows, and PS2 scancodes are transmitted once with
; no retransmit). main.c merges pad edges over the keyboard each tick.
;
; Protocol and 10 MHz timing derived from zeal-game-dev-kit
; src/input/controller (Apache-2.0), cross-checked against
; Zeal-NativeEmulator hw/userport: PIO at 0xd0 -> ports 0xd0..0xd3.
; Pin bits of 0xd0: 0 = DATA1 (in), 1 = DATA2 (in), 2 = LATCH (out),
; 3 = CLOCK (out). A LATCH rise presents serial bit 0; each CLOCK rise
; shifts the next bit. Data is active low on a real pad (detached ports
; are pull-up high, so their report reads 0x0000).
;
; Both ports are clocked by one transaction: one IN per bit captures
; both DATA lines. Serial order -> report bit index:
;   0 B, 1 Y, 2 SELECT, 3 START, 4 UP, 5 DOWN, 6 LEFT, 7 RIGHT,
;   8 A, 9 X, 10 L, 11 R (bits 12-15 unused: real pads drive them,
;   the emulated ones do not - ignore; main.c polls pad1 only, so the
;   headless SNES mouse on port 2 is never read here).
;
; No pad-presence probe: blind-polling is exact for our merge logic
; (0 means "nothing pressed" for detached ports alike) and dodges the
; flaky trailing-nibble detection on both frontends.

    .module alch_pad
    .globl _pad_init, _pad_poll, _pad1, _pad2

    .area _DATA
_pad1::                     ; last poll, port 1 (user port 1): 1 = pressed
    .ds 2
_pad2::                     ; port 2
    .ds 2

    .area _TEXT

; void pad_init(void) - PIO mode bytes + idle levels (once at boot).
_pad_init::
    ld a,#0xcf
    out (0xd2),a
    ld a,#3
    out (0xd2),a
    out (0xd2),a
    ld a,#8                     ; CLOCK high, LATCH low = idle
    out (0xd0),a
    ret

; void pad_poll(void) - latch + clock 16 bits on both ports (~2.4k T).
_pad_poll::
    call _ctrl_latch
    ld hl,#0
    ld de,#0
    ld b,#16
    jr pads_sample
pads_sample:
    in a,(0xd0)
    cpl
    rra                         ; carry = asserted(port 1)
    rr h
    rr l
    rra                         ; carry = asserted(port 2)
    rr d
    rr e
    djnz pads_next_bit
    ld (_pad1),hl
    ld (_pad2),de
    ret
pads_next_bit:
    call _ctrl_pad_clock
    jr pads_sample

; LATCH high ~25 us, then fall: first bit is presented on the fall.
; AF clobbered; BC/DE/HL preserved.
_ctrl_latch::
    ld a,#12
    out (0xd0),a
    ld a,#4
    call _ctrl_wait
    ld a,#8
    out (0xd0),a
    ret

; Pad clock: 6 us low per Jim Christy's measured console waveform;
; the return/caller/IN path supplies >=60 T of high settling before
; the next sample. AF clobbered; BC/DE/HL preserved.
_ctrl_pad_clock::
    xor a
    out (0xd0),a
    ex (sp),hl                  ; 42 T of low hold beyond LD/OUT
    ex (sp),hl
    nop
    ld a,#8
    out (0xd0),a
    push af
    pop af
    ld a,#8
    ret

; Wait A = 1..255: 13*A + 30 T excluding CALL. Preserves BC/DE/HL.
_ctrl_wait::
    push bc
    ld b,a
wait_loop:
    djnz wait_loop
    pop bc
    ret
