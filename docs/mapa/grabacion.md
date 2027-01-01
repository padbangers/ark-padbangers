# Mapa: recording (Padbangers fork)

Sample REC, Session REC and the CV Recorder. All of it is new in the fork and does nothing while it is off: no audio object is connected and the loop only looks at the byte `padsActive`.

| What | Where |
|---|---|
| Logic without hardware: `RecordBuffer`, `SessionWriter`, WAV header, loop length, fades | `src/recordCore.h` |
| Same for CV: `TakeCore` (notes of the last steps), `CvGate` | `src/takeCore.h` |
| Folder, file name and date of a session | `src/sessionName.h` |
| Tests on the computer | `tests/host/test_record.cpp` (`bash tests/host/run.sh`) |
| Audio objects `sampleTap`, `sessionTap`, saving to the SD (`recSave`), Sample REC (`recSample`), Session REC (`recSession`), texts and values of the menus | `src/recorder.h` |
| CV Recorder: REC, MODE, GATE IN, OUT | `src/cvRecorder.h`; the device `CvRecorder` in `src/voice.h` |
| USB write that does not wait: `writeStart()`, `writePoll()` | `framework-patches/MassStorageDriver.cpp`; the declarations are added to the framework by `scripts/patch_framework.py` |

**Session REC is switched off** (`#define SESSION_REC 0` in `src/eepromManager.h`): no menu line, no favorite, and SHIFT + REC acts at once as in the official firmware. On a real ARK with a fast SanDisk stick the writes were far too slow (buffer full after 10 s, 2026-12-30). The version with the buffer in RAM2 has not been tried on an ARK. The sections below describe it as it works when it is switched on.

## Flow

- `loop()`: `seq.mainCheck()`, then `padsTick()` (bar start, end of the loop, one step of the USB write). Once per audio block, after `continuousMod()`, `padsBlock()` (CV inputs, one step of saving).
- **Sample REC**: `recSampleToggle()` → `WAITING` → bar of the master track (`seq.barStart()`), or `padsPlay()` from `seq.play()` when it was stopped → `RECORDING` → `recSampleEnd()`. The slot takes over the memory of the recording (`SamplePoolManager::adopt`) and plays at once. Meanwhile `recSave::step()` writes RAW, table and WAV, 4 KB at a time.
- **Header**: `recSampleBar()` is how much of a Sample REC is there; `printHeader()` fills that much of the header with red. `recHeader()` is the mark on X01: waiting, and the CV Recorder.
- **Session REC**: `recSessionStart()` reserves one contiguous file (1 GB = 101 min, less if there is no room) and from there on writes sectors directly, without the file system. The audio starts at a multiple of 16 KB on the stick and is written in one line; the header is only written again after 1, 2, 4... and at most 30 s. Every write is copied from the ring (PSRAM) to a buffer in RAM2 first, as the backup does: with the USB hardware reading the PSRAM directly, almost nothing reached a real SanDisk stick (2026-12-30). When the sequencer stops, the space that was not used is given back (`TRIM`).
- The file of a session is `/Recordings/<project>/<date> <project>.WAV` (`sessionPath()`). The date is a setting (`sessionToday`): the ARK has no battery for its clock. It moves on only while the ARK is on (`recToday()`).
- **CV Recorder**: `cvRecorderBlock()` once per audio block, only while a track has the device (`PADS_CV`). State in the PSRAM (`CvTake`), one per track. BARS: `ARMED` → downbeat of the master track → `TAKING` → `cvTakeEnd()` in the last sixth of the last step, so that step 1 already comes from the pattern. FREE writes each step when it is over.
- `cvLive` (`sequencer.h`): tracks that play what comes in. `ownPatternTriggers()` is false for them, and `cvRecorderTick()` sends the input to the CV output instead of the lanes. It is on while REC is on, or with GATE IN while the pattern has no steps.
- **OUT = a track**: `playSynth()` of the recorder ends in `cvRecorderSend()`, which plays the note on the other track. The gate bit stays off and the CV output at 0 V; `getVal()` still gives the value, for modulation and the picture.

## Traps

- **RAW without WAV**: "Update from SD" deletes it. Therefore the WAV is always written too.
- **The memory of a slot that is still being saved** must not be freed: `poolHeld`, `poolHeldFree`, `recSavingId`.
- **Whatever reads or changes the samples as a whole** (import, backup, Computer Link) calls `recFinishSaving()` first; whatever uses the USB stick asks `recUsbBusy()`.
- **While a session runs, nothing may use the file system of the stick**: both would send commands at the same time.
- After a pulse at RESET IN the master track is one step ahead of the others (as in the official firmware). `barStart()` takes it into account (`masterAhead`, `barCheck()`), so that a recording starts on step 1 of the tracks.
- With REC on, `cvLive` is already set while stopped: `play()` plays the first step before the next `cvRecorderBlock()`.
- A muted track records nothing. A target with chords keeps `lengControl` up (`liveHold()`), so that its own pattern ends the chord before the next one; otherwise MIDI notes stay on.
- If the RAW of a Sample REC cannot be written, its id is taken out of the tracks and the pools: the next recording gets the same id.
- `play()` leaves `ticCountMicro` as it was at the last stop until the second tic. The CV Recorder corrects it, otherwise the first note would go to step 2.
- `CORE_FLASH` (`src/coreFlash.h`) instead of `FLASHMEM` for functions inside a class that is also compiled on the computer; `FLASHMEM` gives "section type conflict".
- The lines added to the framework are inserted once. If they change, reinstall the framework package; the script stops the build and says so.

## Saved

EEPROM 270-271: `sessionToday` (days since 1.1.2000). In projects: the parameters 5, 6 and 8 of the CV Recorder (GATE IN, MODE, OUT), 0 in older projects = as before. Parameter 7 (REC) is a state and stays 0. The screen has another order than the project: `devPageParam()` (`audioElements.h`). Recordings are normal samples in bank 6 (LOOP), or 8 (LONG) when it is full.
