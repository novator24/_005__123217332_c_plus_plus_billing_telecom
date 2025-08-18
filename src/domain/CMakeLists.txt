add_library(domain_lib STATIC
    entities/customer.cpp
    entities/session.cpp
    entities/rating_rule.cpp
    services/rating_service.cpp
    services/billing_service.cpp
    repositories/customer_repository.cpp
    repositories/session_repository.cpp
    repositories/rating_rule_repository.cpp
)

target_include_directories(domain_lib PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(domain_lib ${Boost_LIBRARIES} uuid)
