-- camera_tweaks.lua: closer, over-the-shoulder camera with one preset per situation.
--
-- States (first match wins):
--   combat   an enemy (EmBase, health > 0) within `combat_radius` meters. HEURISTIC: peaceful machines
--            also count; the game's own combat flag is not reversed yet.
--   running  player horizontal speed above `run_speed` m/s (measured from the player position).
--   idle     anything else (standing / walking).
-- Special cameras (ship, 2D, top-down) use other camera modes, where the framework pauses the offset.
--
-- Presets are tweaked in the Scripts tab and saved to nierframework/camera_tweaks.cfg.
-- Uses: nier.camera.set_offset / clear_offset / status, nier.get_player, nier.get_entities, nier.time.

local CONFIG_PATH = "nierframework/camera_tweaks.cfg"

local settings = {
    enabled = true,
    run_speed = 5.0,       -- m/s
    combat_radius = 20.0,  -- m
    combat_linger = 3.0,   -- s the combat preset stays after the last enemy is gone
    blend_time = 0.4,      -- s to move ~63% of the way to a new preset
}

local STATES = { "idle", "running", "combat" }

local presets = {
    idle    = { distance = 1.05, shoulder = -0.08, height = -0.43 },
    running = { distance = 1.15, shoulder = -0.08, height = -0.43 },
    combat  = { distance = 1.30, shoulder = 0.00,  height = -0.20 },
}

-- ---------------------------------------------------------------------------------------------
-- Save / load (plain "key=value" lines)
-- ---------------------------------------------------------------------------------------------
local function save()
    local f, err = io.open(CONFIG_PATH, "w")
    if not f then
        nier.log("camera_tweaks: cannot save:", err)
        return false
    end
    f:write("# camera_tweaks presets (written by camera_tweaks.lua)\n")
    for k, v in pairs(settings) do
        f:write(string.format("%s=%s\n", k, tostring(v)))
    end
    for _, state in ipairs(STATES) do
        for k, v in pairs(presets[state]) do
            f:write(string.format("%s.%s=%s\n", state, k, tostring(v)))
        end
    end
    f:close()
    return true
end

local function load()
    local f = io.open(CONFIG_PATH, "r")
    if not f then
        return
    end
    for line in f:lines() do
        local key, value = line:match("^%s*([%w_%.]+)%s*=%s*(.-)%s*$")
        if key then
            local state, field = key:match("^(%w+)%.(%w+)$")
            if state and presets[state] and presets[state][field] ~= nil then
                presets[state][field] = tonumber(value) or presets[state][field]
            elseif settings[key] ~= nil then
                if type(settings[key]) == "boolean" then
                    settings[key] = value == "true"
                else
                    settings[key] = tonumber(value) or settings[key]
                end
            end
        end
    end
    f:close()
end

load()

-- ---------------------------------------------------------------------------------------------
-- State detection
-- ---------------------------------------------------------------------------------------------
local last_pos, last_time = nil, nil
local speed = 0.0            -- smoothed horizontal speed (m/s)
local enemies_near = 0
local last_enemy_time = -math.huge
local next_scan = 0.0
local state = "idle"

local function update_speed(now)
    local player = nier.get_player()
    if not player then
        last_pos, speed = nil, 0.0
        return false
    end
    local p = player.position
    if last_pos and last_time and now > last_time then
        local dt = now - last_time
        local dx, dz = p.x - last_pos.x, p.z - last_pos.z
        local instant = math.sqrt(dx * dx + dz * dz) / dt
        if instant > 100 then
            instant = 0 -- teleport / load
        end
        -- Low-pass filter (~0.2 s) so one odd frame doesn't flip the state.
        local a = math.min(1.0, dt / 0.2)
        speed = speed + (instant - speed) * a
    end
    last_pos, last_time = { x = p.x, z = p.z }, now
    return true
end

local function scan_enemies(now)
    if now < next_scan then
        return
    end
    next_scan = now + 0.25

    local player = nier.get_player()
    if not player then
        enemies_near = 0
        return
    end
    local p = player.position
    local r2 = settings.combat_radius * settings.combat_radius
    local count = 0
    for _, e in ipairs(nier.get_entities("EmBase")) do
        local x, y, z = e:get_position()
        if x then
            local dx, dy, dz = x - p.x, y - p.y, z - p.z
            if dx * dx + dy * dy + dz * dz <= r2 then
                local hp = e:get_health_field()
                if hp == nil or hp > 0 then
                    count = count + 1
                end
            end
        end
    end
    enemies_near = count
    if count > 0 then
        last_enemy_time = now
    end
end

local function detect_state(now)
    if now - last_enemy_time <= settings.combat_linger then
        return "combat"
    end
    if speed >= settings.run_speed then
        return "running"
    end
    return "idle"
end

-- ---------------------------------------------------------------------------------------------
-- Blend toward the active preset and push it to the camera
-- ---------------------------------------------------------------------------------------------
local current = { distance = presets.idle.distance, shoulder = presets.idle.shoulder, height = presets.idle.height }
local last_frame = nil

nier.on_frame(function()
    local now = nier.time()
    local dt = last_frame and (now - last_frame) or 0
    last_frame = now

    if not settings.enabled then
        nier.camera.clear_offset()
        return
    end

    if not update_speed(now) then
        -- No player (menu / loading): keep the offset as is, the framework pauses it anyway.
        return
    end
    scan_enemies(now)
    state = detect_state(now)

    local target = presets[state]
    local a = settings.blend_time > 0 and (1 - math.exp(-dt / settings.blend_time)) or 1
    for k, v in pairs(target) do
        current[k] = current[k] + (v - current[k]) * a
    end

    nier.camera.set_offset(current.distance, current.shoulder, current.height)
end)

-- ---------------------------------------------------------------------------------------------
-- UI (Scripts tab)
-- ---------------------------------------------------------------------------------------------
local save_message, save_message_until = nil, 0

nier.on_draw_ui(function()
    if not imgui.collapsing_header("Camera tweaks") then
        return
    end

    local changed
    changed, settings.enabled = imgui.checkbox("Enabled", settings.enabled)

    imgui.text(string.format("State: %s   |   camera: %s", state, nier.camera.status()))
    imgui.text(string.format("Speed: %.2f m/s   Enemies within %.0f m: %d", speed, settings.combat_radius, enemies_near))
    imgui.text(string.format("Applied: distance %.2f  shoulder %.2f  height %.2f", current.distance, current.shoulder, current.height))

    imgui.separator()
    for _, name in ipairs(STATES) do
        local p = presets[name]
        if imgui.collapsing_header("Preset: " .. name) then
            changed, p.distance = imgui.slider_float(name .. " distance scale", p.distance, 0.3, 2.0)
            changed, p.shoulder = imgui.slider_float(name .. " shoulder (m)", p.shoulder, -2.0, 2.0)
            changed, p.height = imgui.slider_float(name .. " height (m)", p.height, -1.5, 1.5)
        end
    end

    if imgui.collapsing_header("Detection") then
        changed, settings.run_speed = imgui.slider_float("Running above (m/s)", settings.run_speed, 1.0, 15.0)
        changed, settings.combat_radius = imgui.slider_float("Combat radius (m)", settings.combat_radius, 5.0, 60.0)
        changed, settings.combat_linger = imgui.slider_float("Combat linger (s)", settings.combat_linger, 0.0, 10.0)
        changed, settings.blend_time = imgui.slider_float("Blend time (s)", settings.blend_time, 0.0, 2.0)
    end

    imgui.separator()
    if imgui.button("Save presets") then
        save_message = save() and ("Saved to " .. CONFIG_PATH) or "Save failed (see log)"
        save_message_until = nier.time() + 3
    end
    if save_message and nier.time() < save_message_until then
        imgui.same_line()
        imgui.text(save_message)
    end
end)

nier.log("camera_tweaks.lua loaded")
