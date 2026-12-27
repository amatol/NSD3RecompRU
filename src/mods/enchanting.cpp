// Enchanting and sockets (issue 599), three settings:
//   enchant_rework  the Mystic can replace every property of an item, not only the first one
//                   chosen, with primary or secondary properties alike, and can add properties
//                   to an item that has fewer than six;
//   enchant_list    the Mystic offers every property the item can have, at three times the
//                   cost, instead of two at random;
//   gift_sockets    Ramaladni's Gift also goes on items that have sockets, one more each time,
//                   up to three.
//
// How an item keeps it. The game never stores a property's value: it stores the item's seed and
// the list of its base properties, and rolls them again in order each time the item is made.
// Replacing one in the list would change the rolls of the ones after it. Its own enchant is a
// record beside the list (old property, new property, seed): the old one still takes its turn at
// the dice but gives nothing, and the new one rolls from the record's seed. There is room for one.
// This mod keeps the same kind of record for the item's other properties, in a list the game has
// for soul shards only ("unlockable" affixes, pairs of numbers): it saves that list for every
// item but reads it back only for shards. So:
//   - the rest of the item never changes when one property does;
//   - the game's own record always holds the last enchant, and the others are here;
//   - whatever the settings, enchants and sockets already made stay;
//   - a game without this mod ignores the pairs and shows those properties as they were first
//     (and drops the pairs when it saves the item).
// A property that is added goes at the end of the base list, so it moves no other roll.
//
// Pairs: key 0x7d3e00<slot><0 or 1>, the slot being the property's place in the base list; 0 is
// the new property and 1 its seed. Key 0x7d3e00ff is the number of extra sockets.
#include "enchanting.h"

#include "X/Common/Attributes/FastAttribute.h"
#include "X/Common/Definitions/GameBalanceDefinition.h"
#include "X/Common/Items.h"
#include "X/Common/Protobuf/Items.pb.h"

#include <algorithm>
#include <utility>
#include <vector>

int32 ItemAffixGetNumSockets(GBID gbidItem, GBID gbidAffix);  // X/Common/Items.cpp
GBID ItemGetEnchantedAffixOld(const ActorCommonData & tACDItem);  // X/Common/Items.cpp

namespace {
const int32 KEY_FIRST = 0x7d3e0000;
const int32 KEY_SOCKETS = 0x7d3e00ff;
const int32 PRICE_LIST = 3;

int32 KeyNew(int32 nSlot) { return KEY_FIRST | (nSlot << 4); }
int32 KeySeed(int32 nSlot) { return KEY_FIRST | (nSlot << 4) | 1; }
bool IsKey(int32 nKey) { return (nKey & ~0xff) == KEY_FIRST; }

bool Find(const ActorCommonData & tACDItem, int32 nKey, int32 & nValue)
{
    if (tACDItem.unk_2c0.empty())
    {
        return false;
    }
    const auto it = tACDItem.unk_2c0.find(nKey);
    if (it == tACDItem.unk_2c0.end())
    {
        return false;
    }
    nValue = it->second.unk_0;
    return true;
}

bool Find(const D3::Items::Generator & tGenerator, int32 nKey, int32 & nValue)
{
    for (int32 i = 0; i < tGenerator.unlockable_random_affix_properties_size(); i++)
    {
        if (tGenerator.unlockable_random_affix_properties(i).affix() == nKey)
        {
            nValue = tGenerator.unlockable_random_affix_properties(i).unlock_rank();
            return true;
        }
    }
    return false;
}

template <class T> bool Replaced(const T & tItem, int32 nSlot, GBID & gbidNew, uint32 & dwSeed)
{
    int32 nSeed = 0;
    if (nSlot < 0 || nSlot >= D3_ENCHANT_MAX_PROPERTIES || !Find(tItem, KeyNew(nSlot), gbidNew) ||
        !Find(tItem, KeySeed(nSlot), nSeed) || nSeed == 0)
    {
        return false;
    }
    dwSeed = (uint32)nSeed;
    return true;
}

typedef std::vector<std::pair<int32, int32>> Pairs;

Pairs Read(const D3::Items::Generator & tGenerator)
{
    Pairs pairs;
    for (int32 i = 0; i < tGenerator.unlockable_random_affix_properties_size(); i++)
    {
        pairs.emplace_back(tGenerator.unlockable_random_affix_properties(i).affix(),
                           tGenerator.unlockable_random_affix_properties(i).unlock_rank());
    }
    return pairs;
}

void Write(D3::Items::Generator & tGenerator, const Pairs & pairs)
{
    tGenerator.clear_unlockable_random_affix_properties();
    for (const auto & pair : pairs)
    {
        D3::Items::UnlockableRandomAffixProperties * pt = tGenerator.add_unlockable_random_affix_properties();
        pt->set_affix(pair.first);
        pt->set_unlock_rank(pair.second);
    }
}

void Drop(Pairs & pairs, int32 nKey)
{
    pairs.erase(std::remove_if(pairs.begin(), pairs.end(), [nKey](const std::pair<int32, int32> & p) { return p.first == nKey; }), pairs.end());
}

int32 SlotOf(const D3::Items::Generator & tGenerator, GBID gbidBase)
{
    for (int32 i = 0; i < tGenerator.base_affixes_size(); i++)
    {
        if (tGenerator.base_affixes(i) == gbidBase)
        {
            return i;
        }
    }
    return -1;
}

std::vector<EnchantAffixChoice> gOffers;  // the client's, as they arrive
}  // namespace

bool D3ModEnchantRework() { return d3_mod_on("enchant_rework") != 0; }
bool D3ModEnchantList() { return d3_mod_on("enchant_list") != 0; }
bool D3ModGiftSockets() { return d3_mod_on("gift_sockets") != 0; }
int32 D3ModEnchantPrice() { return D3ModEnchantList() ? PRICE_LIST : 1; }

GBID D3ModEnchantEffective(const ActorCommonData & tACDItem, GBID gbidBase)
{
    if (gbidBase == D3_ENCHANT_ADD)
    {
        return GBID_NONE;
    }
    if (ItemHasEnchantedAffix(tACDItem) && ItemGetEnchantedAffixOld(tACDItem) == gbidBase)
    {
        return ItemGetEnchantedAffixNew(tACDItem);
    }
    int32 nSlot = 0;
    for (POS pos = tACDItem.listIdentifiedAffixGBIDs.GetHeadPosition(); pos; nSlot++)
    {
        if (tACDItem.listIdentifiedAffixGBIDs.GetNext(pos) == gbidBase)
        {
            GBID gbidNew;
            uint32 dwSeed;
            return Replaced(tACDItem, nSlot, gbidNew, dwSeed) ? gbidNew : gbidBase;
        }
    }
    return gbidBase;
}

bool D3ModEnchantCanAdd(const ActorCommonData & tACDItem)
{
    return D3ModEnchantRework() && tACDItem.listIdentifiedAffixGBIDs.Count() < D3_ENCHANT_MAX_PROPERTIES;
}

// Shards read their own list, in Items.cpp.
void D3ModEnchantLoad(ActorCommonData & tACDItem, const D3::Items::Generator & tGenerator)
{
    if (ItemIsUpgradeableJewel(tACDItem))
    {
        return;
    }
    for (const auto & pair : Read(tGenerator))
    {
        if (IsKey(pair.first))
        {
            ActorCommonData::Unk2c0Value & tValue = tACDItem.unk_2c0[pair.first];
            tValue.unk_0 = pair.second;
            tValue.unk_4 = TRUE;
        }
    }
}

bool D3ModEnchantReplaced(const ActorCommonData & tACDItem, int32 nSlot, GBID * pgbidNew, uint32 * pdwSeed)
{
    GBID gbidNew;
    uint32 dwSeed;
    if (tACDItem.unk_2c0.empty() || !Replaced(tACDItem, nSlot, gbidNew, dwSeed))
    {
        return false;
    }
    if (pgbidNew)
    {
        *pgbidNew = gbidNew;
    }
    if (pdwSeed)
    {
        *pdwSeed = dwSeed;
    }
    return true;
}

bool D3ModEnchantReplaced(const D3::Items::Generator & tGenerator, int32 nSlot)
{
    GBID gbidNew;
    uint32 dwSeed;
    return Replaced(tGenerator, nSlot, gbidNew, dwSeed);
}

// nSockets: the sockets the item has by the game's own count, without the extra enchants'.
int32 D3ModEnchantSocketTotal(const D3::Items::Generator & tGenerator, int32 nSockets)
{
    if (!(tGenerator.flags() & (1 << IGF_ADD_SOCKETS_BIT)))
    {
        for (int32 i = 0; i < D3_ENCHANT_MAX_PROPERTIES; i++)
        {
            GBID gbidNew;
            uint32 dwSeed;
            if (Replaced(tGenerator, i, gbidNew, dwSeed))
            {
                nSockets += ItemAffixGetNumSockets(tGenerator.gb_handle().gbid(), gbidNew);
            }
        }
    }
    int32 nExtra = 0;
    return Find(tGenerator, KEY_SOCKETS, nExtra) && nExtra > 0 ? std::max(nSockets, std::min(nSockets + nExtra, D3_ENCHANT_MAX_SOCKETS)) : nSockets;
}

// nSockets: the sockets the item has once all its properties are on it.
int32 D3ModEnchantSocketTotal(const ActorCommonData & tACDItem, int32 nSockets)
{
    int32 nExtra = 0;
    return Find(tACDItem, KEY_SOCKETS, nExtra) && nExtra > 0 ? std::max(nSockets, std::min(nSockets + nExtra, D3_ENCHANT_MAX_SOCKETS)) : nSockets;
}

bool D3ModEnchantIsExtraKey(const ActorCommonData & tACDItem, int32 nAttribKey)
{
    if (tACDItem.unk_2c0.empty() || (nAttribKey & 0xfff) == 0xfff)
    {
        return false;
    }
    for (int32 i = 0; i < D3_ENCHANT_MAX_PROPERTIES; i++)
    {
        GBID gbidNew;
        if (!D3ModEnchantReplaced(tACDItem, i, &gbidNew))
        {
            continue;
        }
        ScopedItemAffixLockR pdefAffix(gbidNew);
        for (int32 j = 0; pdefAffix && j < 4; j++)
        {
            const AttributeSpecifier & tAttribute = pdefAffix->ptAffixAttributes[j];
            if (tAttribute.eAttribute != -1 && MakeAttribKey(tAttribute.eAttribute, tAttribute.nParam).nValue == nAttribKey)
            {
                return true;
            }
        }
    }
    return false;
}

void D3ModEnchantPrepare(D3::Items::Generator & tGenerator, GBID & gbidBase, GBID gbidPlaceholder)
{
    if (gbidBase == D3_ENCHANT_ADD)
    {
        gbidBase = gbidPlaceholder;
        tGenerator.add_base_affixes(gbidPlaceholder);
    }
    Pairs pairs = Read(tGenerator);
    const int32 nSlot = SlotOf(tGenerator, gbidBase);
    const int32 nHeld = tGenerator.enchanted_affix_old() == GBID_NONE ? -1 : SlotOf(tGenerator, tGenerator.enchanted_affix_old());
    if (nHeld >= 0 && nHeld != nSlot && tGenerator.enchanted_affix_seed() != 0)
    {
        Drop(pairs, KeyNew(nHeld));
        Drop(pairs, KeySeed(nHeld));
        pairs.emplace_back(KeyNew(nHeld), tGenerator.enchanted_affix_new());
        pairs.emplace_back(KeySeed(nHeld), (int32)tGenerator.enchanted_affix_seed());
    }
    Drop(pairs, KeyNew(nSlot));
    Drop(pairs, KeySeed(nSlot));
    Write(tGenerator, pairs);
}

bool D3ModGiftCanAddTo(const ActorCommonData & tACDItem)
{
    return D3ModGiftSockets() && tACDItem.AttributesGetInt(ATTRIBUTE_SOCKETS) < D3_ENCHANT_MAX_SOCKETS;
}

void D3ModGiftAddSocket(D3::Items::Generator & tGenerator)
{
    int32 nExtra = 0;
    Find(tGenerator, KEY_SOCKETS, nExtra);
    Pairs pairs = Read(tGenerator);
    Drop(pairs, KEY_SOCKETS);
    pairs.emplace_back(KEY_SOCKETS, std::max(nExtra, 0) + 1);
    Write(tGenerator, pairs);
}

// A part's count is the game's (the low byte) when the offers fit in one message, as they always
// do without the list; otherwise it also carries where the part goes and how many there are.
int32 D3ModEnchantPart(int32 nInPart, int32 nFirst, int32 nTotal)
{
    return nInPart == nTotal ? nInPart : nInPart | (nTotal << 8) | (nFirst << 20);
}

bool D3ModEnchantCollect(const EnchantAffixChoice * ptChoices, int32 nCount)
{
    const int32 nInPart = nCount & 0xff;
    const int32 nTotal = nCount >> 8 ? (nCount >> 8) & 0xfff : nInPart;
    const int32 nFirst = (nCount >> 20) & 0x7ff;
    if (nFirst == 0)
    {
        gOffers.clear();
    }
    if (nInPart > 6 || nFirst != (int32)gOffers.size())
    {
        return false;
    }
    gOffers.insert(gOffers.end(), ptChoices, ptChoices + nInPart);
    return (int32)gOffers.size() >= nTotal;
}

const EnchantAffixChoice * D3ModEnchantOffers() { return gOffers.data(); }
int32 D3ModEnchantOfferCount() { return (int32)gOffers.size(); }
