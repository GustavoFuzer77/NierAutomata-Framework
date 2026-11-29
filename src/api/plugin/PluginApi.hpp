#pragma once

#include <nierframework/API.h>

namespace nierfw::plugin {
// The function table handed to plugins (static lifetime).
const NierFWFunctions* functions();
} // namespace nierfw::plugin
