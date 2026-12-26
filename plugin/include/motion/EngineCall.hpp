#pragma once

#include <algorithm>
#include <cstddef>
#include <cstring>
#include <cwchar>
#include <set>
#include <string>

#include "motion/NameCache.hpp"
#include "uevr/API.hpp"

namespace motion {

class EngineCall
{
  public:
	EngineCall(uevr::API::UObject *object, const wchar_t *name) : m_object(object)
	{
		const auto type = object ? object->get_class() : nullptr;
		if(!type) {
			return;
		}
		const auto [it, added] = functions().try_emplace({type, name});
		if(added) {
			it->second = find_function(type, name);
		}
		m_function = it->second.function;
		std::memset(m_params, 0, std::min(it->second.size + spare, sizeof(m_params)));
	}

	explicit operator bool() const
	{
		return m_function != nullptr;
	}

	template <typename T> EngineCall &set(const wchar_t *name, const T &value)
	{
		const int at = offset(name);
		if(at >= 0 && at + sizeof(T) <= sizeof(m_params)) {
			std::memcpy(m_params + at, &value, sizeof(T));
		} else {
			m_function = nullptr;
		}
		return *this;
	}

	bool run()
	{
		if(!m_function) {
			return false;
		}
		m_object->process_event(m_function, m_params);
		return true;
	}

	template <typename T> T get(const wchar_t *name, T fallback = {})
	{
		const int at = m_function ? offset(name) : -1;
		if(at >= 0 && at + sizeof(T) <= sizeof(m_params)) {
			std::memcpy(&fallback, m_params + at, sizeof(T));
		}
		return fallback;
	}

	static void forget()
	{
		functions().clear();
		offsets().clear();
	}

	static uevr::API::FProperty *find_parameter(uevr::API::UStruct *owner, const wchar_t *name)
	{
		if(const auto exact = owner->find_property(name)) {
			return exact;
		}
		for(auto field = owner->get_child_properties(); field; field = field->get_next()) {
			if(_wcsicmp(field->get_fname()->to_string().c_str(), name) == 0) {
				return (uevr::API::FProperty *)field;
			}
		}
		return nullptr;
	}

  private:
	static constexpr size_t spare = 64;

	struct Function
	{
		uevr::API::UFunction *function{};
		size_t size{0};
	};

	static Function find_function(uevr::API::UStruct *type, const wchar_t *name)
	{
		uevr::API::UFunction *found{};
		for(; type && !found; type = type->get_super()) {
			found = type->find_function(name);
		}
		const int size = found ? found->get_properties_size() : 0;
		const bool fits = size <= (int)sizeof(m_params);
		if((!found || !fits) && missing().insert(name).second) {
			uevr::API::get()->log_error(found ? "[Motion] function %ls is too large"
											  : "[Motion] no function %ls",
										name);
		}
		return found && fits ? Function{found, (size_t)std::max(size, 0)} : Function{};
	}

	static NameCache<Function> &functions()
	{
		static NameCache<Function> cache;
		return cache;
	}

	static NameCache<int> &offsets()
	{
		static NameCache<int> cache;
		return cache;
	}

	static std::set<std::wstring> &missing()
	{
		static std::set<std::wstring> set;
		return set;
	}

	int offset(const wchar_t *name)
	{
		if(!m_function) {
			return -1;
		}
		const auto [it, added] = offsets().try_emplace({m_function, name}, -1);
		if(added) {
			const auto property = find_parameter(m_function, name);
			it->second = property ? property->get_offset() : -1;
			if(!property) {
				uevr::API::get()->log_error("[Motion] no parameter %ls", name);
			}
		}
		return it->second;
	}

	uevr::API::UObject *m_object{};
	uevr::API::UFunction *m_function{};
	alignas(16) std::byte m_params[4096];
};

} // namespace motion
