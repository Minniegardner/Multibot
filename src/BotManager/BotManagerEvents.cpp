#include "BotManager.hpp"

#include "../Core/Logger.hpp"

#include <cstdlib>
#include <cstring>

namespace mb
{
namespace
{
constexpr int kMaxAuthRetries = 40;

bool IsTransientAuthFailure(const BotSession& bot, const std::string& reason)
{
    const std::string lower = ToLower(reason);
    if (lower.find("banned") != std::string::npos ||
        lower.find("suspended") != std::string::npos ||
        lower.find("blacklisted") != std::string::npos ||
        lower.find("guest accounts are disabled") != std::string::npos ||
        lower.find("server protection") != std::string::npos ||
        lower.find("invalid login") != std::string::npos ||
        lower.find("that growid") != std::string::npos ||
        lower.find("max accounts") != std::string::npos ||
        lower.find("too many accounts") != std::string::npos ||
        lower.find("account file") != std::string::npos)
        return false;
    if (lower.find("re-connect") != std::string::npos ||
        lower.find("reconnect") != std::string::npos ||
        lower.find("try again") != std::string::npos ||
        lower.find("too many people logging in") != std::string::npos ||
        lower.find("initializing") != std::string::npos ||
        lower.find("re-syncing") != std::string::npos ||
        lower.find("currently busy") != std::string::npos ||
        lower.find("high load") != std::string::npos ||
        lower.find("session rejected") != std::string::npos ||
        lower.find("session validation failed") != std::string::npos)
        return true;
    if (!bot.authFlowResolved && lower.find("connection closed") != std::string::npos)
        return true;
    if (bot.target == ConnTarget::Master && !bot.authFlowResolved && lower.find("logon_fail") != std::string::npos)
        return true;
    return false;
}

int ParseNumberAfter(const std::string& text, const std::string& marker)
{
    std::string lowerText = ToLower(text);
    std::string lowerMarker = ToLower(marker);
    std::size_t pos = lowerText.find(lowerMarker);
    if (pos == std::string::npos) return 0;
    pos += lowerMarker.size();
    while (pos < text.size() && !std::isdigit(static_cast<unsigned char>(text[pos]))) ++pos;
    if (pos >= text.size()) return 0;
    int value = 0;
    while (pos < text.size() && std::isdigit(static_cast<unsigned char>(text[pos])))
    {
        value = value * 10 + (text[pos] - '0');
        if (value > 1000000) break;
        ++pos;
    }
    return value;
}

std::string FindDesignatedWorldInText(const WorldManager& worlds, const std::string& text)
{
    std::string lower = ToLower(text);
    std::string best;
    for (const auto& name : worlds.Names())
    {
        std::string lowerName = ToLower(name);
        if (lower.find(lowerName) != std::string::npos && lowerName.size() > best.size())
            best = name;
    }
    return best;
}

std::string FindWorldToken(const std::string& normalized)
{
    std::size_t pos = normalized.find("World ");
    if (pos == std::string::npos) return {};
    pos += 6;
    std::size_t end = pos;
    while (end < normalized.size() && (std::isalnum(static_cast<unsigned char>(normalized[end])) || normalized[end] == '_'))
        ++end;
    if (end == pos) return {};
    return normalized.substr(pos, end - pos);
}

std::vector<std::string> SplitPipe(const std::string& value)
{
    return Split(value, '|');
}

std::string FindTextFieldRest(const std::string& text, const std::string& key)
{
    const std::string prefix = key + "|";
    for (const auto& line : SplitLines(text))
    {
        if (line.rfind(prefix, 0) == 0) return line.substr(prefix.size());
    }
    return {};
}

std::string AdjustGuestDisplayName(const std::string& reported, const std::string& guestBase)
{
    if (guestBase.empty()) return reported;
    if (reported.empty()) return guestBase;
    std::size_t sep = reported.rfind('_');
    if (sep != std::string::npos && sep + 1 < reported.size())
    {
        bool digits = true;
        for (std::size_t i = sep + 1; i < reported.size(); ++i)
        {
            if (!std::isdigit(static_cast<unsigned char>(reported[i]))) { digits = false; break; }
        }
        if (digits) return guestBase + "_" + reported.substr(sep + 1);
    }
    return reported;
}
}

void BotManager::HandleEnetEvent(ENetEvent& event)
{
    if (!event.peer)
    {
        if (event.type == ENET_EVENT_TYPE_RECEIVE && event.packet)
        {
            enet_packet_destroy(event.packet);
            event.packet = nullptr;
        }
        return;
    }
    const std::int64_t now = NowMs();
    if (event.type == ENET_EVENT_TYPE_CONNECT)
    {
        if (BotSession* bot = FindBotByPeer(event.peer)) HandleConnect(*bot, now);
    }
    else if (event.type == ENET_EVENT_TYPE_RECEIVE)
    {
        if (BotSession* bot = FindBotByPeer(event.peer))
        {
            if (event.packet) HandleReceive(*bot, event.packet, now);
        }
        if (event.packet)
        {
            enet_packet_destroy(event.packet);
            event.packet = nullptr;
        }
    }
    else if (event.type == ENET_EVENT_TYPE_DISCONNECT)
    {
        std::uint32_t botId = event.data;
        if (botId == 0) botId = static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(event.peer->data));
        if (BotSession* bot = FindBot(botId))
        {
            if (bot->peer == event.peer)
                HandleDisconnect(*bot, now);
        }
    }
}

void BotManager::HandleConnect(BotSession& bot, std::int64_t nowMs)
{
    bot.transportConnected = true;
    bot.connectedAtMs = nowMs;
    bot.lastActivityMs = nowMs;
    if (bot.connectionStartedMs > 0)
        m_metrics.AddConnectLatency(static_cast<double>(nowMs - bot.connectionStartedMs));
    m_metrics.Totals().connectionSuccesses++;

    if (bot.target == ConnTarget::Master)
    {
        bot.state = BotState::Authenticating;
        if (!bot.authAttempted || bot.authFlowResolved)
        {
            bot.authAttempted = true;
            bot.authFlowResolved = false;
            bot.authStartedMs = nowMs;
            m_metrics.Totals().authAttempts++;
        }
        if (bot.authStartedMs == 0) bot.authStartedMs = nowMs;
        bot.lastError.clear();
        SendText(bot, proto::kNetMessageGenericText, BuildMasterLoginText(bot.identity, m_settings.auth));
    }
    else
    {
        bot.state = bot.pendingWorld.empty() ? BotState::Authenticating : BotState::JoiningWorld;
        if (bot.authStartedMs == 0) bot.authStartedMs = nowMs;
        SendText(bot, proto::kNetMessageGenericText,
            BuildGameRedirectLoginText(bot.identity, m_settings.auth, bot.token, bot.uid, bot.logonMode, bot.doorId));
    }
}

void BotManager::HandleReceive(BotSession& bot, ENetPacket* packet, std::int64_t nowMs)
{
    if (!packet || !packet->data || packet->dataLength < 4) return;
    bot.lastActivityMs = nowMs;
    ParsedPacket parsed;
    if (!ParseServerPacket(packet->data, packet->dataLength, parsed)) return;
    if (parsed.msgType == proto::kNetMessageGamePacket)
    {
        if (parsed.isCallFunction) HandleVariant(bot, parsed, nowMs);
        else HandleGamePacket(bot, parsed, nowMs);
    }
    else if (parsed.msgType == proto::kNetMessageGenericText || parsed.msgType == proto::kNetMessageGameMessage)
    {
        HandleTextPacket(bot, parsed.text, nowMs);
    }
}

void BotManager::HandleDisconnect(BotSession& bot, std::int64_t nowMs)
{
    m_net.ForgetPeer(bot.shardIndex);
    bot.peer = nullptr;
    bot.shardIndex = -1;
    const bool wasConnected = bot.transportConnected;
    bot.transportConnected = false;
    const bool wasAuth = bot.authOk;
    if (wasAuth)
    {
        if (!bot.assignedServer.empty())
        {
            auto it = m_subservers.find(bot.assignedServer);
            if (it != m_subservers.end() && it->second.liveAuthenticated > 0) it->second.liveAuthenticated--;
        }
        bot.authOk = false;
    }
    if (bot.intentionalStop || m_stopPending)
    {
        if (bot.state == BotState::JoiningWorld && bot.joinAccounted)
        {
            m_worlds.OnJoinCancelled(bot.pendingWorld);
            bot.joinAccounted = false;
        }
        if (bot.inWorldAccounted)
        {
            m_worlds.OnLeaveWorld(bot.currentWorld);
            bot.inWorldAccounted = false;
        }
        bot.pendingWorld.clear();
        bot.currentWorld.clear();
        if (bot.state != BotState::Failed)
            bot.state = m_stopDisconnectOnly ? BotState::Disconnected : BotState::Stopped;
        return;
    }

    if (bot.joinAccounted)
    {
        m_worlds.OnJoinFailure(bot.pendingWorld, "disconnected during world join", false, 0, nowMs);
        m_metrics.Totals().worldJoinFailures++;
        if (!bot.assignedServer.empty()) Subserver(bot.assignedServer).joinFailures++;
        bot.lastFailedWorld = bot.pendingWorld;
        bot.joinAccounted = false;
        bot.pendingWorld.clear();
    }
    if (bot.inWorldAccounted)
    {
        m_worlds.OnLeaveWorld(bot.currentWorld);
        bot.inWorldAccounted = false;
        bot.currentWorld.clear();
    }
    const bool pendingAuth = bot.authAttempted && !bot.authFlowResolved;
    std::string reason = bot.lastError.empty() ? "connection closed by server" : bot.lastError;
    if (pendingAuth && !m_stopPending && bot.authRetries < kMaxAuthRetries && IsTransientAuthFailure(bot, reason))
    {
        m_consistency.UnregisterSession(bot.id);
        ScheduleAuthRetry(bot, reason, nowMs);
        return;
    }
    if (pendingAuth)
    {
        m_metrics.Totals().authFailures++;
        bot.authFlowResolved = true;
        if (!bot.assignedServer.empty()) Subserver(bot.assignedServer).authFailures++;
    }
    m_consistency.UnregisterSession(bot.id);

    const bool established = wasConnected && (wasAuth || bot.state == BotState::Connected ||
        bot.state == BotState::JoiningWorld || bot.state == BotState::InWorld || bot.state == BotState::Authenticating);
    if (established)
    {
        m_metrics.Totals().disconnectsTotal++;
        m_metrics.Totals().unexpectedDisconnects++;
        if (!bot.assignedServer.empty()) Subserver(bot.assignedServer).unexpectedDisconnects++;
        m_metrics.RecordError("Unexpected disconnect: " + reason);
        ScheduleReconnectOrFail(bot, reason, nowMs, BotState::Disconnected);
    }
    else
    {
        m_metrics.Totals().connectionFailures++;
        m_metrics.RecordError("Connection closed before connect: " + reason);
        ScheduleReconnectOrFail(bot, reason, nowMs, BotState::Failed);
    }
}

void BotManager::HandleVariant(BotSession& bot, const ParsedPacket& packet, std::int64_t nowMs)
{
    const std::string& fn = packet.functionName;
    const auto& variants = packet.variants;
    if (fn.rfind("OnSuperMainStartAcceptLogon", 0) == 0)
    {
        HandleAuthAccepted(bot, nowMs);
    }
    else if (fn == "OnSendToServer")
    {
        HandleRedirect(bot, variants, bot.target == ConnTarget::Master, nowMs);
    }
    else if (fn == "OnConsoleMessage")
    {
        if (variants.size() > 1) HandleServerMessage(bot, variants[1].GetString(), nowMs);
    }
    else if (fn == "OnFailedToEnterWorld")
    {
        if (bot.state == BotState::JoiningWorld || bot.joinAccounted || !bot.pendingWorld.empty())
        {
            HandleJoinFailure(bot, "server rejected world entry", false, 0, nowMs);
        }
    }
    else if (fn == "OnSpawn")
    {
        if (variants.size() > 1) HandleSpawn(bot, variants[1].GetString(), nowMs);
    }
    else if (fn == "OnSetPos")
    {
        HandleSetPos(bot, variants, nowMs);
    }
    else if (fn == "OnRequestWorldSelectMenu")
    {
        bot.lobbyReady = true;
        if (bot.state == BotState::InWorld)
        {
            std::string oldWorld = bot.currentWorld.empty() ? std::string("(world)") : bot.currentWorld;
            m_consistency.RecordUnexpectedWorldExit(oldWorld, "server returned world select menu");
            if (bot.inWorldAccounted)
            {
                m_worlds.OnLeaveWorld(bot.currentWorld);
                bot.inWorldAccounted = false;
            }
            bot.currentWorld.clear();
            bot.state = BotState::Connected;
        }
        bot.lastActivityMs = nowMs;
    }
    else if (fn == "OnTalkBubble")
    {
        HandleTalkBubble(bot, variants, nowMs);
    }
    else if (fn == "SetHasGrowID")
    {
        bot.lastActivityMs = nowMs;
    }
}

void BotManager::HandleTextPacket(BotSession& bot, const std::string& text, std::int64_t nowMs)
{
    if (text.find("action|logon_fail") != std::string::npos)
    {
        std::string reason = bot.lastError.empty() ? "login rejected (action|logon_fail)" : bot.lastError;
        HandleAuthFailure(bot, reason, nowMs);
        return;
    }
    if (text.find("action|log") != std::string::npos)
    {
        std::string msg = FindTextField(text, "msg");
        if (!msg.empty()) HandleServerMessage(bot, msg, nowMs);
        return;
    }
    if (text.find("Unable to log on") != std::string::npos || text.find("Server protection") != std::string::npos ||
        text.find("SERVER PROTECTION") != std::string::npos)
    {
        HandleServerMessage(bot, text, nowMs);
    }
}

void BotManager::HandleGamePacket(BotSession& bot, const ParsedPacket& packet, std::int64_t nowMs)
{
    if (packet.gamePacketType32 == proto::kGamePacketPingRequest)
    {
        const std::uint32_t nonce = static_cast<std::uint32_t>(packet.plantingTree);
        if (bot.pingOutstanding && nonce == static_cast<std::uint32_t>(bot.pingNonce))
        {
            double latency = static_cast<double>(nowMs - static_cast<std::int64_t>(bot.pendingPingSentMs));
            m_metrics.AddPingLatency(latency);
            m_metrics.Totals().pingReplies++;
            bot.pingOutstanding = false;
            bot.lastActivityMs = nowMs;
        }
    }
    else if (packet.gamePacketType32 == proto::kGamePacketState)
    {
        if (bot.netId != 0 && packet.netId == bot.netId)
        {
            bot.x = packet.x;
            bot.y = packet.y;
            bot.hasPosition = true;
        }
    }
}

void BotManager::HandleAuthAccepted(BotSession& bot, std::int64_t nowMs)
{
    if (!bot.transportConnected) return;
    bot.authOk = true;
    bot.lobbyReady = false;
    bot.enterGameSent = false;
    bot.nextEnterGameMs = nowMs + m_settings.scale.enter_game_delay_ms;
    bot.authAcceptedAtMs = nowMs;
    bot.lastActivityMs = nowMs;
    bot.lastError.clear();
    bot.authRetries = 0;
    if (!bot.authFlowResolved)
    {
        m_metrics.Totals().authSuccesses++;
        double latency = bot.authStartedMs > 0 ? static_cast<double>(nowMs - bot.authStartedMs) : 0.0;
        m_metrics.AddAuthLatency(latency);
        bot.authFlowResolved = true;
    }
    if (bot.reconnecting)
    {
        m_metrics.Totals().reconnectSuccesses++;
        bot.reconnecting = false;
    }
    if (!bot.assignedServer.empty())
    {
        auto& sub = Subserver(bot.assignedServer);
        sub.liveAuthenticated++;
        sub.authSuccesses++;
    }
    if (!bot.identity.guestBase.empty())
        m_consistency.RegisterSession(bot.id, bot.uid, bot.displayName.empty() ? bot.identity.guestBase : bot.displayName);
    bot.state = bot.pendingWorld.empty() ? BotState::Connected : BotState::JoiningWorld;
}

void BotManager::ScheduleAuthRetry(BotSession& bot, const std::string& reason, std::int64_t nowMs)
{
    bot.lastError = SanitizeSingleLine(reason, 200);
    if (m_stopPending || bot.authRetries >= kMaxAuthRetries)
    {
        ScheduleReconnectOrFail(bot, bot.lastError, nowMs, BotState::Failed);
        return;
    }
    ++bot.authRetries;
    const std::int64_t delay = static_cast<std::int64_t>(RandomRange(120, 420));
    bot.state = BotState::Reconnecting;
    bot.reconnecting = true;
    bot.authRetryPending = true;
    bot.nextReconnectMs = nowMs + delay;
    bot.target = ConnTarget::None;
    bot.pendingWorld.clear();
    bot.currentWorld.clear();
    bot.lastJoinWorld.clear();
    bot.lastFailedWorld.clear();
    bot.joinAccounted = false;
    bot.joinQueued = false;
    bot.inWorldAccounted = false;
    bot.enterGameSent = false;
    bot.lobbyReady = false;
    bot.authOk = false;
    bot.hasPosition = false;
    bot.pingOutstanding = false;
    bot.pendingChatText.clear();
    bot.pendingChatNonce.clear();
    bot.joinCooldownUntilMs = 0;
    LogInfo("AUTH", "Bot " + std::to_string(bot.id) + " auth retry " + std::to_string(bot.authRetries) + "/" +
        std::to_string(kMaxAuthRetries) + " scheduled in " + std::to_string(delay) + "ms: " + bot.lastError);
}

void BotManager::ScheduleReconnectOrFail(BotSession& bot, const std::string& reason, std::int64_t nowMs, BotState terminalState)
{
    bot.lastError = SanitizeSingleLine(reason, 200);
    bot.authRetries = 0;
    bot.authRetryPending = false;
    if (m_stopPending)
    {
        bot.state = terminalState;
        bot.reconnecting = false;
        bot.nextReconnectMs = 0;
        return;
    }
    if (m_settings.reconnect.enabled && bot.reconnectAttempts < m_settings.reconnect.max_attempts)
    {
        ++bot.reconnectAttempts;
        int shift = std::min(10, bot.reconnectAttempts - 1);
        std::int64_t delay = static_cast<std::int64_t>(m_settings.reconnect.base_delay_ms) << shift;
        delay = std::min<std::int64_t>(delay, m_settings.reconnect.max_delay_ms);
        delay += static_cast<std::int64_t>(RandomRange(0, 250));
        bot.state = BotState::Reconnecting;
        bot.reconnecting = true;
        bot.nextReconnectMs = nowMs + delay;
        bot.target = ConnTarget::None;
        bot.pendingWorld.clear();
        bot.currentWorld.clear();
        bot.lastJoinWorld.clear();
        bot.lastFailedWorld.clear();
        bot.joinAccounted = false;
        bot.joinQueued = false;
        bot.inWorldAccounted = false;
        bot.enterGameSent = false;
        bot.lobbyReady = false;
        bot.authOk = false;
        bot.hasPosition = false;
        bot.pingOutstanding = false;
        bot.pendingChatText.clear();
        bot.pendingChatNonce.clear();
        bot.joinCooldownUntilMs = 0;
        m_metrics.Totals().reconnectAttempts++;
        LogInfo("RECONNECT", "Bot " + std::to_string(bot.id) + " reconnect attempt " +
            std::to_string(bot.reconnectAttempts) + "/" + std::to_string(m_settings.reconnect.max_attempts) +
            " scheduled in " + std::to_string(delay) + "ms: " + bot.lastError);
    }
    else
    {
        bot.state = terminalState;
        bot.reconnecting = false;
        bot.nextReconnectMs = 0;
        if (m_settings.reconnect.enabled && bot.reconnectAttempts >= m_settings.reconnect.max_attempts)
            m_metrics.Totals().reconnectExhausted++;
        LogWarn("BOT", "Bot " + std::to_string(bot.id) + " " + BotStateName(terminalState) + ": " + bot.lastError);
    }
}

void BotManager::HandleConnectFailure(BotSession& bot, const std::string& reason, std::int64_t nowMs)
{
    std::string clean = SanitizeSingleLine(reason, 200);
    m_metrics.Totals().connectionFailures++;
    m_metrics.RecordError(clean);
    if (bot.authAttempted && !bot.authFlowResolved)
    {
        m_metrics.Totals().authFailures++;
        bot.authFlowResolved = true;
        if (!bot.assignedServer.empty()) Subserver(bot.assignedServer).authFailures++;
    }
    if (bot.joinAccounted)
    {
        m_worlds.OnJoinFailure(bot.pendingWorld, clean, false, 0, nowMs);
        m_metrics.Totals().worldJoinFailures++;
        if (!bot.assignedServer.empty()) Subserver(bot.assignedServer).joinFailures++;
        bot.lastFailedWorld = bot.pendingWorld;
        bot.joinAccounted = false;
        bot.pendingWorld.clear();
    }
    if (bot.inWorldAccounted)
    {
        m_worlds.OnLeaveWorld(bot.currentWorld);
        bot.inWorldAccounted = false;
        bot.currentWorld.clear();
    }
    m_consistency.UnregisterSession(bot.id);
    DetachPeer(bot, false);
    ScheduleReconnectOrFail(bot, clean, nowMs, BotState::Failed);
}

void BotManager::HandleAuthFailure(BotSession& bot, const std::string& reason, std::int64_t nowMs)
{
    std::string clean = SanitizeSingleLine(reason, 200);
    if (bot.authAttempted && !bot.authFlowResolved && !m_stopPending &&
        bot.authRetries < kMaxAuthRetries && IsTransientAuthFailure(bot, clean))
    {
        m_consistency.UnregisterSession(bot.id);
        DetachPeer(bot, true);
        ScheduleAuthRetry(bot, clean, nowMs);
        return;
    }
    m_metrics.RecordError(clean);
    if (bot.authAttempted && !bot.authFlowResolved)
    {
        m_metrics.Totals().authFailures++;
        bot.authFlowResolved = true;
        if (!bot.assignedServer.empty()) Subserver(bot.assignedServer).authFailures++;
    }
    if (bot.joinAccounted)
    {
        m_worlds.OnJoinFailure(bot.pendingWorld, clean, false, 0, nowMs);
        m_metrics.Totals().worldJoinFailures++;
        if (!bot.assignedServer.empty()) Subserver(bot.assignedServer).joinFailures++;
        bot.lastFailedWorld = bot.pendingWorld;
        bot.joinAccounted = false;
        bot.pendingWorld.clear();
    }
    if (bot.inWorldAccounted)
    {
        m_worlds.OnLeaveWorld(bot.currentWorld);
        bot.inWorldAccounted = false;
        bot.currentWorld.clear();
    }
    m_consistency.UnregisterSession(bot.id);
    DetachPeer(bot, true);
    ScheduleReconnectOrFail(bot, clean, nowMs, BotState::Failed);
}

void BotManager::HandleRedirect(BotSession& bot, const std::vector<Variant>& variants, bool fromMaster, std::int64_t nowMs)
{
    if (variants.size() < 6)
    {
        if (fromMaster) HandleAuthFailure(bot, "invalid OnSendToServer payload", nowMs);
        else HandleJoinFailure(bot, "invalid OnSendToServer payload", false, 0, nowMs);
        return;
    }
    int port = variants[1].GetInt();
    std::uint32_t token = variants[2].GetUInt();
    std::uint32_t uid = variants[3].GetUInt();
    std::string serverField = variants[4].GetString();
    int logonMode = variants[5].GetInt();
    std::string displayName = variants.size() > 6 ? variants[6].GetString() : std::string();
    auto parts = SplitPipe(serverField);
    std::string ip = !parts.empty() ? parts[0] : std::string();
    std::string doorId = parts.size() > 1 ? parts[1] : std::string();
    if (ip.empty()) ip = m_settings.target.host;
    if (port <= 0 || port > 65535)
    {
        if (fromMaster) HandleAuthFailure(bot, "invalid redirect port", nowMs);
        else HandleJoinFailure(bot, "invalid redirect port", false, 0, nowMs);
        return;
    }
    std::string advertised = ip + ":" + std::to_string(port);
    std::string connectHost = m_settings.target.game_host_override.empty() ? ip : m_settings.target.game_host_override;
    if (m_settings.target.game_host_override.empty() && IsLoopbackHost(m_settings.target.host))
        connectHost = "127.0.0.1";
    if (fromMaster)
    {
        bot.uid = uid;
        bot.token = token;
        bot.logonMode = static_cast<std::uint32_t>(std::max(1, logonMode));
        bot.doorId = doorId;
        bot.advertisedServer = advertised;
        bot.assignedServer = advertised;
        if (!displayName.empty()) bot.displayName = AdjustGuestDisplayName(displayName, bot.identity.guestBase);
        else bot.displayName = bot.identity.guestBase;
        DetachPeer(bot, true);
        BeginConnect(bot, ConnTarget::GameServer, connectHost, static_cast<std::uint16_t>(port), nowMs);
        LogInfo("AUTH", "Bot " + std::to_string(bot.id) + " redirected by Master to " + advertised +
            " uid=" + std::to_string(uid) + " lmode=" + std::to_string(bot.logonMode));
    }
    else
    {
        if (bot.joinRedirects >= 4)
        {
            HandleJoinFailure(bot, "too many world transfer redirects", false, 0, nowMs);
            return;
        }
        bot.joinRedirects++;
        bot.uid = uid;
        bot.token = token;
        bot.logonMode = static_cast<std::uint32_t>(std::max(2, logonMode));
        bot.doorId = doorId;
        bot.advertisedServer = advertised;
        bot.assignedServer = advertised;
        m_consistency.UnregisterSession(bot.id);
        DetachPeer(bot, true);
        bot.state = BotState::JoiningWorld;
        BeginConnect(bot, ConnTarget::GameServer, connectHost, static_cast<std::uint16_t>(port), nowMs);
        LogInfo("WORLD", "Bot " + std::to_string(bot.id) + " world transfer redirect to " + advertised +
            " world=" + bot.pendingWorld);
    }
}

void BotManager::HandleSpawn(BotSession& bot, const std::string& spawnData, std::int64_t nowMs)
{
    if (spawnData.empty()) return;
    std::string netField = FindTextField(spawnData, "netID");
    int parsedNetId = netField.empty() ? 0 : std::atoi(netField.c_str());
    if (bot.netId != 0 && parsedNetId != 0 && parsedNetId != bot.netId)
        return;
    if (parsedNetId != 0) bot.netId = parsedNetId;
    std::string pos = FindTextFieldRest(spawnData, "posXY");
    if (!pos.empty())
    {
        auto xy = SplitPipe(pos);
        if (xy.size() >= 2)
        {
            float px = static_cast<float>(std::atof(xy[0].c_str()));
            float py = static_cast<float>(std::atof(xy[1].c_str()));
            bot.x = px;
            bot.y = py;
            bot.hasPosition = true;
        }
    }
    if (!bot.hasPosition && bot.netId == 0) return;

    if (!bot.pendingWorld.empty())
    {
        std::string world = bot.pendingWorld;
        double latency = bot.joinStartedMs > 0 ? static_cast<double>(nowMs - bot.joinStartedMs) : 0.0;
        if (bot.joinAccounted)
        {
            m_worlds.OnJoinSuccess(world, latency);
            m_metrics.Totals().worldJoinSuccesses++;
            m_metrics.AddJoinLatency(latency);
            if (!bot.assignedServer.empty()) Subserver(bot.assignedServer).joinSuccesses++;
            bot.joinAccounted = false;
        }
        bot.currentWorld = world;
        bot.inWorldAccounted = true;
        bot.pendingWorld.clear();
        bot.state = BotState::InWorld;
        bot.lobbyReady = false;
        bot.joinAttempts = 0;
        bot.joinRedirects = 0;
        bot.lastFailedWorld.clear();
        bot.lastFailedMarkedFull = false;
        bot.lastActivityMs = nowMs;
        if (m_worlds.HasWorld(world))
            m_consistency.RecordWorldJoinSuccess(world, m_worlds.InWorldCount(world));
        ScheduleNextMove(bot, nowMs, true);
        ScheduleNextChat(bot, nowMs, true);
        bot.nextPingMs = nowMs + static_cast<std::int64_t>(RandomRange(500, static_cast<std::uint32_t>(std::max(1000, m_settings.operations.ping_interval_ms))));
        if (m_metrics.Totals().worldJoinSuccesses <= 10 || m_metrics.Totals().worldJoinSuccesses % 100 == 0)
            LogInfo("WORLD", "Bot " + std::to_string(bot.id) + " joined " + world + " in " + FormatMs(latency) +
                " (total joins=" + std::to_string(m_metrics.Totals().worldJoinSuccesses) + ")");
    }
    else
    {
        std::string world = FindDesignatedWorldInText(m_worlds, bot.lastServerMessage);
        if (world.empty())
        {
            std::string consoleWorld = FindWorldToken(NormalizeStrippedText(bot.lastServerMessage));
            if (!consoleWorld.empty()) world = consoleWorld;
        }
        if (world.empty()) world = "(auto)";
        bot.currentWorld = world;
        bot.inWorldAccounted = false;
        bot.state = BotState::InWorld;
        bot.lobbyReady = false;
        bot.joinAccounted = false;
        bot.lastActivityMs = nowMs;
        if (m_worlds.HasWorld(world))
        {
            m_worlds.OnAutoEnterWorld(world);
            bot.inWorldAccounted = true;
            bot.joinAttempts = 0;
            bot.joinRedirects = 0;
            bot.lastFailedWorld.clear();
            bot.lastFailedMarkedFull = false;
            double latency = bot.authAcceptedAtMs > 0 ? static_cast<double>(nowMs - bot.authAcceptedAtMs) : 0.0;
            m_metrics.Totals().worldJoinAttempts++;
            m_metrics.Totals().worldJoinSuccesses++;
            m_metrics.AddJoinLatency(latency);
            if (!bot.assignedServer.empty()) Subserver(bot.assignedServer).joinSuccesses++;
            m_consistency.RecordWorldJoinSuccess(world, m_worlds.InWorldCount(world));
        }
        ScheduleNextMove(bot, nowMs, true);
        ScheduleNextChat(bot, nowMs, true);
        bot.nextPingMs = nowMs + static_cast<std::int64_t>(RandomRange(500, static_cast<std::uint32_t>(std::max(1000, m_settings.operations.ping_interval_ms))));
    }
}

void BotManager::HandleSetPos(BotSession& bot, const std::vector<Variant>& variants, std::int64_t nowMs)
{
    if (variants.size() < 2) return;
    const Variant& v = variants[1];
    if (v.kind == VariantKind::Vec2 || v.kind == VariantKind::Vec3)
    {
        bot.x = v.f1;
        bot.y = v.f2;
        bot.hasPosition = true;
    }
    else if (v.kind == VariantKind::Float)
    {
        bot.x = v.f1;
        if (variants.size() > 2) bot.y = variants[2].GetFloat();
        bot.hasPosition = true;
    }
    if (bot.lastMoveSentMs > 0 && nowMs - bot.lastMoveSentMs < 1500)
        m_metrics.Totals().movementRefunds++;
    bot.lastActivityMs = nowMs;
}

void BotManager::HandleTalkBubble(BotSession& bot, const std::vector<Variant>& variants, std::int64_t nowMs)
{
    if (variants.size() < 3) return;
    std::string text = variants[2].GetString();
    if (bot.pendingChatText.empty()) return;
    if (text.find(bot.pendingChatText) == std::string::npos) return;
    double latency = static_cast<double>(nowMs - static_cast<std::int64_t>(bot.pendingChatSentMs));
    m_metrics.AddChatLatency(latency);
    m_metrics.Totals().chatEchoes++;
    bot.pendingChatText.clear();
    bot.pendingChatNonce.clear();
    bot.lastActivityMs = nowMs;
}

void BotManager::HandleServerMessage(BotSession& bot, const std::string& message, std::int64_t nowMs)
{
    std::string clean = SanitizeSingleLine(message, 300);
    std::string normalized = SanitizeSingleLine(NormalizeStrippedText(clean), 300);
    std::string lower = ToLower(normalized);
    bot.lastServerMessage = clean;
    m_consistency.RecordServerMessage(clean);

    bool authPhase = bot.state == BotState::Connecting || bot.state == BotState::Authenticating || bot.target == ConnTarget::Master;
    bool authError = lower.find("unable to log on") != std::string::npos ||
                     lower.find("server protection") != std::string::npos ||
                     lower.find("too many people logging in") != std::string::npos ||
                     lower.find("server is full") != std::string::npos ||
                     lower.find("maximum capacity") != std::string::npos ||
                     lower.find("guest accounts are disabled") != std::string::npos ||
                     lower.find("server is currently initializing") != std::string::npos ||
                     lower.find("that growid") != std::string::npos ||
                     lower.find("login server is currently busy") != std::string::npos ||
                     lower.find("session validation failed") != std::string::npos ||
                     lower.find("session rejected") != std::string::npos ||
                     lower.find("invalid login") != std::string::npos ||
                     lower.find("too many accounts") != std::string::npos ||
                     lower.find("banned") != std::string::npos ||
                     lower.find("suspended") != std::string::npos ||
                     lower.find("blacklisted") != std::string::npos ||
                     lower.find("account file") != std::string::npos;
    if ((authPhase || bot.state == BotState::Failed) && authError)
    {
        bot.lastError = normalized;
        m_metrics.RecordError(normalized);
        LogWarn("AUTH", "Bot " + std::to_string(bot.id) + " auth message: " + normalized);
    }
    else if (authError)
    {
        m_metrics.RecordError(normalized);
    }

    bool fullMessage = (lower.find("already has") != std::string::npos &&
        (lower.find("people in it") != std::string::npos || lower.find("people") != std::string::npos));
    if (fullMessage)
    {
        int capacity = ParseNumberAfter(normalized, "already has");
        std::string world = FindDesignatedWorldInText(m_worlds, normalized);
        if (bot.joinAccounted && !bot.pendingWorld.empty() && bot.state == BotState::JoiningWorld)
        {
            HandleJoinFailure(bot, normalized, true, static_cast<std::uint32_t>(std::max(0, capacity)), nowMs);
        }
        else if (!bot.lastFailedMarkedFull)
        {
            std::string markWorld = !bot.lastFailedWorld.empty() ? bot.lastFailedWorld : (!bot.pendingWorld.empty() ? bot.pendingWorld : world);
            if (!markWorld.empty())
            {
                m_worlds.MarkWorldFull(markWorld, static_cast<std::uint32_t>(std::max(0, capacity)), nowMs);
                m_metrics.Totals().worldFullResponses++;
                bot.lastFailedWorld = markWorld;
                bot.lastFailedMarkedFull = true;
                m_metrics.RecordError(normalized);
                if (m_joinFailureLogCount < 20)
                {
                    LogWarn("WORLD", "World " + markWorld + " reported full (capacity=" + std::to_string(capacity) + ")");
                    m_joinFailureLogCount++;
                }
            }
        }
        SetFeedback("World full response observed: " + normalized);
        return;
    }

    if (lower.find("that world is full, you are") != std::string::npos || lower.find("world is full, you are") != std::string::npos)
    {
        int position = ParseNumberAfter(normalized, "you are");
        std::string world = !bot.pendingWorld.empty() ? bot.pendingWorld : bot.lastJoinWorld;
        if (bot.joinAccounted && !bot.pendingWorld.empty() && bot.state == BotState::JoiningWorld)
        {
            HandleJoinFailure(bot, normalized + " (queue position " + std::to_string(position) + ")", true, 0, nowMs);
        }
        else if (!bot.lastFailedMarkedFull && !world.empty())
        {
            m_worlds.MarkWorldFull(world, 0, nowMs);
            m_metrics.Totals().worldFullResponses++;
            bot.lastFailedWorld = world;
            bot.lastFailedMarkedFull = true;
            m_metrics.RecordError(normalized);
        }
        SetFeedback("World full queue response observed on " + world + "; redistributing eligible bots.");
        return;
    }

    if (lower.find("world ") != std::string::npos && lower.find("entered") != std::string::npos &&
        lower.find("there are") != std::string::npos && lower.find("other people here") != std::string::npos)
    {
        std::string world = FindDesignatedWorldInText(m_worlds, normalized);
        if (world.empty())
        {
            std::string token = FindWorldToken(normalized);
            if (m_worlds.HasWorld(token)) world = token;
        }
        int people = ParseNumberAfter(normalized, "there are");
        if (!world.empty())
            m_consistency.RecordServerWorldPopulation(world, people, m_worlds.InWorldCount(world));
        return;
    }

    if (lower.find("spam detected") != std::string::npos)
    {
        m_metrics.Totals().chatFailures++;
        if (!bot.pendingChatText.empty())
        {
            bot.pendingChatText.clear();
            bot.pendingChatNonce.clear();
        }
        m_metrics.RecordError(normalized);
        return;
    }

    static const char* errorKeywords[] = {
        "unable", "failed", "rejected", "not allowed", "busy", "high load", "overloaded",
        "protection", "too many", "already on", "spam", "not found", "inaccessible",
        "cannot", "error", "no dungeon server", "disconnected", "initializing", "please try again"
    };
    for (const char* keyword : errorKeywords)
    {
        if (lower.find(keyword) != std::string::npos)
        {
            m_metrics.RecordError(normalized);
            if (bot.state == BotState::JoiningWorld && bot.lastError.empty()) bot.lastError = normalized;
            break;
        }
    }
}

void BotManager::HandleJoinFailure(BotSession& bot, const std::string& reason, bool isFull, std::uint32_t capacity, std::int64_t nowMs)
{
    std::string clean = SanitizeSingleLine(reason, 200);
    std::string world = !bot.pendingWorld.empty() ? bot.pendingWorld : bot.lastJoinWorld;
    bool hadAccounted = bot.joinAccounted;
    if (bot.joinAccounted && !bot.pendingWorld.empty())
    {
        m_worlds.OnJoinFailure(bot.pendingWorld, clean, isFull, capacity, nowMs);
        m_metrics.Totals().worldJoinFailures++;
        if (isFull) m_metrics.Totals().worldFullResponses++;
        if (!bot.assignedServer.empty()) Subserver(bot.assignedServer).joinFailures++;
        bot.joinAccounted = false;
    }
    else if (isFull && !bot.lastFailedMarkedFull)
    {
        std::string markWorld = !world.empty() ? world : bot.pendingWorld;
        if (!markWorld.empty())
        {
            m_worlds.MarkWorldFull(markWorld, capacity, nowMs);
            m_metrics.Totals().worldFullResponses++;
        }
    }
    if (!world.empty())
    {
        bot.lastFailedWorld = world;
        bot.lastJoinWorld = world;
    }
    if (isFull) bot.lastFailedMarkedFull = true;
    bot.pendingWorld.clear();
    bot.joinStartedMs = 0;
    if (bot.inWorldAccounted)
    {
        m_worlds.OnLeaveWorld(bot.currentWorld);
        bot.inWorldAccounted = false;
    }
    bot.currentWorld.clear();
    if (bot.transportConnected && bot.authOk)
    {
        bot.state = BotState::Connected;
        bot.lobbyReady = true;
    }
    bot.joinCooldownUntilMs = nowMs + 300;
    m_metrics.RecordError(clean);
    if (m_joinFailureLogCount < 20)
    {
        LogWarn("WORLD", "Bot " + std::to_string(bot.id) + " join failed world=" + world + " reason=" + clean);
        ++m_joinFailureLogCount;
    }
    if (m_joinFailureLogCount == 1)
        SetFeedback("World join failed: " + clean);
    (void)hadAccounted;
}
}
