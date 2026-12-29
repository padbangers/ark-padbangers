// Listening demos of the LOOP device: render_loop loop.wav bpm out_prefix
// The loop at its own tempo, then slower, a little faster, much faster, then a tempo ride (5 semitones up in BEATS
// and TONES at the end). A soft click marks the quarters of the sequencer.
#include "../../lib/Audio/loop_core.h"
#include "analysis.h"
#include <cstdio>
#include <cstring>
#include <string>
int main(int argc, char **argv) {
	if (argc < 4) return 1;
	FILE *f = fopen(argv[1], "rb"); if (!f) return 1;
	uint8_t h[44]; if (fread(h, 1, 44, f) != 44 || memcmp(h + 36, "data", 4)) return 2;
	uint32_t bytes; memcpy(&bytes, h + 40, 4); const int ch = h[22]; Buf s(bytes / 2); if (fread(s.data(), 2, s.size(), f) != s.size()) return 3; fclose(f);
	const float own = atof(argv[2]); const uint32_t frames = s.size() / ch;
	const char *const names[3] = {"REPITCH", "BEATS", "TONES"};
	for (int m = 0; m < 3; m++) {
		uint32_t hits[LoopCore::HITS]; const uint8_t n_hits = LoopCore::findHits(s.data(), frames, ch, hits);
		LoopCore c; c.openTones(); c.source(s.data(), frames, ch, LoopCore::guessBeats(frames, own), hits, n_hits); c.mode(m); c.tempo(own); c.start(0);
		Buf out; double song = 0; int16_t l[64], r[64];
		auto run = [&](double beats, auto tempo, float semis) {
			c.pitch(std::pow(2.f, semis / 12)); const double end = std::round(song) + beats; const double from = song; double click = 9;
			while (song < end) {
				const float bpm = tempo((song - from) / beats); c.tempo(bpm); c.sync(std::fmod(song, 8)); c.render(l, r, 64);
				for (int i = 0; i < 64; i++) {
					const double before = song; song += bpm / 60 / FS; if (std::floor(song) != std::floor(before) || before == 0) click = 0;
					const double k = click < 0.03 ? 2600 * std::exp(-click * 160) * std::sin(2 * M_PI * 2200 * click) : 0; click += 1 / FS;
					for (int16_t v : {l[i], r[i]}) out.push_back(std::clamp(v * 0.8 + k, -32767., 32767.));
				}
			}
		};
		run(8, [&](float) { return own; }, 0); run(8, [&](float) { return own * 0.8f; }, 0); run(8, [&](float) { return own * 1.1f; }, 0); run(8, [&](float) { return own * 1.35f; }, 0);
		run(16, [&](float t) { return own * (1.35f - 0.6f * t); }, 0); if (m) run(8, [&](float) { return own; }, 5);
		const uint32_t rate = 44118, n = out.size() * 2, riff = n + 36, br = rate * 4, sixteen = 16; const uint16_t one = 1, two = 2, four = 4;
		const std::string path = std::string(argv[3]) + "-" + names[m] + ".wav"; f = fopen(path.c_str(), "wb"); if (!f) return 4;
		fwrite("RIFF", 1, 4, f); fwrite(&riff, 4, 1, f); fwrite("WAVEfmt ", 1, 8, f); fwrite(&sixteen, 4, 1, f); fwrite(&one, 2, 1, f); fwrite(&two, 2, 1, f); fwrite(&rate, 4, 1, f); fwrite(&br, 4, 1, f); fwrite(&four, 2, 1, f); fwrite(&sixteen, 2, 1, f);
		fwrite("data", 1, 4, f); fwrite(&n, 4, 1, f); fwrite(out.data(), 2, out.size(), f); fclose(f);
		printf("%s %.1f s peak %d\n", path.c_str(), out.size() / 2 / FS, peak(out));
	}
}
