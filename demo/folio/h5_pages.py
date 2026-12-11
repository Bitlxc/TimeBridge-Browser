"""Persistent, read-only JavaScript pages on the modern conversion host."""
import asyncio
from concurrent.futures import Future
import hashlib
from http.client import HTTPException
from pathlib import Path
from queue import Queue, Empty
import threading
import time
from urllib.parse import urlsplit

from PIL import ImageFont
from article import encode_article

SNAPSHOT = Path(__file__).with_name('h5_snapshot.js').read_text(encoding='utf-8')


def origin(url):
    u = urlsplit(url)
    if u.scheme not in ('http', 'https') or not u.hostname or u.username is not None:
        raise ValueError('invalid H5 URL')
    return f'{u.scheme}://{u.netloc}'


class H5Pages:
    """One thread owns each Playwright context. Retire idle pages even without requests."""
    def __init__(self, urls, font, load_resource, idle=30):
        self.urls = frozenset(urls)
        for url in self.urls:
            origin(url)
        self.font = font
        self.load_resource = load_resource
        self.idle = idle
        self.lock = threading.Lock()
        self.workers = {}
        self.closed = False

    def render(self, url):
        future = Future()
        with self.lock:
            if self.closed or url not in self.urls:
                raise ValueError('H5 page unavailable')
            if url not in self.workers:
                if len(self.workers) >= 2:
                    raise ValueError('H5 sessions busy')
                queue = Queue()
                thread = threading.Thread(target=asyncio.run, args=(self._run(url, queue),), daemon=True)
                self.workers[url] = queue, thread
                thread.start()
            self.workers[url][0].put(future)
        try:
            return future.result(timeout=23)
        except TimeoutError:
            future.cancel()
            raise

    async def _run(self, url, queue):
        def unregister():
            if self.workers.get(url, (None,))[0] is queue:
                del self.workers[url]

        try:
            from playwright.async_api import async_playwright
            async with async_playwright() as pw:
                browser = await pw.chromium.launch(chromium_sandbox=True, timeout=8000)
                try:
                    ctx = await browser.new_context(service_workers='block', accept_downloads=False,
                                              viewport={'width': 1024, 'height': 648})
                    page = await ctx.new_page()
                    allowed = origin(url)
                    ws_origin = allowed.replace('http', 'ws', 1)
                    async def route_request(route):
                        req = route.request
                        if (req.method != 'GET' or origin(req.url) != allowed or
                                req.resource_type in ('image', 'media', 'font') or
                                (req.is_navigation_request() and
                                 (req.url != url or req.frame != page.main_frame))):
                            return await route.abort()
                        try:
                            body, mime, prior = await asyncio.to_thread(self.load_resource, req.url, allowed)
                        except (ValueError, OSError, HTTPException):
                            return await route.abort()
                        headers = {'content-type': mime}
                        if req.is_navigation_request():
                            policy = (f"default-src 'self'; script-src 'self' 'unsafe-inline'; "
                                      f"style-src 'self' 'unsafe-inline'; connect-src 'self' {ws_origin}; "
                                      "object-src 'none'; frame-src 'none'; worker-src 'none'; "
                                      "form-action 'none'; sandbox allow-scripts allow-same-origin")
                            headers['content-security-policy'] = f'{prior}, {policy}' if prior else policy
                        await route.fulfill(body=body, headers=headers)
                    await ctx.route('**/*', route_request)
                    await page.goto(url, wait_until='domcontentloaded', timeout=8000)
                    await page.wait_for_function("""() => {
                        const root = document.querySelector('main,article') || document.body;
                        return root && (root.innerText.trim() || root.querySelector('img[src]'));
                    }""", timeout=5000)
                    fonts = [ImageFont.truetype(self.font, n) for n in (20, 32)]
                    blocks = {}
                    # A failed source image has its own retry schedule. It may
                    # become available without another DOM mutation.
                    retries = {}
                    attempted = set()
                    def image(ref):
                        if origin(ref) != allowed:
                            raise OSError('cross-origin H5 image')
                        attempted.add(ref)
                        due, delay = retries.get(ref, (0, 0))
                        if due > time.monotonic():
                            raise OSError('H5 image retry pending')
                        try:
                            data = self.load_resource(ref, allowed)[0]
                        except (ValueError, OSError, HTTPException) as exc:
                            delay = min(60, delay * 2) if delay else 2
                            retries[ref] = time.monotonic() + delay, delay
                            raise OSError('H5 image unavailable') from exc
                        retries.pop(ref, None)
                        return data
                    version, previous, result = None, None, None
                    while True:
                        try:
                            job = await asyncio.to_thread(queue.get, True, self.idle)
                        except Empty:
                            with self.lock:
                                if not queue.empty():
                                    continue
                                unregister()
                            break
                        if job is None:
                            break
                        if not job.set_running_or_notify_cancel():
                            continue
                        try:
                            snap = await asyncio.wait_for(page.evaluate(SNAPSHOT, version), timeout=5)
                            html = snap['html'] if snap else previous
                            image_due = any(due <= time.monotonic() for due, _ in retries.values())
                            if html != previous or image_due:
                                attempted.clear()
                                layout, assets, _ = await asyncio.to_thread(encode_article, html, url, fonts, image, blocks)
                                for ref in retries.keys() - attempted:
                                    del retries[ref]
                                tag = '"' + hashlib.sha256(layout).hexdigest() + '"'
                                result = layout, assets, 2, tag
                                previous = html
                            if snap:
                                version = snap['version']
                            job.set_result(result)
                        except Exception as exc:
                            job.set_exception(ValueError(f'H5 snapshot unavailable: {exc}'))
                            if isinstance(exc, TimeoutError) or page.is_closed() or not browser.is_connected():
                                break
                finally:
                    await browser.close()
        except Exception as exc:
            reason = str(exc)
        else:
            reason = 'session ended'
        finally:
            with self.lock:
                unregister()
                while not queue.empty():
                    job = queue.get_nowait()
                    if job is not None and job.set_running_or_notify_cancel():
                        job.set_exception(ValueError(f'H5 unavailable: {reason}'))

    def close(self):
        with self.lock:
            self.closed = True
            workers = list(self.workers.values())
            for queue, _ in workers:
                queue.put(None)
        for _, thread in workers:
            thread.join(timeout=15)
