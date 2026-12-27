// The Mystic's offers beyond the game's (issue 599, src/mods/enchanting.cpp). Included at the
// end of the patched X/Server/Crafting/SItemCrafting.cpp, for its declarations.
#include <algorithm>
#include <map>
#include <vector>

namespace {
struct D3EnchantOffers
{
    std::vector<EnchantAffixChoice> arChoices;  // empty: the game's own, in the player's vendor data
    std::vector<GBID> arValid;                  // every property that could have been offered
};
std::map<ACDID, D3EnchantOffers> gD3EnchantOffers;  // by hero; the server's thread only
const size_t D3_ENCHANT_MAX_OFFERS = 200;
}  // namespace

// One offer for each different property (the same stats, whatever the size of the roll) in the
// list, at the best roll the item can have; primary ones first. Returns how many there are now.
static int32 D3EnchantListAll(std::vector<EnchantAffixChoice> & arChoices, const LootSpecifier & tSpecifier, const GBHandleList & lstAffixes)
{
    std::vector<GBID> arBest;
    for (POS pos = lstAffixes.GetHeadPosition(); pos;)
    {
        const GBID gbid = lstAffixes.GetNext(pos).gbid;
        ScopedItemAffixLockR pdefAffix(gbid);
        if (!pdefAffix || LootGetAffixFrequencyWeight(pdefAffix, &tSpecifier) <= 0)
        {
            continue;
        }
        bool bNew = true;
        for (GBID & gbidBest : arBest)
        {
            ScopedItemAffixLockR pdefBest(gbidBest);
            bool bSame = true;
            for (int32 i = 0; i < 4 && bSame; i++)
            {
                bSame = pdefBest->ptAffixAttributes[i] == pdefAffix->ptAffixAttributes[i];
            }
            if (bSame)
            {
                bNew = false;
                if (pdefAffix->nAffixLevelMin > pdefBest->nAffixLevelMin)
                {
                    gbidBest = gbid;
                }
                break;
            }
        }
        if (bNew && arBest.size() < D3_ENCHANT_MAX_OFFERS)
        {
            arBest.push_back(gbid);
        }
    }
    std::stable_partition(arBest.begin(), arBest.end(), [](GBID gbid) {
        ScopedItemAffixLockR pdefAffix(gbid);
        return pdefAffix->eAffixGroup != AFFIXGROUP_MINOR;
    });
    for (const GBID gbid : arBest)
    {
        // The game's own pick, from a list of one: a legendary's properties go up a rank there.
        GBHandleList lstOne(GBGetHandlePool());
        lstOne.AddTail_Tracked(GBHandle(GB_AFFIXES, gbid));
        AffixType eLast = -1;
        EnchantAffixChoice tChoice;
        tChoice.gbidAffix = LootChooseAffixFromList(tSpecifier, eLast, lstOne, 1);
        tChoice.dwSeed = RandGetDWord(SGameGlobalsGet().rng) | 1;
        if (tChoice.gbidAffix != GBID_NONE)
        {
            arChoices.push_back(tChoice);
        }
    }
    return (int32)arChoices.size();
}

int32 D3EnchantOffer(Player & tPlayer, const LootSpecifier & tSpecifier, const GBHandleList & lstAffixes, int32 nCount)
{
    D3EnchantOffers & tOffers = gD3EnchantOffers[tPlayer.idPlayerACD];
    tOffers.arChoices.clear();
    tOffers.arValid.clear();
    for (POS pos = lstAffixes.GetHeadPosition(); pos;)
    {
        tOffers.arValid.push_back(lstAffixes.GetNext(pos).gbid);
    }
    if (!D3ModEnchantList())
    {
        return nCount;
    }
    EnchantAffixChoice tKeep;  // the first choice is always to leave the item as it is
    tKeep.gbidAffix = GBID_NONE;
    tKeep.dwSeed = 0;
    tOffers.arChoices.push_back(tKeep);
    return D3EnchantListAll(tOffers.arChoices, tSpecifier, lstAffixes);
}

void D3EnchantSend(Player & tPlayer, const PlayerList & listDestPlayers, EnchantAffixChooseMessage & tMessage)
{
    const std::vector<EnchantAffixChoice> & arChoices = gD3EnchantOffers[tPlayer.idPlayerACD].arChoices;
    if (arChoices.empty())
    {
        MessageSendToClient(listDestPlayers, SMSG_CHOOSE_ENCHANT_AFFIX, &tMessage, sizeof(tMessage));
        return;
    }
    const int32 nTotal = (int32)arChoices.size();
    tPlayer.tVendorData.nEnchantAffixChoicesCount = nTotal;
    for (int32 nFirst = 0; nFirst < nTotal; nFirst += 6)
    {
        const int32 nInPart = Math::Min(nTotal - nFirst, 6);
        for (int32 i = 0; i < nInPart; i++)
        {
            tMessage.tEnchantAffixChoices[i] = arChoices[nFirst + i];
        }
        tMessage.nEnchantAffixChoicesCount = D3ModEnchantPart(nInPart, nFirst, nTotal);
        MessageSendToClient(listDestPlayers, SMSG_CHOOSE_ENCHANT_AFFIX, &tMessage, sizeof(tMessage));
    }
}

const EnchantAffixChoice & D3EnchantChoice(const Player & tPlayer, int32 nChoice)
{
    const std::vector<EnchantAffixChoice> & arChoices = gD3EnchantOffers[tPlayer.idPlayerACD].arChoices;
    return nChoice < (int32)arChoices.size() ? arChoices[nChoice] : tPlayer.tVendorData.tEnchantAffixChoices[Math::Min(nChoice, 5)];
}

// The property an added one stands on in the item's base list. That list finds a property by its
// name, so it must be one that isn't in it: the new property itself unless an enchanted-away one
// has the same name.
GBID D3EnchantPlaceholder(const Player & tPlayer, const ActorCommonData & tACDItem, GBID gbidChoice)
{
    std::vector<GBID> arBase;
    for (POS pos = tACDItem.listIdentifiedAffixGBIDs.GetHeadPosition(); pos;)
    {
        arBase.push_back(tACDItem.listIdentifiedAffixGBIDs.GetNext(pos));
    }
    const auto Free = [&arBase](GBID gbid) { return std::find(arBase.begin(), arBase.end(), gbid) == arBase.end(); };
    if (Free(gbidChoice))
    {
        return gbidChoice;
    }
    for (const GBID gbid : gD3EnchantOffers[tPlayer.idPlayerACD].arValid)
    {
        if (Free(gbid))
        {
            return gbid;
        }
    }
    return GBID_NONE;
}
