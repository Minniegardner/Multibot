#pragma once

#include "../Core/Common.hpp"

#include <enet/enet.h>
#include <string>
#include <vector>

namespace mb
{
class ENetTransport
{
public:
    struct ConnectResult
    {
        ENetPeer* peer = nullptr;
        int shardIndex = -1;
        std::string error;
    };

    ENetTransport();
    ~ENetTransport();

    bool Init();
    void Shutdown();
    ConnectResult Connect(const std::string& host, std::uint16_t port, void* userData, bool bindLoopbackSource = false);
    void ReleasePeer(ENetPeer* peer, int shardIndex, bool graceful);
    void ForgetPeer(int shardIndex);
    template <typename Handler>
    void Service(Handler&& handler, int maxEventsPerShard = 512, std::size_t maxHostsPerCall = 2048)
    {
        if (m_shards.empty()) return;
        std::size_t total = m_shards.size();
        std::size_t budget = std::min(total, maxHostsPerCall);
        for (std::size_t n = 0; n < budget; ++n)
        {
            total = m_shards.size();
            if (total == 0) break;
            std::size_t index = (m_serviceCursor + n) % total;
            ENetHost* host = m_shards[index].host;
            if (!host) continue;
            ENetEvent event{};
            int processed = 0;
            while (processed < maxEventsPerShard && enet_host_service(host, &event, 0) > 0)
            {
                ++processed;
                bool detachedDisconnect = event.type == ENET_EVENT_TYPE_DISCONNECT && event.peer != nullptr && event.peer->data == nullptr;
                handler(event);
                if (detachedDisconnect && index < m_shards.size() && m_shards[index].host == host && m_shards[index].assigned > 0)
                    --m_shards[index].assigned;
            }
        }
        m_serviceCursor = m_shards.empty() ? 0 : (m_serviceCursor + budget) % m_shards.size();
    }
    void Flush();
    std::uint64_t TotalBytesTx() const;
    std::uint64_t TotalBytesRx() const;
    std::uint64_t TotalPacketsTx() const;
    std::uint64_t TotalPacketsRx() const;
    int AssignedSlots() const;
    int ShardCount() const { return static_cast<int>(m_shards.size()); }

private:
    struct Shard
    {
        ENetHost* host = nullptr;
        int assigned = 0;
        int capacity = 4000;
        bool loopbackBound = false;
    };

    Shard* EnsureShard(bool loopbackBound);
    std::string NextLoopbackAddress();

    std::vector<Shard> m_shards;
    std::size_t m_serviceCursor = 0;
    std::uint32_t m_nextLoopbackIndex = 1;
    bool m_initialized = false;
};
}
