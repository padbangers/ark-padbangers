/* See effect_loopenv.h */

#include "effect_loopenv.h"

FLASHMEM void AudioEffectLoopEnvelope::update(void)
{
	audio_block_t *in = receiveReadOnly(0);
	if (!core.active()) {
		if (in) release(in);
		return;
	}
	float gain[AUDIO_BLOCK_SAMPLES];
	core.render(gain, AUDIO_BLOCK_SAMPLES);   // it runs even without an input
	if (!in) return;
	audio_block_t *out = allocate();
	if (out) {
		for (uint32_t i = 0; i < AUDIO_BLOCK_SAMPLES; i++) out->data[i] = (int32_t)(in->data[i] * gain[i]);
		transmit(out);
		release(out);
	}
	release(in);
}
