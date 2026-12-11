// In-app Android Mod Menu v3.1 backend for D2R Mobile.
// Runs on the server tick (dm_modmenu_server_tick called from diag.c) and exposes
// thread-safe atomic controls called from JNI (jni_android.c).
//
// v3.1 fixes:
//  - Fixed God Mode / monster-loop freeze by using the verified 4-arg unit_align
//    (0x5bc810) from dm_rift.c.
//  - Fixed death-respawn softlock by never healing a dead player (mode 0 / 17 or HP <= 0).
//  - Fixed 1-tap Build Presets on fresh characters: auto-boosts level to 85 (with endgame
//    Str/Dex/Vit/Ene/HP/Mana floors) and grants/syncs preset skills + Teleport/BO via
//    0x7bf010 on BOTH server and client player units so skills appear immediately in the
//    skill tree and binding list.

#include "dm_modmenu.h"
#include "dm.h"
#if defined(__has_include) && __has_include("dm_port.h")
#include "dm_port.h"
#endif
#ifndef DA
#define DA(x) (x)
#endif
#include <stdatomic.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

// Standard D2R stat IDs (itemstatcost.txt)
enum {
    STAT_STRENGTH      = 0,
    STAT_ENERGY        = 1,
    STAT_DEXTERITY     = 2,
    STAT_VITALITY      = 3,
    STAT_STATPTS       = 4,
    STAT_SKILLPTS      = 5,
    STAT_HP            = 6,
    STAT_MAXHP         = 7,
    STAT_MANA          = 8,
    STAT_MAXMANA       = 9,
    STAT_STAMINA       = 10,
    STAT_MAXSTAMINA    = 11,
    STAT_LEVEL         = 12,
    STAT_EXPERIENCE    = 13,
    STAT_GOLD          = 14,
    STAT_ED_MAX        = 17,
    STAT_ED_MIN        = 18,
    STAT_MANA_REGEN    = 27,
    STAT_FIRE_RES      = 39,
    STAT_MAX_FIRE_RES  = 40,
    STAT_LTNG_RES      = 41,
    STAT_MAX_LTNG_RES  = 42,
    STAT_COLD_RES      = 43,
    STAT_MAX_COLD_RES  = 44,
    STAT_POIS_RES      = 45,
    STAT_MAX_POIS_RES  = 46,
    STAT_LIFE_LEECH    = 60,
    STAT_MANA_LEECH    = 62,
    STAT_DURABILITY    = 72,
    STAT_MAXDURABILITY = 73,
    STAT_MAXHP_PCT     = 76,
    STAT_MAXMANA_PCT   = 77,
    STAT_GOLD_FIND     = 79,
    STAT_MAGIC_FIND    = 80,
    STAT_ADD_XP        = 85,
    STAT_IAS           = 93,
    STAT_FRW           = 96,
    STAT_OSKILL        = 97,
    STAT_FHR           = 99,
    STAT_FCR           = 105,
    STAT_SINGLESKILL   = 107,
    STAT_AR_PCT        = 119,
    STAT_ALL_SKILLS    = 127,
    STAT_CRUSHING_BLOW = 136,
    STAT_DEADLY_STRIKE = 141,
    STAT_CBF           = 153,
    STAT_FIRE_MASTERY  = 329,
    STAT_LTNG_MASTERY  = 330,
    STAT_COLD_MASTERY  = 331,
    STAT_POIS_MASTERY  = 332,
    STAT_FIRE_PIERCE   = 333,
    STAT_LTNG_PIERCE   = 334,
    STAT_COLD_PIERCE   = 335,
    STAT_POIS_PIERCE   = 336,
};

enum {
    SKILL_TELEPORT       = 54,
    SKILL_BATTLE_ORDERS  = 149,
    SKILL_BATTLE_COMMAND = 155,
};

// Atomic settings written from UI thread, read on server tick
static _Atomic int g_god_mode      = 0;
static _Atomic int g_inf_mana      = 0;
static _Atomic int g_one_hit       = 0;
static _Atomic int g_xp_mul        = 1;
static _Atomic int g_gold_mul      = 1;
static _Atomic int g_speed_lvl     = 0;
static _Atomic int g_drop_lvl      = 0;
static _Atomic int g_grant_tp      = 0;
static _Atomic int g_grant_bo      = 0;
static _Atomic int g_all_skills    = 0;
static _Atomic int g_max_res       = 0;
static _Atomic int g_crit_mode     = 0;
static _Atomic int g_inf_dur       = 0;
static _Atomic int g_diff_lvl      = 0;
static _Atomic int g_player_class  = -1;
static _Atomic int g_active_build  = 0;
static _Atomic int g_in_game       = 0;

// Pending one-shot actions
static _Atomic int g_pending_stat_pts   = 0;
static _Atomic int g_pending_skill_pts  = 0;
static _Atomic int g_pending_gold       = 0;
static _Atomic int g_pending_heal       = 0;
static _Atomic int g_pending_ident_all  = 0;
static _Atomic int g_pending_pack       = 0;
static _Atomic int g_pending_warp       = 0;
static _Atomic int g_pending_spawn      = 0;
static _Atomic int g_pending_drop_build = 0;

// Delta tracking so toggling modifiers or switching builds cleanly restores original stats
static int g_applied_xp_pct     = -1;
static int g_applied_gold_pct   = -1;
static int g_applied_speed_lvl  = -1;
static int g_applied_mf         = -1;
static int g_applied_tp         = -1;
static int g_applied_bo         = -1;
static int g_applied_all_skills = -1;
static int g_applied_max_res    = -1;
static int g_applied_crit       = -1;
static int g_applied_build      = 0;
static uint32_t g_rng_state     = 0x5A17D27Bu;

// Drop-rate table backup (mirrors dm_custom.c's TreasureClassEx & ItemRatio scaling)
enum { TC_REC = 0x1e8, IR_REC = 0x44 };
static int g_applied_drop_lvl = 0;
static uint64_t g_tc_arr[4];
static uint64_t g_tc_n[4];
static int32_t *g_tc_nodrop_orig[4];
static uint64_t g_ir_arr[4];
static uint64_t g_ir_n[4];
static int32_t *g_ir_orig[4];

// Ring buffer of monster unit IDs already HP-scaled by Difficulty Tuner
enum { SCALED_CAP = 512 };
static uint32_t g_scaled_ids[SCALED_CAP];
static int g_scaled_head = 0;
static int g_scaled_diff_lvl = -1;

// ==================== 16 BUILD PRESETS (2 PER CLASS x 8 CLASSES) ====================
typedef struct {
    int8_t cls;          // 0=Ama, 1=Sor, 2=Nec, 3=Pal, 4=Bar, 5=Dru, 6=Asn, 7=Wlk
    int16_t skills[9];   // 0-terminated list of core skills + synergies to max to 20 (+5 bonus)
    int16_t all_sk, fcr, ias, frw, fhr;
    int16_t all_res, max_res, cbf;
    int16_t mana_reg, hp_pct, mp_pct, mf;
    int16_t ed_pct, cb, ds, ll, ml, ar_pct;
    int16_t fire_m, ltng_m, cold_m, pois_m;
    int16_t fire_p, ltng_p, cold_p, pois_p;
    int8_t grant_tp, grant_bo;
    const char *drops[12];
} build_preset_t;

static const build_preset_t k_builds[17] = {
    { -1, {0}, 0,0,0,0,0, 0,0,0, 0,0,0,0, 0,0,0,0,0,0, 0,0,0,0, 0,0,0,0, 0,0, {0} },

    // 1: Amazon - Lightning Javazon
    { 0, { 35, 24, 34, 14, 20, 33, 32, 0 },
      14, 65, 95, 65, 86,  95, 10, 1,  250, 60, 60, 180,
      0, 0, 0, 8, 8, 0,  0, 25, 0, 0,  0, 55, 0, 0,  1, 1,
      { "U:ama ", "U:ci3 ", "U:zvb ", "U:xtb ", "U:rin ", "U:amu ", "N:r31 ", "N:r06 ", "N:r30 ", 0 } },

    // 2: Amazon - Multishot / Strafe Bowazon
    { 0, { 12, 26, 22, 9, 23, 33, 32, 0 },
      10, 0, 120, 85, 86,  95, 10, 1,  150, 60, 40, 150,
      350, 35, 75, 12, 8, 200,  0, 0, 0, 0,  0, 0, 0, 0,  1, 1,
      { "U:6lw ", "U:usk ", "U:zvb ", "U:xtb ", "U:uvg ", "U:rin ", "U:amu ", "N:r01 ", "N:r12 ", "N:r14 ", "N:r28 ", 0 } },

    // 3: Sorceress - Blizzard Sorceress
    { 1, { 59, 45, 55, 39, 65, 42, 40, 54, 0 },
      16, 105, 0, 60, 86,  95, 10, 1,  300, 60, 60, 220,
      0, 0, 0, 0, 0, 0,  0, 0, 40, 0,  0, 0, 60, 0,  0, 1,
      { "U:obf ", "U:uhm ", "U:xea ", "U:ulc ", "U:tgl ", "U:xtb ", "U:rin ", "U:amu ", "U:cm1 ", 0 } },

    // 4: Sorceress - ES Nova Sorceress
    { 1, { 48, 42, 63, 43, 58, 37, 54, 0 },
      15, 105, 0, 60, 86,  95, 10, 1,  500, 40, 120, 180,
      0, 0, 0, 0, 0, 0,  0, 25, 0, 0,  0, 70, 0, 0,  0, 1,
      { "U:ci3 ", "U:xea ", "U:ulc ", "U:tgl ", "U:uvb ", "U:rin ", "U:amu ", "N:r30 ", "N:r23 ", "N:r30 ", "N:r24 ", 0 } },

    // 5: Necromancer - Summoner (Fishymancer)
    { 2, { 70, 69, 74, 66, 75, 89, 87, 68, 0 },
      18, 125, 0, 65, 86,  95, 10, 1,  300, 60, 60, 220,
      0, 0, 0, 0, 0, 0,  0, 0, 0, 0,  0, 0, 0, 0,  1, 1,
      { "U:9bw ", "U:nea ", "U:uap ", "U:ulc ", "U:tgl ", "U:uul ", "U:rin ", "U:amu ", "N:r31 ", "N:r06 ", "N:r30 ", 0 } },

    // 6: Necromancer - Poison Nova Necro
    { 2, { 92, 83, 73, 91, 74, 75, 68, 0 },
      16, 125, 0, 65, 86,  95, 10, 1,  300, 60, 60, 180,
      0, 0, 0, 0, 0, 0,  0, 0, 0, 35,  0, 0, 0, 65,  1, 1,
      { "U:7gw ", "U:nea ", "U:uap ", "U:ulc ", "U:xtb ", "U:rin ", "U:amu ", "N:r31 ", "N:r06 ", "N:r30 ", 0 } },

    // 7: Paladin - Blessed Hammer (Hammerdin)
    { 3, { 112, 113, 115, 108, 117, 0 },
      16, 125, 0, 65, 86,  95, 15, 1,  300, 75, 75, 220,
      0, 0, 0, 0, 0, 0,  0, 0, 0, 0,  0, 0, 0, 0,  1, 1,
      { "U:7dg ", "U:pa9 ", "U:uap ", "U:ulc ", "U:tgl ", "U:xtb ", "U:rin ", "U:amu ", "N:r18 ", "N:r26 ", "N:r21 ", "N:r10 " } },

    // 8: Paladin - FoH / Smiter Hybrid
    { 3, { 121, 101, 123, 117, 97, 122, 0 },
      14, 125, 75, 65, 86,  95, 15, 1,  300, 75, 75, 180,
      150, 75, 50, 12, 0, 150,  0, 20, 0, 0,  0, 35, 0, 0,  1, 1,
      { "U:7ws ", "U:pa9 ", "U:uap ", "U:ulc ", "U:uvg ", "U:xhb ", "U:rin ", "U:amu ", "N:r31 ", "N:r06 ", "N:r30 ", 0 } },

    // 9: Barbarian - War Cry (Singer Barb)
    { 4, { 154, 146, 137, 130, 149, 155, 142, 153, 0 },
      16, 105, 0, 65, 86,  95, 10, 1,  500, 60, 100, 250,
      0, 0, 0, 0, 0, 0,  0, 0, 0, 0,  0, 0, 0, 0,  1, 0,
      { "U:7dg ", "U:baa ", "U:ulc ", "U:tgl ", "U:xtb ", "U:rin ", "U:amu ", "N:r18 ", "N:r26 ", "N:r21 ", "N:r10 ", 0 } },

    // 10: Barbarian - Whirlwind / Berserk Barb
    { 4, { 151, 127, 152, 149, 155, 145, 153, 142, 0 },
      10, 0, 100, 75, 86,  95, 10, 1,  150, 60, 40, 180,
      400, 65, 85, 15, 10, 250,  0, 0, 0, 0,  0, 0, 0, 0,  1, 0,
      { "U:baa ", "U:umc ", "U:uvg ", "U:xhb ", "U:rin ", "U:amu ", "N:r05 ", "N:r03 ", "N:r28 ", "N:r23 ", "N:r08 ", 0 } },

    // 11: Druid - Wind Druid (Tornado / Hurricane)
    { 5, { 245, 250, 235, 240, 226, 247, 0 },
      16, 99, 0, 65, 86,  95, 10, 1,  300, 75, 75, 200,
      0, 0, 0, 0, 0, 0,  0, 0, 25, 0,  0, 0, 35, 0,  1, 1,
      { "U:7dg ", "U:dra ", "U:ulc ", "U:tgl ", "U:xtb ", "U:rin ", "U:amu ", "N:r18 ", "N:r26 ", "N:r21 ", "N:r10 ", 0 } },

    // 12: Druid - Fire Druid (Fissure / Armageddon)
    { 5, { 234, 249, 244, 229, 225, 226, 247, 0 },
      16, 99, 0, 65, 86,  95, 10, 1,  300, 75, 75, 180,
      0, 0, 0, 0, 0, 0,  35, 0, 0, 0,  60, 0, 0, 0,  1, 1,
      { "U:dre ", "U:ulc ", "U:tgl ", "U:xtb ", "U:rin ", "U:amu ", "N:r04 ", "N:r21 ", "N:r26 ", "N:r31 ", "N:r30 ", 0 } },

    // 13: Assassin - Lightning Trapsin
    { 6, { 271, 276, 261, 256, 267, 273, 264, 263, 0 },
      16, 102, 65, 75, 86,  95, 10, 1,  300, 60, 60, 200,
      0, 0, 0, 0, 0, 0,  0, 25, 0, 0,  0, 55, 0, 0,  1, 1,
      { "U:9tw ", "U:ci3 ", "U:ulc ", "U:tgl ", "U:xtb ", "U:rin ", "U:amu ", "N:r31 ", "N:r06 ", "N:r30 ", 0 } },

    // 14: Assassin - Phoenix Strike (Mosaic Style)
    { 6, { 280, 269, 274, 259, 255, 267, 263, 264, 0 },
      14, 65, 100, 75, 86,  95, 10, 1,  250, 60, 60, 180,
      200, 60, 50, 15, 10, 200,  35, 35, 35, 0,  45, 45, 45, 0,  1, 1,
      { "U:9tw ", "U:ci3 ", "U:ulc ", "U:xhb ", "U:rin ", "U:amu ", "N:r23 ", "N:r25 ", "N:r11 ", "N:r31 ", "N:r30 ", 0 } },

    // 15: Warlock - Echoing Strike / Hex Purge
    { 7, { 388, 389, 392, 385, 386, 384, 374, 377, 390 },
      14, 125, 85, 65, 86,  95, 10, 1,  300, 60, 60, 200,
      250, 40, 65, 12, 8, 200,  0, 0, 0, 0,  0, 0, 0, 0,  1, 1,
      { "U:72h ", "U:wac ", "U:uap ", "U:ulc ", "U:utb ", "U:rin ", "U:amu ", "N:r31 ", "N:r06 ", "N:r30 ", 0 } },

    // 16: Warlock - Apocalypse / Blood Boil Fire
    { 7, { 401, 398, 394, 380, 378, 379, 376, 386, 0 },
      16, 125, 0, 65, 86,  95, 10, 1,  400, 75, 75, 200,
      0, 0, 0, 0, 0, 0,  40, 0, 0, 0,  60, 0, 0, 0,  1, 1,
      { "U:7di ", "U:wae ", "U:6ws ", "U:ulc ", "U:utb ", "U:rin ", "U:amu ", "N:r31 ", "N:r06 ", "N:r30 ", 0 } },
};

// 48-item pool for True 3x Random Uniques
static const char *const k_random_uniques[48] = {
    "uap ", "ci3 ", "uhm ", "ci2 ", "baa ", "dra ", "dre ", "usk ",
    "xea ", "uui ", "uar ", "xrs ", "pa9 ", "nea ", "uit ", "xsh ",
    "ulc ", "umc ", "zvb ", "ztb ", "uvg ", "umg ", "mgl ", "tgl ",
    "xtb ", "xhb ", "uvb ", "utb ", "ama ", "obf ", "7gw ", "9bw ",
    "9tw ", "7cr ", "7wa ", "7gd ", "6lw ", "6ws ", "7s8 ", "7wc ",
    "7gm ", "7dg ", "rin ", "amu ", "cm1 ", "cm2 ", "cm3 ", "jew "
};

static inline uint32_t next_rng(uint32_t salt) {
    uint32_t x = g_rng_state ^ salt;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    g_rng_state = x ? x : 0x5A17D27Bu;
    return g_rng_state;
}

static inline uint64_t rd64(uint64_t addr) {
    return *(volatile uint64_t *)(uintptr_t)addr;
}

static inline int gs_layer(uint8_t *b, uint64_t u, int stat, int layer) {
    return ((int (*)(uint64_t, int, int))(uintptr_t)(b + DA(0x5b9290)))(u, stat, layer);
}

static inline int gs(uint8_t *b, uint64_t u, int stat) {
    return gs_layer(b, u, stat, 0);
}

static inline void ss_layer(uint8_t *b, uint64_t u, int stat, int val, int layer) {
    ((void (*)(uint64_t, int, int, int))(uintptr_t)(b + DA(0x5bc1f0)))(u, stat, val, layer);
}

static inline void ss(uint8_t *b, uint64_t u, int stat, int val) {
    ss_layer(b, u, stat, val, 0);
}

static inline void add_stat_delta(uint8_t *b, uint64_t unit, int stat, int delta) {
    if (!unit || !delta) return;
    int cur = gs(b, unit, stat);
    int next = cur + delta;
    if (next < 0) next = 0;
    ss(b, unit, stat, next);
}

static inline void add_stat_layer_delta(uint8_t *b, uint64_t unit, int stat, int layer, int delta) {
    if (!unit || !delta) return;
    int cur = gs_layer(b, unit, stat, layer);
    int next = cur + delta;
    if (next < 0) next = 0;
    ss_layer(b, unit, stat, next, layer);
}

static inline uint64_t get_client_player(uint8_t *b, uint64_t server_player) {
    uint32_t cid = *(volatile uint32_t *)(uintptr_t)(b + DA(0x2d20e4c));
    if (!cid) return 0;
    uint64_t cpl = ((uint64_t (*)(uint32_t))(uintptr_t)(b + DA(0x45f9d0)))(cid);
    if (!cpl || cpl == server_player) return 0;
    if (*(volatile uint32_t *)(uintptr_t)cpl != 0) return 0; // must be player unit (type 0)
    return cpl;
}

// Ensure skill exists on unit's skill linked list [unit+0x100] using the game's
// no-point-cost add-skill function 0x7bf010 (verified in dm_freetp.c) and set its level.
static void set_unit_skill_level(uint8_t *b, uint64_t unit, int skill_id, int level) {
    if (!unit || skill_id <= 0) return;
    uint64_t sl = rd64(unit + 0x100);
    if (!sl) return;
    uint64_t found = 0;
    for (uint64_t nd = rd64(sl), k = 0; nd && k < 512; nd = rd64(nd + 8), k++) {
        uint64_t r = rd64(nd);
        if (r && *(int16_t *)(uintptr_t)r == skill_id && *(int32_t *)(uintptr_t)(nd + 0x44) == -1) {
            found = nd;
            break;
        }
    }
    if (!found && level > 0) {
        found = ((uint64_t (*)(uint64_t, int))(uintptr_t)(b + DA(0x7bf010)))(unit, skill_id);
    }
    if (found) {
        *(int32_t *)(uintptr_t)(found + 0x38) = level;
    }
}

// Verified 4-argument unit_align from dm_rift.c:1013-1016 (0 = hostile, non-zero = friendly ally/merc)
static int is_friendly_unit(uint8_t *b, uint64_t u) {
    uint64_t sl = rd64(u + 0x88);
    if (!sl || !(*(uint32_t *)(uintptr_t)(sl + 0x1c) & 0x80000000u)) return 0;
    for (int pass = 0; pass < 2; pass++) {
        for (uint64_t n = rd64(sl + (pass ? 0xd8 : 0xd0)), k = 0; n && k < 512; n = rd64(n + 0x68), k++) {
            if (*(uint32_t *)(uintptr_t)(n + 0x20) == 0x69) {
                return ((int (*)(int, uint64_t, int, int))(uintptr_t)(b + DA(0x5bc810)))(
                    *(uint8_t *)(uintptr_t)(u + 0x1bd), n, 0xac, 0) != 0;
            }
        }
    }
    return 0;
}

static int scaled_seen(uint32_t id) {
    for (int i = 0; i < SCALED_CAP; i++) {
        if (g_scaled_ids[i] == id) return 1;
    }
    g_scaled_ids[g_scaled_head] = id;
    g_scaled_head = (g_scaled_head + 1) % SCALED_CAP;
    return 0;
}

static uint64_t game_tables(uint8_t *b, uint64_t G) {
    return rd64((uint64_t)(uintptr_t)(b + DA(0x2d64a18) + (uint64_t)(*(uint8_t *)(uintptr_t)(G + 0x106)) * 16));
}

static void drop_item_code(uint8_t *b, uint64_t G, uint64_t player, const char *code4, int quality) {
    uint32_t c = 0x20202020u;
    size_t len = strlen(code4);
    if (len > 4) len = 4;
    memcpy(&c, code4, len);
    ((uint64_t (*)(uint64_t, uint64_t, uint32_t, int))(uintptr_t)(b + DA(0x7c0b20)))(G, player, c, quality);
}

static void drop_item_ilvl(uint8_t *b, uint64_t G, uint64_t player, const char *code4, int quality, int ilvl) {
    uint64_t T = game_tables(b, G);
    uint64_t ix = T ? rd64(T + 0x258) : 0;
    uint64_t ar = ix ? rd64(ix) : 0;
    uint64_t cnt = ix ? rd64(ix + 8) : 0;
    uint32_t code = 0x20202020u;
    size_t len = strlen(code4);
    if (len > 4) len = 4;
    memcpy(&code, code4, len);

    int cls = -1;
    for (uint64_t k = 0; ar && k < cnt; k++) {
        if (*(uint32_t *)(uintptr_t)(ar + k * 8) == code) {
            cls = *(int32_t *)(uintptr_t)(ar + k * 8 + 4);
            break;
        }
    }
    if (cls < 0) {
        drop_item_code(b, G, player, code4, quality);
        return;
    }

    int32_t p0[2] = { 0, 0 }, p1[2] = { 0, 0 };
    ((void (*)(uint64_t, int32_t *))(uintptr_t)(b + DA(0x5c84f0)))(player, p0);
    uint64_t pth = rd64(player + 0x38);
    uint64_t room0 = pth ? rd64(pth + 0x20) : 0;
    uint64_t room = ((uint64_t (*)(uint64_t, uint64_t, int32_t *, int32_t *, int))(uintptr_t)(b + DA(0x6529e0)))(G, room0, p0, p1, 1);
    if (!room) return;

    uint8_t prm[0xd8];
    memset(prm, 0, sizeof prm);
    *(uint64_t *)(prm + 0x00) = player;
    *(uint64_t *)(prm + 0x10) = G;
    *(int32_t  *)(prm + 0x18) = ilvl;
    *(int32_t  *)(prm + 0x20) = cls;
    *(int32_t  *)(prm + 0x24) = 3;
    *(int32_t  *)(prm + 0x28) = p1[0];
    *(int32_t  *)(prm + 0x2c) = p1[1];
    *(uint64_t *)(prm + 0x30) = room;
    *(uint16_t *)(prm + 0x38) = 1;
    *(uint16_t *)(prm + 0x3a) = *(uint16_t *)(uintptr_t)(G + 0x128);
    *(int32_t  *)(prm + 0x40) = quality;
    ((uint64_t (*)(uint64_t, void *, int))(uintptr_t)(b + DA(0x656780)))(G, prm, 0);
}

static void spawn_monster_near(uint8_t *b, uint64_t G, uint64_t player, int cls, int count) {
    uint64_t pth = rd64(player + 0x38);
    if (!pth) return;
    uint64_t room = rd64(pth + 0x20);
    if (!room) return;
    int px = *(int32_t *)(uintptr_t)(pth + 0x02) & 0xffff;
    int py = *(int32_t *)(uintptr_t)(pth + 0x06) & 0xffff;
    for (int i = 0; i < count; i++) {
        int32_t pos[2] = { px + 4 + (i % 3) * 2, py + 4 + (i / 3) * 2 };
        uint64_t out_room = 0;
        ((void (*)(uint64_t, uint64_t, int32_t *, int, int, uint64_t *, int, int))(uintptr_t)(b + DA(0x7160d0)))(
            G, room, pos, 3, 0x400, &out_room, 4, 100);
        if (!out_room) out_room = room;
        ((uint64_t (*)(uint64_t, uint64_t, int, int, int, int, int, int, int))(uintptr_t)(b + DA(0x7ce630)))(
            G, out_room, 1, cls, pos[0], pos[1], 1, 0, 0x10);
    }
}

static void ensure_endgame_floor(uint8_t *b, uint64_t unit) {
    if (!unit) return;
    if (gs(b, unit, STAT_LEVEL) < 85) {
        ss(b, unit, STAT_LEVEL, 85);
        ss(b, unit, STAT_EXPERIENCE, 1097270785); // canonical D2R Lv 85 XP
    }
    if (gs(b, unit, STAT_STRENGTH) < 160) ss(b, unit, STAT_STRENGTH, 160);
    if (gs(b, unit, STAT_DEXTERITY) < 140) ss(b, unit, STAT_DEXTERITY, 140);
    if (gs(b, unit, STAT_VITALITY) < 300) ss(b, unit, STAT_VITALITY, 300);
    if (gs(b, unit, STAT_ENERGY) < 80) ss(b, unit, STAT_ENERGY, 80);
    if (gs(b, unit, STAT_MAXHP) < (1200 << 8)) ss(b, unit, STAT_MAXHP, 1200 << 8);
    if (gs(b, unit, STAT_MAXMANA) < (600 << 8)) ss(b, unit, STAT_MAXMANA, 600 << 8);
}

static void apply_build_to_unit(uint8_t *b, uint64_t unit, int bid, int sign) {
    if (!unit || bid < 1 || bid > 16) return;
    const build_preset_t *p = &k_builds[bid];

    if (sign > 0) ensure_endgame_floor(b, unit);

    add_stat_delta(b, unit, STAT_ALL_SKILLS,   sign * p->all_sk);
    add_stat_delta(b, unit, STAT_FCR,          sign * p->fcr);
    add_stat_delta(b, unit, STAT_IAS,          sign * p->ias);
    add_stat_delta(b, unit, STAT_FRW,          sign * p->frw);
    add_stat_delta(b, unit, STAT_FHR,          sign * p->fhr);
    add_stat_delta(b, unit, STAT_FIRE_RES,     sign * p->all_res);
    add_stat_delta(b, unit, STAT_LTNG_RES,     sign * p->all_res);
    add_stat_delta(b, unit, STAT_COLD_RES,     sign * p->all_res);
    add_stat_delta(b, unit, STAT_POIS_RES,     sign * p->all_res);
    add_stat_delta(b, unit, STAT_MAX_FIRE_RES, sign * p->max_res);
    add_stat_delta(b, unit, STAT_MAX_LTNG_RES, sign * p->max_res);
    add_stat_delta(b, unit, STAT_MAX_COLD_RES, sign * p->max_res);
    add_stat_delta(b, unit, STAT_MAX_POIS_RES, sign * p->max_res);
    add_stat_delta(b, unit, STAT_CBF,          sign * p->cbf);
    add_stat_delta(b, unit, STAT_MANA_REGEN,   sign * p->mana_reg);
    add_stat_delta(b, unit, STAT_MAXHP_PCT,    sign * p->hp_pct);
    add_stat_delta(b, unit, STAT_MAXMANA_PCT,  sign * p->mp_pct);
    add_stat_delta(b, unit, STAT_MAGIC_FIND,   sign * p->mf);
    add_stat_delta(b, unit, STAT_ED_MAX,       sign * p->ed_pct);
    add_stat_delta(b, unit, STAT_ED_MIN,       sign * p->ed_pct);
    add_stat_delta(b, unit, STAT_CRUSHING_BLOW,sign * p->cb);
    add_stat_delta(b, unit, STAT_DEADLY_STRIKE,sign * p->ds);
    add_stat_delta(b, unit, STAT_LIFE_LEECH,   sign * p->ll);
    add_stat_delta(b, unit, STAT_MANA_LEECH,   sign * p->ml);
    add_stat_delta(b, unit, STAT_AR_PCT,       sign * p->ar_pct);
    add_stat_delta(b, unit, STAT_FIRE_MASTERY, sign * p->fire_m);
    add_stat_delta(b, unit, STAT_LTNG_MASTERY, sign * p->ltng_m);
    add_stat_delta(b, unit, STAT_COLD_MASTERY, sign * p->cold_m);
    add_stat_delta(b, unit, STAT_POIS_MASTERY, sign * p->pois_m);
    add_stat_delta(b, unit, STAT_FIRE_PIERCE,  sign * p->fire_p);
    add_stat_delta(b, unit, STAT_LTNG_PIERCE,  sign * p->ltng_p);
    add_stat_delta(b, unit, STAT_COLD_PIERCE,  sign * p->cold_p);
    add_stat_delta(b, unit, STAT_POIS_PIERCE,  sign * p->pois_p);

    if (p->grant_tp) {
        add_stat_layer_delta(b, unit, STAT_OSKILL, SKILL_TELEPORT, sign * 1);
        if (sign > 0) set_unit_skill_level(b, unit, SKILL_TELEPORT, 1);
    }
    if (p->grant_bo) {
        add_stat_layer_delta(b, unit, STAT_OSKILL, SKILL_BATTLE_ORDERS, sign * 6);
        add_stat_layer_delta(b, unit, STAT_OSKILL, SKILL_BATTLE_COMMAND, sign * 6);
        if (sign > 0) {
            set_unit_skill_level(b, unit, SKILL_BATTLE_ORDERS, 6);
            set_unit_skill_level(b, unit, SKILL_BATTLE_COMMAND, 6);
        }
    }

    for (int i = 0; i < 9 && p->skills[i] > 0; i++) {
        add_stat_layer_delta(b, unit, STAT_SINGLESKILL, p->skills[i], sign * 5);
        if (sign > 0) set_unit_skill_level(b, unit, p->skills[i], 20);
    }
}

static void apply_build_stats(uint8_t *b, uint64_t player, int bid, int sign) {
    apply_build_to_unit(b, player, bid, sign);
    uint64_t cpl = get_client_player(b, player);
    if (cpl) apply_build_to_unit(b, cpl, bid, sign);
}

static uint64_t tc_table(uint8_t *b, int v, uint64_t *n) {
    uint64_t t = rd64((uint64_t)(uintptr_t)(b + DA(0x2d64a18) + (uint64_t)v * 16));
    if (!t) return 0;
    *n = rd64(t + 0x1040);
    uint64_t a = rd64(t + 0x1038);
    return a && *n > 0 && *n < 4096 ? a : 0;
}

static uint64_t ir_table(uint8_t *b, int v, uint64_t *n) {
    uint64_t t = rd64((uint64_t)(uintptr_t)(b + DA(0x2d64a18) + (uint64_t)v * 16));
    if (!t) return 0;
    *n = rd64(t + 0x14d0);
    uint64_t a = rd64(t + 0x14c8);
    return a && *n > 0 && *n < 64 ? a : 0;
}

static void drop_backup(uint8_t *b) {
    for (int v = 1; v <= 3; v++) {
        uint64_t n = 0, a = tc_table(b, v, &n);
        if (a && (!g_tc_nodrop_orig[v] || g_tc_arr[v] != a || g_tc_n[v] != n)) {
            free(g_tc_nodrop_orig[v]);
            g_tc_nodrop_orig[v] = (int32_t *)malloc(n * sizeof(int32_t));
            if (g_tc_nodrop_orig[v]) {
                for (uint64_t i = 0; i < n; i++)
                    g_tc_nodrop_orig[v][i] = *(int32_t *)(uintptr_t)(a + i * TC_REC + 0x1c);
                g_tc_arr[v] = a;
                g_tc_n[v] = n;
            }
        }
        uint64_t in = 0, ia = ir_table(b, v, &in);
        if (ia && (!g_ir_orig[v] || g_ir_arr[v] != ia || g_ir_n[v] != in)) {
            free(g_ir_orig[v]);
            g_ir_orig[v] = (int32_t *)malloc(in * 4 * sizeof(int32_t));
            if (g_ir_orig[v]) {
                static const int roff[4] = { 0, 0x10, 0x20, 0x30 };
                for (uint64_t i = 0; i < in; i++)
                    for (int k = 0; k < 4; k++)
                        g_ir_orig[v][i * 4 + k] = *(int32_t *)(uintptr_t)(ia + i * IR_REC + roff[k]);
                g_ir_arr[v] = ia;
                g_ir_n[v] = in;
            }
        }
    }
}

static void drop_restore(uint8_t *b) {
    static const int roff[4] = { 0, 0x10, 0x20, 0x30 };
    for (int v = 1; v <= 3; v++) {
        uint64_t tn = 0, ta = tc_table(b, v, &tn);
        if (ta && g_tc_nodrop_orig[v] && ta == g_tc_arr[v] && tn == g_tc_n[v]) {
            for (uint64_t i = 0; i < tn; i++)
                *(int32_t *)(uintptr_t)(ta + i * TC_REC + 0x1c) = g_tc_nodrop_orig[v][i];
        }
        uint64_t in = 0, ia = ir_table(b, v, &in);
        if (ia && g_ir_orig[v] && ia == g_ir_arr[v] && in == g_ir_n[v]) {
            for (uint64_t i = 0; i < in; i++)
                for (int k = 0; k < 4; k++)
                    *(int32_t *)(uintptr_t)(ia + i * IR_REC + roff[k]) = g_ir_orig[v][i * 4 + k];
        }
    }
}

static void drop_apply(uint8_t *b, int level) {
    static const int mults[5]  = { 1, 5, 10, 25, 100 };
    static const int nd_div[5] = { 1, 2, 4,  8,  16  };
    static const int roff[4]   = { 0, 0x10, 0x20, 0x30 };
    if (level <= 0 || level > 4) { drop_restore(b); return; }
    drop_backup(b);
    int m = mults[level], nd = nd_div[level];
    for (int v = 1; v <= 3; v++) {
        uint64_t in = 0, ia = ir_table(b, v, &in);
        if (ia && g_ir_orig[v] && ia == g_ir_arr[v] && in == g_ir_n[v]) {
            for (uint64_t i = 0; i < in; i++) {
                for (int k = 0; k < 4; k++) {
                    int32_t orig = g_ir_orig[v][i * 4 + k];
                    int32_t scaled = orig > 1 ? (orig + m / 2) / m : orig;
                    *(int32_t *)(uintptr_t)(ia + i * IR_REC + roff[k]) = scaled > 1 ? scaled : 1;
                }
            }
        }
        uint64_t tn = 0, ta = tc_table(b, v, &tn);
        if (ta && g_tc_nodrop_orig[v] && ta == g_tc_arr[v] && tn == g_tc_n[v]) {
            for (uint64_t i = 0; i < tn; i++) {
                int32_t orig_nd = g_tc_nodrop_orig[v][i];
                if (orig_nd <= 0) continue;
                int32_t q = (orig_nd + nd / 2) / nd;
                *(int32_t *)(uintptr_t)(ta + i * TC_REC + 0x1c) = q > 0 ? q : 1;
            }
        }
    }
}

void dm_modmenu_set(int key, int value) {
    switch (key) {
        case DM_MOD_GOD_MODE:     atomic_store(&g_god_mode, value != 0); break;
        case DM_MOD_INF_MANA:     atomic_store(&g_inf_mana, value != 0); break;
        case DM_MOD_ONE_HIT:      atomic_store(&g_one_hit, value != 0); break;
        case DM_MOD_XP_MUL:       atomic_store(&g_xp_mul, value < 1 ? 1 : (value > 100 ? 100 : value)); break;
        case DM_MOD_GOLD_MUL:     atomic_store(&g_gold_mul, value < 1 ? 1 : (value > 100 ? 100 : value)); break;
        case DM_MOD_SPEED_LVL:    atomic_store(&g_speed_lvl, value < 0 ? 0 : (value > 3 ? 3 : value)); break;
        case DM_MOD_DROP_LVL:     atomic_store(&g_drop_lvl, value < 0 ? 0 : (value > 4 ? 4 : value)); break;
        case DM_MOD_GRANT_TP:     atomic_store(&g_grant_tp, value != 0); break;
        case DM_MOD_GRANT_BO:     atomic_store(&g_grant_bo, value != 0); break;
        case DM_MOD_ALL_SKILLS:   atomic_store(&g_all_skills, value < 0 ? 0 : (value > 20 ? 20 : value)); break;
        case DM_MOD_MAX_RES:      atomic_store(&g_max_res, value != 0); break;
        case DM_MOD_CRIT_MODE:    atomic_store(&g_crit_mode, value != 0); break;
        case DM_MOD_INF_DUR:      atomic_store(&g_inf_dur, value != 0); break;
        case DM_MOD_DIFF_LVL:     atomic_store(&g_diff_lvl, value < 0 ? 0 : (value > 3 ? 3 : value)); break;
        case DM_MOD_ACTIVE_BUILD: atomic_store(&g_active_build, value < 0 ? 0 : (value > 16 ? 16 : value)); break;
        default: break;
    }
}

int dm_modmenu_get(int key) {
    switch (key) {
        case DM_MOD_GOD_MODE:     return atomic_load(&g_god_mode);
        case DM_MOD_INF_MANA:     return atomic_load(&g_inf_mana);
        case DM_MOD_ONE_HIT:      return atomic_load(&g_one_hit);
        case DM_MOD_XP_MUL:       return atomic_load(&g_xp_mul);
        case DM_MOD_GOLD_MUL:     return atomic_load(&g_gold_mul);
        case DM_MOD_SPEED_LVL:    return atomic_load(&g_speed_lvl);
        case DM_MOD_DROP_LVL:     return atomic_load(&g_drop_lvl);
        case DM_MOD_GRANT_TP:     return atomic_load(&g_grant_tp);
        case DM_MOD_GRANT_BO:     return atomic_load(&g_grant_bo);
        case DM_MOD_ALL_SKILLS:   return atomic_load(&g_all_skills);
        case DM_MOD_MAX_RES:      return atomic_load(&g_max_res);
        case DM_MOD_CRIT_MODE:    return atomic_load(&g_crit_mode);
        case DM_MOD_INF_DUR:      return atomic_load(&g_inf_dur);
        case DM_MOD_DIFF_LVL:     return atomic_load(&g_diff_lvl);
        case DM_MOD_PLAYER_CLASS: return atomic_load(&g_player_class);
        case DM_MOD_ACTIVE_BUILD: return atomic_load(&g_active_build);
        default: return 0;
    }
}

void dm_modmenu_action(int action) {
    if (action >= DM_MOD_ACT_SPAWN_BASE) {
        atomic_store(&g_pending_spawn, action - DM_MOD_ACT_SPAWN_BASE);
        return;
    }
    if (action >= DM_MOD_ACT_DROP_BUILD && action <= DM_MOD_ACT_DROP_BUILD + 16) {
        atomic_store(&g_pending_drop_build, action - DM_MOD_ACT_DROP_BUILD);
        return;
    }
    if (action >= DM_MOD_ACT_WARP_BASE && action < DM_MOD_ACT_WARP_BASE + 256) {
        atomic_store(&g_pending_warp, action - DM_MOD_ACT_WARP_BASE);
        return;
    }
    switch (action) {
        case DM_MOD_ACT_STAT_PTS:   atomic_fetch_add(&g_pending_stat_pts, 10); break;
        case DM_MOD_ACT_SKILL_PTS:  atomic_fetch_add(&g_pending_skill_pts, 5); break;
        case DM_MOD_ACT_GOLD_100K:  atomic_fetch_add(&g_pending_gold, 100000); break;
        case DM_MOD_ACT_FULL_HEAL:  atomic_store(&g_pending_heal, 1); break;
        case DM_MOD_ACT_IDENT_ALL:  atomic_store(&g_pending_ident_all, 1); break;
        case DM_MOD_ACT_PACK_ENIGMA:
        case DM_MOD_ACT_PACK_SPIRIT:
        case DM_MOD_ACT_PACK_INSIGHT:
        case DM_MOD_ACT_PACK_INFINITY:
        case DM_MOD_ACT_PACK_RESPEC:
        case DM_MOD_ACT_DROP_UNIQUES:
            atomic_store(&g_pending_pack, action);
            break;
        case DM_MOD_ACT_RESET_ALL:
            atomic_store(&g_god_mode, 0);
            atomic_store(&g_inf_mana, 0);
            atomic_store(&g_one_hit, 0);
            atomic_store(&g_xp_mul, 1);
            atomic_store(&g_gold_mul, 1);
            atomic_store(&g_speed_lvl, 0);
            atomic_store(&g_drop_lvl, 0);
            atomic_store(&g_grant_tp, 0);
            atomic_store(&g_grant_bo, 0);
            atomic_store(&g_all_skills, 0);
            atomic_store(&g_max_res, 0);
            atomic_store(&g_crit_mode, 0);
            atomic_store(&g_inf_dur, 0);
            atomic_store(&g_diff_lvl, 0);
            atomic_store(&g_active_build, 0);
            break;
        default: break;
    }
}

int dm_modmenu_in_game(void) {
    return atomic_load(&g_in_game);
}

void dm_modmenu_server_tick(uint8_t *b, uint64_t G, uint64_t player) {
    if (!b) return;
    if (!G || !player) {
        atomic_store(&g_in_game, 0);
        atomic_store(&g_player_class, -1);
        if (g_applied_drop_lvl != 0) { drop_restore(b); g_applied_drop_lvl = 0; }
        g_applied_xp_pct = -1;
        g_applied_gold_pct = -1;
        g_applied_speed_lvl = -1;
        g_applied_mf = -1;
        g_applied_tp = -1;
        g_applied_bo = -1;
        g_applied_all_skills = -1;
        g_applied_max_res = -1;
        g_applied_crit = -1;
        g_applied_build = 0;
        memset(g_scaled_ids, 0, sizeof g_scaled_ids);
        g_scaled_head = 0;
        g_scaled_diff_lvl = -1;
        return;
    }

    atomic_store(&g_in_game, 1);
    int pcls = (int)(*(volatile uint32_t *)(uintptr_t)(player + 4));
    atomic_store(&g_player_class, (pcls >= 0 && pcls <= 7) ? pcls : 0);
    uint32_t tq = *(volatile uint32_t *)(uintptr_t)(G + 0x170);
    uint32_t pmode = *(volatile uint32_t *)(uintptr_t)(player + 0xc);
    int alive = (pmode != 0 && pmode != 17 && gs(b, player, STAT_HP) > 0);

    // 1. One-tap Build Preset switching (boosts Lv 85 floor, syncs skills to server & client)
    int want_build = atomic_load(&g_active_build);
    if (want_build != g_applied_build) {
        if (g_applied_build > 0) apply_build_stats(b, player, g_applied_build, -1);
        if (want_build > 0) {
            apply_build_stats(b, player, want_build, +1);
            if (alive) atomic_store(&g_pending_heal, 1);
            LOG("modmenu: applied build preset #%d (player class %d)", want_build, pcls);
        }
        g_applied_build = want_build;
    }

    // 2. Quick Warp
    int warp_lv = atomic_exchange(&g_pending_warp, 0);
    if (warp_lv > 0 && alive) {
        LOG("modmenu: warping player to level %d", warp_lv);
        ((void (*)(uint64_t, uint64_t, int, int))(uintptr_t)(b + DA(0x634000)))(G, player, warp_lv, 11);
        return;
    }

    // 3. Sandbox Boss / Mob Spawner
    int spawn_cls = atomic_exchange(&g_pending_spawn, 0);
    if (spawn_cls > 0 && alive) {
        int count = (spawn_cls == 391) ? 5 : 1;
        spawn_monster_near(b, G, player, spawn_cls, count);
        LOG("modmenu: spawned class %d x%d", spawn_cls, count);
    }

    // 4. Optional Drop Build Signature Gear (ilvl 99 uniques)
    int drop_bid = atomic_exchange(&g_pending_drop_build, 0);
    if (drop_bid >= 1 && drop_bid <= 16) {
        const build_preset_t *bp = &k_builds[drop_bid];
        for (int i = 0; i < 12 && bp->drops[i]; i++) {
            const char *spec = bp->drops[i];
            if (spec[0] == 'U' && spec[1] == ':') {
                drop_item_ilvl(b, G, player, spec + 2, 7, 99);
            } else if (spec[0] == 'N' && spec[1] == ':') {
                drop_item_code(b, G, player, spec + 2, 2);
            }
        }
        LOG("modmenu: dropped signature ilvl-99 gear for build #%d", drop_bid);
    }

    // 5. Starter Packs, Respec Token & True 3x Random Uniques (ilvl 99)
    int pack = atomic_exchange(&g_pending_pack, 0);
    if (pack == DM_MOD_ACT_PACK_ENIGMA) {
        drop_item_code(b, G, player, "r31", 2);
        drop_item_code(b, G, player, "r06", 2);
        drop_item_code(b, G, player, "r30", 2);
    } else if (pack == DM_MOD_ACT_PACK_SPIRIT) {
        drop_item_code(b, G, player, "r07", 2);
        drop_item_code(b, G, player, "r10", 2);
        drop_item_code(b, G, player, "r09", 2);
        drop_item_code(b, G, player, "r11", 2);
    } else if (pack == DM_MOD_ACT_PACK_INSIGHT) {
        drop_item_code(b, G, player, "r08", 2);
        drop_item_code(b, G, player, "r03", 2);
        drop_item_code(b, G, player, "r07", 2);
        drop_item_code(b, G, player, "r12", 2);
    } else if (pack == DM_MOD_ACT_PACK_INFINITY) {
        drop_item_code(b, G, player, "r30", 2);
        drop_item_code(b, G, player, "r23", 2);
        drop_item_code(b, G, player, "r30", 2);
        drop_item_code(b, G, player, "r24", 2);
    } else if (pack == DM_MOD_ACT_PACK_RESPEC) {
        drop_item_code(b, G, player, "toa", 2);
    } else if (pack == DM_MOD_ACT_DROP_UNIQUES) {
        int picked[3] = { -1, -1, -1 };
        for (int i = 0; i < 3; i++) {
            int idx = (int)(next_rng(tq + (uint32_t)i * 7919u) % 48u);
            while (idx == picked[0] || idx == picked[1]) idx = (idx + 1) % 48;
            picked[i] = idx;
            drop_item_ilvl(b, G, player, k_random_uniques[idx], 7, 99);
        }
    }

    // 6. Identify All Inventory + Auto-Repair Equipped Gear
    int do_ident = atomic_exchange(&g_pending_ident_all, 0);
    int do_dur   = atomic_load(&g_inf_dur) && (tq % 25 == 0);
    if (do_ident || do_dur) {
        uint64_t inv = rd64(player + 0x90);
        if (inv && *(volatile uint32_t *)(uintptr_t)inv == 0x01020304) {
            for (uint64_t it = rd64(inv + 0x10), k = 0; it && k < 512; k++) {
                uint64_t d = rd64(it + 0x10);
                if (!d) break;
                uint32_t mode = *(volatile uint32_t *)(uintptr_t)(it + 0xc);
                if (do_ident && mode == 0) {
                    uint32_t flags = *(volatile uint32_t *)(uintptr_t)(d + 0x18);
                    if (!(flags & 0x10)) {
                        ((int (*)(uint64_t, uint64_t, uint64_t))(uintptr_t)(b + DA(0x78acf0)))(G, player, it);
                    }
                }
                if (do_dur && mode == 1) {
                    int mx = gs(b, it, STAT_MAXDURABILITY);
                    if (mx > 0 && gs(b, it, STAT_DURABILITY) < mx) {
                        ss(b, it, STAT_DURABILITY, mx);
                    }
                }
                it = rd64(d + 0xb0);
            }
        }
    }

    // 7. God Mode, Full Heal, Infinite Mana (ONLY while alive so death respawn works cleanly)
    int god  = atomic_load(&g_god_mode);
    int mana = atomic_load(&g_inf_mana);
    int ohk  = atomic_load(&g_one_hit);
    int diff = atomic_load(&g_diff_lvl);
    if (diff != g_scaled_diff_lvl) {
        memset(g_scaled_ids, 0, sizeof g_scaled_ids);
        g_scaled_head = 0;
        g_scaled_diff_lvl = diff;
    }

    int want_heal = atomic_exchange(&g_pending_heal, 0);
    if (alive && (god || want_heal)) {
        int max_hp = gs(b, player, STAT_MAXHP);
        if (max_hp > 0 && gs(b, player, STAT_HP) < max_hp) ss(b, player, STAT_HP, max_hp);
        int max_st = gs(b, player, STAT_MAXSTAMINA);
        if (max_st > 0 && gs(b, player, STAT_STAMINA) < max_st) ss(b, player, STAT_STAMINA, max_st);
        if (want_heal) {
            int max_mp = gs(b, player, STAT_MAXMANA);
            if (max_mp > 0 && gs(b, player, STAT_MANA) < max_mp) ss(b, player, STAT_MANA, max_mp);
        }
    }
    if (alive && mana) {
        int max_mp = gs(b, player, STAT_MAXMANA);
        if (max_mp > 0 && gs(b, player, STAT_MANA) < max_mp) ss(b, player, STAT_MANA, max_mp);
    }

    // 8. Monster loop (every 5 ticks): Ally heal, 1-Hit Kill, Difficulty Tuner
    if ((god || ohk || diff > 0) && (tq % 5 == 0)) {
        static const int diff_num[4] = { 1, 1, 2, 4 };
        static const int diff_den[4] = { 1, 2, 1, 1 };
        for (int bucket = 0; bucket < 128; bucket++) {
            uint64_t u = rd64(G + 0x2630 + 8 * (uint64_t)bucket);
            for (int k = 0; u && k < 4096; k++) {
                uint32_t mode = *(volatile uint32_t *)(uintptr_t)(u + 0xc);
                if (mode != 0 && mode != 12) {
                    int friendly = is_friendly_unit(b, u);
                    if (friendly && god) {
                        int mhp = gs(b, u, STAT_MAXHP);
                        if (mhp > 0 && gs(b, u, STAT_HP) < mhp) ss(b, u, STAT_HP, mhp);
                    } else if (!friendly) {
                        if (ohk) {
                            if (gs(b, u, STAT_HP) > 256) ss(b, u, STAT_HP, 256);
                        } else if (diff > 0) {
                            uint32_t uid = *(volatile uint32_t *)(uintptr_t)(u + 8);
                            if (!scaled_seen(uid)) {
                                int mhp = gs(b, u, STAT_MAXHP);
                                int chp = gs(b, u, STAT_HP);
                                if (mhp > 256 && chp == mhp) {
                                    long long nhp = (long long)mhp * diff_num[diff] / diff_den[diff];
                                    if (nhp < 256) nhp = 256;
                                    if (nhp > 0x70000000LL) nhp = 0x70000000LL;
                                    ss(b, u, STAT_MAXHP, (int)nhp);
                                    ss(b, u, STAT_HP, (int)nhp);
                                }
                            }
                        }
                    }
                }
                u = rd64(u + 0x158);
            }
        }
    }

    // 9. Delta-applied player modifiers
    int xp_mul = atomic_load(&g_xp_mul);
    int want_xp_pct = (xp_mul > 1) ? (xp_mul - 1) * 100 : 0;
    if (g_applied_xp_pct < 0) g_applied_xp_pct = 0;
    if (want_xp_pct != g_applied_xp_pct) {
        add_stat_delta(b, player, STAT_ADD_XP, want_xp_pct - g_applied_xp_pct);
        g_applied_xp_pct = want_xp_pct;
    }

    int gold_mul = atomic_load(&g_gold_mul);
    int want_gold_pct = (gold_mul > 1) ? (gold_mul - 1) * 100 : 0;
    if (g_applied_gold_pct < 0) g_applied_gold_pct = 0;
    if (want_gold_pct != g_applied_gold_pct) {
        add_stat_delta(b, player, STAT_GOLD_FIND, want_gold_pct - g_applied_gold_pct);
        g_applied_gold_pct = want_gold_pct;
    }

    static const int spd_bonus[4] = { 0, 50, 100, 200 };
    int spd_lvl = atomic_load(&g_speed_lvl);
    if (spd_lvl < 0 || spd_lvl > 3) spd_lvl = 0;
    if (g_applied_speed_lvl < 0) g_applied_speed_lvl = 0;
    if (spd_lvl != g_applied_speed_lvl) {
        int delta = spd_bonus[spd_lvl] - spd_bonus[g_applied_speed_lvl];
        add_stat_delta(b, player, STAT_FRW, delta);
        add_stat_delta(b, player, STAT_IAS, delta);
        add_stat_delta(b, player, STAT_FCR, delta);
        g_applied_speed_lvl = spd_lvl;
    }

    static const int mf_bonus[5] = { 0, 200, 400, 800, 1500 };
    int drop_lvl = atomic_load(&g_drop_lvl);
    if (drop_lvl < 0 || drop_lvl > 4) drop_lvl = 0;
    if (drop_lvl != g_applied_drop_lvl) {
        drop_apply(b, drop_lvl);
        g_applied_drop_lvl = drop_lvl;
    }
    if (g_applied_mf < 0) g_applied_mf = 0;
    if (mf_bonus[drop_lvl] != g_applied_mf) {
        add_stat_delta(b, player, STAT_MAGIC_FIND, mf_bonus[drop_lvl] - g_applied_mf);
        g_applied_mf = mf_bonus[drop_lvl];
    }

    int want_tp = atomic_load(&g_grant_tp) ? 1 : 0;
    if (g_applied_tp < 0) g_applied_tp = 0;
    if (want_tp != g_applied_tp) {
        add_stat_layer_delta(b, player, STAT_OSKILL, SKILL_TELEPORT, want_tp - g_applied_tp);
        if (want_tp) {
            set_unit_skill_level(b, player, SKILL_TELEPORT, 1);
            uint64_t cpl = get_client_player(b, player);
            if (cpl) set_unit_skill_level(b, cpl, SKILL_TELEPORT, 1);
        }
        g_applied_tp = want_tp;
    }

    int want_bo = atomic_load(&g_grant_bo) ? 6 : 0;
    if (g_applied_bo < 0) g_applied_bo = 0;
    if (want_bo != g_applied_bo) {
        add_stat_layer_delta(b, player, STAT_OSKILL, SKILL_BATTLE_ORDERS, want_bo - g_applied_bo);
        add_stat_layer_delta(b, player, STAT_OSKILL, SKILL_BATTLE_COMMAND, want_bo - g_applied_bo);
        if (want_bo) {
            set_unit_skill_level(b, player, SKILL_BATTLE_ORDERS, 6);
            set_unit_skill_level(b, player, SKILL_BATTLE_COMMAND, 6);
            uint64_t cpl = get_client_player(b, player);
            if (cpl) {
                set_unit_skill_level(b, cpl, SKILL_BATTLE_ORDERS, 6);
                set_unit_skill_level(b, cpl, SKILL_BATTLE_COMMAND, 6);
            }
        }
        g_applied_bo = want_bo;
    }

    int want_all_sk = atomic_load(&g_all_skills);
    if (g_applied_all_skills < 0) g_applied_all_skills = 0;
    if (want_all_sk != g_applied_all_skills) {
        add_stat_delta(b, player, STAT_ALL_SKILLS, want_all_sk - g_applied_all_skills);
        g_applied_all_skills = want_all_sk;
    }

    int want_res = atomic_load(&g_max_res) ? 1 : 0;
    if (g_applied_max_res < 0) g_applied_max_res = 0;
    if (want_res != g_applied_max_res) {
        int rd = (want_res - g_applied_max_res) * 95;
        int md = (want_res - g_applied_max_res) * 20;
        add_stat_delta(b, player, STAT_FIRE_RES, rd);
        add_stat_delta(b, player, STAT_LTNG_RES, rd);
        add_stat_delta(b, player, STAT_COLD_RES, rd);
        add_stat_delta(b, player, STAT_POIS_RES, rd);
        add_stat_delta(b, player, STAT_MAX_FIRE_RES, md);
        add_stat_delta(b, player, STAT_MAX_LTNG_RES, md);
        add_stat_delta(b, player, STAT_MAX_COLD_RES, md);
        add_stat_delta(b, player, STAT_MAX_POIS_RES, md);
        g_applied_max_res = want_res;
    }

    int want_crit = atomic_load(&g_crit_mode) ? 100 : 0;
    if (g_applied_crit < 0) g_applied_crit = 0;
    if (want_crit != g_applied_crit) {
        int cd = want_crit - g_applied_crit;
        add_stat_delta(b, player, STAT_CRUSHING_BLOW, cd);
        add_stat_delta(b, player, STAT_DEADLY_STRIKE, cd);
        g_applied_crit = want_crit;
    }

    // 10. One-shot stat / skill / gold grants
    int add_stat = atomic_exchange(&g_pending_stat_pts, 0);
    if (add_stat > 0) {
        int cur = gs(b, player, STAT_STATPTS);
        int next = cur + add_stat;
        if (next > 1000) next = 1000;
        ss(b, player, STAT_STATPTS, next);
    }

    int add_skill = atomic_exchange(&g_pending_skill_pts, 0);
    if (add_skill > 0) {
        int cur = gs(b, player, STAT_SKILLPTS);
        int next = cur + add_skill;
        if (next > 250) next = 250;
        ss(b, player, STAT_SKILLPTS, next);
    }

    int add_gold = atomic_exchange(&g_pending_gold, 0);
    if (add_gold > 0) {
        int cur = gs(b, player, STAT_GOLD);
        int next = cur + add_gold;
        if (next > 990000) next = 990000;
        ss(b, player, STAT_GOLD, next);
    }
}
