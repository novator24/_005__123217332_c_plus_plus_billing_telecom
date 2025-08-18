#pragma once

#include "common/types.hpp"
#include "common/logger.hpp"
#include "common/metrics.hpp"
#include <librdkafka/rdkafkacpp.h>
#include <memory>
#include <thread>
#include <atomic>
#include <queue>
#include <condition_variable>
#include <future>
#include <functional>
#include <unordered_map>

namespace ossbs::common {

// Kafka сообщение
struct KafkaMessage {
    std::string topic;
    std::string key;
    std::string value;
    std::unordered_map<std::string, std::string> headers;
    int32_t partition = RdKafka::Topic::PARTITION_UA;
    int64_t timestamp = 0;
    
    KafkaMessage() = default;
    KafkaMessage(const std::string& t, const std::string& v, const std::string& k = "")
        : topic(t), key(k), value(v) {}
};

// Delivery report callback
class DeliveryReportCb : public RdKafka::DeliveryReportCb {
public:
    using DeliveryCallback = std::function<void(const KafkaMessage&, RdKafka::ErrorCode)>;
    
    explicit DeliveryReportCb(DeliveryCallback callback = nullptr) 
        : callback_(std::move(callback)) {}
    
    void dr_cb(RdKafka::Message& message) override;
    void set_callback(DeliveryCallback callback) { callback_ = std::move(callback); }
    
private:
    DeliveryCallback callback_;
    std::shared_ptr<Counter> delivered_messages_;
    std::shared_ptr<Counter> failed_messages_;
};

// Event callback
class EventCb : public RdKafka::EventCb {
public:
    void event_cb(RdKafka::Event& event) override;
    
private:
    std::shared_ptr<Counter> error_events_;
    std::shared_ptr<Counter> stats_events_;
};

// Rebalance callback для consumer
class RebalanceCb : public RdKafka::RebalanceCb {
public:
    using RebalanceCallback = std::function<void(RdKafka::KafkaConsumer*, 
                                               RdKafka::ErrorCode, 
                                               std::vector<RdKafka::TopicPartition*>&)>;
    
    explicit RebalanceCb(RebalanceCallback callback = nullptr) 
        : callback_(std::move(callback)) {}
    
    void rebalance_cb(RdKafka::KafkaConsumer* consumer,
                     RdKafka::ErrorCode err,
                     std::vector<RdKafka::TopicPartition*>& partitions) override;
    
    void set_callback(RebalanceCallback callback) { callback_ = std::move(callback); }
    
private:
    RebalanceCallback callback_;
};

// Kafka Producer
class KafkaProducer {
public:
    using DeliveryCallback = std::function<void(const KafkaMessage&, RdKafka::ErrorCode)>;
    using ErrorCallback = std::function<void(const std::string&)>;
    
    explicit KafkaProducer(const KafkaConfig& config);
    ~KafkaProducer();
    
    // Инициализация
    bool initialize();
    void shutdown();
    
    // Синхронная отправка
    bool send(const KafkaMessage& message, std::chrono::milliseconds timeout = std::chrono::milliseconds(5000));
    
    // Асинхронная отправка
    std::future<bool> send_async(const KafkaMessage& message);
    void send_async(const KafkaMessage& message, DeliveryCallback callback);
    
    // Batch отправка
    bool send_batch(const std::vector<KafkaMessage>& messages);
    std::future<std::vector<bool>> send_batch_async(const std::vector<KafkaMessage>& messages);
    
    // Управление producer
    void flush(std::chrono::milliseconds timeout = std::chrono::milliseconds(10000));
    void poll(std::chrono::milliseconds timeout = std::chrono::milliseconds(100));
    
    // Callbacks
    void set_delivery_callback(DeliveryCallback callback);
    void set_error_callback(ErrorCallback callback);
    
    // Статистика
    size_t get_queue_size() const;
    size_t get_messages_sent() const;
    size_t get_messages_failed() const;
    
    // Проверка здоровья
    bool is_healthy() const;
    
private:
    KafkaConfig config_;
    std::unique_ptr<RdKafka::Producer> producer_;
    std::unique_ptr<RdKafka::Conf> conf_;
    std::unique_ptr<DeliveryReportCb> delivery_cb_;
    std::unique_ptr<EventCb> event_cb_;
    
    std::atomic<bool> initialized_{false};
    std::atomic<bool> shutdown_requested_{false};
    std::atomic<size_t> messages_sent_{0};
    std::atomic<size_t> messages_failed_{0};
    
    // Polling thread
    std::thread poll_thread_;
    std::atomic<bool> poll_running_{false};
    
    // Метрики
    std::shared_ptr<Counter> produced_messages_;
    std::shared_ptr<Counter> produce_errors_;
    std::shared_ptr<Histogram> produce_latency_;
    std::shared_ptr<Gauge> queue_size_metric_;
    
    void poll_worker();
    void update_metrics();
    bool create_topic_if_needed(const std::string& topic);
};

// Kafka Consumer
class KafkaConsumer {
public:
    using MessageCallback = std::function<void(const KafkaMessage&)>;
    using ErrorCallback = std::function<void(const std::string&)>;
    using RebalanceCallback = std::function<void(RdKafka::KafkaConsumer*, 
                                                RdKafka::ErrorCode, 
                                                std::vector<RdKafka::TopicPartition*>&)>;
    
    explicit KafkaConsumer(const KafkaConfig& config);
    ~KafkaConsumer();
    
    // Инициализация
    bool initialize();
    void shutdown();
    
    // Подписка на топики
    bool subscribe(const std::vector<std::string>& topics);
    bool unsubscribe();
    
    // Потребление сообщений
    void start_consuming();
    void stop_consuming();
    
    std::optional<KafkaMessage> poll(std::chrono::milliseconds timeout = std::chrono::milliseconds(1000));
    std::vector<KafkaMessage> poll_batch(size_t max_messages, 
                                        std::chrono::milliseconds timeout = std::chrono::milliseconds(1000));
    
    // Callbacks
    void set_message_callback(MessageCallback callback);
    void set_error_callback(ErrorCallback callback);
    void set_rebalance_callback(RebalanceCallback callback);
    
    // Commit управление
    bool commit_sync();
    void commit_async();
    bool commit_message(const KafkaMessage& message);
    
    // Позиционирование
    bool seek_to_beginning(const std::string& topic, int32_t partition);
    bool seek_to_end(const std::string& topic, int32_t partition);
    bool seek_to_offset(const std::string& topic, int32_t partition, int64_t offset);
    
    // Статистика
    size_t get_messages_consumed() const;
    size_t get_messages_failed() const;
    std::vector<std::string> get_subscribed_topics() const;
    
    // Проверка здоровья
    bool is_healthy() const;
    
private:
    KafkaConfig config_;
    std::unique_ptr<RdKafka::KafkaConsumer> consumer_;
    std::unique_ptr<RdKafka::Conf> conf_;
    std::unique_ptr<RebalanceCb> rebalance_cb_;
    std::unique_ptr<EventCb> event_cb_;
    
    std::atomic<bool> initialized_{false};
    std::atomic<bool> consuming_{false};
    std::atomic<bool> shutdown_requested_{false};
    std::atomic<size_t> messages_consumed_{0};
    std::atomic<size_t> messages_failed_{0};
    
    // Consumer thread
    std::thread consumer_thread_;
    MessageCallback message_callback_;
    ErrorCallback error_callback_;
    std::vector<std::string> subscribed_topics_;
    
    // Метрики
    std::shared_ptr<Counter> consumed_messages_;
    std::shared_ptr<Counter> consume_errors_;
    std::shared_ptr<Histogram> consume_latency_;
    std::shared_ptr<Gauge> lag_metric_;
    
    void consumer_worker();
    void handle_message(std::unique_ptr<RdKafka::Message> message);
    KafkaMessage rdkafka_to_kafka_message(const RdKafka::Message& message);
    void update_metrics();
};

// Kafka Admin Client для управления топиками
class KafkaAdmin {
public:
    explicit KafkaAdmin(const KafkaConfig& config);
    ~KafkaAdmin();
    
    // Инициализация
    bool initialize();
    void shutdown();
    
    // Управление топиками
    struct TopicConfig {
        std::string name;
        int num_partitions = 1;
        int replication_factor = 1;
        std::unordered_map<std::string, std::string> config_entries;
        
        TopicConfig(const std::string& n, int partitions = 1, int replication = 1)
            : name(n), num_partitions(partitions), replication_factor(replication) {}
    };
    
    bool create_topic(const TopicConfig& config, std::chrono::milliseconds timeout = std::chrono::milliseconds(30000));
    bool delete_topic(const std::string& topic, std::chrono::milliseconds timeout = std::chrono::milliseconds(30000));
    bool topic_exists(const std::string& topic);
    
    std::vector<std::string> list_topics();
    std::optional<TopicConfig> describe_topic(const std::string& topic);
    
    // Управление конфигурацией
    bool alter_topic_config(const std::string& topic, 
                           const std::unordered_map<std::string, std::string>& config,
                           std::chrono::milliseconds timeout = std::chrono::milliseconds(30000));
    
    // Consumer groups
    std::vector<std::string> list_consumer_groups();
    bool delete_consumer_group(const std::string& group_id);
    
private:
    KafkaConfig config_;
    std::unique_ptr<RdKafka::Producer> admin_client_;  // Using producer for admin operations
    std::unique_ptr<RdKafka::Conf> conf_;
    
    std::atomic<bool> initialized_{false};
};

// High-level Kafka Stream Processor
template<typename InputT, typename OutputT>
class KafkaStreamProcessor {
public:
    using ProcessorFunction = std::function<std::vector<OutputT>(const InputT&)>;
    using SerializerFunction = std::function<std::string(const OutputT&)>;
    using DeserializerFunction = std::function<InputT(const std::string&)>;
    
    explicit KafkaStreamProcessor(const KafkaConfig& config,
                                 const std::string& input_topic,
                                 const std::string& output_topic);
    
    // Конфигурация
    void set_processor_function(ProcessorFunction func);
    void set_serializer(SerializerFunction func);
    void set_deserializer(DeserializerFunction func);
    void set_batch_size(size_t batch_size);
    void set_batch_timeout(std::chrono::milliseconds timeout);
    
    // Управление
    bool start();
    void stop();
    bool is_running() const;
    
    // Статистика
    size_t get_processed_messages() const;
    size_t get_failed_messages() const;
    double get_processing_rate() const;
    
private:
    KafkaConfig config_;
    std::string input_topic_;
    std::string output_topic_;
    
    std::unique_ptr<KafkaConsumer> consumer_;
    std::unique_ptr<KafkaProducer> producer_;
    
    ProcessorFunction processor_func_;
    SerializerFunction serializer_func_;
    DeserializerFunction deserializer_func_;
    
    size_t batch_size_ = 100;
    std::chrono::milliseconds batch_timeout_{1000};
    
    std::atomic<bool> running_{false};
    std::thread processing_thread_;
    
    std::atomic<size_t> processed_messages_{0};
    std::atomic<size_t> failed_messages_{0};
    std::chrono::system_clock::time_point start_time_;
    
    void processing_worker();
    void process_batch(const std::vector<KafkaMessage>& messages);
};

// Фабрика для создания Kafka клиентов
class KafkaClientFactory {
public:
    explicit KafkaClientFactory(const KafkaConfig& config);
    
    std::unique_ptr<KafkaProducer> create_producer();
    std::unique_ptr<KafkaConsumer> create_consumer();
    std::unique_ptr<KafkaAdmin> create_admin();
    
    template<typename InputT, typename OutputT>
    std::unique_ptr<KafkaStreamProcessor<InputT, OutputT>> create_stream_processor(
        const std::string& input_topic,
        const std::string& output_topic);
    
private:
    KafkaConfig config_;
};

// Предопределенные топики для OSS/BSS системы
namespace topics {
    constexpr const char* RATING_REQUESTS = "rating-requests";
    constexpr const char* BILLING_EVENTS = "billing-events";
    constexpr const char* AUDIT_LOGS = "audit-logs";
    constexpr const char* DIAMETER_MESSAGES = "diameter-messages";
    constexpr const char* RADIUS_MESSAGES = "radius-messages";
    constexpr const char* ACCOUNT_EVENTS = "account-events";
    constexpr const char* USAGE_EVENTS = "usage-events";
    constexpr const char* NOTIFICATIONS = "notifications";
    constexpr const char* DEAD_LETTER = "dead-letter-queue";
}

// Утилиты для сериализации сообщений
class MessageSerializer {
public:
    static std::string serialize_usage_event(const UsageEvent& event);
    static std::string serialize_rating_result(const RatingResult& result);
    static std::string serialize_billing_result(const BillingResult& result);
    static std::string serialize_account_info(const AccountInfo& account);
    
    static UsageEvent deserialize_usage_event(const std::string& data);
    static RatingResult deserialize_rating_result(const std::string& data);
    static BillingResult deserialize_billing_result(const std::string& data);
    static AccountInfo deserialize_account_info(const std::string& data);
    
    static std::string serialize_json(const nlohmann::json& json);
    static nlohmann::json deserialize_json(const std::string& data);
};

// Template implementations
template<typename InputT, typename OutputT>
KafkaStreamProcessor<InputT, OutputT>::KafkaStreamProcessor(const KafkaConfig& config,
                                                           const std::string& input_topic,
                                                           const std::string& output_topic)
    : config_(config), input_topic_(input_topic), output_topic_(output_topic) {
    
    consumer_ = std::make_unique<KafkaConsumer>(config_);
    producer_ = std::make_unique<KafkaProducer>(config_);
}

template<typename InputT, typename OutputT>
std::unique_ptr<KafkaStreamProcessor<InputT, OutputT>> 
KafkaClientFactory::create_stream_processor(const std::string& input_topic,
                                           const std::string& output_topic) {
    return std::make_unique<KafkaStreamProcessor<InputT, OutputT>>(config_, input_topic, output_topic);
}

} // namespace ossbs::common
