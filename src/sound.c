// Sound effects for 128 Alchemy - a port of moviehangman's sound.c: a
// small note-sequence player for the VideoBoard sound peripheral.  One
// monophonic voice (VOICE0); songs are const tables of (divider,
// duration, volume) notes that sound_update() advances with the
// wall-clock milliseconds elapsed since the last frame.
//
// Difference from moviehangman: SOUND_VICTORY is uninterruptible -
// sound_play() ignores every request while the victory song plays, so
// the 30 s payoff of discovering all 102 elements cannot be cut off by
// later combines.  sound.h documents the effect IDs; the songs[] table
// below is indexed by those IDs (slot 0 unused).

#include "sound.h"

#include <stdbool.h>
#include <stddef.h>

typedef struct Note {
    uint16_t divider;
    uint16_t duration;
    sound_volume_t volume;
} Note;

typedef struct Song {
    sound_waveform_t waveform;
    const Note* notes;
    uint8_t length;
} Song;

#define NOTE(frequency, duration, volume) \
    {SOUND_FREQ_TO_DIV(frequency), duration, volume}
#define REST(duration) {0, duration, VOL_0}
#define FADE_NOTE(frequency) \
    NOTE(frequency, 64, VOL_100), \
    NOTE(frequency, 64, VOL_75), \
    NOTE(frequency, 64, VOL_50), \
    NOTE(frequency, 64, VOL_25)
#define NOTE_COUNT(notes) (sizeof(notes) / sizeof((notes)[0]))

// 0.25 s: soft fading blip when the highlight moves (same fade shape as
// moviehangman's startup riff, one note long).
static const Note move_cursor_notes[] = {
    FADE_NOTE(FREQ_C5),  // 4 x 64 ms = 256 ms
};

// 0.25 s: bright clack when an ingredient lands in a slot.  Slot A is
// the lower pair, slot B the same shape a fourth higher, so the two
// slots are aurally distinct.
static const Note slot_a_notes[] = {
    NOTE(FREQ_E5, 125, VOL_100),
    NOTE(FREQ_G5, 125, VOL_75),
};  // 250 ms

static const Note slot_b_notes[] = {
    NOTE(FREQ_G5, 125, VOL_100),
    NOTE(FREQ_C6, 125, VOL_75),
};  // 250 ms

// 2 s: discovery fanfare - five rising brass calls, each answering the
// previous one (the moviehangman phrase_complete burst shape, rescaled:
// every call is 64+16+64+16+64+16+128+32 = 400 ms).
static const Note recipe_success_notes[] = {
    NOTE(FREQ_G4, 64, VOL_75),
    REST(16),
    NOTE(FREQ_C5, 64, VOL_100),
    REST(16),
    NOTE(FREQ_E5, 64, VOL_100),
    REST(16),
    NOTE(FREQ_G5, 128, VOL_100),
    REST(32),

    NOTE(FREQ_C5, 64, VOL_75),
    REST(16),
    NOTE(FREQ_E5, 64, VOL_100),
    REST(16),
    NOTE(FREQ_G5, 64, VOL_100),
    REST(16),
    NOTE(FREQ_C6, 128, VOL_100),
    REST(32),

    NOTE(FREQ_E5, 64, VOL_75),
    REST(16),
    NOTE(FREQ_G5, 64, VOL_100),
    REST(16),
    NOTE(FREQ_C6, 64, VOL_100),
    REST(16),
    NOTE(FREQ_E6, 128, VOL_100),
    REST(32),

    NOTE(FREQ_G5, 64, VOL_75),
    REST(16),
    NOTE(FREQ_C6, 64, VOL_100),
    REST(16),
    NOTE(FREQ_E6, 64, VOL_100),
    REST(16),
    NOTE(FREQ_G6, 128, VOL_100),
    REST(32),

    NOTE(FREQ_C6, 64, VOL_75),
    REST(16),
    NOTE(FREQ_E6, 64, VOL_100),
    REST(16),
    NOTE(FREQ_G6, 64, VOL_100),
    REST(16),
    NOTE(FREQ_C7, 128, VOL_100),
    REST(32),
};  // 5 x 400 ms = 2000 ms

// ~0.15 s: quiet chirp for a combine whose result is already owned.
// Most late-game combines land here; short enough not to compete with
// the discovery fanfare.
static const Note known_recipe_notes[] = {
    NOTE(FREQ_A5, 75, VOL_75),
    NOTE(FREQ_E5, 75, VOL_50),
};  // 150 ms

// 0.5 s: descending buzz when no recipe matches the pair (the shape of
// moviehangman's letter_incorrect, stretched and extended one step).
static const Note recipe_fail_notes[] = {
    NOTE(FREQ_A4, 150, VOL_100),
    NOTE(FREQ_F4, 150, VOL_75),
    NOTE(FREQ_D4, 200, VOL_50),
};  // 500 ms

// ~30 s: the victory song, C major.  Form: opening fanfare, theme,
// theme sequenced up a diatonic third, an answer phrase, the theme
// extended with a climbing group, and a finale of scale run, two calls
// and a held fade to the top.  Uninterruptible (see snd_locked).
static const Note victory_notes[] = {
    // --- Fanfare: three rising calls (3 x 680 ms = 2040 ms) ---
    NOTE(FREQ_G4, 120, VOL_75),
    NOTE(FREQ_C5, 120, VOL_100),
    NOTE(FREQ_E5, 120, VOL_100),
    NOTE(FREQ_G5, 240, VOL_100),
    REST(80),
    NOTE(FREQ_C5, 120, VOL_75),
    NOTE(FREQ_E5, 120, VOL_100),
    NOTE(FREQ_G5, 120, VOL_100),
    NOTE(FREQ_C6, 240, VOL_100),
    REST(80),
    NOTE(FREQ_E5, 120, VOL_75),
    NOTE(FREQ_G5, 120, VOL_100),
    NOTE(FREQ_C6, 120, VOL_100),
    NOTE(FREQ_E6, 240, VOL_100),
    REST(80),

    // --- Theme: statement (1650 + 1800 + 1650 = 5100 ms) ---
    NOTE(FREQ_E5, 300, VOL_100),
    NOTE(FREQ_G5, 300, VOL_100),
    NOTE(FREQ_C6, 450, VOL_100),
    NOTE(FREQ_B5, 150, VOL_75),
    NOTE(FREQ_C6, 300, VOL_100),
    REST(150),
    NOTE(FREQ_G5, 300, VOL_100),
    NOTE(FREQ_E5, 300, VOL_100),
    NOTE(FREQ_D5, 150, VOL_75),
    NOTE(FREQ_E5, 150, VOL_75),
    NOTE(FREQ_C5, 600, VOL_100),
    REST(300),
    NOTE(FREQ_C6, 300, VOL_100),
    NOTE(FREQ_B5, 300, VOL_100),
    NOTE(FREQ_A5, 150, VOL_75),
    NOTE(FREQ_B5, 150, VOL_75),
    NOTE(FREQ_C6, 600, VOL_100),
    REST(150),

    // --- Theme: sequenced up a diatonic third (5100 ms) ---
    NOTE(FREQ_G5, 300, VOL_100),
    NOTE(FREQ_B5, 300, VOL_100),
    NOTE(FREQ_E6, 450, VOL_100),
    NOTE(FREQ_D6, 150, VOL_75),
    NOTE(FREQ_E6, 300, VOL_100),
    REST(150),
    NOTE(FREQ_B5, 300, VOL_100),
    NOTE(FREQ_G5, 300, VOL_100),
    NOTE(FREQ_F5, 150, VOL_75),
    NOTE(FREQ_G5, 150, VOL_75),
    NOTE(FREQ_E5, 600, VOL_100),
    REST(300),
    NOTE(FREQ_E6, 300, VOL_100),
    NOTE(FREQ_D6, 300, VOL_100),
    NOTE(FREQ_C6, 150, VOL_75),
    NOTE(FREQ_D6, 150, VOL_75),
    NOTE(FREQ_E6, 600, VOL_100),
    REST(150),

    // --- Answer phrase (5100 ms) ---
    NOTE(FREQ_A5, 300, VOL_100),
    NOTE(FREQ_E5, 300, VOL_100),
    NOTE(FREQ_A5, 450, VOL_100),
    NOTE(FREQ_G5, 150, VOL_75),
    NOTE(FREQ_A5, 300, VOL_100),
    REST(150),
    NOTE(FREQ_E6, 300, VOL_100),
    NOTE(FREQ_D6, 300, VOL_100),
    NOTE(FREQ_B5, 150, VOL_75),
    NOTE(FREQ_D6, 150, VOL_75),
    NOTE(FREQ_E6, 600, VOL_100),
    REST(300),
    NOTE(FREQ_A5, 300, VOL_100),
    NOTE(FREQ_B5, 300, VOL_100),
    NOTE(FREQ_C6, 150, VOL_75),
    NOTE(FREQ_D6, 150, VOL_75),
    NOTE(FREQ_E6, 600, VOL_100),
    REST(150),

    // --- Theme, extended: statement again + climbing group (+1650 ms) ---
    NOTE(FREQ_E5, 300, VOL_100),
    NOTE(FREQ_G5, 300, VOL_100),
    NOTE(FREQ_C6, 450, VOL_100),
    NOTE(FREQ_B5, 150, VOL_75),
    NOTE(FREQ_C6, 300, VOL_100),
    REST(150),
    NOTE(FREQ_G5, 300, VOL_100),
    NOTE(FREQ_E5, 300, VOL_100),
    NOTE(FREQ_D5, 150, VOL_75),
    NOTE(FREQ_E5, 150, VOL_75),
    NOTE(FREQ_C5, 600, VOL_100),
    REST(300),
    NOTE(FREQ_C6, 300, VOL_100),
    NOTE(FREQ_B5, 300, VOL_100),
    NOTE(FREQ_A5, 150, VOL_75),
    NOTE(FREQ_B5, 150, VOL_75),
    NOTE(FREQ_C6, 600, VOL_100),
    REST(150),
    NOTE(FREQ_E6, 300, VOL_100),
    NOTE(FREQ_D6, 300, VOL_100),
    NOTE(FREQ_C6, 150, VOL_75),
    NOTE(FREQ_D6, 150, VOL_75),
    NOTE(FREQ_E6, 600, VOL_100),
    REST(150),

    // --- Finale (1200 + 600 + 600 + 1200 + 720 + 840 + 300 = 5460 ms) ---
    // Scale run up, C5 to C6.
    NOTE(FREQ_C5, 150, VOL_75),
    NOTE(FREQ_D5, 150, VOL_75),
    NOTE(FREQ_E5, 150, VOL_75),
    NOTE(FREQ_F5, 150, VOL_75),
    NOTE(FREQ_G5, 150, VOL_75),
    NOTE(FREQ_A5, 150, VOL_75),
    NOTE(FREQ_B5, 150, VOL_75),
    NOTE(FREQ_C6, 150, VOL_100),
    // Two fanfare calls.
    NOTE(FREQ_G5, 120, VOL_100),
    NOTE(FREQ_C6, 120, VOL_100),
    NOTE(FREQ_E6, 120, VOL_100),
    NOTE(FREQ_G6, 240, VOL_100),
    NOTE(FREQ_C6, 120, VOL_100),
    NOTE(FREQ_E6, 120, VOL_100),
    NOTE(FREQ_G6, 120, VOL_100),
    NOTE(FREQ_C7, 240, VOL_100),
    // Held high-C arpeggio, then the fade-out.
    NOTE(FREQ_C6, 240, VOL_100),
    NOTE(FREQ_E6, 240, VOL_75),
    NOTE(FREQ_G6, 240, VOL_50),
    NOTE(FREQ_C7, 480, VOL_100),
    NOTE(FREQ_G6, 240, VOL_75),
    NOTE(FREQ_C7, 480, VOL_100),
    NOTE(FREQ_C7, 240, VOL_100),
    NOTE(FREQ_C7, 150, VOL_75),
    NOTE(FREQ_C7, 150, VOL_50),
    NOTE(FREQ_C7, 300, VOL_25),
    REST(300),
};  // 2040+5100+5100+5100+6750+5460 = 29550 ms (~30 s)

static const Song songs[] = {
    {WAV_SQUARE, NULL, 0},  // 0: unused placeholder (sound_play guards it)
    {WAV_TRIANGLE, move_cursor_notes, NOTE_COUNT(move_cursor_notes)},
    {WAV_SQUARE | DUTY_CYCLE_50_0, slot_a_notes, NOTE_COUNT(slot_a_notes)},
    {WAV_SQUARE | DUTY_CYCLE_50_0, slot_b_notes, NOTE_COUNT(slot_b_notes)},
    {WAV_SAWTOOTH, recipe_success_notes, NOTE_COUNT(recipe_success_notes)},
    {WAV_SQUARE | DUTY_CYCLE_50_0, known_recipe_notes, NOTE_COUNT(known_recipe_notes)},
    {WAV_SAWTOOTH, recipe_fail_notes, NOTE_COUNT(recipe_fail_notes)},
    {WAV_SQUARE | DUTY_CYCLE_50_0, victory_notes, NOTE_COUNT(victory_notes)},
};

static uint8_t snd_playing_id;
static uint8_t snd_pos;
static uint16_t snd_timer;
static bool snd_playing;
static bool snd_locked;  // Victory song in progress: every sound_play() is ignored.

static void sound_silence(void)
{
    snd_playing = false;
    snd_playing_id = 0;
    snd_pos = 0;
    snd_timer = 0;
    snd_locked = false;
    zvb_sound_set_hold(VOICE0, 1);
}

static void sound_start_note(void)
{
    const Song* current_song = &songs[snd_playing_id];
    const Note* current_note = &current_song->notes[snd_pos];

    zvb_sound_set_voices_vol(VOICE0, current_note->volume);
    zvb_sound_set_voices(VOICE0, current_note->divider, current_song->waveform);
    zvb_sound_set_hold(VOICE0, 0);
    snd_timer = current_note->duration;
}

void sound_init(void)
{
    zvb_sound_initialize(1);
    zvb_sound_set_channels(VOICE0, VOICE0);
    zvb_sound_set_volume(VOL_100);
    sound_silence();
}

void sound_play(uint8_t sound_id)
{
    if(sound_id == 0 || sound_id >= NOTE_COUNT(songs)) return;

    // The victory song is uninterruptible: while it plays, every request
    // is ignored - including a re-trigger of the victory itself, which
    // cannot happen anyway (count stays at 102, so every later combine
    // takes the owned-result path).
    if(snd_locked) return;

    snd_playing_id = sound_id;
    snd_pos = 0;
    snd_playing = true;
    snd_locked = (sound_id == SOUND_VICTORY);
    sound_start_note();
}

void sound_update(uint16_t delta_time)
{
    while(snd_playing && delta_time >= snd_timer) {
        delta_time -= snd_timer;
        snd_pos++;
        if(snd_pos >= songs[snd_playing_id].length) {
            sound_silence();
        } else {
            sound_start_note();
        }
    }

    if(snd_playing) snd_timer -= delta_time;
}

void sound_stop(uint8_t sound_id)
{
    if(snd_playing && sound_id == snd_playing_id) sound_silence();
}

void sound_term(void)
{
    sound_silence();
    zvb_sound_set_volume(VOL_0);
}
