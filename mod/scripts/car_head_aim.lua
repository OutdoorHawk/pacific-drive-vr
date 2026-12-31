local AIM_HEAD = 1
local MODE_CAR = 5
local GAIN = 0.8
local MAX_STEP = 25.0
local RECENTER_HOLD = 0.8
local MAX_PITCH = 85.0
local MODE_REFRESH = 0.5

local api = uevr.api
local vr = uevr.params.vr

local CLASS_NAMES = {
    character = "BlueprintGeneratedClass /Game/Characters/Player/PDP_MainCharacter.PDP_MainCharacter_C",
    manager = "ManagerBlueprintGeneratedClass /Game/Systems/Managers/BP_MainCharacterManager.BP_MainCharacterManager_C",
    car = "BlueprintGeneratedClass /Game/Characters/PlayerCar/BP_PlayerCarNew.BP_PlayerCarNew_C",
}

local classes = {}
local class_retry = 0
local mode_age = MODE_REFRESH
local head_mode = false

local active = false
local loaded_in_car_time = 0
local calib_yaw = nil
local written_offset = nil
local view = nil
local last = nil
local r3_time = 0
local r3_down = false
local log_time = 0

local hmd_pos = UEVR_Vector3f.new()
local hmd_rot = UEVR_Quaternionf.new()
local offset_rot = UEVR_Quaternionf.new()

local axes = {
    yaw = { fn = "LookLeftRight", scale = 1.0, flips = 0 },
    pitch = { fn = "LookUpDown", scale = -1.0, flips = 0 },
}

local function log(msg)
    uevr.params.functions.log_info("[CarHeadAim] " .. msg)
end

local function wrap(a)
    return (a + 180.0) % 360.0 - 180.0
end

local function clamp(v, lo, hi)
    return math.max(lo, math.min(hi, v))
end

local function find_classes(delta)
    class_retry = class_retry - delta
    if class_retry > 0 then return end
    class_retry = 2.0
    for key, name in pairs(CLASS_NAMES) do
        if classes[key] == nil then
            classes[key] = api:find_uobject(name)
        end
    end
end

local function instance(key)
    local class = classes[key]
    if class == nil then return nil end
    return class:get_first_object_matching(false)
end

local function is_head_mode(delta)
    mode_age = mode_age + delta
    if mode_age >= MODE_REFRESH then
        mode_age = 0
        local value = vr:get_mod_value("VR_AimMethod")
        head_mode = tonumber(string.match(value or "", "%d+")) == AIM_HEAD
    end
    return head_mode
end

local function is_in_car(delta)
    local character = instance("character")
    if character == nil then
        loaded_in_car_time = 0
        return false
    end

    local out = {}
    local percent = character:GetPlayerInCarPercent(out)
    if percent == nil then percent = out.result or 0 end
    if percent >= 1.0 then
        loaded_in_car_time = 0
        return true
    end

    local manager = instance("manager")
    if percent <= 0 and manager ~= nil and manager.MainCharacterMovementModeRef == MODE_CAR then
        loaded_in_car_time = loaded_in_car_time + delta
    else
        loaded_in_car_time = 0
    end
    return loaded_in_car_time > 2.0
end

local function read_hmd()
    vr.get_pose(vr.get_hmd_index(), hmd_pos, hmd_rot)
    local x, y, z, w = hmd_rot.x, hmd_rot.y, hmd_rot.z, hmd_rot.w
    local zx = 2.0 * (x * z + w * y)
    local zy = 2.0 * (y * z - w * x)
    local zz = 1.0 - 2.0 * (x * x + y * y)
    local yaw = math.deg(math.atan(zx, zz))
    local pitch = math.deg(math.asin(clamp(-zy, -1.0, 1.0)))
    return yaw, pitch
end

local function read_offset_yaw()
    vr.get_rotation_offset(offset_rot)
    return math.deg(2.0 * math.atan(offset_rot.y, offset_rot.w))
end

local function write_offset_yaw(yaw)
    local half = math.rad(wrap(yaw)) * 0.5
    offset_rot.x = 0.0
    offset_rot.y = math.sin(half)
    offset_rot.z = 0.0
    offset_rot.w = math.cos(half)
    vr.set_rotation_offset(offset_rot)
    written_offset = wrap(yaw)
end

local function learn(axis, observed)
    local command = axis.command
    axis.command = nil
    if command == nil or math.abs(command) < 0.5 then return end

    local ratio = observed / command
    if math.abs(ratio) < 0.02 then return end

    if ratio * axis.scale < 0 then
        axis.flips = axis.flips + 1
        if axis.flips >= 2 then
            axis.scale = -axis.scale
            axis.flips = 0
        end
        return
    end

    axis.flips = 0
    local sign = axis.scale < 0 and -1.0 or 1.0
    local size = clamp(math.abs(ratio), 0.03, 20.0)
    axis.scale = axis.scale * 0.8 + sign * size * 0.2
end

local function steer(car, axis, err)
    if math.abs(err) < 0.02 then return end
    local command = clamp(err * GAIN, -MAX_STEP, MAX_STEP) / axis.scale
    axis.command = command
    car[axis.fn](car, command)
end

local function recenter(yaw, source)
    calib_yaw = yaw
    written_offset = nil
    log(string.format("recentered by %s, yaw=%.1f", source, yaw))
end

local function set_active(value)
    if value == active then return end
    active = value
    view = nil
    last = nil
    written_offset = nil
    axes.yaw.command = nil
    axes.pitch.command = nil
    log(value and "enabled" or "disabled")
end

uevr.sdk.callbacks.on_pre_engine_tick(function(engine, delta)
    find_classes(delta)

    local car = instance("car")
    set_active(car ~= nil and vr.is_hmd_active() and is_head_mode(delta) and is_in_car(delta))
    if not active then return end

    local hmd_yaw, hmd_pitch = read_hmd()
    local menu_open = uevr.params.functions.is_drawing_ui()

    r3_time = r3_down and r3_time + delta or 0
    if calib_yaw == nil then
        recenter(hmd_yaw, "first entry")
    elseif r3_time >= RECENTER_HOLD and r3_time - delta < RECENTER_HOLD then
        recenter(hmd_yaw, "R3")
    elseif written_offset ~= nil and math.abs(wrap(read_offset_yaw() - written_offset)) > 0.5 then
        if menu_open then
            recenter(hmd_yaw, "UEVR menu")
        else
            write_offset_yaw(written_offset)
            log("automatic recenter ignored")
        end
    end

    if menu_open then
        view = nil
        last = nil
        axes.yaw.command = nil
        axes.pitch.command = nil
        return
    end

    if view == nil then return end

    local current = view
    view = nil
    if last ~= nil then
        learn(axes.yaw, wrap(current.yaw - last.yaw))
        learn(axes.pitch, wrap(current.pitch - last.pitch))
    end
    last = current

    local yaw_error = wrap(calib_yaw - hmd_yaw - current.yaw)
    local pitch_error = clamp(hmd_pitch, -MAX_PITCH, MAX_PITCH) - current.pitch
    steer(car, axes.yaw, yaw_error)
    steer(car, axes.pitch, pitch_error)

    log_time = log_time + delta
    if log_time >= 2.0 then
        log_time = 0
        log(string.format("error yaw=%.2f pitch=%.2f | camera yaw=%.1f pitch=%.1f | scale yaw=%.2f pitch=%.2f",
            yaw_error, pitch_error, current.yaw, current.pitch, axes.yaw.scale, axes.pitch.scale))
    end
end)

uevr.sdk.callbacks.on_early_calculate_stereo_view_offset(function(device, view_index, world_to_meters, position, rotation, is_double)
    if not active or calib_yaw == nil then return end

    local car = instance("car")
    if car == nil then return end

    local car_yaw = car:K2_GetActorRotation().y
    local local_yaw = wrap(rotation.y - car_yaw)
    view = { yaw = local_yaw, pitch = wrap(rotation.x) }
    write_offset_yaw(local_yaw - calib_yaw)
end)

uevr.sdk.callbacks.on_lua_event(function(name)
    if name ~= "pacific_drive_recenter" then return end
    local yaw = read_hmd()
    recenter(yaw, "button")
end)

uevr.sdk.callbacks.on_xinput_get_state(function(retval, user_index, state)
    if user_index ~= vr.get_lowest_xinput_index() then return end
    r3_down = (state.Gamepad.wButtons & XINPUT_GAMEPAD_RIGHT_THUMB) ~= 0
end)

log("loaded")
