#include "motion/CarDoor.hpp"

#include <algorithm>
#include <limits>
#include <utility>

#include "motion/EngineCall.hpp"

using uevr::API;

namespace motion {
namespace {

constexpr auto door_class = L"BP_CarPart_Door_Base_C";
constexpr auto empty_door_class = L"BP_CarPart_EmptyDoor_C";
constexpr auto slot_class = L"BP_CarPart_Interactive_C";
constexpr auto take_seat = L"BndEvt__Highlight_EnterDoor_K2Node_ComponentBoundEvent_0_"
						   L"OnHighlightInteract__DelegateSignature";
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

bool is_a(API::UObject *object, const wchar_t *name)
{
	for(auto type = (API::UStruct *)object->get_class(); type; type = type->get_super()) {
		if(type->get_fname()->to_string() == name) {
			return true;
		}
	}
	return false;
}

API::UObject *part(API::UObject *owner, const wchar_t *name)
{
	const auto data = owner->get_property_data<API::UObject *>(name);
	return data && alive(*data) ? *data : nullptr;
}

API::UObject *door_in(API::UObject *slot)
{
	if(!slot) {
		return nullptr;
	}
	EngineCall item{slot, L"GetItemActor"};
	item.run();
	const auto actor = item.get<API::UObject *>(L"ReturnValue");
	return alive(actor) && is_a(actor, door_class) ? actor : nullptr;
}

float distance_to(API::UObject *component, const glm::vec3 &point)
{
	EngineCall call{component, L"GetClosestPointOnCollision"};
	call.set(L"Point", point).run();
	const float distance = call.get<float>(L"ReturnValue", -1.0f);
	return distance < 0.0f ? std::numeric_limits<float>::infinity() : distance;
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
	auto owner = alive(highlight) ? highlight->get_outer() : nullptr;
	if(!alive(owner)) {
		return Place::none;
	}
	if(owner == car) {
		const bool entrance = holds(car, L"Highlight_EnterDoor", highlight);
		m_target = {door_in(part(car, L"SLOT_FrontLeftDoor")), driver_door, entrance};
		return entrance										 ? Place::entrance
			   : holds(car, L"Highlight_ExitDoor", highlight) ? Place::inside
															 : Place::none;
	}
	if(is_a(owner, slot_class)) {
		owner = door_in(part(owner, L"SlotSceneComponent"));
	}
	if(!owner || !is_a(owner, door_class)) {
		return Place::none;
	}
	m_target = {owner, door_of(owner), is_a(owner, empty_door_class)};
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
	m_car = car;
	m_place = place_of(highlight, car);
	report(highlight);
	m_click_limit = m_place == Place::other ? 0.0f : std::numeric_limits<float>::infinity();
	if(m_place != Place::driver && m_place != Place::inside) {
		return;
	}
	if(const auto own = m_place == Place::driver ? part(m_target.owner, L"Highlight") : nullptr) {
		highlight = own;
	}
	const float brief = duration(highlight, L"GetShortDuration");
	const float full = duration(highlight, L"GetLongDuration");
	if(full > 0.0f && full > brief) {
		m_click_limit = (std::max(brief, 0.0f) + full) * 0.5f;
	}
}

CarDoor::Target CarDoor::reach(const glm::vec3 &point, float distance, UObject *car, bool in_car)
{
	Target found{};
	if(!alive(car)) {
		return found;
	}
	m_car = car;
	if(in_car) {
		for(const auto name : {L"UICollision_ExitHandle", L"UICollision_ExitHandle2"}) {
			const auto handle = part(car, name);
			if(handle && distance_to(handle, point) < distance) {
				return {door_in(part(car, L"SLOT_FrontLeftDoor")), driver_door};
			}
		}
	}
	for(const auto name : {L"SLOT_FrontLeftDoor", L"SLOT_FrontRightDoor", L"SLOT_RearLeftDoor",
						   L"SLOT_RearRightDoor", L"SLOT_Trunk"}) {
		const auto door = door_in(part(car, name));
		if(in_car && (!door || (door_of(door) == driver_door && !is_open(driver_door)))) {
			continue;
		}
		const auto mesh = door && !is_a(door, empty_door_class) ? part(door, L"MainMesh") : nullptr;
		const float away = mesh ? distance_to(mesh, point) : distance;
		if(away < distance) {
			distance = away;
			found = {door, door_of(door)};
		}
	}
	return found;
}

bool CarDoor::find_manager()
{
	if(!alive(m_manager)) {
		const auto type = API::get()->find_uobject<API::UClass>(car_manager_class);
		m_manager = type ? type->get_first_object_matching(false) : nullptr;
	}
	return alive(m_manager);
}

bool CarDoor::is_open(int door)
{
	if(!find_manager()) {
		return false;
	}
	EngineCall state{m_manager, L"GetDoorState"};
	state.set(L"Door", (uint8_t)door);
	return state.run() && state.get<uint8_t>(L"Open") != 0;
}

bool CarDoor::prepare(Target &target)
{
	const bool open = is_open(target.door);
	const bool empty = alive(target.owner) && is_a(target.owner, empty_door_class);
	target.seat = target.seat && alive(m_car) && (open || empty);
	target.wish = target.seat ? Wish::seat : open ? Wish::close : Wish::open;
	return open;
}

void CarDoor::apply(const Target &target)
{
	m_pending = target;
}

void CarDoor::run()
{
	const auto [owner, door, seat, wish] = std::exchange(m_pending, Target{});
	if(door < 0) {
		return;
	}
	if(!find_manager()) {
		API::get()->log_error("[Door] car manager not found");
		return;
	}
	EngineCall locked{m_manager, L"Car Parts Disabled"};
	if(locked.run() && locked.get<uint8_t>(L"Disabled")) {
		API::get()->log_info("[Door] doors are locked by the game");
		return;
	}
	if(wish == Wish::seat) {
		const bool done = EngineCall{m_car, take_seat}.run();
		API::get()->log_info("[Door] grip took the seat, done %d", done);
		return;
	}
	const bool open = wish == Wish::open;
	if(is_open(door) == open) {
		API::get()->log_info("[Door] door %d is already %s", door, open ? "open" : "closed");
		return;
	}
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
	m_highlight = m_manager = m_car = nullptr;
	m_target = m_pending = {};
	m_place = Place::none;
}

} // namespace motion
