#include "MetricsCollector.hpp"

namespace mb
{
namespace
{
double ComputeRate(const std::deque<std::pair<std::int64_t, std::uint64_t>>& samples)
{
    if (samples.size() < 2) return 0.0;
    const auto& first = samples.front();
    const auto& last = samples.back();
    double seconds = static_cast<double>(last.first - first.first) / 1000.0;
    if (seconds <= 0.0) return 0.0;
    if (last.second < first.second) return 0.0;
    return static_cast<double>(last.second - first.second) / seconds;
}
}

MetricsCollector::MetricsCollector()
{
    Reset();
}

void MetricsCollector::Reset()
{
    m_totals = MetricsTotals{};
    m_ping.Reset();
    m_chat.Reset();
    m_movement.Reset();
    m_join.Reset();
    m_auth.Reset();
    m_connect.Reset();
    m_errors.clear();
    m_recentErrors.clear();
    m_connSamples.clear();
    m_opSamples.clear();
    m_peakConnected = 0;
    m_peakAuthenticated = 0;
    m_peakInWorld = 0;
}

MetricsLatencySnapshot MetricsCollector::Latencies() const
{
    MetricsLatencySnapshot s;
    s.ping = m_ping.Compute();
    s.chat = m_chat.Compute();
    s.movement = m_movement.Compute();
    s.join = m_join.Compute();
    s.auth = m_auth.Compute();
    s.connect = m_connect.Compute();
    if (s.ping.count > 0) { s.primary = s.ping; s.primarySource = "PING"; }
    else if (s.chat.count > 0) { s.primary = s.chat; s.primarySource = "CHAT"; }
    else if (s.join.count > 0) { s.primary = s.join; s.primarySource = "JOIN"; }
    else if (s.auth.count > 0) { s.primary = s.auth; s.primarySource = "AUTH"; }
    else if (s.connect.count > 0) { s.primary = s.connect; s.primarySource = "CONNECT"; }
    return s;
}

void MetricsCollector::RecordError(const std::string& summary)
{
    std::string key = SanitizeSingleLine(summary, 180);
    if (key.empty()) key = "Unknown error";
    if (m_errors.size() < 64 || m_errors.count(key))
        m_errors[key]++;
    else
        m_errors["Other"]++;
    m_recentErrors.push_back(key);
    if (m_recentErrors.size() > 40) m_recentErrors.pop_front();
}

std::map<std::string, std::uint64_t> MetricsCollector::ErrorSummary() const
{
    return m_errors;
}

std::vector<std::string> MetricsCollector::RecentErrors() const
{
    return { m_recentErrors.begin(), m_recentErrors.end() };
}

void MetricsCollector::UpdateRates(std::int64_t nowMs, std::uint64_t connectionSuccessTotal, std::uint64_t operationTotal)
{
    auto pushSample = [&](std::deque<std::pair<std::int64_t, std::uint64_t>>& samples, std::uint64_t total)
    {
        samples.emplace_back(nowMs, total);
        while (!samples.empty() && nowMs - samples.front().first > 10000) samples.pop_front();
    };
    pushSample(m_connSamples, connectionSuccessTotal);
    pushSample(m_opSamples, operationTotal);
}

double MetricsCollector::ConnectionsPerSecond() const
{
    return ComputeRate(m_connSamples);
}

double MetricsCollector::OperationsPerSecond() const
{
    return ComputeRate(m_opSamples);
}

void MetricsCollector::NotePeak(std::uint32_t connected, std::uint32_t authenticated, std::uint32_t inWorld)
{
    m_peakConnected = std::max(m_peakConnected, connected);
    m_peakAuthenticated = std::max(m_peakAuthenticated, authenticated);
    m_peakInWorld = std::max(m_peakInWorld, inWorld);
}
}
