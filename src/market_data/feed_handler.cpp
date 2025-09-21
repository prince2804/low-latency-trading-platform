#include "market_data/feed_handler.h"
#include "common/logger.h"
#include <random>
#include <cstring>

namespace Trading {

FeedHandler::FeedHandler(const std::vector<std::string>& symbols)
    : symbols_(symbols), running_(false), messages_processed_(0),
      target_message_rate_(50000), binary_mode_(true), sequence_number_(1) {
    
    // Initialize order books
    for (const auto& symbol : symbols_) {
        order_books_[symbol] = std::make_shared<OrderBook>(symbol);
    }
    
    last_message_time_ = getCurrentTimestamp();
    LOG_INFO("FeedHandler initialized for {} symbols", symbols_.size());
}

FeedHandler::~FeedHandler() {
    stop();
}

void FeedHandler::start() {
    if (running_.load()) {
        LOG_WARN("FeedHandler already running");
        return;
    }
    
    running_.store(true);
    feed_thread_ = std::thread(&FeedHandler::feedLoop, this);
    LOG_INFO("FeedHandler started");
}

void FeedHandler::stop() {
    if (!running_.load()) {
        return;
    }
    
    running_.store(false);
    if (feed_thread_.joinable()) {
        feed_thread_.join();
    }
    LOG_INFO("FeedHandler stopped");
}

void FeedHandler::registerCallback(MarketDataCallback callback) {
    std::lock_guard<std::mutex> lock(callback_mutex_);
    callbacks_.push_back(callback);
}

std::shared_ptr<OrderBook> FeedHandler::getOrderBook(const std::string& symbol) {
    auto it = order_books_.find(symbol);
    return (it != order_books_.end()) ? it->second : nullptr;
}

void FeedHandler::setTargetMessageRate(uint32_t messages_per_second) {
    target_message_rate_.store(messages_per_second);
    LOG_INFO("Target message rate set to {} msg/sec", messages_per_second);
}

PerformanceMetrics FeedHandler::getPerformanceMetrics() const {
    return latency_tracker_.getMetrics();
}

void FeedHandler::feedLoop() {
    LOG_INFO("Feed loop started");
    
    while (running_.load()) {
        auto start_time = getCurrentTimestamp();
        
        // Generate market data for all symbols
        for (const auto& symbol : symbols_) {
            if (!running_.load()) break;
            
            // Generate quote message
            generateQuoteMessage(symbol);
            messages_processed_.fetch_add(1);
        }
        
        auto end_time = getCurrentTimestamp();
        auto processing_latency = end_time - start_time;
        latency_tracker_.recordLatency(processing_latency);
        
        // Simple rate limiting - sleep 1ms between batches
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    
    LOG_INFO("Feed loop ended");
}

void FeedHandler::generateMarketData() {
    for (const auto& symbol : symbols_) {
        if (!running_.load()) break;
        
        // Alternate between quotes and trades
        if (sequence_number_ % 3 == 0) {
            generateTradeMessage(symbol);
        } else {
            generateQuoteMessage(symbol);
        }
        
        sequence_number_++;
    }
}

void FeedHandler::generateQuoteMessage(const std::string& symbol) {
    // Generate realistic market data
    static std::random_device rd;
    static thread_local std::mt19937 gen(rd());
    static thread_local std::uniform_real_distribution<> price_dist(0.995, 1.005);  // Smaller moves
    static thread_local std::uniform_int_distribution<> size_dist(100, 10000);
    
    // Get base price for symbol
    double base_price = 100.0;
    if (symbol == "AAPL") base_price = 150.0;
    else if (symbol == "MSFT") base_price = 300.0;
    else if (symbol == "GOOGL") base_price = 2500.0;
    else if (symbol == "TSLA") base_price = 250.0;
    else if (symbol == "NVDA") base_price = 800.0;
    
    double mid_price = base_price * price_dist(gen);
    double spread = mid_price * 0.0005;  // 5 bps spread (tighter)
    
    double bid_price = mid_price - spread / 2.0;
    double ask_price = mid_price + spread / 2.0;
    uint32_t bid_size = size_dist(gen);
    uint32_t ask_size = size_dist(gen);
    
    // Always use direct update for simplicity
    auto order_book = order_books_[symbol];
    if (order_book) {
        order_book->updateBid(bid_price, bid_size);
        order_book->updateAsk(ask_price, ask_size);
        
        auto tick = order_book->getMarketTick();
        notifyCallbacks(tick);
        
        // Debug: log first few messages
        static std::atomic<int> debug_count{0};
        if (debug_count.fetch_add(1) < 10) {
            LOG_INFO("Generated tick for {}: bid={:.2f} ask={:.2f}", symbol, bid_price, ask_price);
        }
    }
}

void FeedHandler::generateTradeMessage(const std::string& symbol) {
    static std::random_device rd;
    static thread_local std::mt19937 gen(rd());
    static thread_local std::uniform_real_distribution<> price_dist(0.99, 1.01);
    static thread_local std::uniform_int_distribution<> size_dist(100, 5000);
    
    auto order_book = order_books_[symbol];
    if (!order_book) return;
    
    auto tick = order_book->getMarketTick();
    if (tick.bid_price <= 0.0 || tick.ask_price <= 0.0) return;
    
    double trade_price = (tick.bid_price + tick.ask_price) / 2.0 * price_dist(gen);
    uint32_t trade_size = size_dist(gen);
    
    if (binary_mode_) {
        TradeMessage msg;
        msg.header.sequence_number = sequence_number_;
        msg.header.timestamp_ns = std::chrono::duration_cast<std::chrono::nanoseconds>(
            getCurrentTimestamp().time_since_epoch()).count();
        msg.header.type = MessageType::TRADE;
        msg.header.message_length = sizeof(TradeMessage);
        
        std::strncpy(msg.symbol, symbol.c_str(), 8);
        msg.price = trade_price;
        msg.size = trade_size;
        msg.side = (trade_price > tick.last_price) ? 'B' : 'S';
        
        processTradeMessage(msg);
    } else {
        order_book->updateTrade(trade_price, trade_size);
        auto updated_tick = order_book->getMarketTick();
        notifyCallbacks(updated_tick);
    }
}

void FeedHandler::processQuoteMessage(const QuoteMessage& msg) {
    std::string symbol(msg.symbol, 8);
    symbol.erase(std::find(symbol.begin(), symbol.end(), '\0'), symbol.end());
    
    auto order_book = order_books_[symbol];
    if (order_book) {
        order_book->updateBid(msg.bid_price, msg.bid_size);
        order_book->updateAsk(msg.ask_price, msg.ask_size);
        
        auto tick = order_book->getMarketTick();
        notifyCallbacks(tick);
    }
}

void FeedHandler::processTradeMessage(const TradeMessage& msg) {
    std::string symbol(msg.symbol, 8);
    symbol.erase(std::find(symbol.begin(), symbol.end(), '\0'), symbol.end());
    
    auto order_book = order_books_[symbol];
    if (order_book) {
        order_book->updateTrade(msg.price, msg.size);
        
        auto tick = order_book->getMarketTick();
        notifyCallbacks(tick);
    }
}

void FeedHandler::notifyCallbacks(const MarketTick& tick) {
    std::lock_guard<std::mutex> lock(callback_mutex_);
    for (const auto& callback : callbacks_) {
        callback(tick);
    }
}

void FeedHandler::rateLimitSleep() {
    auto target_rate = target_message_rate_.load();
    
    if (target_rate > 0) {
        // Calculate target interval between messages
        auto target_interval_us = 1000000 / target_rate;  // microseconds
        if (target_interval_us > 10) {  // Don't sleep for less than 10μs
            std::this_thread::sleep_for(std::chrono::microseconds(target_interval_us));
        }
    } else {
        // Default rate limiting - about 1000 messages/sec
        std::this_thread::sleep_for(std::chrono::microseconds(1000));
    }
}

} // namespace Trading
