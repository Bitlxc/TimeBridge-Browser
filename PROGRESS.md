# TimeBridge-Browser 开发进度

## 2026-12-11 · 恢复核心排版源码

- 以 12 月 6 日参考副本为起点，在隔离目录按顺序重放 61 次有记录的成功编辑，只提取 `win32/flow_layout.c` 的变更，不纳入 12 月 8 日事故前未验收的相邻浮动试验。恢复文件 101,887 B，SHA-256 `F3E8405B81AB7346A32A36BA8ADA08E431D54C3894B134F50E141A1339D39332`。
- 以独立名称构建并验签 `LayoutRestore-AutoDebug`，与原 `ResponsiveTail-AutoDebug` 的全部 17 个 PE 节逐字节一致，节地址与大小也一致；比较不含 PE 头与签名。原有签名 EXE 未覆盖。[恢复版](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-LayoutRestore-AutoDebug.exe) · [构建日志](build/layout-restore-build.log)
- 通过文章单测与现代 Windows 上的可见性绘制、长双栏续排（含图片、缓存和 Back）、紧凑图标像素和链接回归。Win98 SE 虚拟机本轮未运行，不能记为新来宾验收。源码构建阻塞已解除；相邻浮动块的图文并排仍待修复。
- 建立本地 Git 源码基线，提交源码、构建脚本和测试夹具，排除本地构建产物、日志与私钥。后续按 `AGENTS.md` 在高风险改动前保留检查点，每个独立验证单元完成后及时提交。

## 2026-12-08 · 开发中断：核心排版源码恢复待处理

- 本轮操作失误导致 `win32/flow_layout.c` 被截断为空文件（0 B）。随后已撤销 `win32/flow_layout.h` 的临时结构体改动，未继续编辑或构建，也没有覆盖原有签名 EXE。
- 已检查工作区临时副本、Codex 本地历史及 E: 卷 VSS；目前只找到 2026-12-06 的过期文件 `build/flow_layout.c-pre-2026-12-06-recovery-reference.c`（SHA-256 `52E156697E8705F3AE01F42D142EBE0AD56FDED212A4E7CAA814E4D309436613`），它缺少后续大量排版实现，**不可当作当前源码恢复或直接覆盖使用**。
- 相邻浮动兄弟功能没有实现。必须先从用户/外部备份恢复 2026-12-08 最新 `win32/flow_layout.c`，确认非空且与本轮前源码相符，再恢复开发与构建；恢复前禁止运行构建或声称项目可从源码复现。

## 2026-12-08 · 相邻浮动块的通用失败基线

- 新增站点无关的 `tests/float_siblings_baseline_autodebug.py`：同父的左浮动图文块与左浮动说明块，包含真实彩色图片、可点击链接、后续全宽段落及 Back。它只记录已知失败基线，不是通过测试。
- 当前签名 `ResponsiveTail-AutoDebug` 桌面回放复现：右侧说明标题实际坐标 `(22,112)`，链接 `(22,190)`；按声明宽度及间距，说明块应在约 `x=198` 起始并与左块同一高度。后续全宽段落在 `(6,238)`。回归同时确认彩色图片 96×64 像素、链接导航、Back 后正文裁区像素一致；但并列浮动布局不成立。已有单图浮动回归 `tests/figure_wrap_autodebug.py` 通过，证明缺口特指并列兄弟块，未显示为单图绕排的一般退化。
- 当前尚未实现兄弟浮动块并行发布；暂无修复构建或 Win98 验收证据。下一步扩展固定容量的 float 记录，让同父、相邻且宽度明确的块共享一条有界双 lane 发布路径；其它结构继续原顺序降级。修复后把这个基线脚本改为正向几何断言，并在 Win98 回归原站 Django 和既有单图浮动、链接、后退测试。
- [复现脚本](tests/float_siblings_baseline_autodebug.py) · [签名版桌面日志](build/float-siblings-baseline-console.log) · [AutoDebug 日志](build/float-siblings-baseline.log)

## 2026-12-08 · 四图面占满后的有界响应式缩略图复用

- 复现并定位 Django 教程少图原因：四个完整图面已被赞助商 PNG 占用，PostHog PNG 与募捐心形 SVG 随后在解码前因 surface budget 跳过；不是网络失败。原稀疏图集路径依赖至少 8 个明确小图，无法处理作者 CSS `width:100%; max-width` 限宽但未声明高度的普通图片。
- 增加通用、受限的补绘：满四图且文章拥挤、未截断后，最多尝试两张作者 `max-width` 约束在 96 px 内的图片；沿用来源/CSP、小图 32 KiB 响应和总时限，额外小图阶段最多 2 秒。用 `fit.limit × 96` 检查旧图面的真实可用尾部，成功解码后再验证像素尺寸和尾部容量。未增加完整图面、静态像素区、资源响应区或视图槽；无安全余量则保持跳过。
- 新增通用回归 `tests/responsive_picture_tail_autodebug.py`。现代 Windows 与 Win98 SE 均通过彩色 PNG/SVG 精确像素、四张基础图保持不变、链接/Back 前后内容像素、每资源请求次数及 96 px 响应式拟合；文章解析回归、PackedGallery 桌面与容量/缓存限制回归通过。[来宾回归](build/responsive-tail-guest-final.log) · [桌面回归](build/responsive-tail-desktop-final.log) · [文章回归](build/responsive-tail-article-final.log) · [既有图集桌面回归](build/responsive-tail-packed-desktop.log) · [图集 Win98 回归](build/responsive-tail-packed-guest.log) · [图集容量/缓存](build/responsive-tail-packed-limits.log)
- 同一签名 AutoDebug 构建对 Django 5.2 原站 `J0001903` 重新直连：前四张 PNG 解码后，PostHog PNG 与募捐 SVG 原先在图面预算处跳过；新路径各请求一次并解码、绘制为响应式缩略图，额外阶段 645 ms。更新 `django-project-origin` 验收脚本，通过锚点加有界滚动将图像带入截图：Win98 截图中 PostHog 原图主色像素为 54/54/46，募捐 SVG 三色为 192/104/101；锚点返回正文裁区仍逐像素一致。[原站来宾与颜色断言](build/responsive-tail-django-pixels-guest.log) · [PostHog 截图](build/django-posthog-guest.bmp) · [募捐截图](build/django-heart-guest.bmp)。截图同时显示 PostHog 图片虽可见，但与说明文字的浮动/分栏仍不符合原站布局；这仍是独立 CSS 布局缺口，不以“图片显示”冒充完整页面通过。
- 构建 [粉绿签名 AutoDebug](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-ResponsiveTail-AutoDebug.exe) 验签有效，SHA-256 `8437A546A200A24CAA7D8561B0FC06461307EFFF3C9690267D9B22C90835745B`，大小 5,415,808 B；普通签名版为 5,377,360 B，SHA-256 `C23E5315066554AEF83DFD8A9AAF591F8550785C5D373615D3FDFDC275FB0BC2`，两者验签均有效。较 `IconLabels-AutoDebug`，`.text` +1,920 B、`.rdata` +224 B、`.bss/.data/.rsrc` 不变。首屏/整页耗时分布、运行峰值内存和 PIII 性能本轮未测；Win98 来宾不代表 PIII 实机。
- 新的陌生文档回归：Rustdoc collections 原站 `rustdoc-collections-origin` 在同一签名 AutoDebug 构建通过，侧栏与正文分别位于 x=81、x=270；48×48 原生 Rust 标志像素命中，Back 后正文坐标/像素一致。[来宾结果](build/responsive-tail-rustdoc-next-sample.log)。
- 下一步：针对 Django 截图暴露的浮动图文分栏差异复现并扩展通用 CSS，而不是加入 Django 专属规则；再选用带侧栏或目录筛选结构的陌生网页。图片补绘继续受两次尝试和现有缓冲预算约束。

## 2026-12-08 · 图标私用区可读回退与章节锚点符号

- 静态 HTML 中，仅对内容为 BMP 私用区字形及简单分隔符的单层 `<label>` / `<a>`，在缺字形时使用 `title` 或 `aria-label` 作为可读文本。显式可见字、嵌套标记、隐藏内容、代码等不替换；链接目标、点击和滚动布局沿原路径，预扫描最多 128 B，不建 DOM、不发资源请求。Win98 字体构建为 U+00B6 段落符号增加旧别名，让中文 ANSI 转换不再把 `¶` 替成问号。不是完整 aria 命名计算或任意 icon-font 降级。[解析器](win32/article.c) · [字符别名](win32/reader_symbols.c) · [构建字体](demo/bake_emoji_font.py)
- `tests/check_article.ps1` 通过，覆盖数字引用与原始 UTF-8 私用区、`aria-label` 优先、`title` 回退、链接范围、纯文字标签、嵌套标签、隐藏标签和代码保留。受控布局测试开发机及 Win98 来宾均通过：图标页与含实际标签文本的参考页内容区逐像素一致；链接点击、Back 像素和 3 次 GET 计数通过。[测试](tests/icon_labels_autodebug.py) · [开发机日志](build/icon-labels-desktop-final.log) · [Win98 日志](build/icon-labels-guest-final2.log)
- 字体对拍在 Win98 SE 通过：包括 `¶` 的 UTF-8 与字体别名页面逐像素一致，已知 emoji/符号、选区、点击和 Back 继续通过。[对拍日志](build/icon-labels-font-vm-final2.log) · [历史回归](tests/reader_symbols_autodebug.py)
- 同一最终签名构建直连陌生 Sphinx 文档，续读/链接/Back 位置与正文像素一致（`J0001880`）；Django 5.2 教程 CSS、4 张 PNG 解码、锚点符号及 OS 标签回退在 `J0001879` 截图可见，Back 与坐标回归通过。Django 页其余图像仍受四面图集预算限制；颜色排版没有因标签修复而宣称完整。[Sphinx 结果](build/auto-debug-vm-acceptance/win98-vm/J0001880-8be96e7de3851ded9c2a87efcdb7d2f7/result/RESULT.TXT) · [Django 结果](build/auto-debug-vm-acceptance/win98-vm/J0001879-7f484de093ff5cae5c0eaa8380f9d403/result/RESULT.TXT) · [Django 截图](build/auto-debug-vm-acceptance/win98-vm/J0001879-7f484de093ff5cae5c0eaa8380f9d403/result/010-1-django-project.bmp)
- 构建 `IconLabels-AutoDebug` 验签 `Valid`，SHA-256 `CF0637C6B9FC090F8928453E561F28C6DEDEB357BBFF447AED356120EB08B8F7`。对比同主题 `PassiveCssModes`，`.text` +1,664 B、`.rsrc` +8 B、`.data/.rdata/.bss` 不变，EXE +3,128 B。没有增加运行时网络/页面缓冲；本轮未测首屏、整页耗时和峰值内存，P3 性能未知。
- 下一轮按陌生文档页面及其他无字形图标场景扩测，优先复用可见替代文字，并继续记录图集预算造成的实际图像缺失；不把单个 Django/Sphinx 样本推广为广泛字体或站点兼容承诺。

## 2026-12-08 · 跨源 HTTPS 样式与 Django 教程直连

- 普通跨源 HTTPS `<link>` 可供 Win98 本机排版，显式匿名链接仍逐响应验证 CORS。同 URL 两种请求模式分别去重和重放，继续校验 CSP、TLS 和 `text/css`，跨源响应只在本次导航复用。`@import` 仍要求文档、父表和目标表同源。HTML 数字字符引用按十进制或十六进制消费连续数字，无分号时保留后面的字符。命名字符引用的分号规则照旧。[CSS 请求](win32/web.c) · [导航样式表](win32/web_view.c) · [数字字符引用](win32/html_entity.c)
- 开发机通过文章解析、外链 CSS 窗口、跨源 CSS 窗口和 20 个图片策略用例。跨源专项用同一地址的两种响应分别隐藏对应标记，确认各取回一次、无凭据头、无跨源导入请求。图片策略首次并行运行时像素等待和退出超时，独立复跑时旧版与新版均通过，原因未确定。[文章回归](tests/check_article.ps1) · [跨源回归](tests/cross_origin_css_window.py) · [图片回归](tests/image_policy_window.py)
- 粉绿 Win98 MMX [PassiveCssModes AutoDebug](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-PassiveCssModes-AutoDebug.exe) 的 Authenticode 为 `Valid`，SHA-256 为 `06CDCB913E077774ACB31576AB4843422005465C77910692FA590640808E9698`。同一哈希在 Win98 SE `J0001867` 直连 Django 5.2 教程，取回 135,534 B 的作者 CSS，首次发布仍有续排工作，整页排版后跳到 `Creating a project`，后退后正文裁区及坐标一致。四张 PNG 有取回与解码记录，其余资源有图面预算跳过记录。来宾画面仍有标题锚点和 OS 标签问号。存档 HTML 的标题链接字面为 `¶`，标签包含私有区数值引用和可读 `title`，这些可用于后续通用回退复现。[来宾日志](build/auto-debug-vm-acceptance/win98-vm/J0001867-868fcf482b3d6a7f80cfb51525320519/result/DEBUG.LOG) · [截图](build/auto-debug-vm-acceptance/win98-vm/J0001867-868fcf482b3d6a7f80cfb51525320519/result/010-1-django-project.bmp)
- Win98 SE `J0001868` 通过同源导入的请求预算、层叠、去重、超时保留、策略和 Back 像素回归。[来宾结果](build/auto-debug-vm-acceptance/win98-vm/J0001868-492911d5d5d002f212ccaf6afadbfc8e/result/RESULT.TXT) · [回归日志](build/passive-css-import-vm.log)
- 相对上一轮 `VisLayers` 粉绿 AutoDebug，PE `.text` 减少 224 B，签名 EXE 减少 1,024 B，`.bss`、`.data`、`.rdata`、`.rsrc` 大小相同。样式仍共用 24 项、2 MiB、8 秒默认网络预算。可比较的首屏、整页、交互耗时及峰值内存本轮未采集，P3 性能仍未知。下一批先在独立样张验证纯图标标签的可读降级，再复验 Django 与另一种文档页面。

## 2026-12-08 · Win98 本机 CSS visibility 图层与陌生页面回归

- CSS `visibility:hidden/visible` 已从文本扩展到图片和 flow 背景 surface。隐藏文本保留原文与行布局但不绘制；隐藏链接文字不命中，显式 `visible` 后代可恢复绘制和链接命中。隐藏图片仍按资源策略取回并保留尺寸参与布局，但不绘制、不响应图片点击。隐藏 flow surface 不绘制，背景颜色沿父 surface 回退到最近可见项。列表标记与禁用复选框标记也共用隐藏文本绘制路径。`visibility:collapse`、所有独立装饰层的完整级联语义及表格分隔装饰尚未覆盖，不称为完整 CSS visibility 实现。[解析与状态](win32/article.c) · [CSS 值](win32/author_css.c) · [绘制](win32/web_scroll.c) · [flow surface](win32/flow_layout.c) · [回归](tests/check_article.ps1)
- `tests/check_article.ps1` 最终源码回归通过。签名 Win98 MMX AutoDebug 构建 [VisLayers](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-VisLayers-AutoDebug.exe) 的 SHA-256 为 `F811748CED555ABC6A41446D47BD3547A1B4E3357964E1B4A67EB6A79D55634D`，Authenticode `Valid`。Win98 SE `J0001860` visibility 图层测试通过：隐藏红色像素为 0、绿色可见子项为 4,494 像素；隐藏图片仍占位，后续正文 y=185；页面和图片各请求一次。[来宾结果](build/auto-debug-vm-acceptance/win98-vm/J0001860-baa42b99cb85c2e321105953b6563cea/result/RESULT.TXT) · [截图](build/auto-debug-vm-acceptance/win98-vm/J0001860-baa42b99cb85c2e321105953b6563cea/result/007-1-layers.bmp)
- 同一哈希构建的 Win98 RFC 9110 原站续读/Back 回归 `J0001861` 与 object-fit 图片/Back 回归 `J0001862` 均通过。[RFC 结果](build/auto-debug-vm-acceptance/win98-vm/J0001861-72c9ee66a9fdd18943b431ac14eb6a94/result/RESULT.TXT) · [object-fit 结果](build/auto-debug-vm-acceptance/win98-vm/J0001862-964276f06d4742c828a1d9cf4b2dcef5/result/RESULT.TXT)
- 本轮未采集可比性能样本；首屏/整页耗时、峰值内存和 Pentium III 实机性能仍未知。Win98 虚拟机通过只证明功能行为，不替代 P3 测试。

## 2026-12-08 · RFC 9110 陌生页面直连、续读与后退

- Win98 SE `J0001853` 直连 RFC Editor 原站，无站点专属规则。脚本确认首屏可见、能从第一段底部续读，且打开空白页再 Back 后恢复第二段阅读区像素。来宾返回 `status=ok`，共 3 张截图。[回归入口](tests/rfc9110_autodebug.py) · [来宾结果](build/auto-debug-vm-acceptance/win98-vm/J0001853-1335f1a557f00a1d95ac29908dcb823b/result/RESULT.TXT) · [续读截图](build/auto-debug-vm-acceptance/win98-vm/J0001853-1335f1a557f00a1d95ac29908dcb823b/result/013-2-second.bmp) · [返回截图](build/auto-debug-vm-acceptance/win98-vm/J0001853-1335f1a557f00a1d95ac29908dcb823b/result/018-3-returned.bmp)
- 正文段尾误显问号。保存的原站源码中，段尾辅助链接是 `¶`，作者样式默认设为 `visibility: hidden`。当前解析器未实现该属性。下一步先补通用 `hidden` 和 `visible` 的占位、继承、绘制及命中回归，再复验原站。
- 直连稳定性仍待验。`J0001850` 收到 1,187,554 B，失败点是旧测试断言。`J0001851` 续读成功，但外链 CSS 的 TLS 握手超时。`J0001852` 在已接收 194,699 B 时读超时。本轮没有新增可比较的首屏、整页或峰值内存基准。

## 2026-12-08 · Inkscape 元数据 SVG 解码与 Win98 来宾显示

- 将 SVG 编辑器注记白名单扩展到常见 `inkscape:version` 和 `sodipodi:namedview` 画布状态字段；只对已声明的编辑器命名空间、允许元素上的非绘制元数据生效。未放宽未知标签、未知键、外部引用或脚本处理。新增合成像素等价回归，`tests/check_image.ps1` 全部通过。
- 保存 43,412 B 的原始 W3C Inkscape SVG 为 `tests/fixtures/w3c-logo-inkscape.svg`。最终 AutoDebug MMX 签名构建 `build/TimeBridge-Interactive-PinkGreen-Win98-MMX-SvgEditorMeta-AutoDebug.exe` 验签有效。Win98 SE 来宾 `J0001849` 通过：打开受控 HTML，页面只请求一次及 SVG 资源一次，正文前后内容均可见；截图中标志蓝色像素为 4,284。[回归脚本](tests/svg_editor_metadata_autodebug.py) · [来宾结果](build/auto-debug-vm-acceptance/win98-vm/J0001849-2ffac8e2ec0e5987b204f4bfdde7cb94/result/RESULT.TXT) · [来宾截图](build/auto-debug-vm-acceptance/win98-vm/J0001849-2ffac8e2ec0e5987b204f4bfdde7cb94/result/006-1-w3c-metadata.bmp)
- 解码器在桌面可输出该图。Edge 对照的 200×200 输出平均通道差为 1.3346/255，但高于 24 的像素差占 2.78%，未达到 `tests/svg_reference.py` 当前边缘差阈值；240×240 对照同样未达到该阈值。来宾显示通过不等于 W3C 标志像素保真通过，后续需定位抗锯齿/几何差异，不能下调通用阈值。W3C 原站 HTTP 超时属于独立网络可用性问题，仍待后续复测。
- 后续按前景掩码复核上述差异：200×200 的几何前景 IoU 为 98.3003%，阈值掩码 139 像素不同，最大连通差异仅 4 像素。`tests/svg_reference.py` 现同时输出该指标，但原 RGB/边缘阈值保持不变，整项严格对拍仍失败。当前证据指向离散边缘覆盖差为主，尚未证明完全等价；不要把 IoU 指标替代 RGB 对拍。

## 2026-12-08 · 大 HTML 分段续读与图片缓冲区边界

- 修复大文档图像载荷从 HTML 终止符处开始写入的问题：当 HTML 超过 256 KiB 并存放在固定图像缓冲区时，文章图片现在从 `document.length + 1` 开始使用尾部空闲空间，保留源码 NUL；图像可用容量仍被同一 2 MiB 固定缓冲区限制，没有增加缓冲或请求队列。删除本轮临时 `range-summary` 诊断计数。
- 最终 Win98 AutoDebug 构建 `J0001832` 再次通过上述 373,430 B 样本，保留 NUL 的运行时边界守卫生效；`J0001833` 对正好 2 MiB 的 HTML 验证正文和图片替代文本仍可读，未发图片请求。两轮均 `status=ok`。[分段与图片](build/auto-debug-vm-acceptance/win98-vm/J0001832-deea884e37c6fff38d70072050a16537/result/RESULT.TXT) · [容量耗尽回退](build/auto-debug-vm-acceptance/win98-vm/J0001833-18c690f30d47238bd8be7873cc11e769/result/RESULT.TXT)
- 最终版既有 Win98 三段长文回归 `J0001831` 通过，单次 HTML/CSS 请求、段落边界与 Back 像素一致。[结果](build/auto-debug-vm-acceptance/win98-vm/J0001831-5444ed5f56b951ab6eebd78708b46773/result/RESULT.TXT)。普通粉绿签名构建和 AutoDebug 的 Authenticode 均为 `Valid`：[普通 EXE](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-LargeRangeImage.exe) · [AutoDebug EXE](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-LargeRangeImage-AutoDebug.exe)。尚未复验 W3C 697 KiB 原站该页的 SVG 解码；本轮证明大 HTML 的通用分段和普通 PNG，不证明 SVG 或该原站完整排版。P3 实机性能仍未测。
- 后续对同一 W3C Media Queries Level 5 原站（697,033 B）实施真实段底续读：`J0001824` 日志确认完整文档收齐；`J0001846` 脚本状态 `ok`，翻出首段、进入下一段、打开空白页后 Back，第二段尾部画面逐像素一致。[原站结果](build/auto-debug-vm-acceptance/win98-vm/J0001846-c91542d1d636d49426ffb7a33781d4dc/result/RESULT.TXT) · [像素截图](build/auto-debug-vm-acceptance/win98-vm/J0001846-c91542d1d636d49426ffb7a33781d4dc/result/013-2-second_end.bmp) · [返回截图](build/auto-debug-vm-acceptance/win98-vm/J0001846-c91542d1d636d49426ffb7a33781d4dc/result/018-3-returned.bmp)。另一次相同原站请求在 64,307 B 时读超时（`J0001847`），故原站传输可用性仍不稳定；不能把一次成功写成稳定网络保证。W3C 标志 SVG 43,412 B 仍解码失败，未包含在通过项中。

## 2026-12-08 · 复核 GNU Make 代码行疑似裁切

- 原先把 `$(COMPILE.c) $(OUTPUT_OPTION) $<` 误判为代码块长行被右侧裁切。Win98 SE `J0001813` 的原站 `ASSERT_TEXT` 确认完整命令进入解析正文；临时 `J0001815` 记录布局坐标 `x=65 y=192`，放大截图可见末尾 `$<` 完整绘出。正式脚本 `J0001816` 再次通过 GNU Make 内容、页内跳转与 Back 像素/坐标对拍。[放大截图](build/gnu-make-command-zoom.png) · [正式结果](build/auto-debug-vm-acceptance/win98-vm/J0001816-e6de4d93cd72dbd0b1c0663acfc3e814/result/RESULT.TXT) · [来宾日志](build/auto-debug-vm-acceptance/win98-vm/J0001816-e6de4d93cd72dbd0b1c0663acfc3e814/result/DEBUG.LOG)
- 将完整命令断言留在 `tests/auto-debug/gnu-make-origin.tbs`，避免以后回归时仅由段落标记通过掩盖代码内容缺失。此次复核没有发现该命令截断，不作渲染改动；需对用户指出的其它代码块问题分别取得截图和具体文本后再定位。
- 新增陌生页面批次 Expat GitHub issue `J0001817`：Win98 SE 取回约 300 KiB CSS，首屏约 5 KiB HTML；完成 167 行排版，关键 issue 内容、复选项、深处跳转及 Back 像素/坐标对拍通过。`primer-react-brand-css` 解码后 65,536 B 上限触发跳过，其它样式和正文仍可用；该结果只验证可读降级，不代表 GitHub Issue 原版样式完整。[来宾日志](build/auto-debug-vm-acceptance/win98-vm/J0001817-c9f50975df9fc25bbd2f8e884d298889/result/DEBUG.LOG) · [页面截图](build/auto-debug-vm-acceptance/win98-vm/J0001817-c9f50975df9fc25bbd2f8e884d298889/result/011-1-issue.bmp) · [结果](build/auto-debug-vm-acceptance/win98-vm/J0001817-c9f50975df9fc25bbd2f8e884d298889/result/RESULT.TXT)
- 新增不同来源的 IANA Reserved Domains `J0001818`：Win98 SE 收到 8,425 B HTML、121,482 B CSS 及 32,870 B SVG，排版完成 67 行；IDN 文本、目录深处跳转和 Back 的探针坐标/正文像素一致。截图在目录锚点，不用于证明整页视觉保真；只记资源加载、可读内容、导航与历史恢复通过。[来宾日志](build/auto-debug-vm-acceptance/win98-vm/J0001818-55f0b8d3d4bdbbedf0198a8cb3c01485/result/DEBUG.LOG) · [锚点截图](build/auto-debug-vm-acceptance/win98-vm/J0001818-55f0b8d3d4bdbbedf0198a8cb3c01485/result/015-1-iana.bmp) · [结果](build/auto-debug-vm-acceptance/win98-vm/J0001818-55f0b8d3d4bdbbedf0198a8cb3c01485/result/RESULT.TXT)

## 2026-12-08 · Win98 复杂页面补绘受图面预算限制的链接小图标

- 复杂页面之前只在图像标记带 `TB_PICTURE_NAV_LINK` 时才进入小图标补绘；Go Packages 的 `launch` 是普通链接图片，且 HTML 只声明高度，宽度由 SVG 固有尺寸决定。原拟合为 `0×20`，被 `!fit.width` 错误跳过；同页 `table_rows` 也曾关闭整条补绘路径。
- 现在通过图片所有者标记确认它确属 `<a>`，同时保留显式导航链接支持；接受一个轴自动的尺寸，另一轴不超过 32 px。解码前在现有四个大图面的尾部按最多 `32×32` 保守预留，解码后仍强制检查实际宽高不超过 32 px，再按真实像素分配。只在已有双栏、表格或多栏布局尝试；仍受最多四次小图尝试、16 个附加视图、现有来源策略和共享图集等待预算限制。不加新图面、网络队列或完整图像缓冲。
- 新增/扩展 `tests/packed_navigation_icons_autodebug.py`：覆盖 Grid 普通锚点、表格内 `<nav>` 图标、含四张基础图片的多栏页和仅声明高度的 24×16 固有宽度 SVG。桌面与 Win98 SE `J0001807` 均通过实际颜色像素、单页资源各取回一次、链接跳转和 Back 像素对拍。[Win98 结果](build/auto-debug-vm-acceptance/win98-vm/J0001807-2edd92f9d15285b6dde81d7527343928/result/RESULT.TXT) · [截图](build/auto-debug-vm-acceptance/win98-vm/J0001807-2edd92f9d15285b6dde81d7527343928/result/024-4-columns_back.bmp)
- 最终源码构建的粉绿签名 AutoDebug `J0001809` 直连 Go Packages 原站。随后 `launch_gm_grey_24dp.svg`（618 B）与 `security_grey_24dp.svg`（279 B）均进入链接小图视图，摘要为 `attempts=2 decoded=2`。`tests/reading_windows_autodebug.py --guest --go` 通过一次主文档请求、三个关键 CSS、Gopher SVG 可见像素、整页续排及 Back 像素对拍。[来宾日志](build/auto-debug-vm-acceptance/win98-vm/J0001809-85f5e376195b47917783bf86ec152c92/result/DEBUG.LOG) · [首屏截图](build/auto-debug-vm-acceptance/win98-vm/J0001809-85f5e376195b47917783bf86ec152c92/result/006-1-origin_first.bmp) · [页脚截图](build/auto-debug-vm-acceptance/win98-vm/J0001809-85f5e376195b47917783bf86ec152c92/result/022-4-footer_image.bmp)
- 发布版和 AutoDebug 版均由签名构建脚本生成，Authenticode 状态 `Valid`。[粉绿 Win98 EXE](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-PackedNavIcons.exe) · [签名 AutoDebug EXE](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-PackedNavIcons-AutoDebug.exe)。SHA-256 分别为 `3E5D261359A6944539C7065B083FEA318F6F57D6657E8FD6FA08DE5386FA1253` 和 `5BDA4FA4B63875FCDB5EF51923AE436C9DDD8021B2B914071E3CAB5606A7A027`。
- 诊断注意：稠密公网图库会占满 AutoDebug 固定 64 项资源事件环。Go 原站使用已有 `-ImageTraceSummary` 诊断构建保留 CSS 证据，没有扩大常驻日志缓冲。桌面计时不代表 Pentium III 性能；峰值内存与 P3 实机数据仍未知。

## 2026-12-08 · 图面额度不再丢弃重复图片引用

- 将四个完整图面的上限落实为唯一已解码视图上限。图面已满后仍按来源策略解析图片，并只有在源、拟合尺寸和 matte 全匹配时复用现有只读像素；不匹配的新图仍遵守原额度，未增加网络请求、图像缓冲或图面容量。PackedGallery 对上一响应的回用判定也改用已解码视图数，而不是文档引用数。[实现](win32/web_view.c)
- 新增 `tests/repeated_image_autodebug.py`：四个唯一彩色 PNG 加两处重复引用。现代 Windows 与 Win98 SE 均验证四种颜色的实际像素数量、每个资源只 GET 一次、重复图像出现以及 Back 正文区像素一致。[桌面回归](build/repeated-image/J0000001-04fd2360b329bc229e96121f86ccf8bc/DEBUG.LOG) · [Win98 日志](build/auto-debug-vm-acceptance/win98-vm/J0001792-103d68f7788f668541d65414689a5fc8/result/DEBUG.LOG) · [Win98 图像](build/auto-debug-vm-acceptance/win98-vm/J0001792-103d68f7788f668541d65414689a5fc8/result/006-1-repeated.bmp)
- 回归覆盖 `tests/check_image.ps1`、`tests/image_fallback_autodebug.py`、密集图库、图面容量及缓存通过。另修复表格测试 harness 的服务器类默认参数早绑定问题后，`packed_gallery_limits.py slow` 确实经历 4,062 ms 延迟，并在 4,078 ms 共享图库预算内超时回退、继续显示正文和通过 Back；此前该测试并未实际施加延迟。[图库慢响应](build/packed-gallery-slow/J0000001-4b71dd8e5401fb5d8880f6d2d9a309cf/DEBUG.LOG)
- 新签名 Win98 AutoDebug `J0001793` 直连 Go Packages，`navigate_next` 和 `navigate_before` 重复引用记录为 `reused decoded surface`，摘要为 `attempts=4 decoded=4 visible=8`；未增加请求或图面。第五个不同的 `launch` 图标仍受四图面上限限制，其余新图继续按原预算跳过。构建 Authenticode `Valid`，SHA-256 `5B39EDA768D4DE7D9F210E55805554464B2CBE42768F82CEEF653129452B6211`。[Go 来宾日志](build/auto-debug-vm-acceptance/win98-vm/J0001793-d18a570e8a7e5e6511291e116e6a5346/result/DEBUG.LOG) · [签名 AutoDebug EXE](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-RepeatImage-AutoDebug.exe)
- 扫描最多六轮、每轮最多 192 个标记，未增加固定图像缓冲。具体新旧版本 CPU 时延和 P3 实机性能未测，不据此宣称提速。

## 2026-12-08 · Win98 原站解码并显示 Go Gopher SVG

- 根元素或分组的合法 `clip-rule` 未进入当前 SVG 状态继承，导致 Go Packages 13,260 B 的 Gopher SVG 在视口校验阶段被拒绝。为 SVG 绘制状态增加 `clip-rule` 继承位；偶奇规则可由根元素设置，也可被分组覆盖，裁剪路径及其子形状继续按自身值覆盖。没有增加图像缓冲、图面预算或分配。[实现](src/svg_image.c)
- `tests/check_image.ps1` 全套通过，新增根 `evenodd` 产生孔洞、分组 `nonzero` 覆盖的像素断言。签名 Win98 SE AutoDebug `J0001791` 直连 `pkg.go.dev/strings`，Gopher SVG 日志为 `decoded (13260 bytes)`，滚至页脚后的截图检测到实际图像像素，返回前段逐像素一致。[单测](build/svg-root-clip-rule-image.log) · [来宾回归](build/svg-clip-rule-go-pixels-vm.log) · [页脚截图](build/auto-debug-vm-acceptance/win98-vm/J0001791-9b885d5d85e9125ea75b371b6e287923/result/021-3-footer_image.bmp)
- 粉绿 Win98 普通版与 AutoDebug 均成功构建并通过 Authenticode 验证。下载、解码和可见绘制已在这张陌生于实现期的公网页面验证；其他站点的 SVG 兼容性仍按受支持子集逐个扩展，PIII 图像耗时与整机峰值内存未知。[普通版](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-SvgClipRule.exe) · [AutoDebug 版](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-SvgClipRule-AutoDebug.exe) · [构建](build/svg-clip-rule-build-normal.log)

## 2026-12-08 · 带背景的长页在 Win98 本机分段续读

- 普通内容流允许在带纯色背景的祖先盒内切段，零行间距纵向 Flex 也可切段。发布下一段时在现有缓冲区内保留并重编号活跃的父盒和背景链。每段继续使用 28,000 B 正文预算。表格、多栏及依赖前文坐标的复杂布局仍使用原有切段边界。签名文章解析测试通过段落连续、父盒和背景链以及深处锚点断言。[实现](win32/article.c) · [文章测试](build/painted-ranges-article-run.log)
- Go Packages 保存页分为 26,420 B 和 16,746 B 两段，后段从完整 `SplitAfter` 段落开始。Win98 SE `J0001778` 直连原站，仅取一次 HTML 和三张 CSS。首段先发布 21 行，后段先发布 26 行并续排到 663 行。滚动进入后段后可跳到 `TrimSpace`，Back 恢复前段的正文像素。日志仍记录一张 SVG 解码失败和部分图面额度耗尽。[保存页探针](build/go-range-surface-probe.log) · [来宾原站](build/painted-ranges-go-final-vm.log)
- 三段背景样张通过现代 Windows 和来宾 `J0001779` 验证，HTML、CSS 各请求一次，两次 Back 均逐像素一致。`J0001780` 通过原文更新后清理失效的旧段位置、继续阅读新版本。独立公网样本 Project Gutenberg《黄色墙纸》在 `J0001781` 可续到最后一段并按原正文像素返回。来宾 `J0001782` 复验预览外锚点、原文与 CSS 复用、非零滚动位置、隐藏重复 ID 和重复点击后的像素。[桌面](build/painted-ranges-desktop.log) · [三段来宾](build/painted-ranges-painted-vm.log) · [更新来宾](build/painted-ranges-changed-vm.log) · [Gutenberg 来宾](build/painted-ranges-origin-vm.log) · [锚点来宾](build/painted-ranges-late-fragment-vm.log)
- 粉绿普通版和 AutoDebug 的 Authenticode 验签均为 `Valid`。较 `BoxReuse`，两版各增加 512 B，PE 的 `.text` 虚拟大小各增 320 B，`.data`、`.rdata`、`.bss` 大小一致。706 行同样本的首屏与整页时延复测、进程峰值和 P3 实机性能待测。下批继续用陌生长页定位复杂段边界和图片缺口。[粉绿普通版](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-PaintedRanges.exe) · [AutoDebug 版](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-PaintedRanges-AutoDebug.exe) · [回归入口](tests/reading_windows_autodebug.py)

## 2026-12-08 · 复用普通块的布局盒，恢复 Go Packages 本机排版

- 用 128 项直接映射表复用父盒和横向几何均相同的普通块。哈希命中后检查完整键。解析工作栈增加 256 B，每次文档解析和重建阅读窗口时清表。Flex／Grid 项、浮动图块、菜单项、Grid 尾行和定宽 `body/main` 保留独立盒编号。解析断言用 300 个交替宽度块和随后两个 Grid 项验证总占用 4 槽，并分别验证真实盒槽与布局带超限仍保留正文。[实现](win32/article.c) · [解析回归](build/box-reuse-article-run.log)
- Go Packages 保存页的占用从 256 个盒槽降到 68 个，示例仍按作者的四空格间距和 14 px 字号计算。Win98 SE `J0001756` 直连原站取齐三张 CSS，本机排出 1,146 行，`fmt.Println(s == clone)` 在 x=47，后退恢复位置和正文像素。Go 页面仍耗尽 28,000 B 文本预览预算，重放没有生成下一段。后续要验证分段阅读的触发边界和深处锚点。[盒槽对照](build/box-reuse-go-probe.log) · [Win98 原站](build/box-reuse-go-vm.log)
- 桌面普通版通过块宽、Grid 及外链 CSS 回归。Win98 SE 验证 Grid 图文两种栏序、菜单排列与窄栏回退、块背景与留白、作者缩进与 Back。[块宽](build/box-reuse-block_widths_window-desktop.log) · [Grid](build/box-reuse-grid-vm.log) · [菜单](build/box-reuse-menu-vm.log) · [背景](build/box-reuse-surface-vm.log) · [缩进](build/box-reuse-tabs-vm.log)
- Win98 SE 图文长双栏通过双向物理栏序、续排坐标及 Back 像素。370 行表格保留共享列停止点，晚到链接、换行选择和后退通过。签名构建冻结后选择 libcurl `CURLOPT_TIMEOUT` 手册，桌面和 Win98 SE 公网直连均排出 116 行，从代码示例离开后 Back 的位置和正文像素一致。[长双栏](build/box-reuse-lanes-vm.log) · [长表格](build/box-reuse-table-vm.log) · [libcurl 桌面](build/box-reuse-curl-desktop.log) · [libcurl 来宾](build/box-reuse-curl-vm.log)
- Win98 SE `J0001770–1773` 对同一 706 行样本按旧／新／新／旧复验。首屏布局探针为 220／220／222／221 ms，整页脚本探针为 5,610／5,499／6,545／6,156 ms。四轮通过 ETA、锚点、Back 和切页取消，续排中的像素差异限于 3 px 滑块，页尾与目标页正文一致。整页时延样本仍不足以定量判断稳定变化。[测时与像素](build/box-reuse-first-comparison.log)
- 相较 `CssPassivePolicy`，普通版和 AutoDebug 的代码段各减 640 B，`.data`、`.rdata` 和 `.bss` 大小一致。两版 Authenticode 状态均为 `Valid`。P3 实机及峰值内存待测。[节区与验签](build/box-reuse-pe.log) · [粉绿签名 EXE](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-BoxReuse.exe)

## 2026-12-08 · Go Packages 外链 CSS 到达 Win98，定位盒槽耗尽

- `object-src` 和 `base-uri` 加入 CSS 来源检查的已识别无关指令。整份策略没有 `style-src-elem`、`style-src` 或 `default-src` 时，只有由已识别无关指令组成的策略允许同源样式表通过。保留多个策略的交集、未知指令的保守行为和匿名跨源 HTTPS 的显式来源及 CORS 检查。旧签名版在同源样张复现失败，新版通过同源及跨源桌面回归。Win98 SE `J0001755` 用独立测试 CA 验证同源 HTTPS，冷页应用三个样式响应，共用一条连接。缓存验证、截断和重连也通过。[实现](win32/web.c) · [旧版](build/css-passive-old-desktop.log) · [同源](build/css-passive-desktop.log) · [跨源](build/css-passive-cross-origin-desktop.log) · [来宾 TLS](build/css-passive-tls-vm.log)
- Go Packages `strings` 公网直连 `J0001749` 收到全部三张样式表，共 67,651 B。旧版同次检查无 CSS 请求日志。新版到达示例并恢复 Back 坐标，排版探针为 `rows=0`，原站代码未通过本机排版断言。开发机用保存的原站 HTML 和三张样式表重放，示例所在布局带解析出四空格间距和 14 px 字号，整页消耗完 256 个盒槽后进入降级。槽内有 211 项与更早项的父盒编号和几何完全相同。下一轮先区分可复用的几何与需要独占身份的分栏项，再验证回收盒槽后是否触及布局带或 28,000 B 文本预览额度。[旧原站](build/css-tab-size-go-vm.log) · [新原站](build/css-passive-go-vm.log) · [样式回放源码](build/go-code-layout-probe.c) · [盒槽证据](build/css-passive-go-layout-probe.log)
- 706 行样本在 Win98 `J0001750–1753` 按旧／新／新／旧复验。导航前标记至首屏布局日志为 220／220／222／277 ms，脚本首屏检测为 1,597／549／1,759／1,595 ms。慢探针在两版均出现，晚于首屏布局日志。进度、ETA、锚点、取消与 Back 均通过，页尾和目的页正文逐像素一致。Win98 `J0001754` 的作者 `tab-size` 样张回归通过。样本规模有限，Go 公网的样式等待、峰值内存与 P3 实机性能仍需各自验收。[时间及像素](build/css-passive-first-comparison.log) · [缩进样张](build/css-passive-tabs-vm.log)
- 两版签名均为 `Valid`。普通版和 AutoDebug 相较 `CssTabSize` 的 `.text` 各增 128 B，`.rdata` 各增 32 B，`.data` 和 `.bss` 尺寸一致。沿用原样式请求预算和排版容量。[PE 对照](build/css-passive-pe.log) · [粉绿签名 EXE](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-CssPassivePolicy.exe)

## 2026-12-08 · Win98 本机解析块级 CSS `tab-size`

- 作者 `tab-size` 支持继承、`initial`、`unset`、`var()`、0–64 的无单位值和 0–256 px 的长度，保留最多两位小数。无单位值按当前阅读字号下测得的空格宽度换算，发布时使用整数像素停止点。制表宽度参与布局缓存比较。含制表符且设置自定义间距的布局带使用既有逐字符定位路径，复用表格停止点和原字符坐标。行内覆盖、其他长度单位、亚像素制表位和等宽代码字体仍待验。[样式](win32/author_css.c) · [本机布局](win32/flow_layout.c) · [解析回归](build/css-tab-size-article.log)
- 桌面与 Win98 `J0001741` 的样张通过 32/64 px 继承覆盖、24 px 变量、四空格对照、零宽、窄栏折行、链接和 Back 像素对拍。Win98 `J0001742` 的默认制表符、表格混排、链接和 Back 回归通过。[专项入口](tests/css_tab_size_autodebug.py) · [桌面](build/css-tab-size-desktop.log) · [作者样张](build/css-tab-size-guest-vm.log) · [旧路径回归](build/css-tab-size-default-vm.log)
- Win98 `J0001743` 直连 Go Packages `strings` 后仍排出 1,284 行并恢复 Back 像素。示例 `fmt.Println(s == clone)` 仍在 x=161，与 `CodeTabs` 相同，原站缩进验收待完成。FreeBSD `getopt(3)` 直连 `J0001744` 保持 492 行、默认缩进和 Back。下一批先在保存的 Go 原站 HTML/CSS 重放中检查规则匹配、继承和字体，再选未参与实现的样本复验。[Go 现版](build/css-tab-size-go-vm.log) · [Go 旧版](build/code-tabs-go-back-vm.log) · [FreeBSD](build/css-tab-size-freebsd-vm.log)
- 同一 706 行样本，Win98 `J0001745–1748` 按旧／新／新／旧对照。首屏探针为 624／1,708／1,644／555 ms，整页探针为 6,069／5,845／6,607／5,120 ms。四轮均通过进度、ETA、锚点、Back 和切页取消。续排期像素差异限于 3 px 滑块，页尾和目的页正文逐像素一致。两次新版首屏探针均偏慢，需要重测并区分来宾调度、脚本等待和实际布局发布时间。峰值内存、交互时延分布与 P3 实机仍待测。[时序与像素](build/css-tab-size-abba-pixels.log)
- 与 `CodeTabs` 比，普通版和 AutoDebug 的 `.bss` 各增 4,352 B，`.data`、`.rdata` 尺寸一致。两份 EXE 均验签有效。[签名与节区](build/css-tab-size-pe.log) · [粉绿普通版](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-CssTabSize.exe) · [AutoDebug](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-CssTabSize-AutoDebug.exe)

## 2026-12-08 · Win98 本机排版保留代码制表符

- 在桌面和 Win98 `J0001727` 隔离复现。没有表格的 `<pre>` 也会因字面制表符触发旧版 `tabs=0 / has-tab=1` 整页回退。新版在每条视觉行内推进到下一默认停止点，按所用字号的八个平均字符宽计算，保留原字符和行索引。绘制和命中共用已写入的字符坐标。表格显式停止点优先，窄栏保留折行与后续正文。继续沿用原固定缓冲和停止点数量。作者 `tab-size` 尚未支持。[布局](win32/flow_layout.c) · [绘制](win32/web_scroll.c) · [旧来宾](build/code-tabs-baseline-vm.log)
- 桌面和 Win98 `J0001728` 验证不同级别缩进、行内制表位、窄栏长缩进、代码与表格混排、点击和跨行选区。后退前后正文像素一致，每个样张和链接目标各一次请求。Win98 `J0001729/1730` 的空首格、超限回退和 370 行共享停止点通过，文章解析回归通过。[测试入口](tests/code_tabs_autodebug.py) · [桌面](build/code-tabs-desktop.log) · [来宾](build/code-tabs-final-vm.log) · [普通表格](build/code-tabs-table-vm.log) · [共享长表](build/code-tabs-table-shared-vm.log) · [文章](build/code-tabs-article.log)
- 新版 Win98 `J0001734` 直连 Go Packages `strings`，本机排出 1,284 行，示例命中 x=161，Back 恢复示例位置与正文像素。冻结后选 FreeBSD `getopt(3)` 手册。旧 `J0001733` 触发整页回退，新 `J0001735` 本机排出 492 行，标题后的制表位与 Back 画面通过。[Go 日志](build/code-tabs-go-back-vm.log) · [Go 截图](output/win98-code-tabs-go.png) · [FreeBSD 旧](build/code-tabs-freebsd-old-vm.log) · [FreeBSD 新](build/code-tabs-freebsd-back-vm.log) · [FreeBSD 截图](output/win98-code-tabs-freebsd.png)
- 706 行长文按旧／新／新／旧对照 Win98 `J0001736–1739`。首屏探针为 1,680／1,648／1,651／538 ms，整页探针为 7,032／6,763／7,028／5,488 ms。四轮均通过进度、ETA、锚点、Back 和切页取消。续排期间画面差异限于 3 px 滑块，页尾和目的页正文像素一致。样本不足以判断稳定性能变化。普通版与 AutoDebug `.text` 分别增 1,376 B 和 1,408 B，`.rdata/.data/.bss` 大小一致，签名均有效。峰值内存、交互时延分布和 P3 实机仍待测。[测时与像素](build/code-tabs-abba-pixels.log) · [节区与签名](build/code-tabs-pe.log) · [普通版表格](build/code-tabs-normal-table-desktop.log) · [普通版链接](build/code-tabs-normal-inline-desktop.log) · [粉绿签名 EXE](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-CodeTabs.exe)
- 保存的 Go 原站 CSS 和 Edge 计算结果确认代码块声明 `tab-size:4`、`white-space:pre-wrap`、14 px 等宽字体。当前固定默认停止点能保住正文与交互，但原站缩进过宽。下一批先加作者可继承的制表宽度，验证位置、折行和 Back，再扩大代码字体支持。[原站 CSS](build/code-tabs-go-css-source.log) · [Edge 对照](build/code-tabs-go-css-edge.log)
- Go 原站图片日志确认首轮四图均成功，其中包含上一批修复的 618 B 外链 SVG。后续图像触及图面额度，晚到图片和原站表格几何仍需独立对拍。图片后续先隔离重复静态图标能否共用已解码表面，再比较首屏请求与局部升级，保持现有资源额度。[原站取图日志](build/code-tabs-go-vm.log)

## 2026-12-08 · Win98 绘制带内嵌类样式的 SVG

- SVG 光栅化前编译内嵌样式表。支持独立类选择器和用逗号分隔的类选择器，按呈现属性、同权重类规则的源码顺序、行内样式合并。组和局部 `<use>` 沿用现有继承，色标沿用现有渐变路径。根元素的行内 `enable-background` 由旧元数据入口校验并忽略。每图最多 4 KiB 样式、32 个选择器和 96 条编译后的声明。名称和值保存为原图偏移，只有带类的节点参与匹配。固定表复用原有图像解码区，外部引用、脚本、组合选择器、`@import` 和 `!important` 仍拒绝。[源码](src/svg_image.c) · [图像单测](build/svg-class-image-unit.log)
- 旧 Win98 `J0001724` 在四组回放中只显示两处都改写的参考图。新版 `J0001716` 和桌面四幅 24×24 图逐像素一致，返回阅读页后像素一致，各资源一次 GET。Win98 `J0001722` 直连 Go Packages 的 618 B 原图，记录一份图像响应，绘出 121 个实色像素，返回链接页时像素一致。[旧版](build/svg-class-baseline-back-vm.log) · [新版来宾](build/svg-class-replay-vm.log) · [原图直连](build/svg-class-go-vm.log) · [来宾实屏](output/win98-svg-class-go.png)。SQLite 旧 SVG 的新响应、304 与 gzip 在桌面和 Win98 `J0001726` 均与旧参考像素一致。[旧图来宾回归](build/svg-class-legacy-svg-vm.log)
- 冻结构建后加入 Wikimedia 的 Intel SVG 样本。开发机在 240×95 与 Edge 对拍的平均通道误差为 0.9054/255。保留原始 2,841 B 响应的 Win98 回放 `J0001725` 检测到 729 个类规则指定的蓝色像素，原图与导览页各一次 GET，Back 像素一致。桌面和 Win98 公网尝试都在 TLS 握手超时，公网直连仍待复验。[Edge 对照](build/svg-class-intel-reference.log) · [Win98 回放](build/svg-class-intel-replay-final-vm.log) · [公网来宾](build/svg-class-public-vm.log) · [复测入口](tests/svg_class_style_autodebug.py)
- 706 行长文按旧／新／新／旧跑 Win98 `J0001717–1720`。首屏探针为 500／623／618／571 ms，整页探针为 6,276／6,233／6,117／5,741 ms。进度、ETA、锚点、Back 和切页取消通过，续排期间截图差异仅落在 3 px 滑块，页尾和目的页正文逐像素一致。普通版和 AutoDebug 均验签，`.text` 各增 2,752 B，`.rdata` 各增 96 B，`.data/.bss` 无变化。新旧耗时范围接近，峰值内存和 P3 实机仍待测。[首轮测时](build/svg-class-reader-abba-1.log) · [二](build/svg-class-reader-abba-2.log) · [三](build/svg-class-reader-abba-3.log) · [四](build/svg-class-reader-abba-4.log) · [像素](build/svg-class-reader-pixels.log) · [签名与节区](build/svg-class-pe.log) · [粉绿签名版](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-SvgClassStyle.exe)
- 下一批继续处理 Go Packages 的表格与图片预算。旧来宾 `strings` 和 `strconv` 两页均留下 `tables=4`、`tabs=0` 和 `has-tab=1`，本机流式布局因此回退。开发机保存的两个原站响应各只有一张四行两列表格，字面制表符出现在 `<pre>` 代码块。下一轮分别隔离原表格与代码缩进，确认是哪条发布路径留下无列停止点的制表符，再用不含站点规则的另一种文档验收。[Win98 原站现状](build/fixed-search-go-both-vm.log) · [原始 HTML 盘点](build/svg-class-next-table-source.log)

## 2026-12-08 · Win98 静态 GET 搜索保留隐藏参数

- 普通搜索表单按源码顺序提交关键字、有效的具名隐藏输入和可识别的提交按钮。`type=hidden` 及带 HTML `hidden` 的普通文本字段可保留初始值，空值仍发送。每表单固定参数最多 4 项，编码前合计 256 B。超出容量、带外部表单归属或需要额外行为的字段触发可读回退。隐藏值和惰性模板内容不进入正文。提交仍遵守同源和 CSP。[解析与编码](win32/article.c) · [发布](win32/web_view.c) · [解析回归](build/fixed-search-article.log)
- Win98 旧版 `J0001706` 回放两个原站表单，主体发送 `/search?q=main`，页眉点中后无对话框。新版 `J0001707` 及桌面发送 `/search?q=head&m=`，并对拍空值、禁用子项、模板、实体、具名按钮和参数顺序。Win98 原站 `J0001709` 分别从第 2 行和第 102 行的搜索框打开 `strings` 与 `strconv` 文档，验证 Back 恢复相应位置及取消。文章页触发原生布局回退，表格还需对拍。Win98 `J0001714` 的来源策略回归和桌面普通签名版的 UTF-8 提交回归通过。[旧版](build/go-packages-replay-baseline-vm.log) · [来宾回放](build/fixed-search-replay-vm.log) · [两处原站查询](build/fixed-search-go-both-vm.log) · [原站实屏](output/win98-go-packages-strings.png) · [来源策略](build/fixed-search-policy-vm.log) · [普通版](build/fixed-search-normal-desktop.log)
- 706 行样张在 Win98 `J0001710–1713` 按旧／新／新／旧比较。首屏探针为 513／1,650／529／653 ms，整页为 6,178／6,268／5,699／5,932 ms。四轮通过 ETA、首屏续排、锚点、Back 与切页取消，页尾及目的页正文逐像素相同，续排时差异限于 3 px 滑块。新版有一次慢首屏，目前样本不足以确认稳定回退。普通版代码段增加 1,256 B，AutoDebug 增加 1,224 B，两版静态内存各增 384 B。签名均有效。峰值内存、交互时延分布和 P3 实机待测。[时序](build/fixed-search-reader-abba.log) · [像素](build/fixed-search-reader-pixels.log) · [验签与节区](build/fixed-search-pe.log) · [粉绿签名 EXE](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-FixedSearch.exe)
- 下一批从 Go Packages 原站下载缺失的 618 B 外链图标。桌面和 Win98 `J0001715` 对照四份图标，分别仅改写内部样式表为呈现属性、仅改写根元素的 `enable-background`，两种都仍解码失败，两项合并的等价文件已解码。下一轮验证有限的 SVG 类选择器绘制和根元素的旧式背景提示，再选未参与实现的公网 SVG 验收像素与取图预算。[四组来宾证据](build/fixed-search-svg-class-matrix-vm.log) · [测试入口](tests/svg_class_style_autodebug.py)

## 2026-12-08 · Win98 本机展开响应式页眉搜索

- 页眉内带 `aria-label`、`aria-expanded=false` 与单个 `aria-controls` 的 SVG 图标按钮可发布成阅读操作。目标必须在同一个 `header` 内、ID 唯一、只有一个可识别的 GET 搜索表单，并由作者 `display:none` 隐藏。操作复用 `<details>` 保留的 HTML 和 CSS，在 Win98 本机重新排版并恢复阅读位置。每页最多探测一次，HTML 上限 128 KiB，包含 CSS 的保留额度沿用 256 KiB。表单仍通过既有的来源及提交策略检查。[解析](win32/article.c) · [测试入口](tests/search_form_policy_autodebug.py)
- 桌面和 Win98 SE `J0001698` 验证关闭时搜索框缺席、展开、关闭、重新打开、一次精确的 `/packages?q=sinatra`、Back 恢复展开状态。页面始终只取回一次。原站 `J0001699` 在 1024 px 视口展开 RubyGems 页眉搜索，提交 `sinatra` 后找到 `sinatra-contrib`，Back 后再次打开查询对话框并取消。解析回归覆盖 1280 px 已展开布局、实体编码重复 ID、不同页眉、隐藏祖先及前后原生折叠的动作序号。桌面及 Win98 `J0001704` 重跑表单来源、CSP 交集和跨源零请求。普通签名版在桌面复验原有导航面板和 Back。[样张](build/header-search-fixture-vm.log) · [原站](build/header-search-ruby-vm.log) · [来宾实屏](output/win98-rubygems-header-search.png) · [解析](build/header-search-article-final.log) · [来源策略](build/header-search-policy-vm.log) · [普通版](build/header-search-native-nav-desktop.log)
- 同一 706 行样张按旧／新／新／旧跑 Win98 `J0001700–1703`。首屏探针为 1,664／1,700／528／513 ms，整页探针为 6,533／6,053／5,588／5,407 ms。四轮均通过进度、ETA、锚点、Back 和切页取消。阅读区差异限于续排中的 3 px 滑块，页尾和目的页正文逐像素一致。每版各有一次慢首屏，样本量不足以判断稳定耗时变化。两版签名均有效，普通版和 AutoDebug 的 `.text` 各增加 4,800 B，`.rdata` 各增加 32 B，`.data/.bss` 尺寸相同。峰值内存、交互时延分布与 P3 实机待测。[测时](build/header-search-reader-abba.log) · [像素](build/header-search-reader-pixels.log) · [签名和节区](build/header-search-pe.log) · [粉绿签名版](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-HeaderSearch.exe)
- 冻结签名构建后选 Go Packages 为下一批陌生页面。Win98 `J0001705` 取得 34,337 B HTML，首页正文和搜索提示可读，点击首个搜索字段后未出现查询对话框。保存源码显示页眉表单带一个具名 `hidden` 字段，主体表单只有一个普通关键字字段及提交按钮，两处提示文字相同。下一轮先用不同标记区分两处实际命中，再独立核对具名隐藏字段与原站查询返回。来宾同时留下 SVG 解码和取图额度线索，分别定位。[原站基线](build/go-packages-search-origin-vm.log) · [测试动作](tests/auto-debug/go-packages-search-origin.tbs)

## 2026-12-08 · 响应式页眉搜索的受控失败基线

- `tests/search_form_policy_autodebug.py --collapsed` 新增无脚本样张。SVG 图标按钮使用 `aria-label`、`aria-expanded` 和 `aria-controls`，按钮与搜索区域分属页眉内的不同包装。样张设置 1200 px 起显示表单，并用独立的隐藏文字核对作者 CSS 已生效。
- 桌面和 Win98 SE `J0001697` 使用同一 `FormPolicy` 签名构建。两者均显示正文并隐藏搜索框，在第 8 行点击 `Open package search` 时失败，搜索标签未发布，服务端仅收到一次 `/directory`。待实现声明式展开、关闭、同源 GET 和 Back 后复跑。浏览器二进制无改动，当前样张用于定位缺口。[测试入口](tests/search_form_policy_autodebug.py) · [桌面](build/search-policy-collapsed-baseline-desktop.log) · [来宾](build/search-policy-collapsed-baseline-vm.log)

## 2026-12-08 · Win98 静态搜索的惰性模板与提交来源

- 普通静态 GET 搜索接受显式 UTF-8。前瞻在原 8 KiB 与 64 个标记额度内跳过闭合的惰性模板，模板内控件不参加提交。含原始文本等不确定边界的表单保留阅读状态。每份 CSP 的有效 `form-action` 都必须允许 `'self'` 才启用有该指令的表单。提交和重定向均约束在同一协议、主机和端口，直接由本机取回结果。历史重载保留该约束。[解析](win32/article.c) · [传输策略](win32/web.c) · [历史入口](win32/timebridge_win32.c)
- Win98 SE `J0001686` 和桌面验证同源 302、另一端口收到零请求、两份策略取交集、`sandbox`、只允许其他来源的回退，以及 Back 和取消。Win98 `J0001687–1688` 复验分类和独立搜索，包括 80 个前置链接。普通签名版在桌面通过中文查询及跨源表单回退。[Win98 策略](build/search-policy-fixture-final-vm.log) · [桌面策略](build/search-policy-fixture-final-desktop.log) · [分类](build/search-policy-choice-vm.log) · [独立搜索](build/search-policy-reader-vm.log) · [普通版](build/search-policy-home-desktop.log)
- RubyGems 原站 `J0001684–1685` 可读搜索结果。其页眉搜索的祖先盒在 1024 px 视口被作者 CSS 隐藏，需要页面交互展开。Win98 `J0001691` 和桌面回放原站保存的表单源码，放在可见容器内，核对只发送一次 `/search?query=sinatra`，并通过 Back 和取消。原站页眉展开和原站查询提交仍待验收。[原站日志](build/search-policy-ruby-vm.log) · [原站画面](build/search-policy-ruby-failure.png) · [Win98 表单回放](build/search-policy-replay-vm.log) · [桌面表单回放](build/search-policy-replay-desktop.log) · [测试入口](tests/search_form_policy_autodebug.py)
- 普通版相对 `NamedSubmit` 增 1,312 B 代码、64 B 只读数据和 320 B 静态内存。普通版和 AutoDebug 验签均有效。进程峰值、搜索密集页耗时和 Pentium III 实机性能待测。[解析回归](build/search-policy-article-final.log) · [签名及节区](build/search-policy-pe.log) · [粉绿签名版](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-FormPolicy.exe)
- 对同一个 706 行样张在 Win98 `J0001693–1696` 按旧／新／新／旧比较。首屏探针 533／501／548／608 ms，整页探针 5,483／5,835／5,663／5,448 ms。四轮均通过进度、ETA、锚点、Back 和切页取消。页尾及目的页正文逐像素一致，续排中差异限于 3 px 滑块。最初两帧偶尔显示相同的 ETA，回归新增 15% 中间截图，核对三个采样中有变化且完成后清空。各版仅两轮，整页测时在本次新版两轮略高，尚需更多对照。[首屏与续排回归](build/search-policy-reader-abba.log)
- 下一轮从 RubyGems 页眉响应式折叠入手，先在受控页面复现按钮、目标区域与不同视口的关系，再验证声明式展开在 Win98 的布局、命中和资源策略。

## 2026-12-08 · Win98 搜索按钮及结果页重查

- 有界静态 GET 表单支持一个有显式值的具名提交按钮，按源码顺序发送搜索词和按钮名值。`input type=submit` 与搜索框共用同一动作和原生输入对话框。最多四个经来源和文档策略检查的搜索动作，在原有标记遍历中先占用 64 个目标槽位。目标用满时，低优先级链接会更早失去点击绑定。前瞻仍限 8 KiB 与 64 个标记。[解析与编码](win32/article.c) · [发布](win32/web_view.c)
- Win98 SE `J0001675` 在 Arch 手册首页无法提交，加入具名按钮后 `J0001676` 可打开 `ls(1)`，结果页搜索因前面的链接占满目标槽而失败。最终签名版 `J0001678` 在原站完成首页搜索 `ls`、从结果页再次搜索 `cat`、两次 Back 与取消。公网用例完成后回传晚于旧测试等待上限，恢复原任务的协调连接后收到了 `exit=0` 和结果截图。Arch 用例的回传等待调整为 150 秒。[旧版基线](build/named-submit-baseline-vm.log) · [结果页复现](build/named-submit-arch-vm.log) · [最终来宾证据](build/named-submit-arch-verified-vm.log) · [手册截图](output/win98-arch-manual-search.png)
- 桌面和 Win98 SE `J0001677` 的样张验证按钮在字段前后两种顺序、准确 GET 参数、取消、两次 Back，以及 80 个普通链接之后仍可点搜索按钮。该样张在只实现具名按钮、未调整目标槽分配的旧构建中失败。普通签名版通过既有中文 GET 和 Back。Win98 `J0001683` 复验 PostgreSQL 原站正文搜索、Back 与取消通过。[PostgreSQL 复验](build/named-submit-postgres-vm.log) 普通签名版代码段相对 `ReaderSearch` 增 1,440 B，`.bss` 增 672 B，`.data` 和 `.rdata` 大小相同。两版 Authenticode 均有效。峰值内存和实机性能待测。[旧版压力回归](build/named-submit-pressure-baseline.log) · [桌面](build/named-submit-pressure-desktop.log) · [来宾](build/named-submit-fixture-vm.log) · [普通版桌面](build/named-submit-home-final-desktop.log) · [签名及节区](build/named-submit-pe.log) · [回归入口](tests/reader_search_autodebug.py) · [粉绿签名版](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-NamedSubmit.exe)
- Win98 `J0001679–1682` 对同一个 706 行样张按旧／新／新／旧测量。首屏探针 1,664／541／514／509 ms，整页探针 5,248／4,886／5,409／4,963 ms。四轮均通过进度、ETA、锚点、Back 和切页取消。续排差异限于 3 px 滑块，页尾和目的页正文像素一致。样本不足以判断稳定的耗时变化，搜索密集页耗时仍待测。[读页对照](build/named-submit-reader-abba.log)
- 下一批选择 RubyGems 原站。搜索表单带惰性自动补全模板，响应指定 `form-action`。先回归原站和受控样张，再处理惰性模板与同源提交授权的组合，保留跨源和受限策略的回退。

## 2026-12-08 · Win98 普通网页的独立 GET 搜索框

- 静态阅读页可发布最多四个独立搜索入口，每个表单限一个 `type=search` 或名为 `q` 的文本框及至多一个无名提交按钮。点击正文中可见的初始值或提示文字后，使用原生输入对话框和常规导航。解析前瞻限 8 KiB 与 64 个标签或注释，允许闭合的 HTML 注释，普通标签扫描路径沿用原实现。同源和页面策略检查在发布时执行。复杂表单、POST、额外字段和无可见标签的搜索框沿用静态正文。[解析](win32/article.c) · [导航](win32/web_view.c) · [对话框](win32/search_panel.c)
- Win98 SE `J0001669` 与桌面样张均核对两个独立动作、GET 编码、取消、结果页再次提交和两次 Back。Win98 `J0001670` 直连 PostgreSQL 搜索页，在正文提交 `jsonb`，确认结果页含关键字且空查询提示消失，返回后恢复空查询提示并可取消。原站测试覆盖正文一次提交和取消，同名页眉输入及原站结果页再次提交仍待分别验收。原生对话框外观需要实屏验证。解析回归覆盖注释、带引号的结束符和 8 KiB 边界，普通签名版通过原有中文 GET、Back 与跨源表单拒绝回归。[来宾样张](build/reader-search-bounds-fixture-vm.log) · [桌面样张](build/reader-search-fixture-final-desktop.log) · [原站](build/reader-search-bounds-public-vm.log) · [解析](build/reader-search-article-final.log) · [普通版桌面](build/reader-search-home-final-desktop.log) · [回归入口](tests/reader_search_autodebug.py)
- 同一 706 行来宾样张 `J0001671–1674` 按旧／新／新／旧对照。首屏探针 1,649／530／502／524 ms，整页探针 5,256／4,819／4,738／4,705 ms。四轮通过进度、ETA、锚点、后退及切页取消。续排截图差异局限于 3 px 滑块，页尾及目的页正文裁区逐像素一致。样本覆盖普通长文的回归，搜索密集页耗时与进程峰值待测。普通版 `.text` 增 6,912 B，`.rdata` 增 192 B，`.bss` 增 736 B。普通版与 AutoDebug 均验签有效。P3 实测待补。[来宾对照](build/reader-search-reader-abba.log) · [签名和节区](build/reader-search-pe.log) · [粉绿签名版](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-ReaderSearch.exe)
- 下一批用另一种未适配的原站文档搜索页验收页眉与结果页查询，优先确认空搜索框、可见提交按钮及同页多个入口的通用表现，再根据测得缺口改动。继续保留静态回退、现有容量和阅读基线。

## 2026-12-08 · Win98 搜索面板提交分类和关键字

- 本机搜索面板接受一组单选下拉框和一个关键字输入框，最多 8 个带显式值的选项。复用基础选项扫描、原生控件和原有的 GET 编码，按表单源码顺序发送分类、隐藏参数和关键字。专用搜索页按通用路径和表单结构识别，动作限同源。含显式 `form-action`、`sandbox` 等限制的策略走正文回退，Logo 请求继续遵守图片来源限制。普通搜索面板后退重建为源文档的默认状态。[解析](win32/article.c) · [控件](win32/search_panel.c) · [路由与策略](win32/web.c)
- Win98 SE 直连 SQLite，分别提交文档搜索 `sqlite3_prepare_v2` 和变更日志搜索 `FTS5`。结果正文通过探针，返回可再次操作分类和关键字。受控样张在桌面及 Win98 `J0001659` 核对两次实际 GET、参数顺序、编码和第二份 CSP 的只读回退。现代 Windows 的普通签名版复验原有面板的中文 GET 和 Back。来宾合成截图能检查 Logo 和结果正文，原生输入控件的外观待实屏验收。[原站](build/search-choice-public-final-vm.log) · [受控样张](build/search-choice-fixture-vm.log) · [搜索结果截图](output/win98-sqlite-search-results.png) · [回归入口](tests/search_choice_autodebug.py)
- 同一 706 行来宾样张 `J0001660–1663` 按旧／新／新／旧对照。首屏探针 552／512／517／1,661 ms，整页探针 4,897／4,802／4,862／5,253 ms。四轮均过进度、ETA、后退及切页取消。续排中的像素差异落在 3 px 滚动滑块区，整页完成和目的页像素一致。普通版代码段增加 1,696 B，`.rdata` 增 64 B，`.bss` 增 2,048 B。普通版和 AutoDebug 验签有效，进程峰值、搜索面板交互耗时分布与 P3 实机性能待测。[测时与像素](build/search-choice-reader-abba.log) · [签名与节区](build/search-choice-pe.log) · [粉绿签名版](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-SearchChoice.exe)
- 下一批选 PostgreSQL 搜索页验收页面内独立表单。它同时包含站点页眉搜索、主题按钮表单和正文搜索。后续以这些表单各自的文档位置和动作验证支持边界，并检查搜索结果页能否继续发起查询。[下一批原站基线](build/postgresql-search-next-vm.log)

## 2026-12-08 · Win98 读取网页文本框的初始值和提示

- 普通阅读页面显示 `text`、`search` 和省略 `type` 的输入框初始值。值为空时显示 `placeholder`。复用选项文字的实体、空白、字体和行布局处理，每个字段最多读取 8 KiB 值或提示并输出 512 B，沿用整页正文预算。隐藏控件和密码框不发布内容。字段文字可读、可选，通用表单编辑和提交待做。[实现](win32/article.c) · [解析回归](build/text-fields-article.log)
- Win98 SE `J0001650` 直连 W3C WAI 表单说明页，旧版遗漏演示表单的提示。新版 `J0001652` 显示搜索框和邮箱示例的提示，跳转后 Back 的正文截图逐像素一致。受控样张在桌面和 Win98 `J0001651` 通过实体、初始值优先、空值回退、隐藏字段、链接及 Back 核对，页面和目标各请求一次。桌面普通签名版通过已有搜索面板的 Enter、点击提交和 Back 测试。[来宾原站](build/text-fields-origin-vm.log) · [旧版原站](build/text-fields-origin-baseline-vm.log) · [来宾样张](build/text-fields-fixture-vm.log) · [原站截图](output/win98-wai-text-fields.png) · [回归入口](tests/text_fields_autodebug.py)
- 同一 706 行样张在 Win98 SE `J0001653–1656` 按旧／新／新／旧对照。首屏探针分别为 1,659／1,638／553／1,707 ms，整页探针为 5,266／5,268／4,953／5,254 ms。四轮均通过进度、ETA、后退和切页取消。续排中的像素差异局限于 3 px 滚动滑块所在区域，整页完成和目的页逐像素一致。这四轮未能确定稳定的耗时变化。普通版和 AutoDebug 均验签有效，代码段各增 768 B，静态数据段大小一致。字段密集页的耗时、进程峰值内存和 P3 实机待测。[测时与像素](build/text-fields-reader-abba.log) · [签名和节区](build/text-fields-pe.log) · [粉绿签名版](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-TextFields.exe)

- 下一批选 SQLite 文档搜索，覆盖同一个 GET 表单中同时存在的搜索类型与关键字。来宾 `J0001657` 已打开原站并保存页面基线。后续核对收到的表单结构、当前可交互控件与提交请求，并用受控的同结构样张回归参数和 Back。 [原站基线](build/sqlite-search-next-vm.log)

## 2026-12-08 · 滚轮与 Page Down 连续跨段

- 旧版第一次从正文控件按 Page Down 跨段后，焦点回到主窗口。主窗口只做段内滚动，第二次到段尾无法继续。现在切换前保留主窗口焦点，主窗口与正文控件共用续读入口。按住 Page Down 的重复消息可在段内滚动，跨段仍需一次新的按键。[旧版复现](build/reading-input-baseline-page_down-desktop.log) · [实现](win32/timebridge_win32.c)
- 现代 Windows 和 Win98 SE `J0001645/1646` 在 560 段样本通过滚轮与 Page Down 的窗口消息回归。两种方式各跨过两处段尾，Back 两次的正文区域逐像素一致，HTML 和 CSS 各一次 GET。Page Down 另测段尾和加载期的按键重复。来宾 `J0001647` 复验修订版从页首开始，`J0001648` 复验 Project Gutenberg 原站读至末段和 Back。实际鼠标及键盘设备输入仍待人工复测。[回归入口](tests/reading_windows_autodebug.py) · [Page Down](build/reading-input-page_down-vm.log) · [滚轮](build/reading-input-wheel_down-vm.log) · [修订版](build/reading-input-changed-vm.log) · [原站](build/reading-input-origin-vm.log)
- 普通版与 AutoDebug 均验签通过。普通版相对 ReadingRevision 的代码段增加 192 B，`.data`、`.rdata`、`.bss` 大小相同。耗时变化、进程峰值内存及 Pentium III 实机性能待测。[签名及节区](build/reading-input-pe.log) · [粉绿签名版](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-ReadingInput.exe)

## 2026-12-08 · 长文原站续读与更新后的历史位置

- 原缓冲和快照均已替换时，历史导航重新下载修订版。旧版虽拒绝使用旧源码偏移，仍把旧段的第 156 行设为新版起点。修复后首屏从新版页首显示，并把失效的段落偏移、响应指纹及滚动位置从当前历史项清除。新版仍可续读和后退。现代 Windows 和 Win98 SE `J0001641` 均通过，原文与修订版合计两次文档 GET。[旧版复现](build/reading-revision-baseline-desktop.log) · [现代 Windows](build/reading-revision-desktop.log) · [Win98 SE](build/reading-revision-vm.log)
- Win98 SE `J0001640` 与 `J0001643` 直连首次用于本功能的 Project Gutenberg《The Yellow Wallpaper》原站。首段首屏发布 29 行，续排到 757 行。向下续读后到达小说末段，后退恢复原段页尾，正文区像素一致。站点沿用通用 HTML/CSS 路径。[原站复测](build/reading-revision-gutenberg-vm.log) · [回归入口](tests/reading_windows_autodebug.py)
- `J0001642` 复验原样本分三段继续阅读，两次后退像素一致，HTML 和 CSS 各请求一次。粉绿普通版与 AutoDebug 验签有效。普通版相对 ReadingWindows 的 `.text` 减少 224 B，`.data`、`.rdata`、`.bss` 大小相同。较长公网样本、真实滚轮及 Page Down 的独立输入验收、重复用时对照、进程峰值和 P3 实机待测。复杂布局与特长单段仍受原有边界约束。[三段回归](build/reading-revision-stable-vm.log) · [签名和节区](build/reading-revision-pe.log) · [粉绿 EXE](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-ReadingRevision.exe)

## 2026-12-08 · 普通长文的分段续读

- 当可保留源响应的 UTF-8 HTML 接近 28,000 B 预算时，解析器可在带可见文字的普通段落或标题前留下源码偏移。到段底再向下滚动，工作线程复用当前 HTML 和样式，从该偏移发布下一段的首屏并继续排版。历史记录保存源码偏移、响应指纹和段内滚动位置。正在排版或已到末段时沿用普通滚动路径。带复杂祖先的布局和缺少可用边界的特长段落仍走预览回退。每段保留固定预算并重新扫描源文档。[解析](win32/article.c) · [导航](win32/web_view.c) · [滚动](win32/web_scroll.c)
- 解析回归逐段验证 620 个段落的内容与顺序、字号、容器宽度和无效偏移。现代 Windows 和 Win98 SE `J0001637` 的 560 段样本通过两次滚动续读，三段只各用一次 HTML 和 CSS GET，两次 Back 均恢复原视口像素。来宾三段首次布局各发布 36 行，其余行由定时器续排。`J0001638/1639` 另过预览外锚点与 CSS 复用、双栏滚动和取消。[解析回归](build/reading-windows-article.log) · [来宾续读](build/reading-windows-vm.log) · [桌面续读](build/reading-windows-desktop.log) · [来宾锚点](build/reading-windows-late-fragment-vm.log) · [来宾双栏](build/reading-windows-lane-vm.log)
- 粉绿普通版和 AutoDebug 验签有效。相对 LateSection 普通版 `.text` +3,048 B、`.bss` +672 B，正文、原始响应和样式缓冲仍用原预算。两次来宾续读从脚本滚动到首屏观察均约 550 ms，含脚本消息轮询。较长公网样本、源版本变化后的历史恢复、滚轮和 Page Down 的独立输入对照、进程峰值和 P3 实机待测。[签名和节区](build/reading-windows-pe.log) · [粉绿版](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-ReadingWindows.exe) · [回归入口](tests/reading_windows_autodebug.py)

## 2026-12-08 · 从页内链接打开长文预览之后的普通章节

- 解析器在正文预算耗尽后，仍可为已经登记的页内链接识别可见普通块 ID。候选目标共用原来的片段键、标记、引用与 URL 配额。绝对或相对的同文档别名沿用原有判定。点击时在工作线程复用仍属于该文档的原始 HTML 和本轮已验证样式。历史快照保留源文档标识，源缓冲已被其他页面接管时按目标 URL 重新获取正文。[解析](win32/article.c) · [本机导航](win32/web_view.c)
- 现代 Windows 与 Win98 SE `J0001631/1632` 通过直达、正文点击、编码片段、隐藏重复 ID、Back 及再次点击。带 47 px 作者内边距的样本每轮只有一次 HTML 和一次 CSS GET。来宾从 `top=1` 点击后返回同一视口坐标，返回原处及重复打开附录的正文区分别逐像素一致。`J0001635` 打开无关文档再回退，历史快照显示原文，再次点击时正确重新获取原 HTML 和 CSS。[基础来宾](build/late-section-vm.log) · [复用来宾](build/late-section-reuse-vm.log) · [替换来宾](build/late-section-eviction-vm.log) · [桌面复用](build/late-section-reuse-desktop.log)
- `J0001633/1634/1636` 通过既有锚点、片段重定向、预览外直达、双栏滚动、续排、后退及切页取消。粉绿普通版相对 LateArrival `.text` 增加 1,376 B，`.bss` 增加 32 B。普通版与 AutoDebug 都通过签名验证。本轮复用样本两次点击到探针可见均约 330 ms，计入虚拟机脚本轮询。首屏和整页耗时的重复对照、峰值内存和 P3 实机性能待测。[文章解析](build/late-section-final-article.log) · [既有锚点](build/late-section-existing-anchor-vm.log) · [双栏](build/late-section-lanes-vm.log) · [签名和节区](build/late-section-pe.log)
- 连续滚动进入后续范围和复杂块内的深锚点仍待实现。下一批为普通长文与真实陌生文档验证分段边界、跨段滚动和 Back。当前范围重新解析原始文档，图片继续走既有资源流程。[回归入口](tests/late_fragment_autodebug.py) · [粉绿版](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-LateSection.exe)

## 2026-12-08 · 直达长文预览之后的普通章节

- 导航到带片段的网址时，文章解析在固定 28,000 B 预览之后仍识别可见的普通块 ID。命中后复用原正文和布局记录，将普通祖先盒压紧并保留原样式匹配状态。隐藏目标继续忽略，空目标到文档末尾时回退到原预览。已在预览内找到的锚点沿用原路径。祖先含表格、复杂布局和折叠控件等结构时保留原预览。[解析实现](win32/article.c) · [解析回归](build/late-range-article.log)
- 签名粉绿 AutoDebug 在现代 Windows 和 Win98 SE `J0001628` 通过从来源页打开带片段的网址，首屏直接显示超出预算的附录，Back 返回来源页。来源和长文各一次 GET。Win98 `J0001629–1630` 的预算内深锚点、重定向片段、双栏续排、滚动位置、Back 和取消也通过。[桌面](build/late-arrival-direct-desktop.log) · [来宾直达](build/late-arrival-direct-vm.log) · [原锚点](build/late-arrival-existing-fragments-vm.log) · [双栏](build/late-arrival-lanes-vm.log)
- 相对 LaneSlices，粉绿普通版 `.text` 增加 2,048 B，`.data`、`.rdata` 和 `.bss` 大小相同。复用原 28,000 B 文本预算。首屏和整页用时的同条件对照、峰值内存和 P3 实机性能待测。下一步是同页点击后的源响应与样式复用、返回原位置，再扩展连续分段阅读与陌生原站样本。[节区与签名](build/late-arrival-pe.log) · [粉绿版](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-LateArrival.exe) · [AutoDebug](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-LateArrival-AutoDebug.exe)

## 2026-12-08 · 长文预览外的锚点基线

- 使用已验签的粉绿 LaneSlices AutoDebug 在 Win98 SE 两次复现。目标章节位于 28,000 B 正文预览预算之外。带 `#appendix` 的网址打开后仍显示页首，点击页首可见的同页「Go to appendix」链接也仍在页首。两个入口各发一次文档 GET。[来宾复测](build/late-fragment-baseline-vm.log)
- [自动回归](tests/late_fragment_autodebug.py) 提供旧版复现模式。修复验收要求两个入口都显示附录，点击后的 Back 恢复到链接，页内操作复用已下载的响应。当前交付为基线和测试，附录发布与长文连续阅读待实现。

## 2026-12-08 · 长双栏剩余测量分批续排

- 首屏发布后，将两栏剩余的测量结果追加到原行表。每次定时器回调以 3,072 个原生文本单位、16 个测量块或 8 ms 为交还界面的检查点。测量块在硬换行处分割，检查发生在块结束时，单个长硬行可能超过时间目标。进度按实际已测位置更新。已发布的坐标和槽位保持稳定，两栏都完成后重排索引并一次提交。[布局源码](win32/flow_layout.c)
- Win98 SE 上，`argparse` 每次打开均记录八次续排让步，从 63 行首屏继续到 965 行。`shlex` 同样通过目录、锚点、导航和后退。图文双栏在 Win98 SE 和现代 Windows 通过正反栏序、跨行选区、图片、页脚与 Back。Win98 SE 新旧版的六张正文截图逐像素一致。[argparse](build/lane-slices-argparse-vm.log) · [shlex](build/lane-slices-shlex-vm.log) · [图文](build/lane-slices-pictures-vm.log) · [像素对照](build/lane-slices-pixel-compare.log)
- 专项脚本在测量进行中滚到第 2 行，确认 79 行首屏到 1,210 行的完成快照中，同一段文字的视口坐标一致。待排锚点能在点击时完成布局并跳转，Back 返回原处。另一用例在续排中切页，目标页可交互且旧页内容已清除。Win98 SE 的单栏进度、ETA、跳转和取消回归也通过。[双栏互动来宾](build/lane-slices-scroll-vm.log) · [双栏互动桌面](build/lane-slices-interaction-desktop.log) · [单栏来宾](build/lane-slices-single-vm.log) · [回归入口](tests/lane_first_paint_autodebug.py)
- 粉绿普通版与 AutoDebug 均验签有效。普通版 `.text` 减少 288 B，`.bss` 保持原大小。双栏最终合并和点击深锚点仍是同步操作。整页耗时、进程峰值和 P3 实机性能待测。下一批验证陌生原站长页，推进 28,000 B 预算外的正文和锚点发布。[PE 对照](build/lane-slices-pe.log) · [签名普通版](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-LaneSlices.exe) · [AutoDebug](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-LaneSlices-AutoDebug.exe)

## 2026-12-08 · 续排直接复用已测双栏行

- 两栏分别保存测量游标、边距游标和图片索引。首屏只发布可见部分，同时在原行表保留额外测量的行。续排临时把第二栏的已测行移到同一行表尾部，从第一个未测硬行继续测量第一栏，再接回第二栏。原行数和图片配额继续约束整个过程。[源码](win32/flow_layout.c)
- Win98 SE 的 `argparse` 和 `shlex` 保存页分别复用 58、41 行。`argparse` 首屏仍发布 63 行，完整预览仍为 965 行。两页的续排前后几何摘要一致，目录、章节锚点、外链和后退回归通过。[argparse](build/lane-reuse-argparse-vm.log) · [shlex](build/lane-reuse-shlex-vm.log)
- 双栏图文样张在 Win98 SE 和现代 Windows 通过正常列序、反向列序、跨行选区、页脚、链接和 Back。每个样张的首屏和续排各有两张图片，分别检查两栏首屏图片和两个样张各自的尾部图片。来宾首屏发布 75 行，复用 89 行，预览共 917 行。旧版与新版的六张正文截图逐像素一致，每个资产均请求一次。来宾单栏的进度、ETA、远端锚点、返回和取消回归也已通过。[图文来宾](build/lane-reuse-pictures-vm.log) · [图文桌面](build/lane-reuse-pictures-desktop.log) · [旧版来宾](build/lane-reuse-pictures-baseline-vm.log) · [像素对拍](build/lane-reuse-pixel-compare.log) · [单栏来宾](build/lane-reuse-single-vm.log) · [回归入口](tests/lane_first_paint_autodebug.py)
- 粉绿普通版和 AutoDebug 版验签 `Valid`。相对上一版，普通版 `.text` 增加 1,856 B，`.bss` 增加 64 B。双栏组的余下测量目前在一次续排调用内完成。整页延迟、进程内存峰值和 P3 性能待测。后续要验证陌生原站的长图文双栏、按时限切分续排，以及 28,000 B 预算外的正文和锚点发布。[PE 对照](build/lane-reuse-pe.log) · [签名普通版](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-LaneReuse.exe) · [AutoDebug](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-LaneReuse-AutoDebug.exe)

## 2026-12-08 · 长双栏首屏先发布两栏的可见行

- Win98 本机对符合条件的自然高度、顶部对齐双栏，先按硬换行测量两栏各自的开头，只发布两栏均已具备确定坐标的可见范围。CSS `order` 改变视觉顺序时仍按源码顺序存索引。跨两段的字符查询分别检查已发布范围，未测区的页内跳转可以完成布局后再定位。首屏复用现有行表、视觉槽与字形坐标区。定高、垂直居中、嵌套轴、卡片拉伸以及带表格停靠点的分组沿用完整排版路径。[源码](win32/flow_layout.c)
- `argparse` 保存页在同一视口和缓存条件下按旧／新／新／旧运行。窗口显示前发布行数为 948／63／63／948，布局计时为 21／0／5／23 ms。0 ms 表示低于该次计时粒度。测试断言首屏时仍有待排内容，随后完成 965 行。AutoDebug 逐视觉区间比较续排前后的行边界、字形坐标、宽度、图像占位和命中几何摘要，对拍一致。[旧一](build/lane-first-paint-abba-1.log) · [新一](build/lane-first-paint-abba-2.log) · [新二](build/lane-first-paint-abba-3.log) · [旧二](build/lane-first-paint-abba-4.log) · [回归入口](tests/python_long_sidebar_autodebug.py)
- Win98 SE 对 `argparse` 和 `shlex` 保存页通过目录、章节锚点、外链、返回位置和 Back 正文像素对拍，资源请求数符合预期。另用两栏都很长且字号不等的样张覆盖正常和反向视觉顺序，首屏发布 73 行，续排达到 910 行。来宾和现代 Windows 均通过几何摘要、跨行拖选、栏下页脚、链接点击和 Back 像素验证。来宾原有单栏长文还通过后台进度、ETA、远端锚点和取消回归。[argparse](build/lane-first-paint-final-argparse-full-vm.log) · [shlex](build/lane-first-paint-shlex-vm.log) · [双栏来宾](build/lane-first-paint-two-lanes-vm.log) · [双栏桌面](build/lane-first-paint-two-lanes-desktop.log) · [单栏来宾](build/lane-first-paint-single-vm.log) · [双栏回归入口](tests/lane_first_paint_autodebug.py)
- 粉绿普通版和 AutoDebug 版均验签 `Valid`。普通版 `.text` 增 3,520 B，`.bss` 增 32 B，固定行数、图面与请求配额保持原值。续排会重测首屏前缀，并在同一次续排调用里完成这个独立双栏组。整页及交互耗时的稳定对照、进程峰值内存与 P3 实机性能待测。补跑的桌面 Flex 按钮填色测试在旧、新版相同断言超时，仍待排查。[PE 对照](build/lane-first-paint-pe.log) · [旧版按钮回归](build/lane-first-paint-flex-links-baseline-desktop.log) · [新版按钮回归](build/lane-first-paint-flex-links-desktop.log) · [签名版](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-LaneFirstPaint.exe) · [AutoDebug](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-LaneFirstPaint-AutoDebug.exe)
- 下一轮用另一类陌生长文测试两栏图文混排与续排切片，再推进固定 28,000 B 正文预算下的后续内容与预览外锚点分段发布。原站直连与保存响应各自记录。视频和动态页面的验收项沿用现有阶段范围。

## 2026-12-08 · 长双栏首屏发布时机诊断

- AutoDebug 增加仅用于诊断的 `flow-band` / `flow-first` 事件，记录布局源组及首次流布局返回状态，不改变普通发行版。最终 Win98 SE 任务 `J0001600` 对 `argparse` 保存响应显示：窗口显示前首次布局返回 `result=1, pending=1`，已发布 948 行；137 个 flow band、27,838 个显示字节，首轮同步测量 25 ms。之后脚本稍晚执行的 `layout-probe` 才看到 965 行、`pending=0`，因此此前仅凭该探针判断“首屏前整页完成”不成立。[来宾 DEBUG.LOG](build/auto-debug-vm-acceptance/win98-vm/J0001600-c513c007432b95072c0ed6c37c7fad93/result/DEBUG.LOG) · [结果](build/auto-debug-vm-acceptance/win98-vm/J0001600-c513c007432b95072c0ed6c37c7fad93/result/RESULT.TXT) · [普通诊断构建](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-FirstPaintTrace.exe) · [AutoDebug 构建](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-FirstPaintTrace-AutoDebug.exe)
- [长文测量回归](tests/python_long_sidebar_autodebug.py) 的 `--measure candidate` 现在检查首次布局必须以 `pending=1` 返回。最终源码复跑通过，输出 `rows=948 elapsed=25ms`。这验证了首屏布局返回时仍有后台工作，但双栏几何在首轮同步测量了接近全部页面行；25 ms 仅为本次虚拟机样本，不代表 P3 性能。普通版与 AutoDebug 构建均验签 `Valid`。
- 同一 AutoDebug 构建的完整 Win98 SE 保存页回归 `J0001601` 通过：左侧目录、章节片段点击、目录页跳转、两次 Back 和正文像素对拍均通过；受控页面、四份 CSS、Logo 与目录目标请求次数符合预期。[来宾 DEBUG.LOG](build/auto-debug-vm-acceptance/win98-vm/J0001601-6f633ec74c2a3a1344d786efe08aaac4/result/DEBUG.LOG) · [结果](build/auto-debug-vm-acceptance/win98-vm/J0001601-6f633ec74c2a3a1344d786efe08aaac4/result/RESULT.TXT)
- 后续优先降低双栏首次发布前的测量量，同时保留两栏坐标、链接命中、选区和 Back；用 `argparse`、`shlex` 和另一个不同结构的长双栏陌生页面验证，并在 28,000 B 固定正文预算下继续设计后续正文与预览外锚点的分段发布。未测 P3 实机性能或进程峰值内存。

## 2026-12-07 · 长文预览保留源文件后部的目录

- 在受支持的顶层横向 Flex 路径中，本机解析器可为长主栏之后的直属导航地标预留 2,048 B。主栏用完自己的额度后，关闭已打开的解析帧，继续处理同父的目录。扫描至多 512 KiB，每页只探测一次。采用既有的 28,000 B 文本空间、标记和 URL 存储。主栏活动时预留 32 个链接标记，前 8 个可解析的目录外链优先进入既有 URL 池。短页、隐去的目录、不相邻目录和会影响全页策略或折叠区序号的结构使用原路径。[最终解析回归](build/argparse-rail-unit-final.log)
- 最终源码的解析回归通过。Win98 SE `J0001589` 直连 Python 文档源站，在 341,222 B 响应上发布 27,882 B 阅读文本；左侧目录与章节链接可用，跳转目录页后两次 Back 与跳转前正文逐像素一致。[最终解析回归](build/argparse-rail-unit-final.log) · [最终原站来宾记录](build/argparse-rail-origin-final-vm.log) · [回归入口](tests/python_long_sidebar_autodebug.py)
- 最终粉绿 EXE 对本地保存页的目录、页内锚点、长文链接与 Back 回放通过；最终 EXE 的 GitHub 保存响应回放也通过，但这不等于 GitHub 公网 CSS／图片验收。最终 `shlex` 保存页回放通过；本轮 `shlex` 原站复测两次遭遇 HTTPS 等待超时，不能计为最终源码原站通过。[长文保存页](build/argparse-rail-ordered-runs-vm.log) · [GitHub 保存响应](build/argparse-rail-github-regression-vm.log) · [shlex 保存页](build/argparse-rail-shlex-final-replay-vm.log) · [shlex 原站超时 1](build/argparse-rail-shlex-origin-final-vm.log) · [超时 2](build/argparse-rail-shlex-origin-final-retry-vm.log)
- 同一份保存响应以旧／新／新／旧运行。首屏探针为 647／1,823／1,847／1,773 ms，预览完成探针为 2,792／2,043／2,067／3,267 ms；四次波动较大，不能据此宣称稳定提速。稍后探针中的新路径 965 行、`pending=0` 并非窗口显示前的即时布局状态；12 月 8 日 AutoDebug 在显示前记录到 `pending=1`。整条导航计时仍受样本调度波动影响，不据此宣称稳定提速。[旧一](build/argparse-rail-final-abba-1.log) · [新一](build/argparse-rail-final-abba-2.log) · [新二](build/argparse-rail-final-abba-3.log) · [旧二](build/argparse-rail-final-abba-4.log)
- 两份最终签名构建均验签。普通版和 AutoDebug 的 `.text` 分别增加 2,368 B 和 2,304 B；`.data`、`.rdata`、`.bss` 大小不变。峰值进程内存与 P3 实机性能尚未测量。超出 28,000 B 预览的正文和锚点仍待分段发布。[最终构建](build/argparse-rail-build-final.log) · [最终 AutoDebug 构建](build/argparse-rail-build-final-autodebug.log) · [签名与节区](build/argparse-rail-final-pe.log)

## 2026-12-07 · 样式记录用满后保留目录链接

- 当 512 条文字样式记录已满、新链接需要记录时，原地压缩尾部 128 条。保留前 384 条的样式和尾部已有链接的文字范围，后续链接优先于装饰。仅合并相邻且指向同一目标的范围。密集页面后段的字色、粗体、代码底色和按钮装饰可能简化。解析单测覆盖精确点击范围、空隙、重置，以及此前 Flex 空清除块处理的正反例。[解析单测](build/sidebar-link-parser-results.log)
- Win98 SE `J0001567` 和 `J0001574` 的 Python `shlex` 保存页回放通过目录页跳转、`Parsing Rules` 页内跳转和两次 Back。页内跳转和后退均复用已排版内容。正文区截图逐像素一致，页面、四份 CSS、Logo 和目录目标各收到一次 GET。桌面回放通过目录页跳转和 Back。[来宾回放](build/sidebar-link-shlex-visible-vm.log) · [桌面回放](build/sidebar-link-shlex-desktop.log) · [回归入口](tests/python_sidebar_autodebug.py)
- Win98 直连 Python `shlex` 的 `J0001575` 通过左右分栏、页内跳转、真实 HTTPS 目录页导航和两次 Back，返回正文像素一致。早期 `J0001568` 在目标 TLS 握手阶段超时。`J0001573` 的固定坐标因 Logo 延迟加载而点击相邻链接，测试改为 `CLICK_TEXT` 查找可视区第一个匹配位置。[原站通过](build/sidebar-link-shlex-origin-visible-vm.log) · [TLS 超时](build/sidebar-link-shlex-origin-vm.log) · [坐标复现](build/sidebar-link-shlex-origin-retry-vm.log)
- 706 行长文以旧／新／新／旧顺序比较。首屏探针为 582／523／502／1,742 ms，整页探针为 5,037／5,033／4,792／5,334 ms。四轮均通过进度、ETA、锚点、后退和切页取消。续排期间的差异局限于 3 px 滑块带，页尾与目的页正文像素一致。[测时和截图对比](build/sidebar-link-abba-pixels.log)
- 粉绿普通版和 AutoDebug 签名均有效。相对同配置基线，普通版 `.text` 增加 352 B，最终 AutoDebug 增加 1,024 B（包含可见文字点击）。两版 `.rdata`、`.data`、`.bss` 大小相同。峰值内存及 P3 实机性能待测。下一批长文继续处理 `argparse` 的正文与目录容量。[节区与签名](build/sidebar-link-final-pe.log)

## 2026-12-07 · Python 文档首屏左右分栏

- Win98 本机的单行双项 Flex 支持按照作者 `order` 交换两栏物理位置，保留正文与选区的源码顺序。已反序且无 gap 的候选可忽略无锚点、无布局样式且只含短空白的 `clear: both` 块。桌面和 Win98 SE `J0001558` 的受控双栏样张通过同高探针、链接点击和后退像素对拍。最终源码通过文章解析回归，空块处理仍需正反例专项复验。[文章回归](build/sidebar-order-article-final.log)[解析](win32/article.c) · [回归入口](tests/flex_order_autodebug.py) · [来宾结果](build/sidebar-order-vm.log)
- Win98 SE 原站 `shlex` 任务 `J0001565` 取回 HTML、四份 CSS 和 Logo，首屏正文位于右侧，目录标题位于左侧，来宾可见性脚本通过。保存页回放 `J0001564` 得到相同栏位，点击 `Table of Contents` 后未请求目标页，链接和后退仍待验。相同素材的解析探针保存了目录链接和 `#parsing-rules` 链接标记，但 512 条文字样式段已用完，两条链接都没有可点击的文字段。[解析探针](build/sidebar-order-links-parser.log) `argparse` 长页达到 28,000 B 阅读文本上限，正文之后的桌面目录未发布。[原站日志](build/sidebar-order-shlex-final-vm.log) · [回放日志](build/sidebar-order-shlex-replay-vm.log) · [长页日志](build/python-argparse-sidebar-vm.log)
- 普通版与 AutoDebug 验签均为 `Valid`。相对本轮基线，`.text` 各减 160 B，`.data`、`.rdata`、`.bss` 大小一致。中间构建的 706 行旧／新／新／旧对照通过进度、ETA、锚点、后退和切页取消。空块补丁后的耗时、进程峰值及 P3 实机性能待测。[签名与 PE](build/sidebar-order-pe.log) · [测时第一轮](build/sidebar-order-abba-1.log) · [测时末轮](build/sidebar-order-abba-4.log)

## 2026-12-07 · 软件包目录的只读表单

- 通用阅读路径恢复普通表单的正文流，继续遵循作者样式和隐藏属性。简单单选下拉框显示最后一个显式选中的标签，或首个未禁用的可见选项。处理省略的 `</option>`、`optgroup`、字符实体和 `label` 覆盖。每个下拉框最多探测 8 KiB 和 64 个选项，只把一个标签送到现有行布局。列表、多选、复杂标记和超限内容沿用原文回退。当前交付是只读显示，筛选编辑和通用提交待实现。[源码](win32/article.c) · [文章回归](build/select-reader-article-results.log)
- 没有站点规则的 Debian 软件包目录在 Win98 `J0001548` 下载原文、两份样式及 Logo 后仍缺表单正文。新版 `J0001550` 显示 `Distribution: trixie Section: any`，正文行数由 47 增至 57，离开再 Back 后的正文像素一致。桌面及来宾 `J0001549` 的受控样张覆盖选项顺序、禁用组、空标签、隐藏及列表回退，链接和 Back 均通过，只有页面和链接目标各一次 GET。[旧版原站](build/select-reader-old-origin-repeat-vm.log) · [新版原站](build/select-reader-origin-vm.log) · [来宾实屏](output/win98-debian-filters.png) · [回归入口](tests/select_reader_autodebug.py)
- 同一 706 行样张的旧／新／新／旧 `J0001551–1554` 首屏探针 502／537／1,780／532 ms，整页探针 5,507／5,267／5,714／5,647 ms。进度、ETA、后退与切页取消均通过，内容区差异仅见于续排的滚动滑块，页尾与目的页一致。一次新版首屏明显波动，目前未确认稳定的耗时变化。两版签名均有效，`.text` 各增 2,432 B，`.rdata` 各增 32 B，`.data/.bss` 大小一致。新增标签复用既有输出预算，峰值内存、交互耗时分布和 P3 性能待测。[测时与像素](build/select-reader-abba.log) · [签名](build/select-reader-pe.log)
- 下一批侧栏样本使用 Python `argparse` 文档。桌面和来宾 `J0001555` 均取回 341,222 B HTML、四份 CSS 和 Logo，首屏出正文，阅读结果触及 28,000 B 上限，目录标题缺失。桌面侧栏出现在源文件主文档之后，下一步用较短的同模板和原页面回放区分正文截断、响应式隐藏与布局缺口，继续核对目录锚点和 Back。[回归脚本](tests/auto-debug/python-argparse-sidebar-origin.tbs) · [桌面](build/python-argparse-sidebar-desktop.log) · [来宾](build/python-argparse-sidebar-vm.log)

## 2026-12-07 · Win98 默认图片填充支持 `object-position`

- 默认及显式 `object-fit: fill` 支持自动高度、边缘偏移和含 `var()` 的混合 `calc()`。图片填满内容盒时百分比基准为零，整数平移归一化后参与图面复用。光栅图保持原采样网格，在同一缩略图按位移方向移动行并补底色。SVG 直接光栅化可见交集。图面与请求额度沿用原值，其他拟合模式的自动轴仍按现有回退处理。[解码](src/image.c) · [SVG](src/svg_image.c) · [图面复用](win32/web_view.c)
- 未设站点规则的 WPT `object-fit-fill-png-001i.html` 在旧 Win98 `J0001533` 复现边缘偏移被忽略。新版 `J0001534` 因图片响应停滞及响应头未读完整未进入像素验收。`J0001538` 复跑通过，第四图按预期横裁 2 px、纵裁 1 px，源图只下载一次，Back 正文像素一致。[旧版](build/object-fit-fill-baseline-vm.log) · [首次](build/object-fit-fill-origin-vm.log) · [复跑](build/object-fit-fill-origin-retry-vm.log)
- 桌面和来宾 `J0001535–1537` 验证 PNG、SVG、GIF 的自动高度、双向偏移、完全裁出、点击与返回。每页一次图片请求，五处展示复用四个解码结果。15 个来宾图框与 Edge PNG 参考逐像素相同。JPEG 单测覆盖原采样网格、重叠复制方向、小数取整、等效位置和截断。[回归入口](tests/object_position_autodebug.py) · [像素对拍](build/object-fit-fill-edge.log) · [图像单测](build/object-fit-fill-image.log) · [来宾实屏](output/win98-object-fit-fill.png)
- 706 行相同来宾长文以旧／新／新／旧顺序复跑 `J0001539–1542`。首屏探针 585／579／1,783／568 ms，整页探针 5,205／5,364／5,965／5,448 ms。四轮均通过进度条、ETA、首屏发布、续排、锚点、Back 和切页取消。正文区的像素差异只落在续排期间的 3 px 滑块带内，页尾和目的页正文像素一致。一次新版首屏偏慢，样本数不足以确定稳定的耗时变化。普通版和 AutoDebug 均已验签，`.text` 分别增加 1,184 B 和 1,216 B，`.data/.rdata/.bss` 大小一致。进程峰值内存及 P3 实机待测。[测时与截图差异](build/object-fit-fill-reader-abba.log) · [签名与大小](build/object-fit-fill-pe.log)

- 同一签名构建的 GitHub 原站 `J0001543/1544` 均取回主文档，README 正文与 Back 对拍通过。早期样式的 TCP/TLS 超时及响应截断耗尽默认 8 秒等待，`primer`、`repository` 等关键表未取回，About 与正文同在 x=1。头像已解码，两次 README 图重定向的目标 DNS 均返回 `0.0.0.0`，未发起目标 TCP，截图像素未出现。保存响应回放 `J0001545/1546` 取得关键样式及图像后，文件列 x=33，About x=656，README 截图匹配 12,850 个目标颜色像素，Back 一致。回放与原站样式版本存在差异，原站两项仍待验收。[原站](build/object-fit-fill-github-vm.log) · [保存响应回放](build/object-fit-fill-github-replay-vm.log)
- 下一批陌生页面优先选带侧栏的技术文档和带筛选表单的目录页。先记录资源到达、栏位和阅读路径，复现可归因的通用缺口，再以同一样本、视口和缓存条件对照首屏、整页、交互及资源占用。GitHub 继续复验外链 CSS 到达率和 README 图跳转，沿用默认资源预算。

## 2026-12-07 · Win98 图片保留自然尺寸与 `scale-down`

- 本机作者 CSS 层叠区分 `none`、`scale-down` 及原有模式。宽高确定时，`none` 保留自然尺寸，只把相交像素写入输出图面，`scale-down` 在读取源尺寸后选择原图或等比缩小。PNG／GIF 复用行解码裁切，JPEG 自然裁切用原像素，缩小仍可使用缩放 IDCT；SVG 以最终视口光栅化交集，仅有 `viewBox` 时按默认对象尺寸拟合比例。共享原缩略图、裁切几何和复用键。自动轴沿原可读回退，完全移出盒仍校验原资源，图面与请求预算沿用原值。[解码](src/image.c) · [SVG](src/svg_image.c) · [CSS](win32/author_css.c)
- 旧 Win98 `J0001518/1519` 把 WPT `none` 和 `scale-down` 的 16×8 PNG 拉到 48×32。新版 `J0001520–1522` 直连三个 WPT 样本，PNG 的两种模式和自然尺寸 SVG 分别通过 16×8 右上、左下和四分之一位置。`J0001530` 的 `viewBox` 无固定尺寸 SVG 在 48×32 框内画出 48×24 的三个偏移。四页各取源图一次，Back 正文逐像素相同。整页密集变体仍受原图面预算约束。[none PNG](build/object-fit-natural-origin-none-vm.log) · [scale-down PNG](build/object-fit-natural-origin-scale-down-vm.log) · [none SVG](build/object-fit-natural-origin-none-svg-vm.log) · [仅 viewBox](build/object-fit-natural-origin-svg-ratio-vm.log)
- 桌面及 Win98 `J0001523–1525` 的 PNG、SVG、GIF 样张覆盖自然裁切、缩小、原尺寸置入较大盒、全裁切后填底和链接返回。12 个来宾图框与 Edge PNG 参考逐像素一致，每页仅一次图片请求。签名单测覆盖 JPEG 原像素、缩小分支的 `contain` 一致性、取消及截断。桌面原 `cover`、Adam7、Gallery 和 Grid 行轨回归通过。[回归入口](tests/object_position_autodebug.py) · [Edge 对拍](build/object-fit-natural-edge.log) · [图像单测](build/object-fit-natural-image.log) · [旧解码回归](build/object-fit-natural-codecs.log) · [来宾实屏](output/win98-object-fit-natural.png)
- 706 行来宾旧／新／新／旧 `J0001526–1529` 首屏 562／1,836／594／567 ms，整页 6,282／5,985／5,489／5,572 ms。四轮均通过进度、ETA、锚点、Back 和切页取消，正文裁区差异限于续排时的 3 px 滑块，页尾和目的页一致。新版一次首屏偏慢，四轮数据不足以区分稳定变化。普通版和 AutoDebug 均验签有效，`.text` 各增 640 B，`.data/.rdata/.bss` 一致。进程峰值和 P3 实机性能仍待测。[测时和像素](build/object-fit-natural-reader-abba.log) · [签名与大小](build/object-fit-natural-pe.log)
- 同签名构建在 `J0001531` 复验多段内联脚本的顺序、局部更新、晚到定时器、失败回退和切页清理。`J0001532` 的 16 秒受控 HTTP 单轨 AVC 样片显示 400／400 帧，尾帧和阅读位置对拍通过。公网较长视频、真实出声、声画同步、B 站及 GitHub README 原图继续独立验收。[来宾 JS](build/object-fit-natural-js-vm.log) · [来宾视频](build/object-fit-natural-video-vm.log)
- 下一批已在未适配的 WPT `object-fit-fill-png-001i.html` 复现。Win98 `J0001533` 的第四图忽略 `bottom 1px right 2px`，与前三个未偏移的 48×32 图框相同。已冻结像素、单次取图和 Back 基线，后续将校验默认填充模式的边缘偏移。[原站日志](build/object-fit-fill-baseline-vm.log) · [回归入口](tests/object_position_autodebug.py)

## 2026-12-07 · Win98 本机图片 `object-position` 小数和 `calc()`

- 对确定宽高的 `cover`／`contain`，复用 CSS 定点表达式编译，将 `calc()` 折叠成百分比与像素偏移，包括 `var()`、定点加减和标量乘除。小数 `px` 共用该表示。百分比保留 0.1%，偏移保留 1/16 px。右、下边缘在解析期归一化，解码时按「图片盒尺寸减拟合对象尺寸」一次求偏移。每次导航至多登记 64 组不同的非零偏移，标记持有实际值，图面复用键比较两轴及偏移。原关键字、整数像素和常用百分比保留快路径，图片解码、图面和请求预算沿用原上限。支持边界仍包含大小限制，非线性运算、字号单位、自动尺寸轴及填充模式的定位未纳入本次验收。[CSS](win32/author_css.c) · [拟合](src/image.c) · [复用键](win32/web_view.c)
- 旧签名 Win98 `J0001509` 复现三幅图的指定位置未生效。新签名 `J0001510/1511` 用 PNG、SVG 各验证三幅图，每页各下载一次，`cover` 负剩余空间、`contain` 正剩余空间、右侧 `var()`、底部小数偏移和后退均通过。六个来宾图片框与 Edge 的对应 PNG 参考框逐像素一致。原站 `J0001516` 复跑横向 SVG cover，`J0001517` 直连未适配的 `object-position-svg-002i.html`，五幅完整和两幅横向裁切的 SVG 均出现，单次下载并保留 Back 像素。公网样本验证已有百分比路径，小数和 `calc()` 的证据来自受控样张。[旧版对照](build/calc-position-old-pixels.log) · [PNG 来宾](build/calc-position-new-vm.log) · [SVG 来宾](build/calc-position-svg-vm.log) · [Edge 对拍](build/calc-position-edge.log) · [陌生原站](build/calc-position-wpt-range-vm.log) · [实屏](output/win98-object-position-calc.png)
- 桌面通过 PNG／SVG 定位、整数偏移、SVG 溢出裁切和密集图集。签名文章单测通过语法、层叠、64 组容量耗尽、重复值及导航重置，签名图像单测通过。旧／新／新／旧 Win98 长文 `J0001512–1515` 首屏为 600／615／678／543 ms，整页为 6,484／6,665／5,749／5,769 ms。四轮均通过进度、ETA、锚点、返回与切页取消；正文裁区仅续排时的 3 px 滑块有差异，页尾和目的页一致。样本不足以区分稳定的耗时变化。两份 EXE 验签有效，`.text` 各增加 1,600 B，`.bss` 各增加 1,344 B；`.data/.rdata` 不变。进程峰值与 P3 实机性能待测。[文章单测](build/calc-position-article.log) · [图像单测](build/calc-position-image.log) · [长页截图对拍](build/calc-position-reader-abba.log) · [大小与签名](build/calc-position-pe.log) · [粉绿版](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-NetworkVideoDev.exe)
- 下一批基线已冻结。Win98 SE `J0001518` 直连未适配的 WPT `object-fit-none-png-001i.html`，源图一次取回，前两框把自然尺寸 16×8 的图拉伸到 48×32。已将原站像素和 Back 断言接入 `--guest --origin-none --baseline`。后续补 `none` 和 `scale-down`，检查自然尺寸、裁切及边缘定位。[原站来宾](build/object-fit-none-baseline-vm.log) · [基线像素断言](build/object-fit-none-baseline-pixels.log) GitHub README 原图、Win98 有声输出和同步、较长公网 HTTPS 视频、B 站样本仍需独立验收。

## 2026-12-07 · Win98 本机裁切外链 SVG

- 旧版 Win98 SE `J0001495` 取回 WPT 的 751 B SVG 后拒绝解码，受控旧版另复现 `contain` 正确而 `cover` 位置错误。新增 SVG 不透明 `lime` 和逗号分隔的三通道 `rgb()`，支持三数值或三百分比，混合格式和多余分量继续拒绝。确定宽高的 SVG `cover` 共用目标盒求交，按拟合后的 SVG 视口建立变换，只对可见范围光栅化，再借原缩略图填底色。完全移出盒时仍验证输入。没有中间放大位图、额外图面、缓存键扩展或网络配额扩展。[旧版原站](build/svg-cover-origin-old-vm.log) · [旧版受控](build/svg-cover-layout-old-desktop.log) · [拟合](src/image.c) · [SVG](src/svg_image.c)
- Win98 SE `J0001496/1507` 直连未适配的 WPT 纵向、横向裁切页。每页只取一份 SVG，前两幅 48×32 裁图与 Edge 逐像素一致，Back 正文裁区一致。原页的浮动排列与虚线框未验收，部分变体仍触及原图面上限。来宾 `J0001497` 和桌面通过带符号偏移、防止根视口外红色渗入、盒外保留底色、单次取图及链接／Back。`J0001498/1499` 原站 PNG cover／contain 通过。[纵向](build/svg-cover-origin-new-vm.log) · [横向](build/svg-cover-origin-horizontal-vm.log) · [Edge 像素](build/svg-cover-edge.log) · [来宾截图](output/win98-svg-cover-wpt.png) · [回归入口](tests/object_position_autodebug.py) · [受控来宾](build/svg-cover-layout-vm.log)
- 签名图像单测通过。SQLite SVG 的既有解码、缓存重验证、gzip、拒绝外部资源在桌面和 Win98 `J0001504–1506` 通过，三个旧 SVG 画面与现有参考相同。网页 `<video>` 的选择、点击才取流和关闭回到阅读位置在 `J0001508` 通过。[图像单测](build/svg-cover-image-unit.log) · [来宾 SVG](build/svg-cover-existing-svg-vm.log) · [网页视频](build/svg-cover-video-smoke-vm.log)
- 706 行来宾对照 `J0001500–1503` 按旧／新／新／旧。首屏 507／1,782／512／1,738 ms，整页 5,346／6,486／5,737／6,403 ms，四轮均通过进度和 ETA、页内锚点、后退与切页取消。阅读区差异限于续排的 3 px 滑块，页尾和目的页逐像素相同。旧新版各一次慢首屏，此样本量不足以判定稳定差异。普通签名版增 1,584 B，AutoDebug 增 1,080 B，两版代码段各增 1,088 B，`.data/.rdata/.bss` 尺寸一致。进程峰值与 P3 实测仍待验证。[ABBA](build/svg-cover-reader-abba.log) · [签名与体积](build/svg-cover-pe.log) · [粉绿 EXE](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-NetworkVideoDev.exe)
- 下一批从未适配的图像页面中复现小数长度或 `calc()` 的定位差异。另跟进多变体超过图面配额的场景，先查重复几何和可见像素复用。GitHub README 原图链路、Win98 有声和同步、B 站样本及 P3 实测仍待各自验收。

## 2026-12-07 · 16 秒视频取流与 SB16 驱动盘点

- 新增 `tests/media_sustained_autodebug.py`，生成自有 16 秒、320×240、25 fps 的 High Profile 单轨 AVC，样片 575,740 B。先由 FFmpeg 独立验证 400 帧和红色尾帧，再从网页视频按钮启动来宾播放器。有界顺序响应跨越 32 KiB 缓冲，两次 HTTP GET 同用一条连接。关闭播放器后核对正文裁区像素和阅读位置。复用已验签的粉绿 NetworkVideoDev AutoDebug，程序二进制未重建。[回归入口](tests/media_sustained_autodebug.py) · [签名及 SHA-256](build/media-open-reuse-pe.log)
- 桌面显示 400／400 帧。Win98 SE 主来宾 `J0001492` 显示 400／400 帧，`J0001493` 显示 393／400 帧、跳过 7 次过期呈现。播放至结束分别为 16,004 和 15,950 ms，两轮都通过尾帧与阅读位置对拍。当前证据覆盖受控 HTTP 的单轨播放，持续 HTTPS、进程峰值、真机帧率仍待各自验证。[桌面](build/media-sustained-desktop.log) · [来宾第一轮](build/media-sustained-vm.log) · [来宾第二轮](build/media-sustained-vm-final.log) · [来宾尾帧](build/auto-debug-vm-acceptance/win98-vm/J0001493-98d4334c63e4f93424b086a90711ed24/result/011-2-finished.bmp)
- QEMU 副本通过取消登录提示进入桌面，使用软盘运行同一签名声卡探针。时钟换算通过，`waveOut` 设备数仍为 0，44.1 kHz 立体声查询和打开都返回 2。副本有 `SB16AWE.INF`，缺少 `sb16.vxd` 和 `sb16snd.drv`，Setup 安装来源为 `D:\WIN98\`，来宾磁盘未找到系统安装 CAB 集。QEMU 测试副本已暂停，主 VMware 来宾配置保持原样。得到原安装介质后可继续验证驱动、WAV 输出和音画同步。网络测试继续用受控长样片及独立公网样片，B 站与 P3 验收仍开放。[探针](build/video-wave-vm-sandbox/wave-initial-qemu.log) · [驱动来源](build/video-wave-vm-sandbox/wave-driver-source-qemu.log) · [视频设计](TimeBridge-Video-Design.md)

## 2026-12-07 · 公网视频打开阶段复用 HTTPS 连接

- 首次部分响应缺少强 ETag 时，复用已有 32 KiB 缓冲读尽探测响应，再尝试用同一连接获取完整对象。探测清理最多用 1.2 秒，同时受剩余打开预算的一半约束。超时、服务端要求关闭时另建连接，复用的连接在完整响应开始前关闭时允许重连一次。总打开预算仍为 8 秒，只有完整响应送给解复用器。Win98 SE `J0001479` 和桌面通过载荷对拍、慢探测、断线、取消及截断回归。[传输](win32/media_http.c) · [来宾传输测试](build/media-open-reuse-transport-vm.log) · [桌面传输测试](build/media-open-reuse-transport-desktop.log)
- Win98 SE `J0001480–1483` 按旧／新／新／旧直连同一个两秒 320×240、30 fps WPT 样片。四轮皆显示 60／60 帧、零丢帧，尾帧通过对拍，播放结束后恢复阅读位置和正文像素。四轮各两次请求，旧版各两条 HTTPS 连接，新版各一条。首帧耗时分别为 5,472／6,155／4,287／6,828 ms，观察到连接数下降，尚无稳定首帧提速证据。[旧一](build/media-open-reuse-public-a1-vm.log) · [新一](build/media-open-reuse-public-b1-vm.log) · [新二](build/media-open-reuse-public-b2-vm.log) · [旧二](build/media-open-reuse-public-a2-vm.log)
- 24 fps 样片 `J0001484` 在清理超时后另建连接，显示 48／48 帧。一秒样片 `J0001485` 一次请求到达尾帧并恢复阅读位置，显示 21／30 帧。强 ETag 断线、缓冲保帧和取消 `J0001486` 通过，来宾取消用时 329 ms。网页视频源选择 `J0001487` 的候选顺序、点击才取流和回到原阅读位置通过。[网页源选择](build/media-open-reuse-html-sources-vm.log) 桌面普通版通过窗口回归，取消用时 288 ms。[24 fps](build/media-open-reuse-public-short-vm.log) · [一秒样片](build/media-open-reuse-public-vm.log) · [断线与取消](build/media-open-reuse-reconnect-vm.log) · [桌面窗口](build/media-open-reuse-window-desktop.log)
- 706 行来宾样本 `J0001488–1491` 按旧／新／新／旧测试。首屏探针为 521／535／1,770／544 ms，整页探针为 5,141／5,759／6,400／5,879 ms。四轮都通过进度条与 ETA 更新、锚点、Back 和切页取消。阅读区差异限于续排期的 3 px 滑块，页尾和目的页逐像素一致。新版有一次首屏偏慢，四轮数据不足以判定稳定性能变化。[来宾测时与像素对拍](build/media-open-reuse-reader-abba.log)
- 普通版与 AutoDebug 均验签有效，文件各增 512 B，代码段分别增 352 B 和 448 B，数据段尺寸一致。真实出声、音画同步、较长公网视频、B 站、峰值内存及 P3 性能待验。[签名与体积](build/media-open-reuse-pe.log) · [粉绿签名开发版](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-NetworkVideoDev.exe)

## 2026-12-07 · Win98 直连完整视频响应与分段兼容回归

- 媒体首个精确 `206` 缺强 ETag 且不完整时，放弃该响应并在原 8 秒打开预算内请求一次 `bytes=0-`。确定长度的完整 `206` 或 `200` 从一条连接顺序供给解复用器。窗口仍是 32 KiB，较大的盒直接读入已有缓冲，单次向前跳读最多 1 MiB。到达 EOF 前确认已消费尾部。强 ETag 的原路径保留精确 Range、同连接复用、对象更换检验和一次断线重试。顺序模式中断后结束会话。[传输](win32/media_http.c) · [EOF 检查](src/media_file.c) · [视频设计](TimeBridge-Video-Design.md)
- 桌面和 Win98 SE `J0001465` 直连 WPT 两秒 320×240 High Profile。两次 HTTPS 连接、两笔请求，顺序读出的完整对象为 38,738 B，48 帧全部显示，零丢帧。红色尾帧及退出后的正文截图和位置通过。`J0001466` 的一秒无 ETag 样片仍一笔请求、30 帧全显示。`J0001467` 的强 ETag 断线复播和取消通过，来宾取消恢复读页为 331 ms。`J0001468` 的网页 `<source>` 仍按候选顺序、点击才取流。`J0001469` 的强 ETag 样片两段回放通过。普通签名版桌面窗口的暂停、结束、取消与网络所有权通过。[两秒直连](build/media-sequential-wpt-vm.log) · [截图](output/network-video-public-sequential-red-win98.png) · [一秒回归](build/media-sequential-public-vm.log) · [断线恢复](build/media-sequential-reconnect-vm.log) · [网页入口](build/media-sequential-html-sources-vm.log) · [强 ETag 回放](build/media-sequential-range-replay-vm.log) · [普通版桌面](build/media-sequential-normal-window.log)
- 签名媒体探针在桌面 HTTP/HTTPS、Win98 SE `J0001464` 分别通过强、弱或缺失 ETag、`200` 和 `206`、大盒直读、跨缓存窗口、前置跳读、截断媒体盒和截断跳过的尾盒、取消及对象变化。部分响应的预读数据不会送解码，不完整或无长度的回退不会继续下载。中断或取消后同一会话无额外请求。[桌面](build/media-sequential-transport-desktop.log) · [来宾](build/media-sequential-transport-vm.log) · [回归入口](tests/media_http_transport.py)
- 同一 706 行冷缓存样本来宾 `J0001470–1473` 旧／新／新／旧首屏为 1,766／561／578／576 ms，整页为 6,029／5,402／5,198／4,866 ms。四轮通过进度、ETA、远端锚点、Back 和切页取消。续排中的像素差只在 3 px 滑块，页尾和目的页正文逐像素一致。对照旧版早于多段 JS 更新，本次耗时无法单独归因。普通版 `.text` 增 2,240 B、`.rdata` 增 64 B、`.bss` 增 32 B，`.data` 同尺寸，签名文件增 2,360 B。普通版和 AutoDebug 均验签有效。峰值内存、精确交互时延和 P3 性能仍待测。[测时与对拍](build/media-sequential-reader-abba.log) · [签名与 PE](build/media-sequential-pe.log) · [粉绿 Win98 视频开发版](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-NetworkVideoDev.exe) · [AutoDebug](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-NetworkVideoDev-AutoDebug.exe)
- 下一批样片是独立的 WPT 320×240、30 fps、55,293 B 复杂画面。公网直连桌面两次在送解码前报网络失败，Win98 `J0001474` 在等待结束阶段超时。相同 SHA-256 的受控 HTTP 回放逐点匹配独立解码尾帧，Win98 强 ETag 回放显示 43／60 帧，完整响应回放显示 60／60 帧，单次结果不能证明顺序模式更快。下一步分别记录公网开连接、响应头、完整响应起读与首帧观测，复测网络稳定性与持续呈现。Win98 实际出声、同步、B 站及更长视频仍待验。[独立参考](build/media-sequential-wpt-30fps-reference.log) · [公网基线](build/media-sequential-wpt-30fps-vm.log) · [强 ETag 回放](build/media-sequential-wpt-30fps-replay-vm.log) · [完整响应回放](build/media-sequential-wpt-30fps-full-replay-vm.log)

## 2026-12-07 · 多段脚本验收收口与公网视频分段基线

- 定时器失败来自测试的绝对时间假设。诊断来宾 `J0001454/1455` 中，两次同延迟回调已按 `AB` 执行，临时汇总回调晚 184 ms 执行时，300 ms 的重复回调只跑了一次。现有调度规则跳过错过的周期。测试现在由第二次回调取消自身、登记嵌套回调，并从该时点起再观察 600 ms。仍验证顺序、参数、槽位复用、取消及错误回退。移除临时诊断代码，调度器、窗口唤醒、产品 EXE 与资源上限沿用原签名版。[复现一](build/timer-probe-vm-2.log) · [复现二](build/timer-probe-vm-3.log) · [回归入口](tests/js_timers_autodebug.py)
- 修正后桌面通过。Win98 SE 按旧／新／新／旧，`J0001456–1459` 四轮通过复合定时器、WS 空闲／关闭后继续执行、换页清理和页尾截图逐像素对拍。`J0001460` 复跑多段脚本专项通过。`J0001461` 采用独立测试 CA 的签名版通过 WSS 17 条按序消息、分片、pong、关闭、导航和错误证书。[桌面](build/inline-timer-stable-desktop.log) · [旧一](build/inline-timer-stable-vm-a1.log) · [新一](build/inline-timer-stable-vm-b1.log) · [新二](build/inline-timer-stable-vm-b2.log) · [旧二](build/inline-timer-stable-vm-a2.log) · [多段脚本](build/inline-timer-stable-scripts-vm.log) · [来宾 WSS](build/inline-timer-stable-wss-vm.log)
- 上轮的旧／新／新／旧单脚本来宾 `J0001449–1452` 都完成三次更新，每轮一个页面 GET，第三次更新的正文裁区逐像素一致。706 行长页 `J0001445–1448` 的首屏和续排正文差异限于 3 px 滑块，页尾和目的页正文一致。此前一次首屏偏慢仍需更多测量。进程峰值与 P3 实机性能待测。[截图对拍](build/inline-scripts-abba-pixels.log) · [单脚本旧一](build/inline-scripts-legacy-a1.log) · [单脚本新一](build/inline-scripts-legacy-b1.log) · [单脚本新二](build/inline-scripts-legacy-b2.log) · [单脚本旧二](build/inline-scripts-legacy-a2.log)
- 较长公网视频新增基线。开发机从 WPT 原站与 jsDelivr 各取两段 `206`，拼接后的 38,738 B 均与已对拍 High Profile 样片的 SHA-256 一致。WPT 原站本次无 ETag 和 Last-Modified，jsDelivr 仅给弱 ETag。Win98 `J0001463` 用签名视频版直连 WPT，完成一次 HTTPS 连接和一次 GET，媒体库返回 `TB_MEDIA_HTTP_RESPONSE`，未送解码帧。已把公网失败推进到可复现的响应校验层。下一步复用现有 32 KiB 窗口，验证单一有界完整响应的顺序读法与中断恢复边界，现有强校验 Range 路径继续独立回归。真实出声、同步与 B 站仍待验。[来宾基线](build/video-wpt-unvalidated-range-vm.log) · [主机响应与校验](build/video-wpt-alternate-range-host.log) · [响应检查](win32/media_http.c)

## 2026-12-07 · 多段内联 JavaScript 与来宾定时器复验

- Win98 本机最多执行 8 段无属性经典内联脚本，源码合计最多 16 KiB。脚本按文档顺序在同一个全局环境执行，各段保留自己的严格模式，只能访问在当前段前出现的文字槽。整批成功后发布正文更新，任一段失败时保留原正文并清理本批注册的回调。现有 32 个槽和 2 MiB VM 堆预算沿用。[脚本实现](win32/local_js.c) · [页面集成](win32/web_view.c) · [测试入口](tests/js_scripts_autodebug.py)
- 桌面和 Win98 SE `J0001442` 通过多段脚本顺序、容量边界、异常回退、晚到定时器和静态导航。外链脚本零请求，旧版在多段用例中保留原正文。桌面普通签名版通过单脚本与 WS/WSS 回归。[桌面](build/inline-scripts-final-desktop.log) · [来宾](build/inline-scripts-final-vm.log) · [旧版](build/inline-scripts-final-old-vm.log) · [WS/WSS](build/inline-scripts-ws-desktop.log) · [来宾截图](output/inline-scripts-win98.png)
- 本轮验收仍待定时器复验。桌面通过既有复合定时器测试，新版来宾 `J0001440` 和 `J0001444` 在 `/schedule` 提前报回调失败，等不到完成标记。旧版来宾 `J0001441` 通过同一测试。日志尚不能判断是实现回归还是来宾调度触发测试时序假设。下一步定位失败回调并复跑复合定时器、多段脚本和来宾 WSS。[新版失败](build/inline-scripts-timers-final-vm.log) · [旧版通过](build/inline-scripts-timers-old-vm.log) · [桌面](build/inline-scripts-timers-desktop.log)
- 普通版和 AutoDebug 签名均为 `Valid`。AutoDebug 相比旧签名版，文件增加 1,112 B，`.text` 增加 736 B，`.rdata` 和 `.bss` 各增加 32 B。706 行 Win98 来宾长页按旧／新／新／旧运行，首屏探针为 559／603／1,664／552 ms，整页为 4,959／4,784／5,486／5,007 ms。四轮通过进度、ETA、滚动锚点、页尾链接、后退和切页取消。新版一次首屏偏慢，样本量不足以确认稳定差异。峰值内存、精确交互时延及 P3 实机性能待测。[签名和 PE](build/inline-scripts-pe.log) · [旧一](build/inline-scripts-long-a1.log) · [新一](build/inline-scripts-long-b1.log) · [新二](build/inline-scripts-long-b2.log) · [旧二](build/inline-scripts-long-a2.log)

## 2026-12-07 · 网页视频源选择与 High Profile 回放

- 本机支持静态 `<video controls>` 的前置直接 `<source>`。显式 `src`（含空值）优先。无 `src` 时最多检查 8 个来源和 24 个标记，按文档顺序筛选 MIME、AVC1／AAC-LC 提示、支持的 `media` 和页面来源策略。可跳过被 CSP 限制的前项，只发布一个播放动作并保留备用正文。沿用已有文章标记与引用区，解析时零媒体请求。点击后使用已有播放路径，暂不在媒体失败后尝试下一个源。[解析](win32/article.c) · [发布](win32/web_view.c) · [回归入口](tests/network_video_autodebug.py)
- 旧版来宾 `J0001423` 可读备用正文但无法点击播放。桌面和 Win98 `J0001422` 支持按列表选择并播到蓝色尾帧，显式 `src` 优先用不同的请求路径复验。被跳过的 WebM、HEVC、视口条件不匹配项、策略拒绝项、后续候选、空 `src`、嵌套项、隐藏项和超预算项零请求，媒体关闭后正文裁区逐像素相同。独立的旧直接入口与零预取回归也通过。[旧版](build/video-sources-baseline-vm.log) · [桌面](build/video-sources-desktop.log) · [来宾](build/video-sources-vm.log) · [直接入口](build/video-sources-direct-vm.log) · [零预取](build/video-sources-zero-vm.log)
- WPT 320×240、24 fps、38,738 B 的 High Profile 样片揭示 `avcC` 尾字段兼容问题。解复用与解码共用检查，接受 8-bit High Profile 记录的冗余色度提示和零扩展参数集，继续拒绝截断、高位深、其它色度字段和非空扩展。修复后桌面与 Win98 `J0001434` 从受控源分两次 Range 取原样字节，两轮均显示 48 帧、零丢帧，红色尾帧和阅读恢复通过。开发机默认 DNS 对 `raw.githubusercontent.com` 返回 `0.0.0.0`，桌面 TimeBridge 和 Win98 来宾的直连日志均为零连接、零 GET。开发机另一条网络路径取得相同强 ETag 的两段响应，证明样片和 Range 响应可对拍，公网直连仍待验收。[旧来宾回放](build/video-public-long-multirange-replay-vm.log) · [桌面回放](build/video-public-long-high-replay-desktop.log) · [来宾回放](build/video-public-long-high-replay-vm.log) · [尾帧](output/network-video-replay-red-win98.png) · [分段来源](build/video-public-long-range.log) · [最终版来宾直连](build/video-final-origin-vm.log) · [解复用](build/video-public-long-demux.log) · [逐帧](build/video-final-avc.log)
- 706 行 Win98 来宾长页按旧／源列表版／源列表版／旧运行。首屏 503／602／543／527 ms，整页 5,013／4,942／5,493／4,491 ms。四轮通过 ETA、续排取消、滚动锚点、页尾和 Back。续排截图的差异限于滑块的 3 px 轨道，完成后的正文逐像素一致。样本量不足以确定稳定耗时差。包含 `avcC` 修复的粉绿普通签名版较本轮旧版增 2,448 B，`.text` 增 1,760 B，`.rdata` 增 32 B，`.data`、`.bss` 尺寸一致。进程峰值和 P3 性能待测。[来宾对照](build/video-sources-long-abba.log) · [文章](build/video-sources-article.log) · [签名与分节](build/video-final-pe.log)
- 音频测试已创建 VMware 快照，并从快照基盘转换成独立 QEMU 测试磁盘，配置 SB16 和 WAV 采集。副本进入 Win98 登录界面，目前暂停在此。主来宾继续运行原验收任务，已跑签名浏览器回归。没有进入音频采集阶段。后续仍需在授权登录的副本验证系统自带驱动，或确认 Creative 驱动许可后在可回退的来宾安装，再验收真实出声和同步。[副本状态](build/video-wave-vm-sandbox/qemu-state.log)

- 最终签名版复跑网页源列表 `J0001435` 和公网短片 `J0001436`，桌面普通版通过暂停、缓冲中关闭和页面所有权回归。两秒样片可用 `--public-long-replay <WPT MP4>` 重跑，脚本校验样片 SHA-256。下一批优先解决真实音频设备和较长公网 HTTPS 输入，同时继续选择未参与开发的图文、表格和有限 JS 页面测试本机兼容性。[最终源列表](build/video-final-html-vm.log) · [最终公网短片](build/video-final-public-vm.log) · [普通版窗口](build/video-final-normal-desktop.log)

## 2026-12-07 · Win98 首次直连公网视频

- **公网播放**。Win98 SE 来宾 `J0001412`、`J0001414` 和桌面直连 WPT 的 320×240、2,796 B 单轨 AVC fMP4。每轮一次 HTTPS 连接和一次 Range GET，送解 30 帧、显示 30 帧、零丢帧。输出匹配蓝色尾帧，关闭后恢复原阅读位置及正文像素。用 `tests/network_video_autodebug.py <签名 AutoDebug EXE> --public` 复验。[首次来宾](build/video-public-final-vm.log) · [再次来宾](build/video-public-verified-vm.log) · [桌面](build/video-public-verified-desktop.log) · [来宾截图](output/network-video-public-blue-win98.png)
- **实现与回归**。首次精确 `206` 在完整对象落入现有 32 KiB 窗口时可接受无 ETag 样片，后续仅从窗口读，分段仍要求同一强 ETag。解复用接受单条开放式零偏移、速率为 1 的时间轴编辑。仅跳过首片前与 `avcC` 字节一致的重复 SPS/PPS。未增下载缓冲。桌面与来宾 `J0001413` 验证 32,768 B 边界、截断、后续校验器缺失和取消等入口。`J0001415–1417` 复验断线恢复、网页点击、来宾无音频设备时的提示及阅读恢复。[传输](win32/media_http.c) · [解复用](src/fmp4_demux.c) · [AVC](src/media_avc.c) · [桌面传输回归](build/video-html-small-http-desktop.log) · [来宾传输回归](build/video-html-small-http-vm.log) · [解复用回归](build/video-public-demux.log) · [逐帧对拍](build/video-public-avc.log) · [续播](build/video-public-reconnect-vm.log) · [网页入口](build/video-public-html-vm.log) · [双轨无设备](build/video-public-av-no-device-vm.log)
- **阅读性能对照**。同一 706 行 Win98 来宾样张按旧／新／新／旧运行 `J0001418–1421`。首屏探针 532／521／578／546 ms，整页 4,822／4,921／4,869／4,836 ms。四轮均保住原滚动锚点、页尾定位、Back 和切页取消。进度条四轮均增长，ETA 四轮都显示并在完成与切页后清空。新版第一次的两张 ETA 截图值相同，像素变化断言失败，另三轮通过。正文差异只在续排期间的 3 px 滑块带，页尾及切页目标逐像素一致。此样本量不足以确定稳定耗时差。[对照汇总](build/video-public-long-abba.log) · [ETA 断言现场](build/video-public-long-b1.log)
- **签名与边界**。普通版和 AutoDebug 均为 `Valid`。普通版较同名存档增 1,592 B，`.text` 增 928 B，`.data`、`.rdata`、`.bss` 大小相同。来宾声卡已枚举 ES1371，`waveOut` 设备数仍为 0。实际出声、音画同步、较长公网视频、B 站、进程峰值及 P3 实机性能待验。[普通粉绿开发版](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-NetworkVideoDev.exe) · [签名 AutoDebug](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-NetworkVideoDev-AutoDebug.exe) · [签名与体积](build/video-public-pe.log) · [声卡探针](build/wave-device-inventory-vm.log)


## 2026-12-07 · Win98 网页点击播放与零预取

- 网络视频开发版对静态 HTML 中可见的 `<video controls src>` 发布 `[Video]` 动作并保留备用正文。网页解析只记录有界候选，工作线程按响应的 `media-src`／`default-src` 决定是否绑定，结果随阅读快照保留。独立动作类型复用链接命中和既有播放器，不写入新的导航历史。未支持的 `<base>`、相关 meta 策略、禁止媒体的 CSP 和 HTTPS 降级均保留文字。兼容边界包括普通 Reader 不提供播放器、网络栈必须空闲、暂用直接 `src`，未接 `<source>` 列表、动态媒体 DOM 和跨源公网实片。[解析](win32/article.c) · [策略](win32/web.c) · [发布与历史](win32/web_view.c) · [播放设计](TimeBridge-Video-Design.md)
- Windows 桌面及 Win98 SE 验证通过。来宾 HTTP `J0001408`、独立测试 CA 的 HTTPS `J0001401` 均从另一页 Back 后实际点击正文控制，恰好请求两段视频 Range，经历缓冲并到达蓝色尾帧。关闭后原阅读位置和正文逐像素一致。样本覆盖隐藏及模板内容、ARIA 属性与布尔 `controls` 区分、伪造的 `video:` 链接、CSP 源控制、base/meta 回退和 HTTPS 降级。单独的来宾 `J0001402/1403` 用 `autoplay preload=auto` 从打开、离开到 Back 均零媒体 GET，开发版与普通 Reader 均通过。[桌面](build/video-html-desktop.log) · [HTTP](build/video-html-vm.log) · [HTTPS](build/video-html-tls-vm.log) · [开发版零预取](build/video-html-idle-vm.log) · [普通版零预取](build/video-html-reader-vm.log) · [文档截图](output/network-video-html-reader-win98-https.png) · [播放截图](output/network-video-html-win98-https.png)
- 来宾 `J0001399` 通过既有地址栏入口、暂停、断线续播、缓冲中取消和阅读返回。桌面普通签名版通过播放器与外链 CSS、跨源 CSS 及文章回归。[续播](build/video-html-reconnect-vm.log) · [普通版播放器](build/video-html-normal-desktop.log) · [样式](build/video-html-css-desktop.log) · [跨源](build/video-html-cors-desktop.log) · [文章](build/video-html-article.log)
- 同一来宾 706 行长页旧／新／新／旧四轮 `J0001404–1407`，首屏探针 1,489／512／546／1,739 ms，整页 5,163／4,032／4,726／5,270 ms。四轮通过 ETA、滚动、页尾锚点、Back 和切页取消，截图差异限于续排期间的 3 px 滑块带，页尾和目标页逐像素相同。两版跨多个阅读器改动，不能将差值归给视频入口。入口重用已有链接池和引用区，没有新增媒体下载缓冲。普通网络开发版对比前存档 `.text` 增 16,192 B、`.rdata` 增 15,680 B、`.bss` 增 2,816 B，EXE 增 34,312 B。普通版、AutoDebug、普通 Reader 测试版与临时 CA 测试版签名均为 `Valid`。进程峰值和 P3 性能待测。[长页对照](build/video-html-long-abba.log) · [构建与体积](build/video-html-pe.log) · [粉绿网络视频开发版](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-NetworkVideoDev.exe) · [AutoDebug](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-NetworkVideoDev-AutoDebug.exe)
- 下一批公开视频进站检查：开发机对 WPT 三份 fMP4 的首次 Range 都取得 `206` 和 `moof`，响应未给 ETag。`test-v-1s-blue.mp4` 完整对象为 2,796 B，适合验证固定读窗内一次完整取回。当前传输要求强 ETag，此处只有 HTTP 探测记录。后续分别验证单响应完整体与多 Range 的强校验，并做 Win98 原站播放对拍。来宾真实出声／同步、授权公网播放与 B 站仍待验，声卡探针报告 `waveOut` 设备数为 0。[公网探测](build/video-html-public-range-probe.log) · [来宾声卡](build/wave-device-inventory-vm.log)

## 2026-12-07 · Win98 百分比图片偏移与网页视频基线

- 本机 `object-position` 支持归一化后 ±819.1% 内的有符号位置，沿用 0.1 个百分点精度及原 32 位双轴字段。右侧、底侧偏移在解析时折算，超出 0–100% 的轴在求交前取最近像素，原范围内仍走既有舍入。两条拟合路径复用已有缩略面。文章测试覆盖正负值、边缘、变量、编码上限和长度标签不别名，独立图像测试覆盖两端裁切、完全移出与底色。[解析](win32/author_css.c) · [解码](src/image.c) · [文章](build/object-percent-article.log) · [图像](build/object-percent-image.log) · [多格式对拍](build/object-percent-codecs.log)
- Win98 SE `J0001390` 和桌面直连 WPT `object-position-png-001i.html`，`-7%` 与 `111%` 处分别去掉顶部和底部一行，五处范围内位置均匹配，PNG 只请求一次，Back 画面逐像素一致。来宾 `J0001391/1392` 的整数偏移和密集图集通过，桌面同时复跑原站 `contain`、`cover`。这里验收的是图片位置与裁切，WPT 原有的浮动与边线排法另计。`calc()`、带小数或其它单位的长度、SVG `cover`、自动尺寸轴和超编码范围仍待补齐。[来宾日志](build/object-percent-origin-vm.log) · [来宾截图](output/win98-object-position-percent.png) · [整数偏移](build/object-percent-length-vm.log) · [密集图集](build/object-percent-dense-vm.log)
- 706 行来宾 `ObjectLength / ObjectPercent / ObjectPercent / ObjectLength` 的首屏探针为 509 / 553 / 523 / 536 ms，整页探针为 4,139 / 4,788 / 4,867 / 5,266 ms。四轮均通过相同四次请求、进度、ETA、锚点、切页与后台续排，首屏及续排正文像素一致，截图差异位于 3 px 滚动条带，页尾和跳转页像素完全一致。文件大小相同，`.text` 增 192 B，`.data` 与 `.bss` 容量相同。普通版及 AutoDebug 验签均为 `Valid`。峰值内存与 P3 实机性能待测。[长页对照](build/object-percent-first-abba.log) · [PE](build/object-percent-pe.log) · [粉绿版](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-ObjectPercent.exe) · [AutoDebug](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-ObjectPercent-AutoDebug.exe)
- 视频下一批从网页实用入口切入。用独立样页放置 `<video controls preload="none" src="/slow.mp4">`，网络视频开发版的桌面和 Win98 `J0001396` 均只绘制备用说明，加载和导航无媒体 GET，Back 恢复原位置且像素一致。下一步验证网页上主动点击进入现有本机播放器，并保持页面浏览期间的媒体零请求及退出后阅读位置。来宾真实出声、声画同步及授权公网样本仍待各自验收。[回归入口](tests/network_video_autodebug.py) · [桌面基线](build/video-html-baseline-desktop.log) · [来宾基线](build/video-html-baseline-vm.log)

## 2026-12-07 · Win98 图片像素偏移与越界裁切

- 本机 `object-position` 接受 −8,191 至 8,191 的整数 `px`，可以与百分比混用，也可以写成 `bottom 1px right 2px`。两轴沿用原 32 位字段，图面复用仍比较完整位置。光栅 `cover` 把图片盒内交集换算为整数源像素边界，再交给原缩放器。`contain` 在同一缩略面内压紧可见部分，倒序移入最终盒并补底色。整个图移出盒也验证响应，保留图片盒几何。原百分比和居中路径沿用旧舍入。带小数或其它单位的长度、范围外百分比、`calc()`、SVG `cover` 和自动尺寸轴仍待补齐。[解析](win32/author_css.c) · [裁切](src/image.c) · [文章回归](build/object-length-article.log) · [图像回归](build/object-length-image.log) · [PNG/Adam7/GIF/JPEG 逐像素](build/object-length-codecs.log)
- 桌面与 Win98 SE `J0001379` 的受控样张通过正负偏移、边缘语法、完全移出后的 60×60 底色、一次 PNG GET、真实链接及 Back 像素一致。Win98 `J0001380` 直连 WPT `object-fit-contain-png-002i.html`，前三处右、左和 25% 坐标一致，第四处精确匹配向左 2 px、向上 1 px 后的 16×31 像素。`J0001381` 复验原 `cover` 的 48×32 裁区和 Back。普通 `contain`、Grid 图片与满槽后滚动补图来宾回归通过。[受控](build/object-length-lengths-vm.log) · [公网 contain](build/object-length-origin-contain-vm.log) · [实屏](output/win98-object-length-origin.png) · [公网 cover](build/object-length-origin-cover-vm.log) · [Grid](build/object-length-grid-vm.log) · [滚动补图](build/object-length-late-vm.log)
- 706 行同样本 Win98 `PackedPosition / ObjectLength / ObjectLength / PackedPosition`，四轮均通过首屏、续排、ETA、锚点、换页取消及四次精确请求。首屏探针为 552 / 521 / 1,638 / 506 ms，整页探针为 4,182 / 4,756 / 5,261 / 5,290 ms。初期截图差异限于 3 px 滚动条带，页尾和目标页正文像素一致。新版出现一次慢首屏，样本量不足以归因或判断稳定差异。普通版和 AutoDebug 签名均为 `Valid`，各增加 2,152 B，`.text` 增 2,048 B，`.data`、`.bss` 及像素缓冲容量相同。峰值内存及 P3 实机性能待测。[来宾对照](build/object-length-first-abba.log) · [PE](build/object-length-pe.log) · [普通版](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-ObjectLength.exe) · [AutoDebug](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-ObjectLength-AutoDebug.exe)
- 下一批用未为其编写规则的 WPT `object-position-png-001i.html`。桌面和 Win98 `J0001388` 已原站复现 `-7%` 与 `111%` 回退到 50%，五个范围内位置正常，单次 PNG 取回和 Back 像素一致。回归入口为 `tests/object_position_autodebug.py --guest --origin-percent-range`。下一步将范围外百分比带入同一求交路径，核对负位置和尾端溢出各裁掉的像素。[桌面基线](build/object-length-next-desktop.log) · [来宾基线](build/object-length-next-vm.log)

## 2026-12-07 · Win98 公网图片裁切与同源变体复用

- `J0001366` 实屏确认，原先进入四图配额的是 32×48 图块，三个可辨识位置已有不同裁切。48×32 图块的高度恰好落进低优先级，密集图集又按已请求 URL 跳过它们。现在图集先用仍在传输缓冲里的最后一个响应解码最多四个小变体，再发起其它小图请求。两类额外尝试合计仍最多 16 次，沿用同一约 4 秒工作预算、20 处引用和四图面尾部；无需新增像素缓冲。[实现](win32/web_view.c) · [原站旧版](build/auto-debug-vm-acceptance/win98-vm/J0001366-8db610ef6d1797e6acff74e1975ca100/result/DEBUG.LOG)
- 桌面和 Win98 `J0001368` 受控密集图集验证补出的两个 30×30 位置、单次 PNG GET、点击与 Back 整图一致。公网 WPT 在 `J0001369/1370` 两次通过，开头两块 48×32 分别显示顶端蓝黑和底端粉绿，同一 PNG 只下载一次，Back 像素一致。WPT 的浮动排法、边框和长度位置仍未作整页对拍承诺。普通 `contain`、Grid `cover` 和满槽视口补图回归在桌面与来宾通过。[受控旧版](build/packed-position-dense-baseline-desktop.log) · [来宾受控](build/packed-position-dense-vm.log) · [公网日志](build/packed-position-origin-final-vm.log) · [Win98 实屏](output/win98-wpt-object-position.png) · [contain](build/packed-position-fit-vm.log) · [Grid](build/packed-position-grid-vm.log) · [视口补图](build/packed-position-late-vm.log)
- 706 行来宾长页按 `PictureTail / PackedPosition / PackedPosition / PictureTail` 顺序运行。四轮均通过相同四次请求、ETA、锚点、续排与切页取消；首屏探针为 532 / 546 / 548 / 1,666 ms，整页探针为 4,162 / 5,276 / 4,729 / 5,294 ms。首屏和续排截图差异限于 3 px 滚动条带，页尾和目标页正文逐像素一致。样本数不足以确定稳定耗时差。两版均签名 `Valid`；普通 `PackedPosition` 相对 `ObjectPosition` 的文件增 512 B，`.text` 增 288 B，`.data` 和 `.bss` 相同；相对本轮起点 `PictureTail`，`.bss` 增 2,816 B。进程峰值与 P3 实机性能待测。[耗时与像素](build/packed-position-first-abba.log) · [PE](build/packed-position-pe.log) · [粉绿普通版](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-PackedPosition.exe) · [AutoDebug](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-PackedPosition-AutoDebug.exe)
- 下一批采用另一份公网 `contain` 样本。Win98 与桌面已验证向右、向左及 25% 留白的前三处坐标。第四处 `bottom 1px right 2px` 仍回退居中，尚未实现长度偏移及边缘裁切。测试入口 `tests/object_position_autodebug.py --guest --origin-contain` 已建立。[桌面基线](build/packed-position-next-desktop.log) · [来宾基线](build/packed-position-next-vm.log)

## 2026-12-07 · 图片 `object-position` 进入验收

- 已接入方向关键字、0–100% 百分比及支持的边缘百分比写法，数值精度为 0.1 个百分点。光栅图 `cover` 调整裁切起点，`contain` 调整留白。位置参与解码结果复用键，同一 URL 仍共用读取。默认居中沿用原路径。非零长度、范围外百分比、`calc()`、SVG `cover` 和自动尺寸轴不在本轮范围。文章、解码及多格式测试通过。[解析](win32/author_css.c) · [解码](src/image.c) · [回归入口](tests/object_position_autodebug.py)
- Win98 SE 旧版 `J0001363` 将左右裁切都画成居中。新版 `J0001365` 与桌面受控用例均精确匹配左右裁切和横纵留白四个 RGB 矩形。单次 PNG GET、真实链接点击与后退画面一致通过。[旧版](build/object-position-baseline-vm.log) · [来宾日志](build/auto-debug-vm-acceptance/win98-vm/J0001365-c962118e35a67caf7c6182d21b4c6965/result/DEBUG.LOG) · [来宾截图](build/auto-debug-vm-acceptance/win98-vm/J0001365-c962118e35a67caf7c6182d21b4c6965/result/007-1-position.bmp)
- 公网 WPT `object-fit-cover-png-002i.html` 在 Win98 SE `J0001366` 取回 HTML 和 PNG，Back 像素一致。日志记录前四个实例解码成功、其余三个遇到图面配额。预期的两块 48×32 色块均未匹配，原站视觉验收未通过。下一步逐个比对原站实例与截图中的尺寸、位置及配额，确认已绘制实例与预期色块的对应关系。[来宾日志](build/auto-debug-vm-acceptance/win98-vm/J0001366-8db610ef6d1797e6acff74e1975ca100/result/DEBUG.LOG) · [公网截图](build/auto-debug-vm-acceptance/win98-vm/J0001366-8db610ef6d1797e6acff74e1975ca100/result/005-1-position.bmp)
- [粉绿普通版](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-ObjectPosition.exe) 和 [AutoDebug](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-ObjectPosition-AutoDebug.exe) 验签均为 `Valid`。普通版较 `PictureTail` 增加 2,104 B，PE 虚拟段 `.text` 增加 2,144 B、`.bss` 增加 2,816 B，`.data` 一致。新旧首屏与整页对照、既有图片路径复测、峰值内存及 P3 实机性能待完成。

## 2026-12-07 · 四个图面已占用时的视口补图

- SVG 文字支持使 WAI APG 首页前四张图解码成功，暴露了旧补图路径只接受全空槽的问题。旧版 Win98 `J0001353` 滚到 Get Involved 后仍显示替代文字，新版在已有独立缩略图暂存内解码，按实际宽×高选可容纳整图的已分配图面尾部，追加时不动既有像素和历史快照格式。首屏四次请求、额外四次视口尝试、32 KiB 响应、160×160 和等待预算保持原值。 [旧版复现](build/svg-image-text-next-viewport-vm.log) · [实现](win32/web_view.c)
- Win98 `J0001358` 在原站首轮解码四张大图，滚动后取回两张 95×95 小图，整图 RGB、后退位置和画面通过。测试取景额外滚动 4 行，以便两张图完整落在截图中。不同结构的 WAI 图片说明页 `J0001359` 通过原图与 Back。受控 `J0001360` 首轮填满四个槽，其中一个图面像素完全用尽。补图追加到下一个图面，旧四张图像素与 Back 保持一致，页尾视口外图片零请求。`J0001361` 的选区保留至主动清除后才提交图片。紧凑图集 `J0001362` 保留四张大图、小图像素、字节和请求边界、图片链接与 Back。 [紧凑图集](build/picture-tail-gallery-vm.log) · [公网](build/picture-tail-public-retest-vm.log) · [实屏](output/win98-apg-picture-tail.png) · [满槽](build/picture-tail-packed-retest-vm.log) · [选区](build/picture-tail-selected-vm.log)
- 同一桌面样张旧／新／新／旧的首屏探针在 438／438／437／438 ms 读取结果，进入探针前的 NAV 准备为 62／47／15／47 ms。每次仅使用四次首屏图片请求，新版滚动时只取回一张图。Win98 长页 `J0001357` 的首屏和整页探针为 622／4,747 ms，ETA、锚点和取消通过。新普通版文件 +48 B、`.text` +224 B，`.data`、`.bss` 与图面容量一致。成功纳入快照会增加实际图像字节，仍受原图面上限。峰值内存与 P3 待测。 [桌面对照](build/picture-tail-abba-desktop.log) · [取消、CSP、no-store、选区](build/picture-tail-desktop.log) · [来宾长页](build/picture-tail-first-screen-vm.log) · [签名及分节](build/picture-tail-pe.log)
- [粉绿普通版](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-PictureTail.exe) 与 [AutoDebug](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-PictureTail-AutoDebug.exe) 均验签。现有短静态页和图片尺寸边界适用。下一批可取未用于本轮的 CSS 图像尺寸测试页及有偏置裁切的图文页面，复现 `object-position` 缺口，用已有 `object-fit`、图片缓存键和 Back 用例对照。

## 2026-12-07 · Win98 SVG 文字与解码性能复测

- 本机 SVG 解码新增静态单层 ASCII 标签，每个标签最多 64 字符。支持基线、字号、字距、水平锚点、变换和五种预定义 XML 字符引用。构建期烘焙 Atkinson Hyperlegible 轮廓，运行时复用原边表和扫描填充。带实色路径描边及填充与描边并存的圆可复用已有轮廓。 [解码实现](src/svg_image.c) · [字形生成](demo/bake_svg_text.py) · [单测](build/svg-image-text-alignment-image.log)
- 对照实验中，按首字符分派属性和单函数对齐收效很小。32 位 GCC 的 SVG 编译单元统一做 64 B 函数对齐后，同一输入每组 500 次的开发机数据如下。`index-1.svg` 旧版／文字未对齐版／本轮为 0.908–0.920／1.806–1.848／1.042–1.060 ms/张，仍较旧版慢约 15%。`index-2.svg` 为 0.402–0.408／0.552–0.558／0.418–0.428 ms/张。`index-3/4.svg` 本轮各为 0.436–0.440／0.414–0.426 ms/张。每张对照图 RGB 完全一致。粉绿普通版相对 `SvgCircleRun` 增加 23,872 B，`.data` 和 `.bss` 容量一致。峰值内存与 P3 性能待测。 [计时、哈希和 PE 分节](build/svg-image-text-final-cost.log) · [签名普通粉绿](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-SvgImageText.exe) · [签名 AutoDebug](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-SvgImageText-AutoDebug.exe)
- 最终构建的 Win98 原站任务 `J0001347/1348` 通过 WAI APG 独立图 `index-3/4.svg` 整图 RGB 和 Back。`J0001349` 核对首页四张 SVG 成功解码、分栏坐标、218×196 原图 RGB 及 Back。首页测试检查标题 `Use ARIA Landmarks`，替代图像成功后不应保留的 alt 文本。`J0001350` 通过 Python 图标像素及 Back。桌面 Edge 的两个文字样本平均绝对通道误差为 0.6378/255、0.7362/255。 [原站日志](build/svg-image-text-final-public-vm.log) · [标签实屏](output/win98-apg-svg-text.png) · [分栏实屏](output/win98-apg-svg-text-grid.png) · [Edge 对照](build/svg-image-text-final-edge.log)
- Win98 长页 `J0001351` 验证 ETA、阅读锚点、首屏后台续排和切页取消，探针在 627 ms 观察到首屏、5,357 ms 观察到 706 行排完。`J0001352` 验证 SVG 局部引用、外部引用拒绝、四次预期 GET 和 Back。桌面也通过局部引用及跨启动缓存。 [长页](build/svg-image-text-final-first-screen-vm.log) · [局部引用](build/svg-image-text-final-stencil-vm.log) · [磁盘缓存](build/svg-image-text-final-cache-desktop.log)

## 2026-12-07 · Win98 显示 WAI APG 首张 SVG

- WAI APG 的 `index-1.svg` 包含直属根元素的裁剪路径、透明渐变和同组 576 个简单圆点。旧签名探针拒绝 25,963 B 原文件，旧来宾首页也记录了解码失败。现在把同组连续且只含 `cx`、`cy`、`r` 的自闭合圆记录为同一源码跨度，渲染时逐个提交到原边表。独立圆点仍消耗工作预算，保持重叠顺序、描边和裁剪。直属 `svg` 或 `g` 的单图形裁剪定义共用已有片段查找。线性渐变在现有查找表中携带 `stop-opacity`，仅在半透明渐变的行绘制中合并色标、填充和覆盖率。 [SVG 实现](src/svg_image.c)
- Win98 SE `J0001335` 直连原图，实际 288×240 RGB 与桌面解码逐像素一致，Back 画面一致。桌面 Edge 独立参考的通道平均绝对误差为 0.4286/255。`J0001339` 原站首页成功下载四份样式，解析 `index-1.svg` 与 `index-2.svg`，标题旁保留 218×196 图块，Back 通过。`J0001336` 的 `homepage.css` 响应停滞，原站分栏断言失败，同构建复跑恢复。`J0001340` 的弧线原图和返回通过。`J0001341` 的 FreeBSD 标志返回导航在 TLS 握手超时。 [独立原图](build/svg-circle-run-public-final-vm.log) · [Win98 实屏](output/win98-apg-svg-circles.png) · [首页复跑](build/svg-circle-run-wai-apg-widget-grid-origin-final.log) · [弧线](build/svg-circle-run-wai-apg-arc-origin-final.log) · [FreeBSD](build/svg-circle-run-freebsd-logo-origin-final.log) · [Edge 对照](build/svg-circle-run-edge.log)
- 图像单测覆盖 576 个裁剪圆、重叠透明颜色与描边顺序、恶意属性拒绝和渐变像素。桌面窗口的局部引用、外部引用拒绝、点击与 Back 通过。Win98 长页 `J0001342` 保留首屏、后台续排、ETA、滚动、页尾锚点、Back、切页取消和四次预期 GET，首屏与整页探针分别为 1,649 和 5,235 ms，均在上一轮同页记录范围内。 [图像断言](build/svg-circle-run-image.log) · [桌面窗口](build/svg-circle-run-stencil-desktop.log) · [Win98 长页](build/svg-circle-run-first-screen-vm.log)
- 普通粉绿版增加 1,640 B，其中 `.text` 1,472 B、`.rdata` 64 B，使用既有 128 条节点记录、4,096 条边、64 KiB 输入和 6 Mi 工作预算。`.data` 与 `.bss` 容量一致。同一样本 `index-2.svg` 的现代 Windows 解码旧／新／新／旧为 0.482／0.404／0.404／0.468 ms/张，每组 500 次且输出逐像素一致。新支持的 `index-1.svg` 为 0.932 ms/张。两份浏览器产物签名 `Valid`。峰值内存和 P3 待测。APG 的 `index-3.svg`、`index-4.svg` 仍有 SVG 文字缺口，后续可取作通用验收。 [PE 对照](build/svg-circle-run-pe-cost.log) · [解码耗时](build/svg-circle-run-decode-cost.log) · [普通粉绿](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-SvgCircleRun.exe) · [AutoDebug](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-SvgCircleRun-AutoDebug.exe)

## 2026-12-07 · 图片框等比居中 `object-fit: contain`

- Win98 本机 CSS 层叠接受 `contain`，复用已有图片宽高解析。宽高确定时用整数运算计算内图，图像解码完成后从末行向前在同一个缩略图缓冲区内扩展，将空白填成所在图面的背景色。正常比例时跳过扩展。沿用原输出框和既有配额，解码复用键比较宽、高、限制、填充模式和背景色。任一轴为 `auto` 时沿用已有内在比例路径。自定义 `object-position`、`none` 和 `scale-down` 仍待补。[CSS](win32/author_css.c) · [图片拟合](win32/web_view.c) · [解码](src/image.c)
- 旧版 Win98 `J0001321` 与 `J0001330` 将 2∶1 PNG 拉伸到 160×96。新版 `J0001322` 在 160×96 框内显示 160×80，上下各 8 px 与所在页面底色一致。页面同时包含同源同尺寸的 `cover` 与 `fill`，三种模式合计只取回一次该 PNG。后续链接起点 y=288，点击、后退位置和正文像素一致。现代 Windows 同一用例通过。JPEG 单元测试覆盖水平和垂直留白、奇数余量、输出上限、自动轴与截断，文章与图像测试均通过。[旧版 Win98](build/object-fit-contain-baseline-vm.log) · [新版 Win98](build/object-fit-contain-vm.log) · [桌面](build/object-fit-contain-desktop.log) · [图像断言](build/object-fit-contain-image.log) · [文章断言](build/object-fit-contain-article.log) · [Win98 画面](output/object-fit-contain-win98.png)
- Win98 未启用站点适配的原站回归通过 MDN 双卡片 JPEG、WAI APG 图文 Grid、WPT PNG 尺寸，三组均核对 Back。WAI APG 多个 SVG 仍因解码失败或配额回退。可取其中一个未解码 SVG 作为后续通用渲染样本。[原站日志 J0001323–1325](build/object-fit-contain-public-vm.log)
- [粉绿普通版](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-ObjectFitContain.exe) 和 [AutoDebug](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-ObjectFitContain-AutoDebug.exe) 验签 `Valid`。普通版较上一轮增加 1,024 B，`.text` 增加 704 B，`.data`、`.rdata` 和 `.bss` 不变。开发机同一 160×96 JPEG 解码，500 次一组，按 fill／contain／contain／fill 为 0.268／0.254／0.246／0.272 ms/张。两种模式的实际缩放区域不同，该数据仅对照整条解码路径。进程峰值和 P3 实机仍待测。[PE 与解码耗时](build/object-fit-contain-cost.log)
- 同一 706 行冷缓存长页在 Win98 按旧／新／新／旧测试。首屏探针为 524／554／524／1,687 ms，整页探针为 5,144／4,844／4,154／5,314 ms。四轮均通过续排、ETA、滚动、页尾锚点、Back、切页取消和 4 次预期 GET。单样本数据只用于主线回归。[旧一](build/object-fit-contain-first-1.log) · [新一](build/object-fit-contain-first-2.log) · [新二](build/object-fit-contain-first-3.log) · [旧二](build/object-fit-contain-first-4.log)

## 2026-12-07 · Win98 直连视频断线续播

- 已取得媒体长度和强 ETag 后，同一 Range 因连接关闭或 I/O 错误未读完时，最多重新建连一次，沿用原 `If-Match` 和 8 秒请求时限。复用现有缓冲，响应完整且校验通过后才交给解复用。首次请求失败、证书错误、取消和响应校验失败沿用原处理路径。[传输源码](win32/media_http.c)
- 旧版在截断响应后停在等待恢复的测试步骤，媒体只收到两次 GET。新版在 Win98 SE 通过 HTTP `J0001318` 和独立测试 CA 的 HTTPS `J0001319`，使用第三次 GET 取回完整分片。缓冲期间保留红帧，续播到蓝色尾帧。缓冲中取消也通过，关闭播放器和点击下一篇后按 Back 都能恢复正文坐标和像素。[旧版复现](build/video-reconnect-baseline.log) · [HTTP](build/video-reconnect-browser-win98.log) · [HTTPS](build/video-reconnect-browser-tls-win98.log) · [缓冲截图](output/network-video-win98-https-reconnect-buffering.png) · [尾帧截图](output/network-video-win98-https-reconnect-finished.png)
- 现代 Windows HTTP/HTTPS 和 Win98 SE HTTP `J0001317` 的传输探针通过。重试使用新连接和相同 Range、强 ETag，并与原分片校验值对拍。ETag 变化、二次截断和取消路径均通过。双轨网络回归在开发机 `waveOut` 与 Win98 SE 静音时序模型 `J0001320` 均通过。探针记录异步读状态 248 B、HTTP 状态 41,652 B，仍复用原分片暂存。传输探针、双轨探针和两份浏览器 AutoDebug 测试产物均已验签。[传输桌面](build/video-reconnect-transport-desktop.log) · [传输来宾](build/video-reconnect-transport-win98.log) · [双轨桌面](build/video-reconnect-av-desktop.log) · [双轨来宾](build/video-reconnect-av-win98.log)
- [粉绿普通网络视频开发版](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-NetworkVideoDev.exe) 已按本轮源码重建，签名 `Valid`。现代 Windows 从普通 `video:` 入口通过窗口像素、暂停、结束、网络取消和导航回归。[构建](build/video-reconnect-browser-normal-build.log) · [窗口回归](build/video-reconnect-browser-normal-desktop.log)
- 测试入口为 `tests/media_http_transport.py` 和 `tests/network_video_autodebug.py --reconnect`。Win98 来宾仍报告 0 个 `waveOut` 输出设备。真实出声与音画同步、授权公网媒体、B 站及 P3 实机性能待验收。续播用例的进程内存峰值待测。

## 2026-12-07 · Win98 浏览器直连纯视频与缓冲恢复

- 用自制单 AVC 轨样片覆盖 `video:` 地址栏入口。两次 Range 请求之间，源站延迟发送后半段 2.55 秒。Win98 SE 在暂停和缓冲时都保留红色帧，收到后半段后恢复播放并保留蓝色尾帧。关闭播放器后恢复 187 行正文的原阅读位置，点击下一篇再 Back 的正文像素一致。HTTP 与 HTTPS 每轮合计四次媒体 GET 和两次正文 GET。 [HTTP 来宾 J0001315](build/video-buffer-guest.log) · [HTTPS 来宾 J0001314](build/video-buffer-tls-guest.log) · [缓冲帧](output/network-video-win98-http-buffering.png) · [HTTPS 尾帧](output/network-video-https-finished.png)
- 两个来宾任务从缓冲状态被脚本观察到至播放器关闭，分别为 HTTP 362 ms 和 HTTPS 330 ms。开发机运行同一 HTTP 用例为 312 ms，截图及返回正文也通过。数值包含 AutoDebug 采样周期。两个 Win98 版本签名状态为 `Valid`。无声卡来宾再次通过双轨样片拒绝、正文和 Back 回归。 [无声卡回归](build/video-buffer-av-rejection-guest.log) · [桌面用例](build/video-buffer-desktop.log) · [回归脚本](tests/network_video_autodebug.py)
- HTTPS 使用独立签名的 `NetworkVideoFixture` AutoDebug 和临时 CA，按证书 IP 校验连接。视频等待、暂停、继续、关闭及截图动作限于网络视频 AutoDebug。彩色样片和测试动作未引入额外的解码缓冲。进程峰值、Pentium III 性能、Win98 真实出声与音画同步、授权公网样本和 B 站仍待验收。

## 2026-12-07 · 无声卡环境的单 AVC 轨视频

- 从 fMP4 初始化段传递轨道数量。单 AVC 轨沿用视频队列、解码、帧时间戳和 DIB 绘制。时钟锚定首张可呈现的帧，暂停和网络断粮期间冻结，播放到最后一帧区间结束。AVC＋AAC 双轨继续使用设备时钟。含音轨的样片在读取初始化段后检查音频设备，缺设备时退出播放器并回到原阅读位置。[文件读取](src/media_file.c) · [播放时钟](src/media_local.c) · [界面](win32/media_player.c)
- Win98 SE `J0001312` 在零个 `waveOut` 设备的情况下完成纯视频 30 帧、零丢帧、时间戳顺序、BGRA、暂停及尾帧区间对拍。独立播放器探针 `J0001310` 通过本地纯视频暂停、恢复、结束和关闭。最初从窗口 DC 抓取的位图全黑，改由播放器实际绘制函数生成客户区图像后，12 处采样像素与参考匹配。`J0001311` 用浏览器网络入口取回有效双轨样片后显示缺设备提示，正文、链接及 Back 坐标和像素一致。共三个 GET，包含一次媒体 Range 请求。[来宾解码](build/video-only-win98-probe.log) · [播放器回归](build/video-only-player-win98.log) · [客户区图像](output/win98-video-only-local.png) · [双轨拒绝回归](build/video-only-av-rejection-win98.log)
- 现代 Windows 的签名浏览器通过受控 HTTP 的纯视频与双轨播放、画面、暂停、结束、网络取消及回到原阅读位置。纯视频样片发一次 Range 请求。真实桌面 `waveOut` 同步探针通过基线和 B 帧回归。单轨沿用 768 KiB 视频队列容量，AAC 解码器及音频输出设备均跳过初始化，队列与 DIB 配额一致。Win98 网络纯视频全程、进程峰值和 P3 实机性能待测。[桌面浏览器](build/video-only-network-desktop.log) · [桌面设备](build/video-only-av-device.log)
- 网络视频开发版及其 AutoDebug 版均验签 `Valid`。接下来验证 Win98 直连纯视频、真实声画和有授权的网络样片。来宾仍缺声卡驱动，B 站仍待验收。[签名开发版](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-NetworkVideoDev.exe) · [签名 AutoDebug](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-NetworkVideoDev-AutoDebug.exe)

## 2026-12-07 · 嵌套图文 Grid 双向放置与栏内纵排

- 第三行普通项在前、嵌套 Grid 在后时，先验证外层两行的独立源码前缀，再将嵌套 Grid 的资源宽度约束到右栏。正文按源码顺序测量，视觉行按屏幕横坐标合并。若子 Grid 放不下内部分栏，内部项在所属栏纵排，旁边的普通项仍从第三行起点开始。超出一个内层 Grid 与一个普通项的组合继续使用可读路径。[源码范围](win32/article.c) · [列宽与投影](win32/web_view.c) · [视觉行](win32/flow_layout.c)
- Win98 SE `J0001293` 复现旧版反序失去外层列布局，以及旧版窄栏失去兄弟同行。新版 `J0001294` 反向样张的普通项和内层链接分别在 `(1,132)` 与 `(205,132)`。子 Grid 改为栏内纵排后，两种顺序的普通项仍从 y=132 起排。120 px 外图与 60 px 内图的正常尺寸、窄栏的 120／160 px 图片、真实点击、Back 坐标和正文像素均通过。两版各 10 个 GET。文章断言和现代 Windows 样张也通过。[旧版](build/media-grid-mirror-baseline-vm.log) · [新版](build/media-grid-mirror-vm.log) · [桌面](build/media-grid-mirror-desktop.log) · [文章](build/media-grid-mirror-article.log) · [Win98 反向实屏](output/win98-media-grid-peer-mirror.png) · [Win98 窄栏实屏](output/win98-media-grid-peer-narrow.png)
- 普通版和自动验收版均验签 `Valid`。相对 `MediaGridNestedPeer`，普通签名文件增加 1,088 B，`.text` 增加 1,056 B，`.bss` 容量一致。继续复用现有图片拟合、视觉行和缓存配额。峰值内存、专项交互耗时及 P3 实机待测。[PE 对照](build/media-grid-mirror-cost.log) · [粉绿签名版](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-MediaGridPeerMirror.exe) · [自动验收版](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-MediaGridPeerMirror-AutoDebug.exe)
- 四组既有来宾图文 Grid 样张均通过。706 行冷缓存长页按旧／新／新／旧测试，首屏探针为 794／632／632／584 ms，整页探针为 5,949／5,417／5,692／5,204 ms。四轮通过后台续排、ETA、滚动、页尾链接、Back 和切页取消。该长页用于观察主线行为，专项图文 Grid 性能另测。[嵌套同排](build/media-grid-mirror-peer-vm.log) · [独立嵌套](build/media-grid-mirror-nested-vm.log) · [平层](build/media-grid-mirror-flat-vm.log) · [普通第三行](build/media-grid-mirror-extra-vm.log) · [旧一](build/media-grid-mirror-first-old-1.log) · [新一](build/media-grid-mirror-first-new-1.log) · [新二](build/media-grid-mirror-first-new-2.log) · [旧二](build/media-grid-mirror-first-old-2.log)
- MDN、WAI APG、Grid by Example 均通过新版 Win98 SE 原站回归。JPEG 嵌套栏、图文并排和跨格色块分别有像素断言，三组均恢复 Back 坐标和像素。[MDN](build/media-grid-mirror-mdn-nested-media-origin.log) · [WAI APG](build/media-grid-mirror-wai-apg-widget-grid-origin.log) · [Grid by Example](build/media-grid-mirror-grid-by-example-named-lines-origin.log)

## 2026-12-07 · 双列图文 Grid 内的嵌套项与普通项同排

- 外层两行仍按原具名区域排版。子 Grid 及紧随其后的普通直属项有连续的可验证源码范围时，子 Grid 占第三行第一列，后项占第二列。右侧文字可把外层行撑高，子 Grid 自己的行高由内部图文确定。复用原有三条视觉行流、图片拟合和后退布局快照。子 Grid 过窄时保留前两行，第三行内容可读纵排。更多直属项或不受支持的组合继续回退。[解析](win32/article.c) · [列宽](win32/web_view.c) · [行高与绘制](win32/flow_layout.c)
- Win98 SE `J0001281` 在旧签名版复现外层纵排，`J0001282` 新版的外层文字在 `(133,0)`，内层链接和右侧链接分别在 `(73,132)`、`(133,132)`。右栏最后一行 y=276，后续正文从 y=300 开始。120 px 外图与 60 px 内图均保留，窄栏只降级第三行。两版各 7 个请求，点击右侧链接并后退的正文像素相同。现代 Windows 同一样张及文章断言通过。[旧版来宾](build/media-grid-peer-baseline-vm.log) · [新版来宾](build/media-grid-peer-vm.log) · [桌面回归](build/media-grid-peer-desktop.log) · [文章回归](build/media-grid-peer-article.log) · [Win98 实屏](output/win98-media-grid-nested-peer.png)
- 普通版和自动验收版均验签 `Valid`。相较 `MediaGridAutoItems`，普通签名文件增加 1,024 B，`.text` 增加 1,312 B。新增元数据对应 `.bss` 增加 32 B。图片缓存和视觉索引沿用现有容量。峰值内存、交互延迟和 P3 实机性能待测。[PE 对照](build/media-grid-peer-cost.log) · [粉绿签名 EXE](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-MediaGridNestedPeer.exe) · [自动验收 EXE](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-MediaGridNestedPeer-AutoDebug.exe)
- 现有的平层、尾部嵌套和普通第三行三组样张均通过 Win98 SE 回归。706 行冷缓存长页按旧／新／新／旧测试，首屏探针为 1,664／569／650／601 ms，整页探针为 6,269／5,354／5,270／5,606 ms。四轮都通过进度、ETA、滚动、页尾链接、Back 和切页取消。长页无图文 Grid，用于观察主线回归。[平层](build/media-grid-peer-flat-vm.log) · [尾部](build/media-grid-peer-nested-vm.log) · [普通第三行](build/media-grid-peer-extra-vm.log) · [旧一](build/media-grid-peer-first-old-1.log) · [新一](build/media-grid-peer-first-new-1.log) · [新二](build/media-grid-peer-first-new-2.log) · [旧二](build/media-grid-peer-first-old-2.log)
- 同一签名版直连 MDN、WAI APG 和 WPT。依次通过 200×200 JPEG 与 200 px 嵌套栏、标题与 218×196 配图并排、五组 PNG 尺寸，三个用例的 Back 坐标和正文像素相同。下一批验证普通项在前、嵌套项在后的排列，以及内层过窄时右栏能否保留同行。[MDN](build/media-grid-peer-mdn-nested-media-origin.log) · [WAI APG](build/media-grid-peer-wai-apg-widget-grid-origin.log) · [WPT](build/media-grid-peer-wpt-img-dim-origin.log)

## 2026-12-07 · 双列图文 Grid 的第三行自动放置

- 本机先为两行具名区域保留跨行图片和两个文字项，再按源码顺序把最多两个普通自动项放入第三行。复用现有三行占位图，将双列布局中不存在的第三列预先占用。图片列有第三行内容且图片小于 `fit-content` 上限时，沿用有界正文测宽，取所需文字宽度与图宽的较大值并限制在原上限内。绘制、命中和缓存共用列位置。过窄、超过三行及部分定位仍可读回退。[解析](win32/article.c) · [列宽与投影](win32/web_view.c) · [文章测试](build/media-grid-auto-article.log)
- Win98 SE 基线 `J0001269` 复现加两个普通项后外层全部纵排。新版 `J0001270` 的左图仍为 120×120，原文字保持 `(133,0)`、`(133,96)`，自动项在 `(1,132)`、`(133,132)`。镜像样张的 24×24 图仍完整，两个自动项同在 y=72，右项与图片同列。窄域和超过三行保留所有文字，链接按实际坐标点击，Back 正文逐像素相同。新旧各 7 个 GET，桌面回归也通过。[旧版](build/media-grid-auto-baseline-vm.log) · [新版](build/media-grid-auto-vm.log) · [现代 Windows](build/media-grid-auto-desktop.log) · [来宾实屏](output/win98-media-grid-auto-left.png)
- Win98 SE 的独立尾部嵌套用例 `J0001271` 与原平层用例 `J0001272` 均通过。独立嵌套项后再出现兄弟内容仍会让外组回退。下一批从现有 `Additional outer item` 断言建立来宾基线，在保留嵌套项列宽和图面约束的前提下，验证两项实际同行、点击和 Back，然后补不同来源的陌生页面。[嵌套回归](build/media-grid-auto-nested-vm.log) · [平层回归](build/media-grid-auto-flat-vm.log)
- 普通粉绿版与来宾 AutoDebug 均验签 `Valid`。普通版相对 `NestedMediaGrid` 增加 512 B，`.text` 增加 416 B，`.bss`、`.data`、`.rdata` 同大。AutoDebug 文件大小一致，`.text` 增加 384 B。本轮样张未多发请求或增加固定资源缓冲。新路径的峰值内存、交互延迟和 P3 实机待测。[PE 对照](build/media-grid-auto-cost.log) · [签名普通版](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-MediaGridAutoItems.exe) · [签名 AutoDebug](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-MediaGridAutoItems-AutoDebug.exe)
- Win98 SE 706 行冷缓存长页按旧／新／新／旧运行。首屏探针 669／592／855／601 ms，整页探针 4,849／6,147／5,891／5,445 ms。四轮通过首屏先发、后台续排、ETA、滚动、远端锚点、Back 和切页取消，请求均为 4 次。样本无图文 Grid，四次探针数据仅作长页主线回归。[旧一](build/media-grid-auto-first-old-1.log) · [新一](build/media-grid-auto-first-new-1.log) · [新二](build/media-grid-auto-first-new-2.log) · [旧二](build/media-grid-auto-first-old-2.log)
- 签名新版在 Win98 SE 直连复验三个已有原站样本。MDN `J0001277` 的 200×200 原图和 200 px 内栏通过，WPT `J0001278` 的五组 PNG 尺寸通过，Grid by Example `J0001279` 的命名线跨格通过。三项 Back 坐标与正文像素一致。[MDN](build/media-grid-auto-mdn-nested-media-origin.log) · [WPT](build/media-grid-auto-wpt-img-dim-origin.log) · [Grid by Example](build/media-grid-auto-grid-by-example-named-lines-origin.log)

## 2026-12-07 · Win98 本机嵌套图文 Grid

- 支持两行命名图文 Grid 的唯一末尾自动放置 Grid 项。解析在源码边界结束外层显式两行，在第一列建立第三行的内容盒。资源拟合和本机预排版共享该宽度，绘制按原有视觉行继续发布，并加上外层的行间距。空间不足时，内层在所属列中按原文顺序纵排。外层也不合适时，两层恢复普通阅读宽度。外层有背景、后续可见兄弟、超预算或无法验证范围时回退。[解析回归](build/nested-media-article.log)
- 四张普通配图的配额用满时，尾部 Grid 可显示与外层相同的完成图面。要求引用、拟合大小和底色一致。每个尾部至多增加一个已成图的引用，继续受现有图片引用上限约束。此路径无额外 GET、无重解码、无额外像素面。[图片代码](win32/web_view.c)
- 最终签名构建的 Win98 SE 样张验证外层 120 px 图片、第 3 行 12 px 间距、内层 60 px 图片、内层和全组两种窄栏回退、链接跳转与 Back。原有平层图文 Grid 来宾回归通过。[嵌套样张](build/nested-media-controlled-final-vm.log) · [平层样张](build/nested-media-flat-final-vm.log)
- `J0001259` 直连 MDN。最后一组外层保留图文并排，内层在原第一列的 200 px 内容盒内纵排。内层复用外层解码后的完整 200×200 JPEG，回传截图的 JPEG 裁区与原图对照散列一致，页尾与 Back 的正文像素一致。[原站日志](build/nested-media-mdn-tail-final-vm.log) · [Win98 页尾实屏](output/win98-mdn-nested-media.png)
- 普通粉绿版与 AutoDebug 均验签 `Valid`。相对 `ImageReadBudget`，两版文件均增 2,608 B，`.text` 分别增 2,080 B 和 2,208 B，`.bss` 大小一致。峰值内存、专项交互延迟和 P3 实机性能待测。[PE 对照](build/nested-media-cost.log) · [粉绿签名版](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-NestedMediaGrid.exe)
- 706 行冷缓存长页按旧／新／新／旧在 Win98 SE 完成四轮。首屏探针为 1,595／1,544／1,760／1,775 ms，整页探针为 6,600／6,600／6,600／6,550 ms。四轮均通过后台续排、进度与 ETA、滚动、页尾链接、Back、页面切换取消和请求计数。样本量不足以判断稳定耗时差异。[old-1](build/nested-media-first-old-1-vm.log) · [new-1](build/nested-media-first-new-1-vm.log) · [new-2](build/nested-media-first-new-2-vm.log) · [old-2](build/nested-media-first-old-2-vm.log)
- 最终构建通过桌面嵌套样张及 Win98 SE 原站的 WPT 图片尺寸、Grid by Example 命名线几何和 Back。MDN 双卡片原页 `J0001266` 在主文档 TLS 握手超时，双图验收待补。下一批将扩充不同来源的陌生图文页面，并继续支持带额外自动项和轨道的布局。[桌面嵌套](build/nested-media-controlled-final-desktop.log) · [WPT](build/nested-media-wpt-img-dim-origin-vm.log) · [Grid by Example](build/nested-media-grid-by-example-named-lines-origin-vm.log) · [MDN 双卡片](build/nested-media-mdn-card-rows-origin-vm.log)

## 2026-12-07 · 限制正文配图阻塞首屏的时间

- 签名诊断版直连 MDN 双卡片两轮。`J0001242` 完成两张 JPEG 的呈现、坐标与 Back 检查。`J0001243` 首图正常，第二个 GET 在复用的 HTTPS 连接上发出后，响应读取未在 55 秒的首屏探针内返回。加密连接、发送和读取分别记录耗时与结果，避免从图像解码完成时间推测后续请求卡点。[通过日志](build/image-wire-trace-card-rows-vm.log) · [超时日志](build/image-wire-trace-card-rows-repeat-vm.log)
- 正文图像首屏批次共享 20 秒协作预算，涵盖普通四图和原有图集阶段。文章配图连续 5 秒读不到数据时结束当前等待。已经复用的同源 HTTPS 连接只有在零响应字节时才可新建连接重试一次，受同一预算限制。部分响应失败则保留替代内容。文档请求、独立看图和 CSS 仍使用各自的等待策略。配图批次结束后发布正文与完成的图片，保留原有后退快照。[网络代码](win32/web.c) · [正文整理](win32/web_view.c)
- 固定 TLS 样张故意让复用请求零响应、让另一张图返回部分响应后停顿，并让第三张图持续滴流。Win98 SE `J0001244` 与桌面均验证了重连、部分响应不重试、20 秒批次截止、剩余图片不发 GET、已成图与 Back 像素。来宾两个脚本探针分别耗时 13.09 秒和 21.01 秒，包含文档下载、布局和脚本探测。[来宾日志](build/image-read-budget-stalls-vm.log) · [桌面日志](build/image-read-budget-stalls-desktop.log)
- 正式 CA 构建首次复跑 MDN 双卡片 `J0001245` 时，第一张图 TLS 握手超时，第二张仅取到部分响应。页面约 27.8 秒显示可读正文，两个卡片文本仍同高分列，Back 正文裁区逐像素一致。本轮完整图片断言未通过。[原站记录](build/image-read-budget-origin-vm.log)
- 普通版与 AutoDebug 签名均为 `Valid`。普通版相对 `ImageDimensions` 增加 608 B，`.text` 增 480 B，`.rdata` 增 32 B，`.bss` 与 `.data` 大小相同。配图不新增像素面，协作预算仍受系统同步操作延迟影响。峰值内存和 P3 实机数据待测。[PE 对照](build/image-read-budget-cost.log) · [粉绿签名版](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-ImageReadBudget.exe) · [AutoDebug 签名版](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-ImageReadBudget-AutoDebug.exe)
- 706 行冷缓存样张在 Win98 SE 按旧／新／新／旧运行。四轮的首屏、后台续排、ETA、滚动、页尾锚点、Back、取消和四个预期 GET 均通过。首屏探针为 614／605／1,599／1,650 ms，整页探针为 5,559／5,661／6,494／6,380 ms。样本量不足以判定稳定变化。[old-1](build/image-read-budget-first-old-1-vm.log) · [new-1](build/image-read-budget-first-new-1-vm.log) · [new-2](build/image-read-budget-first-new-2-vm.log) · [old-2](build/image-read-budget-first-old-2-vm.log)
- 同一正式 CA 构建在 `J0001253` 直连 WPT 图像尺寸样本，在 `J0001255` 直连 MDN 图文并排样本，均通过图像与 Back 断言。`J0001254` 复跑 MDN 双卡片时主文档 TLS 握手超时，仍需完整图片验收。固定 Grid 桌面坐标及像素回归通过。同源 HTTPS 图集、304 验证、分块、断尾和 Back 在 Win98 `J0001248` 通过。下一轮继续处理嵌套图文 Grid 和首屏资源调度，并补不同来源的陌生页面样本。[WPT](build/image-read-budget-wpt-img-dim-origin-vm.log) · [MDN 图文](build/image-read-budget-mdn-media-objects-origin-vm.log) · [双卡片复跑](build/image-read-budget-mdn-card-rows-origin-vm.log) · [桌面 Grid](build/image-read-budget-grid-desktop.log) · [Win98 图集与传输](build/image-read-budget-tls-regression-vm.log)

## 2026-12-07 · Win98 本机图片宽高属性与同图多尺寸

- HTML 图片宽高属性接受前导空白、整数数字前缀（如 `80px`）及紧接数字的 `%`。作者 CSS 优先。百分比高度可用直属普通父块的确定内容高度换算，其余复杂盒回退自然尺寸或已有 Grid 轨道。解析回归通过。[解析回归](build/image-dimensions-article.log)
- 普通四图槽用满后，符合简单静态文档条件时，可从传输缓冲最近一次取得的同一资源（最多 64 KiB）追加至多四次小图变体解码尝试。输出须在 64×64 内，并能装进原图面的剩余空间。此分支新增 GET 数为 0。普通紧凑图集的桌面与 Win98 SE 回归通过，来宾任务为 `J0001235`，覆盖原四张大图、小图像素、资源配额、图片链接与 Back。[桌面回归](build/image-dimensions-gallery-desktop.log) · [来宾回归](build/image-dimensions-gallery-vm.log)
- 最终签名构建在 Win98 SE `J0001233` 直连 WPT `img-dim.html`，同一份 87 B PNG 经一次取回显示五种尺寸，依次为 50×25、10×5、20×10、5×3、10×5。首图沿用阅读模式的 50 px 容器上限，Edge 对照为 100×50。其余四图与 Edge 的整数尺寸一致。后退坐标与正文像素一致。[来宾日志](build/image-dimensions-origin-retest-vm.log) · [WPT 实屏](output/win98-wpt-img-dim.png) · [Edge 对照](build/image-dimensions-wpt-edge.log)
- 同一构建在 `J0001234` 直连 MDN，200×200 JPEG 与正文并排，账户 SVG 按 `width="80px"` 显示为 80×80，图片对拍与 Back 通过。MDN 后段嵌套图文 Grid 仍纵排，下一批先核对外层和内层的宽度及图片拟合，再回归窄宽回退、点击及 Back，并选不同来源的陌生页面复验。[MDN 实屏](output/win98-mdn-media-80px.png)
- 普通粉绿版与 AutoDebug 均验签 `Valid`。相对 `GridMedia`，两版文件均增 1,080 B，代码节分别增 736 B 和 800 B，静态数据节大小相同。峰值内存、专项交互延迟和 P3 实机性能待测。[PE 对照](build/image-dimensions-cost.log) · [粉绿签名版](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-ImageDimensions.exe) · [签名 AutoDebug](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-ImageDimensions-AutoDebug.exe)
- Win98 SE 同一 706 行冷缓存样张按旧／新／新／旧运行四次，均通过四个预期请求、首屏优先、后台续排、ETA、滚动、页尾锚点、取消与 Back。以打开前日志标记为起点，首屏探针耗时 1,595／660／546／1,685 ms，整页探针耗时 6,266／6,160／6,545／5,940 ms。四次记录不足以判断稳定提速或回归。[GridMedia 1](build/image-dimensions-first-GridMedia-1.log) · [ImageDimensions 1](build/image-dimensions-first-ImageDimensions-1.log) · [ImageDimensions 2](build/image-dimensions-first-ImageDimensions-2.log) · [GridMedia 2](build/image-dimensions-first-GridMedia-2.log)
- 最终构建另行复跑 MDN 双卡片原页，两次来宾任务 `J0001240/1241` 均在首张 JPEG 解码后达到 55 秒首屏等待上限。第二张图和 Back 在这两次未完成验收。上一版通过的记录仍为独立结果。两次中断之前的日志未定位后续等待的具体阶段，下一批先增加对应阶段的诊断再判断原因。[首次](build/image-dimensions-card-rows-vm.log) · [复跑](build/image-dimensions-card-rows-retry-vm.log)

## 2026-12-07 · Win98 本机 Grid 图片跨行与图文并排

- 新增限定的双列 `fit-content(Npx)` 与 `1fr`。两个命名行共享一张跨行图片，非图片列可有空页脚。图片解码前得到所属列的上限，解码后用实际像素宽度提交两列坐标。`1fr auto` 的跨行缺额优先分给第一行。复用原网格槽、正文索引和图像缓冲。解析回归覆盖左右模板、空替代文字和 480 px 媒体条件。[解析回归](build/grid-media-article.log)
- Win98 SE `J0001217` 和桌面固定样张验证 180 px 原图拟合到 120 px、24 px 小图贴合右列、跨行图片与页脚的相对位置、空页脚、144 px 容器纵排、链接点击及 Back 像素。每个样张资源请求恰好一次。[桌面样张](build/grid-media-controlled-desktop.log) · [Win98 样张](build/grid-media-controlled-vm.log)
- Win98 SE `J0001223` 直连 MDN。首图在左列，200×200 像素与同一原图的对照完全一致。第一段正文从阅读区相对 x=221、y=0 开始，24 px 账户图标仍通过像素断言，Back 后正文坐标和像素一致。上一轮最终签名构建的 `J0001218` 出现首个图片请求 TLS 超时，截图断言报出缺图，保留该次记录。[直连复验](build/grid-media-origin-retry-vm.log) · [超时记录](build/grid-media-origin-final-vm.log) · [Win98 实屏](output/win98-mdn-media-grid.png)
- 同一签名版在 `J0001225` 通过 WPT 弹性重复行回归。MDN 双卡片原页在 `J0001224` 只完成首张图片后到达步骤时限，`J0001228` 复验两张 JPEG 均解码、各为 200 px 高，Back 像素一致。[WPT 与超时记录](build/grid-media-origin-retry-vm.log) · [双卡片复验](build/grid-media-card-rows-final-vm.log)
- 普通版与 AutoDebug 均验签 `Valid`。相对同配置 `SvgDisplay`，代码节增 2,624 B，两种签名文件均增 2,560 B，静态数据节大小相同。Win98 706 行冷缓存样张按旧／新／新／旧顺序运行四次，均通过四个预期请求、首屏、ETA、续排、滚动锚点、页尾及后退。从打开前标记到首屏探针用时 499／1,534／439／436 ms，到整页探针用时 5,555／6,485／5,669／5,335 ms。新构建首次出现约 1 秒额外等待，第二次接近旧构建。四次观测仍不足以确认稳定差异。峰值内存和 P3 实机性能待测。[PE 对照](build/grid-media-cost.log) · [旧版 1](build/grid-media-long-SvgDisplay-vm.log) · [新版 1](build/grid-media-long-GridMedia-vm.log) · [新版 2](build/grid-media-long-GridMedia-repeat-vm.log) · [旧版 2](build/grid-media-long-SvgDisplay-repeat-vm.log) · [粉绿签名版](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-GridMedia.exe)
- MDN 内嵌的后续网格仍纵排，图片像素面配额耗尽时保留替代内容。原页 `width="80px"` 的账户图标仍按 24 px 固有尺寸显示。后续核验图片宽高属性与嵌套图文布局，下一组样本加入 WPT 的 `img-dim.html`，它覆盖图片的整数和百分比宽高属性。[MDN 来宾脚本](tests/auto-debug/mdn-media-objects-origin.tbs) · [Edge 对照](build/mdn-media-objects-edge.png)

## 2026-12-07 · Win98 本机显示 MDN 账户 SVG

- 静态 SVG 的受支持图形与分组识别 `display="none"`。有界 XML 验证后跳过隐藏子树的路径编译和光栅化。可见图形接受 `inline` 和 `block`，可见节点的通用 `opacity` 仍超出子集。图像单测覆盖隐藏祖先、隐藏图形、畸形 XML、脚本标记和外部引用。[SVG 源码](src/svg_image.c) · [桌面图像回归](build/svg-display-image-tests.log)
- Win98 SE `J0001210–1213` 直连 MDN、Rustdoc、W3C 和 PostgreSQL，四组回归退出码均为 0。MDN 账户图标的 2,652 B 原始响应成功解码，24×24 图面与白底对照逐像素匹配，截图坐标为 `(209,551)`，Back 恢复正文坐标和像素。新断言接受修复后的截图并识别旧基线缺图。[原站来宾日志](build/svg-display-acceptance-vm.log) · [MDN 来宾实屏](output/win98-mdn-media-svg-display.png) · [回归入口](tests/guest_public_pages.py)
- 普通版和 AutoDebug 均验签 `Valid`。两版相对同配置 `GridVerticalElastic` 的 `.text` 均增加 288 B，静态数据节大小一致。普通 EXE 文件大小一致，AutoDebug 增加 512 B。首屏、整页、交互耗时和峰值内存的专项对照待测，P3 实机性能待测。[粉绿签名版](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-SvgDisplay.exe) · [签名 AutoDebug](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-SvgDisplay-AutoDebug.exe) · [PE 对照](build/svg-display-cost.log)
- MDN 第一张 JPEG 已显示，首段仍在图片下方，重复 JPEG 有一次表面预算耗尽。下一批补通用 `fit-content()` 列宽、命名区域内的图文并排和图片跨行，回归窄视口回退和 Back。[来宾脚本](tests/auto-debug/mdn-media-objects-origin.tbs) · [Edge 对照](build/mdn-media-objects-edge.png)

## 2026-12-07 · Win98 本机分配弹性重复行

- 单列确定高度 Grid 的 `repeat(auto-fit|auto-fill, minmax(Npx, 1fr))` 与固定重复行共享占位和绘制。先算出原始重复次数，再扣除保留行之间的缝，按累计边界取整分配 `1fr`。上下 0–255 px 的外边距存入已有记录，流布局按相邻正边距的较大值合并。流内文字、隐式增轨、其它弹性系数和不确定的容器高度使用现有阅读回退。[解析回归](build/grid-vertical-elastic-article.log) · [布局源码](win32/web_view.c)
- Win98 `J0001198` 直连 WPT 原页，测得两条 40 px 固定行、两条 110 px 弹性行、10 px 行间距及 10 px 容器间距，Back 后正文像素一致。`J0001199` 复验定位色块原页。`J0001200` 在 201 px 容器测得 96／95 px 两行，另覆盖 `auto-fill` 保留空行、跨行绘制、负行线、边距折叠及阅读链接。桌面与 Edge 对照通过。[Win98 原页](build/grid-vertical-elastic-public-vm.log) · [Win98 专项](build/grid-vertical-elastic-controlled-vm.log) · [实屏](output/win98-grid-vertical-elastic.png) · [桌面专项](build/grid-vertical-elastic-controlled-desktop.log) · [Edge 专项](build/grid-vertical-elastic-controlled-edge.log)
- 粉绿普通版和 AutoDebug 验签 `Valid`。相对 `GridVerticalRepeat` 普通版，`.text` 增 960 B、签名文件增 1,128 B，静态数据区大小一致。专项交互延迟、进程峰值内存和 P3 实机性能待测。[粉绿签名版](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-GridVerticalElastic.exe) · [AutoDebug](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-GridVerticalElastic-AutoDebug.exe) · [构建成本](build/grid-vertical-elastic-cost.log)
- Win98 `J0001201–1203` 通过三组横向网格原页回归。`J0001204–1207` 的 706 行冷缓存旧／新／新／旧对照均通过首屏、ETA、续排、滚动锚点、页尾跳转、后退和切页取消。首屏探针 523／450／478／486 ms，整页 5,474／5,620／5,593／6,277 ms，每轮四个预期 GET。正文像素差异限于续排时的 3 px 滚动条。四次观测的波动不足以确认稳定的性能变化。[横向回归](build/grid-vertical-elastic-horizontal-vm.log) · [长页对照](build/grid-vertical-elastic-long-compare.log)
- 下一批选取 MDN 的媒体对象页面。Edge 已确认第一张图在左侧 200 px 内，正文与它并排。该页用 `fit-content()` 轨道、跨两行的图片及命名区域，是与纯色块 WPT 不同的图文布局样本。Win98 `J0001208` 直连后解码首张 JPEG，正文仍在图片下方，首段位置为 x=1、y=240，页脚和 Back 行为正常。账户 SVG 已取回，解码失败，单独作为图像路径缺口记录。[来宾基线](build/mdn-media-objects-baseline-vm.log) · [来宾截图](output/win98-mdn-media-objects-baseline.png) · [来宾入口](tests/auto-debug/mdn-media-objects-origin.tbs) · [Edge 对照](build/mdn-media-objects-edge.log)

## 2026-12-07 · Win98 本机折叠固定高度重复行

- 确定高度的单列 Grid 支持整数像素 `repeat(auto-fit|auto-fill, Npx)`，包含 `var()` 展开、正负行线与流内跨行。32 位位图只记录流内项，定位项复用同组的六项上限，走 `inset:0` 和已解析网格线。几何发布合并重叠矩形的垂直边界，滚动沿用已有视觉片段。显式容器高度保留。带文字的项、弹性行、隐式增轨和复杂定位继续走可读回退。[行轴源码](win32/web_view.c) · [解析回归](build/grid-vertical-repeat-article.log)
- 最终签名 AutoDebug 构建在 Win98 `J0001187` 直连 WPT 原页，验证两个 50×50 px 色块、10 px 行缝、300 px 容器和 Back 像素。控件样张对拍 `auto-fill` 空轨、负行线、跨行、重叠顺序和正文链接。桌面、Edge 样张和 Win98 通过。[原页来宾](build/grid-vertical-repeat-public-final-vm.log) · [来宾截图](output/win98-grid-vertical-repeat.png) · [来宾专项](build/grid-vertical-repeat-controlled-vm.log) · [桌面专项](build/grid-vertical-repeat-controlled-desktop.log) · [Edge 对照](build/grid-vertical-repeat-controlled-edge.log)
- 普通版和 AutoDebug 验签 `Valid`。相对 `GridPositioned` 普通版，`.text` 增 4,640 B，签名文件增 5,176 B，`.data`、`.rdata`、`.bss`、`.rsrc` 大小一致。峰值内存、专项交互时延和 Pentium III 实机性能待测。[签名粉绿版](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-GridVerticalRepeat.exe) · [AutoDebug](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-GridVerticalRepeat-AutoDebug.exe) · [PE 对照](build/grid-vertical-repeat-cost.log)
- Win98 `J0001188–1191` 通过四个横向重复列原站回归。706 行冷缓存旧／新／新／旧的首屏探针为 661／1,671／460／495 ms，整页为 5,671／6,408／5,406／6,435 ms。每轮四个预期 GET，首屏、滚动锚点、页尾跳转、Back 和切页取消通过，正文截图差异仅为续排时一处 3×1 px 的滚动条像素。原 ETA 截取范围漏掉一次实际发生的数字更新。扩大截取范围后，四轮保存的截图均通过进度与 ETA 更新及清除检查。四次探针波动较大，无法确定稳定性能变化。[长页对照](build/grid-vertical-repeat-long-compare.log) · [ETA 复核](build/grid-vertical-repeat-eta-crop.log)
- 下一组 WPT 原页包含两组网格。Edge 原页和参考页均画出两条 40 px 固定行及两条 110 px 弹性行，行间距为 10 px，两个 230 px 容器之间有 10 px 外边距。Win98 `J0001195` 成功下载原页，进入解析回退并未画出色块，已复现下一批缺口。[来宾基线](build/grid-vertical-elastic-baseline-vm.log) · [回归入口](tests/auto-debug/wpt-grid-auto-fit-collapsed-rows-origin.tbs) · [Edge 对照](build/grid-vertical-elastic-edge.log)

## 2026-12-07 · 折叠空列后的绝对定位色块

- 相对定位的重复列 Grid 接受 `position:absolute; inset:0` 的空色块。覆盖层不参加占位或行高。放置完成后用占位位图计算折叠后的网格线位置，从列缝两侧确定左右边界，纵向填满网格。覆盖层复用每组 6 项和表面记录，按文档顺序画在普通色块上。显式纵向网格线、复杂层叠、非零偏移和覆盖层文字保留可读回退。[定位实现](win32/web_view.c) · [解析回归](build/grid-positioned-article.log)
- Win98 签名构建 `J0001172` 直连 WPT 原页，像素断言通过。两组色块分别为起点 60 px、宽 50 px 和起点 0、宽 110 px，Back 后正文区一致。`J0001173–1176` 的隐式列、弹性轨、固定轨与 Grid by Example 20 原站均通过。独立样张对拍了绘制先后不同的覆盖层、收起空列后零宽的色块、相邻文字和链接历史。[Win98 原页](build/grid-positioned-public-final-vm.log) · [Win98 实屏](output/win98-grid-positioned-repeat.png) · [桌面专项](build/grid-positioned-controlled-desktop.log) · [Edge 对拍](build/grid-positioned-controlled-edge.log)
- 粉绿普通版和 AutoDebug 验签 `Valid`。普通版相对 `GridImplicitTracks` 的 `.text` 增 3,232 B、`.rdata` 增 192 B、`.bss` 增 4 KiB，签名文件增 4,200 B。每页网格、请求和页面缓冲上限沿用原配置。专项峰值内存和 P3 性能待测。[签名粉绿版](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-GridPositioned.exe) · [AutoDebug](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-GridPositioned-AutoDebug.exe) · [构建成本](build/grid-positioned-cost.log)
- Win98 `J0001177–1179` 通过定位覆盖、隐式轨与文字网格专项。`J0001180–1183` 用 706 行长页执行冷缓存旧／新／新／旧对照。首屏探针为 590／443／1,605／1,642 ms，整页为 5,595／6,058／6,460／6,254 ms。每轮四个预期 GET，进度、ETA、滚动、页尾跳转、后退和切页取消均通过。两组新旧版本在四个阶段的正文裁区像素一致。样本间波动明显，暂无法判断稳定的性能差异。[长页对照](build/grid-positioned-long-compare.log)
- 下一组 WPT 样本要求纵向 `auto-fit`。Edge 原页和参考页均画出两个 50×50 px 色块，竖向间隔 10 px，并保持 300 px 的网格容器高度。Win98 `J0001184` 成功下载 1,021 B 原页，走解析回退，截图没有绿块，复现了待补的布局缺口。[下一组脚本](tests/auto-debug/wpt-grid-auto-fit-vertical-repeat-origin.tbs) · [Edge 像素对拍](build/grid-vertical-repeat-edge.log) · [Win98 基线](build/grid-vertical-repeat-baseline-vm.log)

## 2026-12-07 · 重复网格支持固定宽度隐式列

- 负列线以显式末线为基准，正负线号绝对值上限为 33。`grid-auto-columns` 支持一个固定正像素值，包括 `var()` 展开。前置、后置隐式列都进入原有三个占位字。`auto-fit` 只折叠空显式轨。跨格的宽度覆盖仍保留的轨道和列缝。弹性轨在扣除隐式轨和列缝后分配空间。纯绘制项接受 30 px 等窄轨，正文栏保留 32 px 最小宽度。保持每组 32 列、3 行、6 项及每页 8 组的上限。超限、重叠及溢出内容盒走可读回退。[布局源码](win32/web_view.c) · [解析单测](build/grid-implicit-tracks-article.log)
- 签名版在 Win98 `J0001152` 直连 WPT 下载 1,219 B。首组绿块宽 30／50 px，间隔 10 px，第二组跨三列宽 170 px，Back 前后正文像素一致。`J0001153–1155` 通过旧弹性网格、固定网格和 Grid by Example 20 原站。桌面和来宾专项对拍前后隐式列、跨越显式与隐式列、满 32 列位图、Back 和每个样张一次 GET。[原站日志](build/grid-implicit-tracks-public-final-vm.log) · [实屏](output/win98-grid-implicit-repeat.png) · [桌面专项](build/grid-implicit-tracks-controlled-desktop.log) · [来宾专项](build/grid-implicit-tracks-controlled-vm.log) · [Edge 样张对拍](build/grid-implicit-tracks-controlled-edge.log)
- Win98 `J0001157–1159` 通过弹性空项、固定宽空轨和弹性文字网格。`J0001160–1163` 的 706 行长页冷缓存旧／新／新／旧均通过。首屏探针 631／525／531／1642 ms，整页 5191／5315／5316／6245 ms。每轮四次 GET，正文裁区差异限于续排时的 3 px 滑块。进度、ETA、页尾跳转、后退和切页取消通过。四次观测不足以确定性能变化。[长页日志](build/grid-implicit-tracks-long-compare.log)
- 普通版和 AutoDebug 验签均为 `Valid`。普通版相对 `GridElasticPaint` 的 `.text` 增 1,344 B，CSS 固定规则区所在 `.bss` 增 2,048 B，签名文件增 1,128 B。网格项紧凑记录、资源请求和缓冲上限沿用原配置。专项交互时延、峰值内存和 P3 性能待测。[粉绿签名版](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-GridImplicitTracks.exe) · [AutoDebug](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-GridImplicitTracks-AutoDebug.exe) · [PE 对照](build/grid-implicit-tracks-cost.log)
- GitHub 公网复查 `J0001165–1166` 取回主文档，仓库 README.md 与 About 分别在 x=33 和 x=656，Back 坐标和正文像素一致。两轮作者样式下载触及 8 秒预算。头像已解码，README 原图的 `raw.githubusercontent.com` 在 Win98 DNS 返回 `0.0.0.0`，未发起 TCP，图像验收仍待通过。[公网复查](build/grid-implicit-tracks-github-vm.log)
- 下一批用 WPT 验证绝对定位子项与收起尾部空轨的组合。Edge 对拍原页及参考页，绿块分别为起点 60、宽 50 px 和起点 0、宽 110 px。Win98 `J0001164` 下载 1,346 B 后进入 `parse-fallback`，缺少两组色块。已建立原页像素验收入口。[下一组脚本](tests/auto-debug/wpt-grid-auto-fit-positioned-repeat-origin.tbs) · [Edge 对拍](build/grid-positioned-repeat-edge.log) · [Win98 基线](build/grid-positioned-repeat-baseline-vm.log)

## 2026-12-07 · 固定高度空项支持弹性重复网格

- `repeat(auto-fit, minmax(Npx, 1fr))` 根据实际内容盒先放置项目，再折叠未占用列，扣除保留的列缝并分配剩余宽度。`auto-fill` 保留空轨。对累计边界取整，维持整数列缝和末轨右边缘。复用 32 列、3 行、6 项、每行最多 3 项和每页 8 组的预算。含文字的已有网格继续使用原有文字排版逻辑。隐式扩列、复杂定高项和超限情况仍按原有路径降级。[网格计划](win32/web_view.c) · [解析单测](build/grid-elastic-paint-article.log)
- Win98 `J0001135` 直连 WPT 下载 1,020 B，画出首组三块各 120 px、次组两块各 185 px 的绿块。两组列间及组间均为 10 px。Back 前后正文裁区一致。固定轨 WPT `J0001136` 与 Grid by Example 20 `J0001137` 回归通过。[原站日志](build/grid-elastic-paint-public-vm.log) · [Win98 截图](output/win98-grid-auto-fit-flexible-empty.png)
- 独立样张在桌面及 Win98 `J0001138` 对拍 432 px 内容盒分配非整除轨宽、显式列、跨列、空列、不同项高、正文链接、滚动和 Back。五个样张资源各 GET 一次。固定空项、固定 `auto-fit` 和已有弹性文字网格在 `J0001139–1141` 回归通过。[桌面弹性空项](build/grid-elastic-paint-controlled-desktop.log) · [来宾弹性空项](build/grid-elastic-paint-controlled-vm.log) · [来宾固定项](build/grid-elastic-paint-fixed-vm.log) · [来宾固定 auto-fit](build/grid-elastic-paint-fixed-fit-vm.log) · [来宾弹性文字](build/grid-elastic-paint-text-vm.log)
- 粉绿普通版和 AutoDebug 验签均为 `Valid`。普通版相对 `GridEmptyPaint` 的 `.text` 增 800 B，签名 EXE 增 1,072 B，`.bss`、`.data`、`.rdata`、`.rsrc` 节大小相同。专项峰值内存和 P3 性能待测。[签名粉绿版](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-GridElasticPaint.exe) · [AutoDebug](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-GridElasticPaint-AutoDebug.exe) · [PE 与签名](build/grid-elastic-paint-cost.log)
- Win98 `J0001142–1145` 的 706 行冷缓存长页按旧／新／新／旧均通过，四轮各四次 GET。首屏探针 482／1642／526／500 ms，整页 5432／5942／5421／5395 ms。正文裁区差异限于续排期 3 px 滑块。进度、ETA、滚动、跳锚点、Back 和切页取消通过。现有样本波动较大，弹性网格专项耗时与交互时延待测。[长页对照](build/grid-elastic-paint-long-compare.log)
- 下一组 WPT 样本使用负网格线生成前置隐式轨，并验证跨格占用。Edge 对拍原页和参考页通过，第一组 30 px 与 50 px 项之间保留 10 px 列缝，第二组的跨列项宽 170 px。Win98 `J0001147` 直连收到 1,219 B 后进入 `parse-fallback`，未检出绿色块。下一批核对负线号、固定 `grid-auto-columns` 宽度和显式／隐式轨道的折叠范围。[下一组脚本](tests/auto-debug/wpt-grid-auto-fit-implicit-repeat-origin.tbs) · [Edge 对拍](build/grid-implicit-repeat-edge.log) · [Win98 基线](build/grid-implicit-repeat-baseline-vm.log)

## 2026-12-07 · GridEmptyPaint 绘制没有文字的固定高度网格

- 固定宽 `auto-fill` / `auto-fit` 网格接入固定正像素高度的空项。在现有占位计划中确定各项的横向范围，用已有视觉索引计算各行和各项的底边。纯绘制页面以同一个空源码偏移发布表面，无需创建用于文字测量的 EDIT。普通段落之间的网格保留原文索引和链接命中。范围仍为最多 32 列、三行、六项、每行三项及全页八个网格槽。混有固定高非空项和几何超限时保留可读回退。[布局](win32/flow_layout.c) · [解析](win32/article.c) · [文章单测](build/grid-empty-paint-article.log)
- Win98 来宾 `J0001124` 直连 WPT 收到 1,172 B，在零正文字符下绘制四块 50×50 px 绿块。两组内部列缝分别为 10 和 30 px，两组之间为 10 px。Back 后正文区像素一致。桌面和来宾 `J0001125` 的独立样张对拍同一行不等高的空项、下行跨列、混合页面中的链接、纯绘制长页翻到底部和 Back。四种资源各一次 GET。[原站](build/grid-empty-paint-origin-vm.log) · [专项](tests/grid_empty_paint_autodebug.py) · [桌面](build/grid-empty-paint-grid_empty_paint_autodebug-desktop.log) · [来宾](build/grid-empty-paint-grid_empty_paint_autodebug-vm.log)
- 普通粉绿版 `.text` 增 4,896 B、`.rdata` 增 32 B，签名文件增 4,688 B。`.bss`、`.data`、`.rsrc` 段大小相同。沿用现有布局和缓存上限。[PE 与签名](build/grid-empty-paint-cost.log) · [粉绿普通版](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-GridEmptyPaint.exe) · [AutoDebug](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-GridEmptyPaint-AutoDebug.exe)
- 最终签名版在 Win98 `J0001128` 通过 WPT 固定轨空项原站及 Back 像素对拍，`J0001129` 通过 Grid by Example 20 的固定 `auto-fill` 回归。[最终原站日志](build/grid-empty-paint-public-final-vm.log) · [来宾截图](output/win98-grid-auto-fit-collapsed-gutters.png)
- 706 行冷缓存长页在 Win98 `J0001130–1133` 按旧／新／新／旧全部通过。首屏探针 651／525／1688／460 ms，整页探针 5546／5530／6335／5960 ms。每轮四次 GET，验收后台续排、进度与 ETA、滚动、页尾跳转、Back 和切页取消。正文裁区的像素差异限于续排期间 3 px 滑块。四轮数据有波动，无法据此确定性能变化。网格专项耗时、峰值内存、交互时延与 P3 实测待补。[四轮对照](build/grid-empty-paint-long-compare.log)
- 下一组 WPT 用 `repeat(auto-fit, minmax(50px, 1fr))` 给固定高空项分配剩余宽度。Edge 参考为第一组三块各 120 px、第二组两块各 185 px，列缝和组间距均为 10 px。当前签名版在 Win98 `J0001134` 直连收到 1,020 B 后进入 `parse-fallback`，两组均没有绘制，像素验收失败。下一步按父内容宽放置项目，收起空轨后分配剩余宽度，复用现有绘制和资源预算。[脚本](tests/auto-debug/wpt-grid-auto-fit-flexible-empty-origin.tbs) · [Edge 参考](build/grid-empty-paint-next-edge.log) · [来宾基线](build/grid-empty-paint-next-origin-vm.log)

## 2026-12-07 · GridFixedAutoFit 折叠固定宽度网格的空列

- 本机排版先在原始列上放完整网格，再合并三行的占位字。每项的横坐标只计前方占用列，被跨格覆盖的列保留。继续使用 32 列、3 行、6 项且每行最多 3 项的预算。相对上版普通粉绿构建 `.text` 增 160 B、签名文件增 512 B。`.bss`、`.data`、`.rdata`、`.rsrc` 大小相同。[源码](win32/web_view.c) · [PE 与验签](build/grid-fixed-auto-fit-cost.log)
- Win98 `J0001114` 的旧版将固定 `auto-fit` 样张纵排。新版 `J0001115` 实测折叠七列中的四条空轨，保留 100／100／210 px 项宽及 10 px 间缝。与 Edge 测得的固定 `auto-fit` 和 `auto-fill` 横向起点相同。桌面和来宾均通过 `var()`、隐藏项、跨格、空白、第二行链接、拖选和 Back 像素对拍，三条测试资源各取得一次。[专项](tests/grid_fixed_auto_fit_autodebug.py) · [桌面](build/grid-fixed-auto-fit-controlled-desktop.log) · [来宾](build/grid-fixed-auto-fit-controlled-vm.log) · [Edge](build/grid-fixed-auto-fit-edge.log) · [Win98 实屏](output/win98-grid-fixed-auto-fit-comparison.png)
- 文章单测通过。Win98 固定 `auto-fill`、`minmax()` 自适应网格和公网 Grid by Example 20 回归通过。[文章](build/grid-fixed-auto-fit-article-execution.log) · [固定 auto-fill](build/grid-fixed-auto-fit-fill-vm.log) · [minmax](build/grid-fixed-auto-fit-minmax-vm.log) · [原站](build/grid-fixed-auto-fit-fill-origin-vm.log)
- Win98 同一冷缓存 706 行长页旧／新／新／旧，首屏探针为 580／561／511／1650 ms，整页探针为 5645／5676／5846／6305 ms。每轮四次 GET，并通过续排、ETA、滚动、锚点、Back 和切页取消。像素差异局限于续排期 3 px 滚动条。该样本用于普通长页回归。新增网格的专项耗时、峰值内存、交互时延和 P3 性能待测。[对照](build/grid-fixed-auto-fit-long-compare.log)
- 冻结构建后，Win98 `J0001119` 直连 WPT 空轨测试，收到 1,172 B。正文提取进入 `parse-fallback`，四块绿色表面均缺失，像素验收失败。Edge 对照为两行 50×50 px 绿块，组内分别间隔 10 和 30 px，两行间隔 10 px。该页只含固定高度空项，下一批以有界可见绘制事件接入静态发布路径，再按原样复跑。[原站脚本](tests/auto-debug/wpt-grid-auto-fit-collapsed-gutters-origin.tbs) · [来宾日志](build/grid-fixed-auto-fit-wpt-origin-vm.log) · [来宾截图](output/win98-grid-auto-fit-collapsed-gutters-baseline.png) · [Edge 截图](output/edge-grid-auto-fit-collapsed-gutters.png)
- [签名粉绿普通版](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-GridFixedAutoFit.exe) · [签名 AutoDebug](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-GridFixedAutoFit-AutoDebug.exe)。GitHub 公网、有声视频、授权网络样片和 P3 实测仍待验。

## 2026-12-07 · GridFixedAutoFill 支持固定宽重复轨与横向跨格

- Win98 本机按网格内容宽计算 `repeat(auto-fill, Npx)` 的列数，最多 32 列、3 行、6 个直属项，同一行最多 3 个项。先预留双轴位置，再放固定行，最后按源码顺序放固定列和自动项。三个 32 位占位字和游标用栈存储，跨度和列缝提前折算为整数像素端点，复用三路视觉索引。固定 `auto-fit`、纵跨、碰撞、隐式扩列及超预算形态走阅读回退。[布局](win32/web_view.c) · [文章解析日志](build/grid-fixed-auto-fill-article.log)
- 无站点规则直连 Grid by Example 20。前版 `J0001099` 五项纵排，新版 `J0001103` 布局为两项、两项、一项。实屏宽度依次为 210/210、100/320、430 px，行列缝均为 10 px。Back 后坐标和正文像素一致。专项在桌面及来宾验证部分指定放置、空轨、429/430 px 临界点、冲突回退、空白、拖选、第二行的链接和 Back。七种资源各请求一次。[原站像素断言](build/grid-fixed-auto-fill-origin-pixels-vm.log) · [实屏](output/win98-grid-fixed-auto-fill-origin.png) · [专项](tests/grid_fixed_auto_fill_autodebug.py) · [桌面](build/grid-fixed-auto-fill-controlled-desktop.log) · [来宾](build/grid-fixed-auto-fill-controlled-vm.log)
- 普通粉绿版 `.text` 相对上一版增加 2,784 B，签名 EXE 增加 2,680 B，`.bss`、`.data`、`.rdata`、`.rsrc` 大小相同。Win98 同一冷缓存 706 行样本旧／新／新／旧，首屏探针为 1,666／457／555／607 ms，整页探针为 6,588／5,357／5,620／5,837 ms。每轮四次 GET，续排、ETA、滚动、锚点、Back、切页取消通过。像素差异局限于续排期的 3 px 滚动条。样本不包含新网格语法，新增路径专项耗时、进程峰值、交互时延和 P3 性能仍待测。[对照](build/grid-fixed-auto-fill-long-compare.log) · [PE 与两版验签](build/grid-fixed-auto-fill-cost.log)
- [粉绿普通版](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-GridFixedAutoFill.exe) 和 [AutoDebug](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-GridFixedAutoFill-AutoDebug.exe) 验签均为 `Valid`。既有固定单列、三轨和跨格通过桌面与来宾 `J0001109–1111` 回归。GitHub 保存响应通过 Win98 的仓库分栏、README 原图和 Back 检查，公网直连仍待验。下一轮用不同来源的陌生页验证自适应布局，优先复现固定像素 `auto-fit` 的空列收起。来宾有声视频和授权网络样片仍待验。 [三轨](build/grid-fixed-auto-fill-responsive-vm.log) · [跨格](build/grid-fixed-auto-fill-spans-vm.log) · [固定单列](build/grid-fixed-auto-fill-fixed-rows-vm.log) · [GitHub 保存响应](build/grid-fixed-auto-fill-repo-vm.log)

## 2026-12-07 · GridExplicitRows：Win98 单列 Grid 显式行顺序

- 自然高单列 Grid 支持最多六个非空直属项、六行及 2,048 源字节。先预留显式数字行，再按原文顺序填空位。每项按原文位置测量一次，依行号发布到既有视觉索引。仅当边缘可归属于单个格时提交。行缝和外边距相加，背景包含内边距。重叠、长跨度、过窄及复杂内容保留阅读回退。[HTML 路径](win32/article.c) · [行发布](win32/flow_layout.c)
- Win98 原站 `J0001091` 通过 Grid by Example 14。三段正文与两个插入块按行号交错，Back 后五处坐标和正文像素一致。桌面与 Win98 `J0001092` 的受控回归对拍两种源码顺序的像素，验证空行缝、背景边缘、跨块拖选、格内第二行链接、后退及窄宽和碰撞回退。每个测试资源各请求一次。既有 Example 12、Example 13、具名跨格和固定单列混排复验通过。[原站日志](build/grid-explicit-rows-origin-vm.log) · [原站实屏](output/win98-grid-explicit-rows-origin.png) · [受控来宾](build/grid-explicit-rows-controlled-vm.log) · [受控桌面](build/grid-explicit-rows-controlled-desktop.log) · [既有网格](build/grid-explicit-rows-previous-vm.log) · [跨格](build/grid-explicit-rows-spans-vm.log) · [固定单列](build/grid-explicit-rows-fixed-vm.log)
- 相对 GridResponsiveAreas，普通粉绿版 `.text` +3,200 B，`.bss`、`.data`、`.rdata` 大小相同，签名 EXE +3,128 B。Win98 同一冷缓存 706 行长页旧／新／新／旧，首屏探针 491／397／571／523 ms，完整探针 5,381／5,292／5,681／5,973 ms。四轮各 4 GET，均验证 ETA、滚动、锚点、后退与切页取消。正文像素差异局限于续排时的 3 px 滚动条。峰值内存、交互时延与 P3 性能待测。[长页对照](build/grid-explicit-rows-long-compare.log) · [PE 与验签](build/grid-explicit-rows-cost.log)
- 粉绿普通版和自动验收版签名均为 `Valid`。下一批样本 Example 20 的 Win98 基线 `J0001099` 已确认固定宽 `repeat(auto-fill, 100px)` 与跨格组合仍纵排，三个预期行的布局和 Back 检查入口已建立。GitHub 公网、真实声画与授权网络视频仍有验收项。[普通版](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-GridExplicitRows.exe) · [自动验收版](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-GridExplicitRows-AutoDebug.exe) · [下一批基线](build/grid-explicit-rows-next-fill-vm.log) · [脚本](tests/auto-debug/grid-by-example-fixed-auto-fill-origin.tbs)

## 2026-12-07 · GridResponsiveAreas：Win98 本机三轨自动宽度与多行格

- **实现**：自然高三轨 Grid 接受一个 `auto` 加两个固定像素轨。在实际父盒内减固定宽和两道栏缝，校验每轨及每项扣内边距后的可读宽度。遇到作者指定的像素宽度约束需要较宽的盒子时，在资源拟合前复用既有完整内容区。单格内的 `<br>` 保留连续原文范围且要求同一排版带。沿用原三轨编码、视觉槽、占位、绘制和布局缓存；不增加图面、缓存、请求或静态数据配额。[解析](win32/article.c) · [宽度及投影](win32/web_view.c)
- **Win98 原站**：Example 13 第一版右栏 `x=458`，修正阅读栏宽后 `J0001076` 为 `x=531`。标题、左栏、中栏、右栏和页脚探针分别为 `(51,10)`、`(51,94)`、`(191,94)`、`(531,94)`、`(51,354)`。截图测得 120／320／120 px 三轨、两道 20 px 缝、页眉页脚 600 px 通栏。Back 坐标和正文像素一致。新取样的 Example 12 `J0001086` 也直接通过左上空格、跨列多原文行和 Back，Example 11 `J0001077` 通过旧固定轨回归。以通用逻辑加载三个原站样本。Edge 在 1024 px 的计算轨宽同为 120／320／120 px，网页字体为 24 px。来宾截图的侧栏词因现有阅读字号及字形度量拆行，行高与圆角也有差异。550 px 和 480 px 的 Edge 参考已保存。[Example 13](build/grid-responsive-areas-paint-vm.log) · [实屏](output/win98-grid-responsive-areas-origin.png) · [Example 12](build/grid-responsive-areas-next-multiline-vm.log)
- **受控回归**：文章断言覆盖 499／500／599／600 px 断点和导航复位。现代 Windows 和 Win98 `J0001081` 的三种 `auto` 位置均与等价定宽参考逐像素一致，跨 `<br>` 拖选、点击格内链接、后退及过窄／多个 `auto` 的可读回退通过，七个资源各请求一次。Win98 `J0001074` 的数字、命名线、具名区域和跨格对拍通过，`J0001078` 固定单列混排通过，GitHub 保存页 `J0001079–1080` 的分栏和 README 图依然通过。[文章](build/grid-responsive-areas-article.log) · [桌面](build/grid-responsive-areas-controlled-desktop.log) · [来宾](build/grid-responsive-areas-selection-vm.log) · [跨格](build/grid-responsive-areas-spans-vm.log) · [固定单列](build/grid-responsive-areas-single-vm.log) · [GitHub 回放](build/grid-responsive-areas-repo-vm.log)
- **成本**：相对 GridTemplateAreas，普通粉绿版 `.text` +672 B，`.bss`、`.data`、`.rdata` 等大，签名 EXE +1,144 B。Win98 同一 1024×768 冷缓存长页旧／新／新／旧，首屏探针 1,627／462／625／660 ms，706 行完成探针 6,240／5,082／5,850／6,050 ms，各轮 4 GET。四轮 ETA、滚动、锚点、Back 和切页取消均通过；对照差异局限于续排时 3 px 滚动条。探针有波动，首屏和完页只作为回归观察；峰值内存、输入延迟与 P3 吞吐待测。[PE 与验签](build/grid-responsive-areas-cost.log) · [长页对照](build/grid-responsive-areas-long-compare.log)
- **交付与边界**：[粉绿普通签名 EXE](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-GridResponsiveAreas.exe) · [来宾签名 AutoDebug](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-GridResponsiveAreas-AutoDebug.exe)，均 `Valid`。Example 13 的 500–599 px 两轨四行、低于 500 px 单轨五行，已在文章断言验证正文回退。仍待实现对应具名布局。特别是 GitHub 公网、Win98 真实声画、授权网络视频和 P3 仍有独立验收门槛。同构建重新直连 GitHub `J0001087–1088`，一次未收到有效 HTTP 状态行，一次 TCP 超时。两次文档响应均为 0 B，未到 CSS 或图片阶段。[GitHub 原站](build/grid-responsive-areas-github-origin-vm.log) · [Edge 参考几何](build/grid-responsive-areas-edge.log)。
- **下一批**：未参与本轮实现的 Example 14 已直连基线 `J0001090`。当前三段正文全在两个插入块之前，作者 `grid-row` 要求五项交错。各项可滚动定位，Back 保留原位置和正文像素。后续在有界单列自然行中发布显式行顺序，继续让选择和复制使用原文索引。验收脚本已包含新旧两种顺序断言。[来宾基线](build/grid-responsive-areas-next-explicit-scroll-vm.log) · [脚本](tests/auto-debug/grid-by-example-explicit-rows-origin.tbs)

## 2026-12-07 · GridTemplateAreas：Win98 本机具名网格区域

- **实现**：`grid-template-areas` 独立参与层叠，支持 `var()`、`none` 及重要层级。每导航最多 32 张 3×3 图，共用既有名称池。区域只存名称和起止边界，拒绝不等长行和非矩形；连续点折为一个空格位。区域隐式边与显式同名行线合并后转为原有数字格位和跨度，缓存键复用已发布的排版带。显式尾空行记录最少行数，保留一条相应行缝。范围为三固定列自然高及固定单列的单格。更复杂轨道、转义或非 ASCII 区域名、碰撞和超限仍可读降级。[解析](win32/author_css.c) · [工作线程排版](win32/flow_layout.c)
- **Win98 原站**：`J0001061` 取得未适配的 Grid by Example 11。Header `(191,20)`，Sidebar `(61,114)`，Content `(191,114)`；首行左格留空，标题及正文各 250 px，侧栏 120 px，栏缝 10 px，Back 坐标和正文逐像素一致。`J0001062` 回归 Example 7 的命名线、跨行底色和 Back。[原站日志](build/grid-template-areas-origin-vm.log) · [截图](output/win98-grid-template-areas-origin.png)
- **受控回归**：现代 Windows 文章测试和窗口对拍通过，涵盖非法矩形及覆盖、变量、复位、层级、显式与隐式行线、两个网格隔离及导航重置、上限和固定单列。Win98 `J0001063` 的区域布局与数字对照逐像素一致，跨栏选区、软换行链接和后退恢复通过。追加空尾行的版本只把后续段落向下移 7 px，已有格位和像素一致。七个页面各一次请求，链接目的页由三轮独立点击请求三次。[文章](build/grid-template-areas-article.log) · [桌面](build/grid-template-areas-controlled-desktop.log) · [来宾](build/grid-template-areas-controlled-vm.log) · [受控截图](output/win98-grid-template-areas-controlled.png)。Win98 固定单列混排也通过，GitHub 保存页仍是三列文件、About `(656,56)`、README 原图 12,850 个青色像素，Back 一致。[固定单列](build/grid-template-areas-fixed-vm.log) · [GitHub 回放](build/grid-template-areas-repo-vm.log)
- **成本**：相对 GridNamedLines，普通粉绿版 `.text` +3,136 B、`.bss` +3,008 B、`.rdata` +32 B，签名 EXE +3,880 B。区域暂存区占 960 B，另增一个属性级联槽；沿用现有视觉索引、图面、网络与缓存上限。同一 1024×768 冷缓存 706 行长页旧／新／新／旧，首屏探针 550／440／440／1,655 ms，整页 5,390／5,225／5,500／6,146 ms。四轮各 4 GET，ETA、滚动、锚点、Back 与切页取消均通过，正文差异局限在 3 px 滚动条。样本有明显波动，峰值内存、精确交互时延和 P3 性能待测。[PE 与验签](build/grid-template-areas-cost.log) · [长页对照](build/grid-template-areas-long-compare.log)
- **交付与下一批**：[粉绿普通签名 EXE](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-GridTemplateAreas.exe) · [来宾签名 AutoDebug](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-GridTemplateAreas-AutoDebug.exe)，两者均 `Valid`。Win98 `J0001068` 已直连获取 1,589 B 的 Example 13，正文与 Back 一致，但两侧栏、正文、页眉和页脚仍纵排。下一批验证现有 600 px 内容盒内的 `120px auto 120px`、20 px 栏缝、双侧栏和多原文行项目，再对照媒体查询下的不同宽度。公网 GitHub、Win98 真实声画、授权网络视频和 P3 仍有独立验收项。[下一批脚本](tests/auto-debug/grid-by-example-responsive-areas-origin.tbs) · [基线](build/grid-template-areas-next-responsive-vm.log) · [基线截图](output/win98-grid-responsive-areas-baseline.png)

## 2026-12-07 · GridNamedLines：Win98 本机 Grid 命名线

- **实现**：作者 CSS 将最多 64 个区分大小写的 ASCII 名（每名 31 字节）放入导航级暂存区，最多 32 张轴映射，每轴最多 12 个名字。每个名称用一个位掩码指明所在行线。直属项在完成级联后查直接父网格的轴，从名字转换为原有数字线；数字路径、绘制、布局缓存和滚动索引沿用原逻辑。支持裸名称、`-start`／`-end`、同名线正负序号和 `var()`。三固定列自然高或固定单列 Grid 进入原布局路径；命名 `span`、未知名、混合复杂轨、重叠、超限或过窄时保留正文。[CSS](win32/author_css.c) · [布局](win32/article.c)
- **验收**：现代 Windows 文章回归和窗口对拍通过。Win98 SE `J0001049` 直取未适配的 Grid by Example 7，A 横跨 210 px，B 纵跨两行及 10 px 行缝，四块坐标为 `(61,20)`、`(281,20)`、`(61,114)`、`(171,114)`，Back 正文逐像素一致。`J0001050` 用等价数字和命名页面对拍，验证跨距填色、第四条软换行链接命中、跨栏拖选和 Back，各页各请求一次，同一目标单独打开两次。[原站日志](build/grid-named-lines-origin-vm.log) · [受控日志](build/grid-named-lines-controlled-vm.log) · [原站截图](output/win98-grid-named-lines-origin.png) · [受控截图](output/win98-grid-named-lines-controlled.png)。旧固定单列的[空块](build/grid-named-lines-fixed-paint-vm.log)、[正文](build/grid-named-lines-fixed-text-vm.log)和[混排](build/grid-named-lines-fixed-mixed-vm.log)在同一签名来宾版均通过。
- **GitHub 保存页回归**：来宾 `J0001054/1055` 的 About 右栏保持 `(656,56)`，文件仍三列，README 原图有 12,850 个青色像素，每轮各一次文档、19 个不同 CSS、头像和原图请求，后退坐标和像素一致。公网默认 8 秒内关键 CSS 和 README 重定向 DNS 仍需独立验收。[回放](build/grid-named-lines-repo-vm.log)
- **成本**：普通粉绿版 `.text` +3,008 B、`.bss` +3,104 B、签名 EXE +4,096 B，`.data/.rdata/.rsrc` 和既有网络、图片、视觉索引及缓存上限不变。同一冷缓存 1024×768 的 706 行测试按旧／新／新／旧，首屏探针 1,595／1,705／555／457 ms，完页探针 6,600／6,160／6,000／5,445 ms；四次各 4 GET，进度、ETA、锚点、滚动、取消均通过，正文差异仅在 3 px 滚动条。首屏观测新版晚约 100 ms，四次运行总体波动更大，暂不能归因。峰值内存、精确交互耗时、P3 性能待测。[签名和 PE 成本](build/grid-named-lines-cost.log) · [长页对照](build/grid-named-lines-long-compare.log)
- **交付与下一批**：[普通粉绿签名 EXE](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-GridNamedLines.exe) · [来宾签名 AutoDebug](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-GridNamedLines-AutoDebug.exe)，两者 Authenticode 均为 `Valid`。已在 Win98 `J0001053` 直取 835 B 的 Grid by Example 11，`Header`、`Sidebar`、`Content` 可读、Back 一致，目前同列纵排。下一批用 `grid-template-areas` 排两行三列，核对首行左格为空、Header 和 Content 各跨 250 px、Sidebar 为 120 px，以及后退恢复。Win98 实际出声、声画同步与授权网络视频仍待验收。[下一批脚本](tests/auto-debug/grid-by-example-template-areas-origin.tbs) · [基线日志](build/grid-named-lines-next-areas-vm.log)

## 2026-12-07 · FlexTableRecovery：恢复通用双栏与文件表格

- **根因和实现**：`FlexFixedWrap` 将普通自动高包含块中的 `height:100%` 送进定高判断，导致包装层和其内轴被禁用。改为按父盒高度是否可能确定选择自然或定高路径。`CardPadding` 对横向换行的另一个影响是有效的内边距会取消整个轴。自然高换行现接受显式满宽 `border-box` 和含一个定宽子块的 auto 项，先按外宽分行，再提交内容宽。保留作者的 `var()`、`calc()` 留白与窄宽纵排。默认内部表格行和行组忽略 padding，避免把表头切到第二个盒，保留表格／单元格样式和列停止点。[解析](win32/article.c) · [宽度提交](win32/web_view.c)
- **通用回归**：Win98 SE `J0001039–1041` 依次通过内边距与 auto 侧栏、表格行边界、定高换行。受控侧栏与正文从旧版纵排变为同排，相距 318 px，160 px 宽夹具仍纵排。列坐标、实际链接、窄宽、定高色块与 Back 像素通过，受控夹具三次预期 GET 各一次。现代 Windows 的解析、横向反向定高、原嵌套 Flex/Grid、表格与 Markdown、Grid 单轴回归通过。[通用样张](output/win98-flex-table-recovery-controlled.png) · [来宾侧栏](build/flex-table-recovery-flex_padded_wrap-vm.log) · [来宾表格](build/flex-table-recovery-table_row_boundaries-vm.log) · [来宾定高](build/flex-table-recovery-flex_fixed_wrap-vm.log)
- **保存页**：保留原 CSS 声明；开发机回放 19 次样式请求，About 恢复至 `(650,318)`，文件行 `(38,378)` 恢复两个制表分隔。来宾 `J0001042/1043` 读到文件和 About 坐标 `(33,305)` 与 `(656,56)`，文件表格有三列，README 原图绘出 12,850 个青色像素，页面 Back 坐标、正文像素一致。每次导航各发一次文档、19 份 CSS、头像及 README 原图请求；其中品牌样式仍超过现有解码上限。[桌面](build/flex-table-recovery-replay-desktop.log) · [来宾](build/flex-table-recovery-replay-vm.log) · [分栏](output/win98-flex-table-recovery-github.png) · [原图](output/win98-flex-table-recovery-readme.png)
- **公网直连**：用 20 秒诊断覆盖时，最终签名来宾 `J0001044` 接收了决定双栏的样式，文件和 About 的坐标与保存页一致，Back 正文逐像素一致。最终签名来宾 `J0001047` 用默认 8 秒时，关键 CSS 未下载完整，右栏未通过。两种等待下都有 README 图片重定向目标 DNS 返回 `0.0.0.0` 的记录。20 秒的独立 README 测试 `J0001045` 正文和 Back 通过，原图 0 青色像素。20 秒仅用于诊断，产品默认仍为 8 秒。[默认预算对照](build/flex-table-recovery-default-origin-vm.log) · [最终直连](build/flex-table-recovery-origin-vm.log)
- **成本**：相较 GridAxis，普通粉绿版 `.text` +992 B，EXE +1,024 B 至 5,238,448 B，`.bss/.rdata/.data/.rsrc` 不变，固定像素面、网络和缓存额度不变。只在解析和预排版增加判断。中间版 FlexLayoutRecovery 的 706 行冷缓存旧／新／新／旧观测为首屏 490／445／609／500 ms、完整 5,115／5,450／5,335／5,445 ms，最终签名版 `J0001046` 观测为 445／5,395 ms，通过首屏、续排、ETA、滚动、远端锚点、Back 和切页取消。正文裁区差异局限在 3 px 滚动条，两组结果有波动。[最终长页](build/flex-table-recovery-long-vm.log) 峰值内存、精确交互延迟、重度布局吞吐和 P3 实机仍未测。[静态成本／验签](build/flex-table-recovery-cost.log) · [长页对照](build/flex-layout-recovery-abba.log)
- **交付和后续**：[普通粉绿签名版](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-FlexTableRecovery.exe) · [来宾 AutoDebug](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-FlexTableRecovery-AutoDebug.exe)。下一批用 Grid by Example 7 验收 Grid 命名线。最终版 `J0001048` 现有基线的四块仍同 x=61 纵排，原文和 Back 通过。[命名线基线](build/flex-table-recovery-next-grid-vm.log) 同时继续排查公网默认预算下关键 CSS 到达率。头像行内位置、GitHub README 原图公网链路、Win98 实际音频和同步、授权网络视频及 B 站均尚未通过各自验收。

## 2026-12-07 · GridAxis：三列 Grid 的单轴自动放置

- **实现**：复用 9 位占用掩码。先保留双轴明确的矩形，再按原文顺序摆放固定行项目，各行单独推进列游标。最后按原文处理固定列与全自动项目；如果指定列小于当前游标列，先换一行，再沿指定列找空位。游标以项目起点为准，因此横跨项之后指定同一个起始列时仍能在下一可用行放入。新增状态仅在解析器的栈上，发布后的格位、跨距、缓存和绘制沿用上一版。[实现](win32/article.c) · [文章单测](build/grid-axis-article-run.log) · [六组 Edge 格位对照](build/grid-axis-edge-reference.log)
- **原站**：在无域名规则的 Win98 SE `J0001014` 直连第六例，A 的固定列加自动行由纵排修正为 `A=(61,20)、B=(281,20)、C=(61,114)、D=(171,114)`。A 横跨 210 px，B 背景跨过 10 px 行缝，Back 像素一致。与上轮全明确轴的第五例相比，阅读区逐像素相同。[原站日志](build/grid-axis-origin-vm.log) · [来宾截图](output/win98-grid-axis-origin.png)
- **回归**：来宾 `J0001015–1018` 复验第五、二、四、一例；`J0001019` 和现代 Windows 用同页夹具比较固定行／列与全自动放置，正文坐标和像素一致。保留纵跨末行链接、跨格选区、留白点击、窄宽／重叠回退和 Back 验证，五次预期 GET 各一次。桌面嵌套双轨布局通过。[来宾专项](build/grid-axis-control-vm.log) · [桌面专项](build/grid-axis-desktop.log) · [桌面嵌套栏](build/grid-axis-nested-desktop.log)
- **边界与成本**：三固定列、最多三行、六直属项及原有八候选上限不变。越界、隐式扩列、命名线、负索引、重叠、密排和列主序按原文可读降级。与 GridSpans 普通版相比 `.text` +480 B，`.bss/.rdata/.data/.rsrc` 和 EXE 总长度不变，仍为 5,237,424 B，无新增图面或固定缓冲。[普通版](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-GridAxis.exe) · [AutoDebug](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-GridAxis-AutoDebug.exe) · [签名与段大小](build/grid-axis-cost.log)
- **长页**：Win98 `J0001022–1025` 对同一 706 行冷样本做旧／新／新／旧，首屏／整页观察值分别为 `1,520/6,160`、`1,540/6,160`、`445/6,000`、`495/5,280` ms。四次均通过首屏、续排、ETA、滚动、远端锚点、Back 和切页取消；四处正文对拍只在首屏和续排阶段的 3 px 滚动条滑块有差异。旧固定单列混排 `J0001021` 通过。峰值内存、密集 Grid、精确交互延迟与 P3 未测。[长页计时与像素](build/grid-axis-abba-pixels.log) · [固定单列](build/grid-axis-fixed-vm.log)
- **GitHub 另案复验**：来宾 `J0001026/1027` 均取回仓库原 HTML 和头像，CSS 各有预算失败；列验收中 About 与文件列同 x=33 且离开视口，两次 README 图重定向均在 DNS `0.0.0.0` 结束。README 正文与 Back 通过，原图验收 0 个青色像素；开发机当次系统 DNS 同值。保存页桌面对照中，紧邻的 `GridTrackMath` 与 `CardPadding` 均取 19 次样式、均显示 12,850 个原图青色像素，但 About 从 `(634,210)` 退为 `(30,3552)`；后续 GridAxis 仍落到正文下方。仅在诊断夹具去掉计算型 `padding`，`CardPadding` 恢复右栏；`GridAxis` 的文件列表制表几何恢复，About 仍在下方。优先把两处排版缺口缩成通用夹具，保留计算内边距，分别复验完整 CSS 保存页与原站。[原站](build/grid-axis-github-vm.log) · [旧保存页](build/grid-axis-replay-GridTrackMath.log) · [首次回归](build/grid-axis-replay-CardPadding.log) · [诊断对照](build/grid-axis-github-padding-compare.log) · [主机 DNS](build/grid-axis-github-host-dns.log)
- **左右栏第二断点**：用 `python tests/repository_columns_replay.py <EXE 文件名> images --without-computed-padding` 隔离第一处回归，`FlexViewportTail` 的 About 仍在 `(634,210)`，紧邻的 `FlexFixedWrap` 变为 `(6,3594)`，文件行保持 `(6,270)`，原图仍有 12,850 个青色像素。去掉诊断页所有 `flex-flow` 声明也未令当前版恢复右栏，暂不将第二断点归因于该简写。该对照只改保存页夹具。下一批先排查此处候选轴与纵排回退，再用完整 CSS 复验第一处计算内边距回归。[可复跑入口](tests/repository_columns_replay.py) · [签名版对照](build/grid-axis-github-regressions.log)
- **陌生样本**：第七例 `J0001020` 直连收到 965 B，原文与 Back 通过，四块仍纵排。CSS 用 `grid-template-columns` 与 `grid-template-rows` 的命名线引用跨距，严格模式应复用第六例的坐标、背景和 Back 门槛。此项留作后续通用 Grid 扩展。真实声画、授权网络视频和 P3 未新增验收结果。[样本脚本](tests/auto-debug/grid-by-example-named-lines-origin.tbs) · [来宾基线](build/grid-axis-named-baseline.log)

## 2026-12-07 · GridSpans：Win98 本机三列 Grid 跨格

- **实现**：级联后归并正整数起止线和 `span 1–3`。用 9 位掩码先占明确矩形，随后按源码顺序稀疏放置全自动项。跨列宽度含内部列缝，先算宽度再折行。纵跨行高先接受单行项，再按跨度长度补足不足，内部行缝计入跨度。只对纵跨启用文字与背景边界合并；三路视觉槽及缓存复用，文字、链接、选区仍按源码偏移。带缓存包含跨度，底色可跨缝，留白不增加链接命中区。每页八组、每组六项／三行／2,048 源字节不变。不支持单轴固定放置、负索引、命名线、重叠、复杂项目和过窄布局，原文可读回退。[解析](win32/author_css.c) · [占位](win32/article.c) · [布局](win32/flow_layout.c)
- **公网与回归**：无域名规则，Win98 SE `J0001001` 直连 Grid by Example 第五例，由旧版四块同列，改为 `A=(61,20)、B=(281,20)、C=(61,114)、D=(171,114)`；A 实绘宽 210 px，B 的底色连续跨过 10 px 行缝，Back 正文逐像素一致。`J0001002–1004` 复验第二、第四、第一例。专项 `J0001005` 与桌面：固定坐标、纵跨高度分配、窄宽与冲突降级、空白点击不导航、跨格拖选 `[0,69)`、纵跨链接末行真跳转、Back 对拍，总共四次预期 GET。文章单测、旧固定单列三种模式（`J0001006–1008`）和桌面旧嵌套双轨均通过。[公网日志](build/grid-spans-origin-vm.log) · [公网实屏](output/win98-grid-spans-origin.png) · [专项日志](build/grid-spans-controlled-vm.log) · [专项实屏](output/win98-grid-spans-controlled.png) · [文章单测](build/grid-spans-article.log)
- **签名和固定成本**：[粉绿版](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-GridSpans.exe) 与 [AutoDebug](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-GridSpans-AutoDebug.exe) 签名均为 Authenticode `Valid`。相对 GridLines 普通版 `.text` +2,624 B，`.bss/.data/.rdata/.rsrc` 不变，没有增加图面、视觉槽、缓存或请求配额。没有峰值内存、密集跨格样本、精确交互延迟或 P3 基准。[PE 与验签](build/grid-spans-cost.log)
- **长页对照**：Win98 SE `J0001010–1013` 采用 GridLines／GridSpans／GridSpans／GridLines，706 行同一冷样本的首屏／整页脚本观察时间分别为 `440/5,335`、`495/5,280`、`1,485/6,106`、`1,587/6,325` ms。四次均通过进度、ETA、滚动、远端锚点、Back 与换页取消。四阶段截图与第一轮对拍，差异限前两阶段的 3 px 滑块。样本没有密集跨格，来宾时序有波动，不据此判断提速。[计时与像素](build/grid-spans-abba-pixels.log)
- **下一批**：第六例 `J0001009` 直连收到 750 B，正文和 Back 通过，但 A–D 仍全部在 `x=61`，只通过基线。A 用 `grid-column: 1 / span 2` 固定列但行自动，并非本轮「全自动」或「双轴明确」路径。用现有占位掩码加单轴自动放置，覆盖 CSS 各放置阶段的顺序，不加站点规则。[测试脚本](tests/auto-debug/grid-by-example-span-auto-row-origin.tbs) · [直连基线](build/grid-spans-auto-row-baseline.log)

## 2026-12-07 · GridLines：四条 Grid 放置线独立级联

- **实现**：`grid-*-start/end`、`grid-row`、`grid-column`、`grid-area` 共用四个级联槽。非法语法不覆盖旧值；合法但未支持的命名、跨度或负索引赢得级联后保留可读回退。`var()` 复用原有变量池，获胜简写展开后只更新自己的边；无效替换回初始 `auto`，不恢复更早声明。最终只把可判定的有界数字单格送现有布局，处理仅终线、相邻逆序和相同线，不改文字测量、像素绘制或字符偏移。[解析与级联](win32/author_css.c) · [布局入口](win32/article.c)
- **原站直连**：Win98 SE `J0000989` 取回第二例的 1,205 B HTML，六块从同列修正为 `D A F / E B C`，列坐标 `61/171/281`、行坐标 `20/114`。Back 的坐标和正文像素相同；与上一阶段第四例 `grid-area` 的等价格式对拍，正文像素相同。`J0000990–991` 复验第四例和第一例，未加域名规则。[第二例实屏](output/win98-grid-lines-origin.png) · [来宾验收](build/grid-lines-win98.log)
- **回归**：文章单测覆盖混写、层和 `!important`、变量值、无效声明、负索引及跨度回退。桌面及 Win98 `J0000992` 用同一混写夹具核对底色、六项几何、窄排、跨格拖选、真实链接和 Back，四个页面各一次 GET。Win98 `J0000993–995` 的固定单列空块、纯文字和混排继续通过，桌面嵌套双轨通过。[文章单测](build/grid-lines-article.log) · [桌面混写](build/grid-lines-desktop.log) · [来宾实屏](output/win98-grid-lines-controlled.png) · [嵌套双轨](build/grid-lines-nested-desktop.log)
- **产物与成本**：[签名粉绿版](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-GridLines.exe) 和 [签名 AutoDebug](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-GridLines-AutoDebug.exe) 均为 Authenticode `Valid`。相对 GridArea 普通版 `.text` +1,888 B、`.rdata` +32 B，`.bss` +4,096 B（512 条规则各两个额外的四字节值槽），未扩大规则、表达式、资源请求、图面或视觉行额度。未测峰值内存、Grid 密集页、精确交互延迟或 P3 性能。[签名与段大小](build/grid-lines-cost.log)
- **长页对照**：Win98 SE 706 行无图冷样本，旧／新／新／旧（`J0000997–1000`）从打开前到首次观察到首屏标题、整页完成分别为 `1,595/6,215`、`335/5,560`、`330/5,610`、`495/5,450` ms。首屏、滚动中、页尾、跳走后四阶段与第一次旧版对拍，差异限于前两个阶段的 3 px 滚动条滑块，正文相同。四次均通过续排进度、ETA、远端锚点、Back 与导航取消。样本不含密集 Grid，这些是来宾脚本观察时点，不能据此断言提速或推定 P3 表现。[旧](build/grid-lines-abba-1-vm.log) · [新](build/grid-lines-abba-2-vm.log) · [新复跑](build/grid-lines-abba-3-vm.log) · [旧复跑](build/grid-lines-abba-4-vm.log)
- **下一批**：Grid by Example 第五例 `J0000996` 取回 755 B，A–D 仍全为 `x=61`，仅基线模式通过。正常模式要求 A 在首行横跨两列、B 在右侧纵跨两行，并验证背景跨过 10 px 行缝。下一批先处理有界数字跨度的轨道占用和自然高度，再扩大样本；命名线、负索引、重叠、联合复杂布局仍不承诺。GitHub 原站、实际声画、授权网络视频和实机性能验收状态不变。[第五例入口](tests/auto-debug/grid-by-example-spanning-origin.tbs) · [来宾基线](build/grid-lines-span-baseline.log)

## 2026-12-07 · GridArea：Win98 本机自然高三列、显式格位与自动填充

- **实现**：三条 32–511 px 整数轨支持直接列表及 `repeat(3,Npx)`；先为数字单格 `grid-area` 或成对 `grid-row`／`grid-column` 保留位置，再把全自动项目按源码顺序填空。级联按行、列独立比较。最多六项、三行、2,048 个源码字节，与固定单列共用每页八个候选槽。按每格内容宽在原文顺序测量，按同行最高项发布到已有三路视觉索引；无字符填充，空项及四边内边距只参与几何。链接、拖选和缓存仍以原文及完整布局带为准。[样式](win32/author_css.c) · [解析](win32/article.c) · [投影](win32/web_view.c) · [布局](win32/flow_layout.c)
- **受控验证**：文章单测通过。桌面和 Win98 SE `J0000978` 对拍三个不等宽列、作者级联、带软换行的最高格、空项背景、横纵间距、窄容器及跨度回退。栏缝不触发链接；跨格拖选命中原文 `[0,31)`；链接真实跳转，Back 正文像素一致、无额外 GET。Win98 `J0000981–983` 复验固定单列纯色块、纯文字和混排；桌面嵌套双轨回归通过。[受控来宾图](output/win98-grid-area-controlled.png) · [来宾日志](build/grid-area-guest.log) · [桌面](build/grid-area-desktop.log) · [嵌套栏](build/grid-area-nested-desktop.log)
- **独立直连**：未加网站规则。Grid by Example 第四例 `J0000979` 从纵排修正为 `D A F / E B C`，第一列文字 `x=61`、其余列 `171/281`，两排 `y=20/114`；第一例 `J0000980` 不声明放置，正确为 `A B C / D E F`。两页均 110 px 列步进、Back 坐标及正文像素相同。未将几何通过当成圆角、字体或全 CSS 通过。[第四例](output/win98-grid-area-origin.png) · [第一例](output/win98-grid-area-auto-origin.png) · [原站及旧版回归](build/grid-area-public-and-regression.log)
- **产物与固定开销**：[签名粉绿版](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-GridArea.exe) 与 [签名 AutoDebug](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-GridArea-AutoDebug.exe) 均为 Authenticode `Valid`。相对 GridMixedRows 普通版 `.text` +4,032 B、`.bss` +288 B，`.rdata/.data/.rsrc` 不变。没有扩大图面、视觉槽、资源请求或网络缓冲。峰值内存、密集 Grid 页和 Pentium III 实机性能尚未测。[签名、哈希和段](build/grid-area-cost.log)
- **长页对照**：同一 Win98 SE 来宾、视口及冷访问的 706 行样本 `J0000984–987`，按旧／新／新／旧顺序，首屏及整页脚本观察值为 `385/5,175`、`385/5,280`、`390/5,230`、`440/5,170` ms。首屏、续排、ETA、锚点、Back 和切页取消通过；正文像素相同，差异仅在续排前的滚动滑块。这四次不测 Grid 密集页或精确交互延迟，不支持性能提升结论。[对照日志](build/grid-area-abba-pixels.log)
- **边界及下一批**：格位重叠、跨格、单轴定位、命名线、独立 `grid-*-start/end`、`grid-area` 的变量形式、与其它复杂布局混合均不在本次验收。只用独立 start/end 的第二例，Win98 `J0000988` 直连取得 1,205 B，六项仍同列 `x=61`；Back 一致但仅显式基线模式通过。下一批先实现四边独立级联，默认回归仍要求 `D A F / E B C`，再处理跨度与联合布局。GitHub About／原图、Win98 实际声画与授权网络视频、P3 不因本次 Grid 通过而改变状态。[第二例来宾入口](tests/auto-debug/grid-by-example-longhand-origin.tbs) · [基线日志](build/grid-area-longhand-baseline.log)

## 2026-12-07 · 三列显式 Grid 的公网验收门槛

- [公网回归入口](tests/guest_public_pages.py) 默认要求 Grid by Example 第四例按 `D A F / E B C` 发布，两行分别对齐、列步进 110 px、Back 坐标一致。仅显式指定 `--grid-placement-baseline` 才接受六项纵排的旧版。离线回放已归档的 Win98 SE `J0000971`，确认基线模式通过、默认模式拒绝；合成坐标验证了正确布局通过及 Back 坐标漂移被拒绝。本次只改测试入口，未修改排版、重建 EXE 或提交新来宾任务。

## 2026-12-07 · GridMixedRows：同一固定单列 Grid 混排空块与文字

- **实现**：沿用每页最多八组、每组三轨和 2,048 字节。空项借用相邻原文边界投影为零长度布局带，不增加字符、测量行和点击热区；非空项仍按原文测量、按轨序发布。超高仍按原文显示，不遮住后文。布局缓存继续比较完整几何。[解析](win32/article.c) · [投影](win32/web_view.c) · [布局](win32/flow_layout.c)
- **验收**：文章单测和桌面通过。Win98 SE `J0000968` 验证两个相邻 205 px Grid、三种空项源码边界、页尾空项、拖选、空白点击、真实导航及 Back 像素；三个页面各 1 次 GET。`J0000969/970` 复验原纯文字和纯空块。WPT 公网复验两块 50×25 px 绿块的净空仍为 50 px。[来宾实屏](output/win98-grid-mixed-rows.png) · [混排来宾](build/grid-mixed-rows-mixed-vm.log) · [桌面](build/grid-mixed-rows-desktop.log) · [公网](build/grid-mixed-rows-public-vm.log) · [像素和坐标](build/grid-mixed-rows-public-pixels.log)
- **交付与成本**：[签名粉绿版](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-GridMixedRows.exe) 和 [AutoDebug](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-GridMixedRows-AutoDebug.exe) 均为 Authenticode `Valid`。普通版相对 GridTextRows 的 `.text` +384 B，`.rdata/.bss/.data/.rsrc` 不变；图面、请求、固定缓冲均没有扩容。[签名和段大小](build/grid-mixed-rows-cost.log)
- **长页对照**：同一 Win98 来宾、视口及冷访问的 706 行样本 `J0000973–976`，旧／新／新／旧的首屏和整页探针分别为 `440/5,500`、`385/5,830`、`440/5,560`、`385/6,285` ms。首屏、续排、ETA、锚点、Back 和切页取消均通过；四处正文裁区的差异仅出现在滚动滑块。普通长页不触发混排，不能据此宣称提速。混排密集页、精确交互耗时、峰值内存及 P3 尚未测。[ABBA 对照](build/grid-mixed-rows-abba-pixels.log)
- **陌生页面基线**：Grid by Example 第四例 `J0000971` 直连取得 855 B HTML，六个文字块实际都在 `x=61`，Back 一致；原站要求 `D A F / E B C` 三列两行，列步进 110 px，仍未通过排版。下一批以有界、显式单格 `grid-area`、多项及自然行高为验收，不把静态源码样式、文字可见或 Back 当作布局通过。还需选另一陌生样本复验混排本身。[来宾入口](tests/auto-debug/grid-by-example-placement-origin.tbs) · [严格坐标断言](tests/grid_explicit_placement_pixels.py) · [当前实屏](output/win98-grid-explicit-placement-baseline.png)
- **GitHub 独立直连**：GridTextRows 来宾 `J0000966/967` 分别在主文档 TLS 握手和 TCP 连接超时，均未到 CSS 或图片阶段，不更新 About／README 原图验收状态。Win98 真实有声视频、同步、授权网络样片和 P3 实机边界不变。[GitHub 日志](build/grid-text-rows-bitlxc-public.log)

## 2026-12-07 · GridTextRows：单列固定行轨支持文字和链接

- **实现**：在独立单列 Grid 的最多三条固定像素行轨中，支持各有一条原文硬行的简单直属文字块，整组最多 2,048 字节。先按原文顺序测量，再按分配的轨道发布，原文、链接、选区索引不变。若折行后的自然高度超过某项的可用高度，整组按原文顺序显示，不覆盖后续内容。混合空块与文本、嵌套块、跨格、多列与复杂几何继续可读降级。[解析](win32/article.c) · [投影](win32/web_view.c) · [布局](win32/flow_layout.c)
- **验收**：文章单测、桌面和 Win98 SE 来宾 `J0000958` 通过。三项源顺序 `1/2/3` 分别发布到 `y=171/0/81`，正文在 `y=205` 继续；核对了色块尺寸、空白不跳转、跨项拖选、真实链接、自然溢出、页尾 Grid、Back 像素和零额外 GET。来宾 `J0000959` 复验旧空块，`J0000960` 复验 WPT 两块 50×25 px 及 50 px 净空，`J0000961` 复验 MDN 两张 200 px 原图和 Back。文字轨道本身已走受控来宾，尚无独立新公网样本通过该路径。[实屏](output/win98-grid-text-rows.png) · [来宾](build/grid-text-rows-guest.log) · [桌面](build/grid-text-rows-desktop.log) · [文章单测](build/grid-text-rows-article.log) · [公网复验](build/grid-text-rows-public-regression.log)
- **产物与成本**：[签名粉绿版](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-GridTextRows.exe) 与 [AutoDebug](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-GridTextRows-AutoDebug.exe) 均为 Authenticode `Valid`。相对 GridFixedRows 普通版，PE `.text` +4,064 B、`.rdata` +32 B、`.bss` +160 B，`.data/.rsrc` 不变。复用已有文字测量、视觉行、背景和布局缓存，不增加图面、请求或固定缓冲上限。[段、签名与哈希](build/grid-text-rows-cost.log)
- **长页对照**：同 Win98 SE 来宾、视口、冷访问的 706 行样本 `J0000962–965`，旧／新／新／旧首屏和整页探针为 `435/5,335`、`335/6,000`、`1,535/6,100`、`1,540/6,545` ms。四处正文裁区在排除滚动滑块后像素一致；首屏、续排、ETA、锚点、Back 和取消全部通过。新旧观测区间接近且波动大；普通长页未走新增 Grid 路径，本轮不判断提速或全局无回归。Grid 密集页耗时、精确交互耗时、进程峰值和 P3 未测。[来宾对照](build/grid-text-rows-abba-pixels.log)
- **下一步**：用未参与实现且包含真实文字的公网 Grid 样本复验。再根据样本处理固定轨内空块／文字混排或更通用的轨道组合；仍保留 GitHub 原站 About／README 原图、Win98 有声视频与同步、授权网络视频及 P3 的独立验收门槛。

## 2026-12-07 · GridFixedRows：空色块进入本机固定行轨

- **实现**：单列定宽、最多三条固定像素行轨。简单的 `grid-row`／`grid-column` 单格显式放置先占轨，自动项填入空轨。按轨高和已有 `row-gap` 计算剩余空间，与定高 Flex 共用整数分配。空块只在硬行边界发布绘制区间，不向 EDIT 插入字符、不占链接热区；坐标进入既有布局缓存。每页最多八个候选，并从已有限额扣除视觉区间。带文字项目、多列、跨格、复杂装饰与干扰轴仍可读降级，不等于完整 Grid。[解析](win32/article.c) · [发布](win32/flow_layout.c)
- **验证**：Win98 SE 原站 WPT `J0000945 → J0000949` 从零色块变为两个 50×25 px 绿块，位置 `(185,91)` 和 `(185,166)`（正文裁区），中间净空 50 px，后退像素一致。`J0000950/951` 复验 Flex 居中与 MDN 两张 200 px 原图。受控来宾 `J0000956` 和桌面通过自动／显式混排、奇数余量、居中、空间不足、同偏移连续 Grid、色块点击不跳转、真实链接与 Back，以及 804 px 高块后可以滚到正文。文章单测通过。[实屏](output/win98-grid-fixed-rows-949.png) · [公网像素](build/grid-fixed-rows-public-pixels.log) · [公网来宾](build/grid-fixed-rows-public-final-vm.log) · [受控来宾](build/grid-fixed-rows-controlled-vm.log) · [桌面](build/grid-fixed-rows-desktop.log) · [文章测试](build/grid-fixed-rows-article-result.log)
- **交付与成本**：相对 FlexAlignPosition 普通版，PE `.text` +6,112 B、`.rdata` +32 B、`.bss` +4,416 B，`.data/.rsrc` 不变。不增加图面、请求、缓存和传输缓冲上限。[签名粉绿版](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-GridFixedRows.exe) 与 [AutoDebug](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-GridFixedRows-AutoDebug.exe) 均为 Authenticode `Valid`。[段、签名与哈希](build/grid-fixed-rows-cost.log)
- **普通长页对照**：同一 Win98 SE 来宾、视口和冷缓存样本，706 行 `J0000952–955` 按旧／新／新／旧首屏和整页探针为 `1,540/6,545`、`440/5,335`、`385/5,720`、`550/5,610` ms。首屏、后台续排、ETA、锚点、Back 与取消通过，四处正文裁区一致，仅滚动滑块可不同。样本不经过新增路径，且耗时波动较大，不据此断言提速；固定轨项目密集页耗时、进程峰值及 P3 仍未测。[对照](build/grid-fixed-rows-abba-pixels.log)
- **下一步**：将相同的定高轨机制扩展到有可测量正文的项目；用包含不等行高、链接和自然内容溢出的同页对照，验证行坐标、选区与 Back，再找新的公网样本。GitHub 原站 About／README 原图、Win98 视频真实声画、授权网络视频和 P3 实测的独立验收门槛不变。

## 2026-12-07 · FlexAlignPosition：Win98 本机换行组居中与贴边

- **实现**：限定在已有的定高横向 Flex 路径。`center`、`start/end`、`flex-start/flex-end` 及其 `safe` 写法进入现有级联和布局缓存；`var()` 和 `!important` 共用原路径。内容放得下时，居中向下取整；水平书写中 `start/end` 固定在物理上／下，Flex 边随 `wrap-reverse` 换边。空间不足时保留完整内容及作者行距；不实现 `unsafe`、复杂高度或 Grid 位置对齐。[级联](win32/author_css.c) · [布局](win32/flow_layout.c)
- **验证**：文章单测和桌面位置／分配测试通过。Win98 SE 公网 WPT `J0000929 → J0000934` 从 87 px 紧贴纵排改为 200 px 容器、3×50 px 行组、上下各 25 px，Back 像素一致；`J0000935/936` 复验 `space-around`／`space-between`。来宾受控 `J0000939/940` 另外验证 37 px 奇数余量、反向逻辑边与 Flex 边、正反向空间不足、单组、点击、选区、后退和每页一次 GET。[Win98 截图](output/win98-flex-align-center-934.png) · [原站日志](build/flex-align-position-public-vm.log) · [原站像素](build/flex-align-position-public-pixels.log) · [受控来宾](build/flex-align-position-vm.log) · [桌面](build/flex-align-position-desktop.log)
- **交付与成本**：普通版较 FlexDistribute 的 PE `.text` +512 B、`.rdata` +64 B，`.bss/.data/.rsrc` 不变；不增加固定布局表、图面、请求或缓存额度。两份 EXE Authenticode 均为 `Valid`： [粉绿普通版](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-FlexAlignPosition.exe) · [AutoDebug](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-FlexAlignPosition-AutoDebug.exe) · [段、签名和哈希](build/flex-align-position-cost.log)。
- **普通长页对照**：同来宾、视口、冷访问的 706 行样本，`J0000941–944` 按旧／新／新／旧首屏与整页探针为 `495/5,770`、`385/5,885`、`1,645/6,545`、`390/5,669` ms。四处正文裁区一致，首屏／续排时仅滚动滑块可不同；ETA、滚动锚点、Back 和取消通过。样本不触发新增路径且耗时波动较大，不能推导提速或稳定退化。细分交互耗时、峰值内存和 P3 未测。[耗时和像素对照](build/flex-align-position-abba-pixels.log)
- **下一批基线**：Win98 `J0000945` 直连新 WPT 双轨 Grid，取回 827 B HTML，正文与 Back 通过，但两块绿色方块均未画出。验收要求每块 50×25 px、两行之间净空 50 px。先隔离空色块、固定轨高和显式放置，再决定如何复用现有跨轴余量计算；不加站点规则。[脚本](tests/auto-debug/wpt-grid-align-between-origin.tbs) · [来宾](build/flex-align-position-grid-baseline-vm.log) · [像素门槛](tests/grid_align_content_wpt_pixels.py)。GitHub 原站 About 与 README 原图、Win98 视频真实声画、授权网络视频和 P3 实测仍单独验收。

## 2026-12-07 · FlexDistribute：跨轴的 `space-around` 与 `space-evenly`

- **实现**：两个分配值加入现有 `align-content` 层叠，复用定高行组与布局缓存。按实测占高扣掉作者 `row-gap`，用一个累计分子分配剩余像素；边缘和内部空区不改变文字、选区或点击坐标。单组居中，负余量不缩正文。未改变固定轴、图面、请求和资源缓存的额度；位置对齐和 Grid 仍有降级。[层叠](win32/author_css.c) · [行组发布](win32/flow_layout.c)
- **验证**：原站 `space-around` 的 Win98 来宾 `J0000925 → J0000926` 由 87 px 紧贴纵排变为 210 px 容器，两端各 10 px、组间各 20 px，Back 像素一致。旧 `space-between` 原站 `J0000927` 保持 25 px 组间距。受控来宾 `J0000928` 和桌面验证 37 px 奇数余量、反向 `space-evenly`、单组居中、空间不足、拖选、点击和后退，五条路径各 1 个 GET。文章单测和旧 between/反向换行桌面回归通过。[Win98 截图](output/win98-flex-space-around-926.png) · [原站日志](build/flex-distribute-public-vm.log) · [受控来宾](build/flex-distribute-vm.log)
- **静态成本与交付**：较 FlexSpaceBetween 普通版，PE `.text` +896 B、`.rdata` −32 B、`.bss` +960 B，`.data/.rsrc` 不变。960 B 是两套现有视觉索引为每个轴的首末留白各保留一个区间。未增加 CSS 规则大小、图面或资源缓冲。两份 EXE 的 Authenticode 均为 `Valid`。[普通版](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-FlexDistribute.exe) · [AutoDebug](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-FlexDistribute-AutoDebug.exe) · [段、签名与哈希](build/flex-distribute-cost.log)
- **普通长页对照**：同视口、同冷缓存的 706 行样本，Win98 SE `J0000930–933` 按旧／新／新／旧得到首屏及整页探针 `491/5,611`、`1,655/6,275`、`495/5,500`、`1,650/6,655` ms。首屏、续排、页尾、跳转目标的正文像素一致，仅滚动条滑块可能不同。ETA、锚点、Back 和切页取消通过。该样本不触发分配路径，不能由此判断提速或稳定退化；细分交互延迟、峰值内存和 P3 未测。[对照](build/flex-distribute-abba-pixels.log)
- **下一批基线**：WPT `align-content_center.html` 的 Win98 直连 `J0000929` 成功取回 HTML 和样式，实际仍为 87 px 高的紧贴纵排，Back 一致。预期 200 px 容器、三个 50 px 高项目无额外组间距、上下各 25 px。[来宾脚本](tests/auto-debug/wpt-flex-align-center-origin.tbs) · [日志](build/flex-distribute-center-baseline-vm.log) · [像素验收](tests/flex_align_content_wpt_pixels.py)。GitHub 原站双栏与 README 原图、Win98 真实视频声画和 P3 实测仍独立验收。

## 2026-12-07 · FlexSpaceBetween：Win98 本机分配跨轴剩余空间

- **实现**：`align-content` 独立参与 CSS 层叠，支持 `var()`、`!important`、初始值和无效声明处理。无复杂装饰的定高横向换行复用正／反序行组；按实际行高和既有 `row-gap` 扣除空间，再把正余量用累计整数除法分到组间。只有一组时贴跨轴起点；空间不足时保留可读内容和原行距。缓存容器底色的起止边界；不增加字符、文字热区、网络配额或像素面。上限仍为 8 项、每行 3 项、1,024 px 声明高度、2,048 字节的轴跨度；其他分配值和 Grid 暂不实现。[层叠](win32/author_css.c) · [发布](win32/flow_layout.c)
- **Win98 SE 功能**：WPT 直连 `J0000912 → J0000917`，容器从 87 px 纠正为 200 px，三块各高 50 px，组间各 25 px；Back 正文像素一致。正向及反向原站样本 `J0000918–919` 通过数字方块对拍。来宾 `J0000920` 和桌面专项验证 25/26 px 奇数余量、反向次序、空间不足、反向单行顶部底色和 Back、留白点击、拖选及每路仅一次 GET。文章单测通过，桌面嵌套首次未等到导航，单独重跑通过。[Win98 截图](output/win98-flex-space-between-917.png) · [原站日志](build/flex-space-between-public-vm.log) · [受控来宾](build/flex-space-between-vm.log) · [桌面复跑](build/flex-space-between-nested-desktop-retry.log)
- **交付和静态成本**：较 FlexReverseWrap 普通版 `.text` +1,888 B、`.rdata` +192 B、`.bss` +2,400 B，`.data/.rsrc` 不变。两种构建 Authenticode 均为 `Valid`。[签名粉绿版](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-FlexSpaceBetween.exe) · [签名 AutoDebug](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-FlexSpaceBetween-AutoDebug.exe) · [段、签名与哈希](build/flex-space-between-cost.log)
- **普通长页对照**：同视口、同冷缓存的 706 行样本来宾 `J0000921–924`，旧／新／新／旧首屏正文与整页完成探针分别为 `1,535/6,599`、`495/5,280`、`1,595/6,380`、`490/5,445` ms。四处正文裁区一致，仅滚动条滑块可能不同；进度、ETA、锚点、Back、切页取消通过。样本不触发 `space-between`，脚本计时不能证明提速或稳定回退；精确交互时延、进程峰值和 P3 未测。[像素和耗时](build/flex-space-between-abba-pixels.log)
- **下一批基线**：未适配的 `align-content_space-around.html` 由 Win98 `J0000925` 取回 HTML 和外链 CSS。仍是 87 px 高的紧贴纵排，而非 210 px 容器、三块各 50 px、两端各 10 px、两道组间各 20 px；Back 一致。[直连日志](build/flex-space-between-around-baseline-vm.log) · [来宾入口](tests/auto-debug/wpt-flex-align-around-origin.tbs) · [像素断言](tests/flex_align_content_wpt_pixels.py)。GitHub 原站双栏／README 原图、Win98 有声视频与同步、P3 实机仍需独立验收。

## 2026-12-07 · FlexReverseWrap：定高 Flex 反向换行

- **实现**：Win98 本机在原文顺序下测量一次，仅倒序发布视觉行组，同组横向次序不变；较短项在该组底部对齐。源码行号、选择区、链接字符与背景坐标各自保留。最多八项、每组三项、轴跨度 2,048 字节；复用原行表与视觉索引，只有行组描述放到栈上。仍需明确高度、无复杂装饰，且声明高度恰好容纳行组与行距；余量分配、自动高度和嵌套反向轴未实现。[规划](win32/web_view.c) · [发布](win32/flow_layout.c)
- **验证**：文章级联测试和桌面窗口通过。Win98 SE 受控 `J0000910` 的前两项在 `y=60/70`，后两项在 `y=0`；跨组拖选保留原文区间，留白不触发导航，链接和 Back 均通过，每路只发一次 GET；`J0000911` 复测正向及几何不匹配的纵排回退。[桌面](build/flex-reverse-wrap-desktop.log) · [反向](build/flex-reverse-wrap-vm.log) · [正向](build/flex-reverse-wrap-forward-vm.log)
- **公开样本**：WPT `flex-flow-003.html` 的 Win98 直连 `J0000902 → J0000908` 由纵排改为 100×100 方块，红色像素 `5,800 → 0`；对应区域和正向 WPT `J0000909` 逐像素一致，能核对数字顺序 `1 2 / 3 4`，Back 正文一致。没有域名规则。[照片](output/win98-wpt-flex-reverse-wrap-908.png) · [来宾日志](build/flex-reverse-wrap-public-vm.log) · [重跑像素断言](tests/flex_wrap_wpt_pixels.py)
- **交付与静态成本**：普通版相对 FlexFixedWrap 的 PE `.text` +1,888 B、`.rdata` −32 B、`.bss/.data/.rsrc` 不变；没有新增固定像素面、网络请求额度或缓存配额。两份 EXE 的 Authenticode 均为 `Valid`。[签名粉绿版](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-FlexReverseWrap.exe) · [签名 AutoDebug](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-FlexReverseWrap-AutoDebug.exe) · [段、验签与 SHA-256](build/flex-reverse-wrap-cost.log)
- **普通长页对照**：Win98 SE 706 行混合字号样本同视口、同冷缓存按旧／新／新／旧跑 `J0000913–916`，从 `before-open` 到首屏标题／整页可用探针为 `1,540/6,325`、`440/5,174`、`1,541/6,271`、`1,556/6,541` ms。四处正文裁区一致，仅滚动条滑块可能不同；进度/ETA、跨页锚点、Back、切页取消均通过。样本不触发反向换行，脚本计时波动不能证明提速；特定轴的精确耗时、交互时延、进程峰值和 P3 性能未测。[像素与耗时](build/flex-reverse-wrap-abba-pixels.log) · [开发机嵌套布局回归](build/flex-reverse-wrap-nested-desktop.log)
- **下一批基线**：未适配的 WPT `align-content_space-between.html` 在 Win98 SE `J0000912` 直连成功取得 HTML 和外链 CSS；现有三块顶边 `340/369/398`，每块高 29 px，容器背景高 87 px，Back 一致。目标是 `200 px` 容器内三个 `50 px` 高块在 `0/75/150` 位置；必须核对两端和两条缝。[来宾日志](build/flex-reverse-wrap-align-content-baseline-vm.log) · [基线截图](output/win98-flex-align-content-baseline-912.png) · [坐标断言](tests/flex_align_content_wpt_pixels.py)。GitHub 原站双栏／README 原图、Win98 出声与同步及 P3 实机仍单独验收。

## 2026-12-07 · FlexFixedWrap：Win98 本机排出定高两列两行

- **实现**：`flex-flow` 的方向和换行成员各自参加层叠，支持省略值、任意顺序、变量和独立长属性覆盖。定高横向换行复用旧 Flex 宽度分组；直系项需可确定高度，行高和行距之和与容器声明高度吻合才提交。空出的高度延伸背景和视觉索引，不延长文字热区或添加文本。复杂几何、剩余跨轴空间和反向换行仍降级。没有新增图面或资源配额。[级联](win32/author_css.c) · [行规划](win32/web_view.c) · [发布和缓存](win32/flow_layout.c)
- **验证**：开发机文章、嵌套 Flex/Grid、定高样张通过；Win98 SE 样张 `J0000900` 通过两行 60 px 间距、早停背景、留白不导航、实际点击与 Back / 请求计数。原站 WPT `J0000898 → J0000901` 从纵排露红改为 `100×100` 两列两行绿方块，正文区纯红像素 `5,800 → 0`，Back 像素一致。MDN 纵向 Flex 贴底 `J0000903` 复测通过。GitHub 保存回放旧、新两版均有 12,850 个截图目标色像素，但 About 均没有进入右栏；这是未通过的独立用例，不算原站验收。[来宾样张](build/flex-fixed-wrap-vm.log) · [原站日志](build/flex-fixed-wrap-public-vm.log) · [对拍](build/flex-fixed-wrap-public-pixels.log) · [WPT 实屏](output/win98-wpt-flex-fixed-wrap-901.png) · [旧回放](build/flex-fixed-wrap-repository-baseline.log) · [新回放](build/flex-fixed-wrap-repository-current.log)
- **产物与静态成本**：相对 FlexViewportTail，普通版 PE `.text` +3,328 B、`.rdata` +32 B、`.bss` +3,872 B（含两组视觉索引的最坏空间），`.data/.rsrc` 不变。签名均为 `Valid`。[签名粉绿版](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-FlexFixedWrap.exe) · [签名 AutoDebug](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-FlexFixedWrap-AutoDebug.exe) · [段与签名](build/flex-fixed-wrap-cost.log)
- **首屏对照**：Win98 SE 同视口、同冷缓存的 706 行长文按旧／新／新／旧运行 `J0000904–907`。从脚本 `before-open` 至首屏标题／整页完成探针分别为 `440/5,500`、`1,587/6,489`、`440/5,833`、`1,534/6,270` ms。首屏、续排、页尾、跳转目标四处正文裁区一致，差异只在滚动条滑块。四轮的 ETA 重绘、滚动位置、远端锚点、Back 和导航取消均通过。此样本未触发定高换行；时序波动不能证明提速或稳定回退，交互精确耗时、进程峰值和 P3 实机未测。[旧 1](build/flex-fixed-wrap-abba-1-vm.log) · [新 1](build/flex-fixed-wrap-abba-2-vm.log) · [新 2](build/flex-fixed-wrap-abba-3-vm.log) · [旧 2](build/flex-fixed-wrap-abba-4-vm.log)
- **下一批**：未适配的 WPT `flex-flow-003.html` 来宾 `J0000902` 直连，正文、Back 通过但依旧纵排且有 5,800 个纯红像素。下一步处理换行行组的跨轴反序，同时保留源顺序选区、真实点击和可读回退；不能只用红底消失来证明四项顺序排对。GitHub 原站原图、Win98 视频出声和音画同步仍待独立验证。[脚本](tests/auto-debug/wpt-flex-flow-reverse-origin.tbs) · [当前基线图](output/win98-wpt-flex-wrap-reverse-baseline-902.png)

## 2026-12-07 · FlexViewportTail：Win98 本机给纵向 Flex 分配短页余量

- **实现**：页面级 `display:flex; flex-direction:column; min-height:100%` 在已有明确高度链下，若三个直属在流块中只有中间块增长，就复用 Grid 的视觉间距与中段背景终点。接受可验证的整数增长、自然基准，以及不定主轴下按内容取值的 `0%`（例如 `flex:1`）。分数因子、多项增长、重排、自动边距、非自然基准和限高等不走此路径；`max-height` 只作级联后的伸展保护，不代表任意盒限高已实现。不插入字符或新增图面、行流、缓存或请求配额。[解析](win32/article.c) · [CSS 级联](win32/author_css.c) · [共用发布](win32/flow_layout.c)
- **受控验收**：签名新版 Win98 SE `J0000891`：页脚末像素 `y=687 → 455 → 687`，点击真实链接后 Back 恢复 `687`；中段底色延伸，空白不导航，限高样本保持自然位置 `223`。700 行长页与普通纵排的页尾坐标、正文像素相同；首屏未提前发布尾块，五个 URL 各取一次。开发机 Flex、旧 Grid、嵌套 Flex/Grid、文章级联均通过。[入口](tests/grid_viewport_tail_autodebug.py) · [来宾](build/flex-viewport-tail-vm.log) · [桌面嵌套](build/flex-viewport-tail-nested-desktop.log) · [解析回归](build/flex-viewport-tail-article.log)
- **原站**：MDN Flex 页脚 `J0000890 → J0000892`，来宾文字位置 `y=216 → 531`，页脚底面到屏幕 `y=687`。页眉和正文上部不变，页脚平移 315 px 后自身像素一致，Back 裁区一致。原 Grid 页脚在 `J0000893` 复验通过。没有为 MDN 加域名规则。[Flex 实屏](output/win98-flex-viewport-tail-mdn-892.png) · [像素比较](build/flex-viewport-tail-mdn-pixels.log) · [直连回归日志](build/flex-viewport-tail-public-vm.log)
- **成本与交付**：相对 GridViewportTail 普通版，PE `.text` +800 B、`.rdata` +32 B、`.bss` +2,048 B（512 条作者规则多一个限高槽），`.data/.rsrc` 不变。同一 706 行无图冷样本、同视口 ABBA `J0000894–897`，首屏标题/整页脚本观测为旧 `496/5,721`、新 `1,640/6,495`、新 `496/5,940`、旧 `1,595/6,434` ms；四阶段正文裁区一致，差异仅在滚动条滑块。ETA、锚点、Back 和取消通过。样本不含贴底 Flex，未测精确交互时长、进程峰值和 P3 实机，不作提速结论。[对照](build/flex-viewport-tail-abba-pixels.log) · [段大小/签名](build/flex-viewport-tail-cost.log) · [签名粉绿版](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-FlexViewportTail.exe) · [签名 AutoDebug](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-FlexViewportTail-AutoDebug.exe)
- **下一批基线**：未适配的 WPT `flex-flow-002.html` 在 `J0000898` 直连 1,182 B 文档，正文与 Back 通过，但四个绿块纵排，右侧有 5,800 个纯红像素，未通过两列两行绿方块的视觉门槛。下一步拆分 `flex-flow` 简写级联与定高换行几何，分阶段用行列位置和红底像素验收，不加站点规则。GitHub 原图和 Win98 视频真实声画仍为独立验收项。[脚本](tests/auto-debug/wpt-flex-flow-wrap-origin.tbs) · [来宾日志](build/flex-viewport-tail-wpt-next-vm.log) · [基线截图](output/win98-wpt-flex-flow-wrap-baseline-898.png)

## 2026-12-07 · GridViewportTail：Win98 本机排出短页贴底页脚

- **实现**：页面级单列 Grid 在根、`body` 与普通包装块的明确 `height:100%` 链下，可用 `min-height:100%; grid-template-rows:auto 1fr auto` 排三个直属在流块。高度声明按作者级联判定，变量可展开，胜出的不支持高度会断开这条链。实际 EDIT 排版区比自然文档高时，只在尾块前插入视觉间距并延长已有中段背景；不添加字符、命中区、图面或请求额度。长页不移动尾块，也不裁掉普通末行。未支持的几何保持可读。[解析](win32/article.c) · [发布与布局缓存](win32/flow_layout.c) · [正文接入](win32/web_view.c)
- **受控与回归**：最终签名版来宾 `J0000882` 在 580 px 排版区的页脚末像素为屏幕 `y=687`；AutoDebug 请求改为 360 px（EDIT 实际 348 px）后为 `y=455`，还原和 Back 均回到 `687`。断链样本自然结束于 `223`；700 行长页与断链对照在底部的坐标和正文像素一致。空白命中、真实链接、首屏未排到页尾、五次预期 GET 和 Back 不重复 GET 通过。开发机受控、既有卡片等高、AutoDebug 脚本边界及文章解析单测通过。调试高度不是发行版窗口缩放功能。[入口](tests/grid_viewport_tail_autodebug.py) · [最终来宾](build/grid-viewport-tail-vm.log) · [桌面](build/grid-viewport-tail-desktop.log) · [解析](build/grid-viewport-tail-article.log)
- **原站对拍**：无站点规则。MDN Grid Sticky Footer 从旧版 `J0000879` 到最终 `J0000883`，页脚文字在阅读区 `y=216 → 531`、页脚表面末像素到屏幕 `y=687`。平移 315 px 后页脚裁区逐像素一致，页眉和正文上部不变，Back 裁区一致。`J0000884` 复验 MDN 卡片的两张 200 px 原图与 Back。[来宾截图](output/win98-grid-viewport-tail-mdn-883.png) · [像素对照](build/grid-viewport-tail-mdn-pixels.log) · [两次原站日志](build/grid-viewport-tail-public-vm.log)
- **成本**：相对 GridCardStretch 普通版，PE `.text` +2,880 B、`.bss` +2,080 B，`.rdata/.data/.rsrc` 不变。来宾同一 706 行无图冷样本 ABBA `J0000885–888`：首屏标题/整页完成的脚本观测为旧 `550/5,829`、新 `1,595/6,544`、新 `440/4,786`、旧 `440/5,336` ms。四个阶段的截图差异只在滚动条滑块，续排进度、ETA、锚点、Back 和取消通过。样本不含贴底 Grid，来宾计时有波动，不能据此推断贴底路径耗时或性能改善；交互延迟、进程峰值和 P3 实机未测。[ABBA 像素和计时](build/grid-viewport-tail-abba-pixels.log) · [PE 和签名](build/grid-viewport-tail-cost.log)
- **交付与下一批**：[签名粉绿版](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-GridViewportTail.exe) · [签名 AutoDebug](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-GridViewportTail-AutoDebug.exe)，均 Authenticode `Valid`。下一样本是 [MDN Flex 版](tests/auto-debug/mdn-flex-sticky-footer-origin.tbs)：`J0000889` 在 TLS 握手超时，复跑 `J0000890` 直连成功，内容和 Back 通过但页脚仍在阅读区 `y=216`；未通过贴底。下一步先做纵向单增长项的可验证余量分配，复用本批视觉间距，无须扩大资源预算；再用不同来源或未参与实现的结构复验。GitHub README 原图、Win98 真实音画和授权网络视频仍为独立验收项。[TLS 日志](build/grid-viewport-tail-flex-next-vm.log) · [Flex 基线](build/grid-viewport-tail-flex-retry-vm.log)

## 2026-12-07 · GridCardStretch：Win98 本机对齐同行卡片页脚

- **实现**：支持伸展的外层 Grid 先测各栏自然高度，只将符合 `max-content Npx 1fr` 结构的短卡末块延后，并把卡片根背景伸至同行底部。复用原文偏移、视觉行调度和颜色表面；不插空行、不用额外位图、不修改标题和图片高度。无页脚卡片只延伸根背景；`align-items:start/center`、单项尾行、空间不足及混合内轴保留旧行为。不宣称一般 Grid 行轨、任意子盒伸展或整页 Sticky Footer。[解析](win32/article.c) · [分栏](win32/web_view.c) · [行发布与布局缓存](win32/flow_layout.c)
- **受控回归**：Win98 SE 旧版 `J0000866` 短卡和高卡页脚 `y=108/180`，最终签名版 `J0000868` 均为 `180`。原标题起点、图片下正文位置、下一排位置不变；三轨含无尾块背景、倒序、`start/center` 和窄宽回退通过。点击留白不导航，跨栏拖选、点击真链接及 Back 坐标和像素通过；两版各 13 次预期 GET，Back 无新增 GET。相同 EXE 通过桌面受控、图片行、自动轨道、嵌套 Flex/Grid；解析单测覆盖显式 `auto`、非伸展项和同样式尾块。[入口](tests/grid_card_stretch_autodebug.py) · [旧来宾](build/grid-card-stretch-baseline-vm.log) · [最终来宾](build/grid-card-stretch-vm.log) · [桌面](build/grid-card-stretch-desktop.log) · [解析](build/grid-card-stretch-article.log)
- **原站**：Win98 `J0000869` 直连 MDN 图文卡片，无站点规则。右卡首排 45 px 页脚由屏幕 `y=[437,482)` 移至 `[508,553)`，页脚自身像素一致；两张首排 JPEG 仍各 200 px，左栏和下一排选取区域没有像素变化。Back 对拍通过；另一张 MDN 自适应卡片样本 `J0000870` 的双栏与 Back 也通过。卡片边框等不要求与 Edge 像素一致。[旧图](output/win98-grid-card-stretch-mdn-864.png) · [新图](output/win98-grid-card-stretch-mdn-869.png) · [像素比较](build/grid-card-stretch-mdn-pixels.log) · [原站日志](build/grid-card-stretch-public-vm.log)
- **成本**：相对 GridImageTrack 普通版，PE `.text` +1,824 B、`.bss` +640 B（含扩大原分带标记、两组表面终点），`.rdata/.data/.rsrc` 不变。没有增加图面、视觉行容量或请求额度。来宾同一 706 行无图冷样本 ABBA `J0000875–878`：旧首屏/整页 441/5,115、1,429/6,155 ms；新 551/5,170、441/5,390 ms。四阶段正文裁区相同（不含滚动条），进度、ETA、锚点和取消通过。这里只测首屏与完成脚本观察时点，样本不含伸展卡片；卡片密集页成本、峰值内存、精确交互延迟和 P3 实机未测。[ABBA](build/grid-card-stretch-abba-pixels.log) · [PE/签名](build/grid-card-stretch-cost.log)
- **交付与下一步**：[签名粉绿版](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-GridCardStretch.exe) · [签名 AutoDebug](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-GridCardStretch-AutoDebug.exe)，均 `Valid`。MDN Sticky Footer `J0000879` 在新版仍为正文可读、Back 一致但页脚未贴底（阅读区 `y=216`），下一批单独测试可确定的 `html/body/容器` 百分比高度链与 `auto 1fr auto`。要同时覆盖短页贴底、长页正常滚动、窗口高度变化和 Back，不以坐标强推覆盖长内容。[来宾基线](build/grid-card-stretch-sticky-next-vm.log) · [Edge 参考](build/grid-sticky-footer-edge-reference.json)。GitHub 原站问题、Win98 真实声画和授权网络视频仍需独立验收。

## 2026-12-07 · GridImageTrack：确定图片行高与位图居中裁切

- **实现**：单列 `grid-template-rows: max-content Npx 1fr` 先确认 3–4 个直系在流项目。第二个是 `height:100%` 的图片才应用固定行高；隐藏项不占轨，后续出现匿名文本、显式放置、重排或超限则不提交。`object-fit:cover` 只在已确定双轴时启用。JPEG、普通 PNG、Adam7 和 GIF 首帧将居中裁区直接送原缩放器；JPEG 据裁后尺寸选缩放档，Adam7 就地压缩裁区。旧 PNG/GIF/渐进 JPEG 与 SVG 对拍通过，图片复用可用同一 URL 的压缩字节，但不同 fit 不共享像素。不增图面、缓存或请求限额。[样式](win32/author_css.c) · [解析](win32/article.c) · [像素裁切](src/image.c) · [回归](tests/grid_image_track_autodebug.py)
- **Win98 与桌面**：同一 120×60 四色图，来宾旧版 `J0000856` 把显式 60×60 图拉伸，Grid 的无确定高度版本仅 30 px；新版 `J0000857` 正确裁出中间两色，区域各 30×60，后续文本 `y=54→84`，显式放置回退仍为 30 px。相同 URL 的 `cover` 与默认 `fill` 同页分别画对；整个测试各 7 次 GET，Back 无 GET 且内容像素一致。[旧](build/grid-image-track-baseline-vm.log) · [新](build/grid-image-track-vm.log) · [受控对照](output/win98-grid-image-track-comparison.png) · [四类图片像素](build/grid-image-track-codecs.log)
- **原站与纠正**：Win98 `J0000858` 直连 MDN 图文卡片，首排两张 JPEG 的屏幕裁区由 195/196 px 改为各 200 px，正文接在相同高度，Back 一致。`J0000859` 保留前一 MDN 卡片样本的自适应双栏。使用同为 608 px 内容宽的 Edge 作开发参考：第二排两张图的起点为 573.3 和 530.1 px，确实应随独立标题而不同；上轮不该把该偏移定为故障。真正未补的是卡片整行等高与 `1fr` 余量推页脚。此次未实现通用行轨、缺图行占位、非居中位置或 SVG cover。[Win98 原站](output/win98-grid-image-track-mdn.png) · [像素行](build/grid-image-track-mdn-pixels.log) · [来宾日志](build/grid-image-track-public-vm.log) · [Edge 尺寸](build/grid-image-track-edge-reference.json)
- **成本**：相对 GridAutoRepeat 普通版，`.text` +3,072 B、`.rdata` +96 B、`.bss` +4,096 B，`.data/.rsrc` 不变。静态增加来自两条 CSS 属性的固定规则存储；逐页图片面和网络槽均不扩容。来宾 `J0000860–863` 同一 706 行无图样本冷缓存 ABBA，旧首屏／整页 1,617/5,719、440/5,005 ms，新 440/5,610、1,643/5,339 ms；正文四阶段像素（排除滚动条）一致，ETA、续排、后退和取消通过。此用例不测裁切成本，小样本也不能证明全局提速。[ABBA](build/grid-image-track-abba-pixels.log) 峰值、精确交互与 P3 性能未测。[段／签名](build/grid-image-track-cost.log)
- **交付**：[签名粉绿版](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-GridImageTrack.exe) · [签名来宾版](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-GridImageTrack-AutoDebug.exe)，均 `Valid`。下一批验证等高卡片与 `1fr` 剩余行高分配，优先复用现有视觉行和脏矩形、不在正文插空行。另一种结构的陌生 [MDN Sticky Footer](tests/auto-debug/mdn-sticky-footer-origin.tbs) 在来宾 `J0000865` 同源样式取回且文字/Back 通过，但页脚仍在阅读区 `y=216`，没有贴底；Edge 参考在其 580 px 视口贴底。这个百分比高度链与卡片同行等高分别立项，不算样式通过。[新增像素门槛和基线](build/grid-image-track-pixels-and-next-vm.log) · [来宾实屏](output/win98-grid-sticky-footer-baseline.png)。其它 GitHub 原站、有限 JS/WSS、Win98 真实音视频及 Pentium III 的验收边界不变。

## 2026-12-07 · GridAutoRepeat：Win98 本机按容器宽度选择卡片列数

- **实现**：支持 `repeat(auto-fill|auto-fit, minmax(Npx, 1fr))` 的 1–3 轨。按直接容器内容宽与列隙一次求解；`auto-fill` 保留空轨，`auto-fit` 折叠完全空的轨与关联间隙。剩余像素尽量均分，尾轨吸收余数。新旧 `gap` 名称共用同一层叠槽。计算在图片拟合与行发布前完成，复用已有三路视觉行流及轴边界，不增加页结构字段、布局槽、像素面、缓存或请求限额。[CSS 入口](win32/author_css.c) · [排版入口](win32/web_view.c)
- **受控验证**：桌面与来宾最终 `J0000850` 通过：宽度 `329→330 px` 从一轨变两轨；501 px 容器下 `auto-fill` 两个可见项间隔 170 px，`auto-fit` 折叠空轨后变为 255 px；三轨按最高项发布下一行，尾部内边距与选区共享坐标，超过三轨纵排。第三栏的真实链接点击与跨栏拖选通过，Back 正文像素一致；七个预期 GET、Back 无 GET。文章测试验证 `var()`、旧 gap 别名层叠以及支持边界。普通版桌面 Grid、Flex 嵌套和发布行回归也通过。[回归入口](tests/grid_auto_repeat_autodebug.py) · [来宾](build/grid-auto-repeat-vm.log) · [受控实屏](output/win98-grid-auto-repeat-controlled.png)
- **无站点规则的原站**：MDN 卡片 `J0000841→J0000847` 原来两个标题段坐标 `(41,20)/(41,147)`，本机新排版为 `(41,20)/(301,20)`；Back 坐标和正文裁区像素一致。MDN Layout Cookbook 固定双轨 `J0000848` 补上原先漏掉的旧 `grid-gap:10px`，横纵间距相应变化，仍通过原站对拍；daisyUI `J0000849` 价格仍同排并通过 Back。MDN 卡片的等高和底部对齐、作者边框与半透明页脚仍未达到原样；这里只验收自动分栏而非完整样式。[原站日志](build/grid-auto-repeat-public-vm.log) · [MDN 上旧下新](output/win98-grid-auto-repeat-mdn-comparison.png)
- **成本**：相对 AxisPadding 普通版 `.text` +1,472 B、`.rdata` +32 B，`.bss/.data/.rsrc` 不变；不增加常规滚动的分轨或表达式求值。706 行无自动轨的冷缓存 ABBA `J0000851–854`，旧首屏/整页 495/4,785、440/5,061 ms，新 440/4,840、440/5,116 ms；四个正文裁区在排除滚动条滑块后逐像素相等，ETA、续排、后退和取消无功能差异。样本波动大且不是重度网格页，不据此声称提速或证明全局无回归。[ABBA](build/grid-auto-repeat-abba-pixels.log) 峰值内存、精确交互耗时和 P3 实机仍未测。[段／验签](build/grid-auto-repeat-cost.log)
- **交付与下一批**：[粉绿签名版](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-GridAutoRepeat.exe) · [来宾 AutoDebug](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-GridAutoRepeat-AutoDebug.exe)，均 `Valid`。固定多轨、一般 `minmax()`、三轨居中、跨格、复杂排序、非像素最小宽度和内轴三轨仍降级。下一批基线取未参与实现的 [MDN 图文卡片](tests/auto-debug/mdn-card-rows-origin.tbs)：最终版来宾 `J0000855` 直连，确认外层双栏、两张原站 JPEG 在首屏可见且 Back 像素一致；第二行不同高度的标题让两张图起点错开，首行短卡页脚未贴行底。后续分别处理内层显式行轨、图片拟合和等高页脚，不把此基线当作完整原版样式通过。[基线日志](build/grid-auto-repeat-next-card-rows-vm.log) · [实屏](output/win98-grid-auto-repeat-mdn-card-rows.png)。GitHub About/README 原图、Win98 真实音频／同步和授权网络视频、P3 性能的独立门槛不变。

## 2026-12-07 · AxisPadding：Win98 本机将共享留白应用到整个 Flex/Grid 轴

- **实现**：同组顶部内边距和前一个纵向 Flex 项的间距先于所有轨道；末组最高轨之后才应用底部内边距。支持双项 Flex、多行双轨 Grid、受支持的换行 Flex 和嵌套双项轴。窄宽不成立时按原文顺序合回块边界；布局缓存、试排回滚及 Back 共用轴元数据。保留 192 个稀疏边界和 128 个着色节点；不增加视觉行流、请求或缓存配额。[解析](win32/article.c) · [轴规划](win32/web_view.c) · [行发布](win32/flow_layout.c)
- **最终签名版 Win98**：`J0000835–838` 的主、跨组与纵向 Flex 7 px 间距、同文改样式缓存、609 行首屏/续排/Back 全通过。同一组左右项在最终来宾均为 `y=359`；窄宽纵排，留白不跳转，正文链接和 Back 像素通过。`J0000839/840` 的 MDN Layout Cookbook 双轨后换行和 daisyUI 价格同排均通过；daisyUI 徽标底色和内联 SVG 仍未修。MDN 卡片例在此构建仍纵排。[主](build/axis-padding-final-main-vm.log) · [多组](build/axis-padding-final-multi-vm.log) · [缓存](build/axis-padding-final-cache-vm.log) · [续排](build/axis-padding-final-stream-vm.log) · [公网](build/axis-padding-final-public-vm.log) · [旧／新截图](output/win98-axis-padding-comparison.png)
- **成本**：相对 BlockPadding 普通版，`.text` +5,984 B、`.bss` +4,544 B，其余对照段不变。706 行冷缓存 ABBA `J0000842–845` 相对导航前探针：旧首屏/整页 441/5,005、440/4,950 ms，新 441/5,386、441/4,840 ms。首屏／续排／页尾／链接目标正文在排除滚动条滑块后像素一致，ETA、锚点、Back、取消通过。测量波动不支持加速或无回归结论；峰值内存、精确点击耗时及 P3 未测。[段／验签](build/axis-padding-final-cost.log) · [ABBA](build/axis-padding-final-abba-pixels.log)
- **交付**：[粉绿普通签名版](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-AxisPadding.exe) · [来宾 AutoDebug](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-AxisPadding-AutoDebug.exe)。下一批用 MDN 卡片验证宽度驱动的自动轨。

## 2026-12-07 · BlockPadding：Win98 本机计算纵向内边距

- **实现**：非空、自然高度的在流阅读块（含已支持的独立 Grid/Flex 项）支持已解析成整数像素的 `padding-top` / `padding-bottom`。块闭合从内向外合并边界；子外边距遇到内边距后不能与盒外间距折叠，向外相邻正外边距仍取较大值。透明子块把内边距交给最近的着色祖先，不额外创建表面；嵌套底面只画到自己的边界。空白不插入字符或行，正文、图像、选区、点击和历史仍读同一套几何。普通行、并排栏和已有浮图/表格发布共用边距事件换算。空块、固定高度、垂直百分比、复杂表格/多列以及与整个横向轴共用的起止边暂留降级。[解析](win32/article.c) · [坐标和绘制](win32/flow_layout.c)
- **旧／新对拍**：Win98 SE `J0000806/807`，嵌套盒文字从 `y=34` 移到 `y=57`；外底面从 24 px 增至 78 px，内底面 36 px；两轨原先同高，新版按各自内边距相差 9 px。透明子块的彩色祖先覆盖 11/16 px 留白；点留白不跳、点文字导航，Back 像素相同。`J0000813` 同 URL/同文只换顶部内边距，第二次 GET 后 `y=31→62`、底面高 `42→73`，没有复用失效的行坐标。`J0000814` 保留 64×44 原图，上下恰各 13/17 px，Back 图像与底面逐像素一致。最终桌面相同三专项和既有文章、卡片、底面、Grid、Flex 两端项、图片专项通过。[旧／新截图](output/win98-block-padding-comparison.png) · [主回归](build/block-padding-vm.log) · [缓存](build/block-padding-cache-vm.log) · [图片](build/block-padding-image-vm.log)
- **无站点规则的原站**：daisyUI `J0000808` 继续加载 607,371 B 外链 CSS，价格与标题仍同排，`y=120→136`，Back 像素一致；徽标底色和内联 SVG 未修。APG `J0000809` 既有网格和 Back 通过。另用未参与实现的 GOV.UK Design System 折叠示例验收：旧 `J0000811` 首行 `y=32`，新 `J0000815` 为 `y=47`，准确体现作者 `padding-top:15px`；折叠时正文裁区与旧版相同，展开两次位置和 Back 像素一致。中间 `J0000812` 曾在取得 HTTP 字节前握手失败，独立记录，不当作排版失败。[daisyUI 实屏](output/win98-block-padding-daisyui.png) · [daisyUI/APG](build/block-padding-public-vm.log)（其 GOV.UK 断言仍是旧基准）· [GOV.UK 新回归](build/block-padding-govuk-final-vm.log) · [实屏](output/win98-block-padding-govuk.png)
- **成本**：用两项边界索引替换每行重复的三个间距字段，单行记录省 2 B；复用 192 个稀疏边界，新增固定 128 个着色节点，不增网络、布局行、图面或缓存配额。相对 FlexBetween 普通版，`.bss` **−12,320 B**，`.text` +2,656 B、`.rdata` +32 B，`.data/.rsrc` 不变。706 行 Win98 SE ABBA `J0000816–819` 从导航前标记到首屏/整页，旧为 1,595/5,225 和 495/4,840 ms，新为 1,540/5,336 和 440/4,785 ms。正文裁区一致；续排中只有滚动条滑块像素不同，ETA、首屏续排、锚点、Back、取消均通过。样本有明显时延波动且非密集 padding 页面，不断言提速或无回归；峰值内存和 P3 未测。[段和签名](build/block-padding-cost.log) · [ABBA](build/block-padding-first-abba-pixels.log)
- **产物与后续**：[签名粉绿 EXE](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-BlockPadding.exe) · [签名 AutoDebug](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-BlockPadding-AutoDebug.exe)，均 `Valid`。下一批验证同一横向轴的外层盒：把可确定的共同上边距/内边距放到轴开始前，闭合留白放到最高栏之后，不能当作首尾源序项自己的内边距；用不同高度的 Flex/Grid、窄宽回退及陌生原站对拍。同时保留 GitHub 原站 About／README 图、Win98 有声视频和 P3 性能的独立验收门槛。

## 2026-12-07 · FlexBetween：Win98 本机两项分居行首与行尾

- **实现**：`justify-content:space-between` 不再误归成末端对齐。支持单行、源序、可度量的两个直接子项（包括原本行内的标签）；按直接容器内容宽、各项尺寸与外侧余量分居两端，现有 `gap` 仍是最小间隔。自然宽度用本机发布字体的整行度量，保留指定尺寸及已支持的伸缩；不会靠强压文字装进栏。固定高度、硬换行、无法可靠度量、内边距导致复杂几何或超限退回源序。单项换行包装先提交该项已求出的横向盒，再为内部两项发布左右行流，不新增视觉槽。正常绘制、选区、命中和缓存仍使用同一组坐标。[级联与输入](win32/article.c) · [预排版](win32/web_view.c)
- **Win98 对照**：同 384 px 样张，旧版 `J0000796` 标题／价格是 `(17,29)`、`(17,58)`，新版 `J0000791` 是 `(17,29)`、`(262,29)`。扩展 `J0000795` 验证固定宽度项目及外边距、居中单项包装内的两端分布、110 px 窄宽和硬换行纵排、跨栏拖选及栏缝空白不跳转，单击链接实际导航，Back 内容裁区逐像素相同。桌面两专项、旧三链接、嵌套 Flex/Grid、图片拟合及文章单测均通过。[受控旧版](build/flex-between-baseline-matched-vm.log) · [受控新版](build/flex-between-vm.log) · [扩展交互](build/flex-between-extended-vm.log) · [嵌套旧回归](build/flex-between-nested-desktop.log)
- **无站点规则的公网验收**：daisyUI Pricing Card 同一外链 CSS（607,371 B），旧版 `J0000797` 的 `Premium`/`$29/mo` 为 `(257,120)`、`(257,226)`；新版 `J0000792` 和 `J0000802` 为 `(257,120)`、`(569,120)`，新版 Back 位移与正文像素一致。原站测试现在明确检查同排，不能再只凭能找到文字就报样式通过。徽标底色、通用纵向内边距与内联 SVG 未修。Tailwind `J0000793` 紫底卡片和 APG `J0000794` 双栏、右图独立解码（218×196）及 Back 均保持。[原站同排验收](build/flex-between-origin-final-vm.log) · [原站截图](output/win98-flex-between-daisyui.png) · [旧版](build/flex-between-daisyui-old-vm.log) · [Tailwind/APG](build/flex-between-public-vm.log) · [APG 像素](build/flex-between-apg-pixels.log)
- **性能**：比 `CssThemeSelectors` 普通版 `.text` +1,600 B，`.rdata/.data/.bss/.rsrc` 不变。只为符合条件的项目测量，复用原有线程缓冲；未增布局容量或网络额度。706 行 ABBA `J0000798–801`，旧版首屏 546/576 ms、整页 4,946/4,866 ms，新版首屏 506/512 ms、整页 4,961/4,747 ms。四个正文裁区相同，ETA、滚动锚点、Back 和取消通过；不据少量样本断言加速，未测峰值或 P3 实机速度。[ABBA](build/flex-between-first-abba-pixels.log) · [PE／验签](build/flex-between-cost.log)
- **后续与产物**：下一批从通用纵向内边距入手，区分盒内留白、外边距与独立徽标。Pico CSS 样本 `J0000803` 公网 TCP 超时，未取得文档，不能判定布局；先用独立受控样张与可达的原站复验。仍保留 GitHub 原站双栏／图片、Win98 有声播放与同步等验收门槛。[粉绿签名版](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-FlexBetween.exe) · [签名 AutoDebug](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-FlexBetween-AutoDebug.exe)，均 `Valid`。

## 2026-12-07 · CssThemeSelectors：真实主题级联与编译期转义键

- **实现**：`:where(:root)` 使用唯一的显式或隐含根，本身零权重；裸 `:root` 保留伪类权重。类名和 ID 的 ASCII 简单／十六进制转义在编译时解码（含十六进制终止空白），使用同一字节键完成存在性过滤与分桶。带 `/`、冒号、逗号等工具类不干扰分组。未知、非 ASCII 转义和超限分支仍触发普通逗号组原子回退。不增站点规则、步骤、键区或网络额度。[源码](win32/author_css.c) · [单测](build/css-theme-selectors-article.log)
- **Win98 对拍**：旧版 `J0000779` 保留普通级联胜者，但默认根主题与三个含转义的选择器案例均无色。新版 `J0000780` 五个色块、正文位置及 Back 与手写 RGB／无转义对照逐像素一致，两个文档各发一次 GET。桌面同一对拍、OKLCh 旧样张、外链 CSS 预算与层叠、相邻/后续兄弟及属性命中通过，GCC 静态分析通过。[旧版](build/css-theme-selectors-baseline-vm.log) · [新版](build/css-theme-selectors-vm.log) · [截图](output/win98-css-theme-selectors-controlled.png) · [外链](build/css-theme-selectors-external-desktop.log) · [选择器轴](build/css-theme-selectors-axis-desktop.log)
- **原站**：daisyUI `J0000781` 取回相同 607,371 B 原站 CSS，定价区可见白色底面 `#ffffff` 和主题正文色 `#18181b`（裁区从各零像素变为 532,527 和 2,030），仍无黄色徽标，标题／价格仍上下堆叠，内联图标未修；Back 对拍逐像素相同。Tailwind `J0000782` 四个紫底卡片未回退；APG `J0000783` 双栏坐标、右侧 218×196 原图独立解码像素和 Back 再通过。[来宾原站](build/css-theme-selectors-public-vm.log) · [截图](output/win98-css-theme-selectors-daisyui.png) · [像素对照](build/css-theme-selectors-origin-pixels.log)
- **性能**：相对 `CssOklch`，PE `.text` +800 B，`.rdata/.bss/.data/.rsrc` 不变，未引入每元素解码。同一 706 行 ABBA `J0000784–787`：旧版首屏 539/549 ms、整页 5,269/4,894 ms；新版首屏 546/544 ms、整页 5,331/4,834 ms。四处文字裁区完全相同，首屏优先、滚动、ETA、锚点、切页取消通过；后台期滑块长度随已发布行数变化。样本有限，不能据此断言性能无回归，复杂选择器密集耗时、峰值内存和 P3 未测。[ABBA](build/css-theme-selectors-first-abba-pixels.log) · [PE、签名与哈希](build/css-theme-selectors-cost.log)
- **后续**：用不依赖外链样式的 384 px 样张固定标题/价格缺口：`J0000788` 的 Grid 对照在两侧同一行，带直属标题和行内价格的 `display:flex;justify-content:space-between` 则在同一 X 上下排列，Back 可复现。下一轮先支持能放下的两项原生同排，不把 `space-between` 混同为 `end`；布局、命中和原文选区仍共享位置，超窄／超出子集保留可读回退。[最小样张](tests/flex_space_between_autodebug.py) · [来宾](build/flex-space-between-baseline-vm.log)。
- **GitHub 原站进展**：`J0000789/790` 都已通过主文档 TLS 并下载约 262 KiB HTML，不再卡在入口。两次各有 CSS 单响应限制或共享等待取消；`J0000789` 的 About 在第 132 行（未与 README 同屏），因此双栏失败。`J0000790` 的 README 正文和 Back 通过，头像确实解码；两次 README 大截图都在 `raw.githubusercontent.com` DNS 返回 `0.0.0.0` 后停在 TCP 之前。本次同一开发机系统 DNS 同样返回 `0.0.0.0`，未修改解析配置；这两次不是图像解码失败，也不能据此排除别的网络问题。关于双栏，先对比分组缺失的样式与保存页，不只扩大网络等待或缓冲。[来宾日志](build/css-theme-selectors-github-vm.log) · [主机 DNS](build/css-theme-selectors-github-host-dns.log)
- **产物**：[粉绿签名版](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-CssThemeSelectors.exe) · [签名 AutoDebug](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-CssThemeSelectors-AutoDebug.exe)，均验签 `Valid`。声画同步、B 站和 P3 没有新增验收证据，长期目标继续。

## 2026-12-07 · CssOklch：本机颜色转换，分离主题级联缺口

- **实现**：支持不透明绝对 `oklch()` 的文字、底色和边框，含百分比、角度单位、显式不透明 alpha 和有界 `var()`。常量在作者声明编译时换算，变量通过原计算样式路径；绘制仍只读 ARGB。Q20 定点使用四分之一正弦表与 255 个线性 sRGB 量化阈值，避免目标机的三角函数、幂函数和逐像素转换。色域外按线性通道裁剪，不冒充感知色域映射；不支持相对颜色、`none`、指数和半透明。以普通旧版为基线 `.text` +4,144 B、`.rdata` +1,520 B，`.data/.bss/.rsrc` 不变；没有新增缓冲、颜色槽或网络配额。[实现](win32/author_css.c) · [表生成](demo/bake_oklch.py) · [PE 段和验签](build/css-oklch-cost.log)
- **正确性**：文章单测覆盖十六进制参考、变量、层叠、角度、非法值和下一页清理；GCC 静态分析及桌面截图对拍通过。Win98 旧版 `J0000769` 四处色块及文字/边框缺色，新版 `J0000770` 与离线算出的 sRGB 对照页正文像素一致，坐标和 Back 不变，两份文档各请求一次。[文章单测](build/css-oklch-article.log) · [桌面](build/css-oklch-desktop.log) · [来宾基线](build/css-oklch-baseline-vm.log) · [来宾新版](build/css-oklch-vm.log) · [截图](output/win98-css-oklch-controlled.png)
- **原站**：daisyUI `J0000772` 同版 607,371 B 作者 CSS 到齐，定价区正文、后退通过，但相对 `J0000768` 比较的正文裁区**逐像素相同**，没有补上原站缺色。保存的同名 CSS 可见缺口分别在默认主题组 `:where(:root),[data-theme=light]` 和 `.bg-base-100,.bg-base-100\/50`（含转义工具类）；初始 HTML 根没有 `data-theme`。现有 `:where()` 只接受属性组合，也不支持该选择器转义；下一步做两个最小对照分开验证级联，再复验定价区。标题/价格、纵向 padding 和内联 SVG 仍须单独核验。Tailwind `J0000773` 四个紫底卡片及 Back 继续通过；APG `J0000774` 双栏、Back 和独立 SVG 的 218×196 图像像素一致。不以这些通过项代替 daisyUI 原站效果。[原站日志](build/css-oklch-public-vm.log) · [daisyUI 图像对照](build/css-oklch-daisyui-pixels.log) · [APG 独立原图](build/css-oklch-apg-pixels.log)
- **性能与交互回归**：同一 706 行样张 `J0000775–778` ABBA，旧版首屏 514/509 ms、整页 5,079/5,129 ms，新版首屏 529/509 ms、整页 4,874/4,909 ms。四处文字裁区一致，后台运行时滑块有发布进度带来的像素差别；进度、ETA、锚点、Back 和切页取消均通过。单次新版 `J0000771` 首屏曾为 1,721 ms，不能据有限样本宣称加速或稳定无回归。该长页量的是常规路径，颜色密集开销、进程峰值和 P3 实机未测。[ABBA](build/css-oklch-first-abba-pixels.log) · [单跑](build/css-oklch-first-vm.log)
- **产物与未完成项**：[粉绿签名版](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-CssOklch.exe) · [签名 AutoDebug](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-CssOklch-AutoDebug.exe)，两者验签 `Valid`。GitHub 原站双栏和 README 图、Win98 实际有声播放与同步、B 站及 P3 没有新增验收证据，长期目标保持进行中。

## 2026-12-07 · CardTheme：通用主题变量与计算内边距

- **实现**：`padding` 简写及物理长属性复用原定点长度解析，支持带变量的 1–4 边、括号内空格、`em/rem` 和百分比式；简写只编译一个变量表达式入口，每边独立级联。同一元素如果多边来自同一份简写，只展开、解析一次；百分比继续按内容盒宽求值，旧 `em/ex` 转换不再误吞计算标记。仅左右接入盒几何，上下已解析但未进入通用高度。裸 `:host` 在普通文档不可能命中，编译时跳过这一已知分支，保留同组 `:root`；不实现 Shadow DOM、`@supports` 或 LAB 调色。不增加站点规则。[实现](win32/author_css.c) · [文章单测](build/card-theme-article.log) · [回归入口](tests/card_padding_autodebug.py)
- **对拍**：Win98 `J0000751` 的旧版四张卡片都少 16 px 左内边距；`J0000755` 的 `CardPadding` 与固定像素版的四个坐标/截图/Back 一致。加入 `:root,:host` 的样张后，`CardPadding` 在 `J0000760` 同时缺底色和留白；最终签名 `CardTheme` 在 `J0000761` 与固定像素版再度逐像素一致，X 为 17/287、Y 为 0/44，两次预期文档 GET。桌面相同对拍、层优先级和非法值单测、静态分析通过；旧块底面、透明图片、Flex 栏缝和原生回退在中间版 `J0000754` 通过。[来宾基线](build/card-theme-baseline-vm.log) · [来宾新版](build/card-theme-vm.log) · [桌面](build/card-theme-desktop.log) · [截图](output/win98-card-theme-controlled.png)
- **原站**：只有内边距的 `CardPadding` 在 Tailwind 来宾 `J0000757` 与旧版正文像素一致。保存页诊断排除容量耗尽：新版、旧版均只有 27/256 个变量名，130→132/512 条规则；变化是主题变量由未绑定变为有值。最终版 `J0000764` 直连原站两份样式后，四块底面为 `#8d54ff`，白色编号可见，横纵间隔均为 16 px；Back 坐标和内容像素一致。不宣称还原圆角、上下 padding 或其它示例。curl 原站脚本的 `Project overview` 标记在同日新旧版 `J0000758/759` 均缺，虽均解码了标志但未通过该视觉验收；待按现有网页内容重新建立稳定标记。[旧保存页](build/card-padding-tailwind-replay.log) · [新保存页](build/card-theme-tailwind-replay.log) · [原站截图](output/win98-card-theme-tailwind.png) · [curl 新旧对照](build/card-padding-curl-baseline-vm.log)
- **成本与产物**：相对 `GridTrackMath` 普通版，PE `.text` +96 B、`.rdata` +64 B，`.data/.bss/.rsrc` 不变；不增加规则、表达式、背景面、像素缓冲或网络额度，不在重绘中解析。本轮不凭桌面或 VM 推断 P3 性能，进程峰值未测。[成本/签名/哈希](build/card-theme-cost.log) · [普通粉绿版](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-CardTheme.exe) · [AutoDebug](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-CardTheme-AutoDebug.exe)，均签名 `Valid`。
- **交叉回归**：`J0000767` 直连 W3C APG，四份样式到齐，原图右侧呈现尺寸从 258×232 改为 218×196；与单独抓取的原始 SVG 以白底解码结果逐像素相同，标题 `(291,108)`、图 `(548,179)`，Back 保持位置与正文像素。`J0000766` 受控 706 行长页于 560 ms 检到首屏、5,345 ms 检到整页；同样本上一版为 549 / 4,784 ms，四处正文裁区无变化，ETA、锚点、后退和取消均通过。单次时间样本不能断言加速或无回归。[APG](build/card-theme-apg-verified-vm.log) · [独立原图](build/card-theme-apg-pixels.log) · [长页](build/card-theme-first-vm.log) · [对拍](build/card-theme-first-pixels.log)
- **下一组陌生页**：冻结同一签名版后，用未适配的 daisyUI Pricing Card 在来宾 `J0000768` 建立基线：作者 CSS 607,371 B 到齐，定价正文、锚点和 Back 通过，但底色未呈现，窄卡片中的标题和价格仍纵排，内联图标也未正确呈现。源样式使用 `padding:var(--card-p,1.5rem)`，底色变量为 `oklch()`。下一轮分开以受控样张复现通用纵向 padding、颜色函数和标题/价格几何，再复验原站；不能把脚本的正文通过当成视觉通过。其它卡片的 WebP 此次停在源/策略路径，不据此断定解码失败。[入口](tests/auto-debug/daisyui-pricing-card-origin.tbs) · [来宾日志](build/card-theme-daisyui-baseline-vm.log) · [截图](output/win98-card-theme-daisyui.png)

## 2026-12-07 · GridTrackMath：本机双轨支持计算轨宽

- **实现与边界**：`grid-template-columns` 双轨可混用普通尺寸、`em/rem`、定点 `calc()` 与嵌套 `var()`；支持变量替换后为 `repeat(2, …)` 的模板。字号项在发布前折叠；百分比以直接容器宽度计算。每轨仍为 16 位，沿用既有表达式区、宽度求值、图片拟合和视觉槽。保持对除零、显式放置、三轨和过窄轨道的可读回退。不支持自动重复或一般 `minmax()`。[源码](win32/author_css.c) · [文章单测](build/css-grid-track-math-article.log)
- **验收**：Win98 旧版 `J0000743` 的计算轨宽纵排；新版 `J0000744` 的 521 px 六卡片样张中，`8rem` 加 `calc(100% - 8rem - 20px)` 与固定 `160px 341px` 两轨匹配，X 为 1/181、Y 为 0/69/138，坐标和正文像素一致；Back 逐像素恢复，只有两次预期文档请求。桌面也通过计算轨宽和计算间距对拍、原 Grid 和嵌套 Flex。来宾 `J0000745/746` 复验跨栏选择、图片、链接、窄宽回退、锚点、ETA 和取消。[来宾基线](build/css-grid-track-math-baseline-vm.log) · [新版来宾](build/css-grid-track-math-vm.log) · [桌面](build/css-grid-track-math-desktop.log) · [截图](output/win98-grid-track-math.png)
- **性能**：对上一版 `CssGapMath` 的普通粉绿版，PE `.text` +512 B、`.rdata` +32 B，`.bss/.data/.rsrc` 不变，没有增加内存缓冲或请求配额。新轨宽版长页用同脚本于 549 ms 检到首屏、4,784 ms 检到 706 行完成，四处正文裁区与原版像素一致。上一批 `GridRows` 对 `CssGapMath` 的 ABBA `J0000737–740` 首屏分别为旧版 540/506、新版 502/541 ms；整页旧版 4,170/4,851、新版 5,342/4,776 ms，四轮 ETA、位置和正文像素均通过。未复现此前 1,644 ms 的首屏，但样本不足以定量宣称加速或无回归；进程峰值和 P3 未测。[ABBA 第1轮](build/css-gap-math-first-abba-1-GridRows.log) · [第2轮](build/css-gap-math-first-abba-2-CssGapMath.log) · [第3轮](build/css-gap-math-first-abba-3-CssGapMath.log) · [第4轮](build/css-gap-math-first-abba-4-GridRows.log) · [像素](build/css-gap-math-first-abba-pixels.log) · [轨宽版长页](build/css-grid-track-math-first-vm.log) · [段成本](build/css-grid-track-math-cost.log)
- **原站**：无站点规则直连 Tailwind 的 Gap 文档 `J0000741/747/749/750`，主文档 332,568 B，两份作者样式均取回。Basic example 的四个编号在来宾 1024×768 截图分别为 `(262,337)`、`(742,337)`、`(262,377)`、`(742,377)`，后退像素不变。GridRows、CssGapMath、GridTrackMath 均已并排；不据此声称修复了该网站的 `calc()` 或完整样式，原例彩色卡片底面和部分留白仍缺。Garth 的 CSS 变量文档 `J0000742` TCP 超时；APG `J0000748` 再过原图、双栏和 Back。下一轮在陌生样本复现背景颜色和盒内间距，分清颜色语法、层叠和布局缺口。GitHub 原站、Win98 真实声画、B 站和 P3 未新增结论。[Tailwind 旧版](build/css-gap-math-tailwind-old-vm.log) · [间距版](build/css-gap-math-tailwind-new-vm.log) · [轨宽版与 APG](build/css-grid-track-math-public-vm.log) · [原站截图](output/win98-tailwind-gap.png)
- **产物**：[粉绿签名版](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-GridTrackMath.exe) `AA6167AA466410801EE0DFB97CAFB0E6B0F0E0C6714D39A3FBD95138DEDD2BFB` · [签名 AutoDebug](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-GridTrackMath-AutoDebug.exe) `9A98DB53656A0D6521AD5B9524D068B9993D2C51944435AEFFFFDBF3D5C8E4F4`，均 `Valid`。

## 2026-12-07 · CssGapMath：计算间距的 Grid 在 Win98 本机恢复双栏

- **实现**：尺寸和行列间距接入有类型的 16.16 定点乘除，按乘除优先级解析并保留 `min/max/clamp`、嵌套 `var()`。`rem` 取根字号、`em` 取当前未舍入字号。只依赖字号的式子直接求值，4,096 种字号的循环测试不耗尽固定 2,048 槽；像素子式提前折叠，只有允许百分比的尺寸仍推迟到父内容宽度确定后。现有每节点 12 B 不变，不在绘制或滚动时重新解析。除零、异型加减和长度相乘按支持边界处理；不支持长度除长度、百分比间距或超出有符号 16.16 的乘除。媒体条件语法不变。[实现](win32/author_css.c) · [单测](build/css-gap-math-article.log)
- **功能**：旧版来宾 `J0000727` 将计算间距页排成单列，新版 `J0000731` 与固定像素页同为 X=1/278、Y=0/69/138 的两列三行，正文裁区像素完全一致，Back 复现原坐标和像素，只发两次预期文档 GET。`J0000732` 的跨栏拖选、点击、图片拟合和窄宽回退通过。签名普通版桌面 Grid 首次未导航到样本，单跑旧/新两版均通过；嵌套 Flex、外链 CSS 也通过。[Win98 截图](output/win98-css-gap-math.png) · [来宾](build/css-gap-math-vm.log) · [桌面 Grid](build/css-gap-math-grid-desktop-retry.log) · [Flex](build/css-gap-math-flex-desktop.log) · [外链 CSS](build/css-gap-math-external-desktop.log)
- **性能与回归**：与 GridRows 普通版比 PE `.text` +2,016 B，`.bss/.rdata/.data/.rsrc` 无变化，未增加网络、固定缓冲或渲染槽配额。同脚本 Win98 长页旧版 `J0000734`／新版 `J0000733` 在脚本起点后分别于 519／1,644 ms 检到首屏、5,249／5,254 ms 检到 706 行完成；四处正文裁区像素一致，续排、ETA、锚点、Back、导航取消均通过。首屏这一对样本差异明显，尚不能分离调度波动或判断稳定回归，需要重复对照；进程峰值和 P3 实机未测。[旧版](build/css-gap-math-first-baseline-vm.log) · [新版](build/css-gap-math-first-vm.log) · [像素](build/css-gap-math-first-pixels.log) · [段成本](build/css-gap-math-cost.log)
- **原站与产物**：`J0000736` 直连 W3C APG，复验四份作者样式、原图在文右的 258×232 RGB 和 Back；其它未支持 SVG 仍在。Pico `J0000735` 再次 TCP 超时，未进入 HTML/CSS，不能把六卡片受控通过当作 Pico 原站通过。下一批选可连通、此前未用来调规则的样本复验作者 CSS 计算和分栏；GitHub 原站布局、视频真实声画和 P3 独立验收仍开放。[原站日志](build/css-gap-math-public-vm.log) · [签名粉绿版](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-CssGapMath.exe) `8C3E82A1C863C2D32C849D49FC8B42231AC0A39C695BD1F8DB23159B0601045B` · [签名 AutoDebug](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-CssGapMath-AutoDebug.exe) `ABF09B9F3EFEBAF068CE4D167EC635BCCE63A347D12FE547BC6ACD0F3A110AAA`，均 `Valid`。

## 2026-12-07 · 六卡片 Grid 的 CSS 计算间距缺口已复现

- **受控基线**：现有签名粉绿 `GridRows-AutoDebug` 未重编。六张卡片在 1024 px 媒体条件下，使用 `gap:40px 35px` 时排成两列三行；Win98 SE `J0000727` 的 X 坐标为 1/278 px、行起点 Y 为 0/69/138 px。用相同根字号 20 px、经 `var()` 间接引用 `1rem`、乘数 `4`/`3.5`、再除以 `2` 得到等价间距时，全部退回 X=1 px 的单列。开发机也复现。两环境均只发两次预期文档 GET；计算间距页可阅读，Back 保持六个坐标与内容像素。未修改浏览器、内存或请求配额，未计性能改善。[可复跑测试](tests/grid_gap_math_autodebug.py) · [来宾](build/grid-gap-math-baseline-vm.log) · [桌面](build/grid-gap-math-baseline-desktop.log)
- **公网独立检查**：GitHub `Bitlxc/TimeBridge-AI` 来宾 `J0000723/724` 均在 TCP 已连通后等约 14.9 秒，于主文档 TLS 握手超时；这次请求未到 CSS、About 坐标和 README 图片流程，不等于此前的图片请求问题。Pico CSS Examples 来宾 `J0000725` 公网 TCP 连接超时（WSA 10060），未取回主文档或作者样式，所以不确认原站卡片几何，也不把本地用例冒充原站验收。[GitHub 日志](build/github-gridrows-dec07-vm.log) · [Pico 原站日志](build/pico-examples-gridrows-baseline-vm.log) · [原站复跑](tests/auto-debug/pico-examples-grid-origin.tbs)
- **下一批验收**：在现有 CSS 表达式槽和资源预算内支持长度乘除数值、正确运算顺序、根字号和非法输入回退。关闭 `--baseline` 后须通过同坐标、同像素及 Back，再复验现有 Grid/Flex 和首屏续排；网络恢复后另验新的公网样本。Win98 真实出声、GitHub 原站双栏和 README 原图仍单独验收；P3 实机性能后置。

## 2026-12-07 · 定位 Win98 声卡缺驱动，视频入口保住正文

- **来宾诊断**：现有 VMware 已启用声卡。签名 [waveOut 探针](tests/test_wave_audio.c) 在 Win98 SE `J0000720` 只读确认 `PCI\VEN_1274&DEV_1371&SUBSYS_13711274&REV_02` 已枚举，类别 `Unknown`、无 `Driver` 绑定；`waveOutGetNumDevs=0`，44.1 kHz 立体声 PCM16 查询和实际打开均返回 `2`。桌面同一探针查询成功、消费全部 111,616 帧，20 次取消回收通过。没有更改 VMX、来宾注册表或安装驱动。Creative 官方 Windows 95/98 AudioPCI 候选 `epw9xup.exe`（下载编号 259）要求许可确认，尚未下载、核验具体设备匹配或安装。[来宾探针](build/wave-device-inventory-vm.log) · [桌面探针](build/wave-device-inventory-host.log)
- **用户行为**：在开发版的本地视频入口和 `video:http(s)://` 地址入口统一前置检查设备。无设备时，中文来宾状态栏显示「未检测到音频设备，无法播放视频」；不抢网页的网络连接，不开文件选择器或视频子窗。旧播放器线程仍检查设备，覆盖打开期间的设备变化。AutoDebug 只有网络视频开发版允许 `OPEN video:http(s)://…`，非 HTTP(S) 的视频参数仍拒绝；不增加网页自动播放或文件型脚本入口。
- **功能证据与成本**：最终签名开发版来宾 `J0000722` 在 187 行页面的原阅读位置发起视频，视频 GET 为 0，浏览器保持可操作；状态提示截图可见，前后正文与点击新页面再 Back 的正文逐像素一致。该来宾任务覆盖网络入口；桌面覆盖本地文件选择、帧像素、暂停、播放结束、20 次进入/退出、网络缓冲取消及返回阅读。无声路径在创建播放窗口前即退出，避免原两个 640×360×32 bpp 播放 DIB 的 **1,843,200 B** 像素存储，不是进程峰值实测；未改变常规 Reader、播放缓冲或资源配额。[Win98 回归](build/video-no-audio-win98.log) · [截图](output/win98-video-no-audio.png) · [桌面本地](build/video-no-audio-local-desktop.log) · [桌面网络](build/video-no-audio-network-desktop.log) · [脚本校验](build/video-no-audio-script-desktop.log)
- **构建与门槛**：[网络视频开发版 AutoDebug](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-NetworkVideoDev-AutoDebug.exe) SHA-256 `97D0DE89CDAFA83737CCA1DBA5D5C77E9F0067A531AA95C3570085CB6516989A`；[探针](build/test_wave_audio.exe) `B24F4FA0CE6ECF2FD39ECE45962E55B31769A2C5C5475B78640843F58D6B5D7C`，Authenticode 均 `Valid`。当前证明的是设备未绑定和程序拒绝路径，不是 Win98 已能有声播放。下一步使用具备许可、明确匹配该硬件 ID 的驱动及可回退的测试来宾复跑设备、闪光/短音和窗口播放，再验收授权网络样片。B 站与 P3 仍未验收。

## 2026-12-07 · GridRows：Win98 本机双轨图文与多行卡片

- **实现**：支持既有双轨尺寸语法的 Grid 可按原文顺序放置 2–8 个直属项，行末可留一格；支持 `align-items:center`（含 `safe center`），以及恰有两项时按 `order` 交换两条轨道。图片在确定轨道宽后拟合；以较高一侧推进下一行，保留原文偏移和原版布局缓存/视觉槽。复杂重排、显式放置、过窄或超限保持可读；原有嵌套双栏保留，这批居中、交换与多行不叠加到内轴。没有新增 APG 规则或图面、请求、视觉槽配额。[实施边界](ARCHITECTURE-NEXT.md) · [专项](tests/grid_rows_autodebug.py)
- **受控对照**：旧版 Win98 `J0000707` 纵排，新版 `J0000708` 验证轨道宽度、垂直居中、行间距、奇数末项、源码顺序与反向两轨、窄宽/媒体条件/九项回退。新版 `J0000719` 与开发机新增跨栏拖选：两栏形成同一原文选区，不触发链接；单击链接实际导航，Back 内容像素一致。文章单测、旧 Grid 和嵌套 Flex 桌面回归通过。[来宾专项](build/grid-rows-selection-vm.log) · [桌面选区](build/grid-rows-selection-desktop.log) · [旧 Grid](build/grid-rows-legacy-grid-desktop.log) · [嵌套 Flex](build/grid-rows-flex-nested-desktop.log)
- **原站**：Win98 `J0000709/715` 直连 APG 并接收四份作者样式；标题 `(251,108)`，原图 `(548,149)` 且白底 `258×232` 与独立解码逐像素一致。原测试只认纵排时的 `267×240`，另设新版用例，要求图在文右且 Back 坐标和内容像素一致。`J0000716–718` 复验 APG 两张滚动补图、Rustdoc 双栏与原标志、IANA 十列表格和 Back。APG 尚非全页通过：仍有 SVG 文字、节点或图像预算限制，需另用未参与实现的新样本复验双轨组合。[原站日志](build/grid-rows-public-rerun-vm.log) · [来宾截图](output/grid-rows/wai-apg-win98.png)
- **成本**：相对 SvgDash 普通版，PE `.text` +1,760 B、`.bss` +2,144 B，`.rdata/.data/.rsrc` 不变。同样本来宾长页 `J0000713/714` 从导航前标记到首屏检查点均为 550 ms，观测到 706 行排完为 4,840/4,730 ms；续排进度、ETA、定位、Back 与切页取消通过。单对观测不作提速结论，进程峰值和 P3 实机性能未测。[段大小](build/grid-rows-cost.log) · [来宾旧版](build/grid-rows-first-baseline-vm.log) · [来宾新版](build/grid-rows-first-current-vm.log)
- **签名**：[普通粉绿版](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-GridRows.exe) `D40F3DF3ACEC1DB616364E964037CFF170BFFC0166083C8FC839BA1F364CFECC`；[AutoDebug](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-GridRows-AutoDebug.exe) `4862835F55C021DEDCB1618E2B6D7B0DA91D096F157DF6C3752EB18C7FC8E916`，均为 Authenticode `Valid`。下一批选不同来源的原站，分别验证窄屏降级、图文并排与交互，保留 GitHub README 原图和 Win98 真实声画为独立验收项。

## 2026-12-07 · SvgDash：Win98 本机画出实色虚线 SVG

- **实现**：路径、直线、圆与椭圆在相似变换下支持数值 `stroke-dasharray`、`stroke-dashoffset`、端帽及连接。最多 8 个数，奇数数组按两遍循环，不复制；新子路径复位相位。沿目标像素折线按弧长切段，直接把条带、端帽和连接写进既有边表，按非零绕数一次混合，重叠处不会加深半透明描边。原有固定边数、工作量、取消和网络预算不变。混合零值、过细虚线、带单位或百分比、非相似变换与超预算不发布；SVG 文字未实现。[源码](src/svg_image.c) · [样张](tests/fixtures/dashed-svg.svg)
- **对拍**：旧版 Win98 `J0000688` 保留 alt；新版 `J0000690` 完整 204×128 RGB 匹配独立解码，非法图仍回退，真实链接及 Back 通过。桌面窗口、图像单测、静态分析和资源缓存通过。Edge 独立对照的平均通道绝对误差为受控图 0.7477/255、APG 两张原图 0.5503/255 与 0.3266/255，并非与 Edge 逐像素相同。[旧版](build/svg-dash-old-vm.log) · [来宾](build/svg-dash-final-vm.log) · [桌面](build/svg-dash-desktop.log) · [缓存](build/svg-dash-cache-desktop.log)
- **原站**：Win98 `J0000697/698` 直连 APG 的 `index-2.svg`、`index-5.svg`，完整图块分别为 267×240 和 281×240，均与主题底色下的独立解码逐像素一致，Back 保持画面。`J0000699` 在 APG 首页正文显示 `index-2.svg`，`J0000706` 复跑确认白底完整图块位于 `(395,289)`，Back 坐标与内容像素一致；`index-5.svg` 当前仅验证了独立看图。保留两张视口补图、Rustdoc 双栏/标志、Python 图标、FreeBSD 标志与 Back。首轮 `index-1` 超过节点上限，`index-3/4` 含不支持的 SVG 文字，图卡仍有纵排回退，不能算首页完整通过。[原站独立图](build/svg-dash-public-acceptance-vm.log) · [首页完整像素](build/svg-dash-inline-exact-vm.log) · [其它原站回归](build/svg-dash-public-vm.log) · [图卡实屏](output/svg-dash/wai-widget-card-win98.png)
- **性能**：相对 ViewportPics 普通版，PE `.text` +11,808 B、`.rdata` +224 B，`.bss/.data/.rsrc` 不变，无新增图面或请求。开发机两个原图重复 500 次约 0.470/0.558 ms 每张，仅解码。Win98 `J0000700–702` 的既有 SVG、304 和 gzip 像素不变；同样张旧/新首屏 411/406 ms、完成 631/626 ms。`J0000703/704` 长页均在导航前脚本标记后 550 ms 首屏，观测到 706 行排完分别是 4,840/5,005 ms（同一标记）；继续通过进度、ETA、后退和切页取消。单对观测不据此定性能回归或提速；进程峰值和 P3 实机未测。[尺寸与微基准](build/svg-dash-cost.log) · [旧 SVG 来宾](build/svg-dash-legacy-timing-vm.log) · [长页旧](build/svg-dash-first-baseline-vm.log) · [长页新](build/svg-dash-first-current-vm.log)
- **签名与下一步**：[普通粉绿版](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-SvgDash.exe) `080C5BFA76985F1FA8954900180738CAD46177733849B872DEA8BBB1ECAFC8B7`；[AutoDebug](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-SvgDash-AutoDebug.exe) `426855D266CA75C1515154A1127FB3413BDB7376D96C36F508DAE9420BA30BF5`，均为 Authenticode `Valid`。APG 原 CSS 的图文盒使用 `1fr 1fr`、视口断点和交替 `order`，合作区使用多张等宽图卡。先分离普通图文双轨/多行卡片与视觉重排问题，再选另一来源的陌生页面做几何对拍；不用 APG 专属规则。视频真实声画、B 站、GitHub README 原图与 P3 验收仍开放。

## 2026-12-07 · ViewportPics：滚到图片附近时在 Win98 本机补图

- **范围与实现**：保留首屏的四图请求与 PackedGallery 路径，初次绘制不增加请求。首轮未尝试、仍有独立替代文字的静态小图，只有滚动后实际进入视口才触发；复用网络工作线程、解码缓冲和完全空闲的图面，不淘汰或覆盖已显示图片。每页最多四次追加逻辑取图，每响应最多 32 KiB、输出最长边 160 px，单次／整页工作软时限 10／20 秒。同一原始来源不重试，换页取消，继续执行原有资源政策。只处理投影正文 ≤16 KiB、本机已布局 ≤256 行的受支持短 HTML，不处理表格、浮图、多栏流或折叠交互中的补图。[实现](win32/web_view.c) · [回归入口](tests/late_picture_autodebug.py)
- **位置、选区与缓存**：在已有 Flow 上短重排，按原文锚点恢复位置；拖选、捕获或菜单期间不提交。成功补图的页面离开时更新一次既有 Back 快照；`no-store` 撤销旧快照。基线仍显示 alt，新版来宾 `J0000674` 只发视口内的 GET、95×95 内容和 Back 像素对拍通过；`J0000675` 慢图取消，后续页面在切页前标记后 660 ms 可见（服务器为图延迟 2.5 秒）；`J0000676` CSP 拒绝外图、同源图可补；`J0000682` Back 重新请求 `no-store` 页面与图片；`J0000686` 拖选的字符范围保持，清掉选区才提交图片。[旧版](build/late-picture-baseline-vm.log) · [新版](build/viewport-pics-default-vm.log) · [取消](build/viewport-pics-cancel-vm.log) · [CSP](build/viewport-pics-policy-vm.log) · [no-store](build/viewport-pics-no-history-vm.log) · [选区](build/viewport-pics-selected-vm.log)
- **公网验收**：Win98 `J0000678` 直连 W3C WAI APG，滚到后文才取回两张原站 SVG（786／1,696 B）；两个完整 95×95 RGB 图块均与独立解码结果一致，Back 后位置和内容像素一致。桌面 Edge 独立参考的平均通道绝对误差分别是 0.6796/255、0.6396/255，不称为与 Edge 逐像素相同。首批四图仍含未支持的虚线描边或 SVG 文字；图卡仍纵排，**不是 APG 首页完整样式通过**。`J0000679–681` Rustdoc 双栏/原标志、Python 图标和 FreeBSD 标志及 Back 通过。没有站点规则。[原站回归](build/viewport-pics-accepted-public-vm.log) · [Edge 对照](build/viewport-pics-reference.log) · [Win98 实屏](output/viewport-pics/wai-apg-win98.png)
- **成本与首屏**：普通版相对 SvgArc `.text` +4,160 B，`.bss` +256 B，`.rdata/.data/.rsrc` 不变，无新增图面。`J0000677` 长页首屏优先、后台续排、进度／ETA、后退和取消通过。同一 1024×768 长页一对脚本观测，首屏均在导航前脚本标记后 1,595 ms，首次观察到 706 行完整排版在任务启动后 6,525／5,649 ms；不据此推断提速。旧 SVG、桌面资源缓存和 Win98 密集图廊 `J0000687`（四张大图、十五张独立小图、点击及 Back）回归通过；峰值进程内存及 P3 实机性能未测。[成本](build/viewport-pics-cost.log) · [长页 Win98](build/viewport-pics-first-vm.log) · [旧 SVG 与时间观测](build/viewport-pics-legacy-timing-vm.log) · [桌面缓存](build/viewport-pics-cache-desktop.log) · [图廊 Win98](build/viewport-pics-packed-vm.log)
- **签名与下一步**：[普通粉绿](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-ViewportPics.exe) `C85D3F556799ADD2ECF9C3197502CBABD70C18C88498848B0C160E892E66DAEC`；[AutoDebug](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-ViewportPics-AutoDebug.exe) `FC91488971CAC21BEE0E1FD4E3C9064EB6F0F71419309CC62C9D8C4608F25288`，均 Authenticode `Valid`。下一批先复现 APG 剩余 SVG 和图卡网格的最小标准缺口，冻结实现后选不同来源的陌生页面复验。同步观察滚动后的短同步重排与 HTTPS 连接成本，不直接扩大预算。GitHub README 原图、Win98 真实声音与音画同步、B 站与 P3 仍未验收。

## 2026-12-07 · SvgArc：Win98 本机补齐 SVG 椭圆弧路径

- **陌生样本复现**：旧签名 `SvgStencil` 的 `J0000650` 直连 W3C WAI APG 的三节点 SVG，成功取到 786 B，但没有首屏图片；旧首页 `J0000651` 拉取四张图片后失败，并跳过后续图卡。[旧日志](build/arc-origin-old-vm.log) · [旧实屏](output/svg-arc/old-image.png)
- **通用实现**：解析绝对/相对 `A/a`，支持紧挨的两个 `0/1` 标志和连续弧、旋转椭圆、半径扩大、零半径直线和重合端点。先在单位椭圆用半弦求中心和分割点，最多四段 ≤90° 的三次曲线；不用 `atan2` 或每段重新算三角函数，复用原有目标空间细分、扫描边复用、裁剪及现有同色圆角描边路径。畸形标志、超界和取消仍不发布局部图；没有新增位图、放宽边数或请求预算。只允许略过单个有界的 `data-name`，它不参与片段名解析；不新增任何站点适配。[实现](src/svg_image.c) · [受控样本](tests/fixtures/elliptic-svg.svg)
- **对拍与交互**：开发机编解码测试、`-fanalyzer`、磁盘缓存和窗口测试通过。独立 Edge 对照：受控组合 192×128 平均绝对通道误差 0.341/255，两张 WAI 公网图原尺寸 95×95 分别 0.676/255、0.636/255，均通过原阈值；不是与 Edge 逐像素相同。Win98 `J0000657` 对受控图逐像素匹配本机独立解码，坏图保留 alt、真实链接和后退通过，恰好 4 次预期 GET。`J0000658/659` 直连两张原图，均在 `(464,108)` 显示与本机独立解码一致的 RGB，后退像素相同。`J0000661–663` 保持 Rustdoc 双栏及标志、Python 图标、FreeBSD 标志及 Back。[Edge](build/svg-arc-edge.log) · [受控来宾](build/svg-arc-controlled-vm.log) · [原站](build/svg-arc-public-final-vm.log) · [Win98（左）与 Edge（右）](output/svg-arc/node-win98-edge.png)
- **性能证据**：普通版 PE `.text` +7,520 B、`.rdata` +96 B，`.bss/.data/.rsrc` 不变。弧临时量拆出通用 `path`，i686 GCC 静态栈报告：内联试版 `path` 1,156 B，最终 684 B，弧子程序另计；这不是进程峰值。开发机每组 500 次解码两张原图约 0.048–0.058 ms/张，不含网络、排版或滚动。旧 SVG 在来宾 `J0000664` 的首次、304、gzip 输出仍与原参考一致；同一样张旧/新 `J0000665/666` 首屏 449/399 ms、完成 1,825/1,829 ms、准备均 10 ms，只是一对观测。`J0000667` 普通长页首屏优先、ETA、后续布局、后退及取消通过。峰值内存与 P3 性能仍未测。[容量与微基准](build/svg-arc-cost.log) · [缓存桌面](build/svg-arc-cache-desktop.log) · [旧样张与单次 A/B](build/svg-arc-legacy-timing-vm.log) · [长页](build/svg-arc-first-vm.log)
- **签名**：[粉绿普通版](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-SvgArc.exe) `A32D5B77547089E309A749E96C1D8EE0CEE4829C33BFE4BE4C85FEF952C2031C`；[AutoDebug](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-SvgArc-AutoDebug.exe) `8E30019DA74049E9495776568BD5A654C707BFE9366FA5A3F11A4EC1B4659D9B`，均 Authenticode `Valid`。
- **首页尚未过图卡验收**：`J0000668` 直连 APG 首页，四张样式表返回；章节跳转和 Back 坐标/像素一致，但先取到的 `index-1–4.svg` 仍含未支持的 SVG 虚线描边和/或 `text`，全部没发布；两张已可解码图在 `index-6/7.svg`，当前页内因四次请求额度已用完而没有请求。后续先用不依赖站点规则的样张验证：前部图失败、滚到后文时如何按需复用图片槽，以及导航取消、CSP 和 Back；不直接扩大初始请求额度。视频真实音频/同步及其他未结项不变。[原站失败原因与章节回归](build/svg-arc-apg-home-vm.log)

## 2026-12-07 · SvgStencil：Rustdoc 原始 SVG 标志在 Win98 本机显示

- **实现**：静态 SVG 只接收同文档 `#id` 的 `<use>`，支持正向引用、`href`／已声明命名空间的 `xlink:href`、实例平移、旋转与继承画笔；复用节点，不复制 XML，图元查找和递归受原工作量及 16 层渲染栈深限制。硬亮度遮罩限「白矩形 + 不透明黑矩形／圆孔（可由本地实例生成）」，用原裁剪边表的正绕数表示，在同一子像素扫描线上裁掉重叠孔，无全图遮罩面。封闭路径和多边形只有同色不透明圆角描边／相似变换子集：把线段胶囊的并集与填充扫描段合并后一次混合，避免重复叠加边缘。不是完整 SVG：不支持软遮罩、对象包围盒坐标、显式遮罩区域、嵌套遮罩、任意描边或外部文件引用。[实现](src/svg_image.c)
- **功能与拒绝回归**：开发机逐像素测试覆盖正向实例、重叠/反射孔与圆角；非法外部引用、缺少命名空间、循环、软遮罩均不发布图像。Win98 `J0000638` 旧版受控图片显示 alt；新版来宾 `J0000639` 留下正确截图及日志，修正测试错误的“图片靠左”假设后原始结果重新通过像素判据。最终桌面脚本同项通过；两端均核对实际 GET，无外部 SVG 请求，后退正文像素不变。[旧版](build/svg-stencil-old-vm.log) · [最终来宾](build/svg-stencil-final-vm.log) · [桌面](build/svg-stencil-final-desktop.log) · [复跑](tests/svg_stencil_autodebug.py)
- **原站**：`J0000640` 直连 Rustdoc Collections，取得原始 3,297 B SVG，原图的 48×48 RGB 与本机独立解码逐像素相同，位置 `(285,137)`；目录与正文继续双栏，导航后回到阅读位置，坐标及正文像素一致。对 Edge 独立对拍：106×106 平均绝对通道差 1.74/255，通过现有对拍阈值；实际 48×48 为 4.40/255、高差像素占 8.33%，未达到原 2/255 默认阈值，不能说与 Edge 一致。Win98 `J0000641–643` 的 IANA、Python 图标、FreeBSD 原标志通过旧相应像素和 Back 门槛；`J0000644` 的既有 SVG 首次、304、gzip 正文像素与参考无差异，CSP 与内容类型回退通过。[原站](build/svg-stencil-public-vm.log) · [前后对照](output/svg-stencil/rustdoc-logo-before-after.png) · [106 px](build/svg-stencil-native-edge.log) · [48 px](build/svg-stencil-48-edge.log)
- **成本与签名**：普通粉绿相对 FlexInsets 的 PE `.text` +5,632 B、`.rdata` +160 B，`.bss/.data/.rsrc` 未增加。两张额外扫描段小表共 1 KiB，放进原共享解码工作区；无新的全图缓冲或请求额度。开发机重复 500 次原尺寸 SVG 解码为约 0.56 ms/张，仅解码，不是虚拟机或 P3 成绩。资源缓存桌面回归通过。进程峰值内存和 P3 性能未测。[微基准](build/svg-stencil-decode-bench.log) · [粉绿普通版](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-SvgStencil.exe) `4BE004AC82FAE1308AE006D5F42FECC6ED0EBE64310705FFAFC4A0A5323E38F2` · [AutoDebug](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-SvgStencil-AutoDebug.exe) `62E90C66758DC81A18A9A324A61F14FE2DB59CC034601E6D7F7FC637287888FC`，均验签 `Valid`。GitHub README 原图的来宾 DNS 问题与 Win98 实际声音／同步、B 站验收仍开放，不能用新 SVG 能力抵消。
- **最终来宾回归**：`J0000645` 验证了局部实例、同色描边、重叠孔、拒绝外链与后退像素一致。相同旧 SVG 样张在旧/新版来宾 `J0000647/648` 的脚本观测为首屏 414/438 ms、完成 1,811/1,814 ms、准备 10/10 ms；仅一次对照，不据此判断快慢。普通长页 `J0000649` 通过首屏先发布、后台续排、进度填充 4→17 px、ETA 重绘和完成后清除、滚动稳定、远端锚点、后退、以及切到实际链接时取消续排。[专项](build/svg-stencil-final-vm.log) · [计时](build/svg-stencil-timing-vm.log) · [长页](build/svg-stencil-first-vm.log)
- **GitHub 未结项**：README 原图重定向目标 `raw.githubusercontent.com` 在上述来宾解析为 `0.0.0.0`；同轮开发机默认 DNS 查询也返回 `0.0.0.0`。该次未取到图片内容，不能用回放替代原站验收，也不能据此判断取到之后的解码表现。未改动网络策略。[开发机 DNS](build/svg-stencil-raw-dns-host.log)

## 2026-12-07 · FlexInsets：Win98 本机排出 Rustdoc 目录和正文双栏

- **定位与实现**：保存页的旧规则计划把流外的跳转链接/调整控件算成 Flex 项，并把侧栏的 `flex:0 0 var(...)` 视为不支持；即使识别出真实两项，也会因主栏有横向内边距而拒绝。现在流外元素不参加并排计数，仍保留可读文字和链接；有内容插在两栏中间时保留源顺序回退。含 `var()` 的 `flex` 简写共享一条有界表达式，三个长属性分别参与层叠，同一表达式只展开一次。变量缺失且无有效回退时使用初始值，不恢复被覆盖的旧简写。单行两项支持固定基准的零增长栏 + `min-width:0` 的唯一 auto 伸缩栏，后者只从分到的外宽扣除左右内边距，再将内容盒用于正文、后代盒和资源拟合。双项都带内边距、需重排、宽度不足或几何不确定仍可读降级；不实现绝对定位绘制或完整 Flex。[CSS](win32/author_css.c) · [解析](win32/article.c) · [几何](win32/web_view.c)
- **Win98 SE 受控回归**：`J0000627`（RelativeDot）重现两栏垂排；`J0000628`（FlexInsets）两种顺序均同高，在 520 px 盒内两种横坐标差精确为 262 / 275 px。可见跳转链接未隐藏；窄盒和中间有流外文字的样本仍纵排；正文链接、实际 GET 与 Back 裁区像素通过。开发机同一旧/新版测试、文章、普通/嵌套 Flex、Grid、外链 CSS 和相对路径测试通过。[来宾旧版](build/flex-insets-baseline-vm.log) · [来宾新版](build/flex-insets-controlled-vm.log) · [复跑](tests/flex_insets_autodebug.py)
- **Rustdoc 原站**：`J0000626` 两张作者 CSS 成功取回；目录 “Sections” 位于 `(25,269)`、主栏 “Collection types.” 位于 `(270,146)`，均在首屏，后者原基线 Y=950。段落锚点与 Back 的坐标、正文像素一致。本次仍是阅读限宽而非原站像素复刻。原标志已收齐 3,297 B，但 SVG 节点表仍不接收 `<mask>` 和 `<use>`，并且 `mask` 属性尚未支持；不是旋转语法本身完全缺失。下一批先补本地 SVG 引用/遮罩并用 Rustdoc 原图对拍，不加站名规则。[Win98 原站](build/flex-insets-rustdoc-vm.log) · [前后对照（上旧下新）](output/flex-insets/rustdoc-comparison.png)
- **其他原站**：IANA 十列表格 `J0000633` 与 Python 370 行模块索引 `J0000634` 列位、Back 通过。GitHub `Bitlxc/TimeBridge-AI` 原站 `J0000635` 在 8 秒默认 CSS 预算下，文件行与 About 分别为 `(1,360)`、`(640,111)`，About 确实在右栏，Back 坐标和像素一致；仍有部分作者 CSS 超限或未取回，不宣称原站全样式通过。`J0000636` README 正文与 Back 通过，头像解码，但截图重定向的目标在本次来宾解析为 `0.0.0.0`，没有连到图站，截图目标颜色为零，图片验收失败。[原站记录](build/flex-insets-public-regression-vm.log) · [GitHub 来宾截图](output/flex-insets/github-columns-win98.png)
- **同样本首屏性能**：与 RelativeDot 的来宾无表长页 ABBA `J0000629–632` 首屏标题脚本时点旧版 1,762／647 ms，新版 624／594 ms。旧版也能复现慢次；新版该组未观测到同样的慢次，但不能得出普遍提速或已修复波动。四次均先显示 28–32 行、后续排到 706 行，进度、ETA、定位、取消通过，四阶段正文裁区逐像素相同（差异仅出现在 3 px 滚动条内）。[对照日志](build/flex-insets-first-abba-pixels.log)
- **构建与成本**：[粉绿普通版](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-FlexInsets.exe) `F723BBE68369977D4D855C9D819FE96B8DEC03C863F8819929ACEF2B82A5B17B`；[AutoDebug](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-FlexInsets-AutoDebug.exe) `FF12EEF67D96CABB3879F5FC2CA963248D9F6FDE2566B5157C07BC50A18D6F1A`，均为 Authenticode `Valid`。普通版相对 RelativeDot 的 PE `.text` +1,984 B，`.bss/.data/.rdata/.rsrc` 不变；复用 CSS 表达式区和既有布局盒，不改变请求/布局额度，进程峰值内存、P3 性能未测。Win98 实际声音/同步与 B 站验收不变。

## 2026-12-07 · RelativeDot：本机统一解析链接和资源的相对路径

- **实现**：共用引用解析器先验证协议和目标主机，再用既有路径函数原地消除字面量 `/./`、`/../` 段；不改查询、片段、原有重复斜杠或百分号编码的拼写。不改变来源、缓存或请求额度，也不强行改写地址栏直接输入的每个 URL。普通路径不进入消除逻辑。相对 WideCellWrap 普通版 `.text` +288 B，`.bss/.data/.rdata/.rsrc` 不变，无新增缓冲区；耗时、运行峰值和 P3 性能未测。[实现](win32/web.c)
- **回归**：Win98 SE 旧版 `J0000618` 重现含点段的 GET 和缺图；最新版 `J0000620` 及现代 Windows 对照通过准确请求路径、查询/编码保留、PNG 原图像素、片段和后退。来宾 `J0000622` 外链 CSS 导入、`J0000624` HTTP 重定向和深层锚点、`J0000625` IANA 原站十列表格与 Back 对拍通过。[受控](build/relative-path-relative_paths_autodebug-vm.log) · [导入](build/relative-path-css_import_autodebug-vm.log) · [重定向](build/relative-path-redirect-vm.log) · [IANA](build/relative-path-iana-vm.log)
- **陌生样本**：Rustdoc Collections `J0000623` 的标志原先 HTTP 404，现成功接收 3,297 字节，但本机 SVG 解码未通过；正文、锚点与 Back 坐标及像素通过。侧栏与正文并排仍是独立验收项。下一步处理通用根层 Flex 的流外子项、侧栏尺寸和主栏伸展，并单独检查 SVG 解码缺口，不加 Rustdoc 专属规则。[来宾日志](build/relative-path-rustdoc-vm.log) · [正文回归](tests/auto-debug/rustdoc-collections-reading-origin.tbs) · [并排验收](tests/auto-debug/rustdoc-collections-origin.tbs)
- **签名**：[粉绿普通版](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-RelativeDot.exe) `A216665984391651E0AAD0493283ADCF82237D768F6250BC991F0262B2D4FEC8`；[粉绿 AutoDebug](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-RelativeDot-AutoDebug.exe) `A30E699CFC92410C71ED945D479CA11459D81702D145CD3DB00D4E14B1C6922E`，均为 Authenticode `Valid`。

## 2026-12-07 · WideCellWrap：Win98 上的多列软换行表格

- **实现**：整格单行放不下才测量最长不可断片和整格自然宽度。用直接盒宽予以分配，先确保最小字宽，再按每列还需要的宽度比例分配余量，限 14/12 px 两档（不放大原更小字号）。各格原生换行，硬行高度为最高的单元格；日期不在数字连字符处分割。只处理等列、无跨度/图片、位于普通布局带中的 HTML 表：3–12 列，每页 4 组、每组 64 行、每源行 512 字节和 64 个片段。列不足、复杂结构或超限保留可读回退。[测量/发布](win32/web_view.c) · [布局](win32/flow_layout.c)
- **性能设计**：片段沿源码顺序进入既有行区，可视槽表示这组片段的索引范围，不为每个切片建立 12 项数组。格子裁宽与像素步长分离，复用原 AA 字形和 MMX 混合，在相同 DIB 条内完成格子、边线、条纹、选区后只提交一次；缺字仍有 GDI 回退。受控样本 `J0000602/603` 两版（分格传输和单条合成）正文截图逐像素相同。相对上一普通版 `.text` +9,792 B、`.bss` +224 B，`.data/.rdata/.rsrc` 不变；运行峰值内存、绘制耗时和 P3 性能未测。[绘制](win32/web_scroll.c)
- **功能验收**：Win98 `J0000603` 和现代 Windows 通过六列样张的列对齐、两个单元格独立软换行、跨续行拖选、点留白不跳、续行链接、窄表回退和 Back 像素。原站 IANA `J0000604` 26 行 10 列，在 959 px 下使用 14 px 字（最小总宽 807 px），地址、名称、RFC、日期两组列 X 均为 4/140/275/361；后退像素一致。WAI 不规则跨行表 `J0000605` 和 Python 370 行模块索引 `J0000606` 列位/Back 也通过。开发机文章、跨度、旧两列换行、Markdown、同级表、自适应宽和长表回归通过。[受控截图](output/wide-cell-wrap/win98-controlled.png) · [选区](output/wide-cell-wrap/win98-selection.png) · [IANA](output/wide-cell-wrap/win98-iana.png) · [受控日志](build/wide-cell-guest.log) · [公网回归](build/wide-cell-origin.log)
- **无表长页性能**：Win98 `J0000608–612` 仍先交付 28–32 行，再续排到 706 行；进度、ETA、定位、取消通过。相同脚本/视口 `InlinePictures` 与 `WideCellWrap` 的一次默认 AutoDebug ABBA 首屏标题观测为旧版 597/575 ms、新版 1,780/1,651 ms；不能据此宣布普通页无回归，也不能把此前旧版偶发 1.7 s 现象当作这次原因已确认。差异集中在滚动条的三像素宽内，正文截图相同。[功能](build/wide-cell-first-vm.log) · [对拍](build/wide-cell-first-abba-pixels.log)
- **普通长页首屏追加对照**：带导航跟踪 ABBA（`J0000614–617`）首屏标题日志旧版 621／689 ms，新版 1,779／694 ms；工作线程准备分别 10／10 ms 与 10／110 ms。新版较慢的那次没有对应的网络/准备耗时上升，另一次接近旧版；波动根因未定位，不能宣布无性能回归。跟踪有额外日志开销，不与上条无跟踪样本合并统计。[慢次](build/wide-cell-first-trace-2.log) · [快次](build/wide-cell-first-trace-3.log)
- **签名及下一批样本**：[粉绿普通版](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-WideCellWrap.exe) `3120AE4FE460BAF9959BFDE2F79AC4FC994D5AE7A7024AD441A6CAF0D22C844B`；[粉绿 AutoDebug](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-WideCellWrap-AutoDebug.exe) `219A50E5D747C324899D9F6E9CE4456341605FE64A3446FB0245C0A11809752A`，两者验签 `Valid`。未适配的 Rustdoc Collections 已直连：作者 CSS 成功，正文可读、Back 内容对拍；侧栏仍堆在正文前，页眉下正文描述的来宾 Y=950，未通过并排布局。该页 `../..` 相对 SVG 在来宾得到 HTTP 404，开发机直发原路径也为 404，去掉点段的路径为 200。分别跟进通用文档引用解析和根层 Flex 的旁栏/内容布局，不加站点规则。[Rustdoc 来宾](build/wide-cell-next-confirm-vm.log) · [首屏](output/wide-cell-wrap/win98-rustdoc-baseline.png)。GitHub 原站、Win98 实际声画、B 站与 P3 仍未验收。

## 2026-12-07 · ImageTlsReuse：正文同源 HTTPS 图片共用连接

- **实现与边界**：正文的四图路径和 PackedGallery 补图复用外链 CSS 已有的单连接槽，按资源角色、协议、主机和实际端口隔离。仅已获放行的同源 HTTPS 正文图片启用；明文、独立查看图、匿名跨源图及重定向腿不借此复用。消费完边界明确的 TimeBridge 可接收响应后才可留接；被拒绝的 `304` 先关旧连接，再无条件请求。CSS 和图片各自结束/取消时释放。不增加静态接收区、图片面、请求额度或补图时限。[网络](win32/web.c) · [导航](win32/web_view.c)
- **受控 Win98 SE 对照**：同 HTML/1024×768/冷缓存，测试源每个新 TLS 握手人为增加 440 ms。旧版 `J0000594` 为 **12 次图片 GET／12 条 TLS**，4 张大图 + 8 张小图，第九张小图因补图预算取消；新版 `J0000595` 为 **16 次 GET／1 条 TLS**，4 张大图 + 12 张小图全部呈现。补图阶段 **4,179 → 2,430 ms**，导航准备 **6,663 → 4,234 ms**；单组受控测量不是公网或 P3 性能承诺。原图像素、合法/错误 `304`、分块、显式关闭、断尾不发布、批次释放及 Back 通过；同项和普通 HTTP 的行内图、密集图及慢响应桌面对照通过。[旧版来宾](build/image-tls-baseline-vm.log) · [新版来宾](build/image-tls-new-vm.log) · [桌面](build/image-tls-new-desktop.log) · [测试](tests/article_image_tls_autodebug.py)
- **PNG Suite 直连**：`J0000596` 同一份 27,955 B HTML，日志显示首个图片响应开连接，随后 19 次命中复用。4 张普通图片和 16 张补图均解码并进入布局（补图 3,602 ms）；上版相同页面只验到 3 张补图。首组三块 32×32 仍与独立源 PNG 合成逐像素相同，章节/Back 对拍通过；不宣称其它图片已逐张对拍或页面整体必定提速。[来宾实屏](output/image-tls-reuse/win98-pngsuite.png) · [原站日志](build/image-tls-origin-vm.log)
- **下一批陌生页：IANA IPv4 特殊地址注册表**：`J0000597` 主文档、作者 CSS、SVG 标志可读，两条表项定位及 Back 对拍通过；**10 列几何未通过**。在 959 px 可用宽下，压到 12 px 后仍需 1,299 px，走可读分隔回退。下一步给宽表做列宽分配与可断格内文字的受限换行，先验证列对齐、文字可读、链接、选区和 Back，再回验 IANA；不做 IANA 专属规则、不增全页缓冲。[回归](tests/auto-debug/iana-ipv4-special-origin.tbs) · [来宾实屏](output/image-tls-reuse/win98-iana.png)
- **Win98 SE 回归**：`J0000598` 图像重定向、授权与拒绝路径、Back 像素通过；`J0000599` 外链 CSS 单独复用、验证和断尾重连通过；`J0000600` 长页先发布 32 行，再后台完成 706 行，进度条、ETA、远端定位、Back 与切页取消通过。首屏标题本次 559 ms 为图片摘要构建功能观察，不与默认 AutoDebug 作性能比较。[图像策略](build/image-tls-redirect-vm.log) · [CSS](build/image-tls-css-vm.log) · [首屏](build/image-tls-first-vm.log)
- **成本与签名**：相对 `InlinePictures`，普通粉绿 `.text` +768 B，`.bss/.data/.rdata/.rsrc` 不变；运行峰值与 P3 未测。[普通版](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-ImageTlsReuse.exe) `BE3910B402714065CBC487DFA41EBE0266AA36A93AF29DFC4C6FF8CF3C5FE590`；[图片摘要 AutoDebug](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-ImageTlsReuse-AutoDebug.exe) `B04CF015B69B9C1522D485D120189F90D484AB5D1AF0CABEF2EE0FC894113183`；[隔离测试 CA 版](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-PictureTlsFixture-AutoDebug.exe) `306195E58607D6306A7E48FD561C044A6CFEDBCC8F3ECD7DB9E725783BE9668C`，三者 Authenticode `Valid`。图片摘要版不是默认 AutoDebug；带测试 CA 构建不作发行版。GitHub 原站 About／README 图、Win98 真实声画、B 站仍未验收。

## 2026-12-07 · InlinePictures：Win98 本机并排连续小图

- **实现**：HTML 解析记住连续图片以及折叠空白，不因预留 alt 行丢失源邻接。简单单流页面中，两张已解码且拟合均不大于 64×64 的邻接小图才可合排。以直接内容带宽度换行，底对齐不同高度，普通空白用当前原生字体的一格宽，遵守所在带的对齐。`<br>`、作者块、字行、缺图及不同带仍分开；声明为小图时，紧邻第一个 `<br>` 复用已预留的 CRLF，第二个仍产生空行。复杂布局继续走原路径；未做图片与普通文字混排、通用纵向对齐或大图行内布局。[解析](win32/article.c) · [布局](win32/flow_layout.c) · [绘制和命中](win32/web_scroll.c)
- **几何与回退**：源偏移/CRLF 保留，行内每片位置存在随布局行切换的两个定长小数组；原生绘图、图片链接、鼠标位置到文档偏移共用坐标。大小图之间、alt、颜色带、边距和复杂容器不强行合并。图片缓冲、网络请求/时限配额、逐行记录大小都未变。普通版 `.text` +2,784 B、`.bss` +192 B（含对齐），`.data/.rdata/.rsrc` 不变；运行峰值和 P3 未测。[PE 段](build/inline-pictures-pe-size.log)
- **Win98 SE**：`J0000578` 验证原尺寸像素、不同高度底对齐、66 px 右对齐容器中 2+2 换行、`<br>` 不多生空行、块和缺图不串行；点击空隙或矮图上方不导航，跨图拖选选中 `Selection bridge`，点击两张图片各到自己的目标，Back 裁区完全相同。`J0000586` 同 URL、相同原生文本在有／无 `<br>` 间切换，6→7→6 行，回到同一版本时像素一致，证实缓存键包含邻接。`J0000587` 对同一份密集图库 HTML 维持 **旧有 4 张大图 + 16 处小图引用**，其中最早八张同一行连续绘制；旧版 `J0000563` 34 行，新版 20 行，资源 GET 相同。`J0000579–583` 原存储、容量、独立图缓存、缺图、Adam7 通过；桌面新旧专项、图文表格和文章解析（含双 `<br>`）通过。[受控实屏](output/inline-pictures/win98-wide.png) · [Win98 专项](build/inline-pictures-vm.log) · [缓存变更](build/inline-pictures-bank-vm.log) · [密集图库](build/inline-pictures-dense-vm.log) · [解析](build/inline-pictures-article.log)
- **PNG Suite 原站**：Win98 `J0000585` 同一份 27,955 B HTML，三张基本类型图从上一版逐行改为同排 x=209／245／281，y=213；三块 32×32 全部等于独立下载 PNG 合成结果，正文由 408 行减为 392，后退坐标与内容像素一致。第四张取回仍受约 4 秒预算取消（本次补图 4,165 ms），不是全站图组通过。下一步用同源受控慢握手复现，再评估复用经过验证的同源 HTTPS 连接减少多次建连，不抬高现有时间、图片或请求额度；随后扩大不同结构的真实站点验证。[来宾实屏](output/inline-pictures/win98-pngsuite.png) · [原站日志](build/inline-pictures-origin-vm.log) · [像素](build/inline-pictures-origin-pixels.log)
- **普通长页与签名**：前轮 Adam7／PackedGallery 的 Win98 ABBA `J0000573–576` 首屏 A=571／549、B=513／578 ms，未复现此前 B 单次 1,659 ms；四处正文裁区逐像素一致。新版 `J0000584` 仍通过首屏/续排、进度/ETA、锚点、Back 和切页取消，四处正文裁区完全相同，单次首屏 1,692 ms。再次 ABBA（`J0000588–591`）：PackedGallery 的首屏 584／595 ms，InlinePictures 1,689／549 ms；四阶段裁区仍相同。[ABBA](build/inline-pictures-first-abba.log) · [对拍](build/inline-pictures-first-abba-pixels.log)。新增 `tests/first_screen_autodebug.py --trace-nav` 可在首屏排障时单独打印导航工作线程日志；诊断 `J0000592/593` 两版网络和工作线程准备都记录 10 ms，但旧版本次仍到 1,676 ms 才见标题，新版 703 ms，说明偶发慢首屏也能在旧版复现，且该次耗时不在网络准备阶段；没有细分到 UI、调度或绘制，未判定根因。诊断有额外日志 I/O，不混入原始对照。[首屏诊断](build/inline-pictures-first-trace-vm.log)。[前轮 ABBA](build/inline-gallery-first-abba.log) · [新版功能](build/inline-pictures-first-vm.log) · [像素](build/inline-pictures-first-pixels.log)。[粉绿普通版](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-InlinePictures.exe) SHA-256 `704C510D759C5177CA95BD960FF0F58D12908F13B3ACB706F09181B9724793CF`；[粉绿 AutoDebug](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-InlinePictures-AutoDebug.exe) `1623DA81CE476CEC076787069E10C0A0193609AC5066E1B9F1016805208CDDEF`，均验签 `Valid`。GitHub 公网 About／README 图、Win98 真实声画、B 站、P3 实机仍未通过验收。

## 2026-12-07 · PackedGallery：在原四个像素面内显示更多小图

- **实现**：保留原四图选择，再为简单静态单流页面尝试定宽高、拟合尺寸不超过 64×64 的小图；至少八个合格候选才开启补图。借用已有独立图缩略面解码，只把实际像素塞进原有四个 `article_pics` 的剩余区；发布时使用只读 `TbImageView`，相同来源、拟合和底色可共享像素。写入前先检查空间，后退按池编号和实际像素重建视图，不保存指针或重新拉图。普通大图、图文表格与浮图保留原配额；小图仍是逐行显示，未实现连续行内图并排。[源码](win32/web_view.c) · [网络](win32/web.c)
- **预算**：最多额外 16 次逻辑图片取回、每响应最多 32 KiB、约 4 秒共享协作取消窗口、最多 20 处发布引用；缓存校验重试或允许的重定向可产生额外线上的 GET。未更改 TLS/CSP 策略，也没有新增整图像素面。普通版较 Adam7 `.text` +2,048 B、`.bss` +1,088 B 元数据，`.data/.rdata/.rsrc` 不变。峰值内存、PIII 实机性能未测。[PE 段](build/packed-gallery-pe-size.log)
- **受控 Win98 SE 对照**：旧 `J0000562` 只画四张大图，新 `J0000563` 保持其像素，增加 15 张不同的 32×32 图和一处复用引用，共 20 处；32,769 B 响应拒绝，图片点击和 Back 像素对拍通过。`J0000564` 像素余量仅够两张时只发两次补图请求，`J0000565` 验证独立图缓存及历史重建，`J0000566` 故意拖住一次响应，补图约 4,108 ms 停止且未再请求。相同 LAN 样张旧／新版准备耗时单次 15／30 ms，探针见标题 620／740 ms；不是基准，也不掩盖公网补图可能推迟首屏约 4 秒。[新旧](build/packed-gallery-new-vm.log) · [容量](build/packed-gallery-capacity-vm.log) · [缓存](build/packed-gallery-cache-vm.log) · [慢响应](build/packed-gallery-slow-vm.log)
- **原站像素**：`J0000567` 直连 PNG Suite；三张此前未显示的基本类型图与独立下载原 PNG 对粉绿底色合成后的 32×32 像素完全一致，第四张在补图窗口实际 4,169 ms 时取消。Back 坐标和正文一致，**不是全站视觉验收**。[实屏](output/packed-gallery/win98-pngsuite.png) · [像素](build/packed-gallery-origin-pixels.log) · [任务](build/packed-gallery-pngsuite-vm.log)
- **阅读回归**：桌面通过图片/容量/缓存/慢响应、Adam7、图文表格、缺图与文章测试；Win98 `J0000568–571` 通过图片优先、图文表格、来源策略、缺图。`J0000572` 普通 706 行样张从 32 行首屏续排，进度从 5→17 px、ETA 更新；滚动锚点、远端跳转、Back 和切页取消通过。相比 Adam7 `J0000561`，首屏／后台完成／点击至可见观测为 594→1,659、5,269→5,844、330→308 ms；四处正文裁区逐像素相同。单次数据有较大首屏波动，不能据此宣称无回归或判定原因。[文章](build/packed-gallery-article.log) · [策略](build/packed-gallery-policy-vm.log) · [首屏](build/packed-gallery-first-screen-vm.log) · [对拍](build/packed-gallery-first-screen-compare.log)
- **签名与下一步**：[普通粉绿版](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-PackedGallery.exe) `77078DA60D488BBB87F120D77C855881BC2641A66BA69AC7750BD16B2B230D9D`；[AutoDebug](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-PackedGallery-AutoDebug.exe) `2E1CE5040126707CE4F88B4D2BEAD55C8C7664894C9F3A1720C20CB6D62CA2C7`；诊断版 `PackedGalleryTrace-AutoDebug` `3DBAB87F768073B5E11B19E0B8A06A1F9A2EB10DD9518E2856C5EAF23B09637F`，验签均 `Valid`。下一步受控复测首屏耗时，给连续小图做有限的行内并排与共享点击几何，再评估同源 HTTPS 连接复用能否降低补图等待（现为单图单连接），不扩大现有预算。PNG Suite 完成当前范围后换新样本；GitHub 原站 About、README 图，Win98 真音频/同步、B 站和 P3 仍未验收。

## 2026-12-07 · 本机 Adam7 PNG 交错解码，原站四图槽瓶颈定位

- **实现**：`src/image.c` 沿用 libspng progressive API 的 row_info，按实际交错源行解码为 RGBA8。尚未发布的目标像素区即暂存区：源总像素最多 `608*240=145920`，输出像素不超过源时逐行经原有 ARGB 行缓冲后写入已消费的前缀；增大输出时源放在槽尾且两区必须不重叠。原不交错 PNG 仍逐行，透明色、SWAR 半尺寸及其它比例面积滤波共用。交错解码和后续滤波逐行检查取消，块校验失败、超限均不发布。**尚不支持大于该暂存容量的 Adam7 原图**，没有新增图像表面或栈/堆整图缓冲。
- **桌面对拍**：`tests/png_adam7_reference.py` 自制 75 组原尺寸对照（全部 15 个合法位深/类型组合 × 5 个边界尺寸），15 组各五种缩放（含奇数半尺寸、任意比例、单轴增长但总数缩小和双轴放大）；普通 PNG 像素一致，≤8 位对 Pillow，低位灰阶 tRNS 对原始样本标量参考，16 位另查普通 PNG/独立灰阶，包含极宽行、刚好占满表面、超限、重叠扩张拒绝、取消、截断和再成功。已有 SVG/JPEG/GIF/10000 SWAR 行回归均通过。[PNG](build/adam7-reference-desktop.log) · [原解码专项](build/adam7-image-desktop.log) · [GIF](build/adam7-gif-desktop.log)
- **Win98 SE 实屏**：旧 `J0000555` 交错 RGBA、透明调色板、16 位灰度和缩放四图只显示 alt；新 `J0000556` 全部成图，交错与非交错内容区逐像素一致，独立校验 32×32、33×19、17×21 三个原尺寸区域的所有颜色。缩放图同普通 PNG 路径像素相同，返回交错页截图逐像素一致，两个页面各请求原来的四个资源、无额外 GET，未改网络配额。[专项](tests/png_adam7_autodebug.py) · [旧](build/adam7-old-vm.log) · [新](build/adam7-new-vm.log) · [来宾实屏](output/adam7/win98-adam7.png)
- **原站诊断**：`J0000557` 同一 PNG Suite 直连文档 27,955 B。图像 `pngsuite2.png`、`cdsn2c08.png`、`cdhn2c08.png`、`cdfn2c08.png` 本次解码成功，`attempts=4 decoded=4 visible=4 skip surface/policy/request=158/0/0`；无尺寸的后续 PNG 与首页图标先获得四个槽，基本类型章节小图没有绘出，仍 405 行且 Back 通过。不是 PNG Suite 全部通过，也不能断言上轮请求失败原因。诊断构建只记录首条各类预算跳过再汇总，以免固定 64 条日志环淹没真实结果。普通版、默认 AutoDebug 不启用，复现用 `-AutoDebug -ImageTraceSummary -Variant Adam7Trace2`，该重建的 `.text/.data/.rdata` 与已验证 Trace 对应段散列相同。[诊断](build/adam7-pngsuite-vm.log) · [原站实屏](output/adam7/win98-pngsuite.png)
- **成本**：普通版较 EmptyPictures `.text` +576 B，`.bss/.data/.rdata/.rsrc` 不变。现代开发机仅解码 500 次 ABBA，32×32 普通 0.018/0.018 ms，交错 0.020/0.020 ms；608×240 普通 0.750/0.748 ms，交错 0.918/0.926 ms，验证新增路径成本，不是 PIII 或旧版与新版普通解码对照。Win98 706 行普通长文对照 `J0000553/560` 旧版首屏 548/514、整页 5388/5134、点击至可见 557/331 ms；默认新版 `J0000561` 594/5269/330 ms、四处文字裁区一致。诊断汇总版 `J0000558/559` 首屏 1715/1671 ms、整页 5518/5580 ms、点击 549/549 ms；因可观察差异保留为专用编译选项而不纳入普通构建，不将这一现象归因于解码或宣称稳定提速。所有长页首屏/进度/ETA/取消/Back 通过。真实峰值内存/PIII 性能仍未知。[段大小](build/adam7-pe-size.log) · [解码](build/adam7-bench-desktop.log) · [长页对照](build/adam7-first-screen-comparison.log) · [默认新版](build/adam7-first-screen-nontrace-vm.log) · [像素](build/adam7-nontrace-pixels.log)
- **签名及下一步**：[普通粉绿版](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-Adam7.exe) `9F8E4A2E9AB42725366B5A023D9F89EF9C124B66BBBB5D92BCB05C76CA643150`；[默认 AutoDebug](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-Adam7-AutoDebug.exe) `72F06152ADA793B156CCE8C1AD4BE045BE1CF34773B71E2D389463647B5F04C2`，均为 Authenticode `Valid`。下一步将图像的解码临时面与实际发布视图分开：在原固定像素总预算内复用一个大图槽的剩余空间保存多张小图，独立限定小图尺寸/数量/请求与共享等待，对大图、历史、失效和点击命中做回归，然后实现连续小图原生行排版。PNG Suite 首屏原图仍未验收，不跳过这一样本。GitHub、真声画视频和 B 站、P3 边界不变。

## 2026-12-06 · 缺图连续空白行的发布合并，PNG Suite 可读性复验

- **实现**：`win32/article.c` 对空或纯空白 alt 的外层链接图写入可点击 `[Open image link]`，成功图片仍省略替代文字。`win32/web_view.c` 不改变解析源行和图片请求，普通单流文档中未显示且无链接、无替代文字、无独立表面的连续图片行，仅保留第一条 `[Image unavailable]`，后续直接跳过原 CRLF。分带、间距、片段事件及非连续源行切断归并；表格、Flex/Grid、多栏、浮图保留原几何。片段定位和本地锚点使用已投影的图行坐标，不按删去的 CRLF 累加。仍是缺图回退，不是 inline 图片组或完整 CSS 替换元素布局。 [专项](tests/empty_pictures_autodebug.py)
- **受控样本**：同一 32×32 图组两张成功、两次解码失败、24 张以后超请求预算；桌面旧/新及 Win98 `J0000550/551` 对照为 **41→17 行**，两张成功图各 1,024 个精确颜色像素。新版首屏可见后续正文和显式 alt，空 alt 的链接替代文字真正打开目标，Back 内容区像素完全一致，页内链接可点击（短页本身无需滚动，尚不能单凭此证明远距离锚点）。每版资源仍只有四次 GET，另一次目标 GET 是主动点击。[旧来宾](build/empty-pictures-old-vm.log) · [新来宾](build/empty-pictures-new-vm.log) · [新实屏](output/empty-pictures/win98-new.png)
- **原站复验**：PNG Suite `J0000552` 直连同一 27,955 B HTML，视觉行 537→405，截图标题下原本的整屏空白现在有缺图提示、下一节标题及正文，Back 像素/坐标一致。**图片本身尚未通过**：仍有 62 条 `request budget exhausted`（末段诊断），本轮原站截图不能证明小图解码成功。`src/image.c` 当前明确拒绝 PNG Adam7 交错；下一步用可控小尺寸交错/非交错 PNG 对拍，结合原站前四个实际资源诊断辨别请求、解码与容量失败，再实现紧凑小图存储和连续布局，不简单扩大四张全尺寸表面。[日志](build/empty-pictures-pngsuite-vm.log) · [原站实屏](output/empty-pictures/win98-pngsuite.png)
- **性能与验证**：无新增固定表面、请求额度或静态可写数组；普通版较 PictureCells `.text` +704 B、`.rdata` +32 B、`.bss/.data/.rsrc` 不变。开发机文章回归、受控图组和混合表专项通过；桌面原生窗口图片优先级测试未能找到窗口（记为未验证，不视为通过），Win98 `J0000554` 图片优先级、重复图复用、源顺序与 Back 实屏回归通过（[日志](build/empty-pictures-priority-vm.log)）。Win98 同一 706 行样本 `J0000547/553` 首屏观察 538/548 ms、整页 4,994/5,388 ms、点击目标 330/557 ms；四处正文裁区像素一致，其余初期滚动条高度差异。首屏、进度/ETA、后台续排、取消、锚点和 Back 回归通过；单次时间有波动且新版观察值更高，不能宣称速度提升，后续复测。峰值内存及 P3 实测未知。[首屏](build/empty-pictures-first-screen-vm.log) · [像素](build/empty-pictures-first-screen-pixels.log) · [桌面图文](build/empty-pictures-cells-desktop.log)
- **构建**：[普通粉绿版](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-EmptyPictures.exe) SHA-256 `EEB1F2C0C970FA6E4A7F90C2A60E0C4E18B0989EFD8E20EA4D6C3B1A242F7151`；[AutoDebug](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-EmptyPictures-AutoDebug.exe) `3F0CD5758D19EAA78EC66AE3E2077806FDCBC6EA912E33455E4615C0419BA64A`，均为 Authenticode `Valid`。GitHub 原站、视频设备声画及 B 站验收边界无变化。

## 2026-12-06 · 两列表格图文单元格独立排版与 PNG Suite 新样本

- **实现**：在此前遇到的「同行两个单元格、图前文字、图、图注、图后文字」结构中，先按定宽图片和单元格各硬行的本机字形宽度计算同表共享列宽，图片行不再一律取消整表列几何。限定同表两列、无跨度、普通同字号带、最多 64 行，每个混合行最多一张有确定非百分比宽度的图及 1,536 源字节。混合行与正文浮图共用原四个稀疏双流槽；使用既有列停止点，将原 `空格/制表符/空格` 保留为三个发布空格，双流显示时不产生额外空白行。每一侧独立排版，按较高的一侧推进下一行。图片链接、拖选和后退继续用原文坐标。同表超限、复杂子盒、尺寸不能解算或过窄时整组保留可读回退；缺失图片使用同格替代文字。**仍不是表格内浮动环绕，也没有混合行完整网格边框或任意多列/跨行图像布局。** [解析](win32/article.c) · [测量](win32/web_view.c) · [双流发布](win32/flow_layout.c)
- **Win98 SE 对照**：旧版 `J0000546` 两张 100×67 图在同一横向位置，右侧文字与图注没有共同列。新 `J0000545` 表头/图注/下一行右格共用 `x=158`，左格为 `x=1`；第二个混合行右侧文字由 `(134,418)` 改为 `(158,279)`，与左图前文字同高，下一行在图后。两图分别验证 6,700 个原色像素且横向差 160 px。跨格拖选包含两个源文本，空白点击不跳，文字链接和图片链接分别到正确目标，两次 Back 内容像素一致。坏图保留同格 alt；120 px 窄表回退不丢后续文本。同样页面只发原来的资源请求，额外两次 GET 是主动点击目标。[专项](tests/picture_cells_autodebug.py) · [新来宾](build/picture-cells-final-vm.log) · [旧来宾及后续回归](build/picture-cells-other-vm.log) · [旧实屏](output/picture-cells/win98-old.png) · [新实屏](output/picture-cells/win98-pairs.png)
- **成本及回归**：不增长 256 行表格数组（轨道号高位标识混合表），复用双流缓存键、现有字体/图像缓冲和请求限制。普通版 PE `.text` +3,488 B，`.bss/.data/.rdata/.rsrc` 不变。开发机文章、明确与自动宽度浮图、跨行表格、短表、370 行共享停止点通过；Win98 `J0000548` 自动宽度浮图及上一轮表格回放通过。普通长文 `J0000543/547` 相同视口、四个预期 GET，首屏观测 536/538 ms（32/28 行先发布），完整 706 行 4,826/4,994 ms，点击目标 330/330 ms；四处文字裁区逐像素一致，初始与续排的右缘控件差异另记。单次对照不证明速度变化；混合表独立峰值/首次度量成本和 P3 尚未测。[桌面回归](build/picture-cells-regression-desktop.log) · [共享表](build/picture-cells-shared-desktop.log) · [长页像素](build/picture-cells-pixels.log)
- **签名**：[普通粉绿版](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-PictureCells.exe) `22E9DA78E06BB0F3ECC4DD8450EDE28D36AAC6214877025EA64456F95ED2004D`；[AutoDebug](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-PictureCells-AutoDebug.exe) `A4CB737A33592521B76791A0AA9225F22B2A1CB0AFE7AB2A072298FC3DF134D0`，均为 `Valid`。
- **下一批陌生页**：冻结构建后选 PNG Suite（未编写域名规则）。`J0000549` 原站直连成功，保存 HTML 27,955 B 与来宾一致，章节跳转及 Back 坐标、内容像素相同；但 `Basic PNG image types` 段有连续 32×32、`alt=""` 的图，当前截图标题下几乎整屏空白，共 537 视觉行，回传的末段资源日志有 62 条 `request budget exhausted`，不是图片测试通过。先解决无替代文字未显示图片留下的空白，以及小图连续行的可读性，设计有界的取图/表面复用方案，不直接扩大四图预算。同时继续混合表网格和单元格内浮动。原 MediaWiki 仍只有结构回放，无公网直连验收；GitHub 与 Win98 真声画、B 站、P3 的边界不变。[新原站测试](tests/auto-debug/pngsuite-origin.tbs) · [日志](build/picture-cells-next-pngsuite-vm.log) · [失败视觉样本](output/picture-cells/win98-pngsuite-next.png)

## 2026-12-06 · 自动宽度单浮图，原生图片宽度与图注预测量

- **发现**：MediaWiki Help:Images 保存页面的横向对齐示例在表格同一单元格中先放文字，再放带 HTML `width=100 height=67` 的图片及图注，之后继续文字。原站直连 TLS 超时，当前不能判定其作者样式或实际布局已通过。新增独立受控样张复现该结构及正文中的两种自动宽度浮图；冻结旧版 Win98 `J0000541` 显示正文图注和后续文字纵排，表格图片可见但该复杂行没有完整列几何。[受控入口](tests/figure_intrinsic_autodebug.py) · [旧来宾](build/figure-intrinsic-old-vm.log)
- **实现**：同一四槽单浮图计划现在接受缺省或显式 `width:auto` 的简单块。图片照既有预算取回并解码，一次取得显示尺寸；图注使用既有工作线程字体、字形度量与转换区，排除已被图片替代的 alt 字符。最大整行图注宽度与位图宽度取较大值，固定横向内外边距及父宽独立计算，保留至少 96 px 正文宽；只在浮图发布带使用该宽度，保留原普通块几何以便失败回退。宽度作为缓存比较字段；不会重新请求/解码、复制图面、扩展正文缓冲或增加槽。百分比尺寸依赖（图片 `max-width:100%` 这一无额外缩小的情况除外）、未能稳定测量的图注、复杂子盒、表格单元格或不满足空间要求时保留原路径。不是完整 CSS shrink-to-fit 或表格内环绕。[解析](win32/article.c) · [本机度量](win32/web_view.c) · [发布](win32/flow_layout.c)
- **Win98 SE** `J0000542`：420 px 父盒内右浮 100×67 图片与短图注测得宽 103 px，左浮自然大小图片加宽图注宽 214 px。右侧正文首行由 `(1,207)` 提前到 `(1,116)`，左侧正文由 `(1,183)` 到 `(227,92)`；右图与表格原位替代路径各有完整 6,700 个原色像素。图片链接点击后 Back 内容像素与坐标一致。坏图、百分比图宽回退以及表格同级文字、后续行保留；相同表格截图裁区与旧版逐像素一致。11 个预期 GET 含链接目标及 1 次失败图片，未增加图片获取次数。[新来宾](build/figure-intrinsic-final-vm.log) · [右浮实屏](output/figure-intrinsic/win98-right.png) · [表格尚未环绕](output/figure-intrinsic/win98-table-fallback.png)
- **回归与成本**：开发机文章/Markdown、自动宽浮图、原明确宽浮图、浮动菜单、跨行表格通过；Win98 `J0000543/544` 首屏/ETA/取消和原明确宽浮图专项通过。普通版 PE 相较 `FigureWrap` `.text` +2,144 B、`.bss` +64 B，`.rdata/.data/.rsrc` 不变，不扩大网络/图片/逐行资源预算。Win98 无浮长文 `J0000535/543` 同四次 GET，先显示 32 行再完成 706 行，脚本采样首屏 503/536 ms、完页 4,848/4,826 ms、点击到目标可见 330/330 ms。四处文字区像素相同，包含右缘控件的第二处裁区有 3×2 的差异包围盒；不宣称全窗相同或单次样本证明速度改善。峰值内存、自动浮图同条件测量耗时与 P3 仍未知。[桌面日志](build/figure-intrinsic-regression-desktop.log) · [来宾回归](build/figure-intrinsic-other-vm.log) · [像素对照](build/figure-intrinsic-pixel-compare.log)
- **签名产物**：[普通粉绿版](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-FigureIntrinsic.exe) `1B9A9CA9904F031C1F398BEB557D8AADAA3EF3DD20BFBA9F5481EE11E7DCDC1C`，[AutoDebug](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-FigureIntrinsic-AutoDebug.exe) `929523F07FDCBD328A378D490DD384B60E788511A9139DD5E1335EFC49D17E95`，均为 Authenticode `Valid`。
- **下一步**：已确认图片所在表格复杂行的几何故意降级，不应仅放开 float 的 `!f.table` 条件；优先建立有界的表格单元格图片/多行占位与同行高度规则，再考虑表格内浮图；另外选择未用于实现自动宽浮图的原站，独立检查通用排版。当前宿主代理成功而宿主直连 TLS 1.2 与 Win98 直连均超时，不因此放宽 TLS 验证。GitHub 原站与视频真实声画验收边界不变。

## 2026-12-06 · Win98 原生单浮图环绕，W3C 原站图注与正文并排

- **实现**：通用作者 `float:left/right` 可把一个明确宽度、正好包含一张已解码图片的块级 `figure` / `div` 浮到父盒侧面。只在高度相交的正文行缩窄；图底以下从断行位置恢复原宽，能继续排同一段而不插入正文字符。支持本侧或两侧 `clear`。图注、正文和链接保留原文顺序；按横向重排两个视觉槽，不加整图、整页或每行工作缓冲。每页最多 4 个候选、每浮图 1,536 原文字节、每组相邻正文测量不超过 4,096 原生单位，剩余文字区至少 96 px。小栏、坏图、特殊宽度或复杂并排行保留可读降级；不支持层叠浮动、精确复刻任意盒边框或完整 CSS 格式化上下文。[解析](win32/article.c) · [几何](win32/web_view.c) · [排版](win32/flow_layout.c)
- **受控 Win98 SE**：`J0000533` 按原图像素和坐标核对左右方向、同一段落重新占满行宽、清浮动、窄容器和坏图。栏缝点击不跳，拖动选区同时覆盖图注和正文链接；图片与正文的点击分别打开不同目的地，Back 恢复像素和坐标，严格 10 GET。开发机同样通过；文章/Markdown、浮动菜单、嵌套 Flex/Grid 和跨行表格回归通过。[右浮实屏](output/figure-wrap/win98-right.png) · [左浮实屏](output/figure-wrap/win98-left.png) · [Win98 受控日志](build/figure-wrap-controlled-final-vm.log) · [桌面](build/figure-wrap-controlled-desktop.log) · [布局回归](build/figure-wrap-other-desktop.log)
- **公网 Win98 SE**：`J0000539` 直接加载 W3C Figures & Captions，无域名规则。原来在图下的正文段落首行从 `(41,416)` 移到 `(41,70)`，右侧图注由 `(59,271)` 移到 `(408,271)`，返回后坐标和正文区像素一致。图像在实屏 `(619,178)`，136×201 区域逐 RGB 像素与签名桌面解码探针的独立参考一致。图片请求和表面预算不变，未声称页面全部示例逐像素等同现代浏览器。[原站实屏](output/figure-wrap/win98-w3c.png) · [直连证据](build/figure-wrap-public-final-vm.log)
- **成本**：普通粉绿版相较 `JpegCoeffSpill`，`.text` +4,352 B、`.bss` +288 B，`.rdata/.data/.rsrc` 不变；普通页不启用窄行测量，没有增加请求、图片槽或单行缓冲。在 Win98 同条件无浮动长文 `J0000529/535`，两版均四个预期 GET，先发 32 行续排到 706 行；脚本观测首屏 503/503 ms、完页 5,123/4,848 ms、点击到可见 330/330 ms。四处正文截图裁区逐像素相同；单次对照不推断提速。峰值内存、浮图同条件耗时与 P3 未测。[首屏对照](build/figure-wrap-first-vm.log) · [正文像素对照](build/figure-wrap-no-float-pixels.log)
- **产物**：[粉绿普通签名版](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-FigureWrap.exe) `AC0E55B839CDB0F4B8DEA0672A06130272F9967C501792610BCBCD36F4B3B7DA`；[签名 AutoDebug](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-FigureWrap-AutoDebug.exe) `A563967C70973DA34EFF69621638554FAF834FFB8FB32718DA4B13801B29688D`，均 `Valid`。
- **新样本**：冻结构建后选择 MediaWiki 图片帮助的真实表格内浮图，不沿用 W3C 站点。`J0000536/540` 两次来宾直连在 TLS 握手超时，HTML 未取回，不能将它判成排版失败或通过。已保留 [原站脚本](tests/auto-debug/mediawiki-images-origin.tbs)；桌面保存页确认是不同的表格单元格上下文，下一轮先区分来宾传输与排版，并用受控回放验证表格内浮图，不添加站点规则。视频真实声画、GitHub 原站与 P3 的验收边界不变。

## 2026-12-06 · 有界渐进 JPEG 系数临时回读，Win98 直连 W3C 原图通过

- **实现**：8 位 Huffman 渐进图的补齐系数 ≤512 KiB、普通单扫描 JPEG 继续原路径；Win32 对 512 KiB–1 MiB 内的超限系数使用 IJG 虚拟数组。三个分量有独立文件区间，共用一个按需打开、关闭即删的临时句柄，窗口数据仍受原 512 KiB 内存约束。最多 24 扫描、24 MiB 累计读写和 2.5 秒协作截止；取消、读写失败、临时目录不可用、超限或截断均不发布半图。临时目录需位于固定盘；不提高图片请求、压缩输入、输出表面或缓存配额。同步文件调用不能强行中断，不把此数字当硬时限或系统文件缓存上限。[浏览器解码](src/image.c) · [IJG 窗口适配](third_party/ijg/jmemnobs.c)
- **开发机**：325×480 4:4:4 合成图的驻留单扫描输出与临时窗渐进输出在三档尺寸逐像素相同；验证 512 KiB 原路径、1 MiB 整点和越界、已开文件后取消、24 MiB 流量及协作截止、截断、无临时目录的回退和文件清理。原 12 MP 普通 JPEG、透明 PNG、图文、链接、Back 和资源验证缓存通过。[解码回归](build/jpeg-coef-image-desktop.log) · [窗口回归](build/jpeg-coef-window-desktop.log)
- **Win98 SE**：`J0000527` 直连 W3C 取回原始 55,410 B `eiffel.jpg`，在 `(430,108)` 显示 163×240 全彩图；整图 RGB 与签名桌面解码探针对拍一致，Back 正文区逐像素不变。`J0000525/526` 的 148×149 较小渐进原图仍显示，正文模式也保留 Back。`J0000528` 同一 W3C 图注页面的原图已解码，另两张 JPEG 正常；图注和正文仍上下排列（X/Y 为 59/271、41/416），**图文环绕验收仍未通过**。不能把本轮说成 CSS `float` 支持。[单图截图](output/jpeg-coef/win98-eiffel.png) · [正文现状](output/jpeg-coef/win98-inline-no-wrap.png) · [原站最终日志](build/jpeg-coef-public-final-vm.log) · [小图回归](build/jpeg-coef-public-vm.log)
- **成本**：对照 `TableRowSpan`，粉绿普通版 `.text` +1,428 B，`.bss/.data/.rdata` 不变。桌面同一原图 500 次解码单次约 2.38 ms、进程读写合计约 6.6 MiB/图（包括系统缓存命中的 I/O，不等于物理盘流量，也不是 P3 数据）。Win98 普通长文相同测试 `J0000522/529` 均四次预期 GET，首屏观测 533/503 ms，仍先发 32 行并续排到 706 行；ETA、定位、Back、取消通过。单组调度结果不代表提速；峰值内存、Win98 磁盘成本和 P3 未测。[I/O 对照](build/jpeg-coef-io-desktop.log) · [首屏对照](build/jpeg-coef-first-screen-vm.log)
- **产物与下一项**：[签名普通粉绿](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-JpegCoeffSpill.exe) `9458BBEB28FE21F3CA13B4B4DABAF15D546CC6EF9C4827EEA04CD7BF3B4BCC4E`；[签名 AutoDebug](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-JpegCoeffSpill-AutoDebug.exe) `955490D8A164E148816BD48637FE77F039E412DDDDC39021877B8805E9CD7928`，均 `Valid`。下一项为本机单浮动图文流：W3C 的首个 `figure` 是 30% 宽右浮动，含图片和图注，后继段落应随可用宽度换行并在图下恢复通栏。先覆盖左右方向、窄栏降级、`clear`、正文命中、选区及 Back，再复跑已保留的公网失败门槛。GitHub 原站、视频实际声画和 P3 的验收边界不变。

## 2026-12-06 · 本机跨行单元格与列对齐：W3C WAI 原站验证

- **实现**：小型 HTML 表格的 `rowspan` / `colspan` 可共存。页面最多存 **64** 个稀疏跨度声明，逐行记录仍 **256**、轨道最多 **12**；`rowspan="0"` 结束于当前行组。工作线程按存活列槽找实际列、合并跨度宽度约束、生成制表位和共享像素边；前面被占住的行用零字符的虚拟行首停止点，未向正文插入空格或重复链接。绘图不在被合并的格中间画横线。内容在起始行靠上绘制；分带、碰撞、超宽、过长或嵌套等情况只保留可读分隔，不冒充完整 CSS 表格布局。规则长表的 512 行、24 KiB 与定位额度不改。[解析](win32/article.c) · [测量与发布](win32/web_view.c) · [表格绘制](win32/web_scroll.c)
- **附带修复**：受控过长行曾在局部表格降级后，仍因系统 EDIT 把超过 255 个原生单位的细字放进同一行，使整页掉回系统排版（`J0000519`）。排版现在允许普通文本在绘图缓冲上限处按完整字形分成视觉行，不改源文本、不放大缓冲；末尾标记和随后的常规表格仍可达。本机 4 列受控样张 `J0000520` 验证了首部/中间跨行、跨列组合、行组重置、边界像素、点击合并空白不跳、跨行拖选、实际链接和 Back 逐像素，含跨度冲突/过长行局部回退。每次 2 GET，桌面文章/Markdown、列跨度、宽表、Grid/Flex、370 行共用列回归通过。[来宾截图](output/table-rowspan/win98-controlled.png) · [来宾日志](build/table-rowspan-final-vm.log) · [桌面](build/table-rowspan-final-desktop.log) · [解析容量](build/table-rowspan-article.log) · [回归](tests/table_rowspan_autodebug.py)
- **公网原站**：Win98 `J0000521` 直接加载 W3C WAI 不规则表头页及其作者样式。“Full color”／“Sepia”由旧版 X=144／81 变为 **198／198**，并与后退还原的正文像素一致。该结果仅验收两个表的解析与所测列位，不宣称已经支持所有表格。[旧版来宾](build/table-shared-wai-next-vm.log) · [来宾实屏](output/table-rowspan/win98-wai.png) · [复跑](tests/auto-debug/wai-irregular-tables-origin.tbs)
- **成本与产物**：普通版比 `SharedTable` PE `.text` +5,120 B、`.bss` +4,640 B，`.rdata/.data/.rsrc` 不变。来宾普通长文同条件 `J0000515/522` 均仅预期 4 GET；首屏观测 500／533 ms、完整布局 4,845／5,373 ms、点击到可见 329／566 ms；两版 ETA、取消和正文像素对照通过，首屏像素比较不含滚动条。单组观测不推断实际加速或退化；运行峰值和 P3 未测。[像素比较](build/table-rowspan-pixel-compare.log) · [普通签名版](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-TableRowSpan.exe) `CFFF50231A98E5F68DE39285F2D094393583089B38B8B2A2B066BEAA5B917772` · [签名 AutoDebug](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-TableRowSpan-AutoDebug.exe) `702E217973C1FC10003DF23FF77B96B6F36F5C8C461984107A56CE7112B10B23`，均 `Valid`。
- **下一批已复现**：W3C CSS 浮动图注原站 `J0000518`，图注和正文依次垂排（X/Y 为 59/99 与 41/244），没有围绕右图流动；正文和 Back 正常。原站 `eiffel.jpg` 取回 55,410 B 但解码失败，另两张 JPEG 已解码。主机核对原图为 325×480、4:4:4 渐进 JPEG，以现解码器的填充算法需要 **944,640 B** 系数数据，超过 512 KiB 上限。下一轮分别解决有界图文环绕，以及保留图片内存边界下的原图策略，不能把网络成功当作图片已经显示。[原站基线日志](build/table-rowspan-figures-next-vm.log) · [实屏](output/table-rowspan/win98-figures-baseline.png) · [复跑](tests/auto-debug/w3c-figures-float-origin.tbs)。Win98 视频真实声画尚须可用音频设备验收，不使用无声时钟模型替代；GitHub 原站和 P3 边界不变。

## 2026-12-06 · 长表格复用共同列宽，Python 模块索引首尾对齐

- **实现**：Win98 本机识别一个超出逐行记录空间、但有相同列数、字号、盒且无跨行跨列的 HTML 表。普通 **256** 条表格记录不变；溢出部分使用一个复用行记录和范围，最多 **512 行、24 KiB 正文、2–4 列**，也受页面已有 **1,792** 个定位制表位限制。工作线程只测前置列，计算共同停止点；最后一列留至少 64 px 并在容器内换行，续行仍缩进到最后一列。发布与 Back 用同一制表位重建原生字符坐标，不在滚动时重新扫描。暂不画长表逐行底色与边框，不将可见图片、跨行/跨列、几何不一致或超限表格冒充成规则表；复杂表仍保持原文顺序和可读分隔。`display:none` 图标沿用普通 CSS 的隐藏，不做站点规则、不增资源请求配额。[解析](win32/article.c) · [布局](win32/web_view.c) · [续行](win32/flow_layout.c)
- **受控 Win98**：`J0000507` 的 370 行表在 360 px 容器内，三处说明 X=215；后部长说明在末列折行，拖选跨行且覆盖链接和续行文字，点击后 Back 恢复坐标与正文像素。2 GET（文档、目标各 1 次），隐藏图无请求。`J0000511` 的不规则长表带跨列单元，局部退化但正文仍是原生 383 行，后续另一个表和标题可达；短表、链接与 Back 正常。桌面同样通过，另过 Markdown、列跨越、宽表、表格和图片共用栏宽、Grid/Flex 回归。[正样本日志](build/table-shared-positive-vm.log) · [来宾截图](output/table-shared/win98-shared-table-late.png) · [来宾回归](build/table-shared-regression-vm.log) · [桌面](build/table-shared-desktop.log) · [解析](build/table-shared-article.log) · [复跑](tests/table_row_boundaries_autodebug.py)
- **公网原站 Win98**：Python 3.14 模块索引 `J0000508` 的 370 行表已采用共享列；前两处说明与最后 `zoneinfo` 说明的 X 皆为 **308**，对比上一版前两处 **107／84**。首部坐标与 Back 内容像素一致；原生视觉行 **551**（包含文字续行，不是 HTML 行计数）。第一轮 `J0000506` 主文档 TLS 超时；第二轮三份样式到达，一份样式和一次图标请求 TLS 超时，另一个图标成功解码。因此只验收了表格几何、正文可读及后退，不宣称原站所有样式/图片通过或公网提速。[原站日志](build/table-shared-python-vm.log) · [首次超时](build/table-shared-python-first-vm.log) · [来宾实屏](output/table-shared/win98-python-index.png) · [复跑](tests/auto-debug/python-module-index-origin.tbs)
- **性能与产物**：普通版较 `TableRowBoundary` PE `.text` +3,136 B、`.bss` +64 B，`.rdata/.data/.rsrc` 不变。同条件普通长文来宾 `J0000509/510` 各 4 GET，首屏观测 1,661／513 ms、完整布局 5,265／4,913 ms、点击到可见 567／330 ms；两版均通过后台进度、ETA、取消，首屏和页尾的正文抽样区域逐像素相同。单组时间差不用于推断加速，进程峰值与 P3 实测仍未知。[普通签名版](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-SharedTable.exe) SHA-256 `DAF269B585E4ED5AA7F3F893F6F69042A4E4B6B87F4A66A5CC8A8B96B96BD61B`，[签名 AutoDebug](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-SharedTable-AutoDebug.exe) `09EA8408D8256495C49B23C4F5301954162431EA184349630840E21454626485`，均 `Valid`。
- **下一批已复现**：冻结签名构建后选未适配的 W3C WAI 不规则表头样例。来宾 `J0000512` 取回主文档与作者样式；“Full color”与后续“Sepia”应在同一列，实际 X=144／81。正文可读，Back 坐标与像素一致，但网格几何未通过。下一步在小型表格路径实现有界行跨度占位并和列跨度共同测量，独立验证命中、选区、Back 和复杂例外，不再增大长表预算。[来宾日志](build/table-shared-wai-next-vm.log) · [复跑](tests/auto-debug/wai-irregular-tables-origin.tbs)。GitHub 原站双栏／README 原图与视频真实声画仍是独立验收项。

## 2026-12-06 · 表格首格为空时保留整页本机排版

- **问题与修改**：有独立宽度／字号的表格如果首格无文字，解析器在第一条几何记录前已经输出了单元格分隔符，导致布局带始于一行中间。`tb_flow_begin()` 正确拒绝，旧版整页退回 EDIT，不只是表格失去列对齐。现在在可见块级 `<tr>` 的硬行起点提交行几何，早于任意单元格分隔符；复用相同几何去重，包含记录耗尽后纯文本表格行。没有改源文字、分隔符和偏移，不放宽布局带合法性检查、表格行数、图片、链接或缓存限额。[实现](win32/article.c)
- **开发机 + Win98**：同一短／长样张，旧 `J0000502` 两次整页退化，短表说明栏 X=155／225；新版 `J0000503` 短表两行的说明栏均为 X=226，两行各自同行，真鼠标链接及 Back 正文像素一致。260 行表格仍按容量回退，但整页原生行流成功发布 382 行；后续另一个表和正文标题可达。每版各 3 GET。解析单测确认有第一格／前两格为空、变字号，以及第 256 条仍保留记录、第 257 条只使该表降级。桌面 HTML/Markdown、跨列、空格、表对表、宽表、Grid/Flex 回归通过。[旧版来宾](build/table-row-boundary-baseline-vm.log) · [新版来宾](build/table-row-boundary-final-vm.log) · [短表实屏](output/win98-table-empty-first-cell.png) · [桌面](build/table-row-boundary-regression-desktop.log) · [解析](build/table-row-boundary-article.log)
- **公网**：Win98 `J0000504` 打开 Python 3.14 模块索引，原生布局从旧版的 0 条测量行变为 415 行，正文可读、Back 坐标和像素不变。370 行表格仍超出版式表格预算，说明栏 X=107／84，没有通过跨行对齐检查。原站 `pygments.css` TLS 超时，其他三张日志中样式成功；不作 CSS 全部取回或原站视觉完成的声明。对保存的原站页面保留 16／256／257 行独立解析，布局带均在硬行边界，第 257 行单独复现表格首记录标记 `unsupported`；此为开发机重放，不是原站结果。[Win98 原站](build/table-row-boundary-python-vm.log) · [原站实屏](output/win98-python-module-index-flow.png) · [保存页诊断](build/table-row-boundary-python-parser.log)
- **性能与交付**：普通版较 `MulticolLong` PE `.text` −64 B，`.rdata/.data/.bss/.rsrc` 不变。同配置普通长文 `J0000496/505` 各 4 GET；首屏 531／546 ms、完整排版 4,766／4,671 ms、链接到可见 330／303 ms。首屏、页尾和目的页正文逐像素相同；进度、ETA、取消通过。单组不推断提速，峰值内存与 P3 未测。[来宾对照](build/table-row-boundary-first-compare.log) · [普通签名版](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-TableRowBoundary.exe) SHA-256 `DE08F74FA8EB42B02ABD78D969DD1BC2ABE14B321019F60E2D0B0DE50CBD253C` · [签名自主调试版](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-TableRowBoundary-AutoDebug.exe) `006B3FAD3370E5FE54C1818016169BF4FD014B525F17919051EC229AB423D17A`，均 `Valid`。
- **下一步**：在不直接增大每行表格记录数组的前提下，为规则目录型表格复用共同列停止点；实际说明列仍要受容器约束，先以可控深度验证大表、普通换行、合法溢出和 Back。保留 [Python 模块索引](tests/auto-debug/python-module-index-origin.tbs) 为未全通过的公网验收；GitHub 原站和视频真实声画目标保持不变。

## 2026-12-06 · CSS 长目录多栏：306 项，不再为每项存偏移

- **实现**：解析 HTML 时只保存首项、上一项和条目数，并逐项核实其在原文输出中恰好占一个非空硬行。列表结束后，用已验证的换行找出 2／3 栏的三个可能切点，仍最多追加 5 个布局带，不改变原文和交互偏移。移除 128 项偏移数组，保留每页 8 组及每组 12 KiB 正文检查上限。字宽预检遇到长的非 ASCII 块只按硬换行切段，每段输入不超过 4 KiB，并复用既有 ANSI／UTF-16 工作缓冲，不扩大工作区或每页链接数；长行、空行扰动、复杂碎片化和超字节上限保留单栏。Flex 仍用原先 4 KiB 总检查限额。[解析](win32/article.c) · [字宽预检](win32/web_view.c)
- **受控 A/B**：Win98 `J0000492/493` 同一张 306 项、11,934 B 的中英混合目录。旧版第 1／154 项同 X=19；新版同屏 Y=0，X=19／289。最后一段转换输入独自超过 4 KiB；右栏链接命中，返回坐标和正文像素一致，均 2 次 GET。开发机同样张、原有二／三栏、Flex/Grid、外链 CSS、宽表及文章单测（空项、断行、切点、超字节限额和下次导航）通过。[旧版](build/multicol-long-baseline-vm.log) · [新版来宾](build/multicol-long-final-vm.log) · [来宾三栏](build/multicol-long-advanced-vm.log) · [实屏](output/win98-multicol-306-items.png) · [桌面长目录](build/multicol-long-final-desktop.log) · [桌面普通版](build/multicol-long-regression-desktop.log) · [解析](build/multicol-long-article.log)
- **公网分项证据**：Win98 `J0000491` 取得 SQLite C API 索引原 HTML 与 CSS；306 项中第 1 项 `sqlite3_aggregate_context` 与第 154 项 `sqlite3_open_v2` 同行，X=70／519。点击第 1 项确实请求了文档，但目标站返回 503，未完成原站后退验证；`J0000495/497` 重试时索引本身也返回 503。不要将受控点击／Back 冒充原站通过，也不要把这几次 503 当作站点永久故障。[可见两栏](output/win98-sqlite-c-api-columns.png) · [原站日志](build/multicol-long-c-api-vm.log) · [重试](build/multicol-long-public-final-vm.log)
- **成本与交付**：普通版较 `MulticolLists` 的 PE `.bss` 减少 192 B、`.text` 增加 448 B，`.rdata/.data/.rsrc` 不变；没有增大网络、图片或缓存配额。同一冷缓存 1024×768 普通长文 `J0000487/496` 各 4 GET；首屏 533／531 ms、完整排版 4,768／4,766 ms、链接到可见 330／330 ms。正文像素匹配，首屏只允许主题滚动条差异，ETA 及取消通过；单组数据不宣称提速。进程峰值和 P3 未测。[来宾对照](build/multicol-long-first-compare.log) · [普通签名版](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-MulticolLong.exe) SHA-256 `5581611642907E6CBD1277F91AF21977F703E458A517523328C41C5681DE32C6` · [签名自主调试版](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-MulticolLong-AutoDebug.exe) `022835A0D8248D53A24118944E1F569FFF9E8BE45EC5254C3918E0A3EA68E85B`，均 `Valid`。
- **下一批陌生样本**：Win98 `J0000499` 直连 Python 3.14 模块索引，原站 370 行表格可读且 Back 像素一致，但前两处探测的说明栏 X=129／100，列未对齐。日志显示送入原生排版的第 3 布局带不在硬行边界，降级时已到 256 个表格行记录。下一步用短／长对照分别隔离「带边界不合法」和表格记录耗尽，不直接加大表格数组。[复跑脚本](tests/auto-debug/python-module-index-origin.tbs) · [公网基线](build/multicol-long-next-python-vm.log)。GitHub 原站右栏／README 原图和视频真实声画仍是独立验收项。

## 2026-12-06 · Win98 本机 CSS 多栏列表：双栏、三栏与 SQLite 原站

- **实现**：支持 `columns`、`column-width`（px/em/rem）、`column-count` 与有界 `column-gap`，在 Win98 按实际内容盒计算 2–3 栏。只对短、等行高、能在栏内排成一行的平坦列表提交多栏，保留原文顺序及链接偏移。每页最多 8 组、共 128 个直属条目，每组最多追加 5 个分栏位置；没有 DOM，没有为每个条目复制行。工作线程用现有原生字宽预检；第一条放不下就停止测量。重用已有视觉行流和命中坐标。宽度驱动的大目录只有在常规阅读宽不足、全宽确实排出多栏且不破坏既有栏或能放下的表格时才采用全宽。复杂嵌套、超过容量、变高度、跨栏元素或无法拟合的长标签保留可读单栏。本轮不是一般 CSS 多栏碎片化，也未实现任意块流、`column-fill` 和完整断栏控制。[解析](win32/article.c) · [布局](win32/web_view.c)
- **受控回归**：旧版同样张四项均在单列；最终版 Win98 `J0000484` 双栏相差 270 px，窄盒保持单栏，跨栏拖选及点空白不跳转，右栏链接可打开并逐像素回退，共 2 次 GET。Win98 `J0000483` 验证五个条目 `2/2/1` 三栏、`normal` 栏缝、12 px 内边距、长标签、嵌套列表及显式嵌套多栏的单栏回退；共 1 次 GET。开发机文章、Edge 对照、Flex/Grid、外链 CSS、宽表回归通过。[双栏来宾](build/multicol-controlled-final-vm.log) · [三栏来宾](build/multicol-advanced-final-vm.log) · [三栏实屏](output/win98-multicol-three-tracks.png) · [桌面普通版回归](build/multicol-regression-desktop.log) · [桌面三栏](build/multicol-advanced-desktop.log) · [解析](build/multicol-article-final.log)
- **无站点规则的 Win98 原站**：`J0000485` 直连 SQLite 内置函数目录并取得原 CSS；60 项中第 1 项 `abs(X)` 与第 31 项 `random()` 同行（x=70/519 px）。点击并返回后坐标和正文像素相同；仅一条主文档 GET。不是整站视觉验收。[来宾日志](build/multicol-sqlite-final-vm.log) · [实屏](output/win98-sqlite-functions-columns.png)
- **性能与交付**：相对 `SameDocAliases`，普通版 PE `.text` +5,568 B、`.rdata` +96 B、`.bss` +6,560 B，`.data`/`.rsrc` 不变；未增加网络、图片或缓存配额。Win98 无多栏的同一 1024×768 冷缓存长页旧／新各 4 GET，脚本观测首屏 538／533 ms、后台完成 4,938／4,768 ms、链接点击到可见 330／330 ms。首屏仅主题滚动条像素不同，页尾和目的页正文像素相同，两版 ETA/取消均通过。单轮不判定提速；进程峰值与 P3 未测。[性能对照](build/multicol-first-compare.log) · [普通签名版](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-MulticolLists.exe) SHA-256 `782BAF7EC1E53150EA6C22449E20EA52BF568C1AB526F1E23BDAC2D276701D6E` · [签名自主调试版](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-MulticolLists-AutoDebug.exe) `2488FED644D55858BBE7DFBBB2F37C1BB7D9BE6344C314A95913741BF140D2A4`，均 `Valid`。
- **下一批已复现**：未用于当前实现的 SQLite C API 索引含 306 个条目，也采用宽度驱动多栏。Win98 `J0000488` 读到正文，但候选未提交；第 1／154 项同 x=20 px、相差 4,437 px，未通过多栏。文章单测独立证明超过 128 项触发回退；这次公网还出现 CSS TCP 超时与 SVG 503，不能把样式缺失全归到容量。下一步用受控长列表验证固定内存下的计数与分栏切点，再用[原站入口](tests/auto-debug/sqlite-c-api-multicol-origin.tbs)复测；不直接扩大每页条目表。[失败基线](build/multicol-c-api-baseline-vm.log)。GitHub 原站右栏／README 原图和 Win98 实际出声、声画同步仍待验收。

## 2026-12-06 · 同文档章节链接原地跳转与超限回退

- **实现**：Win98 以协议、大小写不敏感主机、有效端口、去掉字面 `.`/`..` 段后的路径和原样查询判断是否为当前文档。路由只比较 `#` 前的地址；不折叠重复斜杠、尾斜杠、百分号拼写、查询顺序或空查询。绝对、相对、仅查询和省略协议的引用可复用现有布局与后退位置；HTML 字符实体和百分号片段分别解码。`<base>` 禁用别名优化；同页操作不更新地址栏 hash。未发布目标的非字面别名保留原有导航，受普通链接上限约束。未匹配的 `#top` / 空片段可复用一个已有配额内的页首目标。此判断不用于网络资源授权。[源码：URL](win32/web.c) · [解析](win32/article.c) · [绑定](win32/web_view.c)
- **受控回归**：Win98 旧版 `J0000471` 对禁止缓存的相同文档发出 **3 次 GET**（打开、点击、后退）。新版 `J0000472` 在同一样张完成更多等价链接及双层后退，**合计 1 次 GET**；`J0000470` 另验证不同端口、路径／转义／查询及 `<base>` 仍发精确请求；超出片段键配额的链接不再失效，回退到原导航并能到达目标。原位 Back 行坐标、像素均对拍。桌面专项、文章、长导航和折叠、匿名跨源 HTTPS CSS/CSP 及外链样式通过。最终版 Win98 跨文档深片段、重定向、CSS 导入亦回归。[脚本](tests/same_document_autodebug.py) · [旧版](build/same-doc-baseline-vm.log) · [新版零重复 GET](build/same-doc-only-vm.log) · [不同地址/超限](build/same-doc-edge-vm.log) · [桌面](build/same-doc-edge-desktop.log) · [跨文档](build/same-doc-fragment-final-vm.log) · [CSS 导入](build/same-doc-css-import-final-vm.log)
- **公网样本**：Win98 `J0000473` 直连 SQLite Core Functions，从函数索引实点 `abs(X)` 到命名锚点；坐标与第一张正文像素在 Back 后一致，日志只记录一次主文档获取，原站样式及 SVG 获得成功。不是全页视觉验收。另一个 `CREATE TABLE` 样本 `J0000468` 收到 744,208 B 主文档的响应头，但在脚本首屏 50 秒门槛内未得首屏，不以小页通过覆盖此结果。[原站](build/same-doc-sqlite-core-final-vm.log) · [大页失败](build/same-doc-sqlite-vm.log) · [目录实屏](output/win98-sqlite-core-index.png) · [落点实屏](output/win98-sqlite-core-abs.png)
- **成本与签名**：最多预查 128 个候选，普通不带片段的链接不调用比较器；别名最多占 32 个片段需求键里的 8 个。复用标记和目标槽；没有增加持久缓冲或资源额度。普通版相对 `FragmentLanding`：`.text` +2,520 B，`.data/.rdata/.bss/.rsrc` 不变。相同 1024×768 无别名样张 `J0000466/474` 各 4 GET，首屏、页尾和跳转目的页的正文像素一致；首屏比较排除随发布行数变化的 3 px 滚动条。脚本观测旧／新首屏 538／548 ms，后台完成 5,048／5,223 ms，跨页点击到可见 330／330 ms。单次对照含计时粒度与来宾调度，不据此推断性能变化；峰值内存和 P3 未测。[对照](build/same-doc-first-compare.log) · [普通版](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-SameDocAliases.exe) SHA-256 `659B7DE1A1A84CE9FFF130391D09751949090DB02AA8876C78D9E02968A2C8D9` · [AutoDebug](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-SameDocAliases-AutoDebug.exe) `39119A8E04A0C32FE15E4029EB962D592F91A77366D782AA9FA3FF87E8466496`，均验签 `Valid`。
- **下一批已复现**：SQLite 目录原样式用了 `columns:15em auto`，现版仍是单列。用无域名规则的样张把差异缩小为 `520px` 容器中的四个顺序列表项：Edge 第三项为右列首项（x=318），现版四项同列（x=24）；`250px` 容器作单列对照。新增[回归入口](tests/multicol_reference_window.py)目前按预期失败，[坐标](build/multicol-reference-baseline.log)已留存。下一步补受控的本机多栏列表，优先保留原文选区、后退及窄宽/复杂内容降级，不把 CSS 多栏等同于现有 Flex/Grid。GitHub 公网双栏／原图及视频来宾声画仍未验收。

## 2026-12-06 · 跨文档 `#fragment` 首屏定位与后台续排

- **修复**：旧版 `J0000451` 正确请求带查询的目标文档，但第一帧仍在页首，深处目标未排。Win98 本机解析只记录一个来访片段对应的原文偏移，不占本页链接或目标槽，不建索引树。按原始/解码拼写查可读 `id` 或 `<a name>`；原片段最多 256 字节，不支持文本片段、JS 生成 ID 或自动展开隐藏内容。避免请求泄漏：正常 GET 不含片段；文档重定向没有片段就继承，有片段（含空的 `#`）则替换。没有匹配目标时仍在页首。保留真实历史滚动，包括用户主动回到第 0 行，避免重新落到原片段。[旧版证据](build/fragment-landing-baseline-vm.log) · [解析回归](build/fragment-landing-parser.log)
- **独立本机布局**：以实际发布给 EDIT 的 ANSI/Unicode 坐标请求目标，继续使用既有行布局和定时切片。深目标达到可显示的一屏才提交，不先画页首再跳；只排到目标一屏，剩余行仍在后台。来宾 `J0000452` 首次观察时目标在第 296 行且仅发布 347 行，尾标尚无坐标；完成到 636 行后，目标坐标及正文测试区像素不变。受控脚本含中文前缀、百分号编码、真实点击、无片段 GET、重定向继承/替换/清空、缺失目标、Back 恢复用户滚到的页首。Win98 与现代 Windows 均通过；Win98 另过长菜单、空白/拖选、同页段落跳转和折叠回归。[专测脚本](tests/fragment_landing_autodebug.py) · [来宾](build/fragment-landing-vm.log) · [开发机](build/fragment-landing-desktop.log) · [链接回归](build/fragment-landing-content-link-vm.log)
- **原站与首轮陌生页**：Win98 `J0000453/454` 点击 Linux 内核文档和 Sphinx 文档正文链接，目标章节正文已在首帧可见；新选的 SQLite FAQ `J0000455` 点击 `type affinity`，在目标文档的旧式命名锚点处落屏，后台仍在排版。三例 Back 坐标和正文像素均一致。SQLite 目标仍受 28,000 B 预览上限，不宣称整页复刻。[内核/Sphinx 日志](build/fragment-landing-public-vm.log) · [SQLite 日志](build/fragment-landing-sqlite-vm.log) · [内核目标](output/win98-kernel-fragment.png) · [Sphinx 目标](output/win98-sphinx-fragment.png) · [SQLite 目标](output/win98-sqlite-affinity.png)
- **成本和交付**：普通版相对 `ContentLinkReserve` `.text` +3,168 B，`.rdata/.bss/.data/.rsrc` 不变；不增加资源额度。相同无片段样张 `J0000456/457` 均在 32 行时能读首屏，普通首屏/页尾测试区域像素散列一致，进度条和 ETA 更新、切页取消通过。脚本观察旧/新首屏 525/523 ms，后台完成 5,530/5,143 ms（单次、有调度粒度，不能据此宣称提速）；峰值内存与 P3 未测。[同样张对照](build/fragment-landing-a-b.log) · [最终首屏回归](build/fragment-landing-first-screen-new-vm.log) · [签名普通版](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-FragmentLanding.exe) `2CA7654178030DE34C906CEDB76863E9735BE9D069C00CC4AD48FD5ED23EBB63` · [签名 AutoDebug](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-FragmentLanding-AutoDebug.exe) `060911D4F6CBDFB48B54FB19D387A23803D29F37277794083F3F9830B5CC7906`，均 `Valid`。
- **后续**：无网络的就地跳转目前仍主要用于字面 `#id` 链接；相同文档的完整或相对 URL 带片段，需要按协议/主机/端口/规范路径与查询确认同页后，复用已发布的布局和历史位置。继续按不同结构的陌生页面回归；GitHub 公网样式／原图及视频真实来宾声画未在本轮解决。

## 2026-12-06 · 长侧栏不再挤掉正文链接

- **复现与修复**：Linux 内核文档用 `role="navigation"` 放置先于正文的大侧栏，旧版在 Win98 `J0000434` 可显示蓝色正文链接，但没有目标动作；受控 140 项菜单在旧版 `J0000439` 只取 `/page` 和 `/nav0`，没有章节 GET。`<nav>` / 字面 `role="navigation"` 共用至多 64 个解析链接标记和 16 KiB 解码 `href`，不会吞掉全部正文容量。保留菜单文字，不给 ARIA 地标新增布局规则。发布时先登记章节，随后处理正文 URL，再绑定侧栏 URL；普通页无需重新扫描所有标记。外链成功绑定时写入非章节标记，避免折叠后复用旧章节位置，未扩大 64 个发布槽、64 KiB 目标区或网络缓冲。没有站点例外。[旧菜单复现](build/content-link-baseline-vm.log) · [源码：解析](win32/article.c) · [源码：发布](win32/web_view.c)
- **受控验收**：解析测试验证原生与 ARIA 导航共用配额、长 URL 字节界限、后续正文及同页锚点。最终签名 AutoDebug 在现代 Windows 和 Win98 `J0000446` 通过：首个侧栏链接、正文链接、空白点击和拖选不跳转、同页锚点不发请求，Back 恢复同一行坐标和正文像素。关闭含标题的折叠项后，后续外链仍可跳转；仅缺少目标重置的对照版在 `J0000445` 未发 `/control-target`，最终版所有 5 个预期地址各 1 GET。桌面另通过 Flex 链接、行内按钮与表格命中、导航面板、原生折叠回归。[样张脚本](tests/content_link_autodebug.py) · [解析](build/content-link-parser.log) · [Win98](build/content-link-large-details-vm.log) · [折叠旧行为](build/content-link-stale-jump-vm.log) · [桌面](build/content-link-desktop-final.log)
- **陌生原站**：最终来宾 `J0000447/448` 分别从 Linux 内核 6.12 指南和新选的 Sphinx reStructuredText 入门实点正文跨文档链接，再后退，坐标与内容像素一致。内核页四张样式表（含 `basic.css` 导入）通过，标志仍受来源／策略限制；Sphinx 原标志已解码。两项只验收到达目标文档，不宣称已自动滚到目标文档的 `#fragment`。GitHub 保存响应回放仍通过 About 几何、原 README 截图和 Back；公网样式／图片未因此关闭缺口。[原站](build/content-link-public-signed-vm.log) · [内核实屏](output/win98-kernel-content-link.png) · [Sphinx 实屏](output/win98-sphinx-content-link.png) · [GitHub 回放](build/content-link-github-replay-vm.log)
- **成本与交付**：相对 `CssImportBounded`，正式 EXE `.text` +320 B，`.rdata/.bss/.data/.rsrc` 不变。12 项低压样张 `J0000441/442` 冷导航各 9 ms、各 3 GET，正文截图散列相同；这是一次对照，不推断稳定耗时或 P3 性能。峰值内存和 P3 未测。[对照](build/content-link-ab-compare.log) · [普通签名版](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-ContentLinkReserve.exe) `1F669AC98A2BA4B1D3995EAC599B56F407295EF02C219DFC1CE0DF22336A29B2` · [AutoDebug 签名版](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-ContentLinkReserve-AutoDebug.exe) `6CAD7DF0A5FF349908A1C67275CB593FBFA211B6342D09763DDCCCB3FF9195AF`，均 `Valid`。
- **后续**：增加深处、百分号编码和非标题 `id` 的目的页片段样张，再接入本机落点；不改变普通首屏、历史滚动恢复和资源配额。之后继续不同结构的陌生页面，以及 GitHub 直连 CSS／原图；视频真实来宾音频、网络播放及 P3 实测状态未变。

## 2026-12-06 · 有界 CSS `@import` 与 Win98 原站回归

- **实现**：同源外链样式支持文件开头的 `@import "a.css"` / `url(a.css)` 和已支持的媒体条件。URL 相对父样式表解算，父子都需与文档同源并通过原 CSP；跨源父表不跟进导入，也不占展开额度。按原顺序编译，规范 URL 去重下载但不去重层叠。复用导航 CSS 区和 URL 槽，活动链截断循环，每页最多 32 次导入尝试、嵌套 4 层、导入字面 URL 最长 1,024 B；原 24 请求、单表 768 KiB、全页 2 MiB、默认 8 秒限制不变。未支持内联 `<style>` 导入、CSS URL 转义、`layer` / `supports()` 导入修饰符和跨源导入；不跟随重定向。
- **本机证据**：现代 Windows 和 Win98 `J0000431` 通过精确 GET、相对地址、带查询的归一化、循环、重复引用仍层叠、原生折叠重排及 Back 像素；还验证了导入的深度、次数、共享请求、单响应字节和等待上限。慢导入来宾等到自己的时间片后丢弃，尾表取回时 CSS 累计约 6,385 ms。桌面文章、外链、跨源 TLS/CSP 及缓存回归通过；跨源样张额外证明外来表 32 次导入声明不能挤掉同源导入。[来宾](build/css-import-bounded-vm.log) · [桌面](build/css-import-bounded-desktop.log) · [跨源 TLS](build/css-import-bounded-cross-origin.log) · [回归入口](tests/css_import_autodebug.py) · [Win98 双栏/折叠截图](output/win98-css-import-chain.png)
- **原站与回放**：Win98 `J0000433` 从 W3C 原站取得 105 B `W3C-WD` 和导入的 42,334 B `base.css`，导入复用了同一 HTTPS 连接，暗色表未取回；摘要返回的坐标与像素一致。标志仍未解码，正文仍是 28,000 B 预览，不算完整还原。[W3C 日志](build/css-import-bounded-w3c-vm.log) · [W3C 实屏](output/win98-w3c-css-import.png)。GitHub 保存响应回放 `J0000435/436` 两项通过，左栏/右栏 `x=1/640`、README 12,850 青色像素，仍非公网直连证明。[GitHub 回放](build/css-import-bounded-github-replay-vm.log)
- **性能/签名**：无导入的同一 Win98 样张，旧 `J0000423` / 新 `J0000432` 请求数与正文像素完全一致，任务准备各为 374 / 324 ms（单次有网络调度，不宣称提速）。普通版本相对 `DesktopMediaCsp`：`.text` +1,792 B、`.rdata` +32 B、`.bss` +96 B（已有 24 项表各一个 32 位 URL 指针），`.data/.rsrc` 不变，无新报文或样式缓冲。峰值内存、P3 和来宾真实视频声画未新增验收。[对照](build/css-import-no-import-compare.log) · [签名普通版](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-CssImportBounded.exe) `7EFA5017B4AFF894A80495FC3E9EAE113A1B04422E457227E8D62147AFF36BEC` · [签名 AutoDebug](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-CssImportBounded-AutoDebug.exe) `7E61164E78809267A75930F3EBB1F790CF44C285169A3B157DEB8A0D957F6A49`（均 `Valid`）。
- **下一批陌生页面**：Linux 内核文档真实样本 `J0000434` 取回三张外链及样式导入的 `basic.css`，主文可读；蓝色 `Documentation/process/changes.rst` 的脚本实点未显示目标正文，整项未通过。下一步核对同一文字区域的实际点击、链接索引映射及长侧栏是否占满额度，再分开处理布局。GitHub 公网直连的 CSS／图像问题仍开放。[Linux 内核原站初测](build/css-import-kernel-origin-vm.log) · [点击前实屏](output/win98-kernel-link-repro.png)

## 2026-12-06 · W3C 陌生页面同源样式与 CSP 回归

- **从原站复现**：旧签名 `DesktopMedia` 在 Win98 `J0000420` 取回 697,033 B 的 W3C Media Queries Level 5，摘要可读且后退相同，但没有 `W3C-WD` 同源样式取回事件，专项未完整通过。开发机查看原站响应的 CSP 只有 `frame-ancestors` 与 `upgrade-insecure-requests`，代码在没有有效样式指令时把它也当成了 CSS 禁令。[旧原站日志](build/desktop-media-w3c-vm.log)
- **修复和对照**：没有有效样式指令时，若策略只含明确识别的 `frame-ancestors`、`script-src` 或已满足的 `upgrade-insecure-requests`，则不再阻止同源 CSS。已有样式指令、策略交集、`sandbox` 和跨源授权不放宽，明文不满足升级要求时拒绝。开发机验证允许/显式拒绝、未知限制、明文传输、跨源无授权不发 GET，以及 20 项图片策略回归；Win98 `J0000423` 受控样张验证同源文件、双栏与 Back。新版 `J0000424` 同一 W3C 原站成功取回 `W3C-WD`（105 B）、没有暗色 CSS 取回事件，摘要位置及内容像素返回一致。**根样式内的 `@import "base.css"` 仍未处理，W3C 标志解码也未通过，不算整页复刻。** [同源策略样张](build/desktop-media-csp-vm.log) · [跨源回归](build/desktop-media-csp-cross-origin.log) · [原站新日志](build/desktop-media-csp-w3c-vm.log) · [W3C 来宾截图](output/win98-w3c-mediaqueries.png)
- **GitHub 限制与下一步**：上一签名版的保存响应对拍 `J0000421/422` 左栏 `x=1`、About `x=640`，README 原图 12,850 个青色像素，Back 一致，确认可取回素材时的本机路径；不代表公网直连通过。下一步用 W3C 复现实现有界同源 `@import`，测试源码顺序、相对地址、循环、CSP、字节/时间上限，再看原站；GitHub 仍独立追踪取回成本和原图 DNS。[仅保存响应的回放](build/desktop-media-github-replay-vm.log)
- **签名/固定成本**：[普通粉绿 MMX EXE](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-DesktopMediaCsp.exe) `EAF039BF97C30EA373FEC7E21A97135CA783264176D69F9871367C42D5F1B713` 和 [AutoDebug](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-DesktopMediaCsp-AutoDebug.exe) `E0B0B59C8671A8D4C25019F530F48796692CE5BAA2F1EAE21A8FF865483C7F20` 皆为 `Valid`。策略修复比上一版 `.text` +224 B、`.rdata` +32 B、`.data/.bss/.rsrc` 不变；既有内存和请求上限未提高。P3 和来宾真实视频声画没有新增测量。

## 2026-12-06 · 桌面媒体条件、本机双栏与公网 CSS 等待证据

- **实现**：Win98 两套浅色阅读主题报告 `prefers-color-scheme: light`，按桌面鼠标配置支持 `hover`、`pointer` 与 `any-*` 的值和布尔式。HTML 外链、内联 `<style>`、`@media` 共用解析，未匹配的外链不发请求；仍支持与现有视口条件组合。不检测触屏／切换深色，不猜测 `data-*`，不新增站点规则、传输缓冲、缓存或等待上限。AutoDebug 同一条 CSS 资源事件附单表、累计、当次预算三项毫秒数，并将接收日志的 `wire` 更名为 `response_started`；普通版不记录这些诊断。
- **功能验收**：旧 `ReadReady` 桌面同样本未取回任何带新条件的样式，错误保留 `Unstyled rendition`。新版现代 Windows 和 Win98 SE `J0000408` 仅请求匹配的两张样式，未请求深色和触屏样式；内联、外链 `@media` 都生效，正文/侧栏横向相距 321 px，蓝色背景实绘，点击下一篇后返回坐标和内容像素一致。解析、桌面外链与跨源 TLS/CSP、来宾 gzip `J0000418` 的容量和异常边界，以及来宾 `J0000419` 的样式停滞、截断、共享预算和 Back 回归均通过。[样张](tests/desktop_media_autodebug.py) · [旧版桌面](build/desktop-media-old-desktop.log) · [来宾日志](build/desktop-media-query-vm.log) · [来宾实屏](output/win98-desktop-media-query.png) · [来宾 gzip](build/desktop-media-gzip-vm.log) · [样式等待回归](build/desktop-media-css-idle-vm.log)
- **传输复验**：Win98 受控 TLS 1.2 WSS `J0000403` 复验接收优化后的分片、17 条有序消息、Ping/Pong、异常/正常关闭、切页释放、CSP 和错名证书；是隔离 CA 的只读文本子集，不是完整 JS。[WSS 日志](build/read-ready-wss-vm.log)。本轮 ABBA `J0000409–412` 用仅 `-ReadSelectFirst` 不同的同源构建再次验证同三次 GET、CSS 连接复用和同一内容像素散列；文档 `select` 从 393/386 次降到 30/37 次。接收 144/135 ms 对 128/136 ms，结合上轮仍不宣称稳定用时改善。[ABBA 日志](build/desktop-media-receive-abba-vm.log)
- **公网边界**：默认 8 秒 `J0000413/414` 取回 GitHub HTML，但头四张 `media=all` 主题样式在双栏那次占 6,033 ms，随后 `primer` 耗尽余量，仓库样式没有取回；不能为省流量跳过这些作者要求加载的 `media=all` 样式。README 文字可读且返回像素一致，原始截图仍为 0 青色像素，本次 `raw.githubusercontent.com` 返回 `0.0.0.0`。临时 20 秒 `J0000416` 取得 `primer`/`global`，但 `github` 到单表截止，`repository` 耗尽共享预算，About 仍不在右栏；`J0000417` 另在主文档 TLS 阶段超时。未改变默认配置。独立 GIMP 原站 `J0000415` 原图和 Back 再次通过。[8 秒原站](build/desktop-media-public-vm.log) · [20 秒隔离对照](build/desktop-media-github-20s-vm.log)
- **签名/成本**：[粉绿普通版](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-DesktopMedia.exe) `7934C00AE207B387B83001AA6BFA3BD5AC3E821AA9596AF2EB63A1F2EFA66AC0`、[AutoDebug](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-DesktopMedia-AutoDebug.exe) `049B3B0F6E05943F01A78C5F4A40DEF2F61855F3ACBD7C28047F8387F0A67CE0` 均为 Authenticode `Valid`。普通版较 `ReadReady` `.text` +544 B、`.rdata` +96 B、`.data/.bss/.rsrc` 不变；峰值与 P3 未测。下一批继续隔离公网取回、完整 CSS 下的本机栏几何和原图像素；视频真实来宾声画仍未验收。

## 2026-12-06 · Win98 网络接收对照与 GitHub 直连复查

- **GitHub 原站未通过**：Win98 SE `J0000396/397` 已取回约 262 KB 仓库 HTML。外链 CSS 耗尽共享 8 秒预算，`repository` / `code` 样式未取回，About 未排到右栏；头像已解码，但 README 截图重定向目标 `raw.githubusercontent.com` 在本次来宾解析为 `0.0.0.0`，原图未显示。不将这次 DNS 观测认定为持续故障，也不把回放算作原站验收。独立的 GIMP 原站 `J0000398` 通过原图像素以及后退坐标、内容像素一致检查。[原站日志](build/github-route-baseline-win98.log)
- **接收优化**：`tls-code/src/net.c` 对上次成功读过的连接先检查取消和时限，再尝试一次非阻塞 `recv`；如暂不可读即回到原有 `select` 等待，不忙轮询，新请求写入时清除提示。普通版每连接状态增加 4 B，无新增传输缓冲、资源请求额度或超时放宽。Win98 `J0000399–402` 冷访问 ABBA（同一 1,500,193 B HTML 与两张样式表）每轮均为 3 次 GET，CSS 连接复用与首屏、后退内容像素一致。文档接收 `select` 由 387/389 次降到 33/32 次，`recv` 从 387/389 次增到 421/421 次；总调用减少，但接收耗时基线 125/139 ms、新版 151/131 ms，**没有证据证明实际提速**。日志原 `wire` 字段仅表示响应是否开始，不是字节数。[来宾对照](build/receive-ready-compare-vm.log) · [复跑入口](tests/receive_ready_guest.py)
- **构建与待验收**：[粉绿普通版](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-ReadReady.exe) 和 [AutoDebug](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-ReadReady-AutoDebug.exe) Authenticode 均为 `Valid`。开发机通过[跨源 TLS/CSS、CSP 与图片重定向](build/receive-ready-css-tls-desktop.log)和[资源缓存回归](build/receive-ready-resource-cache-desktop.log)。新版 Win98 WSS、取消/时限及原站仍待复验；下一步分别验证 CSS 在预算内取回、About 栏坐标、原图实际像素，再用不同结构的陌生页面回归。进程峰值内存及 P3 实机性能未测。

## 2026-12-06 · 视频闪光/短音同步探针与 Win98 真实输出门槛

- **可复现样片**：增加自制 8,560 B H.264/AAC-LC fMP4。三组不同亮度闪光与 997 Hz 短音用于把容器 PTS、解码 PCM 与提交时的音频钟逐项对照。FFmpeg 独立复核 30 帧亮度及三组越阈样本区间，来宾仅需签名探针，不需要 FFmpeg 或开发机预渲染。[样本说明](tests/fixtures/media-colorbars.md) · [生成/校验](tools/generate_media_sync_fixture.py)
- **开发机设备**：固定签名探针真实打开 waveOut，三次闪光在报告的设备播放位置相对 PCM 提示为 **+11.043／+7.574／+4.264 ms**，30 帧全提交、无空队列观察、暂停与取消通过。另用上次已签名粉绿 `LocalVideoDev` 运行真实文件对话框；实际客户端像素按顺序显示亮度 255／179／109（各 ±3），三次约间隔 757／747 ms；播放后返回页尾像素一致，20 次退出后句柄没有增加。两个测试没有物理采集扬声器输出或显示器刷新，不能拿这三个点宣称全片同步误差。[设备钟](build/cue-fixture-desktop-device.log) · [浏览器窗口](build/cue-fixture-browser-desktop.log)
- **Win98 SE**：`J0000394` 无声确定性模型通过，提示偏差 **+1.678／+1.769／+1.701 ms**，基线、B 帧、闪光片均按预期交付 30 帧，四次取消通过。`J0000395` 强制真设备，明确记录设备数 **0**，`waveOutOpen` 返回 2、任务退出 1，未自动降级，因此**Win98 实际出声/同步仍未验收**。本轮没有安装驱动或更改 VM 配置。[模型日志](build/cue-fixture-win98-model.log) · [设备失败证据](build/cue-fixture-win98-device.log) · [复跑入口](tests/media_sync_guest.py)
- **签名及成本**：[冻结探针](build/test_media_local_sync_cues.exe) Authenticode `Valid`、SHA-256 `1BF536D648B3C27BCCB83158D7337917C27322227519A242F7DF84C55DEEB4C4`；新增样本和统计仅进入测试探针，正式 Reader、网络缓冲和播放器运行代码均未改。P3 性能、Win98 实屏播放/设备声画、授权网络/B 站样本未验收。下一步在可回退的来宾验证兼容 AudioPCI 驱动，然后复跑设备与实际声画；HTML/CSS 侧继续陌生页面验收及 GitHub 直连定位。

## 2026-12-06 · Win98 静态折叠区 `:open` 样式与长页对照

- **复现/实现**：旧签名 `NamedDetails` 来宾 `J0000382` 正常展开正文，但找不到作者 `details:open + .proof` 的标记。在 CSS 选择器步进记录的原对齐空位存状态测试，只有实际展开的原生 `<details>` 提供该状态。同组自动关闭发生在匹配前，继续复用选择器桶、层叠和同一次重排；无显式类型的 `:open` 按 `details` 索引但不增加类型权重。非折叠元素即使有 `[open]` 也不匹配。无需增加属性槽、挂接 DOM、请求资源或扩大传输缓冲。Markdown 清除复用对象的状态掩码；不实现对话框、选择框、动态插入分组或脚本 `toggle`。[旧版复现](build/open-pseudo-baseline-vm.log)
- **Win98 SE**：新版 `J0000383` 和开发机均通过：组内切换后作者标记随之变化，独立组不变，可全部关闭再重开，Back 恢复同一展开像素且原页只取回一次（`/group` 与 `/next` 各 1 GET）。解析回归另外覆盖伪类优先级、和属性组合、拒绝错误拼写、隐藏组员、63/64 字节组名及第 32 槽边界。[Win98 日志](build/open-pseudo-new-vm.log) · [来宾实屏](output/win98-disclosure-open-pseudo.png) · [解析](build/open-pseudo-parser.log) · [桌面](build/open-pseudo-desktop.log)。普通版既有[选择器](build/open-pseudo-selector-desktop.log)和[外链 CSS](build/open-pseudo-external-css-desktop.log)桌面回归也通过。
- **原站复验**：Win98 `J0000384/385` 直连 WPT 默认折叠与 GOV.UK `[open]` 样张均通过，后退坐标和像素一致；GOV.UK 开启后的首段相对纵坐标仍为 32 px。这不是执行 WPT JS 驱动，也不是原站 `:open` 专项验收。Chrome Developers 具名样张重新直连在 `J0000390` 仍于 TLS 握手失败（0 B HTML），保留上轮回放为独立证据。[可达原站](build/open-pseudo-public-regression-vm.log) · [Chrome 直连](build/open-pseudo-chrome-origin-vm.log)
- **签名与固定成本**：[普通版](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-OpenPseudo.exe) `7E7B66A4A5474A6CFE4D1DFED1B0AF2424740D3760A8CC781BB6861406848E03`、[AutoDebug](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-OpenPseudo-AutoDebug.exe) `B8505FE114EE20086A5AC616DB105E0968E13F49C39AB96C41B693F3461A092D` 两份 Authenticode 均为 Valid，来宾专项用后者。普通版对比 `NamedDetails`，`.text` +544 B，`.data/.rdata/.bss/.rsrc` 不变，仅增加当前标记属性采样的临时状态，不增加固定选择器步长。峰值内存、P3 实机未测。
- **长页新对照**：同一 1024×768 来宾、同一冷访问样张运行 `NamedDetails`／`OpenPseudo`／`OpenPseudo`／`NamedDetails` (`J0000386–389`)，四轮均完成 706 行，首屏/进度/ETA/锚点/Back/取消通过，每轮预期 4 GET，四轮页尾和切页目标正文像素分别相同。脚本记录首屏旧 588／1,675 ms，新 1,781／549 ms；整页旧 5,702／6,543 ms，新 6,456／6,464 ms。波动及样本数不足以判定提速或回退。[旧 1](build/open-pseudo-perf-NamedDetails-1.log) · [新 1](build/open-pseudo-perf-OpenPseudo-1.log) · [新 2](build/open-pseudo-perf-OpenPseudo-2.log) · [旧 2](build/open-pseudo-perf-NamedDetails-2.log)
- **GitHub 原站重跑**：当前 `OpenPseudo` 在 `J0000391/392` 两次连接 Bitlxc 成功建立 TCP、TLS 超时；`J0000393` 的 lazygit 在 TCP 阶段超时。三次主文档均 0 字节，未进入 CSS 或图片阶段。下一步先分离 GitHub 连接问题和排版问题，再验收 About 右栏、README 原图；不靠关闭证书验证或把回放冒充直连。继续选另一个可达、未适配的公网样本验证 CSS 状态与布局。视频来宾真实音频、同步和授权样片仍独立进行。[三次原站日志](build/open-pseudo-github-origin-vm.log)

## 2026-12-06 · Win98 本机同名折叠区：受控验收通过，公网直连待复测

- **实现**：通用静态 `<details name>` 复用现有每页 32 个折叠槽；按区分大小写、经实体解码的名字跨父级分组，名称最多 63 个 UTF-8 字节。源码按文档顺序首个打开项生效，点开另一项时同组互斥，点关不自动打开其它项，独立组不受影响。复用 `[open]` 层叠与 Back 快照，不建 DOM，不增加网络请求或传输缓冲。`:open` 伪类、动态插入和 `toggle` DOM 事件不在本轮范围。
- **Win98 SE**：受控样张旧版 `J0000371` 失败、新版 `J0000372` 通过初始顺序、互斥、关闭全部、重新打开、作者 CSS、组间隔离、Back；原页 `/group` 与下一页各一次 GET。[旧版](build/named-details-old-vm.log) · [新版](build/named-details-new-vm.log)。Chrome Developers 演示的原始 5,419 B HTML 由局域网 HTTP 回放，旧版 `J0000375` 失败，新版 `J0000376` 在不依赖网页 polyfill 的情况下完成切换及 Back 像素对照，仅一次原页 GET。[旧版回放](build/named-details-chrome-replay-old-vm.log) · [新版回放](build/named-details-chrome-replay-new-vm.log)。Chrome 演示及 GOV.UK 这次直连均在 TLS 握手阶段失败、收到 0 B HTML；回放不等于原站直连。[直连日志](build/named-details-public-vm.log)
- **构建与成本**：[普通版](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-NamedDetails.exe) SHA-256 `F7A59EF40BA012B20BDDAACBA217EB7B4C88E578EB54F2C4BBAA5F9BBA89B8E7`、[AutoDebug](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-NamedDetails-AutoDebug.exe) SHA-256 `4283452FA40028407C900BBF9F54ABD3151528314E50CE7AEFD59BB3D619C06F`，两份签名均验签有效；来宾专项由 AutoDebug 执行。[解析](build/named-details-parser.log) · [桌面专项](build/named-details-desktop.log)。普通版相对 `DisclosureStyle` `.text` +1,120 B、`.bss` +2,080 B，`.rdata`、`.data`、`.rsrc` 不变。长页 A/B 见下；峰值内存未测，不外推 P3 性能。
- **补测**：同视口、同冷访问旧／新／新／旧 (`J0000377–380`) 均通过 706 行、进度和 ETA、滚动、锚点与切页取消，每轮 4 GET，页尾与切页目标正文像素分别全相等。脚本记录首屏旧 574／607 ms、新 500／570 ms；整页旧 5,083／5,558 ms、新 5,395／5,464 ms，不据此宣称提升。`J0000381` 用最终 `NamedDetails` 复跑上轮键盘、资源惰性、`[open]` 作者样式和 Back，通过。[旧 1](build/named-details-perf-DisclosureStyle-1.log) · [新 1](build/named-details-perf-NamedDetails-1.log) · [新 2](build/named-details-perf-NamedDetails-2.log) · [旧 2](build/named-details-perf-DisclosureStyle-2.log) · [旧功能回归](build/named-details-legacy-vm.log)

## 2026-12-06 · Win98 折叠状态驱动作者 CSS

- **复现**：冻结旧签名版的 Win98 `J0000358` 已出现展开动作，但 `#first[open] > .opened` 仍作用于源码的闭合状态，正文未显示；同一受控页面也检查紧邻兄弟、不同属性共用的选择器和重开后的值语义。[旧版失败](build/disclosure-open-style-baseline-vm.log)
- **实现**：每份有界折叠区快照在原相对状态掩码之外只加一个 32 位“曾切换”掩码。首次渲染照用原属性字面值（`open=false` 的存在仍表示打开）；关闭跳过该属性，重开向现有选择器属性桶提交空值。不改写原 HTML、不建 DOM、不增加每元素或 CSS 规则存储。已有的子代、后代、相邻及一般兄弟匹配器处理重排，非 `<details>` 元素不改。主文档和样式在切换期间不重复取回，图片仍遵守原有四图预算和缓存策略。
- **功能结果**：开发机/Win98 `J0000360` 同场景通过：子代和紧邻内容开关、布尔值闭合/重开、非 `open` 属性继续匹配、关闭图片惰性、键盘和 Back 的实际像素。4 次专门 CSS 切换共用一次 `/style` 与一次 `/state.css`，受控全流程共 10 个 GET。解析测试、普通版作者 CSS／外链 CSS／导航折叠回归通过。[桌面](build/disclosure-open-style-desktop.log) · [Win98](build/disclosure-open-style-vm.log) · [解析](build/disclosure-open-style-parser.log)
- **新原站**：GOV.UK Design System 的独立折叠区演示直连取得 2,127 B HTML 与两份 CSS；旧／新 `J0000364/365` 折叠画面逐像素一致，打开后首行相对纵坐标从 27 到 32，恰好补上作者 `.govuk-details[open]` 的 5 px 间隔，原站 Back 同坐标同像素。[旧版](build/disclosure-open-style-govuk-old-vm.log) · [新版](build/disclosure-open-style-govuk-new-vm.log) · [实屏](output/win98-disclosure-govuk-new-opened.png)。最终回归脚本加 32 px 坐标断言后 [重跑通过](build/disclosure-open-style-govuk-assert-vm.log)。WPT 和 HTML Reference 旧用例通过；首选陌生样本 Pico 两版均在取回 0 字节时 TCP 超时，不算兼容验收。[原站日志](build/disclosure-open-style-public-vm.log)
- **交付**：普通版相对 `NativeDetails` 的 PE `.text` +480 B，`.rdata`、`.data`、`.bss` 和字体资源不变。每份快照新增 4 B；最多两份原有 256 KiB 有效负载快照。GOV.UK 单次 UI 脚本观察从点击到就绪旧 274 ms、新 275 ms，不作显著性推断；峰值内存和 P3 未测。[普通版](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-DisclosureStyle.exe) `E0B30F25D0324581937DC03D882BA0B6D553263DE2CAEEDA73FA7B51B7CAD7F5` · [AutoDebug](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-DisclosureStyle-AutoDebug.exe) `7674CFD5D9A78F0943E16FE081BB2DECC90C7F44CED04938CB0338A5B1804E13`，均验签有效；Win98 专项用后者。
- **长文对照**：旧／新／新／旧 (`J0000366–369`)，同一 1024×768 Win98、同一冷访问长文。四轮均通过首屏优先、后台完成 706 行、进度/ETA、锚点、Back、切页取消，页尾与跳转目标正文像素全相等。脚本观察首屏旧 1,650／548 ms、新 525／1,683 ms；整页旧 6,531／6,708 ms、新 6,605／5,817 ms，波动较大，不据此承诺速度变化。[旧 1](build/disclosure-style-perf-NativeDetails-1.log) · [新 1](build/disclosure-style-perf-DisclosureStyle-1.log) · [新 2](build/disclosure-style-perf-DisclosureStyle-2.log) · [旧 2](build/disclosure-style-perf-NativeDetails-2.log)
- **下一批**：`details name` 互斥、`:open` 伪类和 `toggle` DOM 事件不在本轮验收范围。继续选择独立样本验证同名手风琴的开关、非同组隔离、原生 CSS 和 Back；仍独立跟踪 GitHub 原站双栏与 README 原图，以及 Win98 真实声音和同步。

## 2026-12-06 · Win98 原生 HTML 折叠区：鼠标、键盘与 Back

- **实现**：静态通用 HTML 在本机解析布尔 `open`、首个直属 `<summary>`、缺省标签和最多 32 个稳定槽。关闭分支不发布文本、链接或图片，标签缺失或资源超预算时回退到可读正文。重新展开使用本次导航已规范化的 HTML 和 CSS，保留既有 URL/CSP 校验及四图上限，不重新请求主文档或样式；可见图继续走已有图片资源策略，尚不保证重复展开零请求。Tab/Shift+Tab 用已映射的输出偏移遍历已发布控件，按 Enter/空格切换并恢复焦点；鼠标拖选不切换。可保留历史时按控件对应的视觉行恢复位置，同一文档更新现有历史。已知边界：只对满足保留条件、规范化 HTML 不超过 128 KiB 的通用静态页面启用，不承诺 `name` 互斥、动态 `open` 的 CSS 重算、`toggle` 事件或完整 DOM。
- **Win98 SE 最终构建**：`J0000352` 验证布尔 `open`、拖选、Tab→Enter→Space、鼠标展开、图片与子链接、后退及主文档 `no-store` 的展开可读降级。受控站共 7 个 GET：2 主文档、2 CSS、1 张仅在打开后才请求的 75×45 PNG、1 跳转、1 `no-store` 文档；关闭的独立测试页图片零 GET，展开和 Back 的内容像素相同。`J0000353` 直连 WPT 同一 1,687 B，旧版误显示的 `Summary` 已隐藏，Back 同像素；未运行 WPT 脚本。另选的 `J0000354` 直连 HTML Reference，未改浏览器或加域名规则：从 `[+]` 变 `[-]`，布局 150→154 行，标签与阅读位置不跳，Back 同坐标同像素。[受控日志](build/native-details-vm.log) · [原站日志](build/native-details-public-vm.log) · [实屏](output/win98-native-details-public.png)
- **开发机**：解析回归覆盖嵌套槽、晚到和缺省标签、隐藏标签降级、闭合资源惰性与 32 槽边界。签名调试版通过相同桌面脚本、JS/WS 定时器及调试脚本边界；普通版通过 Flex 链接坐标测试。[桌面交互](build/native-details-desktop.log) · [JS/WS](build/native-details-js-desktop.log) · [普通版链接](build/native-details-link-desktop.log)
- **开销与交付**：普通版相对 `JsTimers` 的 PE `.text` +9,536 B、`.rdata` +160 B、`.bss` +224 B，`.data` 和字体资源不变。仅含可交互折叠区的页面动态保留原始输入，最多两份，每份 256 KiB 有效负载加固定元数据；普通文章不扫描键盘动作表，不扩大正文、图片或 CSS 申请上限。进程峰值与 P3 未测。[普通粉绿 MMX](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-NativeDetails.exe) `68DC67D2D0A3A5B29F20077D78073E6AA7D7587FD889D6F9C756D42C0EA1AF55`；[AutoDebug](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-NativeDetails-AutoDebug.exe) `7F9F9810D7A7647D868B1C32D124DEBC69014E19E91ECB85B430FC55566352C8`，均验签有效，Win98 专项使用后者。
- **无折叠区长页对照**：同一冷导航样张、1024×768 来宾，旧／新／新／旧 (`J0000351/355/356/357`) 均通过首屏先显示、后台完成 706 行、锚点与后退、换页取消和 ETA／进度像素。脚本首屏旧 544／1,687 ms、新 1,698／544 ms；完成旧 5,439／6,337 ms、新 6,433／5,605 ms；首组旧／新页尾和跳转目标的正文像素逐点一致。两组交错，不据此宣称提速或排除小幅回归。[旧一](build/native-details-first-screen-old-vm.log) · [新一](build/native-details-first-screen-new-vm.log) · [新二](build/native-details-first-screen-NativeDetails-vm-2.log) · [旧二](build/native-details-first-screen-JsTimers-vm-2.log)
- **下一批**：用尚未用于实现的站点检查样式是否依赖 `details[open]`，分离 HTML 状态与作者样式的缺口；继续独立跟踪 GitHub 原站双栏、README 原图和 Win98 真正音频输出/同步。项目长期目标保持有效。

## 2026-12-06 · 本机 JS 单次定时器、取消与 WS 空闲唤醒

- **实现**：`win32/local_js.c` 在同一页面的 8 个固定槽实现函数型 `setTimeout` / `setInterval`，最多 8 个额外参数；两种 `clear*` 可互取消，已结束的 ID 不误取消复用槽。短延迟按 100 ms，超过 60 秒、字符串回调和第九个在途定时器拒绝。单次回调先释放槽再执行；最早到期优先，同截止用 ID 顺序，每个 UI 唤醒最多跑一个回调。重复计时从回调结束后算下一次，不补以前的周期。回调值保存在既有 2 MiB 限额 VM，不创建单独线程、Win32 定时器或正文缓冲。`web_view.c` 仅在 WS 批次改变定时器队列时更新已有的浏览器唤醒；连接关闭后仍可运行本页剩余定时器，换页销毁 VM。异常只丢未发布值，保留上一份可读内容；没有扩展 DOM、请求权限或脚本来源。
- **Win98 SE 和开发机**：同一个最终签名 AutoDebug 的来宾 `J0000339` 及桌面专项通过：回调参数、一次执行和顺序、取消和复用槽、满槽拒绝、WS 空闲时收到文本后安排回调、WS 正常关闭后回调、换页清理与回调异常未发布。局部更新前后的页尾坐标、内容像素相同；精确 7 次 GET（含一次 WS 升级，用新随机文本核对网络来源），无转换服务。另在隔离测试 CA 的来宾 `J0000344` 对拍 WSS，17 个有序消息后，即使连接已异常关闭，仍显示消息安排的定时器结果；保留分片、Ping/Pong、CSP、坏证书、换页释放回归。生产签名版不包含测试 CA。开发机普通版的旧 `setInterval`、实时选区、普通 WS/WSS、首屏/ETA 通过；代码经 GCC `-fanalyzer` 检查。[来宾专项](build/js-timers-vm.log) · [WS 回调实屏](output/win98-js-websocket-timer.png) · [WSS 来宾](build/js-timers-wss-vm.log) · [桌面对拍](build/js-timers-desktop.log) · [旧本机 JS](build/js-timers-legacy-local.log) · [旧 WS](build/js-timers-legacy-ws.log)
- **成本**：普通版相对 `ReaderSymbols3` `.text` +1,280 B、`.rdata` +32 B、`.bss` +160 B，`.data` 与字体资源不变。`J0000340–343` 在同一冷缓存 1024×768 来宾、同一既有 `setInterval` 样张做旧／新／新／旧对拍；各 1 GET，第三次旧式更新画面内容逐像素相同。首屏脚本观察，旧 1,665／508 ms，新 514／1,740 ms；完成旧 1,843／1,855 ms、新 734／1,912 ms；第三条更新可见旧 2,392／2,268 ms、新 1,508／2,463 ms。交错结果波动大，不推断提速或回退；高水位、精确交互延迟、P3 实机性能未测。[A/B 日志](build/js-timers-compare-vm.log)
- **签名交付**：[普通粉绿 MMX](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-JsTimers.exe) `CAAD6D7B6EA24751AEA29E0554FE09399EC18B71DA441521F8AE399D9429E361`，[AutoDebug](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-JsTimers-AutoDebug.exe) `A63C17DAF32F9F3481667D241D1A554C6E7D817F144DF61C8D964816C10160F5`，两份验签有效。Win98 定时器行为由 AutoDebug 验收。
- **下一批原站复现（未通过）**：冻结构建后选 Web Platform Tests 未适配 `details-keyboard-activation.html`。Win98 `J0000345` 直接取回 1,687 B HTML，标题可见，但默认应折叠的正文 `Summary` 已在原生正文偏移 32，断言失败。这验证了真实公开页面的 HTML 披露状态缺口，未运行网页的测试驱动，也不是键盘交互通过。下一步实现有界的原生 `<details>/<summary>`，优先验收默认状态、显式 `open`、点击/键盘、链接/图片的惰性、后退和局部回退，不写域名规则。视频真实出声和 GitHub 原站双栏/README 图仍未验收。[原站失败日志](build/js-timers-wpt-details-baseline-vm.log) · [来宾实屏](output/win98-closed-details-before.png)

## 2026-12-06 · 中文 Win98 正文符号：带圈字母、©/®、键帽与旗帜

- **原因与实现**：不是所有 `?` 都是缺少 emoji 字形。Unicode Emoji Counts 实际含 U+24B8/U+24CF、U+2027、U+202F 和 `#` 键帽序列；新选 Unicode 字符表的 `©` 已有字体轮廓，却在 CP936 转换阶段丢失。`demo/bake_emoji_font.py` 沿用旧标量别名，新增带圈拉丁字母、两种不换行空格与选定符号，共 1,465 个标量别名、273 个序列别名（12 个键帽、258 个区域旗帜、3 个标签旗帜）。仅中文 ANSI 控件且内置阅读字体已加载时使用；UTF-8 源文、URL 和缓存键不变。表格、Flex 和正文发布共用同一解码器，纯 ASCII 段直接拷贝，不新增每页缓冲；构建期生成字体和查表，运行时不解析 GSUB。两份生成产物重建后哈希一致。
- **Win98 SE 受控对拍**：`J0000335/336` 用 `GifFirst` 与 `ReaderSymbols3` 比较。同一 UTF-8 页与同样内容的显式字体别名参考，最终版内容区逐像素相同；带圈字、键帽、区域旗、标签旗、部分 ZWJ 拆分、©/®、断行空白与原有 ASCII `?` 分别断言。真实拖选、点击目标、后退通过，Back 内容区逐像素相等；两版同为三个 GET，后退无 GET。[来宾实屏](output/win98-reader-symbols3-controlled.png) · [对拍与请求日志](build/reader-symbols3-controlled.log) · [回归入口](tests/reader_symbols_autodebug.py)
- **原站来宾**：`J0000334` Unicode Emoji Counts 仍保持 12 列齐平，三 GIF 取回并解码，Back 一致。[实屏](output/win98-unicode-reader-symbols3.png) 冻结构建后选 Unicode Enclosed Alphanumerics，`J0000332` 已显示带圈字母但留下 `©` 的 `?`；修复后 `J0000333` 下载同一个 567,329 B 主文档，带圈字母和 `©` 可见，恢复同一阅读坐标与内容像素。[修复前](output/win98-unicode-circled-blind.png) · [修复后](output/win98-unicode-circled-verified.png) · [两项来宾日志](build/reader-symbols3-public.log) Emojipedia 403、Wikipedia TCP 超时，分别记为未进入排版，不算兼容性通过。
- **成本、边界与交付**：相对 `GifFirst`，字体 **+84,508 B**（低于 96 KiB 增量上限），普通版 `.text` **+1,344 B**、`.rdata` **+4,816 B**，`.data/.bss` 不变。相同来宾、视口及冷缓存脚本观察首屏 **515/514 ms**、完整 **735/735 ms**、点击步骤至目标可见 **330/330 ms**，准备均 **10 ms**；单轮脚本观察不是精确延迟基准，峰值内存和 P3 性能未测。开发机文章、宽表、Flex、Grid、外链 CSS、链接/选区与首屏/ETA 通过，解码器 GCC `-fanalyzer` 通过。不承诺完整 Unicode 字素或彩色 emoji、任意 ZWJ、跨样式/链接组合、剪贴板原码点恢复或将此静态阅读结果泛化到动态更新路径。[文章回归](build/reader-symbols3-check-article.log) · [普通版回归](build/reader-symbols3-regression.log)
- **签名构建**：[普通粉绿 MMX](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-ReaderSymbols3.exe) `6B83FFBE782F3042BCAF5D82E1C08351B52CE4F068C1C065A4ADBDE97915304D`；[AutoDebug](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-ReaderSymbols3-AutoDebug.exe) `BEE37BB8AE1B9600007BDEF18A1ADE8A249CFBA06B98AC0B15ECEF7598A40BAD`，两份验签有效。Win98 行为使用 AutoDebug 构建验收；同版 `J0000337` 再验证长页首屏只发布 32 行、后台续排到 706 行、ETA/进度条更新、滚动和切页清理。[来宾长页回归](build/reader-symbols3-first-screen-vm.log)
- **下一批**：用另一组陌生页面覆盖静态阅读与有限的动态交互，不按域名加规则。优先评估不改布局不重扫正文的 JS 单次定时器／取消语义，再用 Win98 验收局部更新与换页清理。GitHub 原站 About/README 图和 Win98 视频出声、同步及授权 B 站样本仍未验收。

## 2026-12-06 · Win98 本机 GIF 首帧，原站动画缩略图和静态插图逐像素通过

- **实现**：`src/gif_image.c` 以最多 4,096 项 LZW 字典解码 GIF87a/89a 首张图，接受全局／局部色表、透明索引、局部画面偏移、四趟交错和合法的延迟清表。GIF 网络及解码输入限 256 KiB，逻辑画布限 4 Mi 像素、单轴最多 8,192，交错图像索引最多 64 KiB；读块与解行可取消。非交错用一条索引行，不分配整图 RGBA；原尺寸行直接查色表落像素，精确半尺寸复用 SWAR 分通道求和，其他尺寸共用整数面积滤波。GIF Scratch 编译期验证能放进旧 PNG/JPEG/SVG 串行联合工作区；不新增堆分配、图片槽、预排版重扫、线程或计时器。
- **网络与显示边界**：仅 `image/gif` 和完整 HTTP 200 实体或现有同源 ETag 验证后的 304 缓存；不按扩展名猜类型。CSP/跨源/重定向限制原样执行。首张图必须有完整像素、结束代码及图像块终止；畸形首帧、超限或 Plain Text 渲染块回退 alt。后续动画帧不扫描、不播放，不验证为完整动画；若首帧覆盖范围外没有透明控制，使用合法全局底色，否则使用所在页面的实际背景。如 211,181 B 的动画仍需在原图片预算内先收完整 HTTP 实体，这不是交错渐进显示，也不是首帧按 Range 提前取回。
- **参考和来宾**：Unicode 页 `J0000314` 原站三图解码成功（336 / 211,181 / 10,347 B），12 列仍齐平，Back 内容区不变。`J0000317` 对 25 帧 AAC 赞助动画取**第 1 帧**（144×180），实屏逐像素等于 Pillow 合成参考，Back 一致。冻结构建后新选 W3C CSS2 视觉格式模型 `J0000318` 盲测：两张原 GIF 成功，匿名块示意图 299×202 与参考逐像素一致，离开返回后同一阅读坐标和像素；102,565 B 的 HTML 仍按现有 28,000 B 可见预览边界处理，未声称纳入完整排版标准。[动画首帧](output/win98-unicode-gif-first.png) · [陌生页面实屏](output/win98-w3c-gif-diagram.png) · [直连任务](build/gif-first-public.log) · [Unicode 宽表](build/gif-first-unicode.log)
- **回归**：`tests/gif_reference.py` 对拍三个 Unicode 文件，并检查随机图的原尺寸、奇数边半尺寸、其余尺度与 PNG 完全一致；生成样张覆盖 87a、偏移/局部 palette/交错/透明、动画、12 位满表不清除、前项特例、截断、无效代码、大小和取消。现代 Windows 与 Win98 `J0000319` 实点链接及 Back、另一次导航 304 后三张内容图像相同；CSP 拒绝无 GET，坏体、超限、错 MIME、206 回退不吃正文。[解码对拍](build/gif-first-reference.log) · [Win98 受控回归](build/gif-first-browser-vm.log)。旧 PNG/JPEG、SVG、资源缓存、图文交互、宽表、首屏/ETA 回归通过，GIF 源码 `-fanalyzer` 无告警。
- **成本与交付**：普通版相较 `WideFit3` `.text` +5,088 B、`.rdata` +240 B、`.bss/.data` 不变。相同视口/冷缓存 SQLite SVG 回放 `J0000321/322`（旧/新）均两次 GET，首屏观测 412/392 ms、完成 632/612 ms、准备 11/14 ms；单轮来宾结果不证明速度变化。GIF 开始被接受会取完正文图片实体而不再在 MIME 拒绝处提前断开，公网观测不可当性能对拍。峰值内存、交互延时和 P3 未测。普通/调试验签有效：[普通粉绿 MMX](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-GifFirst.exe) `5A95F80E1FF5BA2CA52F44082571764547231FBD03696E4D1631A9A406BA0214`，[AutoDebug](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-GifFirst-AutoDebug.exe) `775383FED6D7AA550EFE5A89A4342484A912C1EA9706520AB2BDC3ABD9F52913`。[性能对照](build/gif-first-svg-compare.log) · [桌面回归](build/gif-first-regression.log)
- **下一批**：Unicode 表格首列仍显示部分问号。先做字体别名、CP936 编码、长 emoji 序列三者的独立定位，再选未适配样本复验。GitHub 原站、JS 兼容面、来宾视频真实音频及 B 站仍按正式目标推进。

## 2026-12-06 · Win98 本机对齐 12 列 Unicode 宽表

- **实现**：HTML/Markdown 共用最多 12 轨和原有 1,792 分隔符容量。每次只暂存一行测宽结果，简单列更新轨道最小值；只暂留跨列约束，在定轨后把分隔符转为像素。后退只保存实际用到的分隔符。9–12 轨在自然宽超过完整内容区时才试 14 px、最多再试 12 px；紧凑间距从 4 px 起，用剩余整像素补到最多 8 px，不重扫文字。小字号和无分隔符的通栏字不随表格被放大或换字号。有限试算都不合适时按源顺序降级，仅影响当前表，滚动不重测。未修改域名规则、图片请求额度或 MMX 基线。
- **原站 Win98 SE**：Unicode Emoji Counts 直连任务 `J0000310`。自然宽 1,543 px、14 px 字仍需 1,026 px，超过 959 px；12 px 字最少需 895 px，分配间距后以 943 px 发布。三处表头从原 Y=0/29/58 变为 Y=58 同行（X=81/486/855），其余列见截图，Back 内容区逐像素不变。首列仍有部分 emoji 问号，三个 GIF 仍被 MIME 路径拒绝；本轮不把字形或图片算作通过。[Win98 实屏](output/win98-unicode-wide-table.png) · [原站日志](build/wide-fit3-unicode.log)
- **受控对拍**：Win98 旧 `J0000312` / 新 `J0000313` 用同一 HTML、相同 1024×768 客户区、冷导航；每次恰好一条表格 GET 和一条目标 GET，实点表内链接，Back 不重新取文档，且各自前后像素一致。旧头部测点 Y=92/121/150，新版均为 Y=92。准备时长均报 10 ms（来宾计时粒度内），首屏脚本观测 1645/547 ms、完成 1761/767 ms，单轮受来宾调度影响，不能据此宣称加速；未测选择手势延时、峰值内存或 P3。普通构建相比 `SvgEditor` `.text` +672 B，`.data/.rdata` 不变，`.bss` −6,880 B。[来宾 A/B](build/wide-fit3-control-vm.log)
- **构建与范围**：文章单测、旧五项表格窗口测试、首屏续排与新增宽表窗口测试通过；后者覆盖 HTML 的 12 轨自然与紧凑适配、Markdown 的 12 轨自然适配、跨列、选区、实点、Back 像素以及窄容器、13 列、过宽、分隔符用尽时局部回退。签名有效：[普通粉绿 MMX](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-WideFit3.exe) SHA-256 `C3A65788F6BF5E989CE50B27E27DFEA22031548E641C5EAC488CC69A79AA0887`；[AutoDebug](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-WideFit3-AutoDebug.exe) `7DBB54051B9A6C02B6D35219E0272C73F2D31EF5373507D2F982427DA2F4DA75`。来宾测试用 AutoDebug，普通版保持相同布局路径。[桌面专项](build/wide-fit3-desktop.log) · [回归日志](build/wide-fit3-regression.log)
- **下一批**：先把原站拒绝的 GIF 取样、区分静态和动画，在既有图片预算内验首帧，再选一个此前未用于实现的页面做直连盲测。表格仍不支持 rowspan、复杂嵌套或任意宽度分页；GitHub 原站、有限 JS 扩展、来宾视频真声和 B 站依旧待验。

## 2026-12-06 · 12 列宽表：诊断构建通过，Unicode 同行验收未过

- **在开发中**：HTML/Markdown 表格源码已记录最多 12 列，跨列信息按半字节存储；尝试复用既有固定分隔符缓冲，9–12 列过宽时在预排版阶段试一次 14 px 紧凑布局。不增加分隔符容量，也不在滚动时重测。尚未完成宽表专项和常驻内存/耗时对照，不把这次试验当成成品。
- **构建与开发机**：文章单测和现有 5 项表格窗口专项（自适应、包装单元格、跨列、同页表格、HTML/Markdown）及首屏续排回归通过。粉绿 Win98 MMX `WideTables-AutoDebug` 验签有效，SHA-256 `22B95BA752488C2973DB15E67C3A7ED9A71C82BD006182F8D6ECDA36BB63F6B6`。[桌面日志](build/wide-tables-desktop-regression.log)
- **Win98 SE 原站**：任务 `J0000308` 直连 Unicode Emoji Counts，正文可读、Back 内容区逐像素一致；三处表头仍在 Y=0/29/58，紧凑分支记录 `width=0 available=607 fit=0`，不算同行通过。三个 GIF 仍被现有图片类型策略拒绝。下一步定位紧凑测宽为何未产出有效几何，再做 12 列自然适配、紧凑布局、超限回退、交互和 Back 专项；GIF 另验。不改域名规则或扩大固定分隔符缓冲来放宽断言。已验收版本仍是 `SvgEditor`。[来宾日志](build/wide-tables-unicode-guest.log)

## 2026-12-06 · 两类静态 SVG 原图在 Win98 SE 正常显示

- **复现与实现**：桌面解码旧版对 Python `py.svg` 补写两个渐变起点的 `offset=0` 就通过；FreeBSD `FreeBSD-monochromatic.svg` 去掉编辑器注记即可通过。本轮在 `src/svg_image.c` 直接支持省略的渐变色标偏移（仍钳制并保持色标顺序），并逐项校验后忽略有限 Inkscape/Sodipodi 注记。仅在对应固定命名空间声明有效时放行；`namedview` 必须是根的自闭合子项，不能装入任何图元或其他子节点。普通属性仍走原查表；被忽略的数据不产生像素，也不建缓冲。不支持通用外来 XML、活动 SVG、远程资源或新 CSS 属性。不增加图片请求、节点、边数、覆盖率或工作上限。
- **本地像素与拒绝边界**：单测检查两种输入与显式写法逐像素一致；错误或嵌套命名空间、重复名称/ID、`href`、事件、非空 `namedview`、`foreignObject` 和坏偏移照旧失败。Python 文件是 2,041 B（SHA-256 `5865BE8BCC0AF888594903EA0112F6C8D923C5726C4081E8C856110CC7339CEF`），FreeBSD 11,007 B（`552EC3FF1D99B68B7A7D8938F37B31DDEE695C1BE1F16D39DA217E990B7E97C6`）。Edge 对照：Python 在 64×64 平均通道差 0.9324/255（原生 16×16 的画素边缘较粗，2.2448/255，高于通用对照的 2/255 门槛，不声称与 Edge 完全相同）；FreeBSD 在深底 160×50 平均差 1.6341/255。未将这些原图编译进浏览器。[单测](build/svg-editor-check-image.log) · [FreeBSD 深底对照](output/svg-editor-freebsd.png)
- **来宾原站**：`J0000302` 原 `py.svg` 16×16、`J0000303` 原 FreeBSD SVG 文件 608×164，与相同尺寸、主题底的本地参考逐像素一致，且 Back 内容区像素不变。`J0000304` FreeBSD 原网页也取回并解码标志，原命令表仍同一行两列，Back 通过；不把独立原图截图当成网页头部样式验收。`J0000305` Python 文档中的小图标已取回并解码，另一个资源 `turtle-star.png` 在 TLS 握手超时，故该次原大图复测未过。[两份原图日志](build/svg-editor-public-verified.log) · [Python 来宾图](output/svg-editor/python-icon-win98.png) · [FreeBSD 来宾图](output/svg-editor/freebsd-logo-win98.png)
- **回归与成本**：`J0000299` 的 SVG 304、gzip 三次输出与参考逐像素一致；CSP、64 KiB 限制、错误 MIME 和活动内容拒绝无变化。相同 SQLite 图、视口、缓存条件下旧／新 `J0000300/301` 均为两个 GET，首屏观测 395/394 ms、脚本就绪 1714/1769 ms，导航准备 31/11 ms；一次来宾对照不能推断快慢。普通版 `.text` +960 B、`.rdata` +352 B、`.data/.bss` 不变，进程峰值与 P3 未测。桌面资源缓存、图片/选择/后退、首屏/ETA 回归通过。[来宾受控日志](build/svg-editor-guest.log)
- **签名交付**：[普通粉绿 MMX](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-SvgEditor.exe) 4,954,384 B，SHA-256 `2DD6E8B4F85DD8CB69DEEA6E5F7E599A56DBAA02599EDB72F31F58F61C96E5A9`；[AutoDebug](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-SvgEditor-AutoDebug.exe) SHA-256 `BB2D03D601EBD919623CB22308FF49097D7DEF049D5F8D857841D8B0174E6157`，两份验签有效。

- **再试原站及下一批**：`J0000307` 再直连 Python 长页，三份 CSS、两张原图均取回；`py.svg` 解码成功，海龟 PNG 的 240×240 整图仍逐像素一致，Back 通过。冻结新版后用陌生 Unicode Emoji Counts 检查宽表。`J0000306` 原文可读且 Back 通过，但三处表头分别落在 Y=0/29/58，未通过同行验收；这张表有 12 列，超过现有 8 列几何上限，且页面中的 GIF 被当前 MIME 政策拒绝。下一轮先复现宽表在固定预算内的布局或分组方案，再单列有界静态 GIF，不靠增大全页常驻表或加入站点规则。GitHub 原站布局/图片、Win98 视频有声与音画同步、B 站及 P3 实机仍待验收。[两次来宾日志](build/svg-editor-next-sample.log) · [Unicode 宽表实屏](output/svg-editor/unicode-emoji-counts-win98.png) · [Python 正文实屏](output/svg-editor/python-turtle-win98.png)

## 2026-12-06 · 长页预览保住本机排版与正文原图

- **定位与修复**：Win98 直连 Python `turtle` 的诊断任务 `J0000284` 已解码插图，但到 28,000 B 预览上限时留下无正文的末带。末带恰好落在追加的 `\r\n[End of reading preview]` 之前，上一字节不是换行，流式排版拒绝整页；原生回退没有作者背景，因此以 `alt` 替代这幅已在异色背景下准备好的图。`win32/article.c` 在截断后不再开带，结束时丢弃没有任何源字符的末带，覆盖首个原子文本写入失败的情况。保留 UTF-8 字符边界和预览提示；未改变真正容量失败时的可读降级、资源限额或域名规则。
- **同一样张，现代 Windows 与 Win98 SE**：32,783 B 长页均收到 28,000 B 正文预览。来宾旧 `J0000289` 无排版行、无图像像素，显示 `alt`；新 `J0000290` 排出 465 行，正确绘制 4,608 个 SVG 实色像素和 24,528 个作者背景像素。实点图片跳转，Back 像素一致；新旧均仅三次 GET（文档、图片、目标），较短样张的退化、选区和链接也通过。旧／新准备均 11 ms；脚本观测首屏 503／536 ms，完成 833／866 ms，含调度与轮询，不能据此判定回归。另在 `J0000293` 独立验证首屏 32 行时仍在排，最终 706 行；ETA、滚动锚点、跳转和取消通过。[受控对照](build/preview-band-guest.log) · [开发机对照](build/preview-band-desktop.log) · [续排日志](build/preview-band-first-guest.log)
- **原站图像实证**：Win98 `J0000292` 直连 Python 原站，在 1,013 行本机布局中绘制原图。从原始 250×250 RGB 图用独立整数面积公式重算 240×240 参考，截图 `(392,238)` 开始的整幅图与参考逐像素一致（RGB SHA-256 `479A1AEAA20A09735DB5917D007B4989CFA9DAC228F46B8F0B78A0FB781F2A7D`）；Back 画面与坐标不变。不承诺站点全样式：本次 `pygments.css` 握手超时，`py.svg` 解码未通过，长页仍明确标出截断。[修复前](output/preview-band/python-turtle-before.png) · [修复后](output/preview-band/python-turtle-after.png) · [原站日志](build/preview-band-public-exact.log)
- **滚动验收样本**：冻结 `PreviewBand` 后选择未写适配的 FreeBSD Handbook *Basics*。来宾 `J0000294` 直连 197,401 B HTML，命令表的实测命令/说明在 `(1,244)` 和 `(139,244)`，Back 内容像素与坐标一致。页首 `FreeBSD-monochromatic.svg` 取回 11,007 B 但解码失败；保存源文件作下一轮测试输入，不算整站或 SVG 验收。[表格截图](output/preview-band/freebsd-command-table.png) · [原站日志](build/preview-band-freebsd.log)
- **成本与签名**：[普通粉绿 MMX](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-PreviewBand.exe) 4,952,816 B，SHA-256 `C827B49D3256E1248A074FEB2736F63B59AC139C1CDC773A66E0CC179AB8149B`；[AutoDebug](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-PreviewBand-AutoDebug.exe) SHA-256 `67CA7084DF07593F2BC0F6063A49D863A6D09CB0A8CB6E168606073DA9861FC6`，均验签有效。普通版 `.text` +64 B，`.data/.rdata/.bss` 不变，未增加固定缓冲或请求；进程峰值、交互微基准和 P3 未测。文章测试覆盖截断后样式及 UTF-8 原子写入失败，桌面首屏、图文、表格回归通过。
- **下一轮**：以两份取回但不能解码的原 SVG 做最小复现，区分可安全忽略的编辑器元数据、路径指令和绘制能力，不针对站点加规则。GitHub 原站双栏与实图、Win98 视频声卡实声与音画同步、B 站和 P3 的验收仍未完成。

## 2026-12-06 · 外链 CSS 给后续样式留时间，Win98 受控双栏对拍

- **实现**：`win32/article.c` 在装入作者样式前一次定位最后一个待加载的外链输入；`win32/web_view.c` 仍串行按文档顺序请求。同批还有后续外链、共享余量至少 3 秒时，本次预留 `min(2 秒, 剩余时间/3)`；最后一份或余量不足 3 秒时可用全部余量。默认总预算仍是 8 秒，2.5 秒读空闲、字节/请求上限、CSP/CORS、去重和层叠顺序不变。不完整响应不进入层叠或缓存；诊断区分单份时间片、共享预算和真实截断。预留是在慢表完整性与后续表机会间取舍，不保证所有 CSS 可取得。
- **Win98 SE 受控 A/B**：相同样张的旧版 `J0000277` 让一份持续缓慢到达的表耗完预算，快表没取、两栏同在 X=1，导航准备 8,089 ms；新版 `J0000278` 在慢表收到 84 B 后放弃，快表只取一次并排出 X=1/322、Y=58/58，导航准备 6,050 ms。多个停滞项合计约 8.13 秒；实际断尾仍报告响应不完整，后续表照常生效。跳转后 Back 内容区像素一致。仅为受控样张的导航准备计时，不是公网、首屏或 P3 性能承诺。[旧版来宾日志](build/css-slice-ImageContext-guest.log) · [新版来宾日志](build/css-slice-CssSlice-guest.log) · [回归脚本](tests/stylesheet_idle_window.py)
- **公开页面**：原站 Python `turtle`（`J0000279`）取到三个样式表，313,288 B HTML 达到 28,000 B 阅读预览，进入原生文本回退。正文定位和 Back 像素一致，`turtle-star.png` 日志显示解码成功，但采样截图未见预期黄色/红色；还不能断定是没有绘制还是不在采样视口。`py.svg` 解码失败。GitHub 仓库的双栏与 README 图任务（`J0000280/281`）都在主文档 TLS 握手超时，无法验收版式或图片。上轮观察到的布局 CSS 耗尽与 README 图片目标 DNS 异常仍分别待验证。[原站日志](build/css-slice-public.log)
- **构建与回归**：普通粉绿 MMX [CssSlice 签名版](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-CssSlice.exe) 4,952,824 B，SHA-256 `5FE9E0EE089EE0B799A2AFAD4C9F814C20EF2DFBE9DEE81DC57585B21CA8B0FE`；[AutoDebug 签名版](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-CssSlice-AutoDebug.exe) `74C3C9F454A32170C635F658BD5B0C339EA26E8C8F0D2AA93C3CF07A29045A76`，均验签有效。相比 `ImageContext` 普通版，`.text` +160 B，`.data/.rdata/.bss` 不变，进程峰值未知。开发机文章、外链样式、资源缓存、首屏续排、慢表与[跨源 TLS](build/css-slice-cross-origin-verified.log)通过；Win98 `J0000282` 的 [gzip、范围上限和错误隔离](build/css-slice-gzip-guest.log)通过。
- **下一批**：先定位已解码图片在长页回退中的放置与绘制，用受控样张复现后再测原站；GitHub 连通时分别对拍 About 与 README 原图。视频来宾真实声卡输出和音画同步仍待验，B 站与 P3 实机未验收。

## 2026-12-06 · 正文配图优先于导航图标，Win98 直连 GIMP 手册

- **陌生样本复现**：冻结 `ProgressiveJpeg` 后选 GIMP 3.0 *Crop* 手册。来宾 `J0000267` 成功直连，但在略过正文图片前用满额度：`prev.png`、`next.png`、`note.png`、`tip.png` 共四张，三张裁切图原色像素全部为零。不是图片格式、网络失败或站点特判问题。
- **实现**：`win32/article.c` 在已有图片标记中记录两种提示：`nav` 内的链接图，以及显式窄格（已知宽度 1–32 px）的图。`win32/web_view.c` 仅在候选超过四图时把此类图放到低优先级，显式较大图不因窄格提示降级；不靠域名、类名或图标文件名。图像发布、链接命中、几何与替代文字语义未改；四图以内仍按原顺序。提示复用结构对齐空位，原四次取回／四显示、图片和页面缓存预算均不变。
- **回归**：开发机文章测试覆盖 CSS/HTML 宽度、边界、嵌套和下一次导航清理。同一受控页面旧版四次 GET 都给了图标，新版四次都给正文图，四幅测试图均绘制且保持源顺序。Win98 `J0000268` 实点未取图的导航替代文字跳转、Back 恢复内容像素且未再次 GET；之前的少图、去重及补余位回归保留。现代 Windows 的图文、窄栏表格、导航和首屏续排也通过。[窗口及来宾回归](tests/image_priority_window.py) · [来宾日志](build/image-context-priority-vm.log)
- **公网复验**：`J0000269/271` 四次图片取回换成工具选项图和三张 `crop-grow` 正文图；三张裁切图在同一窗口累计实测 **14,242 个亮青像素**（对照 0），第二张的暗色与紫色也与原图像素计数对应。跳转定位和 Back 坐标、内容像素一致。仍有后续图片因四图预算未取回。W3C WAI 再回归 `J0000270`，原渐进 JPEG 的像素地标与页面 Back 不受影响。[旧实屏](output/image-context/gimp-crop-before.png) · [新实屏](output/image-context/gimp-crop-after.png) · [严格像素验收](build/image-context-gimp-verified.log)
- **成本**：普通版 `.text` +224 B，`.data/.rdata/.bss` 不变；受控桌面旧／新五页就绪约 **127–137／126–133 ms**，不是 P3 或真实整页渲染基准。GIMP 新旧各取四张，原图内容和网络条件不同，不用公网单次时长判断提速。相同 Win98 受控图文对照 `J0000274/275` 请求一致，准备均 12 ms；脚本首屏 1,671→535 ms、完毕 1,835→755 ms、点击到下一页 330→987 ms，单次来宾调度/等待波动不支持提速或回归结论。`J0000272/273` 本机流式与原生回退的图片命中、拖拽、文字替代与 Back 均通过。[同样本来宾日志](build/image-context-common-vm.log) 进程峰值、P3 实机数据仍未知。[普通签名版](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-ImageContext.exe) `33AA907E8C6AA7FA8E2FF831D8C3FE69461FCA98CF15A7CB710F1A7923D456C6` · [自主调试签名版](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-ImageContext-AutoDebug.exe) `1D7B63AAB8FCBB95DD5355E7A46E3C2D5B1AA5282E3F772FCC5A615DD1CD87F6`。
- **GitHub 原站独立复验**：来宾 `J0000265/266` 均取得 262,449 B 主文档与头像。前五份样式后 `primer` 未完成，后续布局 CSS 用尽共享等待；About 仍与 README 同为 X=1。README 图经合法跳转后，系统给 `raw.githubusercontent.com` 返回 `0.0.0.0`，本轮无目标 TCP 也无原图青色像素；未修改 DNS、证书、来源政策或项目仓库。只确认这两次来自不同阶段的失败，不判定原站长期状态。[直连诊断日志](build/progressive-jpeg-bitlxc-direct.log)
- **下一批**：用分段／停顿样式夹具区分共享预算用尽与真实截断，再评估如何在不延长总等待的情况下让后续样式更有机会完成；继续用新的图文页检验正文优先策略是否误伤必要插图。GitHub 原站仍须分别验收左右栏和 README 原图，视频真实出声、音画同步、B 站、正式视频发布及 P3 性能不算完成。

## 2026-12-06 · 有界渐进 JPEG，Win98 直连 W3C 原站显示原图

- **复现**：未加站点规则。冻结 `FontRelativeDim` 后选 W3C WAI *Informative Images* 作为新样本。来宾 `J0000256` 取到 4,209 B 的 `dog.jpg`，普通 JPEG `counter-clockwise.jpg` 显示，但 `dog.jpg` 解码失败；原图确认是 148×149、8 位渐进 JPEG，旧实现显式拒绝多扫描 JPEG。初版脚本从章节标题跳转后段落不在屏内，修正为直接定位目标段落再上滚四行；不把旧任务的定位失败误报为解码失败的证据，解码失败由独立资源日志证明。
- **实现**：已有 IJG 整数解码器接收有界的 8 位 Huffman 渐进 JPEG。按各分量采样补齐后的 DCT 块数，在分配前卡住 **512 KiB 系数数据**；预读按 iMCU 行／扫描边界响应取消，最多 **24 个 SOS**。完整解码后才发布，经原缩小 IDCT 和行重采样输出，不新增常驻像素缓冲，不在滚动重解码；拒绝过限、截断、其它多扫描格式时保留替代文字。不改变网络、资源上限、缓存或来源策略；系数数据上限不包含解码器池管理、行及其它工作内存。
- **开发机**：`tests/check_image.ps1` 验证合成基线/渐进图在原尺寸和两档缩放逐像素相同，512×512 灰度恰好到系数上限而 513×512 拒绝，24/25 扫描分别接受/拒绝，并验证取消、截断。重跑图文布局、首屏、资源缓存；更新旧图片窗口测试等待真实绘制后采样，修复新旧 EXE 共有的截图时序问题，仍检查 12 MP 普通 JPEG、PNG 精确面积采样、滚动复用和错误回退。
- **Win98**：`J0000259/260` 分别在直接图片导航和正文中验证原图 7 个颜色地标，确认 148×149 的源图在 `(438,108)`／`(438,195)` 呈现。正文解释段落可见，Back 恢复坐标并逐像素一致；站点后续配图仍会碰到四图预算，没有提高请求配额，也不宣称实现该站的图文环绕。另 `J0000261/262` 通过受控 SVG 成功/失败、选区、点击和 Back 回归。[正文实屏](output/progressive-jpeg/win98-wai-inline.png) · [独立图实屏](output/progressive-jpeg/win98-wai-dog.png) · [公网日志](build/progressive-jpeg-public-verified.log)
- **性能与产物**：普通版比 `FontRelativeDim` `.text` +384 B，`.data/.rdata/.bss` 不变。WAI 原 JPEG 的系数负载为 76,800 B，仅解码期间存在。Win98 相同非渐进图文对照 `J0000263/264` 请求数一致，准备 11→12 ms、脚本首屏 1,648→524 ms、完毕 1,852→744 ms、点击到下一页 330→330 ms；脚本时间受来宾调度影响，不当作提速结果。进程峰值、渐进大样本和 P3 性能未知。[受控日志](build/progressive-jpeg-common-vm.log) · [普通签名版](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-ProgressiveJpeg.exe) `7362F95197D687FDF4E1EBE8EF8345E483CA5D3CD217E6F3E2BDD6EAED5E77AE` · [自主调试签名版](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-ProgressiveJpeg-AutoDebug.exe) `82026F332D06F1599E811658D047A19640AF0DD25B0860EBAE0AC3D37CD4B32E`。
- **下一批**：选未适配的另一图文页，记录图片缺失是否发生在请求预算、来源、格式或布局阶段；保留 WAI 的普通／渐进对照。继续分开复验 GitHub 原站 About 和 README 实图，不以回放结果替代。Win98 视频真实声卡输出与同步仍待验收；B 站、正式视频发行与 P3 实机性能不算完成。

## 2026-12-06 · 本机 CSS 相对字号尺寸与 PostgreSQL 页眉修复

- **实现**：简单 `em/rem` 用现有 16.16 定点值携带单位，支持 `width`、`height`、`min-width`、`max-width`、`flex-basis` 及这些属性中的延迟 `var()`。在层叠后、发布布局盒或拟合图片前一次换成像素。继承的计算字号通过行内祖先传递，不用限制在 8–36 px 的绘制字号代替。没有改变 `calc()` 等函数里的单位支持，也不是完整高度模型。
- **回归**：文章测试、图文、嵌套 Flex、Grid、文档结构、外链样式、首屏及资源缓存应用窗口通过。Win98 `J0000253` 验证 96×48、42×21、72×36 三处真实几何，相对写法和等效像素写法图像与正文完全一致，Back 像素一致；旧 `J0000252` 还会 GET 零宽图，新版不会。像素对照组新旧准备皆 5 ms；首屏和完成仍有明显脚本调度起点差异，不当成性能变化。[专项脚本](tests/font_relative_dim_autodebug.py) · [Win98 对拍日志](build/font-relative-dim-vm.log)
- **原站验收**：Win98 `J0000254/255` 直连 PostgreSQL 15 教程，三份样式和真实 50,279 B 象标皆加载，页眉象标实心蓝像素边界由 **204×213** 降到 **27×28**（含轮廓的拟合图约 31×32；检测的是图案而非下方横幅）。页眉和正文定位后返回均保持坐标与页面像素。此次只验收页面中该处尺寸、可读性和后退，不代表整页与现代浏览器一致。[Win98 实屏](output/font-relative-dim/win98-postgresql-logo.png) · [原站日志（含后续 WAI 旧版复现）](build/font-relative-dim-public.log)
- **成本与签名**：普通版相比 `ImageCspStar` `.text` −1,280 B，`.rdata/.bss/.data` 不变，未扩大资源上限；实际进程峰值和 P3 计时未测。[普通签名版](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-FontRelativeDim.exe) `B0A65280B9CD57410C5AC57E7A821C809C4750E52637401E5985190EE2819948` · [自主调试签名版](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-FontRelativeDim-AutoDebug.exe) `91F8046294367B96E42604F272565B008F07BAFDD592B1588F85440CDD060A91`。

## 2026-12-06 · 同源图片 CSP 通配匹配与 PostgreSQL 原图验收

- **实现**：`win32/web.c` 的被动文章图片识别同源 URL 上的裸 `*`，同源含协议、主机、端口。`img-src` 优先于 `default-src`，同策略不重复采用后出现的指令，不同策略仍取交集；匹配到一项后跳过同一源列表剩余项，但继续扫描沙箱、明文升级与后续策略。本切片不是完整 CSP：裸 `*` 不扩大跨源直取或跳转的白名单、不开启 `data:`，不改变 CSS/CORS。图片 MIME、地址、请求上限与跨源不转发凭据约束不变。
- **开发机与受控来宾**：现代 Windows 20 个图片策略分支及 CSS 跨源 TLS、资源缓存、首屏交互回归均通过。Win98 `J0000243/244` 同一八组样张：新版 `/star`、`/star-default`、`/star-combined` 才各新增一个合法 GET 并画出 PNG；拒绝项零图片 GET，替代文字仍可见；`default-src *` 不请求样张 CSS。Win98 TLS `J0000249` 用隔离 CA 验证同主机不同端口：裸 `*` 不能授权直取或跟随重定向，显式端口来源仍可显示，无凭据或缓存验证标识转发，原来的单次跳转、DNS 拒绝、后退像素仍通过。[HTTP 脚本](tests/image_policy_autodebug.py) · [TLS 脚本](tests/image_redirect_autodebug.py) · [TLS 来宾日志](build/image-csp-star-tls-vm.log)
- **Win98 公网**：PostgreSQL 15 教程 `J0000245` 直取 50,279 B 象标，页眉检测到 23,882 个原图实心蓝像素；`J0000246` 在正文锚点返回后位置及截图区域保持一致。**取图已通过，不是版式通过**：原站样式里有 `height:2rem`，当前 logo 仍偏大。冻结后新选 Django 5.2 教程 `J0000247` 能直读、定位并返回到 `Creating a project`，坐标与内容像素一致；跨源作者样式和图片未应用，不宣称还原站点界面。[PostgreSQL 来宾图](output/image-csp-star/win98-postgresql-logo.png) · [Django 来宾图](output/image-csp-star/win98-django-project.png) · [原站验收日志](build/image-csp-star-public.log)
- **成本与签名**：普通版较 `BlockSurface` 仅 `.text` +64 B，`.data/.rdata/.bss` 不变，没有新缓冲或请求额度。来宾同条件显式 `'self'` 对照，旧／新准备 12／12 ms，脚本首屏 432／402 ms、完毕 652／622 ms，请求数相同。新增通配样张原来拒绝图片、现在确实下载解码，准备 1→2 ms，功能等价对照以 `'self'` 为准。另在同样图文/交互样张 `J0000250/251` 均发相同请求，旧／新准备 11／12 ms，脚本首屏 522／1,620 ms、完毕 742／1,842 ms，点击到完成 747／330 ms；受来宾调度与脚本等待影响，单轮不作提速或回归结论。进程峰值和 P3 未测。[普通签名版](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-ImageCspStar.exe) `7DC0F2BCC267CA9979BB8BD479DA9371A1BACF0A56743BFFA4D406FE7DD9FC33`；[自主调试签名版](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-ImageCspStar-AutoDebug.exe) `EFEB957AFB71DC4F1A562B425D26F2C3A5B65A923E10AE241A7B870F7AE14C3B`。
- **下一批**：在本机排版前，将图像的 `em/rem` 等支持单位按当前与根字号求成尺寸，再做现有的比例与栏宽裁定。开发机受控复现：根 24 px、局部 12 px 时，`height:2rem` 仍画成原图 160×80，等效 `height:48px` 正确画成 96×48；下轮把两者加入像素回归，再复验 PostgreSQL 与新的陌生图文页面。[复现日志](build/image-csp-star-rem-probe.log) · [复现入口](build/probe-image-rem.py)。不因 Django 样本放开所有跨源资源。GitHub 原站双栏与 README 图片、视频真实声卡输出与音画同步仍独立待验。

## 2026-12-06 · 通用 CSS 不透明块背景与透明图合成

- **实现**：本机文章编译记录最多 64 个嵌套实色盒。背景只使用已发布可见正文／图片行归并高度，左右跟随最终栏几何与受支持的横向内边距，按祖先顺序裁剪填充；文本对实际底色计算对比度。透明图在解码时使用所属色面，不增加 alpha 位图；尺寸与底色同时匹配才复用解码结果，连续同 URL 可共用压缩响应。原生 EDIT 回退保留不同底色图片的替代文字，不把预合成彩块画到主题色上。未实现空盒背景、完整纵向内边距、背景图、半透明色面、复杂覆盖层。
- **自动回归**：[块背景样张与脚本](tests/block_surface_autodebug.py) 通过现代 Windows 和 Win98 SE `J0000234`／`J0000242`：嵌套两层、外边距露出父色、同 URL 在两种底色各显示一次但只取一次、Flex 两栏间距与不等高、点击导航、Back 内容像素一致。另用 4,100 个换行超过行表预算，确认原生降级保留彩底图片 alt、普通底图片仍有 64 个标记像素。文章测试校验 64 项上限和下一页重置；开发机首屏、Flex、Grid、链接盒、表格自适应、图文、缓存和外链 CSS 回归通过。[来宾卡片](output/block-surface/win98-cards.png) · [双栏](output/block-surface/win98-two-columns.png) · [原生回退](output/block-surface/win98-native-fallback.png)
- **公网 Win98 SE**：curl 原站 `J0000230` 取到 20,342 B 样式和 473 B 白色 SVG；新验收要求白色像素同一行左右有原站深蓝 `#093754`。旧 `J0000220` 命中 0，新版命中 190，返回后坐标及内容像素一致；不代表还原完整导航。IANA `J0000231` 仍有 1,167 蓝／432 绿像素。冻结实现后新选 PostgreSQL 15 教程 `J0000232`，三份原站 CSS 均成功，正文定位及返回像素一致；页眉象标未显示，日志是来源或策略拒绝，不能算图像或整站验收通过。[curl 改前](output/block-surface/win98-curl-before.png) · [改后](output/block-surface/win98-curl-after.png) · [PostgreSQL](output/block-surface/win98-postgresql.png) · [来宾原始记录](build/block-surface-public.log)
- **预算与签名**：相对上一普通粉绿版本，PE `.text` +2,016 B、`.bss` +4,096 B，`.data/.rdata` 和行表容量不变；未增加图片槽、请求额度或新位图分配。两轮交替的同样张冷访 `J0000235–238` 同一图文页均只请求 HTML 和一张 PNG：旧／新准备 11–12／11 ms，脚本首屏 527–1,632／524–548 ms，整页 1,834–1,847／744–768 ms，实际点击至目的断言 330／605–685 ms。这是含脚本轮询、网络与来宾调度的少量样本；点击端到端曾偏慢；随后加目标页分段日志的 `J0000241/242` 两版均为点击到完成 330 ms，目标页工作线程准备旧／新 2／1 ms，偏慢未在本轮对照复现。数据不足以宣称提速或排除回归。峰值内存及 P3 未测。[标准签名版](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-BlockSurface.exe) `3FF097F99AD13CC0D11D62FCDAFD7715BE3E4D1E889DF3EF8E6F2C729895B401`；[签名自主调试版](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-BlockSurface-AutoDebug.exe) `28F4AAC5A0DF82CE8C7D8D79DD2B4B1F2DE5EDA0F2E032EB10B44EC168898602`。
- **下一批**：先分开复现 PostgreSQL 图片策略与链路。开发机抓到的原站响应含 `img-src * data:`，现有策略匹配器不支持裸 `*`；同源受控四组已复现裸 `*` 不发图片 GET、相同页面换成显式 `'self'` 就显示、第二条策略拒绝仍优先（[诊断日志](build/block-surface-csp-probe.log)）。下一步补标准匹配范围，同时保留跨源、多个策略交集、MIME 与地址限制，再用原站和另一陌生样本复验。GitHub 右栏／README 原图直连和 Win98 视频真实出声、同步继续单独验收。

## 2026-12-06 · SVG 圆环、单线段描边与带中心旋转

- **通用实现**：`src/svg_image.c` 支持外链 SVG 的有界 `rotate(angle[,cx,cy])`，四分之一转直接用整数矩阵，其他角度每个变换只求一次正余弦；允许惯用 `aria-label` 而不当作绘图内容。无填充的圆以外轮廓和可选内轮廓一次求覆盖率；`line` 和单线段 `path` 支持 butt/round/square 实色描边、独立的描边透明度，含显式零长度和没有线段的区别。任意多段路径描边、复杂 joins、同时异色填充与描边等仍不在本轮范围，不交付“完整 SVG”。
- **优化与固定成本**：原有边、行缓存与资源额度不变；一条横向覆盖区用整数一次加四个独立字节，最大计数为 16，不发生跨字节进位；纯色不透明行不进入梯度取色或 alpha 乘法。较 `SvgPreamble`，普通版 PE `.text` +5,364 B、`.rdata` +192 B，`.data`／`.bss` 不变。i686 `-O2` 栈报告 `render` 单帧 1,548→1,652 B，不是进程峰值。同一开发机基准壳交替各 5×500 次，旧／新 SQLite 0.504／0.388 ms，IANA 0.318／0.318 ms，两组位图 SHA-256 均不变；启用全部不同单测的壳中 IANA 0.322→0.430 ms、SQLite 0.500→0.484 ms，说明结果对构建布局敏感，不能外推实机。Win98 同视口冷访 `J0000225/226` 仍各两次 GET，准备旧／新 15／11 ms、脚本首屏 397／439 ms、完毕 617／659 ms；单轮不作快慢结论。未单测交互延迟、进程峰值及 P3。[来宾对照](build/svg-geometry-final-timing.log)
- **开发机**：图像单测与 i686 `-fanalyzer` 通过；检查了旋转中心、端帽、圆环中心、裁剪、独立透明度、坏旋转和多段路径不误当成单线段。新合成样本与 Edge 平均绝对通道误差 0.41/255；curl 用深底对拍为 0.29/255；W3C 288×192 为 0.74/255，72×48 的细线抗锯齿仍有差异（2.63/255，未通过原通用基准的均值门槛）。Win32 桌面窗口传输回归及 CSS/PNG 资源缓存回归通过。[新样本](tests/fixtures/stroked-svg.svg) · [深底对拍](output/svg-geometry/curl-svg-dark.png)
- **Win98 SE 验证**：`J0000220` 直连 curl 文档，原图 473 B 成功解码，页眉局部有 242 个纯白像素，返回后内容区逐像素一致；原站深色 `.sitenav` 背景未画满容器，白图在本机仍很淡，不算页眉视觉还原。未为该站点写规则的 W3C 独立 SVG `J0000221` 直连取得 50,203 B，显示 83 个主色蓝像素，返回后图像保持；`J0000222` 保持 IANA 1,167 蓝／432 绿。合成新图 `J0000223` 新响应、304 和 gzip 与开发机参考像素一致，CSP、错误 MIME、主动 SVG 和超限继续拒绝。[curl](output/svg-geometry/win98-curl-header.png) · [W3C](output/svg-geometry/win98-w3c-icon.png) · [合成图 Win98](output/svg-geometry/win98-stroke-fixture.png) · [原站日志](build/svg-geometry-final-public.log)
- **签名交付**：[粉绿 Win98 MMX](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-SvgGeometryFast.exe) `942027DA9275908AE366EF2F9933ECFCBA43655A5E8687094C5C61E24BAC5BF3`，[自主调试版](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-SvgGeometryFast-AutoDebug.exe) `B6C7FBECB2ED8DB6A05CDCC5CECE492DC46C8B520D56018F13AFAB85C263651E`，均验签有效。下一轮以静态容器背景与其子图片的组合为通用缺口：先复现已下载的 curl `.sitenav {background-color:#093754}` 没覆盖图片所在区域，再取新的导航/卡片页面验收容器范围和图片透明区，保留固定带缓存；不靠给白色 SVG 换颜色掩盖 CSS 失败。GitHub 原站双栏／README 原图和 Win98 真实有声视频继续独立验收。

## 2026-12-06 · Win98 本机显示 IANA 原站页眉 SVG

- **原因及实现**：原始 32,870 B SVG 同时使用 SVG 1.1 PUBLIC 声明、根级命名空间／坐标／绘图提示，以及 `g` 内定义的线性渐变，不是 HTTP 或资源额度问题。标准声明仅按固定字面值跳过，不读取 DTD 或展开实体；不是放开任意 XML。根级 `x/y`、`xml:space`、合法 XLink 命名空间及不生效的滤镜背景提示经过校验后不参与绘制。线性渐变也可在 `svg` 或 `g` 下由 `url(#id)` 引用，只有实际填充时才编译渐变表，滚动继续复用缩略图。不加站点规则，不引入外部 SVG 引用。
- **开发机证据**：合成图验证根级元数据不移动图形、向前引用的组内线性渐变命中首尾纯色，继续拒绝未知外部 DTD、内部子集、重复或错位声明、外部引用和非法梯度子树。IANA 原图在 234×72 下与 Edge 对拍，平均绝对通道误差 1.55/255，最大通道误差大于 24 的像素占 3.04%。SVG 新响应、304 和 gzip 的像素回归及跨重启 CSS/PNG 资源缓存回归通过。[解码结果](output/selector-pool/iana-svg-reference.png) · [Edge 对照](output/selector-pool/iana-svg-reference-edge.png)
- **Win98 SE 直连**：`J0000206` 取得原站 HTML、CSS 和 SVG，可见页眉有 1,167 个蓝色及 432 个绿色纯色像素，与 234×72 解码图计数一致；Back 后页面坐标及内容区像素一致。`J0000204` 的侧栏、表格标记和 Back 另通过，截图仍有部分阿拉伯文等缺字，不能据此认定国际化或整页样式完整。`J0000207` 的 304、gzip、CSP、错误 MIME 和超限回归通过，允许的三种图片输出对比误差为 0。[来宾实屏](output/svg-preamble/iana-win98-header.png) · [公网像素日志](build/svg-preamble-iana-verified.log) · [受控回归](build/svg-preamble-win98-regression.log)
- **固定成本与性能对照**：SVG 输入上限仍是 64 KiB，节点 128、边 4,096、同一扫描线交点 256；仍借用 JPEG/PNG 工作区，未增加请求额度。普通版相对 `SelectorPool` 的 PE `.text` +1,696 B、`.rdata` +224 B，`.data`／`.bss` 不变。同一 SQLite 位图开发机交替进行 5 组各 500 次裸解码，产物 SHA-256 一致，单图各组耗时中位数旧 0.594／新 0.486 ms；不能外推到 P3。Win98 同视口受控冷访 `J0000208/209` 各两次 GET，导航准备 11／15 ms、脚本首屏 427／404 ms、整页 647／624 ms。单轮不据此判定加速；本轮未改动点击逻辑，未单测交互延迟、峰值内存与 P3。
- **下一批证据**：curl 文档 `J0000205` 读取到外链 CSS，链接标记和后退可复现，但它的 473 B SVG 仍未显示；源文件使用独立描边的圆和路径，不在当前仅限特定矩形描边的实现内。冻结后的另一份 W3C 图标在开发机未解码，样本含带中心点的 `rotate()` 和 `aria-label`，完整原因须逐项验证。GitHub 的原站图片及双栏、Win98 真实有声视频仍不以本轮结果代替验收。[直连状态](build/svg-preamble-public.log)
- **交付**：[粉绿 Win98 MMX](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-SvgPreamble.exe) `77E13C2B9C523E9D3DD818FCBEB7FFD1607600956135F96D51E5BD57C80F1926`；[自主调试版](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-SvgPreamble-AutoDebug.exe) `4B9C57433E202C3B584761D48AC718C2ED218DECD99FC4435E5C610543532322`，均验签有效。重测：`tests/check_image.ps1`、`tests/svg_reference.py`、`tests/svg_autodebug.py --guest` 和 `tests/guest_public_pages.py <AutoDebug.exe> iana-logo-origin`。

## 2026-12-06 · 四段通用 CSS 选择器与陌生站点复验

- **本机实现**：一个选择器最多四个复合段，可混用后代、`>`、`+`、`~`。规则共享步骤池；每页仍限 512 条规则、1,536 个步骤和 1,024 个前缀位，祖先／同父兄弟位集未加宽。只传播本页用到的前缀字；拒绝时回收整组，无可用声明的规则在索引前移除并压实步骤。修正四段下标签／类／ID 的层叠权重。不加域名规则，不建 DOM。
- **开发机回归**：文章测试覆盖四段混合关系、同父隔离、优先级、五段整组拒绝、前缀池耗尽回滚、最高前缀位及下页重置。选择器、行内链接盒、外链 CSS 和首屏／后台续排／ETA 窗口测试通过。GitHub 存档回放取到 19 份 CSS，`About` 在右栏，README 图片实测 12,850 个青色像素；这不代表 Win98 公网直连成功。
- **Win98 SE 回归**：`J0000196` 验证四段规则恢复 7 px 内边距，点击内边距能导航、拖选和单击空白不误跳、后退像素一致。`J0000197` 直连 SQLite 取到 HTML、CSS 和 SVG，菜单文字留白生效，八项仍分两行，`Search` 在第二行右侧；未验收搜索功能或整站视觉。冻结代码后新选的 IANA 页面 `J0000200` 直连取得 HTML 与 121,482 B CSS，侧栏三级链接为 16 px 行高，正文／表格、链接和 Back 坐标及像素通过；32,870 B 的页眉 SVG 未能解码，未算整站通过。[SQLite 截图](output/selector-pool/win98-vm-sqlite-pool-initial.png) · [IANA 截图](output/selector-pool/win98-vm-iana.png)
- **GitHub 直连仍未通过**：`J0000201` 部分样式成功，但一次 HTTP 状态不完整，后续样式用尽其共享等待预算，`About` 与 README 左缘均为 `x=1`。`J0000202` README 后退坐标和正文像素通过，但不代表图片通过。本轮两次访问原图域名均解析为 `0.0.0.0`、未发起 TCP，可见原图像素为零；头像仍成功解码。此结果定位本轮来宾链路，不视为该域名永远不可达。[公网诊断日志](build/selector-pool-public.log)
- **成本对照**：较普通 `FloatMenuBudget` 版，PE `.text` 增 832 B、`.bss` 增 1,024 B，`.rdata`／`.data` 不变；未增长 CSS 网络预算。同视口同源冷访 `J0000198/199` 均三次 GET，导航准备均 11 ms；脚本观测首屏 402/427 ms、整页 622/1747 ms、点击到验证目标 498/330 ms。单轮受轮询及来宾调度影响，不据此判断提速或回归；未测峰值工作集及 P3 性能。[专项日志](build/selector-vm-special.log)
- **交付与下一步**：[签名粉绿版](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-SelectorPool.exe) `CB36DCA9E7AF8E7AF9FEE1406C969356432C9980DC11F274140B04FC9C0477DE`；[签名自主调试版](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-SelectorPool-AutoDebug.exe) `A7D4277C7A708FC1D59A840343895BB765E2E677DDEED6172F29F2CD9B4C9BD1`。下一轮先复现 IANA 的 SVG 不支持项及 GitHub 关键 CSS／原图链路，再用新样本验收共有能力；不提高网络等待或缓存额度来掩盖失败。视频的来宾真实出声、同步和浏览器完整流程仍未验收。

## 2026-12-06 · 通用 CSS 浮动菜单：本机横排、同高换行与交互回归

- **实现与边界**：在 Win98 本机 CSS 层叠后，识别含 `list-style:none` 及双轴浮动包含 `overflow:hidden/auto/scroll` 的独立 `ul/ol`，最多八个可见直属单行项目。支持左浮动项与可选末尾右浮动项，异高但能一行放下仍可并排；同高项可按父盒宽逐行换行。活动项宽度使用现有字形 advances 与已发布的链接内边距；`ex` 横向内边距按无作者字体量测时的 `0.5em` 近似。全组决定几何后再发布。组被拒绝后停止为后续列表项分配专用盒；320 项的文章回归确认不会耗尽全页盒预算。复杂子项、逻辑浮动、错序右浮动、清除浮动、超限或实在并排不下的组保留源顺序纵排。原生 EDIT 回退不横排。无站点或类名特判；不是一般 CSS float、图文环绕、伪元素清除或脚本下拉支持。
- **技术细节**：浮动组共用现有的 24 个有界布局计划和八项容量；生成正常源码行，一次量字后只修改像素位置。浮动视觉行的成员是连续的源码行，复用原三槽索引存储 `首行 + 类型标志 + 数量`，不加宽两块索引表。绘制、鼠标及键盘择行和选区用同一位置；保留原文索引与历史布局缓存。没有新增 DOM、缓冲队列、网络和资源额度。
- **受控 Win98 SE**：最终签名构建 `J0000191-e7f65224cfcdf97397ea17ed35e61201` 中六项同高，菜单正文 Y=0，末项 X=525，后续正文 Y=17。空白不跳、实际拖选不跳、按钮左内边距可点、末项可点击，后退正文像素一致，正好四个 GET（页面、CSS、两个真实目标）。`J0000192-1dc2cfc58e517e582cd696bb2f89811b` 的 105 px 容器按原文纵排；`J0000193-f050a51326f16c0f5b05bcfd7961cf4e` 的 180 px 容器提交三行；`J0000194-78955f8df65aeadfd7baf779e979f97b` 的九项超限时保留纵排。开发机默认十组受控样本及文章、Flex、链接盒、闭合导航、长页首屏与续排回归均通过。[回归脚本](tests/float_menu_autodebug.py) · [来宾一行](output/float-menu-final/win98-vm-wide-initial.png) · [来宾换行](output/float-menu-final/win98-vm-wrap-initial.png)。
- **公网 Win98 SE**：SQLite SQL 首页 `J0000195-3cefcc74bf5d2e2b1251ab51746aca70` 直连原站 HTML、CSS 和 SVG，没有转换服务。八个可见项在 607 px 实际内容宽度下完成两行（自然总宽 651 px），首批链接处于 Y=229，Search 在下一行右侧 X=544。原站 `.menu ul li a` 的四段选择器超出当前三段边界，链接内边距没有应用，菜单字仍挨得太近；Search 的脚本开关也不在本轮范围，不能算原样通过。[SQLite 来宾实屏](output/float-menu-final/win98-vm-sqlite-initial.png)。另一组陌生样本 Tcl `/about/`（`J0000186-33a3934fbe9f13a507b9c56d742089ef`）取回作者 CSS，原生 EDIT 回退显示纵向导航与正文，未误报浮动支持；图片未通过。此前 Tcl 根入口 `J0000183-857957e9772f682da21f84306dc55657` 实际读到站点的 `URL Not Found` 页面，保留失败记录，不以 `/about/` 替代主页验收。[Tcl 来宾实屏](output/float-menu/win98-vm-tcl-initial.png)。
- **成本与对照**：普通粉绿 MMX 相对 `ImageFallback` 的 PE `.text` +5,088 B、`.rdata` +160 B、`.bss` +10,336 B（主要是 512 条每页作者规则的声明槽），`.data` 不变。实现初版（专用盒回收修正前）在来宾同视口、冷访同样张 `J0000184-b2a73e81399a6a6474e8eda438d132ee`／`J0000185-9920654d5bc0926ab6f79ca4e2b7edd9` 都恰好三次 GET；旧／新准备 14／11 ms、脚本首屏 412／440 ms、完成 1763／660 ms、发起点击步骤到目标可验证 330／394 ms，含调度和脚本观察延迟。只作功能对照，不宣称提速。峰值内存及 P3 未测。普通版 SHA-256 `1EE2F715E8C1F8F7B2FAB7BED387D39572CE7F12DC8BB48D6B2CEC5AEFCF2406`，AutoDebug `64BC59FAD03C3D63A784A6B6E699D11FE25B5D108A9B01AE86C36433D3D4F122`，均验签有效。
- **下一批**：实现有界的四段选择器，先用独立样张检查选择器优先级、直接子代／后代区分和父级隔离，再复验 SQLite 的实际链接留白、不同来源的导航和 GitHub 的关键 CSS、README 原图与 About。通用解析不加域名规则，不因新规则增加 512 条 CSS 容量。视频仍须补 Win98 真实出声、同步与浏览器级验收。

## 2026-12-06 · 图片成功时不重复显示 alt，图像链接与选区共享排版坐标

- **实现**：HTML 正文图片只保留一条源码行，加载失败、被 CSP 拦、未纳入预算或源缺失时显示可读替代文字。替代文字按现有 HTML 实体子集解码并折叠空白，最多 512 UTF-8 字节，不截断码点；真实图注仍独立保留。解码成功后，发布合并遍历从 EDIT 正文跳过替代文字，不增加第二次排版或创建额外表面；同时映射块边距、锚点、样式与原生字符偏移。成功图片复用外层链接，命中仅限实际绘制矩形；从图片拖到文字是选区，空白不跳转。原生 EDIT 回退与流式排版均支持。内存历史保留源文字与解码结果，按同一规则发布。此项不实现 CSS float、图片行内环绕或完整无障碍树，也不改变动态脚本页面的旧抽取路径。
- **受控 Win98 SE**：最终签名 AutoDebug `J0000166-ec7ccd68a799173f3432ea595741168e`（流式行）和 `J0000167-46523830a47d1e176efc5c6160df4e5a`（强制原生 EDIT 回退）通过真实控件鼠标消息：成功图的 `alt` 不在可选正文，坏图 `Broken & readable label` 可选、可点；图外空白不导航，从图拖选跨过描述不导航，点图片才到对应地址。返回后内容区像素与离开前一致，两种模式均恰好 5 个预期 GET。`J0000172` 通过 SVG 304、CSP、超限／错误 MIME 的替代文字和有效 SVG 像素；`J0000173` 通过页内目录和跨页后退回归。开发机文章单测、同一图文脚本、Flex 链接、行内链接盒、图片排程／尺寸／选区、表格同位、外链 CSS、AutoDebug 禁用和脚本语法均通过。相邻图片不再强制靠 alt 隔行，排序测试按整段连续色块高度验证复用次数。 来宾 `J0000174` 复验四请求预算、顺序及连续重复色带；隔离 TLS 测试构建 `J0000175` 复验单跳允许时不显示 alt、CSP/第二跳/不可解析目标时仍显示 alt，未向目标发送额外请求。
- **无站点规则的原站验收**：新样本 libpng 主页 `J0000168-465ea533b5a30289be54d5e14cc99552` 在 Win98 SE 直连 HTTPS，实际显示 800×600 原始彩球 PNG（311,321 B，按阅读尺寸缩小），已显示图的 alt 消失；未入预算的 SourceForge 图标说明仍在正文。SQLite SQL 首页 `J0000169-c98aaae776040524542bf35105364a2a` 复验 SVG 像素与原重复文字区域无字迹。两者都不是整站视觉通过：[libpng 实屏](output/image-fallback/win98-vm-libpng-1-original.png) · [SQLite 实屏](output/image-fallback/win98-vm-sqlite-1-sqlite.png) · [受控拖选实屏](output/image-fallback/win98-vm-flow-2-selected.png)。
- **成本与签名**：相对普通 `StaticSvg` `.text` +2816 B、`.bss` +768 B、`.rdata/.data` 不变，未加网络、缓存条目或缩略图。来宾同视口、冷路径、同样张 `J0000170`／`J0000171` 各 4 个预期 GET（包括点开的普通文字目标）。旧／新 `NAV prepared` 为 12／15 ms，脚本观测首屏 1623／509 ms、完成 1775／784 ms、从点击步骤到目标可验 220／224 ms；含脚本轮询及来宾调度，单次不判定性能变化。峰值工作集和 P3 实机仍未测。粉绿 Win98 MMX 普通、AutoDebug 签名均有效，哈希分别为 `5E1DC408E508CE1C4126D1D089094A02CADDD9DF1F884487865E888DC488C681`、`3802D0500F4348A7F7F3E4E2E481F0BD7E52EC797A0E2D2F84566DCA928F4829`。
- **下一批**：SQLite 原站样式把菜单直属 `li` 设成 `float:left`，搜索项 `float:right`；当前 CSS 没实现 `float`，仍显示为纵向列表。先用另一组陌生导航样本检查同类结构，推进有界的通用横向菜单布局，而不是给 SQLite 写规则。GitHub 图片和 About 仍需原站验收；Win98 视频真实出声、音画同步和 B 站仍待验。

## 2026-12-06 · Win98 本机静态 SVG，直连 SQLite 官网完成图像验收

- **实现**：`src/svg_image.c` 原生 C 解码，仅按 `image/svg+xml` 进入图片路径，无域名规则、无运行时转换服务。支持外链 `<img>` 和单独导航，复用原有 MIME、CSP、同源缓存验证、原有限额及缩略图框。支持矩形／圆／椭圆／多边形、绝对或相对线段与贝塞尔、非零／奇偶填充、`matrix/translate/scale`、一层局部 `clipPath`、显式用户空间线性渐变。仅支持不透明同色圆角矩形描边等此处列出的子集；行内 SVG、圆弧命令、通用描边、CSS 样式表、文本、动画、`<use>`、外部引用和脚本未实现。不认识的显示能力或超限输入不发布半张图，文章仍可读。资源声明为 SVG 前不按扩展名猜；`img-src 'none'` 不请求。
- **性能设计**：分配仍是原有的串行 JPEG/PNG 行缓冲和缩略图；SVG 视图约 46.7 KiB，用 union 复用这段暂存区，编译时断言不增长。不创建额外像素表面。先映射到最终缩略图坐标再细分曲线；扫描线在 1/16 像素坐标做每像素 4×4 覆盖采样，求裁剪区间交集后一次写 BGRA。渐变每个覆盖行只做一次起点计算，像素循环用定点累加、颜色查表和 SWAR 混合；滚动只搬像素。64 KiB 输入、128 节点、12 层、4096 边、每扫描线 256 个交点、16 个渐变停点和显式工作预算，缩略图仍封顶 608×240。普通版相较 `FragmentTargets`：`.text` +28,992 B、`.rdata` +1,328 B、`.data/.bss` 不变，文件 +33,336 B。i686 `-fstack-usage` 的 SVG 函数帧 `render=1484 B`（有界嵌套），`cubic=284 B`（有界递归）；不是进程峰值。开发机同一 SVG 500 次解码约 0.586 ms/张（已排除网络和文件 I/O），不外推到 P3。
- **开发机与受控来宾**：`tests/check_image.ps1` 通过 SWAR、PNG/JPEG、SVG 交替、取消、边限、奇偶、部分透明、渐变、裁剪和主动内容拒绝。现代 Windows 与最终 Win98 `J0000155-3f622ab54601870a3fce764e6bb71a4c` 的 `tests/svg_autodebug.py` 通过无扩展名图像、304 验证、直接 gzip SVG、CSP、错误 MIME、大于 64 KiB 和失败后打开正常页面；白底至羽毛区域的截图与本机解码逐像素一致，未出现额外内部请求。原 CSS/PNG 的 304、变更与损坏恢复测试也通过。最终 Win98 长页 `J0000159-cbea25b5b48f556304094a265b39a318` 复验首屏、续排、ETA、滚动位置和取消。冷访问 A/B `J0000157`、`J0000158` 各两次 GET（正文及图片）；旧／新首屏观察 461／443 ms、完成 1671／1708 ms，单次包含来宾调度与轮询，不能宣称提速；交互延迟微基准、峰值内存和 P3 实机均未测。
- **无适配原站**：最终签名 AutoDebug 来宾 `J0000156-265f220425ab2ac3ab3115d4c2aa2f5e` 直连 SQLite 的 SQL 语言首页及 SVG 原图，网页原 CSS 成功下载，正文中的 `sqlite370_banner.svg`（12,707 B）显示在作者的 200×101 尺寸，独立图像为 392×177，分别与同尺寸本机解码逐像素一致。开发机 Edge 对照 `tests/svg_reference.py`：两尺寸的平均通道误差分别 1.0543/255 和 0.5806/255（4×4 采样的边缘差异，不是逐像素等同 Edge）。[原站正文实屏](output/win98-vm-sqlite-article.png) · [独立原图来宾实屏](output/win98-vm-sqlite-direct.png) · [日志](build/auto-debug-vm-acceptance/win98-vm/J0000156-265f220425ab2ac3ab3115d4c2aa2f5e/result/DEBUG.LOG)
- **构建与下一批**：粉绿 Win98/MMX `StaticSvg` 普通版与 AutoDebug 均验签有效，SHA-256 分别为 `0FAAB6D9281BD208F40E9AC6B97C69D705B7500E304C7A530A726B0C860B4BBB` 和 `495BE61BCD18E5CEE4A744D6A36C1897961FF8C804396EA688AACEC51E2C4C06`。本次不算完整 SVG 或 SQLite 全页布局通过：截图中标志成功后仍重复显示 `alt`，导航未横排，正文图表中的行内 SVG 不在本轮支持范围。下一批先用未为其编写适配的新图文页复验成功图像／失败替代文字、可选区和链接，补通用布局；GitHub 图片与 About 仍须原站复测。视频真实出声、音画同步和 B 站仍待验。

## 2026-12-06 · 旧式命名锚点与双向目录跳转

- **实现**：原先只保留标题 `id` 与少量前向块 `id`。本轮把页内 `href="#…"` 的需求合并进既有作者 CSS 预扫描；没有作者表的本地页面，仅遇到可能的 `#` 时用不记 CSS 键的快筛。最多 32 个片段键、48 个补充锚点，复用已有文章标记、UTF-8/本机字符坐标和命中区，不建 DOM、不做额外网络请求。可见 `id` 优先于同名 `<a name>`，先按原字节查找，再尝试一次 `%xx` 解码。隐藏元素、惰性模板、大小写不匹配和非 `a` 的 `name` 不当作可跳目标；空锚点贴到后续正文行，也不越过紧邻的图片占位。边界仍是**当前文档**的片段；没有新增地址栏 `URL#fragment`、跨页片段导航或页内跳转独立历史。
- **受控验收**：现代 Windows 和 Win98 SE `J0000146-8802125b2c89c192d15711d6f899a85c`、`J0000148-08b4ff08b6794dff1e7e1b105eba0c28` 通过真实鼠标点击：向前跳到空命名锚点后的标题、向后跳回早处、`id`/`name` 优先级、转义与原字面优先、隐藏/大小写不符不跳。跨页后退内容区与离开前像素一致。样张全程只有初始页和实际离开目标各一次 GET。[来宾截图](output/win98-legacy-anchor-local.png) · [回归脚本](tests/fragment_targets_autodebug.py)
- **陌生网页**：Win98 SE `J0000147-d6fb0433032b25615445619988aeb07b` 直连 W3C HTML 4.01 的《Links in HTML documents》，没有域名规则或内容回放。单击目录中的 `Nested links are illegal`，从视觉行 15 跳到行 449，`12.2.2 Nested links are illegal` 对齐内容区顶部。该任务验证原站正文和锚点，不是全站样式验收。[原站截图](output/win98-w3c-legacy-named-anchor.png) · [来宾日志](build/auto-debug-vm-acceptance/win98-vm/J0000147-d6fb0433032b25615445619988aeb07b/result/DEBUG.LOG)
- **性能和构建**：相同冷导航样张、视口和缓存条件，旧版 `J0000149`、新版 `J0000150` 各只 GET 一次。两次“收完到解析完成”均落在同一个来宾系统计时刻度；首屏观测 417/474 ms，整页 1,957/859 ms（旧/新，含来宾调度和脚本轮询，单轮不能判定快慢）。普通粉绿 MMX `FragmentTargets` 签名有效，SHA-256 `A0B6F609F07E67A84BD699D28F1B7117C0B5FD59793CB84DABA9460A2EFEAC5F`；AutoDebug SHA-256 `5A9FA4FB2B61007A2A561100CBFE422EA391A599790F4AE83FB42D865E5F44B7`。普通版 `.text` +1,952 B、`.rdata/.data/.bss` 不变，解析函数保留栈帧 +240 B（反汇编）；未测进程峰值、交互微基准或 P3。文章单测、导航面板、外链 CSS、Flex 的链接/选区回归均通过。
- **下一批**：SQLite 原站 SVG 已采为实际格式样本：12,707 B，含路径、裁剪和线性渐变。用此样本区分初步几何支持和真实标志验收；仍未实现 SVG 图像。继续扩展陌生页面、图像和交互，视频实际出声与 B 站待验。

## 2026-12-06 · 大页一次续收，Win98 虚拟机直连 SQLite 原站成功

- **实现**：仅对定长、未压缩、有单个强 ETag 的 HTML/纯文本/Markdown，首段稳定取得至少 256 KiB 后遇到 EOF/读超时，才在同一导航、同一最终 URL 补一次 `Range` + `If-Range`。55 秒追加预算覆盖重连、请求与读取，连接和读取空闲各受 8 秒短预算约束（写入使用剩余总预算，系统同步 DNS 仍受自身约束）。不跟随补请求重定向；拒绝 200、错误偏移/总量、不同 ETag、重复长度、不同内容类型/字符集、压缩、多段和未读完；请求前后有 CSP、Cookie、刷新、私有缓存或其他 `Vary` 时不拼接。继续使用既有 2 MiB 正文共享区和 4 KiB 读窗，保持下载字节计数连续，正文完整后才进本机排版。常规小页、gzip 和页面包不加请求；不写磁盘半页，不改变首次正常请求的 60 秒限额。
- **直连 Win98 SE**：试验版 `J0000125-110de9c080596330bafe340345151b4e`、最终签名自动版 `J0000126-48614137685e67f2ebfc8990123c1d65` 均在未改域名规则、无转换服务的前提下成功取得 SQLite SELECT 主文档。最终版保留已收 **1,130,496 B**，只补 **904,620 B**，约 **114.945 秒**收完整个 2,035,116 B，再取到原站 CSS 并显示 SELECT 目录。首次绘制约 **118.7 秒**，上一次约 **110.7 秒**。这是之前超时的页面变为可读，**不是速度提升或稳定时延承诺**。仍不验收完整视觉、SVG 标志和全部目录锚点。[原站来宾实屏](output/win98-sqlite-select-resumed.png) · [最终来宾日志](build/auto-debug-vm-acceptance/win98-vm/J0000126-48614137685e67f2ebfc8990123c1d65/result/DEBUG.LOG)
- **受控对拍**：现代 Windows 和 Win98 SE 同一 2 MiB 样张，短体断在标签内部，补齐后接缝正文、尾部文案、作者 CSS 与全量响应像素一致；最后还能打开下一页。来宾 `J0000127`／`J0000128` 首次收完整体与续收分别约 202／212 ms（单次局域网观测，非性能结论）。来宾 `J0000127`–`J0000143` 与桌面测试共覆盖 17 个场景，拒绝弱、无、重复 ETag，拒绝初发 206、正文策略、错偏移/总量、版本或类型变化、200、302、压缩、重复长度和截断后缀，且不解析半页、不请求样式。另用同一 SQLite 字节按 24 KiB/s 回放：`J0000145-932ab3f8ff57b83f3720c013d8d16b5a` 在首次 60 秒截止后从 1,474,560 B 接续，82.679 秒收完，内容区与 `J0000144` 无节流回放像素一致；同速无验证器的上轮 `J0000123` 不续收，仍安全报超时。[受控来宾截图](output/win98-document-resume-replay.png) · [回归脚本](tests/document_resume_autodebug.py)
- **构建与成本**：普通粉绿 MMX `DocumentResumeVerified` 已签名，SHA-256 `972C7327F2402147B0697990941799DB2CC360983B6A75091996C0E76EE035FB`；签名 AutoDebug SHA-256 `B42D3F5EA0D0699ED11CB19DB6633AA1181B0D43DFDC25C9F73A4A459E977146`。相对 `RxDeadline`，普通版 `.text` +3,360 B、`.rdata` +576 B、`.data/.bss` 不变，`fetch` 的栈帧保留 +168 B（反汇编）；没有新增正文缓冲。额外短连接的内存、进程峰值及 P3 性能未知。开发机 HTTP/TLS、导航取消、后退、gzip 边界、外链 CSS 和资源缓存回归通过。
- **下一批**：补 `<a name>` 旧版目录锚点与有界 SVG，再选择未定制样本继续检查页面和链接。视频真实出声和 B 站验证仍是并行目标；不把这次网络通过当作全项目验收。

## 2026-12-06 · 实测大页下载截止，区分超时与响应截断

- **对照结果**：Win98 SE 的 AutoDebug 在正文连接建立后读取 `SO_RCVBUF`，本轮受控 HTTP 及 SQLite 原站 HTTPS 都是 **8,192 B**。这是 socket 接收缓冲配置，不是线上通告窗口；针对 VMnet8 来宾 HTTPS 的宿主 PktMon 按头部捕获返回 **0 个包**，不能据此判断丢包、窗口或 RTT，捕获和临时过滤器均已退出。桌面版同一探针的本机 HTTP 为 65,536 B，仅作环境对照。
- **公网交叉验证**：来宾原站基线 `J0000119-285203196517b5b0bdf9cd461d2bf036` 在约 60 秒只收 **1,294,336 / 2,035,116 B**。宿主另以 curl 直连、HTTP/1.1 + TLS 1.2 请求同一路径（无开发机转换，未使用代理），60.013 秒只收 **1,277,952 / 2,035,116 B**；这段字节与回放文件前缀一致，响应未压缩，未见 `Accept-Ranges` 响应头。慢速能在现代 Windows 独立复现，因此不把 Win98 缓冲、解压或布局当作唯一原因；仍未定位公网限速、链路或 TCP 根因，不能把单个包或单次耗时当性能定论。来宾最终版 `J0000124-01ae436d6a7f0b712ab3fad90da89913` 仍在公网期限失败，实报 **1,114,112 / 2,035,116 B**。另一个宿主小探针固定上次响应的强 ETag，传 `Range: bytes=1800000-1804095` / `If-Range`，实际返回 `206`、相同 ETag 和该范围的 4,096 B，与回放切片逐字节匹配；这为受限续收提供候选，不是来宾续收或提速通过。
- **改动**：已声明总长度的页面下载超时，现在显示 `Download timed out (已收/总计 bytes)`；分块或未知总长度超时不冒充定长，真正的响应截断保持原提示，样式停滞仍沿用原处理。压缩时计线上的传输字节，不提交半页，也不修改 60 秒截止、接收窗口、资源或内存上限。只在 AutoDebug 文档导航开启时查询一次 socket 参数，不记 URL 或正文。
- **Win98 受控验证**：`J0000120`／`J0000121` 的 identity 与 gzip 内容区一致；同一 2,035,116 B 原文字节按 **48 KiB/s** 发送时 `J0000122-2d5704b954f1ab5c7a5b1d03981af2aa` 在 **41.361 秒**收完，随后 **11 ms** 完成正文解析，画面与无节流回放像素一致。按 **24 KiB/s** 发送时 `J0000123-af96d112e9344912596b6db2e6a4a176` 显示 **1,474,560 / 2,035,116 B** 超时，不解析、不取样式。应用层定速不是 RTT、丢包或 TCP 窗口模拟。[来宾错误实屏](output/win98-paced-download-timeout.png) · [回归脚本](tests/large_page_trace_guest.py)
- **构建和回归**：普通粉绿 MMX `RxDeadline` 签名有效，SHA-256 `9A7BC0624FB845A003FD5E2E17EE0D3FDEF174EACF86356BECF4FBE359878867`；AutoDebug SHA-256 `100D927545B29DD0C47399AD88B360B32A9F5D07CFDEAC5A37047CD951D8B604`。相比普通 `GzipDocument` 段大小 `.text` −32 B、`.rdata` +32 B、`.data/.bss` 不变；不以此推断实际进程峰值。开发机 `web_navigation.py`（含短体/HTTPS/后退）和 `document_gzip_autodebug.py` 通过。P3 仍未测。
- **下一批**：不根据 8 KiB 读数改全局 socket 默认值。下一轮先在来宾验证 206；再评估只对有强校验器、定长、未压缩页面的一次有界续收。必须核验完整 Content-Range、同一表示与截止预算，不在 200、对象变化或未读完时拼接发布。续收争取减少已传字节浪费，不当成吞吐优化；并继续旧目录锚点、SVG 与陌生页面。SQLite 原站整页未验收，视频实际出声与 B 站状态不变。

## 2026-12-06 · 大页拆阶段定位，主文档 gzip 降低传输量

- **SQLite 限制定位**：Win98 SE 原始 HTML 不改字节回放，`J0000101-bceaae9e17b77a8db241fbfe59653b21` 收到 2,035,116 B 用 212 ms，从收完到文章解析完成再用 10 ms，显示正文。原站诊断 `J0000102-4c6fab4f6df5239fffc3223e20c6d746` 则在约 60 秒读截止只收到 1,228,800 B，未开始解析；新构建协商 gzip 后 `J0000105-e262b1d96682a13d258ebc9b14db882f` 原站仍给 2,035,116 B 未压缩响应，约 60 秒时收了 1,474,560 B，仍未通过。两次可用出错日志定位为传输慢，而不是 HTML 过大拒绝、TLS 握手失败或排版卡死；未测出慢速的 TCP/网络根因。
- **实现与受控对照**：HTML／纯文本／Markdown 协商 gzip，复用 4 KiB 网络窗和既有 2 MiB 共享区，只提交已通过 HTTP 边界和 gzip CRC 检查的数据。正文解压后仍沿用 28,000 阅读文本限制，没调大单页、图片预算或超时。未压缩回放 `J0000103-05ecd735027757a2ac40a9b693f2e1f8` 与压缩回放 `J0000104-87ddef704a6dee3bab9030a32824f3fa` 内容区像素完全一致。压缩体 **326,025 B 对 2,035,116 B（少约 84%）**；相同来宾网络样张单次从发起到收完约 53 ms 对 207 ms，不当作公网首屏或 P3 实测。[gzip 回放截图](output/win98-sqlite-select-gzip-replay.png) · [诊断脚本](tests/large_page_trace_guest.py)
- **验证**：开发机和来宾 `J0000106`–`J0000112` 通过精确 2 MiB、分块拆开 gzip 头尾、超限 1 B、坏 CRC、截断、尾随字节、超声明长度、拒绝压缩 `.tbp`、后续 CSS／PNG 实际像素及小文档再次导航；PNG 与 `.tbp` 的 `Accept-Encoding` 仍为 `identity`。正常资源缓存、外链样式回归通过；来宾外链 gzip 专项 `J0000113-cd58f61537acc3a7f015208057a9c87a` 和长页首屏／续排／ETA／导航取消 `J0000114-feecbd00dbbffa1f9c264d38edfa6c1c` 均通过。桌面 `page_packages.py` 的跨进程资产 GET 数断言在上一版 `CssReuse` 和本轮均失败，不能记为通过；以前和本轮都通过该测试的页包首屏／页尾／后退之前的像素断言。[合成样张截图](output/win98-gzip-document-cap.png) · [回归](tests/document_gzip_autodebug.py)
- **签名与未测项**：普通粉绿 `GzipDocument.exe` SHA-256 `3715D1658DC915D5AE15366906D31B8BE46EB0C390A2AF324F673908CE0945D0`；AutoDebug SHA-256 `C41D8082F0C5A62CF8C6712647C97FB636693973B0810A6D197103F0ADD6BF57`。普通版 `.text` +1,536 B、`.rdata` +192 B，`.data`／`.bss` 不变。zlib 解压状态、峰值进程内存、P3 时间未测。阶段事件只在 AutoDebug 开启时记录，不打印正文或请求参数。
- **下一批**：原站不压缩时，优先测接收窗口和带宽/时延对大响应的影响，再评估稳定续收或可读降级，不能把回放当作原站修复。目录锚点、SVG、GitHub 原站右栏和 README 图、来宾实声与 B 站样本仍需验证。

## 2026-12-06 · 同源样式复用连接，切掉重复 TLS 握手

- **实现**：`win32/web.c` 扩展原有每次导航一个 CSS 连接槽，键为协议、主机、端口。只对边界明确、读完且无残留输入的 HTTP/1.1 `200`，或验证通过的 `304` 复用；发现关闭、截断、不确定边界、缓存验证失败或批次结束即回收。匿名跨源仍逐响应验证 CORS；主文档、图片、下一次导航不借用这个槽。没有增加连接数上限、超时或资源缓冲。与上一轮相同配置相比，`.text` +336 B，`.data`／`.rdata`／`.bss` 不变；新增 TLS 连接成本和峰值内存不以段大小推断。
- **同样张对照**：三份同源样式保持 3 次 GET，Win98 SE HTTP 旧版 `J0000096-3fc3a5c311e7b07ac24deac62f5b554e` 冷／暖各用 3 条 CSS 连接，新版 `J0000097-71db6800c77b271bc3edc5606c562cb1` 都只用 1 条。来宾 TLS 1.2 隔离 CA 任务 `J0000092-4034d55c16a024548eee0b90d7ea6d81` 同样各只用 1 条；错误缓存验证关闭连接后重新 GET，4 次 GET 共用 2 条；显式关闭和截断场景走 3 条连接，不应用不完整内容，后续表仍生效。局域网单次计时受 VM 调度和服务端写入影响，不当成端到端提速或 P3 结论。[受控脚本](tests/same_origin_css_autodebug.py) · [来宾 TLS 日志](build/auto-debug-vm-acceptance/win98-vm/J0000092-4034d55c16a024548eee0b90d7ea6d81/result/DEBUG.LOG)
- **回归与签名**：现代 Windows 跨源策略、资源缓存和正文样式回归通过；Win98 SE gzip 校验及上限 `J0000095-9e2b934b8d1a640ecde0251c04b37632` 通过。普通签名 `CssReuse.exe` 4,890,440 B，SHA-256 `AE33A68331722ADE2204A32FAF06A5ED26B598CA10BF9833BC68C4ECA02A80AC`；签名 `CssReuse-AutoDebug` SHA-256 `FEA98AD38E13C03C383534073AF4C5B6F72BC62327C8E78747AC07B9F327F205`；TLS 样张使用不安装系统根的独立签名 `WssFixture`，SHA-256 `6408AF7218EE5DE33FD74CBDBEEEE29D0F03C39DA4F1A245657EA56E0D9E7499`。
- **同版本 Win98 续排与 WSS**：`J0000099-1dc85d962fcc7d2ecde2d59bc1c735d3` 首屏 28 行，后台排完 706 行，滚动锚点不跳，进度 4→16 px，ETA 更新，跳转与取消通过。`J0000100-09a3ba7a1bb176a168b3fe91330adcb8` 以独立测试 CA 验证原生同源 WSS 的 17 条有序消息、分片及 Ping/Pong、断线和离页清理；仍只证明已支持的脚本／WSS 子集。
- **公网对照**：Lua 5.4 手册目录 `J0000093-c4db8bce4274ab90ba87163ed290cdd9` 取得两份 CSS，原站 PNG 有 5,544 个深蓝像素，后退画面与坐标一致；公网日志未计连接数，不能据此说偶发 TLS 超时已消失。新陌生样本 SQLite 语言目录 `J0000094`／`J0000098-b5d837bb828fbca72a1fbc0b223397bd` 取得 CSS 并排出目录，SVG 标志没有渲染，跳往 SELECT 子页两次未在 45 秒内出现首屏，整项未通过。开发机当次收到 2,035,116 字节的子页，只说明所抓样本体积，未确定来宾卡在收取、解析还是首屏阶段。[Lua](output/win98-lua-manual-css-reuse.png) · [SQLite 目录](output/win98-sqlite-language-index.png)
- **下一批**：隔离 SQLite 大页的下载和首屏耗时；继续补旧式目录锚点，以及 `<img>` SVG 的有界格式支持／替代文本，须用真实像素和回归验证。GitHub 原站右栏和 README 原图、Win98 实际出声与 B 站样本仍未验收，P3 实机后置。

## 2026-12-06 · 正文 `<style>` 进入本机首屏排版，新增 Lua 公网样本

- **修复**：通用 HTML 在原有元素存在性／变量引用扫描里记录正文 `<style>` 的原文跨度，按它与前后 `link` 的真实顺序编译。不建 DOM、不为在线无样式页增加整页扫描；没有外链加载器且无页首表时仅做候选标签快筛。保留 `type`／`media` 过滤、模板与 raw-text 边界、晚到 `base`／策略类 meta 保守回退；未增加任何域名规则或 CSS 缓冲、请求上限。
- **受控对照**：上一签名构建同一样张把 `Archive details` 排在左栏后面，还请求了本应被隐藏的图片；本轮开发机和 Win98 SE 来宾 `J0000088-b0e2020d6c7476f2f2191434f47a7721` 通过。来宾首次绘制时左右标题分别在 `(1,0)`、`(428,0)`；PNG 的 5,760 个像素到位，隐藏图片和模板里的 CSS 均未发请求，离开后再返回内容区像素一致。文章单测、桌面外链 CSS 和资源缓存均通过。签名 `BodyStyles-AutoDebug` SHA-256 `632778845C183818724768F8530D356C7D7963644FE85A7D767E6A22A84FE15C`，较同配置 `PictureResolution-AutoDebug` `.text` +704 B，`.data`／`.rdata`／`.bss` 不变。样张时序用于功能检查，不是耗时或进程峰值基准；P3 仍未测。[来宾截图](output/win98-body-styles-grid.png) · [日志](build/auto-debug-vm-acceptance/win98-vm/J0000088-b0e2020d6c7476f2f2191434f47a7721/result/DEBUG.LOG) · [回归](tests/body_style_autodebug.py)
- **陌生公网**：未经站点适配直连 Lua 5.4 手册目录。任务 `J0000086-d958b94a985133fbd4d927b35de61083`（同实现早一构建）验证两份 CSS、原站 PNG、后退坐标及内容像素；原图像素计数 5,544。最终构建 `J0000089-470161ca59d123c032bd62139523e570` 仍画出同样原图并通过后退对照，但第二份 CSS 在新 TLS 握手超时，因此那次未通过完整资源断言。随后同签名最终构建 `J0000091-397a3235ab786b5eb9b3ae1a03a0e7cc` 两份 CSS、原图与后退均通过，不能据此认为此前的握手问题消失。另一个陌生样本 LazyGit（`J0000082`／`J0000083`）分别停在主文档 TLS/TCP，未进入排版，不能算双栏或原图通过。[Lua 截图](output/win98-lua-manual-origin.png) · [公网回归](tests/guest_public_pages.py)
- **最终构建长页复验**：来宾 `J0000090-59537d440ae82ebc180a983bb9eb531b` 从首屏 28 行后台完成 706 行，同一已滚动正文坐标未跳；进度 4→17 px，ETA 更新，锚点、后退和导航取消通过。普通粉绿 `BodyStyles.exe` 已签名并通过开发机外链样式与资源缓存回归，SHA-256 `C1961CF4622091363FA2C87C1B259A46C0746B5BC2E2251A1F3DEEA02E124618`；来宾脚本用的是同代码的 AutoDebug 构建。
- **下一批**：从 Lua 第二份 CSS 的 TLS 超时入手，验证同源样式能否复用已有导航连接槽，减掉不必要的新握手，同时保持缓存验证、来源政策和导航等待预算。补测旧式 `<a name>` 目录锚点，再换新样本。未宣称 GitHub 原站双栏已修好，也不改变视频实声和 B 站样本的待验状态。

## 2026-12-06 · 正文配图优先保留不同来源，确认 GitHub README 原图的 DNS 阻塞

- **实现**：超过四个图像候选时，`win32/web_view.c` 沿用尺寸/路径优先档，同一 `src` 有一处成功呈现后，其他尺寸/重复位置让位于未选中的来源；有余位时仍补重复，同拟合尺寸共享解码面。不是 URL 重定向别名合并，也不改变普通四图以内页面的选取顺序。正文按原位置发表；维持四次候选取回、四处可见、2 MiB 压缩图上限，不添加内存池。旧签名版面对四个同源图位只请求同一张图，其余三张不请求；新版对同一受控页面请求四张不同图、实际显示四种像素，另一个低多样性页面在余位画了同图三次、只 GET 一次。开发机 `image_priority_window.py`、图文/来源策略、资源缓存、gzip CSS、跨源 TLS 和 WS 回归通过。最终 `PictureResolution-AutoDebug` 签名有效，4,908,000 B，SHA-256 `AD6984D376119E8C9812540EC08C82C234FA05F60293DE8A9E431E7C3B156CC5`；与上一轮同配置 `.text` +112 B、`.rdata` +64 B，`.data`／`.bss` 不变。新四页本地就绪时间约 0.13–0.17 s（功能检查采样，不是解析基准）；进程峰值和 P3 耗时仍未知。
- **Win98 配图验收**：最终签名构建在 `J0000080-79e9c9dbe8ad7a16ef571d07ce229e48` 检查请求顺序、不同图优先、补余位、普通重复图和后退内容像素，任务退出 0。[来宾截图](output/win98-distinct-article-pictures.png) · [回归](tests/image_priority_window.py) · [日志](build/auto-debug-vm-acceptance/win98-vm/J0000080-79e9c9dbe8ad7a16ef571d07ce229e48/result/DEBUG.LOG)
- **同构建 Win98 长页复验**：`J0000081-baa720dc631a22e2c568c6b30f586ae2` 的 EXE 哈希与本轮发布件一致，`exit=0`，回传 4 张截图。标题出现时只发布 32 行，后台完成 706 行；向下滚动后同一行保持 `(1,145)`，顶部行号不变。远端锚点、后退、后台续排期间切页均通过。截图实测进度条填色从 4 增至 17 px，ETA 更新，完成及切页后两者清空；这不证明 ETA 准确或 PIII 耗时。[回归](tests/first_screen_autodebug.py) · [来宾日志](build/auto-debug-vm-acceptance/win98-vm/J0000081-baa720dc631a22e2c568c6b30f586ae2/result/DEBUG.LOG)
- **DNS 和受控 HTTPS 对照**：`tls-code/src/net.c` 跳过系统解析结果中的 `0.0.0.0`，保留同一响应内其他 IPv4；没有可用地址时直接报 DNS，不创建 TCP 连接，不更改系统 DNS、证书或来源政策。来宾 `J0000078-674bf8c65bbbb040319725ee95713c0a` 用同代码的隔离测试 CA 构建（签名 SHA-256 `01184E77068CE7D2B2C67D25DD9508D4F35EEAF78775BCF691F65BA56910F6FE`）画出受允许的跨源 HTTPS 302 目标 PNG，后退不重新请求且内容逐像素相同；目标被 CSP 排除时不发目标请求；第二次跳转不跟、目标不收凭据、Origin 或验证器。独立 `0.0.0.0` 流程如预期标为 DNS 问题，仍显示图片替代文案。[回归](tests/image_redirect_autodebug.py) · [来宾截图](output/win98-https-image-redirect.png)
- **GitHub 原站**：本次 `J0000075`／`J0000076` 已进入 CSS 和图像阶段，不同于上一轮主文档超时。`J0000075` 中 `README.md` 与 `About` 同为 X=1，About 不在右栏；部分 CDN 样式未取全，不能断言完整 CSS 下也会如此。`J0000079-2b8f2823e2176a387b79a842c37d4fed` 再次确认取到主文档与头像，但是 README 图片转向 `raw.githubusercontent.com` 后，来宾 DNS 给 `0.0.0.0`，显示内容中原图特有青色像素为 0。开发机系统解析也返回该值；未绕开解析。正文和后退通过，**原站图片和右侧栏仍未通过**，不能说成解码器损坏，也不把前一轮回放当作原站。[原站日志](build/auto-debug-vm-acceptance/win98-vm/J0000079-2b8f2823e2176a387b79a842c37d4fed/result/DEBUG.LOG)
- **下一批**：继续筛选能同时取全关键 CSS 和图像的陌生公网仓库，使用坐标和实际像素对照。针对 GitHub 大样式与偶发断流继续减轻关键 CSS 在现有导航预算中的竞争；Win98 真正声画同步、B 站授权样本与 P3 实机未验收。

## 2026-12-06 · 外链 gzip CSS 流式解压，Win98 来宾分开检查网络与 README 排版

- **实现与静态内存**：`win32/web.c` 利用现有 4 KiB HTTP 读取窗直接把 gzip 解压到本次导航已有的 CSS 区，去掉独立压缩暂存，不借用可能还存有长 HTML 的图片区。每表压缩体、解压体仍各最多 768 KiB，整次导航解压仍最多 2 MiB，TCP/TLS 与读取预算不变。超限立即丢弃本表；HTTP 边界、gzip 末尾及 CRC 都有效才可缓存、层叠或复用连接，失败也释放 zlib 状态。分开诊断压缩/解压超限、gzip 无效/截断/尾随字节和 HTTP 截断。与同配置 `TaskListRegression` 对照，`.bss` 减 **786,464 B**、`.text` 加 640 B、`.rdata` 加 96 B、`.data` 不变，zlib 临时分配与进程峰值另计。签名粉绿 `StreamingCss-AutoDebug` 为 4,907,488 B，SHA-256 `27A8E6BA7C9622FF52E35B33CDBAD22AE72BC83CD1152B54C07B3276295F0B95`。
- **同一样张，开发机和 Win98 SE**：[gzip 自动化](tests/css_gzip_autodebug.py) 检查固定长度大于多个网络窗、HTTP 分块拆开 gzip 头/尾、**786,432 B 恰好成功、再多 1 B 拒绝**、压缩体独立上限、坏 CRC、截断的 gzip 和 HTTP、额外成员，最后一份正常样式仍应用。均通过，Win98 `J0000066-0fe7b2a9f4f570966088103236564a3a` `exit=0`，仅各一次 GET，无失败表内的半成品规则。桌面另通过跨源 gzip/CORS 和 TLS 连接复用、gzip 解压数据的磁盘 304 再验证、外链停滞及多表层叠、图片流、HTTP/HTTPS WebSocket、19 份 gzip 的已保存仓库回放。[来宾日志](build/auto-debug-vm-acceptance/win98-vm/J0000066-0fe7b2a9f4f570966088103236564a3a/result/DEBUG.LOG)
- **Bitlxc 仓库来宾回放**：对保存的 HTML/原图和 19 份样式只改资源 URL，走同源 HTTP。新版 `J0000071-dbfb282a82e48e020183aa6f29024592` 中左栏 `README.md` 在 `(1,360)`，`About` 在右侧 `(640,111)`；`J0000070-e7774191a9c6ae15fa0b7e12d3abd1ee` 中 README 实图解码 65,218 B，检测到 **12,850 个**原图特有的青色像素。两项独立任务各通过后退坐标和内容像素一致性检查，单次导航头像与原图各请求一次。回放的一个主题表超解压上限；其余处理证据不代表全部站点样式正确。[双栏](output/win98-bitlxc-columns-saved-replay.png) · [README 实图](output/win98-bitlxc-readme-saved-replay.png) · [测试入口](tests/guest_public_pages.py)
- **原站对照仍未通过**：Expat Issue `J0000067` 在主文档 TLS 握手到期；Bitlxc `J0000068`、`J0000072`、`J0000073` 在主文档 TCP 连接到期，未走到 CSS/图片阶段。未改 DNS、未放宽证书或来源策略，不能把失败归因于 PNG 解码，也不以回放替代来宾原站。下一批继续用可达原站测试图片重定向与侧栏，结合实际规则需求研究大样式处理，不直接放大缓冲；Win98 真实音频和 P3 性能仍未测试。

## 2026-12-06 · HTML 实体通过 Win98 复验，扩到原站 Issue / PR，保留任务状态

- **此前实体修复现已验收**：粉绿 MMX `EntityRegression-AutoDebug` 签名有效，SHA-256 `DFFDAA2D582945ACDD9D5B1E5743905B8F455857C901EEA1611F0A788C722EB7`。Win98 `J0000055-5a574e20da6db0d01aae752de06cf1aa` 在已发布正文确认 `don’t want to rebuild`，并排除 `&rsquo;` / `&lsquo;` 原样泄漏；访问下一节再后退，坐标和内容区像素保持一致。curl `J0000056-d720f49ee9f93121ee1c533a702e69d5` 亦通过正文和后退，本次 20,342 B `curl.css` 加载成功，SVG 标识仍不支持。与前一轮相同配置的 WSS 浏览器比，实体 `.text` +896 B、`.rdata` +22,960 B，`.data`／`.bss` 不变。公网时间不可作 A/B 解析基准。[GNU 截图](output/win98-gnu-entities-2026-12-06.png) · [来宾日志](build/auto-debug-vm-acceptance/win98-vm/J0000055-5a574e20da6db0d01aae752de06cf1aa/result/DEBUG.LOG)
- **新实现**：`win32/article.c` 在正常正文解析时将可见且显式 `disabled` 的 HTML 复选框降级为 `[x]` / `[ ]`。HTML 布尔属性按存在性判断，包括 `checked=false`；不创建控件、命中区域或表单动作。现有 ASCII 字形直接进入正文，保留相邻链接范围，不分配新缓冲、不增加图片或网络请求；样本为每个框 3 个字符和正常折叠空格。只处理静态 HTML，不宣称交互式表单或任意 Markdown 扩展支持。与 `EntityRegression` 比，签名粉绿 `TaskListRegression-AutoDebug` 的 `.text` +544 B，`.rdata`／`.data`／`.bss` 不变；SHA-256 `FFD3447A8FD6D12FDE03C257548444B5FADAB9D9CFBDC98DDB093B8E2B4ABB32`。`check_article.ps1`、动态页/选区、HTTP/HTTPS WebSocket 和 AutoDebug 脚本验证均在开发机通过。
- **原站阅读盲测**：未加域名规则。来宾任务 `J0000064-aa98df61d2b9ba6f67b7018be8eb6621` 的 Expat Issue 建立正文、标题及 `[x] Bump .so` 可见断言；`J0000065-b17762ddd052751b69430c654af95a87` 的 Expat PR 核对标题和会话正文。两者均 `exit=0`，离开再后退后，标记坐标和内容区像素一致。首轮草稿脚本有不存在的文本标记，已对照实际 HTML 修正后复验。最终版仍不是原站样式验收：Issue 日志有外链响应不完整和预算耗尽。另保持压缩样本 `primer-react-brand` 的解压副本计量：同 URL 开发机取得的 95,105 B gzip 展开为 824,844 B，超过当前 768 KiB 单表解压上限，不能当作现场证书或解码器损坏，也不直接加大缓冲。[回归入口](tests/guest_public_pages.py) · [Issue 实屏](output/win98-expat-issue-tasks-2026-12-06.png) · [PR 实屏](output/win98-expat-pull-2026-12-06.png) · [Issue 来宾日志](build/auto-debug-vm-acceptance/win98-vm/J0000064-aa98df61d2b9ba6f67b7018be8eb6621/result/DEBUG.LOG)
- **WSS 来宾复验**：CA helper 抽取后，新签名 `WssFixture` 在 `J0000057-ed72b12f9a04ac6b82ae15bdcf9e156d` 重新通过，覆盖分片、17 条有序消息、关闭、CSP、错误证书和换页行为；普通构建没有隔离测试 CA。仍是限定子集。[来宾日志](build/auto-debug-vm-acceptance/win98-vm/J0000057-ed72b12f9a04ac6b82ae15bdcf9e156d/result/DEBUG.LOG)
- **下一批**：保持固定资源预算，区分 CSS 解压硬上限、网络截断和等待耗尽，继续验证仓库 README 实图及侧栏；视频仍待 Win98 真正出声与同步，P3 性能、进程峰值及受控解析耗时本轮未测。

## 2026-12-06 · Win98 原生 WSS、HTTPS 媒体对拍与陌生页面复验

- **动态页面**：Win98 SE 在隔离测试 CA 下原生连接 `wss://`，没有关闭证书验证或安装系统根。异常断线按 `onerror` → `onclose` 交给 UI，正常关闭只发 `onclose`；异常路径合并一次线程交接和正文发布。签名 WSS 构建由来宾任务 `J0000051-6e5e27162b24d76f28ca2974166f461f` 验证（`exit=0`、32 行、3 张截图）：TLS 1.2、分片文本中穿插 Ping/Pong、17 条有序消息、正常或异常断线、跨页释放，以及脚本禁用、降级连接、证书名称不符路径。仍是同源、限定脚本、只读文本子集，不是完整浏览器 JS/WebSocket API。开发机回归通过；测试 CA helper 抽出后 WSS 来宾专项待重跑。[回归入口](tests/wss_autodebug.py) · [来宾日志](build/auto-debug-vm-acceptance/win98-vm/J0000051-6e5e27162b24d76f28ca2974166f461f/result/DEBUG.LOG)
- **视频**：签名网络探针以 TLS 1.2 通过来宾任务 `J0000052-4948d23fc8f4f9b02eeb091c77c4fc55`（`exit=0`）。正常样片 30 帧解码及呈现；慢响应一次重缓冲后 30 帧解码、29 帧呈现、111,274 PCM 帧。每条成功线路 4 次 GET、1 条连接；背压重试不重读，也不提交对象变更后的半片。探针检测到 0 个音频设备，结果来自无声 PCM 模型；**不等同 Win98 浏览器实屏、实际出声或声画同步**。仍需许可合规、可回退的来宾音频验证和后续授权样本，未验收 B 站或 P3 实机。[回归入口](tests/media_http_transport.py) · [来宾日志](build/auto-debug-vm-acceptance/win98-vm/J0000052-4948d23fc8f4f9b02eeb091c77c4fc55/result/DEBUG.LOG)
- **陌生公网页面**：未写域名适配，直连 GNU Make 与 curl 文档。任务 `J0000053-387633380abd4a386293efabf5da8324`、`J0000054-293cc5f77775386c8e33208823cdc2e0` 均 `exit=0`。两页正文均可读、链接可跳转，返回后阅读坐标与内容区像素一致。GNU 样式成功；curl 样式响应停滞，SVG 标识不支持，所以仅验收了可读性和交互，不算原站样式通过。这组文档也不能替代 GitHub 仓库、README 图片及 Issue/PR 的原站验收。[回归入口](tests/guest_public_pages.py) · [GNU 日志](build/auto-debug-vm-acceptance/win98-vm/J0000053-387633380abd4a386293efabf5da8324/result/DEBUG.LOG) · [curl 日志](build/auto-debug-vm-acceptance/win98-vm/J0000054-293cc5f77775386c8e33208823cdc2e0/result/DEBUG.LOG)
- **HTML 实体修复待验收**：GNU 快照暴露 `&rsquo;` 等原样显示。通用解码已接入正文、属性及旧原地剥离，共用 2,125 个带分号的名称表、受限数字引用和双码点值。常见项快速路径，其余按长度分桶二分；只读表约 24 KiB，不堆分配。开发机文章测试和生成器 `--check` 通过，**上述两次公网任务早于此修复**。下一步用修复后的签名 Win98 构建重跑公网脚本及本机 JS/WSS 回归，再扩大陌生样本。可比的解析耗时、进程峰值和 P3 性能仍未知，不能拿两次公网时长当性能数据。

## 2026-12-06 · 网络 fMP4 接入浏览器开发版，慢响应缓冲通过来宾对拍

- **实现**：`NetworkVideoDev` 在地址栏显式输入 `video:http://…` 或 `video:https://…` 打开符合约束的 H.264/AAC-LC fMP4 直链；保留 `Ctrl+O` 本地文件。普通网页链接、脚本和正式 Reader 不自动启动播放器。网页的网络工作线程不空闲时拒绝打开，不取消活跃导航/WS。播放窗口临时独占现有单所有者 Winsock/TLS 状态，退出并收回线程后归还，保留原阅读位置；没有将全局取消回调改成并发可用，也没有并发播放和浏览。
- **性能与生命周期**：`TbMediaReader` 将读入/解复用和队列提交拆开。`media_prefetch.c` 的原子单槽交接只发布已有分片与样本描述符，两个压缩队列仍归播放线程。没有第二块分片缓冲、网络等待锁或重复读；队列放不下时保留已读分片，腾出空间后原样提交，等待期间不再发请求。音频耗尽时设备时钟自然停住，达到 250 ms 可解压音频、干净 EOF 或受队列背压限制时恢复；滞后的画面仍可跳过呈现，不跳过解码。新增交接状态 **244 B**，沿用 HTTP 状态 **41,652 B**（含 32 KiB 滑窗），网络工作线程和 TLS 分配、进程峰值未计入这两个数；休眠等事件，不增加普通 Reader 常驻成本。本轮未测 P3，不开启新汇编路径。
- **现代 Windows 功能**：[签名粉绿 Win98 构建](build/TimeBridge-Interactive-PinkGreen-Win98-MMX-NetworkVideoDev.exe) 为 5,630,704 B，SHA-256 `53CE1CCD9659395A6B381ED6E2F1A296437D7835906CD66EB349D39AA76A3453`。`tests/network_video_window.py` 验证地址栏入口、真实 waveOut、DIB 色条像素、暂停续播、最后一帧、退出后原页尾像素一致、网页取回中的网络租用拒绝，以及取消后重开普通网页。刻意停住的范围请求在发出关闭后 **244 ms** 恢复浏览器窗口；这是一次功能回归观测，不是性能承诺。[播放截图](output/network-video-playing-dev.png)。相同网络 A/V 探针走回环 HTTP 与 TLS 1.2 均通过：普通样片 30/30 展示，慢响应恢复后 29/30 展示、30/30 解码，PCM 111,274 帧；对象版本变化不提交失败分片。普通文件 fMP4、真实 waveOut 的 Baseline/B 帧、旧 HTTP Range/TLS 证书错误回归，以及新模块 i686 GCC `-fanalyzer` 通过。
- **Win98 SE 来宾**：签名探针 `test_media_network_av.exe` SHA-256 `5BF16F14C06C0CEDDF6929DFE7660C4CF9828DB4D95D9DB0B8CDEC41EECDD006` 与任务 `J0000050-2a28fde57cc16e7f00bc546cafa6aa98` manifest 一致，回传 `exit=0` / `status=ok`。走局域网 HTTP 同时取流与解码，正常模式 30/30 展示；故意拖住第三个范围响应时，先继续播放已有队列，之后观察到一次缓冲、77 次时钟冻结检查，继续收到数据后完成 **111,274 PCM 帧、30 帧解码、29 帧呈现**。测试另验证队列满后 10 次重试不发新读、腾出空间后仍按序得到 30 AVC / 109 AAC 包；成功线路每条 4 次 GET / 1 条 TCP，对象变更线路 3 次 GET 且无半片提交。Win98 要给 `CreateThread` 传线程 ID 存储；此前不这样传的探针未能在来宾启动，已修正。[来宾日志](build/auto-debug-vm-acceptance/win98-vm/J0000050-2a28fde57cc16e7f00bc546cafa6aa98/result/DEBUG.LOG)
- **边界**：Win98 探针用确定性的无声 PCM 消费模型（来宾仍报 0 个音频设备），不是 Win98 浏览器实屏/真实出声。来宾 HTTPS、实际声画与同步、长时网络恢复/分轨、网页 `<video>`、B 站和正式发行仍未完成。普通 Reader 不链接 FAAD；驱动未安装，P3 未测。下一步以可回退的来宾声卡驱动补真实声画，并继续来宾 HTTPS／陌生 README、Issue、PR、其它站点 CSS/图片与 WSS 回归。

## 2026-12-06 · fMP4 HTTP 字节范围输入通过 Win98 来宾对拍

- **实现**：`TbMediaSource` 为本地文件与网络共用的解复用器提供有界 `read_at`。普通文件按顺序读时不增加每个 box 的 seek；跳过顶层 padding 不读负载。独立的 `win32/media_http.c` 复用浏览器 URL/行解析和 Winsock/TLS/CA，不占 `TbWebPage` 或页面缓存。只接受有明确长度的 `206`，强 ETag 固定对象版本，之后每次请求带 `If-Match`，并重核起止、总长度、编码与版本；不接受 `200` 整体响应、压缩/分块、弱 ETag 或重定向。不随请求发送 Cookie 或凭据。
- **资源与生命周期**：小读共用 32 KiB 滑动窗口，i686 `sizeof(TbMediaHttp)` 为 41,652 B（含长网址和上面窗口，不含栈、现有 TLS 与解复用器）。大段直接进原有固定分片缓冲；只有接在头部后已预读的少量 body 字节需要再拷贝。带明确边界的 HTTP/1.1 连接可在同一媒体源复用。单 GET 总时限 8 秒、读空闲 3 秒；系统同步 DNS 不保证可中断。媒体源为同步单所有者接口，当前仍与网页串行使用底层全局取消状态，不能直接让 UI/音频线程等网络。TCP liveness 检查不再误拒明文连接；BIO 阻塞中取消也不再错报普通网络失败。
- **现代 Windows**：独立签名 Win98/i686 探针通过本地 HTTP 与实际 TLS 1.2 受控源。证书主体不匹配时在发送 GET 前拒绝。`tests/check_fmp4_demux.ps1` 普通文件回归通过；`tests/check_aac_decode.ps1 -LocalAv -Device` 对两段本地样片各呈现 30 帧、无丢帧，暂停与取消通过。共享网络层修改后，签名粉绿 `RangeRegression` 通过 `tests/cross_origin_css_window.py` 的 TLS、CSP/CORS、分栏及图片 GET/像素。`media_file.c` / `media_http.c` 通过 GCC `-fanalyzer`。
- **Win98 SE 来宾**：固定探针 `test_media_http.exe` 签名有效，SHA-256 `289B4F52E81B5632307F3A0E3EEC2A72E59C98041BB32694D56C487FA2240475`。任务 `J0000046-0d7f8c6e0e18766acbe46bc774db2adf` 返回 `exit=0` 和 `status=ok`，通过局域网明文 HTTP 对拍 5 组分片、30 个 AVC 和 109 个 AAC 压缩样本。源站验证只发 4 次范围 GET，首个窗口后跳过无用填充，大块直读；正常恰好 1 条 TCP 连接，服务器显式关闭时 4 条。坏响应、对象变更、断尾与传输中取消均不提交第 5 段；来宾在收到部分数据后 **551 ms** 退出这条刻意停住的请求（500 ms 发取消）。这是回归观测，不是 PIII 性能或公网吞吐。[来宾日志](build/auto-debug-vm-acceptance/win98-vm/J0000046-0d7f8c6e0e18766acbe46bc774db2adf/result/DEBUG.LOG) · [可复现源站与检查](tests/media_http_transport.py)
- **还没完成**：浏览器未连接网络生产者，不能用这个探针宣称 Win98 正式播放、来宾 HTTPS 媒体、重缓冲/重连、分轨或 B 站。下一步将先建有界的网络生产者与解码消费交接，保持单所有者与取消；本地有声验收仍须先补来宾声卡驱动。已从 Creative 官网确认候选为 `SBPCI_WebDrvsV5_12_01.exe`（含 ENSONIQ AudioPCI、列出 Win98 SE），下载页要求先同意软件许可；本轮未代同意、未下载/安装、未修改 VM。用户接受后可从[官方文件页](https://support.creative.com/downloads/download.aspx?nDownloadId=1843)下载，先检查包内 INF 是否包含 `PCI\VEN_1274&DEV_1371`，再在可回退的 VM 环境安装并复核真实 waveOut。

## 2026-12-06 · 本地播放器开发版接入，定位 Win98 无声原因

- `LocalVideoDev` 通过浏览器的 `Ctrl+O` 打开本地 H.264 / AAC-LC fMP4。独立拥有者窗口暂时禁用正文输入，无需重新导航；空格/按钮暂停与恢复，Esc、Alt+←或 Close 返回原阅读位置。工作线程独占文件、解码器和 `waveOut`；界面线程只绘制，不等解码或设备。工作线程在背面直接转 BGRA，交换两张 DIB，只通知一次待读帧；界面在交还表面前刷新 GDI。取消异步唤醒工作线程，驱动未归还 PCM 时保留内存并重试，不销毁仍在用的缓冲。
- **开发机（Win98 目标签名 EXE）**：`tests/local_video_window.py` 用真实 Win32 文件对话框、实际 `waveOut` 接口和窗口画面核验色条；暂停保持超过整片时长，之后恢复、播完、保留最后画面。坏文件不产生画面；Alt+←从播放器回到阅读页，原页尾内容逐像素一致；20 次播放中退出后再次核对进程/GDI/USER 句柄，并验证关闭浏览器也先等播放线程归还缓冲。新版经典对话框替代宿主 shell 对话框：后者仅取消也每轮多留一个 GDI 对象，改为经典对话框后，粉绿实测句柄 `339/33/33 → 339/33/32`，灰蓝 `284/33/14 → 284/33/13`。两主题签名均有效。粉绿 `first_screen_window.py` 另通过首屏、后台续排、锚点、滚动、取消、布局缓存与 ETA 回归；共享 FAAD 构建改动后 `-LocalAv -Device` 两片仍分别输出 30 帧无丢帧、暂停和四轮取消通过。该测试发送与 `Ctrl+O` 共用的打开命令，不把它记作物理键盘测试。[开发机播放](output/local-video-playing-dev.png) · [暂停实屏](output/local-video-paused-dev.png)
- **Win98 SE 来宾**：签名 `test_media_player.exe`（`625575CF4CC4BEA7056325FBA7230A2B27D97CBA985200A7280D8E70FD340C20`）以同一播放器模块、独立测试宿主跑固定样片。`J0000044-bfb535ecc1e9bb287757c88ae29e8723` 回传 `exit=0`、`status=ok` 并产出 640×398 实屏。来宾的 `Enum\PCI` 有 `VEN_1274&DEV_1371` 实例但无 `Driver` 绑定，设备计数为 0；界面明确提示无音频设备，不伪装为静音播放，关闭后恢复宿主输入。没有修改驱动、VMX 或重启。这个结果只覆盖 Win98 的播放器模块及无声卡分支，不覆盖 Win98 浏览器快捷键、选择文件、真实播放或回到实际网页。[无设备实屏](output/local-video-no-device-win98.png) · [原始来宾日志](build/auto-debug-vm-acceptance/win98-vm/J0000044-bfb535ecc1e9bb287757c88ae29e8723/result/DEBUG.LOG)
- **固定成本**：标准 Reader 未启用播放器，不加载额外解码器。粉绿开发版签名后 5,424,920 B（相对现有标准 Reader 增 562,200 B；首轮构建曾因 COFF 将零初始化数据写进文件而膨胀，已移除浏览器全局 `-fdata-sections`）。只有打开视频时创建 2 张固定 640×360×4 DIB（合计 1,843,200 B）和工作区 `sizeof(Playback)=3,136,208 B`（含 1 MiB 压缩队列池与 64 KiB AAC arena）；另有独立 24 MiB AVC 请求上限，计入分配对齐开销。以上不是实际峰值内存，未测 PIII。播放器仍以设备已播放采样为主钟，C 定点 BT.601 有限范围、不放大；只承诺测试片和同类格式，不把其它色彩矩阵当作正确支持。
- **发行与下阶段**：FAAD 仍要求本机提供干净的固定提交 `abe837f95ef10b4c51eb5b4c7723ab5530d3c4e0`，只在 `LocalVideoDev` / 探针中显式启用；普通 Reader 不含 FAAD、未完成正式再分发集成。下一步确认 Win98 SE 驱动来源与绑定，在来宾补完整浏览器播放流程、真实出声及可测音画同步；异步切标签、网络媒体和 B 站尚未实现。网页主线仍继续用陌生样本扩展 HTML/CSS 与有限 JS/WebSocket，并保留固定资源预算。

## 2026-12-06 · 固定预算内的正文图片优先与公网 PNG 验收

- `prepare_article_images` 仅在被动图片候选多于 4 个时重排请求：先尝试有 PNG/JPEG 路径提示或声明为较大尺寸的图，再尝试未知图，短小图和显式 SVG 路径后尝试。各档保持原文顺序，查询串／片段不参与文件类型提示；后缀不是拒绝条件，实际内容仍过原有的 CSP、来源、跳转、响应类型与解码检查。绘制沿原文标记顺序；来源引用和尺寸约束相同的重复图复用已有解码面，通过最多四条已解码记录匹配，不再逐个扫描先前正文标记。保持每文档四次图片候选尝试、四处可见图片及既有 2 MiB 压缩图预算；一轮候选可能有既有的受限重定向，不把候选计数误写成所有页面的绝对 HTTP 往返计数。
- **现代 Windows**：旧签名版在 [受控图文样张](tests/image_priority_window.py) 中先请求徽章和前置图，四次预算用尽后完全没有请求正文截图或次图。新版先请求两张正文图，再处理不确定候选；仅发四次图片请求，但实际画面仍把前置插图放在原位置。普通四图样张保持请求顺序，扩展名 `.SvG` 但 MIME 为 PNG 的响应正常显示，重复截图只请求一次、画两次。两套正式 Reader 重新签名并通过此测试；粉绿还通过 `image_flow_window.py`、`image_policy_window.py`、`resource_cache_window.py`、`cross_origin_css_window.py`。相同配置的诊断版 `.text` 增加 1,216 B，`.data`／`.bss` 不变；多 192 字节的有界局部排名和四个解码索引，无新增图片面或堆分配。桌面样张两个页面约 0.13 秒发布，只作开发对照；峰值进程内存和 PIII 耗时仍未知。
- **Win98 SE 样张**：粉绿 AutoDebug SHA-256 `22E030E2D24E9A653DBDD72C6AE4FCA073AF2101532A4E3F13CD5D06489C29FA`，来宾任务 `J0000037-80d9a0aa39929a7bdb70718abb22a231` 返回 `exit=0`、3 张截图，源站记录与预期次序完全一致。按像素查证三张保留图仍依原文排列；低压力重复图显示两次；后退恢复的内容区与最初逐像素一致。[画面](output/image-priority-win98.png) · [回归日志](build/auto-debug-vm-acceptance/win98-vm/J0000037-80d9a0aa39929a7bdb70718abb22a231/result/DEBUG.LOG)
- **公网陌生页**：冻结相同构建后直连此前未用于实现的 W3C PNG Alpha 测试，来宾 `J0000039-7b769269aa7065b04ca4ca0fe8982c1b` 成功读到正文、解码原站 17,752 B 的 `alphatest.png` 并实际画出带透明过渡的文字和三条渐变。逐行抽查三条渐变均有连续色阶；另一个页脚图遇到不支持的服务端重定向。这个样本验证真实网络 PNG 与本机显示，不代替“资源争用”的受控回归。[W3C 原站实屏](output/w3c-alpha-win98-origin.png)
- **本轮未验证**：htop 两次复测（`J0000038`、`J0000040`）均在主文档 TLS 握手阶段超时，尚未进入图片请求；不能宣称它的正文截图已显示，也不能把此次握手失败与此前另一图片地址的 `0.0.0.0` 混为同一个故障。留存 `tests/auto-debug/htop-image-origin.tbs`。后续继续用网络可达的仓库 README／Issue／PR 扩大盲测，分别验证原站图片与通用 CSS 布局；继续并行保留限定 JS/WebSocket 与媒体阶段验收。

## 2026-12-06 · 外链 CSS 停滞隔离与 Win98 公网双栏盲测

- 外链 CSS 连接（TCP/TLS）最多等待 3 秒，等待下一批响应字节最多 2.5 秒；持续收到字节的样式可以超过 2.5 秒，仍受本次导航共享等待预算约束（默认 8 秒）。系统同步 DNS 仍不能中途取消。一份卡住的 CSS 不再默认吃完整页预算；部分响应不进入层叠或缓存，后续成功样式保持原文顺序。保留请求、展开体、缓存、CSP/CORS 和重用 TLS 连接的既有边界；未将普通网页连接期限改短。自动调试另记录主文档失败阶段，省去只能读截图猜原因的情况。
- **受控对照**：[同源回归](tests/stylesheet_idle_window.py) 在旧签名构建上复现：只收到早期 CSS 和卡住的 CSS，没有发送后续样式请求，页面退化为纵排。新版在现代 Windows 两套正式签名构建均约 2.6–2.7 秒显示可读双栏；3.3 秒持续有进展的响应完整应用；四份停滞表仍共享约 8 秒网络等待，未请求其后文件。跨源 TLS 还验证了：卡住的连接关闭，后续同源 CDN 样式在新连接成功且通过 CORS。`external_css_window.py`、`resource_cache_window.py`、`first_screen_window.py` 通过；外链 CSS 旧测试的后退请求计数在新旧构建均过时，已校正为验证阅读快照复用。
- **Win98 SE 可控样张**：任务 `J0000032-ca03804c0e6b183ee559c627e6fc7fe0` 以签名粉绿 AutoDebug（SHA-256 `8653AC22C6ACDC8911B9DC508EB98F45C60E95D7EC93457AC790038F56AEB21D`）完成 20 行脚本，`exit=0`。日志显示已读 39 字节的半截样式被丢弃，随后正常样式仍取回并排出双栏；缓慢但未停滞的表成功；批次尾部确实没收到 GET。[来宾截图](output/css-idle-recovery-win98.png) · [来宾日志](build/auto-debug-vm-acceptance/win98-vm/J0000032-ca03804c0e6b183ee559c627e6fc7fe0/result/DEBUG.LOG)
- **公网直连与盲测**：冻结同一签名构建后选取此前未用于实现的 `htop-dev/htop`，Win98 原站任务 `J0000034-a7087bd713cba642a151cba637ba17e1` 通过本轮仓库主页坐标检查；`.github` 在左栏、About 在右栏，表头三列齐平；离开后后退恢复坐标和顶部行。原失败样本 `libexpat/libexpat` 用正确的可见标记复验亦通过 `J0000035-fa5ed1fe27f6bdddc68418d9a55f0af1`。早前两次原站连接未建立；网络恢复后旧构建也通过 libexpat 坐标回归（`J0000036-755852c719fd0a3e604dafe0d33891e9`），因此不能把双栏成功全部归因于本轮超时修复，也不能用公网单次耗时评价性能。[htop 实屏](output/htop-win98-direct-columns.png) · [libexpat 实屏](output/libexpat-win98-direct-columns.png) · [来宾复测脚本](tests/auto-debug/github-columns-htop.tbs)
- **未通过的部分**：两页的提交信息列仍有空单元格、标签排版不完整；部分超限样式未应用。htop README 的徽章消耗了固定请求次数，实图 `screenshot.png` 没有发起请求；另一个素材地址由系统 DNS 返回了 `0.0.0.0`。这两类问题分开处理，不扩大图片槽位来掩盖问题。下一批先在固定请求/画面预算内避免非正文徽章挤掉实际截图，再复查仓库 README、Issue/PR 和新的陌生站点。双栏证据只覆盖当前两个仓库主页，不代表所有网页或图片通过。
- **性能与发行**：相同构建配置下 `.data`、`.bss` 不变，诊断构建 `.text` 增加 448 B；无新增连接池、解码缓存和待处理队列。峰值进程内存、慢链路最佳阈值和 PIII 性能仍未测。普通 Win98/MMX 粉绿和灰蓝 Reader 均已重新签名发布，本轮 Win98 证据来自对应的粉绿 AutoDebug 变体。

## 2026-12-06 · Win98 SE 长页首屏、后台续排与导航取消验收

- [专项回归](tests/first_screen_autodebug.py) 将同一篇 700 行的长文交给现代 Windows 与 Win98 SE 本机解析。脚本通过正文 EDIT 的行号和字符坐标区分页尾“文本已收到”与“坐标已发布”，用正文的真实点击路径检查远端页内锚点、后退和新页跳转。四张客户区截图用于比较后台进度条、ETA 和完成／切页后的清空。自动化命令只编入 `-AutoDebug`，未修改普通构建的排版节奏、工作线程或资源预算。
- **Win98 SE 来宾**：粉绿签名构建 SHA-256 `30EC654184FF80D19708B6D60E34C31360449F2ED0B07B01F9EC423A038051B6` 与清单一致。任务 `J0000029-ba88e5c5f5ac8a5f8f5cb269d14a38ff` 返回 `exit=0`、`status=ok`、32 行脚本、4 张截图。标题可见时只测完 32 行，页尾没有行号或像素坐标。向下滚动 2 行后，同一行标记在已发布 56 行时与后台完成 706 行时均位于 `(1,145)`，顶部行号不变。页尾可达；点击远端锚点再后退回首屏。另一路在仅发布 40 行时从正文点击打开新页面，旧尾标不在新页，进度状态已清空。源站仅收预期的 4 个 GET。[来宾日志](build/auto-debug-vm-acceptance/win98-vm/J0000029-ba88e5c5f5ac8a5f8f5cb269d14a38ff/result/DEBUG.LOG) · [首屏](build/auto-debug-vm-acceptance/win98-vm/J0000029-ba88e5c5f5ac8a5f8f5cb269d14a38ff/result/008-1-first.bmp) · [续排](build/auto-debug-vm-acceptance/win98-vm/J0000029-ba88e5c5f5ac8a5f8f5cb269d14a38ff/result/010-2-advancing.bmp)
- **现代 Windows（同一 EXE）**：同项断言和旧 `first_screen_window.py`、`auto_debug_window.py`、`auto_debug_script_validation.py` 均通过。实际画面进度条开发机由 4 增到 16 px，来宾由 5 增到 17 px，两处 ETA 像素均变化并随任务结束清空。第一轮用同样字号的长文时，Win98 的脚本定时器来不及在续排结束前取第二个检查点；现用同一原文的混合字号变体扩大可观察窗口，不降速产品、不用固定延时制造通过。以上是本地样张功能证据，不是 ETA 精度、性能对比或 PIII 测量；本轮性能和峰值内存无新增数据。
- 下一批按已记录的公网直连失败，分开验证 CSS／图片的网络取回和通用布局，修复后对未适配的新站点样本做盲测。媒体仍需接入浏览器播放视图，并验证来宾真实输出。

## 2026-12-06 · 双轨本地播放会话与设备音频主钟

- `src/media_local.c/.h` 把有界 fMP4 文件、AVC 逐包、AAC 和 GDI 输出接到一个同步工作者接口。每步至多读取一组分片、填 4 个 PCM 块、解 1 个 AVC 包或 drain 1 帧；先补已排队的音频再读盘。设备播放位置每步只查一次；保留一个借用的 YUV 帧等待它自己的 PTS，过期只跳过颜色转换与呈现。音频 EOF 且设备已归还所有块后，最多允许 500 ms 无音轨尾段，从最后的实际设备位置接续，暂停时间不计入尾段。未接触浏览器主线程与缓存。
- `src/media_aac.c/.h` 封装固定提交的 FAAD 候选，正常 AAC 包借用队列；环尾才用固定暂存拼接；直接解码到输出租用的 PCM 块。同一时间线保留音轨实际采样帧计数（首批限定 AAC 时间基等于采样率）。样片最后一个 AAC 包只提交声明的 682 帧、剪掉 342 帧；B 帧样片首个 AAC 包声明 7,350 帧时长，实际解码 1,024 帧，再填 6,326 帧静音，让后续 AAC PTS 不被提前。每包附加静音限于 250 ms；非连续音频时间戳及未实现的 edit list 拒绝，不假装对齐。`tests/check_fmp4_demux.ps1` 加入 edit 检测并通过；两个新增模块通过 i686 GCC `-fanalyzer`。
- **现代 Windows 真 waveOut**：使用 `tests/check_aac_decode.ps1 -LocalAv -Device`，Baseline / B 帧样片设备位置均走到预期的 111,274 / 117,600 PCM 帧，两片各转换 30 帧，送入 DIB 前最大调度迟到各 15 ms，未观察到空 PCM 队列。两片均验证暂停冻结、恢复和正常结束，另做四次播放中取消并回收。数据证明设备接口与 DIB 的软件调度，不是扬声器听测、实际屏幕同步差或实机吞吐。
- **Win98 SE 来宾**：相同签名 `build/test_media_local.exe` 1,208,864 B，SHA-256 `C5022374505DC91F5CA8FDAB5E3DEA4047A4F4000C5BC67D4CB7D012859618DD`；AutoDebug `J0000025-a9099c63b001d5ac93d711a089a2a720` manifest 一致，`exit=0`、`status=ok`。两片使用确定性的有界 PCM 消费模型，通过 PTS、PCM、DIB、暂停与四次取消回归，来宾仍报告 0 个真实音频设备；无自动静音替代，模拟模式仅用于探针。AVC 回调峰值 7,601,617 B、AAC 池 41,136 B，另有 16 KiB waveOut PCM、76,800 B DIB、28,800 B I420、4 KiB AVC 暂存、8 KiB AAC 跨环暂存与 1 MiB 共享压缩池，均不等于端到端进程峰值。没有修改来宾配置或重启。
- 尚未交付浏览器视频界面、来宾真实出声、可测量的音画同步、FAAD 发行集成、网络媒体/B 站或 P3 性能。下一步独立推进浏览器播放视图/工作线程交接、来宾声卡识别，以及网页长页续排和陌生公网布局验收。

## 2026-12-06 · AVC 逐访问单元解码及 B 帧 PTS 对拍

- `src/media_avc.c/.h` 将 AVC 从整段拼接探针拆成逐 AU 接口。每次从媒体队列借用一或两段，只检查长度和 NAL 头，负载按连续跨度 `memcpy` 到一块可复用 Annex B 缓冲；不逐字节拷贝，不再拼整段视频。配置声明 1/2/4 字节长度；拒绝零长度、跨界、超容量、禁止位和非此 `avc1` 路径的带内参数集，坏包不交给解码器。探针覆盖每一个双跨度切点（含长度字段和负载）、短长度字段的扩容、畸形长度、SPS 变更拒绝和输出池过小后的初始化回滚。
- 采用 libavc 非共享输出模式，去掉原探针中额外分配/注册的显示面，调用方只提供一张有界 I420 输出（本样片 28,800 B），返回帧借用至下一次解码。用 32 个有界时间记录随帧序号跟踪原始 PTS、时长与时间基，按解码器输出序号取回，不按出帧先后猜时间。EOF 显式 flush/drain，丢失或不认识的时间记录判错。尚未做播放器切源、不同编码参数重协商、畸形码流穷尽或音视频共同时间线；不默认为所有 AVC 流可播。
- 开发机通过 `tests/check_avc_decode.ps1` 和 `tests/check_video_present.ps1`；Win98 SE 来宾任务 `J0000023-73ead1c09ff3589d6a243cd5ea348bc1`、`J0000024-c3d7a58e4defc616f25190924f0d870d` 用同一签名 EXE（1,534,040 B，SHA-256 `8E00B6A1EE54999294B1E41EEFB8EA490AC42ACCB43F1BABAA059637D66E4B4E`）均回传 `exit=0`、`status=ok`。两轮 Baseline 逐帧逐像素一致，强制第二轮首包长度字段跨环尾。新增 Main Profile B 帧样片，30 帧的序号、PTS、时长和每帧 YUV 哈希均与 FFprobe/FFmpeg 参考一致，EOF 补出 3 帧；输入 35,905 B，最大单包 3,511 B，整个过程只用 4 KiB Annex B 暂存。新增 C 模块通过 i686 GCC `-fanalyzer`。
- 两个样片中 libavc 回调分配最高 7,601,617 B（不含队列及调用方输出）。桌面 Baseline 墙钟一轮转换 30 帧；来宾两次分别转换 28 / 30 帧，第一次有 2 帧超过 PTS 窗口，按设计跳过转换。尚不能把两次来宾运行的波动归因为某个热点，也不能用它证明 PIII 性能。B 帧样片对拍未做 DIB 定时播放。
- 下一步用逐 AU 接口保留两轨样本，在单个媒体会话内接上 AAC PCM、共同时间线和设备主钟；Win98 来宾仍需恢复音频设备并完成有声短片验收。网页长页续排与陌生公网样本仍需独立回归。

## 2026-12-06 · 视频 YUV→DIB 与 PTS 调度（开发机与 Win98 SE）

- `src/video_pixels.c/.h` 新增无堆分配的 I420→BGRA C 基线。按像素中心做最近邻裁剪/缩放，使用定点 BT.601/709（有限/全范围），逐行只写目标矩形；奇数裁剪后仍按原图坐标选色度。至多 3,584 B 横纵采样索引，尺寸或裁剪变化时重建；同一行共享同一色度样本的输出像素复用 U/V 系数乘积。输入三平面和目标分别检查 pitch、有效字节范围和对齐。输出直接写 top-down DIB，无整帧 RGB 中间副本；未做 MMX、DirectDraw、色度插值、缩放美化或生产 VUI/色彩元数据接入。
- `src/video_timing.c/.h` 按源 PTS/时长/时间基计算半开显示窗口，用整数微秒向上取整两端；早到等，过期仅跳过呈现和像素转换，不影响参考帧解码。拒绝未归一的负 PTS、零时长、不可表示区间与溢出。探针按 fMP4 AU 给 libavc 输入带标签，从解码输出的标签取 PTS，覆盖延迟帧 flush 后保留标签。本样片为无 B 帧的 Baseline，未验证 B 帧重排与跨轨时间线归一；测试仍先拼接有界测试码流，不是生产逐包播放器。
- `tests/check_video_present.ps1`：开发机及 Win98 SE 均通过 C 像素对拍（四种矩阵/范围、奇数裁剪、上下缩放、pitch/padding、越界拒绝）和 PTS 边界。两轮中全部 30 帧的 YUV 仍逐像素匹配；每轮首帧的整张 160×120 BGRA 与 FFmpeg 参考逐像素核对，最大 RGB 通道差 3，alpha 一致；GDI BitBlt 检查上下两个颜色不同的像素验证行序和通道顺序。故意延迟模式只转换 26 帧，另 4 帧在转换前跳过；单视频墙钟模式两端均转换 30 帧，无跳帧。只有一个 76,800 B 视频 DIB，另有探针的 2 像素 GDI 检查面；来宾样本墙钟耗时 2,441 ms、送入转换前最大迟到 70 ms，此数字不代表实际屏幕呈现时间、音画差或 PIII 性能。
- 签名 `build/test_video_present.exe` 为 1,478,984 B，SHA-256 `9B55203CEFE4891F9EF34C1E85BE1A28815CDE54FFA46F33A806327D56511C82`；Win98 SE AutoDebug 任务 `J0000022-a8574e16e077e67790928257c842920e` manifest 哈希吻合，回传 `exit=0`、`status=ok` 和两轮 DIB 日志。原 `tests/check_avc_decode.ps1` 回归通过；新增 C 模块通过 i686 GCC `-fanalyzer`。
- 当前证明的是 Win98 本机解码输出到 GDI DIB、颜色与显示窗口规则。还没有普通浏览器的视频界面、有效音频设备上的主钟联调或有声有画短片验收。下一步把固定测试流拆成有界逐 AU 的解码/输出接口，将两轨接到共同时间线，同时继续补 Win98 声卡与长页/陌生网页验收。

## 2026-12-06 · 有界 waveOut 音频输出与设备时钟

- `win32/wave_audio.c/.h` 提供单线程所有权的 WinMM 输出：四块 1024 帧、共 16 KiB 固定 PCM 池，对 44.1 kHz 约 93 ms；开流准备四个头，满池向解码器施加反压，只复用设备已标记 `WHDR_DONE` 的块。解码器可直接写入借出的块，适配层不再复制 PCM；未测驱动内部复制、PCM 池之外的系统分配或 P3 耗时。按输出设备接受的原始格式写 16 位单/双声道，不启用重采样。当前只有独立测试目标链接 WinMM，普通浏览器还不包含此链路。
- 音频钟取 `waveOutGetPosition` 的实际返回单位，支持采样帧、字节、毫秒和 32 位计数回绕；拒绝异常单位、会话中单位变化和超出已提交范围的读数。暂停后采样一次并冻结，reset 取消排队并归零；关闭先 reset 再解备头，失败保留所有权，不释放驱动可能仍在使用的内存。
- **现代 Windows**：已签名 `test_wave_audio.exe`（SHA-256 `E759C56C148E84E7D3B5EE014FE0531625410D031DBFDD38F127A751C785D007`）实际设备报告 `TIME_SAMPLES`，提交/播放位置均为 111,616 帧；总耗时 2,719 ms，含 172 ms 暂停；轮询未见空队列，支持短块回卷，20 次带排队中止均完成关闭。`check_aac_decode.ps1 -WaveOut` 构建的 `test_aac_wave.exe`（SHA-256 `25F18FAFD600176654FD414C37AC485F649F779319A9AD787457F86BE3EA540F`）从本地 fMP4 解码后直接写设备块：设备位置到达 111,616 / 111,616 帧，2,547 ms，轮询未见空队列，最大参考采样差仍为 1。轮询计数不是驱动无下溢的绝对证明；未做声卡环回或人工听测，不称已验证扬声器声音。
- **Win98 SE VMware**：任务 `J0000020-22f25e90b6c4bc8b1a11f66550c15af1` 中时钟算术用例通过；任务 `J0000020`/`J0000021-7564165432a6901b564e69a3cbdd7593` 都返回 `exit=1`。来宾 `waveOutGetNumDevs()` 为 0，打开默认输出设备返回 2。VMX 已有 `sound.present=TRUE`，但不能证明来宾驱动已加载；未更改 VM 配置、驱动或重置。正向音频验收需先让来宾枚举到可用设备后重新投递。日志在 `build/auto-debug-vm-acceptance/win98-vm/<任务目录>/result/`。
- 下一步与声卡问题解耦：实现 H.264 YUV 输出和按 PTS 调度的画面回归；同时排查来宾设备识别，声卡可用后补做真实设备上的暂停/恢复、端到端同步和本地有声有画短片。网络媒体、B 站和实机性能均未验收；陌生网页兼容与长页回归仍是浏览器主线。

## 2026-12-06 · AAC-LC fMP4 原始包对拍（开发机与 Win98 SE）

- 新增 `tests/check_aac_decode.ps1`、`tests/test_aac_decode.c` 和固定 PCM 参考，使用外部检出的 FAAD 3.0.1 固定提交；解码器不进入普通浏览器构建。测试直接从 TimeBridge 的 fMP4 文件读取与有界双轨队列取得 ASC、AAC access unit 和时间戳，不重打包成 ADTS。连续样本直接借用队列指针；仅跨环尾才拼接进 8 KiB 固定缓冲。第二轮特意将队列读头放在环尾前一字节，断言恰好一个包跨环尾。PCM 输出复用一块 4 KiB 缓冲。
- 开发机和来宾均完成两轮 109 包、111,616 个 44.1 kHz 双声道 16-bit 采样帧对拍，最大采样差 1。单会话 64 KiB 解码器分配池高水位 41,136 B（含对齐间隙）：仅打开时 6 次分配，逐包未新增分配；逐一注入六个分配点失败时都释放已申请块。该高水位不包含输入、参考数据、输出 PCM、共享表或栈。GCC `size` 报告解码器对象可写区合计 34,404 B（链接前）；`-fstack-usage` 的最大单函数记录 704 B，不是端到端栈峰值。未测 PIII 解码时间。
- i686 `-O2`、禁 SSE/SSE2/MMX 的两声道构建通过对象 ISA 与直接堆分配符号核对，签名有效。最终独立 EXE 为 621,824 B（含 fMP4 和 446,464 B PCM 参考），SHA-256 `0935135377D6A202A40B56361F67805E18F0493FABEEF1FA1B09D7A3BC804A8B`。来宾任务 `J0000018-aba947629edb4e3e5b8891328e57070f` 的 manifest 与该哈希一致，回传 `state=exited`、`exit=0`、`status=ok`，日志确认两条队列输入路径通过。
- 只证明固定 AAC-LC 样本的本机解码与分配边界；尚未覆盖其他采样率、声道组合、一般损坏码流或 PIII 稳态耗时。生产集成前仍需明确第三方发行方式、实时预算以及切源/退出的池所有权；下一步接有界 PCM 输出和音频时钟，再与已验收的 AVC 解码合成短片播放。未验证实际出声、音画同步、网络播放或 B 站。网页兼容主线本轮未改动。

## 2026-12-06 · AAC-LC 解码器候选 FAAD 3.0.1（临时评估）

- 依据官方 `faac-3.0.1` 标签检出源码；标签 peeled commit 为 `abe837f95ef10b4c51eb5b4c7723ab5530d3c4e0`（标签对象哈希 `6779128d4c36761c26d21e6ccd7b4ed82e563521` 不是源码 commit）。该源码提供 FAAD AAC 解码器，许可为 LGPL-2.1-or-later；当前仅在系统临时目录评估，未复制进项目。
- 使用项目可用的 i686 MinGW GCC 16.1、Meson 1.12.1、Release/O3 构建：`-march=i686 -mno-sse -mno-sse2 -mno-mmx`，关闭 SBR、PS、DAB、DRC、编码器、muxer、resampler，最大双声道。静态 `libfaad3.a` 为 123,968 B，静态命令行工具为 405,530 B；工具是 PE-i386、最低子系统版本 4.0，导入 KERNEL32/MSVCRT/SHELL32。对 decoder 静态库反汇编未发现 MMX/SSE 寄存器或指令。
- 对项目 `build/media-colorbars.aac` 执行解码，输出为 44.1 kHz、双声道、16-bit、111,616 采样帧，共 446,464 B；与 `build/media-colorbars-reference.pcm` 等长。逐样本最大绝对差 1、MAE 0.0002419、RMS 0.01555。此结果只覆盖当前固定 AAC-LC 样本。
- FAAD 单元测试 `api`、`asc`、`stereo`、`tns_order` 共 4 项通过。聚合构建在一个无关前端性能测试 `frontend/faar_engine.c` 处失败：所选 MinGW CRT 下 `timespec_get` / `TIME_UTC` 未声明；定向解码器库、CLI 和上述单元测试均完成构建运行。
- 尚未测量本机解码器实际堆峰值、共享表、栈峰值、稳态耗时和畸形码流边界，也未签名、接入浏览器、运行 Win98 SE 来宾或做 PIII 实测。不能据静态库体积和单样本对拍决定接入；下一步实现独立的有界 API 对拍/分配计数，并检查现有 AAC 警告审计项，再与 libxaac 使用同一输入和编译优化做可重复的耗时/内存比较，之后才考虑 AutoDebug 来宾验证。
- 长期网页目标保持并行：项目明确阶段验收完成后继续挑选陌生网页，扩展通用 HTML/CSS/受限 JavaScript；每批保留正确性、性能和内存预算回归。具体约定已在 `AGENTS.md`，不把阶段完成等同于停止开发或全面现代浏览器兼容。

## 2026-12-06 · AAC-LC 解码器候选评估（开发机）

- 在独立临时目录固定 Ittiam `libxaac` commit `2fbadd57bca46693b7a077bcf1513131106d960c`，以 i686 GCC、`-O2 -march=i686 -mno-sse -mno-sse2 -mno-mmx -D_WIN32_WINNT=0x0400` 构建。归档 3,024,486 B；官方解码命令行测试程序 2,973,203 B。对归档完整反汇编未发现 MMX/SSE 指令。该结果仍在临时目录，尚未 vendoring。
- 从 `media-colorbars.mp4` 独立抽取 ADTS，并用 FFmpeg 生成 PCM 参考。候选解码器输出 44.1 kHz 双声道 16-bit、111,616 个立体声采样帧，与参考时长和字节数一致；逐采样比较最大绝对误差 2、平均绝对误差 0.3117、RMS 误差 0.5591。证明这一固定 AAC-LC 样本可解码且结果高度接近，不证明其他 AAC 配置或 Win98 运行。
- 干净重编译记录在 `build/libxaac-rebuild.log`，共有 28 条 GCC 告警，涉及 AAC pulse 数据、SBR/MPS 缓冲边界及其他路径。尚未逐项证明为误报或真实缺陷，因此不接受“关掉告警”作为处理，也不将库接入发行构建。下一步先核实告警边界、确定 AAC-LC-only 编译裁剪，并测量解码器实际内存与链接体积；之后再建立项目内可复现对拍及 Win98 SE AutoDebug。
- 本轮没有改动项目运行时代码，没有进行 Win98 来宾测试、播放集成、性能基准或 P3 实测。页面兼容主线仍按陌生网页持续扩展，不能因媒体候选评估而暂停。
- 后续告警审阅确认 AAC pulse 数量来自 2-bit 字段（0–3），循环最多写 4 项，与 `MAX_LINES=4` 相符；该两处告警可解释为 GCC 无法推导的边界，但这不替代畸形码流回归。SBR/MPS 缓冲告警及 USAC 的 `setjmp` 指针告警仍未完成安全审计。测试驱动的 `-aac_lc_only` 分支受 `HEAACV2_AS_AACLC` 条件编译控制；单独打开宏编译会因 `IA_ENHAACPLUS_DEC_CONFIG_PARAM_AAC_ONLY` 未定义而失败，解码器源码也没有对应配置项。因此当前版本没有可用的 AAC-LC-only API 约束；不能把残留测试驱动参数当成安全限制。
- 以函数/数据分段和 `--gc-sections` 重建候选后，官方测试 EXE 为 3,000,793 B，静态归档为 3,237,070 B；未获得体积收益。PCM 与基线 SHA-256 完全相同。仅靠链接器死代码回收无法把当前 API 分发型库变成小型 AAC-LC 专用实现。
- MPS TTT 的 GCC 越界告警已按实参与边界重新核对：调用实际以循环变量 `i` 作为数组索引；有效静态树配置将 `num_ttt_boxes` 限制在 0–1，因此该路径的索引只能为 0。通用函数形参按 5 行声明而实际 TTT 数组只有 1 行，足以触发静态告警，但当前证据不支持“已确认越界”。临时试改错了 `param_idx` 而非数组索引，已恢复，固定源码无差异。SBR 缓冲告警、USAC 指针告警仍需单独审计；不能仅据这条 MPS 告警拒绝候选，也不能据 AAC-LC 单样本通过宣称库已适合接入。

## 2026-12-06 · libavc H.264 逐帧对拍

- 新增 `tests/test_avc_decode.c` 与参考 YUV420P 样本入口：从现有 fMP4 文件会话取出 AVC 样本，将长度前缀 NAL 转为 Annex B 后交给项目内 Ittiam libavc generic-C API；先读 header、申请有界输出缓冲，再逐帧核对尺寸、顺序与每个可见像素。
- 解码器回调分配总额限制 24 MiB，解码输出池单独限制 8 MiB，显示面总额限制 8 MiB、最多 16 面；本样本回调分配峰值 7,367,633 B。输入完成后显式调用 libavc flush 并 drain 延迟帧，修复了此前只取到 29/30 帧的测试缺陷。两次完整创建、解码、flush、销毁均得到 30 帧逐像素一致；重复运行验证分配回收。
- `tests/check_avc_decode.ps1` 通过：重建 52 个 PE-i386 generic-C 对象，反汇编 ISA 审计未见 MMX/SSE，签名构建并运行测试程序。`build/test_avc_decode.exe` 大小 1,456,768 B，SHA-256 `6D305BECE8B00EF87121AE7796F567AD8BA8AE5D0EF42A50217DC9365E82A324`，本机 Authenticode 状态 `Valid`。
- 验收证据已扩展到 Win98 SE 虚拟机：AutoDebug 任务 `J0000016-d2ad55a58ee92a3567196e1f7526e7f8` 的 manifest EXE SHA-256 与签名构建一致；来宾回传 `state=exited`、`exit=0`、`RESULT.TXT status=ok`，`DEBUG.LOG` 为 `30 YUV420P frames matched; decoder allocation peak 7367633 bytes`。两轮解码/清理通过，回调内存峰值与开发机一致。
- 仍未完成生产浏览器集成、AAC PCM 解码、音视频输出、暂停/退出生命周期、HTTP 媒体或 P3 性能；媒体总预算尚未与浏览器常驻内存合并核算，也未覆盖畸形 NAL 的解码器失败路径。后续继续推进 AAC 对拍和播放器集成，同时按陌生网页扩展 HTML/CSS/限定 JS，并用同样本监测耗时及固定内存上限。

## 2026-12-06 · AVC 通用 C 构建入口与持续迭代目标

- 修正 `third_party/libavc/sources.txt` 中 52 条重复的 `common/`、`decoder/` 路径前缀，所有清单源码现在均能在 vendored 目录内解析。
- 新增 `tools/build_libavc_generic.ps1`，以 `-m32 -march=i686 -mno-sse -mno-sse2 -mno-mmx` 编译通用 C 版本，并在替换归档前检查归档对象为 PE-i386 且反汇编未引用 MMX/SSE 寄存器。脚本当前已构建 52 个对象；静态库 630,188 B。源码包含 GNU `asm("nop")`，所以构建使用 `gnu99` 方言；`-mno-*` 仍关闭 SIMD 代码生成。
- 这是解码器源码的可复现构建基础；H.264 逐帧对拍及一份固定样本的 Win98 SE 来宾验收见本文件最新记录，但仍不是生产浏览器适配或播放闭环。
- 本条最初误记工具链缺失，后经复核已更正：可用工具链在 `C:\mingw32\mingw32\bin`。随后 `tests/check_fmp4_demux.ps1` 在 i686 工具链下签名构建并通过，输出 `media file: 5 fragments, 30 AVC and 109 AAC samples match reference` 与 `fMP4 init/fragment/media queue/session tests passed`。测试 EXE 为 178,936 B，SHA-256 `49E157DF47C18DF9363ED2676A627DD10E33B7E10296EC98C2CFF5DBDD3AE0F4`，签名有效。之前 x86_64 MinGW 缺 32 位 Windows CRT 的失败是错误工具链尝试，不代表项目测试失败。
- 长期开发目标进一步明确为滚动验收：每个批次通过后继续选取未针对实现的不同类型陌生网页，按问题扩展通用 HTML/CSS/限定 JavaScript；每轮以相同环境和样本对照性能、内存及固定资源上限。无法测得的数据标为未知，不能用扩大缓存规避性能回归。P3 实测仍单独后置。
- 本阶段初次完成了开发机上的库构建与既有压缩样本回归；H.264 对拍见本文件最新记录。本条不代表主线完成。

## 2026-12-06 · 本地 fMP4 文件输入与压缩样本对拍

- `src/media_file.c/.h` 从可定位的本地二进制文件读取初始化 `moov`，随后每次最多读取一组 `moof` + `mdat` 交给双轨会话。配置数据保留在独立初始化缓冲内。读取端复用 ISO BMFF 盒头校验，解复用支持文件中的绝对 `tfhd` 基址和 `default-base-is-moof`。交给队列的样本偏移仍相对于分片缓冲，越界和截断均拒绝。
- 单次读取的上限为 256 KiB 初始化区、1 MiB 分片区和 1024 个样本描述符，由调用方按需提供。已读取但暂时放不下的分片保留在原缓冲，消费后重试无需重新读盘或解析；清空队列也放不下的分片报超限。等待和失败均不提交半个分片。当前采用可定位的约 2 GiB 本地文件上限，工作线程同步调用，未接入网络或浏览器界面。
- 可复现样本 `tests/fixtures/media-colorbars.mp4` 由色条和正弦波生成。开发机与 Win98 自检均通过实际文件入口检查 5 个分片的 30 个 AVC、109 个 AAC 样本。逐轨确认连续 DTS、该片的 PTS、总字节数与 FFprobe 包范围导出的压缩数据摘要；测试也覆盖消费后重试、永久超限、分片缓冲超限、截断、EOF 与配置字节保持。样本实际使用 2 KiB 初始化区、4 KiB 分片区、64 个解复用描述符和 1 MiB 队列字节池。
- `tests/check_fmp4_demux.ps1`、`tests/check_isobmff.ps1` 和各媒体源文件 i686 GCC `-fanalyzer` 通过。粉绿 Win98/MMX AutoDebug 签名有效，大小 4,961,024 B，SHA-256 `BE64BA1094D034330A5F3B69FD0F6D430CB5527696B966786AD78C17FBD86B8D`。Win98 SE 自主调试任务 `c7fc4492c47ba6f3009863cdb1db2acd` 回传 `exit=0`、`status=ok`，日志为 `media local file matched reference: 5 fragments, 30 AVC, 109 AAC`。
- 下一段接入 AVC/AAC 解码器，用文件队列输出做画面和 PCM 对拍，再接音画输出及播放生命周期。本轮没有运行解码或播放，没有测试网络媒体、B 站或 P3 实机性能。

## 2026-12-06 · 双轨媒体缓冲会话

- `src/media_session.c/.h` 将 fMP4 解复用器交出的 AVC/AAC-LC 样本接入两条压缩样本队列。调用方固定提供合计 1 MiB 或预先选定的 2 MiB 压缩字节池和描述符，分区总量必须与池容量一致。回归使用 1 MiB，音频 256 KiB、视频 768 KiB。分区与水位为初始配置，尚无实机调参数据。
- 一个交错 fragment 先在同一遍中校验双轨范围和 DTS 连续性，再检查两轨各自的容量和媒体时长，全部通过后顺序复制一次压缩数据。满载或异常时两轨均不推进。没有堆分配或额外的逐样本中间数组，保留环尾样本的双段读取。
- 起播要求两轨各缓冲约 1 秒，短片 EOF 要求两轨都有样本。播放中任一轨低于 0.5 秒触发补给，到 3 秒、配置的更短时长上限、80% 字节水位或描述符用尽时暂停读入。起播前遇到水位阻塞会显式返回状态，供播放器决定调整策略或终止。本轮回归验证解析器输出到队列的真实字节和时间戳、0.5–1 秒继续蓄水、短片/空输入 EOF、混合批次满载不半提交及消费后重试。
- 现代 Windows 上，签名 `tests/check_fmp4_demux.ps1`、`tests/check_isobmff.ps1` 和 i686 GCC `-fanalyzer` 通过。粉绿 Win98/MMX AutoDebug EXE 为 4,933,216 B，Authenticode 有效，SHA-256 `9A32570380C92324368560407971CD7D878A7B2B9EF8E2A328E3D52205346DE8`。Win98 SE 自主调试任务 `d627633fa3086ddd406a6d25496881c5` 回传 `exit=0`、`status=ok`，日志包含 `media dual-track buffering self-test passed`。
- 目前只有合成 fMP4 测试入口。文件/网络读取循环、超限分片的播放策略、解码、音画输出和暂停退出仍待接入。来宾回归证明组件行为，尚无播放、帧率或实机内存峰值证据。
- `ARCHITECTURE-NEXT.md` 增补首轮验收后的持续兼容迭代。每轮用陌生页发现缺口，扩展通用 HTML/CSS/受限 JavaScript，并按改动检查首屏、交互耗时、峰值内存及资源上限。Win98 SE 负责功能验收，P3 实机性能后置。

## 2026-12-06 · 有界逐轨压缩样本队列

- 新增 `src/media_queue.c/.h`：每条音视频轨道各建实例，字节环、样本描述符均由调用方固定预分配；队列不调用堆分配。入队批次先完整校验轨道、timescale、源偏移、DTS 连续性、描述符容量、字节水位和缓存时长，再一次性复制提交，失败不留下半批状态。跨 fragment 的连续 `tfdt` 由队列持久的 expected DTS 校验，gap/overlap 返回 discontinuity，seek/换源通过 reset 清除。
- 出队 peek 返回最多两段只读环缓冲视图，避免因环尾回绕强制拼接；consume/peek 为 O(1)，入队为 O(样本数 + 实际复制字节数)。提供 pending bytes 与连续媒体时长查询，时长比较不使用浮点，按样本轨道 timescale 计算。每队列有独立字节/媒体时长/描述符上限；`tb_media_queue_init_pair` 可将一个调用方字节池按两轨配置顺序切分，并要求两段容量之和恰等于 pool 容量，避免队列实际存储超出会话预算。
- `tests/test_fmp4_demux.c` 同时回归队列：数据环回绕与双段读取、字节上限、15 ms 时长边界、描述符满载、错误轨道、DTS 断续、无效源偏移的批次原子失败、reset 和 waterline。`tests/check_fmp4_demux.ps1`、`tests/check_isobmff.ps1`、i686 GCC `-fanalyzer` 通过。
- 签名 Win98/MMX AutoDebug 构建 4,922,608 B，SHA-256 `DF3BD9D4C91E617A4E5847FA80E666A5C233108603FDA39EA8CA10DE7FBBF95C`，签名有效。Win98 SE 任务 `2ee12c10c04eef91f8905c9348d5ae17` 回传 `exit=0`、`status=ok`，调试日志为 `fmp4 init and fragment self-test passed`；该构建的 `tb_test_fmp4_demux` 内含队列回归，故返回成功同时表示队列测试通过。空闲磁盘 2047 MiB。
- 性能边界：队列容量来自调用方持有的固定数组；本组件本身保证每轨字节数和持续时长，不分配内存。两轨共享池分区 helper 已完成，但真实 playback session 尚未按设计选择并创建 1 MiB/可选 2 MiB 固定池，也未接入网络生产者、解码器或反压调度；没有 PIII 耗时/内存峰值，也没有播放行为证据。下一步建立 session 级策略并接入解复用/解码前端，再完成可授权样片对拍。陌生网页 HTML/CSS/受限 JS 的长期扩展仍持续进行。

## 2026-12-06 · 多轨样本按统一 DTS 顺序合并

- `TbFmp4Sample` 现在携带源轨 `timescale`；fragment 解析结束后将多条 `traf` 收集的样本按精确 DTS 升序排序，保留原始 DTS/PTS/duration ticks。时间比较拆为整秒与余数，再对余数和另一轨 timescale 做 64 位乘法；不做浮点换算，也不引入 1024 项临时数组。排序为原地 heapsort，固定最多 1024 样本，复杂度 O(n log n)。同一 DTS 用 track ID 确定性打破平局。
- 回归构造 video 90 kHz 和 audio 44.1 kHz 两轨，故意将 video `traf` 放前；audio DTS=489/44100 秒、video DTS=1000/90000 秒，两者若截成整数毫秒都会落到 11 ms，但音频精确更早。测试确认输出 audio、video、video 顺序、每条 timescale 和 mdat 样本偏移；额外构造 timescale=0 的调用方轨道表，确认解析失败并清空输出计数，避免排序除零。
- `tests/check_fmp4_demux.ps1`、`tests/check_isobmff.ps1`、i686 GCC `-fanalyzer` 通过。签名 Win98/MMX AutoDebug EXE 为 4,910,648 B，SHA-256 `C2752A147FE449B409C6749C92FD2944E30ED342D47C02B214CCAB232CCD321B`，签名有效。Win98 SE 最终回归任务 `fddf069b7c8ca38abf9734e3ab832c6d` 回传 `exit=0`、`status=ok`，日志含 `fmp4 init and fragment self-test passed`，空闲磁盘 2047 MiB。
- 截至本条目对应阶段，尚未实现跨 fragment decode-time 连续性和压缩样本队列；这些随后由最新队列条目补齐。解码或播放仍未实现，尚无 PIII 计时/内存峰值。

## 2026-12-06 · AAC-LC 初始化配置与双轨识别

- 扩展 `TbFmp4Track`，在 fMP4 init 段中识别 `mp4a`/`esds`，有界解析 ES、DecoderConfig 与 AudioSpecificConfig；当前仅接受 AAC-LC、单/双声道、8–96 kHz，并核对 ASC 与 AudioSampleEntry 的采样率/声道一致。ASC 保留为 init 缓冲中的偏移/长度，不分配或复制。AVC 的 `avcC` 配置引用保持原行为。
- 扩充 `tests/test_fmp4_demux.c` 合成样本为 AVC + AAC 双轨，覆盖 AAC-LC 44.1 kHz 双声道、音轨 trex 默认值，以及非 LC 对象、保留频率索引、超出声道数、SampleEntry 不匹配、描述符长度越界和截断。
- `tests/check_fmp4_demux.ps1`、`tests/check_isobmff.ps1`、i686 GCC `-fanalyzer` 均通过；签名 Win98/MMX AutoDebug 构建为 4,900,344 B，SHA-256 `7B176A3309475F585578A07060D113DCA52617EF86F9A7DF97A2537295C9EC3F`，签名有效。
- Win98 SE 自主调试任务 `532261e7a2aa43c706da93a29bbf15d4` 回传 `exit=0`、`status=ok`，日志明确包含 `fmp4 init and fragment self-test passed`；报告空闲磁盘 2047 MiB。来宾运行的是包含 AAC 新逻辑的最终构建。
- 性能/范围：解析只在 init 阶段执行，轨道固定上限 8、ASC 上限 64 B、无堆分配；没有 PIII 计时或峰值内存数据。此项仅证明容器初始化配置提取与输入边界，不证明解码或播放。跨轨 DTS 顺序和逐轨有界队列已在后续条目完成；共享会话预算、解码器和授权短片对拍仍待实现。陌生网页解析扩展继续作为并行长期主线。

## 2026-12-06 · AVC 解码配置引用

- 扩展 `TbFmp4Track` 并解析 `avc1/avc3` 视频样本入口：读取显示尺寸、定位 `avcC`，核验配置版本、保留位、NAL 长度字段、SPS/PPS 数量与逐项长度/NAL 类型。配置最多 64 KiB，记录原 init 段偏移和长度，不复制配置或分配堆内存；解码器使用期间须保留 init 段缓冲。
- 明确兼容边界：当前接受 SPS/PPS 基本数组；含 High Profile 扩展尾字段的 avcC 暂拒绝。此步不解析 SPS 的真实裁剪尺寸、profile/level/DPB 限制，不是解码前准入。AAC 配置提取在本文件后续同日最新条目完成。
- 合成测试覆盖 640×360、4 字节 NAL 长度字段、SPS/PPS 边界及错误配置版本。签名 i686 `tests/check_fmp4_demux.ps1`、box 游标回归和 `-fanalyzer` 通过；AutoDebug 生命周期回归通过。
- Win98 SE 来宾使用签名 `TimeBridge-Interactive-PinkGreen-Win98-MMX-Fmp4Demux-AutoDebug.exe`（4,891,392 B，SHA-256 `E35B5149AA8F8434924E1BF439A130DD791E8D152ECA28BD5C0E043842E44F4C`）实际执行，任务 `e6d984dde01f5796196e566cf4f06741` 回传 `exit=0` / `status=ok`，日志包含 `fmp4 init and fragment self-test passed`；报告空闲磁盘 2047 MiB。这是 parser self-test 证据，不是视频解码或播放证据。
- 性能边界：参数集解析仅在 init 处理时线性扫描，配置字节上限 64 KiB，轨道配置引用不产生额外缓冲；没有 PIII 计时结果。下一步优先提取 AAC-LC AudioSpecificConfig 并完成双轨时间戳合并，然后接入可复现 AVC/AAC 解码构建和短片对拍。

## 2026-12-06 · fMP4 init/fragment 解复用第一切片

- 新增 `src/fmp4_demux.c/.h`：不分配内存，将单个 init 段解析为最多 8 条轨道的 ID、handler、codec fourcc、timescale 与 `trex` 默认时长/大小/flags；解析单个 fragment，输出调用方缓冲区中的样本偏移、大小、DTS/PTS、时长和 flags。
- 边界与性能约束：最多 16 个 mdat、1024 个样本；只处理 32 位可寻址输入、moof-relative/default-base-is-moof 或显式 32 位基址、带显式数据偏移的首个 trun，以及已声明字段集合。未知 flag、缺少基址/时间戳/样本默认值、算术溢出、样本越出 mdat、容量不足和截断均拒绝。堆分配为 0；解析扫描按 box 数与样本数线性增长，使用固定小型栈数组。
- 新增 `tests/test_fmp4_demux.c` 和签名 i686 回归入口 `tests/check_fmp4_demux.ps1`。合成 init+fragment 核验 AVC 轨元信息、trex 默认值、两个样本边界和时间戳重排偏移，并覆盖输出容量不足、越界数据偏移及截断输入。
- 验证：i686 MinGW 目标参数 `-march=i686 -mno-sse -mno-sse2 -mno-mmx -Wall -Wextra -Werror -pedantic` 编译通过；`-fanalyzer` 通过；`tests/check_fmp4_demux.ps1` 构建、签名和运行通过；原 `tests/check_isobmff.ps1` 回归通过。AutoDebug opt-out/脚本错误回归 `tests/auto_debug_script_validation.py` 通过。
- **Win98 SE 来宾**：最终签名构建 `TimeBridge-Interactive-PinkGreen-Win98-MMX-Fmp4Demux-AutoDebug.exe`，4,889,856 B，SHA-256 `E38CB4B1C4651D267684DD85C1D7DA0A93A3D1BD7BD29A0AEE37177583B7AEB3`。自主执行任务 `04d983d9f54e4dec15dba4a947292333` 回传 `exit=0`、`RESULT.TXT status=ok`、`DEBUG.LOG: fmp4 init and fragment self-test passed`，Win98 报告空闲磁盘 2047 MiB。该证据证明最终合成解析回归代码在来宾中实际执行；不证明 H.264/AAC 解码、播放、内存峰值或 PIII 性能。
- 这只是可验证的样本边界切片，不是完整解复用器：尚未读取 AVC/AAC 配置记录、处理隐式基址/分片衔接、确认跨音视频轨时间轴与队列预算，也没有接入解码器、音频输出或 UI。libavc/libxaac 仍是临时目录候选，尚未 vendoring。继续浏览器陌生页面能力扩展仍是并行主线；P3 实测后置。

## 2026-12-06 · Win98 回归与视频容器基础

- **长期迭代约定**：即使当前明确目标全部验收完成，也继续用未针对其编写站点规则的陌生网页发现解析/排版缺口，逐批扩展通用 HTML、CSS 与受限 JavaScript 能力。每批同时记录正确性、耗时/内存或固定资源上限和 Win98 SE 功能验收；完成一批后继续选取下一批样本，不把阶段完成等同于项目停止或完整现代浏览器兼容。
- `AGENTS.md` 新增明确的完成边界：Win98 SE 虚拟机作为当前功能验收环境，P3 实测后置；首轮范围完成后继续扩展陌生网页和 HTML/CSS/JS 子集，并要求每批保留性能与内存预算回归。视频播放列为正式阶段，不把“完整现代浏览器”或“B 站必然可播”作为承诺。
- 视频实现从 ISO BMFF 盒结构开始：新增 `src/isobmff.c` / `src/isobmff.h`，提供无分配的有界游标，覆盖普通与扩展长度、UUID、size=0、嵌套区间、截断/越界、超 32 位大小拒绝和每游标 4096 个 box 上限。它尚不是 fMP4 解复用器，不提取轨道/样本，也不包含 H.264/AAC 解码或播放。
- **解码器可行性初筛（临时目录构建，未集成）**：Ittiam `libavc` commit `4688f435f8760c7817a97cf000c22e514e97f782` 经临时通用 C 构建和 Win32 单线程线程适配，得到 630,056 B 静态库、539,340 B 解码测试程序。50 帧 160×120 H.264 Baseline 样片正常解码；其 UV 交错输出与 FFmpeg 参考逐字节一致。测试程序只导入 `KERNEL32.dll` / `msvcrt.dll`，反汇编未发现 XMM/YMM/ZMM 指令。适配版源码还不在项目内，Win98 来宾验收未做。
- AAC 候选 Ittiam `libxaac` commit `2fbadd57bca46693b7a077bcf1513131106d960c` 以 i686 MinGW、`-march=i686 -mno-sse -mno-sse2 -mno-mmx` 构建成功；decoder 静态库 3,024,426 B。Win32 解码工具只导入 `KERNEL32.dll` / `msvcrt.dll`，反汇编未发现 XMM/YMM/ZMM 指令。3 秒、44.1 kHz AAC-LC 样片输出 134,144 个单声道样本，与 FFmpeg 参考等长；PCM RMS 差 0.66、最大绝对差 14。该结果证明桌面样片解码链路，不证明 Win98 运行、动态内存峰值或 PIII 实时性能。
- 其他候选淘汰记录：`edge264` commit `c2b1eb8798091a8ab13b26d9fe24ffc490f7a36d` 在目标 GCC 禁 SSE 配置下因其 128-bit SIMD 后端缺失而不能编译；FAAD2 当前兼容仓库仅为迁移说明，历史 FAAD2 源码标明 GPL-only，暂不作为 AAC 首选。初步优先组合是 `libavc` 通用 C + `libxaac`，还需纳入项目的可复现构建、裁剪/内存审计、长样本对拍和 Win98 来宾测试后才能定案。
- `tests/check_isobmff.ps1` 使用项目 i686 MinGW 参数构建、签名并运行单元测试；通过。`-fanalyzer` 编译通过。系统 x64 GCC 没有 ASan/UBSan 运行库，本轮 sanitizer 未能执行。
- 同一测试已接入 `Smoke` / `Win98Smoke`。粉绿 Win98Smoke 在现代 Windows 自检结果为 `0`；带 AutoDebug 标记的相同构建经 Win98 执行端送入当前 Win98 SE VMware 来宾，执行结果 `exit=0`，来宾 EXE 与构建 EXE SHA-256 均为 `8B5DFF233625D8598932BA289A55CF3105B73308A4A4A43386E87FEFC9FD0953`。这是容器边界回归的来宾证据，不是播放器验收。
- 自主调试来宾证据复核：本地 HTML 图片样张任务 `exit=0`、脚本到第 15 行、两张截图；Win98 版本诊断报告 Windows 98 4.10，空闲磁盘 2047 MiB。公网 GitHub 任务虽退出码为 `0`，但多份 CSS 请求耗尽等待预算/响应不完整，README 图片请求失败（开发机 DNS 为 `0.0.0.0`）；因此不能据此判定 GitHub 布局和图片通过。P3 尚未部署，性能验收后置。
- 下一步将 AVC/AAC 初筛候选变成项目内可复现的静态构建和自动对拍测试，再实现 init + fMP4 的样本提取及本机有声播放闭环；同时继续浏览器主线的通用 CSS/未知页面回归。本次初筛和 box 游标均不代表已实现视频播放。

## 2026-12-05 · Win98 自主调试

- 已接入开发版的 `[Debug] auto_develop=true` 和本地 `test.tbs`。脚本复用导航、滚动和后退入口，由 UI 定时器推进。`LOG` 和 `SHOT` 按检查点生成日志和 24 位客户区 BMP。
- 已构建并签名粉绿 Win98/MMX Reader 调试版和 `tbagent.exe`。执行器负责领取已认证的任务、校验下载、运行、生成 CAB 和重传。服务端验签后排队，验证回传并解包。任务状态、磁盘余量、退出日志和取消已接入；空闲执行器可通过 HMAC 轮询并执行无参数的 `STATUS`、`DISK`、`VERSION` 诊断动作。
- **现代 Windows**：`tests/auto_debug_window.py` 通过签名构建分发、错误摘要与损坏 CAB 拒收、CAB 读取与解包、同一结果重复确认。两张 1024×768 BMP 验证了首屏图片像素和章节跳转后的画面差异。产物见 `build/auto-debug-test`。
- `tests/auto_debug_script_validation.py` 验证 `auto_develop=false` 不生成调试输出；启用调试但脚本有未知命令时，回传结果准确报告 `script_invalid` 和原始第 2 行。
- [Win98 执行端操作说明](win32/README.md#win98-自主调试执行端)补上登记、启动服务、排队 GitHub 样例、查询任务、固定诊断、取消与恢复限制；新增 `tests/auto-debug/github-smoke.tbs`。`status` 可读取已回传的 `DEBUG.LOG`。任意远程命令不在支持范围内。
- 上传链路新增半截请求断线回归：服务端不发布未收完整的 CAB；同一测试进一步验证完整重传后正常验签、解包与确认。客户端断开时服务端静默收尾，不再打印处理线程异常。
- `tests/auto_debug_diagnostic.py` 驱动签名 WinINet 执行器真实完成三种诊断请求，验证 HMAC 认证回传、服务端结果留存和单条待处理动作。`tests/auto_debug_cancel.py` 在活动页面等待慢 HTTP 响应时发起取消，验证浏览器关闭、取消状态写入并回传 CAB。
- VMware 看门狗新增跨任务持久冷却；`tests/auto_debug_watchdog.py` 以模拟 `vmrun` 验证只对登记路径复位一次，后续任务在冷却期内不再次复位。未对正在运行的真实 Win98 虚拟机触发复位。
- **Win98 来宾**：已制作包含最新签名执行器、私有 INI、自动启动安装和卸载脚本的 `build/auto-debug-vm-acceptance/TBDEBUG-AUTO.iso`；校验 ISO 文件清单及执行器 SHA-256 与签名构建一致。用户曾停止 VMware 界面操作；该介质尚未挂载/安装，尚无来宾诊断响应或 CAB 回传证据。
- 为来宾首轮验收已启动 NAT 私网服务 `192.168.64.1:8089` 和本地 HTML 夹具 `:8091`，并通过 HTTP 实测分别得到认证端拒绝未认证请求及夹具页面 200。当前队列只有一个针对本地夹具的已签名浏览器任务；没有启用 VMware 自动重置。Win98 安装/卸载脚本已统一为 CRLF，并重建 ISO，复核 7 个目录项和嵌入执行器 SHA-256。
- **P3 实机**：尚未部署。真实 GitHub 的头像、About 栏与 README 图片、异常退出与续传、来宾恢复和实机耗时仍待验收。

## 2026-11-30 · 仓库头像与 README 实图复测

- 来宾反馈：头像已有像素但居中独占一行，README 只见替代文字，About 样式不正确。小图（两轴均不超过 32 px）在默认正文流中改为贴文字起点；这不是行内图文混排。
- 开发机通过 curl 沿原站 302 取得 65,218 字节、1272×791 的 PNG。`tests/repository_columns_replay.py` 的 `images` 模式在已保存的 HTML/CSS 上从测试源提供原图和头像（本地文件 `build/bitlxc-{avatar,readme}-sample.png`）；两图各请求一次，19 份 CSS 齐全时 About 在右侧，滚到 README 验证实际青色像素。不覆盖来宾 HTTPS 跳转链或公网样式延迟。
- 本轮 TimeBridge 桌面原站坐标测试 45 秒内未取得验收结果。Diagnostic 版 `tb_startup.log` 新增 CSS 文件名、等待预算和 IMG 请求/解码结果，不记录 URL 查询串。来宾直连与侧栏仍待复测。

## 2026-11-30 · 仓库页公网差异和跨源图片

- 正文 img 在解析目标地址后检查该地址的文档策略，不再先决地拒绝不同源的 HTTPS 图片。跨源直取仅作显示，不带凭据、验证器，不写资源盘缓存，不跟随后续跳转。两套签名版通过双 TLS 源测试的 GET 数与像素检查，以及保存仓库页 19 份样式回放。
- 慢网络可以在 `[Prerender]` 配置 `CssWaitSeconds=20`，有效范围 8–30 秒，缺省仍是 8 秒。它只调节 CSS 网络等待，不补缺失的布局能力。本轮开发机 DNS 将 `raw.githubusercontent.com` 解析为 `0.0.0.0`。原站 README 原图和 Win98 来宾公网重复列、侧栏仍未验收。

## 2026-11-30 · 文件表头与仓库按钮

- `thead > tr` 使用至少 16 px 的阅读字号，列宽测量和行布局使用相同尺寸。按钮式链接使用原有目标和内边距命中；缺少可绘制样式时使用主题底色与细框。普通文件链接保留下划线。没有新增 JavaScript 行为或 SVG 图标。
- 两套签名 Win98 Reader 已在现代 Windows 回放保存页：三个操作并排，三列表头完整，文件列表与 About 仍分栏。Win98 来宾复测另计。

## 2026-11-30 · 仓库页首与文字对比度

- 本机预排版沿用文档预扫描收集 body 中的外链样式；复用原 CSS 来源检查、去重和预算。保存页从 14 份增加到 19 份，每份只请求一次。原站用于隐藏 `Navigation Menu` 的组件样式得以生效。导航中的有序列表可按横向 Flex 或明确的面包屑语义展示，不改变链接目标。
- 绘制字形和下划线时按实际绘制的阅读底色、按钮底色或代码底色做整数亮度差检查。双主题签名 Win98 Reader 在现代 Windows 通过仓库回放、浅底白字和深色按钮像素检查；文件行 x=6，About x=634，README 九行表格保留。截图在 `output/repository-header-{gray,pink}.png`。不等于复刻原站完整交互或完成 Win98 来宾复测。

## 2026-11-30 · 仓库 README 双列表格与导航

- 保存页中的“核心亮点”是 HTML 表格；开发机回放测得自然宽 675 px，保留 About 后可用 628 px。简单双列表格在第一列能放下、第二列仍有空间时，允许第二列续行并保留列线、外框和交替行底色。多列或复杂合并单元格不使用此换行路径。
- 仓库导航和 Notifications / Fork / Star 操作组改为可换行的行内阅读布局。不改链接目标。现代 Windows 上两套签名 Win98/MMX 构建回放原 HTML 与 14 份样式表，九行均保留分列，文件列表与 About 仍并排。全局登录菜单还不是原站外观，Win98 来宾视觉验收另计。

## 2026-11-30 · Win98 阅读字体复测

- 用户截图反馈：仓库文件和 About 已分栏；星光可见，但其他符号仍有问号。保存页源文中，两个标题的前缀分别是 U+1F9E9 拼图和 U+1F9E0 大脑。
- CP936 静态阅读路径现在直接从 UTF-8 识别内置符号，再以一个 BMP 私用字符交给系统转码。正文发布、表格和 Flex 测宽共用入口；不改原始链接。没有增加字体体积或改动双栏算法。
- 新增 `demo/folio/reader-emoji.html`，含标题、八个表格图标、带变体选择符的齿轮、真实问号和链接。签名双主题已重新构建；Win98 最终像素待复测。

## 2026-11-30 · 单色符号字体和仓库原站双栏

- 双主题 `Win98-MMX-Reader` 签名测试版嵌入 TimeBridge Reader，保留原有 Noto Sans SC 字形，新增 1,395 个单字符映射。仓库保存页的 14 种补充平面符号均有非空轮廓。中文 CP936 的静态正文用私用码显示这些符号，链接目标仍使用源文。复杂组合及复制到程序外的原始 emoji 还原未实现。Win98 来宾可见字形待验收。
- 仅 CSS 请求协商 gzip；压缩体和展开体分别限长，使用内置 zlib，不改变 CSP/CORS。现代 Windows 上签名灰蓝版直连 `Bitlxc/TimeBridge-AI`：文件行 (6,615)，About (634,567)，只有一个 About，文件行 `build` 不重复。粉绿版 14 份 gzip CSS 受控回放也得到相同坐标。未验证所有 GitHub 页面或 Win98 来宾公网；没有更改图片策略或增加域名样式规则。

## 2026-11-30 · 仓库样式缺失对照与外链 CSS 计时

- 保存的 Bitlxc 仓库 HTML、14 份适用样式，使用本地 HTTP 提供原文，由签名 Win98/MMX 程序本机排版。两主题在现代 Windows 窗口中读到文件行 `(6,615)`，About `(634,567)`，`build` 只出现一次，行内有两个制表分隔。坐标查询使用 UTF-16 代码单元索引，排除正文 emoji 造成的偏移。
- 灰蓝版对照：仅使 `primer-react-css` 请求返回 503，两者变为 `(6,597)`、`(6,3872)`；仅拒绝 `code-5fc…css`，About 仍在右侧，但出现 `build | build`。可选回归入口 `tests/repository_columns_replay.py`，需要本地 `build/bitlxc-repro.html` 和 `build/bitlxc-css`。这证明缺少不同样式能分别重现两个症状，不能证明 Win98 原站请求实际失败在哪一步。
- 修正每导航共享的 8 秒 CSS 取资源预算：累计各次取资源调用的耗时，不再把请求之间的本机 CSS 清理和解析时间计入。未放宽字节上限、CSP 或 CORS，未增加站点规则。签名双主题跨源 HTTPS 窗口回归通过；Win98 原站、真实低速 CPU 上的收益及 README 图片仍待单独验收。

## 2026-11-30 · GitHub 原图连接与侧栏回放

- Win98 网络传输最多尝试系统解析出的四个不同 IPv4，依次打开新套接字，共用原连接截止时间。异步连接以 SO_ERROR 取结果。桌面运行新版直连同一张 raw.githubusercontent.com 图片，实得 `0.0.0.0:443, WSA 10049, address 1/1`，没有备用地址；未取得原图。未改 hosts、DNS 或站点规则。
- 双主题签名发行件通过 `tests/cross_origin_css_window.py`（双 HTTPS 源、受策略允许/禁止的图片跳转、GET 与像素）。未模拟多地址的首地址失败后第二地址成功，不能替代 Win98 原站验收。
- `tests/check_article.ps1` 对保存的原 HTML 和样式表做可选离线回放。1024 px 时读入 14 份 CSS、1,712,563 字节，README 图片有标记，记录 19 组候选布局、59 条布局带，无溢出。About 在第 8 组第二个子盒 57 下；已有候选并不证明成功发布左右栏。接下来应比对该组及其外层通栏的最终坐标。

## 2026-11-30 · 跨页后退不再依赖原站重连

- 旧路径只记 URL 和滚动位置，跨页返回会重新下载。现在整个进程最多保留两个近期静态 HTML / Markdown 阅读副本，按访问记录而非 URL 命中。保存本机解析结果、盒与表格几何和已解码的小图；不写磁盘，不缓存运行中的 JS、搜索表单或实时页面包。请求明确 `no-store` 时不保存。刷新和地址栏重新提交均发起新导航。
- 两套签名 Win98/MMX 发行件在现代 Windows 的 `tests/history_article_window.py` 中验证：从页尾进入下一页，原站改为 503 后返回不增加原页 GET，文字、第一可见位置与链接坐标一致，链接仍能打开；显式刷新和 no-store 页面后退确实收到了 503。`tests/table_adaptive_width_window.py` 覆盖图表页面返回。Win98 来宾 GitHub 原站及 PIII 耗时尚未复测。

## 2026-11-30 · GitHub 文件行与 README 图片复查

- `Bitlxc/TimeBridge-AI` 的原始文件行包含大小屏各一个名称，以及两个只有 U+00A0 的提交栏占位。普通 HTML 阅读路径将字面及数值实体的不换行空格按已有 `&nbsp;` 的空格回退处理，保留真正的问号。新版现代 Windows 直连的文件行已经没有替代问号，仍有 `build | build`；未取得的提交信息没有补造。
- README 的 PNG 从同源 `/raw/` 经 302 转到 `raw.githubusercontent.com`。正文现在允许一次 HTTPS 图片跳转，按文档策略检查目标，识别 HTTPS 默认端口的子域通配，不转发验证器，不存储跳转目标字节。两套签名发行件的双 HTTPS 源回归检查了允许和拒绝分支的实际 GET 与绘制像素；原站第二次导航等待超时，尚无原站图片像素或 Win98 来宾证据。
- 布局未验收：原站用 544 px 媒体条件控制文件名单元格，用外层嵌套 Flex 放置 About。下一次需追踪原样式是否下载并进入层叠、对应声明是否获胜，以及父盒在哪一级回退，不以重复链接去重代替响应式排版。

## 2026-11-30 · 普通正文的同源图片策略

- 过去只要 HTTP 响应带 CSP，普通文章就跳过所有图片。现在在图片准备阶段按 `img-src`、缺省时按 `default-src` 判断一次，多份策略取交集。脚本限制不变，图片取回前仍检查同源；meta CSP 仍保守回退。没有引入新的运行库，也没有扩大解码槽。
- 两套签名 Win98-MMX 发行件在现代 Windows 通过 11 个连续导航样张：同时断言服务器 GET 和正文特征色像素，并通过跨源 CSS 回归。[图片样张与测试](tests/image_policy_window.py)。复测可在开发机运行 `python tests/image_policy_window.py --bind <开发机网卡IP> --port 8084`，从来宾访问该端口的 `/allow` 和 `/deny`，仅前者应有玫红色图块。
- CDN 图片、多于四个图片位置、其他图像格式尚未由本批解决。本批未验证公网原站、Win98 SE 来宾或 PIII 实机性能。

## 2026-11-30 · Win98 SE 本机排版验收与公网盲测

- VMware Win98 SE 简体中文来宾正常弹出旧光盘并换入新版验收 ISO，启动粉绿 `TBPG98.EXE`。其 SHA-256 `95249711B46597361094ADECDAAC189538843DB5C64FBF651673699ABE06AAE9` 与签名发行件一致。灰蓝版同批签名发行，来宾截图来自粉绿版。[验收 ISO](build/timebridge-win98-acceptance.iso)
- 本机裁剪样张显示预期七行。有效圆形声明覆盖空裁剪后，文字与链接可用。点击打开目标页，后退恢复原排版。[来宾截图](output/css-clipped-back-win98-pinkgreen.png)
- XZ 的保存 HTML 和 14 份 CSS 由本地 HTTP 原样提供，Win98 自身完成级联与排版。文件区在左，`About` 在右，文件表保留三列。点击 `.github/workflows` 再后退，同一批文件行回到原可见位置。截图区域仍有像素差异。[双栏](output/github-xz-columns-win98-pinkgreen.png) · [后退](output/github-xz-back-win98-pinkgreen.png)
- 冻结构建后在来宾直连陌生样本 `github.com/libexpat/libexpat`。HTTPS 正文可读，`About` 与文件区纵排，多个文件名重复，文件表回退为文本。公网陌生页验收待通过。来宾长页首屏与后台续排、PIII 实机计时也待验证。[原站侧栏](output/github-libexpat-win98-origin-about.png) · [原站文件区](output/github-libexpat-win98-origin-files.png)

## 2026-11-30 · 本机 CSS 空裁剪与级联覆盖

- 本机 CSS 识别可确定为空的 `clip-path: rect()`、整百分比 `inset()` 及绝对或固定定位元素的旧式 `clip: rect()`。空裁剪子树不会登记正文、链接和图片，后续兄弟选择器仍能匹配。判定在导航预排版时完成，使用四个整数边界和已有级联结果，滚动时复用发布结果。
- 可识别的几何参考盒和默认中心圆形、椭圆参与级联。有效的较高优先级形状覆盖空裁剪时保留内容，交给现有阅读布局。无效声明保留原级联结果。曲线、局部裁剪实际绘制及更多形状语法待支持。[样张](demo/folio/sample/css-clipped-content.html) · [窗口回归](tests/css_clipped_content_window.py)
- 文章单测通过。两套签名版在现代 Windows 通过裁剪、外链 CSS、可见行连续性、图片请求、链接点击、后退、分栏表格及独立 Flex 行回归。首屏续排测试分别确认首批发布 27 行、进度像素变化、ETA、取消、远端锚点、页尾和缓存失效。[裁剪窗口截图](output/css-clipped-content-desktop.png) · [首屏测试](tests/first_screen_window.py)
- XZ 保存响应重放 14 份 CSS。辅助标题移出可见流，文件区和 About 的横坐标为 6、634 px。文件表保留三列，前三行相隔 21 px，点击再后退恢复位置。现代 Windows 上新版直连 XZ 和 Zlib 均在约 15 秒时报告 TLS 握手超时。同机 curl 禁用代理后复测 XZ 也超时，使用系统当前代理配置时返回 HTTP 200，直连失败的具体原因待查。Win98 SE 公网陌生页验收与 Pentium III 实机计时待完成。[XZ 本机重放截图](output/github-xz-clipped-content-replay.png)
- Win98-MMX 双主题发行件及安装副本验签均为 `Valid`，同主题 SHA-256 一致。灰蓝 `0DAD1A231E017786162A3F3AEAC0BE775B2B8C7A9FB742C8ADCCAC36AC0BF487`，粉绿 `95249711B46597361094ADECDAAC189538843DB5C64FBF651673699ABE06AAE9`。验收 ISO 已更新，两个 8.3 文件名对应的载荷经逐字节比对。Win98 来宾的原光盘处于锁定状态，新版来宾结果待记。[验收 ISO](build/timebridge-win98-acceptance.iso)

## 2026-11-30 · 双栏页面按表格所需宽度选择内容区

- 本机工作线程在图片解码前统一测量表格。每组保存共享列停止点和所需宽度，选择内容区宽度和 UI 发布共用同一份测量。ANSI 版的 ASCII 单元格直接交给 GDI。测量暂存保留固定容量，新增列计划 5.5 KiB，尝试宽布局时最多暂存约 4.3 KiB 几何。滚动复用已发布坐标。
- 仅当已并排布局的表格在 608 px 阅读区内放不下时，才尝试现有 960 px 内容区。至少一张候选表格能放下，且已有并排布局及可用表格保留时，才接受更宽的几何。作者固定宽度、超宽和多行表格仍按实际容器使用已有回退。
- 双主题现代 Windows 窗口回归通过。通用样张的文件名、提交说明与日期逐列对齐，图按左栏宽度缩到 308 px，后退恢复布局。也覆盖固定最大宽度、单栏、窄栏已足够及已有表格、Flex/Grid、图片、外链 CSS、缓存、首屏续排和 ETA。[通用样张及回归](tests/table_adaptive_width_window.py) · [截图](output/table-adaptive-width-desktop.png)
- 本地重放 XZ 保存页及 14 份 CSS 后，文件区和 About 的横坐标为 6、634 px。330 px 文件表保留三列，前三个文件行仍相隔 21 px，点击再后退恢复坐标。提交说明和日期在保存响应中为空占位，通用样张测试了两列有内容时的对齐。[XZ 回放](output/github-xz-adaptive-table-replay.png)
- 粉绿发行版在现代 Windows 直连 XZ 和 Zlib 均得到同样的 628 px 栏距，正文约在 7.78 秒和 7.54 秒可读。以上耗时包含公网请求。Win98 SE 来宾和 Pentium III 实机验收待记录。[XZ 公网](output/github-xz-adaptive-table-origin-columns.png) · [Zlib 公网](output/github-zlib-adaptive-table-origin-columns.png)
- 两套 Win98-MMX 构建及本地安装副本验签为 `Valid`，各自 SHA-256 一致。灰蓝 `20C99A3D97316294CEDD5BD072F0F2B7D8B8CBC9D1A9D565F99165647B7902E9`，粉绿 `DE6C3D8BA17C477170B4AD71604633ED820FEE5DD3013FA3478BD51DBF5F96DC`。
- Win98 SE 来宾当前运行旧版。已生成包含上述签名 EXE 的验收 ISO（`build/timebridge-win98-acceptance.iso`）。VMware 发现来宾锁定原光盘，已取消强制更换并核对原介质设置。本轮来宾尚未启动新版。

## 2026-11-30 · 表格单元格块包装与 GitHub 双栏复验

- Win98 本机流式解析在同一单元格内出现后续内容时才提交块换行。表格行统一持有排版几何，包装层不再建立行中布局带。表头和正文按各自字号测宽并共用列停止点，连续同字号只选择一次 GDI 字体。
- 多行、跨行、嵌套及超宽表格仍可按文本阅读。HTML 行尾空列的 TAB 发布为空格，兼容普通空格和 UTF-8 NBSP。中间空列保留分隔，链接、选区和历史仍复用现有字符坐标。此轮只改本机预排版，使用固定解析栈中的少量状态。
- 文章单测和双主题现代 Windows 窗口回归通过。覆盖响应式隐藏、内嵌 Flex 包装、混合字号、空占位、真实多行、跨行拖选、点击、返回坐标，并复测跨列、可选结束标签、Markdown、Flex/Grid、外链 CSS、缓存、首屏续排与 ETA。[样张](demo/folio/sample/table-wrapped-cells.html) · [窗口测试](tests/table_wrapped_cells_window.py)
- 本地 HTTP 重放 GitHub/XZ 保存页及 14 份 CSS，文件区和 About 的起点为 `(6, 711)` 与 `(282, 603)`。前三个文件行相距 21 px，空占位竖线已消失，点击文件再后退能恢复行坐标。诊断测得表格需要 330 px，左栏只有 276 px，因此该表仍使用文本回退。源响应里的提交消息和日期是空占位。[回放截图](output/github-xz-table-rows-replay.png)
- 粉绿发行版在现代 Windows 本机模式直连 XZ 和 Zlib，均读到正文并形成双栏。XZ 约 8.32 秒，文件区 `(6, 711)`、About `(282, 603)`。Zlib 约 6.18 秒，文件区 `(6, 753)`、About `(282, 645)`。Win98 SE 来宾陌生页面验收和 Pentium III 真机性能仍待验证。[XZ 公网截图](output/github-xz-table-rows-origin-columns.png) · [Zlib 公网截图](output/github-zlib-table-rows-origin-columns.png)
- 双主题 Win98-MMX 构建及安装副本验签均为 `Valid`，各自 SHA-256 一致。灰蓝 `A8CD0EAA93757F0FA8FF6DE77EB434D0685CAF71D227C43DFE001FB5F67FDAFB`，粉绿 `3AB8322BD1F09AEE5312717EAE5E0E33E83A89DB581517DD9ABB3D42BB165CCF`。

## 2026-11-30 · 复用外链样式 TLS 连接，GitHub 公网分栏首验

- 粉绿诊断版直连 GitHub/XZ 时，前六份 CSS 用了 7.81 秒，第七份连接超过 8 秒共享预算后取消。决定文件区与侧栏布局的第十二份 CSS 没有发出请求。诊断构建现在记录每份样式的请求序号、耗时、大小和结果。
- 串行工作线程在单次导航内为匿名 HTTPS 样式请求复用一条同主机、同端口连接。HTTP/1.1 定长或分块响应完整结束后才保留连接，每份响应继续检查 CORS。关闭或失败后按需重连，导航完成后释放。共享等待上限仍为 8 秒。
- 粉绿诊断版再次公网直连时，14 份 CSS 在约 1.84 秒内全部到达，正文在约 3.66 秒可读。实际坐标为文件区 `(6, 711)`、`About` `(282, 603)`。截图中仍有文件表的空分隔与提交信息排版问题。[公网分栏截图](output/github-xz-css-keepalive-origin-columns.png)
- 灰蓝和粉绿发行版在现代 Windows 通过 HTTPS 回归。测试用远端口确认七份 CSS 共用同一连接，并覆盖分块复用、服务端关闭后重连、导航之间回收、拒绝的 CORS／CSP 分支和停滞超时。外链 CSS、资源缓存及首屏续排和 ETA 回归也通过。[HTTPS 回归](tests/cross_origin_css_window.py)
- 发行版后续直连 XZ 和另一仓库 Zlib 时出现 TCP 或 TLS 超时，样式阶段尚未开始。公网复现稳定性、陌生仓库、Win98 SE 来宾与 Pentium III 实机仍待验收。
- 本地发布和安装副本签名有效且 SHA-256 一致。灰蓝 `6FFA6AA9C9E481D8A74DA47EE9416C4892DB5888F0466934ECB0CD68B55A5B3F`，粉绿 `A9503370F29D91A44E57299690557648B3DFB11344133C9D37F82021F074A42C`，粉绿诊断版 `B51B276E5E1F38C57EE5635ABA9F6BECB20540AD26965986D7269310868AD1A7`。

## 2026-11-30 · 多层 Flex 通栏与仓库文件区分栏

- 本机排版逐层核对换行 Flex 的通栏几何。宽度与普通块一致时，通栏标题和内容可以跨多层包装，内侧按自己的宽度分栏。单个 `width:100%; flex:1 1 0` 项在有明确最小宽度且伸展结果填满父宽时也可通过。多项包装必须保留原文顺序并逐项占满一行，行间距、固定高度和受限宽度会保留原回退。
- `order` 独立解析为整数，支持 `var()`。单项顺序不影响布局，多项值按源码递增或相等时保留并排，需要换序或无法确认顺序时按原文纵排。去掉混合几何盒从单栏继承来的 8 层限制，沿用 256 个盒、384 个布局带和 24 个布局候选的固定上限。判断在预排版中完成，滚动复用已发布的坐标。
- 现代 Windows 的签名双主题版通过文章单测及窗口回归。受控样张验证多层包装和深于 8 层的盒几何、不同 `order` 的通栏与右栏、降序回退、受限宽度、链接后退。Flex、Grid、外链 CSS、资源缓存和首屏续排／ETA 均通过。[样张](demo/folio/sample/flex-full-row.html) · [回归](tests/flex_nested_lanes_window.py)
- GitHub/XZ 保存页经本地 HTTP 回放 14 份头部样式后，文件区和 About 的水平起点为 X=6、X=282。滚动后的编辑区坐标分别是 `(6, 225)`、`(282, 117)`。文件表的提交信息与空分隔仍有排版差异。[双栏回放](output/github-xz-flex-chain-replay.png)
- 粉绿版独立直连 GitHub/XZ 读到 14,436 个本机字符，文件区和 About 都在 X=6，Y 分别是 1,141 和 11,815。下一步逐份记录直连 CSS 的响应和耗时，确认公网与本机回放的输入差异。Win98 SE 来宾和 Pentium III 实机待测。[直连截图](output/github-xz-flex-chain-origin-first-screen.png) · [坐标验证脚本](tests/repository_origin_window.py)
- 双主题 Win98-MMX 发布件和安装副本签名有效且各自的 SHA-256 一致。灰蓝 `EC4E831A2670BE0305577C2C8CAAEECE43D3031FBAC5394C64D60560BD4B4594`。粉绿 `4EA2708E3B8460D19E8505CAB4D4116B673017C145D582B5A324F92CE1D5C649`。

## 2026-11-30 · 自定义属性按引用编译，修复仓库侧栏宽度

- 作者 CSS 先保留通过选择器粗筛且符合现有语法限制的 `--name` 声明，再从受支持属性和行内样式中的 `var()` 引用出发，沿依赖查找各样式来源的候选定义并编译。普通、重要、层叠层、同层源码顺序、继承、循环与 fallback 仍由原级联判定。未引用的主题变量不进入每元素作用域；仅含这类变量的规则在建立匹配索引前移除。
- 作用域上限仍为 256 名，不扩大 97 层作用域或 8 位索引，也不二次请求样式表、建 DOM 或增加滚动工作。单工作线程使用固定暂存区（最多 8192 条和 256 KiB 名值，含索引约 386 KiB 静态空间），超限仍用已有 CSS 回退。没有 PIII 实测数据。
- 文章单测通过：1800 个未引用主题变量后仍能解析跨文件宽度、别名优先级、行内声明与引用、逗号组和同胞选择器；暂存溢出、fallback 及新导航重置也通过。双主题现代 Windows 窗口回归通过：多 CSS 的受控仓库页带 1800 个干扰变量，仍保持 321 px 栏距；Flex/Grid、缓存重启与失效、首屏续排/ETA 和跨源 CSS 回归均通过。[窗口回归](tests/external_css_window.py)
- GitHub/XZ 保存页、14 份相同的头部样式：探针从 **256 个名称／1016 条定义**降到 **135 个名称／318 条定义**，侧栏内块宽度从无值恢复为 **320 px**。但实际窗口回放中 `Folders and files = (6, 711)`、`About = (6, 9837)`，仍未分栏。追踪确认外层通栏内的单项包装是 `flex:1 1 0; width:100%`，而其 `order:var(...)` 被通用的 `CSS_GRID_ITEM` 标志拒绝。下一步分清 Flex 排序与 Grid 放置，并证明通栏包装链可跳过；不加 GitHub 专属规则。[回放图](output/github-xz-demand-vars-replay.png)
- 双主题 Win98-MMX 签名构建与安装副本验签有效，SHA-256 一致：灰蓝 `9191C5993EB2DECD554EEFE4DF484EF46DDB279B25EE90FB4D5EE36491131AEF`；粉绿 `F2C8CDC91297DE445520C202BC83AB6DA0E09AB6173F80322ED6DB5281335137`。本轮未进行 Win98 SE 来宾、PIII 真机或 GitHub 公网验收。

## 2026-11-30 · 本机 Flex 通栏包装与内侧双栏

- 原生排版现在可以跨过一层已证明等同普通块的 `flex-wrap` 包装：直接项基准为 `100%`，实际内容盒与父盒同宽同起点，无水平内外边距，且多项时 `row-gap` 必须为零。一个内容项或「通栏标题 + 通栏内容」都可继续在内容内部安排换行 Flex 或两轨 Grid。有限宽度、不确定尺寸或同排兄弟时保留原回退。不查域名或站点类名。
- HTML 流式解析只登记可能匹配的内层。布局前使用已计算的块盒判断是否跳过外层，不测字、不另建视觉行流；24 个候选使用 24 字节临时状态，不新增堆分配或滚动工作。窄内层仍按既有 Flex 行间距换行。
- 文章单测通过；最新双主题签名版在现代 Windows 的 Flex、Grid、跨文件 CSS、首屏/续排/ETA 窗口回归通过。受控样张首行左右栏间隔 264 px，跨过通栏标题后仍并排，窄容器与受限容器保留各自的回退，链接点击及后退坐标一致。[样张](demo/folio/sample/flex-full-row.html) · [回归](tests/flex_nested_lanes_window.py) · [桌面图](output/flex-full-row-desktop.png)
- GitHub/XZ 保存页用 14 份头部 CSS 本地 HTTP 回放：能登记通过第一层包装的换行组，但该组仍被标为不支持，内部又包有一层标题／文件列表结构；窗口中 `Folders and files = (6, 788)`、`About = (6, 10488)`，与上一轮相同，**未分栏**。下一步分开处理普通通栏包装链以及未解析的侧栏自定义属性。未增加 GitHub 规则；本机回放不等于原站验收。[回放图](output/github-xz-full-row-replay.png)
- 两套 Win98-MMX 构建与本地安装副本验签有效，SHA-256 各自一致：灰蓝 `79030859FD96C8271A837D47B047907388C39110B562AFFEBB5C0809ED087E68`，粉绿 `B3FABC97F5BB3DFFC62324ECE6A43D67956F874B581FE3783E219F4F74772389`。Win98 SE 来宾及 Pentium III 实机性能本批尚未验证。

## 2026-11-30 · 本机 CSS 级联层与真实仓库坐标

- 加入平级作者样式 `@layer`：有名和匿名块、逗号顺序声明、跨样式表重开、与宽度媒体查询组合。普通声明按层顺序比较，`!important` 反转层顺序；无层、行内、同层选择器权重和自定义属性都参与同一套排序。层表固定 32 项（2 KiB），利用规则记录原有空间存 1 字节编号，匹配成功才计算两种整数优先序，不新增 DOM 或滚动时的样式工作。层次嵌套、点分层名、`@import layer(...)` 与 `revert-layer` 尚未支持。
- 文章单测通过层顺序、匿名和大小写、媒体查询、普通及重要行内声明、自定义属性、非法顺序列表、上限和导航重置。现代 Windows 的两套签名版通过真实 HTTP 多文件层叠：样张的 321 px Grid 栏距由 `@layer` 内响应式规则产生，低优先层不能覆盖，关闭的通知不显示，链接和后退保持正确。外链 CSS、CORS/CSP、本机 Flex/Grid、缓存、首屏与 ETA 回归通过。[窗口测试](tests/external_css_window.py) · [通用仓库样张截图](output/repository-responsive-desktop.png)
- 保存的 GitHub/XZ 样本：带 14 份头部 CSS 的同一批源输入中，仓库内容容器之前未命中 `display`，现在命中 `display:flex; flex-wrap:wrap`，正文项也命中 `flex-direction:column`。本机回放头部 CSS 请求共 14 次，实际窗口完成相关正文续排后，`Folders and files` 和 `About` 都在编辑区 X=6，Y 分别为 788 和 10,488，**明确仍未分栏**。诊断还确认两处后续限制：上层单项目可换行包装让内层可换行组不登记；全量样式用完 256 个自定义属性名槽，侧栏内块宽度未求得，而仅回放布局相关样式时宽度能求为 320 px。应解决通用包装层和变量预算，不增加 GitHub 域名规则。直连复验遇到 TLS 握手超时，不以本机 HTML 回放代替外网验收。[本机回放](output/github-xz-layered-css-replay.png)
- 两套 Win98-MMX 构建和安装副本均验签有效、SHA-256 一致。灰蓝 `1DCE9824647954CBE5254A47D1A3977CD9876BD643F1E658E4EEBD4A89D7B4F9`；粉绿 `0902076A2393D0E860D5394CE8969F4EA09B19416B8F9F5D4C29161DDAABA30F`。Win98 SE 来宾、PIII 真机性能及原站完整排版验收仍待完成。

## 2026-11-30 · 本机嵌套双栏与容量回归

- 本机预排版支持在已提交的双项 Flex／双轨 Grid 外栏中，再放一组单行双项 Flex 或双轨 Grid，左、右栏均可。先算外栏内容宽，再算内轨并更新后代盒；图片和表格读取同一套几何。内组前后的普通文字沿所属外栏排，后续通栏接在较高外栏之后。超出边界的内组局部纵排，不牵连旁边已成立的外栏。
- 性能：原始文本与行号不重排。只在有内轴的布局段使用 16 KiB 固定行坐标暂存区，最多合并三路 Y 边界，不排序、不复制正文；依屏幕 X 顺序发布命中槽。未嵌套继续走原合并路径。盒子上限从 96 增至 256，布局带从 192 增至 384，保持固定容量，无新增堆分配。没有 PIII 实测数字。
- 双主题现代 Windows 窗口回归通过：左右内嵌 Grid、Grid 内定宽 Flex、三路命中、栏缝不误跳、局部回退和后退恢复。同时通过原有 Flex／Grid、外链 CSS、资源缓存、首屏续排和 ETA 测试。文章单测覆盖第 120 个样式盒之后仍有可用双栏、超容量仍保留正文。[样张](demo/folio/sample/flex-nested-fallback.html) · [截图](output/flex-nested-grid-desktop.png) · [窗口回归](tests/flex_nested_lanes_window.py)
- GitHub/XZ 保存样本在相同 CSS 输入下从 96 盒溢出变为 116 盒、144 带、无溢出；前几组候选不再因嵌套声明直接禁用。最新粉绿签名版直连读到 14,542 个本机字符，首屏仍是纵向导航。将保存的响应放在本地 HTTP 上回放，14 份头部 CSS 请求都收到，首屏仍未排成参考布局；因此网络卡住不是唯一原因。下一步对照原站正文区的盒、选择器和候选提交条件，分别核对文件区与 About 侧栏的坐标，不以候选数量或首屏导航截图判定整页成功。[直连截图](output/github-xz-nested-capacity-origin-first-screen.png) · [本机回放截图](output/github-xz-nested-css-replay.png)
- 两套 Win98-MMX 构建与本地安装副本验签有效，SHA-256 一致。灰蓝 `CDAF41CF1548058FE73638D47BFF40B2813213E5DA61E26DA952B478B94D2676`；粉绿 `FA23273CFC334DA706D78A80B6499EE109F69B96BEA466DC4E0C9A304D40DBDF`。Win98 SE 来宾：打开新样张检查内栏、栏缝和后退，**待测**；Pentium III 真机性能及 GitHub 原站分栏，**待验收**。

## 2026-11-30 · CSS 容量与双栏阻塞原因复核

- 复核外链 CSS 新预算：单文件 768 KiB、每导航 2 MiB、24 个 URL 槽、共享约 8 秒网络等待、512 条实际编译规则；8 KiB 文档存在性过滤器先跳过确定无关选择器。两份 700 KiB 表被接受、第三份按剩余总预算拒绝。
- 最新灰蓝与粉绿 Win98-MMX 签名构建串行通过 `external_css_window.py`、`cross_origin_css_window.py`、`flex_nested_lanes_window.py`、`grid_reader_window.py` 和 `first_screen_window.py`。覆盖大 CSS、CORS/CSP、Flex/Grid、缓存、首屏进度与 ETA。测试在现代 Windows 窗口运行，不代表 Win98 SE 来宾或 Pentium III 性能验收。
- 离线回放保存的 GitHub/XZ 样本，14 份头部样式均可检查并产生 24 组候选，但主页面前三组仍因嵌套 Flex/Grid 包装层被保守禁用；这证明扩大字节预算与增加外边距支持尚不足以通过陌生页面双栏验收。下一步应实现有界的嵌套布局几何传播，并为嵌套盒宽、轨道、间距和内容行建立通用回归，不加 GitHub 域名规则。当前直连截图仍是纵向降级，验收未通过。
- 两套 EXE 及 `%LOCALAPPDATA%\TimeBridge\bin` 安装副本验签有效且 SHA-256 一致。灰蓝 `DB7B048ED4536A4A3E47488D008F9443D7B938F03687D64D96A1C07E2BC2EA4F`，粉绿 `2F07B4BF0E0F4A844F6112E21FF1FAB89519F38EC7FC124C357411E4200F9C2F`。Win98 SE 新版验收与 PIII 计时待完成。

## 2026-11-30 · 分离样式表接收与规则过滤预算

- CSS 原始外链总预算从 512 KiB 提至 2 MiB，单文件上限从 384 KiB 提至 768 KiB。两项仍写入固定缓冲区，并受 24 个 URL 槽、8 秒网络预算及 512 条实际匹配规则限制。没有按最大网站无限申请内存。规则相关性过滤已证明大块无关规则不占编译名额，才扩大源字节预算。
- 双主题现代 Windows 窗口通过三份 700 KiB 样式表的容量测试：前两份合计保留并能排出 321 px Flex 双栏，第三份因剩余预算不足而拒绝；正文仍完整。单文件 768 KiB 上限、同源与匿名跨源策略、颜色与样式顺序、缓存、Flex/Grid、首屏续排及 ETA 回归通过。[窗口测试](tests/external_css_window.py)
- 同一份陌生 GitHub/XZ 原站 HTML 的离线排版现在能扫描全部 14 个 head 样式并生成 24 组候选 Flex 布局（旧预算下仅 0 组）。实时直连窗口仍显示纵向导航；24 组中有早期候选因复杂布局组合而被安全降级，尚无可见双栏通过证据。下一步沿候选的拒绝原因修复通用 Flex 包装层与 margin 几何，并重新直连验收。[最近窗口截图](output/github-xz-css-budget-first-screen.png)
- Win98-MMX 双主题签名构建完成；对应签名哈希和回归见上方「CSS 容量与双栏阻塞原因复核」。

## 2026-11-30 · 按文档过滤无关 CSS 规则

- 在本机编译作者样式前增加一次无 DOM 静态扫描。8 KiB 存在性过滤器记录标签、ID、类名及隐式 `html`/`body`。缺少必要键的选择器不消耗规则、选择器键或变量声明名额；命中位图仍需精确匹配。CSS 不支持的逗号组继续整体回退，合法组只丢弃无关分支。遇到不完整的标记扫描，沿用未过滤路径。规则上限仍为 512 条。
- 单元测试在 1024 条无关规则和变量声明之后验证隐式根、组合器、合法与不支持的逗号组、转义类名、级联及导航重置。两套签名 Win98-MMX 版本在现代 Windows 的真实 HTTPS 窗口，均跳过六份样式中的 600 条无关选择器，并使用第七份原样式排出 321 px 栏距。双主题同时通过外链、选择器、磁盘缓存、Flex、Grid、首屏续排及 ETA 回归。[文章测试](tests/test_article.c) · [窗口测试](tests/cross_origin_css_window.py)
- XZ Utils 原站样本离线回放：在现有接收容量下，作者 CSS 编译从上一版第 8 个来源之后停止，改为检查页面头部全部 14 个候选。但包含主栏/侧栏的第 12 个文件仍过不了剩余字节预算；单独回放第 9 和第 12 个文件也未生成可用 Flex 栏组。页面还使用 `order`、反向 Flex 等未完全支持的语义。下一批优先把下载扫描预算与常驻 CSS 字节分离，再按原站需要验证布局差异。新版也已在现代 Windows 直连原站，正文约 14,500 字符，首屏仍是纵向导航。未达到不加站点规则的原站分栏验收。[直连截图](output/github-xz-css-relevance-origin-first-screen.png)
- 构建与安装副本均验签有效且哈希一致。灰蓝 `3FBC47232A7C0AFD417C1F711A2E28E63AC14622729659C6B3E15318619A66E3`，粉绿 `E6BFEB979C9397BD7FDCE33F22501D7C23BDC1AEB7230E4FC6E99D221760068C`。本批尚无 Win98 SE 来宾及 Pentium III 实机证据。

## 2026-11-30 · 多样式表与原站元数据兼容

- 以 32 KiB 共享区保存标准化 URL 和重复引用，将每页最多四个独立样式请求扩大到 24 个。CSS 网络阶段从首个请求起共享约 8 秒等待预算，现有网络取消回调终止正在等待的读写。剩余表跳过，已接收的表继续按原顺序级联。同步 DNS 耗时仍由系统决定。每份 384 KiB、整页 512 KiB 原始外链数据及 512 条已编译规则的固定上限继续约束内存。
- HTML 读取器允许字面未知的 `http-equiv` 版本标记与样式表共存。遇到 `base`、`content-security-policy`、`refresh`、`default-style` 或含未解析实体的 pragma 值时，继续保守筛选被动资源。单元测试覆盖混合大小写及实体拼写策略名。双主题真实 HTTPS 窗口测试显示第七份表能将正文排成 321 px 栏距。卡住的响应在约 8 秒后让页面以已收到的样式继续排版，服务器未收到排在后面的请求。现代 Windows 双主题同时通过外链 CSS、缓存、Flex、Grid、首屏续排、取消、滚动锚点和 ETA 回归。[窗口测试](tests/cross_origin_css_window.py)
- 新版粉绿直连 XZ Utils 仓库，页面正文约 14,500 字符，首屏仍为纵向导航。原站 19 份带 `href` 的样式表中有 14 份在 `head` 内。前四份主题色表约 342 KiB，后续 Primer 核心文件约 405 KiB，包含分栏的模块约 326 KiB。离线回放同一份 HTML 确认解析器可发现 `head` 的 14 份匿名样式。用现有容量处理时，规则表在第 8 处来源后占满，文章仍生成 0 组 Flex 栏。后续用分片处理与按页面匹配保留规则，使大样式表能在固定内存下给分栏提供有效声明。GitHub 原站分栏验收待完成。[现代 Windows 直连截图](output/github-xz-multi-css-origin-first-screen.png)
- 最新构建及安装副本验签有效，SHA-256 一致。灰蓝 `01ABA42D9947A7DA3633D046B70B4B2BC7365EC40A081DB1C1CE7DEAA7085E33`，粉绿 `0F8960A9E757C5F8499B7412F6CE76666E7972A20D45A58D1935E3FBA8118952`。Win98 SE 来宾与 Pentium III 实机仍待验收。

## 2026-11-30 · 匿名跨源 HTTPS 样式表

- 本机静态阅读可读取显式声明 `crossorigin=anonymous` 或空 `crossorigin` 的跨源 HTTPS 样式表。两端均使用 HTTPS。按 `style-src-elem`、`style-src`、`default-src` 顺序评估显式 CSP 来源，多个策略取交集。每份文档最多保存 8 KiB 策略文本，超限时跳过外链。来源子集支持 `'self'` 和显式主机及端口。请求携带规范化 `Origin`，响应必须返回唯一且匹配的 `Access-Control-Allow-Origin`。跨源响应只在当前导航复用，下一次导航重新验证。无重定向，沿用 MIME、字节与请求上限。图片、脚本和 WebSocket 继续各自判定来源。
- 现代 Windows 的两套签名 Win98-MMX 构建均通过双 HTTPS 源真实窗口回归。测试样张两栏相差 321 px。测试同时检查 CSP 优先级、策略交集和溢出、CORS 拒绝、重复引用只请求一次、下一次导航重新请求。双主题也通过同源外链、磁盘资源缓存、Flex、首屏续排和 ETA 回归。[跨源窗口测试](tests/cross_origin_css_window.py)
- 粉绿版独立模式直连 XZ Utils 仓库，窗口正文包含约 14,500 字符，首屏仍为纵向导航。另取原站响应检查，19 份带 `href` 的样式表均来自 CDN，前四份主题色表总计约 342 KiB，先占用四个请求槽。分栏相关的 Primer 样式位于后续，原站分栏验收仍未通过。下一批扩展多样式表处理，保持字节、规则和首屏等待各自有界，并保留层叠顺序。[现版直连截图](output/github-xz-cors-origin-first-screen.png)
- 构建与安装副本验签有效且 SHA-256 一致。灰蓝 `75883167B737755FAE27A9C49D8E97149A3317F950AD34063048C96391556CDB`，粉绿 `4708D2D68BD7588556BE8B24186864597EE2C98C7C1867B1E70ECF9432939B4F`。Win98 SE 来宾验收及 Pentium III 实机计时待完成。

## 2026-11-30 · 本机 CSS 尺寸函数

- 本机尺寸字段支持有界的 `calc()` 加减、`min()`、`max()`、`clamp()` 和函数内 `var()`。`px` 与 `vw` 在样式阶段可折叠为 16.16 值，百分比延迟到实际父内容宽度确定后求值。定点表达式按值复用节点，盒尺寸记录仍用 16 位字段。乘除等完整算术待实现。
- 文章单元测试覆盖相对基准、嵌套函数、变量继承和循环回退。`flex-column.html` 在 Edge 的 1024 CSS px 视口下对拍 501、400、760、200 px 四组容器。侧栏宽度分别为 160、134.75、220、110 px，TimeBridge 单元测试覆盖对应的整数像素换算。两主题真实窗口验证 341 px 栏距与链接、后退，并通过 Flex、Grid、外链 CSS、资源缓存、续排和 ETA 回归。[样张](demo/folio/sample/flex-column.html) · [窗口截图](output/flex-column-desktop.png)
- 该版构建与安装副本验签有效且 SHA-256 一致。灰蓝 `F59B35BE493D4C7A3BE545E5C61D512E7BED92EA20669B107BF0892C220D0E0F`，粉绿 `C53C165AE3EF4504092240D2E678B81987C5E23DC546FE8EE9DB5792FF0A6786`。

## 2026-11-30 · 作者 CSS 自定义属性

- 本机预排版支持大小写敏感的 `--name`、层叠、行内声明、继承和带回退值的 `var()`。先确定当前元素获胜的自定义属性，再处理依赖环并解析获胜的几何声明。已解析的别名随父级继承。子元素直接复用父级作用域，只有获胜的局部声明才复制一份。每导航固定 256 个变量名、2048 个表达式、1024 条自定义声明和 32 KiB 字面值区。
- `var()` 已接入宽度、最小及最大宽度、高度、Flex 基准、行列间距、单边内外边距、字号、行高以及部分颜色。该批支持整个值替换和 `gap` 的两个分量。函数内替换见后续尺寸函数批次。
- 旧版在变量版样张将侧栏移到下方。新版在现代 Windows 与同一份 Edge 样张均通过 341 px 栏距、160 px 侧宽、子级 7 px 间距及行内 8 px 间距。两主题通过作用域、循环、回退、点击后退、选择器、外链 CSS、首屏续排和 ETA 回归。[样张](demo/folio/sample/flex-column.html) · [窗口截图](output/flex-column-desktop.png)
- 构建与安装副本签名有效，SHA-256 一致。灰蓝 `F640C3A4F712CB85E82FF7E3010C0D9C70B6B6F9A375A046B825F4C0A43DD87C`，粉绿 `EF7C439A01C678A3B178B70E2D968C4B775B62568117D3C3BEF0A3BDD45839AD`。GitHub 原站分栏、此版 Win98 SE 来宾及 Pentium III 实机计时待验收。

## 2026-11-30 · 本机纵向 Flex

- 自然高度、无换行的 `flex-direction: column` 可作为独立容器，也可放在横向 Flex 的栏内。支持固定像素 `row-gap`，包括由 `gap` 简写设置的行间距。间距用源码偏移记录，在本机发布布局时累计到对应栏，供绘制、滚动和命中共用。隐藏项跳过，空项按阅读布局处理。固定高度下的纵向伸缩、逆序和自定义对齐属于后续支持。
- 旧版把侧栏排在整个主栏下方。新版与同一份 Edge 样张均测得 341 px 栏距，主栏相对首行的后续起点为 36、68、104 px。侧栏独立按 25 px 行高排两行，通栏页脚位于主栏结束处。点主栏间距区域保持当前页，点链接后后退恢复原坐标。[样张](demo/folio/sample/flex-column.html) · [窗口截图](output/flex-column-desktop.png)
- 单元测试和双主题现代 Windows 回归通过，覆盖纵向与横向 Flex、Grid、外链 CSS、首屏续排和 ETA。构建与安装副本签名有效，SHA-256 一致。灰蓝 `7F424491086E61EA8F2DA4E76826FD7FC5D9FF78FBDE8688AE155B3BA1961399`，粉绿 `2D075AC61C89130825963E1CD6E7B7574DBFE246D2BCB2757450EA80F5BD9B49`。
- GitHub 原站分栏仍待验证。相关作者自定义尺寸和外链样式供应是后续开发项，新版 Win98 SE 来宾验收和 Pentium III 实机计时仍待完成。

## 2026-11-30 · Flex 包装层的自动宽度

- 本机 Flex 在解析时记录 `width:auto` 项的单个可见直属定宽块，按 `max-width`、内边距和 `box-sizing` 算出外宽。两种 Flex 路径复用这一宽度。嵌套 Flex 包装层需要单一子项且精确贴合栏宽，隐藏子项跳过。多个可见子项、直属文字或百分比宽度进入原文顺序回退。
- 旧版在样张把侧栏放到主栏下方。新版在 501 px 容器中将主栏排为 228 px，侧栏排为 256 px，中间留 17 px。侧栏移到左边时，240 px 的内容盒外宽配合 17 px 间距。270 px 容器中的侧栏换行，行起点相差 42 px。以上几何与同一份样张的 Edge 参考相符。[样张](demo/folio/sample/flex-auto-wrapper.html) · [窗口截图](output/flex-auto-wrapper-desktop.png)
- 文章单元测试和两套现代 Windows 窗口回归通过，覆盖新分栏、窄容器换行、回退、链接与后退，以及既有 Flex、Grid、外链 CSS、首屏续排和 ETA。构建与安装副本签名有效，SHA-256 一致。灰蓝 `C654B7BC0F0207878829A5A69A1FF488CE8F7FA655CFE3AEEAF39E0AAE773CB8`，粉绿 `4D5C04CCBF507A168562FFC236009B5B3BCDF1E85D6620FDFF7C28217A9CF11A`。
- GitHub 原站分栏、当前构建 Win98 SE 来宾和 Pentium III 计时待验收。后续继续补纵向 Flex 包装层、作者自定义属性和外链样式供应。

## 2026-11-30 · 本机 CSS 相对字号与数字字重

- 普通块支持 `font-size` 的 `px`、`em`、`rem` 和百分比。继承保留 16.16 精度，像素字号在计算元素样式时舍入为 8–36 px 并缓存在开元素状态里。布局带及滚动绘制直接使用该像素值。`font-weight` 的整数 1–599 映射为常规字重，600–1000 映射为粗体。
- 文章单元测试覆盖根字号、百分比、嵌套小数、显示范围和解析回退。两套签名 Win98-MMX 构建在现代 Windows 通过文字层级、外链样式、响应分栏、点击与后退、首屏续排及 ETA 回归。文字样张实测标题墨迹高 33 px，正文 19 px，次标题 13 px。[窗口样张](output/document-structure-desktop.png)
- 构建与安装副本签名有效，SHA-256 一致。灰蓝 `05AB900DA9CA687D080D43C4AAF9DA6054447624A052FB7BE58689800978B4A9`，粉绿 `BBFFE00B080A6FAC62F95D46C93C8C4188CD95C86B9B5F3AA5A1B1204308C730`。新版 Win98 SE 来宾验收和 Pentium III 实机计时待完成。
- 检查了 XZ Utils 仓库原始 HTML 与相关 Primer 样式模块。其主栏与侧栏通过媒体查询切换 Flex 方向，另外使用自定义属性、带 `auto` 宽度的侧栏包装层及内层定宽。原站样式模块从跨源 CDN 提供，同源样张已覆盖的字号与分栏分别记录。下一批在通用样张上补 Flex 包装层和尺寸值，继续保留 GitHub 原站分栏验收项。

## 2026-11-30 · 本机外链 CSS 接收容量

- 每份同源外链样式表最多 384 KiB，每次导航成功接收的原始外链 CSS 合计最多 512 KiB。仍有 4 个不同的外链请求槽和 512 条已编译规则的上限。网络工作线程直接接收到预分配区，在同一区域去除 BOM 和注释。重复引用复用压紧后的字节，并按引用位置参加层叠。磁盘资源缓存保存原始字节，重用前向源站验证。
- 文章单元测试及灰蓝、粉绿两套签名 Win98-MMX 构建的现代 Windows 回归通过。覆盖 333,776 字节样式表、重复引用顺序、单项与整页容量、384 KiB 分块样式表重启后返回 `304`、图片流、首屏续排、取消、滚动锚点、进度和 ETA。[外链 CSS 回归](tests/external_css_window.py) · [资源缓存回归](tests/resource_cache_window.py) · [首屏回归](tests/first_screen_window.py)
- 此轮构建和安装副本签名有效，SHA-256 一致。灰蓝 `9C85B2200901448B47C4F29F5541BB5D467F2B0AADD8A46BEFF84D0E6692C3D6`，粉绿 `89EEBF2F3D859757C72609D5C8378EA3B15FEAD9A8ED9A6AA5C02428E11A272C`。新版 Win98 SE 来宾验收和 Pentium III 实机计时待完成。

## 2026-11-30 · 本机媒体查询的相对字号和 `calc()`

- 本机 CSS 宽度媒体查询和 HTML `media` 属性支持 `em`、`rem`，以及 `calc()` 内的 `px`、`em`、`rem` 加减法。相对单位使用固定的 16 px 初始字号。计算使用有界的十进制整数，最多 9 位小数、16 项和 4 层括号。单元测试覆盖严格边界、单位混用、溢出和不受支持的表达式。
- 更新后的同源仓库样张通过 `calc(64rem - .02px)` 控制外链样式资格，再用 `64em` 启用分栏。两套签名构建在现代 Windows 窗口中都仅请求符合条件的样式，在 1024 px 下保持 321 px 的栏距及链接后退坐标，与 Edge 同宽参考一致。Edge 在 1023 px 和 1152 px 下均纵排。TimeBridge 的断点两侧由解析器单元测试覆盖。[窗口回归](tests/external_css_window.py) · [样张截图](output/repository-responsive-desktop.png)
- 文章单元测试及双主题现代 Windows 回归通过，覆盖作者样式、Flex、Grid、首屏续排、布局缓存与 ETA。两套 Win98-MMX 构建及安装副本的签名和 SHA-256 均已核对。灰蓝 `2061CE7147C0F9BCFBA6C89E3F6F3C27D950D4C8722398594AC24FC5452DFBDF`，粉绿 `E811545B6EE6B489DB207EC5EF959A87155586BD40CB34BAF2EB712A61928D6C`。
- GitHub 原站分栏仍受样式来源与容量限制。新版 Win98 SE 来宾验收和 Pentium III 实机计时待完成。

## 2026-11-30 · 长类名与 `:where()` 属性选择器

- 本机 CSS 编译器现在支持最多 127 字节的类名和 ID。每条规则存储名称偏移与长度，共用 48 KiB 名称区。名称比较仍核对完整字节和大小写。按 i686 结构尺寸计算，选择器固定存储比之前少约 39 KiB。遇到不支持的选择器组或名称区用满时回退该组占用，每次导航重置名称区。
- `:where()` 支持单组属性条件，沿用普通属性桶与匹配逻辑，不增加选择器权重。单元测试覆盖长键精确匹配、复合类名与 ID、转义冒号、权重、容量和回退。同源仓库样张使用长类名建立两栏，并用 `:where([data-is-hidden=true])` 隐藏指定通知。旧版显示了已关闭通知，新版在双主题中正确隐藏，栏距仍为 321 px，点击与后退通过。[窗口回归](tests/external_css_window.py) · [样张截图](output/repository-responsive-desktop.png)
- XZ Utils 原站的布局模块包含 38 字节的布局类名和 `:where()` 属性条件，还使用 `rem` 与 `calc()` 宽度条件。模块正文为 333,776 字节，来自 `github.githubassets.com`。原站分栏仍待验收，后续需解决样式来源与容量，以及剩余布局语法。
- 文章单元测试及双主题现代 Windows 回归通过，覆盖作者样式、相邻和兄弟作用域、导航显隐、首屏续排、缓存失效和 ETA。两套 Win98-MMX 构建及安装副本签名有效，SHA-256 一致。灰蓝 `A69854DC49D3892C794868F80606406C72F8337D8565200EB80F7D878E5B3411`，粉绿 `704A00703223C47A512E89EE91C98516450C02394668301C8094B12699704200`。Win98 SE 来宾与 PIII 实机待验收。

## 2026-11-30 · 静态块的纵向像素边距

- 普通块的正整数 `px` 纵向边距从流式解析传到本机行布局。每页使用最多 192 个源码位置记录，保留正文、图片和选区的字符索引。相邻普通块的两个正边距取较大值。Flex 与 Grid 内的普通块各自在所属栏累积垂直坐标，留白区直接进入视觉区间表。仅边距变化也会使进程内布局缓存失效。
- 两套签名版在现代 Windows 的受控仓库样张与 Edge 1024 px 对照一致。相邻 24 px 和 34 px 合并为 34 px。左栏首行比右栏低 18 px，左栏第二行低于首行 71 px，两栏起点相距 321 px。测试覆盖留白点击、样式单独更新、Grid 与 Flex、文档结构、图片、链接、选区、后退、首屏续排、布局缓存和 ETA。[窗口回归](tests/external_css_window.py) · [样张截图](output/repository-margins-desktop.png)
- 纵向百分比非零值、负值、空盒折叠、完整的父子折叠及并排容器外边距继续降级。GitHub 原站分栏、Win98 SE 来宾验收和 PIII 性能仍待完成。
- 两套构建及安装副本的签名有效，SHA-256 一致。灰蓝 `B4295752CE7B2507219902FFD34C5F8FD0FDB17C310E17D539D3E44D880FF7DB`，粉绿 `333F4E7004DA96E1CA9C0840325E9F56E3DB8D7BA8DA2B2A839EB7AAF9E51C1A`。

## 2026-11-30 · 作者 CSS 零纵向边距

- CSS 级联识别 `margin`、`margin-top`、`margin-bottom`、`margin-block` 及两个逻辑长写。零值或 `auto` 清除所属块的默认纵向空行，保留块之间必需的换行。未声明时继续使用阅读样式。非零值参与级联，当前沿用阅读间距。像素级纵向边距与边距折叠待接入。
- 同源仓库样张的标题与下一行相距 35 px，旧版本相距 70 px，Edge 参考为 32 px。TimeBridge 的行高下限由所选 GDI 字体行高决定。左右栏起点仍相距 321 px，链接点击、后退恢复与请求断言通过。[窗口回归](tests/external_css_window.py) · [更新后的样张截图](output/repository-responsive-desktop.png)
- 文章单元测试及双主题现代 Windows 回归通过，覆盖样式优先级、文档结构、栏宽、Grid、Flex、首屏续排、缓存和 ETA。两套 Win98-MMX 构建及安装副本签名有效，SHA-256 一致。灰蓝 `CA4D9F7D95C07EECABE793A5FDB2386C6313D1CA6C1F0B0EBA977C4813B92DEB`，粉绿 `78C86D6D7A49B699B3434E8221CF5CFA05798DD72BB4B68254ED736E824B0E70`。GitHub 原站分栏、Win98 SE 来宾验收和 PIII 实机性能待完成。

## 2026-11-30 · 本机 CSS 宽度区间与陌生仓库样张

- 本机样式编译支持 `width >= 900px`、`900px <= width < 1150px`、反向区间及带小数的 `px` 边界。整数视口只比较像素整数部分及小数是否为零，保留严格边界，无需浮点。`@media` 与 HTML `media` 共用判断。属性含字符引用时用 512 B 栈缓冲解码。`rem`、`calc()`、高度查询和混合方向区间继续回退。
- 新的同源仓库样张通过 CSS 宽度区间启用 Grid。旧签名版在该样张纵排。新版两栏标题顶端对齐，栏起点相距 321 px，与 Edge 1024 px 参考一致。宽版样式请求成功，窄版样式未请求。点击构建指南后，后退恢复链接坐标。TimeBridge 标题至链接的行顶相差 70 px，Edge 同一处为 32 px，标题块的阅读默认留白仍需接入作者纵向边距。[窗口回归](tests/external_css_window.py) · [样张截图](output/repository-responsive-desktop.png)
- 现代 Windows 直连陌生的 XZ Utils GitHub 仓库成功，正文缓冲包含文件列表与仓库简介。首屏仍主要显示纵向导航。该仓库使用 `github.githubassets.com` 外链样式，原站两栏尚未验收。下一轮同时检查通用 CSS 资源覆盖和标题纵向间距。[原站直连截图](output/github-xz-responsive-origin-first-screen.png)
- 文章单元测试与双主题现代 Windows 窗口回归通过，涵盖宽度区间严格边界、畸形语法、外链 CSS 策略、Grid、Flex、首屏续排、布局缓存及 ETA。两套 Win98-MMX 的构建和安装副本签名均有效，对应 SHA-256 一致。灰蓝 `EBD73D2C9A8BE5ACCD856D57B7B03388C841FFA025C8B7155BB0D8F47675F3B7`，粉绿 `9A02D35CC1FA5A9270C589F913BEE6DD71CC4169B02097F87D5CC855BA96D3CD`。Win98 SE 来宾与 PIII 实机仍待验收。

## 2026-11-30 · 本机 Flex 同行三栏

- 将 `flex-wrap: wrap` 扩至每行三个有确定基准的项目。每行用整数分配增量或缺口，考虑 `min-width` 与 `max-width`。计算最多三次重新分配，余量分给最后一个参与分配的栏。每组仍最多八项。可同排四项的容器整组按源顺序纵排。
- 三栏的正文行各自累计高度，复用已有三个绘制和命中槽。行高事件按纵向边界合并，下一行从最高栏底部加 `row-gap` 开始。首屏或续排在整行布局就绪后发布。
- 417 px 样张的三栏宽度为 120、143、120 px，起点分别为 0、137、297 px。下一行位于 71 px，与 Edge 参考结果一致。文章单元测试覆盖三项增长、收缩与最小最大宽度限制。双主题现代 Windows 窗口回归覆盖不同栏高、第三栏点击和后退、四项纵排、Grid、首屏续排、缓存和 ETA。[样张](demo/folio/sample/flex-wrap.html) · [窗口截图](output/flex-wrap-desktop.png)
- 两套 Win98-MMX 签名有效，安装副本 SHA-256 一致。灰蓝 `28A551A0597250DF5B314A95B4007667EBC512A63DA985724F157D3525746056`，粉绿 `0755EE8DEFF7022B5E9D5B254D9C6305FF2B908E51A80237661D57F85990BA79`。Win98 SE 来宾、陌生仓库原站分栏和 PIII 实机性能待验收。

## 2026-11-30 · 本机 Flex 多行换行

- `flex-wrap: wrap` 按直接父容器内容宽度与各项目的假设主轴宽度分行。当前覆盖每组最多 8 个有确定基准的项目，每行最多两个，支持起始与居中对齐、独立的行距和列距。复用现有 Flex 宽度求解，每行独立分配空间。超过范围时整组按源顺序纵排。嵌套 Flex、反向换行和每行三个以上项目仍待实现。
- 每行完成后一起发布所含项目与上方行间距。行间距没有文字命中，方向键跨过空白区。渲染、点击、选区和布局缓存共享行位置。定额数组增加容纳行间距的索引，维持原有正文行容量。
- 受控样张的五个项目在 417 px 容器中排成 2/2/1 三行，行顶相对偏移为 0、61、122 px。260 px 容器中的单栏项目居中，行顶间距为 34 px。位置与 Edge 对照一致。文章单元测试及两套现代 Windows 窗口回归通过，覆盖超限纵排、行间空白、方向键、点击与后退、图文 Flex、Grid、外链 CSS、首屏续排、布局缓存与 ETA。[样张](demo/folio/sample/flex-wrap.html) · [窗口截图](output/flex-wrap-desktop.png)
- 两套 Win98-MMX 签名有效，安装副本 SHA-256 一致。灰蓝 `8779E32C9B26C360520064472C37139EA201C600776448C416055A90A285307C`，粉绿 `2304267503F366D38A3B54B5A1C67B9E6AB58E3D7E8063FCEC15C14E9540F9F9`。Win98 SE 来宾、陌生仓库原站分栏和 PIII 实机性能待验收。

## 2026-11-30 · 本机 Flex 中文自动测宽

- 文本双栏收缩时复用正文断行分类与字形宽度测量。Unicode EDIT 使用 UTF-16，CP936 EDIT 使用双字节字符索引。测量时按完整字符计宽，匹配括号与行尾标点的断行边界。工作线程使用固定的 4096 字节输入上限和字体内 128 槽字宽缓存。缺失字符及未覆盖的文字组合触发源顺序纵排。
- 单元测试比对了 CP936 与 UTF-16 的断点，覆盖中文标点成组、含 ASCII 形状的 GBK 尾字节和代理项。两种主题的现代 Windows Unicode EDIT 窗口通过中文栏同行、断点位置、长词、图片、后退、Grid、首屏续排与 ETA 回归。灰蓝 `6F9DCD14CE72FAA1DF7EFDE025C752BF4861127090FA1F58693AE6A4C2A53086`，粉绿 `9C9E57B21FB066539EB9194EB84943574B1CB7CB34A9F4E6716068ABF4984837`。两套 Win98-MMX 签名有效，安装副本 SHA-256 一致。CP936 Win98 SE 端到端窗口、陌生仓库分栏和 PIII 性能待验收。[样张](demo/folio/sample/flex-shrink.html) · [现代 Windows 窗口截图](output/flex-shrink-desktop.png)

## 2026-11-30 · 本机 Flex 文字栏自动最小宽度

- 双栏有宽度缺口且常规求解需要自动最小宽度时，本机先试算零最小宽度，再按正文实际字号和字形步进宽度测量两栏最长的不间断 ASCII 文本段。用测得的约束重算栏宽。设置的 `width` 或 `max-width` 提供自动最小宽度的上限。
- 测量使用导航工作线程独立的 GDI 上下文和字体副本。字体内缓存 95 个可打印 ASCII 字符的宽度，每栏扫描上限 4096 字节。非 ASCII、图片、表格、带内边距的行内盒或带独立几何的内层块在自动测宽失败时回退纵排。已设置数值 `min-width` 的栏继续直接求解。
- 两套签名 Win98-MMX 构建在现代 Windows 上通过短词正常收缩、长词改变栏宽、过宽长词及非 ASCII 回退、图片、续行链接、后退、Grid、首屏缓存、续排和 ETA 回归。签名有效，安装副本的 SHA-256 相同。灰蓝 `D72F14603D4A17625C28FBC7DA0CE940367F64A511826DBC650C3485543D0D06`，粉绿 `7A1450D70EBF5FC66966CB7494A6673C07EA9A7DA9195E795A5DE92922860536`。Win98 SE 来宾、陌生仓库原站分栏和 PIII 实测仍待验收。[样张](demo/folio/sample/flex-shrink.html) · [窗口截图](output/flex-shrink-desktop.png)

## 2026-11-30 · 本机 Flex 加权收缩与显式宽度限制

- 单行双栏使用 CSS `flex-shrink` 系数乘基准宽度分配缺口。显式 `min-width` 和 `max-width` 命中时固定该栏并重新计算另一栏。支持整数像素和百分比宽度限制，收缩系数范围 0–16。需要缩窄且只有自动最小宽度时，沿用可读回退。最小宽度之和放不下时按原文顺序纵排。自动最小宽度、多行和嵌套 Flex 待实现。
- 计算在导航排版时进行。定额双栏记录保存基准、系数和限制，最多两次重分配。图片拟合、换行、链接命中及首屏续排复用结果。样张四组栏宽分别为 180/140、200/120、240/80、120/200 px，栏起点与 Edge 对照一致。超宽组采用 TimeBridge 的纵排回退。 [样张](demo/folio/sample/flex-shrink.html) · [现代 Windows 窗口截图](output/flex-shrink-desktop.png)
- 两套 Win98-MMX 签名与安装 SHA-256 核验通过。文章单元及双主题现代 Windows 窗口回归覆盖收缩级联、宽度限制、双栏图片 70×35 px、第二行链接与后退、原有 Flex 和 Grid、外链 CSS、首屏续排、布局缓存与 ETA。灰蓝 `B70A8E1D05289634F35127525E2B13B6432D95A5CE7256E176C0D0129909FD1A`，粉绿 `A965BD6C8E11E22CC0F4D3EF2A4DB3429FD88454041D548ECE4761674C2E339C`。Win98 SE 来宾、陌生仓库原站分栏和 PIII 实测待验收。

## 2026-11-30 · 通用 Flex 基准宽度与比例分配

- 本机静态排版解析 `flex-basis` 与常用 `flex` 简写。简写中的增长系数和基准分别进入级联，支持后续长写覆盖和 `!important`。基准可取整数像素、百分比或 `auto` 对应的 `width`。两项从直接父容器内容宽度扣掉栏缝和基准，按 0–16 的整数增长系数分配正剩余空间，右栏接收整数舍入余量。容器过窄、基准和超宽或需要内在基准时可按源顺序纵排。Flex 收缩、内在最小宽度、多行和嵌套 Flex 待实现。
- 宽度求解发生在导航排版阶段。基准和增长系数存入已有定额双栏数组。计算后复用栏内图文几何、链接命中和续排边界。本轮实现使用 C99 整数运算。
- 受控样张的两组右栏偏移分别为 238 和 178 px。Edge 的对应偏移为 238.53125 和 178.328125 px，右栏均和左栏同高起排。文章单元回归与两套现代 Windows 窗口回归通过，覆盖简写级联、百分比与零基准、溢出回退、Flex 点击和选区、Grid、外链 CSS/CSP、首屏续排及布局缓存、进度和 ETA。[样张](demo/folio/sample/flex-nested-lanes.html) · [窗口测试](tests/flex_nested_lanes_window.py)
- 两套 Win98-MMX 签名有效，构建与安装副本 SHA-256 一致。灰蓝 `913AC757D16C824DE5B8DC50C067B64645D0EE969B64A41AF1BFF40857F43543`，粉绿 `DFE14CD15F35FE638ED7A3DFCE4D7763627BAA288ED41413B55565C96C2B88EA`。Win98 SE 来宾及 Tools 正运行，VMware 来宾操作接口要求有效来宾凭据。新版来宾与物理机验收仍待执行。陌生仓库类页面及 GitHub 原站分栏仍待验收。

## 2026-11-30 · 双轨 Grid 固定重复与 HTTPS 超时诊断

- 本机 CSS 接受 `repeat(2, 单轨值)`，可复用像素、百分比、整数 `fr` 或 `minmax(0, Nfr)` 轨道。导航阶段直接写入现有双轨表示，无新布局分配。502 px 容器减去 17 px 栏间距，等比例的左右轨分得 242 px 和 243 px。三轨重复按原文顺序纵排。
- 保留原连接时限。超时页区分 DNS、TCP 和 TLS，显示相应耗时。TLS 超时附带 IPv4 端点和握手期间 Winsock 成功收发的字节计数，不写入 TLS 载荷。DNS 耗尽时限后直接返回。证书校验、同源与 CSP 规则沿用现有实现。
- 文章单元回归和双主题现代 Windows 原生窗口测试通过，覆盖 Grid 重复与纵排回退、Flex 栏内图文、外链 CSS/CSP、首屏续排、进度与 ETA、布局缓存、HTTP、回环 TLS 1.2 和主机名拒绝。故意静默的回环服务收到 ClientHello 后，两主题约 15 秒报告握手超时，发送 146 B，收到 0 B。两套 Win98-MMX 签名有效，安装副本 SHA-256 一致。灰蓝 `96F49E44993566257DA66B7399234670554341ED1496FB0FC0A3F822CA82F10D`，粉绿 `E2CDAE93EB0E60802FC2F330171F1BFB3A7CC38509402BD50FB77A6CB5077CA0`。[Grid 样张](demo/folio/sample/grid-reader.html) · [窗口截图](output/grid-reader-desktop.png)
- 同时段直连 `jqlang/jq`。第一次两个客户端均在 TCP 阶段超时。随后同一 IPv4 `20.6.7.17` 可达，curl 用约 95 ms 建立 TCP、约 290 ms 累计完成 TLS，返回 HTTP 200，TimeBridge 约 1.6 秒显示页面。最终签名版复跑时，curl 在 TCP 阶段超时，TimeBridge 用 125 ms 建立 TCP，发送 240 B、收到 2944 B，此后握手到期。紧接着重试时两个客户端再次在 TCP 阶段超时，TimeBridge 记录 DNS 16 ms、TCP 15000 ms。间歇抖动的根因仍待定位。[成功轮的桌面首屏](output/github-jq-direct-origin-first-screen.png)
- 仓库首屏仍以纵向导航为主，原站文件区与侧栏未通过验收。已知该站关键外链样式来自跨源 CDN。下一步在可复现的网络条件下核对真正的文件区与侧栏，同时在同源陌生页面推进通用 CSS。新版 Win98 SE 来宾与 PIII 物理机数据待收集。

## 2026-11-30 · 本机 CSS Grid 双轨阅读布局

- 支持 `display:grid` 下两个顺序进入网格的可见元素。两条显式轨道支持整数 `px`、百分比、1–16 的整数 `fr` 和 `minmax(0, Nfr)`。百分比基于网格内容宽度，比例轨道分配扣除固定宽度与列间距后的余量。两条比例轨道共享整数分配，右轨接收舍入余量。单行布局使用 `gap` 的列间距。
- Grid 复用 Flex 双栏的块宽、图片拟合、绘制、选区和链接坐标，首屏续排按整组发布。`fr` 用于阅读布局时采用有界余量分配，完整内容最小宽度计算待实现。超宽、任一轨小于 32 px、显式放置、跨格或超出支持范围的模板按原文顺序纵排。
- `check_article.ps1` 和两套签名 Win98-MMX 构建的现代 Windows 窗口测试通过，覆盖 501 px 容器、三组轨道组合、114×57 像素图片、点击及后退。Flex、图文、表格、外链/CSP、选择器和首屏续排与 ETA 回归通过。安装副本 SHA-256 与构建一致。灰蓝 `0AF07AC4B80508473186191BB2E78F5334C0B38C42DAAD90C402DD221C399B7D`，粉绿 `75C4BDEA8C26F61784AB7F183206405A64DF7038DBA9ECFCE78EBBED68EC13FC`。[样张](demo/folio/sample/grid-reader.html) · [窗口截图](output/grid-reader-desktop.png)
- 同一开发机用无代理 IPv4/TLS 1.2 的 `curl.exe` 直连 `jqlang/jq` 得到 HTTP 200，TLS 累计约 0.25 秒。粉绿 Win98-MMX 构建直连同页仍在握手阶段超时，原因待确认。GitHub 分栏、Win98 SE 来宾和 PIII 实机的验收均待完成。

## 2026-11-30 · 本机双栏内的图文和表格

- 一条定宽、一条填余宽的通用静态 Flex 双栏允许栏内嵌套普通块。排版先确定两栏，再将子盒的百分比、限宽和缩进按实际父盒计算。图片按栏宽拟合一次，表格也按所在盒测列宽；两者沿用双栏独立高度、同一套点击与选区坐标，以及整组发布。过窄仍回退纵排。不支持嵌套 Flex 或任意多栏。
- `nav` 内的列表项到第一次可读文字才提交标记；没有可读内容的关闭菜单不留下空横杠，保留有内容的条目和有序列表编号。两项改动新增的状态有界，不新增堆分配，不改 MMX 或滚动热路径；实机效果仍待计时。
- `check_article.ps1` 和双主题原生窗口回归通过：501 px 容器、180 px 固定栏、17 px 间距、左右子块缩进、表格列对齐、114×57 像素图、右侧定宽、窄栏回退、链接及后退。导航、选择器、外链/CSP、旧 Flex、首屏与 ETA、图文、表格和 Markdown 无回退。签名有效，安装副本 SHA-256 一致：灰蓝 `9164310F12229A534406063BE1CE883EE6EF0015FF081C5C30ED8D6358670186`，粉绿 `3F1EF102F974EA8027738401E30602D5B5233103B2B67DEFB39AEDB5EFCC3A34`。[受控样张](demo/folio/sample/flex-nested-lanes.html) · [窗口截图](output/flex-nested-lanes-desktop.png)
- 冻结新版后，新选 `jqlang/jq` 的粉绿版直连在 TLS 握手阶段超时。`antirez/linenoise` 原始 HTML 本地回放确认空列表标记消失、仓库导航上移，但文件区仍未达到目标分栏。[回放截图](output/github-linenoise-lanes-html-replay-origin-first-screen.png) 不计作原站、来宾或实机验收。下一步将已验证双栏能力用于更多通用 CSS 布局方式，并单独诊断直连失败与原站样式缺失；不启用 GitHub 专属规则，不变更同源/CSP 边界。新版 Win98 SE 来宾及 PIII 实机尚未复测。

## 2026-11-30 · 闭合导航降级与正文锚点

- 本机静态阅读只在 `nav` 内，对 `type=button` 且 `aria-expanded=false`、`aria-controls` 为单一短 ID 的按钮，以及同父级紧邻、ID 匹配的 `div/section/ul/ol` 面板执行闭合降级。开放状态、正文中的控件、不相邻面板及作者有效 `display` 声明不受这一回退影响。闭合面板不输出内容或登记图片；面板自身仍参加 CSS 兄弟匹配。未启用自动展开、跨源样式或 GitHub 专属规则。
- 开头的 16 个已见页内引用可匹配后续的可见块目标，补足旧版只认标题的问题。点击转到同页目标，不发新请求。两项改动均只发生在导航阶段，使用当前解析栈和定额引用表，不新增堆分配，也不改变滚动和 MMX 热路径。
- `check_article.ps1` 及两主题桌面窗口回归通过：闭合/开放、作者覆盖、无隐藏图片请求、块锚点与后退；结构、选择器、外链与 CSP、首屏与 ETA、表格、Flex 均通过。两套 Win98-MMX 签名有效，安装副本 SHA-256 一致：灰蓝 `6A3D6B536CA0D06FB375BC9C52002C0F6992FD6D44B53CDE2734CE868B26E3FA`，粉绿 `F219E8723C10B35A1A687F2DE72F91E15709BF85273C39F1D630182F578251AB`。[受控样张](demo/folio/sample/navigation-panels.html) · [桌面截图](output/navigation-panels-desktop.png)
- 核对 `antirez/linenoise` HTML 和样式时确认：营销下拉依靠跨源 CDN 样式的可见状态规则；现行本机网络策略不加载该样式。新版直连分别在 TLS 握手与 TCP 连接阶段超时。开发机单独取回原始 HTML，用本地 HTTP 回放（无外部样式、无转换器），确认首屏已能看到仓库面包屑和仓库导航；仍有空列表标记、未形成目标分栏。[HTML 回放图](output/github-linenoise-html-replay-origin-first-screen.png) 不计作直连或来宾验收。下一步处理空导航项和通用仓库主栏/侧栏结构，保留站点适配延后及同源/CSP 限制。Win98 SE 和 PIII 实机尚未复测。

## 2026-11-30 · 通用静态表格跨列与像素列宽

- 流式 HTML 解析为简单表格记录 `colspan`、容器和字号。先测普通单元格，再把合并单元格尚缺的宽度分配给跨到的列。绘制、选择和链接点击使用同一组本机像素坐标。整行合并表头不画内部竖线。
- 去掉原生 EDIT 制表位的列宽取整和为其插入的重复 TAB。HTML/Markdown 每个分隔只保留一个 TAB，节省约 27 KiB 静态暂存，不新增堆分配、不改 MMX 内核。超宽、跨行、嵌套、多行单元格或布局失败回退可选读的 `|` 文本，不改写解析结果。仍不是完整 CSS 表格布局；复杂表格与 Flex 混排不作为本批保证。
- 已完成两套 Win98-MMX 签名构建；验签有效，安装副本 SHA-256 一致。灰蓝 `9A086DF079D8D55F0E2F42607A12717B2425138606D08C789E3608E8E6D74CAA`，粉绿 `75329DEE6B210749F8439CC7E2BEA7A89C585FB160B10FB46CD96BA793DF41DD`。`check_article.ps1` 和双主题桌面窗口回归通过：跨列像素、46 px 容器偏移、列对齐、合并链接及后退、窄表降级；普通表格、Markdown、链接留白与缓存失效、首屏续排及 ETA、图文和 Flex 未回退。[样张](demo/folio/sample/table-spans.html) · [粉绿截图](output/table-spans-desktop.png)
- 冻结构建后在现代 Windows 关闭转换器直连此前未测试的 GitHub 仓库 `antirez/linenoise`，取得 20,619 个原生控件字符，找到了 `linenoise.c`。首屏仍主要显示全站导航，仓库分栏验收**未通过**。[直连首屏](output/github-linenoise-origin-first-screen.png) 记录的是原站正文可达，不是 Win98 或排版验收。下一步核对闭合菜单所依赖的 HTML 和 CSS，优先补通用语义与样式，不根据单个 `aria-expanded` 值推断应该隐藏的内容，也不加域名规则。新版 Win98 SE 来宾及 PIII 用时仍未测。

## 2026-11-30 · 本机行内链接盒与表格间距

- 普通段落和可拟合表格中，短链接左右内边距进入实际横向排版，不插入占位字符；链接可随整盒换行，超栏宽长标签降级为普通可折行文字。混合字重仍按同一链接保留外侧内边距。横向 padding 支持 `em`，以当前计算字号折算整数像素。此批不承诺完整行内盒模型：百分比链接内边距、垂直内边距、复杂表格和复杂行内排版未实现。
- 带内边距的行使用发布坐标进行字形绘制、选区及点击；同一份列停止点用于有这些链接的简单表格，不在绘制时重新计算。普通页面沿用原有 EDIT 测量路径。链接内边距与列停止点纳入布局缓存键。新增约 300 KiB 有界静态场地，未增堆分配或修改 MMX 内核；无 PIII 用时数据。
- 双主题 Win98-MMX 构建签名有效，安装副本与构建哈希一致。现代 Windows 原生窗口样张验证 `.6em` 在 20 px 字号下占 12 px，两个相邻链接的背景和留白分别命中正确目标，跨链接拖选不跳转、窄栏换行、表格后列对齐；后退复位。同 URL 只改内边距时旧缓存不命中。首屏续排及 ETA、Flex 链接、表格、图片、外链/CSP 与语义阅读回归通过。[样张](demo/folio/sample/inline-link-boxes.html) · [粉绿截图](output/inline-link-boxes-desktop.png)
- cgit 原站本轮浏览器等待正文超时，宿主独立 HTTPS 探测也出现 TLS 握手失败；未取得新版原站排版证据。GitHub 原站分栏、Win98 SE 来宾、PIII 性能仍待独立验收。下一步补仓库类首屏常用的表格/容器语义和通用样式覆盖，保留同源限制与可读降级。

## 2026-11-30 · 通用 CSS 兄弟组合器与复合属性条件

- 支持相邻兄弟 `+` 和后续兄弟 `~`，与后代、直接子元素组合使用，仍最多三段。文字和注释不截断相邻关系；隐藏元素、空元素、本机读取路径中的正文 `template`、`script` 和 `style` 自身仍参与兄弟关系，模板内容不参与。可省略结束标签的列表项先恢复父级，再收集新项属性。限制在本机静态正文；未实现伪类全集、动态重算或完整 HTML5 树构造。
- 每段最多三个属性条件，须全部匹配。支持存在、`=`、`~=`、`|=`、`^=`、`$=`、`*=` 和 ASCII `i/s`。名称兴趣索引覆盖附加条件，第一项触发规则桶。无效逗号组回滚、HTML 重复属性取第一个值。匹配值最多 63 字节、单属性输入最多扫描 4096 字节；保守跳过可能经 HTML 实体／CR 归一化改变的值，不按原始字节误命中。
- 兄弟组合器通过每个开放父级的固定前缀位集匹配，不回扫已闭合节点、不建立 DOM；位集约 12 KiB，只在有兄弟规则时读写实际用到的字宽。解析发生在导航阶段，不增加滚动路径工作；没有 Pentium III 用时数据。
- 双主题 Win98-MMX 构建签名有效、安装副本哈希一致。`check_article.ps1` 覆盖组合轴、关标签恢复、惰性模板、逗号回滚与第 512 条规则。现代 Windows 的 `selector_flow_window.py` 从同源 HTTP 独立加载 HTML/CSS，测得适用记录缩进 **48 / 72 px**，三处反例均 **0 px**，并验证实际颜色、链接留白、跳转和后退。外链/CSP、结构、Flex、首屏续排和 ETA、资源缓存及 Markdown/表格回归通过。[样张](demo/folio/sample/selector-flow.html) · [双轴截图](output/selector-flow-desktop.png)
- 冻结签名构建后测试此前未收录的 cgit 仓库 About 页；无运行时转换器、无站点规则。粉绿版现代 Windows 能在首屏读到 `cgit Quick Facts` 和 `Features`，但仓库顶部表格仍降级，导航 `aboutsummaryrefs…` 连在一起，整体排版未通过。[直连截图](output/cgit-about-blind-desktop.png) 这是独立仓库样本，不是 GitHub 原站或 Win98 验收。
- 下一步补普通行内链接盒的间距、绘制和命中（包括表格内紧邻链接），继续核对仓库首屏结构；不放宽同源限制。新版 Win98 SE 来宾及 PIII 实机仍待独立验收。

## 2026-11-30 · 本机 Flex 双栏独立行高

- 定宽项和剩余空间项均可使用多个连续字号／行高带。两栏先各自累计垂直高度，再合并文字行和短栏结束处的边界；通栏接在较高栏底部。原文索引不重排，整个横排组测量完毕后才发布到首屏或续排前缀。三链接横排、过窄时纵排和现有带图片回退保留；尚不支持任意多栏、复杂嵌套或 Flex 栏中图片的自适应拟合。
- 保留原有双银行和 4096 行预算：两栏共享起点腾出的索引槽足以记录较短栏的结束位置。绘制从第一个可见区间取仍覆盖视口的行，其余区间只绘制新开始的行；无需为跨多个区间的高行复制像素或重复绘制。无新分配、汇编或硬件用时结论。
- 淡雅灰蓝及粉绿 Win98-MMX 构建签名有效，安装副本哈希一致。现代 Windows 窗口验收左右行高 **64/30 px**、**27/37 px**，通栏位于组合起点后 **182 px**，并验证跨高行滚动的像素一致、方向键、链接留白、跨栏拖选、点击、后退复位及页尾。[样张](demo/folio/sample/flex-independent-lanes.html) · [粉绿截图](output/flex-independent-lanes-desktop.png)
- 两主题同时通过解析、三链接横排、定宽和百分比侧栏、混合块宽、首屏／ETA／缓存取消、文字分级、语义链接、Markdown、图片表格、内外联 CSS 和资源磁盘缓存回归。这些是现代 Windows 执行 Win98 目标构建的证据；新版 Win98 SE 来宾和 Pentium III 933 MHz 实机未测。
- 下一步继续补通用盒模型及选择器、重新尝试陌生仓库。上一轮 GitHub 直连仅确认正文可读，原站分栏仍未通过；本轮无站点规则，也未改变跨源 CSS 约束。

## 2026-11-30 · 省略文档标签、根样式与预编译标题层级

- 通用静态 HTML 开始标签流支持显式或省略的 `html/head/body`。在第一段正文前按源码顺序收集样式；隐含根和正文各只占一个开放元素栈槽，允许 `html > body` 和独立的 `:root` 匹配。根可贡献继承字号、行高、颜色、对齐和空白，不单独生成根盒。关闭段落的 HTML 开始标签不再继承前一个省略 `</p>` 的段落样式。未实现完整 HTML5 树构造及格式元素重建。
- 在静态结构解析路径中，`template` 内容不参与样式、文字、链接、被动请求或 base/meta 判断，嵌套模板仅使用一个深度计数；只有模板的文档也不退回会显示其内容的通用提取器。现有 URL、CSP 和 CSS 同源约束不变。
- 第一级预编译把 `h1`–`h6` 的 32 / 27 / 24 / 22 / 20 / 18 px 默认字号烘焙到原有 UA 规则表，不带入页面正文或坐标。第二级本机排版仍按作者 CSS 优先，并生成绘制、选择、链接共用的位置。没有引入 DOM、浮点或新的分配。没有 PIII 用时数据。
- 淡雅灰蓝、粉绿自然 Win98-MMX 两版已签名、验签，安装副本哈希一致。现代 Windows 原生窗口 `document_structure_window.py` 验证两个文件 GET、模板零请求、共同起点 **42 px**、标题/作者覆盖小标题/正文墨迹高度 **33 / 13 / 19 px**、真实链接与后退。`check_article.ps1`、外链 CSS、缓存、首屏与 ETA、字号、语义、块宽、Flex、图片、表格、本机 JS、WS/WSS、页面包和 HTTP/TLS 窗口回归也通过。[样张截图](output/document-structure-desktop.png)
- 冻结粉绿签名版（SHA-256 `47FC1B5E97FA2E7606AAA9A5B38A5F8427104DE833475AB10F2A157946989317`）后，关闭转换器直连此前未收录的 GitHub `spookylukey/pyastgrep`。窗口取得 4,732 字符，README 能滚动到并呈现标题层级；正文仍位于全站导航之后，首屏和仓库分栏不通过。未引入域名适配。[首屏](output/github-pyastgrep-first-screen-desktop.png) · [README](output/github-pyastgrep-readme-desktop.png)
- 新版 Win98 SE 来宾和 PIII 实机待验。下一步继续扩展通用选择器和盒模型，并验证可在发布期复用的通用组件样式；GitHub CDN 与同源边界仍未解决，不提前宣布原站验收。

## 2026-11-30 · CSP 下的同源外链 CSS

- 将脚本的保守禁用与同源外链样式表分开。只认可有效的 `style-src-elem` → `style-src` → `default-src` 中明确的 `'self'`。同时收到多个策略时全部都要认可，忽略同一策略中重复定义的后续指令；遇到 `sandbox` 仍拒绝。外链样式表继续禁跨源、禁重定向，未实现完整 CSP。脚本与图片限制不变。
- 淡雅灰蓝、粉绿自然 Win98-MMX 最新构建已签名、验签，现代 Windows 回归覆盖四种允许情形和五种拒绝情形，以及拒绝跨域、外链 CSS 属性几何、资源缓存和首屏续排。本机 JS、WS/WSS、页面包与 HTTP/TLS 在两套最新构建复测通过。长页拖选窗口回归一次失败，独立复跑双主题通过，尚未定位该次差异。来宾控制台仍开着上一版本的浏览器窗口，VMware 来宾命令需要登录凭据；未用旧窗口替代新版验收。
- 下一步：在保留同源约束下继续补 HTML/CSS 与通用阅读；GitHub 直连验收仍需决定如何供应合法 CDN 样式。按现有架构，优先验证发布期内置的通用样式资产与本机排版的组合，不把特定页面的布局或正文编进 EXE，也不为该仓库写域名规则。

## 2026-11-30 · CSS 属性选择器、静态资源磁盘缓存与长页首屏

- 本机静态 CSS 支持 `[attr]`、`[attr=value]`、引号值和 `i`、`s`，可与已有标签、类、ID、选择器列表、直接子元素及后代组合。属性名按 ASCII 不区分大小写。每段支持一个属性条件，限 128 个条件和每元素 16 个命中的属性名。只有使用属性选择器的页面才查询属性名索引。HTML 实体及换行归一化后的值比较、其他属性运算符和同段多属性条件仍待实现。
- 同源 CSS、JPEG、PNG 在 `TimeBridge-Resources-v1` 使用各 16 个有界槽位，其中 JPEG 和 PNG 共享一类。命中后向源站发 `If-None-Match`，`304` 且验证信息匹配时复用已校验的原始字节。内容或元数据校验失败时重新取得响应。`private`、`no-store`、`Vary` 和 `Set-Cookie` 响应保守处理。磁盘不可写时继续正常下载。磁盘布局快照仍待实现。
- 4096 个硬换行足以表明自定义行表容纳不了页面。此类页面在首屏发布前直接选择原生通栏，避免续排中途换栏。后续软换行才令行表耗尽时仍由原生回退接管。
- 两套 Win98-MMX 签名版在现代 Windows 跑通 `check_article.ps1`、外链 CSS 属性匹配和 **48 px** 缩进、跨进程资源 `304`、变更后重新渲染、缓存损坏恢复、首屏 **27 行** 与续排 ETA、长页通栏回退、图文、Flex、`.tbp` 及 HTTP/TLS 窗口回归。缓存测试在项目构建目录创建独立临时目录，适配开发机子进程的写入范围。
- 冻结粉绿签名版后直连此前未收录的 GitHub 仓库 `benhoyt/inih`。获得约 13,000 字符，首屏仍把全站导航铺在正文前，仓库分栏未通过验收。单独检查同一原站的响应，HTML 为 291,512 字节，19 个外链样式来自 `github.githubassets.com`，`style-src` 包含该主机。当时的本机阅读在看到 CSP 时禁用外链样式，而且只接受同源样式。下列同源判定更新仍不允许该 CDN。样本构建 SHA-256 为 `D68A8218CAEE73C876E8B2BA1A7CCEB8EDC1A8EA517180B42C3FCE82B38E7093`。[桌面首屏记录](output/github-inih-local-desktop.png)
- 最新构建的 Win98 SE 来宾窗口验收和物理 Pentium III 计时待执行。

## 2026-11-30 · 续排状态与进程内布局缓存

- 首屏可读后，状态栏右侧显示「后续排版」、进度条和 ETA。百分比按已提交的文本单位计算，状态采样间隔至少 100 ms。观察至少两次进度增加且累计 200 ms 后估算剩余时间。完成、导航取消和远距离跳转补齐后自动清除。只刷新右侧 236×31 px，RAM 区和正文由原有路径绘制。
- 固定保留最近一份完成的布局，新增约 309 KiB 静态存储。复查最终 URL、本次正文、已解析的栏位与字形设置、图片位置及尺寸、视口和本机编码。命中时切换坐标表，继续绑定本次导航取得的链接、样式和图像。取消一份未完的布局时，上一份完整布局仍可命中。缓存范围为当前进程。
- 双主题 Win98-MMX 版已签名、验签。现代 Windows 的 `first_screen_window.py` 两主题均采到 12 个前进的条形宽度和 12 个 ETA 区域图样。测试覆盖完成及取消清除、网络重新取得同 URL、布局坐标复用时使用新链接、同 URL 的 CSS 字号变化触发重排。图文、字号、Flex、语义导航、表格、外部样式、RAM 和加载进度窗口回归通过。Win98 SE 来宾和 PIII 实机性能待测。

## 2026-11-30 · 本机首屏发布与续排

- 普通静态 HTML 的本机视觉排版按硬换行切分。首批坐标覆盖视口就显示正文，其余使用 UI 线程的低优先级计时器分批续排。一个隐藏 EDIT 测量控件在批次间复用，字形缓存随字号保留，正文与测量控件各自持有断行索引。Flex 各栏整体提交。终止导航时释放测量控件和当前排版状态。
- 续排追加视觉行及累计高度，保持已提交坐标和当前滚动位置。滚动范围随已排区域扩大。显式远距离滚动和节链接优先补齐所需布局，后退带滚动位置时先算完整布局再恢复。单个很长的无硬换行段落仍属一个测量批次，原生表格仍走同步路径。HTML 解析、CSS 与图片资源准备以及原生 EDIT 文本初始化仍在首屏显示之前完成。续排状态和进程内布局缓存已在后续版本接入，跨进程布局快照待推进。
- 淡雅灰蓝和粉绿自然 Win98-MMX 签名版通过 `first_screen_window.py`。两套均观察到 27 行已显示且末节尚未获得坐标，随后完成 703 行以上。覆盖首屏字号、续排过程中滚动位置稳定、末节跳转与后退、导航取消和同字号长文的 End 键。HTML/CSS 自检和图文、字号、Flex、语义导航、表格、外部样式及定长/未知长度加载进度窗口回归通过。Win98 SE 来宾首屏验收及 Pentium III 耗时待测。

## 2026-11-30 · 本机图文共用排版坐标

- 静态 HTML 解析为每张图片记录容器和源文本位置。图片行与文字行共用累计高度和滚动坐标。文章有图时仍按各块的字号、行高和栏宽排版。相邻无说明图和只有图片的页面也有独立行。图片缓存的像素仅在可见范围内绘制，滚动时复用已解码的缩略图。
- 解析后的容器宽度限制缩略图解码。图片支持 HTML 整数 `width`、`height`，以及作者 CSS 的像素宽高、百分比宽度和 `max-width`。只给一边时使用原图比例，两边都有时使用指定比例。超过上限按比例收缩。百分比宽度以容器的内容宽度为基准。相同来源与尺寸要求共用一个像素面。相邻的不同尺寸复用现有下载缓冲区，分别解码，仍受四图配额限制。窗口回归确认四种尺寸只发出一次图片 GET。根容器沿用 608 px 的图片宽度上限，保留原透明 PNG 的精确缩半路径和最右绿列。
- 带图片的两栏 Flex 暂按文档顺序显示。含原生制表位的表格仍使用原生排版，图片也可显示，链接位置按该次排版重新绑定。双栏各自的垂直坐标和百分比高度尚待实现。图文首屏续排见上节。
- `check_article.ps1` 和 `check_image.ps1` 通过，包括两个编解码器的作者尺寸和 10,000 行 SWAR 标量对拍。淡雅灰蓝和粉绿自然的 Win98-MMX EXE 均已签名和验签。两套构建在现代 Windows 通过 `image_flow_window.py` 和 `local_image_window.py`，核对容器缩放、CSS 覆盖 HTML、百分比宽度、放大、零宽不发请求、大小字行距、相邻图片、替代文字、跨图拖选、链接、后退、页尾、纯图片页及带图表格回退。透明 PNG 奇数边缘、12 MP JPEG、作者与外链 CSS、栏宽、Flex 及表格窗口回归通过。[桌面样张](output/image-typography-desktop.png)
- Win98 SE 来宾图文验收、陌生 GitHub 类页面验收和 Pentium III 实机计时待执行。

## 2026-11-30 · 本机文字块字号与行高

- 普通静态 HTML 文字块支持作者 CSS `font-size` 的 8–36 整数 px，以及 `line-height` 的 `normal`、1–64 整数 px 和至多 8 倍的无单位倍率。级联沿用已有作者规则。无单位倍率随子块字号重新计算，固定行高按像素继承。显示行至少容纳当前字形，最高 64 px。
- 导航时用同一个测量控件按字号和栏宽生成视觉行。预分配表记录累计像素高度，绘制、点击、选区和翻页使用同一份行坐标。字号句柄按需缓存，大字号扩大了抗锯齿暂存区。正文滚动只读取布局结果。
- 当前字号和行高作用于块样式。字形混排、相对字号与自定义制表位继续走现有回退路径。已加载正文图片在后续的图文共用排版中接入。并排栏在各视觉行取较高一侧的高度。
- `check_article.ps1` 覆盖样式优先级、倍率继承和退出子块恢复。两套签名 Win98-MMX 构建在现代 Windows 的 `typography_window.py` 通过固定行高、继承、字号像素、窄栏换行、跨行拖选、点击、后退和页尾验证。32 px 和 14 px 两组字在样张中的实色像素高度分别为 24 px 和 11 px。作者 CSS、外链、块宽、Flex 和表格窗口回归通过。来宾复核与 Pentium III 计时待执行。[桌面样张](output/typography-desktop.png)

## 2026-11-30 · 本机 CSS 媒体查询

- `@media`、`<style media>` 和 `<link media>` 共用匹配函数，支持 `screen`、`all`、可选 `only`、逗号分组及 `and` 组合。`width`、`min-width`、`max-width` 支持 0–4096 整数 px。调用方传入视口宽度，当前固定外壳提供 1024 CSS px。`not`、范围表达式与其他媒体特性待实现。
- 外部样式在收集阶段按媒体条件筛选，匹配规则沿用现有索引、级联和定额。滚动复用已经确定的布局。
- 两套签名 Win98-MMX 构建在现代 Windows 验签通过。`check_article.ps1` 检查 1023/1024/1025 px 边界、组合及嵌套。两套构建均通过 `external_css_window.py`、`author_css_window.py`、`flex_links_window.py`、`flex_reader_window.py`。HTTP 窗口回归核对实际请求记录和内容。
- 已同步用户确认的通用 CSS、本机排版、GitHub 与媒体路线。Win98 SE 来宾复核、GitHub 类样本盲测和 PIII 性能计时待验收。

## 2026-11-30 · 后续浏览器主线架构草案

- 新增 [ARCHITECTURE-NEXT.md](ARCHITECTURE-NEXT.md)，先固定两级预渲染、Win98 本机 CSS 预排版、统一布局快照、GitHub 类陌生页面验收、缓存/动态更新、性能边界和分阶段实施路线。
- 本轮仅交付架构文档供用户审阅；未修改解析器、CSS、布局或渲染代码，未编译 EXE，也未宣称新增功能已经实现。

## 2026-11-29 · 普通网页链接按钮圆角与内边距

- 本机作者 CSS：静态链接支持单个非负整数 px 的 `border-radius`（也可写 `0`），过大半径按当前行高及盒宽收缩。边框、填色、点击和悬停共用整数圆弧行表；不加站点规则，不在滚动时重新解析 CSS。尚不支持百分比、椭圆、多值半径和跨行整体圆角。
- 修正三链接 Flex 横排：原来为内边距预留了位置、也允许点击，却只提交文字宽度的像素。现将两侧内边距一同绘制，文字坐标保持不变。通用 Win98 样张：[按钮检查页](tests/win98-button-check/index.html)。
- 已生成并验签粉绿和灰蓝 Win98-MMX 两版；构建中的 TLS 头文件参数同时兼容 PowerShell 7 和 Windows PowerShell。开发机通过 `tests/check_article.ps1` 和两主题 `flex_links_window.py`（读取圆角、边框、左右内边距的真实像素；检查悬停、圆角外点击、跨按钮拖选和导航）、`flex_reader_window.py`、`author_css_window.py`。未在来宾验收本轮改动，未跑实机或视频基准。

## 2026-11-29 · 本机视频播放设计评审

- [视频模块修订设计](TimeBridge-Video-Design.md)：以 PIII 933 MHz / 128 MB 为基线，在解码前缓冲原始压缩音视频，不采用私有 DPCM 帧池、强制标签写盘或运行时转发器。先验收本地有声样片，再验证 Win98、目标机性能和站点直连。
- 本轮仅交付设计；未修改播放器源码、未编译 EXE，暂无视频播放或性能实测结果。

- 追加三组待测性能对照：按解码负载选轨/非参考图像降载、16 位目标直接输出、按源采样率输出 PCM。仅修订设计，无新增运行数据。

## 2026-11-29 · 正文链接悬停光标

- Win98 来宾反馈：粉绿版按钮样张显示、点击正常，但按钮和下划线链接悬停时没有手形。此前只有页面包画布处理了链接光标，普通网页正文 EDIT 没有处理。
- 正文悬停复用实际点击命中检测，不重绘页面。两主题签名 Win98-MMX 在现代 Windows 通过 `tests/flex_links_window.py`：读取实际系统光标，确认按钮文字、可点击内边距和普通段落链接显示手形，间隙和非链接文字显示 I 形；导航和窄栏回退通过。用户随后反馈「完美」，本项按钮与下划线链接的悬停反馈记为 Win98 来宾人工验收通过；未测 PIII 性能。

## 2026-11-29 · 静态链接按钮盒子首版

- 通用静态 CSS 新增实色 `background-color`/`background`、`border-color`、`border-width` 和水平 `padding` 解析；文章运行记录保留这些链接样式。粉绿/灰蓝两套页面绘制按钮背景和方形边框，横排 Flex 测量、居中和链接命中均计入水平内边距，点击按钮留白也能导航。
- `tests/test_article.c` 检查解析后的背景 `#aabbcc`、边框 `#778899`、1 px 边框宽和 12 px 两侧内边距。两套签名 MMX 桌面版通过 `tests/flex_links_window.py`（按钮左留白导航、三链接间距/目标、间隙不误触、窄屏纵排），`tests/author_css_window.py` 通过；粉绿版直接导航 DeepSeek 首页可读到正文。
- 修正 `win32/build.ps1` 传给 GCC 的 `MBEDTLS_CONFIG_FILE` 字符串宏转义；否则 Windows PowerShell 会剥掉引号而令 mbedTLS 编译失败。两套桌面构建均重新签名。
- 已生成签名 Win98-MMX 版 `build/TimeBridge-Interactive-Elegant-Win98-MMX.exe` 与 `build/TimeBridge-Interactive-PinkGreen-Win98-MMX.exe`。来宾测试样张位于 `tests/win98-button-check/`，可由主机 HTTP 服务提供。尚未在 Win98 SE 来宾或 Pentium III 实机验收。
- 这是基础盒子样式，不代表 DeepSeek 首屏已对齐：尚未实现圆角、透明/`rgba()`/`hsla()`合成、变量颜色解析、SVG 图标、垂直内边距及输入框。

## 2026-11-29 · 响应式三链接横排

- 固定 1024 px 视口下，静态 CSS 支持单个 px 型 min-width/max-width 媒体条件、类名中的转义冒号，以及 gap 引用前面 :root 声明的简单像素变量。三个可容纳的短文本链接按实测文字宽度排在同一行；窄容器保留阅读纵排。这不是完整的 Flex 或 CSS 变量实现。
- 两套签名 Win98-MMX 程序在现代 Windows 通过 `tests/flex_links_window.py`：实际间隙 27 px、点击间隙不导航、三个目标分别收到正确请求、窄容器退回三行。粉绿版直连 DeepSeek，三个入口正文坐标分别为 (256,145)、(433,145)、(564,145)，[桌面截图](output/deepseek-row-desktop.png)。
- 后续按钮盒子基础支持见本文件顶部记录；按钮图标、完整圆角/透明样式、真实输入区、标题字号和首屏纵向留白仍未完成。本版 Win98 SE 来宾和物理 PIII 性能未测。

## 2026-11-29 · 按页面容器宽度展开正文

- 本机静态 HTML 对显式声明宽度的可见 body/main 按父容器、宽度、内边距及 max-width 计算；需要超过 608 px 的页面可使用 960 px 阅读窗口，其余保留默认栏宽。开页时计算，不增加滚动时的 CSS 运算。
- 两套签名 Win98-MMX 版通过现代 Windows 窗口测试 `tests/page_width_window.py`：点宽页右侧链接回到 608 px 普通文章，后退恢复 960 px；受 520 px 父容器约束的 main 不触发扩栏，滚动条跟随窗口。
- 粉绿版直连 DeepSeek，[桌面截图](output/deepseek-wide-desktop.png)，实测阅读窗口 960 px，主标题仍居中。标题字号、纵向留白、横排入口、可编辑输入区与页脚仍未还原。本版尚无 Win98 来宾及 PIII 性能证据。

## 2026-11-29 · 本机正文的逐行对齐

- 静态块支持 `text-align: left/center/right`，在解析时沿块继承，按换行后的实际文字宽度确定每行起点。绘制、拖选和链接命中使用同一坐标，不在滚动时重新量字。带内联图片或原生表格制表符的文章仍沿用原排版路径。
- 两套签名 Win98-MMX 构建在现代 Windows 通过 `tests/text_align_window.py` 和 `tests/external_css_window.py`。独立样张覆盖居中折行、右对齐、子段落恢复左对齐、跨行拖选和单击空白不导航，单击文字链接可导航。
- 直连 DeepSeek：[Edge 1024×648 内容区](output/deepseek-edge-1024.png) 与[本机阅读实拍](output/deepseek-align-desktop.png)。公告和主标题已水平居中；608 px 阅读栏仍限制页面宽度，标题字号、首屏留白、可编辑输入区、横排按钮、背景与页脚未还原。这不是官网整页通过；无运行时主机转换、无域名特判。此版 Win98 SE 来宾和 PIII 耗时未测。

## 2026-11-29 · 静态阅读首屏的透明菜单

- 本机通用阅读路径接受空值或 anonymous 的同源 crossorigin 样式表，沿用跨源与重定向限制。每页固定 CSS 输入预算 128 KiB、最多 512 条支持的规则；没有增加滚动时的 CSS 计算。静态阅读中，透明的绝对或固定定位层不生成正文、链接或图片标记；正常流透明容器保留正文，避免依赖入场动画的页面空白。这是阅读策略，不是完整透明度合成。
- 两套签名 Win98-MMX 版通过开发机窗口回归：81 KB 样式末尾的规则可生效，透明浮层图片未发 GET，可见图片仍有 GET。粉绿版直连 DeepSeek 官网，[桌面截图](output/deepseek-visible-desktop.png)显示公告、标题和入口，下载二维码不再占据首屏。没有域名特判。Win98 来宾待测，PIII 性能未测；响应式首屏布局、输入框和按钮仍未与 Edge 对齐。

## 2026-11-29 · 本机 HTML 表格的可省略结束标签

- Win98 粉绿版首次来宾截图未通过：上表正常，下表三行均呈粗体、两列间是字面竖线且无网格；表后段落仍独立。尚未确认来宾失败原因。
- 新增 `tests/table_peers_window.py`，直接从静态 HTTP 读取同一份双表中文样张。在现代 Windows 上，两套 Win98-MMX 签名版均通过六行正文分列、第二列位置与上下表区域逐像素对照。[桌面粉绿对照](output/table-peers-desktop.png)。此次未改渲染器；来宾复测用 `build/TBPEER01.EXE` 是已测粉绿版的逐字节副本，验签有效，SHA-256 为 `F1EF91D4B25FC532E7740FF3C52C1945303DE5E95A8EE7B54335110AD96B2F3A`。

- 同一张表中开始下一格、行或行组时，按已有关闭逻辑结束上一格、行或行组；不新增 DOM 或滚动时计算。开发机签名解析自检比对显式和省略写法的正文、行元数据及样式范围。
- Win98 来宾粉绿版复测通过：[用户截图](output/table-peers-win98-retest.png)显示 `table-peers.html?check=1` 的两张表均为两列三行，只有表头加粗，时间列对齐，「表格结束。」独立成段。本项仅验收该静态样张；首次失败的原因未确定。

## 2026-11-29 · 本机导航进度与 ETA

- 普通定长响应按实际接收字节显示百分比与本次下载剩余时间；连接等待、未知长度和未计量排版阶段每 200 ms 移动一次指示条，仅重绘 264×4 px。快页保留 300 ms 展示门槛。
- 开发机两主题签名 Win98-MMX 窗口通过 `tests/local_loading_window.py`：定长页面检查到 7/8 种条形、3/4 种 ETA 区域画面；无长度页面均检查到 8 种条形、1 种 ETA 区域画面。
- 用户确认 Win98 SE 来宾的定长与未知长度慢页测试均通过；PIII 性能未测。

## 2026-11-29 · 普通导航支持 8192 字节的网址

- 上限按完整、已编码的 HTTP(S) 地址计，不含结尾 NUL。地址栏保留一字节用于检测超限，提交时提示并留在编辑态。已接通相对链接、重定向、搜索 GET 和历史。HTML/Markdown 原始链接和解析后的目标分别使用 64 KiB 共享空间，空间不足时不创建截断链接。TBP1/TBP2 仍使用单字节长度的链接记录，包内保存相对引用，不必为每条链接预留 8 KiB。
- 开发机 Elegant、PinkGreen 签名 Win98-MMX 窗口回归：本地 HTTP 服务逐字节比对 8192 字节地址的请求目标（含最后一个参数）；地址栏提交 8193 字节未发起新请求。长相对正文链接、前进后退、长 Location 和 GET 表单均验证到达服务端。测试入口：`tests/long_url_window.py`（参数为签名程序文件名）。两主题通过 TBP1 显示与 TBP2 原色、透明度及重启素材复用回归。
- [ ] Win98 SE 来宾延后复核长网址粘贴、选区和提交；PIII 实机内存及导航耗时未测。

## 2026-11-29 · 文章页面包保留插图原色

- 主机从原始图片重新打包：含彩色槽位时输出 TBP2，文字继续使用 TBM1；TBC1 保存逐行去重的 RGBA，整屏及局部绘制共用裁剪后的颜色混合。客户端继续读取 TBP1。未改变既有包或网址长度上限。
- 两主题 Win98-MMX 签名构建在现代 Windows 上验证：红、蓝原色、半透明、全透明与背景符合预期。使用项目内可写临时目录，删去服务端彩色素材后重启，两次请求布局只请求一次素材。使用系统默认临时位置的首次试验未命中重启缓存，原因未定位。复测：`python tests/color_package_window.py Elegant PinkGreen`。
- 全站离线重开（布局缓存）、实际百度 Logo、Win98 SE 来宾及 PIII 性能未在本轮验收。

## 2026-11-29 · 长篇 Markdown 页尾返回

- 在现有两套签名 Win98-MMX 构建上追加窗口回归，未修改浏览器：本机读取含 180 段正文的 GBK Markdown，滚至页尾，实际单击“继续阅读”，确认目标页只新增一次 GET；后退后重新取得手记并比对完整阅读控件文本、首个可见行以及该链接首字坐标。
- 开发机灰蓝与粉绿两版均通过：离开前与返回后，首个可见行号均为 164（从 0 起），链接位置均为客户区 (90, 522)。测试观察到了返回时重新请求原文，未证明离线缓存恢复。编码与导航窗口组每主题共九例通过。
- [ ] Win98 SE 延后复核长文页尾返回；不以开发机坐标为来宾验收条件，只要求返回前后同一位置。本轮未测 PIII 时延。

## 2026-11-29 · Markdown 正文链接与后退

- 本机 Markdown 的单行 `[纯文字](地址)` 已接入文章阅读器的链接范围和 HTTP(S) 地址解析。使用已有导航容量（64 个），滚动不重新扫描 Markdown；不支持带标题的目标、嵌套括号、引用式链接或 Markdown 图片加载。
- 开发机双主题签名 Win98-MMX 窗口回归：GBK 手记中代码示例保持字面文本；点击示例、拖选真正的“下一篇”均不产生目标请求，拖选形成非空选区。单击链接只请求一次目标页，后退恢复手记正文；未请求图片。两个主题各通过八个编码和页面用例。
- [ ] Win98 SE 来宾延后验收以上点击、选区、返回动作。本轮没有长页阅读位置或 PIII 性能数据，不计作陌生原站验收。

## 2026-11-29 · 旧编码 Markdown 独立阅读

- 静态 HTML 和 Markdown 共用下载线程的旧编码转换入口。UTF-8 和纯 ASCII 正文仍直接解析；旧编码转换失败时保留原文字预览。没有扩展 Markdown 语法或增加滚动时的工作。
- 现代 Windows：Elegant、PinkGreen 签名 Win98-MMX 版各通过八个 `tests/media_charset_window.py` 窗口用例。新增 GBK `text/plain` 的 `/notes.md?rev=1` 与 Windows-1252 `text/markdown` 的 `/western-notes`；阅读控件返回正确标题、空行与正文，未残留 `#`、星号或反引号。该断言不检查实际字重像素。
- [ ] Win98 SE 延后检查旧编码 Markdown 的文字、标题和代码字形。未做陌生原站验收或 PIII 转码计时。

## 2026-11-29 · 旧编码 HTML 保留文章排版与正文链接

- 对 HTTP 已识别为 CP936 或 CP1252 且含非 ASCII 字节的静态 HTML，在下载线程按块转换为文章解析器使用的 UTF-8。转换空间不超过源字节数的三倍加终止符；解析后释放，滚动时不再转换。失败沿用原文字预览，不改变 JS 启用条件。
- 现代 Windows 的 Elegant、PinkGreen 签名 Win98-MMX 构建各通过 `tests/media_charset_window.py` 的六个窗口用例。新增 GBK HTML 将首个汉字放在字节偏移 2047；两版均显示完整“跨界中文”，测得与下一段相差 32 px，单击“下一篇”后收到 `/legacy` 请求并显示目标正文。该用例未覆盖 CP1252 HTML 或低内存失败路径。
- [ ] Win98 SE 延后复核相同 GBK 页的中文字形、32 px 缩进与单击导航。未做陌生公网盲测或 PIII 转码计时。

## 2026-11-29 · HTTP 正文类型与编码参数

- HTTP `Content-Type` 现在从参数中按完整名称读取 `charset`，忽略其他参数引号内的分号和转义引号；类型名称后的空格或制表符不会再导致 HTML 被拒绝。未提供可识别编码时仍用 UTF-8，未新增内容类型。
- 现代 Windows：两个签名 Win98-MMX 构建各通过 `tests/media_charset_window.py` 的五个本地 HTTP 窗口用例。验证三种 UTF-8 中文正文、显式 GB2312 正文和不可读 XML 错误提示。未做公网盲测或性能计时。
- [ ] Win98 SE 延后验收：在来宾地址栏分别访问带空白、带引号扩展参数的 UTF-8 页和显式 GB2312 页，核对中文字形与原文。

## 2026-11-29 · 本机文章的 box-sizing

- 在已支持的横向文字块中，`border-box` 的显式 width/max-width 包含左右 padding，`content-box` 仍为默认且不继承。auto 可用宽度不重复扣 padding。未实现边框宽度或绘制。
- C 回归验证 400 px 父栏内的 50% 宽度、百分比 max-width、auto 和非继承行为。现代 Windows 双主题签名版窗口实测：居中、左右各 20 px 内边距的两段，border-box 和默认 content-box 首字分别位于 126 和 106 px。既有窄栏、跨行选区、续行点击与图片缩放回归通过。
- [ ] Win98 SE 延后验收：打开静态样张 `direct-child.html`，`Border sizing` 应比 `Content sizing` 靠右 20 px。此样张不计入陌生原站验收；PIII 性能未测。

## 2026-11-29 · 本机静态正文的百分比左右边距

- 左右 margin、padding 的单项和简写支持整数 0–100%。复用已有包含块宽度的整数换算，不增加每个盒子的存储；垂直边距未实现。
- 文章 C 回归验证：在 401 px 父栏上，左侧 10% 外边距和 5% 内边距共占 60 px，右侧 3% 和 4% 共占 28 px，内容宽度为 313 px；另测 auto 居中和空间不足回退。两套签名 Win98-MMX 版在开发机窗口中测得 `Inset paragraph` / `Restored paragraph` 首字位置均为 66 / 6 px，窄栏交互回归通过。
- [ ] Win98 SE 延后验收：打开原静态服务器的 `direct-child.html`，最后两段只有第一段缩进。这是受控样张，不计入陌生原站验收；PIII 未计时。

## 2026-11-29 · 本机 CSS 双类匹配

- 普通文章的一个选择器段可带两个类，或一个 ID 加一个类，可选标签前缀。保留已有的三段上限和整组无效回退。第二个类按完整 token 区分大小写，类顺序不影响匹配；只对候选规则核对额外类，不在重绘时重算。
- 开发机文章回归已覆盖缺类、近似类名、同元素重复类、ID 与类的两种书写顺序以及六个类与 ID 的优先级。两套签名 Win98-MMX 版的窗口测试均测得双类与单类段落首字横坐标 **54 / 6 px**。原有子元素、选区、续行点击和图片缩放回归通过。
- [ ] Win98 SE 延后验收：在原静态服务器打开 `direct-child.html`，末两段中只有 `Both classes` 应缩进 48 px。这是受控样张；未将它计入陌生页面验收，未测 PIII 性能。

## 2026-11-29 · 冻结签名版：陌生 HTML 原站的命名色验收

- 先核对构建目录与实际安装目录的 EXE，SHA-256 均一致：Elegant `B6761E9A307AD954443B3AC2048FB31256531D094659D2D4CFA0ACA6754BEEAB`；PinkGreen `C3293A4E36BD249E567584B1A1ADA6C96E1C7CD543C9B282802E97023F3C6C10`。随后选择此前项目未引用的 W3C CSS1 `https://www.w3.org/Style/CSS/Test/CSS1/current/test531.htm`。未改浏览器、重编或加域名规则。
- 两主题均从临时工作目录运行，关闭转换器并直连原站。预先指定检查 CSS 源码、类规则段落、行内样式段落三个位置，以首词区域的纯 `#008000` 像素数区分；现代 Windows 两版结果均为 **0 / 70 / 70**。复测：`python tests/independent_named_color.py`（依赖原站可用）。
- 仅验收表格前的命名色及其应用范围，不代表整页布局、直接子元素组合符或 XHTML 已通过原站验收。Win98 SE 可延后手验同页：示例代码保持正文色，下方两句均为绿色。未测 PIII 性能。

## 2026-11-29 · 本机 CSS 命名色与原站样张对照

- 冻结旧版后选取 WPT `css/CSS2/selectors/child-selector-003.xht`。开发机灰蓝版直连 `wpt.live` 遇到 DNS 11001；保留 `application/xhtml+xml` 的本地回放也被原有内容类型检查拒绝。两项均不计为通过。
- 保持正文不变、将回放类型单独改为 `text/html` 后，旧版能显示标题，但标题区没有所声明的绿色。新版本机 `color` 解析支持 148 个不透明命名色，不区分 ASCII 大小写，保留原十六进制路径和无效声明回退；只在解析声明时二分查表。
- 开发机文章 C 回归通过；两套新签名 Win98-MMX 版的同一 HTML 回放均在标题区测到 343 个 `#008000` 像素。复测：从上述原站保存原始文档，再运行 `python tests/named_color_origin.py Elegant <本地样张路径>`，粉绿版参数为 `PinkGreen`。这是颜色回归，不是独立原站或 XHTML 合规验收。
- [ ] 待验收：选取以 `text/html` 提供且客户端能直连的未见页面，复核作者样式；Win98 来宾和 PIII 时延均未测。

## 2026-11-29 · 本机 CSS 直接子元素匹配

- 普通文章支持 `A>B`、`A > B` 及与后代组合符混用，总计最多三段。按页新增 24 字节传播掩码；开元素栈不增大，不回扫祖先，不构建 DOM。文章回归发现并修复了复用样式表时传播位跨页残留的问题。
- 开发机：`tests/check_article.ps1` 通过，含混合链、非法规则组及兄弟隔离。两主题签名 Win98-MMX 版均通过 `tests/column_box_window.py`：声明左边距 32 px 的直接段、嵌套段、容器外段首字横坐标分别为 **38、6、6 px**。这是受控样张，不计作新的陌生原站验收。
- [ ] 延后 Win98 SE 验收：从原有静态样张服务器打开 `direct-child.html`，第一段应比后两段缩进 32 px，后两段左边缘应对齐。PIII 未计时。

## 2026-11-29 · 陌生原站的作者 CSS 几何验证

- 沿用上轮记录的粉绿和灰蓝签名 Win98-MMX 构建（本轮复核 SHA-256），未修改浏览器或增加域名规则。两版在现代 Windows 上关闭转换器直连 `https://www.w3.org/Style/CSS/Test/CSS1/current/test5521.htm`。
- 首次运行前固定局部判据：样张声明 `P {margin-left: 20px;}`，第一段与预格式 CSS 示例之后的普通段落，应各比示例首字符靠右 20 px。两版客户端坐标均为 `26 → 6 → 26 px`，通过。[窗口测试](tests/independent_css_origin.py)。这不是整份 border-left 测试通过；未比对边框、背景或嵌套表格。
- [ ] Win98 SE 延后检查：直接打开同一原站，对比 CSS 示例及前后普通段落的左边缘；若原站内容改变，先核对声明。PIII 实机性能未测。

## 2026-11-29 · 冻结构建的独立原站阅读验证

- **样本与隔离**：先记录两个发布 EXE 的 SHA-256，再选择项目没有使用过的 W3C 文章 `https://www.w3.org/Provider/Style/URI`。安装目录的实际 EXE 与构建目录哈希一致；为每次运行使用临时工作目录，关闭转换器。未修改客户端或添加域名规则。完整哈希及操作见 [签名窗口回归](tests/independent_article_origin.py)。
- **首次结果**：现代 Windows 上粉绿、灰蓝版分别直连并显示文章，阅读控件返回 17,157 个字符。滚至行号 6，切到内置阅读页后按后退，正文与首次读取一致，位置恢复到 6。
- **同构建复测，不计第二个盲样**：实际点击文章末段的 `Structure of your work`，两套主题均显示含 `Keep this structure.` 的目标文章。后退回到原文，阅读控件首个可见行号均恢复为 314（从 0 计）。
- **证据范围**：验证独立 HTTPS 静态阅读、正文导航和历史位置；没有比较逐行布局或字体，也未覆盖复杂 CSS、来宾运行和 PIII 性能。下一份盲样需另外验证作者 CSS 的实际几何位置。

## 2026-11-29 · 独立阅读交付目标与续行点击回归

长期验收目标：关闭转换器，给冻结的签名构建一个开发时未使用的网址；若页面只依赖声明支持的 HTML/CSS，正文、换行、导航、选区与历史位置应在本机正确工作，不补域名规则。开发样张不计入盲测。

- **已修复**：按下续行链接后，未携带左键状态的移动消息会误取消点击，并可能改变双栏选区。本轮在旧签名版注入该消息，原文索引命中但没有发出目标 GET；新版忽略此类移动对拖选的影响。真正按住左键拖开再返回仍取消跳转。
- **已验证**：粉绿和灰蓝签名版在现代 Windows 各连续通过两轮 `tests/flex_reader_window.py`。未取得早先偶发超时的消息跟踪，不能确认历史事件均由同一原因造成。
- **下一项**：冻结和列出独立阅读支持范围，分开记录受控回归与未见页面的首次结果。随后依据失败类型推进通用排版、交互与本机动态数据；另行跟踪书签、资源条等外壳待办。
- [ ] 延后 Win98 SE 验收：在右栏第二行蓝字上按住、拖入栏缝、返回蓝字后松手，应不跳转；随后原地单击同一字，应只打开一次下一篇。PIII 时延与空闲 CPU 独立测量。

## 2026-11-29 · 本机双栏：整数百分比侧栏

- 左右两侧均可指定整数百分比宽度，另一侧伸展。百分比以当前 Flex 容器内容宽度为基准，在排版时取整，再扣栏缝并把余宽给伸展项。任一侧不足 32 px，保留纵向阅读。
- 开发机双主题签名 Win98-MMX 窗口回归通过：居中 401 px 容器的 30% 取 120 px，17 px 栏缝后正文占 264 px；同页验证两种顺序，7%（28 px）验证纵向回退。既有定宽样张首次运行再现了一次中文续行点击超时，重跑通过，原因未确定。
- [ ] Win98 SE 延后验收：沿用下节服务器，在来宾打开 `flex-percent.html`；西岸目录在左、东岸目录在右，目录应等宽，页脚“索引完”恢复页首左边缘；右栏续行链接应能打开下一篇。未测 PIII 耗时。

## 2026-11-29 · 本机双栏：目录可放在右侧

静态文字文章的两个直接子项中，一个声明定宽、另一个声明 `flex-grow:1` 或 `flex:1`，现在不再要求定宽项排在前面。保持 HTML 原文顺序，不实现 `row-reverse`。开发机已用粉绿、灰蓝两套签名 Win98-MMX 版通过左右目录、中文续行命中、栏缝、跨栏选区、过宽右栏回退和既有单栏混合宽度窗口测试。未运行 Win98 来宾或测量 PIII 性能。

**Win98 SE 延后验收清单**（可分次勾选）：使用本轮签名版、本机阅读模式；开发机运行 `python -m http.server 8083 --directory "E:\Ai files\TimeBridge-Browser\demo\folio\sample"`。在来宾打开 `http://开发机IP:8083/` 后选择下列样张。

- [ ] `flex-full-row.html`：`Source directory` 和 `Project overview` 同排；`Repository heading` 独占一行，下一行仍并排；`Narrow overview` 换到下一行。点击 `Project overview` 后返回，核对栏位不变。继续检查 `Chained directory` 与 `Chained overview` 同行，`Source order first` 和 `Source order second` 按原文先后纵排。
- [ ] `flex-reader.html`：左侧“本期目录”和右侧“清晨的河岸”同高起排，“本期完”在较高栏下方并恢复页首左边缘。
- [ ] `flex-right.html`：左侧“潮水退去之后”和右侧“随刊目录”同高起排；目录链接在右栏内折行，“来信完”不挤进侧栏。
- [ ] 两页分别跨栏拖选：选区连续、松手不跳转；单击栏缝也不跳转。只点目录或正文中第二行的蓝色链接时打开下一篇。
- [ ] 后退：返回原页，双栏与阅读位置恢复；切换另一主题确认选中文字仍清晰、底色符合主题。失败时记录主题、页面、点击位置和截图即可。

## 2026-11-29 · 本机 Flexbox 首版：定宽导航与伸展正文

- 普通静态文字文章可并排显示两个直接子项：左栏固定 px，右栏 `flex-grow:1`，支持单值像素 `gap`。不按域名匹配。方向非 row、换行、空间不足或几何超限时沿用纵向阅读，不是完整 Flexbox。
- 原文顺序用于选区和复制；固定容量的视觉行索引用于绘制、鼠标、上下键与滚动。页脚接在较高一栏之后。滚动不重建断行，沿用既有 MMX 字形路径。
- 现代 Windows 主屏 200%（192 DPI）；双主题签名 Win98-MMX 真实窗口已验证目录与正文同排、中文续行链接、栏缝、跨栏选区、后退及左右高低栏；单栏混合宽度和 Markdown 表格回归通过。首次自动点击超时一次，后续重复未复现，原因尚未确认。没有变更开发机缩放，也没有测量跨显示器 DPI 切换。
- 样张 `demo/folio/sample/flex-reader.html`；测试 `tests/flex_reader_window.py`。Win98 SE 来宾本批验收、陌生 URL 盲测和 PIII 实机性能仍待完成。

## 2026-11-29 · 原生 Markdown、简单文档表格与大页面读取

- **缺陷与修复**：DeepSeek 搜索指南返回 HTML，原阅读器用 ` | ` 拼接单元格；现在可容纳的简单 HTML 表格按列测宽，用原生字符坐标绘制表头、分格与 AA 文字。同一机制用于直接导航的 UTF-8 Markdown 表格，另支持标题、粗体及行内/块代码。不宣称完整 Markdown、CSS 表格或控制台交互支持。
- **容量**：普通 HTML/文本/MD 的源响应不再卡在 256 KiB，新上限 2 MiB。单下载线程复用已有图片缓冲，在被图片请求覆写前完成文本解析。图片、页面包、CSS 未放宽；静态文章正文预览仍限 28,000 UTF-8 字节，大响应不进入本地 JS 路径。
- **验证**：现代 Windows 双主题签名版真实窗口验证 Markdown MIME/扩展名、表头边线、三列实际字符坐标；定长、分块、连接关闭三种响应的 900 KiB 注释之后仍显示正文，恰好 2 MiB 通过，超过上限的定长响应拒绝。[回归](tests/reader_table_window.py) · [Markdown 效果](output/reader-table-desktop.png) · [抓取的 DeepSeek 源 HTML 回放](output/billing-table-desktop.png)。开发机粉绿版另直接访问两个公网 URL，能看到 DeepSeek 的计费表、OpenCode Go 的公开介绍文字。没有测试登录或购买。
- **来宾状态**：上一批多种块宽的 Win98 SE 排版与交互已由用户确认（见下节）；本批粉绿版 `reader-table.md` 已通过 Win98 SE 来宾显示验收：[用户截图](output/reader-table-win98-pinkgreen.png)可见三列表头、价格列两行对齐、行内 `count` 与独立代码块 `a | b`，竖线未误作分列。此截图不验证公网 HTML 或响应大小；DeepSeek 计费表、OpenCode Go 公开页和超过 256 KiB 的受控响应仍待来宾验证，PIII 性能仍待硬件。

## 2026-11-29 · 未知站点本机排版（五）：同一文章中的多种块宽

- **交付**：`Mode=Local` 的普通静态文字文章可让上下排列的块各按自己的宽度折行。页首通栏、正文居中、嵌套引文更窄，退出引文后恢复正文栏，页脚恢复通栏。复用同一套作者 CSS 和横向 content-box；不按域名或样张匹配，也不是左右并排的多列布局。
- **性能与交互**：流式记录有几何声明的容器和生效范围；相邻同几何合并。只有实际出现多种栏宽才额外创建**一个临时 EDIT**，逐段取真实软断点后释放。滚动、拖选和点击共同查询已算好的行表与字符位置，不再解析 CSS，也不写入显示用换行。两张常驻定长坐标表合计 152,768 字节；没有新增汇编或 PIII 加速数字。
- **主机证据**：C 用例验证嵌套、同胞恢复、隐藏内容、几何记录满后仍保留全文。[双主题真实窗口回归](tests/block_widths_window.py)在同一篇中测得五段起点依次为 `6 → 84 → 185 → 84 → 6 px`（相对阅读控件）；实际蓝色像素、跨块拖选及主题选色、窄栏外空白、第二行链接、长页滚动和超过 4096 行时整页一致回退均通过。[粉绿桌面截图](output/block-widths-desktop.png)。上一批中文行首标点与单栏图文双主题回归通过。
- **范围与待验收**：遇到已加载的内联图片、保留的制表符或超出行表容量，仍按共有外层栏宽排版，不只画半篇。两套主题都要区别现代 Windows 回归与 Win98 来宾回执；真正陌生页盲测、PIII 实机耗时仍待验证。[样张](demo/folio/sample/block-widths.html)与[测试说明](win32/README.md#本机盒模型第二批)。

- **Win98 SE 来宾（粉绿）**：[用户截图](output/block-widths-win98-pinkgreen.png)显示页首页脚对齐、引文收窄、正文恢复；用户确认从正文拖入引文可形成连续选区、松开不导航，点引文左侧空白不跳转，单击第二行蓝字打开下一篇。

## 2026-11-29 · 本机静态正文：修复窄栏中文标点断行

- **问题与修复**：同一份 [280 px 窄栏样张](demo/folio/sample/column-box.html)，旧版在现代 Windows 的真实 EDIT 中复现了来宾所见的两处错误：第一段的 `。` 被挤到下一行行首，最后一段的 `。` 单独占一行。新版不动 HTML、栏宽或字距，而是让控件在可容纳范围内选合适的软断点。句末放不下时，前一个字随标点一起换行。
- **代价与范围**：在发布本机静态文章时索引字符边界，使用两个固定位图，共 15,008 字节；不建立 DOM，不改原文字节、链接或选区偏移。覆盖常用中文开闭标点，不等于完整 Unicode 换行实现。仅为合适的静态正文安装回调，JS 更新、地址栏及页面包不走这条路径。
- **已验证**：[C 单元测试](tests/test_article.c)覆盖 CP936 双字节、UTF-16 代理对、连续标点、回调子串及长度边界。现代 Windows 两套签名 MMX 构建（均 `Valid`）的[窗口回归](tests/column_box_window.py)验证原文、软行开头、实际栏宽、跨行拖选、留白不导航、第二行链接可点与下一页栏宽恢复；外链 CSS、内嵌作者 CSS、语义正文、文章阅读测试也通过。[修复后粉绿桌面截图](output/column-kinsoku-desktop.png)。
- **Win98 SE 来宾（粉绿，断行通过）**：[修复后用户截图](output/column-kinsoku-win98-pinkgreen.png)显示第一段续行以「行。文字」开头，末段以「转。」收尾，两处句号均未单独换行。截图验证排版；修复后拖选与点击有桌面回归，尚无新的来宾操作回执。
- **后续**：PIII 实机性能及陌生页面盲测仍待验证。后续盒模型重点是同一文档流中的宽、窄兄弟块各按自己的栏宽换行。

## 2026-11-29 · 未知站点本机排版（四）：单栏正文的横向盒模型

- **交付**：普通静态正文可应用 `width`、`max-width`、左右 `margin` / `padding`，包括左右 `auto` 居中。容器宽度以父级内容栏为基准。从 `body` 至共同包住所有可见内容的块容器，最多组合 8 层；不是给某个域名指定栏宽。可见同胞不在窄块内时，不把该块宽度错误套到整页。逐块多栏宽、垂直边距与边框未交付。[固定范围与来宾步骤](win32/README.md#本机盒模型第一批)。
- **实现**：用一次打开页面的流式扫描保留共同的容器链，在已有固定缓冲内解析列宽。UI 线程取原阅读控件的格式矩形；正文发布前写回最终内容矩形。实际换行、字符索引、命中与拖选共用原生 EDIT，不插空格或伪换行；绘制每行只写实际栏宽，缩图在发布前按该栏宽生成。未新增汇编，无 PIII 实测加速数据。
- **现代 Windows / 双主题证据**：签名状态均为 `Valid`。C 用例通过层叠、百分比、auto、简写、嵌套/同胞、过窄回退。[窗口测试](tests/column_box_window.py)测得默认内容横区间 `[6,602)` 变为 `[176,456)`（280 px），跨行蓝色链接的像素、跨行拖选、点击第二行、左右留白未导航、下一页还原默认栏宽均通过；另验证 700×80 图片按新栏宽缩为 175×20。旧内嵌/外链 CSS、普通语义正文、旧图文/图片双主题回归通过。[粉绿桌面截图](output/column-box-desktop.png)。
- **Win98 SE 来宾（粉绿，首屏）**：[用户截图](output/column-box-win98-pinkgreen.png)确认窄栏生效，标题、正文续行和跨三行的蓝色链接左侧对齐。另见中文断行缺陷：第一段第二行以 `。` 开头，末段最后一行仅 `。`。中文行首标点避让待修；不能用手改样张或插入空格掩盖问题。
- **Win98 SE 来宾（粉绿，交互）**：用户实测确认：跨行拖选和单击左侧空白均不跳转；单击第二行蓝色链接打开下一篇，并恢复正常栏宽。右侧留白仅有桌面回归证据，不计为来宾实测。
- **待办**：优先修复上述中文行首标点问题，修复后回归跨行选区和链接命中。已知样张不计陌生 URL 盲测；PIII 实机计时仍待硬件。下批目标：同页并列于文档流的宽、窄兄弟块各自换行，而不改变页眉、页脚。

## 2026-11-29 · 未知站点本机排版（三）：同源外链 CSS 与后代选择器

- **交付**：普通本机静态 `body` 在后台解析显式 `head` 的内嵌与同源外链 CSS，保持源码顺序；相同资源在一次导航内只下载一次，重复引用仍在原位置参与层叠。再次独立导航重新获取，不引入跨页持久样式缓存。后代选择器支持最多三段空格连接的简单选择器，各属性仍分别比较优先级。无新域名规则、预制网页或新汇编。
- **性能与边界**：只在开元素时查散列表、传播祖先匹配位，不为每条候选规则向上遍历、也不在滚动时匹配 CSS。上限为 4 个不同同源请求、32 个表来源、16 KiB 原始缓存与 16 KiB 累计解析预算、96 个选择器。仅接受 `text/css` 且不跟跳转，失败保留阅读正文。完整条件见 [Win32 说明](win32/README.md#本机作者-css第二批)。
- **现代 Windows 验证**：两套 Win98/MMX 产物签名均为 Valid；[窗口测试](tests/external_css_window.py)按四段文字的实际 RGB、两台本地 HTTP 服务的请求日志验证范围隔离、重复引用只发一个 GET、最后一个内嵌表覆盖、换页重取更新样式；另验证拒绝跨源、跳转、错误 MIME、过大响应及 CSP/不支持的 base 场景。C 单元测试验证同名祖先不能自匹配、同胞与省略闭合的列表项不串样式；两主题的上批作者 CSS、语义文字及旧图文窗口回归均通过。[桌面截图](output/external-css-desktop.png)。
- **Win98 SE 来宾（粉绿，已知样张通过）**：[页面截图](output/external-css-win98-pinkgreen.png)显示区域内链接蓝色加粗、区域外棕色，重复外链规则为绿色、末尾内嵌规则为暗红色。[服务端日志](output/external-css-win98-http.png)在 15:54:08 记录同一次打开的 `GET /external-css.html` 和唯一一条 `GET /external-scope.css`，均返回 200。确认该样张上的作用域、层叠顺序和单次导航下载去重。
- **待验收**：冻结后的陌生页面盲测和 PIII 性能尚未验收。下一批聚焦盒模型（块宽与内外边距），不是对所有现代网页的兼容承诺。

## 2026-11-29 · 未知站点本机排版（二）：网页自己的 CSS，初版

- **上批来宾回执**：用户确认点击「下一页」在 Win98 上进入另一篇文章，[截图](output/semantic-flow-next-win98-pinkgreen.png)。这验证了第一批已知 HTML 样张的跨页点击，不当作这次 CSS 或陌生网址验收；不据此确认后退位置。
- **源码**：普通本机静态正文在读取显式 `body` 时应用 `head > style` 和元素 `style`，按属性处理 `!important`、行内样式、选择器优先级与源码顺序；文字色、字重和空白处理可向下继承。支持常见简单选择器，`display:none` 的后代不发布正文、图位或链接。无新增域名规则。详见 [固定范围](win32/README.md#本机作者-css第一批)。
- **开销**：打开页面时才解析 CSS，以键的散列表找到候选规则；页面调色板用既有 8 字节样式片段中的空余位索引，不增加每段字节数。滚动时不再匹配选择器。保持 MMX 字形路径，本批不新增汇编，无 PIII 实测提速数据。
- **主机验证**：粉绿和灰蓝 Win98/MMX 发布版均已签名验签。C 回归覆盖属性胜负、子级继承、隐藏链接、保留空格、容量上限和换页清理。两套主题均通过 [CSS 窗口像素测试](tests/author_css_window.py)、普通正文拖选/点击/后退和旧图文窗口回归；[桌面样张截图](output/author-css-desktop.png)。
- **Win98 SE 来宾（粉绿，已知 CSS 样张首屏通过）**：[用户截图](output/author-css-win98-pinkgreen.png)与样张一致：父段及子项均为绿色粗体，特定子项蓝色，带 `!important` 的子项暗红；下一段恢复正常字重，指定文本另起一行，隐藏文字未出现，空格和第二行缩进可见。此图只验证静态外观，不计作陌生网址盲测、链接点击或物理机性能证据。
- **待验收**：在 Win98 SE 上用同范围的陌生静态页做独立验收。外链样式表、后代选择器和宽度/边距等盒模型尚未实现；底部旧链接选择框仍待主题化或迁入菜单。

## 2026-11-29 · 未知站点本机排版（一）：普通文档流、语义样式与正文链接

- **交付**：独立模式可直接排显式 `body` 下的普通静态正文，不要求 `article`、已知域名、转换器或随 EXE 分发的页面。保留页眉导航和页脚；支持标题、段落、列表、术语及解释、代码和行内链接。单击可跳转，拖选不会误开链接；已登记的标题锚点与后退不需重新下载。完整边界与来宾步骤见 [Win32 说明](win32/README.md#未知站点普通正文--第一批冻结范围)。不计作者 CSS、完整 HTML5 或参考浏览器像素对齐。
- **性能设计**：连续正文批量复制，普通文本不占样式记录；最多 512 个 8 字节语义片段。显示时二分定位可见片段，不在滚动时重解析。全 ASCII 检查的 C SWAR 在 x86 反汇编中是每次检测 4 字节；保留标量尾部。未增加手写汇编，尚无 PIII 速度数据。
- **独立原站验证**：先冻结构建，再选取未用过的 [W3 历史首页](https://www.w3.org/History/19921103-hypertext/hypertext/WWW/TheProject.html)。首次直连虽可读，但定义项没缩进：原站声明 ISO-8859-1，实际 HTML 全是 ASCII，进入了纯文本路径。按字节修复通用编码判定，没加域名规则。修复后在现代 Windows 上以粉绿签名版直连，检查标题、定义项缩进及实际点击 `hypermedia` 后下一篇的正文；[测试](tests/semantic_flow_origin.py)通过，[窗口截图](output/semantic-flow-w3-desktop.png)。这是发现问题后的复测，不是新构建的独立盲测。
- **主机回归**：两套 Win98/MMX 产物均已签名验签。C 解析器、[双主题窗口测试](tests/semantic_flow_window.py)、旧文章与图片测试通过；粉绿版复测本机 JS 更新和末行选区通过。旧搜索首页用例串行测试时曾一次读到不符合断言的 Logo 像素；独立重跑通过，测试已改为最多等待 2 秒观察相同颜色再检查精确宽度，双主题再通过，未确认初次失败原因。
- **Win98 SE 来宾样张首屏（粉绿）**：[用户截图](output/semantic-flow-win98-pinkgreen.png)中，两条导航链接同行，`onclose` 有浅底，两个术语加粗、解释缩进，有序列表与代码换行可见。底部英文系统链接下拉框与中文主题不一致。此证据只覆盖已知样张首屏，不验证拖选、点击、后退、页脚或陌生站点。
- **待办**：Win98 SE 来宾在该签名版上选择另一份符合冻结范围的陌生页面，对照参考截图检查文字顺序、分段、缩进及链接命中。PIII 耗时待硬件；下一批补网页自己的 CSS，先做选择器、层叠与继承，再做盒模型。

## 2026-11-29 · 调整开发优先级：通用 HTML/CSS 先于新增站点适配

- 已把未知网址、无需域名规则、Win98 本机排版的验收口径写入 [开发规范](AGENTS.md)。下一批先做普通 `body` 下的块/行内混排与语义文字，再补网页自身的 CSS。百度、MDN 保留为已知回归样本。
- 本次是规划调整，未改渲染代码、未重建 EXE，不新增功能完成度或来宾验收记录。

## 2026-11-29 · 修复已配置的转换器抢先接管百度首页

- 来宾反馈：截图状态栏 `Online page package`，灰色 Logo、单列链接。这是页面包路径，不是本机图片解码结果，不能凭截图判断具体 INI、环境变量或 EXE 版本。
- 新版在解析 HTTPS 地址后、询问转换器前选择路由：百度根地址进入官方 HTTPS 简版；该简版及同站 `/s` 查询直连，不向转换器发送关键词。其他普通文章与显式 `.tbp` 保持原策略。
- 双主题 Win98/MMX 签名版在现代 Windows 通过[真实窗口回归](tests/search_route_window.py)：转换器启用时，公网首页有红蓝像素，搜索进入 `/s?...wd=TimeBridge`，直接打开简版也进入本机面板；这三步转换器零请求，对照普通 URL 正常命中转换器。待 Win98 来宾复测；这不是结果页正文的验收。

## 2026-11-29 · 百度作为非文章首页的独立阅读验收样本

- **本轮交付**：本机从源 HTML 读取导航文字及 URL、Logo、GET 表单字段和目标；导航同行排版，按图像声明宽度直接做行式彩色缩放，按回车或按钮发起编码后的 GET。用户输入不经过主机转换器。不嵌入百度 Logo、固定搜索参数或网页截图；独立模式只为百度根地址选用实际的同站 HTTPS 简版入口。不改旧 `.tbp` 灰度协议。[来宾测试方法](win32/README.md#百度首页与本机搜索表单验收)。
- **公网实测（现代 Windows 运行粉绿 Win98/MMX 版）**：地址栏输入 `https://baidu.com/`，显示 `https://www.baidu.com/baidu.html` 的真实首页。[窗口截图](output/search-home-https.png) Logo 区域按色差阈值测得 3,535 个红色、2,219 个蓝色像素。实际提交 `TimeBridge` 导航到 `https://www.baidu.com/s?ie=utf-8&f=8&rsv_bp=1&rsv_idx=1&tn=baidu&wd=TimeBridge`，本次结果页未提取到正文，**不计搜索结果兼容通过**。
- **可重复验收**：双主题签名版由验签启动器通过[窗口测试](tests/search_home_window.py)。使用大于 256 KiB 的未预编译样张，检查链接位置及点击、缩图宽度/颜色、输入 `中文 +&` 的实际 GET、回车/按钮、后退及拒绝跨源表单。解析器也通过真实 HTTP 首页快照（14 个字段、声明宽度 270 px）与旧文章回归。
- **待验收**：Win98 SE 来宾此次首页与提交、搜索结果兼容、PIII 耗时。此次没有宣称通用 CSS、完整 HTML5 或任意搜索站支持。

## 2026-11-29 · 本机文章阅读：开发机预编译 CSS 与首批站点规则

- **交付**：双主题 Win98/MMX EXE 已签名验签。开发机编译[阅读 CSS](design/reader/common.css)及[站点规则](design/reader/sites.json)，不固化网页内容。客户端从原始 UTF-8 HTML 单次扫描正文、章节、代码与图位；找不到正文根走原阅读器。已识别的本机脚本继续走原 JS 路径。[来宾验收步骤与限制](win32/README.md#本机文章阅读规则与验收)。
- **性能取舍**：仅扫描当前站点的选择器，定位标记按文档顺序记录；菜单优先列章节。后段章节及插图有预留标记空间，章节迁移不发新 GET。重复图片引用共用已解码像素，滚动不解析 HTML 或重采样。新增 4 个固定缩略图缓冲共约 2.23 MiB，图片仍在正文发布前串行读取；尚无 PIII 计时数据。
- **站点验证分级**：现代 Windows 运行粉绿 Win98 构建，直连 MDN 中文 WebSocket 和 EventSource，实际阅读窗口分别读到 `binaryType` 与 `readyState`。中文维基 Windows 98 原站 HTML 快照提取到「系統需求」及 `Intel 80486`，客户端公网连接超时。阮一峰两种合成模板通过，但请求原站教程返回 403，未验收；RFC 未测。
- **自动回归**：[C 解析器](tests/test_article.c)覆盖晚出现的章节、上限、原站快照与模板回退；[双主题窗口](tests/article_profile_window.py)覆盖新文章、代码缩进、3 个图位仅 2 次图片 GET、同页章节前进后退无 GET、跨页返回恢复位置。 最终两份签名产物另通过旧版大图像素与本机 JS 窗口回归（含动态更新期间末行选区）；粉绿版重新直连上述两篇 MDN 正文通过。
- **Win98 SE 来宾反馈**：粉绿版已显示 MDN 中文 WebSocket 的「事件」章节，用户确认后退回到原阅读位置。截图同时暴露正文层级问题：标题、定义项和行内代码均按普通正文绘制；不能将导航通过视为排版通过。
- **百度首页截图（页面包路径）**：状态栏为 `Online page package`；Logo 呈单色，导航链接纵向堆叠。现有 TBP1 文章转换器将插图转为灰度遮罩，链接分块按单列排版。本截图不作为本机 HTML 解析或 JPEG/PNG 解码的失败证据；独立模式首页布局与搜索表单需另测。
- **待验收**：本机文章的视觉层级与多图样张仍待分别验收，不沿用旧版 JPEG/JS 的来宾证据。Pentium III 到货后测冷启动首屏、含图与无图文章耗时及峰值内存，决定是否需要首屏优先或按视口取图。

## 2026-11-29 · 本机 JPEG/PNG 缩略图接入普通网页阅读

- **源码**：[行式解码与滤波](src/image.c)已接入下载工作线程、静态 HTML 首图及图片直接导航。JPEG 先用整数 IDCT 选择 1、1/2、1/4 或 1/8 解码；非交错 PNG 逐行解码，透明像素先合成到主题底色。精确缩半（含奇数末边）使用 RB/GA SWAR 四点一次舍入，其他缩小比例用整数面积权重。只保留目标图、固定行工作区、压缩输入及解码器内部工作内存，不构建原尺寸 BGRA 帧。内容 SHA-256、格式与主题底色相同可复用上一张缩略图。滚动仅绘已有像素。
- **范围**：第一张静态图按同源规则载入；脚本页不插图，避免破坏动态文字槽。网络、源尺寸和目标缓冲均有界；渐进 JPEG、交错 PNG、多图内联及磁盘缩略图缓存未实现。`.tbp` 保持原显示路径。[范围与来宾步骤](win32/README.md#本机大图阅读验收)。
- **现代 Windows**：两主题 Win98/MMX 构建均已签名验签；[窗口测试](tests/local_image_window.py)检查正文插图、透明细线、奇数右/下边、800→608 整行像素、12 MP JPEG、滚出并返回不再 GET，以及坏图保留正文。[C 对照](tests/test_image.c)覆盖 10,000 组独立行、Alpha、奇宽、单行、护栏、取消和截断。粉绿另通过导航/TLS、JS 更新与选区测试。页面包持久缓存回归在默认临时目录未通过（旧 EXE 同样失败），改用项目内独立可写目录后通过，确认第二进程只取变化素材。
- **Win98 SE 来宾**：粉绿版直接打开 `http://192.168.64.1:8084/local-large.jpg`，4000×3000 样张的蓝底、浅色线纹和橙色矩形均可见；[截图](output/local_jpeg_win98se_pinkgreen.png)中图像区域实测为 320×240，保持 4:3。此项通过。
- **Win98 SE 来宾内联 PNG**：粉绿版打开 `local-images.html`，[截图](output/local_png_win98se_pinkgreen.png)中的 608×240 区域逐像素核对：上部 608×30 为蓝色，下部 607×210 均为 RGB(227,143,151)，最右 1×210 为 RGB(20,200,35)。与 1215×479 源图按主题背景合成再缩半的预期一致，奇数边缘验收通过。
- **待测性能**：Pentium III 物理机首屏耗时、峰值内存与缩放耗时。


## 2026-11-29 · Win98 SE 本机 WebSocket 手动推送验收通过

- 粉绿版来宾（192.168.64.128）于 13:29:04 请求 `local-ws.html`，源站接受 `/scores` 握手并发送 `0 : 0`。页面打开后手动输入 `9 10`，13:29:14 源站向同一来宾发送新比分，页面显示「已连接」和 `9 : 10`。[来宾画面与源站日志同屏](output/local_ws_win98se_push.png)
- 验收覆盖明文同源 WS 推送至本机 JavaScript 并更新正文，不是预设回放。来宾 WSS、断线后的页面表现以及 Pentium III 性能不在本次证据范围内。

## 2026-11-29 · 本机 WebSocket 来宾首屏排查（验收前记录）

- 来宾已显示比分页静态 HTML，但用户看到「等待比分 / 正在连接」。旧样张把「正在连接」作为静态原文，不能据此判断脚本或握手启动。宿主机直接访问当时正在运行的 `192.168.64.1:8083`：原始样张匹配、HTTP 200、同源 WS 握手成功并收到 `23 : 31`。此结果不代表来宾连通。
- 已更新样张区分未运行脚本、缺少 WebSocket 接口、构造失败、等待握手、连接失败和正常断开；源站日志显示客户端地址、握手和已发送比分。没有改动客户端 EXE。双主题签名版均通过桌面 WS/WSS 回归，包括脚本策略回退、缺少接口和握手失败。需重启原宿主机源站以加载修改，再由来宾 F5 比对页面状态和日志。

- 来宾新版样张明确显示「本客户端没有 WebSocket 接口」，同轮源站日志仅见来宾的 HTML GET，尚未建立订阅。已提供 [TBWS98.exe](build/TBWS98.exe) 以区别于旧快捷方式：与粉绿 WS 候选逐字节一致，3,559,504 字节，已验签并以该文件名通过桌面 WS/WSS 窗口回归。待来宾直接运行此副本复测。

## 2026-11-29 · 本机同源 WebSocket 只读推送首版

- **源码：** 普通 HTML 的经典内联脚本能直接建立同源 WS/WSS，Win98 客户端接收文本、执行 `onmessage`，使用既有文字槽更新页面，不使用转换器。网络工作线程负责握手校验、文本分片、Ping/Pong 和 Close。单条 4 KiB；只在现有读取缓冲中已有完整短消息时，最多四条合批通知，保证回调顺序；UI 处理不过来时工作线程等待，不建无界消息队列。WSS 使用现有证书校验和 TLS 栈。
- **现代 Windows 实测：** 两主题 Win98 MMX 签名候选分别通过 [WS/WSS 窗口测试](tests/local_ws_window.py)。每页只取一次 HTML、建立一次升级连接。测试服务器开页后生成随机比分，两个客户端都局部更新且保持 70 行正文页尾；17 条连续消息的 JS 回调按顺序执行。另覆盖分片与 Ping/Pong、服务端关闭、错误握手、跨源拒绝、离页关闭空闲连接，并回归本机定时回放、末行选区。手动样张服务器通过真实标准输入推送 `37 12`，粉绿客户端显示 `37 : 12`。
- **待验收：** [Win98 SE 来宾手动步骤、样张和接口边界](win32/README.md#本机-websocket-比分验收)。本轮不包含 `fetch`、发送应用数据或自动重连；没有 Pentium III 实测的吞吐、延时或 CPU 占用数字。

## 2026-11-29 · 正文末行拖选不再退回系统高亮

- Win98 SE 来宾粉绿版选到最后一个句号后出现系统深蓝底、白色硬边文字。[用户截图（修复前）](output/local_js_win98se_eof_selection_before.png)。在现代 Windows 上拖选到同一页面末尾也复现了系统蓝、白二色。
- 当原生 EDIT 无法返回文末插入点坐标时，改用当前正文字体实测末行文字宽度（含尾随空格），令主题选区在文字末端停止，并沿用同一套过采样字形。普通正文更新路径不变。
- 双主题 Win98 MMX 候选已签名、验签。现代 Windows 窗口回归覆盖正向拖过文末、反向拖选、比分变化后选区仍在；像素断言检查主题底色、字缘过渡和末端空白。用户已确认粉绿修复版在 Win98 SE 来宾复测通过：拖选正文末行至文末后，选区不再退回系统高亮。

## 2026-11-29 · 普通网页正文改用 20 px 过采样字形

- 用户的 Win98 SE 粉绿版截图已显示比分、回放 27 和下一段分别占一行。[来宾截图](output/local_js_win98se_lines.png)
- 原生阅读控件此前用 12 px 界面字体直接绘字。现使用独立的 20 px 字体，在可见更新行上复用 4 倍过采样、固定字形缓存和主题文字色。缓存不足或遇到制表符时，该行保留原生绘制。UTF-8 代码页的现代 Windows 使用 Unicode 阅读控件，避免在汉字字节中间换行。
- 双主题签名版在现代 Windows 上通过标题分行、字缘覆盖率、动态更新和 70 行页尾保持测试。两版的标题区域均测得 17 种像素颜色。灰蓝版另通过在线导航、滚动恢复和本地 TLS 回归。[粉绿版原始比分样张](output/local_js_reader_20px_desktop.png)。
- 用户在 Win98 SE 来宾使用粉绿版 `TimeBridge-Interactive-PinkGreen-Win98-MMX.exe` 打开 `local-js.html`，确认 20 px 正文字体干净细腻，页面持续更新。截图中比分为 `1 : 0`，「回放 10」独占一行。Pentium III 实机计时待测。[来宾验收截图](output/local_js_reader_20px_win98se.png)

## 2026-11-29 · Win98 SE 断服回放验收

- 用户在 Win98 SE 来宾用粉绿版打开 `http://192.168.64.1:8082/local-js.html`，关闭静态服务器后，已打开的页面继续更新。截图记录到回放 10。本次验证覆盖页面内置数据和本机 JavaScript 定时器。[验收截图](output/local_js_win98se_replay.png)
- 修复初始为空的动态段落与下一段共行。首次提取正文时将段落分隔符放在可替换文字范围之外，空 `span` 仍可行内更新。另修复现代桌面上多字节文字的替换位置，首次创建阅读控件时测量选区单位。
- 灰蓝及粉绿 Win98 MMX 修复版均已签名、验签并通过现代 Windows 窗口回归。一次 HTML GET 后，更新的比分独占一行，回放序号与后文分行，行内槽保持行内，70 行页尾位置保持。修复版在 Win98 SE 上的换行和物理机计时待复测。

## 2026-11-29 · 首次访问时在 Win98 客户端绑定动态文字

- 直读原始 HTML 时记录元素 ID、可见正文范围和控件位置。网页初始化时执行一个经典内联脚本，保存定时器函数。一次回调内对同一槽位的写入合并，只有最终改变的文字进入 EDIT 替换操作。通过 INI 的 `[Prerender] Mode=Local` 可沿用旧 Endpoint 配置并选择直读。
- 现代 Windows 上使用两套已签名 Win98 MMX 客户端。测试站收到一次原始 HTML 请求，比分和第二个文字节点在客户端更新，比分宽度改变后仍停在 70 行测试正文的页尾。测试覆盖脚本异常和 CSP 保留原文，灰蓝版通过 HTTP、TLS、导航和滚动回归。
- [本机验收步骤](win32/README.md#独立模式的本机脚本与文字槽)。样张使用本机定时器回放数据。此处验证的是本地回放；本机 WebSocket 后续进度见本页顶部。fetch、完整 DOM 及目标机计时不属于此次回放验收。

## 2026-11-29 · VMware 网卡上的 H5 验收环境

- 已在 VMnet8 的 `192.168.64.1:8081` 更新转换器并启用 `/sample/h5.html`。主机通过此网卡请求 H5 布局，依次收到 601 字节 TBP1、空正文 304 和更新后的 601 字节 TBP1。
- Win98 SE 来宾正在运行，旧比分页持续轮询。H5 样张在来宾内的比分切换和页尾保持待确认。

## 2026-11-29 · H5 源站图片恢复

- 在现代主机复现了队徽首次请求返回 503 后，即使图片恢复，内容未变化的动态页仍停在替代文字的问题。转换器现在为请求失败的同源图片单独安排重试，首次间隔 2 秒，连续失败时加倍，最长 60 秒。活动读者的轮询触发重试，图片恢复后复用原有内容块发布更新。
- 主机回归先取得含替代文字的阅读页，随后在同一份 DOM 上取得恢复后的图片布局。源 HTML 只请求一次，队徽请求两次。比分更新、条件请求、WebSocket 重连及空闲回收回归通过。

## 2026-11-29 · H5 比分局部重绘的目标机基准

- Win98 签名测速程序已加入比分样张的两份布局，固定在同一页尾位置双向切换。计时前逐像素检查每个方向的局部更新与整屏重绘一致，并确认两次比分的可见画面确有差异。
- 现代 Windows 上完成三组计时。单次内存绘制耗时中位数为整屏 151.2 µs、局部 1.75 µs。[原始 CSV](build/h5-score-bench-4b034e33e5b24185a2fd82969ef1b9af/pixel_bench.csv)。目标物理机到位后可运行同一 EXE 采集对应数据。

## 2026-11-29 · JavaScript / WebSocket 动态阅读首版

长期目标是在 Win98 SE、Pentium III 933 MHz / 128 MB 上稳定阅读由现代主机转换的动态页面。依次以主机协议回归、双主题窗口逐像素回归、Win98 SE 来宾和目标物理机验证。

- 现代主机为显式登记的只读 H5 页面保留 Chromium 会话。比分样张由 JavaScript 接收同源 WebSocket 消息并更新 DOM。客户端沿用已有签名 MMX 版、条件请求、缓存及局部更新协议。
- 主机协议测试确认 HTML、队徽各取一次，一条 WebSocket 连接连续接收比分。未变化时返回 304 并跳过编码。改变比分仅产生一份新素材。另行断开上游连接后，样张自动重连并恢复，相同比分生成相同布局。空闲会话会被回收。
- 粉绿、灰蓝签名 Win98 候选在现代 Windows 窗口通过 H5 回归。页尾更新像素差异为 17×25，局部更新与整页重绘逐像素一致。素材请求返回 503 时保留旧画面，重试成功后更新。离开实时页后停止轮询。
- [H5 验收步骤](win32/README.md#javascriptwebsocket-动态页面)。本样张的 Win98 SE 来宾验收待执行，旧版服务端定时刷新样张已经通过。Pentium III 性能等待硬件到位。

## 2026-11-29 · 实时比分页局部更新

- 支持在当前标签后台轮询声明同页定时刷新的 HTML。双缓冲页面通过校验后发布，正文只重绘可见的变化槽位，缓存复用已校验素材。[验收步骤](win32/README.md#实时文章的局部更新)
- 两个已签名 Win98 MMX 候选在现代 Windows 真实窗口验证。滚至比分样张页尾后，未变化的版本返回 304。模拟素材请求失败后仍能阅读原页，重试成功仅获取一份新素材。比分更新前后视口像素差异位于 17×25 像素范围，更新后的截图与同位置整页重绘逐像素一致。切换到静态文章后，轮询停止。
- 原有中文预渲染、回退、历史位置、页面包与持久缓存回归通过。用户已在 Win98 SE 来宾确认比分自动切换正常，更新后画面仍停在页尾。Pentium III 性能待硬件到位。

## 2026-11-29 · 网页加载进度与 ETA

- 网页导航等待 300 毫秒后在正文区显示双主题进度卡。校验并安装每个素材槽后更新计数，缓存命中也计入完成数。至少一个下载素材完成且素材阶段耗时达到 200 毫秒后，用实际耗时与完成比例估算剩余时间。等待主机排版时显示 `ETA --`。
- 两个已签名 Win98 MMX 候选在现代 Windows 使用限速样张验证了排版状态、计数、进度条和 ETA。首屏及缓存像素回归各连续通过三次。Win98 SE 来宾的页面 ETA 待复测。[粉绿截图](output/page-eta-PinkGreen.png) · [灰蓝截图](output/page-eta-Elegant.png)

## 2026-11-29 · 普通网页返回阅读位置

- 用户在 Win98 SE 上报告普通中文文章返回时显示首屏。现代 Windows 运行旧粉绿候选，复现了第二页「回到第一篇」链接丢失离开位置，工具栏后退测试通过。
- 客户端点击链接回到同标签的直接来源页时，新访问记录继承离开时的滚动位置。加载途中刷新或切换页面会保留待恢复的位置。
- 两个已签名 Win98 MMX 候选在现代 Windows 上逐像素验证工具栏后退、正文返回链接、后退加载途中刷新均恢复原页尾。原有页面包与缓存回归通过。用户在 Win98 SE 来宾复测后确认已返回第一页页尾，[截图](output/article_win98se_return.png)可见「下一页：比较两条边缘」链接。

## 2026-11-29 · 地址栏选中文字的抗锯齿

- 旧粉绿版用 `ExtTextOutA` 重画选中文字，网址取样区测得 0 个中间覆盖级。新版在固定大小的地址栏 DIB 上复用现有 4 倍过采样字形缓存，在主题底色上绘制整段可见文字。
- 两套已签名 Win98 MMX 候选在现代 Windows 真实地址栏均测得 15 个中间覆盖级。取样区域在全选与取消选中时的覆盖率逐像素差值不超过 3/255。全选、局部选择、拖选、键盘扩选和替换均通过。Win98 SE 来宾外观待复测。

## 2026-11-29 · 普通网页打开时预渲染与主题地址栏选区

- 现代主机可将无预置槽位标记的静态中文 HTML 文章、插图和相对链接转换为阅读版。Win98 候选通过同目录 INI 启用，沿用双主题网页加载骨架、内容摘要缓存和历史位置。转换失败时按原网址尝试文本阅读。[配置与测试](win32/README.md#普通-html-打开时预渲染)
- 地址栏使用原生 EDIT 的字符位置绘制主题选区。双主题已在现代 Windows 测试全选、局部选区、取消选择、拖选、Shift+右箭头及替换文字。[粉绿预览](output/address-selection-PinkGreen.png) · [灰蓝预览](output/address-selection-Elegant.png)
- 已发布两个签名的普通 Win98 MMX 候选。真实地址栏回归验证加载骨架、两篇普通中文文章、相对链接、后退恢复、跨页素材复用和服务不可用时的回退。既有样张的逐像素及持久缓存测试在双主题通过。本轮新增功能待 Win98 SE 来宾实测。

## 2026-11-29 · 在线预渲染页面包与缓存

- 现代主机已生成两张独立样张，布局分别为 1374 和 347 字节，引用 7 和 3 个素材，共用同一幅插图。Win98 候选按需下载布局与素材，复用本地原生字库、主题色和视口增量绘制。[样张目录](demo/folio/site/) · [发布与复测步骤](win32/README.md#在线预渲染页面包与缓存)
- 以已安装的双主题 Win98 候选在现代 Windows 上做真实窗口回归。远程样张首屏与页尾的 1024×648 像素均与内置 `about:folio` 一致，点击页尾进入第二页，后退恢复原位置。
- 冷缓存访问两页共请求 9 个素材。重启后在相同地址发布更新，正文与链接位置生效，素材总请求数增至 10。错误摘要进入错误页。磁盘不可写时采用内存复用。
- 两主题 Desktop、Win98、Win98Smoke 均已签名发布，原在线阅读、细滑块及离线 Smoke 回归通过。用户在 Win98 SE 来宾中打开在线 `specimen.tbp`，首屏可见标题、正文、两枚字形及 `Online page package` 状态。[首屏截图](output/package_win98se_specimen.png)。
- Win98 SE 来宾首次请求 `specimen.tbp` 和 7 个素材。随后 5 次仅请求页面包，均返回 200，其中 3 次发生在主机 HTTP 服务重启后。[来宾画面与请求日志](output/package_win98se_cache_log.png)。
- 用户在 Win98 SE 中从样张页尾打开 `edges.tbp`，日志显示仅请求 2 个新素材。后退时仅请求 `specimen.tbp`，阅读位置恢复到第一页页尾。[返回位置与请求日志](output/package_win98se_back.png)。
- Win98 SE 来宾磁盘缓存验收通过。用户确认退出并重启 TimeBridge 后，打开样张只新增 `GET /specimen.tbp`，字形插图正常显示。随后两条页面包请求由用户点击触发。[重启后的页面及请求日志](output/package_win98se_restart.png)。Pentium III 实机计时待硬件到位。

## 2026-11-29 · 在线阅读滚动条

- 用户在 Windows 98 中成功打开 HTTPS 示例页。[更改前的用户截图](output/web_win98se_example_before_scroll.png)
- 在线正文在一屏内显示完整时隐藏滚动条。长页使用主题色细滑块，支持拖动、点击轨道翻页、滚轮、键盘与历史位置恢复。
- 双主题 Win98 候选在现代 Windows 通过短页及 400 行长页回归，覆盖隐藏、滚轮、翻页、拖至页尾和后退恢复。两主题 Desktop 和 Win98 版均已签名发布。新滚动条在 Win98 来宾内的外观待复测。

## 2026-11-29 · 在线导航与网络层

- 用户确认 Win98 SE 离线交互验收通过，已归档[粉绿样张页尾截图](output/folio_win98se_interaction.png)。按用户安排，Pentium III 实机性能测试等待硬件到位。
- 地址栏支持 HTTP/HTTPS GET，使用后台线程复用 Winsock 和 mbedTLS，保留证书验证。在网页间导航或切换到内置页时丢弃过期结果。阅读视图显示正文、下载字节数、错误信息和可选择的网页链接。首版面向文本与简单 HTML。
- 已构建、签名并安装两主题的 Desktop、Win98、Win98Smoke 六个 MMX 程序。修正了 TLS 库的 `_vsnprintf_s` 导入，Win98 构建改用 `_vsnprintf`。两个旧系统入口 Smoke 在现代 Windows 上均返回 0。
- 在现代 Windows 上，以粉绿 Win98 候选的原生地址栏实际访问公网 `https://example.com/`，从阅读控件中取得响应正文。本机测试站覆盖 TLS 1.2 成功、主机名不匹配被拒绝、HTTP 重定向、分块正文、链接与后退、截断响应报错以及慢请求被新请求替代。[测试脚本](tests/web_navigation.py)
- 新版在 Win98 SE 来宾中的在线访问尚待实测。在线预渲染资源包和跨页缓存仍待实施。[构建与测试说明](win32/README.md#在线阅读)

## 2026-11-29 · 本机签名发布与 Win98 导航自检

- 应用、诊断、Smoke、Win98Smoke 和像素工具共用签名发布步骤。当前账户已信任项目开发证书。本次 14 个已安装 EXE 的签名状态均为 `Valid`。
- Windows 将项目目录中的测试 EXE 和快捷方式判为 Zone 3，两者均继承低完整性标签。构建现在将已验签副本同步到 `%LOCALAPPDATA%\TimeBridge\bin`。用 Windows Shell 从本机区域打开 `test_pixel_band_x86.exe`，269 ms 内退出，返回 0。
- 双主题 `Win98Smoke` 使用旧系统入口，在现代 Windows 主机上自检返回 0，覆盖页尾链接、后退和标签切换时的滚动位置恢复。Win98 来宾内的导航自检与 Pentium III 计时仍待执行。

## 2026-11-29 · 桌面 Smoke 发布者签名

- 已核对截图中的淡雅灰蓝 Smoke 程序，Authenticode 状态为 `NotSigned`。构建脚本新增 `-SigningThumbprint`，从当前用户证书库使用指定证书，验证签名后输出到 `build/signed/`。
- 已验证截图对应的 C 版能够重建，传入不存在的证书指纹时构建报错。本机缺少项目发布证书，签名成功路径与目标 Windows 上的启动提示待验证。[使用方法](win32/README.md#桌面自检程序的发布者签名)

## 2026-11-29 · 粉绿字体样张通过 Windows 98 SE 显示验证

- 用户在 VMware Workstation 的 Windows 98 简体中文第二版中运行粉绿主题的 `about:folio`。阅读进度为 86% 时，截图可见中文「字形样张」标签、状态栏、字母插图及图注、英文正文和页尾阅读链接。
- 后续验收包括在 Win98 SE 点击页尾链接、后退恢复阅读位置，以及在 Pentium III 933 MHz 上测量整屏和增量绘制耗时。
- [用户实测原图](output/folio_win98se_vmware_pinkgreen.png)

## 2026-11-29 · 本地网页预渲染与坐标对齐

- 地址栏输入 `about:folio` 打开字体样张。帮助页列出了地址。页面有两行长标题、跨首屏的插图、原生正文字形和可点击的页尾链接。支持滚轮、Home/End、翻页、后退与标签切换时恢复位置。
- 现代主机对 1024×1149 的离线 HTML 排版，导出槽位、92 个词的位置和链接边界。两次烘焙产出的 C 资源和 JSON 清单哈希一致。静态遮罩压缩数据占 21,274 字节，另有 543 个行索引及布局记录。正文复用应用字库。客户端重用视口 DIB，使用已分配的颜色查找表，不保存整页位图。
- 两主题 MMX 构建和淡雅灰蓝 C 对照版的桌面自检均返回 `0`。每个构建的首屏与页尾各 1024×648 像素，均与对应主题的主机参考逐像素一致。32 次跳转与整屏重建一致，实际命中区域与 DOM 链接矩形一致。原阅读页自检也修正了等待工作线程完成时界面状态可能尚未刷新的竞态。
- Ryzen 9 9950X 桌面测试中，同一页在 0 和 48 px 两个位置间往返，三组样本的单次内存绘制耗时中位数为整屏 107.3 µs、增量 29.5 µs，约 3.64 倍吞吐。计时范围是 DIB 像素搬运与绘制。两套 Win98 候选已构建，Win98 SE 运行和 Pentium III 性能待验证。
- [淡雅灰蓝截图](output/folio_elegant.png) · [粉绿自然截图](output/folio_pinkgreen.png) · [原始基准](build/folio-final-b774c7b9f82e4fa0b939e29d641eacaf/pixel_bench.csv) · [烘焙与验证](win32/README.md#离线预渲染网页)

## 2026-11-29 · 网页预渲染顺序

- Phase 4 先验证本地资源。现代主机解析 HTML、生成网页骨架与槽位数据，Win98 客户端读取资源并在首屏就绪后呈现网页。
- 客户端可以分块处理内容记录，按槽位补齐后续视口。首次访问时如果缺少该页预渲染资源，先显示通用加载状态。
- 当前完成了应用启动屏和内置阅读页。网页预渲染与槽位加载仍处于规划阶段。

## 2026-11-29 · MMX 开发基线与项目状态

- `win32/build.ps1` 省略 `-Pixels` 时构建 MMX 版，产物带 `-MMX` 后缀。`-Pixels C` 和 `-Pixels X86` 可用于定位混合或搬运差异。无 MMX 的 CPU 与短字形行使用 C SWAR 混合。
- 已用默认参数重建淡雅灰蓝、粉绿自然的 Win98 候选和桌面 Smoke。两套默认 MMX Smoke 均返回 `0`，显式指定 `-Pixels C` 的淡雅灰蓝 Win98 候选可构建。
- 已完成离线阅读工作流，包括定点排版、像素带缓存、中文 UI 字体栈、双主题启动屏、自绘菜单、地址输入、标签和各标签的浏览历史及阅读位置。地址栏当前支持 `about:reading`、`about:blank`、`about:help`。
- Win98 SE 中文 VMware 已验证较早的淡雅灰蓝静态版。当前 MMX 候选的启动切换、中文输入、标签和菜单交互、双向滚动及退出待 Win98 SE 复测。Pentium III 933 MHz 上的性能待实测。
- 实时资源栏、书签、现代主机侧 HTML 处理、网页骨架与槽位加载、TCP/TLS/HTTP 接入待实现。启动屏已接入，网页骨架是后续功能。

## 2026-11-29 · 双向像素搬运与 MMX 混合

- 完成 i686 汇编像素搬运和可选 MMX 字形混合。大偏移重叠移动使用逆序分块和块内正向复制。MMX 用 CPUID 检查支持，保留目标 A 字节，短行和无 MMX 环境回退到 C SWAR。本阶段提供了 C、X86 和 MMX 三种构建。
- 两主题各三种后端的 Smoke 和 Win98 候选均编译通过。桌面 Smoke 全部返回 `0`，同主题的阅读页、菜单和两张启动屏 BMP 哈希一致。混合回归覆盖全部 256 级覆盖率和 20,000 个随机案例，带缓存 12 项回归及 10,070 例搬运差分全部通过。
- Ryzen 9 9950X 的桌面微基准按三个批次吞吐的中位数比较。滚轮向下的搬运约 **1.02×**，向上的搬运约 **3.48×**，字形混合约 **1.35×**。这些数字针对像素内核。Win98 SE 兼容性和 Pentium III 933 MHz 的速度待目标机复测。
- 反汇编未发现 XMM 或 SSE fence 指令。MMX 指令只出现在 MMX 版及微基准，应用的导入 DLL 列表与 C 版相同。
- [构建与实机测速命令](win32/README.md#像素汇编构建与测速) · [桌面微基准原始 CSV](build/pixel-final-2486b1ba665b4924bc27446c7d43e659/pixel_bench.csv)

## 2026-11-29 · 双主题几何菜单

- 右上角三点菜单改用 C 绘制，沿用各主题的底色、方角细边、悬停色和 Noto Sans SC 字体栈。保留新建标签、关闭标签、阅读演示、帮助和退出五项操作。CP936 下显示中文菜单，快捷键单独右对齐。
- 菜单使用独立的 224×176 像素 DIB，像素区占 154 KiB。悬停只重绘菜单，收起时重新呈现主画布。菜单展开时拦截会落到标签栏的鼠标操作，支持上下键和 Enter，也可通过 Esc、再次点击触发按钮、点击外部或失去焦点收起。
- 两主题的桌面自检均返回 `0`，覆盖五项操作、满五标签时禁用新建、遮挡区点击隔离、键盘选中和取消、失焦收起及覆盖区逐像素恢复。内嵌字体包含全部中文菜单字形。
- 两主题 Win98 候选已重建。导入 DLL 仍为 GDI32、KERNEL32、MSVCRT 和 USER32，反汇编扫描未发现 XMM/MMX 寄存器或 fence/emms 指令。Win98 SE 上的菜单交互与中文显示待复测。
- [淡雅灰蓝菜单预览](output/menu_elegant.png) · [粉绿自然菜单预览](output/menu_pinkgreen.png)

## 2026-11-29 · 双主题启动预加载界面

- 按两份 Splash HTML 接入 Win32 原生启动屏，保留居中三点标志、主题渐变进度、剩余时间和状态卡。
- 启动屏在正文工作线程开始前呈现。进度来自已处理的正文数据，首屏可以呈现时自动切入界面。系统与内存字段来自 Windows，预计时间在样本不足时显示 `--`。
- 两个主题的桌面自检均返回 `0`。自检验证了启动屏切入阅读页、原有阅读交互和滚动，像素比较确认进度更新局限于中心区域。62% 预览使用固定测试输入。
- 两个 Win98 候选已构建，Win98 SE 上的启动屏视觉、状态卡和切换待复测。
- [淡雅灰蓝启动屏预览](output/splash_elegant.png) · [粉绿自然启动屏预览](output/splash_pinkgreen.png)

## 2026-11-29 · 阅读界面细节修订

- `about:reading` 展示带标题、段落和页尾留白的离线短文。长文压测数据仅进入自检构建。标题随正文滚动，在正文视口边界裁剪。
- 地址栏用纸页图标标记内置页面，刷新使用回转箭头，右上角三个点共用一个菜单按钮。激活标签的强调线与内容区相接。
- 状态栏仅在加载时显示加载进度。页面就绪后显示阅读位置。CP936 环境的帮助页、菜单和状态提示使用简体中文。
- 14 套 i686 核心回归通过。两套 Windows 桌面自检均返回 `0`，覆盖段落跨块处理、滚动像素、标签区隔离、回顶与页尾进度。Win98 候选已构建。本轮视觉与交互仍待 Win98 SE 复测。
- [淡雅灰蓝桌面预览](output/reading_elegant.png) · [粉绿自然桌面预览](output/reading_pinkgreen.png)

## 2026-11-29 · Phase 2 原生交互

- 标签栏可新建、切换和关闭标签。最多 5 个标签，每个标签有 16 条历史和各自的阅读位置。阅读页共用一份文档和带缓存。
- 地址栏支持鼠标焦点、编辑、粘贴、回车和 Esc。内置地址为 `about:reading`、`about:blank`、`about:help`。其他地址会在状态栏提示可用页面，输入保留供修改。网络接入排在 Phase 5。
- 前进、后退、刷新和右上角菜单已连接。快捷键包括 `Ctrl+L`、`Ctrl+T`、`Ctrl+W`、`Ctrl+Tab`、`Alt+←`、`Alt+→` 和 `F5`。最后一个标签关闭后显示新标签页。
- 两套主题的现代 Windows 自检均返回 `0`。消息级回归覆盖创建标签、地址输入、无效地址反馈、前进后退、刷新、Esc 取消、关闭标签、恢复阅读位置和标签数量上限，也保留了原有首屏与滚动的逐像素回归。
- `build/TimeBridge-Interactive-Elegant-Win98.exe` 与 `build/TimeBridge-Interactive-PinkGreen-Win98.exe` 已构建。导入表仍只依赖 GDI32、KERNEL32、MSVCRT、USER32，反汇编未发现 SSE/MMX 寄存器。新交互待 Windows 98 SE 环境复测。

### Windows 98 SE 验证记录

用户在 VMware Workstation 的 Windows 98 简体中文第二版运行了 Phase 1 淡雅灰蓝版。截图显示中文标签「阅读演示」、英文正文以及 `Ready / INDEX 100%`。该记录覆盖静态外壳、字体显示和首屏排版。待复测地址输入、标签与历史、菜单、滚轮及退出。

## 2026-11-29 · 原生几何 UI 首版

Phase 1 的静态外壳已接入，淡雅灰蓝和粉绿自然两套主题均通过现代 Windows 自检。用户已在 VMware 中确认淡雅灰蓝静态外壳可运行。

| 模块 | 进度 | 入口或证据 |
| --- | --- | --- |
| 原生界面 | 1024×768，48 px 顶栏、40 px 标签栏、648 px 正文、32 px 状态栏。首帧预绘，滚动只使正文区域失效 | [geometric_ui.c](win32/geometric_ui.c)、[timebridge_win32.c](win32/timebridge_win32.c) |
| UI 图形 | 两套编译时主题。6、8、10 px 圆点 Alpha 掩码合计 200 字节，直线和矩形由 C 绘制 | [bake_ui_assets.py](demo/bake_ui_assets.py)、[ui_assets.inc](demo/ui_assets.inc) |
| 字体 | 复用 TimeBridge-AI 的 Noto Sans SC 字体和 Win9x 过采样渲染栈。正文使用现有 Atkinson 20 px 字形，UI 字体使用 256 KiB 固定字形区及 64 KiB 光栅 DIB | [字体来源与实现](win32/ui_font/README.md) |
| 状态与滚动 | 实际显示索引进度、视口重建及错误状态。翻页按 648 px 视口高度移动 | [timebridge_win32.c](win32/timebridge_win32.c) |
| 核心回归 | i686 下 14 套核心测试通过，覆盖排版、检查点、缓存驱逐、渲染、滚动和 SWAR | [tests](tests/) |
| 界面回归 | 两主题 `smoke_result.txt` 均为 `0`。覆盖内嵌字体注册、超宽末字的省略号及裁剪、缓存驱逐、Home/End、滚轮往返和首屏逐像素恢复 | [淡雅灰蓝预览](output/geometric_elegant.png)、[粉绿自然预览](output/geometric_pinkgreen.png) |
| Win98 候选 | 两主题的自定义入口版本均编译通过。反汇编未发现 SSE/MMX 寄存器。导入 DLL 为 GDI32、KERNEL32、MSVCRT、USER32 | `build/TimeBridge-Geometry-Elegant-Win98.exe`、`build/TimeBridge-Geometry-PinkGreen-Win98.exe` |
| Win98 SE | 固定页眉旧版的实机记录见交接。淡雅灰蓝几何静态版在 VMware 显示正常 | [历史交接](HANDOVER.md)、本页 Windows 98 SE 验证记录 |

### 本轮修复

- 修正字体栈在最后一字放不下时漏加省略号的问题。按文本矩形裁剪，防止字形溢出相邻区域。
- 将原字体栈的按字形分配改成复用固定光栅 DIB、字号对应的 GDI 字体及预分配字形区。
- 文档启动失败时保留窗口并显示错误状态。计时器在加载或等待缓存期间启用，常规刷新不重复重置计时周期。

### 下一步

1. 在 Windows 98 SE 中运行交互版，验收焦点与输入、标签、历史、菜单和退出。记录构建名称与环境。
2. 在 Pentium III 目标机验收新版首帧和滚动性能。
3. Phase 3 接入实时资源栏与阅读页浮动控件。网页预渲染、客户端槽位加载和网络按 `AGENTS.md` 排期。

构建命令与自检入口见 [Win32 构建指南](win32/README.md)。






