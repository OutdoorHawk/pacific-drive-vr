#include "motion/CarDoor.hpp"

#include <algorithm>
#include <limits>
#include <utility>

#include "motion/EngineCall.hpp"

using uevr::API;

namespace motion {
namespace {

constexpr auto door_class = L"BP_CarPart_Door_Base_C";
constexpr auto car_manager_class =
	L"ManagerBlueprintGeneratedClass /Game/Systems/Managers/BP_CarManager.BP_CarManager_C";
constexpr int driver_door = 0;
constexpr int last_door = 5;

bool alive(API::UObject *object)
{
	return object && API::UObjectHook::exists(object);
}

bool holds(API::UObject *owner, const wchar_t *name, API::UObject *value)
{
	const auto data = owner->get_property_data<API::UObject *>(name);
	return data && *data == value;
}

bool is_door(API::UObject *object)
{
	for(auto type = (API::UStruct *)object->get_class(); type; type = type->get_super()) {
		if(type->get_fname()->to_string() == door_class) {
			return true;
		}
	}
	return false;
}

int door_of(API::UObject *owner)
{
	EngineCall slot{owner, L"GetSlotTag"};
	if(!slot.run()) {
		return -1;
	}
	EngineCall location{owner, L"GetDoorLocation"};
	location.set(L"Slot", slot.get<uint64_t>(L"Slot"));
	const int door = location.run() ? location.get<uint8_t>(L"DoorLocation", 255) : -1;
	return door <= last_door ? door : -1;
}

float duration(API::UObject *highlight, const wchar_t *function)
{
	EngineCall call{highlight, function};
	call.run();
	return call.get<float>(L"ReturnValue");
}

} // namespace

CarDoor::Place CarDoor::place_of(UObject *highlight, UObject *car)
{
	const auto owner = alive(highlight) ? highlight->get_outer() : nullptr;
	if(!alive(owner)) {
		return Place::none;
	}
	if(owner == car) {
		m_target = {nullptr, driver_door};
		return holds(car, L"Highlight_ExitDoor", highlight)	   ? Place::inside
			   : holds(car, L"Highlight_EnterDoor", highlight) ? Place::entrance
															   : Place::none;
	}
	if(!is_door(owner)) {
		return Place::none;
	}
	m_target = {owner, door_of(owner)};
	return m_target.door < 0			   ? Place::none
		   : m_target.door == driver_door ? Place::driver
										  : Place::other;
}

void CarDoor::report(UObject *highlight)
{
	if(!alive(highlight)) {
		return;
	}
	const auto owner = highlight->get_outer();
	const auto type = alive(owner) ? owner->get_class()->get_fname()->to_string() : L"?";
	const auto name = type + L" " + highlight->get_fname()->to_string();
	if(m_reported.size() < 200 && m_reported.insert(name).second) {
		API::get()->log_info("[Door] target %ls, place %d, door %d", name.c_str(), (int)m_place,
							 m_place == Place::none ? -1 : m_target.door);
	}
}

void CarDoor::look(UObject *highlight, UObject *car)
{
	if(highlight == m_highlight) {
		return;
	}
	m_highlight = highlight;
	m_place = place_of(highlight, car);
	report(highlight);
	m_click_limit = m_place == Place::other ? 0.0f : std::numeric_limits<float>::infinity();
	if(m_place != Place::driver && m_place != Place::inside) {
		return;
	}
	const float brief = duration(highlight, L"GetShortDuration");
	const float full = duration(highlight, L"GetLongDuration");
	if(full > 0.0f && full > brief) {
		m_click_limit = (std::max(brief, 0.0f) + full) * 0.5f;
	}
}

void CarDoor::toggle(const Target &target)
{
	m_pending = target;
}

void CarDoor::run()
{
	const auto [owner, door] = std::exchange(m_pending, Target{});
	if(door < 0) {
		return;
	}
	if(!alive(m_manager)) {
		const auto type = API::get()->find_uobject<API::UClass>(car_manager_class);
		m_manager = type ? type->get_first_object_matching(false) : nullptr;
	}
	if(!alive(m_manager)) {
		API::get()->log_error("[Door] car manager not found");
		return;
	}
	EngineCall locked{m_manager, L"Car Parts Disabled"};
	if(locked.run() && locked.get<uint8_t>(L"Disabled")) {
		API::get()->log_info("[Door] doors are locked by the game");
		return;
	}
	EngineCall state{m_manager, L"GetDoorState"};
	state.set(L"Door", (uint8_t)door);
	if(!state.run()) {
		return;
	}
	const bool open = state.get<uint8_t>(L"Open") == 0;
	if(alive(owner)) {
		EngineCall{owner, L"TryBonkLogic"}.run();
	}
	const bool done = EngineCall{m_manager, L"AttemptOpenOrShutDoor"}
						  .set(L"Door", (uint8_t)door)
						  .set(L"Open", (uint8_t)open)
						  .run();
	API::get()->log_info("[Door] grip %s door %d, done %d", open ? "opened" : "closed", door, done);
}

bool CarDoor::click(bool pressed, float now)
{
	return m_click.update(pressed, target(), now, m_click_limit);
}

void CarDoor::forget()
{
	m_highlight = m_manager = nullptr;
	m_target = m_pending = {};
	m_place = Place::none;
}

} // namespace motion
