#pragma once

#include <atomic>
#include <cstdint>
#include <deque>
#include <functional>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

#include <Windows.h>

namespace nierfw::core {
// What an anchor points at. Drives the sanity check applied to every candidate result.
enum class AnchorKind {
    Function, // must land in an executable section of the game module
    Global,   // must land in a writable, non-executable section (.data/.bss)
    VTable,   // must be a valid MSVC vtable (RTTI locator) in the game module
    Address,  // anywhere inside the game module (no further check)
};

const char* to_string(AnchorKind kind);

// One way of finding an address: a source that yields candidate addresses, followed by a chain of
// transform steps (offset, RIP-relative decode, disassembly search, ...). Every candidate runs through
// the whole chain; the first one that survives the chain and the anchor's sanity check wins.
class Strategy {
public:
    using Source = std::function<std::vector<uintptr_t>(HMODULE)>;
    using Step = std::function<std::optional<uintptr_t>(uintptr_t)>;

    // --- Sources -------------------------------------------------------------------------------
    // RIP-relative references to a string. Candidates are the addresses of the 4-byte displacement
    // field of each referencing instruction (kananlib convention), so "+4" is the next instruction.
    // all_matches=false: first string occurrence (prefix match) + first reference only.
    // all_matches=true:  every zero-terminated occurrence x every reference (fallback mode).
    static Strategy string_ref(std::string str, bool all_matches = false);
    static Strategy wstring_ref(std::wstring str, bool all_matches = false);
    // Byte pattern ("48 8B ? ?"). Every match (up to a cap) runs through the chain and they must all
    // agree on the final address; otherwise the strategy fails as ambiguous.
    static Strategy pattern(std::string pattern);
    // MSVC RTTI. type_name is either "class Foo" or the decorated ".?AVFoo@@".
    static Strategy rtti_vtable(std::string type_name);
    // A global object (inline in .data) whose vtable matches type_name.
    // Runtime-only: the vtable pointer is written by the object's static constructor, so this can't
    // work against the exe on disk (nierfw-analyze skips it).
    static Strategy rtti_object(std::string type_name);
    // Arbitrary source (e.g. something only available at runtime, like the script-function table).
    static Strategy custom(std::string description, Source source, bool runtime_only);

    // --- Steps ---------------------------------------------------------------------------------
    Strategy& add(ptrdiff_t offset);
    // Resolves a RIP-relative disp32 located at (current + disp_offset).
    Strategy& rip(ptrdiff_t disp_offset);
    // First instruction matching `pattern` within the next `max_instructions` instructions.
    Strategy& disasm(size_t max_instructions, std::string pattern);
    // First instruction with this opcode byte within the next `max_instructions` instructions.
    Strategy& opcode(size_t max_instructions, uint8_t op);
    // Start of the function containing the current address.
    Strategy& function_start();
    // Reads a pointer at the current address (SEH-checked).
    Strategy& deref();
    // Walks back (up to max_back bytes) to the "CC CC CC" padding before a function; result = padding end.
    Strategy& int3_function_start(size_t max_back = 0x100);
    // Fails unless the bytes at (current + offset) match `pattern` (e.g. "E8" before a rel32 call).
    Strategy& expect(ptrdiff_t offset, std::string pattern);
    // Arbitrary step.
    Strategy& then(std::string description, Step step);

    const std::string& description() const { return m_description; }
    bool runtime_only() const { return m_runtime_only; }

    struct Outcome {
        std::optional<uintptr_t> address;
        std::string failure; // why it failed (empty on success)
    };
    Outcome run(HMODULE module, const std::function<bool(uintptr_t, std::string&)>& check) const;

private:
    Strategy(std::string description, Source source);

    std::string m_description;
    Source m_source;
    std::vector<std::pair<std::string, Step>> m_steps;
    bool m_require_consensus{}; // all candidates must resolve to the same address
    bool m_runtime_only{};
};

enum class AnchorStatus { Pending, Ok, Failed };

class Anchor {
public:
    Anchor(std::string name, AnchorKind kind, std::string note);

    // Adds a strategy; strategies are tried in insertion order (first = primary, rest = fallbacks).
    Anchor& via(Strategy strategy);

    // Resolved address, or nullopt while pending / if every strategy failed.
    std::optional<uintptr_t> get() const;
    template <typename T> T as() const { return reinterpret_cast<T>(get().value_or(0)); }
    bool ok() const { return m_status.load(std::memory_order_acquire) == AnchorStatus::Ok; }

    const std::string& name() const { return m_name; }
    AnchorKind kind() const { return m_kind; }
    const std::string& note() const { return m_note; }
    AnchorStatus status() const { return m_status.load(std::memory_order_acquire); }
    size_t strategy_count() const { return m_strategies.size(); }

    struct Report {
        std::string winning_strategy; // description of the strategy that succeeded
        int winning_index{-1};        // 0 = primary, >0 = fallback
        std::vector<std::string> failures;
        double elapsed_ms{};
        std::vector<std::string> verification; // filled by verify(): one line per strategy
        bool verified_ok{};                    // every strategy agreed with the resolved address
    };
    Report report() const;

    void resolve(HMODULE module);

    // Runs every strategy on its own and records whether each agrees with the resolved address.
    void verify(HMODULE module);

    // Runs a single strategy in isolation (diagnostics / nierfw-analyze --verify). Doesn't change state.
    Strategy::Outcome try_strategy(size_t index, HMODULE module) const;
    const Strategy& strategy(size_t index) const { return m_strategies.at(index); }

private:
    bool check(HMODULE module, uintptr_t address, std::string& why) const;

    std::string m_name;
    AnchorKind m_kind;
    std::string m_note;
    std::vector<Strategy> m_strategies;

    std::atomic<AnchorStatus> m_status{AnchorStatus::Pending};
    std::atomic<uintptr_t> m_address{0};
    mutable std::mutex m_report_mutex{};
    Report m_report{};
};

// Registry of every anchor. Anchors are declared up front and resolved together (off the render
// thread). Lookups never crash: a failed anchor just reports nullopt.
class AnchorResolver {
public:
    static AnchorResolver& get();

    // Generic registration; add strategies with Anchor::via(...).
    Anchor& add(std::string name, AnchorKind kind, std::string note = {});

    // Shorthands (each returns the anchor so more fallbacks can be chained with .via()):
    // function that contains the first reference to `str`
    Anchor& resolve_by_string(std::string name, std::string str, std::string note = {});
    // vtable of `class_name` ("class Foo"); the decorated ".?AVFoo@@" name is added as fallback
    Anchor& resolve_by_rtti(std::string name, std::string class_name, std::string note = {});
    // start of the first match of `pattern`
    Anchor& resolve_by_pattern(std::string name, std::string pattern, AnchorKind kind = AnchorKind::Address, std::string note = {});

    // Resolves every pending anchor and logs a summary. Call once, off the render thread.
    void resolve_all(HMODULE module);

    // Runs Anchor::verify on every anchor in a background thread (no-op if one is already running).
    void verify_all_async(HMODULE module);
    bool verifying() const { return m_verifying.load(std::memory_order_acquire); }

    bool finished() const { return m_finished.load(std::memory_order_acquire); }
    const std::deque<Anchor>& anchors() const { return m_anchors; } // stable after registration

    Anchor* find(std::string_view name);

private:
    std::deque<Anchor> m_anchors{}; // deque: references stay valid
    std::atomic_bool m_finished{false};
    std::atomic_bool m_verifying{false};
};
} // namespace nierfw::core
