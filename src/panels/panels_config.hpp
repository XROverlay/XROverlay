#pragma once

#include "core/core_overlay_math.hpp"

#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace panels {

enum class PanelKind {
    Ui,
    Desktop,
    Keyboard,
};

enum class Anchor {
    World,
    LeftWrist,
    RightWrist,
};

struct PanelSpec {
    std::string id;
    std::string title;
    PanelKind kind = PanelKind::Ui;
    std::filesystem::path layout;
    unsigned pixelWidth = 512;
    unsigned pixelHeight = 256;
    int monitor = 0;
    Anchor anchor = Anchor::World;
    float widthMeters = 0.5f;
    float curvature = 0.0f;
    xr::Matrix34 pose = xr::Identity();
    bool visible = true;
};

struct ConfigResult {
    std::vector<PanelSpec> panels;
    std::string error;
};

[[nodiscard]] ConfigResult ParsePanelConfig(std::string_view svJson, const std::filesystem::path& objBaseDirectory);
[[nodiscard]] ConfigResult LoadPanelConfig(const std::filesystem::path& objFile);

[[nodiscard]] std::string_view ToString(Anchor eAnchor) noexcept;
[[nodiscard]] std::optional<Anchor> AnchorFromName(std::string_view svName) noexcept;

struct PanelState {
    Anchor anchor = Anchor::World;
    xr::Matrix34 pose = xr::Identity();
    float widthMeters = 0.5f;
    float curvature = 0.0f;
    bool visible = true;

    friend bool operator==(const PanelState&, const PanelState&) = default;
};

using LayoutState = std::map<std::string, PanelState, std::less<>>;

[[nodiscard]] std::string SerializeLayout(const LayoutState& mapLayout);
[[nodiscard]] std::optional<LayoutState> ParseLayout(std::string_view svJson, std::string* pError = nullptr);
bool SaveLayout(const std::filesystem::path& objFile, const LayoutState& mapLayout, std::string* pError = nullptr);
[[nodiscard]] std::optional<LayoutState> LoadLayout(const std::filesystem::path& objFile, std::string* pError = nullptr);
[[nodiscard]] std::filesystem::path DefaultLayoutDirectory();

}
