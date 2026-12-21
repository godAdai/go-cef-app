
//go:build darwin || linux

package main

import (
	"fmt"
	"path/filepath"
	"runtime"

	"github.com/ebitengine/purego"
)

func loadCrossPlatformLibs() error {
	exeDir := getExeDir()

	var gocefLibPath string
	var libcName string

	if runtime.GOOS == "darwin" {
		gocefLibPath = filepath.Join(exeDir, "libgocef.dylib")
		libcName = "/usr/lib/libSystem.B.dylib"
	} else {
		gocefLibPath = filepath.Join(exeDir, "libgocef.so")
		libcName = "libc.so.6"
	}

	libc, err := purego.Dlopen(libcName, purego.RTLD_NOW|purego.RTLD_GLOBAL)
	if err != nil {
		return fmt.Errorf("加载系统 C 库 (%s) 失败: %w", libcName, err)
	}
	purego.RegisterLibFunc(&libcMalloc, libc, "malloc")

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
