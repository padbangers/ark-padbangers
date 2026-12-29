// Tests of the DSP of the TEXTURE device, on a computer: bash tests/host/run.sh
#include "../../lib/Audio/texture_core.h"
#include "analysis.h"
#include <cstdio>

static int failures = 0;
#define CHECK(ok, ...) do { if (!(ok)) { failures++; printf("  FAIL line %d: %s | ", __LINE__, #ok); printf(__VA_ARGS__); printf("\n"); } } while (0)
#define TEST(name) static void name()
#define RUN(name) do { const int before = failures; name(); printf("%s %s\n", failures == before ? "ok  " : "FAIL", #name); } while (0)

static Buf render_all(TextureCore &c, double seconds) {
	Buf b(size_t(seconds * FS / 64) * 64);
	c.render(b.data(), b.size());
	return b;
}
static Buf play(uint8_t mode, float x, float y, double seconds, float ratio = 1.0f, float hz = 17000.0f, float q = 0.7f, float morph = 0.0f, uint32_t seed = 1) {
	TextureCore c(seed);
	c.mode(mode); c.xy(x, y); c.pitch(ratio); c.filter(hz, q, morph);
	return render_all(c, seconds);
}

TEST(same_seed_repeats) {
	CHECK(play(0, 1, 0, 1) == play(0, 1, 0, 1), "same seed, different noise");
	CHECK(rms(play(0, 1, 0, 1)) > 1000, "silent");
}
TEST(different_seeds_differ) {
	const double r = correlation(play(0, 1, 0, 2), play(0, 1, 0, 2, 1, 17000, 0.7f, 0, 2));
	CHECK(std::fabs(r) < 0.1, "correlation %.3f", r);
	CHECK(rms(play(0, 1, 0, 1, 1, 17000, 0.7f, 0, 0)) > 1000, "seed 0 is silent");
}
TEST(filter_is_stable) {
	for (float hz : {0.0f, 20.0f, 34.0f, 10000.0f, 17000.0f, 90000.0f}) for (float q : {0.7f, 5.0f}) for (float m : {0.0f, 0.5f, 1.0f}) {
		const Buf b = play(0, 1, 0, 10, 1, hz, q, m);
		CHECK(clipped(b) < 0.001, "hz %.0f q %.1f morph %.1f: %.4f clipped", hz, q, m, clipped(b));
		const Buf tail(b.end() - 44096, b.end());
		CHECK(rms(tail) < 2.0 * rms(b) + 50, "hz %.0f q %.1f morph %.1f grows", hz, q, m);
	}
}
// cutoff jumps from end to end at full resonance, as a p-lock would do
TEST(filter_jumps_are_stable) {
	TextureCore c(1); c.mode(0); c.xy(1, 0);
	Buf all, b(256);
	for (int i = 0; i < 2000; i++) { c.filter(i & 1 ? 20.0f : 17000.0f, 5.0f, (i % 3) * 0.5f); c.render(b.data(), 256); all.insert(all.end(), b.begin(), b.end()); }
	CHECK(clipped(all) < 0.001, "%.4f clipped", clipped(all));
	c.filter(1000, 0.7f, 0);
	const Buf after = render_all(c, 1);
	const double r = rms(after), ref = rms(play(0, 1, 0, 1, 1, 1000));
	CHECK(r > ref * 0.5 && r < ref * 2, "after the jumps %.0f, normally %.0f", r, ref);
}
TEST(lowpass_darkens) {
	const double open = bandPower(play(0, 1, 0, 1), 5000, 9000, 101), closed = bandPower(play(0, 1, 0, 1, 1, 200), 5000, 9000, 101);
	CHECK(10 * std::log10(open / closed) > 20, "%.1f dB", 10 * std::log10(open / closed));
}
TEST(highpass_thins) {
	const double lp = bandPower(play(0, 1, 0, 1), 50, 200, 7), hp = bandPower(play(0, 1, 0, 1, 1, 2000, 0.7f, 1), 50, 200, 7);
	CHECK(10 * std::log10(lp / hp) > 20, "%.1f dB", 10 * std::log10(lp / hp));
}
TEST(dust_density) {
	const Buf b = play(0, 0, 0, 20);
	int n = 0; size_t last = 0;
	for (size_t i = 0; i < b.size(); i++) if (std::abs(b[i]) > 1000 && (n == 0 || i - last > 88)) { n++; last = i; }
	CHECK(n >= 50 && n <= 200, "%d impulses in 20 s", n);
}

static const char *const NAMES[8] = {"DUST", "S&H", "GATE", "RESO", "RADIO", "RING", "CLUSTER", "WALK"};

TEST(all_modes_sound) {
	Buf seen[8];
	for (uint8_t m = 0; m < 8; m++) for (float x : {0.0f, 0.5f, 1.0f}) for (float y : {0.0f, 0.5f, 1.0f}) {
		const Buf b = play(m, x, y, 3);
		CHECK(peak(b) > 300, "%s x %.1f y %.1f: peak %d", NAMES[m], x, y, peak(b));
		CHECK(clipped(b) < 0.001, "%s x %.1f y %.1f: %.4f clipped", NAMES[m], x, y, clipped(b));
		if (x == 0.5f && y == 0.5f) seen[m] = b;
	}
	for (int m = 1; m < 8; m++) CHECK(seen[m] != seen[0], "%s is DUST", NAMES[m]);
}
// X and Y have to do something, everywhere (but Y in DUST at full density: it is white noise)
TEST(x_and_y_matter) {
	for (uint8_t m = 0; m < 8; m++) for (float a : {0.1f, 0.4f, 0.7f}) for (float o : {0.0f, 0.5f, 1.0f}) {
		CHECK(play(m, a, o, 0.2) != play(m, a + 0.2f, o, 0.2), "%s X at %.1f", NAMES[m], a);
		CHECK((m == 0 && o == 1) || play(m, o, a, 0.2) != play(m, o, a + 0.2f, 0.2), "%s Y at %.1f", NAMES[m], a);
	}
}
TEST(extreme_pitch) {
	for (uint8_t m = 0; m < 8; m++) for (float ratio : {48.0f, 0.03f}) for (float x : {0.0f, 1.0f}) for (float y : {0.0f, 1.0f}) {
		const Buf b = play(m, x, y, 2, ratio);
		CHECK(clipped(b) < 0.001, "%s ratio %.2f: %.4f clipped", NAMES[m], ratio, clipped(b));
		CHECK(peak(b) > 100, "%s ratio %.2f x %.0f y %.0f: silent, peak %d", NAMES[m], ratio, x, y, peak(b));
	}
}
TEST(pitch_transposes) {
	const double one = strongest(play(6, 0.3f, 0, 1), 60, 1500), two = strongest(play(6, 0.3f, 0, 1, 2), 60, 3000);
	CHECK(std::fabs(two / one - 2) < 0.06, "%.1f Hz -> %.1f Hz", one, two);
}
TEST(mode_change_is_smooth) {
	for (uint8_t from = 0; from < 8; from++) for (uint8_t to : {uint8_t((from + 1) & 7), uint8_t((from + 4) & 7)}) {
		TextureCore c(1);
		c.xy(0.5f, 0.3f); c.filter(500, 0.7f, 0); c.mode(from);
		Buf b(44096);
		c.render(b.data(), 22016); c.mode(to); c.render(b.data() + 22016, 22080);
		const int before = maxStep(b, 0, 22016), at = maxStep(b, 22016, 22016 + 640), after = maxStep(b, 22016 + 640, 44096);
		CHECK(at <= 1.5 * std::max(before, after), "%s -> %s: %d, around it %d and %d", NAMES[from], NAMES[to], at, before, after);
	}
}
// a p-lock on MODE at every block, faster than the fade
TEST(mode_changes_faster_than_the_fade) {
	TextureCore c(1); c.xy(0.5f, 0.5f);
	Buf b(64 * 4000);
	for (int i = 0; i < 4000; i++) { c.mode((i * 5) & 7); c.render(b.data() + i * 64, 64); }
	CHECK(clipped(b) < 0.001 && peak(b) > 300, "peak %d", peak(b));
	c.mode(200);   // out of range: the last one
	render_all(c, 0.1);
	CHECK(peak(render_all(c, 0.5)) > 300, "silent after an invalid mode");
}
TEST(bad_values_do_no_harm) {
	TextureCore c(1);
	for (uint8_t m = 0; m < 8; m++) {
		c.mode(m); c.xy(NAN, -5); c.pitch(0); c.filter(NAN, NAN, NAN); render_all(c, 0.1);
		c.xy(1e9f, 1e9f); c.pitch(1e9f); c.filter(1e9f, 1e9f, 1e9f); render_all(c, 0.1);
	}
	c.mode(6); c.xy(0.5f, 0.3f); c.pitch(1); c.filter(17000, 0.7f, 0); render_all(c, 0.5);
	CHECK(rms(render_all(c, 1)) > 300, "never came back");
}
// DUST apart: single clicks have no level to speak of
TEST(modes_are_level) {
	double lo = 1e9, hi = 0;
	for (uint8_t m = 1; m < 8; m++) { const double r = rms(play(m, 0.5f, 0.5f, 3)); lo = std::min(lo, r); hi = std::max(hi, r); }
	CHECK(20 * std::log10(hi / lo) < 3, "%.1f dB apart", 20 * std::log10(hi / lo));
	for (uint8_t m = 1; m < 8; m++) for (float x : {0.0f, 1.0f}) for (float y : {0.0f, 1.0f}) {
		const double d = 20 * std::log10(rms(play(m, x, y, 3)) / hi);
		CHECK(d > -10 && d < 4, "%s x %.0f y %.0f: %.1f dB", NAMES[m], x, y, d);
	}
}
TEST(core_is_small) { CHECK(sizeof(TextureCore) < 400, "%zu bytes", sizeof(TextureCore)); }

int main() {
	RUN(same_seed_repeats);
	RUN(different_seeds_differ);
	RUN(filter_is_stable);
	RUN(filter_jumps_are_stable);
	RUN(lowpass_darkens);
	RUN(highpass_thins);
	RUN(dust_density);
	RUN(all_modes_sound);
	RUN(x_and_y_matter);
	RUN(extreme_pitch);
	RUN(pitch_transposes);
	RUN(mode_change_is_smooth);
	RUN(mode_changes_faster_than_the_fade);
	RUN(bad_values_do_no_harm);
	RUN(modes_are_level);
	RUN(core_is_small);
	printf(failures ? "%d FAILURES\n" : "ALL PASS\n", failures);
	return failures != 0;
}
