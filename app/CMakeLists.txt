set(CORE_SOURCES
    core/PluginMeta.h
    core/PluginMeta.cpp
    core/PluginManager.h
    core/PluginManager.cpp
    core/MessageBus.h
    core/MessageBus.cpp
    core/ChannelService.h
    core/ChannelService.cpp
    core/ConfigManager.h
    core/ConfigManager.cpp
    core/SessionManager.h
    core/SessionManager.cpp
    core/MessageUtils.h
    core/MessageUtils.cpp
    core/JsonConfigEngine.h
    core/JsonConfigEngine.cpp
    core/JsonProtocolAdapter.h
    core/JsonProtocolAdapter.cpp
    core/LogStore.h
    core/LogStore.cpp
    core/ReplayService.h
    core/ReplayService.cpp
    ui/ConfigPanel.h
    ui/ConfigPanel.cpp
    ui/ParsedDetailView.h
    ui/ParsedDetailView.cpp
    ui/MainWindow.h
    ui/MainWindow.cpp
    ui/AppTheme.h
    ui/AppTheme.cpp
    ui/SendEditor.h
    ui/SendEditor.cpp
    ui/SendDialog.h
    ui/SendDialog.cpp
    ui/SendPanel.h
    ui/SendPanel.cpp
    interfaces/ProtocolMessage.h
    interfaces/ITransportPlugin.h
    interfaces/IProtocolPlugin.h
)

add_library(protocolstudio_core STATIC ${CORE_SOURCES})
target_include_directories(protocolstudio_core PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}"
    "${CMAKE_CURRENT_SOURCE_DIR}/core"
    "${CMAKE_CURRENT_SOURCE_DIR}/interfaces"
)
target_link_libraries(protocolstudio_core PUBLIC
    protocolstudio_interfaces
    Qt6::Core
    Qt6::Gui
    Qt6::Widgets
)
target_compile_definitions(protocolstudio_core PUBLIC
    PROTOCOLSTUDIO_VERSION="${PROJECT_VERSION}"
)

add_executable(ProtocolStudio WIN32 main.cpp)
target_link_libraries(ProtocolStudio PRIVATE
    protocolstudio_core
    Qt6::Widgets
)
target_compile_definitions(ProtocolStudio PRIVATE
    PROTOCOLSTUDIO_PLUGIN_DIR="${PS_PLUGIN_OUTPUT_DIR}"
)

# Keep a ready-to-run copy of config next to the executable.
add_custom_command(TARGET ProtocolStudio POST_BUILD
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${PS_BINARY_DIR}/config"
    COMMAND "${CMAKE_COMMAND}" -E copy_directory
            "${CMAKE_SOURCE_DIR}/config"
            "${PS_BINARY_DIR}/config"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different
            "$<TARGET_FILE:Qt6::Test>" "${PS_BINARY_DIR}"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different
            "$<TARGET_FILE:Qt6::SerialPort>" "${PS_BINARY_DIR}"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different
            "$<TARGET_FILE:Qt6::Network>" "${PS_BINARY_DIR}"
)

# Deploy Qt runtime DLLs next to the executable so both the GUI and the test binaries
# can run from the build tree without modifying PATH.
get_filename_component(_qt_prefix "${Qt6_DIR}/../../.." ABSOLUTE)
find_program(WINDEPLOYQT_EXECUTABLE windeployqt
    HINTS "${_qt_prefix}/bin" "${Qt6_DIR}/../../../bin"
)
if(WIN32 AND WINDEPLOYQT_EXECUTABLE)
    add_custom_command(TARGET ProtocolStudio POST_BUILD
        COMMAND "${WINDEPLOYQT_EXECUTABLE}"
                --no-system-d3d-compiler
                --no-opengl-sw
                "$<TARGET_FILE:ProtocolStudio>"
        COMMENT "Deploying Qt runtime"
    )
endif()
