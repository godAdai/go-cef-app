
#include "platform_window.h"
#include <windows.h>
#include <windowsx.h>
#include <dwmapi.h>
#include <string>

#pragma comment(lib, "dwmapi.lib")

// 在 CefInitialize 前启用高 DPI 感知，防止高分屏下页面模糊
void platform_pre_init() {
    SetProcessDPIAware();
}

// 无边框原生宿主窗口过程（支持四边/四角缩放 + 最大化尺寸修正）
static LRESULT CALLBACK FramelessWndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_NCCALCSIZE:
            // 返回 0 彻底隐藏原生标题栏与系统边框，保留客户区完整绘制
            if (wp == TRUE) return 0;
            break;

        case WM_NCHITTEST: {
            // 仅在非最大化状态下允许鼠标悬停窗口四周 6px 边缘调整大小
            if (!IsZoomed(hwnd)) {
                const int border = 6;
                RECT rc;
                GetWindowRect(hwnd, &rc);
                int x = GET_X_LPARAM(lp);
                int y = GET_Y_LPARAM(lp);

                bool left   = x >= rc.left && x < rc.left + border;
                bool right  = x <= rc.right && x > rc.right - border;
                bool top    = y >= rc.top && y < rc.top + border;
                bool bottom = y <= rc.bottom && y > rc.bottom - border;

                if (top && left)     return HTTOPLEFT;
                if (top && right)    return HTTOPRIGHT;
                if (bottom && left)  return HTBOTTOMLEFT;
                if (bottom && right) return HTBOTTOMRIGHT;
                if (left)            return HTLEFT;
                if (right)           return HTRIGHT;
                if (top)             return HTTOP;
                if (bottom)          return HTBOTTOM;
            }
            return HTCLIENT;
        }

        case WM_SIZE: {
            HWND cef_hwnd = GetWindow(hwnd, GW_CHILD);
            if (cef_hwnd) {
                RECT rc;
                GetClientRect(hwnd, &rc);
                // Windows 无边框窗口最大化时会向屏幕外溢出系统边框宽度，需内缩修正
                if (wp == SIZE_MAXIMIZED) {
                    int pad = GetSystemMetrics(SM_CXSIZEFRAME) + GetSystemMetrics(SM_CXPADDEDBORDER);
                    MoveWindow(cef_hwnd, pad, pad, rc.right - pad * 2, rc.bottom - pad * 2, TRUE);
                } else {
                    MoveWindow(cef_hwnd, 0, 0, rc.right - rc.left, rc.bottom - rc.top, TRUE);
                }
            }
            return 0;
        }

        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}
void* platform_create_window(const char* title, int width, int height, const char* url, CefRefPtr<CefClient> client) {
    HINSTANCE hInst = GetModuleHandle(nullptr);

    WNDCLASSEXW wc = {};
    wc.cbSize        = sizeof(WNDCLASSEXW);
    wc.style         = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc   = FramelessWndProc;
    wc.hInstance     = hInst;
    wc.hCursor       = LoadCursor(nullptr, IDC_ARROW);
    wc.lpszClassName = L"GoCefFramelessHost";
    RegisterClassExW(&wc);

    // UTF-8 标题转 UTF-16
    int wlen = MultiByteToWideChar(CP_UTF8, 0, title, -1, nullptr, 0);
    std::wstring wtitle(wlen > 0 ? wlen : 1, 0);
    if (wlen > 0) {
        MultiByteToWideChar(CP_UTF8, 0, title, -1, &wtitle[0], wlen);
    }

    // 计算屏幕居中坐标
    int sx = (GetSystemMetrics(SM_CXSCREEN) - width) / 2;
    int sy = (GetSystemMetrics(SM_CYSCREEN) - height) / 2;

    HWND hwnd = CreateWindowExW(
        0,
        L"GoCefFramelessHost",
        wtitle.c_str(),
        WS_POPUP | WS_THICKFRAME | WS_MINIMIZEBOX | WS_MAXIMIZEBOX | WS_VISIBLE,
        sx, sy, width, height,
        nullptr, nullptr, hInst, nullptr
    );

    // 扩展 DWM 玻璃边距（1px），恢复 Windows 原生阴影与 Win11 圆角特效
    MARGINS margins = { 1, 1, 1, 1 };
    DwmExtendFrameIntoClientArea(hwnd, &margins);

    // 获取客户区尺寸并将 CEF 浏览器作为子窗口嵌入
    RECT rc;
    GetClientRect(hwnd, &rc);
    CefWindowInfo window_info;
    window_info.SetAsChild(hwnd, CefRect(0, 0, rc.right - rc.left, rc.bottom - rc.top));

    CefBrowserSettings browser_settings;
    CefBrowserHost::CreateBrowser(window_info, client, url, browser_settings, nullptr, nullptr);

    return static_cast<void*>(hwnd);
}

void platform_window_action(void* native_win, const char* action) {
    if (!native_win || !action) return;
    HWND hwnd = static_cast<HWND>(native_win);
    std::string act(action);

    if (act == "drag") {
        ReleaseCapture();
        SendMessageW(hwnd, WM_NCLBUTTONDOWN, HTCAPTION, 0);
    } else if (act == "min") {
        ShowWindow(hwnd, SW_MINIMIZE);
    } else if (act == "max") {
        ShowWindow(hwnd, IsZoomed(hwnd) ? SW_RESTORE : SW_MAXIMIZE);
    } else if (act == "close") {
        PostMessageW(hwnd, WM_CLOSE, 0, 0);
    }
}
