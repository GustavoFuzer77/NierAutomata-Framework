// Animation playing on an entity (the game's Animation::Motion system), read-only.
//
// NierFramework reversing (build 0x6AC89519, 2026-12-03):
// - Entity+0x50 = the entity's motion unit (getter +0x745ED0 `mov rax,[rcx+0x50]`; Ba0011.setMotStart (+0x4EF9B0)
//   passes it to the play-motion function +0x19FF20 together with a 4-digit motion number string such as "0002").
// - Motion unit (live, A2): +0xD8 Entity*, +0xE0 behavior, +0xF8 bone count, +0x100 / +0x108 first / last playing node
//   (intrusive list through node+0xE0, next = first qword), +0x110 node count, +0x1A0 root Animation::Motion::NodeParallel.
// - Animation::Motion::NodePlay (vtable from RTTI): slot 0x18 (+0x1AAB30) checks the "mot\0" magic of [+0x108] (the
//   .mot data the game loaded); slot 0x58 (+0x1AB040) seeks: writes time +0x160, prev time +0x164 = -1, and starts at
//   the length +0x174 when the speed +0x15C is negative; slot 0x68 (+0x1AB100) returns +0x160 (time, seconds); slot
//   0x78 (+0x1AB130) returns +0x174 (length, seconds); slot 0x70 (+0x1AB110) returns loops(+0x17C) * length + time.
// - .mot data (live): +0x0A uint16 frame count (676 for an 11.25 s motion = 60 fps + 1), +0x18 name ("pl0000_0000").
// Live (A2): idle pl0000_0000 (11.25 s loop), walk start pl0000_0008 then walk cycle pl0000_0009, light attack
// pl0000_0100. Only one node was seen playing at a time, also across those transitions.
#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace nierfw::sdk::motion {
struct Playing {
    std::string name;    // e.g. "pl0000_0009" (model prefix + motion number)
    float time{};        // seconds into the motion
    float length{};      // seconds
    float speed{};       // playback rate (1 = normal, negative = backwards)
    uint32_t frames{};   // frame count of the motion data (60 per second + 1)
    float frame{};       // time as a frame number: time / length * (frames - 1)
    int32_t loops{};     // times a looping motion wrapped
};

// Plays motion `number` (the 4 hex digits after the model prefix: 0x100 -> "pl0000_0100" on a player) through the
// game's own play-motion function, with the defaults most of the game's callers use and `blend` seconds of
// transition. Game thread only. Returns false if the entity has no motion unit, the MotionPlay anchor failed or the
// call faulted. The character's action logic keeps running: it may switch to another motion right away.
bool play(uintptr_t entity, uint32_t number, float blend);

// Motions playing on the entity (the game's list of NodePlay nodes, usually one). Any thread; read-only.
std::vector<Playing> playing(uintptr_t entity);
} // namespace nierfw::sdk::motion
