#pragma once

#include "notify/notify_notification.hpp"

#include <cstddef>
#include <deque>
#include <optional>

namespace notify {

class ToastQueue final {
public:
    static constexpr std::size_t kMaxPending = 16;
    static constexpr float kFadeSeconds = 0.25f;

    void Push(Notification objNotification);
    bool Update(float fDtSeconds);

    [[nodiscard]] const Notification* Current() const noexcept { return m_optCurrent ? &*m_optCurrent : nullptr; }
    [[nodiscard]] float Alpha() const noexcept { return m_fAlpha; }
    [[nodiscard]] std::size_t Pending() const noexcept { return m_dqPending.size(); }
    [[nodiscard]] bool Idle() const noexcept { return !m_optCurrent && m_dqPending.empty(); }

private:
    std::deque<Notification> m_dqPending;
    std::optional<Notification> m_optCurrent;
    float m_fShownSeconds = 0.0f;
    float m_fAlpha = 0.0f;
};

}
