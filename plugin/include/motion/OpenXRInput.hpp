#pragma once

#include <string>

#include <Windows.h>

#include "Math.hpp"
#include "uevr/API.hpp"

namespace motion {

class OpenXRInput
{
  public:
	static OpenXRInput &get()
	{
		static OpenXRInput instance;
		return instance;
	}

	glm::vec2 stick(int hand)
	{
		if(!ready()) {
			return {};
		}
		const auto action =
			uevr::API::get()->param()->vr->get_action_handle("/actions/default/in/Joystick");
		if(!action) {
			return {};
		}
		const GetInfo info{58, nullptr, (uint64_t)action, m_hands[hand]};
		StickState state{25};
		if(m_get_stick(session(), &info, &state) != 0 || !state.active) {
			return {};
		}
		return {state.x, state.y};
	}

	std::string profile()
	{
		if(!ready()) {
			return {};
		}
		ProfileState state{53};
		char text[256]{};
		uint32_t length = 0;
		if(m_get_profile(session(), m_hands[0], &state) != 0 || !state.path ||
		   m_to_string(instance(), state.path, sizeof(text), &length, text) != 0) {
			return {};
		}
		return text;
	}

  private:
	struct GetInfo
	{
		int32_t type;
		const void *next;
		uint64_t action;
		uint64_t hand;
	};

	struct StickState
	{
		int32_t type;
		void *next;
		float x;
		float y;
		uint32_t changed;
		int64_t time;
		uint32_t active;
	};

	struct ProfileState
	{
		int32_t type;
		void *next;
		uint64_t path;
	};

	static void *session()
	{
		return (void *)uevr::API::get()->param()->openxr->get_xr_session();
	}

	static void *instance()
	{
		return (void *)uevr::API::get()->param()->openxr->get_xr_instance();
	}

	bool ready()
	{
		if(!uevr::API::get()->param()->vr->is_openxr() || !session()) {
			return false;
		}
		if(m_hands[1]) {
			return true;
		}
		const auto loader = GetModuleHandleW(L"openxr_loader.dll");
		if(!loader) {
			return false;
		}
		m_get_stick = (decltype(m_get_stick))GetProcAddress(loader, "xrGetActionStateVector2f");
		m_get_profile =
			(decltype(m_get_profile))GetProcAddress(loader, "xrGetCurrentInteractionProfile");
		m_to_string = (decltype(m_to_string))GetProcAddress(loader, "xrPathToString");
		m_to_path = (decltype(m_to_path))GetProcAddress(loader, "xrStringToPath");
		if(!m_get_stick || !m_get_profile || !m_to_string || !m_to_path) {
			return false;
		}
		m_to_path(instance(), "/user/hand/left", &m_hands[0]);
		m_to_path(instance(), "/user/hand/right", &m_hands[1]);
		return m_hands[0] && m_hands[1];
	}

	int32_t (*m_get_stick)(void *, const GetInfo *, StickState *){};
	int32_t (*m_get_profile)(void *, uint64_t, ProfileState *){};
	int32_t (*m_to_string)(void *, uint64_t, uint32_t, uint32_t *, char *){};
	int32_t (*m_to_path)(void *, const char *, uint64_t *){};
	uint64_t m_hands[2]{};
};

} // namespace motion
