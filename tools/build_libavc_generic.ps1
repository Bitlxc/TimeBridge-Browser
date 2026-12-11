param(
    [string]$Compiler = "gcc",
    [string]$Archiver = "ar",
    [string]$Objdump = "objdump",
    [string]$OutputDirectory = "build/libavc-generic",
    [switch]$Win98NoCrtFormat
)

$ErrorActionPreference = "Stop"
$repoRoot = (Resolve-Path (Join-Path $PSScriptRoot "..")).Path
$sourceRoot = Join-Path $repoRoot "third_party/libavc"
$listPath = Join-Path $sourceRoot "sources.txt"
$outputRoot = [System.IO.Path]::GetFullPath((Join-Path $repoRoot $OutputDirectory))
$objectRoot = Join-Path $outputRoot "objects"
$archivePath = Join-Path $outputRoot "libavcdec-generic.a"
$archiveTemp = Join-Path $outputRoot ("libavcdec-generic.{0}.tmp.a" -f [guid]::NewGuid().ToString("N"))
$disassemblyPath = Join-Path $outputRoot "libavcdec-generic.disassembly.tmp"

if (-not (Test-Path -LiteralPath $listPath)) {
    throw "Missing source list: $listPath"
}

New-Item -ItemType Directory -Force -Path $objectRoot | Out-Null
$sources = @(Get-Content -LiteralPath $listPath | Where-Object { $_.Trim() -ne "" })
if ($sources.Count -eq 0) {
    throw "The libavc source list is empty."
}

$objects = [System.Collections.Generic.List[string]]::new()
foreach ($relativeSource in $sources) {
    $normalizedSource = $relativeSource.Replace("/", [System.IO.Path]::DirectorySeparatorChar)
    $sourcePath = Join-Path $sourceRoot $normalizedSource
    if (-not (Test-Path -LiteralPath $sourcePath -PathType Leaf)) {
        throw "Source list entry does not exist: $relativeSource"
    }

    $objectName = ($relativeSource -replace "[/\\]", "_") + ".o"
    $objectPath = Join-Path $objectRoot $objectName
    $compileFlags = @('-m32', '-std=gnu99', '-O2', '-w', '-Wno-psabi', '-march=i686', '-mno-sse', '-mno-sse2', '-mno-mmx')
    if ($Win98NoCrtFormat) {
        $compileFlags += @('-Dsnprintf=tb_avc_version_snprintf', '-include', (Join-Path $repoRoot 'src/media_avc_version_compat.h'))
    }
    & $Compiler @compileFlags `
        -I (Join-Path $sourceRoot "common") `
        -I (Join-Path $sourceRoot "decoder") `
        -I (Join-Path $sourceRoot "common/x86") `
        -c $sourcePath -o $objectPath
    if ($LASTEXITCODE -ne 0) {
        throw "Compilation failed: $relativeSource (exit $LASTEXITCODE)"
    }
    $objects.Add($objectPath)
}

try {
    & $Archiver rcs $archiveTemp $objects
    if ($LASTEXITCODE -ne 0) {
        throw "Archiving failed (exit $LASTEXITCODE)"
    }

    & $Objdump -f $archiveTemp | Out-File -LiteralPath $disassemblyPath -Encoding ascii
    if ($LASTEXITCODE -ne 0) {
        throw "Could not inspect archive architecture (exit $LASTEXITCODE)"
    }
    if (-not (Select-String -LiteralPath $disassemblyPath -Pattern "file format pe-i386" -Quiet)) {
        throw "Expected PE-i386 objects; check that the compiler supports -m32."
    }

    & $Objdump -d $archiveTemp | Out-File -LiteralPath $disassemblyPath -Encoding ascii
    if ($LASTEXITCODE -ne 0) {
        throw "Could not disassemble archive (exit $LASTEXITCODE)"
    }
    if (Select-String -LiteralPath $disassemblyPath -Pattern '\b(xmm[0-9]+|ymm[0-9]+|zmm[0-9]+|mm[0-7])\b' -Quiet) {
        throw "Forbidden SIMD register found in generic C archive."
    }

    Move-Item -LiteralPath $archiveTemp -Destination $archivePath -Force
    $archive = Get-Item -LiteralPath $archivePath
    Write-Output "Built $($objects.Count) generic i686 C objects"
    Write-Output "Archive: $archivePath ($($archive.Length) bytes)"
    Write-Output "ISA audit: PE-i386; no MMX/SSE register references"
}
finally {
    Remove-Item -LiteralPath $archiveTemp, $disassemblyPath -Force -ErrorAction SilentlyContinue
}
