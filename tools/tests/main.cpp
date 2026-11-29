// nierfw-tests: unit tests for game-independent code. Exit code 0 = all passed.

#include <cstdio>
#include <string>

#include <spdlog/sinks/null_sink.h>
#include <spdlog/spdlog.h>

#include "core/EventBus.hpp"
#include "core/Memory.hpp"
#include "core/ScriptFunctionTable.hpp"
#include "sdk/Rtti.hpp"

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

int main() {
    spdlog::set_default_logger(std::make_shared<spdlog::logger>("tests", std::make_shared<spdlog::sinks::null_sink_mt>()));

    test_crc32();
    test_undecorate();
    test_safe_read();
    test_event_bus();

    std::printf("%d passed, %d failed\n", g_passed, g_failed);
    return g_failed == 0 ? 0 : 1;
}
