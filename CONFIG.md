# Configuration Reference

Configuration lives in `MultiBot/config/`:

- `settings.json` — application, target, scale, reconnect, authentication, operations,
  load-test acceptance criteria, monitoring and storage paths.
- `worlds.json` — designated world list (`START1`..`START5`), weights, optional per-world
  `max_players` override, and full-response cooldown.

## settings.json

### target

| Key | Default | Meaning |
|---|---|---|
| `host` | `127.0.0.1` | Master logon host (UDP) |
| `logon_port` | `18000` | Master logon UDP port |
| `game_host_override` | `""` | Optional host used instead of the IP sent in `OnSendToServer` (useful for loopback/NAT tests) |
| `subserver_count` | `2` | Expected number of active GameServer subservers (informational / distribution planning) |

### scale

| Key | Default | Range / clamp | Meaning |
|---|---|---|---|
| `bot_count` | `10` | 1..10000 | Configured bots for manual START BOTS |
| `max_concurrent_connections` | `100` | 1..10000 | Maximum simultaneous ENet peers / in-flight bots |
| `ramp_up_per_second` | `5.0` | 0.1..10000 | Connection ramp token rate |
| `connect_timeout_ms` | `8000` | 1000..120000 | ENet/connect timeout |
| `auth_timeout_ms` | `15000` | 1000..120000 | Master/Game authentication timeout |
| `enter_game_delay_ms` | `250` | 0..5000 | Delay after accept-logon before `action\|enter_game` |
| `cleanup_wait_ms` | `2000` | 0..30000 | Wait before post-cleanup sampling/report |

Presets in the GUI: 10, 100, 500, 1000, 5000, 10000. Presets do not start bots; the
operator must press START BOTS or START STAGED TEST.

### reconnect

| Key | Default | Meaning |
|---|---|---|
| `enabled` | `true` | Enable bounded reconnect policy |
| `max_attempts` | `3` | Maximum reconnect attempts per bot during a test |
| `base_delay_ms` | `1000` | First backoff delay |
| `max_delay_ms` | `15000` | Backoff cap |

Backoff is exponential with a small jitter and is bounded by `max_attempts`.

### authentication

| Key | Default | Meaning |
|---|---|---|
| `mode` | `guest` | Guest authentication mode supported by the server |
| `protocol` | `228` | Protocol field sent in login packets (server requires >= `ClientProtocol`) |
| `game_version` | `5.62` | `game_version` field |
| `platform_id` | `0` | Platform ID (0 = Windows; iOS uses 1, Android 4, etc.) |
| `guest_namespace` | `19778` | 0..65535. Stable MAC/RID namespace for guest identities; keep it fixed to reuse the same guest accounts across runs |

Guest identity per bot is generated deterministically from bot ID and `guest_namespace`
(`M00001`, MAC `02:42:<namespace hi>:<namespace lo>:<bot hi>:<bot lo>`, unique RID).
Guest tokens use the server-supported `ltoken` + `loginInfo` format.

### operations

| Key | Default | Clamp | Meaning |
|---|---|---|---|
| `movement_interval_min_ms` | `1800` | >= 1200 | Minimum per-bot movement interval |
| `movement_interval_max_ms` | `3500` | >= min | Maximum per-bot movement interval (random) |
| `global_movement_rate_per_second` | `100` | >= 1 | Global movement token bucket rate |
| `chat_interval_min_ms` | `8000` | >= 6000 | Minimum per-bot chat interval |
| `chat_interval_max_ms` | `15000` | >= min | Maximum per-bot chat interval (random) |
| `global_chat_rate_per_second` | `20` | >= 1 | Global chat token bucket rate |
| `ping_interval_ms` | `5000` | 1000..60000 | In-world ping interval |
| `max_join_requests_per_second` | `50` | >= 1 | World join dispatch token bucket rate |
| `chat_templates` | 5 templates | non-empty | Templates with `{name}` and `{nonce}` placeholders |

Movement and chat floors avoid server anti-cheat (move rate limits) and spam detection.

### load_test

| Key | Default | Meaning |
|---|---|---|
| `stages` | `[10,50,100,250,500,1000,2500,5000,10000]` | Candidate stage bot counts |
| `max_load` | `100` | Operator-configured maximum load ceiling |
| `stage_duration_seconds` | `20` | Duration per stage before evaluation |
| `ramp_up_per_second` | `5.0` | Ramp rate used during staged tests |
| `auto_join_world` | `true` | Automatically issue JOIN WORLD for eligible bots during staged tests |
| `auto_movement` | `true` | Automatically enable movement during staged tests |
| `auto_chat` | `true` | Automatically enable chat during staged tests |
| `acceptance.min_connection_success_rate` | `0.95` | Hard criterion |
| `acceptance.min_auth_success_rate` | `0.95` | Hard criterion |
| `acceptance.min_world_join_success_rate` | `0.95` | Hard criterion (if world joins required/attempted) |
| `acceptance.max_unexpected_disconnect_rate` | `0.05` | Hard criterion |
| `acceptance.max_p99_latency_ms` | `500` | Hard criterion when latency samples exist |
| `acceptance.max_memory_growth_mb` | `128` | Soft warning criterion (or hard if configured) |
| `acceptance.min_test_duration_seconds` | `3` | Below this duration result is INCONCLUSIVE unless hard failure |
| `acceptance.warning_on_memory_growth` | `true` | Marks memory growth criterion soft |

### monitoring

| Key | Default | Meaning |
|---|---|---|
| `process_names` | `["Master.exe","Game.exe"]` | Local process names matched for Windows telemetry |
| `sample_interval_ms` | `1000` | Monitoring thread cadence |
| `db_probe.enabled` | `true` | Enable DB probe |
| `db_probe.host` | `127.0.0.1` | Database host |
| `db_probe.port` | `3306` | Database port |
| `db_probe.interval_ms` | `5000` | Database probe cadence |
| `db_probe.mysql_enabled` | `false` | Enable optional MySQL query probe |
| `db_probe.user` | `""` | MySQL user (query probe only; leave empty to use env) |
| `db_probe.password` | `""` | MySQL password (redacted in reports; not serialized if env-sourced) |
| `db_probe.database` | `""` | Optional database name |

The MySQL probe runs only read-only statements (`SELECT 1`,
`SHOW GLOBAL STATUS LIKE 'Threads_connected'`).

### storage

`log_dir` (default `logs`) and `report_dir` (default `reports`) are resolved relative to
the MultiBot root directory.

## worlds.json

```json
{
  "worlds": [
    { "name": "START1", "weight": 20.0, "max_players": 0, "full_cooldown_ms": 30000 }
  ]
}
```

- `weight` — relative distribution weight. Target count = `round(totalBots * weight / sumWeights)`.
- `max_players` — optional known capacity override; `0` means learn from server world-full
  responses and do not assume a fixed value.
- `full_cooldown_ms` — how long a world stays marked full after a world-full response.

World-full responses also update observed capacity (`already has N people`). Queued bots
are reassigned to other eligible designated worlds; full worlds are not hammered during
cooldown.

## Environment Overrides

These override values at load time without editing files:

| Variable | Overrides |
|---|---|
| `MULTIBOT_TARGET_HOST` | `target.host` |
| `MULTIBOT_TARGET_PORT` | `target.logon_port` |
| `MULTIBOT_BOT_COUNT` | `scale.bot_count` |
| `MULTIBOT_DB_HOST` | `monitoring.db_probe.host` |
| `MULTIBOT_MYSQL_ENABLED` | `monitoring.db_probe.mysql_enabled` (`1`/`true`) |
| `MULTIBOT_MYSQL_USER` | MySQL user |
| `MULTIBOT_MYSQL_PASSWORD` | MySQL password (not written back to settings) |
| `MULTIBOT_MYSQL_DATABASE` | MySQL database |

Reports always redact `monitoring.db_probe.password` as `"***"`.
