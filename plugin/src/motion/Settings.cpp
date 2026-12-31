#include "motion/Settings.hpp"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdio>

#include "imgui.h"

namespace motion {
namespace {

struct Toggle
{
	int section;
	const char *key;
	const char *label;
	bool Settings::*value;
};

struct Slider
{
	int section;
	const char *key;
	const char *label;
	float Settings::*value;
	float low;
	float high;
	float step;
	const char *format;
	ImGuiSliderFlags flags{0};
};

enum
{
	general,
	hands,
	pointer,
	wheel,
	inventory,
	panel,
	cabin_controls
};

constexpr const char *sections[]{"Общее", "Руки", "Указатель", "Руль", "Предметы", "Интерфейс",
									 "Ключ, рычаги, селектор"};

constexpr Toggle toggles[]{
	{general, "Enabled", "Управление контроллерами", &Settings::enabled},
	{general, "FootHand", "Вне машины действует правая рука (выкл. – взгляд)", &Settings::foot_hand},
	{general, "DoorGrip", "Двери машины открывает grip (выкл. – бампер)", &Settings::door_grip},
	{hands, "ShowHands", "Показывать руки", &Settings::show_hands},
	{pointer, "PointerCar", "Указатель в машине", &Settings::pointer_car},
	{pointer, "PointerBoth", "В машине луч из обеих рук", &Settings::pointer_both},
	{pointer, "PointerLeft", "В машине основная рука – левая", &Settings::pointer_left},
	{pointer, "RayOnTarget", "Луч только при наведении", &Settings::ray_on_target},
	{inventory, "ItemInHand", "Предметы в руке и при прицеле взглядом", &Settings::item_in_hand},
	{panel, "StillMenu", "Меню игры стоит на месте", &Settings::still_menu},
	{panel, "StillHud", "Экран игры (HUD) стоит на месте", &Settings::still_hud},
	{cabin_controls, "Cabin", "Брать рукой через grip (выкл. – лучом и бампером)", &Settings::cabin},
};

constexpr Slider sliders[]{
	{general, "DoorPull", "Ход руки, чтобы открыть или закрыть дверь (0 – сразу)", &Settings::door_pull, 0.0f, 20.0f, 1.0f, "%.0f см"},
	{general, "Haptics", "Сила вибрации", &Settings::haptics, 0.0f, 1.0f, 0.1f, "%.1f"},
	{hands, "HandPitch", "Наклон вверх/вниз", &Settings::hand_pitch, -90.0f, 90.0f, 1.0f, "%.0f°"},
	{hands, "HandYaw", "Поворот внутрь/наружу", &Settings::hand_yaw, -90.0f, 90.0f, 1.0f, "%.0f°"},
	{hands, "HandRoll", "Вращение кисти", &Settings::hand_roll, -90.0f, 90.0f, 1.0f, "%.0f°"},
	{hands, "HandForward", "Сдвиг вперёд", &Settings::hand_forward, -15.0f, 15.0f, 0.5f, "%.1f см"},
	{hands, "HandUp", "Сдвиг вверх", &Settings::hand_up, -15.0f, 15.0f, 0.5f, "%.1f см"},
	{hands, "HandSide", "Сдвиг наружу", &Settings::hand_side, -15.0f, 15.0f, 0.5f, "%.1f см"},
	{hands, "HandSize", "Размер рук", &Settings::hand_size, 0.6f, 1.5f, 0.05f, "%.2f"},
	{pointer, "RayLength", "Длина луча", &Settings::ray_length, 1.0f, 500.0f, 1.0f, "%.0f см", ImGuiSliderFlags_Logarithmic},
	{pointer, "RayThickness", "Толщина луча", &Settings::ray_thickness, 0.3f, 4.0f, 0.1f, "%.1f"},
	{pointer, "PointerPitch", "Наклон луча", &Settings::pointer_pitch, -60.0f, 60.0f, 1.0f, "%.0f°"},
	{pointer, "PointerYaw", "Поворот луча внутрь/наружу", &Settings::pointer_yaw, -45.0f, 45.0f, 1.0f, "%.0f°"},
	{wheel, "WheelLock", "Угол до упора", &Settings::wheel_lock, 60.0f, 450.0f, 5.0f, "%.0f°"},
	{wheel, "GrabDistance", "Дистанция захвата", &Settings::grab_distance, 4.0f, 30.0f, 1.0f, "%.0f см"},
	{panel, "StillAngle", "Догоняет взгляд после поворота на", &Settings::still_angle, 15.0f, 180.0f, 5.0f, "%.0f°"},
	{cabin_controls, "ControlReach", "Дистанция захвата", &Settings::control_reach, 3.0f, 25.0f, 1.0f, "%.0f см"},
	{cabin_controls, "KeyTurn", "Поворот руки до запуска", &Settings::key_turn, 25.0f, 120.0f, 5.0f, "%.0f°"},
	{cabin_controls, "StalkTravel", "Ход рычагов вверх/вниз", &Settings::stalk_travel, 1.0f, 8.0f, 0.5f, "%.1f см"},
	{cabin_controls, "StalkHand", "Кисть на рычагах: ближе/дальше", &Settings::stalk_hand, -8.0f, 8.0f, 0.5f, "%.1f см"},
};

struct ItemSlider
{
	const char *key;
	const char *label;
	float ItemTuning::*value;
	float low;
	float high;
	float step;
	const char *format;
	ImGuiSliderFlags flags{0};
};

constexpr std::string_view item_prefix{"Item."};

constexpr ItemSlider item_sliders[]{
	{"ItemPitch", "Наклон вверх/вниз", &ItemTuning::pitch, -180.0f, 180.0f, 1.0f, "%.0f°"},
	{"ItemYaw", "Поворот влево/вправо", &ItemTuning::yaw, -180.0f, 180.0f, 1.0f, "%.0f°"},
	{"ItemRoll", "Вращение", &ItemTuning::roll, -180.0f, 180.0f, 1.0f, "%.0f°"},
	{"ItemForward", "Сдвиг вперёд", &ItemTuning::forward, -50.0f, 50.0f, 0.5f, "%.1f см"},
	{"ItemUp", "Сдвиг вверх", &ItemTuning::up, -50.0f, 50.0f, 0.5f, "%.1f см"},
	{"ItemSide", "Сдвиг вправо", &ItemTuning::side, -50.0f, 50.0f, 0.5f, "%.1f см"},
	{"ItemSize", "Размер", &ItemTuning::size, 0.2f, 3.0f, 0.05f, "%.2f"},
};

template <typename Owner, typename Row> bool draw_slider(Owner &settings, const Row &slider)
{
	float &value = settings.*slider.value;
	const float before = value;
	const float button = ImGui::GetFrameHeight();
	const float gap = ImGui::GetStyle().ItemInnerSpacing.x;
	ImGui::PushID(slider.key);
	ImGui::TextUnformatted(slider.label);
	ImGui::PushButtonRepeat(true);
	if(ImGui::Button("-", {button, button})) {
		value -= slider.step;
	}
	ImGui::SameLine(0.0f, gap);
	ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - button - gap);
	ImGui::SliderFloat("##value", &value, slider.low, slider.high, slider.format,
					   ImGuiSliderFlags_AlwaysClamp | slider.flags);
	ImGui::SameLine(0.0f, gap);
	if(ImGui::Button("+", {button, button})) {
		value += slider.step;
	}
	ImGui::PopButtonRepeat();
	ImGui::PopID();
	value = std::clamp(value, slider.low, slider.high);
	return value != before;
}

} // namespace

bool Settings::draw()
{
	bool changed = false;
	for(int section = 0; section < (int)std::size(sections); ++section) {
		if(!ImGui::CollapsingHeader(sections[section], ImGuiTreeNodeFlags_DefaultOpen)) {
			continue;
		}
		for(const auto &toggle : toggles) {
			if(toggle.section == section) {
				changed |= ImGui::Checkbox(toggle.label, &(this->*toggle.value));
			}
		}
		for(const auto &slider : sliders) {
			if(slider.section == section) {
				changed |= draw_slider(*this, slider);
			}
		}
	}
	return changed;
}

ItemTuning Settings::item(const std::string &name) const
{
	const auto it = items.find(name);
	return it != items.end() ? it->second : ItemTuning{};
}

bool Settings::draw_item(const std::string &name)
{
	if(name.empty() || !(item_in_hand || foot_hand)) {
		return false;
	}
	ImGui::TextWrapped("В руке: %s. Подстройка запоминается для каждого предмета отдельно.",
					   name.c_str());
	auto tuning = item(name);
	bool changed = false;
	for(const auto &slider : item_sliders) {
		changed |= draw_slider(tuning, slider);
	}
	if(ImGui::Button("Сбросить этот предмет")) {
		tuning = {};
		changed = true;
	}
	if(changed) {
		items[name] = tuning;
	}
	return changed;
}

bool Settings::read(std::string_view line)
{
	const auto split = line.find('=');
	if(split == std::string_view::npos) {
		return false;
	}
	const auto key = line.substr(0, split);
	const auto text = line.substr(split + 1);
	if(key.starts_with(item_prefix) && key.size() > item_prefix.size()) {
		ItemTuning tuning;
		auto at = text.data();
		const auto end = text.data() + text.size();
		for(const auto &slider : item_sliders) {
			float value = 0.0f;
			const auto part = std::from_chars(at, end, value);
			if(part.ec != std::errc{} || !std::isfinite(value)) {
				return false;
			}
			tuning.*slider.value = std::clamp(value, slider.low, slider.high);
			at = part.ptr < end && *part.ptr == ',' ? part.ptr + 1 : part.ptr;
		}
		items[std::string{key.substr(item_prefix.size())}] = tuning;
		return true;
	}
	float number = 0.0f;
	const auto parsed = std::from_chars(text.data(), text.data() + text.size(), number);
	if(parsed.ec != std::errc{} || !std::isfinite(number)) {
		return false;
	}
	for(const auto &toggle : toggles) {
		if(key == toggle.key) {
			this->*toggle.value = number != 0.0f;
			return true;
		}
	}
	for(const auto &slider : sliders) {
		if(key == slider.key) {
			this->*slider.value = std::clamp(number, slider.low, slider.high);
			return true;
		}
	}
	return false;
}

std::string Settings::write() const
{
	std::string out;
	char line[96];
	for(const auto &toggle : toggles) {
		snprintf(line, sizeof(line), "%s=%d\n", toggle.key, (int)(this->*toggle.value));
		out += line;
	}
	for(const auto &slider : sliders) {
		snprintf(line, sizeof(line), "%s=%.3f\n", slider.key, this->*slider.value);
		out += line;
	}
	for(const auto &[name, tuning] : items) {
		if(tuning == ItemTuning{}) {
			continue;
		}
		out += std::string{item_prefix} + name + "=";
		for(const auto &slider : item_sliders) {
			snprintf(line, sizeof(line), &slider == item_sliders ? "%.3f" : ",%.3f",
					 tuning.*slider.value);
			out += line;
		}
		out += "\n";
	}
	return out;
}

} // namespace motion
