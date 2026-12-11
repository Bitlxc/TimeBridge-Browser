"""Exercise independent search controls and fixed GET fields in Win98."""
import argparse
from pathlib import Path
import re

from table_row_boundaries_autodebug import execute


SOURCE = Path(__file__).with_name('auto-debug') / 'go-packages-search-origin.tbs'
REPLAY = '''TBDEBUG 1
ON_FAILURE_SHOT failure
OPEN {base}/package-index
WAIT COMPLETE 15000
ASSERT_ABSENT "ignored-by-template"
JUMP "Homepage package query"
CLICK_TEXT "Homepage package query"
QUERY_ACCEPT "main"
WAIT COMPLETE 15000
ASSERT_VISIBLE "Homepage query reached the server"
BACK
WAIT COMPLETE 15000
JUMP "Header package query"
CLICK_TEXT "Header package query"
QUERY_ACCEPT "head"
WAIT COMPLETE 15000
ASSERT_VISIBLE "Header query retained its empty field"
BACK
WAIT COMPLETE 15000
CLICK_TEXT "Header package query"
QUERY_CANCEL
ASSERT_VISIBLE "Package directory replay"
OPEN {base}/ordered
WAIT COMPLETE 15000
ASSERT_ABSENT "Fixed internal value"
CLICK_TEXT "Find ordered entry"
QUERY_ACCEPT "value +&"
WAIT COMPLETE 15000
ASSERT_VISIBLE "All eligible fields reached the server in order"
BACK
WAIT COMPLETE 15000
ASSERT_VISIBLE "Find ordered entry"
EXIT
'''

ORDERED = b'''<h1>Ordered search fields</h1>
<form action="/ordered-results?obsolete=1">
<input type=hidden name=before value="Fixed internal value +&amp;">
<input type=search name=q placeholder="Find ordered entry">
<template><input type=hidden name=stale value=ignored-by-template></template>
<input type=hidden name=disabled value=omitted disabled>
<input hidden name=blank value="">
<input type=submit name=go value="Submit ordering">
<input type=hidden name=after value="a &amp; b">
</form>'''


def replay(exe, guest, original):
    forms = re.findall(rb'<form(?=[^>]*\baction="/search")[^>]*>.*?</form>', original.read_bytes(), re.S)
    assert len(forms) == 2 and b'<input name="m" value="" hidden>' in forms[0]
    placeholder = b'placeholder="Search packages or symbols"'
    assert all(form.count(placeholder) == 1 for form in forms)
    header = forms[0].replace(placeholder, b'placeholder="Header package query"')
    main = forms[1].replace(placeholder, b'placeholder="Homepage package query"')
    pages = {
        '/package-index': b'<h1>Package directory replay</h1><header>' + header + b'</header><main>' + main + b'</main>',
        '/search?q=main': b'<h1>Homepage query reached the server</h1>',
        '/search?q=head&m=': b'<h1>Header query retained its empty field</h1>',
        '/ordered': ORDERED,
        '/ordered-results?before=Fixed+internal+value+%2B%26&q=value+%2B%26&blank=&go=Submit+ordering&after=a+%26+b':
            b'<h1>All eligible fields reached the server in order</h1>',
    }
    execute(exe, guest, pages, REPLAY, dict.fromkeys(pages, 1),
            lambda *_: print('PASS independent inputs, exact ordered GET, Back and cancel'), 'go-packages-search-replay')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('exe', type=Path)
    parser.add_argument('--guest', action='store_true')
    parser.add_argument('--replay', type=Path)
    args = parser.parse_args()
    if args.replay:
        replay(args.exe, args.guest, args.replay)
    else:
        execute(args.exe, args.guest, {}, SOURCE.read_text(encoding='ascii'), {},
                lambda *_: print('PASS Go Packages search, result and Back'), 'go-packages-search-origin', timeout=140)
