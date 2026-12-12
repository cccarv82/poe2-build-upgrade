#pragma once
// ============================================================================
// StatLearner.h — learns which numeric stat id (ReadItemAggregatedStats, the
// game's runtime Stats.dat key) is which stat key, from the items themselves.
//
// The host lists most of an item's mods with their stat keys, but a few (some
// PoE2 1.0 mods) only show up in the item's aggregated stats, by number. When
// an item's listed mod has a value that exactly one aggregated stat shares,
// that pairing is trusted (until an item disagrees), and an
// aggregated stat with a trusted id that no listed mod explains becomes a
// recovered mod. Persisted in config/stat_ids.json.
// ============================================================================

#include "MiniJson.h"

#include <cmath>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace bu {

class StatLearner {
public:
    static constexpr int kTrustAfter = 1;   // a unique value match is strong; a later disagreement disables the id

    struct Entry {
        std::string key;
        int seen = 0;
        bool conflict = false;
        std::unordered_set<uintptr_t> items;   // this session, to count distinct items
    };

    void Load(const std::filesystem::path& dir) {
        std::ifstream f(dir / "config" / "stat_ids.json", std::ios::binary);
        if (!f.is_open()) return;
        std::ostringstream ss;
        ss << f.rdbuf();
        json::Value v;
        if (!json::Parse(ss.str(), v) || !v.IsObject()) return;
        for (const auto& kv : v.obj) {
            if (!kv.second.IsArray() || kv.second.arr.size() < 2) continue;
            Entry e;
            e.key = kv.second.arr[0].str;
            e.seen = static_cast<int>(kv.second.arr[1].num);
            e.conflict = kv.second.arr.size() > 2 && kv.second.arr[2].b;
            m_ids[std::atoi(kv.first.c_str())] = std::move(e);
        }
    }

    void Save(const std::filesystem::path& dir) {
        if (!m_dirty) return;
        std::error_code ec;
        std::filesystem::create_directories(dir / "config", ec);
        std::ofstream out(dir / "config" / "stat_ids.json", std::ios::trunc);
        if (!out.is_open()) return;
        out << "{\n";
        bool first = true;
        for (const auto& [id, e] : m_ids) {
            out << (first ? "" : ",\n") << "  \"" << id << "\": [\"" << json::Escape(e.key) << "\", " << e.seen
                << (e.conflict ? ", true" : "") << "]";
            first = false;
        }
        out << "\n}\n";
        m_dirty = false;
    }

    // The trusted stat key of an id, or nullptr.
    const std::string* KeyOf(int id) const {
        auto it = m_ids.find(id);
        if (it == m_ids.end() || it->second.conflict || it->second.seen < kTrustAfter) return nullptr;
        return &it->second.key;
    }

    // Note the pairings one item proves. known: its listed (stat key, value) pairs.
    void Observe(uintptr_t item, const std::vector<std::pair<int, int>>& agg,
                 const std::vector<std::pair<std::string, float>>& known) {
        for (const auto& [key, value] : known) {
            if (key.empty() || key.rfind("local_", 0) == 0) continue;   // local stats stay on the item
            const float r = std::round(value);
            if (r == 0.f || std::fabs(value - r) > 0.01f) continue;
            int match = -1, count = 0;
            for (const auto& [id, v] : agg)
                if (v == static_cast<int>(r)) { match = id; ++count; }
            if (count != 1) continue;
            Entry& e = m_ids[match];
            if (e.key.empty()) {
                e.key = key;
                m_dirty = true;
            }
            if (e.key != key) {
                if (!e.conflict) { e.conflict = true; m_dirty = true; }
                continue;
            }
            if (e.items.insert(item).second) {
                ++e.seen;
                m_dirty = true;
            }
        }
    }

    int TrustedCount() const {
        int n = 0;
        for (const auto& [id, e] : m_ids) n += (!e.conflict && e.seen >= kTrustAfter);
        return n;
    }
    int KnownCount() const { return static_cast<int>(m_ids.size()); }

private:
    std::unordered_map<int, Entry> m_ids;
    bool m_dirty = false;
};

}  // namespace bu
