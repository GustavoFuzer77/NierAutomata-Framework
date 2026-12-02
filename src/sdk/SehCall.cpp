// SEH-guarded calls into native game functions. Kept in their own translation unit with no C++
// objects in scope (a requirement of __try/__except). A caught exception means the game function
// faulted: the call is abandoned and the caller logs it.

#include <array>
#include <bit>
#include <cstdint>
#include <type_traits>
#include <utility>

#include <Windows.h>

#include "SehCall.hpp"

namespace nierfw::sdk::seh {
namespace {
// Argument i of mask M: float or 64-bit integer (Win64 picks xmm vs integer register by type).
template <unsigned M, unsigned I> using Arg = std::conditional_t<((M >> I) & 1u) != 0, float, uint64_t>;

template <unsigned M, unsigned I> Arg<M, I> arg(const uint64_t* a) {
    if constexpr (((M >> I) & 1u) != 0) {
        return std::bit_cast<float>(static_cast<uint32_t>(a[I]));
    } else {
        return a[I];
    }
}

template <unsigned M> uint64_t invoke_int(uintptr_t fn, uintptr_t self, const uint64_t* a) {
    using F = uint64_t (*)(uintptr_t, Arg<M, 0>, Arg<M, 1>, Arg<M, 2>, Arg<M, 3>);
    return reinterpret_cast<F>(fn)(self, arg<M, 0>(a), arg<M, 1>(a), arg<M, 2>(a), arg<M, 3>(a));
}

template <unsigned M> uint64_t invoke_float(uintptr_t fn, uintptr_t self, const uint64_t* a) {
    using F = float (*)(uintptr_t, Arg<M, 0>, Arg<M, 1>, Arg<M, 2>, Arg<M, 3>);
    return std::bit_cast<uint32_t>(reinterpret_cast<F>(fn)(self, arg<M, 0>(a), arg<M, 1>(a), arg<M, 2>(a), arg<M, 3>(a)));
}

using Invoker = uint64_t (*)(uintptr_t, uintptr_t, const uint64_t*);

template <unsigned... M> constexpr auto make_table(bool float_ret, std::integer_sequence<unsigned, M...>) {
    return float_ret ? std::array<Invoker, sizeof...(M)>{&invoke_float<M>...} : std::array<Invoker, sizeof...(M)>{&invoke_int<M>...};
}

const auto g_int_invokers = make_table(false, std::make_integer_sequence<unsigned, 16>{});
const auto g_float_invokers = make_table(true, std::make_integer_sequence<unsigned, 16>{});

bool guarded(Invoker f, uintptr_t fn, uintptr_t self, const uint64_t* args, uint64_t* out) noexcept {
    __try {
        *out = f(fn, self, args);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
} // namespace

bool call_generic(uintptr_t fn, uintptr_t self, const uint64_t* args, unsigned float_mask, bool float_ret, uint64_t* out) noexcept {
    const auto f = (float_ret ? g_float_invokers : g_int_invokers)[float_mask & 0xFu];
    return guarded(f, fn, self, args, out);
}

bool call_i32(uintptr_t fn, uintptr_t self, int32_t* out) noexcept {
    __try {
        *out = reinterpret_cast<int32_t (*)(uintptr_t)>(fn)(self);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool call_f32(uintptr_t fn, uintptr_t self, float* out) noexcept {
    __try {
        *out = reinterpret_cast<float (*)(uintptr_t)>(fn)(self);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool call_void(uintptr_t fn, uintptr_t self) noexcept {
    __try {
        reinterpret_cast<void (*)(uintptr_t)>(fn)(self);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool call_void_i32(uintptr_t fn, uintptr_t self, int32_t arg) noexcept {
    __try {
        reinterpret_cast<void (*)(uintptr_t, int32_t)>(fn)(self, arg);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
} // namespace nierfw::sdk::seh
