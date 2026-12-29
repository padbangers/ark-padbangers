// Tests of the DSP of the LOOP device, on a computer
#include "../../lib/Audio/loop_core.h"
#include "analysis.h"
#include <cstdio>
static int failures = 0;
#define CHECK(ok, ...) do { if (!(ok)) { failures++; printf("  FAIL line %d: %s | ", __LINE__, #ok); printf(__VA_ARGS__); printf("\n"); } } while (0)
#define RUN(name) do { const int before = failures; name(); printf("%s %s\n", failures == before ? "ok  " : "FAIL", #name); } while (0)
static const char *const N[3] = {"REPITCH", "BEATS", "TONES"};
constexpr float SRC_BPM = 120;
static Buf sine(double hz, double beats, int ch = 1) {
	const size_t n = beats * 60 / SRC_BPM * 44117.647; Buf b(n * ch);
	hz = std::round(hz * n / FS) * FS / n;    // whole cycles: the loop closes
	for (size_t i = 0; i < n; i++) for (int c = 0; c < ch; c++) b[i * ch + c] = (c ? 6000 : 12000) * std::sin(2 * M_PI * hz * i / FS);
	return b;
}
// a click at the start of every beat
static Buf clicks(double beats) {
	const size_t n = beats * 60 / SRC_BPM * 44117.647; Buf b(n, 0);
	for (int q = 0; q < beats; q++) for (int i = 0; i < 300; i++) b[size_t(q * n / beats) + i] = 20000 * std::exp(-i / 60.0) * std::cos(i * 0.5);
	return b;
}
static Buf play(const Buf &s, int ch, float beats, int m, float bpm, double sec, float pitch = 1, Buf *right = nullptr) {
	uint32_t hits[LoopCore::HITS]; const uint8_t n = LoopCore::findHits(s.data(), s.size() / ch, ch, hits);
	LoopCore c; c.openTones(); c.source(s.data(), s.size() / ch, ch, beats, hits, n); c.mode(m); c.tempo(bpm); c.pitch(pitch); c.start(0);
	Buf l(size_t(sec * FS / 64) * 64), r(l.size()); c.render(l.data(), r.data(), l.size()); if (right) *right = r; return l;
}
static void hits_stay_on_the_beat() {
	const Buf s = clicks(8);
	for (int m = 0; m < 3; m++) for (float bpm : {80.f, 100.f, 120.f, 133.f, 160.f}) {
		const Buf b = play(s, 1, 8, m, bpm, 12); const double beat = 60 / bpm * FS;
		const double tol = m == 2 ? 0.030 * FS : 0.004 * FS;    // TONES places grains, not hits
		double worst = 0; int silent = 0;
		for (int q = 1; (q + 1) * beat < b.size(); q++) {
			const int from = q * beat - beat / 2; int at = from, pk = 0;
			for (int i = from; i < from + beat; i++) if (std::abs(b[i]) > pk) { pk = std::abs(b[i]); at = i; }
			if (pk < 4000) silent++;
			worst = std::max(worst, std::fabs(at - q * beat));
		}
		CHECK(worst < tol, "%s %.0f BPM: %.1f ms off", N[m], bpm, worst / FS * 1000);
		CHECK(silent == 0, "%s %.0f BPM: %d hits missing", N[m], bpm, silent);
	}
}
static void pitch_is_right() {
	const Buf s = sine(440, 4);
	for (float bpm : {90.f, 120.f, 150.f}) {
		const double want[3] = {440 * bpm / SRC_BPM, 440, 440};
		for (int m = 0; m < 3; m++) { const double f = strongest(play(s, 1, 4, m, bpm, 2), 150, 1500); CHECK(std::fabs(f / want[m] - 1) < 0.02, "%s %.0f BPM: %.0f Hz, not %.0f", N[m], bpm, f, want[m]); }
		// BEATS repeats short pieces when it is too short: a steady tone gets side bands
		for (int m = 1; m < 3; m++) { const double f = strongest(play(s, 1, 4, m, bpm, 2, 1.4983f), 150, 1500); CHECK(std::fabs(f / 659.3 - 1) < (m == 1 ? 0.07 : 0.02), "%s +7: %.0f Hz", N[m], f); }
	}
}
static void no_clicks() {   // a sine has no corners: any big step is ours
	const Buf s = sine(220, 4);
	for (int m = 0; m < 3; m++) for (float bpm : {85.f, 97.f, 120.f, 141.f, 170.f}) {
		const Buf b = play(s, 1, 4, m, bpm, 6); const double fair = 12000 * 2 * M_PI * 220 / FS * std::max(1.f, m ? 1.f : bpm / SRC_BPM);
		CHECK(maxStep(b, 500, b.size()) < fair * 2.2, "%s %.0f BPM: step %d, a sine has %.0f", N[m], bpm, maxStep(b, 500, b.size()), fair);
	}
}
static void tones_keeps_the_level() {
	const Buf s = sine(220, 4); const double ref = 12000 / std::sqrt(2);
	for (float bpm : {90.f, 113.f, 150.f}) {
		const Buf b = play(s, 1, 4, 2, bpm, 6); double lo = 1e9, hi = 0;
		for (size_t i = 4096; i + 2048 < b.size(); i += 1024) { const double r = rms(Buf(b.begin() + i, b.begin() + i + 2048)); lo = std::min(lo, r); hi = std::max(hi, r); }
		CHECK(lo > ref * 0.7 && hi < ref * 1.2, "%.0f BPM: %.0f..%.0f, not %.0f", bpm, lo, hi, ref);
	}
}
// plucked notes over a held chord, eight to the bar: what a slowed down loop gets wrong first
static Buf plucks(bool chord, bool notes) {
	const size_t n = 4 * 60 / SRC_BPM * 44117.647; std::vector<double> x(n, 0);
	const double low[5] = {110, 164.8, 220, 277.2, 329.6}, high[4] = {554.4, 659.3, 880, 1108.7};
	if (chord) for (double hz : low) { hz = std::round(hz * n / FS) * FS / n; for (size_t i = 0; i < n; i++) x[i] += 1500 * std::sin(2 * M_PI * hz * i / FS + hz); }
	if (notes) for (int k = 0; k < 8; k++) for (int i = 0; i < 9000; i++) x[(k * n / 8 + i) % n] += 7000 * std::min(1.0, i / 90.0) * std::exp(-i / 2600.0) * std::sin(2 * M_PI * high[k * 3 % 4] * i / FS);
	return Buf(x.begin(), x.end());
}
// moments where the level jumps up, at least 25 ms apart
static int attacks(const Buf &b) {
	std::vector<double> e; int n = 0; size_t last = 0;
	for (size_t i = 0; i + 441 < b.size(); i += 220) e.push_back(rms(Buf(b.begin() + i, b.begin() + i + 441)));
	const double top = *std::max_element(e.begin(), e.end());
	for (size_t i = 3; i < e.size(); i++) if (e[i] > 1.3 * e[i - 2] + 0.05 * top && (n == 0 || i - last > 5)) { n++; last = i; }
	return n;
}
static void slow_tones_repeats_no_attack() {
	const Buf s = plucks(false, true);
	const int same = attacks(play(s, 1, 4, 0, 120, 8));
	CHECK(std::abs(same - 32) <= 1, "the counter is wrong: %d attacks in the original", same);
	for (float bpm : {84.f, 96.f, 108.f, 120.f, 135.f, 160.f}) {   // near half the tempo, attacks smear and count twice
		const double sec = 16 * 60 / bpm; const int n = attacks(play(s, 1, 4, 2, bpm, sec)), want = 32;
		CHECK(std::abs(n - want) <= 2, "%.0f BPM: %d attacks, not %d", bpm, n, want);
	}
}
// a drummer ahead of the grid: every hit 15 ms early. Cut on the grid, each one would be heard twice
static void beats_hears_early_hits_once() {
	const size_t n = 4 * 60 / SRC_BPM * 44117.647; Buf s(n, 0); uint32_t seed = 1;
	for (int k = 0; k < 8; k++) for (int i = 0; i < 5000; i++) { seed = seed * 1664525 + 1013904223; s[(k * n / 8 + n - 660 + i) % n] += int32_t(seed) / 2147483648.0 * 14000 * std::exp(-i / 900.0); }
	for (float bpm : {60.f, 78.f, 96.f, 120.f, 150.f, 180.f}) {
		const int a = attacks(play(s, 1, 4, 1, bpm, 16 * 60 / bpm));
		CHECK(std::abs(a - 32) <= 1, "%.0f BPM: %d hits, not 32", bpm, a);
	}
}
static void slow_tones_does_not_tremble() {   // a held chord: its level goes up and down no more than in the original
	const Buf s = plucks(true, false);
	auto tremble = [](const Buf &b) { double sum = 0, sq = 0; int n = 0; for (size_t i = 8192; i + 1764 < b.size(); i += 441) { const double r = rms(Buf(b.begin() + i, b.begin() + i + 1764)); sum += r; sq += r * r; n++; } return std::sqrt(sq / n - sum / n * sum / n) / (sum / n); };
	const double ref = tremble(play(s, 1, 4, 0, 120, 8));
	for (float bpm : {60.f, 84.f, 96.f, 108.f, 150.f}) { const double t = tremble(play(s, 1, 4, 2, bpm, 8)); CHECK(t < ref + 0.05, "%.0f BPM: %.3f, the original %.3f", bpm, t, ref); }
}
static void stereo_stays_stereo() {
	const Buf s = sine(330, 4, 2); for (int m = 0; m < 3; m++) { Buf r; const Buf l = play(s, 2, 4, m, 131, 3, 1, &r); CHECK(std::fabs(rms(l) / rms(r) - 2) < 0.1, "%s L/R %.2f", N[m], rms(l) / rms(r)); }
}
static void follows_tempo_and_sync() {
	const Buf s = clicks(8);
	for (int m = 0; m < 3; m++) {
		LoopCore c; c.openTones(); c.source(s.data(), s.size(), 1, 8, nullptr, 0); c.mode(m); c.start(0); Buf l(64), r(64); double song = 0;
		for (int i = 0; i < 20000; i++) {   // the tempo wanders, and the sequencer's tics say where the song is
			const float bpm = 120 + 40 * std::sin(i * 0.002); c.tempo(bpm * 1.01f);   // 1 % wrong on purpose
			c.render(l.data(), r.data(), 64); song = std::fmod(song + bpm / 60 * 64 / FS, 8); if (i % 14 == 0) c.sync(song);
			double e = std::fabs(c.position() - song); e = std::min(e, 8 - e); if (i > 200) CHECK(e < 0.02, "%s block %d: %.3f beats off", N[m], i, e);
			if (failures > 5) return;
		}
	}
}
static void guess() {
	CHECK(LoopCore::guessBeats(8 * 60 / 124. * FS, 130) == 8, "%f", LoopCore::guessBeats(8 * 60 / 124. * FS, 130));
	CHECK(LoopCore::guessBeats(4 * 60 / 100. * FS, 125) == 4, "%f", LoopCore::guessBeats(4 * 60 / 100. * FS, 125));
	CHECK(LoopCore::guessBeats(16 * 60 / 170. * FS, 140) == 16, "%f", LoopCore::guessBeats(16 * 60 / 170. * FS, 140));
	CHECK(LoopCore::guessBeats(0, 120) > 0, "zero");
}
static void odd_input_does_no_harm() {
	Buf l(6400), r(6400); LoopCore c; c.start(0); c.render(l.data(), r.data(), 6400); CHECK(peak(l) == 0, "no source, but it sounds");
	for (size_t n : {1, 7, 65, 3000}) for (int m = 0; m < 3; m++) for (float p : {0.1f, 8.f, NAN}) for (float bpm : {0.f, 20.f, 999.f}) {
		Buf s(n * 2, 9000); LoopCore d; if (n != 7) d.openTones(); uint32_t h[LoopCore::HITS]; d.source(s.data(), n, 2, 4, h, LoopCore::findHits(s.data(), n, 2, h)); d.mode(m); d.tempo(bpm); d.pitch(p); d.start(3.99f); d.render(l.data(), r.data(), 6400); d.sync(1e6f); d.start(-1); d.render(l.data(), r.data(), 6400); }
	const Buf s = sine(220, 4); LoopCore e; e.openTones(); e.source(s.data(), s.size(), 1, 4, nullptr, 0); e.tempo(120); e.start(0);
	for (int i = 0; i < 3000; i++) { e.mode(i % 3); e.render(l.data(), r.data(), 64); }
	CHECK(peak(l) <= 32767, "x"); CHECK(sizeof(LoopCore) < 900, "%zu bytes", sizeof(LoopCore));
}
static double wobble(const Buf &b, size_t from) {   // what is not the tone, in dB: its frequency is fitted
	const size_t n = 16384; double best = 0, all = 0; std::vector<double> h(n), x(n);
	for (size_t i = 0; i < n; i++) { h[i] = .5 - .5 * std::cos(2 * M_PI * i / n); x[i] = b[from + i] * h[i]; all += x[i] * x[i]; }
	double ww = 0; for (double v : h) ww += v * v;
	for (double f = 219; f < 221; f += 0.01) { double c = 0, s = 0; for (size_t i = 0; i < n; i++) { const double a = 2 * M_PI * f * i / FS; c += x[i] * h[i] * std::cos(a); s += x[i] * h[i] * std::sin(a); } best = std::max(best, 2 * (c * c + s * s) / ww); }
	return 10 * std::log10(std::max(all - best, 1e-3) / all);
}
static void tones_is_clean() {
	const Buf s = sine(220, 4); for (float bpm : {90.f, 113.f, 150.f}) { const double d = wobble(play(s, 1, 4, 2, bpm, 3), 30000); printf("  %.0f BPM: rest %.0f dB\n", bpm, d); CHECK(d < -60, "%.0f BPM: %.0f dB", bpm, d); }
}
static void only_two_tones() {
	LoopCore a, b, c; CHECK(a.openTones() && b.openTones(), "no memory"); CHECK(!c.openTones(), "a third one"); a.closeTones(); CHECK(c.openTones(), "not given back");
	const Buf s = sine(220, 4); a.source(s.data(), s.size(), 1, 4, nullptr, 0); a.mode(2); a.tempo(90); a.start(0); Buf l(64000), r(64000); a.render(l.data(), r.data(), 64000); CHECK(rms(l) > 6000, "silent without memory");
	b.source(s.data(), s.size(), 1, 4, nullptr, 0); b.mode(2); b.tempo(90); b.start(0); b.render(l.data(), r.data(), 64000); b.closeTones(); b.render(l.data(), r.data(), 64000); CHECK(rms(l) > 6000, "silent once the memory is gone");
}
static void same_place_goes_on() {   // a note on every bar of a loop that plays: as without it
	const Buf s = sine(220, 4); for (int m = 0; m < 3; m++) { LoopCore c; c.openTones(); c.source(s.data(), s.size(), 1, 4, nullptr, 0); c.mode(m); c.tempo(100); c.start(0);
		Buf l(64), r(64); int again = 0, n = 0; Buf o; for (int i = 0; i < 9000; i++) { if (i && c.position() < 100 / 60. * 64 / FS) { n++; again += c.start(0); } c.render(l.data(), r.data(), 64); o.insert(o.end(), l.begin(), l.end()); }
		CHECK(n > 3 && again == 0, "%s: %d of %d started again", N[m], again, n); CHECK(maxStep(o, 500, o.size()) < 900, "%s: step %d", N[m], maxStep(o, 500, o.size())); }
}
int main() {
	RUN(tones_is_clean); RUN(only_two_tones); RUN(same_place_goes_on);
	RUN(hits_stay_on_the_beat); RUN(pitch_is_right); RUN(no_clicks); RUN(tones_keeps_the_level); RUN(stereo_stays_stereo); RUN(slow_tones_repeats_no_attack); RUN(slow_tones_does_not_tremble); RUN(beats_hears_early_hits_once);
	RUN(follows_tempo_and_sync); RUN(guess); RUN(odd_input_does_no_harm);
	printf(failures ? "%d FAILURES\n" : "ALL PASS\n", failures); return failures != 0;
}
