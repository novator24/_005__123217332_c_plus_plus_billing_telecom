#pragma once

#include <string>
#include <vector>
#include <memory>
#include <chrono>
#include <functional>

namespace oss_bss::domain::entities {

enum class RatingType {
    FLAT_RATE,
    TIERED,
    VOLUME_BASED,
    TIME_BASED,
    ZONE_BASED
};

enum class ChargingModel {
    PREPAID,
    POSTPAID,
    HYBRID
};

struct RatingCondition {
    std::string attribute_name;
    std::string operator_type; // "eq", "gt", "lt", "in", "between"
    std::vector<std::string> values;
    
    bool evaluate(const std::map<std::string, std::string>& session_attributes) const;
};

struct RatingTier {
    uint64_t from_units;
    uint64_t to_units;  // 0 means unlimited
    double rate_per_unit;
    double flat_charge;
    
    bool applies_to_units(uint64_t units) const {
        return units >= from_units && (to_units == 0 || units <= to_units);
    }
};

class RatingRule {
private:
    std::string rule_id_;
    std::string name_;
    std::string description_;
    RatingType rating_type_;
    ChargingModel charging_model_;
    ServiceType service_type_;
    std::vector<RatingCondition> conditions_;
    std::vector<RatingTier> tiers_;
    double base_rate_;
    double setup_fee_;
    double minimum_charge_;
    bool is_active_;
    int priority_;
    std::chrono::system_clock::time_point effective_from_;
    std::chrono::system_clock::time_point effective_to_;
    std::chrono::system_clock::time_point created_at_;

public:
    RatingRule(const std::string& name,
               RatingType type,
               ChargingModel model,
               ServiceType service_type);

    // Getters
    const std::string& rule_id() const { return rule_id_; }
    const std::string& name() const { return name_; }
    const std::string& description() const { return description_; }
    RatingType rating_type() const { return rating_type_; }
    ChargingModel charging_model() const { return charging_model_; }
    ServiceType service_type() const { return service_type_; }
    const std::vector<RatingCondition>& conditions() const { return conditions_; }
    const std::vector<RatingTier>& tiers() const { return tiers_; }
    double base_rate() const { return base_rate_; }
    double setup_fee() const { return setup_fee_; }
    double minimum_charge() const { return minimum_charge_; }
    bool is_active() const { return is_active_; }
    int priority() const { return priority_; }

    // Setters
    void set_description(const std::string& desc) { description_ = desc; }
    void set_base_rate(double rate) { base_rate_ = rate; }
    void set_setup_fee(double fee) { setup_fee_ = fee; }
    void set_minimum_charge(double charge) { minimum_charge_ = charge; }
    void set_priority(int priority) { priority_ = priority; }
    void set_effective_period(std::chrono::system_clock::time_point from,
                            std::chrono::system_clock::time_point to);

    // Rule management
    void activate() { is_active_ = true; }
    void deactivate() { is_active_ = false; }
    void add_condition(const RatingCondition& condition);
    void add_tier(const RatingTier& tier);
    void clear_conditions() { conditions_.clear(); }
    void clear_tiers() { tiers_.clear(); }

    // Rating calculation
    double calculate_charge(uint64_t units, 
                          const std::map<std::string, std::string>& session_attributes) const;
    bool applies_to_session(const std::map<std::string, std::string>& session_attributes) const;
    bool is_effective_at(std::chrono::system_clock::time_point time) const;

private:
    std::string generate_rule_id();
    double calculate_flat_rate_charge(uint64_t units) const;
    double calculate_tiered_charge(uint64_t units) const;
    double calculate_volume_based_charge(uint64_t units) const;
};

// Rating rule comparator for priority-based sorting
struct RatingRuleComparator {
    bool operator()(const std::shared_ptr<RatingRule>& a, 
                   const std::shared_ptr<RatingRule>& b) const {
        return a->priority() > b->priority(); // Higher priority first
    }
};

} // namespace oss_bss::domain::entities
