#pragma once

#include "../Core/Common.hpp"

#include <map>
#include <set>
#include <vector>

namespace mb
{
class ConsistencyAnalyzer
{
public:
    void Reset();

    void RegisterSession(std::uint32_t botId, std::uint32_t uid, const std::string& displayName);
    void UnregisterSession(std::uint32_t botId);
    void RecordServerMessage(const std::string& message);
    void RecordWorldJoinSuccess(const std::string& world, std::uint32_t ourInWorld);
    void RecordServerWorldPopulation(const std::string& world, int reportedOtherPeople, std::uint32_t ourInWorld);
    void RecordUnexpectedWorldExit(const std::string& world, const std::string& reason);
    void RecordCrossServerIssue(const std::string& detail);
    void RecordLostSession(const std::string& detail);
    void FinalizeCleanup(std::uint32_t activeConnections, bool timedOut);

    std::vector<std::string> Findings() const { return m_findings; }
    std::vector<std::string> Observations() const { return m_observations; }
    bool HasAnomalies() const { return !m_findings.empty(); }

private:
    void AddFinding(const std::string& text);
    void AddObservation(const std::string& text);

    struct SessionInfo
    {
        std::uint32_t uid = 0;
        std::string displayName;
    };
    std::map<std::uint32_t, SessionInfo> m_sessions;
    std::map<std::uint32_t, std::set<std::uint32_t>> m_uidOwners;
    std::map<std::string, std::set<std::uint32_t>> m_nameOwners;
    std::map<std::string, int> m_lastReportedOther;
    std::set<std::string> m_reportedWorldPopulations;
    std::vector<std::string> m_findings;
    std::vector<std::string> m_observations;
};
}
