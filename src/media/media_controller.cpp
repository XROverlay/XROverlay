#include "media/media_controller.hpp"

#include <chrono>
#include <cstdio>
#include <optional>

#include <windows.h>

#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Media.Control.h>

namespace media {

namespace {

using winrt::Windows::Media::Control::GlobalSystemMediaTransportControlsSession;
using winrt::Windows::Media::Control::GlobalSystemMediaTransportControlsSessionManager;
using winrt::Windows::Media::Control::GlobalSystemMediaTransportControlsSessionPlaybackStatus;

constexpr auto kDurPollInterval = std::chrono::milliseconds(1000);
constexpr auto kDurAfterCommand = std::chrono::milliseconds(150);

void SendMediaKey(WORD wKey)
{
    INPUT rgInputs[2]{};
    rgInputs[0].type = INPUT_KEYBOARD;
    rgInputs[0].ki.wVk = wKey;
    rgInputs[1] = rgInputs[0];
    rgInputs[1].ki.dwFlags = KEYEVENTF_KEYUP;
    SendInput(2, rgInputs, sizeof(INPUT));
}

WORD KeyFor(Command eCommand) noexcept
{
    switch (eCommand) {
    case Command::Next:
        return VK_MEDIA_NEXT_TRACK;
    case Command::Previous:
        return VK_MEDIA_PREV_TRACK;
    case Command::TogglePlay:
    default:
        return VK_MEDIA_PLAY_PAUSE;
    }
}

bool Execute(const GlobalSystemMediaTransportControlsSession& objSession, Command eCommand)
{
    switch (eCommand) {
    case Command::Next:
        return objSession.TrySkipNextAsync().get();
    case Command::Previous:
        return objSession.TrySkipPreviousAsync().get();
    case Command::TogglePlay:
    default:
        return objSession.TryTogglePlayPauseAsync().get();
    }
}

MediaState Read(const GlobalSystemMediaTransportControlsSessionManager& objManager)
{
    MediaState objState;
    const GlobalSystemMediaTransportControlsSession objSession = objManager.GetCurrentSession();
    if (!objSession) {
        return objState;
    }
    objState.available = true;
    objState.app = winrt::to_string(objSession.SourceAppUserModelId());
    if (const auto objInfo = objSession.GetPlaybackInfo()) {
        objState.playing = objInfo.PlaybackStatus() == GlobalSystemMediaTransportControlsSessionPlaybackStatus::Playing;
    }
    if (const auto objProps = objSession.TryGetMediaPropertiesAsync().get()) {
        objState.title = winrt::to_string(objProps.Title());
        objState.artist = winrt::to_string(objProps.Artist());
    }
    return objState;
}

}

Labels MakeLabels(const MediaState& objState)
{
    Labels objLabels;
    if (!objState.available) {
        objLabels.title = "Nothing playing";
    } else if (objState.title.empty()) {
        objLabels.title = objState.app.empty() ? "Unknown track" : objState.app;
    } else {
        objLabels.title = objState.title;
    }
    objLabels.artist = objState.available ? objState.artist : std::string{};
    objLabels.playButton = objState.available && objState.playing ? "Pause" : "Play";
    return objLabels;
}

bool ParseAction(std::string_view svAction, Command& eCommand) noexcept
{
    if (svAction == "media_toggle") {
        eCommand = Command::TogglePlay;
    } else if (svAction == "media_next") {
        eCommand = Command::Next;
    } else if (svAction == "media_prev") {
        eCommand = Command::Previous;
    } else {
        return false;
    }
    return true;
}

MediaController::MediaController() : m_objWorker([this] { Run(); }) {}

MediaController::~MediaController()
{
    {
        const std::lock_guard lockLock(m_objMutex);
        m_bStop = true;
    }
    m_objWake.notify_all();
    m_objWorker.join();
}

void MediaController::Send(Command eCommand)
{
    {
        const std::lock_guard lockLock(m_objMutex);
        m_dqCommands.push_back(eCommand);
    }
    m_objWake.notify_all();
}

MediaState MediaController::Snapshot() const
{
    const std::lock_guard lockLock(m_objMutex);
    return m_objState;
}

void MediaController::Run()
{
    winrt::init_apartment(winrt::apartment_type::multi_threaded);
    std::optional<GlobalSystemMediaTransportControlsSessionManager> optManager;
    try {
        optManager = GlobalSystemMediaTransportControlsSessionManager::RequestAsync().get();
    } catch (const winrt::hresult_error& objE) {
        std::fprintf(stderr, "[media] media session API unavailable (%s): using media keys\n", winrt::to_string(objE.message()).c_str());
    }

    std::unique_lock lockLock(m_objMutex);
    while (!m_bStop) {
        std::deque<Command> dqPending;
        dqPending.swap(m_dqCommands);
        lockLock.unlock();

        for (const Command eCommand : dqPending) {
            bool bHandled = false;
            try {
                if (optManager) {
                    if (const auto objSession = optManager->GetCurrentSession()) {
                        bHandled = Execute(objSession, eCommand);
                    }
                }
            } catch (const winrt::hresult_error&) {
                bHandled = false;
            }
            if (!bHandled) {
                SendMediaKey(KeyFor(eCommand));
            }
        }
        if (!dqPending.empty()) {
            std::this_thread::sleep_for(kDurAfterCommand);
        }

        MediaState objNext;
        try {
            if (optManager) {
                objNext = Read(*optManager);
            }
        } catch (const winrt::hresult_error&) {
            objNext = {};
        }

        lockLock.lock();
        if (!(objNext == m_objState)) {
            m_objState = std::move(objNext);
            m_atomicGeneration.fetch_add(1, std::memory_order_acq_rel);
        }
        m_objWake.wait_for(lockLock, kDurPollInterval, [this] { return m_bStop || !m_dqCommands.empty(); });
    }
    lockLock.unlock();
    optManager.reset();
    winrt::uninit_apartment();
}

}
