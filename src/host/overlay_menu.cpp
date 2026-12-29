// The overlay menu's pages (overlay.h): the Mods settings rows the Options menu shows
// (src/mods/mod_rows.h), then pages from menu files in <save>/menus/*.json, which players
// and mods write (docs/OVERLAY.md). Render thread only (ImGui).
//
// A menu file is one page, or {"pages": [page, ...]}. A page:
//   {"page": "My build",
//    "rows": [
//      {"text": "Words shown as they are, such as a heading"},
//      {"label": "Soul shards", "command": "item theme SoulShards", "help": "Shown below the list."},
//      {"label": "Frame cap", "command": "set fps_cap -1=60|120|0=none"},
//      {"label": "Level 70", "button": "cheat level 70"}]}
// "command" is a settings row's command (mod_rows.h): "set", "on" or "item", with "*" for a
// setting that takes effect at the next start and "!" for one saved with heroes. "button"
// runs, when pressed: "cheat <line>" (src/mods/cheats.cpp), "theme <request>"
// (src/mods/theme.cpp), "set <name> <value>" (chooses that value), or "restart".
#include "host/overlay.h"
#include "host/window.h"

#include "imgui.h"
#include "imgui_internal.h"  // GImGui->NavId (ImGui is pinned in cmake/Overlay.cmake)

#include <ctype.h>
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>

#include <algorithm>
#include <memory>
#include <string>
#include <vector>

typedef const char * LPCSTR;
#include "compat/d3_mod_settings.h"
#include "mods/game_options.h"
#include "mods/localization.h"
#include "mods/mod_rows.h"
#include "mods/scripts.h"

extern "C" const char * d3_save_dir(void);  // src/nn/fs/fs.cpp
extern "C" void d3_request_restart(void);   // src/host/restart.cpp
// The game's (absent from builds without it, such as the dedicated probe).
__attribute__((weak)) void D3ModCheatsQueue(const char * szLine);   // src/mods/cheats.cpp
__attribute__((weak)) void D3ModThemeRequest(const char * szRequest);  // src/mods/theme.cpp
__attribute__((weak)) const char * D3ModControlsSkillButton(int nPlayer, int nSkill, const char ** pszIcon);  // src/mods/controls.cpp
__attribute__((weak)) std::string D3ModScriptsFolder();                         // src/mods/scripts.cpp
__attribute__((weak)) void D3ModScriptsList(std::vector<D3ModScripts::Listed> & listed);  // likewise
// The game's own settings, Mods: Controls and the keys (src/mods/game_options.h, options_page.inc).
__attribute__((weak)) bool D3GameOptionsRead(int nPage, std::vector<D3GameOptions::Row> & rows);
__attribute__((weak)) void D3GameOptionsWant(int nPage);
__attribute__((weak)) void D3GameOptionsChange(int nPage, int nId, int nValue);

using namespace D3ModRows;

void D3OverlayLootWishlist();  // src/host/overlay_loot.cpp
void D3OverlayStats();         // src/host/overlay_stats.cpp

namespace {

// ---- a small JSON reader, enough for menu files ----

struct Json
{
    enum Kind { NUL, BOOL, NUM, STR, ARR, OBJ } kind = NUL;
    bool b = false;
    double n = 0;
    std::string s;
    std::vector<Json> items;                             // ARR
    std::vector<std::pair<std::string, Json>> fields;    // OBJ

    const Json * Get(const char * key) const
    {
        for (const auto & f : fields)
        {
            if (f.first == key)
            {
                return &f.second;
            }
        }
        return nullptr;
    }
    std::string Str(const char * key) const
    {
        const Json * v = Get(key);
        return v && v->kind == STR ? v->s : std::string();
    }
};

struct JsonReader
{
    const char * p;
    const char * end;
    std::string error;

    void Space()
    {
        while (p < end && (isspace(static_cast<unsigned char>(*p)) || *p == '/'))
        {
            if (*p == '/' && p + 1 < end && p[1] == '/')  // comments, which people will write anyway
            {
                while (p < end && *p != '\n')
                {
                    p++;
                }
            }
            else if (*p == '/')
            {
                return;
            }
            else
            {
                p++;
            }
        }
    }
    bool Fail(const char * what)
    {
        if (error.empty())
        {
            error = what;
        }
        return false;
    }
    bool String(std::string & out)
    {
        if (p >= end || *p != '"')
        {
            return Fail("expected a string");
        }
        p++;
        while (p < end && *p != '"')
        {
            char c = *p++;
            if (c == '\\' && p < end)
            {
                c = *p++;
                switch (c)
                {
                case 'n': out += '\n'; break;
                case 't': out += '\t'; break;
                case 'r': break;
                case 'b': case 'f': break;
                case 'u':
                {
                    unsigned code = 0;
                    for (int i = 0; i < 4 && p < end; i++, p++)
                    {
                        code = code * 16 + (isdigit(static_cast<unsigned char>(*p)) ? *p - '0' : (tolower(*p) - 'a' + 10) & 15);
                    }
                    if (code < 0x80)
                    {
                        out += static_cast<char>(code);
                    }
                    else if (code < 0x800)
                    {
                        out += static_cast<char>(0xC0 | (code >> 6));
                        out += static_cast<char>(0x80 | (code & 0x3F));
                    }
                    else
                    {
                        out += static_cast<char>(0xE0 | (code >> 12));
                        out += static_cast<char>(0x80 | ((code >> 6) & 0x3F));
                        out += static_cast<char>(0x80 | (code & 0x3F));
                    }
                    break;
                }
                default: out += c; break;
                }
            }
            else
            {
                out += c;
            }
        }
        if (p >= end)
        {
            return Fail("a string has no closing quote");
        }
        p++;
        return true;
    }
    bool Value(Json & v, int depth)
    {
        Space();
        if (depth > 32 || p >= end)
        {
            return Fail("the file ends too soon");
        }
        if (*p == '"')
        {
            v.kind = Json::STR;
            return String(v.s);
        }
        if (*p == '{' || *p == '[')
        {
            const bool object = *p == '{';
            v.kind = object ? Json::OBJ : Json::ARR;
            p++;
            Space();
            if (p < end && *p == (object ? '}' : ']'))
            {
                p++;
                return true;
            }
            for (;;)
            {
                if (object)
                {
                    Space();
                    std::string key;
                    if (!String(key))
                    {
                        return false;
                    }
                    Space();
                    if (p >= end || *p != ':')
                    {
                        return Fail("expected ':' after a name");
                    }
                    p++;
                    v.fields.emplace_back(key, Json());
                    if (!Value(v.fields.back().second, depth + 1))
                    {
                        return false;
                    }
                }
                else
                {
                    v.items.emplace_back();
                    if (!Value(v.items.back(), depth + 1))
                    {
                        return false;
                    }
                }
                Space();
                if (p < end && *p == ',')
                {
                    p++;
                    Space();
                    if (p < end && *p == (object ? '}' : ']'))  // a trailing comma is forgiven
                    {
                        p++;
                        return true;
                    }
                    continue;
                }
                if (p < end && *p == (object ? '}' : ']'))
                {
                    p++;
                    return true;
                }
                return Fail(object ? "expected ',' or '}'" : "expected ',' or ']'");
            }
        }
        if (strncmp(p, "true", std::min<size_t>(4, end - p)) == 0 && end - p >= 4)
        {
            v.kind = Json::BOOL;
            v.b = true;
            p += 4;
            return true;
        }
        if (strncmp(p, "false", std::min<size_t>(5, end - p)) == 0 && end - p >= 5)
        {
            v.kind = Json::BOOL;
            p += 5;
            return true;
        }
        if (strncmp(p, "null", std::min<size_t>(4, end - p)) == 0 && end - p >= 4)
        {
            p += 4;
            return true;
        }
        char * after = nullptr;
        std::string number(p, std::min<size_t>(64, end - p));
        v.n = strtod(number.c_str(), &after);
        if (after == number.c_str())
        {
            return Fail("unexpected text");
        }
        v.kind = Json::NUM;
        p += after - number.c_str();
        return true;
    }
};

// ---- pages ----

struct Row
{
    enum Kind { TEXT, SETTING, BUTTON, SCRIPT } kind = TEXT;
    std::string label, command, help;
    std::string error;  // SCRIPT: why it stopped, if it did
};

struct Page
{
    std::string key;          // stable name (English), used to keep the page chosen across reloads
    std::string name, file;   // file: the menu file it came from, or empty for the built-in ones
    std::string section;      // the heading it is listed under
    int indent = 0;           // a sub-page of the page above it, listed further in
    int game = -1;            // a page of the game's thread's rows (D3GameOptions::Page), or -1
    bool gameFirst = true;    // those rows before the page's own rows
    std::string gameHeading;  // a heading above them, when the page has rows of its own too
    std::vector<Row> rows;
    bool scripts = false;
    double nextScripts = 0;
};

// Headings the overlay puts into long pages (the Options menu shows them as one list): before the
// row with this label, or the first row after it shown with this renderer.
const struct { const char * page; const char * before; const char * heading; } kHeadings[] = {
    {"Video", "Windowed", "Window and frame rate"},
    {"Video", "Anisotropic filtering", "Detail"},
    {"Video", "Sharpen", "Upscaling and edges"},
    {"Video", "Ambient occlusion", "Light and shade"},
    {"Video", "Button prompts", "Prompts, text and co-op"},
    {"Multiplayer", "LAN play", "Local play"},
    {"Controller", "Button prompts", "Prompts and focus"},
    {"Keyboard and mouse", "PC-style controls and HUD", "Switches"},
    {"Gameplay", "Run speed", "Hero"},
    {"Gameplay", "Camera distance", "Camera and controller"},
    {"Gameplay", "Instant Town Portal", "Quicker"},
    {"Gameplay", "Free Kanai's Cube recipes", "Items, gems and crafting"},
    {"Gameplay", "No achievement banners", "Notices and HUD"},
    {"Gameplay", "Ancient items", "Loot"},
    {"Gameplay", "Challenge rifts", "Content and unlocks"},
    {"Gameplay", "Developer keys F5 to F7 and F9", "Developer"},
};

std::vector<Page> g_pages;
std::vector<std::string> g_problems;   // menu files that could not be read, and why
size_t g_builtIn;                      // how many of g_pages are the built-in ones
int g_page;
std::string g_help;                    // the description of the row the cursor is on
const char * g_confirm;                // a saved-with-heroes row asked once to turn off
double g_confirmAt;
double g_restartAskedAt;

std::string MenuFolder()
{
    const char * save = d3_save_dir();
    return std::string(save ? save : ".") + "/menus";
}

// A page of settings rows (mod_rows.h); game: also the game thread's rows for that page.
// section and name are English keys: the page's key stays stable in any language.
template <size_t N>
Page & AddBuiltIn(const char * section, const char * name, const char * const (&rows)[N][3], int indent = 0, int game = -1)
{
    Page page;
    page.key = std::string(section) + "/" + name;
    page.name = D3UiLocalize(name);
    page.section = D3UiLocalize(section);
    page.indent = indent;
    page.game = game;
    const char * heading = nullptr;
    for (size_t i = 0; i < N; i++)
    {
        for (const auto & h : kHeadings)
        {
            if (strcmp(name, h.page) == 0 && strcmp(rows[i][0], h.before) == 0)
            {
                heading = D3UiLocalize(h.heading);
            }
        }
        // A row that opens another page on the Options menu: that page is a page of its own here.
        if (!sRowShown(rows[i][1]) || strncmp(rows[i][1], "page", 4) == 0)
        {
            continue;
        }
        if (heading)
        {
            Row text;
            text.label = heading;
            page.rows.push_back(text);
            heading = nullptr;
        }
        Row row;
        row.kind = Row::SETTING;
        row.label = D3UiLocalize(rows[i][0]);
        row.command = rows[i][1];
        row.help = D3UiLocalize(rows[i][2] ? rows[i][2] : "");
        page.rows.push_back(row);
    }
    static Page s_none;
    if (page.rows.empty() && (game < 0 || !D3GameOptionsRead))
    {
        return s_none = Page();
    }
    g_pages.push_back(page);
    return g_pages.back();
}

// A page of the game thread's rows only.
void AddGame(const char * name, int game)
{
    if (!D3GameOptionsRead)
    {
        return;
    }
    Page page;
    page.key = std::string("Options/") + name;
    page.name = D3UiLocalize(name);
    page.section = D3UiLocalize("Options");
    page.game = game;
    g_pages.push_back(page);
}

// The Scripts page (src/mods/scripts.cpp): the two settings, then each script in the folder
// with a box that turns it on or off (setting scripts_on lists the ones turned on; the rest are off).
void AddScripts()
{
    if (!D3ModScriptsList || !D3ModScriptsFolder)
    {
        return;
    }
    Page page;
    page.key = "Extras/Scripts (beta)";
    page.name = D3UiLocalize("Scripts (beta)");
    page.scripts = true;
    page.section = D3UiLocalize("Extras");
    for (const auto & r : kD3ModScriptsRows)
    {
        Row row;
        row.kind = Row::SETTING;
        row.label = D3UiLocalize(r[0]);
        row.command = r[1];
        row.help = D3UiLocalize(r[2]);
        page.rows.push_back(row);
    }
    g_pages.push_back(page);
}

void RefreshScripts(Page & page)
{
    const double now = ImGui::GetTime();
    if (!page.scripts || now < page.nextScripts)
    {
        return;
    }
    page.nextScripts = now + 1.0;
    page.rows.resize(sizeof kD3ModScriptsRows / sizeof kD3ModScriptsRows[0]);
    Row heading;
    heading.label = D3UiLocalize("Scripts in ") + D3ModScriptsFolder();
    page.rows.push_back(heading);
    std::vector<D3ModScripts::Listed> listed;
    D3ModScriptsList(listed);
    for (const auto & t : listed)
    {
        Row row;
        row.kind = Row::SCRIPT;
        row.label = t.sName;
        row.help = t.sDescription.empty() ? t.sName : t.sDescription;
        row.error = t.sError;
        page.rows.push_back(row);
    }
    if (listed.empty())
    {
        Row none;
        none.kind = Row::BUTTON;
        none.label = D3UiLocalize("No scripts yet: copy one from the examples folder into the scripts folder");
        none.help = D3UiLocalize("The examples folder is inside the scripts folder. docs/mods/SCRIPTS.md is the guide.");
        page.rows.push_back(none);
    }
}

void AddPage(const Json & j, const std::string & file)
{
    if (j.kind != Json::OBJ)
    {
        g_problems.push_back(file + ": a page must be an object with \"page\" and \"rows\"");
        return;
    }
    Page page;
    page.name = j.Str("page");
    page.file = file;
    page.section = D3UiLocalize("Menu files");
    if (page.name.empty())
    {
        page.name = file;
    }
    page.key = "Menu files/" + file + "/" + page.name;
    const Json * rows = j.Get("rows");
    if (!rows || rows->kind != Json::ARR)
    {
        g_problems.push_back(file + ": \"" + page.name + "\" has no \"rows\" list");
        return;
    }
    for (const Json & r : rows->items)
    {
        Row row;
        row.help = r.Str("help");
        if (!r.Str("command").empty())
        {
            D3ModRow tRow;
            row.kind = Row::SETTING;
            row.command = r.Str("command");
            if (!sParseRow(row.command.c_str(), tRow) || !*tRow.szName)
            {
                g_problems.push_back(file + ": \"" + row.command + "\" is not a set, on or item command");
                continue;
            }
        }
        else if (!r.Str("button").empty())
        {
            row.kind = Row::BUTTON;
            row.command = r.Str("button");
        }
        row.label = r.Str("label");
        if (row.kind == Row::TEXT)
        {
            row.label = r.Str("text");
        }
        if (row.label.empty())
        {
            row.label = row.command;
        }
        page.rows.push_back(row);
    }
    g_pages.push_back(page);
}

void LoadFile(const std::string & path, const std::string & name)
{
    FILE * f = fopen(path.c_str(), "rb");
    if (!f)
    {
        return;
    }
    std::string text;
    char buffer[4096];
    size_t n;
    while ((n = fread(buffer, 1, sizeof buffer, f)) > 0 && text.size() < (1u << 20))
    {
        text.append(buffer, n);
    }
    fclose(f);
    JsonReader reader = {text.data(), text.data() + text.size(), {}};
    Json root;
    if (text.size() >= 3 && memcmp(text.data(), "\xEF\xBB\xBF", 3) == 0)  // Notepad's byte-order mark
    {
        reader.p += 3;
    }
    if (!reader.Value(root, 0))
    {
        const int line = 1 + static_cast<int>(std::count(static_cast<const char *>(text.data()), reader.p, '\n'));
        g_problems.push_back(name + ", line " + std::to_string(line) + ": " + reader.error);
        return;
    }
    const Json * pages = root.Get("pages");
    if (pages && pages->kind == Json::ARR)
    {
        for (const Json & p : pages->items)
        {
            AddPage(p, name);
        }
    }
    else
    {
        AddPage(root, name);
    }
}

// A page's stable key: two sections have a Gameplay page, and translated names change with
// the text language.
std::string Key(const Page & page)
{
    return page.key.empty() ? page.section + "/" + page.name : page.key;
}

// The built-in pages and every menu file, read again (each time the menu opens, and with
// the Reload button).
void Load()
{
    const std::string current = g_page >= 0 && g_page < static_cast<int>(g_pages.size()) ? Key(g_pages[g_page]) : "";
    g_pages.clear();
    g_problems.clear();
    // Everything the Options menu and the Mods menu have, in their order: the game's Options pages
    // (with the rows the mods add to Video and Multiplayer), then the controls, then the Mods
    // pages, sub-pages listed under the page that opens them.
    using namespace D3GameOptions;
    AddGame("Gameplay", GAMEPLAY);
    AddBuiltIn("Options", "Video", kD3ModVideoRows, 0, VIDEO).gameHeading = D3UiLocalize("Brightness and subtitles");
    AddGame("Sound", SOUND);
    AddBuiltIn("Options", "Multiplayer", kD3ModMultiplayerRows, 0, MULTIPLAYER).gameHeading = D3UiLocalize("Matchmaking");
    AddBuiltIn("Controls", "Controller", kD3ModControllerRows, 0, CONTROLLER);  // Mods: Controls
    AddBuiltIn("Controls", "Keyboard and mouse", kD3ModKeyboardMouseRows, 0, KEYS).gameFirst = false;
    AddBuiltIn("Controls", "Auto-cast skills", kD3ModAutoCastRows);
    AddBuiltIn("Mods", "Gameplay", kD3ModGameplayRows);
    AddBuiltIn("Mods", "Loot Filter", kD3ModLootRows);  // and the wishlist, overlay_loot.cpp
    AddBuiltIn("Mods", "World and events", kD3ModWorldRows);
    AddBuiltIn("Mods", "Nephalem Rift maps", kD3ModNephalemMapRows, 1);  // issue 507
    AddBuiltIn("Mods", "Greater Rift maps", kD3ModGreaterMapRows, 1);
    AddBuiltIn("Mods", "Looks", kD3ModLooksRows);
    AddBuiltIn("Mods", "Classes: Crusader", kD3ModCrusaderRows);
    AddBuiltIn("Mods", "Accessibility", kD3ModAccessibilityRows);
    AddBuiltIn("Mods", "User Interface", kD3ModHudRows);
    AddBuiltIn("Mods", "Buff Countdown", kD3ModBuffRows, 1);
    AddBuiltIn("Mods", "Status", kD3ModStatusRows, 1);
    AddBuiltIn("Mods", "Item Labels", kD3ModItemLabelRows, 1);
    AddBuiltIn("Mods", "Item Label Options", kD3ModItemFilterRows, 2);
    AddBuiltIn("Mods", "Map Overlay", kD3ModMapOverlayRows, 1);
    AddBuiltIn("Mods", "Experimental", kD3ModExperimentalRows);
    {
        Page stats;  // no rows: overlay_stats.cpp draws it (issue 442)
        stats.key = "Extras/Statistics";
        stats.name = D3UiLocalize("Statistics");
        stats.section = D3UiLocalize("Extras");
        g_pages.push_back(stats);
    }
    AddScripts();
    g_builtIn = g_pages.size();

    const std::string folder = MenuFolder();
    std::vector<std::string> names;
    if (DIR * dir = opendir(folder.c_str()))
    {
        while (dirent * e = readdir(dir))
        {
            const std::string name = e->d_name;
            if (name.size() > 5 && name.compare(name.size() - 5, 5, ".json") == 0)
            {
                names.push_back(name);
            }
        }
        closedir(dir);
    }
    std::sort(names.begin(), names.end());
    for (const std::string & name : names)
    {
        LoadFile(folder + "/" + name, name);
    }
    for (const std::string & p : g_problems)
    {
        fprintf(stderr, "overlay: menu file %s\n", p.c_str());
    }
    fprintf(stderr, "overlay: %zu pages (%zu from %zu menu files in %s)\n", g_pages.size(), g_pages.size() - g_builtIn,
            names.size(), folder.c_str());
    g_page = 0;
    for (size_t i = 0; i < g_pages.size(); i++)
    {
        if (Key(g_pages[i]) == current)
        {
            g_page = static_cast<int>(i);
        }
    }
}

// Writes an example menu file the first time, so there is something to copy.
void WriteExample()
{
    const std::string folder = MenuFolder();
    const std::string path = folder + "/example.json.txt";
    struct stat st;
    if (stat(folder.c_str(), &st) == 0)
    {
        return;  // the folder is theirs once it exists
    }
    mkdir(folder.c_str(), 0755);
    if (FILE * f = fopen(path.c_str(), "wb"))
    {
        fputs("// Rename this file to end in .json to add its page to the overlay menu (F10).\n"
              "// Every .json file in this folder is a page; docs/OVERLAY.md lists what a row can do.\n"
              "{\n"
              "  \"page\": \"My page\",\n"
              "  \"rows\": [\n"
              "    {\"text\": \"Settings\"},\n"
              "    {\"label\": \"Run speed\", \"command\": \"set run_speed 1|1.5|2|3\", \"help\": \"Walk and run faster.\"},\n"
              "    {\"label\": \"Pick up legendaries\", \"command\": \"item qol AutoPickup\"},\n"
              "    {\"text\": \"Cheats\"},\n"
              "    {\"label\": \"Level 70\", \"button\": \"cheat level 70\", \"help\": \"Takes the hero in the game to level 70.\"}\n"
              "  ]\n"
              "}\n",
              f);
        fclose(f);
    }
}

void RunButton(const std::string & command)
{
    fprintf(stderr, "overlay: %s\n", command.c_str());
    if (command.compare(0, 6, "cheat ") == 0)
    {
        if (D3ModCheatsQueue)
        {
            D3ModCheatsQueue(command.c_str() + 6);
        }
    }
    else if (command.compare(0, 6, "theme ") == 0)
    {
        if (D3ModThemeRequest)
        {
            D3ModThemeRequest(command.c_str() + 6);
        }
    }
    else if (command.compare(0, 4, "set ") == 0)
    {
        std::string rest = command.substr(4);
        const size_t space = rest.find(' ');
        const std::string name = rest.substr(0, space), value = space == std::string::npos ? "" : rest.substr(space + 1);
        d3_mod_set(name.c_str(), value.empty() ? "-" : value.c_str());
    }
    else if (command == "restart")
    {
        d3_request_restart();
    }
    else
    {
        fprintf(stderr, "overlay: \"%s\" is not a button command (cheat, theme, set or restart)\n", command.c_str());
    }
}

// Remembers a row's description for the help line while the cursor (mouse or controller) is on it.
void HelpFor(const Row & row)
{
    if (ImGui::IsItemHovered() || ImGui::IsItemFocused())
    {
        g_help = row.help;
    }
}

void DrawSetting(const Row & row, int index)
{
    D3ModRow tRow;
    if (!sParseRow(row.command.c_str(), tRow))
    {
        return;
    }
    ImGui::PushID(index);
    if (strcmp(tRow.szKind, "set") == 0)
    {
        const int chosen = sSetIndex(tRow, d3_mod_str(tRow.szName));
        char value[64], label[64];
        sSetValue(tRow.szArg, chosen, value, label, sizeof value);
        ImGui::AlignTextToFramePadding();
        // Auto-cast skills: "Skill 2 (RB)", the button the skill is on in the player's prompts
        // (issue #313).
        int skill = 0;
        const char * button = nullptr;
        if (D3ModControlsSkillButton && sscanf(tRow.szName, "autocast_%d", &skill) == 1 &&
            (button = D3ModControlsSkillButton(0, skill, nullptr)) != nullptr)
        {
            ImGui::Text("%s (%s)", row.label.c_str(), button);
        }
        else
        {
            ImGui::TextUnformatted(row.label.c_str());
        }
        HelpFor(row);
        ImGui::SameLine(ImGui::GetContentRegionAvail().x * 0.55f);
        ImGui::SetNextItemWidth(-1);
        if (ImGui::BeginCombo("##value", D3UiLocalizeValue(tRow.szName, label)))
        {
            for (int i = 0; sSetValue(tRow.szArg, i, value, label, sizeof value); i++)
            {
                if (ImGui::Selectable(D3UiLocalizeValue(tRow.szName, label), i == chosen))
                {
                    d3_mod_set(tRow.szName, *value ? value : "-");
                    fprintf(stderr, "overlay: %s = %s\n", tRow.szName, *value ? value : "-");
                }
                if (i == chosen)
                {
                    ImGui::SetItemDefaultFocus();
                }
            }
            ImGui::EndCombo();
        }
        HelpFor(row);
    }
    else
    {
        bool on = sRowOn(tRow, false);
        const bool asking = g_confirm && strcmp(g_confirm, tRow.szName) == 0 && ImGui::GetTime() - g_confirmAt < 5;
        std::string text = asking ? row.label + D3UiLocalize(": press again to turn off; heroes holding its items will not load") : row.label;
        if (ImGui::Checkbox((text + "##row").c_str(), &on))
        {
            if (!on && tRow.bSaved && !asking)
            {
                static char s_name[48];
                snprintf(s_name, sizeof s_name, "%s", tRow.szName);
                g_confirm = s_name;
                g_confirmAt = ImGui::GetTime();
            }
            else
            {
                g_confirm = nullptr;
                if (strcmp(tRow.szKind, "item") == 0)
                {
                    sSetItem(tRow, on);  // theme rows go through src/mods/theme.cpp
                }
                else
                {
                    d3_mod_set(tRow.szName, on ? "1" : "0");
                }
                fprintf(stderr, "overlay: %s%s%s %s\n", tRow.szName, strcmp(tRow.szKind, "item") == 0 ? " " : "",
                        strcmp(tRow.szKind, "item") == 0 ? tRow.szArg : "", on ? "on" : "off");
            }
        }
        HelpFor(row);
    }
    // A setting read at start: say so once it differs from what the game started with.
    if (tRow.bRestart)
    {
        const bool changed = strcmp(tRow.szKind, "set") == 0
                                 ? sSetIndex(tRow, d3_mod_str(tRow.szName)) != sSetIndex(tRow, d3_mod_start_str(tRow.szName), true)
                                 : sRowOn(tRow, false) != sRowOn(tRow, true);
        if (changed)
        {
            ImGui::TextDisabled(D3UiLocalize("    takes effect when the game restarts"));
        }
    }
    ImGui::PopID();
}

// The rows the game's thread writes (game_options.h): its own settings, the controller's buttons
// and the keys. A change goes to the game and shows here at once; the game's copy replaces it a
// moment later.
std::vector<D3GameOptions::Row> g_gameRows;
int g_gamePage = -1;
double g_gameChangedAt = -10;
double g_gameConfirmAt = -10;
int g_gameConfirm = -1;

void GameChange(int page, int id, int value)
{
    D3GameOptionsChange(page, id, value);
    g_gameChangedAt = ImGui::GetTime();
}

void DrawGameRows(int page)
{
    using D3GameOptions::Row;
    D3GameOptionsWant(page);
    // Kept as changed here for a moment, until the game's copy has the change.
    if (g_gamePage != page || ImGui::GetTime() - g_gameChangedAt > 0.3)
    {
        std::vector<Row> rows;
        if (!D3GameOptionsRead(page, rows))
        {
            if (g_gamePage != page)
            {
                g_gameRows.clear();
            }
        }
        else
        {
            g_gameRows.swap(rows);
        }
        g_gamePage = page;
    }
    if (g_gameRows.empty())
    {
        ImGui::TextDisabled(D3UiLocalize("Reading the game's settings..."));
        return;
    }
    for (size_t i = 0; i < g_gameRows.size(); i++)
    {
        Row & r = g_gameRows[i];
        ImGui::PushID(static_cast<int>(1000 + i));
        const auto help = [&r]() {
            if (ImGui::IsItemHovered() || ImGui::IsItemFocused())
            {
                g_help = r.help;
            }
        };
        switch (r.kind)
        {
        case Row::HEADING:
            ImGui::Spacing();
            ImGui::SeparatorText(r.label.c_str());
            break;
        case Row::NOTE:
            ImGui::PushTextWrapPos(0);
            ImGui::TextDisabled("%s", r.label.c_str());
            ImGui::PopTextWrapPos();
            break;
        case Row::CHECK:
            if (ImGui::Checkbox((r.label + "##game").c_str(), &r.on))
            {
                GameChange(page, r.id, r.on ? 1 : 0);
            }
            help();
            break;
        case Row::CHOICE:
        {
            ImGui::AlignTextToFramePadding();
            ImGui::TextUnformatted(r.label.c_str());
            help();
            ImGui::SameLine(ImGui::GetContentRegionAvail().x * 0.55f);
            ImGui::SetNextItemWidth(-1);
            const char * shown = r.index >= 0 && r.index < static_cast<int>(r.values.size()) ? r.values[r.index].c_str() : "";
            if (ImGui::BeginCombo("##value", shown))
            {
                for (int v = 0; v < static_cast<int>(r.values.size()); v++)
                {
                    if (ImGui::Selectable((r.values[v] + "##" + std::to_string(v)).c_str(), v == r.index))
                    {
                        r.index = v;
                        GameChange(page, r.id, v);
                    }
                    if (v == r.index)
                    {
                        ImGui::SetItemDefaultFocus();
                    }
                }
                ImGui::EndCombo();
            }
            help();
            break;
        }
        case Row::BUTTON:
        {
            ImGui::AlignTextToFramePadding();
            ImGui::TextUnformatted(r.label.c_str());
            help();
            ImGui::SameLine(ImGui::GetContentRegionAvail().x * 0.55f);
            const bool asking = r.confirm && g_gameConfirm == r.id && ImGui::GetTime() - g_gameConfirmAt < 5;
            const std::string shown = asking ? D3UiLocalize("Press again: ") + r.text : r.text.empty() ? std::string(D3UiLocalize("no key")) : r.text;
            // "###": the same item whatever it shows, so the cursor stays on it as the text changes.
            if (ImGui::Button((shown + "###button").c_str(), ImVec2(-1, 0)))
            {
                if (r.confirm && !asking)
                {
                    g_gameConfirm = r.id;
                    g_gameConfirmAt = ImGui::GetTime();
                }
                else
                {
                    g_gameConfirm = -1;
                    GameChange(page, r.id, 1);
                    if (!r.confirm)
                    {
                        r.text = D3UiLocalize("press a key");
                    }
                }
            }
            help();
            break;
        }
        }
        ImGui::PopID();
    }
}

// The page starts with the game's rows and the game has not written them yet.
bool GameRowsMissing(const Page & page)
{
    return page.game >= 0 && D3GameOptionsRead && page.gameFirst && g_gamePage == page.game && g_gameRows.empty();
}

void DrawPage(const Page & page)
{
    if (page.game >= 0 && D3GameOptionsRead && page.gameFirst)
    {
        if (!page.rows.empty() && !page.gameHeading.empty())
        {
            ImGui::SeparatorText(page.gameHeading.c_str());
        }
        DrawGameRows(page.game);
    }
    int index = 0;
    for (const Row & row : page.rows)
    {
        switch (row.kind)
        {
        case Row::TEXT:
            ImGui::Spacing();
            ImGui::SeparatorText(row.label.c_str());
            break;
        case Row::SETTING:
            DrawSetting(row, index);
            break;
        case Row::SCRIPT:
        {
            ImGui::PushID(row.label.c_str());
            bool on = d3_mod_has("scripts_on", row.label.c_str()) != 0;
            if (ImGui::Checkbox((row.label + "##script").c_str(), &on))
            {
                d3_mod_set_item("scripts_on", row.label.c_str(), on ? 1 : 0);
                fprintf(stderr, "overlay: script %s %s\n", row.label.c_str(), on ? "on" : "off");
            }
            HelpFor(row);
            if (!row.error.empty())
            {
                ImGui::PushTextWrapPos(0);
                ImGui::TextColored(ImVec4(1.0f, 0.55f, 0.45f, 1.0f), D3UiLocalize("    stopped: %s"), row.error.c_str());
                ImGui::PopTextWrapPos();
            }
            ImGui::PopID();
            break;
        }
        case Row::BUTTON:
            ImGui::PushID(index);
            if (row.command.empty())
            {
                ImGui::TextDisabled("%s", row.label.c_str());
            }
            else if (ImGui::Button(row.label.c_str()))
            {
                RunButton(row.command);
            }
            HelpFor(row);
            ImGui::PopID();
            break;
        }
        index++;
    }
    if (page.game >= 0 && D3GameOptionsRead && !page.gameFirst)
    {
        DrawGameRows(page.game);
    }
    if (page.key == "Mods/Loot Filter")
    {
        D3OverlayLootWishlist();
    }
    if (page.key == "Extras/Statistics")
    {
        D3OverlayStats();
    }
}

}  // namespace

void D3OverlayMenu(bool & open)
{
    // Opened again (no frame drawn last time), or the text language changed: rebuild the
    // translated page and row names, and read the menu files, which may have changed.
    static int s_lastFrame = -10;
    static std::string s_language;
    const char * language = D3UiLanguageCode();
    if (s_language != language || ImGui::GetFrameCount() != s_lastFrame + 1)
    {
        WriteExample();
        Load();
        s_language = language;
    }
    s_lastFrame = ImGui::GetFrameCount();

    const ImGuiIO & io = ImGui::GetIO();
    ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x * 0.5f, io.DisplaySize.y * 0.5f), ImGuiCond_FirstUseEver, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(io.DisplaySize.x * 0.6f, io.DisplaySize.y * 0.72f), ImGuiCond_FirstUseEver);
    if (!ImGui::Begin(D3UiLocalize("Options and mods  (F10, or the controller's two middle buttons, closes)###overlay"), nullptr, ImGuiWindowFlags_NoCollapse))
    {
        ImGui::End();
        return;
    }
    g_help.clear();
    const float footer = ImGui::GetFrameHeightWithSpacing() + ImGui::GetTextLineHeightWithSpacing() * 3.2f;

    // The pages down the left; the chosen page's rows on the right. The keys and the controller
    // move only through the rows: Left / Right (or L1 / R1) change the page and put the cursor on
    // its first row. The list is for the mouse. (ImGui's own move between the two lists lost
    // the cursor at the list's edge, so the list takes no part in it.)
    static bool s_focusRows;
    static bool s_onButtons;  // the cursor was on the bottom buttons last frame: Left / Right move along them
    const bool listOpen = ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopup) || ImGui::IsAnyItemActive();
    const int pages = static_cast<int>(g_pages.size());
    if (!listOpen && pages > 0)
    {
        const bool sideways = !s_onButtons;
        const bool previous = ImGui::IsKeyPressed(ImGuiKey_GamepadL1) ||
                              (sideways && (ImGui::IsKeyPressed(ImGuiKey_GamepadDpadLeft) || ImGui::IsKeyPressed(ImGuiKey_GamepadLStickLeft) ||
                                            ImGui::IsKeyPressed(ImGuiKey_LeftArrow)));
        const bool next = ImGui::IsKeyPressed(ImGuiKey_GamepadR1) ||
                          (sideways && (ImGui::IsKeyPressed(ImGuiKey_GamepadDpadRight) || ImGui::IsKeyPressed(ImGuiKey_GamepadLStickRight) ||
                                        ImGui::IsKeyPressed(ImGuiKey_RightArrow)));
        if (previous || next)
        {
            g_page = (g_page + (next ? 1 : pages - 1)) % pages;
            s_focusRows = true;
        }
    }
    // As wide as the longest page name, up to two fifths of the window.
    float pagesWidth = 0;
    for (const auto & page : g_pages)
    {
        pagesWidth = std::max(pagesWidth, ImGui::CalcTextSize(page.name.c_str()).x + page.indent * ImGui::GetStyle().IndentSpacing * 0.6f);
    }
    pagesWidth += ImGui::GetStyle().WindowPadding.x * 2 + ImGui::GetStyle().ScrollbarSize + ImGui::GetStyle().ItemSpacing.x;
    const float room = ImGui::GetContentRegionAvail().x;
    ImGui::BeginChild("pages", ImVec2(std::min(std::max(pagesWidth, room * 0.24f), room * 0.4f), -footer), ImGuiChildFlags_Borders);
    ImGui::PushItemFlag(ImGuiItemFlags_NoNav, true);
    for (size_t i = 0; i < g_pages.size(); i++)
    {
        if (i == 0 || g_pages[i].section != g_pages[i - 1].section)
        {
            if (i > 0)
            {
                ImGui::Spacing();
            }
            ImGui::SeparatorText(g_pages[i].section.c_str());
        }
        const float indent = g_pages[i].indent * ImGui::GetStyle().IndentSpacing * 0.6f;
        if (indent > 0)
        {
            ImGui::Indent(indent);
        }
        const bool picked = ImGui::Selectable((g_pages[i].name + "##" + std::to_string(i)).c_str(), g_page == static_cast<int>(i));
        if (indent > 0)
        {
            ImGui::Unindent(indent);
        }
        if (picked)
        {
            g_page = static_cast<int>(i);
            s_focusRows = true;  // the list can't hold the cursor, so the keys carry on in the rows
        }
        if (g_page == static_cast<int>(i) && s_focusRows)
        {
            ImGui::SetScrollHereY();
        }
    }
    ImGui::PopItemFlag();
    ImGui::EndChild();
    ImGui::SameLine();
    ImGui::BeginChild("rows", ImVec2(0, -footer), ImGuiChildFlags_Borders | ImGuiChildFlags_NavFlattened);
    bool focusing = false;
    if (s_focusRows)
    {
        ImGui::SetScrollY(0);
        // Forget the item the cursor was on first: if it is one of the buttons below, drawing it
        // later this frame would pull the cursor back out of the rows.
        GImGui->NavId = 0;
        ImGui::SetKeyboardFocusHere();  // the page's first setting or button
        ImGui::SetNavCursorVisible(true);  // after a mouse click too, so confirm works at once
        s_focusRows = false;
        focusing = true;
    }
    if (g_page >= 0 && g_page < static_cast<int>(g_pages.size()))
    {
        RefreshScripts(g_pages[g_page]);
        DrawPage(g_pages[g_page]);
        // Again next frame (for a second at most) until the game has written the page's rows, or
        // the cursor would be on whatever comes after them.
        static int s_waited;
        s_waited = focusing && GameRowsMissing(g_pages[g_page]) ? s_waited + 1 : 0;
        s_focusRows = s_waited > 0 && s_waited < 60;
    }
    for (const std::string & p : g_problems)
    {
        ImGui::TextColored(ImVec4(1.0f, 0.55f, 0.45f, 1.0f), D3UiLocalize("Menu file %s"), p.c_str());
    }
    ImGui::EndChild();

    // The help line, then the buttons.
    ImGui::PushTextWrapPos(0);
    ImGui::TextDisabled("%s", g_help.empty() ? D3UiLocalize("Left and Right (or L1 and R1) change page. The confirm button chooses, back closes.")
                                                : g_help.c_str());
    ImGui::PopTextWrapPos();
    ImGui::SetCursorPosY(ImGui::GetWindowHeight() - ImGui::GetFrameHeightWithSpacing() - ImGui::GetStyle().WindowPadding.y * 0.5f);
    s_onButtons = false;
    if (ImGui::Button(D3UiLocalize("Reload menu files")))
    {
        Load();
    }
    s_onButtons |= ImGui::IsItemFocused();
    ImGui::SameLine();
    const bool asking = g_restartAskedAt > 0 && ImGui::GetTime() - g_restartAskedAt < 5;
    if (ImGui::Button(asking ? D3UiLocalize("Press again to restart") : D3UiLocalize("Restart now")))
    {
        if (asking)
        {
            d3_request_restart();
        }
        else
        {
            g_restartAskedAt = ImGui::GetTime();
        }
    }
    s_onButtons |= ImGui::IsItemFocused();
    ImGui::SameLine();
    if (ImGui::Button(D3UiLocalize("Close")))
    {
        open = false;
    }
    s_onButtons |= ImGui::IsItemFocused();
    ImGui::End();
}
