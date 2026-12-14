#pragma once

#include "keyboard/keyboard_model.hpp"
#include "ui/ui_document.hpp"

#include <functional>
#include <span>
#include <string>

namespace keyboard {

class KeyboardController final {
public:
    using Injector = std::function<void(std::span<const Stroke>)>;
    using Clicker = std::function<void()>;

    KeyboardController(bool bIso, LabelProvider fnLabels, std::map<std::uint16_t, std::string> mapOverrides, Injector fnInject, Clicker fnClick);

    [[nodiscard]] std::string Xrui() const { return GenerateXrui(m_objState); }
    [[nodiscard]] const KeyboardState& State() const noexcept { return m_objState; }
    [[nodiscard]] const std::string& Typed() const noexcept { return m_strTyped; }

    void Publish(ui::UiDocument& objDocument) const;
    void SetLayout(LabelProvider fnLabels, std::string strName);
    void SyncCaps(bool bCaps);
    [[nodiscard]] bool Handle(const ui::ActionEvent& objEvent);
    // Updates a document initialized by Publish.
    [[nodiscard]] bool HandleAndPublish(const ui::ActionEvent& objEvent, ui::UiDocument& objDocument);
    [[nodiscard]] bool TakeHide() noexcept { return m_objState.HideRequested(); }
    [[nodiscard]] const std::string& LayoutName() const noexcept { return m_strLayoutName; }

private:
    void Record(std::size_t nIndex);

    KeyboardState m_objState;
    Injector m_fnInject;
    Clicker m_fnClick;
    std::string m_strTyped;
    std::string m_strLayoutName;
};

}
