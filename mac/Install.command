#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")"
umask 077
base="$HOME/Library/Application Support/ScreenLinkAuto"
app="$HOME/Applications/ScreenLinkAuto.app"
plist="$HOME/Library/LaunchAgents/local.sky.ScreenLinkAuto.plist"
mkdir -p "$base" "$HOME/Applications" "$HOME/Library/LaunchAgents"
if [[ ! -e "$base/pair.key" ]]; then
 (set -C; /usr/bin/openssl rand 32 > "$base/pair.key")
fi
test "$(stat -f %z "$base/pair.key")" = 32
if [[ ! -d ScreenLinkAuto.app ]]; then bash build.sh; fi
codesign --verify --strict ScreenLinkAuto.app
if pgrep -x ScreenLinkAuto >/dev/null; then echo '请先从 SL 菜单退出旧版。'; exit 1; fi
if [[ -d "$app" ]]; then ditto "$app" "$base/previous.app"; fi
ditto ScreenLinkAuto.app "$app"
codesign --verify --strict "$app"
if [[ ! -e "$plist" ]]; then
 cat > "$plist" <<PL
<plist version="1.0"><dict>
<key>Label</key><string>local.sky.ScreenLinkAuto</string>
<key>ProgramArguments</key><array><string>$app/Contents/MacOS/ScreenLinkAuto</string></array>
<key>RunAtLoad</key><true/>
<key>LimitLoadToSessionType</key><string>Aqua</string>
</dict></plist>
PL
 plutil -lint "$plist"
fi
open -g "$app" --args --paused
echo "已安装，当前暂停。请授权录屏，再点 SL → 恢复。配对文件在 $base"
