# ENVELOPE: LOOP and CONT

**Intent.** The ENVELOPE device (CV out) repeats its attack and decay, and the internal LFOs (or any other source) move its
parameters while it runs, not only at each note.

**For the user**
- LOOP is on a new third page of the DEVICE screen (ENVELOPE has no FX, so the page was free). The eight knobs stay as they were.
- OFF: as always. GATE: attack and decay repeat while the note is held, then release. FREE: a note starts it and it runs until
  Stop or mute, which release it; a new note restarts it.
- SUSTAIN is the lowest point of the loop. DELAY counts once, at the start. The speed is ATTACK + DECAY, not the song tempo.
- The curve on the screen shows the repeats in green. In FREE there is no release in the curve.
- CONT for ATTACK, DECAY, SUSTAIN, RELEASE, AMP, OFFSET and LIN / EXP. DELAY stays S&H.

**Must not change.** With LOOP off and no CONT modulation the old envelopes run, untouched. Old projects load with LOOP off and S&H.

**Approaches**
1. Loop inside the two library envelopes. Rejected: other devices use them, and the linear and the exponential one drift apart
   when they repeat.
2. A new envelope that always replaces both. Rejected: LOOP off would no longer be exactly the old one.
3. **Chosen:** a new envelope (one phase, both curves) that takes over only at a note with LOOP on or CONT on a time, the
   sustain or the curve.

**Storage.** `scn[].fxParams[0]` = LOOP (0 to 2), `scn[].fxParams[1]` = 0xA5 as "this is a LOOP value". FX values never pass 127,
so what an old FX left there is not taken for one. The official firmware ignores both.
