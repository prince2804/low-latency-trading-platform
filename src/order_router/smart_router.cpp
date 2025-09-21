#include "order_router/smart_router.h"
#include "common/logger.h"
#include <algorithm>
#include <random>

namespace Trading {

SmartRouter::SmartRouter(const std::vector<VenueInfo>& venues)
    : venues_(venues), current_algorithm_(RoutingAlgorithm::BALANCED),
      total_routing_decisions_(0), round_robin_index_(0) {
    
    // Initialize venue performance tracking
    for (const auto& venue : venues_) {
        VenuePerformance perf;
        perf.venue_id = venue.id;
        perf.average_latency_us = venue.latency_us;
        perf.fill_rate = venue.fill_rate;
        venue_performance_[venue.id] = perf;
        venue_weights_[venue.id] = 1.0;  // Equal weights initially
    }
    
    LOG_INFO("SmartRouter initialized with {} venues", venues_.size());
}

RoutingDecision SmartRouter::routeOrder(const Order& order) {
    MarketTick dummy_tick;
    dummy_tick.symbol = order.symbol;
    dummy_tick.bid_price = order.price * 0.999;
    dummy_tick.ask_price = order.price * 1.001;
    return routeOrder(order, dummy_tick);
}

RoutingDecision SmartRouter::routeOrder(const Order& order, const MarketTick& market_data) {
    MEASURE_LATENCY(routing_latency_);
    
    total_routing_decisions_.fetch_add(1);
    
    RoutingDecision decision;
    decision.decision_latency = std::chrono::nanoseconds(0);
    
    auto start_time = getCurrentTimestamp();
    
    switch (current_algorithm_) {
        case RoutingAlgorithm::FASTEST_VENUE:
            decision = routeFastestVenue(order);
            break;
        case RoutingAlgorithm::BEST_FILL_RATE:
            decision = routeBestFillRate(order);
            break;
        case RoutingAlgorithm::COST_OPTIMIZED:
            decision = routeCostOptimized(order, market_data);
            break;
        case RoutingAlgorithm::BALANCED:
            decision = routeBalanced(order, market_data);
            break;
        case RoutingAlgorithm::ROUND_ROBIN:
            decision = routeRoundRobin(order);
            break;
    }
    
    auto end_time = getCurrentTimestamp();
    decision.decision_latency = end_time - start_time;
    
    return decision;
}

void SmartRouter::updateVenuePerformance(VenueId venue, const Trade& trade, Duration execution_latency) {
    std::lock_guard<std::mutex> lock(performance_mutex_);
    
    auto& perf = venue_performance_[venue];
    perf.total_orders++;
    perf.filled_orders++;
    perf.fill_rate = static_cast<double>(perf.filled_orders) / perf.total_orders;
    
    // Update latency (exponential moving average)
    double latency_us = toMicroseconds(execution_latency);
    perf.average_latency_us = perf.average_latency_us * 0.9 + latency_us * 0.1;
    perf.last_update = getCurrentTimestamp();
    
    LOG_DEBUG("Updated venue {} performance: {:.2f}us latency, {:.2f}% fill rate",
              static_cast<int>(venue), perf.average_latency_us, perf.fill_rate * 100);
}

void SmartRouter::setRoutingAlgorithm(RoutingAlgorithm algorithm) {
    current_algorithm_ = algorithm;
    LOG_INFO("Routing algorithm set to {}", static_cast<int>(algorithm));
}

void SmartRouter::setVenueWeights(const std::unordered_map<VenueId, double>& weights) {
    std::lock_guard<std::mutex> lock(performance_mutex_);
    venue_weights_ = weights;
    LOG_INFO("Venue weights updated");
}

PerformanceMetrics SmartRouter::getRoutingMetrics() const {
    return routing_latency_.getMetrics();
}

VenuePerformance SmartRouter::getVenuePerformance(VenueId venue) const {
    std::lock_guard<std::mutex> lock(performance_mutex_);
    auto it = venue_performance_.find(venue);
    return (it != venue_performance_.end()) ? it->second : VenuePerformance();
}

std::vector<VenuePerformance> SmartRouter::getAllVenuePerformance() const {
    std::lock_guard<std::mutex> lock(performance_mutex_);
    std::vector<VenuePerformance> results;
    for (const auto& [venue_id, perf] : venue_performance_) {
        results.push_back(perf);
    }
    return results;
}

RoutingDecision SmartRouter::routeFastestVenue(const Order& order) {
    RoutingDecision decision;
    double best_latency = std::numeric_limits<double>::max();
    
    std::lock_guard<std::mutex> lock(performance_mutex_);
    for (const auto& [venue_id, perf] : venue_performance_) {
        if (isVenueActive(venue_id) && perf.average_latency_us < best_latency) {
            best_latency = perf.average_latency_us;
            decision.venue = venue_id;
            decision.confidence = 0.9;
            decision.reason = "Fastest venue";
        }
    }
    
    return decision;
}

RoutingDecision SmartRouter::routeBestFillRate(const Order& order) {
    RoutingDecision decision;
    double best_fill_rate = 0.0;
    
    std::lock_guard<std::mutex> lock(performance_mutex_);
    for (const auto& [venue_id, perf] : venue_performance_) {
        if (isVenueActive(venue_id) && perf.fill_rate > best_fill_rate) {
            best_fill_rate = perf.fill_rate;
            decision.venue = venue_id;
            decision.confidence = 0.85;
            decision.reason = "Best fill rate";
        }
    }
    
    return decision;
}

RoutingDecision SmartRouter::routeCostOptimized(const Order& order, const MarketTick& market_data) {
    RoutingDecision decision;
    double best_cost = std::numeric_limits<double>::max();
    
    std::lock_guard<std::mutex> lock(performance_mutex_);
    for (const auto& [venue_id, perf] : venue_performance_) {
        if (isVenueActive(venue_id)) {
            double expected_cost = getExpectedCost(venue_id, order);
            if (expected_cost < best_cost) {
                best_cost = expected_cost;
                decision.venue = venue_id;
                decision.confidence = 0.8;
                decision.reason = "Cost optimized";
            }
        }
    }
    
    return decision;
}

RoutingDecision SmartRouter::routeBalanced(const Order& order, const MarketTick& market_data) {
    std::vector<std::pair<VenueId, double>> scores;
    
    std::lock_guard<std::mutex> lock(performance_mutex_);
    for (const auto& [venue_id, perf] : venue_performance_) {
        if (isVenueActive(venue_id)) {
            double score = calculateVenueScore(venue_id, order, market_data);
            scores.emplace_back(venue_id, score);
        }
    }
    
    RoutingDecision decision;
    if (!scores.empty()) {
        decision.venue = selectBestVenue(scores);
        decision.confidence = 0.9;
        decision.reason = "Balanced algorithm";
    }
    
    return decision;
}

RoutingDecision SmartRouter::routeRoundRobin(const Order& order) {
    RoutingDecision decision;
    
    if (!venues_.empty()) {
        size_t index = round_robin_index_.fetch_add(1) % venues_.size();
        decision.venue = venues_[index].id;
        decision.confidence = 0.7;
        decision.reason = "Round robin";
    }
    
    return decision;
}

double SmartRouter::calculateVenueScore(VenueId venue, const Order& order, const MarketTick& market_data) {
    auto& perf = venue_performance_[venue];
    auto weight = venue_weights_[venue];
    
    // Normalized metrics (0-1 scale)
    double latency_score = 1.0 - (perf.average_latency_us / 1000.0);  // Normalize by 1ms
    double fill_rate_score = perf.fill_rate;
    double cost_score = 1.0 - (getExpectedCost(venue, order) / 10.0);  // Normalize by $10
    
    // Weighted combination
    double score = (latency_score * 0.4 + fill_rate_score * 0.4 + cost_score * 0.2) * weight;
    
    return std::max(0.0, std::min(1.0, score));
}

VenueId SmartRouter::selectBestVenue(const std::vector<std::pair<VenueId, double>>& scores) {
    auto best = std::max_element(scores.begin(), scores.end(),
        [](const auto& a, const auto& b) { return a.second < b.second; });
    
    return (best != scores.end()) ? best->first : VenueId::NASDAQ;
}

double SmartRouter::getExpectedFillRate(VenueId venue, const Order& order) const {
    std::lock_guard<std::mutex> lock(performance_mutex_);
    auto it = venue_performance_.find(venue);
    return (it != venue_performance_.end()) ? it->second.fill_rate : 0.0;
}

double SmartRouter::getExpectedLatency(VenueId venue) const {
    std::lock_guard<std::mutex> lock(performance_mutex_);
    auto it = venue_performance_.find(venue);
    return (it != venue_performance_.end()) ? it->second.average_latency_us : 0.0;
}

double SmartRouter::getExpectedCost(VenueId venue, const Order& order) const {
    // Find venue info
    auto venue_it = std::find_if(venues_.begin(), venues_.end(),
        [venue](const VenueInfo& v) { return v.id == venue; });
    
    if (venue_it == venues_.end()) {
        return 0.0;
    }
    
    // Simple cost calculation (fees + market impact estimate)
    double fee_rate = (order.type == OrderType::MARKET) ? venue_it->taker_fee : venue_it->maker_fee;
    double base_cost = order.quantity * order.price * fee_rate;
    
    // Add market impact estimate (simplified)
    double impact_cost = order.quantity * 0.001;  // 0.1 cent per share impact
    
    return base_cost + impact_cost;
}

bool SmartRouter::isVenueActive(VenueId venue) const {
    auto venue_it = std::find_if(venues_.begin(), venues_.end(),
        [venue](const VenueInfo& v) { return v.id == venue; });
    
    return (venue_it != venues_.end()) && venue_it->active;
}

} // namespace Trading
