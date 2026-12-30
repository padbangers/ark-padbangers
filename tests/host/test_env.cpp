// Tests of the envelope of the ENVELOPE device (LOOP and CONT), on a computer
#include "../../lib/Audio/env_core.h"
#include <cmath>
#include <cstdio>
#include <vector>
static int failures = 0;
#define CHECK(ok, ...) do { if (!(ok)) { failures++; printf("  FAIL line %d: %s | ", __LINE__, #ok); printf(__VA_ARGS__); printf("\n"); } } while (0)
#define RUN(name) do { const int before = failures; name(); printf("%s %s\n", failures == before ? "ok  " : "FAIL", #name); } while (0)
static constexpr double FS = 44117.647;
typedef std::vector<float> Buf;
static EnvCore make(float a, float d, float s, float r, float curve = 0, float del = 0.18f) {
	EnvCore e; e.attack(a); e.decay(d); e.sustain(s); e.release(r); e.curve(curve); e.delay(del); return e;
}
static void run(EnvCore &e, Buf &b, double ms) {
	for (int n = std::lround(ms * FS / 64000); n > 0; n--) { float g[64]; e.render(g, 64); b.insert(b.end(), g, g + 64); }
}
static float at(const Buf &b, double ms) { return b[size_t(ms * FS / 1000)]; }
static std::vector<double> peaks(const Buf &b) {
	std::vector<double> p; for (size_t i = 1; i + 1 < b.size(); i++) if (b[i] > 0.9f && b[i] >= b[i - 1] && b[i] > b[i + 1]) p.push_back(i / FS * 1000);
	return p;
}
static float step(const Buf &b, size_t from = 1) { float m = 0; for (size_t i = from; i < b.size(); i++) m = std::fmax(m, std::fabs(b[i] - b[i - 1])); return m; }
static void adsr_shape() {
	for (float c : {0.f, 1.f}) {
		EnvCore e = make(100, 200, 0.4f, 300, c); Buf b; e.noteOn(); run(e, b, 500); e.noteOff(); run(e, b, 400);
		const double off = std::lround(500 * FS / 64000) * 64000 / FS;
		const float half = c ? float((1 - std::exp(-1.5)) / (1 - std::exp(-3.0))) : 0.5f;
		CHECK(std::fabs(at(b, 50) - half) < 0.005f, "attack %f", at(b, 50));
		CHECK(std::fabs(at(b, 100) - 1) < 0.01f, "peak %f", at(b, 100));
		CHECK(std::fabs(at(b, 200) - (1 - 0.6f * half)) < 0.005f, "decay %f", at(b, 200));
		CHECK(std::fabs(at(b, 400) - 0.4f) < 0.001f, "sustain %f", at(b, 400));
		CHECK(std::fabs(at(b, off + 150) - 0.4f * (1 - half)) < 0.005f, "release %f", at(b, off + 150));
		CHECK(!e.active() && b.back() == 0, "still on");
	}
}
static void loop_keeps_time() {
	for (float c : {0.f, 0.5f, 1.f}) for (float a : {1.f, 7.3f, 100.f}) for (float d : {5.f, 33.3f, 250.f}) {
		EnvCore e = make(a, d, 0.2f, 50, c); e.mode(EnvCore::GATE); Buf b; e.noteOn(); run(e, b, 20000);
		const auto p = peaks(b); const double period = (p.back() - p.front()) / (p.size() - 1);
		CHECK(std::fabs(period / (a + d) - 1) < 1e-4, "a %.1f d %.1f c %.1f: %f ms", a, d, c, period);
		float lo = 1; for (size_t i = size_t((a + d) * FS / 1000); i < b.size(); i++) lo = std::fmin(lo, b[i]);
		CHECK(std::fabs(lo - 0.2f) < 0.03f, "lowest %f", lo);
	}
}
static void gate_and_free() {
	for (int m : {EnvCore::GATE, EnvCore::FREE}) {
		EnvCore e = make(20, 30, 0, 100, 1); e.mode(m); Buf b; e.noteOn(); run(e, b, 300); e.noteOff(); run(e, b, 1000);
		CHECK(e.active() == (m == EnvCore::FREE), "mode %d after the note", m);
		CHECK(peaks(b).size() == (m == EnvCore::FREE ? 26u : 6u), "mode %d: %zu peaks", m, peaks(b).size());
		e.stop(); run(e, b, 150); CHECK(!e.active() && b.back() == 0, "mode %d: stop", m);
	}
}
static void mode_changes() {
	EnvCore e = make(10, 10, 0.5f, 20); Buf b;
	e.noteOn(); run(e, b, 100); CHECK(e.getState() == EnvCore::SUSTAIN, "%d", e.getState());
	e.mode(EnvCore::GATE); run(e, b, 100); CHECK(peaks(b).size() == 6 || peaks(b).size() == 5, "%zu", peaks(b).size());
	e.mode(EnvCore::OFF); run(e, b, 100); CHECK(e.getState() == EnvCore::SUSTAIN, "off while held %d", e.getState());
	e.mode(EnvCore::FREE); e.noteOff(); run(e, b, 100); CHECK(e.active(), "free");
	e.mode(EnvCore::GATE); run(e, b, 100); CHECK(!e.active(), "free to gate, no note");
	e.mode(200); e.noteOn(); run(e, b, 100); CHECK(e.getState() == EnvCore::SUSTAIN, "an unknown mode is OFF");
	CHECK(step(b) < 0.02f, "jump %f", step(b));
}
static void delay_counts_once() {
	EnvCore e = make(10, 10, 0, 20, 0, 100); e.mode(EnvCore::FREE); Buf b; e.noteOn(); run(e, b, 1000);
	CHECK(at(b, 98) == 0 && at(b, 105) > 0.4f, "%f %f", at(b, 98), at(b, 105));
	CHECK(peaks(b).size() >= 44, "%zu", peaks(b).size());
}
static void retrigger_and_handover() {
	EnvCore e = make(50, 50, 0.6f, 100); Buf b(1, 0.6f);
	e.noteOn(0.6f); run(e, b, 150); e.noteOn(); run(e, b, 30); e.noteOn(); e.noteOff(); run(e, b, 300);
	CHECK(step(b) < 0.006f, "jump %f", step(b)); CHECK(!e.active(), "a note shorter than the fade stays on");
}
static void modulation_has_no_jumps() {
	EnvCore e = make(200, 200, 0.5f, 100); e.mode(EnvCore::FREE); e.noteOn(); Buf b;
	for (int i = 0; i < 20000; i++) {   // everything moves, in steps of 1 / 127 as CONT sends it
		auto lfo = [&](double hz) { return std::floor((0.5 + 0.5 * std::sin(i * 64 / FS * hz * 6.2832)) * 127) / 127; };
		e.attack(30 + 300 * lfo(3)); e.decay(30 + 300 * lfo(2.3)); e.sustain(lfo(1.7)); e.curve(lfo(0.9));
		float g[64]; e.render(g, 64); b.insert(b.end(), g, g + 64);
	}
	float lo = 1, hi = 0; for (float v : b) { lo = std::fmin(lo, v); hi = std::fmax(hi, v); }
	CHECK(lo >= 0 && hi <= 1.0001f, "%f %f", lo, hi); CHECK(step(b) < 0.006f, "jump %f", step(b));
}
static void extremes() {
	for (float a : {0.18f, 20000.f}) for (float d : {0.18f, 20000.f}) for (float s : {0.f, 1.f}) for (float c : {0.f, 1.f}) for (int m = 0; m < 3; m++) {
		EnvCore e = make(a, d, s, 0.18f, c, 0.18f); e.mode(m); Buf b; e.noteOn(); run(e, b, 500); e.stop(); run(e, b, 20);
		bool ok = true; for (float v : b) ok = ok && v >= -0.0001f && v <= 1.0001f;
		CHECK(ok, "a %f d %f s %f", a, d, s); CHECK(!e.active(), "a %f d %f s %f m %d", a, d, s, m);
	}
}
int main() {
	RUN(adsr_shape); RUN(loop_keeps_time); RUN(gate_and_free); RUN(mode_changes); RUN(delay_counts_once);
	RUN(retrigger_and_handover); RUN(modulation_has_no_jumps); RUN(extremes);
	printf(failures ? "%d FAILED\n" : "ALL PASS\n", failures); return failures != 0;
}
