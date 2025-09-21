#include "common/types.h"
#include "common/logger.h"
#include "market_data/order_book.h"
#include "order_router/smart_router.h"
#include <iostream>
#include <iomanip>
#include <curl/curl.h>
#include <nlohmann/json.hpp>
#include <thread>
#include <chrono>

using namespace Trading;

// HTTP response helper
struct HTTPResponse {
    std::string data;
    static size_t WriteCallback(void* contents, size_t size, size_t nmemb, std::string* userp) {
        userp->append((char*)contents, size * nmemb);
        return size * nmemb;
    }
};

std::string httpGet(const std::string& url) {
    CURL* curl = curl_easy_init();
    if (!curl) return "";
    
    HTTPResponse response;
    curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, HTTPResponse::WriteCallback);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &response.data);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT, 10L);
    curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
    
    CURLcode res = curl_easy_perform(curl);
    curl_easy_cleanup(curl);
    
    return (res == CURLE_OK) ? response.data : "";
}

void printBanner() {
    std::cout << "╔══════════════════════════════════════════════════════════════╗" << std::endl;
    std::cout << "║                                                              ║" << std::endl;
    std::cout << "║    LOW-LATENCY TRADING PLATFORM (LIVE DATA)                 ║" << std::endl;
    std::cout << "║                                                              ║" << std::endl;
    std::cout << "║    📊 Real-Time Market Data Integration                      ║" << std::endl;
    std::cout << "║    🚀 Smart Order Routing & Execution                       ║" << std::endl;
    std::cout << "║    📈 Live Performance Monitoring                           ║" << std::endl;
    std::cout << "║                                                              ║" << std::endl;
    std::cout << "╚══════════════════════════════════════════════════════════════╝" << std::endl;
}

int main() {
    curl_global_init(CURL_GLOBAL_DEFAULT);
    
    printBanner();
    
    std::cout << "\n🚀 Starting Low-Latency Trading Platform with LIVE DATA..." << std::endl;
    
    // Your new API key
    std::string api_key = "d37ovr9r01qskreh7ljgd37ovr9r01qskreh7lk0";
    std::vector<std::string> symbols = {"AAPL", "MSFT", "GOOGL"};
    
    std::cout << "API Key: " << api_key.substr(0, 10) << "..." << std::endl;
    std::cout << "Symbols: ";
    for (const auto& symbol : symbols) {
        std::cout << symbol << " ";
    }
    std::cout << std::endl;
    
    // Create order books manually
    std::unordered_map<std::string, std::shared_ptr<OrderBook>> order_books;
    for (const auto& symbol : symbols) {
        order_books[symbol] = std::make_shared<OrderBook>(symbol);
    }
    
    // Create venues
    std::vector<VenueInfo> venues;
    VenueInfo nasdaq;
    nasdaq.id = VenueId::NASDAQ;
    nasdaq.name = "NASDAQ";
    nasdaq.latency_us = 45.0;
    nasdaq.fill_rate = 0.952;
    nasdaq.active = true;
    venues.push_back(nasdaq);
    
    SmartRouter router(venues);
    router.setRoutingAlgorithm(RoutingAlgorithm::BALANCED);
    
    // Performance tracking
    uint64_t api_calls = 0;
    uint64_t orders_generated = 0;
    uint64_t orders_routed = 0;
    uint64_t live_updates = 0;
    auto start_time = std::chrono::steady_clock::now();
    
    std::cout << "\n✅ Starting live data fetching and processing..." << std::endl;
    
    // Fetch live data for exactly 8 cycles (no hanging)
    for (int cycle = 1; cycle <= 8; ++cycle) {
        std::cout << "\n🌐 Live Data Cycle " << cycle << "/8 - Fetching from Finnhub..." << std::endl;
        
        for (const auto& symbol : symbols) {
            std::string url = "https://finnhub.io/api/v1/quote?symbol=" + symbol + 
                             "&token=" + api_key;
            
            std::cout << "  📡 Fetching " << symbol << "..." << std::endl;
            std::string response = httpGet(url);
            api_calls++;
            
            if (!response.empty()) {
                try {
                    auto json = nlohmann::json::parse(response);
                    
                    if (json.contains("c")) {
                        double current_price = json["c"];
                        double open = json.contains("o") ? json["o"].get<double>() : current_price;
                        double high = json.contains("h") ? json["h"].get<double>() : current_price;
                        double low = json.contains("l") ? json["l"].get<double>() : current_price;
                        
                        // Create realistic bid/ask
                        double spread = current_price * 0.0008; // 8 bps
                        double bid_price = current_price - spread / 2.0;
                        double ask_price = current_price + spread / 2.0;
                        
                        // Update order book
                        auto order_book = order_books[symbol];
                        order_book->updateBid(bid_price, 1000);
                        order_book->updateAsk(ask_price, 1000);
                        order_book->updateTrade(current_price, 500);
                        
                        live_updates++;
                        
                        std::cout << "  ✅ " << symbol << ": $" << std::fixed << std::setprecision(2) 
                                  << current_price << " (O:" << open << " H:" << high << " L:" << low << ")" << std::endl;
                        
                        // Generate order for this live update
                        orders_generated++;
                        
                        Order order;
                        order.symbol = symbol;
                        order.side = (orders_generated % 2 == 0) ? Side::BUY : Side::SELL;
                        order.type = OrderType::LIMIT;
                        order.price = (bid_price + ask_price) / 2.0;
                        order.quantity = 100 + (orders_generated % 200);
                        order.venue = VenueId::NASDAQ;
                        
                        auto routing_start = getCurrentTimestamp();
                        auto routing_result = router.routeOrder(order);
                        auto routing_end = getCurrentTimestamp();
                        
                        if (routing_result.confidence > 0.0) {
                            orders_routed++;
                            auto latency = std::chrono::duration_cast<std::chrono::microseconds>(routing_end - routing_start).count();
                            
                            std::cout << "  🚀 LIVE Order " << orders_routed << ": " << order.symbol 
                                      << " " << order.quantity << " shares @ $" << order.price 
                                      << " (" << latency << "μs)" << std::endl;
                        }
                        
                    } else {
                        std::cout << "  ⚠️  " << symbol << ": No current price in response" << std::endl;
                    }
                } catch (const std::exception& e) {
                    std::cout << "  ❌ Error parsing " << symbol << ": " << e.what() << std::endl;
                }
            } else {
                std::cout << "  ❌ No data received for " << symbol << std::endl;
            }
            
            // Rate limiting between symbols (important for API limits)
            std::this_thread::sleep_for(std::chrono::milliseconds(1000));
        }
        
        // Progress update after each cycle
        auto current_time = std::chrono::steady_clock::now();
        auto elapsed = std::chrono::duration_cast<std::chrono::seconds>(current_time - start_time);
        auto router_metrics = router.getRoutingMetrics();
        
        std::cout << "\n📊 Progress Update - Cycle " << cycle << "/8:" << std::endl;
        std::cout << "   Runtime:          " << elapsed.count() << " seconds" << std::endl;
        std::cout << "   API Calls:        " << api_calls << std::endl;
        std::cout << "   Live Updates:     " << live_updates << std::endl;
        std::cout << "   Orders Generated: " << orders_generated << std::endl;
        std::cout << "   Orders Routed:    " << orders_routed << std::endl;
        std::cout << "   Avg Latency:      " << std::fixed << std::setprecision(2) << router_metrics.average_latency_us << "μs" << std::endl;
        
        // Wait between cycles
        std::this_thread::sleep_for(std::chrono::seconds(2));
    }
    
    // Final summary
    auto final_time = std::chrono::steady_clock::now();
    auto total_time = std::chrono::duration_cast<std::chrono::seconds>(final_time - start_time);
    auto router_metrics = router.getRoutingMetrics();
    
    std::cout << "\n📊 FINAL PERFORMANCE SUMMARY (LIVE DATA)" << std::endl;
    std::cout << "════════════════════════════════════════════════════════════════" << std::endl;
    std::cout << "Runtime:              " << total_time.count() << " seconds" << std::endl;
    std::cout << "Total API Calls:      " << api_calls << std::endl;
    std::cout << "Live Updates:         " << live_updates << std::endl;
    std::cout << "Orders Generated:     " << orders_generated << std::endl;
    std::cout << "Orders Routed:        " << orders_routed << std::endl;
    std::cout << "Success Rate:         " << std::fixed << std::setprecision(1) 
              << (orders_generated > 0 ? (double)orders_routed/orders_generated * 100.0 : 0.0) << "%" << std::endl;
    std::cout << "Average Latency:      " << std::fixed << std::setprecision(2) << router_metrics.average_latency_us << "μs" << std::endl;
    std::cout << "P99 Latency:          " << std::fixed << std::setprecision(2) << router_metrics.p99_latency_us << "μs" << std::endl;
    std::cout << "Data Source:          Finnhub (Live Market Data)" << std::endl;
    std::cout << "API Key Used:         " << api_key.substr(0, 10) << "..." << std::endl;
    
    // Show final live prices
    std::cout << "\n💰 FINAL LIVE MARKET PRICES:" << std::endl;
    for (const auto& symbol : symbols) {
        auto order_book = order_books[symbol];
        auto tick = order_book->getMarketTick();
        if (tick.bid_price > 0 && tick.ask_price > 0) {
            double mid = (tick.bid_price + tick.ask_price) / 2.0;
            std::cout << "  " << symbol << ": $" << std::fixed << std::setprecision(2) 
                      << tick.bid_price << " x " << tick.ask_price 
                      << " (mid: $" << mid << ")" << std::endl;
        }
    }
    
    std::cout << "\n✅ Live trading platform demo complete! Terminal ready for next command." << std::endl;
    
    curl_global_cleanup();
    return 0;
}
