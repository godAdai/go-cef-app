
#include "platform_window.h"
#include <gtk/gtk.h>
#include <gdk/gdkx.h>
#include <X11/Xlib.h>
#include <cstdlib>
#include <string>

// ==================== 1. 前置初始化 GTK3 与 X11 后端 ====================
void platform_pre_init() {
    // 强制 GTK 在 Wayland 会话下走 XWayland，确保 CEF 能获取到有效的 X11 Window ID (XID)
    setenv("GDK_BACKEND", "x11", 1);
    int argc = 0;
    char** argv = nullptr;
    gtk_init(&argc, &argv);
}

// 监听 GTK 容器尺寸变化，同步调整底层 CEF X11 子窗口大小
static void OnContainerSizeAllocate(GtkWidget* widget, GdkRectangle* allocation, gpointer user_data) {
    auto* client_ptr = static_cast<CefClient*>(user_data);
    if (!client_ptr) return;

    GdkWindow* gdk_win = gtk_widget_get_window(widget);
    if (!gdk_win) return;

    Display* xdisplay = GDK_WINDOW_XDISPLAY(gdk_win);
    ::Window parent_xid = GDK_WINDOW_XID(gdk_win);

    ::Window root_return = 0;
    ::Window parent_return = 0;
    ::Window* children = nullptr;
    unsigned int nchildren = 0;

    if (XQueryTree(xdisplay, parent_xid, &root_return, &parent_return, &children, &nchildren) != 0) {
        if (children && nchildren > 0) {
            // CEF 嵌入的第一个子 X11 窗口即浏览器渲染宿主
            XMoveResizeWindow(xdisplay, children[0], 0, 0, allocation->width, allocation->height);
            XFlush(xdisplay);
        }
        if (children) {
            XFree(children);
        }
    }
}

// ==================== 2. 创建原生无边框 GTK 窗口并嵌入 CEF ====================
void* platform_create_window(const char* title, int width, int height, const char* url, CefRefPtr<CefClient> client) {
    GtkWidget* window = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    gtk_window_set_title(GTK_WINDOW(window), title ? title : "GoCefApp");
    gtk_window_set_default_size(GTK_WINDOW(window), width, height);
    gtk_window_set_position(GTK_WINDOW(window), GTK_WIN_POS_CENTER);

    // 隐藏系统默认标题栏边框
    gtk_window_set_decorated(GTK_WINDOW(window), FALSE);

    GtkWidget* vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_container_add(GTK_CONTAINER(window), vbox);

    // 绑定尺寸变化信号，确保最大化或调整窗口大小时网页同步铺满
    g_signal_connect(G_OBJECT(vbox), "size-allocate", G_CALLBACK(OnContainerSizeAllocate), client.get());

    gtk_widget_show_all(window);

    GdkWindow* gdk_win = gtk_widget_get_window(vbox);
    ::Window xid = GDK_WINDOW_XID(gdk_win);

    CefWindowInfo window_info;
    window_info.SetAsChild(xid, CefRect(0, 0, width, height));

    CefBrowserSettings browser_settings;
    CefBrowserHost::CreateBrowser(window_info, client, url, browser_settings, nullptr, nullptr);

    return static_cast<void*>(window);
}

// ==================== 3. 原生窗口控制动作 ====================
void platform_window_action(void* native_win, const char* action) {
    if (!native_win || !action) return;
    GtkWindow* window = GTK_WINDOW(native_win);
    std::string act(action);

    if (act == "drag") {
        GdkDisplay* display = gdk_display_get_default();
        GdkSeat* seat = gdk_display_get_default_seat(display);
        GdkDevice* pointer = gdk_seat_get_pointer(seat);
        int root_x = 0, root_y = 0;
        gdk_device_get_position(pointer, nullptr, &root_x, &root_y);
        // 触发系统窗口管理器接管拖动（鼠标左键 button = 1）
        gtk_window_begin_move_drag(window, 1, root_x, root_y, GDK_CURRENT_TIME);
    } else if (act == "min") {
        gtk_window_iconify(window);
    } else if (act == "max") {
        if (gtk_window_is_maximized(window)) {
            gtk_window_unmaximize(window);
        } else {
            gtk_window_maximize(window);
        }
    } else if (act == "close") {
        gtk_window_close(window);
    }
}
