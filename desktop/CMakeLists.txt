cmake_minimum_required(VERSION 3.21)
project(Moriarty VERSION 0.1 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# 6.8 is the first with a light/dark switch (QStyleHints::setColorScheme).
find_package(Qt6 6.8 REQUIRED COMPONENTS Widgets SerialPort Test)

# Everything but the windows, so the tests can use it.
add_library(moriarty_core STATIC
    src/WinKeyer.cpp src/WinKeyer.h
    src/Macros.cpp src/Macros.h
    src/Adif.cpp src/Adif.h
    src/AppSettings.cpp src/AppSettings.h
    src/SerialPort.cpp src/SerialPort.h
)
target_include_directories(moriarty_core PUBLIC src)
target_link_libraries(moriarty_core PUBLIC Qt6::Core Qt6::SerialPort)
target_compile_options(moriarty_core PUBLIC -Wall -Wextra)
target_compile_definitions(moriarty_core PRIVATE MORIARTY_VERSION="${PROJECT_VERSION}")

add_executable(Moriarty MACOSX_BUNDLE
    src/main.cpp
    src/MainWindow.cpp src/MainWindow.h
    src/SendButton.cpp src/SendButton.h
    src/StatusLight.cpp src/StatusLight.h
    src/SettingsDialog.cpp src/SettingsDialog.h
)
target_compile_definitions(Moriarty PRIVATE MORIARTY_VERSION="${PROJECT_VERSION}")
target_link_libraries(Moriarty PRIVATE moriarty_core Qt6::Widgets)
set_target_properties(Moriarty PROPERTIES
    OUTPUT_NAME moriarty
    MACOSX_BUNDLE_BUNDLE_NAME Moriarty
    MACOSX_BUNDLE_GUI_IDENTIFIER com.w8msc.moriarty
    MACOSX_BUNDLE_SHORT_VERSION_STRING ${PROJECT_VERSION}
    MACOSX_BUNDLE_ICON_FILE Moriarty.icns
)
# icons/moriarty.svg is the original; the others are made from it.
qt_add_resources(Moriarty icons PREFIX / FILES icons/moriarty.png)
if(APPLE)
    target_sources(Moriarty PRIVATE icons/Moriarty.icns)
    set_source_files_properties(icons/Moriarty.icns PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
    set_target_properties(Moriarty PROPERTIES OUTPUT_NAME Moriarty)
endif()

include(GNUInstallDirs)
install(TARGETS Moriarty BUNDLE DESTINATION . RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    install(FILES linux/com.w8msc.moriarty.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
    install(FILES icons/moriarty.png DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/256x256/apps
            RENAME com.w8msc.moriarty.png)
endif()

enable_testing()
foreach(name WinKeyerTest AdifTest MacroTest SettingsTest SerialPortTest)
    add_executable(${name} tests/${name}.cpp)
    target_link_libraries(${name} PRIVATE moriarty_core Qt6::Test)
    add_test(NAME ${name} COMMAND ${name})
endforeach()
# The main window, without a display.
add_executable(MainWindowTest
    tests/MainWindowTest.cpp
    src/MainWindow.cpp src/MainWindow.h
    src/SendButton.cpp src/SendButton.h
    src/StatusLight.cpp src/StatusLight.h
    src/SettingsDialog.cpp src/SettingsDialog.h
)
target_compile_definitions(MainWindowTest PRIVATE MORIARTY_VERSION="${PROJECT_VERSION}")
target_link_libraries(MainWindowTest PRIVATE moriarty_core Qt6::Widgets Qt6::Test)
add_test(NAME MainWindowTest COMMAND MainWindowTest)
set_tests_properties(MainWindowTest PROPERTIES ENVIRONMENT QT_QPA_PLATFORM=offscreen)
# The pseudo-terminal used as a fake keyer.
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    target_link_libraries(SerialPortTest PRIVATE util)
endif()
