#pragma once

#include <atomic>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>
#include <chrono>
#include <mutex>

namespace ossbs::common {

// Базовая метрика
class Metric {
public:
    virtual ~Metric() = default;
    virtual std::string to_prometheus() const = 0;
    virtual void reset() = 0;
};

// Счетчик
class Counter : public Metric {
public:
    explicit Counter(const std::string& name, const std::string& help = "");
    
    void increment(double value = 1.0);
    double value() const;
    std::string to_prometheus() const override;
    void reset() override;
    
private:
    std::string name_;
    std::string help_;
    std::atomic<double> value_{0.0};
};

// Гистограмма для измерения времени
class Histogram : public Metric {
public:
    explicit Histogram(const std::string& name, const std::string& help = "",
                      std::vector<double> buckets = {0.005, 0.01, 0.025, 0.05, 0.1, 0.25, 0.5, 1.0, 2.5, 5.0, 10.0});
    
    void observe(double value);
    std::string to_prometheus() const override;
    void reset() override;
    
private:
    std::string name_;
    std::string help_;
    std::vector<double> buckets_;
    std::vector<std::atomic<uint64_t>> bucket_counts_;
    std::atomic<uint64_t> count_{0};
    std::atomic<double> sum_{0.0};
    mutable std::mutex mutex_;
};

// Gauge для текущих значений
class Gauge : public Metric {
public:
    explicit Gauge(const std::string& name, const std::string& help = "");
    
    void set(double value);
    void increment(double value = 1.0);
    void decrement(double value = 1.0);
    double value() const;
    std::string to_prometheus() const override;
    void reset() override;
    
private:
    std::string name_;
    std::string help_;
    std::atomic<double> value_{0.0};
};

// Сборщик метрик
class MetricsCollector {
public:
    static MetricsCollector& instance();
    
    std::shared_ptr<Counter> create_counter(const std::string& name, const std::string& help = "");
    std::shared_ptr<Histogram> create_histogram(const std::string& name, const std::string& help = "",
                                               std::vector<double> buckets = {});
    std::shared_ptr<Gauge> create_gauge(const std::string& name, const std::string& help = "");
    
    std::string collect_all() const;
    void reset_all();
    
private:
    MetricsCollector() = default;
    
    mutable std::mutex mutex_;
    std::vector<std::shared_ptr<Metric>> metrics_;
};

// RAII класс для измерения времени выполнения
class TimerGuard {
public:
    explicit TimerGuard(std::shared_ptr<Histogram> histogram);
    ~TimerGuard();
    
private:
    std::shared_ptr<Histogram> histogram_;
    std::chrono::high_resolution_clock::time_point start_time_;
};

// Предопределенные метрики для OSS/BSS системы
namespace metrics {

// Общие метрики
extern std::shared_ptr<Counter> requests_total;
extern std::shared_ptr<Counter> requests_failed;
extern std::shared_ptr<Histogram> request_duration;
extern std::shared_ptr<Gauge> active_connections;
extern std::shared_ptr<Gauge> memory_usage;

// Метрики Rating Engine
extern std::shared_ptr<Counter> rating_requests_total;
extern std::shared_ptr<Counter> rating_requests_failed;
extern std::shared_ptr<Histogram> rating_duration;
extern std::shared_ptr<Counter> rating_cache_hits;
extern std::shared_ptr<Counter> rating_cache_misses;

// Метрики Billing
extern std::shared_ptr<Counter> billing_transactions_total;
extern std::shared_ptr<Counter> billing_transactions_failed;
extern std::shared_ptr<Histogram> billing_duration;
extern std::shared_ptr<Gauge> account_balance_total;

// Метрики протоколов
extern std::shared_ptr<Counter> radius_requests_total;
extern std::shared_ptr<Counter> radius_requests_failed;
extern std::shared_ptr<Counter> diameter_requests_total;
extern std::shared_ptr<Counter> diameter_requests_failed;

// Метрики Kafka
extern std::shared_ptr<Counter> kafka_messages_sent;
extern std::shared_ptr<Counter> kafka_messages_received;
extern std::shared_ptr<Counter> kafka_messages_failed;

// Метрики базы данных
extern std::shared_ptr<Counter> db_queries_total;
extern std::shared_ptr<Counter> db_queries_failed;
extern std::shared_ptr<Histogram> db_query_duration;
extern std::shared_ptr<Gauge> db_connections_active;

void initialize_metrics();

} // namespace metrics

// Макрос для измерения времени
#define MEASURE_HISTOGRAM(histogram) ossbs::common::TimerGuard timer_guard(histogram)

} // namespace ossbs::common
