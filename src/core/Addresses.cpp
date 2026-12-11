// Anchor definitions.
//
// Primary strategies marked "FROM AutomataMP" reproduce exactly the lookups AutomataMP
// (https://github.com/praydog/AutomataMP, MIT, (c) 2022 praydog) performs; they were written for an
// older game build and are NOT validated against the current one until the boot log says OK.
// Fallbacks are mechanical variations of the same anchor (zero-terminated + every xref, relaxed
// pattern, decorated RTTI name); none of them introduces new game data.

#include "Addresses.hpp"

#include "ScriptFunctionTable.hpp"

namespace nierfw::addresses {
using core::AnchorKind;
using core::Strategy;

namespace {
constexpr const char* FROM_AMP = "FROM AutomataMP (não validado na build atual)";
}

void register_all(core::AnchorResolver& r) {
    // --- EntityList ------------------------------------------------------------------------------
    // FROM AutomataMP (não validado na build atual): sdk/EntityList.cpp get_entity_list_base()
    // "48 C1 E1 04 | 48 03 05 <disp32> | ..." -> disp32 at +7 is the global EntityList*.
    //
    // Fallback (NierFramework reversing, validated on build 0x6AC89519 with nierfw-analyze): the
    // EntityList initializer, a different function from the primary:
    //   cmp qword [EntityList], 0 / jnz / lea rdx, [..] / mov ecx, 0x40000 / call alloc / mov [EntityList], rax
    // The same function also stores the capacity 0x4000 at EntityList-0x10 (AutomataMP's size()).
    entity_list = &r.add("EntityList", AnchorKind::Global, FROM_AMP)
                       .via(Strategy::pattern("48 c1 e1 04 48 03 ? ? ? ? ? 8b 01 33 c2 a9 00 ff ff ff 75 0f 48 8b 41 08").rip(7))
                       .via(Strategy::pattern("48 83 3D ? ? ? ? 00 75 ? 48 8D 15 ? ? ? ? B9 00 00 04 00 E8 ? ? ? ? 48 89 05").rip(30));

    // --- Current player handle -------------------------------------------------------------------
    // FROM AutomataMP (não validado na build atual): sdk/EntityList.cpp get_possessed_entity()
    // xref to "core_AccelTime_Out", then the next "lea rdx, [rip+X]" within 10 instructions.
    current_player_handle = &r.add("CurrentPlayerHandle", AnchorKind::Global, FROM_AMP)
                                 .via(Strategy::string_ref("core_AccelTime_Out").add(4).disasm(10, "48 8D 15").rip(3))
                                 .via(Strategy::string_ref("core_AccelTime_Out", true).add(4).disasm(10, "48 8D 15").rip(3));

    // --- CameraGame ------------------------------------------------------------------------------
    // FROM AutomataMP (não validado na build atual): sdk/CameraGame.cpp CameraGame::get()
    // xref to "Step : %d / %d", then "lea rcx, [rip+X]" within 100 instructions.
    // Fallback: AutomataMP notes "there is a cCameraGame::`vftable'" -> global object with that vtable.
    camera_game = &r.add("CameraGame", AnchorKind::Global, FROM_AMP)
                       .via(Strategy::string_ref("Step : %d / %d").add(4).disasm(100, "48 8D 0D").rip(3))
                       .via(Strategy::rtti_object("class cCameraGame"))
                       .via(Strategy::string_ref("Step : %d / %d", true).add(4).disasm(100, "48 8D 0D").rip(3));

    // --- CameraGame update ------------------------------------------------------------------------
    // NierFramework reversing (build 0x6AC89519, static + live memory recording 2026-12-01):
    // cCameraGame vtable slot 2 = per-frame camera update (this in rcx, only argument used). It stores
    // [this+0x370] right after its first call and calls the input->angles method with rcx = this.
    // Fallback: the same function's prologue + that first store (unique in the exe).
    camera_update = &r.add("CameraUpdate", AnchorKind::Function, "NierFramework reversing (build 0x6AC89519)")
                         .via(Strategy::rtti_vtable("class cCameraGame").add(2 * sizeof(void*)).deref())
                         .via(Strategy::pattern("40 55 53 57 48 8D 6C 24 ? 48 81 EC F0 00 00 00 48 8B D9 E8 ? ? ? ? 48 89 83 70 03 00 00"));

    // --- Player HUD controller ---------------------------------------------------------------------
    // NierFramework reversing (build 0x6AC89519, 2026-12-01): global object whose +0x150 flags are
    // rebuilt every frame by +0x964C40 from the player's action state (combat-stance bit validated live,
    // see sdk/Offsets.hpp PlHudCtrl). CE RTTI: lib::StaticArray<UIPlHudManager::sUICtrl,8,8>.
    // Primary: a teardown function "xor edx,edx / lea rcx,[HUD] / call / lea rcx,[..] / call / mov qword [..],0".
    // Fallback: a different function "mov rbx,rcx / lea rcx,[HUD] / call / lea rcx,[..] / call / mov rcx,rbx / call".
    pl_hud_ctrl = &r.add("PlHudCtrl", AnchorKind::Global, "NierFramework reversing (build 0x6AC89519)")
                       .via(Strategy::pattern("33 D2 48 8D 0D ? ? ? ? E8 ? ? ? ? 48 8D 0D ? ? ? ? E8 ? ? ? ? 48 C7 05 ? ? ? ? 00 00 00 00").rip(5))
                       .via(Strategy::pattern("48 8B D9 48 8D 0D ? ? ? ? E8 ? ? ? ? 48 8D 0D ? ? ? ? E8 ? ? ? ? 48 8B CB E8").rip(6));

    // --- Game flag words (MiscState.STA_* / STP_* / GAME_* / DISP_*) ------------------------------
    // NierFramework reversing (build 0x6AC89519, 2026-12-02): the script functions MiscState.STA_CK/ON/OFF,
    // STP_*, GAME_* and DISP_* ignore `this` and test/set bit n (MSB-first: word n>>5, mask
    // 0x80000000 >> (n & 31)) of four global uint32 arrays: STA (this anchor), STP (+0x10), GAME (+0x30),
    // DISP (+0x38). Live recording: STP bit 176 = loading, GAME bit 24 = talking to an NPC.
    // Primary: the player HUD update (+0x964C40) "cmp [..], eax / jnz / test byte [STA], 0x20 / jnz / test rsi, rsi".
    // Fallback: 14 small CharacterController checks "sub rsp,28 / test dword [STP], 0x200000 / jnz /
    // test dword [STP+4], 0x20000000 / jnz" (all must agree), then STP - 0x10.
    game_flags = &r.add("GameFlags", AnchorKind::Global, "NierFramework reversing (build 0x6AC89519)")
                      .via(Strategy::pattern("75 ? F6 05 ? ? ? ? 20 75 ? 48 85 F6").rip(4).add(1))
                      .via(Strategy::pattern("48 83 EC 28 F7 05 ? ? ? ? 00 00 20 00 75 ? F7 05 ? ? ? ? 00 00 00 20 75").rip(6).add(4).add(-0x10));

    // --- Loading flag ------------------------------------------------------------------------------
    // FROM AutomataMP (não validado na build atual): shared/sdk/Game.cpp is_loading()
    // "sub rsp,28 / call / mov dword [flag], 1": 1 = not loading. Validated live on build 0x6AC89519
    // (2026-12-02): 0 during a fast-travel load, 1 in gameplay / menus / dialogue.
    // Fallbacks (NierFramework reversing): the only other direct accesses of the flag:
    //   "sub rsp,78 / cmp dword [flag], 0 / jz" (reader) and "int3 / mov dword [flag], 0 / jmp" (load start).
    loading_flag = &r.add("LoadingFlag", AnchorKind::Global, FROM_AMP)
                        .via(Strategy::pattern("48 83 EC 28 E8 ? ? ? ? C7 05 ? ? ? ? 01 00 00 00").rip(11).add(4))
                        .via(Strategy::pattern("48 83 EC 78 83 3D ? ? ? ? 00 0F 84").rip(6).add(1))
                        .via(Strategy::pattern("CC C7 05 ? ? ? ? 00 00 00 00 E9 ? ? ? ? CC").rip(3).add(4));

    // --- Pause state ---------------------------------------------------------------------------------
    // NierFramework reversing (build 0x6AC89519, 2026-12-02): uint32 bitfield; bit 0x20 = pause menu open
    // (also when the game auto-pauses on focus loss), 0x40 = pulses for ~0.2 s while the menu opens.
    // Found by memory snapshots paused vs gameplay, validated live (open/close x2, alt-tab).
    // Primary: reader "mov eax,[G] / mov ecx,eax / shr ecx,6 / and ecx,1 / jnz" (+0x7F7DA0).
    // Fallbacks: the two places that close the menu, "and dword [G], 0xFFFFFF9F" (clears 0x20|0x40).
    pause_state = &r.add("PauseState", AnchorKind::Global, "NierFramework reversing (build 0x6AC89519)")
                       .via(Strategy::pattern("8B 05 ? ? ? ? 8B C8 C1 E9 06 83 E1 01 75").rip(2))
                       .via(Strategy::pattern("48 83 EC 28 83 25 ? ? ? ? 9F").rip(6).add(1))
                       .via(Strategy::pattern("74 ? 83 25 ? ? ? ? 9F 81 25").rip(4).add(1));

    // --- Speed manager -------------------------------------------------------------------------------
    // NierFramework reversing (build 0x6AC89519, 2026-12-02): global object with 4 speed categories.
    // Every frame (+0x14BFF0, skipped while paused) it does running = frame_time(+0xB0); for each category
    // running *= requested; effective = running * extra. Objects with category >= 4 ignore the manager (1.0).
    // Observed live: category 0 changes the characters (player and enemies); camera/world did not change.
    // Writing category 0 to 0.3 / 2.0 was validated live (effective values of categories 0 and 3 followed).
    // Primary: the Overclock slow-motion code, "lea rcx,[M] / mov edx,1 / mulss xmm2,[rdi+5C]" (+0x8328AE).
    // Fallback: main loop "movss xmm0,[M+B0] / mulss xmm0,[1/60] / call frame_update" (+0x9D524E).
    speed_manager = &r.add("SpeedManager", AnchorKind::Global, "NierFramework reversing (build 0x6AC89519)")
                         .via(Strategy::pattern("48 8D 0D ? ? ? ? BA 01 00 00 00 F3 0F 59 57 5C").rip(3))
                         .via(Strategy::pattern("F3 0F 10 05 ? ? ? ? F3 0F 59 05 ? ? ? ? E8 ? ? ? ? 8B 05").rip(4).add(-0xB0));

    // --- Player money / experience ------------------------------------------------------------------
    // NierFramework reversing (build 0x6AC89519, 2026-12-02). Both are int32 globals.
    // Money: matched live (237260 G shown in game); registered by name in the save-variable table
    // (+0xB4E70: "lea r8,[money] / lea rdx,"money" / lea rcx,[table] / call register").
    // Experience: Pl0000::setLevel (vtable slot 0x340, +0x436640) stores the level's experience in it;
    // read by the level-up code ("core_level_up").
    // Shared fallback: two functions (+0x3829C9, +0x3AE458) copy both into an object, experience then money:
    // "mov eax,[exp] / mov [reg+D0],eax / mov eax,[money] / mov [reg+D4],eax".
    player_money = &r.add("PlayerMoney", AnchorKind::Global, "NierFramework reversing (build 0x6AC89519)")
                        .via(Strategy::string_ref("money", true).expect(-10, "4C 8D 05").rip(-7))
                        .via(Strategy::pattern("8B 05 ? ? ? ? 89 ? D0 00 00 00 8B 05 ? ? ? ? 89 ? D4 00 00 00").rip(14));
    player_exp = &r.add("PlayerExp", AnchorKind::Global, "NierFramework reversing (build 0x6AC89519)")
                      .via(Strategy::pattern("44 89 05 ? ? ? ? 8B 40 04 89 83 5C 08 00 00").rip(3))
                      .via(Strategy::pattern("8B 05 ? ? ? ? 89 ? D0 00 00 00 8B 05 ? ? ? ? 89 ? D4 00 00 00").rip(2))
                      .via(Strategy::pattern("A9 FF FC FF FF 75 08 8B 97 ? ? ? ? EB 06 8B 15").rip(17));

    // --- Equipped weapons ---------------------------------------------------------------------------
    // NierFramework reversing (build 0x6AC89519, 2026-12-02): int32 weapons[2 sets][light, heavy], item ids
    // (-1 = empty). Live: changing weapons in the menu changed exactly these 4 values; the player's
    // weapon code (+0x4AB62B) picks set 1/2 with `cmp [pl+0x107DC], 1` (offsets::Pl0000::weapon_set).
    // Primary: the reset function (+0x9C3B30) writing the default set "mov dword [W], 0x42E / mov dword [W+4], 0x4EC"
    // (C7 05 disp32 imm32: RIP base is after the imm32, hence rip(2) + 4).
    // Fallbacks: that weapon code ("cmp [rbx+X],1 / lea rax,[W] / jnz / lea rax,[W+8]") and a third user (+0x8E2CA9).
    player_weapons = &r.add("PlayerWeapons", AnchorKind::Global, "NierFramework reversing (build 0x6AC89519)")
                          .via(Strategy::pattern("C7 05 ? ? ? ? 2E 04 00 00 C7 05 ? ? ? ? EC 04 00 00").rip(2).add(4))
                          .via(Strategy::pattern("83 BB ? ? ? ? 01 48 8D 05 ? ? ? ? 75 07 48 8D 05").rip(10))
                          .via(Strategy::pattern("4C 8D 3D ? ? ? ? 48 8B FB 48 8B F3 83 FB 01").rip(3));

    // --- Create player weapons ----------------------------------------------------------------------
    // NierFramework reversing (build 0x6AC89519, 2026-12-02): void CreateWeapons(Pl0000* this) (+0x485560) builds the
    // player's weapon entities ("NPCWeapon" / "NPCWeaponParent") from the PlayerWeapons table. Found with a hardware
    // read breakpoint on that table while unpausing: on menu close +0x940A20 compares the copy taken when the menu
    // opened (+0x13FD820) with the table and calls this when a weapon changed. Also called by the player init (+0x4290E0).
    // Primary: that compare loop + call. Fallback: the player init call ("mov [rdi+0x107D8], r15d / mov rcx, rdi / call").
    // Change the player's outfit: void(Pl0000*, int costume, int animate). Stores the choice in the per-character global
    // (2B +0x14946C4, 9S +0x14946C8, A2 +0x14946CC, by model id; the Pl0000 init +0x429729 reads it back on spawn), then
    // animate = 0: writes Pl0000+0x170C4 and runs the mesh update +0x51BA40; animate != 0: +0x480630 / +0x642300 and
    // setAction(0xAB). Its only caller is the menu (+0x8447EB, animate = 1).
    // Primary: its prologue. Fallback: the menu's call (animate = 1, then a global flag = 1), unique.
    player_set_costume = &r.add("PlayerSetCostume", AnchorKind::Function, "NierFramework reversing (build 0x6AC89519)")
                             .via(Strategy::pattern("40 53 48 83 EC 30 48 8B D9 8B 89 B8 05 00 00 81 F9 00 00 01 00 75 0C 89 15"))
                             .via(Strategy::pattern("8B D0 41 B8 01 00 00 00 48 8B CF E8 ? ? ? ? C7 05 ? ? ? ? 01 00 00 00 EB").rip(12));

    // NierFramework reversing (build 0x6AC89519, 2026-12-04, CE write breakpoints on 2B's Body / Eyemask states):
    // void(Pl0000*) +0x51BA40 rebuilds the player's mesh visibility EVERY frame, on worker threads: +0x197D60(model+0x390,
    // 1) shows every mesh, then it hides the ones the outfit (+0x170C4) does not use (2B branch on model 0x10000, the
    // others after +0x51C4F3). Hooked by core/MeshOverrides to apply scripts' per-mesh choices after the game's.
    // Primary: its prologue (incl. the 2B model compare). Fallback: PlayerSetCostume's tail jump (animate = 0 path).
    player_mesh_update = &r.add("PlayerMeshUpdate", AnchorKind::Function, "NierFramework reversing (build 0x6AC89519)")
                             .via(Strategy::pattern("40 57 48 83 EC 50 48 C7 44 24 30 FE FF FF FF 48 89 5C 24 68 48 89 74 24 70 "
                                                    "48 8B 05 ? ? ? ? 48 33 C4 48 89 44 24 48 48 8B D9 33 F6 81 B9 B8 05 00 00 00 00 01 00"))
                             .via(Strategy::pattern("48 8B CB 89 93 C4 70 01 00 48 83 C4 30 5B E9").rip(15));

    // NierFramework reversing (build 0x6AC89519, 2026-12-04): model files by model id (async, ref-counted). Every entry is
    // found by +0x19BDC0(id); request allocates one (id at +0x2C) and starts the .dat/.dtt load (+0x19BF10, file name
    // from +0x84AAC0 "%s\%s%04x%s"); is-loaded checks the resource state (+0x28 == 1, flag 0x04 at +0x98); release drops
    // the reference. Callers: +0x8511B0 (request + release over a model-id list), +0x84EB30 (ready over the same).
    // Used by the model swap (sdk/Spawn): the visual model must be loaded before a spawn uses it, or the game crashes
    // (live: 2B's spawn with A2's model, not loaded, crashed; 9S's, loaded for the partner, worked).
    // Primary: prologue + internal call. Fallback: the call in the list loops above (ready: its twin neighbour
    // +0x19BB90 "entry missing", 0x20 bytes after; the callers of both twins are identical).
    model_request = &r.add("ModelRequest", AnchorKind::Function, "NierFramework reversing (build 0x6AC89519)")
                        .via(Strategy::pattern("48 89 5C 24 08 57 48 83 EC 20 8B F9 E8 ? ? ? ? 48 8B D8 48 85 C0 0F 85 ? ? ? ? 48 8B 05"))
                        .via(Strategy::pattern("45 8B 44 C1 04 41 8B C8 E8 ? ? ? ? 85 C0 74").rip(9));
    model_release = &r.add("ModelRelease", AnchorKind::Function, "NierFramework reversing (build 0x6AC89519)")
                        .via(Strategy::pattern("48 89 5C 24 10 57 48 81 EC D0 00 00 00 48 8B 05 ? ? ? ? 48 33 C4 48 89 84 24 C0 00 00 00 "
                                               "8B D9 E8 ? ? ? ? 48 8B F8 48 85 C0 75 15"))
                        .via(Strategy::pattern("41 8B 54 C7 04 8B CA E8").rip(8));
    // Ready = +0x19BB70: entry lookup, then +0x19C2A0 (entry flags 0x10 and resource checks; returns the data). Not
    // +0x19BBB0, which tests file state 1 (read, not yet processed): live, A2's loaded pl0100.dat/.dtt are in state 8.
    model_is_loaded = &r.add("ModelIsReady", AnchorKind::Function, "NierFramework reversing (build 0x6AC89519)")
                          .via(Strategy::pattern("48 83 EC 28 E8 ? ? ? ? 48 85 C0 74 0C 48 8B C8 48 83 C4 28 E9 ? ? ? ? 48 83 C4 28 C3 CC "
                                                 "48 83 EC 28 E8 ? ? ? ? 33 C9 48 85 C0 0F 94 C1"))
                          .via(Strategy::pattern("CC 48 83 EC 28 E8 ? ? ? ? 33 C9 48 85 C0 0F 94 C1 8B C1 48 83 C4 28 C3").add(1 - 0x20));
    // Model variants: the game's model-list helpers (+0x84E900 / +0x84EAE0 / +0x84ECC0) map a model to its pair in a
    // table {model, variant} (0x10000 -> 0x1000D, 0x10100 -> 0x1010D, 0x10200 -> 0x1020D, 0x10101 -> 0x1010E, ...) when
    // a state int is != 0 (live: 1). A2's look crashed (material table, +0x19378E) without 0x1010D loaded; with only it,
    // it works. The three helpers share the code below (consensus). Fallbacks: the state's store at +0x82EC2D and the
    // helpers' second (lea) reference to the table.
    model_variant_state = &r.add("ModelVariantState", AnchorKind::Global, "NierFramework reversing (build 0x6AC89519)")
                              .via(Strategy::pattern("83 3D ? ? ? ? 00 74 3B 8B 05 ? ? ? ? 45 33 C0 83 F8 FF 74 2D").rip(2).add(1))
                              .via(Strategy::pattern("89 1D ? ? ? ? EB 0A C7 05 ? ? ? ? 01 00 00 00").rip(2));
    model_variant_table = &r.add("ModelVariantTable", AnchorKind::Global, "NierFramework reversing (build 0x6AC89519)")
                              .via(Strategy::pattern("83 3D ? ? ? ? 00 74 3B 8B 05 ? ? ? ? 45 33 C0 83 F8 FF 74 2D").rip(11))
                              .via(Strategy::pattern("41 8B C8 4C 8D 0D ? ? ? ? 3B C2 74 17").rip(6));

    // Model file prefix: +0x84AD70 looks the id's category (id & 0xFFFF0000) up in a 12-entry table and prints prefix + %04x
    // ("pl0100"). Fallback: the call in the expinfo.csv loader +0x40FDC0 (two identical sites, same target).
    model_name = &r.add("ModelName", AnchorKind::Function, "NierFramework reversing (build 0x6AC89519)")
                     .via(Strategy::pattern("48 89 5C 24 08 48 89 74 24 10 57 48 83 EC 20 49 63 F8 48 8D 05 ? ? ? ? 44 8B D7 45 33 C9 "
                                            "41 81 E2 00 00 FF FF"))
                     .via(Strategy::pattern("45 33 C9 48 8D 4C 24 30 45 8B C6 BA 00 01 00 00 E8").rip(17));
    // A file's data / size by name in a dat set (both go through ResourceIndex). A set = 2 dat pointers (.dat, .dtt),
    // the entity's at +0x5A0. The data getter's twin +0x26AE30 (other name compare) follows it: the primary spans both.
    // Fallbacks: the expinfo.csv loader +0x40FDC0 calls both on the entity's set.
    resource_data = &r.add("ResourceData", AnchorKind::Function, "NierFramework reversing (build 0x6AC89519)")
                        .via(Strategy::pattern("40 53 48 83 EC 20 48 8B 01 48 8B D9 48 85 C0 74 0F 80 3A 00 74 3C E8 ? ? ? ? 83 F8 FF 75 08 "
                                               "33 C0 48 83 C4 20 5B C3 8B C8 8B C0 48 C1 E8 1C 81 E1 FF FF FF 0F 48 8B 14 C3 3B 4A 04 "
                                               "73 E1 8B 42 08 48 03 C2 44 8B 04 88 45 85 C0 74 D2 4A 8D 04 02 48 83 C4 20 5B C3 CC CC CC CC "
                                               "CC CC CC CC 40 53 48 83 EC 20 48 8B 01 48 8B D9 48 85 C0 74 0F 80 3A 00 74 3C E8"))
                        .via(Strategy::pattern("49 8B D0 48 8D 8D A0 05 00 00 E8 ? ? ? ? 48 89 43 10").rip(11));
    resource_size = &r.add("ResourceSize", AnchorKind::Function, "NierFramework reversing (build 0x6AC89519)")
                        .via(Strategy::pattern("40 53 48 83 EC 20 48 83 39 00 48 8B D9 74 3E 80 3A 00 74 39 E8 ? ? ? ? 83 F8 FF 74 2F"))
                        .via(Strategy::pattern("48 8D 54 24 30 48 8D 8D A0 05 00 00 E8 ? ? ? ? 48 89 43 18").rip(13));
    // The model loader's entry by id (+0x19BDC0, locks the loader): +0x38 = the model's .dat once loaded ("DAT" header). Live:
    // 0x1000D's holds pl0000ExpInfo.csv / pl0000BaseInfo.csv (2B's level tables). First call of ModelRequest / ModelRelease.
    model_entry = &r.add("ModelEntry", AnchorKind::Function, "NierFramework reversing (build 0x6AC89519)")
                      .via(Strategy::pattern("48 89 5C 24 08 57 48 83 EC 20 8B F9 E8 ? ? ? ? 48 8B D8 48 85 C0 0F 85 ? ? ? ? 48 8B 05")
                               .rip(13))
                      .via(Strategy::pattern("48 81 EC D0 00 00 00 48 8B 05 ? ? ? ? 48 33 C4 48 89 84 24 C0 00 00 00 8B D9 E8 ? ? ? ? "
                                             "48 8B F8 48 85 C0 75 15")
                               .rip(28));
    // Index of a file in a loaded dat set by name (entity+0x5A0 = the entity's set): +0x26B2C0, -1 if missing. Every by-name
    // lookup goes through it: the data getter +0x26ADD0 and the size getter +0x26B150 (14 callers). Fallback: the call in
    // the size getter.
    resource_index = &r.add("ResourceIndex", AnchorKind::Function, "NierFramework reversing (build 0x6AC89519)")
                         .via(Strategy::pattern("48 89 5C 24 08 48 89 6C 24 10 48 89 74 24 18 48 89 7C 24 20 41 54 41 56 41 57 "
                                                "48 83 EC 20 4C 8B FA 4C 8B E1 33 F6"))
                         .via(Strategy::pattern("48 83 39 00 48 8B D9 74 3E 80 3A 00 74 39 E8").rip(15));

    // Global pointer to the save data block (live: +0x148C830, the same block the inventory slots start in at +4). The
    // game reaches weapons through it (MiscState.isAnyLvWeapon +0x38C880 -> +0x7F3170 scans [ptr]+0x1808, the level
    // of the 80 weapon entries) and MiscState.addItem passes it to the add-weapon function (+0x7CA1EC -> +0x7CC270).
    // Other globals point at the same block (+0xF5D0D0 for chips, +0xF5E688 for Pod programs; live, same value).
    // Primary: isAnyLvWeapon's `lea rcx, [ptr]; mov edx, 0x655`. Fallback: addItem's weapon case.
    save_data = &r.add("SaveData", AnchorKind::Global, "NierFramework reversing (build 0x6AC89519)")
                    .via(Strategy::pattern("48 8D 0D ? ? ? ? BA 55 06 00 00 E8").rip(3))
                    .via(Strategy::pattern("8B D3 48 8D 0D ? ? ? ? E8 ? ? ? ? 85 C0 0F 85 ? ? ? ? 33 C0 E9").rip(5));

    // Play a motion on an entity's motion unit (Entity+0x50): int(unit, const char* number, int a3, float a4, float a5,
    // uint32 flags, float a7, float a8). The number is the 4 hex digits after the model prefix ("0002" ->
    // pl0000_0002); +0x1A0EA0 normalizes it. 150 callers; profile of their arguments: a3 = 0 (133), a4 = 0.0 (82) or
    // 0.2 (35) (blend time, TODO(reversing): confirm), a5 = 1.0, flags 0x08000000 (81) or 0 (14), a7 = -1.0, a8 = 1.0.
    // Ba0011.setMotStart (+0x4EF9B0) and a BehaviorAppBase helper (+0x416B20) call it with those defaults.
    // Primary: its unique prologue. Fallback: the BehaviorAppBase-style call (2 sites, same target).
    motion_play = &r.add("MotionPlay", AnchorKind::Function, "NierFramework reversing (build 0x6AC89519)")
                      .via(Strategy::pattern("48 89 5C 24 08 48 89 74 24 10 57 48 83 EC 60 0F 29 74 24 50 41 8B D8 0F 28 F3 48 8B FA 48 8B F1 E8"))
                      .via(Strategy::pattern("F3 0F 11 44 24 30 48 8B CF C7 44 24 28 00 00 00 00 F3 0F 11 4C 24 20 E8").rip(24));

    // Behavior::setAction, base implementation (+0x41AB90): stores action/sub/a3/a4 at +0x670..+0x67C. It is vtable slot
    // 0x90 (AutomataMP calls it start_animation, slot 18); subclasses override it (BehaviorAppBase +0x416BF0 also copies
    // the previous action to +0x990, Pl0000 +0x433C70, EmBase +0x637970 add their own checks) and the game calls it
    // virtually (+0x416C57: `call [rax+0x90]` with all zeros = back to idle). The framework calls the object's own slot;
    // this anchor proves the slot index: the RTTI strategy must land on the same function as the byte pattern
    // (the same body without the int3 before it also ends BehaviorAppBase's override, hence the CC).
    behavior_set_action = &r.add("BehaviorSetAction", AnchorKind::Function, "NierFramework reversing (build 0x6AC89519)")
                              .via(Strategy::pattern("CC 8B 44 24 28 89 81 7C 06 00 00 89 91 70 06 00 00 44 89 81 74 06 00 00 44 89 89 78 06 00 00 C3").add(1))
                              .via(Strategy::rtti_vtable("class Behavior").add(0x90).deref());

    player_create_weapons = &r.add("PlayerCreateWeapons", AnchorKind::Function, "NierFramework reversing (build 0x6AC89519)")
                                 .via(Strategy::pattern("8B 04 0A 39 01 75 0B 48 83 C1 04 49 3B C8 7C F0 EB 1C 48 8B CE E8").rip(22))
                                 .via(Strategy::pattern("44 89 BF D8 07 01 00 48 8B CF E8").rip(11))
                                 .via(Strategy::string_ref("NPCWeaponParent", true).function_start());

    // --- Pod save data ----------------------------------------------------------------------------------
    // NierFramework reversing (build 0x6AC89519, 2026-12-03, CE data breakpoints + live checks). When the player spawns,
    // +0x484550 creates the 3 Pods: Pod i gets level = levels[i] (Pod +0x1B44; used as "level - 1" index into stat
    // tables, compared with 1..4; the table is also written by the smith's upgrade shop "shop_RC_Smith") and the model
    // of skins[character] (+0x7E83A0: skin 0..9 -> model 0x33010+, -1 = default 0x33000; character index 2 for A2
    // models 0x10100/0x10101). All Pods share the character's skin (seen live). +0x7F5780 ("is skin item equipped")
    // compares skins[character] with item id - 950: Grimoire Weiss 951 -> 1, Cardboard 952 -> 2, Retro Red 954 -> 4,
    // all seen live on A2. Level 1 seen live for Pods A and C (not upgraded).
    // Primary for both: the Pod spawn loop "lea r14, [levels] / mov edi, r12d / lea r15, [skins] / cmp edi, 2".
    // Fallbacks: the second Pod-level loop (+0x52C0D0) and the "is skin equipped" function.
    constexpr const char* POD_SPAWN = "4C 8D 35 ? ? ? ? 41 8B FC 4C 8D 3D ? ? ? ? 83 FF 02";
    pod_levels = &r.add("PodLevels", AnchorKind::Global, "NierFramework reversing (build 0x6AC89519)")
                     .via(Strategy::pattern(POD_SPAWN).rip(3))
                     .via(Strategy::pattern("44 8B F7 F3 0F 10 35 ? ? ? ? 4C 8D 3D").rip(14));
    pod_skins = &r.add("PodSkins", AnchorKind::Global, "NierFramework reversing (build 0x6AC89519)")
                    .via(Strategy::pattern(POD_SPAWN).rip(13))
                    .via(Strategy::pattern("83 FB 02 77 ? 33 C0 48 8D 15 ? ? ? ? 8D 8F 4A FC FF FF").rip(10));

    // --- Location ---------------------------------------------------------------------------------------
    // NierFramework reversing (build 0x6AC89519, 2026-12-03): the loading screen (+0x921DA0) shows the name of the place
    // being loaded: id = +0x7C4870() ("mov eax, [+0x1494A04]; ret", in the save block next to the Pod programs), then
    // hash = +0x86D150(id, 0, 0) (a 0..0xD2 switch over CORE_MAP_AREA_xxx and other keys). Live diff of the whole .data
    // while teleporting: Resistance Camp 160 -> Forest Castle 85 -> Resistance Camp 160.
    // Primary for both: the loading screen "call getter / mov r14d, eax / xor r8d, r8d / xor edx, edx / mov ecx, eax /
    // call name_hash" (the getter is followed to its global). Fallbacks: a reader "cmp eax, 0x400 / jz / mov ecx,
    // [location] / sub ecx, 0x8C" and the name function's own range check.
    constexpr const char* LOADING_LOCATION = "E8 ? ? ? ? 44 8B F0 45 33 C0 33 D2 8B C8 E8";
    current_location = &r.add("CurrentLocation", AnchorKind::Global, "NierFramework reversing (build 0x6AC89519)")
                           .via(Strategy::pattern(LOADING_LOCATION).rip(1).expect(0, "8B 05 ? ? ? ? C3").rip(2))
                           .via(Strategy::pattern("3D 00 04 00 00 74 ? 8B 0D ? ? ? ? 81 E9 8C 00 00 00").rip(9));
    location_name_hash = &r.add("LocationNameHash", AnchorKind::Function, "NierFramework reversing (build 0x6AC89519)")
                             .via(Strategy::pattern(LOADING_LOCATION).rip(16))
                             .via(Strategy::pattern("81 F9 D2 00 00 00 0F 87 ? ? ? ? 48 63 C1 4C 8D 0D").add(-0xF));

    // --- UI texts (MCD) ----------------------------------------------------------------------------------
    // NierFramework reversing (build 0x6AC89519, 2026-12-03): the UI message sets ("core", "hud", "loading"...; list at
    // +0x1774468, 0x24-byte entries {id, name}) are found by name with +0x125C10(?, name): hashes the name, walks a
    // global list of resources {.. +0x8 hash, +0x10 loaded MCD file}. Validated live: "core" -> the MCD holding
    // CORE_MAP_AREA_xxx (see sdk/UiText.hpp). A twin function (+0x124DE0) walks another list, so the body itself is not
    // unique. Primary: the tail of +0x126E90 (set by id) "xor edx, edx / jmp lookup / lea rdx, [rax+4] / jmp lookup".
    // Fallback: a widget caller "mov rcx, [rsi+0x490] / mov rax, [rcx] / call [rax+0x40] / mov rdx, rax / call lookup".
    ui_text_resource = &r.add("UiTextResource", AnchorKind::Function, "NierFramework reversing (build 0x6AC89519)")
                           .via(Strategy::pattern("33 D2 E9 ? ? ? ? 48 8D 50 04 E9").rip(3))
                           .via(Strategy::pattern("48 8B 8E 90 04 00 00 48 8B 01 FF 50 40 48 8B D0 E8").rip(17));

    // --- Memory pools ------------------------------------------------------------------------------------
    // NierFramework reversing (build 0x6AC89519, 2026-12-11, compared with Wolf's Limit Break's patched exe):
    // the startup function that creates the game's fixed-size memory pools, each with its name in r9
    // ("TEXTURE ROOT", "PL VRAM", ...) and its size in `mov edx, imm32` (see sdk/MemoryPools.hpp).
    // Runs once, before the first Present: core/MemoryPools resolves this anchor from DllMain.
    // Primary: the function referencing "TEXTURE ROOT". Fallback: the one referencing "PL VRAM" (every xref).
    memory_pool_setup = &r.add("MemoryPoolSetup", AnchorKind::Function, "NierFramework reversing (build 0x6AC89519)")
                            .via(Strategy::string_ref("TEXTURE ROOT").function_start())
                            .via(Strategy::string_ref("PL VRAM", true).function_start());

    // --- Inventory --------------------------------------------------------------------------------------
    // NierFramework reversing (build 0x6AC89519, 2026-12-03, static + live check against the item menu): the item
    // list is 456 slots {int32 id (-1 = empty), uint32 flags, int32 count}; the game reaches slot i through
    // +0x9CAAD0 (0..255 at +0x148C834, right after the money; 256..455 at +0x148D6D4). Validated live: ids 0..3 =
    // Small/Medium/Large/Full Recovery (98/76/99/1 as in the menu), 600..602 = Copper/Iron/Silver Ore.
    // Primary: the function's own range checks. Fallback: its call in the add-item function (+0x7CA0B0, the real body
    // of MiscState.addItem) "mov ecx, edi / call / test rax, rax / jz / cmp [rax], ebx".
    inventory_slot = &r.add("InventorySlot", AnchorKind::Function, "NierFramework reversing (build 0x6AC89519)")
                         .via(Strategy::pattern("81 F9 C7 01 00 00 77 ? 81 F9 00 01 00 00 7D"))
                         .via(Strategy::pattern("8B CF E8 ? ? ? ? 48 85 C0 74 04 39 18").rip(3));

    // --- Game text ---------------------------------------------------------------------------------------
    // NierFramework reversing (build 0x6AC89519, 2026-12-03): the game's UI texts are key -> UTF-16 string tables
    // ("CORE_ITEM_NAME_000" -> "Small Recovery"), already loaded in memory. Lookup = text_lookup(manager, hash, table)
    // with hash = text_hash(key) (CRC32 of the lowercased key, & 0x7FFFFFFF) and table = one of 0x26 text tables.
    // For items the game has helpers: item_text_hash(id) builds the right key for the item's category
    // ("CORE_ITEM_NAME_%03d", "CORE_WP_NAME_%04d"...), item_text_table(id) picks the table.
    // Primary for the four: an item-name call site (+0x88E57C) "mov ecx, r15d / call table / mov ecx, r15d /
    // mov ebx, eax / call hash / mov edx, eax / lea rcx, [manager] / mov r8d, ebx / call lookup". Fallback: the same
    // sequence with ecx = edi in three other functions (+0x908A88, +0x909091, +0x976032; all must agree).
    constexpr const char* ITEM_TEXT_SITE = "41 8B CF E8 ? ? ? ? 41 8B CF 8B D8 E8 ? ? ? ? 8B D0 48 8D 0D ? ? ? ? 44 8B C3 E8";
    constexpr const char* ITEM_TEXT_SITE_2 = "8B CF E8 ? ? ? ? 8B CF 8B D8 E8 ? ? ? ? 8B D0 48 8D 0D ? ? ? ? 44 8B C3 E8";
    item_text_table = &r.add("ItemTextTable", AnchorKind::Function, "NierFramework reversing (build 0x6AC89519)")
                          .via(Strategy::pattern(ITEM_TEXT_SITE).rip(4))
                          .via(Strategy::pattern(ITEM_TEXT_SITE_2).rip(3));
    item_text_hash = &r.add("ItemTextHash", AnchorKind::Function, "NierFramework reversing (build 0x6AC89519)")
                         .via(Strategy::pattern(ITEM_TEXT_SITE).rip(14))
                         .via(Strategy::pattern(ITEM_TEXT_SITE_2).rip(12));
    text_manager = &r.add("TextManager", AnchorKind::Global, "NierFramework reversing (build 0x6AC89519)")
                       .via(Strategy::pattern(ITEM_TEXT_SITE).rip(23))
                       .via(Strategy::pattern(ITEM_TEXT_SITE_2).rip(21));
    // Lookup fallback: its own body (table index <= 0x25, 0x58-byte tables).
    text_lookup = &r.add("TextLookup", AnchorKind::Function, "NierFramework reversing (build 0x6AC89519)")
                      .via(Strategy::pattern(ITEM_TEXT_SITE).rip(31))
                      .via(Strategy::pattern("4C 8B C9 41 83 F8 25 77 13 85 D2 74 0F 49 63 C0 48 6B C8 58"));
    // Key hash: strlen + tail jump to the hashing body. Fallback: the "id == -1 -> hash(\"CORE_SIGN_07\")" branch of
    // the item and weapon name-hash functions (+0x86E4C5, +0x86E265: both must agree).
    text_hash = &r.add("TextHash", AnchorKind::Function, "NierFramework reversing (build 0x6AC89519)")
                    .via(Strategy::pattern("48 C7 C2 FF FF FF FF 48 FF C2 80 3C 11 00 75 F7 E9"))
                    .via(Strategy::pattern("8B D9 83 F9 FF 75 1F 48 8D 0D ? ? ? ? E8").rip(15));

    // --- Damage (mid-hook sites) -----------------------------------------------------------------------
    // NierFramework reversing (build 0x6AC89519, 2026-12-02), hardware write breakpoints on the hp of an enemy / of
    // the player while taking hits. Both sites are the instruction that applies the damage; they run on the game's
    // worker threads.
    // Enemy: EmBase vtable slot 0x4C0 (+0x66D2F0, shared by every Em* class) does `sub [rdi+0x858], ebx` with
    // rdi = victim behavior, ebx = damage, rbp = hit info ([rbp+0x68] = attacker handle; live: Pod shot -> player).
    enemy_damage = &r.add("EnemyDamage", AnchorKind::Function, "NierFramework reversing (build 0x6AC89519)")
                       .via(Strategy::pattern("29 9F 58 08 00 00 8B 87 58 08 00 00 8B 8F F8 BC 02 00"))
                       .via(Strategy::rtti_vtable("class EmBase").add(0x4C0).deref().disasm(400, "29 9F 58 08 00 00"));
    // Player: Pl0000 vtable slot 0x4B8 (+0x434530) does `sub [rbx+0x10668], edi` (Pl0000::health_real),
    // rbx = victim behavior, edi = damage. Attacker: TODO(reversing).
    player_damage = &r.add("PlayerDamage", AnchorKind::Function, "NierFramework reversing (build 0x6AC89519)")
                        .via(Strategy::pattern("29 BB 68 06 01 00 8B 83 68 06 01 00 79 0A"))
                        .via(Strategy::rtti_vtable("class Pl0000").add(0x4B8).deref().disasm(400, "29 BB 68 06 01 00"));
    // Player, direct damage: void(Pl0000* this, int damage, int) (+0x4FE150, called from 3 places, not a hit) does the
    // same `sub [rbx+0x10668], edi`. Seen only in the code so far (no live hit recorded on it).
    // Fallback: its prologue (debug-flag tests on +0x1029B84 bits 14/15) then the same instruction.
    // Player, A2's berserk mode HP drain (per tick, live: -151 each time): `sub [rbx+0x10668], ecx` then the copy to
    // health. Fallback: the computation before it (getHp vcall, int -> float, scale).
    player_damage_berserk = &r.add("PlayerDamageBerserk", AnchorKind::Function, "NierFramework reversing (build 0x6AC89519)")
                                .via(Strategy::pattern("29 8B 68 06 01 00 E8 ? ? ? ? 8B 83 68 06 01 00 89 83 58 08 00 00"))
                                .via(Strategy::pattern("FF 90 F0 00 00 00 66 0F 6E C0 0F 5B C0 F3 0F 59 05 ? ? ? ? F3 0F 58 05").disasm(10, "29 8B 68 06 01 00"));
    player_damage_direct = &r.add("PlayerDamageDirect", AnchorKind::Function, "NierFramework reversing (build 0x6AC89519)")
                               .via(Strategy::pattern("29 BB 68 06 01 00 8B 83 68 06 01 00 79 0C"))
                               .via(Strategy::pattern("8B 05 ? ? ? ? 41 8B F0 8B FA 48 8B D9 0F BA E0 0E").disasm(40, "29 BB 68 06 01 00"));

    // --- Character controller update ------------------------------------------------------------------
    // NierFramework reversing (build 0x6AC89519, live CE write breakpoints 2026-12-03): rebuilds the button words of the
    // character controller embedded in Pl0000 (+0xCA0; held +0x738, pressed +0x73C) from the pad every frame. Live: held
    // bit 0x40 (Pod fire) forced from outside every frame made the Pod fire by itself.
    // Primary: its prologue, which zeroes the button words. Fallback: its call in the player update, followed by the call
    // that consumes the buttons and a `cmp [..], 5`.
    controller_update = &r.add("ControllerUpdate", AnchorKind::Function, "NierFramework reversing (build 0x6AC89519)")
                             .via(Strategy::pattern("48 89 5C 24 08 57 48 83 EC 60 33 C0 0F 29 74 24 50 48 89 81 38 07 00 00 33 FF"))
                             .via(Strategy::pattern("48 8B CB E8 ? ? ? ? 48 8B D6 48 8B CB E8 ? ? ? ? 83 3D ? ? ? ? 05").rip(4));

    // --- Pod movement ---------------------------------------------------------------------------------
    // NierFramework reversing (build 0x6AC89519, live CE write breakpoints 2026-12-03): void(BehaviorFunnel* pod), the
    // Pod's per-frame movement. Both writes of the Pod position (+0x50) seen live are inside it (`pos += velocity` via
    // the vector-add helper at +0x596F45 and +0x59731F; function bounds from .pdata). Its only caller (the Pod update)
    // then calls vtable slot 1 to rebuild the transform from the position.
    // Primary: its prologue. Fallback: the call site in the Pod update ("call / mov rax,[rbx] / call [rax+8]" ...).
    pod_move = &r.add("PodMove", AnchorKind::Function, "NierFramework reversing (build 0x6AC89519)")
                    .via(Strategy::pattern("40 55 53 56 48 8D AC 24 30 FD FF FF 48 81 EC D0 03 00 00 48 8B 05 ? ? ? ? 48 33 C4 48 89 85 10 02 00 00 48 8B D9 48 8D 91 80 0C 00 00"))
                    .via(Strategy::pattern("48 8B CB E8 ? ? ? ? 48 8B 03 48 8B CB FF 50 08 48 8B CB E8 ? ? ? ? 48 8B CB E8 ? ? ? ? 48 8B CB E8 ? ? ? ? F3 0F 10 83 28 18 00 00").rip(4));

    // --- Pod programs -------------------------------------------------------------------------------
    // NierFramework reversing (build 0x6AC89519, 2026-12-02): int32 programs[3] = program of Pod A, B, C.
    // Live: changing Pod C's program (Scanner -> Laser) changed only +8 (24 -> 1). The code that gives Pod B
    // ("own_podB" / "GET_POD_B") stores its program at +4, the one for Pod C ("own_podC") at +8.
    // Strategies: the three stores of the result of the program lookup, "call / mov [P+i*4], eax".
    player_pod_programs = &r.add("PlayerPodPrograms", AnchorKind::Global, "NierFramework reversing (build 0x6AC89519)")
                               .via(Strategy::pattern("E8 ? ? ? ? 89 05 ? ? ? ? C7 45 D8 02 00 00 00 C7 45 D0 01 00 00 00").rip(7))
                               .via(Strategy::pattern("48 8D 0D ? ? ? ? E8 ? ? ? ? 89 05 ? ? ? ? E9 DB 00 00 00").rip(14).add(-4))
                               .via(Strategy::pattern("48 8D 0D ? ? ? ? E8 ? ? ? ? 89 05 ? ? ? ? EB 66 E8").rip(14).add(-8));

    // --- Script function list --------------------------------------------------------------------
    // FROM AutomataMP (não validado na build atual): sdk/ScriptFunctions.cpp
    // xref to "EntityLayout.enableCreateEntity", then "mov rax, [rip+X]" within 10 instructions.
    script_functions = &r.add("ScriptFunctions", AnchorKind::Global, FROM_AMP)
                            .via(Strategy::string_ref("EntityLayout.enableCreateEntity").add(4).disasm(10, "48 8B 05").rip(3))
                            .via(Strategy::string_ref("EntityLayout.enableCreateEntity", true).add(4).disasm(10, "48 8B 05").rip(3));

    // --- Entity name assignment ------------------------------------------------------------------
    // FROM AutomataMP (não validado na build atual): sdk/Entity.cpp assignRoutine
    // xref to "buddy_pascal", first "jmp rel32" (E9) within 10 instructions -> jump target.
    // (AutomataMP starts decoding at the displacement field itself; reproduced as-is in the primary.)
    entity_assign_name = &r.add("Entity::AssignName", AnchorKind::Function, FROM_AMP)
                              .via(Strategy::string_ref("buddy_pascal").opcode(10, 0xE9).rip(1))
                              .via(Strategy::string_ref("buddy_pascal", true).add(4).opcode(10, 0xE9).rip(1));

    // --- Game update ------------------------------------------------------------------------------
    // FROM AutomataMP (não validado na build atual): src/mods/multiplayer/MidHooks.cpp get_on_update_function()
    // pattern in the middle of the function, then back to the CC padding before it.
    game_update = &r.add("GameUpdate", AnchorKind::Function, FROM_AMP)
                       .via(Strategy::pattern("? 89 ? e8 00 00 00 ? 89 ? f0 00 00 00 ? ? ? e8 ? ? ? ? ? ? ? ? ? 00 00").int3_function_start(0x100))
                       .via(Strategy::pattern("? 89 ? e8 00 00 00 ? 89 ? f0 00 00 00 ? ? ? e8 ? ? ? ? ? ? ? ? ? 00 00").function_start());

    // --- Entity spawn ------------------------------------------------------------------------------
    // FROM AutomataMP (não validado na build atual): sdk/EntityList.cpp get_spawn_entity_fn()
    // xref to "MapInstance", then "lea rcx, [rip+this]" within 30 instructions immediately followed by
    // "call spawn" (E8 at +7, rel32 at +8).
    // On build 0x6AC89519 the FIRST reference to "MapInstance" is no longer the spawn call site
    // (AutomataMP's exact lookup fails), so the primary tries every reference. The matching site
    // (+0x836588) was checked by hand: params {name="MapInstance", model=0x00090001} in rdx,
    // rcx = spawn `this`, call -> function that allocates the Entity and zeroes its +0x48 (behavior).
    //
    // Fallbacks (NierFramework reversing, build 0x6AC89519):
    //   spawn: bytes inside the spawn function itself (allocation of the 0x78-byte record)
    //     lea rcx,[rsi+0x90] / mov edx,0x78 / lea r9d,[rdx-0x76] / lea r8d,[rdx-0x58] / call
    //   this:  another caller, right after the unique string "HapGravityAreaActionDummy":
    //     lea rdx,[str] / lea rcx,[this] / call
    entity_spawn = &r.add("EntitySpawn", AnchorKind::Function, FROM_AMP)
                        .via(Strategy::string_ref("MapInstance", true).add(4).disasm(30, "48 8D 0D").expect(7, "E8").rip(8))
                        .via(Strategy::pattern("48 8D 8E 90 00 00 00 BA 78 00 00 00 44 8D 4A 8A 44 8D 42 A8 E8").function_start());
    entity_spawn_this = &r.add("EntitySpawnThis", AnchorKind::Global, FROM_AMP)
                             .via(Strategy::string_ref("MapInstance", true).add(4).disasm(30, "48 8D 0D").expect(7, "E8").rip(3))
                             .via(Strategy::string_ref("HapGravityAreaActionDummy", true).add(4).disasm(3, "48 8D 0D").rip(3));

    // --- Entity terminate --------------------------------------------------------------------------
    // FROM AutomataMP (não validado na build atual): src/mods/multiplayer/MidHooks.cpp get_entity_terminate_fn()
    // script function "Behavior.terminate" -> first "jnz rel32" within 0x100 instructions -> its target.
    // Runtime-only: the script-function table is filled by the game at startup.
    // Fallback (heuristic): first "jmp rel32" instead, in case the compiler laid the tail call out differently.
    // TODO(reversing): an independent fallback that doesn't depend on the script-function table.
    const auto terminate_script_fn = [](HMODULE) {
        std::vector<uintptr_t> out{};
        if (const auto fn = core::script_table::find("Behavior.terminate"); fn) {
            out.push_back(*fn);
        }
        return out;
    };
    entity_terminate = &r.add("EntityTerminate", AnchorKind::Function, FROM_AMP)
                            .via(Strategy::custom("script fn \"Behavior.terminate\"", terminate_script_fn, true).disasm(0x100, "0F 85").rip(2))
                            .via(Strategy::custom("script fn \"Behavior.terminate\"", terminate_script_fn, true).opcode(0x100, 0xE9).rip(1));

    // --- VTables ---------------------------------------------------------------------------------
    // FROM AutomataMP (não validado na build atual): class names used by sdk/Obj.hpp is<T>() checks.
    vtable_pl0000 = &r.resolve_by_rtti("vtable Pl0000", "class Pl0000", FROM_AMP);
    vtable_cobj = &r.resolve_by_rtti("vtable cObj", "class cObj", FROM_AMP);
    vtable_behavior_app_base = &r.resolve_by_rtti("vtable BehaviorAppBase", "class BehaviorAppBase", FROM_AMP);
    // FROM AutomataMP (não validado na build atual): comment in sdk/CameraGame.cpp.
    // Also proves the class name used by the CameraGame rtti_object fallback exists.
    vtable_camera_game = &r.resolve_by_rtti("vtable cCameraGame", "class cCameraGame", FROM_AMP);
    // FROM AutomataMP (não validado na build atual): class names checked by sdk/Obj.hpp / Behavior.hpp.
    vtable_em_base = &r.resolve_by_rtti("vtable EmBase", "class EmBase", FROM_AMP);
    vtable_npc = &r.resolve_by_rtti("vtable NPC", "class NPC", FROM_AMP);
    vtable_ba_animal = &r.resolve_by_rtti("vtable BaAnimal", "class BaAnimal", FROM_AMP);
}
} // namespace nierfw::addresses
