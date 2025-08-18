#include "kafka_consumer.hpp"
#include "../logging/logger.hpp"
#include <iostream>
#include <sstream>
#include <nlohmann/json.hpp>

namespace oss_bss::infrastructure::messaging {

void KafkaConsumer::EventCallback::event_cb(RdKafka::Event &event) {
    switch (event.type()) {
        case RdKafka::Event::EVENT_ERROR:
            LOG_ERROR("Kafka consumer error: " + std::string(RdKafka::err2str(event.err())) + 
                     " - " + event.str());
            break;
        case RdKafka::Event::EVENT_STATS:
            LOG_DEBUG("Kafka consumer stats: " + event.str());
            break;
        case RdKafka::Event::EVENT_LOG:
            LOG_INFO("Kafka consumer log: " + event.str());
            break;
        default:
            LOG_DEBUG("Kafka consumer event: " + event.str());
            break;
    }
}

void KafkaConsumer::RebalanceCallback::rebalance_cb(RdKafka::KafkaConsumer *consumer,
                                                   RdKafka::ErrorCode err,
                                                   std::vector<RdKafka::TopicPartition*> &partitions) {
    LOG_INFO("Kafka consumer rebalance event: " + std::string(RdKafka::err2str(err)));
    
    if (err == RdKafka::ERR__ASSIGN_PARTITIONS) {
        consumer->assign(partitions);
        LOG_INFO("Assigned " + std::to_string(partitions.size()) + " partitions");
    } else if (err == RdKafka::ERR__REVOKE_PARTITIONS) {
        consumer->unassign();
        LOG_INFO("Revoked partitions");
    } else {
        LOG_ERROR("Rebalance error: " + std::string(RdKafka::err2str(err)));
        consumer->unassign();
    }
}

KafkaConsumer::KafkaConsumer(const std::string& brokers, 
                            const std::string& group_id,
                            const std::vector<std::string>& topics)
    : topics_(topics)
    , brokers_(brokers)
    , group_id_(group_id)
    , event_callback_(std::make_unique<EventCallback>())
    , rebalance_callback_(std::make_unique<RebalanceCallback>()) {
}

KafkaConsumer::~KafkaConsumer() {
    stop();
    cleanup();
}

bool KafkaConsumer::initialize() {
    if (!setup_configuration()) {
        return false;
    }

    std::string errstr;
    consumer_.reset(RdKafka::KafkaConsumer::create(conf_.get(), errstr));
    
    if (!consumer_) {
        LOG_ERROR("Failed to create Kafka consumer: " + errstr);
        return false;
    }

    // Subscribe to topics
    RdKafka::ErrorCode err = consumer_->subscribe(topics_);
    if (err != RdKafka::ERR_NO_ERROR) {
        LOG_ERROR("Failed to subscribe to topics: " + std::string(RdKafka::err2str(err)));
        return false;
    }

    LOG_INFO("Kafka consumer initialized successfully");
    return true;
}

void KafkaConsumer::start(MessageHandler handler) {
    if (running_) {
        LOG_WARN("Kafka consumer is already running");
        return;
    }

    if (!initialize()) {
        throw std::runtime_error("Failed to initialize Kafka consumer");
    }

    message_handler_ = handler;
    running_ = true;
    
    consumer_thread_ = std::thread(&KafkaConsumer::consume_loop, this);
    LOG_INFO("Kafka consumer started");
}

void KafkaConsumer::stop() {
    if (!running_) {
        return;
    }

    running_ = false;
    
    if (consumer_thread_.joinable()) {
        consumer_thread_.join();
    }

    if (consumer_) {
        consumer_->close();
    }

    LOG_INFO("Kafka consumer stopped");
}

bool KafkaConsumer::setup_configuration() {
    std::string errstr;
    
    conf_.reset(RdKafka::Conf::create(RdKafka::Conf::CONF_GLOBAL));
    if (!conf_) {
        LOG_ERROR("Failed to create Kafka configuration");
        return false;
    }

    // Basic configuration
    if (conf_->set("bootstrap.servers", brokers_, errstr) != RdKafka::Conf::CONF_OK) {
        LOG_ERROR("Failed to set bootstrap.servers: " + errstr);
        return false;
    }

    if (conf_->set("group.id", group_id_, errstr) != RdKafka::Conf::CONF_OK) {
        LOG_ERROR("Failed to set group.id: " + errstr);
        return false;
    }

    // Set callbacks
    if (conf_->set("event_cb", event_callback_.get(), errstr) != RdKafka::Conf::CONF_OK) {
        LOG_ERROR("Failed to set event callback: " + errstr);
        return false;
    }

    if (conf_->set("rebalance_cb", rebalance_callback_.get(), errstr) != RdKafka::Conf::CONF_OK) {
        LOG_ERROR("Failed to set rebalance callback: " + errstr);
        return false;
    }

    // Performance and reliability settings
    conf_->set("auto.offset.reset", "earliest", errstr);
    conf_->set("enable.auto.commit", "true", errstr);
    conf_->set("auto.commit.interval.ms", "1000", errstr);
    conf_->set("session.timeout.ms", "30000", errstr);
    conf_->set("heartbeat.interval.ms", "10000", errstr);
    conf_->set("max.poll.interval.ms", "300000", errstr);
    conf_->set("fetch.min.bytes", "1", errstr);
    conf_->set("fetch.max.wait.ms", "500", errstr);

    return true;
}

void KafkaConsumer::consume_loop() {
    const int timeout_ms = 1000;
    
    while (running_) {
        std::unique_ptr<RdKafka::Message> message(consumer_->consume(timeout_ms));
        
        if (message) {
            handle_message(message.get());
        }
    }
}

void KafkaConsumer::handle_message(RdKafka::Message* message) {
    switch (message->err()) {
        case RdKafka::ERR_NO_ERROR:
            if (message_handler_) {
                std::string topic = message->topic_name();
                std::string payload(static_cast<const char*>(message->payload()), 
                                  message->len());
                
                try {
                    message_handler_(topic, payload);
                } catch (const std::exception& e) {
                    LOG_ERROR("Error handling message: " + std::string(e.what()));
                }
            }
            break;

        case RdKafka::ERR__TIMED_OUT:
            // Timeout is expected, continue
            break;

        case RdKafka::ERR__PARTITION_EOF:
            LOG_DEBUG("Reached end of partition for topic: " + message->topic_name());
            break;

        default:
            LOG_ERROR("Kafka consume error: " + std::string(message->errstr()));
            break;
    }
}

void KafkaConsumer::cleanup() {
    consumer_.reset();
    conf_.reset();
    tconf_.reset();
}

// KafkaProducer implementation

void KafkaProducer::DeliveryReportCallback::dr_cb(RdKafka::Message &message) {
    if (message.err() != RdKafka::ERR_NO_ERROR) {
        LOG_ERROR("Message delivery failed: " + std::string(message.errstr()));
    } else {
        LOG_DEBUG("Message delivered to topic " + message.topic_name() + 
                 " partition " + std::to_string(message.partition()) +
                 " offset " + std::to_string(message.offset()));
    }
}

KafkaProducer::KafkaProducer(const std::string& brokers)
    : brokers_(brokers)
    , delivery_callback_(std::make_unique<DeliveryReportCallback>()) {
}

KafkaProducer::~KafkaProducer() {
    cleanup();
}

bool KafkaProducer::initialize() {
    if (!setup_configuration()) {
        return false;
    }

    std::string errstr;
    producer_.reset(RdKafka::Producer::create(conf_.get(), errstr));
    
    if (!producer_) {
        LOG_ERROR("Failed to create Kafka producer: " + errstr);
        return false;
    }

    LOG_INFO("Kafka producer initialized successfully");
    return true;
}

bool KafkaProducer::setup_configuration() {
    std::string errstr;
    
    conf_.reset(RdKafka::Conf::create(RdKafka::Conf::CONF_GLOBAL));
    if (!conf_) {
        LOG_ERROR("Failed to create Kafka producer configuration");
        return false;
    }

    // Basic configuration
    if (conf_->set("bootstrap.servers", brokers_, errstr) != RdKafka::Conf::CONF_OK) {
        LOG_ERROR("Failed to set bootstrap.servers: " + errstr);
        return false;
    }

    // Set delivery report callback
    if (conf_->set("dr_cb", delivery_callback_.get(), errstr) != RdKafka::Conf::CONF_OK) {
        LOG_ERROR("Failed to set delivery callback: " + errstr);
        return false;
    }

    // Performance settings
    conf_->set("batch.size", "65536", errstr);
    conf_->set("linger.ms", "10", errstr);
    conf_->set("compression.type", "snappy", errstr);
    conf_->set("acks", "1", errstr);
    conf_->set("retries", "3", errstr);
    conf_->set("retry.backoff.ms", "100", errstr);

    return true;
}

bool KafkaProducer::send_message(const std::string& topic, 
                                const std::string& message,
                                const std::string& key) {
    if (!producer_) {
        LOG_ERROR("Producer not initialized");
        return false;
    }

    RdKafka::ErrorCode err = producer_->produce(
        topic,
        RdKafka::Topic::PARTITION_UA,
        RdKafka::Producer::RK_MSG_COPY,
        const_cast<char*>(message.c_str()),
        message.size(),
        key.empty() ? nullptr : &key,
        nullptr
    );

    if (err != RdKafka::ERR_NO_ERROR) {
        LOG_ERROR("Failed to produce message: " + std::string(RdKafka::err2str(err)));
        return false;
    }

    producer_->poll(0); // Serve delivery reports
    return true;
}

void KafkaProducer::flush(int timeout_ms) {
    if (producer_) {
        producer_->flush(timeout_ms);
    }
}

void KafkaProducer::cleanup() {
    if (producer_) {
        producer_->flush(10000); // Wait up to 10 seconds for pending messages
        producer_.reset();
    }
    conf_.reset();
}

// MessageSerializer implementation

std::string MessageSerializer::serialize_json(const std::map<std::string, std::string>& data) {
    nlohmann::json json_obj;
    for (const auto& [key, value] : data) {
        json_obj[key] = value;
    }
    return json_obj.dump();
}

std::map<std::string, std::string> MessageSerializer::deserialize_json(const std::string& json) {
    std::map<std::string, std::string> result;
    
    try {
        auto json_obj = nlohmann::json::parse(json);
        for (auto it = json_obj.begin(); it != json_obj.end(); ++it) {
            if (it.value().is_string()) {
                result[it.key()] = it.value().get<std::string>();
            } else {
                result[it.key()] = it.value().dump();
            }
        }
    } catch (const std::exception& e) {
        LOG_ERROR("Failed to deserialize JSON: " + std::string(e.what()));
    }
    
    return result;
}

} // namespace oss_bss::infrastructure::messaging
