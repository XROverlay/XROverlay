#pragma once

#include <memory>
#include <utility>
#include <vector>

namespace app {

template <typename Panel, typename Overlay, typename Create, typename Register>
Panel& InstallPanel(std::unique_ptr<Panel> pPanel, std::vector<std::unique_ptr<Panel>>& vecOwners,
                    std::vector<Overlay*>& vecOverlays, Create objCreateOverlay, Register objRegisterHost)
{
    pPanel->m_pPanel = objCreateOverlay(*pPanel);
    Panel& objInstalled = *pPanel;
    vecOverlays.push_back(objInstalled.m_pPanel.get());
    try {
        vecOwners.push_back(std::move(pPanel));
    } catch (...) {
        vecOverlays.pop_back();
        throw;
    }
    try {
        objRegisterHost(objInstalled);
    } catch (...) {
        vecOverlays.pop_back();
        vecOwners.pop_back();
        throw;
    }
    return objInstalled;
}

}
