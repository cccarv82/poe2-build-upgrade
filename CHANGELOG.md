# Changelog

All notable changes are documented here. The format follows [Keep a Changelog](https://keepachangelog.com/en/1.1.0/), and versions follow POEFixer's `X.Y.Z` rule.

## [Unreleased]

## [1.0.1] - 2026-12-12 — first public beta

### Added
- **Tester** tab: report type, title, description, a 12-point test checklist, and the item in focus (last hovered or selected); copies a complete Markdown report for the issue tracker, saves it to `reports/`, or opens the GitHub issue form.
- Equipment read one slot at a time, remembered across areas; items whose slot is not read yet show **Reading your gear…** instead of a wrong verdict.
- Hidden mods recovered from an item's aggregated stats through learned stat ids (`config/stat_ids.json`), and from the item's Mods component.
- Hybrid mods show their second stat in the game's wording.
- Skill tags for 441 gems from poe2db.tw (overview page plus each missing active gem's own page).
- Copy diagnostics button and a *First item* column in **Diagnostics**.
- The comparison (hover panel, Results details, Tester report) shows, stat group by stat group, the points of the item, of the worn item and the change, so a downgrade shows in red what it loses.

### Fixed
- Worn items not detected (the host fills an equipment slot only when that slot is scanned).
- Armour and evasion swapped (the host returns them in the other order; detected from a pure-armour or pure-evasion base).
- Slow, wrong "upgrade" flash when first opening the inventory.

## [1.0.0] - 2026-12-12

### Added
- Automatic build profile: life / energy shield, armour / evasion share, archetype from weapon and skill tags, damage elements from skills and gear.
- About 50 weighted stat groups with automatic weights and manual overrides.
- Scoring against the mod catalog's best rolls; real weapon DPS and base-relative defences from poe2db.tw data.
- Comparison with the worn item (weaker ring, two-hander vs weapon + off hand, quiver only with a bow), resistance-loss warning.
- Inventory overlay with colour, percentage and hover comparison panel; backpack, stash tabs and vendor windows.
- Results, Equipped, My build, Weights and Diagnostics tabs; English and Brazilian Portuguese.

[Unreleased]: https://github.com/cccarv82/poe2-build-upgrade/compare/v1.0.1...HEAD
[1.0.1]: https://github.com/cccarv82/poe2-build-upgrade/releases/tag/v1.0.1
[1.0.0]: https://github.com/cccarv82/poe2-build-upgrade/releases
