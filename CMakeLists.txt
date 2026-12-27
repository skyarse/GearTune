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

add_library(geartune_cli STATIC src/cli/probe.cpp)
target_link_libraries(geartune_cli PUBLIC geartune_core)
target_compile_options(geartune_cli PRIVATE -Wall -Wextra -Wpedantic)

add_executable(geartune-probe src/cli/probe_main.cpp)
target_link_libraries(geartune-probe PRIVATE geartune_cli)
target_compile_options(geartune-probe PRIVATE -Wall -Wextra -Wpedantic)
install(TARGETS geartune-probe RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})

if(GEARTUNE_BUILD_GUI)
    find_package(Qt6 REQUIRED COMPONENTS Core Gui Qml Quick QuickControls2)
    set(CMAKE_AUTOMOC ON)
    set(CMAKE_AUTORCC ON)

    add_library(geartune_controller STATIC
        src/gui/i18n.hpp
        src/gui/i18n.cpp
        src/gui/app_controller.hpp
        src/gui/app_controller.cpp
    )
    target_compile_definitions(geartune_controller PRIVATE
        GEARTUNE_RULES_PATH="${CMAKE_INSTALL_FULL_DATADIR}/geartune/70-geartune.rules")
    target_link_libraries(geartune_controller PUBLIC geartune_core Qt6::Gui)
    target_compile_options(geartune_controller PRIVATE -Wall -Wextra -Wpedantic)

    add_executable(geartune src/gui/main.cpp resources.qrc)
    target_compile_definitions(geartune PRIVATE GEARTUNE_VERSION="${PROJECT_VERSION}")
    target_link_libraries(geartune PRIVATE
        geartune_controller
        geartune_cli
        Qt6::Qml
        Qt6::Quick
        Qt6::QuickControls2
    )
    target_compile_options(geartune PRIVATE -Wall -Wextra -Wpedantic)
    install(TARGETS geartune RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})

    install(FILES packaging/io.github.skyarse.GearTune.desktop
        DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
    install(FILES packaging/io.github.skyarse.GearTune.svg
        DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps)
    install(FILES packaging/io.github.skyarse.GearTune.metainfo.xml
        DESTINATION ${CMAKE_INSTALL_DATADIR}/metainfo)
endif()

install(FILES packaging/70-geartune.rules
    DESTINATION ${CMAKE_INSTALL_DATADIR}/geartune)
install(FILES LICENSE
    DESTINATION ${CMAKE_INSTALL_DATADIR}/licenses/io.github.skyarse.GearTune)

if(GEARTUNE_BUILD_TESTS)
    enable_testing()
    function(geartune_test name)
        add_executable(${name} ${ARGN})
        # Keep test assertions active in Release, including the protocol safety checks.
        target_compile_options(${name} PRIVATE -Wall -Wextra -Wpedantic -UNDEBUG)
        target_link_libraries(${name} PRIVATE geartune_core)
        add_test(NAME ${name} COMMAND ${name})
    endfunction()
    geartune_test(geartune_tests tests/test_core.cpp)
    geartune_test(geartune_hid_tests tests/test_hid.cpp)
    target_link_options(geartune_hid_tests PRIVATE "LINKER:--wrap=ioctl")
    geartune_test(geartune_export_tests tests/test_export.cpp)
    if(GEARTUNE_BUILD_GUI)
        geartune_test(geartune_gui_tests tests/test_gui.cpp resources.qrc)
        target_link_libraries(geartune_gui_tests PRIVATE geartune_controller)
        set_tests_properties(geartune_gui_tests PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    endif()
endif()
