#pragma once

#include "../Core/Common.hpp"
#include "../Core/Config.hpp"

#include <atomic>
#include <mutex>
#include <thread>
#include <unordered_map>
#include <vector>

namespace mb
{
struct ProcessMetrics
{
    std::uint32_t pid = 0;
    std::string name;
    double cpuPercent = 0.0;
    double workingSetMb = 0.0;
    double privateMb = 0.0;
    std::uint32_t threads = 0;
    std::uint32_t handles = 0;
    double ioReadMb = 0.0;
    double ioWriteMb = 0.0;
    bool accessible = false;
};

struct SystemMetrics
{
    double cpuPercent = 0.0;
    double memoryUsedMb = 0.0;
    double memoryTotalMb = 0.0;
    double memoryUsedPercent = 0.0;
    std::uint32_t processCount = 0;
    std::uint32_t threadCount = 0;
    std::uint64_t totalHandles = 0;
    bool valid = false;
};

struct DbProbeMetrics
{
    bool enabled = false;
    bool tcpReachable = false;
    double tcpConnectMs = 0.0;
    std::string tcpError;
    bool mysqlConfigured = false;
    bool mysqlReachable = false;
    double mysqlQueryMs = 0.0;
    int mysqlConnections = -1;
    std::string mysqlStatus;
    std::int64_t lastProbeMs = 0;
};

struct MonitoringSnapshot
{
    std::int64_t timeMs = 0;
    SystemMetrics system;
    ProcessMetrics app;
    std::vector<ProcessMetrics> processes;
    DbProbeMetrics db;
    double totalServerCpuPercent = 0.0;
    double totalServerMemoryMb = 0.0;
    std::uint32_t totalServerThreads = 0;
    std::uint32_t totalServerHandles = 0;
    bool localServerInstrumented = false;
    std::vector<std::string> missingInstrumentation;
};

struct HealthSample
{
    std::int64_t timeMs = 0;
    double systemCpuPercent = 0.0;
    double systemMemoryUsedMb = 0.0;
    double appCpuPercent = 0.0;
    double appMemoryMb = 0.0;
    std::uint32_t appThreads = 0;
    std::uint32_t appHandles = 0;
    double serverCpuPercent = 0.0;
    double serverMemoryMb = 0.0;
    std::uint32_t serverThreads = 0;
    std::uint32_t serverHandles = 0;
    bool serverInstrumented = false;
    double dbTcpMs = 0.0;
    bool dbReachable = false;
    double dbQueryMs = 0.0;
    int dbConnections = -1;
};

class HealthMonitor
{
public:
    HealthMonitor();
    ~HealthMonitor();

    void Start(const MonitoringConfig& config);
    void Stop();
    void UpdateConfig(const MonitoringConfig& config);
    MonitoringSnapshot GetSnapshot() const;
    std::vector<HealthSample> GetHistory() const;
    void ClearHistory();

private:
    void Run();
    void SampleNow();
    DbProbeMetrics ProbeDatabase(std::int64_t nowMs);
    void PopulateMissing(MonitoringSnapshot& snapshot) const;

    MonitoringConfig m_config;
    std::atomic<bool> m_running{ false };
    std::thread m_thread;
    mutable std::mutex m_snapshotMutex;
    MonitoringSnapshot m_snapshot;
    std::vector<HealthSample> m_history;
    std::mutex m_sampleMutex;
    std::mutex m_configMutex;
    std::unordered_map<std::uint32_t, std::pair<std::uint64_t, std::uint64_t>> m_prevProcTimes;
    std::uint64_t m_prevSystemIdle = 0;
    std::uint64_t m_prevSystemKernel = 0;
    std::uint64_t m_prevSystemUser = 0;
    std::int64_t m_prevSystemSampleMs = 0;
    DbProbeMetrics m_lastDbProbe;
    std::int64_t m_lastDbProbeMs = 0;
    std::uint32_t m_processorCount = 1;
};
}
