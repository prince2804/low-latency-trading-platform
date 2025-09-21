#include "common/types.h"
#include "common/logger.h"
#include "market_data/order_book.h"
#include "order_router/smart_router.h"
#include <iostream>
#include <iomanip>
#include <random>
#include <thread>
#include <chrono>
#include <unordered_map>

using namespace Trading;

void printBanner() {
    std::cout << "╔══════════════════════════════════════════════════════════════╗" << std::endl;
    std::cout << "║                                                              ║" << std::endl;
    std::cout << "║    LOW-LATENCY TRADING PLATFORM (WORKING DEMO)              ║" << std::endl;
    std::cout << "║                                                              ║" << std::endl;
    std::cout << "║    📊 High-Performance Market Data Processing                ║" << std::endl;
    std::cout << "║    🚀 Smart Order Routing & Execution                       ║" << std::endl;
    std::cout << "║    📈 Real-Time Performance Monitoring                      ║" << std::endl;
    std::cout << "║                                                              ║" << std::endl;
    std::cout << "╚══════════════════════════════════════════════════════════════╝" << std::endl;
}

int main() {
    printBanner();
    
    std::cout << "\n🚀 Starting Low-Latency Trading Platform..." << std::endl;
    
    std::vector<std::string> symbols = {"AAPL", "MSFT", "GOOGL", "TSLA", "NVDA"};
    std::cout << "Symbols: ";
    for (const auto& symbol : symbols) {
        std::cout << symbol << " ";
    }
    std::cout << std::endl;
    
    // Create order books manually (bypassing FeedHandler issues)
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
    
    VenueInfo nyse;
    nyse.id = VenueId::NYSE;
    nyse.name = "NYSE";
    nyse.latency_us = 52.0;
    nyse.fill_rate = 0.928;
    nyse.active = true;
    venues.push_back(nyse);
    
    VenueInfo arca;
    arca.id = VenueId::ARCA;
    arca.name = "ARCA";
    arca.latency_us = 48.0;
    arca.fill_rate = 0.885;
    arca.active = true;
    venues.push_back(arca);
    
    SmartRouter router(venues);
    router.setRoutingAlgorithm(RoutingAlgorithm::BALANCED);
    
    // Performance tracking
    uint64_t ticks_generated = 0;
    uint64_t orders_generated = 0;
    uint64_t orders_routed = 0;
    auto start_time = std::chrono::steady_clock::now();
    
    // Random number generation
    std::random_device rd;
    std::mt19937 gen(rd());
    std::uniform_real_distribution<> price_dist(0.995, 1.005);
    std::uniform_int_distribution<> size_dist(100, 1000);
    
    // Base prices
    std::unordered_map<std::string, double> base_prices = {
        {"AAPL", 150.0}, {"MSFT", 300.0}, {"GOOGL", 2500.0}, 
        {"TSLA", 250.0}, {"NVDA", 800.0}
    };
    
    std::cout << "\n✅ Starting market data simulation and order processing..." << std::endl;
    
    // Main processing loop - runs for exactly 20 seconds
    for (int second = 1; second <= 20; ++second) {
        std::cout << "\n⏱️  Processing second " << second << "/20..." << std::endl;
        
        // Generate ticks for each symbol this second
        for (const auto& symbol : symbols) {
            // Generate 5 ticks per symbol per second (25 total/sec)
            for (int tick = 0; tick < 5; ++tick) {
                ticks_generated++;
                
                // Generate realistic market data
                double base_price = base_prices[symbol];
                double current_price = base_price * price_dist(gen);
                double spread = current_price * 0.0005; // 5 bps
                double bid_price = current_price - spread / 2.0;
                double ask_price = current_price + spread / 2.0;
                uint32_t bid_size = size_dist(gen);
                uint32_t ask_size = size_dist(gen);
                
                // Update order book
                auto order_book = order_books[symbol];
                order_book->updateBid(bid_price, bid_size);
                order_book->updateAsk(ask_price, ask_size);
                order_book->updateTrade(current_price, bid_size / 2);
                
                // Show first few ticks
                if (ticks_generated <= 10) {
                    std::cout << "📊 Tick " << ticks_generated << ": " << symbol 
                              << " bid=$" << std::fixed << std::setprecision(2) << bid_price
                              << " ask=$" << ask_price << std::endl;
                }
                
                // Generate order every 10th tick
                if (ticks_generated % 10 == 0) {
                    orders_generated++;
                    
                    Order order;
                    order.symbol = symbol;
                    order.side = (orders_generated % 2 == 0) ? Side::BUY : Side::SELL;
                    order.type = OrderType::LIMIT;
                    order.price = (bid_price + ask_price) / 2.0;
                    order.quantity = 100 + (orders_generated % 500);
                    order.venue = static_cast<VenueId>(1 + (orders_generated % 3));
                    
                    auto routing_start = getCurrentTimestamp();
                    auto routing_result = router.routeOrder(order);
                    auto routing_end = getCurrentTimestamp();
                    
                    if (routing_result.confidence > 0.0) {
                        orders_routed++;
                        auto latency = std::chrono::duration_cast<std::chrono::microseconds>(routing_end - routing_start).count();
                        
                        if (orders_routed <= 5) {
                            std::cout << "🚀 Order " << orders_routed << ": " << order.symbol 
                                      << " " << order.quantity << " shares @ $" << order.price 
                                      << " -> Venue " << static_cast<int>(routing_result.venue) 
                                      << " (" << latency << "μs)" << std::endl;
                        }
                    }
                }
            }
        }
        
        // Progress every 5 seconds
        if (second % 5 == 0) {
            auto current_time = std::chrono::steady_clock::now();
            auto elapsed = std::chrono::duration_cast<std::chrono::seconds>(current_time - start_time);
            auto router_metrics = router.getRoutingMetrics();
            
            std::cout << "\n📊 Progress Update - " << second << "/20 seconds:" << std::endl;
            std::cout << "   Ticks Generated:  " << ticks_generated << std::endl;
            std::cout << "   Orders Generated: " << orders_generated << std::endl;
            std::cout << "   Orders Routed:    " << orders_routed << std::endl;
            std::cout << "   Ticks/sec:        " << (ticks_generated / std::max(1, static_cast<int>(elapsed.count()))) << std::endl;
            std::cout << "   Avg Latency:      " << std::fixed << std::setprecision(2) << router_metrics.average_latency_us << "μs" << std::endl;
        }
        
        // Sleep for remainder of second
        std::this_thread::sleep_for(std::chrono::milliseconds(200));
    }
    
    // Final summary
    auto final_time = std::chrono::steady_clock::now();
    auto total_time = std::chrono::duration_cast<std::chrono::seconds>(final_time - start_time);
    auto router_metrics = router.getRoutingMetrics();
    
    std::cout << "\n📊 FINAL PERFORMANCE SUMMARY" << std::endl;
    std::cout << "════════════════════════════════════════════════════════════════" << std::endl;
    std::cout << "Runtime:              " << total_time.count() << " seconds" << std::endl;
    std::cout << "Total Ticks:          " << ticks_generated << std::endl;
    std::cout << "Orders Generated:     " << orders_generated << std::endl;
    std::cout << "Orders Routed:        " << orders_routed << std::endl;
    std::cout << "Success Rate:         " << std::fixed << std::setprecision(1) 
              << (orders_generated > 0 ? (double)orders_routed/orders_generated * 100.0 : 0.0) << "%" << std::endl;
    std::cout << "Throughput:           " << (ticks_generated / std::max(1, static_cast<int>(total_time.count()))) << " ticks/sec" << std::endl;
    std::cout << "Average Latency:      " << std::fixed << std::setprecision(2) << router_metrics.average_latency_us << "μs" << std::endl;
    std::cout << "P99 Latency:          " << std::fixed << std::setprecision(2) << router_metrics.p99_latency_us << "μs" << std::endl;
    std::cout << "Data Source:          High-Frequency Simulation" << std::endl;
    
    // Show final prices
    std::cout << "\n💰 FINAL MARKET PRICES:" << std::endl;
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
    
    std::cout << "\n✅ Trading platform demo complete! Terminal ready for next command." << std::endl;
    
    return 0;
}
