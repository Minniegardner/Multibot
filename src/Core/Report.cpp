#include "Report.hpp"

#include <fstream>

namespace mb
{
namespace
{
nlohmann::json LatencyJson(const LatencyStats& s)
{
    return {
        {"count", s.count},
        {"average_ms", s.average},
        {"p50_ms", s.p50},
        {"p95_ms", s.p95},
        {"p99_ms", s.p99},
        {"min_ms", s.minimum},
        {"max_ms", s.maximum}
    };
}

nlohmann::json MonitoringJson(const MonitoringSnapshot& m)
{
    nlohmann::json j;
    j["time_ms"] = m.timeMs;
    j["system"] = {
        {"cpu_percent", m.system.cpuPercent},
        {"memory_used_mb", m.system.memoryUsedMb},
        {"memory_total_mb", m.system.memoryTotalMb},
        {"memory_used_percent", m.system.memoryUsedPercent},
        {"process_count", m.system.processCount},
        {"thread_count", m.system.threadCount},
        {"valid", m.system.valid}
    };
    j["app"] = {
        {"pid", m.app.pid},
        {"name", m.app.name},
        {"cpu_percent", m.app.cpuPercent},
        {"working_set_mb", m.app.workingSetMb},
        {"private_mb", m.app.privateMb},
        {"threads", m.app.threads},
        {"handles", m.app.handles}
    };
    nlohmann::json procs = nlohmann::json::array();
    for (const auto& p : m.processes)
    {
        procs.push_back({
            {"pid", p.pid},
            {"name", p.name},
            {"cpu_percent", p.cpuPercent},
            {"working_set_mb", p.workingSetMb},
            {"private_mb", p.privateMb},
            {"threads", p.threads},
            {"handles", p.handles},
            {"io_read_mb", p.ioReadMb},
            {"io_write_mb", p.ioWriteMb},
            {"accessible", p.accessible}
        });
    }
    j["processes"] = std::move(procs);
    j["local_server_instrumented"] = m.localServerInstrumented;
    j["total_server_cpu_percent"] = m.totalServerCpuPercent;
    j["total_server_memory_mb"] = m.totalServerMemoryMb;
    j["total_server_threads"] = m.totalServerThreads;
    j["total_server_handles"] = m.totalServerHandles;
    j["db"] = {
        {"enabled", m.db.enabled},
        {"tcp_reachable", m.db.tcpReachable},
        {"tcp_connect_ms", m.db.tcpConnectMs},
        {"tcp_error", m.db.tcpError},
        {"mysql_configured", m.db.mysqlConfigured},
        {"mysql_reachable", m.db.mysqlReachable},
        {"mysql_query_ms", m.db.mysqlQueryMs},
        {"mysql_connections", m.db.mysqlConnections},
        {"mysql_status", m.db.mysqlStatus}
    };
    j["missing_instrumentation"] = m.missingInstrumentation;
    return j;
}

std::string CsvEscape(const std::string& value)
{
    bool needsQuote = value.find_first_of(",\"\r\n") != std::string::npos;
    if (!needsQuote) return value;
    std::string out = "\"";
    for (char c : value)
    {
        if (c == '"') out += "\"\"";
        else out.push_back(c);
    }
    out += "\"";
    return out;
}
}

nlohmann::json ReportWriter::BuildJson(const ReportData& r)
{
    nlohmann::json j;
    j["test_id"] = r.testId;
    j["test_type"] = r.loadTest ? "load_test" : "manual";
    j["start_time"] = r.startTime;
    j["end_time"] = r.endTime;
    j["duration_seconds"] = r.durationSeconds;
    j["configuration"] = r.config.ToJson(true);
    j["result"] = TestResultName(r.result);
    j["result_reason"] = r.resultReason;
    j["emergency_stopped"] = r.emergencyStopped;
    j["total_bots"] = r.totalBots;
    j["peak_concurrent_connections"] = r.peakConnected;
    j["peak_authenticated_connections"] = r.peakAuthenticated;
    j["peak_in_world"] = r.peakInWorld;
    j["successful_connections"] = r.totals.connectionSuccesses;
    j["failed_connections"] = r.totals.connectionFailures;
    j["connection_attempts"] = r.totals.connectionAttempts;
    j["auth_attempts"] = r.totals.authAttempts;
    j["auth_successes"] = r.totals.authSuccesses;
    j["auth_failures"] = r.totals.authFailures;
    j["successful_world_joins"] = r.totals.worldJoinSuccesses;
    j["failed_world_joins"] = r.totals.worldJoinFailures;
    j["world_join_attempts"] = r.totals.worldJoinAttempts;
    j["world_full_responses"] = r.totals.worldFullResponses;
    j["disconnect_count"] = r.totals.disconnectsTotal;
    j["unexpected_disconnects"] = r.totals.unexpectedDisconnects;
    j["reconnects"] = {
        {"attempts", r.totals.reconnectAttempts},
        {"successes", r.totals.reconnectSuccesses},
        {"exhausted", r.totals.reconnectExhausted}
    };
    j["network"] = {
        {"bytes_tx", r.totals.bytesTx},
        {"bytes_rx", r.totals.bytesRx},
        {"packets_tx", r.totals.packetsTx},
        {"packets_rx", r.totals.packetsRx}
    };
    j["operations"] = {
        {"movement_sent", r.totals.movementSent},
        {"movement_refunds", r.totals.movementRefunds},
        {"chat_sent", r.totals.chatSent},
        {"chat_echoes", r.totals.chatEchoes},
        {"chat_failures", r.totals.chatFailures},
        {"ping_sent", r.totals.pingSent},
        {"ping_replies", r.totals.pingReplies},
        {"ping_timeouts", r.totals.pingTimeouts}
    };
    j["latency"] = {
        {"primary_source", r.latencies.primarySource},
        {"primary", LatencyJson(r.latencies.primary)},
        {"ping", LatencyJson(r.latencies.ping)},
        {"chat", LatencyJson(r.latencies.chat)},
        {"movement", LatencyJson(r.latencies.movement)},
        {"join", LatencyJson(r.latencies.join)},
        {"auth", LatencyJson(r.latencies.auth)},
        {"connect", LatencyJson(r.latencies.connect)}
    };
    j["average_latency_ms"] = r.latencies.primary.average;
    j["p95_latency_ms"] = r.latencies.primary.p95;
    j["p99_latency_ms"] = r.latencies.primary.p99;
    nlohmann::json worlds = nlohmann::json::array();
    for (const auto& w : r.worlds)
    {
        worlds.push_back({
            {"name", w.name},
            {"weight", w.weight},
            {"target", w.target},
            {"in_world", w.inWorld},
            {"joining", w.joining},
            {"attempts", w.attempts},
            {"successes", w.successes},
            {"failures", w.failures},
            {"full_responses", w.fullResponses},
            {"observed_capacity", w.observedCapacity},
            {"full", w.full},
            {"average_join_latency_ms", w.averageJoinLatencyMs},
            {"last_error", w.lastError}
        });
    }
    j["worlds"] = std::move(worlds);
    j["error_summary"] = r.errorSummary;
    j["memory"] = {
        {"available", r.memory.available},
        {"server_instrumented", r.memory.serverInstrumented},
        {"baseline_mb", r.memory.baselineMb},
        {"peak_mb", r.memory.peakMb},
        {"post_cleanup_mb", r.memory.postCleanupMb},
        {"growth_during_test_mb", r.memory.growthDuringTestMb},
        {"growth_after_cleanup_mb", r.memory.growthAfterCleanupMb},
        {"slope_mb_per_minute", r.memory.slopeMbPerMinute}
    };
    j["monitoring"] = {
        {"baseline", MonitoringJson(r.baselineMonitoring)},
        {"latest", MonitoringJson(r.latestMonitoring)},
        {"post_cleanup", MonitoringJson(r.postCleanupMonitoring)}
    };
    nlohmann::json bottlenecks = nlohmann::json::array();
    for (const auto& f : r.bottlenecks)
    {
        bottlenecks.push_back({
            {"severity", f.severity},
            {"subsystem", f.subsystem},
            {"title", f.title},
            {"measured_fact", f.fact},
            {"hypothesis", f.hypothesis}
        });
    }
    j["suspected_bottlenecks"] = std::move(bottlenecks);
    j["stability_findings"] = r.stabilityFindings;
    j["data_consistency_findings"] = r.consistencyFindings;
    j["data_consistency_observations"] = r.consistencyObservations;
    j["missing_instrumentation"] = r.missingInstrumentation;
    nlohmann::json criteria = nlohmann::json::array();
    for (const auto& c : r.criteria)
    {
        criteria.push_back({
            {"name", c.name},
            {"expected", c.expected},
            {"actual", c.actual},
            {"passed", c.passed},
            {"evaluated", c.evaluated},
            {"hard", c.hard},
            {"note", c.note}
        });
    }
    j["acceptance_criteria"] = std::move(criteria);
    j["stage_results"] = r.stageResults;
    return j;
}

std::string ReportWriter::BuildCsv(const ReportData& r)
{
    std::ostringstream out;
    auto row = [&](const std::string& section, const std::string& key, const std::string& value)
    {
        out << CsvEscape(section) << "," << CsvEscape(key) << "," << CsvEscape(value) << "\n";
    };
    out << "Section,Key,Value\n";
    row("Summary", "Test ID", r.testId);
    row("Summary", "Test Type", r.loadTest ? "load_test" : "manual");
    row("Summary", "Overall Result", TestResultName(r.result));
    row("Summary", "Result Reason", r.resultReason);
    row("Summary", "Start Time", r.startTime);
    row("Summary", "End Time", r.endTime);
    row("Summary", "Duration Seconds", std::to_string(r.durationSeconds));
    row("Summary", "Total Bots", std::to_string(r.totalBots));
    row("Summary", "Peak Concurrent Connections", std::to_string(r.peakConnected));
    row("Summary", "Peak Authenticated Connections", std::to_string(r.peakAuthenticated));
    row("Summary", "Peak In World", std::to_string(r.peakInWorld));
    row("Summary", "Successful Connections", std::to_string(r.totals.connectionSuccesses));
    row("Summary", "Failed Connections", std::to_string(r.totals.connectionFailures));
    row("Summary", "Connection Attempts", std::to_string(r.totals.connectionAttempts));
    row("Summary", "Authentication Attempts", std::to_string(r.totals.authAttempts));
    row("Summary", "Authentication Successes", std::to_string(r.totals.authSuccesses));
    row("Summary", "Authentication Failures", std::to_string(r.totals.authFailures));
    row("Summary", "World Join Attempts", std::to_string(r.totals.worldJoinAttempts));
    row("Summary", "Successful World Joins", std::to_string(r.totals.worldJoinSuccesses));
    row("Summary", "Failed World Joins", std::to_string(r.totals.worldJoinFailures));
    row("Summary", "World Full Responses", std::to_string(r.totals.worldFullResponses));
    row("Summary", "Disconnect Count", std::to_string(r.totals.disconnectsTotal));
    row("Summary", "Unexpected Disconnects", std::to_string(r.totals.unexpectedDisconnects));
    row("Summary", "Average Latency ms", std::to_string(r.latencies.primary.average));
    row("Summary", "P95 Latency ms", std::to_string(r.latencies.primary.p95));
    row("Summary", "P99 Latency ms", std::to_string(r.latencies.primary.p99));
    row("Summary", "Latency Source", r.latencies.primarySource);
    row("Summary", "Peak Server CPU Percent", std::to_string(std::max({r.baselineMonitoring.totalServerCpuPercent, r.latestMonitoring.totalServerCpuPercent, r.postCleanupMonitoring.totalServerCpuPercent})));
    row("Summary", "Peak Server Memory MB", std::to_string(r.memory.serverInstrumented ? r.memory.peakMb : 0.0));
    row("Summary", "Peak App Memory MB", std::to_string(std::max({r.baselineMonitoring.app.workingSetMb, r.latestMonitoring.app.workingSetMb, r.postCleanupMonitoring.app.workingSetMb})));
    row("Summary", "Server Memory After Cleanup MB", std::to_string(r.postCleanupMonitoring.totalServerMemoryMb));
    row("Summary", "App Memory After Cleanup MB", std::to_string(r.postCleanupMonitoring.app.workingSetMb));
    row("Summary", "Server Threads After Cleanup", std::to_string(r.postCleanupMonitoring.totalServerThreads));
    row("Summary", "Server Handles After Cleanup", std::to_string(r.postCleanupMonitoring.totalServerHandles));
    row("Summary", "Bytes Transmitted", std::to_string(r.totals.bytesTx));
    row("Summary", "Bytes Received", std::to_string(r.totals.bytesRx));
    row("Summary", "Emergency Stopped", r.emergencyStopped ? "true" : "false");
    row("Configuration", "Summary", r.config.Summary());

    for (const auto& w : r.worlds)
    {
        std::ostringstream value;
        value << "target=" << w.target << ";in_world=" << w.inWorld << ";joining=" << w.joining
              << ";attempts=" << w.attempts << ";successes=" << w.successes << ";failures=" << w.failures
              << ";full_responses=" << w.fullResponses << ";observed_capacity=" << w.observedCapacity
              << ";avg_join_ms=" << w.averageJoinLatencyMs << ";full=" << (w.full ? "true" : "false")
              << ";last_error=" << w.lastError;
        row("World", w.name, value.str());
    }
    for (const auto& [key, count] : r.errorSummary) row("ErrorSummary", key, std::to_string(count));
    for (const auto& c : r.criteria)
    {
        row("Criterion", c.name, std::string(c.evaluated ? (c.passed ? "PASS" : "FAIL") : "NOT_EVALUATED") +
            " | expected=" + c.expected + " | actual=" + c.actual + (c.note.empty() ? "" : " | " + c.note));
    }
    for (const auto& f : r.bottlenecks)
        row("Bottleneck", f.title, f.severity + " | " + f.subsystem + " | fact=" + f.fact + " | hypothesis=" + f.hypothesis);
    for (const auto& s : r.stabilityFindings) row("Stability", "finding", s);
    for (const auto& s : r.consistencyFindings) row("Consistency", "finding", s);
    for (const auto& s : r.consistencyObservations) row("Consistency", "observation", s);
    for (const auto& s : r.missingInstrumentation) row("MissingInstrumentation", "item", s);
    for (const auto& s : r.stageResults) row("Stage", "result", s);
    return out.str();
}

bool ReportWriter::WriteJson(const ReportData& report, const std::filesystem::path& path)
{
    try
    {
        if (!EnsureDirectory(path.parent_path())) return false;
        std::ofstream out(path, std::ios::binary | std::ios::trunc);
        out << std::setw(2) << BuildJson(report) << "\n";
        return static_cast<bool>(out);
    }
    catch (...)
    {
        return false;
    }
}

bool ReportWriter::WriteCsv(const ReportData& report, const std::filesystem::path& path)
{
    try
    {
        if (!EnsureDirectory(path.parent_path())) return false;
        std::ofstream out(path, std::ios::binary | std::ios::trunc);
        out << BuildCsv(report);
        return static_cast<bool>(out);
    }
    catch (...)
    {
        return false;
    }
}

bool ReportWriter::WriteAll(const ReportData& report, const std::filesystem::path& reportDir, std::string& jsonPath, std::string& csvPath)
{
    if (!EnsureDirectory(reportDir)) return false;
    std::string base = report.testId.empty() ? ("report-" + NowCompact()) : report.testId;
    auto jsonFile = reportDir / (base + ".json");
    auto csvFile = reportDir / (base + ".csv");
    bool okJson = WriteJson(report, jsonFile);
    bool okCsv = WriteCsv(report, csvFile);
    jsonPath = jsonFile.string();
    csvPath = csvFile.string();
    return okJson && okCsv;
}
}
