#pragma once

#include <string>
#include <vector>
#include <chrono>
#include <memory>
#include <unordered_map>
#include <boost/uuid/uuid.hpp>
#include <boost/uuid/uuid_generators.hpp>
#include <boost/uuid/uuid_io.hpp>

namespace ossbs::common {

// Основные типы данных
using ServiceId = std::string;
using SessionId = std::string;
using AccountId = std::string;
using UserId = std::string;
using Timestamp = std::chrono::system_clock::time_point;
using Duration = std::chrono::milliseconds;
using Money = int64_t; // В копейках/центах для точности
using Rate = double;

// UUID генератор
class UuidGenerator {
public:
    static std::string generate() {
        static boost::uuids::random_generator gen;
        return boost::uuids::to_string(gen());
    }
};

// Типы сервисов
enum class ServiceType {
    VOICE = 1,
    SMS = 2,
    DATA = 3,
    MMS = 4,
    ROAMING = 5
};

// Направления вызовов
enum class CallDirection {
    OUTGOING = 1,
    INCOMING = 2,
    INTERNAL = 3
};

// Статусы обработки
enum class ProcessingStatus {
    PENDING = 1,
    PROCESSING = 2,
    COMPLETED = 3,
    FAILED = 4,
    TIMEOUT = 5
};

// Результат тарификации
struct RatingResult {
    Money charge;
    Rate applied_rate;
    Duration rated_duration;
    ProcessingStatus status;
    std::string error_message;
    Timestamp processed_at;
    
    RatingResult() = default;
    RatingResult(Money c, Rate r, Duration d, ProcessingStatus s = ProcessingStatus::COMPLETED)
        : charge(c), applied_rate(r), rated_duration(d), status(s), 
          processed_at(std::chrono::system_clock::now()) {}
};

// Информация о тарифном плане
struct TariffPlan {
    std::string plan_id;
    std::string name;
    std::unordered_map<ServiceType, Rate> rates;
    Money monthly_fee;
    bool is_active;
    Timestamp valid_from;
    Timestamp valid_to;
};

// Информация об аккаунте
struct AccountInfo {
    AccountId account_id;
    UserId user_id;
    Money balance;
    std::string tariff_plan_id;
    bool is_active;
    Timestamp created_at;
    Timestamp updated_at;
};

// Событие использования услуги
struct UsageEvent {
    SessionId session_id;
    AccountId account_id;
    ServiceType service_type;
    CallDirection direction;
    std::string destination;
    std::string origin;
    Duration duration;
    uint64_t volume_bytes;
    Timestamp start_time;
    Timestamp end_time;
    ProcessingStatus status;
    
    UsageEvent() = default;
    UsageEvent(const SessionId& sid, const AccountId& aid, ServiceType st)
        : session_id(sid), account_id(aid), service_type(st),
          direction(CallDirection::OUTGOING), duration(0), volume_bytes(0),
          start_time(std::chrono::system_clock::now()),
          status(ProcessingStatus::PENDING) {}
};

// Результат биллинга
struct BillingResult {
    SessionId session_id;
    AccountId account_id;
    Money total_charge;
    Money previous_balance;
    Money new_balance;
    ProcessingStatus status;
    std::string error_message;
    Timestamp processed_at;
    
    BillingResult() = default;
    BillingResult(const SessionId& sid, const AccountId& aid, Money charge)
        : session_id(sid), account_id(aid), total_charge(charge),
          previous_balance(0), new_balance(0), status(ProcessingStatus::PENDING),
          processed_at(std::chrono::system_clock::now()) {}
};

// Конфигурация подключения к базе данных
struct DatabaseConfig {
    std::string host = "localhost";
    int port = 5432;
    std::string database = "ossbs";
    std::string username = "ossbs";
    std::string password;
    int pool_size = 10;
    std::chrono::seconds connection_timeout{30};
    std::chrono::seconds query_timeout{60};
    bool enable_ssl = false;
};

// Конфигурация Kafka
struct KafkaConfig {
    std::vector<std::string> bootstrap_servers = {"localhost:9092"};
    std::string client_id = "ossbs-client";
    std::string group_id = "ossbs-group";
    int batch_size = 16384;
    int linger_ms = 5;
    std::string compression_type = "snappy";
    bool enable_idempotence = true;
    int acks = -1; // all replicas
};

// Конфигурация Redis
struct RedisConfig {
    std::string host = "localhost";
    int port = 6379;
    std::string password;
    int database = 0;
    std::chrono::seconds timeout{5};
    int pool_size = 10;
};

// Конфигурация сервера
struct ServerConfig {
    std::string host = "0.0.0.0";
    int port = 8080;
    int threads = std::thread::hardware_concurrency();
    int max_connections = 1000;
    std::chrono::seconds request_timeout{30};
    std::chrono::seconds keep_alive_timeout{60};
    bool enable_metrics = true;
    int metrics_port = 9090;
};

} // namespace ossbs::common
