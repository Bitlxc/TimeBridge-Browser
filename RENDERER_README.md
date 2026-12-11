# TimeBridge 流式排版与 SWAR 抗锯齿渲染

面向 32 位 x86 / Pentium III 的纯 C 文本渲染 Demo。无 C++、无第三方库、无动态内存分配、无浮点运算、无 SSE/MMX 依赖。

## 目录

- `src/layout.c`, `src/layout.h`：16.16 定点流式折行、跨 chunk 单词状态、固定容量行缓冲。
- `src/glyph_swar.c`：32 位 SWAR 双通道 Alpha 混合，支持任意宽度及尾部像素。
- `src/render_layout.c`, `src/render_layout.h`：行回调即时渲染，全局 Y 优先扫描，直接调用 SWAR。
- `demo/font8x8.c`, `demo/font8x8.h`：基础 ASCII 字模通过整数双线性重采样生成 12x24 灰度 Alpha 图集。
- `demo/bmp_writer.c`, `demo/bmp_writer.h`：54 字节头、24 位 BGR、 bottom-up 扫描线及 4 字节行对齐。
- `demo/offline_demo.c`：1024x768 静态画布、600 像素排版宽度、17 字节分块输入。
- `tests/`：布局、SWAR、组合渲染、Y 顺序、BMP 字节结构及灰度字体测试。
- `output_aa.bmp`：抗锯齿渲染结果。
- `output_aa_preview.png`, `output_aa_zoom.png`：完整预览与边缘放大图。

## 构建并运行 Demo（MinGW GCC）

在项目根目录执行：

```powershell
gcc -std=c99 -O2 -Wall -Wextra -Werror -pedantic -mno-sse -mno-sse2 -mno-mmx src/layout.c src/glyph_swar.c src/render_layout.c demo/bmp_writer.c demo/font8x8.c demo/offline_demo.c -o offline_demo.exe
./offline_demo.exe
```

程序生成 `output_aa.bmp`。画布和字体缓存均为静态存储，因此不需要 `malloc/free`。

## 运行主要测试

```powershell
gcc -std=c99 -O2 src/layout.c tests/test_layout.c -o test_layout.exe
./test_layout.exe

gcc -std=c99 -O2 src/glyph_swar.c tests/test_glyph_swar.c -o test_glyph_swar.exe
./test_glyph_swar.exe

gcc -std=c99 -O2 src/layout.c src/glyph_swar.c src/render_layout.c tests/test_render_layout.c -o test_render_layout.exe
./test_render_layout.exe

gcc -std=c99 -O2 demo/font8x8.c tests/test_font_aa.c -o test_font_aa.exe
./test_font_aa.exe

gcc -std=c99 -O2 demo/bmp_writer.c tests/test_bmp_writer.c -o test_bmp_writer.exe
./test_bmp_writer.exe
```

Y 顺序探针测试：

```powershell
gcc -std=c99 -O2 -DTB_RENDER_BLEND=probe_blend_glyph_swar src/layout.c src/render_layout.c tests/test_render_order.c -o test_render_order.exe
./test_render_order.exe
```

## 当前验证结果

- 全部 256 级 Alpha 与独立参考实现差分通过。
- 跨 chunk、连续空格、超长单词、随机分块排版测试通过。
- 12x24 字库包含 19 个 Alpha 层级、10,614 个中间 Alpha 字节。
- 输出 BMP 含 17 个中间混合灰度。
- 32 位目标文件可在禁用 SSE/SSE2/MMX 的条件下编译；实际运行测试在本机原生环境完成。
