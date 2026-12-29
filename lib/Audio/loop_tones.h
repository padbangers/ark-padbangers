/* Phase vocoder for TONES of the LOOP device: the loop at another tempo with its pitch as it was.
 * 4096 points, a frame every 1024 samples, left and right in one complex FFT. Every frame is compared with
 * the loop one hop earlier, and the partials around each peak keep their phases together; an attack takes
 * the phases of the loop. The work of a frame is spread evenly over the 16 blocks of a hop:
 * reading the loop is the slow part (PSRAM), and it takes longer the higher the pitch.
 * Plain C++, no Arduino.
 */

#ifndef loop_tones_h_
#define loop_tones_h_

#include <stdint.h>

class LoopTones
{
public:
	static constexpr uint32_t N = 4096, HOP = 1024, BLOCK = 64;
	static constexpr uint32_t RING = N + HOP;
	static constexpr uint32_t DELAY = N;       // samples from begin() until it sounds
	static constexpr uint8_t VOICES = 2;       // at once, in the whole project: 86 KB each, and 16 KB for all

	~LoopTones() { close(); }
	bool open();                               // takes the memory; false: there is none, or too many are open
	void close();
	bool isOpen() const { return x != nullptr; }
	void begin() { at = 0; frames = 0; }
	bool ready() const { return frames >= 4; }
	// song: where the loop is at the start of this block, move: frames of the loop per sample.
	// left and right are only written when ready
	void block(const int16_t *src, uint32_t length, uint8_t stride, double song, float move, float rate, float *left, float *right);

	struct Bin { float re, im; };

private:
	void step(uint32_t s);
	uint32_t cost(uint32_t s) const { return s < 8 || (s >= 44 && s < 52) ? heavy : 1; }   // of a step
	void load(double first, uint32_t from);
	void pass(uint32_t size, uint32_t from, bool inverse);
	void small(uint32_t from, bool inverse);
	void keep(uint32_t from);
	void change(uint32_t from);
	void peaks(uint32_t from);
	void turn(uint32_t to);
	void add(uint32_t from);
	inline Bin sum(uint32_t k) const;

	Bin *x = nullptr;         // the FFT, in place: its spectrum is in digit reversed order
	Bin *past = nullptr;      // left + right, one hop earlier in the loop
	Bin *out = nullptr;       // left + right, as the last frame left it
	int16_t *ring = nullptr;
	const int16_t *data = nullptr;
	uint32_t len = 0, at = 0, frames = 0, done = 0, spent = 0, heavy = 1, play = 0, write = 0;
	double center = 0.0;
	float ratio = 1.0f;
	uint8_t step_ch = 1, guard = 0;
	bool attack = false;
	float up = 0.0f, all = 1.0f;
	// the search for peaks
	float m[5] = {}, low = 0.0f;
	uint32_t peak = 0, low_at = 0, turned = 0;
};

#endif
