#include "Common.hpp"

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace mb
{
std::filesystem::path ExecutablePath()
{
#ifdef _WIN32
    wchar_t buffer[32768]{};
    DWORD length = GetModuleFileNameW(nullptr, buffer, static_cast<DWORD>(std::size(buffer)));
    if (length > 0 && length < std::size(buffer))
        return std::filesystem::path(buffer);
#endif
    std::error_code ec;
    auto path = std::filesystem::read_symlink("/proc/self/exe", ec);
    if (!ec) return path;
    return std::filesystem::current_path(ec);
}

std::filesystem::path AppRoot()
{
    namespace fs = std::filesystem;
    std::error_code ec;
    fs::path exe = ExecutablePath();
    fs::path dir = fs::is_directory(exe, ec) ? exe : exe.parent_path();
    fs::path probe = dir;
    for (int i = 0; i < 5; ++i)
    {
        if (fs::exists(probe / "config" / "settings.json", ec)) return probe;
        if (!probe.has_parent_path() || probe.parent_path() == probe) break;
        probe = probe.parent_path();
    }
    fs::path cwd = fs::current_path(ec);
    if (fs::exists(cwd / "config" / "settings.json", ec)) return cwd;
    if (dir.filename() == "bin") return dir.parent_path();
    return dir;
}
}
