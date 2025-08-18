#pragma once

#include "../entities/session.hpp"
#include <vector>
#include <memory>
#include <optional>

namespace oss_bss::domain::repositories {

class SessionRepository {
public:
    virtual ~SessionRepository() = default;

    // CRUD operations
    virtual std::string save(const entities::Session& session) = 0;
    virtual std::optional<entities::Session> find_by_id(const std::string& session_id) = 0;
    virtual std::vector<std::shared_ptr<entities::Session>> find_all() = 0;
    virtual bool update(const entities::Session& session) = 0;
    virtual bool delete_by_id(const std::string& session_id) = 0;

    // Query methods
    virtual std::vector<std::shared_ptr<entities::Session>> find_by_customer_id(const std::string& customer_id) = 0;
    virtual std::vector<std::shared_ptr<entities::Session>> find_by_msisdn(const std::string& msisdn) = 0;
    virtual std::vector<std::shared_ptr<entities::Session>> find_by_status(entities::SessionStatus status) = 0;
    virtual std::vector<std::shared_ptr<entities::Session>> find_active_sessions() = 0;
    virtual std::vector<std::shared_ptr<entities::Session>> find_unrated_sessions() = 0;
    virtual std::vector<std::shared_ptr<entities::Session>> find_sessions_in_period(
        std::chrono::system_clock::time_point from,
        std::chrono::system_clock::time_point to) = 0;

    // Protocol-specific queries
    virtual std::vector<std::shared_ptr<entities::Session>> find_by_protocol(entities::ProtocolType protocol) = 0;
    virtual std::vector<std::shared_ptr<entities::Session>> find_by_nas_ip(const std::string& nas_ip) = 0;

    // Bulk operations
    virtual size_t bulk_insert(const std::vector<entities::Session>& sessions) = 0;
    virtual size_t bulk_update(const std::vector<entities::Session>& sessions) = 0;
    virtual size_t bulk_mark_as_rated(const std::vector<std::string>& session_ids) = 0;
    virtual size_t bulk_delete_old_sessions(std::chrono::system_clock::time_point before_date) = 0;

    // Statistics and analytics
    virtual size_t count_total() = 0;
    virtual size_t count_by_status(entities::SessionStatus status) = 0;
    virtual size_t count_active_sessions() = 0;
    virtual uint64_t sum_total_bytes_in_period(
        std::chrono::system_clock::time_point from,
        std::chrono::system_clock::time_point to) = 0;
    virtual std::map<entities::SessionStatus, size_t> count_by_status_breakdown() = 0;
    virtual std::map<std::string, size_t> count_by_customer_top_users(size_t limit = 10) = 0;
};

} // namespace oss_bss::domain::repositories
