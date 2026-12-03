#pragma once

#include <cstdint>

namespace nierfw::sdk::seh {
// fn(self, a0..a3) with up to 4 extra arguments (unused ones are ignored by the callee: Win64 is
// caller-cleaned). Bit i of float_mask = argument i is a float (its bits are in the low 32 bits of
// args[i]); otherwise args[i] is passed as an integer register value. float_ret = read xmm0 as float
// (stored in the low 32 bits of *out), else *out = rax.
bool call_generic(uintptr_t fn, uintptr_t self, const uint64_t* args, unsigned float_mask, bool float_ret, uint64_t* out) noexcept;
} // namespace nierfw::sdk::seh
