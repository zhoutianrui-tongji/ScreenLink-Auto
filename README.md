# ScreenLink Auto 3.3.0

用 Windows 上的 UU 远程操作 Mac，另由 ScreenLink 在全屏时显示外接主屏的 2560 × 1440 画面。目标帧率上限 60 FPS，静止画面不强制补帧。项目独立运行，不修改 UU 或 Clash。仅用于你有权控制和共享的设备。

**3.2 / 3.3 传输与保护升级（Mac 3.3.0 与 Windows 3.2.0 配套；新 Windows 需 Mac 3.2+，新 Mac 仍兼容旧 Windows 3.1）**

- 握手升级到 v2（`U2/T2`），旧版 Windows 的 `U1/T1` 仍按 8+1 FEC、固定 18 Mbps 兼容运行。
- UDP 纠错从 8+1 改为 **4+1**（每 4 个数据分片带 1 个异或校验，可恢复同组任意 1 片丢失），开销 25%。
- **码率自适应**：Windows 每秒统计丢帧并通过 TCP 控制通道通知 Mac（1-2 帧 → 12 Mbps，≥3 帧 → 8 Mbps，连续 3 秒无丢包 → 恢复 18 Mbps）。
- 丢包恢复加快：缺片等待 24 → 12 ms，关键帧请求节流 180 → 80 ms；Windows 重组窗口 8 → 32 帧；UDP 失败回退 TCP 时间 120 → 30 秒。
- Mac 端 UDP 分片按 250 µs 节拍均匀发送（约 38 Mbps 上限，允许 2 个分片突发）；关键帧间隔 60 → 240 帧，峰值码率限制为平均码率的 1.5 倍。
- 流量保护（3.3）放宽为：每 5 秒检查一次（直连确认 + Clash 连接表审计），瞬态失败自动重试，连续 2 次失败才暂停；只有 Clash 连接表命中（出现 tailscale / screenlink 进程的连接，或目标端口 48726、对端 IP 命中）才立即暂停。移除了 nettop 物理网卡归属检查。

**3.1 起的直连保护仍然保留**：只在确认 Tailscale 直连后发送视频；失去直连或检查失败时会停止高清，UU 原生连接仍独立运行。保护范围与限制见 [直连保护](#直连保护)。

## 下载

| 文件 | 用途 |
| --- | --- |
| [Mac 安装包](downloads/ScreenLink-3.3.0-Mac-arm64.zip) | Apple Silicon，菜单栏 SL |
| [Windows 安装及更新包](downloads/ScreenLink-3.2.0-Windows.zip) | Windows 10/11 x64，支持兼容绘制 |
| [键盘和鼠标侧键助手](downloads/Input-Helpers.zip) | 选装，macOS 源码及安装、管理脚本 |
| [SHA-256 校验值](downloads/SHA256.txt) | 确认压缩包完整性 |

安装包由本地构建，Mac 使用临时签名，未公证。Windows 程序未签名。如系统不信任下载的程序，可检查源码后自行构建。无须关闭防火墙或系统安全保护。

## 从旧版升级

1. 保持 UU 窗口模式。退出 Windows 托盘旧版 ScreenLink。Mac 端若已安装 3.3.0，跳到第 3 步。
2. 从 SL 菜单退出旧版，解压 Mac 包后运行 Install.command。默认安装到 ~/Applications 并设置登录启动。更新签名后需要在「系统设置 → 隐私与安全性 → 屏幕与系统音频录制」重新开启 ScreenLinkAuto（关掉再打开），并按提示重新打开应用。
3. 完整解压 Windows 包，双击 Update.cmd（会保留配对密钥、Mac 地址和窗口绑定）。不要把旧版覆盖回去。
4. Mac 菜单 SL 点「恢复」。Windows 进入 UU 全屏。若 Windows 显示保护暂停，先确认网络，再点托盘「恢复高清」。恢复会重新检查路径。托盘菜单可查看当前传输（UDP + 纠错 / TCP）、修复包数、丢失帧数和码率状态。

## 首次安装

1. 两端安装 [Tailscale](https://tailscale.com/download)，加入同一网络。Mac 需独立版 Tailscale.app 放在 /Applications，Windows 需默认安装路径。Mac 使用外接主显示器，显示设置选 2560 × 1440。无需公网端口映射。
2. 此版本针对 Mac 上的 Clash Verge 服务。其本地 Mihomo 用户套接字必须能读取 /connections。没有该接口时会拒绝传输。只需保持原有设置，不要开放公网控制端口。
3. Mac 解压后双击 Install.command，授权录屏，SL 点「恢复」或「刷新设备列表」，选择唯一允许的 Windows。若电脑刚启动尚未登录 Tailscale，登录后再刷新。
4. Mac 双击 ShowPairing.command，在访达定位本机生成的 pair.key。通过可信的私密通道将其传给自己的 Windows，放在解压后的 Install.cmd 同级。不要使用公开网盘、聊天截图或 Git 分享。安装包不含任何配对密钥。
5. Windows 双击 Install.cmd，选择自己的 Mac。安装到 %LOCALAPPDATA%\ScreenLinkAuto 并添加登录快捷方式。确认成功后移除下载目录中的临时密钥副本，保留两端安装目录内的密钥。
6. 在 UU 中打开远程桌面。右键 ScreenLink 托盘 → 选择 UU 远程窗口 → 选标题含目标 Mac 名称的 GameViewer.exe。确认进程路径后，回到 UU 全屏并采用等比适应。绑定按程序路径保存，连接其他电脑时请先暂停。

## 操作

| 功能 | 方法 |
| --- | --- |
| 找到原生工具栏 | 移到屏幕顶边，停留后向下移动到工具栏 |
| 暂停、恢复 | 托盘菜单或 Ctrl + Alt + 7 |
| 绑定 | 托盘菜单或 Ctrl + Alt + 主键盘 8 |
| 退出 Windows 程序 | 托盘退出或 Ctrl + Alt + 9 |
| 有双指针 | 在 Mac SL 菜单取消勾选「在视频中显示 Mac 光标」 |
| 黑屏、GPU 不兼容 | 托盘选择兼容绘制。若仍异常，退出 ScreenLink 返回 UU |
| 打字延迟大 | 可勾选「操作优先」临时显示 UU 画面。该模式只观察系统最近输入时间、指针位置和鼠标键状态，不读取输入文字 |
| 检查画面 | 连续滚动后看托盘解码与绘制帧率。收齐帧到绘制的耗时不含网络、Mac 采集和显示器扫描时间 |

## 直连保护

- Mac 只监听自己的 Tailscale IPv4 地址，端口 48726。先核对已配对来源和挑战应答，再核对在线设备 ID、当前端点、内部路由、直连探测时 Tailscale UDP 套接字实际发送增量所在的物理接口、该接口到对端的可达性及 Clash Verge 的本地连接表。检测到 ScreenLink 或 Tailscale 经 Clash、目标地址或视频端口命中、检查失败时均停止高清。即使 Clash 判定 DIRECT，也保守暂停。
- Mac 活动期间每约 5 秒复查（直连确认：Tailscale 状态/端点/utun 路由/直连 ping；Clash 连接表审计）。发送许可从本轮检查开始计最多 12 秒，TCP 写入和 UDP 分片都检查有效期。瞬态检查失败（超时、CLI 慢等）会在 1.5 秒后自动重试，连续 2 次失败才暂停；Clash 连接表命中则立即暂停。网络路径更新事件会立刻触发一次重新校验，不再直接暂停。Mac 保护触发后会记住暂停，需手动恢复。
- Windows 自动识别唯一在线 Tailscale IPv4 网卡，使用 Tailscale 自带 ping 检查当前 Mac 的直连端点，并要求到该端点走硬件以太网或 Wi-Fi。约每 1.5 秒重查，探测有效期为 4 秒；超时或失败会退出覆盖并暂停。Windows 不读取 Clash 规则或连接表。
- 拒绝 DERP、Peer Relay、无法识别的 IPv6 外部端点和不符合检查条件的虚拟网卡。直连尚未建立时可先用 Tailscale 自带 ping 测试，确认 direct 后手动恢复。任何时候都不需要改 Clash 分流。
- UDP 优先，每 4 个数据分片加一个异或校验分片，并支持码率自适应。丢包严重时会尝试 TCP，两种协议都经过同一保护。传输依赖 Tailscale 隧道加密，不应脱离 Tailscale 使用。
- **采样保护不能保证代理套餐绝对零扣量。** 探测、配对、切换前已发出或排队的数据、检查间隙及不可见的外部代理仍可能产生流量。直连仍消耗普通宽带，UU 和其他程序独立计费。18 Mbps 的视频若持续一小时约 8.1 GB，另有纠错（25%）和协议开销。要求绝对不传高清时请退出两端 ScreenLink。

## 选装助手与卸载

键盘助手修正远程左右切换空间，侧键助手把 UU 注入的两个侧键映射到左右空间。Mac 需要 Xcode 命令行工具及辅助功能授权。解压 Input-Helpers.zip 后运行对应的 Install-*.command，已安装勿重复运行。使用同目录中文管理脚本停用、调整侧键方向或卸载。不同版本 UU 的事件来源可能不同。

Windows 先退出 ScreenLink，再运行 Uninstall.cmd；检查安装目录里是否还有旧程序备份与窗口绑定。Mac 先退出 SL，卸载 LaunchAgent local.sky.ScreenLinkAuto 并移除 ~/Library/LaunchAgents/local.sky.ScreenLinkAuto.plist 与 ~/Applications/ScreenLinkAuto.app。彻底撤销配对时清理两端配对文件及备份。Mac 数据目录为 ~/Library/Application Support/ScreenLinkAuto（`diag.log` 记录最近一次运行的握手、保护检查结果、码率切换与暂停原因，超过 512 KB 自动重建）。

## 开发与验证

见 [构建和验证](TESTING.md)。Mac 使用 ScreenCaptureKit 和 VideoToolbox。Windows 尝试 Media Foundation、D3D11 和 DirectComposition，失败后可用 CPU / GDI。实际吞吐、画质和 GPU 加速取决于两端设备与网络。
