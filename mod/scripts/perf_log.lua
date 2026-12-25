local vr = uevr.params.vr

local KEYS = {
    { "method", "VR_RenderingMethod" },
    { "nohzb", "VR_DisableHZBOcclusion" },
}

local frames, elapsed, worst = 0, 0, 0

local function setting(key)
    local ok, value = pcall(function() return vr:get_mod_value(key) end)
    if not ok or value == nil then return "?" end
    return string.match(value, "[%w%.%-]+") or "?"
end

uevr.sdk.callbacks.on_pre_engine_tick(function(engine, delta)
    frames = frames + 1
    elapsed = elapsed + delta
    worst = math.max(worst, delta)
    if elapsed < 1.0 then return end

    local parts = { "eye=" .. tostring(vr.get_hmd_width()) }
    for _, item in ipairs(KEYS) do
        parts[#parts + 1] = item[1] .. "=" .. setting(item[2])
    end
    uevr.params.functions.log_info(string.format("[Perf] fps=%.1f worst=%.1f %s",
        frames / elapsed, worst * 1000.0, table.concat(parts, " ")))
    frames, elapsed, worst = 0, 0, 0
end)
