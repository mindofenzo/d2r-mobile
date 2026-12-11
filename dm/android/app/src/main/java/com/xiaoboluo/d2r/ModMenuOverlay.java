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
 * In-app floating mod menu overlay for D2R Mobile (non-root, no SYSTEM_ALERT_WINDOW required).
 * Renders a draggable "MOD" pill over the game surface and expands into a compact Diablo-styled
 * control panel wired directly to dm/host/dm_modmenu.c via JNI.
 */
final class ModMenuOverlay extends FrameLayout {
    private static final int KEY_GOD_MODE  = 0;
    private static final int KEY_INF_MANA  = 1;
    private static final int KEY_ONE_HIT   = 2;
    private static final int KEY_XP_MUL    = 3;
    private static final int KEY_GOLD_MUL  = 4;
    private static final int KEY_SPEED_LVL = 5;
    private static final int KEY_DROP_LVL  = 6;

    private static final int ACT_STAT_PTS  = 1;
    private static final int ACT_SKILL_PTS = 2;
    private static final int ACT_GOLD_100K = 3;
    private static final int ACT_FULL_HEAL = 4;
    private static final int ACT_RESET_ALL = 5;

    private static final int[] XP_VALUES    = { 1, 2, 5, 10, 25 };
    private static final int[] GOLD_VALUES  = { 1, 5, 10, 50 };
    private static final String[] SPEED_LABELS = { "1x", "1.5x", "2x", "3x" };
    private static final String[] DROP_LABELS  = { "Off", "5x", "10x", "25x", "100x" };

    private final TextView pill;
    private final LinearLayout panel;
    private final TextView statusBadge;
    private final TextView godBtn, manaBtn, ohkBtn;
    private final TextView xpBtn, goldBtn, speedBtn, dropBtn;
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
        panel.setBackground(makeBox(0xE8120D0D, 0xFF8C2D22, dp(12), dp(1.5f)));
        panel.setPadding(dp(12), dp(10), dp(12), dp(10));
        panel.setElevation(dp(10));
        panel.setVisibility(View.GONE);
        panel.setClickable(true); // block touches from leaking into game behind the open panel

        // Header row
        LinearLayout header = new LinearLayout(ctx);
        header.setOrientation(LinearLayout.HORIZONTAL);
        header.setGravity(Gravity.CENTER_VERTICAL);
        header.setPadding(0, 0, 0, dp(6));

        TextView title = new TextView(ctx);
        title.setText("D2R MOD MENU");
        title.setTextColor(0xFFF0CE82);
        title.setTypeface(Typeface.DEFAULT_BOLD);
        title.setTextSize(TypedValue.COMPLEX_UNIT_SP, 13);
        LinearLayout.LayoutParams titleLp = new LinearLayout.LayoutParams(0, LayoutParams.WRAP_CONTENT, 1f);
        header.addView(title, titleLp);

        statusBadge = new TextView(ctx);
        statusBadge.setTextSize(TypedValue.COMPLEX_UNIT_SP, 10);
        statusBadge.setTypeface(Typeface.DEFAULT_BOLD);
        statusBadge.setPadding(dp(6), dp(2), dp(6), dp(2));
        LinearLayout.LayoutParams badgeLp = new LinearLayout.LayoutParams(
                LayoutParams.WRAP_CONTENT, LayoutParams.WRAP_CONTENT);
        badgeLp.rightMargin = dp(8);
        header.addView(statusBadge, badgeLp);

        TextView closeBtn = new TextView(ctx);
        closeBtn.setText("✕");
        closeBtn.setTextColor(0xFFCCCCCC);
        closeBtn.setTextSize(TypedValue.COMPLEX_UNIT_SP, 14);
        closeBtn.setPadding(dp(8), dp(2), dp(4), dp(2));
        closeBtn.setOnClickListener(v -> setExpanded(false));
        header.addView(closeBtn);
        panel.addView(header);

        // Scrollable controls body
        ScrollView scroll = new ScrollView(ctx);
        LinearLayout body = new LinearLayout(ctx);
        body.setOrientation(LinearLayout.VERTICAL);

        body.addView(makeSectionLabel("COMBAT"));
        godBtn  = addToggleRow(body, "God Mode (HP + Merc)", KEY_GOD_MODE);
        manaBtn = addToggleRow(body, "Infinite Mana", KEY_INF_MANA);
        ohkBtn  = addToggleRow(body, "1-Hit Kill Monsters", KEY_ONE_HIT);

        body.addView(makeSectionLabel("MULTIPLIERS"));
        xpBtn    = addCycleRow(body, "XP Multiplier", () -> {
            int cur = DmActivity.nativeModGet(KEY_XP_MUL);
            int next = XP_VALUES[0];
            for (int i = 0; i < XP_VALUES.length; i++) {
                if (XP_VALUES[i] == cur) { next = XP_VALUES[(i + 1) % XP_VALUES.length]; break; }
            }
            DmActivity.nativeModSet(KEY_XP_MUL, next);
            refresh();
        });
        goldBtn  = addCycleRow(body, "Gold Drops", () -> {
            int cur = DmActivity.nativeModGet(KEY_GOLD_MUL);
            int next = GOLD_VALUES[0];
            for (int i = 0; i < GOLD_VALUES.length; i++) {
                if (GOLD_VALUES[i] == cur) { next = GOLD_VALUES[(i + 1) % GOLD_VALUES.length]; break; }
            }
            DmActivity.nativeModSet(KEY_GOLD_MUL, next);
            refresh();
        });
        speedBtn = addCycleRow(body, "Speed (Move/Atk/Cast)", () -> {
            int cur = DmActivity.nativeModGet(KEY_SPEED_LVL);
            DmActivity.nativeModSet(KEY_SPEED_LVL, (cur + 1) % SPEED_LABELS.length);
            refresh();
        });
        dropBtn  = addCycleRow(body, "Drop Rate & MF", () -> {
            int cur = DmActivity.nativeModGet(KEY_DROP_LVL);
            DmActivity.nativeModSet(KEY_DROP_LVL, (cur + 1) % DROP_LABELS.length);
            refresh();
        });

        body.addView(makeSectionLabel("INSTANT GRANTS"));
        LinearLayout row1 = new LinearLayout(ctx);
        row1.setOrientation(LinearLayout.HORIZONTAL);
        row1.addView(makeActionBtn("+10 Stat Pts", ACT_STAT_PTS, "Queued +10 Stat Points"), halfWidthLp(dp(4)));
        row1.addView(makeActionBtn("+5 Skill Pts", ACT_SKILL_PTS, "Queued +5 Skill Points"), halfWidthLp(0));
        body.addView(row1, rowLp());

        LinearLayout row2 = new LinearLayout(ctx);
        row2.setOrientation(LinearLayout.HORIZONTAL);
        row2.addView(makeActionBtn("+100k Gold", ACT_GOLD_100K, "Queued +100,000 Gold"), halfWidthLp(dp(4)));
        row2.addView(makeActionBtn("Full Heal", ACT_FULL_HEAL, "Restored HP / Mana / Stamina"), halfWidthLp(0));
        body.addView(row2, rowLp());

        TextView resetBtn = makeActionBtn("Reset All Mods", ACT_RESET_ALL, "All mods reset to default");
        resetBtn.setTextColor(0xFFFF9B8A);
        body.addView(resetBtn, rowLp());

        scroll.addView(body);
        panel.addView(scroll, new LinearLayout.LayoutParams(
                LayoutParams.MATCH_PARENT, LayoutParams.WRAP_CONTENT));

        FrameLayout.LayoutParams panelLp = new FrameLayout.LayoutParams(dp(268), LayoutParams.WRAP_CONTENT);
        panelLp.gravity = Gravity.TOP | Gravity.END;
        panelLp.topMargin = dp(56);
        panelLp.rightMargin = dp(16);
        panelLp.bottomMargin = dp(16);
        addView(panel, panelLp);

        refresh();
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

        styleToggle(godBtn, DmActivity.nativeModGet(KEY_GOD_MODE) != 0);
        styleToggle(manaBtn, DmActivity.nativeModGet(KEY_INF_MANA) != 0);
        styleToggle(ohkBtn, DmActivity.nativeModGet(KEY_ONE_HIT) != 0);

        int xp = DmActivity.nativeModGet(KEY_XP_MUL);
        xpBtn.setText(xp + "x");
        styleValue(xpBtn, xp > 1);

        int gold = DmActivity.nativeModGet(KEY_GOLD_MUL);
        goldBtn.setText(gold + "x");
        styleValue(goldBtn, gold > 1);

        int spd = DmActivity.nativeModGet(KEY_SPEED_LVL);
        if (spd < 0 || spd >= SPEED_LABELS.length) spd = 0;
        speedBtn.setText(SPEED_LABELS[spd]);
        styleValue(speedBtn, spd > 0);

        int drp = DmActivity.nativeModGet(KEY_DROP_LVL);
        if (drp < 0 || drp >= DROP_LABELS.length) drp = 0;
        dropBtn.setText(DROP_LABELS[drp]);
        styleValue(dropBtn, drp > 0);
    }

    private TextView makeSectionLabel(String text) {
        TextView tv = new TextView(getContext());
        tv.setText(text);
        tv.setTextColor(0xFFA89070);
        tv.setTypeface(Typeface.DEFAULT_BOLD);
        tv.setTextSize(TypedValue.COMPLEX_UNIT_SP, 10);
        tv.setPadding(0, dp(6), 0, dp(3));
        return tv;
    }

    private TextView addToggleRow(LinearLayout parent, String label, int key) {
        TextView btn = addCycleRow(parent, label, () -> {
            int cur = DmActivity.nativeModGet(key);
            DmActivity.nativeModSet(key, cur == 0 ? 1 : 0);
            refresh();
        });
        return btn;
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
        btn.setMinWidth(dp(56));
        btn.setPadding(dp(10), dp(5), dp(10), dp(5));
        btn.setOnClickListener(v -> onClick.run());
        row.addView(btn);

        parent.addView(row);
        return btn;
    }

    private TextView makeActionBtn(String label, int actionId, String toastMsg) {
        TextView btn = new TextView(getContext());
        btn.setText(label);
        btn.setTextColor(0xFFF3D999);
        btn.setTypeface(Typeface.DEFAULT_BOLD);
        btn.setTextSize(TypedValue.COMPLEX_UNIT_SP, 11);
        btn.setGravity(Gravity.CENTER);
        btn.setPadding(dp(8), dp(7), dp(8), dp(7));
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
