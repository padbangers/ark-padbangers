# Padbangers Shortcuts — unofficial firmware for the Befaco ARK

This is a fork of the [official ARK firmware](https://github.com/Befaco/Ark) **1.10** with long-press shortcuts
on four buttons, favorite pages on the encoders and an AUTO function in the oscilloscope. Everything else is the
official 1.10 firmware, unchanged. It is **not** an official Befaco or Tesseract Modular release and is not
supported by them.

| Hold for 0.5 s | Opens |
|---|---|
| MIXER | Compressor (selects the master track, then DEVICE) |
| PROJECT | PROJECT CONFIG › Routing |
| TRACK | TRACK CONFIG |
| DEVICE | DEVICE CONFIG |

- A short press acts at once, exactly as before. The shortcut follows if the button is still held after 0.5 s.
- It only counts when no other button is held. Any other button or encoder event while holding cancels it, so
  combinations such as CONFIG + TRACK stay as they were.
- **Favorites** and **AUTO in the oscilloscope**: see below.
- GLOBAL CONFIG › System Info shows **Firmware Version 1.10 PB3**. The version stored in the EEPROM and in presets
  stays 1.10, so projects and presets behave as with the official firmware.

### Favorites

GLOBAL CONFIG › Favorites (last line) gives each of the four encoders below the screen two pages:
**SHIFT + turn left** and **SHIFT + turn right**, one click. E1 is top left, E2 top right, E3 bottom left, E4 bottom right.

1. Open GLOBAL CONFIG › Favorites and select a line, for example *E1 →*.
2. Turn a right-hand encoder to choose one of 52 pages, or OFF. Press it while turning for steps of 10.
3. Leave the list: the choice is saved in the ARK, not in the project.

SHIFT + click on the encoders stays as in the official firmware (it clears parameter locks and resets macros). A
direction set to OFF turns as always. The four encoders of the control panel are not affected.

### Oscilloscope: AUTO

AUTO adjusts the oscilloscope to the signal and follows it (CONFIG › UTILITIES › Scope). It is off when you open the scope.

1. Choose the input A to F with the top right encoder.
2. Press the **bottom left encoder**: *AUTO* lights up.
3. Time, volts, offset and trigger are set: the wave is centered, fills most of the height and stands still, with one or
   more whole periods on the screen.

- **It follows the signal.** AUTO adjusts again when the signal has not fitted for about half a second: no whole period
  on the screen or more than eight, cut off at the top or bottom, much too small, or off the trigger level. Single notes
  and short changes do not make it jump. If the signal stops, the settings stay.
- **To turn it off**, press the encoder again or turn any encoder. Your own setting then stays. HOLD only pauses AUTO.
- If the channel is off, AUTO turns it on.
- Below about 5 Hz the picture scrolls: from 40 ms/div the scope runs without a trigger, as in the official firmware.
- Slow signals take longer, up to 10 seconds. Signals below about 0.24 V take at least 2 seconds and are not followed. A
  fixed voltage is recognized after 2 seconds and shown relative to 0 V. Very rare, short pulses may not be recognized.

**Install:** download `ARK_padbangers-shortcuts_1.10-pb3.hex` from the
[Releases](https://github.com/padbangers/ark-padbangers/releases) and load it with
[Teensy Loader](https://www.pjrc.com/teensy/loader.html), as described under *Installing the firmware* below.
To go back, install the official firmware with the web updater
at [tesseractmodular.com/ARK](https://tesseractmodular.com/ARK/).

The shortcuts are in `src/UI.h` (block "Padbangers Shortcuts", called from `processUI()` and
`readUserInputs()`), the favorite pages in `src/MenuSystem.h` (`favPages`), AUTO in
`src/scopeUI.h`. Build with
`pio run -e teensy41`. More: [padbangers.com/ark-shortcuts.html](https://padbangers.com/ark-shortcuts.html).

Licensed like the original under the [PolyForm Noncommercial License 1.0.0](LICENSES/PolyForm-Noncommercial-1.0.0.md)
(see [LICENSE.md](LICENSE.md)); for non-commercial use only.

Required Notice: Copyright 2025-2026 Befaco, Tesseract Modular and the ARK contributors (https://www.befaco.org)

---

*The official README follows.*

# [Ark](https://www.befaco.org/ark/)

**Ark** is a 16-track sequencer and synthesizer by Tesseract Modular and Befaco. This repository holds its
firmware source code and hardware schematics, and is the place to report bugs and propose improvements.

<p align="center"><img src="docs/images/ark.jpg" width="80%" alt="The Ark: sequencer panel on the left, synth panel with the screen and the jacks on the right"></p>

> **Just want to update your Ark?** You don't need this repository. Use our web updater at
> **[tesseractmodular.com/ARK](https://tesseractmodular.com/ARK/)**: connect the Ark by USB and follow the steps
> (Chrome or Edge).
>
> This repository is for people who want to study the hardware and the source code.

The latest **[Ark User Manual](https://www.befaco.org/docs/Ark/ARK_user_manual.pdf)** is available here.

## Reporting Bugs & Proposing Enhancements

Whether you’ve found a bug in the module or manual, or you have an idea for an improvement:

1. Go to the [Issues](https://github.com/Befaco/Ark/issues) section of this repository and check whether your issue or proposal has already been reported.
2. Create a new issue, providing clear and detailed instructions on how to reproduce the problem. And what you were expecting to see (or user manual claims).
3. Please submit **one request or bug per issue**, and say which firmware version you are running.

## About Ark

Ark is a collaboration between **Tesseract Modular** and **Befaco**.

Loads of hours, loads of fun, and loads of head-scratching went into getting here. Thanks for enjoying our module! ❤️

## Features

- **16 tracks**, each with its own sound device, a device FX and a step sequencer with p-locks, repeats,
  arpeggiator, euclidean mode and per-track length and division.
- **Devices**
  - Drums: Kick, Bass Drum, Snare, Tom, Cymbal, FM Perc.
  - Synths: Acid, Ladder, Supersaw, Pad, Wavetable, Complex, Modal, Pluck, Bells, Raw Osc, Rubber, Noise.
  - Samples: Sampler (from PSRAM), SD Sampler (streamed from the SD card), Slicer, Granular, Polygrains.
  - CV and MIDI: V/Oct, LFO, Envelope, CV Record, MIDI CC, MIDI Chord.
- **Device FX**: Bit Crusher, Comb Filter, Delay Pan, Stereoizer, Cut, LP Gate, Side Chain, Gater, Saturation,
  Reverb, Ring, Folder, Notch Mod, Freq Shift.
- **Modulation**: LFOs, note and velocity of other tracks, continuous modulation and sample & hold on device
  parameters, p-locks on every step.
- **Scales and chords**: two project scales, chord tracks and quantization.
- **Mixer and routing**: mix, sub and aux buses, compressor, routing matrix to the outputs.
- **MIDI and CV**: TRS MIDI, USB device and USB host; CV inputs and outputs.
- **Tools on the unit**: oscilloscope, tuner, MIDI monitor.
- **Projects and presets** on the SD card, track presets, backup and restore to a USB drive.

## Installing the firmware

To update your Ark, use the web updater at **[tesseractmodular.com/ARK](https://tesseractmodular.com/ARK/)**:
connect the Ark by USB and follow the steps on the page (Chrome or Edge).

To load a firmware you built yourself, or a `.hex` from the [Releases](https://github.com/Befaco/Ark/releases)
page, use [Teensy Loader](https://www.pjrc.com/teensy/loader.html).

A failed update does not damage the Ark: if it stops responding, press the program button on the Teensy and
load the firmware again.

## Web tools

All of them run in the browser and talk to the Ark over USB:

| Tool | What it does |
|---|---|
| [Sample Manager](https://tesseractmodular.com/ARK/samples) | Import, rename, reorder and delete samples |
| [File Manager](https://tesseractmodular.com/ARK/files) | Browse the SD card, upload and download files |
| [Wavetable Converter](https://tesseractmodular.com/ARK/wavetables) | Turn WAV files into wavetables for the Wavetable device |

## Hardware

Schematics of the two boards, in PDF:

- [Core board](docs/hardware/ARK_CORE_V1a.pdf)
- [Control board](docs/hardware/ARK_Control_V1.pdf)

## Credits

**Hardware and software**: the Tesseract Modular and Befaco team.

**Ark's sample library**: David Synth, and Ocean Swift Synthesis (wavetables).

**Beta testers**:

- Alberto (Numerico)
- Alex Theakston (Mylar Melodies)
- Andrew Kuttor
- Espinoza
- Fernando Clemente
- Fredrik Larsson (Krumelur)
- Jon Modular
- Juan Antonio Moreno (Ombracle)
- Juan Valverde (Perla)
- Leos Hort (HRTL)
- Pablo Rizo
- Patricia Usero (Puntalaberinto)

**Third-party code**:

- [PJRC](https://www.pjrc.com/) for the Teensy, its core and the Teensy Audio Library.
- [h4yn0nnym0u5e](https://github.com/h4yn0nnym0u5e) for the dynamic-updates core and Audio library.
- [Mutable Instruments](https://github.com/pichenettes/eurorack) (Émilie Gillet) for Plaits and stmlib, the base
  of several devices and FX.

## Licenses

Ark firmware and tools: [PolyForm Noncommercial 1.0.0](LICENSES/PolyForm-Noncommercial-1.0.0.md). Documentation and
hardware schematics: [CC BY-NC-SA 4.0](LICENSES/CC-BY-NC-SA-4.0.txt). See [LICENSE.md](LICENSE.md) for what you can and
cannot do.
