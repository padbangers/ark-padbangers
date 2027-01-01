/* Loop player in time with the song, for the Ark's LOOP device: LoopCore as an audio object, with its
 * envelope and its filter. Output 0 is left, 1 is right. It does nothing while it is silent.
 * With inputs (thru), what comes in goes on untouched while no loop sounds: the Slicer has it after its player.
 */

#ifndef synth_loop_h_
#define synth_loop_h_

#include <Arduino.h>
#include <AudioStream.h>
#include "effect_expenvelope.h"
#include "loop_core.h"

class AudioSynthLoop : public AudioStream
{
public:
	AudioSynthLoop(bool thru = false) : AudioStream(thru ? 2 : 0, inputQueueArray) {}
	~AudioSynthLoop() { AUDIOSTREAM_DESCTRUCTOR; SAFE_RELEASE_INPUTS(); }
	void stopWhenSilent(AudioEffectExpEnvelope *e) { after = e; }   // the envelope that follows it, if there is one

	void source(const int16_t *data, uint32_t frames, uint8_t channels, float beats, const uint32_t *hits, uint8_t count);
	void setBeats(float beats);
	void mode(uint8_t m) { core.mode(m); }
	void tempo(float bpm) { core.tempo(bpm); }
	void pitch(float ratio) { core.pitch(ratio); }
	void filter(float hz, float q, bool open);   // low pass; open: none at all
	void decay(float ms);                        // 0: it sounds until stop()
	bool noteOn(float beat, float amplitude);    // false: it was already there and goes on
	void fadeOut(float ms);                      // to silence
	void stop();                                 // at once: the sample goes away
	void sync(float beat);
	float position() const { return core.position(); }   // in beats
	bool isPlaying() const { return on; }
	bool openTones();
	bool hasTones() const { return core.hasTones(); }
	void closeTones();

	virtual void update(void);

private:
	audio_block_t *inputQueueArray[2] = {};
	AudioEffectExpEnvelope *after = nullptr;
	LoopCore core;
	volatile bool on = false;
	bool filtering = false;
	float fall = 1.0f;                       // of the envelope, per block
	float fall_note = 1.0f;
	float env = 0.0f, level = 0.0f, gain = 0.0f;
	float hz_ = 17000.0f, k = 1.4f;
	float s1[2] = {}, s2[2] = {};
	float last[2] = {}, tail[2] = {};        // a note that starts anew: the sound before it fades from where it was
	uint8_t tail_left = 0;
};

#endif
