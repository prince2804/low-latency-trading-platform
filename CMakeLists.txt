cmake_minimum_required(VERSION 3.16)
project(LowLatencyTradingPlatform)

# Set C++ standard
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Performance optimization flags
set(CMAKE_CXX_FLAGS_RELEASE "-O3 -DNDEBUG -march=native -mtune=native -ffast-math")
set(CMAKE_CXX_FLAGS_DEBUG "-g -O0 -DDEBUG -Wall -Wextra")

# Set default build type
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()

# Find required packages
find_package(Threads REQUIRED)

# Enable link-time optimization for Release builds
if(CMAKE_BUILD_TYPE STREQUAL "Release")
    include(CheckIPOSupported)
    check_ipo_supported(RESULT supported OUTPUT error)
    if(supported)
        set(CMAKE_INTERPROCEDURAL_OPTIMIZATION TRUE)
    endif()
endif()

# Include directories
include_directories(
    ${CMAKE_CURRENT_SOURCE_DIR}/include
)

# Source files
set(COMMON_SOURCES
    src/common/logger.cpp
    src/common/timing.cpp
    src/common/thread_utils.cpp
)

set(MARKET_DATA_SOURCES
    src/market_data/feed_handler.cpp
    src/market_data/order_book.cpp
    src/market_data/message_parser.cpp
    src/market_data/data_aggregator.cpp
)

set(ORDER_ROUTER_SOURCES
    src/order_router/smart_router.cpp
    src/order_router/venue_gateway.cpp
    src/order_router/execution_engine.cpp
    src/order_router/routing_algorithms.cpp
)

set(PERFORMANCE_SOURCES
    src/performance/latency_tracker.cpp
    src/performance/throughput_monitor.cpp
    src/performance/benchmark_suite.cpp
)

# Create static libraries
add_library(common STATIC ${COMMON_SOURCES})
add_library(market_data STATIC ${MARKET_DATA_SOURCES})
add_library(order_router STATIC ${ORDER_ROUTER_SOURCES})
add_library(performance STATIC ${PERFORMANCE_SOURCES})

# Link dependencies
target_link_libraries(market_data common Threads::Threads)
target_link_libraries(order_router common market_data Threads::Threads)
target_link_libraries(performance common Threads::Threads)

# Trading platform executables
add_executable(simulated_platform simulated_trading_platform.cpp)
add_executable(live_platform live_trading_platform.cpp)
target_link_libraries(simulated_platform
    common
    market_data
    order_router
    performance
    Threads::Threads
)

target_link_libraries(live_platform
    common
    market_data
    order_router
    performance
    Threads::Threads
    curl
)

# Installation
install(TARGETS simulated_platform live_platform
    RUNTIME DESTINATION bin
)

# Print build configuration
message(STATUS "")
message(STATUS "Low-Latency Trading Platform Configuration:")
message(STATUS "  Build type: ${CMAKE_BUILD_TYPE}")
message(STATUS "  C++ standard: ${CMAKE_CXX_STANDARD}")
message(STATUS "  Compiler: ${CMAKE_CXX_COMPILER_ID} ${CMAKE_CXX_COMPILER_VERSION}")
message(STATUS "  LTO enabled: ${CMAKE_INTERPROCEDURAL_OPTIMIZATION}")
message(STATUS "")
