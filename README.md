# Top-Load Washing Machine Controller

Firmware for an STM32-based controller that runs a fully automatic top-load washing machine: it fills the tub using a water-level sensor, agitates the drum in alternating directions, drains, spins, and repeats for several rounds. Progress and errors are shown on a two-digit 7-segment display.

> **Status:** prototype. This drives a motor, a pump and a water valve on mains power. Read [Safety](#safety) and [Known issues](#known-issues) before using it.

## Features

- **Wash programs**: 5, 10 or 15 minutes (2, 3 or 4 rounds).
- **Spin-only mode**: drain and spin for 5 minutes.
- **Automatic water level** from a frequency-output pressure sensor (60 %, 80 %, 100 % depending on the round).
- **Agitation**: motor alternates left/right with pauses, timed per round.
- **Drain and spin** after each round, with a pulsed spin.
- **Lid/door sensor**: opening the lid during spin or drain stops the machine and raises an error.
- **State saved to EEPROM** (AT24C04) so progress survives a power loss.
- **Error codes** with buzzer alarm (see table below).

## Hardware

| Part | Notes |
|---|---|
| MCU | STM32F103 (Blue Pill) with STM32duino |
| Display | 2 digits, common anode, driven by two chained 74HC595 shift registers |
| Memory | AT24C04 I2C EEPROM, address `0x50` |
| Water level sensor | Frequency output into TIM3 input capture (valid range 15-30 kHz) |
| Outputs | Motor left, motor right, drain pump, water solenoid (relay/triac drivers) |
| Inputs | Power, Program, Start/Pause, Spin, Door |
| Buzzer | Active piezo |

### Pin mapping

| Function | Pin |
|---|---|
| Shift register latch / clock / data | PA4 / PA5 (SCK) / PA7 (MOSI) |
| Water level sensor input | PA6 (TIM3 CH1) |
| Motor left / right | PA0 / PA1 |
| Drain pump | PA2 |
| Water solenoid | PA3 |
| Buzzer | PB1 |
| Power button | PB6 |
| Start / Pause button | PB5 |
| Program button | PB4 |
| Spin button | PB3 |
| Door sensor | PB7 |
| EEPROM I2C | Wire default pins |

> PB3 and PB4 are JTAG pins and PB6 / PB7 are the default I2C1 pins on a Blue Pill. See [Known issues](#known-issues).

### Water level thresholds (sensor frequency)

| Level | Frequency |
|---|---|
| Empty | 25000 Hz |
| 30 % | 24500 Hz |
| 60 % | 24000 Hz |
| 80 % | 23500 Hz |
| 100 % | 22000 Hz |

Frequency falls as the water level rises. Thresholds are in `wm_config.h`; calibrate them for your sensor.

## Project layout

```
firmware/TopLoadWashingMachine/
├── TopLoadWashingMachine.ino   main logic and state machine
├── wm_config.h                 pins, constants, state struct, globals
├── wm_display.h                7-segment patterns and display helpers
└── wm_storage.h                EEPROM load/save
```

## Build and upload

1. Install the Arduino IDE and **STM32duino** ("STM32 MCU based boards").
2. Install these libraries:
   - **ShiftRegister74HC595** (the non-templated version, called as `ShiftRegister74HC595 sr(2, data, clock, latch)`)
   - **AT24C04** library providing `at24c04.h`
3. Select **Generic STM32F103C series**, your chip variant and an upload method.
4. Open `firmware/TopLoadWashingMachine/TopLoadWashingMachine.ino` and upload.

## Operation

1. Press **Power**. The display shows the selected minutes (10 by default).
2. Press **Program** to cycle 10 → 5 → 15 minutes.
3. Press **Start/Pause**. A cycle of fill → wash → drain → spin repeats for each round. Press again to pause.
4. For spin only, press **Spin** then **Start**.
5. Press **Power** to switch off and reset.

Buttons have a 1 second debounce, so press once and wait.

### Error codes

| Display | Meaning |
|---|---|
| E0 | EEPROM error |
| E1 | Water level sensor signal missing or out of range |
| E2 | Water did not reach the level within 8 minutes (solenoid/valve) |
| E3 | Tub did not drain within 8 minutes (pump) |
| E4 | Lid open during spin or drain |

## Safety behaviour

- The lid sensor is polled on every loop pass. If it opens during spin, drain or spin-only mode, outputs switch off immediately and E4 is shown. Closing the lid resumes the interrupted cycle.
- A cycle cannot be started while the lid is open.
- After a power loss the machine restores its progress but does **not** restart by itself. Press Start to continue.
- If the water level sensor signal disappears for more than 3 seconds while running, E1 is raised.
- Errors stay latched until the sensor recovers (E1) or the Power button is cycled. A valid sensor reading no longer clears unrelated errors.
- The EEPROM is written only when the state has changed, from the main loop only.

## Known issues

Hardware-dependent items that still need checking on your board:

1. **Possible pin conflicts**: PB6 / PB7 (power, door) are the default I2C pins used by the EEPROM, and PB3 / PB4 are JTAG pins.
2. **Input mode**: buttons use `INPUT_PULLDOWN` but are read as active-LOW on a falling edge, so they need a stronger external pull-up. `INPUT_PULLUP` is cleaner if your wiring allows.
3. Error handling uses blocking `delay()`, pausing the loop for 1 s at a time.
4. The lid is not monitored during fill and agitation, only during drain and spin.

## Changelog

- Fixed: lid-open error could never clear in normal wash mode.
- Fixed: sensor interrupt cleared every error type.
- Fixed: EEPROM written from an interrupt and every 5 s even when idle.
- Fixed: cycle auto-resumed after power loss without checking the lid.
- Fixed: rejected button presses fired later; debounce is now 300 ms and the lid is not debounced.
- Fixed: stale sensor value used when the signal disappeared.
- Fixed: a 15 minute cycle was cancelled after reload because 4 rounds was rejected as invalid; added proper bounds checks and guarded per-round time underflow.

## Safety

This project switches mains voltage and controls a spinning drum. Use properly rated, isolated drivers, keep mains and logic wiring separated, fuse the supply, and ensure the lid switch also cuts motor power in hardware. Do not leave a prototype running unattended. You build and use it at your own risk.

## License

[MIT](LICENSE) © Hassaan Ahmad

## Author

Hassaan Hamd, mrmhthegreat@gmail.com
