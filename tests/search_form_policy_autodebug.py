"""Exercise static GET forms under explicit author submission policies."""
import argparse
from collections import Counter
from http.server import ThreadingHTTPServer
from pathlib import Path
import re
from threading import Thread

from table_row_boundaries_autodebug import Origin, execute


PUBLIC = '''TBDEBUG 1
ON_FAILURE_SHOT failure
OPEN https://rubygems.org/search?query=timebridge_probe_no_match_224193
WAIT COMPLETE 35000
JUMP "Open search"
CLICK_TEXT "Open search"
WAIT TEXT 5000 "Open search"
JUMP "timebridge_probe_no_match_224193"
CLICK_TEXT "timebridge_probe_no_match_224193"
QUERY_ACCEPT "sinatra"
WAIT COMPLETE 35000
ASSERT_TEXT "sinatra-contrib"
JUMP "sinatra-contrib"
SHOT results
BACK
WAIT COMPLETE 35000
ASSERT_TEXT "Open search"
JUMP "timebridge_probe_no_match_224193"
CLICK_TEXT "timebridge_probe_no_match_224193"
QUERY_CANCEL
EXIT
'''


FORM = b"""<h1>Document search</h1>
<form method=get action=/find accept-charset=UTF-8>
<input type=search name=q placeholder='Find the document'>
<template><input type=hidden name=ignored value=hidden><input type=submit name=ignored value=hidden></template>
<input type=submit value='Submit document search'></form>
<p><a href=/article>Read the index article</a></p>"""
SELF = "default-src 'self'; form-action 'self' https://example.invalid/session"
FORBIDDEN = {
    '/intersection': (SELF, "form-action 'none'"),
    '/sandboxed': (SELF, 'sandbox allow-same-origin'),
    '/remote-only': ('form-action https://example.invalid/session',),
}

FIXTURE = '''TBDEBUG 1
ON_FAILURE_SHOT failure
OPEN {base}/form
WAIT COMPLETE 10000
ASSERT_ABSENT "ignored"
CLICK_TEXT "Submit document search"
QUERY_ACCEPT "local"
WAIT COMPLETE 10000
ASSERT_VISIBLE "Search result stayed local"
BACK
WAIT COMPLETE 10000
CLICK_TEXT "Find the document"
QUERY_ACCEPT "remote"
WAIT ERROR 10000 "Search redirect left its origin"
BACK
WAIT COMPLETE 10000
CLICK_TEXT "Find the document"
QUERY_CANCEL
ASSERT_VISIBLE "Document search"
'''


class PolicyOrigin(Origin):
    sink = ''

    def do_GET(self):
        if self.path in ('/find?q=local', '/find?q=remote'):
            self.server.hits[self.path] += 1
            self.send_response(302)
            self.send_header('Location', '/result' if self.path.endswith('local') else self.sink)
            self.send_header('Content-Length', '0')
            self.end_headers()
            return
        if self.path == '/form' or self.path in FORBIDDEN:
            self.server.hits[self.path] += 1
            self.send_response(200)
            self.send_header('Content-Type', 'text/html; charset=utf-8')
            for policy in FORBIDDEN.get(self.path, (SELF, "form-action 'self'")):
                self.send_header('Content-Security-Policy', policy)
            self.send_header('Content-Length', str(len(FORM)))
            self.end_headers()
            self.wfile.write(FORM)
            return
        super().do_GET()


def fixture(exe, guest):
    bind = '192.168.64.1' if guest else '127.0.0.1'
    with ThreadingHTTPServer((bind, 0), Origin) as sink:
        sink.hits = Counter()
        sink.pages = {'/sink': b'<h1>Cross origin target</h1>'}
        PolicyOrigin.sink = f'http://{bind}:{sink.server_port}/sink'
        worker = Thread(target=sink.serve_forever, daemon=True)
        worker.start()
        try:
            pages = {'/article': b'<h1>Safe article opened</h1>', '/result': b'<h1>Search result stayed local</h1>'}
            expect = {'/form': 1, '/find?q=local': 1, '/find?q=remote': 1, '/result': 1, '/article': 3}
            script = FIXTURE
            for url in FORBIDDEN:
                expect[url] = 1
                script += f'''OPEN {{base}}{url}
WAIT COMPLETE 10000
CLICK_TEXT "Find the document"
CLICK_TEXT "Read the index article"
WAIT COMPLETE 10000
ASSERT_VISIBLE "Safe article opened"
'''
            execute(exe, guest, pages, script + 'EXIT\n', expect, lambda *_: None,
                    'search-form-policy', origin=PolicyOrigin)
            assert not sink.hits, sink.hits
            print('PASS explicit self policy, policy intersection, sandbox, and redirect origin')
        finally:
            sink.shutdown()
            worker.join()


def replay(exe, guest, source):
    page = source.read_bytes()
    form = re.search(rb'<form(?=[^>]*\baction="/search")(?=[^>]*\baccept-charset="UTF-8")[^>]*>.*?</form>',
                     page, re.S)
    if not form:
        raise ValueError('Saved page does not contain the RubyGems search form')
    sample = form.group()
    assert b'<template' in sample and b'timebridge_probe_no_match_224193' in sample
    pages = {'/visible-form': b'<h1>Visible original form markup</h1>' + sample,
             '/search?query=sinatra': b'<h1>Replay received Sinatra query</h1>'}
    script = '''TBDEBUG 1
ON_FAILURE_SHOT failure
OPEN {base}/visible-form
WAIT COMPLETE 10000
CLICK_TEXT "timebridge_probe_no_match_224193"
QUERY_ACCEPT "sinatra"
WAIT COMPLETE 10000
ASSERT_VISIBLE "Replay received Sinatra query"
BACK
WAIT COMPLETE 10000
CLICK_TEXT "timebridge_probe_no_match_224193"
QUERY_CANCEL
ASSERT_VISIBLE "Visible original form markup"
EXIT
'''

    class ReplayOrigin(Origin):
        def end_headers(self):
            self.send_header('Content-Security-Policy', SELF)
            super().end_headers()

    execute(exe, guest, pages, script, dict.fromkeys(pages, 1),
            lambda *_: print('PASS saved RubyGems form with visible ancestor and exact GET'),
            'search-form-policy', origin=ReplayOrigin)


COLLAPSED_PAGE = b"""<!doctype html><meta charset=utf-8><title>Search panel fixture</title>
<style>
.search-panel, .collapsed-proof { display: none; }
@media (min-width: 1200px) { .search-panel { display: flex; } }
</style>
<header><h1>Package directory</h1>
<div class=tools><button type=button aria-label="Open package search" aria-expanded=false
 aria-controls=package-search><svg width=16 height=16><circle cx=7 cy=7 r=5 /></svg></button></div>
<div class=panels><div id=package-search class=search-panel>
<form method=get action=/packages accept-charset=UTF-8>
<input type=search name=q placeholder="Find a package">
<input type=submit value="Search the directory">
</form></div></div>
<p class=collapsed-proof>Author CSS did not hide this text</p>
</header><main><p>Browse the package index.</p></main>"""

COLLAPSED = '''TBDEBUG 1
ON_FAILURE_SHOT failure
OPEN {base}/directory
WAIT COMPLETE 10000
ASSERT_VISIBLE "Browse the package index."
ASSERT_ABSENT "Author CSS did not hide this text"
ASSERT_ABSENT "Find a package"
CLICK_TEXT "Open package search"
WAIT TEXT 5000 "Find a package"
ASSERT_VISIBLE "Find a package"
CLICK_TEXT "Open package search"
WAIT ABSENT 5000 "Find a package"
CLICK_TEXT "Open package search"
WAIT TEXT 5000 "Find a package"
CLICK_TEXT "Find a package"
QUERY_ACCEPT "sinatra"
WAIT COMPLETE 10000
ASSERT_VISIBLE "Package search returned Sinatra"
BACK
WAIT COMPLETE 10000
ASSERT_VISIBLE "Browse the package index."
ASSERT_TEXT "Open package search"
ASSERT_TEXT "Find a package"
EXIT
'''


def collapsed(exe, guest):
    pages = {'/directory': COLLAPSED_PAGE,
             '/packages?q=sinatra': b'<h1>Package search returned Sinatra</h1>'}
    expect = {path: 1 for path in pages}
    execute(exe, guest, pages, COLLAPSED, expect,
            lambda *_: print('PASS responsive search panel open, close, submission and Back'),
            'search-form-collapsed')


def run(exe, guest, public, replay_source, collapsed_panel=False):
    if public:
        execute(exe, guest, {}, PUBLIC, {},
                lambda _log, _result: print('PASS RubyGems search and Back'),
                'search-form-policy', timeout=120)
    elif replay_source:
        replay(exe, guest, replay_source)
    elif collapsed_panel:
        collapsed(exe, guest)
    else:
        fixture(exe, guest)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('exe', type=Path)
    parser.add_argument('--guest', action='store_true')
    source = parser.add_mutually_exclusive_group()
    source.add_argument('--public', action='store_true')
    source.add_argument('--replay', type=Path)
    source.add_argument('--collapsed', action='store_true')
    args = parser.parse_args()
    run(args.exe, args.guest, args.public, args.replay, args.collapsed)
