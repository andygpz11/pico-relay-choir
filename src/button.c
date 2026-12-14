/*
 * Copyright (c) 2026 Raspberry Pi (Trading) Ltd.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

// Reads BOOTSEL as in the pico-examples picoboard/button example: the button pulls
// the flash chip select low, so float that pin briefly and see whether it's low.

#include "button.h"
#include "pico/stdlib.h"
#include "hardware/sync.h"
#include "hardware/structs/ioqspi.h"
#include "hardware/structs/sio.h"

#define SAMPLE_US 10000     // how often the button is actually read
#define DEBOUNCE_US 100000  // changes this soon after the last one are bounce

#if PICO_RP2040
#define QSPI_CS_BIT (1u << 1)
#else
#define QSPI_CS_BIT SIO_GPIO_HI_IN_QSPI_CSN_BITS
#endif

static bool stable_pressed;
static uint64_t last_change_us;
static uint64_t last_sample_us;

// Runs from RAM with interrupts off: flash can't be read while its chip select floats
static bool __no_inline_not_in_flash_func(bootsel_is_down)(void) {
    const uint cs_index = 1;
    uint32_t flags = save_and_disable_interrupts();
    hw_write_masked(&ioqspi_hw->io[cs_index].ctrl,
                    GPIO_OVERRIDE_LOW << IO_QSPI_GPIO_QSPI_SS_CTRL_OEOVER_LSB,
                    IO_QSPI_GPIO_QSPI_SS_CTRL_OEOVER_BITS);
    for (volatile int i = 0; i < 1000; i++) {
    }
    bool down = !(sio_hw->gpio_hi_in & QSPI_CS_BIT);
    hw_write_masked(&ioqspi_hw->io[cs_index].ctrl,
                    GPIO_OVERRIDE_NORMAL << IO_QSPI_GPIO_QSPI_SS_CTRL_OEOVER_LSB,
                    IO_QSPI_GPIO_QSPI_SS_CTRL_OEOVER_BITS);
    restore_interrupts(flags);
    return down;
}

//----------------------------------------------------------------------------

bool button_pressed(void) {
    uint64_t now = time_us_64();
    if (now - last_sample_us < SAMPLE_US) {
        return false;
    }
    last_sample_us = now;
    bool down = bootsel_is_down();
    if (down == stable_pressed || now - last_change_us < DEBOUNCE_US) {
        return false;
    }
    stable_pressed = down;
    last_change_us = now;
    return down;
}
