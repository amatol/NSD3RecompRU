// Runtime language selection for the mods' menus (src/mods/localization.h).
#include "localization.h"

#include <ctype.h>
#include <stddef.h>
#include <string.h>

// The game's text language (src/mods/language_packs.cpp). Weak so test programs that link
// this file without the game still build, and fall back to English.
const char * D3TextLanguage() __attribute__((weak));

namespace {

struct UiPair
{
    const char * szEnglish;
    const char * szLocalized;
};

struct UiValuePair
{
    const char * szSetting;
    const char * szLabel;
    const char * szLocalized;
};

struct UiLanguage
{
    const char * szPrefix;  // first letters of the game's locale code ("ru" for ruRU)
    const UiPair * pPairs;
    size_t nPairs;
    const UiValuePair * pValues;
    size_t nValues;
};

#define D3UI(English, Localized) {English, Localized}
static const UiPair sgarRussian[] = {
#include "localization_ru.inc"
};
static const UiPair sgarPolish[] = {
#include "localization_pl.inc"
};
static const UiPair sgarGerman[] = {
#include "localization_de.inc"
};
static const UiPair sgarFrench[] = {
#include "localization_fr.inc"
};
static const UiPair sgarSpanish[] = {
#include "localization_es.inc"
};
static const UiPair sgarItalian[] = {
#include "localization_it.inc"
};
static const UiPair sgarPortuguese[] = {
#include "localization_pt.inc"
};
#undef D3UI

// Setting-specific value labels whose shared English word translates differently.
static const UiValuePair sgarRussianValues[] = {
    {"map_overlay_zoom", "Close", "Близко"},
};
static const UiValuePair sgarPolishValues[] = {
    {"map_overlay_zoom", "Close", "Blisko"},
};
static const UiValuePair sgarGermanValues[] = {
    {"map_overlay_zoom", "Close", "Nah"},
};
static const UiValuePair sgarFrenchValues[] = {
    {"map_overlay_zoom", "Close", "Proche"},
};
static const UiValuePair sgarSpanishValues[] = {
    {"map_overlay_zoom", "Close", "Cerca"},
};
static const UiValuePair sgarItalianValues[] = {
    {"map_overlay_zoom", "Close", "Vicino"},
};
static const UiValuePair sgarPortugueseValues[] = {
    {"map_overlay_zoom", "Close", "Perto"},
};

#define D3UI_LANG(Prefix, Table, Values) {Prefix, Table, sizeof(Table) / sizeof(Table[0]), Values, sizeof(Values) / sizeof(Values[0])}
#define D3UI_LANG_EN { "en", nullptr, 0, nullptr, 0 }
const UiLanguage sgarLanguages[] = {
    D3UI_LANG_EN,
    D3UI_LANG("ru", sgarRussian, sgarRussianValues),
    D3UI_LANG("pl", sgarPolish, sgarPolishValues),
    D3UI_LANG("de", sgarGerman, sgarGermanValues),
    D3UI_LANG("fr", sgarFrench, sgarFrenchValues),
    D3UI_LANG("es", sgarSpanish, sgarSpanishValues),
    D3UI_LANG("it", sgarItalian, sgarItalianValues),
    D3UI_LANG("pt", sgarPortuguese, sgarPortugueseValues),
};
#undef D3UI_LANG
#undef D3UI_LANG_EN

bool sMatchesLanguage(const char * szCode, const char * szPrefix)
{
    if (!szCode || !szPrefix)
    {
        return false;
    }
    for (; *szPrefix; szCode++, szPrefix++)
    {
        if (!*szCode || tolower((unsigned char)*szCode) != tolower((unsigned char)*szPrefix))
        {
            return false;
        }
    }
    return true;
}

const UiLanguage * sLanguage()
{
    const char * szCode = nullptr;
    if (D3TextLanguage)
    {
        szCode = D3TextLanguage();
    }
    if (!szCode || !*szCode)
    {
        szCode = "enUS";
    }
    for (const UiLanguage & tLanguage : sgarLanguages)
    {
        if (sMatchesLanguage(szCode, tLanguage.szPrefix))
        {
            return &tLanguage;
        }
    }
    return nullptr;
}

const char * sLookup(const UiPair * pPairs, size_t nPairs, const char * szEnglish)
{
    if (!pPairs || nPairs == 0)
    {
        return nullptr;
    }
    // The tables are sorted by strcmp order of their English strings.
    size_t nLow = 0, nHigh = nPairs;
    while (nLow < nHigh)
    {
        const size_t nMid = nLow + (nHigh - nLow) / 2;
        const int nCmp = strcmp(pPairs[nMid].szEnglish, szEnglish);
        if (nCmp == 0)
        {
            return pPairs[nMid].szLocalized;
        }
        if (nCmp < 0)
        {
            nLow = nMid + 1;
        }
        else
        {
            nHigh = nMid;
        }
    }
    return nullptr;
}

}  // namespace

extern "C" const char * D3UiLanguageCode(void)
{
    const char * szCode = nullptr;
    if (D3TextLanguage)
    {
        szCode = D3TextLanguage();
    }
    return szCode && *szCode ? szCode : "enUS";
}

extern "C" int D3UiTitleCaseEnabled(void)
{
    return sMatchesLanguage(D3UiLanguageCode(), "en");
}

extern "C" const char * D3UiLocalize(const char * szEnglish)
{
    if (!szEnglish || !*szEnglish)
    {
        return szEnglish ? szEnglish : "";
    }
    const UiLanguage * pLanguage = sLanguage();
    if (!pLanguage)
    {
        return szEnglish;
    }
    const char * szLocalized = sLookup(pLanguage->pPairs, pLanguage->nPairs, szEnglish);
    return szLocalized ? szLocalized : szEnglish;
}

extern "C" const char * D3UiLocalizeValue(const char * szSetting, const char * szLabel)
{
    if (!szLabel || !*szLabel)
    {
        return szLabel ? szLabel : "";
    }
    const UiLanguage * pLanguage = sLanguage();
    if (pLanguage && szSetting && *szSetting)
    {
        for (size_t i = 0; i < pLanguage->nValues; i++)
        {
            const UiValuePair & tValue = pLanguage->pValues[i];
            if (strcmp(tValue.szSetting, szSetting) == 0 && strcmp(tValue.szLabel, szLabel) == 0)
            {
                return tValue.szLocalized;
            }
        }
    }
    return D3UiLocalize(szLabel);
}
