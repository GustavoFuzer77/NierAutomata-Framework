#pragma once

#include <filesystem>
#include <string>

namespace nierfw::paths {
// Folder that contains the game executable.
std::filesystem::path game_dir();
// <game_dir>/nierframework (created if missing).
std::filesystem::path framework_dir();
// UTF-8 for logging (path::string() throws on non-ASCII under the ANSI codepage).
std::string to_utf8(const std::filesystem::path& p);
} // namespace nierfw::paths
