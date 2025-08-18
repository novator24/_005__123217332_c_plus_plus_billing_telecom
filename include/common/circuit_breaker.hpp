#pragma once

#include "common/types.hpp"
#include "common/logger.hpp"
#include "common/metrics.hpp"
#include <functional>
#include <chrono>
#include <atomic>
#include <mutex>
#include <future>

namespace ossbs::common {

// Состояния Circuit Breaker
enum class CircuitBreakerState {
    CLOSED,     // Нормальная работа
    OPEN,       // Сервис недоступен
    HALF_OPEN   // Тестирование восстановления
};

// Конфигурация Circuit Breaker
struct CircuitBreakerConfig {
    size_t failure_threshold = 5;                              // Количество ошибок для открытия
    size_t success_threshold = 3;                              // Количество успехов для закрытия
    std::chrono::milliseconds timeout = std::chrono::milliseconds(60000);  // Таймаут в открытом состоянии
    std::chrono::milliseconds reset_timeout = std::chrono::milliseconds(30000); // Таймаут сброса статистики
    double failure_rate_threshold = 0.5;                       // Порог процента ошибок
    size_t minimum_request_threshold = 10;                     // Минимальное количество запросов для анализа
};

// Исключение для открытого Circuit Breaker
class CircuitBreakerOpenException : public std::runtime_error {
public:
    explicit CircuitBreakerOpenException(const std::string& message)
        : std::runtime_error("Circuit breaker is open: " + message) {}
};

// Circuit Breaker реализация
class CircuitBreaker {
public:
    explicit CircuitBreaker(const std::string& name, const CircuitBreakerConfig& config = {});
    ~CircuitBreaker() = default;
    
    // Основной метод выполнения функции
    template<typename Func, typename... Args>
    auto execute(Func&& func, Args&&... args) -> decltype(func(args...));
    
    // Асинхронное выполнение
    template<typename Func, typename... Args>
    auto execute_async(Func&& func, Args&&... args) -> std::future<decltype(func(args...))>;
    
    // Проверка состояния
    CircuitBreakerState get_state() const;
    bool is_closed() const;
    bool is_open() const;
    bool is_half_open() const;
    
    // Статистика
    size_t get_failure_count() const;
    size_t get_success_count() const;
    size_t get_total_requests() const;
    double get_failure_rate() const;
    std::chrono::system_clock::time_point get_last_failure_time() const;
    
    // Управление состоянием
    void force_open();
    void force_close();
    void reset();
    
    // Конфигурация
    void update_config(const CircuitBreakerConfig& config);
    CircuitBreakerConfig get_config() const;
    
private:
    std::string name_;
    CircuitBreakerConfig config_;
    
    mutable std::mutex mutex_;
    std::atomic<CircuitBreakerState> state_{CircuitBreakerState::CLOSED};
    std::atomic<size_t> failure_count_{0};
    std::atomic<size_t> success_count_{0};
    std::atomic<size_t> total_requests_{0};
    std::atomic<std::chrono::system_clock::time_point> last_failure_time_;
    std::atomic<std::chrono::system_clock::time_point> last_attempt_time_;
    
    // Метрики
    std::shared_ptr<Counter> requests_total_;
    std::shared_ptr<Counter> failures_total_;
    std::shared_ptr<Counter> open_events_;
    std::shared_ptr<Gauge> state_gauge_;
    std::shared_ptr<Histogram> execution_time_;
    
    bool should_allow_request();
    void record_success();
    void record_failure();
    void transition_to_open();
    void transition_to_half_open();
    void transition_to_closed();
    void update_metrics();
    bool is_timeout_expired() const;
    void reset_counters();
};

// Circuit Breaker Manager для управления множественными breakers
class CircuitBreakerManager {
public:
    static CircuitBreakerManager& instance();
    
    // Создание и получение circuit breakers
    std::shared_ptr<CircuitBreaker> get_circuit_breaker(const std::string& name,
                                                       const CircuitBreakerConfig& config = {});
    
    std::shared_ptr<CircuitBreaker> create_circuit_breaker(const std::string& name,
                                                          const CircuitBreakerConfig& config = {});
    
    // Удаление circuit breaker
    bool remove_circuit_breaker(const std::string& name);
    
    // Получение списка всех breakers
    std::vector<std::string> get_circuit_breaker_names() const;
    
    // Массовые операции
    void force_open_all();
    void force_close_all();
    void reset_all();
    
    // Глобальная конфигурация
    void set_default_config(const CircuitBreakerConfig& config);
    CircuitBreakerConfig get_default_config() const;
    
    // Статистика
    size_t get_total_circuit_breakers() const;
    size_t get_open_circuit_breakers() const;
    size_t get_half_open_circuit_breakers() const;
    
private:
    CircuitBreakerManager() = default;
    
    mutable std::shared_mutex breakers_mutex_;
    std::unordered_map<std::string, std::shared_ptr<CircuitBreaker>> breakers_;
    CircuitBreakerConfig default_config_;
};

// Специализированные Circuit Breakers для различных сервисов
class DatabaseCircuitBreaker : public CircuitBreaker {
public:
    explicit DatabaseCircuitBreaker(const std::string& name);
    
    template<typename Func>
    auto execute_query(Func&& query_func) -> decltype(query_func());
    
private:
    static CircuitBreakerConfig create_db_config();
};

class KafkaCircuitBreaker : public CircuitBreaker {
public:
    explicit KafkaCircuitBreaker(const std::string& name);
    
    template<typename Func>
    auto execute_kafka_operation(Func&& kafka_func) -> decltype(kafka_func());
    
private:
    static CircuitBreakerConfig create_kafka_config();
};

class HttpCircuitBreaker : public CircuitBreaker {
public:
    explicit HttpCircuitBreaker(const std::string& name);
    
    template<typename Func>
    auto execute_http_request(Func&& http_func) -> decltype(http_func());
    
private:
    static CircuitBreakerConfig create_http_config();
};

// Retry механизм с exponential backoff
class RetryPolicy {
public:
    struct Config {
        size_t max_attempts = 3;
        std::chrono::milliseconds initial_delay = std::chrono::milliseconds(100);
        std::chrono::milliseconds max_delay = std::chrono::milliseconds(30000);
        double backoff_multiplier = 2.0;
        double jitter_factor = 0.1;
        std::function<bool(const std::exception&)> should_retry = [](const std::exception&) { return true; };
    };
    
    explicit RetryPolicy(const Config& config = {});
    
    template<typename Func, typename... Args>
    auto execute_with_retry(Func&& func, Args&&... args) -> decltype(func(args...));
    
    template<typename Func, typename... Args>
    auto execute_with_retry_async(Func&& func, Args&&... args) -> std::future<decltype(func(args...))>;
    
    // Статистика
    size_t get_total_attempts() const;
    size_t get_successful_attempts() const;
    size_t get_failed_attempts() const;
    
private:
    Config config_;
    std::atomic<size_t> total_attempts_{0};
    std::atomic<size_t> successful_attempts_{0};
    std::atomic<size_t> failed_attempts_{0};
    
    std::shared_ptr<Counter> retry_attempts_;
    std::shared_ptr<Counter> retry_successes_;
    std::shared_ptr<Counter> retry_failures_;
    std::shared_ptr<Histogram> retry_duration_;
    
    std::chrono::milliseconds calculate_delay(size_t attempt) const;
    void sleep_with_jitter(std::chrono::milliseconds delay) const;
};

// Bulkhead Pattern для изоляции ресурсов
class Bulkhead {
public:
    explicit Bulkhead(const std::string& name, size_t max_concurrent_calls);
    
    template<typename Func, typename... Args>
    auto execute(Func&& func, Args&&... args) -> decltype(func(args...));
    
    template<typename Func, typename... Args>
    auto execute_async(Func&& func, Args&&... args) -> std::future<decltype(func(args...))>;
    
    // Конфигурация
    void set_max_concurrent_calls(size_t max_calls);
    size_t get_max_concurrent_calls() const;
    
    // Статистика
    size_t get_current_calls() const;
    size_t get_total_calls() const;
    size_t get_rejected_calls() const;
    
private:
    std::string name_;
    std::atomic<size_t> max_concurrent_calls_;
    std::atomic<size_t> current_calls_{0};
    std::atomic<size_t> total_calls_{0};
    std::atomic<size_t> rejected_calls_{0};
    
    std::shared_ptr<Counter> calls_total_;
    std::shared_ptr<Counter> calls_rejected_;
    std::shared_ptr<Gauge> calls_current_;
    std::shared_ptr<Histogram> call_duration_;
    
    bool try_acquire();
    void release();
};

// Rate Limiter для контроля нагрузки
class RateLimiter {
public:
    explicit RateLimiter(const std::string& name, size_t max_requests_per_second);
    
    // Проверка лимита
    bool try_acquire(size_t permits = 1);
    void acquire(size_t permits = 1);  // Блокирующий вызов
    
    // Асинхронное ожидание
    std::future<void> acquire_async(size_t permits = 1);
    
    // Конфигурация
    void set_rate(size_t max_requests_per_second);
    size_t get_rate() const;
    
    // Статистика
    size_t get_acquired_permits() const;
    size_t get_rejected_permits() const;
    
private:
    std::string name_;
    std::atomic<size_t> max_requests_per_second_;
    std::atomic<size_t> acquired_permits_{0};
    std::atomic<size_t> rejected_permits_{0};
    
    mutable std::mutex bucket_mutex_;
    std::chrono::steady_clock::time_point last_refill_time_;
    double available_permits_;
    
    std::shared_ptr<Counter> permits_acquired_;
    std::shared_ptr<Counter> permits_rejected_;
    std::shared_ptr<Gauge> permits_available_;
    
    void refill_bucket();
    bool has_available_permits(size_t permits) const;
    void consume_permits(size_t permits);
};

// Composite Pattern для комбинирования resilience patterns
template<typename T>
class ResilienceDecorator {
public:
    explicit ResilienceDecorator(T&& target) : target_(std::forward<T>(target)) {}
    
    ResilienceDecorator& with_circuit_breaker(std::shared_ptr<CircuitBreaker> cb) {
        circuit_breaker_ = std::move(cb);
        return *this;
    }
    
    ResilienceDecorator& with_retry_policy(std::shared_ptr<RetryPolicy> rp) {
        retry_policy_ = std::move(rp);
        return *this;
    }
    
    ResilienceDecorator& with_bulkhead(std::shared_ptr<Bulkhead> bh) {
        bulkhead_ = std::move(bh);
        return *this;
    }
    
    ResilienceDecorator& with_rate_limiter(std::shared_ptr<RateLimiter> rl) {
        rate_limiter_ = std::move(rl);
        return *this;
    }
    
    template<typename... Args>
    auto execute(Args&&... args) -> decltype(target_(args...));
    
private:
    T target_;
    std::shared_ptr<CircuitBreaker> circuit_breaker_;
    std::shared_ptr<RetryPolicy> retry_policy_;
    std::shared_ptr<Bulkhead> bulkhead_;
    std::shared_ptr<RateLimiter> rate_limiter_;
};

// Template implementations
template<typename Func, typename... Args>
auto CircuitBreaker::execute(Func&& func, Args&&... args) -> decltype(func(args...)) {
    auto start_time = std::chrono::high_resolution_clock::now();
    requests_total_->increment();
    total_requests_.fetch_add(1);
    
    if (!should_allow_request()) {
        throw CircuitBreakerOpenException(name_);
    }
    
    try {
        auto result = func(std::forward<Args>(args)...);
        record_success();
        
        // Record execution time
        auto end_time = std::chrono::high_resolution_clock::now();
        auto duration = std::chrono::duration_cast<std::chrono::duration<double>>(end_time - start_time);
        execution_time_->observe(duration.count());
        
        return result;
    } catch (...) {
        record_failure();
        
        auto end_time = std::chrono::high_resolution_clock::now();
        auto duration = std::chrono::duration_cast<std::chrono::duration<double>>(end_time - start_time);
        execution_time_->observe(duration.count());
        
        throw;
    }
}

template<typename Func, typename... Args>
auto CircuitBreaker::execute_async(Func&& func, Args&&... args) -> std::future<decltype(func(args...))> {
    using ReturnType = decltype(func(args...));
    
    auto promise = std::make_shared<std::promise<ReturnType>>();
    auto future = promise->get_future();
    
    std::thread([this, promise, func = std::forward<Func>(func), args...]() mutable {
        try {
            if constexpr (std::is_void_v<ReturnType>) {
                execute(func, args...);
                promise->set_value();
            } else {
                auto result = execute(func, args...);
                promise->set_value(std::move(result));
            }
        } catch (...) {
            promise->set_exception(std::current_exception());
        }
    }).detach();
    
    return future;
}

} // namespace ossbs::common
