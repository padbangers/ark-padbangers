// GENSEQ: the sequencers of gen_core
#include "../../lib/Audio/gen_core.h"
#include <cstdio>
#include <vector>
#include <set>
#include <cmath>
static int failures = 0;
#define CHECK(c, ...) do { if (!(c)) { failures++; printf("FAIL %s:%d ", __func__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)
#define RUN(f) do { const int b = failures; f(); if (b == failures) printf("ok   %s\n", #f); } while (0)
typedef GenCore::Params P;
static const uint16_t MAJOR = 0b101010110101;
static P par() { P p = {}; p.mode = GenCore::STEP; p.pattern = 5; p.density = 16; p.length = 16; p.speed = 4; p.range = 24; p.gate = 50; p.scale = MAJOR; return p; }
struct Gen : GenCore { uint32_t at = 0; uint8_t tic(const P &p) { return GenCore::tic(p, at++); } void restart() { at = 0; } };
struct Hit { int at, note; bool operator==(const Hit &o) const { return at == o.at && note == o.note; } };
static std::vector<Hit> play(Gen &g, const P &p, int tics) {
	std::vector<Hit> v; bool on = false;
	for (int i = 0; i < tics; i++) {
		const uint8_t w = g.tic(p);
		if (w & GenCore::OFF) { CHECK(on, "off without note"); on = false; }
		if (w & GenCore::ON) { CHECK(!on, "note over note"); on = true; v.push_back({i, g.note()}); }
	}
	return v;
}
static void in_time() {
	const int t[8] = {48, 24, 12, 8, 6, 4, 3, 2};
	for (int m = 0; m < 2; m++) for (int s = 0; s < 8; s++) { Gen g; P p = par(); p.mode = m; p.speed = s; const auto v = play(g, p, 960);
		CHECK((int)v.size() == 960 / t[s], "%d %d", s, (int)v.size()); for (size_t i = 0; i < v.size(); i++) CHECK(v[i].at == (int)i * t[s], "%d", v[i].at); }
}
static void step_loops_and_density() {
	for (int k = 0; k < 128; k++) { Gen g; P p = par(); p.pattern = k; auto all = play(g, p, 192); for (int i = 0; i < 16; i++) CHECK(all[i].note == all[i + 16].note, "loop");
		std::set<int> before; for (int d = 0; d <= 16; d++) { Gen h; p.density = d; std::set<int> now; for (auto &x : play(h, p, 96)) { now.insert(x.at); CHECK(x.note == all[x.at / 6].note, "note moved"); }
			CHECK((int)now.size() == d, "density %d gives %d", d, (int)now.size()); for (int b : before) CHECK(now.count(b), "step moved"); before = now; } }
	std::set<std::vector<int>> s; for (int k = 0; k < 128; k++) { Gen g; P p = par(); p.pattern = k; std::vector<int> v; for (auto &x : play(g, p, 96)) v.push_back(x.note); s.insert(v); }
	CHECK(s.size() == 128, "%d different patterns", (int)s.size());
}
static void random_keeps_place() {
	Gen g, h; P p = par(), q = p; q.chance = 100; play(g, p, 960); play(h, q, 960); q.chance = 0; CHECK(play(g, p, 960) == play(h, q, 960), "not back in time");
}
static void scales() {
	for (int m = 0; m < 2; m++) for (int sc = 1; sc < 4096; sc += 7) for (int root = 0; root < 12; root += 5) { Gen g; P p = par(); p.mode = m; p.scale = sc; p.root = root; p.chance = 64; p.pattern = sc & 127; p.range = 36;
		for (int o = -3; o <= 3; o += 3) { p.octave = o; for (auto &x : play(g, p, 192)) CHECK(x.note >= 0 && x.note < 128 && (sc >> (x.note % 12) & 1), "note %d not in %x", x.note, sc); } }
	CHECK(GenCore::snap(1, 0b100000000101, 0) == 0 && GenCore::snap(-1, MAJOR, 0) == -1 && GenCore::snap(6, MAJOR, 0) == 5 && GenCore::snap(6, 0, 0) == 6, "snap");
	CHECK(GenCore::degreeToSemis(7, MAJOR, 0) == 12 && GenCore::degreeToSemis(-1, MAJOR, 0) == -1 && GenCore::degreeToSemis(2, MAJOR << 2 & 0xFFF | MAJOR >> 10, 2) == 4, "degree");
}
static void turing_lock() {
	for (int k = 0; k < 128; k++) for (int len = 1; len <= 8; len++) {
		Gen g; P p = par(); p.mode = GenCore::TURING; p.pattern = k; p.length = len; p.chance = 127; p.scale = 0; p.range = 36;
		play(g, p, 6 * 16); auto a = play(g, p, 6 * len), b = play(g, p, 6 * len); CHECK(a == b, "locked, length %d", len);
		p.chance = 0; play(g, p, 6 * 32); a = play(g, p, 12 * len); b = play(g, p, 12 * len); CHECK(a == b, "double, length %d", len);
		auto c = play(g, p, 6 * len); bool same = true; for (int i = 0; i < len; i++) same = same && c[i].note == b[len + i].note; CHECK(!same, "not double, length %d", len);
	}
	Gen g; P p = par(); p.mode = GenCore::TURING; p.length = 8; p.chance = 64; p.scale = 0; std::set<int> s; for (auto &x : play(g, p, 6000)) s.insert(x.note); CHECK(s.size() > 20, "random: %d", (int)s.size());
	CHECK(GenCore::flipChance(1) == 0 && GenCore::flipChance(0) == 1 && std::fabs(GenCore::flipChance(.5f) - .5f) < 1e-6, "flip");
}
static void restart_is_the_same() {
	for (int m = 0; m < 2; m++) { Gen g; P p = par(); p.mode = m; p.chance = m ? 127 : 0; auto a = play(g, p, 101); g.restart(); g.silent(); auto b = play(g, p, 101); CHECK(a == b, "mode %d", m); }
}
static void gates() {
	for (int gate : {1, 50, 100}) { Gen g; P p = par(); p.gate = gate; p.speed = 1; int on = 0; bool now = false; for (int i = 0; i < 240; i++) { const uint8_t w = g.tic(p); if (w & 1) now = false; if (w & 2) now = true; on += now; }
		CHECK(on == (gate == 1 ? 10 : gate == 50 ? 120 : 240), "gate %d: %d", gate, on); }
	Gen g; P p = par(); std::vector<Hit> v; for (int i = 0; i < 400; i++) { p.speed = i % 8; p.gate = 100; p.length = 1 + i % 16; p.mode = i / 50 % 2; auto x = play(g, p, 0); (void)x; g.tic(p); }
}
int main() {
	RUN(in_time); RUN(step_loops_and_density); RUN(random_keeps_place); RUN(scales); RUN(turing_lock); RUN(restart_is_the_same); RUN(gates);
	printf(failures ? "%d FAILED\n" : "ALL PASS\n", failures); return failures != 0;
}
