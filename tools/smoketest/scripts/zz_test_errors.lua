-- Smoke test: error handling. Loaded after example.lua (zz_ prefix).
-- Expected (checked by run.ps1):
--   * this script loads ("[Lua] Loaded zz_test_errors.lua")
--   * the on_frame callback errors on frame 3 and gets disabled, other scripts keep running
--   * imgui.* outside on_draw_ui raises an error instead of crashing
nier.log("SMOKETEST get_player =", nier.get_player())

local n = 0
nier.on_frame(function()
    n = n + 1
    if n == 3 then
        error("SMOKETEST intentional error")
    end
end)

local ok, err = pcall(function() imgui.text("x") end)
nier.log("SMOKETEST imgui outside draw_ui blocked =", not ok, err)
