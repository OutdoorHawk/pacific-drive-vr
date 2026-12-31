#include "motion/StationView.hpp"

#include <algorithm>
#include <cmath>

#include "motion/EngineCall.hpp"

using uevr::API;

namespace motion {
namespace {

constexpr auto camera_name = L"BP_InteractCameraComponent";
constexpr auto station_prefix = L"BP_Garage_";
constexpr float usual_blend = 1.0f;
constexpr float same_turn = 0.99999f;

const UEVR_VRData *vr()
{
	return API::get()->param()->vr;
}

glm::quat rotation_offset()
{
	glm::quat offset{1.0f, 0.0f, 0.0f, 0.0f};
	vr()->get_rotation_offset((UEVR_Quaternionf *)&offset);
	return offset;
}

} // namespace

StationView &StationView::get()
{
	static StationView instance;
	return instance;
}

bool StationView::at_station()
{
	const auto controller = API::get()->get_player_controller(0);
	if(!controller) {
		return false;
	}
	EngineCall view{controller, L"GetViewTarget"};
	view.run();
	const auto target = view.get<UObject *>(L"ReturnValue");
	if(target == m_target) {
		return m_station;
	}
	m_target = target;
	m_station = false;
	if(!target || !API::UObjectHook::exists(target)) {
		return false;
	}
	const auto name = target->get_class()->get_fname()->to_string();
	const auto camera = target->get_property_data<UObject *>(camera_name);
	m_station = (camera && *camera) || name.starts_with(station_prefix);
	if(m_station) {
		const auto blend =
			camera && *camera ? (*camera)->get_property_data<float>(L"Blend Out Time") : nullptr;
		m_blend_out = blend ? std::clamp(*blend, 0.0f, 3.0f) : usual_blend;
	}
	API::get()->log_info("[Station] view target %ls, station %d", name.c_str(), m_station);
	return m_station;
}

void StationView::set_active(bool active)
{
	if(active == m_active) {
		return;
	}
	m_active = active;
	if(active) {
		m_offset = rotation_offset();
	}
	API::get()->log_info("[Station] free look %d", active);
}

void StationView::accept()
{
	m_offset = rotation_offset();
}

void StationView::tick(bool in_car, float delta)
{
	const bool station = at_station();
	m_left = station ? m_blend_out : m_left - delta;
	const bool wanted = !in_car && (station || (m_active && m_left > 0.0f));
	const bool finished = m_active && !wanted;
	set_active(wanted);

	const bool menu = API::get()->param()->functions->is_drawing_ui();
	if(finished) {
		vr()->set_aim_allowed(!in_car && !menu);
	}
	if(!m_active) {
		return;
	}
	vr()->set_aim_allowed(false);
	if(menu) {
		accept();
	} else if(std::abs(glm::dot(rotation_offset(), m_offset)) < same_turn) {
		vr()->set_rotation_offset((UEVR_Quaternionf *)&m_offset);
	}
}

} // namespace motion
