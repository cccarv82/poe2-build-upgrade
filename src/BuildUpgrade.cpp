// ============================================================================
// BuildUpgrade — tells, for every item in your backpack, an open stash tab or
// a vendor, whether it is an upgrade or a downgrade over what you wear, for
// YOUR build.
//
// The build is read from the game (life / energy shield, equipped weapon,
// skills on the bar, what the gear already stacks) and turned into stat-group
// weights (BuildProfile.h); every weight can be overridden in the Weights tab.
// Each item is scored against the mod catalog's best rolls (ItemScorer.h) and
// compared with the item worn in the same slot.
// ============================================================================

#include "plugin_sdk/PluginSDK.h"
#include "lang_en.generated.h"   // the embedded English: once per DLL, after PluginSDK.h
#include "imgui/imgui.h"
#include "imgui/IconsFontAwesome6.h"
#include "plugin_sdk/PluginUi.h"
#include "plugin_sdk/PluginInfoWindow.h"

#include "BuildProfile.h"
#include "Catalog.h"
#include "ItemScorer.h"
#include "Settings.h"
#include "StatLearner.h"
#include "StatGroups.h"

#include <algorithm>
#include <array>
#include <cfloat>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <shellapi.h>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace I18n = PluginSDK::I18n;
using namespace bu;
using Clock = std::chrono::steady_clock;

namespace {

std::string Fmt(const char* fmt, double v) {
    char buf[64];
    snprintf(buf, sizeof(buf), fmt, v);
    return buf;
}

// Equipment places, Ring1 / Ring2 apart.
enum EqIdx { EqMainHand, EqOffHand, EqHelm, EqBody, EqGloves, EqBoots, EqBelt, EqAmulet, EqRing1, EqRing2, EqCount };

enum class Source { Backpack, Stash, Shop };
enum class Verdict { Upgrade, Sidegrade, Downgrade, EmptySlot, NotApplicable, Unidentified, Pending };

struct Equipped {
    bool present = false;
    int inventoryId = 0;
    ItemData data;
    Score score;
};

struct Entry {
    Source source = Source::Backpack;
    int inventoryId = 0;
    std::string inventoryName;
    ItemData data;
    Score score;
    Slot slot = Slot::None;
    Verdict verdict = Verdict::NotApplicable;
    float equippedScore = 0.f;
    float deltaPct = 0.f;
    std::string comparedWith;
    std::array<float, 4> resDelta{};
    bool levelTooHigh = false;
    bool resWarning = false;
    float equippedDps = -1.f;   // weapons: the worn weapon's DPS, -1 when unknown
    std::array<float, kGroupCount> eqGroupPoints{};   // points of the worn item(s) compared with, per group
    std::vector<std::string> wornUnvalued;            // mods of the worn item(s) the plugin cannot value
    bool Uncertain() const { return !score.unvalued.empty() || !wornUnvalued.empty(); }
    // Screen rectangle while its grid is on screen.
    bool onScreen = false;
    float x = 0, y = 0, w = 0, h = 0;
};

struct InventoryDiag {
    int id = 0;
    std::string name;
    int items = 0;
    int boxesX = 0, boxesY = 0;
    bool gridValid = false;
    std::string role;
    std::string firstItem;   // class / base of the first item, to tell equipment apart
};

std::string LowerAscii(std::string s) {
    for (char& c : s)
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c + 32);
    return s;
}

// Which equipment place an inventory is, by its name ("BodyArmour1", "Ring2", ...)
// and, for a host that names it generically, by the game's usual ids.
int EquipIndexFor(int id, const std::string& rawName, int weaponSet) {
    const std::string n = LowerAscii(rawName);
    auto starts = [&](const char* p) { return n.rfind(p, 0) == 0; };
    const char wantWeapon = weaponSet == 1 ? '2' : '1';
    if (starts("weapon")) return (n.size() > 6 && n[6] == wantWeapon) || n.size() == 6 ? EqMainHand : -1;
    if (starts("offhand")) return (n.size() > 7 && n[7] == wantWeapon) || n.size() == 7 ? EqOffHand : -1;
    if (starts("bodyarmour") || starts("body")) return EqBody;
    if (starts("helm")) return EqHelm;
    if (starts("gloves")) return EqGloves;
    if (starts("boots")) return EqBoots;
    if (starts("belt")) return EqBelt;
    if (starts("amulet")) return EqAmulet;
    if (starts("ring")) return n.find('2') != std::string::npos ? EqRing2 : EqRing1;
    if (starts("inventory_") || n.empty()) {
        switch (id) {
            case 2: return EqBody;
            case 3: return weaponSet == 1 ? -1 : EqMainHand;
            case 4: return weaponSet == 1 ? -1 : EqOffHand;
            case 5: return EqHelm;
            case 6: return EqAmulet;
            case 7: return EqRing1;
            case 8: return EqRing2;
            case 9: return EqGloves;
            case 10: return EqBoots;
            case 11: return EqBelt;
            default: return -1;
        }
    }
    return -1;
}

const char* EqNameKey(int i) {
    switch (i) {
        case EqMainHand: return I18n::Key("slot_main_hand");
        case EqOffHand:  return I18n::Key("slot_off_hand");
        case EqHelm:     return I18n::Key("slot_helm");
        case EqBody:     return I18n::Key("slot_body");
        case EqGloves:   return I18n::Key("slot_gloves");
        case EqBoots:    return I18n::Key("slot_boots");
        case EqBelt:     return I18n::Key("slot_belt");
        case EqAmulet:   return I18n::Key("slot_amulet");
        case EqRing1:    return I18n::Key("slot_ring_left");
        case EqRing2:    return I18n::Key("slot_ring_right");
        default:         return I18n::Key("slot_none");
    }
}

const char* VerdictKey(Verdict v) {
    switch (v) {
        case Verdict::Upgrade:       return I18n::Key("verdict_upgrade");
        case Verdict::Sidegrade:     return I18n::Key("verdict_sidegrade");
        case Verdict::Downgrade:     return I18n::Key("verdict_downgrade");
        case Verdict::EmptySlot:     return I18n::Key("verdict_empty");
        case Verdict::Unidentified:  return I18n::Key("verdict_unidentified");
        case Verdict::Pending:       return I18n::Key("verdict_pending");
        default:                     return I18n::Key("verdict_na");
    }
}

const char* SourceKey(Source s) {
    switch (s) {
        case Source::Stash: return I18n::Key("source_stash");
        case Source::Shop:  return I18n::Key("source_shop");
        default:            return I18n::Key("source_backpack");
    }
}

const char* CategoryKey(Category c) {
    switch (c) {
        case Category::Defence:   return I18n::Key("cat_defence");
        case Category::Resist:    return I18n::Key("cat_resist");
        case Category::Attribute: return I18n::Key("cat_attribute");
        case Category::Utility:   return I18n::Key("cat_utility");
        case Category::Damage:    return I18n::Key("cat_damage");
        case Category::Speed:     return I18n::Key("cat_speed");
        case Category::Levels:    return I18n::Key("cat_levels");
        default:                  return I18n::Key("cat_ignored");
    }
}

const char* ElementKey(int e) {
    switch (e) {
        case kFire:      return I18n::Key("elem_fire");
        case kCold:      return I18n::Key("elem_cold");
        case kLightning: return I18n::Key("elem_lightning");
        case kChaos:     return I18n::Key("elem_chaos");
        default:         return I18n::Key("elem_physical");
    }
}

ImVec4 VerdictColor(Verdict v) {
    switch (v) {
        case Verdict::Upgrade:   return ImVec4(0.25f, 0.90f, 0.35f, 1.f);
        case Verdict::EmptySlot: return ImVec4(0.30f, 0.80f, 1.00f, 1.f);
        case Verdict::Downgrade: return ImVec4(0.95f, 0.30f, 0.25f, 1.f);
        case Verdict::Sidegrade: return ImVec4(0.95f, 0.85f, 0.30f, 1.f);
        default:                 return ImVec4(0.60f, 0.60f, 0.60f, 1.f);
    }
}

}  // namespace

class BuildUpgradePlugin : public PluginSDK::Plugin {
public:
    const char* GetName() const override { return "Build Upgrade"; }

    void OnEnable(bool) override {
        BindImGui();
        m_s.Load(DirectoryPath());
        m_learner.Load(DirectoryPath());
        // Plugins/BuildUpgrade -> <exe>/Resources/mod_categories
        m_catalog.StartLoad(DirectoryPath().parent_path().parent_path() / "Resources" / "mod_categories",
                            DirectoryPath() / "data" / "poe2db.json");
        m_lastScan = m_lastAnalyze = m_lastSkills = Clock::now() - std::chrono::seconds(10);
        ctx()->Log.Info("BuildUpgrade enabled");
    }

    void OnDisable() override {
        m_s.Save(DirectoryPath());
        m_learner.Save(DirectoryPath());
        ctx()->Log.Info("BuildUpgrade disabled");
    }

    void SaveSettings() override {
        m_s.Save(DirectoryPath());
        m_learner.Save(DirectoryPath());
    }

    // ------------------------------------------------------------------------
    // Settings tab
    // ------------------------------------------------------------------------
    void DrawSettings() override {
        BindImGui();
        using namespace PluginUi;
        bool changed = false;

        BeginCard("##buWindow");
        Heading(ICON_FA_WINDOW_MAXIMIZE, I18n::Tr("settings_window"));
        changed |= Check(I18n::Tr("settings_show_window"), "showWindow", &m_s.showWindow, I18n::Tr("settings_show_window_tip"));
        {
            const char* alphaLabel = I18n::Tr("settings_window_alpha");
            const char* keyLabel = I18n::Tr("settings_toggle_key");
            const LabelColumn col({ alphaLabel, keyLabel });
            changed |= SliderFloatRow(col, alphaLabel, "##alpha", &m_s.windowAlpha, 0.3f, 1.0f, "%.2f");
            col.RowNoWidth(keyLabel);
            changed |= HotkeyCapture("##toggleKey", &m_s.toggleKey, I18n::Tr("settings_toggle_key_tip"));
        }
        EndCard();
        ImGui::Spacing();

        BeginCard("##buOverlay");
        Heading(ICON_FA_TABLE_CELLS, I18n::Tr("settings_overlay"), I18n::Tr("settings_overlay_help"));
        changed |= Check(I18n::Tr("settings_overlay_enabled"), "ovEnabled", &m_s.overlayEnabled);
        ImGui::BeginDisabled(!m_s.overlayEnabled);
        changed |= Check(I18n::Tr("settings_overlay_percent"), "ovPercent", &m_s.overlayPercent);
        changed |= Check(I18n::Tr("settings_overlay_tooltip"), "ovTooltip", &m_s.overlayTooltip, I18n::Tr("settings_overlay_tooltip_tip"));
        changed |= Check(I18n::Tr("settings_overlay_neutral"), "ovNeutral", &m_s.overlayNeutral);
        {
            const char* l = I18n::Tr("settings_overlay_alpha");
            const LabelColumn col({ l });
            changed |= SliderFloatRow(col, l, "##ovAlpha", &m_s.overlayAlpha, 0.2f, 1.0f, "%.2f");
        }
        ImGui::EndDisabled();
        EndCard();
        ImGui::Spacing();

        BeginCard("##buAnalysis");
        Heading(ICON_FA_SCALE_BALANCED, I18n::Tr("settings_analysis"));
        changed |= Check(I18n::Tr("settings_scan_stash"), "scanStash", &m_s.scanStash, I18n::Tr("settings_scan_stash_tip"));
        changed |= Check(I18n::Tr("settings_scan_shop"), "scanShop", &m_s.scanShop, I18n::Tr("settings_scan_shop_tip"));
        changed |= Check(I18n::Tr("settings_skip_unid"), "skipUnid", &m_s.skipUnidentified);
        changed |= Check(I18n::Tr("settings_warn_res"), "warnRes", &m_s.warnResistLoss, I18n::Tr("settings_warn_res_tip"));
        {
            const char* up = I18n::Tr("settings_upgrade_threshold");
            const char* down = I18n::Tr("settings_downgrade_threshold");
            const char* res = I18n::Tr("settings_res_threshold");
            const LabelColumn col({ up, down, res });
            changed |= SliderFloatRow(col, up, "##up", &m_s.upgradeThreshold, 0.f, 50.f, "%.0f%%", I18n::Tr("settings_upgrade_threshold_tip"));
            changed |= SliderFloatRow(col, down, "##down", &m_s.downgradeThreshold, 0.f, 50.f, "%.0f%%");
            ImGui::BeginDisabled(!m_s.warnResistLoss);
            changed |= SliderFloatRow(col, res, "##res", &m_s.resistLossWarn, 5.f, 150.f, "%.0f%%");
            ImGui::EndDisabled();
        }
        EndCard();

        if (changed) {
            m_s.Save(DirectoryPath());
            m_forceAnalyze = true;
        }
    }

    // ------------------------------------------------------------------------
    // Every frame
    // ------------------------------------------------------------------------
    void DrawUI() override {
        BindImGui();
        if (m_s.toggleKey != 0 && !PluginUi::IsCapturingHotkey()) {
            const bool down = (::GetAsyncKeyState(m_s.toggleKey) & 0x8000) != 0;
            if (down && !m_toggleDown) {
                m_s.showWindow = !m_s.showWindow;
                m_s.Save(DirectoryPath());
            }
            m_toggleDown = down;
        }

        const bool inGame = ctx()->Game.IsInGame();
        if (inGame) Tick();

        if (inGame && m_s.overlayEnabled) DrawOverlay();

        if (!m_s.showWindow) return;
        PluginSDK::InfoWindowOptions o;
        o.id = "main";
        o.title = "Build Upgrade";
        o.defaultPos = ImVec2(80.0f, 80.0f);
        o.defaultSize = ImVec2(620.0f, 520.0f);
        ImGui::SetNextWindowSizeConstraints(ImVec2(420, 300), ImVec2(FLT_MAX, FLT_MAX));
        ImGui::SetNextWindowBgAlpha(m_s.windowAlpha);
        {
            PluginSDK::InfoWindow window(ctx()->Overlay, o, &m_s.showWindow);
            if (window) DrawWindow(inGame);
        }
        if (!m_s.showWindow) m_s.Save(DirectoryPath());
    }

private:
    Settings m_s;
    Catalog m_catalog;
    StatLearner m_learner;

    std::unordered_map<uintptr_t, ItemData> m_cache;
    uint64_t m_cacheArea = UINT64_MAX;
    std::unordered_map<std::string, std::string> m_textCache;

    std::array<Equipped, EqCount> m_eq{};
    std::vector<Entry> m_entries;
    std::vector<InventoryDiag> m_diag;
    std::vector<SkillTag> m_skills;
    Profile m_profile;
    Weights m_weights{};
    int m_playerLevel = 0;
    int m_maxLife = 0, m_maxEs = 0;

    Clock::time_point m_lastScan{}, m_lastAnalyze{}, m_lastSkills{};
    // Equipment places, read one scan at a time (see Tick).
    struct EqSnap { uint64_t stamp = 0; std::vector<PluginSDK::InventoryItem> items; };
    std::unordered_map<int, EqSnap> m_eqSnap;
    std::vector<int> m_eqIds{ 2, 3, 4, 5, 6, 7, 8, 9, 10, 11 };
    size_t m_eqScanIdx = 0;
    std::array<bool, EqCount> m_eqSlotKnown{};   // that place has been read (worn item or empty)
    std::array<int, EqCount> m_eqInvId{ 3, 4, 5, 2, 9, 10, 11, 6, 7, 8 };   // game inventory per place
    int m_lastWeaponSet = -1;
    int m_fullStep = 0;
    bool m_panelWasOpen = false;
    Clock::time_point m_panelOpenedAt{};
    int m_scanStep = 0;
    bool m_forceAnalyze = true;
    bool m_toggleDown = false;
    int m_selected = -1;
    // Tester tab
    int m_tType = 0;
    std::string m_tTitle, m_tDesc, m_tExpected, m_tStatus;
    Entry m_focus;
    bool m_hasFocus = false, m_focusFromHover = false;
    std::array<Equipped, EqCount> m_eqKnown{};   // last equipment read with the inventory open
    int m_defSwap = 0;            // host's armour / evasion order: 0 unknown, 1 swapped, -1 as documented
    std::string m_lastInvSig;

    // One item, at most 2x4 cells, not the backpack, belt, cursor or a shop: how an equipment
    // place looks when its inventory name says nothing.
    static bool IsEquipmentShaped(const PluginSDK::Inventory& inv, const std::string& name) {
        const int id = inv.InventoryId;
        if (id == 1 || id == 12 || id == 13 || id >= 10000 || inv.Items.size() != 1) return false;
        const std::string n = LowerAscii(name);
        for (const char* bad : { "flask", "cursor", "stash", "shop", "unveil", "craft", "trade", "socket" })
            if (n.find(bad) != std::string::npos) return false;
        const int area = inv.TotalBoxesX * inv.TotalBoxesY;
        return area == 0 || area <= 8;
    }

    std::string DiagText() const {
        std::string t = "BuildUpgrade diagnostics\n";
        t += "catalog files=" + std::to_string(m_catalog.FileCount()) + " poe2db bases=" + std::to_string(m_catalog.DbBaseCount()) +
             " defSwap=" + std::to_string(m_defSwap) +
             " statIds=" + std::to_string(m_learner.TrustedCount()) + "/" + std::to_string(m_learner.KnownCount()) + "\n";
        for (const InventoryDiag& d : m_diag) {
            char line[512];
            snprintf(line, sizeof(line), "inv %d '%s' items=%d boxes=%dx%d grid=%d role=%s first=%s\n", d.id, d.name.c_str(),
                     d.items, d.boxesX, d.boxesY, d.gridValid ? 1 : 0, d.role.c_str(), d.firstItem.c_str());
            t += line;
        }
        for (int i = 0; i < EqCount; ++i) {
            const Equipped& q = m_eq[i];
            t += std::string("eq ") + EqNameKey(i) + ": " +
                 (q.present ? q.data.name + " [" + q.data.itemClass + "] inv=" + std::to_string(q.inventoryId) +
                                  " base=" + (q.data.baseInfo ? "yes" : "no") + " ar=" + std::to_string(q.data.base.Armour) +
                                  " ev=" + std::to_string(q.data.base.Evasion) + " es=" + std::to_string(q.data.base.EnergyShield)
                            : std::string("-")) + "\n";
            if (!q.present) continue;
            if (q.data.recovered) t += "    recovered mods: " + std::to_string(q.data.recovered) + "\n";
            if (!q.data.unexplained.empty()) {
                t += "    unexplained stats:";
                for (const auto& [id, v] : q.data.unexplained) t += " #" + std::to_string(id) + "=" + std::to_string(v);
                t += "\n";
            }
            for (const ModLine& m : q.data.mods) {
                char line[512];
                snprintf(line, sizeof(line), "    mod kind=%d id=%s key=%s v=%g/%g '%s'\n", static_cast<int>(m.kind),
                         m.modId.c_str(), m.statKey.c_str(), m.v0, m.v1, m.text.c_str());
                t += line;
            }
        }
        for (int id : m_eqIds) {
            auto it = m_eqSnap.find(id);
            t += "eqscan " + std::to_string(id) + ": " +
                 (it == m_eqSnap.end() ? std::string("not read yet")
                                       : "read, " + std::to_string(it->second.items.size()) + " item(s)") + "\n";
        }
        for (const SkillTag& sk : m_skills)
            t += "skill " + sk.name + " -> " + (sk.gemName.empty() ? "?" : sk.gemName) + "\n";
        return t;
    }

    void LogInventoriesOnChange() {
        std::string sig;
        for (const InventoryDiag& d : m_diag) sig += std::to_string(d.id) + d.name + d.role + ";";
        if (sig == m_lastInvSig) return;
        m_lastInvSig = sig;
        ctx()->Log.Info(DiagText().c_str());
    }

    void BindImGui() const {
        if (ctx()->ImGuiContext) ImGui::SetCurrentContext(static_cast<ImGuiContext*>(ctx()->ImGuiContext));
    }

    // ------------------------------------------------------------------------
    // Reading
    // ------------------------------------------------------------------------
    void Tick() {
        const auto now = Clock::now();
        if (now - m_lastScan >= std::chrono::milliseconds(150) && !ctx()->Game.IsHostAutomationActive()) {
            // One scan request per tick: two in one frame replace each other. The full scan reads
            // the bags; each equipment place is filled only by a scan of its own, so those go in
            // turn between full scans: two of them per full scan while a place is still unread.
            std::vector<int> unread, all;
            for (int i = 0; i < EqCount; ++i) {
                if (m_eqInvId[i] <= 0) continue;
                all.push_back(m_eqInvId[i]);
                if (!m_eqSlotKnown[i]) unread.push_back(m_eqInvId[i]);
            }
            const int phase = m_scanStep % (unread.empty() ? 2 : 3);
            if (phase != 0 && !all.empty()) {
                const std::vector<int>& pick = unread.empty() ? all : unread;
                ctx()->Inventory.Scan(pick[m_eqScanIdx++ % pick.size()]);
            } else if (m_s.scanShop && (m_fullStep++ & 1)) {
                ctx()->Inventory.Scan(PSDK_INVENTORY_ID_NPC_SHOP);
            } else {
                ctx()->Inventory.Scan(-1);
            }
            ++m_scanStep;
            m_lastScan = now;
        }
        if (m_forceAnalyze || now - m_lastAnalyze >= std::chrono::milliseconds(200)) {
            m_lastAnalyze = now;
            m_forceAnalyze = false;
            Analyze(now);
        }
    }

    std::string ModText(const PluginSDK::Mod& m, const char* lang) {
        char key[160];
        snprintf(key, sizeof(key), "%s|%g|%g", m.StatKey.c_str(), m.Value0, m.Value1);
        auto it = m_textCache.find(key);
        if (it != m_textCache.end()) return it->second;
        bool pending = false;
        std::string t = ctx()->Inventory.FormatStatLocalized(m.StatKey, m.Value0, m.Value1, lang, &pending);
        if (pending) return {};
        if (m_textCache.size() > 4000) m_textCache.clear();
        m_textCache.emplace(key, t);
        return t;
    }

    const ItemData& ReadItem(const PluginSDK::InventoryItem& it, Clock::time_point now, const char* lang) {
        auto found = m_cache.find(it.Address);
        if (found != m_cache.end()) {
            const ItemData& d = found->second;
            const auto age = now - d.readAt;
            const bool fresh = d.path == it.Path &&
                               (age < std::chrono::seconds(4)) &&
                               (d.identified || age < std::chrono::seconds(1));
            if (fresh) return d;
        }

        ItemData d;
        d.address = it.Address;
        d.path = it.Path;
        d.readAt = now;
        d.itemClass = m_catalog.ClassOf(it.Path);
        d.cls = ClassFor(d.itemClass);
        d.baseName = it.BaseTypeName;
        d.name = !it.UniqueName.empty() ? it.UniqueName : it.BaseTypeName;
        if (d.cls.slot != Slot::None) {
            PluginSDK::ItemMods im = ctx()->Inventory.ReadItemMods(it.Address);
            if (im.Valid) {
                d.valid = true;
                d.rarity = im.Rarity;
                d.requiredLevel = im.RequiredLevel;
                d.itemLevel = im.ItemLevel;
                d.identified = im.IsIdentified;
                d.corrupted = im.IsCorrupted;
                auto take = [&](const std::vector<PluginSDK::Mod>& list) {
                    for (const auto& m : list) {
                        ModLine l;
                        l.statKey = !m.StatKey.empty() ? m.StatKey : m.Name;
                        l.modId = m.Id;
                        l.v0 = m.Value0;
                        l.v1 = m.Value1;
                        l.kind = m.Kind;
                        l.text = ModText(m, lang);
                        l.text2 = SecondStatText(l, lang);
                        d.mods.push_back(std::move(l));
                    }
                };
                // Every list: PoE2 items can carry their implicit or granted-skill mods in the
                // lists PoE1 named Hellscape / Crucible.
                take(im.ImplicitMods);
                take(im.ExplicitMods);
                take(im.EnchantMods);
                take(im.HellscapeMods);
                take(im.CrucibleMods);
                RecoverHiddenMods(d, lang);
                d.base = ctx()->Inventory.ReadItemBaseStats(it.Address);
                // poe2db knows bases by English name: the game's own (English client), else the
                // name the host prices the item by (any client language).
                d.baseInfo = m_catalog.FindBase(it.UniqueName.empty() ? it.BaseTypeName : it.UniqueName);
                if (!d.baseInfo && m_catalog.DbReady() && ctx()->Prices.CanLookupByItem()) {
                    ctx()->Prices.LookupPriceByItem(it.Address, &d.englishName);
                    d.baseInfo = m_catalog.FindBase(d.englishName);
                }
                LearnDefenceOrder(d);
                if (m_defSwap == 1) std::swap(d.base.Armour, d.base.Evasion);
            }
        }
        if (m_cache.size() > 1500) m_cache.clear();
        return m_cache[it.Address] = std::move(d);
    }

    // A hybrid mod's second stat ("18% increased Energy Shield" + "+11 to maximum Life"): the host
    // formats only the first, so format the second from the catalog's stat keys.
    std::string SecondStatText(const ModLine& l, const char* lang) {
        const auto* keys = m_catalog.StatKeysOf(l.modId);
        if (!keys || keys->size() < 2 || (Has((*keys)[0], "minimum") && Has((*keys)[1], "maximum"))) return {};
        PluginSDK::Mod fake;
        fake.StatKey = (*keys)[1];
        fake.Value0 = l.v1;
        return ModText(fake, lang);
    }

    // Mods the host's mod list leaves out (some PoE2 1.0 mods): first the item's Mods component
    // read another way, then its aggregated stats through the learned stat ids (StatLearner.h).
    void RecoverHiddenMods(ItemData& d, const char* lang) {
        std::unordered_set<std::string> ids, keys;
        std::vector<std::pair<std::string, float>> known;
        auto noteKeys = [&](const ModLine& m) {
            std::vector<std::string> ks;
            if (const auto* k = m_catalog.StatKeysOf(m.modId)) ks = *k;
            if (ks.empty()) ks.push_back(m.statKey);
            for (size_t i = 0; i < ks.size() && i < 2; ++i) {
                keys.insert(ks[i]);
                known.emplace_back(ks[i], i == 0 ? m.v0 : m.v1);
            }
        };
        for (const ModLine& m : d.mods) {
            if (!m.modId.empty()) ids.insert(m.modId);
            noteKeys(m);
        }

        if (auto inner = ctx()->Entities.GetWorldItemInner(d.address); inner && inner->Components.Mods) {
            for (const PluginSDK::Mod& m : ctx()->Components.EnumerateItemMods(inner->Components.Mods)) {
                if (m.Id.empty() || ids.count(m.Id)) continue;
                ModLine l;
                l.statKey = !m.StatKey.empty() ? m.StatKey : m.Name;
                l.modId = m.Id;
                l.v0 = m.Value0;
                l.v1 = m.Value1;
                l.kind = m.Kind;
                l.text = ModText(m, lang);
                l.text2 = SecondStatText(l, lang);
                ids.insert(m.Id);
                noteKeys(l);
                d.mods.push_back(std::move(l));
                ++d.recovered;
            }
        }

        const auto agg = ctx()->Inventory.ReadItemAggregatedStats(d.address);
        if (agg.empty()) return;
        m_learner.Observe(d.address, agg, known);
        for (const auto& [id, v] : agg) {
            const std::string* key = m_learner.KeyOf(id);
            if (!key) {
                bool explainedByValue = false;
                for (const auto& kv : known) explainedByValue |= std::fabs(kv.second - v) < 0.01f;
                if (!explainedByValue) d.unexplained.emplace_back(id, v);
                continue;
            }
            if (keys.count(*key)) continue;
            PluginSDK::Mod fake;
            fake.StatKey = *key;
            fake.Value0 = static_cast<float>(v);
            ModLine l;
            l.statKey = *key;
            l.v0 = static_cast<float>(v);
            l.kind = PluginSDK::ModKind::Implicit;
            l.text = ModText(fake, lang);
            if (!l.text.empty()) l.text += " *";
            keys.insert(*key);
            d.mods.push_back(std::move(l));
            ++d.recovered;
        }
    }

    // Some hosts return armour and evasion the other way round: a pure-armour or pure-evasion
    // base from poe2db tells which order this one uses.
    void LearnDefenceOrder(const ItemData& d) {
        if (m_defSwap != 0 || !d.baseInfo || !d.base.Valid) return;
        const bool baseA = d.baseInfo->armour > 0.f, baseE = d.baseInfo->evasion > 0.f;
        if (baseA == baseE) return;
        const int a = d.base.Armour, e = d.base.Evasion;
        if ((baseA && a == 0 && e > 0) || (baseE && e == 0 && a > 0)) m_defSwap = 1;
        else if ((baseA && a > 0 && e == 0) || (baseE && e > 0 && a == 0)) m_defSwap = -1;
        if (m_defSwap != 0) {
            ctx()->Log.Info(m_defSwap == 1 ? "BuildUpgrade: host gives armour/evasion swapped, correcting"
                                           : "BuildUpgrade: host armour/evasion order as documented");
            m_cache.clear();   // re-read the items read before
        }
    }

    void ReadSkills(const PluginSDK::Entity& player) {
        m_skills.clear();
        if (!player.Components.Actor) return;
        const auto skills = ctx()->Components.EnumerateActiveSkills(player.Components.Actor);
        bool anyOnBar = false;
        for (const auto& s : skills) anyOnBar |= s.IsOnSkillBar;
        std::unordered_set<std::string> seen;
        for (const auto& s : skills) {
            if (anyOnBar && !s.IsOnSkillBar) continue;
            if (s.Name.empty() || !seen.insert(s.Name).second) continue;
            if (const GemInfo* g = m_catalog.FindGem(s.Name)) m_skills.push_back(TagFromGem(s.Name, *g));
            else m_skills.push_back(TagSkill(s.Name));
        }
    }

    void Analyze(Clock::time_point now) {
        const PluginSDK::Snapshot snap = ctx()->Game.GetSnapshot(PluginSDK::EntityType::Player);
        if (snap.AreaChangeCounter != m_cacheArea) {
            m_cache.clear();
            m_eqSnap.clear();   // item entities are new in a new area
            m_cacheArea = snap.AreaChangeCounter;
        }
        m_maxLife = snap.Vitals.MaxHP;
        m_maxEs = snap.Vitals.MaxES;
        int weaponSet = 0;
        if (snap.Player.Components.Player)
            m_playerLevel = ctx()->Components.ReadPlayer(snap.Player.Components.Player).Level;
        if (snap.Player.Components.Stats) {
            const PluginSDK::Stats st = ctx()->Components.ReadStats(snap.Player.Components.Stats);
            if (st.Valid) weaponSet = st.CurrentWeaponIndex;
        }
        if (now - m_lastSkills >= std::chrono::seconds(2)) {
            ReadSkills(snap.Player);
            m_lastSkills = now;
        }

        const PluginSDK::GameLanguageInfo lang = ctx()->Lang.GameLanguage();
        const char* langName = lang.csdName.empty() ? "English" : lang.csdName.c_str();

        // --- Inventories ---------------------------------------------------
        std::vector<PluginSDK::Inventory> invs = ctx()->Inventory.GetAll();
        if (m_s.scanShop) {
            PluginSDK::InventorySnapshot shop = ctx()->Inventory.ReadSnapshot(PSDK_INVENTORY_ID_NPC_SHOP);
            if (shop.Ready && shop.Value.Grid.Valid) invs.push_back(std::move(shop.Value));
        }

        std::array<Equipped, EqCount> eq{};
        struct Pending { Source src; const PluginSDK::Inventory* inv; std::string name; };
        std::vector<Pending> sources;
        // Equipment inventories a host does not list in GetAll(): ask for the game's usual ids.
        {
            std::unordered_set<int> listed;
            for (const auto& inv : invs) listed.insert(inv.InventoryId);
            for (int id : { 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 23, 24, 25, 26 }) {
                if (listed.count(id)) continue;
                PluginSDK::Inventory inv = ctx()->Inventory.Get(id);
                if (inv.InventoryId == id && !inv.Items.empty()) invs.push_back(std::move(inv));
            }
        }

        // Small one-item inventories nothing claimed by name: placed by their item's class below.
        if (weaponSet != m_lastWeaponSet) {   // the other weapon set is worn now: read it again
            m_eqSlotKnown[EqMainHand] = m_eqSlotKnown[EqOffHand] = false;
            m_eqKnown[EqMainHand] = m_eqKnown[EqOffHand] = Equipped{};
            m_lastWeaponSet = weaponSet;
        }
        std::vector<const PluginSDK::Inventory*> loose;
        std::vector<int> eqIds;
        bool panelOpen = false;
        m_diag.clear();
        for (const auto& inv : invs) {
            const char* nm = ctx()->Inventory.GetName(inv.InventoryId);
            std::string name = nm ? nm : "";
            InventoryDiag dg;
            dg.id = inv.InventoryId;
            dg.name = name;
            dg.items = static_cast<int>(inv.Items.size());
            dg.boxesX = inv.TotalBoxesX;
            dg.boxesY = inv.TotalBoxesY;
            dg.gridValid = inv.Grid.Valid;
            dg.role = "-";
            if (!inv.Items.empty()) {
                const auto& f = inv.Items.front();
                dg.firstItem = m_catalog.ClassOf(f.Path) + " / " + f.BaseTypeName;
            }
            const int e = EquipIndexFor(inv.InventoryId, name, weaponSet);
            if (e >= 0) {
                dg.role = I18n::Tr(EqNameKey(e));
                eqIds.push_back(inv.InventoryId);
                const std::vector<PluginSDK::InventoryItem>* items = &inv.Items;
                if (items->empty()) {
                    // Its own scan's reading (Tick), kept until the next one.
                    PluginSDK::InventorySnapshot sn = ctx()->Inventory.ReadSnapshot(inv.InventoryId);
                    if (sn.Ready) m_eqSnap[inv.InventoryId] = { sn.ScanStamp, std::move(sn.Value.Items) };
                    auto it = m_eqSnap.find(inv.InventoryId);
                    if (it != m_eqSnap.end()) items = &it->second.items;
                }
                dg.items = static_cast<int>(items->size());
                m_eqInvId[e] = inv.InventoryId;
                if (!items->empty()) {
                    const auto& f = items->front();
                    dg.firstItem = m_catalog.ClassOf(f.Path) + " / " + f.BaseTypeName;
                    eq[e].present = true;
                    eq[e].inventoryId = inv.InventoryId;
                    eq[e].data = ReadItem(f, now, langName);
                    m_eqKnown[e] = eq[e];
                    m_eqSlotKnown[e] = true;
                } else if (inv.Grid.Valid || m_eqSnap.count(inv.InventoryId)) {
                    m_eqKnown[e] = Equipped{};   // shown or scanned, and empty: nothing worn there
                    m_eqSlotKnown[e] = true;
                }
            } else if (inv.InventoryId == 1) {
                panelOpen = inv.Grid.Valid;
                dg.role = I18n::Tr("source_backpack");
                sources.push_back({ Source::Backpack, &inv, name });
            } else if (inv.InventoryId == PSDK_INVENTORY_ID_NPC_SHOP) {
                dg.role = I18n::Tr("source_shop");
                sources.push_back({ Source::Shop, &inv, name });
            } else if (IsEquipmentShaped(inv, name)) {
                loose.push_back(&inv);
            } else if (m_s.scanStash && inv.Grid.Valid && inv.InventoryId != 12 && inv.InventoryId != 13 &&
                       !PluginSDK::IsMerchantTabInventoryId(inv.InventoryId) &&
                       LowerAscii(name).find("flask") == std::string::npos &&
                       LowerAscii(name).find("cursor") == std::string::npos) {
                dg.role = I18n::Tr("source_stash");
                sources.push_back({ Source::Stash, &inv, name });
            }
            m_diag.push_back(std::move(dg));
        }

        // Unnamed equipment: one item in a small grid goes to the free place its class fits.
        // Weapon swap sets: the lower id is set I, the higher set II.
        std::sort(loose.begin(), loose.end(), [](const PluginSDK::Inventory* a, const PluginSDK::Inventory* b) {
            return a->InventoryId < b->InventoryId;
        });
        if (weaponSet == 1) std::stable_partition(loose.begin(), loose.end(), [&](const PluginSDK::Inventory* inv) {
            const Slot sl = ClassFor(m_catalog.ClassOf(inv->Items.front().Path)).slot;
            return sl != Slot::MainHand && sl != Slot::OffHand;
        });
        std::array<bool, EqCount> claimedWeapon{};
        for (const PluginSDK::Inventory* inv : loose) {
            const auto& item = inv->Items.front();
            const Slot sl = ClassFor(m_catalog.ClassOf(item.Path)).slot;
            int target = -1;
            switch (sl) {
                case Slot::MainHand: target = EqMainHand; break;
                case Slot::OffHand:  target = EqOffHand; break;
                case Slot::Helm:     target = EqHelm; break;
                case Slot::Body:     target = EqBody; break;
                case Slot::Gloves:   target = EqGloves; break;
                case Slot::Boots:    target = EqBoots; break;
                case Slot::Belt:     target = EqBelt; break;
                case Slot::Amulet:   target = EqAmulet; break;
                case Slot::Ring:     target = eq[EqRing1].present ? EqRing2 : EqRing1; break;
                default: break;
            }
            if (target < 0 || eq[target].present) continue;
            if (weaponSet == 1 && (target == EqMainHand || target == EqOffHand) && !claimedWeapon[target]) {
                claimedWeapon[target] = true;   // set II: skip set I's weapon, take the next one
                bool laterExists = false;
                for (const PluginSDK::Inventory* o : loose)
                    if (o != inv && o->InventoryId > inv->InventoryId &&
                        ClassFor(m_catalog.ClassOf(o->Items.front().Path)).slot == sl)
                        laterExists = true;
                if (laterExists) continue;
            }
            eq[target].present = true;
            eq[target].inventoryId = inv->InventoryId;
            eq[target].data = ReadItem(item, now, langName);
            m_eqKnown[target] = eq[target];
            m_eqSlotKnown[target] = true;
            for (InventoryDiag& dg : m_diag)
                if (dg.id == inv->InventoryId) dg.role = std::string(I18n::Tr(EqNameKey(target))) + " *";
        }
        if (!eqIds.empty()) m_eqIds = std::move(eqIds);

        // The game fills the equipment places only while the inventory panel is open: remember
        // them from then, and keep using them (same area) while it is closed.
        // The remembered pieces keep their mods across areas (only the entity address changes),
        // so the first look at a bag in a new area is judged at once, not after the next read.
        if (panelOpen && !m_panelWasOpen) {
            m_panelOpenedAt = now;
            m_lastScan = Clock::time_point{};   // scan now: the panel just opened
        }
        m_panelWasOpen = panelOpen;
        // The game fills an equipment place only when that place is scanned (Tick) or shown;
        // what was read is kept across areas (the mods do not change, only the entity address).
        for (int i = 0; i < EqCount; ++i)
            if (m_eqSlotKnown[i]) eq[i] = m_eqKnown[i];
        LogInventoriesOnChange();

        // --- Build profile -------------------------------------------------
        Weights ones;
        ones.fill(1.f);
        ProfileInputs in;
        in.maxLife = m_maxLife;
        in.maxEs = m_maxEs;
        in.skills = m_skills;
        float defA = 0, defE = 0, defS = 0;
        for (int i = 0; i < EqCount; ++i) {
            if (!eq[i].present || !eq[i].data.valid) continue;
            const Score unit = ScoreItem(eq[i].data, m_catalog, ones);
            for (int g = 0; g < kGroupCount; ++g)
                if (g != static_cast<int>(Group::Armour) && g != static_cast<int>(Group::Evasion) &&
                    g != static_cast<int>(Group::EnergyShield))
                    in.invest[g] += unit.fractionByGroup[g];
            const DefenceRef r = DefenceRefFor(eq[i].data.cls.slot, eq[i].data.itemClass == "Foci");
            if (r.armour > 1.f) defA += unit.armour / r.armour;
            if (r.evasion > 1.f) defE += unit.evasion / r.evasion;
            if (r.es > 1.f) defS += unit.energyShield / r.es;
        }
        const float defSum = defA + defE + defS;
        if (defSum > 0.01f) {
            in.armourShare = defA / defSum;
            in.evasionShare = defE / defSum;
            in.esShare = defS / defSum;
        }
        if (eq[EqMainHand].present) {
            in.hasMainHand = true;
            in.mainHandClass = eq[EqMainHand].data.itemClass;
            in.mainHand = eq[EqMainHand].data.cls;
        }
        if (eq[EqOffHand].present) {
            in.hasOffHand = true;
            in.offHandClass = eq[EqOffHand].data.itemClass;
            in.offHand = eq[EqOffHand].data.cls;
        }
        m_profile = BuildAutoProfile(in);
        for (int g = 0; g < kGroupCount; ++g)
            m_weights[g] = m_s.overrides[g].on ? m_s.overrides[g].value : m_profile.weights[g];

        for (int i = 0; i < EqCount; ++i)
            if (eq[i].present) eq[i].score = ScoreItem(eq[i].data, m_catalog, m_weights);
        m_eq = std::move(eq);

        // --- Candidates ----------------------------------------------------
        std::vector<Entry> entries;
        for (const Pending& p : sources) {
            const PluginSDK::Inventory& inv = *p.inv;
            for (const auto& it : inv.Items) {
                if (it.IsCurrency) continue;
                const ItemData& d = ReadItem(it, now, langName);
                if (d.cls.slot == Slot::None || !d.valid) continue;
                Entry e;
                e.source = p.src;
                e.inventoryId = inv.InventoryId;
                e.inventoryName = p.name;
                e.data = d;
                e.slot = d.cls.slot;
                if (it.ScreenValid) {
                    e.onScreen = true;
                    e.x = it.ScreenX; e.y = it.ScreenY; e.w = it.ScreenW; e.h = it.ScreenH;
                } else if (inv.Grid.Valid && inv.Grid.CellSize > 0.f) {
                    e.onScreen = true;
                    e.x = inv.Grid.GridScreenX + it.SlotX * inv.Grid.CellSize;
                    e.y = inv.Grid.GridScreenY + it.SlotY * inv.Grid.CellSize;
                    e.w = it.Width * inv.Grid.CellSize;
                    e.h = it.Height * inv.Grid.CellSize;
                }
                Compare(e);
                entries.push_back(std::move(e));
            }
        }
        std::stable_sort(entries.begin(), entries.end(), [](const Entry& a, const Entry& b) {
            auto rank = [](Verdict v) {
                switch (v) {
                    case Verdict::EmptySlot: return 0;
                    case Verdict::Upgrade: return 1;
                    case Verdict::Sidegrade: return 2;
                    case Verdict::Downgrade: return 3;
                    default: return 4;
                }
            };
            if (rank(a.verdict) != rank(b.verdict)) return rank(a.verdict) < rank(b.verdict);
            return a.deltaPct > b.deltaPct;
        });
        m_entries = std::move(entries);
    }

    bool SlotsRead(const Entry& e) const {
        const auto& k = m_eqSlotKnown;
        switch (e.slot) {
            case Slot::Ring:     return k[EqRing1] && k[EqRing2];
            case Slot::MainHand: return k[EqMainHand] && (!e.data.cls.twoHanded || k[EqOffHand]);
            case Slot::OffHand:  return k[EqMainHand] && k[EqOffHand];
            case Slot::Helm:     return k[EqHelm];
            case Slot::Body:     return k[EqBody];
            case Slot::Gloves:   return k[EqGloves];
            case Slot::Boots:    return k[EqBoots];
            case Slot::Belt:     return k[EqBelt];
            case Slot::Amulet:   return k[EqAmulet];
            default:             return true;
        }
    }

    void Compare(Entry& e) {
        e.score = ScoreItem(e.data, m_catalog, m_weights);
        e.levelTooHigh = m_playerLevel > 0 && e.data.requiredLevel > m_playerLevel;
        if (!e.data.identified && m_s.skipUnidentified) {
            e.verdict = Verdict::Unidentified;
            return;
        }
        if (!SlotsRead(e)) {   // never judge against an equipment place not read yet
            e.verdict = Verdict::Pending;
            return;
        }

        float eqScore = 0.f;
        bool any = false;
        std::array<float, 4> eqRes{};
        std::string with;
        auto use = [&](int i) {
            if (!m_eq[i].present) return;
            any = true;
            eqScore += m_eq[i].score.total;
            for (int r = 0; r < 4; ++r) eqRes[r] += m_eq[i].score.res[r];
            for (const Contribution& p : m_eq[i].score.parts) e.eqGroupPoints[static_cast<int>(p.group)] += p.points;
            for (const std::string& u : m_eq[i].score.unvalued) e.wornUnvalued.push_back(u);
            if (!with.empty()) with += " + ";
            with += m_eq[i].data.name;
        };

        const Equipped& main = m_eq[EqMainHand];
        switch (e.slot) {
            case Slot::Ring: {
                const bool r1 = m_eq[EqRing1].present, r2 = m_eq[EqRing2].present;
                if (!r1 || !r2) { e.verdict = Verdict::EmptySlot; return; }
                use(m_eq[EqRing1].score.total <= m_eq[EqRing2].score.total ? EqRing1 : EqRing2);
                break;
            }
            case Slot::MainHand:
                use(EqMainHand);
                if (m_eq[EqMainHand].present && m_eq[EqMainHand].score.hasDps) e.equippedDps = m_eq[EqMainHand].score.dps;
                if (e.data.cls.twoHanded) use(EqOffHand);
                break;
            case Slot::OffHand:
                if (main.present && main.data.cls.twoHanded &&
                    !(main.data.cls.rangedWeapon && e.data.itemClass == "Quivers")) {
                    e.verdict = Verdict::NotApplicable;
                    return;
                }
                if (main.present && main.data.cls.rangedWeapon != (e.data.itemClass == "Quivers") &&
                    e.data.itemClass == "Quivers") {
                    e.verdict = Verdict::NotApplicable;
                    return;
                }
                use(EqOffHand);
                break;
            case Slot::Helm: use(EqHelm); break;
            case Slot::Body: use(EqBody); break;
            case Slot::Gloves: use(EqGloves); break;
            case Slot::Boots: use(EqBoots); break;
            case Slot::Belt: use(EqBelt); break;
            case Slot::Amulet: use(EqAmulet); break;
            default: e.verdict = Verdict::NotApplicable; return;
        }
        if (!any) { e.verdict = Verdict::EmptySlot; return; }

        e.equippedScore = eqScore;
        e.comparedWith = with;
        const float base = (std::max)(std::fabs(eqScore), 1.f);
        e.deltaPct = (e.score.total - eqScore) / base * 100.f;
        for (int r = 0; r < 4; ++r) e.resDelta[r] = e.score.res[r] - eqRes[r];
        const float eleLoss = -(std::min)(0.f, e.resDelta[kResFire]) - (std::min)(0.f, e.resDelta[kResCold]) -
                              (std::min)(0.f, e.resDelta[kResLightning]);
        e.resWarning = m_s.warnResistLoss && eleLoss >= m_s.resistLossWarn;

        if (e.deltaPct >= m_s.upgradeThreshold) e.verdict = Verdict::Upgrade;
        else if (e.deltaPct <= -m_s.downgradeThreshold) e.verdict = Verdict::Downgrade;
        else e.verdict = Verdict::Sidegrade;
    }

    // ------------------------------------------------------------------------
    // Overlay on the inventory grids
    // ------------------------------------------------------------------------
    bool ShowsOnOverlay(const Entry& e) const {
        if (!e.onScreen) return false;
        switch (e.verdict) {
            case Verdict::Upgrade:
            case Verdict::EmptySlot:
            case Verdict::Downgrade: return true;
            case Verdict::Sidegrade: return m_s.overlayNeutral;
            default: return false;
        }
    }

    bool MousePos(ImVec2& out) const {
        POINT pt;
        if (!::GetCursorPos(&pt)) return false;
        if (HWND wnd = ctx()->Game.GetGameWindow()) ::ScreenToClient(wnd, &pt);
        out = ImVec2(static_cast<float>(pt.x), static_cast<float>(pt.y));
        return true;
    }

    void DrawOverlay() {
        ImDrawList* dl = ImGui::GetBackgroundDrawList();
        if (!dl) return;
        ImVec2 mouse(-1, -1);
        const bool haveMouse = MousePos(mouse);
        const Entry* hovered = nullptr;
        const float a = m_s.overlayAlpha;

        for (const Entry& e : m_entries) {
            if (!ShowsOnOverlay(e)) continue;
            const ImVec4 c = VerdictColor(e.verdict);
            const ImVec2 p0(e.x + 1, e.y + 1), p1(e.x + e.w - 1, e.y + e.h - 1);
            dl->AddRectFilled(p0, p1, ImGui::ColorConvertFloat4ToU32(ImVec4(c.x, c.y, c.z, 0.16f * a)));
            dl->AddRect(p0, p1, ImGui::ColorConvertFloat4ToU32(ImVec4(c.x, c.y, c.z, a)), 2.f, 0, 2.f);

            if (m_s.overlayPercent) {
                std::string label;
                if (e.verdict == Verdict::EmptySlot) label = "NEW";
                else label = Fmt(e.deltaPct >= 0 ? "+%.0f%%" : "%.0f%%", e.deltaPct);
                if (e.resWarning) label += " !";
                if (e.Uncertain()) label += " ?";
                PluginUi::TextOutlined(dl, ImVec2(p0.x + 3, p0.y + 2),
                                       ImGui::ColorConvertFloat4ToU32(ImVec4(c.x, c.y, c.z, (std::min)(1.f, a + 0.15f))),
                                       label.c_str());
            }
            if (haveMouse && mouse.x >= e.x && mouse.x < e.x + e.w && mouse.y >= e.y && mouse.y < e.y + e.h)
                hovered = &e;
        }
        if (hovered) {   // the Tester tab reports the last item looked at
            m_focus = *hovered;
            m_hasFocus = true;
            m_focusFromHover = true;
        }
        if (hovered && m_s.overlayTooltip) DrawHoverPanel(*hovered, mouse);
    }

    void DrawHoverPanel(const Entry& e, const ImVec2& mouse) {
        const ImVec2 screen(static_cast<float>(ctx()->Game.GetScreenSize().Width),
                            static_cast<float>(ctx()->Game.GetScreenSize().Height));
        // Left of the cursor: the game's own tooltip opens to the right of an inventory item.
        ImVec2 pos(mouse.x - 24.f, mouse.y + 16.f);
        ImGui::SetNextWindowPos(pos, ImGuiCond_Always, ImVec2(1.f, 0.f));
        ImGui::SetNextWindowBgAlpha(0.94f);
        ImGui::SetNextWindowSizeConstraints(ImVec2(260, 0), ImVec2(460, screen.y > 0 ? screen.y * 0.8f : 900.f));
        const ImGuiWindowFlags flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoInputs |
                                       ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoFocusOnAppearing |
                                       ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoSavedSettings;
        if (ImGui::Begin("##buHover", nullptr, flags)) DrawComparison(e, 8, false);
        ImGui::End();
    }

    // ------------------------------------------------------------------------
    // The comparison block (hover panel and the Results tab)
    // ------------------------------------------------------------------------
    void DrawComparison(const Entry& e, int maxRows, bool showMods) {
        const ImVec4 c = VerdictColor(e.verdict);
        ImGui::TextColored(c, "%s", I18n::Tr(VerdictKey(e.verdict)));
        if (e.verdict == Verdict::Upgrade || e.verdict == Verdict::Downgrade || e.verdict == Verdict::Sidegrade) {
            ImGui::SameLine();
            ImGui::TextColored(c, "%s", Fmt(e.deltaPct >= 0 ? "+%.1f%%" : "%.1f%%", e.deltaPct).c_str());
        }
        ImGui::TextUnformatted(e.data.name.c_str());
        ImGui::TextDisabled("%s", I18n::TrF("cmp_slot_score", { { "slot", I18n::Tr(SlotNameKey(e.slot)) },
                                                                  { "score", Fmt("%.0f", e.score.total) } }).c_str());
        if (!e.comparedWith.empty())
            ImGui::TextDisabled("%s", I18n::TrF("cmp_vs", { { "item", e.comparedWith },
                                                            { "score", Fmt("%.0f", e.equippedScore) } }).c_str());
        if (e.levelTooHigh)
            ImGui::TextColored(ImVec4(1.f, 0.6f, 0.2f, 1.f), "%s",
                               I18n::TrF("cmp_level", { { "level", Fmt("%.0f", e.data.requiredLevel) } }).c_str());
        if (e.data.corrupted) ImGui::TextColored(ImVec4(0.9f, 0.3f, 0.3f, 1.f), "%s", I18n::Tr("cmp_corrupted"));
        DrawUnvalued(I18n::Key("cmp_unvalued_this"), e.score.unvalued);
        DrawUnvalued(I18n::Key("cmp_unvalued_worn"), e.wornUnvalued);
        if (e.score.hasDps) {
            ImGui::TextUnformatted(I18n::TrF("cmp_dps", { { "dps", Fmt("%.1f", e.score.dps) },
                                                          { "phys", Fmt("%.1f", e.score.physDps) },
                                                          { "ele", Fmt("%.1f", e.score.eleDps) },
                                                          { "aps", Fmt("%.2f", e.score.aps) },
                                                          { "crit", Fmt("%.1f", e.score.crit) } }).c_str());
            if (e.equippedDps >= 0.f) {
                const float d = e.score.dps - e.equippedDps;
                ImGui::TextColored(d >= 0 ? ImVec4(0.6f, 0.95f, 0.6f, 1.f) : ImVec4(1.f, 0.5f, 0.5f, 1.f), "%s",
                                   I18n::TrF("cmp_dps_vs", { { "dps", Fmt("%.1f", e.equippedDps) },
                                                             { "delta", Fmt("%+.1f", d) } }).c_str());
            }
        }

        if (!e.comparedWith.empty()) {
            const char* names[4] = { I18n::Tr("res_fire"), I18n::Tr("res_cold"), I18n::Tr("res_lightning"), I18n::Tr("res_chaos") };
            std::string line;
            for (int r = 0; r < 4; ++r) {
                if (std::fabs(e.resDelta[r]) < 0.5f) continue;
                if (!line.empty()) line += "  ";
                line += names[r];
                line += Fmt(e.resDelta[r] >= 0 ? " +%.0f%%" : " %.0f%%", e.resDelta[r]);
            }
            if (!line.empty()) {
                ImGui::TextColored(e.resWarning ? ImVec4(1.f, 0.4f, 0.3f, 1.f) : ImVec4(0.75f, 0.75f, 0.75f, 1.f), "%s",
                                   I18n::TrF("cmp_res", { { "list", line } }).c_str());
            }
        }

        ImGui::Separator();
        const bool compared = !e.comparedWith.empty();
        if (compared) DrawGroupDiff(e, maxRows);
        if (!compared || showMods) {
            if (compared) {
                ImGui::Spacing();
                ImGui::TextDisabled("%s", I18n::Tr("cmp_mods_header"));
            }
            DrawItemParts(e, compared ? 40 : maxRows);
        }
    }

    // Mods counted as 0 because the plugin cannot value them: the verdict ignores them, so say so.
    void DrawUnvalued(const char* key, const std::vector<std::string>& mods) {
        if (mods.empty()) return;
        std::string list;
        for (size_t i = 0; i < mods.size() && i < 3; ++i) list += (i ? "; " : "") + mods[i];
        if (mods.size() > 3) list += "; ...";
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.f, 0.72f, 0.25f, 1.f));
        ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + ImGui::GetFontSize() * 26.f);
        ImGui::TextWrapped("%s", I18n::TrF(key, { { "count", std::to_string(mods.size()) }, { "list", list } }).c_str());
        ImGui::PopTextWrapPos();
        ImGui::PopStyleColor();
    }

    // What changes, stat group by stat group, when this item replaces the worn one(s): the
    // points the candidate brings, the points the worn item brings, and the difference.
    void DrawGroupDiff(const Entry& e, int maxRows) {
        struct Row { int g; float mine, worn; };
        std::array<float, kGroupCount> mine{};
        for (const Contribution& p : e.score.parts) mine[static_cast<int>(p.group)] += p.points;
        std::vector<Row> rows;
        for (int g = 0; g < kGroupCount; ++g)
            if (g != static_cast<int>(Group::Other) && (std::fabs(mine[g]) >= 0.5f || std::fabs(e.eqGroupPoints[g]) >= 0.5f))
                rows.push_back({ g, mine[g], e.eqGroupPoints[g] });
        std::sort(rows.begin(), rows.end(), [](const Row& a, const Row& b) {
            return std::fabs(a.mine - a.worn) > std::fabs(b.mine - b.worn);
        });
        if (ImGui::BeginTable("##diff", 4, ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_NoSavedSettings)) {
            ImGui::TableSetupColumn(I18n::Tr("cmp_col_stat"), ImGuiTableColumnFlags_WidthStretch, 4.f);
            ImGui::TableSetupColumn(I18n::Tr("cmp_col_this"), ImGuiTableColumnFlags_WidthFixed);
            ImGui::TableSetupColumn(I18n::Tr("cmp_col_worn"), ImGuiTableColumnFlags_WidthFixed);
            ImGui::TableSetupColumn(I18n::Tr("cmp_col_delta"), ImGuiTableColumnFlags_WidthFixed);
            ImGui::TableHeadersRow();
            int shown = 0;
            for (const Row& r : rows) {
                if (shown++ >= maxRows) break;
                const float d = r.mine - r.worn;
                ImGui::TableNextRow();
                ImGui::TableSetColumnIndex(0);
                ImGui::TextUnformatted(I18n::Tr(Groups()[r.g].nameKey));
                ImGui::TableSetColumnIndex(1);
                ImGui::TextDisabled("%s", Fmt("%.0f", r.mine).c_str());
                ImGui::TableSetColumnIndex(2);
                ImGui::TextDisabled("%s", Fmt("%.0f", r.worn).c_str());
                ImGui::TableSetColumnIndex(3);
                if (std::fabs(d) < 0.5f) ImGui::TextDisabled("0");
                else ImGui::TextColored(d > 0 ? ImVec4(0.45f, 0.95f, 0.45f, 1.f) : ImVec4(1.f, 0.42f, 0.38f, 1.f), "%s",
                                        Fmt("%+.0f", d).c_str());
            }
            ImGui::EndTable();
        }
    }

    // The candidate's own mods: each one's points and how close it rolled to the best roll.
    void DrawItemParts(const Entry& e, int maxParts) {
        int shown = 0;
        if (ImGui::BeginTable("##parts", 3, ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_NoSavedSettings)) {
            ImGui::TableSetupColumn("mod", ImGuiTableColumnFlags_WidthStretch, 4.f);
            ImGui::TableSetupColumn("pts", ImGuiTableColumnFlags_WidthFixed);
            ImGui::TableSetupColumn("roll", ImGuiTableColumnFlags_WidthFixed);
            for (const Contribution& p : e.score.parts) {
                if (shown >= maxParts) break;
                ImGui::TableNextRow();
                ImGui::TableSetColumnIndex(0);
                const bool ignored = p.group == Group::Other || std::fabs(p.points) < 0.05f;
                if (ignored) ImGui::TextDisabled("%s", p.label.c_str());
                else ImGui::TextUnformatted(p.label.c_str());
                ImGui::TableSetColumnIndex(1);
                if (!ignored) ImGui::TextDisabled("%s", Fmt("%+.0f", p.points).c_str());
                ImGui::TableSetColumnIndex(2);
                if (p.group != Group::Other) ImGui::TextDisabled("%s", Fmt("%.0f%%", p.fraction * 100.f).c_str());
                ++shown;
            }
            ImGui::EndTable();
        }
    }

    // ------------------------------------------------------------------------
    // Main window
    // ------------------------------------------------------------------------
    void DrawWindow(bool inGame) {
        if (!m_catalog.Ready()) {
            if (m_catalog.Failed())
                ImGui::TextColored(ImVec4(1, 0.4f, 0.3f, 1), "%s",
                                   I18n::TrF("catalog_failed", { { "error", m_catalog.Error() } }).c_str());
            else
                ImGui::TextDisabled("%s", I18n::Tr("catalog_loading"));
        }
        if (!inGame) {
            ImGui::TextColored(ImVec4(1, 1, 0.3f, 1), "%s", I18n::Tr("window_not_in_game"));
            return;
        }
        if (ImGui::BeginTabBar("##buTabs")) {
            if (ImGui::BeginTabItem(I18n::TrId("tab_results"))) { DrawResults(); ImGui::EndTabItem(); }
            if (ImGui::BeginTabItem(I18n::TrId("tab_equipped"))) { DrawEquipped(); ImGui::EndTabItem(); }
            if (ImGui::BeginTabItem(I18n::TrId("tab_build"))) { DrawBuild(); ImGui::EndTabItem(); }
            if (ImGui::BeginTabItem(I18n::TrId("tab_weights"))) { DrawWeights(); ImGui::EndTabItem(); }
            if (ImGui::BeginTabItem(I18n::TrId("tab_tester"))) { DrawTester(); ImGui::EndTabItem(); }
            if (ImGui::BeginTabItem(I18n::TrId("tab_diagnostics"))) { DrawDiagnostics(); ImGui::EndTabItem(); }
            ImGui::EndTabBar();
        }
    }

    void DrawResults() {
        int ups = 0, downs = 0;
        for (const Entry& e : m_entries) {
            if (e.verdict == Verdict::Upgrade || e.verdict == Verdict::EmptySlot) ++ups;
            else if (e.verdict == Verdict::Downgrade) ++downs;
        }
        ImGui::TextUnformatted(I18n::TrF("results_summary", { { "total", std::to_string(m_entries.size()) },
                                                              { "up", std::to_string(ups) },
                                                              { "down", std::to_string(downs) } }).c_str());
        ImGui::SameLine();
        if (ImGui::Checkbox(I18n::TrId("results_only_upgrades"), &m_s.onlyUpgrades)) m_s.Save(DirectoryPath());
        if (m_entries.empty()) {
            ImGui::TextDisabled("%s", I18n::Tr("results_empty"));
            return;
        }

        const ImGuiTableFlags tf = ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_ScrollY |
                                   ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_Resizable;
        const float listH = m_selected >= 0 ? ImGui::GetContentRegionAvail().y * 0.5f : 0.f;
        if (ImGui::BeginTable("##results", 5, tf, ImVec2(0, listH))) {
            ImGui::TableSetupScrollFreeze(0, 1);
            ImGui::TableSetupColumn(I18n::Tr("col_verdict"), ImGuiTableColumnFlags_WidthFixed);
            ImGui::TableSetupColumn(I18n::Tr("col_item"), ImGuiTableColumnFlags_WidthStretch, 3.f);
            ImGui::TableSetupColumn(I18n::Tr("col_slot"), ImGuiTableColumnFlags_WidthStretch, 1.2f);
            ImGui::TableSetupColumn(I18n::Tr("col_where"), ImGuiTableColumnFlags_WidthStretch, 1.f);
            ImGui::TableSetupColumn(I18n::Tr("col_score"), ImGuiTableColumnFlags_WidthFixed);
            ImGui::TableHeadersRow();
            for (int i = 0; i < static_cast<int>(m_entries.size()); ++i) {
                const Entry& e = m_entries[i];
                if (m_s.onlyUpgrades && e.verdict != Verdict::Upgrade && e.verdict != Verdict::EmptySlot) continue;
                ImGui::TableNextRow();
                ImGui::TableSetColumnIndex(0);
                const ImVec4 c = VerdictColor(e.verdict);
                std::string v;
                if (e.verdict == Verdict::Upgrade || e.verdict == Verdict::Downgrade || e.verdict == Verdict::Sidegrade)
                    v = Fmt(e.deltaPct >= 0 ? "+%.0f%%" : "%.0f%%", e.deltaPct);
                else v = I18n::Tr(VerdictKey(e.verdict));
                if (e.resWarning) v += " !";
                if (e.Uncertain()) v += " ?";
                ImGui::PushID(i);
                ImGui::PushStyleColor(ImGuiCol_Text, c);
                if (ImGui::Selectable(v.c_str(), m_selected == i, ImGuiSelectableFlags_SpanAllColumns)) {
                    m_selected = (m_selected == i) ? -1 : i;
                    if (m_selected >= 0) {
                        m_focus = e;
                        m_hasFocus = true;
                        m_focusFromHover = false;
                    }
                }
                ImGui::PopStyleColor();
                ImGui::PopID();
                ImGui::TableSetColumnIndex(1);
                ImGui::TextUnformatted(e.data.name.c_str());
                ImGui::TableSetColumnIndex(2);
                ImGui::TextUnformatted(I18n::Tr(SlotNameKey(e.slot)));
                ImGui::TableSetColumnIndex(3);
                ImGui::TextDisabled("%s", I18n::Tr(SourceKey(e.source)));
                ImGui::TableSetColumnIndex(4);
                ImGui::TextUnformatted(Fmt("%.0f", e.score.total).c_str());
            }
            ImGui::EndTable();
        }
        if (m_selected >= static_cast<int>(m_entries.size())) m_selected = -1;
        if (m_selected >= 0) {
            ImGui::Separator();
            ImGui::BeginChild("##detail", ImVec2(0, 0));
            DrawComparison(m_entries[m_selected], 40, true);
            ImGui::EndChild();
        }
    }

    void DrawEquipped() {
        if (ImGui::BeginTable("##eq", 3, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_SizingStretchProp)) {
            ImGui::TableSetupColumn(I18n::Tr("col_slot"), ImGuiTableColumnFlags_WidthStretch, 1.f);
            ImGui::TableSetupColumn(I18n::Tr("col_item"), ImGuiTableColumnFlags_WidthStretch, 2.5f);
            ImGui::TableSetupColumn(I18n::Tr("col_score"), ImGuiTableColumnFlags_WidthFixed);
            ImGui::TableHeadersRow();
            for (int i = 0; i < EqCount; ++i) {
                const Equipped& q = m_eq[i];
                ImGui::TableNextRow();
                ImGui::TableSetColumnIndex(0);
                ImGui::TextUnformatted(I18n::Tr(EqNameKey(i)));
                ImGui::TableSetColumnIndex(1);
                if (!q.present) { ImGui::TextDisabled("%s", I18n::Tr("eq_empty")); continue; }
                ImGui::PushID(i);
                if (ImGui::TreeNodeEx("##eqitem", ImGuiTreeNodeFlags_SpanAvailWidth, "%s", q.data.name.c_str())) {
                    for (const Contribution& p : q.score.parts) {
                        if (p.group == Group::Other) ImGui::TextDisabled("%s", p.label.c_str());
                        else ImGui::TextUnformatted((p.label + "  " + Fmt("(%+.0f)", p.points)).c_str());
                    }
                    ImGui::TreePop();
                }
                ImGui::PopID();
                ImGui::TableSetColumnIndex(2);
                ImGui::TextUnformatted(Fmt("%.0f", q.score.total).c_str());
            }
            ImGui::EndTable();
        }
    }

    void DrawBuild() {
        const Profile& p = m_profile;
        ImGui::TextUnformatted(I18n::Tr("build_auto_intro"));
        ImGui::Spacing();

        std::string arche;
        auto addArche = [&](const char* key, float v) {
            if (v <= 0.f) return;
            if (!arche.empty()) arche += " / ";
            arche += I18n::Tr(key);
            if (v < 1.f) arche += Fmt(" (%.0f%%)", v * 100.f);
        };
        addArche(I18n::Key("arch_spell"), p.spell);
        addArche(I18n::Key("arch_attack"), p.attack);
        addArche(I18n::Key("arch_minion"), p.minion);
        if (p.ranged > 0.f) addArche(I18n::Key("arch_ranged"), p.ranged);
        ImGui::BulletText("%s", I18n::TrF("build_archetype", { { "value", arche.empty() ? "-" : arche } }).c_str());
        ImGui::BulletText("%s", I18n::TrF("build_weapon", { { "value", p.weaponClass.empty() ? "-" : p.weaponClass } }).c_str());

        std::string elems;
        if (p.elementKnown) {
            for (int i = 0; i < kElementCount; ++i) {
                if (p.element[i] < 0.05f) continue;
                if (!elems.empty()) elems += ", ";
                elems += I18n::Tr(ElementKey(i));
                elems += Fmt(" %.0f%%", p.element[i] * 100.f);
            }
        }
        ImGui::BulletText("%s", I18n::TrF("build_elements", { { "value", elems.empty() ? I18n::Tr("build_unknown") : elems } }).c_str());
        ImGui::BulletText("%s", I18n::TrF("build_defence", { { "life", std::to_string(m_maxLife) },
                                                             { "es", std::to_string(m_maxEs) },
                                                             { "ratio", Fmt("%.0f", p.esRatio * 100.f) } }).c_str());
        ImGui::BulletText("%s", I18n::TrF("build_level", { { "level", std::to_string(m_playerLevel) } }).c_str());

        ImGui::Spacing();
        ImGui::TextUnformatted(I18n::Tr("build_skills"));
        if (m_skills.empty()) ImGui::TextDisabled("%s", I18n::Tr("build_no_skills"));
        for (const SkillTag& t : m_skills) {
            std::string tags;
            if (t.known) {
                for (const std::string& n : t.tagNames) tags += (tags.empty() ? "" : ", ") + n;
            } else {
                if (t.element >= 0) tags += I18n::Tr(ElementKey(t.element));
                if (t.minion) tags += (tags.empty() ? "" : ", ") + std::string(I18n::Tr("arch_minion"));
                if (t.attack) tags += (tags.empty() ? "" : ", ") + std::string(I18n::Tr("arch_attack"));
            }
            const std::string& shown = t.gemName.empty() ? t.name : t.gemName;
            if (tags.empty()) ImGui::BulletText("%s", shown.c_str());
            else ImGui::BulletText("%s  [%s]", shown.c_str(), tags.c_str());
            if (!t.known) {
                ImGui::SameLine();
                ImGui::TextDisabled("%s", I18n::Tr("build_skill_guess"));
            }
        }

        ImGui::Spacing();
        ImGui::TextUnformatted(I18n::Tr("build_top_weights"));
        std::vector<int> order(kGroupCount);
        for (int i = 0; i < kGroupCount; ++i) order[i] = i;
        std::sort(order.begin(), order.end(), [&](int a, int b) { return m_weights[a] > m_weights[b]; });
        for (int k = 0; k < 12 && k < kGroupCount; ++k) {
            const int g = order[k];
            if (m_weights[g] <= 0.f) break;
            ImGui::BulletText("%s  %s%s", I18n::Tr(Groups()[g].nameKey), Fmt("%.1f", m_weights[g]).c_str(),
                              m_s.overrides[g].on ? " *" : "");
        }
    }

    void DrawWeights() {
        ImGui::TextWrapped("%s", I18n::Tr("weights_intro"));
        if (PluginUi::SubtleButton(I18n::TrId("weights_reset_all"))) {
            for (auto& o : m_s.overrides) o.on = false;
            m_s.Save(DirectoryPath());
            m_forceAnalyze = true;
        }
        ImGui::SameLine();
        if (PluginUi::SubtleButton(I18n::TrId("weights_freeze"))) {
            for (int g = 0; g < kGroupCount; ++g) {
                m_s.overrides[g].on = true;
                m_s.overrides[g].value = m_weights[g];
            }
            m_s.Save(DirectoryPath());
            m_forceAnalyze = true;
        }
        PluginUi::Tip(I18n::Tr("weights_freeze_tip"));

        bool changed = false;
        if (ImGui::BeginTable("##weights", 4, ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY | ImGuiTableFlags_SizingStretchProp)) {
            ImGui::TableSetupScrollFreeze(0, 1);
            ImGui::TableSetupColumn(I18n::Tr("col_group"), ImGuiTableColumnFlags_WidthStretch, 2.f);
            ImGui::TableSetupColumn(I18n::Tr("col_auto"), ImGuiTableColumnFlags_WidthFixed);
            ImGui::TableSetupColumn(I18n::Tr("col_manual"), ImGuiTableColumnFlags_WidthFixed);
            ImGui::TableSetupColumn(I18n::Tr("col_weight"), ImGuiTableColumnFlags_WidthStretch, 2.f);
            ImGui::TableHeadersRow();
            Category last = Category::Ignored;
            bool first = true;
            for (int g = 0; g < kGroupCount; ++g) {
                const GroupInfo& gi = Groups()[g];
                if (gi.category == Category::Ignored) continue;
                if (first || gi.category != last) {
                    ImGui::TableNextRow();
                    ImGui::TableSetColumnIndex(0);
                    ImGui::TextColored(PluginUi::Colors().Accent, "%s", I18n::Tr(CategoryKey(gi.category)));
                    last = gi.category;
                    first = false;
                }
                ImGui::TableNextRow();
                ImGui::PushID(g);
                ImGui::TableSetColumnIndex(0);
                ImGui::TextUnformatted(I18n::Tr(gi.nameKey));
                ImGui::TableSetColumnIndex(1);
                ImGui::TextDisabled("%s", Fmt("%.1f", m_profile.weights[g]).c_str());
                ImGui::TableSetColumnIndex(2);
                WeightOverride& o = m_s.overrides[g];
                if (ImGui::Checkbox("##on", &o.on)) {
                    if (o.on) o.value = m_profile.weights[g];
                    changed = true;
                }
                ImGui::TableSetColumnIndex(3);
                ImGui::SetNextItemWidth(-FLT_MIN);
                ImGui::BeginDisabled(!o.on);
                float v = o.on ? o.value : m_profile.weights[g];
                if (ImGui::SliderFloat("##w", &v, 0.f, 10.f, "%.1f", ImGuiSliderFlags_AlwaysClamp) && o.on) {
                    o.value = v;
                    changed = true;
                }
                ImGui::EndDisabled();
                ImGui::PopID();
            }
            ImGui::EndTable();
        }
        if (changed) {
            m_s.Save(DirectoryPath());
            m_forceAnalyze = true;
        }
    }

    // ------------------------------------------------------------------------
    // Tester tab: one report with everything a bug needs, as Markdown for a
    // GitHub issue (the tester_report issue form). No character or account name.
    // ------------------------------------------------------------------------
    struct TesterCheck { const char* labelKey; const char* id; };
    static constexpr TesterCheck kTesterChecks[Settings::kTesterChecks] = {
        { I18n::Key("tester_check_equipped"), "equipped_detected" },
        { I18n::Key("tester_check_build"), "build_detection" },
        { I18n::Key("tester_check_backpack"), "backpack_verdicts" },
        { I18n::Key("tester_check_overlay"), "overlay_cells" },
        { I18n::Key("tester_check_hover"), "hover_panel" },
        { I18n::Key("tester_check_stash"), "stash_tab" },
        { I18n::Key("tester_check_vendor"), "vendor_window" },
        { I18n::Key("tester_check_dps"), "weapon_dps" },
        { I18n::Key("tester_check_area"), "area_change" },
        { I18n::Key("tester_check_speed"), "first_open_speed" },
        { I18n::Key("tester_check_weights"), "manual_weights" },
        { I18n::Key("tester_check_language"), "non_english_client" },
    };
    static constexpr const char* kReportTypes[] = {
        I18n::Key("tester_type_bug"), I18n::Key("tester_type_verdict"), I18n::Key("tester_type_build"),
        I18n::Key("tester_type_perf"), I18n::Key("tester_type_checklist"), I18n::Key("tester_type_idea"),
    };
    static constexpr const char* kReportTypeIds[] = { "bug", "wrong-verdict", "build-detection", "performance",
                                                      "checklist", "feature-idea" };

    static std::string Md(const std::string& s) {   // keep table cells on one line
        std::string o;
        for (char c : s) {
            if (c == '|') o += "\\|";
            else if (c == '\n' || c == '\r') o += ' ';
            else o += c;
        }
        return o;
    }

    void AppendItem(std::string& t, const ItemData& d, const Score& sc) {
        char line[640];
        snprintf(line, sizeof(line), "- **%s** (%s, base `%s`, ilvl %d, req %d)%s%s — score **%.1f**\n", d.name.c_str(),
                 d.itemClass.empty() ? "?" : d.itemClass.c_str(), d.baseName.c_str(), d.itemLevel, d.requiredLevel,
                 d.corrupted ? ", corrupted" : "", d.identified ? "" : ", unidentified", sc.total);
        t += line;
        snprintf(line, sizeof(line), "  - poe2db base: %s · armour %d · evasion %d · ES %d", d.baseInfo ? "yes" : "no",
                 d.base.Armour, d.base.Evasion, d.base.EnergyShield);
        t += line;
        if (sc.hasDps) {
            snprintf(line, sizeof(line), " · DPS %.1f (phys %.1f / ele %.1f, %.2f aps, crit %.1f%%)", sc.dps, sc.physDps,
                     sc.eleDps, sc.aps, sc.crit);
            t += line;
        }
        t += "\n";
        for (const ModLine& m : d.mods) {
            snprintf(line, sizeof(line), "  - mod kind=%d `%s` `%s` %g/%g — %s\n", static_cast<int>(m.kind),
                     m.modId.empty() ? "-" : m.modId.c_str(), m.statKey.c_str(), m.v0, m.v1, m.text.c_str());
            t += line;
        }
        if (!d.unexplained.empty()) {
            t += "  - unexplained aggregated stats:";
            for (const auto& [id, v] : d.unexplained) t += " #" + std::to_string(id) + "=" + std::to_string(v);
            t += "\n";
        }
    }

    void AppendBreakdown(std::string& t, const Entry& e) {
        char line[640];
        snprintf(line, sizeof(line), "- verdict **%s**, delta %+.1f%%, score %.1f vs %.1f (%s), source %s, slot %s\n",
                 I18n::Tr(VerdictKey(e.verdict)), e.deltaPct, e.score.total, e.equippedScore,
                 e.comparedWith.empty() ? "-" : e.comparedWith.c_str(), kSourceIds[static_cast<int>(e.source)],
                 I18n::Tr(SlotNameKey(e.slot)));
        t += line;
        snprintf(line, sizeof(line), "- resistance change: fire %+.0f, cold %+.0f, lightning %+.0f, chaos %+.0f%s\n",
                 e.resDelta[0], e.resDelta[1], e.resDelta[2], e.resDelta[3], e.resWarning ? " (warning)" : "");
        t += line;
        for (const std::string& u : e.score.unvalued) t += "- unvalued (this item): " + u + "\n";
        for (const std::string& u : e.wornUnvalued) t += "- unvalued (worn item): " + u + "\n";
        if (!e.comparedWith.empty()) {
            std::array<float, kGroupCount> mine{};
            for (const Contribution& p : e.score.parts) mine[static_cast<int>(p.group)] += p.points;
            t += "\n| Group | This | Worn | Change |\n|---|---:|---:|---:|\n";
            for (int g = 0; g < kGroupCount; ++g) {
                if (g == static_cast<int>(Group::Other) || (std::fabs(mine[g]) < 0.5f && std::fabs(e.eqGroupPoints[g]) < 0.5f)) continue;
                snprintf(line, sizeof(line), "| %s | %.1f | %.1f | %+.1f |\n", Groups()[g].id, mine[g], e.eqGroupPoints[g],
                         mine[g] - e.eqGroupPoints[g]);
                t += line;
            }
        }
        t += "\n| Stat | Group | Value | % of best roll | Points |\n|---|---|---:|---:|---:|\n";
        for (const Contribution& p : e.score.parts) {
            snprintf(line, sizeof(line), "| %s | %s | %g | %.0f%% | %+.1f |\n", Md(p.label).c_str(), Groups()[static_cast<int>(p.group)].id,
                     p.value, p.fraction * 100.f, p.points);
            t += line;
        }
    }
    static constexpr const char* kSourceIds[] = { "backpack", "stash", "vendor" };

    std::string BuildReport() {
        std::string t;
        t.reserve(32768);
        char line[640];
        const PluginInfoAbi* info = PluginSDK_GetInfo();
        const PluginSDK::GameLanguageInfo lang = ctx()->Lang.GameLanguage();
        const int type = std::clamp(m_tType, 0, static_cast<int>(std::size(kReportTypeIds)) - 1);

        t += "## Build Upgrade — tester report\n\n";
        t += "**Type:** `" + std::string(kReportTypeIds[type]) + "`  \n";
        t += "**Title:** " + (m_tTitle.empty() ? std::string("(none)") : m_tTitle) + "\n\n";
        t += "### What happened\n" + (m_tDesc.empty() ? std::string("_(not filled in)_") : m_tDesc) + "\n\n";
        t += "### What was expected\n" + (m_tExpected.empty() ? std::string("_(not filled in)_") : m_tExpected) + "\n\n";

        t += "### Test checklist\n| Check | Result |\n|---|---|\n";
        static const char* kStates[] = { "not tested", "works", "PROBLEM" };
        for (int i = 0; i < Settings::kTesterChecks; ++i)
            t += "| `" + std::string(kTesterChecks[i].id) + "` | " + kStates[std::clamp(m_s.testerChecks[i], 0, 2)] + " |\n";

        t += "\n### Environment\n";
        snprintf(line, sizeof(line),
                 "- plugin %s (SDK v%d, ImGui %d)\n- program language `%s`, game language `%s` (%s)\n"
                 "- screen %.0fx%.0f, overlay mode %s\n- mod catalog: %d files, %d mods, %d bases\n"
                 "- poe2db data %s: %d bases, %d gems, %d uniques\n- learned stat ids %d/%d, armour/evasion order %d\n",
                 info ? info->version : "?", info ? info->sdk_version : 0, info ? info->imgui_version_num : 0,
                 I18n::Language(), lang.gameCode.c_str(), lang.known ? "detected" : "not detected",
                 ctx()->Game.GetScreenSize().Width, ctx()->Game.GetScreenSize().Height,
                 ctx()->Game.IsOverlayMode() ? "on" : "off", m_catalog.FileCount(), m_catalog.ModCount(),
                 m_catalog.BaseCount(), m_catalog.DbGenerated().c_str(), m_catalog.DbBaseCount(), m_catalog.DbGemCount(),
                 m_catalog.DbUniqueCount(), m_learner.TrustedCount(), m_learner.KnownCount(), m_defSwap);
        t += line;
        snprintf(line, sizeof(line),
                 "- settings: upgrade ≥ %.0f%%, downgrade ≤ -%.0f%%, stash %d, vendor %d, skip unidentified %d, "
                 "res warning %d (%.0f%%), overlay %d\n",
                 m_s.upgradeThreshold, m_s.downgradeThreshold, m_s.scanStash, m_s.scanShop, m_s.skipUnidentified,
                 m_s.warnResistLoss, m_s.resistLossWarn, m_s.overlayEnabled);
        t += line;

        t += "\n### Character (read by the plugin)\n";
        const Profile& p = m_profile;
        snprintf(line, sizeof(line),
                 "- level %d, life %d, energy shield %d (%.0f%% ES)\n- archetype: spell %.2f, attack %.2f, minion %.2f, ranged %.2f\n"
                 "- weapon class: %s\n- elements: fire %.0f%%, cold %.0f%%, lightning %.0f%%, chaos %.0f%%, physical %.0f%%%s\n",
                 m_playerLevel, m_maxLife, m_maxEs, p.esRatio * 100.f, p.spell, p.attack, p.minion, p.ranged,
                 p.weaponClass.empty() ? "-" : p.weaponClass.c_str(), p.element[kFire] * 100.f, p.element[kCold] * 100.f,
                 p.element[kLightning] * 100.f, p.element[kChaos] * 100.f, p.element[kPhysical] * 100.f,
                 p.elementKnown ? "" : " (unknown)");
        t += line;
        t += "- skills on the bar:\n";
        for (const SkillTag& sk : m_skills) {
            std::string tags;
            for (const std::string& n : sk.tagNames) tags += (tags.empty() ? "" : ", ") + n;
            t += "  - `" + sk.name + "` → " + (sk.gemName.empty() ? std::string("? (guessed)") : sk.gemName) +
                 (tags.empty() ? "" : " [" + tags + "]") + "\n";
        }

        t += "\n<details><summary>Weights (auto / used)</summary>\n\n| Group | Auto | Used | Manual |\n|---|---:|---:|:-:|\n";
        for (int g = 0; g < kGroupCount; ++g) {
            if (m_weights[g] <= 0.f && m_profile.weights[g] <= 0.f) continue;
            snprintf(line, sizeof(line), "| %s | %.1f | %.1f | %s |\n", Groups()[g].id, m_profile.weights[g], m_weights[g],
                     m_s.overrides[g].on ? "yes" : "");
            t += line;
        }
        t += "\n</details>\n";

        if (m_hasFocus) {
            t += "\n### Item in focus (" + std::string(m_focusFromHover ? "last hovered" : "selected in Results") + ")\n";
            AppendItem(t, m_focus.data, m_focus.score);
            AppendBreakdown(t, m_focus);
        }

        t += "\n<details><summary>Equipped items</summary>\n\n";
        for (int i = 0; i < EqCount; ++i) {
            t += "**" + std::string(I18n::Tr(EqNameKey(i))) + "**" + (m_eqSlotKnown[i] ? "" : " _(not read yet)_") + "\n";
            if (m_eq[i].present) AppendItem(t, m_eq[i].data, m_eq[i].score);
            else t += "- (empty)\n";
        }
        t += "\n</details>\n";

        t += "\n<details><summary>Results (" + std::to_string(m_entries.size()) + " items)</summary>\n\n"
             "| Verdict | Delta | Item | Slot | Where | Score |\n|---|---:|---|---|---|---:|\n";
        int n = 0;
        for (const Entry& e : m_entries) {
            if (++n > 80) { t += "| … | | | | | |\n"; break; }
            snprintf(line, sizeof(line), "| %s | %+.0f%% | %s | %s | %s | %.0f |\n", I18n::Tr(VerdictKey(e.verdict)), e.deltaPct,
                     Md(e.data.name).c_str(), I18n::Tr(SlotNameKey(e.slot)), kSourceIds[static_cast<int>(e.source)],
                     e.score.total);
            t += line;
        }
        t += "\n</details>\n";

        t += "\n<details><summary>Inventories in use</summary>\n\n```\n";
        for (const InventoryDiag& d : m_diag) {
            if (d.items == 0 && d.role == "-") continue;
            snprintf(line, sizeof(line), "%d %s items=%d boxes=%dx%d grid=%d role=%s first=%s\n", d.id, d.name.c_str(), d.items,
                     d.boxesX, d.boxesY, d.gridValid ? 1 : 0, d.role.c_str(), d.firstItem.c_str());
            t += line;
        }
        t += "```\n\n</details>\n";
        if (t.size() > 60000) t.resize(60000), t += "\n\n_(report cut to fit a GitHub issue)_\n";
        return t;
    }

    std::filesystem::path SaveReport(const std::string& text) {
        const std::time_t now = std::time(nullptr);
        std::tm tm{};
        localtime_s(&tm, &now);
        char name[64];
        std::strftime(name, sizeof(name), "report-%Y%m%d-%H%M%S.md", &tm);
        std::filesystem::path dir = DirectoryPath() / "reports";
        std::error_code ec;
        std::filesystem::create_directories(dir, ec);
        std::ofstream out(dir / name, std::ios::binary | std::ios::trunc);
        out << text;
        return dir / name;
    }

    static void OpenExternal(const std::wstring& target) {
        ::ShellExecuteW(nullptr, L"open", target.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    }

    void DrawTester() {
        using namespace PluginUi;
        ImGui::TextWrapped("%s", I18n::Tr("tester_intro"));
        ImGui::TextDisabled("%s", I18n::Tr("tester_privacy"));
        ImGui::Spacing();

        const char* typeLabel = I18n::Tr("tester_type");
        const char* titleLabel = I18n::Tr("tester_title");
        const LabelColumn col({ typeLabel, titleLabel });
        col.Row(typeLabel);
        const char* types[std::size(kReportTypes)];
        for (size_t i = 0; i < std::size(kReportTypes); ++i) types[i] = I18n::Tr(kReportTypes[i]);
        Combo("##ttype", m_tType, types, static_cast<int>(std::size(kReportTypes)));
        col.Row(titleLabel);
        InputString("##ttitle", I18n::Tr("tester_title_hint"), m_tTitle);
        ImGui::TextUnformatted(I18n::Tr("tester_desc"));
        InputStringMultiline("##tdesc", m_tDesc, ImVec2(-FLT_MIN, ImGui::GetTextLineHeight() * 4.f));
        ImGui::TextUnformatted(I18n::Tr("tester_expected"));
        InputStringMultiline("##texp", m_tExpected, ImVec2(-FLT_MIN, ImGui::GetTextLineHeight() * 3.f));

        ImGui::Spacing();
        if (m_hasFocus)
            ImGui::TextUnformatted(I18n::TrF(m_focusFromHover ? I18n::Key("tester_focus_hover") : I18n::Key("tester_focus_selected"),
                                             { { "item", m_focus.data.name } }).c_str());
        else
            ImGui::TextDisabled("%s", I18n::Tr("tester_focus_none"));
        if (m_hasFocus) {
            ImGui::SameLine();
            if (SubtleButton(I18n::TrId("tester_focus_clear"))) m_hasFocus = false;
        }

        if (Disclosure(I18n::Tr("tester_checklist"), "tchecks", true)) {
            const char* states[] = { I18n::Tr("tester_state_untested"), I18n::Tr("tester_state_ok"), I18n::Tr("tester_state_problem") };
            bool changed = false;
            if (ImGui::BeginTable("##tchk", 2, ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp)) {
                ImGui::TableSetupColumn("c", ImGuiTableColumnFlags_WidthStretch, 3.f);
                ImGui::TableSetupColumn("s", ImGuiTableColumnFlags_WidthStretch, 1.2f);
                for (int i = 0; i < Settings::kTesterChecks; ++i) {
                    ImGui::TableNextRow();
                    ImGui::TableSetColumnIndex(0);
                    ImGui::AlignTextToFramePadding();
                    ImGui::TextUnformatted(I18n::Tr(kTesterChecks[i].labelKey));
                    ImGui::TableSetColumnIndex(1);
                    ImGui::PushID(i);
                    ImGui::SetNextItemWidth(-FLT_MIN);
                    changed |= Combo("##st", m_s.testerChecks[i], states, 3);
                    ImGui::PopID();
                }
                ImGui::EndTable();
            }
            if (changed) m_s.Save(DirectoryPath());
        }

        ImGui::Spacing();
        if (ImGui::Button(I18n::TrId("tester_copy"))) {
            ImGui::SetClipboardText(BuildReport().c_str());
            m_tStatus = I18n::Tr("tester_copied");
        }
        ImGui::SameLine();
        if (ImGui::Button(I18n::TrId("tester_new_issue"))) {
            ImGui::SetClipboardText(BuildReport().c_str());
            OpenExternal(L"https://github.com/cccarv82/poe2-build-upgrade/issues/new?template=tester_report.yml");
            m_tStatus = I18n::Tr("tester_issue_opened");
        }
        Tip(I18n::Tr("tester_new_issue_tip"));
        ImGui::SameLine();
        if (SubtleButton(I18n::TrId("tester_save"))) {
            const auto path = SaveReport(BuildReport());
            const std::u8string u = path.u8string();
            m_tStatus = I18n::TrF("tester_saved", { { "file", std::string(reinterpret_cast<const char*>(u.data()), u.size()) } });
        }
        ImGui::SameLine();
        if (SubtleButton(I18n::TrId("tester_open_folder"))) {
            std::error_code ec;
            std::filesystem::create_directories(DirectoryPath() / "reports", ec);
            OpenExternal((DirectoryPath() / "reports").wstring());
        }
        if (!m_tStatus.empty()) ImGui::TextColored(Colors().Success, "%s", m_tStatus.c_str());
    }

    void DrawDiagnostics() {
        ImGui::TextUnformatted(I18n::TrF("diag_catalog", { { "files", std::to_string(m_catalog.FileCount()) },
                                                           { "mods", std::to_string(m_catalog.ModCount()) },
                                                           { "bases", std::to_string(m_catalog.BaseCount()) } }).c_str());
        ImGui::TextUnformatted(I18n::TrF("diag_poe2db", { { "bases", std::to_string(m_catalog.DbBaseCount()) },
                                                          { "gems", std::to_string(m_catalog.DbGemCount()) },
                                                          { "uniques", std::to_string(m_catalog.DbUniqueCount()) },
                                                          { "date", m_catalog.DbGenerated() } }).c_str());
        ImGui::TextUnformatted(I18n::TrF("diag_cache", { { "count", std::to_string(m_cache.size()) } }).c_str());
        if (PluginUi::SubtleButton(I18n::TrId("diag_copy"))) ImGui::SetClipboardText(DiagText().c_str());
        PluginUi::Tip(I18n::Tr("diag_copy_tip"));
        ImGui::Spacing();
        if (ImGui::BeginTable("##diag", 6, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_SizingStretchProp)) {
            ImGui::TableSetupColumn("Id", ImGuiTableColumnFlags_WidthFixed);
            ImGui::TableSetupColumn(I18n::Tr("diag_name"), ImGuiTableColumnFlags_WidthStretch, 2.f);
            ImGui::TableSetupColumn(I18n::Tr("diag_items"), ImGuiTableColumnFlags_WidthFixed);
            ImGui::TableSetupColumn(I18n::Tr("diag_grid"), ImGuiTableColumnFlags_WidthFixed);
            ImGui::TableSetupColumn(I18n::Tr("diag_role"), ImGuiTableColumnFlags_WidthStretch, 1.5f);
            ImGui::TableSetupColumn(I18n::Tr("diag_first"), ImGuiTableColumnFlags_WidthStretch, 2.5f);
            ImGui::TableHeadersRow();
            for (const InventoryDiag& d : m_diag) {
                ImGui::TableNextRow();
                ImGui::TableSetColumnIndex(0);
                ImGui::TextUnformatted(std::to_string(d.id).c_str());
                ImGui::TableSetColumnIndex(1);
                ImGui::TextUnformatted(d.name.c_str());
                ImGui::TableSetColumnIndex(2);
                ImGui::TextUnformatted(std::to_string(d.items).c_str());
                ImGui::TableSetColumnIndex(3);
                ImGui::TextUnformatted(d.gridValid ? "x" : "");
                ImGui::TableSetColumnIndex(4);
                ImGui::TextUnformatted(d.role.c_str());
                ImGui::TableSetColumnIndex(5);
                ImGui::TextDisabled("%s", d.firstItem.c_str());
            }
            ImGui::EndTable();
        }
    }
};

extern "C" PLUGIN_API PluginSDK::Plugin* CreatePlugin() { return new BuildUpgradePlugin(); }
extern "C" PLUGIN_API void DestroyPlugin(PluginSDK::Plugin* plugin) { delete plugin; }

POEFIXER_PLUGIN_INFO(
    "BuildUpgrade",
    "Build Upgrade",
    "1.0.2",
    "Carlos",
    "Reads your build and gear, then marks every item in your bags, stash or a vendor as an upgrade or a downgrade.")
