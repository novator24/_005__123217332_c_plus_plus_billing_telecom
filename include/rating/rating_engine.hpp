#pragma once

#include "common/types.hpp"
#include "common/logger.hpp"
#include "common/metrics.hpp"
#include <memory>
#include <future>
#include <thread>
#include <queue>
#include <condition_variable>
#include <atomic>

namespace ossbs::rating {

// Результат проверки тарифа
struct TariffCheckResult {
    bool is_valid;
    common::TariffPlan tariff;
    std::string error_message;
};

// Кэш тарифов
class TariffCache {
public:
    explicit TariffCache(size_t max_size = 10000);
    
    bool get_tariff(const std::string& tariff_id, common::TariffPlan& tariff);
    void put_tariff(const std::string& tariff_id, const common::TariffPlan& tariff);
    void invalidate(const std::string& tariff_id);
    void clear();
    
    size_t size() const;
    double hit_ratio() const;
    
private:
    struct CacheEntry {
        common::TariffPlan tariff;
        std::chrono::system_clock::time_point timestamp;
        std::atomic<size_t> access_count{0};
    };
    
    mutable std::shared_mutex mutex_;
    std::unordered_map<std::string, CacheEntry> cache_;
    size_t max_size_;
    std::atomic<size_t> hits_{0};
    std::atomic<size_t> misses_{0};
    
    void evict_lru();
};

// База данных тарифов
class TariffRepository {
public:
    virtual ~TariffRepository() = default;
    
    virtual std::future<TariffCheckResult> get_tariff_async(const std::string& tariff_id) = 0;
    virtual std::future<std::vector<common::TariffPlan>> get_active_tariffs_async() = 0;
    virtual std::future<bool> update_tariff_async(const common::TariffPlan& tariff) = 0;
};

// Правила тарификации
class RatingRules {
public:
    virtual ~RatingRules() = default;
    
    virtual common::RatingResult calculate_charge(
        const common::UsageEvent& event,
        const common::TariffPlan& tariff) = 0;
        
    virtual bool is_free_destination(const std::string& destination) = 0;
    virtual bool is_peak_time(const std::chrono::system_clock::time_point& timestamp) = 0;
    virtual double get_time_multiplier(const std::chrono::system_clock::time_point& timestamp) = 0;
};

// Стандартные правила тарификации
class StandardRatingRules : public RatingRules {
public:
    explicit StandardRatingRules();
    
    common::RatingResult calculate_charge(
        const common::UsageEvent& event,
        const common::TariffPlan& tariff) override;
        
    bool is_free_destination(const std::string& destination) override;
    bool is_peak_time(const std::chrono::system_clock::time_point& timestamp) override;
    double get_time_multiplier(const std::chrono::system_clock::time_point& timestamp) override;
    
private:
    std::vector<std::string> free_prefixes_;
    int peak_start_hour_ = 9;
    int peak_end_hour_ = 18;
    double peak_multiplier_ = 1.5;
    double off_peak_multiplier_ = 0.8;
};

// Основной движок тарификации
class RatingEngine {
public:
    explicit RatingEngine(
        std::shared_ptr<TariffRepository> tariff_repo,
        std::shared_ptr<RatingRules> rating_rules,
        size_t cache_size = 10000,
        size_t worker_threads = std::thread::hardware_concurrency());
    
    ~RatingEngine();
    
    // Синхронный рейтинг
    common::RatingResult rate_usage(const common::UsageEvent& event);
    
    // Асинхронный рейтинг
    std::future<common::RatingResult> rate_usage_async(const common::UsageEvent& event);
    
    // Batch рейтинг для множественных событий
    std::vector<common::RatingResult> rate_batch(const std::vector<common::UsageEvent>& events);
    std::future<std::vector<common::RatingResult>> rate_batch_async(const std::vector<common::UsageEvent>& events);
    
    // Управление кэшем
    void invalidate_tariff_cache(const std::string& tariff_id);
    void clear_cache();
    
    // Статистика
    size_t get_cache_size() const;
    double get_cache_hit_ratio() const;
    size_t get_pending_requests() const;
    
    // Управление состоянием
    void start();
    void stop();
    bool is_running() const;
    
private:
    struct RatingRequest {
        common::UsageEvent event;
        std::promise<common::RatingResult> promise;
        std::chrono::system_clock::time_point submitted_at;
        
        explicit RatingRequest(const common::UsageEvent& e) 
            : event(e), submitted_at(std::chrono::system_clock::now()) {}
    };
    
    std::shared_ptr<TariffRepository> tariff_repo_;
    std::shared_ptr<RatingRules> rating_rules_;
    std::unique_ptr<TariffCache> cache_;
    
    // Thread pool для обработки запросов
    std::vector<std::thread> workers_;
    std::queue<std::unique_ptr<RatingRequest>> request_queue_;
    std::mutex queue_mutex_;
    std::condition_variable queue_cv_;
    std::atomic<bool> stop_requested_{false};
    std::atomic<bool> running_{false};
    
    // Метрики
    std::shared_ptr<common::Counter> processed_requests_;
    std::shared_ptr<common::Counter> failed_requests_;
    std::shared_ptr<common::Histogram> processing_time_;
    std::shared_ptr<common::Gauge> queue_size_;
    
    void worker_thread();
    common::RatingResult process_rating_request(const common::UsageEvent& event);
    void update_metrics(const common::RatingResult& result, 
                       const std::chrono::high_resolution_clock::time_point& start_time);
};

// Фабрика для создания RatingEngine
class RatingEngineFactory {
public:
    static std::unique_ptr<RatingEngine> create_default();
    static std::unique_ptr<RatingEngine> create_with_config(const common::DatabaseConfig& db_config,
                                                           size_t cache_size,
                                                           size_t worker_threads);
};

// Real-time рейтинг с поддержкой context
class RealTimeRatingEngine {
public:
    explicit RealTimeRatingEngine(std::shared_ptr<RatingEngine> engine);
    
    // Начало сессии
    std::string start_session(const common::AccountId& account_id,
                            common::ServiceType service_type,
                            const std::string& destination);
    
    // Промежуточный рейтинг во время сессии
    common::RatingResult rate_intermediate(const std::string& session_id,
                                         const common::Duration& duration,
                                         uint64_t volume_bytes = 0);
    
    // Финальный рейтинг в конце сессии
    common::RatingResult rate_final(const std::string& session_id,
                                  const common::Duration& duration,
                                  uint64_t volume_bytes = 0);
    
    // Отмена сессии
    void cancel_session(const std::string& session_id);
    
    // Получение информации о сессии
    bool get_session_info(const std::string& session_id, common::UsageEvent& event);
    
    // Активные сессии
    size_t active_sessions_count() const;
    std::vector<std::string> get_active_sessions() const;
    
private:
    std::shared_ptr<RatingEngine> engine_;
    
    mutable std::shared_mutex sessions_mutex_;
    std::unordered_map<std::string, common::UsageEvent> active_sessions_;
    
    std::shared_ptr<common::Gauge> active_sessions_gauge_;
    std::shared_ptr<common::Counter> sessions_started_;
    std::shared_ptr<common::Counter> sessions_completed_;
    std::shared_ptr<common::Counter> sessions_cancelled_;
};

} // namespace ossbs::rating
