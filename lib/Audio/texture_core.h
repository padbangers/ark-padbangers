/* Texture noise generator for the Ark's TEXTURE device: eight noise sources, one at a time, into a
 * multimode filter (low, band and high pass, morphing).
 * Plain C++, no Arduino: it also builds on a computer, for the tests in tests/host. The audio
 * object around it is AudioSynthTexture (synth_texture.h).
 * The setters only store values: everything is worked out at the start of the next block.
 */

#ifndef texture_core_h_
#define texture_core_h_

#include <stdint.h>

class TextureCore
{
public:
	enum Mode : uint8_t { DUST, SAMPLE_HOLD, GATE, RESO, RADIO, RING, CLUSTER, WALK };
	static constexpr uint8_t MODES = 8;
	static constexpr uint32_t BLOCK = 64;
	// a change of mode while sounding fades the old one out and the new one in, this many blocks each
	static constexpr uint8_t FADE_BLOCKS = 4;   // 5.8 ms

	// the seed makes every instance a different noise
	explicit TextureCore(uint32_t seed) : rng(seed ? seed : 0x9E3779B9u) { reset(); }

	void mode(uint8_t m) { mode_next = m < MODES ? m : MODES - 1; }
	void xy(float x, float y) { x_ = unit(x); y_ = unit(y); dirty = true; }
	// transposition, 1.0 = middle C
	void pitch(float ratio) { pitch_ = ratio; dirty = true; }
	// morph: 0 low pass, 0.5 band pass, 1 high pass
	void filter(float hz, float q, float morph);
	// from silence: phases, filter and fades start again (the noise goes on)
	void reset();
	// n: a multiple of BLOCK
	void render(int16_t *out, uint32_t n);

private:
	static float unit(float v) { return v > 0.0f ? (v < 1.0f ? v : 1.0f) : 0.0f; }   // NaN -> 0
	void prepare();
	void source(float *out);
	void block(int16_t *out);

	uint32_t rng;
	uint32_t phase[6];
	uint32_t mod_phase;        // CLUSTER: its modulator
	uint32_t inc[8];           // per mode, see prepare()
	float k[2];                // per mode
	float walk[4];             // WALK: where each voice is, 0..1
	float held;                // DUST and SAMPLE_HOLD: the value that sounds
	float low, band;           // RESO: state of its filter
	float dc;
	float z1, z2;              // state of the output filter
	float a1, a2, a3, damp;    // its coefficients at the last sample
	float gl, gb, gh;          // and its low, band and high pass gains
	float x_ = 0.5f, y_ = 0.3f, pitch_ = 1.0f;
	float hz_ = 17000.0f, q_ = 0.7f, morph_ = 0.0f;
	uint8_t mode_next = 0, mode_now = 0;
	int8_t fade;               // 0 none, 1.. blocks of fade out, ..-1 of fade in
	bool fresh;                // nothing has sounded since reset()
	bool dirty;
};

#endif
