// The Mystic's lists beyond the game's (issue 599, src/mods/enchanting.cpp). Included at the end
// of the patched X/Client/UserInterface/Interface/UIEnchantCommon.cpp, for its declarations.
#include <vector>

// The text of the property gbidAffix of the item tGenerator makes.
static CRefString D3EnchantText(const D3::Items::Generator & tGenerator, const std::vector<GBID> & arAffixes, PlayerClass ePlayerClass, std::vector<CRefString> & arText)
{
    ItemAffixFastAttribMap arGroups(16, NULL);
    const ACDID idACDNewItem = CItemGenerate((ACDNetworkName)0x2e38, tGenerator, &arGroups);
    if (ACDTryToGet(idACDNewItem) != NULL)
    {
        ACDDelete(idACDNewItem, FALSE);
    }
    const CRefString sPrefix("{icon:bullet} ");
    for (const GBID gbid : arAffixes)
    {
        CRefString sText;
        AttribGroupID idGroup;
        if (arGroups.Lookup(gbid, idGroup))
        {
            sText = ItemGetAttributeTip(sPrefix.str(), idGroup, -1, TRUE);
            sText += ItemGetPowerBonusAttributeDescriptions(sPrefix, NULL, idGroup, -1, ePlayerClass, TRUE, NULL, NULL);
        }
        arText.push_back(sText);
    }
    for (POS pos = arGroups.GetStartAssoc(); pos;)
    {
        GBID gbid;
        AttribGroupID idGroup;
        arGroups.GetNextAssoc(pos, gbid, idGroup);
        FastAttribGroupDelete(idGroup);
    }
    return arText.empty() ? CRefString("") : arText[0];
}

namespace UIEnchant {

// The properties to choose from: all of the item's, each as it is now, and an empty place.
bool D3EnumItemAffixes(ACDID idACDItem, PlayerClass ePlayerClass, AffixInfoArray & arAffixes)
{
    ActorCommonData * ptACDItem = ACDTryToGet(idACDItem);
    if (!D3ModEnchantRework() || ptACDItem == NULL)
    {
        return false;
    }
    blz::vector<int, blz::allocator<int> > arBase;
    for (POS pos = ptACDItem->listIdentifiedAffixGBIDs.GetHeadPosition(); pos;)
    {
        const GBID gbid = ptACDItem->listIdentifiedAffixGBIDs.GetNext(pos);
        if (!ItemIsAffixInherent(*ptACDItem, gbid, TRUE))
        {
            arBase.push_back(gbid);
        }
    }
    blzext::vector_sort(arBase, ItemCompareAffixes);

    std::vector<GBID> arEffective;
    for (uint32 i = 0; i < arBase.size(); i++)
    {
        arEffective.push_back(D3ModEnchantEffective(*ptACDItem, arBase[i]));
    }
    D3::Items::Generator tGenerator;
    ItemGeneratorPopulateFromACDID(*ptACDItem, tGenerator, TRUE);
    std::vector<CRefString> arText;
    D3EnchantText(tGenerator, arEffective, ePlayerClass, arText);
    for (uint32 i = 0; i < arBase.size(); i++)
    {
        arAffixes.push_back(AffixInfo(arBase[i], FALSE, arText[i]));
    }
    if (D3ModEnchantCanAdd(*ptACDItem) && ptACDItem->listIdentifiedAffixGBIDs.Count() > 0)
    {
        CRefString sAdd(D3UiLocalize("{icon:bullet} Add a new property"));
        arAffixes.push_back(AffixInfo(D3_ENCHANT_ADD, FALSE, sAdd));
    }
    return true;
}

// The offers for gbidSelected, as the item would have them.
bool D3EnumReplacementItemAffixes(ACDID idACDItem, PlayerClass ePlayerClass, GBID gbidSelected,
                                  const EnchantAffixChoice * ptChoices, int32 nChoices,
                                  AffixInfoArray & arAffixes, int32 & nOriginalIndex)
{
    ActorCommonData * ptACDItem = ACDTryToGet(idACDItem);
    if ((!D3ModEnchantRework() && !D3ModEnchantList() && nChoices <= 3) || ptACDItem == NULL)
    {
        return false;
    }
    D3::Items::Generator tBase;
    ItemGeneratorPopulateFromACDID(*ptACDItem, tBase, TRUE);
    for (int32 i = 0; i < nChoices; i++)
    {
        D3::Items::Generator tGenerator(tBase);
        GBID gbidShown = ptChoices[i].gbidAffix;
        CRefString sText;
        if (gbidShown == GBID_NONE)
        {
            nOriginalIndex = i;
            gbidShown = D3ModEnchantEffective(*ptACDItem, gbidSelected);
            if (gbidSelected == D3_ENCHANT_ADD)
            {
                gbidShown = D3_ENCHANT_ADD;
                sText = D3UiLocalize("{icon:bullet} Leave it empty");
            }
        }
        else
        {
            GBID gbidBase = gbidSelected;
            D3ModEnchantPrepare(tGenerator, gbidBase, gbidShown);
            tGenerator.set_enchanted_affix_old(gbidBase);
            tGenerator.set_enchanted_affix_new(gbidShown);
            tGenerator.set_enchanted_affix_seed(ptChoices[i].dwSeed);
        }
        if (gbidShown != D3_ENCHANT_ADD)
        {
            std::vector<CRefString> arText;
            sText = D3EnchantText(tGenerator, std::vector<GBID>(1, gbidShown), ePlayerClass, arText);
        }
        arAffixes.push_back(AffixInfo(gbidShown, FALSE, sText));
    }
    return true;
}

}  // namespace UIEnchant
