# Architecture

Build Upgrade is a native C++20 DLL loaded by POEFixer from `Plugins/BuildUpgrade/BuildUpgrade.dll`. It talks to the game only through the POEFixer plugin SDK (v6), draws with the host's Dear ImGui context, and keeps everything else inside its own folder.

```text
                       ┌──────────────── POEFixer host ────────────────┐
                       │ InventoryService · ComponentsService · Lang … │
                       └───────────────┬───────────────────────────────┘
                                       │ SDK v6 (PluginSDK.h, POD only)
┌──────────────────────────────────────▼─────────────────────────────────────┐
│ BuildUpgradePlugin (src/BuildUpgrade.cpp)                                  │
│                                                                            │
│  Tick() ── scan schedule ──► Analyze() ──► Compare() ──► m_entries          │
│    │                          │   ▲                         │              │
│    │                          │   │                         ▼              │
│    │        ReadItem() ◄──────┘   │                 DrawOverlay / tabs      │
│    │          │  cache            │                                         │
│    │          ▼                   │                                         │
│    │   RecoverHiddenMods ──► StatLearner (config/stat_ids.json)             │
│    │                              │                                         │
│    └─ Catalog (worker thread) ────┤  mod catalog + data/poe2db.json        │
│                                   │                                         │
│       BuildProfile ── weights ────┴──► ItemScorer                           │
└────────────────────────────────────────────────────────────────────────────┘
```

## The analysis loop

`DrawUI()` runs every frame and calls `Tick()`, which does two things on timers:

1. **Scan schedule (every 150 ms, one request per tick).** The host keeps one pending scan request, so two in one frame cancel each other. A full scan (`Scan(-1)`) refreshes the bags; it does **not** fill the equipment places. Each equipment inventory (`Weapon1`, `Helm1`, `Ring2`, …) is filled only by a scan of its own, so those are interleaved between full scans: two equipment scans per full scan while a place is still unread, then one. Vendor windows (`PSDK_INVENTORY_ID_NPC_SHOP`) take every other full-scan turn when enabled.
2. **Analysis (every 200 ms).** `Analyze()` reads every inventory, classifies it (equipment place, backpack, stash tab, vendor), reads the items, builds the profile, scores and compares.

### Reading items

`ReadItem()` caches one `ItemData` per item entity address. An entry is re-read after 4 s (1 s while unidentified) or when its path changes, and the whole cache is dropped on area change because the game reuses addresses. A read collects:

- every mod list (`ReadItemMods`: implicit, explicit, enchant and the two lists PoE1 called Hellscape / Crucible), with the game's own wording (`FormatStatLocalized`) for the first stat and, for hybrid mods, the second;
- base defences (`ReadItemBaseStats`), corrected for hosts that return armour and evasion swapped (`LearnDefenceOrder`, decided once from a pure-armour or pure-evasion poe2db base);
- the poe2db base (`Catalog::FindBase`, by English base or unique name, falling back to the name the host prices the item by);
- mods missing from the list (`RecoverHiddenMods`): first through the item's Mods component, then from its aggregated stats using learned stat ids.

### Equipment memory

Equipment places are tracked one by one (`m_eqSlotKnown`). A place becomes known when its inventory reports an item, or reports none while on screen or after its own scan. Known places are kept across areas: an item's mods do not change, only its entity address. A weapon-set swap forgets the two weapon places. Candidates whose slot is not known yet get the `Pending` verdict instead of a comparison against nothing.

## Modules

| Module | Role |
|---|---|
| `Catalog.h` | Loads, on a worker thread, POEFixer's per-class mod catalog (`Resources/mod_categories/*.json`: path → class, mod id → stat keys, best roll per class and stat) and `data/poe2db.json` (bases, uniques, gem tags, skill id → gem). Read-only once `Ready()`. |
| `StatGroups.h` | The ~50 weighted stat groups, the ordered rules mapping a Mods.dat stat key to up to three groups, item class → equipment slot, and per-slot defence yardsticks. |
| `ItemScorer.h` | `ScoreItem()`: one item's mods → `Score` (total, per-stat contributions, resistances, defences, weapon DPS, per-group fractions). See [SCORING.md](SCORING.md). |
| `BuildProfile.h` | `BuildAutoProfile()`: life/ES, defence shares, weapon class, skill tags and gear investment → archetype, element shares and automatic weights. |
| `StatLearner.h` | Learns numeric stat id → stat key pairings from unique value matches between an item's listed mods and its aggregated stats; a disagreement disables an id. Persisted in `config/stat_ids.json`. |
| `Settings.h` | `config/settings.json`: window, overlay, sources, thresholds, weight overrides, tester checklist. |
| `MiniJson.h` | A small read-only JSON parser (no dependency). |

## Comparison rules

| Candidate | Compared with |
|---|---|
| Ring | The worn ring with the lower score (empty ring place → *Empty slot*) |
| One-handed weapon | Worn main hand |
| Two-handed weapon | Worn main hand + off hand |
| Off hand | Worn off hand; *Not comparable* with a two-hander, except a quiver with a bow |
| Other | The worn item of the same slot |

`delta = (candidate − worn) / max(|worn|, 1) × 100`. Above the upgrade threshold → *Upgrade*, below minus the downgrade threshold → *Downgrade*, otherwise *About the same*.

## Files at runtime

```text
Plugins/BuildUpgrade/
  BuildUpgrade.dll
  lang/<code>.json        UI texts (en compiled in)
  data/poe2db.json        game data
  config/settings.json    written by the plugin
  config/stat_ids.json    learned stat ids
  reports/report-*.md     Tester reports saved to file
```

The plugin also reads `<POEFixer>/Resources/mod_categories/` (shipped and kept up to date by POEFixer).
