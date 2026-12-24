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
    static const char * const names[] = {"Охотник на демонов", "Варвар", "Чародей", "Колдун", "Монах", "Крестоносец", "Некромант"};
    return c >= 0 && c < 7 ? names[c] : "Герой";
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
        snprintf(buf, sizeof buf, "%lld ч %02lld мин", s / 3600, (s / 60) % 60);
    else
        snprintf(buf, sizeof buf, "%lld мин %02lld с", s / 60, s % 60);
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
        ImGui::TextDisabled("...и ещё %zu: введите часть названия в поиск, чтобы сузить список.", matched - shown);
    else if (matched == 0)
        ImGui::TextDisabled(search.empty() ? "Пока ничего нет." : "Ничего не найдено.");
}

}  // namespace

void D3OverlayStats()
{
    if (!D3ModStatsGet)
    {
        ImGui::TextDisabled("Статистику ведёт игра, которой в этой сборке нет.");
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
    ImGui::TextDisabled("Считается для героев в играх, которые запускает этот компьютер (в одиночку или как хост), с момента добавления этого мода. "
                        "Сохраняется в %s.", g_snapshot.file.c_str());
    ImGui::PopTextWrapPos();

    auto heroLabel = [](const Hero & h) {
        std::string s = (h.name.empty() ? std::string("(без имени)") : h.name) + "  — " + ClassName(h.playerClass) + ", уровень " + std::to_string(h.level);
        if (h.paragon > 0) s += ", парагон " + std::to_string(h.paragon);
        if (h.inGame) s += "  (в игре)";
        return s;
    };
    const std::string current = g_hero == 0 ? "Все герои вместе" : heroLabel(g_snapshot.heroes[g_hero - 1]);
    if (ImGui::BeginCombo("Герой", current.c_str()))
    {
        if (ImGui::Selectable("Все герои вместе", g_hero == 0)) g_heroId = 0;
        for (size_t i = 0; i < g_snapshot.heroes.size(); i++)
        {
            ImGui::PushID((int)i);
            if (ImGui::Selectable(heroLabel(g_snapshot.heroes[i]).c_str(), g_hero == (int)i + 1)) g_heroId = g_snapshot.heroes[i].id;
            ImGui::PopID();
        }
        ImGui::EndCombo();
    }
    const std::map<std::string, double> v = Values();

    if (ImGui::CollapsingHeader("Обзор", ImGuiTreeNodeFlags_DefaultOpen) && BeginRows("overview"))
    {
        Row("Время в игре", Duration(Get(v, "seconds")));
        Row("Убито монстров", Whole(Get(v, "kills")));
        Row("Убито элитных (чемпионы и редкие)", Whole(Get(v, "kills.champion") + Get(v, "kills.rare")));
        Row("Убито гоблинов-сокровищниц", Whole(Get(v, "goblins")));
        Row("Смертей", Whole(Get(v, "deaths")));
        Row("Подобрано золота", Whole(Get(v, "gold")));
        Row("Подобрано кровавых осколков", Whole(Get(v, "blood_shards")));
        Row("Найдено легендарных предметов", Whole(Get(v, "legendaries")));
        Row("Найдено комплектных предметов", Whole(Get(v, "set_items")));
        Row("Найдено древних предметов", Whole(Get(v, "ancients")));
        Row("Найдено первозданных предметов", Whole(Get(v, "primals")));
        ImGui::EndTable();
    }
    if (ImGui::CollapsingHeader("Разломы и заказы", ImGuiTreeNodeFlags_DefaultOpen) && BeginRows("rifts"))
    {
        Row("Пройдено нефалимских разломов", Whole(Get(v, "rifts")));
        Row("Пройдено великих разломов вовремя", Whole(Get(v, "greater_rifts")));
        const double best = Get(v, "greater_rift_best");
        Row("Наивысший великий разлом", best > 0 ? Whole(best) + (Get(v, "greater_rift_best_ms") > 0 ? "  за " + RiftTime(Get(v, "greater_rift_best_ms")) : "") : "-");
        Row("Выполнено заказов", Whole(Get(v, "bounties")));
        ImGui::EndTable();
    }
    if (ImGui::CollapsingHeader("Убийства по типам") && BeginRows("kinds"))
    {
        Row("Обычные монстры", Whole(Get(v, "kills.normal")));
        Row("Чемпионы (синие)", Whole(Get(v, "kills.champion")));
        Row("Редкие (жёлтые)", Whole(Get(v, "kills.rare")));
        Row("Прислужники редких", Whole(Get(v, "kills.minion")));
        Row("Уникальные", Whole(Get(v, "kills.unique")));
        Row("Боссы", Whole(Get(v, "kills.boss")));
        ImGui::EndTable();
    }
    if (ImGui::CollapsingHeader("Бой") && BeginRows("combat"))
    {
        Row("Нанесено урона", Big(Get(v, "damage_done")));
        Row("Сильнейший удар", Big(Get(v, "biggest_hit")));
        const double hits = Get(v, "hits");
        char rate[32];
        snprintf(rate, sizeof rate, "%.1f%%", hits > 0 ? 100.0 * Get(v, "crits") / hits : 0.0);
        Row("Критические удары (доля попаданий)", Whole(Get(v, "crits")) + " (" + rate + ")");
        Row("Получено урона", Big(Get(v, "damage_taken")));
        Row("Получено лечения", Big(Get(v, "healing_received")));
        Row("Выпито зелий", Whole(Get(v, "potions")));
        Row("Подобрано сфер здоровья", Whole(Get(v, "health_globes")));
        ImGui::EndTable();
    }
    if (ImGui::CollapsingHeader("Ремесло и торговля") && BeginRows("crafting"))
    {
        Row("Предметов разобрано", Whole(Get(v, "salvaged")));
        Row("Предметов создано (Кузнец, Ювелир)", Whole(Get(v, "crafted")));
        Row("Использовано рецептов Кубика Канаи", Whole(Get(v, "cube")));
        Row("Получено рангов легендарных камней", Whole(Get(v, "gem_upgrades")));
        Row("Предметов зачаровано", Whole(Get(v, "enchanted")));
        Row("Предметов изменено трансмогрификацией", Whole(Get(v, "transmogs")));
        Row("Предметов куплено", Whole(Get(v, "bought")));
        Row("Предметов продано", Whole(Get(v, "sold")));
        Row("Подобрано многоразовых деталей", Whole(Get(v, "mat.reusable_parts")));
        Row("Подобрано магической пыли", Whole(Get(v, "mat.arcane_dust")));
        Row("Подобрано туманных кристаллов", Whole(Get(v, "mat.veiled_crystal")));
        Row("Подобрано дыхания смерти", Whole(Get(v, "mat.deaths_breath")));
        Row("Подобрано забытых душ", Whole(Get(v, "mat.forgotten_soul")));
        ImGui::EndTable();
    }
    ImGui::Spacing();
    ImGui::TextUnformatted("Поиск по спискам ниже:");
    ImGui::SetNextItemWidth(-1.0f);
    ImGui::InputTextWithHint("##search", "часть названия, например skeleton", g_search, sizeof g_search);
    if (ImGui::CollapsingHeader("Убийства по монстрам"))
    {
        List("monsters", Gather(v, "kill.", nullptr, true), "Монстр", "Убийств", nullptr, false, 400);
    }
    if (ImGui::CollapsingHeader("От кого погибали"))
    {
        List("killers", Gather(v, "death_by/", nullptr, false), "Монстр", "Смертей", nullptr, false, 200);
    }
    if (ImGui::CollapsingHeader("Навыки"))
    {
        std::vector<Entry> skills = Gather(v, "skill_uses/", "skill_damage/", false);
        std::sort(skills.begin(), skills.end(), [](const Entry & a, const Entry & b) { return a.second != b.second ? a.second > b.second : a.count > b.count; });
        ImGui::TextWrapped("Использования считают активные классовые навыки. Прочерк означает, что урон записан без учтённого применения.");
        List("skills", skills, "Навык или сила", "Использований", "Урон", true, 200);
    }

    ImGui::Spacing();
    const bool asking = ImGui::GetTime() - g_resetAskedAt < 5;
    // One ID whatever the label says, so the cursor stays on it for the second press.
    if (ImGui::Button(asking ? "Нажмите ещё раз, чтобы стереть статистику всех героев###reset" : "Сбросить статистику###reset"))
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
