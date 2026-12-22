#pragma once

#include "Common.hpp"

#include <atomic>
#include <deque>
#include <mutex>

namespace mb
{
enum class LogLevel
{
    Debug = 0,
    Info = 1,
    Warn = 2,
    Error = 3
};

struct LogEntry
{
    std::int64_t timeMs = 0;
    LogLevel level = LogLevel::Info;
    std::string component;
    std::string message;
};

class Logger
{
public:
    static Logger& Instance();

    void Init(const std::filesystem::path& logDir);
    void Write(LogLevel level, const std::string& component, const std::string& message);
    std::vector<LogEntry> Recent(std::size_t maxCount = 200) const;

private:
    Logger() = default;
    mutable std::mutex m_mutex;
    std::deque<LogEntry> m_entries;
    std::filesystem::path m_logFile;
    bool m_initialized = false;
};

void LogDebug(const std::string& component, const std::string& message);
void LogInfo(const std::string& component, const std::string& message);
void LogWarn(const std::string& component, const std::string& message);
void LogError(const std::string& component, const std::string& message);
const char* LogLevelName(LogLevel level);
}
