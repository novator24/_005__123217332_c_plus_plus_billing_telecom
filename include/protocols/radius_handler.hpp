#pragma once

#include "common/types.hpp"
#include "common/logger.hpp"
#include "common/metrics.hpp"
#include <boost/asio.hpp>
#include <boost/array.hpp>
#include <boost/crc.hpp>
#include <memory>
#include <array>
#include <unordered_map>
#include <future>

namespace ossbs::protocols {

// RADIUS коды сообщений
enum class RadiusCode : uint8_t {
    ACCESS_REQUEST = 1,
    ACCESS_ACCEPT = 2,
    ACCESS_REJECT = 3,
    ACCOUNTING_REQUEST = 4,
    ACCOUNTING_RESPONSE = 5,
    ACCOUNTING_STATUS = 6,
    PASSWORD_REQUEST = 7,
    PASSWORD_ACK = 8,
    PASSWORD_REJECT = 9,
    ACCOUNTING_MESSAGE = 10,
    ACCESS_CHALLENGE = 11,
    STATUS_SERVER = 12,
    STATUS_CLIENT = 13,
    DISCONNECT_REQUEST = 40,
    DISCONNECT_ACK = 41,
    DISCONNECT_NAK = 42,
    COA_REQUEST = 43,
    COA_ACK = 44,
    COA_NAK = 45
};

// RADIUS атрибуты
enum class RadiusAttribute : uint8_t {
    USER_NAME = 1,
    USER_PASSWORD = 2,
    CHAP_PASSWORD = 3,
    NAS_IP_ADDRESS = 4,
    NAS_PORT = 5,
    SERVICE_TYPE = 6,
    FRAMED_PROTOCOL = 7,
    FRAMED_IP_ADDRESS = 8,
    FRAMED_IP_NETMASK = 9,
    FRAMED_ROUTING = 10,
    FILTER_ID = 11,
    FRAMED_MTU = 12,
    FRAMED_COMPRESSION = 13,
    LOGIN_IP_HOST = 14,
    LOGIN_SERVICE = 15,
    LOGIN_TCP_PORT = 16,
    REPLY_MESSAGE = 18,
    CALLBACK_NUMBER = 19,
    CALLBACK_ID = 20,
    FRAMED_ROUTE = 22,
    FRAMED_IPX_NETWORK = 23,
    STATE = 24,
    CLASS = 25,
    VENDOR_SPECIFIC = 26,
    SESSION_TIMEOUT = 27,
    IDLE_TIMEOUT = 28,
    TERMINATION_ACTION = 29,
    CALLED_STATION_ID = 30,
    CALLING_STATION_ID = 31,
    NAS_IDENTIFIER = 32,
    PROXY_STATE = 33,
    LOGIN_LAT_SERVICE = 34,
    LOGIN_LAT_NODE = 35,
    LOGIN_LAT_GROUP = 36,
    FRAMED_APPLETALK_LINK = 37,
    FRAMED_APPLETALK_NETWORK = 38,
    FRAMED_APPLETALK_ZONE = 39,
    ACCT_STATUS_TYPE = 40,
    ACCT_DELAY_TIME = 41,
    ACCT_INPUT_OCTETS = 42,
    ACCT_OUTPUT_OCTETS = 43,
    ACCT_SESSION_ID = 44,
    ACCT_AUTHENTIC = 45,
    ACCT_SESSION_TIME = 46,
    ACCT_INPUT_PACKETS = 47,
    ACCT_OUTPUT_PACKETS = 48,
    ACCT_TERMINATE_CAUSE = 49,
    ACCT_MULTI_SESSION_ID = 50,
    ACCT_LINK_COUNT = 51,
    ACCT_INPUT_GIGAWORDS = 52,
    ACCT_OUTPUT_GIGAWORDS = 53,
    EVENT_TIMESTAMP = 55,
    NAS_PORT_TYPE = 61,
    PORT_LIMIT = 62,
    LOGIN_LAT_PORT = 63
};

// RADIUS пакет
struct RadiusPacket {
    RadiusCode code;
    uint8_t identifier;
    uint16_t length;
    std::array<uint8_t, 16> authenticator;
    std::vector<uint8_t> attributes;
    
    RadiusPacket() : code(RadiusCode::ACCESS_REQUEST), identifier(0), length(20) {
        authenticator.fill(0);
    }
    
    std::vector<uint8_t> serialize() const;
    bool deserialize(const std::vector<uint8_t>& data);
    bool verify_authenticator(const std::string& secret) const;
    void calculate_response_authenticator(const std::string& secret, 
                                        const std::array<uint8_t, 16>& request_auth);
};

// RADIUS атрибут
struct RadiusAttributeValue {
    RadiusAttribute type;
    uint8_t length;
    std::vector<uint8_t> value;
    
    RadiusAttributeValue(RadiusAttribute t, const std::vector<uint8_t>& v) 
        : type(t), length(static_cast<uint8_t>(v.size() + 2)), value(v) {}
    
    std::vector<uint8_t> serialize() const;
    static RadiusAttributeValue deserialize(const uint8_t* data);
    
    // Utility methods
    std::string as_string() const;
    uint32_t as_uint32() const;
    void set_string(const std::string& str);
    void set_uint32(uint32_t val);
};

// RADIUS парсер атрибутов
class RadiusAttributeParser {
public:
    void parse_attributes(const std::vector<uint8_t>& data);
    void add_attribute(const RadiusAttributeValue& attr);
    
    bool has_attribute(RadiusAttribute type) const;
    RadiusAttributeValue get_attribute(RadiusAttribute type) const;
    std::vector<RadiusAttributeValue> get_all_attributes(RadiusAttribute type) const;
    
    std::string get_username() const;
    std::string get_calling_station_id() const;
    std::string get_called_station_id() const;
    std::string get_nas_identifier() const;
    std::string get_session_id() const;
    uint32_t get_acct_session_time() const;
    uint64_t get_acct_input_octets() const;
    uint64_t get_acct_output_octets() const;
    
    std::vector<uint8_t> serialize_attributes() const;
    void clear();
    
private:
    std::unordered_map<RadiusAttribute, std::vector<RadiusAttributeValue>> attributes_;
};

// RADIUS клиент для отправки запросов
class RadiusClient {
public:
    explicit RadiusClient(boost::asio::io_context& io_context, 
                         const std::string& server_host, 
                         uint16_t server_port,
                         const std::string& secret);
    
    std::future<RadiusPacket> send_request_async(const RadiusPacket& request);
    RadiusPacket send_request_sync(const RadiusPacket& request, 
                                  std::chrono::milliseconds timeout = std::chrono::milliseconds(5000));
    
    void set_timeout(std::chrono::milliseconds timeout);
    void set_retries(int retries);
    
private:
    boost::asio::io_context& io_context_;
    boost::asio::ip::udp::socket socket_;
    boost::asio::ip::udp::endpoint server_endpoint_;
    std::string secret_;
    std::chrono::milliseconds timeout_;
    int retries_;
    uint8_t next_identifier_;
    
    void handle_send(const boost::system::error_code& error, 
                    std::size_t bytes_transferred);
    void handle_receive(const boost::system::error_code& error, 
                       std::size_t bytes_transferred,
                       std::shared_ptr<std::promise<RadiusPacket>> promise);
};

// RADIUS сервер для обработки запросов
class RadiusServer {
public:
    using RequestHandler = std::function<RadiusPacket(const RadiusPacket&, 
                                                     const boost::asio::ip::udp::endpoint&)>;
    
    explicit RadiusServer(boost::asio::io_context& io_context,
                         uint16_t port,
                         const std::string& secret);
    
    void set_auth_handler(RequestHandler handler);
    void set_acct_handler(RequestHandler handler);
    
    void start();
    void stop();
    
    size_t get_requests_count() const;
    size_t get_responses_count() const;
    
private:
    boost::asio::io_context& io_context_;
    boost::asio::ip::udp::socket socket_;
    std::string secret_;
    RequestHandler auth_handler_;
    RequestHandler acct_handler_;
    
    std::array<uint8_t, 4096> receive_buffer_;
    boost::asio::ip::udp::endpoint sender_endpoint_;
    
    std::atomic<size_t> requests_count_{0};
    std::atomic<size_t> responses_count_{0};
    std::atomic<bool> running_{false};
    
    // Метрики
    std::shared_ptr<common::Counter> requests_total_;
    std::shared_ptr<common::Counter> responses_total_;
    std::shared_ptr<common::Counter> auth_requests_;
    std::shared_ptr<common::Counter> acct_requests_;
    std::shared_ptr<common::Histogram> request_duration_;
    
    void start_receive();
    void handle_receive(const boost::system::error_code& error, 
                       std::size_t bytes_transferred);
    void handle_send(const boost::system::error_code& error, 
                    std::size_t bytes_transferred);
    
    RadiusPacket create_error_response(const RadiusPacket& request) const;
    void update_metrics(RadiusCode code, bool success, 
                       std::chrono::high_resolution_clock::time_point start_time);
};

// RADIUS accounting события
struct RadiusAccountingEvent {
    std::string username;
    std::string session_id;
    std::string calling_station_id;
    std::string called_station_id;
    std::string nas_identifier;
    common::ServiceType service_type;
    uint32_t session_time;
    uint64_t input_octets;
    uint64_t output_octets;
    uint32_t input_packets;
    uint32_t output_packets;
    std::chrono::system_clock::time_point timestamp;
    
    RadiusAccountingEvent() = default;
    
    static RadiusAccountingEvent from_radius_packet(const RadiusPacket& packet);
    common::UsageEvent to_usage_event() const;
};

// RADIUS обработчик для интеграции с OSS/BSS
class RadiusOssBssHandler {
public:
    explicit RadiusOssBssHandler(std::shared_ptr<class KafkaProducer> kafka_producer);
    
    RadiusPacket handle_auth_request(const RadiusPacket& request, 
                                   const boost::asio::ip::udp::endpoint& endpoint);
    RadiusPacket handle_acct_request(const RadiusPacket& request, 
                                   const boost::asio::ip::udp::endpoint& endpoint);
    
    void set_auth_callback(std::function<bool(const std::string&)> callback);
    void set_accounting_callback(std::function<void(const RadiusAccountingEvent&)> callback);
    
private:
    std::shared_ptr<class KafkaProducer> kafka_producer_;
    std::function<bool(const std::string&)> auth_callback_;
    std::function<void(const RadiusAccountingEvent&)> accounting_callback_;
    
    RadiusPacket create_access_accept(const RadiusPacket& request) const;
    RadiusPacket create_access_reject(const RadiusPacket& request) const;
    RadiusPacket create_accounting_response(const RadiusPacket& request) const;
    
    void publish_accounting_event(const RadiusAccountingEvent& event);
    void publish_auth_event(const std::string& username, bool success);
};

} // namespace ossbs::protocols
