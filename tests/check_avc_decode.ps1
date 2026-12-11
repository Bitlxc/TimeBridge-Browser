[CmdletBinding()]
param([string]$Toolchain='C:\mingw32\mingw32\bin')
$ErrorActionPreference='Stop'
Push-Location -LiteralPath (Split-Path -Parent $PSScriptRoot)
try {
    $gcc=Join-Path $Toolchain 'i686-w64-mingw32-gcc.exe'
    $ar=Join-Path $Toolchain 'ar.exe'
    $objdump=Join-Path $Toolchain 'objdump.exe'
    if (!(Test-Path -LiteralPath $gcc)) { $gcc=Join-Path $Toolchain 'gcc.exe' }
    ./tools/build_libavc_generic.ps1 -Compiler $gcc -Archiver $ar -Objdump $objdump | Out-Host
    . ./win32/signed_build.ps1
    $flags=@('-std=c99','-O2','-Wall','-Wextra','-Werror','-pedantic',
        '-march=i686','-mno-sse','-mno-sse2','-mno-mmx',
        '-Ithird_party/libavc/common','-Ithird_party/libavc/decoder',
        '-Ithird_party/libavc/common/x86')
    $sources=@('tests/test_avc_decode.c','tests/media_colorbars.S',
        'tests/media_colorbars_yuv.S','tests/media_reordered.S','src/isobmff.c','src/fmp4_demux.c',
        'src/media_queue.c','src/media_session.c','src/media_file.c','src/media_avc.c',
        'build/libavc-generic/libavcdec-generic.a')
    Build-SignedExecutable -Compiler $gcc -Arguments ($flags+$sources) `
        -Destination 'build/test_avc_decode.exe' | Out-Null
    & ./win32/run.ps1 -Name test_avc_decode.exe
    if ($LASTEXITCODE) { throw 'H.264 decode/frame comparison failed.' }
} finally { Pop-Location }
