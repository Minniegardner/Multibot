#pragma once

#include "LatencyHistogram.hpp"
#include "../Core/Common.hpp"

#include <deque>
#include <map>
#include <mutex>

namespace mb
{
struct MetricsTotals
{
    std::uint64_t connectionAttempts = 0;
    std::uint64_t connectionSuccesses = 0;
    std::uint64_t connectionFailures = 0;
    std::uint64_t authAttempts = 0;
    std::uint64_t authSuccesses = 0;
    std::uint64_t authFailures = 0;
    std::uint64_t worldJoinAttempts = 0;
    std::uint64_t worldJoinSuccesses = 0;
    std::uint64_t worldJoinFailures = 0;
    std::uint64_t worldFullResponses = 0;
    std::uint64_t unexpectedDisconnects = 0;
    std::uint64_t disconnectsTotal = 0;
    std::uint64_t reconnectAttempts = 0;
    std::uint64_t reconnectSuccesses = 0;
    std::uint64_t reconnectExhausted = 0;
    std::uint64_t packetsTx = 0;
    std::uint64_t packetsRx = 0;
    std::uint64_t bytesTx = 0;
    std::uint64_t bytesRx = 0;
    std::uint64_t movementSent = 0;
    std::uint64_t movementRefunds = 0;
    std::uint64_t chatSent = 0;
    std::uint64_t chatEchoes = 0;
    std::uint64_t chatFailures = 0;
    std::uint64_t pingSent = 0;
    std::uint64_t pingReplies = 0;
    std::uint64_t pingTimeouts = 0;
};

struct MetricsLatencySnapshot
{
    LatencyStats ping;
    LatencyStats chat;
    LatencyStats movement;
    LatencyStats join;
    LatencyStats auth;
    LatencyStats connect;
    LatencyStats primary;
    std::string primarySource = "NONE";
};

class MetricsCollector
{
public:
    MetricsCollector();

    void Reset();
    MetricsTotals& Totals() { return m_totals; }
    const MetricsTotals& Totals() const { return m_totals; }

    void AddPingLatency(double ms) { m_ping.Add(ms); }
    void AddChatLatency(double ms) { m_chat.Add(ms); }
    void AddMovementLatency(double ms) { m_movement.Add(ms); }
    void AddJoinLatency(double ms) { m_join.Add(ms); }
    void AddAuthLatency(double ms) { m_auth.Add(ms); }
    void AddConnectLatency(double ms) { m_connect.Add(ms); }

    MetricsLatencySnapshot Latencies() const;
    LatencyStats PingStats() const { return m_ping.Compute(); }

    void RecordError(const std::string& summary);
    std::map<std::string, std::uint64_t> ErrorSummary() const;
    std::vector<std::string> RecentErrors() const;

    void UpdateRates(std::int64_t nowMs, std::uint64_t connectionSuccessTotal, std::uint64_t operationTotal);
    double ConnectionsPerSecond() const;
    double OperationsPerSecond() const;

    void NotePeak(std::uint32_t connected, std::uint32_t authenticated, std::uint32_t inWorld);
    std::uint32_t PeakConnected() const { return m_peakConnected; }
    std::uint32_t PeakAuthenticated() const { return m_peakAuthenticated; }
    std::uint32_t PeakInWorld() const { return m_peakInWorld; }

private:
    MetricsTotals m_totals;
    LatencyHistogram m_ping;
    LatencyHistogram m_chat;
    LatencyHistogram m_movement;
    LatencyHistogram m_join;
    LatencyHistogram m_auth;
    LatencyHistogram m_connect;
    std::map<std::string, std::uint64_t> m_errors;
    std::deque<std::string> m_recentErrors;
    std::deque<std::pair<std::int64_t, std::uint64_t>> m_connSamples;
    std::deque<std::pair<std::int64_t, std::uint64_t>> m_opSamples;
    std::uint32_t m_peakConnected = 0;
    std::uint32_t m_peakAuthenticated = 0;
    std::uint32_t m_peakInWorld = 0;
};
}
