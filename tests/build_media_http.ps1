[CmdletBinding()]
param([string]$Toolchain='C:\mingw32\mingw32\bin')
$ErrorActionPreference='Stop'
Push-Location -LiteralPath (Split-Path -Parent $PSScriptRoot)
try {
    . ./win32/signed_build.ps1
    $tls = & python ./win32/build_tls.py $Toolchain
    if ($LASTEXITCODE) { throw 'TLS build failed.' }
    $flags=@('-std=c99','-O2','-Wall','-Wextra','-Werror','-pedantic','-Wno-overlength-strings',
        '-march=i686','-mno-sse','-mno-sse2','-mno-mmx','-ffunction-sections','-fdata-sections',
        '-D__USE_MINGW_ANSI_STDIO=0','-nostartfiles')
    Build-SignedExecutable -Compiler (Join-Path $Toolchain 'gcc.exe') `
        -Arguments ($flags + @('win32/media_http.c','win32/legacy_entry.c','tests/test_media_http.c',
         'src/media_file.c','src/media_session.c','src/media_queue.c','src/fmp4_demux.c','src/isobmff.c',
         '-Wl,-e,_WinMainCRTStartup','-Wl,--gc-sections','-Wl,--major-subsystem-version,4,--minor-subsystem-version,0',$tls)) `
        -Destination 'build/test_media_http.exe'
} finally { Pop-Location }
