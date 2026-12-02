#pragma once

namespace nierfw::ui {
// Global game state: loading flag and the game's STA / STP / GAME / DISP flag words (live).
void draw_game_panel();
// Catalog of the game's script functions (name, signature, callable from Lua).
void draw_functions_panel();
} // namespace nierfw::ui
