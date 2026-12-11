"""Generate/check the fixed reordered AVC probe's FFprobe/FFmpeg reference."""
import argparse
import json
from pathlib import Path
import subprocess

ROOT = Path(__file__).resolve().parents[1]
FIXTURE = ROOT / "tests/fixtures/media-reordered.mp4"
REFERENCE = ROOT / "tests/media_reordered_ref.inc"
FRAME_BYTES = 160 * 120 * 3 // 2


def generate():
    packets = json.loads(subprocess.check_output([
        "ffprobe", "-v", "error", "-select_streams", "v:0", "-show_packets",
        "-show_streams", "-show_entries", "stream=time_base,width,height:packet=pts,dts,duration",
        "-of", "json", str(FIXTURE),
    ]))
    track, = packets["streams"]
    if (track["width"], track["height"], track["time_base"]) != (160, 120, "1/12288"):
        raise ValueError("unexpected fixture geometry or time base")
    rows = packets["packets"]
    if len(rows) != 30 or not all(a["dts"] < b["dts"] for a, b in zip(rows, rows[1:])):
        raise ValueError("unexpected packet count or decode order")
    scheduled = sorted(enumerate(rows, 1), key=lambda item: item[1]["pts"])
    if not any(a[0] > b[0] for a, b in zip(scheduled, scheduled[1:])):
        raise ValueError("fixture does not exercise presentation reordering")
    decoded = subprocess.check_output([
        "ffmpeg", "-v", "error", "-i", str(FIXTURE), "-map", "0:v:0",
        "-fps_mode", "passthrough", "-pix_fmt", "yuv420p", "-f", "rawvideo", "-",
    ])
    if len(decoded) != len(rows) * FRAME_BYTES:
        raise ValueError("reference is not one frame per video packet")
    lines = ["/* FFprobe packet identity in presentation order and FFmpeg YUV FNV-1a. */"]
    for i, (serial, packet) in enumerate(scheduled):
        digest = 2166136261
        for value in decoded[i * FRAME_BYTES:(i + 1) * FRAME_BYTES]:
            digest = ((digest ^ value) * 16777619) & 0xFFFFFFFF
        lines.append(f"  {{{serial}u, {packet['pts']}, {packet['duration']}u, UINT32_C(0x{digest:08x})}},")
    return "\n".join(lines) + "\n"


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--check", action="store_true")
    args = parser.parse_args()
    expected = generate()
    if args.check:
        if REFERENCE.read_text(encoding="ascii") != expected:
            raise SystemExit("FFmpeg/FFprobe reordered reference mismatch")
        print("30 reordered reference frames and packet stamps match")
    else:
        REFERENCE.write_bytes(expected.encode("ascii"))
