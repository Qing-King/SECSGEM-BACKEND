cmake_minimum_required(VERSION 3.21)

project(secsgem_host_phase1 VERSION 0.1.0 LANGUAGES CXX)

include(CTest)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

function(secsgem_apply_compiler_options target_name)
    if(MSVC)
        target_compile_options(${target_name} PRIVATE /W4 /EHsc /permissive-)
    else()
        target_compile_options(${target_name} PRIVATE -Wall -Wextra -Wpedantic)
    endif()
endfunction()

add_library(secsgem_core
    src/app/command_dispatcher.cpp
    src/app/host_service.cpp
    src/config/config_loader.cpp
    src/hsms/hsms_codec.cpp
    src/hsms/hsms_connection.cpp
    src/hsms/hsms_state_machine.cpp
    src/hsms/hsms_timer.cpp
    src/infra/logger.cpp
    src/infra/winsock_context.cpp
    src/secs2/secs2_codec.cpp
    src/secs2/secs2_item.cpp
    src/secs2/standard_messages.cpp
    src/session/message_router.cpp
    src/session/reconnect_policy.cpp
    src/session/transaction_manager.cpp
)

target_include_directories(secsgem_core
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
)

secsgem_apply_compiler_options(secsgem_core)
target_link_libraries(secsgem_core PUBLIC ws2_32)

add_executable(secsgem_cli src/cli/main.cpp)
secsgem_apply_compiler_options(secsgem_cli)
target_link_libraries(secsgem_cli PRIVATE secsgem_core)

add_executable(secsgem_web_gui
    src/web/main.cpp
    src/web/web_dashboard_app.cpp
)
secsgem_apply_compiler_options(secsgem_web_gui)
target_link_libraries(secsgem_web_gui PRIVATE secsgem_core shell32)

add_executable(callback_demo_minimal
    examples/callback_demo/callback_demo.cpp
)
secsgem_apply_compiler_options(callback_demo_minimal)

if(BUILD_TESTING)
    add_executable(secsgem_tests
        tests/test_main.cpp
        tests/support/mock_equipment.cpp
    )
    secsgem_apply_compiler_options(secsgem_tests)
    target_link_libraries(secsgem_tests PRIVATE secsgem_core)

    add_test(NAME secsgem_tests COMMAND secsgem_tests)
    set_tests_properties(secsgem_tests PROPERTIES WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
endif()
