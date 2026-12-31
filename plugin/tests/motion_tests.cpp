#include <cstdio>
#include <fstream>
#include <vector>

#include "motion/Glove.hpp"
#include "motion/MotionMath.hpp"
#include "motion/CabinMotion.hpp"
#include "motion/GripAction.hpp"
#include "motion/HoldButton.hpp"
#include "motion/PanelAnchor.hpp"
#include "motion/PointerSwitch.hpp"
#include "motion/Settings.hpp"

using namespace motion;

static int failures = 0;

static void check(bool ok, const char *name, float got = 0.0f, float want = 0.0f)
{
	printf("%s  %s  got=%.3f want=%.3f\n", ok ? "ok  " : "FAIL", name, got, want);
	failures += !ok;
}

static void near_to(const char *name, float got, float want, float eps = 0.05f)
{
	check(std::abs(got - want) <= eps, name, got, want);
}

static WheelPose make_wheel(float roll, float tilt = -20.0f, float yaw = 0.0f)
{
	WheelPose w;
	w.center = {500.0f, -300.0f, 120.0f};
	w.axes = from_rotator({tilt, yaw, roll});
	w.roll = roll;
	w.shape = {20.0f, 3.0f, -5.0f, 5.0f};
	return w;
}

static glm::vec3 hand_at(const WheelPose &rest, float clockwise)
{
	const float a = glm::radians(clockwise);
	const auto b = rolled(rest.axes, -rest.roll);
	return rest.center + b.x * 3.0f + (b.y * std::sin(a) + b.z * std::cos(a)) * 21.0f;
}

static void steering_tests()
{
	const float lock = 135.0f;
	for(const float yaw : {0.0f, 77.0f, 180.0f, -130.0f}) {
		WheelDriver d;
		auto w = make_wheel(0.0f, -20.0f, yaw);
		glm::vec3 hands[2]{hand_at(w, -60.0f), hand_at(w, 60.0f)};
		d.grab(0, w, hands[0], {});
		d.grab(1, w, hands[1], {});
		near_to("grab does not move the wheel", d.roll, 0.0f);
		for(int i = 0; i <= 90; ++i) {
			w = make_wheel(d.roll * 0.4f, -20.0f, yaw);
			hands[0] = hand_at(w, -60.0f + i);
			hands[1] = hand_at(w, 60.0f + i);
			d.update(w, hands, lock);
		}
		near_to("two hands 90 clockwise", d.roll, 90.0f, 0.2f);
		d.release(1);
		for(int i = 90; i >= -30; --i) {
			w = make_wheel(d.roll * 0.4f, -20.0f, yaw);
			hands[0] = hand_at(w, -60.0f + i);
			d.update(w, hands, lock);
		}
		near_to("one hand back to -30", d.roll, -30.0f, 0.2f);
		hands[1] = hand_at(w, 100.0f);
		d.grab(1, w, hands[1], {});
		d.update(w, hands, lock);
		near_to("second grab keeps angle", d.roll, -30.0f, 0.2f);
		d.release(0);
		for(int i = 0; i <= 400; ++i) {
			w = make_wheel(d.roll, -20.0f, yaw);
			hands[1] = hand_at(w, 100.0f + i);
			d.update(w, hands, lock);
		}
		near_to("full turns stop at the lock", d.roll, lock, 0.01f);
		for(int i = 400; i >= 400 - 45 - 100; --i) {
			hands[1] = hand_at(w, 100.0f + i);
			d.update(w, hands, lock);
		}
		near_to("comes back from the lock", d.roll, lock - 100.0f, 0.5f);
		const auto rim = w.rim_point(d.grips[1].grab_angle, d.roll);
		near_to("snapped hand is on the rim", w.rim_distance(rim), 0.0f, 0.01f);
		d.release(1);
		check(!d.held() && d.driving(), "blends after release");
		for(int i = 0; i < 90; ++i) {
			d.blend_to(5.0f, 1.0f / 90.0f);
		}
		check(!d.driving(), "blend finishes");
	}

	WheelDriver d;
	const auto w = make_wheel(0.0f);
	glm::vec3 hands[2]{hand_at(w, 30.0f), {}};
	d.grab(0, w, hands[0], {});
	near_to("hand point matches rim point",
			glm::length(w.rim_point(d.grips[0].grab_angle, d.roll) - hands[0]), 1.0f, 0.05f);
	const auto drawn = d.grips[0].hand.attached_to(w.axes_at(d.roll));
	near_to("palm axis follows the rim",
			std::abs(glm::dot(drawn.x, w.rim_tangent(d.grips[0].grab_angle, d.roll))), 1.0f, 0.001f);
	const auto turned = w.axes_at(10.0f);
	near_to("positive roll lowers the right side", turned.y.z < w.axes.y.z, 1.0f);
}

static void curve_tests()
{
	for(const float v : {-1.0f, -0.5f, -0.05f, 0.0f, 0.02f, 0.3f, 0.8f, 1.0f}) {
		const auto raw = (short)(stick_for_steering(v) * 32767.0f);
		const float stick = std::max(std::abs(raw) / 32767.0f - 0.25f, 0.0f) / 0.75f;
		near_to("stick round trip", std::copysign(steering_curve(stick), v), v, 0.001f);
	}
}

static void space_tests()
{
	const Rotator view{12.0f, 35.0f, 0.0f};
	const auto space = ViewSpace::make({10, 20, 30}, view, {1, 0, 0, 0}, {0, 1.6f, 0}, 100, true);
	const auto expected = from_rotator({0.0f, 35.0f, 0.0f});
	const auto p = space.point({0.2f, 1.5f, -0.5f}) - glm::vec3{10, 20, 30};
	const auto want = expected.to_world({50.0f, 20.0f, -10.0f});
	near_to("tracking point to world", glm::length(p - want), 0.0f, 0.01f);
	const auto b = space.basis({1, 0, 0, 0});
	near_to("tracking basis to world", glm::length(b.x - expected.x) + glm::length(b.z - expected.z),
			0.0f, 0.001f);
	const auto full = ViewSpace::make({}, view, {1, 0, 0, 0}, {}, 100, false).basis({1, 0, 0, 0});
	near_to("undecoupled basis", glm::length(full.x - from_rotator(view).x), 0.0f, 0.001f);
	const Rotator r{-33.0f, 120.0f, 71.0f};
	const auto back = to_rotator(from_rotator(r));
	near_to("rotator round trip", std::abs(back.pitch - r.pitch) + std::abs(back.yaw - r.yaw) +
									  std::abs(back.roll - r.roll),
			0.0f, 0.01f);
	const auto dir = glm::normalize(glm::vec3{1, 2, -1});
	near_to("basis along", glm::length(basis_along(dir).x - dir), 0.0f, 0.001f);
	near_to("wrap", wrap_degrees(-190.0f), 170.0f);
}

struct Image
{
	int w, h;
	std::vector<unsigned char> rgb;
	std::vector<float> depth;
	Image(int w, int h) : w(w), h(h), rgb(w * h * 3, 40), depth(w * h, -1e9f) {}

	void triangle(const glm::vec3 (&p)[3], glm::vec3 color)
	{
		const auto area = [](glm::vec3 a, glm::vec3 b, glm::vec3 c) {
			return (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x);
		};
		const float full = area(p[0], p[1], p[2]);
		if(std::abs(full) < 1e-6f) {
			return;
		}
		const int x0 = std::max(0, (int)std::min({p[0].x, p[1].x, p[2].x}));
		const int x1 = std::min(w - 1, (int)std::max({p[0].x, p[1].x, p[2].x}) + 1);
		const int y0 = std::max(0, (int)std::min({p[0].y, p[1].y, p[2].y}));
		const int y1 = std::min(h - 1, (int)std::max({p[0].y, p[1].y, p[2].y}) + 1);
		for(int y = y0; y <= y1; ++y) {
			for(int x = x0; x <= x1; ++x) {
				const glm::vec3 q{x + 0.5f, y + 0.5f, 0};
				const float a = area(p[1], p[2], q) / full, b = area(p[2], p[0], q) / full;
				const float c = 1.0f - a - b;
				if(a < 0 || b < 0 || c < 0) {
					continue;
				}
				const float z = a * p[0].z + b * p[1].z + c * p[2].z;
				auto &d = depth[y * w + x];
				if(z <= d) {
					continue;
				}
				d = z;
				for(int k = 0; k < 3; ++k) {
					rgb[(y * w + x) * 3 + k] = (unsigned char)(255 * std::clamp(color[k], 0.0f, 1.0f));
				}
			}
		}
	}

	void save(const char *file)
	{
		std::ofstream out{file, std::ios::binary};
		const int row = (w * 3 + 3) & ~3, size = 54 + row * h;
		unsigned char head[54]{'B', 'M'};
		const auto put = [&](int at, int v) { memcpy(head + at, &v, 4); };
		put(2, size), put(10, 54), put(14, 40), put(18, w), put(22, h);
		head[26] = 1, head[28] = 24;
		out.write((char *)head, 54);
		std::vector<char> line(row);
		for(int y = h - 1; y >= 0; --y) {
			for(int x = 0; x < w; ++x) {
				for(int k = 0; k < 3; ++k) {
					line[x * 3 + k] = rgb[(y * w + x) * 3 + 2 - k];
				}
			}
			out.write(line.data(), row);
		}
	}
};

static void draw_glove(Image &image, const Glove &glove, const Basis &camera, glm::vec2 at)
{
	const float zoom = 11.0f;
	const auto project = [&](const glm::vec3 &v) {
		const auto c = camera.to_local(v);
		return glm::vec3{at.x + c.y * zoom, at.y - c.z * zoom, -c.x};
	};
	const auto light = glm::normalize(-camera.x + camera.z * 0.6f + camera.y * 0.3f);
	const auto &p = glove.positions();
	const auto &n = glove.normals();
	const auto &t = glove.indices();
	for(size_t i = 0; i + 2 < t.size(); i += 3) {
		const glm::vec3 q[3]{project(p[t[i]]), project(p[t[i + 1]]), project(p[t[i + 2]])};
		const float shade = 0.25f + 0.7f * std::max(0.0f, glm::dot(n[t[i]], light));
		const float winding = (q[1].x - q[0].x) * (q[2].y - q[0].y) - (q[1].y - q[0].y) * (q[2].x - q[0].x);
		image.triangle(q, winding < 0 ? glm::vec3{shade, shade, shade} : glm::vec3{shade, 0.1f, 0.1f});
	}
	const float r = 1.5f;
	for(int i = 0; i < 24; ++i) {
		const float a = i * 0.2618f, b = a + 0.2618f;
		const glm::vec3 ring[4]{{-9, r * std::cos(a), r * std::sin(a)},
								{9, r * std::cos(a), r * std::sin(a)},
								{9, r * std::cos(b), r * std::sin(b)},
								{-9, r * std::cos(b), r * std::sin(b)}};
		const glm::vec3 one[3]{project(ring[0]), project(ring[1]), project(ring[2])};
		const glm::vec3 two[3]{project(ring[0]), project(ring[2]), project(ring[3])};
		image.triangle(one, {0.2f, 0.6f, 0.9f});
		image.triangle(two, {0.2f, 0.6f, 0.9f});
	}
}

static void menu_tests()
{
	const auto turn = glm::angleAxis(glm::radians(70.0f), glm::vec3{0.0f, 1.0f, 0.0f});
	const glm::vec3 origin{0.3f, 1.5f, -0.2f};
	const auto panel = MenuPanel::make(origin, turn, 1.75f, 2.0f, 1920.0f, 1080.0f);
	near_to("menu height", panel.height, 2.0f);
	near_to("menu width", panel.width, 3.5556f);
	glm::vec2 uv{};
	check(panel.hit(origin, turn * glm::vec3{0.0f, 0.0f, -1.0f}, uv), "menu centre is hit");
	near_to("menu centre x", uv.x, 0.5f);
	near_to("menu centre y", uv.y, 0.5f);
	check(panel.hit(origin, turn * glm::vec3{1.0f, 0.5f, -1.75f}, uv), "menu upper right is hit");
	near_to("menu right x", uv.x, 0.78125f, 0.001f);
	near_to("menu up y", uv.y, 0.25f, 0.001f);
	check(!panel.hit(origin, turn * glm::vec3{0.0f, 0.0f, 1.0f}, uv), "menu behind is missed");
	check(!panel.hit(origin, turn * glm::vec3{0.0f, 2.0f, -1.0f}, uv), "menu above is missed");
}

static void panel_tests()
{
	const glm::vec3 origin{0.2f, 1.1f, 0.3f}, offset{0.0f, -0.4f, -3.0f};
	const auto turned = [](float yaw) {
		return glm::angleAxis(glm::radians(yaw), glm::vec3{0.0f, 1.0f, 0.0f});
	};
	const auto look = [&](PanelAnchor &anchor, float yaw, int frames, bool recenter = false) {
		PanelPose out;
		for(int i = 0; i < frames; ++i) {
			anchor.update({turned(yaw), origin}, 1.0f / 60.0f, 60.0f, recenter);
			out = anchor.place({turned(yaw), origin + turned(yaw) * offset}, origin);
		}
		return out;
	};
	PanelAnchor anchor;
	const auto first = look(anchor, 10.0f, 1);
	near_to("panel appears in front", glm::length(first.position - (origin + turned(10.0f) * offset)),
			0.0f, 0.001f);
	const auto same = look(anchor, 55.0f, 30);
	near_to("panel stays when the head turns", glm::length(same.position - first.position), 0.0f, 0.001f);
	near_to("panel keeps its direction", std::abs(glm::dot(same.rotation, first.rotation)), 1.0f, 0.0001f);
	const auto caught = look(anchor, 100.0f, 120);
	near_to("panel catches up after a wide turn",
			glm::length(caught.position - (origin + turned(100.0f) * offset)), 0.0f, 0.12f);
	const auto opened = look(anchor, 70.0f, 1, true);
	near_to("opened menu is in front", glm::length(opened.position - (origin + turned(70.0f) * offset)),
			0.0f, 0.001f);
	anchor.update({turned(70.0f) * glm::angleAxis(glm::radians(40.0f), glm::vec3{1.0f, 0.0f, 0.0f}),
				   origin}, 0.016f, 60.0f, false);
	const auto level = anchor.place({turned(70.0f), origin + turned(70.0f) * offset}, origin);
	near_to("panel stays when the head nods", glm::length(level.position - opened.position), 0.0f, 0.001f);
}

static void cabin_tests()
{
	const auto frame = from_rotator({12.0f, 70.0f, 5.0f});
	const auto hand = from_rotator({-40.0f, 30.0f, 80.0f});
	const auto start = hand.relative_to(frame);
	for(const float turn : {-80.0f, -20.0f, 35.0f, 100.0f}) {
		const auto turned = start.attached_to(rolled(frame, turn)).relative_to(frame);
		near_to("hand twist follows the key", twist_degrees(start, turned), turn);
	}
	const auto pitched = from_rotator({15.0f, 0.0f, 0.0f});
	near_to("nodding does not turn the key", twist_degrees({}, pitched), 0.0f);
	const auto rotation = from_rotator({20.0f, -30.0f, 50.0f});
	near_to("inverse cancels rotation",
			glm::length(rotation.attached_to(inverted(rotation)).y - glm::vec3{0.0f, 1.0f, 0.0f}), 0.0f);
	near_to("parent from child", glm::length(inverted(rotation).attached_to(rotation.attached_to(frame)).z - frame.z), 0.0f);

	KeyTurn key;
	key.grab(0.0f);
	check(key.update(30.0f, 60.0f, 0) == KeyAction::none, "half turn does not start");
	check(key.update(50.0f, 60.0f, 0) == KeyAction::press, "full turn runs the starter");
	check(key.update(55.0f, 60.0f, 1) == KeyAction::none, "starter keeps running");
	check(key.update(20.0f, 60.0f, 1) == KeyAction::release, "turning back stops the starter");
	check(key.update(50.0f, 60.0f, 0) == KeyAction::press, "starter can be repeated");
	check(key.update(200.0f, 60.0f, 2) == KeyAction::none, "key stops at the end");
	KeyTurn off;
	off.grab(1.0f);
	check(off.update(0.0f, 60.0f, 2) == KeyAction::none, "taking the key keeps the engine on");
	check(off.update(-50.0f, 60.0f, 2) == KeyAction::stop, "turning back stops the engine");
	check(off.update(-55.0f, 60.0f, 0) == KeyAction::none, "engine stops once");
	check(off.update(0.0f, 60.0f, 0) == KeyAction::press, "engine starts again in one hold");
	KeyTurn dead;
	dead.grab(1.0f);
	check(dead.update(0.0f, 60.0f, 0) == KeyAction::none, "dead engine needs a new turn");

	KeyTurn far;
	far.grab(0.0f);
	check(far.update(90.0f, 60.0f, 0) == KeyAction::press, "strong turn runs the starter");
	far.update(130.0f, 60.0f, 1);
	near_to("key looks turned to the end", far.progress, 1.0f, 0.001f);
	check(far.update(105.0f, 60.0f, 1) == KeyAction::none, "relaxed wrist keeps the starter");
	check(far.update(60.0f, 60.0f, 1) == KeyAction::release, "turning back still stops it");

	const auto car = from_rotator({3.0f, 40.0f, -2.0f});
	const auto mount = frame.relative_to(car);
	const auto held = hand.relative_to(frame);
	for(const float heading : {40.0f, 95.0f, -170.0f}) {
		const auto lock = mount.attached_to(from_rotator({3.0f, heading, -2.0f}));
		const auto turned = held.attached_to(rolled(lock, 60.0f));
		near_to("key turn follows the car", twist_degrees(held, turned.relative_to(lock)), 60.0f);
		near_to("shaking lock would spoil the turn", twist_degrees(held, turned.relative_to(rolled(lock, 15.0f))), 45.0f);
	}

	StalkFlick stalk;
	check(!stalk.update(2.0f, 3.0f), "short move does nothing");
	check(stalk.update(3.2f, 3.0f), "moving up works");
	check(!stalk.update(5.0f, 3.0f), "moving further works once");
	check(!stalk.update(0.5f, 3.0f), "returning does nothing");
	check(stalk.update(-3.1f, 3.0f), "moving down works");

	ShiftGate gate;
	check(!gate.update(-10.0f, 1, 0.01f), "lever stays in park");
	check(gate.update(8.0f, 1, 0.01f), "lever goes to drive");
	check(!gate.update(9.0f, 1, 0.01f), "shift is sent once");
	check(!gate.update(9.0f, 0, 0.01f), "lever stays in drive");
	check(gate.update(-14.0f, 0, 0.01f), "lever goes back to park");

	const float none = out_of_reach;
	check(nearest_target<3>({none, none, none}, -1, 1.0f) == -1, "nothing in reach");
	check(nearest_target<3>({none, none, none}, 1, 1.0f) == -1, "lost target is dropped");
	check(nearest_target<3>({6.0f, none, 3.0f}, -1, 1.0f) == 2, "wheel wins when closer");
	check(nearest_target<3>({2.0f, none, 3.0f}, -1, 1.0f) == 0, "control wins when closer");
	check(nearest_target<3>({2.5f, none, 3.0f}, 2, 1.0f) == 2, "small shift keeps the target");
	check(nearest_target<3>({1.5f, none, 3.0f}, 2, 1.0f) == 0, "clear shift changes the target");
	check(nearest_target<3>({4.0f, 4.0f, none}, -1, 1.0f) == 0, "tie has one winner");
	check(nearest_target<3>({4.0f, 4.0f, none}, 1, 1.0f) == 1, "tie keeps the current target");

	const Hinge hinge{frame, {-15.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 25.0f}};
	near_to("lever tip moves", glm::length(hinge.step()), 25.0f * glm::radians(1.0f), 0.01f);
	check(glm::dot(hinge.step(), frame.x) < 0.0f, "drive is towards the driver");
	const auto left = stalk_segment({-9.38f, -19.2f, 1.39f}, {-3.97f, -1.84f, 14.71f}, 1.4f, 0.0f);
	near_to("left stalk starts at the column", glm::length(left.low - glm::vec3{-4.9f, -2.7f, 2.0f}), 0.0f, 1.2f);
	near_to("left stalk ends at the tip", glm::length(left.high - glm::vec3{-8.0f, -18.4f, 13.0f}), 0.0f, 1.0f);
	near_to("left stalk follows the model",
			glm::length(nearest_on_segment({-6.5f, -11.0f, 9.4f}, left.low, left.high) - glm::vec3{-6.5f, -11.0f, 9.4f}), 0.0f, 1.0f);
	const auto right = stalk_segment({-14.74f, 1.35f, 1.25f}, {-2.01f, 22.21f, 20.21f}, 1.4f, 0.35f);
	near_to("right stalk ends at the tip", glm::length(right.high - glm::vec3{-13.0f, 20.8f, 18.4f}), 0.0f, 1.0f);
	near_to("right stalk follows the model",
			glm::length(nearest_on_segment({-8.2f, 12.8f, 11.9f}, right.low, right.high) - glm::vec3{-8.2f, 12.8f, 11.9f}), 0.0f, 1.0f);
	const Hinge stalk_hinge{{}, {}, left.high, true};
	check(std::abs(stalk_hinge.step().z) > 0.75f * glm::length(stalk_hinge.step()), "stalk tip moves up and down");
	near_to("stalk does not slide forward", stalk_hinge.step().x, 0.0f, 0.001f);

	near_to("nearest point is clamped",
			glm::length(nearest_on_segment({5.0f, 9.0f, 0.0f}, {}, {0.0f, 4.0f, 0.0f}) - glm::vec3{0.0f, 4.0f, 0.0f}), 0.0f);
}

static void button_tests()
{
	using Event = HoldButton::Event;
	HoldButton button;
	check(button.update(true, 5.0f, 1.0f) == Event::none, "press waits");
	check(button.update(false, 5.3f, 1.0f) == Event::tap, "short press is a tap");
	near_to("tap length", button.held, 0.3f, 0.001f);
	check(button.update(false, 5.4f, 1.0f) == Event::none, "tap happens once");
	button.update(true, 6.0f, 1.0f);
	check(button.update(true, 6.9f, 1.0f) == Event::none, "hold is not ready");
	check(button.update(true, 7.0f, 1.0f) == Event::hold, "hold after a second");
	check(button.update(true, 8.5f, 1.0f) == Event::none, "hold happens once");
	check(button.held > 2.0f, "long hold is measured");
	check(button.update(false, 8.6f, 1.0f) == Event::none, "release after hold is not a tap");
	button.update(true, 9.0f, 1.0f);
	check(button.update(false, 9.1f, 1.0f) == Event::tap, "next press works");
}

static void door_tests()
{
	using Event = PullAction::Event;
	const glm::vec3 body{0.0f, 0.0f, 1.0f}, reach{0.1f, 1.1f, -0.5f};
	const auto pulled = [&](float cm) { return reach + glm::vec3{0.0f, -0.05f, cm / 100.0f}; };
	const float need = 0.06f;
	PullAction pull;
	check(pull.update({false, false, true, reach, body, need}, 0.01f) == Event::none, "aiming at a door does nothing");
	check(pull.update({true, true, true, reach, body, need}, 0.01f) == Event::caught, "grip takes the aimed door");
	check(pull.update({true, false, true, reach, body, need}, 0.01f) == Event::none, "still hand does not open the door");
	check(pull.update({true, false, false, pulled(-10.0f), body, need}, 0.01f) == Event::none, "pushing does not open the door");
	check(pull.update({true, false, false, pulled(3.0f), body, need}, 0.01f) == Event::none, "short pull is not enough");
	check(pull.update({true, false, false, pulled(8.0f), body, need}, 0.01f) == Event::used, "pull opens the door without aiming");
	check(pull.update({true, false, true, pulled(20.0f), body, need}, 0.01f) == Event::none, "one squeeze opens once");
	pull.update({true, true, true, reach, body, need}, 0.01f);
	pull.update({false, false, true, reach, body, need}, 0.01f);
	check(pull.update({false, false, true, pulled(20.0f), body, need}, 0.01f) == Event::none, "released door is forgotten");
	check(pull.update({true, true, false, reach, body, need}, 0.01f) == Event::none, "grip waits for the ray");
	check(pull.update({true, false, true, reach, body, need}, 0.01f) == Event::caught, "door found after the squeeze");
	pull = {};
	pull.update({true, true, false, reach, body, need}, 0.01f);
	for(int i = 0; i < 20; ++i) {
		pull.update({true, false, false, reach, body, need}, 0.01f);
	}
	check(pull.update({true, false, true, reach, body, need}, 0.01f) == Event::none, "old squeeze is forgotten");
	check(pull.update({true, true, true, reach, body, 0.0f}, 0.01f) == Event::used, "zero distance opens at once");
	pull = {};
	pull.update({true, true, true, reach, body, need, true}, 0.01f);
	check(pull.update({true, false, true, pulled(-8.0f), body, need}, 0.01f) == Event::reversed, "push at the doorway is seen");
	pull = {};
	pull.update({true, true, true, reach, body, need, true}, 0.01f);
	check(pull.update({true, false, true, pulled(8.0f), body, need}, 0.01f) == Event::used, "pull at the doorway is seen");

	const auto gesture = [&](DoorId door, bool open, const glm::vec3 &move) {
		for(const float yaw : {0.0f, 70.0f, -160.0f}) {
			const auto space = ViewSpace::make({}, {0.0f, yaw * 0.5f, 0.0f}, {1.0f, 0.0f, 0.0f, 0.0f}, {}, 100.0f, true);
			const auto car = from_rotator({0.0f, yaw, 0.0f});
			PullAction action;
			const auto way = space.to_tracking(car.to_world(door_way(door, open)));
			action.update({true, true, true, reach, way, need}, 0.01f);
			const auto hand = reach + space.to_tracking(car.to_world(move)) * 0.1f;
			if(action.update({true, false, true, hand, way, need}, 0.01f) != Event::used) {
				return false;
			}
		}
		return true;
	};
	const glm::vec3 left{0.0f, -1.0f, 0.0f}, right{0.0f, 1.0f, 0.0f}, back{-1.0f, 0.0f, 0.0f};
	for(const auto door : {DoorId::front_left, DoorId::rear_left}) {
		check(gesture(door, false, left) && !gesture(door, false, right), "left door opens outwards only");
		check(gesture(door, true, right) && !gesture(door, true, left), "left door closes inwards only");
	}
	for(const auto door : {DoorId::front_right, DoorId::rear_right}) {
		check(gesture(door, false, right) && !gesture(door, false, left), "right door opens outwards only");
		check(gesture(door, true, left) && !gesture(door, true, right), "right door closes inwards only");
	}
	check(gesture(DoorId::trunk, false, back) && !gesture(DoorId::trunk, false, -back), "trunk opens backwards only");
	check(gesture(DoorId::trunk, true, {0.0f, 0.0f, -1.0f}) && !gesture(DoorId::trunk, true, {0.0f, 0.0f, 1.0f}), "trunk closes downwards only");

	ClickLimit click;
	check(click.update(true, false, 1.0f, 0.4f) && click.update(true, false, 9.0f, 0.4f), "usual click is not limited");
	click.update(false, false, 9.1f, 0.4f);
	check(click.update(true, true, 10.0f, 0.4f), "click on the driver door works");
	check(click.update(true, true, 10.3f, 0.4f), "click lasts until the limit");
	check(!click.update(true, true, 10.5f, 0.4f), "long click is cut");
	check(!click.update(true, false, 10.6f, 0.4f), "cut click stays cut");
	click.update(false, false, 10.7f, 0.4f);
	check(!click.update(true, true, 11.0f, 0.0f), "other doors ignore the click");
	click.update(false, false, 11.1f, 0.0f);
	check(click.update(true, false, 11.2f, 0.4f), "next click works");

	PointerSwitch pointer;
	pointer.allow(true, true);
	pointer.observe(1, true);
	pointer.take(0);
	check(pointer.active() == 0 && pointer.trace_hand() == 0, "squeezing hand points first");
	pointer.observe(0, false);
	check(pointer.trace_hand() == 1, "other hand is checked again");
}

static void item_tests()
{
	const auto aim = from_rotator({20.0f, 130.0f, 35.0f});
	const glm::vec3 grip{100.0f, -50.0f, 30.0f}, pivot{40.0f, 10.0f, -20.0f};
	const auto plain = ItemTuning{}.apply(grip, aim, pivot, 1.0f);
	near_to("item centre is in the hand",
			glm::length(plain.position + plain.basis.to_world(pivot) - grip), 0.0f, 0.001f);
	near_to("item points along the hand", glm::dot(plain.basis.x, aim.x), 1.0f, 0.001f);
	const ItemTuning moved{0.0f, 90.0f, 0.0f, 10.0f, 5.0f, -3.0f, 1.0f};
	const auto turned = moved.apply(grip, aim, pivot, 2.0f);
	const auto shift = aim.to_local(turned.position + turned.basis.to_world(pivot) - grip);
	near_to("item shift forward", shift.x, 20.0f, 0.001f);
	near_to("item shift right", shift.y, -6.0f, 0.001f);
	near_to("item shift up", shift.z, 10.0f, 0.001f);
	near_to("item turns right", glm::dot(turned.basis.x, aim.y), 1.0f, 0.001f);
	const auto q = to_quaternion(aim);
	near_to("quaternion forward", glm::length(q * glm::vec3{1.0f, 0.0f, 0.0f} - aim.x), 0.0f, 0.001f);
	near_to("quaternion up", glm::length(q * glm::vec3{0.0f, 0.0f, 1.0f} - aim.z), 0.0f, 0.001f);
}

static void tuning_tests()
{
	const glm::vec3 forward{0.0f, 0.0f, -1.0f};
	const auto up = HandTuning{{30.0f, 0.0f, 0.0f}, {}, false}.tilt() * forward;
	near_to("positive pitch looks up", up.y, 0.5f);
	const auto right = HandTuning{{0.0f, 30.0f, 0.0f}, {}, false}.tilt() * forward;
	const auto left = HandTuning{{0.0f, 30.0f, 0.0f}, {}, true}.tilt() * forward;
	near_to("right hand turns outwards", right.x, 0.5f);
	near_to("left hand mirrors", left.x, -0.5f);
	glm::vec3 position{};
	glm::quat rotation{1.0f, 0.0f, 0.0f, 0.0f};
	HandTuning{{}, {5.0f, 2.0f, 10.0f}, true}.apply(position, rotation);
	near_to("shift outwards", position.x, -0.05f, 0.001f);
	near_to("shift up", position.y, 0.02f, 0.001f);
	near_to("shift forward", position.z, -0.1f, 0.001f);

	Settings saved;
	saved.ray_length = 150.0f;
	saved.hand_pitch = -25.0f;
	saved.pointer_left = true;
	saved.items["BP_Tool_Test_C"] = {-10.0f, 20.0f, 30.0f, 4.5f, -5.5f, 6.0f, 1.25f};
	Settings loaded;
	const auto text = saved.write();
	for(size_t at = 0; at < text.size();) {
		const auto end = text.find('\n', at);
		check(loaded.read(std::string_view{text}.substr(at, end - at)), "setting is read");
		at = end + 1;
	}
	check(loaded.write() == text, "settings survive saving");
	check(loaded.item("BP_Tool_Test_C") == saved.item("BP_Tool_Test_C"), "item tuning survives");
	check(!loaded.read("Item.Broken=1,2"), "broken item is ignored");
	check(!loaded.read("CarAutoStartEnable=1"), "foreign setting is ignored");
	loaded.read("RayLength=9999");
	near_to("setting is clamped", loaded.ray_length, 500.0f);
}

struct PointerScene
{
	PointerSwitch pointer;
	bool target[2]{};
	float now{0.0f};
	int left{0};
	int right{0};

	PointerScene(bool at_left, bool at_right) : target{at_left, at_right}
	{
		pointer.allow(true, true);
	}

	void frames(int count, bool left_down = false, bool right_down = false)
	{
		for(int i = 0; i < count; ++i) {
			now += 1.0f / 60.0f;
			const int hand = pointer.trace_hand();
			pointer.observe(hand, hand >= 0 && target[hand]);
			const auto out = pointer.buttons(left_down, right_down, now);
			left += out.left;
			right += out.right;
		}
	}
};

static void pointer_tests()
{
	{
		PointerScene s{true, false};
		s.frames(4);
		check(s.pointer.active() == 0 && s.pointer.target(), "left hand finds its target");
		s.frames(5, true);
		s.frames(10);
		check(s.right >= 5 && s.left == 0, "left bumper interacts");
	}
	{
		PointerScene s{true, true};
		s.frames(4);
		check(s.pointer.active() == 1, "right hand keeps its target");
		s.frames(6, true);
		s.frames(10);
		check(s.pointer.active() == 0, "left press takes the pointer");
		check(s.right >= 3 && s.left == 0, "left press reaches the left target");
		s.right = 0;
		s.frames(6, false, true);
		check(s.pointer.active() == 1 && s.right >= 3, "right press takes it back");
	}
	{
		PointerScene s{false, true};
		s.frames(4);
		s.frames(8, true);
		s.frames(10);
		check(s.left >= 3 && s.right == 0, "left bumper without a target stays LB");
		check(s.pointer.active() == 1, "right hand is active again");
	}
	{
		PointerScene s{false, false};
		s.frames(8, false, true);
		s.frames(10);
		check(s.right >= 3 && s.left == 0, "right bumper without a target stays RB");
		s.right = 0;
		s.frames(1, false, true);
		s.frames(10);
		check(s.right >= 2, "short tap is not lost");
		s.frames(10);
		const int before = s.right;
		s.frames(10);
		check(s.right == before, "tap is released");
	}
	{
		PointerScene s{true, true};
		s.pointer.allow(true, false);
		s.frames(2);
		check(s.pointer.active() == 0, "hand on the wheel does not point");
		s.pointer.allow(false, false);
		check(s.pointer.active() == -1 && s.pointer.trace_hand() == -1, "no free hands");
		s.frames(3, true, true);
		check(s.left == 3 && s.right == 3, "bumpers pass through without a pointer");
	}
	{
		PointerScene s{true, true};
		s.frames(4);
		for(int i = 0; i < 12; ++i) {
			s.pointer.motion(80.0f, 2.0f, 1.0f / 60.0f);
			s.frames(1);
		}
		check(s.pointer.active() == 0, "moving hand takes the pointer");
	}
}

int main(int argc, char **argv)
{
	pointer_tests();
	menu_tests();
	panel_tests();
	cabin_tests();
	button_tests();
	door_tests();
	item_tests();
	tuning_tests();
	steering_tests();
	curve_tests();
	space_tests();

	Image image{1200, 1200};
	for(int side = 0; side < 2; ++side) {
		Glove glove;
		std::string error;
		const auto file = Glove::find_model(side == 0);
		check(glove.load(file, side == 0, error), "glove loads");
		if(!error.empty()) {
			printf("%s\n", error.c_str());
			continue;
		}
		glove.pose({{0.8f, 0.6f, 0.9f, 0.9f, 0.9f}});
		const auto pinch = glove.pinch();
		printf("pinch %.1f %.1f %.1f\n", pinch.x, pinch.y, pinch.z);
		check(glm::length(pinch) > 2.0f && glm::length(pinch) < 12.0f, "pinch is at the fingertips");
		const FingerPose poses[3]{{{0, 0, 0, 0, 0}}, {{0.9f, 0.78f, 0.78f, 0.78f, 0.78f}}, {{0.8f, 0, 0.9f, 0.9f, 0.9f}}};
		for(int k = 0; k < 3; ++k) {
			glove.pose(poses[k]);
			draw_glove(image, glove, from_rotator({-20.0f, side ? 60.0f : -60.0f, 0.0f}),
					   {200.0f + k * 400.0f, 170.0f + side * 600.0f});
			draw_glove(image, glove, basis_along({1.0f, 0.01f, 0.0f}),
					   {200.0f + k * 400.0f, 460.0f + side * 600.0f});
		}
	}
	if(argc > 1) {
		image.save(argv[1]);
	}
	printf("%d failures\n", failures);
	return failures != 0;
}
