
#pragma once
#include <stdint.h>

#ifdef _WIN32
  #define EXPORT __declspec(dllexport)
#else
  #define EXPORT __attribute__((visibility("default")))
#endif

#ifdef __cplusplus
extern "C" {
#endif

// 1. JS -> Go 统一调用回调签名
// req_id: 请求唯一 ID（用于 Go 处理完后异步回传）
// payload: 前端传来的 JSON 字符串 ({"method":"...","params":{...}})
typedef void (*OnJsCallGoCallback)(uint64_t req_id, const char* payload);

// 2. 自定义协议 app://local/ 静态资源读取回调签名
// path: 请求的相对路径（如 "index.html" 或 "assets/app.js"）
// out_data: Go 侧通过 C malloc 分配并填入文件字节流的指针（C++ 读取完会自动 free）
// out_len: 文件字节长度
// out_mime: MIME 类型缓冲区（如 "text/html"）
// mime_buf_len: out_mime 缓冲区最大长度
// 返回值: 1 表示成功读取，0 表示文件不存在 (404)
typedef int (*OnLoadAssetCallback)(
    const char* path,
    void** out_data,
    int* out_len,
    char* out_mime,
    int mime_buf_len
);

// 初始化 CEF 运行环境与自定义协议（必须在主线程调用，返回 1 成功，0 失败）
EXPORT int gocef_init(OnJsCallGoCallback rpc_cb, OnLoadAssetCallback asset_cb);

// 创建跨平台无边框原生窗口并嵌入 CEF 浏览器，返回窗口实例句柄
EXPORT void* gocef_create_frameless_window(const char* title, int width, int height, const char* url);

// 执行原生窗口控制动作（支持: "drag" | "min" | "max" | "close"）
EXPORT void gocef_window_action(void* browser_ptr, const char* action);

// Go 业务处理完成后，将 JSON 结果异步回传给对应的前端 Promise
EXPORT void gocef_reply_js(uint64_t req_id, int success, const char* result_json);

// Go 主动执行前端 JS 代码或调用前端全局方法
EXPORT void gocef_eval_js(void* browser_ptr, const char* js_code);

// 阻塞运行跨平台 CEF 主消息循环
EXPORT void gocef_run_loop();

// 关闭并清理 CEF 资源
EXPORT void gocef_shutdown();

#ifdef __cplusplus
}
#endif
