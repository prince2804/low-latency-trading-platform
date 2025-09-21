#pragma once

#include "common/types.h"
#include "market_data/order_book.h"
#include <string>
#include <vector>
#include <functional>
#include <memory>
#include <atomic>
#include <thread>
#include <mutex>

namespace Trading {

// Real data source types
enum class DataSource {
    SIMULATED,          // Our current simulation
    FINNHUB_HTTP,       // Finnhub HTTP API (free tier)
    ALPHA_VANTAGE_HTTP, // HTTP polling (free, 5 calls/min)
    IEX_CLOUD_HTTP,     // HTTP polling (free tier available)
    POLYGON_WEBSOCKET,  // WebSocket streaming (free tier)
    ALPACA_WEBSOCKET    // WebSocket streaming (free tier)
};

// Real market data configuration
struct RealDataConfig {
    DataSource source = DataSource::SIMULATED;
    std::string api_key = "";
    std::vector<std::string> symbols;
    uint32_t polling_interval_ms = 5000; // For HTTP sources
    bool sandbox_mode = true; // Use sandbox/paper trading endpoints
};

// Callback for real market data
using RealDataCallback = std::function<void(const std::string& symbol, double price, uint64_t timestamp)>;

class RealDataFetcher {
public:
    explicit RealDataFetcher(const RealDataConfig& config);
    ~RealDataFetcher();
    
    // Start/stop real data fetching
    void start();
    void stop();
    
    // Register callback for real data updates
    void registerCallback(RealDataCallback callback);
    
    // Update configuration
    void updateConfig(const RealDataConfig& config);
    
    // Get last prices for symbols
    double getLastPrice(const std::string& symbol) const;
    uint64_t getMessageCount() const { return messages_received_.load(); }
    
    // Static helper to get API requirements
    static std::string getApiRequirements(DataSource source);
    static std::string getSignupUrl(DataSource source);

private:
    RealDataConfig config_;
    std::atomic<bool> running_;
    std::thread fetch_thread_;
    
    // Callbacks
    std::vector<RealDataCallback> callbacks_;
    mutable std::mutex callback_mutex_;
    
    // Price cache
    mutable std::mutex price_mutex_;
    std::unordered_map<std::string, double> last_prices_;
    std::atomic<uint64_t> messages_received_;
    
    // Fetching methods
    void fetchLoop();
    void fetchAlphaVantageData();
    void fetchIEXCloudData();
    void connectPolygonWebSocket();
    void connectAlpacaWebSocket();
    
    // HTTP helper
    std::string httpGet(const std::string& url) const;
    
    // JSON parsing helpers
    void parseAlphaVantageResponse(const std::string& response);
    void parseIEXCloudResponse(const std::string& response);
    
    // Notify callbacks
    void notifyCallbacks(const std::string& symbol, double price, uint64_t timestamp);
};

// Factory function to create fetcher with easy presets
std::unique_ptr<RealDataFetcher> createRealDataFetcher(
    DataSource source, 
    const std::vector<std::string>& symbols,
    const std::string& api_key = ""
);

} // namespace Trading
