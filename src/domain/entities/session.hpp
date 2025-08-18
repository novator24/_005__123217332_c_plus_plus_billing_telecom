#pragma once

#include <string>
#include <chrono>
#include <memory>
#include <map>

namespace oss_bss::domain::entities {

enum class SessionStatus {
    STARTED,
    ACTIVE,
    TERMINATED,
    FAILED
};

enum class ProtocolType {
    RADIUS,
    DIAMETER
};

struct SessionAttributes {
    std::string nas_ip_address;
    std::string nas_port;
    std::string calling_station_id;
    std::string called_station_id;
    std::string acct_session_id;
    std::string framed_ip_address;
    std::map<std::string, std::string> vendor_specific_attributes;
};

class Session {
private:
    std::string session_id_;
    std::string customer_id_;
    std::string msisdn_;
    std::string imsi_;
    ProtocolType protocol_type_;
    SessionStatus status_;
    SessionAttributes attributes_;
    std::chrono::system_clock::time_point start_time_;
    std::chrono::system_clock::time_point end_time_;
    uint64_t bytes_uploaded_;
    uint64_t bytes_downloaded_;
    uint32_t duration_seconds_;
    double session_cost_;
    bool is_rated_;

public:
    Session(const std::string& customer_id,
            const std::string& msisdn,
            const std::string& imsi,
            ProtocolType protocol_type);

    // Getters
    const std::string& session_id() const { return session_id_; }
    const std::string& customer_id() const { return customer_id_; }
    const std::string& msisdn() const { return msisdn_; }
    const std::string& imsi() const { return imsi_; }
    ProtocolType protocol_type() const { return protocol_type_; }
    SessionStatus status() const { return status_; }
    const SessionAttributes& attributes() const { return attributes_; }
    std::chrono::system_clock::time_point start_time() const { return start_time_; }
    std::chrono::system_clock::time_point end_time() const { return end_time_; }
    uint64_t bytes_uploaded() const { return bytes_uploaded_; }
    uint64_t bytes_downloaded() const { return bytes_downloaded_; }
    uint32_t duration_seconds() const { return duration_seconds_; }
    double session_cost() const { return session_cost_; }
    bool is_rated() const { return is_rated_; }

    // Session lifecycle
    void start_session();
    void update_session(uint64_t bytes_up, uint64_t bytes_down);
    void terminate_session();
    void fail_session();
    
    // Rating
    void set_session_cost(double cost);
    void mark_as_rated();
    
    // Attributes management
    void set_attributes(const SessionAttributes& attrs);
    void add_vendor_attribute(const std::string& key, const std::string& value);
    
    // Calculations
    uint64_t total_bytes() const { return bytes_uploaded_ + bytes_downloaded_; }
    bool is_active() const { return status_ == SessionStatus::ACTIVE || status_ == SessionStatus::STARTED; }
    
private:
    std::string generate_session_id();
    void calculate_duration();
};

} // namespace oss_bss::domain::entities
