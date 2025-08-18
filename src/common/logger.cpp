#include "common/logger.hpp"
#include <iostream>
#include <fstream>
#include <sstream>
#include <cstdarg>

namespace ossbs::common {

Logger& Logger::instance() {
    static Logger instance;
    return instance;
}

void Logger::initialize(const LogConfig& config) {
    boost::log::add_common_attributes();
    boost::log::core::get()->add_global_attribute("Scope", boost::log::attributes::named_scope());
    
    current_level_ = config.level;
    
    // Настройка фильтра по уровню
    boost::log::core::get()->set_filter(
        boost::log::trivial::severity >= static_cast<boost::log::trivial::severity_level>(config.level)
    );
    
    // Консольный вывод
    if (config.enable_console) {
        if (config.enable_json) {
            boost::log::add_console_log(
                std::clog,
                boost::log::keywords::format = 
                    "{\"timestamp\":\"%TimeStamp%\",\"level\":\"%Severity%\",\"thread\":\"%ThreadID%\",\"message\":\"%Message%\"}"
            );
        } else {
            boost::log::add_console_log(
                std::clog,
                boost::log::keywords::format = config.format
            );
        }
    }
    
    // Файловый вывод
    if (!config.file_path.empty()) {
        if (config.enable_json) {
            boost::log::add_file_log(
                boost::log::keywords::file_name = config.file_path,
                boost::log::keywords::rotation_size = config.max_file_size,
                boost::log::keywords::max_files = config.max_files,
                boost::log::keywords::format = 
                    "{\"timestamp\":\"%TimeStamp%\",\"level\":\"%Severity%\",\"thread\":\"%ThreadID%\",\"message\":\"%Message%\"}",
                boost::log::keywords::auto_flush = true
            );
        } else {
            boost::log::add_file_log(
                boost::log::keywords::file_name = config.file_path,
                boost::log::keywords::rotation_size = config.max_file_size,
                boost::log::keywords::max_files = config.max_files,
                boost::log::keywords::format = config.format,
                boost::log::keywords::auto_flush = true
            );
        }
    }
}

void Logger::set_level(LogLevel level) {
    current_level_ = level;
    boost::log::core::get()->set_filter(
        boost::log::trivial::severity >= static_cast<boost::log::trivial::severity_level>(level)
    );
}

template<typename... Args>
void Logger::log(LogLevel level, const std::string& format, Args&&... args) {
    if (level < current_level_) {
        return;
    }
    
    std::string message = format_message(format, std::forward<Args>(args)...);
    
    BOOST_LOG_SEV(logger_, static_cast<boost::log::trivial::severity_level>(level)) << message;
}

template<typename T, typename... Args>
std::string Logger::format_message(const std::string& format, T&& value, Args&&... args) {
    size_t pos = format.find("{}");
    if (pos == std::string::npos) {
        return format;
    }
    
    std::ostringstream oss;
    oss << value;
    
    std::string result = format;
    result.replace(pos, 2, oss.str());
    
    if (sizeof...(args) > 0) {
        return format_message(result, std::forward<Args>(args)...);
    }
    
    return result;
}

// Explicit template instantiations for common types
template void Logger::log<>(LogLevel, const std::string&);
template void Logger::log<std::string>(LogLevel, const std::string&, std::string&&);
template void Logger::log<int>(LogLevel, const std::string&, int&&);
template void Logger::log<double>(LogLevel, const std::string&, double&&);
template void Logger::log<size_t>(LogLevel, const std::string&, size_t&&);

// AuditLogger implementation
AuditLogger& AuditLogger::instance() {
    static AuditLogger instance;
    return instance;
}

void AuditLogger::initialize(const LogConfig& config) {
    boost::log::add_common_attributes();
    
    if (!config.file_path.empty()) {
        boost::log::add_file_log(
            boost::log::keywords::file_name = config.file_path + "_audit",
            boost::log::keywords::rotation_size = config.max_file_size,
            boost::log::keywords::max_files = config.max_files,
            boost::log::keywords::format = 
                "{\"timestamp\":\"%TimeStamp%\",\"event_type\":\"%Message%\"}",
            boost::log::keywords::auto_flush = true
        );
    }
}

void AuditLogger::log_event(const AuditEvent& event) {
    std::ostringstream oss;
    oss << "{"
        << "\"event_type\":\"" << event.event_type << "\","
        << "\"user_id\":\"" << event.user_id << "\","
        << "\"resource\":\"" << event.resource << "\","
        << "\"action\":\"" << event.action << "\","
        << "\"result\":\"" << event.result << "\","
        << "\"timestamp\":\"" << std::chrono::duration_cast<std::chrono::milliseconds>(
               event.timestamp.time_since_epoch()).count() << "\"";
    
    for (const auto& [key, value] : event.metadata) {
        oss << ",\"" << key << "\":\"" << value << "\"";
    }
    
    oss << "}";
    
    BOOST_LOG_SEV(audit_logger_, boost::log::trivial::info) << oss.str();
}

// ScopedTimer implementation
ScopedTimer::ScopedTimer(const std::string& operation_name)
    : operation_name_(operation_name)
    , start_time_(std::chrono::high_resolution_clock::now()) {
}

ScopedTimer::~ScopedTimer() {
    auto end_time = std::chrono::high_resolution_clock::now();
    auto duration = std::chrono::duration_cast<std::chrono::microseconds>(end_time - start_time_);
    
    Logger::instance().debug("Operation '{}' took {} microseconds", operation_name_, duration.count());
}

} // namespace ossbs::common
