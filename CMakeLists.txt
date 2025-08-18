cmake_minimum_required(VERSION 3.20)
project(OSS_BSS_System)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Find required packages
find_package(Boost REQUIRED COMPONENTS system thread chrono)
find_package(PkgConfig REQUIRED)
pkg_check_modules(RDKAFKA rdkafka++)
find_package(PostgreSQL REQUIRED)

# Add compile options
add_compile_options(-Wall -Wextra -O3 -march=native)
add_compile_definitions(BOOST_ASIO_HAS_STD_CHRONO)

# Include directories
include_directories(${CMAKE_SOURCE_DIR}/src)
include_directories(${Boost_INCLUDE_DIRS})
include_directories(${PostgreSQL_INCLUDE_DIRS})

# Subdirectories
add_subdirectory(src/domain)
add_subdirectory(src/infrastructure)
add_subdirectory(src/application)
add_subdirectory(src/services)

# Main executables
add_executable(rating_engine src/services/rating_engine/main.cpp)
add_executable(billing_service src/services/billing_service/main.cpp)
add_executable(customer_service src/services/customer_service/main.cpp)
add_executable(radius_server src/services/radius_server/main.cpp)
add_executable(diameter_server src/services/diameter_server/main.cpp)

# Link libraries
target_link_libraries(rating_engine 
    domain_lib 
    infrastructure_lib 
    application_lib
    ${Boost_LIBRARIES} 
    ${RDKAFKA_LIBRARIES}
    ${PostgreSQL_LIBRARIES}
    pthread
)

target_link_libraries(billing_service 
    domain_lib 
    infrastructure_lib 
    application_lib
    ${Boost_LIBRARIES} 
    ${RDKAFKA_LIBRARIES}
    ${PostgreSQL_LIBRARIES}
    pthread
)

target_link_libraries(customer_service 
    domain_lib 
    infrastructure_lib 
    application_lib
    ${Boost_LIBRARIES} 
    ${RDKAFKA_LIBRARIES}
    ${PostgreSQL_LIBRARIES}
    pthread
)

target_link_libraries(radius_server 
    domain_lib 
    infrastructure_lib 
    application_lib
    ${Boost_LIBRARIES} 
    pthread
)

target_link_libraries(diameter_server 
    domain_lib 
    infrastructure_lib 
    application_lib
    ${Boost_LIBRARIES} 
    pthread
)
