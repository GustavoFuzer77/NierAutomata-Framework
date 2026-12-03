-- Smoke test: nier.config save -> load round trip (nested tables, types from the defaults, unknown keys ignored).
local saved = {
    enabled = false,
    speed = 2.5,
    count = 7,
    label = "hello world",
    idle = { distance = 0.75 },
    skip = function() end, -- not saved
}
local ok, err = nier.config.save("zz_smoketest", saved)

local loaded = { enabled = true, speed = 1.0, count = 0, label = "", idle = { distance = 1.0 }, extra = 42 }
local found = nier.config.load("zz_smoketest", loaded)
nier.log("SMOKETEST config =", ok, err, found, loaded.enabled, loaded.speed, loaded.count, loaded.label,
    loaded.idle.distance, loaded.extra)
nier.log("SMOKETEST config missing / bad name =", nier.config.load("zz_does_not_exist", {}),
    not pcall(nier.config.save, "../evil", {}))
os.remove(nier.config.path("zz_smoketest"))
