# Multi-stage build для Rating Engine
FROM ubuntu:22.04 AS builder

# Установка зависимостей для сборки
RUN apt-get update && apt-get install -y \
    build-essential \
    cmake \
    git \
    pkg-config \
    libboost-all-dev \
    libpq-dev \
    libssl-dev \
    librdkafka-dev \
    libhiredis-dev \
    libpoco-dev \
    && rm -rf /var/lib/apt/lists/*

# Создание директории для сборки
WORKDIR /build

# Копирование исходного кода
COPY . .

# Сборка приложения
RUN mkdir build && cd build && \
    cmake -DCMAKE_BUILD_TYPE=Release \
          -DBUILD_TESTING=OFF \
          -DENABLE_METRICS=ON \
          -DENABLE_TRACING=ON \
          .. && \
    make -j$(nproc) rating-engine

# Production образ
FROM ubuntu:22.04

# Установка runtime зависимостей
RUN apt-get update && apt-get install -y \
    libboost-system1.74.0 \
    libboost-thread1.74.0 \
    libboost-filesystem1.74.0 \
    libboost-program-options1.74.0 \
    libboost-log1.74.0 \
    libboost-chrono1.74.0 \
    libboost-regex1.74.0 \
    libboost-serialization1.74.0 \
    libpq5 \
    libssl3 \
    librdkafka1 \
    libhiredis0.14 \
    libpoco-foundation70 \
    libpoco-net70 \
    libpoco-netssl70 \
    libpoco-json70 \
    libpoco-xml70 \
    ca-certificates \
    && rm -rf /var/lib/apt/lists/*

# Создание пользователя ossbs
RUN groupadd -r ossbs && useradd -r -g ossbs ossbs

# Создание директорий
RUN mkdir -p /opt/ossbs/{bin,config,logs,data} && \
    chown -R ossbs:ossbs /opt/ossbs

# Копирование бинарного файла
COPY --from=builder /build/build/src/rating-engine/rating-engine /opt/ossbs/bin/

# Копирование конфигурационных файлов
COPY config/templates/rating-engine.yml /opt/ossbs/config/
COPY scripts/docker/rating-engine-entrypoint.sh /opt/ossbs/bin/
RUN chmod +x /opt/ossbs/bin/rating-engine-entrypoint.sh

# Настройка пользователя и прав
USER ossbs

# Экспорт портов
EXPOSE 8081 9091

# Healthcheck
HEALTHCHECK --interval=30s --timeout=10s --start-period=5s --retries=3 \
    CMD curl -f http://localhost:8081/health || exit 1

# Рабочая директория
WORKDIR /opt/ossbs

# Переменные окружения
ENV SERVICE_NAME=rating-engine
ENV LOG_LEVEL=INFO
ENV METRICS_ENABLED=true
ENV TRACING_ENABLED=true

# Entrypoint
ENTRYPOINT ["/opt/ossbs/bin/rating-engine-entrypoint.sh"]
CMD ["/opt/ossbs/bin/rating-engine"]
