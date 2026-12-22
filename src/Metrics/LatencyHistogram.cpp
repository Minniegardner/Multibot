#include "LatencyHistogram.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <vector>

namespace mb
{
void LatencyHistogram::Add(double milliseconds)
{
    if (!std::isfinite(milliseconds)) return;
    if (milliseconds < 0.0) milliseconds = 0.0;
    if (m_count == 0)
    {
        m_min = milliseconds;
        m_max = milliseconds;
    }
    else
    {
        m_min = std::min(m_min, milliseconds);
        m_max = std::max(m_max, milliseconds);
    }
    if (m_count < kCapacity)
    {
        m_samples[m_count] = milliseconds;
        ++m_count;
    }
    else
    {
        m_samples[m_pos] = milliseconds;
        m_pos = (m_pos + 1) % kCapacity;
    }
    m_sum += milliseconds;
    if (m_count == kCapacity && m_sum > 0.0)
    {
        m_sum = 0.0;
        for (std::size_t i = 0; i < m_count; ++i) m_sum += m_samples[i];
    }
}

void LatencyHistogram::Reset()
{
    m_pos = 0;
    m_count = 0;
    m_sum = 0.0;
    m_min = 0.0;
    m_max = 0.0;
}

LatencyStats LatencyHistogram::Compute() const
{
    LatencyStats stats;
    stats.count = m_count;
    if (m_count == 0) return stats;
    std::vector<double> values(m_samples.begin(), m_samples.begin() + static_cast<std::ptrdiff_t>(m_count));
    std::sort(values.begin(), values.end());
    stats.average = m_sum / static_cast<double>(m_count);
    stats.minimum = values.front();
    stats.maximum = values.back();
    auto percentile = [&](double p) -> double
    {
        if (values.empty()) return 0.0;
        double rank = p * static_cast<double>(values.size() - 1);
        std::size_t low = static_cast<std::size_t>(rank);
        std::size_t high = std::min(low + 1, values.size() - 1);
        double fraction = rank - static_cast<double>(low);
        return values[low] + (values[high] - values[low]) * fraction;
    };
    stats.p50 = percentile(0.50);
    stats.p95 = percentile(0.95);
    stats.p99 = percentile(0.99);
    return stats;
}
}
