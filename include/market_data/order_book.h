#pragma once

#include "common/types.h"
#include <map>
#include <memory>
#include <atomic>

namespace Trading {

// Price level in order book
struct PriceLevel {
    double price;
    uint32_t size;
    uint32_t order_count;
    Timestamp last_update;
    
    PriceLevel() : price(0.0), size(0), order_count(0) {
        last_update = getCurrentTimestamp();
    }
    
    PriceLevel(double p, uint32_t s, uint32_t count = 1) 
        : price(p), size(s), order_count(count) {
        last_update = getCurrentTimestamp();
    }
};

// Level 2 order book
class OrderBook {
public:
    explicit OrderBook(const std::string& symbol);
    ~OrderBook() = default;
    
    // Update order book with market data
    void updateBid(double price, uint32_t size);
    void updateAsk(double price, uint32_t size);
    void updateTrade(double price, uint32_t size);
    
    // Get top of book
    PriceLevel getBestBid() const;
    PriceLevel getBestAsk() const;
    
    // Get market data tick
    MarketTick getMarketTick() const;
    
    // Get spread information
    double getSpread() const;
    double getMidPrice() const;
    
    // Get depth at price level
    uint32_t getBidSize(double price) const;
    uint32_t getAskSize(double price) const;
    
    // Get multiple levels
    std::vector<PriceLevel> getBidLevels(uint32_t depth = 5) const;
    std::vector<PriceLevel> getAskLevels(uint32_t depth = 5) const;
    
    // Statistics
    uint64_t getUpdateCount() const { return update_count_.load(); }
    Timestamp getLastUpdateTime() const { return last_update_time_; }
    
    // Reset order book
    void clear();

private:
    std::string symbol_;
    
    // Price levels ordered by price
    std::map<double, PriceLevel, std::greater<double>> bids_;  // Descending order
    std::map<double, PriceLevel, std::less<double>> asks_;    // Ascending order
    
    // Last trade information
    double last_trade_price_;
    uint32_t last_trade_size_;
    uint64_t total_volume_;
    
    // Update tracking
    std::atomic<uint64_t> update_count_;
    Timestamp last_update_time_;
    
    mutable std::mutex book_mutex_;
    
    // Helper methods
    void cleanupBids();
    void cleanupAsks();
    static constexpr uint32_t MAX_PRICE_LEVELS = 10;
};

} // namespace Trading
