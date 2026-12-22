#pragma once

#include "../Authentication/GuestAuth.hpp"
#include "../Core/Common.hpp"

#include <enet/enet.h>
#include <string>

namespace mb
{
enum class BotState
{
    Created = 0,
    Connecting,
    Authenticating,
    Connected,
    JoiningWorld,
    InWorld,
    Disconnected,
    Reconnecting,
    Failed,
    Stopped
};

inline const char* BotStateName(BotState state)
{
    switch (state)
    {
    case BotState::Created: return "Created";
    case BotState::Connecting: return "Connecting";
    case BotState::Authenticating: return "Authenticating";
    case BotState::Connected: return "Connected";
    case BotState::JoiningWorld: return "JoiningWorld";
    case BotState::InWorld: return "InWorld";
    case BotState::Disconnected: return "Disconnected";
    case BotState::Reconnecting: return "Reconnecting";
    case BotState::Failed: return "Failed";
    case BotState::Stopped: return "Stopped";
    }
    return "Unknown";
}

enum class ConnTarget
{
    None = 0,
    Master,
    GameServer
};

struct BotSession
{
    std::uint32_t id = 0;
    GuestIdentity identity;
    BotState state = BotState::Created;
    ConnTarget target = ConnTarget::None;
    ENetPeer* peer = nullptr;
    int shardIndex = -1;

    bool transportConnected = false;
    bool authOk = false;
    bool authAttempted = false;
    bool authFlowResolved = false;
    bool enterGameSent = false;
    bool lobbyReady = false;
    bool intentionalStop = false;
    bool reconnecting = false;
    bool joinAccounted = false;
    bool joinQueued = false;
    bool inWorldAccounted = false;
    bool hasPosition = false;
    bool pingOutstanding = false;
    bool lastFailedMarkedFull = false;
    bool authRetryPending = false;

    int reconnectAttempts = 0;
    int joinAttempts = 0;
    int joinRedirects = 0;
    int authRetries = 0;

    std::uint32_t token = 0;
    std::uint32_t uid = 0;
    std::int32_t netId = 0;
    std::uint32_t logonMode = 1;

    std::string displayName;
    std::string assignedServer;
    std::string advertisedServer;
    std::string doorId;
    std::string pendingWorld;
    std::string currentWorld;
    std::string lastJoinWorld;
    std::string lastFailedWorld;
    std::string lastError;
    std::string lastServerMessage;
    std::string pendingChatText;
    std::string pendingChatNonce;

    std::uint64_t pingNonce = 0;
    std::uint64_t pendingPingSentMs = 0;
    std::uint64_t pendingChatSentMs = 0;

    std::int64_t connectionStartedMs = 0;
    std::int64_t connectedAtMs = 0;
    std::int64_t authStartedMs = 0;
    std::int64_t authAcceptedAtMs = 0;
    std::int64_t lastActivityMs = 0;
    std::int64_t enterGameSentMs = 0;
    std::int64_t nextEnterGameMs = 0;
    std::int64_t nextReconnectMs = 0;
    std::int64_t nextMoveMs = 0;
    std::int64_t nextChatMs = 0;
    std::int64_t nextPingMs = 0;
    std::int64_t joinStartedMs = 0;
    std::int64_t joinCooldownUntilMs = 0;
    std::int64_t lastMoveSentMs = 0;

    float x = 0.0f;
    float y = 0.0f;
};
}
