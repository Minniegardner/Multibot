#include "Logger.hpp"

#include <fstream>

namespace mb
{
Logger& Logger::Instance()
{
    static Logger instance;
    return instance;
}

void Logger::Init(const std::filesystem::path& logDir)
{
    std::lock_guard lock(m_mutex);
    EnsureDirectory(logDir);
    m_logFile = logDir / "multibot.log";
    m_initialized = true;
}

void Logger::Write(LogLevel level, const std::string& component, const std::string& message)
{
    LogEntry entry;
    entry.timeMs = UnixMs();
    entry.level = level;
    entry.component = component;
    entry.message = SanitizeSingleLine(message, 4000);
    std::string line;
    {
        std::lock_guard lock(m_mutex);
        m_entries.push_back(entry);
        if (m_entries.size() > 1200) m_entries.pop_front();
        auto unixNow = UnixMs();
        std::time_t seconds = static_cast<std::time_t>(unixNow / 1000);
        std::tm tm{};
#ifdef _WIN32
        localtime_s(&tm, &seconds);
#else
        localtime_r(&seconds, &tm);
#endif
        char ts[64]{};
        std::snprintf(ts, sizeof(ts), "%04d-%02d-%02d %02d:%02d:%02d.%03d",
            tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday, tm.tm_hour, tm.tm_min, tm.tm_sec,
            static_cast<int>(unixNow % 1000));
        line = std::string(ts) + " [" + LogLevelName(level) + "] [" + component + "] " + entry.message + "\n";
        if (m_initialized && !m_logFile.empty())
        {
            std::ofstream out(m_logFile, std::ios::app | std::ios::binary);
            if (out) out << line;
        }
    }
}

std::vector<LogEntry> Logger::Recent(std::size_t maxCount) const
{
    std::lock_guard lock(m_mutex);
    std::vector<LogEntry> out;
    std::size_t count = std::min(maxCount, m_entries.size());
    out.reserve(count);
    auto start = m_entries.end() - static_cast<std::ptrdiff_t>(count);
    for (auto it = start; it != m_entries.end(); ++it) out.push_back(*it);
    return out;
}

const char* LogLevelName(LogLevel level)
{
    switch (level)
    {
    case LogLevel::Debug: return "DEBUG";
    case LogLevel::Info: return "INFO";
    case LogLevel::Warn: return "WARN";
    case LogLevel::Error: return "ERROR";
    }
    return "INFO";
}

void LogDebug(const std::string& component, const std::string& message) { Logger::Instance().Write(LogLevel::Debug, component, message); }
void LogInfo(const std::string& component, const std::string& message) { Logger::Instance().Write(LogLevel::Info, component, message); }
void LogWarn(const std::string& component, const std::string& message) { Logger::Instance().Write(LogLevel::Warn, component, message); }
void LogError(const std::string& component, const std::string& message) { Logger::Instance().Write(LogLevel::Error, component, message); }
}
