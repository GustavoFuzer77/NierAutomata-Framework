#include <chrono>
#include <format>
#include <thread>

#include <spdlog/spdlog.h>

#include <utility/Module.hpp>
#include <utility/RTTI.hpp>
#include <utility/Scan.hpp>

#include "Memory.hpp"

#include "AnchorResolver.hpp"

namespace nierfw::core {
namespace {
constexpr size_t MAX_CANDIDATES = 64; // cap on string occurrences x references in fallback mode

std::string hex(uintptr_t v) {
    return std::format("0x{:X}", v);
}

std::string printable(const std::string& s) {
    return std::format("\"{}\"", s);
}

std::string printable(const std::wstring& s) {
    std::string out{};
    for (const auto c : s) {
        out.push_back(c < 0x80 ? static_cast<char>(c) : '?');
    }
    return std::format("L\"{}\"", out);
}

template <typename Str> std::vector<uintptr_t> string_refs(HMODULE module, const Str& str, bool all_matches) {
    std::vector<uintptr_t> out{};

    if (!all_matches) {
        // Same semantics as AutomataMP: first occurrence (not necessarily zero-terminated), first ref.
        const auto s = utility::scan_string(module, str);
        if (!s) {
            return out;
        }
        if (const auto ref = utility::scan_reference(module, *s); ref) {
            out.push_back(*ref);
        }
        return out;
    }

    for (const auto s : utility::scan_strings(module, str, true)) {
        for (const auto ref : utility::scan_relative_references(module, s)) {
            out.push_back(ref);
            if (out.size() >= MAX_CANDIDATES) {
                return out;
            }
        }
    }

    return out;
}
} // namespace

const char* to_string(AnchorKind kind) {
    switch (kind) {
    case AnchorKind::Function:
        return "function";
    case AnchorKind::Global:
        return "global";
    case AnchorKind::VTable:
        return "vtable";
    default:
        return "address";
    }
}

// =================================================================================================
// Strategy
// =================================================================================================
Strategy::Strategy(std::string description, Source source)
    : m_description{std::move(description)}
    , m_source{std::move(source)} {}

Strategy Strategy::string_ref(std::string str, bool all_matches) {
    auto desc = std::format("string {}{}", printable(str), all_matches ? " (all refs)" : "");
    return Strategy{std::move(desc), [str = std::move(str), all_matches](HMODULE m) { return string_refs(m, str, all_matches); }};
}

Strategy Strategy::wstring_ref(std::wstring str, bool all_matches) {
    auto desc = std::format("string {}{}", printable(str), all_matches ? " (all refs)" : "");
    return Strategy{std::move(desc), [str = std::move(str), all_matches](HMODULE m) { return string_refs(m, str, all_matches); }};
}

Strategy Strategy::pattern(std::string pattern) {
    auto desc = std::format("pattern \"{}\"", pattern);
    Strategy s{std::move(desc), [pattern = std::move(pattern)](HMODULE m) {
                   std::vector<uintptr_t> out{};
                   const auto start = reinterpret_cast<uintptr_t>(m);
                   const auto end = start + utility::get_module_size(m).value_or(0);

                   for (auto at = start; at < end && out.size() < MAX_CANDIDATES;) {
                       const auto r = utility::scan(at, end - at, pattern);
                       if (!r) {
                           break;
                       }
                       out.push_back(*r);
                       at = *r + 1;
                   }
                   return out;
               }};
    s.m_require_consensus = true;
    return s;
}

Strategy Strategy::rtti_vtable(std::string type_name) {
    auto desc = std::format("rtti vtable \"{}\"", type_name);
    return Strategy{std::move(desc), [type_name = std::move(type_name)](HMODULE m) {
                        std::vector<uintptr_t> out{};
                        if (const auto r = utility::rtti::find_vtable(m, type_name); r) {
                            out.push_back(*r);
                        }
                        return out;
                    }};
}

Strategy Strategy::rtti_object(std::string type_name) {
    auto desc = std::format("rtti object \"{}\"", type_name);
    Strategy s{std::move(desc), [type_name = std::move(type_name)](HMODULE m) {
                   std::vector<uintptr_t> out{};
                   if (const auto r = utility::rtti::find_object_inline(m, type_name); r) {
                       out.push_back(*r);
                   }
                   return out;
               }};
    s.m_runtime_only = true;
    return s;
}

Strategy Strategy::custom(std::string description, Source source, bool runtime_only) {
    Strategy s{std::move(description), std::move(source)};
    s.m_runtime_only = runtime_only;
    return s;
}

Strategy& Strategy::then(std::string description, Step step) {
    m_description += " -> " + description;
    m_steps.emplace_back(std::move(description), std::move(step));
    return *this;
}

Strategy& Strategy::add(ptrdiff_t offset) {
    return then(std::format("{:+#x}", offset), [offset](uintptr_t a) -> std::optional<uintptr_t> { return a + offset; });
}

Strategy& Strategy::rip(ptrdiff_t disp_offset) {
    return then(std::format("rip({:+#x})", disp_offset), [disp_offset](uintptr_t a) -> std::optional<uintptr_t> {
        const auto disp_addr = a + disp_offset;
        const auto disp = mem::safe_read<int32_t>(disp_addr);
        if (!disp) {
            return std::nullopt;
        }
        return disp_addr + 4 + *disp;
    });
}

Strategy& Strategy::disasm(size_t max_instructions, std::string pattern) {
    auto desc = std::format("disasm[{}] \"{}\"", max_instructions, pattern);
    return then(std::move(desc), [max_instructions, pattern = std::move(pattern)](uintptr_t a) {
        return utility::scan_disasm(a, max_instructions, pattern);
    });
}

Strategy& Strategy::opcode(size_t max_instructions, uint8_t op) {
    return then(std::format("opcode[{}] {:02X}", max_instructions, op), [max_instructions, op](uintptr_t a) {
        return utility::scan_opcode(a, max_instructions, op);
    });
}

Strategy& Strategy::function_start() {
    return then("function_start", [](uintptr_t a) { return utility::find_function_start(a); });
}

Strategy& Strategy::deref() {
    return then("deref", [](uintptr_t a) -> std::optional<uintptr_t> {
        const auto v = mem::safe_read<uintptr_t>(a);
        return v && *v != 0 ? v : std::nullopt;
    });
}

Strategy& Strategy::int3_function_start(size_t max_back) {
    return then(std::format("int3_start[{:#x}]", max_back), [max_back](uintptr_t a) -> std::optional<uintptr_t> {
        const auto r = utility::scan_reverse(a, max_back, "CC CC CC");
        return r ? std::optional<uintptr_t>{*r + 3} : std::nullopt;
    });
}

Strategy& Strategy::expect(ptrdiff_t offset, std::string pattern) {
    auto desc = std::format("expect({:+#x}, \"{}\")", offset, pattern);
    return then(std::move(desc), [offset, pattern = std::move(pattern)](uintptr_t a) -> std::optional<uintptr_t> {
        // Count the pattern's bytes to bound the scan to exactly that window.
        size_t len = 0;
        for (size_t i = 0; i < pattern.size(); ++i) {
            if (pattern[i] != ' ' && (i == 0 || pattern[i - 1] == ' ')) {
                ++len;
            }
        }
        const auto at = a + offset;
        const auto r = utility::scan(at, len, pattern);
        return r && *r == at ? std::optional<uintptr_t>{a} : std::nullopt;
    });
}

Strategy::Outcome Strategy::run(HMODULE module, const std::function<bool(uintptr_t, std::string&)>& check) const {
    std::vector<uintptr_t> candidates{};

    try {
        candidates = m_source(module);
    } catch (...) {
        return {std::nullopt, "exception in source"};
    }

    if (candidates.empty()) {
        return {std::nullopt, "source found nothing"};
    }

    std::string last_failure{};
    std::optional<uintptr_t> consensus{};

    for (const auto candidate : candidates) {
        std::optional<uintptr_t> current = candidate;

        for (const auto& [desc, step] : m_steps) {
            try {
                current = step(*current);
            } catch (...) {
                current = std::nullopt;
            }

            if (!current) {
                last_failure = std::format("step '{}' failed (from candidate {})", desc, hex(candidate));
                break;
            }
        }

        if (!current) {
            continue;
        }

        std::string why{};
        if (!check(*current, why)) {
            last_failure = std::format("result {} rejected: {}", hex(*current), why);
            continue;
        }

        if (!m_require_consensus) {
            return {current, {}};
        }

        // Consensus mode: every match that survives must land on the same address.
        if (consensus && *consensus != *current) {
            return {std::nullopt, std::format("ambiguous: {} matches lead to different results ({} vs {})", candidates.size(),
                                      hex(*consensus), hex(*current))};
        }
        consensus = current;
    }

    if (consensus) {
        return {consensus, {}};
    }

    if (candidates.size() > 1) {
        last_failure += std::format(" [{} candidates tried]", candidates.size());
    }

    return {std::nullopt, last_failure};
}

// =================================================================================================
// Anchor
// =================================================================================================
Anchor::Anchor(std::string name, AnchorKind kind, std::string note)
    : m_name{std::move(name)}
    , m_kind{kind}
    , m_note{std::move(note)} {}

Anchor& Anchor::via(Strategy strategy) {
    m_strategies.push_back(std::move(strategy));
    return *this;
}

std::optional<uintptr_t> Anchor::get() const {
    if (!ok()) {
        return std::nullopt;
    }
    return m_address.load(std::memory_order_relaxed);
}

Anchor::Report Anchor::report() const {
    std::scoped_lock _{m_report_mutex};
    return m_report;
}

bool Anchor::check(HMODULE module, uintptr_t address, std::string& why) const {
    const auto base = reinterpret_cast<uintptr_t>(module);
    const auto section = mem::section_of(base, address);

    if (!section) {
        why = "outside the game module";
        return false;
    }

    switch (m_kind) {
    case AnchorKind::Function:
        if (!section->executable) {
            why = std::format("in non-executable section {}", section->name);
            return false;
        }
        return true;
    case AnchorKind::Global:
        if (section->executable || !section->writable) {
            why = std::format("section {} is not writable data", section->name);
            return false;
        }
        return true;
    case AnchorKind::VTable:
        if (!utility::rtti::is_vtable(reinterpret_cast<const void*>(address))) {
            why = "not a vtable (no RTTI locator)";
            return false;
        }
        return true;
    default:
        return true;
    }
}

void Anchor::verify(HMODULE module) {
    const auto base = reinterpret_cast<uintptr_t>(module);
    const auto expected = get();
    std::vector<std::string> lines{};
    bool all_agree = expected.has_value();

    for (size_t i = 0; i < m_strategies.size(); ++i) {
        const auto outcome = try_strategy(i, module);
        const bool agrees = outcome.address && expected && *outcome.address == *expected;
        all_agree = all_agree && agrees;

        std::string verdict = !outcome.address ? "FAILED" : (agrees ? "agrees" : "DISAGREES");
        std::string where = outcome.address ? std::format("+0x{:X}", *outcome.address - base) : outcome.failure;
        lines.push_back(std::format("#{} {}: {} ({})", i, verdict, m_strategies[i].description(), where));

        if (agrees) {
            spdlog::info("[Verify] {} {}", m_name, lines.back());
        } else {
            spdlog::warn("[Verify] {} {}", m_name, lines.back());
        }
    }

    std::scoped_lock _{m_report_mutex};
    m_report.verification = std::move(lines);
    m_report.verified_ok = all_agree;
}

Strategy::Outcome Anchor::try_strategy(size_t index, HMODULE module) const {
    return m_strategies.at(index).run(module, [&](uintptr_t a, std::string& why) { return check(module, a, why); });
}

void Anchor::resolve(HMODULE module) {
    const auto start = std::chrono::steady_clock::now();
    Report report{};

    if (m_strategies.size() < 2) {
        spdlog::warn("[Anchor] {}: has no fallback strategy", m_name);
    }

    const auto check_fn = [&](uintptr_t a, std::string& why) { return check(module, a, why); };

    for (size_t i = 0; i < m_strategies.size(); ++i) {
        const auto& strategy = m_strategies[i];
        const auto outcome = strategy.run(module, check_fn);

        if (outcome.address) {
            report.winning_strategy = strategy.description();
            report.winning_index = static_cast<int>(i);
            m_address.store(*outcome.address, std::memory_order_relaxed);
            break;
        }

        report.failures.push_back(std::format("#{} {}: {}", i, strategy.description(), outcome.failure));
    }

    report.elapsed_ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();

    {
        std::scoped_lock _{m_report_mutex};
        m_report = report;
    }

    const auto base = reinterpret_cast<uintptr_t>(module);

    if (report.winning_index >= 0) {
        m_status.store(AnchorStatus::Ok, std::memory_order_release);
        const auto addr = m_address.load(std::memory_order_relaxed);
        spdlog::info("[Anchor] OK      {:<24} {} (+0x{:X}) via #{} {} [{:.1f} ms]", m_name, hex(addr), addr - base, report.winning_index,
            report.winning_strategy, report.elapsed_ms);
    } else {
        m_status.store(AnchorStatus::Failed, std::memory_order_release);
        spdlog::error("[Anchor] FAILED  {:<24} ({} strategies) [{:.1f} ms]", m_name, m_strategies.size(), report.elapsed_ms);
    }

    for (const auto& f : report.failures) {
        if (report.winning_index >= 0) {
            spdlog::info("[Anchor]           {} fallback note: {}", m_name, f);
        } else {
            spdlog::error("[Anchor]           {}", f);
        }
    }
}

// =================================================================================================
// AnchorResolver
// =================================================================================================
AnchorResolver& AnchorResolver::get() {
    static AnchorResolver instance{};
    return instance;
}

Anchor& AnchorResolver::add(std::string name, AnchorKind kind, std::string note) {
    return m_anchors.emplace_back(std::move(name), kind, std::move(note));
}

Anchor& AnchorResolver::resolve_by_string(std::string name, std::string str, std::string note) {
    auto& anchor = add(std::move(name), AnchorKind::Function, std::move(note));
    anchor.via(Strategy::string_ref(str).function_start());
    anchor.via(Strategy::string_ref(str, true).function_start());
    return anchor;
}

Anchor& AnchorResolver::resolve_by_rtti(std::string name, std::string class_name, std::string note) {
    auto& anchor = add(std::move(name), AnchorKind::VTable, std::move(note));
    anchor.via(Strategy::rtti_vtable(class_name));

    // MSVC decoration of "class Foo" / "struct Foo" -> ".?AVFoo@@" / ".?AUFoo@@" (only for plain names).
    constexpr std::string_view cls = "class ", st = "struct ";
    if (class_name.starts_with(cls)) {
        anchor.via(Strategy::rtti_vtable(std::format(".?AV{}@@", class_name.substr(cls.size()))));
    } else if (class_name.starts_with(st)) {
        anchor.via(Strategy::rtti_vtable(std::format(".?AU{}@@", class_name.substr(st.size()))));
    }

    return anchor;
}

Anchor& AnchorResolver::resolve_by_pattern(std::string name, std::string pattern, AnchorKind kind, std::string note) {
    auto& anchor = add(std::move(name), kind, std::move(note));
    anchor.via(Strategy::pattern(std::move(pattern)));
    return anchor;
}

void AnchorResolver::resolve_all(HMODULE module) {
    const auto start = std::chrono::steady_clock::now();
    spdlog::info("[Anchor] Resolving {} anchors...", m_anchors.size());

    size_t ok = 0;
    for (auto& anchor : m_anchors) {
        if (anchor.status() != AnchorStatus::Pending) {
            continue;
        }

        try {
            anchor.resolve(module);
        } catch (...) {
            spdlog::error("[Anchor] {}: unexpected exception while resolving", anchor.name());
        }

        ok += anchor.ok() ? 1 : 0;
    }

    const auto ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
    spdlog::info("[Anchor] Done: {}/{} OK in {:.0f} ms", ok, m_anchors.size(), ms);
    m_finished.store(true, std::memory_order_release);
}

void AnchorResolver::verify_all_async(HMODULE module) {
    if (!finished() || m_verifying.exchange(true)) {
        return;
    }

    std::thread{[this, module] {
        spdlog::info("[Verify] Running every strategy of {} anchors...", m_anchors.size());
        size_t ok = 0;
        for (auto& anchor : m_anchors) {
            try {
                anchor.verify(module);
            } catch (...) {
                spdlog::error("[Verify] {}: unexpected exception", anchor.name());
            }
            ok += anchor.report().verified_ok ? 1 : 0;
        }
        spdlog::info("[Verify] Done: {}/{} anchors fully consistent", ok, m_anchors.size());
        m_verifying.store(false, std::memory_order_release);
    }}.detach();
}

Anchor* AnchorResolver::find(std::string_view name) {
    for (auto& a : m_anchors) {
        if (a.name() == name) {
            return &a;
        }
    }
    return nullptr;
}
} // namespace nierfw::core
