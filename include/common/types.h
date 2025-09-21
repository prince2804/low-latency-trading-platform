#pragma once

#include <chrono>
#include <cstdint>
#include <string>
#include <vector>
#include <atomic>

namespace Trading {

// High-precision timestamp using steady clock
using Timestamp = std::chrono::time_point<std::chrono::steady_clock>;
using Duration = std::chrono::nanoseconds;

// Get current timestamp
inline Timestamp getCurrentTimestamp() {
    return std::chrono::steady_clock::now();
}

// Convert duration to microseconds
inline double toMicroseconds(const Duration& d) {
    return std::chrono::duration<double, std::micro>(d).count();
}

// Market data tick
struct MarketTick {
    std::string symbol;
    double bid_price;
    double ask_price;
    double last_price;
    uint32_t bid_size;
    uint32_t ask_size;
    uint64_t volume;
    Timestamp timestamp;
    
    MarketTick() = default;
    MarketTick(const std::string& sym, double bid, double ask, double last,
               uint32_t bid_sz, uint32_t ask_sz, uint64_t vol)
        : symbol(sym), bid_price(bid), ask_price(ask), last_price(last),
          bid_size(bid_sz), ask_size(ask_sz), volume(vol),
          timestamp(getCurrentTimestamp()) {}
};

// Order side
enum class Side {
    BUY = 1,
    SELL = 2
};

// Order type
enum class OrderType {
    MARKET = 1,
    LIMIT = 2,
    IOC = 3,  // Immediate or Cancel
    FOK = 4   // Fill or Kill
};

// Order status
enum class OrderStatus {
    PENDING = 1,
    PARTIAL_FILL = 2,
    FILLED = 3,
    CANCELLED = 4,
    REJECTED = 5
};

// Venue identifier
enum class VenueId {
    NASDAQ = 1,
    NYSE = 2,
    ARCA = 3,
    BATS = 4
};

// Order structure
struct Order {
    uint64_t order_id;
    std::string symbol;
    Side side;
    OrderType type;
    double price;
    uint32_t quantity;
    uint32_t filled_quantity;
    OrderStatus status;
    VenueId venue;
    Timestamp created_time;
    Timestamp updated_time;
    
    Order() : order_id(0), price(0.0), quantity(0), filled_quantity(0),
              status(OrderStatus::PENDING), venue(VenueId::NASDAQ) {
        created_time = updated_time = getCurrentTimestamp();
    }
};

// Trade execution
struct Trade {
    uint64_t trade_id;
    uint64_t order_id;
    std::string symbol;
    Side side;
    double price;
    uint32_t quantity;
    VenueId venue;
    Timestamp execution_time;
    double commission;
    
    Trade() : trade_id(0), order_id(0), price(0.0), quantity(0),
              venue(VenueId::NASDAQ), commission(0.0) {
        execution_time = getCurrentTimestamp();
    }
};

// Performance metrics
struct PerformanceMetrics {
    uint64_t total_messages_processed;
    uint64_t total_orders_processed;
    uint64_t total_trades;
    double total_volume;
    double average_latency_us;
    double p50_latency_us;
    double p95_latency_us;
    double p99_latency_us;
    double max_latency_us;
    double messages_per_second;
    Timestamp start_time;
    Timestamp end_time;
    
    PerformanceMetrics() : total_messages_processed(0), total_orders_processed(0),
                          total_trades(0), total_volume(0.0), average_latency_us(0.0),
                          p50_latency_us(0.0), p95_latency_us(0.0), p99_latency_us(0.0),
                          max_latency_us(0.0), messages_per_second(0.0) {
        start_time = end_time = getCurrentTimestamp();
    }
};

// Venue information
struct VenueInfo {
    VenueId id;
    std::string name;
    double latency_us;
    double fill_rate;
    double maker_fee;
    double taker_fee;
    bool active;
    
    VenueInfo() : id(VenueId::NASDAQ), latency_us(0.0), fill_rate(0.0),
                  maker_fee(0.0), taker_fee(0.0), active(true) {}
};

// Configuration
struct TradingConfig {
    std::vector<std::string> symbols;
    std::vector<VenueInfo> venues;
    uint32_t max_order_size;
    double max_position_value;
    uint32_t message_buffer_size;
    bool enable_performance_tracking;
    std::string log_level;
    
    TradingConfig() : max_order_size(1000), max_position_value(100000.0),
                     message_buffer_size(1024 * 1024), enable_performance_tracking(true),
                     log_level("INFO") {}
};

} // namespace Trading
