/* Loop player in time with the song: see synth_loop.h */

#include <Arduino.h>
#include "synth_loop.h"

static_assert(AUDIO_BLOCK_SAMPLES % LoopCore::BLOCK == 0, "LoopCore works in blocks of 64 samples");

static constexpr float SILENT = 0.0003f;     // -70 dB
static constexpr uint8_t TAIL = 3;           // blocks

FLASHMEM void AudioSynthLoop::source(const int16_t *data, uint32_t frames, uint8_t channels, float beats, const uint32_t *hits, uint8_t count)
{
	__disable_irq();
	core.source(data, frames, channels, beats, hits, count);
	__enable_irq();
}

FLASHMEM void AudioSynthLoop::setBeats(float beats)
{
	__disable_irq();
	core.setBeats(beats);
	__enable_irq();
}

FLASHMEM void AudioSynthLoop::filter(float hz, float q, bool open)
{
	hz_ = hz < 18000.0f ? hz : 18000.0f;
	k = 1.0f / q;
	filtering = !open;
}

// per block, to -60 dB in this time
FLASHMEM static float fallIn(float ms)
{
	return expf(-6.9f * AUDIO_BLOCK_SAMPLES / ((ms > 1.0f ? ms : 1.0f) * (AUDIO_SAMPLE_RATE_EXACT / 1000.0f)));
}

FLASHMEM void AudioSynthLoop::decay(float ms)
{
	fall_note = ms > 0.0f ? fallIn(ms) : 1.0f;
}

FLASHMEM bool AudioSynthLoop::noteOn(float beat, float amplitude)
{
	__disable_irq();
	const bool anew = core.start(beat);
	if (anew) {
		tail[0] = on ? last[0] : 0.0f;
		tail[1] = on ? last[1] : 0.0f;
		tail_left = on ? TAIL : 0;
		gain = beat > 0.0f ? 0.0f : amplitude;   // from the middle of the loop it fades in: there may be a step
		s1[0] = s1[1] = s2[0] = s2[1] = 0.0f;
	}
	level = amplitude;
	env = 1.0f;
	fall = fall_note;
	on = core.isPlaying();
	__enable_irq();
	return anew;
}

FLASHMEM void AudioSynthLoop::fadeOut(float ms)
{
	const float f = fallIn(ms);
	if (f < fall) fall = f;
}

FLASHMEM void AudioSynthLoop::stop()
{
	__disable_irq();
	core.stop();
	on = false;
	__enable_irq();
}

FLASHMEM void AudioSynthLoop::sync(float beat)
{
	__disable_irq();
	core.sync(beat);
	__enable_irq();
}

FLASHMEM bool AudioSynthLoop::openTones()
{
	return core.openTones();                 // it gives the memory to update() at the very end
}

FLASHMEM void AudioSynthLoop::closeTones()
{
	__disable_irq();
	core.closeTones();
	__enable_irq();
}

void AudioSynthLoop::update(void)
{
	if (on && after && after->isSilent()) { core.stop(); on = false; }
	for (unsigned int i = 0; i < num_inputs; i++) {
		audio_block_t *in = receiveReadOnly(i);
		if (!in) continue;
		if (!on) transmit(in, i);
		release(in);
	}
	if (!on) return;
	audio_block_t *block[2];
	block[0] = allocate();
	if (!block[0]) return;
	block[1] = allocate();
	if (!block[1]) { release(block[0]); return; }
	core.render(block[0]->data, block[1]->data, AUDIO_BLOCK_SAMPLES);

	// low pass, state variable (trapezoidal): it can move fast without a click
	const float w = hz_ * (3.14159265f / AUDIO_SAMPLE_RATE_EXACT);
	const float g = tanf(w), a1 = 1.0f / (1.0f + g * (g + k)), a2 = g * a1, a3 = g * a2;
	const float to = env * level, step = (to - gain) * (1.0f / AUDIO_BLOCK_SAMPLES);
	for (int c = 0; c < 2; c++) {
		int16_t *p = block[c]->data;
		float x1 = s1[c], x2 = s2[c], a = gain, y = 0.0f;
		float t = tail_left ? tail[c] : 0.0f;
		const float t_step = tail_left ? t / (float)(tail_left * AUDIO_BLOCK_SAMPLES) : 0.0f;
		for (uint32_t i = 0; i < AUDIO_BLOCK_SAMPLES; i++) {
			const float x = p[i];
			const float v3 = x - x2, v1 = a1 * x1 + a2 * v3, v2 = x2 + a2 * x1 + a3 * v3;
			x1 = 2.0f * v1 - x1;
			x2 = 2.0f * v2 - x2;
			a += step;
			y = (filtering ? v2 : x) * a + t;
			t -= t_step;
			p[i] = y > 32767.0f ? 32767 : (y < -32767.0f ? -32767 : (int16_t)y);
		}
		s1[c] = x1; s2[c] = x2; tail[c] = t; last[c] = y;
	}
	gain = to;
	if (tail_left) tail_left--;
	env *= fall;
	transmit(block[0], 0);
	transmit(block[1], 1);
	release(block[0]);
	release(block[1]);
	if (env < SILENT) {
		core.stop();
		on = false;
	}
}
