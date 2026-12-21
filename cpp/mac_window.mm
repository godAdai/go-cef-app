
#import <Cocoa/Cocoa.h>
#include "platform_window.h"
#include "include/cef_application_mac.h"
#include <string>

// ==================== 1. 实现 CEF 要求的 NSApplication 消息协议 ====================
@interface GoCefApplication : NSApplication <CefAppProtocol> {
@private
    BOOL handlingSendEvent_;
}
@end

@implementation GoCefApplication

- (BOOL)isHandlingSendEvent {
    return handlingSendEvent_;
}

- (void)setHandlingSendEvent:(BOOL)handlingSendEvent {
    handlingSendEvent_ = handlingSendEvent;
}

- (void)sendEvent:(NSEvent*)event {
    CefScopedSendingEvent sendingEventScoper;
    [super sendEvent:event];
}

@end

// 在 CefInitialize 前初始化 Cocoa 应用实例并设置为常规前台 GUI 应用
void platform_pre_init() {
    [GoCefApplication sharedApplication];
    [NSApp setActivationPolicy:NSApplicationActivationPolicyRegular];
}

// ==================== 2. 创建原生无边框 NSWindow 并嵌入 CEF NSView ====================
void* platform_create_window(const char* title, int width, int height, const char* url, CefRefPtr<CefClient> client) {
    NSRect frame = NSMakeRect(0, 0, width, height);
    NSWindowStyleMask style = NSWindowStyleMaskTitled |
                              NSWindowStyleMaskClosable |
                              NSWindowStyleMaskMiniaturizable |
                              NSWindowStyleMaskResizable |
                              NSWindowStyleMaskFullSizeContentView;

    NSWindow* window = [[NSWindow alloc] initWithContentRect:frame
                                                   styleMask:style
                                                     backing:NSBackingStoreBuffered
                                                       defer:NO];

    [window setTitle:[NSString stringWithUTF8String:(title ? title : "GoCefApp")]];
    [window setTitlebarAppearsTransparent:YES];
    [window setTitleVisibility:NSWindowTitleHidden];
    [window setReleasedWhenClosed:NO];

    // 隐藏系统默认红绿灯按钮，交由 HTML 自定义标题栏统一控制
    [[window standardWindowButton:NSWindowCloseButton] setHidden:YES];
    [[window standardWindowButton:NSWindowMiniaturizeButton] setHidden:YES];
    [[window standardWindowButton:NSWindowZoomButton] setHidden:YES];

    [window center];
    [window makeKeyAndOrderFront:nil];
    [NSApp activateIgnoringOtherApps:YES];

    NSView* contentView = [window contentView];
    [contentView setAutoresizesSubviews:YES];

    CefWindowInfo window_info;
    window_info.SetAsChild((__bridge CefWindowHandle)contentView, CefRect(0, 0, width, height));

    CefBrowserSettings browser_settings;
    CefBrowserHost::CreateBrowser(window_info, client, url, browser_settings, nullptr, nullptr);

    // 延迟一帧确保 CEF 子 NSView 随父窗口拉伸自适应大小
    dispatch_async(dispatch_get_main_queue(), ^{
        for (NSView* subview in [contentView subviews]) {
            [subview setAutoresizingMask:(NSViewWidthSizable | NSViewHeightSizable)];
        }
    });

    return (__bridge_retained void*)window;
}

// ==================== 3. 窗口控制与原生拖拽 ====================
void platform_window_action(void* native_win, const char* action) {
    if (!native_win || !action) return;
    NSWindow* window = (__bridge NSWindow*)native_win;
    std::string act(action);

    dispatch_async(dispatch_get_main_queue(), ^{
        if (act == "drag") {
            NSEvent* event = [NSApp currentEvent];
            if (event) {
                [window performWindowDragWithEvent:event];
            }
        } else if (act == "min") {
            [window miniaturize:nil];
        } else if (act == "max") {
            [window zoom:nil];
        } else if (act == "close") {
            [window performClose:nil];
        }
    });
}
