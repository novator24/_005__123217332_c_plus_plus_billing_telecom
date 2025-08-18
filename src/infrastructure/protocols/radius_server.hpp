#pragma once

#include <boost/asio.hpp>
#include <string>
#include <map>
#include <vector>
#include <memory>
#include <functional>
#include <thread>
#include <atomic>

namespace oss_bss::infrastructure::protocols {

// RADIUS packet types
enum class RadiusPacketType : uint8_t {
    ACCESS_REQUEST = 1,
    ACCESS_ACCEPT = 2,
    ACCESS_REJECT = 3,
    ACCOUNTING_REQUEST = 4,
    ACCOUNTING_RESPONSE = 5,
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

// Standard RADIUS attributes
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
    EGRESS_VLANID = 56,
    INGRESS_FILTERS = 57,
    EGRESS_VLAN_NAME = 58,
    USER_PRIORITY_TABLE = 59,
    CHAP_CHALLENGE = 60,
    NAS_PORT_TYPE = 61,
    PORT_LIMIT = 62,
    LOGIN_LAT_PORT = 63
};

// RADIUS attribute value
struct RadiusAttributeValue {
    RadiusAttribute type;
    std::vector<uint8_t> value;
    uint32_t vendor_id = 0; // For vendor-specific attributes
    uint8_t vendor_type = 0;
    
    // Convenience constructors
    RadiusAttributeValue(RadiusAttribute t, const std::string& str_value);
    RadiusAttributeValue(RadiusAttribute t, uint32_t int_value);
    RadiusAttributeValue(RadiusAttribute t, const std::vector<uint8_t>& raw_value);
    
    // Value extraction
    std::string as_string() const;
    uint32_t as_integer() const;
    boost::asio::ip::address as_ip_address() const;
    std::vector<uint8_t> as_raw() const { return value; }
};

// RADIUS packet structure
struct RadiusPacket {
    RadiusPacketType code;
    uint8_t identifier;
    uint16_t length;
    std::array<uint8_t, 16> authenticator;
    std::vector<RadiusAttributeValue> attributes;
    
    RadiusPacket() = default;
    RadiusPacket(RadiusPacketType type, uint8_t id);
    
    // Attribute management
    void add_attribute(const RadiusAttributeValue& attr);
    void add_string_attribute(RadiusAttribute type, const std::string& value);
    void add_integer_attribute(RadiusAttribute type, uint32_t value);
    void add_ip_attribute(RadiusAttribute type, const boost::asio::ip::address& addr);
    
    // Attribute retrieval
    std::optional<RadiusAttributeValue> get_attribute(RadiusAttribute type) const;
    std::vector<RadiusAttributeValue> get_attributes(RadiusAttribute type) const;
    std::optional<std::string> get_string_attribute(RadiusAttribute type) const;
    std::optional<uint32_t> get_integer_attribute(RadiusAttribute type) const;
    
    // Serialization
    std::vector<uint8_t> serialize() const;
    bool deserialize(const std::vector<uint8_t>& data);
    
    // Authentication
    void calculate_request_authenticator(const std::string& secret);
    void calculate_response_authenticator(const std::string& secret, 
                                        const std::array<uint8_t, 16>& request_auth);
    bool verify_request_authenticator(const std::string& secret) const;
    bool verify_response_authenticator(const std::string& secret,
                                     const std::array<uint8_t, 16>& request_auth) const;
};

// RADIUS client configuration
struct RadiusClient {
    boost::asio::ip::address ip_address;
    std::string shared_secret;
    std::string name;
    bool enabled = true;
    uint16_t auth_port = 1812;
    uint16_t acct_port = 1813;
    uint32_t timeout_seconds = 5;
    uint32_t max_retries = 3;
};

// RADIUS server configuration
struct RadiusServerConfig {
    std::string bind_address = "0.0.0.0";
    uint16_t auth_port = 1812;
    uint16_t acct_port = 1813;
    size_t max_packet_size = 4096;
    std::chrono::seconds socket_timeout{30};
    size_t worker_threads = std::thread::hardware_concurrency();
    bool enable_coa = true;
    uint16_t coa_port = 3799;
};

// Forward declarations
class RadiusServer;

// RADIUS request handlers
using AuthHandler = std::function<RadiusPacket(const RadiusPacket& request, 
                                              const boost::asio::ip::udp::endpoint& client)>;
using AcctHandler = std::function<RadiusPacket(const RadiusPacket& request,
                                              const boost::asio::ip::udp::endpoint& client)>;
using CoAHandler = std::function<RadiusPacket(const RadiusPacket& request,
                                             const boost::asio::ip::udp::endpoint& client)>;

// RADIUS server implementation
class RadiusServer {
private:
    boost::asio::io_context& io_context_;
    boost::asio::ip::udp::socket auth_socket_;
    boost::asio::ip::udp::socket acct_socket_;
    boost::asio::ip::udp::socket coa_socket_;
    
    RadiusServerConfig config_;
    std::map<boost::asio::ip::address, RadiusClient> clients_;
    
    // Request handlers
    AuthHandler auth_handler_;
    AcctHandler acct_handler_;
    CoAHandler coa_handler_;
    
    // Receive buffers
    std::array<uint8_t, 4096> auth_buffer_;
    std::array<uint8_t, 4096> acct_buffer_;
    std::array<uint8_t, 4096> coa_buffer_;
    
    boost::asio::ip::udp::endpoint auth_sender_endpoint_;
    boost::asio::ip::udp::endpoint acct_sender_endpoint_;
    boost::asio::ip::udp::endpoint coa_sender_endpoint_;
    
    std::atomic<bool> running_{false};
    std::vector<std::thread> worker_threads_;
    
    // Statistics
    std::atomic<uint64_t> auth_requests_received_{0};
    std::atomic<uint64_t> auth_requests_accepted_{0};
    std::atomic<uint64_t> auth_requests_rejected_{0};
    std::atomic<uint64_t> acct_requests_received_{0};
    std::atomic<uint64_t> acct_requests_processed_{0};
    std::atomic<uint64_t> coa_requests_sent_{0};
    std::atomic<uint64_t> packets_dropped_{0};

public:
    explicit RadiusServer(boost::asio::io_context& io_context, 
                         const RadiusServerConfig& config = RadiusServerConfig{});
    
    ~RadiusServer();

    // Server lifecycle
    bool start();
    void stop();
    bool is_running() const { return running_; }

    // Client management
    void add_client(const RadiusClient& client);
    void remove_client(const boost::asio::ip::address& ip);
    void update_client(const RadiusClient& client);
    std::vector<RadiusClient> get_clients() const;
    
    // Handler registration
    void set_auth_handler(AuthHandler handler) { auth_handler_ = handler; }
    void set_acct_handler(AcctHandler handler) { acct_handler_ = handler; }
    void set_coa_handler(CoAHandler handler) { coa_handler_ = handler; }

    // CoA/Disconnect
    bool send_coa_request(const boost::asio::ip::udp::endpoint& nas_endpoint,
                         const RadiusPacket& request);
    bool send_disconnect_request(const boost::asio::ip::udp::endpoint& nas_endpoint,
                               const RadiusPacket& request);

    // Statistics
    struct ServerStats {
        uint64_t auth_requests_received;
        uint64_t auth_requests_accepted;
        uint64_t auth_requests_rejected;
        uint64_t acct_requests_received;
        uint64_t acct_requests_processed;
        uint64_t coa_requests_sent;
        uint64_t packets_dropped;
        double auth_accept_rate;
        double packet_drop_rate;
    };
    
    ServerStats get_statistics() const;
    void reset_statistics();

private:
    // Socket operations
    void start_auth_receive();
    void start_acct_receive();
    void start_coa_receive();
    
    void handle_auth_receive(const boost::system::error_code& error, std::size_t bytes_received);
    void handle_acct_receive(const boost::system::error_code& error, std::size_t bytes_received);
    void handle_coa_receive(const boost::system::error_code& error, std::size_t bytes_received);
    
    // Packet processing
    void process_auth_packet(const std::vector<uint8_t>& data, 
                           const boost::asio::ip::udp::endpoint& sender);
    void process_acct_packet(const std::vector<uint8_t>& data,
                           const boost::asio::ip::udp::endpoint& sender);
    void process_coa_packet(const std::vector<uint8_t>& data,
                          const boost::asio::ip::udp::endpoint& sender);
    
    // Client validation
    bool is_authorized_client(const boost::asio::ip::udp::endpoint& endpoint) const;
    std::optional<RadiusClient> get_client(const boost::asio::ip::address& ip) const;
    
    // Packet validation
    bool validate_packet(const RadiusPacket& packet, const RadiusClient& client) const;
    
    // Response sending
    void send_response(const RadiusPacket& response, 
                      const boost::asio::ip::udp::endpoint& endpoint,
                      boost::asio::ip::udp::socket& socket);
    
    // Worker thread management
    void initialize_worker_threads();
    void shutdown_worker_threads();
    
    // Error handling
    void handle_socket_error(const boost::system::error_code& error, 
                           const std::string& operation);
};

// Utility functions
namespace radius_utils {
    std::string packet_type_to_string(RadiusPacketType type);
    std::string attribute_to_string(RadiusAttribute attr);
    std::array<uint8_t, 16> generate_authenticator();
    std::array<uint8_t, 16> calculate_md5_hash(const std::vector<uint8_t>& data);
    std::string format_mac_address(const std::string& mac);
    bool is_valid_calling_station_id(const std::string& calling_station);
}

} // namespace oss_bss::infrastructure::protocols
