#pragma once

#include <string>
#include <memory>
#include <vector>
#include <chrono>
#include <uuid/uuid.h>

namespace oss_bss::domain::entities {

enum class CustomerStatus {
    ACTIVE,
    SUSPENDED,
    TERMINATED,
    PENDING_ACTIVATION
};

enum class ServiceType {
    VOICE,
    DATA,
    SMS,
    MMS
};

struct SubscriptionPlan {
    std::string plan_id;
    std::string name;
    double monthly_fee;
    std::map<ServiceType, double> service_rates;
    std::map<ServiceType, uint64_t> included_units;
    bool is_unlimited;
    std::chrono::system_clock::time_point created_at;
    std::chrono::system_clock::time_point updated_at;
};

struct ServiceUsage {
    ServiceType type;
    uint64_t units_used;
    double cost;
    std::chrono::system_clock::time_point usage_time;
    std::string session_id;
};

class Customer {
private:
    std::string customer_id_;
    std::string msisdn_;
    std::string imsi_;
    std::string name_;
    std::string email_;
    CustomerStatus status_;
    std::shared_ptr<SubscriptionPlan> current_plan_;
    double account_balance_;
    std::vector<ServiceUsage> usage_history_;
    std::chrono::system_clock::time_point created_at_;
    std::chrono::system_clock::time_point last_modified_;

public:
    Customer(const std::string& msisdn, 
             const std::string& imsi,
             const std::string& name,
             const std::string& email);

    // Getters
    const std::string& customer_id() const { return customer_id_; }
    const std::string& msisdn() const { return msisdn_; }
    const std::string& imsi() const { return imsi_; }
    const std::string& name() const { return name_; }
    const std::string& email() const { return email_; }
    CustomerStatus status() const { return status_; }
    double account_balance() const { return account_balance_; }
    const std::shared_ptr<SubscriptionPlan>& current_plan() const { return current_plan_; }
    const std::vector<ServiceUsage>& usage_history() const { return usage_history_; }

    // Business methods
    void activate();
    void suspend();
    void terminate();
    void change_plan(std::shared_ptr<SubscriptionPlan> new_plan);
    void add_credit(double amount);
    bool deduct_credit(double amount);
    void record_usage(const ServiceUsage& usage);
    bool has_sufficient_balance(double required_amount) const;
    double calculate_monthly_charges() const;
    
    // Validation
    bool is_active() const { return status_ == CustomerStatus::ACTIVE; }
    bool can_use_service(ServiceType type) const;

private:
    std::string generate_uuid();
    void update_timestamp();
};

} // namespace oss_bss::domain::entities
