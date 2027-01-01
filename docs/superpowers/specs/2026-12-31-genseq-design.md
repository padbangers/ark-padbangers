# GENSEQ: a generative sequencer as a device

**Why.** The step sequencer and the Turing Machine of Padbangers Plaits on the ARK, quantized to its scales, for its own devices, CV and MIDI.

**What.** A CV device with a track of its own. Two modes: STEP (128 fixed patterns of 16 steps with accents) and TURING (a looping
random register, up to 8 steps). DENSITY, LENGTH, SPEED, SCALE (OFF, MAIN, AUX, CHORD or any of the 30, User included), OUT (EXT or
a track), RANGE, OCTAVE, GATE. A note is a note of the track: CV, gate and MIDI; with OUT = a track also the device and the MIDI of that one.
The values are saved per scene and can be P-locked.

**Changed 2027-01-01.** TURING is the start value and has its own two pages: MODE, LOCK, RANGE, LENGTH / OCTAVE, SCALE, SPEED, OUTPUT. All its
steps play and GATE is fixed at 50 %. STEP keeps its three pages. A third mode, GRID, was tried and taken out again.

**Limits, told and accepted.** TURING saves its start value, not what it has turned into: each PLAY starts there again. The official
firmware opens the track empty. Not followed: shuffle (it stays straight).

**Approaches**
1. In the FX slot of a synth track. Rejected: four values only, and the FX of the track is gone.
2. Writing generated notes into the pattern. Rejected: overwrites patterns, and nothing evolves.
3. **Chosen:** a device on its own track that plays another one, as OUT of the CV Recorder already does.

**Must not change.** All other devices, the CV Recorder and its OUT, the page LOOP of ENVELOPE.

**Tested.** Patterns and probabilities equal to the Plaits code for all 65,536 seeds. In the emulator: timing (also triplets, half tempo, a clock
that leaves out tics), all scales, OUT, MIDI without hanging notes at stop, mute, device change and moving the track, P-locks,
modulation. A song with TOM, ENVELOPE, CV RECORD, PAD and VOCT gives the same notes, gates and MIDI as before. Not yet on the Ark.

## Also in this build: Sample REC in the header

While Sample REC records, the header fills with red from left to right behind its fields, on every page. Before, only X01 blinked red.
Waiting for the bar (orange X01) and the red X01 of the CV Recorder are as before.
