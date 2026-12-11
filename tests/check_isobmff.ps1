[CmdletBinding()]
param([string]$Toolchain='C:\mingw32\mingw32\bin')
$ErrorActionPreference='Stop'
Push-Location -LiteralPath (Split-Path -Parent $PSScriptRoot)
try {
    . ./win32/signed_build.ps1
    $flags=@('-std=c99','-O2','-Wall','-Wextra','-Werror','-pedantic',
        '-march=i686','-mno-sse','-mno-sse2','-mno-mmx')
    Build-SignedExecutable -Compiler (Join-Path $Toolchain 'gcc.exe') `
        -Arguments ($flags + @('tests/test_isobmff.c','src/isobmff.c')) `
        -Destination 'build/test_isobmff.exe'
    & ./win32/run.ps1 -Name test_isobmff.exe
    if ($LASTEXITCODE) { throw 'ISO BMFF tests failed.' }
} finally { Pop-Location }
