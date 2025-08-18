# Архитектура OSS/BSS системы

## 🏗️ Обзор архитектуры

OSS/BSS (Operations Support Systems / Business Support Systems) система построена на принципах микросервисной архитектуры с использованием Domain-Driven Design (DDD) подхода.

### Основные принципы

- **Микросервисная архитектура**: Каждый сервис отвечает за свой домен
- **Event-driven**: Асинхронная связь через Kafka
- **CQRS**: Разделение команд и запросов
- **Event Sourcing**: Хранение событий для аудита
- **Circuit Breaker**: Защита от каскадных отказов
- **Horizontal Scaling**: Автоскалирование под нагрузкой

## 📋 Доменная модель (DDD)

### Bounded Contexts

```mermaid
graph TB
    subgraph "Rating Domain"
        RE[Rating Engine]
        TC[Tariff Cache]
        RR[Rating Rules]
    end
    
    subgraph "Billing Domain"
        BS[Billing Service]
        TR[Transaction Repository]
        BR[Billing Rules]
    end
    
    subgraph "Account Domain"
        AM[Account Manager]
        AR[Account Repository]
        AS[Account Service]
    end
    
    subgraph "Protocol Domain"
        RH[RADIUS Handler]
        DH[Diameter Handler]
        PM[Protocol Manager]
    end
    
    subgraph "Audit Domain"
        AS[Audit Service]
        AL[Audit Logger]
        AE[Audit Events]
    end
```

### Aggregates и Entities

#### Rating Domain
```cpp
class TariffPlan {  // Aggregate Root
    TariffPlanId id;
    std::string name;
    std::unordered_map<ServiceType, Rate> rates;
    Money monthly_fee;
    DateRange validity_period;
    
    // Domain behaviors
    Money calculate_charge(ServiceType type, Duration duration);
    bool is_valid_at(Timestamp time);
    void update_rates(const std::unordered_map<ServiceType, Rate>& new_rates);
};

class RatingSession {  // Entity
    SessionId id;
    AccountId account_id;
    TariffPlanId tariff_id;
    ServiceType service_type;
    Duration duration;
    Money calculated_charge;
    
    // Domain behaviors
    void apply_rating_rules(const RatingRules& rules);
    void finalize_session();
};
```

#### Account Domain
```cpp
class Account {  // Aggregate Root
    AccountId id;
    UserId user_id;
    Money balance;
    TariffPlanId current_tariff;
    AccountStatus status;
    std::vector<BalanceEvent> balance_history;
    
    // Domain behaviors
    bool debit(Money amount, const std::string& reason);
    void credit(Money amount, const std::string& reason);
    bool has_sufficient_balance(Money required_amount);
    void change_tariff(TariffPlanId new_tariff);
};
```

## 🔄 Event Flow Architecture

### Событийная модель

```mermaid
sequenceDiagram
    participant C as Client
    participant AG as API Gateway
    participant RE as Rating Engine
    participant BS as Billing Service
    participant AM as Account Manager
    participant K as Kafka
    participant A as Audit Service
    
    C->>AG: Usage Request
    AG->>RE: Rate Usage
    RE->>K: Rating Event
    RE->>AG: Rating Result
    
    K->>BS: Consume Rating Event
    BS->>AM: Check Balance
    AM->>BS: Balance Info
    BS->>AM: Debit Account
    AM->>K: Account Updated Event
    
    K->>A: Audit Event
    A->>A: Store Audit Log
    
    AG->>C: Final Response
```

### Event Types

```cpp
namespace events {

struct UsageEventOccurred {
    SessionId session_id;
    AccountId account_id;
    ServiceType service_type;
    Duration duration;
    Timestamp occurred_at;
};

struct RatingCompleted {
    SessionId session_id;
    AccountId account_id;
    Money calculated_charge;
    Rate applied_rate;
    Timestamp processed_at;
};

struct BillingTransactionCreated {
    TransactionId transaction_id;
    AccountId account_id;
    Money amount;
    Money balance_before;
    Money balance_after;
    Timestamp created_at;
};

struct AccountBalanceChanged {
    AccountId account_id;
    Money old_balance;
    Money new_balance;
    std::string reason;
    Timestamp changed_at;
};

} // namespace events
```

## 🎯 Микросервисы

### API Gateway

**Назначение**: Единая точка входа, routing, authentication, rate limiting

**Ответственности**:
- HTTP request routing к микросервисам
- JWT token validation
- Rate limiting и throttling
- Request/Response logging
- Circuit breaker для downstream services

**API Endpoints**:
```
POST /api/v1/rating/rate          - Тарификация usage event
GET  /api/v1/accounts/{id}        - Информация об аккаунте  
POST /api/v1/billing/charge       - Списание средств
GET  /api/v1/tariffs              - Список тарифных планов
GET  /health                      - Health check
GET  /metrics                     - Prometheus метрики
```

### Rating Engine

**Назначение**: Онлайн тарификация телекоммуникационных услуг

**Ключевые компоненты**:
- `RatingEngine` - основной движок тарификации
- `TariffCache` - кэш тарифных планов
- `RatingRules` - бизнес-правила тарификации
- `RealTimeRatingEngine` - real-time тарификация сессий

**Алгоритм тарификации**:
```cpp
RatingResult RatingEngine::rate_usage(const UsageEvent& event) {
    // 1. Получить тарифный план из кэша или БД
    auto tariff = get_tariff_plan(event.account_id);
    
    // 2. Применить правила тарификации
    auto base_charge = calculate_base_charge(event, tariff);
    
    // 3. Применить модификаторы (время суток, праздники)
    auto final_charge = apply_modifiers(base_charge, event.start_time);
    
    // 4. Проверить лимиты и скидки
    auto adjusted_charge = apply_limits_and_discounts(final_charge, event.account_id);
    
    return RatingResult{adjusted_charge, tariff.get_rate(event.service_type), 
                       event.duration, ProcessingStatus::COMPLETED};
}
```

### Billing Service

**Назначение**: Биллинг, управление балансами, финансовые транзакции

**Ключевые компоненты**:
- `BillingEngine` - движок биллинга
- `TransactionManager` - управление транзакциями
- `PaymentProcessor` - обработка платежей
- `InvoiceGenerator` - генерация счетов

**Saga Pattern для распределенных транзакций**:
```cpp
class BillingSaga {
public:
    enum class Step {
        VALIDATE_ACCOUNT,
        RESERVE_FUNDS,
        APPLY_CHARGES,
        UPDATE_BALANCE,
        SEND_NOTIFICATION,
        COMPLETED
    };
    
    void execute() {
        switch (current_step_) {
            case Step::VALIDATE_ACCOUNT:
                if (validate_account()) {
                    transition_to(Step::RESERVE_FUNDS);
                } else {
                    fail_saga("Invalid account");
                }
                break;
            // ... other steps
        }
    }
    
private:
    void compensate() {
        // Откат всех выполненных операций
        switch (current_step_) {
            case Step::UPDATE_BALANCE:
                revert_balance_update();
                [[fallthrough]];
            case Step::APPLY_CHARGES:
                revert_charges();
                [[fallthrough]];
            // ... compensation logic
        }
    }
};
```

### Account Manager

**Назначение**: Управление аккаунтами пользователей, балансами, тарифными планами

**Ключевые компоненты**:
- `AccountService` - бизнес-логика аккаунтов
- `BalanceManager` - управление балансами
- `TariffManager` - смена тарифных планов
- `LoyaltyEngine` - программы лояльности

### Protocol Handlers

#### RADIUS Handler
**Назначение**: Обработка RADIUS протокола для authentication и accounting

**Поддерживаемые типы пакетов**:
- Access-Request/Accept/Reject - аутентификация
- Accounting-Request/Response - учет трафика
- CoA-Request/ACK/NAK - изменение авторизации

#### Diameter Handler  
**Назначение**: Обработка Diameter протокола для online charging

**Поддерживаемые Applications**:
- Credit Control Application (CCA) - онлайн тарификация
- Authentication Authorization Accounting (AAA)
- Session Termination Application

### Audit Service

**Назначение**: Аудит всех операций в системе, compliance

**Компоненты**:
- `AuditLogger` - структурированное логирование
- `ComplianceChecker` - проверка соответствия
- `EventStore` - хранилище событий

## 🗄️ Хранение данных

### PostgreSQL Schema

#### Основные таблицы
```sql
-- Тарифные планы
CREATE TABLE tariff_plans (
    id VARCHAR(64) PRIMARY KEY,
    name VARCHAR(255) NOT NULL,
    monthly_fee BIGINT NOT NULL,  -- В копейках
    is_active BOOLEAN DEFAULT true,
    valid_from TIMESTAMP NOT NULL,
    valid_to TIMESTAMP,
    created_at TIMESTAMP DEFAULT CURRENT_TIMESTAMP,
    updated_at TIMESTAMP DEFAULT CURRENT_TIMESTAMP
);

-- Ставки по типам услуг
CREATE TABLE tariff_rates (
    tariff_id VARCHAR(64) REFERENCES tariff_plans(id),
    service_type INTEGER NOT NULL,  -- enum ServiceType
    rate DECIMAL(10,6) NOT NULL,    -- Ставка за единицу
    unit VARCHAR(32) NOT NULL,      -- second, byte, sms
    PRIMARY KEY (tariff_id, service_type)
);

-- Аккаунты пользователей
CREATE TABLE accounts (
    id VARCHAR(64) PRIMARY KEY,
    user_id VARCHAR(64) NOT NULL,
    balance BIGINT NOT NULL DEFAULT 0,  -- В копейках
    tariff_plan_id VARCHAR(64) REFERENCES tariff_plans(id),
    is_active BOOLEAN DEFAULT true,
    created_at TIMESTAMP DEFAULT CURRENT_TIMESTAMP,
    updated_at TIMESTAMP DEFAULT CURRENT_TIMESTAMP,
    UNIQUE(user_id)
);

-- События использования услуг (партиционированная)
CREATE TABLE usage_events (
    id BIGSERIAL,
    session_id VARCHAR(64) NOT NULL,
    account_id VARCHAR(64) NOT NULL,
    service_type INTEGER NOT NULL,
    direction INTEGER NOT NULL,
    destination VARCHAR(128),
    origin VARCHAR(128),
    duration_ms BIGINT DEFAULT 0,
    volume_bytes BIGINT DEFAULT 0,
    start_time TIMESTAMP NOT NULL,
    end_time TIMESTAMP,
    status INTEGER DEFAULT 1,  -- ProcessingStatus
    created_at TIMESTAMP DEFAULT CURRENT_TIMESTAMP,
    PRIMARY KEY (id, created_at)
) PARTITION BY RANGE (created_at);

-- Результаты тарификации
CREATE TABLE rating_results (
    id BIGSERIAL PRIMARY KEY,
    session_id VARCHAR(64) NOT NULL,
    account_id VARCHAR(64) NOT NULL,
    charge BIGINT NOT NULL,  -- В копейках
    applied_rate DECIMAL(10,6) NOT NULL,
    rated_duration_ms BIGINT NOT NULL,
    status INTEGER NOT NULL,
    processed_at TIMESTAMP DEFAULT CURRENT_TIMESTAMP,
    INDEX idx_rating_session (session_id),
    INDEX idx_rating_account_time (account_id, processed_at)
);

-- Биллинговые транзакции
CREATE TABLE billing_transactions (
    id BIGSERIAL PRIMARY KEY,
    transaction_id VARCHAR(64) UNIQUE NOT NULL,
    account_id VARCHAR(64) NOT NULL,
    amount BIGINT NOT NULL,  -- В копейках (может быть отрицательным)
    balance_before BIGINT NOT NULL,
    balance_after BIGINT NOT NULL,
    transaction_type VARCHAR(32) NOT NULL,  -- CHARGE, PAYMENT, REFUND
    reference_id VARCHAR(64),  -- session_id или payment_id
    description TEXT,
    created_at TIMESTAMP DEFAULT CURRENT_TIMESTAMP,
    INDEX idx_billing_account_time (account_id, created_at),
    INDEX idx_billing_reference (reference_id)
);
```

#### Партиционирование
```sql
-- Автоматическое создание партиций для usage_events
SELECT partman.create_parent(
    p_parent_table => 'public.usage_events',
    p_control => 'created_at',
    p_type => 'range',
    p_interval => 'monthly'
);

-- Индексы для производительности
CREATE INDEX CONCURRENTLY idx_usage_events_account_service_time 
ON usage_events (account_id, service_type, created_at);

CREATE INDEX CONCURRENTLY idx_usage_events_session 
ON usage_events (session_id);
```

### Kafka Topics

#### Топики и схемы сообщений
```yaml
Topics:
  rating-requests:
    partitions: 6
    replication-factor: 3
    retention: 7d
    
  billing-events:
    partitions: 6  
    replication-factor: 3
    retention: 30d
    
  audit-logs:
    partitions: 3
    replication-factor: 3
    retention: 365d
    
  diameter-messages:
    partitions: 6
    replication-factor: 3
    retention: 1d
    
  radius-messages:
    partitions: 6
    replication-factor: 3
    retention: 1d
```

### Redis Cache Architecture

#### Кэш-стратегии
```cpp
// Cache-aside pattern для тарифов
class TariffCache {
    std::chrono::seconds ttl_{3600};  // 1 hour
    
public:
    std::optional<TariffPlan> get_tariff(const std::string& tariff_id) {
        // 1. Проверить L1 кэш (in-memory)
        if (auto tariff = l1_cache_.get(tariff_id)) {
            return tariff;
        }
        
        // 2. Проверить L2 кэш (Redis)
        if (auto cached = redis_client_->get("tariff:" + tariff_id)) {
            auto tariff = deserialize<TariffPlan>(*cached);
            l1_cache_.put(tariff_id, tariff);  // Обновить L1
            return tariff;
        }
        
        // 3. Загрузить из БД
        if (auto tariff = tariff_repo_->find_by_id(tariff_id)) {
            // Сохранить в оба уровня кэша
            redis_client_->setex("tariff:" + tariff_id, ttl_, serialize(*tariff));
            l1_cache_.put(tariff_id, *tariff);
            return tariff;
        }
        
        return std::nullopt;
    }
};
```

## 🔀 Communication Patterns

### Synchronous Communication

**API Gateway → Микросервисы**:
- HTTP/REST для request-response операций
- gRPC для internal service-to-service (опционально)
- Circuit breaker для fault tolerance
- Load balancing через Kubernetes Service

### Asynchronous Communication

**Event-driven через Kafka**:
```cpp
// Producer example
class EventPublisher {
public:
    void publish_usage_event(const UsageEvent& event) {
        KafkaMessage message{
            .topic = "usage-events",
            .key = event.account_id,      // Partitioning по аккаунту
            .value = serialize_event(event),
            .headers = {
                {"event-type", "usage-occurred"},
                {"version", "1.0"},
                {"timestamp", std::to_string(event.start_time)}
            }
        };
        
        kafka_producer_->send_async(message, [](const auto& result) {
            if (result.error_code != RdKafka::ERR_NO_ERROR) {
                LOG_ERROR("Failed to publish event: {}", result.error_message);
            }
        });
    }
};

// Consumer example  
class EventSubscriber {
    void handle_usage_event(const KafkaMessage& message) {
        try {
            auto event = deserialize_usage_event(message.value);
            
            // Idempotency check
            if (processed_events_.count(event.session_id)) {
                LOG_DEBUG("Event already processed: {}", event.session_id);
                return;
            }
            
            // Process event
            auto rating_result = rating_engine_->rate_usage(event);
            
            // Publish result
            publish_rating_result(rating_result);
            
            // Mark as processed
            processed_events_.insert(event.session_id);
            
            // Commit Kafka offset
            consumer_->commit_message(message);
            
        } catch (const std::exception& e) {
            LOG_ERROR("Failed to process usage event: {}", e.what());
            // Send to dead letter queue
            publish_to_dlq(message);
        }
    }
};
```

## 🛡️ Resilience Patterns

### Circuit Breaker

```cpp
class DatabaseCircuitBreaker : public CircuitBreaker {
public:
    DatabaseCircuitBreaker() : CircuitBreaker("database", {
        .failure_threshold = 5,
        .timeout = std::chrono::seconds(60),
        .failure_rate_threshold = 0.5
    }) {}
    
    template<typename QueryFunc>
    auto execute_query(QueryFunc&& query) {
        return execute([&]() {
            return query();
        });
    }
};

// Usage
DatabaseCircuitBreaker db_circuit_breaker;

auto result = db_circuit_breaker.execute_query([&]() {
    return account_repository->find_by_id(account_id);
});
```

### Retry with Exponential Backoff

```cpp
class RetryableOperation {
    RetryPolicy::Config config_{
        .max_attempts = 3,
        .initial_delay = std::chrono::milliseconds(100),
        .max_delay = std::chrono::milliseconds(5000),
        .backoff_multiplier = 2.0,
        .should_retry = [](const std::exception& e) {
            // Retry только для временных ошибок
            return dynamic_cast<const TemporaryException*>(&e) != nullptr;
        }
    };
    
public:
    template<typename Func>
    auto execute_with_retry(Func&& func) {
        RetryPolicy retry_policy(config_);
        return retry_policy.execute_with_retry(std::forward<Func>(func));
    }
};
```

### Bulkhead Pattern

```cpp
// Изоляция критических операций
class ResourceBulkheads {
    Bulkhead rating_operations_{"rating", 50};       // Max 50 concurrent rating
    Bulkhead billing_operations_{"billing", 20};     // Max 20 concurrent billing  
    Bulkhead reporting_operations_{"reporting", 5};  // Max 5 concurrent reports
    
public:
    template<typename Func>
    auto execute_rating(Func&& func) {
        return rating_operations_.execute(std::forward<Func>(func));
    }
    
    template<typename Func>
    auto execute_billing(Func&& func) {
        return billing_operations_.execute(std::forward<Func>(func));
    }
};
```

## 📊 Observability

### Metrics (Prometheus)

```cpp
// Business metrics
namespace metrics {
    extern std::shared_ptr<Counter> rating_requests_total;
    extern std::shared_ptr<Histogram> rating_duration;
    extern std::shared_ptr<Gauge> active_sessions;
    extern std::shared_ptr<Counter> billing_transactions_total;
    extern std::shared_ptr<Counter> protocol_messages_total;
}

// Usage example
void RatingEngine::rate_usage(const UsageEvent& event) {
    auto timer = metrics::rating_duration->start_timer();
    metrics::rating_requests_total->increment();
    
    try {
        // Rating logic
        auto result = do_rating(event);
        
        // Business metrics
        metrics::successful_ratings->increment();
        metrics::revenue_generated->add(result.charge);
        
        return result;
    } catch (const std::exception&) {
        metrics::failed_ratings->increment();
        throw;
    }
}
```

### Distributed Tracing (Jaeger)

```cpp
class TracingContext {
    opentracing::Tracer& tracer_;
    
public:
    auto start_span(const std::string& operation_name) {
        return tracer_.StartSpan(operation_name);
    }
    
    template<typename Func>
    auto trace_operation(const std::string& name, Func&& func) {
        auto span = start_span(name);
        
        try {
            auto result = func();
            span->SetTag("success", true);
            return result;
        } catch (const std::exception& e) {
            span->SetTag("success", false);
            span->SetTag("error", e.what());
            throw;
        }
    }
};
```

### Structured Logging

```cpp
class StructuredLogger {
public:
    template<typename... Args>
    void info(const std::string& event, Args&&... args) {
        nlohmann::json log_entry = {
            {"timestamp", std::chrono::system_clock::now()},
            {"level", "INFO"},
            {"event", event},
            {"service", service_name_},
            {"trace_id", get_current_trace_id()}
        };
        
        add_fields(log_entry, std::forward<Args>(args)...);
        
        std::cout << log_entry.dump() << std::endl;
    }
    
private:
    template<typename T, typename... Rest>
    void add_fields(nlohmann::json& entry, const std::string& key, 
                   T&& value, Rest&&... rest) {
        entry[key] = std::forward<T>(value);
        
        if constexpr (sizeof...(rest) > 0) {
            add_fields(entry, std::forward<Rest>(rest)...);
        }
    }
};

// Usage
StructuredLogger logger;
logger.info("rating_completed", 
           "session_id", session_id,
           "account_id", account_id, 
           "charge", charge_amount,
           "duration_ms", duration.count());
```

## 🔒 Security Architecture

### Authentication & Authorization

```cpp
class JWTAuthenticator {
public:
    struct Claims {
        std::string user_id;
        std::string account_id;
        std::vector<std::string> roles;
        std::chrono::system_clock::time_point expires_at;
    };
    
    std::optional<Claims> validate_token(const std::string& token) {
        try {
            auto decoded = jwt::decode(token);
            auto verifier = jwt::verify()
                .allow_algorithm(jwt::algorithm::rs256{public_key_})
                .with_issuer("ossbs")
                .with_audience("ossbs-api");
                
            verifier.verify(decoded);
            
            return Claims{
                .user_id = decoded.get_payload_claim("user_id").as_string(),
                .account_id = decoded.get_payload_claim("account_id").as_string(),
                .roles = decoded.get_payload_claim("roles").as_array(),
                .expires_at = decoded.get_expires_at()
            };
        } catch (const std::exception&) {
            return std::nullopt;
        }
    }
};
```

### API Security

```cpp
class SecurityMiddleware {
public:
    bool authenticate_request(const HttpRequest& request) {
        auto auth_header = request.get_header("Authorization");
        if (!auth_header || !auth_header->starts_with("Bearer ")) {
            return false;
        }
        
        auto token = auth_header->substr(7);  // Remove "Bearer "
        auto claims = jwt_authenticator_.validate_token(token);
        
        if (!claims) {
            return false;
        }
        
        // Add claims to request context
        request.set_context("user_claims", *claims);
        return true;
    }
    
    bool authorize_request(const HttpRequest& request, const std::string& required_permission) {
        auto claims = request.get_context<JWTAuthenticator::Claims>("user_claims");
        if (!claims) {
            return false;
        }
        
        return std::find(claims->roles.begin(), claims->roles.end(), required_permission) 
               != claims->roles.end();
    }
};
```

Эта архитектура обеспечивает:
- **Scalability**: Горизонтальное масштабирование каждого сервиса
- **Resilience**: Circuit breakers, retries, bulkheads
- **Observability**: Metrics, tracing, structured logging  
- **Security**: JWT authentication, RBAC authorization
- **Performance**: Кэширование, асинхронная обработка, оптимизация БД
- **Maintainability**: DDD, чистая архитектура, SOLID принципы
