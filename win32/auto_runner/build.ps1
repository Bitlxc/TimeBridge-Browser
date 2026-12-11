[CmdletBinding()]
param([string]$Toolchain = 'C:\mingw32\mingw32\bin',
      [ValidatePattern('^[0-9a-fA-F]{40}$')][string]$SigningThumbprint)
$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot '../signed_build.ps1')
$root = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
Push-Location -LiteralPath $root
try {
    New-Item -ItemType Directory -Force -Path build | Out-Null
    $archive = & python win32/build_tls.py $Toolchain
    if ($LASTEXITCODE -ne 0) { throw 'TLS archive build failed.' }
    $flags = @('-std=c99','-O2','-Wall','-Wextra','-Werror','-pedantic','-march=i686',
        '-mno-sse','-mno-sse2','-mno-mmx','-DTB_LEGACY_WIN98','-D__USE_MINGW_ANSI_STDIO=0',
        '-Itls-code/mbedtls/include','-Itls-code/src','-DMBEDTLS_CONFIG_FILE=<timebridge_tls.h>',
        '-nostartfiles','-mwindows','-Wl,-e,_WinMainCRTStartup')
    $sources = @('win32/auto_runner/agent.c','win32/auto_runner/cab.c','win32/legacy_entry.c')
    $signing = @{}
    if ($SigningThumbprint) { $signing.Thumbprint = $SigningThumbprint }
    Build-SignedExecutable -Compiler (Join-Path $Toolchain 'gcc.exe') -Arguments ($flags + $sources + @($archive,'-lwininet','-luser32','-lkernel32')) -Destination 'build/tbagent.exe' @signing
} finally { Pop-Location }
