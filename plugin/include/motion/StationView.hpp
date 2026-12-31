#pragma once

#include "motion/MotionMath.hpp"
#include "uevr/API.hpp"

namespace motion {

class StationView
{
  public:
	static StationView &get();

	void tick(bool in_car, float delta);
	void accept();

	bool active() const
	{
		return m_active;
	}

  private:
	using UObject = uevr::API::UObject;

	bool at_station();
	void set_active(bool active);

	UObject *m_target{};
	bool m_station{false};
	bool m_active{false};
	float m_blend_out{0.0f};
	float m_left{0.0f};
	glm::quat m_offset{1.0f, 0.0f, 0.0f, 0.0f};
};

} // namespace motion
