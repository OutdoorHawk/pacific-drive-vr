#pragma once

#include "uevr/API.hpp"

#include "LateClass.hpp"

using namespace uevr;

class MainCharacterManager : private API::UObject
{
  public:
	using API::UObject::get_full_name;

	enum ALS_MovementMode : uint8_t
	{
		None = 0,
		Grounded,
		Falling,
		Ragdoll,
		ForcedAnim,
		Car
	};

	static API::UClass *static_class()
	{
		static LateClass result{
			L"ManagerBlueprintGeneratedClass "
			L"/Game/Systems/Managers/BP_MainCharacterManager.BP_MainCharacterManager_C"};
		return result.get();
	}

	static MainCharacterManager *get_instance()
	{
		const auto type = static_class();
		return type ? type->get_first_object_matching<MainCharacterManager>() : nullptr;
	}

	const ALS_MovementMode get_main_character_movement_mode()
	{
		const auto ret = get_property_data<ALS_MovementMode>(L"MainCharacterMovementModeRef");
		if(!ret) {
			API::get()->log_error(
				"get_main_character_movement_mode(): MainCharacterMovementModeRef NULL");
			return ALS_MovementMode::None;
		}

		return *ret;
	}
};
