# Shared by all first-party Windows executable builds.
function Build-SignedExecutable {
    param(
        [string]$Compiler,
        [string[]]$Arguments,
        [string]$Destination,
        [ValidatePattern('^[0-9a-fA-F]{40}$')][string]$Thumbprint = '67965D98433A334F46A689C0E1EFFB4740985257'
    )
    $ErrorActionPreference = 'Stop'
    $cert = Get-Item -LiteralPath "Cert:\CurrentUser\My\$Thumbprint"
    $directory = Split-Path -Parent $Destination
    $stage = Join-Path $directory ('.tb-link-' + [guid]::NewGuid() + '.exe')
    try {
        & $Compiler @Arguments '-o' $stage
        if ($LASTEXITCODE -ne 0) { throw "Link failed for $Destination." }
        $null = Set-AuthenticodeSignature -LiteralPath $stage -Certificate $cert -HashAlgorithm SHA256
        $signature = Get-AuthenticodeSignature -LiteralPath $stage
        if ($signature.Status -ne 'Valid' -or $signature.SignerCertificate.Thumbprint -ne $Thumbprint) {
            throw "Publisher verification failed for $Destination. $($signature.StatusMessage)"
        }
        Move-Item -LiteralPath $stage -Destination $Destination -Force
        Publish-TimeBridgeExecutable -Path $Destination -Thumbprint $Thumbprint
        Get-Item -LiteralPath $Destination
    } finally {
        if (Test-Path -LiteralPath $stage) { Remove-Item -LiteralPath $stage }
    }
}

function Publish-TimeBridgeExecutable {
    param([string]$Path, [string]$Thumbprint)
    $ErrorActionPreference = 'Stop'
    $directory = Join-Path ([Environment]::GetFolderPath('LocalApplicationData')) 'TimeBridge\bin'
    $null = [IO.Directory]::CreateDirectory($directory)
    $target = Join-Path $directory ([IO.Path]::GetFileName($Path))
    $temp = Join-Path $directory ([guid]::NewGuid().ToString() + '.exe')
    try {
        Copy-Item -LiteralPath $Path -Destination $temp
        $signature = Get-AuthenticodeSignature -LiteralPath $temp
        if ($signature.Status -ne 'Valid' -or $signature.SignerCertificate.Thumbprint -ne $Thumbprint) {
            throw "Publisher verification failed for local installation of $Path."
        }
        Move-Item -LiteralPath $temp -Destination $target -Force
        Write-Host "Installed: $target"
    } finally {
        if (Test-Path -LiteralPath $temp) { Remove-Item -LiteralPath $temp }
    }
}
