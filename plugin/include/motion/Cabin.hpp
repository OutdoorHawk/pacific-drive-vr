#pragma once

#include <array>
#include <string>
#include <vector>

#include "motion/CabinMotion.hpp"
#include "uevr/API.hpp"

namespace motion {

struct CabinHand
{
	glm::vec3 grip{};
	glm::vec3 tip{};
	Basis basis{};
	glm::vec3 pinch{};
	float wheel{out_of_reach};
	bool down{false};
	bool pressed{false};
	bool free{false};
};

struct CabinTuning
{
	bool enabled{true};
	float reach{10.0f};
	float key_turn{60.0f};
	float stalk_travel{3.0f};
	float stalk_hand{0.0f};
};

class Cabin
{
  public:
	using UObject = uevr::API::UObject;

	void tick(UObject *car, bool in_car, float delta);
	void view(const CabinHand (&hands)[2], const CabinTuning &tuning, float delta);
	void release_all();
	void forget();

	bool near_control(int hand) const
	{
		return m_near[hand] >= 0 && m_near[hand] < wheel_target;
	}

	bool holds(int hand) const
	{
		return held_by(hand) != nullptr;
	}

	bool holding() const
	{
		return holds(0) || holds(1);
	}

	bool holds_key(int hand) const
	{
		const auto control = held_by(hand);
		return control && control->kind == Kind::key;
	}

	bool owns(UObject *highlight) const;
	float take_pulse(int hand);
	bool pose(int hand, glm::vec3 &position, Basis &basis) const;
	std::string status() const;

  private:
	enum class Kind
	{
		key,
		lights,
		wipers,
		shifter
	};

	struct Control
	{
		Kind kind{};
		const char *title{};
		const wchar_t *mesh_name{};
		const wchar_t *area_name{};
		const wchar_t *highlight_name{};

		UObject *owner{};
		UObject *mesh{};
		UObject *area{};
		UObject *highlight{};
		bool ready{false};
		bool active{false};
		Segment handle{};

		int hand{-1};
		glm::vec3 origin{};
		Basis axes{};
		Hinge hinge{};
		glm::vec3 start{};
		Basis mount{};
		Basis start_basis{};
		Basis hand_basis{};
		glm::vec3 pinch{};
		Rotator game{};
		Rotator written{};
		bool wrote{false};

		KeyTurn key{};
		StalkFlick flick{};
		ShiftGate gate{};

		bool stalk() const
		{
			return kind == Kind::lights || kind == Kind::wipers;
		}
	};

	static constexpr int wheel_target = 4;

	const Control *held_by(int hand) const;
	bool usable(const Control &control) const;
	void find(Control &control);
	bool read(Control &control);
	glm::vec3 nearest(const Control &control, const glm::vec3 &point) const;
	void grab(Control &control, int hand, const CabinHand &state);
	void release(Control &control);
	void drive(Control &control, const CabinHand &state, const CabinTuning &tuning, float delta);
	void write(Control &control, const Rotator &rotation);
	void run_actions();
	void crank(float delta);
	Basis car_axes() const;
	int manager_state(const wchar_t *function, const wchar_t *parameter) const;

	std::array<Control, wheel_target> m_controls{{
		{Kind::key, "ключ", L"SM_Wagon_01_key", L"UICollision_Key", L"Highlight_Key"},
		{Kind::lights, "фары", L"SM_Wagon_01_WiperHandle", L"UICollision_WiperHandle",
		 L"Highlight_LeftHandle"},
		{Kind::wipers, "дворники", L"SM_Wagon_01_LightHandle_01", L"UICollision_LightHandle",
		 L"Highlight_RightHandle"},
		{Kind::shifter, "селектор", L"MainMesh", L"UICollision_Gearbox", L"Highlight"},
	}};
	UObject *m_car{};
	UObject *m_manager{};
	int m_ignition{-1};
	int m_gear{-1};
	int m_near[2]{-1, -1};
	float m_pulse[2]{};
	float m_stalk_hand{0.0f};
	float m_search{0.0f};
	bool m_cranking{false};
	float m_crank_time{0.0f};
	float m_crank_length{0.0f};
	glm::vec3 m_up{0.0f, 0.0f, 1.0f};
	std::vector<const wchar_t *> m_actions{};
	int m_shift_from{-1};
};

} // namespace motion
