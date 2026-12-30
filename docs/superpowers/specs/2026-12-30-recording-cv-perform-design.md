# Recording: sample REC, CV Perform, session recorder

> 1.10-pb4 is released without the session recorder: too slow on a real ARK (`SESSION_REC`, docs/mapa/grabacion.md).

**Status.** Built on 2026-12-30, goes into 1.10-pb4. Tested on the computer and in the emulator, not yet on an ARK.

**Differences from this design**
- No WAV copy of a sample to the USB stick: "Backup to USB" already does it.
- With the sequencer stopped, Sample REC waits for PLAY instead of starting at once (user test, 2026-12-30).
- No REC line in the sample list. Holding REC for 0.5 s opens SAMPLE REC (user, 2026-12-30).
- One session file holds 101 minutes at most; there is no second file.
- With all slots in use, NO cancels. To save to the SD only, choose *Save to: SD*.
- New setting *Play Live*: CV plays the track, or is only remembered for CAPTURE. CAPTURE turns it off.
- No separate test firmware: SESSION REC shows lost audio, buffer and the longest loop.

**Intent.** Keep what the ARK is playing or receiving: a loop as a sample, a good CV sequence (for example from a Turing
Machine) as a pattern, a whole session as a WAV file.

**Must not change.** Existing controls, sounds and project formats. Without a recording running, nothing costs audio CPU.

## 1. Sample REC

**For the user**
- All sample devices: SAMPLER, SLICER, GRANULAR, POLYGRAINS, LOOP, SD SAMPLER.
- The first line of the sample list (SELECT + click on encoder 1) is **REC**. No new button combination.
- Source: MASTER or one of the 16 tracks. Length: 1, 2, 4 or 8 bars. Stereo, 16 bit.
- Recording starts on the next bar and stops by itself. With the sequencer stopped it starts at once and uses the tempo.
- The loop goes to a free slot and plays at the next note. With all 16 slots in use the ARK asks **before** recording:
  replace the current slot, or save to SD only. SD SAMPLER has no slots: its sample is set to the recording.
- Files: bank 6 (LOOP), `REC_001` and up. Bank full: bank 8 (LONG). Both full, or not enough memory: message before recording.
- With a USB stick plugged in, a WAV copy can also go there. The stick is never required.

**Rules**
- Record to PSRAM first, write to SD afterwards in small pieces, so the sequencer does not wait for the card.
- Write the RAW to `SAMPLES/6` **and** a WAV to `WAV/6`: "Update from SD" deletes RAW files without a WAV.
- Append to the table and finish with `saveAudioTable()`. Existing sample numbers never move.
- Free PSRAM is about 14.8 MB minus loaded samples (84 s stereo). Check before recording.
- The exact loop length comes from the sequencer ticks, not from the length in ms, and the end must not click.

## 2. CV Perform

**For the user**
- A setting next to MIDI Perform, not a device: the track keeps its sound. It works on the selected track.
- PITCH: CV A to F (V/oct). GATE: CV A to F, or **STEP** (no gate cable: one note per step). VELOCITY: OFF or CV A to F.
- **REC** works as with MIDI: play along, notes are written into the steps with pitch, length and velocity.
- **CAPTURE** is for the Turing Machine: the ARK always remembers the last 64 steps of the chosen inputs. When a loop was good,
  CAPTURE writes the last 8, 16, 32 or 64 steps into the pattern, **including the rests**, and sets the pattern length.
  You do not have to press REC in advance.
- The captured loop continues in phase: the step that sounded last keeps its place.
- One undo step brings the old pattern back.

**Rules**
- Gate threshold with hysteresis; pitch is read a few ms after the gate, so a slow CV has settled.
- The note is stored as received. The track scale quantizes on playback, as for every other note.
- Same clock for the ARK and the sequencer (Clock In or MIDI clock). Without it the steps do not line up.
- Reuse `seq.record()` for REC. It does not clear steps without a note, so CAPTURE needs its own write.
- Setting off: CV inputs behave as today (modulation, track input, CV RECORD, tuner, scope).

## 3. Session recorder

**For the user**
- Records the master to a USB stick, which is required. Started and stopped by hand, independent of the sequencer.
- Red dot and time in the header. File `Recordings/<project>/<date> <project>.WAV`, about 10.6 MB per minute.
- A message when the stick is missing, full or too slow. The music never stops because of the recorder.

**Rules**
- `USBDrive` waits for each write (up to 2 s) and the sequencer runs in the same loop. Writing needs a path that does not wait.
- PSRAM ring buffer of 1 MB (about 6 s), only while recording.
- Update the WAV header regularly, so an unplugged stick costs only the last seconds. New file before 4 GB.

**First step: a throwaway test firmware** that writes for one hour while the sequencer plays, with the longest loop time, the
buffer level and lost blocks on screen. The recorder is built only if the timing stays as it is without recording.

## Approaches

- **Recorder as a device:** rejected, it would take a track and its sound.
- **CV to steps as a device:** rejected for the same reason; a track has one device.
- **CV recording only with REC:** not enough, a random loop is gone before REC is pressed. Hence CAPTURE.
- **Samples only on a USB stick:** rejected, projects load their samples from the SD card.
- **Session on the SD card:** rejected, SD SAMPLER reads from it while playing.

## Limits

- Fast RAM for code is about 2 KB below the next 32 KB step: menus, files and writing go to `FLASHMEM`, only the copy in the
  audio update stays in fast RAM.
- USB audio (in and out) is a later project.

## Tests

- Host tests: loop length and ends, gate detection, CAPTURE (rests, phase, length, 64 steps back).
- On the ARK: record while many SD SAMPLER tracks play, all slots full, bank full, stick pulled, old projects unchanged.

## Changed later on 2026-12-30

- CV Perform and CAPTURE have been removed before the release. The CV Recorder device does the job: GATE IN, MODE (1, 2, 4 BARS, FREE), REC, and OUT (EXT = CV and gate outputs, or a track = only inside). See `docs/mapa/grabacion.md`.
- Session REC writes to `Recordings/<project>/`, with a date that is set by hand.
