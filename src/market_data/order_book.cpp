#include "market_data/order_book.h"
#include "common/logger.h"
#include <algorithm>

namespace Trading {

OrderBook::OrderBook(const std::string& symbol) 
    : symbol_(symbol), last_trade_price_(0.0), last_trade_size_(0), 
      total_volume_(0), update_count_(0) {
    last_update_time_ = getCurrentTimestamp();
    LOG_DEBUG("OrderBook created for symbol: {}", symbol_);
}

void OrderBook::updateBid(double price, uint32_t size) {
    std::lock_guard<std::mutex> lock(book_mutex_);
    
    if (size == 0) {
        // Remove price level
        bids_.erase(price);
    } else {
        // Update or add price level
        bids_[price] = PriceLevel(price, size);
    }
    
    cleanupBids();
    last_update_time_ = getCurrentTimestamp();
    update_count_.fetch_add(1);
}

void OrderBook::updateAsk(double price, uint32_t size) {
    std::lock_guard<std::mutex> lock(book_mutex_);
    
    if (size == 0) {
        // Remove price level
        asks_.erase(price);
    } else {
        // Update or add price level
        asks_[price] = PriceLevel(price, size);
    }
    
    cleanupAsks();
    last_update_time_ = getCurrentTimestamp();
    update_count_.fetch_add(1);
}

void OrderBook::updateTrade(double price, uint32_t size) {
    std::lock_guard<std::mutex> lock(book_mutex_);
    
    last_trade_price_ = price;
    last_trade_size_ = size;
    total_volume_ += size;
    
    last_update_time_ = getCurrentTimestamp();
    update_count_.fetch_add(1);
}

PriceLevel OrderBook::getBestBid() const {
    std::lock_guard<std::mutex> lock(book_mutex_);
    
    if (bids_.empty()) {
        return PriceLevel();
    }
    
    return bids_.begin()->second;
}

PriceLevel OrderBook::getBestAsk() const {
    std::lock_guard<std::mutex> lock(book_mutex_);
    
    if (asks_.empty()) {
        return PriceLevel();
    }
    
    return asks_.begin()->second;
}

MarketTick OrderBook::getMarketTick() const {
    std::lock_guard<std::mutex> lock(book_mutex_);
    
    MarketTick tick;
    tick.symbol = symbol_;
    tick.timestamp = last_update_time_;
    tick.volume = total_volume_;
    
    if (!bids_.empty()) {
        auto best_bid = bids_.begin()->second;
        tick.bid_price = best_bid.price;
        tick.bid_size = best_bid.size;
    }
    
    if (!asks_.empty()) {
        auto best_ask = asks_.begin()->second;
        tick.ask_price = best_ask.price;
        tick.ask_size = best_ask.size;
    }
    
    tick.last_price = (last_trade_price_ > 0.0) ? last_trade_price_ : getMidPrice();
    
    return tick;
}

double OrderBook::getSpread() const {
    std::lock_guard<std::mutex> lock(book_mutex_);
    
    if (bids_.empty() || asks_.empty()) {
        return 0.0;
    }
    
    return asks_.begin()->second.price - bids_.begin()->second.price;
}

double OrderBook::getMidPrice() const {
    std::lock_guard<std::mutex> lock(book_mutex_);
    
    if (bids_.empty() || asks_.empty()) {
        return (last_trade_price_ > 0.0) ? last_trade_price_ : 0.0;
    }
    
    return (bids_.begin()->second.price + asks_.begin()->second.price) / 2.0;
}

uint32_t OrderBook::getBidSize(double price) const {
    std::lock_guard<std::mutex> lock(book_mutex_);
    
    auto it = bids_.find(price);
    return (it != bids_.end()) ? it->second.size : 0;
}

uint32_t OrderBook::getAskSize(double price) const {
    std::lock_guard<std::mutex> lock(book_mutex_);
    
    auto it = asks_.find(price);
    return (it != asks_.end()) ? it->second.size : 0;
}

std::vector<PriceLevel> OrderBook::getBidLevels(uint32_t depth) const {
    std::lock_guard<std::mutex> lock(book_mutex_);
    
    std::vector<PriceLevel> levels;
    levels.reserve(depth);
    
    uint32_t count = 0;
    for (const auto& [price, level] : bids_) {
        if (count >= depth) break;
        levels.push_back(level);
        count++;
    }
    
    return levels;
}

std::vector<PriceLevel> OrderBook::getAskLevels(uint32_t depth) const {
    std::lock_guard<std::mutex> lock(book_mutex_);
    
    std::vector<PriceLevel> levels;
    levels.reserve(depth);
    
    uint32_t count = 0;
    for (const auto& [price, level] : asks_) {
        if (count >= depth) break;
        levels.push_back(level);
        count++;
    }
    
    return levels;
}

void OrderBook::clear() {
    std::lock_guard<std::mutex> lock(book_mutex_);
    
    bids_.clear();
    asks_.clear();
    last_trade_price_ = 0.0;
    last_trade_size_ = 0;
    total_volume_ = 0;
    update_count_.store(0);
    last_update_time_ = getCurrentTimestamp();
}

void OrderBook::cleanupBids() {
    // Keep only top MAX_PRICE_LEVELS
    if (bids_.size() > MAX_PRICE_LEVELS) {
        auto it = bids_.begin();
        std::advance(it, MAX_PRICE_LEVELS);
        bids_.erase(it, bids_.end());
    }
}

void OrderBook::cleanupAsks() {
    // Keep only top MAX_PRICE_LEVELS
    if (asks_.size() > MAX_PRICE_LEVELS) {
        auto it = asks_.begin();
        std::advance(it, MAX_PRICE_LEVELS);
        asks_.erase(it, asks_.end());
    }
}

} // namespace Trading
