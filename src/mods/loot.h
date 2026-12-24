// The loot filter (issue 404): what both the game (src/mods/salvage.cpp) and the F10 overlay's
// Loot Filter page (src/host/overlay_loot.cpp) need to know. Plain C++ only: the overlay is
// built without the game's headers.
//
// The wishlist lives in <save folder>/wishlist.txt, written by the overlay and read by the game
// (again whenever it changes). Each block is one wished-for item, in salvage.txt's language:
//
//     Keep Oculus Ring
//     item = Unique_Ring_017_x1           # the item's names in the game's data (or as shown)
//     ancient = only                      # optional: only ancient or primal ones (or "only primal")
//     stat = crit_chance                  # optional: only ones that rolled all of these stats
//
// A wishlisted item is always kept (never salvaged) and picked up when walked over, and a
// message says so when one drops.
#pragma once

#include <string>
#include <vector>

namespace D3ModLoot {

// The stats a wish (or a "stat =" rule) can ask for. The game side maps each key to the
// attributes its affixes give (src/mods/salvage.cpp, kStatAttributes), in the same order.
struct Stat
{
    const char * key;
    const char * label;
};

static const Stat kStats[] = {
    {"str", "Сила"},
    {"dex", "Ловкость"},
    {"int", "Интеллект"},
    {"vit", "Живучесть"},
    {"crit_chance", "Шанс критического удара"},
    {"crit_damage", "Критический урон"},
    {"attack_speed", "Скорость атаки"},
    {"cooldown", "Сокращение перезарядки"},
    {"resource_cost", "Снижение затрат ресурса"},
    {"area_damage", "Урон по области"},
    {"elite_damage", "Урон элите"},
    {"elite_reduction", "Снижение урона от элиты"},
    {"elemental_damage", "Стихийный урон навыков (огонь, холод...)"},
    {"skill_damage", "Урон одного навыка"},
    {"damage_percent", "Урон оружия %"},
    {"weapon_damage", "Добавленный урон (мин–макс)"},
    {"life_percent", "Здоровье %"},
    {"life_per_hit", "Здоровье за попадание"},
    {"life_per_kill", "Здоровье за убийство"},
    {"life_regen", "Восстановление здоровья"},
    {"all_resist", "Сопротивление всем стихиям"},
    {"resist", "Сопротивление одной стихии"},
    {"armor", "Броня"},
    {"movement", "Скорость передвижения"},
    {"sockets", "Гнёзда"},
    {"pickup_radius", "Радиус подбора"},
    {"melee_reduction", "Снижение урона в ближнем бою"},
    {"ranged_reduction", "Снижение урона на расстоянии"},
    {"globe_health", "Лечение сфер здоровья"},
    {"thorns", "Шипы"},
    {"block", "Шанс блокировать"},
    {"gold_find", "Поиск золота"},
    {"magic_find", "Поиск магии"},
};
static const int kStatCount = (int)(sizeof(kStats) / sizeof(kStats[0]));

// One legendary or set item the wishlist can name: the name shown in the game, the names of
// its rows in the game's data (old copies and class versions share a shown name), its item
// type as shown, and "legendary" or "set".
struct CatalogItem
{
    std::string display;
    std::vector<std::string> names;
    std::string type;
    std::string rarity;
};

}  // namespace D3ModLoot

// The game's list of legendary and set items, for the overlay. false until it is ready: the
// game builds it on its own thread once asked, and only while a game is running.
bool D3ModLootCatalog(std::vector<D3ModLoot::CatalogItem> & items);
