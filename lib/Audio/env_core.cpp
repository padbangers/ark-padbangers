/* See env_core.h */

#include "env_core.h"

#ifdef ARDUINO
#include <Arduino.h>
#else
#define PROGMEM
#define FLASHMEM
#endif

// (1 - e^(-3u)) / (1 - e^-3) at u = 0, 1/32 ... 1: the exponential curve
static const float SHAPE[34] PROGMEM = {
	0.0000000f, 0.0941785f, 0.1799290f, 0.2580057f, 0.3290954f, 0.3938233f, 0.4527587f, 0.5064200f,
	0.5552792f, 0.5997659f, 0.6402716f, 0.6771525f, 0.7107328f, 0.7413081f, 0.7691472f, 0.7944950f,
	0.8175745f, 0.8385885f, 0.8577221f, 0.8751433f, 0.8910056f, 0.9054483f, 0.9185986f, 0.9305721f,
	0.9414740f, 0.9514003f, 0.9604384f, 0.9686676f, 0.9761604f, 0.9829827f, 0.9891944f, 0.9948503f,
	1.0000000f, 1.0000000f };

float EnvCore::inc() const
{
	switch (state) {
		case FADE:    return 1.0f / (0.005f * FS);
		case DELAY:   return incDelay;
		case ATTACK:  return incAttack;
		case DECAY:   return incDecay;
		case RELEASE: return incRelease;
		default:      return 0.0f;
	}
}

void EnvCore::enter(State s)
{
	state = s;
	from = now;
	phase = 0.0f;
}

// a segment has ended
FLASHMEM void EnvCore::next()
{
	switch (state) {
		case FADE:
			now = 0.0f;
			if (!again) enter(IDLE);
			else enter(hasDelay ? DELAY : ATTACK);
			again = false;
			break;
		case DELAY:  enter(ATTACK); break;
		case ATTACK: now = 1.0f; enter(DECAY); break;
		case DECAY:
			now = sustainNow;
			if (loop != OFF && ++turn > 6) turn = 1;   // 6: whole passes of the two or three repeats on the screen
			enter(loop != OFF ? ATTACK : SUSTAIN);
			break;
		default:     now = 0.0f; enter(IDLE); break;
	}
}

FLASHMEM void EnvCore::noteOn(float level)
{
	held = true;
	turn = 0;
	if (state == IDLE) {
		now = level;
		sustainNow = sustainTo;
		curveNow = curveTo;
	}
	if (now > 0.0001f) {   // from the middle of an envelope: down to zero first, as the old ones do
		again = true;
		if (state != FADE) enter(FADE);
	} else {
		now = 0.0f;
		enter(hasDelay ? DELAY : ATTACK);
	}
}

FLASHMEM void EnvCore::noteOff()
{
	held = false;
	if (loop != FREE) stop();
}

FLASHMEM void EnvCore::stop()
{
	held = false;
	again = false;
	if (state == DELAY) { now = 0.0f; enter(IDLE); }
	else if (state != IDLE && state != RELEASE && state != FADE) enter(RELEASE);
}

FLASHMEM void EnvCore::fadeOut()
{
	held = false;
	again = false;
	if (state != IDLE && state != FADE) enter(FADE);
}

FLASHMEM void EnvCore::mode(uint8_t m)
{
	if (m >= MODES) m = OFF;
	if (m == loop) return;
	loop = m;
	if (state == SUSTAIN && m != OFF) {
		turn = 1;
		enter(ATTACK);
	}
	if (m != FREE && !held) stop();   // it was running free
}

void EnvCore::render(float *gain, uint32_t n)
{
	const float curveStep = (curveTo - curveNow) / n;
	for (uint32_t i = 0; i < n; i++) {
		curveNow += curveStep;
		sustainNow += (sustainTo - sustainNow) * 0.005f;   // about 5 ms
		float step = inc();
		phase += step;
		if (phase >= 1.0f) {
			// what is left over goes to the next segment: the loop keeps its exact length
			const float left = (phase - 1.0f) / step;
			next();
			phase = left * inc();
		}
		if (state == IDLE || state == DELAY) now = 0.0f;
		else if (state == SUSTAIN) now = sustainNow;
		else {
			const float x = phase * 32.0f;
			const int k = (int)x;
			const float e = SHAPE[k] + (SHAPE[k + 1] - SHAPE[k]) * (x - k);
			const float u = phase + (e - phase) * curveNow;
			const float to = state == ATTACK ? 1.0f : state == DECAY ? sustainNow : 0.0f;
			now = from + (to - from) * u;
		}
		gain[i] = now;
	}
	curveNow = curveTo;
}
