# Befaco ARK Padbangers Firmware (unofficial)

**More pictures, details and the download: [padbangers.com/befaco-ark-firmware.html](https://padbangers.com/befaco-ark-firmware.html)** · [All releases](https://github.com/padbangers/ark-padbangers/releases)

<p align="center"><img src="docs/images/padbangers/devices.webp" width="80%" alt="The two new devices on the ARK screen: LOOP and TEXTURE"></p>

This is a fork of the [official ARK firmware](https://github.com/Befaco/Ark) **1.10** with long-press shortcuts
on five buttons, favorite pages on the encoders, an AUTO function in the oscilloscope, a sample browser, two new
devices, LOOP and TEXTURE, an ENVELOPE that can loop, and recording: loops as samples and CV into patterns. Everything else is the official 1.10 firmware, unchanged. It is **not** an official Befaco or
Tesseract Modular release and is not supported by them.

<p align="center"><img src="docs/images/padbangers/shortcuts.webp" width="80%" alt="Hold MIXER, PROJECT, TRACK, DEVICE or REC for half a second, with the page each one opens"></p>

| Hold for 0.5 s | Opens |
|---|---|
| MIXER | Compressor (selects the master track, then DEVICE) |
| PROJECT | PROJECT CONFIG › Routing |
| TRACK | TRACK CONFIG |
| DEVICE | DEVICE CONFIG |
| REC | Sample REC (the keyboard still works while you hold it, as before) |

- A short press acts at once, exactly as before. The shortcut follows if the button is still held after 0.5 s.
- It only counts when no other button is held. Any other button or encoder event while holding cancels it, so
  combinations such as CONFIG + TRACK stay as they were.
- **Favorites** and **AUTO in the oscilloscope**: see below.
- GLOBAL CONFIG › System Info and the start screen show **Firmware 1.10 PB4**. The version stored in the EEPROM and in presets
  stays 1.10, so projects and presets behave as with the official firmware.

### Favorites

<p align="center"><img src="docs/images/padbangers/favorites.webp" width="80%" alt="GLOBAL CONFIG, Favorites, and four of the pages it can open"></p>

GLOBAL CONFIG › Favorites (last line) gives each of the four encoders below the screen two pages:
**SHIFT + turn left** and **SHIFT + turn right**, one click. E1 is top left, E2 top right, E3 bottom left, E4 bottom right.

1. Open GLOBAL CONFIG › Favorites and select a line, for example *E1 →*.
2. Turn a right-hand encoder to choose one of 53 pages, or OFF. Press it while turning for steps of 10.
3. Leave the list: the choice is saved in the ARK, not in the project.

SHIFT + click on the encoders stays as in the official firmware (it clears parameter locks and resets macros). A
direction set to OFF turns as always. The four encoders of the control panel are not affected.

### Oscilloscope: AUTO

<p align="center"><img src="docs/images/padbangers/scope-auto.webp" width="80%" alt="The oscilloscope before and after pressing AUTO"></p>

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

### Sample browser

<p align="center"><img src="docs/images/padbangers/sample-browser.webp" width="80%" alt="The sample list with marked samples and the SELECT combinations"></p>

The sample list can load several samples at once. There are two ways into it:

- **SELECT + click on encoder 1** on the DEVICE page, on a track with Sampler, Slicer, Granular, PolyGrains, LOOP or SD
  Sampler. It opens when you let go of the encoder.
- DEVICE CONFIG › Sample Pool and a click on a slot, as before.

| In the list | |
|---|---|
| Turn E1 | browse and listen |
| Turn E2 or E4 | preview volume |
| **SELECT + turn E1** | mark a range; turn back to make it smaller |
| **SELECT + click** | mark or unmark one sample |
| Click | load: the marked samples, or the one under the cursor |

- Without SELECT the list works as in the official firmware.
- Mark up to 16 samples, from any bank (PREV / NEXT). They are loaded in the order you marked them.
- Opened with SELECT + click, they go to the **free slots**. Opened from the Sample Pool, they fill the slots **from the one
  you clicked**. The ARK asks before marked samples overwrite a slot.
- Nothing marked: the sample goes to the current slot, or to the one you clicked.
- After opening the list with SELECT + click, let go of SELECT once before you mark.
- A new sampler starts with one sample; the other slots are empty. If SAMPLE points to an empty slot, the sample you had
  before keeps playing until you load one there. The official firmware shows the first sample of bank 1 in empty slots.
- SD Sampler has no slots: a click loads the sample, there is nothing to mark.

### TEXTURE

<p align="center"><img src="docs/images/padbangers/texture-modes.webp" width="80%" alt="The eight modes of TEXTURE as waveforms"></p>

A noise and texture generator with a multimode filter, inspired by the Befaco Noise Plethora (new code, none of its
algorithms copied). It is in SELECT DEVICE, after FoMo.

| Page | Encoders |
|---|---|
| 1 | MODE, X, Y, LP.BP.HP |
| 2 | ATTACK, DECAY, CUTOFF, RES |

| MODE | Sound | X | Y |
|---|---|---|---|
| DUST | from single clicks to full noise | density | length of the clicks |
| S&H | stepped digital noise | rate | irregularity |
| GATE | noise chopped by two pulses | rate | pulse width |
| RESO | noise through a wildly modulated filter | modulation speed | depth |
| RADIO | pulses that disturb each other | pitch | cross modulation |
| RING | metallic ring modulation | pitch | ratio and feedback |
| CLUSTER | six inharmonic sines | pitch | FM depth |
| WALK | four wandering pulses | range | step size |

- The note transposes the sound; middle C leaves it as it is.
- DECAY at maximum is **HOLD**: it sounds until the next note, stop or mute.
- The official firmware does not know this device: it opens such a track empty. Do not save the project there.

### LOOP

<p align="center"><img src="docs/images/padbangers/loop-warp.webp" width="80%" alt="The same loop at another tempo with REPITCH, BEATS and TONES"></p>

Plays a loop from the sample pool in time with the project, also when the tempo changes while it sounds or comes from
an external clock. It is in SELECT DEVICE, with the sample players, and loads samples like the Sampler (SELECT + E1).

| Page | Encoders |
|---|---|
| 1 | SAMPLE, WARP, LENGTH, PITCH |
| 2 | START, DECAY, CUTOFF, RES |

| WARP | What it does | Good for |
|---|---|---|
| REPITCH | plays faster or slower, the pitch follows the tempo | drums, dub, everything near its own tempo |
| BEATS | cuts the loop at its hits and starts each one in time | drums and percussion |
| TONES | changes the tempo and keeps the pitch | chords, strings, melodies |

- One note is enough: with DECAY at maximum (**HOLD**, the default) it goes on until stop or mute. A note that comes
  where the loop already is does not interrupt it.
- LENGTH is the length of the loop. AUTO takes the power of two that fits the tempo of the project when the sample
  starts. If the loop runs at half or double speed, set it by hand (1/4 to 16 bars).
- PITCH goes one octave up and down, in BEATS and TONES. START is where the note enters, in 64ths of the loop.
- **TONES on two tracks at most.** On a third one the screen shows `FULL>BEATS` and it sounds like BEATS. A new note
  needs 0.1 s to change into TONES; until then BEATS plays. Below about 60 % of the loop's tempo, plucked sounds blur.
- The official firmware does not know this device: it opens such a track empty. Do not save the project there.

### ENVELOPE: LOOP and CONT

<p align="center"><img src="docs/images/padbangers/envelope-loop.webp" width="80%" alt="The envelope with LOOP off, GATE and FREE"></p>

The ENVELOPE device (CV out) can repeat itself. LOOP is on a new third page: press DEVICE until the third dot lights up and
turn encoder 1.

| LOOP | |
|---|---|
| OFF | as in the official firmware |
| GATE | attack and decay repeat while the note is held, then release |
| FREE | one note starts it, and it runs until stop or mute; a new note restarts it |

- SUSTAIN is the lowest point of the loop, DELAY counts once at the start. ATTACK and DECAY set the speed; it does not follow the
  tempo. The repeats are green on the screen.
- A white dot runs along the curve and shows where the envelope is. While a note is held at SUSTAIN it waits there.
  GLOBAL CONFIG › **ENV View**: *Dot*, or *Stock* for the page without the dot, as in the official firmware.
- LOOP is saved per scene and can be locked per step.

<p align="center"><img src="docs/images/padbangers/envelope-dot.webp" width="80%" alt="Animation: the dot on the curve of ENVELOPE, with LOOP off and with GATE"></p>

- **CONT:** an LFO or any other source can now move ATTACK, DECAY, SUSTAIN, RELEASE, AMP, OFFSET and LIN / EXP while the envelope
  runs, not only at each note. A new ENVELOPE starts with CONT; in older projects it stays on S&H until you change it in MOD.
- The official firmware ignores LOOP and plays the envelope once.

### Sample REC

<p align="center"><img src="docs/images/padbangers/sample-rec.webp" width="80%" alt="Sample REC waits for the downbeat, records one bar and plays it from the next free slot"></p>

Records a loop from the ARK itself into a sample slot, for Sampler, Slicer, Granular, PolyGrains, LOOP and SD Sampler.

1. Hold REC for 0.5 s, or open DEVICE CONFIG › Sample REC.
2. Choose *Source* (MASTER or a track), *Length* (1, 2, 4 or 8 bars) and *Save to*: a free slot, slot 1 to 16, or SD.
3. Click REC. It waits for the next bar and stops by itself. With the sequencer stopped it waits for PLAY and starts on the first beat.

- The loop is in the slot at once and plays with the next note. It is saved in the background to bank 6 (LOOP) as `REC_001` and up.
- With all 16 slots in use it asks before it replaces the current one. Click REC again to cancel.
- While anything is being recorded, the scene in the header (X01) blinks red, or orange while it waits for the bar. Pages without
  it show a dot. Holding REC again on the page goes back.
- The memory is shared with the loaded samples: about 80 seconds if nothing else is loaded.
- The ARK needs at least one sample in bank 1 to open a sample player, as in the official firmware.

### CV Recorder: REC, gate and OUT

<p align="center"><img src="docs/images/padbangers/cv-recorder.webp" width="80%" alt="Patch CV and gate, turn REC on, choose where it plays"></p>

The CV Record device can now record notes too, for example a good loop of a Turing Machine, and play them on a synth inside
the ARK.

| Page | Encoders |
|---|---|
| 1 | REC, MODE, CV IN, GATE IN |
| 2 | SMOOTH, CC RANGE, MIDI OUT, OUT |

| Setting | |
|---|---|
| REC | turn right: on, turn left: off. The scene in the header blinks orange: it waits for the bar, red: it records |
| MODE | 1, 2 or 4 BARS (start on the downbeat, stop by themselves) or FREE (records until you turn REC off) |
| CV IN | CV A to F, 1 V per octave |
| GATE IN | CV A to F, or OFF: only the curve is recorded, as in the official firmware |
| OUT | EXT: the CV and gate outputs. INT T1 to INT T16: the device on that track plays the notes, the outputs stay free |

1. Add CV Record on a free track. Choose CV IN and GATE IN.
2. OUT: EXT for other modules, or the track with your synth. For the gate output, give the track a gate in the routing matrix.
3. Press PLAY. As long as the pattern has no notes, you hear what comes in.
4. Turn REC on. After the last bar the pattern takes over, with step 1 on the downbeat. A muted track records nothing: REC waits.

- The BARS modes set the length of the pattern, 64 steps at most. FREE keeps the length and writes over what is there.
- UNDO brings the old pattern back. REC is always off after loading a project.
- With OUT on a track, leave the pattern of that track empty, or both play.
- The CV sequencer and the ARK need the same clock. Pitch is recorded in semitones.
- The REC button still records only the curve, as before. SMOOTH, CC RANGE and MIDI OUT work as before.

**Install:** download `ARK_padbangers-firmware_1.10-pb4.hex` from the
[Releases](https://github.com/padbangers/ark-padbangers/releases) and load it with
[Teensy Loader](https://www.pjrc.com/teensy/loader.html), as described under *Installing the firmware* below.
To go back, install the official firmware with the web updater
at [tesseractmodular.com/ARK](https://tesseractmodular.com/ARK/).

The shortcuts are in `src/UI.h` (block "Padbangers Firmware", called from `processUI()` and
`readUserInputs()`), the favorite pages in `src/MenuSystem.h` (`favPages`), AUTO in
`src/scopeUI.h`, TEXTURE in `lib/Audio/texture_core.cpp` and `src/voice.h` (`TextureSynth`),
LOOP in `lib/Audio/loop_core.cpp`, `lib/Audio/loop_tones.cpp` and `src/voice.h` (`WarpLoop`),
the loop of ENVELOPE in `lib/Audio/env_core.cpp` and `src/voice.h` (`Envelope`), recording in `src/recorder.h` and `src/cvRecorder.h`. Build with `pio run -e teensy41`. More: [padbangers.com/befaco-ark-firmware.html](https://padbangers.com/befaco-ark-firmware.html).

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
