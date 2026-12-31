local sensitivity, pitch_sign, limit, lag = tonumber(arg[1]), tonumber(arg[2]), tonumber(arg[3]), tonumber(arg[4])
local cb = {}
local function reg(n) return function(f) cb[n] = f end end
UEVR_Vector3f = { new = function() return { x = 0, y = 0, z = 0 } end }
UEVR_Quaternionf = { new = function() return { x = 0, y = 0, z = 0, w = 1 } end }
XINPUT_GAMEPAD_RIGHT_THUMB = 0x80
local function wrap(a) return (a + 180) % 360 - 180 end
local head = { yaw = 0, pitch = 0 }
local offset = { x = 0, y = 0, z = 0, w = 1 }
local cam = { yaw = 0, pitch = 0, vy = 0, vp = 0 }
local car_yaw, percent, mode = 40, 0, "1"
local car = {}
function car:LookLeftRight(v) cam.vy = cam.vy + v * sensitivity end
function car:LookUpDown(v) cam.vp = cam.vp + v * sensitivity * pitch_sign end
function car:K2_GetActorRotation() return { x = 0, y = wrap(car_yaw), z = 0 } end
local character = {}
function character:GetPlayerInCarPercent(o) assert(self == character) return percent end
local manager = { MainCharacterMovementModeRef = 1 }
local function class(o) return { get_first_object_matching = function() return o end } end
local logs = {}
local menu = false
uevr = {
    api = { find_uobject = function(_, n)
        if n:find("PlayerCarNew") then return class(car) end
        if n:find("Manager") then return class(manager) end
        return class(character)
    end },
    params = {
        functions = {
            log_info = function(m) logs[#logs + 1] = m end,
            is_drawing_ui = function() return menu end,
        },
        vr = {
            get_mod_value = function(self, name) assert(self == uevr.params.vr and name == "VR_AimMethod", "get_mod_value needs a colon call") return mode .. string.rep("\0", 200) end,
            get_hmd_index = function() return 0 end,
            is_hmd_active = function() return true end,
            get_lowest_xinput_index = function() return 0 end,
            get_pose = function(_, p, r)
                local y, x = math.rad(head.yaw) / 2, math.rad(head.pitch) / 2
                r.w, r.x, r.y, r.z = math.cos(y) * math.cos(x), math.cos(y) * math.sin(x), math.sin(y) * math.cos(x), -math.sin(y) * math.sin(x)
            end,
            get_rotation_offset = function(q) for k, v in pairs(offset) do q[k] = v end end,
            set_rotation_offset = function(q) for k in pairs(offset) do offset[k] = q[k] end end,
        },
    },
    sdk = { callbacks = {
        on_pre_engine_tick = reg("tick"),
        on_early_calculate_stereo_view_offset = reg("view"),
        on_xinput_get_state = reg("pad"),
        on_lua_event = reg("event"),
    } },
}
dofile(arg[0]:gsub("tests[/\\]simulate.lua", "scripts/car_head_aim.lua"))
local function offset_yaw() return math.deg(2 * math.atan(offset.y, offset.w)) end
local max_drift, r3, calib = 0, false, 0
local function frame()
    cb.pad(nil, 0, { Gamepad = { wButtons = r3 and 0x80 or 0 } })
    cb.tick(nil, 1 / 30)
    cam.yaw = math.max(-limit, math.min(limit, cam.yaw + cam.vy * (1 - lag)))
    cam.pitch = math.max(-80, math.min(80, cam.pitch + cam.vp * (1 - lag)))
    cam.vy, cam.vp = cam.vy * lag, cam.vp * lag
    car_yaw = car_yaw + 1.5
    local rot = { x = cam.pitch, y = wrap(car_yaw + cam.yaw), z = 0 }
    cb.view(nil, 0, 100, {}, rot, false)
    cb.view(nil, 1, 100, {}, rot, false)
    if percent >= 1 and mode == "1" then
        local rendered = -rot.y + offset_yaw() + head.yaw
        local expected = -car_yaw + head.yaw - calib
        max_drift = math.max(max_drift, math.abs(wrap(rendered - expected)))
    end
end
local function aim_error() return math.abs(wrap(-head.yaw + calib - cam.yaw)), math.abs(head.pitch - cam.pitch) end
for _ = 1, 10 do frame() end
assert(offset_yaw() == 0, "touched the view on foot")
percent = 1
for i = 1, 90 do frame() end
head.yaw, head.pitch = 60, -25
for i = 1, 30 do frame() end
local ey, ep = aim_error()
assert(ey < 0.5 and ep < 0.5, ("static aim error %.2f %.2f"):format(ey, ep))
local worst = 0
for i = 1, 300 do
    head.yaw, head.pitch = 50 * math.sin(i / 20), 20 * math.sin(i / 13)
    frame()
    if i > 60 then worst = math.max(worst, (aim_error())) end
end
head.yaw, head.pitch = 30, 0
r3 = true
for i = 1, 40 do frame() if i == 24 then calib = 30 end if i == 25 then max_drift = 0 end end
r3 = false
for i = 1, 30 do frame() end
ey = aim_error()
assert(ey < 0.5, "recenter failed " .. ey)
max_drift = 0
head.yaw = 70
for i = 1, 60 do
    if i == 10 then
        head.yaw = 85
        local half = -math.rad(head.yaw) / 2
        offset.x, offset.y, offset.z, offset.w = 0, math.sin(half), 0, math.cos(half)
    end
    frame()
end
ey = aim_error()
assert(ey < 0.5 and max_drift < 0.01, ("automatic recenter moved the view %.2f %.2f"):format(ey, max_drift))
percent, head.yaw = 0, 100
frame()
percent = 1
max_drift = 0
for i = 1, 60 do frame() end
assert(max_drift < 0.01, "entering the car moved the view " .. max_drift)
head.yaw, calib = 45, 45
cb.event("other", "")
cb.event("pacific_drive_recenter", "")
max_drift = 0
for i = 1, 60 do frame() end
ey = aim_error()
assert(ey < 0.5 and max_drift < 0.01, ("button recenter failed %.2f %.2f"):format(ey, max_drift))
head.yaw, calib = 30, 30
cb.event("pacific_drive_recenter", "")
max_drift = 0
head.yaw = 175
for i = 1, 60 do frame() end
assert(max_drift < 0.01, "view drift at the camera limit " .. max_drift)
head.yaw = 30
for i = 1, 60 do frame() end
ey = aim_error()
assert(ey < 0.5, "no recovery from the limit " .. ey)
menu = true
frame()
local menu_yaw, menu_camera = offset_yaw(), cam.yaw
for i = 1, 60 do
    head.yaw = 30 + 40 * math.sin(i / 10)
    frame()
    assert(math.abs(wrap(offset_yaw() - menu_yaw)) < 0.5, "the menu follows the head")
end
assert(math.abs(cam.yaw - menu_camera) < 0.5, "drives the camera while the menu is open")
menu = false
head.yaw = 60
for i = 1, 60 do frame() end
ey = aim_error()
assert(ey < 0.5, "no recovery after the menu " .. ey)
mode = "0"
local before = cam.yaw
for i = 1, 5 do frame() end
assert(math.abs(cam.yaw - before) < 0.5, "drives the camera in Game mode")
print(("ok sens=%s pitch=%s limit=%s lag=%s tracking error %.1f deg"):format(arg[1], arg[2], arg[3], arg[4], worst))
