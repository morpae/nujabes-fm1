#include "fm1_hal.h"
#include "nujabes_dsp.h"
#include <stdio.h>

#define AUDIO_BUF_FRAMES 128
static int16_t audio_buffer[AUDIO_BUF_FRAMES * 2];

static void audio_dma_callback(int16_t *buf, uint32_t frames) {
    nujabes_process_audio(buf, frames);
}

static void render_oled_ui(void) {
    oled_clear();

    char header[32];
    snprintf(header, sizeof(header), "NUJABES %3dBPM %s",
             g_synth.bpm, g_synth.playing ? ">" : "||");
    oled_draw_string(0, 0, header, 1);

    char params[32];
    snprintf(params, sizeof(params), "FLT:%2d%% SWG:%2d%% LF:%2d%%",
             (int)(g_synth.cutoff * 100),
             (int)(g_synth.swing * 100),
             (int)(g_synth.lofi_amount * 100));
    oled_draw_string(0, 12, params, 1);

    const char *mode_str = (g_synth.key_mode == KEY_MODE_JAZZ_CHORDS) ? "CHORD" :
                           (g_synth.key_mode == KEY_MODE_NOTES)       ? "NOTES" : "DRUMS";
    char chord_line[32];
    snprintf(chord_line, sizeof(chord_line), "[%s] %s", mode_str, g_synth.current_chord_name);
    oled_draw_string(0, 26, chord_line, 2);

    for (int s = 0; s < 16; s++) {
        int x = s * 8;
        int y = 50;

        if (s == g_synth.current_step && g_synth.playing) {
            oled_fill_rect(x + 1, y - 4, 6, 2);
        }

        bool has_event = false;
        if (g_synth.key_mode == KEY_MODE_SEQ_EDIT) {
            has_event = g_synth.drum_pattern[g_synth.active_drum_track][s] != 0;
        } else {
            has_event = (g_synth.chord_pattern[s] != -1) ||
                        (g_synth.drum_pattern[DRUM_KICK][s] != 0);
        }

        if (has_event) {
            oled_fill_rect(x + 1, y, 6, 10);
        } else {
            oled_draw_rect(x + 1, y, 6, 10);
        }
    }

    int meter_h = (int)(g_synth.output_peak * 12.0f);
    if (meter_h > 12) meter_h = 12;
    oled_fill_rect(124, 12 - meter_h, 3, meter_h);

    oled_update();
}

static void handle_controls(void) {
    int8_t enc0 = fm1_get_encoder_delta(0);
    int8_t enc1 = fm1_get_encoder_delta(1);
    int8_t enc2 = fm1_get_encoder_delta(2);
    int8_t enc3 = fm1_get_encoder_delta(3);

    if (enc0 != 0) {
        g_synth.cutoff += enc0 * 0.03f;
        if (g_synth.cutoff < 0.05f) g_synth.cutoff = 0.05f;
        if (g_synth.cutoff > 1.00f) g_synth.cutoff = 1.00f;
    }
    if (enc1 != 0) {
        g_synth.swing += enc1 * 0.01f;
        if (g_synth.swing < 0.50f) g_synth.swing = 0.50f;
        if (g_synth.swing > 0.72f) g_synth.swing = 0.72f;
    }
    if (enc2 != 0) {
        g_synth.lofi_amount += enc2 * 0.04f;
        if (g_synth.lofi_amount < 0.0f) g_synth.lofi_amount = 0.0f;
        if (g_synth.lofi_amount > 1.0f) g_synth.lofi_amount = 1.0f;
    }
    if (enc3 != 0) {
        int new_bpm = (int)g_synth.bpm + enc3;
        if (new_bpm < 65) new_bpm = 65;
        if (new_bpm > 120) new_bpm = 120;
        g_synth.bpm = (uint16_t)new_bpm;
    }

    if (fm1_button_just_pressed(BTN_PLAY)) {
        g_synth.playing = !g_synth.playing;
        if (g_synth.playing) {
            g_synth.current_step = 0;
            g_synth.sample_counter = 0;
        }
    }

    if (fm1_button_just_pressed(BTN_MODE)) {
        g_synth.key_mode = (g_synth.key_mode + 1) % 3;
    }

    if (fm1_button_just_pressed(BTN_ENC1)) {
        g_synth.active_drum_track = (g_synth.active_drum_track + 1) % DRUM_COUNT;
    }

    for (uint8_t k = 0; k < 16; k++) {
        if (fm1_key_just_pressed(k)) {
            if (g_synth.key_mode == KEY_MODE_SEQ_EDIT) {
                uint8_t *step_val = &g_synth.drum_pattern[g_synth.active_drum_track][k];
                *step_val = (*step_val == 0) ? 1 : 0;
            } else {
                nujabes_note_on(k);
            }
        }
        if (fm1_key_just_released(k)) {
            if (g_synth.key_mode != KEY_MODE_SEQ_EDIT) {
                nujabes_note_off(k);
            }
        }
    }
}

int app_main(void) {
    fm1_hal_init();
    nujabes_init();

    fm1_audio_start(SAMPLE_RATE, audio_buffer, AUDIO_BUF_FRAMES, audio_dma_callback);

    while (1) {
        fm1_hal_poll();
        handle_controls();
        render_oled_ui();
        fm1_delay_ms(16);
    }

    return 0;
}
