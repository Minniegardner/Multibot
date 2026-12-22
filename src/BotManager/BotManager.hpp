#pragma once

#include "../Core/Config.hpp"
#include "../Core/Evaluation.hpp"
#include "../Core/Report.hpp"
#include "../Core/Common.hpp"
#include "../Diagnostics/ConsistencyAnalyzer.hpp"
#include "../LoadTesting/LoadTestManager.hpp"
#include "../Metrics/MetricsCollector.hpp"
#include "../Monitoring/HealthMonitor.hpp"
#include "../Networking/ENetTransport.hpp"
#include "../Protocol/PacketCodec.hpp"
#include "../WorldManager/WorldManager.hpp"
#include "../Bot/BotSession.hpp"

#include <array>
#include <atomic>
#include <deque>
#include <mutex>
#include <thread>

namespace mb
{
struct SubserverSnapshot
{
    std::string endpoint;
    std::uint32_t liveAuthenticated = 0;
    std::uint64_t authSuccesses = 0;
    std::uint64_t authFailures = 0;
    std::uint64_t joinSuccesses = 0;
    std::uint64_t joinFailures = 0;
    std::uint64_t unexpectedDisconnects = 0;
};

struct UiSnapshot
{
    std::int64_t snapshotMs = 0;
    std::string phase = "Idle";
    std::string testId;
    std::string startTime;
    std::string endTime;
    std::int64_t testStartMs = 0;
    std::int64_t testEndMs = 0;
    double durationSeconds = 0.0;
    std::string feedback;
    std::string lastReportJson;
    std::string lastReportCsv;
    bool reportReady = false;
    bool reportPending = false;
    bool emergencyStopped = false;
    bool testActive = false;
    bool movementActive = false;
    bool chatActive = false;
    bool manualJoinActive = false;
    bool autoJoin = false;
    bool loadTestRunning = false;
    bool loadTestComplete = false;
    std::string targetEndpoint;

    std::uint32_t totalConfigured = 0;
    std::uint32_t active = 0;
    std::uint32_t connected = 0;
    std::uint32_t authenticated = 0;
    std::uint32_t inWorld = 0;
    std::uint32_t failed = 0;
    std::uint32_t disconnected = 0;
    std::uint32_t reconnecting = 0;
    std::uint32_t connecting = 0;
    std::uint32_t authenticating = 0;
    std::uint32_t joining = 0;
    std::array<std::uint32_t, 10> stateCounts{};

    MetricsTotals totals;
    MetricsLatencySnapshot latencies;
    double connectionsPerSecond = 0.0;
    double operationsPerSecond = 0.0;
    std::uint32_t peakConnected = 0;
    std::uint32_t peakAuthenticated = 0;
    std::uint32_t peakInWorld = 0;

    std::vector<WorldSnapshot> worlds;
    std::vector<SubserverSnapshot> subservers;
    std::map<std::string, std::uint64_t> errorSummary;
    std::vector<std::string> recentErrors;
    std::vector<Finding> findings;
    std::vector<std::string> consistencyFindings;
    std::vector<std::string> consistencyObservations;
    std::vector<std::string> stabilityFindings;
    std::vector<std::string> missingInstrumentation;
    std::vector<CriterionResult> criteria;
    TestResult overallResult = TestResult::INCONCLUSIVE;
    std::string resultReason;

    int loadStageIndex = -1;
    int loadStageTarget = 0;
    int loadStageElapsedMs = 0;
    int loadStageDurationMs = 0;
    std::vector<LoadStageSnapshot> loadStages;

    MonitoringSnapshot monitoring;
    MemoryTrend memory;
};

class BotManager
{
public:
    explicit BotManager(HealthMonitor* health);
    ~BotManager();

    void Start();
    void Shutdown();

    void SubmitStartBots(const Settings& settings);
    void SubmitStopBots();
    void EmergencyStop();
    void SubmitDisconnectAll();
    void SubmitClearSession();
    void SubmitJoinWorld();
    void SubmitStartMovement();
    void SubmitStopMovement();
    void SubmitStartChat();
    void SubmitStopChat();
    void SubmitApplyWorlds(const std::vector<WorldSpec>& worlds);
    void SubmitStartLoadTest(const Settings& settings);
    void SubmitStopLoadTest();
    void SubmitExportReport();

    UiSnapshot GetSnapshot() const;

private:
    enum class CommandType
    {
        StartBots,
        StopBots,
        DisconnectAll,
        ClearSession,
        JoinWorld,
        StartMovement,
        StopMovement,
        StartChat,
        StopChat,
        ApplyWorlds,
        StartLoadTest,
        StopLoadTest,
        ExportReport
    };

    struct Command
    {
        CommandType type = CommandType::StopBots;
        Settings settings;
        std::vector<WorldSpec> worlds;
    };

    struct SubserverRuntime
    {
        std::uint32_t liveAuthenticated = 0;
        std::uint64_t authSuccesses = 0;
        std::uint64_t authFailures = 0;
        std::uint64_t joinSuccesses = 0;
        std::uint64_t joinFailures = 0;
        std::uint64_t unexpectedDisconnects = 0;
    };

    struct JoinTask
    {
        std::uint32_t botId = 0;
        std::string world;
    };

    struct LiveCounts
    {
        std::uint32_t created = 0;
        std::uint32_t connecting = 0;
        std::uint32_t authenticating = 0;
        std::uint32_t connected = 0;
        std::uint32_t joining = 0;
        std::uint32_t inWorld = 0;
        std::uint32_t disconnected = 0;
        std::uint32_t reconnecting = 0;
        std::uint32_t failed = 0;
        std::uint32_t stopped = 0;
        std::uint32_t active = 0;
        std::uint32_t transportConnected = 0;
        std::uint32_t authenticated = 0;
        std::uint32_t worldJoined = 0;
    };

    void EnqueueCommand(Command&& cmd);
    void EngineLoop();
    void ProcessCommands();
    void ExecuteCommand(const Command& cmd);
    void RunScheduler(std::int64_t nowMs);

    void BeginTest(const Settings& settings, bool loadTest);
    void EnsureBotSessions(std::uint32_t target);
    void StartBotConnection(BotSession& bot, std::int64_t nowMs);
    void BeginConnect(BotSession& bot, ConnTarget target, const std::string& host, std::uint16_t port, std::int64_t nowMs);
    void DetachPeer(BotSession& bot, bool graceful);
    void SendText(BotSession& bot, int msgType, const std::string& text);
    void SendBinary(BotSession& bot, const std::vector<std::uint8_t>& bytes);

    void HandleEnetEvent(ENetEvent& event);
    void HandleConnect(BotSession& bot, std::int64_t nowMs);
    void HandleReceive(BotSession& bot, ENetPacket* packet, std::int64_t nowMs);
    void HandleDisconnect(BotSession& bot, std::int64_t nowMs);
    void HandleVariant(BotSession& bot, const ParsedPacket& packet, std::int64_t nowMs);
    void HandleTextPacket(BotSession& bot, const std::string& text, std::int64_t nowMs);
    void HandleGamePacket(BotSession& bot, const ParsedPacket& packet, std::int64_t nowMs);
    void HandleServerMessage(BotSession& bot, const std::string& message, std::int64_t nowMs);

    void HandleAuthAccepted(BotSession& bot, std::int64_t nowMs);
    void HandleAuthFailure(BotSession& bot, const std::string& reason, std::int64_t nowMs);
    void HandleConnectFailure(BotSession& bot, const std::string& reason, std::int64_t nowMs);
    void ScheduleAuthRetry(BotSession& bot, const std::string& reason, std::int64_t nowMs);
    void ScheduleReconnectOrFail(BotSession& bot, const std::string& reason, std::int64_t nowMs, BotState terminalState);
    void HandleRedirect(BotSession& bot, const std::vector<Variant>& variants, bool fromMaster, std::int64_t nowMs);
    void HandleSpawn(BotSession& bot, const std::string& spawnData, std::int64_t nowMs);
    void HandleSetPos(BotSession& bot, const std::vector<Variant>& variants, std::int64_t nowMs);
    void HandleTalkBubble(BotSession& bot, const std::vector<Variant>& variants, std::int64_t nowMs);

    void HandleJoinFailure(BotSession& bot, const std::string& reason, bool isFull, std::uint32_t capacity, std::int64_t nowMs);
    bool TryEnqueueJoinForBot(BotSession& bot, std::int64_t nowMs, const std::string& excludeWorld);
    void DispatchJoinQueue(std::int64_t nowMs);
    void DropJoinQueue();
    void ResetJoinCampaign(const std::string& feedbackPrefix);
    void ScheduleNextMove(BotSession& bot, std::int64_t nowMs, bool immediateSpread);
    void ScheduleNextChat(BotSession& bot, std::int64_t nowMs, bool immediateSpread);
    void TrySendMovement(BotSession& bot, std::int64_t nowMs);
    void TrySendChat(BotSession& bot, std::int64_t nowMs);
    void TrySendPing(BotSession& bot, std::int64_t nowMs);

    void RefreshRatesAndResources(std::int64_t nowMs);
    void MaybeEvaluateLoadStage(std::int64_t nowMs);
    void StopInternal(bool emergency, bool disconnectOnly);
    void FinalizeStop();
    void ClearSessionInternal();
    void ExportReportInternal();

    void PublishSnapshot(std::int64_t nowMs, bool force = false);
    LiveCounts ComputeLiveCounts() const;
    EvaluationInput BuildEvaluationInput(const MetricsTotals& totals, std::int64_t startMs, std::int64_t endMs, double durationSeconds,
        const LiveCounts& counts, bool worldJoinRequired, const MonitoringSnapshot& baseline, const MonitoringSnapshot& postCleanup) const;
    ReportData BuildReportData(std::int64_t nowMs, bool finalize);

    BotSession* FindBot(std::uint32_t id);
    BotSession* FindBotByPeer(ENetPeer* peer);
    const char* StateName(BotState state) const { return BotStateName(state); }
    std::string FeedbackString() const { return m_feedback; }
    void SetFeedback(const std::string& text);
    std::uint32_t RandomRange(std::uint32_t low, std::uint32_t high);
    std::string ChooseChatMessage(BotSession& bot);
    std::uint64_t NextNonce();
    SubserverRuntime& Subserver(const std::string& endpoint);
    void OnBotSessionClosedAccounting(BotSession& bot, bool countCancelledJoin);
    void UpdateTransportTotals();

    HealthMonitor* m_health = nullptr;
    ENetTransport m_net;
    mutable std::mutex m_cmdMutex;
    std::deque<Command> m_commands;
    std::atomic<bool> m_running{ false };
    std::atomic<bool> m_shutdownRequested{ false };
    std::atomic<bool> m_emergencyRequested{ false };
    std::thread m_thread;

    mutable std::mutex m_snapshotMutex;
    UiSnapshot m_snapshot;

    Settings m_settings;
    std::vector<BotSession> m_bots;
    std::uint32_t m_targetBotCount = 0;
    std::uint32_t m_testTotalBots = 0;
    std::uint32_t m_nextBotId = 1;
    std::size_t m_nextStartIndex = 0;
    double m_rampTokens = 0.0;
    std::int64_t m_lastRampMs = 0;
    double m_rampRate = 5.0;
    double m_moveTokens = 0.0;
    std::int64_t m_lastMoveTokenMs = 0;
    double m_chatTokens = 0.0;
    std::int64_t m_lastChatTokenMs = 0;
    double m_joinTokens = 0.0;
    std::int64_t m_lastJoinTokenMs = 0;
    bool m_movementActive = false;
    bool m_chatActive = false;
    bool m_manualJoinActive = false;
    bool m_autoJoin = false;
    bool m_testActive = false;
    bool m_loadTestRunning = false;
    bool m_loadTestComplete = false;
    bool m_stopPending = false;
    bool m_stopDisconnectOnly = false;
    bool m_emergencyStopped = false;
    std::int64_t m_stopDeadlineMs = 0;

    std::string m_phase = "Idle";
    std::string m_testId;
    std::string m_startTime;
    std::string m_endTime;
    std::int64_t m_testStartMs = 0;
    std::int64_t m_testEndMs = 0;
    std::string m_feedback = "Ready.";
    std::string m_lastReportJson;
    std::string m_lastReportCsv;
    bool m_reportReady = false;

    std::int64_t m_lastSchedulerMs = 0;
    std::int64_t m_lastTickMs = 0;
    double m_eventLoopMaxGapMs = 0.0;
    std::int64_t m_lastSnapshotMs = 0;
    std::int64_t m_lastRateMs = 0;
    std::int64_t m_lastResourceMs = 0;

    MetricsCollector m_metrics;
    WorldManager m_worlds;
    ConsistencyAnalyzer m_consistency;
    LoadTestManager m_loadTest;
    std::map<std::string, SubserverRuntime> m_subservers;
    std::deque<JoinTask> m_joinQueue;
    std::map<std::string, double> m_joinAssigned;
    std::size_t m_maxJoinQueueDepth = 0;
    std::size_t m_maxCommandQueueDepth = 0;
    static constexpr std::size_t kJoinQueueCapacity = 16384;
    static constexpr std::size_t kCommandQueueCapacity = 1024;

    std::uint64_t m_netBaselineBytesTx = 0;
    std::uint64_t m_netBaselineBytesRx = 0;
    std::uint64_t m_netBaselinePacketsTx = 0;
    std::uint64_t m_netBaselinePacketsRx = 0;
    std::uint64_t m_nonceCounter = 1;
    std::uint64_t m_rngState = 0x123456789ABCDEF0ull;
    std::uint32_t m_identityNamespace = 0;

    MonitoringSnapshot m_baselineMonitoring;
    MonitoringSnapshot m_latestMonitoring;
    MonitoringSnapshot m_postCleanupMonitoring;

    MetricsTotals m_stageStartTotals;
    std::uint32_t m_stagePeakConnected = 0;
    std::uint32_t m_stagePeakAuthenticated = 0;
    std::uint32_t m_stagePeakInWorld = 0;
    std::int64_t m_stageStartMs = 0;
    std::size_t m_stageConsistencyStart = 0;
    std::string m_stageStartTestId;

    int m_joinFailureLogCount = 0;
    std::string m_lastReportTestId;
};
}
