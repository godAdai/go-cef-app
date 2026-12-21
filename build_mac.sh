
#!/bin/bash
set -e

APP_NAME="GoCefDemo"
BUNDLE_ID="com.example.gocefdemo"
CEF_DIR="./third_party/cef"
BUILD_CPP_DIR="./cpp/build"
OUT_DIR="./dist"
APP_BUNDLE="${OUT_DIR}/${APP_NAME}.app"

echo "=== 1. 编译 C++ 动态库 (libgocef.dylib) 与 Helper 子进程 ==="
mkdir -p "${BUILD_CPP_DIR}"
cmake -S ./cpp -B "${BUILD_CPP_DIR}" -DCMAKE_BUILD_TYPE=Release
cmake --build "${BUILD_CPP_DIR}" --config Release -j$(sysctl -n hw.ncpu)

echo "=== 2. 编译 Go 主程序 ==="
mkdir -p "${OUT_DIR}"
go build -ldflags="-s -w" -o "${OUT_DIR}/${APP_NAME}" .

echo "=== 3. 构建标准 macOS .app Bundle 目录结构 ==="
rm -rf "${APP_BUNDLE}"
mkdir -p "${APP_BUNDLE}/Contents/MacOS"
mkdir -p "${APP_BUNDLE}/Contents/Frameworks"
mkdir -p "${APP_BUNDLE}/Contents/Resources"

# 拷贝 Go 主程序与 libgocef.dylib 到 MacOS 目录
cp "${OUT_DIR}/${APP_NAME}" "${APP_BUNDLE}/Contents/MacOS/${APP_NAME}"
cp "${BUILD_CPP_DIR}/libgocef.dylib" "${APP_BUNDLE}/Contents/MacOS/libgocef.dylib"

# 拷贝 CEF 核心 Framework 到 Frameworks 目录
cp -R "${CEF_DIR}/Release/Chromium Embedded Framework.framework" "${APP_BUNDLE}/Contents/Frameworks/"

# 写入主应用 Info.plist
cat > "${APP_BUNDLE}/Contents/Info.plist" <<EOF
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://apple.com">
<plist version="1.0">
<dict>
    <key>CFBundleExecutable</key><string>${APP_NAME}</string>
    <key>CFBundleIdentifier</key><string>${BUNDLE_ID}</string>
    <key>CFBundleName</key><string>${APP_NAME}</string>
    <key>CFBundlePackageType</key><string>APPL</string>
    <key>CFBundleShortVersionString</key><string>1.0.0</string>
    <key>NSHighResolutionCapable</key><true/>
    <key>LSMinimumSystemVersion</key><string>11.0</string>
</dict>
</plist>
EOF

echo "=== 4. 生成多进程 Helper.app 变体 ==="
HELPER_VARIANTS=("" " (Renderer)" " (GPU)" " (Plugin)" " (Alerts)")

for VARIANT in "${HELPER_VARIANTS[@]}"; do
    HELPER_NAME="${APP_NAME} Helper${VARIANT}"
    HELPER_BUNDLE="${APP_BUNDLE}/Contents/Frameworks/${HELPER_NAME}.app"
    mkdir -p "${HELPER_BUNDLE}/Contents/MacOS"

    cp "${BUILD_CPP_DIR}/gocef_helper" "${HELPER_BUNDLE}/Contents/MacOS/${HELPER_NAME}"

    # 格式化 Bundle ID 后缀（去除括号与空格，转为小写横线分隔）
    SUFFIX=$(echo "${VARIANT}" | tr -d '()' | tr ' ' '-' | tr '[:upper:]' '[:lower:]')
    cat > "${HELPER_BUNDLE}/Contents/Info.plist" <<EOF
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://apple.com">
<plist version="1.0">
<dict>
    <key>CFBundleExecutable</key><string>${HELPER_NAME}</string>
    <key>CFBundleIdentifier</key><string>${BUNDLE_ID}.helper${SUFFIX}</string>
    <key>CFBundleName</key><string>${HELPER_NAME}</string>
    <key>CFBundlePackageType</key><string>APPL</string>
    <key>LSUIElement</key><true/>
</dict>
</plist>
EOF
done

echo "=== 5. 执行 Ad-hoc 本地代码签名 ==="
codesign --force --deep --sign - "${APP_BUNDLE}"

echo "✅ macOS 打包完成：${APP_BUNDLE}"
