#pragma once

#include <string>
#include <vector>
#include <functional>
#include <memory>
#include <thread>
#include <atomic>
#include <rdkafka++.h>

namespace oss_bss::infrastructure::messaging {

using MessageHandler = std::function<void(const std::string& topic, const std::string& message)>;

class KafkaConsumer {
private:
    std::unique_ptr<RdKafka::Consumer> consumer_;
    std::unique_ptr<RdKafka::Conf> conf_;
    std::unique_ptr<RdKafka::Conf> tconf_;
    std::vector<std::string> topics_;
    std::string brokers_;
    std::string group_id_;
    std::atomic<bool> running_{false};
    std::thread consumer_thread_;
    MessageHandler message_handler_;

    // Error handling
    class EventCallback : public RdKafka::EventCb {
    public:
        void event_cb(RdKafka::Event &event) override;
    };

    class RebalanceCallback : public RdKafka::RebalanceCb {
    public:
        void rebalance_cb(RdKafka::KafkaConsumer *consumer,
                         RdKafka::ErrorCode err,
                         std::vector<RdKafka::TopicPartition*> &partitions) override;
    };

    std::unique_ptr<EventCallback> event_callback_;
    std::unique_ptr<RebalanceCallback> rebalance_callback_;

public:
    KafkaConsumer(const std::string& brokers, 
                  const std::string& group_id,
                  const std::vector<std::string>& topics);
    
    ~KafkaConsumer();

    // Configuration
    void set_auto_offset_reset(const std::string& mode); // "earliest" or "latest"
    void set_enable_auto_commit(bool enable);
    void set_session_timeout_ms(int timeout);
    void set_heartbeat_interval_ms(int interval);
    void set_max_poll_interval_ms(int interval);
    void set_fetch_min_bytes(int bytes);
    void set_fetch_max_wait_ms(int wait);

    // Consumer lifecycle
    bool initialize();
    void start(MessageHandler handler);
    void stop();
    bool is_running() const { return running_; }

    // Manual commit support
    void commit_sync();
    void commit_async();
    
    // Topic management
    void subscribe_to_topic(const std::string& topic);
    void unsubscribe_from_topic(const std::string& topic);
    std::vector<std::string> get_subscribed_topics() const { return topics_; }

    // Monitoring
    std::map<std::string, std::string> get_consumer_metadata() const;
    std::vector<RdKafka::TopicPartition*> get_assignment() const;

private:
    void consume_loop();
    void handle_message(RdKafka::Message* message);
    void handle_consumer_error(RdKafka::ErrorCode error, const std::string& reason);
    bool setup_configuration();
    void cleanup();
};

class KafkaProducer {
private:
    std::unique_ptr<RdKafka::Producer> producer_;
    std::unique_ptr<RdKafka::Conf> conf_;
    std::string brokers_;

    class DeliveryReportCallback : public RdKafka::DeliveryReportCb {
    public:
        void dr_cb(RdKafka::Message &message) override;
    };

    std::unique_ptr<DeliveryReportCallback> delivery_callback_;

public:
    explicit KafkaProducer(const std::string& brokers);
    ~KafkaProducer();

    // Configuration
    void set_batch_size(int size);
    void set_linger_ms(int linger);
    void set_compression_type(const std::string& type); // "none", "gzip", "snappy", "lz4", "zstd"
    void set_acks(const std::string& acks); // "0", "1", "all"
    void set_retries(int retries);
    void set_retry_backoff_ms(int backoff);

    // Producer lifecycle
    bool initialize();
    void cleanup();

    // Message sending
    bool send_message(const std::string& topic, 
                     const std::string& message,
                     const std::string& key = "");
    
    bool send_message_with_headers(const std::string& topic,
                                  const std::string& message,
                                  const std::string& key,
                                  const std::map<std::string, std::string>& headers);

    // Synchronous operations
    void flush(int timeout_ms = 10000);
    void poll(int timeout_ms = 0);

    // Monitoring
    std::map<std::string, std::string> get_producer_metadata() const;

private:
    bool setup_configuration();
    void handle_producer_error(RdKafka::ErrorCode error, const std::string& reason);
};

// High-level message abstraction
struct KafkaMessage {
    std::string topic;
    std::string key;
    std::string payload;
    std::map<std::string, std::string> headers;
    std::chrono::system_clock::time_point timestamp;
    int64_t offset;
    int32_t partition;
};

// Message serialization utilities
class MessageSerializer {
public:
    static std::string serialize_json(const std::map<std::string, std::string>& data);
    static std::map<std::string, std::string> deserialize_json(const std::string& json);
    
    template<typename T>
    static std::string serialize_protobuf(const T& message);
    
    template<typename T>
    static T deserialize_protobuf(const std::string& data);
};

} // namespace oss_bss::infrastructure::messaging
