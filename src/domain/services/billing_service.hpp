#pragma once

#include "../entities/customer.hpp"
#include "../entities/session.hpp"
#include "../repositories/customer_repository.hpp"
#include "../repositories/session_repository.hpp"
#include "rating_service.hpp"
#include <vector>
#include <memory>
#include <chrono>

namespace oss_bss::domain::services {

struct BillingRecord {
    std::string record_id;
    std::string customer_id;
    std::string description;
    double amount;
    std::chrono::system_clock::time_point billing_date;
    std::string session_id;
    std::string rating_rule_id;
    bool is_processed;
};

struct InvoiceItem {
    std::string description;
    double amount;
    uint64_t quantity;
    double unit_price;
    std::string category;
};

struct Invoice {
    std::string invoice_id;
    std::string customer_id;
    std::chrono::system_clock::time_point invoice_date;
    std::chrono::system_clock::time_point due_date;
    std::vector<InvoiceItem> items;
    double subtotal;
    double tax_amount;
    double total_amount;
    bool is_paid;
    std::chrono::system_clock::time_point paid_date;
};

enum class BillingCycle {
    MONTHLY,
    WEEKLY,
    DAILY,
    REAL_TIME
};

class BillingService {
private:
    std::shared_ptr<repositories::CustomerRepository> customer_repository_;
    std::shared_ptr<repositories::SessionRepository> session_repository_;
    std::shared_ptr<RatingService> rating_service_;
    BillingCycle billing_cycle_;
    double tax_rate_;

public:
    BillingService(std::shared_ptr<repositories::CustomerRepository> customer_repo,
                   std::shared_ptr<repositories::SessionRepository> session_repo,
                   std::shared_ptr<RatingService> rating_service,
                   BillingCycle cycle = BillingCycle::MONTHLY,
                   double tax_rate = 0.0);

    // Real-time billing for prepaid
    bool process_real_time_charge(const std::string& customer_id,
                                 double amount,
                                 const std::string& description);

    // Batch billing for postpaid
    std::vector<BillingRecord> process_usage_charges(
        const std::vector<entities::Session>& sessions);

    // Invoice generation
    Invoice generate_invoice(const std::string& customer_id,
                           std::chrono::system_clock::time_point from_date,
                           std::chrono::system_clock::time_point to_date);

    std::vector<Invoice> generate_monthly_invoices(
        std::chrono::system_clock::time_point billing_date);

    // Payment processing
    bool process_payment(const std::string& customer_id,
                        double amount,
                        const std::string& payment_method);

    bool process_invoice_payment(const std::string& invoice_id,
                               double amount);

    // Account management
    bool add_credit(const std::string& customer_id, double amount);
    bool deduct_credit(const std::string& customer_id, double amount);
    double get_account_balance(const std::string& customer_id);

    // Billing cycle operations
    std::vector<BillingRecord> run_billing_cycle();
    std::vector<BillingRecord> run_billing_for_customer(const std::string& customer_id);

    // Reporting
    std::map<std::string, double> get_revenue_by_service_type(
        std::chrono::system_clock::time_point from_date,
        std::chrono::system_clock::time_point to_date);

    std::vector<std::pair<std::string, double>> get_top_revenue_customers(
        size_t limit = 10,
        std::chrono::system_clock::time_point from_date = {},
        std::chrono::system_clock::time_point to_date = {});

    double calculate_total_outstanding_amount();
    size_t count_overdue_invoices();

    // Subscription management
    bool process_monthly_subscription_charges();
    bool charge_subscription_fee(const std::string& customer_id);

private:
    std::string generate_billing_record_id();
    std::string generate_invoice_id();
    
    std::vector<InvoiceItem> collect_usage_charges(
        const std::string& customer_id,
        std::chrono::system_clock::time_point from_date,
        std::chrono::system_clock::time_point to_date);
        
    std::vector<InvoiceItem> collect_subscription_charges(
        const std::string& customer_id,
        std::chrono::system_clock::time_point from_date,
        std::chrono::system_clock::time_point to_date);

    double calculate_tax(double amount);
    
    bool validate_customer_credit_limit(const std::string& customer_id, double amount);
    bool validate_payment_amount(double amount);
};

} // namespace oss_bss::domain::services
