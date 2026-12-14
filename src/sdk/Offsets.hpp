// Field offsets of the engine classes, relative to the object (never absolute addresses).
// Ported from AutomataMP (https://github.com/praydog/AutomataMP), sdk/regenny/*.hpp.
// MIT License, Copyright (c) 2022 praydog. See THIRD_PARTY_NOTICES.md.
//
// Class hierarchy confirmed by RTTI on build 0x6AC89519:
//   Pl0000 / EmBase / NPC / BaAnimal : BehaviorAppBase : Behavior : cObj : cModel : cParts
//
// Validation status is tracked per field in sdk/Fields.cpp (and shown in the Entities tab).
#pragma once

#include <cstdint>

namespace nierfw::sdk::offsets {
// cModel (base of every behavior object)
namespace cModel {
// FROM AutomataMP (não validado na build atual): regenny/Model.hpp
inline constexpr uint32_t position = 0x50;   // Vector4f. Validated on 0x6AC89519: read + write (fly.lua)
inline constexpr uint32_t facing = 0x94;     // float, yaw (radians)
inline constexpr uint32_t tick_count = 0x9C; // float
// NierFramework reversing (build 0x6AC89519, 2026-12-03): skeleton, see sdk/Skeleton.hpp for the lookup code.
// +0x41CB40 passes model+0x550 (skeleton object: bones at +0x10, count at +0x18) to the skeleton update +0x193290.
// Live (A2): 144 bones, map and array on the heap.
inline constexpr uint32_t skeleton = 0x550;
inline constexpr uint32_t bone_map = 0x558;   // uint16_t* (3-level id -> index table)
inline constexpr uint32_t bones = 0x560;      // Bone* (= skeleton + 0x10)
inline constexpr uint32_t bone_count = 0x568; // int32 (= skeleton + 0x18)
// NierFramework reversing (build 0x6AC89519, 2026-12-04): meshes. The game finds a mesh by name with +0x1911A0
// (strcmp over [data+0xB8] entries of 0x50 bytes, name pointer at +0x20, count [data+0xC0]) and shows/hides it through
// [model+0x3A0] + index * 0x70 + 0x64 (int32, checked against [model+0x3A8]); +0x197D60(model+0x390, v) sets them all.
// PlParts.headArmorOn (+0x495D20) uses exactly this. Live (A2): 7 meshes Hair, Body, facial_normal, Cloth,
// facial_serious, DLC_Body, DLC_Cloth.
inline constexpr uint32_t mesh_data = 0x398;   // mesh data: +0xB8 entries, +0xC0 count
inline constexpr uint32_t mesh_states = 0x3A0; // array of MeshState
inline constexpr uint32_t mesh_count = 0x3A8;  // int32
} // namespace cModel

namespace MeshData {
inline constexpr uint32_t entries = 0xB8;   // array, stride entry_size
inline constexpr uint32_t count = 0xC0;     // int32
inline constexpr uint32_t entry_size = 0x50;
inline constexpr uint32_t entry_name = 0x20; // const char*
} // namespace MeshData

namespace MeshState {
inline constexpr uint32_t size = 0x70;
inline constexpr uint32_t visible = 0x64; // int32 (bool)
} // namespace MeshState

// One bone of cModel::bones. NierFramework reversing (build 0x6AC89519, 2026-12-03): stride from the lookup code
// (imul 0xB0); fields from the skeleton update +0x193290 (Euler +0x80 -> quaternion +0x50 via +0x264C70, then the
// world matrix) and live reads on A2 (world position next to cModel::position, parent of the first bone = model+0x10).
namespace Bone {
inline constexpr uint32_t size = 0xB0;
inline constexpr uint32_t world = 0x00;          // 4x4 float, rows x/y/z axis + position, world space
inline constexpr uint32_t world_position = 0x30; // Vector4f (row 3 of world)
inline constexpr uint32_t local_position = 0x40; // Vector4f, relative to the parent
inline constexpr uint32_t quaternion = 0x50;     // Vector4f, rebuilt from rotation every update
inline constexpr uint32_t scale = 0x60;          // Vector4f
inline constexpr uint32_t rotation = 0x80;       // Vector4f, local Euler angles (radians); the animation writes it
inline constexpr uint32_t flags = 0x98;          // uint16. TODO(reversing): meaning (tested against masks by +0x1933C4)
inline constexpr uint32_t parent = 0xA0;         // Bone* or the model root (model+0x10)
inline constexpr uint32_t index = 0xA8;          // int32, own index in the array
} // namespace Bone

namespace cObj {
// FROM AutomataMP (não validado na build atual): regenny/Obj.hpp
inline constexpr uint32_t obj_flags = 0x598;   // uint32
inline constexpr uint32_t model_index = 0x5B8; // uint32 (EModel). Live: A2 = 0x10100 (also with an alternative outfit);
                                               // Pl0000.changePlayer (+0x476320) tests 0x10200 / 0x10203 on it
// NierFramework reversing (2026-12-03): bit 0 = shown/active. Behavior.onTrans (+0x20E1B0) sets it, offTrans (+0x20E270)
// clears it. Live: cleared by Pl0000.startPodMoveMode (character invisible), onTrans made it visible again.
inline constexpr uint32_t flags_5c0 = 0x5C0;   // uint32
inline constexpr uint32_t entity = 0x610;      // Entity* back-pointer (self-checked at runtime)
} // namespace cObj

namespace Behavior {
// NierFramework reversing (build 0x6AC89519, 2026-12-03): Behavior::setAction (base +0x41AB90, the
// BehaviorSetAction anchor proves the slot) = vtable slot 0x90, void(int action, int sub, int a3, int a4); it stores the
// four ints here. Pl0000::action_state / action_substate are the same fields.
inline constexpr uint32_t set_action_slot = 0x90; // vtable byte offset
inline constexpr uint32_t action = 0x670;         // int32[4]: action, sub, a3, a4
} // namespace Behavior

namespace BehaviorAppBase {
// FROM AutomataMP (não validado na build atual): regenny/BehaviorAppBase.hpp
inline constexpr uint32_t health = 0x858;        // uint32. Validated on 0x6AC89519: Pl0000 getHp (vtable +0xF8 -> +0x4169F0) returns it
inline constexpr uint32_t anim_spd_rate = 0xC40; // float
// NierFramework reversing (build 0x6AC89519, 2026-12-02): Pl0000 setLevel (+0x436640) writes the level's max HP
// here and Pl0000 getHpMax (vtable +0xF0 -> +0x433A00) returns health_max + Pl0000::health_max_bonus.
inline constexpr uint32_t health_max = 0x85C;    // int32
} // namespace BehaviorAppBase

namespace Pl0000 {
// FROM AutomataMP (não validado na build atual): regenny/Pl0000.hpp + regenny/CharacterController.hpp
inline constexpr uint32_t controller = 0xCA0;                   // CharacterController (embedded)
// held_flags/pressed_flags validated on 0x6AC89519 (2026-12-03, live recording, one button at a time): bits 0x1 light
// attack, 0x2 heavy attack, 0x4 jump, 0x80 evade, 0x40 Pod fire, 0x10 Pod program. pressed_flags only has the bit on
// the frame it went down (lock-on 0x400 and 0x100 were seen pressed-only: TODO(reversing) confirm which buttons).
// Bits 0x8 and 0x20 exist (buffer slots 3 and 5) but were not seen in the recording.
// Rebuilt from the pad every frame by addresses::controller_update.
inline constexpr uint32_t held_flags = controller + 0x738;      // uint32
inline constexpr uint32_t pressed_flags = controller + 0x73C;   // uint32
// NierFramework reversing (2026-12-03, controller update +0x52A790): on a press of button bit i (0..7) the game sets
// pressed_flags bit i AND press_buffer[i] = buffer_frames (constant 20 written at the end of the update). Actions read
// the buffer, which is why setting held/pressed bits alone did nothing for attacks/jump/evade. The update zeroes
// held_flags .. controller+0x76F every frame before rebuilding them.
inline constexpr uint32_t press_buffer = controller + 0x770;    // int32[8]
inline constexpr uint32_t buffer_frames = controller + 0x790;   // int32 (20)
inline constexpr uint32_t buttons = controller + 0x770;         // uint32[8]
// Movement input. NierFramework reversing (2026-12-03): Pl0000.setInputIgnore makes the player update (+0x430D48) zero
// held_flags..controller+0x76F AND this qword (speed + the next float), AFTER the controller update: that is why it
// stops movement but also erases virtual held buttons. Zeroing it ourselves after the controller update stops movement.
inline constexpr uint32_t speed = controller + 0x794;           // float
inline constexpr uint32_t controller_facing = controller + 0x79C; // float
// NierFramework reversing (build 0x6AC89519, 2026-12-01): read by the getter +0x493AE0 (mov eax,[rcx+0x670])
// on the player; live: 0/1 idle, 2 moving, 3 running, 5 jump, 11 fall, 16 light attack, 18 evade,
// 20 heavy attack. Other values unmapped: TODO(reversing).
inline constexpr uint32_t action_state = 0x670;                 // uint32
inline constexpr uint32_t action_substate = 0x674;              // uint32 (phase inside the state; getter +0x493AF0)
// NierFramework reversing (build 0x6AC89519, 2026-12-02), from Pl0000 setLevel (+0x436640, vtable slot 0x340):
// `if (level > [this+max_level]) fail; ...; [this+level] = level`. Live with A2 at level 99: 99 / 99.
inline constexpr uint32_t level = 0x14BC;                       // int32
inline constexpr uint32_t max_level = 0x2B6C;                   // int32
// Added to BehaviorAppBase::health_max by Pl0000 getHpMax (+0x433A00). Live: 0. TODO(reversing): what raises it (chips?)
inline constexpr uint32_t health_max_bonus = 0x16948;           // int32
inline constexpr uint32_t weapon_index = 0x107D8;               // uint32. Live: follows weapon_set (0/1)
// NierFramework reversing (build 0x6AC89519, 2026-12-02): active weapon set, 0 = set 1, 1 = set 2. Read by the
// weapon code (+0x4AB62B `cmp [rbx+0x107DC], 1`) to index the PlayerWeapons anchor. Live: 0 -> 1 on set switch.
inline constexpr uint32_t weapon_set = 0x107DC;                 // int32
// Active Pod: 0 = Pod A, 1 = Pod B, 2 = Pod C. Validated live on 0x6AC89519 (2026-12-02): A = 0 and C = 2 seen
// while switching; B = 1 by the order of the PlayerPodPrograms array (not seen live yet).
inline constexpr uint32_t pod_index = 0x10820;                  // uint32
// NierFramework reversing (2026-12-03): entity handles of Pod A, B, C (behavior class BehaviorFunnel). Live: three
// valid handles, the one at pod_index is the Pod on screen.
inline constexpr uint32_t pod_handles = 0x10810;                // uint32[3]
// NierFramework reversing (2026-12-03): 1 while the game's "Pod move mode" is on. Pl0000.startPodMoveMode (+0x4F9120)
// requests action 0xC5 and sets it, endPodMoveMode (+0x4891E0) clears it. Live: the player then steers the Pod (WASD,
// fire works) and the character is hidden (cObj::flags_5c0 bit 0 cleared, not restored by endPodMoveMode).
inline constexpr uint32_t pod_move_mode = 0x16F08;              // int32
// NierFramework reversing (2026-12-02): +1 on every Pod switch (live: 4 -> 5 after one switch).
inline constexpr uint32_t pod_switch_count = 0x16CBC;           // int32
// NierFramework reversing (build 0x6AC89519, 2026-12-02): invincibility timer, float, in 60 Hz frames. The player
// update (+0x42C7BF) subtracts the frame time while it is > 0; Pl0000.setEventMuteki (+0x4ECB50) writes 300.0
// (5 s), the respawn code raises it to 60/30. Validated live: 3600.0 written -> no damage taken from enemies.
inline constexpr uint32_t invincible_timer = 0x10364;           // float
// NierFramework reversing (build 0x6AC89519, 2026-12-02): the player's REAL hp. The per-frame update copies it into
// BehaviorAppBase::health (+0x42A516, while [+0x10664] <= 0) and the damage code subtracts from it (+0x434898,
// live: two hits of 10 and 8). Writing only BehaviorAppBase::health is undone on the next frame.
inline constexpr uint32_t health_real = 0x10668;                // int32
// NierFramework reversing (2026-12-02): entity handle of whoever hit the player last. The hit handler (+0x47AAC0)
// stores it from the hit message (+0x68, same layout as the enemies' hit info) BEFORE the damage is applied.
// Validated live: two different enemies, the handle changed to each one before its damage write.
inline constexpr uint32_t last_attacker = 0x103A0;              // uint32 entity handle
// Lock-on, validated live (2026-12-02, lock/unlock 5 times while recording): lock_on 1 = target locked, 0 = free;
// lock_state 0 none, 1 locking, 2 locked, 3 releasing (10 also exists in the code); target_handle = entity handle
// of the current/last target (kept after unlocking). State machine in the Pl0000 update (+0x51B212), which also
// resolves target_handle when it locks (+0x51B394).
inline constexpr uint32_t lock_on = 0x1AE4;                     // int32 (bool)
inline constexpr uint32_t lock_state = 0x16C80;                 // int32
inline constexpr uint32_t target_handle = 0x10A0C;              // uint32 entity handle (0xFFFFFFFF / stale when none)
inline constexpr uint32_t buddy_handle = 0x1647C;               // uint32 entity handle
// Who controls this character, uint32: 0 = the player, 1 = buddy (AI companion), 4 = NPC. Confirmed by code (2026-12-03):
// Pl0000.setPlayerFromNPC (+0x4F0DA0) writes 0, setBuddyFromNpc (+0x4E9F10) 1, setNpcFromBuddy (+0x4F0260) 4.
// AutomataMP named it run_speed_type (ERunSpeedType), which it is not.
inline constexpr uint32_t control_type = 0x16488;
inline constexpr uint32_t shorts_torn = 0x16CE4;                // bool. Live: 1 on A2 (meaning unclear: TODO(reversing))
// Confirmed by code (2026-12-02): Pl0000.setGoggleOff (+0x4EE2E0) writes 0 here. No "on" script function found.
inline constexpr uint32_t wearing_mask = 0x16CEC;               // bool
// Confirmed by code (2026-12-02): Pl0000.onFlashLight (+0x4A2CF0) only acts while this is <= 0, offFlashLight
// (+0x4A2240) only while > 0. Live: 0 with the light off.
inline constexpr uint32_t flashlight = 0x174B0;                 // int32 (> 0 = on)
// NierFramework reversing (build 0x6AC89519, 2026-12-04): outfit. The Pl0000 mesh update (+0x51BA40, every frame)
// shows all meshes then hides the ones of the other outfits by this value; the game's setter (PlayerSetCostume anchor)
// writes it. Live: A2 with the DLC outfit = 1, writing 0 switched to her normal outfit at once.
inline constexpr uint32_t costume = 0x170C4;                    // int32
// NierFramework reversing (build 0x6AC89519, 2026-12-04), read from the mesh update (+0x51BA40), see docs/models.md:
// 9S body-damage selector (0 normal mesh_pl0200, 1 es0200 broken leg, 2 es0201, 3 es0206 no right arm, 4 es0202 other
// left arm; looked at in game), expression (1 = serious face, from code only), A2's hair entity (handle) and the state
// that decides between it and the Hair mesh (15 = Hair mesh), from code only.
inline constexpr uint32_t damage_variant_9s = 0x177D8;          // int32 0..4
inline constexpr uint32_t expression = 0x170B8;                 // int32 (1 = serious)
inline constexpr uint32_t hair_entity = 0x17084;                // uint32 entity handle (A2)
inline constexpr uint32_t look_state = 0x170BC;                 // int32 (meaning unclear; 3, 14, 15 tested by the code)
// NierFramework reversing (2026-12-04), see sdk/FlightUnit.hpp: handle of the ship being ridden (live = the
// BehaviorFlightUnit entity) and the shooting camera mode written by setShootingCamQuater/Top/Side/Behind (1..4).
inline constexpr uint32_t flight_unit = 0x15B64;                // uint32 entity handle
inline constexpr uint32_t shooting_camera_mode = 0x16A58;       // int32, 0 on foot
} // namespace Pl0000

// BehaviorFunnel: the Pod. NierFramework reversing, build 0x6AC89519 (2026-12-03, live recording while holding fire).
namespace BehaviorFunnel {
inline constexpr uint32_t fire_state = 0x3BD0; // int32. Live: 2 idle, 4 while the fire button is held
inline constexpr uint32_t shot_active = 0x17E8; // int32. Live: 1 while a shot is going out, 0 between bursts
} // namespace BehaviorFunnel

// EmBase: base of every enemy class. NierFramework reversing, build 0x6AC89519 (2026-12-03, static).
namespace EmBase {
// float, 60 Hz frames, counts down. EmBase.setMutekiTimer(float) (+0x633BB0) writes it; the enemy update (+0x689004)
// subtracts the object's frame time while > 0; +0x6B8B59 skips hit processing while hp > 0 and it is > 0. The game
// itself gives 2..60 frames after some attacks (156 constant writes). Validated live 2026-12-03: 15 s on an Em0010,
// it counted down ~1 s per second and the enemy took no damage while hit.
inline constexpr uint32_t invincible_timer = 0x5F28;
} // namespace EmBase

// cCameraGame: global object (addresses::camera_game). NierFramework reversing, build 0x6AC89519
// (2026-12-01): static analysis of the update / input->angles methods + live memory recording.
namespace cCameraGame {
inline constexpr uint32_t position = 0xF0;         // Vector3f camera position. Live: |position - target| == distance
inline constexpr uint32_t target = 0x100;          // Vector3f look-at point (near the player). Live
inline constexpr uint32_t distance = 0x134;        // float actual camera->target distance (derived). Live
inline constexpr uint32_t position_copy1 = 0x140;  // Vector3f, tracks position. TODO(reversing): which copy the renderer uses
inline constexpr uint32_t target_copy1 = 0x150;    // Vector3f, tracks target
inline constexpr uint32_t position_copy2 = 0x310;  // Vector3f, identical to position_copy1 in recordings
inline constexpr uint32_t target_copy2 = 0x320;    // Vector3f, identical to target_copy1 in recordings
// Subject the camera follows (NierFramework reversing 2026-12-11): the game's setter +0x73F8A0(&cam+0xD0, Entity*)
// writes {uint32 handle @+0xD0, Entity+0x48 @+0xD8, Entity+0x60 @+0xE0}. The update (+0x721DF0 -> +0x7391F0) resolves
// the handle every frame (unless global +0x1029B30 & 0x4000 -> the player, or a timed override at +0x8444/+0x8448).
// Live: Pascal's playable state points it at Pascal; writing A2's handle made the camera follow A2.
inline constexpr uint32_t subject_handle = 0xD0;   // uint32 entity handle
inline constexpr uint32_t subject_behavior = 0xD8; // Entity+0x48 (behavior)
inline constexpr uint32_t subject_extra = 0xE0;    // Entity+0x60 (getter +0x385F10; the update reads the subject from it)
inline constexpr uint32_t mode = 0x390;            // int32 state switched on by the update (0 in exploration and combat)
inline constexpr uint32_t desired_distance = 0x3B0; // float, rewritten every frame (3.8 idle, 4.6-6.4 moving/combat). Live
inline constexpr uint32_t pitch = 0x3F0;           // float radians (~0 .. -1.29). Live
inline constexpr uint32_t yaw = 0x3F4;             // float radians, wrapped to [-pi, pi]. Live
inline constexpr uint32_t collision_push = 0x550;  // float desired - actual distance (walls). Live
} // namespace cCameraGame

// Player HUD controller: global object (addresses::pl_hud_ctrl). NierFramework reversing, build
// 0x6AC89519 (2026-12-01). +0x964C40 zeroes +0x150 every frame, then ORs bits computed from the player's
// action state (Pl0000 vfunc +0x350 gate, action-state switch, CharacterController checks).
namespace PlHudCtrl {
inline constexpr uint32_t flags = 0x150;    // uint16 HUD flags (meaning of the low bits unknown: TODO(reversing))
inline constexpr uint32_t flags_hi = 0x152; // uint16; bit 0 = player is NOT in one of the 30 "neutral" action
                                            // states of +0x964C40's jump table. Live: set even while walking /
                                            // running, so it is NOT a combat flag (use Pl0000::action_state).
} // namespace PlHudCtrl

// Pause state bits (addresses::pause_state). NierFramework reversing, build 0x6AC89519 (2026-12-02).
namespace PauseState {
inline constexpr uint32_t menu_open = 0x20; // pause menu open (incl. auto-pause on focus loss). Validated live
inline constexpr uint32_t opening = 0x40;   // ~0.2 s pulse while the menu opens. Seen live; meaning not confirmed
} // namespace PauseState

// Speed manager (addresses::speed_manager). NierFramework reversing, build 0x6AC89519 (2026-12-02).
// Per-frame update +0x14BFF0, setter +0x14C240(mgr, category, rate), getter +0x14C260(mgr, category).
namespace SpeedManager {
inline constexpr uint32_t categories = 4;
inline constexpr uint32_t entry_stride = 0x10;
inline constexpr uint32_t requested = 0x68;  // float, category 0 entry: speed asked for (what the setter writes)
inline constexpr uint32_t latched = 0x70;    // float: copy of `requested` made by the per-frame update
inline constexpr uint32_t extra = 0x6C;      // float: non-cascading multiplier of this category only
inline constexpr uint32_t effective = 0x74;  // float: frame_time * prod(requested[0..i]) * extra[i] (what objects read)
inline constexpr uint32_t frame_time = 0xB0; // float: elapsed time this frame in 60 Hz frames (clamped 1.0..2.0)
} // namespace SpeedManager

// Game flag words (addresses::game_flags = STA). NierFramework reversing, build 0x6AC89519 (2026-12-02),
// from the MiscState.*_CK/_ON/_OFF script functions. Bit n = word n>>5, mask 0x80000000 >> (n & 31).
namespace GameFlags {
inline constexpr uint32_t sta = 0x0;   // 4 words (next array starts at +0x10)
inline constexpr uint32_t stp = 0x10;  // 8 words
inline constexpr uint32_t game = 0x30; // 2 words
inline constexpr uint32_t disp = 0x38; // TODO(reversing): real size unknown, 2 words assumed
inline constexpr uint32_t sta_bits = 128;
inline constexpr uint32_t stp_bits = 256;
inline constexpr uint32_t game_bits = 64;
inline constexpr uint32_t disp_bits = 64;
} // namespace GameFlags
// Animation (sdk/Motion.hpp has the code evidence). NierFramework reversing (build 0x6AC89519, 2026-12-03).
namespace Entity {
inline constexpr uint32_t motion_unit = 0x50; // motion unit*, getter +0x745ED0
} // namespace Entity

namespace MotionUnit { // live (A2)
inline constexpr uint32_t entity = 0xD8;      // Entity* back-pointer (sanity check)
inline constexpr uint32_t first_node = 0x100; // first playing NodePlay, as a pointer to its list_link
inline constexpr uint32_t last_node = 0x108;
inline constexpr uint32_t node_count = 0x110; // int32
inline constexpr uint32_t root = 0x1A0;       // Animation::Motion::NodeParallel*
} // namespace MotionUnit

namespace NodePlay { // Animation::Motion::NodePlay
inline constexpr uint32_t list_link = 0xE0; // next link (first qword), live
inline constexpr uint32_t mot = 0x108;      // .mot data (vtable slot 0x18 checks its magic)
inline constexpr uint32_t speed = 0x15C;    // float (slot 0x58: negative -> starts at the end)
inline constexpr uint32_t time = 0x160;     // float seconds (getter slot 0x68)
inline constexpr uint32_t length = 0x174;   // float seconds (getter slot 0x78)
inline constexpr uint32_t loops = 0x17C;    // int32 (slot 0x70: loops * length + time)
} // namespace NodePlay

namespace MotData { // the game's loaded .mot data, live
inline constexpr uint32_t frame_count = 0x0A; // uint16
inline constexpr uint32_t name = 0x18;        // char[], e.g. "pl0000_0000"
inline constexpr uint32_t name_size = 20;     // zero padded up to +0x2C, where the header (+0x0C) says the records start
} // namespace MotData
} // namespace nierfw::sdk::offsets
