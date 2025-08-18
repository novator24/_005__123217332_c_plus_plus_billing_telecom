#include "session.hpp"
#include <stdexcept>
#include <random>
#include <sstream>
#include <iomanip>

namespace oss_bss::domain::entities {

Session::Session(const std::string& customer_id,
                 const std::string& msisdn,
                 const std::string& imsi,
                 ProtocolType protocol_type)
    : session_id_(generate_session_id())
    , customer_id_(customer_id)
    , msisdn_(msisdn)
    , imsi_(imsi)
    , protocol_type_(protocol_type)
    , status_(SessionStatus::STARTED)
    , start_time_(std::chrono::system_clock::now())
    , bytes_uploaded_(0)
    , bytes_downloaded_(0)
    , duration_seconds_(0)
    , session_cost_(0.0)
    , is_rated_(false) {
    
    if (customer_id.empty() || msisdn.empty() || imsi.empty()) {
        throw std::invalid_argument("Customer ID, MSISDN, and IMSI are required");
    }
}

void Session::start_session() {
    if (status_ == SessionStatus::STARTED) {
        status_ = SessionStatus::ACTIVE;
        start_time_ = std::chrono::system_clock::now();
    } else {
        throw std::runtime_error("Session cannot be started from current status");
    }
}

void Session::update_session(uint64_t bytes_up, uint64_t bytes_down) {
    if (!is_active()) {
        throw std::runtime_error("Cannot update inactive session");
    }
    
    bytes_uploaded_ += bytes_up;
    bytes_downloaded_ += bytes_down;
    calculate_duration();
}

void Session::terminate_session() {
    if (is_active()) {
        status_ = SessionStatus::TERMINATED;
        end_time_ = std::chrono::system_clock::now();
        calculate_duration();
    } else {
        throw std::runtime_error("Cannot terminate inactive session");
    }
}

void Session::fail_session() {
    if (is_active()) {
        status_ = SessionStatus::FAILED;
        end_time_ = std::chrono::system_clock::now();
        calculate_duration();
    }
}

void Session::set_session_cost(double cost) {
    if (cost < 0) {
        throw std::invalid_argument("Session cost cannot be negative");
    }
    session_cost_ = cost;
}

void Session::mark_as_rated() {
    is_rated_ = true;
}

void Session::set_attributes(const SessionAttributes& attrs) {
    attributes_ = attrs;
}

void Session::add_vendor_attribute(const std::string& key, const std::string& value) {
    attributes_.vendor_specific_attributes[key] = value;
}

std::string Session::generate_session_id() {
    std::random_device rd;
    std::mt19937 gen(rd());
    std::uniform_int_distribution<uint64_t> dis;
    
    std::ostringstream oss;
    oss << std::hex << dis(gen);
    return oss.str();
}

void Session::calculate_duration() {
    if (status_ == SessionStatus::TERMINATED || status_ == SessionStatus::FAILED) {
        auto duration = std::chrono::duration_cast<std::chrono::seconds>(
            end_time_ - start_time_);
        duration_seconds_ = static_cast<uint32_t>(duration.count());
    } else if (status_ == SessionStatus::ACTIVE) {
        auto now = std::chrono::system_clock::now();
        auto duration = std::chrono::duration_cast<std::chrono::seconds>(
            now - start_time_);
        duration_seconds_ = static_cast<uint32_t>(duration.count());
    }
}

} // namespace oss_bss::domain::entities
