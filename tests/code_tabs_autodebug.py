"""Check preformatted tabs alongside ordinary layout and real table stops."""
import argparse
from pathlib import Path
import re

from PIL import Image, ImageChops
from table_row_boundaries_autodebug import execute


TABLE = ('<table style="width:520px"><tbody>'
         '<tr><td><strong>Table first cell</strong></td><td>Table second cell</td></tr>'
         '<tr><td>Table next row</td><td>Table final cell</td></tr></tbody></table>')
CODE = ('<pre>Line before tabs\n\t<a href="/target">Indented link</a>'
        '\n\t\tDeeper example\nPlain example\n\tSample \tMiddle stop\n'
        '\t\t\t\t\t\t\t\tAfter excessive indentation</pre>')


def page(tabbed=False, table=False, narrow=False):
    pre = CODE if tabbed else CODE.replace('\t', ' ')
    if narrow:
        pre = pre.replace('<pre>', '<pre style="width:48px">')
    return ('<!doctype html><meta charset="utf-8"><h1>Code indentation probe</h1>' + pre +
            (TABLE if table else '') + '<p>After example block</p>').encode()


SCRIPT = '''TBDEBUG 1
ON_FAILURE_SHOT failure
OPEN {base}/tab
WAIT COMPLETE 12000
LOG tab-only
ASSERT_VISIBLE "Indented link"
ASSERT_VISIBLE "Deeper example"
ASSERT_VISIBLE "Plain example"
ASSERT_VISIBLE "Sample"
ASSERT_VISIBLE "Middle stop"
ASSERT_VISIBLE "After example block"
SHOT tabs
CLICK_TEXT "Indented link"
WAIT COMPLETE 10000
ASSERT_VISIBLE "Code destination"
BACK
WAIT COMPLETE 10000
ASSERT_VISIBLE "Indented link"
SHOT returned
DRAG_READER 12 110 510 165
ASSERT_SELECTED "Indented link"
ASSERT_SELECTED "Deeper example"
OPEN {base}/table
WAIT COMPLETE 12000
LOG table-only
ASSERT_VISIBLE "Table first cell"
ASSERT_VISIBLE "Table second cell"
OPEN {base}/mixed
WAIT COMPLETE 12000
LOG mixed
ASSERT_VISIBLE "Deeper example"
ASSERT_VISIBLE "Plain example"
ASSERT_VISIBLE "Table first cell"
ASSERT_VISIBLE "Table second cell"
SHOT mixed
OPEN {base}/narrow
WAIT COMPLETE 12000
LOG narrow
ASSERT_TEXT "After excessive indentation"
JUMP "After example block"
ASSERT_VISIBLE "After example block"
EXIT
'''


def assess(log, result, baseline):
    marks = re.findall(r'^\d+ ms step \d+ (tab-only|table-only|mixed|narrow) line \d+$', log, re.M)
    assert marks == ['tab-only', 'table-only', 'mixed', 'narrow'], marks
    if baseline:
        tab, remainder = log.split('tab-only line ', 1)
        table = remainder.split('table-only line ', 1)[0].split('returned', 1)[-1]
        assert re.search(r'native-fallback.*tables=0', tab), tab
        assert 'flow-fallback' in tab and 'tabs=0' in tab and 'has-tab=1' in tab, tab
        assert re.search(r'flow-first.*ready=1', table), table
        print('PASS baseline: tabs alone cause whole-page fallback')
        return
    assert 'native-fallback' not in log and 'flow-fallback' not in log, log
    probes = re.findall(r'layout-probe (.*?) rows=(\d+) pending=0 top=\d+ line=\d+ x=(\d+) y=\d+ visible=1', log)
    points = {name: int(x) for name, count, x in probes if int(count)}
    assert points['Plain example'] < points['Indented link'] < points['Deeper example'], points
    assert points['Sample'] == points['Indented link'], points
    assert points['Middle stop'] == points['Deeper example'], points
    assert points['Table first cell'] < points['Table second cell'], points
    frames = []
    for name in ('tabs', 'returned'):
        shot, = result.glob(f'*-{name}.bmp')
        with Image.open(shot) as im:
            frames.append(im.convert('RGB').crop((0, 90, 830, 710)))
    assert not ImageChops.difference(*frames).getbbox()
    print('PASS preserved indentation, table geometry, link and Back pixels')


def run(exe, guest, baseline):
    pages = {'/tab': page(tabbed=True), '/table': page(table=True),
             '/mixed': page(tabbed=True, table=True), '/narrow': page(tabbed=True, narrow=True),
             '/target': b'<h1>Code destination</h1>'}
    script = SCRIPT
    if baseline:
        script = re.sub(r'^(DRAG_READER|ASSERT_SELECTED).*\n', '', script, flags=re.M)
    execute(exe, guest, pages, script, dict.fromkeys(pages, 1),
            lambda log, result: assess(log, result, baseline), 'code-tabs')


def public(exe, guest, sample, baseline):
    cases = {
        'go': ('https://pkg.go.dev/strings', 'Package strings implements simple functions',
               'fmt.Println(s == clone)'),
        'freebsd': ('https://man.freebsd.org/cgi/man.cgi?query=getopt&sektion=3',
                    'Standard C Library', 'Library Functions Manual'),
        'curl': ('https://curl.se/libcurl/c/CURLOPT_TIMEOUT.html',
                 'maximum time the transfer is allowed to complete', 'curl_easy_cleanup(curl);'),
    }
    url, text, code = cases[sample]
    commands = f'''TBDEBUG 1
ON_FAILURE_SHOT failure
OPEN {url}
WAIT FIRST_PAINT 35000
LOG source-first
WAIT COMPLETE 35000
LOG source-complete
ASSERT_TEXT "{text}"
JUMP "{code}"
ASSERT_VISIBLE "{code}"
SHOT public
OPEN {{base}}/return
WAIT COMPLETE 10000
ASSERT_VISIBLE "Independent return destination"
BACK
WAIT COMPLETE 35000
ASSERT_VISIBLE "{code}"
SHOT public-returned
EXIT
'''

    def check(log, result):
        assert bool(re.search(r'native-fallback', log)) == baseline, log
        probes = re.findall(rf'layout-probe {re.escape(code)} rows=(\d+) pending=0 top=\d+ '
                            r'line=\d+ x=(\d+) y=\d+ visible=1', log)
        before, returned = probes
        assert before == returned and (int(before[0]) > 0) != baseline, probes
        frames = []
        for name in ('public', 'public-returned'):
            shot, = result.glob(f'*-{name}.bmp')
            with Image.open(shot) as im:
                frames.append(im.convert('RGB').crop((0, 90, 830, 710)))
        assert not ImageChops.difference(*frames).getbbox()
        print(f'PASS {sample} origin and Back pixels, baseline={baseline}, rows={before[0]}, x={before[1]}')

    pages = {'/return': b'<h1>Independent return destination</h1>'}
    execute(exe, guest, pages, commands, {'/return': 1}, check, 'code-tabs-public', timeout=100)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('exe', type=Path)
    parser.add_argument('--guest', action='store_true')
    parser.add_argument('--baseline', action='store_true')
    parser.add_argument('--public', choices=('go', 'freebsd', 'curl'))
    args = parser.parse_args()
    if args.public:
        public(args.exe, args.guest, args.public, args.baseline)
    else:
        run(args.exe, args.guest, args.baseline)
