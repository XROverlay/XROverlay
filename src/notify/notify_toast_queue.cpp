#include "notify/notify_toast_queue.hpp"

#include "core/core_overlay_math.hpp"

#include <utility>

namespace notify {

void ToastQueue::Push(Notification objNotification)
{
    if (m_dqPending.size() >= kMaxPending) {
        m_dqPending.pop_front();
    }
    m_dqPending.push_back(std::move(objNotification));
}

bool ToastQueue::Update(float fDtSeconds)
{
    if (!m_optCurrent) {
        if (m_dqPending.empty()) {
            return false;
        }
        m_optCurrent = std::move(m_dqPending.front());
        m_dqPending.pop_front();
        m_fShownSeconds = 0.0f;
        m_fAlpha = 0.0f;
        return true;
    }

    m_fShownSeconds += fDtSeconds;
    const bool bExpired = m_fShownSeconds >= m_optCurrent->seconds || (!m_dqPending.empty() && m_fShownSeconds >= kMinSeconds);
    m_fAlpha = xr::StepFade(m_fAlpha, !bExpired, fDtSeconds, kFadeSeconds);
    if (bExpired && m_fAlpha <= 0.0f) {
        m_optCurrent.reset();
        if (!m_dqPending.empty()) {
            m_optCurrent = std::move(m_dqPending.front());
            m_dqPending.pop_front();
            m_fShownSeconds = 0.0f;
        }
        return true;
    }
    return false;
}

}
