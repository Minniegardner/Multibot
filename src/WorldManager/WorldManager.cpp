#include "WorldManager.hpp"

#include <cmath>

namespace mb
{
void WorldManager::Configure(const std::vector<WorldSpec>& specs, std::int64_t nowMs)
{
    std::vector<Runtime> next;
    for (const auto& spec : specs)
    {
        Runtime rt;
        rt.spec = spec;
        if (auto* existing = Find(spec.name))
        {
            rt = *existing;
            rt.spec = spec;
            if (rt.fullUntilMs < nowMs) rt.fullUntilMs = 0;
        }
        next.push_back(std::move(rt));
    }
    m_worlds = std::move(next);
}

void WorldManager::ResetStats()
{
    for (auto& w : m_worlds)
    {
        w.inWorld = 0;
        w.joining = 0;
        w.attempts = 0;
        w.successes = 0;
        w.failures = 0;
        w.fullResponses = 0;
        w.observedCapacity = 0;
        w.fullUntilMs = 0;
        w.latencyTotalMs = 0.0;
        w.latencySamples = 0;
        w.lastError.clear();
    }
}

std::vector<std::string> WorldManager::Names() const
{
    std::vector<std::string> out;
    out.reserve(m_worlds.size());
    for (const auto& w : m_worlds) out.push_back(w.spec.name);
    return out;
}

WorldManager::Runtime* WorldManager::Find(const std::string& name)
{
    std::string upper = name;
    std::transform(upper.begin(), upper.end(), upper.begin(), [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
    for (auto& w : m_worlds)
    {
        if (w.spec.name == upper) return &w;
    }
    return nullptr;
}

const WorldManager::Runtime* WorldManager::Find(const std::string& name) const
{
    std::string upper = name;
    std::transform(upper.begin(), upper.end(), upper.begin(), [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
    for (const auto& w : m_worlds)
    {
        if (w.spec.name == upper) return &w;
    }
    return nullptr;
}

bool WorldManager::HasWorld(const std::string& name) const
{
    return Find(name) != nullptr;
}

bool WorldManager::IsDesignatedWorld(const std::string& name) const
{
    return Find(name) != nullptr;
}

bool WorldManager::IsWorldFull(const std::string& name, std::int64_t nowMs) const
{
    const auto* w = Find(name);
    if (!w) return true;
    if (w->fullUntilMs > nowMs) return true;
    if (w->observedCapacity > 0 && w->inWorld >= w->observedCapacity) return true;
    return false;
}

std::optional<std::string> WorldManager::SelectWorld(std::int64_t nowMs, const std::map<std::string, double>& assignedLoad, const std::string& exclude) const
{
    const Runtime* best = nullptr;
    double bestScore = 0.0;
    for (const auto& w : m_worlds)
    {
        if (w.spec.name == exclude) continue;
        if (w.spec.weight <= 0.0) continue;
        if (IsWorldFull(w.spec.name, nowMs)) continue;
        double load = static_cast<double>(w.inWorld) + static_cast<double>(w.joining);
        auto it = assignedLoad.find(w.spec.name);
        if (it != assignedLoad.end()) load += it->second;
        double score = (load + 1.0) / std::max(0.01, w.spec.weight);
        if (!best || score < bestScore)
        {
            best = &w;
            bestScore = score;
        }
    }
    if (!best) return std::nullopt;
    return best->spec.name;
}

void WorldManager::OnJoinAttempt(const std::string& world)
{
    if (auto* w = Find(world))
    {
        w->attempts++;
        w->joining++;
    }
}

void WorldManager::OnJoinSuccess(const std::string& world, double latencyMs)
{
    if (auto* w = Find(world))
    {
        if (w->joining > 0) w->joining--;
        w->inWorld++;
        w->successes++;
        if (latencyMs >= 0.0)
        {
            w->latencyTotalMs += latencyMs;
            w->latencySamples++;
        }
    }
}

void WorldManager::OnAutoEnterWorld(const std::string& world)
{
    if (auto* w = Find(world))
    {
        w->inWorld++;
        w->attempts++;
        w->successes++;
    }
}

void WorldManager::OnJoinFailure(const std::string& world, const std::string& reason, bool isFull, std::uint32_t capacity, std::int64_t nowMs)
{
    if (auto* w = Find(world))
    {
        if (w->joining > 0) w->joining--;
        w->failures++;
        w->lastError = SanitizeSingleLine(reason, 200);
        if (isFull)
        {
            w->fullResponses++;
            if (capacity > 0) w->observedCapacity = capacity;
            w->fullUntilMs = nowMs + w->spec.full_cooldown_ms;
        }
    }
}

void WorldManager::OnJoinCancelled(const std::string& world)
{
    if (auto* w = Find(world))
    {
        if (w->joining > 0) w->joining--;
    }
}

void WorldManager::MarkWorldFull(const std::string& world, std::uint32_t capacity, std::int64_t nowMs)
{
    if (auto* w = Find(world))
    {
        w->fullResponses++;
        if (capacity > 0) w->observedCapacity = capacity;
        w->fullUntilMs = nowMs + w->spec.full_cooldown_ms;
    }
}

std::uint32_t WorldManager::InWorldCount(const std::string& world) const
{
    const auto* w = Find(world);
    return w ? w->inWorld : 0;
}

void WorldManager::ResetMembership()
{
    for (auto& w : m_worlds)
    {
        w.inWorld = 0;
        w.joining = 0;
    }
}

void WorldManager::OnLeaveWorld(const std::string& world)
{
    if (auto* w = Find(world))
    {
        if (w->inWorld > 0) w->inWorld--;
    }
}

std::vector<WorldSnapshot> WorldManager::Snapshot(int totalBots, std::int64_t nowMs) const
{
    double weightSum = 0.0;
    for (const auto& w : m_worlds) weightSum += std::max(0.0, w.spec.weight);
    std::vector<WorldSnapshot> out;
    out.reserve(m_worlds.size());
    for (const auto& w : m_worlds)
    {
        WorldSnapshot s;
        s.name = w.spec.name;
        s.weight = w.spec.weight;
        s.target = weightSum > 0.0 ? static_cast<std::uint32_t>(std::llround(static_cast<double>(totalBots) * std::max(0.0, w.spec.weight) / weightSum)) : 0;
        s.inWorld = w.inWorld;
        s.joining = w.joining;
        s.attempts = w.attempts;
        s.successes = w.successes;
        s.failures = w.failures;
        s.fullResponses = w.fullResponses;
        s.observedCapacity = w.observedCapacity;
        s.full = IsWorldFull(w.spec.name, nowMs);
        s.fullUntilMs = w.fullUntilMs;
        s.averageJoinLatencyMs = w.latencySamples > 0 ? w.latencyTotalMs / static_cast<double>(w.latencySamples) : 0.0;
        s.lastError = w.lastError;
        out.push_back(std::move(s));
    }
    return out;
}

std::string WorldManager::SummaryLine() const
{
    std::ostringstream ss;
    for (std::size_t i = 0; i < m_worlds.size(); ++i)
    {
        if (i) ss << " ";
        ss << m_worlds[i].spec.name << "=" << m_worlds[i].inWorld;
    }
    return ss.str();
}
}
