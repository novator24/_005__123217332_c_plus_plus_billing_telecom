#include "rating_rule.hpp"
#include "customer.hpp" // for ServiceType
#include <stdexcept>
#include <algorithm>
#include <uuid/uuid.h>

namespace oss_bss::domain::entities {

bool RatingCondition::evaluate(const std::map<std::string, std::string>& session_attributes) const {
    auto it = session_attributes.find(attribute_name);
    if (it == session_attributes.end()) {
        return false; // Attribute not found
    }
    
    const std::string& attr_value = it->second;
    
    if (operator_type == "eq") {
        return !values.empty() && attr_value == values[0];
    } else if (operator_type == "in") {
        return std::find(values.begin(), values.end(), attr_value) != values.end();
    } else if (operator_type == "gt") {
        if (!values.empty()) {
            try {
                double attr_num = std::stod(attr_value);
                double threshold = std::stod(values[0]);
                return attr_num > threshold;
            } catch (...) {
                return false;
            }
        }
    } else if (operator_type == "lt") {
        if (!values.empty()) {
            try {
                double attr_num = std::stod(attr_value);
                double threshold = std::stod(values[0]);
                return attr_num < threshold;
            } catch (...) {
                return false;
            }
        }
    } else if (operator_type == "between") {
        if (values.size() >= 2) {
            try {
                double attr_num = std::stod(attr_value);
                double min_val = std::stod(values[0]);
                double max_val = std::stod(values[1]);
                return attr_num >= min_val && attr_num <= max_val;
            } catch (...) {
                return false;
            }
        }
    }
    
    return false;
}

RatingRule::RatingRule(const std::string& name,
                       RatingType type,
                       ChargingModel model,
                       ServiceType service_type)
    : rule_id_(generate_rule_id())
    , name_(name)
    , rating_type_(type)
    , charging_model_(model)
    , service_type_(service_type)
    , base_rate_(0.0)
    , setup_fee_(0.0)
    , minimum_charge_(0.0)
    , is_active_(true)
    , priority_(0)
    , created_at_(std::chrono::system_clock::now()) {
    
    if (name.empty()) {
        throw std::invalid_argument("Rating rule name cannot be empty");
    }
}

void RatingRule::set_effective_period(std::chrono::system_clock::time_point from,
                                     std::chrono::system_clock::time_point to) {
    if (from >= to) {
        throw std::invalid_argument("Effective from time must be before effective to time");
    }
    effective_from_ = from;
    effective_to_ = to;
}

void RatingRule::add_condition(const RatingCondition& condition) {
    conditions_.push_back(condition);
}

void RatingRule::add_tier(const RatingTier& tier) {
    tiers_.push_back(tier);
    // Sort tiers by from_units to ensure proper order
    std::sort(tiers_.begin(), tiers_.end(), 
              [](const RatingTier& a, const RatingTier& b) {
                  return a.from_units < b.from_units;
              });
}

double RatingRule::calculate_charge(uint64_t units, 
                                  const std::map<std::string, std::string>& session_attributes) const {
    if (!is_active_ || !applies_to_session(session_attributes)) {
        return 0.0;
    }
    
    double charge = 0.0;
    
    switch (rating_type_) {
        case RatingType::FLAT_RATE:
            charge = calculate_flat_rate_charge(units);
            break;
        case RatingType::TIERED:
            charge = calculate_tiered_charge(units);
            break;
        case RatingType::VOLUME_BASED:
            charge = calculate_volume_based_charge(units);
            break;
        case RatingType::TIME_BASED:
            charge = calculate_flat_rate_charge(units); // Time is treated as units
            break;
        case RatingType::ZONE_BASED:
            charge = calculate_flat_rate_charge(units);
            break;
    }
    
    // Add setup fee
    charge += setup_fee_;
    
    // Apply minimum charge
    if (charge < minimum_charge_) {
        charge = minimum_charge_;
    }
    
    return charge;
}

bool RatingRule::applies_to_session(const std::map<std::string, std::string>& session_attributes) const {
    if (!is_active_) {
        return false;
    }
    
    // Check if current time is within effective period
    auto now = std::chrono::system_clock::now();
    if (!is_effective_at(now)) {
        return false;
    }
    
    // Check all conditions
    for (const auto& condition : conditions_) {
        if (!condition.evaluate(session_attributes)) {
            return false;
        }
    }
    
    return true;
}

bool RatingRule::is_effective_at(std::chrono::system_clock::time_point time) const {
    if (effective_from_ != std::chrono::system_clock::time_point{} && time < effective_from_) {
        return false;
    }
    if (effective_to_ != std::chrono::system_clock::time_point{} && time > effective_to_) {
        return false;
    }
    return true;
}

std::string RatingRule::generate_rule_id() {
    uuid_t uuid;
    uuid_generate(uuid);
    
    char uuid_str[37];
    uuid_unparse(uuid, uuid_str);
    
    return std::string(uuid_str);
}

double RatingRule::calculate_flat_rate_charge(uint64_t units) const {
    return static_cast<double>(units) * base_rate_;
}

double RatingRule::calculate_tiered_charge(uint64_t units) const {
    if (tiers_.empty()) {
        return calculate_flat_rate_charge(units);
    }
    
    double total_charge = 0.0;
    uint64_t remaining_units = units;
    
    for (const auto& tier : tiers_) {
        if (remaining_units == 0) {
            break;
        }
        
        uint64_t tier_units = 0;
        if (tier.to_units == 0) {
            // Unlimited tier
            tier_units = remaining_units;
        } else {
            tier_units = std::min(remaining_units, 
                                tier.to_units - tier.from_units + 1);
        }
        
        if (tier_units > 0 && units > tier.from_units) {
            total_charge += tier.flat_charge + 
                           (static_cast<double>(tier_units) * tier.rate_per_unit);
            remaining_units -= tier_units;
        }
    }
    
    return total_charge;
}

double RatingRule::calculate_volume_based_charge(uint64_t units) const {
    // Find the applicable tier based on total volume
    for (const auto& tier : tiers_) {
        if (tier.applies_to_units(units)) {
            return tier.flat_charge + 
                   (static_cast<double>(units) * tier.rate_per_unit);
        }
    }
    
    // If no tier applies, use base rate
    return calculate_flat_rate_charge(units);
}

} // namespace oss_bss::domain::entities
