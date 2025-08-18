#include "customer.hpp"
#include <stdexcept>
#include <sstream>
#include <iomanip>

namespace oss_bss::domain::entities {

Customer::Customer(const std::string& msisdn, 
                   const std::string& imsi,
                   const std::string& name,
                   const std::string& email)
    : customer_id_(generate_uuid())
    , msisdn_(msisdn)
    , imsi_(imsi)
    , name_(name)
    , email_(email)
    , status_(CustomerStatus::PENDING_ACTIVATION)
    , account_balance_(0.0)
    , created_at_(std::chrono::system_clock::now())
    , last_modified_(std::chrono::system_clock::now()) {
    
    if (msisdn.empty() || imsi.empty() || name.empty()) {
        throw std::invalid_argument("MSISDN, IMSI, and name are required");
    }
}

void Customer::activate() {
    if (status_ == CustomerStatus::PENDING_ACTIVATION) {
        status_ = CustomerStatus::ACTIVE;
        update_timestamp();
    } else {
        throw std::runtime_error("Customer cannot be activated from current status");
    }
}

void Customer::suspend() {
    if (status_ == CustomerStatus::ACTIVE) {
        status_ = CustomerStatus::SUSPENDED;
        update_timestamp();
    } else {
        throw std::runtime_error("Only active customers can be suspended");
    }
}

void Customer::terminate() {
    if (status_ != CustomerStatus::TERMINATED) {
        status_ = CustomerStatus::TERMINATED;
        update_timestamp();
    }
}

void Customer::change_plan(std::shared_ptr<SubscriptionPlan> new_plan) {
    if (!new_plan) {
        throw std::invalid_argument("New plan cannot be null");
    }
    
    if (!is_active()) {
        throw std::runtime_error("Cannot change plan for inactive customer");
    }
    
    current_plan_ = new_plan;
    update_timestamp();
}

void Customer::add_credit(double amount) {
    if (amount <= 0) {
        throw std::invalid_argument("Credit amount must be positive");
    }
    
    account_balance_ += amount;
    update_timestamp();
}

bool Customer::deduct_credit(double amount) {
    if (amount <= 0) {
        throw std::invalid_argument("Deduction amount must be positive");
    }
    
    if (account_balance_ >= amount) {
        account_balance_ -= amount;
        update_timestamp();
        return true;
    }
    
    return false;
}

void Customer::record_usage(const ServiceUsage& usage) {
    usage_history_.push_back(usage);
    update_timestamp();
}

bool Customer::has_sufficient_balance(double required_amount) const {
    return account_balance_ >= required_amount;
}

double Customer::calculate_monthly_charges() const {
    if (!current_plan_) {
        return 0.0;
    }
    
    return current_plan_->monthly_fee;
}

bool Customer::can_use_service(ServiceType type) const {
    if (!is_active()) {
        return false;
    }
    
    if (!current_plan_) {
        return false;
    }
    
    // Check if service is included in plan
    auto it = current_plan_->service_rates.find(type);
    return it != current_plan_->service_rates.end();
}

std::string Customer::generate_uuid() {
    uuid_t uuid;
    uuid_generate(uuid);
    
    char uuid_str[37];
    uuid_unparse(uuid, uuid_str);
    
    return std::string(uuid_str);
}

void Customer::update_timestamp() {
    last_modified_ = std::chrono::system_clock::now();
}

} // namespace oss_bss::domain::entities
