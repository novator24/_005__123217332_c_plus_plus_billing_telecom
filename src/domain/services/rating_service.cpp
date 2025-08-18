#include "rating_service.hpp"
#include <algorithm>
#include <thread>
#include <execution>

namespace oss_bss::domain::services {

RatingService::RatingService(std::shared_ptr<repositories::RatingRuleRepository> rule_repo)
    : rule_repository_(rule_repo)
    , cache_ttl_(std::chrono::minutes(5)) {
    refresh_rules_cache();
}

RatingResult RatingService::rate_session(const entities::Session& session) {
    update_cache_if_needed();
    
    entities::ServiceType service_type = entities::ServiceType::DATA; // Default for data sessions
    auto attributes = build_session_attributes(session);
    
    auto rule = find_applicable_rule(service_type, attributes);
    if (!rule) {
        return create_error_result("No applicable rating rule found");
    }
    
    uint64_t units = session.total_bytes(); // For data sessions
    double charge = rule->calculate_charge(units, attributes);
    
    return create_success_result(charge, rule->rule_id(), rule->name());
}

RatingResult RatingService::rate_voice_call(const std::string& customer_id,
                                           const std::string& calling_number,
                                           const std::string& called_number,
                                           uint32_t duration_seconds) {
    update_cache_if_needed();
    
    auto attributes = build_voice_attributes(calling_number, called_number);
    attributes["customer_id"] = customer_id;
    attributes["duration"] = std::to_string(duration_seconds);
    
    auto rule = find_applicable_rule(entities::ServiceType::VOICE, attributes);
    if (!rule) {
        return create_error_result("No applicable voice rating rule found");
    }
    
    double charge = rule->calculate_charge(duration_seconds, attributes);
    return create_success_result(charge, rule->rule_id(), rule->name());
}

RatingResult RatingService::rate_data_usage(const std::string& customer_id,
                                           uint64_t bytes_used) {
    update_cache_if_needed();
    
    auto attributes = build_data_attributes();
    attributes["customer_id"] = customer_id;
    attributes["bytes_used"] = std::to_string(bytes_used);
    
    auto rule = find_applicable_rule(entities::ServiceType::DATA, attributes);
    if (!rule) {
        return create_error_result("No applicable data rating rule found");
    }
    
    double charge = rule->calculate_charge(bytes_used, attributes);
    return create_success_result(charge, rule->rule_id(), rule->name());
}

RatingResult RatingService::rate_sms(const std::string& customer_id,
                                    const std::string& destination) {
    update_cache_if_needed();
    
    auto attributes = build_sms_attributes(destination);
    attributes["customer_id"] = customer_id;
    
    auto rule = find_applicable_rule(entities::ServiceType::SMS, attributes);
    if (!rule) {
        return create_error_result("No applicable SMS rating rule found");
    }
    
    double charge = rule->calculate_charge(1, attributes); // 1 SMS unit
    return create_success_result(charge, rule->rule_id(), rule->name());
}

std::future<RatingResult> RatingService::rate_session_async(const entities::Session& session) {
    return std::async(std::launch::async, [this, session]() {
        return rate_session(session);
    });
}

std::vector<RatingResult> RatingService::rate_sessions_batch(
    const std::vector<entities::Session>& sessions) {
    
    std::vector<RatingResult> results(sessions.size());
    
    // Use parallel execution for batch processing
    std::transform(std::execution::par_unseq,
                   sessions.begin(), sessions.end(),
                   results.begin(),
                   [this](const entities::Session& session) {
                       return rate_session(session);
                   });
    
    return results;
}

RatingResult RatingService::rate_real_time(const std::string& customer_id,
                                          entities::ServiceType service_type,
                                          uint64_t requested_units,
                                          const std::map<std::string, std::string>& attributes) {
    update_cache_if_needed();
    
    auto enhanced_attributes = attributes;
    enhanced_attributes["customer_id"] = customer_id;
    enhanced_attributes["requested_units"] = std::to_string(requested_units);
    
    auto rule = find_applicable_rule(service_type, enhanced_attributes);
    if (!rule) {
        return create_error_result("No applicable rating rule found for real-time rating");
    }
    
    double charge = rule->calculate_charge(requested_units, enhanced_attributes);
    return create_success_result(charge, rule->rule_id(), rule->name());
}

void RatingService::refresh_rules_cache() {
    std::unique_lock<std::shared_mutex> lock(rules_cache_mutex_);
    
    try {
        cached_rules_ = rule_repository_->find_active_rules();
        
        // Sort rules by priority (higher priority first)
        std::sort(cached_rules_.begin(), cached_rules_.end(),
                  entities::RatingRuleComparator{});
        
        cache_last_updated_ = std::chrono::system_clock::now();
    } catch (const std::exception& e) {
        // Log error but don't throw to avoid service disruption
        // In production, this should be logged properly
    }
}

void RatingService::clear_rules_cache() {
    std::unique_lock<std::shared_mutex> lock(rules_cache_mutex_);
    cached_rules_.clear();
}

size_t RatingService::get_cached_rules_count() const {
    std::shared_lock<std::shared_mutex> lock(rules_cache_mutex_);
    return cached_rules_.size();
}

std::shared_ptr<entities::RatingRule> RatingService::find_applicable_rule(
    entities::ServiceType service_type,
    const std::map<std::string, std::string>& session_attributes) {
    
    std::shared_lock<std::shared_mutex> lock(rules_cache_mutex_);
    
    for (const auto& rule : cached_rules_) {
        if (rule->service_type() == service_type && 
            rule->applies_to_session(session_attributes)) {
            return rule;
        }
    }
    
    return nullptr;
}

std::map<std::string, std::string> RatingService::build_session_attributes(
    const entities::Session& session) {
    
    std::map<std::string, std::string> attributes;
    attributes["session_id"] = session.session_id();
    attributes["customer_id"] = session.customer_id();
    attributes["msisdn"] = session.msisdn();
    attributes["imsi"] = session.imsi();
    attributes["protocol"] = (session.protocol_type() == entities::ProtocolType::RADIUS) ? "radius" : "diameter";
    attributes["bytes_total"] = std::to_string(session.total_bytes());
    attributes["duration"] = std::to_string(session.duration_seconds());
    
    // Add session-specific attributes
    const auto& session_attrs = session.attributes();
    attributes["nas_ip"] = session_attrs.nas_ip_address;
    attributes["nas_port"] = session_attrs.nas_port;
    attributes["calling_station"] = session_attrs.calling_station_id;
    attributes["called_station"] = session_attrs.called_station_id;
    
    // Add vendor-specific attributes
    for (const auto& [key, value] : session_attrs.vendor_specific_attributes) {
        attributes["vsa_" + key] = value;
    }
    
    return attributes;
}

std::map<std::string, std::string> RatingService::build_voice_attributes(
    const std::string& calling_number,
    const std::string& called_number) {
    
    std::map<std::string, std::string> attributes;
    attributes["calling_number"] = calling_number;
    attributes["called_number"] = called_number;
    attributes["service_type"] = "voice";
    
    // Add destination zone information (simplified)
    if (called_number.length() > 3) {
        std::string country_code = called_number.substr(0, 3);
        attributes["destination_zone"] = country_code;
    }
    
    return attributes;
}

std::map<std::string, std::string> RatingService::build_data_attributes() {
    std::map<std::string, std::string> attributes;
    attributes["service_type"] = "data";
    return attributes;
}

std::map<std::string, std::string> RatingService::build_sms_attributes(
    const std::string& destination) {
    
    std::map<std::string, std::string> attributes;
    attributes["destination"] = destination;
    attributes["service_type"] = "sms";
    
    // Add destination zone information
    if (destination.length() > 3) {
        std::string country_code = destination.substr(0, 3);
        attributes["destination_zone"] = country_code;
    }
    
    return attributes;
}

bool RatingService::is_cache_valid() const {
    auto now = std::chrono::system_clock::now();
    auto cache_age = std::chrono::duration_cast<std::chrono::minutes>(
        now - cache_last_updated_);
    return cache_age < cache_ttl_;
}

void RatingService::update_cache_if_needed() {
    if (!is_cache_valid()) {
        refresh_rules_cache();
    }
}

RatingResult RatingService::create_error_result(const std::string& error_message) {
    RatingResult result;
    result.charge_amount = 0.0;
    result.success = false;
    result.error_message = error_message;
    result.rated_at = std::chrono::system_clock::now();
    return result;
}

RatingResult RatingService::create_success_result(double amount, 
                                                 const std::string& rule_id,
                                                 const std::string& description) {
    RatingResult result;
    result.charge_amount = amount;
    result.rule_id = rule_id;
    result.description = description;
    result.success = true;
    result.rated_at = std::chrono::system_clock::now();
    return result;
}

} // namespace oss_bss::domain::services
