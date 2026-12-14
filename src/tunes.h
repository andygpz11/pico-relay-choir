/*
 * Copyright (c) 2026 Raspberry Pi (Trading) Ltd.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef _TUNES_H
#define _TUNES_H

#include "relay_tune.h"

#ifdef __cplusplus
extern "C" {
#endif

/** \file tunes.h
 *  \brief The built-in tunes
 */

extern const relay_tune_t *const tunes[];
extern const uint tunes_count;

#ifdef __cplusplus
}
#endif

#endif
