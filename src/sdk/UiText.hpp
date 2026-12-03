// The game's UI texts (MCD message sets: "core", "hud", "loading"...), read from the files the game already has loaded.
//
// NierFramework reversing (build 0x6AC89519, 2026-12-03). A message set is found by name with the UiTextResource
// anchor (the game's own lookup); its loaded MCD file is at resource + 0x10. MCD layout (validated live on "core",
// 2025/2025 messages decoded): header u32[10] = {messages, count, symbols, count, glyphs, count, fonts, count,
// events, count} (offsets from the file start); event (0x28) = {u32 hash, u32 message, char key[32]} with
// hash = TextHash(key); message (16) = {paragraphs, count, seq, hash}; paragraph (20) = {lines, count, v, h, font}
// (extra paragraphs = the same text in other fonts); line (24) = {letters, ?, u16 count, ...}; letters = u16 pairs
// (symbol index, kerning), 0x8001 = space (+ width), 0x8000 = end; symbol (8) = {u16 font, u16 UTF-16 char, u32 glyph}.
// Area names live here (CORE_MAP_AREA_100 = "Resistance Camp"), not in the TextManager tables.
#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace nierfw::sdk::ui_text {
// Text of a hash / key in a message set (UTF-8, lines joined with '\n'); nullopt if not there or unavailable.
// Any thread (read-only, SEH-guarded). Indexes are cached per loaded file.
std::optional<std::string> get(uint32_t hash, std::string_view set = "core");
std::optional<std::string> get(std::string_view key, std::string_view set = "core");
} // namespace nierfw::sdk::ui_text
