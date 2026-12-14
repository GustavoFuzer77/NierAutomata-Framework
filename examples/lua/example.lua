-- NierFramework example script.
-- Every .lua file in nierframework/autorun is loaded at startup (alphabetical order).
-- Use "Reload scripts" in the Scripts tab (Insert menu) after editing.
--
-- Callbacks (and the thread they run on):
--   nier.on_frame(fn)              render thread, every frame
--   nier.on_draw_ui(fn)            render thread, while the Scripts tab is visible (imgui.* only here)
--   nier.on_update(fn)             GAME thread, every game tick (game functions can be called here)
--   nier.on_entity_spawn(fn(e))    game thread, after an entity is created
--   nier.on_entity_destroy(fn(h))  game thread, when an entity is terminated (receives the handle)
--   nier.on_input(fn(msg, wp, lp)) render thread, window keyboard/mouse messages (WM_*)
--
-- Functions:
--   nier.log(...) / print(...)     -> nierframework/log.txt
--   nier.get_player()              snapshot { name, handle, position = {x, y, z}, facing, action_state, action_substate,
--                                    character ("2B"/"9S"/"A2"/"unknown"), model_id, hp, hp_max, level, max_level, exp, money,
--                                    weapon_set (1/2), weapons = { [1] = { light = id, heavy = id }, [2] = {...} } (item ids),
--                                    pod ("A"/"B"/"C"), pod_programs = { A = id, B = id, C = id } (raw program ids) } or nil
--   nier.player.set_hp(hp)         game thread only; clamped to 0..hp_max. false if there is no player
--   nier.player.set_money(g)       game thread only; negative -> 0
--   nier.player.set_pod_program(pod, id)      game thread; pod "A"/"B"/"C", id 0 (none)..24; applies immediately
--   nier.player.set_weapon(set, slot, id|nil) game thread; set 1/2, slot "light"/"heavy", known weapon id or nil (empty);
--                                             returns written, applied (applied is always false for now: the new
--                                             weapon shows up at the next pause / menu close)
--   nier.player.set_invincible(seconds)       game thread; the game's own invincibility timer (0 ends it)
--   nier.player.set_flashlight(on)            game thread; through the game's onFlashLight / offFlashLight
--   nier.player.swap() / partner()            game thread: switch to the AI partner (2B <-> 9S), the game's changePlayer
--   nier.player.set_costume(id[, animate])    game thread; outfit (2B 0..3, 9S/A2 0..1; 1 = DLC), kept across loads
--   nier.player.set_god_mode(on), nier.player.god_mode()   any thread; the Player tab "God mode" switch
--                                  (get_player() also has flashlight, invincible, god_mode, lock_on, target)
--   nier.player.get_target()       Entity the player has locked on, or nil (any thread)
--   nier.on_damage(fn(victim, attacker, amount, hp))   game thread (queued; the game applies damage on worker threads).
--                                  victim/attacker are Entity (attacker nil when there is none: A2's berserk drain,
--                                  other non-hit damage); hp = victim hp right after the hit
--   entity:set_hp(hp)              game thread; any character (enemies too), clamped to 0..hp_max
--   entity:set_invincible(seconds) game thread; player characters and enemies (the game's own timer), 0 ends it
--   entity:invincible()            seconds left, nil for other classes
--   Enemies: nier.get_entities("EmBase"); their hp: entity:get_hp() / get_hp_max() (game thread) or get_health_field()
--                                  (action_state: 0/1 idle, 2 moving, 3 running, 5 jump, 11 fall, 16 light attack,
--                                   18 evade, 20 heavy attack; other values not mapped yet)
--   nier.get_player_entity()       Entity or nil
--   nier.get_entities([class])     array of Entity, optionally only RTTI subclasses of `class` ("EmBase", ...)
--   nier.get_entity(handle)        Entity or nil
--   nier.is_game_thread()
--   nier.time()                    seconds (monotonic, fractional) for speeds / timers / blends
--   nier.data_dir()                absolute path of the nierframework folder ("C:/.../nierframework");
--                                  use it for your files: io.open(nier.data_dir() .. "/my_mod.log", "a")
--                                  (relative paths depend on the working dir, which is not the game folder)
--   nier.config.load(name, settings) / save(name, settings)   settings table <-> nierframework/<name>.cfg;
--                                  load only reads keys present in `settings` (your defaults), typed like them
--
-- UI (only inside nier.on_draw_ui): imgui.text / text_colored / button / checkbox / slider_float /
--   input_text(label, text) -> changed, text / collapsing_header / same_line / separator
--
-- Inventory & game text:
--   nier.inventory.list()          { {slot, id, count, name}, ... } (items shared by every character)
--   nier.inventory.count(id) / name(id)   count (0 = none) / name of any item id (weapons, chips, programs too)
--   nier.inventory.add(id, amount) game thread: the game's MiscState.addItem (negative removes; weapons/programs too)
--   nier.inventory.weapons() / pod_programs() / chips() -> owned (any thread)
--   nier.text(key)                 any game UI text by key, e.g. nier.text("CORE_POD_NAME_03") -> "Pod C"
--
-- Pod:
--   nier.pod.get([pod])            Pod "A"/"B"/"C" (nil = active): { pod, active, entity, position = {x,y,z}, firing } or nil
--   nier.pod.set_control(on)       game thread: the game's Pod move mode (steer the Pod, character hidden); false = back
--   nier.pod.control()             true/false, nil without a player
--   nier.pod.set_position(x, y, z) / clear_position()   keep the active Pod at a world position (every frame)
--   nier.player.hold(button[, down]) virtual button ("light", "heavy", "jump", "evade", "pod_fire", "pod_program")
--                                  held until released; nier.player.release_all(), nier.player.held()
--   nier.player.block_buttons(on)  the game ignores the player's real buttons (not movement) while on
--   nier.player.block_movement(on) the game ignores the player's movement (stick / WASD) while on
--   nier.player.buttons()          names of the buttons the player really holds (also while blocked)
--
-- Keys & controller (any thread; never write key codes / message numbers, use the names):
--   nier.keys.F9 / SPACE / CTRL / W / ["1"] / NUM_0 / MOUSE_LEFT ...   key names; nier.keys.name(key) -> "F9"
--   nier.input.key_down(nier.keys.W)  held right now (game window in front)
--   nier.input.msg.KEY_DOWN / KEY_UP / ...   messages nier.on_input receives
--   nier.gamepad.A / B / X / Y / LB / RB / LT / RT / L3 / R3 / BACK / START / DPAD_UP ...  (also CROSS, L1, R2 ...)
--   nier.gamepad.down(nier.gamepad.RT) / down({nier.gamepad.L3, nier.gamepad.R3})  held / combo held
--   nier.gamepad.get([index])      controller or nil: { index, left/right = {x, y} (-1..1, deadzone applied),
--                                  lt, rt (0..1), buttons[nier.gamepad.A] = bool, raw }; also while blocked
--   nier.gamepad.buttons() / name(button)   every button (binding UIs) / label ("L3")
--   nier.is_menu_open()            NierFramework menu open (the game sees no input then)
--
-- Camera (any thread; see the Camera Tweaks mod):
--   nier.camera.get()              snapshot { position, target, distance, desired_distance, pitch, yaw, mode } or nil
--   nier.camera.set_offset(distance_scale, shoulder, height[, shift_target])
--                                  applied after every camera update in gameplay (paused in menus,
--                                  loading, cutscenes and other camera modes); cleared on script reload
--   nier.camera.clear_offset()      offsets are per script (several scripts: combined); clears only yours
--   nier.camera.set_focus(x, y, z) orbit this world point instead of the character (game rotation and distance
--                                  kept, offset applies on top); nier.camera.clear_focus()
--   nier.camera.set_subject(entity) the camera follows this entity (Entity or handle) instead of the player;
--                                  clear_subject() / set_subject(nil); get_subject() -> Entity or nil
--   nier.camera.status()           "active", "paused: <reason>", "idle", "overridden by the Camera tab", "unavailable"
--
-- Game state (any thread):
--   nier.game.is_loading()         true while a level/area loads (fast travel, load game); nil if unavailable
--   nier.game.is_paused()          true while the pause menu is open (the game also pauses on focus loss)
--   nier.game.get_speed()          character speed (player and enemies), 1.0 = normal; NOT the camera/world (nil if unavailable)
--   nier.game.get_character_speed() / set_character_speed(x): same as get_speed / set_speed
--   nier.game.set_speed(x)         game thread only (on_update); 0.05..4.0; stays until changed (reset with 1.0)
--   nier.game.flag(group, bit)     the game's own flag words, group = "STA" | "STP" | "GAME" | "DISP"
--   nier.game.flags(group)         array of set bits (watch them live in the Game tab)
--   nier.game.set_flag(group, bit, on)   game thread only; same as the game's MiscState.<GROUP>_ON/_OFF
--   nier.game.known                observed bits: STP_LOADING (176), GAME_TALKING (24)
--
-- Game script functions (the game's own "Class.function" registry, 869 on this build):
--   nier.script.list([filter])     array of { name, signature, owner, on_entity, callable, args, returns }
--   nier.script.get(name)          one description or nil. Browse them in the Functions tab.
--   e:call(name, ...)              call one on an entity (game thread): e:call("Pl0000.setCamReset"),
--                                  e:call("BehaviorAppBase.requestAnimSpdRate", 1.5). Arguments and return
--                                  values: integer / number / boolean, checked against the real signature;
--                                  a vector argument (const Hw::cVec4&) is a table {x, y, z[, w]}, e.g.
--                                  e:call("Pl0000.setRunTarget", {x, y, z}).
--
-- Entity (holds only a handle; methods return nil once the entity is gone):
--   e.handle, e:is_valid(), e:get_name(), e:get_class(), e:is_a("BehaviorAppBase")
--   e:get_position() -> x, y, z    e:get_facing()    e:get_health_field()
--   e:get_action() -> action, sub, a3, a4    game thread: e:set_action(action[, sub, a3, a4]) (the game's own setAction;
--                                  only ids seen with get_action, unknown ids can crash the game)
--   e:get_motion() -> {name ("pl0000_0009"), time, length, speed, frame, frames, loops} | nil    e:get_motions() -> {...}
--   game thread: e:play_motion("0100" | 0x100[, blend seconds = 0.2]) (the game's own play-motion function)
--   e:get_meshes() -> {{name, visible}, ...}    e:set_mesh_visible(name, on) -> bool (kept over the outfit)
--   e:clear_mesh_visible([name]) (the game decides again)    e:mesh_override(name) -> true/false/nil
--   e:set_flying(on) (game thread) / e:get_flight_unit() -> ship Entity | nil (flight unit; set_position moves both)
--   e:get_bones() -> {bone ids}    e:get_bone_position(id) -> x, y, z (world)
--   e:get_bone(id) -> {id, index, parent, position, axis_x/y/z, local_position, rotation (Euler, radians), scale}
--   game thread only: e:get_hp(), e:get_hp_max(), e:call(name, ...), e:set_position(x, y, z) (the game's teleport for
--   player characters, experimental direct write for anything else)

nier.log("example.lua loaded")

local frames = 0
local show_details = true
local last_player_name = nil
local player_hp, player_hp_max = nil, nil
local spawned = 0

nier.on_frame(function()
    frames = frames + 1

    -- Log once whenever the controlled character changes (or appears / disappears).
    local player = nier.get_player()
    local name = player and player.name or nil
    if name ~= last_player_name then
        nier.log("controlled entity:", name or "none")
        last_player_name = name
    end
end)

-- Game functions (getHp) may only run on the game thread: sample here, display in on_draw_ui.
nier.on_update(function()
    local p = nier.get_player_entity()
    if p then
        local ok, hp = pcall(p.get_hp, p)
        local ok2, hp_max = pcall(p.get_hp_max, p)
        player_hp = ok and hp or nil
        player_hp_max = ok2 and hp_max or nil
    else
        player_hp, player_hp_max = nil, nil
    end
end)

nier.on_entity_spawn(function(entity)
    spawned = spawned + 1
end)

nier.on_draw_ui(function()
    if not imgui.collapsing_header("Example script") then
        return
    end

    imgui.text(string.format("Frames since load: %d   Entities spawned since load: %d", frames, spawned))

    local changed
    changed, show_details = imgui.checkbox("Show player details", show_details)

    if show_details then
        local player = nier.get_player()
        if player == nil then
            imgui.text_colored("No player (menu / loading)", 1.0, 0.8, 0.3)
        else
            local p = player.position
            imgui.text(string.format("%s  pos: %.2f, %.2f, %.2f  yaw: %.1f deg",
                player.name, p.x, p.y, p.z, math.deg(player.facing)))
            if player_hp then
                imgui.text(string.format("HP (getHp on game thread): %d / %d", player_hp, player_hp_max or -1))
            end
        end

        imgui.text(string.format("Enemies alive: %d   NPCs: %d",
            #nier.get_entities("EmBase"), #nier.get_entities("NPC")))
    end

    if imgui.button("Say hi in the log") then
        nier.log("hi from example.lua at frame", frames)
    end
end)
