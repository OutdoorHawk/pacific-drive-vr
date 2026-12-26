#pragma once

#include <set>
#include <string>

#include "motion/GripAction.hpp"
#include "uevr/API.hpp"

namespace motion {

class CarDoor
{
  public:
	using UObject = uevr::API::UObject;

	struct Target
	{
		UObject *owner{};
		int door{-1};
	};

	void look(UObject *highlight, UObject *car);
	void toggle(const Target &target);
	void run();
	bool click(bool pressed, float now);
	void forget();

	bool target() const
	{
		return m_place != Place::none;
	}

	const Target &current() const
	{
		return m_target;
	}

  private:
	enum class Place
	{
		none,
		inside,
		entrance,
		driver,
		other
	};

	Place place_of(UObject *highlight, UObject *car);
	void report(UObject *highlight);

	UObject *m_highlight{};
	UObject *m_manager{};
	Target m_target{};
	Target m_pending{};
	Place m_place{Place::none};
	float m_click_limit{0.0f};
	ClickLimit m_click{};
	std::set<std::wstring> m_reported{};
};

} // namespace motion
