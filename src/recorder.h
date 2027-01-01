#ifndef recorder_h
#define recorder_h 1

// Padbangers recording, all of it in FLASHMEM except the copy in the audio interrupt (RecordTap::update):
//   Sample REC    a loop of 1 to 8 bars, from the master or a track, into a slot of the sampler and to the SD
//   Session REC   the master to a USB stick, for as long as wanted
//   CV Recorder   CV and gate into the pattern (cvRecorder.h)
// They share padsActive: with nothing running, the loop only looks at that byte. The logic that does not depend on the
// hardware is in recordCore.h and takeCore.h (tests/host/test_record.cpp).
// Map: docs/mapa/grabacion.md

#include <smalloc.h>
#include "recordCore.h"
#include "sessionName.h"
#include "audioElements.h"

enum PadsActive : uint8_t { PADS_SAMPLE = 1, PADS_SAVE = 2, PADS_SESSION = 4, PADS_CV = 8 };
uint8_t padsActive = 0;

#include "cvRecorder.h"
#include "genSeq.h"

class RecordTap : public AudioStream
{
public:
    RecordTap();
    RecordBuffer buf;

    void update() override
    {
        audio_block_t* l = receiveReadOnly(0);
        audio_block_t* r = receiveReadOnly(1);
        buf.push(l != nullptr ? l->data : nullptr, r != nullptr ? r->data : nullptr, AUDIO_BLOCK_SAMPLES);
        if(l != nullptr) release(l);
        if(r != nullptr) release(r);
    }

    // without a cable the audio library does not call update(): it costs nothing
    FLASHMEM void plug(AudioStream& l, uint8_t outL, AudioStream& r, uint8_t outR)
    {
        unplug();
        cable[0].connect(l, outL, *this, 0);
        cable[1].connect(r, outR, *this, 1);
    }
    FLASHMEM void unplug()
    {
        cable[0].disconnect();
        cable[1].disconnect();
    }

private:
    audio_block_t* inputQueueArray[2];
    AudioConnection cable[2];
};

FLASHMEM RecordTap::RecordTap() : AudioStream(2, inputQueueArray) {}

RecordTap sampleTap;
RecordTap sessionTap;

FLASHMEM static void recordTime(char* buffer, uint32_t seconds)
{
    sprintf(buffer, "%lu:%02lu", (unsigned long)(seconds / 60), (unsigned long)(seconds % 60));
}

// ---- Saving a recording to the SD ------------------------------------------------------------------------------
// RAW first, then the sample table: from there on the sample exists. The WAV comes last; "Update from SD" deletes a RAW
// that has no WAV. A few KB per audio block and only when the card is free, so that the SD SAMPLER can go on reading.

namespace recSave
{
    enum Stage : uint8_t { IDLE, FOLDERS, RAW_OPEN, RAW_DATA, TABLE_OPEN, TABLE_DATA, TABLE_SWAP, WAV_OPEN, WAV_DATA };
    Stage stage = IDLE;
    int16_t* data = nullptr;
    uint32_t bytes = 0;
    uint32_t offset = 0;
    uint8_t bank = 0, index = 0;
    uint8_t* table = nullptr;       // image of WAVTABLE.DAT
    uint32_t tableBytes = 0;
    FsFile file;
    const uint32_t PIECE = 4096;
    static const char TABLE_NEW[] = "/SAMPLES/WAVTABLE.NEW";

    FLASHMEM static uint8_t percent()
    {
        const uint32_t done = stage < TABLE_OPEN ? (stage == RAW_DATA ? offset : 0) : bytes + (stage == WAV_DATA ? offset : 0);
        return (uint8_t)((uint64_t)done * 100 / (2ULL * bytes + 1));
    }

    FLASHMEM static void path(char* out, bool wav)
    {
        sprintf(out, "%s/%d/%s", wav ? SD_WAV_FOLDER : SAMPLES_FOLDER, bank + 1, audioTable[bank][index].fileName);
        if(wav) strcpy(strrchr(out, '.'), ".wav");
    }

    FLASHMEM static void end(bool ok)
    {
        if(file) file.close();
        if(table != nullptr) { extmem_free(table); table = nullptr; }
        if(!ok)
        {
            printMsg("REC not saved: SD error", false);
            messageHoldMs = MESSAGE_HOLD_LONG;
            // not even in the table: the next recording gets the same id, and a project must not load that one instead
            if(stage < TABLE_OPEN) for(uint8_t t = 0; t < MAX_TRACKS; t++)
            {
                for(uint16_t& id : chan[t].samples) if(id == recSavingId) id = EMPTY_SAMPLE;
                SamplePoolManager* pool = trackSamplePool(t);
                if(pool != nullptr) pool->forget(recSavingId);
            }
        }
        stage = IDLE;
        recSavingId = EMPTY_SAMPLE;
        // if the slot has another sample by now, the pool has left the memory to us
        const bool ours = poolHeldFree;
        poolHeld = nullptr;
        poolHeldFree = false;
        if(ours) extmem_free(data);
        data = nullptr;
        padsActive &= ~PADS_SAVE;
        displayNeedsUpdate = true;
    }

    // inPool: a slot plays from this memory
    FLASHMEM static void begin(int16_t* data_, uint32_t frames, bool inPool)
    {
        data = data_;
        bytes = frames * 4;
        offset = 0;
        poolHeld = data_;
        poolHeldFree = !inPool;
        stage = FOLDERS;
        padsActive |= PADS_SAVE;
    }

    // one step; false when it has failed
    FLASHMEM static bool step()
    {
        char name[64];
        switch(stage)
        {
            case FOLDERS:
                if(!createSampleBankFolder(bank) || !ensureSDWavBankFolder(bank)) return false;
                stage = RAW_OPEN;
                return true;

            case RAW_OPEN:
                path(name, false);
                file = SD.sdfs.open(name, O_WRONLY | O_CREAT | O_TRUNC);
                if(!file || !file.preAllocate(bytes)) return false;
                offset = 0;
                stage = RAW_DATA;
                return true;

            case RAW_DATA:
            {
                const uint32_t n = min(PIECE, bytes - offset);
                if(file.write((const uint8_t*)data + offset, n) != n) return false;
                offset += n;
                if(offset < bytes) return true;
                if(!file.close()) return false;
                stage = TABLE_OPEN;
                return true;
            }

            case TABLE_OPEN:
            {
                AudioFileEntry& e = audioTable[bank][index];
                e.size = bytes / 4;
                e.channels = 2;
                e.valid = true;
                maxWav[bank] = index + 1;
                // as saveAudioTable(), which waits for the card and makes the SD SAMPLERs let go of their files
                tableBytes = sizeof(int16_t) * MAX_SAMPLE_BANKS;
                for(uint8_t b = 0; b < MAX_SAMPLE_BANKS; b++) tableBytes += maxWav[b] * sizeof(AudioFileEntry);
                table = (uint8_t*)extmem_malloc(tableBytes);
                if(table == nullptr) return false;
                uint8_t* p = table;
                memcpy(p, maxWav, sizeof(int16_t) * MAX_SAMPLE_BANKS);
                p += sizeof(int16_t) * MAX_SAMPLE_BANKS;
                for(uint8_t b = 0; b < MAX_SAMPLE_BANKS; b++)
                {
                    memcpy(p, audioTable[b], maxWav[b] * sizeof(AudioFileEntry));
                    p += maxWav[b] * sizeof(AudioFileEntry);
                }
                file = SD.sdfs.open(TABLE_NEW, O_WRONLY | O_CREAT | O_TRUNC);
                if(!file) return false;
                offset = 0;
                stage = TABLE_DATA;
                return true;
            }

            case TABLE_DATA:
            {
                const uint32_t n = min(PIECE, tableBytes - offset);
                if(file.write(table + offset, n) != n) return false;
                offset += n;
                if(offset < tableBytes) return true;
                if(!file.close()) return false;
                extmem_free(table);
                table = nullptr;
                stage = TABLE_SWAP;
                return true;
            }

            case TABLE_SWAP:
                SD.remove(WAV_TABLE_FILE);
                if(!SD.rename(TABLE_NEW, WAV_TABLE_FILE)) return false;
                recSavingId = EMPTY_SAMPLE;     // the sample can be read from the card
                offset = 0;
                stage = WAV_OPEN;
                return true;

            case WAV_OPEN:
            {
                path(name, true);
                file = SD.sdfs.open(name, O_WRONLY | O_CREAT | O_TRUNC);
                if(!file || !file.preAllocate(bytes + 44)) return false;
                uint8_t header[44];
                wavHeader(header, sizeof(header), bytes / 4, 44100);
                if(file.write(header, sizeof(header)) != sizeof(header)) return false;
                stage = WAV_DATA;
                return true;
            }

            case WAV_DATA:
            {
                // the first piece up to a whole sector: the others go to the card without a copy
                const uint32_t n = min(offset == 0 ? PIECE - 44 : PIECE, bytes - offset);
                if(file.write((const uint8_t*)data + offset, n) != n) return false;
                offset += n;
                if(offset < bytes) return true;
                if(!file.close()) return false;
                end(true);
                return true;
            }

            default:
                return true;
        }
    }

    // the SD SAMPLER has no slots: it plays the recording once it is on the card
    int8_t sdTrack = -1;
}

FLASHMEM static void recTrackParam(uint8_t t, uint8_t param, uint8_t val)
{
    chan[t].scn[selScene].deviceParams[param] = val;
    updateScene(param, t);
    sendParam(t, param, trkScn[t][param]);
}

FLASHMEM static void recSaveService()
{
    if(SD.sdfs.card()->isBusy()) return;
    const recSave::Stage before = recSave::stage;
    if(!recSave::step()) { recSave::sdTrack = -1; recSave::end(false); return; }
    if(before == recSave::TABLE_SWAP && recSave::sdTrack >= 0)
    {
        const uint8_t t = recSave::sdTrack;
        recSave::sdTrack = -1;
        if(chan[t].device == SAMPLE_PLAYER)
        {
            // first the sample: the parameter of the bank puts together the name of the file
            recTrackParam(t, samplePlayer::param_::setSample, recSave::index);
            recTrackParam(t, samplePlayer::param_::setSampleBank, recSave::bank);
        }
    }
}

// Waits until everything is on the card. For whatever reads or changes the samples (projects, import, Computer Link)
FLASHMEM void recFinishSaving()
{
    while(recSave::stage != recSave::IDLE)
    {
        recSaveService();
        yield();
    }
}

// ---- Sample REC --------------------------------------------------------------------------------------------------

namespace recSample
{
    enum State : uint8_t { IDLE, WAITING, RECORDING };
    enum Target : uint8_t { FREE_SLOT, FIRST_SLOT = 1, SD_ONLY = 17 };
    const uint8_t NO_SLOT = 255;

    // menu
    uint8_t source = 0;             // 0 = master, 1-16 = track
    uint8_t length = 0;             // 1, 2, 4 or 8 bars
    uint8_t target = FREE_SLOT;     // or 1-16, or SD_ONLY

    State state = IDLE;
    int16_t* data = nullptr;
    uint8_t track, slot, bars, sdBank;
    uint16_t units;                 // thirds of a 16th since the start: a triplet step is 4, a normal one 3
    uint32_t length_;               // frames of the loop; 0 = the bars are not over yet
    uint32_t lastStep;
    bool wasPlaying;
}

FLASHMEM static float recExactFrames(uint8_t bars)
{
    return bars * 96.0f * seq.tempoCoef * seq.ticMainRef * 1e-6f * newSampleRate;   // 24 tics per quarter note
}

FLASHMEM static void recSampleFree()
{
    AudioNoInterrupts();
    sampleTap.buf.mode = RecordBuffer::OFF;
    AudioInterrupts();
    sampleTap.unplug();
    recSample::state = recSample::IDLE;
    padsActive &= ~PADS_SAMPLE;
    displayNeedsUpdate = true;
}

// the project goes away, or the recording is cancelled
FLASHMEM void recAbort()
{
    if(recSample::state == recSample::IDLE) return;
    recSampleFree();
    extmem_free(recSample::data);
    recSample::data = nullptr;
}

// number of the next recording, one after the highest in both banks
FLASHMEM static bool recNewFile(uint8_t bank)
{
    static const uint8_t banks[2] = {5, 7};     // LOOP and LONG
    int number = 0;
    for(uint8_t b = 0; b < 2; b++) for(int i = 0; i < maxWav[banks[b]]; i++)
    {
        const char* f = audioTable[banks[b]][i].fileName;
        if(strncasecmp(f, "REC_", 4) == 0) number = max(number, atoi(f + 4));
    }
    recSave::bank = bank;
    recSave::index = maxWav[bank];
    char name[64];
    do
    {
        if(++number > 999) return false;
        sprintf(audioTable[bank][recSave::index].fileName, "REC_%03d.raw", number);
        recSave::path(name, true);              // a WAV that has been copied to the card but not imported yet
    }
    while(SD.exists(name));
    return true;
}

FLASHMEM static void recSampleEnd()
{
    using namespace recSample;
    const uint32_t frames = min(length_, (uint32_t)sampleTap.buf.written);
    recSampleFree();
    int16_t* d = data;
    data = nullptr;
    if(frames < 1024 || maxWav[sdBank] >= MAX_SAMPLES_PER_BANK || !recNewFile(sdBank))
    {
        extmem_free(d);
        printMsg("REC failed", false);
        return;
    }
    fadeEnds(d, frames, 16, 128);
    // not extmem_realloc(): it would bring the realloc() of the C library into RAM1
    if((uint32_t)d >= 0x70000000)
    {
        int16_t* fitted = (int16_t*)sm_realloc_pool(&extmem_smalloc_pool, d, frames * 4);
        if(fitted != nullptr) d = fitted;
    }
    const uint16_t id = sdBank * 128 + recSave::index;
    recSavingId = id;

    // the device of the track may have changed in the meantime
    SamplePoolManager* pool = slot < 16 ? trackSamplePool(track) : nullptr;
    if(pool != nullptr)
    {
        if(track == selTrack) samPreview.stop();
        stopSampler(track);
        pool->adopt(slot, d, frames, 2, id);
        chan[track].samples[slot] = id;
        waves[track]->setParam(SynthVoice::reload__, slot);
        const uint8_t p = chan[track].device == POLY_GRAINS ? (uint8_t)PolyGrains::param_::setSample : 0;
        recTrackParam(track, p, (chan[track].scn[selScene].deviceParams[p] & 16) | slot);    // bit 4 = SYNC
    }
    recSave::sdTrack = chan[track].device == SAMPLE_PLAYER && target != SD_ONLY ? track : -1;
    recSave::begin(d, frames, pool != nullptr);

    char msg[40];
    if(pool != nullptr) sprintf(msg, "REC in slot %d", slot + 1);
    else sprintf(msg, "REC in bank %d", sdBank + 1);
    printMsg(msg, false);
}

// slot_: 0-15, or NO_SLOT for the SD only
FLASHMEM static void recSampleStart(uint8_t slot_)
{
    using namespace recSample;
    sdBank = maxWav[5] < MAX_SAMPLES_PER_BANK ? 5 : 7;
    if(maxWav[sdBank] >= MAX_SAMPLES_PER_BANK) { printMsg("Banks 6 and 8 are full", false); return; }

    AudioStream* l = &masterMixer;
    AudioStream* r = &masterMixer;
    uint8_t outR = 1;
    if(source > 0)
    {
        const uint8_t t = source - 1;
        if(!(deviceInfo[t] & IS_DEVICE) || (deviceInfo[t] & (IS_CV | IS_MIDI_ONLY))) { printMsg("No sound on this source", false); return; }
        const bool fx = fxInfo[t] & IS_DEVICE;
        l = fx ? &wavesFx[t]->getOutputStream() : &waves[t]->getOutputStream();
        r = !stereo[t] ? l : fx ? &wavesFx[t]->getOutputStream2() : &waves[t]->getOutputStream2();
        outR = 0;
    }

    bars = 1 << length;
    // Stopped, the clock that will start it is not known yet: twice the length if there is room. With a clock from outside,
    // some more: it may slow down. What is left over is given back at the end
    const bool ownClock = seq.playIng && seq.clockSource == CLOCK_INTERNAL;
    uint32_t blocks = 0;
    for(uint8_t i = seq.playIng ? 1 : 0; i < 2 && data == nullptr; i++)
    {
        blocks = (uint32_t)(recExactFrames(bars) * (i == 0 ? 2.0f : ownClock ? 1.0f : 1.03f)) / AUDIO_BLOCK_SAMPLES + 32;
        data = (int16_t*)extmem_malloc(blocks * AUDIO_BLOCK_SAMPLES * 4);
    }
    if(data == nullptr) { printMsg("Not enough memory", false); return; }

    track = selTrack;
    slot = slot_;
    units = 0;
    length_ = 0;
    lastStep = seq.stepCount;
    wasPlaying = seq.playIng;
    sampleTap.buf.arm(data, blocks * AUDIO_BLOCK_SAMPLES, RecordBuffer::ARMED);
    sampleTap.plug(*l, 0, *r, outR);
    state = WAITING;
    padsActive |= PADS_SAMPLE;
    if(!seq.playIng) printMsg("REC waits for PLAY", false);
    displayNeedsUpdate = true;
}

FLASHMEM static uint8_t recFreeSlot()
{
    SamplePoolManager* pool = trackSamplePool(selTrack);
    if(pool == nullptr) return recSample::NO_SLOT;
    for(uint8_t i = 0; i < 16; i++) if(!pool->isSlotLoaded(i)) return i;
    return recSample::NO_SLOT;
}

// Sample REC > REC: start; while it waits or records, cancel
FLASHMEM void recSampleToggle()
{
    using namespace recSample;
    if(state != IDLE) { recAbort(); printMsg("REC cancelled", false); return; }
    if(recSave::stage != recSave::IDLE) { printMsg("Still saving", false); return; }
    if(masterSelect) { printMsg("Select a track", false); return; }
    SamplePoolManager* pool = trackSamplePool(selTrack);
    if(target == SD_ONLY || chan[selTrack].device == SAMPLE_PLAYER) { recSampleStart(NO_SLOT); return; }
    if(pool == nullptr) { printMsg("No sample player", false); return; }
    uint8_t s = target == FREE_SLOT ? recFreeSlot() : target - FIRST_SLOT;
    if(s == NO_SLOT)
    {
        char msg[48];
        sprintf(msg, "All slots full. Replace slot %d?", (trkScn[selTrack][samplerSlotParam()] & 15) + 1);
        printMsg(msg, true, false, DIALOG_CRITICAL);    // the YES, in processUI: recSampleReplace()
        return;
    }
    recSampleStart(s);
}

FLASHMEM void recSampleReplace() { recSampleStart(trkScn[selTrack][samplerSlotParam()] & 15); }

// from seq.play(), before its first notes: that is the first beat. The loop would only see it a pass later
FLASHMEM void padsPlay()
{
    using namespace recSample;
    if(state != WAITING) return;
    AudioNoInterrupts();
    sampleTap.buf.startLinear(false, AUDIO_BLOCK_SAMPLES);
    AudioInterrupts();
    state = RECORDING;
    wasPlaying = true;
    lastStep = seq.stepCount;
    displayNeedsUpdate = true;
}

// once per loop, right after the sequencer. newBlock: an audio block has come in while the sequencer was working
FLASHMEM static void recSampleTick(bool newBlock)
{
    using namespace recSample;
    const bool started = seq.playIng && !wasPlaying;
    const bool step = started || (seq.playIng && seq.stepCount != lastStep);
    wasPlaying = seq.playIng;
    lastStep = seq.stepCount;

    if(state == WAITING)
    {
        // the tempo has been turned down in the meantime: a larger memory
        if(recExactFrames(bars) > sampleTap.buf.frames)
        {
            recAbort();
            recSampleStart(slot);
            return;
        }
        if(!step || !seq.barStart()) return;
        AudioNoInterrupts();
        sampleTap.buf.startLinear(newBlock && sampleTap.buf.blocks > 0, AUDIO_BLOCK_SAMPLES);
        AudioInterrupts();
        state = RECORDING;
        displayNeedsUpdate = true;
        return;
    }

    if(length_ == 0)
    {
        if(step) units += seq.tripletStep() ? 4 : 3;
        if(!seq.playIng) length_ = (uint32_t)(recExactFrames(bars) + 0.5f);     // stopped: goes on to the end
        else if(units >= bars * 48)
        {
            const uint32_t measured = sampleTap.buf.written - (newBlock ? AUDIO_BLOCK_SAMPLES : 0);
            length_ = seq.clockSource == CLOCK_INTERNAL ? loopFrames(measured, recExactFrames(bars), newSampleRate) : measured;
        }
    }
    const bool full = sampleTap.buf.written + AUDIO_BLOCK_SAMPLES > sampleTap.buf.frames;
    if(full && (length_ == 0 || length_ > sampleTap.buf.written)) length_ = sampleTap.buf.written;
    if(length_ != 0 && sampleTap.buf.written >= length_) recSampleEnd();
}

// ---- Session REC -------------------------------------------------------------------------------------------------

struct UsbBlockWriter : BlockWriter
{
    bool start(uint32_t sector, const uint8_t* src, uint16_t count) override;
    Result poll() override;
    uint32_t began, longest, total, writes;     // us, for the menu
};
FLASHMEM bool UsbBlockWriter::start(uint32_t sector, const uint8_t* src, uint16_t count)
{
    began = micros();
    return myDrive.writeStart(sector, src, count);
}
FLASHMEM BlockWriter::Result UsbBlockWriter::poll()
{
    switch(myDrive.writePoll())
    {
        case USBDrive::WRITE_BUSY: return BUSY;
        case USBDrive::WRITE_DONE:
        {
            const uint32_t t = micros() - began;
            longest = max(longest, t);
            total += t;
            writes++;
            return DONE;
        }
        case USBDrive::WRITE_FAILED: return FAILED;
        default: return IDLE;
    }
}

namespace recSession
{
    enum State : uint8_t
    {
        IDLE,
        RUNNING,
        CLOSING,    // the last audio is on its way
        TRIM,       // complete; the space that was reserved and not used is given back when the sequencer stops
        STUCK       // the stick does not answer: the memory is still its own until it is unplugged
    };
    State state = IDLE;
    uint8_t* memory = nullptr;      // ring (PSRAM)
    uint8_t* buffer = nullptr;      // of the write in progress (internal RAM), SessionWriter::CHUNK bytes from the first multiple of 32
    FsFile file;
    SessionWriter writer;
    UsbBlockWriter usb;
    uint8_t unplugs;                // of the stick when it started: another stick must not be touched
    uint32_t lostShown;
    // for the menu, they stay after the recording
    uint32_t seconds = 0;
    uint32_t lost = 0;              // frames
    uint8_t bufferMax = 0;          // %
    uint32_t lastProgress = 0;      // ms
    uint32_t lastSaved = 0;
    const uint32_t STUCK_MS = 15000;
}

// a session is using the stick: nothing else may
FLASHMEM bool recUsbBusy()
{
    if(recSession::state == recSession::IDLE && !myDrive.writeActive()) return false;
    printMsg(recSession::state == recSession::TRIM ? "Session: stop first" : "Session REC is running", false);
    return true;
}

FLASHMEM static void recSessionFreeMemory()
{
    if(recSession::memory != nullptr) extmem_free(recSession::memory);
    recSession::memory = nullptr;
    free(recSession::buffer);
    recSession::buffer = nullptr;
}

FLASHMEM static void recSessionUnplug()
{
    AudioNoInterrupts();
    sessionTap.buf.mode = RecordBuffer::OFF;
    AudioInterrupts();
    sessionTap.unplug();
}

FLASHMEM static void recSessionIdle()
{
    recSessionFreeMemory();
    recSession::state = recSession::IDLE;
    padsActive &= ~PADS_SESSION;
    displayNeedsUpdate = true;
}

// The date that was set, moving on while the ARK is on
FLASHMEM static uint16_t recToday()
{
    static uint32_t since = 0;
    const uint32_t DAY = 86400000;
    while(millis() - since >= DAY)
    {
        since += DAY;
        if(sessionDayValid(sessionToday) && sessionToday < SESSION_DAY_MAX) sessionToday++;
    }
    return sessionToday;
}

FLASHMEM void recDateEdit(int8_t amount, bool months)
{
    if(recSession::state != recSession::IDLE) return;       // saving it would hold up the recording
    sessionToday = sessionDayMove(recToday(), amount, months);
    globalEdit = true;
}

// date of the files on the stick and the SD card (without this, 2019)
FLASHMEM static void recFileDate(uint16_t* date, uint16_t* time)
{
    const uint16_t day = recToday();
    const SessionDate d = sessionDate(sessionDayValid(day) ? day : SESSION_DAY_MIN);
    *date = FS_DATE(d.year, d.month, d.day);
    *time = FS_TIME(12, 0, 0);
}

// Reserves the file and starts. It works on the file system of the stick, which waits for each answer: seconds
FLASHMEM void recSessionStart()
{
    using namespace recSession;
    if(state != IDLE || myDrive.writeActive()) { printMsg("Unplug the USB stick", false); return; }
    // the stick is there, but nothing on it could be read in the first 6 s after plugging it in: once more
    if(!myfs && myDrive.available()) myDrive.startFilesystems();
    if(!myfs) { printMsg(myDrive.available() ? "Stick not readable. exFAT or FAT32?" : "USB stick not found", false); return; }

    uint32_t frames = 524288;       // 2 MB, 12 s; less if the samples need the memory
    for(; frames >= 65536; frames /= 2)
    {
        memory = (uint8_t*)extmem_malloc(frames * 4 + 32);
        if(memory != nullptr) break;
    }
    buffer = (uint8_t*)malloc(SessionWriter::CHUNK + 32);
    if(memory == nullptr || buffer == nullptr) { recSessionFreeMemory(); printMsg("Not enough memory", false); return; }

    printProgressDialog("Preparing USB stick", "", 0, 0);

    const uint16_t day = recToday();
    char project[SESSION_PROJECT], name[SESSION_PATH];
    sessionProject(project, prj.name, sizeof(prj.name));
    sessionFolder(name, project);
    if(!myfs.mscfs.exists(name)) myfs.mscfs.mkdir(name);
    for(uint16_t n = 1; n < 1000; n++)
    {
        sessionPath(name, project, day, n);
        if(!myfs.mscfs.exists(name)) break;
    }
    FsDateTime::setCallback(recFileDate);
    file = myfs.mscfs.open(name, O_RDWR | O_CREAT | O_EXCL);
    uint32_t mb = 1024;             // 101 min
    if(file) while(mb >= 64 && !file.preAllocate((uint64_t)mb << 20)) mb /= 2;
    if(file && mb >= 64) file.markAllValid();
    if(!file || mb < 64 || !file.sync() || file.firstSector() == 0)
    {
        if(file) { file.close(); myfs.mscfs.remove(name); }
        recSessionFreeMemory();
        printMsg("USB stick full or not writable", false);
        return;
    }

    seconds = lost = lostShown = lastSaved = 0;
    usb.longest = usb.total = usb.writes = 0;
    bufferMax = 0;
    lastProgress = millis();
    unplugs = myDrive.unplugs;
    sessionTap.buf.arm((int16_t*)(((uint32_t)memory + 31) & ~31UL), frames, RecordBuffer::RING);
    writer.begin(&sessionTap.buf, &usb, (uint8_t*)(((uint32_t)buffer + 31) & ~31UL), file.firstSector(), mb * 2048, 44100);
    sessionTap.plug(masterMixer, 0, masterMixer, 1);
    state = RUNNING;
    padsActive |= PADS_SESSION;
    printMsg("Session REC started", false);
}

FLASHMEM void recSessionToggle()
{
    using namespace recSession;
    switch(state)
    {
        case IDLE:
            // preparing the stick takes a moment, and the sequencer would wait
            if(seq.playIng) printMsg("This will interrupt the audio, continue?", true, false, DIALOG_CRITICAL);
            else recSessionStart();
            break;
        case RUNNING:
            recSessionUnplug();
            writer.finish();
            state = CLOSING;
            break;
        default:
            printMsg(state == TRIM ? "Session: stop first" : state == STUCK ? "Unplug the USB stick" : "Closing the file", false);
            break;
    }
    displayNeedsUpdate = true;
}

FLASHMEM static void recSessionMessage(const char* what)
{
    char msg[48], t[12];
    recordTime(t, recSession::seconds);
    snprintf(msg, sizeof(msg), "%s %s", what, t);
    printMsg(msg, false);
    messageHoldMs = MESSAGE_HOLD_LONG;
}

FLASHMEM static void recSessionTick()
{
    using namespace recSession;

    if(state == TRIM)
    {
        if(seq.playIng) return;
        // without the stick, the file is valid all the same, only with the reserved size
        const bool there = myfs && unplugs == myDrive.unplugs;
        if(there)
        {
            printProgressDialog("Closing the file", "", 0, 0);      // some seconds with FAT32
            file.seekSet(writer.fileBytes());
            file.truncate();
        }
        file.close();
        recSessionIdle();
        if(there) printMsg("USB stick can be unplugged", false);
        return;
    }
    if(state == STUCK)
    {
        if(myDrive.writePoll() == USBDrive::WRITE_BUSY) return;
        file.close();
        recSessionIdle();
        return;
    }

    writer.service();
    const uint32_t saved = writer.savedFrames();
    seconds = (state == RUNNING ? sessionTap.buf.written : saved) / 44100;
    lost = sessionTap.buf.lost;
    bufferMax = (uint8_t)((uint64_t)writer.highestLevel() * 100 / sessionTap.buf.frames);
    if(saved != lastSaved || !myDrive.writeActive())
    {
        lastSaved = saved;
        lastProgress = millis();
    }
    if(lost != lostShown && headerWarning[0] == '\0')
    {
        lostShown = lost;
        strcpy(headerWarning, "USB TOO SLOW");
        headerWarningTimer = 0;
        displayNeedsUpdate = true;
    }

    switch(writer.getState())
    {
        case SessionWriter::COMPLETE:
            recSessionUnplug();
            recSessionFreeMemory();
            state = TRIM;
            recSessionMessage(writer.isFull() ? "Session full, saved" : "Session saved");
            break;
        case SessionWriter::ERROR:
            recSessionUnplug();
            state = myDrive.writeActive() ? STUCK : TRIM;
            recSessionMessage("USB error, saved until");
            break;
        default:
            if(millis() - lastProgress > STUCK_MS)
            {
                recSessionUnplug();
                state = STUCK;
                recSessionMessage("USB stick stopped at");
            }
            break;
    }
}

// ---- Menus -------------------------------------------------------------------------------------------------------

FLASHMEM static void recPrintSource(char* buffer, uint8_t source)
{
    if(source == 0) strcpy(buffer, "MASTER");
    else sprintf(buffer, "TRACK %d", source);
}

// value of a line of SAMPLE REC, SESSION REC or REC DATE
FLASHMEM void recPrint(char* buffer, uint16_t id)
{
    using namespace recSample;
    buffer[0] = '\0';
    switch(id)
    {
        case SREC_SOURCE:
            recPrintSource(buffer, source);
            break;
        case SREC_LENGTH:
            sprintf(buffer, length == 0 ? "%d BAR" : "%d BARS", 1 << length);
            break;
        case SREC_TARGET:
            if(target == SD_ONLY || (!masterSelect && chan[selTrack].device == SAMPLE_PLAYER)) strcpy(buffer, "SD");
            else if(target == FREE_SLOT)
            {
                const uint8_t s = masterSelect ? NO_SLOT : recFreeSlot();
                if(s == NO_SLOT) strcpy(buffer, "FREE -");
                else sprintf(buffer, "FREE %d", s + 1);
            }
            else sprintf(buffer, "SLOT %d", target);
            break;
        case SREC_START:
            if(state == WAITING) strcpy(buffer, "WAIT");
            else if(state == RECORDING) sprintf(buffer, "%.1f s", sampleTap.buf.written / 44100.0f);
            else if(recSave::stage != recSave::IDLE) sprintf(buffer, "SAVE %d%%", recSave::percent());
            else strcpy(buffer, "START");
            break;
        case SESSION_START:
            switch(recSession::state)
            {
                case recSession::RUNNING: recordTime(buffer, recSession::seconds); break;
                case recSession::CLOSING: strcpy(buffer, "SAVING"); break;
                case recSession::TRIM: strcpy(buffer, "SAVED"); break;
                case recSession::STUCK: strcpy(buffer, "ERROR"); break;
                default: strcpy(buffer, "START"); break;
            }
            break;
        case SESSION_DATE:
            sessionDateText(buffer, recToday());
            break;
        case SESSION_LOST:
            sprintf(buffer, "%lu ms", (unsigned long)(recSession::lost / 44));
            break;
        case SESSION_BUFFER:
            sprintf(buffer, "%d%%", recSession::bufferMax);
            break;
        case SESSION_LOOP:
        {
            const UsbBlockWriter& w = recSession::usb;
            sprintf(buffer, "%lu/%lu ms", (unsigned long)(w.writes ? w.total / w.writes / 1000 : 0), (unsigned long)(w.longest / 1000));
        }
            break;
        default:
            break;
    }
}

FLASHMEM void recEdit(uint16_t id, int8_t amount)
{
    using namespace recSample;
    switch(id)
    {
        case SREC_SOURCE: source = constrain(source + amount, 0, MAX_TRACKS); break;
        case SREC_LENGTH: length = constrain(length + amount, 0, 3); break;
        case SREC_TARGET: target = constrain(target + amount, FREE_SLOT, SD_ONLY); break;
    }
}

// Sample REC in the header: how much of the loop is there, 1 to width pixels. 0: it is not recording
FLASHMEM uint8_t recSampleBar(uint8_t width)
{
    if(recSample::state != recSample::RECORDING) return 0;
    const float frames = recSample::length_ != 0 ? recSample::length_ : recExactFrames(recSample::bars);
    return constrain((int)(width * (sampleTap.buf.written / frames)), 1, (int)width);
}

// mark in the header: 0 nothing, 1 waiting for the bar, 2 recording. Sample REC has its bar for that: recSampleBar
bool recBlink = false;
FLASHMEM uint8_t recHeader()
{
    if(recSession::state == recSession::RUNNING) return 2;
    return max((uint8_t)(recSample::state == recSample::WAITING ? 1 : 0), cvRecHeader());
}

// ---- Loop --------------------------------------------------------------------------------------------------------

// after seq.mainCheck(), while something is active. blocks: sampleTap.buf.blocks before it
FLASHMEM void padsTick(uint32_t blocks)
{
    if(padsActive & PADS_SAMPLE) recSampleTick(sampleTap.buf.blocks != blocks);
    if(padsActive & PADS_SESSION) recSessionTick();
}

// once per audio block, with the CV inputs just read
FLASHMEM void padsBlock()
{
    if(padsActive & PADS_CV) cvRecorderBlock();
    if(padsActive & PADS_SAVE) recSaveService();
    // the header blinks, one second on and one off, and with it the time of a session goes on. Not over a message
    const bool on = ((recSession::state == recSession::RUNNING ? recSession::seconds : millis() / 1000) & 1) != 0;
    if(on != recBlink && messageOn == NO_MESSAGE && recHeader() != 0)
    {
        recBlink = on;
        displayNeedsUpdate = true;
    }
    static elapsedMillis refresh;
    if((padsActive & (PADS_SAMPLE | PADS_SAVE)) && refresh > 200)
    {
        refresh = 0;
        if(selMenu >= SREC_SOURCE && selMenu <= SREC_START) displayNeedsUpdate = true;
        if(messageOn == NO_MESSAGE && recSample::state == recSample::RECORDING) displayNeedsUpdate = true;     // the bar
    }
}

#endif
