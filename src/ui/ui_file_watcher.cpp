#include "ui/ui_file_watcher.hpp"

#include <system_error>

namespace {

HANDLE WatchDirectory(const std::filesystem::path& objDirectory)
{
    constexpr DWORD dwChanges = FILE_NOTIFY_CHANGE_LAST_WRITE | FILE_NOTIFY_CHANGE_FILE_NAME | FILE_NOTIFY_CHANGE_SIZE;
    const HANDLE hHandle = FindFirstChangeNotificationW(objDirectory.c_str(), FALSE, dwChanges);
    return hHandle == INVALID_HANDLE_VALUE ? nullptr : hHandle;
}

}

FileWatcher::FileWatcher(std::filesystem::path objFile) : m_objPath(std::move(objFile))
{
    std::error_code objEc;
    std::filesystem::path objDirectory = m_objPath.parent_path();
    if (objDirectory.empty()) {
        objDirectory = std::filesystem::current_path(objEc);
    }
    m_hHandle = WatchDirectory(objDirectory);
    m_objLast = Read(m_objPath);
}

FileWatcher::~FileWatcher()
{
    if (m_hHandle) {
        FindCloseChangeNotification(m_hHandle);
    }
}

FileWatcher::Stamp FileWatcher::Read(const std::filesystem::path& objPath) noexcept
{
    std::error_code objEc;
    Stamp objStamp;
    objStamp.time = std::filesystem::last_write_time(objPath, objEc);
    if (objEc) {
        return {};
    }
    objStamp.size = std::filesystem::file_size(objPath, objEc);
    if (objEc) {
        return {};
    }
    objStamp.exists = true;
    return objStamp;
}

bool FileWatcher::Poll()
{
    if (m_hHandle && WaitForSingleObject(m_hHandle, 0) == WAIT_OBJECT_0) {
        FindNextChangeNotification(m_hHandle);
    }
    const Stamp objCurrent = Read(m_objPath);
    if (objCurrent == m_objLast) {
        return false;
    }
    m_objLast = objCurrent;
    return objCurrent.exists;
}

DirectoryWatcher::DirectoryWatcher(const std::filesystem::path& objDirectory)
    : m_hHandle(WatchDirectory(objDirectory))
{
}

DirectoryWatcher::~DirectoryWatcher()
{
    if (m_hHandle) {
        FindCloseChangeNotification(m_hHandle);
    }
}

bool DirectoryWatcher::Poll()
{
    if (!m_hHandle || WaitForSingleObject(m_hHandle, 0) != WAIT_OBJECT_0) {
        return false;
    }
    FindNextChangeNotification(m_hHandle);
    return true;
}
