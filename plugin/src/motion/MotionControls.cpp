#include "motion/MotionControls.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>

#include "imgui.h"
#include "motion/EngineCall.hpp"
#include "motion/StationView.hpp"
#include "motion/StillPanel.hpp"

using uevr::API;

namespace motion {
namespace {

constexpr auto wheel_class_name =
	L"BlueprintGeneratedClass "
	L"/Game/Gameplay/Inventory/Items/Car/Cosmetic/Steering_Wheel/"
	L"BP_CarPart_SteeringWheel_Base.BP_CarPart_SteeringWheel_Base_C";
constexpr auto manager_class_name =
	L"ManagerBlueprintGeneratedClass "
	L"/Game/Systems/Managers/BP_HighlightManager.BP_HighlightManager_C";
constexpr auto widget_library_name =
	L"BFL_Widget_Utils_C /Game/UI/System/Utility/BFL_Widget_Utils.Default__BFL_Widget_Utils_C";
constexpr auto glove_material = L"/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial";
constexpr auto pointer_material =
	L"/Engine/EngineDebugMaterials/M_SimpleUnlitTranslucent.M_SimpleUnlitTranslucent";

const glm::vec4 beam_idle{0.10f, 0.45f, 0.60f, 0.35f};
const glm::vec4 beam_hit{1.00f, 0.75f, 0.15f, 0.80f};

struct alignas(16) Transform
{
	float rotation[4]{0.0f, 0.0f, 0.0f, 1.0f};
	float translation[4]{};
	float scale[4]{1.0f, 1.0f, 1.0f, 0.0f};
};

struct ArrayView
{
	const void *data{};
	int32_t count{};
	int32_t capacity{};

	ArrayView() = default;
	template <typename T>
	explicit ArrayView(const std::vector<T> &v)
		: data(v.data()), count((int32_t)v.size()), capacity((int32_t)v.size())
	{
	}
};

struct SoftObject
{
	int32_t index{-1};
	int32_t serial{0};
	int32_t tag{0};
	int32_t padding{0};
	API::FName path{};
	ArrayView sub_path{};
};
static_assert(sizeof(SoftObject) == 0x28);

const UEVR_VRData *vr()
{
	return API::get()->param()->vr;
}

glm::vec3 vec(const UEVR_Vector3f &v)
{
	return {v.x, v.y, v.z};
}

UEVR_InputSourceHandle source(int hand)
{
	return hand == 0 ? vr()->get_left_joystick_source() : vr()->get_right_joystick_source();
}

glm::vec3 component_vector(API::UObject *component, const wchar_t *function)
{
	EngineCall call{component, function};
	call.run();
	return call.get<glm::vec3>(L"ReturnValue");
}

API::UObject *object_property(API::UObject *object, const wchar_t *name)
{
	const auto data = object ? object->get_property_data<API::UObject *>(name) : nullptr;
	return data ? *data : nullptr;
}

void box_mesh(std::vector<glm::vec3> &p, std::vector<glm::vec3> &n, std::vector<int32_t> &t,
			  int sides)
{
	for(int i = 0; i < sides; ++i) {
		const float a = glm::two_pi<float>() * i / sides;
		const glm::vec3 normal{0.0f, std::cos(a), std::sin(a)};
		p.push_back({0.0f, normal.y, normal.z});
		p.push_back({1.0f, normal.y, normal.z});
		n.push_back(normal);
		n.push_back(normal);
		const int b = i * 2, c = ((i + 1) % sides) * 2;
		t.insert(t.end(), {b, b + 1, c, c, b + 1, c + 1});
		t.insert(t.end(), {b, c, b + 1, c, c + 1, b + 1});
	}
}

void sphere_mesh(std::vector<glm::vec3> &p, std::vector<glm::vec3> &n, std::vector<int32_t> &t)
{
	constexpr int rings = 8, segments = 12;
	for(int r = 0; r <= rings; ++r) {
		const float v = glm::pi<float>() * r / rings;
		for(int s = 0; s <= segments; ++s) {
			const float u = glm::two_pi<float>() * s / segments;
			const glm::vec3 q{std::sin(v) * std::cos(u), std::sin(v) * std::sin(u), std::cos(v)};
			p.push_back(q);
			n.push_back(q);
		}
	}
	for(int r = 0; r < rings; ++r) {
		for(int s = 0; s < segments; ++s) {
			const int a = r * (segments + 1) + s, b = a + segments + 1;
			t.insert(t.end(), {a, b, a + 1, a + 1, b, b + 1});
			t.insert(t.end(), {a, a + 1, b, a + 1, b + 1, b});
		}
	}
}

} // namespace

MotionControls &MotionControls::get()
{
	static MotionControls instance;
	return instance;
}

bool MotionControls::alive(UObject *object)
{
	return object && API::UObjectHook::exists(object);
}

void MotionControls::read_controllers()
{
	const auto grip = vr()->get_action_handle("/actions/default/in/Grip");
	const auto trigger = vr()->get_action_handle("/actions/default/in/Trigger");
	const bool squeezed[2]{
		vr()->is_action_active(vr()->get_action_handle("/actions/default/in/AButtonTouchRight"),
							   source(0)),
		vr()->is_action_active(vr()->get_action_handle("/actions/default/in/AButtonTouchLeft"),
							   source(1))};
	if(!m_separate_grip && (squeezed[0] || squeezed[1])) {
		m_separate_grip = true;
		API::get()->log_info("[Motion] separate grip binding is in use");
	}
	for(int i = 0; i < 2; ++i) {
		auto &hand = m_hands[i];
		const auto index =
			i == 0 ? vr()->get_left_controller_index() : vr()->get_right_controller_index();
		vr()->get_grip_pose(index, (UEVR_Vector3f *)&hand.grip_position,
							(UEVR_Quaternionf *)&hand.grip_rotation);
		vr()->get_aim_pose(index, (UEVR_Vector3f *)&hand.aim_position,
						   (UEVR_Quaternionf *)&hand.aim_rotation);
		tuning(i).apply(hand.grip_position, hand.grip_rotation);
		hand.grip_down = m_separate_grip ? squeezed[i] : vr()->is_action_active(grip, source(i));
		hand.trigger_down = vr()->is_action_active(trigger, source(i));
	}
}

HandTuning MotionControls::tuning(int hand) const
{
	return {{settings.hand_pitch, settings.hand_yaw, settings.hand_roll},
			{settings.hand_side, settings.hand_up, settings.hand_forward},
			hand == 0};
}

void MotionControls::update_activity(float delta)
{
	read_controllers();
	bool moved = false;
	for(int i = 0; i < 2; ++i) {
		moved |= glm::length(m_hands[i].grip_position - m_polled[i]) > 0.0002f;
		m_polled[i] = m_hands[i].grip_position;
	}
	m_ever_used |= vr()->is_using_controllers();
	m_idle = moved || m_hands[0].grip_down || m_hands[1].grip_down ? 0.0f : m_idle + delta;
	set_active(settings.enabled && m_ever_used && vr()->is_hmd_active() && m_idle < 10.0f);
}

void MotionControls::set_active(bool active)
{
	if(active == m_active) {
		return;
	}
	m_active = active;
	API::get()->log_info("[Motion] controllers %s", active ? "active" : "inactive");
	if(!active) {
		m_driver.reset();
		m_steering = 0.0f;
		for(auto &hand : m_hands) {
			hand.shoulder_blocked = hand.near_wheel = false;
			hand.pull = {};
			show(hand.component, false);
			show(hand.beam.component, false);
			show(hand.dot.component, false);
		}
		m_pointer.reset();
		m_cabin.release_all();
		m_click_blocked = false;
	}
}

ViewSpace MotionControls::view_space(const glm::vec3 &location, const Rotator &rotation) const
{
	UEVR_Vector3f origin{};
	glm::quat offset{1.0f, 0.0f, 0.0f, 0.0f};
	vr()->get_standing_origin(&origin);
	vr()->get_rotation_offset((UEVR_Quaternionf *)&offset);
	return ViewSpace::make(location, rotation, offset, vec(origin), m_scale,
						   vr()->is_decoupled_pitch_enabled());
}

void MotionControls::on_tick(UObject *car, bool in_car, float delta)
{
	m_delta = std::clamp(delta, 0.0005f, 0.1f);
	m_blend_delta = m_finger_delta = m_cabin_delta = m_door_delta = m_delta;

	if(car != m_car) {
		m_car = car;
		m_wheel_mesh = m_wheel_owner = nullptr;
		m_wheel_ready = false;
		m_highlight_manager = m_highlight = nullptr;
		m_trace_function = nullptr;
		m_driver.reset();
		EngineCall::forget();
		if(alive(m_actor)) {
			EngineCall{m_actor, L"K2_DestroyActor"}.run();
		}
		m_actor = nullptr;
		m_actor_retry = 1.0f;
		m_door.forget();
		ScriptFrame::forget();
	}
	if(in_car != m_in_car) {
		m_in_car = in_car;
		m_wheel_search = 0.0f;
		m_driver.reset();
		API::get()->log_info("[Motion] in car: %d", in_car);
	}

	update_activity(m_delta);
	m_cabin.tick(car, in_car, m_delta);
	auto &item = HandItem::get();
	item.tick(m_active && item_in_hand(), settings.item(item.name()), m_scale / 100.0f,
			  m_delta);
	m_lookup_time -= m_delta;
	m_lookup = m_lookup_time <= 0.0f;
	if(m_lookup) {
		m_lookup_time = 1.0f;
	}
	m_door.run();
	const bool menu_was_open = m_menu_open;
	m_menu_open = menu_visible();
	update_panel(menu_was_open);
	if(!m_active) {
		return;
	}
	if(item.held()) {
		read_controllers();
		item.aim(item_pose(m_space));
	}

	update_pointer(m_delta);
	hook_trace();
	m_wheel_search -= m_delta;
	if(m_in_car && m_wheel_search <= 0.0f && !m_driver.held()) {
		m_wheel_search = 1.0f;
		find_wheel(m_head);
	}
	m_actor_retry -= m_delta;
	if(m_actor_retry <= 0.0f && !ensure_actor()) {
		m_actor_retry = 3.0f;
	}
	log_state(m_delta);
}

API::UObject *MotionControls::wheel_on_car(UObject *&owner)
{
	const auto slot = object_property(m_car, L"SLOT_Cosmetic_SteeringWheel");
	if(!alive(slot)) {
		return nullptr;
	}
	EngineCall count{slot, L"GetNumChildrenComponents"};
	count.run();
	const int children = std::min(count.get<int32_t>(L"ReturnValue"), 32);
	for(int i = 0; i < children; ++i) {
		EngineCall child{slot, L"GetChildComponent"};
		child.set(L"ChildIndex", i).run();
		const auto component = child.get<UObject *>(L"ReturnValue");
		const auto actor = alive(component) ? component->get_outer() : nullptr;
		const auto mesh = alive(actor) && actor != m_car ? object_property(actor, L"MainMesh") : nullptr;
		if(alive(mesh)) {
			owner = actor;
			return mesh;
		}
	}
	return nullptr;
}

API::UObject *MotionControls::wheel_near(const glm::vec3 &point, UObject *&owner)
{
	const auto type = API::get()->find_uobject<API::UClass>(
		L"Class /Script/Engine.StaticMeshComponent");
	const API::FName wanted{L"MainMesh"};
	UObject *mesh{};
	float best = 200.0f;
	for(const auto candidate : type ? type->get_objects_matching(false) : std::vector<UObject *>{}) {
		const auto name = candidate->get_fname();
		if(name->comparison_index != wanted.comparison_index || !alive(candidate)) {
			continue;
		}
		const auto actor = candidate->get_outer();
		if(!alive(actor) || actor->get_class()->get_fname()->to_string().find(L"SteeringWheel") ==
								std::wstring::npos) {
			continue;
		}
		const float distance =
			glm::length(component_vector(candidate, L"K2_GetComponentLocation") - point);
		if(distance < best) {
			best = distance;
			mesh = candidate;
			owner = actor;
		}
	}
	return mesh;
}

void MotionControls::update_panel(bool menu_was_open)
{
	auto &panel = StillPanel::get();
	const bool hand_aim =
		m_active && m_trace_hooked && (m_in_car ? settings.pointer_car : settings.foot_hand);
	panel.still = m_menu_open ? settings.still_menu : settings.still_hud && hand_aim;
	panel.angle = settings.still_angle;
	if(m_menu_open && !menu_was_open) {
		panel.recenter = true;
	}
	panel.tick(m_delta);
}

void MotionControls::find_wheel(const glm::vec3 &near_point)
{
	UObject *mesh = object_property(m_car, L"SM_IntroCar_SteeringWheel_01");
	UObject *owner = mesh ? m_car : nullptr;
	if(!mesh) {
		const auto type = API::get()->find_uobject<API::UClass>(wheel_class_name);
		float best = 200.0f;
		for(const auto candidate :
			type ? type->get_objects_matching(false) : std::vector<UObject *>{}) {
			const auto candidate_mesh =
				alive(candidate) ? object_property(candidate, L"MainMesh") : nullptr;
			if(!alive(candidate_mesh)) {
				continue;
			}
			const float distance = glm::length(
				component_vector(candidate_mesh, L"K2_GetComponentLocation") - near_point);
			if(distance < best) {
				best = distance;
				mesh = candidate_mesh;
				owner = candidate;
			}
		}
	}
	const char *source = "class";
	if(!mesh) {
		source = "car";
		mesh = wheel_on_car(owner);
	}
	if(!mesh && ++m_wheel_misses % 4 == 2) {
		source = "search";
		mesh = wheel_near(near_point, owner);
		if(!mesh) {
			API::get()->log_info("[Motion] steering wheel not found, attempt %d", m_wheel_misses);
		}
	}
	if(mesh == m_wheel_mesh || (!mesh && alive(m_wheel_mesh))) {
		return;
	}
	m_wheel_misses = 0;
	m_wheel_mesh = mesh;
	m_wheel_owner = owner;
	m_wheel_ready = false;
	m_written_roll = std::nanf("");
	m_driver.reset();
	if(!mesh) {
		API::get()->log_info("[Motion] steering wheel not found");
		return;
	}

	EngineCall bounds{mesh, L"GetLocalBounds"};
	if(!bounds.run()) {
		API::get()->log_error("[Motion] GetLocalBounds is not available");
		return;
	}
	const auto lo = bounds.get<glm::vec3>(L"Min"), hi = bounds.get<glm::vec3>(L"Max");
	const float measured =
		std::max({std::abs(lo.y), std::abs(hi.y), std::abs(lo.z), std::abs(hi.z)});
	const bool plausible = measured > 8.0f && measured < 40.0f;
	const float extent = plausible ? measured : 18.0f;
	m_wheel.shape = {extent - 1.6f, 0.0f, plausible ? lo.x : -1.6f, plausible ? hi.x : 1.6f};
	m_wheel_ready = true;
	API::get()->log_info("[Motion] wheel by %s %ls min %.1f %.1f %.1f max %.1f %.1f %.1f", source,
						 mesh->get_full_name().c_str(), lo.x, lo.y, lo.z, hi.x, hi.y, hi.z);
}

bool MotionControls::read_wheel()
{
	if(!m_in_car || !m_wheel_ready || !alive(m_wheel_mesh)) {
		return false;
	}
	const auto relative = m_wheel_mesh->get_property_data<glm::vec3>(L"RelativeRotation");
	if(!relative) {
		return false;
	}
	m_wheel.roll = relative->z;
	if(!(std::abs(wrap_degrees(m_wheel.roll - m_written_roll)) <= 0.001f)) {
		m_game_roll = m_wheel.roll;
	}
	m_wheel.center = component_vector(m_wheel_mesh, L"K2_GetComponentLocation");
	m_wheel.axes = {component_vector(m_wheel_mesh, L"GetForwardVector"),
					component_vector(m_wheel_mesh, L"GetRightVector"),
					component_vector(m_wheel_mesh, L"GetUpVector")};
	m_wheel.scale = std::abs(component_vector(m_wheel_mesh, L"K2_GetComponentScale").y);
	if(m_wheel.scale < 0.01f) {
		m_wheel.scale = 1.0f;
	}

	const bool driver_on_plus_x = glm::dot(m_wheel.axes.x, m_head - m_wheel.center) > 0.0f;
	m_wheel.shape.rim_x =
		driver_on_plus_x ? m_wheel.shape.max_x - 1.6f : m_wheel.shape.min_x + 1.6f;

	if(!m_driver.driving()) {
		m_direction = driver_on_plus_x ? -1.0f : 1.0f;
		const auto steering = m_car->get_property_data<float>(L"SteeringWheelRotationCurrent");
		if(steering && std::abs(*steering) > 0.2f && std::abs(m_game_roll) > 2.0f) {
			m_direction = *steering * m_game_roll > 0.0f ? 1.0f : -1.0f;
		}
	}
	return true;
}

float MotionControls::wheel_reach(int hand) const
{
	const bool pointing_elsewhere = alive(m_highlight) && m_pointer.active() == hand &&
									m_highlight->get_outer() != m_wheel_owner &&
									!(door_by_grip() && m_door.target());
	return pointing_elsewhere ? settings.grab_distance * 0.4f : settings.grab_distance;
}

void MotionControls::update_wheel_grips(const ViewSpace &space)
{
	for(int i = 0; i < 2; ++i) {
		auto &hand = m_hands[i];
		if(m_driver.grips[i].held) {
			if(!hand.grip_down) {
				m_driver.release(i);
				haptic(i, 0.02f, 0.3f);
			}
			continue;
		}
		if(m_cabin.holds(i) || m_cabin.near_control(i)) {
			hand.near_wheel = false;
			continue;
		}
		if(!hand.grip_down || hand.grip_pressed) {
			hand.near_wheel = m_wheel.rim_distance(hand.world) < wheel_reach(i);
		}
		if(hand.grip_pressed && hand.near_wheel) {
			m_driver.grab(i, m_wheel, hand.world, space.basis(hand.grip_rotation));
			haptic(i, 0.05f, 0.8f);
			API::get()->log_info("[Motion] hand %d grabbed the wheel at %.0f, roll %.1f", i,
								 m_driver.grips[i].grab_angle, m_driver.roll);
		}
	}
}

void MotionControls::apply_wheel()
{
	if(!m_driver.driving()) {
		m_steering = 0.0f;
		m_written_roll = std::nanf("");
		return;
	}
	const glm::vec3 positions[2]{m_hands[0].world, m_hands[1].world};
	m_driver.update(m_wheel, positions, settings.wheel_lock);
	m_driver.blend_to(m_game_roll, m_blend_delta);
	m_blend_delta = 0.0f;
	m_steering =
		m_driver.held()
			? std::clamp(m_direction * m_driver.roll / settings.wheel_lock, -1.0f, 1.0f)
			: 0.0f;

	const auto relative = m_wheel_mesh->get_property_data<glm::vec3>(L"RelativeRotation");
	glm::vec3 rotation = *relative;
	rotation.z = m_driver.roll;
	EngineCall call{m_wheel_mesh, L"K2_SetRelativeRotation"};
	call.set(L"NewRotation", rotation).set(L"bTeleport", (uint8_t)1);
	call.run();
	m_written_roll = relative->z;
}

void MotionControls::update_cabin(const ViewSpace &space, bool wheel)
{
	CabinHand hands[2];
	for(int i = 0; i < 2; ++i) {
		auto &hand = m_hands[i];
		auto &out = hands[i];
		out.grip = hand.world;
		out.tip = space.point(hand.aim_position);
		out.basis = space.basis(hand.grip_rotation);
		out.pinch = hand.glove.pinch() * (m_scale / 100.0f * settings.hand_size);
		out.down = hand.grip_down && !m_menu_open;
		out.pressed = hand.grip_pressed;
		out.free = m_in_car && !m_menu_open && !m_driver.grips[i].held;
		const float rim = wheel ? m_wheel.rim_distance(out.grip) : out_of_reach;
		if(rim < wheel_reach(i)) {
			out.wheel = std::min(rim, m_wheel.rim_distance(out.tip));
		}
	}
	m_cabin.view(hands,
				 {settings.cabin, settings.control_reach, settings.key_turn, settings.stalk_travel,
				  settings.stalk_hand},
				 m_cabin_delta);
	m_cabin_delta = 0.0f;
	for(int i = 0; i < 2; ++i) {
		const float pulse = m_cabin.take_pulse(i);
		if(pulse > 0.0f) {
			haptic(i, pulse > 0.5f ? 0.05f : 0.02f, pulse);
		}
	}
}

bool MotionControls::door_by_grip() const
{
	return settings.door_grip && m_separate_grip && !m_menu_open;
}

glm::vec3 MotionControls::door_pull_way(const ViewSpace &space, const Hand &hand, bool open) const
{
	if(hand.door.seat) {
		auto way = m_body - hand.grip_position;
		way.y = 0.0f;
		const float length = glm::length(way);
		return length > 0.05f ? way / length : glm::vec3{0.0f, 1.0f, 0.0f};
	}
	EngineCall call{m_car, L"K2_GetActorRotation"};
	call.run();
	const auto way = from_rotator(call.get<Rotator>(L"ReturnValue"))
						 .to_world(door_way((DoorId)hand.door.door, open));
	return space.to_tracking(way);
}

void MotionControls::update_door(const ViewSpace &space)
{
	for(int i = 0; i < 2; ++i) {
		auto &hand = m_hands[i];
		const bool free = door_by_grip() && !m_driver.grips[i].held && !m_cabin.holds(i);
		const bool pressed = hand.grip_pressed && free;
		if(pressed) {
			hand.near_door = m_door.reach(hand.world, settings.control_reach * m_scale / 100.0f,
										  m_car, m_in_car);
			m_pointer.take(i);
		}
		const bool touching = hand.near_door.door >= 0;
		const int pointing = m_pointer.active();
		const bool aimed = free && (touching || (m_door.target() &&
												 (pointing < 0 || (pointing == i && m_pointer.target()))));
		PullAction::Input input{free && hand.grip_down, pressed, aimed, hand.grip_position, {},
								settings.door_pull / 100.0f};
		const bool waiting = !hand.pull.caught;
		if(waiting && aimed && (pressed || hand.pull.wait > 0.0f)) {
			hand.door = touching ? hand.near_door : m_door.current();
			const bool open = m_door.prepare(hand.door);
			input.way = door_pull_way(space, hand, open);
			input.both = hand.door.seat && open;
		}
		const auto event = hand.pull.update(input, m_door_delta);
		if(event != PullAction::Event::none && waiting) {
			API::get()->log_info("[Door] grip caught door %d, hand %d, touching %d, in car %d, wish %d",
								 hand.door.door, i, touching, m_in_car, (int)hand.door.wish);
		}
		if(event == PullAction::Event::caught) {
			haptic(i, 0.02f, 0.4f);
		} else if(event != PullAction::Event::none) {
			if(event == PullAction::Event::reversed) {
				hand.door.wish = CarDoor::Wish::close;
			}
			m_door.apply(hand.door);
			haptic(i, 0.05f, 0.9f);
		}
	}
	m_door_delta = 0.0f;
}

bool MotionControls::grabbed_by_hand(UObject *highlight) const
{
	return m_active && m_in_car && settings.cabin && m_cabin.owns(highlight);
}

void MotionControls::update_pointer(float delta)
{
	const bool wanted =
		m_active && !m_menu_open && (m_in_car ? settings.pointer_car : settings.foot_hand);
	bool usable[2]{};
	for(int i = 0; i < 2; ++i) {
		auto &hand = m_hands[i];
		usable[i] = wanted && !m_driver.grips[i].held && !m_cabin.holds(i);
		const float cosine = std::min(std::abs(glm::dot(hand.aim_rotation, hand.last_aim)), 1.0f);
		const float speed = glm::degrees(2.0f * std::acos(cosine)) / delta;
		hand.last_aim = hand.aim_rotation;
		hand.aim_speed += (speed - hand.aim_speed) * std::min(delta * 12.0f, 1.0f);
	}
	if(HandItem::get().held() && usable[1] && m_hands[1].trigger_down) {
		usable[0] = false;
	}
	usable[0] &= m_in_car;
	const int preferred = settings.pointer_left && m_in_car ? 0 : 1;
	if(!settings.pointer_both && usable[preferred]) {
		usable[1 - preferred] = false;
	}
	const int before = m_pointer.active();
	m_pointer.allow(usable[0], usable[1]);
	if(before < 0) {
		m_pointer.prefer(preferred);
	}
	m_pointer.motion(m_hands[0].aim_speed, m_hands[1].aim_speed, delta);
}

void MotionControls::hold_item(UObject *item, float flat_scale)
{
	HandItem::get().set(item, flat_scale);
}

HandPose MotionControls::item_pose(const ViewSpace &space) const
{
	const auto &hand = m_hands[1];
	const auto tilt = HandTuning{{settings.pointer_pitch, settings.pointer_yaw, 0.0f}, {}, false}.tilt();
	return {space.point(hand.grip_position), space.point(hand.aim_position),
			space.basis(hand.aim_rotation * tilt)};
}

void MotionControls::ray(const ViewSpace &space, int index, glm::vec3 &origin,
						 glm::vec3 &direction) const
{
	const auto &hand = m_hands[index];
	const auto tilt =
		HandTuning{{settings.pointer_pitch, settings.pointer_yaw, 0.0f}, {}, index == 0}.tilt();
	origin = space.point(hand.aim_position);
	direction = space.direction(hand.aim_rotation * tilt * glm::vec3{0.0f, 0.0f, -1.0f});
}

float MotionControls::base_yaw() const
{
	return m_in_car && m_car ? car_yaw() : 0.0f;
}

float MotionControls::car_yaw() const
{
	EngineCall call{m_car, L"K2_GetActorRotation"};
	call.run();
	return call.get<Rotator>(L"ReturnValue").yaw;
}

bool MotionControls::menu_visible()
{
	if(m_lookup && !alive(m_widget_library)) {
		m_widget_library = API::get()->find_uobject(widget_library_name);
	}
	const auto library = m_widget_library;
	const auto controller = API::get()->get_player_controller(0);
	if(!alive(library) || !controller) {
		return false;
	}
	EngineCall call{library, L"IsAnyMenuVisible"};
	call.set(L"__WorldContext", controller);
	call.run();
	return call.get<uint8_t>(L"Return") != 0;
}

void MotionControls::drop_lost_car()
{
	if(!m_car || alive(m_car)) {
		return;
	}
	m_car = m_wheel_mesh = m_wheel_owner = m_highlight = nullptr;
	HandItem::get().drop();
	m_cabin.forget();
	m_door.forget();
	m_in_car = m_wheel_ready = false;
	m_steering = 0.0f;
	m_driver.reset();
	EngineCall::forget();
}

void MotionControls::hook_trace()
{
	if(!alive(m_highlight_manager)) {
		m_trace_function = nullptr;
		m_highlight_manager = nullptr;
		if(!m_lookup) {
			return;
		}
		const auto type = API::get()->find_uobject<API::UClass>(manager_class_name);
		m_highlight_manager = type ? type->get_first_object_matching(false) : nullptr;
		if(!m_highlight_manager) {
			return;
		}
		m_trace_function = m_highlight_manager->get_class()->find_function(L"PerformTrace");
	}
	hook_camera_view();
	hook_scan();
	hook_filter();
}

bool MotionControls::foot_hand() const
{
	return m_active && !m_in_car && settings.foot_hand;
}

bool MotionControls::item_in_hand() const
{
	return settings.item_in_hand || foot_hand();
}

void MotionControls::hook_scan()
{
	if(m_scan_hooked || m_scan_attempts >= 10 || !m_lookup) {
		return;
	}
	++m_scan_attempts;
	const auto trace = API::get()->find_uobject<API::UFunction>(
		L"Function /Script/PenDriverPro.BaseCharacterManager.PlayerEyeTraceMulti");
	m_scan_hooked = trace && trace->hook_ptr(nullptr, &after_scan);
	API::get()->log_info("[Motion] scan hook: %d, function %p", m_scan_hooked, trace);
}

void MotionControls::hook_filter()
{
	if(m_filter_hooked || m_filter_attempts >= 10 || !m_lookup) {
		return;
	}
	++m_filter_attempts;
	API::UFunction *filter{};
	for(auto type = m_highlight_manager->get_class()->get_super(); type && !filter;
		type = type->get_super()) {
		filter = type->find_function(L"PassesFilter");
	}
	m_filter_hooked = filter && filter->hook_ptr(nullptr, &after_filter);
	API::get()->log_info("[Motion] highlight filter hook: %d, function %p", m_filter_hooked, filter);
}

void MotionControls::after_filter(API::UFunction *, UObject *, void *frame, void *result)
{
	if(!frame || !result) {
		return;
	}
	const auto highlight = ((const ScriptFrame *)frame)->local<UObject *>(L"HighlightComponent");
	if(highlight && get().grabbed_by_hand(*highlight)) {
		*(bool *)result = false;
	}
}

void MotionControls::after_scan(API::UFunction *, UObject *, void *frame, void *result)
{
	auto &self = get();
	if(frame && result && self.foot_hand()) {
		self.scan_from_hand(*(const ScriptFrame *)frame, result);
	}
}

void MotionControls::scan_from_hand(const ScriptFrame &frame, void *result)
{
	constexpr uint8_t scan_channel = 4;
	const auto hits = frame.local<ArrayView>(L"CallFunc_PlayerEyeTraceMulti_Results");
	const auto range = frame.local<float>(L"CallFunc_Conv_TuningFloatToFloat_ReturnValue");
	if(!alive(m_trace_library)) {
		m_trace_library = API::get()->find_uobject(
			L"KismetSystemLibrary /Script/Engine.Default__KismetSystemLibrary");
	}
	const auto library = m_trace_library;
	const auto pawn = API::get()->get_local_pawn(0);
	if(!hits || !range || !library || !pawn || !(*range > 0.0f && *range < 1000000.0f)) {
		return;
	}
	read_controllers();
	const auto pose = item_pose(m_space);
	EngineCall trace{library, L"LineTraceMulti"};
	trace.set(L"WorldContextObject", pawn)
		.set(L"Start", pose.aim_origin)
		.set(L"End", pose.aim_origin + pose.aim.x * *range)
		.set(L"TraceChannel", scan_channel)
		.set(L"bIgnoreSelf", (uint8_t)1)
		.set(L"OutHits", *hits);
	if(!trace.run()) {
		return;
	}
	*hits = trace.get<ArrayView>(L"OutHits");
	*(bool *)result = trace.get<uint8_t>(L"ReturnValue") != 0;
}

void MotionControls::hook_camera_view()
{
	if(m_trace_hooked || m_hook_attempts >= 10 || !m_lookup) {
		return;
	}
	++m_hook_attempts;
	const auto type = API::get()->find_uobject<API::UClass>(
		L"Class /Script/PenDriverPro.BlueprintGameUtilities");
	auto camera_view = type ? type->find_function(L"CalculateCameraView") : nullptr;
	if(!camera_view) {
		camera_view = API::get()->find_uobject<API::UFunction>(
			L"Function /Script/PenDriverPro.BlueprintGameUtilities.CalculateCameraView");
	}
	const auto native = camera_view ? camera_view->get_native_function() : nullptr;
	m_trace_hooked = camera_view && camera_view->hook_ptr(nullptr, &after_camera_view);
	API::get()->log_info("[Motion] pointer hook: %d, class %p, function %p, native %p, trace %p",
						 m_trace_hooked, type, camera_view, native, m_trace_function);
}

void MotionControls::after_camera_view(API::UFunction *, UObject *, void *frame, void *)
{
	auto &self = get();
	const auto stack = (ScriptFrame *)frame;
	self.drop_lost_car();
	const bool trace = stack && self.m_trace_function && stack->node == self.m_trace_function;
	const bool item = !trace && HandItem::get().called_by(frame);
	bool act = false;
	if(stack && stack->node && !trace && !item) {
		static const API::FName kick{L"PlayerKick"}, spawn{L"Spawn Item Player Drop"};
		const int name = stack->node->get_fname()->comparison_index;
		act = (name == kick.comparison_index && self.foot_hand()) ||
			  (name == spawn.comparison_index && (self.foot_hand() || HandItem::get().held()));
	}
	if(!self.m_active || !(trace || item || act)) {
		return;
	}
	struct View
	{
		glm::vec3 location;
		Rotator rotation;
	};
	const auto view = stack->local<View>(L"CallFunc_CalculateCameraView_OutPOV");
	if(!view) {
		return;
	}
	self.read_controllers();
	glm::vec3 origin{}, direction{};
	auto rotation = view->rotation;
	rotation.yaw = self.base_yaw() + self.m_view_yaw;
	auto space = self.view_space(view->location, rotation);
	UEVR_Quaternionf current{};
	vr()->get_rotation_offset(&current);
	const glm::quat applied{current.w, current.x, current.y, current.z};
	space.rotation = space.rotation * glm::inverse(applied) * self.m_view_offset;
	if(item || act) {
		const auto pose = self.item_pose(space);
		view->location = pose.aim_origin;
		view->rotation = to_rotator(pose.aim);
		return;
	}
	const int hand = self.m_pointer.trace_hand();
	if(hand < 0) {
		if(self.m_cabin.holding()) {
			view->location.z += 1000000.0f;
		}
		return;
	}
	self.ray(space, hand, origin, direction);
	self.m_trace_hand = hand;
	++self.m_traces;
	view->location = origin;
	view->rotation = to_rotator(basis_along(direction));
	self.m_trace_origin = origin;
	++self.m_trace_count;
}

void MotionControls::update_highlight()
{
	const auto before = m_highlight;
	m_highlight = nullptr;
	m_click_blocked = false;
	m_hit_distance = 0.0f;
	if(!alive(m_highlight_manager)) {
		return;
	}
	EngineCall active{m_highlight_manager, L"GetActiveHighlight"};
	active.run();
	m_highlight = active.get<UObject *>(L"CurrentHighlight");
	if(m_highlight && !alive(m_highlight)) {
		m_highlight = nullptr;
	}
	if(grabbed_by_hand(m_highlight)) {
		m_highlight = nullptr;
		m_click_blocked = true;
	}
	if(m_highlight) {
		EngineCall hit{m_highlight_manager, L"GetHighlightHit"};
		hit.run();
		if(hit.get<uint8_t>(L"HasPoint")) {
			m_hit_distance = glm::length(hit.get<glm::vec3>(L"HitLocation") - m_trace_origin);
		}
	}
	if(m_observed != m_traces) {
		m_observed = m_traces;
		m_pointer.observe(m_trace_hand, m_highlight != nullptr);
	}
	const int pointing = m_pointer.active();
	if(m_highlight && m_highlight != before && pointing >= 0 && !m_hands[pointing].near_wheel) {
		haptic(pointing, 0.01f, 0.25f);
	}
}

void MotionControls::on_view(const UEVR_Vector3f &location, const UEVR_Rotatorf &rotation,
							 float world_scale)
{
	drop_lost_car();
	if(!m_active) {
		return;
	}
	const auto same_view = [&] {
		return m_scale == world_scale && location.x == m_view_location.x &&
			   location.y == m_view_location.y && location.z == m_view_location.z &&
			   rotation.pitch == m_view_rotation.pitch && rotation.yaw == m_view_rotation.yaw &&
			   rotation.roll == m_view_rotation.roll;
	};
	if(m_view_ready && same_view()) {
		return;
	}
	m_view_ready = true;
	m_view_location = location;
	m_view_rotation = rotation;
	m_scale = world_scale;

	read_controllers();
	const auto space = view_space(vec(location), {rotation.pitch, rotation.yaw, rotation.roll});
	m_view_yaw = rotation.yaw - base_yaw();
	vr()->get_rotation_offset((UEVR_Quaternionf *)&m_view_offset);
	UEVR_Vector3f head{};
	UEVR_Quaternionf head_rotation{};
	vr()->get_pose(vr()->get_hmd_index(), &head, &head_rotation);
	m_body = vec(head);
	m_head = space.point(m_body);
	for(auto &hand : m_hands) {
		hand.world = space.point(hand.grip_position);
		hand.grip_pressed = hand.grip_down && !hand.grip_was_down;
		hand.grip_was_down = hand.grip_down;
	}

	update_highlight();
	m_door.look(m_highlight, m_car);
	const bool wheel = read_wheel();
	update_cabin(space, wheel);
	if(wheel) {
		update_wheel_grips(space);
		apply_wheel();
	} else {
		m_driver.reset();
		m_steering = 0.0f;
		for(auto &hand : m_hands) {
			hand.near_wheel = false;
		}
	}
	for(int i = 0; i < 2; ++i) {
		if(!m_hands[i].grip_down) {
			m_hands[i].shoulder_blocked = m_hands[i].near_wheel || m_cabin.near_control(i);
		}
	}

	update_door(space);
	m_space = space;
	HandItem::get().place(item_pose(space));
	draw_hands(space);
	draw_pointer(space, 0);
	draw_pointer(space, 1);
}

void MotionControls::on_xinput(XINPUT_STATE &state)
{
	if(!m_active || m_menu_open) {
		return;
	}
	auto &pad = state.Gamepad;
	const WORD shoulders[2]{XINPUT_GAMEPAD_LEFT_SHOULDER, XINPUT_GAMEPAD_RIGHT_SHOULDER};

	if(m_in_car) {
		for(int i = 0; i < 2; ++i) {
			if(!m_separate_grip && m_hands[i].shoulder_blocked) {
				pad.wButtons &= ~shoulders[i];
			}
		}
	}
	static const auto started = std::chrono::steady_clock::now();
	const float now =
		std::chrono::duration<float>(std::chrono::steady_clock::now() - started).count();
	const auto pressed = m_pointer.buttons(pad.wButtons & shoulders[0], pad.wButtons & shoulders[1], now);
	bool click = pressed.right && !m_click_blocked;
	if(door_by_grip()) {
		click = m_door.click(click, now);
	}
	pad.wButtons &= ~(shoulders[0] | shoulders[1]);
	pad.wButtons |= (pressed.left ? shoulders[0] : 0) | (click ? shoulders[1] : 0);

	const bool steering = m_in_car && m_driver.held();
	if(!m_separate_grip && (steering || (m_hands[0].grip_down && !m_cabin.holds(0)))) {
		constexpr SHORT threshold = 18000;
		if(pad.sThumbLY > threshold) {
			pad.wButtons |= XINPUT_GAMEPAD_DPAD_UP;
		} else if(pad.sThumbLY < -threshold) {
			pad.wButtons |= XINPUT_GAMEPAD_DPAD_DOWN;
		} else if(pad.sThumbLX > threshold) {
			pad.wButtons |= XINPUT_GAMEPAD_DPAD_RIGHT;
		} else if(pad.sThumbLX < -threshold) {
			pad.wButtons |= XINPUT_GAMEPAD_DPAD_LEFT;
		}
		pad.sThumbLX = pad.sThumbLY = 0;
	}
	if(steering) {
		pad.sThumbLX = (SHORT)(stick_for_steering(m_steering) * 32767.0f);
		pad.sThumbLY = 0;
	}
}

void MotionControls::remove_leftovers()
{
	if(m_leftovers_removed) {
		return;
	}
	const auto type = API::get()->find_uobject<API::UClass>(
		L"Class /Script/ProceduralMeshComponent.ProceduralMeshComponent");
	const auto actor_class = API::get()->find_uobject<API::UClass>(L"Class /Script/Engine.Actor");
	if(!type || !actor_class) {
		return;
	}
	m_leftovers_removed = true;
	std::map<UObject *, int> owners;
	for(const auto component : type->get_objects_matching(false)) {
		const auto owner = alive(component) ? component->get_outer() : nullptr;
		if(alive(owner) && owner->get_class() == actor_class) {
			++owners[owner];
		}
	}
	for(const auto &[owner, count] : owners) {
		if(count >= 4) {
			EngineCall{owner, L"K2_DestroyActor"}.run();
			API::get()->log_info("[Motion] removed hands of the previous plugin");
		}
	}
}

bool MotionControls::ensure_actor()
{
	if(alive(m_actor)) {
		return true;
	}
	remove_leftovers();
	m_actor = nullptr;
	m_visible.clear();
	m_scales.clear();
	for(auto &hand : m_hands) {
		hand.beam = hand.dot = {};
		hand.lit = false;
		hand.component = nullptr;
		hand.drawn_fingers.curl.fill(-1.0f);
	}

	if(!m_gloves_loaded) {
		m_gloves_loaded = true;
		for(int i = 0; i < 2; ++i) {
			const auto file = Glove::find_model(i == 0);
			std::string error = file.empty() ? "SteamVR glove model not found" : "";
			if(!file.empty()) {
				m_hands[i].glove.load(file, i == 0, error);
			}
			API::get()->log_info("[Motion] glove %d: %s", i, error.empty() ? "ok" : error.c_str());
		}
	}

	const auto statics = API::get()->find_uobject(
		L"GameplayStatics /Script/Engine.Default__GameplayStatics");
	const auto actor_class = API::get()->find_uobject<API::UClass>(L"Class /Script/Engine.Actor");
	const auto controller = API::get()->get_player_controller(0);
	if(!statics || !actor_class || !controller) {
		return false;
	}
	EngineCall spawn{statics, L"BeginDeferredActorSpawnFromClass"};
	spawn.set(L"WorldContextObject", controller)
		.set(L"ActorClass", actor_class)
		.set(L"SpawnTransform", Transform{})
		.set(L"CollisionHandlingOverride", (uint8_t)1);
	spawn.run();
	const auto actor = spawn.get<UObject *>(L"ReturnValue");
	if(!actor) {
		API::get()->log_error("[Motion] actor was not spawned");
		return false;
	}
	EngineCall finish{statics, L"FinishSpawningActor"};
	finish.set(L"Actor", actor).set(L"SpawnTransform", Transform{});
	finish.run();
	m_actor = actor;

	for(auto &hand : m_hands) {
		if(hand.glove.indices().empty()) {
			continue;
		}
		hand.glove.pose(hand.fingers);
		hand.component =
			add_mesh(hand.glove.positions(), hand.glove.normals(), hand.glove.indices());
		set_material(hand.component, glove_material, {0.045f, 0.05f, 0.06f, 1.0f});
	}
	std::vector<glm::vec3> positions, normals;
	std::vector<int32_t> indices;
	box_mesh(positions, normals, indices, 8);
	std::vector<glm::vec3> ball, ball_normals;
	std::vector<int32_t> ball_indices;
	sphere_mesh(ball, ball_normals, ball_indices);
	for(auto &hand : m_hands) {
		hand.beam.component = add_mesh(positions, normals, indices);
		hand.beam.material = set_material(hand.beam.component, pointer_material, beam_idle);
		hand.dot.component = add_mesh(ball, ball_normals, ball_indices);
		hand.dot.material = set_material(hand.dot.component, pointer_material, beam_idle);
	}
	API::get()->log_info("[Motion] hands %d %d, beam %d, materials %d %d",
						 m_hands[0].component != nullptr, m_hands[1].component != nullptr,
						 m_hands[0].beam.component && m_hands[1].beam.component,
						 m_hands[0].beam.material && m_hands[1].beam.material,
						 m_hands[0].dot.material && m_hands[1].dot.material);
	return true;
}

API::UObject *MotionControls::add_mesh(const std::vector<glm::vec3> &positions,
									   const std::vector<glm::vec3> &normals,
									   const std::vector<int32_t> &indices)
{
	const auto type = API::get()->find_uobject<API::UClass>(
		L"Class /Script/ProceduralMeshComponent.ProceduralMeshComponent");
	EngineCall add{m_actor, L"AddComponentByClass"};
	if(!type || !add) {
		API::get()->log_error("[Motion] procedural mesh is not available");
		return nullptr;
	}
	add.set(L"Class", type)
		.set(L"bManualAttachment", (uint8_t)1)
		.set(L"RelativeTransform", Transform{});
	add.run();
	const auto component = add.get<UObject *>(L"ReturnValue");
	if(!component) {
		return nullptr;
	}
	EngineCall create{component, L"CreateMeshSection_LinearColor"};
	create.set(L"Vertices", ArrayView{positions})
		.set(L"Triangles", ArrayView{indices})
		.set(L"Normals", ArrayView{normals});
	create.run();
	EngineCall collision{component, L"SetCollisionEnabled"};
	collision.set(L"NewType", (uint8_t)0).run();
	EngineCall shadow{component, L"SetCastShadow"};
	shadow.set(L"NewCastShadow", (uint8_t)0).run();
	show(component, false);
	return component;
}

API::UObject *MotionControls::set_material(UObject *component, const wchar_t *path,
										   const glm::vec4 &color)
{
	const auto library = API::get()->find_uobject(
		L"KismetSystemLibrary /Script/Engine.Default__KismetSystemLibrary");
	if(!component || !library) {
		return nullptr;
	}
	SoftObject asset{};
	asset.path = API::FName{path};
	EngineCall load{library, L"LoadAsset_Blocking"};
	load.set(L"Asset", asset);
	load.run();
	const auto material = load.get<UObject *>(L"ReturnValue");
	if(!material) {
		API::get()->log_error("[Motion] material %ls not loaded", path);
		return nullptr;
	}
	EngineCall create{component, L"CreateDynamicMaterialInstance"};
	create.set(L"SourceMaterial", material);
	create.run();
	const auto instance = create.get<UObject *>(L"ReturnValue");
	EngineCall tint{instance, L"SetVectorParameterValue"};
	tint.set(L"ParameterName", API::FName{L"Color"}).set(L"Value", color).run();
	return instance;
}

void MotionControls::show(UObject *component, bool visible)
{
	if(!component || !alive(component)) {
		return;
	}
	const auto [it, added] = m_visible.try_emplace(component, !visible);
	if(it->second == visible) {
		return;
	}
	it->second = visible;
	EngineCall{component, L"SetVisibility"}.set(L"bNewVisibility", (uint8_t)visible).run();
}

void MotionControls::place(UObject *component, const glm::vec3 &position, const Basis &basis,
						   const glm::vec3 &scale)
{
	const auto rotation = to_rotator(basis);
	EngineCall{component, L"K2_SetWorldLocationAndRotation"}
		.set(L"NewLocation", position)
		.set(L"NewRotation", rotation)
		.set(L"bTeleport", (uint8_t)1)
		.run();
	const auto [it, added] = m_scales.try_emplace(component, scale);
	if(added || it->second != scale) {
		it->second = scale;
		EngineCall{component, L"SetWorldScale3D"}.set(L"NewScale", scale).run();
	}
}

void MotionControls::update_fingers(int index, float delta)
{
	auto &hand = m_hands[index];
	FingerPose target{{0.15f, 0.12f, 0.2f, 0.22f, 0.25f}};
	if(m_driver.grips[index].held) {
		target.curl = {0.9f, 0.78f, 0.78f, 0.78f, 0.78f};
	} else if(m_cabin.holds_key(index)) {
		target.curl = {0.8f, 0.6f, 0.9f, 0.9f, 0.9f};
	} else if(m_cabin.holds(index)) {
		target.curl = {0.9f, 0.85f, 0.85f, 0.85f, 0.85f};
	} else if(hand.grip_down || (index == 1 && HandItem::get().held())) {
		target.curl = {0.9f, 0.9f, 0.95f, 0.95f, 0.95f};
	} else if(m_pointer.allowed(index) && !hand.near_wheel) {
		target.curl = {0.7f, 0.0f, 0.8f, 0.85f, 0.85f};
	} else if(hand.trigger_down) {
		target.curl[1] = 0.8f;
	}

	const float blend = 1.0f - std::exp(-22.0f * delta);
	float change = 0.0f;
	for(int f = 0; f < 5; ++f) {
		hand.fingers.curl[f] += (target.curl[f] - hand.fingers.curl[f]) * blend;
		change = std::max(change, std::abs(hand.fingers.curl[f] - hand.drawn_fingers.curl[f]));
	}
	if(change < 0.01f) {
		return;
	}
	hand.drawn_fingers = hand.fingers;
	hand.glove.pose(hand.fingers);
	EngineCall{hand.component, L"UpdateMeshSection_LinearColor"}
		.set(L"Vertices", ArrayView{hand.glove.positions()})
		.set(L"Normals", ArrayView{hand.glove.normals()})
		.run();
}

void MotionControls::draw_hands(const ViewSpace &space)
{
	if(!alive(m_actor)) {
		return;
	}
	for(int i = 0; i < 2; ++i) {
		auto &hand = m_hands[i];
		if(!alive(hand.component)) {
			continue;
		}
		const auto &grip = m_driver.grips[i];
		const bool replaced =
			i == 1 && HandItem::get().held() && !grip.held && !m_cabin.holds(i);
		const bool visible = settings.show_hands && !replaced;
		show(hand.component, visible);
		if(!visible) {
			continue;
		}
		update_fingers(i, m_finger_delta);
		Basis held{};
		const glm::vec3 scale{m_scale / 100.0f * settings.hand_size};
		if(grip.held) {
			place(hand.component, m_wheel.rim_point(grip.grab_angle, m_driver.roll),
				  grip.hand.attached_to(m_wheel.axes_at(m_driver.roll)), scale);
		} else if(glm::vec3 position{}; m_cabin.pose(i, position, held)) {
			place(hand.component, position, held, scale);
		} else {
			place(hand.component, hand.world, space.basis(hand.grip_rotation), scale);
		}
	}
	m_finger_delta = 0.0f;
}

void MotionControls::draw_pointer(const ViewSpace &space, int index)
{
	auto &hand = m_hands[index];
	if(!alive(m_actor) || !alive(hand.beam.component) || !alive(hand.dot.component)) {
		return;
	}
	const bool hit = m_highlight && m_pointer.target() && m_pointer.active() == index;
	const bool on_wheel = m_highlight && m_highlight->get_outer() == m_wheel_owner;
	const bool visible = m_pointer.allowed(index) &&
						 !(m_cabin.near_control(index) && !hit) &&
						 !(hand.near_wheel && (!hit || on_wheel)) &&
						 !(settings.ray_on_target && !hit);
	show(hand.beam.component, visible);
	show(hand.dot.component, visible);
	if(!visible) {
		return;
	}
	glm::vec3 origin{}, direction{};
	ray(space, index, origin, direction);
	const float length = hit && m_hit_distance > 1.0f ? m_hit_distance : settings.ray_length;
	const auto basis = basis_along(direction);
	place(hand.beam.component, origin, basis,
		  {length, 0.12f * settings.ray_thickness, 0.12f * settings.ray_thickness});
	place(hand.dot.component, origin + direction * length, basis,
		  glm::vec3{(hit ? 0.9f : 0.45f) * settings.ray_thickness} *
			  std::clamp(length / 60.0f, 0.6f, 3.0f));
	if(hit != hand.lit) {
		hand.lit = hit;
		for(const auto &prop : {hand.beam, hand.dot}) {
			if(alive(prop.material)) {
				EngineCall{prop.material, L"SetVectorParameterValue"}
					.set(L"ParameterName", API::FName{L"Color"})
					.set(L"Value", hit ? beam_hit : beam_idle)
					.run();
			}
		}
	}
}

void MotionControls::recenter()
{
	vr()->recenter_view();
	StationView::get().accept();
	API::get()->dispatch_lua_event("pacific_drive_recenter", "");
	UEVR_Vector3f origin{}, head{};
	UEVR_Quaternionf rotation{};
	vr()->get_standing_origin(&origin);
	vr()->get_pose(vr()->get_hmd_index(), &head, &rotation);
	vr()->set_standing_origin(&head);
	StillPanel::get().recenter = true;
	haptic(0, 0.1f, 1.0f);
	API::get()->log_info("[Motion] view recentered, in car %d, origin %.2f %.2f %.2f to %.2f %.2f %.2f",
						 m_in_car, origin.x, origin.y, origin.z, head.x, head.y, head.z);
}

void MotionControls::haptic(int hand, float seconds, float amplitude)
{
	if(settings.haptics > 0.0f) {
		vr()->trigger_haptic_vibration(0.0f, seconds, 150.0f, amplitude * settings.haptics,
									   source(hand));
	}
}

void MotionControls::log_state(float delta)
{
	m_log_time += delta;
	if(m_log_time < 2.0f) {
		return;
	}
	m_log_time = 0.0f;
	m_trace_rate = m_trace_count;
	if(!m_in_car) {
		API::get()->log_info("[Motion] on foot: trace %d hit %.0f hl %d", m_trace_count,
							 m_hit_distance, m_highlight != nullptr);
		m_trace_count = 0;
		return;
	}
	const auto number = [&](const wchar_t *name) {
		const auto data = m_car ? m_car->get_property_data<float>(name) : nullptr;
		return data ? *data : -99.0f;
	};
	API::get()->log_info(
		"[Motion] wheel %d grip %d%d%d held %d%d roll %.1f game %.1f dir %.0f | steer %.2f axis %.2f input "
		"%.2f shown %.2f | rim L %.1f R %.1f | trace %d hit %.0f hl %d",
		m_wheel_ready, m_separate_grip, m_hands[0].grip_down, m_hands[1].grip_down,
		m_driver.grips[0].held, m_driver.grips[1].held, m_driver.roll, m_game_roll,
		m_direction, m_steering, number(L"CurrentSteeringAxis"), number(L"UserSteerInput"),
		number(L"SteeringWheelRotationCurrent"), m_wheel.rim_distance(m_hands[0].world),
		m_wheel.rim_distance(m_hands[1].world), m_trace_count, m_hit_distance,
		m_highlight != nullptr);
	m_trace_count = 0;
}

void MotionControls::draw_status()
{
	ImGui::Text("Контроллеры: %s", m_active ? "активны" : "не активны");
	ImGui::Text("Раскладка Steam Frame: %s",
				m_separate_grip ? "работает" : "не видна (сожмите grip для проверки)");
	ImGui::Text("Указатель из руки: %s",
				!m_trace_hooked ? "не подключён" : (m_trace_rate > 0 ? "работает" : "ожидает"));
	ImGui::Text("Сканер из руки: %s", m_scan_hooked ? "подключён" : "не подключён");
	ImGui::Text("Неподвижный интерфейс: %s",
				StillPanel::get().connected() ? "подключён" : "не подключён");
	ImGui::Text("Органы управления: %s", m_cabin.status().c_str());
	ImGui::Text("Предмет в руке: %s", HandItem::get().held() ? "да" : "нет");
	ImGui::Text("Наведение: %s", m_highlight ? "есть цель" : "нет цели");
}

} // namespace motion
