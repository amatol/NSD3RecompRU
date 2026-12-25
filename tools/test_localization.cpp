// Tests the UI localization tables and language selection (src/mods/localization.h) without
// the game or assets. Run with src/mods/localization.cpp:
//   c++ -std=c++17 -I src tools/test_localization.cpp src/mods/localization.cpp -o test_localization
#include <stdio.h>
#include <string.h>

#include "mods/localization.h"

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

    g_language = "deDE";
    Check(strcmp(D3UiLocalize("Mods"), "Mods") == 0, "Other language falls back to English");
    g_language = nullptr;
    Check(strcmp(D3UiLanguageCode(), "enUS") == 0, "Unknown locale falls back to enUS");

    if (!s_fails)
    {
        printf("Localization test passed\n");
    }
    return s_fails ? 1 : 0;
}
