[CmdletBinding()]
param([string]$Toolchain='C:\mingw32\mingw32\bin')
$ErrorActionPreference='Stop'
Push-Location -LiteralPath (Split-Path -Parent $PSScriptRoot)
try {
    $gcc=Join-Path $Toolchain 'i686-w64-mingw32-gcc.exe'
    $ar=Join-Path $Toolchain 'ar.exe'
    $objdump=Join-Path $Toolchain 'objdump.exe'
    ./tools/build_libavc_generic.ps1 -Compiler $gcc -Archiver $ar -Objdump $objdump -Win98NoCrtFormat | Out-Host
    . ./win32/signed_build.ps1
    $flags=@('-std=c99','-O2','-Wall','-Wextra','-Werror','-pedantic',
        '-march=i686','-mno-sse','-mno-sse2','-mno-mmx',
        '-D_WIN32_WINNT=0x0400','-DWINVER=0x0400','-D__USE_MINGW_ANSI_STDIO=0',
        '-DTB_AVC_VIDEO_PRESENT','-nostartfiles','-Wl,-e,_WinMainCRTStartup',
        '-Wl,--major-subsystem-version,4,--minor-subsystem-version,0',
        '-Ithird_party/libavc/common','-Ithird_party/libavc/decoder',
        '-Ithird_party/libavc/common/x86')
    $sources=@('tests/test_avc_decode.c','tests/test_video_present.c','tests/media_colorbars.S',
        'tests/media_colorbars_yuv.S','tests/media_reordered.S','tests/media_colorbars_bgra.S','src/isobmff.c','src/fmp4_demux.c',
        'src/media_queue.c','src/media_session.c','src/media_file.c','src/media_avc.c','src/video_pixels.c',
        'src/video_timing.c','win32/legacy_entry.c','build/libavc-generic/libavcdec-generic.a','-lgdi32','-luser32')
    Build-SignedExecutable -Compiler $gcc -Arguments ($flags+$sources) `
        -Destination 'build/test_video_present.exe' | Out-Null
    & $objdump '-p' 'build/test_video_present.exe' | Set-Content -LiteralPath 'build/test_video_present-imports.txt' -Encoding ascii
    if ($LASTEXITCODE) { throw 'Could not inspect the signed probe.' }
    & ./win32/run.ps1 -Name test_video_present.exe
    if ($LASTEXITCODE) { throw 'Video pixels/timing/presentation probe failed.' }
} finally { Pop-Location }
