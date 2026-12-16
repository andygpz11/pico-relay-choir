# Copyright (c) 2026 Raspberry Pi (Trading) Ltd.
#
# SPDX-License-Identifier: Apache-2.0

cmake_minimum_required(VERSION 3.13)

include(pico_sdk_import.cmake)

project(pico_relay_choir C CXX ASM)
set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 17)

pico_sdk_init()

set(RELAY_TUNE_STDIO "usb" CACHE STRING "Console for the command line: usb or uart")
set_property(CACHE RELAY_TUNE_STDIO PROPERTY STRINGS usb uart)
# Default GPIOs (and so PWM slices) suit any Pico board; change them to suit yours
set(RELAY_TUNE_GPIOS "12;14;16;18" CACHE STRING "GPIOs for voices s;a;t;b, each on its own PWM slice")
option(RELAY_TUNE_IDLE_HIGH "Outputs rest high, e.g. for active-low relay boards" OFF)
# No LEDs by default; any voices may have one
set(RELAY_TUNE_LEDS "" CACHE STRING "LEDs as <voice>=<GPIO> pairs, e.g. b=28; empty for none")

list(LENGTH RELAY_TUNE_GPIOS gpio_count)
if (NOT gpio_count EQUAL 4)
    message(FATAL_ERROR "RELAY_TUNE_GPIOS needs 4 GPIOs (s;a;t;b), got '${RELAY_TUNE_GPIOS}'")
endif()
# Each GPIO must exist and have a PWM slice to itself (same mapping as the SDK's PWM_GPIO_SLICE_NUM)
if (PICO_PLATFORM STREQUAL "rp2040")
    set(gpio_max 29)
else()
    set(gpio_max 47)
endif()
set(slices_used "")
foreach (gpio IN LISTS RELAY_TUNE_GPIOS)
    if (NOT gpio MATCHES "^[0-9]+$" OR gpio GREATER gpio_max)
        message(FATAL_ERROR "RELAY_TUNE_GPIOS: '${gpio}' is not a GPIO on ${PICO_PLATFORM} (0 to ${gpio_max})")
    endif()
    if (gpio LESS 32)
        math(EXPR slice "(${gpio} >> 1) & 7")
    else()
        math(EXPR slice "8 + ((${gpio} >> 1) & 3)")
    endif()
    if (slice IN_LIST slices_used)
        message(FATAL_ERROR "RELAY_TUNE_GPIOS: GPIO ${gpio} is on PWM slice ${slice}, already used by another voice")
    endif()
    list(APPEND slices_used ${slice})
endforeach()
list(GET RELAY_TUNE_GPIOS 0 gpio_s)
list(GET RELAY_TUNE_GPIOS 1 gpio_a)
list(GET RELAY_TUNE_GPIOS 2 gpio_t)
list(GET RELAY_TUNE_GPIOS 3 gpio_b)

set(led_definitions "")
set(leds_voices "")
set(leds_gpios "")
foreach (led IN LISTS RELAY_TUNE_LEDS)
    if (NOT led MATCHES "^([satb])=([0-9]+)$")
        message(FATAL_ERROR "RELAY_TUNE_LEDS: '${led}' isn't <voice>=<GPIO>, with voice one of s, a, t, b")
    endif()
    set(voice ${CMAKE_MATCH_1})
    set(gpio ${CMAKE_MATCH_2})
    if (gpio GREATER gpio_max)
        message(FATAL_ERROR "RELAY_TUNE_LEDS: '${gpio}' is not a GPIO on ${PICO_PLATFORM} (0 to ${gpio_max})")
    endif()
    if (voice IN_LIST leds_voices)
        message(FATAL_ERROR "RELAY_TUNE_LEDS: voice ${voice} has two LEDs")
    endif()
    if (gpio IN_LIST RELAY_TUNE_GPIOS OR gpio IN_LIST leds_gpios)
        message(FATAL_ERROR "RELAY_TUNE_LEDS: GPIO ${gpio} is used twice, or is also a voice's GPIO")
    endif()
    list(APPEND leds_voices ${voice})
    list(APPEND leds_gpios ${gpio})
    string(TOUPPER ${voice} voice)
    list(APPEND led_definitions RELAY_TUNE_LED_GPIO_${voice}=${gpio})
endforeach()

set(relay_tune_sources
    src/button.c
    src/main.c
    src/relay_tune.c
    src/tunes.c
)
add_executable(pico_relay_choir ${relay_tune_sources})

# Warnings for this project's own files only, not the SDK's
set_source_files_properties(${relay_tune_sources} PROPERTIES COMPILE_OPTIONS "-Wall;-Wextra")

target_compile_definitions(pico_relay_choir PRIVATE
    RELAY_TUNE_GPIO_S=${gpio_s}
    RELAY_TUNE_GPIO_A=${gpio_a}
    RELAY_TUNE_GPIO_T=${gpio_t}
    RELAY_TUNE_GPIO_B=${gpio_b}
    RELAY_TUNE_IDLE_HIGH=$<BOOL:${RELAY_TUNE_IDLE_HIGH}>
    ${led_definitions}
)

target_link_libraries(pico_relay_choir
    pico_stdlib
    hardware_clocks
    hardware_pwm
)

if (RELAY_TUNE_STDIO STREQUAL "usb")
    pico_enable_stdio_usb(pico_relay_choir 1)
    pico_enable_stdio_uart(pico_relay_choir 0)
elseif (RELAY_TUNE_STDIO STREQUAL "uart")
    pico_enable_stdio_usb(pico_relay_choir 0)
    pico_enable_stdio_uart(pico_relay_choir 1)
else()
    message(FATAL_ERROR "RELAY_TUNE_STDIO must be usb or uart, got '${RELAY_TUNE_STDIO}'")
endif()
message(STATUS "pico_relay_choir: console ${RELAY_TUNE_STDIO}, GPIOs s;a;t;b = ${RELAY_TUNE_GPIOS}, "
               "idle high ${RELAY_TUNE_IDLE_HIGH}, LEDs '${RELAY_TUNE_LEDS}'")

pico_add_extra_outputs(pico_relay_choir)
