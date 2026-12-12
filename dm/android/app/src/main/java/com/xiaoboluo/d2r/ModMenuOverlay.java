package com.xiaoboluo.d2r;

import android.content.Context;
import android.graphics.Color;
import android.graphics.Typeface;
import android.graphics.drawable.GradientDrawable;
import android.util.TypedValue;
import android.view.Gravity;
import android.view.MotionEvent;
import android.view.View;
import android.widget.FrameLayout;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.TextView;
import android.widget.Toast;

/**
 * In-app floating mod menu overlay v6.3 for D2R Mobile (non-root, no SYSTEM_ALERT_WINDOW required).
 * Renders a draggable "MOD" pill over the game surface and expands into a 5-tab Diablo-styled
 * control panel (Presets, Squad, Hero, Loot, World) wired directly to dm/host/dm_modmenu.c via JNI.
 */
final class ModMenuOverlay extends FrameLayout {
    // Toggle / selector keys (must match dm/host/dm_modmenu.h)
    private static final int KEY_GOD_MODE     = 0;
    private static final int KEY_INF_MANA     = 1;
    private static final int KEY_ONE_HIT      = 2;
    private static final int KEY_XP_MUL       = 3;
    private static final int KEY_GOLD_MUL     = 4;
    private static final int KEY_SPEED_LVL    = 5;
    private static final int KEY_DROP_LVL     = 6;
    private static final int KEY_GRANT_TP     = 7;
    private static final int KEY_GRANT_BO     = 8;
    private static final int KEY_ALL_SKILLS   = 9;
    private static final int KEY_MAX_RES      = 10;
    private static final int KEY_CRIT_MODE    = 11;
    private static final int KEY_INF_DUR      = 12;
    private static final int KEY_DIFF_LVL     = 13;
    private static final int KEY_PLAYER_CLASS = 14;
    private static final int KEY_ACTIVE_BUILD = 15;
    private static final int KEY_MAP_REVEAL    = 16;
    private static final int KEY_SQUAD_STANCE  = 17;
    private static final int KEY_SQUAD_POWER   = 18;
    private static final int KEY_SQUAD_REGROUP = 19;
    private static final int KEY_MERC_ROLE     = 20;
    private static final int KEY_MERC_AURA     = 21;
    private static final int KEY_NO_CLIP       = 22;
    private static final int KEY_CHAOS_MODE    = 23;

    // One-shot action IDs (must match dm/host/dm_modmenu.h)
    private static final int ACT_STAT_PTS      = 1;
    private static final int ACT_SKILL_PTS     = 2;
    private static final int ACT_GOLD_100K     = 3;
    private static final int ACT_FULL_HEAL     = 4;
    private static final int ACT_RESET_ALL     = 5;
    private static final int ACT_IDENT_ALL     = 10;
    private static final int ACT_PACK_ENIGMA   = 11;
    private static final int ACT_PACK_SPIRIT   = 12;
    private static final int ACT_PACK_INSIGHT  = 13;
    private static final int ACT_PACK_INFINITY = 14;
    private static final int ACT_PACK_RESPEC   = 15;
    private static final int ACT_DROP_UNIQUES  = 16;
    private static final int ACT_REVERT_PRESET = 17;
    private static final int ACT_UNLOCK_ALL    = 18;
    private static final int ACT_KIT_MERC      = 19;
    private static final int ACT_DROP_SUNDER       = 20;
    private static final int ACT_SUMMON_HERO_SQUAD = 21;
    private static final int ACT_SUMMON_FULL_PACK  = 22;
    private static final int ACT_REGROUP_SQUAD     = 23;
    private static final int ACT_MONSTER_RIOT      = 24;
    private static final int ACT_SUMMON_DEMON_SQUAD = 25;
    private static final int ACT_REVIVE_ENEMIES     = 26;
    private static final int ACT_DISMISS_SQUAD      = 27;
    private static final int ACT_WARP_BASE         = 100;
    private static final int ACT_DROP_BUILD    = 500;
    private static final int ACT_SPAWN_BASE    = 1000;
    private static final int ACT_ALLY_BASE     = 2000;

    private static final int[] XP_VALUES         = { 1, 2, 5, 10, 25 };
    private static final int[] GOLD_VALUES       = { 1, 5, 10, 50 };
    private static final int[] ALL_SKILLS_VALUES = { 0, 2, 5, 10 };
    private static final String[] SPEED_LABELS   = { "1x", "1.5x", "2x", "3x" };
    private static final String[] DROP_LABELS    = { "Off", "5x", "10x", "25x", "100x" };
    private static final String[] DIFF_LABELS    = { "Normal 1x", "Story 0.5x", "Heroic 2x", "Brutal 4x" };
    private static final String[] STANCE_LABELS  = { "Balanced", "Vanguard", "Bodyguard", "Support" };
    private static final String[] MROLE_LABELS   = { "Boss Melter", "CC Tank", "Speed Clear" };
    private static final String[] MAURA_LABELS   = { "Off", "Conviction", "Fanaticism", "Meditation", "Holy Freeze", "Concentrate" };

    private static final String[] CLASS_SHORT = { "AMA", "SOR", "NEC", "PAL", "BAR", "DRU", "ASN", "WLK" };
    private static final String[] CLASS_FULL  = {
        "Amazon", "Sorceress", "Necromancer", "Paladin",
        "Barbarian", "Druid", "Assassin", "Warlock"
    };

    private static final class BuildInfo {
        final int id;
        final int cls;
        final String name;
        final String subtitle;
        final String howToPlay;
        final String skillsText;
        final String statsText;

        BuildInfo(int id, int cls, String name, String subtitle, String howToPlay, String skillsText, String statsText) {
            this.id = id;
            this.cls = cls;
            this.name = name;
            this.subtitle = subtitle;
            this.howToPlay = howToPlay;
            this.skillsText = skillsText;
            this.statsText = statsText;
        }
    }

    // 16 iconic D2R presets (2 per class x 8 classes) matching k_builds[1..16] in dm_modmenu.c
    private static final BuildInfo[] BUILDS = {
        // Class 0: Amazon
        new BuildInfo(1, 0, "Lightning Javazon", "S-Tier AoE & Boss Melter",
            "Throw Lightning Fury into packs (pierce triggers massive chain bolts). Swap to Charged Strike in melee to delete Act Bosses in seconds. Keep Valkyrie up as a tank.",
            "Maxed: Lightning Fury, Charged Strike, Ltng Strike, Power Strike, Ltng Bolt, Pierce, Valkyrie",
            "Auto-Applied: +14 Skills, 95 IAS, -55% Enemy Ltng Res, +25% Ltng Dmg, Max Res, CBF, Enigma TP & CtA BO"),
        new BuildInfo(2, 0, "Multishot / Strafe Bowazon", "Fast Screen-Clearing Physical",
            "Cast Valkyrie, then sweep packs with Multiple Shot from afar or hold Strafe to auto-aim fast targets. Use Guided Arrow on bosses so every shot hits.",
            "Maxed: Multiple Shot, Strafe, Guided Arrow, Critical Strike, Penetrate, Pierce, Valkyrie",
            "Auto-Applied: +10 Skills, 120 IAS, +350% ED, 75% DS, 35% CB, 12% LL, 85 FRW, Max Res, CBF, TP & BO"),

        // Class 1: Sorceress
        new BuildInfo(3, 1, "Blizzard Sorceress", "S-Tier Solo & MF Classic",
            "Cast Frozen Armor and BO. Drop Blizzard on packs and weave Ice Blast or Glacial Spike between cooldowns to freeze enemies in place. Static Field bosses first.",
            "Maxed: Blizzard, Ice Blast, Glacial Spike, Ice Bolt, Cold Mastery, Static Field, Frozen Armor, Teleport",
            "Auto-Applied: +16 Skills, 105 FCR, +40% Cold Dmg, -60% Enemy Cold Res, +220% MF, Max Res, CBF & CtA BO"),
        new BuildInfo(4, 1, "ES Nova Sorceress", "S-Tier Speed Clear Tank",
            "Keep Energy Shield active (your mana pool absorbs damage). Teleport straight into packs, tap Static Field once, then spam Nova until the screen pops.",
            "Maxed: Nova, Static Field, Lightning Mastery, Telekinesis, Energy Shield, Warmth, Teleport",
            "Auto-Applied: +15 Skills, 105 FCR, -70% Enemy Ltng Res, +25% Ltng Dmg, +500% Mana Regen, +120% Mana & BO"),

        // Class 2: Necromancer
        new BuildInfo(5, 2, "Summoner (Fishymancer)", "S-Tier Relaxed Army Clear",
            "Raise your Skeleton army and Clay Golem. Curse packs with Amplify Damage (or Decrepify on bosses). As soon as 1-2 mobs drop, spam Corpse Explosion to clear the room.",
            "Maxed: Raise Skeleton, Skeleton Mastery, Corpse Explosion, Amplify Dmg, Clay Golem, Summon Res, Decrepify, Bone Armor",
            "Auto-Applied: +18 Skills, 125 FCR, Max Res, CBF, +220% MF, +300% Mana Regen, Enigma TP & CtA BO"),
        new BuildInfo(6, 2, "Poison Nova Necro", "S-Tier Endgame AoE",
            "Cast Lower Resist on packs, Teleport in, tap Poison Nova (re-cast every 2s), and finish stragglers with Corpse Explosion. Keep Bone Armor & Clay Golem active.",
            "Maxed: Poison Nova, Poison Explosion, Poison Dagger, Lower Resist, Corpse Explosion, Clay Golem, Bone Armor",
            "Auto-Applied: +16 Skills, 125 FCR, -65% Enemy Pois Res, +35% Pois Dmg, Max Res, CBF, Enigma TP & CtA BO"),

        // Class 3: Paladin
        new BuildInfo(7, 3, "Blessed Hammer (Hammerdin)", "S-Tier Iconic All-Rounder",
            "Keep Holy Shield and Concentration aura active. Teleport right below/left of enemies and spin Blessed Hammers—magic damage shreds almost every area in the game.",
            "Maxed: Blessed Hammer, Concentration, Vigor, Blessed Aim, Holy Shield",
            "Auto-Applied: +16 Skills, 125 FCR, +95% All Res (+15 Max), CBF, +75% Life/Mana, +220% MF, Enigma TP & CtA BO"),
        new BuildInfo(8, 3, "FoH / Smiter Hybrid", "S-Tier Chaos & Uber Boss Killer",
            "Run Conviction and cast Fist of the Heavens into packs (Holy Bolts obliterate Demons & Undead). For bosses, switch aura to Fanaticism and hold Smite—never misses!",
            "Maxed: Fist of the Heavens, Holy Bolt, Conviction, Holy Shield, Smite, Fanaticism",
            "Auto-Applied: +14 Skills, 125 FCR, 75 IAS, 75% CB, 50% DS, -35% Enemy Ltng Res, Max Res, Enigma TP & BO"),

        // Class 4: Barbarian
        new BuildInfo(9, 4, "War Cry (Singer Barb)", "Tanky AoE Stun Caster",
            "Buff with Battle Command and Battle Orders. Teleport into packs, cast Battle Cry on tough elites, and spam War Cry to stun-lock and shred mobs. Use Find Item on elite corpses!",
            "Maxed: War Cry, Battle Cry, Taunt, Howl, Battle Orders, Battle Command, Find Item, Natural Resistance",
            "Auto-Applied: +16 Skills, 105 FCR, +500% Mana Regen, +100% Max Mana, +250% MF, Max Res, CBF & Enigma TP"),
        new BuildInfo(10, 4, "Whirlwind / Berserk Barb", "Classic Melee Shredder",
            "Keep Battle Command and Battle Orders active. Spin short triangles through packs with Whirlwind to leech endlessly; use Berserk on Physical Immunes and bosses.",
            "Maxed: Whirlwind, Blade Mastery, Berserk, Battle Orders, Battle Command, Iron Skin, Natural Res, Find Item",
            "Auto-Applied: +10 Skills, 100 IAS, +400% ED, 85% DS, 65% CB, 15% LL, 10% ML, +250% AR, Max Res, CBF & TP"),

        // Class 5: Druid
        new BuildInfo(11, 5, "Wind Druid (Tornado)", "Dual Cold/Phys Safe Caster",
            "Keep Cyclone Armor, Hurricane, Oak Sage, and Grizzly up. Teleport onto packs so Hurricane slows/chills them, then aim Tornadoes slightly past targets to hit cleanly.",
            "Maxed: Tornado, Hurricane, Cyclone Armor, Twister, Oak Sage, Summon Grizzly",
            "Auto-Applied: +16 Skills, 99 FCR, -35% Enemy Cold Res, +25% Cold Dmg, +75% Life/Mana, Max Res, TP & BO"),
        new BuildInfo(12, 5, "Fire Druid (Fissure/Arma)", "Explosive Dual Fire/Phys",
            "Keep Armageddon, Oak Sage, and Grizzly active. Drop Fissure under moving packs (enemies take huge ticks walking through it) and cast Volcano right under stationary bosses.",
            "Maxed: Fissure, Armageddon, Volcano, Molten Boulder, Firestorm, Oak Sage, Summon Grizzly",
            "Auto-Applied: +16 Skills, 99 FCR, -60% Enemy Fire Res, +35% Fire Dmg, +75% Life/Mana, Max Res, TP & BO"),

        // Class 6: Assassin
        new BuildInfo(13, 6, "Lightning Trapsin", "S-Tier Safe Solo Clearer",
            "Keep Fade active. Drop 4 Lightning Sentries + 1 Death Sentry per pack (Death Sentry's Corpse Explosion wipes the whole screen). Use Cloak of Shadows & Mind Blast for safety.",
            "Maxed: Lightning Sentry, Death Sentry, Charged Bolt Sentry, Shock Web, Fade, Mind Blast, Cloak of Shadows, Weapon Block",
            "Auto-Applied: +16 Skills, 65 IAS (Max Trap Speed), 102 FCR, -55% Enemy Ltng Res, +25% Ltng Dmg, Max Res, TP & BO"),
        new BuildInfo(14, 6, "Phoenix Strike (Mosaic)", "S-Tier Elemental Martial Arts",
            "Keep Fade up. Build charges with Phoenix Strike (2 charges = Chain Ltng), Claws of Thunder, and Blades of Ice, then unleash with Dragon Talon kicks to detonate screens.",
            "Maxed: Phoenix Strike, Claws of Thunder, Blades of Ice, Fists of Fire, Dragon Talon, Fade, Weapon Block, Cloak",
            "Auto-Applied: +14 Skills, 100 IAS, +35% All Elem Dmg, -45% All Enemy Elem Res, 60% CB, 15% LL, Max Res, TP & BO"),

        // Class 7: Warlock
        new BuildInfo(15, 7, "Echoing Strike / Hex Purge", "S-Tier Patch 3.2 Powerhouse",
            "Summon Defilers for shared damage, keep Hex Purge & Hex Siphon active, and throw Echoing Strike (aim further away to focus all 5 blades on bosses). Use Blade Warp or Teleport to zip between packs.",
            "Maxed: Echoing Strike, Hex Purge, Mirrored Blades, Hex Bane, Hex Siphon, Eldritch Blast, Demonic Mastery, Summon Defiler, Blade Warp",
            "Auto-Applied: +14 Skills, 125 FCR, 85 IAS, +250% ED, 65% DS, 40% CB, 12% LL, Max Res, CBF, TP & BO"),
        new BuildInfo(16, 7, "Apocalypse / Blood Boil", "S-Tier Fire & Minion Detonator",
            "Keep Hex Siphon up (infinite mana on kill) and Summon Tainted minions. Blanket rooms with Apocalypse & Flame Wave, and trigger Blood Boil on your demons for huge AoE bursts.",
            "Maxed: Apocalypse, Flame Wave, Ring of Fire, Blood Boil, Blood Oath, Engorge, Summon Tainted, Hex Siphon",
            "Auto-Applied: +16 Skills, 125 FCR, -60% Enemy Fire Res, +40% Fire Dmg, +400% Mana Regen, +75% Life/Mana, TP & BO"),
    };

    private final TextView pill;
    private final LinearLayout panel;
    private final TextView statusBadge;

    private final TextView[] tabBtns = new TextView[5];
    private final LinearLayout[] tabBodies = new LinearLayout[5];

    // Presets tab views
    private final TextView activeBuildBanner;
    private final TextView clearBuildBtn;
    private final TextView[] classBtns = new TextView[8];
    private final LinearLayout presetCardsContainer;
    private int selectedClass = 0;
    private boolean userPickedClass = false;

    // Stateful control buttons refreshed from native state
    private final TextView squadStanceBtn, squadPowerBtn, squadRegroupBtn, mercRoleBtn, mercAuraBtn;
    private final TextView tpBtn, boBtn, allSkillsBtn, speedBtn, noClipBtn;
    private final TextView diffBtn, mapRevealBtn, chaosBtn;
    private final TextView xpBtn, goldBtn, dropBtn, durBtn;
    private final TextView godBtn, manaBtn, resBtn, critBtn, ohkBtn;

    private boolean expanded;

    ModMenuOverlay(Context ctx) {
        super(ctx);
        setClickable(false);
        setFocusable(false);

        // 1. Draggable floating "MOD" pill
        pill = new TextView(ctx);
        pill.setText("MOD");
        pill.setTextColor(0xFFE8C678);
        pill.setTypeface(Typeface.DEFAULT_BOLD);
        pill.setTextSize(TypedValue.COMPLEX_UNIT_SP, 12);
        pill.setGravity(Gravity.CENTER);
        pill.setPadding(dp(12), dp(6), dp(12), dp(6));
        pill.setBackground(makeBox(0xCC161010, 0xFFB83A2A, dp(16), dp(1.5f)));
        pill.setElevation(dp(6));

        FrameLayout.LayoutParams pillLp = new FrameLayout.LayoutParams(
                LayoutParams.WRAP_CONTENT, LayoutParams.WRAP_CONTENT);
        pillLp.gravity = Gravity.TOP | Gravity.END;
        pillLp.topMargin = dp(18);
        pillLp.rightMargin = dp(76);
        addView(pill, pillLp);
        attachDragAndTap(pill);

        // 2. Collapsible Diablo-themed control panel
        panel = new LinearLayout(ctx);
        panel.setOrientation(LinearLayout.VERTICAL);
        panel.setBackground(makeBox(0xEE120D0D, 0xFF8C2D22, dp(12), dp(1.5f)));
        panel.setPadding(dp(11), dp(9), dp(11), dp(9));
        panel.setElevation(dp(10));
        panel.setVisibility(View.GONE);
        panel.setClickable(true); // block touches from leaking into the game behind the open panel

        // Header row
        LinearLayout header = new LinearLayout(ctx);
        header.setOrientation(LinearLayout.HORIZONTAL);
        header.setGravity(Gravity.CENTER_VERTICAL);
        header.setPadding(0, 0, 0, dp(6));

        TextView title = new TextView(ctx);
        title.setText("D2R MOD MENU v6.3");
        title.setTextColor(0xFFF0CE82);
        title.setTypeface(Typeface.DEFAULT_BOLD);
        title.setTextSize(TypedValue.COMPLEX_UNIT_SP, 13);
        header.addView(title, new LinearLayout.LayoutParams(0, LayoutParams.WRAP_CONTENT, 1f));

        statusBadge = new TextView(ctx);
        statusBadge.setTextSize(TypedValue.COMPLEX_UNIT_SP, 10);
        statusBadge.setTypeface(Typeface.DEFAULT_BOLD);
        statusBadge.setPadding(dp(6), dp(2), dp(6), dp(2));
        LinearLayout.LayoutParams badgeLp = new LinearLayout.LayoutParams(
                LayoutParams.WRAP_CONTENT, LayoutParams.WRAP_CONTENT);
        badgeLp.rightMargin = dp(6);
        header.addView(statusBadge, badgeLp);

        TextView closeBtn = new TextView(ctx);
        closeBtn.setText("✕");
        closeBtn.setTextColor(0xFFCCCCCC);
        closeBtn.setTextSize(TypedValue.COMPLEX_UNIT_SP, 14);
        closeBtn.setPadding(dp(8), dp(2), dp(4), dp(2));
        closeBtn.setOnClickListener(v -> setExpanded(false));
        header.addView(closeBtn);
        panel.addView(header);

        // 5-tab selector bar
        LinearLayout tabBar = new LinearLayout(ctx);
        tabBar.setOrientation(LinearLayout.HORIZONTAL);
        tabBar.setPadding(0, 0, 0, dp(6));
        String[] tabNames = { "PRESETS", "SQUAD", "HERO", "LOOT", "WORLD" };
        for (int i = 0; i < 5; i++) {
            final int idx = i;
            TextView tb = new TextView(ctx);
            tb.setText(tabNames[i]);
            tb.setTypeface(Typeface.DEFAULT_BOLD);
            tb.setTextSize(TypedValue.COMPLEX_UNIT_SP, 9.5f);
            tb.setGravity(Gravity.CENTER);
            tb.setPadding(dp(2), dp(6), dp(2), dp(6));
            tb.setOnClickListener(v -> selectTab(idx));
            LinearLayout.LayoutParams tlp = new LinearLayout.LayoutParams(0, LayoutParams.WRAP_CONTENT, 1f);
            if (i < 4) tlp.rightMargin = dp(3);
            tabBar.addView(tb, tlp);
            tabBtns[i] = tb;
        }
        panel.addView(tabBar);

        // Scrollable tab container
        ScrollView scroll = new ScrollView(ctx);
        FrameLayout tabContainer = new FrameLayout(ctx);

        // ==================== TAB 0: PRESETS ====================
        LinearLayout presetsTab = makeTabBody(ctx);

        // Active build status bar + Clear button
        LinearLayout activeRow = new LinearLayout(ctx);
        activeRow.setOrientation(LinearLayout.HORIZONTAL);
        activeRow.setGravity(Gravity.CENTER_VERTICAL);
        activeRow.setPadding(dp(8), dp(5), dp(6), dp(5));
        activeRow.setBackground(makeBox(0xFF1E1615, 0xFF55322A, dp(8), dp(1)));

        activeBuildBanner = new TextView(ctx);
        activeBuildBanner.setTextColor(0xFFE8D8B8);
        activeBuildBanner.setTextSize(TypedValue.COMPLEX_UNIT_SP, 11);
        activeBuildBanner.setTypeface(Typeface.DEFAULT_BOLD);
        activeRow.addView(activeBuildBanner, new LinearLayout.LayoutParams(0, LayoutParams.WRAP_CONTENT, 1f));

        clearBuildBtn = new TextView(ctx);
        clearBuildBtn.setText("Revert Lv 1");
        clearBuildBtn.setTextColor(0xFFFF9B8A);
        clearBuildBtn.setTextSize(TypedValue.COMPLEX_UNIT_SP, 10);
        clearBuildBtn.setTypeface(Typeface.DEFAULT_BOLD);
        clearBuildBtn.setPadding(dp(8), dp(3), dp(8), dp(3));
        clearBuildBtn.setBackground(makeBox(0xFF331B19, 0xFF7D3428, dp(6), dp(1)));
        clearBuildBtn.setOnClickListener(v -> {
            if (DmActivity.nativeModInGame() == 0) {
                DmActivity.nativeModSet(KEY_ACTIVE_BUILD, 0);
                refresh();
                return;
            }
            DmActivity.nativeModAction(ACT_REVERT_PRESET);
            DmActivity.nativeModSet(KEY_ACTIVE_BUILD, 0);
            refresh();
            Toast.makeText(getContext(), "Reverting to Lv 1, unequipping & wiping bag...", Toast.LENGTH_SHORT).show();
        });
        activeRow.addView(clearBuildBtn);
        presetsTab.addView(activeRow, rowLp());

        // Build-matched Sunder Charm right next to active preset
        presetsTab.addView(makeActionBtn("+ Add Matching Sunder Charm", ACT_DROP_SUNDER,
                "Added matching Sunder Charm to inventory!"), rowLp());

        presetsTab.addView(makeSectionLabel("SELECT CLASS (AUTO-DETECTS YOUR HERO)"));
        for (int r = 0; r < 2; r++) {
            LinearLayout crow = new LinearLayout(ctx);
            crow.setOrientation(LinearLayout.HORIZONTAL);
            for (int c = 0; c < 4; c++) {
                final int clsIdx = r * 4 + c;
                TextView cb = new TextView(ctx);
                cb.setText(CLASS_SHORT[clsIdx]);
                cb.setTypeface(Typeface.DEFAULT_BOLD);
                cb.setTextSize(TypedValue.COMPLEX_UNIT_SP, 10);
                cb.setGravity(Gravity.CENTER);
                cb.setPadding(dp(4), dp(5), dp(4), dp(5));
                cb.setOnClickListener(v -> {
                    selectedClass = clsIdx;
                    userPickedClass = true;
                    rebuildPresetCards();
                    styleClassButtons();
                });
                LinearLayout.LayoutParams clp = new LinearLayout.LayoutParams(0, LayoutParams.WRAP_CONTENT, 1f);
                if (c < 3) clp.rightMargin = dp(4);
                crow.addView(cb, clp);
                classBtns[clsIdx] = cb;
            }
            presetsTab.addView(crow, rowLp());
        }

        presetCardsContainer = new LinearLayout(ctx);
        presetCardsContainer.setOrientation(LinearLayout.VERTICAL);
        presetsTab.addView(presetCardsContainer, rowLp());
        tabBodies[0] = presetsTab;
        tabContainer.addView(presetsTab);

        // ==================== TAB 1: SQUAD ====================
        LinearLayout squadTab = makeTabBody(ctx);
        squadTab.addView(makeSectionLabel("AI PARTY SUMMONER (WORKS ON ANY CLASS)"));
        TextView sqHint = new TextView(ctx);
        sqHint.setText("Summons Lv 40 skill-casting AI allies (traps, lightning, spells) without using hotbar slots. Stand still ~2s.");
        sqHint.setTextColor(0xFFB5A592);
        sqHint.setTextSize(TypedValue.COMPLEX_UNIT_SP, 9.5f);
        sqHint.setPadding(0, 0, 0, dp(4));
        squadTab.addView(sqHint);

        squadTab.addView(makeButtonPair(ctx,
                "Call Hero Squad", ACT_SUMMON_HERO_SQUAD,
                "Summoning Lv 40 Caster Hero Squad (Trap Shadow Master, Tainted, Defiler, Valk, Mages & Spirit)!",
                "Call Full Pack (Zoo)", ACT_SUMMON_FULL_PACK,
                "Summoning Full Pack (Hero Squad + 3x Dire Wolves, 5x Ravens & Golem)!"), rowLp());
        TextView regroupNowBtn = makeActionBtn("Regroup Formation", ACT_REGROUP_SQUAD,
                "Snapped Merc & all squadmates into formation around you!");
        regroupNowBtn.setBackground(makeBox(0xFF282218, 0xFFE8B95B, dp(8), dp(1)));
        TextView dismissBtn = makeActionBtn("Dismiss Squad", ACT_DISMISS_SQUAD,
                "Dismissed all summoned squadmates (Merc kept safe)!");
        dismissBtn.setTextColor(0xFFFF9B8A);
        LinearLayout sqCtrlRow = new LinearLayout(ctx);
        sqCtrlRow.setOrientation(LinearLayout.HORIZONTAL);
        sqCtrlRow.addView(regroupNowBtn, halfWidthLp(dp(4)));
        sqCtrlRow.addView(dismissBtn, halfWidthLp(0));
        squadTab.addView(sqCtrlRow, rowLp());

        squadTab.addView(makeSectionLabel("ENEMY & DEMON CASTER SQUAD"));
        squadTab.addView(makeButtonPair(ctx,
                "Summon Demon Squad", ACT_SUMMON_DEMON_SQUAD,
                "Summoning Demon Casters (Tainted, Defiler, Goatman, Fire Golem & 4x Mages)!",
                "Recruit Fallen (Revive)", ACT_REVIVE_ENEMIES,
                "Reviving up to 5 nearby slain enemies to fight for you with their skills!"), rowLp());

        squadTab.addView(makeSectionLabel("SQUAD TACTICS & FORMATION"));
        squadStanceBtn = addCycleRow(squadTab, "Squad Stance", () -> {
            int cur = DmActivity.nativeModGet(KEY_SQUAD_STANCE);
            DmActivity.nativeModSet(KEY_SQUAD_STANCE, (cur + 1) % STANCE_LABELS.length);
            refresh();
        });
        squadPowerBtn   = addToggleRow(squadTab, "Lv 85 Hell Squad Power", KEY_SQUAD_POWER);
        squadRegroupBtn = addToggleRow(squadTab, "Auto-Regroup Stuck Allies", KEY_SQUAD_REGROUP);

        squadTab.addView(makeSectionLabel("MERCENARY BUILD & PARTY AURA"));
        mercRoleBtn = addCycleRow(squadTab, "Merc Role Build", () -> {
            int cur = DmActivity.nativeModGet(KEY_MERC_ROLE);
            DmActivity.nativeModSet(KEY_MERC_ROLE, (cur + 1) % MROLE_LABELS.length);
            refresh();
        });
        mercAuraBtn = addCycleRow(squadTab, "Merc Party Aura", () -> {
            int cur = DmActivity.nativeModGet(KEY_MERC_AURA);
            DmActivity.nativeModSet(KEY_MERC_AURA, (cur + 1) % MAURA_LABELS.length);
            refresh();
        });
        squadTab.addView(makeActionBtn("Equip Merc Gear (Lv 85 Uniques)", ACT_KIT_MERC,
                "Equipping Lv 85 endgame gear on Merc! (Hire from Kashya if none)"), rowLp());
        tabBodies[1] = squadTab;
        tabContainer.addView(squadTab);

        // ==================== TAB 2: HERO ====================
        LinearLayout heroTab = makeTabBody(ctx);
        heroTab.addView(makeSectionLabel("SURVIVABILITY & POWER"));
        godBtn  = addToggleRow(heroTab, "God Mode (HP + Squad)", KEY_GOD_MODE);
        manaBtn = addToggleRow(heroTab, "Infinite Mana", KEY_INF_MANA);
        resBtn  = addToggleRow(heroTab, "Max All Resists", KEY_MAX_RES);
        critBtn = addToggleRow(heroTab, "100% Crit (CB + DS)", KEY_CRIT_MODE);
        ohkBtn  = addToggleRow(heroTab, "1-Hit Kill Monsters", KEY_ONE_HIT);

        heroTab.addView(makeSectionLabel("SKILLS & MOBILITY"));
        noClipBtn = addToggleRow(heroTab, "Walk Through Walls (No-Clip)", KEY_NO_CLIP);
        tpBtn = addToggleRow(heroTab, "Teleport (Any Class)", KEY_GRANT_TP);
        boBtn = addToggleRow(heroTab, "Battle Orders (CtA)", KEY_GRANT_BO);
        allSkillsBtn = addCycleRow(heroTab, "+All Skills", () -> {
            int cur = DmActivity.nativeModGet(KEY_ALL_SKILLS);
            int next = ALL_SKILLS_VALUES[0];
            for (int i = 0; i < ALL_SKILLS_VALUES.length; i++) {
                if (ALL_SKILLS_VALUES[i] == cur) {
                    next = ALL_SKILLS_VALUES[(i + 1) % ALL_SKILLS_VALUES.length];
                    break;
                }
            }
            DmActivity.nativeModSet(KEY_ALL_SKILLS, next);
            refresh();
        });
        speedBtn = addCycleRow(heroTab, "Speed (Move/Atk/Cast)", () -> {
            int cur = DmActivity.nativeModGet(KEY_SPEED_LVL);
            DmActivity.nativeModSet(KEY_SPEED_LVL, (cur + 1) % SPEED_LABELS.length);
            refresh();
        });

        heroTab.addView(makeSectionLabel("QUICK POINTS & RECOVERY"));
        heroTab.addView(makeButtonPair(ctx,
                "+10 Stat Pts", ACT_STAT_PTS, "Added +10 Stat Points",
                "+5 Skill Pts", ACT_SKILL_PTS, "Added +5 Skill Points"), rowLp());
        TextView healBtn = makeActionBtn("Full Heal", ACT_FULL_HEAL, "Restored HP / Mana / Stamina");
        TextView resetBtn = makeActionBtn("Reset All Mods", ACT_RESET_ALL, "All mods reset to default");
        resetBtn.setTextColor(0xFFFF9B8A);
        LinearLayout recRow = new LinearLayout(ctx);
        recRow.setOrientation(LinearLayout.HORIZONTAL);
        recRow.addView(healBtn, halfWidthLp(dp(4)));
        recRow.addView(resetBtn, halfWidthLp(0));
        heroTab.addView(recRow, rowLp());
        tabBodies[2] = heroTab;
        tabContainer.addView(heroTab);

        // ==================== TAB 3: LOOT ====================
        LinearLayout lootTab = makeTabBody(ctx);
        lootTab.addView(makeSectionLabel("RATES & QOL"));
        xpBtn = addCycleRow(lootTab, "XP Multiplier", () -> {
            int cur = DmActivity.nativeModGet(KEY_XP_MUL);
            int next = XP_VALUES[0];
            for (int i = 0; i < XP_VALUES.length; i++) {
                if (XP_VALUES[i] == cur) { next = XP_VALUES[(i + 1) % XP_VALUES.length]; break; }
            }
            DmActivity.nativeModSet(KEY_XP_MUL, next);
            refresh();
        });
        goldBtn = addCycleRow(lootTab, "Gold Drops", () -> {
            int cur = DmActivity.nativeModGet(KEY_GOLD_MUL);
            int next = GOLD_VALUES[0];
            for (int i = 0; i < GOLD_VALUES.length; i++) {
                if (GOLD_VALUES[i] == cur) { next = GOLD_VALUES[(i + 1) % GOLD_VALUES.length]; break; }
            }
            DmActivity.nativeModSet(KEY_GOLD_MUL, next);
            refresh();
        });
        dropBtn = addCycleRow(lootTab, "Drop Rate & MF", () -> {
            int cur = DmActivity.nativeModGet(KEY_DROP_LVL);
            DmActivity.nativeModSet(KEY_DROP_LVL, (cur + 1) % DROP_LABELS.length);
            refresh();
        });
        durBtn = addToggleRow(lootTab, "Auto-Repair Gear", KEY_INF_DUR);

        lootTab.addView(makeSectionLabel("BAG & INSTANT LOOT"));
        lootTab.addView(makeButtonPair(ctx,
                "Identify All", ACT_IDENT_ALL, "Identified all items in bag",
                "+100k Gold", ACT_GOLD_100K, "Added +100,000 Gold"), rowLp());
        lootTab.addView(makeButtonPair(ctx,
                "Respec Token", ACT_PACK_RESPEC, "Dropped Token of Absolution",
                "3x Random Uniques", ACT_DROP_UNIQUES, "Dropped 3 random ilvl-110 uniques!"), rowLp());

        lootTab.addView(makeSectionLabel("RUNEWORD PACKS"));
        lootTab.addView(makeButtonPair(ctx,
                "Enigma Runes", ACT_PACK_ENIGMA, "Dropped Jah + Ith + Ber",
                "Spirit Runes", ACT_PACK_SPIRIT, "Dropped Tal + Thul + Ort + Amn"), rowLp());
        lootTab.addView(makeButtonPair(ctx,
                "Insight Runes", ACT_PACK_INSIGHT, "Dropped Ral + Tir + Tal + Sol",
                "Infinity Runes", ACT_PACK_INFINITY, "Dropped Ber + Mal + Ber + Ist"), rowLp());
        tabBodies[3] = lootTab;
        tabContainer.addView(lootTab);

        // ==================== TAB 4: WORLD ====================
        LinearLayout worldTab = makeTabBody(ctx);
        worldTab.addView(makeSectionLabel("PROGRESSION & MAP"));
        mapRevealBtn = addToggleRow(worldTab, "Full Map Reveal (Maphack)", KEY_MAP_REVEAL);
        worldTab.addView(makeActionBtn("Unlock Hell + Acts, WPs & Merc", ACT_UNLOCK_ALL,
                "Unlocked Hell, All 5 Acts, Waypoints & Kashya Merc (reward quests kept open!)"), rowLp());

        worldTab.addView(makeSectionLabel("CHAOS & ENEMY AI"));
        chaosBtn = addToggleRow(worldTab, "Chaos Mode (Enemies Fight)", KEY_CHAOS_MODE);
        worldTab.addView(makeActionBtn("Trigger Monster Riot (Confuse)", ACT_MONSTER_RIOT,
                "Cast Lv 30 Confuse — enemies are turning on each other!"), rowLp());

        worldTab.addView(makeSectionLabel("DIFFICULTY TUNER"));
        diffBtn = addCycleRow(worldTab, "Monster HP", () -> {
            int cur = DmActivity.nativeModGet(KEY_DIFF_LVL);
            DmActivity.nativeModSet(KEY_DIFF_LVL, (cur + 1) % DIFF_LABELS.length);
            refresh();
        });

        worldTab.addView(makeSectionLabel("QUICK WARP"));
        worldTab.addView(makeButtonPair(ctx,
                "Act 1 Town", ACT_WARP_BASE + 1, "Warping to Rogue Camp",
                "Catacombs 4", ACT_WARP_BASE + 37, "Warping to Andariel's Lair"), rowLp());
        worldTab.addView(makeButtonPair(ctx,
                "Act 2 Town", ACT_WARP_BASE + 40, "Warping to Lut Gholein",
                "Arcane Sanct.", ACT_WARP_BASE + 74, "Warping to Arcane Sanctuary"), rowLp());
        worldTab.addView(makeButtonPair(ctx,
                "Act 3 Town", ACT_WARP_BASE + 75, "Warping to Kurast Docks",
                "Durance 3", ACT_WARP_BASE + 102, "Warping to Mephisto"), rowLp());
        worldTab.addView(makeButtonPair(ctx,
                "Act 4 Town", ACT_WARP_BASE + 103, "Warping to Pandemonium Fortress",
                "Chaos Sanct.", ACT_WARP_BASE + 108, "Warping to Chaos Sanctuary"), rowLp());
        worldTab.addView(makeButtonPair(ctx,
                "Act 5 Town", ACT_WARP_BASE + 109, "Warping to Harrogath",
                "Throne (Baal)", ACT_WARP_BASE + 131, "Warping to Throne of Destruction"), rowLp());
        worldTab.addView(makeActionBtn("Secret Cow Level", ACT_WARP_BASE + 39, "Warping to Secret Cow Level"), rowLp());

        worldTab.addView(makeSectionLabel("SANDBOX SPAWNER"));
        worldTab.addView(makeButtonPair(ctx,
                "5x Hell Cows", ACT_SPAWN_BASE + 391, "Spawned 5 Hell Bovines",
                "Andariel", ACT_SPAWN_BASE + 156, "Spawned Andariel"), rowLp());
        worldTab.addView(makeButtonPair(ctx,
                "Mephisto", ACT_SPAWN_BASE + 242, "Spawned Mephisto",
                "Diablo", ACT_SPAWN_BASE + 243, "Spawned Diablo"), rowLp());
        worldTab.addView(makeButtonPair(ctx,
                "Baal", ACT_SPAWN_BASE + 544, "Spawned Baal",
                "Uber Diablo", ACT_SPAWN_BASE + 333, "Spawned Diablo Clone"), rowLp());
        tabBodies[4] = worldTab;
        tabContainer.addView(worldTab);

        scroll.addView(tabContainer);
        panel.addView(scroll, new LinearLayout.LayoutParams(
                LayoutParams.MATCH_PARENT, LayoutParams.WRAP_CONTENT));

        FrameLayout.LayoutParams panelLp = new FrameLayout.LayoutParams(dp(320), LayoutParams.WRAP_CONTENT);
        panelLp.gravity = Gravity.TOP | Gravity.END;
        panelLp.topMargin = dp(52);
        panelLp.rightMargin = dp(12);
        panelLp.bottomMargin = dp(12);
        addView(panel, panelLp);

        selectTab(0);
        refresh();
    }

    private LinearLayout makeTabBody(Context ctx) {
        LinearLayout ll = new LinearLayout(ctx);
        ll.setOrientation(LinearLayout.VERTICAL);
        ll.setLayoutParams(new FrameLayout.LayoutParams(
                LayoutParams.MATCH_PARENT, LayoutParams.WRAP_CONTENT));
        return ll;
    }

    private void selectTab(int index) {
        for (int i = 0; i < 5; i++) {
            boolean sel = (i == index);
            tabBodies[i].setVisibility(sel ? View.VISIBLE : View.GONE);
            tabBtns[i].setTextColor(sel ? 0xFFFFE59E : 0xFFA89A8E);
            tabBtns[i].setBackground(makeBox(
                    sel ? 0xFF7A2218 : 0xFF201A1A,
                    sel ? 0xFFE8B95B : 0xFF423632,
                    dp(7), dp(1)));
        }
    }

    private void styleClassButtons() {
        int playerCls = DmActivity.nativeModGet(KEY_PLAYER_CLASS);
        for (int i = 0; i < 8; i++) {
            boolean sel = (i == selectedClass);
            boolean isHero = (i == playerCls);
            classBtns[i].setText(isHero ? ("*" + CLASS_SHORT[i]) : CLASS_SHORT[i]);
            classBtns[i].setTextColor(sel ? Color.WHITE : (isHero ? 0xFF9DF2A8 : 0xFFB8ACA0));
            classBtns[i].setBackground(makeBox(
                    sel ? 0xFF8C2318 : 0xFF221C1B,
                    sel ? 0xFFE8B95B : (isHero ? 0xFF3E7A48 : 0xFF443835),
                    dp(6), dp(1)));
        }
    }

    private void rebuildPresetCards() {
        Context ctx = getContext();
        presetCardsContainer.removeAllViews();
        int activeId = DmActivity.nativeModGet(KEY_ACTIVE_BUILD);

        for (BuildInfo b : BUILDS) {
            if (b.cls != selectedClass) continue;
            boolean isActive = (b.id == activeId);

            LinearLayout card = new LinearLayout(ctx);
            card.setOrientation(LinearLayout.VERTICAL);
            card.setPadding(dp(9), dp(8), dp(9), dp(8));
            card.setBackground(makeBox(
                    isActive ? 0xFF281715 : 0xFF1A1414,
                    isActive ? 0xFFE8B95B : 0xFF5A332A,
                    dp(9), dp(1)));

            // Title & subtitle
            TextView nameTv = new TextView(ctx);
            nameTv.setText(b.name + (isActive ? "  [ACTIVE]" : ""));
            nameTv.setTextColor(isActive ? 0xFFFFE59E : 0xFFF3D999);
            nameTv.setTypeface(Typeface.DEFAULT_BOLD);
            nameTv.setTextSize(TypedValue.COMPLEX_UNIT_SP, 12);
            card.addView(nameTv);

            TextView subTv = new TextView(ctx);
            subTv.setText(CLASS_FULL[b.cls] + "  •  " + b.subtitle);
            subTv.setTextColor(0xFFB59B78);
            subTv.setTextSize(TypedValue.COMPLEX_UNIT_SP, 10);
            subTv.setPadding(0, dp(1), 0, dp(5));
            card.addView(subTv);

            // How to Play guide box
            TextView howTv = new TextView(ctx);
            howTv.setText("HOW TO PLAY: " + b.howToPlay);
            howTv.setTextColor(0xFFE6DDD0);
            howTv.setTextSize(TypedValue.COMPLEX_UNIT_SP, 10.5f);
            howTv.setPadding(0, 0, 0, dp(4));
            card.addView(howTv);

            TextView skTv = new TextView(ctx);
            skTv.setText(b.skillsText);
            skTv.setTextColor(0xFF9ED4B0);
            skTv.setTextSize(TypedValue.COMPLEX_UNIT_SP, 9.5f);
            skTv.setPadding(0, 0, 0, dp(3));
            card.addView(skTv);

            TextView stTv = new TextView(ctx);
            stTv.setText(b.statsText);
            stTv.setTextColor(0xFFB9C6E0);
            stTv.setTextSize(TypedValue.COMPLEX_UNIT_SP, 9.5f);
            stTv.setPadding(0, 0, 0, dp(6));
            card.addView(stTv);

            // Full-width toggle button: Tap 1 = Apply Full Lv 85 Build | Tap 2 = Revert to Lv 1 & Wipe Bag
            TextView applyBtn = new TextView(ctx);
            applyBtn.setText(isActive ? "ACTIVE — TAP TO REVERT LV 1" : "APPLY FULL PRESET (LV 85)");
            applyBtn.setTextColor(Color.WHITE);
            applyBtn.setTypeface(Typeface.DEFAULT_BOLD);
            applyBtn.setTextSize(TypedValue.COMPLEX_UNIT_SP, 10.5f);
            applyBtn.setGravity(Gravity.CENTER);
            applyBtn.setPadding(dp(8), dp(8), dp(8), dp(8));
            applyBtn.setBackground(makeBox(
                    isActive ? 0xFF2D6A36 : 0xFF8C2318,
                    isActive ? 0xFF9DF2A8 : 0xFFE8B95B,
                    dp(7), dp(1)));
            applyBtn.setOnClickListener(v -> {
                if (DmActivity.nativeModInGame() == 0) {
                    Toast.makeText(getContext(), "Enter a game first to apply preset", Toast.LENGTH_SHORT).show();
                    return;
                }
                int cur = DmActivity.nativeModGet(KEY_ACTIVE_BUILD);
                if (cur == b.id) {
                    DmActivity.nativeModAction(ACT_REVERT_PRESET);
                    DmActivity.nativeModSet(KEY_ACTIVE_BUILD, 0);
                    refresh();
                    Toast.makeText(getContext(),
                            "Reverting " + b.name + " to Lv 1 & wiping gear...",
                            Toast.LENGTH_SHORT).show();
                } else {
                    DmActivity.nativeModSet(KEY_ACTIVE_BUILD, b.id);
                    refresh();
                    Toast.makeText(getContext(),
                            "Applied " + b.name + " (Lv 85, Skills, Hotbar & Full Gear!)",
                            Toast.LENGTH_SHORT).show();
                }
            });
            card.addView(applyBtn, new LinearLayout.LayoutParams(
                    LayoutParams.MATCH_PARENT, LayoutParams.WRAP_CONTENT));

            LinearLayout.LayoutParams cardLp = new LinearLayout.LayoutParams(
                    LayoutParams.MATCH_PARENT, LayoutParams.WRAP_CONTENT);
            cardLp.topMargin = dp(6);
            presetCardsContainer.addView(card, cardLp);
        }
    }

    private void attachDragAndTap(View target) {
        target.setOnTouchListener(new OnTouchListener() {
            private float downRawX, downRawY, startTx, startTy;
            private boolean dragged;

            @Override
            public boolean onTouch(View v, MotionEvent e) {
                switch (e.getActionMasked()) {
                    case MotionEvent.ACTION_DOWN:
                        downRawX = e.getRawX();
                        downRawY = e.getRawY();
                        startTx = v.getTranslationX();
                        startTy = v.getTranslationY();
                        dragged = false;
                        return true;
                    case MotionEvent.ACTION_MOVE: {
                        float dx = e.getRawX() - downRawX;
                        float dy = e.getRawY() - downRawY;
                        if (Math.abs(dx) > dp(6) || Math.abs(dy) > dp(6)) dragged = true;
                        if (dragged) {
                            v.setTranslationX(startTx + dx);
                            v.setTranslationY(startTy + dy);
                        }
                        return true;
                    }
                    case MotionEvent.ACTION_UP:
                        if (!dragged) setExpanded(!expanded);
                        return true;
                    default:
                        return false;
                }
            }
        });
    }

    private void setExpanded(boolean show) {
        expanded = show;
        panel.setVisibility(show ? View.VISIBLE : View.GONE);
        if (show) {
            userPickedClass = false; // auto-snap to active hero's class on open
            refresh();
        }
    }

    private void refresh() {
        boolean inGame = DmActivity.nativeModInGame() != 0;
        int playerCls = DmActivity.nativeModGet(KEY_PLAYER_CLASS);
        if (inGame && playerCls >= 0 && playerCls < 8 && !userPickedClass) {
            selectedClass = playerCls;
        }
        String badgeText = inGame && playerCls >= 0 && playerCls < 8
                ? CLASS_SHORT[playerCls]
                : (inGame ? "IN GAME" : "MENU");
        statusBadge.setText(badgeText);
        statusBadge.setTextColor(inGame ? 0xFF9DF2A8 : 0xFFFFD27F);
        statusBadge.setBackground(makeBox(inGame ? 0x44206028 : 0x44604818, 0x00000000, dp(6), 0));

        // Presets tab
        int activeId = DmActivity.nativeModGet(KEY_ACTIVE_BUILD);
        if (activeId >= 1 && activeId <= BUILDS.length) {
            activeBuildBanner.setText("Active: " + BUILDS[activeId - 1].name);
            activeBuildBanner.setTextColor(0xFF9DF2A8);
            clearBuildBtn.setVisibility(View.VISIBLE);
        } else {
            activeBuildBanner.setText("Active Preset: None");
            activeBuildBanner.setTextColor(0xFFB8ACA0);
            clearBuildBtn.setVisibility(View.GONE);
        }
        styleClassButtons();
        rebuildPresetCards();

        // Squad tab
        int st = DmActivity.nativeModGet(KEY_SQUAD_STANCE);
        if (st < 0 || st >= STANCE_LABELS.length) st = 0;
        squadStanceBtn.setText(STANCE_LABELS[st]);
        styleValue(squadStanceBtn, st > 0);
        styleToggle(squadPowerBtn, DmActivity.nativeModGet(KEY_SQUAD_POWER) != 0);
        styleToggle(squadRegroupBtn, DmActivity.nativeModGet(KEY_SQUAD_REGROUP) != 0);

        int mr = DmActivity.nativeModGet(KEY_MERC_ROLE);
        if (mr < 0 || mr >= MROLE_LABELS.length) mr = 0;
        mercRoleBtn.setText(MROLE_LABELS[mr]);
        styleValue(mercRoleBtn, true);

        int ma = DmActivity.nativeModGet(KEY_MERC_AURA);
        if (ma < 0 || ma >= MAURA_LABELS.length) ma = 0;
        mercAuraBtn.setText(MAURA_LABELS[ma]);
        styleValue(mercAuraBtn, ma > 0);

        // Hero tab
        styleToggle(noClipBtn, DmActivity.nativeModGet(KEY_NO_CLIP) != 0);
        styleToggle(tpBtn, DmActivity.nativeModGet(KEY_GRANT_TP) != 0);
        styleToggle(boBtn, DmActivity.nativeModGet(KEY_GRANT_BO) != 0);
        int sk = DmActivity.nativeModGet(KEY_ALL_SKILLS);
        allSkillsBtn.setText(sk > 0 ? ("+" + sk) : "Off");
        styleValue(allSkillsBtn, sk > 0);

        int spd = DmActivity.nativeModGet(KEY_SPEED_LVL);
        if (spd < 0 || spd >= SPEED_LABELS.length) spd = 0;
        speedBtn.setText(SPEED_LABELS[spd]);
        styleValue(speedBtn, spd > 0);

        // World tab
        styleToggle(mapRevealBtn, DmActivity.nativeModGet(KEY_MAP_REVEAL) != 0);
        styleToggle(chaosBtn, DmActivity.nativeModGet(KEY_CHAOS_MODE) != 0);
        int diff = DmActivity.nativeModGet(KEY_DIFF_LVL);
        if (diff < 0 || diff >= DIFF_LABELS.length) diff = 0;
        diffBtn.setText(DIFF_LABELS[diff]);
        styleValue(diffBtn, diff > 0);

        // Loot tab
        int xp = DmActivity.nativeModGet(KEY_XP_MUL);
        xpBtn.setText(xp + "x");
        styleValue(xpBtn, xp > 1);

        int gold = DmActivity.nativeModGet(KEY_GOLD_MUL);
        goldBtn.setText(gold + "x");
        styleValue(goldBtn, gold > 1);

        int drp = DmActivity.nativeModGet(KEY_DROP_LVL);
        if (drp < 0 || drp >= DROP_LABELS.length) drp = 0;
        dropBtn.setText(DROP_LABELS[drp]);
        styleValue(dropBtn, drp > 0);

        styleToggle(durBtn, DmActivity.nativeModGet(KEY_INF_DUR) != 0);

        // Combat tab
        styleToggle(godBtn, DmActivity.nativeModGet(KEY_GOD_MODE) != 0);
        styleToggle(manaBtn, DmActivity.nativeModGet(KEY_INF_MANA) != 0);
        styleToggle(resBtn, DmActivity.nativeModGet(KEY_MAX_RES) != 0);
        styleToggle(critBtn, DmActivity.nativeModGet(KEY_CRIT_MODE) != 0);
        styleToggle(ohkBtn, DmActivity.nativeModGet(KEY_ONE_HIT) != 0);
    }

    private TextView makeSectionLabel(String text) {
        TextView tv = new TextView(getContext());
        tv.setText(text);
        tv.setTextColor(0xFFA89070);
        tv.setTypeface(Typeface.DEFAULT_BOLD);
        tv.setTextSize(TypedValue.COMPLEX_UNIT_SP, 9.5f);
        tv.setPadding(0, dp(5), 0, dp(3));
        return tv;
    }

    private TextView addToggleRow(LinearLayout parent, String label, int key) {
        return addCycleRow(parent, label, () -> {
            int cur = DmActivity.nativeModGet(key);
            DmActivity.nativeModSet(key, cur == 0 ? 1 : 0);
            refresh();
        });
    }

    private TextView addCycleRow(LinearLayout parent, String label, Runnable onClick) {
        LinearLayout row = new LinearLayout(getContext());
        row.setOrientation(LinearLayout.HORIZONTAL);
        row.setGravity(Gravity.CENTER_VERTICAL);
        row.setPadding(0, dp(3), 0, dp(3));

        TextView tv = new TextView(getContext());
        tv.setText(label);
        tv.setTextColor(0xFFECE2D0);
        tv.setTextSize(TypedValue.COMPLEX_UNIT_SP, 12);
        row.addView(tv, new LinearLayout.LayoutParams(0, LayoutParams.WRAP_CONTENT, 1f));

        TextView btn = new TextView(getContext());
        btn.setTextSize(TypedValue.COMPLEX_UNIT_SP, 11);
        btn.setTypeface(Typeface.DEFAULT_BOLD);
        btn.setGravity(Gravity.CENTER);
        btn.setMinWidth(dp(64));
        btn.setPadding(dp(10), dp(5), dp(10), dp(5));
        btn.setOnClickListener(v -> onClick.run());
        row.addView(btn);

        parent.addView(row);
        return btn;
    }

    private LinearLayout makeButtonPair(Context ctx,
            String labelA, int actA, String toastA,
            String labelB, int actB, String toastB) {
        LinearLayout row = new LinearLayout(ctx);
        row.setOrientation(LinearLayout.HORIZONTAL);
        row.addView(makeActionBtn(labelA, actA, toastA), halfWidthLp(dp(4)));
        row.addView(makeActionBtn(labelB, actB, toastB), halfWidthLp(0));
        return row;
    }

    private TextView makeActionBtn(String label, int actionId, String toastMsg) {
        TextView btn = new TextView(getContext());
        btn.setText(label);
        btn.setTextColor(0xFFF3D999);
        btn.setTypeface(Typeface.DEFAULT_BOLD);
        btn.setTextSize(TypedValue.COMPLEX_UNIT_SP, 10.5f);
        btn.setGravity(Gravity.CENTER);
        btn.setPadding(dp(6), dp(7), dp(6), dp(7));
        btn.setBackground(makeBox(0xFF2B1C1A, 0xFF7D3428, dp(8), dp(1)));
        btn.setOnClickListener(v -> {
            DmActivity.nativeModAction(actionId);
            refresh();
            if (actionId != ACT_RESET_ALL && DmActivity.nativeModInGame() == 0) {
                Toast.makeText(getContext(), "Enter a game first to apply", Toast.LENGTH_SHORT).show();
            } else {
                Toast.makeText(getContext(), toastMsg, Toast.LENGTH_SHORT).show();
            }
        });
        return btn;
    }

    private void styleToggle(TextView btn, boolean on) {
        btn.setText(on ? "ON" : "OFF");
        styleValue(btn, on);
    }

    private void styleValue(TextView btn, boolean active) {
        btn.setTextColor(active ? Color.WHITE : 0xFFB8ACA0);
        btn.setBackground(makeBox(
                active ? 0xFF8C2318 : 0xFF252020,
                active ? 0xFFE8B95B : 0xFF4A3E3A,
                dp(8), dp(1)));
    }

    private GradientDrawable makeBox(int fill, int stroke, float radius, float strokePx) {
        GradientDrawable d = new GradientDrawable();
        d.setColor(fill);
        d.setCornerRadius(radius);
        if (strokePx > 0) d.setStroke((int) Math.max(1, strokePx), stroke);
        return d;
    }

    private LinearLayout.LayoutParams halfWidthLp(int rightMarginPx) {
        LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(0, LayoutParams.WRAP_CONTENT, 1f);
        lp.rightMargin = rightMarginPx;
        return lp;
    }

    private LinearLayout.LayoutParams rowLp() {
        LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(
                LayoutParams.MATCH_PARENT, LayoutParams.WRAP_CONTENT);
        lp.topMargin = dp(4);
        return lp;
    }

    private int dp(float v) {
        return Math.round(TypedValue.applyDimension(
                TypedValue.COMPLEX_UNIT_DIP, v, getResources().getDisplayMetrics()));
    }
}
