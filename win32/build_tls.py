"""Build the checked-in transport and TLS library for i686/Win98."""
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
import hashlib
import subprocess
import sys
import tempfile

root = Path('tls-code')
tools = Path(sys.argv[1])
options = set(sys.argv[2:])
if not options <= {'--trace-read', '--select-first'} or ('--select-first' in options and '--trace-read' not in options):
    raise SystemExit('Invalid transport build options')
out = Path('build/tls')
out.mkdir(parents=True, exist_ok=True)
flags = ['-Os', '-std=c99', '-march=i686', '-mno-sse', '-mno-sse2', '-mno-mmx',
         '-DTB_WIN98_CRT', '-D_USE_32BIT_TIME_T', '-D__USE_MINGW_ANSI_STDIO=0', '-Itls-code/mbedtls/include',
         '-Itls-code/src', '-DMBEDTLS_CONFIG_FILE="timebridge_tls.h"']
if '--trace-read' in options:
    flags.append('-DTB_NET_READ_TRACE')
if '--select-first' in options:
    flags.append('-DTB_NET_SELECT_FIRST')
sources = sorted((root/'mbedtls/library').glob('*.c')) + [root/'src/net.c']
hash_ = hashlib.sha256(Path(__file__).read_bytes())
hash_.update(str(tools.resolve()).encode())
hash_.update(repr(flags).encode())
hash_.update(subprocess.check_output([tools/'gcc.exe', '-dumpfullversion']))
for file in sources + sorted(root.rglob('*.h')):
    hash_.update(str(file).encode())
    hash_.update(file.read_bytes())
archive = out/(hash_.hexdigest() + '.a')
if not archive.exists():
    with tempfile.TemporaryDirectory(dir=out) as temp:
        def compile_one(src):
            obj = Path(temp)/(src.stem + '.o')
            unit_flags = flags if src.name == 'net.c' else [f for f in flags if not f.startswith('-DTB_NET_')]
            subprocess.run([tools/'gcc.exe', *unit_flags, '-c', src, '-o', obj], check=True)
            return obj
        with ThreadPoolExecutor(max_workers=6) as pool:
            objects = list(pool.map(compile_one, sources))
        staged = Path(temp)/'net.a'
        subprocess.run([tools/'ar.exe', 'rcs', staged, *objects], check=True)
        staged.replace(archive)
print(archive)

