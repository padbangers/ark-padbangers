// Tests of Sample REC, Session REC and the CV Recorder: src/recordCore.h and src/takeCore.h
#include <cstdio>
#include <cstdlib>
#include <vector>
#include <cmath>
#include "../../src/recordCore.h"
#include "../../src/sessionName.h"
#include <string>
#include "../../src/takeCore.h"

static int failed = 0;
static void check(bool ok, const char* what)
{
    printf("%s %s\n", ok ? "ok  " : "FAIL", what);
    if(!ok) failed++;
}

static int16_t L[64], R[64];
static uint32_t clockFrames = 0;
static void block(RecordBuffer& b, bool silent = false)
{
    for(int i = 0; i < 64; i++, clockFrames++) { L[i] = (int16_t)(clockFrames & 0x7FFF); R[i] = (int16_t)~L[i]; }
    b.push(silent ? nullptr : L, silent ? nullptr : R, 64);
}

static void testBuffer()
{
    std::vector<int16_t> mem(64 * 10 * 2);
    RecordBuffer b;
    block(b);
    check(b.written == 0 && b.blocks == 0, "off: nothing is written");

    // the last block before or after the start, in both halves
    for(int before = 1; before < 5; before++) for(int fresh = 0; fresh < 2; fresh++)
    {
        b.arm(mem.data(), 640, RecordBuffer::ARMED);
        clockFrames = 0;
        for(int i = 0; i < before; i++) block(b);
        const uint32_t from = fresh ? clockFrames - 64 : clockFrames;
        b.startLinear(fresh, 64);
        for(int i = 0; i < 20; i++) block(b);
        bool ok = b.written == 640;
        for(uint32_t i = 0; i < b.written; i++) if(mem[i * 2] != (int16_t)(from + i) || mem[i * 2 + 1] != (int16_t)~(from + i)) ok = false;
        char msg[80];
        snprintf(msg, sizeof(msg), "start after %d blocks, %s: no gap, stops when full", before, fresh ? "last one kept" : "last one dropped");
        check(ok, msg);
    }

    b.arm(mem.data(), 640, RecordBuffer::LINEAR);
    block(b, true);
    check(b.written == 64 && mem[0] == 0 && mem[127] == 0, "no signal is recorded as silence");

    b.arm(mem.data(), 640, RecordBuffer::RING);
    for(int i = 0; i < 12; i++) block(b);
    check(b.written == 640 && b.lost == 128, "ring full: the rest is counted as lost");
    b.read += 128;
    block(b);
    check(b.written == 704 && b.lost == 128, "ring goes on when there is room");
}

static void testLoop()
{
    // 120 BPM, 1 bar = 2 s = 88200 frames
    check(loopFrames(88200 + 64, 88200.0f, 44100.0f) == 88200, "loop: exact length from the tempo");
    check(loopFrames(88200 - 400, 88200.0f, 44100.0f) == 88200, "loop: 9 ms off, still the tempo");
    check(loopFrames(90000, 88200.0f, 44100.0f) == 90000, "loop: tempo changed, the measured length");
    std::vector<int16_t> d(1000 * 2, 32767);
    for(size_t i = 1; i < d.size(); i += 2) d[i] = -32768;
    fadeEnds(d.data(), 1000, 16, 128);
    check(d[0] == 0 && d[1] == 0 && d[1998] == 0 && d[1999] == 0, "loop: starts and ends at zero");
    check(d[32] == 32767 && d[(1000 - 129) * 2] == 32767, "loop: the rest is untouched");
    int step = 0;
    for(int i = 1; i < 1000; i++) step = std::max(step, abs(d[i * 2] - d[i * 2 - 2]));
    check(step <= 2200, "loop: no jump in the fades");
}

static uint32_t le(const uint8_t* p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }

// walks the chunks as a WAV reader does; returns the position of the audio, 0 if the file is wrong
static uint32_t readWav(const std::vector<uint8_t>& f, uint32_t& bytes)
{
    if(memcmp(&f[0], "RIFF", 4) || memcmp(&f[8], "WAVE", 4)) return 0;
    const uint32_t end = le(&f[4]) + 8;
    uint32_t at = 12;
    bool fmt = false;
    while(at + 8 <= end)
    {
        const uint32_t size = le(&f[at + 4]);
        if(!memcmp(&f[at], "fmt ", 4)) fmt = size == 16 && le(&f[at + 8]) == 0x20001 && le(&f[at + 12]) == 44100 && le(&f[at + 16]) == 176400 && le(&f[at + 20]) == 0x100004;
        if(!memcmp(&f[at], "data", 4)) { bytes = size; return fmt && at + 8 + size == end ? at + 8 : 0; }
        at += 8 + size;
    }
    return 0;
}

struct FakeStick : BlockWriter
{
    std::vector<uint8_t> disk;
    uint32_t base = 1000, sectors;
    int delay = 0, left = 0, failAt = -1, count = 0;
    bool busy = false, outside = false, gone = false;
    const uint8_t* src = nullptr;
    uint32_t sector = 0, n = 0;
    explicit FakeStick(uint32_t s) : disk(s * 512, 0xEE), sectors(s) {}
    bool start(uint32_t sec, const uint8_t* s, uint16_t c) override
    {
        if(busy || gone) return false;
        if(sec < base || sec + c > base + sectors) { outside = true; return false; }
        busy = true; left = delay; src = s; sector = sec - base; n = c;
        return true;
    }
    Result poll() override
    {
        if(gone) { busy = false; return IDLE; }
        if(!busy) return IDLE;
        if(left-- > 0) return BUSY;
        busy = false;
        if(count++ == failAt) return FAILED;
        memcpy(&disk[sector * 512], src, n * 512);
        return DONE;
    }
};

static bool audioOk(const std::vector<uint8_t>& f, uint32_t at, uint32_t frames)
{
    for(uint32_t i = 0; i < frames; i++)
    {
        const int16_t l = (int16_t)(f[at + i * 4] | f[at + i * 4 + 1] << 8);
        if(l != (int16_t)(i & 0x7FFF)) return false;
    }
    return true;
}

static void testSession()
{
    const uint32_t ringFrames = 65536;
    std::vector<int16_t> mem(ringFrames * 2);
    alignas(32) static uint8_t header[SessionWriter::CHUNK];
    const uint32_t start = (32 - 1000 % 32) * 512;
    for(uint32_t base : {1000, 1024, 1023}) for(int blocks : {0, 1, 3, 256, 300, 5000, 5001})
    {
        RecordBuffer b;
        FakeStick stick(20000);
        stick.base = base;
        const uint32_t start = (32 - base % 32) * 512;
        SessionWriter w;
        stick.delay = 3;
        clockFrames = 0;
        b.arm(mem.data(), ringFrames, RecordBuffer::RING);
        w.begin(&b, &stick, header, stick.base, stick.sectors, 44100);
        bool alwaysValid = true;
        for(int i = 0; i < blocks; i++)
        {
            block(b);
            w.service();
            uint32_t n = 0;
            if(i > 10 && readWav(stick.disk, n) == 0) alwaysValid = false;
        }
        b.mode = RecordBuffer::OFF;
        w.finish();
        int guard = 0;
        while(w.getState() == SessionWriter::FINISHING && guard++ < 1000) w.service();
        uint32_t bytes = 0;
        const uint32_t at = readWav(stick.disk, bytes);
        char msg[80];
        snprintf(msg, sizeof(msg), "session of %d blocks: complete, valid at any moment", blocks);
        check(w.getState() == SessionWriter::COMPLETE && at == start && bytes == (uint32_t)blocks * 256 && b.lost == 0
            && alwaysValid && audioOk(stick.disk, at, blocks * 64) && w.fileBytes() == start + bytes && !stick.outside, msg);
    }
    {   // a pause of the stick shorter than the ring
        RecordBuffer b; FakeStick stick(20000); SessionWriter w;
        clockFrames = 0;
        b.arm(mem.data(), ringFrames, RecordBuffer::RING);
        w.begin(&b, &stick, header, stick.base, stick.sectors, 44100);
        for(int i = 0; i < 3000; i++) { stick.delay = 2; block(b); w.service(); if(i == 500) { while(!stick.busy) { block(b); w.service(); i++; } stick.left = 700; } }
        b.mode = RecordBuffer::OFF; w.finish();
        for(int i = 0; i < 1000 && w.getState() == SessionWriter::FINISHING; i++) w.service();
        uint32_t bytes = 0; const uint32_t at = readWav(stick.disk, bytes);
        check(b.lost == 0 && at && bytes == clockFrames * 4 && audioOk(stick.disk, at, clockFrames) && w.highestLevel() >= 700 * 64, "slow stick: 1 s pause, nothing lost");
    }
    {   // the audio in one line, at multiples of 16 KB; the header seldom
        RecordBuffer b; FakeStick stick(200000); SessionWriter w;
        b.arm(mem.data(), ringFrames, RecordBuffer::RING);
        w.begin(&b, &stick, header, stick.base, stick.sectors, 44100);
        uint32_t next = stick.base + start / 512, last = 0; int headers = 0; bool line = true;
        for(int i = 0; i < 689 * 100; i++)      // 100 s
        {
            block(b); w.service();
            const uint32_t at = stick.base + stick.sector;
            if(!stick.busy || at == last) continue;
            last = at;
            if(stick.sector == 0) { headers++; continue; }
            line = line && at == next && at % 32 == 0;
            next += 32;
        }
        check(line && b.lost == 0, "session: audio in one line, aligned");
        check(headers >= 6 && headers <= 8, "session: 6 to 8 headers in 100 s");
    }
    {   // file full
        RecordBuffer b; FakeStick stick(200); SessionWriter w;
        clockFrames = 0;
        b.arm(mem.data(), ringFrames, RecordBuffer::RING);
        w.begin(&b, &stick, header, stick.base, stick.sectors, 44100);
        for(int i = 0; i < 2000; i++) { block(b); w.service(); }
        uint32_t bytes = 0; const uint32_t at = readWav(stick.disk, bytes);
        check(w.getState() == SessionWriter::COMPLETE && w.isFull() && at && bytes == 5 * 16384 && audioOk(stick.disk, at, bytes / 4) && !stick.outside, "file full: closed, nothing outside its sectors");
    }
    {
        RecordBuffer b; FakeStick stick(20000); SessionWriter w;
        b.arm(mem.data(), ringFrames, RecordBuffer::RING);
        w.begin(&b, &stick, header, stick.base, stick.sectors, 44100);
        stick.failAt = 2;
        for(int i = 0; i < 2000; i++) { block(b); w.service(); }
        check(w.getState() == SessionWriter::ERROR, "write error: stops");
        b.arm(mem.data(), ringFrames, RecordBuffer::RING);
        stick.failAt = -1; stick.busy = false; stick.delay = 5;
        w.begin(&b, &stick, header, stick.base, stick.sectors, 44100);
        for(int i = 0; i < 2000; i++) { if(i == 1600) stick.gone = true; block(b); w.service(); }
        uint32_t bytes = 0;
        check(w.getState() == SessionWriter::ERROR && readWav(stick.disk, bytes) == start && bytes > 0, "stick pulled out: stops, the file is still valid");
    }
    uint8_t h[512];
    wavHeader(h, 44, 1000, 44100);
    std::vector<uint8_t> f(h, h + 44);
    f.resize(44 + 4000);
    uint32_t bytes = 0;
    check(readWav(f, bytes) == 44 && bytes == 4000, "sample: usual 44 byte header");
}

static void testTake()
{
    TakeCore c;
    // loops of 1 to 64 steps, notes played on time, late and up to half a step early
    bool notes = true, lengths = true;
    for(int early : {0, 1}) for(int count : {1, 5, 8, 16, 32, 64}) for(int from : {0, 1, 7, 130})
    {
        c.reset();
        const int last = from + count - 1;
        for(int s = 0; s <= last; s++)
        {
            if(s > 0) c.step();
            if(!early && s % 3 != 1) { c.noteOn((uint8_t)(s % 100), 100, 1); if(s < last) c.noteOff(3); }
            if(early && (s + 1) % 3 != 1) c.noteOn((uint8_t)((s + 1) % 100), 100, 5);
        }
        for(int i = 0; i < count; i++)
        {
            const int s = from + i;
            const TakeNote n = c.at(s, 6);
            const bool on = s % 3 != 1 && !(early && s == 0);
            if(n.on != on || (on && n.note != s % 100)) notes = false;
            if(!early && on && n.leng != (s < last ? 3 : 6)) lengths = false;
        }
    }
    check(notes, "take: notes and rests in their steps, early ones too");
    check(lengths, "take: lengths, also of the note that is still held");
    c.reset();
    for(int i = 0; i < 4; i++) c.step();
    c.noteOn(50, 90, 0);
    for(int i = 0; i < 5; i++) c.step();
    check(c.held() && c.heldStep() == 4 && c.at(4, 3).leng == 33, "take: a held note has the length so far");
    c.noteOn(51, 90, 1);
    check(c.at(4, 0).leng == 31 && c.heldStep() == 9, "take: legato closes the one before");
    for(int i = 0; i < 200; i++) c.step();
    c.noteOff(0);
    bool clean = true;
    for(int i = 0; i < 64; i++) clean = clean && !c.at(c.steps() - i, 0).on;
    check(clean, "take: old notes disappear");
    check(TakeCore::stepsOf(1, 1) == 16 && TakeCore::stepsOf(4, 1) == 64 && TakeCore::stepsOf(4, 2) == 32 && TakeCore::stepsOf(1, 32) == 1 && TakeCore::stepsOf(8, 1) == 64 && TakeCore::stepsOf(1, 0) == 16, "take: steps of some bars, 64 at most");
    CvGate g;
    check(!g.update(1.4f) && g.update(1.6f) && g.high && !g.update(1.0f) && g.update(0.7f) && !g.high, "gate: 1.5 V on, 0.8 V off");
}

static void testSessionName()
{
    bool same = true;
    for(uint32_t d = 0; d <= SESSION_DAY_MAX; d++) same = same && sessionDay(sessionDate(d)) == d;
    check(same, "date: every day there and back");
    char t[12], p[SESSION_PROJECT], path[SESSION_PATH];
    auto text = [&](uint16_t day) { sessionDateText(t, day); return std::string(t); };
    check(text(SESSION_DAY_MIN) == "2026-01-01" && text(SESSION_DAY_FIRST) == "2027-01-01" && text(SESSION_DAY_MAX) == "2099-12-31" && text(0xFFFF) == "SET", "date: known days");
    check(sessionDayMove(0xFFFF, 1, false) == SESSION_DAY_FIRST && text(sessionDayMove(SESSION_DAY_FIRST, -2, false)) == "2026-12-30", "date: first turn");
    const uint16_t jan = sessionDay({2028, 1, 31});
    check(text(sessionDayMove(jan, 1, true)) == "2028-02-29" && text(sessionDayMove(jan, -1, true)) == "2027-12-31" && text(sessionDayMove(jan, 13, true)) == "2029-02-28", "date: months");
    check(sessionDayMove(SESSION_DAY_MIN, -5, false) == SESSION_DAY_MIN && sessionDayMove(SESSION_DAY_MIN, -5, true) == SESSION_DAY_MIN && sessionDayMove(SESSION_DAY_MAX, 5, true) == SESSION_DAY_MAX && sessionDayMove(SESSION_DAY_MAX, 5, false) == SESSION_DAY_MAX, "date: ends");
    auto project = [&](const char* n, uint8_t max) { sessionProject(p, n, max); return std::string(p); };
    check(project("PROJECT 1", 15) == "PROJECT 1" && project("  A/B:C?  ", 15) == "A_B_C_" && project("END. .", 15) == "END" && project("     ", 15) == "NO NAME" && project("", 15) == "NO NAME" && project("FIFTEEN CHARS 5XX", 15) == "FIFTEEN CHARS 5" && project("\x01\xe4", 15) == "__", "project as a file name");
    auto full = [&](const char* n, uint16_t day, uint16_t take) { sessionPath(path, n, day, take); return std::string(path); };
    const uint16_t day = sessionDay({2026, 12, 30});
    check(full("DUB", day, 1) == "/Recordings/DUB/2026-12-30 DUB.WAV" && full("DUB", day, 12) == "/Recordings/DUB/2026-12-30 DUB 12.WAV" && full("DUB", 0xFFFF, 2) == "/Recordings/DUB/DUB 2.WAV", "path");
    check(full("SIXTEEN CHARS 16", day, 999).size() < SESSION_PATH - 1, "path: the longest");
}

int main()
{
    testBuffer();
    testLoop();
    testSession();
    testTake();
    testSessionName();
    printf(failed ? "%d FAILED\n" : "ALL PASS\n", failed);
    return failed != 0;
}
