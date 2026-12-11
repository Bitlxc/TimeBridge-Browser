# TimeBridge Win98 长文档演示

## 当前几何 UI 与交互版构建

在项目根目录用 PowerShell 运行以下命令。工具链默认位于 `C:\mingw32\mingw32\bin`，可用 `-Toolchain` 指定。

```powershell
.\win32\build.ps1 -Theme Elegant   -Mode Desktop
.\win32\build.ps1 -Theme PinkGreen -Mode Desktop
.\win32\build.ps1 -Theme Elegant   -Mode Win98
.\win32\build.ps1 -Theme Elegant   -Mode Diagnostic
.\win32\build.ps1 -Theme PinkGreen -Mode Smoke
```

默认生成 `build/TimeBridge-Interactive-<Theme>-<Mode>-MMX.exe`。`Desktop` 用常规入口，`Win98` 与 `Diagnostic` 用自定义旧系统入口。`Diagnostic` 在 EXE 目录写 `tb_startup.log`，包含 `embedded UI font OK` 或 `using system UI font`。`Smoke` 在当前工作目录生成 `smoke_result.txt` 和启动屏、阅读页的 BMP 预览。结果 `0` 表示启动切换、滚动、字体、标签及地址栏消息级自检通过。`splash_progress_preview.bmp` 的 62% 来自测试输入。字体内嵌规则见 [ui_font/README.md](ui_font/README.md)，各目标验证状态见 [PROGRESS.md](../PROGRESS.md)。

## 本机构建签名与运行

应用、诊断、Smoke、Win98Smoke 和像素工具的构建脚本都会签署临时 EXE，校验签名与发布者指纹后才写入目标路径。默认使用当前开发账户的 `TimeBridge Local Development` 证书。更换签名身份时可指定 `-SigningThumbprint`。应用构建显式指定指纹时输出到 `build/signed/`。默认签名有效期至 2028-11-29，签名不带时间戳。

双击运行时打开 `%LOCALAPPDATA%\TimeBridge\bin` 中的 EXE。每次构建也会更新这里的同名副本，在替换前复核签名。开发机上项目 `build` 目录的 EXE 和快捷方式被 Windows 识别为 Internet 区域，本地安装目录属于本机区域。

从项目根目录运行以下命令。第一条启动默认灰蓝桌面版，第二条运行像素带回归。`run.ps1` 会按项目证书指纹验签并直接启动进程，返回程序退出码。Smoke 产物可通过 `-WorkingDirectory` 指定独立的已有目录。

```powershell
.\win32\run.ps1
.\win32\run.ps1 -Name test_pixel_band_x86.exe
```

Win98 来宾内可在独立可写目录运行 `-Mode Win98Smoke` 的 EXE。它使用旧系统入口、执行导航与像素回归，并将结果写入工作目录的 `smoke_result.txt`。返回 0 表示通过。

## Win98 自主调试执行端

自主调试构建仍使用项目签名脚本，默认输出会验签后复制到本机发布目录：

```powershell
.\win32\build.ps1 -Mode Win98 -Theme PinkGreen -Variant Reader -AutoDebug
.\win32\auto_runner\build.ps1
```

`tbagent.exe` 与随附的 `AGENT.INI` 必须放在同一可写目录。执行器只接受私有 IPv4 局域网服务地址，并用每设备独立 HMAC 密钥认证任务和结果。新设备首次登记时，由服务端生成独立密钥并创建 INI：

```powershell
python tools/auto_debug/server.py --root build/auto-debug-vm-acceptance register win98-vm 192.168.64.1 build/auto-debug-vm-acceptance/media/AGENT.INI --port 8089
```

当前 `win98-vm` 已登记，设备配置在 ISO 构建目录中已存在；不要再次运行这条登记命令，以免误用新密钥替换设备配置。其他设备须使用独立名称、密钥与 INI。

`AGENT.INI` 含设备密钥，不要提交到仓库、放进公共下载目录或与不受信任的机器共享。局域网传输没有 TLS，只能在隔离、可信的测试网络中使用。一次性测试可在 INI 的 `[Agent]` 节下增加 `Once=1`；省略该项时执行端常驻轮询。

先只启动任务服务，不启用 VMware 自动重置：

```powershell
python tools/auto_debug/server.py --root build/auto-debug-vm-acceptance serve --bind 192.168.64.1 --port 8089
```

把已签名的 `tbagent.exe`、私有 `AGENT.INI` 和 `win32/auto_runner/` 中的 `INSTALL.BAT`、`AUTORUN.REG`、`REMOVE.BAT`、`REMOVE.REG` 放到同一个私有安装介质或目录。在 Win98 来宾里运行 `INSTALL.BAT` 会将执行端安装到 `C:\TBDBG`，保留已有设备密钥配置，并添加登录启动项；之后无需旧 IE 或人工启动。执行端日志和任务仍在本地目录。运行 `C:\TBDBG\REMOVE.BAT` 可移除启动项但保留文件。先在隔离测试 VM 验证安装与卸载，再用于 P3。当前已生成私有介质 `build/auto-debug-vm-acceptance/TBDEBUG-AUTO.iso`，内含设备 HMAC 密钥，不要发布或交给其他设备；该 ISO 尚未挂载到来宾验收。

服务端队列已验签的自动调试构建和 UTF-8 脚本：

```powershell
python tools/auto_debug/server.py --root build/auto-debug-vm-acceptance queue win98-vm build/TimeBridge-Interactive-PinkGreen-Win98-MMX-Reader-AutoDebug.exe tests/auto-debug/github-smoke.tbs
```

命令输出的任务 ID 可用于 `status win98-vm <任务ID>` 查看阶段、最近磁盘余量、执行器日志和脚本结果；`cancel win98-vm <任务ID>` 会在执行端下次心跳时请求关闭本轮浏览器。已收到并确认的 CAB 会展开到对应任务目录。执行端不提供任意远程 shell。

### 视频闪光与音频时钟对拍

```powershell
python tools/generate_media_sync_fixture.py --verify-reference
.\tests\check_aac_decode.ps1 -FaadSource <固定提交目录> -LocalAv -Device
python tests/media_sync_guest.py build/test_media_local.exe
python tests/media_sync_guest.py build/test_media_local.exe --device
```

不加 `--device` 是确定性无声路径；加上则要求真实 Win98 `waveOut`，失败会返回非零且不使用无声模型替代。两个来宾步骤需顺序跑，都会占用已登记来宾的 `8089`。日志对照三个 PCM 提示与提交闪光时的设备位置；**不包含扬声器/显示器实测**。桌面浏览器另用 `tests/local_video_window.py` 验证实窗口的三个亮度和返回原阅读位置。

### Win98 原生 HTML 折叠区

普通网页内点击 `[+]`／`[-]` 或对应标题；阅读区可用 Tab/Shift+Tab 移动至折叠标题，Enter 或空格切换。内部真实链接仍按链接处理，拖选不切换。Back 的热历史保留展开状态和阅读位置；历史输入被淘汰后重新载入页面默认状态，不显示不可操作的控件。

```powershell
./tests/check_article.ps1
python tests/native_details_autodebug.py build/TimeBridge-Interactive-PinkGreen-Win98-MMX-OpenPseudo-AutoDebug.exe
python tests/native_details_autodebug.py build/TimeBridge-Interactive-PinkGreen-Win98-MMX-OpenPseudo-AutoDebug.exe --guest
python tests/native_details_autodebug.py build/TimeBridge-Interactive-PinkGreen-Win98-MMX-OpenPseudo-AutoDebug.exe --guest --groups
python tests/native_details_autodebug.py build/TimeBridge-Interactive-PinkGreen-Win98-MMX-OpenPseudo-AutoDebug.exe --guest --open-pseudo
python tests/guest_public_pages.py build/TimeBridge-Interactive-PinkGreen-Win98-MMX-OpenPseudo-AutoDebug.exe wpt-details-closed-origin htmlreference-details-origin govuk-details-style-origin
```

来宾步骤顺序执行，共用已登记的 `win98-vm` 和私有端口 `8089`。受控线校验 DOM 之外的真实键盘/鼠标输入、资源 GET、展开与后退像素；公网线分别验证初始隐藏与原站激活。已支持的作者 `[open]` 属性选择器会随切换重新匹配；关闭移除属性，重新打开创建空值，不重新取 HTML 或 CSS。同名 `<details>` 在每页 32 个槽内互斥，名称按 HTML 实体解码、区分大小写、上限 63 个 UTF-8 字节。`:open` 跟踪原生 `<details>` 的有效状态，包含同组自动关闭；不支持对话框、选择框的 `:open`，不实现脚本 `toggle` 事件或动态插入分组。再次展开时仍可能重新验证或获取图片。

### Win98 长侧栏与正文链接验收

`<nav>` 和字面 `role="navigation"` 中的链接共享 64 个解析标记／16 KiB `href` 预算。可用目标槽和 URL 区优先留给本页章节与正文链接；不为 ARIA 地标新增布局规则。超过限额的侧栏链接可能只显示文字。外链目标文档的片段落点另见下节。

```powershell
$exe = 'build/TimeBridge-Interactive-PinkGreen-Win98-MMX-ContentLinkReserve-AutoDebug.exe'
python tests/content_link_autodebug.py $exe --guest --details
python tests/guest_public_pages.py $exe linux-kernel-guide-origin sphinx-primer-origin
```

样张校对真实点击、空白和拖选不触发导航、页内跳转不发 GET、后退画面一致，以及折叠标题后外链不误跳到已移除的章节。两条来宾命令顺序执行；桌面对照去掉第一条的 `--guest`。公网样本不要求与现代浏览器像素一致。

### Win98 跨文档章节落点

普通静态 HTML 的首次来访可到达另一页的 `id`／`<a name>`，支持有界的百分号编码。目标较深时先在本机排到目标视口再显示，其后的行继续后台完成；已经保存的后退位置不被原始片段覆盖。找不到可读目标时从页首打开。当前不处理文本片段、隐藏子树的自动展开或脚本创建的锚点。

```powershell
$exe = 'build/TimeBridge-Interactive-PinkGreen-Win98-MMX-FragmentLanding-AutoDebug.exe'
python tests/fragment_landing_autodebug.py $exe --guest
python tests/guest_public_pages.py $exe linux-kernel-guide-origin sphinx-primer-origin sqlite-faq-fragment-origin
```

两条来宾命令顺序执行。回归区分目标首帧、尚未发布的页尾、后台完成、后退到主动停留的页首、重定向片段继承与覆盖；还核对片段不会出现在 HTTP 请求目标。公网脚本额外确认 Back 与链接点击前的正文像素一致。

### Win98 同文档 URL 别名

正文中相对或绝对 URL 的 `#章节` 若确实指回当前 HTTP(S) 文档，则复用本机布局，不重复请求。协议、主机、有效端口、去掉字面 `.` / `..` 段后的路径以及原样查询均必须一致。查询顺序、空查询、尾斜杠和百分号拼写变化仍可触发真实导航。空 `#` 和未匹配到同名目标的 `#top` 可回页首；后退恢复原位置，不改地址栏的片段。存在 `<base>` 时仍用原来的正常链接路径。只原地跳转已发布的可见目标，别名最多占 32 个片段需求键中的 8 个，并共用原链接槽。非字面别名未绑定到可见目标时，在原链接预算内退回跨文档定位，可能重新请求。

```powershell
$exe = 'build/TimeBridge-Interactive-PinkGreen-Win98-MMX-SameDocAliases-AutoDebug.exe'
python tests/same_document_autodebug.py $exe --guest --aliases-only
python tests/same_document_autodebug.py $exe --guest
python tests/guest_public_pages.py $exe sqlite-core-functions-alias-origin
```

第一条用禁止缓存的样张验证整段操作只发一个主文档 GET；第二条验证真正不同的地址会发请求，以及两次后退画面相同。桌面去掉 `--guest`。来宾命令顺序执行。

### Win98 长页首屏与续排验收

使用已登记、正在轮询的 Win98 来宾；无需另开任务服务或重启虚拟机。下面的测试会临时启动内网样张与任务服务，验签、排队并核对回传的坐标日志和截图。若 `8089` 已有任务服务，先确认没有活动任务，再停止该服务释放端口。

```powershell
.\win32\build.ps1 -Mode Win98 -Theme PinkGreen -Variant FirstScreen -AutoDebug
python tests/first_screen_autodebug.py build/TimeBridge-Interactive-PinkGreen-Win98-MMX-FirstScreen-AutoDebug.exe --guest win98-vm --bind 192.168.64.1
```

省略 `--guest` 和 `--bind` 可通过本机 `build/tbagent.exe` 在现代 Windows 执行同一脚本；不能代替来宾证据。`ASSERT_UNLAID` 要求正文含目标文本但尚无坐标，`MARK_VIEW` 和 `ASSERT_VIEW` 对比续排前后同一文字的可见坐标和顶部行。`CLICK_PENDING` 要求续排仍在运行且目标可见，再通过正文控件实际点击；`WAIT_LAYOUT` 等待已绘制的进度百分比和已知 ETA，既不强制推进排版也不要求固定耗时。脚本结果还要配合截图像素和源站请求计数判断，不能仅凭 EXE 退出码。

### Win98 外链 CSS 停滞回归

`[Prerender] CssWaitSeconds` 仍控制整批样式网络等待（默认 8 秒），不改变单次 CSS 连接的 3 秒截止或 2.5 秒读空闲截止。后者不是整份 CSS 的下载时限。普通文档连接期限不变。

```powershell
.\win32\build.ps1 -Mode Win98 -Theme PinkGreen -Variant StylesheetIdle -AutoDebug
python tests/stylesheet_idle_window.py --bind 192.168.64.1 --port 8084 --script build/css-idle-guest.tbs
```

保持样张服务运行，在已启动的私有任务服务中排队这个签名 EXE 和生成的脚本：

```powershell
python tools/auto_debug/server.py --root build/auto-debug-vm-acceptance queue win98-vm build/TimeBridge-Interactive-PinkGreen-Win98-MMX-StylesheetIdle-AutoDebug.exe build/css-idle-guest.tbs
```

预期 `/recovery` 保留不完整样式原想隐藏的正文，后续成功样式排出左右栏；`/progressing` 的持续分段响应完整应用；`/budget` 到共享截止后不再请求尾部样式。验收同时检查源站请求、来宾日志与截图；原站路径另以 `tests/auto-debug/github-columns-htop.tbs` 验证，不把样张当作公网证据。

### 压缩主文档与大页诊断

普通 HTML、纯文本和 Markdown 导航可以接收 gzip。压缩体、解压结果各限 2 MiB；使用已有网络窗和共享缓冲，先校验完整的 HTTP 和 gzip，再进入排版。网络进度按收到的传输字节报告，不把解压字节混进下载 ETA；正文发布上限另计。`.tbp`、二进制资源和转换器不走此协商。服务器不提供 gzip 时仍读原始文档。

`tests/document_gzip_autodebug.py <AutoDebug EXE> [--guest]` 检查 2 MiB 边界、分块、CRC、截断、尾随字节、包请求隔离和图文回归。`tests/large_page_trace_guest.py <AutoDebug EXE> <已保存的 SQLite SELECT HTML> <sqlite.css> --gzip --direct` 可对比同一原文字节的局域网 identity/gzip 与实际原站；AutoDebug 的 `NAV` 记录带事件发生时的相对耗时，不把日志冲刷时刻当作网络或排版耗时。另有 `--paced --socket-trace` 对照 48 KiB/s 和 24 KiB/s 的受控未压缩响应；`--direct-only --socket-trace` 单独测公网。`NAV socket` 的 `SO_RCVBUF` 不是 TCP 通告窗口。已知长度的文档超时显示已收/总计字节，不改默认 60 秒截止；对端短体保持截断提示。

在已取得至少 256 KiB 的定长未压缩文本、存在单个强 ETag 且无阻止拼接的策略时，EOF 或读取超时可触发一次同 URL 的 Range/If-Range。只接收与前缀版本、偏移与总量完全匹配的 206，不在磁盘保存半页。额外预算 55 秒、连接和读取空闲各限 8 秒，最终仍按完整正文进入本机排版。用 `tests/document_resume_autodebug.py`（可加 `--all-guest`）对拍接缝像素和拒绝路径；用 `--paced-resume` 检查首段超时后补齐。

### Win98 外链 gzip CSS 与仓库回放

```powershell
.\win32\build.ps1 -Mode Win98 -Theme PinkGreen -Variant StreamingCss -AutoDebug
python tests/css_gzip_autodebug.py build/TimeBridge-Interactive-PinkGreen-Win98-MMX-StreamingCss-AutoDebug.exe --guest
python tests/guest_public_pages.py build/TimeBridge-Interactive-PinkGreen-Win98-MMX-StreamingCss-AutoDebug.exe bitlxc-columns-origin bitlxc-readme-origin
```

省略 gzip 测试的 `--guest` 可在开发机用签名执行端核对同一组输入。测试要求只应用 HTTP 与 gzip 都完整的样式，区分压缩体超限、解压超限、gzip 截断或 CRC 错误、HTTP 截断，并确认失败后继续应用后面的样式。仓库两项可加 `--replay-bitlxc` 用 `build/bitlxc-repro.html`、`build/bitlxc-css/` 和 `build/bitlxc-{avatar,readme}-sample.png` 在来宾回放，检查实际左右坐标、README 原图像素和后退；该选项不测试原站 HTTPS。

### Win98 通用浮动菜单验收

```powershell
.\win32\build.ps1 -Mode Win98 -Theme PinkGreen -Variant FloatMenuBudget -AutoDebug
python tests/float_menu_autodebug.py build/TimeBridge-Interactive-PinkGreen-Win98-MMX-FloatMenuBudget-AutoDebug.exe --guest --cases wide,narrow,wrap,sqlite --output output/float-menu
```

无 `--guest` 时运行桌面回归；默认受控样本另覆盖逻辑浮动、取消浮动、溢出轴变化、清除浮动、复杂子项和容量回退。页面没有写入站点规则，SQLite 用原站 CSS 和 HTTPS。到达窄容器、逻辑浮动等边界不能产生无法点击或删掉的菜单文字。此回归不覆盖 JavaScript 搜索开关或一般 float 图文环绕。

### Win98 图像替代文字与链接回归

```powershell
.\win32\build.ps1 -Mode Win98 -Theme PinkGreen -Variant ImageFallback -AutoDebug
python tests/image_fallback_autodebug.py build/TimeBridge-Interactive-PinkGreen-Win98-MMX-ImageFallback-AutoDebug.exe --guest --public --output output/image-fallback
```

省略 `--guest --public` 可先在开发机跑受控样本。`CLICK_READER x y`、`DRAG_READER x1 y1 x2 y2` 只向当前可见正文控件发送客户区鼠标消息，`ASSERT_SELECTED "文本"` 检查控件的实际选区；这些指令只存在于 AutoDebug。使用受控页面检查实际像素、命中、拖选、请求及后退，再用 `--public` 分别复查 libpng 主页和 SQLite 原站。公网路径的超时不等同于图像解码失败。

### Win98 正文图片优先与原站 PNG 验收

```powershell
.\win32\build.ps1 -Mode Win98 -Theme PinkGreen -Variant PictureResolution -AutoDebug
python tests/image_priority_window.py build/TimeBridge-Interactive-PinkGreen-Win98-MMX-PictureResolution-AutoDebug.exe --guest
python tests/image_redirect_autodebug.py --openssl 'C:\Program Files\Git\usr\bin\openssl.exe'
```

两项使用已登记的 Win98 虚拟机与本机私有任务端口。前者检查源站请求、图片像素、原文顺序、重复与后退；后者独立生成临时 TLS CA，核对允许的一跳 302、被 CSP 拒绝的目标、第二次跳转不跟随，以及 `0.0.0.0` 解析结果不连接。测试不改系统信任、DNS 或公网设置。也可用 `--bind`、`--port` 和 `--script` 启动手动样张，再用 `--result <任务结果目录>` 验证回传 BMP。`tests/auto-debug/w3c-png-origin.tbs` 与 `tests/auto-debug/htop-image-origin.tbs` 单独用于公网直连；网络在主文档阶段失败时，不用本地样张替代该站点的验收。

### Win98 libavc 解码自检

该变体仅在 AutoDebug 任务启动时执行内嵌色条样本解码，不改变普通浏览器构建，也不访问网络页面：

```powershell
.\win32\build.ps1 -Mode Win98 -Theme PinkGreen -Variant AvcDecode -AutoDebug
python tools/auto_debug/server.py --root build/auto-debug-vm-acceptance queue win98-vm build/TimeBridge-Interactive-PinkGreen-Win98-MMX-AvcDecode-AutoDebug.exe tests/auto-debug/avc-decode-smoke.tbs
```

检查 `status win98-vm <任务ID>`，并确认 `RESULT.TXT` 为 `status=ok`、`DEBUG.LOG` 含 `30 YUV420P frames matched`。该自检只验 AVC 解码 API 和参考帧，不代表 AAC、播放 UI 或帧率验收。

### Win98 视频 DIB / PTS 自检（无声卡依赖）

```powershell
.\tests\check_video_present.ps1
python tools/auto_debug/server.py --root build/auto-debug-vm-acceptance queue win98-vm build/test_video_present.exe tests/auto-debug/video-present-smoke.tbs
```

此独立签名 EXE 将固定本地 H.264 样本解码到 GDI DIB，不打开音频设备。查看 `RESULT.TXT` 的 `status=ok` 和 `DEBUG.LOG` 两行 `Video DIB`：注入迟到的一轮应解码 30 帧、转换 26 帧、在转换前跳过 4 帧；墙钟一轮验证按 PTS 起播。两轮首帧核对 FFmpeg BGRA 参考并做 GDI 两点复制检查。`AVC streaming (B frames)` 另验真实重排样本的 30 帧时间戳、序号和像素哈希，以及 3 帧延迟输出；这一轮不要求定时显示。两类样本都逐包解码，含长度字段跨环尾场景，最大暂存 4 KiB。该结果不等于来宾物理显示刷新、音画同步或浏览器播放器验收。

### Win98 AAC-LC 解码候选自检

用干净的 `faac-3.0.1` 源码检出（commit `abe837f95ef10b4c51eb5b4c7723ab5530d3c4e0`）作为输入。以下命令只构建独立签名测试，不把 FAAD 加入浏览器。测试 EXE 含自制参考样本，仅接受此处的固定 `EXIT` 测试脚本。在检查该库的发行义务前不要转发测试 EXE。

```powershell
.\tests\check_aac_decode.ps1 -FaadSource 'C:\path\to\faac'
python tools/auto_debug/server.py --root build/auto-debug-vm-acceptance queue win98-vm build/test_aac_decode.exe tests/auto-debug/aac-decode-smoke.tbs
```

预期回传 `exit=0`、`status=ok`，日志报告 `109 packets and 111616 stereo frames matched`，并列出内存池高水位、打开失败后的回收以及连续/跨环尾输入检查。该测试不打开音频设备，不验证实际出声或音画同步。

### Win98 PCM 输出与设备时钟自检

```powershell
.\tests\check_wave_audio.ps1
.\tests\check_aac_decode.ps1 -FaadSource 'C:\path\to\faac' -WaveOut
python tools/auto_debug/server.py --root build/auto-debug-vm-acceptance queue win98-vm build/test_wave_audio.exe tests/auto-debug/wave-audio-smoke.tbs
python tools/auto_debug/server.py --root build/auto-debug-vm-acceptance queue win98-vm build/test_aac_wave.exe tests/auto-debug/aac-decode-smoke.tbs
```

第一个探针播放自制固定 PCM，核对播放位置、暂停、重置与 20 次排队退出；第二个让固定 AAC-LC 样本直接解码到四块 waveOut 缓冲，不复制 PCM。`-ClockOnly` 仅在现代 Windows 跳过设备测试，不可当成播放通过。确认 `DEBUG.LOG` 的设备数、播放帧数和 `status=ok`，如果来宾设备数为 0 或默认设备无法打开，先修复虚拟机的声卡识别再跑，不能静默替换为墙钟或无声模式。软件计数只证明设备接口消费；有声有画仍需播放集成、听测或环回验证。AAC 探针继续遵循上节的分发限制。

### 本地双轨媒体会话探针

```powershell
.\tests\check_aac_decode.ps1 -FaadSource 'C:\path\to\faac' -LocalAv
.\tests\check_aac_decode.ps1 -FaadSource 'C:\path\to\faac' -LocalAv -Device
python tools/auto_debug/server.py --root build/auto-debug-vm-acceptance queue win98-vm build/test_media_local.exe tests/auto-debug/media-local-smoke.tbs
```

第一条使用可重复的**模拟** PCM 消费；第二条在开发机使用真实 `waveOut`，复用同一媒体会话。Win98 AutoDebug 批次固定走模拟模式，不依赖来宾设备，也不声称来宾出声。若已恢复来宾声卡，可在不带 `timebridge.ini` 的独立目录用 DOS `SET TB_MEDIA_TEST_DEVICE=1` 后手工运行此签名探针，核对日志是 `Mode=waveOut` 并完成听测。两种模式都执行本地 AVC/AAC 解码、DIB 提交、回收；还未接入浏览器窗口。固定样片和 FAAD 构建分发限制同上。

### 固定诊断与虚拟机恢复

执行端空闲时也可轮询三种固定、无参数诊断动作。每次只允许一条待处理请求，服务端用设备 HMAC 验证，返回文本长度上限为 512 字节：

```powershell
$request = python tools/auto_debug/server.py --root build/auto-debug-vm-acceptance diagnose win98-vm VERSION
python tools/auto_debug/server.py --root build/auto-debug-vm-acceptance diagnostic-status win98-vm $request
python tools/auto_debug/server.py --root build/auto-debug-vm-acceptance diagnose win98-vm DISK
python tools/auto_debug/server.py --root build/auto-debug-vm-acceptance diagnose win98-vm STATUS
```

`VERSION` 返回执行器协议版本和 Windows 版本；`DISK` 返回安装卷剩余空间；`STATUS` 返回本机已完成任务序号。`cancel` 是运行中浏览器的受限关闭动作。主机回归为 `python tests/auto_debug_diagnostic.py build/tbagent.exe`，运行中取消闭环为 `python tests/auto_debug_cancel.py build/TimeBridge-Interactive-PinkGreen-Win98-MMX-Reader-AutoDebug.exe`。

自动恢复仅可用于专门登记的测试 VMX。启用前先保存虚拟机快照，确认当前来宾可丢弃，并在服务端绑定精确 VMX 路径：

```powershell
python tools/auto_debug/server.py --root build/auto-debug-vm-acceptance serve --bind 192.168.64.1 --port 8089 --vm-device win98-vm --vmx "E:\\vmware\\Windows 98 简体中文第二版\\Windows 98 简体中文第二版.vmx" --vmrun "C:\\Program Files (x86)\\VMware\\VMware Workstation\\vmrun.exe" --reset-after 120
```

恢复看门狗只针对登记 VMX、确认该虚拟机仍在运行、任务持续失去执行器心跳后尝试一次硬重置，并按设备持久化冷却时间。该路径已经用模拟 `vmrun` 测试，尚未对真实 Win98 来宾进行卡死注入或重置验收。P3 实机不配置 VMware 恢复参数。

## 在线阅读

在地址栏输入完整的 `http://` 或 `https://` 地址。页面在后台下载，正文区显示下载状态和错误信息。页底下拉列表列出可打开的链接。前进、后退和切换标签会重新取页并恢复先前的阅读行。

客户端支持 IPv4、TLS 1.2 和 HTTP/1.0、1.1 的文本响应。HTTPS 使用内嵌 CA，可以从程序同目录的 `cacert.pem` 追加信任根。构建脚本用 Python 3 和同一套 i686 MinGW 编译仓库内的 TLS 代码，按源码和配置摘要缓存静态库。

当前输入上限为 255 字节 URL、2 MiB 普通文本类响应（页面包仍为 256 KiB）以及五次重定向。正文控件显示转换前约 30 KB 文本，超过时提示截断。HTML 以可读正文和最多 64 个 HTTP(S) 链接呈现。首版使用未压缩内容，字符编码支持 UTF-8、GBK 和 Windows-1252。在线预渲染页面包使用下面的独立格式。

下列主机测试需要 Python 3 和 OpenSSL。它在临时目录运行签名候选，用一次性测试 CA 验证回环 TLS，再用内嵌 CA 访问公网示例页。去掉 `--public` 可只跑本地回归。添加 `--stalled-tls` 可验证服务器收到 ClientHello 后不回复的情况。超时提示会显示 IPv4 端点、阶段耗时和 TLS 收发字节数。

```powershell
python tests/web_navigation.py build/TimeBridge-Interactive-PinkGreen-Win98-MMX.exe --openssl "C:/Program Files/Git/usr/bin/openssl.exe" --public
```

## 在线预渲染页面包与缓存

从项目根目录运行静态服务器。把 `$bind` 换成主机 VMware 网卡的实际 IPv4 地址，然后在 Win98 的地址栏打开 `http://主机地址:8080/specimen.tbp`，滚到页尾点击链接可打开第二张样张。两张成品与共享素材都在 `demo/folio/site/`。

```powershell
python -m http.server 8080 --bind $bind --directory demo/folio/site
```

主机用现有 HTML 的 `data-role` 标注插图和颜色角色，用 `data-native` 标注由客户端字库绘制的正文。烘焙器导出布局、原生词坐标、链接矩形以及按行去重的灰度遮罩。资源先上传到与页面同目录的 `res/`，然后发布 `.tbp` 布局。可给布局设置 `application/x-timebridge-page`，静态服务器也可用 `application/octet-stream` 发布 `.tbp` 和 `.b` 文件。

```powershell
python demo/folio/package.py demo/folio/specimen.html demo/folio/site/specimen.tbp --browser "C:/Program Files (x86)/Microsoft/Edge/Application/msedge.exe" --link about:reading=edges.tbp
python demo/folio/package.py demo/folio/edges.html demo/folio/site/edges.tbp --browser "C:/Program Files (x86)/Microsoft/Edge/Application/msedge.exe"
```

每次导航或刷新会读取当前布局。插图的 SHA-256 摘要同时用于资源命名与内容校验。客户端依次查找最近 8 个内存资源和 `%TEMP%\TimeBridge-Pages-v1` 中的 32 个磁盘槽位，再下载缺失项。磁盘缓存约 2 MiB，写入受限时仍可使用内存缓存。完成整页的边界和素材校验后，客户端才启用该布局及其链接。

`TBP1` 与 `TBP2` 均固定 1024 像素宽，文档高度范围 648 到 32767 像素，每页最多 64 个静态槽位、4096 个原生词和 64 个链接。每个资源最大 65535 字节。TBP2 新增角色 3 的彩色插图：`TBC1`、小端 16 位宽高、每行一个小端 16 位偏移（相对像素区）、逐行 RGBA 字节。透明度与当前画布混合；文字仍使用主题遮罩 `TBM1`。既有灰度包需要原图才能重新打成彩色。请先更新客户端再部署新版转换器，旧客户端不识别 TBP2。

```powershell
python tests/page_packages.py "$env:LOCALAPPDATA/TimeBridge/bin/TimeBridge-Interactive-PinkGreen-Win98-MMX.exe"
```

## 像素汇编构建与测速

```powershell
.\win32\build.ps1 -Theme PinkGreen -Mode Win98
.\win32\build.ps1 -Theme Elegant   -Mode Win98 -Pixels C
.\win32\build.ps1 -Theme Elegant   -Mode Win98 -Pixels X86
.\tests\build_pixel_checks.ps1
```

- `C` 是纯 C 对照构建，使用 `memmove` 和 C SWAR。
- `X86` 在带缓存复制和滚动中使用 `REP MOVSD`。目标地址较高且重叠时，从末尾分块，块内正向复制。重叠偏移低于 64 个像素时逐字逆向复制，返回前清除 DF。
- `MMX` 是默认开发基线，在 `X86` 基础上，对至少 8 像素的可见字形行使用 MMX 混合。应用启动时检查 CPUID，短行和不支持 MMX 的处理器走 C SWAR。每次使用 MMX 的混合调用返回前执行 `EMMS`。

`X86` 与 `MMX` 构建的 EXE 分别带 `-X86` 与 `-MMX` 后缀。C 版沿用不带后缀的文件名。`build_pixel_checks.ps1` 生成两个桌面回归程序和 `build/TimeBridge-PixelBench-Win98.exe`。把测速程序放在 Win98 SE 上可写的目录运行，程序自动退出，在工作目录写 `pixel_bench.csv`。

测速每项重复三个批次。用 `repetitions / elapsed_ms` 得到吞吐，再取三个批次的中位数。滚动项比较 1024×648 视口移动 48 像素时保留行和新露行的搬运。`glyph_*` 用真实正文图集的 94 个非空格 ASCII 字形，每次重复绘制一遍。这些指标覆盖像素内核，整窗滚动和缓存缺失时的响应需在应用中测量。原始桌面记录见 [PROGRESS.md](../PROGRESS.md)。

## 离线预渲染网页

在地址栏输入 `about:folio` 打开内置字体样张。按 End 后点击页尾链接打开阅读页，使用后退可恢复原位置。普通构建直接使用仓库中的 `demo/folio/specimen.inc`。

修改 `demo/folio/specimen.html` 或其图片后，可在安装了 Python Playwright、Pillow 和 Edge 的现代主机上重新烘焙。以下命令在项目根目录执行。

```powershell
python demo/folio/bake.py --browser "C:/Program Files (x86)/Microsoft/Edge/Application/msedge.exe" --reference build/folio-host.png
.\win32\build.ps1 -Mode Smoke -Theme Elegant
.\win32\build.ps1 -Mode Win98 -Theme Elegant
```

主机使用宽 1024 px 的布局视口和 1× 像素密度。样张的槽位用 `data-role` 标明主题色，`data-native` 段落使用应用内置的 ASCII 正文字库。导出器按字库尺寸为词占位，记录换行后的文档坐标。其他槽位保存灰度图像的压缩行。`layout.json` 记录布局及可点击范围。Win32 使用编译好的记录，新页面内容变化后重新烘焙。首版支持统一底色、分离的槽位、灰度插图和内置页链接。

在独立可写目录运行 Smoke EXE 后，可用以下命令比对首屏、页尾和链接边界。将 `$runDir` 指向该 Smoke 进程的工作目录。

```powershell
python demo/folio/verify.py build/folio-host.png $runDir Elegant
```

`tests/build_pixel_checks.ps1` 生成的 Win98 微基准输出 `folio_full` 和 `folio_strip` 两组记录，用于比较相同视口位置的整屏重建与增量绘制。

## 固定页眉版本开发记录

下文保留旧外壳的屏幕规格、历史编译命令与排障过程。几何 UI 的构建使用本页顶部脚本。


纯 C99 的 32 位 Win32 文本渲染演示：1024×768 固定外壳 + 浅冰蓝阅读页，正文由工作线程流式排版（普通构建 `_beginthreadex`，Win98 候选用 `CreateThread`）。支持滚轮、Home、End、Page Up、Page Down 和 Esc；不包含网络、HTML 或通用字体引擎。

## 视觉与排版

外壳在 `WinMain` 里、窗口创建之前就画进可见 DIB，因此第一帧 `BitBlt` 就是完整界面，不会出现“先白屏后长字”的跳动。

| 元素 | 值 | 说明 |
|---|---|---|
| 画布 | 1024×768，`#F0F6FA` | 浅冰蓝底色，正文区与页眉同色系 |
| 页眉 | 高 72px，`#FFFFFF`，底边 1px `#D0DFE7` | 固定不随正文滚动 |
| 标志 | 蓝 `#207A97` + 琥珀 `#E8AA54` 两条 25×3 细轨，接 `TimeBridge` 字标 | 全页唯一的强调色组合 |
| 标签 | 右侧 `READING DEMO`，119×8 烘焙掩码，`#7E97A6` | 字距已烘焙进图集 |
| 正文列 | 宽 672px，x=176（横居中） | 约 34 个字符/行，适合 1024 宽屏阅读 |
| 正文 | Atkinson Hyperlegible 20px，行高 32px | 灰度 Alpha 图集，墨色 `#203749` |
| 页脚 | 正文列下方 3px 细轨 + 右对齐 “62%  3.2s” | 仅加载期间出现，完成后撤掉 |

Atkinson Hyperlegible 是 Braille Institute 为低视力读者设计的字体，字形差异大、易混淆字母（I/l/1、O/0）区分明显，正合“在 1024×768 上读长文”的目标。

## 首屏、缓存与滚动

- UI 线程负责可见的 top-down DIB 和 GDI。第一次 `UpdateWindow` 后才准备字体、源码和文档状态；工作线程不访问 GDI。`WM_PAINT` 从可见 DIB `BitBlt`。
- 流式排版使用扁平行索引和跨 chunk 的排版检查点，不建立 DOM 或整页位图。缓存缺失时，工作线程从首条相交行的检查点重放不可变源码，仅渲染目标带，完成后才发布。
- 8 个 1024×256 像素带共 8 MiB；可见 DIB 为 3 MiB。**2048 像素是缓存容量，不是文档高度上限。** 演示预留 1024 条行记录和 128 个检查点，目标间隔为 8 行。文档仍受 16.16 坐标和固定记录容量约束。
- 命中缓存时，小幅滚动用 `memmove` 保留重叠像素，只补新露区域；大跳转复制整个新视口。缺带期间保留旧视口，并合并待处理位置。滚动只作用于页眉下方的 696 行像素，页眉不重绘。
- 首行基线 48 是**文档坐标**：文档第 0 行落在可视区第 72 行，因此页眉下方自然留出 28px 页边距。
- 像素混合用整数 SWAR；布局用 16.16 定点。项目排版、渲染和缓存不直接调用 `malloc/free`；DIB、线程和 CRT 内部资源仍由平台管理。

## 字体图集

中文 Win98 ANSI 正文路径通过 `demo/bake_emoji_font.py` 构建有限的 Unicode/Emoji 字形别名，避免字符在 CP936 转换时丢失。修改映射要同时覆盖 UTF-8 原字、显式字体别名、选区、链接与后退对拍：`tests/reader_symbols_autodebug.py`。静态 HTML 中单层、仅含 BMP 私用区字符及简单分隔符的 `<label>`/`<a>`，只有在提供 `title` 或 `aria-label` 时才以该标签作可读回退；可见文字和嵌套内容不替换。它不是通用 aria 算法或作者字体下载器。回归入口：`tests/icon_labels_autodebug.py`。

正文图集、字标和页眉标签都在开发机上一次烘焙成 C 数组，目标机不做字体栅格化：

```bat
python demo\bake_reading_font.py
```

- 需要 Python 3 + Pillow。脚本读 `demo/reading_fonts/` 下的 Atkinson Hyperlegible Regular/Bold（SIL Open Font License，见同目录 `OFL.txt`），写出 `demo/reading_font_data.inc`（像素与度量）和 `demo/reading_font_data.h`（尺寸宏）。
- 生成物已提交，`build` 不需要 Python。改字号、字重或标签文案时重跑脚本即可；两处都从同一份生成结果取尺寸，不会出现硬编码不一致。
- `demo/reading_font.c` 提供 `get_glyph_bitmap()` 与 `tb_reading_advance()` 给排版器，并用 `tb_blend_scanline_swar()` 叠字标和标签；空格只前进不绘制。

## 构建 32 位目标

在项目根目录执行（WinLibs i686 GCC / MSVCRT）：

```bat
C:\mingw32\mingw32\bin\gcc.exe -std=c99 -O3 ^
  -Wall -Wextra -march=i686 -mno-sse -mno-sse2 -mno-mmx ^
  -DTB_RENDER_TEXT_COLOR=0xFF203749U ^
  win32/timebridge_win32.c src/document.c src/line_index.c src/layout.c ^
  src/render_layout.c src/glyph_swar.c src/band_cache.c src/progress_bar.c ^
  demo/reading_font.c -o build\TimeBridge-Win98.exe ^
  -mwindows -lgdi32 -luser32
```

`-DTB_RENDER_TEXT_COLOR` 只在构建命令行注入正文墨色，`src/render_layout.h` 的默认值保持中性，库代码不绑定演示配色。

输出是 PE32 i386、GUI 子系统 4.0，导入 GDI32、KERNEL32、MSVCRT、USER32。本项目目标文件反汇编未发现 XMM、MMX 寄存器或 SSE fence 指令（链接后的 `fldl/fstpl` 全部来自 MSVCRT 的 printf/dtoa 内部，不经过我们的排版与混合路径）。静态检查和现代 Windows 自检不等于 Windows 98 SE 实机兼容性验证。

## Win98 SE 启动诊断版

普通构建使用当前 MinGW-w64 CRT 启动代码，**不要把它当成 Win98 已验证版本**。为了缩小旧系统启动差异，仓库另提供绕开 MinGW CRT 入口、并使用 `CreateThread` 的候选构建。诊断版会弹出初始化失败阶段，并在 EXE 同目录追加 `tb_startup.log`：

```bat
C:\mingw32\mingw32\bin\gcc.exe -std=c99 -O3 -Wall -Wextra -Werror ^
  -march=i686 -mno-sse -mno-sse2 -mno-mmx ^
  -DTB_LEGACY_WIN98 -DTB_WIN98_DIAGNOSTIC ^
  -DTB_RENDER_TEXT_COLOR=0xFF203749U -nostartfiles ^
  win32/legacy_entry.c win32/timebridge_win32.c src/document.c ^
  src/line_index.c src/layout.c src/render_layout.c src/glyph_swar.c ^
  src/band_cache.c src/progress_bar.c demo/reading_font.c ^
  -o build\\TimeBridge-Win98-diagnostic.exe -mwindows ^
  -lgdi32 -luser32 -lkernel32 -Wl,-e,_WinMainCRTStartup
```

`tb_startup.log` 按序记录 `entry`、`WinMain`、`GetDC OK`、`DIB OK`、`window OK`、`paint OK`、文档初始化、事件、定时器、线程等阶段；线程启动后还有 `worker entered`、`worker operation OK`。第一轮 Win98 SE 实机日志停在 `worker thread`，错误 `0x00000057`（无效参数）。旧版 [Platform SDK CreateThread 文档](http://library.thedatadungeon.com/msdn-2000-04/dllproc/hh/winbase/prothred_4084.content.htm) 明确要求 Win95/98 的 `lpThreadId` **不得为 NULL**；已将线程调用改成传入 `&thread_id`，需要在同一台机器复测修正后的诊断版。把日志最后一行和错误对话框的 Win32 错误码发回即可定位；若窗口成功保留，按 Esc 退出。若无日志且没有错误对话框，说明失败点可能早于自定义入口（例如 PE 加载/导入解析），请记录系统弹窗原文。此诊断版尚未在 Win98 SE 真机运行验证；不要覆盖或替换普通构建产物。

## 验证

原生与 i686 各通过 14 套测试（`test_render_order` 需给 `render_layout.c` 定义 `-DTB_RENDER_BLEND=probe_blend_glyph_swar`，`test_render_layout`/`test_render_order` 自带字形桩、不要再链接 `demo/font8x8.c`）。文档测试含 240 次随机视口跳转、仅起点检查点时另 40 次随机跳转，以及取消、容量与带外裁剪。

窗口构建加 `-DTB_WIN32_SMOKE_TEST` 会跑一遍 UI 级自检并退出：翻 6 页强制挤掉首屏带缓存、确认带 0 已被驱逐，再用 Home 回到顶部比对首屏像素，最后 End/Home 与滚轮往返都比对像素。结果写进当前目录的 `smoke_result.txt`（0 为通过），因为 GUI 子进程会占住父进程的 stdio 管道，直接等待进程退出会让自动化脚本看起来像卡死。

截图验证用的是窗口自身像素（`PrintWindow` + `PW_RENDERFULLCONTENT`），不依赖窗口是否在前台；从 PowerShell 直接启动 GUI 会因继承 stdio 管道而阻塞，需用 `cmd /c start "" /b` 脱离启动。

重放基准见 [bench_document.c](<../tests/bench_document.c>)。20,000 字节合成文本、534 行、72 个带均与连续渲染逐像素一致；每种间隔计时 1024 次带缓存未命中，不清空 CPU 缓存。

| 检查点间隔 | 有效检查点字节数 | 平均（µs） | P95（µs） |
|---|---:|---:|---:|
| 8 行 | 87,620 | 77.36 | 85.70 |
| 16 行 | 44,484 | 76.32 | 84.30 |
| 32 行 | 22,916 | 78.91 | 89.50 |
| 64 行 | 12,132 | 82.84 | 94.20 |
| 128 行 | 6,740 | 82.16 | 92.70 |
| 256 行 | 4,044 | 87.53 | 108.90 |
| 仅起点 | 1,348 | 102.74 | 144.70 |

计时来自 Ryzen 9 9950X 上运行的 i686 代码，不是 Pentium III 实机成绩。有效检查点字节数不等于静态预留容量。Win98 SE 实机应验证启动、首屏耗时、连续滚轮和 Home/End 响应，以及退出后的资源回收。

## 普通 HTML 打开时预渲染

在现代 Windows 主机运行 Python 3 和 Pillow。测试站和转换服务共用一个端口。从项目根目录启动服务，以下地址对应当前 VMware NAT 网卡。

```powershell
python demo/folio/prerender.py --bind 192.168.64.1 --port 8081 --origin http://192.168.64.1:8081
```

将新版 Win98 MMX 普通程序和 [timebridge.ini](../demo/folio/timebridge.ini) 放在来宾的同一个目录。打开 `http://192.168.64.1:8081/sample/article.html`，在页尾点击「下一页：比较两条边缘」，然后后退。转换服务从源站取普通 HTML、解析标题、段落、图片和链接，在主机用中文字体生成阅读版。客户端显示对应主题的加载骨架，检查布局和素材后绘制正文。已缓存的相同遮罩可跨页复用。

配置项为 `[Prerender]` 下的 `Endpoint`。删除配置可恢复直接阅读。启用时，普通网页的完整地址会交给配置的主机，已有 `.tbp` 链接继续直连。请将服务绑定在自己的 VMware 网卡上。主机默认只访问公网 IPv4 的 HTTP/HTTPS 标准端口，局域网测试源用 `--origin` 指定。现代 Windows 默认使用微软雅黑，可用 `--font` 指定支持中文的字体。

首版面向静态文章，插图以灰度显示。主机重新排版，解析器跳过脚本。页面包沿用 64 个遮罩槽和 256 KiB 压缩像素数据等限制。超限或转换服务不可用时，客户端尝试用原地址进入已有的文本阅读器。可用 `python tests/article_navigation.py <已签名的普通版EXE>` 在现代主机回归。

## 实时文章的局部更新

在项目根目录重启现代主机转换服务，沿用已有的 INI。当前 VMware NAT 环境的命令如下。

```powershell
python demo/folio/prerender.py --bind 192.168.64.1 --port 8081 --origin http://192.168.64.1:8081
```

在 Win98 候选打开 `http://192.168.64.1:8081/sample/score.html`。状态栏显示 `Live page`。模拟比分每六秒在 `1 : 0` 和 `1 : 1` 间切换。可滚到页尾等待，观察队徽、阅读位置和比分。切换到普通文章后，该标签停止轮询比分。

源 HTML 可通过 `<meta http-equiv="refresh" content="2">` 声明周期，支持 2 至 300 秒的同页轮询。转换服务每轮重新取源并生成阅读布局，以 ETag 校验结果。对应版本一致时，来宾收到 304。版本变化时，来宾收到新布局并获取缺少的素材。页面与链接全部校验完成后才切换，重绘视口内受影响的区域。更新失败时保留当前页面，状态栏显示 `Live update delayed` 并延长重试间隔。本节样张使用服务端生成的 HTML。脚本驱动的样张见下节。


## JavaScript/WebSocket 动态页面

现代主机需安装 Pillow、Playwright 及其 Chromium，内置 WebSocket 样张使用 wsproto。首次配置主机时可执行 `python -m pip install Pillow playwright wsproto` 和 `python -m playwright install chromium`。从项目根目录重启转换服务。

```powershell
python demo/folio/prerender.py --bind 192.168.64.1 --port 8081 --origin http://192.168.64.1:8081 --h5-page http://192.168.64.1:8081/sample/h5.html
```

1. 在 Win98 来宾沿用上次验收的签名 MMX 客户端与 INI，打开 `http://192.168.64.1:8081/sample/h5.html`。
2. 在首页看两次比分切换。服务器每 6 秒推送一次，客户端每 2 秒检查一次。滚到页尾，再等一轮，观察比分、队徽和阅读位置。
3. 点击「打开阅读样张」，确认静态文章可读，服务日志中的比分轮询结束。离开后 30 秒没有读者请求，主机会回收该页面会话。

`--h5-page` 可以重复指定可信的公开阅读页，按完整网址匹配。同一网址的读者共享一份临时页面状态，主机最多同时保留两个页面。首版提取可见标题、段落、图片、链接，适用于数据写入 DOM 的阅读场景。脚本和数据请求使用同源 GET，实时连接使用同源 WS/WSS。插图内容变化时应使用版本化图片地址。登录会话、交互表单和 Canvas 图表在此版本的支持范围之外。

可在现代 Windows 运行 `python tests/h5_pages_live.py` 验证上游连接、304、重连及主机会话回收。用 `python tests/live_pages.py <已签名的普通版EXE> --h5` 检查同一客户端窗口的页尾像素、下载故障恢复和停止轮询。目标机到位后，使用同一样张分别记录首次打开、缓存命中重开和比分变化的表现，并保留 Win98 像素基准产生的 `pixel_bench.csv` 作为整屏与增量绘制耗时对照。


实际测量比分绘制耗时时，将已签名的 `TimeBridge-PixelBench-Win98.exe` 复制到目标机的可写目录并运行。该程序自带比分样张资源，可离线执行。程序退出后保留工作目录的 `pixel_bench.csv`。`h5_score_full` 和 `h5_score_patch` 分别测量在固定页尾位置更新比分的整屏和局部内存绘制耗时。每行的单次耗时（微秒）为 `1000 × elapsed_ms / repetitions`，每种方式取三组的中位数。网络、窗口呈现和设备显示耗时需在交互测试中另行观察。


## 独立模式的本机脚本与文字槽

将签名的 Win98 MMX 普通版复制到来宾，在程序同目录的 `timebridge.ini` 的 `[Prerender]` 区段加入 `Mode=Local`。也可在一个新目录只放 EXE，默认直接访问源站。用于开发的 `TIMEBRIDGE_RENDER_URL` 环境变量优先于 INI，验收时清除该变量。

现代主机从项目根目录用普通文件服务器提供原始网页。VMware 地址按实际网卡填写。

```powershell
python -m http.server 8082 --bind 192.168.64.1 --directory demo/folio/sample
```

来宾打开 `http://192.168.64.1:8082/local-js.html`。比分与回放序号由下载的脚本计算。首屏出现后可关闭这个静态服务器，保持页面打开，观察回放序号继续变化。真实客户端窗口回归命令为 `python tests/local_js_window.py <签名普通版EXE>`。

本机脚本支持最多 32 个带 ID 的扁平正文元素、按文档顺序执行的最多 8 段普通无属性 `<script>`（合计最多 16 KiB）、`getElementById`、仅 `#id` 的 `querySelector`、单行 `textContent` 和最多 8 个函数定时器。执行某段脚本时只公开之前出现的文字槽，后续槽会在对应位置公开。各段共享全局变量并各自解析 `use strict`。脚本批次成功后才发布初始化文本；任一段失败时保留原正文，销毁该批次注册的回调。用 `python tests/js_scripts_autodebug.py <签名 AutoDebug EXE> --guest` 回归多段执行、异常回退和预算。`setTimeout`、`setInterval` 共用 ID，可用任一 `clearTimeout`／`clearInterval` 取消；可传最多 8 个回调参数。短于 100 毫秒按 100 毫秒调度，不接受超过 60 秒的延迟或字符串回调。重复定时器不追补错过的周期；离开页面即清理。每个槽位的 UTF-8 文本最多 511 字节。JS 堆分配有效载荷总额限制为 2 MiB。在限制内的页面预留文字增长容量。仅处理可完整显示的 UTF-8 小页面，含不支持的标记结构、显式 CSP 或初始化失败的页面使用普通文本阅读。当前宿主接口可运行计时器回放及下述只读 WebSocket 订阅。外部脚本及 fetch 尚未实现。单次回调、取消、WS 空闲/关闭后调度及换页清理的来宾回归：`python tests/js_timers_autodebug.py <AutoDebug EXE> --guest --bind 192.168.64.1`。


## 本机 WebSocket 比分验收

1. 用新的已签名 `TimeBridge-Interactive-PinkGreen-Win98-MMX.exe` 或灰蓝版，沿用上节 `Mode=Local` 配置。不要启动转换器；同源 HTTP/WS 服务器只负责提供原始 HTML 和比分数据。普通 `python -m http.server` 不支持升级连接。
2. 在宿主机项目根目录运行（Python 需要 `wsproto`；缺少时可用 `python -m pip install wsproto`）：

   ```powershell
   python demo/folio/local_ws_server.py --bind 192.168.64.1 --port 8083
   ```

3. 来宾打开 `http://192.168.64.1:8083/local-ws.html`，应显示「已连接」和 `0 : 0`。在宿主机 `score>` 提示符输入 `37 12` 并回车，接着输入自己任选的另一组数字。页面应免刷新显示对应比分，没有内置回放时钟。停掉源站后不应再产生新比分；重新启动后刷新页面可重连。网卡地址如有变化请替换两处地址。
4. 自动窗口回归（现代 Windows，在核对客户端发布者后运行）：`python tests/local_ws_window.py build/TimeBridge-Interactive-PinkGreen-Win98-MMX.exe "C:/Program Files/Git/usr/bin/openssl.exe"`。覆盖 HTTP/WS、TLS 1.2 HTTPS/WSS、服务端临时决定比分、文本分片中插入 Ping、17 条连续消息顺序、阅读位置、关闭、握手摘要不匹配、跨源拒绝和离页取消。

**接口边界：** 在支持的内联脚本初始化阶段用 `new WebSocket('/scores')` 或同源绝对 `ws://`/`wss://` URL 建立一条只读连接；绑定 `onopen`、`onmessage`（`event.data` 字符串）、`onerror`、`onclose`。不支持跨源、HTTPS 降级、应用层 `send()`、脚本 `close()`、子协议、压缩、二进制数据或自动重连。单条 UTF-8 文本至多 4096 字节，可分片；大消息不按帧长分配堆空间。没有 WebSocket 的页面继续走原有路径。DNS/网络/TLS 在现有串行网络工作线程上；空闲连接等待网络可读，使用传输层已有的取消检查，不在 UI 线程轮询。连续且已到达的完整短文本帧最多四条共用一次 UI 通知，不延迟单条消息，不跳过 JS 回调，仅合并最终的文字槽写入。

## 本机大图阅读验收

1. 把新版 `TimeBridge-Interactive-PinkGreen-Win98-MMX.exe` 或 `TimeBridge-Interactive-Elegant-Win98-MMX.exe` 复制到来宾。旧的 `TBWS98.exe` 不包含图片实现。如配置过转换器，请在 EXE 旁的 `timebridge.ini` 设置 `[Prerender]` 下 `Mode=Local`，并清除测试用的 `TIMEBRIDGE_RENDER_URL` 环境变量。
2. 在宿主机 PowerShell 运行（最后的 IP 换成来宾能访问的宿主机地址）：
   ```powershell
   python -m http.server 8084 --bind 192.168.64.1 --directory "E:\Ai files\TimeBridge-Browser\demo\folio\sample"
   ```
3. Win98 地址栏打开 `http://192.168.64.1:8084/local-images.html`。图应夹在两段中文之间：蓝色上沿；下方是均匀淡红色（没有条纹或网格），最右一列是绿色。打开下面链接菜单里的 `local-large.jpg`：应见蓝底橙块的 320×240 照片。宿主机只提供原始 HTML/PNG/JPEG 字节；没有转换服务。
4. 桌面回归：`tests/check_image.ps1` 构建/签名并运行 C 对照；`python tests/local_image_window.py build/TimeBridge-Interactive-PinkGreen-Win98-MMX.exe` 检查真实阅读控件。生成手动样张用 `python demo/folio/bake_local_images.py`。
5. 图文环绕可用 `python tests/figure_wrap_autodebug.py build/TimeBridge-Interactive-PinkGreen-Win98-MMX-FigureWrap-AutoDebug.exe --guest`。接受单图、显式宽度并能留下可读文字区的左／右浮动；观察相交正文缩窄、图底以后通栏、点击图或正文链接后返回、坏图替代字和窄栏纵排。
6. 较大的 8 位 Huffman 渐进 JPEG 只有在 512 KiB < 系数 ≤ 1 MiB 时才尝试临时文件，窗口仍受原系数内存预算约束；需要固定盘上的可写临时目录，文件关闭即删除。普通 JPEG 和较小渐进 JPEG 不需要写文件。超限、失败或取消不显示半张图。Win98 原站单图复跑：`python tests/guest_public_pages.py build/TimeBridge-Interactive-PinkGreen-Win98-MMX-JpegCoeffSpill-AutoDebug.exe w3c-eiffel-origin`；与同页浮动环绕验收分开。

未命中文章规则时，静态阅读视图仍只尝试自动载入第一个 `img src`，要求同源且不跟随子资源重定向；读取不了图片不阻断文章。其余可解析的图片链接可手动打开。执行本机 JS 的页面不自动插图，以保持文字槽、选区和实时更新的索引不变。图片按比例装入 608×240，不放大小图；尚不执行 CSS 图片尺寸、EXIF 方向、ICC/线性光校色。不支持多扫描/渐进 JPEG、CMYK JPEG 或交错 PNG。单张压缩体最多 2 MiB，源图每边最多 8192、面积最多 16,777,216 像素；HTML 源响应上限为 2 MiB，页面包仍为 256 KiB。此回退路径的缩略图只保留一张在内存，重新导航会取源数据，不是离线磁盘缓存。

图片解码器的来源、构建选项和第三方许可见 [IMAGE-CODECS.md](../third_party/IMAGE-CODECS.md) 和 [IMAGE-NOTICES.txt](../third_party/IMAGE-NOTICES.txt)。

## 本机文章阅读规则与验收

这不是预存网页截图。构建脚本把[阅读样式](../design/reader/common.css)和[正文选择器](../design/reader/sites.json)编译进 EXE。访问新文章时，Win98 直接下载原始 HTML，仅匹配当前站点那一段规则；对未知站只识别 `<article>`。找不到正文根就使用旧的文本阅读路径。已识别的本机 JS 页面沿用动态文字槽。

1. 把新版签名的 Win98 MMX EXE 放到来宾；默认独立阅读即可。若此前配置过转换器，清除 `TIMEBRIDGE_RENDER_URL`，并在 EXE 同目录 `timebridge.ini` 写入：

   ```ini
   [Prerender]
   Mode=Local
   ```

2. 在开发机运行普通静态服务器（从任意目录均可，无需转换器）：

   ```powershell
   python -m http.server 8084 --bind 192.168.64.1 --directory "E:\Ai files\TimeBridge-Browser\demo\folio\sample"
   ```

3. 来宾打开 `http://192.168.64.1:8084/local-article.html`（替换成自己的宿主机地址）。应看到「图文阅读测试」，没有站点导航或页脚。上下滚动，两张不同的插图应各在自己的段落后面；代码的四空格缩进应保留。链接菜单选 `#summary`，后退应回原位置，日志不应新增 GET；再进第二篇并后退，应恢复之前的阅读位置（跨页返回允许重新请求）。
4. 公网对照：在同一模式打开 `https://developer.mozilla.org/zh-CN/docs/Web/API/WebSocket`，检查正文属性 `binaryType`。这验证源站 HTML，不验证页面中运行了 WebSocket。中文维基 `Windows_98` 的 HTML 快照已通过；客户端公网连接超时。阮一峰仅通过模板样张，原站返回 403，不计通过。

**当前边界**：仅 UTF-8 静态文章的阅读排版（段落、标题间距、列表、引用、代码空白、简化表格），非原站全量 CSS，不处理级联或 Flex/Grid。正文预览至 28,000 UTF-8 字节；192 个定位标记，链接菜单最多 64 项，章节优先。最多 4 个同源 JPEG/PNG 图位、4 次自动请求；成功的相同 `src` 可复用像素。每图按比例纳入 608×240 框，图片在后台串行获取后发布正文，不是首屏懒加载。四个固定缩略图缓冲另占约 2.23 MiB；没有将站点图片编译入 EXE。普通阅读源响应上限为 2 MiB。

开发机回归：`./tests/check_article.ps1` 检查生成表及解析器，`python tests/article_profile_window.py <签名版路径>` 检查真实窗口、图片和历史，`python tests/article_origin_window.py TimeBridge-Interactive-PinkGreen-Win98-MMX.exe developer.mozilla.org` 复验 MDN 公网原站。

## 百度首页与本机搜索表单验收

- 更新两套主题中任意一个 Win98/MMX EXE 并重新启动；无需为百度清除转换器或改 INI。输入 `https://baidu.com/` 应直接进入 `https://www.baidu.com/baidu.html`，显示 `Online reading`。只有受支持的百度 HTTPS 首页、简版和该站 `/s` 搜索走本机优先，其他网站仍尊重预渲染配置。若旧进程显示 `Online page package`，关闭后从新文件启动并在地址栏重新提交根地址。
- 状态栏应为 `Online reading`；检查红蓝 Logo、同行导航和可编辑的搜索框。输入短关键词（例如 `中文`），按回车或点击「百度一下」，核对地址栏的 `/s?...&wd=...`。搜索提交与搜索结果内容能否阅读是两项独立验收；本实现不模拟百度的结果页脚本、登录或验证码。
- 局域网可重复的替代样张：用 `python -m http.server 8084 --bind 192.168.64.1 --directory "E:\Ai files\TimeBridge-Browser\demo\folio\sample"`，来宾打开 `http://192.168.64.1:8084/index.html`。应看到三个横排链接和透明底双色标志，搜索 `中文 +&` 后 `wd=%E4%B8%AD%E6%96%87+%2B%26`。这是本地表单回显验收，不是百度搜索服务。
- 实现边界：从 UTF-8 首页源 HTML 提取最多 8 个链接、一个同源 GET 单输入表单及最多 16 个字段；保留隐藏字段、UTF-8 表单编码和浏览历史。不执行站点 CSS/脚本来重建首页；POST、策略受限页面和不匹配模板不会使用该面板。仅同源、无重定向 JPEG/PNG 可自动载入；不修改原站底色。普通文章和候选入口的源响应均可临时借用现有图片缓冲至 2 MiB。超过 255 字节的最终 URL 不会截断后发送。
- 主机验证：`./tests/check_article.ps1`；`python tests/search_home_window.py TimeBridge-Interactive-PinkGreen-Win98-MMX.exe TimeBridge-Interactive-Elegant-Win98-MMX.exe`；原站可选用 `--origin TimeBridge-Interactive-PinkGreen-Win98-MMX.exe https://baidu.com/`。窗口测试由 `win32/run.ps1` 验签启动。
## 未知站点普通正文 · 第一批冻结范围

独立模式、UTF-8 静态 HTML（或声明旧代码页但源字节全部是 ASCII；含非 ASCII 字节的旧编码不在本批范围），显式 `body` 不要求 `article`、预编译文章或域名表。支持此批普通文档流：段落、导航和页眉页脚块内的文本/链接连续排列；标题与术语强调，`dd` 首行缩进，`pre` 保留换行和空格，`code` 主题底色，无序/从 1 开始的有序列表；同列表内可省略 `li`、`dt`、`dd` 闭合。链接可直接点开，也可拖选；`#id` 跳至已登记的标题，后退保留行位置。指定站点的阅读模式仍可只提取文章区域。底层 EDIT 决定折行和选区；保留统一 20 px 字形度量，不模拟浏览器默认字号阶梯或完整的悬挂缩进。

不验收作者 CSS、CSS 盒模型、任意损坏标签纠错、全套 HTML 实体、完整列表计数器或片段目标。普通正文上限 28,000 UTF-8 字节，最多 192 个定位标记、64 个可操作目标、512 个合并样式片段（8 字节/条）；之后的文字仍可读，不承诺超限样式或点击。普通 HTML 源响应上限为 2 MiB。

- 来宾设置 `Mode=Local`，取消 `TIMEBRIDGE_RENDER_URL`，运行上一节的样张静态服务器。打开 `http://192.168.64.1:8084/semantic-flow.html`：导航同行、`onclose` 有主题浅底、术语比解释粗、代码缩进，页脚可见；拖选链接不打开，单击「下一页」后可退回。若看到 `Online page package`，测到的不是这条路径。
- 这份样张是回归，不是盲测。Win98 SE 盲测请在构建冻结后选另外一份在范围内的真实页面；记录 URL、EXE、页面和参考截图、哪些行/点击不一致。未知域名本身不能代替对排版的检查。

## 闭合导航与页内跳转

在独立静态阅读中，`nav` 内的关闭按钮与紧邻、同父、ID 匹配的面板可折叠为静态阅读视图；有效的作者 `display` 声明优先。本批不执行该按钮的脚本或模拟展开。前向 `#fragment` 除标题外可定位普通可见块；不是完整片段解析，当前只为前 16 个非空页内引用补块目标。

来宾沿用 8084 样张服务，打开 `navigation-panels.html`：开放面板及作者设为可见的面板保留，关闭面板和图片不显示。点 `Skip to repository` 应在同页滚到仓库标题，再点 `Open repository README` 并后退，恢复刚才的位置。桌面测试入口：`tests/navigation_panels_window.py`。

## 本机行内链接盒

普通段落和可拟合的简单表格支持短链接的横向 `px` / `em` 内边距，左右各最多 64 px。视觉留白不改变正文字符；窄栏将短链接作为一个盒换行，单个链接过宽时按普通文字折行。超预算页面保留可读回退。此批不实现百分比链接内边距、纵向盒模型或通用行内元素布局。

验收：用静态服务器打开 `inline-link-boxes.html`。相邻链接不重叠，窄栏的两个链接各占一行，表格中 `Stable one` 与 `Stable two` 左缘对齐。可从左至右拖选，不应触发导航；可单击链接留白，在带目标路由的 `tests/inline_link_boxes_window.py` 用例中分别到对应文章。

## 本机作者 CSS：复合属性与兄弟选择器

- 当前静态正文路径最多四个复合段，每段最多三个属性条件。每页限 512 条规则、1,536 个共享步骤和 1,024 个前缀位。超限整组回退，不会截短再匹配。四段组合、耗尽回滚及导航清理见 `tests/check_article.ps1`，Win98 点击和后退回归见 `tests/float_menu_autodebug.py` 的 `selector`。支持 `[attr]`、`=`、`~=`、`|=`、`^=`、`$=`、`*=` 及 `i` / `s`。带 HTML 实体或 CR 的属性值保守不参与值比较；过长输入不会截断后再匹配。
- `+` 只看同父级上一个元素，`~` 可看同一父级的更早元素，均可与后代、直接子元素混用。无效选择器所在逗号组整体跳过。保留现有同源外链与 CSP 策略。
- 来宾：`Mode=Local`，沿用 8084 静态服务器，打开 `selector-flow.html`。`Adjacent readme` 蓝色缩进 48 px；`Later docs entry` 棕色缩进 72 px；另三条记录保持左对齐。单击第一条蓝字进入下一篇，返回后位置不变。开发机窗口测试：`python tests/selector_flow_window.py TimeBridge-Interactive-Elegant-Win98-MMX.exe TimeBridge-Interactive-PinkGreen-Win98-MMX.exe`。

以下历史批次的限制用于记录各轮交付，并非当前全部能力。

## 本机作者 CSS：第一批

范围冻结：`Mode=Local`；沿用普通静态语义正文的编码/内容上限，显式 `body`。已知站点阅读模板、首页专用面板、本机脚本阅读页与主机页面包各走原路径。本批不是通用 CSS 引擎。

- 来源：`body` 之前，显式 `head` 的直属 `<style>`（无类型或 `text/css`，无 media 或单个 `screen`/`all`）及正文元素 `style`。单次流式建立规则，不执行 CSS、不下载外部资源。CSS 作用从 `body` 开始；不从 `html` 元素继承。内嵌表的总预算 16 KiB；整块超剩余预算则忽略该块；每个行内属性最多 512 字节。
- 选择器：`*`、标签、`.class`、`#id`、`tag.class`、`tag#id` 及逗号分组；ASCII 简单标识符最多 31 字节，class/id 区分大小写。一个分组中含不支持的选择器时忽略整组，不将复杂选择器误解成简单标签。最多 96 个选择器条目。未实现组合器、伪类、转义或 `@media` 查询。
- 按**每条属性**依次比较 `!important`、行内/选择器优先级、源码顺序；未声明的文字色、字重、空白处理从父级继承。`color` 支持 `#RGB`/`#RRGGBB`；`font-weight` 支持 `normal/400`、`bold/700`；`white-space` 支持 `normal/pre-wrap`（保留空格和换行，仍按 EDIT 宽度折行；不承诺制表位与浏览器相同）。`display` 支持普通阅读元素 `none/block/inline` 的隐藏和换行；不把脚本/控件变成可见正文。原阅读器仍控制段间距、缩进和字形尺寸。
- 最多 64 种作者墨色；超限用已有继承/默认墨色，不丢正文。保留原 512 个有界样式片段与主题选区。这一批没有背景色、外部样式表、边距、宽度、Flex、Grid 或脚本动态 CSS。
- 来宾：沿用上一节静态服务器，打开 `http://192.168.64.1:8084/author-css.html`。同一段应依次看见绿色父子文字、蓝色、暗红色；暗红不被行内普通声明盖掉。下一段第二句另起一行，不出现「不应该读到这句」；`A   B` 的间距和第二行缩进保留。单击蓝色「下一页」打开另一篇文章。该页用于回归，不算盲测。
- 主机：`./tests/check_article.ps1`；`python tests/author_css_window.py TimeBridge-Interactive-PinkGreen-Win98-MMX.exe TimeBridge-Interactive-Elegant-Win98-MMX.exe`。窗口测试直接在预期文字区核对 RGB，而非只比对解析输出。

## 本机作者 CSS：第二批

横向盒模型后续扩展：支持 `box-sizing: content-box | border-box`。在普通文字块的 `border-box` 模式下，宽度和最大宽度包含左右内边距；目前不绘制 CSS 边框，也不计入作者指定的边框宽度。

选择器后续扩展：每段可带最多两个 `.class`，或一个 `#id` 加一个 `.class`（任一顺序），均允许标签前缀；类名按完整 token 区分大小写。超过此范围的选择器仍使逗号分组整体失效。

沿用第一批独立静态正文、四种属性和样式数量限制；增加下列范围：

- 在 `body` 前收集 `<link rel="stylesheet" href="…">`，与 `<style>` 按文档顺序级联。`type` 接受空值或 `text/css`。`media` 由下文的媒体查询解析器判断。禁用、备用、带 `integrity` 或 `crossorigin=use-credentials` 的链接跳过。发现 `base`、有效策略类 `http-equiv` 或未解析实体的 pragma 值时，保守跳过外链。字面未知的版本标记不影响样式收集。响应 MIME 必须为 `text/css`；不跟随重定向。同源样式文件可以导入，见下文。
- 每次导航最多收集 32 个适用样式来源。外链 URL 去掉片段和字面量 `.`、`..` 路径段并保留查询串。重复引用参加层叠，同一导航只发一次请求。
- 支持最多三段的后代和直接子元素选择器，可混用，如 `.guide > section a`、`.guide section>a`。空格允许跳过中间元素，`>` 只匹配一层。每段沿用第一批简单选择器；以 `body` 为祖先匹配起点。兄弟组合器、伪类仍不支持。每个开元素保留 24 字节前缀位集；样式表另用 24 字节标记可向后代传播的位，闭合即恢复父级状态。
- Win98 SE：`Mode=Local`，上一节的静态服务器保持运行，打开 `http://192.168.64.1:8084/external-css.html`。同一次打开，只需一条 `GET /external-scope.css`；区域内链接蓝色、区域外棕色，「重复外链胜出」绿色、「末尾内嵌胜出」暗红。后两项分别检查缓存命中不丢源码顺序和末尾内嵌表确实生效。样张不是陌生站点验收。
- 主机：`./tests/check_article.ps1`，`python tests/external_css_window.py TimeBridge-Interactive-PinkGreen-Win98-MMX.exe TimeBridge-Interactive-Elegant-Win98-MMX.exe`。

### 作者 CSS 级联层

支持平级 `@layer` 名称或匿名块、`@layer base, component;` 顺序声明、跨内嵌/外链样式表重开，以及与现有宽度媒体查询组合。每导航最多 32 层。常规声明、`!important`、无层声明、行内样式和自定义属性均参与对应优先级。嵌套层、点分名、导入层和 `revert-layer` 尚未实现。测试见 `tests/check_article.ps1` 和 `tests/external_css_window.py`。

### 正文中声明的作者样式

首屏前，通用 HTML 复用文档存在性扫描，记录正文 `<style>` 的原文跨度，和前后的外链、页首样式一起按源码顺序层叠。正文内联表与页首表共用 32 项输入、原有规则和字节预算；不新增样式缓冲，也不在绘制时重新匹配。受 `type`、`media`、模板和策略回退约束。`tests/body_style_autodebug.py` 用同样张验证开发机及 Win98 SE 的首屏双栏、图片、请求和后退。

### 当前外链 CSS 容量

同源与跨源样式在同一导航中共用一个连接槽，复用时比较协议、主机和端口。只保留定长或分块且完整读完的 HTTP/1.1 `200`，或者已通过缓存验证的 `304`；读到截断、收到关闭信号、发现残留输入、验证失败或导航结束时关闭。主文档、图片与下一次导航不共享此槽；匿名跨源逐响应核验 CORS。同源冷读与 `304` 分支的连接计数由 `tests/same_origin_css_autodebug.py` 验证，诊断版在 EXE 旁的 `tb_startup.log` 中记录 CSS 序号及耗时。

每次导航最多登记 24 项样式资源，跨源 URL 的两种请求模式分别登记，失败请求同样计入。URL 使用共享 32 KiB 去重区。自首次请求起，CSS 网络读写共享约 8 秒预算。等待超出预算后继续使用已接收的样式排版，系统同步 DNS 仍受自身耗时约束。单响应最多 768 KiB，成功接收的原始外链 CSS 每页最多 2 MiB。工作线程直接向固定缓冲区接收原始响应，就地去除 BOM 和注释。重复引用复用清理后的字节并保留源顺序。编译前用 8 KiB 文档存在性位图跳过确定不匹配的选择器，实际编译规则仍限 512 条；字节预算、URL 槽和超时共同限制输入工作量。

作者媒体条件在 `<link media>`、`<style media>` 与 `@media` 共用解析。两套浅色主题都报告 `prefers-color-scheme: light`，固定桌面鼠标配置报告 `hover: hover`、`pointer: fine`（含相应的 `any-*`）。不匹配的外链不发请求；不根据站点的 `data-*` 猜测媒体条件，不模拟触屏或自动切换深色主题。用签名 AutoDebug 运行 `python tests/desktop_media_autodebug.py <EXE> --guest`，或省略 `--guest` 在本机验证。

AutoDebug 的实际 CSS 取回事件附 `wait=单表耗时/累计等待/本次预算 ms`，没有另加事件；`NET receive` 的 `response_started` 只代表收到过响应，不是字节数。`tests/receive_ready_guest.py` 对比同配置 `-AutoDebug` 与 `-AutoDebug -ReadSelectFirst`。`tests/guest_public_pages.py --css-wait-seconds 20` 是慢链路的诊断对照，不会修改普通版默认预算或把放宽预算的结果算作默认验收。

### 同源外链样式导入

跟进同源外链文件开头的 `@import "a.css"` 或 `@import url(a.css)`，可附已支持的媒体条件。在原来的顺序编译导入表，再接着编译父表；重复引用只请求一次，仍各自在原位置层叠。相对路径按照父表的 URL 解算，父、子都必须与文档同源且符合原 CSP。仍不接受重定向，不导入跨源响应中的引用。样式表内的晚置导入、块内导入、内嵌 `<style>` 导入、CSS URL 转义、`layer` 和 `supports()` 导入修饰符均未支持。

每页最多 32 次导入展开尝试、4 层导入，字面 URL 最长 1024 B；不增加请求、传输、编译字节或共享等候预算。循环按当前导入链截断。控制折叠块时用原导航快照重放，回退无需重新取样式。用 `python tests/css_import_autodebug.py <签名 AutoDebug EXE> --guest` 测实际请求、布局、回退和导入超时。

### 跨源 HTTPS 样式表

跨源样式要求文档与资源均使用 HTTPS。普通 `<link>` 不发送 `Origin`，样式仅供本机排版。显式 `crossorigin="anonymous"` 或空 `crossorigin` 会发送 `Origin`，只接受唯一且与请求来源匹配的 `Access-Control-Allow-Origin`，也接受 `*`。同一 URL 的两种模式分别取回和去重。跨源请求不带 Cookie、Authorization、Referer 或缓存验证头，不跟随重定向。跨源字节仅在本次导航复用。CSP 支持 `'self'` 以及精确主机和端口，按 `style-src-elem`、`style-src`、`default-src` 选取有效指令，并对所有策略取交集。外链筛选支持的策略文本合计最多 8 KiB。带通配符、路径来源和仅指定协议的策略值超出当前解析范围。

没有样式指令、且只含 `frame-ancestors`、`script-src`、已满足的 `upgrade-insecure-requests` 时，不再误拦同源样式表；不会因此授权跨源。明文目标不满足升级要求时拒绝，不替换协议。未知策略仅有保守回退；已有 `sandbox` 和有效样式指令继续约束资源。陌生的 W3C Media Queries 页面用 `tests/guest_public_pages.py <AutoDebug EXE> w3c-mediaqueries-origin` 验证同源根样式和 `base.css` 导入取回、略过暗色外链及 Back；不等于完整样式渲染。

现代 Windows 验证命令为 `python tests/cross_origin_css_window.py <OpenSSL 路径> TimeBridge-Interactive-PinkGreen-Win98-MMX.exe TimeBridge-Interactive-Elegant-Win98-MMX.exe`。

### 文档相关规则过滤

有作者样式的静态 HTML 在本机先做一次无 DOM 标签扫描，记录标签、ID 和类名。缺少必要键的选择器不占用 512 条已编译规则名额，也不解析其声明。合法逗号组保留仍可能匹配的分支，含不支持分支的整组仍跳过，避免更改现有降级语义。过滤器保留隐式 `html`/`body`，扫描不完整时关闭过滤并使用原匹配器。

## 本机 CSS Grid 双轨与自动重复布局

`display:grid` 配合两条 `grid-template-columns` 支持整数像素、百分比、1–16 的整数 `fr` 和 `minmax(0, Nfr)`。两项按原文顺序进入一行，计算后的盒宽用于栏内文字、图片和链接。在有界阅读布局中，`fr` 按剩余空间计算。`repeat(2, 单轨值)` 为两列应用同一个轨道定义。自动重复的受支持子集为 `repeat(auto-fill|auto-fit, minmax(Npx, 1fr))`：按容器宽度和 gap 解出 1–3 轨，`auto-fill` 保留空轨，`auto-fit` 合并未被项目占用的轨与间隔。自动轨和普通双轨共用行布局，按最高项放下一行。`grid-gap` 与 `gap`（及其行/列长属性）同效。内容最小宽度计算、通用 `minmax()`、超过上限的轨道、跨格和显式放置等保留可读纵向回退。

来宾沿用静态样张服务，打开 `grid-reader.html` 检查文件区与侧栏同行、窄组合纵排，随后点击 `Read project notes` 并后退。桌面回归入口为 `tests/grid_reader_window.py`；桌面和 Win98 共同的自动轨回归为 `tests/grid_auto_repeat_autodebug.py`。

自然高的单列 Grid 使用 `max-content Npx 1fr` 并且第二个直接子项为 `img` 时，受支持的顺序可以给 `height:100%` 图片一个明确的像素高度。`object-fit:cover` 保持位图比例并从中心裁掉多余部分；解码阶段复用既有工作区。完整纵向 Grid 排版、其它图片定位/适应模式以及 SVG cover 不在此范围内。专项 `tests/grid_image_track_autodebug.py`。

## 本机 CSS 多栏列表

本机读取 `columns` / `column-width` / `column-count`。2–3 个适配的栏按实际容器宽度计算，`column-gap: normal` 用局部字号。支持能按单行排下的平坦 `ol`/`ul` 和单列表块包装；选区、链接坐标和后退共用既有行流。复杂碎片化、嵌套多栏、任意块流、带跨栏项或超预算内容保留原文单栏，不是完整 CSS Multi-column。

```powershell
python tests/multicol_reference_window.py TimeBridge-Interactive-PinkGreen-Win98-MMX-MulticolLists.exe --edge
python tests/multicol_lists_autodebug.py build/TimeBridge-Interactive-PinkGreen-Win98-MMX-MulticolLists-AutoDebug.exe --guest
python tests/multicol_lists_autodebug.py build/TimeBridge-Interactive-PinkGreen-Win98-MMX-MulticolLists-AutoDebug.exe --guest --advanced
python tests/guest_public_pages.py build/TimeBridge-Interactive-PinkGreen-Win98-MMX-MulticolLists-AutoDebug.exe sqlite-core-functions-multicol-origin
```

长目录可用 `tests/multicol_lists_autodebug.py <MulticolLong-AutoDebug EXE> --guest --long-list` 对拍 306 项和混合字符。每页最多 8 个候选，每个候选检查 12 KiB 正文，只存少数切点；复用既有的转换缓冲，输入每段不超过 4 KiB。SQLite C API 原站的样张入口为 `tests/guest_public_pages.py <MulticolLong-AutoDebug EXE> sqlite-c-api-multicol-origin`，遇源站错误仍记为未完成端到端验证。

## 本机 CSS 媒体查询

`@media` 和显式 `head` 下样式资源的 `media` 属性支持 `screen`、`all`、可选 `only`、逗号分组和 `and`。宽度条件支持 `width`、`min-width` 和 `max-width`，数值为 0–4096 整数 px。视口取浏览器固定的 1024 CSS px，与文章的栏宽独立。

用本机阅读模式打开现有 `external-css.html`。检查页面的区域内链接是蓝色、区域外链接是棕色，且正文没有「1024 px 下不应显示此句」。同一次导航应只有一条 `GET /external-scope.css`，且请求日志中没有 `/wrong-viewport.css`。

## 本机作者 CSS 自定义属性

支持 `--name` 和 `var(--name, fallback)`，参与现有选择器、源码顺序、行内样式和 `!important` 层叠。变量名区分大小写。当前可将整个变量值用于宽高、最小及最大宽度、Flex 基准、行列间距、单边内外边距、字号、行高及部分颜色。`gap` 也支持分别传入行、列两个值。常用尺寸字段还支持 `calc()` 加减、`min()`、`max()`、`clamp()` 和函数内 `var()`。函数内接受 `px`、`vw` 与百分比。百分比在布局时使用直接容器内容宽度作为基准。

普通静态本机排版先为可用的 `var()` 及其依赖登记变量，不让未引用的主题变量占满 256 名的运行槽。暂存最多 8192 条声明、256 KiB 名值；跨样式来源的原始顺序、层优先级、行内定义和 `!important` 不变。浏览器不会在滚动时重新扫描 CSS。主题变量压力回归见 `tests/external_css_window.py`。

`flex-column.html` 使用根元素的侧栏宽度和间距、内层覆盖及行内变量，可以用前面的 Flex 回归步骤测试。

## 本机文字块字号与行高

普通静态 HTML 的块支持 `font-size` 的 `px`、`em`、`rem` 和百分比。`em` 和百分比依父级字号计算，`rem` 依根元素字号计算。根元素的相对字号以 16 px 为基准。字号继承保留 16.16 精度，显示时舍入并限制在 8–36 px。无作者字号的正文沿用 20 px。`font-weight` 的整数 1–599 映射为常规字重，600–1000 映射为粗体。`line-height` 支持 `normal`、1–64 整数 px 和最高 8 倍的无单位倍率，倍率保留到小数点后两位。实际行高至少容纳当前字形。内联文字沿用所在块的字号，包含已加载正文图片或原生制表位的页面使用原来的阅读布局。

在本机阅读模式打开 `typography.html`。查看两组 `READING` 的字形大小、标题与链接的行距，以及两段相同文字在 250 px 栏中的折行差异。用鼠标从标题拖选到链接，松开后应停在本页。单击 `Large link` 应打开下一页，后退后字号和行距应恢复。

## 本机盒模型：第一批

- `Mode=Local` 的普通静态正文，沿用前两批作者 CSS 来源、选择器与层叠规则。初始包含块是阅读区的**文字格式矩形**，嵌套块按父栏内容宽度计算，不以整个 1024 px 桌面计算百分比。支持横排、从左向右、content-box：`width`（含 auto）、`max-width`（含 none）、左右 margin/padding 支持整数 0–4096 px 或整数 0–100%，margin 另可用 auto。不带单位仅允许零。支持 margin/padding 1–4 值简写中的左右分量；不支持负数、em、calc 或垂直盒模型。窄栏按剩余可用空间封顶；计算结果小于 32 px 就沿用父栏，避免不可读的原生编辑框。
- 处理 `body` 与共同包住全篇可见内容的块级祖先，最多八个有几何声明的容器；可嵌套，空或隐藏同胞不影响共同栏宽。遇到同一页多种兄弟块宽度时仅应用共有的外层几何，**不声称支持每段独立宽度**。不改变原阅读器的段间距，不支持 border、height、垂直 margin 折叠、`box-sizing:border-box`、Flex 或 Grid。
- 优化：列宽只在发布前解算，缩图复用现有解码器按目标内容宽度生成，滚动时按实际文字栏宽写入已有行缓冲。没有按段创建窗口，也没有改动正文中的字符偏移。
- 来宾验收：沿用 8084 静态服务器，输入 `http://192.168.64.1:8084/column-box.html`。正文窄栏宽 280 px，偏右的非对称内边距是样张刻意设置的；标题和每一行正文左边缘对齐，蓝色长链接自然换行。拖选跨行不导航，左右留白不应打开链接；点蓝色链接的第二行应到另一篇，后者不应继承窄栏宽度。已知样张需和陌生页实测分开记录。
- 主机复现：`./tests/check_article.ps1`；`python tests/column_box_window.py TimeBridge-Interactive-PinkGreen-Win98-MMX.exe TimeBridge-Interactive-Elegant-Win98-MMX.exe`。

## 窄栏中文软断行

1. 在中文 Win98 SE 来宾更换新版签名 MMX EXE，保留 `Mode=Local` 和原静态服务器，再打开 `http://192.168.64.1:8084/column-box.html`。不要修改样张文本、窗口或字体来避让句号。
2. 第一段原先以 `。` 起头的续行，现在应带上前面的字；最后一段不应剩一个 `。` 独占一行。蓝色链接仍须能跨行拖选，点左侧留白不打开，点第二行蓝字打开下一篇并恢复正常栏宽。
3. 主机自动验证命令同上一节。Windows NT 桌面真实窗口和 CP936 算法单元测试，不替代 Win98 ANSI 控件复测。

该规则只用于本机静态文章的常见中文标点；保留作者显式换行，不承诺在一组字符比整栏还宽时也能避让。ANSI 断点支持限 CP936，不是通用 Unicode 断行或 CSS `line-break` 属性支持。

## 本机盒模型：第二批

`Mode=Local`，复用原 8084 静态服务器，地址栏输入 `http://192.168.64.1:8084/block-widths.html`。无需转换器或站点规则。页首与页脚要对齐；两段标「正文」的文字应在同一条更靠内的左边缘；蓝色引文最窄，续行也从引文左边缘开始。从正文拖入引文应形成连续选区，松开不导航。点击蓝字左侧空白仍留在原页，单击第二行蓝字打开下一篇。

- 适用范围：共同单栏所支持的横向 CSS 单位和属性，新增正常文档流中上下相邻或嵌套的**文字块**。没有新增纵向盒模型、并排多列、Flex 或 Grid。只影响本机静态文字，不影响动态页面、JS 或页面包。
- 上限：8 层有效几何深度，96 条几何定义、192 次源范围切换，最多 4096 个显示行、每行至多 255 个原生单位。含已解码的内联图片、保留的制表符或无法建立完整行表时沿用共同栏宽。没有为框宽插入硬换行。图片逐块定宽是下一批候选。
- 主机复测：`./tests/check_article.ps1`，`python tests/block_widths_window.py TimeBridge-Interactive-PinkGreen-Win98-MMX.exe TimeBridge-Interactive-Elegant-Win98-MMX.exe`。测试另用长页和超过行表容量的文档检查滚动与完整回退。样张通过不能代替陌生 URL 验收。

## Markdown、文档表格与大响应

普通地址栏导航可读取最多 2 MiB 的未压缩 HTML、纯文本、Markdown 源响应；不是无限下载。大于 256 KiB 的文章走静态阅读，旧 JS 路径及页面包、图片、CSS 各自的上限没有放宽。静态正文预览仍为 28,000 UTF-8 字节。大文件可能包含大量不可见标签，源响应大小不等于可见文字量。

`text/markdown`、`text/x-markdown`，或以 `text/plain` 提供的 `.md` 路径（忽略查询串）支持 ATX 标题、粗体、反引号行内代码、三反引号代码块和简单管线表。UTF-8 直接解析；HTTP 已识别为 CP936 或 CP1252 的非 ASCII 文档先在本机转换为 UTF-8。不是完整 CommonMark/GFM；不执行文档中嵌入的 HTML/脚本。HTML 和 Markdown 表格共用本机像素列宽，常规最多 12 列、全篇 256 条逐行记录。简单 HTML 单元格支持 `colspan` 与 `rowspan` 混排；`rowspan="0"` 到当前行组结束，文档最多记录 64 处跨行。固定单行内容共用列宽和合并边框，跨行内容靠上绘制。无跨度的规则 HTML 长表可用共享列宽支持最多 512 行、2–4 列，且不绘制逐行网格。过宽、多行单元格、跨度冲突、嵌套或超预算时以 `|` 分隔文字。并非完整 CSS 表格布局。

来宾复测：使用 `Mode=Local`，接原 8084 样张服务，打开 `http://192.168.64.1:8084/reader-table.md`，确认价格列三行对齐、代码块内的 `a | b` 仍是原文。再打开 DeepSeek 中文搜索指南检查计费表，打开 OpenCode Go 确认不再报旧限制。自动窗口测试：`python tests/reader_table_window.py TimeBridge-Interactive-PinkGreen-Win98-MMX.exe TimeBridge-Interactive-Elegant-Win98-MMX.exe`。

跨列另测 `http://192.168.64.1:8084/table-spans.html`：`File inventory` 所在表头行不出现内部竖线，`Release notes and changelog` 横跨两列，`Owner`、`Editor` 和 `Maintainer` 同列。点击该链接再后退，表格仍比正文缩进 46 px；窄表和跨行样张以 `|` 显示。桌面回归入口为 `tests/table_spans_window.py`。

空首格与行数预算回归：`python tests/table_row_boundaries_autodebug.py build/TimeBridge-Interactive-PinkGreen-Win98-MMX-TableRowBoundary-AutoDebug.exe --guest`。短表应共享说明列坐标；超过 256 行的普通表格仍可读，不能让排版器放弃整页或丢失其后的标题。省略 `--guest` 在开发机运行，加 `--baseline` 验证旧构建出现的降级。

### 本机 Flexbox 样张

`flex-percent.html` 把两组双栏放在同一个 401 px 居中容器内：左右顺序不同，目录均占 30%（120 px），栏缝 17 px。沿用下述样张服务器。

右侧定宽样张为 `flex-right.html`：左侧正文占剩余宽度，右侧“随刊目录”宽 148 px，两栏间隔 28 px。与 `flex-reader.html` 使用同一个服务器和回归脚本。Win98 待勾选清单在根目录 `PROGRESS.md` 首节。

开发机运行 `python -m http.server 8083 --directory "E:\Ai files\TimeBridge-Browser\demo\folio\sample"`，Win98 在本机阅读模式打开 `http://开发机IP:8083/flex-reader.html`。左侧目录宽 160 px，间距 24 px，右侧正文占剩余空间。试跨栏拖选、点栏缝、点右栏蓝字的第二行，以及后退。双栏后面的“本期完”应回到左边缘。

`flex-column.html` 覆盖自然高度的 `flex-direction: column` 和像素 `row-gap`。打开后检查 `Repository source` 与 `Current milestone` 同行，主栏的 `Open release notes` 和 `Change history` 按各自的嵌套间距纵排。点击间距区域应停在本页，点击链接并后退后应恢复原位置。固定高度的纵向伸缩、逆序和复杂对齐使用阅读回退。

`flex-auto-wrapper.html` 覆盖自动宽度。打开后查看 `Recent commits` 与 `Release details` 是否同行，`Narrow sidebar` 是否在窄容器中换行。单击 `Release details` 并后退，检查链接回到原来的栏位。额外可见子项、百分比子项和匿名文字的组合使用纵向回退。桌面回归入口为 `tests/flex_nested_lanes_window.py`。

用同一服务打开 `flex-nested-lanes.html` 可测栏内块、简单表格和图片：`Project index` 与 `Project files` 同行，下一行各自缩进；左侧 `Value` 和 `Local` 同列，右侧插图不撑宽双栏。`After both columns` 位于两栏之后，`Narrow left` 与 `Initially vertical` 纵排。固定项可在任一侧，另一项填剩余空间。

同页的 `Library files` 和 `Release notes` 使用像素与百分比 `flex-basis`。在 501 px 容器中，右栏距左栏 238 px。`Browse` 与 `Get started` 用零基准按 1 比 2 分配，右栏距左栏 178 px。`Package index` 和 `Build status` 在 200 px 容器内仍能同行，右栏起点距左栏 77 px。`flex-grow` 支持 0–16 的整数，基准支持 `auto`、整数 `px` 与百分比。两个增长项需要可确定的基准。使用下方样张检验收缩和宽度限制。

打开 `flex-nested-fallback.html` 可验两栏内的嵌套布局。左栏内 `Nested notes` 和 `Nested files` 同行，外侧独立侧栏保持起点；右栏也有一组同类用例。三轨模板仍在所属外栏里纵排，旁栏不受影响。点 `Nested notes` 再后退核对栏位与行高恢复。对应脚本为 `tests/flex_nested_lanes_window.py`。

打开 `flex-shrink.html` 可测显式最小宽度下的收缩。337 px 容器扣除 17 px 栏缝后，四组双栏依次得到 180/140、200/120、240/80、120/200 px。最小宽度之和超限时，两栏恢复源顺序纵排。第一组图片缩至 70×35 px，点 `Open release notes` 的第二行打开下一页，再后退确认坐标恢复。`flex-shrink` 支持 0–16 的整数。`Automatic directory` 和 `Automatic files` 测试简单 ASCII 文本的自动最小宽度。`Measured directory` 前面的不可断词会改变两栏宽度，放不下的长词按源顺序纵排。自动测宽覆盖每栏至多 4096 字节的简单 ASCII 与中英文混排。`Chinese files` 应与「（目录）文件。」同行。中文使用本机阅读控件对应的 UTF-16 或 CP936 字形边界。其余未支持的文本按源顺序纵排。带图、表格、有内边距的行内盒及有独立几何的内层块可用显式 `min-width`。

打开 `flex-wrap.html` 检查 `flex-wrap: wrap` 的基本读法。417 px 容器内，前两行各排两个项目，末行的 `Contributors` 填满可用宽度。260 px 容器中的两个项目各占一行并居中。检查 11 px 与 9 px 行间距、方向键跨空白以及链接后退。当前支持最多 8 个有确定基准的直接项目，每行最多三个项目，行内支持起始或居中对齐。`Dense sources` 一行有三个项目，下一行从最高项目之后开始。超过边界时整组按源顺序纵排。普通换行容器中的多轴嵌套、反向换行和每行四个以上项目待实现。

`flex-full-row.html` 验证通栏包装：`Source directory` 和 `Project overview` 同高，从左栏起点到右栏起点为 264 px；`Repository heading` 独占一行，紧随其后的 `Current revision` 和 `Revision details` 并排。窄栏在第二行保留 6 px 行间距。多层通栏后的 `Chained directory` 与 `Chained overview` 同排，必须换序的 `Source order first` 与 `Source order second` 按原文纵排，受限包装保留纵排。点右栏链接再后退，布局仍一致。现代 Windows 窗口回归使用 `tests/flex_nested_lanes_window.py`。

开发机窗口回归：在仓库根目录运行 `python tests/flex_reader_window.py TimeBridge-Interactive-PinkGreen-Win98-MMX.exe TimeBridge-Interactive-Elegant-Win98-MMX.exe`。测试按客户区坐标验证，不以桌面截图像素距离推算 CSS 宽度。


### 省略文档标签与标题字号

使用新版签名 MMX EXE、`Mode=Local` 和原 8084 静态样张服务器。来宾打开 `http://192.168.64.1:8084/document-structure.html`：`Repository guide` 为较大标题，`Reading notes` 按作者样式反而比正文小，`Separate paragraph` 为暗红色，`Normal body text` 仍显示且恢复为深蓝。首轮服务日志只应有 HTML 和同名 CSS 两条 GET，不应有 `not-fetched.css`、`not-fetched.png` 或 `/wrong`。点 `Open next article` 进入「另一篇文章」，再后退。

现代 Windows 窗口回归：`python tests/document_structure_window.py TimeBridge-Interactive-Elegant-Win98-MMX.exe TimeBridge-Interactive-PinkGreen-Win98-MMX.exe`。已知样张不是 GitHub 盲测；需另记来宾与实机证据。

## 本地视频开发预览

标准 Reader 不包含视频解码器。需要在现代 Windows 构建已签名的 `LocalVideoDev`，并提供干净的 FAAD 3.0.1 候选源码（固定 commit `abe837f95ef10b4c51eb5b4c7723ab5530d3c4e0`）。这不是正式发布包。

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File win32/build.ps1 -Mode Win98 `
  -Theme PinkGreen -Variant LocalVideoDev -FaadSource "$env:TEMP\timebridge-faad3-candidate"
python tests/local_video_window.py TimeBridge-Interactive-PinkGreen-Win98-MMX-LocalVideoDev.exe
```

手测：先滚动到 `about:folio` 页尾，按 `Ctrl+O` 选择随项目提供的 `tests/fixtures/media-colorbars.mp4`，在小窗按空格暂停/续播，点 Close 或按 Esc/Alt+← 回到页尾。固定样片为 160×120 的 H.264/AAC-LC fMP4；不接受普通任意 MP4、网页内 `<video>`、网络播放或没有音频设备时的假播放。工作线程与 `waveOut` 生命周期的可复现来宾探针：

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File tests/check_aac_decode.ps1 `
  -FaadSource "$env:TEMP\timebridge-faad3-candidate" -Player
```

该命令先在开发机运行探针，再可将签名 `build/test_media_player.exe` 和 `tests/auto-debug/local-video-smoke.tbs` 投递 Win98 AutoDebug。探针覆盖单 AVC 轨视频的暂停、恢复和结束，以及双轨文件在无设备时的错误分支。真实声画、阅读位置和授权网络视频使用浏览器开发版分别验收。参见根目录 `PROGRESS.md`。

### HTTP Range 解复用探针（非网络播放器）

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File tests/build_media_http.ps1
python tests/media_http_transport.py --openssl "C:\Program Files\Git\usr\bin\openssl.exe"
python tests/media_http_transport.py --guest
```

第二条用回环 HTTP 和真实 TLS 1.2 运行同一签名 EXE；提供 OpenSSL 时还检查证书名称不匹配。第三条需要已登记并运行的 `win98-vm`，短时使用 VMnet8 的 `192.168.64.1:8086`/`:8089`，接受任务回传后关闭服务，不重启 VM。它从本机 HTTP 样张校验压缩音视频包，不打开音频设备，不把测试归为有声或公网播放。运行证据和驱动安装边界见根目录 `PROGRESS.md`。


### 网络直链视频开发预览

`NetworkVideoDev` 包含本地入口，并支持手输 `video:http://主机/片段.mp4` 或 `video:https://主机/片段.mp4`。精确 `206` 和强 ETag 支持分次读取与断线重试。首个范围响应缺少强 ETag 且未包含完整对象时，丢弃其内容，并在同一 8 秒请求预算内从零重取完整对象。HTTP/1.1 连接可继续使用时，在最多 1.2 秒内读完探测响应后复用连接。读不完则关闭重连，复用连接若在收到下一份响应前断开可在原预算内重连一次。带确定长度的完整 `206` 或 `200` 可通过同一连接顺序读取。窗口仍为 32 KiB，较大的盒直接读入已有解复用缓冲。顺序读取仅接受有界的向前跳读，中断后结束本次播放。输入限于受支持的单 AVC 轨 fMP4，或含 AAC-LC 音轨的 AVC fMP4。当前要求网页网络工作线程空闲；如果打开了正在推送的页面，先切换到内置页并等该页面连接退出。放映期间阅读页暂时不可操作；Esc 关闭放映窗，回到原位置。含音轨的双轨媒体需要可用的音频设备，单 AVC 轨媒体可以直接播放。

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File win32/build.ps1 -Mode Win98 `
  -Theme PinkGreen -Variant NetworkVideoDev -FaadSource "$env:TEMP\timebridge-faad3-candidate"
python tests/network_video_window.py
powershell -NoProfile -ExecutionPolicy Bypass -File tests/check_aac_decode.ps1 `
  -NetworkAv -FaadSource "$env:TEMP\timebridge-faad3-candidate"
python tests/media_http_transport.py --av --device --openssl "C:\Program Files\Git\usr\bin\openssl.exe"
python tests/media_http_transport.py --av --guest
```

网络视频开发版在可见的 `<video controls>` 发布 `[Video]`。显式 `src` 优先；缺失时按文档顺序检查开头最多 8 个直接 `<source>`。可跳过视口条件不匹配、不支持的格式提示和来源策略拒绝的条目。当前发布一个播放地址，打开后使用原有播放器。排版阶段零媒体请求，关闭视频窗后保留阅读位置。用 `tests/network_video_autodebug.py <签名 AutoDebug EXE> --html-sources` 回归。

浏览器窗口测试使用受控 HTTP 源和开发机 `waveOut`。`--av --guest` 用相同 Range 测试源，来宾用无声模型逐帧逐采样回归。

用签名网络视频 AutoDebug 版测试 Win98 浏览器直接播放单轨 HTTP 样片。HTTPS 命令另建一个仅用于自动验收的签名版本，其证书根来自本次生成的临时 CA。两项均验证视频中断期间保留的帧、补齐后恢复播放、关闭播放器及阅读位置。

```powershell
python tests/network_video_autodebug.py build/TimeBridge-Interactive-PinkGreen-Win98-MMX-NetworkVideoDev-AutoDebug.exe
python tests/network_video_autodebug.py --openssl "C:\Program Files\Git\usr\bin\openssl.exe" `
  --faad "$env:TEMP\timebridge-faad3-candidate"
python tests/network_video_autodebug.py build/TimeBridge-Interactive-PinkGreen-Win98-MMX-NetworkVideoDev-AutoDebug.exe --html
python tests/network_video_autodebug.py build/TimeBridge-Interactive-PinkGreen-Win98-MMX-NetworkVideoDev-AutoDebug.exe --html-baseline
python tests/network_video_autodebug.py build/TimeBridge-Interactive-PinkGreen-Win98-MMX-NetworkVideoDev-AutoDebug.exe --public
```

`--public` 从 WPT 原站直连一秒的单轨 AVC 样本，使用浏览器的普通证书池。检查一笔 Range、30 帧的显示与丢帧计数、蓝色尾帧和关闭后的正文对拍。 `--public-sequential` 使用没有强 ETag 的两秒 High Profile 样片，检查两笔请求、48 帧、红色尾帧与阅读位置恢复。受控源通过 `tests/media_http_transport.py` 覆盖 `200`、弱 ETag、截断尾部和取消。
