#pragma once

#include <algorithm>
#include <cmath>

#include "motion/MotionMath.hpp"

namespace motion {

struct PanelPose
{
	glm::quat rotation{1.0f, 0.0f, 0.0f, 0.0f};
	glm::vec3 position{};
};

class PanelAnchor
{
  public:
	void update(const PanelPose &head, float delta, float angle, bool recenter)
	{
		const auto forward = head.rotation * glm::vec3{0.0f, 0.0f, -1.0f};
		const bool level = std::abs(forward.y) < 0.95f;
		const float yaw = level ? glm::degrees(std::atan2(-forward.x, -forward.z)) : m_yaw;
		if(!m_valid || recenter) {
			m_valid = true;
			m_moving = false;
			m_yaw = yaw;
			m_position = head.position;
			return;
		}
		const float turn = wrap_degrees(yaw - m_yaw);
		const float distance = glm::length(head.position - m_position);
		if(std::abs(turn) > angle || distance > 0.6f) {
			m_moving = true;
		}
		if(!m_moving) {
			return;
		}
		const float blend = 1.0f - std::exp(-6.0f * std::clamp(delta, 0.0f, 0.1f));
		m_yaw = wrap_degrees(m_yaw + turn * blend);
		m_position += (head.position - m_position) * blend;
		if(std::abs(turn) < 2.0f && distance < 0.03f) {
			m_moving = false;
		}
	}

	PanelPose place(const PanelPose &panel, const glm::vec3 &origin) const
	{
		const auto local = glm::inverse(panel.rotation) * (panel.position - origin);
		const auto rotation = glm::angleAxis(glm::radians(m_yaw), glm::vec3{0.0f, 1.0f, 0.0f});
		return {rotation, m_position + rotation * local};
	}

	void reset()
	{
		*this = {};
	}

  private:
	bool m_valid{false};
	bool m_moving{false};
	float m_yaw{0.0f};
	glm::vec3 m_position{};
};

} // namespace motion
