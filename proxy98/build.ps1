param([string]$Toolchain = 'C:\mingw32\mingw32\bin')
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$out = Join-Path $root 'build\Proxy98\Win98'
New-Item -ItemType Directory -Path $out -Force | Out-Null
& (Join-Path $Toolchain 'gcc.exe') -std=c99 -Os -Wall -Wextra -Werror -march=i486 -mno-mmx -mno-sse -mno-sse2 -ffreestanding -nostdlib -mwindows '-Wl,-e,_WinMainCRTStartup,--major-subsystem-version,4,--minor-subsystem-version,0' (Join-Path $PSScriptRoot 'proxy98.c') (Join-Path $root 'win32\legacy_entry.c') -o (Join-Path $out 'Proxy98.exe') -lwsock32 -luser32 -lkernel32 -lgcc
if ($LASTEXITCODE) { throw 'Proxy98 build failed.' }
