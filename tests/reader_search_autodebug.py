"""Exercise two independent GET forms in a regular reading page."""
import argparse
from pathlib import Path

from table_row_boundaries_autodebug import execute

FIXTURE = b'''<!doctype html><body><header><h1>Independent searches</h1>
<form action="/site" role="search"><input type=submit name=go value="Run site search +&amp;">
<label>Site <input type=search name=term placeholder="Find site pages"></label></form></header>
<form id=theme><button type=button>Theme</button></form><main><h2>Documentation</h2>
<form action="/manual"><label>Manual <input name=q placeholder="Find the manual"></label><button>Find</button></form>
<form action="/unexpected" method=post><input name=q placeholder="Postal form"></form>
<form action="/unexpected"><input name=q placeholder="Private form"><input type=hidden name=x value=secret></form>
<p>Search fixtures are ready.</p></main></body>'''
RESULT = b'''<h1>Manual search result</h1>
<form action=/manual><input name=q value="Refine this query">
<input type=submit name=go value="Run refined search"></form>
<p>Search again without returning to the index.</p>'''

PRESSURE = (b'<!doctype html><h1>Many links</h1>'
            + b'<p>'.join(f'<a href="/unrequested{i}">Reference {i}</a>'.encode() for i in range(80))
            + b'<form action=/manual><input type=search name=q placeholder="Find despite link pressure">'
              b'<input type=submit name=go value="Search within these references"></form>')

TEST = '''TBDEBUG 1
ON_FAILURE_SHOT failure
OPEN {base}/docs
WAIT COMPLETE 15000
ASSERT_TEXT "Postal form"
ASSERT_TEXT "Private form"
CLICK_TEXT "Find site pages"
QUERY_CANCEL
ASSERT_VISIBLE "Independent searches"
CLICK_TEXT "Run site search +&"
QUERY_ACCEPT "alpha +&"
WAIT COMPLETE 15000
ASSERT_VISIBLE "Site search result"
BACK
WAIT COMPLETE 15000
CLICK_TEXT "Find the manual"
QUERY_ACCEPT "original"
WAIT COMPLETE 15000
ASSERT_VISIBLE "Manual search result"
CLICK_TEXT "Run refined search"
QUERY_ACCEPT "refined"
WAIT COMPLETE 15000
ASSERT_VISIBLE "Refined search result"
BACK
WAIT COMPLETE 15000
ASSERT_VISIBLE "Refine this query"
BACK
WAIT COMPLETE 15000
ASSERT_VISIBLE "Independent searches"
SHOT restored
OPEN {base}/pressure
WAIT COMPLETE 15000
JUMP "Search within these references"
CLICK_TEXT "Search within these references"
QUERY_ACCEPT "bounded"
WAIT COMPLETE 15000
ASSERT_VISIBLE "Search survived link pressure"
EXIT
'''

PUBLIC = '''TBDEBUG 1
ON_FAILURE_SHOT failure
OPEN https://www.postgresql.org/search/
WAIT COMPLETE 35000
ASSERT_TEXT "No search term specified."
JUMP "Search for..."
CLICK_TEXT "Search for..."
QUERY_ACCEPT "jsonb"
WAIT COMPLETE 35000
ASSERT_TEXT "jsonb"
WAIT ABSENT 2000 "No search term specified."
JUMP "jsonb"
SHOT results
BACK
WAIT COMPLETE 35000
ASSERT_TEXT "No search term specified."
JUMP "Search for..."
CLICK_TEXT "Search for..."
QUERY_CANCEL
ASSERT_VISIBLE "Search for..."
SHOT restored
EXIT
'''


ARCH = '''TBDEBUG 1
ON_FAILURE_SHOT failure
OPEN https://man.archlinux.org/
WAIT COMPLETE 35000
JUMP "Search manual page"
CLICK_TEXT "Search manual page"
QUERY_ACCEPT "ls"
WAIT COMPLETE 35000
ASSERT_TEXT "list directory contents"
JUMP "Search manual page"
CLICK_TEXT "Search manual page"
QUERY_ACCEPT "cat"
WAIT COMPLETE 35000
ASSERT_TEXT "concatenate files and print on the standard output"
JUMP "concatenate files and print"
SHOT result
BACK
WAIT COMPLETE 35000
ASSERT_TEXT "list directory contents"
JUMP "Search manual page"
CLICK_TEXT "Search manual page"
QUERY_CANCEL
ASSERT_VISIBLE "Search manual page"
BACK
WAIT COMPLETE 35000
ASSERT_TEXT "Search manual page"
EXIT
'''


def run(exe, guest, origin, arch):
    pages = {'/docs': FIXTURE, '/site?go=Run+site+search+%2B%26&term=alpha+%2B%26': b'<h1>Site search result</h1>',
             '/manual?q=original': RESULT, '/manual?q=refined&go=Run+refined+search': b'<h1>Refined search result</h1>',
             '/pressure': PRESSURE,
             '/manual?q=bounded&go=Search+within+these+references': b'<h1>Search survived link pressure</h1>'}
    public = origin or arch
    execute(exe, guest, {} if public else pages, ARCH if arch else PUBLIC if origin else TEST,
            {} if public else dict.fromkeys(pages, 1) | {'/docs': 2},
            lambda _log,_result: print('PASS independent GET search, cancellation, and Back'), 'reader-search',
            timeout=150 if arch else 75)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('exe', type=Path)
    parser.add_argument('--guest', action='store_true')
    origin = parser.add_mutually_exclusive_group()
    origin.add_argument('--origin', action='store_true')
    origin.add_argument('--arch', action='store_true')
    args = parser.parse_args()
    run(args.exe, args.guest, args.origin, args.arch)
