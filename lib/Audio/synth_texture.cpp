/* Texture noise generator: see synth_texture.h */

#include <Arduino.h>
#include "synth_texture.h"

static_assert(AUDIO_BLOCK_SAMPLES % TextureCore::BLOCK == 0, "TextureCore works in blocks of 64 samples");

void AudioSynthTexture::update(void)
{
	if (!amp_env || amp_env->isSilent()) {
		quiet = true;
		return;
	}
	audio_block_t *block = allocate();
	if (!block) return;
	if (quiet) {   // from silence: the same start every time, but for the noise
		quiet = false;
		core.reset();
		level_now = level;
	}
	core.render(block->data, AUDIO_BLOCK_SAMPLES);
	// a new velocity while it sounds goes in over the block (a step clicks)
	int32_t g = level_now * 65536.0f;
	const int32_t target = level * 65536.0f;
	const int32_t step = (target - g) / (int32_t)AUDIO_BLOCK_SAMPLES;
	level_now = level;
	for (uint32_t i = 0; i < AUDIO_BLOCK_SAMPLES; i++) {
		g += step;
		block->data[i] = (block->data[i] * (g >> 1)) >> 15;   // up to 32767 * 32768: fits
	}
	transmit(block);
	release(block);
}
