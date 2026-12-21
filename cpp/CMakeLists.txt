
cmake_minimum_required(VERSION 3.19)
project(gocef LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# 指向第三方 CEF SDK 根目录
set(CEF_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../third_party/cef")
set(CMAKE_MODULE_PATH ${CMAKE_MODULE_PATH} "${CEF_ROOT}/cmake")

# 加载官方 CEF CMake 配置
find_package(CEF REQUIRED)

# 编译 CEF C++ 包装静态库 (libcef_dll_wrapper)
add_subdirectory(${CEF_LIBCEF_DLL_WRAPPER_PATH} libcef_dll_wrapper)

# 三端跨平台核心公共源码
set(COMMON_SOURCES
    gocef.h
    platform_window.h
    gocef_core.cpp
)

if(WIN32)
    # ---------------- Windows 平台 ----------------
    add_library(gocef SHARED ${COMMON_SOURCES} win_window.cpp)
    target_include_directories(gocef PRIVATE ${CEF_ROOT})
    target_link_libraries(gocef PRIVATE
        libcef_lib
        libcef_dll_wrapper
        ${CEF_STANDARD_LIBS}
        dwmapi
    )
    # 统一使用静态运行时库，避免与 libcef_dll_wrapper 发生 /MT 与 /MD 链接冲突
    set_property(TARGET gocef PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

elseif(APPLE)
    # ---------------- macOS 平台 ----------------
    enable_language(OBJCXX)

    # 1. 主程序动态库 libgocef.dylib
    add_library(gocef SHARED ${COMMON_SOURCES} mac_window.mm)
    target_include_directories(gocef PRIVATE ${CEF_ROOT})
    target_link_libraries(gocef PRIVATE
        libcef_dll_wrapper
        ${CEF_STANDARD_LIBS}
        "-framework Cocoa"
    )
    # 设置运行时搜索路径，确保动态库能定位到同级或 Frameworks 下的依赖
    set_target_properties(gocef PROPERTIES
        BUILD_WITH_INSTALL_RPATH ON
        INSTALL_RPATH "@loader_path;@loader_path/../Frameworks"
    )

    # 2. macOS 专用多进程子程序 gocef_helper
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
    # ---------------- Linux 平台 ----------------
    find_package(PkgConfig REQUIRED)
    pkg_check_modules(GTK3 REQUIRED gtk+-3.0)

    add_library(gocef SHARED ${COMMON_SOURCES} linux_window.cpp)
    target_include_directories(gocef PRIVATE ${CEF_ROOT} ${GTK3_INCLUDE_DIRS})
    target_link_libraries(gocef PRIVATE
        libcef_lib
        libcef_dll_wrapper
        ${CEF_STANDARD_LIBS}
        ${GTK3_LIBRARIES}
    )
    # 让 libgocef.so 优先从自身所在目录加载 libcef.so
    set_target_properties(gocef PROPERTIES
        BUILD_WITH_INSTALL_RPATH ON
        INSTALL_RPATH "$ORIGIN"
    )
endif()
