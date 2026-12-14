#include "notify/notify_notification.hpp"

#include "notify/notify_json.hpp"

#include <algorithm>
#include <cmath>
#include <initializer_list>

namespace notify {

namespace {

constexpr std::size_t kNMaxTitle = 160;
constexpr std::size_t kNMaxBody = 600;
constexpr std::size_t kNMaxSource = 60;

std::string FirstString(const json::Object& mapObject, std::initializer_list<std::string_view> objKeys)
{
    for (const std::string_view svKey : objKeys) {
        if (const json::Value* pV = json::Find(mapObject, svKey)) {
            if (const std::string* pS = pV->AsString()) {
                return *pS;
            }
        }
    }
    return {};
}

std::string Clean(std::string_view svText, std::size_t nMaxBytes)
{
    std::string strOut;
    strOut.reserve(svText.size());
    for (const char chC : svText) {
        strOut += (chC == '\r' || chC == '\t') ? ' ' : chC;
    }
    const auto uFirst = strOut.find_first_not_of(" \n");
    if (uFirst == std::string::npos) {
        return {};
    }
    strOut.erase(0, uFirst);
    strOut.erase(strOut.find_last_not_of(" \n") + 1);
    return TruncateUtf8(strOut, nMaxBytes);
}

}

std::string TruncateUtf8(std::string_view svText, std::size_t nMaxBytes)
{
    if (svText.size() <= nMaxBytes) {
        return std::string{svText};
    }
    std::size_t nCut = nMaxBytes >= 3 ? nMaxBytes - 3 : 0;
    while (nCut > 0 && (static_cast<unsigned char>(svText[nCut]) & 0xC0) == 0x80) {
        --nCut;
    }
    return std::string{svText.substr(0, nCut)} + "...";
}

DecodeResult Decode(std::string_view svPayload)
{
    const json::ParseResult objParsed = json::Parse(svPayload);
    if (!objParsed.value) {
        return {std::nullopt, "invalid JSON: " + objParsed.error};
    }
    const json::Object* pObject = objParsed.value->AsObject();
    if (!pObject) {
        return {std::nullopt, "notification must be a JSON object"};
    }
    Notification objN;
    objN.title = Clean(FirstString(*pObject, {"title", "header"}), kNMaxTitle);
    objN.body = Clean(FirstString(*pObject, {"content", "body", "message", "text"}), kNMaxBody);
    objN.source = Clean(FirstString(*pObject, {"source", "sourceApp", "app"}), kNMaxSource);
    if (objN.title.empty() && objN.body.empty()) {
        return {std::nullopt, "notification needs a non-empty \"title\" or \"content\""};
    }
    if (const json::Value* pTimeout = json::Find(*pObject, "timeout")) {
        if (const double* pSeconds = pTimeout->AsNumber(); pSeconds && std::isfinite(*pSeconds)) {
            objN.seconds = std::clamp(static_cast<float>(*pSeconds), kMinSeconds, kMaxSeconds);
        }
    }
    return {std::move(objN), {}};
}

}
