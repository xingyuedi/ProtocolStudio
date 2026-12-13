set(_qt_prefix "${Qt6_DIR}/../../..")
set(PS_TEST_TEMP_DIR "${CMAKE_BINARY_DIR}/test-tmp")
file(MAKE_DIRECTORY "${PS_TEST_TEMP_DIR}")

function(ps_add_test name)
    cmake_parse_arguments(ARG "" "" "SOURCES;LIBS" ${ARGN})
    add_executable(${name} ${ARG_SOURCES})
    target_link_libraries(${name} PRIVATE
        protocolstudio_core
        Qt6::Test
        ${ARG_LIBS}
    )
    target_compile_definitions(${name} PRIVATE
        PS_PLUGIN_DIR="${PS_PLUGIN_OUTPUT_DIR}"
        PS_SOURCE_DIR="${CMAKE_SOURCE_DIR}"
    )
    add_dependencies(${name} ProtocolStudio copy_json_protocols copy_plugin_metadata
        transport_echo protocol_echo transport_tcp transport_serial)
    add_test(NAME ${name} COMMAND ${name})
    set_tests_properties(${name} PROPERTIES
        WORKING_DIRECTORY "${PS_BINARY_DIR}"
        ENVIRONMENT "TEMP=${PS_TEST_TEMP_DIR};TMP=${PS_TEST_TEMP_DIR}"
    )
    if(UNIX AND NOT APPLE)
        set_tests_properties(${name} PROPERTIES
            ENVIRONMENT "LD_LIBRARY_PATH=${_qt_prefix}/lib:$ENV{LD_LIBRARY_PATH};TEMP=${PS_TEST_TEMP_DIR};TMP=${PS_TEST_TEMP_DIR}")
    endif()
endfunction()

ps_add_test(test_plugin_meta SOURCES test_plugin_meta/test_plugin_meta.cpp)
ps_add_test(test_message_bus SOURCES test_message_bus/test_message_bus.cpp)
ps_add_test(test_plugin_manager SOURCES test_plugin_manager/test_plugin_manager.cpp)
ps_add_test(test_channel_service SOURCES test_channel_service/test_channel_service.cpp)
ps_add_test(test_config_session SOURCES test_config_session/test_config_session.cpp)
ps_add_test(test_json_engine SOURCES test_json_engine/test_json_engine.cpp)
ps_add_test(test_log_replay SOURCES test_log_replay/test_log_replay.cpp)
ps_add_test(test_plugin_contract SOURCES test_plugin_contract/test_plugin_contract.cpp)
ps_add_test(test_config_panel SOURCES test_config_panel/test_config_panel.cpp)
ps_add_test(test_send_dialog SOURCES test_send_dialog/test_send_dialog.cpp)
ps_add_test(test_send_panel SOURCES test_send_panel/test_send_panel.cpp)
ps_add_test(test_main_window SOURCES test_main_window/test_main_window.cpp)
