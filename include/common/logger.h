#pragma once

#include <string>
#include <memory>
#include <sstream>
#include <mutex>

namespace Trading {

enum class LogLevel {
    DEBUG = 0,
    INFO = 1,
    WARN = 2,
    ERROR = 3,
    CRITICAL = 4
};

class Logger {
public:
    static Logger& getInstance();
    
    void setLogLevel(LogLevel level);
    void log(LogLevel level, const std::string& message);
    
    template<typename... Args>
    void debug(const std::string& format, Args&&... args) {
        if (current_level_ <= LogLevel::DEBUG) {
            log(LogLevel::DEBUG, formatString(format, std::forward<Args>(args)...));
        }
    }
    
    void debug(const std::string& message) {
        if (current_level_ <= LogLevel::DEBUG) {
            log(LogLevel::DEBUG, message);
        }
    }
    
    template<typename... Args>
    void info(const std::string& format, Args&&... args) {
        if (current_level_ <= LogLevel::INFO) {
            log(LogLevel::INFO, formatString(format, std::forward<Args>(args)...));
        }
    }
    
    void info(const std::string& message) {
        if (current_level_ <= LogLevel::INFO) {
            log(LogLevel::INFO, message);
        }
    }
    
    template<typename... Args>
    void warn(const std::string& format, Args&&... args) {
        if (current_level_ <= LogLevel::WARN) {
            log(LogLevel::WARN, formatString(format, std::forward<Args>(args)...));
        }
    }
    
    // Overload for no-argument case
    void warn(const std::string& message) {
        if (current_level_ <= LogLevel::WARN) {
            log(LogLevel::WARN, message);
        }
    }
    
    template<typename... Args>
    void error(const std::string& format, Args&&... args) {
        if (current_level_ <= LogLevel::ERROR) {
            log(LogLevel::ERROR, formatString(format, std::forward<Args>(args)...));
        }
    }
    
    void error(const std::string& message) {
        if (current_level_ <= LogLevel::ERROR) {
            log(LogLevel::ERROR, message);
        }
    }
    
    template<typename... Args>
    void critical(const std::string& format, Args&&... args) {
        log(LogLevel::CRITICAL, formatString(format, std::forward<Args>(args)...));
    }
    
    void critical(const std::string& message) {
        log(LogLevel::CRITICAL, message);
    }

private:
    Logger() = default;
    
    template<typename... Args>
    std::string formatString(const std::string& format, Args&&... args) {
        // Simple string replacement - in production would use fmt library
        std::ostringstream oss;
        formatImpl(oss, format, std::forward<Args>(args)...);
        return oss.str();
    }
    
    template<typename T>
    void formatImpl(std::ostringstream& oss, const std::string& format, T&& value) {
        size_t pos = format.find("{}");
        if (pos != std::string::npos) {
            oss << format.substr(0, pos) << value << format.substr(pos + 2);
        } else {
            oss << format;
        }
    }
    
    template<typename T, typename... Args>
    void formatImpl(std::ostringstream& oss, const std::string& format, T&& value, Args&&... args) {
        size_t pos = format.find("{}");
        if (pos != std::string::npos) {
            oss << format.substr(0, pos) << value;
            std::string remaining = format.substr(pos + 2);
            formatImpl(oss, remaining, std::forward<Args>(args)...);
        } else {
            oss << format;
        }
    }
    
    LogLevel current_level_ = LogLevel::INFO;
    std::mutex log_mutex_;
};

// Convenience macros
#define LOG_DEBUG(...) Trading::Logger::getInstance().debug(__VA_ARGS__)
#define LOG_INFO(...) Trading::Logger::getInstance().info(__VA_ARGS__)
#define LOG_WARN(...) Trading::Logger::getInstance().warn(__VA_ARGS__)
#define LOG_ERROR(...) Trading::Logger::getInstance().error(__VA_ARGS__)
#define LOG_CRITICAL(...) Trading::Logger::getInstance().critical(__VA_ARGS__)

} // namespace Trading
