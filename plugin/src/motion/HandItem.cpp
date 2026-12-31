#include "motion/HandItem.hpp"

#include <algorithm>
#include <cstring>
#include <set>

#include "motion/EngineCall.hpp"
#include "uesdk/AActor.hpp"

using uevr::API;

namespace motion {
namespace {

struct alignas(16) Transform
{
	float rotation[4]{0.0f, 0.0f, 0.0f, 1.0f};
	float translation[4]{};
	float scale[4]{1.0f, 1.0f, 1.0f, 0.0f};
};

struct ObjectArray
{
	API::UObject **data;
	int32_t count;
	int32_t capacity;
};

constexpr auto attach_local = L"CallFunc_GetFirstPersonAttachTransform_Returned_Transform";
constexpr float settle_time = 0.6f;

NameCache<int> &local_offsets()
{
	static NameCache<int> cache;
	return cache;
}

bool alive(API::UObject *object)
{
	return object && API::UObjectHook::exists(object);
}

template <typename T> T ask(API::UObject *object, const wchar_t *function)
{
	EngineCall call{object, function};
	call.run();
	return call.get<T>(L"ReturnValue");
}

bool is_camera(API::UObject *object)
{
	static const auto type =
		API::get()->find_uobject<API::UClass>(L"Class /Script/Engine.PlayerCameraManager");
	return object && type && object->get_class()->is_a(type);
}

bool is_camera_part(API::UObject *object)
{
	return object && is_camera(object->get_outer());
}

template <typename T> void answer(void *result, const T &value)
{
	if(result) {
		std::memcpy(result, &value, sizeof(T));
	}
}

void after_location(API::UFunction *, API::UObject *, void *frame, void *result)
{
	if(HandItem::get().called_by(frame)) {
		answer(result, HandItem::get().pose().aim_origin);
	}
}

void after_rotation(API::UFunction *, API::UObject *, void *frame, void *result)
{
	if(HandItem::get().called_by(frame)) {
		answer(result, to_rotator(HandItem::get().pose().aim));
	}
}

void after_actor_location(API::UFunction *, API::UObject *object, void *frame, void *result)
{
	if(HandItem::get().called_by(frame) && is_camera(object)) {
		answer(result, HandItem::get().pose().aim_origin);
	}
}

void after_actor_forward(API::UFunction *, API::UObject *object, void *frame, void *result)
{
	if(HandItem::get().called_by(frame) && is_camera(object)) {
		answer(result, HandItem::get().pose().aim.x);
	}
}

void after_part_location(API::UFunction *, API::UObject *object, void *frame, void *result)
{
	if(HandItem::get().called_by(frame) && is_camera_part(object)) {
		answer(result, HandItem::get().pose().aim_origin);
	}
}

void after_part_forward(API::UFunction *, API::UObject *object, void *frame, void *result)
{
	if(HandItem::get().called_by(frame) && is_camera_part(object)) {
		answer(result, HandItem::get().pose().aim.x);
	}
}

} // namespace

int ScriptFrame::local_offset(API::UFunction *function, const wchar_t *name)
{
	if(!function) {
		return -1;
	}
	const auto [it, added] = local_offsets().try_emplace({function, name}, -1);
	if(added) {
		const auto property = EngineCall::find_parameter(function, name);
		it->second = property ? property->get_offset() : -1;
	}
	return it->second;
}

void ScriptFrame::forget()
{
	local_offsets().clear();
}

HandItem &HandItem::get()
{
	static HandItem instance;
	return instance;
}

void HandItem::drop()
{
	const auto hooks = m_hooks;
	*this = {};
	m_hooks = hooks;
	ScriptFrame::forget();
}

void HandItem::set(UObject *item, float flat_scale)
{
	if(item == m_item) {
		return;
	}
	drop();
	if(!alive(item)) {
		return;
	}
	m_item = item;
	m_flat_scale = flat_scale;
	for(const wchar_t c : item->get_class()->get_fname()->to_string()) {
		m_name += c > 32 && c < 127 && c != '=' ? (char)c : '_';
	}
	hook();
}

void HandItem::hook_function(const wchar_t *owner, const wchar_t *name,
							 UEVR_UFunction_NativePostFn callback)
{
	auto &attempts = m_hooks[std::wstring{owner} + L"." + name];
	if(attempts < 0 || attempts >= 5) {
		return;
	}
	++attempts;
	const auto function = API::get()->find_uobject<API::UFunction>(
		std::wstring{L"Function "} + owner + L"." + name);
	const bool done = function && function->hook_ptr(nullptr, (API::UFunction::UEVR_UFunction_CPPPostNative)callback);
	API::get()->log_info("[Item] hook %ls: %d", name, done);
	if(done) {
		attempts = -1;
	}
}

void HandItem::hook()
{
	const auto on = [this](const wchar_t *owner, const wchar_t *name, auto callback) {
		hook_function(owner, name, (UEVR_UFunction_NativePostFn)callback);
	};
	on(L"/Script/PenDriverUtils.ExtendedCameraShake", L"GetViewModelOffsets",
	   +[](API::UFunction *, UObject *, void *frame, void *result) {
		   auto &self = get();
		   if(!self.called_by(frame)) {
			   return;
		   }
		   const auto attach = ((ScriptFrame *)frame)->local<Transform>(attach_local);
		   if(!attach || !result) {
			   return;
		   }
		   const auto wanted = self.target();
		   const auto q = to_quaternion(wanted.basis);
		   const Transform value{{q.x, q.y, q.z, q.w},
								 {wanted.position.x, wanted.position.y, wanted.position.z, 0.0f}};
		   std::memcpy(attach, &value, sizeof(value));
		   const Transform none{};
		   std::memcpy(result, &none, sizeof(none));
		   self.m_placed_by_game = true;
	   });
	on(L"/Script/Engine.PlayerCameraManager", L"GetCameraLocation", &after_location);
	on(L"/Script/Engine.PlayerCameraManager", L"GetCameraRotation", &after_rotation);
	on(L"/Script/PenDriverPro.BaseCharacterManager", L"GetPlayerCameraLocation", &after_location);
	on(L"/Script/PenDriverPro.BaseCharacterManager", L"GetPlayerCameraRotation", &after_rotation);
	on(L"/Script/Engine.Actor", L"GetActorForwardVector", &after_actor_forward);
	for(const auto part : {"Cutter", "FixSeal", "FixElectronic", "Healer"}) {
		if(m_name.find(part) != std::string::npos) {
			on(L"/Script/Engine.Actor", L"K2_GetActorLocation", &after_actor_location);
			on(L"/Script/Engine.SceneComponent", L"K2_GetComponentLocation", &after_part_location);
			on(L"/Script/Engine.SceneComponent", L"GetForwardVector", &after_part_forward);
			break;
		}
	}
}

void HandItem::set_blend(float value)
{
	const auto list = m_item->get_property_data<ObjectArray>(L"MatInstanceDynamic");
	if(!list || !list->data || list->count > 256) {
		return;
	}
	for(int i = 0; i < list->count; ++i) {
		if(alive(list->data[i])) {
			EngineCall{list->data[i], L"SetScalarParameterValue"}
				.set(L"ParameterName", API::FName{L"FPFOVBlend"})
				.set(L"Value", value)
				.run();
		}
	}
}

void HandItem::hold_steady(bool steady)
{
	if(steady == m_steady || m_name.find("Scrapper") == std::string::npos) {
		return;
	}
	const auto rest = m_item->get_property_data<UObject *>(L"Scene_StartingLoc");
	const auto work = m_item->get_property_data<UObject *>(L"Scene_UseLoc");
	if(!rest || !work || !alive(*rest) || !alive(*work)) {
		return;
	}
	const auto location = [](UObject *scene) {
		return scene->get_property_data<glm::vec3>(L"RelativeLocation");
	};
	const auto rotation = [](UObject *scene) {
		return scene->get_property_data<Rotator>(L"RelativeRotation");
	};
	if(!location(*rest) || !rotation(*rest) || !location(*work) || !rotation(*work)) {
		return;
	}
	if(steady) {
		m_work_location = *location(*work);
		m_work_rotation = *rotation(*work);
	}
	m_steady = steady;
	const bool done = EngineCall{*work, L"K2_SetRelativeLocationAndRotation"}
						  .set(L"NewLocation", steady ? *location(*rest) : m_work_location)
						  .set(L"NewRotation", steady ? *rotation(*rest) : m_work_rotation)
						  .set(L"bTeleport", (uint8_t)1)
						  .run();
	API::get()->log_info("[Item] steady %d, done %d", steady, done);
}

void HandItem::find_mesh()
{
	static const auto type =
		API::get()->find_uobject<API::UClass>(L"Class /Script/Engine.StaticMeshComponent");
	m_mesh = nullptr;
	if(!type) {
		return;
	}
	float largest = 0.0f;
	for(const auto part : ((AActor *)m_item)->get_components_by_class(type)) {
		if(!alive(part) || !ask<uint8_t>(part, L"IsVisible")) {
			continue;
		}
		const auto name = part->get_fname()->to_string();
		const auto mesh = part->get_property_data<UObject *>(L"StaticMesh");
		if(!mesh || !*mesh || name.find(L"bbox") != std::wstring::npos) {
			continue;
		}
		EngineCall bounds{part, L"GetLocalBounds"};
		bounds.run();
		const auto size = (bounds.get<glm::vec3>(L"Max") - bounds.get<glm::vec3>(L"Min")) *
						  ask<glm::vec3>(part, L"K2_GetComponentScale");
		if(!m_logged) {
			API::get()->log_info("[Item] part %ls size %.1f %.1f %.1f", name.c_str(), size.x,
								 size.y, size.z);
		}
		if(glm::length(size) > largest) {
			largest = glm::length(size);
			m_mesh = part;
		}
	}
}

void HandItem::measure()
{
	if(!alive(m_mesh)) {
		find_mesh();
	}
	if(!m_mesh || m_scale <= 0.0f) {
		return;
	}
	EngineCall bounds{m_mesh, L"GetLocalBounds"};
	bounds.run();
	const auto middle = (bounds.get<glm::vec3>(L"Min") + bounds.get<glm::vec3>(L"Max")) * 0.5f;
	const auto center =
		ask<glm::vec3>(m_mesh, L"K2_GetComponentLocation") +
		from_rotator(ask<Rotator>(m_mesh, L"K2_GetComponentRotation"))
			.to_world(middle * ask<glm::vec3>(m_mesh, L"K2_GetComponentScale"));
	const auto basis = from_rotator(ask<Rotator>(m_item, L"K2_GetActorRotation"));
	const auto pivot =
		basis.to_local(center - ask<glm::vec3>(m_item, L"K2_GetActorLocation")) / m_scale;
	if(glm::length(pivot) < 1000.0f) {
		m_pivot = pivot;
		m_measured = true;
	}
}

void HandItem::tick(bool held, const ItemTuning &tuning, float centimeter, float delta)
{
	if(!m_item) {
		return;
	}
	if(!alive(m_item)) {
		drop();
		return;
	}
	m_age += delta;
	m_refresh -= delta;
	m_tuning = tuning;
	m_centimeter = centimeter;

	const auto list = m_item->get_property_data<ObjectArray>(L"MatInstanceDynamic");
	const int materials = list ? list->count : 0;
	if(held != m_held || materials != m_materials) {
		if(materials != m_materials) {
			m_mesh = nullptr;
			m_age = std::min(m_age, settle_time * 0.5f);
		}
		m_held = held;
		m_materials = materials;
		set_blend(held ? 0.0f : 1.0f);
	}
	hold_steady(held);
	if(held && m_refresh <= 0.0f) {
		m_refresh = 1.0f;
		set_blend(0.0f);
		EngineCall{m_item, L"SetRotationalBlendingAmount"}
			.set(L"RotationalOffsetAmount", 0.0f)
			.run();
	}
	const float scale = m_flat_scale * (held ? tuning.size : 1.0f);
	if(scale != m_scale) {
		m_scale = scale;
		EngineCall{m_item, L"SetActorScale3D"}.set(L"NewScale3D", glm::vec3{scale}).run();
	}
}

void HandItem::aim(const HandPose &pose)
{
	m_pose = pose;
}

ItemPose HandItem::target() const
{
	return m_tuning.apply(m_pose.grip, m_pose.aim, m_pivot * m_scale, m_centimeter);
}

void HandItem::place(const HandPose &pose)
{
	m_pose = pose;
	if(!m_held || !alive(m_item)) {
		return;
	}
	if(m_age < settle_time || !m_measured) {
		measure();
	} else if(!m_logged) {
		m_logged = true;
		API::get()->log_info("[Item] %s in hand, pivot %.1f %.1f %.1f, scale %.2f, materials %d, "
							 "moved by the game %d",
							 m_name.c_str(), m_pivot.x, m_pivot.y, m_pivot.z, m_scale, m_materials,
							 m_placed_by_game);
	}
	auto wanted = target();
	if(const auto offset = m_item->get_property_data<glm::vec3>(L"EquipOffset")) {
		wanted.position += *offset;
	}
	EngineCall{m_item, L"K2_SetActorLocationAndRotation"}
		.set(L"NewLocation", wanted.position)
		.set(L"NewRotation", to_rotator(wanted.basis))
		.set(L"bTeleport", (uint8_t)1)
		.run();
}

} // namespace motion
