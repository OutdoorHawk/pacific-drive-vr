#pragma once

#include <Windows.h>

namespace motion {

struct DispatchSlot
{
	void **slot{};
	void *original{};

	static DispatchSlot find(HMODULE loader, void *instance);

	bool swap(void *from, void *to) const;
};

} // namespace motion
