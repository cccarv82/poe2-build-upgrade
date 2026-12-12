#pragma once
// ============================================================================
// BuildProfile.h — reads the character and derives the automatic weights.
//
// Signals, all read live from the game:
//   * life vs energy shield of the character          -> life / ES weights
//   * the armour / evasion / ES of the equipped pieces -> armour / evasion
//   * the equipped weapon's class                      -> spell / attack /
//     minion / ranged archetype
//   * the skills on the skill bar (poe2db gem tags,    -> damage elements,
//     else name keywords)                              spell / attack / minions
//   * what the equipped gear already invests in        -> boosts the groups
//     the build has stacked (crit, a spell element, minions, ...)
// ============================================================================

#include "ItemScorer.h"
#include "StatGroups.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <initializer_list>
#include <string_view>
#include <string>
#include <vector>

namespace bu {

enum Element { kFire, kCold, kLightning, kChaos, kPhysical, kElementCount };

struct SkillTag {
    std::string name;          // the skill's internal name
    std::string gemName;       // poe2db gem name, "" when guessed from the name
    std::vector<std::string> tagNames;
    int element = -1;          // first Element, or -1
    uint32_t elementMask = 0;  // 1 << Element for every element tag
    bool known = false;        // tags from poe2db (else keyword guess)
    bool spell = false, attack = false, minion = false, projectile = false, melee = false;
};

inline SkillTag TagFromGem(const std::string& rawName, const GemInfo& g) {
    SkillTag t;
    t.name = rawName;
    t.gemName = g.name;
    t.tagNames = g.tagNames;
    t.known = true;
    t.spell = (g.tags & kTagSpell) != 0;
    t.attack = (g.tags & kTagAttack) != 0;
    t.minion = (g.tags & kTagMinion) != 0;
    t.projectile = (g.tags & kTagProjectile) != 0;
    t.melee = (g.tags & kTagMelee) != 0;
    const uint32_t bits[kElementCount] = { kTagFire, kTagCold, kTagLightning, kTagChaos, kTagPhysical };
    for (int i = 0; i < kElementCount; ++i)
        if (g.tags & bits[i]) {
            t.elementMask |= 1u << i;
            if (t.element < 0) t.element = i;
        }
    return t;
}

struct ProfileInputs {
    int maxLife = 0;
    int maxEs = 0;
    bool hasMainHand = false;
    std::string mainHandClass;
    ClassInfo mainHand;
    bool hasOffHand = false;
    std::string offHandClass;
    ClassInfo offHand;
    std::vector<SkillTag> skills;               // see TagFromGem / TagSkill
    std::array<float, kGroupCount> invest{};    // summed best-roll fractions of the equipped gear
    float armourShare = 0.f, evasionShare = 0.f, esShare = 0.f;   // of the equipped defence totals
};

struct Profile {
    Weights weights{};
    float spell = 0.f, attack = 0.f, minion = 0.f, ranged = 0.f;
    std::array<float, kElementCount> element{};   // shares, sum 1 when anything is known
    float esRatio = 0.f;
    bool elementKnown = false;
    std::vector<SkillTag> skills;
    std::string weaponClass;
};

inline std::string Lower(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

// "IceNova", "ice_nova" and "Ice Nova" all give { "ice", "nova" }.
inline std::vector<std::string> Words(const std::string& s) {
    std::vector<std::string> out;
    std::string cur;
    for (size_t i = 0; i < s.size(); ++i) {
        const unsigned char c = static_cast<unsigned char>(s[i]);
        if (!std::isalnum(c)) {
            if (!cur.empty()) out.push_back(cur), cur.clear();
            continue;
        }
        if (std::isupper(c) && !cur.empty() && std::islower(static_cast<unsigned char>(s[i - 1])))
            out.push_back(cur), cur.clear();
        cur += static_cast<char>(std::tolower(c));
    }
    if (!cur.empty()) out.push_back(cur);
    return out;
}

inline SkillTag TagSkill(const std::string& rawName) {
    SkillTag t;
    t.name = rawName;
    const std::vector<std::string> words = Words(rawName);
    const std::string joined = Lower(rawName);
    // A keyword matches the start of a word; one with '_' matches inside the name.
    auto any = [&](std::initializer_list<const char*> keys) {
        for (const char* k : keys) {
            const std::string_view kv(k);
            if (kv.find('_') != std::string_view::npos) {
                if (joined.find(kv) != std::string::npos) return true;
                continue;
            }
            for (const std::string& w : words)
                if (w.compare(0, kv.size(), kv) == 0) return true;
        }
        return false;
    };
    if (any({ "fire", "flame", "ignit", "burn", "incinerat", "infern", "meteor", "volcan", "magma", "ember",
              "solar", "pyre", "combust", "scorch", "explosive" }))
        t.element = kFire;
    else if (any({ "ice", "frost", "cold", "freez", "chill", "glacial", "snow", "winter", "hail", "comet",
                   "cryo", "arctic", "frozen" }))
        t.element = kCold;
    else if (any({ "lightning", "spark", "shock", "storm", "thunder", "electr", "volt", "galvanic",
                   "tempest", "orb_of_storm", "conduct", "static", "charged" }))
        t.element = kLightning;
    else if (any({ "chaos", "contagion", "essence_drain", "blight", "wither", "despair", "hexblast", "soulrend",
                   "dark_effigy", "toxic", "poison", "vile", "decay", "plague" }))
        t.element = kChaos;
    else if (any({ "bone", "corpse", "blood", "physical", "sunder", "rupture", "earthquake", "boneshatter", "impale" }))
        t.element = kPhysical;
    if (t.element < 0)
        for (const std::string& w : words)
            if (w == "arc") t.element = kLightning;
    t.minion = any({ "minion", "skeleton", "zombie", "raise", "summon", "spectre", "companion", "reviv", "golem",
                     "army", "unearth", "spirit_wolf" });
    t.attack = any({ "shot", "arrow", "strike", "slam", "slash", "attack", "volley", "barrage", "cleave", "leap",
                     "melee", "rain_of", "snipe", "spear", "whirl", "hammer", "bolt", "grenade", "stampede" });
    if (t.element >= 0) t.elementMask = 1u << t.element;
    return t;
}

inline Profile BuildAutoProfile(const ProfileInputs& in) {
    Profile p;
    auto inv = [&](Group g) { return in.invest[static_cast<int>(g)]; };

    // --- Defences ----------------------------------------------------------
    const int pool = in.maxLife + in.maxEs;
    p.esRatio = pool > 0 ? static_cast<float>(in.maxEs) / pool : 0.f;

    // --- Archetype ---------------------------------------------------------
    p.weaponClass = in.hasMainHand ? in.mainHandClass : std::string();
    if (in.hasMainHand) {
        if (in.mainHand.spellWeapon) p.spell = 1.f;
        else p.attack = 1.f;
        if (in.mainHand.rangedWeapon) p.ranged = 1.f;
        if (in.mainHand.minionWeapon) p.minion = 0.5f;
    } else if (in.hasOffHand && in.offHand.spellWeapon) {
        p.spell = 1.f;
    }

    std::array<float, kElementCount> elem{};
    int minionSkills = 0, attackSkills = 0, spellSkills = 0, projAttacks = 0, meleeAttacks = 0;
    for (const SkillTag& t : in.skills) {
        int n = 0;
        for (int i = 0; i < kElementCount; ++i) n += (t.elementMask >> i) & 1;
        for (int i = 0; i < kElementCount; ++i)
            if (t.elementMask & (1u << i)) elem[i] += 2.f / n;
        if (t.minion) ++minionSkills;
        if (t.attack) ++attackSkills;
        if (t.spell) ++spellSkills;
        if (t.attack && t.projectile) ++projAttacks;
        if (t.attack && t.melee) ++meleeAttacks;
        if (t.known || t.element >= 0 || t.minion || t.attack) p.skills.push_back(t);
    }
    if (minionSkills >= 2) p.minion = 1.f;
    else if (minionSkills == 1) p.minion = (std::max)(p.minion, 0.25f);   // one utility minion gem is not a minion build
    // Real gem tags beat the weapon guess: a staff-wielding attacker, a spear caster...
    if (spellSkills + attackSkills >= 2) {
        const float share = static_cast<float>(spellSkills) / (spellSkills + attackSkills);
        if (share >= 0.75f) { p.spell = 1.f; p.attack = 0.f; }
        else if (share <= 0.25f) { p.attack = 1.f; p.spell = 0.f; }
        else { p.spell = share; p.attack = 1.f - share; }
    }
    if (p.attack > 0.f && projAttacks + meleeAttacks > 0)
        p.ranged = static_cast<float>(projAttacks) / (projAttacks + meleeAttacks);

    // Gear investment decides when the weapon does not.
    const float spellInv = inv(Group::SpellDamage) + inv(Group::SpellLevels) + inv(Group::CastSpeed) +
                           inv(Group::FireSpellLevels) + inv(Group::ColdSpellLevels) +
                           inv(Group::LightningSpellLevels) + inv(Group::ChaosSpellLevels) +
                           inv(Group::PhysicalSpellLevels);
    const float attackInv = inv(Group::AttackDamage) + inv(Group::AttackSpeed) + inv(Group::FlatAttackDamage) +
                            inv(Group::WeaponLocal) + inv(Group::ProjectileLevels) + inv(Group::MeleeLevels);
    const float minionInv = inv(Group::Minion) + inv(Group::MinionLevels);
    if (!in.hasMainHand && spellSkills + attackSkills < 2) {
        if (spellInv > attackInv * 1.5f) p.spell = 1.f;
        else if (attackInv > spellInv * 1.5f || attackSkills >= 2) p.attack = 1.f;
        else { p.spell = 0.5f; p.attack = 0.5f; }
    }
    if (minionInv >= 1.5f) p.minion = 1.f;

    elem[kFire] += inv(Group::FireDamage) + 1.5f * inv(Group::FireSpellLevels);
    elem[kCold] += inv(Group::ColdDamage) + 1.5f * inv(Group::ColdSpellLevels);
    elem[kLightning] += inv(Group::LightningDamage) + 1.5f * inv(Group::LightningSpellLevels);
    elem[kChaos] += inv(Group::ChaosDamage) + 1.5f * inv(Group::ChaosSpellLevels);
    elem[kPhysical] += inv(Group::PhysicalDamage) + 1.5f * inv(Group::PhysicalSpellLevels);
    float elemSum = 0.f;
    for (float e : elem) elemSum += e;
    if (elemSum > 0.01f) {
        p.elementKnown = true;
        for (int i = 0; i < kElementCount; ++i) p.element[i] = elem[i] / elemSum;
    }

    // --- Weights -----------------------------------------------------------
    Weights& w = p.weights;
    auto set = [&](Group g, float v) { w[static_cast<int>(g)] = std::clamp(v, 0.f, 10.f); };
    const float dmg = std::clamp(p.spell + p.attack, 0.f, 1.f);
    const float casterOwn = p.spell * (1.f - 0.6f * p.minion);   // a minion caster cares less for its own spells

    set(Group::Life, 1.f + 9.f * (1.f - p.esRatio));
    set(Group::EnergyShield, (std::max)(1.f + 9.f * p.esRatio, 1.f + 6.f * in.esShare));
    set(Group::Armour, 1.f + 6.f * in.armourShare);
    set(Group::Evasion, 1.f + 6.f * in.evasionShare);
    set(Group::Mana, 2.f + 2.f * p.spell);
    set(Group::LifeRecovery, 2.f);
    set(Group::ManaRecovery, 1.5f + 2.f * p.spell);
    set(Group::FireRes, 7.f);
    set(Group::ColdRes, 7.f);
    set(Group::LightningRes, 7.f);
    set(Group::ChaosRes, 4.f);
    set(Group::MaxRes, 6.f);
    set(Group::Strength, 2.f);
    set(Group::Dexterity, 2.f);
    set(Group::Intelligence, 2.f);
    set(Group::MovementSpeed, 8.f);
    set(Group::Spirit, 3.f + 4.f * p.minion);
    set(Group::Block, (in.hasOffHand && !in.offHand.spellWeapon && !in.offHand.rangedWeapon) ? 3.f : 1.f);
    set(Group::Avoidance, 1.5f);

    set(Group::SpellDamage, 7.f * casterOwn);
    set(Group::AttackDamage, 6.f * p.attack);
    const Group elemDmg[kElementCount] = { Group::FireDamage, Group::ColdDamage, Group::LightningDamage,
                                           Group::ChaosDamage, Group::PhysicalDamage };
    const Group elemLvl[kElementCount] = { Group::FireSpellLevels, Group::ColdSpellLevels, Group::LightningSpellLevels,
                                           Group::ChaosSpellLevels, Group::PhysicalSpellLevels };
    for (int i = 0; i < kElementCount; ++i) {
        set(elemDmg[i], p.elementKnown ? dmg * (1.f + 7.f * p.element[i]) : 2.5f * dmg);
        set(elemLvl[i], p.elementKnown ? 9.f * casterOwn * p.element[i] : 2.f * casterOwn);
    }
    const float eleShare = p.elementKnown ? p.element[kFire] + p.element[kCold] + p.element[kLightning] : 0.6f;
    set(Group::ElementalDamage, dmg * (2.f + 5.f * eleShare));
    set(Group::FlatAttackDamage, 5.f * p.attack);
    set(Group::WeaponLocal, 9.f * p.attack + 0.5f);
    set(Group::CastSpeed, 6.f * casterOwn);
    set(Group::AttackSpeed, 6.f * p.attack);
    set(Group::CritChance, 3.f * dmg);
    set(Group::CritMulti, 3.f * dmg);
    set(Group::SpellLevels, 9.f * casterOwn);
    set(Group::MinionLevels, 9.f * p.minion);
    set(Group::Minion, 7.f * p.minion);
    set(Group::ProjectileLevels, 8.f * p.attack * p.ranged);
    set(Group::MeleeLevels, 8.f * p.attack * (1.f - p.ranged));
    set(Group::OtherLevels, 1.f);
    set(Group::AreaDuration, 1.5f);
    set(Group::Ailments, 1.5f);
    set(Group::Accuracy, 3.f * p.attack);
    set(Group::FlaskCharm, 1.f);
    set(Group::Rarity, 1.f);
    set(Group::Other, 0.f);

    // What the gear already stacks is what the build scales with.
    for (int g = 0; g < kGroupCount; ++g) {
        const Category c = Groups()[g].category;
        if (c != Category::Damage && c != Category::Speed && c != Category::Levels) continue;
        if (w[g] <= 0.f && in.invest[g] < 1.f) continue;   // a stray roll does not make a build
        w[g] = std::clamp(w[g] + 3.f * std::clamp(in.invest[g] / 2.f, 0.f, 1.f), 0.f, 10.f);
    }
    return p;
}

}  // namespace bu
