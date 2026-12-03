// nierfw-tests: unit tests for game-independent code. Exit code 0 = all passed.

#include <cstdio>
#include <string>

#include <spdlog/sinks/null_sink.h>
#include <spdlog/spdlog.h>

#include "core/EventBus.hpp"
#include "core/Memory.hpp"
#include "core/ScriptFunctionTable.hpp"
#include "sdk/Rtti.hpp"
#include "sdk/ScriptSignature.hpp"

namespace {
int g_failed = 0;
int g_passed = 0;

void check(bool ok, const char* what) {
    if (ok) {
        ++g_passed;
    } else {
        ++g_failed;
        std::printf("  FAIL  %s\n", what);
    }
}

void test_crc32() {
    using nierfw::core::script_table::crc32;
    check(crc32("123456789") == 0xCBF43926u, "crc32 standard check value");
    check(crc32("") == 0u, "crc32 of empty string");
    check(crc32("BehaviorAppBase.getHp") != crc32("BehaviorAppBase.getHpMax"), "crc32 distinguishes names");
}

void test_undecorate() {
    using nierfw::sdk::rtti::undecorate;
    check(undecorate(".?AVPl0000@@") == "Pl0000", "undecorate class");
    check(undecorate(".?AUFoo@@") == "Foo", "undecorate struct");
    check(undecorate(".?AVStateGet@layout_obj@app@@") == "app::layout_obj::StateGet", "undecorate namespaces");
    check(undecorate(".?AVcCameraBase@Fw@@") == "Fw::cCameraBase", "undecorate one namespace");
    check(undecorate(".?AV?$Foo@H@@") == ".?AV?$Foo@H@@", "templates left as-is");
    check(undecorate("garbage") == "garbage", "non-RTTI left as-is");
}

void test_safe_read() {
    using nierfw::mem::safe_read;
    int value = 1234;
    check(safe_read<int>(reinterpret_cast<uintptr_t>(&value)).value_or(0) == 1234, "safe_read valid address");
    check(!safe_read<int>(0).has_value(), "safe_read null");
    check(!safe_read<int>(0x10).has_value(), "safe_read unmapped low address");
    check(!safe_read<uint64_t>(0xFFFF800000000000ull).has_value(), "safe_read kernel address");
}

void test_event_bus() {
    using nierfw::core::EventBus;
    auto& bus = EventBus::get();

    int updates = 0;
    uint32_t spawned = 0;
    const auto a = bus.on_update([&] { ++updates; });
    const auto b = bus.on_update([] { throw std::runtime_error{"boom"}; }); // must not stop dispatch
    const auto c = bus.on_entity_spawn([&](uint32_t h, uintptr_t) { spawned = h; });

    bus.dispatch_update();
    bus.dispatch_update();
    bus.dispatch_entity_spawn(0x01000C00, 0x1234);
    check(updates == 2, "on_update dispatched twice (despite a throwing subscriber)");
    check(spawned == 0x01000C00, "on_entity_spawn passes the handle");

    bus.remove(a);
    bus.dispatch_update();
    check(updates == 2, "removed subscriber no longer called");

    // A subscriber that subscribes during dispatch must not invalidate the dispatch.
    int late = 0;
    const auto d = bus.on_update([&] { bus.on_update([&] { ++late; }); });
    bus.dispatch_update();
    check(late == 0, "subscriber added during dispatch runs from the next dispatch");
    bus.dispatch_update();
    check(late >= 1, "subscriber added during dispatch runs later");

    bus.remove(b);
    bus.remove(c);
    bus.remove(d);
}
} // namespace

// Real RTTI names of script-function nodes (build 0x6AC89519).
void test_script_signature() {
    using namespace nierfw::sdk::script;
    const auto sig = [](const char* s) { return parse_puid_class_call(s); };

    auto a = sig(".?AV?$PuidClassCall2@VBehaviorAppBase@@P81@EBAHXZ@detail@hap@@");
    check(a && a->owner == "BehaviorAppBase" && a->ret.type == Type::Int32 && a->args.empty() && a->is_const, "sig: int () const");
    check(a && a->format("BehaviorAppBase.getHp") == "int BehaviorAppBase.getHp() const", "sig: format");
    check(a && a->callable(), "sig: int () callable");

    auto b = sig(".?AV?$PuidClassCall2@VBg4021@@P81@EAAXHMMH@Z@detail@hap@@");
    check(b && b->ret.type == Type::Void && b->args.size() == 4 && b->args[1].type == Type::Float && b->args[3].type == Type::Int32,
        "sig: void (int, float, float, int)");
    check(b && b->callable() && !b->is_const, "sig: 4 args callable");

    auto c = sig(".?AV?$PuidClassCall2@VMiscState@hap@@P812@EAAXAEBV?$HashedString@UAllocator@StringSystem@sys@@@lib@@M@Z@detail@hap@@");
    check(c && c->owner == "hap::MiscState" && c->args.size() == 2 && c->args[0].type == Type::Other && c->args[1].type == Type::Float,
        "sig: (const HashedString&, float)");
    check(c && c->args[0].text == "const lib::HashedString<sys::StringSystem::Allocator>&", "sig: template ref text");
    check(c && !c->callable(), "sig: reference arg not callable");

    auto d = sig(".?AV?$PuidClassCall2@VMiscState@hap@@P812@EBAHW4STA_FLAG@@@Z@detail@hap@@");
    check(d && d->args.size() == 1 && d->args[0].type == Type::Enum && d->args[0].text == "STA_FLAG" && d->callable(), "sig: enum arg");

    auto e = sig(".?AV?$PuidClassCall2@VBehavior@@P8cObj@@EBAHXZ@detail@hap@@");
    check(e && e->owner == "Behavior" && e->declared_in == "cObj", "sig: method declared in base class");

    auto f = sig(".?AV?$PuidClassCall2@VPl0000@@P81@EAAXAEBVcVec4@Hw@@0@Z@detail@hap@@");
    check(f && f->args.size() == 2 && f->args[1].text == "const Hw::cVec4&", "sig: argument back-reference");
    check(f && f->args[0].type == Type::Vec4Ref && f->args[1].type == Type::Vec4Ref && f->callable(), "sig: const cVec4& args callable");
    auto f2 = sig(".?AV?$PuidClassCall2@VPl0000@@P81@EAAXPEAVcVec4@Hw@@@Z@detail@hap@@");
    check(f2 && f2->args.size() == 1 && f2->args[0].type == Type::Other && !f2->callable(), "sig: non-const cVec4* not callable");

    auto g = sig(".?AV?$PuidClassCall2@VMiscState@hap@@P812@EBA?B_NH@Z@detail@hap@@");
    check(g && g->ret.type == Type::Bool && g->ret.text == "const bool" && g->callable(), "sig: const bool return");

    auto h = sig(".?AV?$PuidClassCall2@VSceneStateSystem@scene_state@hap@@P8123@EAAXXZ@detail@hap@@");
    check(h && h->owner == "hap::scene_state::SceneStateSystem" && h->declared_in == "hap::scene_state::SceneStateSystem", "sig: nested namespace");

    auto i = sig(".?AV?$PuidClassCall2@VRouteAction@hap@@P812@EBA?AVcVec4@Hw@@H@Z@detail@hap@@");
    check(i && i->ret.type == Type::Other && !i->callable(), "sig: class returned by value not callable");

    check(!sig(".?AVPl0000@@"), "sig: not a PuidClassCall2");
    check(!sig(".?AV?$PuidClassCall2@VPl0000@@P81@EAAXQ@Z@detail@hap@@"), "sig: unknown type code rejected");
}

int main() {
    spdlog::set_default_logger(std::make_shared<spdlog::logger>("tests", std::make_shared<spdlog::sinks::null_sink_mt>()));

    test_crc32();
    test_undecorate();
    test_safe_read();
    test_event_bus();
    test_script_signature();

    std::printf("%d passed, %d failed\n", g_passed, g_failed);
    return g_failed == 0 ? 0 : 1;
}
