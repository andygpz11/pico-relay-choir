/*
 * Copyright (c) 2026 Raspberry Pi (Trading) Ltd.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef _RELAY_TUNE_H
#define _RELAY_TUNE_H

#include "pico.h"

#ifdef __cplusplus
extern "C" {
#endif

/** \file relay_tune.h
 *  \defgroup relay_tune relay_tune
 *  \brief Play tunes as square waves on up to four GPIOs, one per voice
 *
 * Each voice (s, a, t, b) drives one GPIO with a 50% square wave from its own PWM slice.
 * Relays driven this way sing; disconnect anything the contacts switch first.
 * Optionally, each voice also has an LED that changes state at each new note.
 */

#define RELAY_TUNE_MIN_HZ       10
#define RELAY_TUNE_MAX_HZ       2000
#define RELAY_TUNE_MIN_BPM      30
#define RELAY_TUNE_MAX_BPM      300
#define RELAY_TUNE_MAX_SEMITONES 36
#define RELAY_TUNE_VOICE_NAMES  "satb"
#define RELAY_TUNE_VOICE_COUNT  4
#define RELAY_TUNE_NO_LED       0xffffffffu   ///< a voice without an LED, see \ref relay_tune_init_leds

/*! \brief One note of a voice
 *  \ingroup relay_tune
 */
typedef struct {
    uint8_t midi;   ///< MIDI note number, 0 for a rest
    uint8_t ticks;  ///< length, in ticks of the tune's \ref relay_tune_t.ppq
} relay_tune_note_t;

/*! \brief One voice of a tune
 *  \ingroup relay_tune
 */
typedef struct {
    char name;                       ///< 's', 'a', 't' or 'b'
    const relay_tune_note_t *notes;
    uint16_t count;
} relay_tune_voice_t;

/*! \brief A tune of up to four voices
 *  \ingroup relay_tune
 */
typedef struct {
    const char *name;                ///< short name, used by the CLI
    const char *title;
    uint16_t tempo_bpm;              ///< default tempo, crotchets per minute
    int8_t transpose;                ///< semitones added to every note, before play's own
    uint8_t ppq;                     ///< ticks per crotchet
    const relay_tune_voice_t *voices;
    uint8_t voice_count;
} relay_tune_t;

/*! \brief Result of \ref relay_tune_play
 *  \ingroup relay_tune
 */
typedef enum {
    RELAY_TUNE_OK,
    RELAY_TUNE_STOPPED,              ///< the stop callback returned true
    RELAY_TUNE_ERR_BPM,
    RELAY_TUNE_ERR_SEMITONES,
    RELAY_TUNE_ERR_VOICE_UNKNOWN,    ///< none given, or not one of s, a, t, b
    RELAY_TUNE_ERR_VOICE_TWICE,
    RELAY_TUNE_ERR_VOICE_MISSING,    ///< the tune has no such voice
    RELAY_TUNE_ERR_RANGE,            ///< a note would fall outside the playable range, see \ref relay_tune_play
} relay_tune_result_t;

/*! \brief Callback polled while a tune plays; return true to stop it
 *  \ingroup relay_tune
 */
typedef bool (*relay_tune_stop_fn)(void);

/*! \brief Set up the voice GPIOs, all driven to their idle level
 *  \ingroup relay_tune
 *
 * Panics if a GPIO doesn't exist or two voices share a PWM slice.
 * \param gpios GPIO for each voice, in s, a, t, b order
 * \param idle_high true if the outputs rest high, e.g. for active-low relay boards
 */
void relay_tune_init(const uint gpios[RELAY_TUNE_VOICE_COUNT], bool idle_high);

/*! \brief Give voices LEDs, each changing state at each of its voice's notes and off otherwise
 *  \ingroup relay_tune
 *
 * Optional; call after \ref relay_tune_init. The LEDs are driven high to light them.
 * Panics if a GPIO doesn't exist, is given twice or is one of the voices' own.
 * \param gpios LED GPIO for each voice, in s, a, t, b order, or \ref RELAY_TUNE_NO_LED for none
 */
void relay_tune_init_leds(const uint gpios[RELAY_TUNE_VOICE_COUNT]);

/*! \brief Play a tune, returning when it ends or is stopped
 *  \ingroup relay_tune
 *
 * All notes are checked before anything plays. They must lie within \ref RELAY_TUNE_MIN_HZ to
 * \ref RELAY_TUNE_MAX_HZ, and above the PWM's lowest at the current clock (about 12 Hz at 200 MHz).
 * \param tune the tune
 * \param voices which voices to play, any of "satb"
 * \param bpm tempo, \ref RELAY_TUNE_MIN_BPM to \ref RELAY_TUNE_MAX_BPM
 * \param semitones transposition on top of the tune's own, within +/- \ref RELAY_TUNE_MAX_SEMITONES
 * \param stop polled while playing, may be NULL
 * All the LEDs (see \ref relay_tune_init_leds) are off when it returns.
 * \return \ref RELAY_TUNE_OK, \ref RELAY_TUNE_STOPPED or the reason it couldn't play
 */
relay_tune_result_t relay_tune_play(const relay_tune_t *tune, const char *voices, uint bpm, int semitones,
                                    relay_tune_stop_fn stop);

/*! \brief A short description of a \ref relay_tune_result_t
 *  \ingroup relay_tune
 */
const char *relay_tune_result_str(relay_tune_result_t result);

/*! \brief How long a tune lasts at its own tempo, in seconds
 *  \ingroup relay_tune
 *
 * Counts the first voice only, so all voices should be the same length.
 */
float relay_tune_duration_s(const relay_tune_t *tune);

#ifdef __cplusplus
}
#endif

#endif
