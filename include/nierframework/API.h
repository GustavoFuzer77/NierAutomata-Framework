/*
 * NierFramework public C API (native plugins).
 *
 * A plugin is a DLL in nierframework/plugins/. It must export:
 *
 *     bool nierfw_plugin_initialize(const NierFWPluginInitParam* param);   (required)
 *     void nierfw_plugin_required_version(NierFWPluginVersion* out);       (optional)
 *
 * nierfw_plugin_initialize runs once, on NierFramework's init thread, after anchors are resolved.
 * Return false to signal a failed init (the DLL stays loaded but is marked failed).
 *
 * ABI rules:
 *  - Plain C. Only fixed-size types cross the boundary.
 *  - NierFWFunctions only grows at the end; check `size` before using members added in later minors.
 *  - MAJOR changes break compatibility (plugins requiring another major are not initialized).
 *
 * Threads (where callbacks run):
 *  - on_frame        render thread, once per frame, before the UI is built
 *  - on_draw_ui      render thread, inside the "Plugins" tab of the menu (ImGui calls allowed)
 *  - on_update       game thread, once per game tick (game functions like entity_get_hp allowed)
 *  - on_entity_spawn / on_entity_destroy   immediately, on the thread that created/terminated it
 *  - on_damage       game thread (queued: the game applies damage on worker threads), next game tick
 * A callback that crashes (SEH exception) is removed and logged instead of taking the game down.
 *
 * ImGui: link the same Dear ImGui version NierFramework uses (third_party/imgui) and, in
 * nierfw_plugin_initialize, call:
 *     ImGui::SetCurrentContext((ImGuiContext*)fn->get_imgui_context());
 *     fn->get_imgui_allocators(&alloc, &free, &user); ImGui::SetAllocatorFunctions(alloc, free, user);
 */
#ifndef NIERFRAMEWORK_API_H
#define NIERFRAMEWORK_API_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define NIERFW_API_VERSION_MAJOR 1
#define NIERFW_API_VERSION_MINOR 6

typedef enum NierFWLogLevel {
    NIERFW_LOG_DEBUG = 1,
    NIERFW_LOG_INFO = 2,
    NIERFW_LOG_WARN = 3,
    NIERFW_LOG_ERROR = 4,
} NierFWLogLevel;

typedef struct NierFWVec3 {
    float x, y, z;
} NierFWVec3;

/* Playable character (API 1.1). */
typedef enum NierFWCharacter {
    NIERFW_CHARACTER_UNKNOWN = 0,
    NIERFW_CHARACTER_2B = 1,
    NIERFW_CHARACTER_9S = 2,
    NIERFW_CHARACTER_A2 = 3,
} NierFWCharacter;

/* Snapshot of the controlled character (API 1.1). Fields that could not be read are -1. */
typedef struct NierFWPlayerInfo {
    uint32_t size;      /* set by the caller to sizeof(NierFWPlayerInfo) */
    uint32_t handle;    /* entity handle of the controlled character */
    NierFWCharacter character;
    uint32_t model_id;  /* raw model id (e.g. 0x10100 = A2) */
    NierFWVec3 position;
    float facing;       /* yaw, radians */
    int32_t hp;
    int32_t hp_max;
    int32_t level;
    int32_t max_level;
    int32_t exp;
    int32_t money;
    int32_t weapon_set;     /* active weapon set: 0 = set 1, 1 = set 2 */
    int32_t weapons[2][2];  /* item ids [set][0 = light attack, 1 = heavy attack], -1 or 0 = empty */
    int32_t pod;            /* active Pod: 0 = A, 1 = B, 2 = C */
    int32_t pod_programs[3]; /* raw program id of Pod A, B, C */
    /* API 1.5 (filled only when size covers them; older plugins pass a smaller size and still work) */
    int32_t pod_levels[3];   /* upgrade level 1..4 of Pod A, B, C, -1 = unknown */
    int32_t pod_skin;        /* item id of the skin every Pod wears (952 = Cardboard Pod...), -1 = default / unknown */
} NierFWPlayerInfo;

typedef struct NierFWPluginVersion {
    uint32_t major;
    uint32_t minor;
} NierFWPluginVersion;

typedef uint64_t NierFWCallbackId; /* 0 = registration failed */

typedef void (*NierFWVoidCallback)(void* user);
typedef void (*NierFWEntityCallback)(uint32_t handle, void* user);

/* API 1.3: damage applied to a character (enemy or player). */
typedef struct NierFWDamageEvent {
    uint32_t victim;   /* entity handle */
    uint32_t attacker; /* entity handle, 0 = none/unknown (A2 berserk drain, non-hit damage) */
    int32_t amount;    /* hp removed (> 0) */
    int32_t hp;        /* victim hp right after the hit */
} NierFWDamageEvent;
typedef void (*NierFWDamageCallback)(const NierFWDamageEvent* e, void* user);

/* API 1.4: buttons of the controlled character (bit flags, combine with |). */
#define NIERFW_BUTTON_LIGHT 0x01u       /* light attack */
#define NIERFW_BUTTON_HEAVY 0x02u       /* heavy attack */
#define NIERFW_BUTTON_JUMP 0x04u
#define NIERFW_BUTTON_POD_PROGRAM 0x10u
#define NIERFW_BUTTON_POD_FIRE 0x40u
#define NIERFW_BUTTON_EVADE 0x80u

/* Named game values (same as Lua nier.enums; only values observed in game). Action of a playable character =
   behavior + 0x670 (int32; entity_get_behavior), substate = behavior + 0x674. Enemies use their own numbering. */
#define NIERFW_ACTION_IDLE 0
#define NIERFW_ACTION_MOVE 2
#define NIERFW_ACTION_RUN 3
#define NIERFW_ACTION_JUMP 5
#define NIERFW_ACTION_FALL 11
#define NIERFW_ACTION_LIGHT_ATTACK 16
#define NIERFW_ACTION_EVADE 18
#define NIERFW_ACTION_HEAVY_ATTACK 20
#define NIERFW_ACTION_LADDER 59
#define NIERFW_ACTION_HACKING 66
#define NIERFW_ACTION_FLIGHT_UNIT 132
#define NIERFW_ACTION_POD_MOVE 0xC5
/* substates of NIERFW_ACTION_LADDER */
#define NIERFW_LADDER_GRAB 0
#define NIERFW_LADDER_HANG 3
#define NIERFW_LADDER_CLIMB 4
#define NIERFW_LADDER_LAST_STEP_TOP 10
/* camera mode (cCameraGame + 0x390); the framework's camera offset only applies in NORMAL */
#define NIERFW_CAMERA_MODE_NORMAL 0
#define NIERFW_CAMERA_MODE_SIDE_VIEW 3

/* API 1.4: one of the controlled character's Pods. */
typedef struct NierFWPodInfo {
    int32_t index;       /* 0 = A, 1 = B, 2 = C */
    uint32_t handle;     /* entity handle */
    NierFWVec3 position;
    bool active;         /* the Pod on screen */
    bool firing;         /* fire button held */
} NierFWPodInfo;

typedef struct NierFWFunctions {
    uint32_t size; /* sizeof(NierFWFunctions) as compiled into NierFramework */

    /* --- Logging (nierframework/log.txt) --- */
    void (*log)(NierFWLogLevel level, const char* message);

    /* --- Callbacks --- */
    NierFWCallbackId (*on_frame)(NierFWVoidCallback cb, void* user);
    NierFWCallbackId (*on_draw_ui)(NierFWVoidCallback cb, void* user);
    NierFWCallbackId (*on_update)(NierFWVoidCallback cb, void* user);
    NierFWCallbackId (*on_entity_spawn)(NierFWEntityCallback cb, void* user);
    NierFWCallbackId (*on_entity_destroy)(NierFWEntityCallback cb, void* user);
    void (*remove_callback)(NierFWCallbackId id);

    /* --- Threads / state --- */
    bool (*is_game_thread)(void);
    bool (*is_menu_open)(void);

    /* --- Entities (identified by handle; every call re-validates, 0/false if gone) --- */
    uint32_t (*get_player_handle)(void);                           /* 0 if no controlled character */
    uint32_t (*get_entities)(uint32_t* out, uint32_t capacity);    /* writes up to capacity, returns total */
    bool (*entity_is_valid)(uint32_t handle);
    uint32_t (*entity_get_name)(uint32_t handle, char* buffer, uint32_t buffer_size);  /* length, 0 if none */
    uint32_t (*entity_get_class)(uint32_t handle, char* buffer, uint32_t buffer_size); /* RTTI class of the behavior */
    bool (*entity_is_a)(uint32_t handle, const char* class_name);
    bool (*entity_get_position)(uint32_t handle, NierFWVec3* out);
    bool (*entity_get_facing)(uint32_t handle, float* out);
    bool (*entity_get_hp)(uint32_t handle, int32_t* hp, int32_t* hp_max); /* game thread only */

    /* --- Anchors: resolved game address by anchor name (see the Anchors tab), 0 if unresolved --- */
    uintptr_t (*get_anchor)(const char* name);

    /* --- ImGui sharing --- */
    void* (*get_imgui_context)(void);
    void (*get_imgui_allocators)(void** alloc_func, void** free_func, void** user_data);

    /* --- Player (API 1.1; check size before using) --- */
    bool (*get_player_info)(NierFWPlayerInfo* out); /* any thread; false if no controlled character */
    bool (*player_set_hp)(int32_t hp);              /* game thread only; clamped to 0..hp_max */
    bool (*player_set_money)(int32_t money);        /* game thread only; negative -> 0 */
    bool (*player_set_pod_program)(int32_t pod, int32_t program_id); /* game thread; pod 0..2 (A/B/C), id 0 (none)..24 */
    bool (*player_set_weapon)(int32_t set, int32_t slot, int32_t weapon_id); /* game thread; set 0/1, slot 0 light/1 heavy,
                                                                                 known weapon id or -1; shows up after
                                                                                 the next pause / menu close */

    /* --- Player (API 1.2; check size before using) --- */
    void (*player_set_god_mode)(bool on);    /* any thread; same switch as the Player tab */
    bool (*player_get_god_mode)(void);
    bool (*player_set_invincible)(float seconds); /* game thread; the game's own invincibility timer, 0 ends it */
    bool (*player_set_flashlight)(bool on);  /* game thread; calls the game's onFlashLight / offFlashLight */
    int32_t (*player_get_flashlight)(void);  /* any thread; 1 on, 0 off, -1 no player */

    /* --- Combat (API 1.3; check size before using) --- */
    NierFWCallbackId (*on_damage)(NierFWDamageCallback cb, void* user); /* remove with remove_callback */
    uint32_t (*player_get_target)(void);               /* any thread; locked-on target handle, 0 if not locked */
    bool (*entity_set_hp)(uint32_t handle, int32_t hp); /* game thread; clamped to 0..hp_max (enemies, NPCs, player) */

    /* --- Input, Pod, entities (API 1.4; check size before using) ---
       Virtual buttons: held on top of the real pad until released (first frame = a press). Holds, blocks and the Pod
       position are shared with Lua and cleared when scripts are reloaded. Any thread unless noted. */
    void (*player_hold)(uint32_t buttons, bool down); /* NIERFW_BUTTON_* bits */
    void (*player_release_all)(void);
    uint32_t (*player_held)(void);                    /* virtual buttons held */
    uint32_t (*player_buttons)(void);                 /* buttons the player really holds (also while blocked) */
    void (*player_block_buttons)(bool on);            /* the game ignores the real buttons (not movement) */
    bool (*player_buttons_blocked)(void);
    void (*player_block_movement)(bool on);           /* the game ignores the real movement input */
    bool (*player_movement_blocked)(void);
    bool (*pod_get)(int32_t pod, NierFWPodInfo* out); /* pod 0..2, -1 = active; false if no player / no such Pod */
    void (*pod_set_position)(float x, float y, float z); /* keeps the active Pod there every frame */
    void (*pod_clear_position)(void);
    bool (*pod_set_control)(bool on);                 /* game thread; the game's Pod move mode (character hidden) */
    int32_t (*pod_get_control)(void);                 /* 1 on, 0 off, -1 no player */
    bool (*entity_set_position)(uint32_t handle, const NierFWVec3* pos); /* game thread; the game's teleport for
                                                                            player characters, direct write otherwise */
    bool (*entity_set_invincible)(uint32_t handle, float seconds);       /* game thread; player characters and enemies */
    bool (*entity_get_invincible)(uint32_t handle, float* seconds);      /* false for other classes */

    /* --- Inventory, game text (API 1.5; check size before using) ---
       Strings are UTF-8; *_name / get_text return the full length (0 = none) and write at most buffer_size - 1
       bytes + NUL. Any thread unless noted. */
    int32_t (*inventory_count)(int32_t item_id);                   /* 0 if none, -1 if unavailable */
    bool (*inventory_add)(int32_t item_id, int32_t amount);        /* game thread; the game's MiscState.addItem,
                                                                      negative = remove, clamped to the item's max */
    uint32_t (*item_get_name)(int32_t item_id, char* buffer, uint32_t buffer_size); /* items, weapons, chips, programs */
    uint32_t (*get_text)(const char* key, char* buffer, uint32_t buffer_size);       /* any UI text by key */

    /* --- Model swap, spawning, raw game objects (API 1.6; check size before using) ---
       Same features as Lua's nier.set_model_override / clear_model_overrides / is_model_loaded / nier.spawn.
       Plugin rules are kept apart from Lua's: a script reload does not clear them. */
    void (*set_model_override)(uint32_t behavior, uint32_t visual, const uint32_t* extra, uint32_t extra_count); /* any thread;
                                                     spawns of `behavior` get the look `visual` once its models are loaded;
                                                     visual 0 removes the rule */
    void (*clear_model_overrides)(void);           /* the plugins' rules only */
    bool (*is_model_loaded)(uint32_t model);       /* any thread */
    uint32_t (*spawn)(const char* name, uint32_t model, uint32_t model2, const NierFWVec3* pos); /* game thread; new handle
                                                     or 0. EXPERIMENTAL (layout FROM AutomataMP) */
    uintptr_t (*script_function)(const char* name); /* native address of a game script function ("Pl0000.setPlayerFromNPC"),
                                                     0 if unknown; called as fn(object, args...) on the game thread */
    uintptr_t (*entity_get_behavior)(uint32_t handle); /* the entity's behavior object (Pl0000*, EmBase*...), 0 if none.
                                                     Raw game memory: read/write it with your own checks */
} NierFWFunctions;

typedef struct NierFWPluginInitParam {
    uint32_t api_version_major;
    uint32_t api_version_minor;
    void* plugin_module; /* HMODULE of the plugin */
    const NierFWFunctions* functions;
} NierFWPluginInitParam;

typedef bool (*NierFWPluginInitializeFn)(const NierFWPluginInitParam* param);
typedef void (*NierFWPluginRequiredVersionFn)(NierFWPluginVersion* out);

#ifdef __cplusplus
}
#endif

#endif /* NIERFRAMEWORK_API_H */
