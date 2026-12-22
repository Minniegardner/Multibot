#pragma once

#include "../Core/Common.hpp"
#include "../Core/Config.hpp"
#include "../Core/Evaluation.hpp"

#include <string>
#include <vector>

namespace mb
{
struct LoadStageSnapshot
{
    int bots = 0;
    std::string status = "Pending";
    std::string detail;
    TestResult result = TestResult::INCONCLUSIVE;
    std::uint32_t peakConnected = 0;
    double durationSeconds = 0.0;
};

class LoadTestManager
{
public:
    void Configure(const LoadTestConfig& config);
    void Reset();
    bool Start(int maxLoad, int stageDurationSeconds, double rampUpPerSecond);
    void Stop();
    void CompleteStage(TestResult result, const std::string& detail, std::uint32_t peakConnected, double durationSeconds);
    bool Advance();
    bool IsRunning() const { return m_running; }
    bool IsComplete() const { return m_complete; }
    bool StageDue(std::int64_t nowMs) const;
    int CurrentStageIndex() const { return m_currentIndex; }
    int CurrentTarget() const;
    int StageDurationSeconds() const { return m_stageDurationSeconds; }
    double RampUpPerSecond() const { return m_rampUpPerSecond; }
    int ElapsedMs(std::int64_t nowMs) const;
    double StageDurationMs() const { return static_cast<double>(m_stageDurationSeconds) * 1000.0; }
    const std::vector<LoadStageSnapshot>& Results() const { return m_results; }
    std::vector<std::string> SummaryLines() const;

private:
    LoadTestConfig m_config;
    std::vector<int> m_stages;
    std::vector<LoadStageSnapshot> m_results;
    int m_currentIndex = -1;
    int m_stageDurationSeconds = 20;
    double m_rampUpPerSecond = 5.0;
    std::int64_t m_stageStartMs = 0;
    bool m_running = false;
    bool m_complete = false;
};
}
