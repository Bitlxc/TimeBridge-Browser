# TimeBridge Browser

TimeBridge 是一款面向 Windows 98 SE 的原生网页阅读浏览器。它用 C 实现浏览器界面和本机排版，并在像素处理路径中使用 x86/MMX 汇编。目标是在老硬件上独立阅读现代网页，而不是复刻 Chromium。

![Windows 98 SE 虚拟机上的 TimeBridge 粉绿阅读界面](docs/screenshots/win98-reader.png)

*Windows 98 SE 虚拟机运行截图。*

## 能做什么

- **独立读网页**：通过 HTTP(S) 取回网页，在 Win98 本机解析和排版，不需要现代电脑实时渲染。支持 HTML、Markdown 和部分 CSS，包括表格、Flexbox 和 Grid 的受限组合；复杂页面可能降级显示。
- **阅读与导航**：抗锯齿文字、地址栏、可点击链接、长文分段续读和历史位置恢复。支持加载进度与 ETA，以及 JPEG、PNG、GIF 首帧和部分静态 SVG。
- **有限的动态内容**：用 Duktape 执行已支持的脚本，支持部分本机 WebSocket 场景。不是完整的现代浏览器 DOM 或 Web API 实现。
- **视频开发预览**：独立的开发构建支持受限的 H.264 fMP4 播放；AAC-LC 需要额外构建依赖和可用声卡。完整音画同步、B 站播放和 Pentium III 实机性能不属于已验收能力。

| 粉绿主题加载画面预览 | Win98 SE 上的网页阅读 |
| --- | --- |
| ![粉绿主题启动屏](docs/screenshots/loading-preview.png) | ![Win98 SE 上读取 Go 标准库文档](docs/screenshots/win98-go-docs.png) |

## 从源码构建

在现代 Windows 上准备 PowerShell、Python 和 32 位 MinGW 工具链。构建脚本默认从 `C:\mingw32\mingw32\bin` 查找工具，也可传 `-Toolchain`。签名步骤需要在开发机上配置自己的受信代码签名证书。

```powershell
.\win32\build.ps1 -Theme PinkGreen -Mode Win98 -SigningThumbprint <your-certificate-thumbprint>
```

显式指定签名指纹的产物位于 `build/signed/`。`Elegant` 为淡雅灰蓝主题；`Desktop` 可用于现代 Windows 对照。构建与运行细节见 [Win32 构建指南](win32/README.md)。本仓库不包含签名私钥、用户视频或 VM 镜像。

## 项目导航

| 路径 | 内容 |
| --- | --- |
| [`win32/`](win32/) | 原生界面、HTML/CSS 发布与排版、网络和播放器集成 |
| [`src/`](src/) | SWAR/MMX 像素内核、图像处理、媒体解复用与时序 |
| [`design/`](design/) | 两套 UI 设计、加载画面和阅读样式 |
| [`demo/`](demo/) | 本地样页、页面包和构建期资源工具 |
| [`tests/`](tests/) | 单元测试、交互回归和 Win98 验收样张 |

详见 [开发进度](PROGRESS.md)、[后续架构](ARCHITECTURE-NEXT.md) 和 [视频设计](TimeBridge-Video-Design.md)。

## 许可证

TimeBridge Browser 的原创代码采用 [GNU GPL v3（GPL-3.0-only）](LICENSE)。移植代码、第三方库和字体保留各自的许可证与声明，详见[许可范围与第三方声明](THIRD_PARTY_NOTICES.md)。分发浏览器 EXE 时，请一并按 GPLv3 提供对应源码和许可声明。
