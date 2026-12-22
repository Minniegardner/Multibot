#pragma once

#include <array>
#include <cstdint>
#include <cstddef>

namespace mb
{
struct LatencyStats
{
    std::uint64_t count = 0;
    double average = 0.0;
    double p50 = 0.0;
    double p95 = 0.0;
    double p99 = 0.0;
    double minimum = 0.0;
    double maximum = 0.0;
};

class LatencyHistogram
{
public:
    void Add(double milliseconds);
    void Reset();
    LatencyStats Compute() const;
    std::uint64_t Count() const { return m_count; }

private:
    static constexpr std::size_t kCapacity = 4096;
    std::array<double, kCapacity> m_samples{};
    std::size_t m_pos = 0;
    std::size_t m_count = 0;
    double m_sum = 0.0;
    double m_min = 0.0;
    double m_max = 0.0;
};
}
