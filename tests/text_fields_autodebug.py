"""Check read-only HTML text fields on a fixture and a public WAI page."""
import argparse
from pathlib import Path

from PIL import Image, ImageChops

from table_row_boundaries_autodebug import execute


URL = 'https://www.w3.org/WAI/tutorials/forms/instructions/'
PAGE = b'''<!doctype html><h1>Catalog filters</h1>
<style>.concealed {display:none}</style>
<form action="/unexpected"><p>Query: <input type=search name=q placeholder="Search &amp; browse"></p>
<p>Topic: <input name=topic type=text value="Rail &amp; road" placeholder="Unused hint"></p>
<p>Region: <input value="" placeholder="Type a region"></p>
<p>Empty: <input value="" placeholder="">No value here</p>
<p><input type=hidden value="Hidden data"> <input type=password value="Secret data" placeholder="Password hint">
<input class=concealed value="CSS hidden"><input aria-hidden=true value="ARIA hidden"></p>
<p><input type=text value="Snapshot" onclick="location.href='/unexpected'"> <a href="/guide">Read catalog guide</a></p></form>'''


def run(exe, guest, origin, baseline):
    opening = f'OPEN {URL}' if origin else 'OPEN {base}/filters'
    if origin:
        guide = 'OPEN {base}/guide'
        if baseline:
            probes = 'ASSERT_TEXT "Form Instructions"\nASSERT_ABSENT "Search: e.g. Apple Pie"\nJUMP "Form Instructions"\n'
        else:
            probes = ('ASSERT_TEXT "Search: e.g. Apple Pie"\nASSERT_TEXT "Email: joe@example.com"\n'
                      'JUMP "Search: e.g. Apple Pie"\nASSERT_VISIBLE "Search: e.g. Apple Pie"\n')
    else:
        guide = 'CLICK_TEXT "Read catalog guide"'
        probes = ('''ASSERT_VISIBLE "Query: Search & browse"
ASSERT_TEXT "Topic: Rail & road"
ASSERT_TEXT "Region: Type a region"
ASSERT_TEXT "Empty: No value here"
ASSERT_ABSENT "Unused hint"
ASSERT_ABSENT "Hidden data"
ASSERT_ABSENT "Secret data"
ASSERT_ABSENT "Password hint"
ASSERT_ABSENT "CSS hidden"
ASSERT_ABSENT "ARIA hidden"
ASSERT_VISIBLE "Read catalog guide"
''')
    commands = ('TBDEBUG 1\nON_FAILURE_SHOT failure\n' + opening + '\nWAIT COMPLETE 45000\n' + probes
                + 'SHOT before\n' + guide + '\nWAIT COMPLETE 12000\nASSERT_VISIBLE "Catalog guide arrived"\n'
                'BACK\nWAIT COMPLETE 16000\n' + probes + 'SHOT back\nEXIT\n')
    pages = {'/guide': b'<h1>Catalog guide arrived</h1>'}
    if not origin:
        pages['/filters'] = PAGE

    def assess(log, result):
        a, b = sorted(result.glob('*.bmp'))
        box = (0, 90, 1024, 736)
        with Image.open(a) as before, Image.open(b) as back:
            diff = ImageChops.difference(before.convert('RGB').crop(box), back.convert('RGB').crop(box))
            assert diff.getbbox() is None, diff.getbbox()
        print('PASS form text and Back pixels')

    execute(exe, guest, pages, commands, dict.fromkeys(pages, 1), assess, 'text-fields')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('exe', type=Path)
    parser.add_argument('--guest', action='store_true')
    parser.add_argument('--origin', action='store_true')
    parser.add_argument('--baseline', action='store_true')
    args = parser.parse_args()
    run(args.exe, args.guest, args.origin, args.baseline)
