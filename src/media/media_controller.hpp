#pragma once

#include <atomic>
#include <condition_variable>
#include <deque>
#include <mutex>
#include <string>
#include <string_view>
#include <thread>

namespace media {

enum class Command {
    TogglePlay,
    Next,
    Previous,
};

struct MediaState {
    bool available = false;
    bool playing = false;
    std::string title;
    std::string artist;
    std::string app;

    friend bool operator==(const MediaState&, const MediaState&) = default;
};

struct Labels {
    std::string title;
    std::string artist;
    std::string playButton;
};

[[nodiscard]] Labels MakeLabels(const MediaState& objState);
[[nodiscard]] bool ParseAction(std::string_view svAction, Command& eCommand) noexcept;

class MediaController final {
public:
    MediaController();
    ~MediaController();

    MediaController(const MediaController&) = delete;
    MediaController& operator=(const MediaController&) = delete;
    MediaController(MediaController&&) = delete;
    MediaController& operator=(MediaController&&) = delete;

    void Send(Command eCommand);
    [[nodiscard]] MediaState Snapshot() const;
    [[nodiscard]] unsigned Generation() const noexcept { return m_atomicGeneration.load(std::memory_order_acquire); }

private:
    void Run();

    mutable std::mutex m_objMutex;
    std::condition_variable m_objWake;
    std::deque<Command> m_dqCommands;
    MediaState m_objState;
    std::atomic<unsigned> m_atomicGeneration{0};
    bool m_bStop = false;
    std::thread m_objWorker;
};

}
