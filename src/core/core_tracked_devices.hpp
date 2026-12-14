#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace xr {

enum class DeviceClass {
    Controller,
    GenericTracker,
};

enum class DeviceRole {
    Unknown,
    LeftHand,
    RightHand,
};

enum class TrackingState {
    NotConnected,
    Uninitialized,
    Calibrating,
    Ok,
    OutOfRange,
    RotationOnly,
};

struct TrackedDeviceInfo {
    std::uint32_t index = 0;
    DeviceClass deviceClass = DeviceClass::Controller;
    DeviceRole role = DeviceRole::Unknown;
    bool connected = false;
    bool poseValid = false;
    TrackingState tracking = TrackingState::NotConnected;
    std::string trackingSystem;
    std::string model;
    std::string serial;
    std::string controllerType;
};

inline constexpr std::int32_t kOpenVrRoleLeftHand = 1;
inline constexpr std::int32_t kOpenVrRoleRightHand = 2;

[[nodiscard]] DeviceRole ResolveRole(std::int32_t iOpenVrRole, std::int32_t iRoleHint, std::string_view svControllerType) noexcept;

[[nodiscard]] std::optional<std::uint32_t> SelectWristDevice(std::span<const TrackedDeviceInfo> spDevices) noexcept;

[[nodiscard]] std::string_view ToString(DeviceClass eValue) noexcept;
[[nodiscard]] std::string_view ToString(DeviceRole eValue) noexcept;
[[nodiscard]] std::string_view ToString(TrackingState eValue) noexcept;

[[nodiscard]] std::string Describe(const TrackedDeviceInfo& objDevice);

}
