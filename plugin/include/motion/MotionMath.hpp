#pragma once

#include <algorithm>
#include <cmath>

#include "Math.hpp"

namespace motion {

struct Basis
{
	glm::vec3 x{1.0f, 0.0f, 0.0f};
	glm::vec3 y{0.0f, 1.0f, 0.0f};
	glm::vec3 z{0.0f, 0.0f, 1.0f};

	glm::vec3 to_world(const glm::vec3 &v) const
	{
		return x * v.x + y * v.y + z * v.z;
	}

	glm::vec3 to_local(const glm::vec3 &v) const
	{
		return {glm::dot(v, x), glm::dot(v, y), glm::dot(v, z)};
	}

	Basis relative_to(const Basis &parent) const
	{
		return {parent.to_local(x), parent.to_local(y), parent.to_local(z)};
	}

	Basis attached_to(const Basis &parent) const
	{
		return {parent.to_world(x), parent.to_world(y), parent.to_world(z)};
	}
};

struct Rotator
{
	float pitch{};
	float yaw{};
	float roll{};
};

inline float wrap_degrees(float angle)
{
	angle = std::fmod(angle + 180.0f, 360.0f);
	return angle < 0.0f ? angle + 180.0f : angle - 180.0f;
}

inline Rotator to_rotator(const Basis &b)
{
	const float pitch = std::atan2(b.x.z, std::sqrt(b.x.x * b.x.x + b.x.y * b.x.y));
	const float yaw = std::atan2(b.x.y, b.x.x);
	const glm::vec3 side{-std::sin(yaw), std::cos(yaw), 0.0f};
	const float roll = std::atan2(glm::dot(b.z, side), glm::dot(b.y, side));
	return {glm::degrees(pitch), glm::degrees(yaw), glm::degrees(roll)};
}

inline Basis from_rotator(const Rotator &r)
{
	const float sp = std::sin(glm::radians(r.pitch)), cp = std::cos(glm::radians(r.pitch));
	const float sy = std::sin(glm::radians(r.yaw)), cy = std::cos(glm::radians(r.yaw));
	const float sr = std::sin(glm::radians(r.roll)), cr = std::cos(glm::radians(r.roll));
	return {{cp * cy, cp * sy, sp},
			{sr * sp * cy - cr * sy, sr * sp * sy + cr * cy, -sr * cp},
			{-(cr * sp * cy + sr * sy), cy * sr - cr * sp * sy, cr * cp}};
}

inline glm::quat to_quaternion(const Basis &b)
{
	return glm::normalize(glm::quat_cast(glm::mat3{b.x, b.y, b.z}));
}

inline Basis rolled(const Basis &b, float degrees)
{
	const float c = std::cos(glm::radians(degrees)), s = std::sin(glm::radians(degrees));
	return {b.x, b.y * c - b.z * s, b.y * s + b.z * c};
}

inline glm::vec3 ue_from_tracking(const glm::vec3 &v)
{
	return {-v.z, v.x, v.y};
}

struct ViewSpace
{
	glm::vec3 location{};
	glm::quat rotation{1.0f, 0.0f, 0.0f, 0.0f};
	glm::vec3 origin{};
	float scale{100.0f};

	static ViewSpace make(const glm::vec3 &location, const Rotator &rotation,
						  const glm::quat &rotation_offset, const glm::vec3 &origin, float scale,
						  bool decoupled_pitch)
	{
		auto view = glm::normalize(glm::quat{glm::yawPitchRoll(glm::radians(-rotation.yaw),
															   glm::radians(rotation.pitch),
															   glm::radians(-rotation.roll))});
		if(decoupled_pitch) {
			view = utility::math::flatten(view);
		}
		return {location, glm::normalize(view * rotation_offset), origin, scale};
	}

	glm::vec3 direction(const glm::vec3 &v) const
	{
		return ue_from_tracking(rotation * v);
	}

	glm::vec3 to_tracking(const glm::vec3 &v) const
	{
		return glm::inverse(rotation) * glm::vec3{v.y, v.z, -v.x};
	}

	glm::vec3 point(const glm::vec3 &v) const
	{
		return location + direction(v - origin) * scale;
	}

	Basis basis(const glm::quat &q) const
	{
		return {direction(q * glm::vec3{0.0f, 0.0f, -1.0f}),
				direction(q * glm::vec3{1.0f, 0.0f, 0.0f}),
				direction(q * glm::vec3{0.0f, 1.0f, 0.0f})};
	}
};

struct HandTuning
{
	glm::vec3 angles{};
	glm::vec3 shift{};
	bool left{false};

	void apply(glm::vec3 &position, glm::quat &rotation) const
	{
		const float side = left ? -1.0f : 1.0f;
		position += rotation * (glm::vec3{shift.x * side, shift.y, -shift.z} * 0.01f);
		rotation = glm::normalize(rotation * tilt());
	}

	glm::quat tilt() const
	{
		const float side = left ? -1.0f : 1.0f;
		return glm::angleAxis(glm::radians(-angles.y * side), glm::vec3{0.0f, 1.0f, 0.0f}) *
			   glm::angleAxis(glm::radians(angles.x), glm::vec3{1.0f, 0.0f, 0.0f}) *
			   glm::angleAxis(glm::radians(-angles.z * side), glm::vec3{0.0f, 0.0f, 1.0f});
	}
};

struct ItemPose
{
	glm::vec3 position{};
	Basis basis{};
};

struct ItemTuning
{
	float pitch{0.0f};
	float yaw{0.0f};
	float roll{0.0f};
	float forward{0.0f};
	float up{0.0f};
	float side{0.0f};
	float size{1.0f};

	bool operator==(const ItemTuning &) const = default;

	ItemPose apply(const glm::vec3 &grip, const Basis &aim, const glm::vec3 &pivot,
				   float centimeter) const
	{
		const auto basis = from_rotator({pitch, yaw, roll}).attached_to(aim);
		return {grip + aim.to_world(glm::vec3{forward, side, up} * centimeter) -
					basis.to_world(pivot),
				basis};
	}
};

struct MenuPanel
{
	glm::vec3 center{};
	glm::quat rotation{1.0f, 0.0f, 0.0f, 0.0f};
	float width{1.0f};
	float height{1.0f};

	static MenuPanel make(const glm::vec3 &origin, const glm::quat &rotation, float distance,
						  float size, float pixels_x, float pixels_y)
	{
		const float height = size * pixels_x / 1920.0f;
		return {origin + rotation * glm::vec3{0.0f, 0.0f, -distance}, rotation,
				height * pixels_x / pixels_y, height};
	}

	bool hit(const glm::vec3 &origin, const glm::vec3 &direction, glm::vec2 &uv) const
	{
		const auto inverse = glm::inverse(rotation);
		const auto start = inverse * (origin - center);
		const auto along = inverse * direction;
		if(std::abs(along.z) < 0.0001f || start.z * along.z >= 0.0f) {
			return false;
		}
		const auto point = start - along * (start.z / along.z);
		uv = {point.x / width + 0.5f, 0.5f - point.y / height};
		return uv.x >= 0.0f && uv.x <= 1.0f && uv.y >= 0.0f && uv.y <= 1.0f;
	}
};

inline Basis align_axis(const Basis &b, const glm::vec3 &from, const glm::vec3 &to)
{
	const auto v = glm::cross(from, to);
	const float c = glm::dot(from, to);
	if(c < -0.9999f) {
		return b;
	}
	const auto turn = [&](const glm::vec3 &p) {
		const auto vp = glm::cross(v, p);
		return p + vp + glm::cross(v, vp) / (1.0f + c);
	};
	return {turn(b.x), turn(b.y), turn(b.z)};
}

struct WheelShape
{
	float radius{20.0f};
	float rim_x{0.0f};
	float min_x{-5.0f};
	float max_x{5.0f};
};

struct WheelPose
{
	glm::vec3 center{};
	Basis axes{};
	float scale{1.0f};
	float roll{0.0f};
	WheelShape shape{};

	Basis axes_at(float target_roll) const
	{
		return rolled(axes, target_roll - roll);
	}

	glm::vec3 local(const glm::vec3 &world) const
	{
		return axes.to_local(world - center) / scale;
	}

	float hand_angle(const glm::vec3 &world) const
	{
		const auto p = local(world);
		return glm::degrees(std::atan2(p.z, p.y)) - roll;
	}

	float axial_radius(const glm::vec3 &world) const
	{
		const auto p = local(world);
		return std::sqrt(p.y * p.y + p.z * p.z);
	}

	float rim_distance(const glm::vec3 &world) const
	{
		const auto p = local(world);
		const float radial = std::max(std::abs(std::sqrt(p.y * p.y + p.z * p.z) - shape.radius), 0.0f);
		const float axial = p.x - shape.rim_x;
		return std::sqrt(radial * radial + axial * axial) * scale;
	}

	glm::vec3 rim_point(float grab_angle, float target_roll) const
	{
		const auto b = axes_at(target_roll);
		const float a = glm::radians(grab_angle);
		return center + (b.x * shape.rim_x + b.y * (shape.radius * std::cos(a)) +
						 b.z * (shape.radius * std::sin(a))) *
							scale;
	}

	glm::vec3 rim_tangent(float grab_angle, float target_roll) const
	{
		const auto b = axes_at(target_roll);
		const float a = glm::radians(grab_angle);
		return b.z * std::cos(a) - b.y * std::sin(a);
	}
};

struct WheelGrip
{
	bool held{false};
	float grab_angle{0.0f};
	Basis hand{};
};

struct WheelDriver
{
	WheelGrip grips[2]{};
	float roll{0.0f};
	bool blending{false};

	static constexpr float overshoot = 45.0f;

	bool held() const
	{
		return grips[0].held || grips[1].held;
	}

	bool driving() const
	{
		return held() || blending;
	}

	void grab(int hand, const WheelPose &wheel, const glm::vec3 &position, const Basis &hand_axes)
	{
		if(!driving()) {
			roll = wheel.roll;
		}
		auto &grip = grips[hand];
		grip.held = true;
		grip.grab_angle = wrap_degrees(wheel.hand_angle(position) + roll);
		auto tangent = wheel.rim_tangent(grip.grab_angle, roll);
		if(glm::dot(tangent, hand_axes.x) < 0.0f) {
			tangent = -tangent;
		}
		grip.hand = align_axis(hand_axes, hand_axes.x, tangent).relative_to(wheel.axes_at(roll));
	}

	void release(int hand)
	{
		const bool was_held = held();
		grips[hand].held = false;
		if(was_held && !held()) {
			blending = true;
		}
	}

	void reset()
	{
		*this = {};
	}

	void update(const WheelPose &wheel, const glm::vec3 (&positions)[2], float lock)
	{
		float sum = 0.0f;
		int count = 0;
		float wanted[2]{roll, roll};
		for(int i = 0; i < 2; ++i) {
			if(!grips[i].held || wheel.axial_radius(positions[i]) < 4.0f) {
				continue;
			}
			wanted[i] =
				roll + wrap_degrees(grips[i].grab_angle - wheel.hand_angle(positions[i]) - roll);
			sum += wanted[i];
			++count;
		}
		if(count == 0) {
			return;
		}
		roll = std::clamp(sum / (float)count, -lock, lock);
		for(int i = 0; i < 2; ++i) {
			if(!grips[i].held) {
				continue;
			}
			const float excess = wanted[i] - roll;
			if(std::abs(excess) > overshoot) {
				grips[i].grab_angle = wrap_degrees(
					grips[i].grab_angle - (excess - std::copysign(overshoot, excess)));
			}
		}
	}

	void blend_to(float game_roll, float delta)
	{
		if(!blending || held()) {
			return;
		}
		roll += (game_roll - roll) * (1.0f - std::exp(-8.0f * delta));
		if(std::abs(game_roll - roll) < 0.5f) {
			blending = false;
		}
	}
};

inline float steering_curve(float t)
{
	return 0.858145f * t * t * t + 0.141855f * t * t;
}

inline float stick_for_steering(float steering)
{
	const float target = std::clamp(std::abs(steering), 0.0f, 1.0f);
	if(target < 0.0005f) {
		return 0.0f;
	}
	float lo = 0.0f, hi = 1.0f;
	for(int i = 0; i < 24; ++i) {
		const float mid = (lo + hi) * 0.5f;
		(steering_curve(mid) < target ? lo : hi) = mid;
	}
	return std::copysign(0.25f + 0.75f * (lo + hi) * 0.5f, steering);
}

inline Basis basis_along(const glm::vec3 &forward)
{
	const auto x = glm::normalize(forward);
	return from_rotator({glm::degrees(std::asin(std::clamp(x.z, -1.0f, 1.0f))),
						 glm::degrees(std::atan2(x.y, x.x)), 0.0f});
}

} // namespace motion
