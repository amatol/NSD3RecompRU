// The overlay's Statistics page (overlay_menu.cpp; issue 442): lifetime counts for each hero
// played on this machine, or all of them together, from src/mods/stats.cpp.
// Render thread only (ImGui).
#include "imgui.h"

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

#include <algorithm>
#include <map>
#include <string>
#include <vector>

#include "mods/localization.h"
#include "mods/stats.h"

// The game's (absent from builds without it, such as the dedicated probe).
__attribute__((weak)) bool D3ModStatsGet(D3ModStats::Snapshot & snapshot);
__attribute__((weak)) void D3ModStatsReset();

namespace {

using D3ModStats::Hero;

D3ModStats::Snapshot g_snapshot;
double g_readAt = -10;
int g_hero;           // 0: all heroes together, else g_snapshot.heroes[g_hero - 1]
uint64_t g_heroId;    // which hero that is, kept when the order changes
char g_search[64];
double g_resetAskedAt = -10;

const char * ClassName(int c)
{
    static const char * const names[] = {"Demon Hunter", "Barbarian", "Wizard", "Witch Doctor", "Monk", "Crusader", "Necromancer"};
    return D3UiLocalize(c >= 0 && c < 7 ? names[c] : "Hero");
}

// 1234567 -> "1,234,567"
std::string Whole(double v)
{
    char buf[64];
    snprintf(buf, sizeof buf, "%.0f", v < 0 ? 0 : v);
    std::string digits = buf, out;
    for (size_t i = 0; i < digits.size(); i++)
    {
        if (i > 0 && (digits.size() - i) % 3 == 0) out += ',';
        out += digits[i];
    }
    return out;
}

// Damage and the like, short enough for a narrow column: 12.3 K, M (million), B (billion),
// T, Qa (quadrillion), Qi (quintillion).
std::string Big(double v)
{
    static const char * const units[] = {"", " K", " M", " B", " T", " Qa", " Qi"};
    int u = 0;
    while (fabs(v) >= 1000.0 && u < 6)
    {
        v /= 1000.0;
        u++;
    }
    char buf[64];
    snprintf(buf, sizeof buf, u == 0 ? "%.0f%s" : "%.1f%s", v, units[u]);
    return buf;
}

std::string Duration(double seconds)
{
    const long long s = (long long)seconds;
    char buf[64];
    if (s >= 3600)
        snprintf(buf, sizeof buf, D3UiLocalize("%lld h %02lld min"), s / 3600, (s / 60) % 60);
    else
        snprintf(buf, sizeof buf, D3UiLocalize("%lld min %02lld s"), s / 60, s % 60);
    return buf;
}

std::string RiftTime(double ms)
{
    const long long s = (long long)(ms / 1000.0);
    char buf[32];
    snprintf(buf, sizeof buf, "%lld:%02lld", s / 60, s % 60);
    return buf;
}

std::string Lower(std::string s)
{
    for (char & c : s) c = (char)tolower((unsigned char)c);
    return s;
}

std::string Label(const std::string & internal)
{
    auto it = g_snapshot.labels.find(internal);
    return it != g_snapshot.labels.end() ? it->second : internal;
}

// The chosen hero's counts, or every hero's added up (the best ones kept, not added).
std::map<std::string, double> Values()
{
    if (g_hero > 0 && g_hero <= (int)g_snapshot.heroes.size())
    {
        return g_snapshot.heroes[g_hero - 1].values;
    }
    std::map<std::string, double> all;
    for (const Hero & h : g_snapshot.heroes)
    {
        for (const auto & v : h.values)
        {
            if (v.first == "biggest_hit")
            {
                all[v.first] = std::max(all[v.first], v.second);
            }
            else if (v.first == "greater_rift_best" || v.first == "greater_rift_best_ms")
            {
                // below, as a pair
            }
            else
            {
                all[v.first] += v.second;
            }
        }
        auto level = h.values.find("greater_rift_best");
        if (level != h.values.end())
        {
            auto ms = h.values.find("greater_rift_best_ms");
            const double t = ms != h.values.end() ? ms->second : 0;
            if (level->second > all["greater_rift_best"] ||
                (level->second == all["greater_rift_best"] && t > 0 && (all["greater_rift_best_ms"] <= 0 || t < all["greater_rift_best_ms"])))
            {
                all["greater_rift_best"] = level->second;
                all["greater_rift_best_ms"] = t;
            }
        }
    }
    return all;
}

double Get(const std::map<std::string, double> & v, const char * key)
{
    auto it = v.find(key);
    return it != v.end() ? it->second : 0;
}

// One "name    value" row. Selectable, so the controller's cursor can move (and scroll)
// through the page.
void Row(const char * name, const std::string & value)
{
    ImGui::TableNextRow();
    ImGui::TableSetColumnIndex(0);
    ImGui::Selectable(name, false, ImGuiSelectableFlags_SpanAllColumns);
    ImGui::TableSetColumnIndex(1);
    ImGui::TextUnformatted(value.c_str());
}

// The width of the number columns: the same in every table so they line up, with room for
// "1,234,567,890" or "12 (34.5%)". In a small window 0: each column as wide as its own numbers,
// so the names keep the rest.
float NumberWidth()
{
    const float width = ImGui::GetFontSize() * 9.0f;
    return width <= ImGui::GetContentRegionAvail().x * 0.25f ? width : 0.0f;
}

bool BeginRows(const char * id)
{
    if (!ImGui::BeginTable(id, 2, ImGuiTableFlags_RowBg))
    {
        return false;
    }
    ImGui::TableSetupColumn("name", ImGuiTableColumnFlags_WidthStretch);
    ImGui::TableSetupColumn("value", ImGuiTableColumnFlags_WidthFixed, NumberWidth());
    return true;
}

// A list with a prefix ("kill.", "death_by/" ...) gathered by name in the game's language, most
// first, with an optional second list (damage beside uses) and the search box's filter.
struct Entry
{
    std::string name;
    double count = 0, second = 0;
    bool hasCount = false;
};

std::vector<Entry> Gather(const std::map<std::string, double> & v, const char * prefix, const char * secondPrefix, bool anyRarity)
{
    std::map<std::string, Entry> byName;
    const size_t n = strlen(prefix);
    for (const auto & e : v)
    {
        if (e.first.compare(0, n, prefix) != 0) continue;
        std::string internal = e.first.substr(n);
        if (anyRarity)
        {
            const size_t slash = internal.find('/');
            if (slash == std::string::npos) continue;
            internal = internal.substr(slash + 1);
        }
        const std::string name = Label(internal);
        byName[name].name = name;
        byName[name].count += e.second;
        byName[name].hasCount = true;
    }
    if (secondPrefix)
    {
        const size_t m = strlen(secondPrefix);
        for (const auto & e : v)
        {
            if (e.first.compare(0, m, secondPrefix) != 0) continue;
            const std::string name = Label(e.first.substr(m));
            byName[name].name = name;
            byName[name].second += e.second;
        }
    }
    std::vector<Entry> out;
    for (auto & e : byName) out.push_back(e.second);
    std::sort(out.begin(), out.end(), [](const Entry & a, const Entry & b) { return a.count != b.count ? a.count > b.count : a.name < b.name; });
    return out;
}

void List(const char * id, const std::vector<Entry> & entries, const char * nameColumn, const char * countColumn, const char * secondColumn,
          bool secondBig, size_t limit)
{
    const std::string search = Lower(g_search);
    const int columns = secondColumn ? 3 : 2;
    if (!ImGui::BeginTable(id, columns, ImGuiTableFlags_RowBg))
    {
        return;
    }
    ImGui::TableSetupColumn(nameColumn, ImGuiTableColumnFlags_WidthStretch);
    const float width = NumberWidth();
    ImGui::TableSetupColumn(countColumn, ImGuiTableColumnFlags_WidthFixed, width);
    if (secondColumn) ImGui::TableSetupColumn(secondColumn, ImGuiTableColumnFlags_WidthFixed, width);
    ImGui::TableHeadersRow();
    size_t shown = 0, matched = 0;
    for (const Entry & e : entries)
    {
        if (e.count <= 0 && e.second <= 0) continue;
        if (!search.empty() && Lower(e.name).find(search) == std::string::npos) continue;
        matched++;
        if (shown >= limit) continue;
        shown++;
        ImGui::PushID((int)shown);
        ImGui::TableNextRow();
        ImGui::TableSetColumnIndex(0);
        ImGui::Selectable(e.name.c_str(), false, ImGuiSelectableFlags_SpanAllColumns);
        ImGui::TableSetColumnIndex(1);
        if (!e.hasCount)
        {
            ImGui::TextDisabled("-");
        }
        else
        {
            ImGui::TextUnformatted(Whole(e.count).c_str());
        }
        if (secondColumn)
        {
            ImGui::TableSetColumnIndex(2);
            ImGui::TextUnformatted(secondBig ? Big(e.second).c_str() : Whole(e.second).c_str());
        }
        ImGui::PopID();
    }
    ImGui::EndTable();
    if (matched > shown)
        ImGui::TextDisabled(D3UiLocalize("...and %zu more: search to narrow the list."), matched - shown);
    else if (matched == 0)
        ImGui::TextDisabled(search.empty() ? D3UiLocalize("Nothing yet.") : D3UiLocalize("Nothing matches the search."));
}

}  // namespace

void D3OverlayStats()
{
    if (!D3ModStatsGet)
    {
        ImGui::TextDisabled(D3UiLocalize("Statistics are kept by the game, which this build doesn't have."));
        return;
    }
    if (ImGui::GetTime() - g_readAt > 0.5)
    {
        g_readAt = ImGui::GetTime();
        D3ModStatsGet(g_snapshot);
    }
    // The hero chosen before, wherever the list put it now.
    g_hero = 0;
    for (size_t i = 0; i < g_snapshot.heroes.size(); i++)
    {
        if (g_heroId != 0 && g_snapshot.heroes[i].id == g_heroId) g_hero = (int)i + 1;
    }

    ImGui::PushTextWrapPos(0);
    ImGui::TextDisabled(D3UiLocalize("Counted for heroes in games this machine runs (on your own or hosting), from when this mod was added. "
                        "Saved in %s."), g_snapshot.file.c_str());
    ImGui::PopTextWrapPos();

    auto heroLabel = [](const Hero & h) {
        std::string s = (h.name.empty() ? std::string(D3UiLocalize("(no name)")) : h.name) + D3UiLocalize("  - ") + ClassName(h.playerClass) + D3UiLocalize(", level ") + std::to_string(h.level);
        if (h.paragon > 0) s += D3UiLocalize(", paragon ") + std::to_string(h.paragon);
        if (h.inGame) s += D3UiLocalize("  (playing)");
        return s;
    };
    const std::string current = g_hero == 0 ? D3UiLocalize("All heroes together") : heroLabel(g_snapshot.heroes[g_hero - 1]);
    if (ImGui::BeginCombo(D3UiLocalize("Hero"), current.c_str()))
    {
        if (ImGui::Selectable(D3UiLocalize("All heroes together"), g_hero == 0)) g_heroId = 0;
        for (size_t i = 0; i < g_snapshot.heroes.size(); i++)
        {
            ImGui::PushID((int)i);
            if (ImGui::Selectable(heroLabel(g_snapshot.heroes[i]).c_str(), g_hero == (int)i + 1)) g_heroId = g_snapshot.heroes[i].id;
            ImGui::PopID();
        }
        ImGui::EndCombo();
    }
    const std::map<std::string, double> v = Values();

    if (ImGui::CollapsingHeader(D3UiLocalize("Overview"), ImGuiTreeNodeFlags_DefaultOpen) && BeginRows("overview"))
    {
        Row(D3UiLocalize("Time played"), Duration(Get(v, "seconds")));
        Row(D3UiLocalize("Monsters killed"), Whole(Get(v, "kills")));
        Row(D3UiLocalize("Elites killed (champions and rares)"), Whole(Get(v, "kills.champion") + Get(v, "kills.rare")));
        Row(D3UiLocalize("Treasure goblins killed"), Whole(Get(v, "goblins")));
        Row(D3UiLocalize("Deaths"), Whole(Get(v, "deaths")));
        Row(D3UiLocalize("Gold picked up"), Whole(Get(v, "gold")));
        Row(D3UiLocalize("Blood shards picked up"), Whole(Get(v, "blood_shards")));
        Row(D3UiLocalize("Legendary items found"), Whole(Get(v, "legendaries")));
        Row(D3UiLocalize("Set items found"), Whole(Get(v, "set_items")));
        Row(D3UiLocalize("Ancient items found"), Whole(Get(v, "ancients")));
        Row(D3UiLocalize("Primal items found"), Whole(Get(v, "primals")));
        ImGui::EndTable();
    }
    if (ImGui::CollapsingHeader(D3UiLocalize("Rifts and bounties"), ImGuiTreeNodeFlags_DefaultOpen) && BeginRows("rifts"))
    {
        Row(D3UiLocalize("Nephalem Rifts completed"), Whole(Get(v, "rifts")));
        Row(D3UiLocalize("Greater Rifts completed in time"), Whole(Get(v, "greater_rifts")));
        const double best = Get(v, "greater_rift_best");
        Row(D3UiLocalize("Highest Greater Rift"), best > 0 ? Whole(best) + (Get(v, "greater_rift_best_ms") > 0 ? D3UiLocalize("  in ") + RiftTime(Get(v, "greater_rift_best_ms")) : "") : "-");
        Row(D3UiLocalize("Bounties completed"), Whole(Get(v, "bounties")));
        ImGui::EndTable();
    }
    if (ImGui::CollapsingHeader(D3UiLocalize("Kills by type")) && BeginRows("kinds"))
    {
        Row(D3UiLocalize("Normal monsters"), Whole(Get(v, "kills.normal")));
        Row(D3UiLocalize("Champions (blue)"), Whole(Get(v, "kills.champion")));
        Row(D3UiLocalize("Rares (yellow)"), Whole(Get(v, "kills.rare")));
        Row(D3UiLocalize("Rare minions"), Whole(Get(v, "kills.minion")));
        Row(D3UiLocalize("Uniques"), Whole(Get(v, "kills.unique")));
        Row(D3UiLocalize("Bosses"), Whole(Get(v, "kills.boss")));
        ImGui::EndTable();
    }
    if (ImGui::CollapsingHeader(D3UiLocalize("Combat")) && BeginRows("combat"))
    {
        Row(D3UiLocalize("Damage dealt"), Big(Get(v, "damage_done")));
        Row(D3UiLocalize("Biggest hit"), Big(Get(v, "biggest_hit")));
        const double hits = Get(v, "hits");
        char rate[32];
        snprintf(rate, sizeof rate, "%.1f%%", hits > 0 ? 100.0 * Get(v, "crits") / hits : 0.0);
        Row(D3UiLocalize("Critical hits (share of hits)"), Whole(Get(v, "crits")) + " (" + rate + ")");
        Row(D3UiLocalize("Damage taken"), Big(Get(v, "damage_taken")));
        Row(D3UiLocalize("Healing received"), Big(Get(v, "healing_received")));
        Row(D3UiLocalize("Potions drunk"), Whole(Get(v, "potions")));
        Row(D3UiLocalize("Health globes picked up"), Whole(Get(v, "health_globes")));
        ImGui::EndTable();
    }
    if (ImGui::CollapsingHeader(D3UiLocalize("Crafting and trading")) && BeginRows("crafting"))
    {
        Row(D3UiLocalize("Items salvaged"), Whole(Get(v, "salvaged")));
        Row(D3UiLocalize("Items crafted (Blacksmith, Jeweler)"), Whole(Get(v, "crafted")));
        Row(D3UiLocalize("Kanai's Cube recipes used"), Whole(Get(v, "cube")));
        Row(D3UiLocalize("Legendary gem ranks gained"), Whole(Get(v, "gem_upgrades")));
        Row(D3UiLocalize("Items enchanted"), Whole(Get(v, "enchanted")));
        Row(D3UiLocalize("Items transmogrified"), Whole(Get(v, "transmogs")));
        Row(D3UiLocalize("Items bought"), Whole(Get(v, "bought")));
        Row(D3UiLocalize("Items sold"), Whole(Get(v, "sold")));
        Row(D3UiLocalize("Reusable Parts picked up"), Whole(Get(v, "mat.reusable_parts")));
        Row(D3UiLocalize("Arcane Dust picked up"), Whole(Get(v, "mat.arcane_dust")));
        Row(D3UiLocalize("Veiled Crystals picked up"), Whole(Get(v, "mat.veiled_crystal")));
        Row(D3UiLocalize("Death's Breath picked up"), Whole(Get(v, "mat.deaths_breath")));
        Row(D3UiLocalize("Forgotten Souls picked up"), Whole(Get(v, "mat.forgotten_soul")));
        ImGui::EndTable();
    }
    ImGui::Spacing();
    ImGui::TextUnformatted(D3UiLocalize("Search the lists below:"));
    ImGui::SetNextItemWidth(-1.0f);
    ImGui::InputTextWithHint("##search", D3UiLocalize("part of a name, such as skeleton"), g_search, sizeof g_search);
    if (ImGui::CollapsingHeader(D3UiLocalize("Kills by monster")))
    {
        List("monsters", Gather(v, "kill.", nullptr, true), D3UiLocalize("Monster"), D3UiLocalize("Kills"), nullptr, false, 400);
    }
    if (ImGui::CollapsingHeader(D3UiLocalize("Killed by")))
    {
        List("killers", Gather(v, "death_by/", nullptr, false), D3UiLocalize("Monster"), D3UiLocalize("Deaths"), nullptr, false, 200);
    }
    if (ImGui::CollapsingHeader(D3UiLocalize("Skills")))
    {
        std::vector<Entry> skills = Gather(v, "skill_uses/", "skill_damage/", false);
        std::sort(skills.begin(), skills.end(), [](const Entry & a, const Entry & b) { return a.second != b.second ? a.second > b.second : a.count > b.count; });
        ImGui::TextWrapped(D3UiLocalize("Uses count active class skills. A dash means damage was recorded without a counted use."));
        List("skills", skills, D3UiLocalize("Skill or power"), D3UiLocalize("Uses"), D3UiLocalize("Damage"), true, 200);
    }

    ImGui::Spacing();
    const bool asking = ImGui::GetTime() - g_resetAskedAt < 5;
    // One ID whatever the label says, so the cursor stays on it for the second press.
    if (ImGui::Button(asking ? D3UiLocalize("Press again to forget every hero's statistics###reset") : D3UiLocalize("Reset statistics###reset")))
    {
        if (asking)
        {
            if (D3ModStatsReset) D3ModStatsReset();
            g_resetAskedAt = -10;
            g_readAt = -10;
            fprintf(stderr, "overlay: statistics reset\n");
        }
        else
        {
            g_resetAskedAt = ImGui::GetTime();
        }
    }
}
