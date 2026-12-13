# Scoring

## One stat

Every stat on an item is measured against the **best roll** the game allows for that stat on that item class: the highest value of any tier in POEFixer's mod catalog. When the catalog does not list the stat for the class, the best roll on any class is used, then a per-group default.

```text
fraction = clamp(value / bestRoll, -2, 2)
points   = weight(group) × fraction × 10
```

A perfect tier-1 roll in a group weighted 10 is worth **100 points**; the same roll in a group weighted 3 is worth 30. Negative values ("reduced …") subtract.

- **Added damage** ("Adds 6 to 11 Cold Damage") is one stat valued at its average, against the average of the best min and max rolls.
- **Hybrid mods** ("increased Energy Shield and +Life") count each stat separately.
- **"All resistances" and "all attributes"** count for each of the three groups, each measured against the best roll of that group's *single* stat on the item class: +15% to all Elemental Resistances scores like three separate +15% resistances.
- **Map, league and display-only stats** are ignored (shown greyed out in breakdowns).
- **Stats the plugin cannot value** (unique mechanics like "Gain no inherent bonus from Intelligence", thorns, rage…) count 0, but they are not silent: the item gets a `?` and the comparison panel lists them, for the candidate and for the worn item. Judge those yourself.

## Item-level values

- **Defences.** Armour pieces add their own armour, evasion and energy shield: base value plus local flat, times local increase (energy shield as computed by the game). Each is measured against **2.2 ×** the best plain base of that item class from poe2db (a well-rolled piece), then weighted like a stat with a **1.5 ×** factor.
- **Weapon DPS.** Attack weapons with a known base fold their local damage mods into real DPS:

  ```text
  physical = (base avg + added phys avg) × (1 + increased phys %)
  elemental = base elemental avg + added elemental avg
  aps   = base aps × (1 + increased attack speed %)
  crit  = base crit × (1 + increased crit %)
  DPS   = (physical + elemental) × aps × (1 + crit × (1 + crit bonus %))
  ```

  DPS is measured against **4 ×** the best plain base DPS of the class and weighted by *Weapon damage (local)* with a **2.5 ×** factor.

## Automatic weights

`BuildProfile.h` derives every weight from what it reads:

| Signal | Effect |
|---|---|
| Energy-shield share of life + ES | Life `1 + 9 × (1 − share)`, Energy shield `1 + 9 × share` |
| Armour / evasion / ES share of worn armour pieces | Armour and Evasion `1 + 6 × share` |
| Weapon class | Wand / staff / sceptre / focus → spell; bow / crossbow → ranged attack; other weapons → attack; sceptre leans minion |
| Skill tags (poe2db) | Spell vs Attack share overrides the weapon guess; Projectile vs Melee sets ranged; two Minion skills make a minion build |
| Element tags and gear | Element shares from skills (2 points each) plus what worn gear stacks (damage, +spell levels, gain-as) |
| Gear investment | Damage, speed and level groups the gear already stacks get up to +3 |

Constant defaults: elemental resistances 7, chaos resistance 4, maximum resistances 6, movement speed 8, attributes 2.

Examples for a cold spell caster: *+ All spell levels* 9, *+ Cold spell levels* up to 9 × cold share, *Cold damage* `1 + 7 × cold share`, *Cast speed* 6, *Attack damage* 0.

Every weight can be overridden in the **Weights** tab; **Freeze current weights** copies them all to manual.

## Verdicts

| Verdict | Meaning |
|---|---|
| Upgrade | Score at least the upgrade threshold (default 5 %) above the worn item |
| Downgrade | At least the downgrade threshold (default 5 %) below |
| About the same | In between (shown on the overlay only if enabled) |
| Empty slot | Nothing worn there |
| Not comparable | E.g. an off hand while wielding a two-hander |
| Unidentified | Skipped (setting) |
| Reading your gear… | The slot it competes for has not been read yet |

`?` marks a comparison that ignores at least one mod the plugin cannot value (on either item).

`!` marks an item that would lose at least the configured amount (default 20) of fire + cold + lightning resistance in total.
