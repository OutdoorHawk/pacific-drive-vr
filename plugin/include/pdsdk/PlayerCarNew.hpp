#pragma once

#include <vector>

#include "uevr/API.hpp"

#include "LateClass.hpp"

#include "PlayerCarInterface.hpp"

using namespace uevr;

class PlayerCarNew : public PlayerCarInterface<PlayerCarNew>
{
  public:
	using PlayerCarInterface::get_full_name;

	static API::UClass *static_class(bool search = false)
	{
		static LateClass result{L"BlueprintGeneratedClass "
								L"/Game/Characters/PlayerCar/BP_PlayerCarNew.BP_PlayerCarNew_C"};

		return result.get(search);
	}

	static PlayerCarNew *get_instance(bool search)
	{
		const auto static_class = PlayerCarNew::static_class(search);
		if(!static_class) {
			return nullptr;
		}

		return static_class->get_first_object_matching<PlayerCarNew>();
	}
};
