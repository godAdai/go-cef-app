
#pragma once
#include "include/cef_browser.h"
#include "include/cef_client.h"

// 创建各平台原生无边框宿主窗口并嵌入 CEF 浏览器，返回底层窗口句柄（HWND / NSWindow* / GtkWidget*）
void* platform_create_window(const char* title, int width, int height, const char* url, CefRefPtr<CefClient> client);

// 执行原生窗口控制动作（支持: "drag" | "min" | "max" | "close"）
void platform_window_action(void* native_win, const char* action);

// 在 CefInitialize 之前执行平台前置初始化（macOS 初始化 NSApplication 协议 / Linux 初始化 GTK3 / Windows 启用高 DPI）
void platform_pre_init();
