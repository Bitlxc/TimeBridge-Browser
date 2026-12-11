[CmdletBinding()]
param([string]$Toolchain='C:\mingw32\mingw32\bin')
$ErrorActionPreference='Stop'
Push-Location -LiteralPath (Split-Path -Parent $PSScriptRoot)
try {
    . ./win32/signed_build.ps1
    $archive = & python win32/build_images.py $Toolchain
    if ($LASTEXITCODE -ne 0) { throw 'Could not build image codecs.' }
    $flags=@('-std=c99','-O2','-Wall','-Wextra','-Werror','-pedantic','-march=i686','-mno-sse','-mno-sse2','-mno-mmx')
    Build-SignedExecutable -Compiler (Join-Path $Toolchain 'gcc.exe') -Arguments ($flags + @('tests/test_image.c','src/image.c','src/svg_image.c','src/gif_image.c',$archive)) -Destination 'build/test_image.exe'
    & ./win32/run.ps1 -Name test_image.exe
    if ($LASTEXITCODE -ne 0) { throw 'Image unit tests failed.' }
} finally { Pop-Location }
