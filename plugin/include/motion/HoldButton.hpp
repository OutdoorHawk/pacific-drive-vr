#pragma once

namespace motion {

struct HoldButton
{
	enum class Event
	{
		none,
		tap,
		hold
	};

	bool down{false};
	bool fired{false};
	float since{0.0f};
	float held{0.0f};

	Event update(bool pressed, float now, float limit)
	{
		if(pressed && !down) {
			since = now;
			fired = false;
		}
		held = pressed || down ? now - since : 0.0f;
		const bool released = down && !pressed;
		down = pressed;
		if(pressed && !fired && held >= limit) {
			fired = true;
			return Event::hold;
		}
		return released && !fired ? Event::tap : Event::none;
	}
};

} // namespace motion
