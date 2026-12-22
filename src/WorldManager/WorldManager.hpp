#pragma once

#include "../Core/Common.hpp"
#include "../Core/Config.hpp"

#include <optional>
#include <string>
#include <vector>

namespace mb
{
struct WorldSnapshot
{
    std::string name;
    double weight = 0.0;
    std::uint32_t target = 0;
    std::uint32_t inWorld = 0;
    std::uint32_t joining = 0;
    std::uint64_t attempts = 0;
    std::uint64_t successes = 0;
    std::uint64_t failures = 0;
    std::uint64_t fullResponses = 0;
    std::uint32_t observedCapacity = 0;
    bool full = false;
    std::int64_t fullUntilMs = 0;
    double averageJoinLatencyMs = 0.0;
    std::string lastError;
};

class WorldManager
{
public:
    void Configure(const std::vector<WorldSpec>& specs, std::int64_t nowMs);
    void ResetStats();

    std::vector<std::string> Names() const;
    bool HasWorld(const std::string& name) const;
    std::optional<std::string> SelectWorld(std::int64_t nowMs, const std::map<std::string, double>& assignedLoad, const std::string& exclude = std::string()) const;
    bool IsDesignatedWorld(const std::string& name) const;
    bool IsWorldFull(const std::string& name, std::int64_t nowMs) const;

    void OnJoinAttempt(const std::string& world);
    void OnJoinSuccess(const std::string& world, double latencyMs);
    void OnAutoEnterWorld(const std::string& world);
    void OnJoinFailure(const std::string& world, const std::string& reason, bool isFull, std::uint32_t capacity, std::int64_t nowMs);
    void OnJoinCancelled(const std::string& world);
    void OnLeaveWorld(const std::string& world);
    void MarkWorldFull(const std::string& world, std::uint32_t capacity, std::int64_t nowMs);
    std::uint32_t InWorldCount(const std::string& world) const;
    void ResetMembership();

    std::vector<WorldSnapshot> Snapshot(int totalBots, std::int64_t nowMs) const;
    std::string SummaryLine() const;

private:
    struct Runtime
    {
        WorldSpec spec;
        std::uint32_t inWorld = 0;
        std::uint32_t joining = 0;
        std::uint64_t attempts = 0;
        std::uint64_t successes = 0;
        std::uint64_t failures = 0;
        std::uint64_t fullResponses = 0;
        std::uint32_t observedCapacity = 0;
        std::int64_t fullUntilMs = 0;
        double latencyTotalMs = 0.0;
        std::uint64_t latencySamples = 0;
        std::string lastError;
    };

    Runtime* Find(const std::string& name);
    const Runtime* Find(const std::string& name) const;

    std::vector<Runtime> m_worlds;
};
}
