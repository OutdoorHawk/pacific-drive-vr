#include <atomic>
#include <codecvt>
#include <locale>
#include <memory>
#include <mutex>
#include <sstream>

#include <Windows.h>

// only really necessary if you want to render to the screen
#include "imgui/imgui_impl_dx11.h"
#include "imgui/imgui_impl_dx12.h"
#include "imgui/imgui_impl_win32.h"
#include "imgui_internal.h"

#include "rendering/d3d11.hpp"
#include "rendering/d3d12.hpp"

#include "uevr/Plugin.hpp"

#include "pdsdk/MainCharacter.hpp"
#include "pdsdk/MainCharacterManager.hpp"
#include "pdsdk/PlayerCarIntro.hpp"
#include "pdsdk/PlayerCarNew.hpp"

#include "Math.hpp"
#include "motion/HoldButton.hpp"
#include "motion/MotionControls.hpp"
#include "motion/StationView.hpp"
#include "motion/OpenXRInput.hpp"

using namespace uevr;

class PacificDrivePlugin : public uevr::Plugin
{
  public:
	PacificDrivePlugin() = default;

	void on_initialize() override
	{
		ImGui::CreateContext();
		std::atexit([] { new D3D12(g_d3d12); });
	}

	void on_present() override
	{
		std::scoped_lock _{m_imgui_mutex};

		if(!m_initialized) {
			if(!initialize_imgui()) {
				API::get()->log_info("Failed to initialize imgui");
				return;
			} else {
				API::get()->log_info("Initialized imgui");
			}
		}

		const auto renderer_data = API::get()->param()->renderer;

		if(!API::get()->param()->vr->is_hmd_active()) {
			if(!m_was_rendering_desktop) {
				m_was_rendering_desktop = true;
				on_device_reset();
				return;
			}

			m_was_rendering_desktop = true;

			if(!m_ui_running) {
				return;
			}
			if(renderer_data->renderer_type == UEVR_RENDERER_D3D11) {
				ImGui_ImplDX11_NewFrame();
				g_d3d11.render_imgui();
			} else if(renderer_data->renderer_type == UEVR_RENDERER_D3D12) {
				auto command_queue = (ID3D12CommandQueue *)renderer_data->command_queue;

				if(command_queue == nullptr) {
					return;
				}

				ImGui_ImplDX12_NewFrame();
				g_d3d12.render_imgui();
			}
		}
	}

	void on_device_reset() override
	{
		std::scoped_lock _{m_imgui_mutex};

		const auto renderer_data = API::get()->param()->renderer;

		if(renderer_data->renderer_type == UEVR_RENDERER_D3D11) {
			ImGui_ImplDX11_Shutdown();
			g_d3d11 = {};
		}

		if(renderer_data->renderer_type == UEVR_RENDERER_D3D12) {
			g_d3d12.reset();
			ImGui_ImplDX12_Shutdown();
			g_d3d12 = {};
		}

		m_initialized = false;
	}

	void on_post_render_vr_framework_dx11(ID3D11DeviceContext *context, ID3D11Texture2D *texture,
										  ID3D11RenderTargetView *rtv) override
	{
		const auto vr_active = API::get()->param()->vr->is_hmd_active();

		if(!m_initialized || !vr_active) {
			return;
		}

		if(m_was_rendering_desktop) {
			m_was_rendering_desktop = false;
			on_device_reset();
			return;
		}

		if(!m_ui_running) {
			return;
		}

		std::scoped_lock _{m_imgui_mutex};

		D3D11_TEXTURE2D_DESC desc{};
		texture->GetDesc(&desc);
		m_menu_pixels = {(float)desc.Width, (float)desc.Height};

		ImGui_ImplDX11_NewFrame();
		g_d3d11.render_imgui_vr(context, rtv);
	}

	void on_post_render_vr_framework_dx12(ID3D12GraphicsCommandList *command_list,
										  ID3D12Resource *rt,
										  D3D12_CPU_DESCRIPTOR_HANDLE *rtv) override
	{
		const auto vr_active = API::get()->param()->vr->is_hmd_active();

		if(!m_initialized || !vr_active) {
			return;
		}

		if(m_was_rendering_desktop) {
			m_was_rendering_desktop = false;
			on_device_reset();
			return;
		}

		if(!m_ui_running) {
			return;
		}

		std::scoped_lock _{m_imgui_mutex};

		const auto desc = rt->GetDesc();
		m_menu_pixels = {(float)desc.Width, (float)desc.Height};

		ImGui_ImplDX12_NewFrame();
		g_d3d12.render_imgui_vr(command_list, rtv);
	}

	bool on_message(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam) override
	{
		ImGui_ImplWin32_WndProcHandler(hwnd, msg, wparam, lparam);

		return !ImGui::GetIO().WantCaptureMouse && !ImGui::GetIO().WantCaptureKeyboard;
	}

	void on_pre_engine_tick(API::UGameEngine *engine, float delta) override
	{
		motion::MotionControls::get().begin_frame();
		plugin_on_pre_engine_tick(engine, delta);
		hold_menu();

		if(m_initialized && keep_ui_running(delta)) {
			std::scoped_lock _{m_imgui_mutex};

			ImGui_ImplWin32_NewFrame();
			feed_vr_pointer();
			ImGui::NewFrame();

			internal_frame();

			ImGui::EndFrame();
			ImGui::Render();
		}
	}

	/*
		remap how system button works
		* short press - 'select' -> inventory
		* long press - 'start' -> load/save/quit menu (only without the Steam Frame layout)
		* 1 second - recenter view and set standing origin
		* longer press - 'select' push and hold -> toggle quest list mode
	*/
	void on_xinput_get_state(uint32_t *retval, uint32_t user_index, XINPUT_STATE *state) override
	{
		if(API::get()->param()->vr->get_lowest_xinput_index() == user_index) {
			restore_sticks(state->Gamepad);
			m_pad = state->Gamepad;
			if(m_menu_hovered) {
				state->Gamepad.bLeftTrigger = state->Gamepad.bRightTrigger = 0;
			}
		}
		remap_system_button(user_index, state);

		if(API::get()->param()->vr->get_lowest_xinput_index() == user_index &&
		   !API::get()->param()->functions->is_drawing_ui()) {
			motion::MotionControls::get().on_xinput(*state);
		}
	}

	void on_pre_calculate_stereo_view_offset(UEVR_StereoRenderingDeviceHandle, int view_index,
											 float world_to_meters, UEVR_Vector3f *position,
											 UEVR_Rotatorf *rotation, bool is_double) override
	{
		if(!is_double) {
			motion::MotionControls::get().on_view(*position, *rotation,
												  world_to_meters * m_world_scale);
		}
	}

	bool keep_ui_running(float delta)
	{
		m_ui_linger =
			API::get()->param()->functions->is_drawing_ui() ? ui_linger : m_ui_linger - delta;
		m_ui_running = m_ui_linger > 0.0f;
		return m_ui_running;
	}

	void hold_menu()
	{
		const auto vr = API::get()->param()->vr;
		const bool open = API::get()->param()->functions->is_drawing_ui();
		if(open) {
			vr->set_aim_allowed(false);
		} else if(m_aim_frozen) {
			vr->set_aim_allowed(!m_player_in_car);
		}
		m_aim_frozen = open;
	}

	void restore_sticks(XINPUT_GAMEPAD &pad)
	{
		const auto vr = API::get()->param()->vr;
		if(!vr->is_hmd_active()) {
			return;
		}
		for(const int hand : {0, 1}) {
			UEVR_Vector2f known{};
			hand == 0 ? vr->get_joystick_axis(vr->get_left_joystick_source(), &known)
					  : vr->get_joystick_axis(vr->get_right_joystick_source(), &known);
			const auto stick = motion::OpenXRInput::get().stick(hand);
			if(known.x != 0.0f || known.y != 0.0f || glm::length(stick) < 0.2f) {
				continue;
			}
			auto &x = hand == 0 ? pad.sThumbLX : pad.sThumbRX;
			auto &y = hand == 0 ? pad.sThumbLY : pad.sThumbRY;
			x = (SHORT)(std::clamp(stick.x, -1.0f, 1.0f) * 32767.0f);
			y = (SHORT)(std::clamp(stick.y, -1.0f, 1.0f) * 32767.0f);
			if(!m_sticks_restored) {
				m_sticks_restored = true;
				API::get()->log_info("Sticks are read directly, profile %s",
									 motion::OpenXRInput::get().profile().c_str());
			}
		}
	}

	void remap_system_button(uint32_t user_index, XINPUT_STATE *state)
	{
		const auto param = API::get()->param();
		const auto vr = param->vr;

		if(vr->get_lowest_xinput_index() != user_index) {
			return;
		}
		if(!vr->is_using_controllers() ||
		   param->functions->is_drawing_ui() || m_last_aim_method == AimMethod::GAME) {

			m_select = {};

			return;
		}

		state->Gamepad.wButtons &= ~XINPUT_GAMEPAD_START;
		state->Gamepad.wButtons &= ~XINPUT_GAMEPAD_BACK;

		const auto a_system_button = vr->get_action_handle("/actions/default/in/SystemButton");
		const auto is_system_button_down =
			vr->is_action_active(a_system_button, vr->get_left_joystick_source());
		if(vr->is_action_active(a_system_button, vr->get_right_joystick_source())) {
			state->Gamepad.wButtons |= XINPUT_GAMEPAD_START;
		}
		const auto now = std::chrono::steady_clock::now();
		const float seconds = std::chrono::duration<float>(now - m_started).count();
		const auto event = m_select.update(is_system_button_down, seconds, recenter_hold);
		if(event == motion::HoldButton::Event::hold) {
			m_recenter_wanted = true;
		} else if(event == motion::HoldButton::Event::tap) {
			const bool start =
				!motion::MotionControls::get().full_layout() && m_select.held > start_hold;
			m_pulse = start ? XINPUT_GAMEPAD_START : XINPUT_GAMEPAD_BACK;
			m_pulse_until = now + std::chrono::milliseconds(80);
			API::get()->log_info("System button: %s after %.2f s", start ? "start" : "select",
								 m_select.held);
		}
		if(m_select.down && m_select.held > select_hold) {
			state->Gamepad.wButtons |= XINPUT_GAMEPAD_BACK;
		}
		if(now < m_pulse_until) {
			state->Gamepad.wButtons |= m_pulse;
		}
	}

  private:
	enum CarEnterExit
	{
		Enter,
		Exit
	};

	enum AimMethod : int32_t
	{
		GAME,
		HEAD,
		RIGHT_CONTROLLER,
		LEFT_CONTROLLER,
		TWO_HANDED_RIGHT,
		TWO_HANDED_LEFT,
	};

	enum AimHand
	{
		LEFT = 0,
		RIGHT
	};

	struct Identity
	{
		const void *object{};
		int32_t name{0};
		int32_t number{0};

		bool operator==(const Identity &) const = default;

		static Identity of(const void *object)
		{
			const auto name = ((const API::UObject *)object)->get_fname();
			return {object, name->comparison_index, name->number};
		}
	};

	static void *ini_handler_read_open(ImGuiContext *, ImGuiSettingsHandler *, const char *name)
	{
		ImGuiID id = ImHashStr(name);
		ImGuiWindowSettings *settings = new ImGuiWindowSettings();
		settings->ID = id;
		settings->WantApply = true;
		return (void *)settings;
	}

	static void ini_handler_read_line(ImGuiContext *ctx, ImGuiSettingsHandler *handler, void *entry,
									  const char *line)
	{
		int car_autostart = 0;

		if(sscanf(line, "CarAutoStartEnable=%d", &car_autostart) == 1) {
			m_car_autostart_allowed = (car_autostart == 1);
		}

		motion::MotionControls::get().settings.read(line);
	}

	static void ini_handler_write_all(ImGuiContext *ctx, ImGuiSettingsHandler *handler,
									  ImGuiTextBuffer *buf)
	{
		buf->reserve(buf->size() + 700); // ballpark reserve
		buf->append("[UserData][Pacific Drive Plugin]\n");
		buf->appendf("CarAutoStartEnable=%d\n", m_car_autostart_allowed);
		buf->append(motion::MotionControls::get().settings.write().c_str());
		buf->append("\n");
	}

	bool initialize_imgui()
	{
		if(m_initialized) {
			return true;
		}

		std::scoped_lock _{m_imgui_mutex};

		IMGUI_CHECKVERSION();
		ImGui::CreateContext();

		static const auto imgui_ini =
			API::get()->get_persistent_dir(L"pacific_drive_plugin.ini").string();
		ImGui::GetIO().IniFilename = imgui_ini.c_str();
		ImGui::GetIO().IniSavingRate = 0.5f;

		ImGuiSettingsHandler ini_handler;
		ini_handler.TypeName = "UserData";
		ini_handler.TypeHash = ImHashStr("UserData");
		ini_handler.ReadOpenFn = &ini_handler_read_open;
		ini_handler.ReadLineFn = &ini_handler_read_line;
		ini_handler.WriteAllFn = &ini_handler_write_all;

		ImGuiContext &g = *GImGui;
		IM_ASSERT(g.Initialized);

		if(!ImGui::FindSettingsHandler("UserData")) {
			g.SettingsHandlers.push_back(ini_handler);
		}

		const auto renderer_data = API::get()->param()->renderer;

		DXGI_SWAP_CHAIN_DESC swap_desc{};
		auto swapchain = (IDXGISwapChain *)renderer_data->swapchain;
		swapchain->GetDesc(&swap_desc);

		m_wnd = swap_desc.OutputWindow;
		load_font(swap_desc.BufferDesc.Height);

		if(!ImGui_ImplWin32_Init(m_wnd)) {
			return false;
		}

		if(renderer_data->renderer_type == UEVR_RENDERER_D3D11) {
			if(!g_d3d11.initialize()) {
				return false;
			}
		} else if(renderer_data->renderer_type == UEVR_RENDERER_D3D12) {
			if(!g_d3d12.initialize()) {
				return false;
			}
		}

		m_initialized = true;
		return true;
	}

	void load_font(uint32_t screen_height)
	{
		auto &fonts = *ImGui::GetIO().Fonts;
		if(!fonts.Fonts.empty()) {
			return;
		}
		const float scale = std::clamp((float)screen_height / 1080.0f, 0.75f, 3.0f);
		wchar_t windows[MAX_PATH]{};
		GetWindowsDirectoryW(windows, MAX_PATH);
		const auto file = std::filesystem::path{windows} / "Fonts" / "segoeui.ttf";
		static const ImWchar ranges[]{0x0020, 0x00FF, 0x0400, 0x04FF, 0x2010, 0x2026, 0};
		if(!std::filesystem::exists(file) ||
		   !fonts.AddFontFromFileTTF(file.string().c_str(), 21.0f * scale, nullptr, ranges)) {
			API::get()->log_error("Menu font was not loaded");
			fonts.AddFontDefault();
		}
		ImGui::GetStyle().ScaleAllSizes(scale);
	}

	bool menu_point(int hand, const motion::MenuPanel &panel, glm::vec2 &uv) const
	{
		const auto vr = API::get()->param()->vr;
		glm::vec3 position{};
		glm::quat rotation{1.0f, 0.0f, 0.0f, 0.0f};
		vr->get_aim_pose(hand == 0 ? vr->get_left_controller_index()
								   : vr->get_right_controller_index(),
						 (UEVR_Vector3f *)&position, (UEVR_Quaternionf *)&rotation);
		return panel.hit(position, rotation * glm::vec3{0.0f, 0.0f, -1.0f}, uv);
	}

	motion::MenuPanel menu_panel() const
	{
		const auto vr = API::get()->param()->vr;
		glm::vec3 origin{};
		glm::quat rotation{1.0f, 0.0f, 0.0f, 0.0f};
		if(API::VR::get_mod_value<std::string>("UI_Framework_FollowView").starts_with("true")) {
			vr->get_pose(vr->get_hmd_index(), (UEVR_Vector3f *)&origin,
						 (UEVR_Quaternionf *)&rotation);
		} else {
			vr->get_standing_origin((UEVR_Vector3f *)&origin);
			vr->get_rotation_offset((UEVR_Quaternionf *)&rotation);
			rotation = glm::inverse(rotation);
		}
		return motion::MenuPanel::make(origin, rotation, mod_number("UI_Framework_Distance", 1.75f),
									   mod_number("UI_Framework_Size", 2.0f), m_menu_pixels.x,
									   m_menu_pixels.y);
	}

	static float mod_number(const char *name, float fallback)
	{
		const auto text = API::VR::get_mod_value<std::string>(name);
		const float value = std::strtof(text.c_str(), nullptr);
		return value > 0.0f ? value : fallback;
	}

	void feed_vr_pointer()
	{
		const auto vr = API::get()->param()->vr;
		auto &io = ImGui::GetIO();
		int hand = -1;
		glm::vec2 uv{};
		const auto trigger = vr->get_action_handle("/actions/default/in/Trigger");
		const auto pressed = [&](int i) {
			return vr->is_action_active(trigger, i == 0 ? vr->get_left_joystick_source()
														: vr->get_right_joystick_source());
		};
		if(API::get()->param()->functions->is_drawing_ui() && vr->is_hmd_active() &&
		   vr->is_using_controllers() && m_menu_pixels.x > 0.0f && m_menu_pixels.y > 0.0f) {
			const auto panel = menu_panel();
			glm::vec2 other{};
			if(menu_point(m_menu_hand, panel, uv)) {
				hand = m_menu_hand;
			}
			if(!(hand >= 0 && pressed(hand)) && menu_point(1 - m_menu_hand, panel, other) &&
			   (hand < 0 || pressed(1 - m_menu_hand))) {
				hand = m_menu_hand = 1 - m_menu_hand;
				uv = other;
			}
		}
		if(hand < 0) {
			if(m_menu_pointing) {
				io.AddMouseButtonEvent(0, false);
				io.AddMousePosEvent(-FLT_MAX, -FLT_MAX);
			}
			m_menu_pointing = m_menu_hovered = io.MouseDrawCursor = false;
			return;
		}
		const auto target = uv * m_menu_pixels;
		m_menu_cursor = m_menu_pointing ? glm::mix(m_menu_cursor, target, 0.35f) : target;
		m_menu_pointing = true;
		io.AddMousePosEvent(m_menu_cursor.x, m_menu_cursor.y);
		io.AddMouseButtonEvent(0, pressed(hand));
		const float scroll = motion::OpenXRInput::get().stick(hand).y;
		if(std::abs(scroll) > 0.3f) {
			io.AddMouseWheelEvent(0.0f, scroll * io.DeltaTime * 12.0f);
		}
		m_menu_hovered = io.MouseDrawCursor = io.WantCaptureMouse;
	}

	void draw_uevr_slider(const char *label, const char *name, float low, float high,
						  const char *format)
	{
		float value = mod_number(name, low);
		ImGui::TextUnformatted(label);
		ImGui::PushID(name);
		ImGui::SetNextItemWidth(-1.0f);
		if(ImGui::SliderFloat("##value", &value, low, high, format, ImGuiSliderFlags_AlwaysClamp)) {
			API::VR::set_mod_value(name, value);
		}
		ImGui::PopID();
	}

	void draw_buttons()
	{
		static constexpr std::pair<WORD, const char *> names[]{
			{XINPUT_GAMEPAD_A, "A"},
			{XINPUT_GAMEPAD_B, "B"},
			{XINPUT_GAMEPAD_X, "X"},
			{XINPUT_GAMEPAD_Y, "Y"},
			{XINPUT_GAMEPAD_LEFT_SHOULDER, "LB"},
			{XINPUT_GAMEPAD_RIGHT_SHOULDER, "RB"},
			{XINPUT_GAMEPAD_LEFT_THUMB, "L3"},
			{XINPUT_GAMEPAD_RIGHT_THUMB, "R3"},
			{XINPUT_GAMEPAD_BACK, "Back"},
			{XINPUT_GAMEPAD_START, "Start"},
			{XINPUT_GAMEPAD_DPAD_UP, "Крестовина вверх"},
			{XINPUT_GAMEPAD_DPAD_DOWN, "Крестовина вниз"},
			{XINPUT_GAMEPAD_DPAD_LEFT, "Крестовина влево"},
			{XINPUT_GAMEPAD_DPAD_RIGHT, "Крестовина вправо"},
		};
		std::string text;
		for(const auto &[mask, name] : names) {
			if(m_pad.wButtons & mask) {
				text += std::string{text.empty() ? "" : ", "} + name;
			}
		}
		ImGui::Text("Нажато: %s", text.empty() ? "–" : text.c_str());
		ImGui::Text("Курки: %d / %d", m_pad.bLeftTrigger, m_pad.bRightTrigger);
		ImGui::Text("Левый стик: %.1f, %.1f", m_pad.sThumbLX / 32767.0f, m_pad.sThumbLY / 32767.0f);
		ImGui::Text("Правый стик: %.1f, %.1f", m_pad.sThumbRX / 32767.0f, m_pad.sThumbRY / 32767.0f);
	}

	void internal_frame()
	{
		if(!API::get()->param()->functions->is_drawing_ui()) {
			return;
		}

		auto &controls = motion::MotionControls::get();
		const auto screen = ImGui::GetIO().DisplaySize;
		ImGui::SetNextWindowPos({screen.x * 0.63f, screen.y * 0.04f}, ImGuiCond_FirstUseEver);
		ImGui::SetNextWindowSize({screen.x * 0.35f, screen.y * 0.9f}, ImGuiCond_FirstUseEver);
		if(ImGui::Begin("Pacific Drive VR")) {
			ImGui::TextWrapped("Нажимать – курок, листать – стик той же руки.");
			bool changed = controls.settings.draw();
			changed |= controls.settings.draw_item(motion::HandItem::get().name());
			if(ImGui::CollapsingHeader("Игра и экран", ImGuiTreeNodeFlags_DefaultOpen)) {
				changed |= ImGui::Checkbox("Заводить машину при посадке", &m_car_autostart_allowed);
				draw_uevr_slider("Масштаб мира", "VR_WorldScale", 0.5f, 2.0f, "%.2f");
				draw_uevr_slider("Расстояние до интерфейса", "UI_Distance", 0.5f, 10.0f, "%.1f м");
				draw_uevr_slider("Размер интерфейса", "UI_Size", 0.5f, 10.0f, "%.1f м");
			}
			if(ImGui::CollapsingHeader("Проверка кнопок", ImGuiTreeNodeFlags_DefaultOpen)) {
				controls.draw_status();
				draw_buttons();
			}
			ImGui::Separator();
			if(ImGui::Button("Сбросить настройки рук, луча, руля и предметов")) {
				controls.settings = {};
				changed = true;
			}
			if(changed) {
				ImGui::MarkIniSettingsDirty();
			}
		}
		ImGui::End();
	}

	template <PlayerCarConcept T>
	void plugin_car_autostart_on_car_enter_exit(PlayerCarInterface<T> *const player_car,
												CarEnterExit state)
	{
		if(!m_car_autostart_allowed) {
			return;
		}

		if(state == CarEnterExit::Enter) {
			player_car->toggle_ignition_state(PlayerCar::IgnitionState::On);
			player_car->toggle_gearbox_state(PlayerCar::GearBoxState::Drive);
		} else {
			player_car->toggle_ignition_state(PlayerCar::IgnitionState::Off);
			player_car->toggle_gearbox_state(PlayerCar::GearBoxState::Park);
		}
	}

	template <PlayerCarConcept T>
	void plugin_car_controller_aim_on_car_enter_exit(PlayerCarInterface<T> *const player_car,
													 CarEnterExit state)
	{
		if(state == CarEnterExit::Enter) {
		} else {
			// prevent on foot camera from getting misaligned
			player_car->reset_camera();
		}
	}

	template <PlayerCarConcept T>
	void process_car_enter_exit(MainCharacter *const main_character,
								PlayerCarInterface<T> *const player_car, float delta)
	{
		bool current_player_in_car = main_character->is_player_in_car() || m_force_player_in_car;

		if((current_player_in_car != m_player_in_car) && (m_intro_car_used == false)) {
			if(current_player_in_car) {
				API::get()->log_info("CarEnterExit::Enter");

				// player entered car event
				plugin_car_controller_aim_on_car_enter_exit(player_car, CarEnterExit::Enter);
				plugin_car_autostart_on_car_enter_exit(player_car, CarEnterExit::Enter);
			} else {
				API::get()->log_info("CarEnterExit::Exit");

				// player exited car event
				plugin_car_controller_aim_on_car_enter_exit(player_car, CarEnterExit::Exit);
				plugin_car_autostart_on_car_enter_exit(player_car, CarEnterExit::Exit);
			}
		}

		m_player_in_car = current_player_in_car;
	}

	template <PlayerCarConcept T>
	void process_controller_aim(MainCharacter *const main_character,
								PlayerCarInterface<T> *const player_car, float delta)
	{
		glm::vec3 og_controller_pos{};
		glm::quat og_controller_rot{};
		glm::quat rotation_offset{};
		glm::vec3 right_controller_forward{};
		glm::vec3 standing_origin{};

		const bool player_in_car = m_player_in_car;

		const auto vr = API::get()->param()->vr;

		// UEVR will obscure true aim method behind AimMode::Game when aim is not allowed
		const auto aim_method =
			(vr->is_aim_allowed()) ? (AimMethod)vr->get_aim_method() : m_last_aim_method;

		bool is_using_controller =
			(aim_method == AimMethod::LEFT_CONTROLLER || aim_method == AimMethod::RIGHT_CONTROLLER);

		const auto controller_index = (aim_method == AimMethod::RIGHT_CONTROLLER)
										  ? vr->get_right_controller_index()
										  : vr->get_left_controller_index();

		vr->get_aim_pose(controller_index, (UEVR_Vector3f *)&og_controller_pos,
						 (UEVR_Quaternionf *)&og_controller_rot);
		vr->get_rotation_offset((UEVR_Quaternionf *)&rotation_offset);

		right_controller_forward = og_controller_rot * glm::vec3{0.0f, 0.0f, 1.0f};

		// We need to construct a sightline from the standing origin to the direction the controller
		// is facing This is so the camera will be facing a more correct direction rather than the
		// raw controller rotation
		const auto right_controller_end = og_controller_pos + (right_controller_forward * 1000.0f);

		vr->get_standing_origin((UEVR_Vector3f *)&standing_origin);
		const auto adjusted_forward = glm::normalize(right_controller_end - standing_origin);
		const auto target_forward = utility::math::to_quat(adjusted_forward);

		const auto controller_rot = glm::normalize(rotation_offset * target_forward);

		auto spherical_distance = glm::dot(controller_rot, m_last_aim_rot);
		if(spherical_distance < 0.0f) {
			// we do this because we want to rotate the shortest distance
			spherical_distance = -spherical_distance;
		}
		const auto lerped_rotation = glm::slerp(m_last_aim_rot, controller_rot,
												std::min(delta, 0.1f) * 15.0f * spherical_distance);
		m_last_aim_rot = controller_rot;

		auto m_euler_new = glm::degrees(utility::math::euler_angles_from_steamvr(lerped_rotation));

		if(m_last_aim_method == aim_method) {
			m_euler_delta.x = m_euler_new.x - m_euler.x;
			m_euler_delta.y = m_euler_new.y - m_euler.y;
			m_euler_delta.z = m_euler_new.z - m_euler.z;
		} else {
			m_euler_delta = {};
		}

		if(player_in_car) {
			vr->set_aim_allowed(false);

			if(is_using_controller) {
				player_car->look_left_right(m_euler_delta.y);
				player_car->look_up_down(-m_euler_delta.x);
			}
		}

		m_euler = m_euler_new;
		m_last_aim_method = aim_method;
	}

	template <PlayerCarConcept T>
	void process_hand_items(MainCharacter *const main_character,
							PlayerCarInterface<T> *const player_car, float delta)
	{
		const auto item = main_character->get_active_hand_item();

		const bool controller_aim = m_last_aim_method == AimMethod::LEFT_CONTROLLER ||
									m_last_aim_method == AimMethod::RIGHT_CONTROLLER;
		motion::MotionControls::get().hold_item(controller_aim ? nullptr : (API::UObject *)item,
												item ? item->get_scale().x : 1.0f);

		if(!item) {
			m_active_item = {};
			return;
		}

		const auto identity = Identity::of(item);

		if(m_active_item != identity) {
			const auto item_name = item->get_full_name();
			API::get()->log_info("Item equipped: %ls", item_name.c_str());

			const auto new_scale = item->get_scale();
			API::get()->log_info("Type: %s scale X:%f, y:%f, z:%f",
								 BaseHandManifestation::type_to_str(item->get_type()).c_str(),
								 new_scale.x, new_scale.y, new_scale.z);

			if(!controller_aim) {
				m_active_item = identity;
				return;
			}
			item->set_actor_scale3d(&new_scale);

			API::UObject *attach_component = nullptr;

			const auto static_mesh_component_class =
				API::get()->find_uobject<API::UClass>(L"Class /Script/Engine.StaticMeshComponent");
			if(static_mesh_component_class) {
				const auto components = item->get_components_by_class(static_mesh_component_class);

				if(components.size()) {
					attach_component = components[0];
				}
			} else {
				API::get()->log_error("process_hand_items: static_mesh_component_class NULL");
			}

			if(attach_component) {
				API::get()->log_info("attach_component: %ls",
									 attach_component->get_full_name().c_str());

				auto mc_state =
					API::UObjectHook::get_or_add_motion_controller_state(attach_component);
				if(mc_state) {
					mc_state->set_hand((m_last_aim_method == AimMethod::RIGHT_CONTROLLER)
										   ? AimHand::RIGHT
										   : AimHand::LEFT);

					const auto rot = item->get_rotation_offset();
					API::get()->log_info("Rotation quat w:%f, x:%f, y:%f, z:%f", rot.w, rot.x,
										 rot.y, rot.z);
					mc_state->set_rotation_offset(&rot);

					const auto offset = item->get_position_offset();
					mc_state->set_location_offset(&offset);

					mc_state->set_permanent(true);
				} else {
					API::get()->log_error("process_hand_items: mc_state NULL");
				}
			} else {
				API::get()->log_error("process_hand_items: attach_component NULL");
			}
		}

		m_active_item = identity;
	}

	template <PlayerCarConcept T>
	void process_on_level_load(MainCharacter *const main_character,
							   PlayerCarInterface<T> *const player_car, float delta)
	{
		const auto main_character_manager = MainCharacterManager::get_instance();
		if(!main_character_manager) {
			return;
		}

		const auto character_identity = Identity::of(main_character);
		const auto car_identity = Identity::of(player_car);

		if(character_identity != m_last_character || car_identity != m_last_car) {
			// new level or save game has been loaded

			API::get()->log_info("process_on_level_load");

			if(main_character_manager->get_main_character_movement_mode() ==
			   MainCharacterManager::ALS_MovementMode::Car) {
				// hack around get_player_in_car() not working on zone load
				API::get()->log_info("load_in_car_hack: activated");

				m_force_player_in_car = true;
			} else {
				API::get()->log_info("load_in_car_hack: not needed");

				m_force_player_in_car = false;
			}

			if(player_car->get_full_name().starts_with(L"BP_PlayerCar_Intro_")) {
				// don't trigger on car enter event in intro
				m_intro_car_used = true;
			} else {
				m_intro_car_used = false;
			}

			m_active_item = {};
			m_last_aim_method = AimMethod::GAME;
			m_euler_delta = {};

			m_select = {};
		}

		if(m_force_player_in_car && (main_character_manager->get_main_character_movement_mode() !=
									 MainCharacterManager::ALS_MovementMode::Car)) {
			// player got out of the car for the first time, disable the hack
			API::get()->log_info("load_in_car_hack: deactivated");

			m_force_player_in_car = false;
		}

		m_last_character = character_identity;
		m_last_car = car_identity;
	}

	void process_ui_enter_exit()
	{
		const bool is_drawing_ui = API::get()->param()->functions->is_drawing_ui();

		if(is_drawing_ui == last_is_is_drawing_ui) {
			return;
		}

		if(is_drawing_ui) {
			// menu enter event
		} else {
			// menu exit event
			ImGui::MarkIniSettingsDirty();
		}

		last_is_is_drawing_ui = is_drawing_ui;
	}

	template <PlayerCarConcept T>
	void plugin_on_pre_engine_tick_inner(MainCharacter *const main_character,
										 PlayerCarInterface<T> *const player_car, float delta)
	{
		process_ui_enter_exit();
		process_on_level_load(main_character, player_car, delta);
		process_car_enter_exit(main_character, player_car, delta);
		process_controller_aim(main_character, player_car, delta);
		motion::StationView::get().tick(m_player_in_car, delta);
		process_hand_items(main_character, player_car, delta);

		m_scale_refresh -= delta;
		if(m_scale_refresh <= 0.0f || API::get()->param()->functions->is_drawing_ui()) {
			m_scale_refresh = 1.0f;
			m_world_scale = mod_number("VR_WorldScale", 1.0f);
		}
		motion::MotionControls::get().on_tick((API::UObject *)player_car, m_player_in_car, delta);
		if(m_recenter_wanted.exchange(false)) {
			motion::MotionControls::get().recenter();
		}
	}

	void plugin_on_pre_engine_tick(API::UGameEngine *engine, float delta)
	{
		const auto main_character = MainCharacter::get_instance();
		if(!main_character) {
			return;
		}

		const auto player_car_intro = PlayerCarIntro::get_instance();
		const auto player_car_new = PlayerCarNew::get_instance(!player_car_intro);

		if(!player_car_new && !player_car_intro) {
			// force to look for PlayerCarIntro class so we can find instance on
			// normal gameplay -> menu -> intro transition
			PlayerCarIntro::static_class(true);

			return;
		}

		if(player_car_new) {
			plugin_on_pre_engine_tick_inner(main_character, player_car_new, delta);
		} else {
			plugin_on_pre_engine_tick_inner(main_character, player_car_intro, delta);
		}
	}

  private:
	HWND m_wnd{};
	float m_world_scale{1.0f};
	XINPUT_GAMEPAD m_pad{};
	WORD m_pulse{0};
	std::chrono::steady_clock::time_point m_pulse_until{};
	const std::chrono::steady_clock::time_point m_started{std::chrono::steady_clock::now()};
	motion::HoldButton m_select{};
	std::atomic<bool> m_recenter_wanted{false};
	bool m_sticks_restored{false};
	bool m_aim_frozen{false};
	glm::vec2 m_menu_pixels{};
	glm::vec2 m_menu_cursor{};
	int m_menu_hand{1};
	bool m_menu_pointing{false};
	bool m_menu_hovered{false};
	bool m_initialized{false};
	std::atomic<bool> m_ui_running{true};
	float m_ui_linger{ui_linger};
	float m_scale_refresh{0.0f};
	bool m_was_rendering_desktop{false};

	std::recursive_mutex m_imgui_mutex{};
	bool last_is_is_drawing_ui = false;

	static inline bool m_car_autostart_allowed = true;

	glm::vec3 m_euler{};
	glm::vec3 m_euler_delta{};
	glm::quat m_last_aim_rot{};

	bool m_player_in_car = false;
	bool m_force_player_in_car = false;
	bool m_intro_car_used = false;

	AimMethod m_last_aim_method = AimMethod::GAME;

	Identity m_active_item{};
	Identity m_last_character{};
	Identity m_last_car{};

	static constexpr float ui_linger = 3.0f;
	static constexpr float start_hold = 0.2f;
	static constexpr float recenter_hold = 1.0f;
	static constexpr float select_hold = 2.0f;
};

// Actually creates the plugin. Very important that this global is created.
// The fact that it's using std::unique_ptr is not important, as long as the constructor is called
// in some way.
std::unique_ptr<PacificDrivePlugin> g_plugin{new PacificDrivePlugin()};
