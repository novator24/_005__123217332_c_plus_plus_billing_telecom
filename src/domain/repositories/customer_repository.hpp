#pragma once

#include "../entities/customer.hpp"
#include <vector>
#include <memory>
#include <optional>

namespace oss_bss::domain::repositories {

class CustomerRepository {
public:
    virtual ~CustomerRepository() = default;

    // CRUD operations
    virtual std::string save(const entities::Customer& customer) = 0;
    virtual std::optional<entities::Customer> find_by_id(const std::string& customer_id) = 0;
    virtual std::optional<entities::Customer> find_by_msisdn(const std::string& msisdn) = 0;
    virtual std::optional<entities::Customer> find_by_imsi(const std::string& imsi) = 0;
    virtual std::vector<std::shared_ptr<entities::Customer>> find_all() = 0;
    virtual bool update(const entities::Customer& customer) = 0;
    virtual bool delete_by_id(const std::string& customer_id) = 0;

    // Query methods
    virtual std::vector<std::shared_ptr<entities::Customer>> find_by_status(entities::CustomerStatus status) = 0;
    virtual std::vector<std::shared_ptr<entities::Customer>> find_active_customers() = 0;
    virtual std::vector<std::shared_ptr<entities::Customer>> find_by_email(const std::string& email) = 0;
    virtual std::vector<std::shared_ptr<entities::Customer>> find_low_balance_customers(double threshold) = 0;

    // Bulk operations
    virtual size_t bulk_insert(const std::vector<entities::Customer>& customers) = 0;
    virtual size_t bulk_update(const std::vector<entities::Customer>& customers) = 0;
    virtual size_t bulk_update_status(const std::vector<std::string>& customer_ids, entities::CustomerStatus status) = 0;

    // Statistics
    virtual size_t count_total() = 0;
    virtual size_t count_by_status(entities::CustomerStatus status) = 0;
    virtual double sum_account_balances() = 0;
    virtual std::map<entities::CustomerStatus, size_t> count_by_status_breakdown() = 0;
};

} // namespace oss_bss::domain::repositories
