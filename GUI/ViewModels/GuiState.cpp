#include "GuiState.hpp"

#include "../../src/Core/Evaluation.hpp"
#include <algorithm>
#include <fstream>
#include <sstream>

namespace gui
{
using namespace mb;

const std::vector<FieldDef>& AllFields()
{
    static const std::vector<FieldDef> fields = {
        { FieldId::Host, View::Config, L"Target host", L"", 0, 48, 300, 64 },
        { FieldId::Port, View::Config, L"Logon port (UDP)", L"", 0, 104, 300, 8 },
        { FieldId::GameHostOverride, View::Config, L"Game host override (optional)", L"", 0, 160, 300, 64 },
        { FieldId::SubserverCount, View::Config, L"Target subservers", L"", 0, 216, 300, 4 },
        { FieldId::BotCount, View::Config, L"Number of bots", L"", 320, 48, 300, 6 },
        { FieldId::MaxConcurrent, View::Config, L"Max concurrent connections", L"", 320, 104, 300, 8 },
        { FieldId::RampUp, View::Config, L"Connection ramp-up (bots/s)", L"", 320, 160, 300, 8 },
        { FieldId::EnterGameDelay, View::Config, L"Enter-game delay (ms)", L"", 320, 216, 300, 8 },
        { FieldId::CleanupWait, View::Config, L"Cleanup wait (ms)", L"", 320, 272, 300, 8 },
        { FieldId::ReconnectMaxAttempts, View::Config, L"Reconnect max attempts", L"", 640, 104, 300, 4 },
        { FieldId::ReconnectBaseDelay, View::Config, L"Reconnect base delay (ms)", L"", 640, 160, 300, 8 },
        { FieldId::ReconnectMaxDelay, View::Config, L"Reconnect max delay (ms)", L"", 640, 216, 300, 8 },
        { FieldId::MovementMin, View::Config, L"Movement interval min (ms)", L"", 0, 344, 230, 8 },
        { FieldId::MovementMax, View::Config, L"Movement interval max (ms)", L"", 240, 344, 230, 8 },
        { FieldId::GlobalMoveRate, View::Config, L"Global movement limit (ops/s)", L"", 480, 344, 230, 8 },
        { FieldId::PingInterval, View::Config, L"Ping interval (ms)", L"", 720, 344, 230, 8 },
        { FieldId::ChatMin, View::Config, L"Chat interval min (ms)", L"", 0, 400, 230, 8 },
        { FieldId::ChatMax, View::Config, L"Chat interval max (ms)", L"", 240, 400, 230, 8 },
        { FieldId::GlobalChatRate, View::Config, L"Global chat limit (msgs/s)", L"", 480, 400, 230, 8 },
        { FieldId::JoinRate, View::Config, L"Join requests limit (req/s)", L"", 720, 400, 230, 8 },
        { FieldId::ChatTemplates, View::Config, L"Chat templates ({name}, {nonce}, ; separator)", L"", 0, 456, 950, 512 },
        { FieldId::LoadMaxLoad, View::LoadTest, L"Max load (bots)", L"", 430, 54, 250, 6 },
        { FieldId::LoadStageDuration, View::LoadTest, L"Stage duration (seconds)", L"", 700, 54, 250, 6 },
        { FieldId::LoadRampUp, View::LoadTest, L"Stage ramp-up (bots/s)", L"", 430, 116, 250, 8 },
        { FieldId::LoadMaxP99, View::LoadTest, L"Max P99 latency (ms)", L"", 700, 116, 250, 8 },
        { FieldId::LoadMinConn, View::LoadTest, L"Min connection success (%)", L"", 430, 178, 250, 6 },
        { FieldId::LoadMinAuth, View::LoadTest, L"Min auth success (%)", L"", 700, 178, 250, 6 },
        { FieldId::LoadMinJoin, View::LoadTest, L"Min world join success (%)", L"", 430, 240, 250, 6 },
        { FieldId::LoadMaxDisconnect, View::LoadTest, L"Max unexpected disconnect (%)", L"", 700, 240, 250, 6 },
        { FieldId::LoadMaxMemoryGrowth, View::LoadTest, L"Max memory growth (MB)", L"", 430, 302, 250, 8 },
        { FieldId::LoadMinDuration, View::LoadTest, L"Min test duration (seconds)", L"", 700, 302, 250, 8 },
        { FieldId::WorldWeight1, View::Worlds, L"Weight", L"", 150, 170, 80, 8 },
        { FieldId::WorldWeight2, View::Worlds, L"Weight", L"", 150, 228, 80, 8 },
        { FieldId::WorldWeight3, View::Worlds, L"Weight", L"", 150, 286, 80, 8 },
        { FieldId::WorldWeight4, View::Worlds, L"Weight", L"", 150, 344, 80, 8 },
        { FieldId::WorldWeight5, View::Worlds, L"Weight", L"", 150, 402, 80, 8 },
    };
    return fields;
}

const FieldDef* FindField(FieldId id)
{
    for (const auto& f : AllFields()) if (f.id == id) return &f;
    return nullptr;
}

namespace
{
std::string FormatNumber(double v, int decimals = 2)
{
    std::ostringstream ss;
    ss << std::fixed << std::setprecision(decimals) << v;
    std::string s = ss.str();
    while (s.size() > 1 && s.back() == '0') s.pop_back();
    if (!s.empty() && s.back() == '.') s.pop_back();
    return s;
}
}

std::wstring FieldValue(FieldId id, const Settings& s)
{
    auto w = [](const std::string& str) { return std::wstring(str.begin(), str.end()); };
    switch (id)
    {
    case FieldId::Host: return w(s.target.host);
    case FieldId::Port: return std::to_wstring(s.target.logon_port);
    case FieldId::GameHostOverride: return w(s.target.game_host_override);
    case FieldId::SubserverCount: return std::to_wstring(s.target.subserver_count);
    case FieldId::BotCount: return std::to_wstring(s.scale.bot_count);
    case FieldId::MaxConcurrent: return std::to_wstring(s.scale.max_concurrent_connections);
    case FieldId::RampUp: return w(FormatNumber(s.scale.ramp_up_per_second, 2));
    case FieldId::EnterGameDelay: return std::to_wstring(s.scale.enter_game_delay_ms);
    case FieldId::CleanupWait: return std::to_wstring(s.scale.cleanup_wait_ms);
    case FieldId::ReconnectMaxAttempts: return std::to_wstring(s.reconnect.max_attempts);
    case FieldId::ReconnectBaseDelay: return std::to_wstring(s.reconnect.base_delay_ms);
    case FieldId::ReconnectMaxDelay: return std::to_wstring(s.reconnect.max_delay_ms);
    case FieldId::MovementMin: return std::to_wstring(s.operations.movement_interval_min_ms);
    case FieldId::MovementMax: return std::to_wstring(s.operations.movement_interval_max_ms);
    case FieldId::GlobalMoveRate: return std::to_wstring(s.operations.global_movement_rate_per_second);
    case FieldId::PingInterval: return std::to_wstring(s.operations.ping_interval_ms);
    case FieldId::ChatMin: return std::to_wstring(s.operations.chat_interval_min_ms);
    case FieldId::ChatMax: return std::to_wstring(s.operations.chat_interval_max_ms);
    case FieldId::GlobalChatRate: return std::to_wstring(s.operations.global_chat_rate_per_second);
    case FieldId::JoinRate: return std::to_wstring(s.operations.max_join_requests_per_second);
    case FieldId::ChatTemplates:
    {
        std::string joined;
        for (std::size_t i = 0; i < s.operations.chat_templates.size(); ++i)
        {
            if (i) joined += "; ";
            joined += s.operations.chat_templates[i];
        }
        return w(joined);
    }
    case FieldId::LoadMaxLoad: return std::to_wstring(s.load_test.max_load);
    case FieldId::LoadStageDuration: return std::to_wstring(s.load_test.stage_duration_seconds);
    case FieldId::LoadRampUp: return w(FormatNumber(s.load_test.ramp_up_per_second, 2));
    case FieldId::LoadMaxP99: return w(FormatNumber(s.load_test.acceptance.max_p99_latency_ms, 1));
    case FieldId::LoadMinConn: return w(FormatNumber(s.load_test.acceptance.min_connection_success_rate * 100.0, 1));
    case FieldId::LoadMinAuth: return w(FormatNumber(s.load_test.acceptance.min_auth_success_rate * 100.0, 1));
    case FieldId::LoadMinJoin: return w(FormatNumber(s.load_test.acceptance.min_world_join_success_rate * 100.0, 1));
    case FieldId::LoadMaxDisconnect: return w(FormatNumber(s.load_test.acceptance.max_unexpected_disconnect_rate * 100.0, 1));
    case FieldId::LoadMaxMemoryGrowth: return w(FormatNumber(s.load_test.acceptance.max_memory_growth_mb, 0));
    case FieldId::LoadMinDuration: return w(FormatNumber(s.load_test.acceptance.min_test_duration_seconds, 1));
    case FieldId::WorldWeight1: return w(FormatNumber(s.worlds.size() > 0 ? s.worlds[0].weight : 0.0, 1));
    case FieldId::WorldWeight2: return w(FormatNumber(s.worlds.size() > 1 ? s.worlds[1].weight : 0.0, 1));
    case FieldId::WorldWeight3: return w(FormatNumber(s.worlds.size() > 2 ? s.worlds[2].weight : 0.0, 1));
    case FieldId::WorldWeight4: return w(FormatNumber(s.worlds.size() > 3 ? s.worlds[3].weight : 0.0, 1));
    case FieldId::WorldWeight5: return w(FormatNumber(s.worlds.size() > 4 ? s.worlds[4].weight : 0.0, 1));
    default: return L"";
    }
}

void ApplyFieldValue(FieldId id, const std::string& value, Settings& s)
{
    std::string trimmed = Trim(value);
    auto toInt = [&](int fallback) -> int
    {
        if (trimmed.empty()) return fallback;
        try { return std::stoi(trimmed); } catch (...) { return fallback; }
    };
    auto toDouble = [&](double fallback) -> double
    {
        if (trimmed.empty()) return fallback;
        try { return std::stod(trimmed); } catch (...) { return fallback; }
    };
    switch (id)
    {
    case FieldId::Host: if (!trimmed.empty()) s.target.host = trimmed; break;
    case FieldId::Port: s.target.logon_port = toInt(s.target.logon_port); break;
    case FieldId::GameHostOverride: s.target.game_host_override = trimmed; break;
    case FieldId::SubserverCount: s.target.subserver_count = toInt(s.target.subserver_count); break;
    case FieldId::BotCount: s.scale.bot_count = toInt(s.scale.bot_count); break;
    case FieldId::MaxConcurrent: s.scale.max_concurrent_connections = toInt(s.scale.max_concurrent_connections); break;
    case FieldId::RampUp: s.scale.ramp_up_per_second = toDouble(s.scale.ramp_up_per_second); break;
    case FieldId::EnterGameDelay: s.scale.enter_game_delay_ms = toInt(s.scale.enter_game_delay_ms); break;
    case FieldId::CleanupWait: s.scale.cleanup_wait_ms = toInt(s.scale.cleanup_wait_ms); break;
    case FieldId::ReconnectMaxAttempts: s.reconnect.max_attempts = toInt(s.reconnect.max_attempts); break;
    case FieldId::ReconnectBaseDelay: s.reconnect.base_delay_ms = toInt(s.reconnect.base_delay_ms); break;
    case FieldId::ReconnectMaxDelay: s.reconnect.max_delay_ms = toInt(s.reconnect.max_delay_ms); break;
    case FieldId::MovementMin: s.operations.movement_interval_min_ms = toInt(s.operations.movement_interval_min_ms); break;
    case FieldId::MovementMax: s.operations.movement_interval_max_ms = toInt(s.operations.movement_interval_max_ms); break;
    case FieldId::GlobalMoveRate: s.operations.global_movement_rate_per_second = toInt(s.operations.global_movement_rate_per_second); break;
    case FieldId::PingInterval: s.operations.ping_interval_ms = toInt(s.operations.ping_interval_ms); break;
    case FieldId::ChatMin: s.operations.chat_interval_min_ms = toInt(s.operations.chat_interval_min_ms); break;
    case FieldId::ChatMax: s.operations.chat_interval_max_ms = toInt(s.operations.chat_interval_max_ms); break;
    case FieldId::GlobalChatRate: s.operations.global_chat_rate_per_second = toInt(s.operations.global_chat_rate_per_second); break;
    case FieldId::JoinRate: s.operations.max_join_requests_per_second = toInt(s.operations.max_join_requests_per_second); break;
    case FieldId::ChatTemplates:
    {
        std::vector<std::string> templates;
        std::string current;
        for (char c : value)
        {
            if (c == ';')
            {
                std::string t = Trim(current);
                if (!t.empty()) templates.push_back(t);
                current.clear();
            }
            else current.push_back(c);
        }
        std::string t = Trim(current);
        if (!t.empty()) templates.push_back(t);
        if (!templates.empty()) s.operations.chat_templates = std::move(templates);
        break;
    }
    case FieldId::LoadMaxLoad: s.load_test.max_load = toInt(s.load_test.max_load); break;
    case FieldId::LoadStageDuration: s.load_test.stage_duration_seconds = toInt(s.load_test.stage_duration_seconds); break;
    case FieldId::LoadRampUp: s.load_test.ramp_up_per_second = toDouble(s.load_test.ramp_up_per_second); break;
    case FieldId::LoadMaxP99: s.load_test.acceptance.max_p99_latency_ms = toDouble(s.load_test.acceptance.max_p99_latency_ms); break;
    case FieldId::LoadMinConn: s.load_test.acceptance.min_connection_success_rate = toDouble(s.load_test.acceptance.min_connection_success_rate * 100.0) / 100.0; break;
    case FieldId::LoadMinAuth: s.load_test.acceptance.min_auth_success_rate = toDouble(s.load_test.acceptance.min_auth_success_rate * 100.0) / 100.0; break;
    case FieldId::LoadMinJoin: s.load_test.acceptance.min_world_join_success_rate = toDouble(s.load_test.acceptance.min_world_join_success_rate * 100.0) / 100.0; break;
    case FieldId::LoadMaxDisconnect: s.load_test.acceptance.max_unexpected_disconnect_rate = toDouble(s.load_test.acceptance.max_unexpected_disconnect_rate * 100.0) / 100.0; break;
    case FieldId::LoadMaxMemoryGrowth: s.load_test.acceptance.max_memory_growth_mb = toDouble(s.load_test.acceptance.max_memory_growth_mb); break;
    case FieldId::LoadMinDuration: s.load_test.acceptance.min_test_duration_seconds = toDouble(s.load_test.acceptance.min_test_duration_seconds); break;
    case FieldId::WorldWeight1: if (s.worlds.size() > 0) s.worlds[0].weight = toDouble(s.worlds[0].weight); break;
    case FieldId::WorldWeight2: if (s.worlds.size() > 1) s.worlds[1].weight = toDouble(s.worlds[1].weight); break;
    case FieldId::WorldWeight3: if (s.worlds.size() > 2) s.worlds[2].weight = toDouble(s.worlds[2].weight); break;
    case FieldId::WorldWeight4: if (s.worlds.size() > 3) s.worlds[3].weight = toDouble(s.worlds[3].weight); break;
    case FieldId::WorldWeight5: if (s.worlds.size() > 4) s.worlds[4].weight = toDouble(s.worlds[4].weight); break;
    default: break;
    }
}

void RefreshReportList(UiState& state)
{
    state.reportFiles.clear();
    std::error_code ec;
    auto dir = state.root / state.settings.report_dir;
    if (!std::filesystem::exists(dir, ec)) return;
    struct Entry { std::filesystem::path path; std::filesystem::file_time_type time; };
    std::vector<Entry> entries;
    for (const auto& entry : std::filesystem::directory_iterator(dir, ec))
    {
        if (!entry.is_regular_file(ec)) continue;
        if (ToLower(entry.path().extension().string()) == ".json")
            entries.push_back({ entry.path(), entry.last_write_time(ec) });
    }
    std::sort(entries.begin(), entries.end(), [](const Entry& a, const Entry& b) { return a.time > b.time; });
    for (const auto& e : entries) state.reportFiles.push_back(e.path);
    if (state.selectedReport >= static_cast<int>(state.reportFiles.size())) state.selectedReport = static_cast<int>(state.reportFiles.size()) - 1;
    if (state.selectedReport < 0 && !state.reportFiles.empty()) state.selectedReport = 0;
    if (state.selectedReport >= 0) LoadSelectedReport(state, state.selectedReport);
}

bool LoadSelectedReport(UiState& state, int index)
{
    if (index < 0 || index >= static_cast<int>(state.reportFiles.size())) return false;
    state.selectedReport = index;
    state.selectedReportPath = state.reportFiles[static_cast<std::size_t>(index)].string();
    try
    {
        std::ifstream in(state.reportFiles[static_cast<std::size_t>(index)], std::ios::binary);
        in >> state.selectedReportJson;
        return true;
    }
    catch (...)
    {
        state.selectedReportJson = nlohmann::json::object();
        return false;
    }
}
}
