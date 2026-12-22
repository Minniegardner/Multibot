#include "ConsistencyAnalyzer.hpp"
#include "../Protocol/PacketCodec.hpp"

namespace mb
{
void ConsistencyAnalyzer::Reset()
{
    m_sessions.clear();
    m_uidOwners.clear();
    m_nameOwners.clear();
    m_lastReportedOther.clear();
    m_reportedWorldPopulations.clear();
    m_findings.clear();
    m_observations.clear();
}

void ConsistencyAnalyzer::AddFinding(const std::string& text)
{
    if (text.empty()) return;
    if (m_findings.size() >= 64 && std::find(m_findings.begin(), m_findings.end(), text) == m_findings.end()) return;
    if (std::find(m_findings.begin(), m_findings.end(), text) == m_findings.end())
        m_findings.push_back(text);
}

void ConsistencyAnalyzer::AddObservation(const std::string& text)
{
    if (text.empty()) return;
    if (m_observations.size() >= 64) return;
    if (std::find(m_observations.begin(), m_observations.end(), text) == m_observations.end())
        m_observations.push_back(text);
}

void ConsistencyAnalyzer::RegisterSession(std::uint32_t botId, std::uint32_t uid, const std::string& displayName)
{
    UnregisterSession(botId);
    SessionInfo info;
    info.uid = uid;
    info.displayName = displayName;
    m_sessions[botId] = info;
    if (uid != 0)
    {
        auto& owners = m_uidOwners[uid];
        owners.insert(botId);
        if (owners.size() > 1)
            AddFinding("Duplicate active UID " + std::to_string(uid) + " across bot sessions (" + std::to_string(owners.size()) + " sessions)");
    }
    if (!displayName.empty())
    {
        std::string lower = ToLower(displayName);
        auto& owners = m_nameOwners[lower];
        owners.insert(botId);
        if (owners.size() > 1)
            AddFinding("Duplicate active display name '" + displayName + "' across bot sessions");
    }
}

void ConsistencyAnalyzer::UnregisterSession(std::uint32_t botId)
{
    auto it = m_sessions.find(botId);
    if (it == m_sessions.end()) return;
    if (it->second.uid != 0)
    {
        auto ownerIt = m_uidOwners.find(it->second.uid);
        if (ownerIt != m_uidOwners.end())
        {
            ownerIt->second.erase(botId);
            if (ownerIt->second.empty()) m_uidOwners.erase(ownerIt);
        }
    }
    if (!it->second.displayName.empty())
    {
        auto ownerIt = m_nameOwners.find(ToLower(it->second.displayName));
        if (ownerIt != m_nameOwners.end())
        {
            ownerIt->second.erase(botId);
            if (ownerIt->second.empty()) m_nameOwners.erase(ownerIt);
        }
    }
    m_sessions.erase(it);
}

void ConsistencyAnalyzer::RecordServerMessage(const std::string& message)
{
    std::string stripped = NormalizeStrippedText(message);
    std::string lower = ToLower(stripped);
    if (lower.find("already on") != std::string::npos)
        AddFinding("Server reported duplicate login kick ('ALREADY ON?!'): " + SanitizeSingleLine(stripped, 160));
    if (lower.find("session rejected") != std::string::npos || lower.find("not belong to this server") != std::string::npos)
        AddFinding("Stale or rejected session observed: " + SanitizeSingleLine(stripped, 160));
    if (lower.find("lost between servers") != std::string::npos || lower.find("sub-server") != std::string::npos)
        RecordCrossServerIssue(SanitizeSingleLine(stripped, 160));
    if (lower.find("inventory did not load") != std::string::npos)
        AddFinding("Lost player state indicated by server: " + SanitizeSingleLine(stripped, 160));
    if (lower.find("already has") != std::string::npos && lower.find("people in it") != std::string::npos)
        AddObservation("World capacity response: " + SanitizeSingleLine(stripped, 160));
}

void ConsistencyAnalyzer::RecordWorldJoinSuccess(const std::string& world, std::uint32_t ourInWorld)
{
    auto it = m_lastReportedOther.find(world);
    if (it == m_lastReportedOther.end()) return;
    int reportedTotal = it->second + 1;
    if (reportedTotal != static_cast<int>(ourInWorld) && it->second != static_cast<int>(ourInWorld))
    {
        std::string key = world + ":" + std::to_string(reportedTotal) + ":" + std::to_string(ourInWorld);
        if (m_reportedWorldPopulations.insert(key).second)
            AddObservation("Population observation for " + world + ": server reported " + std::to_string(reportedTotal) +
                " total player(s), MultiBot tracks " + std::to_string(ourInWorld) +
                " in-world bot(s) (may include external players or a stale count)");
    }
}

void ConsistencyAnalyzer::RecordServerWorldPopulation(const std::string& world, int reportedOtherPeople, std::uint32_t ourInWorld)
{
    m_lastReportedOther[world] = reportedOtherPeople;
    if (ourInWorld > 0) RecordWorldJoinSuccess(world, ourInWorld);
}

void ConsistencyAnalyzer::RecordUnexpectedWorldExit(const std::string& world, const std::string& reason)
{
    AddFinding("Unexpected world exit/rollback for " + world + ": " + SanitizeSingleLine(reason, 140));
}

void ConsistencyAnalyzer::RecordCrossServerIssue(const std::string& detail)
{
    AddFinding("Cross-subserver synchronization/transfer issue: " + detail);
}

void ConsistencyAnalyzer::RecordLostSession(const std::string& detail)
{
    AddFinding("Possible lost/stale session: " + detail);
}

void ConsistencyAnalyzer::FinalizeCleanup(std::uint32_t activeConnections, bool timedOut)
{
    if (activeConnections > 0)
        AddFinding("Disconnect cleanup incomplete: " + std::to_string(activeConnections) +
            " connection(s) still active after cleanup window" + (timedOut ? " (timeout exceeded)" : ""));
}
}
