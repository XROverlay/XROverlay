#pragma once

#include "core/core_card_layout.hpp"
#include "core/core_overlay_math.hpp"

#include <cstdint>
#include <string>
#include <string_view>
#include <utility>

namespace xr {

struct Uv {
    float u;
    float v;
};

enum class InteractionChange {
    None,
    HoverEnter,
    HoverLeave,
    Press,
    Release,
    Click,
};

struct InteractionState {
    Uv cursor{-1.0f, -1.0f};
    bool hovered = false;
    bool pressed = false;
    std::uint32_t clicks = 0;
};

[[nodiscard]] constexpr bool HitCard(Uv uvUv) noexcept
{
    const float fX = uvUv.u * static_cast<float>(card::kWidth);
    const float fY = uvUv.v * static_cast<float>(card::kHeight);
    const float fLeft = card::kInset;
    const float fTop = card::kInset;
    const float fRight = static_cast<float>(card::kWidth) - card::kInset;
    const float fBottom = static_cast<float>(card::kHeight) - card::kInset;
    if (fX < fLeft || fX > fRight || fY < fTop || fY > fBottom) {
        return false;
    }
    const float fCx = fX < fLeft + card::kRadius ? fLeft + card::kRadius : (fX > fRight - card::kRadius ? fRight - card::kRadius : fX);
    const float fCy = fY < fTop + card::kRadius ? fTop + card::kRadius : (fY > fBottom - card::kRadius ? fBottom - card::kRadius : fY);
    const float fDx = fX - fCx;
    const float fDy = fY - fCy;
    return fDx * fDx + fDy * fDy <= card::kRadius * card::kRadius;
}

[[nodiscard]] constexpr Uv FromOpenVrMouse(float fX, float fY) noexcept
{
    return {fX, 1.0f - fY};
}

[[nodiscard]] constexpr Uv ClientToUv(const Rect& rcOverlayRect, float fClientX, float fClientY) noexcept
{
    if (rcOverlayRect.width <= 0.0f || rcOverlayRect.height <= 0.0f) {
        return {-1.0f, -1.0f};
    }
    return {(fClientX - rcOverlayRect.x) / rcOverlayRect.width, (fClientY - rcOverlayRect.y) / rcOverlayRect.height};
}

enum class AltButton {
    Right,
    Middle,
};

class PointerSink {
public:
    PointerSink() = default;
    PointerSink(const PointerSink&) = default;
    PointerSink& operator=(const PointerSink&) = default;
    virtual ~PointerSink() = default;

    virtual void PointerMove(Uv uvUv) = 0;
    virtual void PointerDown(Uv uvUv) = 0;
    virtual void PointerUp(Uv uvUv) = 0;
    virtual void PointerLeave() = 0;
    virtual void PointerAltClick(Uv, AltButton) {}
    virtual void PointerLongPress(Uv) {}
};

class OverlayInteraction final : public PointerSink {
public:
    explicit OverlayInteraction(std::string strLogSource = {}) : m_strLogSource(std::move(strLogSource)) {}

    void PointerMove(Uv uvUv) override;
    void PointerDown(Uv uvUv) override;
    void PointerUp(Uv uvUv) override;
    void PointerLeave() override;

    InteractionChange OnMove(Uv uvUv) noexcept;
    InteractionChange OnDown(Uv uvUv) noexcept;
    InteractionChange OnUp(Uv uvUv) noexcept;
    InteractionChange OnLeave() noexcept;

    [[nodiscard]] const InteractionState& State() const noexcept { return m_objState; }

private:
    void Log(InteractionChange eChange) const;

    InteractionState m_objState;
    std::string m_strLogSource;
};

[[nodiscard]] std::string_view ToString(InteractionChange eChange) noexcept;

void LogInteraction(std::string_view svSource, InteractionChange eChange, const InteractionState& objState);

}
