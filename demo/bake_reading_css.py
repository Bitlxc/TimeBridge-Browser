"""Compile the bounded reading CSS dialect and audited selectors, never article HTML."""
from pathlib import Path
import json
import re
import sys
root = Path(__file__).resolve().parents[1]
folder = root/'design/reader'
# Reject unknown syntax instead of silently compiling a different layout.
props = {('display','block'):1, ('display','none'):2, ('display','list-item'):5,
         ('margin-block-start','1lh'):8, ('margin-block-end','1lh'):16, ('white-space','pre'):32}
css = re.sub(r'/\*.*?\*/','',(folder/'common.css').read_text(),flags=re.S).strip()
rules = {}
while css:
    m=re.match(r'([a-z0-9,\s]+)\{([^{}]*)\}',css)
    if not m: raise ValueError(css[:80])
    flags=font=0
    for decl in filter(str.strip,m[2].split(';')):
        key,value=(x.strip() for x in decl.split(':'))
        if key=='font-size':
            size=re.fullmatch(r'([0-9]+)px',value)
            if not size or not 8<=int(size[1])<=36: raise ValueError(decl)
            font=int(size[1])
        else: flags |= props[key,value]
    for t in m[1].split(','):
        t=t.strip()
        if t in rules or not re.fullmatch('[a-z][a-z0-9]*',t): raise ValueError(t)
        rules[t]=(flags,font)
    css=css[m.end():].strip()
q=json.dumps
lines=['/* Generated from design/reader; no page bodies or coordinates. */','static const Rule rules[]={']
lines += ['    {%s,%d,%d},'%(q(t),flags,font) for t,(flags,font) in sorted(rules.items())];lines+=['};','static const Route routes[]={']
sites=json.loads((folder/'sites.json').read_text());
for i,site in enumerate(sites,1):
    for h in site['hosts']: lines.append('    {%s,%s,%d},'%(q(h),q(site['path']),i))
lines+=['};','static const Selector selectors[]={','    {ROOT_TAG,"article",ROOT},']
offsets=[0,1]
for site in sites:
    count=0
    for key,mode in [('roots','ROOT'),('titles','TITLE'),('hide','HIDE')]:
        for sel in site[key]:
            if not re.fullmatch(r'[#.]?[A-Za-z][\w-]*',sel): raise ValueError(sel)
            kind={'#':'ID','.':'CLASS'}.get(sel[0],'ROOT_TAG'); lines.append('    {%s,%s,%s},'%(kind,q(sel.lstrip('.#')),mode))
            count+=1
    offsets.append(offsets[-1]+count)
lines+=['};','static const unsigned selector_offsets[]={%s};'%(','.join(map(str,offsets))), ''];out=root/'win32/reading_styles.inc';data='\n'.join(lines).encode('ascii')
if '--check' in sys.argv:
    if not out.exists() or out.read_bytes()!=data: sys.exit('stale reading_styles.inc')
elif not out.exists() or out.read_bytes()!=data: out.write_bytes(data)
