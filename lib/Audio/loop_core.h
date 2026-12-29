/* Tempo synced loop player for the Ark's LOOP device. The song position, not the sample, is the master:
 * REPITCH reads the loop at the speed that fits (the pitch follows the tempo), BEATS cuts it where
 * the hits are and starts each slice in time, TONES is a phase vocoder (loop_tones.h).
 * Plain C++, no Arduino: it also builds on a computer, for the tests in tests/host.
 */

#ifndef loop_core_h_
#define loop_core_h_

#include <stdint.h>
#include "loop_tones.h"

class LoopCore
{
public:
	enum Mode : uint8_t { REPITCH, BEATS, TONES };
	static constexpr uint8_t MODES = 3;
	static constexpr uint32_t BLOCK = 64;

	static constexpr uint8_t HITS = 128;

	// data: interleaved 16 bit; it has to stay there while it plays. beats: length of the loop in quarters.
	// hits: from findHits(), kept outside (BEATS cuts there); without them the loop is one slice
	void source(const int16_t *data, uint32_t frames, uint8_t channels, float beats, const uint32_t *hits, uint8_t count);
	void setBeats(float beats);
	static uint8_t findHits(const int16_t *data, uint32_t frames, uint8_t channels, uint32_t *found);   // reads it all: slow
	void mode(uint8_t m) { mode_next = m < MODES ? m : MODES - 1; }
	void tempo(float bpm);
	void pitch(float ratio) { rate = ratio > 0.1f ? (ratio < 8.0f ? ratio : 8.0f) : 0.1f; }   // not in REPITCH
	bool start(float beat);                 // plays from this beat of the loop. false: it was there already and just goes on
	bool openTones() { return vocoder.open(); }   // the memory for TONES; without it, TONES sounds like BEATS
	void closeTones() { vocoder.close(); }
	bool hasTones() const { return vocoder.isOpen(); }
	void stop() { playing = false; }
	void sync(float beat);                  // where the song is now: the loop drifts there without a jump
	float position() const { return (float)pos; }  // in beats
	bool isPlaying() const { return playing; }
	void render(int16_t *left, int16_t *right, uint32_t n);   // n: a multiple of BLOCK

	// the number of quarters (a power of two) that puts the loop nearest to this tempo
	static float guessBeats(uint32_t frames, float bpm);

private:
	// a piece of the loop that sounds, with its fade in and out
	struct Voice {
		double at;               // read position in frames (a float would jitter in a long loop)
		float step;              // frames per sample
		float gain, slope;
		bool on;
	};
	void read(double at, float &l, float &r) const;
	void block(int16_t *left, int16_t *right);
	void newSlice(uint32_t from, uint32_t to);
	void stretchTail(double elapsed, float stepFrames);

	const int16_t *src = nullptr;
	uint32_t length = 0;
	uint8_t stride = 1;
	float beats_ = 4.0f, framesPerBeat = 0.0f;
	double pos = 0.0;                // beats: once per block, so rounding cannot shift the tempo
	float add = 0.0f, drift = 0.0f;
	uint16_t drift_left = 0;         // blocks
	float rate = 1.0f;
	uint8_t mode_next = 0, mode_now = 0;
	bool playing = false;
	Voice voice[2] = {};
	uint8_t cur = 0;                 // the voice that comes in
	uint32_t slice_from = 0, slice_to = 0;   // the slice that sounds
	uint32_t grain_left = 0;                 // samples until its tail gets the next grain
	const uint32_t *hit = nullptr;
	uint8_t hits = 0;
	uint32_t joined = 0, seam = 0;
	float was_l = 0.0f, was_r = 0.0f;
	LoopTones vocoder;
};

#endif
