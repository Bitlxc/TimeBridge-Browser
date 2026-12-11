[CmdletBinding()]
param([string]$Toolchain='C:\mingw32\mingw32\bin')
$ErrorActionPreference='Stop'
Push-Location -LiteralPath (Split-Path -Parent $PSScriptRoot)
try {
    . ./win32/signed_build.ps1
    $flags=@('-std=c99','-O2','-Wall','-Wextra','-Werror','-pedantic',
        '-march=i686','-mno-sse','-mno-sse2','-mno-mmx')
    Build-SignedExecutable -Compiler (Join-Path $Toolchain 'gcc.exe') `
        -Arguments ($flags + @('tests/test_fmp4_demux.c','src/fmp4_demux.c','src/isobmff.c','src/media_queue.c','src/media_session.c','src/media_file.c','tests/test_media_file.c','tests/media_colorbars.S')) `
        -Destination 'build/test_fmp4_demux.exe'
    & ./win32/run.ps1 -Name test_fmp4_demux.exe
    if ($LASTEXITCODE) { throw 'fMP4 demux tests failed.' }
} finally { Pop-Location }
