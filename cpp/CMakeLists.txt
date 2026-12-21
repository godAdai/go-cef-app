cmake_minimum_required(VERSION 3.19)
project(gocef LANGUAGES C CXX)

if(APPLE)
    enable_language(OBJCXX)
    set(CMAKE_OBJCXX_STANDARD 20)
    set(CMAKE_OBJCXX_STANDARD_REQUIRED ON)
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(CEF_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../third_party/cef")
set(CMAKE_MODULE_PATH ${CMAKE_MODULE_PATH} "${CEF_ROOT}/cmake")

find_package(CEF REQUIRED)
add_subdirectory(${CEF_LIBCEF_DLL_WRAPPER_PATH} libcef_dll_wrapper)

set(COMMON_SOURCES
    gocef.h
    platform_window.h
    gocef_core.cpp
)

if(WIN32)
    add_compile_definitions(NOMINMAX WIN32_LEAN_AND_MEAN)
    add_library(gocef SHARED ${COMMON_SOURCES} win_window.cpp)
    target_include_directories(gocef PRIVATE ${CEF_ROOT})
    target_link_libraries(gocef PRIVATE
        "${CEF_ROOT}/Release/libcef.lib"
        libcef_dll_wrapper
        ${CEF_STANDARD_LIBS}
        dwmapi
    )
    set_property(TARGET gocef PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")



    set_property(TARGET gocef PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

elseif(APPLE)
    add_library(gocef SHARED ${COMMON_SOURCES} mac_window.mm)
    target_include_directories(gocef PRIVATE ${CEF_ROOT})
    target_link_libraries(gocef PRIVATE
        libcef_dll_wrapper
        ${CEF_STANDARD_LIBS}
        "-framework Cocoa"
    )
    set_target_properties(gocef PROPERTIES
        BUILD_WITH_INSTALL_RPATH ON
        INSTALL_RPATH "@loader_path;@loader_path/../Frameworks"
    )

    add_executable(gocef_helper mac_helper.cpp)
    target_include_directories(gocef_helper PRIVATE ${CEF_ROOT})
    target_link_libraries(gocef_helper PRIVATE
        libcef_dll_wrapper
        ${CEF_STANDARD_LIBS}
        "-framework Cocoa"
    )
    set_target_properties(gocef_helper PROPERTIES
        BUILD_WITH_INSTALL_RPATH ON
        INSTALL_RPATH "@executable_path/../../../"
    )

elseif(UNIX)
    find_package(PkgConfig REQUIRED)
    pkg_check_modules(GTK3 REQUIRED gtk+-3.0)

    add_library(gocef SHARED ${COMMON_SOURCES} linux_window.cpp)
    target_include_directories(gocef PRIVATE ${CEF_ROOT} ${GTK3_INCLUDE_DIRS})
    target_link_libraries(gocef PRIVATE
        "${CEF_ROOT}/Release/libcef.so"
        libcef_dll_wrapper
        ${CEF_STANDARD_LIBS}
        ${GTK3_LIBRARIES}
    )
    set_target_properties(gocef PROPERTIES
        BUILD_WITH_INSTALL_RPATH ON
        INSTALL_RPATH "$ORIGIN"
    )
endif()
