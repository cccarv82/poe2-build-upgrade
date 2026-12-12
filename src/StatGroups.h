#pragma once
// ============================================================================
// StatGroups.h — the weighted stat groups, the rules that sort a Mods.dat stat
// key into them, and the equipment slots an item class goes to.
// ============================================================================

#include "plugin_sdk/PluginSDK.h"

#include <array>
#include <string>
#include <string_view>

namespace bu {

enum class Group : int {
    Life, EnergyShield, Armour, Evasion, Mana, LifeRecovery, ManaRecovery,
    FireRes, ColdRes, LightningRes, ChaosRes, MaxRes,
    Strength, Dexterity, Intelligence,
    MovementSpeed, Spirit, Block, Avoidance,
    SpellDamage, AttackDamage, FireDamage, ColdDamage, LightningDamage, ChaosDamage,
    PhysicalDamage, ElementalDamage, FlatAttackDamage, WeaponLocal,
    CastSpeed, AttackSpeed, CritChance, CritMulti,
    SpellLevels, FireSpellLevels, ColdSpellLevels, LightningSpellLevels, ChaosSpellLevels,
    PhysicalSpellLevels, MinionLevels, ProjectileLevels, MeleeLevels, OtherLevels,
    Minion, AreaDuration, Ailments, Accuracy, FlaskCharm, Rarity,
    Other,
    Count
};

constexpr int kGroupCount = static_cast<int>(Group::Count);

enum class Category : int { Defence, Resist, Attribute, Utility, Damage, Speed, Levels, Ignored };

struct GroupInfo {
    const char* id;        // settings key, never translated
    const char* nameKey;   // lang key
    Category category;
    float defaultRef;      // a top roll, for keys the mod catalog does not list
};

namespace I18n = PluginSDK::I18n;

inline const std::array<GroupInfo, kGroupCount>& Groups() {
    static const std::array<GroupInfo, kGroupCount> k = { {
        { "life",            I18n::Key("grp_life"),              Category::Defence,   150.f },
        { "energy_shield",   I18n::Key("grp_energy_shield"),     Category::Defence,   80.f },
        { "armour",          I18n::Key("grp_armour"),            Category::Defence,   300.f },
        { "evasion",         I18n::Key("grp_evasion"),           Category::Defence,   300.f },
        { "mana",            I18n::Key("grp_mana"),              Category::Defence,   150.f },
        { "life_recovery",   I18n::Key("grp_life_recovery"),     Category::Defence,   25.f },
        { "mana_recovery",   I18n::Key("grp_mana_recovery"),     Category::Defence,   50.f },
        { "fire_res",        I18n::Key("grp_fire_res"),          Category::Resist,    45.f },
        { "cold_res",        I18n::Key("grp_cold_res"),          Category::Resist,    45.f },
        { "lightning_res",   I18n::Key("grp_lightning_res"),     Category::Resist,    45.f },
        { "chaos_res",       I18n::Key("grp_chaos_res"),         Category::Resist,    27.f },
        { "max_res",         I18n::Key("grp_max_res"),           Category::Resist,    3.f },
        { "strength",        I18n::Key("grp_strength"),          Category::Attribute, 33.f },
        { "dexterity",       I18n::Key("grp_dexterity"),         Category::Attribute, 33.f },
        { "intelligence",    I18n::Key("grp_intelligence"),      Category::Attribute, 33.f },
        { "movement_speed",  I18n::Key("grp_movement_speed"),    Category::Utility,   30.f },
        { "spirit",          I18n::Key("grp_spirit"),            Category::Utility,   50.f },
        { "block",           I18n::Key("grp_block"),             Category::Defence,   10.f },
        { "avoidance",       I18n::Key("grp_avoidance"),         Category::Defence,   40.f },
        { "spell_damage",    I18n::Key("grp_spell_damage"),      Category::Damage,    80.f },
        { "attack_damage",   I18n::Key("grp_attack_damage"),     Category::Damage,    40.f },
        { "fire_damage",     I18n::Key("grp_fire_damage"),       Category::Damage,    40.f },
        { "cold_damage",     I18n::Key("grp_cold_damage"),       Category::Damage,    40.f },
        { "lightning_damage",I18n::Key("grp_lightning_damage"),  Category::Damage,    40.f },
        { "chaos_damage",    I18n::Key("grp_chaos_damage"),      Category::Damage,    40.f },
        { "physical_damage", I18n::Key("grp_physical_damage"),   Category::Damage,    40.f },
        { "elemental_damage",I18n::Key("grp_elemental_damage"),  Category::Damage,    40.f },
        { "flat_attack",     I18n::Key("grp_flat_attack"),       Category::Damage,    20.f },
        { "weapon_local",    I18n::Key("grp_weapon_local"),      Category::Damage,    100.f },
        { "cast_speed",      I18n::Key("grp_cast_speed"),        Category::Speed,     30.f },
        { "attack_speed",    I18n::Key("grp_attack_speed"),      Category::Speed,     15.f },
        { "crit_chance",     I18n::Key("grp_crit_chance"),       Category::Speed,     50.f },
        { "crit_multi",      I18n::Key("grp_crit_multi"),        Category::Speed,     35.f },
        { "spell_levels",    I18n::Key("grp_spell_levels"),      Category::Levels,    3.f },
        { "fire_spell_lvl",  I18n::Key("grp_fire_spell_levels"), Category::Levels,    3.f },
        { "cold_spell_lvl",  I18n::Key("grp_cold_spell_levels"), Category::Levels,    3.f },
        { "light_spell_lvl", I18n::Key("grp_lightning_spell_levels"), Category::Levels, 3.f },
        { "chaos_spell_lvl", I18n::Key("grp_chaos_spell_levels"), Category::Levels,   3.f },
        { "phys_spell_lvl",  I18n::Key("grp_physical_spell_levels"), Category::Levels, 3.f },
        { "minion_levels",   I18n::Key("grp_minion_levels"),     Category::Levels,    3.f },
        { "projectile_lvl",  I18n::Key("grp_projectile_levels"), Category::Levels,    3.f },
        { "melee_levels",    I18n::Key("grp_melee_levels"),      Category::Levels,    3.f },
        { "other_levels",    I18n::Key("grp_other_levels"),      Category::Levels,    3.f },
        { "minion",          I18n::Key("grp_minion"),            Category::Damage,    40.f },
        { "area_duration",   I18n::Key("grp_area_duration"),     Category::Utility,   25.f },
        { "ailments",        I18n::Key("grp_ailments"),          Category::Damage,    40.f },
        { "accuracy",        I18n::Key("grp_accuracy"),          Category::Speed,     300.f },
        { "flask_charm",     I18n::Key("grp_flask_charm"),       Category::Utility,   30.f },
        { "rarity",          I18n::Key("grp_rarity"),            Category::Utility,   25.f },
        { "other",           I18n::Key("grp_other"),             Category::Ignored,   1.f },
    } };
    return k;
}

inline const GroupInfo& Info(Group g) { return Groups()[static_cast<int>(g)]; }

inline bool Has(std::string_view s, std::string_view part) { return s.find(part) != std::string_view::npos; }
inline bool Starts(std::string_view s, std::string_view p) { return s.substr(0, p.size()) == p; }

// Up to three groups a stat key counts for ("all resistances" counts for three).
struct GroupList {
    Group g[3] = { Group::Other, Group::Other, Group::Other };
    int n = 0;
    void Add(Group x) { if (n < 3) g[n++] = x; }
};

// Item-local defence keys: folded into the item's own armour / evasion / energy
// shield total (see ItemScorer) instead of being weighted one by one.
inline bool IsLocalDefenceKey(std::string_view k) {
    return k == "local_base_physical_damage_reduction_rating" || k == "local_base_evasion_rating" ||
           k == "local_energy_shield" || k == "local_physical_damage_reduction_rating_+%" ||
           k == "local_evasion_rating_+%" || k == "local_energy_shield_+%" ||
           k == "local_armour_and_energy_shield_+%" || k == "local_armour_and_evasion_+%" ||
           k == "local_evasion_and_energy_shield_+%" || k == "local_armour_and_evasion_and_energy_shield_+%" ||
           k == "shield_armour_evasion_energy_shield_+%";
}

inline GroupList GroupsForKey(std::string_view k) {
    GroupList r;
    if (k.empty() || Starts(k, "map_") || Starts(k, "maps_") || Has(k, "_league_level") ||
        Has(k, "art_variation") || Starts(k, "dummy_") || Starts(k, "expedition_") ||
        Starts(k, "allies_in_presence") || Has(k, "local_jewel")) {
        r.Add(Group::Other);
        return r;
    }

    // --- Skill levels ------------------------------------------------------
    if (Has(k, "skill_gem_level")) {
        if (Starts(k, "fire_spell"))           r.Add(Group::FireSpellLevels);
        else if (Starts(k, "cold_spell"))      r.Add(Group::ColdSpellLevels);
        else if (Starts(k, "lightning_spell")) r.Add(Group::LightningSpellLevels);
        else if (Starts(k, "chaos_spell"))     r.Add(Group::ChaosSpellLevels);
        else if (Starts(k, "physical_spell"))  r.Add(Group::PhysicalSpellLevels);
        else if (Starts(k, "spell_"))          r.Add(Group::SpellLevels);
        else if (Starts(k, "minion_"))         r.Add(Group::MinionLevels);
        else if (Starts(k, "projectile_"))     r.Add(Group::ProjectileLevels);
        else if (Starts(k, "melee_"))          r.Add(Group::MeleeLevels);
        else                                   r.Add(Group::OtherLevels);
        return r;
    }

    // --- Resistances -------------------------------------------------------
    if (Has(k, "maximum") && Has(k, "resistance")) { r.Add(Group::MaxRes); return r; }
    if (Starts(k, "minion_")) { r.Add(Group::Minion); return r; }
    if (k == "base_resist_all_elements_%") {
        r.Add(Group::FireRes); r.Add(Group::ColdRes); r.Add(Group::LightningRes);
        return r;
    }
    if (k == "fire_and_chaos_damage_resistance_%")      { r.Add(Group::FireRes); r.Add(Group::ChaosRes); return r; }
    if (k == "cold_and_chaos_damage_resistance_%")      { r.Add(Group::ColdRes); r.Add(Group::ChaosRes); return r; }
    if (k == "lightning_and_chaos_damage_resistance_%") { r.Add(Group::LightningRes); r.Add(Group::ChaosRes); return r; }
    if (k == "base_fire_damage_resistance_%")      { r.Add(Group::FireRes); return r; }
    if (k == "base_cold_damage_resistance_%")      { r.Add(Group::ColdRes); return r; }
    if (k == "base_lightning_damage_resistance_%") { r.Add(Group::LightningRes); return r; }
    if (k == "base_chaos_damage_resistance_%")     { r.Add(Group::ChaosRes); return r; }

    // --- Attributes --------------------------------------------------------
    if (k == "additional_all_attributes") {
        r.Add(Group::Strength); r.Add(Group::Dexterity); r.Add(Group::Intelligence);
        return r;
    }
    if (k == "additional_strength")     { r.Add(Group::Strength); return r; }
    if (k == "additional_dexterity")    { r.Add(Group::Dexterity); return r; }
    if (k == "additional_intelligence") { r.Add(Group::Intelligence); return r; }

    // --- Weapon-local ------------------------------------------------------
    if (IsLocalDefenceKey(k)) { r.Add(Group::Other); return r; }   // handled by the defence total
    if (Starts(k, "local_")) {
        if (Has(k, "physical_damage_+%") || Has(k, "added_") || Has(k, "attack_speed") ||
            Has(k, "critical_strike") || Has(k, "accuracy") || Has(k, "elemental_damage_mod_effect")) {
            r.Add(Group::WeaponLocal);
            return r;
        }
        if (Has(k, "block_chance")) { r.Add(Group::Block); return r; }
        if (Has(k, "spirit"))       { r.Add(Group::Spirit); return r; }
        if (Has(k, "leech") || Has(k, "life_gain")) { r.Add(Group::LifeRecovery); return r; }
        r.Add(Group::Other);
        return r;
    }

    // --- Defences ----------------------------------------------------------
    if (k == "base_maximum_life" || k == "maximum_life_+%") { r.Add(Group::Life); return r; }
    if (k == "base_maximum_energy_shield" || k == "maximum_energy_shield_+%" ||
        Starts(k, "energy_shield_")) { r.Add(Group::EnergyShield); return r; }
    if (k == "base_physical_damage_reduction_rating" || k == "physical_damage_reduction_rating_+%" ||
        Starts(k, "armour_%") || k == "base_additional_physical_damage_reduction_%") {
        r.Add(Group::Armour);
        return r;
    }
    if (k == "base_evasion_rating" || k == "evasion_rating_+%" || Has(k, "deflection")) {
        r.Add(Group::Evasion);
        return r;
    }
    if (k == "base_maximum_mana" || k == "maximum_mana_+%") { r.Add(Group::Mana); return r; }
    if (Has(k, "life_regeneration") || Has(k, "life_leech") || Has(k, "life_gain") ||
        Has(k, "life_gained") || Has(k, "maximum_life_on_kill") || Has(k, "goes_to_life")) {
        r.Add(Group::LifeRecovery);
        return r;
    }
    if (Has(k, "mana_regeneration") || Has(k, "mana_leech") || Has(k, "mana_gained") ||
        Has(k, "mana_%_gained") || Has(k, "goes_to_mana") || Has(k, "removed_from_mana")) {
        r.Add(Group::ManaRecovery);
        return r;
    }
    if (k == "base_movement_velocity_+%") { r.Add(Group::MovementSpeed); return r; }
    if (Starts(k, "sprint_movement_speed")) { r.Add(Group::MovementSpeed); return r; }
    if (Has(k, "spirit")) { r.Add(Group::Spirit); return r; }
    if (Has(k, "block_chance")) { r.Add(Group::Block); return r; }
    if (Has(k, "stun_threshold") || Has(k, "ailment_threshold") || Has(k, "freeze_threshold") ||
        Starts(k, "base_self_") || Starts(k, "self_")) {
        r.Add(Group::Avoidance);
        return r;
    }

    // --- Levels already handled; skill / speed / crit ----------------------
    if (k == "base_cast_speed_+%" || k == "summon_totem_cast_speed_+%") { r.Add(Group::CastSpeed); return r; }
    if (k == "attack_speed_+%" || k == "reload_speed_+%") { r.Add(Group::AttackSpeed); return r; }
    if (Has(k, "critical_strike_chance")) { r.Add(Group::CritChance); return r; }
    if (Has(k, "critical_strike_multiplier")) { r.Add(Group::CritMulti); return r; }
    if (Has(k, "accuracy")) { r.Add(Group::Accuracy); return r; }

    // --- Damage ------------------------------------------------------------
    if (Starts(k, "attack_minimum_added_") || Starts(k, "attack_maximum_added_")) {
        r.Add(Group::FlatAttackDamage);
        return r;
    }
    if (k == "spell_damage_+%" || Has(k, "mod_all_spell_damage") || Starts(k, "triggered_spell")) {
        r.Add(Group::SpellDamage);
        return r;
    }
    if (Has(k, "fire_damage_+%") || Has(k, "to_gain_as_fire") || Has(k, "enemy_fire_resistance") ||
        Has(k, "ignite")) {
        r.Add(Has(k, "ignite") ? Group::Ailments : Group::FireDamage);
        return r;
    }
    if (Has(k, "cold_damage_+%") || Has(k, "to_gain_as_cold") || Has(k, "enemy_cold_resistance")) {
        r.Add(Group::ColdDamage);
        return r;
    }
    if (Has(k, "lightning_damage_+%") || Has(k, "to_gain_as_lightning") || Has(k, "enemy_lightning_resistance")) {
        r.Add(Group::LightningDamage);
        return r;
    }
    if (k == "chaos_damage_+%" || Has(k, "withered") || Has(k, "decay")) { r.Add(Group::ChaosDamage); return r; }
    if (k == "physical_damage_+%" || Has(k, "impale")) { r.Add(Group::PhysicalDamage); return r; }
    if (k == "elemental_damage_+%" || Has(k, "exposure")) { r.Add(Group::ElementalDamage); return r; }
    if (Starts(k, "attack_damage") || Starts(k, "melee_damage") || Starts(k, "projectile_damage") ||
        Has(k, "_damage_with_bow") || Has(k, "with_attack_skills") || Starts(k, "empowered_attack") ||
        Starts(k, "bow_damage") || Starts(k, "crossbow_damage") || Starts(k, "dagger_damage") ||
        Starts(k, "mace_damage") || Starts(k, "sword_damage") || Starts(k, "spear_damage") ||
        Starts(k, "quarterstaff_damage") || Has(k, "number_of_crossbow_bolts") || Has(k, "with_bow_skills") ||
        Starts(k, "trap_damage") || Starts(k, "warcry_damage") ||
        Has(k, "additional_projectile") || Starts(k, "base_projectile_speed") ||
        Has(k, "chance_to_pierce") || Has(k, "chance_to_fork")) {
        r.Add(Group::AttackDamage);
        return r;
    }
    if (Starts(k, "companion_") || Has(k, "offering_") || Starts(k, "totem_") || Has(k, "shade_")) {
        r.Add(Group::Minion);
        return r;
    }
    if (Has(k, "ailment") || Has(k, "bleed") || Has(k, "poison") || Has(k, "shock") || Has(k, "chill") ||
        Has(k, "freeze") || Has(k, "_curse") || Starts(k, "curse_")) {
        r.Add(Group::Ailments);
        return r;
    }
    if (Has(k, "area_of_effect") || Has(k, "duration") || Has(k, "cooldown")) { r.Add(Group::AreaDuration); return r; }
    if (Starts(k, "flask_") || Starts(k, "charm_") || Has(k, "_flask_") || Has(k, "for_any_flask")) {
        r.Add(Group::FlaskCharm);
        return r;
    }
    if (Has(k, "item_found_rarity")) { r.Add(Group::Rarity); return r; }
    r.Add(Group::Other);
    return r;
}

// ---------------------------------------------------------------------------
// Equipment slots
// ---------------------------------------------------------------------------

enum class Slot : int { None, MainHand, OffHand, Helm, Body, Gloves, Boots, Belt, Amulet, Ring, Count };
constexpr int kSlotCount = static_cast<int>(Slot::Count);

inline const char* SlotNameKey(Slot s) {
    switch (s) {
        case Slot::MainHand: return I18n::Key("slot_main_hand");
        case Slot::OffHand:  return I18n::Key("slot_off_hand");
        case Slot::Helm:     return I18n::Key("slot_helm");
        case Slot::Body:     return I18n::Key("slot_body");
        case Slot::Gloves:   return I18n::Key("slot_gloves");
        case Slot::Boots:    return I18n::Key("slot_boots");
        case Slot::Belt:     return I18n::Key("slot_belt");
        case Slot::Amulet:   return I18n::Key("slot_amulet");
        case Slot::Ring:     return I18n::Key("slot_ring");
        default:             return I18n::Key("slot_none");
    }
}

struct ClassInfo {
    Slot slot = Slot::None;
    bool twoHanded = false;
    bool spellWeapon = false;   // wand, staff, sceptre, focus
    bool rangedWeapon = false;  // bow, crossbow, quiver
    bool minionWeapon = false;  // sceptre
};

// itemClass as the host's mod catalog spells it ("Body Armours", "Rings", ...).
inline ClassInfo ClassFor(std::string_view c) {
    ClassInfo i;
    if (c == "Body Armours") i.slot = Slot::Body;
    else if (c == "Helmets") i.slot = Slot::Helm;
    else if (c == "Gloves") i.slot = Slot::Gloves;
    else if (c == "Boots") i.slot = Slot::Boots;
    else if (c == "Belts") i.slot = Slot::Belt;
    else if (c == "Amulets") i.slot = Slot::Amulet;
    else if (c == "Rings") i.slot = Slot::Ring;
    else if (c == "Shields" || c == "Bucklers" || c == "Targes" || c == "Crest Shields" || c == "Tower Shields") i.slot = Slot::OffHand;
    else if (c == "Foci") { i.slot = Slot::OffHand; i.spellWeapon = true; }
    else if (c == "Quivers") { i.slot = Slot::OffHand; i.rangedWeapon = true; }
    else if (c == "Wands") { i.slot = Slot::MainHand; i.spellWeapon = true; }
    else if (c == "Sceptres") { i.slot = Slot::MainHand; i.spellWeapon = true; i.minionWeapon = true; }
    else if (c == "Staves") { i.slot = Slot::MainHand; i.spellWeapon = true; i.twoHanded = true; }
    else if (c == "Bows" || c == "Crossbows") { i.slot = Slot::MainHand; i.rangedWeapon = true; i.twoHanded = true; }
    else if (c == "Two Hand Axes" || c == "Two Hand Maces" || c == "Two Hand Swords" || c == "Quarterstaves" ||
             c == "Talismans") { i.slot = Slot::MainHand; i.twoHanded = true; }
    else if (c == "One Hand Axes" || c == "One Hand Maces" || c == "One Hand Swords" || c == "Daggers" ||
             c == "Claws" || c == "Spears" || c == "Flails" || c == "Traps") i.slot = Slot::MainHand;
    return i;
}

// Fallback when an item path is missing from base_index: its metadata folder.
inline std::string ClassFromPath(std::string_view p) {
    struct R { const char* part; const char* cls; };
    static const R rules[] = {
        { "/BodyArmours/", "Body Armours" }, { "/Helmets/", "Helmets" }, { "/Gloves/", "Gloves" },
        { "/Boots/", "Boots" }, { "/Belts/", "Belts" }, { "/Amulets/", "Amulets" }, { "/Rings/", "Rings" },
        { "/Shields/", "Shields" }, { "/Bucklers/", "Bucklers" }, { "/Foci/", "Foci" }, { "/Focus", "Foci" },
        { "/Quivers/", "Quivers" }, { "/Wands/", "Wands" }, { "/Sceptres/", "Sceptres" }, { "/Staves/", "Staves" },
        { "/Staffs/", "Staves" }, { "/Bows/", "Bows" }, { "/Crossbows/", "Crossbows" },
        { "/Quarterstaves/", "Quarterstaves" }, { "/Spears/", "Spears" }, { "/Flails/", "Flails" },
        { "/Daggers/", "Daggers" }, { "/Claws/", "Claws" }, { "/Talismans/", "Talismans" },
        { "/TwoHandAxes/", "Two Hand Axes" }, { "/TwoHandMaces/", "Two Hand Maces" },
        { "/TwoHandSwords/", "Two Hand Swords" }, { "/OneHandAxes/", "One Hand Axes" },
        { "/OneHandMaces/", "One Hand Maces" }, { "/OneHandSwords/", "One Hand Swords" },
    };
    for (const R& r : rules)
        if (p.find(r.part) != std::string_view::npos) return r.cls;
    return {};
}

// The armour / evasion / energy-shield total of a top base of each slot: the
// item's own defence is divided by it, then weighted like one more mod.
struct DefenceRef { float armour, evasion, es; };
inline DefenceRef DefenceRefFor(Slot s, bool focus) {
    switch (s) {
        case Slot::Body:    return { 1200.f, 1100.f, 400.f };
        case Slot::Helm:    return { 500.f, 450.f, 180.f };
        case Slot::Gloves:  return { 350.f, 320.f, 120.f };
        case Slot::Boots:   return { 350.f, 320.f, 120.f };
        case Slot::OffHand: return focus ? DefenceRef{ 1.f, 1.f, 150.f } : DefenceRef{ 700.f, 650.f, 150.f };
        default:            return { 0.f, 0.f, 0.f };
    }
}

}  // namespace bu
