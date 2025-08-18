#pragma once

#include "../entities/rating_rule.hpp"
#include <vector>
#include <memory>
#include <optional>

namespace oss_bss::domain::repositories {

class RatingRuleRepository {
public:
    virtual ~RatingRuleRepository() = default;

    // CRUD operations
    virtual std::string save(const entities::RatingRule& rule) = 0;
    virtual std::optional<entities::RatingRule> find_by_id(const std::string& rule_id) = 0;
    virtual std::vector<std::shared_ptr<entities::RatingRule>> find_all() = 0;
    virtual std::vector<std::shared_ptr<entities::RatingRule>> find_active_rules() = 0;
    virtual std::vector<std::shared_ptr<entities::RatingRule>> find_by_service_type(entities::ServiceType service_type) = 0;
    virtual bool update(const entities::RatingRule& rule) = 0;
    virtual bool delete_by_id(const std::string& rule_id) = 0;

    // Query methods
    virtual std::vector<std::shared_ptr<entities::RatingRule>> find_applicable_rules(
        entities::ServiceType service_type,
        const std::map<std::string, std::string>& attributes) = 0;
    
    virtual std::vector<std::shared_ptr<entities::RatingRule>> find_rules_by_priority(
        int min_priority = 0) = 0;
        
    virtual std::vector<std::shared_ptr<entities::RatingRule>> find_effective_rules_at(
        std::chrono::system_clock::time_point time) = 0;

    // Bulk operations
    virtual size_t bulk_insert(const std::vector<entities::RatingRule>& rules) = 0;
    virtual size_t bulk_update(const std::vector<entities::RatingRule>& rules) = 0;
    virtual size_t bulk_delete(const std::vector<std::string>& rule_ids) = 0;

    // Statistics
    virtual size_t count_total() = 0;
    virtual size_t count_active() = 0;
    virtual size_t count_by_service_type(entities::ServiceType service_type) = 0;
};

} // namespace oss_bss::domain::repositories
