#pragma once

#include <array>
#include <map>
#include <string>
#include <vector>

#include <Windows.h>
#include <Xinput.h>

#include "motion/Cabin.hpp"
#include "motion/CarDoor.hpp"
#include "motion/Glove.hpp"
#include "motion/HandItem.hpp"
#include "motion/MotionMath.hpp"
#include "motion/PointerSwitch.hpp"
#include "motion/Settings.hpp"
#include "uevr/API.hpp"

namespace motion {

class MotionControls
{
  public:
	static MotionControls &get();

	Settings settings{};

	void begin_frame()
	{
		m_view_ready = false;
	}

	void on_tick(uevr::API::UObject *car, bool in_car, float delta);
	void on_view(const UEVR_Vector3f &location, const UEVR_Rotatorf &rotation, float world_scale);
	void on_xinput(XINPUT_STATE &state);
	void hold_item(uevr::API::UObject *item, float flat_scale);
	void draw_status();
	void recenter();
	bool full_layout() const
	{
		return m_separate_grip;
	}

  private:
	using UObject = uevr::API::UObject;

	struct Prop
	{
		UObject *component{};
		UObject *material{};
	};

	struct Hand
	{
		glm::vec3 grip_position{};
		glm::quat grip_rotation{1.0f, 0.0f, 0.0f, 0.0f};
		glm::vec3 aim_position{};
		glm::quat aim_rotation{1.0f, 0.0f, 0.0f, 0.0f};
		bool grip_down{false};
		bool grip_was_down{false};
		bool grip_pressed{false};
		PullAction pull{};
		CarDoor::Target door{};
		CarDoor::Target near_door{};
		bool trigger_down{false};
		bool near_wheel{false};
		bool shoulder_blocked{false};
		glm::vec3 world{};
		FingerPose fingers{{0.2f, 0.2f, 0.2f, 0.2f, 0.2f}};
		glm::quat last_aim{1.0f, 0.0f, 0.0f, 0.0f};
		float aim_speed{0.0f};
		Prop beam{};
		Prop dot{};
		bool lit{false};
		FingerPose drawn_fingers{{-1.0f, -1.0f, -1.0f, -1.0f, -1.0f}};
		Glove glove;
		UObject *component{};
	};

	void read_controllers();
	void update_activity(float delta);
	void find_wheel(const glm::vec3 &near_point);
	UObject *wheel_on_car(UObject *&owner);
	UObject *wheel_near(const glm::vec3 &point, UObject *&owner);
	void update_panel(bool menu_was_open);
	bool read_wheel();
	float wheel_reach(int hand) const;
	void update_wheel_grips(const ViewSpace &space);
	void apply_wheel();
	void update_cabin(const ViewSpace &space, bool wheel);
	bool door_by_grip() const;
	void update_door(const ViewSpace &space);
	glm::vec3 door_pull_way(const ViewSpace &space, const Hand &hand, bool open) const;
	bool grabbed_by_hand(UObject *highlight) const;
	void update_highlight();
	void hook_trace();
	void hook_camera_view();
	void hook_scan();
	void hook_filter();
	bool foot_hand() const;
	bool item_in_hand() const;
	void scan_from_hand(const ScriptFrame &frame, void *result);
	HandTuning tuning(int hand) const;
	float base_yaw() const;
	void drop_lost_car();
	float car_yaw() const;
	bool menu_visible();
	void ray(const ViewSpace &space, int hand, glm::vec3 &origin, glm::vec3 &direction) const;
	void update_pointer(float delta);
	HandPose item_pose(const ViewSpace &space) const;
	void remove_leftovers();
	void set_active(bool active);

	bool ensure_actor();
	UObject *add_mesh(const std::vector<glm::vec3> &positions,
					  const std::vector<glm::vec3> &normals, const std::vector<int32_t> &indices);
	UObject *set_material(UObject *component, const wchar_t *path, const glm::vec4 &color);
	void update_fingers(int hand, float delta);
	void place(UObject *component, const glm::vec3 &position, const Basis &basis,
			   const glm::vec3 &scale);
	void show(UObject *component, bool visible);
	void draw_hands(const ViewSpace &space);
	void draw_pointer(const ViewSpace &space, int hand);
	void haptic(int hand, float seconds, float amplitude);
	ViewSpace view_space(const glm::vec3 &location, const Rotator &rotation) const;
	void log_state(float delta);

	static bool alive(UObject *object);
	static void after_filter(uevr::API::UFunction *, UObject *, void *frame, void *result);
	static void after_scan(uevr::API::UFunction *, UObject *, void *frame, void *result);
	static void after_camera_view(uevr::API::UFunction *, UObject *, void *frame, void *);

	std::array<Hand, 2> m_hands{};
	glm::vec3 m_head{};
	bool m_active{false};
	bool m_in_car{false};
	bool m_ever_used{false};
	float m_idle{100.0f};
	float m_delta{0.011f};
	float m_scale{100.0f};

	UObject *m_car{};
	UObject *m_wheel_mesh{};
	UObject *m_wheel_owner{};
	float m_wheel_search{0.0f};
	bool m_wheel_ready{false};
	int m_wheel_misses{0};
	Cabin m_cabin{};
	float m_cabin_delta{0.0f};
	CarDoor m_door{};
	float m_door_delta{0.0f};
	WheelPose m_wheel{};
	WheelDriver m_driver{};
	float m_direction{1.0f};
	float m_game_roll{0.0f};
	float m_written_roll{0.0f};
	float m_steering{0.0f};

	UObject *m_highlight_manager{};
	uevr::API::UFunction *m_trace_function{};
	bool m_trace_hooked{false};
	int m_hook_attempts{0};
	bool m_scan_hooked{false};
	int m_scan_attempts{0};
	bool m_filter_hooked{false};
	int m_filter_attempts{0};
	bool m_separate_grip{false};
	int m_trace_count{0};
	int m_trace_rate{0};
	glm::vec3 m_trace_origin{};
	UObject *m_highlight{};
	bool m_click_blocked{false};
	float m_hit_distance{0.0f};

	UObject *m_actor{};
	float m_actor_retry{0.0f};
	bool m_gloves_loaded{false};
	PointerSwitch m_pointer{};
	int m_trace_hand{-1};
	int m_observed{0};
	int m_traces{0};
	bool m_leftovers_removed{false};
	std::map<UObject *, bool> m_visible{};
	std::map<UObject *, glm::vec3> m_scales{};
	bool m_view_ready{false};
	UEVR_Vector3f m_view_location{};
	UEVR_Rotatorf m_view_rotation{};
	glm::vec3 m_body{};
	UObject *m_trace_library{};
	float m_log_time{0.0f};
	float m_blend_delta{0.0f};
	float m_finger_delta{0.0f};
	bool m_menu_open{false};
	bool m_lookup{false};
	float m_lookup_time{0.0f};
	UObject *m_widget_library{};
	float m_view_yaw{0.0f};
	ViewSpace m_space{};
	glm::quat m_view_offset{1.0f, 0.0f, 0.0f, 0.0f};
	glm::vec3 m_polled[2]{};
};

} // namespace motion
