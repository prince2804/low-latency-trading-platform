#include "performance/latency_tracker.h"
#include <algorithm>
#include <numeric>

namespace Trading {

LatencyTracker::LatencyTracker() 
    : total_measurements_(0), sum_latency_us_(0.0), max_latency_us_(0.0), 
      recent_index_(0), start_time_(getCurrentTimestamp()) {
    latencies_us_.reserve(100000);  // Pre-allocate for efficiency
    recent_latencies_.fill(0.0);
}

void LatencyTracker::recordLatency(Duration latency) {
    double latency_us = toMicroseconds(latency);
    
    {
        std::lock_guard<std::mutex> lock(mutex_);
        latencies_us_.push_back(latency_us);
    }
    
    // Update atomic counters
    total_measurements_.fetch_add(1);
    
    // Update sum with compare-and-swap loop (atomic<double> doesn't have fetch_add)
    double current_sum = sum_latency_us_.load();
    while (!sum_latency_us_.compare_exchange_weak(current_sum, current_sum + latency_us)) {
        // Loop until successful
    }
    
    // Update max latency
    double current_max = max_latency_us_.load();
    while (latency_us > current_max && 
           !max_latency_us_.compare_exchange_weak(current_max, latency_us)) {
        // Loop until we successfully update or someone else sets a higher value
    }
    
    // Update recent buffer
    updateRecentBuffer(latency_us);
}

void LatencyTracker::updateRecentBuffer(double latency_us) {
    size_t index = recent_index_.fetch_add(1) % RECENT_BUFFER_SIZE;
    recent_latencies_[index] = latency_us;
}

PerformanceMetrics LatencyTracker::getMetrics() const {
    PerformanceMetrics metrics;
    
    metrics.total_messages_processed = total_measurements_.load();
    metrics.start_time = start_time_;
    metrics.end_time = getCurrentTimestamp();
    
    if (metrics.total_messages_processed == 0) {
        return metrics;
    }
    
    metrics.average_latency_us = sum_latency_us_.load() / metrics.total_messages_processed;
    metrics.max_latency_us = max_latency_us_.load();
    
    // Calculate percentiles
    auto sorted_latencies = getSortedLatencies();
    if (!sorted_latencies.empty()) {
        metrics.p50_latency_us = getPercentile(50.0);
        metrics.p95_latency_us = getPercentile(95.0);
        metrics.p99_latency_us = getPercentile(99.0);
    }
    
    // Calculate messages per second
    auto duration_sec = std::chrono::duration_cast<std::chrono::seconds>(
        metrics.end_time - metrics.start_time).count();
    if (duration_sec > 0) {
        metrics.messages_per_second = static_cast<double>(metrics.total_messages_processed) / duration_sec;
    }
    
    return metrics;
}

double LatencyTracker::getPercentile(double percentile) const {
    if (percentile < 0.0 || percentile > 100.0) {
        return 0.0;
    }
    
    auto sorted_latencies = getSortedLatencies();
    if (sorted_latencies.empty()) {
        return 0.0;
    }
    
    size_t index = static_cast<size_t>((percentile / 100.0) * (sorted_latencies.size() - 1));
    return sorted_latencies[index];
}

std::vector<double> LatencyTracker::getSortedLatencies() const {
    std::lock_guard<std::mutex> lock(mutex_);
    auto latencies_copy = latencies_us_;
    std::sort(latencies_copy.begin(), latencies_copy.end());
    return latencies_copy;
}

double LatencyTracker::getRecentAverage(uint32_t count) const {
    count = std::min(count, static_cast<uint32_t>(RECENT_BUFFER_SIZE));
    
    double sum = 0.0;
    uint32_t valid_count = 0;
    
    size_t current_index = recent_index_.load();
    for (uint32_t i = 0; i < count; ++i) {
        size_t index = (current_index - i - 1) % RECENT_BUFFER_SIZE;
        double value = recent_latencies_[index];
        if (value > 0.0) {
            sum += value;
            valid_count++;
        }
    }
    
    return valid_count > 0 ? sum / valid_count : 0.0;
}

void LatencyTracker::reset() {
    std::lock_guard<std::mutex> lock(mutex_);
    latencies_us_.clear();
    recent_latencies_.fill(0.0);
    total_measurements_.store(0);
    sum_latency_us_.store(0.0);
    max_latency_us_.store(0.0);
    recent_index_.store(0);
    start_time_ = getCurrentTimestamp();
}

} // namespace Trading
