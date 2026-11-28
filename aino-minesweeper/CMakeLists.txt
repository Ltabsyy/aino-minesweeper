cmake_minimum_required(VERSION 3.20)
project(aino_minesweeper VERSION 1.0.0 LANGUAGES CXX RC)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
cmake_policy(SET CMP0091 NEW)
option(AINO_MS_STATIC_CRT "静态链接 MSVC 运行时（发布版）" ON)

if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()

set(AINO_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../aino-v0.5.4")
if(NOT EXISTS "${AINO_ROOT}/aino.hpp")
    message(FATAL_ERROR "找不到 aino.hpp：${AINO_ROOT}/aino.hpp")
endif()

add_executable(aino_minesweeper WIN32 main.cpp app.rc)
target_include_directories(aino_minesweeper PRIVATE "${AINO_ROOT}")
target_compile_features(aino_minesweeper PRIVATE cxx_std_17)

if(MSVC)
    target_compile_options(aino_minesweeper PRIVATE /W3 /utf-8 /permissive-)
    target_compile_definitions(aino_minesweeper PRIVATE _CRT_SECURE_NO_WARNINGS NOMINMAX)
    if(AINO_MS_STATIC_CRT)
        set_property(TARGET aino_minesweeper PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded")
    endif()
    # WIN32 目标默认找 WinMain；本项目和 aino 示例一样使用 main()。
    target_link_options(aino_minesweeper PRIVATE /ENTRY:mainCRTStartup)
else()
    target_compile_options(aino_minesweeper PRIVATE -Wall -Wextra)
endif()

if(WIN32)
    target_link_libraries(aino_minesweeper PRIVATE user32 gdi32 ole32 windowscodecs dwmapi)
elseif(APPLE)
    target_link_libraries(aino_minesweeper PRIVATE
        "-framework Cocoa" "-framework CoreText" "-framework CoreGraphics"
        "-framework ImageIO" "-framework ApplicationServices")
else()
    find_package(Threads REQUIRED)
    find_package(X11 REQUIRED)
    target_link_libraries(aino_minesweeper PRIVATE X11::X11 Threads::Threads ${CMAKE_DL_LIBS})
endif()

if(WIN32)
    add_custom_command(TARGET aino_minesweeper POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${CMAKE_CURRENT_SOURCE_DIR}/assets/aino_minesweeper.ico"
            "$<TARGET_FILE_DIR:aino_minesweeper>/aino_minesweeper.ico"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${CMAKE_CURRENT_SOURCE_DIR}/assets/aino_minesweeper.png"
            "$<TARGET_FILE_DIR:aino_minesweeper>/aino_minesweeper.png"
        VERBATIM)
endif()
