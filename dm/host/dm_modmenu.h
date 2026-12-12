#ifndef DM_MODMENU_H
#define DM_MODMENU_H

#include <stdint.h>

// Toggle / selector keys passed from Android ModMenuOverlay via JNI
enum {
    DM_MOD_GOD_MODE      = 0,   // 0/1: Player + Friendly Allies full HP & Stamina
    DM_MOD_INF_MANA      = 1,   // 0/1: Player full Mana
    DM_MOD_ONE_HIT       = 2,   // 0/1: Hostile monsters set to 1 HP
    DM_MOD_XP_MUL        = 3,   // 1, 2, 5, 10, 25
    DM_MOD_GOLD_MUL      = 4,   // 1, 5, 10, 50
    DM_MOD_SPEED_LVL     = 5,   // 0 = 1x, 1 = 1.5x, 2 = 2x, 3 = 3x (FRW / IAS / FCR)
    DM_MOD_DROP_LVL      = 6,   // 0 = Off, 1 = 5x, 2 = 10x, 3 = 25x, 4 = 100x
    DM_MOD_GRANT_TP      = 7,   // 0/1: Grant Teleport oskill (Enigma mode for any class)
    DM_MOD_GRANT_BO      = 8,   // 0/1: Grant Battle Orders oskill (Call to Arms mode)
    DM_MOD_ALL_SKILLS    = 9,   // 0, 2, 5, 10 (+All Skills)
    DM_MOD_MAX_RES       = 10,  // 0/1: Max All Resistances (+95% & +20% max cap)
    DM_MOD_CRIT_MODE     = 11,  // 0/1: 100% Crushing Blow + 100% Deadly Strike
    DM_MOD_INF_DUR       = 12,  // 0/1: Auto-repair all equipped gear
    DM_MOD_DIFF_LVL      = 13,  // 0 = 1x Normal, 1 = 0.5x Story, 2 = 2x Heroic, 3 = 4x Brutal
    DM_MOD_PLAYER_CLASS  = 14,  // Read-only: 0=Ama, 1=Sor, 2=Nec, 3=Pal, 4=Bar, 5=Dru, 6=Asn, 7=Wlk, -1=Menu
    DM_MOD_ACTIVE_BUILD  = 15,  // 0 = Off, 1..16 = Active 1-tap build preset
    DM_MOD_MAP_REVEAL    = 16,  // 0/1: Full Map Reveal (Maphack)
    DM_MOD_SQUAD_STANCE  = 17,  // 0 = Balanced, 1 = Vanguard, 2 = Bodyguard, 3 = Support
    DM_MOD_SQUAD_POWER   = 18,  // 0/1: Scale all squadmates & merc to Lv 85 Hell stats
    DM_MOD_SQUAD_REGROUP = 19,  // 0/1: Auto-regroup straggling squadmates into formation
    DM_MOD_MERC_ROLE     = 20,  // 0 = Boss Melter, 1 = CC Tank, 2 = Speed Clearer
    DM_MOD_MERC_AURA     = 21,  // 0 = Off, 1 = Conviction, 2 = Fanaticism, 3 = Meditation, 4 = Holy Freeze, 5 = Concentration
    DM_MOD_NO_CLIP       = 22,  // 0/1: Walk Through Walls (clear path +0x64 collision mask)
    DM_MOD_CHAOS_MODE    = 23,  // 0/1: Auto-pulse Lv 30 Confuse so enemies attack each other
};

// One-shot action IDs triggered from ModMenuOverlay
enum {
    DM_MOD_ACT_STAT_PTS           = 1,
    DM_MOD_ACT_SKILL_PTS          = 2,
    DM_MOD_ACT_GOLD_100K          = 3,
    DM_MOD_ACT_FULL_HEAL          = 4,
    DM_MOD_ACT_RESET_ALL          = 5,
    DM_MOD_ACT_IDENT_ALL          = 10,
    DM_MOD_ACT_PACK_ENIGMA        = 11,
    DM_MOD_ACT_PACK_SPIRIT        = 12,
    DM_MOD_ACT_PACK_INSIGHT       = 13,
    DM_MOD_ACT_PACK_INFINITY      = 14,
    DM_MOD_ACT_PACK_RESPEC        = 15,
    DM_MOD_ACT_DROP_UNIQUES       = 16,   // 3x random ilvl-110 uniques from 48-item pool
    DM_MOD_ACT_REVERT_PRESET      = 17,   // Toggle-off revert: unequip all, wipe bag, reset Lv 1 & skills
    DM_MOD_ACT_UNLOCK_ALL         = 18,   // Unlock Hell, all 5 Acts, Kashya Merc, Waypoints & progression
    DM_MOD_ACT_KIT_MERC           = 19,   // Level hired Merc to 85 & auto-equip endgame uniques (0x5b)
    DM_MOD_ACT_DROP_SUNDER        = 20,   // Add matching elemental Sunder Charm to inventory
    DM_MOD_ACT_SUMMON_HERO_SQUAD  = 21,   // 1-tap summon Skill-Caster Hero Squad (Lv40 Shadow Master w/ traps, Valk, 3x Mages, Spirit)
    DM_MOD_ACT_SUMMON_FULL_PACK   = 22,   // 1-tap summon Full Pack / Zoo (+ Grizzly, 3x Dire Wolves, 5x Ravens, Fire Golem)
    DM_MOD_ACT_REGROUP_SQUAD      = 23,   // 1-tap snap Merc & all squadmates into formation around player
    DM_MOD_ACT_MONSTER_RIOT       = 24,   // 1-tap cast Lv 40 Confuse directly onto nearest enemy pack
    DM_MOD_ACT_SUMMON_DEMON_SQUAD = 25,   // 1-tap summon Warlock Demon & Caster Squad (Tainted, Defiler, Goatman, 3x Mages)
    DM_MOD_ACT_REVIVE_ENEMIES     = 26,   // 1-tap cast Lv 35 Revive on nearby slain enemies to recruit them with their skills
    DM_MOD_ACT_DISMISS_SQUAD      = 27,   // 1-tap despawn all summoned squadmates (keeps hired Mercenary safe)
    DM_MOD_ACT_WARP_BASE          = 100,  // 100 + level_id (1..255)
    DM_MOD_ACT_DROP_BUILD         = 500,  // 500 + build_id (1..16): legacy drop build gear
    DM_MOD_ACT_SPAWN_BASE         = 1000, // 1000 + monster_class_id (hostile)
    DM_MOD_ACT_ALLY_BASE          = 2000, // 2000 + monster_class_id (friendly boss/monster squadmate)
};

void dm_modmenu_set(int key, int value);
int  dm_modmenu_get(int key);
void dm_modmenu_action(int action);
int  dm_modmenu_in_game(void);

// Called from diag.c on every server tick (player == 0 when not in a game)
void dm_modmenu_server_tick(uint8_t *b, uint64_t G, uint64_t player);

// Optional client-thread tick (called from dm_world.c dm_world_pump for client-thread Map Reveal)
void dm_modmenu_client_tick(uint8_t *b);

#endif
