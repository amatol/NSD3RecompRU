// The text language of the settings rows and the F10 overlay menu.
//
// The game's own text language comes from D3TextLanguage() (src/mods/language_packs.cpp):
// its text locale, not the spoken one, so a copy running in Russian shows the mods' menus in
// Russian and one running in German shows them in German. Every language is a table of
// English source strings and their translation (localization_<lang>.inc; English itself
// keeps the source strings, and a string with no entry in the active language stays in
// English). To add a language, add its table to localization.cpp; D3TextLanguage() returns
// its game code (as "ruRU").
#pragma once

#ifdef __cplusplus
extern "C" {
#endif

// The game's current text language code (for example "ruRU"), or "enUS" when unknown
// (the dedicated probe and other builds without the game have no locale to ask).
const char * D3UiLanguageCode(void);

// The translation of an English UI string for the current text language, or the English
// string itself when it has none (or when the game is in English).
const char * D3UiLocalize(const char * szEnglish);

// Like D3UiLocalize, for a value label of a setting ("set <setting> ..."). A few labels
// mean different things in different settings (the map overlay's "Close" zoom is not the
// overlay's Close button), so a setting can override the shared translation of its label.
const char * D3UiLocalizeValue(const char * szSetting, const char * szLabel);

// Whether our labels should get English title casing: true only for English text languages
// (enUS/enGB). The title-casing helper works on ASCII bytes, so accented UTF-8 letters in
// other languages would be split into words and get stray capitals; those languages keep
// their translations as written.
int D3UiTitleCaseEnabled(void);

#ifdef __cplusplus
}
#endif
