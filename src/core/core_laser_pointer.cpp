#include "core/core_laser_pointer.hpp"

#include <cmath>

namespace xr {

namespace {

constexpr float kFMoveEpsilon = 1e-4f;
constexpr std::array<Hand, 2> kRgPreference{Hand::Right, Hand::Left};

}

LaserPointer::LaserPointer(PointerSink& objSink) : m_fnResolver([&objSink](int) { return &objSink; }) {}

LaserPointer::LaserPointer(SinkResolver fnResolver) : m_fnResolver(std::move(fnResolver)) {}

void LaserPointer::SetAllowedHands(bool bLeft, bool bRight) noexcept
{
    m_rgAllowed = {bLeft, bRight};
}

PointerSink* LaserPointer::Sink(int iTarget) const
{
    return m_fnResolver ? m_fnResolver(iTarget) : nullptr;
}

bool LaserPointer::Usable(const LaserFrame& objFrame, Hand eHand) const noexcept
{
    const HandSample& objSample = objFrame[eHand];
    return IsAllowed(eHand) && objSample.tracked && objSample.hit;
}

void LaserPointer::Leave()
{
    if (m_bHovering) {
        if (PointerSink* pSink = Sink(m_iTarget)) {
            pSink->PointerLeave();
        }
    }
    m_bHovering = false;
}

void LaserPointer::MoveTo(int iTarget, Uv uvUv)
{
    if (m_bHovering && iTarget != m_iTarget) {
        Leave();
    }
    if (!m_bHovering || std::abs(uvUv.u - m_uvLast.u) > kFMoveEpsilon || std::abs(uvUv.v - m_uvLast.v) > kFMoveEpsilon) {
        m_iTarget = iTarget;
        if (PointerSink* pSink = Sink(iTarget)) {
            pSink->PointerMove(uvUv);
        }
        m_uvLast = uvUv;
    }
    m_bHovering = true;
}

void LaserPointer::Reset()
{
    if (m_bPressed) {
        if (PointerSink* pSink = Sink(m_iTarget)) {
            pSink->PointerUp(m_uvLast);
        }
        m_bHovering = true;
    }
    Leave();
    m_bPressed = false;
    m_optActive.reset();
}

Uv LaserPointer::PressPoint(Hand eHand, const HandSample& objSample, double dNow) const noexcept
{
    const std::size_t nH = static_cast<std::size_t>(eHand);
    const Recent* pBest = nullptr;
    // Aim can shift during the trigger pull, so prefer a sample at least one lookback interval old.
    for (const Recent& objR : m_rgHistory[nH]) {
        if (objR.time < 0.0 || objR.target != objSample.target || dNow - objR.time > kPressLookbackSeconds * 2.0) {
            continue;
        }
        if (dNow - objR.time >= kPressLookbackSeconds && (!pBest || objR.time > pBest->time)) {
            pBest = &objR;
        }
    }
    if (!pBest) {
        for (const Recent& objR : m_rgHistory[nH]) {
            if (objR.time >= 0.0 && objR.target == objSample.target && dNow - objR.time <= kPressLookbackSeconds && (!pBest || objR.time < pBest->time)) {
                pBest = &objR;
            }
        }
    }
    return pBest ? pBest->uv : objSample.uv;
}

LaserOutput LaserPointer::Update(const LaserFrame& objFrame)
{
    LaserOutput objOut;
    const std::optional<Hand> optPreviousActive = m_optActive;
    std::array<bool, 2> rgRising{};
    for (const Hand eHand : kRgPreference) {
        const std::size_t nIndex = static_cast<std::size_t>(eHand);
        rgRising[nIndex] = objFrame[eHand].trigger && !m_rgPreviousTrigger[nIndex];
    }

    if (m_bPressed && m_optActive) {
        for (const Hand eHand : kRgPreference) {
            if (eHand != *m_optActive && rgRising[static_cast<std::size_t>(eHand)] && Usable(objFrame, eHand)) {
                if (PointerSink* pSink = Sink(m_iTarget)) {
                    pSink->PointerUp(m_uvLast);
                }
                m_bPressed = false;
                objOut.released = true;
                m_optActive.reset();
                break;
            }
        }
    }

    if (m_bPressed && m_optActive) {
        const HandSample& objSample = objFrame[*m_optActive];
        const bool bOnTarget = objSample.tracked && objSample.hit && objSample.target == m_iTarget;
        if (bOnTarget) {
            MoveTo(m_iTarget, objSample.uv);
            if (!m_bLongFired && objFrame.time - m_dPressTime >= kLongPressSeconds && std::abs(objSample.uv.u - m_uvPressUv.u) < kLongPressSlop &&
                std::abs(objSample.uv.v - m_uvPressUv.v) < kLongPressSlop) {
                m_bLongFired = true;
                objOut.longPressed = true;
                if (PointerSink* pSink = Sink(m_iTarget)) {
                    pSink->PointerLongPress(objSample.uv);
                }
            }
        }
        if (!objSample.trigger || !objSample.tracked || !IsAllowed(*m_optActive)) {
            if (PointerSink* pSink = Sink(m_iTarget)) {
                pSink->PointerUp(m_uvLast);
            }
            m_bPressed = false;
            objOut.released = true;
            if (!bOnTarget) {
                Leave();
                m_optActive.reset();
            }
        }
    } else {
        std::optional<Hand> optCandidate;
        for (const Hand eHand : kRgPreference) {
            if (rgRising[static_cast<std::size_t>(eHand)] && Usable(objFrame, eHand)) {
                optCandidate = eHand;
                break;
            }
        }
        if (!optCandidate && m_optActive && Usable(objFrame, *m_optActive)) {
            optCandidate = m_optActive;
        }
        if (!optCandidate) {
            for (const Hand eHand : kRgPreference) {
                if (Usable(objFrame, eHand)) {
                    optCandidate = eHand;
                    break;
                }
            }
        }

        m_optActive = optCandidate;
        if (!m_optActive) {
            Leave();
        } else {
            const std::size_t nIndex = static_cast<std::size_t>(*m_optActive);
            const HandSample& objSample = objFrame[*m_optActive];
            MoveTo(objSample.target, objSample.uv);
            if (rgRising[nIndex]) {
                const Uv uvAt = PressPoint(*m_optActive, objSample, objFrame.time);
                if (PointerSink* pSink = Sink(m_iTarget)) {
                    pSink->PointerDown(uvAt);
                }
                m_bPressed = true;
                m_bLongFired = false;
                m_dPressTime = objFrame.time;
                m_uvPressUv = objSample.uv;
                objOut.pressed = true;
            } else {
                const bool bRight = objSample.rightClick && !m_rgPreviousRight[nIndex];
                const bool bMiddle = objSample.middleClick && !m_rgPreviousMiddle[nIndex];
                if (bRight || bMiddle) {
                    if (PointerSink* pSink = Sink(m_iTarget)) {
                        pSink->PointerAltClick(objSample.uv, bRight ? AltButton::Right : AltButton::Middle);
                    }
                    objOut.altClicked = true;
                }
            }
        }
    }

    for (const Hand eHand : kRgPreference) {
        const std::size_t nIndex = static_cast<std::size_t>(eHand);
        if (objFrame[eHand].tracked && objFrame[eHand].hit && !objFrame[eHand].trigger) {
            m_rgHistory[nIndex][m_rgHistoryNext[nIndex]] = {objFrame.time, objFrame[eHand].target, objFrame[eHand].uv};
            m_rgHistoryNext[nIndex] = (m_rgHistoryNext[nIndex] + 1) % m_rgHistory[nIndex].size();
        }
        m_rgPreviousTrigger[nIndex] = objFrame[eHand].trigger;
        m_rgPreviousRight[nIndex] = objFrame[eHand].rightClick;
        m_rgPreviousMiddle[nIndex] = objFrame[eHand].middleClick;
    }

    objOut.activeHand = m_optActive;
    objOut.activeChanged = m_optActive != optPreviousActive;
    if (m_optActive && objFrame[*m_optActive].tracked && objFrame[*m_optActive].hit) {
        objOut.cursor = objFrame[*m_optActive].uv;
        objOut.target = objFrame[*m_optActive].target;
    }
    return objOut;
}

std::string_view ToString(Hand eHand) noexcept
{
    return eHand == Hand::Left ? "left" : "right";
}

}
