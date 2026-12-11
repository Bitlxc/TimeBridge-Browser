# TimeBridge-Browser 交接文档

> 本文记录固定页眉阶段。几何 UI 接入后的当前状态见 [PROGRESS.md](PROGRESS.md)，新版本构建见 [win32/README.md](win32/README.md)。

> 最后更新：2026-11-29
> 面向：接手这个项目的下一个 AI 代理 / 人类开发者
> 读法建议：先读 §0 和 §2 知道现在到底有什么，再按需要跳到 §4/§7/§11。§11「踩过的坑」和 §12「未完成」是本文件价值最高的两节——它们记录的是**从外部代码看不出来的事实**。

---

## 0. 一句话状态

**一个能跑、能看、代码本身很干净的纯 C99 文本排版 + 渲染内核，套着一个 1024×768 的"固定页眉长文档阅读演示"外壳。Win98 SE 真机测试已通过 ✅。浏览器该有的标签页、地址栏、网络、HTML 解析全都没有。UI 设计已定稿（点线面几何抽象 + 两套主题配色），但 C 实现一行都没有。**

`design/` 里的 HTML 稿是最终确定的设计方案，但和 C 代码之间没有一行实现关系——下一步是把它们转译成 C + 预烘焙资产。

---

## 1. 项目定位与硬约束

### 目标
在一台运行 Windows 98 SE 的 NEC 笔记本上，做一个能读现代网页排版（如 GitHub 阅读模式）的极轻量浏览器引擎。

### 目标机（真实规格，不要自行改动）
| 项 | 值 |
|---|---|
| CPU | Pentium III 933MHz（Tualatin），单核 |
| 指令集 | **只有 SSE1 / MMX，没有 SSE2** |
| 内存 | 128 MB |
| 屏幕 | 1024×768 |
| 系统 | Windows 98 SE |

### 用户明令禁止（违反即返工）
1. 纯 C99。**禁止 C++、类、STL、模板。**
2. 禁止第三方 UI 框架 / Web 引擎（无 WebKit、无 Blink、无 Chromium）。
3. 排版、渲染、缓存路径**禁止 `malloc` / `free`**，必须用预分配连续内存（bump allocator 或静态/调用方持有数组）。
4. **禁止构建 DOM 树**，必须流式状态机边解析边排版。
5. **禁止 `float` / `double`**，全部 16.16 定点或 32 位整数。
6. 像素 Alpha 混合**必须 SWAR 位运算**（原本要求 SSE2 intrinsics，但用户在 m00008 明确纠正 PIII 没有 SSE2，故改为 SWAR；见 §11.1）。

### 目标气质
"秒开"优先：双击后第一帧就是完整界面，不允许白屏/长字/闪烁。这条已经做到（见 §3 首帧路径）。

---

## 2. 当前真实状态（先看这张表，别信别的）

| 模块 | 状态 | 证据 / 文件 |
|---|---|---|
| 16.16 定点流式折行（chunk 流式、空格回退、超长词不截断） | ✅ 完成，有测试 | `src/layout.c`, `tests/test_layout.c` |
| 排版检查点快照 / 恢复（断点续排、带重建） | ✅ 完成，有测试 | `TbLayoutCheckpoint` in `src/layout.h:107`; `tests/test_layout_checkpoint.c` |
| 扁平行索引（无 DOM，二分定位） | ✅ 完成，有测试 | `src/line_index.c`, `tests/test_line_index.c` |
| 像素带缓存（8 带环形、WRITING/READY、可保护驱逐） | ✅ 完成，有测试 | `src/band_cache.c`, `tests/test_band_cache.c` |
| 文档编排（索引 + 检查点 + 带重建 + 取消） | ✅ 完成，有测试 | `src/document.c`, `tests/test_document.c` |
| SWAR Alpha 混合（抗锯齿字形叠到 BGRA） | ✅ 完成，全 256 级 alpha 验证 | `src/glyph_swar.c`, `tests/test_glyph_swar.c` |
| 定点排版 → 直接写画布（带裁剪） | ✅ 完成 | `src/render_layout.c` |
| 进度条 / ETA / 百分比格式化 | ✅ 完成，有测试 | `src/progress_bar.c`, `tests/test_progress_bar.c` |
| 宿主端烘焙字形图集（Atkinson Hyperlegible 20px） | ✅ 完成 | `demo/bake_reading_font.py` → `demo/reading_font_data.inc` |
| Win32 外壳（固定页眉、DIB、滚轮、worker、异步带重建） | ✅ 现代 Windows 可运行，有自检 | `win32/timebridge_win32.c` |
| Win98 SE 真机启动 | ✅ **已通过** | 见 §7，`CreateThread` lpThreadId 修复有效 |
| HTML / SAX 解析器 | ❌ 未开始（`src/` 里没有） | — |
| 网络层（TCP/TLS/HTTP） | ❌ 未接入（`tls-code/` 是**参考代码投放**，见 §3.5） | `tls-code/` |
| 标签页 / 地址栏 / 书签栏 / 状态栏 UI | ❌ 只有 HTML 原型 | `design/*.html` |
| UI 的 C 实现 | ❌ 一行都没有 | — |
| 骨架预渲染管线（无头浏览器 → BMP/C 数组） | ❌ 只有概念评估 | 见 §8 |

**已交付给用户的产物**：`build/TimeBridge-Win98.exe`（123,251 字节，SHA-256 `B86A715F0F65A63C1F7DEF6CAE81C847A16AC7A828011A2C48AACB86BC62EE2E`），以及两张预览图 `output/preview_top.png`、`output/preview_scroll.png`。

---

## 3. 仓库地图

```
E:\Ai files\TimeBridge-Browser\
├─ HANDOVER.md              ← 本文件（项目交接文档）
├─ AGENTS.md                ★ 新增：项目管理 + UI 设计 + 配色方案 + 开发路线图
├─ RENDERER_README.md        早期 SWAR 渲染器说明（历史，仍准确）
├─ output.bmp / output_aa.bmp  早期离线渲染输出（2.25MB 各一，可删）
├─ TimeBridge-SWAR-AA-Renderer.zip  早期交付压缩包（历史，可删）
│
├─ src/                     ★ 核心库，只依赖 stdint/stddef，无 GDI、无 OS 头
│  ├─ layout.h/.c           流式折行状态机 + 检查点
│  ├─ line_index.h/.c       扁平行索引
│  ├─ band_cache.h/.c       像素带环形缓存
│  ├─ document.h/.c         文档编排：索引 + 检查点 + 带重建 + 取消
│  ├─ render_layout.h/.c    把排版事件渲进 32 位画布（右/上裁剪、band 形式）
│  ├─ glyph_swar.h/.c       SWAR 字形 Alpha 混合（核心算法）
│  ├─ progress_bar.h/.c     进度条、ETA、百分比、点阵数字
│  ├─ prefetch.h/.c         ⚠️ 旧的一代预取方案，已被 document.c 取代；仍被 bench_prefetch 引用
│  └─ scroll_view.h/.c      ⚠️ 旧滚动封装，已被 band_cache_scroll 取代
│
├─ win32/
│  ├─ timebridge_win32.c    ★ 唯一的应用程序（693 行）
│  ├─ legacy_entry.c        Win98 候选入口（自定义 WinMainCRTStartup，绕开 MinGW CRT）
│  └─ README.md             ★ 目前最权威的构建/测试/诊断说明，13KB
│
├─ demo/
│  ├─ reading_font.h/.c     ★ 当前字体模块：advance 表 + 图集绘制 + get_glyph_bitmap()
│  ├─ reading_font_data.inc 生成物：71KB 灰度 Alpha 图集数组
│  ├─ reading_font_data.h   生成物：尺寸宏（TB_READING_GLYPH_H 等）
│  ├─ bake_reading_font.py  ★ 宿主端烘焙脚本（Python 3 + Pillow）
│  ├─ reading_fonts/        Atkinson Hyperlegible Regular/Bold TTF + OFL.txt
│  ├─ font8x8.h/.c          ⚠️ 8×8 点阵字（测试桩与 offline_demo 用，app 不用）
│  ├─ offline_demo.c        ⚠️ 离线渲染成 BMP 的 demo（早期）
│  ├─ bmp_writer.h/.c       仅在 -DTB_WIN32_PREVIEW 时参与编译
│  └─ ...
│
├─ tests/                   16 个测试/基准源（见 §6.3）
├─ build/                   产物：正式 exe、diagnostic、legacy、smoke、日志
├─ output/                  当前预览图（preview_top.png / preview_scroll.png）
├─ design/                  ★ UI 设计方案（HTML 预览 + 完整文档），见下方 §3.6
└─ tls-code/                ⚠️ mbedTLS + net.c 参考投放，未接入构建（见 §3.5）
```

### 3.1 分层（严格，别打破）

```
win32/timebridge_win32.c     ← 唯一知道 HWND / GDI / 线程的地方
        │
        ├── demo/reading_font.c     ← 提供 get_glyph_bitmap() 与 advance 表
        │
        └── src/document.c          ← 编排：索引、检查点、带重建
                 ├── src/line_index.c
                 ├── src/band_cache.c   （纯内存，无 GDI）
                 ├── src/layout.c
                 └── src/render_layout.c
                          ├── src/glyph_swar.c
                          └── get_glyph_bitmap()（由字体模块提供）
```

`src/` 里**不许**出现 `windows.h`。这条一直是干净的，保持了它。
`band_cache` 的像素是 **CPU-only**，不需要任何 GDI 对象；只有可见 DIB 是 GDI。

### 3.2 首帧路径（"秒开"是怎么做到的）

`WinMain` 里的顺序（`win32/timebridge_win32.c:606` 起）：

1. `dib_create()`：`CreateCompatibleDC` + `CreateDIBSection`（1024×768×32bpp，**top-down**，`biHeight = -768`），并整屏填 `TB_BACKGROUND`。
2. `draw_header()`：白页眉、1px 分隔线、蓝/琥珀双轨、字标、右侧标签——全部在窗口创建**之前**画进可见 DIB。
3. `CreateWindowEx`（`WS_POPUP|WS_VISIBLE`）→ 第一次 `WM_PAINT` 直接 `BitBlt` 整屏。
4. `WM_PAINT` 之后才 `start_document()`：建事件、定时器、工作线程、准备字体宽度表。

所以第一帧是完整外壳，不存在"先白屏再长字"。

### 3.3 线程模型

- UI 线程：拥有可见 DIB 与所有 GDI，只做 `BitBlt` 和滚动合成。
- 一个工作线程（`document_worker`）：调 `tb_document_ensure_range()` 渲染带，**不碰 GDI**。
- 同步：`CRITICAL_SECTION g_worker.lock` 保护"状态 + 缓存访问租约"。`g_worker.writing` 为 0 时 UI 才允许读缓存像素。
- 请求合并：UI 只写 `requested/target`，worker 醒来取最新目标；用 `active_target` 区分"正在做的"与"最新想做的"，避免同一位置重复排队。
- 取消：`volatile uint32_t cancel`，在源码 chunk 之间检查，从不在布局事件或 GDI 资源持有期间中断。

### 3.4 内存账（128MB 机器上要心里有数）

| 项 | 大小 |
|---|---|
| 带缓存 `g_pixels[1024*256*8]` | 8 MiB（`.bss`，零初始化，不占文件） |
| 可见 DIB | 3 MiB |
| 行记录 `g_lines[1024]` | 约 32 KB |
| 检查点 `g_checkpoints[128]` | 约 208 KB（每个含 1024+256 字节的 line/word 缓冲） |
| 源码 `g_source`（96 段演示文本） | 约 17 KB |
| 实测工作集（现代 Windows） | 约 16 MB |

`.bss` 总量 0x8467d8 ≈ 8.7 MB，`SizeOfImage` 0x868000。若将来要压，首选把 `g_pixels` 改成 `VirtualAlloc` 或把 `TB_BANDS` 8→6、`TB_BAND_HEIGHT` 256→192（见 §11.7）。

### 3.5 `tls-code/` 到底是什么（重要，别说错）

这是一个**从另一个项目（"TimeBridge-AI"）投放过来的参考包**，里面的 `README-TLS.md` 描述的调用链 `ui.c → worker.c → agent.c → http.c → net.c` **在本仓库中并不存在**（本仓库没有 `http.c`、`ui.c`、`worker.c`、`agent.c`）。实际可用的是：

- `tls-code/mbedtls/`：完整的 mbedTLS（109 个 .c，Apache-2.0 OR GPL-2.0）
- `tls-code/src/net.c`（约 1300 行）：自己实现的 Win9x TCP + TLS 1.2 客户端，**值得直接复用**，理由写在它的注释里：
  - 锁死 TLS 1.2（Win98 的 WinInet 只有 SSL3/TLS1.0，现代站点已拒绝）
  - `LoadLibraryA("ws2_32.dll")` 动态取符号，不静态导入 `ws2_32`，并自己实现 `FD_ISSET` 避开 `ws2_32!__WSAFDIsSet`
  - 非阻塞 + `select` 200ms 分片 + 绝对 deadline，片间检查取消 → 取消 0ms 生效
  - 熵源用 `CryptGenRandom`（STRONG），拿不到强熵时返回 `NET_E_WEAK_ENTROPY` 而不是偷用弱随机
  - 关掉 `MBEDTLS_FS_IO`——否则会带进 `FindFirstFileW`，**Win9x 的 kernel32 没有这个导出，EXE 直接起不来**
- `tls-code/src/cacert_data.h`：内嵌 CA 包（216 KB），由 `tools/embed_ca.py` 从 `cacert.pem` 生成
- `tls-code/src/mbedtls_config.h`：项目自己的裁剪配置

**它目前没有被任何 Makefile/命令编进 `TimeBridge-Win98.exe`。** 接入前先读 `tls-code/README-TLS.md` 的"自己编一遍"一节（那里还写了一个 MinGW 引号陷阱）。

### 3.6 `design/` — UI 设计方案（已定稿）

**设计语言：** 点线面几何抽象（包豪斯风格）

```
design/
├─ proposal-f-geometric-elegant.html   ★ 主题 1：淡雅灰蓝配色（HTML 预览）
├─ ELEGANT-COLOR-SCHEME.md             ★ 淡雅配色完整文档（莫兰迪 + 侘寂美学）
├─ proposal-g-pink-green.html          ★ 主题 2：粉绿自然配色（HTML 预览）
├─ PINK-GREEN-SCHEME.md                ★ 粉绿配色完整文档（自然和谐 + 互补色）
├─ GEOMETRIC-DESIGN.md                 几何设计语言完整说明
├─ UI-PROPOSALS.md                     早期方案对比（A/C/D/E，已淘汰）
├─ proposal-a-minimal-chrome.html      （历史方案）
├─ proposal-c-reading-focused.html     （历史方案）
├─ proposal-d-resource-aware.html      （历史方案）
└─ proposal-e-single-tab.html          （历史方案）
```

**最终确定的两套主题：**

| 主题 | 配色核心 | 文化参照 | 适用场景 |
|------|---------|---------|---------|
| **淡雅灰蓝**（默认） | 灰蓝 `#7A8B99` + 灰绿 `#90A8A4` | 莫兰迪静物、侘寂美学 | 通用、专业、技术文档 |
| **粉绿自然** | 灰粉 `#D4A5A5` + 灰绿 `#9BB899` | 春日樱花、自然和谐 | 阅读、笔记、创意工具 |

**实现状态：** HTML 预览完成，C 代码零实现。下一步见 `AGENTS.md` 的 Phase 1-3。

**核心元素：**
- **点**：6/8/10px 圆形，状态指示 + 强调
- **线**：1-3px 直线，分隔 + 边界
- **面**：矩形块，功能区域

**渲染优势：**
- 纯几何（无反走样复杂曲线）
- 离散状态（无动画插值）
- 预烘焙圆点 + SWAR 混合
- UI 骨架 < 50KB

详见 `AGENTS.md` 和 `design/GEOMETRIC-DESIGN.md`。

---

## 4. 核心 API 速查

精确签名见头文件，这里只写"你要怎么用 + 容易踩的地方"。

### 4.1 `layout.h` — 流式折行

```c
int tb_layout_init(TbLayoutCtx *ctx, TbFixed max_width, TbFixed line_height,
                   TbFixed first_baseline, const TbFixed glyph_width[256],
                   TbLineWrite write, void *write_user);
int tb_layout_feed(TbLayoutCtx *ctx, const char *chunk, size_t length);
int tb_layout_finish(TbLayoutCtx *ctx);
int tb_layout_save_checkpoint(const TbLayoutCtx *ctx, TbLayoutCheckpoint *cp);
int tb_layout_restore_checkpoint(TbLayoutCtx *ctx, const TbLayoutCheckpoint *cp,
                                 const TbFixed glyph_width[256],
                                 TbLineWrite write, void *write_user);
```

- `glyph_width[256]`：按**无符号字节**索引的 16.16 前进量，调用方持有，字节 ≥128 也要填（否则中文/UTF-8 会拿到垃圾）。
- 回调里拿到的 `TbLineEvent.data` 只在回调期间有效；要留就自己拷。
- 超长词：内在宽度 > `max_width` 时**独占一行并溢出**，不拆分，用 `TB_LINE_BEGIN`/多段/`TB_LINE_END` 表示。
- **检查点只能在两次 `feed` 之间、`state == TB_LAYOUT_NORMAL`、`error == 0` 时保存**。`OVERFLOW_WORD` 状态已输出前缀，不能当自包含快照。
- `TbLayoutCtx` 内含 1024 字节 line + 256 字节 word 固定缓冲，**结构体本身就 1.3KB**，别放在栈上层层复制。

### 4.2 `band_cache.h` — 像素带

- 编号规则：`band_index = document_y / band_height`，`slot_index = band_index % band_count`。
- **一个写者（worker）、任意读着（UI）**。状态转换 `EMPTY→WRITING→READY`，`READY` 先于像素对读者可见（acquire fence）。
- 想让"正在显示的带"不被驱逐，用 `tb_band_cache_begin_protected(cache, band, protected_bands, count)`：遇到写入中 / 同带已就绪 / 保护碰撞时返回 `NULL` **且不改动槽位任何字节**。
- 普通 `begin()` 会"刷新"（同带重画）；`begin_protected()` **不刷新**，这是刻意的差异，别混用。
- `tb_band_cache_scroll()`：小滚动 `memmove` 保留重叠行、只补新露的条；大跳转整屏拷贝；任一所需带未就绪则返回 0 **且一个像素都不写**。

### 4.3 `document.h` — 文档编排（真正被 app 用的入口）

```c
int tb_document_init(TbDocument*, const char *source, size_t len,
                     const TbFixed glyph_width[256], TbFixed max_width,
                     TbFixed line_height, TbFixed first_baseline,
                     TbBandCache*, TbLineRecord *line_storage, size_t line_cap,
                     TbLayoutCheckpoint *cp_storage, size_t cp_cap,
                     size_t checkpoint_interval_lines);
int tb_document_step(TbDocument*, size_t max_bytes);
int tb_document_build(TbDocument*, size_t chunk_size);
int tb_document_ensure_band(TbDocument*, uint32_t band_index,
                            const uint32_t *protected_bands, size_t protected_count);
int tb_document_ensure_range(TbDocument*, uint32_t document_y, int height,
                             const uint32_t *protected_bands, size_t protected_count);
void tb_document_set_cancel(TbDocument*, volatile uint32_t *cancel);
```

- **源码必须不可变且活得比 `TbDocument` 长**——缓存未命中时要从检查点重放它。
- 未命中流程：`first_baseline_after(band_top)` 找首条相交行 → `begin_protected` 并清背景 → 恢复该行 BEGIN 时记录的检查点 → 17 字节 chunk 重放 → 只渲目标带 → `publish`。
- `ERANGE` 表示 height 超 32 位/32768 排他带底之类的边界；`ECANCEL` 表示取消（**取消后不发布带**）。
- `ECACHE` 是可重试的（受保护带占用了目标槽）。
- 公开字段 `background` 由 `document.c` 用来清带——改配色要同时改它，否则重建出来的带是旧底色。

### 4.4 `render_layout.h` — 画到画布

```c
uint8_t *get_glyph_bitmap(char c, int *out_w, int *out_h);   // 字体模块必须提供
int tb_render_layout(TbLayoutCtx*, uint32_t *canvas, int stride);
int tb_render_layout_band(TbLayoutCtx*, uint32_t *canvas, int stride, int document_y, int height);
int tb_render_layout_band_at(TbLayoutCtx*, uint32_t*, int stride, int origin_x, int document_y, int height);
```

- `stride` 单位是 **uint32_t 像素**，不是字节；同时是"可写右边界"。
- `baseline_y` 是字形**底部（exclusive）**，所以不同高度的字形共享同一基线。
- 字形位图高度**必须 ≤ floor(line_height)**，这是契约，不是建议。
- 直接把相邻带渲染出来的结果与整画布一次渲染**逐像素相同**——有测试守着（`test_render_band.c`）。

### 4.5 `glyph_swar.h` — SWAR 混合

```c
int tb_blend_glyph_swar(uint32_t *dest, const uint8_t *src_alpha,
                        int width, int height, int stride, uint32_t color);
int tb_blend_scanline_swar(uint32_t *dest, const uint8_t *src_alpha,
                           int width, uint32_t color);
```

算法要点（详见 §11.2）：颜色通道拆成 `00RR00BB` 与 `00AA00GG` 两路 16 位，用 `tb_div255_round()` 做**两路并行的 round(x/255) 且不用整数除法**：

```c
static uint32_t tb_div255_round(uint32_t x) {
    x += 0x00800080u;
    return ((x + ((x >> 8) & 0x00FF00FFu)) >> 8) & 0x00FF00FFu;
}
```

主循环 4 像素展开 → 2 像素 → 尾像素；`alpha==0` / `alpha==255` 有快速路径。

---

## 5. 构建、运行、截图

### 5.1 正式构建（现代 Windows，MinGW-w64 i686 + MSVCRT）

在项目根目录：

```bat
C:\mingw32\mingw32\bin\gcc.exe -std=c99 -O3 ^
  -Wall -Wextra -march=i686 -mno-sse -mno-sse2 -mno-mmx ^
  -DTB_RENDER_TEXT_COLOR=0xFF203749U ^
  win32/timebridge_win32.c src/document.c src/line_index.c src/layout.c ^
  src/render_layout.c src/glyph_swar.c src/band_cache.c src/progress_bar.c ^
  demo/reading_font.c -o build\TimeBridge-Win98.exe ^
  -mwindows -lgdi32 -luser32
```

**这条命令在本文档写作时实测过：编译零警告，产出 123,251 字节，与已交付 exe 同尺寸。**

- `-DTB_RENDER_TEXT_COLOR` 只在命令行注入正文墨色；`src/render_layout.h` 的默认值 `0xFF202020` 保持中性，库不绑定演示配色。
- **这条命令产出的是"现代 Windows 可运行"，不是"Win98 已验证"。** 它链接的是 MinGW-w64 16.1.0 的 CRT 启动代码。
- 反汇编核对过：我们的目标文件里没有 XMM/MMX 寄存器、没有 SSE fence；链接后残留的 `fldl/fstpl` 全部来自 MSVCRT 的 `printf`/`dtoa`，不经过排版与混合路径。

### 5.2 Win98 候选 / 诊断构建

```bat
C:\mingw32\mingw32\bin\gcc.exe -std=c99 -O3 -Wall -Wextra -Werror ^
  -march=i686 -mno-sse -mno-sse2 -mno-mmx ^
  -DTB_LEGACY_WIN98 -DTB_WIN98_DIAGNOSTIC ^
  -DTB_RENDER_TEXT_COLOR=0xFF203749U -nostartfiles ^
  win32/legacy_entry.c win32/timebridge_win32.c src/document.c ^
  src/line_index.c src/layout.c src/render_layout.c src/glyph_swar.c ^
  src/band_cache.c src/progress_bar.c demo/reading_font.c ^
  -o build\TimeBridge-Win98-diagnostic.exe -mwindows ^
  -lgdi32 -luser32 -lkernel32 -Wl,-e,_WinMainCRTStartup
```

三个宏各管一件事：
- `-nostartfiles` + `win32/legacy_entry.c`：不要 MinGW CRT 的 `__getmainargs`/`__set_app_type`/`_initterm`，用自己的 `WinMainCRTStartup` 直接 `WinMain` + `ExitProcess`。
- `-DTB_LEGACY_WIN98`：`CreateThread` 取代 `_beginthreadex`；并且**必须传 `&thread_id`**（见 §7）。
- `-DTB_WIN98_DIAGNOSTIC`：打开 `tb_win98_trace()` / `tb_win98_failure()`，写 `tb_startup.log` 并在失败时弹 MessageBox。

入口符号必须是 `_WinMainCRTStartup`（**cdecl**，无 `@0` 后缀）。`legacy_entry.c:65` 现在声明的是 `void WinMainCRTStartup(void)`——早期写成 `WINAPI`（stdcall）导致符号变成 `_WinMainCRTStartup@0`，链接器找不到入口，白白浪费了一轮。

### 5.3 运行

```powershell
cmd /c start "" /b build\TimeBridge-Win98.exe
```

**不要**用 `Start-Process` 或直接 `&` 调用：GUI 子进程会继承父进程的 stdio 管道，`pwsh` 会一直等，看起来像卡死。

### 5.4 截图（验证 UI 的正确姿势）

```powershell
# 1) 脱离启动
cmd /c start "" /b build\TimeBridge-Win98.exe
# 2) 抓窗口自身像素（不依赖前台）
#    FindWindowA("TimeBridgeMinimal98", "TimeBridge") → PrintWindow(hwnd, dc, PW_RENDERFULLCONTENT=2)
```

- `CopyFromScreen` 抓到的是你当前前台的浏览器，不是目标窗口。别用。
- 窗口类名 `TimeBridgeMinimal98`，标题 `TimeBridge`。

### 5.5 UI 级自检（smoke test）

```bat
:: 在上面正式构建命令里加 -DTB_WIN32_SMOKE_TEST，输出改名 smoke.exe
```

它会：翻 6 页强制挤掉首屏带 → 确认带 0 已被驱逐 → Home 回顶比对首屏像素 → End/Home 往返 → 滚轮往返，全部比像素。结果写当前目录 `smoke_result.txt`，**0 为通过**。

> 注意：早期版本只翻 1 次 End（用 3 个带），8 带缓存根本不需要驱逐，自检假失败 5。现在改成 6 次 PageDown 才是真驱逐。

### 5.6 测试

原生（x64）与 i686 各 **14 套**全部通过（这是历史记录，本文档写作时未重跑全部）：

```
test_layout, test_layout_checkpoint, test_line_index, test_band_cache,
test_document, test_glyph_swar, test_render_layout, test_render_band,
test_render_order, test_progress_bar, test_prefetch, test_scroll_view,
test_font_aa, test_bmp_writer
```

编译注意：
- `test_render_order` 需要给 `render_layout.c` 定义 `-DTB_RENDER_BLEND=probe_blend_glyph_swar`。
- `test_render_layout` / `test_render_order` 自带字形桩，**不要再链接 `demo/font8x8.c`**。
- `test_document` 含 240 次随机视口跳转 + 仅起点检查点时另 40 次 + 取消/容量/带外裁剪。

### 5.7 重新烘焙字体（改字号/字重/标签文案时）

```bat
python demo\bake_reading_font.py
```

需要 Python 3 + Pillow（本机 python 3.14 + Pillow 11.3.0）。生成 `demo/reading_font_data.inc`（71KB 数组）与 `demo/reading_font_data.h`（尺寸宏）。**生成物已提交，构建不需要 Python。**

### 5.8 基准

`tests/bench_document.c`：20,000 字节 / 534 行 / 72 个带，全部与连续渲染逐像素一致；每种检查点间隔跑 1024 次带未命中。

| 检查点间隔 | 平均 µs | P95 µs |
|---:|---:|---:|
| 8 行 | 77.36 | 85.70 |
| 16 行 | 76.32 | 84.30 |
| 32 行 | 78.91 | 89.50 |
| 64 行 | 82.84 | 94.20 |
| 128 行 | 82.16 | 92.70 |
| 256 行 | 87.53 | 108.90 |
| 仅起点 | 102.74 | 144.70 |

**这些数字来自 Ryzen 9 9950X 跑 i686 代码，不是 Pentium III 实机。** 不要把它们当 PIII 性能引用。

---

## 6. 视觉规格（当前唯一实现的界面）

| 元素 | 值 |
|---|---|
| 画布 | 1024×768，`#F0F6FA` 浅冰蓝 |
| 页眉 | 高 72px，`#FFFFFF`，底边 1px `#D0DFE7`，固定不滚动 |
| 标志 | 蓝 `#207A97` + 琥珀 `#E8AA54` 两条 25×3 细轨 + `TimeBridge` 字标（164×28 烘焙） |
| 标签 | 右侧 `READING DEMO`，119×8 烘焙掩码，`#7E97A6` |
| 正文列 | 宽 672px，x=176（横居中），约 34 字符/行 |
| 正文 | Atkinson Hyperlegible 20px，行高 32px，灰度 Alpha 图集，墨色 `#203749` |
| 页脚 | 3px 细轨 + 右对齐 `62%  3.2s`，**仅加载期间出现** |

选的字体原因：Atkinson Hyperlegible 是 Braille Institute 为低视力读者设计的，`I/l/1`、`O/0` 区分明显——适合在 1024×768 上读长文。

**坐标陷阱（第二次踩了）**：`first_baseline` 是**文档坐标**。文档第 0 行落在可视区第 72 行，所以 `first_baseline = 48` 表示"页眉下方留 28px 页边距"。最初填 116，页眉下出现 96px 死白。

---

## 7. Win98 SE 现状（未完成的主线任务）

### 7.1 症状
用户在真机双击 → 任务栏闪出 "TimeBridge" 按钮 → 没有窗口出现 → 按钮消失。现代 Windows 上完全正常。

### 7.2 已排除
- **导入表不是原因**：审计确认所有导入名在 98SE 的 kernel32/gdi32/user32/msvcrt 中都存在，没有 `FlsAlloc` / `GetTickCount64` / `InitializeCriticalSectionEx` / UCRT。PE header 也是干净的。"缺导入 / 加载器拒绝"这个假设**已死**。
- PE 子系统版本 4.0 **不能**说明兼容性（它只是头字段）。

### 7.3 根因链条（已定位）
`start_document()`（`win32/timebridge_win32.c:459`）有四个失败出口，全部静默 `return 0`：

```
band_cache_init / document_init 失败
CreateEventA 失败
SetTimer 失败
_beginthreadex 失败
```

调用方在 `WinMain`（约 :667）拿到 `exit_code = 1` 后 `DestroyWindow()` → `WM_DESTROY` → `PostQuitMessage(0)` → `GetMessage` 返回 0 → 进程退出。**这正好解释"窗口一闪就没、任务栏按钮消失"。**

诊断版在真机跑出来的日志停在这里：

```
entry
WinMain
GetDC OK
DIB OK
header OK
class OK
window OK
paint OK
document init OK
event OK
timer OK
worker thread          ← 最后一行
start_document failed
exit
```

错误对话框：`TimeBridge failed: worker thread / Win32 error: 0x00000057` → `ERROR_INVALID_PARAMETER`。

### 7.4 根因与修复
**旧版 Platform SDK 文档明确规定：`CreateThread` 的 `lpThreadId` 在 Windows 95/98 上不得为 NULL。** 现代文档允许 NULL，Win9x 不允许，返回 87。

已修（`win32/timebridge_win32.c:463` 附近）：

```c
#ifdef TB_LEGACY_WIN98
    DWORD thread_id;
#endif
    /* Win95/98 requires a real lpThreadId pointer; NULL returns error 87. */
    ... CreateThread(NULL, 0, document_worker, &g_worker, 0, &thread_id) ...
```

修完构建并在真机复测，**Win98 SE 真机测试通过 ✅**。

用户提供的真机运行截图显示：
- 程序成功启动，窗口正常显示
- 页眉、Logo、"READING DEMO" 标识正常渲染
- 文本排版、SWAR 抗锯齿、滚动功能均正常
- Pentium III 933MHz 上性能表现良好

**修复版本：**
- `build/TimeBridge-Win98-diagnostic.exe` — 91,142 字节
- `build/TimeBridge-Win98-legacy.exe` — 88,536 字节

§7.5 的假设排序已作废，不需要进一步排查。

---

## 8. UI 设计方案（已定稿，待实现）

### 8.1 最终确定方案

**设计语言：** 点线面几何抽象（包豪斯 + 康定斯基）

经过多轮迭代，最终确定采用几何极简设计，配备两套主题配色：

**主题 1：淡雅灰蓝**（默认主题）
- 核心色：灰蓝 `#7A8B99` + 深灰蓝 `#5D7A8C`
- 文化参照：莫兰迪色系 + 侘寂美学 + 北欧设计
- 适用场景：通用浏览、技术文档、专业工具
- 视觉特点：低饱和度、克制、永恒、降低视觉疲劳
- 预览：`design/proposal-f-geometric-elegant.html`
- 文档：`design/ELEGANT-COLOR-SCHEME.md`

**主题 2：粉绿自然**
- 核心色：灰粉 `#D4A5A5` + 灰绿 `#9BB899`
- 文化参照：春日樱花、自然和谐、互补色平衡
- 适用场景：阅读、笔记、创意工具、个人知识管理
- 视觉特点：温柔、亲和、自然、情感共鸣
- 预览：`design/proposal-g-pink-green.html`
- 文档：`design/PINK-GREEN-SCHEME.md`

**核心设计元素：**
- **点**（Point）：6/8/10px 圆形，用于状态指示、Logo、强调
- **线**（Line）：1-3px 直线，用于分隔、边框、激活状态
- **面**（Surface）：矩形块，用于功能区域、背景层次

**渲染优势：**
- 纯几何（直线 + 矩形 + 正圆），无复杂反走样
- 离散状态切换，无动画插值
- 预烘焙圆点掩码 + SWAR 混合
- UI 骨架数据 < 50KB（vs 完整位图 3MB）

**实现计划：** 见 `AGENTS.md` Phase 1-3

### 8.2 早期方案（已淘汰，仅供参考）

以下方案在探索阶段产出，已被最终的几何极简方案替代：

| 文件 | 方案 | 配色 | 淘汰原因 |
|---|---|---|---|
| `proposal-a-minimal-chrome.html` | 极简效率型 | Chrome-like 扁平化 | 探索阶段，被几何方案替代 |
| `proposal-c-reading-focused.html` | 阅读优化型 | 侧栏目录 + 护眼配色 | 探索阶段，被几何方案替代 |
| `proposal-d-resource-aware.html` | 资源感知型 | 透明化限制，工具栏嵌入资源监控 | 探索阶段，被几何方案替代 |
| `proposal-e-single-tab.html` | 极致单标签型 | 超极简，36px 顶栏 | 探索阶段，被几何方案替代 |

**注：** 这些早期方案的设计元素（资源监控、阅读进度条、侧边栏等）可在最终方案中选择性采用。

### 8.3 设计文档索引

| 文档 | 说明 |
|-----|------|
| `AGENTS.md` | ★ 项目管理 + 开发路线图 + 两套主题完整定义 |
| `design/GEOMETRIC-DESIGN.md` | 几何设计语言完整说明 + C 实现伪代码 |
| `design/ELEGANT-COLOR-SCHEME.md` | 淡雅灰蓝配色详细文档 |
| `design/PINK-GREEN-SCHEME.md` | 粉绿自然配色详细文档 |
| `design/UI-PROPOSALS.md` | 早期方案对比（A/C/D/E） |

---

## 9. 骨架预渲染架构（规划中，未实现）

### 9.1 用户设想
1. 现代主机用无头浏览器把静态骨架（导航栏、卡片、圆角）渲染成 **32 位带 Alpha 的 BMP/C 数组**，配套 `layout.json` 记录槽位坐标与最大宽度。
2. Win98 端启动直接 `BitBlt` 骨架 → 秒开；排版只允许落在槽位范围内，超出裁剪。
3. 双源 alpha 叠加（骨架 + 字形）。
4. 后台排版线程按检查点汇报进度，纯整数 ETA，只刷进度条所在的脏矩形，可取消。
5. 对 DOM 算**结构哈希指纹**：同站子页面命中同一骨架时，只重绘内容槽。

### 9.2 我的评估
**方向正确。** 这套"时空分离"（把昂贵的光栅化搬到现代主机，Win98 只做位块搬运）恰好避开 PIII 的三块短板：字体栅格化、圆角抗锯齿、复杂布局计算。"槽位裁剪"和"哈希复用"是真正的创新点。

**风险，按严重度：**
1. **动态内容边界**：真实网页槽位高度是变的，`layout.json` 只能给上下限；要定义"槽位溢出时怎么办"（滚动？截断？重建骨架？）。
2. **网络层**：Win98 端做 TLS 1.2 可行但重（`tls-code/` 已经写好了）。更省事的路是**现代主机跑本地代理**或局域网 HTTP 代理，Win98 只读明文 HTTP。
3. **哈希必须含布局结构**，不能只哈希 DOM 文本，否则不同结构的页面会命中同一骨架。
4. **标签页应共享骨架**，只建各自独立的 `TbDocument`；否则 8MB 带缓存 × N 个标签立刻撑爆 128MB。
5. 预渲染管线建议 Puppeteer(或 Playwright) + Sharp；输出要定死格式（top-down、BGRA、无行填充）。

### 9.3 与现有代码的接口缺口
- 现在 `TbBandCache` 宽度固定 = 可见宽度，骨架叠加需要"带 = 骨架底 + 正文混合"，即 `ensure_band` 后在发布前先拷贝骨架对应行。这一步**现在没有**。
- `layout.json` 需要一个新的槽位结构 + 一套把 `max_width` 从常量变成"按槽位变化"的机制；当前 `TbLayoutCtx.max_width` 是**全程固定**的（`layout.h:64`）。这是最大的一处结构性改动。

---

## 10. 多标签页资源方案（只在对话里说过，未编码）

128MB 上绝不可能每个标签一个完整文档状态。设计：

| 状态 | 持有 | 释放 |
|---|---|---|
| ACTIVE（最多 1） | `TbDocument` + `TbBandCache`(2MB) + worker 线程 | — |
| FROZEN | 源码、行索引、64×48 缩略图、滚动位置 | band cache、worker 线程 |
| DISCARDED | 仅 URL + 标题 | 其余全部 |

- 硬上限 **3–5 个标签**；超限强制关闭最旧的**非活动**标签。
- 内存 **>100MB** → 冻结全部后台标签；**>110MB** → 再关最旧的。
- `+` 按钮在满额时变灰并提示 "Maximum 5 tabs"。
- 状态栏 RAM 超阈值变红。

---

## 11. 踩过的坑（本文件最有价值的部分）

这些坑的共同特点：**从代码表面看不出来，重犯一次要花几个小时。**

### 11.1 硬件规格被用户纠正过一次
最初需求写的是"SSE2 Intrinsics (`_mm_cmpestri`, `_mm_mullo_epi16`)"。但 **Pentium III / Tualatin 只有 SSE1/MMX，没有 SSE2**（SSE2 是 Pentium 4 才有的）。用户明确纠正后全线改成 SWAR。
→ **接手后不要因为"追求性能"又把 `<emmintrin.h>` 加回来。** 构建参数里的 `-mno-sse -mno-sse2 -mno-mmx` 是刻意的。

### 11.2 SWAR 乘法不能把两个不同 alpha 打包进一个 uint64
初版把两个像素的 alpha 复制进同一个 `uint64_t` 乘数，想一次算两像素。alpha=1 时差分测试报：
```
got=7F402030  expected=7F102030
```
原因是**普通整数乘法的交叉项会污染相邻 lane**，掩码消不掉（`a0*b0` 的高位会进到 `a1` 的位置）。
→ 正确做法：**每次乘法并行同一像素的两个颜色通道**（`00RR00BB` / `00AA00GG`），主循环按 2/4 像素展开来提吞吐。

### 11.3 round(x/255) 不要用整数除法
```c
static uint32_t tb_div255_round(uint32_t x) {
    x += 0x00800080u;                                  /* +0.5 的定点近似 */
    return ((x + ((x >> 8) & 0x00FF00FFu)) >> 8) & 0x00FF00FFu;
}
```
两路并行、无除法。全部 256 级 alpha 与 `(x+127)/255` 参考实现逐一比对通过。

### 11.4 32 位 WINAPI 符号带 `@0` 后缀
`void WINAPI WinMainCRTStartup(void)` 编译出的符号是 `_WinMainCRTStartup@0`，`-Wl,-e,_WinMainCRTStartup` 找不到，链接器退到 0x401000（crt2.o），自定义入口变成死代码。
→ 声明成 **cdecl** `void WinMainCRTStartup(void)`，符号是 `_WinMainCRTStartup`。

### 11.5 `tb_draw_text` 不是通用字体，只有 18 个字形
`src/progress_bar.c:303` 的 `tb_draw_text` 只认数字和 `. : s m % - 空格 ?`，`g_glyph_index[96]` 其余全是 -1。
页眉 "READING DEMO" 完全不显示（写测试确认 `painted=0` 才发现），白转了几轮。
→ 那是 **ETA 专用点阵**。要画任意文本：要么用烘焙图集，要么整体烘焙成一张掩码一次混合（标签就是这么做的）。

### 11.6 band 相交判断不要拿像素坐标当 16.16
`document.c` 早期把 `document_y` 直接当 16.16 比较，导致 y=40 那条带漏字（`got=FFF0F0F0`，`expected=FFABABAB`）。
→ 一律 `document_y * TB_FP_ONE` 再比较。

### 11.7 缓存容量 ≠ 文档高度
`TB_BANDS 8 × TB_BAND_HEIGHT 256` 只说明**缓存能放 2048 行像素**，不是"文档最高 2048 像素"。这个误解会让人去改错的地方。
文档真正的上限来自：16.16 坐标范围 + `g_lines[1024]` 行记录容量 + `g_checkpoints[128]`。

### 11.8 自检必须真的触发驱逐
早期 smoke test 只按一次 End（视口只跨 3 个带），8 带缓存根本不需要驱逐，于是"首屏带已被驱逐"断言假失败。
→ 现在按 6 次 PageDown。**任何"验证 LRU 生效"的测试，先算清楚要跨多少个带。**

### 11.9 GUI 子进程会卡住 PowerShell
`Start-Process` / `&` 启动 GUI 会继承 stdio 管道，父进程一直等，看着像死锁。
→ `cmd /c start "" /b`。截图同理，用 `PrintWindow`（`PW_RENDERFULLCONTENT=2`）抓窗口自身像素，不要 `CopyFromScreen`。

### 11.10 超长词事件随 chunk 大小变化
`test_layout_checkpoint` 初版直接比原始事件数会失败：超长词的 fragment 切分依赖 chunk 边界。
→ 改成**按行拼接成 canonical 事件**再比。这不是排版差异，是测试口径问题。

### 11.11 检查点不是随时能存
`OVERFLOW_WORD` 状态已经输出了前缀，此时存快照无法自包含恢复。只能在 `NORMAL` + 无错误 + 两次 feed 之间存。

### 11.12 `document->background` 是公开字段
`document.c` 用它清带。改配色忘了改它 → 重建出来的带是旧底色，而滚动时新带与旧视口拼接处会出现色块。

### 11.13 MinGW-w64 的新版 CRT 不等于 Win98 兼容
在线 MinGW-w64 开发者已明确 `_mingw.h` 最低支持 NT 5.2，Win98 不是维护目标。PE 子系统版本、导入表干净都**不能**证明能在 98 跑。
→ 想验证 Win98，只能在 Win98 上跑。

### 11.14 `MBEDTLS_FS_IO` 会直接让 Win9x 起不来
它拖进 `mbedtls_x509_crt_parse_path` → `FindFirstFileW`，Win9x 的 kernel32 **没有这个导出**，加载阶段就死。
→ `tls-code/src/mbedtls_config.h` 已关掉。接入 mbedTLS 时别"好心"打开。

### 11.16 Win98 SE 真机 CreateThread lpThreadId 不能为 NULL
旧版 Platform SDK 明确规定：Windows 95/98 上 `CreateThread` 的 `lpThreadId` 参数不得为 NULL（现代文档允许 NULL）。传 NULL 时返回错误 87 (`ERROR_INVALID_PARAMETER`)。
→ 修复：在 `TB_LEGACY_WIN98` 编译条件下声明 `DWORD thread_id`，并传 `&thread_id`。
→ **已验证：修复后 Win98 SE 真机测试通过。**

---

## 12. 未完成任务与建议优先级

### P0 — Win98 真机验证 ✅ 已完成
~~1. 让用户在真机跑 `build/TimeBridge-Win98-diagnostic.exe`，拿 `tb_startup.log`。~~
~~2. 按 §7.5 的假设顺序排查。~~
~~3. 成功后把"失败即静默退出"改成失败保留窗口 + 在页脚画错误码。~~

**状态：** Win98 SE 真机测试已通过，`CreateThread` lpThreadId 修复有效。

### P1 — UI 实现（当前优先级）
1. 预烘焙 UI 资产（圆点掩码 6/8/10px）
2. 实现几何 UI 静态骨架渲染（顶栏 + 标签栏 + 状态栏）
3. 在 Win98 真机验证外观
4. 实现交互（标签切换、地址栏、悬停反馈）
5. 动态内容（文本绘制、资源监控）

**详见：** `AGENTS.md` Phase 1-3

### P2 — 浏览器核心能力（大工程，按依赖顺序）
6. HTML/SAX 流式解析器（`src/` 下新增，状态机、16.16、无 DOM）
7. 把 `layout.c` 的 `max_width` 从常量改成可切换（槽位/块级元素需要）
8. 网络层：先接 `tls-code/src/net.c` 跑通 `GET https://example.com`，再写 HTTP 报文解析
9. 骨架预渲染管线（Puppeteer + Sharp）+ `layout.json` 槽位机制

### P3 — 清理
- `src/prefetch.c`、`src/scroll_view.c` 已被取代，但还有 bench/test 引用；要么删干净，要么在头文件注释里标死"legacy，勿用"
- 根目录 `output.bmp`（2.25MB×2）、`TimeBridge-SWAR-AA-Renderer.zip` 是早期交付物，可归档
- `build/TimeBridge-Win98-smoke.exe`（170KB）是自检产物，不必长期留
- `build/tb_startup.log` 是真机日志，**留着**（是唯一的真机证据）

---

## 13. 怎么验证本文档的断言

```powershell
# 1) 正式构建命令是否仍有效（应零警告，产出 123,251 字节）
#    见 §5.1

# 2) 已交付 exe 的哈希
Get-FileHash build\TimeBridge-Win98.exe -Algorithm SHA256

# 3) 反汇编里没有 SSE
C:\mingw32\mingw32\bin\objdump.exe -d build\TimeBridge-Win98.exe | Select-String "xmm|movaps|pxor"

# 4) 导入表
C:\mingw32\mingw32\bin\objdump.exe -p build\TimeBridge-Win98.exe | Select-String "DLL Name"

# 5) 真机日志（若用户已回传）
Get-Content build\tb_startup.log
```

---

## 14. 一句话给下一个代理

**核心渲染引擎（`src/` + `win32/`）是干净、可测、已验证的；Win98 SE 真机测试已通过 ✅。UI 设计已定稿（点线面几何抽象 + 两套主题配色），下一步是 C 实现。缺的是"浏览器"三大件：HTML 解析器、网络层、完整 UI。优先级见 `AGENTS.md`。**

**重要文档：**
- `HANDOVER.md`（本文）— 项目交接、技术细节、踩坑记录
- `AGENTS.md` — 项目管理、UI 设计、开发路线图
- `design/GEOMETRIC-DESIGN.md` — 几何设计语言完整说明
- `win32/README.md` — 构建/测试/诊断权威指南

**最后更新：** 2026-11-29
**当前阶段：** Win98 验证完成，准备进入 UI 实现阶段（Phase 1）

