# Common library CMakeLists.txt

set(COMMON_SOURCES
    logger.cpp
    metrics.cpp
    database_pool.cpp
    kafka_client.cpp
    redis_client.cpp
    http_server.cpp
    circuit_breaker.cpp
    thread_pool.cpp
)

set(COMMON_HEADERS
    ${CMAKE_SOURCE_DIR}/include/common/types.hpp
    ${CMAKE_SOURCE_DIR}/include/common/logger.hpp
    ${CMAKE_SOURCE_DIR}/include/common/metrics.hpp
    ${CMAKE_SOURCE_DIR}/include/common/database_pool.hpp
    ${CMAKE_SOURCE_DIR}/include/common/kafka_client.hpp
    ${CMAKE_SOURCE_DIR}/include/common/redis_client.hpp
    ${CMAKE_SOURCE_DIR}/include/common/http_server.hpp
    ${CMAKE_SOURCE_DIR}/include/common/circuit_breaker.hpp
    ${CMAKE_SOURCE_DIR}/include/common/thread_pool.hpp
)

# Создание библиотеки
add_library(ossbs_common ${COMMON_SOURCES} ${COMMON_HEADERS})

# Линковка библиотек
target_link_libraries(ossbs_common
    PUBLIC
        ${COMMON_LIBRARIES}
)

# Include директории
target_include_directories(ossbs_common
    PUBLIC
        ${CMAKE_SOURCE_DIR}/include
)

# Компилятор флаги
target_compile_features(ossbs_common PUBLIC cxx_std_20)

# Установка
install(TARGETS ossbs_common
    LIBRARY DESTINATION lib
    ARCHIVE DESTINATION lib
    RUNTIME DESTINATION bin
)

install(FILES ${COMMON_HEADERS}
    DESTINATION include/common
)
