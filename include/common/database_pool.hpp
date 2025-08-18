#pragma once

#include "common/types.hpp"
#include "common/logger.hpp"
#include "common/metrics.hpp"
#include <pqxx/pqxx>
#include <memory>
#include <queue>
#include <mutex>
#include <condition_variable>
#include <future>
#include <atomic>
#include <chrono>

namespace ossbs::common {

// Wrapper для PostgreSQL соединения
class DatabaseConnection {
public:
    explicit DatabaseConnection(std::unique_ptr<pqxx::connection> conn);
    ~DatabaseConnection();
    
    // Выполнение запросов
    pqxx::result execute(const std::string& query);
    pqxx::result execute(const std::string& query, const std::vector<std::string>& params);
    
    // Транзакции
    template<typename Func>
    auto transaction(Func&& func) -> decltype(func(std::declval<pqxx::work&>()));
    
    // Подготовленные запросы
    void prepare(const std::string& name, const std::string& query);
    pqxx::result execute_prepared(const std::string& name, 
                                 const std::vector<std::string>& params = {});
    
    // Состояние соединения
    bool is_open() const;
    void reset();
    
    // Статистика
    size_t get_queries_executed() const;
    std::chrono::milliseconds get_total_query_time() const;
    
private:
    std::unique_ptr<pqxx::connection> connection_;
    std::atomic<size_t> queries_executed_{0};
    std::atomic<int64_t> total_query_time_ms_{0};
    mutable std::mutex mutex_;
    
    void update_stats(std::chrono::high_resolution_clock::time_point start_time);
};

// Connection Pool для PostgreSQL
class DatabasePool {
public:
    explicit DatabasePool(const DatabaseConfig& config);
    ~DatabasePool();
    
    // Инициализация пула
    void initialize();
    void shutdown();
    
    // Получение соединения
    std::shared_ptr<DatabaseConnection> get_connection(
        std::chrono::milliseconds timeout = std::chrono::milliseconds(5000));
    
    std::future<std::shared_ptr<DatabaseConnection>> get_connection_async();
    
    // Возврат соединения в пул
    void return_connection(std::shared_ptr<DatabaseConnection> conn);
    
    // Статистика пула
    size_t total_connections() const;
    size_t active_connections() const;
    size_t idle_connections() const;
    size_t pending_requests() const;
    
    // Проверка здоровья
    bool health_check();
    
    // Управление пулом
    void expand_pool(size_t additional_connections);
    void shrink_pool(size_t connections_to_remove);
    
private:
    struct PooledConnection {
        std::shared_ptr<DatabaseConnection> connection;
        std::chrono::system_clock::time_point last_used;
        bool in_use;
        
        PooledConnection(std::shared_ptr<DatabaseConnection> conn)
            : connection(std::move(conn)), last_used(std::chrono::system_clock::now()), in_use(false) {}
    };
    
    DatabaseConfig config_;
    std::vector<std::unique_ptr<PooledConnection>> connections_;
    std::queue<std::promise<std::shared_ptr<DatabaseConnection>>> pending_requests_;
    
    mutable std::mutex pool_mutex_;
    std::condition_variable pool_cv_;
    std::atomic<bool> initialized_{false};
    std::atomic<bool> shutdown_requested_{false};
    
    // Фоновые задачи
    std::thread maintenance_thread_;
    std::atomic<bool> maintenance_running_{false};
    
    // Метрики
    std::shared_ptr<Gauge> total_connections_metric_;
    std::shared_ptr<Gauge> active_connections_metric_;
    std::shared_ptr<Gauge> idle_connections_metric_;
    std::shared_ptr<Counter> connection_requests_;
    std::shared_ptr<Counter> connection_timeouts_;
    std::shared_ptr<Histogram> connection_wait_time_;
    
    std::shared_ptr<DatabaseConnection> create_connection();
    bool is_connection_valid(const std::shared_ptr<DatabaseConnection>& conn);
    void maintenance_worker();
    void cleanup_expired_connections();
    void fulfill_pending_request(std::shared_ptr<DatabaseConnection> conn);
    void update_metrics();
};

// Repository базовый класс
template<typename Entity>
class Repository {
public:
    explicit Repository(std::shared_ptr<DatabasePool> pool) : pool_(std::move(pool)) {}
    virtual ~Repository() = default;
    
    // CRUD операции
    virtual std::future<bool> save(const Entity& entity) = 0;
    virtual std::future<std::optional<Entity>> find_by_id(const std::string& id) = 0;
    virtual std::future<std::vector<Entity>> find_all() = 0;
    virtual std::future<bool> update(const Entity& entity) = 0;
    virtual std::future<bool> remove(const std::string& id) = 0;
    
    // Пагинация
    virtual std::future<std::vector<Entity>> find_paginated(size_t offset, size_t limit) = 0;
    virtual std::future<size_t> count() = 0;
    
protected:
    std::shared_ptr<DatabasePool> pool_;
    
    // Утилиты для наследников
    std::future<pqxx::result> execute_query(const std::string& query,
                                           const std::vector<std::string>& params = {});
    
    template<typename Func>
    auto with_connection(Func&& func) -> std::future<decltype(func(std::declval<DatabaseConnection&>()))>;
};

// Специализированные репозитории
class TariffRepository : public Repository<TariffPlan> {
public:
    explicit TariffRepository(std::shared_ptr<DatabasePool> pool);
    
    std::future<bool> save(const TariffPlan& tariff) override;
    std::future<std::optional<TariffPlan>> find_by_id(const std::string& id) override;
    std::future<std::vector<TariffPlan>> find_all() override;
    std::future<bool> update(const TariffPlan& tariff) override;
    std::future<bool> remove(const std::string& id) override;
    std::future<std::vector<TariffPlan>> find_paginated(size_t offset, size_t limit) override;
    std::future<size_t> count() override;
    
    // Специфичные методы
    std::future<std::vector<TariffPlan>> find_active_tariffs();
    std::future<std::optional<TariffPlan>> find_by_account_id(const std::string& account_id);
    std::future<bool> activate_tariff(const std::string& tariff_id);
    std::future<bool> deactivate_tariff(const std::string& tariff_id);
    
private:
    void setup_prepared_statements();
    TariffPlan row_to_tariff(const pqxx::row& row);
    std::vector<std::string> tariff_to_params(const TariffPlan& tariff);
};

class AccountRepository : public Repository<AccountInfo> {
public:
    explicit AccountRepository(std::shared_ptr<DatabasePool> pool);
    
    std::future<bool> save(const AccountInfo& account) override;
    std::future<std::optional<AccountInfo>> find_by_id(const std::string& id) override;
    std::future<std::vector<AccountInfo>> find_all() override;
    std::future<bool> update(const AccountInfo& account) override;
    std::future<bool> remove(const std::string& id) override;
    std::future<std::vector<AccountInfo>> find_paginated(size_t offset, size_t limit) override;
    std::future<size_t> count() override;
    
    // Специфичные методы
    std::future<std::optional<AccountInfo>> find_by_user_id(const std::string& user_id);
    std::future<bool> update_balance(const std::string& account_id, Money new_balance);
    std::future<bool> add_balance(const std::string& account_id, Money amount);
    std::future<bool> subtract_balance(const std::string& account_id, Money amount);
    std::future<std::vector<AccountInfo>> find_by_tariff_plan(const std::string& tariff_plan_id);
    std::future<std::vector<AccountInfo>> find_low_balance_accounts(Money threshold);
    
private:
    void setup_prepared_statements();
    AccountInfo row_to_account(const pqxx::row& row);
    std::vector<std::string> account_to_params(const AccountInfo& account);
};

class UsageEventRepository : public Repository<UsageEvent> {
public:
    explicit UsageEventRepository(std::shared_ptr<DatabasePool> pool);
    
    std::future<bool> save(const UsageEvent& event) override;
    std::future<std::optional<UsageEvent>> find_by_id(const std::string& id) override;
    std::future<std::vector<UsageEvent>> find_all() override;
    std::future<bool> update(const UsageEvent& event) override;
    std::future<bool> remove(const std::string& id) override;
    std::future<std::vector<UsageEvent>> find_paginated(size_t offset, size_t limit) override;
    std::future<size_t> count() override;
    
    // Специфичные методы
    std::future<std::vector<UsageEvent>> find_by_account_id(const std::string& account_id,
                                                          const Timestamp& from,
                                                          const Timestamp& to);
    std::future<std::vector<UsageEvent>> find_by_session_id(const std::string& session_id);
    std::future<std::vector<UsageEvent>> find_pending_events();
    std::future<bool> update_status(const std::string& session_id, ProcessingStatus status);
    std::future<Money> calculate_total_charges(const std::string& account_id,
                                              const Timestamp& from,
                                              const Timestamp& to);
    
private:
    void setup_prepared_statements();
    UsageEvent row_to_usage_event(const pqxx::row& row);
    std::vector<std::string> usage_event_to_params(const UsageEvent& event);
};

// Миграции базы данных
class DatabaseMigrator {
public:
    explicit DatabaseMigrator(std::shared_ptr<DatabasePool> pool);
    
    // Выполнение миграций
    bool migrate_to_latest();
    bool migrate_to_version(int target_version);
    bool rollback_to_version(int target_version);
    
    // Информация о миграциях
    int get_current_version();
    std::vector<int> get_available_migrations();
    std::vector<int> get_pending_migrations();
    
    // Управление миграциями
    bool create_migration_table();
    bool add_migration_record(int version, const std::string& name);
    bool remove_migration_record(int version);
    
private:
    std::shared_ptr<DatabasePool> pool_;
    
    struct Migration {
        int version;
        std::string name;
        std::string up_sql;
        std::string down_sql;
    };
    
    std::vector<Migration> load_migrations();
    bool execute_migration(const Migration& migration, bool up);
    bool is_migration_applied(int version);
};

// Фабрика для создания репозиториев
class RepositoryFactory {
public:
    explicit RepositoryFactory(std::shared_ptr<DatabasePool> pool);
    
    std::shared_ptr<TariffRepository> create_tariff_repository();
    std::shared_ptr<AccountRepository> create_account_repository();
    std::shared_ptr<UsageEventRepository> create_usage_event_repository();
    
private:
    std::shared_ptr<DatabasePool> pool_;
};

// Template implementations
template<typename Func>
auto DatabaseConnection::transaction(Func&& func) -> decltype(func(std::declval<pqxx::work&>())) {
    std::lock_guard<std::mutex> lock(mutex_);
    auto start_time = std::chrono::high_resolution_clock::now();
    
    try {
        pqxx::work txn(*connection_);
        auto result = func(txn);
        txn.commit();
        
        update_stats(start_time);
        return result;
    } catch (...) {
        update_stats(start_time);
        throw;
    }
}

template<typename Entity>
std::future<pqxx::result> Repository<Entity>::execute_query(const std::string& query,
                                                           const std::vector<std::string>& params) {
    auto promise = std::make_shared<std::promise<pqxx::result>>();
    auto future = promise->get_future();
    
    auto conn_future = pool_->get_connection_async();
    
    std::thread([promise, query, params, conn_future = std::move(conn_future)]() mutable {
        try {
            auto conn = conn_future.get();
            auto result = conn->execute(query, params);
            promise->set_value(result);
        } catch (...) {
            promise->set_exception(std::current_exception());
        }
    }).detach();
    
    return future;
}

template<typename Entity>
template<typename Func>
auto Repository<Entity>::with_connection(Func&& func) -> std::future<decltype(func(std::declval<DatabaseConnection&>()))> {
    using ReturnType = decltype(func(std::declval<DatabaseConnection&>()));
    
    auto promise = std::make_shared<std::promise<ReturnType>>();
    auto future = promise->get_future();
    
    auto conn_future = pool_->get_connection_async();
    
    std::thread([promise, func = std::forward<Func>(func), conn_future = std::move(conn_future)]() mutable {
        try {
            auto conn = conn_future.get();
            
            if constexpr (std::is_void_v<ReturnType>) {
                func(*conn);
                promise->set_value();
            } else {
                auto result = func(*conn);
                promise->set_value(std::move(result));
            }
        } catch (...) {
            promise->set_exception(std::current_exception());
        }
    }).detach();
    
    return future;
}

} // namespace ossbs::common
