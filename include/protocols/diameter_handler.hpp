#pragma once

#include "common/types.hpp"
#include "common/logger.hpp"
#include "common/metrics.hpp"
#include <boost/asio.hpp>
#include <memory>
#include <unordered_map>
#include <future>

namespace ossbs::protocols {

// Diameter команды (Command Code)
enum class DiameterCommand : uint32_t {
    // Base Protocol
    CAPABILITIES_EXCHANGE = 257,
    DEVICE_WATCHDOG = 280,
    DISCONNECT_PEER = 282,
    
    // Credit Control Application
    CREDIT_CONTROL = 272,
    
    // Authentication Authorization Accounting
    AA_REQUEST = 265,
    AA_ANSWER = 265,
    
    // Session Termination
    SESSION_TERMINATION = 275,
    
    // Abort Session
    ABORT_SESSION = 274,
    
    // Re-Auth
    RE_AUTH = 258,
    
    // Accounting
    ACCOUNTING = 271
};

// Diameter Result Code
enum class DiameterResultCode : uint32_t {
    // Informational
    MULTI_ROUND_AUTH = 1001,
    
    // Success
    DIAMETER_SUCCESS = 2001,
    DIAMETER_LIMITED_SUCCESS = 2002,
    
    // Protocol Errors
    DIAMETER_COMMAND_UNSUPPORTED = 3001,
    DIAMETER_UNABLE_TO_DELIVER = 3002,
    DIAMETER_REALM_NOT_SERVED = 3003,
    DIAMETER_TOO_BUSY = 3004,
    DIAMETER_LOOP_DETECTED = 3005,
    DIAMETER_REDIRECT_INDICATION = 3006,
    DIAMETER_APPLICATION_UNSUPPORTED = 3007,
    DIAMETER_INVALID_HDR_BITS = 3008,
    DIAMETER_INVALID_AVP_BITS = 3009,
    DIAMETER_UNKNOWN_PEER = 3010,
    
    // Transient Failures
    DIAMETER_AUTHENTICATION_REJECTED = 4001,
    DIAMETER_OUT_OF_SPACE = 4002,
    DIAMETER_ELECTION_LOST = 4003,
    
    // Permanent Failures
    DIAMETER_AVP_UNSUPPORTED = 5001,
    DIAMETER_UNKNOWN_SESSION_ID = 5002,
    DIAMETER_AUTHORIZATION_REJECTED = 5003,
    DIAMETER_INVALID_AVP_VALUE = 5004,
    DIAMETER_MISSING_AVP = 5005,
    DIAMETER_RESOURCES_EXCEEDED = 5006,
    DIAMETER_CONTRADICTING_AVPS = 5007,
    DIAMETER_AVP_NOT_ALLOWED = 5008,
    DIAMETER_AVP_OCCURS_TOO_MANY_TIMES = 5009,
    DIAMETER_NO_COMMON_APPLICATION = 5010,
    DIAMETER_UNSUPPORTED_VERSION = 5011,
    DIAMETER_UNABLE_TO_COMPLY = 5012,
    DIAMETER_INVALID_BIT_IN_HEADER = 5013,
    DIAMETER_INVALID_AVP_LENGTH = 5014,
    DIAMETER_INVALID_MESSAGE_LENGTH = 5015,
    DIAMETER_INVALID_AVP_BIT_COMBO = 5016,
    DIAMETER_NO_COMMON_SECURITY = 5017
};

// Diameter AVP коды
enum class DiameterAvpCode : uint32_t {
    // Base Protocol AVPs
    USER_NAME = 1,
    HOST_IP_ADDRESS = 257,
    AUTH_APPLICATION_ID = 258,
    ACCT_APPLICATION_ID = 259,
    VENDOR_SPECIFIC_APPLICATION_ID = 260,
    REDIRECT_HOST_USAGE = 261,
    REDIRECT_MAX_CACHE_TIME = 262,
    SESSION_ID = 263,
    ORIGIN_HOST = 264,
    SUPPORTED_VENDOR_ID = 265,
    VENDOR_ID = 266,
    FIRMWARE_REVISION = 267,
    RESULT_CODE = 268,
    PRODUCT_NAME = 269,
    SESSION_BINDING = 270,
    SESSION_SERVER_FAILOVER = 271,
    MULTI_ROUND_TIME_OUT = 272,
    DISCONNECT_CAUSE = 273,
    AUTH_REQUEST_TYPE = 274,
    AUTH_GRACE_PERIOD = 276,
    AUTH_SESSION_STATE = 277,
    ORIGIN_STATE_ID = 278,
    FAILED_AVP = 279,
    PROXY_HOST = 280,
    ERROR_MESSAGE = 281,
    ROUTE_RECORD = 282,
    DESTINATION_REALM = 283,
    PROXY_INFO = 284,
    RE_AUTH_REQUEST_TYPE = 285,
    ACCOUNTING_SUB_SESSION_ID = 287,
    AUTHORIZATION_LIFETIME = 291,
    REDIRECT_HOST = 292,
    DESTINATION_HOST = 293,
    ERROR_REPORTING_HOST = 294,
    TERMINATION_CAUSE = 295,
    ORIGIN_REALM = 296,
    EXPERIMENTAL_RESULT = 297,
    EXPERIMENTAL_RESULT_CODE = 298,
    INBAND_SECURITY_ID = 299,
    
    // Credit Control AVPs
    CC_CORRELATION_ID = 411,
    CC_INPUT_OCTETS = 412,
    CC_MONEY = 413,
    CC_OUTPUT_OCTETS = 414,
    CC_REQUEST_NUMBER = 415,
    CC_REQUEST_TYPE = 416,
    CC_SERVICE_SPECIFIC_UNITS = 417,
    CC_SESSION_FAILOVER = 418,
    CC_SUB_SESSION_ID = 419,
    CC_TIME = 420,
    CC_TOTAL_OCTETS = 421,
    CC_UNIT_TYPE = 454,
    CHECK_BALANCE_RESULT = 422,
    COST_INFORMATION = 423,
    COST_UNIT = 424,
    CREDIT_CONTROL_FAILURE_HANDLING = 427,
    CURRENCY_CODE = 425,
    DIRECT_DEBITING_FAILURE_HANDLING = 428,
    EXPONENT = 429,
    FINAL_UNIT_INDICATION = 430,
    GRANTED_SERVICE_UNIT = 431,
    RATING_GROUP = 432,
    REDIRECT_ADDRESS_TYPE = 433,
    REDIRECT_SERVER = 434,
    REDIRECT_SERVER_ADDRESS = 435,
    REQUESTED_ACTION = 436,
    REQUESTED_SERVICE_UNIT = 437,
    RESTRICTION_FILTER_RULE = 438,
    TARIFF_CHANGE_USAGE = 452,
    TARIFF_TIME_CHANGE = 451,
    UNIT_VALUE = 445,
    USED_SERVICE_UNIT = 446,
    VALUE_DIGITS = 447,
    VALIDITY_TIME = 448,
    
    // 3GPP Specific AVPs
    SUBSCRIPTION_ID = 443,
    SUBSCRIPTION_ID_TYPE = 450,
    SUBSCRIPTION_ID_DATA = 444,
    SERVICE_CONTEXT_ID = 461,
    SERVICE_IDENTIFIER = 439,
    RATING_GROUP_ID = 432,
    MULTIPLE_SERVICES_INDICATOR = 455,
    MULTIPLE_SERVICES_CREDIT_CONTROL = 456,
    SERVICE_PARAMETER_INFO = 440,
    SERVICE_PARAMETER_TYPE = 441,
    SERVICE_PARAMETER_VALUE = 442
};

// Diameter AVP флаги
enum class DiameterAvpFlags : uint8_t {
    VENDOR_SPECIFIC = 0x80,
    MANDATORY = 0x40,
    PROTECTED = 0x20
};

// Diameter Header
struct DiameterHeader {
    uint8_t version;
    uint32_t length;
    uint8_t flags;
    DiameterCommand command_code;
    uint32_t application_id;
    uint32_t hop_by_hop_id;
    uint32_t end_to_end_id;
    
    DiameterHeader() : version(1), length(20), flags(0), 
                      command_code(DiameterCommand::CAPABILITIES_EXCHANGE),
                      application_id(0), hop_by_hop_id(0), end_to_end_id(0) {}
    
    bool is_request() const { return (flags & 0x80) != 0; }
    bool is_proxiable() const { return (flags & 0x40) != 0; }
    bool is_error() const { return (flags & 0x20) != 0; }
    bool is_retransmitted() const { return (flags & 0x10) != 0; }
    
    void set_request(bool request) { 
        flags = request ? (flags | 0x80) : (flags & ~0x80); 
    }
    void set_proxiable(bool proxiable) { 
        flags = proxiable ? (flags | 0x40) : (flags & ~0x40); 
    }
    void set_error(bool error) { 
        flags = error ? (flags | 0x20) : (flags & ~0x20); 
    }
    void set_retransmitted(bool retransmitted) { 
        flags = retransmitted ? (flags | 0x10) : (flags & ~0x10); 
    }
    
    std::vector<uint8_t> serialize() const;
    bool deserialize(const std::vector<uint8_t>& data);
};

// Diameter AVP
struct DiameterAvp {
    DiameterAvpCode code;
    uint8_t flags;
    uint32_t length;
    uint32_t vendor_id;
    std::vector<uint8_t> data;
    
    DiameterAvp(DiameterAvpCode c, const std::vector<uint8_t>& d, uint8_t f = 0, uint32_t vid = 0)
        : code(c), flags(f), length(static_cast<uint32_t>(d.size() + 8)), vendor_id(vid), data(d) {
        if (flags & static_cast<uint8_t>(DiameterAvpFlags::VENDOR_SPECIFIC)) {
            length += 4; // vendor_id size
        }
    }
    
    bool is_vendor_specific() const { 
        return (flags & static_cast<uint8_t>(DiameterAvpFlags::VENDOR_SPECIFIC)) != 0; 
    }
    bool is_mandatory() const { 
        return (flags & static_cast<uint8_t>(DiameterAvpFlags::MANDATORY)) != 0; 
    }
    bool is_protected() const { 
        return (flags & static_cast<uint8_t>(DiameterAvpFlags::PROTECTED)) != 0; 
    }
    
    std::vector<uint8_t> serialize() const;
    static DiameterAvp deserialize(const uint8_t* data, size_t& consumed);
    
    // Utility methods
    std::string as_string() const;
    uint32_t as_uint32() const;
    uint64_t as_uint64() const;
    void set_string(const std::string& str);
    void set_uint32(uint32_t val);
    void set_uint64(uint64_t val);
};

// Diameter Message
struct DiameterMessage {
    DiameterHeader header;
    std::vector<DiameterAvp> avps;
    
    DiameterMessage() = default;
    DiameterMessage(DiameterCommand cmd, uint32_t app_id, bool request = true);
    
    void add_avp(const DiameterAvp& avp);
    bool has_avp(DiameterAvpCode code) const;
    DiameterAvp get_avp(DiameterAvpCode code) const;
    std::vector<DiameterAvp> get_all_avps(DiameterAvpCode code) const;
    void remove_avp(DiameterAvpCode code);
    
    std::vector<uint8_t> serialize() const;
    bool deserialize(const std::vector<uint8_t>& data);
    
    // Convenience methods
    void set_session_id(const std::string& session_id);
    void set_origin_host(const std::string& origin_host);
    void set_origin_realm(const std::string& origin_realm);
    void set_destination_host(const std::string& destination_host);
    void set_destination_realm(const std::string& destination_realm);
    void set_result_code(DiameterResultCode result_code);
    
    std::string get_session_id() const;
    std::string get_origin_host() const;
    std::string get_origin_realm() const;
    std::string get_destination_host() const;
    std::string get_destination_realm() const;
    DiameterResultCode get_result_code() const;
};

// Diameter Connection
class DiameterConnection {
public:
    using MessageHandler = std::function<void(const DiameterMessage&)>;
    using DisconnectHandler = std::function<void()>;
    
    explicit DiameterConnection(boost::asio::io_context& io_context,
                               boost::asio::ip::tcp::socket socket);
    
    void start();
    void stop();
    
    std::future<void> send_message(const DiameterMessage& message);
    void send_message_async(const DiameterMessage& message, 
                           std::function<void(const boost::system::error_code&)> handler);
    
    void set_message_handler(MessageHandler handler);
    void set_disconnect_handler(DisconnectHandler handler);
    
    bool is_connected() const;
    std::string get_peer_address() const;
    uint16_t get_peer_port() const;
    
private:
    boost::asio::io_context& io_context_;
    boost::asio::ip::tcp::socket socket_;
    MessageHandler message_handler_;
    DisconnectHandler disconnect_handler_;
    
    std::array<uint8_t, 8192> receive_buffer_;
    std::vector<uint8_t> message_buffer_;
    size_t expected_message_length_;
    std::atomic<bool> connected_{false};
    
    void start_receive_header();
    void start_receive_body();
    void handle_receive_header(const boost::system::error_code& error, 
                              std::size_t bytes_transferred);
    void handle_receive_body(const boost::system::error_code& error, 
                            std::size_t bytes_transferred);
    void handle_send(const boost::system::error_code& error, 
                    std::size_t bytes_transferred);
    
    void process_message();
    void handle_disconnect();
};

// Diameter Client
class DiameterClient {
public:
    using ResponseHandler = std::function<void(const DiameterMessage&)>;
    
    explicit DiameterClient(boost::asio::io_context& io_context,
                           const std::string& origin_host,
                           const std::string& origin_realm);
    
    std::future<bool> connect_async(const std::string& peer_host, 
                                   uint16_t peer_port);
    void disconnect();
    
    std::future<DiameterMessage> send_request(const DiameterMessage& request,
                                             std::chrono::milliseconds timeout = std::chrono::milliseconds(30000));
    void send_request_async(const DiameterMessage& request, 
                           ResponseHandler handler,
                           std::chrono::milliseconds timeout = std::chrono::milliseconds(30000));
    
    bool is_connected() const;
    
private:
    boost::asio::io_context& io_context_;
    std::string origin_host_;
    std::string origin_realm_;
    std::unique_ptr<DiameterConnection> connection_;
    
    std::unordered_map<uint32_t, std::pair<std::promise<DiameterMessage>, 
                                          std::shared_ptr<boost::asio::steady_timer>>> pending_requests_;
    std::atomic<uint32_t> next_end_to_end_id_{1};
    std::mutex pending_requests_mutex_;
    
    void handle_message(const DiameterMessage& message);
    void handle_disconnect();
    void timeout_request(uint32_t end_to_end_id);
    
    DiameterMessage create_capabilities_exchange_request();
    DiameterMessage create_device_watchdog_request();
};

// Diameter Server
class DiameterServer {
public:
    using ConnectionHandler = std::function<void(std::shared_ptr<DiameterConnection>)>;
    using MessageHandler = std::function<DiameterMessage(const DiameterMessage&)>;
    
    explicit DiameterServer(boost::asio::io_context& io_context,
                           uint16_t port,
                           const std::string& origin_host,
                           const std::string& origin_realm);
    
    void start();
    void stop();
    
    void set_connection_handler(ConnectionHandler handler);
    void set_message_handler(DiameterCommand command, MessageHandler handler);
    
    size_t get_connections_count() const;
    
private:
    boost::asio::io_context& io_context_;
    boost::asio::ip::tcp::acceptor acceptor_;
    std::string origin_host_;
    std::string origin_realm_;
    
    ConnectionHandler connection_handler_;
    std::unordered_map<DiameterCommand, MessageHandler> message_handlers_;
    std::vector<std::shared_ptr<DiameterConnection>> connections_;
    std::mutex connections_mutex_;
    std::atomic<bool> running_{false};
    
    // Метрики
    std::shared_ptr<common::Counter> connections_total_;
    std::shared_ptr<common::Counter> messages_received_;
    std::shared_ptr<common::Counter> messages_sent_;
    std::shared_ptr<common::Gauge> active_connections_;
    std::shared_ptr<common::Histogram> message_processing_time_;
    
    void start_accept();
    void handle_accept(const boost::system::error_code& error,
                      boost::asio::ip::tcp::socket socket);
    void handle_new_connection(std::shared_ptr<DiameterConnection> connection);
    void handle_connection_message(std::shared_ptr<DiameterConnection> connection,
                                  const DiameterMessage& message);
    void handle_connection_disconnect(std::shared_ptr<DiameterConnection> connection);
    
    DiameterMessage create_capabilities_exchange_answer(const DiameterMessage& request);
    DiameterMessage create_device_watchdog_answer(const DiameterMessage& request);
    DiameterMessage create_error_answer(const DiameterMessage& request, 
                                       DiameterResultCode result_code);
};

// Credit Control Request/Answer handling
struct CreditControlRequest {
    std::string session_id;
    std::string subscription_id;
    uint32_t cc_request_type; // 1=INITIAL, 2=UPDATE, 3=TERMINATION
    uint32_t cc_request_number;
    std::string service_context_id;
    uint32_t rating_group;
    uint64_t requested_units;
    uint64_t used_input_octets;
    uint64_t used_output_octets;
    uint32_t used_time;
    
    static CreditControlRequest from_diameter_message(const DiameterMessage& message);
    common::UsageEvent to_usage_event() const;
};

struct CreditControlAnswer {
    std::string session_id;
    DiameterResultCode result_code;
    uint32_t cc_request_type;
    uint32_t cc_request_number;
    uint64_t granted_units;
    uint32_t validity_time;
    uint32_t final_unit_action;
    
    DiameterMessage to_diameter_message(const DiameterMessage& request) const;
};

// Diameter OSS/BSS Handler
class DiameterOssBssHandler {
public:
    explicit DiameterOssBssHandler(std::shared_ptr<class KafkaProducer> kafka_producer);
    
    DiameterMessage handle_credit_control_request(const DiameterMessage& request);
    DiameterMessage handle_accounting_request(const DiameterMessage& request);
    
    void set_credit_control_callback(std::function<CreditControlAnswer(const CreditControlRequest&)> callback);
    
private:
    std::shared_ptr<class KafkaProducer> kafka_producer_;
    std::function<CreditControlAnswer(const CreditControlRequest&)> cc_callback_;
    
    void publish_credit_control_event(const CreditControlRequest& request);
    void publish_accounting_event(const DiameterMessage& request);
};

} // namespace ossbs::protocols
