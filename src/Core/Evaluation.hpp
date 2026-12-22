#pragma once

#include "../Core/Config.hpp"
#include "../Core/Common.hpp"
#include "../Metrics/MetricsCollector.hpp"
#include "../Monitoring/HealthMonitor.hpp"
#include "../WorldManager/WorldManager.hpp"

namespace mb
{
enum class TestResult
{
    PASS,
    WARNING,
    FAIL,
    INCONCLUSIVE
};

struct Finding
{
    std::string severity;
    std::string subsystem;
    std::string title;
    std::string fact;
    std::string hypothesis;
};

struct CriterionResult
{
    std::string name;
    std::string expected;
    std::string actual;
    bool passed = true;
    bool evaluated = true;
    bool hard = true;
    std::string note;
};

struct MemoryTrend
{
    bool available = false;
    double baselineMb = 0.0;
    double peakMb = 0.0;
    double postCleanupMb = 0.0;
    double growthDuringTestMb = 0.0;
    double growthAfterCleanupMb = 0.0;
    double slopeMbPerMinute = 0.0;
    double baselineHandles = 0.0;
    double postCleanupHandles = 0.0;
    double baselineThreads = 0.0;
    double postCleanupThreads = 0.0;
    bool serverInstrumented = false;
};

struct EvaluationInput
{
    MetricsTotals totals;
    MetricsLatencySnapshot latencies;
    double durationSeconds = 0.0;
    std::uint32_t totalConfigured = 0;
    std::uint32_t peakConnected = 0;
    std::uint32_t peakAuthenticated = 0;
    std::uint32_t peakInWorld = 0;
    bool emergencyStopped = false;
    bool worldJoinRequired = false;
    bool serverMetricsRequired = false;
    std::vector<WorldSnapshot> worlds;
    std::map<std::string, std::uint64_t> errorSummary;
    std::vector<std::string> consistencyFindings;
    std::vector<Finding> additionalFindings;
    MonitoringSnapshot baselineMonitoring;
    MonitoringSnapshot latestMonitoring;
    MonitoringSnapshot postCleanupMonitoring;
    std::vector<HealthSample> healthHistory;
    std::int64_t testStartMs = 0;
    std::int64_t testEndMs = 0;
    AcceptanceConfig acceptance;
    int maxCommandQueueDepth = 0;
    int maxJoinQueueDepth = 0;
    int commandQueueCapacity = 1024;
    int joinQueueCapacity = 4096;
    double eventLoopMaxGapMs = 0.0;
};

std::string TestResultName(TestResult result);
MemoryTrend ComputeMemoryTrend(const EvaluationInput& input);
std::vector<CriterionResult> EvaluateCriteria(const EvaluationInput& input);
TestResult ComputeOverallResult(const EvaluationInput& input, const std::vector<CriterionResult>& criteria, std::string& reason);
std::vector<Finding> AnalyzeBottlenecks(const EvaluationInput& input, const MemoryTrend& memory);
std::vector<std::string> BuildStabilityFindings(const EvaluationInput& input, const MemoryTrend& memory);
std::vector<std::string> EvaluateAcceptanceForStage(const EvaluationInput& input, std::string& reason);
}
