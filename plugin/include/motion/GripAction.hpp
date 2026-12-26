#pragma once

#include <algorithm>

#include "motion/MotionMath.hpp"

namespace motion {

struct PullAction
{
	static constexpr float patience = 0.15f;

	enum class Event
	{
		none,
		caught,
		used
	};

	struct Input
	{
		bool down{false};
		bool pressed{false};
		bool aimed{false};
		glm::vec3 hand{};
		glm::vec3 body{};
		float distance{0.0f};
	};

	float wait{0.0f};
	bool caught{false};
	glm::vec3 start{};
	glm::vec3 toward{};

	Event update(const Input &in, float delta)
	{
		if(!in.down && !in.pressed) {
			caught = false;
		}
		if(in.pressed) {
			wait = patience;
			start = in.hand;
			toward = to_body(in);
		}
		if(caught) {
			if(glm::dot(in.hand - start, toward) < in.distance) {
				return Event::none;
			}
			caught = false;
			return Event::used;
		}
		if(wait <= 0.0f) {
			return Event::none;
		}
		if(in.aimed) {
			wait = 0.0f;
			caught = in.distance > 0.0f && in.down;
			return caught ? Event::caught : in.distance > 0.0f ? Event::none : Event::used;
		}
		wait -= delta;
		return Event::none;
	}

  private:
	static glm::vec3 to_body(const Input &in)
	{
		auto way = in.body - in.hand;
		way.y = 0.0f;
		const float length = glm::length(way);
		return length > 0.05f ? way / length : glm::vec3{0.0f, 1.0f, 0.0f};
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
