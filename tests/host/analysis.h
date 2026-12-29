// Helpers for the host tests: signal measurements, nothing of the firmware
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>
using Buf = std::vector<int16_t>;
constexpr double FS = 44117.64706;   // AUDIO_SAMPLE_RATE_EXACT of the Teensy 4.1

inline double rms(const Buf &b) { double s = 0; for (int v : b) s += double(v) * v; return std::sqrt(s / b.size()); }
inline int peak(const Buf &b) { int m = 0; for (int v : b) m = std::max(m, std::abs(v)); return m; }
inline double clipped(const Buf &b) { size_t n = 0; for (int v : b) n += std::abs(v) >= 32767; return double(n) / b.size(); }
inline double correlation(const Buf &a, const Buf &b) {
	double ab = 0, aa = 0, bb = 0;
	for (size_t i = 0; i < a.size(); i++) { ab += double(a[i]) * b[i]; aa += double(a[i]) * a[i]; bb += double(b[i]) * b[i]; }
	return ab / std::sqrt(aa * bb + 1e-9);
}
// power at one frequency (Goertzel, Hann window)
inline double power(const Buf &b, double hz) {
	const double w = 2 * M_PI * hz / FS, c = 2 * std::cos(w);
	double s1 = 0, s2 = 0;
	for (size_t i = 0; i < b.size(); i++) {
		const double s = b[i] * (0.5 - 0.5 * std::cos(2 * M_PI * i / b.size())) + c * s1 - s2;
		s2 = s1; s1 = s;
	}
	return (s1 * s1 + s2 * s2 - c * s1 * s2) / b.size();
}
inline double bandPower(const Buf &b, double lo, double hi, double step) {
	double s = 0; for (double f = lo; f < hi; f += step) s += power(b, f); return s;
}
inline double strongest(const Buf &b, double lo, double hi) {
	double best = 0, at = 0;
	for (double f = lo; f < hi; f *= 1.004) { const double p = power(b, f); if (p > best) { best = p; at = f; } }
	return at;
}
inline int maxStep(const Buf &b, size_t from, size_t to) {
	int m = 0; for (size_t i = std::max<size_t>(from, 1); i < to; i++) m = std::max(m, std::abs(b[i] - b[i - 1])); return m;
}
