[CmdletBinding()]
param(
    [string]$Name = 'TimeBridge-Interactive-Elegant-Desktop-MMX.exe',
    [string]$WorkingDirectory = (Get-Location).Path,
    [ValidatePattern('^[0-9a-fA-F]{40}$')][string]$SigningThumbprint = '67965D98433A334F46A689C0E1EFFB4740985257'
)

$ErrorActionPreference = 'Stop'
if ($Name -notmatch '^[A-Za-z0-9_-]+\.exe$') { throw 'Specify an executable name from the build directory.' }
$build = Join-Path (Split-Path -Parent $PSScriptRoot) 'build'
$path = Join-Path $build $Name
$directory = Get-Item -LiteralPath $WorkingDirectory
if (!$directory.PSIsContainer) { throw 'WorkingDirectory must be a directory.' }
# Hold the verified image read-only until the OS has opened it for execution.
$file = [IO.File]::Open($path, 'Open', 'Read', 'Read')
try {
    $sig = Get-AuthenticodeSignature -LiteralPath $path
    if ($sig.Status -ne 'Valid' -or $sig.SignerCertificate.Thumbprint -ne $SigningThumbprint) {
        throw "TimeBridge signature verification failed for $Name ($($sig.Status))."
    }
    $info = [Diagnostics.ProcessStartInfo]::new($path)
    $info.UseShellExecute = $false
    $info.WorkingDirectory = $directory.FullName
    $child = [Diagnostics.Process]::Start($info)
} finally {
    $file.Dispose()
}
try {
    $child.WaitForExit()
    exit $child.ExitCode
} finally {
    $child.Dispose()
}
