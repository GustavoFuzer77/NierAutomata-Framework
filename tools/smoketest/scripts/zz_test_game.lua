-- Smoke test: nier.game / nier.script without a game (anchors unavailable -> nil / empty, no crash).
local done = false

nier.on_frame(function()
    if done then
        return
    end
    done = true
    nier.log("SMOKETEST game.is_loading =", nier.game.is_loading(), "is_paused =", nier.game.is_paused())
    nier.log("SMOKETEST game.flag =", nier.game.flag("STP", nier.game.known.STP_LOADING))
    nier.log("SMOKETEST game.flags count =", #nier.game.flags("GAME"))
    local ok, err = pcall(nier.game.flag, "NOPE", 1)
    nier.log("SMOKETEST game.flag bad group ok =", ok, "msg =", err and err:match("unknown flag group") ~= nil)
    ok = pcall(nier.game.set_flag, "DISP", 1, true) -- render thread -> must error, not write
    nier.log("SMOKETEST enums =", nier.enums.action.LADDER, nier.enums.ladder.CLIMB, nier.enums.camera_mode.NORMAL,
        nier.enums.flag.TALKING.group, nier.enums.flag.TALKING.bit, nier.enums.name("action", 59), nier.enums.name("action", 12345))
    nier.log("SMOKETEST game.flag enum =", nier.game.flag(nier.enums.flag.LOADING),
        "bad kind rejected =", not pcall(nier.enums.name, "nope", 1),
        "set_flag enum off-thread ok =", (pcall(nier.game.set_flag, nier.enums.flag.TALKING, true)))
    nier.log("SMOKETEST game.set_flag off-thread ok =", ok)
    ok = pcall(nier.game.set_speed, 0.5) -- render thread -> must error, not write
    nier.log("SMOKETEST game.get_speed =", nier.game.get_speed(), "set_speed off-thread ok =", ok)
    nier.log("SMOKETEST game.character_speed aliases =", nier.game.get_character_speed == nier.game.get_speed,
        nier.game.set_character_speed == nier.game.set_speed)
    local ok_hp = pcall(nier.player.set_hp, 1) -- render thread -> must error, not write
    local ok_money = pcall(nier.player.set_money, 1)
    nier.log("SMOKETEST player setters off-thread ok =", ok_hp, ok_money)
    local ok_pod = pcall(nier.player.set_pod_program, "A", 1)
    local ok_wpn = pcall(nier.player.set_weapon, 1, "light", 1070)
    nier.log("SMOKETEST equipment setters off-thread ok =", ok_pod, ok_wpn)
    nier.log("SMOKETEST cheats off-thread ok =", pcall(nier.player.set_invincible, 5), (pcall(nier.player.set_flashlight, true)))
    nier.log("SMOKETEST script.list count =", #nier.script.list(), "get =", nier.script.get("Pl0000.setCamReset"))
end)
