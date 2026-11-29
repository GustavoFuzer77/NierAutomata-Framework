// Anchor definitions.
//
// Primary strategies marked "FROM AutomataMP" reproduce exactly the lookups AutomataMP
// (https://github.com/praydog/AutomataMP, MIT, (c) 2022 praydog) performs; they were written for an
// older game build and are NOT validated against the current one until the boot log says OK.
// Fallbacks are mechanical variations of the same anchor (zero-terminated + every xref, relaxed
// pattern, decorated RTTI name); none of them introduces new game data.

#include "Addresses.hpp"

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

    // --- VTables ---------------------------------------------------------------------------------
    // FROM AutomataMP (não validado na build atual): class names used by sdk/Obj.hpp is<T>() checks.
    vtable_pl0000 = &r.resolve_by_rtti("vtable Pl0000", "class Pl0000", FROM_AMP);
    vtable_cobj = &r.resolve_by_rtti("vtable cObj", "class cObj", FROM_AMP);
    vtable_behavior_app_base = &r.resolve_by_rtti("vtable BehaviorAppBase", "class BehaviorAppBase", FROM_AMP);
    // FROM AutomataMP (não validado na build atual): comment in sdk/CameraGame.cpp.
    // Also proves the class name used by the CameraGame rtti_object fallback exists.
    vtable_camera_game = &r.resolve_by_rtti("vtable cCameraGame", "class cCameraGame", FROM_AMP);
}
} // namespace nierfw::addresses
