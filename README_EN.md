
# Go-CEF: Minimalist Cross-Platform Go + Standalone Chromium Desktop Framework

[中文说明](./README.md) | **English**

**Go-CEF** is a lightweight, zero-GUI-dependency cross-platform desktop application framework powered by **Go** and **CEF (Chromium Embedded Framework)**.

Unlike Electron (which bundles Node.js), Qt/QCefView (which requires heavy C++ GUI toolkits), or Wails/Tauri (which rely on fragmented OS system WebViews), **Go-CEF** bridges a standalone modern Chromium engine to Go via a minimal C ABI layer (< 500 lines of native code), enabling **consistent rendering across all platforms**, **pure in-memory frontend asset loading**, and **bidirectional async JS ↔ Go RPC**.

---

## ✨ Key Features

* **Bundled Modern Chromium Engine**: Ships with a fixed, up-to-date Chromium engine via CEF. Guarantees 100% consistent CSS/JS behavior across Windows, macOS, and Linux—no more OS WebView fragmentation (WebView2 / WKWebView / WebKitGTK).
* **Zero CGO & No Heavy GUI Toolkits**:
  * **Windows**: Loads `gocef.dll` natively via Go's built-in `syscall`.
  * **macOS & Linux**: Dynamically loads `.dylib` / `.so` via `purego`.
  * Develop Go backend logic and frontend UI without installing local C++ toolchains or CGO cross-compilers.
* **Pure In-Memory Frontend Assets (`app://local/`)**:
  * Frontend assets (HTML/CSS/JS or Vue/React/Vite builds) are compiled directly into the Go binary via `//go:embed`.
  * Served through a custom `app://local/` scheme handler directly from Go memory—**zero local HTTP ports** and **no exposed HTML source files** in the installation directory.
* **Bidirectional Async JS ↔ Go Communication**:
  * **JS → Go**: Wraps CEF's native `CefMessageRouter` into a clean `Promise` API (`await window.go.invoke(...)`), dispatching requests to isolated Goroutines without blocking the UI thread.
  * **Go → JS**: Push real-time events or invoke global JS functions anytime from Go background routines (`CallJS(...)`).
* **Native Frameless Window & Custom Titlebar**: Built-in frameless window styles, native drop shadows/rounded corners, edge resizing, and HTML titlebar dragging (`win.drag` / `win.min` / `win.max` / `win.close`) across all three desktop OSes.
* **Out-of-the-Box Cloud CI/CD**: Pre-configured GitHub Actions workflow automatically fetches CEF SDKs and builds release packages for **Windows (x64)**, **macOS (ARM64)**, and **Linux (x64)** in the cloud.

---

## 📊 Architecture Comparison

| Feature | Electron | Wails / Tauri | Qt + QCefView | **Go-CEF (This Project)** |
| :--- | :--- | :--- | :--- | :--- |
| **Rendering Engine** | Bundled Chromium | OS System WebView (Inconsistent) | Bundled Chromium | **Bundled Chromium** |
| **Extra Runtime / GUI** | Node.js + V8 | None | Full Qt Runtime | **None (Go + Minimal C Glue)** |
| **Backend Language** | JS / TS | Go / Rust | C++ | **Go** |
| **Asset Delivery** | ASAR / Local Files | Embedded Memory | Local Files / Zip | **Go `embed.FS` Custom Scheme** |
| **CGO Requirement** | None | Required (Wails) | C++ Build Required | **Zero CGO** |

---

## 📁 Project Structure

```text
.
├── .github/workflows/
│   └── build.yml           # GitHub Actions CI/CD for Windows, macOS, and Linux
├── cpp/                    # Minimal cross-platform C++20 glue layer
│   ├── CMakeLists.txt      # Cross-platform CMake build configuration
│   ├── gocef.h             # Pure C ABI exported to Go
│   ├── gocef_core.cpp      # CEF lifecycle, app:// scheme handler, MessageRouter
│   ├── platform_window.h   # Native window abstraction header
│   ├── win_window.cpp      # Windows Win32/DWM frameless window & edge resizing
│   ├── mac_window.mm       # macOS Cocoa frameless window & native dragging
│   ├── mac_helper.cpp      # macOS multi-process Helper subprocess
│   └── linux_window.cpp    # Linux GTK3/X11 frameless window & dynamic resizing
├── frontend/               # Frontend assets (embedded into Go binary at build time)
│   └── index.html          # Demo UI with custom titlebar & async RPC showcase
├── build_mac.sh            # macOS .app bundle generator & ad-hoc code signing script
├── loader_windows.go       # Windows native syscall DLL loader
├── loader_unix.go          # macOS / Linux purego dynamic library loader
├── main.go                 # Go entry point, embed.FS mounting & RPC bindings
└── go.mod                  # Go module definition
```

---

## 🚀 Quick Start

### 1. Bind Go Functions & Push Events to JS

Register backend methods in `main.go` using `Bind`:

```go
// Expose a Go function to frontend JS
Bind("getSystemInfo", func(params json.RawMessage) (any, error) {
    return map[string]any{
        "os":   runtime.GOOS,
        "arch": runtime.GOARCH,
    }, nil
})

// Push real-time data from Go to frontend JS
CallJS("onGoTick", map[string]string{
    "serverTime": time.Now().Format("15:04:05"),
})
```

Invoke Go functions from frontend JavaScript via `async/await`:

```javascript
// Call Go method asynchronously
const info = await window.go.invoke("getSystemInfo", { msg: "hello" });

// Global handler invoked by Go
window.onGoTick = function(data) {
    console.log("Received from Go:", data.serverTime);
};
```

### 2. Automated Cloud Builds (Windows / macOS / Linux)

1. Fork or push this repository to your GitHub account.
2. Trigger the `Build Cross-Platform Go-CEF App` workflow under the **Actions** tab (or push a version tag like `git tag v1.0.0 && git push --tags`).
3. Download ready-to-run packages directly from **Releases** or **Actions Artifacts**:
   * `GoCefDemo-windows-amd64.zip`
   * `GoCefDemo-macos-arm64.zip`
   * `GoCefDemo-linux-amd64.tar.gz`

---

## 📄 License

This project is licensed under the **MIT License** (underlying CEF binaries are governed by their respective BSD licenses).
