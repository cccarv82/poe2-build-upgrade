<div align="center">

# Build Upgrade

**Know at a glance whether an item is an upgrade for *your* build.**

A [POEFixer](https://github.com/POEFixer) plugin for Path of Exile 2 that reads your character, works out what your build values, and marks every item in your bags, an open stash tab or a vendor window as an **upgrade** or a **downgrade** over what you wear.

[![Build](https://github.com/cccarv82/poe2-build-upgrade/actions/workflows/build.yml/badge.svg)](https://github.com/cccarv82/poe2-build-upgrade/actions/workflows/build.yml)
[![Release](https://img.shields.io/github/v/release/cccarv82/poe2-build-upgrade?include_prereleases&sort=semver)](https://github.com/cccarv82/poe2-build-upgrade/releases)
[![License: MIT](https://img.shields.io/badge/license-MIT-blue.svg)](LICENSE)
![Platform](https://img.shields.io/badge/platform-Windows%20x64-lightgrey)
![PoE2](https://img.shields.io/badge/Path%20of%20Exile%202-1.0-8a2be2)

[Features](#features) · [Install](#install) · [How it works](#how-it-works) · [Testing](#help-test-it) · [Build from source](#build-from-source) · [Contributing](CONTRIBUTING.md) · [Português](README.pt-BR.md)

</div>

---

> [!WARNING]
> POEFixer reads the game's memory. Third-party tools that do so break Grinding Gear Games' Terms of Use and can get an account banned. This project is a plugin for that tool and carries the same risk: **use it at your own risk**. It is not affiliated with or endorsed by Grinding Gear Games.

## Features

- **Fully automatic build reading.** No import, no PoB code: the plugin reads your live character.
  - Life vs energy shield, and the armour / evasion / ES of what you wear
  - Archetype (spell, attack, minion, ranged) from your weapon **and** the real tags of the skills on your bar
  - Damage elements from your skills and from what your gear already stacks
- **Every stat weighted for that build.** About 50 stat groups (resistances, +skill levels, cast speed, crit, minions, …) get automatic weights from 0 to 10. Any weight can be overridden or frozen.
- **Fair, comparable scores.** Each mod is measured against the best roll the game allows for that stat on that item class (tier 1 maximum), so a perfect T1 mod in a weight-10 group is worth 100 points.
- **Real weapon DPS and defences.** Attack weapons are scored on their actual DPS (base damage, added damage, % physical, attack speed, crit), and armour pieces on their armour / evasion / ES against the best base of their class.
- **Smart comparisons.** A ring is compared with your weaker ring, a two-hander with weapon + off hand, a quiver only when you wield a bow.
- **Resistance safety net.** An item that would cost you a lot of elemental resistance is flagged with `!`.
- **Honest about what it cannot judge.** Mods it cannot value (unique mechanics like "Gain no inherent bonus from Intelligence") put a `?` on the item and are listed in the comparison.
- **On-screen overlay.** Green (upgrade), blue (fills an empty slot), red (downgrade), with the difference in percent and a comparison panel when you hover the item.
- **Backpack, stash tabs and vendors** are all analysed.
- **Built for testers.** A Tester tab produces a complete, privacy-safe report in the exact format the issue tracker expects.
- **Localised.** English and Brazilian Portuguese; the game's own mod texts follow the game language.

<p align="center">
  <img src="docs/images/my-build.png" width="48%" alt="My build tab: archetype, elements, defences and skills read from the character">
  <img src="docs/images/equipped.png" width="48%" alt="Equipped tab: each worn item with its score and the mods that count">
</p>

## Requirements

| | |
|---|---|
| Game | Path of Exile 2 (1.0) on Windows |
| Host | POEFixer with **plugin SDK v6** and **Dear ImGui 1.93.0** (desktop 395 or newer recommended) |
| Runtime | Microsoft Visual C++ 2015–2022 Redistributable (x64), already present wherever POEFixer runs |

## Install

1. Download `BuildUpgrade-<version>.zip` from the [latest release](https://github.com/cccarv82/poe2-build-upgrade/releases).
2. Close POEFixer.
3. Extract the zip into your POEFixer folder. You should end up with:
   ```text
   <POEFixer>\Plugins\BuildUpgrade\BuildUpgrade.dll
   <POEFixer>\Plugins\BuildUpgrade\lang\*.json
   <POEFixer>\Plugins\BuildUpgrade\data\poe2db.json
   ```
4. Start POEFixer, open **Plugins → Build Upgrade** and tick **Enabled**.
5. In game, open your inventory. The first time, give it a second or two to read every equipment slot.

To update, repeat steps 2–3 (your settings in `config\` are kept).

## Usage

| Tab | What it shows |
|---|---|
| **Results** | Every analysed item, best upgrades first. Click a row for the full breakdown. |
| **Equipped** | Your worn items, their score and the stats that make it. |
| **My build** | What the plugin read from your character and why it weights stats the way it does. |
| **Weights** | Automatic weight of every stat group; tick **Manual** to set your own, or **Freeze** them all. |
| **Tester** | Builds a bug / test report for the issue tracker (see below). |
| **Diagnostics** | Raw state: inventories, data files, learned stat ids. **Copy diagnostics** for support. |

Settings (plugin tab in POEFixer): window and overlay opacity, toggle hotkey, which sources to analyse, upgrade / downgrade thresholds and the resistance-loss warning.

## How it works

```text
 live game state ──► BuildProfile ──► stat-group weights ─┐
 (life/ES, weapon,    (archetype,      (auto, overridable) │
  skills, gear)        elements)                           ▼
 item mods ──► mod catalog + poe2db ──► ItemScorer ──► score ──► compare with the worn item ──► verdict
               (best rolls, bases,      (fraction of best roll × weight,
                skill tags)              weapon DPS, defences)
```

- **Mod catalog** — POEFixer's own per-class mod tiers (`Resources/mod_categories`) give the best roll of every stat on every item class.
- **poe2db data** — `data/poe2db.json` (generated by [`tools/fetch_poe2db.py`](tools/fetch_poe2db.py) from [poe2db.tw](https://poe2db.tw)) adds skill-gem tags, base weapon damage / attack speed / crit, base defences and unique → base mappings.
- **Learned stat ids** — a few PoE2 mods only appear in an item's aggregated stats, by number. The plugin learns which number is which stat from your own items (`config/stat_ids.json`).

The full design is in [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) and the scoring rules in [docs/SCORING.md](docs/SCORING.md).

### Known limitations

- **Runes and soul cores are not counted**, neither on worn items nor on candidates: the plugin SDK cannot read sockets. Comparisons are item-against-item, without runes on either side.
- Worn items are read one equipment slot at a time: right after POEFixer starts, items whose slot is not read yet show **Reading your gear…** for a second or two. Once read, the gear is remembered across areas.
- Resistance cap and overcap are not known to the plugin (the SDK does not expose the character's final resistances), so extra resistance on a capped character is valued like any other.
- Weights are a heuristic, not a full PoB simulation: use the **Weights** tab when your build values something unusual.
- Base lookups use English names; non-English clients rely on the name POEFixer prices items by.

## Help test it

Testing is the most valuable contribution right now. Open the **Tester** tab, describe what you saw, mark the checklist, then press **Report on GitHub**: the full report is copied to the clipboard and the right issue form opens. The tester guide is in [docs/TESTING.md](docs/TESTING.md).

The report contains your build, gear and bag items. It contains **no character name, account name or memory address**.

## Build from source

```powershell
git clone --recurse-submodules https://github.com/cccarv82/poe2-build-upgrade.git
cd poe2-build-upgrade
.\build.ps1                               # build\Release\Plugins\BuildUpgrade
.\build.ps1 -Install "C:\path\to\POEFixer"  # build and copy into POEFixer (close it first)
.\build.ps1 -Package                      # dist\BuildUpgrade-<version>.zip
```

You need Visual Studio 2022 (or newer) with **Desktop development with C++**, and Python 3 (for the embedded-English generator). The POEFixer plugin SDK is a git submodule at [`external/POEFixerSDK`](https://github.com/POEFixer/ExamplePlugin), pinned to the SDK version the plugin is built against.

Refreshing the poe2db data after a game patch:

```powershell
python tools\fetch_poe2db.py --refresh --pob-gems "C:\path\to\POEFixer\Plugins\BuildPlanner\data\gems.json"
```

## Project layout

```text
src/                 plugin source (C++20, header-only modules + BuildUpgrade.cpp)
lang/                UI texts per program language (en.json is compiled in)
data/poe2db.json     generated game data (bases, skill tags, uniques)
tools/               data generator
docs/                architecture, scoring, testing guide
external/POEFixerSDK POEFixer plugin SDK (git submodule)
```

## Contributing

Bug reports, test reports, ideas and pull requests are welcome. Please read [CONTRIBUTING.md](CONTRIBUTING.md) and the [Code of Conduct](CODE_OF_CONDUCT.md). Security issues: see [SECURITY.md](SECURITY.md).

## Acknowledgements

- [POEFixer](https://github.com/POEFixer) for the host and its plugin SDK.
- [poe2db.tw](https://poe2db.tw) for the game data this plugin's data file is generated from.
- [Path of Building Community](https://github.com/PathOfBuildingCommunity) for the gem id list.
- [Dear ImGui](https://github.com/ocornut/imgui) by Omar Cornut.

## License

[MIT](LICENSE) © 2026 Carlos Carvalho. Path of Exile is a trademark of Grinding Gear Games; this project is unofficial and unaffiliated.
