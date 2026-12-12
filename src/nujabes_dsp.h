#ifndef NUJABES_DSP_H
#define NUJABES_DSP_H

#include <stdint.h>
#include <stdbool.h>

#define SAMPLE_RATE 32000
#define MAX_VOICES  4
#define SEQ_STEPS   16

typedef enum {
    KEY_MODE_NOTES = 0,
    KEY_MODE_JAZZ_CHORDS,
    KEY_MODE_SEQ_EDIT
} KeyMode;

typedef enum {
    DRUM_KICK = 0,
    DRUM_SNARE,
    DRUM_HAT,
    DRUM_COUNT
} DrumTrack;

typedef struct {
    float cutoff;
    float swing;
    float lofi_amount;
    uint16_t bpm;

    bool playing;
    uint8_t current_step;
    uint32_t sample_counter;
    uint8_t drum_pattern[DRUM_COUNT][SEQ_STEPS];
    int8_t chord_pattern[SEQ_STEPS];

    KeyMode key_mode;
    uint8_t active_drum_track;
    char current_chord_name[12];
    float output_peak;
} NujabesState;

extern NujabesState g_synth;

void nujabes_init(void);
void nujabes_note_on(uint8_t key_index);
void nujabes_note_off(uint8_t key_index);
void nujabes_trigger_drum(DrumTrack track);
void nujabes_process_audio(int16_t *stereo_out, uint32_t num_frames);

#endif
