#pragma once

#include <array>

namespace motion {

class PointerSwitch
{
  public:
	static constexpr int left = 0;
	static constexpr int right = 1;

	void allow(bool left_hand, bool right_hand)
	{
		m_allowed = {left_hand, right_hand};
		if(!m_allowed[m_active] && m_allowed[1 - m_active]) {
			m_active = 1 - m_active;
			m_target = false;
		}
		if(!m_allowed[m_active]) {
			m_target = false;
		}
	}

	bool allowed(int hand) const
	{
		return m_allowed[hand];
	}

	int active() const
	{
		return m_allowed[m_active] ? m_active : -1;
	}

	bool target() const
	{
		return m_target;
	}

	void prefer(int hand)
	{
		if(m_allowed[hand] && !m_target) {
			m_active = hand;
		}
	}

	void take(int hand)
	{
		if(m_allowed[hand] && m_active != hand) {
			m_active = hand;
			m_target = false;
			m_searching = true;
		}
	}

	int trace_hand()
	{
		for(const int hand : {right, left}) {
			if(m_buttons[hand].stage == Stage::probing && m_allowed[hand]) {
				return hand;
			}
		}
		if(active() < 0) {
			return -1;
		}
		if(m_target || !m_allowed[1 - m_active]) {
			return m_active;
		}
		m_searching = !m_searching;
		return m_searching ? 1 - m_active : m_active;
	}

	void observe(int hand, bool found)
	{
		if(hand < 0 || !m_allowed[hand]) {
			return;
		}
		if(found) {
			m_active = hand;
			m_target = true;
		} else if(hand == m_active) {
			m_searching = m_searching || m_target;
			m_target = false;
		}
		auto &button = m_buttons[hand];
		if(button.stage != Stage::probing) {
			return;
		}
		if(found) {
			button.stage = Stage::interact;
			button.settled = true;
		} else if(++button.probes >= probe_limit) {
			button.stage = Stage::plain;
			button.settled = true;
		}
	}

	void motion(float left_speed, float right_speed, float delta)
	{
		const int other = 1 - m_active;
		const float speeds[2]{left_speed, right_speed};
		const bool wanted = m_allowed[other] && speeds[other] > 40.0f && speeds[m_active] < 12.0f;
		m_moving = wanted ? m_moving + delta : 0.0f;
		if(m_moving > 0.15f) {
			m_active = other;
			m_target = false;
			m_moving = 0.0f;
			m_searching = true;
		}
	}

	struct Output
	{
		bool left{false};
		bool right{false};
	};

	Output buttons(bool left_down, bool right_down, float now)
	{
		const bool down[2]{left_down, right_down};
		bool held[2]{};
		for(const int hand : {left, right}) {
			auto &button = m_buttons[hand];
			if(down[hand] && !button.down && button.stage == Stage::idle) {
				button.probes = 0;
				button.since = now;
				button.settled = true;
				if(!m_allowed[hand]) {
					button.stage = Stage::plain;
				} else if(m_target && m_active == hand) {
					button.stage = Stage::interact;
				} else {
					button.stage = Stage::probing;
					button.settled = false;
				}
			}
			button.down = down[hand];
			if(button.stage == Stage::probing && (!m_allowed[hand] || now - button.since > 0.12f)) {
				button.stage = Stage::plain;
				button.settled = true;
			}
			if(button.settled) {
				button.settled = false;
				button.until = now + 0.06f;
			}
			held[hand] = (button.stage == Stage::interact || button.stage == Stage::plain) &&
						 (down[hand] || now < button.until);
			if(!down[hand] && !held[hand] && button.stage != Stage::probing) {
				button.stage = Stage::idle;
			}
		}
		const bool left_interacts = held[left] && m_buttons[left].stage == Stage::interact;
		return {held[left] && !left_interacts, held[right] || left_interacts};
	}

	void reset()
	{
		*this = {};
	}

  private:
	enum class Stage
	{
		idle,
		probing,
		interact,
		plain
	};

	struct Button
	{
		Stage stage{Stage::idle};
		bool down{false};
		bool settled{false};
		int probes{0};
		float since{0.0f};
		float until{0.0f};
	};

	static constexpr int probe_limit = 3;

	std::array<bool, 2> m_allowed{};
	std::array<Button, 2> m_buttons{};
	int m_active{right};
	bool m_target{false};
	bool m_searching{true};
	float m_moving{0.0f};
};

} // namespace motion
