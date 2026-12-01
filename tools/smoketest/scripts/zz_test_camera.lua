-- Smoke test: camera API without a game (anchors unavailable -> nil / "unavailable", no errors).
local done = false

nier.on_frame(function()
    if done then
        return
    end
    done = true
    nier.log("SMOKETEST camera.get =", nier.camera.get())
    nier.log("SMOKETEST camera.status =", nier.camera.status())
    nier.camera.set_offset(0.5, 0.1, -0.2)
    nier.camera.set_offset(0 / 0, 1e9, -1e9) -- NaN / huge values must be clamped, not crash
    nier.camera.clear_offset()
    local t = nier.time()
    nier.log("SMOKETEST time type =", type(t), "nonneg =", t >= 0)
end)
