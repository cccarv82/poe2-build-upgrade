#pragma once
// ============================================================================
// ItemScorer.h — turns one item's mods into a build score.
//
// Every stat is measured against the best roll the game allows for it on that
// item class (tier 1 maximum, from the mod catalog): a T1 roll is 1.0, half of
// it 0.5. That fraction times the stat group's weight (0-10) times 10 gives the
// stat's points, so a perfect T1 mod in a weight-10 group is worth 100 points.
// Armour / evasion / energy shield pieces add their own defence total the same
// way, measured against a top base of their slot.
// ============================================================================

#include "Catalog.h"
#include "StatGroups.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

namespace bu {

using Weights = std::array<float, kGroupCount>;

struct ModLine {
    std::string statKey;
    std::string modId;
    std::string text;      // the game's own wording when the host can format it
    std::string text2;     // the same for a hybrid mod's second stat
    float v0 = 0.f;
    float v1 = 0.f;
    PluginSDK::ModKind kind = PluginSDK::ModKind::Explicit;
};

// What one read of an item gives; cached by the plugin, scored many times.
struct ItemData {
    uintptr_t address = 0;
    std::string path;
    std::string itemClass;
    ClassInfo cls;
    std::string name;       // unique name, else base type name (game language)
    std::string baseName;
    int rarity = 0;
    int requiredLevel = 0;
    int itemLevel = 0;
    bool identified = true;
    bool corrupted = false;
    bool valid = false;
    std::vector<ModLine> mods;
    PluginSDK::ItemBaseStats base;
    const BaseInfo* baseInfo = nullptr;   // poe2db base data, when the base is known
    std::string englishName;              // the name the host prices the item by
    std::vector<std::pair<int, int>> unexplained;   // aggregated stats no mod explains (id, value)
    int recovered = 0;                    // mods rebuilt from aggregated stats / the Mods component
    std::chrono::steady_clock::time_point readAt{};
};

struct Contribution {
    Group group = Group::Other;
    std::string label;      // mod text or stat key
    float value = 0.f;
    float fraction = 0.f;   // of the best roll
    float points = 0.f;
};

enum ResIndex { kResFire, kResCold, kResLightning, kResChaos };

struct Score {
    float total = 0.f;
    std::vector<Contribution> parts;
    std::array<float, 4> res{ 0.f, 0.f, 0.f, 0.f };
    float armour = 0.f, evasion = 0.f, energyShield = 0.f;
    std::array<float, kGroupCount> fractionByGroup{};   // summed fractions, for the build profile
    // Attack weapons with a known base: the weapon's own damage per second.
    bool hasDps = false;
    float physDps = 0.f, eleDps = 0.f, dps = 0.f, aps = 0.f, crit = 0.f;
    // Mods the plugin cannot value (unique mechanics like "Gain no inherent bonus from
    // Intelligence", thorns, rage...): they count 0, so the verdict is less certain.
    std::vector<std::string> unvalued;
};

// Stats that are fine to leave unvalued: cosmetic, map/league, or too small to matter.
inline bool IsNegligibleKey(std::string_view k) {
    return k.empty() || Has(k, "light_radius") || Has(k, "attribute_requirements") || Has(k, "dummy_stat") ||
           Has(k, "art_variation") || Has(k, "local_jewel") || Has(k, "knockback") || Has(k, "charm_slots") ||
           Has(k, "_league_level") || Starts(k, "map_") || Starts(k, "maps_");
}

// The yardstick of one stat for one group. A stat that counts for several groups ("+15% to
// all Elemental Resistances", "+10 to all Attributes") is measured, per group, against the
// best roll of that group's single stat: 15% all res is a 15% fire res, not 15/18 of a
// best "all res" roll counted three times.
inline float RefFor(const Catalog& catalog, const std::string& itemClass, const std::string& key, Group g) {
    if (key == "base_resist_all_elements_%" || key == "additional_all_attributes") {
        const char* single = nullptr;
        switch (g) {
            case Group::FireRes:      single = "base_fire_damage_resistance_%"; break;
            case Group::ColdRes:      single = "base_cold_damage_resistance_%"; break;
            case Group::LightningRes: single = "base_lightning_damage_resistance_%"; break;
            case Group::Strength:     single = "additional_strength"; break;
            case Group::Dexterity:    single = "additional_dexterity"; break;
            case Group::Intelligence: single = "additional_intelligence"; break;
            default: break;
        }
        if (single) {
            const float r = catalog.BestRoll(itemClass, single);
            if (r > 0.f) return r;
        }
    }
    return catalog.BestRoll(itemClass, key);
}

constexpr float kPointsPerWeight = 10.f;
constexpr float kDefenceFactor = 1.5f;
constexpr float kWeaponDpsFactor = 2.5f;   // the weapon is most of an attack build's damage
constexpr float kEndgameDpsFactor = 4.f;   // a well-rolled weapon vs the best plain base of its class
constexpr float kEndgameDefFactor = 2.2f;  // a well-rolled armour piece vs the best plain base of its class

// Weapon-local damage stats, folded into the weapon's DPS when its base is known.
struct WeaponLocals {
    float addPhys[2] = { 0, 0 };
    float addEle[4][2] = { { 0, 0 }, { 0, 0 }, { 0, 0 }, { 0, 0 } };
    float incPhys = 0, incSpeed = 0, incCrit = 0, critBonus = 0;

    // true when the stat is one of these (and was taken).
    bool Take(const std::string& key, float v0, float v1) {
        static const char* kEle[4] = { "fire", "cold", "lightning", "chaos" };
        if (key == "local_physical_damage_+%") { incPhys += v0; return true; }
        if (key == "local_attack_speed_+%") { incSpeed += v0; return true; }
        if (key == "local_critical_strike_chance_+%") { incCrit += v0; return true; }
        if (key == "local_critical_strike_multiplier_+") { critBonus += v0; return true; }
        if (Starts(key, "local_minimum_added_") && Has(key, "_damage")) {
            if (Has(key, "physical")) { addPhys[0] += v0; addPhys[1] += v1; return true; }
            for (int i = 0; i < 4; ++i)
                if (Has(key, kEle[i])) { addEle[i][0] += v0; addEle[i][1] += v1; return true; }
        }
        return false;
    }
};

inline Score ScoreItem(const ItemData& item, const Catalog& catalog, const Weights& w) {
    Score s;
    if (!item.valid) return s;

    float flatA = 0, flatE = 0, incA = 0, incE = 0;
    const BaseInfo* bi = item.baseInfo;
    const bool dpsWeapon = bi && bi->IsAttackWeapon();
    WeaponLocals wl;

    auto add = [&](Group g, const std::string& label, float value, float ref) {
        if (ref <= 0.f) ref = Info(g).defaultRef;
        float frac = std::clamp(value / ref, -2.f, 2.f);
        float pts = w[static_cast<int>(g)] * frac * kPointsPerWeight;
        s.fractionByGroup[static_cast<int>(g)] += frac;
        s.total += pts;
        s.parts.push_back({ g, label, value, frac, pts });
    };

    for (const ModLine& m : item.mods) {
        std::vector<std::string> keys;
        if (const auto* k = catalog.StatKeysOf(m.modId)) keys = *k;
        if (keys.empty()) {
            keys.push_back(m.statKey);
            // A mod the catalog does not list: "minimum_added" pairs with its "maximum_added".
            if (Has(m.statKey, "minimum_added") && m.v1 != 0.f) {
                std::string mx = m.statKey;
                mx.replace(mx.find("minimum"), 7, "maximum");
                keys.push_back(mx);
            }
        }
        const std::string& label = m.text.empty() ? keys[0] : m.text;

        // Weapon damage mods go into the weapon's DPS below.
        if (dpsWeapon && wl.Take(keys[0], m.v0, m.v1)) {
            s.parts.push_back({ Group::WeaponLocal, label, m.v0, 0.f, 0.f });
            if (keys.size() >= 2 && !Has(keys[1], "maximum")) {
                GroupList gl = GroupsForKey(keys[1]);
                for (int j = 0; j < gl.n; ++j)
                    if (gl.g[j] != Group::Other) add(gl.g[j], keys[1], m.v1, catalog.BestRoll(item.itemClass, keys[1]));
            }
            continue;
        }

        // "Adds # to # Damage": one stat, valued at its average.
        if (keys.size() >= 2 && Has(keys[0], "minimum") && Has(keys[1], "maximum")) {
            float ref = (catalog.BestRoll(item.itemClass, keys[0]) + catalog.BestRoll(item.itemClass, keys[1])) * 0.5f;
            GroupList gl = GroupsForKey(keys[1]);
            for (int i = 0; i < gl.n; ++i) add(gl.g[i], label, (m.v0 + m.v1) * 0.5f, ref);
            continue;
        }

        const float vals[2] = { m.v0, m.v1 };
        const size_t n = (std::min)(keys.size(), size_t(2));
        for (size_t i = 0; i < n; ++i) {
            const std::string& key = keys[i];
            const float v = vals[i];
            if (IsLocalDefenceKey(key)) {
                if (key == "local_base_physical_damage_reduction_rating") flatA += v;
                else if (key == "local_base_evasion_rating") flatE += v;
                else if (key == "local_energy_shield") {}   // already in the computed ES
                else {
                    const bool a = Has(key, "armour") || Has(key, "physical_damage_reduction");   // ES: already computed
                    const bool e = Has(key, "evasion");
                    if (a) incA += v;
                    if (e) incE += v;
                }
                continue;
            }
            if (key == "base_resist_all_elements_%") {
                s.res[kResFire] += v; s.res[kResCold] += v; s.res[kResLightning] += v;
            } else if (key == "base_fire_damage_resistance_%") s.res[kResFire] += v;
            else if (key == "base_cold_damage_resistance_%") s.res[kResCold] += v;
            else if (key == "base_lightning_damage_resistance_%") s.res[kResLightning] += v;
            else if (key == "base_chaos_damage_resistance_%") s.res[kResChaos] += v;
            else if (key == "fire_and_chaos_damage_resistance_%") { s.res[kResFire] += v; s.res[kResChaos] += v; }
            else if (key == "cold_and_chaos_damage_resistance_%") { s.res[kResCold] += v; s.res[kResChaos] += v; }
            else if (key == "lightning_and_chaos_damage_resistance_%") { s.res[kResLightning] += v; s.res[kResChaos] += v; }

            GroupList gl = GroupsForKey(key);
            const std::string& lbl = (i == 0) ? label : (m.text2.empty() ? key : m.text2);
            for (int j = 0; j < gl.n; ++j) {
                if (gl.g[j] == Group::Other) {
                    s.parts.push_back({ Group::Other, lbl, v, 0.f, 0.f });
                    if (!IsNegligibleKey(key)) s.unvalued.push_back(lbl);
                    continue;
                }
                add(gl.g[j], lbl, v, RefFor(catalog, item.itemClass, key, gl.g[j]));
            }
        }
    }

    // The weapon's damage per second, measured against a well-rolled weapon of its class.
    if (dpsWeapon) {
        const float phys = ((bi->physMin + bi->physMax) * 0.5f + (wl.addPhys[0] + wl.addPhys[1]) * 0.5f) *
                           (1.f + wl.incPhys / 100.f);
        float ele = 0.f;
        for (int i = 0; i < 4; ++i)
            ele += (bi->eleMin[i] + bi->eleMax[i]) * 0.5f + (wl.addEle[i][0] + wl.addEle[i][1]) * 0.5f;
        s.aps = bi->aps * (1.f + wl.incSpeed / 100.f);
        s.crit = bi->crit * (1.f + wl.incCrit / 100.f);
        const float critMult = 1.f + (std::min)(s.crit, 100.f) / 100.f * (1.f + wl.critBonus / 100.f);
        s.physDps = phys * s.aps * critMult;
        s.eleDps = ele * s.aps * critMult;
        s.dps = s.physDps + s.eleDps;
        s.hasDps = true;
        const float ref = catalog.MaxBaseDps(item.itemClass) * kEndgameDpsFactor;
        if (ref > 1.f) {
            const float frac = std::clamp(s.dps / ref, 0.f, 2.f);
            const float pts = w[static_cast<int>(Group::WeaponLocal)] * frac * kPointsPerWeight * kWeaponDpsFactor;
            s.fractionByGroup[static_cast<int>(Group::WeaponLocal)] += frac;
            s.total += pts;
            char label[64];
            snprintf(label, sizeof(label), "DPS %.1f", s.dps);
            s.parts.push_back({ Group::WeaponLocal, label, s.dps, frac, pts });
        }
    }

    // The item's own defence total (armour pieces and shields).
    if (item.base.Valid) {
        DefenceRef ref = DefenceRefFor(item.cls.slot, item.itemClass == "Foci");
        // With poe2db's bases: a well-rolled piece of this very class.
        if (float a = catalog.MaxBaseArmour(item.itemClass); a > 0.f) ref.armour = a * kEndgameDefFactor;
        if (float e = catalog.MaxBaseEvasion(item.itemClass); e > 0.f) ref.evasion = e * kEndgameDefFactor;
        if (float x = catalog.MaxBaseEs(item.itemClass); x > 0.f) ref.es = x * kEndgameDefFactor;
        s.armour = (item.base.Armour + flatA) * (1.f + incA / 100.f);
        s.evasion = (item.base.Evasion + flatE) * (1.f + incE / 100.f);
        s.energyShield = static_cast<float>(item.base.EnergyShield);
        auto addDef = [&](Group g, const char* label, float v, float r) {
            if (v <= 0.f || r <= 1.f) return;
            float frac = std::clamp(v / r, 0.f, 2.f);
            float pts = w[static_cast<int>(g)] * frac * kPointsPerWeight * kDefenceFactor;
            s.fractionByGroup[static_cast<int>(g)] += frac;
            s.total += pts;
            s.parts.push_back({ g, label, v, frac, pts });
        };
        addDef(Group::Armour, "Armour", s.armour, ref.armour);
        addDef(Group::Evasion, "Evasion", s.evasion, ref.evasion);
        addDef(Group::EnergyShield, "Energy Shield", s.energyShield, ref.es);
    }

    std::sort(s.parts.begin(), s.parts.end(),
              [](const Contribution& a, const Contribution& b) { return std::fabs(a.points) > std::fabs(b.points); });
    return s;
}

}  // namespace bu
