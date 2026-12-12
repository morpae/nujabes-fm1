#include "../src/nujabes_dsp.h"
#include <emscripten.h>

EMSCRIPTEN_KEEPALIVE void wasm_init(void) {
    nujabes_init();
}

EMSCRIPTEN_KEEPALIVE void wasm_process(int16_t *out, uint32_t frames) {
    nujabes_process_audio(out, frames);
}

EMSCRIPTEN_KEEPALIVE void wasm_key_down(uint8_t k) {
    if (g_synth.key_mode == KEY_MODE_SEQ_EDIT) {
        uint8_t *v = &g_synth.drum_pattern[g_synth.active_drum_track][k];
        *v = (*v == 0) ? 1 : 0;
    } else {
        nujabes_note_on(k);
    }
}

EMSCRIPTEN_KEEPALIVE void wasm_key_up(uint8_t k) {
    if (g_synth.key_mode != KEY_MODE_SEQ_EDIT) {
        nujabes_note_off(k);
    }
}

EMSCRIPTEN_KEEPALIVE void wasm_set_param(int id, float val) {
    if (id == 0) g_synth.cutoff = val;
    if (id == 1) g_synth.swing = val;
    if (id == 2) g_synth.lofi_amount = val;
    if (id == 3) g_synth.bpm = (uint16_t)val;
}

EMSCRIPTEN_KEEPALIVE void wasm_toggle_play(void) {
    g_synth.playing = !g_synth.playing;
    if (g_synth.playing) {
        g_synth.current_step = 0;
        g_synth.sample_counter = 0;
    }
}

EMSCRIPTEN_KEEPALIVE void wasm_set_mode(int m) {
    g_synth.key_mode = (KeyMode)m;
}

EMSCRIPTEN_KEEPALIVE void wasm_set_drum(int d) {
    g_synth.active_drum_track = (uint8_t)d;
}

EMSCRIPTEN_KEEPALIVE int wasm_get_playing(void) { return g_synth.playing ? 1 : 0; }
EMSCRIPTEN_KEEPALIVE int wasm_get_step(void) { return g_synth.current_step; }
EMSCRIPTEN_KEEPALIVE const char* wasm_get_chord(void) { return g_synth.current_chord_name; }

EMSCRIPTEN_KEEPALIVE int wasm_get_step_active(int s) {
    if (g_synth.key_mode == KEY_MODE_SEQ_EDIT) {
        return g_synth.drum_pattern[g_synth.active_drum_track][s] != 0 ? 1 : 0;
    }
    return (g_synth.chord_pattern[s] != -1) || (g_synth.drum_pattern[DRUM_KICK][s] != 0) ? 1 : 0;
}
