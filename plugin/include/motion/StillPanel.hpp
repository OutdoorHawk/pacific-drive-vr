#pragma once

#include <atomic>

namespace motion {

class StillPanel
{
  public:
	static StillPanel &get();

	void tick(float delta);

	bool connected() const
	{
		return m_connected;
	}

	std::atomic<bool> still{false};
	std::atomic<bool> recenter{false};
	std::atomic<float> angle{60.0f};

  private:
	void connect();

	void *m_instance{};
	float m_wait{0.0f};
	int m_attempts{0};
	bool m_connected{false};
};

} // namespace motion
