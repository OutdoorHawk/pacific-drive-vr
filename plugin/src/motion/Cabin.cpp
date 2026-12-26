#include "motion/Cabin.hpp"

#include <algorithm>
#include <utility>

#include "motion/EngineCall.hpp"

using uevr::API;

namespace motion {
namespace {

constexpr auto car_manager_class =
	L"ManagerBlueprintGeneratedClass /Game/Systems/Managers/BP_CarManager.BP_CarManager_C";
constexpr auto key_pressed = L"BndEvt__Highlight_Key_K2Node_ComponentBoundEvent_9_"
							 L"OnHighlightInteract__DelegateSignature";
constexpr auto key_released = L"BndEvt__Highlight_Key_K2Node_ComponentBoundEvent_10_"
							  L"OnHighlightInteract__DelegateSignature";
constexpr auto key_completed = L"BndEvt__Highlight_Key_K2Node_ComponentBoundEvent_12_"
							   L"OnHighlightInteract__DelegateSignature";
constexpr auto lights_used = L"BndEvt__Highlight_Wiperblades_K2Node_ComponentBoundEvent_2_"
							 L"OnHighlightInteract__DelegateSignature";
constexpr auto wipers_used = L"BndEvt__Highlight_Handle_K2Node_ComponentBoundEvent_3_"
							 L"OnHighlightInteract__DelegateSignature";

constexpr float key_off = -150.0f;
constexpr float key_on = -30.0f;
constexpr float target_keep = 1.0f;
constexpr float stalk_radius = 1.4f;
constexpr float stalk_from = 0.35f;

bool alive(API::UObject *object)
{
	return object && API::UObjectHook::exists(object);
}

API::UObject *property(API::UObject *object, const wchar_t *name)
{
	const auto data = object ? object->get_property_data<API::UObject *>(name) : nullptr;
	return data && alive(*data) ? *data : nullptr;
}

glm::vec3 vector(API::UObject *object, const wchar_t *function)
{
	EngineCall call{object, function};
	call.run();
	return call.get<glm::vec3>(L"ReturnValue");
}

Basis axes_of(API::UObject *component)
{
	return {vector(component, L"GetForwardVector"), vector(component, L"GetRightVector"),
			vector(component, L"GetUpVector")};
}

bool same(const Rotator &a, const Rotator &b)
{
	return std::abs(wrap_degrees(a.pitch - b.pitch)) + std::abs(wrap_degrees(a.yaw - b.yaw)) +
			   std::abs(wrap_degrees(a.roll - b.roll)) <
		   0.003f;
}

} // namespace

Basis Cabin::car_axes() const
{
	return {vector(m_car, L"GetActorForwardVector"), vector(m_car, L"GetActorRightVector"),
			vector(m_car, L"GetActorUpVector")};
}

int Cabin::manager_state(const wchar_t *function, const wchar_t *parameter) const
{
	EngineCall call{m_manager, function};
	return call.run() ? (int)call.get<uint8_t>(parameter) : -1;
}

void Cabin::tick(UObject *car, bool in_car, float delta)
{
	if(car != m_car) {
		forget();
		m_car = car;
	}
	if(!in_car || !alive(m_car)) {
		release_all();
		run_actions();
		m_cranking = false;
		m_search = 0.0f;
		m_near[0] = m_near[1] = -1;
		for(auto &control : m_controls) {
			control.ready = false;
		}
		return;
	}
	m_search -= delta;
	if(m_search <= 0.0f) {
		m_search = 1.0f;
		if(!alive(m_manager)) {
			const auto type = API::get()->find_uobject<API::UClass>(car_manager_class);
			m_manager = type ? type->get_first_object_matching(false) : nullptr;
		}
		for(auto &control : m_controls) {
			if(control.hand < 0) {
				find(control);
			}
		}
	}
	const bool manager = alive(m_manager);
	m_ignition = manager ? manager_state(L"GetCarIgnitionState", L"CarIgnitionState") : -1;
	m_gear = manager ? manager_state(L"GetCarGearBoxState", L"CarGearBoxReturn") : -1;
	run_actions();
	crank(delta);
}

void Cabin::find(Control &control)
{
	auto owner = m_car;
	if(control.kind == Kind::shifter) {
		EngineCall call{m_car, L"GetGearboxActor"};
		call.run();
		owner = call.get<UObject *>(L"GearboxActor");
	}
	const auto before = control.mesh;
	const bool was_ready = control.ready;
	control.owner = alive(owner) ? owner : nullptr;
	control.mesh = property(control.owner, control.mesh_name);
	control.area = property(control.owner, control.area_name);
	control.highlight = property(control.owner, control.highlight_name);
	control.ready = control.mesh && control.area && control.highlight;
	if(!control.ready) {
		if(was_ready) {
			API::get()->log_info("[Cabin] %s is gone", control.title);
		}
		return;
	}
	EngineCall active{control.highlight, L"IsActive"};
	control.active = active.run() && active.get<uint8_t>(L"ReturnValue");
	if(was_ready && before == control.mesh) {
		return;
	}
	control.wrote = false;
	control.handle = {};
	if(control.kind != Kind::key) {
		EngineCall bounds{control.mesh, L"GetLocalBounds"};
		bounds.run();
		const auto low = bounds.get<glm::vec3>(L"Min"), high = bounds.get<glm::vec3>(L"Max");
		const auto middle = (low + high) * 0.5f;
		control.handle = control.stalk()
							 ? stalk_segment(low, high, stalk_radius, stalk_from)
							 : Segment{middle, {middle.x, middle.y, high.z - 2.0f}};
	}
	const auto &[low, high] = control.handle;
	API::get()->log_info("[Cabin] %s found, active %d, grip %.1f %.1f %.1f to %.1f %.1f %.1f",
						 control.title, control.active, low.x, low.y, low.z, high.x, high.y, high.z);
}

bool Cabin::read(Control &control)
{
	if(!control.ready || !alive(control.mesh) || !alive(control.area)) {
		control.ready = false;
		control.hand = -1;
		return false;
	}
	const auto relative = control.mesh->get_property_data<Rotator>(L"RelativeRotation");
	if(!relative) {
		return false;
	}
	if(!control.wrote || !same(*relative, control.written)) {
		control.game = *relative;
		control.wrote = false;
	}
	control.origin = vector(control.mesh, L"K2_GetComponentLocation");
	control.axes = axes_of(control.mesh);
	control.hinge.parent = inverted(from_rotator(*relative)).attached_to(control.axes);
	return true;
}

glm::vec3 Cabin::nearest(const Control &control, const glm::vec3 &point) const
{
	if(control.kind == Kind::key) {
		return vector(control.area, L"K2_GetComponentLocation");
	}
	return nearest_on_segment(point, control.origin + control.axes.to_world(control.handle.low),
							  control.origin + control.axes.to_world(control.handle.high));
}

void Cabin::grab(Control &control, int hand, const CabinHand &state)
{
	control.hand = hand;
	control.hinge.rest = control.game;
	control.hinge.roll = control.stalk();
	control.hinge.point =
		control.axes.to_local(nearest(control, state.grip) - control.origin);
	if(control.kind == Kind::key) {
		control.hinge.point.y = control.hinge.point.z = 0.0f;
		control.mount = control.hinge.parent.relative_to(car_axes());
	}
	control.start = control.hinge.parent.to_local(state.grip - control.origin);
	control.start_basis = state.basis.relative_to(control.hinge.parent);
	control.hand_basis =
		control.kind == Kind::key ? state.basis : state.basis.relative_to(control.axes);
	control.pinch = state.pinch;
	control.flick = {};
	control.gate = {};
	control.key.grab((control.game.roll - key_off) / (key_on - key_off));
	m_pulse[hand] = 0.8f;
	API::get()->log_info("[Cabin] hand %d took %s, rotation %.1f %.1f %.1f, ignition %d, gear %d",
						 hand, control.title, control.game.pitch, control.game.yaw,
						 control.game.roll, m_ignition, m_gear);
}

void Cabin::release(Control &control)
{
	if(control.hand < 0) {
		return;
	}
	m_pulse[control.hand] = 0.3f;
	control.hand = -1;
	if(control.kind == Kind::key && control.key.pressed) {
		control.key.pressed = false;
		m_actions.push_back(key_released);
	}
	if(control.wrote && alive(control.mesh)) {
		write(control, control.game);
		control.wrote = false;
	}
}

void Cabin::release_all()
{
	for(auto &control : m_controls) {
		release(control);
	}
	m_near[0] = m_near[1] = -1;
}

void Cabin::forget()
{
	for(auto &control : m_controls) {
		control.hand = -1;
		control.ready = control.wrote = false;
		control.owner = control.mesh = control.area = control.highlight = nullptr;
	}
	m_car = m_manager = nullptr;
	m_ignition = m_gear = m_shift_from = -1;
	m_near[0] = m_near[1] = -1;
	m_search = 0.0f;
	m_cranking = false;
	m_actions.clear();
}

void Cabin::write(Control &control, const Rotator &rotation)
{
	EngineCall call{control.mesh, L"K2_SetRelativeRotation"};
	call.set(L"NewRotation", rotation).set(L"bTeleport", (uint8_t)1);
	call.run();
	const auto relative = control.mesh->get_property_data<Rotator>(L"RelativeRotation");
	control.written = relative ? *relative : rotation;
	control.wrote = true;
}

void Cabin::drive(Control &control, const CabinHand &state, const CabinTuning &tuning, float delta)
{
	auto &hinge = control.hinge;
	auto rotation = hinge.rest;
	if(control.kind == Kind::key) {
		const auto lock = control.mount.attached_to(car_axes());
		const float twist = twist_degrees(control.start_basis, state.basis.relative_to(lock));
		const auto action = control.key.update(twist, tuning.key_turn, m_ignition);
		if(action != KeyAction::none) {
			m_actions.push_back(action == KeyAction::release ? key_released : key_pressed);
			m_cranking = action == KeyAction::press;
			m_crank_time = 0.0f;
			m_crank_length = -1.0f;
			m_pulse[control.hand] = 0.6f;
			API::get()->log_info("[Cabin] key action %d at %.2f, ignition %d", (int)action,
								 control.key.progress, m_ignition);
		}
		rotation.roll = key_off + (key_on - key_off) * control.key.progress;
		write(control, rotation);
		control.axes = from_rotator(rotation).attached_to(hinge.parent);
		control.hand_basis = state.basis;
		control.pinch = state.pinch;
		return;
	}

	const auto moved =
		hinge.parent.to_world(hinge.parent.to_local(state.grip - control.origin) - control.start);
	const auto step = hinge.step();
	const float lever = glm::length(step);
	if(control.kind == Kind::shifter) {
		if(lever < 0.05f) {
			return;
		}
		rotation.pitch = std::clamp(hinge.rest.pitch + glm::dot(moved, step) / (lever * lever),
									ShiftGate::park, ShiftGate::drive);
		if(control.gate.update(rotation.pitch, m_gear, delta)) {
			m_shift_from = m_gear;
			m_pulse[control.hand] = 0.9f;
			API::get()->log_info("[Cabin] shift from %d at %.1f", m_gear, rotation.pitch);
		}
	} else {
		m_up = vector(m_car, L"GetActorUpVector");
		const float rise = glm::dot(step, m_up);
		const bool follows = std::abs(rise) > 0.08f;
		const float shift = glm::dot(moved, m_up);
		if(control.flick.update(shift, tuning.stalk_travel)) {
			m_actions.push_back(control.kind == Kind::lights ? lights_used : wipers_used);
			m_pulse[control.hand] = 0.9f;
			API::get()->log_info("[Cabin] %s used, shift %.1f, follows %d", control.title, shift,
								 follows);
		}
		if(!follows) {
			return;
		}
		rotation = hinge.turned(std::clamp(shift / rise, -15.0f, 15.0f));
	}
	write(control, rotation);
	control.axes = hinge.axes(rotation);
}

void Cabin::view(const CabinHand (&hands)[2], const CabinTuning &tuning, float delta)
{
	m_stalk_hand = tuning.stalk_hand;
	if(!tuning.enabled) {
		release_all();
		return;
	}
	for(auto &control : m_controls) {
		if(control.ready && !read(control)) {
			continue;
		}
		if(control.hand < 0 || !control.ready) {
			continue;
		}
		const auto &state = hands[control.hand];
		if(!state.down) {
			release(control);
		} else {
			drive(control, state, tuning, delta);
		}
	}
	for(int i = 0; i < 2; ++i) {
		const int before = m_near[i];
		m_near[i] = -1;
		if(!hands[i].free || holds(i)) {
			continue;
		}
		std::array<float, wheel_target + 1> distances;
		distances.fill(out_of_reach);
		distances[wheel_target] = hands[i].wheel;
		for(int c = 0; c < wheel_target; ++c) {
			const auto &control = m_controls[c];
			if(!usable(control) || control.hand >= 0) {
				continue;
			}
			const float distance =
				std::min(glm::length(nearest(control, hands[i].grip) - hands[i].grip),
						 glm::length(nearest(control, hands[i].tip) - hands[i].tip));
			if(distance < tuning.reach) {
				distances[c] = distance;
			}
		}
		m_near[i] = nearest_target(distances, before, target_keep);
		if(near_control(i) && hands[i].pressed) {
			grab(m_controls[m_near[i]], i, hands[i]);
			m_near[i] = -1;
		} else if(near_control(i) && m_near[i] != before) {
			m_pulse[i] = std::max(m_pulse[i], 0.25f);
		}
	}
}

void Cabin::run_actions()
{
	if(!alive(m_car)) {
		m_actions.clear();
		m_shift_from = -1;
		return;
	}
	const auto actions = std::exchange(m_actions, {});
	for(const auto action : actions) {
		EngineCall{m_car, action}.run();
	}
	if(m_shift_from >= 0) {
		EngineCall{m_car, L"ToggleGearBoxState"}
			.set(L"New State", (uint8_t)m_shift_from)
			.set(L"Force No Anim", (uint8_t)0)
			.run();
		m_shift_from = -1;
	}
}

void Cabin::crank(float delta)
{
	const auto &key = m_controls[0];
	if(!m_cranking) {
		return;
	}
	if(key.hand < 0 || !key.key.pressed || m_ignition == 2) {
		m_cranking = false;
		return;
	}
	if(m_crank_length < 0.0f) {
		const auto length = alive(key.highlight)
								? key.highlight->get_property_data<float>(L"CustomLongDuration")
								: nullptr;
		m_crank_length = length ? std::clamp(*length, 0.0f, 20.0f) : 1.5f;
		API::get()->log_info("[Cabin] starter for %.1f s, ignition %d", m_crank_length, m_ignition);
	}
	m_crank_time += delta;
	if(m_crank_time < m_crank_length || m_ignition != 1) {
		return;
	}
	m_cranking = false;
	EngineCall{m_car, key_completed}.run();
	m_pulse[key.hand] = 1.0f;
	API::get()->log_info("[Cabin] engine started after %.1f s", m_crank_time);
}

const Cabin::Control *Cabin::held_by(int hand) const
{
	for(const auto &control : m_controls) {
		if(control.hand == hand) {
			return &control;
		}
	}
	return nullptr;
}

bool Cabin::usable(const Control &control) const
{
	const bool known = control.kind == Kind::key		? m_ignition >= 0
					   : control.kind == Kind::shifter ? m_gear >= 0
													   : true;
	return control.ready && control.active && known;
}

bool Cabin::owns(UObject *highlight) const
{
	return highlight && std::ranges::any_of(m_controls, [&](const Control &control) {
		return control.highlight == highlight && usable(control);
	});
}

float Cabin::take_pulse(int hand)
{
	return std::exchange(m_pulse[hand], 0.0f);
}

bool Cabin::pose(int hand, glm::vec3 &position, Basis &basis) const
{
	const auto control = held_by(hand);
	if(!control) {
		return false;
	}
	position = control->origin + control->axes.to_world(control->hinge.point);
	if(control->kind == Kind::key) {
		basis = control->hand_basis;
		position -= basis.to_world(control->pinch);
	} else {
		basis = control->hand_basis.attached_to(control->axes);
	}
	if(control->stalk()) {
		position += control->hinge.parent.x * m_stalk_hand;
	}
	return true;
}

std::string Cabin::status() const
{
	std::string found;
	for(const auto &control : m_controls) {
		if(control.ready) {
			found += (found.empty() ? "" : ", ") + std::string{control.title};
		}
	}
	return found.empty() ? "не найдены" : found;
}

} // namespace motion
