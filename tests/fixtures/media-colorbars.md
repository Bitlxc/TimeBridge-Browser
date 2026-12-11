# 本地 fMP4 文件回归样本

`media-colorbars.mp4` 的内容由色条和 997 Hz 正弦波生成，无第三方视频或录音素材，可随测试分发。样本长约 2.5 秒，包含 160×120、12 fps 的 H.264 Constrained Baseline 视频及 44.1 kHz 双声道 AAC-LC 音频。保留 FFmpeg 默认写入的 `tfhd` 绝对基址，用于验证从文件中切出 `moof` 后的偏移换算。

原始构建使用 FFmpeg 9.0.2 和 libx264。编码器版本变化可能改变压缩字节，固定样本的 SHA-256 为 `5F49F9AFDA913259A730F7123A3F10637FF87ABD27A894ADC48AE20FB1FC0257`。

```powershell
ffmpeg -hide_banner -loglevel error -f lavfi -i 'smptebars=size=160x120:rate=12' `
  -f lavfi -i 'sine=frequency=997:sample_rate=44100' -t 2.5 -map 0:v:0 -map 1:a:0 `
  -c:v libx264 -profile:v baseline -pix_fmt yuv420p -threads:v 1 -g 6 `
  -c:a aac -profile:a aac_low -ac 2 -b:a 32k -map_metadata -1 `
  -movflags '+empty_moov' -frag_duration 500000 tests/fixtures/media-colorbars.mp4
```

参考包范围可用下面的命令重取。将每轨包按 DTS 排列，从 MP4 中按 `pos` 和 `size` 读取原始字节，再依次折入 32 位 FNV-1a，初值为 `2166136261`，乘数为 `16777619`。

```powershell
ffprobe -v error -show_packets -show_entries packet=stream_index,pos,size,dts,pts,duration `
  -of json tests/fixtures/media-colorbars.mp4
```

| 轨道 | 包数 | 压缩样本合计 | FNV-1a |
| --- | ---: | ---: | --- |
| AVC | 30 | 3,671 字节 | `dfed5da0` |
| AAC | 109 | 10,024 字节 | `c7b9e1a7` |

自检把嵌入的样本写到临时文件，从同一个本机文件入口读完整样本，并用截至第一个 `mdat` 最后一个字节前的副本验证截断。上述 FNV-1a 只用于压缩样本对拍；画面与 PCM 的参考输出另行生成，运行自检不需要 FFmpeg。

`media-colorbars.s16le` 是直接由同一 fMP4 解码的 44.1 kHz、双声道交错、little-endian 16-bit PCM。共 111,616 个立体声采样帧（446,464 字节），包含样本原始时间线上的全部 109 个 AAC 包，不作首尾裁剪。SHA-256 为 `3548B9A6F3231477D7198165346EF114A7F2923496DD283C1627D8B58B9CFA2C`。用与源样本相同的 FFmpeg 9.0.2 可重新生成：

```powershell
ffmpeg -hide_banner -loglevel error -i tests/fixtures/media-colorbars.mp4 `
  -map 0:a:0 -c:a pcm_s16le -f s16le tests/fixtures/media-colorbars.s16le
```

`media-colorbars-bt601.bgra` 是第一张可见帧的 160×120、top-down BGRA 参考，76,800 字节。样本视频报告 BT.470BG（与这里使用的 BT.601 转换矩阵相同）、有限范围。测试考虑 FFmpeg 与 C 定点舍入的差异，允许每颜色通道最大差 3；alpha 精确匹配。SHA-256：`9E192D186A27F8D49F6A41637AB4DBBB0766E818A385FDD04B5B66D32AE91444`。

```powershell
ffmpeg -hide_banner -loglevel error -i tests/fixtures/media-colorbars.mp4 -map 0:v:0 -frames:v 1 `
  -vf 'scale=in_color_matrix=bt601:in_range=tv:out_range=pc:flags=neighbor+accurate_rnd+bitexact,format=bgra' `
  -f rawvideo tests/fixtures/media-colorbars-bt601.bgra
```

### 声画对齐提示样本

`media-sync-cues.mp4`（8,560 B）同样由生成器合成，无第三方内容。160×120、12 fps、30 帧 H.264 Baseline 与 44.1 kHz 双声道 AAC-LC。三个不同亮度的双帧闪光配 997 Hz、100 ms 音段；先解码再用实际时间戳判断，不能假定逻辑上的 0.5/1.25/2.0 秒等于容器时间戳。FFmpeg 9.0.2 生成并复核；固定 SHA-256 `F6B7F2582D58E5B419228FB2DE571FAAF3CB9C10FF0590A6D921EB87B14A55FE`。

```powershell
python tools/generate_media_sync_fixture.py --verify-reference
# 明确要重建固定样本时才运行：
python tools/generate_media_sync_fixture.py --generate --verify-reference
```

| 提示 | 画面 PTS（µs，向下取整） | 双声道样本首次超过绝对值 6000 的索引 | PCM 最后一次越过阈值 |
| --- | ---: | ---: | ---: |
| 1 | 523275 | 23078 | 27484 |
| 2 | 1273275 | 56149 | 60557 |
| 3 | 2023275 | 89227 | 93634 |

C 探针允许 PCM 提示开始 ±8 样本，验证三个独立短音和提交画面颜色。以媒体音频钟测画面提交减去提示样本时间，诊断范围 −2 到 +80 ms；此指标不包括显示器刷新和外部音频链路。`--verify-reference` 只在开发机需要 FFmpeg，Win98 执行端不依赖它。

### B 帧重排样本

`media-reordered.mp4` 使用 FFmpeg 自带的 `testsrc2` 与正弦波，无第三方素材。30 帧、160×120、12 fps、H.264 Main Profile，固定 B 帧策略，视频时间基 1/12288；音轨仍是 44.1 kHz 双声道 AAC-LC。视频解码顺序与显示顺序不同，首帧 PTS 为 2048（非零），用于验证不套用固定 PTS 偏移、不把输入序号当作显示序号。SHA-256：`19CD7823ADD8FCD2957158B1550FA911EAC3534D50FBA5A80BCD3636D9676842`。

```powershell
ffmpeg -hide_banner -loglevel error -f lavfi -i 'testsrc2=size=160x120:rate=12' `
  -f lavfi -i 'sine=frequency=997:sample_rate=44100' -t 2.5 -map 0:v:0 -map 1:a:0 `
  -c:v libx264 -profile:v main -bf 2 -g 9 -threads:v 1 -pix_fmt yuv420p `
  -x264-params 'b-adapt=0:aud=1' -c:a aac -profile:a aac_low -ac 2 -b:a 32k `
  -map_metadata -1 -movflags '+empty_moov' -frag_duration 500000 tests/fixtures/media-reordered.mp4
python tools/generate_media_reordered_ref.py --check
```

`--check` 重新读取 FFprobe 包序和 FFmpeg `passthrough` 的 30 个 YUV 帧，用 PTS 排序的输入序号、原始时长和每帧 YUV FNV-1a 核对 `tests/media_reordered_ref.inc`。探针在 Win98 运行时不依赖 FFmpeg。

`media-video-only.mp4` 从上述自制色条样本仅复用 H.264 轨，供无声卡回归。长度 5,362 B，SHA-256 为 `29CB1BC16F1269957E7D2AAFF200435225B0EF2C193EC039996D7A3D8FF94F40`。首帧沿用同一 BGRA 参考。

```powershell
ffmpeg -hide_banner -loglevel error -i tests/fixtures/media-colorbars.mp4 -map 0:v:0 -c copy `
  -map_metadata -1 -movflags '+empty_moov' -frag_duration 500000 tests/fixtures/media-video-only.mp4
```

`media-buffer-colors.mp4` 是自制的单 AVC 轨样片。它以 12 fps 播放 2.5 秒，前 1.5 秒红色，随后切换为蓝色。`tests/network_video_autodebug.py` 在第 4 个 `moof` 前插入 `free` 盒，令蓝色部分需要第二次 HTTP Range 请求。样片 SHA-256 为 `753CA1EA6FFDB1DDC31EB0128EF5ECA3E83BF9B2D99B50C14482C2792A3E2CF6`。

```powershell
ffmpeg -hide_banner -loglevel error -f lavfi -i 'color=c=red:s=160x120:r=12:d=2.5' `
  -vf "drawbox=color=blue:t=fill:enable='gte(t,1.5)'" -map 0:v:0 -c:v libx264 `
  -profile:v baseline -pix_fmt yuv420p -threads:v 1 -g 6 -sc_threshold 0 -an `
  -map_metadata -1 -movflags '+empty_moov+default_base_moof' -frag_duration 500000 `
  tests/fixtures/media-buffer-colors.mp4
```
