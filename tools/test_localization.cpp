// Tests the UI localization tables and language selection (src/mods/localization.h) without
// the game or assets. Run with src/mods/localization.cpp:
//   c++ -std=c++17 -I src tools/test_localization.cpp src/mods/localization.cpp -o test_localization
#include <stddef.h>
#include <stdio.h>
#include <string.h>

#include "mods/localization.h"

namespace {
struct CheckPair
{
    const char * szEnglish;
    const char * szLocalized;
};
#define D3UI(English, Localized) {English, Localized}
static const CheckPair sgarCheckRu[] = {
#include "mods/localization_ru.inc"
};
static const CheckPair sgarCheckDe[] = {
#include "mods/localization_de.inc"
};
static const CheckPair sgarCheckFr[] = {
#include "mods/localization_fr.inc"
};
static const CheckPair sgarCheckEs[] = {
#include "mods/localization_es.inc"
};
static const CheckPair sgarCheckIt[] = {
#include "mods/localization_it.inc"
};
static const CheckPair sgarCheckPt[] = {
#include "mods/localization_pt.inc"
};
static const CheckPair sgarCheckPl[] = {
#include "mods/localization_pl.inc"
};
#undef D3UI
}

static const char * g_language = "ruRU";
const char * D3TextLanguage()
{
    return g_language;
}

static int s_fails;
static void Check(bool ok, const char * what)
{
    if (!ok)
    {
        fprintf(stderr, "FAIL: %s\n", what);
        s_fails++;
    }
}

static void CheckTable(const char * code, const CheckPair * pairs, size_t n, const char * name)
{
    g_language = code;
    Check(strcmp(D3UiLanguageCode(), code) == 0, name);
    for (size_t i = 0; i < n; i++)
    {
        if (i > 0)
        {
            Check(strcmp(pairs[i - 1].szEnglish, pairs[i].szEnglish) < 0, name);
        }
        Check(pairs[i].szLocalized && *pairs[i].szLocalized, name);
        if (strcmp(D3UiLocalize(pairs[i].szEnglish), pairs[i].szLocalized) != 0)
        {
            fprintf(stderr, "FAIL: %s lookup %s\n", name, pairs[i].szEnglish);
            s_fails++;
        }
    }
    Check(strcmp(D3UiLocalize("An untranslated key"), "An untranslated key") == 0, name);
}

static void CheckTableKeys(const CheckPair * pairs, size_t n, const CheckPair * reference, size_t nReference,
                           const char * name)
{
    Check(n == nReference, name);
    for (size_t i = 0; i < n && i < nReference; i++)
    {
        if (strcmp(pairs[i].szEnglish, reference[i].szEnglish) != 0)
        {
            fprintf(stderr, "FAIL: %s key %zu: %s != %s\n", name, i, pairs[i].szEnglish,
                    reference[i].szEnglish);
            s_fails++;
        }
    }
}

static void CheckLanguage(const char * code, const char * window, const char * close, const char * zoom,
                          const char * fixedLevels, const char * season, const char * addProperty, const char * pack)
{
    g_language = code;
    Check(strcmp(D3UiLanguageCode(), code) == 0, code);
    Check(strcmp(D3UiLocalize("Window and frame rate"), window) == 0, code);
    Check(strcmp(D3UiLocalize("Close"), close) == 0, code);
    Check(strcmp(D3UiLocalizeValue("map_overlay_zoom", "Close"), zoom) == 0, code);
    Check(strcmp(D3UiLocalizeValue("windowed", "Close"), close) == 0, code);
    Check(strcmp(D3UiLocalize("Fixed monster levels"), fixedLevels) == 0, code);
    Check(strcmp(D3UiLocalize(" Season %d ends in %d day%s."), season) == 0, code);
    Check(strcmp(D3UiLocalize("{icon:bullet} Add a new property"), addProperty) == 0, code);
    Check(strcmp(D3UiLocalize("PS4 pack"), pack) == 0, code);
    Check(strcmp(D3UiLocalize("An untranslated key"), "An untranslated key") == 0, code);
}

static void CheckLeave(const char * code, const char * leave)
{
    g_language = code;
    Check(strcmp(D3UiLocalize("leave"), leave) == 0, code);
    Check(strcmp(D3UiLocalizeValue("loot_grey", "leave"), leave) == 0, code);
}

int main()
{
    Check(strcmp(D3UiLanguageCode(), "ruRU") == 0, "Russian language code");
    Check(strcmp(D3UiLocalize("Mods"), "Моды") == 0, "Ru Mods");
    Check(strcmp(D3UiLocalize("Shadow detail"), "Детализация теней") == 0, "Ru Shadow detail");
    Check(strcmp(D3UiLocalize("Render size"), "Разрешение рендера") == 0, "Ru Render size");
    Check(strcmp(D3UiLocalize("Window and frame rate"), "Окно и частота кадров") == 0, "Ru Video heading");
    Check(strcmp(D3UiLocalize("D-pad on Maps"), "Крестик на картах") == 0, "Ru D-pad on Maps");
    Check(strcmp(D3UiLocalize("The D-pad moves around the World and Act maps, as the left stick does."),
                 "Крестик перемещает по карте мира и картам актов так же, как левый стик.") == 0, "Ru D-pad description");
    Check(strcmp(D3UiLocalize("PS4 pack"), "Набор PS4") == 0, "Ru PS4 pack row");
    Check(strcmp(D3UiLocalize("Better pictures and films from your PS4 copy, added by setup."),
                 "Лучшая картинка и ролики из вашей копии PS4, добавленные при настройке.") == 0, "Ru PS4 pack description");
    Check(strcmp(D3UiLocalizeValue("ps4_pack", "In use"), "Используется") == 0, "Ru PS4 pack value");
    Check(strcmp(D3UiLocalize(" It has:%s%s%s%s."), " В нём есть:%s%s%s%s.") == 0, "Ru PS4 pack parts format");
    Check(strcmp(D3UiLocalize(" larger textures"), " увеличенные текстуры") == 0, "Ru PS4 pack textures part");
    Check(strcmp(D3UiLocalize(", 1080p cutscenes"), ", 1080p-ролики") == 0, "Ru PS4 pack cutscenes after textures");
    Check(strcmp(D3UiLocalize(" 1080p cutscenes"), " 1080p-ролики") == 0, "Ru PS4 pack cutscenes only");
    Check(strcmp(D3UiLocalize(", sharper text"), ", более чёткий текст") == 0, "Ru PS4 pack text after another part");
    Check(strcmp(D3UiLocalize(" sharper text"), " более чёткий текст") == 0, "Ru PS4 pack text only");
    Check(strcmp(D3UiLocalize(" (not in your language)"), " (не для вашего языка)") == 0, "Ru PS4 pack fonts note");
    Check(strcmp(D3UiLocalize("Fixed monster levels"), "Фиксированные уровни монстров") == 0, "Ru fixed monster levels row");
    Check(strcmp(D3UiLocalize("Each zone's monsters have a set level, as in Diablo 2. Everywhere adds Adventure Mode below level 70. zone_levels.txt changes them."),
                 "У монстров каждой зоны фиксированный уровень, как в Diablo 2. «Везде» добавляет также режим приключений ниже 70-го уровня. Уровни меняются в zone_levels.txt.") == 0, "Ru fixed monster levels description");
    Check(strcmp(D3UiLocalizeValue("zone_levels", "campaign"), "Кампания") == 0, "Ru zone levels campaign value");
    Check(strcmp(D3UiLocalizeValue("zone_levels", "everywhere"), "Везде") == 0, "Ru zone levels everywhere value");
    Check(strcmp(D3UiLocalize("Reworked enchanting"), "Переработанное зачарование") == 0, "Ru reworked enchanting row");
    Check(strcmp(D3UiLocalize("The Mystic replaces any property, again and again, primary or secondary, and adds one to items with fewer than six."),
                 "Мистик заменяет любое свойство снова и снова — основное или второстепенное — и добавляет одно предметам, у которых их меньше шести.") == 0, "Ru reworked enchanting description");
    Check(strcmp(D3UiLocalize("Choose enchants from a list"), "Выбор зачарований из списка") == 0, "Ru enchant list row");
    Check(strcmp(D3UiLocalize("The Mystic offers every property the item can have instead of two at random, at three times the cost."),
                 "Мистик предлагает все свойства, которые могут быть у предмета, вместо двух случайных, втрое дороже.") == 0, "Ru enchant list description");
    Check(strcmp(D3UiLocalize("Three sockets on every item"), "Три гнезда на каждом предмете") == 0, "Ru gift sockets row");
    Check(strcmp(D3UiLocalize("Ramaladni's Gift adds a socket each time, up to three, on any item that can have one. Gems stay in. Kept if turned off."),
                 "Дар Рамаладни каждый раз добавляет по гнезду, до трёх, любому предмету, у которого может быть гнездо. Камни остаются. Сохраняется при отключении.") == 0, "Ru gift sockets description");
    Check(strcmp(D3UiLocalize("{icon:bullet} Add a new property"), "{icon:bullet} Добавить новое свойство") == 0, "Ru Mystic add property");
    Check(strcmp(D3UiLocalize("{icon:bullet} Leave it empty"), "{icon:bullet} Оставить пустым") == 0, "Ru Mystic leave empty");
    Check(strcmp(D3UiLocalize("none"), "Нет") == 0, "Ru shared value none");
    Check(strcmp(D3UiLocalizeValue("map_overlay_zoom", "Close"), "Близко") == 0, "Ru zoom Close");
    Check(strcmp(D3UiLocalizeValue("windowed", "Close"), "Закрыть") == 0, "Ru shared Close");
    Check(strcmp(D3UiLocalize(" Season %d ends in %d day%s."), " Сезон %d: осталось дней — %d.") == 0, "Ru season format");
    Check(strcmp(D3UiLocalize("An untranslated key"), "An untranslated key") == 0, "Unknown key stays English");

    g_language = "enUS";
    Check(strcmp(D3UiLanguageCode(), "enUS") == 0, "English language code");
    Check(strcmp(D3UiLocalize("Mods"), "Mods") == 0, "English stays English");
    Check(strcmp(D3UiLocalizeValue("map_overlay_zoom", "Close"), "Close") == 0, "English value stays English");

    CheckLanguage("enGB", "Window and frame rate", "Close", "Close", "Fixed monster levels",
                  " Season %d ends in %d day%s.", "{icon:bullet} Add a new property", "PS4 pack");
    CheckLanguage("deDE", "Fenster und Bildrate", "Schließen", "Nah", "Feste Monsterstufen",
                  " Saison %d: noch %d Tag(e).", "{icon:bullet} Neue Eigenschaft hinzufügen", "PS4-Paket");
    CheckLanguage("frFR", "Fenêtre et fréquence d'images", "Fermer", "Proche", "Niveaux de monstres fixes",
                  " La saison %d se termine dans %d jour%s.", "{icon:bullet} Ajouter une nouvelle propriété", "Pack PS4");
    CheckLanguage("esES", "Ventana y tasa de fotogramas", "Cerrar", "Cerca", "Niveles de monstruos fijos",
                  " La temporada %d termina en %d día%s.", "{icon:bullet} Añadir una nueva propiedad", "Paquete PS4");
    CheckLanguage("esMX", "Ventana y tasa de fotogramas", "Cerrar", "Cerca", "Niveles de monstruos fijos",
                  " La temporada %d termina en %d día%s.", "{icon:bullet} Añadir una nueva propiedad", "Paquete PS4");
    CheckLanguage("itIT", "Finestra e frame rate", "Chiudi", "Vicino", "Livelli mostri fissi",
                  " La stagione %d termina tra %d giorno/i.", "{icon:bullet} Aggiungi una nuova proprietà", "Pacchetto PS4");
    CheckLanguage("ptBR", "Janela e taxa de quadros", "Fechar", "Perto", "Níveis de monstros fixos",
                  " A temporada %d termina em %d dia%s.", "{icon:bullet} Adicionar uma nova propriedade", "Pacote PS4");
    CheckLanguage("plPL", "Okno i liczba klatek na sekundę", "Zamknij", "Blisko", "Stałe poziomy potworów",
                  " Sezon %d: pozostało %d dzień/dni.", "{icon:bullet} Dodaj nową właściwość", "Pakiet PS4");

    CheckLeave("enGB", "leave");
    CheckLeave("ruRU", "Оставлять");
    CheckLeave("deDE", "Liegen lassen");
    CheckLeave("frFR", "Laisser");
    CheckLeave("esES", "Dejar");
    CheckLeave("esMX", "Dejar");
    CheckLeave("itIT", "Lascia");
    CheckLeave("ptBR", "Deixar");
    CheckLeave("plPL", "Zostaw");

    g_language = "jaJP";
    Check(strcmp(D3UiLocalize("Mods"), "Mods") == 0, "Other language falls back to English");
    CheckTable("ruRU", sgarCheckRu, sizeof(sgarCheckRu) / sizeof(sgarCheckRu[0]), "Russian table");
    CheckTable("deDE", sgarCheckDe, sizeof(sgarCheckDe) / sizeof(sgarCheckDe[0]), "German table");
    CheckTable("frFR", sgarCheckFr, sizeof(sgarCheckFr) / sizeof(sgarCheckFr[0]), "French table");
    CheckTable("esES", sgarCheckEs, sizeof(sgarCheckEs) / sizeof(sgarCheckEs[0]), "Spanish table");
    CheckTable("esMX", sgarCheckEs, sizeof(sgarCheckEs) / sizeof(sgarCheckEs[0]), "Latin American Spanish table");
    CheckTable("itIT", sgarCheckIt, sizeof(sgarCheckIt) / sizeof(sgarCheckIt[0]), "Italian table");
    CheckTable("ptBR", sgarCheckPt, sizeof(sgarCheckPt) / sizeof(sgarCheckPt[0]), "Portuguese table");
    CheckTable("plPL", sgarCheckPl, sizeof(sgarCheckPl) / sizeof(sgarCheckPl[0]), "Polish table");
    CheckTableKeys(sgarCheckDe, sizeof(sgarCheckDe) / sizeof(sgarCheckDe[0]),
                   sgarCheckRu, sizeof(sgarCheckRu) / sizeof(sgarCheckRu[0]), "German keys");
    CheckTableKeys(sgarCheckFr, sizeof(sgarCheckFr) / sizeof(sgarCheckFr[0]),
                   sgarCheckRu, sizeof(sgarCheckRu) / sizeof(sgarCheckRu[0]), "French keys");
    CheckTableKeys(sgarCheckEs, sizeof(sgarCheckEs) / sizeof(sgarCheckEs[0]),
                   sgarCheckRu, sizeof(sgarCheckRu) / sizeof(sgarCheckRu[0]), "Spanish keys");
    CheckTableKeys(sgarCheckIt, sizeof(sgarCheckIt) / sizeof(sgarCheckIt[0]),
                   sgarCheckRu, sizeof(sgarCheckRu) / sizeof(sgarCheckRu[0]), "Italian keys");
    CheckTableKeys(sgarCheckPt, sizeof(sgarCheckPt) / sizeof(sgarCheckPt[0]),
                   sgarCheckRu, sizeof(sgarCheckRu) / sizeof(sgarCheckRu[0]), "Portuguese keys");
    CheckTableKeys(sgarCheckPl, sizeof(sgarCheckPl) / sizeof(sgarCheckPl[0]),
                   sgarCheckRu, sizeof(sgarCheckRu) / sizeof(sgarCheckRu[0]), "Polish keys");

    g_language = "enUS";
    Check(D3UiTitleCaseEnabled() == 1, "English (US) title case");
    g_language = "enGB";
    Check(D3UiTitleCaseEnabled() == 1, "English (UK) title case");
    g_language = "ruRU";
    Check(D3UiTitleCaseEnabled() == 0, "Russian keeps its own capitals");
    g_language = "deDE";
    Check(D3UiTitleCaseEnabled() == 0, "German keeps its own capitals");
    g_language = "frFR";
    Check(D3UiTitleCaseEnabled() == 0, "French keeps its own capitals");
    g_language = "esES";
    Check(D3UiTitleCaseEnabled() == 0, "Spanish keeps its own capitals");
    g_language = "esMX";
    Check(D3UiTitleCaseEnabled() == 0, "Latin American Spanish keeps its own capitals");
    g_language = "itIT";
    Check(D3UiTitleCaseEnabled() == 0, "Italian keeps its own capitals");
    g_language = "ptBR";
    Check(D3UiTitleCaseEnabled() == 0, "Portuguese keeps its own capitals");
    g_language = "plPL";
    Check(D3UiTitleCaseEnabled() == 0, "Polish keeps its own capitals");
    g_language = "jaJP";
    Check(D3UiTitleCaseEnabled() == 0, "Unsupported language keeps its own capitals");

    g_language = nullptr;
    Check(strcmp(D3UiLanguageCode(), "enUS") == 0, "Unknown locale falls back to enUS");
    Check(D3UiTitleCaseEnabled() == 1, "Missing locale uses English title case");

    if (!s_fails)
    {
        printf("Localization test passed\n");
    }
    return s_fails ? 1 : 0;
}
