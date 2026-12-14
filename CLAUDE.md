# NierFramework

Modding framework for NieR:Automata (Steam, current version, x64, DX11), in the style of REFramework:
a proxy `dinput8.dll` that exposes the engine to modders through Lua and a C API.
PlatinumGames' engine has no reflection, so the SDK (structs, offsets, functions) is reversed by hand
and game addresses are found **at runtime via anchors** (strings, xrefs, MSVC RTTI, patterns), never
hardcoded offsets.

## Architecture (each layer only calls the one below)

1. **Mods**: Lua scripts in `nierframework/autorun/*.lua`, native plugin DLLs
2. **Public API**: Lua 5.4 + sol2 (`src/api/lua/`), C API (`include/nierframework/API.h`, stable ABI), ImGui UI (`src/ui/`)
3. **Core** (`src/core/`): HookManager (SafetyHook inline + mid), AnchorResolver (kananlib; Triton optional),
   Addresses (central anchor registry), EventBus (on_frame, on_entity_spawn, on_entity_update, on_input), Log
4. **Reversed SDK** (`src/sdk/`): Entity, EntityList, Player, Pod, Enemy (base: AutomataMP)
5. **Loader** (`src/loader/`): dinput8 proxy (forwards to System32\dinput8.dll), DX11 Present/ResizeBuffers hook
6. **Game**: NieRAutomata.exe

Other folders: `third_party/` (git submodules), `reference/AutomataMP` (read-only clone, gitignored, not built),
`tools/nierfw-analyze` (offline anchor validator + reversing helper, always built; Triton extras optional),
`data/nierframework/` (files deployed next to the game exe: config.ini only, the framework ships no scripts),
`examples/` (example Lua script + plugin, not shipped), `mods/` (gitignored: mods under development, each its own
git repo laid out like the game folder, e.g. `mods/<mod>/nierframework/autorun/*.lua`; deployed by `nierfw-deploy`
for testing, then published from their own repo).

## Hard rules

- **Never invent offsets, addresses, class names or game strings.** Anything taken from AutomataMP is marked
  `// FROM AutomataMP (não validado na build atual)`. Anything unknown is `// TODO(reversing): ...`. Never guess.
- Every anchor has at least one fallback strategy and fails with a clear log line instead of crashing.
  A fallback must be validated with `nierfw-analyze --verify` (it must find the SAME address as the primary).
  Features that depend on a failed anchor disable themselves.
- Game pointers are read with checks (`nierfw::mem::safe_read` / SEH), never dereferenced blindly.
- Lua callbacks run only on the game/render thread (inside Present). Other threads must marshal work there.
- Never redistribute game asset files (reading them for reversing is allowed).
- Ported AutomataMP code keeps the MIT notice at the top of the file; list new third-party code in `THIRD_PARTY_NOTICES.md`.

## Conventions

- C++20, MSVC, x64 only. Namespace `nierfw::` (sub-namespaces `nierfw::core`, `nierfw::sdk`, `nierfw::ui`, `nierfw::lua`).
- Formatting: `.clang-format` (copied from AutomataMP: LLVM base, 4 spaces, 140 cols, `PointerAlignment: Left`).
- Files: `PascalCase.hpp/.cpp` for classes; `snake_case` for functions and variables; `m_` prefix for members.
- Logging via spdlog (`nierframework/log.txt`; the previous run's log is kept as `log.prev.txt`, read it after a crash + restart).
- User-facing text (ImGui, log messages, config comments, MessageBoxes) is in English.

## Build

Requirements: Visual Studio 2022 (C++ workload), CMake >= 3.28, git.

```
git submodule update --init --recursive
build_vs2022.bat                     :: RelWithDebInfo by default
build_vs2022.bat Release -DNIERFW_DEPLOY=ON
```

Plain CMake (no cmkr). Dependencies: `cmake/Dependencies.cmake`. bddisasm (via kananlib) and Zydis
(via safetyhook) are fetched by FetchContent at configure time. Output: `build/src/<Config>/dinput8.dll`.

Options:
- `NIERFW_DEPLOY` (ON): post-build copy into `NIERFW_GAME_DIR` via `cmake/Deploy.cmake`
  (always refreshes `dinput8.dll` + `autorun/` + the `nierframework/` files of every `mods/<mod>`; `config.ini` only if missing, to keep user edits)
- `NIERFW_GAME_DIR` (default `C:/Program Files (x86)/Steam/steamapps/common/NieRAutomata`)
- `NIERFW_WITH_TRITON` (OFF): Triton-backed extras for the resolver/analyzer (not implemented yet; needs z3/capstone/boost, e.g. via vcpkg)

## Install

Copy `dinput8.dll` and the `data/nierframework/` folder into the game folder (next to `NieRAutomata.exe`),
or build with `-DNIERFW_DEPLOY=ON`. Uninstall by deleting `dinput8.dll` and `nierframework/`.

## Known game builds

| Exe | PE timestamp | SizeOfImage | Notes |
|---|---|---|---|
| NieRAutomata.exe (Steam, Nov 2026) | `0x6AC89519` | `0x18BE000` | Dev target. Proxy + log validated 2026-11-29 |

## Testing without the game

`build/<Config>/nierfw-smoketest.exe <path\to\dinput8.dll>` creates a window + D3D11 swapchain, loads the DLL,
presents 240 frames with one ResizeBuffers and calls DirectInput8Create through the proxy. Exit code 0 = OK.
The framework log lands in `build/<Config>/nierframework/log.txt`. Run it after loader/UI changes, before testing in-game.

## Anchors (src/core/AnchorResolver, src/core/Addresses.cpp)

- Every game address is an `Anchor` registered in `addresses::register_all()` with >= 2 `Strategy`s
  (primary first). A strategy = source (`string_ref`, `pattern`, `rtti_vtable`, `rtti_object`) + steps
  (`add`, `rip`, `disasm`, `opcode`, `function_start`, `deref`). The anchor kind (function/global/vtable)
  adds a sanity check on the final address (section permissions / RTTI locator).
- `pattern` sources run every match and require consensus (ambiguous patterns fail instead of guessing).
- Anchors are resolved on the init thread after the first Present; the "Anchors" ImGui tab shows
  status, RVA and which strategy won (`OK*` = a fallback won) and can re-verify every strategy in-game.
- `nierfw-analyze.exe [--verify] [exe]`: resolves all anchors against the exe on disk (no game code runs).
  `--verify` runs each strategy alone and fails on any disagreement. `rtti_object` is runtime-only (skipped).
- Reversing helpers: `nierfw-analyze --xrefs <rva>` (references + strings of the referencing functions,
  with occurrence/ref counts) and `--disasm <rva> <count>`. Use them to build new fallbacks from the binary.
- Run `nierfw-analyze --verify` after any change to Addresses.cpp and after every game update.

## Lua API (src/api/lua)

- `ScriptRunner` owns one `sol::state`; loads `nierframework/autorun/*.lua` (sorted) on the first frame
  and on "Reload scripts". Lua runs on two threads, always under one recursive mutex:
  render thread (`on_frame`, `on_draw_ui`, `on_input`) and game thread (`on_update`, `on_entity_spawn`,
  `on_entity_destroy`). Entity/input events are queued by the hooks and delivered later on those threads.
- A callback that errors is disabled (logged once, shown in the Scripts tab); load errors don't stop other scripts.
- `nier.log(...)`/`print`, `nier.get_player()` (snapshot table, incl. `action_state`/`action_substate`: 0/1 idle, 2 moving, 3 running, 16/20 light/heavy attack, 18 evade, 59 ladder (substate 0 grab, 3 hang, 4 climb, 5..8 get on at top, 10 last step off), 66 hacking (minigame; same handler +0x4BBFF0 for every character);
  stats `character`/`model_id`/`hp`/`hp_max`/`level`/`max_level`/`exp`/`money`, `weapon_set` + `weapons[set].light/heavy` item ids, `pod` + `pod_programs.A/B/C`), `nier.player.set_hp/set_money/set_pod_program/set_weapon/set_invincible(seconds)/set_flashlight/set_costume(id[, animate])/swap()` (game thread; swap = the game's Pl0000.changePlayer called on the partner = the Pl0000 with control_type 1, `partner()` any thread; costume = PlayerSetCostume anchor +0x475FB0, the menu's setter, which also stores it per character for later spawns; field Pl0000+0x170C4 reapplied to the meshes every frame by +0x51BA40; get_player has `costume`; a weapon shows up at the next pause: calling the PlayerCreateWeapons anchor directly crashed the game), `nier.player.set_god_mode/god_mode` (any thread; same switch as the Player tab, kept by an on_update tick; get_player also has `flashlight`/`invincible`/`god_mode`), `nier.player.get_target()` (locked-on Entity; get_player has `lock_on`/`target`), `nier.on_damage(fn(victim, attacker|nil, amount, hp))` (src/core/DamageHooks: mid hooks EnemyDamage/PlayerDamage/PlayerDamageDirect/PlayerDamageBerserk; the game applies damage on WORKER threads, so events are queued and delivered on the game thread; attacker = hit info +0x68 for enemies, Pl0000+0x103A0 for player hits, nil for berserk drain / direct damage), `entity:set_hp` (any character; the player's real hp is Pl0000+0x10668, +0x858 is a per-frame copy), `entity:set_invincible(seconds)`/`invincible()` (Pl0000 timer +0x10364 written directly: the game's setEventMuteki only writes a fixed 300 frames; EmBase via the game's EmBase.setMutekiTimer, timer +0x5F28), `entity:set_position` (sdk::set_model_position: Pl0000 = the game's teleport Pl0000.setPosResetHap, others = experimental cModel write), `entity:get_meshes()` (src/sdk/Mesh: names + visibility), `entity:set_mesh_visible(name, on)` / `clear_mesh_visible([name])` / `mesh_override(name)` (src/core/MeshOverrides, any thread: inline hook on the PlayerMeshUpdate anchor +0x51BA40, which shows every mesh then hides by outfit every frame on WORKER threads; overrides written right after it, other entities once per game tick; dropped on destroy / script reload; validated live on 2B: Eyemask, Armor_Head + Hair/facial_normal off, Feather, Skirt), `entity:set_flying(on)` / `get_flight_unit()` (src/sdk/FlightUnit: the game's start/endPhaseEventFlightUnit, any Pl0000; ship handle Pl0000+0x15B64; off also resets the shooting camera mode +0x16A58 the game leaves set; a flying Pl0000's set_position moves ship + pilot), `entity:get_motion()` / `get_motions()` (src/sdk/Motion: animation playing, any thread, read-only; Entity+0x50 motion unit ->
  NodePlay list, .mot name/frames read from memory), `entity:play_motion(motion[, blend])` (game thread; MotionPlay anchor +0x19FF20 with the game's usual arguments, number
  = 4 hex digits), `entity:get_action()` / `set_action(action[, sub, a3, a4])` (Behavior vtable slot 0x90 = setAction, called virtually; the
  BehaviorSetAction anchor proves the slot; fields +0x670..+0x67C), `entity:get_bones()` / `get_bone_position(id)` / `get_bone(id)` (src/sdk/Skeleton: any thread, read-only; bone ids = the game's
  0x000..0xFFF ids through its 3-level map at cModel+0x558, bones 0xB0 each at cModel+0x560, no names in the exe), `nier.get_player_entity()`, `nier.get_entities([class])`, `nier.spawn(name, model, x, y, z[, model2])` (EXPERIMENTAL, game thread; src/sdk/Spawn, layout FROM AutomataMP; params +0x08 = visual model, +0x0C = behavior; 2B behavior + Commander mesh crashed),
  `nier.set_model_override(behavior, visual)` / `clear_model_overrides()` / `is_model_loaded(model)` (EXPERIMENTAL model swap, any thread:
  the EntitySpawn hook rewrites params +0x08 for that behavior, only once the visual's files are ready (ModelRequest/ModelIsReady
  anchors; the framework holds a reference, and each swapped entity holds its own until destroyed: the game holds none on a visual it did not ask for); applies at the next spawn. The visual's paired variant is loaded too, like the game does (ModelVariantTable {model, variant} while ModelVariantState != 0: 0x10100 -> 0x1010D; A2 crashed at +0x19378E without it); `extra` (3rd arg) = more models. Files the behavior looks up by its own name ("pl0000expinfo.csv"
  = level/max-HP table, missing -> max HP 0 -> dying screen) come from the behavior's own models when they have them (only the look changes: the Bunker NPC look gave 2B the NPC's max HP), otherwise are retried under the visual's prefix by the ResourceIndex hook
  (+0x26B2C0, name -> index of a loaded dat; prefix from ModelName +0x84AD70); a file the visual lacks entirely (Commander/Anemone have no ExpInfo.csv) is served by the ResourceData/ResourceSize hooks (+0x26ADD0/+0x26B150) from the behavior's own models (ModelEntry +0x19BDC0, +0x38 = the .dat; 2B's 0x1000D pl000d.dat holds pl0000ExpInfo/BaseInfo.csv). Validated 2B -> 9S, A2, Anemone 0x11030, Commander 0x11020; [Debug] LogSpawns also logs every file a swapped entity looks up during its spawn and later (sdk::spawn::trace_lookup). Cloth pieces are NOT looked up there: the character's code loads only its own count by name suffix (+0x26AFB0; A2's 3rd piece at +0x429002), extra pieces of the look stay stiff),
  `nier.get_entity(handle)`, `nier.is_game_thread()`, `nier.time()`,
  `nier.data_dir()` (absolute path of `nierframework/`; scripts must use it for files, the working dir is not the game folder),
  `nier.config.load(name, defaults)/save(name, table)/path(name)` (src/api/lua/ConfigBindings: `nierframework/<name>.cfg`,
  key=value, nested tables as dotted keys; load only fills keys present in the table, typed like their default).
- `nier.inventory.list/count/add/name/weapons/pod_programs/chips` (src/sdk/Inventory: 456 slots {id, flags, count} through the InventorySlot anchor;
  weapons (+0x1804, 80 x 0x14), Pod programs (+0x1E48, 32 x 8), chips (+0x1F54, 300 x 0x30) in the save block of the SaveData anchor;
  add also gives weapons / programs / chips (live; no chip with 200 held);
  add = the game's MiscState.addItem, whose stub ignores `this` (checked at runtime), game thread) and `nier.text(key)`
  (src/sdk/GameText: TextHash + TextLookup(TextManager, hash, table 0..0x25); item names via the game's ItemTextHash /
  ItemTextTable, every category: items, weapons, chips, Pod programs = items 2001..2024). get_player also has
  `weapons[set].light_name/heavy_name`, `pod_program_names`, `pod_levels` (PodLevels anchor, 1..4) and `pod_skin`/`pod_skin_name`
  (PodSkins anchor: one skin per character shared by its 3 Pods, item id = value + 950, -1 = default). Texts are read from memory, never from asset files.
- Framework code calls a game function by name with `sdk::script::call_by_name` / `call_int` (catalog; checks thread,
  class, args; SEH). Lua bindings share `api/lua/LuaUtil.hpp` (require_game_thread, require_finite, vec3_table).
- `nier.pod` (src/sdk/Pod, src/core/PodHooks): `get([pod])` (A/B/C, nil = active: entity, position, firing), `get_entity`,
  `set_control(on)` (game thread: the game's Pod move mode, player steers the Pod with the movement keys, character hidden;
  off = endPodMoveMode + Behavior.onTrans, which shows it again), `control()`,
  `set_position(x,y,z)`/`clear_position()` (written right after the PodMove anchor, no jitter), `status()`.
- `nier.player.hold(button[, down])` / `release_all` / `held` (virtual buttons light/heavy/jump/evade/pod_fire/pod_program:
  held bit every frame, first frame also the pressed bit + press-buffer slot controller+0x770+i*4, which actions read)
  `buttons()` (what the player really holds, read before blocking: remap while blocked),
  `block_buttons(on)` / `buttons_blocked()` (erase the player's real buttons after ControllerUpdate) and
  `block_movement(on)` / `movement_blocked()` (erase the movement input, controller+0x794; AI setRunTarget still works).
  Do NOT use Pl0000.setInputIgnore with virtual buttons: the game erases held bits after our hook while it is active.
  Cleared on script reload.
- `nier.keys.<NAME>` (+ `name(vk)`), `nier.input.key_down(key)` / `nier.input.msg.<NAME>`, `nier.gamepad.<BUTTON>` (Xbox + PlayStation names) / `get([index])` / `down(button|{combo})` / `buttons()` / `name(b)`, `nier.is_menu_open()` (src/api/lua/InputBindings, any thread). RULE: scripts never write key codes / message numbers / bit values: every such value gets a name (src/core/Keys.hpp, Gamepad.hpp; nierfw-tests checks them against Windows.h / Xinput.h). Gamepad:
  XInput read directly through the hook's trampoline (`core::input::read_gamepad`, never blocked; an empty slot is
  re-probed at most once a second), normalized in src/core/Gamepad.hpp (SDK deadzones, unit-tested). `on_input` only
  sees keyboard/mouse window messages, so pad support = poll this. Real user: Free Flight (left stick, RT/LT, combos).
- `nier.camera.get/set_offset/clear_offset/set_focus/clear_focus/set_subject/clear_subject/get_subject/status` (any thread; subject = entity the game camera follows instead of the player: cCameraGame+0xD0 {handle, Entity+0x48, Entity+0x60}, the field the game switches for playable Pascal, written before each update by CameraHook and the game's own subject given back on clear / destroy / loading; focus = world point the camera orbits instead of the character, game rotation/distance kept;
  offsets are per script and combined in CameraBindings (scales multiply, shoulder/height/pitch/yaw add; table form set_offset{distance, shoulder, height, pitch, yaw, shift_target}, pitch = vertical degrees around the target, result kept within +-85; yaw = horizontal orbit degrees, + = camera moves right, validated live), focus belongs to the last script that set it): offset applied by the CameraUpdate hook
  (src/core/CameraHook) to the renderer pair +140/+150 after the game's update; the game's values are
  restored before the next update (it feeds +F0 back). Paused outside mode 0 / while loading / without player. The Camera
  tab experiment overrides it. Real user: the Camera Tweaks mod (`mods/NierAutomata-CameraTweaks`, own repo).
- `nier.enums.action/ladder/camera_mode/flag` + `nier.enums.name(kind, value)` (src/api/lua/EnumBindings, values in src/sdk/Enums.hpp:
  ONLY values seen in game; the C header repeats them as NIERFW_ACTION_* / NIERFW_LADDER_* / NIERFW_CAMERA_MODE_* and nierfw-tests
  checks both agree). get_player has `action_name`; nier.game.flag/set_flag also take a nier.enums.flag entry.
- `nier.game.location()` -> id, name / `location_name(id)` (CurrentLocation anchor +0x1494A04 = the id the loading screen
  names, several ids per area; name = LocationNameHash(id, 0, 0) looked up in the UI texts). UI texts = MCD message sets
  (src/sdk/UiText: UiTextResource anchor finds a set by name, MCD at resource+0x10, format in UiText.hpp; 2025/2025
  "core" messages decoded live). `nier.text(key)` searches the text tables, then the "core" UI set. `nier.game.is_loading/is_paused/get_speed/set_speed (aliases get/set_character_speed)/flag/flags/set_flag/known` (src/sdk/GameState): LoadingFlag anchor (0 while loading),
  PauseState anchor (bit 0x20 = pause menu open, incl. auto-pause on focus loss), SpeedManager anchor (category 0 of 4
  cascading speed categories; observed: character speed, player and enemies, not camera/world; set_speed game thread only, 0.05..4.0) and the
  game's flag words STA/STP/GAME/DISP (GameFlags anchor; bit n = word n>>5, mask 0x80000000>>(n&31), exactly what
  the `MiscState.<GROUP>_CK/_ON/_OFF` script functions do). Observed: STP 176 = loading, GAME 24 = talking.
- Script functions (src/sdk/ScriptCatalog, ScriptSignature): every node of the game's script-function list is a
  `hap::detail::PuidClassCall2<Owner, MemberFn>` whose RTTI name encodes the C++ signature; names come from
  CRC-matching "Class.function" strings in .rdata (869/869 on build 0x6AC89519). `nier.script.list/get`, the
  Functions tab, and `e:call(name, ...)` (generic SEH-guarded call, int/float/bool/enum and `const Hw::cVec4&` = Lua table {x, y, z[, w]}, <= 4 args, entity-owned
  classes only; hap::/app:: "system" owners need objects we can't locate yet).
- `Entity` usertype holds only a handle and re-resolves on every call (destroyed -> nil). Game-thread-only
  methods (`get_hp`, `get_hp_max`, `call`, `set_position`) raise a Lua error elsewhere.
- `imgui.*` (text, text_colored, button, checkbox, slider_float, input_text, collapsing_header, same_line, separator)
  errors out outside `nier.on_draw_ui`. Each script's UI is wrapped in `PushID(script name)`.
- Libraries: base, package, coroutine, string, table, math, utf8, os, io (scripts are trusted like plugins).
- Example (full API reference in its header): `examples/lua/example.lua` (not deployed; loaded by the smoke test).
- Modder-facing reference: `docs/lua-api.html` (modules, threads, examples, use cases). Update it with every Lua API change.

## Memory pools (src/sdk/MemoryPools, src/core/MemoryPools)

- The game creates its fixed-size memory pools once at startup (MemoryPoolSetup anchor +0x86B970: 5 roots
  WORK/BUFFER/GPURW_BUFFER/FILE/TEXTURE, each = the sum of its pools, e.g. PL VRAM 200 MB in TEXTURE ROOT; names in r9,
  size in `mov edx, imm32`). Large texture/model mods overflow them (garbled loading error); Wolf's Limit Break patched the exe.
- `config.ini [Memory]`: `LimitBreak=1` (Wolf's sizes, read from its patched exe) and/or `<pool name>=<MB>`; only increases,
  rounded to 64 KB, each root grows by its pools' growth and must stay <= 4 GB (imm32). Rewritten from **DllMain**
  (dinput8.dll is a static import of the exe, so the game's code hasn't run yet): DllMain now runs config::load,
  addresses::register_all and memory_pools::apply_at_startup before spawning the init thread; the outcome is logged
  (`[Memory]`) once the log is open and shown in General > Diagnostics. `nierfw-analyze --pools` lists the pools and the preset's plan.

## Game thread (src/core/GameThread, EventBus)

- `GameUpdate` (mid hook) is the preferred tick if it fires >= 10/s on one thread; otherwise Present is
  used when entities spawn on the render thread. Decision + rates/thread ids are logged and shown in General.
- Game functions (script functions, writes) only run when `game_thread::is_game_thread()`; other threads
  use `game_thread::run_on_game_thread(fn)`.

## Tests

`powershell -ExecutionPolicy Bypass -File tools\run_all_tests.ps1` runs unit tests (`nierfw-tests`),
`nierfw-analyze --verify` against the installed exe and the smoke test (`tools/smoketest/run.ps1`:
UiSelfTest + ForcePresentTick + test scripts in `tools/smoketest/scripts`). Run it before every commit.

## Input (src/core/InputHooks)

- While the menu is open, every input read except our own sees nothing pressed: DirectInput
  `GetDeviceState`/`GetDeviceData` (hooked through `CreateDevice` from the dinput8 proxy), `XInputGetState`,
  `GetAsyncKeyState`, `GetKeyState`; window input messages are swallowed by the WndProc hook. "Our own" = caller in
  this module or inside an `input::AllowOwnReads` scope (ImGui Win32 backend), plus `input::raw_key_down` (Insert).
  Do NOT go back to "block only callers inside the exe": the Steam overlay hooks the same APIs and calls ours from
  its own module, so game reads arrive with the overlay as caller (input leaked in-game until 2026-12-02).
  The log names the caller module the first time each API is blocked.
- `EventBus::on_input` / `nier.on_input(fn(msg, wparam, lparam))` receive every keyboard/mouse window message.
- Debug options (config.ini `[Debug]`): `UiSelfTest`, `ForcePresentTick`, `MenuOpenOnStart` (used by the smoke test),
  `DeveloperMode` (shows the developer tabs Entities/Camera/Anchors/Hooks; also a checkbox under General > Diagnostics).

## Native plugins (include/nierframework/API.h, src/api/plugin)

- DLLs in `nierframework/plugins/` are loaded (sorted) on the init thread after anchors/hooks. Required
  export `nierfw_plugin_initialize(const NierFWPluginInitParam*)`; optional `nierfw_plugin_required_version`.
- `NierFWFunctions` (C ABI, grows only at the end; check `size`): log, on_frame/on_draw_ui/on_update/
  on_entity_spawn/on_entity_destroy (+remove_callback), is_game_thread, is_menu_open, entity queries by handle,
  get_anchor(name), shared ImGui context/allocators; 1.1 adds get_player_info / player_set_hp / player_set_money / player_set_pod_program / player_set_weapon; 1.2 adds player_set/get_god_mode, player_set_invincible, player_set/get_flashlight; 1.3 adds on_damage (queued, game thread), player_get_target, entity_set_hp; 1.4 adds virtual buttons / block_* (NIERFW_BUTTON_* = the game's bits), pod_get/set_position/clear_position/set_control/get_control, entity_set_position, entity_set/get_invincible; 1.5 adds inventory_count/inventory_add, item_get_name, get_text and NierFWPlayerInfo.pod_levels/pod_skin (the struct grows: check `size`); 1.6 adds set_model_override/clear_model_overrides/is_model_loaded (plugin rules are kept apart from Lua's: a script reload clears only Lua's, sdk::spawn::Owner), spawn, script_function(name) (native address from the script catalog) and entity_get_behavior (raw object). API version 1.6.
- Plugin callbacks run SEH-guarded: a crashing callback is removed and logged. A crashing/failed init marks
  the plugin failed (shown in the Plugins tab).
- Example: `examples/example_plugin` (deployed to the game's plugins folder by `nierfw-deploy`).
- Plugins of mods under development: a `mods/<mod>/CMakeLists.txt` is added to the build (root CMakeLists) and lists its DLL
  targets with `set_property(GLOBAL APPEND PROPERTY NIERFW_MOD_PLUGINS <target>)`; `nierfw-deploy` copies them to `plugins/`.
  Real user: `mods/NierAutomata-ModelSwap` (real-time look swap: clone + Pl0000+0x10B64 cleared + setPlayerFromNPC + destroyBuddy).
  `tools/smoketest/crash_plugin` exists only for the smoke test.
