#pragma once

#include "common/types.hpp"
#include "common/logger.hpp"
#include "common/metrics.hpp"
#include <thread>
#include <vector>
#include <queue>
#include <memory>
#include <future>
#include <condition_variable>
#include <atomic>
#include <functional>

namespace ossbs::common {

// Конфигурация Thread Pool
struct ThreadPoolConfig {
    size_t min_threads = std::thread::hardware_concurrency();
    size_t max_threads = std::thread::hardware_concurrency() * 2;
    size_t queue_capacity = 10000;
    std::chrono::milliseconds keep_alive_time = std::chrono::milliseconds(60000);
    std::chrono::milliseconds task_timeout = std::chrono::milliseconds(30000);
    bool prestart_core_threads = true;
    std::string thread_name_prefix = "worker";
};

// Приоритеты задач
enum class TaskPriority {
    LOW = 0,
    NORMAL = 1,
    HIGH = 2,
    URGENT = 3
};

// Базовая задача
class Task {
public:
    explicit Task(TaskPriority priority = TaskPriority::NORMAL) 
        : priority_(priority), submit_time_(std::chrono::steady_clock::now()) {}
    
    virtual ~Task() = default;
    virtual void execute() = 0;
    
    TaskPriority get_priority() const { return priority_; }
    std::chrono::steady_clock::time_point get_submit_time() const { return submit_time_; }
    
    // Для сортировки по приоритету
    bool operator<(const Task& other) const {
        if (priority_ != other.priority_) {
            return priority_ < other.priority_;
        }
        return submit_time_ > other.submit_time_; // FIFO для одного приоритета
    }
    
private:
    TaskPriority priority_;
    std::chrono::steady_clock::time_point submit_time_;
};

// Шаблонная задача для функций
template<typename Func>
class FunctionTask : public Task {
public:
    explicit FunctionTask(Func&& func, TaskPriority priority = TaskPriority::NORMAL)
        : Task(priority), func_(std::forward<Func>(func)) {}
    
    void execute() override {
        func_();
    }
    
private:
    Func func_;
};

// Thread Pool с приоритетной очередью и автоскейлингом
class ThreadPool {
public:
    explicit ThreadPool(const ThreadPoolConfig& config = {});
    ~ThreadPool();
    
    // Инициализация и остановка
    void start();
    void shutdown(bool wait_for_completion = true);
    bool is_shutdown() const;
    
    // Отправка задач
    template<typename Func, typename... Args>
    auto submit(Func&& func, Args&&... args) -> std::future<decltype(func(args...))>;
    
    template<typename Func, typename... Args>
    auto submit_with_priority(TaskPriority priority, Func&& func, Args&&... args) 
        -> std::future<decltype(func(args...))>;
    
    // Отправка задач с таймаутом
    template<typename Func, typename... Args>
    auto submit_with_timeout(std::chrono::milliseconds timeout, Func&& func, Args&&... args) 
        -> std::future<decltype(func(args...))>;
    
    // Batch обработка
    template<typename Iterator, typename Func>
    auto submit_batch(Iterator begin, Iterator end, Func&& func) 
        -> std::vector<std::future<decltype(func(*begin))>>;
    
    // Статистика
    size_t get_thread_count() const;
    size_t get_active_thread_count() const;
    size_t get_queue_size() const;
    size_t get_completed_task_count() const;
    size_t get_rejected_task_count() const;
    double get_average_execution_time() const;
    
    // Управление размером пула
    void set_core_pool_size(size_t size);
    void set_maximum_pool_size(size_t size);
    size_t get_core_pool_size() const;
    size_t get_maximum_pool_size() const;
    
    // Предварительный запуск потоков
    void prestart_all_core_threads();
    
private:
    ThreadPoolConfig config_;
    
    std::vector<std::thread> threads_;
    std::priority_queue<std::unique_ptr<Task>> task_queue_;
    
    mutable std::mutex queue_mutex_;
    std::condition_variable queue_cv_;
    std::condition_variable shutdown_cv_;
    
    std::atomic<bool> shutdown_requested_{false};
    std::atomic<bool> running_{false};
    std::atomic<size_t> active_threads_{0};
    std::atomic<size_t> completed_tasks_{0};
    std::atomic<size_t> rejected_tasks_{0};
    std::atomic<double> total_execution_time_ms_{0.0};
    
    // Метрики
    std::shared_ptr<Gauge> thread_count_metric_;
    std::shared_ptr<Gauge> active_threads_metric_;
    std::shared_ptr<Gauge> queue_size_metric_;
    std::shared_ptr<Counter> completed_tasks_metric_;
    std::shared_ptr<Counter> rejected_tasks_metric_;
    std::shared_ptr<Histogram> task_execution_time_;
    std::shared_ptr<Histogram> task_queue_time_;
    
    void worker_thread(size_t thread_id);
    bool try_add_worker();
    void remove_worker();
    void update_metrics();
    bool should_scale_up() const;
    bool should_scale_down() const;
    void auto_scale();
    
    template<typename Func>
    void submit_task(std::unique_ptr<Task> task);
};

// Work-Stealing Thread Pool для балансировки нагрузки
class WorkStealingThreadPool {
public:
    explicit WorkStealingThreadPool(size_t thread_count = std::thread::hardware_concurrency());
    ~WorkStealingThreadPool();
    
    void start();
    void shutdown();
    
    template<typename Func, typename... Args>
    auto submit(Func&& func, Args&&... args) -> std::future<decltype(func(args...))>;
    
    // Parallel algorithms
    template<typename Iterator, typename Func>
    void parallel_for_each(Iterator begin, Iterator end, Func&& func);
    
    template<typename Iterator, typename Func, typename Reduce>
    auto parallel_reduce(Iterator begin, Iterator end, Func&& map_func, Reduce&& reduce_func)
        -> decltype(reduce_func(map_func(*begin), map_func(*begin)));
    
    size_t get_thread_count() const;
    size_t get_total_tasks_executed() const;
    
private:
    struct WorkerQueue {
        std::deque<std::function<void()>> queue;
        std::mutex mutex;
        
        bool try_push(std::function<void()> task);
        bool try_pop(std::function<void()>& task);
        bool try_steal(std::function<void()>& task);
    };
    
    std::vector<std::thread> threads_;
    std::vector<std::unique_ptr<WorkerQueue>> worker_queues_;
    std::atomic<bool> shutdown_requested_{false};
    std::atomic<size_t> total_tasks_executed_{0};
    
    thread_local static size_t current_thread_id_;
    
    void worker_thread(size_t thread_id);
    bool steal_task(size_t thief_id, std::function<void()>& task);
};

// Fork-Join Pool для рекурсивных задач
template<typename T>
class ForkJoinTask {
public:
    virtual ~ForkJoinTask() = default;
    virtual T compute() = 0;
    virtual bool should_fork() const = 0;
    virtual std::vector<std::unique_ptr<ForkJoinTask<T>>> fork() = 0;
    virtual T join(const std::vector<T>& results) = 0;
};

class ForkJoinPool {
public:
    explicit ForkJoinPool(size_t parallelism = std::thread::hardware_concurrency());
    ~ForkJoinPool();
    
    void start();
    void shutdown();
    
    template<typename T>
    std::future<T> submit(std::unique_ptr<ForkJoinTask<T>> task);
    
    template<typename T>
    T execute(std::unique_ptr<ForkJoinTask<T>> task);
    
private:
    WorkStealingThreadPool pool_;
    
    template<typename T>
    T execute_recursive(std::unique_ptr<ForkJoinTask<T>> task);
};

// Actor Model для message passing
class Actor {
public:
    explicit Actor(const std::string& name);
    virtual ~Actor();
    
    void start();
    void stop();
    
    template<typename Message>
    void send(Message&& message);
    
    template<typename Message>
    std::future<void> send_async(Message&& message);
    
    size_t get_mailbox_size() const;
    
protected:
    virtual void handle_message(const std::any& message) = 0;
    virtual void on_start() {}
    virtual void on_stop() {}
    
private:
    std::string name_;
    std::queue<std::any> mailbox_;
    std::mutex mailbox_mutex_;
    std::condition_variable mailbox_cv_;
    std::thread actor_thread_;
    std::atomic<bool> running_{false};
    std::atomic<bool> stop_requested_{false};
    
    void actor_loop();
};

// Producer-Consumer Pattern с множественными потребителями
template<typename T>
class ProducerConsumerQueue {
public:
    explicit ProducerConsumerQueue(size_t capacity = 1000);
    ~ProducerConsumerQueue();
    
    // Producer methods
    bool try_push(T&& item);
    bool try_push(const T& item);
    void push(T&& item);
    void push(const T& item);
    
    // Consumer methods
    bool try_pop(T& item);
    bool try_pop(T& item, std::chrono::milliseconds timeout);
    T pop();
    
    // Batch operations
    size_t push_batch(std::vector<T>&& items);
    size_t pop_batch(std::vector<T>& items, size_t max_items);
    
    // Status
    size_t size() const;
    size_t capacity() const;
    bool empty() const;
    bool full() const;
    
    void shutdown();
    
private:
    std::queue<T> queue_;
    size_t capacity_;
    mutable std::mutex mutex_;
    std::condition_variable producer_cv_;
    std::condition_variable consumer_cv_;
    std::atomic<bool> shutdown_requested_{false};
};

// Object Pool для переиспользования объектов
template<typename T>
class ObjectPool {
public:
    using Factory = std::function<std::unique_ptr<T>()>;
    using Validator = std::function<bool(const T&)>;
    using Resetter = std::function<void(T&)>;
    
    explicit ObjectPool(Factory factory, size_t initial_size = 10, size_t max_size = 100);
    
    void set_validator(Validator validator);
    void set_resetter(Resetter resetter);
    
    std::shared_ptr<T> acquire();
    std::shared_ptr<T> acquire(std::chrono::milliseconds timeout);
    
    void return_object(std::shared_ptr<T> obj);
    
    size_t size() const;
    size_t available() const;
    size_t in_use() const;
    
    void clear();
    void shrink_to_fit();
    
private:
    Factory factory_;
    Validator validator_;
    Resetter resetter_;
    
    std::queue<std::unique_ptr<T>> available_objects_;
    std::unordered_set<T*> in_use_objects_;
    size_t max_size_;
    
    mutable std::mutex mutex_;
    std::condition_variable available_cv_;
    
    std::shared_ptr<Counter> objects_created_;
    std::shared_ptr<Counter> objects_acquired_;
    std::shared_ptr<Counter> objects_returned_;
    std::shared_ptr<Gauge> objects_in_pool_;
    std::shared_ptr<Gauge> objects_in_use_;
};

// Memory Pool для оптимизации аллокации
template<typename T>
class MemoryPool {
public:
    explicit MemoryPool(size_t chunk_size = 1024);
    ~MemoryPool();
    
    T* allocate();
    void deallocate(T* ptr);
    
    size_t get_allocated_count() const;
    size_t get_deallocated_count() const;
    size_t get_chunk_count() const;
    
private:
    struct Chunk {
        std::unique_ptr<uint8_t[]> memory;
        std::vector<bool> used;
        size_t free_count;
        
        explicit Chunk(size_t size);
        T* allocate();
        bool deallocate(T* ptr);
        bool contains(T* ptr) const;
    };
    
    std::vector<std::unique_ptr<Chunk>> chunks_;
    size_t chunk_size_;
    size_t objects_per_chunk_;
    
    mutable std::mutex mutex_;
    std::atomic<size_t> allocated_count_{0};
    std::atomic<size_t> deallocated_count_{0};
    
    Chunk* find_chunk_for_allocation();
    Chunk* find_chunk_for_deallocation(T* ptr);
    void add_chunk();
};

// Lock-Free структуры данных
template<typename T>
class LockFreeQueue {
public:
    LockFreeQueue();
    ~LockFreeQueue();
    
    void push(T&& item);
    bool try_pop(T& item);
    
    bool empty() const;
    size_t size_estimate() const;
    
private:
    struct Node {
        std::atomic<T*> data;
        std::atomic<Node*> next;
        
        Node() : data(nullptr), next(nullptr) {}
    };
    
    std::atomic<Node*> head_;
    std::atomic<Node*> tail_;
    std::atomic<size_t> size_{0};
};

// Template implementations
template<typename Func, typename... Args>
auto ThreadPool::submit(Func&& func, Args&&... args) -> std::future<decltype(func(args...))> {
    return submit_with_priority(TaskPriority::NORMAL, std::forward<Func>(func), std::forward<Args>(args)...);
}

template<typename Func, typename... Args>
auto ThreadPool::submit_with_priority(TaskPriority priority, Func&& func, Args&&... args) 
    -> std::future<decltype(func(args...))> {
    
    using ReturnType = decltype(func(args...));
    
    auto task_func = std::bind(std::forward<Func>(func), std::forward<Args>(args)...);
    auto promise = std::make_shared<std::promise<ReturnType>>();
    auto future = promise->get_future();
    
    auto task = std::make_unique<FunctionTask<std::function<void()>>>(
        [task_func = std::move(task_func), promise]() mutable {
            try {
                if constexpr (std::is_void_v<ReturnType>) {
                    task_func();
                    promise->set_value();
                } else {
                    auto result = task_func();
                    promise->set_value(std::move(result));
                }
            } catch (...) {
                promise->set_exception(std::current_exception());
            }
        }, priority);
    
    submit_task(std::move(task));
    return future;
}

} // namespace ossbs::common
