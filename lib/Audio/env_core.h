/* Envelope of the ENVELOPE device when it loops or is modulated while it runs.
 * Plain C++ without Arduino, so that it can be tested on a computer (tests/host).
 *
 * One phase drives both curves (straight, and exponential as in AudioEffectExpEnvelope), so they never drift apart,
 * and every time can change in the middle of a segment without a jump. */

#ifndef env_core_h_
#define env_core_h_

#include <stdint.h>

class EnvCore
{
public:
	enum Mode : uint8_t { OFF, GATE, FREE, MODES };
	enum State : uint8_t { IDLE, FADE, DELAY, ATTACK, DECAY, SUSTAIN, RELEASE };

	// settings: they only store. Times in ms
	void delay(float ms) { incDelay = rate(ms); hasDelay = ms >= 0.2f; }   // the shortest value of the knob is "no delay"
	void attack(float ms) { incAttack = rate(ms); }
	void decay(float ms) { incDecay = rate(ms); }
	void release(float ms) { incRelease = rate(ms); }
	void sustain(float level) { sustainTo = level; }
	void curve(float exponential) { curveTo = exponential; }

	// call these with the audio interrupt off
	void mode(uint8_t m);
	void noteOn(float from = 0.0f);   // from: level of whatever sounded before, only when idle
	void noteOff();
	void stop();                      // ends FREE too
	void fadeOut();                   // 5 ms to silence

	bool active() const { return state != IDLE; }
	State getState() const { return state; }
	float level() const { return now; }
	float progress() const { return phase < 1.0f ? phase : 1.0f; }   // of the current segment, in time
	uint8_t round() const { return turn; }   // 0: the first attack and decay. Then 1 to 6, and 1 again

	void render(float *gain, uint32_t n);

private:
	static constexpr float FS = 44117.647f;
	static float rate(float ms) { const float n = ms * (FS / 1000.0f); return 1.0f / (n < 8.0f ? 8.0f : n); }
	void enter(State s);
	void next();
	float inc() const;

	State state = IDLE;
	uint8_t loop = OFF;
	uint8_t turn = 0;
	bool held = false, hasDelay = false, again = false;   // again: a new note waits for the end of FADE
	float phase = 0.0f, from = 0.0f, now = 0.0f;
	float incDelay = 0.1f, incAttack = 0.1f, incDecay = 0.1f, incRelease = 0.1f;
	float sustainTo = 0.5f, sustainNow = 0.5f, curveTo = 0.0f, curveNow = 0.0f;
};

#endif
