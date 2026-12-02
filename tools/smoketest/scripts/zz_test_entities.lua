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
    end
end)

nier.on_entity_spawn(function(entity)
    nier.log("SMOKETEST spawn", tostring(entity))
end)

nier.on_entity_destroy(function(handle)
    nier.log("SMOKETEST destroy", handle)
end)
