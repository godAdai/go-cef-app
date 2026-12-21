#include "gocef.h"
#include "platform_window.h"

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <map>
#include <mutex>
#include <string>

#if defined(_WIN32)
#include <process.h>
#define GET_PID() _getpid()
#else
#include <unistd.h>
#define GET_PID() getpid()
#endif

#include "include/cef_app.h"
#include "include/cef_browser.h"
#include "include/cef_client.h"
#include "include/cef_context_menu_handler.h" 
#include "include/cef_scheme.h"
#include "include/wrapper/cef_helpers.h"
#include "include/wrapper/cef_message_router.h"

#if defined(__APPLE__)
#include "include/wrapper/cef_library_loader.h"
#elif defined(_WIN32)
#include <windows.h>
#endif

// ==================== 全局状态与回调映射 ====================
static OnJsCallGoCallback g_go_callback = nullptr;
static OnLoadAssetCallback g_asset_callback = nullptr;
static std::filesystem::path g_temp_cache_dir;

static std::mutex g_cb_mutex;
static std::map<uint64_t, CefRefPtr<CefMessageRouterBrowserSide::Callback>> g_pending_callbacks;
static uint64_t g_next_req_id = 1;

// 包装窗口实例，同时持有平台原生窗口句柄与 CEF Browser 引用
struct GoCefWindowInstance {
    void* native_win = nullptr;
    CefRefPtr<CefBrowser> browser = nullptr;
};

// ==================== 1. 自定义协议 app://local/ (读取 Go embed 内存) ====================
class GoAssetResourceHandler : public CefResourceHandler {
public:
    bool Open(CefRefPtr<CefRequest> request, bool& handle_request, CefRefPtr<CefCallback> callback) override {
        handle_request = true;
        std::string url = request->GetURL().ToString();

        const std::string prefix = "app://local/";
        std::string path = (url.find(prefix) == 0) ? url.substr(prefix.size()) : "index.html";
        if (path.empty()) path = "index.html";

        size_t qpos = path.find_first_of("?#");
        if (qpos != std::string::npos) {
            path = path.substr(0, qpos);
        }

        if (g_asset_callback) {
            void* raw_data = nullptr;
            int raw_len = 0;
            char mime_buf[128] = {0};

            if (g_asset_callback(path.c_str(), &raw_data, &raw_len, mime_buf, sizeof(mime_buf)) == 1 && raw_data != nullptr) {
                data_.assign(static_cast<char*>(raw_data), static_cast<size_t>(raw_len));
                std::free(raw_data);
                mime_type_ = mime_buf[0] ? mime_buf : "application/octet-stream";
                status_code_ = 200;
                return true;
            }
        }

        status_code_ = 404;
        mime_type_ = "text/plain";
        data_ = "404 Not Found: " + path;
        return true;
    }

    void GetResponseHeaders(CefRefPtr<CefResponse> response, int64_t& response_length, CefString& redirectUrl) override {
        response->SetStatus(status_code_);
        // 剥离 "; charset=..." 后缀，仅传纯 MIME 类型给 SetMimeType
        std::string pure_mime = mime_type_;
        size_t semi = pure_mime.find(';');
        if (semi != std::string::npos) {
            pure_mime = pure_mime.substr(0, semi);
        }
        response->SetMimeType(pure_mime);
        response->SetCharset("utf-8");
        response_length = static_cast<int64_t>(data_.size());
    }

    bool Read(void* data_out, int bytes_to_read, int& bytes_read, CefRefPtr<CefResourceReadCallback> callback) override {
        size_t remain = data_.size() - offset_;
        if (remain == 0) {
            bytes_read = 0;
            return false;
        }
        size_t to_copy = (std::min)(static_cast<size_t>(bytes_to_read), remain);
        std::memcpy(data_out, data_.data() + offset_, to_copy);
        offset_ += to_copy;
        bytes_read = static_cast<int>(to_copy);
        return true;
    }

    void Cancel() override {}

private:
    std::string data_;
    std::string mime_type_;
    int status_code_ = 200;
    size_t offset_ = 0;
    IMPLEMENT_REFCOUNTING(GoAssetResourceHandler);
};

class GoSchemeHandlerFactory : public CefSchemeHandlerFactory {
public:
    CefRefPtr<CefResourceHandler> Create(CefRefPtr<CefBrowser> browser, CefRefPtr<CefFrame> frame,
                                         const CefString& scheme_name, CefRefPtr<CefRequest> request) override {
        return new GoAssetResourceHandler();
    }
    IMPLEMENT_REFCOUNTING(GoSchemeHandlerFactory);
};

// ==================== 2. 渲染进程处理器 (注入 window.cefQuery 与纯净 Alloy 模式) ====================
class GoCefRenderApp : public CefApp, public CefRenderProcessHandler {
public:
    void OnBeforeCommandLineProcessing(const CefString& process_type, CefRefPtr<CefCommandLine> command_line) override {
        command_line->AppendSwitch("use-alloy-style");
        command_line->AppendSwitch("disable-chrome-login-prompt");
    }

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
    IMPLEMENT_REFCOUNTING(GoCefRenderApp);
};
// ==================== 3. 浏览器主进程路由与生命周期 ====================
class GoMessageHandler : public CefMessageRouterBrowserSide::Handler {
public:
    bool OnQuery(CefRefPtr<CefBrowser> browser, CefRefPtr<CefFrame> frame, int64_t query_id,
                 const CefString& request, bool persistent, CefRefPtr<Callback> callback) override {
        uint64_t req_id = 0;
        {
            std::lock_guard<std::mutex> lock(g_cb_mutex);
            req_id = g_next_req_id++;
            g_pending_callbacks[req_id] = callback;
        }
        if (g_go_callback) {
            std::string req_str = request.ToString();
            g_go_callback(req_id, req_str.c_str());
        }
        return true;
    }
};

class GoCefClient : public CefClient,
                    public CefLifeSpanHandler,
                    public CefRequestHandler,
                    public CefContextMenuHandler {
public:
    explicit GoCefClient(GoCefWindowInstance* win_inst) : win_inst_(win_inst) {
        CefMessageRouterConfig config;
        router_ = CefMessageRouterBrowserSide::Create(config);
        handler_ = new GoMessageHandler();
        router_->AddHandler(handler_, false);
    }

    ~GoCefClient() override {
        delete handler_;
    }

    CefRefPtr<CefLifeSpanHandler> GetLifeSpanHandler() override { return this; }
    CefRefPtr<CefRequestHandler> GetRequestHandler() override { return this; }
    CefRefPtr<CefContextMenuHandler> GetContextMenuHandler() override { return this; }

    // 禁用浏览器默认右键菜单（移除 Back / Reload / View page source / Inspect）
    void OnBeforeContextMenu(CefRefPtr<CefBrowser> browser,
                             CefRefPtr<CefFrame> frame,
                             CefRefPtr<CefContextMenuParams> params,
                             CefRefPtr<CefMenuModel> model) override {
        model->Clear();
    }

    bool OnBeforePopup(CefRefPtr<CefBrowser> browser,
                       CefRefPtr<CefFrame> frame,
                       int popup_id,
                       const CefString& target_url,
                       const CefString& target_frame_name,
                       CefLifeSpanHandler::WindowOpenDisposition target_disposition,
                       bool user_gesture,
                       const CefPopupFeatures& popupFeatures,
                       CefWindowInfo& windowInfo,
                       CefRefPtr<CefClient>& client,
                       CefBrowserSettings& settings,
                       CefRefPtr<CefDictionaryValue>& extra_info,
                       bool* no_javascript_access) override {
        return true;
    }

    void OnAfterCreated(CefRefPtr<CefBrowser> browser) override {
        CEF_REQUIRE_UI_THREAD();
        if (win_inst_) {
            win_inst_->browser = browser;
        }
    }

    void OnBeforeClose(CefRefPtr<CefBrowser> browser) override {
        CEF_REQUIRE_UI_THREAD();
        router_->OnBeforeClose(browser);
        if (win_inst_) {
            win_inst_->browser = nullptr;
        }
        CefQuitMessageLoop();
    }

    bool OnProcessMessageReceived(CefRefPtr<CefBrowser> browser, CefRefPtr<CefFrame> frame,
                                  CefProcessId source_process, CefRefPtr<CefProcessMessage> message) override {
        return router_->OnProcessMessageReceived(browser, frame, source_process, message);
    }

private:
    GoCefWindowInstance* win_inst_ = nullptr;
    CefRefPtr<CefMessageRouterBrowserSide> router_;
    GoMessageHandler* handler_ = nullptr;
    IMPLEMENT_REFCOUNTING(GoCefClient);
};


// ==================== 4. 导出给 Go 的纯 C ABI 接口 ====================
int gocef_init(OnJsCallGoCallback rpc_cb, OnLoadAssetCallback asset_cb) {
    g_go_callback = rpc_cb;
    g_asset_callback = asset_cb;

#if defined(__APPLE__)
    static CefScopedLibraryLoader library_loader;
    if (!library_loader.LoadInMain()) {
        return 0;
    }
    CefMainArgs main_args(0, nullptr);
#elif defined(_WIN32)
    CefMainArgs main_args(GetModuleHandle(nullptr));
#else
    CefMainArgs main_args(0, nullptr);
#endif

    CefRefPtr<GoCefRenderApp> app(new GoCefRenderApp());

#if !defined(__APPLE__)
    int exit_code = CefExecuteProcess(main_args, app, nullptr);
    if (exit_code >= 0) {
        std::exit(exit_code);
    }
#endif

    platform_pre_init();

    CefSettings settings;
    settings.no_sandbox = true;
    settings.multi_threaded_message_loop = false;
    settings.log_severity = LOGSEVERITY_DISABLE;

    // 按当前进程 PID 分配独立的临时 root_cache_path，消除多开时的 Chromium 单例锁冲突
    std::error_code ec;
    g_temp_cache_dir = std::filesystem::temp_directory_path(ec) / ("gocef_cache_" + std::to_string(GET_PID()));
    std::filesystem::create_directories(g_temp_cache_dir, ec);
    auto u8_path = g_temp_cache_dir.u8string();
    CefString(&settings.root_cache_path).FromString(std::string(reinterpret_cast<const char*>(u8_path.data()), u8_path.size()));

    if (!CefInitialize(main_args, settings, app, nullptr)) {
        return 0;
    }

    CefRegisterSchemeHandlerFactory("app", "local", new GoSchemeHandlerFactory());
    return 1;
}

void* gocef_create_frameless_window(const char* title, int width, int height, const char* url) {
    auto* win_inst = new GoCefWindowInstance();
    CefRefPtr<GoCefClient> client(new GoCefClient(win_inst));
    win_inst->native_win = platform_create_window(title, width, height, url, client);
    return static_cast<void*>(win_inst);
}

void gocef_window_action(void* browser_ptr, const char* action) {
    if (!browser_ptr || !action) return;
    auto* win_inst = static_cast<GoCefWindowInstance*>(browser_ptr);
    platform_window_action(win_inst->native_win, action);
}

void gocef_reply_js(uint64_t req_id, int success, const char* result_json) {
    CefRefPtr<CefMessageRouterBrowserSide::Callback> cb;
    {
        std::lock_guard<std::mutex> lock(g_cb_mutex);
        auto it = g_pending_callbacks.find(req_id);
        if (it == g_pending_callbacks.end()) return;
        cb = it->second;
        g_pending_callbacks.erase(it);
    }
    if (success) {
        cb->Success(result_json ? result_json : "");
    } else {
        cb->Failure(-1, result_json ? result_json : "unknown error");
    }
}

void gocef_eval_js(void* browser_ptr, const char* js_code) {
    if (!browser_ptr || !js_code) return;
    auto* win_inst = static_cast<GoCefWindowInstance*>(browser_ptr);
    if (win_inst->browser && win_inst->browser->GetMainFrame()) {
        CefRefPtr<CefFrame> frame = win_inst->browser->GetMainFrame();
        frame->ExecuteJavaScript(js_code, frame->GetURL(), 0);
    }
}

void gocef_run_loop() {
    CefRunMessageLoop();
}

void gocef_shutdown() {
    CefShutdown();
    if (!g_temp_cache_dir.empty()) {
        std::error_code ec;
        std::filesystem::remove_all(g_temp_cache_dir, ec);
    }
}
