#include "market_data/real_data_fetcher.h"
#include "common/logger.h"
#include <curl/curl.h>
#include <nlohmann/json.hpp>
#include <sstream>
#include <chrono>

namespace Trading {

// Helper for HTTP responses
struct HTTPResponse {
    std::string data;
    static size_t WriteCallback(void* contents, size_t size, size_t nmemb, std::string* userp) {
        userp->append((char*)contents, size * nmemb);
        return size * nmemb;
    }
};

RealDataFetcher::RealDataFetcher(const RealDataConfig& config)
    : config_(config), running_(false), messages_received_(0) {
    
    // Initialize curl
    curl_global_init(CURL_GLOBAL_DEFAULT);
    
    LOG_INFO("RealDataFetcher initialized for {} symbols using source: {}", 
             config_.symbols.size(), static_cast<int>(config_.source));
    
    if (config_.source != DataSource::SIMULATED) {
        LOG_INFO("API Requirements: {}", getApiRequirements(config_.source));
        LOG_INFO("Sign up at: {}", getSignupUrl(config_.source));
    }
}

RealDataFetcher::~RealDataFetcher() {
    stop();
    curl_global_cleanup();
}

void RealDataFetcher::start() {
    if (running_.load()) {
        LOG_WARN("RealDataFetcher already running");
        return;
    }
    
    if (config_.source == DataSource::SIMULATED) {
        LOG_INFO("Using simulated data - no real fetching needed");
        return;
    }
    
    running_.store(true);
    fetch_thread_ = std::thread(&RealDataFetcher::fetchLoop, this);
    LOG_INFO("RealDataFetcher started");
}

void RealDataFetcher::stop() {
    if (!running_.load()) return;
    
    running_.store(false);
    if (fetch_thread_.joinable()) {
        fetch_thread_.join();
    }
    LOG_INFO("RealDataFetcher stopped");
}

void RealDataFetcher::registerCallback(RealDataCallback callback) {
    std::lock_guard<std::mutex> lock(callback_mutex_);
    callbacks_.push_back(callback);
}

double RealDataFetcher::getLastPrice(const std::string& symbol) const {
    std::lock_guard<std::mutex> lock(price_mutex_);
    auto it = last_prices_.find(symbol);
    return (it != last_prices_.end()) ? it->second : 0.0;
}

void RealDataFetcher::fetchLoop() {
    LOG_INFO("Real data fetch loop started");
    
    while (running_.load()) {
        try {
            switch (config_.source) {
                case DataSource::FINNHUB_HTTP:
                    fetchFinnhubData();
                    break;
                case DataSource::ALPHA_VANTAGE_HTTP:
                    fetchAlphaVantageData();
                    break;
                case DataSource::IEX_CLOUD_HTTP:
                    fetchIEXCloudData();
                    break;
                case DataSource::POLYGON_WEBSOCKET:
                    LOG_WARN("WebSocket not implemented - using HTTP fallback");
                    fetchIEXCloudData();
                    break;
                case DataSource::ALPACA_WEBSOCKET:
                    LOG_WARN("WebSocket not implemented - using HTTP fallback");
                    fetchIEXCloudData();
                    break;
                default:
                    LOG_ERROR("Unknown data source");
                    return;
            }
            
            // Wait before next fetch
            std::this_thread::sleep_for(std::chrono::milliseconds(config_.polling_interval_ms));
            
        } catch (const std::exception& e) {
            LOG_ERROR("Error in fetch loop: {}", e.what());
            std::this_thread::sleep_for(std::chrono::seconds(10)); // Back off on error
        }
    }
    
    LOG_INFO("Real data fetch loop ended");
}

void RealDataFetcher::fetchFinnhubData() {
    // Finnhub API - good free tier, real-time data
    for (const auto& symbol : config_.symbols) {
        if (!running_.load()) break;
        
        std::string url = "https://finnhub.io/api/v1/quote?symbol=" + symbol + 
                         "&token=" + config_.api_key;
        
        std::string response = httpGet(url);
        if (!response.empty()) {
            parseFinnhubResponse(response, symbol);
        }
        
        // Rate limiting - Finnhub allows 60 calls/minute for free tier
        std::this_thread::sleep_for(std::chrono::milliseconds(1200)); // ~50 calls/min to be safe
    }
}

void RealDataFetcher::fetchAlphaVantageData() {
    // Alpha Vantage free tier: 5 API requests per minute
    for (const auto& symbol : config_.symbols) {
        if (!running_.load()) break;
        
        std::string url = "https://www.alphavantage.co/query?"
                         "function=GLOBAL_QUOTE&symbol=" + symbol + 
                         "&apikey=" + config_.api_key;
        
        std::string response = httpGet(url);
        if (!response.empty()) {
            parseAlphaVantageResponse(response);
        }
        
        // Rate limiting - wait between requests
        std::this_thread::sleep_for(std::chrono::seconds(15)); // Conservative rate limit
    }
}

void RealDataFetcher::fetchIEXCloudData() {
    // IEX Cloud has generous free tier
    if (config_.symbols.empty()) return;
    
    // Batch request for all symbols
    std::string symbols_str = config_.symbols[0];
    for (size_t i = 1; i < config_.symbols.size(); ++i) {
        symbols_str += "," + config_.symbols[i];
    }
    
    std::string url = config_.sandbox_mode ?
        "https://sandbox.iexapis.com/stable/stock/market/batch?symbols=" + symbols_str + 
        "&types=quote&token=" + config_.api_key :
        "https://cloud.iexapis.com/stable/stock/market/batch?symbols=" + symbols_str + 
        "&types=quote&token=" + config_.api_key;
    
    std::string response = httpGet(url);
    if (!response.empty()) {
        parseIEXCloudResponse(response);
    }
}

std::string RealDataFetcher::httpGet(const std::string& url) const {
    CURL* curl = curl_easy_init();
    if (!curl) {
        LOG_ERROR("Failed to initialize CURL");
        return "";
    }
    
    HTTPResponse response;
    
    curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, HTTPResponse::WriteCallback);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &response.data);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT, 10L); // 10 second timeout
    curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
    
    CURLcode res = curl_easy_perform(curl);
    curl_easy_cleanup(curl);
    
    if (res != CURLE_OK) {
        LOG_ERROR("HTTP request failed: {}", curl_easy_strerror(res));
        return "";
    }
    
    return response.data;
}

void RealDataFetcher::parseFinnhubResponse(const std::string& response, const std::string& symbol) {
    try {
        auto json = nlohmann::json::parse(response);
        
        if (json.contains("c")) { // current price
            double price = json["c"];
            double open = json.contains("o") ? json["o"].get<double>() : price;
            double high = json.contains("h") ? json["h"].get<double>() : price;
            double low = json.contains("l") ? json["l"].get<double>() : price;
            
            auto timestamp = std::chrono::duration_cast<std::chrono::microseconds>(
                std::chrono::system_clock::now().time_since_epoch()).count();
            
            {
                std::lock_guard<std::mutex> lock(price_mutex_);
                last_prices_[symbol] = price;
            }
            
            notifyCallbacks(symbol, price, timestamp);
            messages_received_.fetch_add(1);
            
            LOG_DEBUG("Finnhub: {} = ${:.2f} (O:{:.2f} H:{:.2f} L:{:.2f})", 
                     symbol, price, open, high, low);
        }
        
    } catch (const std::exception& e) {
        LOG_ERROR("Failed to parse Finnhub response for {}: {}", symbol, e.what());
    }
}

void RealDataFetcher::parseAlphaVantageResponse(const std::string& response) {
    try {
        auto json = nlohmann::json::parse(response);
        
        if (json.contains("Global Quote")) {
            auto quote = json["Global Quote"];
            std::string symbol = quote["01. Symbol"];
            double price = std::stod(quote["05. price"].get<std::string>());
            
            auto timestamp = std::chrono::duration_cast<std::chrono::microseconds>(
                std::chrono::system_clock::now().time_since_epoch()).count();
            
            {
                std::lock_guard<std::mutex> lock(price_mutex_);
                last_prices_[symbol] = price;
            }
            
            notifyCallbacks(symbol, price, timestamp);
            messages_received_.fetch_add(1);
            
            LOG_DEBUG("Alpha Vantage: {} = ${:.2f}", symbol, price);
        }
        
    } catch (const std::exception& e) {
        LOG_ERROR("Failed to parse Alpha Vantage response: {}", e.what());
    }
}

void RealDataFetcher::parseIEXCloudResponse(const std::string& response) {
    try {
        auto json = nlohmann::json::parse(response);
        
        for (auto& [symbol, data] : json.items()) {
            if (data.contains("quote")) {
                auto quote = data["quote"];
                double price = quote["latestPrice"];
                
                auto timestamp = std::chrono::duration_cast<std::chrono::microseconds>(
                    std::chrono::system_clock::now().time_since_epoch()).count();
                
                {
                    std::lock_guard<std::mutex> lock(price_mutex_);
                    last_prices_[symbol] = price;
                }
                
                notifyCallbacks(symbol, price, timestamp);
                messages_received_.fetch_add(1);
                
                LOG_DEBUG("IEX Cloud: {} = ${:.2f}", symbol, price);
            }
        }
        
    } catch (const std::exception& e) {
        LOG_ERROR("Failed to parse IEX Cloud response: {}", e.what());
    }
}

void RealDataFetcher::notifyCallbacks(const std::string& symbol, double price, uint64_t timestamp) {
    std::lock_guard<std::mutex> lock(callback_mutex_);
    for (const auto& callback : callbacks_) {
        callback(symbol, price, timestamp);
    }
}

std::string RealDataFetcher::getApiRequirements(DataSource source) {
    switch (source) {
        case DataSource::FINNHUB_HTTP:
            return "Free API key, 60 requests/minute, real-time data";
        case DataSource::ALPHA_VANTAGE_HTTP:
            return "Free API key, 5 requests/minute, 500 requests/day";
        case DataSource::IEX_CLOUD_HTTP:
            return "Free API key, 500,000 requests/month (sandbox unlimited)";
        case DataSource::POLYGON_WEBSOCKET:
            return "Free tier: 2 concurrent connections, delayed data";
        case DataSource::ALPACA_WEBSOCKET:
            return "Free paper trading account, real-time market data";
        default:
            return "No API required";
    }
}

std::string RealDataFetcher::getSignupUrl(DataSource source) {
    switch (source) {
        case DataSource::FINNHUB_HTTP:
            return "https://finnhub.io/";
        case DataSource::ALPHA_VANTAGE_HTTP:
            return "https://www.alphavantage.co/support/#api-key";
        case DataSource::IEX_CLOUD_HTTP:
            return "https://iexcloud.io/";
        case DataSource::POLYGON_WEBSOCKET:
            return "https://polygon.io/";
        case DataSource::ALPACA_WEBSOCKET:
            return "https://alpaca.markets/";
        default:
            return "";
    }
}

std::unique_ptr<RealDataFetcher> createRealDataFetcher(
    DataSource source, 
    const std::vector<std::string>& symbols,
    const std::string& api_key) {
    
    RealDataConfig config;
    config.source = source;
    config.symbols = symbols;
    config.api_key = api_key;
    config.polling_interval_ms = (source == DataSource::ALPHA_VANTAGE_HTTP) ? 15000 : 5000;
    
    return std::make_unique<RealDataFetcher>(config);
}

} // namespace Trading
