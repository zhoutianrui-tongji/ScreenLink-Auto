set -eu
A=ScreenLinkAuto.app/Contents
mkdir -p "$A/MacOS"
cat > "$A/Info.plist" <<'PL'
<plist version="1.0"><dict>
<key>CFBundleIdentifier</key><string>local.sky.ScreenLinkAuto</string>
<key>CFBundleExecutable</key><string>ScreenLinkAuto</string>
<key>CFBundleName</key><string>ScreenLinkAuto</string>
<key>CFBundleShortVersionString</key><string>3.3.0</string>
<key>CFBundleVersion</key><string>13</string>
<key>CFBundlePackageType</key><string>APPL</string>
<key>LSUIElement</key><true/>
<key>NSScreenCaptureUsageDescription</key><string>仅在已配对的 Windows 请求高清画面时共享外接主屏。</string>
</dict></plist>
PL
swiftc -O Guard.swift main.swift -o "$A/MacOS/ScreenLinkAuto"
codesign -fs - ScreenLinkAuto.app
