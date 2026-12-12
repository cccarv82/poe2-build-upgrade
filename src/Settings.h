#pragma once
// ============================================================================
// Settings.h — config/settings.json of the plugin.
// ============================================================================

#include "MiniJson.h"
#include "StatGroups.h"

#include <algorithm>
#include <array>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace bu {

struct WeightOverride {
    bool on = false;
    float value = 5.f;
};

struct Settings {
    // Window
    bool showWindow = true;
    float windowAlpha = 0.92f;
    int toggleKey = 0;          // virtual-key code, 0 = none

    // Overlay on inventory grids
    bool overlayEnabled = true;
    bool overlayPercent = true;
    bool overlayTooltip = true;
    bool overlayNeutral = false;
    float overlayAlpha = 0.85f;

    // What to analyse
    bool scanStash = true;
    bool scanShop = true;
    bool skipUnidentified = true;

    // Verdicts
    float upgradeThreshold = 5.f;     // % better than equipped
    float downgradeThreshold = 5.f;   // % worse than equipped
    bool warnResistLoss = true;
    float resistLossWarn = 20.f;      // total elemental res lost to warn

    // Results list
    bool onlyUpgrades = false;

    std::array<WeightOverride, kGroupCount> overrides{};

    // Tester tab: the state of each checklist row (0 untested, 1 works, 2 problem).
    static constexpr int kTesterChecks = 12;
    std::array<int, kTesterChecks> testerChecks{};

    void Save(const std::filesystem::path& dir) const {
        std::filesystem::path p = dir / "config" / "settings.json";
        std::error_code ec;
        std::filesystem::create_directories(p.parent_path(), ec);
        std::ofstream out(p, std::ios::trunc);
        if (!out.is_open()) return;
        auto b = [](bool v) { return v ? "true" : "false"; };
        out << "{\n";
        out << "  \"version\": 1,\n";
        out << "  \"showWindow\": " << b(showWindow) << ",\n";
        out << "  \"windowAlpha\": " << windowAlpha << ",\n";
        out << "  \"toggleKey\": " << toggleKey << ",\n";
        out << "  \"overlayEnabled\": " << b(overlayEnabled) << ",\n";
        out << "  \"overlayPercent\": " << b(overlayPercent) << ",\n";
        out << "  \"overlayTooltip\": " << b(overlayTooltip) << ",\n";
        out << "  \"overlayNeutral\": " << b(overlayNeutral) << ",\n";
        out << "  \"overlayAlpha\": " << overlayAlpha << ",\n";
        out << "  \"scanStash\": " << b(scanStash) << ",\n";
        out << "  \"scanShop\": " << b(scanShop) << ",\n";
        out << "  \"skipUnidentified\": " << b(skipUnidentified) << ",\n";
        out << "  \"upgradeThreshold\": " << upgradeThreshold << ",\n";
        out << "  \"downgradeThreshold\": " << downgradeThreshold << ",\n";
        out << "  \"warnResistLoss\": " << b(warnResistLoss) << ",\n";
        out << "  \"resistLossWarn\": " << resistLossWarn << ",\n";
        out << "  \"onlyUpgrades\": " << b(onlyUpgrades) << ",\n";
        out << "  \"testerChecks\": [";
        for (int i = 0; i < kTesterChecks; ++i) out << (i ? ", " : "") << testerChecks[i];
        out << "],\n";
        out << "  \"weights\": {\n";
        bool first = true;
        for (int i = 0; i < kGroupCount; ++i) {
            if (!overrides[i].on) continue;
            out << (first ? "" : ",\n") << "    \"" << Groups()[i].id << "\": " << overrides[i].value;
            first = false;
        }
        out << (first ? "" : "\n") << "  }\n";
        out << "}\n";
    }

    void Load(const std::filesystem::path& dir) {
        std::ifstream f(dir / "config" / "settings.json", std::ios::binary);
        if (!f.is_open()) return;
        std::ostringstream ss;
        ss << f.rdbuf();
        json::Value v;
        if (!json::Parse(ss.str(), v) || !v.IsObject()) return;
        showWindow = v.BoolOr("showWindow", showWindow);
        windowAlpha = std::clamp(static_cast<float>(v.NumOr("windowAlpha", windowAlpha)), 0.3f, 1.f);
        toggleKey = std::clamp(static_cast<int>(v.NumOr("toggleKey", toggleKey)), 0, 0xFE);
        overlayEnabled = v.BoolOr("overlayEnabled", overlayEnabled);
        overlayPercent = v.BoolOr("overlayPercent", overlayPercent);
        overlayTooltip = v.BoolOr("overlayTooltip", overlayTooltip);
        overlayNeutral = v.BoolOr("overlayNeutral", overlayNeutral);
        overlayAlpha = std::clamp(static_cast<float>(v.NumOr("overlayAlpha", overlayAlpha)), 0.2f, 1.f);
        scanStash = v.BoolOr("scanStash", scanStash);
        scanShop = v.BoolOr("scanShop", scanShop);
        skipUnidentified = v.BoolOr("skipUnidentified", skipUnidentified);
        upgradeThreshold = std::clamp(static_cast<float>(v.NumOr("upgradeThreshold", upgradeThreshold)), 0.f, 100.f);
        downgradeThreshold = std::clamp(static_cast<float>(v.NumOr("downgradeThreshold", downgradeThreshold)), 0.f, 100.f);
        warnResistLoss = v.BoolOr("warnResistLoss", warnResistLoss);
        resistLossWarn = std::clamp(static_cast<float>(v.NumOr("resistLossWarn", resistLossWarn)), 0.f, 300.f);
        onlyUpgrades = v.BoolOr("onlyUpgrades", onlyUpgrades);
        if (const json::Value* tc = v.Find("testerChecks"); tc && tc->IsArray())
            for (size_t i = 0; i < tc->arr.size() && i < static_cast<size_t>(kTesterChecks); ++i)
                testerChecks[i] = std::clamp(static_cast<int>(tc->arr[i].num), 0, 2);
        if (const json::Value* w = v.Find("weights"); w && w->IsObject()) {
            for (const auto& kv : w->obj) {
                if (!kv.second.IsNumber()) continue;
                for (int i = 0; i < kGroupCount; ++i) {
                    if (kv.first != Groups()[i].id) continue;
                    overrides[i].on = true;
                    overrides[i].value = std::clamp(static_cast<float>(kv.second.num), 0.f, 10.f);
                }
            }
        }
    }
};

}  // namespace bu
