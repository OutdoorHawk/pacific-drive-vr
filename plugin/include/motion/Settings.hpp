#pragma once

#include <map>
#include <string>
#include <string_view>

#include "motion/MotionMath.hpp"

namespace motion {

struct Settings
{
	bool enabled{true};

	bool show_hands{true};
	float hand_pitch{0.0f};
	float hand_yaw{0.0f};
	float hand_roll{0.0f};
	float hand_forward{0.0f};
	float hand_up{0.0f};
	float hand_side{0.0f};
	float hand_size{1.0f};

	bool pointer_car{true};
	bool foot_hand{true};
	bool door_grip{true};
	float door_pull{6.0f};
	bool pointer_both{true};
	bool pointer_left{false};
	bool ray_on_target{false};
	float ray_length{60.0f};
	float ray_thickness{1.0f};
	float pointer_pitch{0.0f};
	float pointer_yaw{0.0f};

	bool still_menu{true};
	bool still_hud{true};
	float still_angle{60.0f};

	bool item_in_hand{true};
	std::map<std::string, ItemTuning, std::less<>> items{};

	float wheel_lock{135.0f};
	float grab_distance{12.0f};

	bool cabin{true};
	float control_reach{10.0f};
	float key_turn{60.0f};
	float stalk_travel{3.0f};
	float stalk_hand{0.0f};

	float haptics{0.6f};

	ItemTuning item(const std::string &name) const;

	bool draw();
	bool draw_item(const std::string &name);
	bool read(std::string_view line);
	std::string write() const;
};

} // namespace motion
