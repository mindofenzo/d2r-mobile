#ifndef DM_MODMENU_H
#define DM_MODMENU_H

#include <stdint.h>

// Toggle / selector keys passed from Android ModMenuOverlay via JNI
enum {
    DM_MOD_GOD_MODE   = 0,  // 0 = Off, 1 = On (Player + Friendly Allies full HP & Stamina)
    DM_MOD_INF_MANA   = 1,  // 0 = Off, 1 = On (Player full Mana)
    DM_MOD_ONE_HIT    = 2,  // 0 = Off, 1 = On (Hostile monsters set to 1 HP)
    DM_MOD_XP_MUL     = 3,  // 1, 2, 5, 10, 25
    DM_MOD_GOLD_MUL   = 4,  // 1, 5, 10, 50
    DM_MOD_SPEED_LVL  = 5,  // 0 = 1x, 1 = 1.5x, 2 = 2x, 3 = 3x (FRW / IAS / FCR)
    DM_MOD_DROP_LVL   = 6,  // 0 = Off, 1 = 5x, 2 = 10x, 3 = 25x, 4 = 100x (MF + ItemRatio + NoDrop)
};

// One-shot action IDs triggered from ModMenuOverlay
enum {
    DM_MOD_ACT_STAT_PTS   = 1,  // +10 Unspent Stat Points
    DM_MOD_ACT_SKILL_PTS  = 2,  // +5 Unspent Skill Points
    DM_MOD_ACT_GOLD_100K  = 3,  // +100,000 Gold (person + stash overflow)
    DM_MOD_ACT_FULL_HEAL  = 4,  // Instant full HP / Mana / Stamina
    DM_MOD_ACT_RESET_ALL  = 5,  // Turn off all toggles & multipliers
};

void dm_modmenu_set(int key, int value);
int  dm_modmenu_get(int key);
void dm_modmenu_action(int action);
int  dm_modmenu_in_game(void);

// Called from diag.c on every server tick (player == 0 when not in a game)
void dm_modmenu_server_tick(uint8_t *b, uint64_t G, uint64_t player);

#endif
