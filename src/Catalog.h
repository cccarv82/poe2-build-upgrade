#pragma once
// ============================================================================
// Catalog.h — the host's per-class mod catalog (Resources/mod_categories):
//   * item path -> item class (base_index.min.json)
//   * Mods.dat id -> its stat keys (to split a hybrid mod's values)
//   * (class, stat key) -> the best roll of that stat (tier 1 maximum), the
//     yardstick every mod is measured against.
// Loaded once on a worker thread; read-only after Ready().
// ============================================================================

#include "MiniJson.h"
#include "StatGroups.h"

#include <atomic>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

namespace bu {

// One base type from poe2db.tw (data/poe2db.json).
struct BaseInfo {
    std::string itemClass;
    float physMin = 0, physMax = 0;
    float eleMin[4] = { 0, 0, 0, 0 }, eleMax[4] = { 0, 0, 0, 0 };   // fire, cold, lightning, chaos
    float crit = 0, aps = 0;
    float armour = 0, evasion = 0, energyShield = 0;
    bool IsAttackWeapon() const { return aps > 0.f; }
    float BaseDps() const {
        float avg = (physMin + physMax) * 0.5f;
        for (int i = 0; i < 4; ++i) avg += (eleMin[i] + eleMax[i]) * 0.5f;
        return avg * aps * (1.f + crit / 100.f);
    }
};

// Skill tags from poe2db's gem list.
enum SkillTagBits : uint32_t {
    kTagSpell = 1u << 0, kTagAttack = 1u << 1, kTagMinion = 1u << 2, kTagProjectile = 1u << 3,
    kTagMelee = 1u << 4, kTagFire = 1u << 5, kTagCold = 1u << 6, kTagLightning = 1u << 7,
    kTagChaos = 1u << 8, kTagPhysical = 1u << 9, kTagTotem = 1u << 10, kTagTrap = 1u << 11,
};

struct GemInfo {
    std::string name;
    uint32_t tags = 0;
    std::vector<std::string> tagNames;
};

inline std::string NormalizeId(const std::string& s) {
    std::string out;
    for (char c : s) {
        if (c >= 'A' && c <= 'Z') out += static_cast<char>(c + 32);
        else if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) out += c;
    }
    return out;
}

class Catalog {
public:
    ~Catalog() { Join(); }

    void StartLoad(const std::filesystem::path& modCategoriesDir, const std::filesystem::path& poe2dbFile = {}) {
        if (m_started.exchange(true)) return;
        m_thread = std::thread([this, modCategoriesDir, poe2dbFile] {
            Load(modCategoriesDir);
            if (!poe2dbFile.empty()) LoadPoe2Db(poe2dbFile);
            m_dbReady.store(true, std::memory_order_release);
        });
    }

    // --- poe2db data (bases, uniques, skill tags) -------------------------
    bool DbReady() const { return m_dbReady.load(std::memory_order_acquire); }
    int DbBaseCount() const { return static_cast<int>(m_bases.size()); }
    int DbGemCount() const { return static_cast<int>(m_gems.size()); }
    int DbUniqueCount() const { return static_cast<int>(m_uniques.size()); }
    const std::string& DbGenerated() const { return m_dbGenerated; }

    // A base by its English base type name or a unique's English name.
    const BaseInfo* FindBase(const std::string& name) const {
        if (!DbReady() || name.empty()) return nullptr;
        auto it = m_bases.find(name);
        if (it != m_bases.end()) return &it->second;
        auto u = m_uniques.find(name);
        if (u != m_uniques.end()) {
            auto b = m_bases.find(u->second);
            if (b != m_bases.end()) return &b->second;
        }
        return nullptr;
    }

    // The gem behind a skill's internal name ("SparkPlayer", "spark", "Spark").
    const GemInfo* FindGem(const std::string& skillName) const {
        if (!DbReady()) return nullptr;
        std::string k = NormalizeId(skillName);
        auto it = m_skillToGem.find(k);
        if (it == m_skillToGem.end() && k.size() > 6 && k.compare(k.size() - 6, 6, "player") == 0)
            it = m_skillToGem.find(k.substr(0, k.size() - 6));
        if (it == m_skillToGem.end()) return nullptr;
        auto g = m_gems.find(it->second);
        return g == m_gems.end() ? nullptr : &g->second;
    }

    // Highest base values of an item class: the yardsticks for defences and weapon DPS.
    float MaxBaseDps(const std::string& cls) const { return Lookup(m_maxDps, cls); }
    float MaxBaseArmour(const std::string& cls) const { return Lookup(m_maxAr, cls); }
    float MaxBaseEvasion(const std::string& cls) const { return Lookup(m_maxEv, cls); }
    float MaxBaseEs(const std::string& cls) const { return Lookup(m_maxEs, cls); }
    void Join() {
        if (m_thread.joinable()) m_thread.join();
    }

    bool Ready() const { return m_ready.load(std::memory_order_acquire); }
    bool Failed() const { return m_failed.load(std::memory_order_acquire); }
    const std::string& Error() const { return m_error; }
    int FileCount() const { return m_files; }
    int ModCount() const { return static_cast<int>(m_modKeys.size()); }
    int BaseCount() const { return static_cast<int>(m_pathClass.size()); }

    // Item class for a metadata path, "" when unknown.
    std::string ClassOf(const std::string& path) const {
        if (Ready()) {
            auto it = m_pathClass.find(path);
            if (it != m_pathClass.end()) return it->second;
        }
        return ClassFromPath(path);
    }

    const std::vector<std::string>* StatKeysOf(const std::string& modId) const {
        if (!Ready() || modId.empty()) return nullptr;
        auto it = m_modKeys.find(modId);
        return it == m_modKeys.end() ? nullptr : &it->second;
    }

    // The best roll of `key` on `itemClass`, else on any class, else 0.
    float BestRoll(const std::string& itemClass, const std::string& key) const {
        if (!Ready()) return 0.f;
        auto it = m_classMax.find(itemClass + '|' + key);
        if (it != m_classMax.end()) return it->second;
        auto g = m_globalMax.find(key);
        return g == m_globalMax.end() ? 0.f : g->second;
    }

private:
    std::atomic<bool> m_started{ false };
    std::atomic<bool> m_ready{ false };
    std::atomic<bool> m_failed{ false };
    std::thread m_thread;
    std::string m_error;
    int m_files = 0;

    std::unordered_map<std::string, std::string> m_pathClass;
    std::unordered_map<std::string, std::vector<std::string>> m_modKeys;
    std::unordered_map<std::string, float> m_classMax;
    std::unordered_map<std::string, float> m_globalMax;

    std::atomic<bool> m_dbReady{ false };
    std::string m_dbGenerated;
    std::unordered_map<std::string, BaseInfo> m_bases;
    std::unordered_map<std::string, std::string> m_uniques;
    std::unordered_map<std::string, GemInfo> m_gems;
    std::unordered_map<std::string, std::string> m_skillToGem;
    std::unordered_map<std::string, float> m_maxDps, m_maxAr, m_maxEv, m_maxEs;

    static float Lookup(const std::unordered_map<std::string, float>& m, const std::string& k) {
        auto it = m.find(k);
        return it == m.end() ? 0.f : it->second;
    }

    void LoadPoe2Db(const std::filesystem::path& file) {
        try {
            std::string text;
            if (!ReadFile(file, text)) return;
            json::Value root;
            if (!json::Parse(text, root) || !root.IsObject()) return;
            m_dbGenerated = root.StrOr("generated", "");

            if (const json::Value* gems = root.Find("gems"); gems && gems->IsObject()) {
                for (const auto& kv : gems->obj) {
                    GemInfo g;
                    g.name = kv.first;
                    if (!kv.second.IsArray()) continue;
                    for (const json::Value& t : kv.second.arr) {
                        if (!t.IsString()) continue;
                        g.tagNames.push_back(t.str);
                        const std::string& s = t.str;
                        if (s == "Spell") g.tags |= kTagSpell;
                        else if (s == "Attack") g.tags |= kTagAttack;
                        else if (s == "Minion" || s == "Companion") g.tags |= kTagMinion;
                        else if (s == "Projectile") g.tags |= kTagProjectile;
                        else if (s == "Melee") g.tags |= kTagMelee;
                        else if (s == "Fire") g.tags |= kTagFire;
                        else if (s == "Cold") g.tags |= kTagCold;
                        else if (s == "Lightning") g.tags |= kTagLightning;
                        else if (s == "Chaos") g.tags |= kTagChaos;
                        else if (s == "Physical") g.tags |= kTagPhysical;
                        else if (s == "Totem") g.tags |= kTagTotem;
                        else if (s == "Trap") g.tags |= kTagTrap;
                    }
                    m_gems[g.name] = std::move(g);
                }
            }
            if (const json::Value* sk = root.Find("skills"); sk && sk->IsObject())
                for (const auto& kv : sk->obj)
                    if (kv.second.IsString()) m_skillToGem[kv.first] = kv.second.str;
            if (const json::Value* un = root.Find("uniques"); un && un->IsObject())
                for (const auto& kv : un->obj)
                    if (kv.second.IsString()) m_uniques[kv.first] = kv.second.str;
            if (const json::Value* bs = root.Find("bases"); bs && bs->IsObject()) {
                static const char* kEle[4] = { "fire", "cold", "lightning", "chaos" };
                for (const auto& kv : bs->obj) {
                    const json::Value& v = kv.second;
                    BaseInfo b;
                    b.itemClass = v.StrOr("class", "");
                    b.physMin = static_cast<float>(v.NumOr("pmin", 0));
                    b.physMax = static_cast<float>(v.NumOr("pmax", 0));
                    for (int i = 0; i < 4; ++i)
                        if (const json::Value* e = v.Find(kEle[i]); e && e->IsArray() && e->arr.size() == 2) {
                            b.eleMin[i] = static_cast<float>(e->arr[0].num);
                            b.eleMax[i] = static_cast<float>(e->arr[1].num);
                        }
                    b.crit = static_cast<float>(v.NumOr("crit", 0));
                    b.aps = static_cast<float>(v.NumOr("aps", 0));
                    b.armour = static_cast<float>(v.NumOr("ar", 0));
                    b.evasion = static_cast<float>(v.NumOr("ev", 0));
                    b.energyShield = static_cast<float>(v.NumOr("es", 0));
                    Note(m_maxAr, b.itemClass, b.armour);
                    Note(m_maxEv, b.itemClass, b.evasion);
                    Note(m_maxEs, b.itemClass, b.energyShield);
                    if (b.IsAttackWeapon()) Note(m_maxDps, b.itemClass, b.BaseDps());
                    m_bases[kv.first] = std::move(b);
                }
            }
        } catch (...) {
        }
    }

    static std::string Utf8(const std::filesystem::path& p) {
        const std::u8string u = p.u8string();
        return std::string(reinterpret_cast<const char*>(u.data()), u.size());
    }

    static bool ReadFile(const std::filesystem::path& p, std::string& out) {
        std::ifstream f(p, std::ios::binary);
        if (!f.is_open()) return false;
        std::ostringstream ss;
        ss << f.rdbuf();
        out = ss.str();
        return true;
    }

    void Note(std::unordered_map<std::string, float>& m, const std::string& k, float v) {
        auto it = m.find(k);
        if (it == m.end() || v > it->second) m[k] = v;
    }

    void LoadAffixList(const json::Value& list, const std::string& itemClass) {
        if (!list.IsArray()) return;
        for (const json::Value& affix : list.arr) {
            const json::Value* keys = affix.Find("statKeys");
            const json::Value* tiers = affix.Find("tiers");
            if (!keys || !keys->IsArray() || !tiers || !tiers->IsArray()) continue;
            std::vector<std::string> statKeys;
            for (const json::Value& k : keys->arr)
                if (k.IsString()) statKeys.push_back(k.str);
            if (statKeys.empty()) continue;

            std::vector<float> best(statKeys.size(), 0.f);
            for (const json::Value& t : tiers->arr) {
                std::string id = t.StrOr("id", "");
                if (!id.empty() && m_modKeys.find(id) == m_modKeys.end()) m_modKeys[id] = statKeys;
                const json::Value* values = t.Find("values");
                if (!values || !values->IsArray()) continue;
                for (size_t i = 0; i < values->arr.size() && i < best.size(); ++i) {
                    const json::Value& range = values->arr[i];
                    if (!range.IsArray()) continue;
                    for (const json::Value& n : range.arr)
                        if (n.IsNumber()) best[i] = (std::max)(best[i], static_cast<float>(std::fabs(n.num)));
                }
            }
            for (size_t i = 0; i < statKeys.size(); ++i) {
                if (best[i] <= 0.f) continue;
                Note(m_classMax, itemClass + '|' + statKeys[i], best[i]);
                Note(m_globalMax, statKeys[i], best[i]);
            }
        }
    }

    void Load(std::filesystem::path dir) {
        namespace fs = std::filesystem;
        try {
            std::string text;
            if (!ReadFile(dir / "base_index.min.json", text)) {
                m_error = "base_index.min.json not found in " + Utf8(dir);
                m_failed = true;
                return;
            }
            json::Value index;
            if (json::Parse(text, index) && index.IsObject())
                for (auto& kv : index.obj)
                    if (kv.second.IsString()) m_pathClass[kv.first] = kv.second.str;

            std::error_code ec;
            for (const auto& entry : fs::directory_iterator(dir, ec)) {
                if (!entry.is_regular_file()) continue;
                const fs::path p = entry.path();
                if (p.extension() != ".json" || p.filename() == "base_index.min.json") continue;
                if (!ReadFile(p, text)) continue;
                json::Value root;
                if (!json::Parse(text, root) || !root.IsObject()) continue;
                const std::string itemClass = root.StrOr("itemClass", "");
                if (itemClass.empty()) continue;
                for (const char* list : { "prefixes", "suffixes", "essenceOnlyPrefixes", "essenceOnlySuffixes",
                                          "runePrefixes", "runeSuffixes" })
                    if (const json::Value* l = root.Find(list)) LoadAffixList(*l, itemClass);
                ++m_files;
            }
            if (m_files == 0) {
                m_error = "no mod category files in " + Utf8(dir);
                m_failed = true;
                return;
            }
            m_ready.store(true, std::memory_order_release);
        } catch (const std::exception& e) {
            m_error = e.what();
            m_failed = true;
        }
    }
};

}  // namespace bu
