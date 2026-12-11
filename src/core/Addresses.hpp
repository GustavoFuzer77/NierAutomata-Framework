#pragma once

#include "AnchorResolver.hpp"

// Central registry of every game address the framework uses. Nothing here is a hardcoded offset:
// each entry is an anchor (string xref / pattern / RTTI) resolved at runtime, with fallbacks.
// Pointers stay null until resolution finishes; failed anchors stay null forever (features using
// them must check and disable themselves).
namespace nierfw::addresses {
// Globals
inline core::Anchor* entity_list{};           // EntityList** (pointer to the global EntityList pointer)
inline core::Anchor* current_player_handle{}; // uint32_t* handle of the controlled entity
inline core::Anchor* camera_game{};           // CameraGame* (global instance)
inline core::Anchor* script_functions{};      // ScriptFunction** (head of the script-function list)
inline core::Anchor* pl_hud_ctrl{};           // player HUD controller (global object), see offsets::PlHudCtrl
inline core::Anchor* game_flags{};            // uint32[] STA flag words; STP/GAME/DISP follow (offsets::GameFlags)
inline core::Anchor* loading_flag{};          // int32: 0 while a level is loading, 1 otherwise
inline core::Anchor* pause_state{};           // uint32 state bits, 0x20 = pause menu open (offsets::PauseState)
inline core::Anchor* speed_manager{};         // game speed manager: 4 cascading speed categories (offsets::SpeedManager)
inline core::Anchor* player_money{};          // int32 money (G)
inline core::Anchor* player_exp{};            // int32 experience points of the player
inline core::Anchor* player_weapons{};        // int32[2][2] equipped weapon item ids [set][light, heavy], -1 = empty
inline core::Anchor* player_pod_programs{};   // int32[3] program id of Pod A, B, C
inline core::Anchor* pod_levels{};           // int32[3] upgrade level (1..4) of Pod A, B, C
inline core::Anchor* pod_skins{};            // int32[3] Pod skin per character (2B, 9S, A2): -1 default, else item id - 950
inline core::Anchor* current_location{};     // int32 id of the place the player is in (Resistance Camp = 160)
inline core::Anchor* text_manager{};          // the game's text tables object (passed to text_lookup)

// Functions
inline core::Anchor* entity_assign_name{}; // void(const char* name, Entity*)
inline core::Anchor* game_update{};        // per-frame game update (game thread); mid-hooked at entry
inline core::Anchor* entity_spawn{};       // Entity*(void* this, const EntitySpawnParams*)
inline core::Anchor* entity_spawn_this{};  // global object passed as `this` to entity_spawn
inline core::Anchor* entity_terminate{};   // void(Entity*) -- mid-hooked for on_entity_destroy
inline core::Anchor* camera_update{};      // void(cCameraGame* this) -- cCameraGame vtable slot 2, per-frame update
inline core::Anchor* enemy_damage{};  // mid-hook site: `sub [rdi+0x858], ebx` (rdi victim, ebx damage, [rbp+0x68] attacker)
inline core::Anchor* player_damage{}; // mid-hook site: `sub [rbx+0x10668], edi` (rbx victim, edi damage), hits
inline core::Anchor* player_damage_berserk{}; // `sub [rbx+0x10668], ecx`: A2 berserk drain (rbx player, ecx amount)
inline core::Anchor* player_damage_direct{}; // same instruction in the direct-damage function (+0x4FE150)
inline core::Anchor* controller_update{}; // void(CharacterController* this) -- Pl0000+0xCA0, rebuilds the button words
inline core::Anchor* pod_move{};          // void(BehaviorFunnel* pod) -- per-frame Pod movement (writes its position)
inline core::Anchor* player_set_costume{}; // void(Pl0000*, int costume, int animate)
inline core::Anchor* player_mesh_update{}; // void(Pl0000*) -- per-frame: shows every mesh, then hides by outfit
inline core::Anchor* model_request{};      // int(int model_id) -- starts loading the model's files (ref-counted), 1 = ok
inline core::Anchor* model_release{};      // void(int model_id) -- drops one reference
inline core::Anchor* model_is_loaded{};    // "ModelIsReady": void*(int model_id) -- non-null once the model is ready to use
inline core::Anchor* model_variant_state{}; // int32: != 0 -> models load their paired variant too (0x10100 -> 0x1010D)
inline core::Anchor* model_variant_table{}; // {int32 model, int32 variant}[] ending with model -1
inline core::Anchor* model_name{};        // int(char* buf, size_t size, int model_id, int) -- "pl0100" (file prefix of a model id)
inline core::Anchor* resource_data{};     // void*(ResourceSet*, const char* name) -- a file's data by name, nullptr if missing
inline core::Anchor* resource_size{};     // uint32(ResourceSet*, const char* name) -- a file's size by name, 0 if missing
inline core::Anchor* model_entry{};       // ModelEntry*(int model_id) -- the loader's entry (+0x38 = the .dat once loaded)
inline core::Anchor* resource_index{};    // int(ResourceSet*, const char* name) -- index of a file of a loaded dat by name, -1 if missing
inline core::Anchor* motion_play{};  // int(MotionUnit*, const char* "0002", int, float blend, float, uint32 flags, float, float)
inline core::Anchor* behavior_set_action{}; // void(Behavior*, int action, int sub, int a3, int a4) -- base impl of vtable slot 0x90
inline core::Anchor* player_create_weapons{}; // void(Pl0000* this) -- rebuilds the weapon entities from PlayerWeapons
inline core::Anchor* save_data{};         // SaveData** (global pointer): weapons / Pod programs / chips tables
inline core::Anchor* inventory_slot{};    // InventorySlot*(int index 0..455) -- nullptr outside the range
inline core::Anchor* item_text_table{};   // int(int item_id) -- text table holding the item's name
inline core::Anchor* item_text_hash{};    // uint32(int item_id) -- hash of the item's name key (CORE_ITEM_NAME_%03d...)
inline core::Anchor* text_hash{};         // uint32(const char* key) -- CRC32 of the lowercased key, & 0x7FFFFFFF
inline core::Anchor* text_lookup{};
inline core::Anchor* location_name_hash{}; // uint32(int location_id 0..0xD2, int 0, int 0) -- UI (MCD) text hash of its name
inline core::Anchor* memory_pool_setup{};  // void() -- creates the game's fixed-size memory pools at startup (sdk/MemoryPools)
inline core::Anchor* ui_text_resource{};   // Resource*(void*, const char* set_name) -- UI message set by name ("core"...)       // const wchar_t*(TextManager*, uint32 hash, int table 0..0x25)

// VTables (MSVC RTTI) used to identify object types at runtime
inline core::Anchor* vtable_pl0000{};
inline core::Anchor* vtable_cobj{};
inline core::Anchor* vtable_behavior_app_base{};
inline core::Anchor* vtable_camera_game{};
inline core::Anchor* vtable_em_base{};
inline core::Anchor* vtable_npc{};
inline core::Anchor* vtable_ba_animal{};

// Registers all anchors with the resolver (does not resolve them).
void register_all(core::AnchorResolver& resolver);
} // namespace nierfw::addresses
