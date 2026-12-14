#pragma once

#include "core/core_interaction.hpp"

#include <array>
#include <cstddef>
#include <functional>
#include <optional>
#include <string_view>

namespace xr {

enum class Hand : std::size_t {
    Left = 0,
    Right = 1,
};

struct HandSample {
    bool tracked = false;
    bool hit = false;
    Uv uv{-1.0f, -1.0f};
    bool trigger = false;
    int target = 0;
    bool rightClick = false;
    bool middleClick = false;
};

struct LaserFrame {
    std::array<HandSample, 2> hands{};
    double time = 0.0;

    [[nodiscard]] HandSample& operator[](Hand eHand) noexcept { return hands[static_cast<std::size_t>(eHand)]; }
    [[nodiscard]] const HandSample& operator[](Hand eHand) const noexcept { return hands[static_cast<std::size_t>(eHand)]; }
};

struct LaserOutput {
    std::optional<Hand> activeHand;
    std::optional<Uv> cursor;
    std::optional<int> target;
    bool pressed = false;
    bool released = false;
    bool activeChanged = false;
    bool longPressed = false;
    bool altClicked = false;
};

inline constexpr double kPressLookbackSeconds = 0.045;

class LaserPointer final {
public:
    static constexpr double kLongPressSeconds = 0.6;
    static constexpr float kLongPressSlop = 0.02f;

    using SinkResolver = std::function<PointerSink*(int iTarget)>;

    explicit LaserPointer(PointerSink& objSink);
    explicit LaserPointer(SinkResolver fnResolver);

    void SetAllowedHands(bool bLeft, bool bRight) noexcept;
    [[nodiscard]] bool IsAllowed(Hand eHand) const noexcept { return m_rgAllowed[static_cast<std::size_t>(eHand)]; }

    LaserOutput Update(const LaserFrame& objFrame);
    void Reset();

    [[nodiscard]] std::optional<Hand> ActiveHand() const noexcept { return m_optActive; }
    [[nodiscard]] std::optional<int> Target() const noexcept { return m_bHovering || m_bPressed ? std::optional<int>{m_iTarget} : std::nullopt; }
    [[nodiscard]] bool Pressed() const noexcept { return m_bPressed; }
    [[nodiscard]] bool Hovering() const noexcept { return m_bHovering; }

private:
    [[nodiscard]] bool Usable(const LaserFrame& objFrame, Hand eHand) const noexcept;
    [[nodiscard]] PointerSink* Sink(int iTarget) const;
    void MoveTo(int iTarget, Uv uvUv);
    void Leave();

    SinkResolver m_fnResolver;
    std::array<bool, 2> m_rgAllowed{true, true};
    struct Recent {
        double time = -1.0;
        int target = 0;
        Uv uv{};
    };
    [[nodiscard]] Uv PressPoint(Hand eHand, const HandSample& objSample, double dNow) const noexcept;
    std::array<std::array<Recent, 8>, 2> m_rgHistory{};
    std::array<std::size_t, 2> m_rgHistoryNext{0, 0};
    std::array<bool, 2> m_rgPreviousTrigger{false, false};
    std::array<bool, 2> m_rgPreviousRight{false, false};
    std::array<bool, 2> m_rgPreviousMiddle{false, false};
    std::optional<Hand> m_optActive;
    bool m_bPressed = false;
    bool m_bHovering = false;
    bool m_bLongFired = false;
    int m_iTarget = 0;
    double m_dPressTime = 0.0;
    Uv m_uvPressUv{-1.0f, -1.0f};
    Uv m_uvLast{-1.0f, -1.0f};
};

[[nodiscard]] std::string_view ToString(Hand eHand) noexcept;

}
