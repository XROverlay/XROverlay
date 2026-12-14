#include "core/core_interaction.hpp"

#include <cstdio>

namespace xr {

InteractionChange OverlayInteraction::OnMove(Uv uvUv) noexcept
{
    m_objState.cursor = uvUv;
    const bool bInside = HitCard(uvUv);
    if (bInside == m_objState.hovered) {
        return InteractionChange::None;
    }
    m_objState.hovered = bInside;
    return bInside ? InteractionChange::HoverEnter : InteractionChange::HoverLeave;
}

InteractionChange OverlayInteraction::OnDown(Uv uvUv) noexcept
{
    const InteractionChange eMoved = OnMove(uvUv);
    if (!m_objState.hovered || m_objState.pressed) {
        return eMoved;
    }
    m_objState.pressed = true;
    return InteractionChange::Press;
}

InteractionChange OverlayInteraction::OnUp(Uv uvUv) noexcept
{
    const InteractionChange eMoved = OnMove(uvUv);
    if (!m_objState.pressed) {
        return eMoved;
    }
    m_objState.pressed = false;
    if (m_objState.hovered) {
        ++m_objState.clicks;
        return InteractionChange::Click;
    }
    return InteractionChange::Release;
}

InteractionChange OverlayInteraction::OnLeave() noexcept
{
    const bool bWasHovered = m_objState.hovered;
    const bool bWasPressed = m_objState.pressed;
    m_objState.hovered = false;
    m_objState.pressed = false;
    m_objState.cursor = {-1.0f, -1.0f};
    if (bWasPressed) {
        return InteractionChange::Release;
    }
    return bWasHovered ? InteractionChange::HoverLeave : InteractionChange::None;
}

void OverlayInteraction::PointerMove(Uv uvUv)
{
    Log(OnMove(uvUv));
}

void OverlayInteraction::PointerDown(Uv uvUv)
{
    Log(OnDown(uvUv));
}

void OverlayInteraction::PointerUp(Uv uvUv)
{
    Log(OnUp(uvUv));
}

void OverlayInteraction::PointerLeave()
{
    Log(OnLeave());
}

void OverlayInteraction::Log(InteractionChange eChange) const
{
    if (!m_strLogSource.empty()) {
        LogInteraction(m_strLogSource, eChange, m_objState);
    }
}

std::string_view ToString(InteractionChange eChange) noexcept
{
    switch (eChange) {
    case InteractionChange::HoverEnter:
        return "hover-enter";
    case InteractionChange::HoverLeave:
        return "hover-leave";
    case InteractionChange::Press:
        return "press";
    case InteractionChange::Release:
        return "release";
    case InteractionChange::Click:
        return "click";
    case InteractionChange::None:
        break;
    }
    return "none";
}

void LogInteraction(std::string_view svSource, InteractionChange eChange, const InteractionState& objState)
{
    if (eChange == InteractionChange::None) {
        return;
    }
    const std::string_view svName = ToString(eChange);
    std::printf("[%.*s] %.*s uv=(%.3f, %.3f) clicks=%u\n", static_cast<int>(svSource.size()), svSource.data(),
                static_cast<int>(svName.size()), svName.data(), static_cast<double>(objState.cursor.u),
                static_cast<double>(objState.cursor.v), objState.clicks);
    std::fflush(stdout);
}

}
