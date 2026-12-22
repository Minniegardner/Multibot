# Build Instructions

## Requirements

- Windows x64
- Visual Studio with MSVC C++ toolchain (the existing environment uses Visual Studio 18
  Community, MSVC 14.52, Windows SDK 10.0.26100.0).
- `vswhere.exe` (Visual Studio Installer) or the default VS 18 path.

No CMake, Python, Qt, or external runtime is required. ENet and nlohmann/json are vendored
in `third_party/`.

## Automated build

From `MultiBot/`:

```bat
build.cmd
```

The script:

1. Locates `vcvars64.bat` via `vswhere.exe` (fallback: `Program Files\Microsoft Visual
   Studio\18\Community\VC\Auxiliary\Build\vcvars64.bat`).
2. Compiles ENet C sources (`third_party/enet/src`, excluding `unix.c`) with `/MD`.
3. Compiles core modules into `.build/obj/core`.
4. Compiles GUI modules into `.build/obj/gui` and links `bin/MultiBot.exe` as a Windows
   subsystem application.
5. Compiles and links `tests/bin/test_protocol.exe`.
6. If `tests/live_smoke.cpp` exists, compiles and links `tests/bin/live_smoke.exe`.

Linked system libraries: `ws2_32`, `winmm`, `user32`, `gdi32`, `shell32`, `advapi32`,
`psapi`, `dwmapi`, `comctl32`.

## Manual build (Developer Command Prompt)

```bat
call "C:\Program Files\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars64.bat"
cd /d C:\Users\Administrator\Downloads\GrowPlus\MultiBot
build.cmd
```

The build script itself sets include paths:

- `-I third_party` for `nlohmann/json.hpp`
- `-I third_party/enet/include` for ENet

Common flags: `/std:c++20 /EHsc /O2 /MD /utf-8 /W3 /D_CRT_SECURE_NO_WARNINGS
/DWIN32_LEAN_AND_MEAN /DNOMINMAX`.

## Tests

```bat
tests\bin\test_protocol.exe
```

The unit test executable is self-contained and does not require a running server.

Optional live smoke (requires a running GrowPlus Master/GameServer and appropriate DB):

```bat
tests\bin\live_smoke.exe --bots 2 --seconds 8 --host 127.0.0.1 --port 18000
```

Options: `--bots N`, `--seconds S`, `--host H`, `--port P`, `--emergency`, `--no-ops`,
`--no-join`.

The live smoke uses deterministic guest identities `M00001`..`M0000N` derived from
`authentication.guest_namespace`; repeated runs reuse the same server-side guest accounts.

## Runtime Layout

Run `bin\MultiBot.exe` from anywhere; the application resolves the project root by walking
up from the executable path until `config/settings.json` is found. Config, logs, and reports
are stored relative to the project root:

- `config/settings.json`
- `config/worlds.json`
- `logs/multibot.log`
- `reports/<test-id>.json` and `.csv`

## Optional MySQL Probe

The DB probe only performs read-only queries (`SELECT 1`,
`SHOW GLOBAL STATUS LIKE 'Threads_connected'`) when enabled. It loads `libmysql.dll`
dynamically:

- search order: `libmysql.dll` in normal DLL search path (including the executable
  directory), then `<root>/third_party/mysql/libmysql.dll`, then `<root>/bin/libmysql.dll`.
- Dependencies of the MySQL client DLL (e.g. `libssl-3-x64.dll`, `libcrypto-3-x64.dll`,
  `jemalloc.dll`) must be available on the DLL search path if MySQL mode is enabled.
- If the DLL or credentials are missing, MultiBot reports query latency/connection count as
  unavailable while still reporting TCP connect latency.

Credentials can be supplied via environment variables (see `CONFIG.md`) and are never
written back to `settings.json` when sourced from the environment; reports redact the
password field.
