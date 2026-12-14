-- Smoke test: nier.on_input receives window keyboard messages (smoketest posts WM_KEYDOWN 'A').
local WM_KEYDOWN = 0x0100
local seen = false

nier.on_input(function(msg, wparam, lparam)
    if msg == WM_KEYDOWN and wparam == string.byte("A") and not seen then
        seen = true
        nier.log("SMOKETEST on_input WM_KEYDOWN A")
    end
end)

-- nier.keys / nier.input / nier.gamepad: a controller may or may not be plugged in, so only types are checked.
local pad_done = false
nier.on_frame(function()
    if pad_done then return end
    pad_done = true
    local pad = nier.gamepad.get()
    local ok = pad == nil or (type(pad.left.x) == "number" and type(pad.buttons[nier.gamepad.A]) == "boolean" and pad.lt >= 0)
    nier.log("SMOKETEST gamepad ok =", ok, "names =", #nier.gamepad.buttons(), "bad index =", nier.gamepad.get(7) == nil,
        "menu_open type =", type(nier.is_menu_open()))
    nier.log("SMOKETEST keys =", nier.keys.F9 == 0x78, nier.keys.name(nier.keys.ESCAPE), nier.input.msg.KEY_DOWN == 0x100,
        type(nier.input.key_down(nier.keys.W)), type(nier.input.key_down("SPACE")), nier.gamepad.L3 == nier.gamepad.LS,
        nier.gamepad.name(nier.gamepad.R3), type(nier.gamepad.down({ nier.gamepad.L3, nier.gamepad.R3 })))
    nier.log("SMOKETEST keys bad args rejected =", not pcall(nier.input.key_down, "NOPE"), not pcall(nier.gamepad.down, "nope"),
        not pcall(nier.gamepad.down, { 1 }))
end)