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
} // namespace cModel

namespace cObj {
// FROM AutomataMP (não validado na build atual): regenny/Obj.hpp
inline constexpr uint32_t obj_flags = 0x598;   // uint32
inline constexpr uint32_t model_index = 0x5B8; // uint32 (EModel)
inline constexpr uint32_t entity = 0x610;      // Entity* back-pointer (self-checked at runtime)
} // namespace cObj

namespace BehaviorAppBase {
// FROM AutomataMP (não validado na build atual): regenny/BehaviorAppBase.hpp
inline constexpr uint32_t health = 0x858;        // uint32
inline constexpr uint32_t anim_spd_rate = 0xC40; // float
} // namespace BehaviorAppBase

namespace Pl0000 {
// FROM AutomataMP (não validado na build atual): regenny/Pl0000.hpp + regenny/CharacterController.hpp
inline constexpr uint32_t controller = 0xCA0;                   // CharacterController (embedded)
inline constexpr uint32_t held_flags = controller + 0x738;      // uint32
inline constexpr uint32_t buttons = controller + 0x770;         // uint32[8]
inline constexpr uint32_t speed = controller + 0x794;           // float
inline constexpr uint32_t controller_facing = controller + 0x79C; // float
inline constexpr uint32_t weapon_index = 0x107D8;               // uint32
inline constexpr uint32_t pod_index = 0x10820;                  // uint32
inline constexpr uint32_t buddy_handle = 0x1647C;               // uint32 entity handle
inline constexpr uint32_t run_speed_type = 0x16488;             // uint32 (ERunSpeedType)
inline constexpr uint32_t shorts_torn = 0x16CE4;                // bool
inline constexpr uint32_t wearing_mask = 0x16CEC;               // bool
inline constexpr uint32_t flashlight = 0x174B0;                 // bool
} // namespace Pl0000
} // namespace nierfw::sdk::offsets
