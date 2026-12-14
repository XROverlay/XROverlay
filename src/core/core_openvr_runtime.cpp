#include "core/core_openvr_runtime.hpp"

#include "core/core_assets.hpp"
#include "notify/notify_json.hpp"

#include <openvr.h>

#include <cstdint>
#include <cstring>

#include <windows.h>
#include <shlobj.h>

namespace {

class IVRClientCore {
public:
    virtual vr::EVRInitError Init(vr::EVRApplicationType eApplicationType, const char* pchStartupInfo) = 0;
    virtual void Cleanup() = 0;
    virtual vr::EVRInitError IsInterfaceVersionValid(const char* pchInterfaceVersion) = 0;
    virtual void* GetGenericInterface(const char* pchNameAndVersion, vr::EVRInitError* peError) = 0;
    virtual bool BIsHmdPresent() = 0;
    virtual const char* GetEnglishStringForHmdError(vr::EVRInitError eError) = 0;
    virtual const char* GetIDForVRInitError(vr::EVRInitError eError) = 0;
};

constexpr const char* kClientCoreVersion = "IVRClientCore_003";

using FactoryFn = void* (*)(const char*, int*);

IVRClientCore* g_pCore = nullptr;
HMODULE g_hClient = nullptr;
std::uint32_t g_uToken = 0;

std::wstring Widen(const std::string& str)
{
    std::wstring wstr(static_cast<std::size_t>(MultiByteToWideChar(CP_UTF8, 0, str.data(), static_cast<int>(str.size()), nullptr, 0)), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, str.data(), static_cast<int>(str.size()), wstr.data(), static_cast<int>(wstr.size()));
    return wstr;
}

IVRClientCore* LoadCore(vr::EVRInitError& eError, HMODULE& hModule)
{
    hModule = nullptr;
    const std::filesystem::path objRuntime = openvr_runtime::RuntimePath();
    if (objRuntime.empty()) {
        eError = vr::VRInitError_Init_InstallationNotFound;
        return nullptr;
    }
    const std::filesystem::path objClient = objRuntime / L"bin" / L"vrclient_x64.dll";
    hModule = LoadLibraryExW(objClient.c_str(), nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
    if (!hModule) {
        eError = vr::VRInitError_Init_VRClientDLLNotFound;
        return nullptr;
    }
    const auto fnFactory = reinterpret_cast<FactoryFn>(GetProcAddress(hModule, "VRClientCoreFactory"));
    if (!fnFactory) {
        FreeLibrary(hModule);
        hModule = nullptr;
        eError = vr::VRInitError_Init_FactoryNotFound;
        return nullptr;
    }
    int iReturn = 0;
    auto* pCore = static_cast<IVRClientCore*>(fnFactory(kClientCoreVersion, &iReturn));
    if (!pCore) {
        FreeLibrary(hModule);
        hModule = nullptr;
        eError = vr::VRInitError_Init_InterfaceNotFound;
        return nullptr;
    }
    eError = vr::VRInitError_None;
    return pCore;
}

}

namespace openvr_runtime {

std::filesystem::path RuntimePath()
{
    PWSTR pLocal = nullptr;
    if (FAILED(SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &pLocal)) || !pLocal) {
        CoTaskMemFree(pLocal);
        return {};
    }
    const std::filesystem::path objPaths = std::filesystem::path{pLocal} / L"openvr" / L"openvrpaths.vrpath";
    CoTaskMemFree(pLocal);
    const std::optional<std::string> optText = assets::Read(objPaths);
    if (!optText) {
        return {};
    }
    const json::ParseResult objParsed = json::Parse(*optText);
    const json::Object* pRoot = objParsed.value ? objParsed.value->AsObject() : nullptr;
    const json::Value* pRuntime = pRoot ? json::Find(*pRoot, "runtime") : nullptr;
    const json::Array* pList = pRuntime ? pRuntime->AsArray() : nullptr;
    if (!pList) {
        return {};
    }
    for (const json::Value& objEntry : *pList) {
        const std::string* pPath = objEntry.AsString();
        if (!pPath) {
            continue;
        }
        const std::filesystem::path objPath{Widen(*pPath)};
        std::error_code objEc;
        if (std::filesystem::exists(objPath / L"bin" / L"vrclient_x64.dll", objEc)) {
            return objPath;
        }
    }
    return {};
}

}

extern "C" {

std::uint32_t VR_CALLTYPE VR_InitInternal2(vr::EVRInitError* peError, vr::EVRApplicationType eApplicationType, const char* pStartupInfo)
{
    vr::EVRInitError eError = vr::VRInitError_None;
    if (!g_pCore) {
        g_pCore = LoadCore(eError, g_hClient);
        if (g_pCore) {
            eError = g_pCore->Init(eApplicationType, pStartupInfo);
            if (eError != vr::VRInitError_None) {
                g_pCore->Cleanup();
                g_pCore = nullptr;
                FreeLibrary(g_hClient);
                g_hClient = nullptr;
            }
        }
    }
    if (peError) {
        *peError = eError;
    }
    return eError == vr::VRInitError_None ? ++g_uToken : 0;
}

void VR_CALLTYPE VR_ShutdownInternal()
{
    if (g_pCore) {
        g_pCore->Cleanup();
        g_pCore = nullptr;
    }
    if (g_hClient) {
        FreeLibrary(g_hClient);
        g_hClient = nullptr;
    }
    ++g_uToken;
}

void* VR_CALLTYPE VR_GetGenericInterface(const char* pchInterfaceVersion, vr::EVRInitError* peError)
{
    if (!g_pCore) {
        if (peError) {
            *peError = vr::VRInitError_Init_NotInitialized;
        }
        return nullptr;
    }
    return g_pCore->GetGenericInterface(pchInterfaceVersion, peError);
}

bool VR_CALLTYPE VR_IsInterfaceVersionValid(const char* pchInterfaceVersion)
{
    return g_pCore && g_pCore->IsInterfaceVersionValid(pchInterfaceVersion) == vr::VRInitError_None;
}

std::uint32_t VR_CALLTYPE VR_GetInitToken()
{
    return g_uToken;
}

bool VR_CALLTYPE VR_IsRuntimeInstalled()
{
    return !openvr_runtime::RuntimePath().empty();
}

bool VR_CALLTYPE VR_IsHmdPresent()
{
    if (g_pCore) {
        return g_pCore->BIsHmdPresent();
    }
    vr::EVRInitError eError = vr::VRInitError_None;
    HMODULE hModule = nullptr;
    IVRClientCore* pCore = LoadCore(eError, hModule);
    if (!pCore) {
        return false;
    }
    const bool bPresent = pCore->BIsHmdPresent();
    pCore->Cleanup();
    FreeLibrary(hModule);
    return bPresent;
}

const char* VR_CALLTYPE VR_GetVRInitErrorAsSymbol(vr::EVRInitError error)
{
    if (g_pCore) {
        return g_pCore->GetIDForVRInitError(error);
    }
    switch (error) {
    case vr::VRInitError_None:
        return "VRInitError_None";
    case vr::VRInitError_Init_InstallationNotFound:
        return "VRInitError_Init_InstallationNotFound";
    case vr::VRInitError_Init_VRClientDLLNotFound:
        return "VRInitError_Init_VRClientDLLNotFound";
    case vr::VRInitError_Init_FactoryNotFound:
        return "VRInitError_Init_FactoryNotFound";
    case vr::VRInitError_Init_InterfaceNotFound:
        return "VRInitError_Init_InterfaceNotFound";
    case vr::VRInitError_Init_NotInitialized:
        return "VRInitError_Init_NotInitialized";
    default:
        return "VRInitError_Unknown";
    }
}

const char* VR_CALLTYPE VR_GetVRInitErrorAsEnglishDescription(vr::EVRInitError error)
{
    if (g_pCore) {
        return g_pCore->GetEnglishStringForHmdError(error);
    }
    switch (error) {
    case vr::VRInitError_None:
        return "No error";
    case vr::VRInitError_Init_InstallationNotFound:
        return "SteamVR is not installed (no runtime listed in %LOCALAPPDATA%\\openvr\\openvrpaths.vrpath)";
    case vr::VRInitError_Init_VRClientDLLNotFound:
        return "SteamVR's vrclient_x64.dll could not be loaded";
    case vr::VRInitError_Init_FactoryNotFound:
    case vr::VRInitError_Init_InterfaceNotFound:
        return "this SteamVR version is not compatible";
    default:
        return "SteamVR could not start";
    }
}

bool VR_GetRuntimePath(char* pchPathBuffer, std::uint32_t unBufferSize, std::uint32_t* punRequiredBufferSize)
{
    const std::string strPath = openvr_runtime::RuntimePath().string();
    if (punRequiredBufferSize) {
        *punRequiredBufferSize = static_cast<std::uint32_t>(strPath.size() + 1);
    }
    if (strPath.empty() || !pchPathBuffer || unBufferSize <= strPath.size()) {
        return false;
    }
    std::memcpy(pchPathBuffer, strPath.c_str(), strPath.size() + 1);
    return true;
}

}
