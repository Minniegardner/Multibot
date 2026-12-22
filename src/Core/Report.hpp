#pragma once

#include "../Core/Config.hpp"
#include "../Core/Evaluation.hpp"
#include "../Core/Common.hpp"

#include <filesystem>
#include <string>
#include <vector>

namespace mb
{
struct ReportData
{
    std::string testId;
    std::string startTime;
    std::string endTime;
    double durationSeconds = 0.0;
    Settings config;
    std::uint32_t totalBots = 0;
    std::uint32_t peakConnected = 0;
    std::uint32_t peakAuthenticated = 0;
    std::uint32_t peakInWorld = 0;
    MetricsTotals totals;
    MetricsLatencySnapshot latencies;
    std::vector<WorldSnapshot> worlds;
    std::map<std::string, std::uint64_t> errorSummary;
    MemoryTrend memory;
    MonitoringSnapshot baselineMonitoring;
    MonitoringSnapshot latestMonitoring;
    MonitoringSnapshot postCleanupMonitoring;
    std::vector<Finding> bottlenecks;
    std::vector<std::string> stabilityFindings;
    std::vector<std::string> consistencyFindings;
    std::vector<std::string> consistencyObservations;
    std::vector<std::string> missingInstrumentation;
    std::vector<CriterionResult> criteria;
    TestResult result = TestResult::INCONCLUSIVE;
    std::string resultReason;
    bool emergencyStopped = false;
    bool loadTest = false;
    std::vector<std::string> stageResults;
};

class ReportWriter
{
public:
    static nlohmann::json BuildJson(const ReportData& report);
    static std::string BuildCsv(const ReportData& report);
    static bool WriteJson(const ReportData& report, const std::filesystem::path& path);
    static bool WriteCsv(const ReportData& report, const std::filesystem::path& path);
    static bool WriteAll(const ReportData& report, const std::filesystem::path& reportDir, std::string& jsonPath, std::string& csvPath);
};
}
