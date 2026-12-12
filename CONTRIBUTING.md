# Contributing to Build Upgrade

Thanks for helping! This project lives on real players' feedback, so every report counts, whether it is a one-line bug or a full pull request.

- [Ways to contribute](#ways-to-contribute)
- [Reporting a bug](#reporting-a-bug)
- [Reporting a wrong verdict](#reporting-a-wrong-verdict)
- [Suggesting a feature](#suggesting-a-feature)
- [Development setup](#development-setup)
- [Pull requests](#pull-requests)
- [Coding guidelines](#coding-guidelines)
- [Translations](#translations)
- [Updating game data](#updating-game-data)
- [Releases](#releases)

By participating you agree to the [Code of Conduct](CODE_OF_CONDUCT.md).

## Ways to contribute

| You want to… | Do this |
|---|---|
| Report something broken | [Bug report](https://github.com/cccarv82/poe2-build-upgrade/issues/new?template=bug_report.yml), with the Tester report |
| Say a verdict is wrong ("this ring is not an upgrade!") | [Tester report](https://github.com/cccarv82/poe2-build-upgrade/issues/new?template=tester_report.yml), type *Wrong verdict* |
| Share a test session | [Tester report](https://github.com/cccarv82/poe2-build-upgrade/issues/new?template=tester_report.yml), type *Checklist only* |
| Propose an idea | [Feature request](https://github.com/cccarv82/poe2-build-upgrade/issues/new?template=feature_request.yml) |
| Ask a question | [Discussions](https://github.com/cccarv82/poe2-build-upgrade/discussions) |
| Fix or build something | Read on, then open a pull request |

Before opening an issue, search the [existing issues](https://github.com/cccarv82/poe2-build-upgrade/issues): a 👍 on an existing one helps more than a duplicate.

## Reporting a bug

The fastest path is the plugin's own **Tester** tab:

1. Reproduce the problem in game.
2. If it concerns an item, hover it on the inventory overlay (or select it in **Results**) so it is attached to the report.
3. Open **Tester**, pick the report type, write a short title, what happened and what you expected.
4. Press **Report on GitHub**. The report is copied to your clipboard and the issue form opens: paste it into the **Report** field.

The report holds everything we need (plugin and data versions, game language, build profile, weights, equipped items with their raw mods, the item in focus with its scoring breakdown, the results list and the inventories in use). It never holds a character name, account name or memory address. Please do not edit it by hand: the raw values are what make a bug reproducible.

If POEFixer crashes or the plugin does not load, there is no Tester report: use the bug form and include the POEFixer version, the plugin version (shown in the plugin tab) and what you did.

## Reporting a wrong verdict

Verdicts depend on weights, so tell us what you expected **and why** ("my build is cold, this gives +2 cold spell levels"). Hover the item before generating the report: its full breakdown (every stat, its share of the best roll and its points) is what lets us fix the weighting.

## Suggesting a feature

Describe the problem first, then the solution you imagine. "I can never tell if a jewel is better" is more useful than "add jewels". Mention how you would expect it to look in game.

## Development setup

**Requirements**

- Windows 10/11 x64
- Visual Studio 2022 or newer, workload **Desktop development with C++** (MSVC v143+ and a Windows 10/11 SDK)
- Python 3.10+ (generates the embedded English texts)
- Git
- POEFixer and Path of Exile 2 to test in game

**Get the code**

```powershell
git clone --recurse-submodules https://github.com/cccarv82/poe2-build-upgrade.git
cd poe2-build-upgrade
```

Forgot `--recurse-submodules`? Run `git submodule update --init`. The submodule [`external/POEFixerSDK`](https://github.com/POEFixer/ExamplePlugin) holds the plugin SDK headers and Dear ImGui 1.93.0. It is pinned on purpose: POEFixer refuses a plugin built for another SDK or ImGui version, so only move it when the host's SDK moves.

**Build, install, run**

```powershell
.\build.ps1 -Install "C:\path\to\POEFixer"
```

Close POEFixer first (a loaded DLL cannot be overwritten), then start it and enable the plugin. `BuildUpgrade.sln` opens in Visual Studio for debugging; build `Debug|x64` and attach to `Fixer.exe`.

**Where to look**

| File | Responsibility |
|---|---|
| `src/BuildUpgrade.cpp` | Plugin class: scanning, analysis loop, overlay, every tab, tester report |
| `src/BuildProfile.h` | Reads the character and derives the automatic weights |
| `src/ItemScorer.h` | Turns an item's mods into a score (best-roll fractions, weapon DPS, defences) |
| `src/StatGroups.h` | Stat groups, the stat-key → group rules, item classes → slots |
| `src/Catalog.h` | Loads the mod catalog and `data/poe2db.json` on a worker thread |
| `src/StatLearner.h` | Learns numeric stat ids from aggregated item stats |
| `src/Settings.h`, `src/MiniJson.h` | Settings file and a small JSON reader |

[docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) explains how they fit together.

## Pull requests

1. Open or comment on an issue first for anything bigger than a small fix, so we agree on the approach.
2. Branch from `main`: `fix/short-name`, `feat/short-name` or `docs/short-name`.
3. Keep the change focused. One concern per pull request.
4. Make sure it builds with `.\build.ps1` without new warnings, and test it in game.
5. Update `CHANGELOG.md` under **Unreleased**, and the docs if behaviour changes.
6. Fill in the pull request template, including how you tested.

Commit messages follow [Conventional Commits](https://www.conventionalcommits.org/): `fix: ring compared with the wrong slot`, `feat: score jewels`, `docs: …`, `refactor: …`, `chore: …`.

CI builds every pull request; it must be green before merge.

## Coding guidelines

- **C++20, MSVC.** Match the surrounding code: naming (`PascalCase` types and functions, `m_` members, `kConstants`), 4-space indent, comments that explain *why*.
- **Only POD crosses the host boundary.** Go through the SDK services; never cache an item `Address` across areas or keep pointers returned by the host.
- **The frame is sacred.** `DrawUI` runs every frame: no file IO, no catalog parsing, no per-frame allocation storms. Heavy work goes through the timers in `Tick()` or the worker thread.
- **Every user-visible text goes through `I18n::Tr` / `TrF` / `TrId`** with a key in `lang/en.json`. Log lines stay English.
- **No new dependencies** without discussion: the DLL is self-contained.
- **Never compare game text with an English literal.** Match items by path, mod id or stat key.

## Translations

UI texts live in `lang/<code>.json`, one flat object per program language (`en`, `pt_BR`, `ru`, `th`, `de`, `fr`, `es`, `ja`, `ko`, `zh_TW`). To add or improve one:

1. Copy `lang/en.json` to the language's file (or edit the existing one), keeping every key and every `{placeholder}`.
2. Do not use printf formats (`%d`) or `###` in values.
3. Check the file with the SDK's gate: `python external/POEFixerSDK/tools/plugin_i18n/gen.py --gate .`

After changing `en.json`, rebuild (the build regenerates `src/lang_en.generated.h`).

## Updating game data

`data/poe2db.json` is generated, never edited by hand:

```powershell
python tools\fetch_poe2db.py --refresh --pob-gems "C:\path\to\POEFixer\Plugins\BuildPlanner\data\gems.json"
```

The tool waits one second between requests: please keep it that way, poe2db.tw is a community site. Commit the regenerated file in its own pull request, mentioning the game patch.

## Releases

Maintainers release by tagging `vX.Y.Z` on `main` after bumping the version in `POEFIXER_PLUGIN_INFO` (`src/BuildUpgrade.cpp`) and moving the changelog's **Unreleased** section under the new version. The release workflow builds the zip and publishes the GitHub release. Version rules come from POEFixer: `X.Y.Z` where `Y` and `Z` are single digits (`1.0.9` → `1.1.0`).
