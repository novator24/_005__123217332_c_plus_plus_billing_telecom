#pragma once

#include "../entities/rating_rule.hpp"
#include "../entities/session.hpp"
#include "../entities/customer.hpp"
#include "../repositories/rating_rule_repository.hpp"
#include <vector>
#include <memory>
#include <future>

namespace oss_bss::domain::services {

struct RatingResult {
    double charge_amount;
    std::string rule_id;
    std::string description;
    bool success;
    std::string error_message;
    std::chrono::system_clock::time_point rated_at;
};

class RatingService {
private:
    std::shared_ptr<repositories::RatingRuleRepository> rule_repository_;
    std::vector<std::shared_ptr<entities::RatingRule>> cached_rules_;
    mutable std::shared_mutex rules_cache_mutex_;
    std::chrono::system_clock::time_point cache_last_updated_;
    std::chrono::minutes cache_ttl_;

public:
    explicit RatingService(std::shared_ptr<repositories::RatingRuleRepository> rule_repo);

    // Main rating methods
    RatingResult rate_session(const entities::Session& session);
    RatingResult rate_voice_call(const std::string& customer_id,
                                const std::string& calling_number,
                                const std::string& called_number,
                                uint32_t duration_seconds);
    RatingResult rate_data_usage(const std::string& customer_id,
                                uint64_t bytes_used);
    RatingResult rate_sms(const std::string& customer_id,
                         const std::string& destination);

    // Async rating for high throughput
    std::future<RatingResult> rate_session_async(const entities::Session& session);
    
    // Batch rating
    std::vector<RatingResult> rate_sessions_batch(
        const std::vector<entities::Session>& sessions);

    // Real-time rating for prepaid
    RatingResult rate_real_time(const std::string& customer_id,
                               entities::ServiceType service_type,
                               uint64_t requested_units,
                               const std::map<std::string, std::string>& attributes);

    // Rule management
    void refresh_rules_cache();
    void clear_rules_cache();
    size_t get_cached_rules_count() const;

private:
    std::shared_ptr<entities::RatingRule> find_applicable_rule(
        entities::ServiceType service_type,
        const std::map<std::string, std::string>& session_attributes);
        
    std::map<std::string, std::string> build_session_attributes(
        const entities::Session& session);
        
    std::map<std::string, std::string> build_voice_attributes(
        const std::string& calling_number,
        const std::string& called_number);
        
    std::map<std::string, std::string> build_data_attributes();
    
    std::map<std::string, std::string> build_sms_attributes(
        const std::string& destination);

    bool is_cache_valid() const;
    void update_cache_if_needed();
    
    RatingResult create_error_result(const std::string& error_message);
    RatingResult create_success_result(double amount, 
                                     const std::string& rule_id,
                                     const std::string& description);
};

} // namespace oss_bss::domain::services
