#include "Config.hpp"

#include "Logger.hpp"

#include <fstream>
#include <set>

namespace mb
{
namespace
{
template <typename T>
void ReadIf(const nlohmann::json& j, const char* key, T& out)
{
    if (j.is_object() && j.contains(key))
    {
        try { out = j.at(key).get<T>(); }
        catch (...) {}
    }
}

void AddUniqueStages(std::vector<int>& stages, const std::vector<int>& defaults)
{
    if (stages.empty()) stages = defaults;
    std::vector<int> cleaned;
    std::set<int> seen;
    for (int v : stages)
    {
        if (v < 1 || v > 10000) continue;
        if (seen.insert(v).second) cleaned.push_back(v);
    }
    if (cleaned.empty()) cleaned = defaults;
    std::sort(cleaned.begin(), cleaned.end());
    stages = std::move(cleaned);
}

std::vector<WorldSpec> DefaultWorlds()
{
    std::vector<WorldSpec> worlds;
    for (int i = 1; i <= 5; ++i)
    {
        WorldSpec spec;
        spec.name = "START" + std::to_string(i);
        spec.weight = 20.0;
        spec.max_players = 0;
        spec.full_cooldown_ms = 30000;
        worlds.push_back(spec);
    }
    return worlds;
}
}

Settings::Settings()
{
    operations.chat_templates = {
        "Load test message from {name} #{nonce}",
        "Stability check {name} nonce {nonce}",
        "MultiBot controlled chat test {nonce}",
        "Hello from test client {name} {nonce}",
        "Protocol pacing check {nonce}"
    };
    load_test.stages = { 10, 50, 100, 250, 500, 1000, 2500, 5000, 10000 };
    monitoring.process_names = { "Master.exe", "Game.exe" };
    worlds = DefaultWorlds();
}

void Settings::Normalize()
{
    if (target.host.empty()) target.host = "127.0.0.1";
    target.logon_port = std::clamp(target.logon_port, 1, 65535);
    target.subserver_count = std::clamp(target.subserver_count, 1, 64);

    scale.bot_count = std::clamp(scale.bot_count, 1, 10000);
    scale.max_concurrent_connections = std::clamp(scale.max_concurrent_connections, 1, 10000);
    scale.ramp_up_per_second = std::clamp(scale.ramp_up_per_second, 0.1, 10000.0);
    scale.connect_timeout_ms = std::clamp(scale.connect_timeout_ms, 1000, 120000);
    scale.auth_timeout_ms = std::clamp(scale.auth_timeout_ms, 1000, 120000);
    scale.enter_game_delay_ms = std::clamp(scale.enter_game_delay_ms, 0, 5000);
    scale.cleanup_wait_ms = std::clamp(scale.cleanup_wait_ms, 0, 30000);

    reconnect.max_attempts = std::clamp(reconnect.max_attempts, 0, 20);
    reconnect.base_delay_ms = std::clamp(reconnect.base_delay_ms, 100, 60000);
    reconnect.max_delay_ms = std::clamp(reconnect.max_delay_ms, reconnect.base_delay_ms, 300000);

    auth.protocol = std::clamp(auth.protocol, 1, 1000);
    if (auth.game_version.empty()) auth.game_version = "5.62";
    auth.platform_id = std::clamp(auth.platform_id, 0, 10);
    auth.guest_namespace = std::clamp(auth.guest_namespace, 0, 65535);

    operations.movement_interval_min_ms = std::clamp(operations.movement_interval_min_ms, 1200, 600000);
    operations.movement_interval_max_ms = std::clamp(operations.movement_interval_max_ms, operations.movement_interval_min_ms, 600000);
    operations.global_movement_rate_per_second = std::clamp(operations.global_movement_rate_per_second, 1, 100000);
    operations.chat_interval_min_ms = std::clamp(operations.chat_interval_min_ms, 6000, 600000);
    operations.chat_interval_max_ms = std::clamp(operations.chat_interval_max_ms, operations.chat_interval_min_ms, 600000);
    operations.global_chat_rate_per_second = std::clamp(operations.global_chat_rate_per_second, 1, 10000);
    operations.ping_interval_ms = std::clamp(operations.ping_interval_ms, 1000, 60000);
    operations.max_join_requests_per_second = std::clamp(operations.max_join_requests_per_second, 1, 10000);
    if (operations.chat_templates.empty())
        operations.chat_templates.push_back("MultiBot stability check {nonce}");

    AddUniqueStages(load_test.stages, { 10, 50, 100, 250, 500, 1000, 2500, 5000, 10000 });
    load_test.max_load = std::clamp(load_test.max_load, 1, 10000);
    load_test.stage_duration_seconds = std::clamp(load_test.stage_duration_seconds, 2, 3600);
    load_test.ramp_up_per_second = std::clamp(load_test.ramp_up_per_second, 0.1, 10000.0);

    auto& a = load_test.acceptance;
    a.min_connection_success_rate = std::clamp(a.min_connection_success_rate, 0.0, 1.0);
    a.min_auth_success_rate = std::clamp(a.min_auth_success_rate, 0.0, 1.0);
    a.min_world_join_success_rate = std::clamp(a.min_world_join_success_rate, 0.0, 1.0);
    a.max_unexpected_disconnect_rate = std::clamp(a.max_unexpected_disconnect_rate, 0.0, 1.0);
    a.max_p99_latency_ms = std::clamp(a.max_p99_latency_ms, 1.0, 60000.0);
    a.max_memory_growth_mb = std::clamp(a.max_memory_growth_mb, 0.0, 65536.0);
    a.min_test_duration_seconds = std::clamp(a.min_test_duration_seconds, 0.0, 3600.0);

    if (monitoring.process_names.empty())
        monitoring.process_names = { "Master.exe", "Game.exe" };
    monitoring.sample_interval_ms = std::clamp(monitoring.sample_interval_ms, 250, 60000);
    monitoring.db_probe.port = std::clamp(monitoring.db_probe.port, 1, 65535);
    monitoring.db_probe.interval_ms = std::clamp(monitoring.db_probe.interval_ms, 1000, 60000);
    if (monitoring.db_probe.host.empty()) monitoring.db_probe.host = "127.0.0.1";

    if (worlds.empty()) worlds = DefaultWorlds();
    if (worlds.size() > 32) worlds.resize(32);
    for (auto& world : worlds)
    {
        if (world.name.empty()) world.name = "START1";
        world.weight = std::clamp(world.weight, 0.0, 1000.0);
        world.max_players = std::clamp(world.max_players, 0, 100000);
        world.full_cooldown_ms = std::clamp(world.full_cooldown_ms, 1000, 600000);
    }
    if (log_dir.empty()) log_dir = "logs";
    if (report_dir.empty()) report_dir = "reports";
}

Settings Settings::FromJson(const nlohmann::json& j)
{
    Settings s;
    if (!j.is_object()) return s;
    if (j.contains("target") && j["target"].is_object())
    {
        const auto& t = j["target"];
        ReadIf(t, "host", s.target.host);
        ReadIf(t, "logon_port", s.target.logon_port);
        ReadIf(t, "game_host_override", s.target.game_host_override);
        ReadIf(t, "subserver_count", s.target.subserver_count);
    }
    if (j.contains("scale") && j["scale"].is_object())
    {
        const auto& t = j["scale"];
        ReadIf(t, "bot_count", s.scale.bot_count);
        ReadIf(t, "max_concurrent_connections", s.scale.max_concurrent_connections);
        ReadIf(t, "ramp_up_per_second", s.scale.ramp_up_per_second);
        ReadIf(t, "connect_timeout_ms", s.scale.connect_timeout_ms);
        ReadIf(t, "auth_timeout_ms", s.scale.auth_timeout_ms);
        ReadIf(t, "enter_game_delay_ms", s.scale.enter_game_delay_ms);
        ReadIf(t, "cleanup_wait_ms", s.scale.cleanup_wait_ms);
    }
    if (j.contains("reconnect") && j["reconnect"].is_object())
    {
        const auto& t = j["reconnect"];
        ReadIf(t, "enabled", s.reconnect.enabled);
        ReadIf(t, "max_attempts", s.reconnect.max_attempts);
        ReadIf(t, "base_delay_ms", s.reconnect.base_delay_ms);
        ReadIf(t, "max_delay_ms", s.reconnect.max_delay_ms);
    }
    if (j.contains("authentication") && j["authentication"].is_object())
    {
        const auto& t = j["authentication"];
        ReadIf(t, "mode", s.auth.mode);
        ReadIf(t, "protocol", s.auth.protocol);
        ReadIf(t, "game_version", s.auth.game_version);
        ReadIf(t, "platform_id", s.auth.platform_id);
        ReadIf(t, "guest_namespace", s.auth.guest_namespace);
    }
    if (j.contains("operations") && j["operations"].is_object())
    {
        const auto& t = j["operations"];
        ReadIf(t, "movement_interval_min_ms", s.operations.movement_interval_min_ms);
        ReadIf(t, "movement_interval_max_ms", s.operations.movement_interval_max_ms);
        ReadIf(t, "global_movement_rate_per_second", s.operations.global_movement_rate_per_second);
        ReadIf(t, "chat_interval_min_ms", s.operations.chat_interval_min_ms);
        ReadIf(t, "chat_interval_max_ms", s.operations.chat_interval_max_ms);
        ReadIf(t, "global_chat_rate_per_second", s.operations.global_chat_rate_per_second);
        ReadIf(t, "ping_interval_ms", s.operations.ping_interval_ms);
        ReadIf(t, "max_join_requests_per_second", s.operations.max_join_requests_per_second);
        try
        {
            if (t.contains("chat_templates") && t["chat_templates"].is_array())
                s.operations.chat_templates = t["chat_templates"].get<std::vector<std::string>>();
        }
        catch (...) {}
    }
    if (j.contains("load_test") && j["load_test"].is_object())
    {
        const auto& t = j["load_test"];
        try
        {
            if (t.contains("stages") && t["stages"].is_array())
                s.load_test.stages = t["stages"].get<std::vector<int>>();
        }
        catch (...) {}
        ReadIf(t, "max_load", s.load_test.max_load);
        ReadIf(t, "stage_duration_seconds", s.load_test.stage_duration_seconds);
        ReadIf(t, "ramp_up_per_second", s.load_test.ramp_up_per_second);
        ReadIf(t, "auto_join_world", s.load_test.auto_join_world);
        ReadIf(t, "auto_movement", s.load_test.auto_movement);
        ReadIf(t, "auto_chat", s.load_test.auto_chat);
        if (t.contains("acceptance") && t["acceptance"].is_object())
        {
            const auto& a = t["acceptance"];
            ReadIf(a, "min_connection_success_rate", s.load_test.acceptance.min_connection_success_rate);
            ReadIf(a, "min_auth_success_rate", s.load_test.acceptance.min_auth_success_rate);
            ReadIf(a, "min_world_join_success_rate", s.load_test.acceptance.min_world_join_success_rate);
            ReadIf(a, "max_unexpected_disconnect_rate", s.load_test.acceptance.max_unexpected_disconnect_rate);
            ReadIf(a, "max_p99_latency_ms", s.load_test.acceptance.max_p99_latency_ms);
            ReadIf(a, "max_memory_growth_mb", s.load_test.acceptance.max_memory_growth_mb);
            ReadIf(a, "min_test_duration_seconds", s.load_test.acceptance.min_test_duration_seconds);
            ReadIf(a, "warning_on_memory_growth", s.load_test.acceptance.warning_on_memory_growth);
        }
    }
    if (j.contains("monitoring") && j["monitoring"].is_object())
    {
        const auto& t = j["monitoring"];
        try
        {
            if (t.contains("process_names") && t["process_names"].is_array())
                s.monitoring.process_names = t["process_names"].get<std::vector<std::string>>();
        }
        catch (...) {}
        ReadIf(t, "sample_interval_ms", s.monitoring.sample_interval_ms);
        if (t.contains("db_probe") && t["db_probe"].is_object())
        {
            const auto& d = t["db_probe"];
            ReadIf(d, "enabled", s.monitoring.db_probe.enabled);
            ReadIf(d, "host", s.monitoring.db_probe.host);
            ReadIf(d, "port", s.monitoring.db_probe.port);
            ReadIf(d, "interval_ms", s.monitoring.db_probe.interval_ms);
            ReadIf(d, "mysql_enabled", s.monitoring.db_probe.mysql_enabled);
            ReadIf(d, "user", s.monitoring.db_probe.user);
            ReadIf(d, "password", s.monitoring.db_probe.password);
            ReadIf(d, "database", s.monitoring.db_probe.database);
        }
    }
    ReadIf(j, "log_dir", s.log_dir);
    ReadIf(j, "report_dir", s.report_dir);
    s.Normalize();
    return s;
}

nlohmann::json Settings::ToJson(bool redactSecrets) const
{
    nlohmann::json j;
    j["target"] = {
        {"host", target.host},
        {"logon_port", target.logon_port},
        {"game_host_override", target.game_host_override},
        {"subserver_count", target.subserver_count}
    };
    j["scale"] = {
        {"bot_count", scale.bot_count},
        {"presets", std::vector<int>{10, 100, 500, 1000, 5000, 10000}},
        {"max_concurrent_connections", scale.max_concurrent_connections},
        {"ramp_up_per_second", scale.ramp_up_per_second},
        {"connect_timeout_ms", scale.connect_timeout_ms},
        {"auth_timeout_ms", scale.auth_timeout_ms},
        {"enter_game_delay_ms", scale.enter_game_delay_ms},
        {"cleanup_wait_ms", scale.cleanup_wait_ms}
    };
    j["reconnect"] = {
        {"enabled", reconnect.enabled},
        {"max_attempts", reconnect.max_attempts},
        {"base_delay_ms", reconnect.base_delay_ms},
        {"max_delay_ms", reconnect.max_delay_ms}
    };
    j["authentication"] = {
        {"mode", auth.mode},
        {"protocol", auth.protocol},
        {"game_version", auth.game_version},
        {"platform_id", auth.platform_id},
        {"guest_namespace", auth.guest_namespace}
    };
    j["operations"] = {
        {"movement_interval_min_ms", operations.movement_interval_min_ms},
        {"movement_interval_max_ms", operations.movement_interval_max_ms},
        {"global_movement_rate_per_second", operations.global_movement_rate_per_second},
        {"chat_interval_min_ms", operations.chat_interval_min_ms},
        {"chat_interval_max_ms", operations.chat_interval_max_ms},
        {"global_chat_rate_per_second", operations.global_chat_rate_per_second},
        {"ping_interval_ms", operations.ping_interval_ms},
        {"max_join_requests_per_second", operations.max_join_requests_per_second},
        {"chat_templates", operations.chat_templates}
    };
    const auto& a = load_test.acceptance;
    j["load_test"] = {
        {"stages", load_test.stages},
        {"max_load", load_test.max_load},
        {"stage_duration_seconds", load_test.stage_duration_seconds},
        {"ramp_up_per_second", load_test.ramp_up_per_second},
        {"auto_join_world", load_test.auto_join_world},
        {"auto_movement", load_test.auto_movement},
        {"auto_chat", load_test.auto_chat},
        {"acceptance", {
            {"min_connection_success_rate", a.min_connection_success_rate},
            {"min_auth_success_rate", a.min_auth_success_rate},
            {"min_world_join_success_rate", a.min_world_join_success_rate},
            {"max_unexpected_disconnect_rate", a.max_unexpected_disconnect_rate},
            {"max_p99_latency_ms", a.max_p99_latency_ms},
            {"max_memory_growth_mb", a.max_memory_growth_mb},
            {"min_test_duration_seconds", a.min_test_duration_seconds},
            {"warning_on_memory_growth", a.warning_on_memory_growth}
        }}
    };
    j["monitoring"] = {
        {"process_names", monitoring.process_names},
        {"sample_interval_ms", monitoring.sample_interval_ms},
        {"db_probe", {
            {"enabled", monitoring.db_probe.enabled},
            {"host", monitoring.db_probe.host},
            {"port", monitoring.db_probe.port},
            {"interval_ms", monitoring.db_probe.interval_ms},
            {"mysql_enabled", monitoring.db_probe.mysql_enabled},
            {"user", monitoring.db_probe.user},
            {"password", redactSecrets ? std::string("***") : (mysqlPasswordFromEnv ? std::string() : monitoring.db_probe.password)},
            {"database", monitoring.db_probe.database}
        }}
    };
    j["log_dir"] = log_dir;
    j["report_dir"] = report_dir;
    nlohmann::json worldsJson = nlohmann::json::array();
    for (const auto& world : worlds)
    {
        worldsJson.push_back({
            {"name", world.name},
            {"weight", world.weight},
            {"max_players", world.max_players},
            {"full_cooldown_ms", world.full_cooldown_ms}
        });
    }
    j["worlds"] = worldsJson;
    return j;
}

Settings Settings::Load(const std::filesystem::path& configDir)
{
    Settings s;
    std::error_code ec;
    auto settingsPath = configDir / "settings.json";
    if (std::filesystem::exists(settingsPath, ec))
    {
        try
        {
            std::ifstream in(settingsPath, std::ios::binary);
            nlohmann::json j;
            in >> j;
            s = FromJson(j);
        }
        catch (const std::exception& e)
        {
            LogWarn("CONFIG", std::string("Failed to load settings.json: ") + e.what());
        }
    }
    auto worldsPath = configDir / "worlds.json";
    if (std::filesystem::exists(worldsPath, ec))
    {
        try
        {
            std::ifstream in(worldsPath, std::ios::binary);
            nlohmann::json j;
            in >> j;
            if (j.contains("worlds") && j["worlds"].is_array())
            {
                std::vector<WorldSpec> loaded;
                for (const auto& w : j["worlds"])
                {
                    WorldSpec spec;
                    ReadIf(w, "name", spec.name);
                    ReadIf(w, "weight", spec.weight);
                    ReadIf(w, "max_players", spec.max_players);
                    ReadIf(w, "full_cooldown_ms", spec.full_cooldown_ms);
                    if (!spec.name.empty()) loaded.push_back(spec);
                }
                if (!loaded.empty()) s.worlds = std::move(loaded);
            }
        }
        catch (const std::exception& e)
        {
            LogWarn("CONFIG", std::string("Failed to load worlds.json: ") + e.what());
        }
    }
    s.ApplyEnvironmentOverrides();
    s.Normalize();
    return s;
}

void Settings::ApplyEnvironmentOverrides()
{
    auto envStr = [](const char* name) -> std::string
    {
        const char* v = std::getenv(name);
        return v ? std::string(v) : std::string();
    };
    if (auto v = envStr("MULTIBOT_TARGET_HOST"); !v.empty()) target.host = v;
    if (auto v = envStr("MULTIBOT_TARGET_PORT"); !v.empty()) target.logon_port = std::atoi(v.c_str());
    if (auto v = envStr("MULTIBOT_MYSQL_ENABLED"); !v.empty()) monitoring.db_probe.mysql_enabled = (v == "1" || ToLower(v) == "true");
    if (auto v = envStr("MULTIBOT_MYSQL_USER"); !v.empty()) monitoring.db_probe.user = v;
    if (auto v = envStr("MULTIBOT_MYSQL_PASSWORD"); !v.empty()) { monitoring.db_probe.password = v; mysqlPasswordFromEnv = true; }
    if (auto v = envStr("MULTIBOT_MYSQL_DATABASE"); !v.empty()) monitoring.db_probe.database = v;
    if (auto v = envStr("MULTIBOT_DB_HOST"); !v.empty()) monitoring.db_probe.host = v;
    if (auto v = envStr("MULTIBOT_BOT_COUNT"); !v.empty()) scale.bot_count = std::atoi(v.c_str());
}

bool Settings::Save(const std::filesystem::path& configDir) const
{
    if (!EnsureDirectory(configDir)) return false;
    nlohmann::json j = ToJson();
    nlohmann::json worldsJson = nlohmann::json::array();
    for (const auto& world : worlds)
    {
        worldsJson.push_back({
            {"name", world.name},
            {"weight", world.weight},
            {"max_players", world.max_players},
            {"full_cooldown_ms", world.full_cooldown_ms}
        });
    }
    j.erase("worlds");
    try
    {
        {
            std::ofstream out(configDir / "settings.json", std::ios::binary | std::ios::trunc);
            out << std::setw(2) << j << "\n";
        }
        std::ofstream out(configDir / "worlds.json", std::ios::binary | std::ios::trunc);
        out << std::setw(2) << nlohmann::json{{"worlds", worldsJson}} << "\n";
        return true;
    }
    catch (...)
    {
        return false;
    }
}

std::string Settings::Summary() const
{
    std::ostringstream ss;
    ss << "target=" << target.host << ":" << target.logon_port
       << " bots=" << scale.bot_count
       << " maxConcurrent=" << scale.max_concurrent_connections
       << " rampUp=" << scale.ramp_up_per_second << "/s"
       << " guestMode=" << auth.mode
       << " subservers=" << target.subserver_count
       << " worlds=" << worlds.size()
       << " reconnect=" << (reconnect.enabled ? "on" : "off");
    return ss.str();
}
}
