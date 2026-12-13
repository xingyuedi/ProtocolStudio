cmake_minimum_required(VERSION 3.21)

project(ProtocolStudio VERSION 1.0.0 LANGUAGES CXX)

# Qt 6.8 still forces the OLD behavior of CMake policy CMP0156 and prints a deprecation
# warning on newer CMake releases. Opt into the NEW behavior for Qt-created targets.
set(QT_FORCE_CMP0156_TO_NEW ON CACHE BOOL "" FORCE)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_INCLUDE_CURRENT_DIR ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTOUIC ON)
set(CMAKE_AUTORCC ON)

find_package(Qt6 6.5 REQUIRED COMPONENTS
    Core
    Gui
    Widgets
    Network
    SerialPort
    Test
)

qt_standard_project_setup()

set(PS_BINARY_DIR        "${CMAKE_BINARY_DIR}/bin")
set(PS_PLUGIN_OUTPUT_DIR "${CMAKE_BINARY_DIR}/plugins")
set(PS_LIBRARY_DIR       "${CMAKE_BINARY_DIR}/lib")
file(MAKE_DIRECTORY "${PS_BINARY_DIR}" "${PS_PLUGIN_OUTPUT_DIR}" "${PS_LIBRARY_DIR}")

set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${PS_BINARY_DIR}")
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY "${PS_LIBRARY_DIR}")
set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY "${PS_LIBRARY_DIR}")

# Header-only plugin contracts shared by the framework and every plugin.
add_library(protocolstudio_interfaces INTERFACE)
target_include_directories(protocolstudio_interfaces INTERFACE
    "${CMAKE_CURRENT_SOURCE_DIR}/app"
    "${CMAKE_CURRENT_SOURCE_DIR}/app/interfaces"
)
target_link_libraries(protocolstudio_interfaces INTERFACE Qt6::Core)
add_library(ProtocolStudio::Interfaces ALIAS protocolstudio_interfaces)

enable_testing()

add_subdirectory(app)
add_subdirectory(plugins)
add_subdirectory(tests)

include(GNUInstallDirs)
install(TARGETS ProtocolStudio RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}")
install(DIRECTORY "${CMAKE_SOURCE_DIR}/config" DESTINATION "${CMAKE_INSTALL_BINDIR}")
install(DIRECTORY "${CMAKE_SOURCE_DIR}/docs" DESTINATION "${CMAKE_INSTALL_BINDIR}")
