"""Compare the actual SVG decoder with Edge at exactly the fitted pixel size."""
import argparse
import base64
import re
from pathlib import Path
import subprocess

import numpy as np
from PIL import Image
from playwright.sync_api import sync_playwright

ROOT = Path(__file__).resolve().parents[1]


def check(svg, prefix, fit=None, background="fdfcfb"):
    ppm = prefix.with_suffix('.ppm')
    subprocess.run([str(ROOT / 'build/test_image.exe'), str(svg), str(ppm), f'--bg={background}', *([fit] if fit else [])],
                   cwd=ROOT, check=True)
    actual = Image.open(ppm).convert('RGB')
    w, h = actual.size
    path = prefix.with_name(prefix.name + '-edge').with_suffix('.png')
    payload = base64.b64encode(svg.read_bytes()).decode('ascii')
    with sync_playwright() as pw:
        browser = pw.chromium.launch(channel='msedge', headless=True)
        page = browser.new_page(viewport={'width': w, 'height': h}, device_scale_factor=1)
        page.set_content(f'<body style="margin:0;background:#{background}"><img style="display:block;width:{w}px;height:{h}px" '
                         f'src="data:image/svg+xml;base64,{payload}"></body>')
        assert page.locator('img').evaluate('async i => {await i.decode(); return i.naturalWidth > 0}')
        page.screenshot(path=str(path))
        browser.close()
    want = np.asarray(Image.open(path).convert('RGB'), dtype=np.int16)
    got = np.asarray(actual, dtype=np.int16)
    delta = np.abs(want - got)
    print(f'SVG {w}x{h}: mean abs. channel error {delta.mean():.4f}/255; '
          f'pixels >24 error {(delta.max(axis=2)>24).mean():.4%}; '
          f'pixels differing {np.any(delta,axis=2).mean():.4%}')
    matte = np.array([int(background[i:i+2], 16) for i in (0, 2, 4)], dtype=np.int16)
    actual_ink = np.max(np.abs(got - matte), axis=2) > 24
    edge_ink = np.max(np.abs(want - matte), axis=2) > 24
    union = np.count_nonzero(actual_ink | edge_ink)
    overlap = np.count_nonzero(actual_ink & edge_ink)
    print(f'SVG foreground mask IoU: {overlap / union:.4%} '
          f'({np.count_nonzero(actual_ink ^ edge_ink)} mask pixels differ)')
    # This fixture has the same contours at both sizes. Edge disagreements
    # scale with the contour length (not area) when rendered smaller.
    assert delta.mean() < 2 and np.count_nonzero(delta.max(axis=2)>24) < 1.85*(w+h)
    actual.save(prefix.with_suffix('.png'))


if __name__ == '__main__':
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('svg', type=Path)
    p.add_argument('prefix', type=Path)
    p.add_argument('--fit', help='exact author size, e.g. 200x101')
    p.add_argument('--background', default='fdfcfb', metavar='RRGGBB')
    a = p.parse_args()
    if not re.fullmatch(r'[0-9a-fA-F]{6}', a.background):
        p.error('--background requires exactly six hexadecimal digits')
    check(a.svg.resolve(), a.prefix.resolve(), a.fit, a.background)
