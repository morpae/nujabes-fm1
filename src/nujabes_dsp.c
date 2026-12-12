#include "nujabes_dsp.h"
#include <math.h>
#include <string.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846f
#endif

NujabesState g_synth;

static const uint8_t SCALE_NOTES[16] = {
    50, 52, 53, 55, 57, 59, 60, 62,
    64, 65, 67, 69, 71, 72, 74, 76
};

static const uint8_t JAZZ_CHORDS[16][4] = {
    {50, 53, 57, 60}, // Dm7
    {52, 55, 59, 62}, // Em7
    {53, 57, 60, 64}, // Fmaj7
    {55, 59, 62, 65}, // G7
    {57, 60, 64, 67}, // Am7
    {58, 62, 65, 69}, // Bbmaj7
    {60, 64, 67, 71}, // Cmaj7
    {62, 65, 69, 72}, // Dm7+
    {50, 57, 60, 64}, // Dm9
    {53, 60, 64, 67}, // Fmaj9
    {55, 60, 64, 69}, // G13sus
    {57, 64, 67, 71}, // Am9
    {48, 55, 59, 62}, // Cmaj9
    {46, 53, 57, 60}, // Bbmaj9
    {45, 52, 55, 60}, // Am7b13
    {50, 53, 60, 64}  // Dm9*
};

static const char* CHORD_NAMES[16] = {
    "Dm7", "Em7", "Fmaj7", "G7",
    "Am7", "Bbmaj7", "Cmaj7", "Dm7+",
    "Dm9", "Fmaj9", "G13sus", "Am9",
    "Cmaj9", "Bbmaj9", "Am7b13", "Dm9*"
};

typedef struct {
    bool active;
    uint8_t owner_key;
    float freq;
    float phase_carrier;
    float phase_mod;
    float env;
    float tine_env;
} RhodesVoice;

static RhodesVoice voices[MAX_VOICES];
static uint8_t next_voice = 0;

static float kick_phase = 0.0f, kick_env = 0.0f;
static float snare_env = 0.0f, snare_tone_phase = 0.0f;
static float hat_env = 0.0f;

static float lp_z1_l = 0.0f, lp_z2_l = 0.0f;
static float lp_z1_r = 0.0f, lp_z2_r = 0.0f;
static float tremolo_phase = 0.0f;
static uint32_t rng_state = 0x12345678;

static inline float fast_rand(void) {
    rng_state ^= rng_state << 13;
    rng_state ^= rng_state >> 17;
    rng_state ^= rng_state << 5;
    return ((float)(rng_state & 0xFFFF) / 32768.0f) - 1.0f;
}

static inline float midi_to_freq(uint8_t note) {
    return 440.0f * powf(2.0f, ((float)note - 69.0f) / 12.0f);
}

static void trigger_voice(uint8_t midi_note, uint8_t owner_key) {
    RhodesVoice *v = &voices[next_voice];
    next_voice = (next_voice + 1) % MAX_VOICES;

    v->active = true;
    v->owner_key = owner_key;
    v->freq = midi_to_freq(midi_note);
    v->phase_carrier = 0.0f;
    v->phase_mod = 0.0f;
    v->env = 1.0f;
    v->tine_env = 1.0f;
}

void nujabes_init(void) {
    memset(&g_synth, 0, sizeof(NujabesState));
    memset(voices, 0, sizeof(voices));

    g_synth.cutoff = 0.55f;
    g_synth.swing = 0.62f;
    g_synth.lofi_amount = 0.35f;
    g_synth.bpm = 88;
    g_synth.playing = true;
    g_synth.key_mode = KEY_MODE_JAZZ_CHORDS;
    strcpy(g_synth.current_chord_name, "Fmaj7");

    const uint8_t def_kick[16]  = {1,0,0,0, 0,0,0,1, 0,0,1,0, 0,0,0,0};
    const uint8_t def_snare[16] = {0,0,0,0, 1,0,0,0, 0,0,0,0, 1,0,0,0};
    const uint8_t def_hat[16]   = {1,0,1,0, 1,0,1,0, 1,0,1,0, 1,0,1,1};

    memcpy(g_synth.drum_pattern[DRUM_KICK], def_kick, 16);
    memcpy(g_synth.drum_pattern[DRUM_SNARE], def_snare, 16);
    memcpy(g_synth.drum_pattern[DRUM_HAT], def_hat, 16);

    for (int i = 0; i < 16; i++) g_synth.chord_pattern[i] = -1;
    g_synth.chord_pattern[0]  = 2;
    g_synth.chord_pattern[6]  = 1;
    g_synth.chord_pattern[8]  = 0;
    g_synth.chord_pattern[14] = 6;
}

void nujabes_note_on(uint8_t key_index) {
    if (key_index >= 16) return;

    if (g_synth.key_mode == KEY_MODE_JAZZ_CHORDS) {
        strcpy(g_synth.current_chord_name, CHORD_NAMES[key_index]);
        for (int i = 0; i < 4; i++) {
            trigger_voice(JAZZ_CHORDS[key_index][i], key_index);
        }
    } else if (g_synth.key_mode == KEY_MODE_NOTES) {
        trigger_voice(SCALE_NOTES[key_index], key_index);
    }
}

void nujabes_note_off(uint8_t key_index) {
    for (int i = 0; i < MAX_VOICES; i++) {
        if (voices[i].owner_key == key_index) {
            voices[i].env *= 0.65f;
        }
    }
}

void nujabes_trigger_drum(DrumTrack track) {
    if (track == DRUM_KICK) {
        kick_env = 1.0f;
        kick_phase = 0.0f;
    } else if (track == DRUM_SNARE) {
        snare_env = 1.0f;
        snare_tone_phase = 0.0f;
    } else if (track == DRUM_HAT) {
        hat_env = 1.0f;
    }
}

static void advance_sequencer_step(void) {
    uint8_t step = g_synth.current_step;

    if (g_synth.drum_pattern[DRUM_KICK][step])  nujabes_trigger_drum(DRUM_KICK);
    if (g_synth.drum_pattern[DRUM_SNARE][step]) nujabes_trigger_drum(DRUM_SNARE);
    if (g_synth.drum_pattern[DRUM_HAT][step])   nujabes_trigger_drum(DRUM_HAT);

    int8_t chord_idx = g_synth.chord_pattern[step];
    if (chord_idx >= 0 && chord_idx < 16) {
        strcpy(g_synth.current_chord_name, CHORD_NAMES[chord_idx]);
        for (int i = 0; i < 4; i++) {
            trigger_voice(JAZZ_CHORDS[chord_idx][i], 255);
        }
    }

    g_synth.current_step = (step + 1) % SEQ_STEPS;
}

void nujabes_process_audio(int16_t *stereo_out, uint32_t num_frames) {
    uint32_t base_step_samples = (SAMPLE_RATE * 60) / (g_synth.bpm * 4);
    float peak = 0.0f;

    for (uint32_t n = 0; n < num_frames; n++) {
        if (g_synth.playing) {
            bool is_odd_step = (g_synth.current_step % 2) == 1;
            float swing_mult = is_odd_step ? (2.0f * (1.0f - g_synth.swing)) : (2.0f * g_synth.swing);
            uint32_t target_samples = (uint32_t)(base_step_samples * swing_mult);

            g_synth.sample_counter++;
            if (g_synth.sample_counter >= target_samples) {
                g_synth.sample_counter = 0;
                advance_sequencer_step();
            }
        }

        float rhodes_mix = 0.0f;
        for (int v = 0; v < MAX_VOICES; v++) {
            if (!voices[v].active) continue;

            float dt = voices[v].freq / (float)SAMPLE_RATE;
            voices[v].phase_carrier += dt;
            voices[v].phase_mod += dt * 7.0f;
            if (voices[v].phase_carrier >= 1.0f) voices[v].phase_carrier -= 1.0f;
            if (voices[v].phase_mod >= 1.0f) voices[v].phase_mod -= 1.0f;

            float mod = sinf(2.0f * M_PI * voices[v].phase_mod) * (voices[v].tine_env * 0.45f);
            float sample = sinf(2.0f * M_PI * voices[v].phase_carrier + mod);

            rhodes_mix += sample * voices[v].env * 0.22f;

            voices[v].env *= 0.99992f;
            voices[v].tine_env *= 0.9993f;
            if (voices[v].env < 0.002f) voices[v].active = false;
        }

        tremolo_phase += 3.8f / (float)SAMPLE_RATE;
        if (tremolo_phase >= 1.0f) tremolo_phase -= 1.0f;
        float pan_l = 0.85f + 0.15f * sinf(2.0f * M_PI * tremolo_phase);
        float pan_r = 0.85f - 0.15f * sinf(2.0f * M_PI * tremolo_phase);

        float drum_mix = 0.0f;
        if (kick_env > 0.001f) {
            float k_freq = 48.0f + 95.0f * (kick_env * kick_env * kick_env);
            kick_phase += k_freq / (float)SAMPLE_RATE;
            if (kick_phase >= 1.0f) kick_phase -= 1.0f;
            drum_mix += sinf(2.0f * M_PI * kick_phase) * kick_env * 0.55f;
            kick_env *= 0.9991f;
        }
        if (snare_env > 0.001f) {
            snare_tone_phase += 185.0f / (float)SAMPLE_RATE;
            if (snare_tone_phase >= 1.0f) snare_tone_phase -= 1.0f;
            float body = sinf(2.0f * M_PI * snare_tone_phase) * 0.35f;
            float noise = fast_rand() * 0.65f;
            drum_mix += (body + noise) * snare_env * 0.42f;
            snare_env *= 0.9986f;
        }
        if (hat_env > 0.001f) {
            drum_mix += fast_rand() * hat_env * 0.18f;
            hat_env *= 0.9965f;
        }

        float vinyl = 0.0f;
        if (g_synth.lofi_amount > 0.05f) {
            float r = fast_rand();
            if (r > 0.996f) {
                vinyl = (r - 0.996f) * 35.0f * g_synth.lofi_amount;
            }
            vinyl += fast_rand() * 0.004f * g_synth.lofi_amount;
        }

        float mix_l = (rhodes_mix * pan_l) + drum_mix + vinyl;
        float mix_r = (rhodes_mix * pan_r) + drum_mix + vinyl;

        float f = g_synth.cutoff * 0.85f + 0.05f;
        lp_z1_l += f * (mix_l - lp_z1_l);
        lp_z2_l += f * (lp_z1_l - lp_z2_l);
        lp_z1_r += f * (mix_r - lp_z1_r);
        lp_z2_r += f * (lp_z1_r - lp_z2_r);

        float drive = 1.0f + g_synth.lofi_amount * 1.6f;
        float out_l = tanhf(lp_z2_l * drive);
        float out_r = tanhf(lp_z2_r * drive);

        float abs_l = fabsf(out_l);
        if (abs_l > peak) peak = abs_l;

        stereo_out[n * 2]     = (int16_t)(out_l * 30000.0f);
        stereo_out[n * 2 + 1] = (int16_t)(out_r * 30000.0f);
    }

    g_synth.output_peak = peak;
}
