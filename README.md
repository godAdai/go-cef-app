
# Go-CEF：零第三方 GUI 依赖的 Go + 独立 Chromium 跨平台桌面框架

**Go-CEF** 是一个极简、纯净的跨平台桌面应用基础架构。它不依赖 Node.js（非 Electron），不依赖 Qt / Lazarus 等庞大控件库（非 QCefView / ENERGY），也不受操作系统自带 WebView 版本碎片化限制（非 Wails / Tauri 默认模式）。

<img width="960" height="641" alt="00000" src="https://github.com/user-attachments/assets/a11f9e2b-95e5-4993-9faa-0f7610f5a74b" />


本项目通过不到 500 行的纯 C ABI 胶水层将 **CEF (Chromium Embedded Framework)** 封装为标准动态库（`.dll` / `.dylib` / `.so`），由 **Go** 直接动态加载驱动，实现**固定现代 Chromium 内核渲染**、**前端静态资源全内存打包**以及 **JS ↔ Go 双向异步通信**。

---

## ✨ 核心亮点

* **固定最新 Chromium 内核**：自带稳定版 CEF 渲染引擎，Windows / macOS / Linux 三端视觉与 JS 特性 100% 一致，彻底告别系统 WebView2 / WKWebView / WebKitGTK 兼容性踩坑。
* **极简纯净、零 CGO 编译依赖**：
  * Windows 侧直接通过 Go 原生 `syscall` 加载 `gocef.dll`；
  * macOS / Linux 侧通过 `purego` 动态加载 `.dylib` / `.so`；
  * 平时编写 Go 业务与前端界面完全不需要本地安装 GCC / Clang / MSVC。
* **全内存静态资源加载（`app://local/`）**：
  * 前端页面（支持原生 HTML/JS 或 Vue / React / Vite 打包产物）通过 Go `//go:embed` 直接打入二进制内存。
  * 底层注册自定义 `app://local/` 协议直接从 Go 内存流式读取返回，**无需开启本地 HTTP 端口**，有效防止前端源码暴露在安装目录。
* **JS ↔ Go 双向异步通信**：
  * **JS 调 Go**：基于 CEF 原生 `CefMessageRouter` 封装为标准 `Promise` 接口（`await window.go.invoke(...)`），请求自动派发至独立 Goroutine 并发处理，绝不卡顿 UI 线程。
  * **Go 调 JS**：支持 Go 后台随时主动推送状态或执行前端全局方法（`CallJS(...)`）。
* **原生无边框窗口与自定义标题栏**：内置三端原生无边框窗口、系统阴影与圆角、边缘拖拽缩放以及 HTML 自定义标题栏控制（`win.drag` / `win.min` / `win.max` / `win.close`）。
* **云端全自动三端构建**：内置 GitHub Actions 工作流，无需在本地下载几百 MB 的 CEF SDK 或配置重型 IDE，推送代码即可在云端免费产出三端安装包。

---

## 📊 与主流桌面方案对比

| 维度 | Electron | Wails / Tauri | Qt + QCefView | **Go-CEF (本项目)** |
| :--- | :--- | :--- | :--- | :--- |
| **渲染内核** | 固定 Chromium | 系统自带 WebView（存在三端差异） | 固定 Chromium | **固定 Chromium** |
| **额外运行时** | 整套 Node.js + V8 | 无 | 整套 Qt 运行库 | **无（仅 Go + 极简 C++ 胶水）** |
| **后端语言** | JS / TS | Go / Rust | C++ | **Go** |
| **前端资源加载** | ASAR / 本地文件 | 内存嵌入 | 本地文件 / Zip | **Go `embed.FS` 纯内存协议** |
| **CGO 依赖** | 无 | Wails 依赖 CGO | 依赖 C++ 构建 | **零 CGO（纯 Go 构建）** |

---

## 📁 项目结构

```text
.
├── .github/workflows/
│   └── build.yml           # GitHub Actions 云端自动拉取 CEF 并编译打包三端产物
├── cpp/                    # 跨平台 C++ 胶水层源码
│   ├── CMakeLists.txt      # C++20 跨平台构建脚本
│   ├── gocef.h             # 暴露给 Go 的纯 C ABI 接口定义
│   ├── gocef_core.cpp      # CEF 生命周期、app:// 内存协议、MessageRouter 双向路由
│   ├── platform_window.h   # 原生窗口抽象接口
│   ├── win_window.cpp      # Windows Win32/DWM 无边框窗口与边缘缩放
│   ├── mac_window.mm       # macOS Cocoa 无边框窗口与原生拖拽
│   ├── mac_helper.cpp      # macOS 多进程架构专用 Helper 子进程
│   └── linux_window.cpp    # Linux GTK3/X11 无边框窗口与尺寸自适应
├── frontend/               # 前端页面目录（任意静态资源放入即自动打入内存）
│   └── index.html          # 内置无边框标题栏与双向通信演示页面
├── build_mac.sh            # macOS 标准 .app Bundle 结构生成与 Ad-hoc 签名脚本
├── loader_windows.go       # Windows 原生 syscall 动态库加载器
├── loader_unix.go          # macOS / Linux 基于 purego 的动态库加载器
├── main.go                 # Go 主程序入口、embed 资源挂载与业务函数绑定
└── go.mod                  # Go 模块依赖声明
```

---

## 🚀 快速开发与构建

### 1. 注册 Go 业务函数与调用前端

在 `main.go` 中通过 `Bind` 暴露后端能力：

```go
// 1. 注册供前端 JS 调用的 Go 函数
Bind("getSystemInfo", func(params json.RawMessage) (any, error) {
    return map[string]any{
        "os":   runtime.GOOS,
        "arch": runtime.GOARCH,
    }, nil
})

// 2. Go 后台主动调用前端全局 JS 函数
CallJS("onGoTick", map[string]string{
    "serverTime": time.Now().Format("15:04:05"),
})
```

在前端页面（`frontend/index.html`）中直接通过 `async/await` 调用：

```javascript
// JS 调用 Go
const res = await window.go.invoke("getSystemInfo", { msg: "hello" });

// 供 Go 主动推送调用的全局方法
window.onGoTick = function(data) {
    console.log("收到 Go 推送:", data.serverTime);
};
```

### 2. 云端一键打包（Windows / macOS / Linux）

1. Fork 或推送本仓库到你的 GitHub。
2. 打开仓库顶部的 **Actions** 页面运行构建（或推送版本标签 `git tag v1.0.0 && git push --tags`）。
3. 构建完成后即可在 **Artifacts** 或 **Releases** 页面直接下载三端安装包：
   * `GoCefDemo-windows-amd64.zip`
   * `GoCefDemo-macos-arm64.zip`
   * `GoCefDemo-linux-amd64.tar.gz`

---

## 📄 开源协议

本项目基于 **MIT License** 开源（底层 CEF 运行库遵循其官方 BSD 协议）。
