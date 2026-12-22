# GrowPlus MultiBot

Standalone Windows desktop application for controlled load testing, concurrency testing,
protocol compatibility testing, and stability analysis of GrowPlus game server
infrastructure (Master logon + multiple GameServer subservers).

The project is completely independent of the GrowPlus repository. It does not modify,
link against, or inject code into GrowPlus source, binaries, configuration, or databases.

## Features

- Independent ENet bot engine with sharded UDP client hosts (up to 4,000 ENet peers per
  host, no thread-per-bot architecture).
- Guest authentication using the server-supported `ltoken` / `loginInfo` protocol and
  welcome/transfer login handshakes.
- Weighted distribution of eligible bots across `START1`..`START5` with automatic
  world-full handling, cooldown, capacity learning, and redistribution.
- Valid protocol operations: `enter_game`, `join_request`, movement STATE packets,
  templated random chat with anti-spam pacing, and application-level ping/RTT.
- Bot lifecycle management: `Created`, `Connecting`, `Authenticating`, `Connected`,
  `JoiningWorld`, `InWorld`, `Disconnected`, `Reconnecting`, `Failed`, `Stopped`.
- Bounded reconnect attempts with exponential backoff and jitter, configurable connection
  ramp-up, maximum concurrent connections, and operation rate limits.
- Dark-themed Win32 dashboard: dashboard cards, live throughput chart, activity log,
  configuration editor, world statistics, staged load tests, server health, and reports.
- Ten main controls plus a global emergency STOP control:
  `START BOTS`, `STOP BOTS`, `JOIN WORLD`, `RANDOM MOVEMENT`, `RANDOM CHAT`,
  `STOP MOVEMENT`, `STOP CHAT`, `DISCONNECT ALL`, `CLEAR SESSION`, `EXPORT REPORT`.
- Staged load test runner (10, 50, 100, 250, 500, 1,000, 2,500, 5,000, 10,000 configured
  checkpoints) that advances only after explicit PASS acceptance/health checks.
- Metrics: total/active/connected/authenticated/in-world/failed/disconnected/reconnecting,
  connection rate, operation rate, average/P95/P99 latency, bytes/packets sent/received,
  per-world statistics, per-subserver observed health.
- Monitoring: local Windows process CPU/RAM/thread/handle/I/O telemetry for
  `Master.exe`/`Game.exe`, system CPU/RAM, bot-observed server health, read-only DB TCP
  probe with optional MySQL query latency/connection count, automatic bottleneck
  hypotheses with facts separated from hypotheses, explicit missing-instrumentation list.
- Automated JSON and CSV reports with PASS/WARNING/FAIL/INCONCLUSIVE results driven by
  configurable acceptance criteria and post-cleanup resource samples.

## Project Structure

```
MultiBot/
├─ README.md
├─ ARCHITECTURE.md
├─ BUILD.md
├─ CONFIG.md
├─ build.cmd
├─ src/
│  ├─ Core/            config, logging, encoding, evaluation, reports, platform paths
│  ├─ Networking/      ENet sharded client transport
│  ├─ Protocol/        packet codec, variant parser, protocol constants
│  ├─ Authentication/  guest identity + ltoken / login packet builders
│  ├─ Bot/             bot session state
│  ├─ BotManager/      engine loop, lifecycle, scheduler, world join, metrics, reports
│  ├─ WorldManager/    weighted world distribution, capacity/full tracking
│  ├─ LoadTesting/     staged load test plan controller
│  ├─ Monitoring/      Windows process/system metrics, DB probe, bottleneck analysis
│  ├─ Metrics/         latency histogram + metrics collector
│  └─ Diagnostics/     data-consistency observations/findings
├─ GUI/
│  ├─ GuiMain.cpp      Win32 window, input, edit fields, commands, timer
│  ├─ Views/           dashboard, config, worlds, load test, health, reports views
│  ├─ Components/      theme colors + GDI drawing helpers
│  ├─ ViewModels/      GUI state, field mappings, report cache
│  └─ Resources/
├─ config/
│  ├─ settings.json
│  └─ worlds.json
├─ third_party/
│  ├─ enet/            vendored ENet 1.3.18 (MIT) matching server wire behavior
│  └─ nlohmann/        nlohmann/json single-header library (MIT)
├─ tests/
│  ├─ test_protocol.cpp  unit tests (codec, guest auth, metrics, world distribution, reports)
│  └─ live_smoke.cpp     optional live end-to-end smoke test against a running server
├─ logs/
├─ reports/
└─ tools/
```

Binaries are produced under `bin/MultiBot.exe` and `tests/bin/*.exe`.

## Build

Requirements: Windows x64, Visual Studio 2022/2026 Build Tools with MSVC C++ workload
(`vswhere.exe` / `vcvars64.bat` / `cl.exe`). No CMake or external package manager is required.

```bat
cd MultiBot
build.cmd
```

Outputs:

- `bin/MultiBot.exe` — GUI application
- `tests/bin/test_protocol.exe` — unit tests
- `tests/bin/live_smoke.exe` — live smoke harness (if `tests/live_smoke.cpp` exists)

Run unit tests:

```bat
tests\bin\test_protocol.exe
```

See `BUILD.md` for details.

## GUI Usage

1. Launch `bin\MultiBot.exe`.
2. Open **Bot Configuration** and verify:
   - Target host and logon UDP port (default `127.0.0.1:18000`),
   - game host override (optional, useful when Master advertises a public IP but tests
     must connect through loopback),
   - number of bots / presets, max concurrent connections, ramp-up rate,
     reconnect policy, operation intervals/rate limits.
3. Press **SAVE & APPLY**.
4. Return to **Dashboard**.
5. Press **START BOTS**. Bots connect to Master, authenticate as guests, connect to the
   assigned GameServer, and enter the lobby.
6. Press **JOIN WORLD** to distribute eligible connected bots across `START1`..`START5`
   using the weights on the **Worlds** view. World-full responses are handled and bots
   are reassigned to eligible worlds.
7. Press **RANDOM MOVEMENT** and/or **RANDOM CHAT** for controlled in-world operations.
   Use `STOP MOVEMENT` / `STOP CHAT` to stop them immediately.
8. **STOP BOTS** stops new connections and gracefully disconnects all bots, then writes
   the final report automatically after the cleanup wait. **DISCONNECT ALL** drops all
   active bot connections and stops the campaign. **CLEAR SESSION** resets bot state and
   metrics once no bots are active.
9. **EXPORT REPORT** writes an interim report during a test or re-exports after completion.
10. The red **EMERGENCY STOP** button in the sidebar immediately cancels new connections,
    stops movement/chat/join campaigns, and initiates graceful disconnects.

### Staged Load Tests

Open **Load Test**, set max load, stage duration, ramp-up, acceptance criteria, and auto
action toggles, then press **START STAGED TEST**. Each stage (10, 50, 100, ... up to the
configured max load) runs for the stage duration and is evaluated against all configured
acceptance criteria. Only `PASS` advances to the next stage; `WARNING`, `FAIL`, or
`INCONCLUSIVE` halts the run and produces a report. 10,000 bots are never launched
automatically; the operator must configure and start the test explicitly.

### Controls / Feedback

Every action writes to the Live Activity log and updates the feedback line on the
Dashboard (plus engine feedback in the snapshot). The top bar shows the current phase,
test ID, and elapsed time. Stop/error conditions are surfaced with color-coded status
pills and the error summary in reports.

## Reports

Reports are written to `MultiBot/reports/` as:

- `<test-id>.json` — full structured report with configuration (secrets redacted),
  metrics, latencies, world statistics, error summary, memory trend, monitoring snapshots,
  bottlenecks (facts + hypotheses), stability findings, consistency findings,
  missing instrumentation, acceptance criteria, stage results, and overall result.
- `<test-id>.csv` — flat `Section,Key,Value` export of the summary, worlds, errors,
  criteria, bottlenecks, stability, consistency, missing instrumentation, and stages.

Overall result:

- **PASS** — all configured hard criteria passed and no consistency anomalies.
- **WARNING** — hard criteria passed but soft criteria/consistency warnings exist.
- **FAIL** — a hard criterion failed or emergency stop was used.
- **INCONCLUSIVE** — no connection attempts, insufficient duration, or no evaluable data.

## Safety & Independence

- MultiBot never modifies GrowPlus source, binaries, configuration, or database schema.
- Optional database telemetry is read-only (`SELECT 1`, `SHOW GLOBAL STATUS`) and disabled
  unless configured; credentials can be supplied via environment variables and are
  redacted from reports.
- Operations are bounded and rate-limited; movement/chat intervals are clamped to avoid
  abusing server anti-cheat/spam thresholds.
- No destructive database tests are performed.
- GrowPlus source files were not modified (confirmation recorded in final task results).

## Known Limitations

See `ARCHITECTURE.md` section 6. Key points:

- Current local `core/config.txt` enforces `enet_connections_per_ip=3`,
  `max_logins_per_ip_per_minute=5`, `enet_max_peers=250`, and
  `max_clients_per_world=60`. For loopback targets MultiBot spreads GameServer connections
  across distinct `127.x.y.z` loopback source addresses (3 peers per source) so local tests
  are not capped at 6 bots by that setting; for remote targets the operator must raise
  `enet_connections_per_ip`. MultiBot never changes server configuration.
- New guests can trigger the server's `Guest_<random>` duplicate-name retry loop
  (`action|logon_fail` from Master); MultiBot retries these transient failures up to 40
  times within the same logical auth attempt and reuses accounts via stable
  `authentication.guest_namespace`. Server-side world-join/server hangs are still reported
  as disconnects/timeouts and are not masked.
- 10,000 bots is an engine capability and has not been demonstrated against this server.
- Server-internal metrics (per-world population, queue depth, lock contention, remote
  CPU/RAM, cross-server latency) are not exposed by GrowPlus and are reported as
  unavailable/missing instrumentation.
- Movement operations have no per-operation ACK; movement latency is approximated from
  ENet reliable RTT and refund observations.
- Local process telemetry only covers processes matching `Master.exe`/`Game.exe` on the
  same Windows host.

## Verification Performed

- Unit tests (`tests/bin/test_protocol.exe`): all checks pass (base64/ltoken, guest
  identities, packet/variant codec, text actions, histogram, world distribution/re-target,
  config normalization/redaction, acceptance result evaluation, report JSON/CSV).
- Live smoke (`tests/bin/live_smoke.exe --bots 10 --seconds 4` against the running local
  Master on UDP 18000 and GameServer on UDP 18002): 10/10 first-try logical authentications,
  10/10 world joins distributed across `START1`..`START5`, chat echo 6/6, ping 24/24 and a
  PASS result (`GP-MB-20261219-210338-776`). Earlier 2-bot runs also produced PASS JSON/CSV
  reports. See final response for the latest verification record and remaining limitations.
