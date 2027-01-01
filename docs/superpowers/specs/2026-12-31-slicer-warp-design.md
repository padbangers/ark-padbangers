# Slicer: WARP modes

**Why.** Loops in time with the song without leaving the Slicer. LOOP stays in the list as it is.

**What.** Three new values at the end of MODE: WARP REPITCH, WARP BEATS, WARP TONES. A note plays the whole loop in time, entering at
INIT of SLICES. DECAY 100 % = HOLD, below it once through. PITCH one octave up and down. Length always AUTO.

**Must not change.** The five old modes, old projects (modulation of MODE keeps its old range) and LOOP.

**Approaches**
1. WARP and LENGTH on a page of their own. Rejected: page 3 is the FX of the track, and there is no free storage per scene, so no P-locks.
2. Slices stretched one by one. Rejected: TONES needs 0.1 s to come in, longer than most slices.
3. **Chosen:** new values of MODE. They are saved per scene and in track presets, and can be P-locked.

**Tested** in the emulator: old modes and LOOP bit by bit as in pb4, the new ones in time, also after a tempo change. Not yet on the Ark.
