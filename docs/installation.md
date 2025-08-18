# Детальная установка и конфигурация OSS/BSS системы

## 🎯 Обзор

Этот документ содержит пошаговые инструкции по установке, настройке и развертыванию OSS/BSS системы для администраторов.

## 📋 Системные требования

### Минимальные требования
- **ОС**: Linux (Ubuntu 20.04+, CentOS 8+, RHEL 8+)
- **CPU**: 8 cores (Intel Xeon E5-2620 v4 или аналог)
- **RAM**: 16GB
- **Storage**: 100GB SSD
- **Network**: 1Gbps

### Рекомендуемые требования для production
- **ОС**: Ubuntu 22.04 LTS или RHEL 9
- **CPU**: 32+ cores (Intel Xeon Scalable или AMD EPYC)
- **RAM**: 128GB+
- **Storage**: 2TB NVMe SSD (для БД), 500GB SSD (для логов)
- **Network**: 10Gbps+

### Требования к кластеру Kubernetes
- **Kubernetes**: 1.25+
- **Узлы**: минимум 3 worker nodes
- **CNI**: Calico, Cilium или Weave Net
- **Storage Classes**: fast-ssd, standard
- **Ingress Controller**: NGINX или Traefik

## 🚀 Быстрая установка

### Автоматическая установка
```bash
# Клонирование репозитория
git clone https://github.com/company/oss-bss-system.git
cd oss-bss-system

# Полная автоматическая установка
./scripts/setup.sh --all

# Или поэтапная установка
./scripts/setup.sh --install-deps --install-docker --setup-dev
```

### Ручная установка (пошагово)

#### 1. Подготовка системы

**Ubuntu/Debian:**
```bash
# Обновление системы
sudo apt update && sudo apt upgrade -y

# Установка базовых пакетов
sudo apt install -y curl wget git vim htop net-tools
```

**CentOS/RHEL:**
```bash
# Обновление системы
sudo yum update -y

# Установка EPEL
sudo yum install -y epel-release

# Установка базовых пакетов
sudo yum install -y curl wget git vim htop net-tools
```

#### 2. Установка зависимостей разработки

**Ubuntu/Debian:**
```bash
sudo apt install -y \
    build-essential \
    cmake \
    pkg-config \
    libboost-all-dev \
    libpq-dev \
    libssl-dev \
    librdkafka-dev \
    libhiredis-dev \
    libpoco-dev \
    clang-tidy \
    cppcheck \
    valgrind
```

**CentOS/RHEL:**
```bash
sudo yum groupinstall -y "Development Tools"
sudo yum install -y \
    cmake3 \
    boost-devel \
    postgresql-devel \
    openssl-devel \
    librdkafka-devel \
    hiredis-devel \
    poco-devel

# Создание symlink для cmake
sudo ln -sf /usr/bin/cmake3 /usr/bin/cmake
```

#### 3. Установка Docker

```bash
# Установка Docker
curl -fsSL https://get.docker.com -o get-docker.sh
sudo sh get-docker.sh

# Добавление пользователя в группу docker
sudo usermod -aG docker $USER

# Установка Docker Compose
COMPOSE_VERSION="v2.20.0"
sudo curl -L "https://github.com/docker/compose/releases/download/${COMPOSE_VERSION}/docker-compose-$(uname -s)-$(uname -m)" \
    -o /usr/local/bin/docker-compose
sudo chmod +x /usr/local/bin/docker-compose

# Проверка установки
docker --version
docker-compose --version
```

#### 4. Установка Kubernetes инструментов

```bash
# kubectl
curl -LO "https://dl.k8s.io/release/$(curl -L -s https://dl.k8s.io/release/stable.txt)/bin/linux/amd64/kubectl"
sudo install -o root -g root -m 0755 kubectl /usr/local/bin/kubectl

# Helm
curl https://raw.githubusercontent.com/helm/helm/main/scripts/get-helm-3 | bash

# Werf
curl -sSL https://werf.io/install.sh | bash -s -- --ci

# Проверка установки
kubectl version --client
helm version
werf version
```

## 🔧 Конфигурация системы

### Настройка ядра Linux

```bash
# Создание файла настроек
sudo tee /etc/sysctl.d/99-ossbs.conf << EOF
# Network optimizations
net.core.rmem_max = 134217728
net.core.wmem_max = 134217728
net.ipv4.tcp_rmem = 4096 65536 134217728
net.ipv4.tcp_wmem = 4096 65536 134217728
net.core.netdev_max_backlog = 5000
net.ipv4.tcp_congestion_control = bbr
net.ipv4.tcp_slow_start_after_idle = 0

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
EOF

# Применение настроек
sudo sysctl -p /etc/sysctl.d/99-ossbs.conf
```

### Настройка лимитов системы

```bash
# Создание файла лимитов
sudo tee /etc/security/limits.d/99-ossbs.conf << EOF
# OSS/BSS system limits
ossbs soft nofile 1048576
ossbs hard nofile 1048576
ossbs soft nproc 1048576
ossbs hard nproc 1048576
ossbs soft memlock unlimited
ossbs hard memlock unlimited

# Default limits for all users
* soft nofile 65536
* hard nofile 65536
EOF
```

### Создание пользователя системы

```bash
# Создание пользователя ossbs
sudo useradd -r -s /bin/bash -m -d /opt/ossbs ossbs

# Создание директорий
sudo mkdir -p /opt/ossbs/{bin,config,logs,data}
sudo chown -R ossbs:ossbs /opt/ossbs

# Добавление в группу docker (если нужно)
sudo usermod -aG docker ossbs
```

## 🗄️ Установка и настройка баз данных

### PostgreSQL

#### Установка PostgreSQL 15

**Ubuntu/Debian:**
```bash
# Добавление официального репозитория
sudo sh -c 'echo "deb http://apt.postgresql.org/pub/repos/apt $(lsb_release -cs)-pgdg main" > /etc/apt/sources.list.d/pgdg.list'
wget --quiet -O - https://www.postgresql.org/media/keys/ACCC4CF8.asc | sudo apt-key add -
sudo apt update

# Установка PostgreSQL
sudo apt install -y postgresql-15 postgresql-contrib-15 postgresql-15-partman
```

**CentOS/RHEL:**
```bash
# Установка репозитория
sudo yum install -y https://download.postgresql.org/pub/repos/yum/reporpms/EL-8-x86_64/pgdg-redhat-repo-latest.noarch.rpm

# Установка PostgreSQL
sudo yum install -y postgresql15-server postgresql15-contrib
sudo /usr/pgsql-15/bin/postgresql-15-setup initdb
sudo systemctl enable postgresql-15
sudo systemctl start postgresql-15
```

#### Настройка PostgreSQL для production

```bash
# Конфигурация для высоких нагрузок
sudo tee /etc/postgresql/15/main/postgresql.conf << EOF
# Connection settings
listen_addresses = '*'
port = 5432
max_connections = 200
shared_preload_libraries = 'pg_stat_statements,pg_partman_bgw'

# Memory settings
shared_buffers = 4GB
effective_cache_size = 12GB
work_mem = 64MB
maintenance_work_mem = 1GB
temp_buffers = 32MB

# WAL settings
wal_level = replica
wal_buffers = 64MB
checkpoint_timeout = 15min
checkpoint_completion_target = 0.9
max_wal_size = 8GB
min_wal_size = 2GB

# Query optimization
random_page_cost = 1.1
seq_page_cost = 1.0
cpu_tuple_cost = 0.01
cpu_index_tuple_cost = 0.005
cpu_operator_cost = 0.0025

# Logging
log_destination = 'csvlog'
logging_collector = on
log_directory = 'log'
log_filename = 'postgresql-%Y-%m-%d_%H%M%S.log'
log_min_duration_statement = 1000
log_line_prefix = '%t [%p]: [%l-1] user=%u,db=%d,app=%a,client=%h '
log_checkpoints = on
log_connections = on
log_disconnections = on
log_lock_waits = on

# Statistics
track_activities = on
track_counts = on
track_io_timing = on
track_functions = pl
stats_temp_directory = '/var/run/postgresql/15-main.pg_stat_tmp'
EOF

# Настройка аутентификации
sudo tee /etc/postgresql/15/main/pg_hba.conf << EOF
# TYPE  DATABASE        USER            ADDRESS                 METHOD
local   all             postgres                                peer
local   all             all                                     md5
host    all             all             127.0.0.1/32            md5
host    all             all             ::1/128                 md5
host    all             ossbs           10.0.0.0/8              md5
host    all             ossbs           172.16.0.0/12           md5
host    all             ossbs           192.168.0.0/16          md5
host    replication     ossbs           10.0.0.0/8              md5
EOF

# Перезапуск PostgreSQL
sudo systemctl restart postgresql-15
```

#### Создание баз данных и пользователей

```bash
# Подключение как postgres
sudo -u postgres psql << EOF
-- Создание пользователя
CREATE USER ossbs WITH PASSWORD 'secure_password_here';

-- Создание баз данных
CREATE DATABASE ossbs_main OWNER ossbs;
CREATE DATABASE ossbs_rating OWNER ossbs;
CREATE DATABASE ossbs_billing OWNER ossbs;
CREATE DATABASE ossbs_accounts OWNER ossbs;
CREATE DATABASE ossbs_audit OWNER ossbs;

-- Права доступа
GRANT ALL PRIVILEGES ON DATABASE ossbs_main TO ossbs;
GRANT ALL PRIVILEGES ON DATABASE ossbs_rating TO ossbs;
GRANT ALL PRIVILEGES ON DATABASE ossbs_billing TO ossbs;
GRANT ALL PRIVILEGES ON DATABASE ossbs_accounts TO ossbs;
GRANT ALL PRIVILEGES ON DATABASE ossbs_audit TO ossbs;

-- Создание extension
\c ossbs_main
CREATE EXTENSION IF NOT EXISTS "uuid-ossp";
CREATE EXTENSION IF NOT EXISTS "pg_stat_statements";
CREATE EXTENSION IF NOT EXISTS "pg_partman";

\c ossbs_rating  
CREATE EXTENSION IF NOT EXISTS "uuid-ossp";
CREATE EXTENSION IF NOT EXISTS "pg_stat_statements";
CREATE EXTENSION IF NOT EXISTS "pg_partman";

\c ossbs_billing
CREATE EXTENSION IF NOT EXISTS "uuid-ossp";
CREATE EXTENSION IF NOT EXISTS "pg_stat_statements";

\c ossbs_accounts
CREATE EXTENSION IF NOT EXISTS "uuid-ossp";
CREATE EXTENSION IF NOT EXISTS "pg_stat_statements";

\c ossbs_audit
CREATE EXTENSION IF NOT EXISTS "uuid-ossp";
CREATE EXTENSION IF NOT EXISTS "pg_stat_statements";

\q
EOF
```

### Apache Kafka

#### Установка Kafka

```bash
# Скачивание Kafka
cd /opt
sudo wget https://downloads.apache.org/kafka/2.8.2/kafka_2.13-2.8.2.tgz
sudo tar -xzf kafka_2.13-2.8.2.tgz
sudo mv kafka_2.13-2.8.2 kafka
sudo chown -R ossbs:ossbs /opt/kafka

# Создание директорий для логов
sudo mkdir -p /opt/kafka/logs/{kafka-logs,zookeeper-logs}
sudo chown -R ossbs:ossbs /opt/kafka/logs
```

#### Конфигурация Zookeeper

```bash
sudo tee /opt/kafka/config/zookeeper.properties << EOF
dataDir=/opt/kafka/logs/zookeeper-logs
clientPort=2181
maxClientCnxns=0
admin.enableServer=false
tickTime=2000
initLimit=10
syncLimit=5

# Performance tuning
autopurge.snapRetainCount=3
autopurge.purgeInterval=24
EOF
```

#### Конфигурация Kafka

```bash
sudo tee /opt/kafka/config/server.properties << EOF
# Broker settings
broker.id=1
listeners=PLAINTEXT://0.0.0.0:9092
advertised.listeners=PLAINTEXT://localhost:9092
log.dirs=/opt/kafka/logs/kafka-logs

# Network settings
num.network.threads=16
num.io.threads=32
socket.send.buffer.bytes=102400
socket.receive.buffer.bytes=102400
socket.request.max.bytes=104857600

# Log settings
num.partitions=6
num.recovery.threads.per.data.dir=2
offsets.topic.replication.factor=1
transaction.state.log.replication.factor=1
transaction.state.log.min.isr=1

# Retention settings
log.retention.hours=168
log.segment.bytes=1073741824
log.retention.check.interval.ms=300000

# Zookeeper
zookeeper.connect=localhost:2181
zookeeper.connection.timeout.ms=18000

# Performance
group.initial.rebalance.delay.ms=0
compression.type=snappy
batch.size=16384
linger.ms=5

# JVM settings
export KAFKA_HEAP_OPTS="-Xmx4G -Xms4G"
export KAFKA_JVM_PERFORMANCE_OPTS="-server -XX:+UseG1GC -XX:MaxGCPauseMillis=20 -XX:InitiatingHeapOccupancyPercent=35 -XX:+ExplicitGCInvokesConcurrent -Djava.awt.headless=true"
EOF
```

#### Создание systemd сервисов

```bash
# Zookeeper service
sudo tee /etc/systemd/system/zookeeper.service << EOF
[Unit]
Description=Apache Zookeeper
After=network.target

[Service]
Type=simple
User=ossbs
Group=ossbs
Environment=JAVA_HOME=/usr/lib/jvm/default-java
ExecStart=/opt/kafka/bin/zookeeper-server-start.sh /opt/kafka/config/zookeeper.properties
ExecStop=/opt/kafka/bin/zookeeper-server-stop.sh
Restart=always
RestartSec=5
LimitNOFILE=65536

[Install]
WantedBy=multi-user.target
EOF

# Kafka service
sudo tee /etc/systemd/system/kafka.service << EOF
[Unit]
Description=Apache Kafka
After=zookeeper.service
Requires=zookeeper.service

[Service]
Type=simple
User=ossbs
Group=ossbs
Environment=JAVA_HOME=/usr/lib/jvm/default-java
ExecStart=/opt/kafka/bin/kafka-server-start.sh /opt/kafka/config/server.properties
ExecStop=/opt/kafka/bin/kafka-server-stop.sh
Restart=always
RestartSec=5
LimitNOFILE=65536

[Install]
WantedBy=multi-user.target
EOF

# Включение и запуск сервисов
sudo systemctl daemon-reload
sudo systemctl enable zookeeper kafka
sudo systemctl start zookeeper
sleep 10
sudo systemctl start kafka
```

#### Создание топиков

```bash
# Скрипт для создания топиков
sudo -u ossbs tee /opt/kafka/create-topics.sh << EOF
#!/bin/bash

KAFKA_HOME=/opt/kafka
BOOTSTRAP_SERVER=localhost:9092

# Функция создания топика
create_topic() {
    local topic_name=\$1
    local partitions=\$2
    local replication=\$3
    
    echo "Creating topic: \$topic_name"
    \$KAFKA_HOME/bin/kafka-topics.sh --create \
        --topic \$topic_name \
        --bootstrap-server \$BOOTSTRAP_SERVER \
        --partitions \$partitions \
        --replication-factor \$replication \
        --config compression.type=snappy \
        --config cleanup.policy=delete
}

# Создание топиков для OSS/BSS системы
create_topic "rating-requests" 6 1
create_topic "billing-events" 6 1
create_topic "audit-logs" 3 1
create_topic "diameter-messages" 6 1
create_topic "radius-messages" 6 1
create_topic "account-events" 3 1
create_topic "usage-events" 12 1
create_topic "notifications" 3 1
create_topic "dead-letter-queue" 3 1

echo "Topics created successfully"
EOF

sudo chmod +x /opt/kafka/create-topics.sh
sudo -u ossbs /opt/kafka/create-topics.sh
```

### Redis

#### Установка Redis

**Ubuntu/Debian:**
```bash
sudo apt install -y redis-server
```

**CentOS/RHEL:**
```bash
sudo yum install -y redis
```

#### Конфигурация Redis

```bash
sudo tee /etc/redis/redis.conf << EOF
# Network
bind 127.0.0.1
port 6379
timeout 300
tcp-keepalive 60

# General
daemonize yes
supervised systemd
pidfile /var/run/redis/redis-server.pid
loglevel notice
logfile /var/log/redis/redis-server.log

# Memory
maxmemory 2gb
maxmemory-policy allkeys-lru
maxmemory-samples 5

# Persistence
save 900 1
save 300 10
save 60 10000
stop-writes-on-bgsave-error yes
rdbcompression yes
rdbchecksum yes
dbfilename dump.rdb
dir /var/lib/redis

# Append only file
appendonly yes
appendfilename "appendonly.aof"
appendfsync everysec
no-appendfsync-on-rewrite no
auto-aof-rewrite-percentage 100
auto-aof-rewrite-min-size 64mb

# Security (установите пароль)
# requirepass your_redis_password

# Performance
hz 10
dynamic-hz yes
EOF

# Перезапуск Redis
sudo systemctl restart redis-server
sudo systemctl enable redis-server
```

## 🔨 Сборка приложения

### Сборка из исходного кода

```bash
# Переход в директорию проекта
cd /path/to/oss-bss-system

# Создание build директории
mkdir -p build
cd build

# Конфигурация CMake для production
cmake -DCMAKE_BUILD_TYPE=Release \
      -DCMAKE_INSTALL_PREFIX=/opt/ossbs \
      -DBUILD_TESTING=OFF \
      -DENABLE_METRICS=ON \
      -DENABLE_TRACING=ON \
      -DCMAKE_CXX_FLAGS="-march=native -O3" \
      ..

# Параллельная сборка
make -j$(nproc)

# Установка
sudo make install

# Создание конфигурационных файлов
sudo cp -r ../config/templates/* /opt/ossbs/config/
sudo chown -R ossbs:ossbs /opt/ossbs
```

### Создание systemd сервисов

```bash
# Rating Engine service
sudo tee /etc/systemd/system/ossbs-rating-engine.service << EOF
[Unit]
Description=OSS/BSS Rating Engine
After=network.target postgresql.service redis-server.service kafka.service
Wants=postgresql.service redis-server.service kafka.service

[Service]
Type=simple
User=ossbs
Group=ossbs
WorkingDirectory=/opt/ossbs
ExecStart=/opt/ossbs/bin/rating-engine --config /opt/ossbs/config/rating-engine.yml
ExecReload=/bin/kill -HUP \$MAINPID
Restart=always
RestartSec=5
LimitNOFILE=65536
Environment=LD_LIBRARY_PATH=/usr/local/lib

[Install]
WantedBy=multi-user.target
EOF

# Аналогично для других сервисов
sudo systemctl daemon-reload
sudo systemctl enable ossbs-rating-engine
```

## 🐳 Развертывание с Docker

### Подготовка к развертыванию

```bash
# Создание docker network
docker network create ossbs-network

# Создание volumes для persistent data
docker volume create postgres-data
docker volume create kafka-data
docker volume create redis-data
docker volume create prometheus-data
docker volume create grafana-data
```

### Конфигурация переменных окружения

```bash
# Создание .env файла для production
cat > .env << EOF
# Database
POSTGRES_USER=ossbs
POSTGRES_PASSWORD=$(openssl rand -base64 32)
POSTGRES_DB=ossbs_main

# Kafka
KAFKA_BOOTSTRAP_SERVERS=kafka:29092

# Redis  
REDIS_PASSWORD=$(openssl rand -base64 32)

# Monitoring
GRAFANA_PASSWORD=$(openssl rand -base64 32)

# Security
JWT_SECRET=$(openssl rand -base64 64)

# Performance
RATING_ENGINE_THREADS=16
BILLING_SERVICE_THREADS=8
CACHE_SIZE_MB=1024

# Logging
LOG_LEVEL=INFO
LOG_FORMAT=json
EOF

# Защита файла с паролями
chmod 600 .env
```

### Запуск инфраструктурных сервисов

```bash
# Запуск инфраструктуры
docker-compose -f docker-compose.infrastructure.yml up -d

# Ожидание готовности сервисов
echo "Waiting for services to be ready..."
sleep 60

# Проверка статуса
docker-compose -f docker-compose.infrastructure.yml ps
```

### Инициализация баз данных

```bash
# Запуск миграций
docker-compose run --rm db-migrator

# Создание начальных данных
docker-compose run --rm data-seeder
```

### Запуск приложений

```bash
# Запуск всех приложений
docker-compose up -d

# Проверка статуса
docker-compose ps

# Просмотр логов
docker-compose logs -f rating-engine
```

## ☸️ Развертывание в Kubernetes

### Подготовка кластера

```bash
# Добавление Helm репозиториев
helm repo add bitnami https://charts.bitnami.com/bitnami
helm repo add prometheus-community https://prometheus-community.github.io/helm-charts
helm repo add grafana https://grafana.github.io/helm-charts
helm repo update

# Создание namespace
kubectl create namespace ossbs

# Создание secrets
kubectl create secret generic ossbs-secrets \
    --from-literal=postgres-password="$(openssl rand -base64 32)" \
    --from-literal=redis-password="$(openssl rand -base64 32)" \
    --from-literal=jwt-secret="$(openssl rand -base64 64)" \
    --namespace ossbs
```

### Установка зависимостей

```bash
# PostgreSQL
helm install postgresql bitnami/postgresql \
    --namespace ossbs \
    --set auth.existingSecret=ossbs-secrets \
    --set auth.secretKeys.adminPasswordKey=postgres-password \
    --set auth.database=ossbs_main \
    --set primary.persistence.size=50Gi \
    --set primary.persistence.storageClass=fast-ssd

# Kafka
helm install kafka bitnami/kafka \
    --namespace ossbs \
    --set replicaCount=3 \
    --set persistence.size=20Gi \
    --set persistence.storageClass=fast-ssd \
    --set zookeeper.persistence.size=10Gi

# Redis
helm install redis bitnami/redis \
    --namespace ossbs \
    --set auth.existingSecret=ossbs-secrets \
    --set auth.existingSecretPasswordKey=redis-password \
    --set master.persistence.size=10Gi

# Monitoring
helm install monitoring prometheus-community/kube-prometheus-stack \
    --namespace ossbs \
    --set grafana.adminPassword="$(openssl rand -base64 32)"
```

### Развертывание приложений с Werf

```bash
# Настройка Werf
export WERF_REPO=registry.company.com/ossbs
export WERF_ENV=production

# Сборка и деплой
werf converge --repo $WERF_REPO --set env=$WERF_ENV

# Проверка статуса развертывания
kubectl get pods -n ossbs
kubectl get services -n ossbs
kubectl get ingress -n ossbs
```

### Настройка автоскалирования

```bash
# Установка metrics-server если не установлен
kubectl apply -f https://github.com/kubernetes-sigs/metrics-server/releases/latest/download/components.yaml

# HPA для Rating Engine
kubectl apply -f - << EOF
apiVersion: autoscaling/v2
kind: HorizontalPodAutoscaler
metadata:
  name: rating-engine-hpa
  namespace: ossbs
spec:
  scaleTargetRef:
    apiVersion: apps/v1
    kind: Deployment
    name: rating-engine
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
EOF

# VPA для автоматического управления ресурсами
kubectl apply -f - << EOF
apiVersion: autoscaling.k8s.io/v1
kind: VerticalPodAutoscaler
metadata:
  name: rating-engine-vpa
  namespace: ossbs
spec:
  targetRef:
    apiVersion: apps/v1
    kind: Deployment
    name: rating-engine
  updatePolicy:
    updateMode: "Auto"
  resourcePolicy:
    containerPolicies:
    - containerName: rating-engine
      maxAllowed:
        cpu: 4
        memory: 8Gi
      minAllowed:
        cpu: 500m
        memory: 1Gi
EOF
```

## 🔍 Мониторинг и настройка

### Настройка Prometheus alerts

```bash
# Применение правил алертов
kubectl apply -f monitoring/rules/ossbs-alerts.yml
```

### Настройка Grafana dashboards

```bash
# Импорт дашбордов
kubectl create configmap grafana-dashboards \
    --from-file=monitoring/grafana/dashboards/ \
    --namespace ossbs

# Настройка datasources
kubectl apply -f - << EOF
apiVersion: v1
kind: ConfigMap
metadata:
  name: grafana-datasources
  namespace: ossbs
data:
  datasources.yaml: |
    apiVersion: 1
    datasources:
    - name: Prometheus
      type: prometheus
      url: http://monitoring-prometheus-server:80
      access: proxy
      isDefault: true
    - name: PostgreSQL
      type: postgres
      url: postgresql:5432
      database: ossbs_main
      user: ossbs
      secureJsonData:
        password: \$__file{/etc/secrets/postgres-password}
EOF
```

### Проверка работоспособности

```bash
# Health checks
curl http://api-gateway.ossbs.svc.cluster.local:8080/health
curl http://rating-engine.ossbs.svc.cluster.local:8081/health
curl http://billing-service.ossbs.svc.cluster.local:8082/health

# Metrics
curl http://rating-engine.ossbs.svc.cluster.local:9091/metrics

# Test rating request
curl -X POST http://api-gateway.ossbs.svc.cluster.local:8080/api/v1/rating/rate \
    -H "Content-Type: application/json" \
    -d '{
        "session_id": "test-session-123",
        "account_id": "test-account-456",
        "service_type": 1,
        "duration": 60000,
        "destination": "+1234567890"
    }'
```

## 🛠️ Обслуживание и операции

### Резервное копирование

```bash
# Скрипт резервного копирования PostgreSQL
sudo tee /opt/ossbs/scripts/backup-db.sh << 'EOF'
#!/bin/bash

BACKUP_DIR="/opt/ossbs/backups"
TIMESTAMP=$(date +%Y%m%d_%H%M%S)
DATABASES=("ossbs_main" "ossbs_rating" "ossbs_billing" "ossbs_accounts" "ossbs_audit")

mkdir -p $BACKUP_DIR

for db in "${DATABASES[@]}"; do
    echo "Backing up $db..."
    pg_dump -h localhost -U ossbs -d $db | gzip > $BACKUP_DIR/${db}_${TIMESTAMP}.sql.gz
done

# Удаление старых бэкапов (старше 30 дней)
find $BACKUP_DIR -name "*.sql.gz" -mtime +30 -delete

echo "Backup completed: $TIMESTAMP"
EOF

chmod +x /opt/ossbs/scripts/backup-db.sh

# Добавление в crontab
(crontab -l 2>/dev/null; echo "0 2 * * * /opt/ossbs/scripts/backup-db.sh") | crontab -
```

### Ротация логов

```bash
# Конфигурация logrotate
sudo tee /etc/logrotate.d/ossbs << EOF
/opt/ossbs/logs/*.log {
    daily
    rotate 30
    compress
    delaycompress
    missingok
    notifempty
    sharedscripts
    postrotate
        systemctl reload ossbs-* || true
    endscript
}
EOF
```

### Мониторинг производительности

```bash
# Скрипт для мониторинга системы
sudo tee /opt/ossbs/scripts/monitor-system.sh << 'EOF'
#!/bin/bash

echo "=== System Performance Report ==="
echo "Generated at: $(date)"
echo

echo "=== CPU Usage ==="
top -bn1 | grep "Cpu(s)" | awk '{print $2}' | sed 's/%us,//'

echo "=== Memory Usage ==="
free -h

echo "=== Disk Usage ==="
df -h | grep -E "(/$|/opt|/var)"

echo "=== Network Connections ==="
ss -tuln | grep -E ":(5432|9092|6379|8080|8081|8082)"

echo "=== PostgreSQL Connections ==="
sudo -u postgres psql -c "SELECT count(*) as connections FROM pg_stat_activity;"

echo "=== Kafka Topics ==="
/opt/kafka/bin/kafka-topics.sh --list --bootstrap-server localhost:9092

echo "=== Redis Info ==="
redis-cli info memory | grep used_memory_human

echo "=== Service Status ==="
systemctl is-active postgresql redis-server kafka zookeeper ossbs-*
EOF

chmod +x /opt/ossbs/scripts/monitor-system.sh
```

## 🚨 Решение проблем

### Диагностика проблем

```bash
# Проверка статуса всех сервисов
systemctl status postgresql redis-server kafka zookeeper ossbs-*

# Проверка логов
journalctl -u ossbs-rating-engine -f
journalctl -u postgresql -f

# Проверка сетевого соединения
netstat -tlnp | grep -E ":(5432|9092|6379|8080)"

# Проверка использования ресурсов
htop
iotop
iftop
```

### Типичные проблемы и решения

#### Проблема: Rating Engine не запускается
```bash
# Проверка зависимостей
ldd /opt/ossbs/bin/rating-engine

# Проверка конфигурации
/opt/ossbs/bin/rating-engine --check-config

# Проверка подключения к БД
psql -h localhost -U ossbs -d ossbs_rating -c "SELECT 1;"
```

#### Проблема: Высокая нагрузка на БД
```bash
# Анализ медленных запросов
sudo -u postgres psql ossbs_main << EOF
SELECT query, mean_time, calls, total_time 
FROM pg_stat_statements 
ORDER BY total_time DESC 
LIMIT 10;
EOF

# Проверка блокировок
sudo -u postgres psql ossbs_main << EOF
SELECT 
    blocked_locks.pid AS blocked_pid,
    blocked_activity.usename AS blocked_user,
    blocking_locks.pid AS blocking_pid,
    blocking_activity.usename AS blocking_user,
    blocked_activity.query AS blocked_statement,
    blocking_activity.query AS current_statement_in_blocking_process
FROM pg_catalog.pg_locks blocked_locks
JOIN pg_catalog.pg_stat_activity blocked_activity ON blocked_activity.pid = blocked_locks.pid
JOIN pg_catalog.pg_locks blocking_locks ON blocking_locks.locktype = blocked_locks.locktype
JOIN pg_catalog.pg_stat_activity blocking_activity ON blocking_activity.pid = blocking_locks.pid
WHERE NOT blocked_locks.granted;
EOF
```

## 📋 Чек-лист после установки

### Проверка функциональности

- [ ] Все сервисы запущены и работают
- [ ] PostgreSQL принимает подключения
- [ ] Kafka топики созданы
- [ ] Redis отвечает на команды
- [ ] API Gateway доступен
- [ ] Rating Engine обрабатывает запросы
- [ ] Billing Service выполняет транзакции
- [ ] RADIUS/Diameter обработчики работают
- [ ] Метрики собираются в Prometheus
- [ ] Dashboards работают в Grafana
- [ ] Алерты настроены в AlertManager
- [ ] Логи пишутся и ротируются
- [ ] Backup задачи настроены

### Производительность

- [ ] Latency API запросов < 100ms (p99)
- [ ] Throughput > 10,000 RPS
- [ ] CPU usage < 70%
- [ ] Memory usage < 80%
- [ ] Disk I/O в норме
- [ ] Network utilization < 50%

### Безопасность

- [ ] Firewall настроен
- [ ] SSL/TLS сертификаты установлены
- [ ] Пароли изменены с дефолтных
- [ ] Доступ ограничен по IP
- [ ] Аудит логирование включено
- [ ] Регулярные updates настроены

---

Для получения дополнительной помощи:
- 📧 Email: support@company.com
- 💬 Slack: #ossbs-support
- 📊 Мониторинг: http://monitoring.company.com
- 📚 Документация: http://docs.company.com/ossbs
