
//go:build windows

package main

import (
	"path/filepath"
	"syscall"
	"unsafe"
)


func loadCrossPlatformLibs() error {
	exeDir := getExeDir()

	// 1. 加载 Windows 标准 C 库 ucrtbase.dll 获取 malloc
	ucrt := syscall.NewLazyDLL("ucrtbase.dll")
	mallocProc := ucrt.NewProc("malloc")
	libcMalloc = func(size uintptr) uintptr {
		r1, _, _ := mallocProc.Call(size)
		return r1
	}

	// 2. 加载同级目录下的 gocef.dll
	dll := syscall.NewLazyDLL(filepath.Join(exeDir, "gocef.dll"))
	if err := dll.Load(); err != nil {
		return err
	}

	initProc := dll.NewProc("gocef_init")
	createWinProc := dll.NewProc("gocef_create_frameless_window")
	winActProc := dll.NewProc("gocef_window_action")
	replyJsProc := dll.NewProc("gocef_reply_js")
	evalJsProc := dll.NewProc("gocef_eval_js")
	runLoopProc := dll.NewProc("gocef_run_loop")
	shutdownProc := dll.NewProc("gocef_shutdown")

	gocefInit = func(rpcCb, assetCb uintptr) int {
		r1, _, _ := initProc.Call(rpcCb, assetCb)
		return int(r1)
	}
	gocefCreateFrameless = func(title string, w, h int, url string) uintptr {
		tPtr, _ := syscall.BytePtrFromString(title)
		uPtr, _ := syscall.BytePtrFromString(url)
		r1, _, _ := createWinProc.Call(
			uintptr(unsafe.Pointer(tPtr)),
			uintptr(w),
			uintptr(h),
			uintptr(unsafe.Pointer(uPtr)),
		)
		return r1
	}
	gocefWindowAction = func(browserPtr uintptr, action string) {
		aPtr, _ := syscall.BytePtrFromString(action)
		winActProc.Call(browserPtr, uintptr(unsafe.Pointer(aPtr)))
	}
	gocefReplyJS = func(reqID uint64, success int, resultJSON string) {
		rPtr, _ := syscall.BytePtrFromString(resultJSON)
		replyJsProc.Call(uintptr(reqID), uintptr(success), uintptr(unsafe.Pointer(rPtr)))
	}
	gocefEvalJS = func(browserPtr uintptr, jsCode string) {
		cPtr, _ := syscall.BytePtrFromString(jsCode)
		evalJsProc.Call(browserPtr, uintptr(unsafe.Pointer(cPtr)))
	}
	gocefRunLoop = func() {
		runLoopProc.Call()
	}
	gocefShutdown = func() {
		shutdownProc.Call()
	}
	return nil
}
