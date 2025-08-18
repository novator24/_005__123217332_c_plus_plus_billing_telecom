cmake_minimum_required(VERSION 3.16)
project(oss-bss-system VERSION 1.0.0 LANGUAGES CXX)

# Установка стандарта C++
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Опции сборки
option(BUILD_TESTING "Build tests" ON)
option(ENABLE_COVERAGE "Enable code coverage" OFF)
option(ENABLE_METRICS "Enable metrics collection" ON)
option(ENABLE_TRACING "Enable distributed tracing" ON)
option(BUILD_SHARED_LIBS "Build shared libraries" OFF)

# Компилятор флаги
set(CMAKE_CXX_FLAGS_DEBUG "-g -O0 -DDEBUG")
set(CMAKE_CXX_FLAGS_RELEASE "-O3 -DNDEBUG -march=native")
set(CMAKE_CXX_FLAGS_RELWITHDEBINFO "-O2 -g -DNDEBUG")

# Общие флаги компилятора
add_compile_options(
    -Wall -Wextra -Wpedantic
    -Wno-unused-parameter
    -Wno-unused-variable
    -fPIC
)

# Многопоточность
find_package(Threads REQUIRED)

# Boost библиотеки
find_package(Boost 1.75 REQUIRED COMPONENTS
    system
    thread
    filesystem
    program_options
    log
    chrono
    regex
    serialization
)

# PostgreSQL
find_package(PostgreSQL REQUIRED)
find_package(PkgConfig REQUIRED)
pkg_check_modules(LIBPQXX REQUIRED libpqxx)

# OpenSSL
find_package(OpenSSL REQUIRED)

# librdkafka
find_path(RDKAFKA_INCLUDE_DIR librdkafka/rdkafka.h)
find_library(RDKAFKA_LIBRARY rdkafka)
find_library(RDKAFKA_CPP_LIBRARY rdkafka++)

if(NOT RDKAFKA_INCLUDE_DIR OR NOT RDKAFKA_LIBRARY OR NOT RDKAFKA_CPP_LIBRARY)
    message(FATAL_ERROR "librdkafka not found. Please install librdkafka-dev")
endif()

# Redis (hiredis)
find_path(HIREDIS_INCLUDE_DIR hiredis/hiredis.h)
find_library(HIREDIS_LIBRARY hiredis)

if(NOT HIREDIS_INCLUDE_DIR OR NOT HIREDIS_LIBRARY)
    message(FATAL_ERROR "hiredis not found. Please install libhiredis-dev")
endif()

# Poco библиотеки
find_package(Poco REQUIRED COMPONENTS Foundation Net NetSSL JSON XML)

# Google Test для тестирования
if(BUILD_TESTING)
    find_package(GTest REQUIRED)
    enable_testing()
endif()

# Benchmark библиотека
find_package(benchmark QUIET)

# Включение директорий
include_directories(
    ${CMAKE_SOURCE_DIR}/include
    ${Boost_INCLUDE_DIRS}
    ${PostgreSQL_INCLUDE_DIRS}
    ${LIBPQXX_INCLUDE_DIRS}
    ${RDKAFKA_INCLUDE_DIR}
    ${HIREDIS_INCLUDE_DIR}
)

# Общие библиотеки
set(COMMON_LIBRARIES
    ${Boost_LIBRARIES}
    ${PostgreSQL_LIBRARIES}
    ${LIBPQXX_LIBRARIES}
    ${RDKAFKA_LIBRARY}
    ${RDKAFKA_CPP_LIBRARY}
    ${HIREDIS_LIBRARY}
    ${Poco_LIBRARIES}
    OpenSSL::SSL
    OpenSSL::Crypto
    Threads::Threads
)

# Подключение subdirectories
add_subdirectory(src/common)
add_subdirectory(src/rating-engine)
add_subdirectory(src/billing-service)
add_subdirectory(src/account-manager)
add_subdirectory(src/radius-handler)
add_subdirectory(src/diameter-handler)
add_subdirectory(src/audit-service)
add_subdirectory(src/api-gateway)

if(BUILD_TESTING)
    add_subdirectory(tests)
endif()

# Установка
install(DIRECTORY config/templates/ DESTINATION share/ossbs/config)
install(DIRECTORY scripts/ DESTINATION share/ossbs/scripts
        FILE_PERMISSIONS OWNER_READ OWNER_WRITE OWNER_EXECUTE
                        GROUP_READ GROUP_EXECUTE
                        WORLD_READ WORLD_EXECUTE)

# Создание пакета
set(CPACK_PACKAGE_NAME "oss-bss-system")
set(CPACK_PACKAGE_VERSION ${PROJECT_VERSION})
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "OSS/BSS Telecommunication System")
set(CPACK_PACKAGE_VENDOR "Company")
set(CPACK_GENERATOR "DEB;RPM")
set(CPACK_DEBIAN_PACKAGE_DEPENDS "libboost-all-dev, libpq-dev, libssl-dev")
set(CPACK_RPM_PACKAGE_REQUIRES "boost-devel, postgresql-devel, openssl-devel")

include(CPack)

# Цели для статического анализа
find_program(CLANG_TIDY_EXE NAMES "clang-tidy")
if(CLANG_TIDY_EXE)
    add_custom_target(clang-tidy
        COMMAND ${CLANG_TIDY_EXE} -p ${CMAKE_BINARY_DIR} ${CMAKE_SOURCE_DIR}/src/*/*.cpp
        COMMENT "Running clang-tidy"
    )
endif()

find_program(CPPCHECK_EXE NAMES "cppcheck")
if(CPPCHECK_EXE)
    add_custom_target(cppcheck
        COMMAND ${CPPCHECK_EXE} --enable=all --std=c++20 --project=${CMAKE_BINARY_DIR}/compile_commands.json
        COMMENT "Running cppcheck"
    )
endif()

# Генерация compile_commands.json
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

message(STATUS "OSS/BSS System configuration:")
message(STATUS "  Version: ${PROJECT_VERSION}")
message(STATUS "  Build type: ${CMAKE_BUILD_TYPE}")
message(STATUS "  C++ standard: ${CMAKE_CXX_STANDARD}")
message(STATUS "  Testing: ${BUILD_TESTING}")
message(STATUS "  Coverage: ${ENABLE_COVERAGE}")
message(STATUS "  Metrics: ${ENABLE_METRICS}")
message(STATUS "  Tracing: ${ENABLE_TRACING}")