#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <unordered_map>

namespace motion {

struct NameKey
{
	const void *owner{};
	const wchar_t *name{};

	bool operator==(const NameKey &) const = default;
};

struct NameKeyHash
{
	size_t operator()(const NameKey &key) const
	{
		const auto owner = std::hash<const void *>{}(key.owner);
		return owner ^ (std::hash<const void *>{}(key.name) + 0x9E3779B97F4A7C15ull + (owner << 6) + (owner >> 2));
	}
};

template <typename Value> using NameCache = std::unordered_map<NameKey, Value, NameKeyHash>;

} // namespace motion
