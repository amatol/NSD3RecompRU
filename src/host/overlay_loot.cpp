// The overlay's Loot Filter page, below its settings rows (overlay_menu.cpp): the wishlist
// (issue 404). Wished-for legendary and set items are picked from the game's own list, with
// an ancient rank and the stats each must have, and kept in <save>/wishlist.txt, which the
// game reads again whenever it changes (src/mods/salvage.cpp, src/mods/loot.h).
// Render thread only (ImGui).
#include "imgui.h"

#include <ctype.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>

#include <algorithm>
#include <set>
#include <string>
#include <vector>

#include "compat/d3_replace_file.h"
#include "mods/localization.h"
#include "mods/loot.h"

extern "C" const char * d3_save_dir(void);  // src/nn/fs/fs.cpp
// The game's (absent from builds without it, such as the dedicated probe).
__attribute__((weak)) bool D3ModLootCatalog(std::vector<D3ModLoot::CatalogItem> & items);

namespace {

using D3ModLoot::kStatCount;
using D3ModLoot::kStats;

struct Wish
{
    std::string display;
    std::vector<std::string> names;
    int ancient = 0;     // 0 any, 1 ancient or primal, 2 primal only
    uint64_t stats = 0;  // bits by kStats index: all of them needed
};

std::vector<Wish> g_wishes;
time_t g_readAt = (time_t)-1;
long long g_readSize = -1;
std::vector<D3ModLoot::CatalogItem> g_catalog;
std::vector<std::string> g_types;
bool g_haveCatalog;
int g_type;              // 0: every type, else g_types[g_type - 1]
char g_search[64];
int g_opened = -1;       // a wish just added: shown open

std::string Path()
{
    const char * save = d3_save_dir();
    return std::string(save ? save : ".") + "/wishlist.txt";
}

std::string Trim(const std::string & s)
{
    size_t a = 0, b = s.size();
    while (a < b && isspace((unsigned char)s[a])) a++;
    while (b > a && isspace((unsigned char)s[b - 1])) b--;
    return s.substr(a, b - a);
}

std::vector<std::string> List(const std::string & s)
{
    std::vector<std::string> out;
    size_t start = 0;
    while (start <= s.size())
    {
        size_t comma = s.find(',', start);
        if (comma == std::string::npos) comma = s.size();
        const std::string part = Trim(s.substr(start, comma - start));
        if (!part.empty()) out.push_back(part);
        start = comma + 1;
    }
    return out;
}

std::string Lower(std::string s)
{
    for (char & c : s) c = (char)tolower((unsigned char)c);
    return s;
}

// wishlist.txt as this page writes it (other lines are left out, and lost on the next save).
void Read()
{
    struct stat st;
    const bool exists = stat(Path().c_str(), &st) == 0;
    const time_t at = exists ? st.st_mtime : 0;
    const long long size = exists ? (long long)st.st_size : -1;
    if (at == g_readAt && size == g_readSize)
    {
        return;
    }
    g_readAt = at;
    g_readSize = size;
    g_wishes.clear();
    FILE * fp = exists ? fopen(Path().c_str(), "r") : nullptr;
    if (!fp)
    {
        return;
    }
    char line[1024];
    while (fgets(line, sizeof line, fp))
    {
        std::string text(line);
        const size_t hash = text.find('#');
        if (hash != std::string::npos) text.resize(hash);
        text = Trim(text);
        if (text.empty()) continue;
        const size_t eq = text.find('=');
        if (eq == std::string::npos)
        {
            if (Lower(text.substr(0, 5)) == "keep ")
            {
                Wish wish;
                wish.display = Trim(text.substr(5));
                g_wishes.push_back(wish);
            }
            continue;
        }
        if (g_wishes.empty()) continue;
        Wish & wish = g_wishes.back();
        const std::string key = Lower(Trim(text.substr(0, eq)));
        const std::string value = Trim(text.substr(eq + 1));
        if (key == "item")
        {
            wish.names = List(value);
        }
        else if (key == "ancient")
        {
            wish.ancient = Lower(value) == "only primal" ? 2 : Lower(value) == "only" ? 1 : 0;
        }
        else if (key == "stat")
        {
            for (const std::string & s : List(value))
            {
                for (int i = 0; i < kStatCount; i++)
                {
                    if (Lower(s) == kStats[i].key) wish.stats |= 1ull << i;
                }
            }
        }
    }
    fclose(fp);
}

void Save()
{
    const std::string path = Path();
    const std::string temporary = path + ".tmp";
    FILE * fp = fopen(temporary.c_str(), "w");
    if (!fp)
    {
        fprintf(stderr, "overlay: can't write %s\n", temporary.c_str());
        return;
    }
    fprintf(fp, "# The loot filter's wishlist (issue 404): written by the F10 menu's Loot Filter page.\n"
                "# Each Keep block is one item that is always picked up and never salvaged.\n"
                "# Hand-written rules belong in salvage.txt: this page keeps only item, ancient and stat lines.\n");
    for (const Wish & wish : g_wishes)
    {
        fprintf(fp, "\nKeep %s\n", wish.display.c_str());
        std::string names;
        for (const std::string & n : wish.names) names += (names.empty() ? "" : ", ") + n;
        fprintf(fp, "item = %s\n", names.empty() ? wish.display.c_str() : names.c_str());
        if (wish.ancient)
        {
            fprintf(fp, "ancient = %s\n", wish.ancient == 2 ? "only primal" : "only");
        }
        std::string stats;
        for (int i = 0; i < kStatCount; i++)
        {
            if (wish.stats & (1ull << i)) stats += std::string(stats.empty() ? "" : ", ") + kStats[i].key;
        }
        if (!stats.empty())
        {
            fprintf(fp, "stat = %s\n", stats.c_str());
        }
    }
    // A short write (a full disk) keeps the old wishlist rather than replacing it with part of one.
    const bool written = !ferror(fp);
    if (fclose(fp) != 0 || !written)
    {
        fprintf(stderr, "overlay: can't write %s\n", temporary.c_str());
        remove(temporary.c_str());
        return;
    }
    if (!d3_replace_file(temporary.c_str(), path.c_str()))
    {
        fprintf(stderr, "overlay: can't replace %s\n", path.c_str());
        remove(temporary.c_str());
        return;
    }
    struct stat st;
    if (stat(path.c_str(), &st) == 0)
    {
        g_readAt = st.st_mtime;
        g_readSize = (long long)st.st_size;
    }
    fprintf(stderr, "overlay: wishlist saved, %zu item(s)\n", g_wishes.size());
}

void LoadCatalog()
{
    if (g_haveCatalog || !D3ModLootCatalog)
    {
        return;
    }
    if (D3ModLootCatalog(g_catalog))
    {
        g_haveCatalog = true;
        std::set<std::string> types;
        for (const auto & item : g_catalog) types.insert(item.type);
        g_types.assign(types.begin(), types.end());
    }
}

std::string Summary(const Wish & wish)
{
    int stats = 0;
    for (int i = 0; i < kStatCount; i++) stats += (wish.stats >> i) & 1;
    std::string text = wish.display;
    if (wish.ancient == 1) text += D3UiLocalize("  (ancient or primal)");
    if (wish.ancient == 2) text += D3UiLocalize("  (primal)");
    if (stats) text += D3UiLocalize("  with ") + std::to_string(stats);
    return text;
}

}  // namespace

// Below the Loot Filter page's settings rows.
void D3OverlayLootWishlist()
{
    Read();
    LoadCatalog();
    bool changed = false;

    ImGui::Spacing();
    ImGui::SeparatorText(D3UiLocalize("Wishlist"));
    ImGui::PushTextWrapPos(0);
    ImGui::TextDisabled(D3UiLocalize("These items are always picked up and never salvaged, whatever the rows above say, and a message shows when one drops. "
                        "Open one to ask for an ancient or primal one, or for stats it must have."));
    ImGui::PopTextWrapPos();
    if (g_wishes.empty())
    {
        ImGui::TextDisabled(D3UiLocalize("    Nothing yet: add items below."));
    }
    int remove = -1;
    for (size_t w = 0; w < g_wishes.size(); w++)
    {
        Wish & wish = g_wishes[w];
        ImGui::PushID(static_cast<int>(w));
        if (g_opened == static_cast<int>(w))
        {
            ImGui::SetNextItemOpen(true);
            ImGui::SetKeyboardFocusHere();
            g_opened = -1;
        }
        if (ImGui::TreeNode("wish", "%s", Summary(wish).c_str()))
        {
            const char * const ranks[] = {D3UiLocalize("Any"), D3UiLocalize("Ancient or primal"), D3UiLocalize("Primal only")};
            if (ImGui::Combo(D3UiLocalize("Ancient"), &wish.ancient, ranks, 3))
            {
                changed = true;
            }
            ImGui::TextDisabled(D3UiLocalize("Only keep ones with all of these stats:"));
            if (ImGui::BeginTable("stats", 2))
            {
                for (int i = 0; i < kStatCount; i++)
                {
                    ImGui::TableNextColumn();
                    bool on = (wish.stats >> i) & 1;
                    if (ImGui::Checkbox(D3UiLocalize(kStats[i].label), &on))
                    {
                        wish.stats = on ? wish.stats | (1ull << i) : wish.stats & ~(1ull << i);
                        changed = true;
                    }
                }
                ImGui::EndTable();
            }
            if (ImGui::Button(D3UiLocalize("Remove from wishlist")))
            {
                remove = static_cast<int>(w);
            }
            ImGui::TreePop();
        }
        ImGui::PopID();
    }
    if (remove >= 0)
    {
        g_wishes.erase(g_wishes.begin() + remove);
        changed = true;
    }

    ImGui::Spacing();
    ImGui::SeparatorText(D3UiLocalize("Add an item"));
    if (!g_haveCatalog)
    {
        ImGui::PushTextWrapPos(0);
        ImGui::TextDisabled(D3ModLootCatalog ? D3UiLocalize("The list of items shows once you're playing a hero: open this page again in a game.")
                                             : D3UiLocalize("This build has no game to list items from."));
        ImGui::PopTextWrapPos();
    }
    else
    {
        std::string current = g_type == 0 ? D3UiLocalize("Every type") : g_types[g_type - 1];
        if (ImGui::BeginCombo(D3UiLocalize("Type"), current.c_str()))
        {
            for (int t = 0; t <= static_cast<int>(g_types.size()); t++)
            {
                const std::string label = t == 0 ? D3UiLocalize("Every type") : g_types[t - 1];
                if (ImGui::Selectable(label.c_str(), g_type == t))
                {
                    g_type = t;
                }
            }
            ImGui::EndCombo();
        }
        ImGui::InputTextWithHint(D3UiLocalize("Search"), D3UiLocalize("part of the name, such as oculus"), g_search, sizeof g_search);
        const std::string search = Lower(Trim(g_search));
        int shown = 0, matched = 0;
        for (const auto & item : g_catalog)
        {
            if (g_type > 0 && item.type != g_types[g_type - 1]) continue;
            if (!search.empty() && Lower(item.display).find(search) == std::string::npos) continue;
            matched++;
            if (shown >= 300) continue;
            shown++;
            bool wished = false;
            for (const Wish & wish : g_wishes) wished = wished || wish.display == item.display;
            ImGui::PushID(shown);
            const std::string label = item.display + "  (" + item.rarity + ", " + item.type + ")" + (wished ? D3UiLocalize("  - on your wishlist") : "");
            if (ImGui::Selectable(label.c_str(), wished) && !wished)
            {
                Wish wish;
                wish.display = item.display;
                wish.names = item.names;
                g_wishes.push_back(wish);
                g_opened = static_cast<int>(g_wishes.size()) - 1;
                changed = true;
                fprintf(stderr, "overlay: wishlist + %s\n", item.display.c_str());
            }
            ImGui::PopID();
        }
        if (matched > shown)
        {
            ImGui::TextDisabled(D3UiLocalize("...and %d more: choose a type or search to narrow the list."), matched - shown);
        }
        else if (matched == 0)
        {
            ImGui::TextDisabled(D3UiLocalize("No item matches."));
        }
    }
    if (changed)
    {
        Save();
    }
}
