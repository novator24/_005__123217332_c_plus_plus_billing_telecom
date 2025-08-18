#include "billing_service.hpp"
#include <stdexcept>
#include <algorithm>
#include <numeric>
#include <uuid/uuid.h>

namespace oss_bss::domain::services {

BillingService::BillingService(std::shared_ptr<repositories::CustomerRepository> customer_repo,
                               std::shared_ptr<repositories::SessionRepository> session_repo,
                               std::shared_ptr<RatingService> rating_service,
                               BillingCycle cycle,
                               double tax_rate)
    : customer_repository_(customer_repo)
    , session_repository_(session_repo)
    , rating_service_(rating_service)
    , billing_cycle_(cycle)
    , tax_rate_(tax_rate) {
    
    if (!customer_repo || !session_repo || !rating_service) {
        throw std::invalid_argument("All dependencies must be provided");
    }
    
    if (tax_rate < 0.0 || tax_rate > 1.0) {
        throw std::invalid_argument("Tax rate must be between 0.0 and 1.0");
    }
}

bool BillingService::process_real_time_charge(const std::string& customer_id,
                                            double amount,
                                            const std::string& description) {
    if (amount <= 0) {
        return false;
    }
    
    auto customer_opt = customer_repository_->find_by_id(customer_id);
    if (!customer_opt) {
        return false;
    }
    
    auto customer = customer_opt.value();
    if (!customer.is_active()) {
        return false;
    }
    
    // For prepaid customers, check balance and deduct
    if (!customer.has_sufficient_balance(amount)) {
        return false;
    }
    
    if (customer.deduct_credit(amount)) {
        customer_repository_->update(customer);
        return true;
    }
    
    return false;
}

std::vector<BillingRecord> BillingService::process_usage_charges(
    const std::vector<entities::Session>& sessions) {
    
    std::vector<BillingRecord> billing_records;
    
    for (const auto& session : sessions) {
        if (session.is_rated()) {
            continue; // Skip already rated sessions
        }
        
        auto rating_result = rating_service_->rate_session(session);
        if (rating_result.success && rating_result.charge_amount > 0) {
            BillingRecord record;
            record.record_id = generate_billing_record_id();
            record.customer_id = session.customer_id();
            record.description = "Data usage - " + rating_result.description;
            record.amount = rating_result.charge_amount;
            record.billing_date = std::chrono::system_clock::now();
            record.session_id = session.session_id();
            record.rating_rule_id = rating_result.rule_id;
            record.is_processed = false;
            
            billing_records.push_back(record);
        }
    }
    
    return billing_records;
}

Invoice BillingService::generate_invoice(const std::string& customer_id,
                                        std::chrono::system_clock::time_point from_date,
                                        std::chrono::system_clock::time_point to_date) {
    
    auto customer_opt = customer_repository_->find_by_id(customer_id);
    if (!customer_opt) {
        throw std::runtime_error("Customer not found: " + customer_id);
    }
    
    Invoice invoice;
    invoice.invoice_id = generate_invoice_id();
    invoice.customer_id = customer_id;
    invoice.invoice_date = std::chrono::system_clock::now();
    invoice.due_date = invoice.invoice_date + std::chrono::hours(24 * 30); // 30 days
    invoice.is_paid = false;
    
    // Collect usage charges
    auto usage_items = collect_usage_charges(customer_id, from_date, to_date);
    invoice.items.insert(invoice.items.end(), usage_items.begin(), usage_items.end());
    
    // Collect subscription charges
    auto subscription_items = collect_subscription_charges(customer_id, from_date, to_date);
    invoice.items.insert(invoice.items.end(), subscription_items.begin(), subscription_items.end());
    
    // Calculate totals
    invoice.subtotal = std::accumulate(invoice.items.begin(), invoice.items.end(), 0.0,
                                     [](double sum, const InvoiceItem& item) {
                                         return sum + item.amount;
                                     });
    
    invoice.tax_amount = calculate_tax(invoice.subtotal);
    invoice.total_amount = invoice.subtotal + invoice.tax_amount;
    
    return invoice;
}

std::vector<Invoice> BillingService::generate_monthly_invoices(
    std::chrono::system_clock::time_point billing_date) {
    
    std::vector<Invoice> invoices;
    auto customers = customer_repository_->find_active_customers();
    
    // Calculate billing period (previous month)
    auto from_date = billing_date - std::chrono::hours(24 * 30);
    auto to_date = billing_date;
    
    for (const auto& customer : customers) {
        try {
            auto invoice = generate_invoice(customer->customer_id(), from_date, to_date);
            if (invoice.total_amount > 0) {
                invoices.push_back(invoice);
            }
        } catch (const std::exception& e) {
            // Log error but continue with other customers
            continue;
        }
    }
    
    return invoices;
}

bool BillingService::process_payment(const std::string& customer_id,
                                   double amount,
                                   const std::string& payment_method) {
    if (!validate_payment_amount(amount)) {
        return false;
    }
    
    auto customer_opt = customer_repository_->find_by_id(customer_id);
    if (!customer_opt) {
        return false;
    }
    
    auto customer = customer_opt.value();
    customer.add_credit(amount);
    
    return customer_repository_->update(customer);
}

bool BillingService::process_invoice_payment(const std::string& invoice_id,
                                           double amount) {
    // In a real implementation, this would update the invoice status
    // and apply the payment to the customer's account
    return validate_payment_amount(amount);
}

bool BillingService::add_credit(const std::string& customer_id, double amount) {
    if (amount <= 0) {
        return false;
    }
    
    auto customer_opt = customer_repository_->find_by_id(customer_id);
    if (!customer_opt) {
        return false;
    }
    
    auto customer = customer_opt.value();
    customer.add_credit(amount);
    
    return customer_repository_->update(customer);
}

bool BillingService::deduct_credit(const std::string& customer_id, double amount) {
    if (amount <= 0) {
        return false;
    }
    
    auto customer_opt = customer_repository_->find_by_id(customer_id);
    if (!customer_opt) {
        return false;
    }
    
    auto customer = customer_opt.value();
    if (customer.deduct_credit(amount)) {
        return customer_repository_->update(customer);
    }
    
    return false;
}

double BillingService::get_account_balance(const std::string& customer_id) {
    auto customer_opt = customer_repository_->find_by_id(customer_id);
    if (!customer_opt) {
        return 0.0;
    }
    
    return customer_opt.value().account_balance();
}

std::vector<BillingRecord> BillingService::run_billing_cycle() {
    std::vector<BillingRecord> all_records;
    
    // Get all unrated sessions
    auto sessions = session_repository_->find_unrated_sessions();
    
    // Process usage charges
    auto usage_records = process_usage_charges(sessions);
    all_records.insert(all_records.end(), usage_records.begin(), usage_records.end());
    
    // Process monthly subscription charges if it's the right time
    if (billing_cycle_ == BillingCycle::MONTHLY) {
        process_monthly_subscription_charges();
    }
    
    return all_records;
}

std::vector<BillingRecord> BillingService::run_billing_for_customer(const std::string& customer_id) {
    auto sessions = session_repository_->find_by_customer_id(customer_id);
    
    // Filter unrated sessions
    std::vector<entities::Session> unrated_sessions;
    for (const auto& session_ptr : sessions) {
        if (!session_ptr->is_rated()) {
            unrated_sessions.push_back(*session_ptr);
        }
    }
    
    return process_usage_charges(unrated_sessions);
}

bool BillingService::process_monthly_subscription_charges() {
    auto customers = customer_repository_->find_active_customers();
    bool all_success = true;
    
    for (const auto& customer : customers) {
        if (!charge_subscription_fee(customer->customer_id())) {
            all_success = false;
        }
    }
    
    return all_success;
}

bool BillingService::charge_subscription_fee(const std::string& customer_id) {
    auto customer_opt = customer_repository_->find_by_id(customer_id);
    if (!customer_opt) {
        return false;
    }
    
    auto customer = customer_opt.value();
    if (!customer.is_active() || !customer.current_plan()) {
        return false;
    }
    
    double monthly_fee = customer.calculate_monthly_charges();
    if (monthly_fee <= 0) {
        return true; // No charge required
    }
    
    // For postpaid, add to invoice; for prepaid, deduct from balance
    return process_real_time_charge(customer_id, monthly_fee, "Monthly subscription fee");
}

std::string BillingService::generate_billing_record_id() {
    uuid_t uuid;
    uuid_generate(uuid);
    
    char uuid_str[37];
    uuid_unparse(uuid, uuid_str);
    
    return "BR-" + std::string(uuid_str);
}

std::string BillingService::generate_invoice_id() {
    uuid_t uuid;
    uuid_generate(uuid);
    
    char uuid_str[37];
    uuid_unparse(uuid, uuid_str);
    
    return "INV-" + std::string(uuid_str);
}

std::vector<InvoiceItem> BillingService::collect_usage_charges(
    const std::string& customer_id,
    std::chrono::system_clock::time_point from_date,
    std::chrono::system_clock::time_point to_date) {
    
    std::vector<InvoiceItem> items;
    
    auto sessions = session_repository_->find_sessions_in_period(from_date, to_date);
    
    // Filter sessions for this customer
    std::vector<entities::Session> customer_sessions;
    for (const auto& session_ptr : sessions) {
        if (session_ptr->customer_id() == customer_id) {
            customer_sessions.push_back(*session_ptr);
        }
    }
    
    // Rate sessions and create invoice items
    for (const auto& session : customer_sessions) {
        auto rating_result = rating_service_->rate_session(session);
        if (rating_result.success && rating_result.charge_amount > 0) {
            InvoiceItem item;
            item.description = "Data usage - " + rating_result.description;
            item.amount = rating_result.charge_amount;
            item.quantity = 1;
            item.unit_price = rating_result.charge_amount;
            item.category = "Usage";
            
            items.push_back(item);
        }
    }
    
    return items;
}

std::vector<InvoiceItem> BillingService::collect_subscription_charges(
    const std::string& customer_id,
    std::chrono::system_clock::time_point from_date,
    std::chrono::system_clock::time_point to_date) {
    
    std::vector<InvoiceItem> items;
    
    auto customer_opt = customer_repository_->find_by_id(customer_id);
    if (!customer_opt || !customer_opt.value().current_plan()) {
        return items;
    }
    
    const auto& plan = customer_opt.value().current_plan();
    
    InvoiceItem item;
    item.description = "Monthly subscription - " + plan->name;
    item.amount = plan->monthly_fee;
    item.quantity = 1;
    item.unit_price = plan->monthly_fee;
    item.category = "Subscription";
    
    items.push_back(item);
    return items;
}

double BillingService::calculate_tax(double amount) {
    return amount * tax_rate_;
}

bool BillingService::validate_payment_amount(double amount) {
    return amount > 0 && amount <= 999999.99; // Reasonable upper limit
}

} // namespace oss_bss::domain::services
