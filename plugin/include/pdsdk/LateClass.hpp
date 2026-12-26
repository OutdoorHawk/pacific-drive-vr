#pragma once

#include <chrono>

#include "uevr/API.hpp"

class LateClass
{
  public:
	explicit LateClass(const wchar_t *name) : m_name(name)
	{
	}

	uevr::API::UClass *get(bool search = true)
	{
		const auto now = std::chrono::steady_clock::now();
		if(!m_class && search && now >= m_next) {
			m_next = now + std::chrono::seconds(1);
			m_class = uevr::API::get()->find_uobject<uevr::API::UClass>(m_name);
		}
		return m_class;
	}

  private:
	const wchar_t *m_name;
	uevr::API::UClass *m_class{};
	std::chrono::steady_clock::time_point m_next{};
};
