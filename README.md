# pico-relay-choir

Make relays sing. A Raspberry Pi Pico (or Pico 2) drives up to four relays with square waves, one musical voice each (soprano, alto, tenor, bass), and plays tunes on them, chosen from a tiny command line or with the BOOTSEL button. It can also flash an LED for each voice.

It works with anything that responds to a square wave on a GPIO: relays, buzzers or a small speaker via a transistor.

## Warnings

* **Disconnect anything the relay contacts switch** before playing. The contacts open and close hundreds of times a second.
* **Never drive a relay coil straight from a GPIO.** Use a relay board or driver that has its own transistor (or similar) and flyback diode, and powers the coils from a suitable supply.
* **Playing tunes wears relays.** A 440 Hz note operates a relay 440 times a second, so one play of a built-in tune is roughly 10,000 to 40,000 operations per relay. Check that against your relays' rated mechanical life, and don't use relays you can't afford to wear out.
* **Relays and/or your drive hardware** may get warm: do *not* leave this running unattended.

## Hardware

It runs on any Raspberry Pi Pico-family board: Pico, Pico W, Pico 2 or Pico 2 W, or a board of your own with an RP2040 or RP2350. The defaults use only GPIOs that are on the pins of all four Pico boards.

| Voice | Default GPIO |
| :--- | :--- |
| s (soprano) | 12 |
| a (alto) | 14 |
| t (tenor) | 16 |
| b (bass) | 18 |

Change the GPIOs with `RELAY_TUNE_GPIOS` (see [Building](#building)) to suit your board. Each voice needs its own PWM slice. The defaults are on slices 6, 7, 0 and 1, which suits both RP2040 and RP2350. The build stops with a message if a GPIO doesn't exist or two voices share a slice.

### LEDs (optional)

Each voice can also have an LED, which changes state (on to off, or off to on) at each new note in that voice, so you can see each part move: the LEDs of voices that change note together flip together, while a voice holding a note keeps its LED steady. Whether an LED is on or off doesn't matter, only when it changes. They're all off at start-up, and again whenever a tune finishes or is stopped. Each LED is driven high to light it, so wire it, with a series resistor, from its GPIO to ground.

There are no LEDs by default. `RELAY_TUNE_LEDS` gives any or all of the voices one, as `<voice>=<GPIO>` pairs (see [Building](#building)). For example, `-DRELAY_TUNE_LEDS="b=28"` gives just the bass an LED on GPIO 28; [Building for your board](#building-for-your-board) gives every voice one. An LED can't share a GPIO with a voice or with another LED; the build stops with a message if one does.

Choose GPIOs that your board brings out to its pins. On all four Pico boards those are GPIOs 0 to 22 and 26 to 28; the others are used on the board itself.

The simplest choice on a Pico or Pico 2 is the board's own LED, on GPIO 25, which needs no wiring: `-DRELAY_TUNE_LEDS="b=25"` lights it along with the bass. It isn't the default because it doesn't work on a Pico W or Pico 2 W, where that LED is on the wireless chip and GPIO 25 is used by the chip, so don't use GPIO 25 there.

## Building

You need the [Raspberry Pi Pico SDK](https://github.com/raspberrypi/pico-sdk), version 2.1.0 or later, with `PICO_SDK_PATH` set to it.

```
cmake -S . -B build -DPICO_BOARD=pico2
cmake --build build
```

Then copy `build/pico_relay_choir.uf2` to the board in BOOTSEL mode.

Build options:

| Option | Default | |
| :--- | :--- | :--- |
| `PICO_BOARD` | `pico` | The board you have, e.g. `pico`, `pico2`, `pico_w`, `pico2_w`. `pico` is the Pico SDK's own default: this project doesn't set one |
| `RELAY_TUNE_STDIO` | `usb` | Command line on USB (`usb`) or the board's default UART (`uart`, GPIO 0 and 1 on a Pico or Pico 2) |
| `RELAY_TUNE_GPIOS` | `12;14;16;18` | GPIOs for voices s, a, t and b |
| `RELAY_TUNE_IDLE_HIGH` | `OFF` | `ON` makes the outputs rest high, for relay boards with active-low inputs |
| `RELAY_TUNE_LEDS` | none | `<voice>=<GPIO>` for each voice that has an LED, lit when high, e.g. `"b=28"` or `"s=26;t=28"` (see [LEDs](#leds-optional)) |

### Building for your board

Set `PICO_BOARD` to the board you have. For a board of your own, use `pico` if it has an RP2040 or `pico2` if it has an RP2350, and choose GPIOs that it brings out to its pins. Give only the options you want to change: the rest keep their defaults.

For example, a Pico 2 with the voices on their default GPIOs (12, 14, 16 and 18), so no `RELAY_TUNE_GPIOS`, and an LED for each voice on GPIOs 20, 21, 22 and 26, which aren't the default (none):

```
cmake -S . -B build -DPICO_BOARD=pico2 -DRELAY_TUNE_LEDS="s=20;a=21;t=22;b=26"
```

Or a Pico with a UART console and the voices moved to GPIOs 2, 4, 6 and 8, keeping the default of no LEDs, so no `RELAY_TUNE_LEDS`:

```
cmake -S . -B build -DPICO_BOARD=pico -DRELAY_TUNE_STDIO=uart -DRELAY_TUNE_GPIOS="2;4;6;8"
```

## Using it

Open the serial port in a terminal program (115200 baud for the UART), for example `picocom /dev/ttyACM0`, then type `help`. Over the UART you'll see a welcome line at start-up; over USB it's sent before the port opens, so press Enter for a prompt instead.

```
> ls
play merryxmas satb 120 0        # We Wish You a Merry Christmas, 36 s
play cwmrhondda satb 84 0        # Cwm Rhondda, 40 s
> play cwmrhondda
playing Cwm Rhondda (satb) at 84 bpm, +0 semitones
finished after 40.0 s
```

Each line from `ls` is a complete `play` command with the tune's own settings. Copy and paste one, whole or edited: everything from a `#` onwards is ignored.

`play <tune> [voices] [bpm] [semis]` plays a tune:

* `voices`: any of `s`, `a`, `t` and `b`, default all four. `play merryxmas s` plays just the tune.
* `bpm`: tempo in crotchets per minute, 30 to 300. Default: the tune's own.
* `semis`: transposition in semitones from the tune's own pitch, within ±36. Default 0; `-12` plays an octave lower. Notes must stay within 10 Hz to 2 kHz; the lower limit rises to about 12 Hz if the chip is clocked at 200 MHz.

Esc or Ctrl-X stops a tune part-way through.

`help` lists which voices have LEDs. A voice left out of `voices` stays silent and its LED stays off, so `play merryxmas s` flashes only the soprano's.

## Without a serial connection ("headless")

The board's BOOTSEL button can start and stop tunes, with or without a serial connection:

* Press it to play the first tune in full (all voices, at the tune's own tempo and pitch).
* Press it while a tune is playing to stop it.
* Each later press plays the next tune in the list, as if the last one had finished, going back to the first after the last. Adding a tune makes the round longer.

Presses are debounced (100 ms). Holding BOOTSEL down while the board powers up or resets still starts the bootloader, as usual.

## Tunes

* *We Wish You a Merry Christmas*: traditional (West Country), arranged by Arthur Warrell.
* *Cwm Rhondda*: John Hughes (1907).

## Adding tunes

Tunes live in `src/tunes.c`. Each voice is an array of `{ MIDI note number, length in ticks }` pairs, with note 0 for a rest. Each tune gives its title, default tempo, transposition (from the notes as written to how it plays by default) and ticks per crotchet (`ppq`). All the voices of a tune should be the same length. Add a new tune to the `tunes[]` list at the end of the file.

## Licence

Apache License 2.0; see [LICENSE](LICENSE).
