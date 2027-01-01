#ifndef gen_seq_h
#define gen_seq_h 1

// GENSEQ (Padbangers): the sequencers of lib/Audio/gen_core play the track of the device GenSeq (voice.h), instead of the
// steps of its pattern. Called once per tic of the song (24 per quarter note, also in triplets and with shuffle: it stays
// straight), after the grid, so that the P-locks of a step are already there. A muted track goes on counting.
// A note is one of the track: CV, gate and MIDI in playSynth. OUT = a track: cvRecorderSend in cvRecorder.h.

static uint32_t genPos = 0;     // tics since PLAY or the last reset
static uint8_t genLast = 0;

FLASHMEM static GenSeq* genSeqOf(uint8_t t) { return waves[t] != nullptr && isGenSeq(t) ? static_cast<GenSeq*>(waves[t]) : nullptr; }

// ends the note of a GENSEQ, before its track changes
FLASHMEM void genSeqEnd(uint8_t t)
{
    GenSeq* g = genSeqOf(t);
    if(g == nullptr) return;
    const uint8_t to = cvSentTo[t];
    cvSentTo[t] = 0;
    if(to != 0 && seq.liveHeld(to - 1))
    {
        seq.liveHold(to - 1, false);
        seq.playSynth(to - 1, false);
    }
    if(g->sounding) seq.playSynth(t, false);
    writeTrigg();
}

FLASHMEM static uint8_t genParam(uint8_t t, uint8_t i)
{
    const uint8_t most = i < 8 ? devMaxVar(t, i) : fxMaxVar(t, i - 8);
    const uint8_t val = min(seq.calcMod(t, DEV_1_PARAM + i, trkScn[t][i]), (int)most);
    liveParam[t][i] = val;      // for the screen
    return val;
}

FLASHMEM static uint16_t genScale(uint8_t t)
{
    const uint8_t scale = genParam(t, GenSeq::scale), root = key % 12;
    if(scale < GenSeq::FIRST) return scale == GenSeq::OFF ? 0 : projectScale[scale];
    const uint16_t notes = myScales[scale - GenSeq::FIRST] & SCALE_NOTES_MASK;
    return (notes << root | notes >> (12 - root)) & SCALE_NOTES_MASK;
}

// once per tic without a new note: the pattern of the other track takes the note for one of its own that is still on, and
// ends it before the next
FLASHMEM static void genHold(uint8_t t)
{
    const uint8_t to = cvSentTo[t];
    if(to == 0) return;
    if(seq.liveHeld(to - 1)) seq.liveHold(to - 1, true);
    else cvSentTo[t] = 0;
}

// MODE turned by hand: STEP and TURING have different knobs in the same places (GenSeq::param_ in voice.h). The values of the
// other mode wait in fxParams and come back. RANDOM 0 % is LOCK at the right: nothing changes
FLASHMEM void genModeTurned(uint8_t t, uint8_t scene, uint8_t before)
{
    uint8_t* dev = chan[t].scn[scene].deviceParams;
    uint8_t* fx = chan[t].scn[scene].fxParams;
    if((dev[GenSeq::mode] == GenCore::TURING) == (before == GenCore::TURING)) return;
    std::swap(dev[GenSeq::turingRange], fx[GenSeq::range]);
    std::swap(dev[GenSeq::turingOctave], fx[GenSeq::octave]);
    dev[GenSeq::chance] = 127 - min(dev[GenSeq::chance], (uint8_t)127);
    for(uint8_t i = 0; i < 12; i++) updateScene(i, t);
}

FLASHMEM static void genSeqTrack(uint8_t t)
{
    GenSeq* g = genSeqOf(t);
    if(g == nullptr) return;
    GenCore::Params p;
    // places: whose knobs they are, the MODE of the scene. turing: what plays, a P-lock or a modulation can change it
    const bool places = genTuring(t);
    const uint8_t* kept = chan[t].scn[selScene].fxParams;
    p.mode = genParam(t, GenSeq::mode);
    const bool turing = p.mode == GenCore::TURING;
    p.pattern = places ? kept[GenSeq::range] : genParam(t, GenSeq::pattern);
    p.density = turing ? GenCore::STEPS : places ? kept[GenSeq::octave] : genParam(t, GenSeq::density);
    p.length = genParam(t, GenSeq::length) + 1;
    p.chance = genParam(t, GenSeq::chance);
    if(turing != places) p.chance = 127 - p.chance;
    p.speed = genParam(t, GenSeq::speed);
    p.range = genParam(t, places ? (uint8_t)GenSeq::turingRange : 8 + GenSeq::range);
    p.octave = genParam(t, places ? (uint8_t)GenSeq::turingOctave : 8 + GenSeq::octave) - 3;
    p.gate = turing ? 50 : places ? kept[GenSeq::gate] : genParam(t, 8 + GenSeq::gate);
    p.root = key % 12;
    p.scale = genScale(t);

    const uint8_t what = g->core.tic(p, genPos);
    const bool muted = bitRead(seq.mute, t) && !seq.fill[t];
    if(muted) g->core.silent();
    if(muted ? !g->sounding : what == 0)
    {
        genHold(t);
        return;
    }
    g->busy = true;
    if(g->sounding) seq.playSynth(t, false);
    if(!muted && (what & GenCore::ON))
    {
        seq.liveStart(t);       // a note played by hand
        seq.note[t] = g->core.note();
        seq.velocity[t] = g->core.accent() ? 127 : 100;
        seq.slide[t] = false;
        seq.playSynth(t, true);
    }
    g->busy = false;
    writeTrigg();
}

FLASHMEM void genSeqTic()
{
    if(!seq.playIng || seq.ticCounter % seq.tempoCoef != 0) return;
    // an external clock that gets faster leaves tics out
    uint8_t passed = genRestart ? 1 : (seq.ticCounter + 24 - genLast) % 24 / seq.tempoCoef;
    genLast = seq.ticCounter % 24;
    for(; passed > 0; passed--)
    {
        genPos = genRestart ? 0 : genPos + 1;
        genRestart = false;
        for(uint8_t t = 0; t < MAX_TRACKS; t++) if(chan[t].device == GENSEQ) genSeqTrack(t);
    }
}

#endif
