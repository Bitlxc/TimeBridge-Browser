lastVersion => {
  // Chromium owns the live DOM. Sample at guest poll time to coalesce bursts.
  if (!window.__tbReadingState) {
    const state = {version: 0, epoch: performance.timeOrigin};
    new MutationObserver(() => state.version++).observe(document.documentElement, {
      subtree: true, childList: true, characterData: true, attributes: true
    });
    window.__tbReadingState = state;
  }
  const state = window.__tbReadingState;
  const version = `${state.epoch}/${state.version}`;
  if (lastVersion === version) return null;
  const root = document.querySelector('main,article') || document.body;
  const out = document.createElement('div');
  let nodes = 0, chars = 0;
  function copy(node, to, depth) {
    if (++nodes > 8192 || depth > 128) throw Error('H5 DOM budget exceeded');
    if (node.nodeType === Node.TEXT_NODE) {
      chars += node.length;
      if (chars > 65536) throw Error('H5 text budget exceeded');
      to.append(node.data);
      return;
    }
    if (node.nodeType !== Node.ELEMENT_NODE ||
        node.matches('head,script,style,noscript,template,nav,footer,iframe,svg,canvas,[hidden]')) return;
    const css = getComputedStyle(node);
    if (css.display === 'none' || css.visibility === 'hidden') return;
    const tag = node.localName;
    if (/^(p|div|br|li|article|section|blockquote|figcaption|main|h[1-4]|a|img)$/.test(tag)) {
      const el = document.createElement(tag);
      if (tag === 'a' && node.hasAttribute('href')) el.setAttribute('href', node.href.slice(0,2048));
      if (tag === 'img') {
        el.setAttribute('src', (node.currentSrc || node.src).slice(0,2048));
        el.alt = node.alt.slice(0,512);
      }
      to.append(el);
      to = el;
    }
    for (const child of node.childNodes) copy(child, to, depth+1);
  }
  if (root) copy(root, out, 0);
  return {version, html: out.innerHTML};
}
