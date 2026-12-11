[CmdletBinding()]
param([string]$Toolchain='C:\mingw32\mingw32\bin')
$ErrorActionPreference='Stop'
Push-Location -LiteralPath (Split-Path -Parent $PSScriptRoot)
try {
    . ./win32/signed_build.ps1
    python demo/bake_reading_css.py --check
    if ($LASTEXITCODE) { throw 'Stale reading style table.' }
    python demo/bake_entities.py --check
    if ($LASTEXITCODE) { throw 'Stale HTML entity table.' }
    python demo/bake_oklch.py --check
    if ($LASTEXITCODE) { throw 'Stale OKLCh tables.' }
    $flags=@('-std=c99','-O2','-Wall','-Wextra','-Werror','-pedantic','-march=i686','-mno-sse','-mno-sse2','-mno-mmx')
    Build-SignedExecutable -Compiler (Join-Path $Toolchain 'gcc.exe') -Arguments ($flags + @('tests/test_article.c','win32/html_entity.c','win32/article.c','win32/markdown.c','win32/author_css.c','win32/reader_break.c','win32/reader_symbols.c')) -Destination 'build/test_article.exe'
    & ./win32/run.ps1 -Name test_article.exe
    if ($LASTEXITCODE) { throw 'Article tests failed.' }
} finally { Pop-Location }
