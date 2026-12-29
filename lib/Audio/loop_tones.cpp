/* Phase vocoder: see loop_tones.h */

#include "loop_tones.h"
#include <math.h>
#include <stdlib.h>

// it stays in flash (on the Teensy) and leaves the fast memory to the rest: rarely used, or a loop that fits in the cache
#if defined(__IMXRT1062__)
#define COLD __attribute__((section(".flashmem")))
#else
#define COLD
#endif

namespace {
constexpr uint32_t N = LoopTones::N, H = N / 2, HOP = LoopTones::HOP;
constexpr uint32_t STEPS = 136;          // of a frame
constexpr uint32_t LOADS = 16;           // of them, the ones that read the loop
float *wave = nullptr;                   // a cosine, for all
uint8_t open_ = 0;
inline float cosine(uint32_t i) { return wave[i & (N - 1)]; }
inline float sine(uint32_t i) { return wave[(i - N / 4) & (N - 1)]; }

// place of bin k in the spectrum: its six base 4 digits the other way round
inline uint32_t place(uint32_t k)
{
#if defined(__ARM_ARCH_7EM__)
	uint32_t r;
	__asm__("rbit %0, %1" : "=r" (r) : "r" (k));
	r >>= 20;
#else
	uint32_t r = 0;
	for (int i = 0; i < 12; i++) r |= (k >> i & 1) << (11 - i);
#endif
	return (r & 0x555) << 1 | (r >> 1 & 0x555);
}
inline float root(float v)
{
#if defined(__ARM_ARCH_7EM__)
	__asm__("vsqrt.f32 %0, %1" : "=t" (v) : "t" (v));   // sqrtf() also checks for errors
	return v;
#else
	return sqrtf(v);
#endif
}
inline int16_t clip(float v) { return v > 32767.0f ? 32767 : (v < -32767.0f ? -32767 : (int16_t)v); }
}

COLD bool LoopTones::open()
{
	if (x) return true;
	if (open_ >= VOICES) return false;
	if (!wave) {
		wave = (float *)malloc(N * sizeof(float));
		if (!wave) return false;
		for (uint32_t i = 0; i < N; i++) wave[i] = cosf(i * (6.2831853f / N));
	}
	Bin *mem = (Bin *)malloc((N + 2 * (H + 1)) * sizeof(Bin) + RING * 2 * sizeof(int16_t));
	if (!mem) {
		if (!open_) { free(wave); wave = nullptr; }
		return false;
	}
	open_++;
	past = mem + N;
	out = past + H + 1;
	ring = (int16_t *)(out + H + 1);
	begin();
	__asm__ volatile("" ::: "memory");   // from here on the audio interrupt uses it
	x = mem;
	return true;
}

COLD void LoopTones::close()
{
	if (!x) return;
	free(x);
	x = nullptr;
	if (--open_ == 0) { free(wave); wave = nullptr; }
}

void LoopTones::block(const int16_t *src, uint32_t length, uint8_t stride, double song, float move, float rate, float *left, float *right)
{
	if (at == 0) {                       // a new frame: it will start to sound in a hop
		data = src; len = length; step_ch = stride - 1;
		ratio = rate;
		center = song + (double)((HOP + N / 2) * move);
		if (rate == 1.0f) center = floor(center);   // no need to interpolate
		done = 0;
		spent = 0;
		heavy = 2 + (uint32_t)(ratio * (step_ch ? 3.0f : 1.5f));   // to read 512 frames, compared with the other steps (estimated)
		play = frames ? write : 0;
		write = play + HOP < RING ? play + HOP : 0;
	}
	const uint32_t until = (at / BLOCK + 1) * (STEPS - LOADS + LOADS * heavy) / (HOP / BLOCK);
	if (ready()) {
		const int16_t *r = ring + (play + at) * 2;
		for (uint32_t i = 0; i < BLOCK; i++, r += 2) { left[i] = r[0] * 2.0f; right[i] = r[step_ch] * 2.0f; }
	}
	while (done < STEPS && spent < until) { spent += cost(done); step(done++); }
	at += BLOCK;
	if (at >= HOP) { at = 0; if (frames < 1000) frames++; }
}

void LoopTones::step(uint32_t s)
{
	if (s < 8) load(center - (double)((HOP + N / 2) * ratio), s * 512);
	else if (s < 16) pass(N, (s - 8) * 128, false);
	else if (s < 24) pass(N / 4, (s - 16) * 128, false);
	else if (s < 40) small((s - 24) * 256, false);
	else if (s < 44) keep((s - 40) * 512);
	else if (s < 52) load(center - (double)(N / 2 * ratio), (s - 44) * 512);
	else if (s < 60) pass(N, (s - 52) * 128, false);
	else if (s < 68) pass(N / 4, (s - 60) * 128, false);
	else if (s < 84) small((s - 68) * 256, false);
	else if (s < 88) change((s - 84) * 512);
	else if (s < 96) peaks((s - 88) * 256);
	else if (s < 112) small((s - 96) * 256, true);
	else if (s < 120) pass(N / 4, (s - 112) * 128, true);
	else if (s < 128) pass(N, (s - 120) * 128, true);
	else add((s - 128) * 512);
}

// 512 frames of the loop, in the window
void LoopTones::load(double first, uint32_t from)
{
	const double size = len;
	double p = first + (double)(from * ratio);
	p -= floor(p / size) * size;
	uint32_t i = (uint32_t)p;
	float f = (float)(p - i);
	const uint32_t whole = (uint32_t)ratio;
	const float part = ratio - whole;
	const uint32_t s = step_ch + 1;
	for (uint32_t n = from; n < from + 512; n++) {
		while (i >= len) i -= len;
		const float w = 0.5f - 0.5f * cosine(n);
		const int16_t *b = data + i * s;
		float l = b[0], r = b[step_ch];
		if (ratio != 1.0f) {
			const int16_t *a = data + (i ? i - 1 : len - 1) * s;
			const uint32_t i2 = i + 1 < len ? i + 1 : 0;
			const int16_t *c = data + i2 * s, *d = data + (i2 + 1 < len ? i2 + 1 : 0) * s;
			const float c1 = (c[0] - a[0]) * 0.5f, c3 = (b[0] - c[0]) * 1.5f + (d[0] - a[0]) * 0.5f;
			l += ((c3 * f + (a[0] - b[0] + c1 - c3)) * f + c1) * f;
			if (step_ch) {
				const float e1 = (c[1] - a[1]) * 0.5f, e3 = (b[1] - c[1]) * 1.5f + (d[1] - a[1]) * 0.5f;
				r += ((e3 * f + (a[1] - b[1] + e1 - e3)) * f + e1) * f;
			}
		}
		x[n].re = l * w;
		x[n].im = step_ch ? r * w : 0.0f;
		f += part;
		i += whole;
		if (f >= 1.0f) { f -= 1.0f; i++; }
	}
}

// one butterfly of a radix 4 pass over groups of 4 q points; w: its angle
static inline __attribute__((always_inline)) void forth(LoopTones::Bin *b, uint32_t q, uint32_t w)
{
	LoopTones::Bin &p0 = b[0], &p1 = b[q], &p2 = b[2 * q], &p3 = b[3 * q];
	const float ar = p0.re + p2.re, ai = p0.im + p2.im, br = p0.re - p2.re, bi = p0.im - p2.im;
	const float cr = p1.re + p3.re, ci = p1.im + p3.im, dr = p1.im - p3.im, di = p3.re - p1.re;   // -i (p1 - p3)
	const float c1 = cosine(w), s1 = sine(w), c2 = cosine(2 * w), s2 = sine(2 * w), c3 = cosine(3 * w), s3 = sine(3 * w);
	p0.re = ar + cr; p0.im = ai + ci;
	float u = br + dr, v = bi + di;
	p1.re = u * c1 + v * s1; p1.im = v * c1 - u * s1;
	u = ar - cr; v = ai - ci;
	p2.re = u * c2 + v * s2; p2.im = v * c2 - u * s2;
	u = br - dr; v = bi - di;
	p3.re = u * c3 + v * s3; p3.im = v * c3 - u * s3;
}

static inline __attribute__((always_inline)) void back(LoopTones::Bin *b, uint32_t q, uint32_t w)
{
	LoopTones::Bin &p0 = b[0], &p1 = b[q], &p2 = b[2 * q], &p3 = b[3 * q];
	const float c1 = cosine(w), s1 = sine(w), c2 = cosine(2 * w), s2 = sine(2 * w), c3 = cosine(3 * w), s3 = sine(3 * w);
	const float r1 = p1.re * c1 - p1.im * s1, i1 = p1.im * c1 + p1.re * s1;
	const float r2 = p2.re * c2 - p2.im * s2, i2 = p2.im * c2 + p2.re * s2;
	const float r3 = p3.re * c3 - p3.im * s3, i3 = p3.im * c3 + p3.re * s3;
	const float ar = p0.re + r2, ai = p0.im + i2, br = p0.re - r2, bi = p0.im - i2;
	const float cr = r1 + r3, ci = i1 + i3, dr = i3 - i1, di = r1 - r3;   // i (p1 - p3)
	p0.re = ar + cr; p0.im = ai + ci;
	p1.re = br + dr; p1.im = bi + di;
	p2.re = ar - cr; p2.im = ai - ci;
	p3.re = br - dr; p3.im = bi - di;
}

// 128 butterflies of one of the two passes over all the data
void LoopTones::pass(uint32_t size, uint32_t from, bool inverse)
{
	const uint32_t q = size / 4, t = N / size;
	Bin *b = x + from / q * size;
	for (uint32_t j = from % q, to = j + 128; j < to; j++) {
		if (inverse) back(b + j, q, j * t);
		else forth(b + j, q, j * t);
	}
}

// the other four passes, 256 points at a time: they fit in the cache
void LoopTones::small(uint32_t from, bool inverse)
{
	Bin *const first = x + from, *const end = first + 256;
	if (!inverse) {
		for (uint32_t q = 64; q; q /= 4)
			for (Bin *b = first; b < end; b += 4 * q)
				for (uint32_t j = 0; j < q; j++) forth(b + j, q, j * (N / 4 / q));
	} else {
		for (uint32_t q = 1; q <= 64; q *= 4)
			for (Bin *b = first; b < end; b += 4 * q)
				for (uint32_t j = 0; j < q; j++) back(b + j, q, j * (N / 4 / q));
	}
}

// left + right at bin k: left is the even part of the spectrum, right the odd one
inline LoopTones::Bin LoopTones::sum(uint32_t k) const
{
	const Bin a = x[place(k)], b = x[place((N - k) & (N - 1))];
	Bin s = {(a.re + b.re) * 0.5f, (a.im - b.im) * 0.5f};
	if (step_ch) { s.re += (a.im + b.im) * 0.5f; s.im += (b.re - a.re) * 0.5f; }
	return s;
}

COLD void LoopTones::keep(uint32_t from)
{
	for (uint32_t k = from, to = from + 512 < H ? from + 512 : H + 1; k < to; k++) past[k] = sum(k);
}

// how much louder this frame is than the loop a hop earlier: an attack?
COLD void LoopTones::change(uint32_t from)
{
	if (from == 0) { up = 0.0f; all = 1.0f; }
	for (uint32_t k = from ? from : 5, to = from + 512 < H ? from + 512 : H + 1; k < to; k++) {
		const Bin s = sum(k), p = past[k];
		const float now = root(s.re * s.re + s.im * s.im), before = root(p.re * p.re + p.im * p.im);
		if (now > before) up += now - before;
		all += before;
	}
	if (from + 512 < H) return;
	attack = up > all * 0.7f && guard == 0;
	if (guard) guard--;
	if (attack) guard = 3;
	turned = 0; peak = 0;
	m[0] = m[1] = m[2] = m[3] = m[4] = 0.0f;
}

// the bins up to this one go on in the phase in which the last frame left the peak among them
COLD void LoopTones::turn(uint32_t to)
{
	float c = 1.0f, s = 0.0f;
	if (peak && !attack && frames) {
		const Bin y = out[peak], p = past[peak];
		c = y.re * p.re + y.im * p.im;
		s = y.im * p.re - y.re * p.im;
		const float a = root(c * c + s * s);
		if (a > 1e-9f) { const float d = 1.0f / a; c *= d; s *= d; }
		else { c = 1.0f; s = 0.0f; }
	}
	for (; turned <= to; turned++) {
		const uint32_t k = turned;
		const Bin a = sum(k);
		if (k == 0 || k == H) { out[k] = a; continue; }
		out[k] = {a.re * c - a.im * s, a.im * c + a.re * s};
		Bin &u = x[place(k)], &v = x[place(N - k)];
		u = {u.re * c - u.im * s, u.im * c + u.re * s};
		v = {v.re * c + v.im * s, v.im * c - v.re * s};
	}
}

COLD void LoopTones::peaks(uint32_t from)
{
	const uint32_t to = from + 256 < H ? from + 256 : H + 1;
	for (uint32_t k = from; k < to; k++) {
		const Bin s = sum(k);
		m[0] = m[1]; m[1] = m[2]; m[2] = m[3]; m[3] = m[4];
		m[4] = s.re * s.re + s.im * s.im;
		if (k < 4) continue;
		const uint32_t c = k - 2;
		if (m[2] > m[1] && m[2] >= m[3] && m[2] > m[0] && m[2] >= m[4]) {
			if (peak) turn(low_at);          // the last peak has the bins up to the lowest one in between
			peak = c; low = m[2]; low_at = c;
		} else if (m[2] < low) { low = m[2]; low_at = c; }
	}
	if (to == H + 1) turn(H);
}

// 512 samples of the frame into the ring. Its last quarter is new there, and the first frame all of it
void LoopTones::add(uint32_t from)
{
	const float gain = 0.5f / N * (HOP * 8.0f / (3.0f * N));
	const bool fresh = frames == 0 || from >= N - HOP;
	uint32_t w = write + from;
	if (w >= RING) w -= RING;
	int16_t *r = ring + w * 2;               // 512 divides the ring: no wrap inside
	for (uint32_t i = from; i < from + 512; i++, r += 2) {
		const float g = (0.5f - 0.5f * cosine(i)) * gain;
		const float a = x[i].re * g, b = x[i].im * g;
		r[0] = clip(fresh ? a : r[0] + a);
		r[1] = clip(fresh ? b : r[1] + b);
	}
}
