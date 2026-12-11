// D2R Mobile Android Mod Menu backend (offline single-player sandbox).
// Runs inside the host's server tick (diag.c) using verified DA() offsets so it
// works on both Switch 1.0.34.0 and 1.0.35.0 game binaries.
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
    STAT_GOLDBONUS     = 79,   // +% Extra Gold from Monsters
    STAT_MAGICBONUS    = 80,   // +% Better Chance of Getting Magic Items
    STAT_ADDEXPERIENCE = 85,   // +% Experience Gained
    STAT_IAS           = 93,   // +% Increased Attack Speed
    STAT_FRW           = 96,   // +% Faster Run/Walk
    STAT_FCR           = 105,  // +% Faster Cast Rate
};

// Atomic state shared between Android UI thread (JNI) and game server thread
static _Atomic int g_god_mode;
static _Atomic int g_inf_mana;
static _Atomic int g_one_hit;
static _Atomic int g_xp_mul = 1;
static _Atomic int g_gold_mul = 1;
static _Atomic int g_speed_lvl;
static _Atomic int g_drop_lvl;

static _Atomic int g_pending_stat_pts;
static _Atomic int g_pending_skill_pts;
static _Atomic int g_pending_gold;
static _Atomic int g_pending_heal;
static _Atomic int g_in_game;

// Server-thread bookkeeping for clean stat & drop-table restoration
static int g_applied_xp_pct = -1;
static int g_applied_gold_pct = -1;
static int g_applied_speed_lvl = -1;
static int g_applied_mf = -1;
static int g_applied_drop_lvl = 0;

// Drop table snapshot/restore (ItemRatio & TreasureClass NoDrop, matching dm_elysium.c layout)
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

static inline void ss(uint8_t *b, uint64_t u, int st, int v) {
    ((void (*)(uint64_t, int, int, int))(uintptr_t)(b + DA(0x5bc1f0)))(u, st, v, 0);
}

// Returns non-zero if a monster unit is friendly (mercenary, summon, converted ally).
// Mirrors unit_align() in dm_rift.c.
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
    if (lvl <= 0) {
        drop_restore(b);
        return;
    }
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
        case DM_MOD_GOD_MODE:  atomic_store(&g_god_mode, value != 0); break;
        case DM_MOD_INF_MANA:  atomic_store(&g_inf_mana, value != 0); break;
        case DM_MOD_ONE_HIT:   atomic_store(&g_one_hit, value != 0); break;
        case DM_MOD_XP_MUL:    atomic_store(&g_xp_mul, value < 1 ? 1 : (value > 100 ? 100 : value)); break;
        case DM_MOD_GOLD_MUL:  atomic_store(&g_gold_mul, value < 1 ? 1 : (value > 100 ? 100 : value)); break;
        case DM_MOD_SPEED_LVL: atomic_store(&g_speed_lvl, value < 0 ? 0 : (value > 3 ? 3 : value)); break;
        case DM_MOD_DROP_LVL:  atomic_store(&g_drop_lvl, value < 0 ? 0 : (value > 4 ? 4 : value)); break;
        default: break;
    }
}

int dm_modmenu_get(int key) {
    switch (key) {
        case DM_MOD_GOD_MODE:  return atomic_load(&g_god_mode);
        case DM_MOD_INF_MANA:  return atomic_load(&g_inf_mana);
        case DM_MOD_ONE_HIT:   return atomic_load(&g_one_hit);
        case DM_MOD_XP_MUL:    return atomic_load(&g_xp_mul);
        case DM_MOD_GOLD_MUL:  return atomic_load(&g_gold_mul);
        case DM_MOD_SPEED_LVL: return atomic_load(&g_speed_lvl);
        case DM_MOD_DROP_LVL:  return atomic_load(&g_drop_lvl);
        default: return 0;
    }
}

void dm_modmenu_action(int action) {
    switch (action) {
        case DM_MOD_ACT_STAT_PTS:
            atomic_fetch_add(&g_pending_stat_pts, 10);
            break;
        case DM_MOD_ACT_SKILL_PTS:
            atomic_fetch_add(&g_pending_skill_pts, 5);
            break;
        case DM_MOD_ACT_GOLD_100K:
            atomic_fetch_add(&g_pending_gold, 100000);
            break;
        case DM_MOD_ACT_FULL_HEAL:
            atomic_store(&g_pending_heal, 1);
            break;
        case DM_MOD_ACT_RESET_ALL:
            atomic_store(&g_god_mode, 0);
            atomic_store(&g_inf_mana, 0);
            atomic_store(&g_one_hit, 0);
            atomic_store(&g_xp_mul, 1);
            atomic_store(&g_gold_mul, 1);
            atomic_store(&g_speed_lvl, 0);
            atomic_store(&g_drop_lvl, 0);
            break;
        default:
            break;
    }
}

int dm_modmenu_in_game(void) {
    return atomic_load(&g_in_game);
}

void dm_modmenu_server_tick(uint8_t *b, uint64_t G, uint64_t player) {
    if (!b) return;
    if (!G || !player) {
        atomic_store(&g_in_game, 0);
        if (g_applied_drop_lvl != 0) {
            drop_restore(b);
            g_applied_drop_lvl = 0;
        }
        g_applied_xp_pct = -1;
        g_applied_gold_pct = -1;
        g_applied_speed_lvl = -1;
        g_applied_mf = -1;
        return;
    }

    atomic_store(&g_in_game, 1);
    uint32_t tq = *(volatile uint32_t *)(uintptr_t)(G + 0x170);

    int god  = atomic_load(&g_god_mode);
    int mana = atomic_load(&g_inf_mana);
    int ohk  = atomic_load(&g_one_hit);

    // 1. God Mode & Full Heal (player HP + Stamina)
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

    // 2. Infinite Mana
    if (mana) {
        int max_mp = gs(b, player, STAT_MAXMANA);
        if (max_mp > 0 && gs(b, player, STAT_MANA) < max_mp) ss(b, player, STAT_MANA, max_mp);
    }

    // 3. Monster loop (every 5 ticks): heal friendly allies when God Mode is on,
    //    and drop hostile monsters to 1 HP when 1-Hit Kill is on.
    if ((god || ohk) && (tq % 5 == 0)) {
        for (int bucket = 0; bucket < 128; bucket++) {
            uint64_t u = rd64(G + 0x2630 + 8 * (uint64_t)bucket);
            for (int k = 0; u && k < 4096; k++) {
                uint32_t mode = *(volatile uint32_t *)(uintptr_t)(u + 0xc);
                if (mode != 0 && mode != 12) {
                    int friendly = is_friendly_unit(b, u);
                    if (friendly && god) {
                        int mhp = gs(b, u, STAT_MAXHP);
                        if (mhp > 0 && gs(b, u, STAT_HP) < mhp) ss(b, u, STAT_HP, mhp);
                    } else if (!friendly && ohk) {
                        int hp = gs(b, u, STAT_HP);
                        if (hp > 256) ss(b, u, STAT_HP, 256);
                    }
                }
                u = rd64(u + 0x158);
            }
        }
    }

    // 4. Instant Grants: Stat Points, Skill Points, Gold
    int add_stat = atomic_exchange(&g_pending_stat_pts, 0);
    if (add_stat > 0) {
        int cur = gs(b, player, STAT_STATPTS);
        int nxt = cur + add_stat;
        if (nxt > 1000) nxt = 1000;
        ss(b, player, STAT_STATPTS, nxt);
        LOG("modmenu: stat points %d -> %d", cur, nxt);
    }

    int add_skill = atomic_exchange(&g_pending_skill_pts, 0);
    if (add_skill > 0) {
        int cur = gs(b, player, STAT_NEWSKILLS);
        int nxt = cur + add_skill;
        if (nxt > 255) nxt = 255;
        ss(b, player, STAT_NEWSKILLS, nxt);
        LOG("modmenu: skill points %d -> %d", cur, nxt);
    }

    int add_gold = atomic_exchange(&g_pending_gold, 0);
    if (add_gold > 0) {
        int lvl = gs(b, player, STAT_LEVEL);
        if (lvl < 1) lvl = 1;
        int person_cap = lvl * 10000;
        int cur_gold = gs(b, player, STAT_GOLD);
        int room = person_cap - cur_gold;
        if (room > 0) {
            int put = add_gold < room ? add_gold : room;
            ss(b, player, STAT_GOLD, cur_gold + put);
            add_gold -= put;
        }
        if (add_gold > 0) {
            int cur_bank = gs(b, player, STAT_GOLDBANK);
            int bank_cap = 2500000;
            int broom = bank_cap - cur_bank;
            if (broom > 0) {
                int put = add_gold < broom ? add_gold : broom;
                ss(b, player, STAT_GOLDBANK, cur_bank + put);
            }
        }
        LOG("modmenu: added gold (person=%d, stash=%d)", gs(b, player, STAT_GOLD), gs(b, player, STAT_GOLDBANK));
    }

    // 5. XP Multiplier (base stat 85: +% Experience Gained)
    int xp_mul = atomic_load(&g_xp_mul);
    int want_xp_pct = (xp_mul - 1) * 100;
    if (want_xp_pct != g_applied_xp_pct) {
        ss(b, player, STAT_ADDEXPERIENCE, want_xp_pct);
        g_applied_xp_pct = want_xp_pct;
    }

    // 6. Gold Drop Multiplier (base stat 79: +% Extra Gold from Monsters)
    int gold_mul = atomic_load(&g_gold_mul);
    int want_gold_pct = (gold_mul - 1) * 100;
    if (want_gold_pct != g_applied_gold_pct) {
        ss(b, player, STAT_GOLDBONUS, want_gold_pct);
        g_applied_gold_pct = want_gold_pct;
    }

    // 7. Movement / Attack / Cast Speed Boost (base stats 96, 93, 105)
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

    // 8. Custom Drop Rates (Magic Find + ItemRatio Unique/Set + TreasureClass NoDrop)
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
        LOG("modmenu: drop boost level -> %d (MF +%d%%)", drop_lvl, want_mf);
    }
}
