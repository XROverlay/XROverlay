#pragma once

#include "notify/notify_notification.hpp"

#include <cstdint>
#include <functional>
#include <span>
#include <string>
#include <vector>

namespace notify {

class NotificationServer final {
public:
    using ErrorHandler = std::function<void(const std::string&)>;

    explicit NotificationServer(std::span<const unsigned short> spPorts, ErrorHandler fnOnError = {});
    ~NotificationServer();

    NotificationServer(const NotificationServer&) = delete;
    NotificationServer& operator=(const NotificationServer&) = delete;
    NotificationServer(NotificationServer&&) = delete;
    NotificationServer& operator=(NotificationServer&&) = delete;

    [[nodiscard]] std::vector<Notification> Poll();
    [[nodiscard]] std::vector<unsigned short> BoundPorts() const;

private:
    struct Listener {
        std::uintptr_t socket;
        unsigned short port;
    };

    std::vector<Listener> m_vecListeners;
    ErrorHandler m_fnOnError;
    bool m_bWsaStarted = false;
};

}
