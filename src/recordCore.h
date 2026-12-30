#ifndef record_core_h
#define record_core_h 1

// Recording (Padbangers): the parts of Sample REC and Session REC that do not depend on the hardware.
// Plain C++, tested on the computer (tests/host/test_record.cpp).

#include <stdint.h>
#include <string.h>

#include "coreFlash.h"

// Audio buffer, 16 bit stereo, interleaved. push() runs in the audio interrupt, everything else in the loop.
struct RecordBuffer
{
    enum Mode : uint8_t
    {
        OFF,
        ARMED,      // only keeps the last block, so that nothing is missing when the bar starts
        LINEAR,     // from the start of data until it is full (Sample REC)
        RING        // round and round; read says up to where it has been saved (Session REC)
    };

    int16_t* data = nullptr;
    uint32_t frames = 0;                // size of data; RING: a multiple of the block
    volatile uint32_t written = 0;      // frames since the start
    volatile uint32_t read = 0;
    volatile uint32_t lost = 0;         // frames that did not fit (RING)
    volatile uint32_t blocks = 0;
    volatile uint8_t mode = OFF;

    void push(const int16_t* left, const int16_t* right, uint32_t n)
    {
        uint32_t at = 0;
        switch(mode)
        {
            case ARMED:
                at = (blocks & 1) * n;
                break;
            case LINEAR:
                if(written + n > frames) return;
                at = written;
                break;
            case RING:
                if(written - read + n > frames) { lost += n; return; }
                at = written % frames;
                break;
            default:
                return;
        }
        int16_t* d = data + at * 2;
        for(uint32_t i = 0; i < n; i++)
        {
            *d++ = left != nullptr ? left[i] : 0;
            *d++ = right != nullptr ? right[i] : 0;
        }
        blocks++;
        if(mode != ARMED) written += n;
    }

    CORE_FLASH void arm(int16_t* buffer, uint32_t size, Mode m)
    {
        mode = OFF;
        data = buffer;
        frames = size;
        written = read = lost = blocks = 0;
        mode = m;
    }

    // ARMED -> LINEAR, with the audio interrupt off. newBlock: the last block already belongs to the recording
    CORE_FLASH void startLinear(bool newBlock, uint32_t n)
    {
        written = 0;
        if(newBlock)
        {
            if(((blocks - 1) & 1) != 0) memcpy(data, data + n * 2, n * 4);
            written = n;
        }
        mode = LINEAR;
    }
};

// Length of a loop in frames. measured: between the first and the last step of the recording, which can only be seen
// with the precision of an audio block. exact: from the tempo; it is the one that counts if both agree.
FLASHMEM static inline uint32_t loopFrames(uint32_t measured, float exact, float sampleRate)
{
    const uint32_t e = (uint32_t)(exact + 0.5f);
    const uint32_t d = measured > e ? measured - e : e - measured;
    return (float)d <= sampleRate * 0.010f ? e : measured;
}

// The loop must not click when it starts, stops or repeats
FLASHMEM static inline void fadeEnds(int16_t* data, uint32_t frames, uint32_t in, uint32_t out)
{
    if(frames < in + out) return;
    for(uint32_t i = 0; i < in; i++)
    {
        const int32_t g = (int32_t)(i * 256 / in);
        data[i * 2] = (int16_t)(data[i * 2] * g / 256);
        data[i * 2 + 1] = (int16_t)(data[i * 2 + 1] * g / 256);
    }
    int16_t* end = data + (frames - out) * 2;
    for(uint32_t i = 0; i < out; i++)
    {
        const int32_t g = (int32_t)((out - 1 - i) * 256 / out);
        end[i * 2] = (int16_t)(end[i * 2] * g / 256);
        end[i * 2 + 1] = (int16_t)(end[i * 2 + 1] * g / 256);
    }
}

// WAV header, 16 bit stereo. size: 44, or more: the space up to size is a chunk that programs skip (JUNK), so that the
// audio starts on a sector
FLASHMEM static inline void wavHeader(uint8_t* h, uint32_t size, uint32_t frames, uint32_t sampleRate)
{
    const uint32_t bytes = frames * 4;
    memset(h, 0, size);
    auto put = [&](uint32_t at, uint32_t v) { for(uint8_t i = 0; i < 4; i++) h[at + i] = (uint8_t)(v >> (8 * i)); };
    memcpy(h, "RIFF", 4);
    put(4, size - 8 + bytes);
    memcpy(h + 8, "WAVEfmt ", 8);
    put(16, 16);
    put(20, 1 | (2u << 16));            // PCM, stereo
    put(24, sampleRate);
    put(28, sampleRate * 4);
    put(32, 4 | (16u << 16));           // bytes per frame, bits
    if(size > 44)
    {
        memcpy(h + 36, "JUNK", 4);
        put(40, size - 36 - 8 - 8);
    }
    memcpy(h + size - 8, "data", 4);
    put(size - 4, bytes);
}

// Where Session REC writes: blocks of 512 bytes, without waiting
struct BlockWriter
{
    enum Result : uint8_t { IDLE, BUSY, DONE, FAILED };
    virtual bool start(uint32_t sector, const uint8_t* src, uint16_t count) = 0;
    virtual Result poll() = 0;
};

// Takes the audio from the ring to the file, which is one single range of sectors reserved before starting: the header
// and then the audio. Never waits: one small step per call.
// Kind to the stick: the audio is one straight line of writes that start at multiples of CHUNK, like its memory pages, and
// the jump back to the header is rare. A small write somewhere else can cost even a fast stick some hundred ms.
class SessionWriter
{
public:
    static const uint32_t CHUNK = 16384;            // bytes per write
    static const uint32_t CHUNK_FRAMES = CHUNK / 4;
    static const uint32_t HEADER_FIRST = 11;        // chunks until the header is written again: about 1 s, then twice
    static const uint32_t HEADER_MOST = 323;        // as many each time, up to about 30 s

    enum State : uint8_t
    {
        STOPPED,
        RUNNING,
        FINISHING,  // no new audio: the rest and the last header
        COMPLETE,
        ERROR
    };

    // buffer: CHUNK bytes in the internal RAM, aligned to 32. Everything goes through it: the USB hardware cannot be fed from
    // the PSRAM of the ring, which is too slow for a packet at full speed
    CORE_FLASH void begin(RecordBuffer* ring_, BlockWriter* out_, uint8_t* buffer_, uint32_t firstSector, uint32_t sectors, uint32_t rate_)
    {
        ring = ring_;
        out = out_;
        buffer = buffer_;
        first = firstSector;
        headerSectors = CHUNK / 512 - first % (CHUNK / 512);
        maxFrames = (sectors - headerSectors) * 128;
        maxFrames -= maxFrames % CHUNK_FRAMES;
        rate = rate_;
        done = 0;
        sending = 0;
        sinceHeader = headerEvery = 0;  // the first header goes first: the file is a valid WAV from the start
        full = false;
        highest = 0;
        state = RUNNING;
    }

    // the caller has already stopped the ring
    CORE_FLASH void finish() { if(state == RUNNING) state = FINISHING; }

    CORE_FLASH void service()
    {
        if(state != RUNNING && state != FINISHING) return;
        const uint32_t waiting = ring->written - ring->read;
        if(waiting > highest) highest = waiting;
        switch(out->poll())
        {
            case BlockWriter::BUSY:
                return;
            case BlockWriter::FAILED:
                state = ERROR;
                return;
            case BlockWriter::DONE:
                if(sending == HEADER) { if(last) { state = COMPLETE; return; } }
                else { done += sending; ring->read += sending; }
                sending = 0;
                break;
            default:
                if(sending != 0) { state = ERROR; return; }     // the drive has forgotten it: unplugged
                break;
        }
        if(sinceHeader >= headerEvery) { sendHeader(false); return; }
        const uint32_t ready = ring->written - ring->read;
        if(ready >= CHUNK_FRAMES)
        {
            if(done + CHUNK_FRAMES > maxFrames) { full = true; state = FINISHING; sendHeader(true); return; }
            send(CHUNK_FRAMES, CHUNK / 512);
        }
        else if(state == FINISHING)
        {
            if(ready == 0 || done + ready > maxFrames) { sendHeader(true); return; }
            send(ready, (uint16_t)((ready * 4 + 511) / 512));   // what follows in the last sector is not in the header
        }
    }

    State getState() const { return state; }
    uint32_t savedFrames() const { return done; }
    bool isFull() const { return full; }
    uint32_t highestLevel() const { return highest; }   // frames waiting in the ring, at worst
    uint64_t fileBytes() const { return headerSectors * 512 + (uint64_t)done * 4; }

private:
    static const uint32_t HEADER = 0xFFFFFFFF;

    CORE_FLASH void send(uint32_t frames, uint16_t sectors)
    {
        memcpy(buffer, ring->data + (ring->read % ring->frames) * 2, frames * 4);
        if(!out->start(first + headerSectors + done / 128, buffer, sectors)) { state = ERROR; return; }
        sending = frames;
        sinceHeader++;
    }

    CORE_FLASH void sendHeader(bool last_)
    {
        last = last_;
        wavHeader(buffer, headerSectors * 512, done, rate);
        if(!out->start(first, buffer, (uint16_t)headerSectors)) { state = ERROR; return; }
        sending = HEADER;
        sinceHeader = 0;
        headerEvery = headerEvery == 0 ? HEADER_FIRST : headerEvery * 2 < HEADER_MOST ? headerEvery * 2 : HEADER_MOST;
    }

    RecordBuffer* ring = nullptr;
    BlockWriter* out = nullptr;
    uint8_t* buffer = nullptr;
    uint32_t first = 0;
    uint32_t maxFrames = 0;
    uint32_t rate = 44100;
    uint32_t done = 0;              // frames in the file, always a multiple of the chunk until the end
    uint32_t sending = 0;           // frames on their way, or HEADER
    uint32_t sinceHeader = 0;
    uint32_t headerEvery = 0;
    uint32_t headerSectors = 32;    // 1 to 32: the audio starts at a multiple of CHUNK on the stick
    uint32_t highest = 0;
    bool last = false;
    bool full = false;
    State state = STOPPED;
};

#endif
