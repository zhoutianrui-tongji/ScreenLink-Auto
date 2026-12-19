#!/bin/bash
set -eu
cd "$(dirname "$0")"
mkdir -p work/UUSideKeys.app/Contents/MacOS
app="$HOME/Applications/UUSideKeys.app"
label=local.sky.UUSideKeys
plist="$HOME/Library/LaunchAgents/$label.plist"
mkdir -p "$HOME/Applications" "$HOME/Library/LaunchAgents"
test ! -e "$app" && test ! -e "$plist" || exit 1
clang -Wall -O2 UUSideKeys.c -framework ApplicationServices -o work/UUSideKeys.app/Contents/MacOS/UUSideKeys
cat > work/UUSideKeys.app/Contents/Info.plist <<PL
<plist version="1.0"><dict>
<key>CFBundleIdentifier</key><string>$label</string>
<key>CFBundleExecutable</key><string>UUSideKeys</string>
<key>CFBundleName</key><string>UUSideKeys</string>
<key>CFBundlePackageType</key><string>APPL</string>
<key>CFBundleVersion</key><string>1</string>
<key>CFBundleShortVersionString</key><string>1.0</string>
<key>LSUIElement</key><true/>
</dict></plist>
PL
codesign -fs - work/UUSideKeys.app
ditto work/UUSideKeys.app "$app"
cat > "$plist" <<PL
<plist version="1.0"><dict>
<key>Label</key><string>$label</string>
<key>ProgramArguments</key><array><string>$app/Contents/MacOS/UUSideKeys</string></array>
<key>RunAtLoad</key><true/>
<key>KeepAlive</key><true/>
<key>LimitLoadToSessionType</key><string>Aqua</string>
<key>StandardOutPath</key><string>$HOME/Library/Logs/UUSideKeys.log</string>
</dict></plist>
PL
plutil -lint "$plist"
launchctl bootstrap gui/$(id -u) "$plist"
sleep 1
tail "$HOME/Library/Logs/UUSideKeys.log"
