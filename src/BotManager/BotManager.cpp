#include "BotManager.hpp"

#include "../Core/Logger.hpp"

#include <cstring>

namespace mb
{
namespace
{
MetricsTotals SubtractTotals(const MetricsTotals& a, const MetricsTotals& b)
{
    MetricsTotals d;
    d.connectionAttempts = a.connectionAttempts >= b.connectionAttempts ? a.connectionAttempts - b.connectionAttempts : 0;
    d.connectionSuccesses = a.connectionSuccesses >= b.connectionSuccesses ? a.connectionSuccesses - b.connectionSuccesses : 0;
    d.connectionFailures = a.connectionFailures >= b.connectionFailures ? a.connectionFailures - b.connectionFailures : 0;
    d.authAttempts = a.authAttempts >= b.authAttempts ? a.authAttempts - b.authAttempts : 0;
    d.authSuccesses = a.authSuccesses >= b.authSuccesses ? a.authSuccesses - b.authSuccesses : 0;
    d.authFailures = a.authFailures >= b.authFailures ? a.authFailures - b.authFailures : 0;
    d.worldJoinAttempts = a.worldJoinAttempts >= b.worldJoinAttempts ? a.worldJoinAttempts - b.worldJoinAttempts : 0;
    d.worldJoinSuccesses = a.worldJoinSuccesses >= b.worldJoinSuccesses ? a.worldJoinSuccesses - b.worldJoinSuccesses : 0;
    d.worldJoinFailures = a.worldJoinFailures >= b.worldJoinFailures ? a.worldJoinFailures - b.worldJoinFailures : 0;
    d.worldFullResponses = a.worldFullResponses >= b.worldFullResponses ? a.worldFullResponses - b.worldFullResponses : 0;
    d.unexpectedDisconnects = a.unexpectedDisconnects >= b.unexpectedDisconnects ? a.unexpectedDisconnects - b.unexpectedDisconnects : 0;
    d.disconnectsTotal = a.disconnectsTotal >= b.disconnectsTotal ? a.disconnectsTotal - b.disconnectsTotal : 0;
    d.reconnectAttempts = a.reconnectAttempts >= b.reconnectAttempts ? a.reconnectAttempts - b.reconnectAttempts : 0;
    d.reconnectSuccesses = a.reconnectSuccesses >= b.reconnectSuccesses ? a.reconnectSuccesses - b.reconnectSuccesses : 0;
    d.reconnectExhausted = a.reconnectExhausted >= b.reconnectExhausted ? a.reconnectExhausted - b.reconnectExhausted : 0;
    d.packetsTx = a.packetsTx >= b.packetsTx ? a.packetsTx - b.packetsTx : 0;
    d.packetsRx = a.packetsRx >= b.packetsRx ? a.packetsRx - b.packetsRx : 0;
    d.bytesTx = a.bytesTx >= b.bytesTx ? a.bytesTx - b.bytesTx : 0;
    d.bytesRx = a.bytesRx >= b.bytesRx ? a.bytesRx - b.bytesRx : 0;
    d.movementSent = a.movementSent >= b.movementSent ? a.movementSent - b.movementSent : 0;
    d.movementRefunds = a.movementRefunds >= b.movementRefunds ? a.movementRefunds - b.movementRefunds : 0;
    d.chatSent = a.chatSent >= b.chatSent ? a.chatSent - b.chatSent : 0;
    d.chatEchoes = a.chatEchoes >= b.chatEchoes ? a.chatEchoes - b.chatEchoes : 0;
    d.chatFailures = a.chatFailures >= b.chatFailures ? a.chatFailures - b.chatFailures : 0;
    d.pingSent = a.pingSent >= b.pingSent ? a.pingSent - b.pingSent : 0;
    d.pingReplies = a.pingReplies >= b.pingReplies ? a.pingReplies - b.pingReplies : 0;
    d.pingTimeouts = a.pingTimeouts >= b.pingTimeouts ? a.pingTimeouts - b.pingTimeouts : 0;
    return d;
}
}

BotManager::BotManager(HealthMonitor* health) : m_health(health)
{
    m_identityNamespace = static_cast<std::uint32_t>(m_settings.auth.guest_namespace) & 0xFFFFu;
    m_settings.worlds.clear();
    for (int i = 1; i <= 5; ++i)
    {
        WorldSpec spec;
        spec.name = "START" + std::to_string(i);
        spec.weight = 20.0;
        m_settings.worlds.push_back(spec);
    }
    m_worlds.Configure(m_settings.worlds, NowMs());
    m_snapshot = UiSnapshot{};
    m_snapshot.missingInstrumentation = {
        "Per-world server population is inferred from bot observations; GrowPlus exposes no client-facing monitoring API.",
        "Lock contention, internal server queues, per-subsystem CPU and cross-server link latency are not exposed and are not measured."
    };
}

BotManager::~BotManager()
{
    Shutdown();
}

void BotManager::Start()
{
    if (m_running.exchange(true)) return;
    if (!m_net.Init())
    {
        m_running.store(false);
        LogError("ENGINE", "ENet initialization failed");
        return;
    }
    m_shutdownRequested.store(false);
    m_thread = std::thread([this]() { EngineLoop(); });
}

void BotManager::Shutdown()
{
    if (!m_running.load()) return;
    m_shutdownRequested.store(true);
    if (m_thread.joinable()) m_thread.join();
    for (auto& bot : m_bots)
    {
        DetachPeer(bot, false);
    }
    m_bots.clear();
    m_net.Shutdown();
    m_running.store(false);
}

void BotManager::EnqueueCommand(Command&& cmd)
{
    std::lock_guard lock(m_cmdMutex);
    if (m_commands.size() >= kCommandQueueCapacity)
    {
        LogWarn("ENGINE", "Command queue full; command rejected");
        return;
    }
    m_commands.push_back(std::move(cmd));
    m_maxCommandQueueDepth = std::max(m_maxCommandQueueDepth, m_commands.size());
}

void BotManager::SubmitStartBots(const Settings& settings)
{
    Command cmd;
    cmd.type = CommandType::StartBots;
    cmd.settings = settings;
    EnqueueCommand(std::move(cmd));
}

void BotManager::SubmitStopBots()
{
    Command cmd;
    cmd.type = CommandType::StopBots;
    EnqueueCommand(std::move(cmd));
}

void BotManager::EmergencyStop()
{
    m_emergencyRequested.store(true);
}

void BotManager::SubmitDisconnectAll()
{
    Command cmd;
    cmd.type = CommandType::DisconnectAll;
    EnqueueCommand(std::move(cmd));
}

void BotManager::SubmitClearSession()
{
    Command cmd;
    cmd.type = CommandType::ClearSession;
    EnqueueCommand(std::move(cmd));
}

void BotManager::SubmitJoinWorld()
{
    Command cmd;
    cmd.type = CommandType::JoinWorld;
    EnqueueCommand(std::move(cmd));
}

void BotManager::SubmitStartMovement()
{
    Command cmd;
    cmd.type = CommandType::StartMovement;
    EnqueueCommand(std::move(cmd));
}

void BotManager::SubmitStopMovement()
{
    Command cmd;
    cmd.type = CommandType::StopMovement;
    EnqueueCommand(std::move(cmd));
}

void BotManager::SubmitStartChat()
{
    Command cmd;
    cmd.type = CommandType::StartChat;
    EnqueueCommand(std::move(cmd));
}

void BotManager::SubmitStopChat()
{
    Command cmd;
    cmd.type = CommandType::StopChat;
    EnqueueCommand(std::move(cmd));
}

void BotManager::SubmitApplyWorlds(const std::vector<WorldSpec>& worlds)
{
    Command cmd;
    cmd.type = CommandType::ApplyWorlds;
    cmd.worlds = worlds;
    EnqueueCommand(std::move(cmd));
}

void BotManager::SubmitStartLoadTest(const Settings& settings)
{
    Command cmd;
    cmd.type = CommandType::StartLoadTest;
    cmd.settings = settings;
    EnqueueCommand(std::move(cmd));
}

void BotManager::SubmitStopLoadTest()
{
    Command cmd;
    cmd.type = CommandType::StopLoadTest;
    EnqueueCommand(std::move(cmd));
}

void BotManager::SubmitExportReport()
{
    Command cmd;
    cmd.type = CommandType::ExportReport;
    EnqueueCommand(std::move(cmd));
}

UiSnapshot BotManager::GetSnapshot() const
{
    std::lock_guard lock(m_snapshotMutex);
    return m_snapshot;
}

void BotManager::SetFeedback(const std::string& text)
{
    m_feedback = SanitizeSingleLine(text, 300);
}

BotSession* BotManager::FindBot(std::uint32_t id)
{
    if (id == 0 || id > m_bots.size()) return nullptr;
    return &m_bots[id - 1];
}

BotSession* BotManager::FindBotByPeer(ENetPeer* peer)
{
    if (!peer || !peer->data) return nullptr;
    std::uintptr_t raw = reinterpret_cast<std::uintptr_t>(peer->data);
    if (raw == 0 || raw > m_bots.size()) return nullptr;
    BotSession& bot = m_bots[raw - 1];
    if (bot.peer != peer) return nullptr;
    return &bot;
}

std::uint32_t BotManager::RandomRange(std::uint32_t low, std::uint32_t high)
{
    if (high <= low) return low;
    m_rngState ^= m_rngState >> 12;
    m_rngState ^= m_rngState << 25;
    m_rngState ^= m_rngState >> 27;
    std::uint64_t value = m_rngState * 0x2545F4914F6CDD1Dull;
    return low + static_cast<std::uint32_t>(value % (static_cast<std::uint64_t>(high) - low + 1));
}

std::uint64_t BotManager::NextNonce()
{
    return ++m_nonceCounter;
}

BotManager::SubserverRuntime& BotManager::Subserver(const std::string& endpoint)
{
    return m_subservers[endpoint];
}

std::string BotManager::ChooseChatMessage(BotSession& bot)
{
    if (m_settings.operations.chat_templates.empty())
        return "MultiBot test " + std::to_string(NextNonce());
    std::size_t index = static_cast<std::size_t>(RandomRange(0, static_cast<std::uint32_t>(m_settings.operations.chat_templates.size() - 1)));
    std::string message = m_settings.operations.chat_templates[index];
    std::string name = bot.displayName.empty() ? bot.identity.guestBase : bot.displayName;
    std::string nonce = std::to_string(NextNonce());
    auto replaceAll = [](std::string& s, const std::string& from, const std::string& to)
    {
        std::size_t pos = 0;
        while ((pos = s.find(from, pos)) != std::string::npos)
        {
            s.replace(pos, from.size(), to);
            pos += to.size();
        }
    };
    replaceAll(message, "{name}", name);
    replaceAll(message, "{nonce}", nonce);
    for (char& c : message)
    {
        if (c == '|' || c == '\n' || c == '\r' || c == '\t') c = ' ';
    }
    if (message.empty()) message = "MultiBot " + nonce;
    if (message.size() > 120) message.resize(120);
    return message;
}

void BotManager::EnsureBotSessions(std::uint32_t target)
{
    target = std::min<std::uint32_t>(target, 10000);
    while (m_bots.size() < target)
    {
        BotSession bot;
        bot.id = static_cast<std::uint32_t>(m_bots.size() + 1);
        bot.identity = MakeGuestIdentity(bot.id, m_identityNamespace);
        bot.state = BotState::Created;
        m_bots.push_back(std::move(bot));
    }
    m_nextBotId = static_cast<std::uint32_t>(m_bots.size() + 1);
    if (m_nextStartIndex < m_bots.size() && m_bots[m_nextStartIndex].state != BotState::Created)
    {
        while (m_nextStartIndex < m_bots.size() && m_bots[m_nextStartIndex].state != BotState::Created)
            ++m_nextStartIndex;
    }
}

void BotManager::BeginTest(const Settings& settings, bool loadTest)
{
    m_settings = settings;
    m_settings.Normalize();
    m_identityNamespace = static_cast<std::uint32_t>(m_settings.auth.guest_namespace) & 0xFFFFu;
    m_worlds.Configure(m_settings.worlds, NowMs());
    m_bots.clear();
    m_nextBotId = 1;
    m_nextStartIndex = 0;
    m_loadTest.Reset();
    m_metrics.Reset();
    m_worlds.ResetStats();
    m_consistency.Reset();
    m_subservers.clear();
    m_joinQueue.clear();
    m_joinAssigned.clear();
    m_maxJoinQueueDepth = 0;
    m_maxCommandQueueDepth = 0;
    m_metrics.Totals().bytesTx = 0;
    m_rampTokens = 0.0;
    m_moveTokens = 0.0;
    m_chatTokens = 0.0;
    m_joinTokens = 0.0;
    m_lastRampMs = NowMs();
    m_lastMoveTokenMs = m_lastRampMs;
    m_lastChatTokenMs = m_lastRampMs;
    m_lastJoinTokenMs = m_lastRampMs;
    m_movementActive = false;
    m_chatActive = false;
    m_manualJoinActive = false;
    m_autoJoin = false;
    m_stopPending = false;
    m_stopDisconnectOnly = false;
    m_emergencyStopped = false;
    m_reportReady = false;
    m_lastReportJson.clear();
    m_lastReportCsv.clear();
    m_joinFailureLogCount = 0;
    m_eventLoopMaxGapMs = 0.0;
    m_nonceCounter = 1;
    m_joinQueue.clear();
    m_joinAssigned.clear();

    m_testStartMs = NowMs();
    m_testEndMs = 0;
    m_startTime = NowString();
    m_endTime.clear();
    m_testId = "GP-MB-" + NowCompact() + "-" + std::to_string((m_testStartMs / 1000) % 1000);
    m_baselineMonitoring = m_health ? m_health->GetSnapshot() : MonitoringSnapshot{};
    if (m_health) m_health->ClearHistory();
    m_latestMonitoring = m_baselineMonitoring;
    m_postCleanupMonitoring = MonitoringSnapshot{};
    m_netBaselineBytesTx = m_net.TotalBytesTx();
    m_netBaselineBytesRx = m_net.TotalBytesRx();
    m_netBaselinePacketsTx = m_net.TotalPacketsTx();
    m_netBaselinePacketsRx = m_net.TotalPacketsRx();
    m_testActive = true;
    m_loadTestRunning = loadTest;
    m_loadTestComplete = false;
    m_stagePeakConnected = 0;
    m_stagePeakAuthenticated = 0;
    m_stagePeakInWorld = 0;
    m_stageStartTotals = MetricsTotals{};

    if (loadTest)
    {
        m_rampRate = m_settings.load_test.ramp_up_per_second;
        m_loadTest.Configure(m_settings.load_test);
        m_loadTest.Start(m_settings.load_test.max_load, m_settings.load_test.stage_duration_seconds, m_settings.load_test.ramp_up_per_second);
        m_targetBotCount = static_cast<std::uint32_t>(m_loadTest.CurrentTarget());
        m_testTotalBots = std::max(m_testTotalBots, m_targetBotCount);
        EnsureBotSessions(m_targetBotCount);
        m_stageStartTotals = m_metrics.Totals();
        m_stageStartMs = m_testStartMs;
        m_stagePeakConnected = 0;
        m_stagePeakAuthenticated = 0;
        m_stagePeakInWorld = 0;
        m_movementActive = m_settings.load_test.auto_movement;
        m_chatActive = m_settings.load_test.auto_chat;
        m_autoJoin = m_settings.load_test.auto_join_world;
        m_phase = "Running (Load Test)";
        m_feedback = "Load test started at stage " + std::to_string(m_targetBotCount) + " bots.";
        LogInfo("LOADTEST", "Started " + m_testId + " at stage " + std::to_string(m_targetBotCount) +
            " bots, duration=" + std::to_string(m_settings.load_test.stage_duration_seconds) + "s, max_load=" +
            std::to_string(m_settings.load_test.max_load));
    }
    else
    {
        m_rampRate = m_settings.scale.ramp_up_per_second;
        m_targetBotCount = static_cast<std::uint32_t>(m_settings.scale.bot_count);
        m_testTotalBots = m_targetBotCount;
        EnsureBotSessions(m_targetBotCount);
        m_phase = "Running";
        m_feedback = "Starting " + std::to_string(m_targetBotCount) + " bot(s) against " + m_settings.target.host + ":" + std::to_string(m_settings.target.logon_port) + ".";
        LogInfo("TEST", "Started " + m_testId + " with " + std::to_string(m_targetBotCount) + " bot(s): " + m_settings.Summary());
    }
    (void)m_nextBotId;
}

void BotManager::StartBotConnection(BotSession& bot, std::int64_t nowMs)
{
    bot.authOk = false;
    bot.authAttempted = false;
    bot.authFlowResolved = false;
    bot.authRetryPending = false;
    bot.authRetries = 0;
    bot.enterGameSent = false;
    bot.lobbyReady = false;
    bot.intentionalStop = false;
    bot.reconnecting = false;
    bot.joinAccounted = false;
    bot.joinQueued = false;
    bot.inWorldAccounted = false;
    bot.hasPosition = false;
    bot.pingOutstanding = false;
    bot.reconnectAttempts = 0;
    bot.joinAttempts = 0;
    bot.joinRedirects = 0;
    bot.token = 0;
    bot.uid = 0;
    bot.netId = 0;
    bot.logonMode = 1;
    bot.displayName.clear();
    bot.assignedServer.clear();
    bot.advertisedServer.clear();
    bot.doorId.clear();
    bot.pendingWorld.clear();
    bot.currentWorld.clear();
    bot.lastJoinWorld.clear();
    bot.lastFailedWorld.clear();
    bot.lastError.clear();
    bot.lastServerMessage.clear();
    bot.pendingChatText.clear();
    bot.pendingChatNonce.clear();
    bot.joinCooldownUntilMs = 0;
    bot.nextEnterGameMs = 0;
    bot.nextReconnectMs = 0;
    bot.nextMoveMs = 0;
    bot.nextChatMs = 0;
    bot.nextPingMs = 0;
    BeginConnect(bot, ConnTarget::Master, m_settings.target.host, static_cast<std::uint16_t>(m_settings.target.logon_port), nowMs);
}

void BotManager::BeginConnect(BotSession& bot, ConnTarget target, const std::string& host, std::uint16_t port, std::int64_t nowMs)
{
    if (bot.peer) DetachPeer(bot, false);
    bot.target = target;
    bot.state = BotState::Connecting;
    bot.transportConnected = false;
    bot.authOk = false;
    bot.netId = 0;
    bot.hasPosition = false;
    bot.enterGameSent = false;
    bot.lobbyReady = false;
    bot.nextEnterGameMs = 0;
    bot.enterGameSentMs = 0;
    bot.intentionalStop = false;
    bot.connectionStartedMs = nowMs;
    bot.lastActivityMs = nowMs;
    if (target == ConnTarget::Master)
    {
        bot.assignedServer.clear();
        bot.authStartedMs = 0;
    }
    else if (bot.assignedServer.empty())
    {
        bot.assignedServer = host + ":" + std::to_string(port);
    }
    m_metrics.Totals().connectionAttempts++;
    const bool bindLoopbackSource = target == ConnTarget::GameServer && IsLoopbackHost(host);
    auto result = m_net.Connect(host, port, reinterpret_cast<void*>(static_cast<std::uintptr_t>(bot.id)), bindLoopbackSource);
    if (!result.peer)
    {
        HandleConnectFailure(bot, "connect failed: " + result.error, nowMs);
        return;
    }
    bot.peer = result.peer;
    bot.shardIndex = result.shardIndex;
}

void BotManager::DetachPeer(BotSession& bot, bool graceful)
{
    if (bot.peer)
    {
        m_net.ReleasePeer(bot.peer, bot.shardIndex, graceful);
        bot.peer = nullptr;
        bot.shardIndex = -1;
    }
    bot.transportConnected = false;
    if (bot.authOk)
    {
        if (!bot.assignedServer.empty())
        {
            auto it = m_subservers.find(bot.assignedServer);
            if (it != m_subservers.end() && it->second.liveAuthenticated > 0) it->second.liveAuthenticated--;
        }
        bot.authOk = false;
    }
}

void BotManager::SendBinary(BotSession& bot, const std::vector<std::uint8_t>& bytes)
{
    if (!bot.peer || bot.peer->state != ENET_PEER_STATE_CONNECTED)
    {
        LogDebug("ENGINE", "SendBinary skipped: bot " + std::to_string(bot.id) + " has no connected peer");
        return;
    }
    ENetPacket* packet = enet_packet_create(bytes.data(), bytes.size(), ENET_PACKET_FLAG_RELIABLE);
    if (!packet) return;
    if (enet_peer_send(bot.peer, 0, packet) != 0)
    {
        enet_packet_destroy(packet);
        LogDebug("ENGINE", "enet_peer_send failed for bot " + std::to_string(bot.id));
        return;
    }
    bot.lastActivityMs = NowMs();
}

void BotManager::SendText(BotSession& bot, int msgType, const std::string& text)
{
    SendBinary(bot, BuildTextPacket(msgType, text));
}

void BotManager::ProcessCommands()
{
    std::deque<Command> local;
    {
        std::lock_guard lock(m_cmdMutex);
        std::size_t take = std::min<std::size_t>(m_commands.size(), 64);
        for (std::size_t i = 0; i < take; ++i)
        {
            local.push_back(std::move(m_commands.front()));
            m_commands.pop_front();
        }
    }
    for (const auto& cmd : local) ExecuteCommand(cmd);
    if (!local.empty()) m_net.Flush();
}

void BotManager::ExecuteCommand(const Command& cmd)
{
    switch (cmd.type)
    {
    case CommandType::StartBots:
    {
        LiveCounts counts = ComputeLiveCounts();
        if (m_testActive || counts.transportConnected > 0 || counts.active > 0)
        {
            SetFeedback("Already running: stop bots or clear the session before starting a new test.");
            LogWarn("TEST", "StartBots rejected: test already active");
            return;
        }
        BeginTest(cmd.settings, false);
        PublishSnapshot(NowMs(), true);
        return;
    }
    case CommandType::StopBots:
        StopInternal(false, false);
        return;
    case CommandType::DisconnectAll:
        StopInternal(false, true);
        return;
    case CommandType::ClearSession:
        ClearSessionInternal();
        return;
    case CommandType::JoinWorld:
    {
        if (!m_testActive && m_bots.empty())
        {
            SetFeedback("No bot session: start bots first.");
            return;
        }
        m_manualJoinActive = true;
        for (auto& bot : m_bots)
        {
            bot.joinAttempts = 0;
            bot.joinCooldownUntilMs = 0;
            bot.lastFailedWorld.clear();
        }
        ResetJoinCampaign("JOIN WORLD");
        PublishSnapshot(NowMs(), true);
        return;
    }
    case CommandType::StartMovement:
    {
        m_movementActive = true;
        std::int64_t now = NowMs();
        std::uint32_t eligible = 0;
        for (auto& bot : m_bots)
        {
            if (bot.state == BotState::InWorld)
            {
                ScheduleNextMove(bot, now, true);
                ++eligible;
            }
        }
        SetFeedback(eligible > 0 ? ("Random movement started for " + std::to_string(eligible) + " in-world bot(s).") : "Movement enabled; it will start automatically for bots entering a world.");
        LogInfo("CONTROL", "RANDOM MOVEMENT enabled (" + std::to_string(eligible) + " eligible)");
        PublishSnapshot(now, true);
        return;
    }
    case CommandType::StopMovement:
        m_movementActive = false;
        SetFeedback("Random movement stopped.");
        LogInfo("CONTROL", "STOP MOVEMENT");
        PublishSnapshot(NowMs(), true);
        return;
    case CommandType::StartChat:
    {
        m_chatActive = true;
        std::int64_t now = NowMs();
        std::uint32_t eligible = 0;
        for (auto& bot : m_bots)
        {
            if (bot.state == BotState::InWorld)
            {
                ScheduleNextChat(bot, now, true);
                ++eligible;
            }
        }
        SetFeedback(eligible > 0 ? ("Random chat started for " + std::to_string(eligible) + " in-world bot(s).") : "Chat enabled; it will start automatically for bots entering a world.");
        LogInfo("CONTROL", "RANDOM CHAT enabled (" + std::to_string(eligible) + " eligible)");
        PublishSnapshot(now, true);
        return;
    }
    case CommandType::StopChat:
        m_chatActive = false;
        for (auto& bot : m_bots)
        {
            bot.pendingChatText.clear();
            bot.pendingChatNonce.clear();
        }
        SetFeedback("Random chat stopped.");
        LogInfo("CONTROL", "STOP CHAT");
        PublishSnapshot(NowMs(), true);
        return;
    case CommandType::ApplyWorlds:
    {
        std::int64_t now = NowMs();
        m_settings.worlds = cmd.worlds;
        m_settings.Normalize();
        m_worlds.Configure(m_settings.worlds, now);
        SetFeedback("World distribution weights applied.");
        LogInfo("CONTROL", "World weights updated");
        PublishSnapshot(now, true);
        return;
    }
    case CommandType::StartLoadTest:
    {
        LiveCounts counts = ComputeLiveCounts();
        if (m_testActive || counts.transportConnected > 0 || counts.active > 0)
        {
            SetFeedback("Cannot start load test while another test is active. Stop bots first.");
            return;
        }
        m_loadTestComplete = false;
        BeginTest(cmd.settings, true);
        PublishSnapshot(NowMs(), true);
        return;
    }
    case CommandType::StopLoadTest:
    {
        if (!m_loadTestRunning)
        {
            SetFeedback("No load test is running.");
            return;
        }
        SetFeedback("Load test stopped by operator.");
        StopInternal(false, false);
        return;
    }
    case CommandType::ExportReport:
        ExportReportInternal();
        return;
    }
}

void BotManager::ResetJoinCampaign(const std::string& feedbackPrefix)
{
    std::size_t queued = 0;
    std::int64_t now = NowMs();
    for (auto& bot : m_bots)
    {
        if (bot.state == BotState::Connected && bot.authOk && bot.transportConnected && bot.enterGameSent &&
            (now - bot.enterGameSentMs >= 50) && TryEnqueueJoinForBot(bot, now, ""))
        {
            ++queued;
        }
        else if (bot.state == BotState::InWorld && !m_worlds.IsDesignatedWorld(bot.currentWorld) &&
            TryEnqueueJoinForBot(bot, now, ""))
        {
            ++queued;
        }
    }
    if (queued > 0)
    {
        SetFeedback(feedbackPrefix + ": queued " + std::to_string(queued) + " bot(s) for weighted world join.");
        LogInfo("WORLD", feedbackPrefix + ": queued " + std::to_string(queued) + " world join request(s)");
    }
    else
    {
        LiveCounts counts = ComputeLiveCounts();
        if (counts.active == 0)
            SetFeedback(feedbackPrefix + ": no active bots.");
        else
            SetFeedback(feedbackPrefix + ": no eligible bots right now; campaign remains active and will assign bots as they enter the lobby.");
    }
}

void BotManager::ScheduleNextMove(BotSession& bot, std::int64_t nowMs, bool immediateSpread)
{
    std::uint32_t low = static_cast<std::uint32_t>(std::max(0, m_settings.operations.movement_interval_min_ms));
    std::uint32_t high = static_cast<std::uint32_t>(std::max(m_settings.operations.movement_interval_min_ms, m_settings.operations.movement_interval_max_ms));
    if (immediateSpread)
    {
        std::uint32_t spread = std::max(1u, low);
        bot.nextMoveMs = nowMs + static_cast<std::int64_t>(RandomRange(0, spread));
    }
    else
    {
        bot.nextMoveMs = nowMs + static_cast<std::int64_t>(RandomRange(low, high));
    }
}

void BotManager::ScheduleNextChat(BotSession& bot, std::int64_t nowMs, bool immediateSpread)
{
    std::uint32_t low = static_cast<std::uint32_t>(std::max(0, m_settings.operations.chat_interval_min_ms));
    std::uint32_t high = static_cast<std::uint32_t>(std::max(m_settings.operations.chat_interval_min_ms, m_settings.operations.chat_interval_max_ms));
    if (immediateSpread)
    {
        std::uint32_t spread = std::max(1u, low);
        bot.nextChatMs = nowMs + static_cast<std::int64_t>(RandomRange(0, spread));
    }
    else
    {
        bot.nextChatMs = nowMs + static_cast<std::int64_t>(RandomRange(low, high));
    }
}

void BotManager::TrySendMovement(BotSession& bot, std::int64_t nowMs)
{
    if (!m_movementActive || bot.state != BotState::InWorld || !bot.transportConnected || !bot.hasPosition) return;
    if (nowMs < bot.nextMoveMs) return;
    double rate = static_cast<double>(std::max(1, m_settings.operations.global_movement_rate_per_second));
    double dt = std::max<std::int64_t>(0, nowMs - m_lastMoveTokenMs) / 1000.0;
    m_lastMoveTokenMs = nowMs;
    m_moveTokens = std::min(rate, m_moveTokens + dt * rate);
    if (m_moveTokens < 1.0)
    {
        bot.nextMoveMs = nowMs + 50;
        return;
    }
    m_moveTokens -= 1.0;
    float dx = 0.0f;
    float dy = 0.0f;
    for (int i = 0; i < 6 && std::fabs(dx) + std::fabs(dy) < 4.0f; ++i)
    {
        dx = static_cast<float>(static_cast<int>(RandomRange(0, 64))) - 32.0f;
        dy = static_cast<float>(static_cast<int>(RandomRange(0, 64))) - 32.0f;
    }
    float nx = std::max(0.0f, bot.x + dx);
    float ny = std::max(0.0f, bot.y + dy);
    float xSpeed = std::clamp(dx * 5.0f, -400.0f, 400.0f);
    float ySpeed = std::clamp(dy * 5.0f, -400.0f, 400.0f);
    auto packet = BuildStatePacket(bot.netId, 0, nx, ny, xSpeed, ySpeed);
    SendBinary(bot, packet);
    m_metrics.Totals().movementSent++;
    bot.lastMoveSentMs = nowMs;
    if (bot.peer && bot.peer->roundTripTime > 0)
        m_metrics.AddMovementLatency(static_cast<double>(bot.peer->roundTripTime));
    ScheduleNextMove(bot, nowMs, false);
}

void BotManager::TrySendChat(BotSession& bot, std::int64_t nowMs)
{
    if (!m_chatActive || bot.state != BotState::InWorld || !bot.transportConnected) return;
    if (nowMs < bot.nextChatMs) return;
    if (!bot.pendingChatText.empty())
    {
        if (nowMs - static_cast<std::int64_t>(bot.pendingChatSentMs) > 6000)
        {
            m_metrics.Totals().chatFailures++;
            bot.pendingChatText.clear();
            bot.pendingChatNonce.clear();
        }
        bot.nextChatMs = nowMs + 200;
        return;
    }
    double rate = static_cast<double>(std::max(1, m_settings.operations.global_chat_rate_per_second));
    double dt = std::max<std::int64_t>(0, nowMs - m_lastChatTokenMs) / 1000.0;
    m_lastChatTokenMs = nowMs;
    m_chatTokens = std::min(rate, m_chatTokens + dt * rate);
    if (m_chatTokens < 1.0)
    {
        bot.nextChatMs = nowMs + 100;
        return;
    }
    m_chatTokens -= 1.0;
    std::string message = ChooseChatMessage(bot);
    std::string nonce = std::to_string(NextNonce());
    if (message.size() > 100) message.resize(100);
    bot.pendingChatText = message;
    bot.pendingChatNonce = nonce;
    bot.pendingChatSentMs = static_cast<std::uint64_t>(nowMs);
    SendText(bot, proto::kNetMessageGenericText, BuildChatText(message));
    m_metrics.Totals().chatSent++;
    ScheduleNextChat(bot, nowMs, false);
}

void BotManager::TrySendPing(BotSession& bot, std::int64_t nowMs)
{
    if (bot.state != BotState::InWorld || !bot.transportConnected) return;
    if (nowMs < bot.nextPingMs) return;
    if (bot.pingOutstanding)
    {
        if (nowMs - static_cast<std::int64_t>(bot.pendingPingSentMs) > std::max(5000, m_settings.operations.ping_interval_ms * 2))
        {
            m_metrics.Totals().pingTimeouts++;
            bot.pingOutstanding = false;
        }
        else
        {
            return;
        }
    }
    bot.pingNonce = NextNonce();
    bot.pendingPingSentMs = static_cast<std::uint64_t>(nowMs);
    bot.pingOutstanding = true;
    SendBinary(bot, BuildPingPacket(static_cast<std::uint32_t>(bot.pingNonce), bot.netId));
    m_metrics.Totals().pingSent++;
    bot.nextPingMs = nowMs + m_settings.operations.ping_interval_ms;
}

bool BotManager::TryEnqueueJoinForBot(BotSession& bot, std::int64_t nowMs, const std::string& excludeWorld)
{
    if (!m_autoJoin && !m_manualJoinActive) return false;
    if (!bot.transportConnected || !bot.authOk) return false;
    if (bot.joinQueued || bot.joinAccounted || !bot.pendingWorld.empty()) return false;
    if (bot.state == BotState::Connected)
    {
        if (!bot.lobbyReady && nowMs - bot.enterGameSentMs < 800) return false;
        if (!bot.enterGameSent) return false;
    }
    else if (bot.state == BotState::InWorld)
    {
        if (m_worlds.IsDesignatedWorld(bot.currentWorld)) return false;
    }
    else
    {
        return false;
    }
    if (nowMs < bot.joinCooldownUntilMs) return false;
    if (bot.joinAttempts >= 3) return false;
    if (m_joinQueue.size() >= kJoinQueueCapacity)
    {
        bot.joinCooldownUntilMs = nowMs + 1000;
        return false;
    }
    auto world = m_worlds.SelectWorld(nowMs, m_joinAssigned, excludeWorld);
    if (!world)
    {
        bot.joinCooldownUntilMs = nowMs + 1000;
        return false;
    }
    JoinTask task;
    task.botId = bot.id;
    task.world = *world;
    m_joinQueue.push_back(task);
    m_joinAssigned[*world] += 1.0;
    m_maxJoinQueueDepth = std::max(m_maxJoinQueueDepth, m_joinQueue.size());
    bot.joinQueued = true;
    return true;
}

void BotManager::DropJoinQueue()
{
    for (auto& task : m_joinQueue)
    {
        auto it = m_joinAssigned.find(task.world);
        if (it != m_joinAssigned.end())
        {
            it->second -= 1.0;
            if (it->second <= 0.0) m_joinAssigned.erase(it);
        }
        if (auto* bot = FindBot(task.botId)) bot->joinQueued = false;
    }
    m_joinQueue.clear();
    m_joinAssigned.clear();
}

void BotManager::DispatchJoinQueue(std::int64_t nowMs)
{
    if (m_joinQueue.empty()) return;
    double rate = static_cast<double>(std::max(1, m_settings.operations.max_join_requests_per_second));
    double dt = std::max<std::int64_t>(0, nowMs - m_lastJoinTokenMs) / 1000.0;
    m_lastJoinTokenMs = nowMs;
    m_joinTokens = std::min(rate, m_joinTokens + dt * rate);
    while (!m_joinQueue.empty() && m_joinTokens >= 1.0)
    {
        JoinTask task = m_joinQueue.front();
        m_joinQueue.pop_front();
        auto assignedIt = m_joinAssigned.find(task.world);
        if (assignedIt != m_joinAssigned.end())
        {
            assignedIt->second -= 1.0;
            if (assignedIt->second <= 0.0) m_joinAssigned.erase(assignedIt);
        }
        BotSession* bot = FindBot(task.botId);
        if (!bot)
        {
            continue;
        }
        bot->joinQueued = false;
        if (!bot->transportConnected || !bot->authOk || bot->joinAccounted || !bot->pendingWorld.empty() ||
            !(bot->state == BotState::Connected || (bot->state == BotState::InWorld && !m_worlds.IsDesignatedWorld(bot->currentWorld))))
        {
            continue;
        }
        if (m_worlds.IsWorldFull(task.world, nowMs))
        {
            bot->lastFailedWorld = task.world;
            TryEnqueueJoinForBot(*bot, nowMs, task.world);
            continue;
        }
        m_joinTokens -= 1.0;
        if (bot->inWorldAccounted)
        {
            m_worlds.OnLeaveWorld(bot->currentWorld);
            bot->inWorldAccounted = false;
        }
        bot->pendingWorld = task.world;
        bot->lastJoinWorld = task.world;
        bot->lastFailedWorld.clear();
        bot->lastFailedMarkedFull = false;
        bot->joinAttempts++;
        bot->joinStartedMs = nowMs;
        bot->joinAccounted = true;
        bot->state = BotState::JoiningWorld;
        bot->currentWorld.clear();
        bot->netId = 0;
        bot->hasPosition = false;
        bot->lobbyReady = false;
        bot->lastActivityMs = nowMs;
        m_worlds.OnJoinAttempt(task.world);
        m_metrics.Totals().worldJoinAttempts++;
        SendText(*bot, proto::kNetMessageGenericText, BuildJoinRequestText(task.world));
    }
}

void BotManager::RunScheduler(std::int64_t nowMs)
{
    if (m_lastRampMs == 0) m_lastRampMs = nowMs;
    double rampDt = std::max<std::int64_t>(0, nowMs - m_lastRampMs) / 1000.0;
    m_lastRampMs = nowMs;
    if (m_testActive && !m_stopPending)
    {
        m_rampTokens = std::min(std::max(1.0, m_rampRate), m_rampTokens + rampDt * m_rampRate);
    }
    else
    {
        m_rampTokens = 0.0;
    }

    std::uint32_t inFlight = 0;
    for (const auto& bot : m_bots)
    {
        if (bot.peer) ++inFlight;
    }
    std::uint32_t maxConcurrent = static_cast<std::uint32_t>(std::max(1, m_settings.scale.max_concurrent_connections));

    if (m_testActive && !m_stopPending)
    {
        while (m_nextStartIndex < m_bots.size() && m_bots[m_nextStartIndex].state != BotState::Created)
            ++m_nextStartIndex;
        while (m_nextStartIndex < m_bots.size() && m_rampTokens >= 1.0 && inFlight < maxConcurrent)
        {
            BotSession& bot = m_bots[m_nextStartIndex];
            if (bot.state != BotState::Created) { ++m_nextStartIndex; continue; }
            StartBotConnection(bot, nowMs);
            m_rampTokens -= 1.0;
            if (bot.peer) ++inFlight;
            ++m_nextStartIndex;
            while (m_nextStartIndex < m_bots.size() && m_bots[m_nextStartIndex].state != BotState::Created)
                ++m_nextStartIndex;
        }
    }

    for (auto& bot : m_bots)
    {
        if (m_stopPending && !bot.peer && (bot.state == BotState::Stopped || bot.state == BotState::Disconnected))
            continue;

        if (bot.state == BotState::Reconnecting && nowMs >= bot.nextReconnectMs && !m_stopPending)
        {
            std::uint32_t currentInFlight = 0;
            for (const auto& b : m_bots) if (b.peer) ++currentInFlight;
            if (static_cast<std::uint32_t>(currentInFlight) < maxConcurrent)
            {
                const bool authRetryReconnect = bot.authRetryPending;
                bot.authRetryPending = false;
                bot.reconnecting = true;
                bot.intentionalStop = false;
                bot.authOk = false;
                if (!authRetryReconnect)
                {
                    bot.authAttempted = false;
                    bot.authFlowResolved = false;
                }
                bot.enterGameSent = false;
                bot.lobbyReady = false;
                bot.hasPosition = false;
                bot.netId = 0;
                bot.uid = 0;
                bot.token = 0;
                bot.logonMode = 1;
                bot.pendingWorld.clear();
                bot.currentWorld.clear();
                bot.lastJoinWorld.clear();
                bot.lastFailedWorld.clear();
                bot.joinAccounted = false;
                bot.joinQueued = false;
                bot.inWorldAccounted = false;
                bot.joinAttempts = 0;
                bot.joinRedirects = 0;
                bot.pingOutstanding = false;
                bot.pendingChatText.clear();
                bot.lastError.clear();
                bot.displayName.clear();
                bot.assignedServer.clear();
                bot.advertisedServer.clear();
                bot.doorId.clear();
                bot.joinCooldownUntilMs = 0;
                BeginConnect(bot, ConnTarget::Master, m_settings.target.host, static_cast<std::uint16_t>(m_settings.target.logon_port), nowMs);
                continue;
            }
        }

        if (bot.peer && !bot.transportConnected && nowMs - bot.connectionStartedMs > m_settings.scale.connect_timeout_ms)
        {
            HandleConnectFailure(bot, "connection timeout", nowMs);
            continue;
        }
        if (bot.state == BotState::Authenticating && bot.transportConnected && bot.authAttempted && !bot.authFlowResolved &&
            nowMs - bot.authStartedMs > m_settings.scale.auth_timeout_ms)
        {
            HandleAuthFailure(bot, "authentication timeout", nowMs);
            continue;
        }
        if (bot.state == BotState::JoiningWorld && bot.joinAccounted && nowMs - bot.joinStartedMs > 20000)
        {
            HandleJoinFailure(bot, "world join timeout", false, 0, nowMs);
        }

        if (!bot.enterGameSent && bot.transportConnected && bot.authOk && bot.nextEnterGameMs > 0 &&
            nowMs >= bot.nextEnterGameMs &&
            (bot.state == BotState::Connected || bot.state == BotState::JoiningWorld))
        {
            SendText(bot, proto::kNetMessageGenericText, BuildEnterGameText());
            bot.enterGameSent = true;
            bot.enterGameSentMs = nowMs;
            bot.nextEnterGameMs = 0;
            bot.lastActivityMs = nowMs;
        }

        if ((m_autoJoin || m_manualJoinActive) && !m_stopPending && !bot.joinQueued && !bot.joinAccounted && bot.pendingWorld.empty())
        {
            if (TryEnqueueJoinForBot(bot, nowMs, bot.lastFailedWorld))
            {
                bot.lastFailedWorld.clear();
            }
        }

        if (bot.state == BotState::InWorld)
        {
            if (!bot.hasPosition)
            {
                if (m_movementActive) bot.nextMoveMs = nowMs + 500;
            }
            else
            {
                TrySendMovement(bot, nowMs);
            }
            TrySendChat(bot, nowMs);
            TrySendPing(bot, nowMs);
        }

        if (bot.pingOutstanding && nowMs - static_cast<std::int64_t>(bot.pendingPingSentMs) > std::max(5000, m_settings.operations.ping_interval_ms * 2))
        {
            m_metrics.Totals().pingTimeouts++;
            bot.pingOutstanding = false;
        }
        if (!bot.pendingChatText.empty() && nowMs - static_cast<std::int64_t>(bot.pendingChatSentMs) > 6000)
        {
            m_metrics.Totals().chatFailures++;
            bot.pendingChatText.clear();
            bot.pendingChatNonce.clear();
        }
    }

    DispatchJoinQueue(nowMs);
    MaybeEvaluateLoadStage(nowMs);

    LiveCounts counts = ComputeLiveCounts();
    m_metrics.NotePeak(counts.transportConnected, counts.authenticated, counts.worldJoined);
    if (m_loadTestRunning)
    {
        m_stagePeakConnected = std::max(m_stagePeakConnected, counts.transportConnected);
        m_stagePeakAuthenticated = std::max(m_stagePeakAuthenticated, counts.authenticated);
        m_stagePeakInWorld = std::max(m_stagePeakInWorld, counts.worldJoined);
    }

    UpdateTransportTotals();
    if (nowMs - m_lastRateMs >= 500)
    {
        m_lastRateMs = nowMs;
        std::uint64_t ops = m_metrics.Totals().movementSent + m_metrics.Totals().chatSent + m_metrics.Totals().pingSent;
        m_metrics.UpdateRates(nowMs, m_metrics.Totals().connectionSuccesses, ops);
    }
    if (m_health && nowMs - m_lastResourceMs >= 250)
    {
        m_lastResourceMs = nowMs;
        m_latestMonitoring = m_health->GetSnapshot();
    }

    if (m_stopPending && nowMs >= m_stopDeadlineMs)
    {
        FinalizeStop();
    }
}

void BotManager::UpdateTransportTotals()
{
    if (!m_testActive) return;
    std::uint64_t tx = m_net.TotalBytesTx();
    std::uint64_t rx = m_net.TotalBytesRx();
    std::uint64_t ptx = m_net.TotalPacketsTx();
    std::uint64_t prx = m_net.TotalPacketsRx();
    m_metrics.Totals().bytesTx = tx >= m_netBaselineBytesTx ? tx - m_netBaselineBytesTx : 0;
    m_metrics.Totals().bytesRx = rx >= m_netBaselineBytesRx ? rx - m_netBaselineBytesRx : 0;
    m_metrics.Totals().packetsTx = ptx >= m_netBaselinePacketsTx ? ptx - m_netBaselinePacketsTx : 0;
    m_metrics.Totals().packetsRx = prx >= m_netBaselinePacketsRx ? prx - m_netBaselinePacketsRx : 0;
}

void BotManager::MaybeEvaluateLoadStage(std::int64_t nowMs)
{
    if (!m_loadTestRunning || !m_loadTest.StageDue(nowMs)) return;
    LiveCounts counts = ComputeLiveCounts();
    MetricsTotals delta = SubtractTotals(m_metrics.Totals(), m_stageStartTotals);
    double durationSeconds = std::max(0.0, (nowMs - m_stageStartMs) / 1000.0);
    EvaluationInput input = BuildEvaluationInput(delta, m_stageStartMs, nowMs, durationSeconds, counts,
        m_settings.load_test.auto_join_world, m_baselineMonitoring, m_latestMonitoring);
    auto criteria = EvaluateCriteria(input);
    std::string reason;
    TestResult result = ComputeOverallResult(input, criteria, reason);
    std::size_t stageIndex = static_cast<std::size_t>(std::max(0, m_loadTest.CurrentStageIndex()));
    int targetBots = m_loadTest.CurrentTarget();
    m_loadTest.CompleteStage(result, reason, m_stagePeakConnected, durationSeconds);
    LogInfo("LOADTEST", "Stage " + std::to_string(targetBots) + " bots result=" + TestResultName(result) + " (" + reason + ")");
    if (result != TestResult::PASS)
    {
        m_loadTestRunning = false;
        m_phase = "Stopping";
        SetFeedback("Load test halted at stage " + std::to_string(targetBots) + " bots: " + TestResultName(result) + " (" + reason + ")");
        StopInternal(result == TestResult::FAIL, false);
        return;
    }
    if (m_loadTest.Advance())
    {
        int nextTarget = m_loadTest.CurrentTarget();
        m_targetBotCount = static_cast<std::uint32_t>(nextTarget);
        m_testTotalBots = std::max(m_testTotalBots, m_targetBotCount);
        EnsureBotSessions(m_targetBotCount);
        m_rampRate = m_loadTest.RampUpPerSecond();
        m_stageStartTotals = m_metrics.Totals();
        m_stageStartMs = nowMs;
        m_stageConsistencyStart = m_consistency.Findings().size();
        m_stagePeakConnected = counts.transportConnected;
        m_stagePeakAuthenticated = counts.authenticated;
        m_stagePeakInWorld = counts.worldJoined;
        SetFeedback("Stage " + std::to_string(targetBots) + " passed (" + TestResultName(result) + "); advancing to " + std::to_string(nextTarget) + " bots.");
        LogInfo("LOADTEST", "Stage " + std::to_string(targetBots) + " PASSED; advancing to " + std::to_string(nextTarget) + " bots");
    }
    else
    {
        m_loadTestRunning = false;
        m_loadTestComplete = true;
        SetFeedback("Load test completed all stages with PASS.");
        LogInfo("LOADTEST", "Load test completed all stages successfully");
        StopInternal(false, false);
    }
    (void)stageIndex;
}

void BotManager::StopInternal(bool emergency, bool disconnectOnly)
{
    LiveCounts counts = ComputeLiveCounts();
    if (!m_testActive && counts.active == 0 && m_bots.empty())
    {
        SetFeedback("No active session to stop.");
        return;
    }
    if (m_stopPending)
    {
        return;
    }
    m_emergencyStopped = m_emergencyStopped || emergency;
    if (m_loadTestRunning)
    {
        m_loadTestRunning = false;
        if (m_loadTest.CurrentStageIndex() >= 0)
        {
            std::string detail = emergency ? "Emergency STOP used" : "Stopped before health check passed";
            m_loadTest.CompleteStage(TestResult::INCONCLUSIVE, detail, m_stagePeakConnected,
                std::max(0.0, (NowMs() - m_stageStartMs) / 1000.0));
        }
        m_loadTest.Stop();
    }
    else if (m_loadTest.IsRunning())
    {
        m_loadTest.Stop();
    }
    m_movementActive = false;
    m_chatActive = false;
    m_manualJoinActive = false;
    m_autoJoin = false;
    DropJoinQueue();

    std::int64_t now = NowMs();
    for (auto& bot : m_bots)
    {
        bool hadPeer = bot.peer != nullptr;
        if (bot.joinAccounted)
        {
            m_worlds.OnJoinCancelled(bot.pendingWorld);
            bot.joinAccounted = false;
        }
        if (bot.inWorldAccounted)
        {
            m_worlds.OnLeaveWorld(bot.currentWorld);
            bot.inWorldAccounted = false;
        }
        m_consistency.UnregisterSession(bot.id);
        if (hadPeer && (bot.transportConnected || bot.authOk))
        {
            m_metrics.Totals().disconnectsTotal++;
        }
        if (bot.peer)
        {
            bool graceful = bot.transportConnected && bot.peer->state == ENET_PEER_STATE_CONNECTED;
            DetachPeer(bot, graceful);
        }
        bot.joinQueued = false;
        bot.pendingWorld.clear();
        bot.currentWorld.clear();
        bot.pingOutstanding = false;
        bot.pendingChatText.clear();
        bot.pendingChatNonce.clear();
        bot.nextReconnectMs = 0;
        bot.reconnecting = false;
        bot.intentionalStop = true;
        if (bot.state == BotState::Created)
        {
            if (!disconnectOnly) bot.state = BotState::Stopped;
        }
        else if (bot.state != BotState::Failed)
        {
            bot.state = disconnectOnly ? BotState::Disconnected : BotState::Stopped;
        }
    }
    m_net.Flush();

    if (m_testActive)
    {
        m_stopPending = true;
        m_stopDisconnectOnly = disconnectOnly;
        m_stopDeadlineMs = now + std::max(0, m_settings.scale.cleanup_wait_ms);
        m_phase = disconnectOnly ? "Disconnecting" : "Stopping";
        m_endTime = NowString();
        if (emergency)
        {
            SetFeedback("EMERGENCY STOP: new connections cancelled and bot operations stopped gracefully.");
            LogWarn("CONTROL", "EMERGENCY STOP triggered");
        }
        else if (disconnectOnly)
        {
            SetFeedback("Disconnecting all bots...");
            LogInfo("CONTROL", "DISCONNECT ALL triggered");
        }
        else
        {
            SetFeedback("Stopping all bots...");
            LogInfo("CONTROL", "STOP BOTS triggered");
        }
        if (m_stopDeadlineMs <= now) FinalizeStop();
    }
    else
    {
        m_phase = disconnectOnly ? "Disconnected" : "Completed";
        SetFeedback(disconnectOnly ? "All bots disconnected." : "Bots stopped.");
    }
    PublishSnapshot(now, true);
}

void BotManager::FinalizeStop()
{
    if (!m_stopPending && !m_testActive) return;
    m_stopPending = false;
    std::int64_t now = NowMs();
    if (m_health)
    {
        m_latestMonitoring = m_health->GetSnapshot();
        m_postCleanupMonitoring = m_latestMonitoring;
    }
    LiveCounts counts = ComputeLiveCounts();
    m_consistency.FinalizeCleanup(counts.transportConnected, now >= m_stopDeadlineMs && counts.transportConnected > 0);
    if (m_metrics.Totals().unexpectedDisconnects == 0 && m_emergencyStopped) {}
    m_testEndMs = now;
    ReportData report = BuildReportData(now, true);
    auto root = AppRoot();
    auto reportDir = root / m_settings.report_dir;
    std::string jsonPath, csvPath;
    bool written = ReportWriter::WriteAll(report, reportDir, jsonPath, csvPath);
    m_lastReportJson = jsonPath;
    m_lastReportCsv = csvPath;
    m_reportReady = written;
    m_phase = m_stopDisconnectOnly ? "Disconnected" : "Completed";
    m_testActive = false;
    if (written)
    {
        SetFeedback(std::string("Report saved: ") + TestResultName(report.result) + " -> " + jsonPath);
        LogInfo("REPORT", "Test " + report.testId + " completed: " + TestResultName(report.result) + " | " + report.resultReason);
        LogInfo("REPORT", "JSON: " + jsonPath);
        LogInfo("REPORT", "CSV: " + csvPath);
    }
    else
    {
        SetFeedback("Test completed, but report writing failed.");
        LogError("REPORT", "Failed to write report for " + report.testId);
    }
    m_net.Flush();
    PublishSnapshot(now, true);
}

void BotManager::ClearSessionInternal()
{
    LiveCounts counts = ComputeLiveCounts();
    if (m_testActive || m_stopPending || counts.active > 0 || counts.transportConnected > 0)
    {
        SetFeedback("Cannot clear session while bots are active. Use STOP BOTS or DISCONNECT ALL first.");
        return;
    }
    for (auto& bot : m_bots) DetachPeer(bot, false);
    m_bots.clear();
    m_targetBotCount = 0;
    m_testTotalBots = 0;
    m_nextBotId = 1;
    m_nextStartIndex = 0;
    m_metrics.Reset();
    m_worlds.ResetStats();
    m_consistency.Reset();
    m_subservers.clear();
    m_joinQueue.clear();
    m_joinAssigned.clear();
    m_maxJoinQueueDepth = 0;
    m_maxCommandQueueDepth = 0;
    m_loadTest.Reset();
    m_loadTestRunning = false;
    m_loadTestComplete = false;
    m_movementActive = false;
    m_chatActive = false;
    m_manualJoinActive = false;
    m_autoJoin = false;
    m_stopPending = false;
    m_emergencyStopped = false;
    m_testActive = false;
    m_testId.clear();
    m_startTime.clear();
    m_endTime.clear();
    m_testStartMs = 0;
    m_testEndMs = 0;
    m_reportReady = false;
    m_lastReportJson.clear();
    m_lastReportCsv.clear();
    m_baselineMonitoring = MonitoringSnapshot{};
    m_postCleanupMonitoring = MonitoringSnapshot{};
    m_latestMonitoring = m_health ? m_health->GetSnapshot() : MonitoringSnapshot{};
    m_phase = "Idle";
    SetFeedback("Session cleared.");
    LogInfo("CONTROL", "CLEAR SESSION");
    PublishSnapshot(NowMs(), true);
}

void BotManager::ExportReportInternal()
{
    std::int64_t now = NowMs();
    if (m_bots.empty() && !m_testActive && m_testId.empty())
    {
        SetFeedback("Nothing to export: no test session data.");
        return;
    }
    ReportData report = BuildReportData(now, !m_testActive);
    if (m_testActive)
    {
        report.testId += "-interim-" + NowCompact();
    }
    auto reportDir = AppRoot() / m_settings.report_dir;
    std::string jsonPath, csvPath;
    bool written = ReportWriter::WriteAll(report, reportDir, jsonPath, csvPath);
    if (written)
    {
        m_lastReportJson = jsonPath;
        m_lastReportCsv = csvPath;
        m_reportReady = true;
        SetFeedback("Report exported (" + TestResultName(report.result) + "): " + jsonPath);
        LogInfo("REPORT", "Exported " + report.testId + " -> " + jsonPath);
    }
    else
    {
        SetFeedback("Report export failed.");
        LogError("REPORT", "Report export failed");
    }
    PublishSnapshot(now, true);
}

BotManager::LiveCounts BotManager::ComputeLiveCounts() const
{
    LiveCounts c;
    for (const auto& bot : m_bots)
    {
        switch (bot.state)
        {
        case BotState::Created: c.created++; break;
        case BotState::Connecting: c.connecting++; break;
        case BotState::Authenticating: c.authenticating++; break;
        case BotState::Connected: c.connected++; break;
        case BotState::JoiningWorld: c.joining++; break;
        case BotState::InWorld: c.inWorld++; break;
        case BotState::Disconnected: c.disconnected++; break;
        case BotState::Reconnecting: c.reconnecting++; break;
        case BotState::Failed: c.failed++; break;
        case BotState::Stopped: c.stopped++; break;
        }
        if (bot.state != BotState::Created && bot.state != BotState::Stopped && bot.state != BotState::Failed)
            c.active++;
        if (bot.transportConnected) c.transportConnected++;
        if (bot.authOk && bot.transportConnected) c.authenticated++;
        if (bot.state == BotState::InWorld) c.worldJoined++;
    }
    return c;
}

EvaluationInput BotManager::BuildEvaluationInput(const MetricsTotals& totals, std::int64_t startMs, std::int64_t endMs, double durationSeconds,
    const LiveCounts& counts, bool worldJoinRequired, const MonitoringSnapshot& baseline, const MonitoringSnapshot& postCleanup) const
{
    EvaluationInput input;
    input.totals = totals;
    input.latencies = m_metrics.Latencies();
    input.durationSeconds = durationSeconds;
    input.totalConfigured = m_testTotalBots;
    input.peakConnected = m_metrics.PeakConnected();
    input.peakAuthenticated = m_metrics.PeakAuthenticated();
    input.peakInWorld = m_metrics.PeakInWorld();
    input.emergencyStopped = m_emergencyStopped;
    input.worldJoinRequired = worldJoinRequired;
    input.worlds = m_worlds.Snapshot(static_cast<int>(m_testTotalBots), NowMs());
    input.errorSummary = m_metrics.ErrorSummary();
    input.consistencyFindings = m_consistency.Findings();
    input.baselineMonitoring = baseline;
    input.latestMonitoring = m_latestMonitoring;
    input.postCleanupMonitoring = postCleanup;
    input.healthHistory = m_health ? m_health->GetHistory() : std::vector<HealthSample>{};
    input.testStartMs = startMs;
    input.testEndMs = endMs;
    input.acceptance = m_settings.load_test.acceptance;
    input.maxCommandQueueDepth = static_cast<int>(m_maxCommandQueueDepth);
    input.maxJoinQueueDepth = static_cast<int>(m_maxJoinQueueDepth);
    input.commandQueueCapacity = static_cast<int>(kCommandQueueCapacity);
    input.joinQueueCapacity = static_cast<int>(kJoinQueueCapacity);
    input.eventLoopMaxGapMs = m_eventLoopMaxGapMs;
    (void)counts;
    return input;
}

ReportData BotManager::BuildReportData(std::int64_t nowMs, bool finalize)
{
    LiveCounts counts = ComputeLiveCounts();
    ReportData r;
    r.testId = m_testId.empty() ? ("GP-MB-" + NowCompact()) : m_testId;
    r.startTime = m_startTime;
    r.endTime = finalize ? (m_endTime.empty() ? NowString() : m_endTime) : NowString();
    r.durationSeconds = m_testStartMs > 0 ? std::max(0.0, (nowMs - m_testStartMs) / 1000.0) : 0.0;
    r.config = m_settings;
    r.totalBots = m_testTotalBots > 0 ? m_testTotalBots : m_targetBotCount;
    r.totals = m_metrics.Totals();
    r.latencies = m_metrics.Latencies();
    r.peakConnected = m_metrics.PeakConnected();
    r.peakAuthenticated = m_metrics.PeakAuthenticated();
    r.peakInWorld = m_metrics.PeakInWorld();
    r.worlds = m_worlds.Snapshot(static_cast<int>(r.totalBots), nowMs);
    r.errorSummary = m_metrics.ErrorSummary();
    MonitoringSnapshot baseline = m_baselineMonitoring;
    MonitoringSnapshot latest = m_latestMonitoring;
    if (m_health)
    {
        latest = m_health->GetSnapshot();
        m_latestMonitoring = latest;
    }
    MonitoringSnapshot post = finalize ? m_postCleanupMonitoring : latest;
    if (finalize && post.timeMs == 0) post = latest;
    r.baselineMonitoring = baseline;
    r.latestMonitoring = latest;
    r.postCleanupMonitoring = post;
    bool isLoadTest = m_loadTestRunning || m_loadTestComplete || !m_loadTest.Results().empty();
    bool worldJoinRequired = isLoadTest && m_settings.load_test.auto_join_world;
    EvaluationInput input = BuildEvaluationInput(r.totals, m_testStartMs, std::max(nowMs, m_testEndMs), r.durationSeconds, counts,
        worldJoinRequired, baseline, post);
    input.peakConnected = r.peakConnected;
    input.peakAuthenticated = r.peakAuthenticated;
    input.peakInWorld = r.peakInWorld;
    r.criteria = EvaluateCriteria(input);
    r.result = ComputeOverallResult(input, r.criteria, r.resultReason);
    r.memory = ComputeMemoryTrend(input);
    r.bottlenecks = AnalyzeBottlenecks(input, r.memory);
    r.stabilityFindings = BuildStabilityFindings(input, r.memory);
    r.consistencyFindings = m_consistency.Findings();
    r.consistencyObservations = m_consistency.Observations();
    r.missingInstrumentation = latest.missingInstrumentation;
    r.emergencyStopped = m_emergencyStopped;
    r.loadTest = m_loadTestRunning || m_loadTestComplete || !m_loadTest.Results().empty();
    r.stageResults = m_loadTest.SummaryLines();
    return r;
}

void BotManager::PublishSnapshot(std::int64_t nowMs, bool force)
{
    if (!force && nowMs - m_lastSnapshotMs < 150) return;
    m_lastSnapshotMs = nowMs;
    if (m_health && nowMs - m_lastResourceMs >= 250)
    {
        m_latestMonitoring = m_health->GetSnapshot();
        m_lastResourceMs = nowMs;
    }
    LiveCounts counts = ComputeLiveCounts();
    UiSnapshot s;
    s.snapshotMs = nowMs;
    s.phase = m_phase;
    s.testId = m_testId;
    s.startTime = m_startTime;
    s.endTime = m_endTime;
    s.testStartMs = m_testStartMs;
    s.testEndMs = m_testEndMs;
    s.durationSeconds = m_testStartMs > 0 ? std::max(0.0, ((m_testActive ? nowMs : (m_testEndMs > 0 ? m_testEndMs : nowMs)) - m_testStartMs) / 1000.0) : 0.0;
    s.feedback = m_feedback;
    s.lastReportJson = m_lastReportJson;
    s.lastReportCsv = m_lastReportCsv;
    s.reportReady = m_reportReady;
    s.reportPending = m_stopPending;
    s.emergencyStopped = m_emergencyStopped;
    s.testActive = m_testActive || m_stopPending;
    s.movementActive = m_movementActive;
    s.chatActive = m_chatActive;
    s.manualJoinActive = m_manualJoinActive;
    s.autoJoin = m_autoJoin;
    s.loadTestRunning = m_loadTestRunning;
    s.loadTestComplete = m_loadTestComplete;
    s.targetEndpoint = m_settings.target.host + ":" + std::to_string(m_settings.target.logon_port);

    s.totalConfigured = m_targetBotCount;
    s.active = counts.active;
    s.connected = counts.transportConnected;
    s.authenticated = counts.authenticated;
    s.inWorld = counts.worldJoined;
    s.failed = counts.failed;
    s.disconnected = counts.disconnected;
    s.reconnecting = counts.reconnecting;
    s.connecting = counts.connecting;
    s.authenticating = counts.authenticating;
    s.joining = counts.joining;
    s.stateCounts = { counts.created, counts.connecting, counts.authenticating, counts.connected, counts.joining,
        counts.inWorld, counts.disconnected, counts.reconnecting, counts.failed, counts.stopped };

    s.totals = m_metrics.Totals();
    s.latencies = m_metrics.Latencies();
    s.connectionsPerSecond = m_metrics.ConnectionsPerSecond();
    s.operationsPerSecond = m_metrics.OperationsPerSecond();
    s.peakConnected = m_metrics.PeakConnected();
    s.peakAuthenticated = m_metrics.PeakAuthenticated();
    s.peakInWorld = m_metrics.PeakInWorld();
    s.worlds = m_worlds.Snapshot(static_cast<int>(m_targetBotCount), nowMs);
    for (const auto& [endpoint, rt] : m_subservers)
    {
        SubserverSnapshot sub;
        sub.endpoint = endpoint;
        sub.liveAuthenticated = rt.liveAuthenticated;
        sub.authSuccesses = rt.authSuccesses;
        sub.authFailures = rt.authFailures;
        sub.joinSuccesses = rt.joinSuccesses;
        sub.joinFailures = rt.joinFailures;
        sub.unexpectedDisconnects = rt.unexpectedDisconnects;
        s.subservers.push_back(std::move(sub));
    }
    s.errorSummary = m_metrics.ErrorSummary();
    s.recentErrors = m_metrics.RecentErrors();
    s.monitoring = m_latestMonitoring;
    s.missingInstrumentation = m_latestMonitoring.missingInstrumentation;
    s.consistencyFindings = m_consistency.Findings();
    s.consistencyObservations = m_consistency.Observations();

    bool worldJoinRequired = (m_loadTestRunning || m_loadTestComplete) && m_settings.load_test.auto_join_world;
    MonitoringSnapshot post = (m_testActive || m_stopPending) ? m_latestMonitoring : (m_postCleanupMonitoring.timeMs > 0 ? m_postCleanupMonitoring : m_latestMonitoring);
    EvaluationInput input = BuildEvaluationInput(m_metrics.Totals(), m_testStartMs, nowMs, s.durationSeconds, counts,
        worldJoinRequired, m_baselineMonitoring, post);
    input.peakConnected = s.peakConnected;
    input.peakAuthenticated = s.peakAuthenticated;
    input.peakInWorld = s.peakInWorld;
    s.criteria = EvaluateCriteria(input);
    s.overallResult = ComputeOverallResult(input, s.criteria, s.resultReason);
    s.memory = ComputeMemoryTrend(input);
    s.findings = AnalyzeBottlenecks(input, s.memory);
    s.stabilityFindings = BuildStabilityFindings(input, s.memory);

    s.loadStageIndex = m_loadTest.CurrentStageIndex();
    s.loadStageTarget = m_loadTest.CurrentTarget();
    s.loadStageElapsedMs = m_loadTest.ElapsedMs(nowMs);
    s.loadStageDurationMs = static_cast<int>(m_loadTest.StageDurationMs());
    s.loadStages = m_loadTest.Results();

    std::lock_guard lock(m_snapshotMutex);
    m_snapshot = std::move(s);
}

void BotManager::EngineLoop()
{
    LogInfo("ENGINE", "Engine loop started");
    m_lastSchedulerMs = 0;
    m_lastTickMs = 0;
    m_lastRateMs = 0;
    m_lastResourceMs = 0;
    m_lastSnapshotMs = 0;
    while (!m_shutdownRequested.load())
    {
        std::int64_t now = NowMs();
        if (m_lastTickMs > 0)
        {
            double gap = static_cast<double>(now - m_lastTickMs);
            if (gap > m_eventLoopMaxGapMs) m_eventLoopMaxGapMs = gap;
        }
        m_lastTickMs = now;

        if (m_emergencyRequested.exchange(false))
        {
            if (m_testActive || !m_bots.empty()) StopInternal(true, false);
        }

        ProcessCommands();
        m_net.Service([this](ENetEvent& event) { HandleEnetEvent(event); });

        if (now - m_lastSchedulerMs >= 20)
        {
            m_lastSchedulerMs = now;
            RunScheduler(now);
            PublishSnapshot(now, false);
        }

        m_net.Flush();
        std::int64_t spent = NowMs() - now;
        if (spent < 2) std::this_thread::sleep_for(std::chrono::milliseconds(2 - spent));
        else if (spent < 5) std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    LogInfo("ENGINE", "Engine loop stopped");
}
}
