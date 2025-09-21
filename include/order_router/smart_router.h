#pragma once

#include "common/types.h"
#include "performance/latency_tracker.h"
#include <functional>
#include <memory>
#include <vector>
#include <unordered_map>

namespace Trading {

// Routing decision result
struct RoutingDecision {
    VenueId venue;
    double confidence;  // 0.0 to 1.0
    std::string reason;
    Duration decision_latency;
    
    RoutingDecision() : venue(VenueId::NASDAQ), confidence(0.0) {}
};

// Venue performance tracking
struct VenuePerformance {
    VenueId venue_id;
    double average_latency_us;
    double fill_rate;
    uint64_t total_orders;
    uint64_t filled_orders;
    Timestamp last_update;
    
    VenuePerformance() : venue_id(VenueId::NASDAQ), average_latency_us(0.0),
                        fill_rate(0.0), total_orders(0), filled_orders(0) {
        last_update = getCurrentTimestamp();
    }
};

// Order routing algorithm types
enum class RoutingAlgorithm {
    FASTEST_VENUE,      // Route to venue with lowest latency
    BEST_FILL_RATE,     // Route to venue with highest fill probability
    COST_OPTIMIZED,     // Consider fees and execution costs
    BALANCED,           // Balance speed, fill rate, and cost
    ROUND_ROBIN         // Simple round-robin for testing
};

class SmartRouter {
public:
    explicit SmartRouter(const std::vector<VenueInfo>& venues);
    ~SmartRouter() = default;
    
    // Route a single order
    RoutingDecision routeOrder(const Order& order);
    
    // Route with market data context
    RoutingDecision routeOrder(const Order& order, const MarketTick& market_data);
    
    // Update venue performance based on execution results
    void updateVenuePerformance(VenueId venue, const Trade& trade, Duration execution_latency);
    
    // Configuration
    void setRoutingAlgorithm(RoutingAlgorithm algorithm);
    void setVenueWeights(const std::unordered_map<VenueId, double>& weights);
    
    // Get performance metrics
    PerformanceMetrics getRoutingMetrics() const;
    VenuePerformance getVenuePerformance(VenueId venue) const;
    std::vector<VenuePerformance> getAllVenuePerformance() const;
    
    // Analytics
    double getExpectedFillRate(VenueId venue, const Order& order) const;
    double getExpectedLatency(VenueId venue) const;
    double getExpectedCost(VenueId venue, const Order& order) const;

private:
    std::vector<VenueInfo> venues_;
    std::unordered_map<VenueId, VenuePerformance> venue_performance_;
    std::unordered_map<VenueId, double> venue_weights_;
    
    RoutingAlgorithm current_algorithm_;
    LatencyTracker routing_latency_;
    
    mutable std::mutex performance_mutex_;
    std::atomic<uint64_t> total_routing_decisions_;
    
    // Routing algorithm implementations
    RoutingDecision routeFastestVenue(const Order& order);
    RoutingDecision routeBestFillRate(const Order& order);
    RoutingDecision routeCostOptimized(const Order& order, const MarketTick& market_data);
    RoutingDecision routeBalanced(const Order& order, const MarketTick& market_data);
    RoutingDecision routeRoundRobin(const Order& order);
    
    // Helper methods
    double calculateVenueScore(VenueId venue, const Order& order, const MarketTick& market_data);
    VenueId selectBestVenue(const std::vector<std::pair<VenueId, double>>& scores);
    void updateVenueLatency(VenueId venue, Duration latency);
    bool isVenueActive(VenueId venue) const;
    
    // Current round-robin state
    std::atomic<size_t> round_robin_index_;
};

} // namespace Trading
