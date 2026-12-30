// Interface language follows the console: Russian, Brazilian Portuguese, Arabic, Indonesian, otherwise English
#pragma once
#include <stdint.h>
#include <string.h>
#include <orbis/SystemService.h>
#include "i18n_table.h"

enum Lang { LANG_EN, LANG_RU, LANG_PT_BR, LANG_AR, LANG_ID };
static Lang g_lang = LANG_EN;
static int g_language = -1; // system language number, used for localized game titles

static void setLanguage(int number) {
    g_language = number;
    // 8 = Russian, 7 and 17 = Portuguese (both get the Brazilian text), 21 = Arabic, 29 = Indonesian
    g_lang = number == 8 ? LANG_RU : number == 7 || number == 17 ? LANG_PT_BR : number == 21 ? LANG_AR : number == 29 ? LANG_ID : LANG_EN;
}
// what the system told the app, and what the console's registry holds; -1: could not be read
static int g_apiLanguage = -1, g_consoleLanguage = -1;
static void initLanguage() {
    int32_t lang = -1;
    if (sceSystemServiceParamGetInt(ORBIS_SYSTEM_SERVICE_PARAM_ID_LANG, &lang) == 0) g_apiLanguage = lang, setLanguage(lang);
}
static const char *tr(const char *en, const char *ru) {
    if (g_lang == LANG_RU) return ru;
    if (g_lang == LANG_EN) return en;
    int lo = 0, hi = sizeof(TRANSLATIONS) / sizeof(TRANSLATIONS[0]) - 1;
    while (lo <= hi) {
        const int mid = (lo + hi) / 2, order = strcmp(en, TRANSLATIONS[mid].en);
        if (!order) return g_lang == LANG_AR ? TRANSLATIONS[mid].ar : g_lang == LANG_ID ? TRANSLATIONS[mid].id : TRANSLATIONS[mid].pt;
        if (order < 0) hi = mid - 1;
        else lo = mid + 1;
    }
    return en;
}
