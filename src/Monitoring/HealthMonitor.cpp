#include "HealthMonitor.hpp"

#include "../Core/Logger.hpp"

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <tlhelp32.h>
#include <psapi.h>
#include <wincrypt.h>
#endif

namespace mb
{
namespace
{
#ifdef _WIN32
std::string WideToUtf8(const wchar_t* wide)
{
    if (!wide) return {};
    int size = WideCharToMultiByte(CP_UTF8, 0, wide, -1, nullptr, 0, nullptr, nullptr);
    if (size <= 1) return {};
    std::string out(static_cast<std::size_t>(size - 1), '\0');
    WideCharToMultiByte(CP_UTF8, 0, wide, -1, out.data(), size - 1, nullptr, nullptr);
    return out;
}

std::string LastSocketError()
{
    return "WSA error " + std::to_string(WSAGetLastError());
}

void EnsureWinsock()
{
    static bool initialized = false;
    if (!initialized)
    {
        WSADATA data{};
        WSAStartup(MAKEWORD(2, 2), &data);
        initialized = true;
    }
}

bool ParseHostIpv4(const std::string& host, in_addr& out)
{
    if (inet_pton(AF_INET, host.c_str(), &out) == 1) return true;
    addrinfo hints{};
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;
    addrinfo* result = nullptr;
    if (getaddrinfo(host.c_str(), nullptr, &hints, &result) != 0 || !result) return false;
    out = reinterpret_cast<sockaddr_in*>(result->ai_addr)->sin_addr;
    freeaddrinfo(result);
    return true;
}

struct TcpProbeResult
{
    bool reachable = false;
    double elapsedMs = 0.0;
    std::string error;
};

TcpProbeResult TcpConnectProbe(const std::string& host, int port, int timeoutMs)
{
    TcpProbeResult result;
    EnsureWinsock();
    in_addr addr{};
    if (!ParseHostIpv4(host, addr))
    {
        result.error = "dns error";
        return result;
    }
    SOCKET sock = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (sock == INVALID_SOCKET)
    {
        result.error = LastSocketError();
        return result;
    }
    u_long nonblocking = 1;
    ioctlsocket(sock, FIONBIO, &nonblocking);
    sockaddr_in sa{};
    sa.sin_family = AF_INET;
    sa.sin_port = htons(static_cast<u_short>(port));
    sa.sin_addr = addr;
    auto start = SteadyClock::now();
    int rc = connect(sock, reinterpret_cast<sockaddr*>(&sa), sizeof(sa));
    if (rc == 0)
    {
        result.reachable = true;
    }
    else
    {
        int err = WSAGetLastError();
        if (err == WSAEWOULDBLOCK || err == WSAEINPROGRESS)
        {
            fd_set writeSet;
            fd_set exceptSet;
            FD_ZERO(&writeSet);
            FD_ZERO(&exceptSet);
            FD_SET(sock, &writeSet);
            FD_SET(sock, &exceptSet);
            timeval tv{};
            tv.tv_sec = timeoutMs / 1000;
            tv.tv_usec = (timeoutMs % 1000) * 1000;
            int sel = select(0, nullptr, &writeSet, &exceptSet, &tv);
            if (sel > 0 && FD_ISSET(sock, &writeSet))
            {
                int soError = 0;
                int len = sizeof(soError);
                getsockopt(sock, SOL_SOCKET, SO_ERROR, reinterpret_cast<char*>(&soError), &len);
                if (soError == 0) result.reachable = true;
                else result.error = "connect error " + std::to_string(soError);
            }
            else if (sel == 0)
            {
                result.error = "timeout";
            }
            else
            {
                result.error = "select failed";
            }
        }
        else
        {
            result.error = "connect error " + std::to_string(err);
        }
    }
    result.elapsedMs = std::chrono::duration<double, std::milli>(SteadyClock::now() - start).count();
    closesocket(sock);
    if (!result.reachable && result.error.empty()) result.error = "unreachable";
    return result;
}
#endif

struct MysqlApi
{
    HMODULE module = nullptr;
    void* (*init)(void*) = nullptr;
    int (*options)(void*, int, const void*) = nullptr;
    void* (*realConnect)(void*, const char*, const char*, const char*, const char*, unsigned int, const char*, unsigned long) = nullptr;
    int (*query)(void*, const char*) = nullptr;
    void* (*storeResult)(void*) = nullptr;
    char** (*fetchRow)(void*) = nullptr;
    unsigned int (*numFields)(void*) = nullptr;
    void (*freeResult)(void*) = nullptr;
    void (*close)(void*) = nullptr;
    const char* (*error)(void*) = nullptr;
    bool attempted = false;
    bool loaded = false;
    std::string loadError;

    bool Load()
    {
        if (loaded) return true;
        if (attempted) return false;
        attempted = true;
#ifdef _WIN32
        module = LoadLibraryW(L"libmysql.dll");
        if (!module)
        {
            auto local = AppRoot() / "third_party" / "mysql" / "libmysql.dll";
            if (std::filesystem::exists(local)) module = LoadLibraryW(local.wstring().c_str());
        }
        if (!module)
        {
            auto local = AppRoot() / "bin" / "libmysql.dll";
            if (std::filesystem::exists(local)) module = LoadLibraryW(local.wstring().c_str());
        }
        if (!module)
        {
            loadError = "libmysql.dll not found";
            return false;
        }
        init = reinterpret_cast<decltype(init)>(GetProcAddress(module, "mysql_init"));
        options = reinterpret_cast<decltype(options)>(GetProcAddress(module, "mysql_options"));
        realConnect = reinterpret_cast<decltype(realConnect)>(GetProcAddress(module, "mysql_real_connect"));
        query = reinterpret_cast<decltype(query)>(GetProcAddress(module, "mysql_query"));
        storeResult = reinterpret_cast<decltype(storeResult)>(GetProcAddress(module, "mysql_store_result"));
        fetchRow = reinterpret_cast<decltype(fetchRow)>(GetProcAddress(module, "mysql_fetch_row"));
        numFields = reinterpret_cast<decltype(numFields)>(GetProcAddress(module, "mysql_num_fields"));
        freeResult = reinterpret_cast<decltype(freeResult)>(GetProcAddress(module, "mysql_free_result"));
        close = reinterpret_cast<decltype(close)>(GetProcAddress(module, "mysql_close"));
        error = reinterpret_cast<decltype(error)>(GetProcAddress(module, "mysql_error"));
        if (!init || !options || !realConnect || !query || !storeResult || !fetchRow || !freeResult || !close || !error)
        {
            loadError = "libmysql.dll missing required symbols";
            return false;
        }
        loaded = true;
        return true;
#else
        loadError = "MySQL C API probe is Windows-only";
        return false;
#endif
    }
};

MysqlApi& GetMysqlApi()
{
    static MysqlApi api;
    return api;
}
}

HealthMonitor::HealthMonitor()
{
#ifdef _WIN32
    SYSTEM_INFO info{};
    GetSystemInfo(&info);
    m_processorCount = std::max(1u, static_cast<std::uint32_t>(info.dwNumberOfProcessors));
#endif
    m_snapshot.missingInstrumentation.push_back("Per-world server population is inferred from bot observations; GrowPlus exposes no client-facing monitoring API.");
    m_snapshot.missingInstrumentation.push_back("Lock contention, internal server queues, per-subsystem CPU and cross-server link latency are not exposed and are not measured.");
}

HealthMonitor::~HealthMonitor()
{
    Stop();
}

void HealthMonitor::Start(const MonitoringConfig& config)
{
    if (m_running.exchange(true)) return;
    {
        std::lock_guard lock(m_configMutex);
        m_config = config;
    }
    m_thread = std::thread([this]() { Run(); });
}

void HealthMonitor::Stop()
{
    if (!m_running.exchange(false)) return;
    if (m_thread.joinable()) m_thread.join();
}

void HealthMonitor::UpdateConfig(const MonitoringConfig& config)
{
    std::lock_guard lock(m_configMutex);
    m_config = config;
}

void HealthMonitor::Run()
{
    while (m_running.load())
    {
        SampleNow();
        int interval = 1000;
        {
            std::lock_guard lock(m_configMutex);
            interval = std::clamp(m_config.sample_interval_ms, 250, 60000);
        }
        for (int slept = 0; slept < interval && m_running.load(); slept += 50)
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }
}

MonitoringSnapshot HealthMonitor::GetSnapshot() const
{
    std::lock_guard lock(m_snapshotMutex);
    return m_snapshot;
}

std::vector<HealthSample> HealthMonitor::GetHistory() const
{
    std::lock_guard lock(m_snapshotMutex);
    return m_history;
}

void HealthMonitor::ClearHistory()
{
    std::lock_guard lock(m_snapshotMutex);
    m_history.clear();
}

void HealthMonitor::PopulateMissing(MonitoringSnapshot& snapshot) const
{
    snapshot.missingInstrumentation.clear();
    if (!snapshot.localServerInstrumented)
        snapshot.missingInstrumentation.push_back("Server CPU/RAM/thread/handle metrics unavailable: no local server process matched the configured process names.");
    if (!snapshot.db.enabled)
        snapshot.missingInstrumentation.push_back("Database metrics unavailable: db_probe is disabled.");
    else if (!snapshot.db.mysqlReachable)
        snapshot.missingInstrumentation.push_back("Database query latency and connection count unavailable: MySQL probe not configured, unreachable, or libmysql.dll missing (TCP connect latency only).");
    snapshot.missingInstrumentation.push_back("Per-world server population is inferred from bot observations; GrowPlus exposes no client-facing monitoring API.");
    snapshot.missingInstrumentation.push_back("Lock contention, internal server queues, per-subsystem CPU and cross-server link latency are not exposed and are not measured.");
}

void HealthMonitor::SampleNow()
{
    std::lock_guard sampleLock(m_sampleMutex);
    MonitoringSnapshot snapshot;
    snapshot.timeMs = NowMs();

#ifdef _WIN32
    FILETIME idleTime{}, kernelTime{}, userTime{};
    std::uint64_t systemKernelDelta = 0;
    std::uint64_t systemUserDelta = 0;
    double systemCpu = 0.0;
    if (GetSystemTimes(&idleTime, &kernelTime, &userTime))
    {
        auto toU64 = [](const FILETIME& ft) -> std::uint64_t
        {
            return (static_cast<std::uint64_t>(ft.dwHighDateTime) << 32) | ft.dwLowDateTime;
        };
        std::uint64_t idle = toU64(idleTime);
        std::uint64_t kernel = toU64(kernelTime);
        std::uint64_t user = toU64(userTime);
        if (m_prevSystemSampleMs > 0)
        {
            std::uint64_t dIdle = idle - m_prevSystemIdle;
            systemKernelDelta = kernel - m_prevSystemKernel;
            systemUserDelta = user - m_prevSystemUser;
            std::uint64_t total = systemKernelDelta + systemUserDelta;
            if (total > 0)
            {
                double busy = static_cast<double>(total > dIdle ? total - dIdle : 0);
                systemCpu = busy * 100.0 / static_cast<double>(total);
            }
        }
        m_prevSystemIdle = idle;
        m_prevSystemKernel = kernel;
        m_prevSystemUser = user;
        m_prevSystemSampleMs = snapshot.timeMs;
    }
    snapshot.system.cpuPercent = systemCpu;

    MEMORYSTATUSEX mem{};
    mem.dwLength = sizeof(mem);
    if (GlobalMemoryStatusEx(&mem))
    {
        snapshot.system.valid = true;
        snapshot.system.memoryTotalMb = static_cast<double>(mem.ullTotalPhys) / (1024.0 * 1024.0);
        snapshot.system.memoryUsedMb = static_cast<double>(mem.ullTotalPhys - mem.ullAvailPhys) / (1024.0 * 1024.0);
        snapshot.system.memoryUsedPercent = snapshot.system.memoryTotalMb > 0.0 ? snapshot.system.memoryUsedMb * 100.0 / snapshot.system.memoryTotalMb : 0.0;
    }

    MonitoringConfig config;
    {
        std::lock_guard lock(m_configMutex);
        config = m_config;
    }
    std::vector<std::string> lowerNames;
    for (const auto& name : config.process_names) lowerNames.push_back(ToLower(name));
    DWORD selfPid = GetCurrentProcessId();
    std::unordered_map<std::uint32_t, std::pair<std::uint64_t, std::uint64_t>> nextPrev;
    std::uint32_t totalProcCount = 0;
    std::uint32_t totalThreadCount = 0;

    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap != INVALID_HANDLE_VALUE)
    {
        PROCESSENTRY32W pe{};
        pe.dwSize = sizeof(pe);
        if (Process32FirstW(snap, &pe))
        {
            do
            {
                totalProcCount++;
                totalThreadCount += pe.cntThreads;
                std::string exeName = WideToUtf8(pe.szExeFile);
                std::string lowerExe = ToLower(exeName);
                bool isSelf = pe.th32ProcessID == selfPid;
                bool matched = isSelf;
                if (!matched)
                {
                    for (const auto& n : lowerNames)
                    {
                        if (lowerExe == n) { matched = true; break; }
                    }
                }
                if (!matched) continue;
                ProcessMetrics pm;
                pm.pid = pe.th32ProcessID;
                pm.name = exeName;
                pm.threads = pe.cntThreads;
                HANDLE proc = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION | PROCESS_VM_READ, FALSE, pe.th32ProcessID);
                if (!proc) proc = OpenProcess(PROCESS_QUERY_INFORMATION | PROCESS_VM_READ, FALSE, pe.th32ProcessID);
                if (proc)
                {
                    pm.accessible = true;
                    FILETIME creation{}, exitTime{}, procKernel{}, procUser{};
                    if (GetProcessTimes(proc, &creation, &exitTime, &procKernel, &procUser))
                    {
                        auto toU64 = [](const FILETIME& ft) -> std::uint64_t
                        {
                            return (static_cast<std::uint64_t>(ft.dwHighDateTime) << 32) | ft.dwLowDateTime;
                        };
                        std::uint64_t k = toU64(procKernel);
                        std::uint64_t u = toU64(procUser);
                        nextPrev[pm.pid] = { k, u };
                        auto it = m_prevProcTimes.find(pm.pid);
                        if (it != m_prevProcTimes.end())
                        {
                            std::uint64_t prev = it->second.first + it->second.second;
                            std::uint64_t cur = k + u;
                            std::uint64_t totalDelta = systemKernelDelta + systemUserDelta;
                            if (cur > prev && totalDelta > 0)
                            {
                                double cpu = static_cast<double>(cur - prev) * 100.0 / static_cast<double>(totalDelta);
                                pm.cpuPercent = std::clamp(cpu, 0.0, 100.0);
                            }
                        }
                    }
                    PROCESS_MEMORY_COUNTERS_EX pmc{};
                    pmc.cb = sizeof(pmc);
                    if (GetProcessMemoryInfo(proc, reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&pmc), sizeof(pmc)))
                    {
                        pm.workingSetMb = static_cast<double>(pmc.WorkingSetSize) / (1024.0 * 1024.0);
                        pm.privateMb = static_cast<double>(pmc.PrivateUsage) / (1024.0 * 1024.0);
                    }
                    DWORD handles = 0;
                    if (GetProcessHandleCount(proc, &handles)) pm.handles = handles;
                    IO_COUNTERS io{};
                    if (GetProcessIoCounters(proc, &io))
                    {
                        pm.ioReadMb = static_cast<double>(io.ReadTransferCount) / (1024.0 * 1024.0);
                        pm.ioWriteMb = static_cast<double>(io.WriteTransferCount) / (1024.0 * 1024.0);
                    }
                    CloseHandle(proc);
                }
                if (isSelf)
                {
                    snapshot.app = pm;
                }
                else
                {
                    snapshot.processes.push_back(pm);
                    snapshot.totalServerCpuPercent += pm.cpuPercent;
                    snapshot.totalServerMemoryMb += pm.workingSetMb;
                    snapshot.totalServerThreads += pm.threads;
                    snapshot.totalServerHandles += pm.handles;
                }
            } while (Process32NextW(snap, &pe));
        }
        CloseHandle(snap);
    }
    m_prevProcTimes = std::move(nextPrev);
    snapshot.localServerInstrumented = !snapshot.processes.empty();
    snapshot.system.processCount = totalProcCount;
    snapshot.system.threadCount = totalThreadCount;
#endif

    snapshot.db = ProbeDatabase(snapshot.timeMs);
    PopulateMissing(snapshot);
    {
        std::lock_guard lock(m_snapshotMutex);
        m_snapshot = snapshot;
        HealthSample sample;
        sample.timeMs = snapshot.timeMs;
        sample.systemCpuPercent = snapshot.system.cpuPercent;
        sample.systemMemoryUsedMb = snapshot.system.memoryUsedMb;
        sample.appCpuPercent = snapshot.app.cpuPercent;
        sample.appMemoryMb = snapshot.app.workingSetMb;
        sample.appThreads = snapshot.app.threads;
        sample.appHandles = snapshot.app.handles;
        sample.serverCpuPercent = snapshot.totalServerCpuPercent;
        sample.serverMemoryMb = snapshot.totalServerMemoryMb;
        sample.serverThreads = snapshot.totalServerThreads;
        sample.serverHandles = snapshot.totalServerHandles;
        sample.serverInstrumented = snapshot.localServerInstrumented;
        sample.dbReachable = snapshot.db.tcpReachable;
        sample.dbTcpMs = snapshot.db.tcpConnectMs;
        sample.dbQueryMs = snapshot.db.mysqlQueryMs;
        sample.dbConnections = snapshot.db.mysqlConnections;
        m_history.push_back(sample);
        if (m_history.size() > 7200) m_history.erase(m_history.begin(), m_history.begin() + 3600);
    }
}

DbProbeMetrics HealthMonitor::ProbeDatabase(std::int64_t nowMs)
{
    MonitoringConfig config;
    {
        std::lock_guard lock(m_configMutex);
        config = m_config;
    }
    DbProbeMetrics metrics;
    metrics.enabled = config.db_probe.enabled;
    if (!metrics.enabled)
    {
        metrics.mysqlStatus = "disabled";
        return metrics;
    }
    if (m_lastDbProbeMs > 0 && nowMs - m_lastDbProbeMs < config.db_probe.interval_ms && m_lastDbProbe.enabled)
    {
        metrics = m_lastDbProbe;
        metrics.tcpError = m_lastDbProbe.tcpError;
        return metrics;
    }
    metrics.lastProbeMs = nowMs;
#ifdef _WIN32
    auto tcp = TcpConnectProbe(config.db_probe.host, config.db_probe.port, 900);
    metrics.tcpReachable = tcp.reachable;
    metrics.tcpConnectMs = tcp.elapsedMs;
    metrics.tcpError = tcp.error;
    metrics.mysqlConfigured = config.db_probe.mysql_enabled && !config.db_probe.user.empty();
    if (config.db_probe.mysql_enabled)
    {
        auto& api = GetMysqlApi();
        if (!api.Load())
        {
            metrics.mysqlStatus = api.loadError;
        }
        else if (!tcp.reachable)
        {
            metrics.mysqlStatus = "TCP unreachable";
        }
        else
        {
            void* conn = api.init(nullptr);
            if (!conn)
            {
                metrics.mysqlStatus = "mysql_init failed";
            }
            else
            {
                int connectTimeout = 2;
                int readTimeout = 2;
                int writeTimeout = 2;
                api.options(conn, 0, &connectTimeout);
                api.options(conn, 11, &readTimeout);
                api.options(conn, 12, &writeTimeout);
                const char* dbName = config.db_probe.database.empty() ? nullptr : config.db_probe.database.c_str();
                auto start = SteadyClock::now();
                void* ok = api.realConnect(conn, config.db_probe.host.c_str(), config.db_probe.user.c_str(),
                    config.db_probe.password.c_str(), dbName, static_cast<unsigned int>(config.db_probe.port), nullptr, 0);
                if (!ok)
                {
                    metrics.mysqlStatus = std::string("connect failed: ") + (api.error(conn) ? api.error(conn) : "unknown");
                }
                else
                {
                    metrics.mysqlReachable = true;
                    auto qStart = SteadyClock::now();
                    if (api.query(conn, "SELECT 1") == 0)
                    {
                        void* res = api.storeResult(conn);
                        if (res)
                        {
                            api.fetchRow(res);
                            api.freeResult(res);
                        }
                        metrics.mysqlQueryMs = std::chrono::duration<double, std::milli>(SteadyClock::now() - qStart).count();
                    }
                    if (api.query(conn, "SHOW GLOBAL STATUS LIKE 'Threads_connected'") == 0)
                    {
                        void* res = api.storeResult(conn);
                        if (res)
                        {
                            char** row = api.fetchRow(res);
                            if (row && row[1])
                            {
                                int count = std::atoi(row[1]);
                                metrics.mysqlConnections = std::max(0, count - 1);
                            }
                            api.freeResult(res);
                        }
                    }
                    metrics.mysqlStatus = "ok";
                }
                api.close(conn);
            }
        }
    }
    else
    {
        metrics.mysqlStatus = "MySQL query probe disabled (TCP connect latency only)";
    }
#else
    metrics.tcpError = "Windows-only probe";
#endif
    m_lastDbProbe = metrics;
    m_lastDbProbeMs = nowMs;
    return metrics;
}
}
