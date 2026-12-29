// Listening demos of the TEXTURE device: one WAV per mode, with the values of the Ark's encoders (0..127).
// 0-5 s X from end to end, 5-10 s Y, 10-15 s CUTOFF with some resonance, 15-18 s LP.BP.HP,
// then four bars of steps at 132 BPM, the last two with X and Y locked per step.
// The envelope is a plain exponential, close to the Ark's but not the same object.
#include "../../lib/Audio/texture_core.h"
#include "analysis.h"
#include <cstdio>
#include <string>

struct Knobs { float x = 64, y = 50, cutoff = 127, res = 0, morph = 0; };

struct Voice {
	TextureCore core{12345};
	Buf out;
	double env = 0;
	void set(const Knobs &k) {
		core.xy(k.x / 127, k.y / 127);
		core.filter(20 * std::pow(500.0f, k.cutoff / 127) * 1.7f, 0.7f + 4.3f * k.res / 127, k.morph / 126);
	}
	// blocks of 64 samples; decay: seconds to fall to 5 %, 0 = hold
	void block(double decay, bool attack) {
		int16_t b[64];
		core.render(b, 64);
		for (int16_t v : b) {
			if (attack && env < 1) env = std::min(1.0, env + 1 / (0.002 * FS));
			else if (decay > 0) env *= std::exp(-3 / (decay * FS));
			out.push_back(int16_t(v * env));
		}
	}
	void silence(double s) { for (int i = 0; i < 88 && !out.empty(); i++) out[out.size() - 1 - i] = int16_t(out[out.size() - 1 - i] * i / 88); out.insert(out.end(), size_t(s * FS), 0); env = 0; core.reset(); }
};

static void wav(const std::string &path, const Buf &b) {
	FILE *f = fopen(path.c_str(), "wb");
	if (!f) { perror(path.c_str()); exit(1); }
	const uint32_t rate = 44118, bytes = b.size() * 2, riff = 36 + bytes, sixteen = 16, br = rate * 2;
	const uint16_t one = 1, two = 2, bits = 16;
	fwrite("RIFF", 1, 4, f); fwrite(&riff, 4, 1, f); fwrite("WAVEfmt ", 1, 8, f); fwrite(&sixteen, 4, 1, f);
	fwrite(&one, 2, 1, f); fwrite(&one, 2, 1, f); fwrite(&rate, 4, 1, f); fwrite(&br, 4, 1, f); fwrite(&two, 2, 1, f); fwrite(&bits, 2, 1, f);
	fwrite("data", 1, 4, f); fwrite(&bytes, 4, 1, f); fwrite(b.data(), 2, b.size(), f);
	fclose(f);
}

int main(int argc, char **argv) {
	if (argc < 2) return 1;
	const char *const names[8] = {"1-DUST", "2-SH", "3-GATE", "4-RESO", "5-RADIO", "6-RING", "7-CLUSTER", "8-WALK"};
	const char pattern[] = "x..x..x.x.x..xx.";
	const float lockX[16] = {30, 0, 0, 90, 0, 0, 50, 0, 110, 0, 20, 0, 0, 75, 100, 0};
	const float lockY[16] = {20, 0, 0, 60, 0, 0, 110, 0, 40, 0, 90, 0, 0, 10, 70, 0};
	for (int m = 0; m < 8; m++) {
		Voice v;
		v.core.mode(m);
		auto sweep = [&](double seconds, auto change) {
			const int n = seconds * FS / 64;
			for (int i = 0; i < n; i++) { Knobs k; change(k, float(i) / n); v.set(k); v.block(0, true); }
			v.silence(0.25);
		};
		sweep(4.75, [](Knobs &k, float t) { k.x = std::round(127 * t); });
		sweep(4.75, [](Knobs &k, float t) { k.y = std::round(127 * t); });
		sweep(4.75, [](Knobs &k, float t) { k.res = 75; k.cutoff = std::round(127 * (t < 0.5f ? 1 - 1.6f * t : 0.2f + 1.6f * (t - 0.5f))); });
		sweep(2.75, [](Knobs &k, float t) { k.cutoff = 85; k.res = 40; k.morph = std::round(126 * t); });
		const int step = std::lround(60.0 / 132 / 4 * FS / 64);
		for (int s = 0; s < 64; s++) {
			const int i = s & 15;
			const bool hit = pattern[i] == 'x';
			if (hit) {
				Knobs k;
				if (s >= 32) { k.x = lockX[i]; k.y = lockY[i]; }
				if (v.env < 0.001) { v.env = 0; v.core.reset(); }
				v.set(k);
			}
			const double decay = s >= 32 && (i == 8 || i == 3) ? 0.35 : 0.14;
			for (int b = 0; b < step; b++) v.block(decay, hit && b < 2);
		}
		v.silence(0.2);
		wav(std::string(argv[1]) + "/TEXTURE-" + names[m] + ".wav", v.out);
		printf("%s: %.1f s, peak %d\n", names[m], v.out.size() / FS, peak(v.out));
	}
}
