-- fly.lua - "infinite jump" / fly test for NierFramework.
-- Install: copy to <game>/nierframework/autorun/ and press "Reload scripts" (Scripts tab).
--
-- Hold SPACE: rise. Release: fall normally, or hover if "Hover after release" is on (CTRL descends).
-- Keyboard only for now (gamepad input doesn't reach Lua yet).
--
-- EXPERIMENTAL: there is no validated jump/velocity field yet. This writes cModel.position directly
-- (entity:set_position, offset FROM AutomataMP). The game's physics may overwrite it every tick; the
-- "Write sticks" line in the UI tells you whether it does on your build.

local WM_KEYDOWN, WM_KEYUP = 0x0100, 0x0101
local VK_SPACE, VK_CONTROL = 0x20, 0x11

local enabled = true
local hover = true
local speed = 0.15        -- units per game tick
local axis = 2            -- 1 = X, 2 = Y, 3 = Z (Y is assumed to be "up": not validated yet)

local space_held, ctrl_held = false, false
local hover_value = nil   -- height we hold while hovering
local last_written = nil  -- what we wrote last tick (to check if the write stuck)
local stuck_ok, stuck_bad = 0, 0
local status = "waiting for the player"

nier.on_input(function(msg, wparam)
    if msg == WM_KEYDOWN or msg == WM_KEYUP then
        local down = (msg == WM_KEYDOWN)
        if wparam == VK_SPACE then space_held = down end
        if wparam == VK_CONTROL then ctrl_held = down end
    end
end)

local function get(pos, i) return pos[i] end

-- Game thread: set_position is only allowed here.
nier.on_update(function()
    if not enabled then
        hover_value, last_written = nil, nil
        return
    end

    local player = nier.get_player_entity()
    if player == nil then
        status = "no player"
        hover_value, last_written = nil, nil
        return
    end

    local x, y, z = player:get_position()
    if x == nil then
        status = "position unreadable"
        return
    end
    local pos = { x, y, z }

    -- Did last tick's write survive until now? (pos is read before we write again)
    -- If the game reverts it, the value read back is ~`speed` below what we wrote, so the tolerance
    -- must be smaller than one step. Approximate: physics may also move the player a little per tick.
    if last_written ~= nil then
        if math.abs(get(pos, axis) - last_written) < speed * 0.5 then
            stuck_ok = stuck_ok + 1
        else
            stuck_bad = stuck_bad + 1
        end
        last_written = nil
    end

    local target = nil
    if space_held then
        target = get(pos, axis) + speed
        hover_value = target
    elseif hover and hover_value ~= nil then
        if ctrl_held then
            hover_value = hover_value - speed
        end
        target = hover_value
    end

    if target == nil then
        status = "idle (hold SPACE)"
        return
    end

    pos[axis] = target
    local ok, written = pcall(player.set_position, player, pos[1], pos[2], pos[3])
    if not ok then
        status = "set_position error: " .. tostring(written)
        enabled = false -- e.g. no game thread: stop instead of spamming errors
        nier.log("fly.lua disabled:", written)
    elseif not written then
        status = "set_position refused (entity gone / not a cModel)"
    else
        status = space_held and "rising" or "hovering"
        last_written = target
    end
end)

nier.on_draw_ui(function()
    if not imgui.collapsing_header("Fly (infinite jump test)") then
        return
    end

    local changed
    changed, enabled = imgui.checkbox("Enabled", enabled)
    changed, hover = imgui.checkbox("Hover after release (CTRL descends)", hover)
    if changed and not hover then hover_value = nil end
    changed, speed = imgui.slider_float("Speed per tick", speed, 0.01, 1.0)

    imgui.text("Up axis:")
    for i, name in ipairs({ "X", "Y", "Z" }) do
        imgui.same_line()
        if imgui.button((axis == i and "[" .. name .. "]" or name) .. "##axis" .. i) then
            axis = i
            hover_value = nil
        end
    end

    imgui.text("Status: " .. status .. (space_held and "  [SPACE]" or ""))

    local total = stuck_ok + stuck_bad
    if total > 0 then
        local pct = 100 * stuck_ok / total
        local r, g = 0.4, 1.0
        if pct < 90 then r, g = 1.0, 0.4 end
        imgui.text_colored(string.format("Write sticks: %d / %d ticks (%.0f%%)", stuck_ok, total, pct), r, g, 0.4)
        if pct < 90 then
            imgui.text("  -> the game overwrites cModel.position: the real transform lives elsewhere")
        end
    end
    if imgui.button("Reset stats") then stuck_ok, stuck_bad = 0, 0 end
end)

nier.log("fly.lua loaded (hold SPACE to fly)")
