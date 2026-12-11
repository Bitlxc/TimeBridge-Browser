[CmdletBinding()]
param([string]$Toolchain = 'C:\mingw32\mingw32\bin',
      [ValidatePattern('^[0-9a-fA-F]{40}$')][string]$SigningThumbprint)

$ErrorActionPreference = 'Stop'
Push-Location -LiteralPath (Split-Path -Parent $PSScriptRoot)
try {
    New-Item -ItemType Directory -Force -Path 'build' | Out-Null
    $compiler = Join-Path $Toolchain 'gcc.exe'
    $flags = @('-std=c99', '-O2', '-Wall', '-Wextra', '-Werror', '-pedantic',
        '-march=i686', '-mno-sse', '-mno-sse2', '-mno-mmx', '-DTB_USE_MMX')
    . (Join-Path (Get-Location).Path 'win32/signed_build.ps1')
    $signing = @{}
    if ($SigningThumbprint) { $signing.Thumbprint = $SigningThumbprint }
    & python tests/bake_score_bench.py build/score_bench.inc
    if ($LASTEXITCODE -ne 0) { throw 'Score benchmark bake failed.' }
    $bench = @('-DTB_USE_X86_COPY', '-D__USE_MINGW_ANSI_STDIO=0', 'tests/bench_pixels_win32.c',
        'win32/legacy_entry.c', 'win32/folio.c', 'demo/reading_font.c', 'src/glyph_swar.c',
        'src/pixel_x86.S', '-nostartfiles', '-mwindows', '-lkernel32', '-Wl,-e,_WinMainCRTStartup')
    Build-SignedExecutable -Compiler $compiler -Arguments ($flags + $bench) -Destination 'build/TimeBridge-PixelBench-Win98.exe' @signing
    $glyph = @('tests/test_glyph_swar.c', 'src/glyph_swar.c', 'src/pixel_x86.S')
    Build-SignedExecutable -Compiler $compiler -Arguments ($flags + $glyph) -Destination 'build/test_pixel_mmx.exe' @signing
    $band = @('-DTB_USE_X86_COPY', 'tests/test_band_cache.c', 'src/band_cache.c', 'src/pixel_x86.S')
    Build-SignedExecutable -Compiler $compiler -Arguments ($flags + $band) -Destination 'build/test_pixel_band_x86.exe' @signing
} finally {
    Pop-Location
}
