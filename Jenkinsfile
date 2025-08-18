pipeline {
    agent any
    
    options {
        buildDiscarder(logRotator(numToKeepStr: '30'))
        timeout(time: 60, unit: 'MINUTES')
        skipStagesAfterUnstable()
        ansiColor('xterm')
    }
    
    environment {
        DOCKER_REGISTRY = credentials('docker-registry-url')
        DOCKER_CREDENTIALS = credentials('docker-registry-credentials')
        KUBECONFIG = credentials('kubeconfig')
        SONAR_TOKEN = credentials('sonar-token')
        
        PROJECT_NAME = 'oss-bss-system'
        BUILD_VERSION = "${env.BUILD_NUMBER}-${env.GIT_COMMIT.take(8)}"
        DOCKER_TAG = "${env.BRANCH_NAME == 'main' ? 'latest' : env.BRANCH_NAME}-${BUILD_VERSION}"
        
        // Сервисы для сборки
        SERVICES = 'rating-engine,billing-service,account-manager,radius-handler,diameter-handler,audit-service,api-gateway'
    }
    
    stages {
        stage('Checkout') {
            steps {
                script {
                    // Очистка workspace
                    deleteDir()
                    
                    // Checkout кода
                    checkout scm
                    
                    // Установка Git hooks
                    sh '''
                        git config --local core.hooksPath .githooks
                        chmod +x .githooks/*
                    '''
                    
                    // Информация о сборке
                    echo "Building ${PROJECT_NAME} version ${BUILD_VERSION}"
                    echo "Git commit: ${env.GIT_COMMIT}"
                    echo "Branch: ${env.BRANCH_NAME}"
                }
            }
        }
        
        stage('Environment Setup') {
            parallel {
                stage('Install Dependencies') {
                    steps {
                        sh '''
                            # Установка build зависимостей
                            sudo apt-get update
                            sudo apt-get install -y \
                                build-essential cmake git pkg-config \
                                libboost-all-dev libpq-dev libssl-dev \
                                librdkafka-dev libhiredis-dev libpoco-dev \
                                clang-tidy cppcheck valgrind \
                                lcov gcovr
                                
                            # Установка Docker если не установлен
                            if ! command -v docker &> /dev/null; then
                                curl -fsSL https://get.docker.com -o get-docker.sh
                                sh get-docker.sh
                            fi
                            
                            # Установка Docker Compose
                            if ! command -v docker-compose &> /dev/null; then
                                sudo curl -L "https://github.com/docker/compose/releases/download/v2.20.0/docker-compose-$(uname -s)-$(uname -m)" \
                                    -o /usr/local/bin/docker-compose
                                sudo chmod +x /usr/local/bin/docker-compose
                            fi
                        '''
                    }
                }
                
                stage('Setup Test Environment') {
                    steps {
                        sh '''
                            # Создание тестовой базы данных
                            docker run -d --name test-postgres \
                                -e POSTGRES_DB=ossbs_test \
                                -e POSTGRES_USER=test \
                                -e POSTGRES_PASSWORD=test \
                                -p 5433:5432 \
                                postgres:15-alpine
                                
                            # Создание тестового Kafka
                            docker run -d --name test-zookeeper \
                                -e ZOOKEEPER_CLIENT_PORT=2182 \
                                -e ZOOKEEPER_TICK_TIME=2000 \
                                -p 2182:2182 \
                                confluentinc/cp-zookeeper:7.4.0
                                
                            docker run -d --name test-kafka \
                                -e KAFKA_BROKER_ID=1 \
                                -e KAFKA_ZOOKEEPER_CONNECT=localhost:2182 \
                                -e KAFKA_ADVERTISED_LISTENERS=PLAINTEXT://localhost:9093 \
                                -e KAFKA_LISTENER_SECURITY_PROTOCOL_MAP=PLAINTEXT:PLAINTEXT \
                                -e KAFKA_OFFSETS_TOPIC_REPLICATION_FACTOR=1 \
                                -p 9093:9093 \
                                confluentinc/cp-kafka:7.4.0
                                
                            # Ожидание готовности сервисов
                            sleep 30
                        '''
                    }
                }
            }
        }
        
        stage('Code Quality') {
            parallel {
                stage('Static Analysis') {
                    steps {
                        sh '''
                            mkdir -p build-analysis
                            cd build-analysis
                            
                            # Конфигурация для анализа
                            cmake -DCMAKE_BUILD_TYPE=Debug \
                                  -DBUILD_TESTING=ON \
                                  -DENABLE_COVERAGE=ON \
                                  -DCMAKE_EXPORT_COMPILE_COMMANDS=ON \
                                  ..
                            
                            # Clang-tidy анализ
                            echo "Running clang-tidy..."
                            find ../src -name "*.cpp" -exec clang-tidy {} -p . \\; > clang-tidy-report.txt 2>&1 || true
                            
                            # Cppcheck анализ
                            echo "Running cppcheck..."
                            cppcheck --project=compile_commands.json \
                                     --enable=all \
                                     --std=c++20 \
                                     --xml \
                                     --xml-version=2 \
                                     --output-file=cppcheck-report.xml 2>&1 || true
                        '''
                        
                        // Публикация результатов
                        publishHTML([
                            allowMissing: false,
                            alwaysLinkToLastBuild: true,
                            keepAll: true,
                            reportDir: 'build-analysis',
                            reportFiles: 'clang-tidy-report.txt',
                            reportName: 'Clang-Tidy Report'
                        ])
                        
                        recordIssues(
                            enabledForFailure: true,
                            aggregatingResults: true,
                            tools: [cppCheck(pattern: 'build-analysis/cppcheck-report.xml')]
                        )
                    }
                }
                
                stage('SonarQube Analysis') {
                    when {
                        anyOf {
                            branch 'main'
                            branch 'develop'
                            changeRequest()
                        }
                    }
                    steps {
                        script {
                            def scannerHome = tool 'SonarQube Scanner'
                            withSonarQubeEnv('SonarQube') {
                                sh """
                                    ${scannerHome}/bin/sonar-scanner \
                                        -Dsonar.projectKey=${PROJECT_NAME} \
                                        -Dsonar.projectName="${PROJECT_NAME}" \
                                        -Dsonar.projectVersion=${BUILD_VERSION} \
                                        -Dsonar.sources=src,include \
                                        -Dsonar.exclusions=tests/**,build*/** \
                                        -Dsonar.cfamily.build-wrapper-output=build-wrapper-output \
                                        -Dsonar.cfamily.cache.enabled=true \
                                        -Dsonar.cfamily.threads=4
                                """
                            }
                        }
                    }
                }
            }
        }
        
        stage('Build') {
            steps {
                sh '''
                    # Создание директории сборки
                    mkdir -p build
                    cd build
                    
                    # Конфигурация CMake
                    cmake -DCMAKE_BUILD_TYPE=Release \
                          -DBUILD_TESTING=ON \
                          -DENABLE_COVERAGE=OFF \
                          -DENABLE_METRICS=ON \
                          -DENABLE_TRACING=ON \
                          ..
                    
                    # Сборка всех сервисов
                    echo "Building all services..."
                    make -j$(nproc)
                    
                    # Проверка сборки
                    echo "Verifying build artifacts..."
                    for service in $(echo $SERVICES | tr ',' ' '); do
                        if [ ! -f "src/$service/$service" ]; then
                            echo "ERROR: $service binary not found!"
                            exit 1
                        fi
                        echo "✓ $service built successfully"
                    done
                '''
                
                // Архивирование артефактов
                archiveArtifacts(
                    artifacts: 'build/src/**/bin/*',
                    allowEmptyArchive: false,
                    fingerprint: true
                )
            }
        }
        
        stage('Test') {
            parallel {
                stage('Unit Tests') {
                    steps {
                        sh '''
                            cd build
                            
                            # Запуск unit тестов
                            echo "Running unit tests..."
                            make test ARGS="--output-on-failure --parallel $(nproc)"
                            
                            # Генерация отчетов
                            if [ -f "tests/unit/test_results.xml" ]; then
                                cp tests/unit/test_results.xml ../unit-test-results.xml
                            fi
                        '''
                        
                        // Публикация результатов тестов
                        publishTestResults(
                            testResultsPattern: 'unit-test-results.xml',
                            allowEmptyResults: true
                        )
                    }
                }
                
                stage('Integration Tests') {
                    steps {
                        sh '''
                            cd build
                            
                            # Конфигурация для интеграционных тестов
                            export TEST_DATABASE_URL="postgresql://test:test@localhost:5433/ossbs_test"
                            export TEST_KAFKA_BOOTSTRAP_SERVERS="localhost:9093"
                            export TEST_REDIS_URL="redis://localhost:6380"
                            
                            # Запуск интеграционных тестов
                            echo "Running integration tests..."
                            make integration-test ARGS="--output-on-failure"
                        '''
                    }
                }
                
                stage('Performance Tests') {
                    when {
                        anyOf {
                            branch 'main'
                            branch 'develop'
                        }
                    }
                    steps {
                        sh '''
                            cd build
                            
                            # Запуск performance тестов
                            echo "Running performance tests..."
                            make performance-test
                            
                            # Генерация отчетов производительности
                            if [ -d "tests/performance/results" ]; then
                                tar -czf performance-results.tar.gz tests/performance/results/
                            fi
                        '''
                        
                        archiveArtifacts(
                            artifacts: 'build/performance-results.tar.gz',
                            allowEmptyArchive: true
                        )
                    }
                }
            }
        }
        
        stage('Security Scan') {
            parallel {
                stage('Dependency Check') {
                    steps {
                        sh '''
                            # OWASP Dependency Check
                            if command -v dependency-check &> /dev/null; then
                                dependency-check \
                                    --project ${PROJECT_NAME} \
                                    --scan . \
                                    --format XML \
                                    --out dependency-check-report.xml
                            fi
                        '''
                    }
                }
                
                stage('Container Security') {
                    when {
                        anyOf {
                            branch 'main'
                            branch 'develop'
                        }
                    }
                    steps {
                        sh '''
                            # Сборка Docker образов для сканирования
                            docker build -t ${PROJECT_NAME}/rating-engine:security-scan \
                                        -f docker/rating-engine/Dockerfile .
                            
                            # Trivy сканирование образов
                            if command -v trivy &> /dev/null; then
                                trivy image --format json \
                                      --output trivy-report.json \
                                      ${PROJECT_NAME}/rating-engine:security-scan
                            fi
                        '''
                    }
                }
            }
        }
        
        stage('Docker Build') {
            when {
                anyOf {
                    branch 'main'
                    branch 'develop'
                    changeRequest()
                }
            }
            steps {
                script {
                    def services = env.SERVICES.split(',')
                    def buildSteps = [:]
                    
                    services.each { service ->
                        buildSteps[service] = {
                            sh """
                                echo "Building Docker image for ${service}..."
                                docker build \
                                    -t ${DOCKER_REGISTRY}/${PROJECT_NAME}/${service}:${DOCKER_TAG} \
                                    -t ${DOCKER_REGISTRY}/${PROJECT_NAME}/${service}:${BUILD_VERSION} \
                                    -f docker/${service}/Dockerfile \
                                    --build-arg BUILD_VERSION=${BUILD_VERSION} \
                                    --build-arg GIT_COMMIT=${env.GIT_COMMIT} \
                                    .
                                
                                echo "Testing ${service} image..."
                                docker run --rm \
                                    ${DOCKER_REGISTRY}/${PROJECT_NAME}/${service}:${DOCKER_TAG} \
                                    --version
                            """
                        }
                    }
                    
                    parallel buildSteps
                }
            }
        }
        
        stage('Docker Push') {
            when {
                anyOf {
                    branch 'main'
                    branch 'develop'
                }
            }
            steps {
                script {
                    docker.withRegistry("https://${DOCKER_REGISTRY}", "${DOCKER_CREDENTIALS}") {
                        def services = env.SERVICES.split(',')
                        
                        services.each { service ->
                            sh """
                                echo "Pushing ${service} image..."
                                docker push ${DOCKER_REGISTRY}/${PROJECT_NAME}/${service}:${DOCKER_TAG}
                                docker push ${DOCKER_REGISTRY}/${PROJECT_NAME}/${service}:${BUILD_VERSION}
                            """
                        }
                    }
                }
            }
        }
        
        stage('Deploy to Staging') {
            when {
                branch 'develop'
            }
            steps {
                sh '''
                    echo "Deploying to staging environment..."
                    
                    # Настройка kubectl
                    export KUBECONFIG=${KUBECONFIG}
                    
                    # Обновление Helm values для staging
                    sed -i "s/tag: .*/tag: ${DOCKER_TAG}/" k8s/helm/values-staging.yaml
                    
                    # Деплой через Helm
                    helm upgrade --install ${PROJECT_NAME}-staging \
                        k8s/helm/ossbs-chart \
                        -f k8s/helm/values-staging.yaml \
                        --namespace ossbs-staging \
                        --create-namespace \
                        --wait \
                        --timeout 10m
                    
                    # Проверка деплоя
                    kubectl get pods -n ossbs-staging
                    kubectl rollout status deployment -n ossbs-staging --timeout=300s
                '''
            }
        }
        
        stage('Smoke Tests') {
            when {
                anyOf {
                    branch 'main'
                    branch 'develop'
                }
            }
            steps {
                sh '''
                    echo "Running smoke tests..."
                    
                    # Настройка среды для тестов
                    export STAGING_BASE_URL="http://ossbs-staging.example.com"
                    
                    # Запуск smoke тестов
                    cd tests/smoke
                    ./run-smoke-tests.sh
                '''
                
                publishTestResults(
                    testResultsPattern: 'tests/smoke/smoke-test-results.xml',
                    allowEmptyResults: true
                )
            }
        }
        
        stage('Deploy to Production') {
            when {
                allOf {
                    branch 'main'
                    environment name: 'DEPLOY_TO_PROD', value: 'true'
                }
            }
            steps {
                timeout(time: 5, unit: 'MINUTES') {
                    input message: 'Deploy to Production?', 
                          ok: 'Deploy',
                          submitterParameter: 'APPROVER'
                }
                
                sh '''
                    echo "Deploying to production environment..."
                    echo "Approved by: ${APPROVER}"
                    
                    # Blue-Green деплой
                    ./scripts/deploy/blue-green-deploy.sh \
                        --registry ${DOCKER_REGISTRY} \
                        --project ${PROJECT_NAME} \
                        --tag ${DOCKER_TAG} \
                        --namespace ossbs-production
                    
                    # Верификация деплоя
                    ./scripts/deploy/verify-deployment.sh --namespace ossbs-production
                '''
            }
        }
    }
    
    post {
        always {
            script {
                // Очистка тестовых контейнеров
                sh '''
                    docker rm -f test-postgres test-kafka test-zookeeper 2>/dev/null || true
                    docker system prune -f --volumes 2>/dev/null || true
                '''
                
                // Публикация метрик
                publishHTML([
                    allowMissing: true,
                    alwaysLinkToLastBuild: true,
                    keepAll: true,
                    reportDir: 'build',
                    reportFiles: 'coverage-report.html',
                    reportName: 'Coverage Report'
                ])
                
                // Отправка уведомлений
                def buildStatus = currentBuild.result ?: 'SUCCESS'
                def color = buildStatus == 'SUCCESS' ? 'good' : 'danger'
                
                slackSend(
                    channel: '#ossbs-builds',
                    color: color,
                    message: """
                        Build ${buildStatus}: ${env.JOB_NAME} - ${env.BUILD_NUMBER}
                        Branch: ${env.BRANCH_NAME}
                        Commit: ${env.GIT_COMMIT.take(8)}
                        Duration: ${currentBuild.durationString}
                        (<${env.BUILD_URL}|Open>)
                    """.stripIndent()
                )
            }
        }
        
        success {
            echo 'Build completed successfully!'
            
            // Обновление статуса в Git
            updateGitlabCommitStatus(
                state: 'success',
                name: 'jenkins-build'
            )
        }
        
        failure {
            echo 'Build failed!'
            
            // Сбор логов для анализа
            archiveArtifacts(
                artifacts: 'build/**/*.log, **/*-report.*',
                allowEmptyArchive: true
            )
            
            // Обновление статуса в Git
            updateGitlabCommitStatus(
                state: 'failed',
                name: 'jenkins-build'
            )
            
            // Создание issue в Jira при провале на main
            script {
                if (env.BRANCH_NAME == 'main') {
                    jiraCreateIssue(
                        site: 'JIRA',
                        issue: [
                            fields: [
                                project: [key: 'OSSBS'],
                                summary: "Build failure: ${env.JOB_NAME} #${env.BUILD_NUMBER}",
                                description: "Build failed on main branch. Check: ${env.BUILD_URL}",
                                issuetype: [name: 'Bug'],
                                priority: [name: 'High']
                            ]
                        ]
                    )
                }
            }
        }
        
        unstable {
            echo 'Build is unstable'
            
            updateGitlabCommitStatus(
                state: 'warning',
                name: 'jenkins-build'
            )
        }
        
        cleanup {
            // Финальная очистка workspace
            cleanWs(deleteDirs: true)
        }
    }
}
