#include "LoadTestManager.hpp"

namespace mb
{
void LoadTestManager::Configure(const LoadTestConfig& config)
{
    m_config = config;
    m_config.stages.erase(std::remove_if(m_config.stages.begin(), m_config.stages.end(), [](int v) { return v < 1 || v > 10000; }), m_config.stages.end());
    std::sort(m_config.stages.begin(), m_config.stages.end());
    m_config.stages.erase(std::unique(m_config.stages.begin(), m_config.stages.end()), m_config.stages.end());
}

void LoadTestManager::Reset()
{
    m_stages.clear();
    m_results.clear();
    m_currentIndex = -1;
    m_stageStartMs = 0;
    m_running = false;
    m_complete = false;
}

bool LoadTestManager::Start(int maxLoad, int stageDurationSeconds, double rampUpPerSecond)
{
    maxLoad = std::clamp(maxLoad, 1, 10000);
    m_stageDurationSeconds = std::clamp(stageDurationSeconds, 2, 3600);
    m_rampUpPerSecond = std::clamp(rampUpPerSecond, 0.1, 10000.0);
    m_stages.clear();
    if (m_config.stages.empty()) m_stages = { 10, 50, 100, 250, 500, 1000, 2500, 5000, 10000 };
    else m_stages = m_config.stages;
    std::vector<int> effective;
    for (int s : m_stages)
    {
        if (s <= maxLoad) effective.push_back(s);
    }
    if (effective.empty() || effective.back() < maxLoad) effective.push_back(maxLoad);
    std::sort(effective.begin(), effective.end());
    effective.erase(std::unique(effective.begin(), effective.end()), effective.end());
    if (effective.empty()) effective.push_back(maxLoad);
    m_stages = std::move(effective);
    m_results.clear();
    for (int s : m_stages)
    {
        LoadStageSnapshot st;
        st.bots = s;
        st.status = "Pending";
        m_results.push_back(st);
    }
    m_currentIndex = 0;
    m_results[0].status = "Running";
    m_stageStartMs = NowMs();
    m_running = true;
    m_complete = false;
    return true;
}

void LoadTestManager::Stop()
{
    m_running = false;
}

void LoadTestManager::CompleteStage(TestResult result, const std::string& detail, std::uint32_t peakConnected, double durationSeconds)
{
    if (m_currentIndex < 0 || m_currentIndex >= static_cast<int>(m_results.size())) return;
    auto& st = m_results[static_cast<std::size_t>(m_currentIndex)];
    st.result = result;
    st.detail = detail;
    st.peakConnected = peakConnected;
    st.durationSeconds = durationSeconds;
    switch (result)
    {
    case TestResult::PASS: st.status = "Passed"; break;
    case TestResult::WARNING: st.status = "Warning"; break;
    case TestResult::FAIL: st.status = "Failed"; break;
    case TestResult::INCONCLUSIVE: st.status = "Inconclusive"; break;
    }
    if (result != TestResult::PASS)
    {
        m_running = false;
        m_complete = true;
    }
}

bool LoadTestManager::Advance()
{
    if (!m_running) return false;
    if (m_currentIndex + 1 >= static_cast<int>(m_results.size()))
    {
        m_running = false;
        m_complete = true;
        return false;
    }
    ++m_currentIndex;
    m_results[static_cast<std::size_t>(m_currentIndex)].status = "Running";
    m_stageStartMs = NowMs();
    return true;
}

bool LoadTestManager::StageDue(std::int64_t nowMs) const
{
    if (!m_running || m_currentIndex < 0) return false;
    return nowMs - m_stageStartMs >= static_cast<std::int64_t>(m_stageDurationSeconds) * 1000;
}

int LoadTestManager::CurrentTarget() const
{
    if (m_currentIndex < 0 || m_currentIndex >= static_cast<int>(m_stages.size())) return 0;
    return m_stages[static_cast<std::size_t>(m_currentIndex)];
}

int LoadTestManager::ElapsedMs(std::int64_t nowMs) const
{
    if (!m_running && m_currentIndex < 0) return 0;
    return static_cast<int>(std::max<std::int64_t>(0, nowMs - m_stageStartMs));
}

std::vector<std::string> LoadTestManager::SummaryLines() const
{
    std::vector<std::string> out;
    for (const auto& st : m_results)
    {
        std::ostringstream ss;
        ss << "Stage " << st.bots << " bots: " << st.status;
        if (!st.detail.empty()) ss << " - " << st.detail;
        out.push_back(ss.str());
    }
    return out;
}
}
