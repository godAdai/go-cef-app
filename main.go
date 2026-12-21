
package main

import (
	"embed"
	"encoding/json"
	"fmt"
	"io/fs"
	"mime"
	"os"
	"path/filepath"
	"runtime"
	"sync"
	"time"
	"unsafe"

	"github.com + /ebitengine/purego"
)

// 编译时将 frontend 目录下所有静态资源（含多级子目录）打入二进制内存
//go:embed all:frontend
var embeddedAssets embed.FS

func init() {
	// CEF 的 GUI 初始化与消息循环必须死锁在操作系统主线程
	runtime.LockOSThread()
}

type RpcRequest struct {
	Method string          `json:"method"`
	Params json.RawMessage `json:"params"`
}

type HandlerFunc func(params json.RawMessage) (any, error)

var (
	handlersMu sync.RWMutex
	handlers   = make(map[string]HandlerFunc)
	clientPtr  uintptr

	// C++ 桥接动态库导出的函数指针
	gocefInit            func(rpcCb, assetCb uintptr) int
	gocefCreateFrameless func(title string, w, h int, url string) uintptr
	gocefWindowAction    func(browserPtr uintptr, action string)
	gocefReplyJS         func(reqID uint64, success int, resultJSON string)
	gocefEvalJS          func(browserPtr uintptr, jsCode string)
	gocefRunLoop         func()
	gocefShutdown        func()

	// 标准 C 运行时 malloc（用于分配跨语言字节缓冲区，由 C++ 侧 free）
	libcMalloc func(size uintptr) uintptr
)
// getExeDir 获取当前可执行文件所在目录（兼容 Windows、Linux 与 macOS .app/Contents/MacOS）
func getExeDir() string {
	exe, err := os.Executable()
	if err != nil {
		cwd, _ := os.Getwd()
		return cwd
	}
	if realExe, err := filepath.EvalSymlinks(exe); err == nil {
		exe = realExe
	}
	return filepath.Dir(exe)
}

// loadCrossPlatformLibs 自动按操作系统加载对应的 gocef 动态库与系统 libc malloc
func loadCrossPlatformLibs() error {
	exeDir := getExeDir()

	var gocefLibPath string
	var libcName string

	switch runtime.GOOS {
	case "windows":
		gocefLibPath = filepath.Join(exeDir, "gocef.dll")
		libcName = "ucrtbase.dll"
	case "darwin":
		gocefLibPath = filepath.Join(exeDir, "libgocef.dylib")
		libcName = "/usr/lib/libSystem.B.dylib"
	case "linux":
		gocefLibPath = filepath.Join(exeDir, "libgocef.so")
		libcName = "libc.so.6"
	default:
		return fmt.Errorf("不支持的操作系统: %s", runtime.GOOS)
	}

	// 1. 加载系统 C 库获取标准 malloc
	libc, err := purego.Dlopen(libcName, purego.RTLD_NOW|purego.RTLD_GLOBAL)
	if err != nil {
		return fmt.Errorf("加载系统 C 库 (%s) 失败: %w", libcName, err)
	}
	purego.RegisterLibFunc(&libcMalloc, libc, "malloc")

	// 2. 加载自研 gocef 动态库
	dll, err := purego.Dlopen(gocefLibPath, purego.RTLD_NOW|purego.RTLD_GLOBAL)
	if err != nil {
		return fmt.Errorf("加载 %s 失败: %w", gocefLibPath, err)
	}
	purego.RegisterLibFunc(&gocefInit, dll, "gocef_init")
	purego.RegisterLibFunc(&gocefCreateFrameless, dll, "gocef_create_frameless_window")
	purego.RegisterLibFunc(&gocefWindowAction, dll, "gocef_window_action")
	purego.RegisterLibFunc(&gocefReplyJS, dll, "gocef_reply_js")
	purego.RegisterLibFunc(&gocefEvalJS, dll, "gocef_eval_js")
	purego.RegisterLibFunc(&gocefRunLoop, dll, "gocef_run_loop")
	purego.RegisterLibFunc(&gocefShutdown, dll, "gocef_shutdown")

	return nil
}
// Bind 注册供前端 JS 调用的 Go 业务函数
func Bind(method string, fn HandlerFunc) {
	handlersMu.Lock()
	defer handlersMu.Unlock()
	handlers[method] = fn
}

// CallJS 从 Go 后台主动调用前端全局 JS 函数并传入 JSON 数据
func CallJS(funcName string, data any) {
	if clientPtr == 0 {
		return
	}
	b, _ := json.Marshal(data)
	js := fmt.Sprintf("window.%s && window.%s(%s);", funcName, funcName, string(b))
	gocefEvalJS(clientPtr, js)
}

func cStrToGo(ptr *byte) string {
	if ptr == nil {
		return ""
	}
	var b []byte
	for p := ptr; *p != 0; p = (*byte)(unsafe.Add(unsafe.Pointer(p), 1)) {
		b = append(b, *p)
	}
	return string(b)
}

// onLoadAsset 响应 CEF 的 app://local/ 请求，直接从 embed.FS 内存读取静态文件
func onLoadAsset(pathPtr *byte, outData *uintptr, outLen *int32, outMime *byte, mimeBufLen int32) uintptr {
	relPath := cStrToGo(pathPtr)
	subFS, err := fs.Sub(embeddedAssets, "frontend")
	if err != nil {
		return 0
	}

	data, err := fs.ReadFile(subFS, relPath)
	if err != nil {
		return 0 // 返回 404
	}

	// 使用 C malloc 分配内存并拷贝字节，C++ 读取完毕后会自动调用 std::free 释放
	if len(data) > 0 {
		mem := libcMalloc(uintptr(len(data)))
		dst := unsafe.Slice((*byte)(unsafe.Pointer(mem)), len(data))
		copy(dst, data)
		*outData = mem
	} else {
		*outData = 0
	}
	*outLen = int32(len(data))

	mimeType := mime.TypeByExtension(filepath.Ext(relPath))
	if mimeType == "" {
		mimeType = "application/octet-stream"
	}
	mimeBytes := append([]byte(mimeType), 0)
	if len(mimeBytes) <= int(mimeBufLen) {
		mimeDst := unsafe.Slice(outMime, len(mimeBytes))
		copy(mimeDst, mimeBytes)
	}
	return 1
}
// onJsCallGo 接收前端 window.cefQuery 传来的调用请求，派发到独立 goroutine 异步执行
func onJsCallGo(reqID uint64, payloadPtr *byte) uintptr {
	raw := cStrToGo(payloadPtr)

	go func() {
		var req RpcRequest
		if err := json.Unmarshal([]byte(raw), &req); err != nil {
			gocefReplyJS(reqID, 0, `{"error":"invalid json request"}`)
			return
		}

		handlersMu.RLock()
		fn, ok := handlers[req.Method]
		handlersMu.RUnlock()

		if !ok {
			errJSON, _ := json.Marshal(map[string]string{
				"error": fmt.Sprintf("method not found: %s", req.Method),
			})
			gocefReplyJS(reqID, 0, string(errJSON))
			return
		}

		res, err := fn(req.Params)
		if err != nil {
			errJSON, _ := json.Marshal(map[string]string{
				"error": err.Error(),
			})
			gocefReplyJS(reqID, 0, string(errJSON))
			return
		}

		if res == nil {
			gocefReplyJS(reqID, 1, "null")
			return
		}

		resJSON, err := json.Marshal(res)
		if err != nil {
			gocefReplyJS(reqID, 0, `{"error":"failed to marshal response"}`)
			return
		}
		gocefReplyJS(reqID, 1, string(resJSON))
	}()

	return 0
}
func main() {
	if err := loadCrossPlatformLibs(); err != nil {
		panic(err)
	}

	rpcCb := purego.NewCallback(onJsCallGo)
	assetCb := purego.NewCallback(onLoadAsset)

	if gocefInit(rpcCb, assetCb) == 0 {
		panic("CEF 初始化失败")
	}

	// 1. 注册内置原生无边框窗口控制函数（供 HTML 自定义标题栏调用）
	Bind("win.drag", func(_ json.RawMessage) (any, error) {
		gocefWindowAction(clientPtr, "drag")
		return nil, nil
	})
	Bind("win.min", func(_ json.RawMessage) (any, error) {
		gocefWindowAction(clientPtr, "min")
		return nil, nil
	})
	Bind("win.max", func(_ json.RawMessage) (any, error) {
		gocefWindowAction(clientPtr, "max")
		return nil, nil
	})
	Bind("win.close", func(_ json.RawMessage) (any, error) {
		gocefWindowAction(clientPtr, "close")
		return nil, nil
	})

	// 2. 注册业务函数示例（供前端测试调用）
	Bind("getSystemInfo", func(params json.RawMessage) (any, error) {
		var p map[string]any
		_ = json.Unmarshal(params, &p)
		return map[string]any{
			"os":         runtime.GOOS,
			"arch":       runtime.GOARCH,
			"go_version": runtime.Version(),
			"received":   p["msg"],
			"timestamp":  time.Now().Format("2006-01-02 15:04:05"),
		}, nil
	})

	// 3. 创建无边框窗口并加载内嵌内存前端页面
	clientPtr = gocefCreateFrameless("Go + CEF Cross-Platform App", 960, 640, "app://local/index.html")

	// 4. 演示从 Go 后台每秒主动推送时间并调用前端 JS 方法
	go func() {
		ticker := time.NewTicker(1 * time.Second)
		defer ticker.Stop()
		for t := range ticker.C {
			CallJS("onGoTick", map[string]string{
				"serverTime": t.Format("15:04:05"),
			})
		}
	}()

	// 5. 阻塞运行 CEF 主消息循环，窗口关闭后清理退出
	gocefRunLoop()
	gocefShutdown()
}
