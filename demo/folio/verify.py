"""Compare the native top/end viewports with the host browser render in this theme."""
import argparse
import json
from pathlib import Path
from PIL import Image, ImageChops

THEMES = {
    'Elegant': ('FAFBFC', '3A4149', '646E7B', '4A5568'),
    'PinkGreen': ('FDFCFB', '3D3935', '71655E', '8B7E77'),
}

def verify(reference, layout, run, theme):
    source = Image.open(reference).convert('L')
    bg, *colors = [bytes.fromhex(color) for color in THEMES[theme]]
    data = json.loads(layout.read_text(encoding='utf-8'))
    target = Image.new('RGB', source.size, tuple(bg))
    for slot in data['slots']:
        fg = colors[['ink','muted','accent'].index(slot['role'])]
        area = tuple(slot['paintBounds'])
        mask = source.crop(area)
        channels = [mask.point([(b*v + f*(255-v) + 127)//255 for v in range(256)]) for b,f in zip(bg,fg)]
        target.paste(Image.merge('RGB', channels), area[:2])
    expected_links = [link['bounds'] for slot in data['slots'] for link in slot['links']]
    actual_links = [[int(n) for n in line.split(',')] for line in (run/'folio_links.csv').read_text().splitlines()]
    if actual_links != expected_links:
        raise SystemExit(f'Link bounds differ: {actual_links} / {expected_links}')
    for filename, y in [('folio_top.bmp',0), ('folio_end.bmp',source.height-648)]:
        actual = Image.open(run/filename).convert('RGB').crop((0,88,1024,736))
        diff = ImageChops.difference(actual, target.crop((0,y,1024,y+648)))
        if diff.getbbox():
            raise SystemExit(f'{filename}: diff bounds {diff.getbbox()}, channels {diff.getextrema()}')
        print(theme, filename, 'matches 1024 x 648 pixels')

if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('reference', type=Path)
    parser.add_argument('run', type=Path)
    parser.add_argument('theme', choices=THEMES)
    parser.add_argument('--layout', type=Path, default=Path(__file__).resolve().parent/'layout.json')
    args = parser.parse_args()
    verify(args.reference, args.layout, args.run, args.theme)
