#include "motion/DispatchSlot.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <vector>

#include <Psapi.h>

namespace motion {
namespace {

using Function = void (*)();
using GetFunction = int32_t (*)(void *, const char *, Function *);

struct LoaderInfo
{
	int32_t type{1};
	uint32_t version{1};
	size_t size{sizeof(LoaderInfo)};
	uint32_t min_interface{1};
	uint32_t max_interface{1};
	uint64_t min_api{1ull << 48};
	uint64_t max_api{(1ull << 48) | (0x3ffull << 32) | 0xfffull};
};

struct RuntimeRequest
{
	int32_t type{3};
	uint32_t version{1};
	size_t size{sizeof(RuntimeRequest)};
	uint32_t interface_version{};
	uint64_t api_version{};
	GetFunction get{};
};

template <size_t Count> size_t read(const void *address, std::array<uintptr_t, Count> &out)
{
	SIZE_T size = 0;
	const auto start = (uintptr_t)address;
	if(start < 0x10000 || start > 0x7fffffffffff || start % 8) {
		return 0;
	}
	if(!ReadProcessMemory(GetCurrentProcess(), address, out.data(), sizeof(out), &size)) {
		const size_t rest = 0x1000 - start % 0x1000;
		if(rest >= sizeof(out) ||
		   !ReadProcessMemory(GetCurrentProcess(), address, out.data(), rest, &size)) {
			return 0;
		}
	}
	return size / sizeof(uintptr_t);
}

GetFunction runtime_functions()
{
	std::vector<HMODULE> modules(1024);
	DWORD bytes = 0;
	if(!K32EnumProcessModules(GetCurrentProcess(), modules.data(),
							  (DWORD)(modules.size() * sizeof(HMODULE)), &bytes)) {
		return nullptr;
	}
	modules.resize((std::min)(modules.size(), (size_t)bytes / sizeof(HMODULE)));
	for(const auto module : modules) {
		const auto negotiate = (int32_t(*)(const LoaderInfo *, RuntimeRequest *))GetProcAddress(
			module, "xrNegotiateLoaderRuntimeInterface");
		const LoaderInfo info;
		RuntimeRequest request;
		if(negotiate && negotiate(&info, &request) == 0 && request.get) {
			return request.get;
		}
	}
	return nullptr;
}

} // namespace

DispatchSlot DispatchSlot::find(HMODULE loader, void *instance)
{
	const auto get = loader && instance ? runtime_functions() : nullptr;
	Function begin{}, end{};
	if(!get || get(instance, "xrBeginFrame", &begin) != 0 ||
	   get(instance, "xrEndFrame", &end) != 0 || !begin || !end) {
		return {};
	}
	const auto base = (const uint8_t *)loader;
	const auto headers =
		(const IMAGE_NT_HEADERS *)(base + ((const IMAGE_DOS_HEADER *)base)->e_lfanew);
	auto section = IMAGE_FIRST_SECTION(headers);
	const uintptr_t low = (uintptr_t)base, high = low + headers->OptionalHeader.SizeOfImage;
	for(int s = 0; s < headers->FileHeader.NumberOfSections; ++s, ++section) {
		if(!(section->Characteristics & IMAGE_SCN_MEM_WRITE)) {
			continue;
		}
		const auto data = (const uintptr_t *)(base + section->VirtualAddress);
		for(size_t i = 0; i < section->Misc.VirtualSize / sizeof(uintptr_t); ++i) {
			if(data[i] >= low && data[i] < high) {
				continue;
			}
			std::array<uintptr_t, 32> object{};
			const size_t fields = read((const void *)data[i], object);
			bool owner = false;
			for(size_t f = 0; f < fields; ++f) {
				owner |= object[f] == (uintptr_t)instance;
			}
			for(size_t f = 0; owner && f < fields; ++f) {
				std::array<uintptr_t, 96> table{};
				const size_t count = read((const void *)object[f], table);
				size_t found = count;
				bool complete = false;
				for(size_t t = 0; t < count; ++t) {
					complete |= table[t] == (uintptr_t)begin;
					if(table[t] == (uintptr_t)end) {
						found = t;
					}
				}
				if(complete && found < count) {
					return {(void **)object[f] + found, (void *)end};
				}
			}
		}
	}
	return {};
}

bool DispatchSlot::swap(void *from, void *to) const
{
	std::array<uintptr_t, 1> current{};
	if(!slot || read(slot, current) != 1 || current[0] != (uintptr_t)from) {
		return false;
	}
	return InterlockedCompareExchangePointer(slot, to, from) == from;
}

} // namespace motion
