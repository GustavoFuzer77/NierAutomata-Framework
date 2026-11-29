-- Smoke test: nier.on_input receives window keyboard messages (smoketest posts WM_KEYDOWN 'A').
local WM_KEYDOWN = 0x0100
local seen = false

nier.on_input(function(msg, wparam, lparam)
    if msg == WM_KEYDOWN and wparam == string.byte("A") and not seen then
        seen = true
        nier.log("SMOKETEST on_input WM_KEYDOWN A")
    end
end)
