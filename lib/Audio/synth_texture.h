/* Texture noise generator, for the Ark's TEXTURE device: TextureCore as an audio object.
 * The amplitude envelope is outside (AudioEffectExpEnvelope): gate() gives it to this object so it
 * does nothing while the voice is silent.
 */

#ifndef synth_texture_h_
#define synth_texture_h_

#include <Arduino.h>
#include <AudioStream.h>
#include "effect_expenvelope.h"
#include "texture_core.h"

class AudioSynthTexture : public AudioStream
{
public:
	// the seed comes from the address: every track has its own noise
	AudioSynthTexture(void) : AudioStream(0, NULL), core((uint32_t)this * 2654435761u) {}
	~AudioSynthTexture() { AUDIOSTREAM_DESCTRUCTOR; }

	void gate(AudioEffectExpEnvelope *env) { amp_env = env; }
	void amplitude(float a) { level = a; }
	void mode(uint8_t m) { core.mode(m); }
	void xy(float x, float y) { core.xy(x, y); }
	void pitch(float ratio) { core.pitch(ratio); }   // 1.0 = middle C
	void filter(float hz, float q, float morph) { core.filter(hz, q, morph); }

	virtual void update(void);

private:
	TextureCore core;
	AudioEffectExpEnvelope *amp_env = nullptr;
	float level = 1.0f, level_now = 1.0f;
	bool quiet = true;
};

#endif
