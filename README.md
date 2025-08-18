# OSS/BSS Телекоммуникационная Система

[![Build Status](https://jenkins.company.com/buildStatus/icon?job=oss-bss-system)](https://jenkins.company.com/job/oss-bss-system/)
[![Docker Image](https://img.shields.io/docker/v/ossbs/rating-engine?label=docker)](https://hub.docker.com/r/ossbs/rating-engine)

Высоконагруженная распределенная система операционной и бизнес-поддержки (OSS/BSS) для телекоммуникационных услуг, реализованная на C++ с использованием современных технологий и паттернов.

## 🏗️ Архитектура системы

Система построена по принципам Domain-Driven Design (DDD) и микросервисной архитектуры:

### Основные домены (Bounded Contexts):
- **Rating Domain** - тарификация услуг
- **Billing Domain** - биллинг и расчеты  
- **Account Domain** - управление аккаунтами
- **Protocol Domain** - обработка протоколов
- **Audit Domain** - аудит и логирование

### Микросервисы:
1. **rating-engine** - движок онлайн тарификации
2. **billing-service** - сервис биллинга
3. **account-manager** - управление аккаунтами
4. **radius-handler** - обработка RADIUS протокола
5. **diameter-handler** - обработка Diameter протокола
6. **audit-service** - сервис аудита
7. **api-gateway** - API шлюз

## 🛠️ Технический стек

- **Язык**: C++ (C++17/20)
- **STL**: Контейнеры, алгоритмы, многопоточность
- **Фреймворки**: Boost (ASIO, Beast, Thread), Poco
- **Очереди сообщений**: Apache Kafka
- **База данных**: PostgreSQL с кластеризацией
- **Протоколы**: RADIUS, Diameter
- **Контейнеризация**: Docker, Kubernetes
- **CI/CD**: Jenkins/GitLab CI
- **Мониторинг**: Prometheus, Grafana, Jaeger
- **Деплой**: Werf, Helm

## 📋 Требования к системе

### Минимальные требования:
- **OS**: Linux (Ubuntu 20.04+, CentOS 8+)
- **CPU**: 8 cores (Intel Xeon или аналог)
- **RAM**: 16GB
- **Storage**: 100GB SSD
- **Network**: 1Gbps

### Рекомендуемые требования:
- **CPU**: 16+ cores
- **RAM**: 64GB+
- **Storage**: 500GB NVMe SSD
- **Network**: 10Gbps

## 🚀 Быстрый старт

### 1. Клонирование репозитория
```bash
git clone https://github.com/company/oss-bss-system.git
cd oss-bss-system
```

### 2. Установка зависимостей (Ubuntu)
```bash
# Установка базовых пакетов
sudo apt update && sudo apt install -y \
    build-essential cmake git curl \
    libboost-all-dev libpq-dev \
    libssl-dev pkg-config

# Установка Docker
curl -fsSL https://get.docker.com -o get-docker.sh
sh get-docker.sh
sudo usermod -aG docker $USER

# Установка Docker Compose
sudo curl -L "https://github.com/docker/compose/releases/download/v2.20.0/docker-compose-$(uname -s)-$(uname -m)" -o /usr/local/bin/docker-compose
sudo chmod +x /usr/local/bin/docker-compose
```

### 3. Сборка проекта
```bash
# Создание build директории
mkdir build && cd build

# Конфигурация CMake
cmake -DCMAKE_BUILD_TYPE=Release \
      -DBUILD_TESTING=ON \
      -DENABLE_COVERAGE=OFF \
      ..

# Сборка (параллельная)
make -j$(nproc)

# Запуск тестов
make test
```

### 4. Локальный запуск с Docker Compose
```bash
# Возврат в корень проекта
cd ..

# Запуск всех сервисов
docker-compose up -d

# Проверка статуса
docker-compose ps

# Просмотр логов
docker-compose logs -f rating-engine
```

### 5. Проверка работоспособности
```bash
# Проверка API Gateway
curl http://localhost:8080/health

# Проверка Rating Engine
curl http://localhost:8081/api/v1/rate \
  -H "Content-Type: application/json" \
  -d '{"service_type": "voice", "duration": 60, "destination": "+1234567890"}'

# Проверка метрик
curl http://localhost:9090/metrics
```

## 🎯 SLA и производительность

### Целевые показатели:
- **Availability**: 99.9% (8.76 часов простоя в год)
- **Throughput**: 100,000+ запросов/сек на rating
- **Latency**: 
  - p50 < 10ms
  - p95 < 50ms  
  - p99 < 100ms
- **MTTR**: < 15 минут
- **RTO**: < 5 минут
- **RPO**: < 1 минута

## 📚 Дополнительная документация

- [Детальная установка и конфигурация](docs/installation.md)
- [Архитектурное описание](docs/architecture.md)
- [API документация](docs/api.md) 
- [Руководство по эксплуатации](docs/operations.md)
- [Performance tuning](docs/performance.md)
- [FAQ по производительности](docs/performance-faq.md)

## 🤝 Команда разработки

- **Tech Lead**: Системная архитектура, DDD дизайн
- **Senior C++ Developer**: Core сервисы, протоколы
- **DevOps Engineer**: Kubernetes, CI/CD, мониторинг
- **SRE**: Производительность, надежность, алерты

## 📄 Лицензия

Proprietary - Company Internal Use Only