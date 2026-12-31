#pragma once

#include <algorithm>

#include "motion/MotionMath.hpp"

namespace motion {

enum class DoorId
{
	front_left,
	front_right,
	rear_left,
	rear_right,
	hood,
	trunk
};

inline glm::vec3 door_way(DoorId door, bool open)
{
	switch(door) {
	case DoorId::hood:
		return {0.0f, 0.0f, open ? -1.0f : 1.0f};
	case DoorId::trunk:
		return glm::normalize(open ? glm::vec3{0.6f, 0.0f, -1.0f} : glm::vec3{-1.0f, 0.0f, 0.4f});
	default:
		break;
	}
	const float side = door == DoorId::front_left || door == DoorId::rear_left ? -1.0f : 1.0f;
	return open ? glm::normalize(glm::vec3{-0.7f, -side, 0.0f}) : glm::vec3{0.0f, side, 0.0f};
}

struct PullAction
{
	static constexpr float patience = 0.15f;

	enum class Event
	{
		none,
		caught,
		used,
		reversed
	};

	struct Input
	{
		bool down{false};
		bool pressed{false};
		bool aimed{false};
		glm::vec3 hand{};
		glm::vec3 way{};
		float distance{0.0f};
		bool both{false};
	};

	float wait{0.0f};
	bool caught{false};
	bool both{false};
	glm::vec3 start{};
	glm::vec3 way{};

	Event update(const Input &in, float delta)
	{
		if(!in.down && !in.pressed) {
			caught = false;
		}
		if(in.pressed) {
			wait = patience;
			start = in.hand;
		}
		if(caught) {
			const float moved = glm::dot(in.hand - start, way);
			if(moved < in.distance && !(both && moved <= -in.distance)) {
				return Event::none;
			}
			caught = false;
			return moved > 0.0f ? Event::used : Event::reversed;
		}
		if(wait <= 0.0f) {
			return Event::none;
		}
		if(in.aimed) {
			wait = 0.0f;
			way = in.way;
			both = in.both;
			caught = in.distance > 0.0f && in.down;
			return caught ? Event::caught : in.distance > 0.0f ? Event::none : Event::used;
		}
		wait -= delta;
		return Event::none;
	}
};

struct ClickLimit
{
	bool down{false};
	bool spent{false};
	float since{0.0f};

	bool update(bool pressed, bool limited, float now, float limit)
	{
		if(pressed && !down) {
			since = now;
			spent = false;
		}
		down = pressed;
		spent |= pressed && limited && now - since >= limit;
		return pressed && !spent;
	}
};

} // namespace motion
