# Plugin helper functions.
#
# Usage:
#   add_transport_plugin(transport_echo CLASS_NAME TransportEchoPlugin SOURCES ...)
#   add_protocol_plugin(protocol_echo CLASS_NAME ProtocolEchoPlugin SOURCES ...)
#
# The helper wraps qt_add_plugin, links the stable interface target and places the
# resulting binary in <build>/plugins so PluginManager can discover it.

function(_ps_common_plugin target)
    target_link_libraries(${target} PRIVATE protocolstudio_interfaces)
    target_compile_features(${target} PRIVATE cxx_std_17)
    set_target_properties(${target} PROPERTIES
        LIBRARY_OUTPUT_DIRECTORY "${PS_PLUGIN_OUTPUT_DIR}"
        RUNTIME_OUTPUT_DIRECTORY "${PS_PLUGIN_OUTPUT_DIR}"
        ARCHIVE_OUTPUT_DIRECTORY "${PS_LIBRARY_DIR}"
        PREFIX ""
    )
    foreach(config DEBUG RELEASE RELWITHDEBINFO MINSIZEREL)
        set_target_properties(${target} PROPERTIES
            LIBRARY_OUTPUT_DIRECTORY_${config} "${PS_PLUGIN_OUTPUT_DIR}"
            RUNTIME_OUTPUT_DIRECTORY_${config} "${PS_PLUGIN_OUTPUT_DIR}"
            ARCHIVE_OUTPUT_DIRECTORY_${config} "${PS_LIBRARY_DIR}"
        )
    endforeach()

    # PluginManager discovers metadata as <binary-base-name>.json next to the plugin.
    add_custom_command(TARGET ${target} POST_BUILD
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different
                "${CMAKE_CURRENT_SOURCE_DIR}/${target}/${target}.json"
                "${PS_PLUGIN_OUTPUT_DIR}/${target}.json"
        COMMENT "Copying ${target} metadata"
    )
endfunction()

function(add_transport_plugin target)
    cmake_parse_arguments(ARG "" "CLASS_NAME" "SOURCES" ${ARGN})
    if(NOT ARG_CLASS_NAME)
        message(FATAL_ERROR "add_transport_plugin(${target}) requires CLASS_NAME")
    endif()
    if(NOT ARG_SOURCES)
        message(FATAL_ERROR "add_transport_plugin(${target}) requires SOURCES")
    endif()
    qt_add_plugin(${target} CLASS_NAME ${ARG_CLASS_NAME} ${ARG_SOURCES})
    _ps_common_plugin(${target})
    target_link_libraries(${target} PRIVATE Qt6::Core)
endfunction()

function(add_protocol_plugin target)
    cmake_parse_arguments(ARG "" "CLASS_NAME" "SOURCES" ${ARGN})
    if(NOT ARG_CLASS_NAME)
        message(FATAL_ERROR "add_protocol_plugin(${target}) requires CLASS_NAME")
    endif()
    if(NOT ARG_SOURCES)
        message(FATAL_ERROR "add_protocol_plugin(${target}) requires SOURCES")
    endif()
    qt_add_plugin(${target} CLASS_NAME ${ARG_CLASS_NAME} ${ARG_SOURCES})
    _ps_common_plugin(${target})
    target_link_libraries(${target} PRIVATE Qt6::Core)
endfunction()

add_transport_plugin(transport_echo
    CLASS_NAME TransportEchoPlugin
    SOURCES transport_echo/TransportEchoPlugin.h transport_echo/TransportEchoPlugin.cpp
)
target_include_directories(transport_echo PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/transport_echo")

add_protocol_plugin(protocol_echo
    CLASS_NAME ProtocolEchoPlugin
    SOURCES protocol_echo/ProtocolEchoPlugin.h protocol_echo/ProtocolEchoPlugin.cpp
)
target_include_directories(protocol_echo PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/protocol_echo")

add_transport_plugin(transport_tcp
    CLASS_NAME TransportTcpPlugin
    SOURCES transport_tcp/TransportTcpPlugin.h transport_tcp/TransportTcpPlugin.cpp
)
target_include_directories(transport_tcp PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/transport_tcp")
target_link_libraries(transport_tcp PRIVATE Qt6::Network)

add_transport_plugin(transport_serial
    CLASS_NAME TransportSerialPlugin
    SOURCES transport_serial/TransportSerialPlugin.h transport_serial/TransportSerialPlugin.cpp
)
target_include_directories(transport_serial PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/transport_serial")
target_link_libraries(transport_serial PRIVATE Qt6::SerialPort)

# JSON protocols are not compiled. Copy the sample rules into the build plugin folder
# so PluginManager discovers them next to the binaries.
add_custom_target(copy_json_protocols ALL
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${PS_PLUGIN_OUTPUT_DIR}/json_protocols"
    COMMAND "${CMAKE_COMMAND}" -E copy_directory
            "${CMAKE_CURRENT_SOURCE_DIR}/json_protocols"
            "${PS_PLUGIN_OUTPUT_DIR}/json_protocols"
    COMMENT "Copying JSON protocol rules"
)

# Keep metadata changes visible without requiring a plugin relink.
add_custom_target(copy_plugin_metadata ALL
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different
            "${CMAKE_CURRENT_SOURCE_DIR}/transport_echo/transport_echo.json"
            "${PS_PLUGIN_OUTPUT_DIR}/transport_echo.json"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different
            "${CMAKE_CURRENT_SOURCE_DIR}/protocol_echo/protocol_echo.json"
            "${PS_PLUGIN_OUTPUT_DIR}/protocol_echo.json"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different
            "${CMAKE_CURRENT_SOURCE_DIR}/transport_tcp/transport_tcp.json"
            "${PS_PLUGIN_OUTPUT_DIR}/transport_tcp.json"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different
            "${CMAKE_CURRENT_SOURCE_DIR}/transport_serial/transport_serial.json"
            "${PS_PLUGIN_OUTPUT_DIR}/transport_serial.json"
    COMMENT "Copying plugin metadata"
)

install(TARGETS transport_echo protocol_echo transport_tcp transport_serial
    LIBRARY DESTINATION "${CMAKE_INSTALL_BINDIR}/plugins"
    RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}/plugins"
)
install(FILES
    "${CMAKE_CURRENT_SOURCE_DIR}/transport_echo/transport_echo.json"
    "${CMAKE_CURRENT_SOURCE_DIR}/protocol_echo/protocol_echo.json"
    "${CMAKE_CURRENT_SOURCE_DIR}/transport_tcp/transport_tcp.json"
    "${CMAKE_CURRENT_SOURCE_DIR}/transport_serial/transport_serial.json"
    DESTINATION "${CMAKE_INSTALL_BINDIR}/plugins"
)
install(DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/json_protocols"
    DESTINATION "${CMAKE_INSTALL_BINDIR}/plugins"
)
