#!/bin/bash
label=local.sky.UUSideKeys
domain="gui/$(id -u)"
plist="$HOME/Library/LaunchAgents/$label.plist"
app="$HOME/Applications/UUSideKeys.app"
log="$HOME/Library/Logs/UUSideKeys.log"
if launchctl print "$domain/$label" >/dev/null 2>&1; then
 echo "已加载。最近状态：$(tail -1 "$log")"
else
 echo "未加载"
fi
echo "1 停用并取消登录自启    2 恢复运行和自启    3 卸载    4 反转侧键方向    回车退出"
read -r choice
reverse="$HOME/Library/Preferences/local.sky.UUSideKeys.reverse"
case "$choice" in
4) if [[ -e "$reverse" ]]; then rm "$reverse" && echo 已恢复默认方向; else touch "$reverse" && echo 已反转方向; fi;;
1) launchctl disable "$domain/$label" && { launchctl bootout "$domain/$label" 2>/dev/null || true; echo 已停用; };;
2) launchctl enable "$domain/$label" && { launchctl print "$domain/$label" >/dev/null 2>&1 || launchctl bootstrap "$domain" "$plist"; } && echo 已启用;;
3) echo "确认卸载 UUSideKeys 请输入 YES"; read -r yn
   if [[ "$yn" == YES ]]; then
   launchctl bootout "$domain/$label" 2>/dev/null || true
   launchctl enable "$domain/$label"
   dest="$HOME/.Trash/UUSideKeys-$(date +%s)"
   mkdir "$dest" || exit 1
   for item in "$app" "$plist" "$log" "$reverse"; do
   if [[ -e "$item" ]]; then mv "$item" "$dest/" || exit 1; fi
   done
   echo 已移到废纸篓。可在系统设置的辅助功能列表中移除授权。
   fi;;
esac
