#pragma once

#include <map>
#include <string>

#include "motion/MotionMath.hpp"
#include "motion/Settings.hpp"
#include "uevr/API.hpp"

namespace motion {

struct ScriptFrame
{
	void *output_device[2];
	uevr::API::UFunction *node;
	uevr::API::UObject *object;
	uint8_t *code;
	uint8_t *locals;

	template <typename T> T *local(const wchar_t *name) const
	{
		const int at = local_offset(node, name);
		return at >= 0 && locals ? (T *)(locals + at) : nullptr;
	}

	static void forget();

  private:
	static int local_offset(uevr::API::UFunction *function, const wchar_t *name);
};

struct HandPose
{
	glm::vec3 grip{};
	glm::vec3 aim_origin{};
	Basis aim{};
};

class HandItem
{
  public:
	using UObject = uevr::API::UObject;

	void set(UObject *item, float flat_scale);
	void tick(bool held, const ItemTuning &tuning, float centimeter, float delta);
	void place(const HandPose &pose);
	void aim(const HandPose &pose);
	void hook();
	void drop();

	bool held() const
	{
		return m_held;
	}

	const std::string &name() const
	{
		return m_name;
	}

	bool called_by(const void *frame) const
	{
		return m_held && frame && ((const ScriptFrame *)frame)->object == m_item;
	}

	const HandPose &pose() const
	{
		return m_pose;
	}

	static HandItem &get();

  private:
	void find_mesh();
	void measure();
	void set_blend(float value);
	void hold_steady(bool steady);
	void hook_function(const wchar_t *owner, const wchar_t *name, UEVR_UFunction_NativePostFn callback);
	ItemPose target() const;

	UObject *m_item{};
	UObject *m_mesh{};
	std::string m_name{};
	float m_flat_scale{1.0f};
	float m_scale{0.0f};
	float m_centimeter{1.0f};
	float m_age{0.0f};
	float m_refresh{0.0f};
	int m_materials{-1};
	bool m_held{false};
	bool m_steady{false};
	glm::vec3 m_work_location{};
	Rotator m_work_rotation{};
	bool m_measured{false};
	bool m_logged{false};
	bool m_placed_by_game{false};
	glm::vec3 m_pivot{};
	ItemTuning m_tuning{};
	HandPose m_pose{};
	std::map<std::wstring, int> m_hooks{};
};

} // namespace motion
