#pragma once

#include "common/types.h"
#include "market_data/order_book.h"
#include "performance/latency_tracker.h"
#include <functional>
#include <thread>
#include <atomic>
#include <memory>
#include <unordered_map>

namespace Trading {

// Callback for market data updates
using MarketDataCallback = std::function<void(const MarketTick&)>;

// Message types for binary feed simulation
enum class MessageType : uint8_t {
    ADD_ORDER = 1,
    MODIFY_ORDER = 2,
    DELETE_ORDER = 3,
    TRADE = 4,
    QUOTE = 5
};

// Binary message header
struct __attribute__((packed)) MessageHeader {
    uint32_t sequence_number;
    uint64_t timestamp_ns;
    MessageType type;
    uint16_t message_length;
};

// Quote message (simplified)
struct __attribute__((packed)) QuoteMessage {
    MessageHeader header;
    char symbol[8];
    double bid_price;
    double ask_price;
    uint32_t bid_size;
    uint32_t ask_size;
};

// Trade message
struct __attribute__((packed)) TradeMessage {
    MessageHeader header;
    char symbol[8];
    double price;
    uint32_t size;
    char side;  // 'B' or 'S'
};

class FeedHandler {
public:
    explicit FeedHandler(const std::vector<std::string>& symbols);
    ~FeedHandler();
    
    // Start/stop the feed
    void start();
    void stop();
    
    // Register callback for market data updates
    void registerCallback(MarketDataCallback callback);
    
    // Get order book for symbol
    std::shared_ptr<OrderBook> getOrderBook(const std::string& symbol);
    
    // Performance tracking
    PerformanceMetrics getPerformanceMetrics() const;
    LatencyTracker& getLatencyTracker() { return latency_tracker_; }
    
    // Configuration
    void setTargetMessageRate(uint32_t messages_per_second);
    void enableBinaryMode(bool enabled) { binary_mode_ = enabled; }

private:
    std::vector<std::string> symbols_;
    std::unordered_map<std::string, std::shared_ptr<OrderBook>> order_books_;
    
    // Threading
    std::atomic<bool> running_;
    std::thread feed_thread_;
    
    // Callbacks
    std::vector<MarketDataCallback> callbacks_;
    mutable std::mutex callback_mutex_;
    
    // Performance tracking
    mutable LatencyTracker latency_tracker_;
    std::atomic<uint64_t> messages_processed_;
    std::atomic<uint32_t> target_message_rate_;
    
    // Feed mode
    bool binary_mode_;
    
    // Message generation
    uint32_t sequence_number_;
    
    // Main feed loop
    void feedLoop();
    
    // Message generation methods
    void generateMarketData();
    void generateQuoteMessage(const std::string& symbol);
    void generateTradeMessage(const std::string& symbol);
    
    // Binary message processing
    void processQuoteMessage(const QuoteMessage& msg);
    void processTradeMessage(const TradeMessage& msg);
    
    // Notify callbacks
    void notifyCallbacks(const MarketTick& tick);
    
    // Rate limiting
    void rateLimitSleep();
    Timestamp last_message_time_;
};

} // namespace Trading
