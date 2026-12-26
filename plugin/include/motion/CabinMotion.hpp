#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>

#include "motion/MotionMath.hpp"

namespace motion {

inline float twist_degrees(const Basis &from, const Basis &to)
{
	float across = 0.0f, along = 0.0f;
	const auto add = [&](const glm::vec3 &a, const glm::vec3 &b) {
		across += a.y * b.z - a.z * b.y;
		along += a.y * b.y + a.z * b.z;
	};
	add(from.x, to.x);
	add(from.y, to.y);
	add(from.z, to.z);
	return -glm::degrees(std::atan2(across, along));
}

inline Basis inverted(const Basis &b)
{
	return Basis{}.relative_to(b);
}

inline glm::vec3 nearest_on_segment(const glm::vec3 &point, const glm::vec3 &a, const glm::vec3 &b)
{
	const auto along = b - a;
	const float length = glm::dot(along, along);
	const float t = length > 0.0001f ? glm::dot(point - a, along) / length : 0.0f;
	return a + along * std::clamp(t, 0.0f, 1.0f);
}

constexpr float out_of_reach = std::numeric_limits<float>::infinity();

template <size_t Count>
int nearest_target(const std::array<float, Count> &distances, int before, float keep)
{
	int target = -1;
	float best = out_of_reach;
	for(int i = 0; i < (int)Count; ++i) {
		const float distance = distances[i] - (i == before ? keep : 0.0f);
		if(distance < best) {
			best = distance;
			target = i;
		}
	}
	return target;
}

enum class KeyAction
{
	none,
	press,
	release,
	stop
};

struct KeyTurn
{
	static constexpr float slack = 1.25f;

	float turned{0.0f};
	float progress{0.0f};
	float last{0.0f};
	bool pressed{false};
	bool can_start{false};
	bool can_stop{false};

	void grab(float start)
	{
		*this = {};
		turned = progress = std::clamp(start, 0.0f, 1.0f);
		can_start = progress < 0.5f;
		can_stop = progress > 0.5f;
	}

	KeyAction update(float twist, float range, int ignition)
	{
		turned = std::clamp(turned + wrap_degrees(twist - last) / range, 0.0f, pressed ? slack : 1.0f);
		progress = std::min(turned, 1.0f);
		last = twist;
		can_start |= progress < 0.4f;
		can_stop |= progress > 0.6f;
		if(pressed) {
			if(progress >= 0.5f) {
				return KeyAction::none;
			}
			pressed = false;
			return KeyAction::release;
		}
		if(ignition == 0 && can_start && progress >= 0.8f) {
			can_start = false;
			pressed = true;
			return KeyAction::press;
		}
		if(ignition == 2 && can_stop && progress <= 0.2f) {
			can_stop = false;
			return KeyAction::stop;
		}
		return KeyAction::none;
	}
};

struct StalkFlick
{
	bool ready{true};

	bool update(float shift, float travel)
	{
		if(ready && std::abs(shift) >= travel) {
			ready = false;
			return true;
		}
		ready |= std::abs(shift) < travel * 0.4f;
		return false;
	}
};

struct ShiftGate
{
	static constexpr float park = -15.0f;
	static constexpr float drive = 10.0f;

	float wait{0.0f};
	int target{-1};

	bool update(float pitch, int gear, float delta)
	{
		wait -= delta;
		if(target == gear || wait <= 0.0f) {
			target = -1;
		}
		const float along = (pitch - park) / (drive - park);
		const bool leave = gear == 1 ? along > 0.75f : gear == 0 && along < 0.25f;
		if(!leave || target >= 0) {
			return false;
		}
		target = 1 - gear;
		wait = 2.0f;
		return true;
	}
};

struct Segment
{
	glm::vec3 low{};
	glm::vec3 high{};
};

inline Segment stalk_segment(const glm::vec3 &min, const glm::vec3 &max, float inset, float from)
{
	glm::vec3 base{}, tip{};
	for(int i = 0; i < 3; ++i) {
		const bool forward = std::abs(max[i]) > std::abs(min[i]);
		const float room = std::min(inset, (max[i] - min[i]) * 0.5f);
		base[i] = forward ? min[i] + room : max[i] - room;
		tip[i] = forward ? max[i] - room : min[i] + room;
	}
	return {base + (tip - base) * from, tip};
}

struct Hinge
{
	Basis parent{};
	Rotator rest{};
	glm::vec3 point{};
	bool roll{false};

	Rotator turned(float degrees) const
	{
		auto rotation = rest;
		(roll ? rotation.roll : rotation.pitch) += degrees;
		return rotation;
	}

	Basis axes(const Rotator &rotation) const
	{
		return from_rotator(rotation).attached_to(parent);
	}

	glm::vec3 step() const
	{
		return axes(turned(1.0f)).to_world(point) - axes(rest).to_world(point);
	}
};

} // namespace motion
