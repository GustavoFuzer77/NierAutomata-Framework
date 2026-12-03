-- Smoke test: inventory / game text without a game (anchors unavailable -> empty / nil, no errors).
nier.log("SMOKETEST inventory =", #nier.inventory.list(), nier.inventory.count(0), nier.inventory.name(0), nier.text("CORE_POD_NAME_01"))
nier.log("SMOKETEST location =", nier.game.location())
nier.log("SMOKETEST inventory.add off-thread rejected =", not pcall(nier.inventory.add, 0, 1))
local done = false
nier.on_update(function()
    if done then
        return
    end
    done = true
    nier.log("SMOKETEST inventory.add on game thread =", nier.inventory.add(0, 1), not pcall(nier.inventory.add, -1, 1))
end)
