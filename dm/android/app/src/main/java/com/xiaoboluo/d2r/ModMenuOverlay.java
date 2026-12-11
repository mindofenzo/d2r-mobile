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
 * In-app floating mod menu overlay v2 for D2R Mobile (non-root, no SYSTEM_ALERT_WINDOW required).
 * Renders a draggable "MOD" pill over the game surface and expands into a 4-tab Diablo-styled
 * control panel (Build, World, Loot, Combat) wired directly to dm/host/dm_modmenu.c via JNI.
 */
final class ModMenuOverlay extends FrameLayout {
    // Toggle / selector keys (must match dm/host/dm_modmenu.h)
    private static final int KEY_GOD_MODE   = 0;
    private static final int KEY_INF_MANA   = 1;
    private static final int KEY_ONE_HIT    = 2;
    private static final int KEY_XP_MUL     = 3;
    private static final int KEY_GOLD_MUL   = 4;
    private static final int KEY_SPEED_LVL  = 5;
    private static final int KEY_DROP_LVL   = 6;
    private static final int KEY_GRANT_TP   = 7;
    private static final int KEY_GRANT_BO   = 8;
    private static final int KEY_ALL_SKILLS = 9;
    private static final int KEY_MAX_RES    = 10;
    private static final int KEY_CRIT_MODE  = 11;
    private static final int KEY_INF_DUR    = 12;
    private static final int KEY_DIFF_LVL   = 13;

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
    private static final int ACT_WARP_BASE     = 100;
    private static final int ACT_SPAWN_BASE    = 1000;

    private static final int[] XP_VALUES         = { 1, 2, 5, 10, 25 };
    private static final int[] GOLD_VALUES       = { 1, 5, 10, 50 };
    private static final int[] ALL_SKILLS_VALUES = { 0, 2, 5, 10 };
    private static final String[] SPEED_LABELS   = { "1x", "1.5x", "2x", "3x" };
    private static final String[] DROP_LABELS    = { "Off", "5x", "10x", "25x", "100x" };
    private static final String[] DIFF_LABELS    = { "Normal 1x", "Story 0.5x", "Heroic 2x", "Brutal 4x" };

    private final TextView pill;
    private final LinearLayout panel;
    private final TextView statusBadge;

    private final TextView[] tabBtns = new TextView[4];
    private final LinearLayout[] tabBodies = new LinearLayout[4];
    private int activeTab = 0;

    // Stateful control buttons refreshed from native state
    private final TextView tpBtn, boBtn, allSkillsBtn, speedBtn;
    private final TextView diffBtn;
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
        panel.setBackground(makeBox(0xEC120D0D, 0xFF8C2D22, dp(12), dp(1.5f)));
        panel.setPadding(dp(11), dp(9), dp(11), dp(9));
        panel.setElevation(dp(10));
        panel.setVisibility(View.GONE);
        panel.setClickable(true); // prevent touches from leaking into the game behind the panel

        // Header row
        LinearLayout header = new LinearLayout(ctx);
        header.setOrientation(LinearLayout.HORIZONTAL);
        header.setGravity(Gravity.CENTER_VERTICAL);
        header.setPadding(0, 0, 0, dp(6));

        TextView title = new TextView(ctx);
        title.setText("D2R MOD MENU v2");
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

        // 4-tab selector bar
        LinearLayout tabBar = new LinearLayout(ctx);
        tabBar.setOrientation(LinearLayout.HORIZONTAL);
        tabBar.setPadding(0, 0, 0, dp(6));
        String[] tabNames = { "BUILD", "WORLD", "LOOT", "COMBAT" };
        for (int i = 0; i < 4; i++) {
            final int idx = i;
            TextView tb = new TextView(ctx);
            tb.setText(tabNames[i]);
            tb.setTypeface(Typeface.DEFAULT_BOLD);
            tb.setTextSize(TypedValue.COMPLEX_UNIT_SP, 10);
            tb.setGravity(Gravity.CENTER);
            tb.setPadding(dp(4), dp(6), dp(4), dp(6));
            tb.setOnClickListener(v -> selectTab(idx));
            LinearLayout.LayoutParams tlp = new LinearLayout.LayoutParams(0, LayoutParams.WRAP_CONTENT, 1f);
            if (i < 3) tlp.rightMargin = dp(4);
            tabBar.addView(tb, tlp);
            tabBtns[i] = tb;
        }
        panel.addView(tabBar);

        // Scrollable tab container
        ScrollView scroll = new ScrollView(ctx);
        FrameLayout tabContainer = new FrameLayout(ctx);

        // ==================== TAB 0: BUILD ====================
        LinearLayout buildTab = makeTabBody(ctx);
        buildTab.addView(makeSectionLabel("BUILD ENABLERS"));
        tpBtn = addToggleRow(buildTab, "Teleport (Any Class)", KEY_GRANT_TP);
        boBtn = addToggleRow(buildTab, "Battle Orders (CtA)", KEY_GRANT_BO);
        allSkillsBtn = addCycleRow(buildTab, "+All Skills", () -> {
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
        speedBtn = addCycleRow(buildTab, "Speed (Move/Atk/Cast)", () -> {
            int cur = DmActivity.nativeModGet(KEY_SPEED_LVL);
            DmActivity.nativeModSet(KEY_SPEED_LVL, (cur + 1) % SPEED_LABELS.length);
            refresh();
        });

        buildTab.addView(makeSectionLabel("STARTER RUNES & RESPEC"));
        buildTab.addView(makeButtonPair(ctx,
                "Enigma Runes", ACT_PACK_ENIGMA, "Dropped Jah + Ith + Ber",
                "Spirit Runes", ACT_PACK_SPIRIT, "Dropped Tal + Thul + Ort + Amn"), rowLp());
        buildTab.addView(makeButtonPair(ctx,
                "Insight Runes", ACT_PACK_INSIGHT, "Dropped Ral + Tir + Tal + Sol",
                "Infinity Runes", ACT_PACK_INFINITY, "Dropped Ber + Mal + Ber + Ist"), rowLp());
        buildTab.addView(makeButtonPair(ctx,
                "Respec Token", ACT_PACK_RESPEC, "Dropped Token of Absolution",
                "3x Uniques", ACT_DROP_UNIQUES, "Dropped Unique Ring, Amulet & Charm"), rowLp());
        tabBodies[0] = buildTab;
        tabContainer.addView(buildTab);

        // ==================== TAB 1: WORLD ====================
        LinearLayout worldTab = makeTabBody(ctx);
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
        tabBodies[1] = worldTab;
        tabContainer.addView(worldTab);

        // ==================== TAB 2: LOOT ====================
        LinearLayout lootTab = makeTabBody(ctx);
        lootTab.addView(makeSectionLabel("PROGRESSION & QOL"));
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

        lootTab.addView(makeSectionLabel("INSTANT ACTIONS"));
        lootTab.addView(makeButtonPair(ctx,
                "Identify All", ACT_IDENT_ALL, "Identified all items in bag",
                "+100k Gold", ACT_GOLD_100K, "Added +100,000 Gold"), rowLp());
        lootTab.addView(makeButtonPair(ctx,
                "+10 Stat Pts", ACT_STAT_PTS, "Added +10 Stat Points",
                "+5 Skill Pts", ACT_SKILL_PTS, "Added +5 Skill Points"), rowLp());
        tabBodies[2] = lootTab;
        tabContainer.addView(lootTab);

        // ==================== TAB 3: COMBAT ====================
        LinearLayout combatTab = makeTabBody(ctx);
        combatTab.addView(makeSectionLabel("SURVIVABILITY & POWER"));
        godBtn  = addToggleRow(combatTab, "God Mode (HP + Merc)", KEY_GOD_MODE);
        manaBtn = addToggleRow(combatTab, "Infinite Mana", KEY_INF_MANA);
        resBtn  = addToggleRow(combatTab, "Max All Resists", KEY_MAX_RES);
        critBtn = addToggleRow(combatTab, "100% Crit (CB + DS)", KEY_CRIT_MODE);
        ohkBtn  = addToggleRow(combatTab, "1-Hit Kill Monsters", KEY_ONE_HIT);

        combatTab.addView(makeSectionLabel("RECOVERY"));
        TextView healBtn = makeActionBtn("Full Heal", ACT_FULL_HEAL, "Restored HP / Mana / Stamina");
        TextView resetBtn = makeActionBtn("Reset All Mods", ACT_RESET_ALL, "All mods reset to default");
        resetBtn.setTextColor(0xFFFF9B8A);
        LinearLayout recRow = new LinearLayout(ctx);
        recRow.setOrientation(LinearLayout.HORIZONTAL);
        recRow.addView(healBtn, halfWidthLp(dp(4)));
        recRow.addView(resetBtn, halfWidthLp(0));
        combatTab.addView(recRow, rowLp());
        tabBodies[3] = combatTab;
        tabContainer.addView(combatTab);

        scroll.addView(tabContainer);
        panel.addView(scroll, new LinearLayout.LayoutParams(
                LayoutParams.MATCH_PARENT, LayoutParams.WRAP_CONTENT));

        FrameLayout.LayoutParams panelLp = new FrameLayout.LayoutParams(dp(300), LayoutParams.WRAP_CONTENT);
        panelLp.gravity = Gravity.TOP | Gravity.END;
        panelLp.topMargin = dp(54);
        panelLp.rightMargin = dp(14);
        panelLp.bottomMargin = dp(14);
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
        activeTab = index;
        for (int i = 0; i < 4; i++) {
            boolean sel = (i == index);
            tabBodies[i].setVisibility(sel ? View.VISIBLE : View.GONE);
            tabBtns[i].setTextColor(sel ? 0xFFFFE59E : 0xFFA89A8E);
            tabBtns[i].setBackground(makeBox(
                    sel ? 0xFF7A2218 : 0xFF201A1A,
                    sel ? 0xFFE8B95B : 0xFF423632,
                    dp(7), dp(1)));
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
        if (show) refresh();
    }

    private void refresh() {
        boolean inGame = DmActivity.nativeModInGame() != 0;
        statusBadge.setText(inGame ? "IN GAME" : "MENU");
        statusBadge.setTextColor(inGame ? 0xFF9DF2A8 : 0xFFFFD27F);
        statusBadge.setBackground(makeBox(inGame ? 0x44206028 : 0x44604818, 0x00000000, dp(6), 0));

        // Build tab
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
        tv.setTextSize(TypedValue.COMPLEX_UNIT_SP, 10);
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
        btn.setTextSize(TypedValue.COMPLEX_UNIT_SP, 11);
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
