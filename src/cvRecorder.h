#ifndef cv_recorder_h
#define cv_recorder_h 1

// CV Recorder (Padbangers): REC, MODE, GATE IN and OUT of the device CvRecorder (voice.h). It records a CV and a gate into
// the pattern of its track: the curve into the lanes 0-5 as always, and with GATE IN the notes into the steps.
//   REC   1, 2 or 4 BARS: waits for the downbeat, takes them, writes them at once, and the pattern plays them.
//         FREE: writes each step where the pattern is, until REC is off
//   OUT   EXT: CV and gate outputs. T1-T16: only inside, the notes play the device of that track
// While REC is on, or as long as the pattern has no notes (with GATE IN), what comes in is heard: cvLive.
// REC is not a saved value: the device parameter stays 0. Runs once per audio block, only if there is a CV Recorder.

#include "takeCore.h"

struct CvTake
{
    enum State : uint8_t { OFF, ARMED, TAKING, FREE };
    TakeCore core;
    uint8_t cv[TakeCore::SIZE][CV_REC_LANES];   // value for each sixth of a sixteenth
    uint8_t place[TakeCore::SIZE];              // step of the pattern
    uint8_t inPatt[TakeCore::SIZE];             // FREE: the pattern it has been written into
    CvGate gate;
    State state;
    bool playing, empty, first;
    uint8_t seen;           // seq.trkSteps already counted
    uint8_t patt;
    uint8_t wait, hold;     // audio blocks: until the pitch is read; that the note lasts at least
    uint8_t note;           // the one that is held, 255 = none
    uint8_t count;
    uint8_t sixth;          // position in the step, for STOP
    uint32_t start;         // first step of the take
    uint32_t seen16;
};

static uint8_t cvSentTo[MAX_TRACKS] = {};       // OUT = a track: track + 1 that has the note
static CvTake* cvTake[MAX_TRACKS] = {};         // in the PSRAM, only for tracks with a CV Recorder
static const uint8_t CV_SETTLE = 2;             // 3 ms: a pitch CV may arrive a little after its gate
static const uint8_t CV_HOLD_MIN = 14;          // 20 ms, for short triggers

FLASHMEM static uint8_t cvParam(uint8_t t, uint8_t param) { return min(trkScn[t][TRKSCN_DEV_1 + param], deviceMaxVar[CV_RECORDER][param]); }
FLASHMEM static float cvVolts(uint8_t input) { return 10.0f - (200 + cvMemory[input] - cvInOffset[input]) / 17000.0f; }
FLASHMEM static uint8_t cvNow(uint8_t t) { return constrain(cvVoct[cvParam(t, CvRecorder::param_::setInput)] + 60, 0, 254); }

// a CV Recorder has been created: with a new project or device nothing goes on recording
FLASHMEM void cvRecorderNew()
{
    padsActive |= PADS_CV;
    for(CvTake* r : cvTake) if(r != nullptr) r->state = CvTake::OFF;
}

FLASHMEM uint8_t cvRecState(uint8_t t) { return cvTake[t] == nullptr ? 0 : cvTake[t]->state; }

// for the mark in the header: 1 waiting, 2 recording
FLASHMEM static uint8_t cvRecHeader()
{
    uint8_t mark = 0;
    for(CvTake* r : cvTake) if(r != nullptr && r->state != CvTake::OFF) mark = max(mark, (uint8_t)(r->state == CvTake::ARMED ? 1 : 2));
    return mark;
}

// FREE: the step of the note may have been written already, with the length so far, perhaps in the pattern before this one
FLASHMEM static void cvCloseNote(uint8_t t, CvTake& r, uint8_t sixth)
{
    const bool held = r.core.held();
    const uint32_t s = r.core.heldStep();
    r.core.noteOff(sixth);
    if(!held || r.state != CvTake::FREE || s >= r.core.steps() || s < r.start || r.core.steps() - s >= TakeCore::MAX_STEPS_) return;
    const uint8_t i = s & (TakeCore::SIZE - 1);
    if(r.inPatt[i] != 255) pat[r.inPatt[i]].trk[t].step[r.place[i]].leng = r.core.at(s, 0).leng;
}

FLASHMEM static void cvNoteOff(uint8_t t, CvTake& r)
{
    if(r.note == 255) return;
    r.note = 255;
    cvCloseNote(t, r, seq.stepSixth(t));
    seq.liveNote(t, false);
}

FLASHMEM static void cvNoteOn(uint8_t t, CvTake& r)
{
    cvNoteOff(t, r);
    r.note = min(cvNow(t), (uint8_t)127);
    r.core.noteOn(r.note, 100, seq.stepSixth(t));
    waves[t]->setParam(SynthVoice::param_::update__, cvNow(t));     // the CV output does not wait for the next tic
    seq.liveNote(t, true, r.note, 100);
    r.hold = CV_HOLD_MIN;
}

FLASHMEM static void cvWriteStep(uint8_t t, CvTake& r, uint32_t s, uint8_t place, uint8_t sixth)
{
    r.inPatt[s & (TakeCore::SIZE - 1)] = r.patt;
    tukraStep& st = pat[r.patt].trk[t].step[place];
    memcpy(st.lanes, r.cv[s & (TakeCore::SIZE - 1)], CV_REC_LANES);
    if(cvParam(t, CvRecorder::param_::gateIn) == 0) return;         // only the curve
    const TakeNote n = r.core.at(s, sixth);
    st.noteProb = 96;       // no random, as in initStepData()
    st.velProb = 216;
    st.lengProb = 24;
    st.rChance = PROB_100;
    st.sChance = PROB_100;
    st.nChance = PROB_100;  // off: a rest
    if(!n.on) return;
    st.nChance = seq.CHANCE_YES;
    st.dot = 1;
    st.note = n.note;
    st.vel = n.vel;
    st.leng = n.leng;
}

FLASHMEM static void cvBeforeWriting(uint8_t t, CvTake& r)
{
    r.patt = seq.actPatt[t];
    backupSystem.addBackup(BACKUP_TRACK, t, r.patt, selPart);       // its own step of UNDO
    tukraTrack& trk = pat[r.patt].trk[t];
    for(uint8_t l = 0; l < CV_REC_LANES; l++)
    {
        trk.laneMode[l] = HIGH_RES_LANE;
        trk.paramId[l] = CV_REC_PARAM;
    }
    fillFlags(r.patt, t);
}

FLASHMEM static void cvRecChanged(uint8_t t)
{
    displayNeedsUpdate = true;
    controlNeedsUpdate = true;
}

// 1, 2 or 4 BARS are complete. phase: the step that the track is on, counted from the downbeat
FLASHMEM static void cvTakeEnd(uint8_t t, CvTake& r, uint8_t phase, uint8_t sixth)
{
    cvBeforeWriting(t, r);
    tukraTrack& trk = pat[r.patt].trk[t];
    trk.size = r.count - 1;
    if(cvParam(t, CvRecorder::param_::gateIn) != 0) { trk.euclDens = 0; trk.euclRot = 0; }  // it would add its own steps
    for(uint8_t i = 0; i < r.count; i++) cvWriteStep(t, r, r.start + i, i, sixth);
    r.state = CvTake::OFF;
    r.empty = false;
    seq.liveEnd(t, phase, r.note != 255);
    r.note = 255;
    r.core.noteOff(0);
    bitSet(pattContent[r.patt], t);
    char msg[32];
    sprintf(msg, "%d steps recorded", r.count);
    printMsg(msg, false);
    cvRecChanged(t);
}

FLASHMEM static void cvFreeStart(uint8_t t, CvTake& r)
{
    cvBeforeWriting(t, r);
    r.start = r.core.steps();
    r.state = CvTake::FREE;
}

// a muted track records nothing: it would write rests over the pattern
FLASHMEM static bool cvMuted(uint8_t t) { return bitRead(seq.mute, t) && !seq.fill[t]; }

// FREE: the step that is running. In its first half, without a note: what was there stays, the gate may not have come yet
FLASHMEM static void cvWriteLast(uint8_t t, CvTake& r)
{
    const bool early = r.sixth < 3 && cvParam(t, CvRecorder::param_::gateIn) != 0 && !r.core.at(r.core.steps(), 0).on;
    if(!early && !cvMuted(t)) cvWriteStep(t, r, r.core.steps(), r.place[r.core.steps() & (TakeCore::SIZE - 1)], 0);
}

FLASHMEM static void cvFreeEnd(uint8_t t, CvTake& r)
{
    cvNoteOff(t, r);
    if(seq.playIng) cvWriteLast(t, r);
    r.state = CvTake::OFF;
    r.empty = false;        // looked at again with the next step
    bitSet(pattContent[r.patt], t);
}

// the encoder REC: right = on, left = off
FLASHMEM void cvRecSwitch(uint8_t t, bool on)
{
    CvTake* r = cvTake[t];
    if(r == nullptr || on == (r->state != CvTake::OFF)) return;
    if(!on)
    {
        if(r->state == CvTake::FREE) cvFreeEnd(t, *r);
        r->state = CvTake::OFF;
    }
    else if(cvParam(t, CvRecorder::param_::barMode) < 3) r->state = CvTake::ARMED;
    else cvFreeStart(t, *r);
    if(on && cvMuted(t)) printMsg("Track is muted", false);
    cvRecChanged(t);
}

FLASHMEM static void cvTrackBlock(uint8_t t, CvTake& r)
{
    const bool started = seq.playIng && !r.playing;
    const bool stopped = !seq.playIng && r.playing;
    const bool muted = cvMuted(t);
    if(started || r.first)
    {
        r.first = false;
        r.note = 255;
        r.core.reset();
        memset(r.inPatt, 255, sizeof(r.inPatt));
        r.start = 0;
        r.gate = CvGate();
        r.wait = 0;
        r.seen = seq.trkSteps[t];
        // play() leaves this counter as it was at the last stop until the second tic (20 ms): a note of the first step
        // would go to the second one
        if(started && seq.ticCounter == 0) seq.ticCountMicro = 0;
    }
    r.playing = seq.playIng;
    const bool gateIn = cvParam(t, CvRecorder::param_::gateIn) != 0;

    bool step = started;
    // after a long wait of the loop (loading a sample) there may be several
    while(r.seen != seq.trkSteps[t])
    {
        r.seen++;
        const uint32_t done = r.core.steps();
        r.core.step();
        memcpy(r.cv[r.core.steps() & (TakeCore::SIZE - 1)], r.cv[done & (TakeCore::SIZE - 1)], CV_REC_LANES);
        r.place[r.core.steps() & (TakeCore::SIZE - 1)] = seq.pos[t];
        r.inPatt[r.core.steps() & (TakeCore::SIZE - 1)] = 255;
        if(r.state == CvTake::FREE && !muted) cvWriteStep(t, r, done, r.place[done & (TakeCore::SIZE - 1)], 0);
        step = true;
    }
    if(r.state == CvTake::FREE && seq.playIng && r.patt != seq.actPatt[t]) cvBeforeWriting(t, r);      // the next pattern goes on with it
    if(step)
    {
        r.place[r.core.steps() & (TakeCore::SIZE - 1)] = seq.pos[t];
        const tukraTrack& trk = pat[seq.actPatt[t]].trk[t];
        r.empty = !(euclMaskMode() && trk.euclDens > 1);    // the Euclid of the mask mode is not in the steps
        for(uint8_t s = 0; s <= trk.size && s < MAX_STEPS; s++) if(bitRead(trk.step[s].nChance, STEP_ON_BIT)) { r.empty = false; break; }
    }

    if(!seq.playIng)
    {
        if(r.note != 255) { cvCloseNote(t, r, r.sixth); r.note = 255; }     // stop() has ended it
        if(stopped && r.state == CvTake::FREE) cvWriteLast(t, r);
        if(r.state == CvTake::TAKING) { r.state = CvTake::ARMED; cvRecChanged(t); }     // starts over with the next PLAY
        // with REC on, play() must not play the first step of the pattern
        bitWrite(cvLive, t, r.state != CvTake::OFF && !muted);
        return;
    }

    const uint8_t sixth = seq.stepSixth(t);
    r.sixth = sixth;
    r.cv[r.core.steps() & (TakeCore::SIZE - 1)][seq.ticCountMicro % 6] = cvNow(t);     // the last value of the tic counts:
                                                // the answer to a clock pulse arrives a little after it
    // the downbeat is that of the master track, as with Sample REC
    const bool step16 = started || r.seen16 != seq.stepCount;
    r.seen16 = seq.stepCount;
    if(muted && r.state == CvTake::TAKING) { r.state = CvTake::ARMED; cvRecChanged(t); }
    if(r.state == CvTake::ARMED && cvParam(t, CvRecorder::param_::barMode) >= 3) { cvFreeStart(t, r); cvRecChanged(t); }   // MODE turned while waiting
    if(r.state == CvTake::ARMED && !muted && step16 && seq.barStart())
    {
        r.start = r.core.steps() + (step || sixth == 0 ? 0 : 1);    // a long step may still be running
        r.count = TakeCore::stepsOf(1 << cvParam(t, CvRecorder::param_::barMode), seq.stepLength(t));
        r.state = CvTake::TAKING;
        cvRecChanged(t);
    }
    if(r.state == CvTake::TAKING)
    {
        // in the last sixth of the last step, so that step 1 already comes from the pattern
        const int32_t passed = (int32_t)(r.core.steps() - r.start);
        if(passed >= r.count) cvTakeEnd(t, r, passed % r.count, 0);
        else if(passed + seq.stepAdvance(t) >= r.count && sixth == 5) cvTakeEnd(t, r, passed, 6);
    }

    const bool live = !muted && (r.state != CvTake::OFF || (gateIn && r.empty));
    if(live && !bitRead(cvLive, t)) seq.liveStart(t);               // ends a note of the pattern
    if(!live) cvNoteOff(t, r);
    bitWrite(cvLive, t, live);

    if(r.hold > 0) r.hold--;
    if(!gateIn) { cvNoteOff(t, r); return; }
    const bool edge = r.gate.update(cvVolts(cvParam(t, CvRecorder::param_::gateIn) - 1));
    if(!live) { r.wait = 0; return; }
    if(edge && r.gate.high) r.wait = CV_SETTLE + 1;
    if(r.wait > 0 && --r.wait == 0) cvNoteOn(t, r);
    else if(r.wait == 0 && !r.gate.high && r.hold == 0) cvNoteOff(t, r);
}

// ends the note that the CV Recorder or the GENSEQ of a track has sent. Those two take no notes themselves
FLASHMEM static bool cvSender(uint8_t t) { return chan[t].device == CV_RECORDER || chan[t].device == GENSEQ; }
FLASHMEM static void cvSentOff(uint8_t t)
{
    if(cvSentTo[t] == 0) return;
    uint8_t to = cvSentTo[t] - 1;
    cvSentTo[t] = 0;
    if(cvSender(to)) to = t;        // the two tracks have changed places
    if(cvSender(to)) return;
    const bool gen = chan[t].device == GENSEQ;
    if(gen && !seq.liveHeld(to)) return;
    if(gen || (deviceInfo[to] & IS_CHORDS)) seq.liveHold(to, false);
    seq.playSynth(to, false);
}

FLASHMEM static void cvRecorderBlock()
{
    bool any = false;
    for(uint8_t t = 0; t < MAX_TRACKS; t++)
    {
        CvTake*& r = cvTake[t];
        if(chan[t].device != CV_RECORDER || !(deviceInfo[t] & IS_DEVICE))
        {
            if(r != nullptr) { extmem_free(r); r = nullptr; bitClear(cvLive, t); cvSentOff(t); }     // replaced or moved
            continue;
        }
        any = true;
        if(r == nullptr)
        {
            r = (CvTake*)extmem_malloc(sizeof(CvTake));
            if(r == nullptr) continue;
            memset((void*)r, 0, sizeof(CvTake));
            r->first = true;
            r->note = 255;
        }
        cvTrackBlock(t, *r);
        // a chord that is not ended before the next one leaves its MIDI notes on: so the pattern of that track ends it
        if(cvSentTo[t] != 0 && (deviceInfo[cvSentTo[t] - 1] & IS_CHORDS)) seq.liveHold(cvSentTo[t] - 1, true);
    }
    if(!any) padsActive &= ~PADS_CV;
}

// the CV Recorder or the GENSEQ of a track sends a note (end of sequencer::playSynth). true: only inside, the gate output stays off
FLASHMEM bool cvRecorderSend(uint8_t t, bool on)
{
    const uint8_t out = cvParam(t, CvRecorder::param_::out);
    if(!on || cvSentTo[t] != out) cvSentOff(t);     // on without off: a slide
    if(out == 0) return false;
    bitClear(triggOut, t);
    const uint8_t to = out - 1;
    if(!on || cvSender(to) || (bitRead(seq.mute, to) && !seq.fill[to])) return true;
    const bool gen = chan[t].device == GENSEQ;
    if(gen) for(uint8_t& s : cvSentTo) if(s == to + 1) s = 0;       // of another one: it ends here
    seq.liveStart(to, gen || (deviceInfo[to] & IS_CHORDS));
    seq.note[to] = seq.note[t];
    if(!gen && chan[to].followProjectScale != 0) seq.note[to] = quantize(seq.note[to], projectScale[chan[to].followProjectScale]);
    seq.velocity[to] = seq.velocity[t];
    seq.slide[to] = seq.slide[t];
    cvSentTo[t] = to + 1;
    seq.playSynth(to, true);
    if(gen) seq.liveHold(to, true);
    return true;
}

#endif
