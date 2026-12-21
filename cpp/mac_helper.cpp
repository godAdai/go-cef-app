#include "include/cef_app.h"
#include "include/cef_scheme.h"
#include "include/wrapper/cef_cef_library_loader.h"
#include "include/wrapper/cef_message_router.h"

class HelperRenderApp : public CefApp, public CefRenderProcessHandler {
public:
    void OnRegisterCustomSchemes(CefRawPtr<CefSchemeRegistrar> registrar) override {
        registrar->AddCustomScheme(
            "app",
            CEF_SCHEME_OPTION_STANDARD | CEF_SCHEME_OPTION_SECURE |
            CEF_SCHEME_OPTION_CORS_ENABLED | CEF_SCHEME_OPTION_FETCH_ENABLED
        );
    }

    CefRefPtr<CefRenderProcessHandler> GetRenderProcessHandler() override {
        return this;
    }

    void OnWebKitInitialized() override {
        CefMessageRouterConfig config;
        router_ = CefMessageRouterRendererSide::Create(config);
    }

    void OnContextCreated(CefRefPtr<CefBrowser> browser, CefRefPtr<CefFrame> frame, CefRefPtr<CefV8Context> context) override {
        if (router_) router_->OnContextCreated(browser, frame, context);
    }

    void OnContextReleased(CefRefPtr<CefBrowser> browser, CefRefPtr<CefFrame> frame, CefRefPtr<CefV8Context> context) override {
        if (router_) router_->OnContextReleased(browser, frame, context);
    }

    bool OnProcessMessageReceived(CefRefPtr<CefBrowser> browser, CefRefPtr<CefFrame> frame,
                                  CefProcessId source_process, CefRefPtr<CefProcessMessage> message) override {
        if (router_) return router_->OnProcessMessageReceived(browser, frame, source_process, message);
        return false;
    }

private:
    CefRefPtr<CefMessageRouterRendererSide> router_;
    IMPLEMENT_REFCOUNTING(HelperRenderApp);
};

int main(int argc, char* argv[]) {
    // 动态加载位于主应用 Frameworks/ 目录下的 CEF 核心 Framework
    CefScopedLibraryLoader library_loader;
    if (!library_loader.LoadInHelper()) {
        return 1;
    }

    CefMainArgs main_args(argc, argv);
    CefRefPtr<HelperRenderApp> app(new HelperRenderApp());
    return CefExecuteProcess(main_args, app, nullptr);
}

