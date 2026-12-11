// D2R Mobile Android Mod Menu v2 backend (Story & Fun-Build Sandbox).
// Compatible with both v2.3.5 (r45, direct offsets) and v2.3.7+ (r46, dm_port.h DA()).
#include "dm_modmenu.h"
#if defined(__has_include) && __has_include("dm_port.h")
#include "dm_port.h"
#else
#define DA(x) (x)
#endif
#include "hle.h"
#include <stdatomic.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

// Standard D2R stat IDs (itemstatcost.txt)
enum {
    STAT_STATPTS       = 4,
    STAT_NEWSKILLS     = 5,
    STAT_HP            = 6,
    STAT_MAXHP         = 7,
    STAT_MANA          = 8,
    STAT_MAXMANA       = 9,
    STAT_STAMINA       = 10,
    STAT_MAXSTAMINA    = 11,
    STAT_LEVEL         = 12,
    STAT_GOLD          = 14,
    STAT_GOLDBANK      = 15,
    STAT_FIRERES       = 39,
    STAT_MAXFIRERES    = 40,
    STAT_LIGHTRES      = 41,
    STAT_MAXLIGHTRES   = 42,
    STAT_COLDRES       = 43,
    STAT_MAXCOLDRES    = 44,
    STAT_POISONRES     = 45,
    STAT_MAXPOISONRES  = 46,
    STAT_DURABILITY    = 72,
    STAT_MAXDURABILITY = 73,
    STAT_GOLDBONUS     = 79,
    STAT_MAGICBONUS    = 80,
    STAT_ADDEXPERIENCE = 85,
    STAT_IAS           = 93,
    STAT_FRW           = 96,
    STAT_OSKILL        = 97,   // item_nonclassskill (layer = skill ID)
    STAT_FCR           = 105,
    STAT_ALLSKILLS     = 127,  // item_allskills
    STAT_CRUSHINGBLOW  = 136,
    STAT_DEADLYSTRIKE  = 141,
};

enum {
    SKILL_TELEPORT      = 54,
    SKILL_BATTLE_ORDERS = 149,
};

// Atomic state shared between Android UI thread (JNI) and game server thread
static _Atomic int g_god_mode;
static _Atomic int g_inf_mana;
static _Atomic int g_one_hit;
static _Atomic int g_xp_mul = 1;
static _Atomic int g_gold_mul = 1;
static _Atomic int g_speed_lvl;
static _Atomic int g_drop_lvl;
static _Atomic int g_grant_tp;
static _Atomic int g_grant_bo;
static _Atomic int g_all_skills;
static _Atomic int g_max_res;
static _Atomic int g_crit_mode;
static _Atomic int g_inf_dur;
static _Atomic int g_diff_lvl;

static _Atomic int g_pending_stat_pts;
static _Atomic int g_pending_skill_pts;
static _Atomic int g_pending_gold;
static _Atomic int g_pending_heal;
static _Atomic int g_pending_ident_all;
static _Atomic int g_pending_pack;
static _Atomic int g_pending_warp;
static _Atomic int g_pending_spawn;
static _Atomic int g_in_game;

// Server-thread bookkeeping for clean stat & drop-table restoration
static int g_applied_xp_pct = -1;
static int g_applied_gold_pct = -1;
static int g_applied_speed_lvl = -1;
static int g_applied_mf = -1;
static int g_applied_drop_lvl = 0;
static int g_applied_tp = -1;
static int g_applied_bo = -1;
static int g_applied_all_skills = -1;
static int g_applied_max_res = -1;
static int g_applied_crit = -1;

// Ring buffer of monster unit IDs already scaled by Difficulty Tuner
static uint32_t g_scaled_ids[512];
static int g_scaled_head;
static int g_scaled_diff_lvl = -1;

// Drop table snapshot/restore (ItemRatio & TreasureClass NoDrop)
#define RATIO_REC 0x44
#define TC_REC    0x50
static uint8_t *g_ratio_orig[4];
static uint64_t g_ratio_n[4];
static int32_t *g_tc_nodrop_orig[4];
static uint64_t g_tc_arr[4];
static uint64_t g_tc_n[4];
static int g_drop_snap_ready;

static inline uint64_t rd64(uint64_t a) {
    return a ? *(volatile uint64_t *)(uintptr_t)a : 0;
}

static inline int gs(uint8_t *b, uint64_t u, int st) {
    return ((int (*)(uint64_t, int, int))(uintptr_t)(b + DA(0x5b9290)))(u, st, 0);
}

static inline void ss_layer(uint8_t *b, uint64_t u, int st, int v, int layer) {
    ((void (*)(uint64_t, int, int, int))(uintptr_t)(b + DA(0x5bc1f0)))(u, st, v, layer);
}

static inline void ss(uint8_t *b, uint64_t u, int st, int v) {
    ss_layer(b, u, st, v, 0);
}

static int is_friendly_unit(uint8_t *b, uint64_t u) {
    uint64_t sl = rd64(u + 0x88);
    if (!sl || !(*(volatile uint32_t *)(uintptr_t)(sl + 0x1c) & 0x80000000u)) return 0;
    for (int pass = 0; pass < 2; pass++) {
        for (uint64_t n = rd64(sl + (pass ? 0xd8 : 0xd0)), k = 0; n && k < 512; n = rd64(n + 0x68), k++) {
            if (*(volatile uint32_t *)(uintptr_t)(n + 0x20) == 0x69) {
                return ((int (*)(int, uint64_t, int, int))(uintptr_t)(b + DA(0x5bc810)))(
                    *(volatile uint8_t *)(uintptr_t)(u + 0x1bd), n, 0xac, 0);
            }
        }
    }
    return 0;
}

static void drop_item_code(uint8_t *b, uint64_t G, uint64_t player, const char *code, int quality) {
    uint32_t c = 0x20202020;
    size_t len = strlen(code);
    if (len > 4) len = 4;
    memcpy(&c, code, len);
    ((uint64_t (*)(uint64_t, uint64_t, uint32_t, int))(uintptr_t)(b + DA(0x7c0b20)))(G, player, c, quality);
}

static void spawn_monster_near(uint8_t *b, uint64_t G, uint64_t player, int cls, int count) {
    uint64_t path = rd64(player + 0x38);
    uint64_t room = path ? rd64(path + 0x20) : 0;
    if (!path || !room) return;
    int px = *(volatile uint16_t *)(uintptr_t)(path + 2);
    int py = *(volatile uint16_t *)(uintptr_t)(path + 6);
    static const int offsets[5][2] = { { 6, 0 }, { -6, 0 }, { 0, 6 }, { 0, -6 }, { 5, 5 } };
    for (int i = 0; i < count && i < 5; i++) {
        int32_t pos[2] = { px + offsets[i][0], py + offsets[i][1] };
        uint64_t rr = 0;
        ((void (*)(uint64_t, uint64_t, int32_t *, int, int, uint64_t *, int, int))(uintptr_t)(b + DA(0x7160d0)))(
            G, room, pos, 3, 0x400, &rr, 4, 100);
        if (rr) {
            ((uint64_t (*)(uint64_t, uint64_t, int, int, int, int, int, int, uint64_t))(uintptr_t)(b + DA(0x7ce630)))(
                G, rr, 1, cls, pos[0], pos[1], 1, 0, 0x10);
        }
    }
}

static int scaled_seen(uint32_t id) {
    for (int i = 0; i < 512; i++) if (g_scaled_ids[i] == id) return 1;
    g_scaled_ids[g_scaled_head++ & 511] = id;
    return 0;
}

static uint64_t ratio_table(uint8_t *b, int ver, uint64_t *n) {
    uint64_t t = *(uint64_t *)(uintptr_t)(b + DA(0x2d64a18) + (uint64_t)ver * 16);
    if (!t) { *n = 0; return 0; }
    *n = *(uint64_t *)(uintptr_t)(t + 0x16c8);
    return *(uint64_t *)(uintptr_t)(t + 0x16c0);
}

static uint64_t tc_table(uint8_t *b, int ver, uint64_t *n) {
    uint64_t t = *(uint64_t *)(uintptr_t)(b + DA(0x2d64a18) + (uint64_t)ver * 16);
    if (!t) { *n = 0; return 0; }
    *n = *(uint64_t *)(uintptr_t)(t + 0xdb8);
    return *(uint64_t *)(uintptr_t)(t + 0xdb0);
}

static int drop_snapshot(uint8_t *b) {
    if (g_drop_snap_ready) return 1;
    int any = 0;
    for (int v = 1; v <= 3; v++) {
        uint64_t n = 0, r = ratio_table(b, v, &n);
        if (r && n) {
            g_ratio_orig[v] = (uint8_t *)malloc((size_t)(n * RATIO_REC));
            if (!g_ratio_orig[v]) return 0;
            memcpy(g_ratio_orig[v], (const void *)(uintptr_t)r, (size_t)(n * RATIO_REC));
            g_ratio_n[v] = n;
            any = 1;
        }
        uint64_t tn = 0, ta = tc_table(b, v, &tn);
        if (ta && tn) {
            g_tc_nodrop_orig[v] = (int32_t *)malloc((size_t)(tn * sizeof(int32_t)));
            if (!g_tc_nodrop_orig[v]) return 0;
            g_tc_arr[v] = ta;
            g_tc_n[v] = tn;
            for (uint64_t i = 0; i < tn; i++) {
                g_tc_nodrop_orig[v][i] = *(int32_t *)(uintptr_t)(ta + i * TC_REC + 0x1c);
            }
        }
    }
    if (!any) return 0;
    g_drop_snap_ready = 1;
    return 1;
}

static void drop_restore(uint8_t *b) {
    if (!g_drop_snap_ready) return;
    for (int v = 1; v <= 3; v++) {
        uint64_t n = 0, r = ratio_table(b, v, &n);
        if (r && g_ratio_orig[v] && n == g_ratio_n[v]) {
            memcpy((void *)(uintptr_t)r, g_ratio_orig[v], (size_t)(n * RATIO_REC));
        }
        uint64_t tn = 0, ta = tc_table(b, v, &tn);
        if (ta && g_tc_nodrop_orig[v] && ta == g_tc_arr[v] && tn == g_tc_n[v]) {
            for (uint64_t i = 0; i < tn; i++) {
                *(int32_t *)(uintptr_t)(ta + i * TC_REC + 0x1c) = g_tc_nodrop_orig[v][i];
            }
        }
    }
}

static void drop_apply(uint8_t *b, int lvl) {
    if (!drop_snapshot(b)) return;
    if (lvl <= 0) { drop_restore(b); return; }
    static const int unique_mul[5] = { 1, 5, 10, 25, 100 };
    static const int set_mul[5]    = { 1, 3,  6, 15,  50 };
    static const int nodrop_div[5] = { 1, 5, 10, 25, 100 };
    if (lvl > 4) lvl = 4;
    int um = unique_mul[lvl], sm = set_mul[lvl], nd = nodrop_div[lvl];

    for (int v = 1; v <= 3; v++) {
        uint64_t n = 0, r = ratio_table(b, v, &n);
        if (r && g_ratio_orig[v] && n == g_ratio_n[v]) {
            for (uint64_t i = 0; i < n; i++) {
                const int32_t *o = (const int32_t *)(g_ratio_orig[v] + i * RATIO_REC);
                int32_t *d = (int32_t *)(uintptr_t)(r + i * RATIO_REC);
                d[0] = o[0] / um > 0 ? o[0] / um : 1;
                d[1] = o[1] * um;
                d[2] = o[2] / um > 0 ? o[2] / um : 1;
                d[6] = o[6] / sm > 0 ? o[6] / sm : 1;
                d[7] = o[7] * sm;
                d[8] = o[8] / sm > 0 ? o[8] / sm : 1;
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
        case DM_MOD_GOD_MODE:   atomic_store(&g_god_mode, value != 0); break;
        case DM_MOD_INF_MANA:   atomic_store(&g_inf_mana, value != 0); break;
        case DM_MOD_ONE_HIT:    atomic_store(&g_one_hit, value != 0); break;
        case DM_MOD_XP_MUL:     atomic_store(&g_xp_mul, value < 1 ? 1 : (value > 100 ? 100 : value)); break;
        case DM_MOD_GOLD_MUL:   atomic_store(&g_gold_mul, value < 1 ? 1 : (value > 100 ? 100 : value)); break;
        case DM_MOD_SPEED_LVL:  atomic_store(&g_speed_lvl, value < 0 ? 0 : (value > 3 ? 3 : value)); break;
        case DM_MOD_DROP_LVL:   atomic_store(&g_drop_lvl, value < 0 ? 0 : (value > 4 ? 4 : value)); break;
        case DM_MOD_GRANT_TP:   atomic_store(&g_grant_tp, value != 0); break;
        case DM_MOD_GRANT_BO:   atomic_store(&g_grant_bo, value != 0); break;
        case DM_MOD_ALL_SKILLS: atomic_store(&g_all_skills, value < 0 ? 0 : (value > 20 ? 20 : value)); break;
        case DM_MOD_MAX_RES:    atomic_store(&g_max_res, value != 0); break;
        case DM_MOD_CRIT_MODE:  atomic_store(&g_crit_mode, value != 0); break;
        case DM_MOD_INF_DUR:    atomic_store(&g_inf_dur, value != 0); break;
        case DM_MOD_DIFF_LVL:   atomic_store(&g_diff_lvl, value < 0 ? 0 : (value > 3 ? 3 : value)); break;
        default: break;
    }
}

int dm_modmenu_get(int key) {
    switch (key) {
        case DM_MOD_GOD_MODE:   return atomic_load(&g_god_mode);
        case DM_MOD_INF_MANA:   return atomic_load(&g_inf_mana);
        case DM_MOD_ONE_HIT:    return atomic_load(&g_one_hit);
        case DM_MOD_XP_MUL:     return atomic_load(&g_xp_mul);
        case DM_MOD_GOLD_MUL:   return atomic_load(&g_gold_mul);
        case DM_MOD_SPEED_LVL:  return atomic_load(&g_speed_lvl);
        case DM_MOD_DROP_LVL:   return atomic_load(&g_drop_lvl);
        case DM_MOD_GRANT_TP:   return atomic_load(&g_grant_tp);
        case DM_MOD_GRANT_BO:   return atomic_load(&g_grant_bo);
        case DM_MOD_ALL_SKILLS: return atomic_load(&g_all_skills);
        case DM_MOD_MAX_RES:    return atomic_load(&g_max_res);
        case DM_MOD_CRIT_MODE:  return atomic_load(&g_crit_mode);
        case DM_MOD_INF_DUR:    return atomic_load(&g_inf_dur);
        case DM_MOD_DIFF_LVL:   return atomic_load(&g_diff_lvl);
        default: return 0;
    }
}

void dm_modmenu_action(int action) {
    if (action >= DM_MOD_ACT_SPAWN_BASE) {
        atomic_store(&g_pending_spawn, action - DM_MOD_ACT_SPAWN_BASE);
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
        memset(g_scaled_ids, 0, sizeof g_scaled_ids);
        g_scaled_head = 0;
        g_scaled_diff_lvl = -1;
        return;
    }

    atomic_store(&g_in_game, 1);
    uint32_t tq = *(volatile uint32_t *)(uintptr_t)(G + 0x170);

    // 1. Quick Warp
    int warp_lv = atomic_exchange(&g_pending_warp, 0);
    if (warp_lv > 0) {
        LOG("modmenu: warping player to level %d", warp_lv);
        ((void (*)(uint64_t, uint64_t, int, int))(uintptr_t)(b + DA(0x634000)))(G, player, warp_lv, 11);
        return;
    }

    // 2. Sandbox Boss / Mob Spawner
    int spawn_cls = atomic_exchange(&g_pending_spawn, 0);
    if (spawn_cls > 0) {
        int count = (spawn_cls == 391) ? 5 : 1; // 5 Hell Bovines or 1 Boss
        spawn_monster_near(b, G, player, spawn_cls, count);
        LOG("modmenu: spawned class %d x%d", spawn_cls, count);
    }

    // 3. Build Starter Packs & Respec Token
    int pack = atomic_exchange(&g_pending_pack, 0);
    if (pack == DM_MOD_ACT_PACK_ENIGMA) {
        drop_item_code(b, G, player, "r31", 2); // Jah
        drop_item_code(b, G, player, "r06", 2); // Ith
        drop_item_code(b, G, player, "r30", 2); // Ber
    } else if (pack == DM_MOD_ACT_PACK_SPIRIT) {
        drop_item_code(b, G, player, "r07", 2); // Tal
        drop_item_code(b, G, player, "r10", 2); // Thul
        drop_item_code(b, G, player, "r09", 2); // Ort
        drop_item_code(b, G, player, "r11", 2); // Amn
    } else if (pack == DM_MOD_ACT_PACK_INSIGHT) {
        drop_item_code(b, G, player, "r08", 2); // Ral
        drop_item_code(b, G, player, "r03", 2); // Tir
        drop_item_code(b, G, player, "r07", 2); // Tal
        drop_item_code(b, G, player, "r12", 2); // Sol
    } else if (pack == DM_MOD_ACT_PACK_INFINITY) {
        drop_item_code(b, G, player, "r30", 2); // Ber
        drop_item_code(b, G, player, "r23", 2); // Mal
        drop_item_code(b, G, player, "r30", 2); // Ber
        drop_item_code(b, G, player, "r24", 2); // Ist
    } else if (pack == DM_MOD_ACT_PACK_RESPEC) {
        drop_item_code(b, G, player, "toa", 2); // Token of Absolution
    } else if (pack == DM_MOD_ACT_DROP_UNIQUES) {
        drop_item_code(b, G, player, "rin", 7); // Unique Ring
        drop_item_code(b, G, player, "amu", 7); // Unique Amulet
        drop_item_code(b, G, player, "cm1", 7); // Unique Small Charm
    }

    // 4. Identify All Inventory + Auto-Repair Equipped Gear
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

    // 5. God Mode, Full Heal, Infinite Mana
    int god  = atomic_load(&g_god_mode);
    int mana = atomic_load(&g_inf_mana);
    int ohk  = atomic_load(&g_one_hit);
    int diff = atomic_load(&g_diff_lvl);
    if (diff != g_scaled_diff_lvl) {
        memset(g_scaled_ids, 0, sizeof g_scaled_ids);
        g_scaled_head = 0;
        g_scaled_diff_lvl = diff;
    }

    if (god || atomic_exchange(&g_pending_heal, 0)) {
        int max_hp = gs(b, player, STAT_MAXHP);
        if (max_hp > 0 && gs(b, player, STAT_HP) < max_hp) ss(b, player, STAT_HP, max_hp);
        int max_st = gs(b, player, STAT_MAXSTAMINA);
        if (max_st > 0 && gs(b, player, STAT_STAMINA) < max_st) ss(b, player, STAT_STAMINA, max_st);
        if (!god) {
            int max_mp = gs(b, player, STAT_MAXMANA);
            if (max_mp > 0 && gs(b, player, STAT_MANA) < max_mp) ss(b, player, STAT_MANA, max_mp);
        }
    }
    if (mana) {
        int max_mp = gs(b, player, STAT_MAXMANA);
        if (max_mp > 0 && gs(b, player, STAT_MANA) < max_mp) ss(b, player, STAT_MANA, max_mp);
    }

    // 6. Monster loop (every 5 ticks): Ally heal, 1-Hit Kill, Difficulty Tuner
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

    // 7. Instant Grants: Stat Points, Skill Points, Gold
    int add_stat = atomic_exchange(&g_pending_stat_pts, 0);
    if (add_stat > 0) {
        int nxt = gs(b, player, STAT_STATPTS) + add_stat;
        if (nxt > 1000) nxt = 1000;
        ss(b, player, STAT_STATPTS, nxt);
    }
    int add_skill = atomic_exchange(&g_pending_skill_pts, 0);
    if (add_skill > 0) {
        int nxt = gs(b, player, STAT_NEWSKILLS) + add_skill;
        if (nxt > 255) nxt = 255;
        ss(b, player, STAT_NEWSKILLS, nxt);
    }
    int add_gold = atomic_exchange(&g_pending_gold, 0);
    if (add_gold > 0) {
        int lvl = gs(b, player, STAT_LEVEL);
        if (lvl < 1) lvl = 1;
        int cur_gold = gs(b, player, STAT_GOLD);
        int room = lvl * 10000 - cur_gold;
        if (room > 0) {
            int put = add_gold < room ? add_gold : room;
            ss(b, player, STAT_GOLD, cur_gold + put);
            add_gold -= put;
        }
        if (add_gold > 0) {
            int cur_bank = gs(b, player, STAT_GOLDBANK);
            int broom = 2500000 - cur_bank;
            if (broom > 0) {
                int put = add_gold < broom ? add_gold : broom;
                ss(b, player, STAT_GOLDBANK, cur_bank + put);
            }
        }
    }

    // 8. Build-Enhancing Base Stats (Oskills, +All Skills, Resists, Crits, Multipliers)
    int tp = atomic_load(&g_grant_tp);
    if (tp != g_applied_tp) {
        ss_layer(b, player, STAT_OSKILL, tp ? 1 : 0, SKILL_TELEPORT);
        g_applied_tp = tp;
    }
    int bo = atomic_load(&g_grant_bo);
    if (bo != g_applied_bo) {
        ss_layer(b, player, STAT_OSKILL, bo ? 5 : 0, SKILL_BATTLE_ORDERS);
        g_applied_bo = bo;
    }
    int ask = atomic_load(&g_all_skills);
    if (ask != g_applied_all_skills) {
        ss(b, player, STAT_ALLSKILLS, ask);
        g_applied_all_skills = ask;
    }
    int mres = atomic_load(&g_max_res);
    if (mres != g_applied_max_res) {
        int r = mres ? 200 : 0, cap = mres ? 20 : 0;
        ss(b, player, STAT_FIRERES, r);    ss(b, player, STAT_MAXFIRERES, cap);
        ss(b, player, STAT_LIGHTRES, r);   ss(b, player, STAT_MAXLIGHTRES, cap);
        ss(b, player, STAT_COLDRES, r);    ss(b, player, STAT_MAXCOLDRES, cap);
        ss(b, player, STAT_POISONRES, r);  ss(b, player, STAT_MAXPOISONRES, cap);
        g_applied_max_res = mres;
    }
    int crit = atomic_load(&g_crit_mode);
    if (crit != g_applied_crit) {
        ss(b, player, STAT_CRUSHINGBLOW, crit ? 100 : 0);
        ss(b, player, STAT_DEADLYSTRIKE, crit ? 100 : 0);
        g_applied_crit = crit;
    }

    int want_xp_pct = (atomic_load(&g_xp_mul) - 1) * 100;
    if (want_xp_pct != g_applied_xp_pct) {
        ss(b, player, STAT_ADDEXPERIENCE, want_xp_pct);
        g_applied_xp_pct = want_xp_pct;
    }
    int want_gold_pct = (atomic_load(&g_gold_mul) - 1) * 100;
    if (want_gold_pct != g_applied_gold_pct) {
        ss(b, player, STAT_GOLDBONUS, want_gold_pct);
        g_applied_gold_pct = want_gold_pct;
    }

    int speed_lvl = atomic_load(&g_speed_lvl);
    if (speed_lvl != g_applied_speed_lvl) {
        static const int frw[4] = { 0, 50, 120, 220 };
        static const int ias[4] = { 0, 40,  90, 160 };
        static const int fcr[4] = { 0, 40,  90, 160 };
        ss(b, player, STAT_FRW, frw[speed_lvl]);
        ss(b, player, STAT_IAS, ias[speed_lvl]);
        ss(b, player, STAT_FCR, fcr[speed_lvl]);
        g_applied_speed_lvl = speed_lvl;
    }

    int drop_lvl = atomic_load(&g_drop_lvl);
    static const int mf_bonus[5] = { 0, 300, 750, 1500, 5000 };
    int want_mf = mf_bonus[drop_lvl];
    if (want_mf != g_applied_mf) {
        ss(b, player, STAT_MAGICBONUS, want_mf);
        g_applied_mf = want_mf;
    }
    if (drop_lvl != g_applied_drop_lvl) {
        drop_apply(b, drop_lvl);
        g_applied_drop_lvl = drop_lvl;
    }
}
