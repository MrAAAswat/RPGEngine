#include "Links.hpp"

#include <string>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace fs = std::filesystem;

namespace Links {

bool IsLink(const fs::path& path) {
#ifdef _WIN32
    WIN32_FIND_DATAW found;
    const HANDLE handle = FindFirstFileW(path.wstring().c_str(), &found);
    if (handle == INVALID_HANDLE_VALUE) return false;
    FindClose(handle);
    // Only these two: files that OneDrive keeps are "reparse points" as well.
    return (found.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0 &&
           (found.dwReserved0 == IO_REPARSE_TAG_SYMLINK || found.dwReserved0 == IO_REPARSE_TAG_MOUNT_POINT);
#else
    std::error_code ec;
    return fs::is_symlink(fs::symlink_status(path, ec));
#endif
}

bool LeadsNowhere(const fs::path& path) {
    if (!IsLink(path)) return false;
#ifdef _WIN32
    const HANDLE handle = CreateFileW(path.wstring().c_str(), 0, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                                      OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, nullptr);
    if (handle == INVALID_HANDLE_VALUE) return GetLastError() == ERROR_FILE_NOT_FOUND || GetLastError() == ERROR_PATH_NOT_FOUND;
    CloseHandle(handle);
    return false;
#else
    std::error_code ec;
    return !fs::exists(path, ec);
#endif
}

fs::path RealPath(const fs::path& path) {
#ifdef _WIN32
    const HANDLE handle = CreateFileW(path.wstring().c_str(), 0, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                                      OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, nullptr);
    if (handle != INVALID_HANDLE_VALUE) {
        std::wstring real(32768, L'\0');
        const DWORD n = GetFinalPathNameByHandleW(handle, real.data(), static_cast<DWORD>(real.size()), 0);
        CloseHandle(handle);
        if (n > 0 && n < real.size()) {
            real.resize(n);
            const std::wstring network = L"\\\\?\\UNC\\", local = L"\\\\?\\";
            if (real.compare(0, network.size(), network) == 0) return fs::path(L"\\\\" + real.substr(network.size()));
            if (real.compare(0, local.size(), local) == 0) return fs::path(real.substr(local.size()));
            return fs::path(real);
        }
    }
#else
    std::error_code real;
    if (fs::path found = fs::canonical(path, real); !real) return found;
#endif
    std::error_code ec;
    return fs::absolute(path, ec).lexically_normal();
}

}  // namespace Links
