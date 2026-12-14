#include "ui/ui_format.hpp"

#include <charconv>
#include <cmath>
#include <format>

namespace ui {

namespace {

template <typename Fn>
void ScanTemplate(std::string_view svText, Fn&& fnOnToken)
{
    std::size_t nIndex = 0;
    while (nIndex < svText.size()) {
        const char chC = svText[nIndex];
        if (chC == '{' && nIndex + 1 < svText.size() && svText[nIndex + 1] == '{') {
            fnOnToken(std::string_view{"{"}, false);
            nIndex += 2;
        } else if (chC == '}' && nIndex + 1 < svText.size() && svText[nIndex + 1] == '}') {
            fnOnToken(std::string_view{"}"}, false);
            nIndex += 2;
        } else if (chC == '{') {
            const std::size_t nClose = svText.find('}', nIndex + 1);
            if (nClose == std::string_view::npos) {
                fnOnToken(svText.substr(nIndex), false);
                return;
            }
            fnOnToken(svText.substr(nIndex + 1, nClose - nIndex - 1), true);
            nIndex = nClose + 1;
        } else {
            const std::size_t nNext = svText.find_first_of("{}", nIndex + 1);
            const std::size_t nEnd = nNext == std::string_view::npos ? svText.size() : nNext;
            fnOnToken(svText.substr(nIndex, nEnd - nIndex), false);
            nIndex = nEnd;
        }
    }
}

}

std::pair<std::string_view, std::string_view> SplitBinding(std::string_view svBinding) noexcept
{
    const std::size_t nColon = svBinding.find(':');
    if (nColon == std::string_view::npos) {
        return {svBinding, {}};
    }
    return {svBinding.substr(0, nColon), svBinding.substr(nColon + 1)};
}

std::string FormatValue(const VarValue& objValue, std::string_view svFormat)
{
    if (const auto* strText = std::get_if<std::string>(&objValue)) {
        return *strText;
    }
    const double dNumber = std::get<double>(objValue);
    if (svFormat == "%") {
        return std::format("{}%", static_cast<long long>(std::lround(dNumber * 100.0)));
    }
    if (!svFormat.empty()) {
        int iDigits = 0;
        const auto [pchPtr, errEc] = std::from_chars(svFormat.data(), svFormat.data() + svFormat.size(), iDigits);
        if (errEc == std::errc{} && pchPtr == svFormat.data() + svFormat.size() && iDigits >= 0 && iDigits <= 6) {
            return std::format("{:.{}f}", dNumber, iDigits);
        }
    }
    if (std::abs(dNumber - std::round(dNumber)) < 1e-9) {
        return std::format("{}", static_cast<long long>(std::llround(dNumber)));
    }
    std::string strText = std::format("{:.2f}", dNumber);
    while (strText.ends_with('0')) {
        strText.pop_back();
    }
    if (strText.ends_with('.')) {
        strText.pop_back();
    }
    return strText;
}

std::string Interpolate(std::string_view svText, const VariableLookup& fnLookup)
{
    std::string strOut;
    strOut.reserve(svText.size());
    ScanTemplate(svText, [&](std::string_view svToken, bool bIsBinding) {
        if (!bIsBinding) {
            strOut += svToken;
            return;
        }
        const auto [objName, objFormat] = SplitBinding(svToken);
        const VarValue* pValue = fnLookup ? fnLookup(objName) : nullptr;
        if (pValue) {
            strOut += FormatValue(*pValue, objFormat);
        } else {
            strOut += "--";
        }
    });
    return strOut;
}

void CollectBindings(std::string_view svText, std::vector<std::string>& vecNames)
{
    ScanTemplate(svText, [&](std::string_view svToken, bool bIsBinding) {
        if (bIsBinding) {
            vecNames.emplace_back(SplitBinding(svToken).first);
        }
    });
}

}
