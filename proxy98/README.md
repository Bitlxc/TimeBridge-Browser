# Proxy98 0.2 · Pentium III 实机版

Win98 端监听 `127.0.0.1:7890`，同一个端口支持 HTTP、HTTPS CONNECT 和 SOCKS5 TCP。局域网里的现代 Windows 电脑运行配套 Mihomo，负责更新内置订阅。默认固定使用「美国02 境外中转」（Hysteria2），节点不可用时会保留该选择。

## 实机使用

1. 把 Win98 和现代 Windows 电脑接到同一个局域网。在 Win98 里点「开始 → 运行」，输入 `winipcfg`，选择实际以太网网卡，记下 IPv4 地址。
2. 在现代 Windows 上解压完整包，保留 `Host` 和 `Win98` 的目录结构。双击 `Host\Start-Host.cmd`，输入上一步的 Win98 IP，保留启动窗口。启动器会选择到这台 Win98 的本地网卡，绑定 `17890` 并只允许这台实机访问。它会显示实际主机 IP，并生成 `Win98\Proxy98.ini`。
3. 把 `Win98\Proxy98.exe` 和 `Win98\Proxy98.ini` 一起复制到 Win98，运行 `Proxy98.exe`。可以通过 Win98 已能使用的 U 盘，或刻录数据光盘传文件。也可以把配套 ISO 刻成 CD，直接从 Win98 光驱运行。如果主机端显示的地址有别于 ISO 预填的 `192.168.1.4`，将光盘中的 EXE 复制到硬盘并与新生成的 INI 放在同一目录。
4. 在 IE 的「工具 → Internet 选项 → 连接 → 局域网设置」启用代理，地址 `127.0.0.1`，端口 `7890`。高级设置里 HTTP 和「安全」代理都可以用这个地址和端口。其他软件可选 HTTP 或 SOCKS5。先打开 `http://example.com/` 验证普通网页能否访问。

如果 Win98 窗口的 `Upstream failures` 增长，核对窗口显示的主机 IP、两台电脑的网线连接和现代 Windows 防火墙。需要放行时，为 `Host\mihomo.exe` 创建 TCP `17890` 入站规则，并将远程地址限制为实机 IP。若实机 DHCP 地址变了，按新 IP 重新启动主机端。可用 `Host\Start-Host.cmd -Win98IP <Win98的IPv4> -BindIP <现代电脑的IPv4> -Port 17890` 手动指定参数。

## 范围与验证

Win98 端为 PE32 原生 EXE，使用 Windows 4.0 子系统、Winsock 1.1 和适用于 Pentium III 的 i486 指令基线。代理转发 TCP 流量。0.2 版改为在窗口线程内处理非阻塞网络事件，修复实机报告的 `Cannot start the listener thread.` 启动路径。窗口会显示最近的上游 Winsock 错误码。HTTPS 由浏览器建立 TLS，仍须由所用浏览器支持目标站点的 TLS 和证书。退出 Win98 窗口会停止本地代理，退出现代 Windows 启动窗口会停止订阅组件。

0.2 版已在现代 Windows 验证 8 路并行传输、TCP 半关闭、上游拒绝连接及真实订阅节点访问。0.1 版已在 Pentium III 实机运行到监听线程创建处，0.2 版实机待复测。完整 ZIP 与运行后生成的 `Host\data` 都含私人订阅数据。

运行 `proxy98\build.ps1` 可重建 Win98 EXE。主机组件采用 Mihomo `v1.19.34`，许可证见 `Host\Mihomo-LICENSE.txt`，对应源码见 https://github.com/MetaCubeX/mihomo/tree/v1.19.34 。
