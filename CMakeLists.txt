cmake_minimum_required(VERSION 3.20)

project(WiFiChannelTool
    VERSION 0.1.0
    DESCRIPTION "Cross-platform 5 GHz Wi-Fi channel analyzer"
    LANGUAGES CXX)

option(WIFI_TOOL_BUILD_QT "Build Qt desktop GUI" ON)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# 核心库包含扫描、解析和评分逻辑，命令行程序和测试程序都链接它。
add_library(wifi_channel_core
    src/AppController.cpp
    src/Analyzer.cpp
    src/CommandRunner.cpp
    src/JsonLite.cpp
    src/LinuxScanner.cpp
    src/RouterController.cpp
    src/ScannerFactory.cpp
    src/WindowsScanner.cpp
)

target_include_directories(wifi_channel_core PUBLIC include)

if(WIN32)
    # Windows WLAN API 需要 wlanapi.lib；NOMINMAX 避免 windows.h 污染 std::min/std::max。
    target_compile_definitions(wifi_channel_core PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
    target_link_libraries(wifi_channel_core PRIVATE wlanapi)
endif()

if(MSVC)
    # 源码包含中文注释，MSVC 下显式使用 UTF-8，避免本地代码页导致乱码。
    target_compile_options(wifi_channel_core PRIVATE /utf-8)
endif()

add_executable(wifi-channel-tool src/main.cpp)
target_link_libraries(wifi-channel-tool PRIVATE wifi_channel_core)

add_executable(wifi-channel-tests tests/AnalyzerTests.cpp)
target_link_libraries(wifi-channel-tests PRIVATE wifi_channel_core)

if(WIFI_TOOL_BUILD_QT)
    find_package(Qt6 QUIET COMPONENTS Widgets)
    if(Qt6_FOUND)
        add_executable(wifi-channel-gui
            ui/MainWindow.cpp
            ui/MainWindow.h
            ui/main_qt.cpp
        )
        target_link_libraries(wifi-channel-gui PRIVATE wifi_channel_core Qt6::Widgets)
        target_include_directories(wifi-channel-gui PRIVATE ui)
        if(MSVC)
            target_compile_options(wifi-channel-gui PRIVATE /utf-8)
        endif()
    else()
        message(STATUS "Qt6 Widgets was not found; wifi-channel-gui target will not be built.")
    endif()
endif()

if(MSVC)
    target_compile_options(wifi-channel-tool PRIVATE /utf-8)
    target_compile_options(wifi-channel-tests PRIVATE /utf-8)
endif()

enable_testing()
add_test(NAME analyzer_tests COMMAND wifi-channel-tests)
