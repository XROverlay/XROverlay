#include "test_framework.hpp"

#include "core/core_assets.hpp"
#include "core/core_openvr_runtime.hpp"

#include <openvr.h>

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <string>

#include <windows.h>

#ifndef XROVERLAY_EXE
#error "XROVERLAY_EXE must be defined"
#endif

namespace {

const std::filesystem::path kSource{XROVERLAY_SOURCE_DIR};
const std::filesystem::path kExe{XROVERLAY_EXE};

std::string ReadAll(const std::filesystem::path& objPath)
{
    std::ifstream objFile(objPath, std::ios::binary);
    return {std::istreambuf_iterator<char>(objFile), std::istreambuf_iterator<char>()};
}

std::string ResourceOf(HMODULE hModule, int iId)
{
    const HRSRC hInfo = FindResourceW(hModule, MAKEINTRESOURCEW(iId), MAKEINTRESOURCEW(10));
    const HGLOBAL hData = hInfo ? LoadResource(hModule, hInfo) : nullptr;
    const char* pData = hData ? static_cast<const char*>(LockResource(hData)) : nullptr;
    return pData ? std::string(pData, SizeofResource(hModule, hInfo)) : std::string{};
}

std::map<std::string, std::string> ExeAssets()
{
    std::map<std::string, std::string> mapFiles;
    const HMODULE hExe = LoadLibraryExW(kExe.c_str(), nullptr, LOAD_LIBRARY_AS_DATAFILE | LOAD_LIBRARY_AS_IMAGE_RESOURCE);
    if (!hExe) {
        return mapFiles;
    }
    const std::string strIndex = ResourceOf(hExe, assets::kIndexResourceId);
    std::size_t uPos = 0;
    while (uPos < strIndex.size()) {
        const std::size_t uEnd = std::min(strIndex.find('\n', uPos), strIndex.size());
        std::string strLine = strIndex.substr(uPos, uEnd - uPos);
        if (!strLine.empty() && strLine.back() == '\r') {
            strLine.pop_back();
        }
        uPos = uEnd + 1;
        const std::size_t uBar = strLine.find('|');
        if (uBar != std::string::npos) {
            mapFiles[strLine.substr(uBar + 1)] = ResourceOf(hExe, std::stoi(strLine.substr(0, uBar)));
        }
    }
    FreeLibrary(hExe);
    return mapFiles;
}

}

XR_TEST(embed, exe_is_small_and_standalone)
{
    const std::string strImage = ReadAll(kExe);
    XR_CHECK(!strImage.empty());
    XR_CHECK(strImage.size() < 800u * 1024u);
    for (const char* pDll : {"VCRUNTIME140", "MSVCP140", "openvr_api.dll"}) {
        XR_CHECK(strImage.find(pDll) == std::string::npos);
    }
    XR_CHECK(!std::filesystem::exists(kExe.parent_path() / "openvr_api.dll"));
}

XR_TEST(embed, exe_carries_every_asset_unchanged)
{
    const std::map<std::string, std::string> mapFiles = ExeAssets();
    XR_CHECK(mapFiles.size() > 20);
    XR_CHECK(mapFiles.contains("assets/layouts/main.xrui"));
    XR_CHECK(mapFiles.contains("assets/input/actions.json"));
    for (const auto& [strName, strData] : mapFiles) {
        XR_CHECK(strName.starts_with("assets/") && !strName.starts_with("assets/branding/"));
        XR_CHECK(strData == ReadAll(kSource / strName));
    }
}

XR_TEST(embed, asset_keys_and_disk_reads)
{
    XR_CHECK(assets::KeyFor(L"C:\\x\\assets\\themes\\cyber_hud.xrtheme") == "assets/themes/cyber_hud.xrtheme");
    XR_CHECK(assets::KeyFor(L"C:\\assets\\old\\build\\assets\\lang\\en.json") == "assets/lang/en.json");
    XR_CHECK(assets::KeyFor(L"C:\\x\\themes\\a.xrtheme").empty());
    XR_CHECK(assets::Read(kSource / "assets/panels.json") == ReadAll(kSource / "assets/panels.json"));
    XR_CHECK(!assets::Read(kSource / "assets/missing.json"));
    XR_CHECK(!assets::Embedded("assets/panels.json"));
    XR_CHECK(assets::EmbeddedKeys().empty());
}

XR_TEST(embed, finds_steamvr_without_openvr_api)
{
    const std::filesystem::path objRuntime = openvr_runtime::RuntimePath();
    XR_CHECK(vr::VR_IsRuntimeInstalled() == !objRuntime.empty());
    XR_CHECK(vr::VR_GetInitToken() == 0);
    vr::EVRInitError eError = vr::VRInitError_None;
    XR_CHECK(vr::VR_GetGenericInterface(vr::IVRSystem_Version, &eError) == nullptr);
    XR_CHECK(eError == vr::VRInitError_Init_NotInitialized);
    XR_CHECK(!vr::VR_IsInterfaceVersionValid(vr::IVRSystem_Version));
    XR_CHECK(std::string{vr::VR_GetVRInitErrorAsEnglishDescription(vr::VRInitError_Init_InstallationNotFound)}.find("SteamVR") != std::string::npos);
    if (objRuntime.empty()) {
        return;
    }
    char szPath[1024] = {};
    std::uint32_t uNeeded = 0;
    XR_CHECK(vr::VR_GetRuntimePath(szPath, sizeof(szPath), &uNeeded));
    XR_CHECK(uNeeded == objRuntime.string().size() + 1);
    const HMODULE hClient = LoadLibraryExW((objRuntime / L"bin" / L"vrclient_x64.dll").c_str(), nullptr, DONT_RESOLVE_DLL_REFERENCES);
    XR_CHECK(hClient != nullptr);
    if (hClient) {
        XR_CHECK(GetProcAddress(hClient, "VRClientCoreFactory") != nullptr);
        FreeLibrary(hClient);
    }
}
