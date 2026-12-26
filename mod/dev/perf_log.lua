local vr = uevr.params.vr

local frames, elapsed, worst = 0, 0, 0

local function setting(key)
    local ok, value = pcall(function() return vr:get_mod_value(key) end)
    if not ok or value == nil then return "?" end
    return string.match(value, "[%w%.%-]+") or "?"
end

local function cvar(name)
    local ok, value = pcall(function()
        return uevr.api:get_console_manager():find_variable(name):get_int()
    end)
    return ok and tostring(value) or "?"
end

uevr.sdk.callbacks.on_pre_engine_tick(function(engine, delta)
    frames = frames + 1
    elapsed = elapsed + delta
    worst = math.max(worst, delta)
    if elapsed < 1.0 then return end

    uevr.params.functions.log_info(string.format("[Perf] fps=%.1f worst=%.1f eye=%s nohzb=%s finish=%s",
        frames / elapsed, worst * 1000.0, tostring(vr.get_hmd_width()),
        setting("VR_DisableHZBOcclusion"), cvar("r.FinishCurrentFrame")))
    frames, elapsed, worst = 0, 0, 0
end)
