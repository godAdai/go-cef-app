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
	"strings"
	"sync"
	"time"
	"unsafe"

	"github.com/ebitengine/purego"
)

//go:embed all:frontend
var embeddedAssets embed.FS

func init() {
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

	gocefInit            func(rpcCb, assetCb uintptr) int
	gocefCreateFrameless func(title string, w, h int, url string) uintptr
	gocefWindowAction    func(browserPtr uintptr, action string)
	gocefReplyJS         func(reqID uint64, success int, resultJSON string)
	gocefEvalJS          func(browserPtr uintptr, jsCode string)
	gocefRunLoop         func()
	gocefShutdown        func()

	libcMalloc func(size uintptr) uintptr
)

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

func Bind(method string, fn HandlerFunc) {
	handlersMu.Lock()
	defer handlersMu.Unlock()
	handlers[method] = fn
}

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

func onLoadAsset(pathPtr *byte, outData *uintptr, outLen *int32, outMime *byte, mimeBufLen int32) uintptr {
	relPath := cStrToGo(pathPtr)
	subFS, err := fs.Sub(embeddedAssets, "frontend")
	if err != nil {
		return 0
	}

	data, err := fs.ReadFile(subFS, relPath)
	if err != nil {
		return 0
	}

	if len(data) > 0 {
		mem := libcMalloc(uintptr(len(data)))
		dst := unsafe.Slice((*byte)(unsafe.Pointer(mem)), len(data))
		copy(dst, data)
		*outData = mem
	} else {
		*outData = 0
	}
	*outLen = int32(len(data))

	ext := strings.ToLower(filepath.Ext(relPath))
	var mimeType string
	switch ext {
	case ".html", ".htm":
		mimeType = "text/html; charset=utf-8"
	case ".css":
		mimeType = "text/css; charset=utf-8"
	case ".js", ".mjs":
		mimeType = "application/javascript; charset=utf-8"
	case ".json":
		mimeType = "application/json; charset=utf-8"
	case ".svg":
		mimeType = "image/svg+xml"
	case ".png":
		mimeType = "image/png"
	case ".jpg", ".jpeg":
		mimeType = "image/jpeg"
	case ".woff2":
		mimeType = "font/woff2"
	default:
		mimeType = mime.TypeByExtension(ext)
		if mimeType == "" {
			mimeType = "application/octet-stream"
		}
	}

	mimeBytes := append([]byte(mimeType), 0)
	if len(mimeBytes) <= int(mimeBufLen) {
		mimeDst := unsafe.Slice(outMime, len(mimeBytes))
		copy(mimeDst, mimeBytes)
	}
	return 1
}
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

	clientPtr = gocefCreateFrameless("Go + CEF Cross-Platform App", 960, 640, "app://local/index.html")

	go func() {
		ticker := time.NewTicker(1 * time.Second)
		defer ticker.Stop()
		for t := range ticker.C {
			CallJS("onGoTick", map[string]string{
				"serverTime": t.Format("15:04:05"),
			})
		}
	}()

	gocefRunLoop()
	gocefShutdown()
}
