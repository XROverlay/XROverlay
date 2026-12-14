#pragma once

#include <cstdint>
#include <filesystem>

#include <windows.h>

class DirectoryWatcher final {
public:
    explicit DirectoryWatcher(const std::filesystem::path& objDirectory);
    ~DirectoryWatcher();

    DirectoryWatcher(const DirectoryWatcher&) = delete;
    DirectoryWatcher& operator=(const DirectoryWatcher&) = delete;
    DirectoryWatcher(DirectoryWatcher&&) = delete;
    DirectoryWatcher& operator=(DirectoryWatcher&&) = delete;

    [[nodiscard]] HANDLE WaitHandle() const noexcept { return m_hHandle; }
    [[nodiscard]] bool Poll();

private:
    HANDLE m_hHandle = nullptr;
};

class FileWatcher final {
public:
    explicit FileWatcher(std::filesystem::path objFile);
    ~FileWatcher();

    FileWatcher(const FileWatcher&) = delete;
    FileWatcher& operator=(const FileWatcher&) = delete;
    FileWatcher(FileWatcher&&) = delete;
    FileWatcher& operator=(FileWatcher&&) = delete;

    [[nodiscard]] HANDLE WaitHandle() const noexcept { return m_hHandle; }
    [[nodiscard]] const std::filesystem::path& Path() const noexcept { return m_objPath; }
    [[nodiscard]] bool Poll();

private:
    struct Stamp {
        std::filesystem::file_time_type time{};
        std::uintmax_t size = 0;
        bool exists = false;

        bool operator==(const Stamp&) const = default;
    };

    [[nodiscard]] static Stamp Read(const std::filesystem::path& objPath) noexcept;

    std::filesystem::path m_objPath;
    HANDLE m_hHandle = nullptr;
    Stamp m_objLast;
};
