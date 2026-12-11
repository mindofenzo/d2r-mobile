#ifndef DM_MODMENU_H
#define DM_MODMENU_H

#include <stdint.h>

// Toggle / selector keys passed from Android ModMenuOverlay via JNI
enum {
    DM_MOD_GOD_MODE     = 0,   // 0/1: Player + Friendly Allies full HP & Stamina
    DM_MOD_INF_MANA     = 1,   // 0/1: Player full Mana
    DM_MOD_ONE_HIT      = 2,   // 0/1: Hostile monsters set to 1 HP
    DM_MOD_XP_MUL       = 3,   // 1, 2, 5, 10, 25
    DM_MOD_GOLD_MUL     = 4,   // 1, 5, 10, 50
    DM_MOD_SPEED_LVL    = 5,   // 0 = 1x, 1 = 1.5x, 2 = 2x, 3 = 3x (FRW / IAS / FCR)
    DM_MOD_DROP_LVL     = 6,   // 0 = Off, 1 = 5x, 2 = 10x, 3 = 25x, 4 = 100x
    DM_MOD_GRANT_TP     = 7,   // 0/1: Grant Teleport oskill (Enigma mode for any class)
    DM_MOD_GRANT_BO     = 8,   // 0/1: Grant Battle Orders oskill (Call to Arms mode)
    DM_MOD_ALL_SKILLS   = 9,   // 0, 2, 5, 10 (+All Skills)
    DM_MOD_MAX_RES      = 10,  // 0/1: Max All Resistances (+95% & +20% max cap)
    DM_MOD_CRIT_MODE    = 11,  // 0/1: 100% Crushing Blow + 100% Deadly Strike
    DM_MOD_INF_DUR      = 12,  // 0/1: Auto-repair all equipped gear
    DM_MOD_DIFF_LVL     = 13,  // 0 = 1x Normal, 1 = 0.5x Story, 2 = 2x Heroic, 3 = 4x Brutal
    DM_MOD_PLAYER_CLASS = 14,  // Read-only: 0=Ama, 1=Sor, 2=Nec, 3=Pal, 4=Bar, 5=Dru, 6=Asn, 7=Wlk, -1=Menu
    DM_MOD_ACTIVE_BUILD = 15,  // 0 = Off, 1..16 = Active 1-tap build preset
};

// One-shot action IDs triggered from ModMenuOverlay
enum {
    DM_MOD_ACT_STAT_PTS       = 1,
    DM_MOD_ACT_SKILL_PTS      = 2,
    DM_MOD_ACT_GOLD_100K      = 3,
    DM_MOD_ACT_FULL_HEAL      = 4,
    DM_MOD_ACT_RESET_ALL      = 5,
    DM_MOD_ACT_IDENT_ALL      = 10,
    DM_MOD_ACT_PACK_ENIGMA    = 11,
    DM_MOD_ACT_PACK_SPIRIT    = 12,
    DM_MOD_ACT_PACK_INSIGHT   = 13,
    DM_MOD_ACT_PACK_INFINITY  = 14,
    DM_MOD_ACT_PACK_RESPEC    = 15,
    DM_MOD_ACT_DROP_UNIQUES   = 16,   // 3x random ilvl-110 uniques from 48-item pool
    DM_MOD_ACT_REVERT_PRESET  = 17,   // Toggle-off revert: unequip all, wipe bag, reset Lv 1 & skills
    DM_MOD_ACT_UNLOCK_ALL     = 18,   // Unlock Hell, all 5 Acts, Kashya Merc, Larzuk & key quests
    DM_MOD_ACT_KIT_MERC       = 19,   // Level hired Merc to 85 & auto-equip endgame uniques (0x5b)
    DM_MOD_ACT_DROP_SUNDER    = 20,   // Add matching elemental Sunder Charm to inventory
    DM_MOD_ACT_WARP_BASE      = 100,  // 100 + level_id (1..255)
    DM_MOD_ACT_DROP_BUILD     = 500,  // 500 + build_id (1..16): legacy drop build gear
    DM_MOD_ACT_SPAWN_BASE     = 1000, // 1000 + monster_class_id
};

void dm_modmenu_set(int key, int value);
int  dm_modmenu_get(int key);
void dm_modmenu_action(int action);
int  dm_modmenu_in_game(void);

// Called from diag.c on every server tick (player == 0 when not in a game)
void dm_modmenu_server_tick(uint8_t *b, uint64_t G, uint64_t player);

#endif
