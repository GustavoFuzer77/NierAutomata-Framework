// nierfw-analyze: runs every NierFramework anchor against NieRAutomata.exe on disk (offline).
// Use it to validate anchors after a game patch without launching the game.
//
// The exe is mapped as an image with LoadLibraryExW(DONT_RESOLVE_DLL_REFERENCES): sections are laid
// out and relocated, but no game code runs (no entry point, no imports, no DllMain/TLS).
// Only code/data of the executable are scanned; no asset files are read.
//
// Usage: nierfw-analyze.exe [path\to\NieRAutomata.exe]
//        nierfw-analyze.exe --verify [...]  also runs every fallback strategy on its own and checks
//                                           that it finds the same address as the resolved anchor
//        nierfw-analyze.exe --pools [...]   lists the game's memory pools (MemoryPoolSetup) and what
//                                           [Memory] LimitBreak=1 would change
// Exit code: 0 = all OK (with --verify: every strategy agrees), 1 = failure, 2 = could not map the exe.

#include <cstdio>
#include <format>
#include <optional>
#include <string>

#include <Windows.h>

#include <spdlog/sinks/stdout_color_sinks.h>
#include <spdlog/spdlog.h>

#include <utility/Scan.hpp>

#include "core/Addresses.hpp"
#include "sdk/MemoryPools.hpp"
#include "sdk/Rtti.hpp"
#include "core/AnchorResolver.hpp"

#ifndef NIERFW_DEFAULT_GAME_EXE
#define NIERFW_DEFAULT_GAME_EXE L"C:\\Program Files (x86)\\Steam\\steamapps\\common\\NieRAutomata\\NieRAutomata.exe"
#endif

// --xrefs <rva>: reversing helper for building new anchors. Lists every RIP-relative reference to
// module+rva, the function containing it, and the strings that function references (with how many
// times each string occurs in the exe and how many references it has: good anchors are 1/1).
static void print_xrefs(HMODULE module, uintptr_t rva) {
    const auto base = reinterpret_cast<uintptr_t>(module);
    const auto target = base + rva;
    const auto refs = utility::scan_relative_references(module, target);

    std::printf("%zu references to +0x%llX\n", refs.size(), static_cast<unsigned long long>(rva));

    for (const auto ref : refs) {
        const auto insn = utility::resolve_instruction(ref);
        const auto fn = utility::find_function_start(ref);
        std::printf("\nref disp @ +0x%llX", static_cast<unsigned long long>(ref - base));
        if (insn) {
            std::printf("  insn @ +0x%llX bytes:", static_cast<unsigned long long>(insn->addr - base));
            for (uint32_t i = 0; i < insn->instrux.Length; ++i) {
                std::printf(" %02X", reinterpret_cast<const uint8_t*>(insn->addr)[i]);
            }
        }
        if (!fn) {
            std::printf("\n  (function start not found)\n");
            continue;
        }

        const auto bounds = utility::determine_function_bounds(*fn);
        const auto size = bounds ? bounds->end - bounds->start : 0x400;
        std::printf("\n  function +0x%llX (size 0x%llX)\n", static_cast<unsigned long long>(*fn - base), static_cast<unsigned long long>(size));

        for (const auto& s : utility::collect_ascii_string_references(*fn, size, utility::StringReferenceOptions{}.with_min_length(4))) {
            const std::string str{s.ascii};
            const auto occurrences = utility::scan_strings(module, str, true);
            size_t total_refs = 0;
            for (const auto o : occurrences) {
                total_refs += utility::scan_relative_references(module, o).size();
            }
            std::printf("    +0x%llX (ref%+lld from xref) occ=%zu refs=%zu \"%s\"\n", static_cast<unsigned long long>(s.resolved.addr - base),
                static_cast<long long>(s.resolved.addr) - static_cast<long long>(ref), occurrences.size(), total_refs, str.c_str());
        }
    }
}

// --disasm <rva> <count>: linear disassembly (RIP-relative operands shown as RVAs).
static void print_disasm(HMODULE module, uintptr_t rva, size_t count) {
    const auto base = reinterpret_cast<uintptr_t>(module);
    auto ip = base + rva;

    for (size_t i = 0; i < count; ++i) {
        const auto insn = utility::decode_one(reinterpret_cast<uint8_t*>(ip));
        if (!insn) {
            std::printf("+0x%llX  <undecodable>\n", static_cast<unsigned long long>(ip - base));
            return;
        }

        char text[ND_MIN_BUF_SIZE]{};
        NdToText(&*insn, ip, sizeof(text), text);

        std::string target{};
        if (const auto disp = utility::resolve_displacement(ip, &*insn); disp && *disp >= base && *disp < base + 0x10000000) {
            target = std::format("   ; -> +0x{:X}", *disp - base);
        }

        std::string bytes{};
        for (uint32_t b = 0; b < insn->Length; ++b) {
            bytes += std::format("{:02X} ", reinterpret_cast<const uint8_t*>(ip)[b]);
        }

        std::printf("+0x%llX  %-30s %-48s%s\n", static_cast<unsigned long long>(ip - base), bytes.c_str(), text, target.c_str());
        ip += insn->Length;
    }
}

// --pools: the memory pools created by MemoryPoolSetup (sdk/MemoryPools), and the LimitBreak preset's plan.
static bool print_pools(HMODULE module) {
    namespace mp = nierfw::sdk::memory_pools;
    const auto anchor = nierfw::addresses::memory_pool_setup;
    if (anchor == nullptr || !anchor->ok()) {
        std::printf("\nMemory pools: MemoryPoolSetup not resolved\n");
        return false;
    }
    const auto start = *anchor->get();
    DWORD64 image_base{};
    const auto fn = RtlLookupFunctionEntry(start, &image_base, nullptr);
    if (fn == nullptr || image_base + fn->BeginAddress != start) {
        std::printf("\nMemory pools: MemoryPoolSetup has no unwind entry\n");
        return false;
    }
    std::string error{};
    const auto pools = mp::parse(start, image_base + fn->EndAddress, &error);
    const auto base = reinterpret_cast<uintptr_t>(module);
    std::printf("\nMemory pools (MemoryPoolSetup +0x%llX, %zu found)%s%s\n", static_cast<unsigned long long>(start - base), pools.size(),
        error.empty() ? "" : ": ", error.c_str());
    for (const auto& p : pools) {
        std::string parent{};
        for (const auto& r : pools) {
            parent = (r.root && r.object == p.parent) ? r.name : parent;
        }
        std::printf("  %-4s %-22s %9.2f MB  imm @ +0x%llX  %s\n", p.root ? "ROOT" : "", p.name.c_str(), p.size / 1048576.0,
            static_cast<unsigned long long>(p.size_site - base), parent.c_str());
    }
    const auto plan = mp::plan(pools, mp::limit_break_preset());
    std::printf("\nLimitBreak=1 would change:\n");
    for (const auto& c : plan.patches) {
        std::printf("  %-22s %9.2f MB -> %9.2f MB\n", c.name.c_str(), c.old_size / 1048576.0, c.new_size / 1048576.0);
    }
    for (const auto& w : plan.warnings) {
        std::printf("  warning: %s\n", w.c_str());
    }
    return !pools.empty() && plan.warnings.empty() && !plan.patches.empty();
}

int wmain(int argc, wchar_t** argv) {
    auto logger = spdlog::stdout_color_mt("nierfw-analyze");
    logger->set_pattern("%^%v%$");
    spdlog::set_default_logger(logger);

    bool verify = false;
    bool pools = false;
    std::optional<uintptr_t> xrefs_rva{};
    std::optional<uintptr_t> disasm_rva{};
    size_t disasm_count{};
    std::wstring exe = NIERFW_DEFAULT_GAME_EXE;
    for (int i = 1; i < argc; ++i) {
        if (std::wstring_view{argv[i]} == L"--verify") {
            verify = true;
        } else if (std::wstring_view{argv[i]} == L"--pools") {
            pools = true;
        } else if (std::wstring_view{argv[i]} == L"--xrefs" && i + 1 < argc) {
            xrefs_rva = std::wcstoull(argv[++i], nullptr, 16);
        } else if (std::wstring_view{argv[i]} == L"--disasm" && i + 2 < argc) {
            disasm_rva = std::wcstoull(argv[++i], nullptr, 16);
            disasm_count = std::wcstoull(argv[++i], nullptr, 10);
        } else {
            exe = argv[i];
        }
    }

    const auto module = LoadLibraryExW(exe.c_str(), nullptr, DONT_RESOLVE_DLL_REFERENCES);
    if (module == nullptr) {
        std::fwprintf(stderr, L"Could not map %ls (error %lu)\n", exe.c_str(), GetLastError());
        return 2;
    }

    const auto base = reinterpret_cast<const uint8_t*>(module);
    const auto nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(base + reinterpret_cast<const IMAGE_DOS_HEADER*>(base)->e_lfanew);
    std::wprintf(L"Mapped %ls\n", exe.c_str());
    spdlog::info("base=0x{:X} SizeOfImage=0x{:X} PE timestamp=0x{:08X}\n", reinterpret_cast<uintptr_t>(module),
        nt->OptionalHeader.SizeOfImage, nt->FileHeader.TimeDateStamp);

    if (xrefs_rva) {
        print_xrefs(module, *xrefs_rva);
        return 0;
    }
    if (disasm_rva) {
        print_disasm(module, *disasm_rva, disasm_count);
        return 0;
    }

    auto& resolver = nierfw::core::AnchorResolver::get();
    nierfw::addresses::register_all(resolver);
    resolver.resolve_all(module);

    size_t failed = 0;
    std::printf("\n%-8s %-26s %-9s %-12s %s\n", "STATUS", "ANCHOR", "KIND", "RVA", "VIA");
    for (const auto& a : resolver.anchors()) {
        const auto report = a.report();
        const auto addr = a.get();

        // Anchors whose every strategy needs the running game can't be checked offline.
        bool runtime_only = a.strategy_count() > 0;
        for (size_t i = 0; i < a.strategy_count(); ++i) {
            runtime_only = runtime_only && a.strategy(i).runtime_only();
        }
        failed += (a.ok() || runtime_only) ? 0 : 1;

        const char* status = runtime_only && !a.ok() ? "RUNTIME" : (!a.ok() ? "FAILED" : (report.winning_index == 0 ? "OK" : "OK*"));
        std::printf("%-8s %-26s %-9s %-12s %s\n", status, a.name().c_str(), nierfw::core::to_string(a.kind()),
            addr ? std::format("+0x{:X}", *addr - reinterpret_cast<uintptr_t>(module)).c_str() : "-",
            report.winning_index >= 0 ? std::format("#{} {}", report.winning_index, report.winning_strategy).c_str() : "-");
    }
    std::printf("\nOK* = resolved by a fallback strategy, RUNTIME = needs the running game (not checked offline)\n");

    // Class hierarchy (from RTTI) of every vtable anchor: validates the RTTI reader used in-game.
    std::printf("\nRTTI hierarchy of vtable anchors:\n");
    for (const auto& a : resolver.anchors()) {
        if (a.kind() != nierfw::core::AnchorKind::VTable || !a.ok()) {
            continue;
        }
        const auto info = nierfw::sdk::rtti::from_vtable(*a.get());
        if (info == nullptr) {
            std::printf("  %-24s <no RTTI>\n", a.name().c_str());
            ++failed;
            continue;
        }
        std::string chain{};
        for (const auto& b : info->bases) {
            chain += (chain.empty() ? "" : " : ") + b;
        }
        std::printf("  %-24s %s\n", a.name().c_str(), chain.c_str());
    }

    if (pools && !print_pools(module)) {
        ++failed;
    }

    if (verify) {
        // Every strategy on its own must find the same address as the resolved anchor.
        std::printf("\n--verify: every strategy on its own\n");
        const auto mod_base = reinterpret_cast<uintptr_t>(module);

        for (const auto& a : resolver.anchors()) {
            const auto expected = a.get();
            std::printf("\n%s\n", a.name().c_str());

            for (size_t i = 0; i < a.strategy_count(); ++i) {
                if (a.strategy(i).runtime_only()) {
                    std::printf("  #%zu %-9s %-12s %s\n", i, "SKIPPED", "(runtime)", a.strategy(i).description().c_str());
                    continue;
                }

                const auto outcome = a.try_strategy(i, module);
                const bool agrees = outcome.address && expected && *outcome.address == *expected;
                const char* verdict = !outcome.address ? "FAILED" : (agrees ? "agrees" : "DISAGREES");
                failed += agrees ? 0 : 1;

                std::printf("  #%zu %-9s %-12s %s\n", i, verdict,
                    outcome.address ? std::format("+0x{:X}", *outcome.address - mod_base).c_str() : "-", a.strategy(i).description().c_str());
                if (!outcome.address) {
                    std::printf("              %s\n", outcome.failure.c_str());
                }
            }
        }
    }

    return failed == 0 ? 0 : 1;
}
