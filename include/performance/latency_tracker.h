#pragma once

#include "common/types.h"
#include <vector>
#include <array>
#include <atomic>
#include <mutex>

namespace Trading {

class LatencyTracker {
public:
    LatencyTracker();
    ~LatencyTracker() = default;
    
    // Record a latency measurement
    void recordLatency(Duration latency);
    
    // Get current statistics
    PerformanceMetrics getMetrics() const;
    
    // Reset all measurements
    void reset();
    
    // Get percentile latencies
    double getPercentile(double percentile) const;
    
    // Get recent average (last N measurements)
    double getRecentAverage(uint32_t count = 1000) const;

private:
    mutable std::mutex mutex_;
    std::vector<double> latencies_us_;  // Store in microseconds
    std::atomic<uint64_t> total_measurements_;
    std::atomic<double> sum_latency_us_;
    std::atomic<double> max_latency_us_;
    Timestamp start_time_;
    
    // Circular buffer for recent measurements
    static constexpr size_t RECENT_BUFFER_SIZE = 10000;
    std::array<double, RECENT_BUFFER_SIZE> recent_latencies_;
    std::atomic<size_t> recent_index_;
    
    void updateRecentBuffer(double latency_us);
    std::vector<double> getSortedLatencies() const;
};

// Helper class for automatic latency measurement
class ScopedLatencyMeasurement {
public:
    explicit ScopedLatencyMeasurement(LatencyTracker& tracker)
        : tracker_(tracker), start_time_(getCurrentTimestamp()) {}
    
    ~ScopedLatencyMeasurement() {
        auto end_time = getCurrentTimestamp();
        auto latency = end_time - start_time_;
        tracker_.recordLatency(latency);
    }

private:
    LatencyTracker& tracker_;
    Timestamp start_time_;
};

// Macro for easy latency measurement
#define MEASURE_LATENCY(tracker) \
    Trading::ScopedLatencyMeasurement _measurement(tracker)

} // namespace Trading
