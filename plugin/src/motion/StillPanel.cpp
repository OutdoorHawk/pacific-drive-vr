#include "motion/StillPanel.hpp"

#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <mutex>

#include "motion/DispatchSlot.hpp"
#include "motion/PanelAnchor.hpp"
#include "uevr/API.hpp"

using uevr::API;

namespace motion {
namespace {

struct Pose
{
	float x, y, z, w;
	glm::vec3 position;
};

struct Layer
{
	int32_t type;
	const void *next;
	uint64_t flags;
	uint64_t space;
};

struct Image
{
	uint64_t swapchain;
	int32_t rect[4];
	uint32_t index;
};

struct ProjectionView
{
	int32_t type;
	const void *next;
	Pose pose;
	float fov[4];
	Image image;
};
static_assert(sizeof(ProjectionView) == 96);

struct Projection : Layer
{
	uint32_t count;
	const ProjectionView *views;
};

struct Panel : Layer
{
	uint32_t eyes;
	Image image;
	Pose pose;
};
static_assert(offsetof(Panel, pose) == 72);

struct FrameEnd
{
	int32_t type;
	const void *next;
	int64_t time;
	uint32_t blend;
	uint32_t count;
	const Layer *const *layers;
};

constexpr int32_t projection_type = 35;
constexpr int32_t quad_type = 36;
constexpr int32_t cylinder_type = 1000017000;

using EndFrame = int32_t (*)(void *, const FrameEnd *);

DispatchSlot g_slot{};
EndFrame g_original{};
std::atomic<int> g_inside{0};
PanelAnchor g_anchor{};

PanelPose from_openxr(const Pose &p)
{
	return {glm::normalize(glm::quat{p.w, p.x, p.y, p.z}), p.position};
}

void hold_still(const FrameEnd *frame)
{
	static auto last = std::chrono::steady_clock::now();
	auto &panel = StillPanel::get();
	if(!frame || !frame->layers || !panel.still) {
		g_anchor.reset();
		return;
	}
	const Projection *scene{};
	Panel *panels[8]{};
	int count = 0;
	for(uint32_t i = 0; i < frame->count; ++i) {
		const auto layer = frame->layers[i];
		if(!layer) {
			continue;
		}
		if(layer->type == projection_type) {
			scene = (const Projection *)layer;
		} else if((layer->type == quad_type || layer->type == cylinder_type) && count < 8) {
			panels[count++] = (Panel *)layer;
		}
	}
	if(!scene || scene->count < 2 || !scene->views || !count) {
		return;
	}
	const auto left = from_openxr(scene->views[0].pose), right = from_openxr(scene->views[1].pose);
	const auto now = std::chrono::steady_clock::now();
	const float delta = std::chrono::duration<float>(now - last).count();
	last = now;
	g_anchor.update({glm::slerp(left.rotation, right.rotation, 0.5f),
					 (left.position + right.position) * 0.5f},
					delta, panel.angle, panel.recenter.exchange(false) || delta > 2.0f);

	if(API::get()->param()->functions->is_drawing_ui()) {
		--count;
	}
	UEVR_Vector3f origin{};
	API::get()->param()->vr->get_standing_origin(&origin);
	for(int i = 0; i < count; ++i) {
		if(panels[i]->space != scene->space) {
			continue;
		}
		const auto placed =
			g_anchor.place(from_openxr(panels[i]->pose), {origin.x, origin.y, origin.z});
		panels[i]->pose = {placed.rotation.x, placed.rotation.y, placed.rotation.z,
						   placed.rotation.w, placed.position};
	}
}

int32_t end_frame(void *session, const FrameEnd *frame)
{
	++g_inside;
	hold_still(frame);
	const auto original = g_original;
	--g_inside;
	return original(session, frame);
}

void disconnect()
{
	if(g_slot.swap((void *)&end_frame, g_slot.original)) {
		for(int i = 0; i < 50 && (i < 2 || g_inside > 0); ++i) {
			Sleep(2);
		}
	}
	g_slot = {};
}

} // namespace

StillPanel &StillPanel::get()
{
	static StillPanel instance;
	return instance;
}

void StillPanel::tick(float delta)
{
	m_wait -= delta;
	if(m_wait > 0.0f) {
		return;
	}
	m_wait = 1.0f;
	const auto param = API::get()->param();
	if(!param->vr->is_openxr() || !param->vr->is_hmd_active()) {
		return;
	}
	const auto instance = (void *)param->openxr->get_xr_instance();
	if(instance != m_instance) {
		m_instance = instance;
		m_attempts = 0;
		m_connected = false;
		g_slot = {};
	}
	if(!m_connected && instance && m_attempts < 5) {
		++m_attempts;
		connect();
	}
}

void StillPanel::connect()
{
	const auto started = std::chrono::steady_clock::now();
	const auto found = DispatchSlot::find(GetModuleHandleW(L"UEVRBackend.dll"), m_instance);
	if(found.slot) {
		static const bool registered = std::atexit(&disconnect) == 0;
		g_original = (EndFrame)found.original;
		g_slot = found;
		m_connected = registered && found.swap(found.original, (void *)&end_frame);
	}
	API::get()->log_info("[Panel] still panel connected: %d, slot %p, %lld ms", m_connected,
						 found.slot,
						 std::chrono::duration_cast<std::chrono::milliseconds>(
							 std::chrono::steady_clock::now() - started)
							 .count());
}

} // namespace motion
