#include "Evaluation.hpp"

#include <cstring>

namespace mb
{
namespace
{
std::uint64_t SumErrorsContaining(const std::map<std::string, std::uint64_t>& errors, const std::vector<std::string>& needles, std::vector<std::string>* matched = nullptr)
{
    std::uint64_t total = 0;
    for (const auto& [key, count] : errors)
    {
        std::string lower = ToLower(key);
        for (const auto& needle : needles)
        {
            if (lower.find(ToLower(needle)) != std::string::npos)
            {
                total += count;
                if (matched) matched->push_back(key);
                break;
            }
        }
    }
    return total;
}

double FirstLastDelta(const std::vector<HealthSample>& history, std::int64_t startMs, std::int64_t endMs, bool server, double& slopePerMinute)
{
    std::vector<std::pair<double, double>> points;
    for (const auto& s : history)
    {
        if (s.timeMs < startMs || s.timeMs > endMs) continue;
        double value = server ? s.serverMemoryMb : s.appMemoryMb;
        if (server && !s.serverInstrumented) continue;
        points.emplace_back(static_cast<double>(s.timeMs - startMs) / 60000.0, value);
    }
    if (points.size() < 2)
    {
        slopePerMinute = 0.0;
        return points.empty() ? 0.0 : 0.0;
    }
    double first = points.front().second;
    double last = points.back().second;
    double meanX = 0.0, meanY = 0.0;
    for (const auto& p : points) { meanX += p.first; meanY += p.second; }
    meanX /= static_cast<double>(points.size());
    meanY /= static_cast<double>(points.size());
    double num = 0.0, den = 0.0;
    for (const auto& p : points)
    {
        num += (p.first - meanX) * (p.second - meanY);
        den += (p.first - meanX) * (p.first - meanX);
    }
    slopePerMinute = den > 1e-9 ? num / den : 0.0;
    return last - first;
}

std::string SeverityFor(std::uint64_t count)
{
    return count >= 10 ? "CRITICAL" : "WARNING";
}
}

std::string TestResultName(TestResult result)
{
    switch (result)
    {
    case TestResult::PASS: return "PASS";
    case TestResult::WARNING: return "WARNING";
    case TestResult::FAIL: return "FAIL";
    case TestResult::INCONCLUSIVE: return "INCONCLUSIVE";
    }
    return "INCONCLUSIVE";
}

MemoryTrend ComputeMemoryTrend(const EvaluationInput& input)
{
    MemoryTrend trend;
    trend.baselineMb = input.baselineMonitoring.app.workingSetMb;
    trend.serverInstrumented = input.baselineMonitoring.localServerInstrumented || input.postCleanupMonitoring.localServerInstrumented || input.latestMonitoring.localServerInstrumented;
    trend.postCleanupMb = input.postCleanupMonitoring.app.workingSetMb > 0.0 ? input.postCleanupMonitoring.app.workingSetMb : input.latestMonitoring.app.workingSetMb;
    trend.baselineHandles = input.baselineMonitoring.app.handles;
    trend.postCleanupHandles = input.postCleanupMonitoring.app.handles > 0 ? input.postCleanupMonitoring.app.handles : input.latestMonitoring.app.handles;
    trend.baselineThreads = input.baselineMonitoring.app.threads;
    trend.postCleanupThreads = input.postCleanupMonitoring.app.threads > 0 ? input.postCleanupMonitoring.app.threads : input.latestMonitoring.app.threads;
    trend.peakMb = std::max({ input.baselineMonitoring.app.workingSetMb, input.latestMonitoring.app.workingSetMb, input.postCleanupMonitoring.app.workingSetMb });
    double appSlope = 0.0;
    trend.growthDuringTestMb = FirstLastDelta(input.healthHistory, input.testStartMs, input.testEndMs, false, appSlope);
    trend.slopeMbPerMinute = appSlope;
    trend.growthAfterCleanupMb = trend.postCleanupMb - trend.baselineMb;
    if (trend.serverInstrumented)
    {
        double serverSlope = 0.0;
        double serverGrowth = FirstLastDelta(input.healthHistory, input.testStartMs, input.testEndMs, true, serverSlope);
        if (std::abs(serverGrowth) > std::abs(trend.growthDuringTestMb))
        {
            trend.growthDuringTestMb = serverGrowth;
            trend.slopeMbPerMinute = serverSlope;
        }
        trend.baselineMb = input.baselineMonitoring.totalServerMemoryMb > 0.0 ? input.baselineMonitoring.totalServerMemoryMb : input.latestMonitoring.totalServerMemoryMb;
        trend.postCleanupMb = input.postCleanupMonitoring.totalServerMemoryMb > 0.0 ? input.postCleanupMonitoring.totalServerMemoryMb : input.latestMonitoring.totalServerMemoryMb;
        trend.peakMb = std::max({ input.baselineMonitoring.totalServerMemoryMb, input.latestMonitoring.totalServerMemoryMb, input.postCleanupMonitoring.totalServerMemoryMb, trend.baselineMb + std::max(0.0, serverGrowth) });
        trend.growthAfterCleanupMb = trend.postCleanupMb - trend.baselineMb;
        trend.baselineHandles = input.baselineMonitoring.totalServerHandles;
        trend.postCleanupHandles = input.postCleanupMonitoring.totalServerHandles > 0 ? input.postCleanupMonitoring.totalServerHandles : input.latestMonitoring.totalServerHandles;
        trend.baselineThreads = input.baselineMonitoring.totalServerThreads;
        trend.postCleanupThreads = input.postCleanupMonitoring.totalServerThreads > 0 ? input.postCleanupMonitoring.totalServerThreads : input.latestMonitoring.totalServerThreads;
    }
    trend.available = input.baselineMonitoring.timeMs > 0 || input.latestMonitoring.timeMs > 0;
    return trend;
}

std::vector<CriterionResult> EvaluateCriteria(const EvaluationInput& input)
{
    std::vector<CriterionResult> out;
    const auto& a = input.acceptance;
    const auto& t = input.totals;

    auto add = [&](const std::string& name, const std::string& expected, const std::string& actual, bool passed, bool evaluated, bool hard, const std::string& note = "")
    {
        CriterionResult r;
        r.name = name;
        r.expected = expected;
        r.actual = actual;
        r.passed = passed;
        r.evaluated = evaluated;
        r.hard = hard;
        r.note = note;
        out.push_back(std::move(r));
    };

    if (t.connectionAttempts > 0)
    {
        double rate = static_cast<double>(t.connectionSuccesses) / static_cast<double>(t.connectionAttempts);
        add("connection_success_rate", ">= " + FormatPercent(a.min_connection_success_rate), FormatPercent(rate) + " (" + std::to_string(t.connectionSuccesses) + "/" + std::to_string(t.connectionAttempts) + ")",
            rate >= a.min_connection_success_rate, true, true);
    }
    else
    {
        add("connection_success_rate", ">= " + FormatPercent(a.min_connection_success_rate), "no connection attempts", false, false, true);
    }

    if (t.authAttempts > 0)
    {
        double rate = static_cast<double>(t.authSuccesses) / static_cast<double>(t.authAttempts);
        add("auth_success_rate", ">= " + FormatPercent(a.min_auth_success_rate), FormatPercent(rate) + " (" + std::to_string(t.authSuccesses) + "/" + std::to_string(t.authAttempts) + ")",
            rate >= a.min_auth_success_rate, true, true);
    }
    else
    {
        add("auth_success_rate", ">= " + FormatPercent(a.min_auth_success_rate), "no authentication attempts", false, input.worldJoinRequired, true);
    }

    if (t.worldJoinAttempts > 0)
    {
        double rate = static_cast<double>(t.worldJoinSuccesses) / static_cast<double>(t.worldJoinAttempts);
        add("world_join_success_rate", ">= " + FormatPercent(a.min_world_join_success_rate), FormatPercent(rate) + " (" + std::to_string(t.worldJoinSuccesses) + "/" + std::to_string(t.worldJoinAttempts) + ")",
            rate >= a.min_world_join_success_rate, true, true);
    }
    else
    {
        add("world_join_success_rate", ">= " + FormatPercent(a.min_world_join_success_rate), "no world join attempts", !input.worldJoinRequired, input.worldJoinRequired, true);
    }

    if (t.authSuccesses > 0)
    {
        double rate = static_cast<double>(t.unexpectedDisconnects) / static_cast<double>(t.authSuccesses);
        add("unexpected_disconnect_rate", "<= " + FormatPercent(a.max_unexpected_disconnect_rate), FormatPercent(rate) + " (" + std::to_string(t.unexpectedDisconnects) + "/" + std::to_string(t.authSuccesses) + ")",
            rate <= a.max_unexpected_disconnect_rate, true, true);
    }
    else
    {
        add("unexpected_disconnect_rate", "<= " + FormatPercent(a.max_unexpected_disconnect_rate), "no authenticated sessions", false, false, true);
    }

    if (input.latencies.primary.count > 0)
    {
        add("p99_latency_ms", "<= " + FormatMs(a.max_p99_latency_ms), FormatMs(input.latencies.primary.p99) + " (" + input.latencies.primarySource + ", n=" + std::to_string(input.latencies.primary.count) + ")",
            input.latencies.primary.p99 <= a.max_p99_latency_ms, true, true);
    }
    else
    {
        add("p99_latency_ms", "<= " + FormatMs(a.max_p99_latency_ms), "no latency samples", true, false, true, "Not evaluated: no in-world ping/chat latency samples.");
    }

    MemoryTrend memory = ComputeMemoryTrend(input);
    if (memory.serverInstrumented && memory.baselineMb > 0.0 && memory.postCleanupMb > 0.0)
    {
        bool grew = memory.growthAfterCleanupMb > a.max_memory_growth_mb || memory.growthDuringTestMb > a.max_memory_growth_mb;
        add("memory_growth_mb", "<= " + FormatMb(a.max_memory_growth_mb),
            "during=" + FormatMb(memory.growthDuringTestMb) + ", after_cleanup=" + FormatMb(memory.growthAfterCleanupMb),
            !grew, true, false, a.warning_on_memory_growth ? "Soft criterion (warning)" : "Hard memory-growth criterion");
    }
    else
    {
        add("memory_growth_mb", "<= configured threshold", "local server process telemetry unavailable", true, false, false, "Not evaluated: no local server process instrumentation.");
    }

    add("emergency_stop", "not triggered", input.emergencyStopped ? "EMERGENCY STOP used" : "not triggered", !input.emergencyStopped, true, true);
    return out;
}

TestResult ComputeOverallResult(const EvaluationInput& input, const std::vector<CriterionResult>& criteria, std::string& reason)
{
    bool hardFail = false;
    bool softFail = false;
    bool anyEvaluated = false;
    std::string firstFail;
    std::string firstSoft;
    for (const auto& c : criteria)
    {
        if (!c.evaluated) continue;
        anyEvaluated = true;
        if (!c.passed)
        {
            if (c.hard)
            {
                hardFail = true;
                if (firstFail.empty()) firstFail = c.name + " expected " + c.expected + ", actual " + c.actual;
            }
            else
            {
                softFail = true;
                if (firstSoft.empty()) firstSoft = c.name + " expected " + c.expected + ", actual " + c.actual;
            }
        }
    }
    if (input.totals.connectionAttempts == 0)
    {
        reason = "No connection attempts were recorded.";
        return TestResult::INCONCLUSIVE;
    }
    if (hardFail)
    {
        reason = "Hard acceptance criterion failed: " + firstFail +
            (input.emergencyStopped ? " (emergency stop was triggered)" : "");
        return TestResult::FAIL;
    }
    if (input.durationSeconds < input.acceptance.min_test_duration_seconds)
    {
        reason = "Test duration " + FormatDuration(input.durationSeconds) + " is below the configured minimum " +
            FormatDuration(input.acceptance.min_test_duration_seconds) + "; data is insufficient for PASS.";
        return TestResult::INCONCLUSIVE;
    }
    if (!anyEvaluated)
    {
        reason = "No acceptance criteria were evaluable from the collected data.";
        return TestResult::INCONCLUSIVE;
    }
    if (softFail)
    {
        reason = "Soft criterion raised a warning: " + firstSoft;
        return TestResult::WARNING;
    }
    if (!input.consistencyFindings.empty())
    {
        reason = "Hard criteria passed, but data-consistency findings require review.";
        return TestResult::WARNING;
    }
    reason = "All configured hard acceptance criteria passed and no consistency anomalies were observed.";
    return TestResult::PASS;
}

std::vector<Finding> AnalyzeBottlenecks(const EvaluationInput& input, const MemoryTrend& memory)
{
    std::vector<Finding> findings;
    const auto& t = input.totals;
    auto add = [&](const std::string& severity, const std::string& subsystem, const std::string& title, const std::string& fact, const std::string& hypothesis)
    {
        findings.push_back(Finding{severity, subsystem, title, fact, hypothesis});
    };

    std::uint64_t protection = SumErrorsContaining(input.errorSummary, { "server protection", "proxy or gtbot", "maximum capacity", "server is full", "connections per ip" });
    std::uint64_t rateLimited = SumErrorsContaining(input.errorSummary, { "too many people logging in", "too many", "rate" });
    if (protection > 0)
    {
        add("CRITICAL", "Connection admission", "Server rejected connections at admission layer",
            std::to_string(protection) + " recorded rejection(s), e.g. per-IP/device/connection protection or capacity messages from the server.",
            "Server-side per-IP connection or admission limits are the likely bottleneck. This is a hypothesis based on rejection text, not an internal server counter.");
    }
    if (rateLimited > 0)
    {
        add("WARNING", "Authentication rate limiter", "Master login rate throttling observed",
            std::to_string(rateLimited) + " login attempt(s) were rejected with throttling language.",
            "Master LoginLimiter max_logins_per_ip_per_minute is a likely limiter for bursts from one source IP.");
    }
    std::uint64_t authDb = SumErrorsContaining(input.errorSummary, { "sql server", "database", "login server", "session validation", "session rejected", "server says you're not belong", "login server is currently busy", "high load" });
    if (authDb > 0)
    {
        add("WARNING", "Authentication / Database", "Login or session validation failures",
            std::to_string(authDb) + " auth/session error(s) recorded in server responses.",
            "Database latency, session store contention, or auth worker saturation is possible; server-side DB queue depth is not exposed.");
    }

    std::uint64_t fullCount = t.worldFullResponses;
    std::vector<std::string> fullWorlds;
    for (const auto& w : input.worlds)
    {
        if (w.fullResponses > 0 || w.full)
        {
            fullCount += 0;
            if (w.fullResponses > 0) fullWorlds.push_back(w.name + "(" + std::to_string(w.fullResponses) + " full, observed capacity " + (w.observedCapacity > 0 ? std::to_string(w.observedCapacity) : std::string("unknown")) + ")");
        }
    }
    if (fullCount > 0)
    {
        add(fullCount >= 5 ? "WARNING" : "INFO", "World capacity", "Designated worlds reached capacity",
            std::to_string(fullCount) + " world-full response(s) observed" + (fullWorlds.empty() ? std::string() : ": " + Join(fullWorlds, ", ")) + ".",
            "World player capacity (max_players/max_clients_per_world) or world placement concurrency is limiting distribution; bots were redistributed to eligible worlds.");
    }

    double peakServerCpu = 0.0;
    double sumServerCpu = 0.0;
    int cpuSamples = 0;
    bool serverSeen = false;
    for (const auto& s : input.healthHistory)
    {
        if (s.timeMs < input.testStartMs || s.timeMs > input.testEndMs) continue;
        if (s.serverInstrumented)
        {
            serverSeen = true;
            peakServerCpu = std::max(peakServerCpu, s.serverCpuPercent);
            sumServerCpu += s.serverCpuPercent;
            ++cpuSamples;
        }
    }
    if (!serverSeen)
    {
        peakServerCpu = std::max(input.latestMonitoring.totalServerCpuPercent, input.baselineMonitoring.totalServerCpuPercent);
    }
    double avgServerCpu = cpuSamples > 0 ? sumServerCpu / static_cast<double>(cpuSamples) : peakServerCpu;
    if (peakServerCpu >= 85.0 || avgServerCpu >= 70.0)
    {
        add(peakServerCpu >= 95.0 ? "CRITICAL" : "WARNING", "CPU", "Possible CPU saturation",
            "Local server processes peak CPU " + FormatMs(peakServerCpu) + ", average " + FormatMs(avgServerCpu) + " during the test window.",
            "CPU saturation is a likely contributor if latency rose concurrently; verify per-subsystem load with server-side profiling.");
    }

    const auto& db = input.latestMonitoring.db;
    if (db.enabled)
    {
        if (!db.tcpReachable)
        {
            add("WARNING", "Database", "Database endpoint unreachable by probe",
                "Database TCP probe failed: " + (db.tcpError.empty() ? std::string("unreachable") : db.tcpError) + ".",
                "Database outage or network/firewall issue is possible.");
        }
        else if (db.mysqlReachable && db.mysqlQueryMs > 100.0)
        {
            add("WARNING", "Database", "Elevated database query latency",
                "Measured SELECT 1 latency " + FormatMs(db.mysqlQueryMs) + "; TCP connect " + FormatMs(db.tcpConnectMs) + ".",
                "Database bottleneck is possible if auth/world queries slow down under load.");
        }
        else if (db.tcpConnectMs > 100.0)
        {
            add("INFO", "Database", "Elevated database TCP connect latency",
                "TCP connect latency " + FormatMs(db.tcpConnectMs) + ".",
                "Database host responsiveness may be degraded; query latency is not measured unless MySQL probe is configured.");
        }
    }

    if (memory.available)
    {
        if (memory.serverInstrumented)
        {
            bool suspicious = memory.growthDuringTestMb > input.acceptance.max_memory_growth_mb ||
                              (memory.growthAfterCleanupMb > input.acceptance.max_memory_growth_mb) ||
                              (memory.slopeMbPerMinute > 8.0 && memory.growthDuringTestMb > 16.0);
            if (suspicious)
            {
                add("WARNING", "Memory", "Suspicious server memory growth",
                    "Local server memory baseline " + FormatMb(memory.baselineMb) + ", peak " + FormatMb(memory.peakMb) +
                    ", after cleanup " + FormatMb(memory.postCleanupMb) + ", growth during test " + FormatMb(memory.growthDuringTestMb) +
                    ", linear trend " + FormatMb(memory.slopeMbPerMinute) + "/min.",
                    "Possible memory leak or allocator/cache growth; not confirmed. Compare multiple runs and inspect server allocations before labeling a leak.");
            }
            double handleGrowth = memory.postCleanupHandles - memory.baselineHandles;
            double threadGrowth = memory.postCleanupThreads - memory.baselineThreads;
            if ((handleGrowth > 64.0 && memory.baselineHandles > 0.0 && handleGrowth / memory.baselineHandles > 0.25) ||
                (threadGrowth > 16.0 && memory.baselineThreads > 0.0 && threadGrowth / memory.baselineThreads > 0.25))
            {
                add("WARNING", "Resources", "Handle or thread count did not return to baseline",
                    "Server handles " + std::to_string(static_cast<long long>(memory.baselineHandles)) + " -> " +
                    std::to_string(static_cast<long long>(memory.postCleanupHandles)) + ", threads " +
                    std::to_string(static_cast<long long>(memory.baselineThreads)) + " -> " +
                    std::to_string(static_cast<long long>(memory.postCleanupThreads)) + " after cleanup.",
                    "Possible resource/handle leak or delayed pool cleanup; not confirmed.");
            }
        }
        else
        {
            add("INFO", "Memory", "Server memory instrumentation unavailable",
                "No local Master.exe/Game.exe process matched; only MultiBot process memory is tracked.",
                "Memory leak analysis for the server is inconclusive without local process telemetry or server-side metrics.");
        }
    }

    if (t.unexpectedDisconnects > 0)
    {
        std::string severity = t.authSuccesses > 0 && t.unexpectedDisconnects * 20 > t.authSuccesses ? "CRITICAL" : "WARNING";
        add(severity, "Connection stability", "Unexpected disconnects observed",
            std::to_string(t.unexpectedDisconnects) + " unexpected disconnect(s) among " + std::to_string(t.authSuccesses) + " authenticated session(s).",
            "Could be network congestion, server overload, anti-cheat/protection kicks, or packet processing overhead; inspect server logs at disconnect timestamps.");
    }

    if (!input.errorSummary.empty())
    {
        std::uint64_t totalErrors = 0;
        for (const auto& [k, v] : input.errorSummary) totalErrors += v;
        if (totalErrors > 0 && protection == 0 && rateLimited == 0 && authDb == 0)
        {
            add("INFO", "Error summary", "Server/client error responses recorded",
                std::to_string(totalErrors) + " error response(s) across " + std::to_string(input.errorSummary.size()) + " distinct message(s).",
                "Review the error summary; categorized bottleneck signals were not triggered by these messages.");
        }
    }

    if (input.maxCommandQueueDepth >= input.commandQueueCapacity * 9 / 10 && input.commandQueueCapacity > 0)
    {
        add("WARNING", "Client engine", "Command queue approached capacity",
            "High-water command queue depth " + std::to_string(input.maxCommandQueueDepth) + "/" + std::to_string(input.commandQueueCapacity) + ".",
            "GUI command producer or scheduler may be backpressured; this is a MultiBot-side signal, not server-side.");
    }
    if (input.maxJoinQueueDepth >= input.joinQueueCapacity * 9 / 10 && input.joinQueueCapacity > 0)
    {
        add("WARNING", "Client scheduler", "World join queue approached capacity",
            "High-water join queue depth " + std::to_string(input.maxJoinQueueDepth) + "/" + std::to_string(input.joinQueueCapacity) + ".",
            "Configured join rate is below the operator-requested join burst; increase pacing or reduce bot count.");
    }
    if (input.eventLoopMaxGapMs > 1000.0)
    {
        add("WARNING", "Client responsiveness", "Engine loop stall observed",
            "Maximum engine scheduler gap " + FormatMs(input.eventLoopMaxGapMs) + ".",
            "Local CPU/GC/scheduling pressure or oversized batches may affect timing measurements.");
    }

    for (const auto& extra : input.additionalFindings) findings.push_back(extra);
    if (findings.empty())
    {
        add("INFO", "General", "No bottleneck signals detected in accessible telemetry",
            "Connection, auth, world join, latency, and local resource indicators did not cross configured thresholds.",
            "Server-internal queues, lock contention, and per-subsystem metrics are not exposed; absence of signals is not proof of absence of bottlenecks.");
    }
    return findings;
}

std::vector<std::string> BuildStabilityFindings(const EvaluationInput& input, const MemoryTrend& memory)
{
    std::vector<std::string> out;
    const auto& t = input.totals;
    out.push_back("Test duration " + FormatDuration(input.durationSeconds) + "; peak connected " + std::to_string(input.peakConnected) +
        ", peak authenticated " + std::to_string(input.peakAuthenticated) + ", peak in-world " + std::to_string(input.peakInWorld) + ".");
    if (t.connectionAttempts > 0)
    {
        out.push_back("Connection success " + std::to_string(t.connectionSuccesses) + "/" + std::to_string(t.connectionAttempts) +
            " (" + FormatPercent(static_cast<double>(t.connectionSuccesses) / static_cast<double>(t.connectionAttempts)) + "); failures " + std::to_string(t.connectionFailures) + ".");
    }
    if (t.authAttempts > 0)
    {
        out.push_back("Authentication success " + std::to_string(t.authSuccesses) + "/" + std::to_string(t.authAttempts) +
            " (" + FormatPercent(static_cast<double>(t.authSuccesses) / static_cast<double>(t.authAttempts)) + "); failures " + std::to_string(t.authFailures) + ".");
    }
    if (t.worldJoinAttempts > 0)
    {
        out.push_back("World join success " + std::to_string(t.worldJoinSuccesses) + "/" + std::to_string(t.worldJoinAttempts) +
            " (" + FormatPercent(static_cast<double>(t.worldJoinSuccesses) / static_cast<double>(t.worldJoinAttempts)) + "); full responses " + std::to_string(t.worldFullResponses) + ".");
    }
    out.push_back("Operations: movement " + std::to_string(t.movementSent) + ", chat sent " + std::to_string(t.chatSent) +
        " (echoes " + std::to_string(t.chatEchoes) + "), pings sent " + std::to_string(t.pingSent) + " (replies " + std::to_string(t.pingReplies) + ", timeouts " + std::to_string(t.pingTimeouts) + ").");
    if (input.latencies.primary.count > 0)
    {
        out.push_back("Primary latency (" + input.latencies.primarySource + "): avg " + FormatMs(input.latencies.primary.average) +
            ", p95 " + FormatMs(input.latencies.primary.p95) + ", p99 " + FormatMs(input.latencies.primary.p99) +
            ", max " + FormatMs(input.latencies.primary.maximum) + ".");
    }
    else
    {
        out.push_back("Primary latency: no samples collected during the test window.");
    }
    if (memory.serverInstrumented)
    {
        out.push_back("Server memory baseline " + FormatMb(memory.baselineMb) + ", peak " + FormatMb(memory.peakMb) +
            ", after cleanup " + FormatMb(memory.postCleanupMb) + ", trend " + FormatMb(memory.slopeMbPerMinute) + "/min.");
    }
    else
    {
        out.push_back("Server memory trend unavailable: no local server process telemetry; MultiBot memory baseline " + FormatMb(memory.baselineMb) +
            ", peak " + FormatMb(memory.peakMb) + ", after cleanup " + FormatMb(memory.postCleanupMb) + ".");
    }
    if (input.emergencyStopped)
        out.push_back("Emergency STOP was triggered; new connections and operations were cancelled.");
    if (!input.consistencyFindings.empty())
        out.push_back("Data consistency warnings: " + std::to_string(input.consistencyFindings.size()) + " finding(s).");
    else
        out.push_back("No data-consistency anomalies were detected from bot-observed state.");
    return out;
}

std::vector<std::string> EvaluateAcceptanceForStage(const EvaluationInput& input, std::string& reason)
{
    std::vector<CriterionResult> criteria = EvaluateCriteria(input);
    TestResult result = ComputeOverallResult(input, criteria, reason);
    std::vector<std::string> lines;
    lines.push_back(std::string("Stage result: ") + TestResultName(result));
    for (const auto& c : criteria)
    {
        if (!c.evaluated) continue;
        lines.push_back(std::string(c.passed ? "PASS " : "FAIL ") + c.name + ": " + c.actual + " (expected " + c.expected + ")");
    }
    if (!reason.empty()) lines.push_back(reason);
    return lines;
}
}
