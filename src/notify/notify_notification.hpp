#pragma once

#include <optional>
#include <string>
#include <string_view>

namespace notify {

inline constexpr unsigned short kDefaultPort = 47830;
inline constexpr unsigned short kXsCompatiblePort = 42069;
inline constexpr float kDefaultSeconds = 4.0f;
inline constexpr float kMinSeconds = 1.0f;
inline constexpr float kMaxSeconds = 30.0f;

struct Notification {
    std::string title;
    std::string body;
    std::string source;
    float seconds = kDefaultSeconds;
};

struct DecodeResult {
    std::optional<Notification> notification;
    std::string error;
};

[[nodiscard]] DecodeResult Decode(std::string_view svPayload);

[[nodiscard]] std::string TruncateUtf8(std::string_view svText, std::size_t nMaxBytes);

}
