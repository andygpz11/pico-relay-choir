/*
 * Copyright (c) 2026 Raspberry Pi (Trading) Ltd.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include <math.h>
#include <string.h>

#include "relay_tune.h"
#include "pico/stdlib.h"
#include "hardware/clocks.h"
#include "hardware/pwm.h"

// Silence before a repeated pitch, so it's heard as a new note
#define REPEAT_GAP_US 30000
// Largest PWM clock divider, 255 + 15/16, in 1/16ths
#define DIV16_MAX 4095

typedef struct {
    const relay_tune_voice_t *voice;
    uint gpio;
    uint led;              // LED GPIO, or RELAY_TUNE_NO_LED
    uint idx;              // the next note to start
    uint64_t next_us;      // when this voice's next action is due
    uint64_t note_end_us;
    bool gap_next;         // the next action silences a repeated pitch
    bool done;
} voice_state_t;

static uint voice_gpios[RELAY_TUNE_VOICE_COUNT];
static bool outputs_idle_high;
static uint led_gpios[RELAY_TUNE_VOICE_COUNT] = {
    RELAY_TUNE_NO_LED, RELAY_TUNE_NO_LED, RELAY_TUNE_NO_LED, RELAY_TUNE_NO_LED,
};

// Equal temperament, A4 = 440 Hz
static float midi_to_hz(int midi) {
    return 440.0f * powf(2.0f, (float) (midi - 69) / 12.0f);
}

// Lowest note the PWM can make at the current system clock
static float pwm_min_hz(void) {
    return (float) clock_get_hz(clk_sys) * 16.0f / ((float) DIV16_MAX * 65536.0f);
}

static void tone_start(uint gpio, float hz) {
    uint slice = pwm_gpio_to_slice_num(gpio);
    float sys_hz = (float) clock_get_hz(clk_sys);

    // Smallest divider (in 1/16ths) that keeps the 16-bit counter in range
    uint32_t div16 = (uint32_t) ceilf(sys_hz * 16.0f / (hz * 65536.0f));
    if (div16 < 16) {
        div16 = 16;
    }
    if (div16 > DIV16_MAX) {
        panic("relay_tune: %.1f Hz is below the PWM's lowest, %.1f Hz", (double) hz, (double) pwm_min_hz());
    }
    uint32_t top = (uint32_t) lroundf(sys_hz * 16.0f / ((float) div16 * hz)) - 1;

    pwm_set_enabled(slice, false);
    pwm_set_clkdiv_int_frac4(slice, (uint8_t) (div16 >> 4), (uint8_t) (div16 & 0xf));
    pwm_set_wrap(slice, (uint16_t) top);
    pwm_set_counter(slice, 0);
    pwm_set_gpio_level(gpio, (uint16_t) ((top + 1) / 2));
    gpio_set_function(gpio, GPIO_FUNC_PWM);
    pwm_set_enabled(slice, true);
}

// Hands the GPIO back to SIO at its idle level
static void tone_stop(uint gpio) {
    gpio_put(gpio, outputs_idle_high);
    gpio_set_function(gpio, GPIO_FUNC_SIO);
    pwm_set_enabled(pwm_gpio_to_slice_num(gpio), false);
}

static void leds_off(void) {
    for (uint i = 0; i < RELAY_TUNE_VOICE_COUNT; i++) {
        if (led_gpios[i] != RELAY_TUNE_NO_LED) {
            gpio_put(led_gpios[i], false);
        }
    }
}

static const relay_tune_voice_t *find_voice(const relay_tune_t *tune, char name) {
    for (uint i = 0; i < tune->voice_count; i++) {
        if (tune->voices[i].name == name) {
            return &tune->voices[i];
        }
    }
    return NULL;
}

// Waits until t (us since boot); returns true if asked to stop
static bool wait_until(uint64_t t, relay_tune_stop_fn stop) {
    absolute_time_t until = from_us_since_boot(t);
    while (!time_reached(until)) {
        if (stop != NULL && stop()) {
            return true;
        }
    }
    return false;
}

// Fills vs[] for the named voices, checking every note is playable
static relay_tune_result_t setup_voices(const relay_tune_t *tune, const char *names, int semitones,
                                        voice_state_t *vs, uint *count) {
    if (names == NULL || *names == '\0') {
        return RELAY_TUNE_ERR_VOICE_UNKNOWN;
    }
    float min_hz = pwm_min_hz();
    if (min_hz < RELAY_TUNE_MIN_HZ) {
        min_hz = RELAY_TUNE_MIN_HZ;
    }
    uint n = 0;
    for (const char *c = names; *c != '\0'; c++) {
        const char *slot = strchr(RELAY_TUNE_VOICE_NAMES, *c);
        if (slot == NULL) {
            return RELAY_TUNE_ERR_VOICE_UNKNOWN;
        }
        uint index = (uint) (slot - RELAY_TUNE_VOICE_NAMES);
        uint gpio = voice_gpios[index];
        for (uint i = 0; i < n; i++) {
            if (vs[i].gpio == gpio) {
                return RELAY_TUNE_ERR_VOICE_TWICE;
            }
        }
        const relay_tune_voice_t *voice = find_voice(tune, *c);
        if (voice == NULL) {
            return RELAY_TUNE_ERR_VOICE_MISSING;
        }
        for (uint i = 0; i < voice->count; i++) {
            if (voice->notes[i].midi == 0) {
                continue;
            }
            float hz = midi_to_hz(voice->notes[i].midi + semitones);
            if (hz < min_hz || hz > RELAY_TUNE_MAX_HZ) {
                return RELAY_TUNE_ERR_RANGE;
            }
        }
        vs[n++] = (voice_state_t) {
                .voice = voice,
                .gpio = gpio,
                .led = led_gpios[index],
        };
    }
    *count = n;
    return RELAY_TUNE_OK;
}

//----------------------------------------------------------------------------

void relay_tune_init(const uint gpios[RELAY_TUNE_VOICE_COUNT], bool idle_high) {
    outputs_idle_high = idle_high;
    for (uint i = 0; i < RELAY_TUNE_VOICE_COUNT; i++) {
        if (gpios[i] >= NUM_BANK0_GPIOS) {
            panic("relay_tune: there is no GPIO %u", gpios[i]);
        }
        for (uint j = 0; j < i; j++) {
            if (pwm_gpio_to_slice_num(gpios[i]) == pwm_gpio_to_slice_num(gpios[j])) {
                panic("relay_tune: GPIOs %u and %u share a PWM slice", gpios[j], gpios[i]);
            }
        }
        voice_gpios[i] = gpios[i];
        gpio_init(gpios[i]);
        gpio_put(gpios[i], idle_high);
        gpio_set_dir(gpios[i], GPIO_OUT);
    }
}

void relay_tune_init_leds(const uint gpios[RELAY_TUNE_VOICE_COUNT]) {
    for (uint i = 0; i < RELAY_TUNE_VOICE_COUNT; i++) {
        led_gpios[i] = gpios[i];
        if (gpios[i] == RELAY_TUNE_NO_LED) {
            continue;
        }
        if (gpios[i] >= NUM_BANK0_GPIOS) {
            panic("relay_tune: there is no GPIO %u for an LED", gpios[i]);
        }
        for (uint j = 0; j < RELAY_TUNE_VOICE_COUNT; j++) {
            if (gpios[i] == voice_gpios[j] || (j < i && gpios[i] == gpios[j])) {
                panic("relay_tune: LED GPIO %u is used twice, or is also a voice's", gpios[i]);
            }
        }
        gpio_init(gpios[i]);
        gpio_put(gpios[i], false);
        gpio_set_dir(gpios[i], GPIO_OUT);
    }
}

relay_tune_result_t relay_tune_play(const relay_tune_t *tune, const char *voices, uint bpm, int semitones,
                                    relay_tune_stop_fn stop) {
    if (bpm < RELAY_TUNE_MIN_BPM || bpm > RELAY_TUNE_MAX_BPM) {
        return RELAY_TUNE_ERR_BPM;
    }
    if (semitones < -RELAY_TUNE_MAX_SEMITONES || semitones > RELAY_TUNE_MAX_SEMITONES) {
        return RELAY_TUNE_ERR_SEMITONES;
    }
    voice_state_t vs[RELAY_TUNE_VOICE_COUNT];
    uint count;
    semitones += tune->transpose;
    relay_tune_result_t result = setup_voices(tune, voices, semitones, vs, &count);
    if (result != RELAY_TUNE_OK) {
        return result;
    }

    uint64_t us_per_tick = 60000000ull / ((uint64_t) bpm * tune->ppq);
    uint64_t start_us = time_us_64() + 1000;
    for (uint i = 0; i < count; i++) {
        vs[i].next_us = start_us;
    }

    uint active = count;
    while (active > 0) {
        voice_state_t *v = NULL;
        for (uint i = 0; i < count; i++) {
            if (!vs[i].done && (v == NULL || vs[i].next_us < v->next_us)) {
                v = &vs[i];
            }
        }
        if (wait_until(v->next_us, stop)) {
            result = RELAY_TUNE_STOPPED;
            break;
        }
        if (v->gap_next) {
            tone_stop(v->gpio);
            v->gap_next = false;
            v->next_us = v->note_end_us;
            continue;
        }
        if (v->idx >= v->voice->count) {
            tone_stop(v->gpio);
            v->done = true;
            active--;
            continue;
        }

        const relay_tune_note_t *note = &v->voice->notes[v->idx++];
        uint64_t len_us = note->ticks * us_per_tick;
        if (note->midi == 0) {
            tone_stop(v->gpio);
        } else {
            tone_start(v->gpio, midi_to_hz(note->midi + semitones));
            if (v->led != RELAY_TUNE_NO_LED) {
                gpio_put(v->led, !gpio_get_out_level(v->led));
            }
        }
        v->note_end_us = v->next_us + len_us;
        v->next_us = v->note_end_us;

        if (note->midi != 0 && v->idx < v->voice->count && v->voice->notes[v->idx].midi == note->midi) {
            uint64_t gap_us = (len_us / 4 < REPEAT_GAP_US) ? len_us / 4 : REPEAT_GAP_US;
            v->next_us = v->note_end_us - gap_us;
            v->gap_next = true;
        }
    }

    for (uint i = 0; i < count; i++) {
        tone_stop(vs[i].gpio);
    }
    leds_off();
    return result;
}

const char *relay_tune_result_str(relay_tune_result_t result) {
    switch (result) {
        case RELAY_TUNE_OK:
            return "ok";
        case RELAY_TUNE_STOPPED:
            return "stopped";
        case RELAY_TUNE_ERR_BPM:
            return "tempo out of range";
        case RELAY_TUNE_ERR_SEMITONES:
            return "transposition out of range";
        case RELAY_TUNE_ERR_VOICE_UNKNOWN:
            return "no voices or an unknown one, use any of " RELAY_TUNE_VOICE_NAMES;
        case RELAY_TUNE_ERR_VOICE_TWICE:
            return "voice given twice";
        case RELAY_TUNE_ERR_VOICE_MISSING:
            return "the tune has no such voice";
        case RELAY_TUNE_ERR_RANGE:
            return "a note would be outside the playable range";
    }
    return "unknown result";
}

float relay_tune_duration_s(const relay_tune_t *tune) {
    uint32_t ticks = 0;
    for (uint i = 0; i < tune->voices[0].count; i++) {
        ticks += tune->voices[0].notes[i].ticks;
    }
    return (float) ticks * 60.0f / ((float) tune->tempo_bpm * (float) tune->ppq);
}
