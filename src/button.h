/*
 * Copyright (c) 2026 Raspberry Pi (Trading) Ltd.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef _BUTTON_H
#define _BUTTON_H

#include "pico.h"

#ifdef __cplusplus
extern "C" {
#endif

/** \file button.h
 *  \brief The BOOTSEL button, read as an ordinary debounced button
 */

/*! \brief Polls the BOOTSEL button
 *
 * Returns true once for each new press, after debouncing. Cheap to call often:
 * the button itself is only read every few milliseconds.
 */
bool button_pressed(void);

#ifdef __cplusplus
}
#endif

#endif
