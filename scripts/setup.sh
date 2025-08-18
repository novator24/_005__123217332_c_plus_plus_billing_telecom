#!/bin/bash

# OSS/BSS System Setup Script
# Автоматическая установка и настройка системы

set -euo pipefail

# Цвета для вывода
RED='\033[0;31m'
GREEN='\033[0;32m'
YELLOW='\033[1;33m'
BLUE='\033[0;34m'
NC='\033[0m' # No Color

# Функции для логирования
log_info() {
    echo -e "${BLUE}[INFO]${NC} $1"
}

log_success() {
    echo -e "${GREEN}[SUCCESS]${NC} $1"
}

log_warning() {
    echo -e "${YELLOW}[WARNING]${NC} $1"
}

log_error() {
    echo -e "${RED}[ERROR]${NC} $1"
}

# Проверка прав sudo
check_sudo() {
    if [[ $EUID -eq 0 ]]; then
        log_error "Не запускайте этот скрипт с правами root"
        exit 1
    fi
    
    if ! sudo -n true 2>/dev/null; then
        log_info "Требуются права sudo для установки пакетов"
        sudo -v
    fi
}

# Определение ОС
detect_os() {
    if [[ -f /etc/os-release ]]; then
        . /etc/os-release
        OS=$NAME
        VERSION=$VERSION_ID
    else
        log_error "Не удается определить операционную систему"
        exit 1
    fi
    
    log_info "Detected OS: $OS $VERSION"
}

# Установка базовых зависимостей для Ubuntu/Debian
install_dependencies_ubuntu() {
    log_info "Updating package lists..."
    sudo apt update
    
    log_info "Installing build dependencies..."
    sudo apt install -y \
        build-essential \
        cmake \
        git \
        curl \
        wget \
        pkg-config \
        libboost-all-dev \
        libpq-dev \
        libssl-dev \
        librdkafka-dev \
        libhiredis-dev \
        libpoco-dev \
        postgresql-client \
        redis-tools \
        python3 \
        python3-pip \
        jq \
        htop \
        net-tools \
        telnet \
        dnsutils
        
    log_success "Base dependencies installed"
}

# Установка базовых зависимостей для CentOS/RHEL
install_dependencies_centos() {
    log_info "Installing EPEL repository..."
    sudo yum install -y epel-release
    
    log_info "Installing development tools..."
    sudo yum groupinstall -y "Development Tools"
    
    log_info "Installing build dependencies..."
    sudo yum install -y \
        cmake3 \
        git \
        curl \
        wget \
        boost-devel \
        postgresql-devel \
        openssl-devel \
        librdkafka-devel \
        hiredis-devel \
        poco-devel \
        postgresql \
        redis \
        python3 \
        python3-pip \
        jq \
        htop \
        net-tools \
        telnet \
        bind-utils
        
    # Создание symlink для cmake
    sudo ln -sf /usr/bin/cmake3 /usr/bin/cmake 2>/dev/null || true
    
    log_success "Base dependencies installed"
}

# Установка Docker
install_docker() {
    if command -v docker &> /dev/null; then
        log_info "Docker already installed"
        return 0
    fi
    
    log_info "Installing Docker..."
    
    # Удаление старых версий
    sudo apt remove -y docker docker-engine docker.io containerd runc 2>/dev/null || true
    
    # Установка через convenience script
    curl -fsSL https://get.docker.com -o get-docker.sh
    sudo sh get-docker.sh
    rm get-docker.sh
    
    # Добавление пользователя в группу docker
    sudo usermod -aG docker $USER
    
    log_success "Docker installed"
    log_warning "Please log out and log back in for docker group changes to take effect"
}

# Установка Docker Compose
install_docker_compose() {
    if command -v docker-compose &> /dev/null; then
        log_info "Docker Compose already installed"
        return 0
    fi
    
    log_info "Installing Docker Compose..."
    
    COMPOSE_VERSION="v2.20.0"
    sudo curl -L "https://github.com/docker/compose/releases/download/${COMPOSE_VERSION}/docker-compose-$(uname -s)-$(uname -m)" \
        -o /usr/local/bin/docker-compose
    sudo chmod +x /usr/local/bin/docker-compose
    
    # Создание symlink
    sudo ln -sf /usr/local/bin/docker-compose /usr/bin/docker-compose
    
    log_success "Docker Compose installed"
}

# Установка kubectl
install_kubectl() {
    if command -v kubectl &> /dev/null; then
        log_info "kubectl already installed"
        return 0
    fi
    
    log_info "Installing kubectl..."
    
    curl -LO "https://dl.k8s.io/release/$(curl -L -s https://dl.k8s.io/release/stable.txt)/bin/linux/amd64/kubectl"
    curl -LO "https://dl.k8s.io/$(curl -L -s https://dl.k8s.io/release/stable.txt)/bin/linux/amd64/kubectl.sha256"
    
    echo "$(cat kubectl.sha256)  kubectl" | sha256sum --check
    
    sudo install -o root -g root -m 0755 kubectl /usr/local/bin/kubectl
    rm kubectl kubectl.sha256
    
    log_success "kubectl installed"
}

# Установка Helm
install_helm() {
    if command -v helm &> /dev/null; then
        log_info "Helm already installed"
        return 0
    fi
    
    log_info "Installing Helm..."
    
    curl https://raw.githubusercontent.com/helm/helm/main/scripts/get-helm-3 | bash
    
    log_success "Helm installed"
}

# Установка Werf
install_werf() {
    if command -v werf &> /dev/null; then
        log_info "Werf already installed"
        return 0
    fi
    
    log_info "Installing Werf..."
    
    curl -sSL https://werf.io/install.sh | bash -s -- --ci
    
    # Добавление в PATH
    echo 'export PATH="$HOME/.werf/bin:$PATH"' >> ~/.bashrc
    export PATH="$HOME/.werf/bin:$PATH"
    
    log_success "Werf installed"
}

# Создание директорий проекта
create_project_directories() {
    log_info "Creating project directories..."
    
    PROJECT_ROOT="$(pwd)"
    
    # Основные директории
    mkdir -p {config,logs,data,backups}
    mkdir -p {scripts/{build,deploy,monitoring},tools}
    
    # Права доступа
    chmod 755 scripts/{build,deploy,monitoring}
    chmod 755 tools
    
    log_success "Project directories created"
}

# Настройка Git hooks
setup_git_hooks() {
    if [[ ! -d .git ]]; then
        log_warning "Not a git repository, skipping git hooks setup"
        return 0
    fi
    
    log_info "Setting up git hooks..."
    
    # Создание директории для hooks
    mkdir -p .githooks
    
    # Pre-commit hook для проверки кода
    cat > .githooks/pre-commit << 'EOF'
#!/bin/bash

# Pre-commit hook для OSS/BSS проекта

# Проверка C++ кода с помощью clang-format
check_cpp_format() {
    local files=$(git diff --cached --name-only --diff-filter=ACM | grep -E '\.(cpp|hpp|c|h)$')
    
    if [[ -n "$files" ]]; then
        echo "Checking C++ code formatting..."
        
        for file in $files; do
            if ! clang-format --dry-run --Werror "$file" >/dev/null 2>&1; then
                echo "❌ $file is not properly formatted"
                echo "Run: clang-format -i $file"
                exit 1
            fi
        done
        
        echo "✅ C++ code formatting is correct"
    fi
}

# Проверка YAML файлов
check_yaml_format() {
    local files=$(git diff --cached --name-only --diff-filter=ACM | grep -E '\.(yml|yaml)$')
    
    if [[ -n "$files" ]]; then
        echo "Checking YAML syntax..."
        
        for file in $files; do
            if ! python3 -c "import yaml; yaml.safe_load(open('$file'))" 2>/dev/null; then
                echo "❌ $file has invalid YAML syntax"
                exit 1
            fi
        done
        
        echo "✅ YAML syntax is correct"
    fi
}

# Проверка размера коммита
check_commit_size() {
    local added_lines=$(git diff --cached --numstat | awk '{sum += $1} END {print sum+0}')
    local deleted_lines=$(git diff --cached --numstat | awk '{sum += $2} END {print sum+0}')
    local total_changes=$((added_lines + deleted_lines))
    
    if [[ $total_changes -gt 1000 ]]; then
        echo "⚠️  Large commit detected ($total_changes lines changed)"
        echo "Consider splitting into smaller commits"
    fi
}

# Выполнение проверок
check_cpp_format
check_yaml_format
check_commit_size

echo "✅ Pre-commit checks passed"
EOF

    # Сделать hook исполняемым
    chmod +x .githooks/pre-commit
    
    # Настроить Git для использования наших hooks
    git config core.hooksPath .githooks
    
    log_success "Git hooks configured"
}

# Настройка окружения разработки
setup_development_environment() {
    log_info "Setting up development environment..."
    
    # Создание файла с переменными окружения
    cat > .env.example << 'EOF'
# OSS/BSS System Environment Variables

# Database
POSTGRES_HOST=localhost
POSTGRES_PORT=5432
POSTGRES_USER=ossbs
POSTGRES_PASSWORD=ossbs_password
POSTGRES_DB=ossbs_main

# Kafka
KAFKA_BOOTSTRAP_SERVERS=localhost:9092
KAFKA_ZOOKEEPER_CONNECT=localhost:2181

# Redis
REDIS_HOST=localhost
REDIS_PORT=6379
REDIS_PASSWORD=

# Logging
LOG_LEVEL=INFO
LOG_FORMAT=json

# Metrics
METRICS_ENABLED=true
PROMETHEUS_PORT=9090

# Tracing
TRACING_ENABLED=true
JAEGER_ENDPOINT=http://localhost:14268/api/traces

# Security
JWT_SECRET=your-jwt-secret-key
JWT_EXPIRES_IN=3600

# Rate Limiting
RATE_LIMIT_RPS=1000
BURST_SIZE=100

# Performance
WORKER_THREADS=8
CONNECTION_POOL_SIZE=20
CACHE_SIZE_MB=512
EOF

    # Копирование для локальной разработки
    if [[ ! -f .env ]]; then
        cp .env.example .env
        log_info "Created .env file from template. Please update with your values."
    fi
    
    # Создание конфигурационных файлов
    mkdir -p config/local
    
    # Настройка для локальной разработки
    cat > config/local/docker-compose.override.yml << 'EOF'
version: '3.8'

# Override для локальной разработки
services:
  rating-engine:
    environment:
      - LOG_LEVEL=DEBUG
    volumes:
      - ./logs:/opt/ossbs/logs
    ports:
      - "8081:8081"
      
  postgresql:
    ports:
      - "5432:5432"
    environment:
      - POSTGRES_PASSWORD=dev_password
      
  kafka:
    ports:
      - "9092:9092"
      
  redis:
    ports:
      - "6379:6379"
EOF
    
    log_success "Development environment configured"
}

# Проверка зависимостей C++
check_cpp_dependencies() {
    log_info "Checking C++ dependencies..."
    
    local missing_deps=()
    
    # Проверка компилятора
    if ! command -v g++ &> /dev/null; then
        missing_deps+=("g++")
    fi
    
    # Проверка CMake
    if ! command -v cmake &> /dev/null; then
        missing_deps+=("cmake")
    fi
    
    # Проверка pkg-config
    if ! command -v pkg-config &> /dev/null; then
        missing_deps+=("pkg-config")
    fi
    
    # Проверка библиотек через pkg-config
    local libs=("libpq" "openssl" "librdkafka")
    for lib in "${libs[@]}"; do
        if ! pkg-config --exists "$lib" 2>/dev/null; then
            missing_deps+=("$lib")
        fi
    done
    
    if [[ ${#missing_deps[@]} -gt 0 ]]; then
        log_error "Missing dependencies: ${missing_deps[*]}"
        log_info "Run the script with --install-deps to install them"
        return 1
    fi
    
    log_success "All C++ dependencies are available"
}

# Сборка проекта
build_project() {
    log_info "Building project..."
    
    if [[ ! -f CMakeLists.txt ]]; then
        log_error "CMakeLists.txt not found. Are you in the project root?"
        return 1
    fi
    
    # Создание build директории
    mkdir -p build
    cd build
    
    # Конфигурация CMake
    log_info "Configuring CMake..."
    cmake -DCMAKE_BUILD_TYPE=Debug \
          -DBUILD_TESTING=ON \
          -DENABLE_COVERAGE=OFF \
          -DENABLE_METRICS=ON \
          -DENABLE_TRACING=ON \
          ..
    
    # Сборка
    log_info "Building..."
    make -j$(nproc)
    
    cd ..
    log_success "Project built successfully"
}

# Тестирование
run_tests() {
    log_info "Running tests..."
    
    if [[ ! -d build ]]; then
        log_error "Build directory not found. Build the project first."
        return 1
    fi
    
    cd build
    
    # Unit tests
    if make test; then
        log_success "All tests passed"
    else
        log_error "Some tests failed"
        cd ..
        return 1
    fi
    
    cd ..
}

# Создание примера конфигурации
create_sample_configs() {
    log_info "Creating sample configuration files..."
    
    mkdir -p config/templates
    
    # Rating Engine конфигурация
    cat > config/templates/rating-engine.yml << 'EOF'
server:
  host: "0.0.0.0"
  port: 8081
  threads: 8
  max_connections: 1000

database:
  host: "${POSTGRES_HOST:-localhost}"
  port: ${POSTGRES_PORT:-5432}
  database: "${POSTGRES_DB:-ossbs_rating}"
  username: "${POSTGRES_USER:-ossbs}"
  password: "${POSTGRES_PASSWORD:-password}"
  pool_size: 20
  connection_timeout: 30s

kafka:
  bootstrap_servers: "${KAFKA_BOOTSTRAP_SERVERS:-localhost:9092}"
  topics:
    rating_requests: "rating-requests"
    billing_events: "billing-events"
  producer:
    batch_size: 16384
    linger_ms: 5
    compression_type: "snappy"

cache:
  redis_url: "redis://${REDIS_HOST:-localhost}:${REDIS_PORT:-6379}"
  ttl: 3600s
  max_memory: "512MB"

logging:
  level: "${LOG_LEVEL:-INFO}"
  format: "${LOG_FORMAT:-json}"
  file: "/opt/ossbs/logs/rating-engine.log"
  max_size: "100MB"
  max_files: 10

metrics:
  enabled: ${METRICS_ENABLED:-true}
  port: 9091
  path: "/metrics"
EOF

    log_success "Sample configurations created"
}

# Показать справку
show_help() {
    cat << EOF
OSS/BSS System Setup Script

Usage: $0 [OPTIONS]

Options:
    -h, --help              Show this help message
    --install-deps          Install system dependencies
    --install-docker        Install Docker and Docker Compose
    --install-k8s-tools     Install Kubernetes tools (kubectl, helm, werf)
    --setup-dev             Setup development environment
    --build                 Build the project
    --test                  Run tests
    --check-deps            Check C++ dependencies
    --all                   Perform all setup steps

Examples:
    $0 --all                # Full setup
    $0 --install-deps --build --test
    $0 --setup-dev          # Setup only development environment

EOF
}

# Основная функция
main() {
    local install_deps=false
    local install_docker=false
    local install_k8s_tools=false
    local setup_dev=false
    local build_proj=false
    local run_tests_flag=false
    local check_deps_flag=false
    local all_steps=false
    
    # Парсинг аргументов
    while [[ $# -gt 0 ]]; do
        case $1 in
            -h|--help)
                show_help
                exit 0
                ;;
            --install-deps)
                install_deps=true
                shift
                ;;
            --install-docker)
                install_docker=true
                shift
                ;;
            --install-k8s-tools)
                install_k8s_tools=true
                shift
                ;;
            --setup-dev)
                setup_dev=true
                shift
                ;;
            --build)
                build_proj=true
                shift
                ;;
            --test)
                run_tests_flag=true
                shift
                ;;
            --check-deps)
                check_deps_flag=true
                shift
                ;;
            --all)
                all_steps=true
                shift
                ;;
            *)
                log_error "Unknown option: $1"
                show_help
                exit 1
                ;;
        esac
    done
    
    # Если указан --all, включить все опции
    if [[ "$all_steps" == true ]]; then
        install_deps=true
        install_docker=true
        install_k8s_tools=true
        setup_dev=true
        build_proj=true
        run_tests_flag=true
    fi
    
    # Если никакие опции не указаны, показать помощь
    if [[ "$install_deps" == false && "$install_docker" == false && 
          "$install_k8s_tools" == false && "$setup_dev" == false && 
          "$build_proj" == false && "$run_tests_flag" == false && 
          "$check_deps_flag" == false ]]; then
        show_help
        exit 1
    fi
    
    log_info "Starting OSS/BSS system setup..."
    
    check_sudo
    detect_os
    
    # Выполнение выбранных шагов
    if [[ "$install_deps" == true ]]; then
        case "$OS" in
            "Ubuntu"*|"Debian"*)
                install_dependencies_ubuntu
                ;;
            "CentOS"*|"Red Hat"*|"Rocky"*)
                install_dependencies_centos
                ;;
            *)
                log_warning "Unsupported OS: $OS. You may need to install dependencies manually."
                ;;
        esac
    fi
    
    if [[ "$install_docker" == true ]]; then
        install_docker
        install_docker_compose
    fi
    
    if [[ "$install_k8s_tools" == true ]]; then
        install_kubectl
        install_helm
        install_werf
    fi
    
    if [[ "$setup_dev" == true ]]; then
        create_project_directories
        setup_git_hooks
        setup_development_environment
        create_sample_configs
    fi
    
    if [[ "$check_deps_flag" == true ]]; then
        check_cpp_dependencies
    fi
    
    if [[ "$build_proj" == true ]]; then
        check_cpp_dependencies || {
            log_error "Cannot build: missing dependencies"
            exit 1
        }
        build_project
    fi
    
    if [[ "$run_tests_flag" == true ]]; then
        run_tests
    fi
    
    log_success "Setup completed successfully!"
    
    # Показать следующие шаги
    cat << EOF

🎉 Setup completed! Next steps:

1. If Docker was installed, log out and log back in for group changes
2. Update .env file with your configuration
3. Start development environment:
   docker-compose -f docker-compose.yml -f config/local/docker-compose.override.yml up -d

4. Build and test:
   ./scripts/build.sh
   ./scripts/test.sh

5. Access services:
   - API Gateway: http://localhost:8080
   - Prometheus: http://localhost:9090
   - Grafana: http://localhost:3000

For more information, see README.md and docs/

EOF
}

# Запуск основной функции
main "$@"
