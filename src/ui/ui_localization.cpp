#include "core/core_assets.hpp"
#include "ui/ui_localization.hpp"

#include "notify/notify_json.hpp"

#include <algorithm>
#include <fstream>
#include <iterator>

#include <windows.h>

namespace ui {

std::vector<std::string> LocaleCandidates(std::string_view svLocale)
{
    std::vector<std::string> vecOut{"en"};
    std::string strNormalized{svLocale};
    std::replace(strNormalized.begin(), strNormalized.end(), '_', '-');
    const std::size_t nSeparator = strNormalized.find('-');
    const std::string strLanguage = strNormalized.substr(0, nSeparator);
    if (!strLanguage.empty() && strLanguage != "en") {
        vecOut.push_back(strLanguage);
    }
    if (nSeparator != std::string::npos && strNormalized != vecOut.back()) {
        vecOut.push_back(strNormalized);
    }
    return vecOut;
}

std::string SystemLocale()
{
    wchar_t rgName[LOCALE_NAME_MAX_LENGTH]{};
    const int iLength = GetUserDefaultLocaleName(rgName, LOCALE_NAME_MAX_LENGTH);
    std::string strOut;
    for (int iIndex = 0; iIndex + 1 < iLength; ++iIndex) {
        strOut += rgName[iIndex] < 128 ? static_cast<char>(rgName[iIndex]) : '?';
    }
    return strOut.empty() ? "en-US" : strOut;
}

TranslationTable ParseTranslations(std::string_view svText, std::string* pError)
{
    TranslationTable mapTable;
    const json::ParseResult objParsed = json::Parse(svText);
    const json::Object* pObject = objParsed.value ? objParsed.value->AsObject() : nullptr;
    if (!pObject) {
        if (pError) {
            *pError = objParsed.value ? "translation file must be a JSON object" : objParsed.error;
        }
        return mapTable;
    }
    for (const auto& [objKey, objValue] : *pObject) {
        if (const std::string* pS = objValue.AsString()) {
            mapTable[objKey] = *pS;
        }
    }
    return mapTable;
}

TranslationTable LoadTranslations(const std::filesystem::path& objDirectory, std::string_view svLocale, std::vector<std::string>* vecLoaded)
{
    TranslationTable mapMerged;
    for (const std::string& strCandidate : LocaleCandidates(svLocale)) {
        const std::optional<std::string> optText = assets::Read(objDirectory / (strCandidate + ".json"));
        if (!optText) {
            continue;
        }
        const std::string& strText = *optText;
        for (auto& [objKey, objValue] : ParseTranslations(strText)) {
            mapMerged[objKey] = objValue;
        }
        if (vecLoaded) {
            vecLoaded->push_back(strCandidate);
        }
    }
    return mapMerged;
}

}
