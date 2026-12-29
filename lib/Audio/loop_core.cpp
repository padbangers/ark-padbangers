/* Tempo synced loop player: see loop_core.h */

#include "loop_core.h"
#include <math.h>

namespace {
constexpr float FS = 44117.64706f;       // AUDIO_SAMPLE_RATE_EXACT on the Teensy 4.1
constexpr uint32_t FADE = 128;           // BEATS: 2.9 ms from one slice to the next
constexpr uint32_t LEAD = 160;           // a slice starts this long before its hit is loud (3.6 ms)
constexpr float RISE = 1.5f;
constexpr uint32_t APART = 1500;            // two hits are at least this far apart (34 ms)
constexpr float WHOLE = 0.4f;             // this much of a slice plays as it is; what comes after can be stretched
constexpr float WHOLE_MAX = 4400.0f;      // (100 ms at most)
constexpr uint32_t GRAIN = 1100;         // the tail gets a new grain every 25 ms, faded in over half of it
constexpr uint32_t JOIN = 512;           // TONES comes in over 12 ms, once its first frames are there
constexpr uint32_t SEAM = 192;           // another mode while it sounds: the step fades away
constexpr float LAX = 96.0f;             // samples the song may be away (2 ms): its tics are not finer
}
// rarely used, or a small loop: it stays in flash (on the Teensy) and leaves the fast memory to the rest
#if defined(__IMXRT1062__)
#define COLD __attribute__((section(".flashmem")))
#else
#define COLD
#endif
namespace {
inline int16_t clip(float v) { return v > 32767.0f ? 32767 : (v < -32767.0f ? -32767 : (int16_t)v); }
}

COLD void LoopCore::source(const int16_t *data, uint32_t frames, uint8_t channels, float beats, const uint32_t *hits_, uint8_t count)
{
	playing = false;
	src = data;
	length = data ? frames : 0;
	stride = channels == 2 ? 2 : 1;
	hit = hits_;
	hits = hits_ ? count : 0;
	setBeats(beats);
}

COLD void LoopCore::setBeats(float beats)
{
	beats = beats > 0.25f ? beats : 0.25f;
	if (playing) {                       // it goes on from the same place of the loop
		pos *= (double)(beats / beats_);
		if (pos >= (double)beats) pos = 0.0;
	}
	beats_ = beats;
	framesPerBeat = length / beats_;
	drift_left = 0;
}

COLD void LoopCore::tempo(float bpm)
{
	add = (bpm > 10.0f ? (bpm < 400.0f ? bpm : 400.0f) : 10.0f) * (1.0f / (60.0f * FS));
}

COLD float LoopCore::guessBeats(uint32_t frames, float bpm)
{
	const float exact = frames * (bpm / (60.0f * FS));
	float beats = 1.0f;
	while (beats < 64.0f && exact > beats * 1.41421f) beats *= 2.0f;
	return beats;
}

// a hit: the level of the highs rises well above what it was. Every fourth frame is enough
COLD uint8_t LoopCore::findHits(const int16_t *data, uint32_t frames, uint8_t channels, uint32_t *found)
{
	float f = 0.0f, w = 0.0f, p = 0.0f;
	uint8_t n = 0;
	for (uint32_t i = 0; i < frames; i += 4) {
		const float x = data[i * channels];
		const float d = fabsf(x - p);
		p = x;
		f += (d - f) * (d > f ? 0.25f : 0.02f);
		if (f > w * RISE + 60.0f && n < HITS && i > LEAD && i - LEAD > (n ? found[n - 1] : 0) + APART) {   // the loop itself starts with one
			found[n++] = i - LEAD;
			w = f;
		}
		w += (f - w) * (f > w ? 0.006f : 0.003f);
	}
	return n;
}

COLD bool LoopCore::start(float beat)
{
	if (!(beat > 0.0f && beat < beats_)) beat = 0.0f;
	if (playing && mode_next == mode_now) {
		float e = fabsf(beat - (float)pos);
		if (e > beats_ * 0.5f) e = beats_ - e;
		if (e < 0.03f && beats_ > 0.5f) { sync(beat); return false; }
	}
	pos = beat;
	drift_left = 0;
	mode_now = mode_next;
	seam = 0; was_l = was_r = 0.0f;
	voice[0].on = voice[1].on = false;
	slice_from = slice_to = 0;
	grain_left = 0;
	joined = 0;
	vocoder.begin();
	playing = length >= 64;
	return true;
}

COLD void LoopCore::sync(float beat)
{
	if (!(beat >= 0.0f && beat < beats_)) return;
	float e = beat - (float)pos;
	if (e > beats_ * 0.5f) e -= beats_;
	else if (e < beats_ * -0.5f) e += beats_;
	const float late = fabsf(e);
	if (late < LAX * add) { drift_left = 0; return; }
	// slowly, so REPITCH does not wobble; far away, in 23 ms
	drift_left = late > 20.0f * LAX * add ? 16 : 128;
	drift = e / (float)(drift_left * BLOCK);
}

// one frame between samples, cubic; the loop closes on itself
inline void LoopCore::read(double at, float &l, float &r) const
{
	const double len = length;
	while (at < 0.0) at += len;
	while (at >= len) at -= len;
	uint32_t i = at;
	if (i >= length) i = 0;
	const float f = (float)(at - i);
	const uint32_t i0 = i ? i - 1 : length - 1, i2 = i + 1 < length ? i + 1 : 0, i3 = i2 + 1 < length ? i2 + 1 : 0;
	const int16_t *a = src + i0 * stride, *b = src + i * stride, *c = src + i2 * stride, *d = src + i3 * stride;
	const float c1 = (c[0] - a[0]) * 0.5f, c3 = (b[0] - c[0]) * 1.5f + (d[0] - a[0]) * 0.5f;
	l = ((c3 * f + (a[0] - b[0] + c1 - c3)) * f + c1) * f + b[0];
	if (stride == 1) { r = l; return; }
	const float e1 = (c[1] - a[1]) * 0.5f, e3 = (b[1] - c[1]) * 1.5f + (d[1] - a[1]) * 0.5f;
	r = ((e3 * f + (a[1] - b[1] + e1 - e3)) * f + e1) * f + b[1];
}

void LoopCore::newSlice(uint32_t from, uint32_t to)
{
	Voice &old = voice[cur];
	if (old.on) old.slope = -1.0f / FADE;
	cur ^= 1;
	Voice &v = voice[cur];
	// it fades in before its time, so the hit itself comes whole; the first one starts right where the song is
	v.at = old.on ? (double)from - (double)(FADE * rate) : pos * (double)framesPerBeat;
	v.step = rate;
	v.gain = old.on ? 0.0f : 1.0f;       // the very first one keeps its attack
	v.slope = old.on ? 1.0f / FADE : 0.0f;
	v.on = true;
	slice_from = from;
	slice_to = to;
	grain_left = 0;
}

// a slice that is too short for its time: its tail is read slower, in grains that fit the one before. The hit is
// not in there, so nothing is heard twice. elapsed: frames of the song since the slice began
COLD void LoopCore::stretchTail(double elapsed, float stepFrames)
{
	const float size = slice_to - slice_from;
	const float whole = size * WHOLE < WHOLE_MAX ? size * WHOLE : WHOLE_MAX;   // frames played as they are
	const float time = size / stepFrames, wholeTime = whole / rate;           // in samples
	const float now = (float)elapsed / stepFrames;
	if (time * rate <= size * 1.01f || now < wholeTime || now > time - (float)GRAIN * 0.5f) return;
	Voice &old = voice[cur];
	double want = slice_from + (double)(whole + (now - wholeTime) * (size - (float)LEAD - whole) / (time - wholeTime));
	// near there, where it is most like what sounds now
	float top = -1e30f;
	int32_t shift = 0;
	const double low = slice_from + (double)(whole * 0.5f);
	// a grain is heard for one and a half times its length, with its fade out: never into the next hit
	const double high = slice_to - (double)(1.5f * GRAIN * rate) - (double)LEAD;
	if (want > high) want = high > low ? high : low;
	for (int32_t o = -360; o <= 360; o += 24) {
		if (want + o < low || want + o > high) continue;
		float sum = 0.0f, energy = 1.0f;
		uint32_t a = (uint32_t)(old.at < 0.0 ? old.at + length : old.at), b = (uint32_t)(want + o);
		for (int i = 0; i < 40; i++, a += 11, b += 11) {
			while (a >= length) a -= length;
			while (b >= length) b -= length;
			const float x = src[a * stride], y = src[b * stride];
			sum += x * y; energy += x * x + y * y;
		}
		if (sum / energy > top) { top = sum / energy; shift = o; }
	}
	want += shift;
	old.slope = -2.0f / GRAIN;
	cur ^= 1;
	Voice &v = voice[cur];
	v.at = want; v.step = rate; v.gain = 0.0f; v.slope = 2.0f / GRAIN; v.on = true;
	grain_left = GRAIN;
}

void LoopCore::block(int16_t *left, int16_t *right)
{
	if (mode_next != mode_now) {         // from here on in the other mode
		mode_now = mode_next;
		slice_from = slice_to = 0;
		grain_left = 0;
		voice[0].on = voice[1].on = false;
		joined = 0;
		vocoder.begin();
		seam = SEAM;
	}
	const float move = add + (drift_left ? drift : 0.0f), stepFrames = move * framesPerBeat;
	const double from = pos * (double)framesPerBeat;
	// TONES needs 93 ms to get going: until then, and without memory for it, BEATS plays
	float tl[BLOCK], tr[BLOCK];
	bool tones = false;
	if (mode_now == TONES && vocoder.isOpen()) {
		tones = vocoder.ready();
		vocoder.block(src, length, stride, from, stepFrames, rate, tl, tr);
	}
	if (!tones) joined = 0;
	const bool slices = mode_now != REPITCH && joined < JOIN;
	for (uint32_t i = 0; i < BLOCK; i++) {
		float l = 0.0f, r = 0.0f, a, b;
		if (mode_now == REPITCH) {
			read(from + (double)(i * stepFrames), l, r);
		} else if (slices) {
			// where the song will be when a slice that starts now has faded in
			double ahead = from + (double)((i + FADE) * stepFrames);
			if (ahead >= length) ahead -= length;
			uint32_t at = ahead > 0.0 ? (uint32_t)ahead : 0;
			// the hit on the one, played early, is at the end of the loop: its slice goes on over the seam
			const uint32_t first = hits ? hit[0] : length;
			if (hits > 1 && hit[hits - 1] + APART > length && at < first) { at += length; ahead += length; }
			if (at < slice_from || at >= slice_to) {
				uint8_t n = 0;
				while (n < hits && hit[n] <= at) n++;
				uint32_t start_ = n ? hit[n - 1] : 0, end_ = n < hits ? hit[n] : length;
				if (n == hits && hits > 1 && hit[hits - 1] + APART > length) end_ = length + first;
				newSlice(start_, end_);
			}
			if (grain_left) grain_left--;
			else stretchTail(ahead - (double)slice_from, stepFrames);
			for (Voice &v : voice) {
				if (!v.on) continue;
				read(v.at, a, b);
				l += a * v.gain; r += b * v.gain;
				v.gain += v.slope;
				if (v.gain >= 1.0f) { v.gain = 1.0f; v.slope = 0.0f; }
				else if (v.gain <= 0.0f && v.slope < 0.0f) v.on = false;
				v.at += (double)v.step;
			}
		}
		if (tones) {
			const float g = joined * (1.0f / JOIN);
			if (joined < JOIN) joined++;
			l += (tl[i] - l) * g; r += (tr[i] - r) * g;   // once in, only TONES
		}
		if (seam) {
			if (seam == SEAM) { was_l -= l; was_r -= r; }
			const float g = seam * (1.0f / SEAM);
			l += was_l * g * g; r += was_r * g * g;
			seam--;
		}
		left[i] = clip(l); right[i] = clip(r);
	}
	if (!seam) { was_l = left[BLOCK - 1]; was_r = right[BLOCK - 1]; }
	if (drift_left) drift_left--;
	pos += (double)(move * BLOCK);
	if (pos >= (double)beats_) pos -= (double)beats_;
	else if (pos < 0.0) pos += (double)beats_;
}

void LoopCore::render(int16_t *left, int16_t *right, uint32_t n)
{
	for (; n >= BLOCK; n -= BLOCK, left += BLOCK, right += BLOCK) {
		if (playing) block(left, right);
		else for (uint32_t i = 0; i < BLOCK; i++) left[i] = right[i] = 0;
	}
}
