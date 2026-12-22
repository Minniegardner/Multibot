#include "ENetTransport.hpp"

#include "../Core/Logger.hpp"

#include <algorithm>

namespace mb
{
ENetTransport::ENetTransport() = default;

ENetTransport::~ENetTransport()
{
    Shutdown();
}

bool ENetTransport::Init()
{
    if (m_initialized) return true;
    if (enet_initialize() != 0)
    {
        LogError("ENET", "enet_initialize failed");
        return false;
    }
    m_initialized = true;
    return true;
}

void ENetTransport::Shutdown()
{
    for (auto& shard : m_shards)
    {
        if (shard.host)
        {
            ENetEvent event{};
            while (enet_host_service(shard.host, &event, 0) > 0)
            {
                if (event.type == ENET_EVENT_TYPE_RECEIVE && event.packet) enet_packet_destroy(event.packet);
            }
            for (ENetPeer* peer = shard.host->peers; peer < &shard.host->peers[shard.host->peerCount]; ++peer)
            {
                if (peer->state != ENET_PEER_STATE_DISCONNECTED && peer->state != ENET_PEER_STATE_ZOMBIE)
                    enet_peer_disconnect_now(peer, 0);
            }
            enet_host_flush(shard.host);
            enet_host_destroy(shard.host);
            shard.host = nullptr;
        }
        shard.assigned = 0;
    }
    m_shards.clear();
    if (m_initialized)
    {
        enet_deinitialize();
        m_initialized = false;
    }
}

std::string ENetTransport::NextLoopbackAddress()
{
    std::uint32_t i = m_nextLoopbackIndex++;
    std::uint32_t a = 1 + ((i >> 16) % 254);
    std::uint32_t b = (i >> 8) & 0xFF;
    std::uint32_t c = i & 0xFF;
    if (c == 0)
    {
        b = (b + 1) & 0xFF;
        c = 1;
    }
    return "127." + std::to_string(a) + "." + std::to_string(b) + "." + std::to_string(c);
}

ENetTransport::Shard* ENetTransport::EnsureShard(bool loopbackBound)
{
    constexpr int kUnboundShardCapacity = 4000;
    constexpr int kLoopbackShardCapacity = 3;
    const int capacity = loopbackBound ? kLoopbackShardCapacity : kUnboundShardCapacity;
    for (auto& shard : m_shards)
    {
        if (shard.host && shard.loopbackBound == loopbackBound && shard.assigned < shard.capacity) return &shard;
    }
    Shard shard;
    shard.capacity = capacity;
    shard.loopbackBound = loopbackBound;
    if (loopbackBound)
    {
        const std::string localIp = NextLoopbackAddress();
        ENetAddress bindAddress{};
        bindAddress.port = 0;
        if (enet_address_set_host(&bindAddress, localIp.c_str()) != 0)
        {
            LogError("ENET", "Failed to resolve loopback source address " + localIp);
            return nullptr;
        }
        shard.host = enet_host_create(&bindAddress, static_cast<std::size_t>(shard.capacity), 2, 0, 0);
        if (!shard.host)
        {
            LogError("ENET", "Failed to create loopback host " + localIp);
            return nullptr;
        }
        enet_socket_set_option(shard.host->socket, ENET_SOCKOPT_RCVBUF, 16384);
        enet_socket_set_option(shard.host->socket, ENET_SOCKOPT_SNDBUF, 16384);
    }
    else
    {
        shard.host = enet_host_create(nullptr, static_cast<std::size_t>(shard.capacity), 2, 0, 0);
        if (!shard.host)
        {
            LogError("ENET", "enet_host_create failed");
            return nullptr;
        }
    }
    shard.host->checksum = enet_crc32;
    enet_host_compress_with_range_coder(shard.host);
    m_shards.push_back(shard);
    return &m_shards.back();
}

ENetTransport::ConnectResult ENetTransport::Connect(const std::string& host, std::uint16_t port, void* userData, bool bindLoopbackSource)
{
    ConnectResult result;
    if (!m_initialized)
    {
        result.error = "ENet not initialized";
        return result;
    }
    Shard* shard = EnsureShard(bindLoopbackSource);
    if (!shard)
    {
        result.error = "No ENet shard available";
        return result;
    }
    ENetAddress address{};
    address.port = port;
    if (enet_address_set_host(&address, host.c_str()) != 0)
    {
        result.error = "Failed to resolve host " + host;
        return result;
    }
    ENetPeer* peer = enet_host_connect(shard->host, &address, 2, 0);
    if (!peer)
    {
        result.error = "enet_host_connect failed";
        return result;
    }
    peer->data = userData;
    peer->eventData = static_cast<enet_uint32>(reinterpret_cast<std::uintptr_t>(userData));
    peer->timeoutLimit = 16;
    peer->timeoutMinimum = 3000;
    peer->timeoutMaximum = 10000;
    shard->assigned++;
    result.peer = peer;
    result.shardIndex = -1;
    for (std::size_t i = 0; i < m_shards.size(); ++i)
    {
        if (&m_shards[i] == shard)
        {
            result.shardIndex = static_cast<int>(i);
            break;
        }
    }
    return result;
}

void ENetTransport::ReleasePeer(ENetPeer* peer, int shardIndex, bool graceful)
{
    bool releaseNow = true;
    if (peer)
    {
        peer->data = nullptr;
        peer->eventData = 0;
        const ENetPeerState state = peer->state;
        if (state == ENET_PEER_STATE_ZOMBIE || state == ENET_PEER_STATE_DISCONNECTING || state == ENET_PEER_STATE_ACKNOWLEDGING_DISCONNECT)
        {
            return;
        }
        if (state == ENET_PEER_STATE_DISCONNECTED)
        {
            releaseNow = true;
        }
        else if (graceful && (state == ENET_PEER_STATE_CONNECTED || state == ENET_PEER_STATE_DISCONNECT_LATER))
        {
            enet_peer_disconnect(peer, 0);
            return;
        }
        else
        {
            enet_peer_disconnect_now(peer, 0);
        }
    }
    if (releaseNow && shardIndex >= 0 && shardIndex < static_cast<int>(m_shards.size()))
    {
        auto& shard = m_shards[static_cast<std::size_t>(shardIndex)];
        if (shard.assigned > 0) shard.assigned--;
    }
}

void ENetTransport::ForgetPeer(int shardIndex)
{
    if (shardIndex >= 0 && shardIndex < static_cast<int>(m_shards.size()))
    {
        auto& shard = m_shards[static_cast<std::size_t>(shardIndex)];
        if (shard.assigned > 0) shard.assigned--;
    }
}

void ENetTransport::Flush()
{
    for (auto& shard : m_shards)
    {
        if (shard.host) enet_host_flush(shard.host);
    }
}

std::uint64_t ENetTransport::TotalBytesTx() const
{
    std::uint64_t total = 0;
    for (const auto& shard : m_shards) if (shard.host) total += shard.host->totalSentData;
    return total;
}

std::uint64_t ENetTransport::TotalBytesRx() const
{
    std::uint64_t total = 0;
    for (const auto& shard : m_shards) if (shard.host) total += shard.host->totalReceivedData;
    return total;
}

std::uint64_t ENetTransport::TotalPacketsTx() const
{
    std::uint64_t total = 0;
    for (const auto& shard : m_shards) if (shard.host) total += shard.host->totalSentPackets;
    return total;
}

std::uint64_t ENetTransport::TotalPacketsRx() const
{
    std::uint64_t total = 0;
    for (const auto& shard : m_shards) if (shard.host) total += shard.host->totalReceivedPackets;
    return total;
}

int ENetTransport::AssignedSlots() const
{
    int total = 0;
    for (const auto& shard : m_shards) total += shard.assigned;
    return total;
}
}
