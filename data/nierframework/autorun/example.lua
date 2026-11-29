-- NierFramework example script.
-- Every .lua file in nierframework/autorun is loaded at startup (alphabetical order).
-- Use "Reload scripts" in the Scripts tab (Insert menu) after editing.
--
-- API (phase 1):
--   nier.on_frame(fn)    fn() runs every frame on the render thread
--   nier.on_draw_ui(fn)  fn() runs while the Scripts tab is visible; imgui.* only works here
--   nier.log(...)        writes to nierframework/log.txt (print does the same)
--   nier.get_player()    snapshot table { name, handle, position = {x, y, z}, facing } or nil

nier.log("example.lua loaded")

local frames = 0
local show_details = true
local last_player_name = nil

nier.on_frame(function()
    frames = frames + 1

    -- Log once whenever the controlled character changes (or appears / disappears).
    local player = nier.get_player()
    local name = player and player.name or nil
    if name ~= last_player_name then
        nier.log("controlled entity:", name or "none")
        last_player_name = name
    end
end)

nier.on_draw_ui(function()
    if not imgui.collapsing_header("Example script") then
        return
    end

    imgui.text(string.format("Frames since load: %d", frames))

    local changed
    changed, show_details = imgui.checkbox("Show player details", show_details)

    if show_details then
        local player = nier.get_player()
        if player == nil then
            imgui.text_colored("No player (menu / loading)", 1.0, 0.8, 0.3)
        else
            local p = player.position
            imgui.text(string.format("%s  pos: %.2f, %.2f, %.2f  yaw: %.1f deg",
                player.name, p.x, p.y, p.z, math.deg(player.facing)))
        end
    end

    if imgui.button("Say hi in the log") then
        nier.log("hi from example.lua at frame", frames)
    end
end)
