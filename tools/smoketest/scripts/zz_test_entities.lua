-- Smoke test: entity API + game-thread events (run with ForcePresentTick=1, no real game data).
local updates = 0
local reported = false

nier.on_update(function()
    updates = updates + 1
    if updates == 5 and not reported then
        reported = true
        nier.log("SMOKETEST on_update ticks =", updates, "game_thread =", nier.is_game_thread())
        local list = nier.get_entities()
        nier.log("SMOKETEST get_entities type =", type(list), "count =", #list)
        nier.log("SMOKETEST get_entity(bogus) =", nier.get_entity(0x12345678))
        nier.log("SMOKETEST get_player_entity =", nier.get_player_entity())
        nier.log("SMOKETEST enemies =", #nier.get_entities("EmBase"))
        -- No game: no player and no money anchor -> false, no crash.
        nier.log("SMOKETEST player setters on game thread =", nier.player.set_hp(100), nier.player.set_money(100))
        -- No game: anchors missing -> false; bad arguments -> Lua error.
        nier.log("SMOKETEST equipment setters on game thread =", nier.player.set_pod_program("C", 1),
            nier.player.set_weapon(2, "heavy", nil))
        -- Combat: no player -> no target; on_damage registers (no events without the game).
        nier.on_damage(function() end)
        nier.log("SMOKETEST combat =", nier.player.get_target(), type(nier.on_damage))
        -- Pod: no player -> no Pod / no control mode; fire and the position override are plain switches.
        nier.pod.fire(true)
        local firing = nier.pod.firing()
        nier.pod.fire(false)
        nier.pod.set_position(1, 2, 3)
        local overridden = nier.pod.position_overridden()
        nier.pod.clear_position()
        nier.player.hold("jump")
        nier.player.hold("light", true)
        nier.player.hold("light", false)
        nier.player.block_buttons(true)
        local held, blocked = table.concat(nier.player.held(), ","), nier.player.buttons_blocked()
        nier.player.block_buttons(false)
        nier.player.block_movement(true)
        local move_blocked = nier.player.movement_blocked()
        nier.player.block_movement(false)
        nier.player.release_all()
        nier.log("SMOKETEST buttons =", held, blocked, nier.player.buttons_blocked(), #nier.player.held(),
            not pcall(nier.player.hold, "dance"), #nier.player.buttons(), move_blocked, nier.player.movement_blocked())
        nier.log("SMOKETEST pod =", nier.pod.get(), nier.pod.get_entity("B"), nier.pod.control(), nier.pod.set_control(true),
            firing, nier.pod.firing(), overridden, nier.pod.position_overridden(), not pcall(nier.pod.get, "D"))
        -- No player -> false; god mode is just a switch (any thread).
        nier.player.set_god_mode(true)
        local god_on = nier.player.god_mode()
        nier.player.set_god_mode(false)
        nier.log("SMOKETEST cheats on game thread =", nier.player.set_invincible(5), nier.player.set_flashlight(true),
            god_on, nier.player.god_mode())
        nier.log("SMOKETEST equipment bad args rejected =", not pcall(nier.player.set_pod_program, "D", 1),
            not pcall(nier.player.set_pod_program, "A", 99), not pcall(nier.player.set_weapon, 3, "light", 1070),
            not pcall(nier.player.set_weapon, 1, "medium", 1070), not pcall(nier.player.set_weapon, 1, "light", 2))
    end
end)

nier.on_entity_spawn(function(entity)
    nier.log("SMOKETEST spawn", tostring(entity))
end)

nier.on_entity_destroy(function(handle)
    nier.log("SMOKETEST destroy", handle)
end)
