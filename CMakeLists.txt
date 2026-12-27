cmake_minimum_required(VERSION 3.22)
project(GearTune VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

include(GNUInstallDirs)

option(GEARTUNE_BUILD_GUI "Build the Qt 6 / Kirigami desktop application" ON)
option(GEARTUNE_BUILD_TESTS "Build C++ unit tests" ON)

add_library(geartune_core STATIC
    src/core/hid_descriptor.cpp
    src/core/hid_transport_linux.cpp
    src/core/json_export.cpp
    src/drivers/compx/compx_protocol.cpp
    src/drivers/compx/compx_driver.cpp
)
target_include_directories(geartune_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_compile_options(geartune_core PRIVATE -Wall -Wextra -Wpedantic)

add_executable(geartune-probe
    src/cli/probe_main.cpp
)
target_link_libraries(geartune-probe PRIVATE geartune_core)
target_compile_options(geartune-probe PRIVATE -Wall -Wextra -Wpedantic)
install(TARGETS geartune-probe RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})

if(GEARTUNE_BUILD_GUI)
    find_package(Qt6 REQUIRED COMPONENTS Core Gui Qml Quick QuickControls2)
    set(CMAKE_AUTOMOC ON)
    set(CMAKE_AUTORCC ON)

    add_executable(geartune
        src/gui/i18n.hpp
        src/gui/i18n.cpp
        src/gui/app_controller.hpp
        src/gui/app_controller.cpp
        src/gui/main.cpp
        resources.qrc
    )
    target_compile_definitions(geartune PRIVATE GEARTUNE_VERSION="${PROJECT_VERSION}")
    target_link_libraries(geartune PRIVATE
        geartune_core
        Qt6::Core
        Qt6::Gui
        Qt6::Qml
        Qt6::Quick
        Qt6::QuickControls2
    )
    target_compile_options(geartune PRIVATE -Wall -Wextra -Wpedantic)
    install(TARGETS geartune RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
endif()

install(FILES packaging/io.github.skyarse.GearTune.desktop
    DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
install(FILES packaging/io.github.skyarse.GearTune.svg
    DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps)
install(FILES packaging/io.github.skyarse.GearTune.metainfo.xml
    DESTINATION ${CMAKE_INSTALL_DATADIR}/metainfo)
install(FILES packaging/70-geartune.rules
    DESTINATION ${CMAKE_INSTALL_DATADIR}/geartune)
install(FILES LICENSE
    DESTINATION ${CMAKE_INSTALL_DATADIR}/licenses/io.github.skyarse.GearTune)

if(GEARTUNE_BUILD_TESTS)
    enable_testing()
    add_executable(geartune_tests tests/test_core.cpp)
    target_link_libraries(geartune_tests PRIVATE geartune_core)
    target_compile_options(geartune_tests PRIVATE -Wall -Wextra -Wpedantic)
    add_test(NAME geartune_core_tests COMMAND geartune_tests)
endif()
