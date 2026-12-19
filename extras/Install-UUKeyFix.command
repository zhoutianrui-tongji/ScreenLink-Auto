#!/bin/bash
set -eu
cd "$(dirname "$0")"
mkdir -p work/UUKeyFix.app/Contents/MacOS
app="$HOME/Applications/UUKeyFix.app"
label=local.sky.UUKeyFix
plist="$HOME/Library/LaunchAgents/$label.plist"
mkdir -p "$HOME/Applications" "$HOME/Library/LaunchAgents"
test ! -e "$app" && test ! -e "$plist" || exit 1
clang -Wall -O2 UUKeyFix.c -framework ApplicationServices -o work/UUKeyFix.app/Contents/MacOS/UUKeyFix
cat > work/UUKeyFix.app/Contents/Info.plist <<PL
<plist version="1.0"><dict>
<key>CFBundleIdentifier</key><string>$label</string>
<key>CFBundleExecutable</key><string>UUKeyFix</string>
<key>CFBundleName</key><string>UUKeyFix</string>
<key>CFBundlePackageType</key><string>APPL</string>
<key>CFBundleVersion</key><string>1</string>
<key>CFBundleShortVersionString</key><string>1.0</string>
<key>LSUIElement</key><true/>
</dict></plist>
PL
codesign -fs - work/UUKeyFix.app
ditto work/UUKeyFix.app "$app"
cat > "$plist" <<PL
<plist version="1.0"><dict>
<key>Label</key><string>$label</string>
<key>ProgramArguments</key><array><string>$app/Contents/MacOS/UUKeyFix</string></array>
<key>RunAtLoad</key><true/>
<key>KeepAlive</key><true/>
<key>LimitLoadToSessionType</key><string>Aqua</string>
<key>StandardOutPath</key><string>$HOME/Library/Logs/UUKeyFix.log</string>
</dict></plist>
PL
plutil -lint "$plist"
launchctl bootstrap gui/$(id -u) "$plist"
sleep 1
tail "$HOME/Library/Logs/UUKeyFix.log"
