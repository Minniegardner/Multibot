#pragma once

#include "Common.hpp"

#include <nlohmann/json.hpp>

namespace mb
{
struct TargetConfig
{
    std::string host = "127.0.0.1";
    int logon_port = 18000;
    std::string game_host_override;
    int subserver_count = 2;
};

struct ScaleConfig
{
    int bot_count = 10;
    int max_concurrent_connections = 100;
    double ramp_up_per_second = 5.0;
    int connect_timeout_ms = 8000;
    int auth_timeout_ms = 15000;
    int enter_game_delay_ms = 250;
    int cleanup_wait_ms = 2000;
};

struct ReconnectConfig
{
    bool enabled = true;
    int max_attempts = 3;
    int base_delay_ms = 1000;
    int max_delay_ms = 15000;
};

struct AuthConfig
{
    std::string mode = "guest";
    int protocol = 228;
    std::string game_version = "5.62";
    int platform_id = 0;
    int guest_namespace = 19778;
};

struct OperationsConfig
{
    int movement_interval_min_ms = 1800;
    int movement_interval_max_ms = 3500;
    int global_movement_rate_per_second = 100;
    int chat_interval_min_ms = 8000;
    int chat_interval_max_ms = 15000;
    int global_chat_rate_per_second = 20;
    int ping_interval_ms = 5000;
    int max_join_requests_per_second = 50;
    std::vector<std::string> chat_templates;
};

struct AcceptanceConfig
{
    double min_connection_success_rate = 0.95;
    double min_auth_success_rate = 0.95;
    double min_world_join_success_rate = 0.95;
    double max_unexpected_disconnect_rate = 0.05;
    double max_p99_latency_ms = 500.0;
    double max_memory_growth_mb = 128.0;
    double min_test_duration_seconds = 3.0;
    bool warning_on_memory_growth = true;
};

struct LoadTestConfig
{
    std::vector<int> stages;
    int max_load = 100;
    int stage_duration_seconds = 20;
    double ramp_up_per_second = 5.0;
    bool auto_join_world = true;
    bool auto_movement = true;
    bool auto_chat = true;
    AcceptanceConfig acceptance;
};

struct DbProbeConfig
{
    bool enabled = true;
    std::string host = "127.0.0.1";
    int port = 3306;
    int interval_ms = 5000;
    bool mysql_enabled = false;
    std::string user;
    std::string password;
    std::string database;
};

struct MonitoringConfig
{
    std::vector<std::string> process_names;
    int sample_interval_ms = 1000;
    DbProbeConfig db_probe;
};

struct WorldSpec
{
    std::string name;
    double weight = 20.0;
    int max_players = 0;
    int full_cooldown_ms = 30000;
};

struct Settings
{
    TargetConfig target;
    ScaleConfig scale;
    ReconnectConfig reconnect;
    AuthConfig auth;
    OperationsConfig operations;
    LoadTestConfig load_test;
    MonitoringConfig monitoring;
    std::string log_dir = "logs";
    std::string report_dir = "reports";
    std::vector<WorldSpec> worlds;
    bool mysqlPasswordFromEnv = false;

    Settings();
    void Normalize();
    static Settings Load(const std::filesystem::path& configDir);
    bool Save(const std::filesystem::path& configDir) const;
    void ApplyEnvironmentOverrides();
    nlohmann::json ToJson(bool redactSecrets = false) const;
    static Settings FromJson(const nlohmann::json& j);
    std::string Summary() const;
};
}
