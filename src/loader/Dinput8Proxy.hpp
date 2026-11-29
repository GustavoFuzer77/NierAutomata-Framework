#pragma once

#include <Windows.h>

namespace nierfw::loader {
// Loads %SystemRoot%\System32\dinput8.dll (once, thread-safe). Returns nullptr on failure.
HMODULE load_original_dinput8();
} // namespace nierfw::loader
