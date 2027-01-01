/* The two sequencers of the GENSEQ device, as in Padbangers Plaits.
 * STEP: patterns of 16 steps made from a seed. Pattern generation after DUB STAB PLAITS by Narti Live
 *   (github.com/Narti-Live/dub-base-Plaits, MIT license, Copyright 2026 Narti Live; text in THIRD_PARTY_LICENSES.md).
 * TURING: a looping random shift register after the Turing Machine by Tom Whitwell (Music Thing Modular), an
 *   independent implementation of the idea.
 * Counts the tics of the song (24 per quarter). Plain C++, no Arduino: tests in tests/host/test_gen.cpp.
 */

#ifndef gen_core_h_
#define gen_core_h_

#include <stdint.h>

class GenCore
{
public:
	enum Mode : uint8_t { STEP, TURING, MODES };
	static constexpr uint8_t STEPS = 16, TURING_STEPS = 8, SPEEDS = 8;
	static constexpr uint8_t RANGE_ = 24;      // semitones: at this RANGE, STEP plays its patterns as they are
	struct Params {
		uint8_t mode, pattern;             // 0..127
		uint8_t density, length;           // 0..16, 1..16 (TURING: 8 at most)
		uint8_t chance;                    // 0..127. STEP: random steps. TURING: LOCK
		uint8_t speed;                     // 0..7: 1/2 1/4 1/8 1/8T 1/16 1/16T 1/32 1/32T
		uint8_t range;                     // semitones
		int8_t octave;
		uint8_t gate;                      // percent of a step
		uint16_t scale;                    // 12 bits, bit 0 = C. 0: no scale
		uint8_t root;                      // 0..11
	};
	enum : uint8_t { OFF = 1, ON = 2 };        // what tic() returns: OFF comes before ON

	void stir(uint32_t entropy) { rnd ^= entropy; }
	uint8_t tic(const Params &p, uint32_t pos);   // pos: tics since PLAY. 0 starts over
	void prepare(uint8_t pattern);             // for the screen: before the first tic too
	void silent() { left = 0; }                // somebody else has ended the note
	uint8_t note() const { return note_; }
	bool accent() const { return accent_; }

	// for the screen
	int8_t step() const { return step_; }      // the one that played last, or its rest; -1: none
	uint8_t degree(uint8_t i) const { return degrees[i & 15]; }   // 0..13, 7 = root
	bool plays(uint8_t i, uint8_t density) const { return rank[i & 15] < density; }
	bool accented(uint8_t i) const { return accents >> (i & 15) & 1; }
	uint16_t contents() const { return reg; }

	void generate(uint16_t seed);
	static uint16_t seedOf(uint8_t pattern) { return (uint16_t)(pattern * 40503u + 0x5a93u); }
	static uint8_t ticsOf(uint8_t speed);
	static float flipChance(float lock);
	static int degreeToSemis(int degree, uint16_t scale, uint8_t root);
	static int snap(int semis, uint16_t scale, uint8_t root);     // to the nearest note, the lower one of two

private:
	float random() { rnd = rnd * 1664525u + 1013904223u; return (rnd >> 8) * (1.0f / 16777216.0f); }

	uint32_t rnd = 0x9e3779b9u;
	uint16_t accents = 0, reg = 0;
	int8_t degrees[STEPS] = {};
	uint8_t rank[STEPS] = {};
	uint8_t left = 0;                          // tics until the note ends
	uint8_t made = 255, turning = 255;         // the pattern that is there; the one the register comes from
	int8_t step_ = -1;
	uint8_t note_ = 60;
	bool accent_ = false;
};

#endif
