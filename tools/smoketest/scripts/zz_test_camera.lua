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
    nier.camera.set_offset({ distance = 0.6, height = -0.1, pitch = -20, yaw = 45 })
    nier.camera.set_offset({ pitch = 0 / 0 }) -- NaN pitch must be clamped, not crash
    nier.log("SMOKETEST camera offset bad args rejected =", not pcall(nier.camera.set_offset, "x"))
    nier.camera.clear_offset()
    nier.camera.set_focus(1, 2, 3)
    nier.camera.clear_focus()
    nier.log("SMOKETEST camera focus bad args rejected =", not pcall(nier.camera.set_focus, 0 / 0, 0, 0))
    nier.camera.clear_subject()
    nier.camera.set_subject(nil)
    nier.log("SMOKETEST camera subject unknown handle rejected =", not pcall(nier.camera.set_subject, 0x12345600),
        "bad type rejected =", not pcall(nier.camera.set_subject, "x"), "none =", nier.camera.get_subject() == nil)
    local t = nier.time()
    nier.log("SMOKETEST time type =", type(t), "nonneg =", t >= 0)
    -- data_dir must be absolute and writable (scripts can't rely on the working directory).
    local path = nier.data_dir() .. "/zz_test_data_dir.tmp"
    local f = io.open(path, "w")
    if f then
        f:write("ok")
        f:close()
        f = io.open(path, "r")
    end
    local content = f and f:read("a")
    if f then
        f:close()
    end
    os.remove(path)
    nier.log("SMOKETEST data_dir absolute =", nier.data_dir():match("^%a:/") ~= nil, "roundtrip =", content)
end)
