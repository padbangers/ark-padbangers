/* Texture noise generator: see texture_core.h */

#include "texture_core.h"
#include <math.h>
#include <string.h>
#ifdef ARDUINO
#include <Arduino.h>
#else
#define PROGMEM
#endif

extern "C" {
extern const int16_t AudioWaveformSine[257];
}

namespace {

constexpr float FS = 44117.64706f;          // AUDIO_SAMPLE_RATE_EXACT on the Teensy 4.1
constexpr float RAMP = 1.0f / TextureCore::BLOCK;
constexpr float MAX_HZ = 18000.0f;

inline uint32_t next(uint32_t &r) { r ^= r << 13; r ^= r >> 17; r ^= r << 5; return r; }
inline float bipolar(uint32_t r) { return (int32_t)r * (1.0f / 2147483648.0f); }
// from lo (v = 0) to hi (v = 1), the same ratio at every step
inline float span(float lo, float hi, float v) { return lo * powf(hi / lo, v); }

// bends towards 9 kHz and never gets there: above it, squares are little more than aliasing
inline float tame(float hz) { return hz / sqrtf(1.0f + hz * hz * (1.0f / 8.1e7f)); }
// phase added every sample
inline uint32_t step(float hz)
{
	return (uint32_t)((hz > 0.5f ? (hz < MAX_HZ ? hz : MAX_HZ) : 0.5f) * (4294967296.0f / FS));
}
inline float sine(uint32_t ph) __attribute__((always_inline));
inline float sine(uint32_t ph)
{
	const uint32_t i = ph >> 24;
	const int32_t f = (ph >> 8) & 0xFFFF;
	return (AudioWaveformSine[i] * (0x10000 - f) + AudioWaveformSine[i + 1] * f) * (1.0f / 2147418112.0f);
}
// 2^v, good to 0.4 %, for -100 < v < 100: the whole part goes straight to the exponent
inline float octaves(float v) __attribute__((always_inline));
inline float octaves(float v)
{
	const float up = v + 128.0f;            // positive: the cast rounds down
	const int32_t whole = (int32_t)up;
	const float f = up - whole;
	const int32_t bits = (whole - 1) << 23;
	float scale;
	memcpy(&scale, &bits, sizeof(scale));
	return scale * (1.0f + f * (0.6565f + f * 0.3435f));
}
// a pulse: high for the first part of its cycle
inline float pulse(uint32_t ph, uint32_t width) { return ph < width ? 1.0f : -1.0f; }

// CLUSTER: six partials that fit no harmonic series, and how loud each one is
const float PARTIAL[6] PROGMEM = {1.0f, 1.193f, 1.481f, 1.777f, 2.261f, 2.873f};
const float PARTIAL_LEVEL[6] PROGMEM = {0.26f, 0.21f, 0.19f, 0.17f, 0.15f, 0.12f};
constexpr float CLUSTER_MOD = 1.618f;       // the modulator all six share
// WALK: a different width for each pulse
const uint32_t WALK_WIDTH[4] PROGMEM = {0x80000000u, 0x55555555u, 0x3C000000u, 0x26000000u};

// everything ends here: linear up to about half scale, then it bends towards full scale and stays
inline int16_t soften(float v)
{
	if (v > 1.5f) v = 1.5f;
	else if (v < -1.5f) v = -1.5f;
	return (int16_t)((v - v * v * v * (4.0f / 27.0f)) * 32700.0f);
}

} // namespace

void TextureCore::filter(float hz, float q, float morph)
{
	hz_ = hz > 20.0f ? (hz < MAX_HZ ? hz : MAX_HZ) : 20.0f;
	q_ = q > 0.7f ? (q < 5.0f ? q : 5.0f) : 0.7f;
	morph_ = unit(morph);
}

void TextureCore::reset()
{
	memset(phase, 0, sizeof(phase));
	memset(inc, 0, sizeof(inc));
	mod_phase = 0;
	for (int i = 0; i < 4; i++) walk[i] = 0.2f + 0.2f * i;
	low = band = dc = z1 = z2 = 0.0f;
	// a note always starts with something: sparse DUST and slow S&H would keep it waiting
	held = bipolar(next(rng));
	held += held < 0.0f ? -0.4f : 0.4f;
	if (held > 1.0f) held = 1.0f;
	else if (held < -1.0f) held = -1.0f;
	fade = 0;
	fresh = dirty = true;
}

// the numbers each mode needs, only when a parameter has changed
void TextureCore::prepare()
{
	dirty = false;
	const float x = x_, y = y_, p = pitch_;
	switch (mode_now) {
		case SAMPLE_HOLD:
			k[0] = span(30.0f, 16000.0f, x) * p * (4294967296.0f / FS);
			k[1] = y;
			inc[0] = step(span(30.0f, 16000.0f, x) * p);
			break;
		case GATE: {
			const float hz = span(1.0f, 400.0f, x) * p;
			inc[0] = step(hz);
			inc[1] = step(hz * 1.37f);
			inc[2] = (uint32_t)((0.05f + 0.9f * y) * 4294967040.0f);
			k[0] = 0.85f - 0.45f * y;   // the narrower, the louder
		} break;
		case RESO:
			inc[0] = step(span(20.0f, 8000.0f, x) * p);
			k[0] = 0.3f + 4.7f * y;   // never still: X always has something to do
			k[1] = 900.0f * (p < 16.0f ? (p > 0.05f ? p : 0.05f) : 16.0f) * (3.14159265f / FS);
			break;
		case RADIO: {   // two pairs, one goes up with X while its partner comes down
			const float up = span(20.0f, 2500.0f, x), down = 1.0f - x * x;
			const float hz[4] = {up, 30.0f + 1100.0f * down, up * 1.16f, 40.0f + 7000.0f * down};
			const float more = powf(2.0f, 3.5f * y), less = 1.0f / more;
			for (int i = 0; i < 4; i++) {
				inc[i] = step(hz[i] * p * less);       // while its partner is low
				inc[i + 4] = step(hz[i] * p * more);   // and while it is high
			}
		} break;
		case RING: {
			const float hz = span(30.0f, 4000.0f, x) * p, more = powf(2.0f, 2.5f * y);
			inc[0] = step(tame(hz / more));
			inc[1] = step(tame(hz * more));
			inc[2] = step(tame(hz * span(1.01f, 7.3f, y)));
		} break;
		case CLUSTER: {
			const float hz = span(40.0f, 6000.0f, x) * p;
			for (int i = 0; i < 6; i++) inc[i] = step(hz * PARTIAL[i]);
			inc[6] = step(hz * CLUSTER_MOD);
			// modulation up to 9 radians, less for a high modulator: it would only alias
			const float mod = hz * CLUSTER_MOD;
			// (in eighths of a cycle: it has to fit in 32 bits)
			k[0] = 9.0f * y * (mod > 6000.0f ? 6000.0f / mod : 1.0f) * (536870912.0f / 6.2831853f);
		} break;
		case WALK:
			k[0] = span(50.0f, 4000.0f, x) * p;
			k[1] = span(0.0015f, 0.35f, y);
			break;
		default: {   // DUST: chance of a new impulse at every sample, and what is left of it one sample later
			const float chance = span(5.0f / FS, 1.0f, x_);
			inc[0] = chance >= 1.0f ? 0xFFFFFFFFu : (uint32_t)(chance * 4294967040.0f);
			k[0] = y_ > 0.0f ? expf(-1.0f / (FS * span(0.00002f, 0.005f, y_))) : 0.0f;
		} break;
	}
}

void TextureCore::source(float *out)
{
	uint32_t r = rng;
	switch (mode_now) {
		case SAMPLE_HOLD: {
			const float base = k[0], uneven = k[1];
			uint32_t ph = phase[0], add = inc[0];
			float v = held;
			for (uint32_t i = 0; i < BLOCK; i++) {
				const uint32_t before = ph;
				ph += add;
				if (ph < before) {   // a new value, and how long this one lasts
					v = bipolar(next(r));
					const float a = base * (1.0f + uneven * (bipolar(next(r)) * 0.95f));
					add = a < 2147483648.0f ? (uint32_t)a : 2147483648u;
				}
				out[i] = v * 0.6f;
			}
			held = v; phase[0] = ph; inc[0] = add;
		} break;
		case GATE: {
			const uint32_t i1 = inc[0], i2 = inc[1], width = inc[2];
			const float level = k[0];
			uint32_t p1 = phase[0], p2 = phase[1];
			for (uint32_t i = 0; i < BLOCK; i++) {
				p1 += i1; p2 += i2;
				const float open = (p1 < width ? level : 0.0f) + (p2 < width ? level : 0.0f);
				out[i] = bipolar(next(r)) * open;
			}
			phase[0] = p1; phase[1] = p2;
		} break;
		case RESO: {   // two steps of a small state variable filter per sample: it bears a fast cutoff
			const uint32_t add = inc[0];
			const float depth = k[0], center = k[1], level = 0.85f - 0.07f * depth;
			uint32_t ph = phase[0];
			float lo = low, bp = band;
			for (uint32_t i = 0; i < BLOCK; i++) {
				ph += add;
				float f = center * octaves(depth * sine(ph));
				if (f > 0.95f) f = 0.95f;
				const float n = bipolar(next(r));
				lo += f * bp;
				bp += f * (n - lo - 0.33f * bp);
				lo += f * bp;
				bp += f * (n - lo - 0.33f * bp);
				out[i] = bp * level;
			}
			phase[0] = ph; low = lo; band = bp;
		} break;
		case RADIO: {
			constexpr uint32_t WIDTH = 0x59999999u;   // 35 %
			uint32_t p1 = phase[0], p2 = phase[1], p3 = phase[2], p4 = phase[3];
			for (uint32_t i = 0; i < BLOCK; i++) {
				const bool h1 = p1 < WIDTH, h2 = p2 < WIDTH, h3 = p3 < WIDTH, h4 = p4 < WIDTH;
				p1 += h2 ? inc[4] : inc[0];
				p2 += h1 ? inc[5] : inc[1];
				p3 += h4 ? inc[6] : inc[2];
				p4 += h3 ? inc[7] : inc[3];
				out[i] = (h1 ? 0.5f : 0.0f) + (h3 ? 0.5f : 0.0f);
			}
			phase[0] = p1; phase[1] = p2; phase[2] = p3; phase[3] = p4;
		} break;
		case RING: {
			const uint32_t slow = inc[0], fast = inc[1], other = inc[2];
			uint32_t p1 = phase[0], p2 = phase[1];
			for (uint32_t i = 0; i < BLOCK; i++) {
				const bool same = ((p1 ^ p2) >> 31) == 0;   // the product of two squares
				p1 += same ? fast : slow;
				p2 += other;
				out[i] = same ? 0.33f : -0.33f;
			}
			phase[0] = p1; phase[1] = p2;
		} break;
		case CLUSTER: {
			const float depth = k[0];
			uint32_t m = mod_phase;
			for (uint32_t i = 0; i < BLOCK; i++) {
				m += inc[6];
				const uint32_t bend = (uint32_t)(int32_t)(depth * sine(m)) << 3;
				float sum = 0.0f;
				for (int j = 0; j < 6; j++) { phase[j] += inc[j]; sum += sine(phase[j] + bend) * PARTIAL_LEVEL[j]; }
				out[i] = sum;
			}
			mod_phase = m;
		} break;
		case WALK: {
			uint32_t add[4];
			for (int j = 0; j < 4; j++) {   // a step every block, back from the walls
				float w = walk[j] + bipolar(next(r)) * k[1];
				if (w < 0.0f) w = -w;
				if (w > 1.0f) w = 2.0f - w;
				walk[j] = w;
				add[j] = step(k[0] * (0.05f + w));
			}
			for (uint32_t i = 0; i < BLOCK; i++) {
				float sum = 0.0f;
				for (int j = 0; j < 4; j++) { phase[j] += add[j]; sum += pulse(phase[j], WALK_WIDTH[j]); }
				out[i] = sum * 0.2f;
			}
		} break;
		default: {
			const uint32_t chance = inc[0];
			const float left = k[0];
			float v = held;
			for (uint32_t i = 0; i < BLOCK; i++) {
				v *= left;
				if (next(r) <= chance) v = bipolar(next(r));
				out[i] = v;
			}
			held = v;
		} break;
	}
	rng = r;
}

void TextureCore::block(int16_t *out)
{
	float buf[BLOCK];
	if (fresh) { mode_now = mode_next; dirty = true; }
	else if (fade == 0 && mode_next != mode_now) fade = 1;
	if (dirty) prepare();
	source(buf);

	if (fade != 0) {
		constexpr float STEP = 1.0f / (FADE_BLOCKS * BLOCK);
		float g = (fade > 0 ? FADE_BLOCKS + 1 - fade : FADE_BLOCKS + fade) * BLOCK * STEP;
		const float s = fade > 0 ? -STEP : STEP;
		for (uint32_t i = 0; i < BLOCK; i++) { buf[i] *= g; g += s; }
		if (fade < 0) fade++;
		else if (fade < FADE_BLOCKS) fade++;
		else { mode_now = mode_next; dirty = true; fade = -FADE_BLOCKS; }   // silent here
	}

	// output filter: state variable, trapezoidal, stable at any cutoff. Its coefficients go in a
	// ramp to those of this block
	const float d = 1.0f / q_;
	const float g = tanf(hz_ * (3.14159265f / FS));
	const float t1 = 1.0f / (1.0f + g * (g + d)), t2 = g * t1, t3 = g * t2;
	// the resonance adds level: the input leaves room for it
	const float in = sqrtf(0.7f * d);
	const float l = (morph_ < 0.5f ? 1.0f - 2.0f * morph_ : 0.0f) * in;
	const float h = (morph_ > 0.5f ? 2.0f * morph_ - 1.0f : 0.0f) * in;
	const float b = (1.0f - fabsf(2.0f * morph_ - 1.0f)) * in * 1.4f;
	if (fresh) { a1 = t1; a2 = t2; a3 = t3; damp = d; gl = l; gb = b; gh = h; fresh = false; }
	const float s1 = (t1 - a1) * RAMP, s2 = (t2 - a2) * RAMP, s3 = (t3 - a3) * RAMP, sd = (d - damp) * RAMP;
	const float sl = (l - gl) * RAMP, sb = (b - gb) * RAMP, sh = (h - gh) * RAMP;
	float c1 = a1, c2 = a2, c3 = a3, cd = damp, ml = gl, mb = gb, mh = gh, y1 = z1, y2 = z2, offset = dc;
	for (uint32_t i = 0; i < BLOCK; i++) {
		c1 += s1; c2 += s2; c3 += s3; cd += sd;
		ml += sl; mb += sb; mh += sh;
		offset += (buf[i] - offset) * 0.0007f;   // the pulses are not centered: 5 Hz high pass
		const float v0 = buf[i] - offset;
		const float v3 = v0 - y2;
		const float v1 = c1 * y1 + c2 * v3;
		const float v2 = y2 + c2 * y1 + c3 * v3;
		y1 = 2.0f * v1 - y1;
		y2 = 2.0f * v2 - y2;
		out[i] = soften(ml * v2 + mb * v1 + mh * (v0 - cd * v1 - v2));
	}
	a1 = t1; a2 = t2; a3 = t3; damp = d; gl = l; gb = b; gh = h;
	z1 = y1; z2 = y2; dc = offset;
}

void TextureCore::render(int16_t *out, uint32_t n)
{
	for (; n >= BLOCK; n -= BLOCK, out += BLOCK) block(out);
}
