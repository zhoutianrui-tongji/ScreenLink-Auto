# 构建和验证

使用 Apple Silicon Mac、Swift、Xcode 命令行工具、Zig（0.17 已验证，0.13+ 应可用）。根目录运行以下命令。ZIG 请使用绝对路径，或将 zig 放到 PATH 后直接执行 bash package.sh。

```sh
ZIG=/absolute/path/to/zig bash package.sh
swiftc mac/Guard.swift tests/GuardTest.swift -o /tmp/sl-guard-test
/tmp/sl-guard-test
clang++ -std=c++17 tests/test210.cpp -Iwindows -o /tmp/sl-policy-test
/tmp/sl-policy-test
clang++ -std=c++17 tests/wiretest.cpp -Iwindows -o /tmp/sl-wire-test
python3 tests/wire.py /tmp/sl-wire-test
```

GuardTest 可选 --live 会读取本机 Tailscale 状态并测试列表中的第一台 Windows，不发送屏幕。程序实际只向已配对设备共享。检查接口均为只读，输出仅显示判断结果。不要在未经许可的网络上测试。

## 验收清单

1. 首次运行保持暂停，确认 UU 能单独使用。恢复后，在 Win 托盘核对 3.2.0，观察传输（UDP + 纠错 / TCP）、图形路径和实际绘制统计。
2. 确认屏幕顶部可展开 UU 菜单，切出远程窗口时立即移除高清层。暂停时 Mac 不应继续发送视频。
3. 在独立测试环境中模拟端点消失、转为中继、Clash 连接表命中及超时。Clash 命中应立即停止高清；瞬态检查失败自动重试一次，连续 2 次失败才暂停。不要在唯一远程控制通道上关闭网络做实验。
4. 核实发包时连接的是选定设备。检查 Mac 保护触发后不会在未点击恢复时自动分享。
5. 连续滚动时观察托盘「修复 / 丢失」计数和 Mac 的 `diag.log` 码率切换（18 / 12 / 8 Mbps）。

本次发布验证了 Mac 本地保护样例（Clash 连接表命中/异常）、分片 4+1 重组、窗口区域策略、Windows 跨平台编译，以及 Mac 3.3.0 + Windows 3.2.0 实机 UDP 连接与码率自适应。
