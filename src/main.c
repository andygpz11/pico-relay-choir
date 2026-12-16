/*
 * Copyright (c) 2026 Raspberry Pi (Trading) Ltd.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

// Plays tunes on relays (or anything else) driven from four GPIOs, one per voice.
// A tiny command line on stdio (USB or UART, chosen at build time) picks the tune.
// Disconnect whatever the relay contacts switch before playing: they will chatter.
//
// NOTE:  This will, eventually, cause your relays to fail.  Please don't do this
// on any hardware you care about and ensure things don't get too hot.

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "pico/stdlib.h"
#include "button.h"
#include "relay_tune.h"
#include "tunes.h"

#ifndef RELAY_TUNE_GPIO_S
#define RELAY_TUNE_GPIO_S 12
#endif
#ifndef RELAY_TUNE_GPIO_A
#define RELAY_TUNE_GPIO_A 14
#endif
#ifndef RELAY_TUNE_GPIO_T
#define RELAY_TUNE_GPIO_T 16
#endif
#ifndef RELAY_TUNE_GPIO_B
#define RELAY_TUNE_GPIO_B 18
#endif
// Each voice's LED, if it has one
#ifndef RELAY_TUNE_LED_GPIO_S
#define RELAY_TUNE_LED_GPIO_S RELAY_TUNE_NO_LED
#endif
#ifndef RELAY_TUNE_LED_GPIO_A
#define RELAY_TUNE_LED_GPIO_A RELAY_TUNE_NO_LED
#endif
#ifndef RELAY_TUNE_LED_GPIO_T
#define RELAY_TUNE_LED_GPIO_T RELAY_TUNE_NO_LED
#endif
#ifndef RELAY_TUNE_LED_GPIO_B
#define RELAY_TUNE_LED_GPIO_B RELAY_TUNE_NO_LED
#endif
#ifndef RELAY_TUNE_IDLE_HIGH
#define RELAY_TUNE_IDLE_HIGH 0
#endif

#define LINE_MAX 80
#define KEY_POLL_US 10000   // how long each wait for a key lasts before checking the button
#define ARGS_MAX 6
#define KEY_CTRL_C 0x03
#define KEY_BACKSPACE 0x08
#define KEY_CTRL_X 0x18
#define KEY_ESC 0x1b
#define KEY_DEL 0x7f

static const uint led_gpios[RELAY_TUNE_VOICE_COUNT] = {
    RELAY_TUNE_LED_GPIO_S, RELAY_TUNE_LED_GPIO_A, RELAY_TUNE_LED_GPIO_T, RELAY_TUNE_LED_GPIO_B,
};

// e.g. "s on GPIO 20, b on GPIO 26", or "none"
static void print_leds(void) {
    bool any = false;
    for (uint i = 0; i < RELAY_TUNE_VOICE_COUNT; i++) {
        if (led_gpios[i] != RELAY_TUNE_NO_LED) {
            printf("%s%c on GPIO %u", any ? ", " : "", RELAY_TUNE_VOICE_NAMES[i], led_gpios[i]);
            any = true;
        }
    }
    printf("%s\n", any ? "" : "none");
}

static void print_help(void) {
    printf("commands:\n"
           "  help                                show this\n"
           "  ls                                  list the tunes as play commands\n"
           "  play <tune> [voices] [bpm] [semis]  play a tune; esc or ctrl-x stops it\n"
           "      voices: any of %s (GPIOs %u, %u, %u, %u), default all\n"
           "      bpm: default the tune's own\n"
           "      semis: transposition from the tune's own pitch, default 0\n"
           "the BOOTSEL button plays the next tune in turn, or stops the one playing\n"
           "each voice's LED, if it has one, changes at each of its notes and is off between tunes\n"
           "LEDs: ",
           RELAY_TUNE_VOICE_NAMES, RELAY_TUNE_GPIO_S, RELAY_TUNE_GPIO_A, RELAY_TUNE_GPIO_T, RELAY_TUNE_GPIO_B);
    print_leds();
}

// One complete play command per tune, ready to copy and paste
static void list_tunes(void) {
    for (uint i = 0; i < tunes_count; i++) {
        const relay_tune_t *t = tunes[i];
        char cmd[LINE_MAX + 1];
        snprintf(cmd, sizeof(cmd), "play %s %s %u 0", t->name, RELAY_TUNE_VOICE_NAMES, t->tempo_bpm);
        printf("%-32s # %s, %.0f s\n", cmd, t->title, relay_tune_duration_s(t));
    }
}

// Whole-string decimal integer; false (with a message) if it isn't one
static bool parse_int(const char *s, const char *what, long *value) {
    char *end;
    *value = strtol(s, &end, 10);
    if (*s == '\0' || *end != '\0') {
        printf("error: %s '%s' is not a number\n", what, s);
        return false;
    }
    return true;
}

// Esc, ctrl-x or a BOOTSEL press stops whatever is sounding
static bool stop_requested(void) {
    int c = getchar_timeout_us(0);
    return c == KEY_ESC || c == KEY_CTRL_X || button_pressed();
}

static void play_tune(const relay_tune_t *tune, const char *voices, long bpm, long semis) {
    printf("playing %s (%s) at %ld bpm, %+ld semitones\n", tune->title, voices, bpm, semis);
    uint64_t start_us = time_us_64();
    relay_tune_result_t result = relay_tune_play(tune, voices, (uint) bpm, (int) semis, stop_requested);
    float secs = (float) (time_us_64() - start_us) / 1e6f;
    if (result == RELAY_TUNE_OK || result == RELAY_TUNE_STOPPED) {
        printf("%s after %.1f s\n", result == RELAY_TUNE_OK ? "finished" : "stopped", secs);
    } else {
        printf("error: %s\n", relay_tune_result_str(result));
    }
}

// Each BOOTSEL press plays the next tune, round and round, whether or not the last one finished
static void play_next(void) {
    static uint next;
    const relay_tune_t *tune = tunes[next];
    next = (next + 1) % tunes_count;
    printf("BOOTSEL: ");
    play_tune(tune, RELAY_TUNE_VOICE_NAMES, tune->tempo_bpm, 0);
}

static void play(int argc, char *argv[]) {
    if (argc < 2 || argc > 5) {
        printf("error: play <tune> [voices] [bpm] [semis]\n");
        return;
    }
    const relay_tune_t *tune = NULL;
    for (uint i = 0; i < tunes_count; i++) {
        if (strcmp(argv[1], tunes[i]->name) == 0) {
            tune = tunes[i];
        }
    }
    if (tune == NULL) {
        printf("error: no tune '%s', see: ls\n", argv[1]);
        return;
    }
    const char *voices = (argc > 2) ? argv[2] : RELAY_TUNE_VOICE_NAMES;
    long bpm = tune->tempo_bpm;
    long semis = 0;
    if (argc > 3 && !parse_int(argv[3], "bpm", &bpm)) {
        return;
    }
    if (argc > 4 && !parse_int(argv[4], "semis", &semis)) {
        return;
    }
    if (bpm < RELAY_TUNE_MIN_BPM || bpm > RELAY_TUNE_MAX_BPM) {
        printf("error: %ld bpm, must be %d-%d\n", bpm, RELAY_TUNE_MIN_BPM, RELAY_TUNE_MAX_BPM);
        return;
    }
    if (semis < -RELAY_TUNE_MAX_SEMITONES || semis > RELAY_TUNE_MAX_SEMITONES) {
        printf("error: %ld semitones, must be within +/-%d\n", semis, RELAY_TUNE_MAX_SEMITONES);
        return;
    }

    play_tune(tune, voices, bpm, semis);
}

static void run_command(char *line) {
    // '#' starts a comment, so lines from ls can be pasted whole
    char *comment = strchr(line, '#');
    if (comment != NULL) {
        *comment = '\0';
    }
    char *argv[ARGS_MAX + 1];
    int argc = 0;
    for (char *tok = strtok(line, " \t"); tok != NULL; tok = strtok(NULL, " \t")) {
        if (argc == ARGS_MAX) {
            printf("error: too many arguments\n");
            return;
        }
        argv[argc++] = tok;
    }
    if (argc == 0) {
        return;
    }
    if (strcmp(argv[0], "help") == 0 || strcmp(argv[0], "?") == 0) {
        print_help();
    } else if (strcmp(argv[0], "ls") == 0) {
        list_tunes();
    } else if (strcmp(argv[0], "play") == 0) {
        play(argc, argv);
    } else {
        printf("error: unknown command '%s', try: help\n", argv[0]);
    }
}

// Reads one line with echo and backspace; ctrl-c abandons it.
// Returns false, abandoning the line, if BOOTSEL is pressed first.
static bool read_line(char *line) {
    uint len = 0;
    while (true) {
        int c = getchar_timeout_us(KEY_POLL_US);
        if (c == PICO_ERROR_TIMEOUT) {
            if (button_pressed()) {
                printf("\n");
                return false;
            }
            continue;
        }
        if (c == '\r' || c == '\n') {
            printf("\n");
            line[len] = '\0';
            return true;
        }
        if (c == KEY_CTRL_C) {
            printf("^C\n> ");
            len = 0;
        } else if (c == KEY_BACKSPACE || c == KEY_DEL) {
            if (len > 0) {
                len--;
                printf("\b \b");
            }
        } else if (c >= ' ' && c < KEY_DEL && len < LINE_MAX) {
            line[len++] = (char) c;
            putchar(c);
        }
    }
}

//----------------------------------------------------------------------------

int main(void) {
    stdio_init_all();
    const uint gpios[RELAY_TUNE_VOICE_COUNT] = {
        RELAY_TUNE_GPIO_S, RELAY_TUNE_GPIO_A, RELAY_TUNE_GPIO_T, RELAY_TUNE_GPIO_B,
    };
    relay_tune_init(gpios, RELAY_TUNE_IDLE_HIGH);
    relay_tune_init_leds(led_gpios);
    printf("\nWelcome to pico-relay-choir: %u tunes, voices %s on GPIOs %u, %u, %u, %u; type help or press BOOTSEL\n",
           tunes_count, RELAY_TUNE_VOICE_NAMES, RELAY_TUNE_GPIO_S, RELAY_TUNE_GPIO_A, RELAY_TUNE_GPIO_T,
           RELAY_TUNE_GPIO_B);

    char line[LINE_MAX + 1];
    while (true) {
        printf("> ");
        if (read_line(line)) {
            run_command(line);
        } else {
            play_next();
        }
    }
}
