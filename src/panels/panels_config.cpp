#include "core/core_assets.hpp"
#include "panels/panels_config.hpp"

#include "notify/notify_json.hpp"

#include <algorithm>
#include <cmath>
#include <format>
#include <fstream>
#include <iterator>
#include <system_error>

#include <shlobj.h>
#include <windows.h>

namespace panels {

namespace {

std::optional<std::string> ReadFile(const std::filesystem::path& objFile)
{
    return assets::Read(objFile);
}

double Number(const json::Object& mapO, std::string_view svKey, double dFallback)
{
    const json::Value* pV = json::Find(mapO, svKey);
    const double* pN = pV ? pV->AsNumber() : nullptr;
    return pN && std::isfinite(*pN) ? *pN : dFallback;
}

std::string String(const json::Object& mapO, std::string_view svKey)
{
    const json::Value* pV = json::Find(mapO, svKey);
    const std::string* pS = pV ? pV->AsString() : nullptr;
    return pS ? *pS : std::string{};
}

bool Bool(const json::Object& mapO, std::string_view svKey, bool bFallback)
{
    const json::Value* pV = json::Find(mapO, svKey);
    const bool* pB = pV ? pV->AsBool() : nullptr;
    return pB ? *pB : bFallback;
}

std::optional<std::vector<double>> Numbers(const json::Object& mapO, std::string_view svKey, std::size_t nCount)
{
    const json::Value* pV = json::Find(mapO, svKey);
    const json::Array* pA = pV ? pV->AsArray() : nullptr;
    if (!pA || pA->size() != nCount) {
        return std::nullopt;
    }
    std::vector<double> vecOut;
    for (const json::Value& objItem : *pA) {
        const double* pN = objItem.AsNumber();
        if (!pN || !std::isfinite(*pN)) {
            return std::nullopt;
        }
        vecOut.push_back(*pN);
    }
    return vecOut;
}

xr::Matrix34 PoseFrom(const json::Object& mapO)
{
    if (const auto optM = Numbers(mapO, "matrix", 12)) {
        xr::Matrix34 matPose{};
        for (std::size_t nIndex = 0; nIndex < 12; ++nIndex) {
            matPose[nIndex / 4][nIndex % 4] = static_cast<float>((*optM)[nIndex]);
        }
        return matPose;
    }
    const float fYaw = static_cast<float>(Number(mapO, "yaw", 0.0)) * xr::kPi / 180.0f;
    const float fC = std::cos(fYaw);
    const float fS = std::sin(fYaw);
    xr::Matrix34 matPose{{{fC, 0.0f, fS, 0.0f}, {0.0f, 1.0f, 0.0f, 0.0f}, {-fS, 0.0f, fC, 0.0f}}};
    if (const auto optP = Numbers(mapO, "position", 3)) {
        matPose[0][3] = static_cast<float>((*optP)[0]);
        matPose[1][3] = static_cast<float>((*optP)[1]);
        matPose[2][3] = static_cast<float>((*optP)[2]);
    }
    return matPose;
}

json::Value PoseValue(const xr::Matrix34& matPose)
{
    json::Value objArray = json::MakeArray();
    json::Array& vecValues = json::ArrayOf(objArray);
    for (const auto& rgRow : matPose) {
        for (const float fV : rgRow) {
            vecValues.push_back(json::Value{static_cast<double>(std::round(fV * 100000.0f) / 100000.0f)});
        }
    }
    return objArray;
}

}

std::string_view ToString(Anchor eAnchor) noexcept
{
    switch (eAnchor) {
    case Anchor::LeftWrist:
        return "left_wrist";
    case Anchor::RightWrist:
        return "right_wrist";
    case Anchor::World:
    default:
        return "world";
    }
}

std::optional<Anchor> AnchorFromName(std::string_view svName) noexcept
{
    if (svName == "world") {
        return Anchor::World;
    }
    if (svName == "left_wrist") {
        return Anchor::LeftWrist;
    }
    if (svName == "right_wrist") {
        return Anchor::RightWrist;
    }
    return std::nullopt;
}

ConfigResult ParsePanelConfig(std::string_view svText, const std::filesystem::path& objBaseDirectory)
{
    ConfigResult objResult;
    const json::ParseResult objParsed = json::Parse(svText);
    const json::Object* pRoot = objParsed.value ? objParsed.value->AsObject() : nullptr;
    if (!pRoot) {
        objResult.error = objParsed.value ? "panel config must be a JSON object" : "invalid JSON: " + objParsed.error;
        return objResult;
    }
    const json::Value* pList = json::Find(*pRoot, "panels");
    const json::Array* pArray = pList ? pList->AsArray() : nullptr;
    if (!pArray || pArray->empty()) {
        objResult.error = "panel config needs a non-empty \"panels\" array";
        return objResult;
    }
    for (std::size_t nIndex = 0; nIndex < pArray->size(); ++nIndex) {
        const json::Object* pO = (*pArray)[nIndex].AsObject();
        const auto fnFail = [&](const std::string& strMessage) {
            objResult.panels.clear();
            objResult.error = std::format("panels[{}]: {}", nIndex, strMessage);
        };
        if (!pO) {
            fnFail("must be an object");
            return objResult;
        }
        PanelSpec objSpec;
        objSpec.id = String(*pO, "id");
        if (objSpec.id.empty()) {
            fnFail("needs an \"id\"");
            return objResult;
        }
        if (std::any_of(objResult.panels.begin(), objResult.panels.end(), [&](const PanelSpec& objP) { return objP.id == objSpec.id; })) {
            fnFail("duplicate id '" + objSpec.id + "'");
            return objResult;
        }
        objSpec.title = String(*pO, "title");
        if (objSpec.title.empty()) {
            objSpec.title = objSpec.id;
        }
        const std::string strType = String(*pO, "type");
        if (strType.empty() || strType == "ui") {
            objSpec.kind = PanelKind::Ui;
            const std::string strLayout = String(*pO, "layout");
            if (strLayout.empty()) {
                fnFail("ui panels need a \"layout\" (.xrui file)");
                return objResult;
            }
            objSpec.layout = objBaseDirectory / std::filesystem::path{strLayout};
        } else if (strType == "desktop") {
            objSpec.kind = PanelKind::Desktop;
            objSpec.monitor = static_cast<int>(Number(*pO, "monitor", 0.0));
        } else if (strType == "keyboard") {
            objSpec.kind = PanelKind::Keyboard;
        } else {
            fnFail("unknown type '" + strType + "' (expected ui, desktop or keyboard)");
            return objResult;
        }
        if (const auto optSize = Numbers(*pO, "size", 2)) {
            if ((*optSize)[0] < 16 || (*optSize)[1] < 16 || (*optSize)[0] > 4096 || (*optSize)[1] > 4096) {
                fnFail("size must be between 16 and 4096 pixels");
                return objResult;
            }
            objSpec.pixelWidth = static_cast<unsigned>((*optSize)[0]);
            objSpec.pixelHeight = static_cast<unsigned>((*optSize)[1]);
        }
        const std::string strAnchor = String(*pO, "anchor");
        if (!strAnchor.empty()) {
            const std::optional<Anchor> optA = AnchorFromName(strAnchor);
            if (!optA) {
                fnFail("unknown anchor '" + strAnchor + "' (expected world, left_wrist or right_wrist)");
                return objResult;
            }
            objSpec.anchor = *optA;
        }
        objSpec.widthMeters = std::clamp(static_cast<float>(Number(*pO, "width", objSpec.anchor == Anchor::World ? 0.5 : 0.18)), 0.05f, 10.0f);
        objSpec.curvature = std::clamp(static_cast<float>(Number(*pO, "curvature", 0.0)), 0.0f, 0.5f);
        objSpec.visible = Bool(*pO, "visible", true);
        objSpec.pose = PoseFrom(*pO);
        objResult.panels.push_back(std::move(objSpec));
    }
    return objResult;
}

ConfigResult LoadPanelConfig(const std::filesystem::path& objFile)
{
    const auto optText = ReadFile(objFile);
    if (!optText) {
        return {{}, "cannot open '" + objFile.string() + "'"};
    }
    return ParsePanelConfig(*optText, objFile.parent_path());
}

std::string SerializeLayout(const LayoutState& mapLayout)
{
    json::Value objRoot = json::MakeObject();
    json::Value objPanelsValue = json::MakeObject();
    for (const auto& [objId, objState] : mapLayout) {
        json::Value objP = json::MakeObject();
        json::Object& mapO = json::ObjectOf(objP);
        mapO["anchor"] = json::Value{std::string{ToString(objState.anchor)}};
        mapO["matrix"] = PoseValue(objState.pose);
        mapO["width"] = json::Value{static_cast<double>(objState.widthMeters)};
        mapO["curvature"] = json::Value{static_cast<double>(objState.curvature)};
        mapO["visible"] = json::Value{objState.visible};
        json::ObjectOf(objPanelsValue)[objId] = std::move(objP);
    }
    json::ObjectOf(objRoot)["version"] = json::Value{1.0};
    json::ObjectOf(objRoot)["panels"] = std::move(objPanelsValue);
    return json::Serialize(objRoot) + "\n";
}

std::optional<LayoutState> ParseLayout(std::string_view svText, std::string* pError)
{
    const json::ParseResult objParsed = json::Parse(svText);
    const json::Object* pRoot = objParsed.value ? objParsed.value->AsObject() : nullptr;
    const json::Value* pPanelsValue = pRoot ? json::Find(*pRoot, "panels") : nullptr;
    const json::Object* pPanelsObject = pPanelsValue ? pPanelsValue->AsObject() : nullptr;
    if (!pPanelsObject) {
        if (pError) {
            *pError = objParsed.value ? "layout file needs a \"panels\" object" : "invalid JSON: " + objParsed.error;
        }
        return std::nullopt;
    }
    LayoutState mapLayout;
    for (const auto& [objId, objValue] : *pPanelsObject) {
        const json::Object* pO = objValue.AsObject();
        if (!pO) {
            continue;
        }
        PanelState objState;
        objState.anchor = AnchorFromName(String(*pO, "anchor")).value_or(Anchor::World);
        objState.pose = PoseFrom(*pO);
        objState.widthMeters = std::clamp(static_cast<float>(Number(*pO, "width", 0.5)), 0.05f, 10.0f);
        objState.curvature = std::clamp(static_cast<float>(Number(*pO, "curvature", 0.0)), 0.0f, 0.5f);
        objState.visible = Bool(*pO, "visible", true);
        mapLayout[objId] = objState;
    }
    return mapLayout;
}

bool SaveLayout(const std::filesystem::path& objFile, const LayoutState& mapLayout, std::string* pError)
{
    std::error_code objEc;
    std::filesystem::create_directories(objFile.parent_path(), objEc);
    const std::filesystem::path objTemp = objFile.string() + ".tmp";
    {
        std::ofstream objOut(objTemp, std::ios::binary | std::ios::trunc);
        objOut << SerializeLayout(mapLayout);
        if (!objOut) {
            if (pError) {
                *pError = "cannot write '" + objTemp.string() + "'";
            }
            return false;
        }
    }
    std::filesystem::rename(objTemp, objFile, objEc);
    if (objEc) {
        if (pError) {
            *pError = "cannot replace '" + objFile.string() + "': " + objEc.message();
        }
        return false;
    }
    return true;
}

std::optional<LayoutState> LoadLayout(const std::filesystem::path& objFile, std::string* pError)
{
    const auto optText = ReadFile(objFile);
    if (!optText) {
        if (pError) {
            *pError = "no saved layout at '" + objFile.string() + "'";
        }
        return std::nullopt;
    }
    return ParseLayout(*optText, pError);
}

std::filesystem::path DefaultLayoutDirectory()
{
    PWSTR pwchPath = nullptr;
    std::filesystem::path objOut;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_RoamingAppData, 0, nullptr, &pwchPath))) {
        objOut = std::filesystem::path{pwchPath} / L"XROverlay" / L"layouts";
    }
    CoTaskMemFree(pwchPath);
    return objOut;
}

}
