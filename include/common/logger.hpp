#pragma once

#include <boost/log/core.hpp>
#include <boost/log/trivial.hpp>
#include <boost/log/expressions.hpp>
#include <boost/log/sinks/text_file_backend.hpp>
#include <boost/log/sinks/text_ostream_backend.hpp>
#include <boost/log/utility/setup/file.hpp>
#include <boost/log/utility/setup/console.hpp>
#include <boost/log/utility/setup/common_attributes.hpp>
#include <boost/log/sources/severity_logger.hpp>
#include <boost/log/sources/record_ostream.hpp>
#include <boost/log/attributes/timer.hpp>
#include <boost/log/attributes/named_scope.hpp>
#include <string>
#include <memory>

namespace ossbs::common {

// Уровни логирования
enum class LogLevel {
    TRACE = 0,
    DEBUG = 1,
    INFO = 2,
    WARNING = 3,
    ERROR = 4,
    FATAL = 5
};

// Конфигурация логгера
struct LogConfig {
    LogLevel level = LogLevel::INFO;
    std::string format = "[%TimeStamp%] [%Severity%] [%ThreadID%] %Message%";
    std::string file_path;
    size_t max_file_size = 100 * 1024 * 1024; // 100MB
    size_t max_files = 10;
    bool enable_console = true;
    bool enable_json = false;
};

// Основной класс логгера
class Logger {
public:
    using severity_logger = boost::log::sources::severity_logger<LogLevel>;
    
    static Logger& instance();
    
    void initialize(const LogConfig& config);
    void set_level(LogLevel level);
    
    template<typename... Args>
    void trace(const std::string& format, Args&&... args) {
        log(LogLevel::TRACE, format, std::forward<Args>(args)...);
    }
    
    template<typename... Args>
    void debug(const std::string& format, Args&&... args) {
        log(LogLevel::DEBUG, format, std::forward<Args>(args)...);
    }
    
    template<typename... Args>
    void info(const std::string& format, Args&&... args) {
        log(LogLevel::INFO, format, std::forward<Args>(args)...);
    }
    
    template<typename... Args>
    void warning(const std::string& format, Args&&... args) {
        log(LogLevel::WARNING, format, std::forward<Args>(args)...);
    }
    
    template<typename... Args>
    void error(const std::string& format, Args&&... args) {
        log(LogLevel::ERROR, format, std::forward<Args>(args)...);
    }
    
    template<typename... Args>
    void fatal(const std::string& format, Args&&... args) {
        log(LogLevel::FATAL, format, std::forward<Args>(args)...);
    }

private:
    Logger() = default;
    
    template<typename... Args>
    void log(LogLevel level, const std::string& format, Args&&... args);
    
    std::string format_message(const std::string& format) {
        return format;
    }
    
    template<typename T, typename... Args>
    std::string format_message(const std::string& format, T&& value, Args&&... args);
    
    severity_logger logger_;
    LogLevel current_level_ = LogLevel::INFO;
};

// Удобные макросы для логирования
#define LOG_TRACE(...) ossbs::common::Logger::instance().trace(__VA_ARGS__)
#define LOG_DEBUG(...) ossbs::common::Logger::instance().debug(__VA_ARGS__)
#define LOG_INFO(...) ossbs::common::Logger::instance().info(__VA_ARGS__)
#define LOG_WARNING(...) ossbs::common::Logger::instance().warning(__VA_ARGS__)
#define LOG_ERROR(...) ossbs::common::Logger::instance().error(__VA_ARGS__)
#define LOG_FATAL(...) ossbs::common::Logger::instance().fatal(__VA_ARGS__)

// Структурированное логирование для аудита
class AuditLogger {
public:
    struct AuditEvent {
        std::string event_type;
        std::string user_id;
        std::string resource;
        std::string action;
        std::string result;
        std::chrono::system_clock::time_point timestamp;
        std::unordered_map<std::string, std::string> metadata;
    };
    
    static AuditLogger& instance();
    void initialize(const LogConfig& config);
    void log_event(const AuditEvent& event);
    
private:
    AuditLogger() = default;
    severity_logger audit_logger_;
};

// RAII класс для измерения времени выполнения
class ScopedTimer {
public:
    explicit ScopedTimer(const std::string& operation_name);
    ~ScopedTimer();
    
private:
    std::string operation_name_;
    std::chrono::high_resolution_clock::time_point start_time_;
};

#define MEASURE_TIME(name) ossbs::common::ScopedTimer timer(name)

} // namespace ossbs::common

// Регистрация LogLevel в Boost.Log
namespace boost {
namespace log {

template<>
struct is_ostream_streamable<ossbs::common::LogLevel> : std::true_type {};

template<typename CharT, typename TraitsT>
std::basic_ostream<CharT, TraitsT>& operator<<(
    std::basic_ostream<CharT, TraitsT>& stream,
    ossbs::common::LogLevel level) {
    
    static const char* const level_names[] = {
        "TRACE", "DEBUG", "INFO", "WARNING", "ERROR", "FATAL"
    };
    
    if (static_cast<size_t>(level) < sizeof(level_names) / sizeof(level_names[0])) {
        stream << level_names[static_cast<size_t>(level)];
    } else {
        stream << "UNKNOWN";
    }
    
    return stream;
}

} // namespace log
} // namespace boost
