[CmdletBinding()]
param([string]$Toolchain='C:\mingw32\mingw32\bin', [switch]$ClockOnly)
$ErrorActionPreference='Stop'
Push-Location -LiteralPath (Split-Path -Parent $PSScriptRoot)
$oldClockOnly = $env:TB_WAVE_CLOCK_ONLY
try {
    $gcc=Join-Path $Toolchain 'i686-w64-mingw32-gcc.exe'
    $objdump=Join-Path $Toolchain 'objdump.exe'
    . ./win32/signed_build.ps1
    $flags=@('-std=c99','-O2','-Wall','-Wextra','-Werror','-pedantic',
        '-march=i686','-mno-sse','-mno-sse2','-D_WIN32_WINNT=0x0400','-DWINVER=0x0400',
        '-D__USE_MINGW_ANSI_STDIO=0','-nostartfiles','-Wl,-e,_WinMainCRTStartup',
        '-Wl,--major-subsystem-version,4,--minor-subsystem-version,0')
    $sources=@('tests/test_wave_audio.c','tests/media_colorbars_pcm.S',
        'win32/wave_audio.c','win32/legacy_entry.c','-lwinmm','-ladvapi32')
    Build-SignedExecutable -Compiler $gcc -Arguments ($flags+$sources) `
        -Destination 'build/test_wave_audio.exe' | Out-Null
    & $objdump '-p' 'build/test_wave_audio.exe' | Set-Content -LiteralPath 'build/test_wave_audio-imports.txt' -Encoding ascii
    if ($LASTEXITCODE) { throw 'Could not inspect the signed waveOut probe.' }
    $env:TB_WAVE_CLOCK_ONLY = if ($ClockOnly) { '1' } else { '0' }
    & ./win32/run.ps1 -Name test_wave_audio.exe
    if ($LASTEXITCODE) { throw 'waveOut clock/device probe failed.' }
} finally {
    $env:TB_WAVE_CLOCK_ONLY = $oldClockOnly
    Pop-Location
}
