#import <Cocoa/Cocoa.h>
#include "platform_window.h"
#include "include/cef_application_mac.h"
#include <string>

@interface GoCefApplication : NSApplication <CefAppProtocol> {
@private
    BOOL handlingSendEvent_;
}
@end

@implementation GoCefApplication
- (BOOL)isHandlingSendEvent { return handlingSendEvent_; }
- (void)setHandlingSendEvent:(BOOL)handlingSendEvent { handlingSendEvent_ = handlingSendEvent; }
- (void)sendEvent:(NSEvent*)event {
    CefScopedSendingEvent sendingEventScoper;
    [super sendEvent:event];
}
@end

void platform_pre_init() {
    [GoCefApplication sharedApplication];
    [NSApp setActivationPolicy:NSApplicationActivationPolicyRegular];
}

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

    [[window standardWindowButton:NSWindowCloseButton] setHidden:YES];
    [[window standardWindowButton:NSWindowMiniaturizeButton] setHidden:YES];
    [[window standardWindowButton:NSWindowZoomButton] setHidden:YES];

    [window center];
    [window makeKeyAndOrderFront:nil];
    [NSApp activateIgnoringOtherApps:YES];

    NSView* contentView = [window contentView];
    [contentView setAutoresizesSubviews:YES];

    CefWindowInfo window_info;
    window_info.SetAsChild((CefWindowHandle)contentView, CefRect(0, 0, width, height));

    CefBrowserSettings browser_settings;
    CefBrowserHost::CreateBrowser(window_info, client, url, browser_settings, nullptr, nullptr);

    dispatch_async(dispatch_get_main_queue(), ^{
        for (NSView* subview in [contentView subviews]) {
            [subview setAutoresizingMask:(NSViewWidthSizable | NSViewHeightSizable)];
        }
    });

    return (void*)window;
}

void platform_window_action(void* native_win, const char* action) {
    if (!native_win || !action) return;
    NSWindow* window = (NSWindow*)native_win;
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
