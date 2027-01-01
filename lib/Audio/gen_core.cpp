/* The sequencers of GENSEQ: see gen_core.h */

#include "gen_core.h"

// it runs once per tic at most: it stays in flash (on the Teensy) and leaves the fast memory to the rest
#if defined(__IMXRT1062__)
#include <avr/pgmspace.h>
#define COLD __attribute__((section(".flashmem")))
#else
#define COLD
#define PROGMEM
#endif

// Steps that win the ranking first: the third sixteenth of each beat by far, then the downbeats
static const float rankBias[16] PROGMEM = {
	0.5f, 0.0f, 1.3f, 0.35f, 0.15f, 0.0f, 1.2f, 0.25f, 0.4f, 0.0f, 1.25f, 0.35f, 0.1f, 0.0f, 1.1f, 0.45f
};
static const uint8_t speedTics[GenCore::SPEEDS] PROGMEM = { 48, 24, 12, 8, 6, 4, 3, 2 };
static constexpr uint16_t HUNGARIAN = 0b100111001101;    // STEP without a scale, as on Plaits: 0 2 3 6 7 8 11

COLD uint8_t GenCore::ticsOf(uint8_t speed) { return speedTics[speed < SPEEDS ? speed : SPEEDS - 1]; }

COLD void GenCore::generate(uint16_t seed)
{
	const uint32_t keep = rnd;           // a seed always gives the same pattern
	rnd = seed * 2654435761u + 0x9e3779b9u;
	// a random walk over 14 notes of the scale
	int n = random() < 0.5f ? 0 : 7;
	for (uint8_t i = 0; i < STEPS; i++) {
		const float q = random();
		if (q < 0.25f) {
		} else if (q < 0.7f) n += random() < 0.5f ? -1 : 1;
		else if (q < 0.9f) n += random() < 0.5f ? -2 : 2;
		else { n = random() < 0.5f ? 0 : 7; if (random() < 0.3f) n += 4; }
		if (n < 0) n = 1;
		if (n > 13) n = 12;
		degrees[i] = n;
	}
	// more DENSITY adds steps in this order and does not move the others
	float score[STEPS];
	uint8_t index[STEPS];
	for (uint8_t i = 0; i < STEPS; i++) { score[i] = rankBias[i] + random() * 0.9f; index[i] = i; }
	for (uint8_t i = 0; i < STEPS; i++)
		for (uint8_t j = i + 1; j < STEPS; j++)
			if (score[index[j]] > score[index[i]]) { const uint8_t t = index[i]; index[i] = index[j]; index[j] = t; }
	for (uint8_t i = 0; i < STEPS; i++) rank[index[i]] = i;
	accents = 0;
	for (uint8_t i = 0; i < STEPS; i++) if (random() < ((0x4444 >> i & 1) ? 0.35f : 0.15f)) accents |= 1 << i;
	rnd = keep;
}

// chance that the bit that comes back is flipped. 1: never, the loop is locked. 0.5: every second time, all is random.
// 0: always, locked and twice as long. The ends and the middle have some width
COLD float GenCore::flipChance(float lock)
{
	float x = 2.0f * lock - 1.0f;
	const bool inverted = x < 0.0f;
	if (inverted) x = -x;
	x = (x - 0.08f) * (1.0f / 0.84f);
	x = x < 0.0f ? 0.0f : (x > 1.0f ? 1.0f : x);
	const float p = 0.5f * (1.0f - x) * (1.0f - x);
	return inverted ? 1.0f - p : p;
}

static inline bool inScale(int semis, uint16_t scale, uint8_t root) { return scale >> ((semis + 120 + root) % 12) & 1; }

COLD int GenCore::degreeToSemis(int degree, uint16_t scale, uint8_t root)
{
	scale &= 0xFFF;
	if (scale == 0) return degree;
	const int size = __builtin_popcount(scale);
	int octave = 0;
	while (degree < 0) { degree += size; octave--; }
	while (degree >= size) { degree -= size; octave++; }
	int s = 0;
	for (;; s++) if (inScale(s, scale, root) && degree-- == 0) break;
	return s + 12 * octave;
}

COLD int GenCore::snap(int semis, uint16_t scale, uint8_t root)
{
	if ((scale & 0xFFF) == 0) return semis;
	for (int d = 0; ; d++) {
		if (inScale(semis - d, scale, root)) return semis - d;
		if (inScale(semis + d, scale, root)) return semis + d;
	}
}

COLD void GenCore::prepare(uint8_t pattern)
{
	if (pattern == made) return;
	generate(seedOf(pattern));
	made = pattern;
}

COLD uint8_t GenCore::tic(const Params &p, uint32_t pos)
{
	uint8_t what = 0;
	if (left > 0 && --left == 0) what = OFF;
	const uint8_t tics = ticsOf(p.speed);
	if (pos % tics != 0) return what;

	prepare(p.pattern);
	if (pos == 0 || p.pattern != turning) { reg = seedOf(p.pattern); turning = p.pattern; }

	const uint8_t most = p.mode == TURING ? TURING_STEPS : STEPS;
	const uint8_t length = p.length < 1 ? 1 : (p.length > most ? most : p.length);
	step_ = (pos / tics) % length;
	int semis;
	if (p.mode == TURING) {
		uint16_t bit = reg >> (length - 1) & 1;
		if (random() < flipChance(p.chance * (1.0f / 127.0f))) bit ^= 1;
		reg = (uint16_t)(reg << 1 | bit);
		semis = snap(((reg & 0xFF) * p.range * 2 + 255) / 510, p.scale, p.root);
		accent_ = false;
	} else {
		// at 0 the pattern is back in time: the place goes on counting underneath
		if (random() * 127.0f < p.chance) step_ = (int)(random() * length);
		const int d = (degrees[step_] - 7) * p.range;
		semis = degreeToSemis((d + (d < 0 ? -RANGE_ / 2 : RANGE_ / 2)) / RANGE_, p.scale ? p.scale : (HUNGARIAN << p.root | HUNGARIAN >> (12 - p.root)), p.root);
		accent_ = accented(step_);
	}
	if (rank[step_] >= p.density) return what;
	int n = 60 + p.root + 12 * p.octave + semis;
	while (n > 127) n -= 12;
	while (n < 0) n += 12;
	if (left > 0) what = OFF;            // the speed has changed under a long note
	note_ = n;
	const uint16_t t = tics * p.gate / 100;
	left = t < 1 ? 1 : (t > tics ? tics : t);
	return what | ON;
}
