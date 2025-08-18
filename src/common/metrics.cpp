#include "common/metrics.hpp"
#include <sstream>
#include <algorithm>
#include <iomanip>

namespace ossbs::common {

// Counter implementation
Counter::Counter(const std::string& name, const std::string& help)
    : name_(name), help_(help) {
}

void Counter::increment(double value) {
    value_.fetch_add(value, std::memory_order_relaxed);
}

double Counter::value() const {
    return value_.load(std::memory_order_relaxed);
}

std::string Counter::to_prometheus() const {
    std::ostringstream oss;
    if (!help_.empty()) {
        oss << "# HELP " << name_ << " " << help_ << "\n";
    }
    oss << "# TYPE " << name_ << " counter\n";
    oss << name_ << " " << std::fixed << std::setprecision(6) << value() << "\n";
    return oss.str();
}

void Counter::reset() {
    value_.store(0.0, std::memory_order_relaxed);
}

// Histogram implementation
Histogram::Histogram(const std::string& name, const std::string& help, std::vector<double> buckets)
    : name_(name), help_(help), buckets_(std::move(buckets)) {
    
    if (buckets_.empty()) {
        buckets_ = {0.005, 0.01, 0.025, 0.05, 0.1, 0.25, 0.5, 1.0, 2.5, 5.0, 10.0};
    }
    
    std::sort(buckets_.begin(), buckets_.end());
    bucket_counts_.resize(buckets_.size() + 1); // +1 for +Inf bucket
}

void Histogram::observe(double value) {
    std::lock_guard<std::mutex> lock(mutex_);
    
    count_.fetch_add(1, std::memory_order_relaxed);
    sum_.fetch_add(value, std::memory_order_relaxed);
    
    for (size_t i = 0; i < buckets_.size(); ++i) {
        if (value <= buckets_[i]) {
            bucket_counts_[i].fetch_add(1, std::memory_order_relaxed);
        }
    }
    bucket_counts_.back().fetch_add(1, std::memory_order_relaxed); // +Inf bucket
}

std::string Histogram::to_prometheus() const {
    std::ostringstream oss;
    
    if (!help_.empty()) {
        oss << "# HELP " << name_ << " " << help_ << "\n";
    }
    oss << "# TYPE " << name_ << " histogram\n";
    
    uint64_t cumulative = 0;
    for (size_t i = 0; i < buckets_.size(); ++i) {
        cumulative += bucket_counts_[i].load(std::memory_order_relaxed);
        oss << name_ << "_bucket{le=\"" << buckets_[i] << "\"} " << cumulative << "\n";
    }
    
    cumulative += bucket_counts_.back().load(std::memory_order_relaxed);
    oss << name_ << "_bucket{le=\"+Inf\"} " << cumulative << "\n";
    oss << name_ << "_count " << count_.load(std::memory_order_relaxed) << "\n";
    oss << name_ << "_sum " << std::fixed << std::setprecision(6) 
        << sum_.load(std::memory_order_relaxed) << "\n";
    
    return oss.str();
}

void Histogram::reset() {
    std::lock_guard<std::mutex> lock(mutex_);
    count_.store(0, std::memory_order_relaxed);
    sum_.store(0.0, std::memory_order_relaxed);
    for (auto& bucket : bucket_counts_) {
        bucket.store(0, std::memory_order_relaxed);
    }
}

// Gauge implementation
Gauge::Gauge(const std::string& name, const std::string& help)
    : name_(name), help_(help) {
}

void Gauge::set(double value) {
    value_.store(value, std::memory_order_relaxed);
}

void Gauge::increment(double value) {
    double current = value_.load(std::memory_order_relaxed);
    while (!value_.compare_exchange_weak(current, current + value, std::memory_order_relaxed)) {
        // Retry until successful
    }
}

void Gauge::decrement(double value) {
    increment(-value);
}

double Gauge::value() const {
    return value_.load(std::memory_order_relaxed);
}

std::string Gauge::to_prometheus() const {
    std::ostringstream oss;
    if (!help_.empty()) {
        oss << "# HELP " << name_ << " " << help_ << "\n";
    }
    oss << "# TYPE " << name_ << " gauge\n";
    oss << name_ << " " << std::fixed << std::setprecision(6) << value() << "\n";
    return oss.str();
}

void Gauge::reset() {
    value_.store(0.0, std::memory_order_relaxed);
}

// MetricsCollector implementation
MetricsCollector& MetricsCollector::instance() {
    static MetricsCollector instance;
    return instance;
}

std::shared_ptr<Counter> MetricsCollector::create_counter(const std::string& name, const std::string& help) {
    std::lock_guard<std::mutex> lock(mutex_);
    auto counter = std::make_shared<Counter>(name, help);
    metrics_.push_back(counter);
    return counter;
}

std::shared_ptr<Histogram> MetricsCollector::create_histogram(const std::string& name, const std::string& help,
                                                             std::vector<double> buckets) {
    std::lock_guard<std::mutex> lock(mutex_);
    auto histogram = std::make_shared<Histogram>(name, help, std::move(buckets));
    metrics_.push_back(histogram);
    return histogram;
}

std::shared_ptr<Gauge> MetricsCollector::create_gauge(const std::string& name, const std::string& help) {
    std::lock_guard<std::mutex> lock(mutex_);
    auto gauge = std::make_shared<Gauge>(name, help);
    metrics_.push_back(gauge);
    return gauge;
}

std::string MetricsCollector::collect_all() const {
    std::lock_guard<std::mutex> lock(mutex_);
    std::ostringstream oss;
    
    for (const auto& metric : metrics_) {
        oss << metric->to_prometheus() << "\n";
    }
    
    return oss.str();
}

void MetricsCollector::reset_all() {
    std::lock_guard<std::mutex> lock(mutex_);
    for (auto& metric : metrics_) {
        metric->reset();
    }
}

// TimerGuard implementation
TimerGuard::TimerGuard(std::shared_ptr<Histogram> histogram)
    : histogram_(std::move(histogram))
    , start_time_(std::chrono::high_resolution_clock::now()) {
}

TimerGuard::~TimerGuard() {
    auto end_time = std::chrono::high_resolution_clock::now();
    auto duration = std::chrono::duration_cast<std::chrono::duration<double>>(end_time - start_time_);
    histogram_->observe(duration.count());
}

// Predefined metrics
namespace metrics {

std::shared_ptr<Counter> requests_total;
std::shared_ptr<Counter> requests_failed;
std::shared_ptr<Histogram> request_duration;
std::shared_ptr<Gauge> active_connections;
std::shared_ptr<Gauge> memory_usage;

std::shared_ptr<Counter> rating_requests_total;
std::shared_ptr<Counter> rating_requests_failed;
std::shared_ptr<Histogram> rating_duration;
std::shared_ptr<Counter> rating_cache_hits;
std::shared_ptr<Counter> rating_cache_misses;

std::shared_ptr<Counter> billing_transactions_total;
std::shared_ptr<Counter> billing_transactions_failed;
std::shared_ptr<Histogram> billing_duration;
std::shared_ptr<Gauge> account_balance_total;

std::shared_ptr<Counter> radius_requests_total;
std::shared_ptr<Counter> radius_requests_failed;
std::shared_ptr<Counter> diameter_requests_total;
std::shared_ptr<Counter> diameter_requests_failed;

std::shared_ptr<Counter> kafka_messages_sent;
std::shared_ptr<Counter> kafka_messages_received;
std::shared_ptr<Counter> kafka_messages_failed;

std::shared_ptr<Counter> db_queries_total;
std::shared_ptr<Counter> db_queries_failed;
std::shared_ptr<Histogram> db_query_duration;
std::shared_ptr<Gauge> db_connections_active;

void initialize_metrics() {
    auto& collector = MetricsCollector::instance();
    
    // General metrics
    requests_total = collector.create_counter("http_requests_total", "Total HTTP requests");
    requests_failed = collector.create_counter("http_requests_failed_total", "Failed HTTP requests");
    request_duration = collector.create_histogram("http_request_duration_seconds", "HTTP request duration");
    active_connections = collector.create_gauge("http_active_connections", "Active HTTP connections");
    memory_usage = collector.create_gauge("memory_usage_bytes", "Memory usage in bytes");
    
    // Rating metrics
    rating_requests_total = collector.create_counter("rating_requests_total", "Total rating requests");
    rating_requests_failed = collector.create_counter("rating_requests_failed_total", "Failed rating requests");
    rating_duration = collector.create_histogram("rating_duration_seconds", "Rating request duration");
    rating_cache_hits = collector.create_counter("rating_cache_hits_total", "Rating cache hits");
    rating_cache_misses = collector.create_counter("rating_cache_misses_total", "Rating cache misses");
    
    // Billing metrics
    billing_transactions_total = collector.create_counter("billing_transactions_total", "Total billing transactions");
    billing_transactions_failed = collector.create_counter("billing_transactions_failed_total", "Failed billing transactions");
    billing_duration = collector.create_histogram("billing_duration_seconds", "Billing transaction duration");
    account_balance_total = collector.create_gauge("account_balance_total", "Total account balance");
    
    // Protocol metrics
    radius_requests_total = collector.create_counter("radius_requests_total", "Total RADIUS requests");
    radius_requests_failed = collector.create_counter("radius_requests_failed_total", "Failed RADIUS requests");
    diameter_requests_total = collector.create_counter("diameter_requests_total", "Total Diameter requests");
    diameter_requests_failed = collector.create_counter("diameter_requests_failed_total", "Failed Diameter requests");
    
    // Kafka metrics
    kafka_messages_sent = collector.create_counter("kafka_messages_sent_total", "Total Kafka messages sent");
    kafka_messages_received = collector.create_counter("kafka_messages_received_total", "Total Kafka messages received");
    kafka_messages_failed = collector.create_counter("kafka_messages_failed_total", "Failed Kafka messages");
    
    // Database metrics
    db_queries_total = collector.create_counter("db_queries_total", "Total database queries");
    db_queries_failed = collector.create_counter("db_queries_failed_total", "Failed database queries");
    db_query_duration = collector.create_histogram("db_query_duration_seconds", "Database query duration");
    db_connections_active = collector.create_gauge("db_connections_active", "Active database connections");
}

} // namespace metrics

} // namespace ossbs::common
