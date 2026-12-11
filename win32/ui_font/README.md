# Win9x 界面字体移植

`ui_font.c`、`ui_font.h`、`aa_text.c`、`aa_text.h` 来自本机相邻的 TimeBridge-AI 项目 `E:\Ai files\time bridge\repo\src`。原项目将程序代码以 GPL-3.0 发布。移植文件包含来源标记，许可证见同目录的 `LICENSE`。

`ui-font.ttf` 是原项目 `assets\ui-font.ttf` 中的 Noto Sans SC TrueType 子集。字体许可见 `OFL-Noto.txt`。原始资源与本目录副本的 SHA-256 均为 `EE6D84A3611493F2B39C514F772AFBB7A635DBAE3013E2AC5C50094D48E31EAA`，大小为 2,480,864 字节。

- `win32/build.ps1` 使用 `windres` 生成 RCDATA 资源。程序从资源读取字体，使用每实例临时文件和 `AddFontResourceA` 注册，退出时释放字体句柄并注销、清理临时文件。注册或绘字失败时使用系统字体和 `DrawTextA`。
- 字形通过 GDI 4× 过采样写入固定 192×192 DIB（可容纳标题字号的过采样），再降采样到 8 位覆盖率。字形遮罩存入 256 KiB 固定数组，混合调用本项目 `src/glyph_swar.h`。字体资源与渲染句柄只在 Win32 UI 线程使用。
- CP936 系统显示中文演示标签，其余系统使用英文标签。正文沿用 Atkinson 烘焙字形。
- 现代 Windows 的自检验证了资源注册、字形裁剪和省略号。Win98 候选的运行日志会记录字体加载结果，待实机验证。

## Win98 正文符号别名

`reader-font.ttf` 是实际编译的阅读字体。使用 `demo/bake_emoji_font.py win32/ui_font/ui-font.ttf <固定版本的 Noto Emoji TrueType>` 预生成它和 `emoji_codes.inc`；脚本校验两份 OFL 输入的 SHA-256，字体许可见 `OFL-Noto.txt` 和 `OFL-Emoji.txt`。追加别名不得改动已经使用的码位；相对加入序列前的字体，新增字体资源硬上限为 96 KiB。

中文 Win98 的阅读显示副本支持带圈拉丁字母、©/®、两种不换行空格和有限的单色 emoji 映射，包括 12 个键帽、258 个区域旗帜和英格兰、苏格兰、威尔士三个标签旗帜。部分未支持的 ZWJ 拼接以单个图形退化显示，不能视为完整 emoji、跨段塑形或剪贴板语义支持。正常发布、窄栏文字测量与表格测量使用同一转换规则。
