#!/bin/bash
label=local.sky.UUKeyFix
domain="gui/$(id -u)"
plist="$HOME/Library/LaunchAgents/$label.plist"
app="$HOME/Applications/UUKeyFix.app"
log="$HOME/Library/Logs/UUKeyFix.log"
if launchctl print "$domain/$label" >/dev/null 2>&1; then
 echo "已加载。最近状态：$(tail -1 "$log")"
else
 echo "未加载"
fi
echo "1 停用并取消登录自启    2 恢复运行和自启    3 卸载    回车退出"
read -r choice
case "$choice" in
1) launchctl disable "$domain/$label" && { launchctl bootout "$domain/$label" 2>/dev/null || true; echo 已停用; };;
2) launchctl enable "$domain/$label" && { launchctl print "$domain/$label" >/dev/null 2>&1 || launchctl bootstrap "$domain" "$plist"; } && echo 已启用;;
3) echo "确认卸载 UUKeyFix 请输入 YES"; read -r yn
   if [[ "$yn" == YES ]]; then
   launchctl bootout "$domain/$label" 2>/dev/null || true
   launchctl enable "$domain/$label"
   dest="$HOME/.Trash/UUKeyFix-$(date +%s)"
   mkdir "$dest" || exit 1
   for item in "$app" "$plist" "$log"; do
   if [[ -e "$item" ]]; then mv "$item" "$dest/" || exit 1; fi
   done
   echo 已移到废纸篓。可在系统设置的辅助功能列表中移除授权。
   fi;;
esac
