/* EnvCore as an audio effect: the input (a DC in the ENVELOPE device) times the envelope */

#ifndef effect_loopenv_h_
#define effect_loopenv_h_

#include <Arduino.h>
#include <AudioStream.h>
#include "env_core.h"

class AudioEffectLoopEnvelope : public AudioStream
{
public:
	AudioEffectLoopEnvelope() : AudioStream(1, inputQueueArray) {}
	~AudioEffectLoopEnvelope()
	{
		AUDIOSTREAM_DESCTRUCTOR;
		SAFE_RELEASE_INPUTS();
	}
	void update(void) override;

	EnvCore core;

private:
	audio_block_t *inputQueueArray[1];
};

#endif
