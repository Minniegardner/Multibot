#pragma once

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <ctime>
#include <cstdio>
#include <filesystem>
#include <iomanip>
#include <map>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

namespace mb
{
using SteadyClock = std::chrono::steady_clock;
using SystemClock = std::chrono::system_clock;

inline std::int64_t NowMs()
{
    return std::chrono::duration_cast<std::chrono::milliseconds>(
        SteadyClock::now().time_since_epoch()).count();
}

inline std::int64_t UnixMs()
{
    return std::chrono::duration_cast<std::chrono::milliseconds>(
        SystemClock::now().time_since_epoch()).count();
}

inline std::string Trim(std::string s)
{
    auto notSpace = [](unsigned char c) { return !std::isspace(c); };
    s.erase(s.begin(), std::find_if(s.begin(), s.end(), notSpace));
    s.erase(std::find_if(s.rbegin(), s.rend(), notSpace).base(), s.end());
    return s;
}

inline std::string ToLower(std::string s)
{
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s;
}

inline bool IsLoopbackHost(const std::string& host)
{
    const std::string h = ToLower(Trim(host));
    if (h == "localhost" || h == "::1" || h == "[::1]") return true;
    if (h.rfind("127.", 0) != 0) return false;
    for (std::size_t i = 4; i < h.size(); ++i)
        if (!std::isdigit(static_cast<unsigned char>(h[i])) && h[i] != '.') return false;
    return true;
}

inline std::vector<std::string> Split(std::string_view text, char delimiter)
{
    std::vector<std::string> out;
    std::size_t start = 0;
    while (start <= text.size())
    {
        std::size_t pos = text.find(delimiter, start);
        if (pos == std::string_view::npos)
        {
            out.emplace_back(text.substr(start));
            break;
        }
        out.emplace_back(text.substr(start, pos - start));
        start = pos + 1;
    }
    return out;
}

inline std::vector<std::string> SplitLines(std::string_view text)
{
    std::vector<std::string> out;
    std::size_t start = 0;
    while (start <= text.size())
    {
        std::size_t pos = text.find('\n', start);
        std::string line = pos == std::string_view::npos ? std::string(text.substr(start)) : std::string(text.substr(start, pos - start));
        if (!line.empty() && line.back() == '\r') line.pop_back();
        out.push_back(std::move(line));
        if (pos == std::string_view::npos) break;
        start = pos + 1;
    }
    return out;
}

inline std::string Join(const std::vector<std::string>& items, const std::string& separator)
{
    std::string out;
    for (std::size_t i = 0; i < items.size(); ++i)
    {
        if (i) out += separator;
        out += items[i];
    }
    return out;
}

inline std::string FormatBytes(std::uint64_t bytes)
{
    static const char* units[] = { "B", "KB", "MB", "GB", "TB" };
    double value = static_cast<double>(bytes);
    int unit = 0;
    while (value >= 1024.0 && unit < 4)
    {
        value /= 1024.0;
        ++unit;
    }
    std::ostringstream ss;
    if (unit == 0) ss << static_cast<std::uint64_t>(value) << " " << units[unit];
    else ss << std::fixed << std::setprecision(value >= 100.0 ? 0 : (value >= 10.0 ? 1 : 2)) << value << " " << units[unit];
    return ss.str();
}

inline std::string FormatMs(double ms)
{
    std::ostringstream ss;
    if (!std::isfinite(ms)) return "N/A";
    if (ms >= 1000.0) ss << std::fixed << std::setprecision(2) << (ms / 1000.0) << " s";
    else ss << std::fixed << std::setprecision(ms >= 100.0 ? 0 : (ms >= 10.0 ? 1 : 2)) << ms << " ms";
    return ss.str();
}

inline std::string FormatMb(double mb)
{
    std::ostringstream ss;
    if (!std::isfinite(mb)) return "N/A";
    if (mb >= 1024.0) ss << std::fixed << std::setprecision(2) << (mb / 1024.0) << " GB";
    else ss << std::fixed << std::setprecision(mb >= 100.0 ? 0 : 1) << mb << " MB";
    return ss.str();
}

inline std::string FormatPercent(double ratio)
{
    std::ostringstream ss;
    ss << std::fixed << std::setprecision(1) << (ratio * 100.0) << "%";
    return ss.str();
}

inline std::string FormatDuration(double seconds)
{
    std::ostringstream ss;
    if (seconds < 60.0) ss << std::fixed << std::setprecision(1) << seconds << "s";
    else
    {
        int total = static_cast<int>(seconds);
        ss << (total / 3600) << "h " << ((total % 3600) / 60) << "m " << (total % 60) << "s";
    }
    return ss.str();
}

inline std::string NowString(const char* fmt = "%Y-%m-%d %H:%M:%S")
{
    std::time_t now = std::time(nullptr);
    std::tm tm{};
#ifdef _WIN32
    localtime_s(&tm, &now);
#else
    localtime_r(&now, &tm);
#endif
    char buffer[64]{};
    std::strftime(buffer, sizeof(buffer), fmt, &tm);
    return buffer;
}

inline std::string NowCompact()
{
    return NowString("%Y%m%d-%H%M%S");
}

std::filesystem::path ExecutablePath();
std::filesystem::path AppRoot();

inline bool EnsureDirectory(const std::filesystem::path& path)
{
    std::error_code ec;
    std::filesystem::create_directories(path, ec);
    return !ec || std::filesystem::is_directory(path, ec);
}

inline std::string SanitizeSingleLine(std::string s, std::size_t limit = 200)
{
    for (char& c : s)
    {
        if (c == '\r' || c == '\n' || c == '\t') c = ' ';
    }
    if (s.size() > limit) s.resize(limit);
    return s;
}
}
