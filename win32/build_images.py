"""Build the pinned, offline image codecs for the Win98 integer baseline."""
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
import hashlib
import subprocess
import sys
import tempfile

tools = Path(sys.argv[1])
dirs = [Path('third_party') / n for n in ('ijg', 'spng', 'zlib')]
flags = ['-Os', '-std=c99', '-march=i686', '-mno-sse', '-mno-sse2', '-mno-mmx',
         '-DSPNG_DISABLE_OPT', '-DSPNG_STATIC', '-D__USE_MINGW_ANSI_STDIO=0',
         '-ffunction-sections', '-fdata-sections', *['-I' + str(d) for d in dirs]]
sources = sorted(f for d in dirs for f in d.glob('*.c'))
key = hashlib.sha256(Path(__file__).read_bytes())
key.update(str(tools.resolve()).encode())
key.update(subprocess.check_output([tools/'gcc.exe', '-dumpfullversion']))
for f in sources + sorted(f for d in dirs for f in d.glob('*.h')):
    key.update(str(f).encode()); key.update(f.read_bytes())
out = Path('build/codecs'); out.mkdir(exist_ok=True, parents=True)
archive = out / (key.hexdigest() + '.a')
if not archive.exists():
    with tempfile.TemporaryDirectory(dir=out) as tmp:
        def compile_one(src):
            obj = Path(tmp) / (src.stem + '.o')
            subprocess.run([tools/'gcc.exe', *flags, '-c', src, '-o', obj], check=True)
            return obj
        with ThreadPoolExecutor(max_workers=6) as pool:
            objs = list(pool.map(compile_one, sources))
        stage = Path(tmp)/'codecs.a'
        subprocess.run([tools/'ar.exe', 'rcs', stage, *objs], check=True)
        stage.replace(archive)
print(archive)
