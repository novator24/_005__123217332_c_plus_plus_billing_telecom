#pragma once

#include <string>
#include <memory>
#include <vector>
#include <map>
#include <libpq-fe.h>
#include <mutex>
#include <condition_variable>
#include <queue>
#include <thread>
#include <atomic>

namespace oss_bss::infrastructure::database {

struct QueryResult {
    std::vector<std::map<std::string, std::string>> rows;
    int affected_rows = 0;
    bool success = false;
    std::string error_message;
    std::string query;
    std::chrono::milliseconds execution_time{0};
};

struct ConnectionParams {
    std::string host;
    int port;
    std::string database;
    std::string user;
    std::string password;
    int min_connections = 5;
    int max_connections = 20;
    int connection_timeout_seconds = 30;
    int query_timeout_seconds = 60;
    bool enable_ssl = false;
    std::string ssl_mode = "prefer";
};

// Connection wrapper for RAII management
class PostgreSQLConnection {
private:
    PGconn* connection_;
    ConnectionParams params_;
    std::mutex connection_mutex_;
    std::atomic<bool> connected_{false};
    std::atomic<bool> in_transaction_{false};

public:
    PostgreSQLConnection(const std::string& host, int port, 
                        const std::string& database, 
                        const std::string& user, 
                        const std::string& password);
    
    explicit PostgreSQLConnection(const ConnectionParams& params);
    ~PostgreSQLConnection();

    // Connection management
    bool connect();
    void disconnect();
    bool is_connected() const { return connected_; }
    bool reconnect();
    
    // Query execution
    QueryResult execute_query(const std::string& query);
    QueryResult execute_prepared(const std::string& name, 
                                const std::vector<std::string>& params);
    
    // Prepared statements
    bool prepare_statement(const std::string& name, const std::string& query);
    bool deallocate_statement(const std::string& name);
    
    // Transaction management
    bool begin_transaction();
    bool commit_transaction();
    bool rollback_transaction();
    bool is_in_transaction() const { return in_transaction_; }
    
    // Utility methods
    std::string escape_string(const std::string& input);
    std::string escape_identifier(const std::string& identifier);
    
    // Connection information
    std::string get_connection_info() const;
    std::string get_server_version() const;
    int get_backend_pid() const;
    
    // Health check
    bool ping();
    
private:
    bool setup_connection();
    void cleanup_connection();
    QueryResult process_result(PGresult* result, const std::string& query);
    std::string get_error_message() const;
    bool check_connection_status();
};

// Connection pool for high-performance applications
class PostgreSQLConnectionPool {
private:
    ConnectionParams params_;
    std::queue<std::unique_ptr<PostgreSQLConnection>> available_connections_;
    std::vector<std::unique_ptr<PostgreSQLConnection>> all_connections_;
    std::mutex pool_mutex_;
    std::condition_variable pool_condition_;
    std::atomic<int> active_connections_{0};
    std::atomic<bool> shutdown_{false};
    
    // Statistics
    std::atomic<uint64_t> total_requests_{0};
    std::atomic<uint64_t> successful_requests_{0};
    std::atomic<uint64_t> failed_requests_{0};
    std::atomic<uint64_t> pool_hits_{0};
    std::atomic<uint64_t> pool_misses_{0};
    
    // Monitoring thread
    std::thread monitoring_thread_;
    std::atomic<bool> monitoring_enabled_{true};

public:
    explicit PostgreSQLConnectionPool(const ConnectionParams& params);
    ~PostgreSQLConnectionPool();

    // Pool management
    bool initialize();
    void shutdown();
    
    // Connection borrowing/returning
    std::unique_ptr<PostgreSQLConnection> get_connection(
        std::chrono::milliseconds timeout = std::chrono::milliseconds(5000));
    void return_connection(std::unique_ptr<PostgreSQLConnection> connection);
    
    // Pool statistics
    struct PoolStats {
        int total_connections;
        int available_connections;
        int active_connections;
        uint64_t total_requests;
        uint64_t successful_requests;
        uint64_t failed_requests;
        uint64_t pool_hits;
        uint64_t pool_misses;
        double hit_ratio;
    };
    
    PoolStats get_statistics() const;
    void reset_statistics();
    
    // Health management
    void health_check();
    void remove_dead_connections();
    
private:
    bool create_connection();
    void monitor_connections();
    bool validate_connection(PostgreSQLConnection* conn);
};

// RAII connection guard for automatic return to pool
class ConnectionGuard {
private:
    std::unique_ptr<PostgreSQLConnection> connection_;
    PostgreSQLConnectionPool* pool_;
    bool released_ = false;

public:
    ConnectionGuard(std::unique_ptr<PostgreSQLConnection> conn, 
                   PostgreSQLConnectionPool* pool)
        : connection_(std::move(conn)), pool_(pool) {}
    
    ~ConnectionGuard() {
        if (!released_ && connection_ && pool_) {
            pool_->return_connection(std::move(connection_));
        }
    }
    
    PostgreSQLConnection* operator->() { return connection_.get(); }
    PostgreSQLConnection& operator*() { return *connection_; }
    PostgreSQLConnection* get() { return connection_.get(); }
    
    // Manual release
    std::unique_ptr<PostgreSQLConnection> release() {
        released_ = true;
        return std::move(connection_);
    }
    
    bool is_valid() const { return connection_ != nullptr; }
};

// Asynchronous query executor for high-throughput scenarios
class AsyncQueryExecutor {
private:
    PostgreSQLConnectionPool* pool_;
    std::vector<std::thread> worker_threads_;
    std::queue<std::function<void()>> task_queue_;
    std::mutex queue_mutex_;
    std::condition_variable queue_condition_;
    std::atomic<bool> running_{false};
    size_t thread_count_;

public:
    explicit AsyncQueryExecutor(PostgreSQLConnectionPool* pool, 
                               size_t thread_count = std::thread::hardware_concurrency());
    ~AsyncQueryExecutor();

    void start();
    void stop();
    
    // Async query execution
    std::future<QueryResult> execute_async(const std::string& query);
    std::future<QueryResult> execute_prepared_async(const std::string& name, 
                                                   const std::vector<std::string>& params);
    
    // Batch operations
    std::future<std::vector<QueryResult>> execute_batch_async(
        const std::vector<std::string>& queries);

private:
    void worker_loop();
};

// Database migration helper
class DatabaseMigrator {
private:
    PostgreSQLConnection* connection_;
    std::string migration_table_;

public:
    explicit DatabaseMigrator(PostgreSQLConnection* connection, 
                             const std::string& migration_table = "schema_migrations");

    struct Migration {
        std::string version;
        std::string description;
        std::string up_sql;
        std::string down_sql;
        std::chrono::system_clock::time_point created_at;
    };

    bool initialize_migration_table();
    bool apply_migration(const Migration& migration);
    bool rollback_migration(const std::string& version);
    std::vector<std::string> get_applied_migrations();
    bool is_migration_applied(const std::string& version);
    
    // Bulk migration operations
    bool apply_migrations_from_directory(const std::string& directory);
    bool rollback_to_version(const std::string& version);
};

} // namespace oss_bss::infrastructure::database
