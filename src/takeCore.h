#ifndef take_core_h
#define take_core_h 1

// CV Recorder (Padbangers): the notes of the last steps, until they are written into the pattern. Plain C++, tested on the
// computer (tests/host/test_record.cpp).
//
// Time is counted in steps of the track and sixths of a step (the unit of tukraStep::leng). A note belongs to the nearest
// step, as with REC and Quantize REC on.

#include <stdint.h>
#include <string.h>

#include "coreFlash.h"

struct TakeNote
{
    uint8_t on;     // 0 = rest
    uint8_t note;
    uint8_t vel;
    uint8_t leng;   // sixths of a step, 1..192
};

class TakeCore
{
public:
    static const uint8_t SIZE = 128;        // a take of 64 steps, the current one and the next one; power of two
    static const uint8_t MAX_STEPS_ = 64;   // of a pattern

    CORE_FLASH void reset()
    {
        memset(ring, 0, sizeof(ring));
        now = 0;
        open = false;
    }

    // the track has moved to its next step
    CORE_FLASH void step()
    {
        now++;
        ring[(now + 1) & (SIZE - 1)].on = 0;    // the slot of the next step still holds an old one; this one may already
    }                                           // have a note that was played a little early

    // sixth: position inside the current step, 0..5
    CORE_FLASH void noteOn(uint8_t note, uint8_t vel, uint8_t sixth)
    {
        noteOff(sixth);
        openStep = now + (sixth >= 3 ? 1 : 0);
        TakeNote& n = ring[openStep & (SIZE - 1)];
        n.on = 1;
        n.note = note & 127;
        n.vel = vel & 127;
        n.leng = 1;
        open = true;
    }

    CORE_FLASH void noteOff(uint8_t sixth)
    {
        if(!open) return;
        open = false;
        if((int32_t)(now - openStep) > MAX_STEPS_) return;  // held so long that its slot belongs to another step
        ring[openStep & (SIZE - 1)].leng = openLength(sixth);
    }

    // a step; a note that is still held has its length so far
    CORE_FLASH TakeNote at(uint32_t step, uint8_t sixth) const
    {
        TakeNote n = ring[step & (SIZE - 1)];
        if(open && step == openStep) n.leng = openLength(sixth);
        return n;
    }

    // steps of the track in some bars of 16 sixteenths, as many as fit in a pattern
    CORE_FLASH static uint8_t stepsOf(uint8_t bars, uint8_t sixteenths)
    {
        const uint16_t n = bars * 16 / (sixteenths == 0 ? 1 : sixteenths);
        return n < 1 ? 1 : n > MAX_STEPS_ ? MAX_STEPS_ : (uint8_t)n;
    }

    uint32_t steps() const { return now; }
    bool held() const { return open; }
    uint32_t heldStep() const { return openStep; }

private:
    CORE_FLASH uint8_t openLength(uint8_t sixth) const
    {
        const int32_t l = (int32_t)(now - openStep) * 6 + sixth;
        return l < 1 ? 1 : l > 192 ? 192 : (uint8_t)l;
    }

    TakeNote ring[SIZE];
    uint32_t now;           // current step
    uint32_t openStep;      // step of the note that is still held
    bool open;
};

// Gate from a CV: on above 1.5 V, off below 0.8 V
struct CvGate
{
    bool high = false;
    // true if it has changed
    CORE_FLASH bool update(float volts)
    {
        const bool g = high ? volts > 0.8f : volts >= 1.5f;
        if(g == high) return false;
        high = g;
        return true;
    }
};

#endif
