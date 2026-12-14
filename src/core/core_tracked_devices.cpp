#include "core/core_tracked_devices.hpp"

#include <algorithm>
#include <cctype>
#include <format>

namespace xr {

namespace {

[[nodiscard]] DeviceRole FromOpenVrRole(std::int32_t iRole) noexcept
{
    switch (iRole) {
    case kOpenVrRoleLeftHand:
        return DeviceRole::LeftHand;
    case kOpenVrRoleRightHand:
        return DeviceRole::RightHand;
    default:
        return DeviceRole::Unknown;
    }
}

[[nodiscard]] bool ContainsInsensitive(std::string_view svHaystack, std::string_view svNeedle) noexcept
{
    const auto objIt = std::search(svHaystack.begin(), svHaystack.end(), svNeedle.begin(), svNeedle.end(), [](char chA, char chB) {
        return std::tolower(static_cast<unsigned char>(chA)) == std::tolower(static_cast<unsigned char>(chB));
    });
    return objIt != svHaystack.end();
}

}

DeviceRole ResolveRole(std::int32_t iOpenVrRole, std::int32_t iRoleHint, std::string_view svControllerType) noexcept
{
    if (const DeviceRole eRole = FromOpenVrRole(iOpenVrRole); eRole != DeviceRole::Unknown) {
        return eRole;
    }
    if (const DeviceRole eHint = FromOpenVrRole(iRoleHint); eHint != DeviceRole::Unknown) {
        return eHint;
    }
    if (ContainsInsensitive(svControllerType, "left_wrist") || ContainsInsensitive(svControllerType, "left_hand") ||
        ContainsInsensitive(svControllerType, "lefthand")) {
        return DeviceRole::LeftHand;
    }
    if (ContainsInsensitive(svControllerType, "right_wrist") || ContainsInsensitive(svControllerType, "right_hand") ||
        ContainsInsensitive(svControllerType, "righthand")) {
        return DeviceRole::RightHand;
    }
    return DeviceRole::Unknown;
}

std::optional<std::uint32_t> SelectWristDevice(std::span<const TrackedDeviceInfo> spDevices) noexcept
{
    std::optional<std::uint32_t> optBest;
    for (const TrackedDeviceInfo& objDevice : spDevices) {
        if (!objDevice.connected || objDevice.role != DeviceRole::LeftHand) {
            continue;
        }
        if (!optBest || objDevice.index < *optBest) {
            optBest = objDevice.index;
        }
    }
    return optBest;
}

std::string_view ToString(DeviceClass eValue) noexcept
{
    return eValue == DeviceClass::Controller ? "Controller" : "GenericTracker";
}

std::string_view ToString(DeviceRole eValue) noexcept
{
    switch (eValue) {
    case DeviceRole::LeftHand:
        return "LeftHand";
    case DeviceRole::RightHand:
        return "RightHand";
    case DeviceRole::Unknown:
        break;
    }
    return "Unknown";
}

std::string_view ToString(TrackingState eValue) noexcept
{
    switch (eValue) {
    case TrackingState::NotConnected:
        return "NotConnected";
    case TrackingState::Uninitialized:
        return "Uninitialized";
    case TrackingState::Calibrating:
        return "Calibrating";
    case TrackingState::Ok:
        return "OK";
    case TrackingState::OutOfRange:
        return "OutOfRange";
    case TrackingState::RotationOnly:
        return "RotationOnly";
    }
    return "Unknown";
}

std::string Describe(const TrackedDeviceInfo& objDevice)
{
    return std::format("#{} {} role={} tracking={} pose={} system='{}' model='{}' serial='{}'", objDevice.index,
                       ToString(objDevice.deviceClass), ToString(objDevice.role), ToString(objDevice.tracking),
                       objDevice.poseValid ? "valid" : "invalid", objDevice.trackingSystem, objDevice.model, objDevice.serial);
}

}
