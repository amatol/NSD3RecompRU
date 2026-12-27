// Enchanting and sockets (issue 599): what the Mystic and Ramaladni's Gift may do beyond the
// game's rules. src/mods/enchanting.cpp says how an item keeps it.
#pragma once

#include "X/Common/ActorCommonData.h"
#include "X/Common/Player.h"

namespace D3 { namespace Items { class Generator; } }

// Stands for "a new property" where the Mystic's screen and messages name the property to replace.
static const GBID D3_ENCHANT_ADD = 0x7d3e00ad;
static const int32 D3_ENCHANT_MAX_PROPERTIES = 6;  // the game's own most (base affixes it loads)
static const int32 D3_ENCHANT_MAX_SOCKETS = 3;     // the most any item has (chests)

bool D3ModEnchantRework();  // setting enchant_rework
bool D3ModEnchantList();    // setting enchant_list
int32 D3ModEnchantPrice();  // how many times the normal cost an enchant is

// The property an item really has in place of the base property gbidBase (itself, if it was never
// enchanted). GBID_NONE for D3_ENCHANT_ADD.
GBID D3ModEnchantEffective(const ActorCommonData & tACDItem, GBID gbidBase);
bool D3ModEnchantCanAdd(const ActorCommonData & tACDItem);

// Items.cpp: an item's extra enchants and sockets, from its generator and back.
void D3ModEnchantLoad(ActorCommonData & tACDItem, const D3::Items::Generator & tGenerator);
bool D3ModEnchantReplaced(const ActorCommonData & tACDItem, int32 nSlot, GBID * pgbidNew = NULL, uint32 * pdwSeed = NULL);
bool D3ModEnchantReplaced(const D3::Items::Generator & tGenerator, int32 nSlot);
int32 D3ModEnchantSocketTotal(const D3::Items::Generator & tGenerator, int32 nSockets);
int32 D3ModEnchantSocketTotal(const ActorCommonData & tACDItem, int32 nSockets);
bool D3ModEnchantIsExtraKey(const ActorCommonData & tACDItem, int32 nAttribKey);

// Makes room in the generator's one enchant record for the property gbidBase, keeping the record
// it held. For D3_ENCHANT_ADD it adds a property first and sets gbidBase to it.
void D3ModEnchantPrepare(D3::Items::Generator & tGenerator, GBID & gbidBase, GBID gbidPlaceholder);

// Ramaladni's Gift on an item that has sockets already (setting gift_sockets).
bool D3ModGiftSockets();
bool D3ModGiftCanAddTo(const ActorCommonData & tACDItem);
void D3ModGiftAddSocket(D3::Items::Generator & tGenerator);

// The offers, which can be more than the game's message holds: the server sends them in parts
// (D3EnchantSend, enchanting_server.inc) and the client collects them. True once all are here.
int32 D3ModEnchantPart(int32 nInPart, int32 nFirst, int32 nTotal);
bool D3ModEnchantCollect(const EnchantAffixChoice * ptChoices, int32 nCount);
const EnchantAffixChoice * D3ModEnchantOffers();
int32 D3ModEnchantOfferCount();
