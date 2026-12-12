// In-app Android Mod Menu v6.3 backend for D2R Mobile (AI Squad + Formation + Merc Roles/Auras).
// Runs on the server tick (dm_modmenu_server_tick called from diag.c) and exposes
// thread-safe atomic controls called from JNI (jni_android.c).
//
// v4 Build Preset Engine:
//  - One-tap FULL BUILD auto-setup (zero manual leveling, skill clicking, or equipping):
//      1. Boosts character to Level 85 + endgame Str/Dex/Vit/Ene/HP/Mana floors.
//      2. Recursively learns every prerequisite (1 pt) and upgrades all core/synergy
//         skills to Level 20 using the game's REAL 0x3b skill-point packet via
//         0x6e5b40, syncing natively to the client Skill Tree and save file, and
//         auto-selects primary/secondary skills via packet 0x3c.
//      3. Spawns, identifies (0x78acf0), picks up (0x16 via 0x6e5b40), and AUTO-EQUIPS
//         (dm_item_equip) a full 10-slot exact ilvl-99 unique kit (weapon, off-hand,
//         helm, body armor, belt, gloves, boots, 2x rings, amulet) + 3 endgame charms
//         (Annihilus, Hellfire Torch, Gheed's Fortune) into inventory.
//      4. Layers runeword-equivalent endgame bonuses (Enigma TP/FRW, CtA BO/BC,
//         Infinity -Enemy Res, Grief/Fortitude ED) on top.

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

// Exported from dm_actions.c (dm_actions.h): auto-equips an item from inventory
extern void dm_item_equip(uint32_t item_id);
extern void dm_item_unequip(uint32_t item_id);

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
    STAT_MIN_DMG       = 21,
    STAT_MAX_DMG       = 22,
    STAT_MANA_REGEN    = 27,
    STAT_DAMAGE_REDUCED = 36,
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
    STAT_HPREGEN       = 74,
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
    STAT_ITEM_AURA     = 151,
    STAT_CBF           = 153,
    STAT_ALIGNMENT     = 172,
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
    SKILL_INTERACT           = 357,
    SKILL_VALKYRIE           = 32,
    SKILL_CLAY_GOLEM         = 75,
    SKILL_CONFUSE            = 81,
    SKILL_FIRE_GOLEM         = 94,
    SKILL_CONCENTRATION      = 113,
    SKILL_HOLY_FREEZE        = 114,
    SKILL_MEDITATION         = 120,
    SKILL_FANATICISM         = 122,
    SKILL_CONVICTION         = 123,
    SKILL_RAVEN              = 221,
    SKILL_OAK_SAGE           = 226,
    SKILL_HEART_OF_WOLVERINE = 236,
    SKILL_DIRE_WOLF          = 237,
    SKILL_GRIZZLY            = 247,
    SKILL_SHADOW_MASTER      = 279,
    SKILL_SKELETAL_MAGE      = 80,
    SKILL_REVIVE             = 95,
    SKILL_LIGHTNING_SENTRY   = 271,
    SKILL_MIND_BLAST         = 273,
    SKILL_DRAGON_FLIGHT      = 275,
    SKILL_DEATH_SENTRY       = 276,
    SKILL_PHOENIX_STRIKE     = 280,
    SKILL_SUMMON_GOATMAN     = 375,
    SKILL_SUMMON_TAINTED     = 376,
    SKILL_SUMMON_DEFILER     = 377,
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
static _Atomic int g_map_reveal    = 0;
static _Atomic int g_squad_stance  = 0;
static _Atomic int g_squad_power   = 1;
static _Atomic int g_squad_regroup = 1;
static _Atomic int g_merc_role     = 0;
static _Atomic int g_merc_aura     = 0;
static _Atomic int g_no_clip       = 0;
static _Atomic int g_chaos_mode    = 0;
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
static _Atomic int g_pending_full_setup = 0;
static _Atomic int g_pending_revert     = 0;
static _Atomic int g_pending_unlock_all = 0;
static _Atomic int g_pending_kit_merc   = 0;
static _Atomic int g_pending_sunder        = 0;
static _Atomic int g_pending_squad_summon  = 0;
static _Atomic int g_pending_squad_regroup = 0;
static _Atomic int g_pending_riot          = 0;
static _Atomic int g_pending_ally_spawn    = 0;
static _Atomic int g_pending_dismiss_squad = 0;
static _Atomic int g_client_tick_seen      = 0;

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

// Auto-equip pipeline state machine (1 item every 6 ticks so dm_item_equip never drops a slot)
static int g_eq_build_id = 0;
static int g_eq_idx      = 0;
static uint32_t g_eq_next_tick = 0;
static int g_hb_build_id = 0;
static uint32_t g_hb_next_tick = 0;

// Revert-to-Lv1 state machine (stage 1: wipe bag, 2: unequip worn items, 3: wipe bag + reset Lv1/skills/hotbar)
static int g_revert_stage = 0;
static int g_revert_tries = 0;
static uint32_t g_revert_next_tick = 0;

// Kit-Out-Merc state machine (spawns & equips Helm/Armor/Weapon onto hired merc via 0x5b)
static int g_merc_idx = -1;
static uint32_t g_merc_next_tick = 0;

// Full Map Reveal (Maphack) incremental room-reveal state (16 rooms/tick, zero stutter)
static uint64_t g_mr_lv_seen = 0;
static uint64_t g_mr_lv_done = 0;
static uint64_t g_mr_next_room = 0;
static uint32_t g_mr_start_tick = 0;

// v6 AI Squad summoner queue & Mercenary aura tracking
static int g_sq_queue[16];
static int g_sq_len = 0;
static int g_sq_idx = 0;
static uint32_t g_sq_next_tick = 0;
static uint32_t g_sq_wait_start = 0;
static int g_applied_merc_aura = -1;
static uint64_t g_applied_merc_unit = 0;
static int g_applied_no_clip = 0;
static uint32_t g_last_chaos_tick = 0;
static uint32_t g_boss_allies[16];
static int g_boss_ally_n = 0;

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

// ==================== 16 FULL BUILD PRESETS (2 PER CLASS x 8 CLASSES) ====================
typedef struct {
    const char *code; // 4-char item code (NULL = end)
    int16_t urow;     // exact uniqueitems.txt *ID (0-based), or -1 for any unique of code
    int8_t equip;     // 1 = auto-equip into body slot, 0 = keep in inventory (charms)
} gear_item_t;

typedef struct {
    int8_t cls;          // 0=Ama, 1=Sor, 2=Nec, 3=Pal, 4=Bar, 5=Dru, 6=Asn, 7=Wlk
    int16_t skills[9];   // 0-terminated core skills + synergies (upgraded to 20 via real 0x3b)
    int16_t hotbar[5];   // Primary hotbar: { A, B, X, Y, R } (ZR kept free for Town Portal)
    int16_t hotbar2[5];  // Secondary (ZL / II) hotbar: { ZL+A, ZL+B, ZL+X, ZL+Y, ZL+R }
    int16_t all_sk, fcr, ias, frw, fhr;
    int16_t all_res, max_res, cbf;
    int16_t mana_reg, hp_pct, mp_pct, mf;
    int16_t ed_pct, cb, ds, ll, ml, ar_pct;
    int16_t fire_m, ltng_m, cold_m, pois_m;
    int16_t fire_p, ltng_p, cold_p, pois_p;
    int8_t grant_tp, grant_bo;
    gear_item_t gear[13]; // Up to 10 equipped slots + 3 endgame charms (Anni, Torch, Gheed's)
} build_preset_t;

// Shorthand charm suffix appended to every full build (Annihilus 381, Hellfire Torch 400, Gheed's 359)
#define CHARMS_KIT { "cm1 ", 381, 0 }, { "cm2 ", 400, 0 }, { "cm3 ", 359, 0 }

static const build_preset_t k_builds[17] = {
    { -1, {0}, {0,0,0,0,0}, {0,0,0,0,0}, 0,0,0,0,0, 0,0,0, 0,0,0,0, 0,0,0,0,0,0, 0,0,0,0, 0,0,0,0, 0,0, {{0,0,0}} },

    // 1: Amazon - Lightning Javazon
    // Equipped: Titan's Revenge, Stormshield, Griffon's Eye, Arkaine's Valor, Razortail, Dracul's, War Travs, Raven Frost, SoJ, Highlord's + Charms
    { 0, { 35, 24, 34, 14, 20, 33, 32, 0 },
      { 35, 24, 34, 54, 357 }, { 32, 149, 155, 20, 28 },
      6, 45, 75, 45, 50,  40, 10, 1,  200, 50, 40, 100,
      0, 0, 0, 8, 8, 0,  0, 15, 0, 0,  0, 45, 0, 0,  1, 1,
      { { "ama ", 281, 1 }, { "uit ", 253, 1 }, { "ci3 ", 336, 1 }, { "upl ", 251, 1 },
        { "zvb ", 243, 1 }, { "uvg ", 364, 1 }, { "xtb ", 240, 1 }, { "rin ", 275, 1 },
        { "rin ", 122, 1 }, { "amu ", 276, 1 }, CHARMS_KIT } },

    // 2: Amazon - Multishot / Strafe Bowazon
    // Equipped: Windforce (2H), Andariel's Visage, Tyrael's Might, Razortail, Dracul's, War Travs, Raven Frost, Raven Frost, Highlord's + Charms
    { 0, { 12, 26, 22, 9, 23, 33, 32, 0 },
      { 12, 26, 22, 54, 357 }, { 32, 149, 155, 28, 54 },
      4, 0, 95, 65, 50,  40, 10, 1,  150, 50, 40, 80,
      300, 35, 60, 10, 8, 200,  0, 0, 0, 0,  0, 0, 0, 0,  1, 1,
      { { "6lw ", 266, 1 }, { "usk ", 345, 1 }, { "uar ", 311, 1 }, { "zvb ", 243, 1 },
        { "uvg ", 364, 1 }, { "xtb ", 240, 1 }, { "rin ", 275, 1 }, { "rin ", 122, 1 },
        { "amu ", 276, 1 }, CHARMS_KIT, { 0, 0, 0 } } },

    // 3: Sorceress - Blizzard Sorceress
    // Equipped: Death's Fathom, Lidless Wall, Nightwing's Veil, Ormus' Robes, Arachnid Mesh, Magefist, War Travs, 2x SoJ, Mara's + Charms
    { 1, { 59, 45, 55, 39, 65, 42, 40, 54, 0 },
      { 59, 45, 55, 54, 357 }, { 40, 149, 155, 42, 43 },
      6, 65, 0, 45, 50,  40, 10, 1,  250, 50, 50, 150,
      0, 0, 0, 0, 0, 0,  0, 0, 25, 0,  0, 0, 45, 0,  0, 1,
      { { "obf ", 354, 1 }, { "xsh ", 230, 1 }, { "uhm ", 343, 1 }, { "uui ", 358, 1 },
        { "ulc ", 373, 1 }, { "tgl ", 105, 1 }, { "xtb ", 240, 1 }, { "rin ", 122, 1 },
        { "rin ", 122, 1 }, { "amu ", 272, 1 }, CHARMS_KIT } },

    // 4: Sorceress - ES Nova Sorceress
    // Equipped: Oculus, Lidless Wall, Griffon's Eye, Vipermagi, Arachnid Mesh, Magefist, Sandstorm Trek, 2x SoJ, Mara's + Charms
    { 1, { 48, 42, 63, 43, 58, 37, 54, 0 },
      { 48, 42, 43, 54, 357 }, { 58, 149, 155, 42, 54 },
      6, 65, 0, 45, 50,  40, 10, 1,  450, 40, 100, 120,
      0, 0, 0, 0, 0, 0,  0, 15, 0, 0,  0, 55, 0, 0,  0, 1,
      { { "oba ", 284, 1 }, { "xsh ", 230, 1 }, { "ci3 ", 336, 1 }, { "xea ", 210, 1 },
        { "ulc ", 373, 1 }, { "tgl ", 105, 1 }, { "uvb ", 369, 1 }, { "rin ", 122, 1 },
        { "rin ", 122, 1 }, { "amu ", 272, 1 }, CHARMS_KIT } },

    // 5: Necromancer - Summoner (Fishymancer)
    // Equipped: Arm of King Leoric, Homunculus, Shako, Vipermagi, Arachnid Mesh, Magefist, Marrowwalk, 2x SoJ, Mara's + Charms
    { 2, { 70, 69, 74, 66, 75, 89, 87, 68, 0 },
      { 74, 66, 70, 54, 357 }, { 87, 149, 155, 75, 68 },
      8, 85, 0, 50, 50,  40, 10, 1,  250, 50, 50, 150,
      0, 0, 0, 0, 0, 0,  0, 0, 0, 0,  0, 0, 0, 0,  1, 1,
      { { "9bw ", 141, 1 }, { "nea ", 280, 1 }, { "uap ", 248, 1 }, { "xea ", 210, 1 },
        { "ulc ", 373, 1 }, { "tgl ", 105, 1 }, { "umb ", 370, 1 }, { "rin ", 122, 1 },
        { "rin ", 122, 1 }, { "amu ", 272, 1 }, CHARMS_KIT } },

    // 6: Necromancer - Poison Nova Necro
    // Equipped: Death's Web, Homunculus, Shako, Vipermagi, Arachnid Mesh, Magefist, Sandstorm Trek, 2x SoJ, Mara's + Charms
    { 2, { 92, 83, 73, 91, 74, 75, 68, 0 },
      { 92, 91, 74, 54, 357 }, { 75, 149, 155, 68, 83 },
      6, 85, 0, 50, 50,  40, 10, 1,  250, 50, 50, 120,
      0, 0, 0, 0, 0, 0,  0, 0, 0, 30,  0, 0, 0, 45,  1, 1,
      { { "7gw ", 299, 1 }, { "nea ", 280, 1 }, { "uap ", 248, 1 }, { "xea ", 210, 1 },
        { "ulc ", 373, 1 }, { "tgl ", 105, 1 }, { "uvb ", 369, 1 }, { "rin ", 122, 1 },
        { "rin ", 122, 1 }, { "amu ", 272, 1 }, CHARMS_KIT } },

    // 7: Paladin - Blessed Hammer (Hammerdin)
    // Equipped: Wizardspike, Herald of Zakarum, Shako, Vipermagi, Arachnid Mesh, Magefist, War Travs, 2x SoJ, Mara's + Charms
    { 3, { 112, 113, 115, 108, 117, 0 },
      { 112, 113, 115, 54, 357 }, { 117, 149, 155, 101, 54 },
      8, 65, 0, 50, 50,  40, 15, 1,  250, 60, 60, 150,
      0, 0, 0, 0, 0, 0,  0, 0, 0, 0,  0, 0, 0, 0,  1, 1,
      { { "7dg ", 262, 1 }, { "pa9 ", 285, 1 }, { "uap ", 248, 1 }, { "xea ", 210, 1 },
        { "ulc ", 373, 1 }, { "tgl ", 105, 1 }, { "xtb ", 240, 1 }, { "rin ", 122, 1 },
        { "rin ", 122, 1 }, { "amu ", 272, 1 }, CHARMS_KIT } },

    // 8: Paladin - FoH / Smiter Hybrid
    // Equipped: Astreon's Iron Ward, Herald of Zakarum, Shako, Vipermagi, Arachnid Mesh, Dracul's, Gore Rider, Raven Frost, SoJ, Mara's + Charms
    { 3, { 121, 101, 123, 117, 97, 122, 0 },
      { 121, 101, 123, 54, 357 }, { 97, 149, 155, 122, 117 },
      6, 85, 60, 50, 50,  40, 15, 1,  250, 60, 60, 120,
      150, 60, 40, 10, 0, 150,  0, 15, 0, 0,  0, 30, 0, 0,  1, 1,
      { { "7ws ", 380, 1 }, { "pa9 ", 285, 1 }, { "uap ", 248, 1 }, { "xea ", 210, 1 },
        { "ulc ", 373, 1 }, { "uvg ", 364, 1 }, { "xhb ", 241, 1 }, { "rin ", 275, 1 },
        { "rin ", 122, 1 }, { "amu ", 272, 1 }, CHARMS_KIT } },

    // 9: Barbarian - War Cry (Singer Barb)
    // Equipped: Wizardspike, Lidless Wall, Arreat's Face, Vipermagi, Arachnid Mesh, Magefist, War Travs, 2x SoJ, Mara's + Charms
    { 4, { 154, 146, 137, 130, 149, 155, 142, 153, 0 },
      { 154, 146, 142, 54, 357 }, { 130, 149, 155, 137, 142 },
      8, 65, 0, 50, 50,  40, 10, 1,  450, 50, 80, 180,
      0, 0, 0, 0, 0, 0,  0, 0, 0, 0,  0, 0, 0, 0,  1, 0,
      { { "7dg ", 262, 1 }, { "xsh ", 230, 1 }, { "baa ", 279, 1 }, { "xea ", 210, 1 },
        { "ulc ", 373, 1 }, { "tgl ", 105, 1 }, { "xtb ", 240, 1 }, { "rin ", 122, 1 },
        { "rin ", 122, 1 }, { "amu ", 272, 1 }, CHARMS_KIT } },

    // 10: Barbarian - Whirlwind / Berserk Barb
    // Equipped: Azurewrath, Stormshield, Arreat's Face, Arkaine's Valor, Verdungo's, Dracul's, Gore Rider, Raven Frost, SoJ, Highlord's + Charms
    { 4, { 151, 127, 152, 149, 155, 145, 153, 142, 0 },
      { 151, 152, 142, 54, 357 }, { 149, 155, 142, 152, 54 },
      4, 0, 85, 60, 50,  40, 10, 1,  150, 50, 40, 100,
      350, 55, 70, 12, 10, 200,  0, 0, 0, 0,  0, 0, 0, 0,  1, 0,
      { { "7cr ", 301, 1 }, { "uit ", 253, 1 }, { "baa ", 279, 1 }, { "upl ", 251, 1 },
        { "umc ", 376, 1 }, { "uvg ", 364, 1 }, { "xhb ", 241, 1 }, { "rin ", 275, 1 },
        { "rin ", 122, 1 }, { "amu ", 276, 1 }, CHARMS_KIT } },

    // 11: Druid - Wind Druid (Tornado / Hurricane)
    // Equipped: Wizardspike, Lidless Wall, Jalal's Mane, Vipermagi, Arachnid Mesh, Magefist, War Travs, 2x SoJ, Mara's + Charms
    { 5, { 245, 250, 235, 240, 226, 247, 0 },
      { 245, 250, 235, 54, 357 }, { 226, 149, 155, 247, 240 },
      8, 65, 0, 50, 50,  40, 10, 1,  250, 60, 60, 140,
      0, 0, 0, 0, 0, 0,  0, 0, 20, 0,  0, 0, 30, 0,  1, 1,
      { { "7dg ", 262, 1 }, { "xsh ", 230, 1 }, { "dra ", 287, 1 }, { "xea ", 210, 1 },
        { "ulc ", 373, 1 }, { "tgl ", 105, 1 }, { "xtb ", 240, 1 }, { "rin ", 122, 1 },
        { "rin ", 122, 1 }, { "amu ", 272, 1 }, CHARMS_KIT } },

    // 12: Druid - Fire Druid (Fissure / Armageddon)
    // Equipped: Wizardspike, Lidless Wall, Ravenlore, Vipermagi, Arachnid Mesh, Magefist, War Travs, 2x SoJ, Mara's + Charms
    { 5, { 234, 249, 244, 229, 225, 226, 247, 0 },
      { 234, 249, 244, 54, 357 }, { 226, 149, 155, 247, 229 },
      8, 65, 0, 50, 50,  40, 10, 1,  250, 60, 60, 120,
      0, 0, 0, 0, 0, 0,  30, 0, 0, 0,  45, 0, 0, 0,  1, 1,
      { { "7dg ", 262, 1 }, { "xsh ", 230, 1 }, { "dre ", 350, 1 }, { "xea ", 210, 1 },
        { "ulc ", 373, 1 }, { "tgl ", 105, 1 }, { "xtb ", 240, 1 }, { "rin ", 122, 1 },
        { "rin ", 122, 1 }, { "amu ", 272, 1 }, CHARMS_KIT } },

    // 13: Assassin - Lightning Trapsin
    // Equipped: Bartuc's, Stormshield, Griffon's Eye, Vipermagi, Arachnid Mesh, Magefist, War Travs, 2x SoJ, Mara's + Charms
    { 6, { 271, 276, 261, 256, 267, 273, 264, 263, 0 },
      { 271, 276, 256, 54, 357 }, { 267, 149, 155, 273, 264 },
      8, 65, 65, 60, 50,  40, 10, 1,  250, 50, 50, 140,
      0, 0, 0, 0, 0, 0,  0, 15, 0, 0,  0, 45, 0, 0,  1, 1,
      { { "9tw ", 286, 1 }, { "uit ", 253, 1 }, { "ci3 ", 336, 1 }, { "xea ", 210, 1 },
        { "ulc ", 373, 1 }, { "tgl ", 105, 1 }, { "xtb ", 240, 1 }, { "rin ", 122, 1 },
        { "rin ", 122, 1 }, { "amu ", 272, 1 }, CHARMS_KIT } },

    // 14: Assassin - Phoenix Strike (Mosaic Style)
    // Equipped: Bartuc's, Stormshield, Griffon's Eye, Arkaine's Valor, Arachnid Mesh, Dracul's, Gore Rider, Raven Frost, SoJ, Mara's + Charms
    { 6, { 280, 269, 274, 259, 255, 267, 263, 264, 0 },
      { 280, 269, 255, 54, 357 }, { 274, 149, 155, 267, 264 },
      6, 45, 95, 60, 50,  40, 10, 1,  200, 50, 50, 120,
      180, 50, 40, 12, 10, 180,  30, 30, 30, 0,  40, 40, 40, 0,  1, 1,
      { { "9tw ", 286, 1 }, { "uit ", 253, 1 }, { "ci3 ", 336, 1 }, { "upl ", 251, 1 },
        { "ulc ", 373, 1 }, { "uvg ", 364, 1 }, { "xhb ", 241, 1 }, { "rin ", 275, 1 },
        { "rin ", 122, 1 }, { "amu ", 272, 1 }, CHARMS_KIT } },

    // 15: Warlock - Echoing Strike / Hex Purge
    // Equipped: Dreadfang (2H), Unique Warlock Helm (419), Vipermagi, Arachnid Mesh, Magefist, Wraithstep, Raven Frost, SoJ, Mara's + Charms
    { 7, { 388, 389, 392, 385, 386, 384, 374, 377, 390 },
      { 388, 389, 392, 390, 357 }, { 386, 149, 155, 377, 54 },
      6, 85, 75, 50, 50,  40, 10, 1,  250, 50, 50, 140,
      200, 35, 55, 10, 8, 180,  0, 0, 0, 0,  0, 0, 0, 0,  1, 1,
      { { "72h ", 412, 1 }, { "xsk ", 419, 1 }, { "xea ", 210, 1 }, { "ulc ", 373, 1 },
        { "tgl ", 105, 1 }, { "utb ", 413, 1 }, { "rin ", 275, 1 }, { "rin ", 122, 1 },
        { "amu ", 272, 1 }, CHARMS_KIT, { 0, 0, 0 } } },

    // 16: Warlock - Apocalypse / Blood Boil Fire
    // Equipped: Bloodpact Shard, Ars Tor'Baalos, Unique Warlock Helm (419), Vipermagi, Arachnid Mesh, Magefist, Wraithstep, 2x SoJ, Mara's + Charms
    { 7, { 401, 398, 394, 380, 378, 379, 376, 386, 0 },
      { 401, 398, 380, 54, 357 }, { 386, 149, 155, 376, 394 },
      8, 85, 0, 50, 50,  40, 10, 1,  350, 60, 60, 140,
      0, 0, 0, 0, 0, 0,  35, 0, 0, 0,  50, 0, 0, 0,  1, 1,
      { { "7di ", 414, 1 }, { "wae ", 409, 1 }, { "xsk ", 419, 1 }, { "xea ", 210, 1 },
        { "ulc ", 373, 1 }, { "tgl ", 105, 1 }, { "utb ", 413, 1 }, { "rin ", 122, 1 },
        { "rin ", 122, 1 }, { "amu ", 272, 1 }, CHARMS_KIT } },
};

// 48-item pool for True 3x Random Uniques
static const char *const k_random_uniques[48] = {
    "uap ", "ci3 ", "uhm ", "ci2 ", "baa ", "dra ", "dre ", "usk ",
    "xea ", "uui ", "uar ", "xrs ", "pa9 ", "nea ", "uit ", "xsh ",
    "ulc ", "umc ", "zvb ", "ztb ", "uvg ", "umg ", "mgl ", "tgl ",
    "xtb ", "xhb ", "uvb ", "umb ", "ama ", "obf ", "7gw ", "9bw ",
    "9tw ", "7cr ", "7wa ", "72h ", "6lw ", "6ws ", "7di ", "wac ",
    "wae ", "7dg ", "rin ", "amu ", "cm1 ", "cm2 ", "cm3 ", "utb "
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

// Feed a real C2S packet directly into the game server's dispatcher (0x6e5b40)
static void feed_c2s_packet(uint8_t *b, uint64_t G, uint64_t player, uint8_t *pk, uint32_t len) {
    *(uint32_t *)(uintptr_t)(G + 0x19050) = 1;
    ((void (*)(uint64_t, uint64_t, uint8_t *, uint32_t))(uintptr_t)(b + DA(0x6e5b40)))(G, player, pk, len);
    *(uint32_t *)(uintptr_t)(G + 0x19050) = 0;
}

static inline uint64_t get_client_player(uint8_t *b, uint64_t server_player) {
    uint32_t cid = *(volatile uint32_t *)(uintptr_t)(b + DA(0x2d20e4c));
    if (!cid) return 0;
    uint64_t cpl = ((uint64_t (*)(uint32_t))(uintptr_t)(b + DA(0x45f9d0)))(cid);
    if (!cpl || cpl == server_player) return 0;
    if (*(volatile uint32_t *)(uintptr_t)cpl != 0) return 0;
    return cpl;
}

static int get_skill_base_level(uint64_t unit, int skill_id) {
    uint64_t sl = rd64(unit + 0x100);
    for (uint64_t nd = sl ? rd64(sl) : 0, k = 0; nd && k < 512; nd = rd64(nd + 8), k++) {
        uint64_t r = rd64(nd);
        if (r && *(int16_t *)(uintptr_t)r == skill_id && *(int32_t *)(uintptr_t)(nd + 0x44) == -1) {
            int v = *(int32_t *)(uintptr_t)(nd + 0x38);
            return v < 0 ? 0 : v;
        }
    }
    return 0;
}

// Recursively learn prerequisites (to Lv 1) and upgrade target skill to target_lvl
// using the game's REAL 0x3b add-skill-point packet via 0x6e5b40!
static void learn_skill_real(uint8_t *b, uint64_t G, uint64_t player, int skill_id, int target_lvl, int depth) {
    if (skill_id <= 0 || depth > 8) return;
    int cur = get_skill_base_level(player, skill_id);
    if (cur >= target_lvl) return;

    // Look up prerequisites in skills.txt table in memory (verified in dm_actions.c:177-180)
    uint8_t ver = *(uint8_t *)(uintptr_t)(player + 0x1bd);
    if (ver >= 1 && ver <= 3) {
        uint64_t t = rd64((uint64_t)(uintptr_t)(b + DA(0x2d64a18) + (uint64_t)ver * 16));
        if (t && (uint64_t)skill_id < rd64(t + 0x11f0)) {
            uint64_t rec = rd64(t + 0x11e8) + (uint64_t)skill_id * 0x2ec;
            for (int i = 0; i < 3; i++) {
                int16_t prereq = *(int16_t *)(uintptr_t)(rec + 0x21e + 2 * i);
                if (prereq > 0 && get_skill_base_level(player, prereq) < 1) {
                    learn_skill_real(b, G, player, prereq, 1, depth + 1);
                }
            }
        }
    }

    // Feed real 0x3b add-skill-point packets until skill reaches target_lvl
    int need = target_lvl - get_skill_base_level(player, skill_id);
    if (need > 20) need = 20;
    for (int i = 0; i < need; i++) {
        if (gs(b, player, STAT_SKILLPTS) < 1) ss(b, player, STAT_SKILLPTS, 50);
        uint8_t pk[5] = { 0x3b, (uint8_t)(skill_id & 0xff), (uint8_t)((skill_id >> 8) & 0xff), 0, 0 };
        feed_c2s_packet(b, G, player, pk, 5);
    }
}

// Attach an oskill (Teleport / Battle Orders / Battle Command) via 0x7bf010
static void attach_oskill_node(uint8_t *b, uint64_t unit, int skill_id, int level) {
    if (!unit || skill_id <= 0) return;
    uint64_t sl = rd64(unit + 0x100);
    if (!sl) return;
    uint64_t found = 0;
    for (uint64_t nd = rd64(sl), k = 0; nd && k < 512; nd = rd64(nd + 8), k++) {
        uint64_t r = rd64(nd);
        if (r && *(int16_t *)(uintptr_t)r == skill_id) { found = nd; break; }
    }
    if (!found && level > 0) {
        found = ((uint64_t (*)(uint64_t, int))(uintptr_t)(b + DA(0x7bf010)))(unit, skill_id);
        if (found) *(int32_t *)(uintptr_t)(found + 0x44) = -1;
    }
    if (found && *(int32_t *)(uintptr_t)(found + 0x38) < level) {
        *(int32_t *)(uintptr_t)(found + 0x38) = level;
    }
}

// Verified 4-argument unit_align from dm_rift.c:1013-1016 (0 = hostile, non-zero = friendly ally/merc)
static int is_friendly_unit(uint8_t *b, uint64_t u) {
    if (gs(b, u, STAT_ALIGNMENT) == 2) return 1;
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

// Spawn item at ilvl 99 with optional exact uniqueitems.txt row ID (urow >= 0).
// Returns the spawned item unit pointer (or 0 on failure).
static uint64_t spawn_item_ilvl(uint8_t *b, uint64_t G, uint64_t player, const char *code4, int quality, int ilvl, int urow) {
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
    if (cls < 0) return 0;

    int32_t p0[2] = { 0, 0 }, p1[2] = { 0, 0 };
    ((void (*)(uint64_t, int32_t *))(uintptr_t)(b + DA(0x5c84f0)))(player, p0);
    uint64_t pth = rd64(player + 0x38);
    uint64_t room0 = pth ? rd64(pth + 0x20) : 0;
    uint64_t room = ((uint64_t (*)(uint64_t, uint64_t, int32_t *, int32_t *, int))(uintptr_t)(b + DA(0x6529e0)))(G, room0, p0, p1, 1);
    if (!room) return 0;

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
    if (urow >= 0) {
        int32_t ur = urow + 1;
        memcpy(prm + 0x50, &ur, 4);
        // Clear per-game "already dropped" unique bitmap at G+0x3638 (dm_rift.c:1067)
        uint32_t *w = (uint32_t *)(uintptr_t)(G + 0x3638 + 4 * ((uint32_t)urow >> 5));
        *w &= ~(1u << (urow & 31));
    }
    return ((uint64_t (*)(uint64_t, void *, int))(uintptr_t)(b + DA(0x656780)))(G, prm, 0);
}

// Spawn, identify, pick up into inventory (0x16), and optionally auto-equip (dm_item_equip)
static void give_and_equip_item(uint8_t *b, uint64_t G, uint64_t player, const gear_item_t *g) {
    if (!g || !g->code) return;
    uint64_t it = spawn_item_ilvl(b, G, player, g->code, 7, 110, g->urow);
    if (!it) return;

    // 1. Identify immediately so it is wearable right away
    ((int (*)(uint64_t, uint64_t, uint64_t))(uintptr_t)(b + DA(0x78acf0)))(G, player, it);

    // 2. Pick up directly into player's inventory using real 0x16 packet (dm_elysium.c:387-389)
    uint32_t item_id = *(uint32_t *)(uintptr_t)(it + 8);
    uint64_t ip = rd64(it + 0x38);
    uint8_t pk[17] = { 0x16 };
    uint32_t one = 1;
    memcpy(pk + 1, &item_id, 4);
    if (ip) {
        memcpy(pk + 5, (void *)(uintptr_t)(ip + 0x10), 4);
        memcpy(pk + 9, (void *)(uintptr_t)(ip + 0x14), 4);
    }
    memcpy(pk + 13, &one, 4);
    feed_c2s_packet(b, G, player, pk, 17);

    // 3. Auto-equip onto character if wearable (client picks it up on next frame via dm_actions.c)
    if (g->equip && item_id) {
        dm_item_equip(item_id);
    }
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

// Bind primary (A/B/X/Y/R) and secondary (ZL + A/B/X/Y/R) skills directly into
// the game's controller/touch hotbar binding table (b + DA(0x2d5f0c0), 28 bytes/slot),
// looking up each face button's exact normal/alt slot from b + DA(0x2d13cbc).
// Leaves ZR untouched so Free Town Portal stays active.
static void apply_hotbar_bindings(uint8_t *b, int bid) {
    if (!b || bid < 1 || bid > 16) return;
    const build_preset_t *p = &k_builds[bid];
    static const uint32_t k_face_lg[5]   = { 0x2000u, 0x1000u, 0x8000u, 0x4000u, 0x0200u }; // A, B, X, Y, R
    static const uint32_t k_def_norm[5]  = { 0u, 1u, 3u, 2u, 4u };
    static const uint32_t k_def_alt[5]   = { 6u, 7u, 9u, 8u, 10u };
    uint8_t *map_tbl  = b + DA(0x2d13cbc);
    uint8_t *bind_tbl = b + DA(0x2d5f0c0);

    // Write ONLY +0 (skill_id) and +4 (item_id = -1), preserving each slot's native +8..+27 metadata!
    int32_t no_item = -1;
    for (int f = 0; f < 5; f++) {
        uint32_t sl[2] = { k_def_norm[f], k_def_alt[f] };
        for (int i = 0; i < 6; i++) {
            uint32_t lg = 0;
            memcpy(&lg, map_tbl + 12 * i, 4);
            if (lg == k_face_lg[f]) {
                uint32_t nm = 0, al = 0;
                memcpy(&nm, map_tbl + 12 * i + 4, 4);
                memcpy(&al, map_tbl + 12 * i + 8, 4);
                if (nm < 6 && al >= 6 && al < 12) { sl[0] = nm; sl[1] = al; }
                break;
            }
        }
        int32_t sk[2] = { p->hotbar[f] > 0 ? (int32_t)p->hotbar[f] : -1,
                          p->hotbar2[f] > 0 ? (int32_t)p->hotbar2[f] : -1 };
        for (int k = 0; k < 2; k++) {
            if (sl[k] < 12) {
                memcpy(bind_tbl + (uint64_t)sl[k] * 28 + 0, &sk[k], 4);
                memcpy(bind_tbl + (uint64_t)sl[k] * 28 + 4, &no_item, 4);
                memcpy(bind_tbl + (uint64_t)(16 + sl[k]) * 28 + 0, &sk[k], 4);
                memcpy(bind_tbl + (uint64_t)(16 + sl[k]) * 28 + 4, &no_item, 4);
            }
        }
    }
}

// Elemental Sunder Charm index per build (0=Cold, 1=Fire, 2=Ltng, 3=Pois, 4=Phys, 5=Magic)
static const int8_t k_build_sunder[17] = {
    4, // 0: default (Bone Break - Phys)
    2, // 1: Lightning Javazon (Crack of the Heavens)
    4, // 2: Multishot Bowazon (Bone Break)
    0, // 3: Blizzard Sorc (Cold Rupture)
    2, // 4: ES Nova Sorc (Crack of the Heavens)
    4, // 5: Summoner Necro (Bone Break)
    3, // 6: Poison Nova Necro (Rotting Fissure)
    5, // 7: Hammerdin (Black Cleft)
    5, // 8: FoH / Smiter (Black Cleft)
    4, // 9: War Cry Barb (Bone Break)
    4, // 10: Whirlwind Barb (Bone Break)
    4, // 11: Wind Druid (Bone Break)
    1, // 12: Fire Druid (Flame Rift)
    2, // 13: Lightning Trapsin (Crack of the Heavens)
    2, // 14: Phoenix Strike (Crack of the Heavens)
    4, // 15: Echoing Strike Warlock (Bone Break)
    1, // 16: Apocalypse Warlock (Flame Rift)
};

// Canonical D2R Lv 1 starting stats per class (0=Ama..7=Wlk)
static const struct { int str, dex, vit, ene, hp, mp, stam; } k_lv1_stats[8] = {
    { 20, 25, 20, 15, 50, 15, 84 }, // 0: Amazon
    { 10, 25, 10, 35, 40, 35, 74 }, // 1: Sorceress
    { 15, 25, 15, 25, 45, 25, 79 }, // 2: Necromancer
    { 25, 20, 25, 15, 55, 15, 89 }, // 3: Paladin
    { 30, 20, 25, 10, 55, 10, 92 }, // 4: Barbarian
    { 15, 20, 25, 20, 55, 20, 84 }, // 5: Druid
    { 20, 20, 20, 25, 50, 25, 95 }, // 6: Assassin
    { 15, 20, 20, 25, 50, 25, 84 }, // 7: Warlock
};

// Keep Horadric Cube & quest items intact when wiping main inventory bag
static int is_protected_bag_item(uint8_t *b, uint64_t it) {
    uint32_t code = ((uint32_t (*)(uint64_t))(uintptr_t)(b + DA(0x570260)))(it);
    static const char *const k_keep[] = {
        "box", "bks", "bkd", "leg", "hdm", "ass", "j34", "g34",
        "xyz", "g33", "tr1", "mss", "vip", "hst", "msf", "qey",
        "qbr", "qhr", "qf1", "qf2", "bbb", "ice", "tr2", "tbk", "ibk"
    };
    for (unsigned i = 0; i < sizeof k_keep / sizeof k_keep[0]; i++) {
        if (memcmp(&code, k_keep[i], 3) == 0) return 1;
    }
    return 0;
}

// Cleanly delete all non-quest items in main inventory (mode == 0, page == 0)
// using verified dm_vault.c:171-173 detach + notify + free sequence.
static int wipe_main_inventory(uint8_t *b, uint64_t G, uint64_t player) {
    uint64_t inv = rd64(player + 0x90);
    if (!inv || *(volatile uint32_t *)(uintptr_t)inv != 0x01020304) return 0;

    uint64_t list[128];
    int n = 0;
    for (uint64_t it = rd64(inv + 0x10), k = 0; it && k < 512 && n < 128; k++) {
        uint64_t d = rd64(it + 0x10);
        if (!d) break;
        uint64_t next = rd64(d + 0xb0);
        uint32_t mode = *(volatile uint32_t *)(uintptr_t)(it + 0xc);
        uint8_t page = *(volatile uint8_t *)(uintptr_t)(d + 0x55);
        if (mode == 0 && page == 0 && rd64(d + 0xa0) && !is_protected_bag_item(b, it)) {
            list[n++] = it;
        }
        it = next;
    }

    for (int i = 0; i < n; i++) {
        uint64_t it = list[i];
        uint64_t d = rd64(it + 0x10);
        uint64_t pp = rd64(it + 0x38);
        if (!d || *(volatile uint32_t *)(uintptr_t)(it + 0xc) != 0) continue;
        int page = *(volatile uint8_t *)(uintptr_t)(d + 0x55);
        int x = pp ? *(int32_t *)(uintptr_t)(pp + 0x10) : 0;
        int y = pp ? *(int32_t *)(uintptr_t)(pp + 0x14) : 0;
        ((void (*)(uint64_t))(uintptr_t)(b + DA(0x55e430)))(it);
        ((void (*)(uint64_t, uint64_t, uint64_t, int, int, int, int, int, int))(uintptr_t)(b + DA(0x642f70)))(
            G, player, it, 0x20, 4, 0, page, y, x);
        ((void (*)(uint64_t, uint64_t))(uintptr_t)(b + DA(0x658be0)))(G, it);
    }
    return n;
}

// Find the first worn item (mode == 1) on the player's body and return its unit ID (0 if none)
static uint32_t find_first_worn_item_id(uint64_t player) {
    uint64_t inv = rd64(player + 0x90);
    if (!inv || *(volatile uint32_t *)(uintptr_t)inv != 0x01020304) return 0;
    for (uint64_t it = rd64(inv + 0x10), k = 0; it && k < 512; k++) {
        uint64_t d = rd64(it + 0x10);
        if (!d) break;
        if (*(volatile uint32_t *)(uintptr_t)(it + 0xc) == 1) {
            return *(volatile uint32_t *)(uintptr_t)(it + 8);
        }
        it = rd64(d + 0xb0);
    }
    return 0;
}

// Clear hotbar back to basic Attack (0) on A and empty on B/X/Y/R + alt bar (leaves ZR free)
static void reset_hotbar_bindings(uint8_t *b) {
    if (!b) return;
    static const uint32_t k_face_lg[5]  = { 0x2000u, 0x1000u, 0x8000u, 0x4000u, 0x0200u };
    static const uint32_t k_def_norm[5] = { 0u, 1u, 3u, 2u, 4u };
    static const uint32_t k_def_alt[5]  = { 6u, 7u, 9u, 8u, 10u };
    uint8_t *map_tbl  = b + DA(0x2d13cbc);
    uint8_t *bind_tbl = b + DA(0x2d5f0c0);
    int32_t no_item = -1;

    for (int f = 0; f < 5; f++) {
        uint32_t sl[2] = { k_def_norm[f], k_def_alt[f] };
        for (int i = 0; i < 6; i++) {
            uint32_t lg = 0;
            memcpy(&lg, map_tbl + 12 * i, 4);
            if (lg == k_face_lg[f]) {
                uint32_t nm = 0, al = 0;
                memcpy(&nm, map_tbl + 12 * i + 4, 4);
                memcpy(&al, map_tbl + 12 * i + 8, 4);
                if (nm < 6 && al >= 6 && al < 12) { sl[0] = nm; sl[1] = al; }
                break;
            }
        }
        int32_t sk[2] = { (f == 0) ? 0 : (f == 4 ? SKILL_INTERACT : -1), -1 };
        for (int k = 0; k < 2; k++) {
            if (sl[k] < 12) {
                memcpy(bind_tbl + (uint64_t)sl[k] * 28 + 0, &sk[k], 4);
                memcpy(bind_tbl + (uint64_t)sl[k] * 28 + 4, &no_item, 4);
                memcpy(bind_tbl + (uint64_t)(16 + sl[k]) * 28 + 0, &sk[k], 4);
                memcpy(bind_tbl + (uint64_t)(16 + sl[k]) * 28 + 4, &no_item, 4);
            }
        }
    }
}

// Zero all learned class skills (skill_id >= 6) on a unit's skill list
static void clear_unit_learned_skills(uint64_t unit) {
    if (!unit) return;
    uint64_t sl = rd64(unit + 0x100);
    for (uint64_t nd = sl ? rd64(sl) : 0, k = 0; nd && k < 512; nd = rd64(nd + 8), k++) {
        uint64_t r = rd64(nd);
        if (r && *(int16_t *)(uintptr_t)r >= 6 && *(int32_t *)(uintptr_t)(nd + 0x44) == -1) {
            *(int32_t *)(uintptr_t)(nd + 0x38) = 0;
        }
    }
}

// Reset character back to clean Lv 1 base stats, zero skills, and basic Attack hotbar
static void finish_revert_to_lv1(uint8_t *b, uint64_t G, uint64_t player) {
    int pcls = (int)(*(volatile uint32_t *)(uintptr_t)(player + 4));
    if (pcls < 0 || pcls > 7) pcls = 0;

    // 1. Wipe all non-quest items in main inventory (now includes unequipped preset gear)
    int wiped = wipe_main_inventory(b, G, player);

    // 2. Zero learned class skills on both server & client player
    clear_unit_learned_skills(player);
    uint64_t cpl = get_client_player(b, player);
    if (cpl) clear_unit_learned_skills(cpl);

    // 3. Reset Level, XP, Stat/Skill points & base attributes to canonical Lv 1
    ss(b, player, STAT_LEVEL, 1);
    ss(b, player, STAT_EXPERIENCE, 0);
    ss(b, player, STAT_STATPTS, 0);
    ss(b, player, STAT_SKILLPTS, 0);
    ss(b, player, STAT_STRENGTH,   k_lv1_stats[pcls].str);
    ss(b, player, STAT_DEXTERITY,  k_lv1_stats[pcls].dex);
    ss(b, player, STAT_VITALITY,   k_lv1_stats[pcls].vit);
    ss(b, player, STAT_ENERGY,     k_lv1_stats[pcls].ene);
    ss(b, player, STAT_MAXHP,      k_lv1_stats[pcls].hp << 8);
    ss(b, player, STAT_HP,         k_lv1_stats[pcls].hp << 8);
    ss(b, player, STAT_MAXMANA,    k_lv1_stats[pcls].mp << 8);
    ss(b, player, STAT_MANA,       k_lv1_stats[pcls].mp << 8);
    ss(b, player, STAT_MAXSTAMINA, k_lv1_stats[pcls].stam << 8);
    ss(b, player, STAT_STAMINA,    k_lv1_stats[pcls].stam << 8);

    // 4. Reset hotbar & select basic Attack (0) on L/R
    reset_hotbar_bindings(b);
    uint8_t pk_l[9] = { 0x3c, 0, 0, 0x00, 0x80, 0xff, 0xff, 0xff, 0xff };
    uint8_t pk_r[9] = { 0x3c, 0, 0, 0x00, 0x00, 0xff, 0xff, 0xff, 0xff };
    feed_c2s_packet(b, G, player, pk_l, 9);
    feed_c2s_packet(b, G, player, pk_r, 9);

    LOG("modmenu: reverted hero (class %d) to clean Lv 1 (wiped %d bag items)", pcls, wiped);
}

// Write verified .d2s quest flags: unlocks Act bosses + Hell + Kashya Merc, while keeping
// Charsi Imbue, Larzuk Socket, Akara Respec & permanent-reward side quests open/claimable!
static void set_unlock_quest_flags(uint8_t *f) {
    if (!f) return;
    // Complete ONLY Act-progression gates (Blood Raven -> Kashya Merc, Cain, Act Bosses, Ancients, Baal -> Hell)
    // Leaves Den of Evil (0x02), Radament (0x12), Lam Esen (0x22), Golden Bird (0x28), Izual (0x32), Anya (0x4a) OPEN!
    static const uint8_t k_done_offsets[] = {
        0x00, 0x04, 0x08, 0x0c, 0x0e, // Act 1: Prologue, Blood Raven (Merc), Cain, Andariel, Act 2 gate
        0x10, 0x1c, 0x1e,             // Act 2: Prologue, Duriel, Act 3 gate
        0x20, 0x2c, 0x2e,             // Act 3: Prologue, Mephisto, Act 4 gate
        0x30, 0x34, 0x36,             // Act 4: Prologue, Diablo, Act 5 gate
        0x38, 0x4e, 0x50              // Act 5: Prologue, Ancients, Baal (unlocks NM/Hell)
    };
    for (unsigned i = 0; i < sizeof k_done_offsets; i++) {
        f[k_done_offsets[i]] |= 0x01;
    }
    // Keep Charsi Imbue (0x06), Larzuk Socket (0x46) & Akara Respec (0x52) ready to claim!
    f[0x06] = (uint8_t)((f[0x06] & ~1u) | 2u);
    f[0x46] = (uint8_t)((f[0x46] & ~1u) | 2u);
    f[0x52] = (uint8_t)((f[0x52] & ~1u) | 2u);
}

// Crash-safe waypoint unlock: validates D2R's 0x02 0x01 waypoint header before setting all 39 WP bits
static int try_unlock_wp_buf(uint64_t ptr) {
    if (ptr < 0x100000000ull || (ptr & 7u)) return 0;
    uint8_t *w = (uint8_t *)(uintptr_t)ptr;
    // Check direct 0x02 0x01 header (2-byte header followed by 5 bytes of 39 waypoint bits)
    if (w[0] == 0x02 && w[1] == 0x01) {
        w[2] = 0xFF; w[3] = 0xFF; w[4] = 0xFF; w[5] = 0xFF; w[6] = 0x7F;
        return 1;
    }
    // Check 1-level wrapper pointer (like quest_flags q -> *(uint8_t **)q)
    uint64_t inner = rd64(ptr);
    if (inner >= 0x100000000ull && !(inner & 7u)) {
        uint8_t *iw = (uint8_t *)(uintptr_t)inner;
        if (iw[0] == 0x02 && iw[1] == 0x01) {
            iw[2] = 0xFF; iw[3] = 0xFF; iw[4] = 0xFF; iw[5] = 0xFF; iw[6] = 0x7F;
            return 1;
        }
    }
    return 0;
}

// Unlock Hell difficulty, all 5 Acts, Kashya Mercenary, waypoints & claimable rewards across all difficulties
static void unlock_all_progression(uint8_t *b, uint64_t player) {
    uint64_t pd = rd64(player + 0x10);
    if (!pd) return;
    int wp_ok = 0;
    for (unsigned diff = 0; diff < 3; diff++) {
        uint64_t qr = rd64(pd + 0x40 + 8 * (uint64_t)diff);
        uint8_t *f = qr ? (uint8_t *)(uintptr_t)rd64(qr) : NULL;
        if (f) set_unlock_quest_flags(f);
        uint64_t wp = rd64(pd + 0x58 + 8 * (uint64_t)diff);
        if (wp) wp_ok += try_unlock_wp_buf(wp);
    }
    uint64_t c = rd64((uint64_t)(uintptr_t)(b + DA(0x2d5ec18)));
    uint8_t *cf = c ? (uint8_t *)(uintptr_t)rd64(c) : NULL;
    if (cf) set_unlock_quest_flags(cf);
    LOG("modmenu: unlocked Hell, all 5 Acts, Kashya Merc, claimable rewards (wp_diffs=%d)", wp_ok);
}

// Incremental Full Map Reveal (Maphack) using verified dm_world.c:598-601 native room-reveal sequence
static void step_full_map_reveal(uint8_t *b, uint64_t G, uint64_t player, uint32_t tq) {
    uint64_t cpl = get_client_player(b, player);
    if (!cpl) return;
    uint64_t pp = rd64(cpl + 0x38);
    uint64_t r1 = pp ? rd64(pp + 0x20) : 0;
    uint64_t r2 = r1 ? rd64(r1 + 0x18) : 0;
    uint64_t lv = r2 ? rd64(r2 + 0x90) : 0;
    if (!lv) return;

    // Fix: ver == 0 is valid (Classic/LoD); dm_world.c checks ver >= 0, not ver >= 1
    int ver = (int)(*(volatile uint8_t *)(uintptr_t)(G + 0x106));
    if (ver < 0 || ver > 3) return;

    if (lv != g_mr_lv_seen) {
        g_mr_lv_seen = lv;
        g_mr_next_room = 0;
        g_mr_start_tick = tq + 15;
        return;
    }
    if (lv == g_mr_lv_done || tq < g_mr_start_tick) return;

    uint32_t lvno = *(volatile uint32_t *)(uintptr_t)(lv + 0x1f8);
    if (lvno == 1 || lvno == 40 || lvno == 75 || lvno == 103 || lvno == 109) {
        g_mr_lv_done = lv;
        return;
    }

    uint64_t map = rd64(lv + 0x1c8);
    uint64_t cb = map ? rd64(map + 0x838) : 0;
    if (!cb) return;

    // Reveal the entire level's rooms in one clean pass (same order as dm_world.c:638-641)
    int revealed = 0, total = 0;
    for (uint64_t r = rd64(lv + 0x10); r && total < 4096; r = rd64(r + 0x48), total++) {
        ((void (*)(int, uint64_t))(uintptr_t)(b + DA(0x52dcc0)))(ver, r);
        uint64_t ar = rd64(r + 0x58);
        if (ar) {
            ((void (*)(uint64_t))(uintptr_t)cb)(ar);
            revealed++;
        }
    }
    g_mr_lv_done = lv;
    g_mr_next_room = 0;
    LOG("modmenu: full map revealed for level %u (ver=%d, %d/%d rooms)", lvno, ver, revealed, total);
}

// Re-ensure active preset/toggle oskills (Teleport / BO / BC) stay attached to both server & client player
static void ensure_active_oskills(uint8_t *b, uint64_t player, int bid) {
    int want_tp = atomic_load(&g_grant_tp) || (bid >= 1 && bid <= 16 && k_builds[bid].grant_tp);
    int want_bo = atomic_load(&g_grant_bo) || (bid >= 1 && bid <= 16 && k_builds[bid].grant_bo);
    if (!want_tp && !want_bo) return;
    uint64_t cpl = get_client_player(b, player);
    if (want_tp) {
        attach_oskill_node(b, player, SKILL_TELEPORT, 1);
        if (cpl) attach_oskill_node(b, cpl, SKILL_TELEPORT, 1);
    }
    if (want_bo) {
        attach_oskill_node(b, player, SKILL_BATTLE_ORDERS, 6);
        attach_oskill_node(b, player, SKILL_BATTLE_COMMAND, 6);
        if (cpl) {
            attach_oskill_node(b, cpl, SKILL_BATTLE_ORDERS, 6);
            attach_oskill_node(b, cpl, SKILL_BATTLE_COMMAND, 6);
        }
    }
}

// Spawn, identify, pick up into inventory, and equip an item directly onto the hired mercenary (packet 0x5b)
static void equip_merc_slot(uint8_t *b, uint64_t G, uint64_t player, uint64_t merc,
                            const char *code4, int urow, uint32_t bodyloc) {
    uint64_t it = spawn_item_ilvl(b, G, player, code4, 7, 110, urow);
    if (!it) return;

    // 1. Identify immediately
    ((int (*)(uint64_t, uint64_t, uint64_t))(uintptr_t)(b + DA(0x78acf0)))(G, player, it);

    // 2. Pick up into player's inventory (0x16) so 0x5b can transfer it to merc
    uint32_t item_id = *(volatile uint32_t *)(uintptr_t)(it + 8);
    uint64_t ip = rd64(it + 0x38);
    uint8_t pk16[17] = { 0x16 };
    uint32_t one = 1;
    memcpy(pk16 + 1, &item_id, 4);
    if (ip) {
        memcpy(pk16 + 5, (void *)(uintptr_t)(ip + 0x10), 4);
        memcpy(pk16 + 9, (void *)(uintptr_t)(ip + 0x14), 4);
    }
    memcpy(pk16 + 13, &one, 4);
    feed_c2s_packet(b, G, player, pk16, 17);

    // 3. Equip directly from inventory cell onto mercenary via verified 0x5b packet (dm_rift.c:893-895)
    if (*(volatile uint32_t *)(uintptr_t)(it + 0xc) == 0) {
        ip = rd64(it + 0x38);
        uint32_t cell = ip ? ((*(uint32_t *)(uintptr_t)(ip + 0x10) & 0xffffu) | (*(uint32_t *)(uintptr_t)(ip + 0x14) << 16)) : 0;
        uint32_t merc_id = *(volatile uint32_t *)(uintptr_t)(merc + 8);
        uint32_t none = 0xffffffffu;
        uint8_t pk5b[25] = { 0x5b };
        memcpy(pk5b + 1,  &item_id, 4);
        memcpy(pk5b + 5,  &merc_id, 4);
        memcpy(pk5b + 9,  &none,    4);
        memcpy(pk5b + 13, &bodyloc, 4);
        memcpy(pk5b + 17, &cell,    4);
        memcpy(pk5b + 21, &cell,    4);
        feed_c2s_packet(b, G, player, pk5b, 25);
    }
}

// Spawn, identify & pick up the matching Sunder Charm (RoTW PreCrafted or Classic row)
static void give_build_sunder_charm(uint8_t *b, uint64_t G, uint64_t player, int active_bid) {
    int sidx = (active_bid >= 1 && active_bid <= 16) ? (int)k_build_sunder[active_bid] : 4;
    if (sidx < 0 || sidx > 5) sidx = 4;
    // Reign of the Warlock mode check from dm_rift.c:1082
    uint64_t gm = rd64((uint64_t)(uintptr_t)(b + DA(0x2d20b80)));
    int is_rotw = (gm && *(volatile uint8_t *)(uintptr_t)(gm + 0x5c) == 3);
    static const int k_rotw_rows[6]    = { 426, 428, 429, 430, 431, 432 };
    static const int k_classic_rows[6] = { 401, 402, 403, 404, 405, 406 };
    int urow = is_rotw ? k_rotw_rows[sidx] : k_classic_rows[sidx];
    gear_item_t charm = { "cm3 ", (int16_t)urow, 0 };
    give_and_equip_item(b, G, player, &charm);
    LOG("modmenu: gave Sunder Charm (elem %d, rotw=%d, urow=%d)", sidx, is_rotw, urow);
}

static void ensure_endgame_floor(uint8_t *b, uint64_t player) {
    if (gs(b, player, STAT_LEVEL) < 85) {
        ss(b, player, STAT_LEVEL, 85);
        ss(b, player, STAT_EXPERIENCE, 1097270785); // canonical D2R Lv 85 XP
    }
    if (gs(b, player, STAT_STRENGTH) < 200) ss(b, player, STAT_STRENGTH, 200);
    if (gs(b, player, STAT_DEXTERITY) < 175) ss(b, player, STAT_DEXTERITY, 175);
    if (gs(b, player, STAT_VITALITY) < 300) ss(b, player, STAT_VITALITY, 300);
    if (gs(b, player, STAT_ENERGY) < 100) ss(b, player, STAT_ENERGY, 100);
    if (gs(b, player, STAT_MAXHP) < (1200 << 8)) ss(b, player, STAT_MAXHP, 1200 << 8);
    if (gs(b, player, STAT_MAXMANA) < (600 << 8)) ss(b, player, STAT_MAXMANA, 600 << 8);
}

static void apply_build_stats(uint8_t *b, uint64_t G, uint64_t player, int bid, int sign, int do_full) {
    if (!player || bid < 1 || bid > 16) return;
    const build_preset_t *p = &k_builds[bid];
    int pcls = (int)(*(volatile uint32_t *)(uintptr_t)(player + 4));

    if (sign > 0 && do_full) {
        ensure_endgame_floor(b, player);

        // Learn every prerequisite (Lv 1) + core/synergy skill (Lv 20) via REAL 0x3b packets!
        if (pcls == (int)p->cls) {
            int saved_pts = gs(b, player, STAT_SKILLPTS);
            if (saved_pts < 200) ss(b, player, STAT_SKILLPTS, 200);
            for (int i = 0; i < 9 && p->skills[i] > 0; i++) {
                learn_skill_real(b, G, player, p->skills[i], 20, 0);
            }
            ss(b, player, STAT_SKILLPTS, saved_pts);

            // Auto-select primary (left) & secondary (right) skills via packet 0x3c
            if (p->skills[0] > 0) {
                uint8_t pk_l[9] = { 0x3c, (uint8_t)(p->skills[0] & 0xff), (uint8_t)(p->skills[0] >> 8), 0x00, 0x80, 0xff, 0xff, 0xff, 0xff };
                feed_c2s_packet(b, G, player, pk_l, 9);
            }
            if (p->skills[1] > 0) {
                uint8_t pk_r[9] = { 0x3c, (uint8_t)(p->skills[1] & 0xff), (uint8_t)(p->skills[1] >> 8), 0x00, 0x00, 0xff, 0xff, 0xff, 0xff };
                feed_c2s_packet(b, G, player, pk_r, 9);
            }
        }
    }

    // Apply/remove runeword-equivalent endgame stat overlay cleanly
    add_stat_delta(b, player, STAT_ALL_SKILLS,   sign * p->all_sk);
    add_stat_delta(b, player, STAT_FCR,          sign * p->fcr);
    add_stat_delta(b, player, STAT_IAS,          sign * p->ias);
    add_stat_delta(b, player, STAT_FRW,          sign * p->frw);
    add_stat_delta(b, player, STAT_FHR,          sign * p->fhr);
    add_stat_delta(b, player, STAT_FIRE_RES,     sign * p->all_res);
    add_stat_delta(b, player, STAT_LTNG_RES,     sign * p->all_res);
    add_stat_delta(b, player, STAT_COLD_RES,     sign * p->all_res);
    add_stat_delta(b, player, STAT_POIS_RES,     sign * p->all_res);
    add_stat_delta(b, player, STAT_MAX_FIRE_RES, sign * p->max_res);
    add_stat_delta(b, player, STAT_MAX_LTNG_RES, sign * p->max_res);
    add_stat_delta(b, player, STAT_MAX_COLD_RES, sign * p->max_res);
    add_stat_delta(b, player, STAT_MAX_POIS_RES, sign * p->max_res);
    add_stat_delta(b, player, STAT_CBF,          sign * p->cbf);
    add_stat_delta(b, player, STAT_MANA_REGEN,   sign * p->mana_reg);
    add_stat_delta(b, player, STAT_MAXHP_PCT,    sign * p->hp_pct);
    add_stat_delta(b, player, STAT_MAXMANA_PCT,  sign * p->mp_pct);
    add_stat_delta(b, player, STAT_MAGIC_FIND,   sign * p->mf);
    add_stat_delta(b, player, STAT_ED_MAX,       sign * p->ed_pct);
    add_stat_delta(b, player, STAT_ED_MIN,       sign * p->ed_pct);
    add_stat_delta(b, player, STAT_CRUSHING_BLOW,sign * p->cb);
    add_stat_delta(b, player, STAT_DEADLY_STRIKE,sign * p->ds);
    add_stat_delta(b, player, STAT_LIFE_LEECH,   sign * p->ll);
    add_stat_delta(b, player, STAT_MANA_LEECH,   sign * p->ml);
    add_stat_delta(b, player, STAT_AR_PCT,       sign * p->ar_pct);
    add_stat_delta(b, player, STAT_FIRE_MASTERY, sign * p->fire_m);
    add_stat_delta(b, player, STAT_LTNG_MASTERY, sign * p->ltng_m);
    add_stat_delta(b, player, STAT_COLD_MASTERY, sign * p->cold_m);
    add_stat_delta(b, player, STAT_POIS_MASTERY, sign * p->pois_m);
    add_stat_delta(b, player, STAT_FIRE_PIERCE,  sign * p->fire_p);
    add_stat_delta(b, player, STAT_LTNG_PIERCE,  sign * p->ltng_p);
    add_stat_delta(b, player, STAT_COLD_PIERCE,  sign * p->cold_p);
    add_stat_delta(b, player, STAT_POIS_PIERCE,  sign * p->pois_p);

    if (p->grant_tp) {
        add_stat_layer_delta(b, player, STAT_OSKILL, SKILL_TELEPORT, sign * 1);
        if (sign > 0) {
            attach_oskill_node(b, player, SKILL_TELEPORT, 1);
            uint64_t cpl = get_client_player(b, player);
            if (cpl) attach_oskill_node(b, cpl, SKILL_TELEPORT, 1);
        }
    }
    if (p->grant_bo) {
        add_stat_layer_delta(b, player, STAT_OSKILL, SKILL_BATTLE_ORDERS, sign * 6);
        add_stat_layer_delta(b, player, STAT_OSKILL, SKILL_BATTLE_COMMAND, sign * 6);
        if (sign > 0) {
            attach_oskill_node(b, player, SKILL_BATTLE_ORDERS, 6);
            attach_oskill_node(b, player, SKILL_BATTLE_COMMAND, 6);
            uint64_t cpl = get_client_player(b, player);
            if (cpl) {
                attach_oskill_node(b, cpl, SKILL_BATTLE_ORDERS, 6);
                attach_oskill_node(b, cpl, SKILL_BATTLE_COMMAND, 6);
            }
        }
    }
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


// ==================== v6 AI SQUAD, FORMATION & MERC AURA ENGINE ====================

static uint64_t find_server_unit(uint64_t G, int type, uint32_t id) {
    for (int bucket = 0; bucket < 128; bucket++) {
        for (uint64_t u = rd64(G + 0x2230 + (uint64_t)type * 0x400 + 8 * (uint64_t)bucket);
             u; u = rd64(u + 0x158)) {
            if (*(volatile uint32_t *)(uintptr_t)(u + 8) == id) return u;
        }
    }
    return 0;
}

static uint64_t unit_level_ptr(uint64_t u) {
    uint64_t pth = u ? rd64(u + 0x38) : 0;
    uint64_t rm  = pth ? rd64(pth + 0x20) : 0;
    uint64_t dr  = rm ? rd64(rm + 0x18) : 0;
    return dr ? rd64(dr + 0x90) : 0;
}

static int unit_xy_pos(uint64_t u, int *ox, int *oy) {
    uint64_t pth = u ? rd64(u + 0x38) : 0;
    if (!pth) return 0;
    int x = (int)(*(volatile uint16_t *)(uintptr_t)(pth + 2));
    int y = (int)(*(volatile uint16_t *)(uintptr_t)(pth + 6));
    if (!x && !y) return 0;
    *ox = x;
    *oy = y;
    return 1;
}

// Verified from dm_autobuff.c:114 & 140: find/attach a skill node without spending skill points
static uint64_t find_own_skill_node(uint64_t unit, int skill_id) {
    if (!unit) return 0;
    uint64_t sl = rd64(unit + 0x100);
    for (uint64_t n = sl ? rd64(sl) : 0, k = 0; n && k < 512; n = rd64(n + 8), k++) {
        uint64_t rec = rd64(n);
        if (rec && *(int16_t *)(uintptr_t)rec == skill_id && *(int32_t *)(uintptr_t)(n + 0x44) == -1)
            return n;
    }
    return 0;
}

static uint64_t ensure_skill_node_lv(uint8_t *b, uint64_t unit, int skill_id, int min_lv) {
    if (!unit || skill_id <= 0) return 0;
    uint64_t n = find_own_skill_node(unit, skill_id);
    if (!n) n = ((uint64_t (*)(uint64_t, int))(uintptr_t)(b + DA(0x7bf010)))(unit, skill_id);
    if (n && *(int32_t *)(uintptr_t)(n + 0x38) < min_lv) {
        *(int32_t *)(uintptr_t)(n + 0x38) = min_lv;
    }
    return n;
}

// Verified from dm_autobuff.c:260-262: cast a skill at exact world (tx, ty) on server right-hand slot and restore
static int cast_skill_at_xy(uint8_t *b, uint64_t G, uint64_t player, int skill_id, int lv, int tx, int ty) {
    uint64_t sl = rd64(player + 0x100);
    if (!sl) return 0;
    uint64_t node = ensure_skill_node_lv(b, player, skill_id, lv);
    if (!node) return 0;

    int max_mp = gs(b, player, STAT_MAXMANA);
    if (max_mp < (250 << 8)) { ss(b, player, STAT_MAXMANA, 250 << 8); max_mp = 250 << 8; }
    if (gs(b, player, STAT_MANA) < (180 << 8)) ss(b, player, STAT_MANA, max_mp);

    uint64_t old_r = rd64(sl + 0x10);
    *(uint64_t *)(uintptr_t)(sl + 0x10) = node;
    int rc = ((int (*)(uint64_t, uint64_t, int, int, int, uint64_t))(uintptr_t)(b + DA(0x6e77f0)))(
        G, player, tx, ty, 1, node);
    *(uint64_t *)(uintptr_t)(sl + 0x10) = old_r;
    return rc;
}

static int cast_squad_skill(uint8_t *b, uint64_t G, uint64_t player, int skill_id, int dx, int dy) {
    int px = 0, py = 0;
    if (!unit_xy_pos(player, &px, &py)) return 0;
    // Before summoning Shadow Master, attach Assassin skill nodes so she casts Lightning/Death Sentry, Mind Blast & Dragon Flight!
    if (skill_id == SKILL_SHADOW_MASTER) {
        ensure_skill_node_lv(b, player, SKILL_LIGHTNING_SENTRY, 25);
        ensure_skill_node_lv(b, player, SKILL_DEATH_SENTRY, 25);
        ensure_skill_node_lv(b, player, SKILL_MIND_BLAST, 20);
        ensure_skill_node_lv(b, player, SKILL_DRAGON_FLIGHT, 20);
        ensure_skill_node_lv(b, player, SKILL_PHOENIX_STRIKE, 25);
    }
    return cast_skill_at_xy(b, G, player, skill_id, 40, px + dx, py + dy);
}

// Find nearest living hostile monster (or dead corpse if find_corpse==1) on the player's current level
static uint64_t find_nearby_monster(uint64_t b_ptr, uint64_t G, uint64_t player, int max_dist, int find_corpse, int *ox, int *oy) {
    uint8_t *b = (uint8_t *)(uintptr_t)b_ptr;
    int px = 0, py = 0;
    uint64_t plv = unit_level_ptr(player);
    if (!plv || !unit_xy_pos(player, &px, &py)) return 0;

    uint64_t best = 0;
    int best_d = max_dist + 1;
    for (int bucket = 0; bucket < 128; bucket++) {
        for (uint64_t u = rd64(G + 0x2230 + 1 * 0x400 + 8 * (uint64_t)bucket); u; u = rd64(u + 0x158)) {
            uint32_t md = *(volatile uint32_t *)(uintptr_t)(u + 0xc);
            if (find_corpse) {
                if (md != 12) continue;
            } else {
                if (md == 0 || md == 12) continue;
                if (is_friendly_unit(b, u)) continue;
            }
            if (unit_level_ptr(u) != plv) continue;
            int ux = 0, uy = 0;
            if (!unit_xy_pos(u, &ux, &uy)) continue;
            int d = abs(ux - px) + abs(uy - py);
            if (d < best_d) {
                best_d = d;
                best = u;
                if (ox) *ox = ux;
                if (oy) *oy = uy;
            }
        }
    }
    return best;
}

static void queue_squad_summon(int mode, int stance, uint32_t tq) {
    int spirit = (stance == 1) ? SKILL_HEART_OF_WOLVERINE : SKILL_OAK_SAGE;
    int golem  = (stance == 2) ? SKILL_CLAY_GOLEM : SKILL_FIRE_GOLEM;
    int n = 0;
    if (mode == 1) {
        // Skill-Casting Hero Squad: Shadow Master (traps/Mind Blast), Valkyrie, Warlock Tainted (lightning orbs), Defiler, Spirit, 2x Elemental Mages
        g_sq_queue[n++] = SKILL_SHADOW_MASTER;
        g_sq_queue[n++] = SKILL_SUMMON_TAINTED;
        g_sq_queue[n++] = SKILL_SUMMON_DEFILER;
        g_sq_queue[n++] = SKILL_VALKYRIE;
        g_sq_queue[n++] = spirit;
        g_sq_queue[n++] = SKILL_SKELETAL_MAGE;
        g_sq_queue[n++] = SKILL_SKELETAL_MAGE;
    } else if (mode == 2) {
        // Full Pack / Zoo: Hero Squad + Grizzly + Golem + 3x Dire Wolves + 4x Ravens
        g_sq_queue[n++] = SKILL_SHADOW_MASTER;
        g_sq_queue[n++] = SKILL_VALKYRIE;
        g_sq_queue[n++] = SKILL_GRIZZLY;
        g_sq_queue[n++] = spirit;
        g_sq_queue[n++] = golem;
        g_sq_queue[n++] = SKILL_DIRE_WOLF;
        g_sq_queue[n++] = SKILL_DIRE_WOLF;
        g_sq_queue[n++] = SKILL_DIRE_WOLF;
        g_sq_queue[n++] = SKILL_RAVEN;
        g_sq_queue[n++] = SKILL_RAVEN;
        g_sq_queue[n++] = SKILL_RAVEN;
        g_sq_queue[n++] = SKILL_RAVEN;
    } else if (mode == 3) {
        // Demon & Elemental Caster Squad: Tainted (lightning), Defiler, Goatman, Fire Golem, 4x Skeletal Mages
        g_sq_queue[n++] = SKILL_SUMMON_TAINTED;
        g_sq_queue[n++] = SKILL_SUMMON_DEFILER;
        g_sq_queue[n++] = SKILL_SUMMON_GOATMAN;
        g_sq_queue[n++] = SKILL_FIRE_GOLEM;
        g_sq_queue[n++] = SKILL_SKELETAL_MAGE;
        g_sq_queue[n++] = SKILL_SKELETAL_MAGE;
        g_sq_queue[n++] = SKILL_SKELETAL_MAGE;
        g_sq_queue[n++] = SKILL_SKELETAL_MAGE;
    } else if (mode == 4) {
        // Recruit Fallen Enemies (Revive x5 on nearby enemy corpses — keeps all their monster skills!)
        g_sq_queue[n++] = SKILL_REVIVE;
        g_sq_queue[n++] = SKILL_REVIVE;
        g_sq_queue[n++] = SKILL_REVIVE;
        g_sq_queue[n++] = SKILL_REVIVE;
        g_sq_queue[n++] = SKILL_REVIVE;
    }
    g_sq_len = n;
    g_sq_idx = 0;
    g_sq_next_tick = tq;
    g_sq_wait_start = tq;
}

static void floor_stat(uint8_t *b, uint64_t u, int st, int min_v) {
    if (gs(b, u, st) < min_v) ss(b, u, st, min_v);
}

// Regroup Mercenary & all summoned squadmates into a formation ring around the player via 0x7cc530
static int regroup_squad_around_player(uint8_t *b, uint64_t G, uint64_t player, int force_all, int max_dist) {
    int px = 0, py = 0;
    uint64_t plv = unit_level_ptr(player);
    if (!plv || !unit_xy_pos(player, &px, &py)) return 0;

    uint64_t pd  = rd64(player + 0x10);
    uint64_t lst = pd ? rd64(pd + 0x98) : 0;
    uint64_t arr = lst ? rd64(lst) : 0;
    uint64_t T   = rd64((uint64_t)(uintptr_t)(b + DA(0x2d64a18) + (uint64_t)(*(volatile uint8_t *)(uintptr_t)(G + 0x106)) * 16));
    uint32_t nt  = T ? *(volatile uint32_t *)(uintptr_t)(T + 0x1300) : 0;
    if (!arr || nt == 0 || nt > 64) return 0;

    static const int8_t k_ring[12][2] = {
        { 3, 0 }, { -3, 0 }, { 0, 3 }, { 0, -3 },
        { 3, 3 }, { -3, 3 }, { 3, -3 }, { -3, -3 },
        { 5, 0 }, { -5, 0 }, { 0, 5 }, { 0, -5 }
    };
    int (*tp)(uint64_t, uint64_t, uint64_t, int, int, int, int) =
        (int (*)(uint64_t, uint64_t, uint64_t, int, int, int, int))(uintptr_t)(b + DA(0x7cc530));

    int moved = 0, slot = 0;
    for (uint32_t ty = 1; ty < nt; ty++) {
        int guard = 0;
        for (uint64_t nd = rd64(arr + (uint64_t)ty * 0x20); nd && guard < 64; nd = rd64(nd + 0x18), guard++) {
            uint32_t id = *(volatile uint32_t *)(uintptr_t)(nd + 4);
            uint64_t u = find_server_unit(G, 1, id);
            if (!u) continue;
            uint32_t md = *(volatile uint32_t *)(uintptr_t)(u + 0xc);
            if (md == 0 || md == 12) continue;
            if (unit_level_ptr(u) != plv) continue;

            int ux = 0, uy = 0;
            if (!unit_xy_pos(u, &ux, &uy)) continue;
            int dist = abs(ux - px) + abs(uy - py);
            if (!force_all && dist <= max_dist) { slot++; continue; }

            int tx = px + k_ring[slot % 12][0];
            int ty_pos = py + k_ring[slot % 12][1];
            int ok = tp(G, u, 0, tx, ty_pos, 0, 0);
            if (!ok) ok = tp(G, u, 0, px, py, 0, 0);
            if (ok) moved++;
            slot++;
        }
    }
    return moved;
}


// Despawn all summoned squadmates (pet types != 7, keeping hired Mercenary safe) with no-drop flag
static int dismiss_summoned_squad(uint8_t *b, uint64_t G, uint64_t player) {
    g_sq_len = 0;
    g_sq_idx = 0;
    uint64_t pd  = rd64(player + 0x10);
    uint64_t lst = pd ? rd64(pd + 0x98) : 0;
    uint64_t arr = lst ? rd64(lst) : 0;
    uint64_t T   = rd64((uint64_t)(uintptr_t)(b + DA(0x2d64a18) + (uint64_t)(*(volatile uint8_t *)(uintptr_t)(G + 0x106)) * 16));
    uint32_t nt  = T ? *(volatile uint32_t *)(uintptr_t)(T + 0x1300) : 0;
    if (!arr || nt == 0 || nt > 64) return 0;

    void (*kill_mon)(uint64_t, uint64_t, uint64_t, int) =
        (void (*)(uint64_t, uint64_t, uint64_t, int))(uintptr_t)(b + DA(0x7d82b0));

    int killed = 0;
    for (uint32_t ty = 1; ty < nt; ty++) {
        if (ty == 7) continue; // keep hired Mercenary alive!
        int guard = 0;
        for (uint64_t nd = rd64(arr + (uint64_t)ty * 0x20); nd && guard < 64; nd = rd64(nd + 0x18), guard++) {
            uint32_t id = *(volatile uint32_t *)(uintptr_t)(nd + 4);
            uint64_t u = find_server_unit(G, 1, id);
            if (!u) continue;
            uint32_t md = *(volatile uint32_t *)(uintptr_t)(u + 0xc);
            if (md == 0 || md == 12) continue;
            *(uint32_t *)(uintptr_t)(u + 0x124) |= 0x20000u; // bypass treasure drop
            kill_mon(G, u, 0, 1);
            killed++;
        }
    }
    return killed;
}

// Scale all active squadmates & Mercenary according to Squad Power, Squad Stance, Merc Role, and Merc Party Aura
static void pump_squad_stats_and_aura(uint8_t *b, uint64_t G, uint64_t player) {
    int power  = atomic_load(&g_squad_power);
    int stance = atomic_load(&g_squad_stance);
    int mrole  = atomic_load(&g_merc_role);
    int maura  = atomic_load(&g_merc_aura);

    uint64_t pd  = rd64(player + 0x10);
    uint64_t lst = pd ? rd64(pd + 0x98) : 0;
    uint64_t arr = lst ? rd64(lst) : 0;
    uint64_t T   = rd64((uint64_t)(uintptr_t)(b + DA(0x2d64a18) + (uint64_t)(*(volatile uint8_t *)(uintptr_t)(G + 0x106)) * 16));
    uint32_t nt  = T ? *(volatile uint32_t *)(uintptr_t)(T + 0x1300) : 0;
    if (!arr || nt == 0 || nt > 64) return;

    static const int k_merc_auras[6] = {
        0, SKILL_CONVICTION, SKILL_FANATICISM, SKILL_MEDITATION, SKILL_HOLY_FREEZE, SKILL_CONCENTRATION
    };

    for (uint32_t ty = 1; ty < nt; ty++) {
        int guard = 0;
        for (uint64_t nd = rd64(arr + (uint64_t)ty * 0x20); nd && guard < 64; nd = rd64(nd + 0x18), guard++) {
            uint32_t id = *(volatile uint32_t *)(uintptr_t)(nd + 4);
            uint64_t u = find_server_unit(G, 1, id);
            if (!u) continue;
            uint32_t md = *(volatile uint32_t *)(uintptr_t)(u + 0xc);
            if (md == 0 || md == 12) continue;

            if (power) {
                int target_hp  = (stance == 2) ? (5500 << 8) : ((stance == 3) ? (4500 << 8) : (3500 << 8));
                int target_res = (stance == 2 || stance == 3) ? 85 : 75;
                int prev_max   = gs(b, u, STAT_MAXHP);
                if (prev_max < target_hp) {
                    ss(b, u, STAT_MAXHP, target_hp);
                    ss(b, u, STAT_HP, target_hp);
                }
                floor_stat(b, u, STAT_FIRE_RES, target_res);
                floor_stat(b, u, STAT_LTNG_RES, target_res);
                floor_stat(b, u, STAT_COLD_RES, target_res);
                floor_stat(b, u, STAT_POIS_RES, target_res);
                floor_stat(b, u, STAT_ED_MIN, (stance == 1) ? 350 : 250);
                floor_stat(b, u, STAT_ED_MAX, (stance == 1) ? 350 : 250);
                floor_stat(b, u, STAT_MIN_DMG, (stance == 1) ? 500 : 350);
                floor_stat(b, u, STAT_MAX_DMG, (stance == 1) ? 750 : 500);
                floor_stat(b, u, STAT_ALL_SKILLS, 15);
                floor_stat(b, u, STAT_FCR, 100);
                floor_stat(b, u, STAT_CBF, 1);

                if (stance == 1) { // Vanguard: fast & lethal
                    floor_stat(b, u, STAT_FRW, 75);
                    floor_stat(b, u, STAT_IAS, 65);
                    floor_stat(b, u, STAT_CRUSHING_BLOW, 50);
                    floor_stat(b, u, STAT_DEADLY_STRIKE, 50);
                } else if (stance == 2) { // Bodyguard: tanky & regenerating
                    floor_stat(b, u, STAT_DAMAGE_REDUCED, 50);
                    floor_stat(b, u, STAT_HPREGEN, 60);
                    floor_stat(b, u, STAT_FRW, 45);
                } else if (stance == 3) { // Support: resilient & nimble
                    floor_stat(b, u, STAT_HPREGEN, 40);
                    floor_stat(b, u, STAT_FRW, 55);
                } else { // Balanced
                    floor_stat(b, u, STAT_FRW, 40);
                    floor_stat(b, u, STAT_IAS, 35);
                }
            }

            // Mercenary-specific role build & live party aura (pet type 7)
            if (ty == 7) {
                if (power) {
                    if (mrole == 0) { // Boss Melter
                        floor_stat(b, u, STAT_CRUSHING_BLOW, 85);
                        floor_stat(b, u, STAT_DEADLY_STRIKE, 85);
                        floor_stat(b, u, STAT_IAS, 85);
                        floor_stat(b, u, STAT_LIFE_LEECH, 18);
                    } else if (mrole == 1) { // CC Tank
                        floor_stat(b, u, STAT_DAMAGE_REDUCED, 60);
                        floor_stat(b, u, STAT_MAXHP, 6000 << 8);
                        floor_stat(b, u, STAT_LIFE_LEECH, 25);
                        floor_stat(b, u, STAT_FIRE_RES, 85);
                        floor_stat(b, u, STAT_LTNG_RES, 85);
                        floor_stat(b, u, STAT_COLD_RES, 85);
                        floor_stat(b, u, STAT_POIS_RES, 85);
                    } else { // Speed Clearer
                        floor_stat(b, u, STAT_FRW, 100);
                        floor_stat(b, u, STAT_IAS, 100);
                        floor_stat(b, u, STAT_FCR, 100);
                        floor_stat(b, u, STAT_ED_MIN, 350);
                        floor_stat(b, u, STAT_ED_MAX, 350);
                    }
                }
                if (maura != g_applied_merc_aura || u != g_applied_merc_unit) {
                    for (int i = 1; i <= 5; i++) {
                        ss_layer(b, u, STAT_ITEM_AURA, k_merc_auras[i], 0);
                    }
                    if (maura >= 1 && maura <= 5) {
                        ss_layer(b, u, STAT_ITEM_AURA, k_merc_auras[maura], 18);
                        LOG("modmenu: activated Lv 18 merc party aura skill %d", k_merc_auras[maura]);
                    }
                    g_applied_merc_aura = maura;
                    g_applied_merc_unit = u;
                }
            }
        }
    }
}


// Spawn a friendly Boss / Monster ally (e.g. Uber Diablo 333, Baal 544, Mephisto 242, Andariel 156, Cows 391)
static void spawn_friendly_boss_ally(uint8_t *b, uint64_t G, uint64_t player, int cls, int count) {
    uint64_t pth = rd64(player + 0x38);
    if (!pth) return;
    uint64_t room = rd64(pth + 0x20);
    if (!room) return;
    int px = *(int32_t *)(uintptr_t)(pth + 0x02) & 0xffff;
    int py = *(int32_t *)(uintptr_t)(pth + 0x06) & 0xffff;

    for (int i = 0; i < count; i++) {
        int32_t pos[2] = { px + 3 + (i % 3) * 2, py + 3 + (i / 3) * 2 };
        uint64_t out_room = 0;
        ((void (*)(uint64_t, uint64_t, int32_t *, int, int, uint64_t *, int, int))(uintptr_t)(b + DA(0x7160d0)))(
            G, room, pos, 3, 0x400, &out_room, 4, 100);
        if (!out_room) out_room = room;
        uint64_t u = ((uint64_t (*)(uint64_t, uint64_t, int, int, int, int, int, int, int))(uintptr_t)(b + DA(0x7ce630)))(
            G, out_room, 1, cls, pos[0], pos[1], 1, 0, 0x10);
        if (!u) continue;

        // Align to player side (2 = friendly) + mark minion/no-drop flags
        ss(b, u, STAT_ALIGNMENT, 2);
        *(uint32_t *)(uintptr_t)(u + 0x124) |= 0x80020000u;
        floor_stat(b, u, STAT_FIRE_RES, 85);
        floor_stat(b, u, STAT_LTNG_RES, 85);
        floor_stat(b, u, STAT_COLD_RES, 85);
        floor_stat(b, u, STAT_POIS_RES, 85);
        floor_stat(b, u, STAT_FRW, 60);
        floor_stat(b, u, STAT_IAS, 50);

        uint32_t uid = *(volatile uint32_t *)(uintptr_t)(u + 8);
        if (uid) {
            if (g_boss_ally_n < 16) {
                g_boss_allies[g_boss_ally_n++] = uid;
            } else {
                memmove(&g_boss_allies[0], &g_boss_allies[1], 15 * sizeof(uint32_t));
                g_boss_allies[15] = uid;
            }
        }
    }
    LOG("modmenu: spawned %dx friendly boss/monster ally (cls %d)", count, cls);
}

// Regroup tracked Friendly Boss Allies alongside regular pets
static int regroup_boss_allies(uint8_t *b, uint64_t G, uint64_t player, int force_all, int max_dist) {
    if (g_boss_ally_n <= 0) return 0;
    int px = 0, py = 0;
    uint64_t plv = unit_level_ptr(player);
    if (!plv || !unit_xy_pos(player, &px, &py)) return 0;

    static const int8_t k_boss_ring[8][2] = {
        { 4, 2 }, { -4, 2 }, { 4, -2 }, { -4, -2 }, { 2, 4 }, { -2, 4 }, { 2, -4 }, { -2, -4 }
    };
    int (*tp)(uint64_t, uint64_t, uint64_t, int, int, int, int) =
        (int (*)(uint64_t, uint64_t, uint64_t, int, int, int, int))(uintptr_t)(b + DA(0x7cc530));

    int moved = 0, write_i = 0;
    for (int i = 0; i < g_boss_ally_n; i++) {
        uint64_t u = find_server_unit(G, 1, g_boss_allies[i]);
        if (!u) continue;
        uint32_t md = *(volatile uint32_t *)(uintptr_t)(u + 0xc);
        if (md == 0 || md == 12) continue;
        g_boss_allies[write_i++] = g_boss_allies[i];

        // Keep friendly alignment locked & apply squad stance/power
        if (gs(b, u, STAT_ALIGNMENT) != 2) ss(b, u, STAT_ALIGNMENT, 2);
        if (unit_level_ptr(u) != plv) continue;

        int ux = 0, uy = 0;
        if (!unit_xy_pos(u, &ux, &uy)) continue;
        int dist = abs(ux - px) + abs(uy - py);
        if (!force_all && dist <= max_dist) continue;

        int tx = px + k_boss_ring[i & 7][0];
        int ty = py + k_boss_ring[i & 7][1];
        int ok = tp(G, u, 0, tx, ty, 0, 0);
        if (!ok) ok = tp(G, u, 0, px, py, 0, 0);
        if (ok) moved++;
    }
    g_boss_ally_n = write_i;
    return moved;
}

// Walk Through Walls (No-Clip): clear path +0x64 collision mask (normally 0x1c09) on server + client player
static void apply_no_clip(uint8_t *b, uint64_t player, int enable) {
    uint32_t mask = enable ? 0u : 0x1c09u;
    uint64_t spth = player ? rd64(player + 0x38) : 0;
    if (spth) *(uint32_t *)(uintptr_t)(spth + 0x64) = mask;
    uint64_t cpl = get_client_player(b, player);
    uint64_t cpth = cpl ? rd64(cpl + 0x38) : 0;
    if (cpth) *(uint32_t *)(uintptr_t)(cpth + 0x64) = mask;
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
        case DM_MOD_ACTIVE_BUILD: {
            int bv = value < 0 ? 0 : (value > 16 ? 16 : value);
            atomic_store(&g_active_build, bv);
            if (bv > 0) atomic_store(&g_pending_full_setup, bv);
            break;
        }
        case DM_MOD_MAP_REVEAL:
            atomic_store(&g_map_reveal, value != 0);
            break;
        case DM_MOD_SQUAD_STANCE:
            atomic_store(&g_squad_stance, value < 0 ? 0 : (value > 3 ? 3 : value));
            break;
        case DM_MOD_SQUAD_POWER:
            atomic_store(&g_squad_power, value != 0);
            break;
        case DM_MOD_SQUAD_REGROUP:
            atomic_store(&g_squad_regroup, value != 0);
            break;
        case DM_MOD_MERC_ROLE:
            atomic_store(&g_merc_role, value < 0 ? 0 : (value > 2 ? 2 : value));
            break;
        case DM_MOD_MERC_AURA:
            atomic_store(&g_merc_aura, value < 0 ? 0 : (value > 5 ? 5 : value));
            break;
        case DM_MOD_NO_CLIP:
            atomic_store(&g_no_clip, value != 0);
            break;
        case DM_MOD_CHAOS_MODE:
            atomic_store(&g_chaos_mode, value != 0);
            break;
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
        case DM_MOD_MAP_REVEAL:    return atomic_load(&g_map_reveal);
        case DM_MOD_SQUAD_STANCE:  return atomic_load(&g_squad_stance);
        case DM_MOD_SQUAD_POWER:   return atomic_load(&g_squad_power);
        case DM_MOD_SQUAD_REGROUP: return atomic_load(&g_squad_regroup);
        case DM_MOD_MERC_ROLE:     return atomic_load(&g_merc_role);
        case DM_MOD_MERC_AURA:     return atomic_load(&g_merc_aura);
        case DM_MOD_NO_CLIP:       return atomic_load(&g_no_clip);
        case DM_MOD_CHAOS_MODE:    return atomic_load(&g_chaos_mode);
        default: return 0;
    }
}

void dm_modmenu_action(int action) {
    if (action >= DM_MOD_ACT_ALLY_BASE) {
        atomic_store(&g_pending_ally_spawn, action - DM_MOD_ACT_ALLY_BASE);
        return;
    }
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
        case DM_MOD_ACT_IDENT_ALL:     atomic_store(&g_pending_ident_all, 1); break;
        case DM_MOD_ACT_REVERT_PRESET: atomic_store(&g_pending_revert, 1); break;
        case DM_MOD_ACT_UNLOCK_ALL:    atomic_store(&g_pending_unlock_all, 1); break;
        case DM_MOD_ACT_KIT_MERC:      atomic_store(&g_pending_kit_merc, 1); break;
        case DM_MOD_ACT_DROP_SUNDER:       atomic_store(&g_pending_sunder, 1); break;
        case DM_MOD_ACT_SUMMON_HERO_SQUAD: atomic_store(&g_pending_squad_summon, 1); break;
        case DM_MOD_ACT_SUMMON_FULL_PACK:  atomic_store(&g_pending_squad_summon, 2); break;
        case DM_MOD_ACT_REGROUP_SQUAD:     atomic_store(&g_pending_squad_regroup, 1); break;
        case DM_MOD_ACT_MONSTER_RIOT:      atomic_store(&g_pending_riot, 1); break;
        case DM_MOD_ACT_SUMMON_DEMON_SQUAD: atomic_store(&g_pending_squad_summon, 3); break;
        case DM_MOD_ACT_REVIVE_ENEMIES:    atomic_store(&g_pending_squad_summon, 4); break;
        case DM_MOD_ACT_DISMISS_SQUAD:     atomic_store(&g_pending_dismiss_squad, 1); break;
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
            atomic_store(&g_map_reveal, 0);
            atomic_store(&g_squad_stance, 0);
            atomic_store(&g_squad_power, 1);
            atomic_store(&g_squad_regroup, 1);
            atomic_store(&g_merc_role, 0);
            atomic_store(&g_merc_aura, 0);
            atomic_store(&g_no_clip, 0);
            atomic_store(&g_chaos_mode, 0);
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
        g_eq_build_id = 0;
        g_eq_idx = 0;
        g_hb_build_id = 0;
        g_revert_stage = 0;
        g_revert_tries = 0;
        g_merc_idx = -1;
        g_mr_lv_seen = 0;
        g_mr_lv_done = 0;
        g_mr_next_room = 0;
        g_sq_len = 0;
        g_sq_idx = 0;
        g_applied_merc_aura = -1;
        g_applied_merc_unit = 0;
        g_applied_no_clip = 0;
        g_last_chaos_tick = 0;
        g_boss_ally_n = 0;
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

    // 0. Toggle-Off Revert to Lv 1 (unequips worn gear, wipes bag, resets skills/stats/hotbar)
    if (atomic_exchange(&g_pending_revert, 0) && alive) {
        if (g_applied_build > 0) {
            apply_build_stats(b, G, player, g_applied_build, -1, 0);
            g_applied_build = 0;
        }
        atomic_store(&g_active_build, 0);
        atomic_store(&g_pending_full_setup, 0);
        g_eq_build_id = 0;
        g_eq_idx = 0;
        g_hb_build_id = 0;
        wipe_main_inventory(b, G, player);
        g_revert_stage = 2;
        g_revert_tries = 0;
        g_revert_next_tick = tq + 2;
    }
    if (g_revert_stage == 2 && alive && tq >= g_revert_next_tick) {
        uint32_t worn_id = find_first_worn_item_id(player);
        if (worn_id && g_revert_tries < 24) {
            dm_item_unequip(worn_id);
            g_revert_tries++;
            g_revert_next_tick = tq + 4;
        } else {
            g_revert_stage = 3;
            g_revert_next_tick = tq + 4;
        }
    } else if (g_revert_stage == 3 && alive && tq >= g_revert_next_tick) {
        finish_revert_to_lv1(b, G, player);
        g_revert_stage = 0;
    }

    // 0b. 1-Tap Unlock Hell + All 5 Acts + Kashya Mercenary + Quests
    if (atomic_exchange(&g_pending_unlock_all, 0)) {
        unlock_all_progression(b, player);
    }

    // 0c. 1-Tap Drop Build Sunder Charm
    if (atomic_exchange(&g_pending_sunder, 0) && alive) {
        give_build_sunder_charm(b, G, player, atomic_load(&g_active_build));
    }

    // 0d. 1-Tap Kit Out Mercenary (levels merc to 85 & equips Andariel's + Leviathan + Reaper's/Windforce/Azurewrath)
    if (atomic_exchange(&g_pending_kit_merc, 0) && alive) {
        uint64_t merc = ((uint64_t (*)(uint64_t, uint64_t, int, int))(uintptr_t)(b + DA(0x6c3130)))(G, player, 7, 0);
        if (!merc) {
            // Auto-unlock Blood Raven so player can immediately hire a merc from Kashya
            unlock_all_progression(b, player);
            LOG("modmenu: no mercenary hired yet — unlocked Kashya/All Acts so you can hire one first");
        } else {
            if (gs(b, merc, STAT_LEVEL) < 85) ss(b, merc, STAT_LEVEL, 85);
            if (gs(b, merc, STAT_STRENGTH) < 220) ss(b, merc, STAT_STRENGTH, 220);
            if (gs(b, merc, STAT_DEXTERITY) < 180) ss(b, merc, STAT_DEXTERITY, 180);
            if (gs(b, merc, STAT_MAXHP) < (3000 << 8)) ss(b, merc, STAT_MAXHP, 3000 << 8);
            ss(b, merc, STAT_HP, gs(b, merc, STAT_MAXHP));
            if (gs(b, merc, STAT_FIRE_RES) < 75) ss(b, merc, STAT_FIRE_RES, 75);
            if (gs(b, merc, STAT_LTNG_RES) < 75) ss(b, merc, STAT_LTNG_RES, 75);
            if (gs(b, merc, STAT_COLD_RES) < 75) ss(b, merc, STAT_COLD_RES, 75);
            if (gs(b, merc, STAT_POIS_RES) < 75) ss(b, merc, STAT_POIS_RES, 75);
            g_merc_idx = 0;
            g_merc_next_tick = tq + 2;
            LOG("modmenu: boosted merc to Lv 85 and queued endgame gear");
        }
    }
    if (g_merc_idx >= 0 && g_merc_idx < 3 && alive && tq >= g_merc_next_tick) {
        uint64_t merc = ((uint64_t (*)(uint64_t, uint64_t, int, int))(uintptr_t)(b + DA(0x6c3130)))(G, player, 7, 0);
        if (!merc) {
            g_merc_idx = -1;
        } else {
            int mcls = *(int32_t *)(uintptr_t)(merc + 4);
            if (g_merc_idx == 0) {
                equip_merc_slot(b, G, player, merc, "usk ", 345, 1); // Andariel's Visage (Helm)
            } else if (g_merc_idx == 1) {
                equip_merc_slot(b, G, player, merc, "uld ", 317, 3); // Leviathan (Body Armor)
            } else {
                // Match merc weapon class: Act 1 Rogue=271 (Windforce), Act 3/5=359/560/561 (Azurewrath), Act 2=338 (Reaper's Toll)
                if (mcls == 271) equip_merc_slot(b, G, player, merc, "6lw ", 266, 4);
                else if (mcls == 359 || mcls == 560 || mcls == 561) equip_merc_slot(b, G, player, merc, "7cr ", 301, 4);
                else equip_merc_slot(b, G, player, merc, "7s8 ", 326, 4);
            }
            g_merc_idx++;
            g_merc_next_tick = tq + 6;
            if (g_merc_idx >= 3) {
                g_merc_idx = -1;
                LOG("modmenu: finished equipping endgame merc kit");
            }
        }
    }

        // 1. Build Preset: separate one-shot APPLY PRESET setup from Quick-Restart stat/hotbar restore
    int want_build = atomic_load(&g_active_build);
    int full_req   = atomic_exchange(&g_pending_full_setup, 0);
    if (want_build != g_applied_build || (full_req > 0 && full_req == want_build)) {
        if (g_applied_build > 0) apply_build_stats(b, G, player, g_applied_build, -1, 0);
        if (want_build > 0) {
            int do_full = (full_req == want_build);
            apply_build_stats(b, G, player, want_build, +1, do_full);
            if (alive && do_full) atomic_store(&g_pending_heal, 1);
            if (pcls == (int)k_builds[want_build].cls) {
                apply_hotbar_bindings(b, want_build);
                g_hb_build_id = want_build;
                g_hb_next_tick = tq + 15;
                if (do_full) {
                    g_eq_build_id = want_build;
                    g_eq_idx = 0;
                    g_eq_next_tick = tq + 4;
                }
            }
            LOG("modmenu: %s build preset #%d (class %d)", do_full ? "applied FULL" : "restored overlay+hotbar for", want_build, pcls);
        } else {
            g_eq_build_id = 0;
            g_eq_idx = 0;
            g_hb_build_id = 0;
        }
        g_applied_build = want_build;
    }

    // 1a. Re-apply hotbar bindings after 15 ticks (after client receives all 0x3b skills & oskills)
    if (g_hb_build_id >= 1 && g_hb_build_id <= 16 && alive && tq >= g_hb_next_tick) {
        ensure_active_oskills(b, player, g_hb_build_id);
        apply_hotbar_bindings(b, g_hb_build_id);
        g_hb_build_id = 0;
        LOG("modmenu: bound primary & secondary hotbar skills for build");
    }

    // 1a-2. Keep oskills (Teleport / BO / BC) synced on client player after gear equips / swaps
    if (alive && (tq % 25 == 0)) {
        ensure_active_oskills(b, player, want_build);
    }

    // 1a-2b. v6 AI Squad Summoner, Formation Regroup, Tactical Stance & Merc Aura
    if (atomic_exchange(&g_pending_dismiss_squad, 0) && alive) {
        int nk = dismiss_summoned_squad(b, G, player);
        LOG("modmenu: dismissed %d summoned squadmates (kept merc)", nk);
    }
    int sq_req = atomic_exchange(&g_pending_squad_summon, 0);
    if (sq_req > 0 && alive) {
        queue_squad_summon(sq_req, atomic_load(&g_squad_stance), tq);
        LOG("modmenu: queued AI squad summon mode %d (%d summons)", sq_req, g_sq_len);
    }
    if (g_sq_idx < g_sq_len && alive && tq >= g_sq_next_tick) {
        // Cast cleanly when standing (mode 1 or 5) so we never interrupt movement
        if (pmode == 1 || pmode == 5) {
            static const int8_t k_sq_off[8][2] = {
                { 2, 0 }, { -2, 0 }, { 0, 2 }, { 0, -2 }, { 2, 2 }, { -2, 2 }, { 2, -2 }, { -2, -2 }
            };
            int sk = g_sq_queue[g_sq_idx];
            if (sk == SKILL_REVIVE) {
                int cx = 0, cy = 0;
                if (find_nearby_monster((uint64_t)(uintptr_t)b, G, player, 35, 1, &cx, &cy)) {
                    cast_skill_at_xy(b, G, player, SKILL_REVIVE, 35, cx, cy);
                } else {
                    g_sq_idx = g_sq_len; // no more corpses nearby
                }
            } else {
                cast_squad_skill(b, G, player, sk, k_sq_off[g_sq_idx & 7][0], k_sq_off[g_sq_idx & 7][1]);
            }
            g_sq_idx++;
            g_sq_next_tick = tq + 10;
            g_sq_wait_start = tq;
            if (g_sq_idx >= g_sq_len) {
                g_sq_len = 0;
                g_sq_idx = 0;
                pump_squad_stats_and_aura(b, G, player);
                LOG("modmenu: finished summoning AI squad");
            }
        } else if (tq > g_sq_wait_start + 150) {
            // Timeout if player kept running nonstop for 6s
            g_sq_len = 0;
            g_sq_idx = 0;
        }
    }
    int ally_cls = atomic_exchange(&g_pending_ally_spawn, 0);
    if (ally_cls > 0 && alive) {
        int cnt = (ally_cls == 391) ? 3 : 1;
        spawn_friendly_boss_ally(b, G, player, ally_cls, cnt);
    }
    if (atomic_exchange(&g_pending_squad_regroup, 0) && alive) {
        int mv = regroup_squad_around_player(b, G, player, 1, 0);
        mv += regroup_boss_allies(b, G, player, 1, 0);
        LOG("modmenu: regrouped %d squadmates into formation", mv);
    } else if (alive && atomic_load(&g_squad_regroup) && (tq % 15 == 0)) {
        int max_d = (atomic_load(&g_squad_stance) == 2) ? 16 : 26;
        regroup_squad_around_player(b, G, player, 0, max_d);
        regroup_boss_allies(b, G, player, 0, max_d);
    }

    // 1a-2c. Walk Through Walls (No-Clip)
    int want_noclip = atomic_load(&g_no_clip);
    if (alive && want_noclip) {
        apply_no_clip(b, player, 1);
        g_applied_no_clip = 1;
    } else if (g_applied_no_clip) {
        apply_no_clip(b, player, 0);
        g_applied_no_clip = 0;
    }

    // 1a-2d. Chaos Mode / 1-Tap Monster Riot: cast Lv 40 Confuse directly onto nearest hostile pack!
    int riot_req = atomic_exchange(&g_pending_riot, 0);
    int chaos_on = atomic_load(&g_chaos_mode);
    if (alive && (riot_req || (chaos_on && tq >= g_last_chaos_tick + 50 && (pmode == 1 || pmode == 5)))) {
        int mx = 0, my = 0;
        if (find_nearby_monster((uint64_t)(uintptr_t)b, G, player, 45, 0, &mx, &my)) {
            cast_skill_at_xy(b, G, player, SKILL_CONFUSE, 40, mx, my);
            g_last_chaos_tick = tq;
            if (riot_req) LOG("modmenu: triggered Monster Riot (Lv 40 Confuse at %d,%d)", mx, my);
        } else if (riot_req) {
            int px = 0, py = 0;
            if (unit_xy_pos(player, &px, &py)) cast_skill_at_xy(b, G, player, SKILL_CONFUSE, 40, px, py);
            g_last_chaos_tick = tq;
        }
    }
    if (alive && (tq % 20 == 0)) {
        pump_squad_stats_and_aura(b, G, player);
    }

    // 1a-3. Full Map Reveal (Maphack) — handled on client thread when dm_modmenu_client_tick is wired
    if (alive && atomic_load(&g_map_reveal) && !atomic_load(&g_client_tick_seen)) {
        step_full_map_reveal(b, G, player, tq);
    } else if (g_mr_lv_done || g_mr_lv_seen) {
        g_mr_lv_seen = 0;
        g_mr_lv_done = 0;
        g_mr_next_room = 0;
    }

    // 1b. Step through auto-equip queue (1 item every 6 ticks so dm_item_equip cleanly equips each slot)
    if (g_eq_build_id >= 1 && g_eq_build_id <= 16 && alive && tq >= g_eq_next_tick) {
        const build_preset_t *bp = &k_builds[g_eq_build_id];
        while (g_eq_idx < 13 && !bp->gear[g_eq_idx].code) g_eq_idx++;
        if (g_eq_idx < 13) {
            give_and_equip_item(b, G, player, &bp->gear[g_eq_idx]);
            g_eq_idx++;
            g_eq_next_tick = tq + 6;
        } else {
            int done_bid = g_eq_build_id;
            g_eq_build_id = 0;
            ensure_active_oskills(b, player, done_bid);
            if (pcls == (int)k_builds[done_bid].cls) apply_hotbar_bindings(b, done_bid);
            atomic_store(&g_pending_heal, 1);
            LOG("modmenu: finished auto-equipping full build kit & finalized hotbar");
        }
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

    // 4. Re-equip / Drop Build Full Kit on demand
    int drop_bid = atomic_exchange(&g_pending_drop_build, 0);
    if (drop_bid >= 1 && drop_bid <= 16 && alive) {
        ensure_endgame_floor(b, player);
        g_eq_build_id = drop_bid;
        g_eq_idx = 0;
        g_eq_next_tick = tq + 2;
        LOG("modmenu: queued full kit equip for build #%d", drop_bid);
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
            spawn_item_ilvl(b, G, player, k_random_uniques[idx], 7, 110, -1);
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

    // 7. God Mode, Full Heal, Infinite Mana (ONLY while alive)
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
            attach_oskill_node(b, player, SKILL_TELEPORT, 1);
            uint64_t cpl = get_client_player(b, player);
            if (cpl) attach_oskill_node(b, cpl, SKILL_TELEPORT, 1);
        }
        g_applied_tp = want_tp;
    }

    int want_bo = atomic_load(&g_grant_bo) ? 6 : 0;
    if (g_applied_bo < 0) g_applied_bo = 0;
    if (want_bo != g_applied_bo) {
        add_stat_layer_delta(b, player, STAT_OSKILL, SKILL_BATTLE_ORDERS, want_bo - g_applied_bo);
        add_stat_layer_delta(b, player, STAT_OSKILL, SKILL_BATTLE_COMMAND, want_bo - g_applied_bo);
        if (want_bo) {
            attach_oskill_node(b, player, SKILL_BATTLE_ORDERS, 6);
            attach_oskill_node(b, player, SKILL_BATTLE_COMMAND, 6);
            uint64_t cpl = get_client_player(b, player);
            if (cpl) {
                attach_oskill_node(b, cpl, SKILL_BATTLE_ORDERS, 6);
                attach_oskill_node(b, cpl, SKILL_BATTLE_COMMAND, 6);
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

// Client-thread Full Map Reveal (runs on the exact same main thread as dm_world.c's w_map_mark_step)
void dm_modmenu_client_tick(uint8_t *b) {
    atomic_store(&g_client_tick_seen, 1);
    static uint64_t c_lv_seen = 0, c_lv_done = 0;
    static uint32_t c_wait = 0;
    if (!b || !atomic_load(&g_map_reveal)) {
        c_lv_seen = 0;
        c_lv_done = 0;
        c_wait = 0;
        return;
    }
    uint32_t cid = *(volatile uint32_t *)(uintptr_t)(b + DA(0x2d20e4c));
    if (!cid) return;
    uint64_t pl = ((uint64_t (*)(uint32_t))(uintptr_t)(b + DA(0x45f9d0)))(cid);
    if (!pl) return;
    uint64_t pp = rd64(pl + 0x38);
    uint64_t r1 = pp ? rd64(pp + 0x20) : 0;
    uint64_t r2 = r1 ? rd64(r1 + 0x18) : 0;
    uint64_t lv = r2 ? rd64(r2 + 0x90) : 0;
    if (!lv) return;

    extern _Atomic int g_dm_game_ver;
    int ver = atomic_load(&g_dm_game_ver);
    if (ver < 0 || ver > 3) return;

    if (lv != c_lv_seen) {
        c_lv_seen = lv;
        c_wait = 20;
        return;
    }
    if (lv == c_lv_done) return;
    if (c_wait > 0) { c_wait--; return; }

    uint32_t lvno = *(volatile uint32_t *)(uintptr_t)(lv + 0x1f8);
    if (lvno == 1 || lvno == 40 || lvno == 75 || lvno == 103 || lvno == 109) {
        c_lv_done = lv;
        return;
    }

    uint64_t map = rd64(lv + 0x1c8);
    uint64_t cb  = map ? rd64(map + 0x838) : 0;
    if (!cb) return;

    int revealed = 0, total = 0;
    for (uint64_t r = rd64(lv + 0x10); r && total < 4096; r = rd64(r + 0x48), total++) {
        ((void (*)(int, uint64_t))(uintptr_t)(b + DA(0x52dcc0)))(ver, r);
        uint64_t ar = rd64(r + 0x58);
        if (ar) {
            ((void (*)(uint64_t))(uintptr_t)cb)(ar);
            revealed++;
        }
    }
    c_lv_done = lv;
    LOG("modmenu: client-thread full map revealed for level %u (ver=%d, %d/%d rooms)", lvno, ver, revealed, total);
}
