# D2R Mobile — Android Mod Menu Edition

**An Android fork of [`jhaizhou-ops/d2r-mobile`](https://github.com/jhaizhou-ops/d2r-mobile) with a built-in, non-root floating Mod Menu (v6.2) for Diablo II: Resurrected (Reign of the Warlock).** It adds a draggable in-game **MOD** overlay wired directly into the native ARM64 host—giving you 1-tap Level 85 endgame build presets for all 8 classes, a cross-class AI Squad & Demon Summoner system, Mercenary build/aura controls, Walk Through Walls, Chaos Mode, Full Map Reveal, quick warps, and a live sandbox spawner—all without root, external overlay permissions, or extra tools.

> **Version & Content Notice:** This fork targets **`d2r-mobile v2.3.5`** and game version **1.0.34.0 / PC `3.3.94012` (`r45`)** with the Reign of the Warlock expansion. Like upstream `d2r-mobile`, this repository contains **no game files, art, or executables**—bring your own legally owned game data.

| Platform | Target Port Version | Target Game Version | Overlay Style | Root Required |
|:---:|:---:|:---:|:---:|:---:|
| Android (`arm64-v8a`, Vulkan 1.1) | `d2r-mobile v2.3.5` | Switch `1.0.34.0` / PC `3.3.94012-r45` (RoTW) | In-app floating `MOD` pill (5 tabs) | No |

---

## Version Compatibility

Because the mod menu calls native engine routines directly inside the host (`dm/host/dm_modmenu.c`), **matching the game & import-pack version matters more than your phone model**:

- **Supported game build:** Switch **1.0.34.0** (PC **`3.3.94012`**, Reign of the Warlock, `r45` import pack) paired with **`d2r-mobile v2.3.5`**.
- **Not verified on:** Switch `1.0.35.0` (PC `3.4.95035`) or base D2R without the Reign of the Warlock expansion—engine offsets differ across game builds, so mismatched packs will not line up with the mod menu hooks.
- **Android baseline:** Any 64-bit (`arm64-v8a`) Android 12+ device with Vulkan 1.1 support.

---

## What's Inside the Mod Menu (v6.2)

Tap the floating **`MOD`** pill in the top-right corner of the screen at any time (drag it anywhere you want) to open the 5-tab Diablo-styled control panel.

### 1. `PRESETS` — 1-Tap Level 85 Builds (All 8 Classes)
Auto-detects your current hero's class and offers **16 iconic PvM endgame builds** (2 per class across Amazon, Sorceress, Necromancer, Paladin, Barbarian, Druid, Assassin, and Warlock):

- **Tap once (`APPLY FULL PRESET (LV 85)`):** Boosts your hero to Level 85, recursively learns all prerequisites and maxes core/synergy skills using real game skill packets, spawns + identifies + auto-equips a full 10-slot unique kit plus endgame charms (Annihilus, Hellfire Torch, Gheed's Fortune), layers endgame runeword-equivalent breakpoints, and binds both primary and secondary touch skill bars (keeping `Interact` and `Town Portal` intact).
- **Tap again (`ACTIVE — TAP TO REVERT LV 1`):** Cleanly unequips worn gear, wipes non-quest bag items, resets skills and stats back to canonical Level 1, and clears the hotbar so you can swap builds or start fresh without conflicts.
- **Matching Sunder Charm:** 1-tap button to drop the elemental/physical/magic Sunder Charm matched to your active preset.

### 2. `SQUAD` — AI Party, Demon Casters & Mercenary Director
Turn solo runs into a full party on **any class**—summons cast directly through the engine without taking up your hotbar slots:

| Feature | What it does |
|---|---|
| **Call Hero Squad** | Summons Lv 40 skill-casting allies: **Trap Shadow Master** (pre-loaded with Lightning/Death Sentry, Mind Blast, Dragon Flight & Phoenix Strike), **Warlock Tainted** (lightning orbs), **Defiler**, **Valkyrie**, **Aura Spirit**, and **2x Elemental Mages** |
| **Call Full Pack (Zoo)** | Summons a full Druid-style army on any class: Shadow Master, Valkyrie, Grizzly, Aura Spirit, Golem, **3x Dire Wolves**, and **4x Ravens** |
| **Summon Demon Squad** | Calls a demon & caster squad: **Tainted**, **Defiler**, **Goatman**, **Fire Golem**, and **4x Skeletal Mages** |
| **Recruit Fallen (Revive)** | Casts Lv 35 **Revive** on up to 5 nearby slain enemies so they join your team and keep their own native monster skills |
| **Squad Stance** | Cycles live party behavior & stat profiles: `Balanced`, `Vanguard` (fast + Crushing Blow/Deadly Strike), `Bodyguard` (high DR + regen + tighter formation), or `Support` |
| **Formation & Regroup** | **Auto-Regroup Stuck Allies** + 1-tap **Regroup Squad Formation** snaps your Mercenary and straggling teammates into a ring around you |
| **Lv 85 Hell Squad Power** | Scales all active squadmates and your Mercenary with Hell-viable HP, Max Resists, flat damage, +All Skills, and FCR |
| **Mercenary Role & Party Aura** | Pick **Boss Melter**, **CC Tank**, or **Speed Clear**, toggle a live Lv 18 party aura (**Conviction**, **Fanaticism**, **Meditation**, **Holy Freeze**, or **Concentration**), and 1-tap **Equip Merc Gear (Lv 85 Uniques)** |

### 3. `HERO` — Survivability, Mobility & Character Powers
- **Survivability & Power:** `God Mode (HP + Squad)`, `Infinite Mana`, `Max All Resists`, `100% Crit (CB + DS)`, and `1-Hit Kill Monsters`.
- **Skills & Mobility:** **`Walk Through Walls (No-Clip)`** (clears wall/door/object collision on server & client and restores it when toggled off), `Teleport (Any Class)`, `Battle Orders (CtA)`, `+All Skills` (`+2 / +5 / +10`), and `Speed` (`1.5x / 2x / 3x` Move, Attack & Cast Speed).
- **Quick Actions:** `+10 Stat Pts`, `+5 Skill Pts`, `Full Heal`, and `Reset All Mods`.

### 4. `LOOT` — Drops, Multipliers & Runeword Packs
- **Rates & QoL:** `XP Multiplier` (`1x–25x`), `Gold Drops` (`1x–50x`), `Drop Rate & MF` (`5x–100x`), and `Auto-Repair Gear`.
- **Instant Bag Tools:** `Identify All`, `+100k Gold`, `Respec Token`, and `3x Random Uniques` (`ilvl 110`).
- **Runeword Rune Packs:** 1-tap rune drops for **Enigma**, **Spirit**, **Insight**, and **Infinity**.

### 5. `WORLD` — Map Reveal, Progression, Chaos & Boss Spawner
- **Progression & Map:** `Full Map Reveal (Maphack)` and **Unlock Hell + Acts, WPs & Merc** (unlocks Hell difficulty, all 5 Acts, Waypoints, and Kashya's Mercenary while keeping reward side quests like Den of Evil, Charsi Imbue, Larzuk Socket, and Anya open to claim).
- **Chaos & Enemy AI:** `Chaos Mode (Enemies Fight)` auto-pulses Lv 40 **Confuse** directly onto nearby enemy packs, plus a 1-tap **Trigger Monster Riot** button.
- **Difficulty Tuner:** Scale monster HP to `Normal 1x`, `Story 0.5x`, `Heroic 2x`, or `Brutal 4x`.
- **Quick Warp:** 1-tap warps to all 5 Act towns, Catacombs 4 (Andariel), Arcane Sanctuary, Durance 3 (Mephisto), Chaos Sanctuary (Diablo), Throne of Destruction (Baal), and the Secret Cow Level.
- **Sandbox Spawner:** Spawn `5x Hell Cows`, `Andariel`, `Mephisto`, `Diablo`, `Baal`, or `Uber Diablo` right in front of you.

---

## How to Install and Use

1. **Get the Modded APK:** Download the `arm64-v8a` APK from this repository's **Releases** page (or run the **Build Modded D2R Mobile Android APK** GitHub Actions workflow on your own fork) and install it on your Android phone.
2. **Prepare Your Game Data (`v2.3.5` / `3.3.94012-r45`):** Follow the upstream [`jhaizhou-ops/d2r-mobile`](https://github.com/jhaizhou-ops/d2r-mobile) instructions ([docs/ANDROID.md](https://www.google.com/search?q=docs%2FANDROID.md) and [docs/GAME\_FILES.md](https://www.google.com/search?q=docs%2FGAME_FILES.md)) to generate your `android` import pack from your own legally owned Switch `1.0.34.0` (PC `3.3.94012`) game files.
3. **Copy & Import:** Place your `android` pack and `data` folder in `Download/S2X/D2R Mobile/` on your phone, open the app, and let the built-in importer finish.
4. **Play:** Enter a game with any character, tap the floating **`MOD`** pill in the top-right corner, and pick a preset, summon a squad, or toggle any modifiers you want.

---

## Mod Menu Architecture (3-File Core)

All mod menu logic is cleanly isolated from upstream `d2r-mobile` in three primary files (wired via `jni_android.c` and `diag.c`):

| File | Role |
|---|---|
| `dm/host/dm_modmenu.h` | Shared key & action IDs between Android Java UI and native C host |
| `dm/host/dm_modmenu.c` | Server-tick engine: 16 presets, auto-equip, AI squad summoner, formation regroup, No-Clip, Chaos Mode, Map Reveal, warps & spawners |
| `dm/android/app/src/main/java/com/xiaoboluo/d2r/ModMenuOverlay.java` | Non-root floating `MOD` pill and 5-tab Diablo-styled Android overlay |

---

## Credits & Upstream

Built on top of the open-source [`jhaizhou-ops/d2r-mobile`](https://github.com/jhaizhou-ops/d2r-mobile) project and its Android/Vulkan community port. All original upstream features—touch & controller support, Greater Rift, Endgame Boss Rush, Elysium mode, Chronicle stash, Trove, Pouch, and auto-potions—remain intact. Licensed under the MIT License.
