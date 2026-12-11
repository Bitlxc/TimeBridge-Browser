[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$FaadSource,
    [Parameter(Mandatory)][string]$Toolchain,
    [Parameter(Mandatory)][string]$OutputDirectory
)
$ErrorActionPreference = 'Stop'
$FaadSource = (Resolve-Path -LiteralPath $FaadSource).Path
$commit = & git -C $FaadSource rev-parse HEAD
if ($LASTEXITCODE -or $commit -ne 'abe837f95ef10b4c51eb5b4c7723ab5530d3c4e0') {
    throw 'Expected FAAD 3.0.1 source commit abe837f95ef10b4c51eb5b4c7723ab5530d3c4e0.'
}
$dirty = & git -C $FaadSource status --short --untracked-files=no
if ($LASTEXITCODE -or $dirty) { throw 'Expected unchanged tracked FAAD sources.' }

$root = Split-Path -Parent $PSScriptRoot
Push-Location -LiteralPath $root
try {
    $gcc = Join-Path $Toolchain 'i686-w64-mingw32-gcc.exe'
    $objdump = Join-Path $Toolchain 'objdump.exe'
    $size = Join-Path $Toolchain 'size.exe'
    $nm = Join-Path $Toolchain 'nm.exe'
    $dir = $OutputDirectory
    $null = New-Item -ItemType Directory -Force -Path $dir
    $alloc = (Resolve-Path -LiteralPath 'tools/faad_bounded_alloc.h').Path
    $targetFlags = @('-O2','-march=i686','-mno-sse','-mno-sse2','-mno-mmx',
        '-D_WIN32_WINNT=0x0400','-DWINVER=0x0400','-D__USE_MINGW_ANSI_STDIO=0')
    $codecFlags = @('-std=gnu11','-Wall','-Wextra','-Werror','-fno-math-errno',
        '-ffunction-sections','-fdata-sections','-fstack-usage','-DMAX_CHANNELS=2','-DCOMMON_PREFIX=faad_',
        '-DFAAD_DISABLE_SBR','-DFAAD_DISABLE_PS','-DFAAD_DISABLE_DAB','-DFAAD_DISABLE_DRC',
        '-DAllocMemory=tb_faad_probe_alloc','-DFreeMemory=tb_faad_probe_free',
        '-include',$alloc,"-I$FaadSource","-I$FaadSource/include","-I$FaadSource/common")
    $objects = @()
    foreach ($file in @('libfaad/decoder.c','libfaad/bits.c','libfaad/asc.c',
        'libfaad/huffman.c','libfaad/syntax.c','libfaad/dequant.c','libfaad/stereo.c',
        'libfaad/tns.c','libfaad/imdct.c','libfaad/sbr.c','libfaad/ps.c',
        'common/fft.c','common/sbr_tables.c','common/sfb_tables.c')) {
        $object = Join-Path $dir ([IO.Path]::GetFileNameWithoutExtension($file) + '.o')
        & $gcc @targetFlags @codecFlags '-c' (Join-Path $FaadSource $file) '-o' $object
        if ($LASTEXITCODE) { throw "FAAD build failed: $file" }
        $objects += $object
    }
    & $objdump '-d' @objects | Out-File -LiteralPath "$dir/disassembly.txt" -Encoding ascii
    if ($LASTEXITCODE -or (Select-String -LiteralPath "$dir/disassembly.txt" -Pattern '\b([xyz]mm\d+|mm[0-7]|emms|prefetch\w*)\b' -Quiet)) {
        throw 'FAAD disassembly failed or contains SIMD instructions.'
    }
    $imports = & $nm '-u' @objects
    if ($LASTEXITCODE -or ($imports -match '\s(_{1,3}(malloc|calloc|realloc|free)|__imp_+(malloc|calloc|realloc|free))$')) {
        throw 'FAAD object allocation import audit failed.'
    }
    & $size @objects | Set-Content -LiteralPath "$dir/sections.txt" -Encoding ascii
    if ($LASTEXITCODE) { throw 'FAAD section accounting failed.' }
    $objects
} finally {
    Pop-Location
}
