# FAQ по производительности OSS/BSS системы

## 📈 Общие вопросы о производительности

### Q: Какова максимальная пропускная способность системы?

**A:** Система спроектирована для обработки:
- **Rating Engine**: 100,000+ запросов/сек при p99 < 100ms
- **Billing Service**: 50,000+ транзакций/сек 
- **RADIUS**: 1,000,000+ сообщений/сек (auth + accounting)
- **Diameter**: 500,000+ CCR/CCA сообщений/сек

Реальные показатели зависят от:
- Конфигурации железа (CPU, RAM, SSD)
- Настроек базы данных и кэша
- Сложности тарифных планов
- Размера кластера Kubernetes

### Q: Как система масштабируется под нагрузкой?

**A:** Горизонтальное автоскалирование на нескольких уровнях:

**Kubernetes HPA (Horizontal Pod Autoscaler):**
```yaml
# Rating Engine автоскалирование
spec:
  minReplicas: 4
  maxReplicas: 20
  metrics:
  - type: Resource
    resource:
      name: cpu
      target:
        type: Utilization
        averageUtilization: 60
  - type: Resource  
    resource:
      name: memory
      target:
        type: Utilization
        averageUtilization: 70
```

**Application-level scaling:**
- Thread pool автоскалирование (от min_threads до max_threads)
- Connection pool expansion под нагрузкой
- Kafka partitions для параллельной обработки
- Circuit breaker для защиты от каскадных отказов

### Q: Какие узкие места могут возникнуть?

**A:** Потенциальные bottlenecks и решения:

1. **База данных PostgreSQL**
   - *Проблема*: Медленные JOIN запросы, lock contention
   - *Решение*: Партиционирование таблиц, read replicas, connection pooling
   
2. **Redis кэш**
   - *Проблема*: Memory eviction, single-threaded nature
   - *Решение*: Redis Cluster, оптимизация TTL, LRU eviction policy
   
3. **Kafka очереди**
   - *Проблема*: Consumer lag, hotspot partitions
   - *Решение*: Увеличение partitions, consumer groups балансировка
   
4. **CPU-intensive операции**
   - *Проблема*: Complex rating calculations, JSON parsing
   - *Решение*: Кэширование результатов, async processing, SIMD оптимизации

## 🎯 Rating Engine

### Q: Почему Rating Engine медленно отвечает?

**A:** Диагностика и решения:

**1. Проверьте метрики:**
```bash
# Latency metrics
curl http://rating-engine:9091/metrics | grep rating_duration

# Cache hit ratio
curl http://rating-engine:9091/metrics | grep rating_cache
```

**2. Возможные причины:**
- **Низкий cache hit ratio** → Увеличить размер кэша или оптимизировать TTL
- **Медленные DB запросы** → Добавить индексы, оптимизировать SQL
- **Thread pool exhaustion** → Увеличить worker_threads в конфигурации
- **GC pressure** → Настроить memory limits, оптимизировать алгоритмы

**3. Оптимизация конфигурации:**
```yaml
ratingEngine:
  config:
    workerThreads: 16        # По 2 на CPU core
    cacheSize: "1GB"         # Больше кэша = выше hit ratio
    rateLimitRps: 15000      # Защита от перегрузки
  resources:
    limits:
      cpu: 4000m             # 4 CPU cores
      memory: 4Gi            # 4GB RAM
```

### Q: Как оптимизировать кэш Rating Engine?

**A:** Стратегии кэширования:

**1. Многоуровневый кэш:**
```cpp
// L1: In-memory LRU cache (fastest)
std::unordered_map<std::string, TariffPlan> l1_cache_;

// L2: Redis cache (shared across instances)  
redis_client->get("tariff:" + tariff_id);

// L3: Database (slowest)
tariff_repository->find_by_id(tariff_id);
```

**2. Cache warming стратегии:**
```cpp
// Preload популярных тарифов при старте
void warm_cache() {
    auto popular_tariffs = get_popular_tariffs();
    for (const auto& tariff : popular_tariffs) {
        cache_.put(tariff.id, tariff);
    }
}
```

**3. Оптимальные TTL:**
- Тарифные планы: 1 час (редко меняются)
- Балансы аккаунтов: 5 минут (часто обновляются)
- Конфигурация: 30 минут

### Q: Как обрабатывать пиковые нагрузки?

**A:** Стратегии обработки пиков:

**1. Rate Limiting с очередями:**
```cpp
class AdaptiveRateLimiter {
    // Увеличение лимита при низкой latency
    if (avg_latency < 50ms) {
        increase_rate_limit();
    }
    // Уменьшение при высокой latency
    if (avg_latency > 200ms) {
        decrease_rate_limit();
    }
};
```

**2. Priority queues:**
```cpp
enum TaskPriority {
    URGENT = 3,    // Real-time rating
    HIGH = 2,      // Interactive requests  
    NORMAL = 1,    // Batch processing
    LOW = 0        // Background tasks
};
```

**3. Circuit breaker configuration:**
```cpp
CircuitBreakerConfig peak_config{
    .failure_threshold = 10,           // Выше порог
    .timeout = 30s,                    // Быстрее recovery
    .failure_rate_threshold = 0.3      // Толерантность к ошибкам
};
```

## 💳 Billing Service

### Q: Billing транзакции выполняются медленно, что делать?

**A:** Оптимизация billing операций:

**1. Batch processing:**
```cpp
// Вместо одиночных транзакций
std::vector<BillingTransaction> batch;
batch.reserve(1000);

// Обработка batch в одной DB транзакции
database_pool->transaction([&](auto& txn) {
    for (const auto& bill_txn : batch) {
        process_billing(txn, bill_txn);
    }
});
```

**2. Асинхронная обработка:**
```cpp
// Immediate response для клиента
billing_response.status = ACCEPTED;
billing_response.transaction_id = generate_id();

// Реальная обработка в background
kafka_producer->send_async("billing-queue", billing_request);
```

**3. Database optimizations:**
```sql
-- Партиционирование таблицы billing_transactions
CREATE TABLE billing_transactions (
    id BIGSERIAL,
    account_id VARCHAR(64),
    amount BIGINT,
    created_at TIMESTAMP
) PARTITION BY RANGE (created_at);

-- Индексы для быстрого поиска
CREATE INDEX CONCURRENTLY idx_billing_account_time 
ON billing_transactions (account_id, created_at);
```

### Q: Как обеспечить consistency в биллинге?

**A:** Стратегии обеспечения консистентности:

**1. Saga Pattern для распределенных транзакций:**
```cpp
class BillingSaga {
public:
    enum Step {
        RESERVE_FUNDS,
        APPLY_CHARGES, 
        UPDATE_BALANCE,
        SEND_NOTIFICATION
    };
    
    void execute() {
        try {
            reserve_funds();
            apply_charges();
            update_balance();
            send_notification();
            commit_saga();
        } catch (...) {
            compensate();  // Откат изменений
        }
    }
};
```

**2. Event Sourcing для аудита:**
```cpp
struct BillingEvent {
    std::string event_id;
    std::string account_id;
    EventType type;  // CHARGE_APPLIED, PAYMENT_RECEIVED
    Money amount;
    Timestamp timestamp;
    std::string metadata;
};

// Restore состояния из событий
Money calculate_current_balance(const std::string& account_id) {
    auto events = event_store.get_events(account_id);
    return std::accumulate(events.begin(), events.end(), 0,
        [](Money sum, const BillingEvent& event) {
            return sum + event.amount;
        });
}
```

**3. Idempotency для retry-safety:**
```cpp
class IdempotentBillingProcessor {
    std::unordered_set<std::string> processed_requests_;
    
public:
    BillingResult process(const BillingRequest& request) {
        if (processed_requests_.count(request.idempotency_key)) {
            return get_cached_result(request.idempotency_key);
        }
        
        auto result = do_processing(request);
        processed_requests_.insert(request.idempotency_key);
        cache_result(request.idempotency_key, result);
        
        return result;
    }
};
```

## 🌐 Protocols (RADIUS/Diameter)

### Q: RADIUS сервер не справляется с нагрузкой, как оптимизировать?

**A:** RADIUS optimizations:

**1. UDP socket optimizations:**
```cpp
// Увеличение буферов ОС
int sock_buf = 8 * 1024 * 1024;  // 8MB
setsockopt(socket, SOL_SOCKET, SO_RCVBUF, &sock_buf, sizeof(sock_buf));
setsockopt(socket, SOL_SOCKET, SO_SNDBUF, &sock_buf, sizeof(sock_buf));

// Nonblocking I/O с epoll
int epfd = epoll_create1(EPOLL_CLOEXEC);
epoll_ctl(epfd, EPOLL_CTL_ADD, radius_socket, &ev);
```

**2. Packet processing pipeline:**
```cpp
class RadiusPacketProcessor {
    // Separate threads для разных типов пакетов
    ThreadPool auth_pool_;      // Authentication
    ThreadPool acct_pool_;      // Accounting  
    ThreadPool coa_pool_;       // Change of Authorization
    
public:
    void process_packet(const RadiusPacket& packet) {
        switch (packet.code) {
            case ACCESS_REQUEST:
                auth_pool_.submit([=] { process_auth(packet); });
                break;
            case ACCOUNTING_REQUEST:
                acct_pool_.submit([=] { process_acct(packet); });
                break;
        }
    }
};
```

**3. Batch processing для accounting:**
```cpp
class BatchAccountingProcessor {
    std::vector<AccountingEvent> batch_;
    std::chrono::steady_timer batch_timer_;
    
public:
    void add_event(const AccountingEvent& event) {
        batch_.push_back(event);
        
        // Flush при достижении batch size или timeout
        if (batch_.size() >= 1000 || batch_timer_.expired()) {
            flush_batch();
        }
    }
    
private:
    void flush_batch() {
        kafka_producer_->send_batch("accounting-events", batch_);
        batch_.clear();
        batch_timer_.reset();
    }
};
```

### Q: Diameter соединения часто рвутся, как стабилизировать?

**A:** Diameter connection stability:

**1. Connection pooling и failover:**
```cpp
class DiameterConnectionPool {
    struct Connection {
        std::shared_ptr<DiameterConnection> conn;
        bool is_healthy;
        std::chrono::time_point last_activity;
    };
    
    std::vector<Connection> connections_;
    
public:
    std::shared_ptr<DiameterConnection> get_connection() {
        // Round-robin с health check
        for (auto& conn : connections_) {
            if (conn.is_healthy && conn.conn->is_connected()) {
                return conn.conn;
            }
        }
        
        // Создание нового соединения если все недоступны
        return create_new_connection();
    }
};
```

**2. Heartbeat/Watchdog monitoring:**
```cpp
class DiameterWatchdog {
    std::chrono::steady_timer watchdog_timer_;
    
public:
    void start_watchdog() {
        watchdog_timer_.expires_after(std::chrono::seconds(30));
        watchdog_timer_.async_wait([this](auto ec) {
            if (!ec) {
                send_device_watchdog_request();
                start_watchdog();  // Перезапуск таймера
            }
        });
    }
};
```

**3. Exponential backoff для reconnection:**
```cpp
class ExponentialBackoff {
    std::chrono::milliseconds current_delay_{100};
    std::chrono::milliseconds max_delay_{30000};
    
public:
    void on_connection_failed() {
        std::this_thread::sleep_for(current_delay_);
        current_delay_ = std::min(current_delay_ * 2, max_delay_);
    }
    
    void on_connection_success() {
        current_delay_ = std::chrono::milliseconds(100);
    }
};
```

## 🗄️ Database Performance

### Q: PostgreSQL queries выполняются медленно, как оптимизировать?

**A:** Database optimization strategies:

**1. Query analysis:**
```sql
-- Включение логирования медленных запросов
SET log_min_duration_statement = 1000;  -- 1 second

-- Анализ плана выполнения
EXPLAIN (ANALYZE, BUFFERS) 
SELECT * FROM usage_events 
WHERE account_id = $1 AND created_at >= $2;
```

**2. Index optimization:**
```sql
-- Composite индексы для частых запросов
CREATE INDEX CONCURRENTLY idx_usage_events_account_time 
ON usage_events (account_id, created_at) 
WHERE status = 'COMPLETED';

-- Partial индексы для фильтрации
CREATE INDEX CONCURRENTLY idx_active_accounts 
ON accounts (user_id) 
WHERE is_active = true;

-- Expression индексы
CREATE INDEX CONCURRENTLY idx_account_balance_range
ON accounts ((CASE WHEN balance > 0 THEN 'positive' ELSE 'negative' END));
```

**3. Table partitioning:**
```sql
-- Range partitioning по времени
CREATE TABLE usage_events (
    id BIGSERIAL,
    account_id VARCHAR(64),
    created_at TIMESTAMP NOT NULL,
    -- other columns
) PARTITION BY RANGE (created_at);

-- Создание партиций
CREATE TABLE usage_events_2024_01 
PARTITION OF usage_events
FOR VALUES FROM ('2024-01-01') TO ('2024-02-01');

-- Автоматическое создание партиций
SELECT partman.create_parent(
    p_parent_table => 'public.usage_events',
    p_control => 'created_at',
    p_type => 'range',
    p_interval => 'monthly'
);
```

**4. Connection pooling tuning:**
```cpp
DatabaseConfig db_config{
    .pool_size = 20,                    // По 2-4 на CPU core
    .connection_timeout = 30s,          // Быстрый timeout
    .query_timeout = 60s,               // Timeout для запросов
    .max_connections = 200              // PostgreSQL limit
};

// Separate pools для read/write
auto read_pool = std::make_shared<DatabasePool>(read_config);
auto write_pool = std::make_shared<DatabasePool>(write_config);
```

### Q: Как настроить PostgreSQL для высоких нагрузок?

**A:** PostgreSQL configuration для production:

```conf
# postgresql.conf оптимизация
shared_buffers = 4GB                    # 25% от RAM
effective_cache_size = 12GB             # 75% от RAM  
work_mem = 64MB                         # Для сортировок
maintenance_work_mem = 1GB              # Для VACUUM, CREATE INDEX

# WAL настройки
wal_buffers = 64MB
checkpoint_completion_target = 0.9
max_wal_size = 8GB
min_wal_size = 2GB

# Connection settings
max_connections = 200
shared_preload_libraries = 'pg_stat_statements'

# Query optimization
random_page_cost = 1.1                  # Для SSD
seq_page_cost = 1.0
default_statistics_target = 100
```

## 📨 Kafka Performance

### Q: Consumer lag растет, как решить проблему?

**A:** Kafka consumer lag optimization:

**1. Consumer group scaling:**
```java
// Увеличение количества partitions
kafka-topics --alter --topic rating-requests --partitions 12

// Parallel consumers в той же group
KafkaConfig consumer_config{
    .group_id = "rating-engine-group",
    .consumer_count = 6,               // По 2 consumer на partition
    .fetch_min_bytes = 1024 * 1024,    // 1MB batch size
    .fetch_max_wait_ms = 500           // Max wait time
};
```

**2. Batch processing:**
```cpp
class BatchMessageProcessor {
    std::vector<KafkaMessage> batch_;
    
public:
    void process_messages() {
        auto messages = consumer_->poll_batch(1000, 1s);
        
        // Parallel processing внутри batch
        std::for_each(std::execution::par_unseq, 
                     messages.begin(), messages.end(),
                     [this](const auto& msg) {
                         process_single_message(msg);
                     });
        
        // Commit после успешной обработки всего batch
        consumer_->commit_sync();
    }
};
```

**3. Kafka broker optimization:**
```properties
# server.properties для высокой throughput
num.network.threads=16
num.io.threads=32
socket.send.buffer.bytes=102400
socket.receive.buffer.bytes=102400

# Log segment settings
log.segment.bytes=1073741824           # 1GB segments
log.retention.hours=168                # 7 days
log.cleanup.policy=delete

# Compression
compression.type=snappy                # Быстрое сжатие
```

### Q: Как обеспечить порядок сообщений в Kafka?

**A:** Message ordering strategies:

**1. Partitioning по ключу:**
```cpp
class OrderedKafkaProducer {
public:
    void send_message(const std::string& account_id, const UsageEvent& event) {
        KafkaMessage message{
            .topic = "usage-events",
            .key = account_id,        // Все события аккаунта в одну партицию
            .value = serialize(event)
        };
        
        producer_->send_async(message);
    }
};
```

**2. Single writer per partition:**
```cpp
class PartitionAwareProducer {
    std::vector<std::unique_ptr<KafkaProducer>> partition_producers_;
    
public:
    void send_to_partition(int partition, const KafkaMessage& message) {
        // Dedicated producer для каждой партиции
        partition_producers_[partition]->send(message);
    }
};
```

**3. Idempotent producer:**
```properties
# Обеспечение exactly-once delivery
enable.idempotence=true
acks=all
retries=2147483647
max.in.flight.requests.per.connection=5
```

## 🔧 System-Level Optimizations

### Q: Как оптимизировать систему на уровне ОС?

**A:** OS-level performance tuning:

**1. Kernel parameters:**
```bash
# /etc/sysctl.conf
# Network optimizations
net.core.rmem_max = 134217728
net.core.wmem_max = 134217728
net.ipv4.tcp_rmem = 4096 65536 134217728
net.ipv4.tcp_wmem = 4096 65536 134217728
net.core.netdev_max_backlog = 5000
net.ipv4.tcp_congestion_control = bbr

# File system
fs.file-max = 2097152
fs.nr_open = 2097152

# Virtual memory
vm.swappiness = 1
vm.dirty_ratio = 15
vm.dirty_background_ratio = 5
vm.overcommit_memory = 1

# Process limits
kernel.pid_max = 4194304
```

**2. CPU affinity и NUMA optimization:**
```bash
# Привязка процессов к CPU cores
taskset -c 0-3 rating-engine
taskset -c 4-7 billing-service

# NUMA binding
numactl --cpunodebind=0 --membind=0 rating-engine
numactl --cpunodebind=1 --membind=1 billing-service

# CPU governor
echo performance > /sys/devices/system/cpu/cpu*/cpufreq/scaling_governor
```

**3. Storage optimization:**
```bash
# SSD optimizations
echo noop > /sys/block/nvme0n1/queue/scheduler
echo 1 > /sys/block/nvme0n1/queue/nomerges

# Mount options для PostgreSQL
mount -o noatime,nodiratime,nobarrier /dev/nvme0n1p1 /var/lib/postgresql

# Huge pages для больших приложений
echo 2048 > /proc/sys/vm/nr_hugepages
```

### Q: Как настроить контейнеры для максимальной производительности?

**A:** Container optimization:

**1. Resource limits и requests:**
```yaml
resources:
  requests:
    cpu: 2000m          # Гарантированные ресурсы
    memory: 4Gi
  limits:
    cpu: 4000m          # Максимальные ресурсы
    memory: 8Gi
```

**2. JVM/C++ optimizations в контейнерах:**
```dockerfile
# Для C++ приложений
ENV MALLOC_ARENA_MAX=4
ENV MALLOC_MMAP_THRESHOLD_=131072

# CPU optimizations
ENV OMP_NUM_THREADS=4
ENV MKL_NUM_THREADS=4
```

**3. Container networking:**
```yaml
# Использование host networking для низкой latency
spec:
  hostNetwork: true
  dnsPolicy: ClusterFirstWithHostNet
  
# Или CNI с SR-IOV для maximum performance
annotations:
  k8s.v1.cni.cncf.io/networks: sriov-network
```

## 🚀 Advanced Performance Patterns

### Q: Какие advanced паттерны используются в системе?

**A:** High-performance patterns:

**1. LMAX Disruptor pattern:**
```cpp
// Ring buffer для lock-free очередей
template<typename T>
class RingBuffer {
    std::vector<T> buffer_;
    std::atomic<size_t> write_cursor_{0};
    std::atomic<size_t> read_cursor_{0};
    size_t mask_;
    
public:
    bool try_write(T&& item) {
        size_t current_write = write_cursor_.load();
        size_t next_write = current_write + 1;
        
        if (next_write - read_cursor_.load() > buffer_.size()) {
            return false;  // Buffer full
        }
        
        buffer_[current_write & mask_] = std::move(item);
        write_cursor_.store(next_write);
        return true;
    }
};
```

**2. Memory mapping для больших данных:**
```cpp
class MemoryMappedCache {
    void* mapped_memory_;
    size_t file_size_;
    
public:
    explicit MemoryMappedCache(const std::string& filename) {
        int fd = open(filename.c_str(), O_RDWR);
        struct stat sb;
        fstat(fd, &sb);
        file_size_ = sb.st_size;
        
        mapped_memory_ = mmap(nullptr, file_size_, 
                             PROT_READ | PROT_WRITE, 
                             MAP_SHARED, fd, 0);
        close(fd);
    }
    
    T* get_object(size_t offset) {
        return reinterpret_cast<T*>(
            static_cast<char*>(mapped_memory_) + offset);
    }
};
```

**3. SIMD optimizations:**
```cpp
#include <immintrin.h>

// Vectorized sum calculation
double simd_sum(const double* data, size_t size) {
    __m256d sum_vec = _mm256_setzero_pd();
    
    size_t simd_size = size & ~3;  // Round down to multiple of 4
    for (size_t i = 0; i < simd_size; i += 4) {
        __m256d data_vec = _mm256_load_pd(&data[i]);
        sum_vec = _mm256_add_pd(sum_vec, data_vec);
    }
    
    // Extract and sum the 4 double values
    double result[4];
    _mm256_store_pd(result, sum_vec);
    double total = result[0] + result[1] + result[2] + result[3];
    
    // Handle remaining elements
    for (size_t i = simd_size; i < size; ++i) {
        total += data[i];
    }
    
    return total;
}
```

### Q: Как измерять и профилировать производительность?

**A:** Performance profiling tools:

**1. CPU profiling:**
```bash
# perf для system-wide profiling
perf record -g ./rating-engine
perf report

# Flame graphs
perf script | ./FlameGraph/stackcollapse-perf.pl | ./FlameGraph/flamegraph.pl > profile.svg

# Intel VTune для детального анализа
vtune -collect hotspots -app-working-dir . ./rating-engine
```

**2. Memory profiling:**
```bash
# Valgrind для memory leaks
valgrind --tool=memcheck --leak-check=full ./rating-engine

# AddressSanitizer при компиляции
g++ -fsanitize=address -g -o rating-engine rating-engine.cpp

# tcmalloc для production profiling
LD_PRELOAD=/usr/lib/libtcmalloc.so ./rating-engine
```

**3. Application metrics:**
```cpp
// Custom performance counters
class PerformanceMonitor {
    std::chrono::high_resolution_clock::time_point start_time_;
    std::atomic<uint64_t> operations_count_{0};
    std::atomic<uint64_t> total_latency_ns_{0};
    
public:
    void record_operation(std::chrono::nanoseconds latency) {
        operations_count_.fetch_add(1);
        total_latency_ns_.fetch_add(latency.count());
    }
    
    double get_ops_per_second() const {
        auto elapsed = std::chrono::high_resolution_clock::now() - start_time_;
        auto elapsed_sec = std::chrono::duration<double>(elapsed).count();
        return operations_count_.load() / elapsed_sec;
    }
    
    double get_average_latency_ms() const {
        auto ops = operations_count_.load();
        if (ops == 0) return 0.0;
        return (total_latency_ns_.load() / ops) / 1e6;  // Convert to ms
    }
};
```

---

## 📞 Поддержка

Если у вас остались вопросы по производительности:

1. **Проверьте метрики** в Grafana dashboard
2. **Изучите логи** сервисов через ELK stack  
3. **Обратитесь к SRE команде** через Slack #ossbs-support
4. **Создайте тикет** в Jira проекте OSSBS

**Полезные команды для диагностики:**
```bash
# Быстрая проверка здоровья системы
kubectl get pods -n ossbs
kubectl top pods -n ossbs

# Метрики производительности
curl http://prometheus:9090/api/v1/query?query=rate(http_requests_total[5m])

# Логи для debug
kubectl logs -f deployment/rating-engine -n ossbs
```
