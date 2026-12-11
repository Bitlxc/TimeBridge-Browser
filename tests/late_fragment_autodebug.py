"""Exercise a same-document fragment beyond the native reading preview."""
import argparse
from pathlib import Path
import re

from PIL import Image, ImageChops

from table_row_boundaries_autodebug import execute


OPENING = 'Long document opening'
LINK = 'Go to appendix'
APPENDIX = 'Appendix beyond preview'
LINE = 'This is visible reading text ahead of the later appendix. '


def make_page():
    paragraphs = [f'{LINE * 3} Paragraph {n:03d}.' for n in range(195)]
    assert sum(len(paragraph) for paragraph in paragraphs) > 28000
    body = ''.join(f'<p>{paragraph}</p>' for paragraph in paragraphs)
    return (f'<!doctype html><h1>{OPENING}</h1><p><a href="#appendix">{LINK}</a></p>'
            f'{body}<h2 id="appendix">{APPENDIX}</h2><p>End marker.</p>').encode('ascii')


def run_direct(exe, guest):
    commands = f"""TBDEBUG 1
ON_FAILURE_SHOT failure
OPEN {{base}}/index
WAIT COMPLETE 20000
CLICK_TEXT "Read the appendix"
WAIT FIRST_PAINT 20000
ASSERT_VISIBLE "{APPENDIX}"
ASSERT_ABSENT "{OPENING}"
SHOT direct
BACK
WAIT COMPLETE 20000
ASSERT_VISIBLE "Read the appendix"
SHOT back
EXIT
"""
    pages = {'/direct': make_page(), '/index': b'<p><a href="/direct#appendix">Read the appendix</a></p>'}
    execute(exe, guest, pages, commands, dict.fromkeys(pages, 1),
            lambda _log, _result: print('PASS first paint at the late fragment and Back to the previous page'),
            'late-fragment-direct')


def run_reuse(exe, guest, eviction=False):
    # Query-preserving same-document alias and an encoded ID. Use a sheet
    # as the only source of the appendix width and the hidden duplicate.
    page = make_page().replace(b'<!doctype html>', b'<!doctype html><link rel=stylesheet href=/range.css>')
    page = page.replace(b'<h1>', b'<main><h1>', 1)
    page = page.replace(b'<p><a href="#appendix">', b'<p><a href="./click?test=1#appendix%20late">', 1)
    page = page.replace(b'<h2 id="appendix">', b'<div class=hidden><h2 id="appendix late">Hidden duplicate</h2></div>'
                        b'<h2 id="appendix late">') + b'</main>'
    commands = f"""TBDEBUG 1
ON_FAILURE_SHOT failure
OPEN {{base}}/click?test=1
WAIT COMPLETE 20000
SCROLL 1
ASSERT_VISIBLE "{LINK}"
SHOT before
CLICK_TEXT "{LINK}"
WAIT FIRST_PAINT 20000
ASSERT_VISIBLE "{APPENDIX}"
ASSERT_ABSENT "Hidden duplicate"
SHOT appendix
BACK
WAIT COMPLETE 20000
ASSERT_VISIBLE "{LINK}"
SHOT back
CLICK_TEXT "{LINK}"
WAIT COMPLETE 20000
ASSERT_VISIBLE "{APPENDIX}"
SHOT repeat
EXIT
"""
    pages = {'/click?test=1': page,
             '/range.css': (b'main{padding-left:47px}h2{font-size:28px}.hidden{display:none}', 'text/css')}
    expect = dict.fromkeys(pages, 1)
    if eviction:
        commands = commands.replace('SHOT back\n', """SHOT back
OPEN {base}/other
WAIT COMPLETE 20000
ASSERT_VISIBLE "Unrelated document"
BACK
WAIT COMPLETE 20000
""")
        pages['/other'] = b'<h1>Unrelated document</h1>'
        expect.update({'/other': 1, '/click?test=1': 2, '/range.css': 2})

    def assess(log, result):
        probes = [tuple(map(int, m)) for m in re.findall(
            rf'layout-probe {re.escape(LINK)} rows=\d+ pending=\d+ top=(\d+) line=\d+ x=(\d+) y=(\d+) visible=1', log)]
        assert len(probes) == 4 and probes[0][0] > 0 and all(p == probes[0] for p in probes), probes
        appendix = [int(x) for x in re.findall(
            rf'layout-probe {re.escape(APPENDIX)} rows=\d+ pending=\d+ top=\d+ line=\d+ x=(\d+) y=\d+ visible=1', log)]
        assert len(appendix) == 2 and appendix == [probes[0][1]] * 2 and appendix[0] >= 47, appendix

        def frame(label):
            path, = result.glob(f'*-{label}.bmp')
            with Image.open(path) as image:
                return image.convert('RGB').crop((0, 90, 1010, 736))

        assert ImageChops.difference(frame('before'), frame('back')).getbbox() is None
        assert ImageChops.difference(frame('appendix'), frame('repeat')).getbbox() is None
        print('PASS source/CSS reuse, encoded fragment, hidden target, nonzero Back and repeat pixels', probes[0], appendix)

    execute(exe, guest, pages, commands, expect, assess, 'late-fragment-reuse')


def run(exe, guest, baseline):
    destination = OPENING if baseline else APPENDIX
    commands = f"""TBDEBUG 1
ON_FAILURE_SHOT failure
OPEN {{base}}/direct#appendix
WAIT COMPLETE 20000
ASSERT_VISIBLE "{destination}"
SHOT direct
OPEN {{base}}/click
WAIT COMPLETE 20000
ASSERT_VISIBLE "{LINK}"
SHOT before
CLICK_TEXT "{LINK}"
WAIT COMPLETE 20000
ASSERT_VISIBLE "{destination}"
SHOT after
"""
    if not baseline:
        commands += f"""BACK
WAIT COMPLETE 20000
ASSERT_VISIBLE "{LINK}"
SHOT back
"""
    commands += 'EXIT\n'
    page = make_page()
    # A same-document jump and Back should reuse the downloaded response.
    execute(exe, guest, {'/direct': page, '/click': page}, commands, {'/direct': 1, '/click': 1},
            lambda log, result: print('Reproduced both late-fragment failures' if baseline else
                                      'PASS direct late fragment, same-document jump and Back'),
            'late-fragment-acceptance')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('exe', type=Path)
    parser.add_argument('--guest', action='store_true')
    parser.add_argument('--baseline', action='store_true', help='expect the old preview truncation')
    parser.add_argument('--direct', action='store_true', help='validate the incoming URL fragment alone')
    parser.add_argument('--reuse', action='store_true', help='verify source and stylesheet ownership after Back')
    parser.add_argument('--eviction', action='store_true', help='ensure a different document invalidates source reuse')
    args = parser.parse_args()
    if args.reuse or args.eviction:
        run_reuse(args.exe, args.guest, args.eviction)
    elif args.direct:
        run_direct(args.exe, args.guest)
    else:
        run(args.exe, args.guest, args.baseline)
