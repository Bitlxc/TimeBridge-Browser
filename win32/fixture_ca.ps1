function New-TlsFixtureHeader([string]$PemPath, [string]$Destination) {
    $pem = Get-Content -LiteralPath $PemPath -Raw
    if ($pem -notmatch '\A-----BEGIN CERTIFICATE-----\r?\n(?:[A-Za-z0-9+/=]{1,76}\r?\n)+-----END CERTIFICATE-----\s*\z' -or
        $pem.Length -gt 4096) { throw 'Expected one public certificate PEM, never a private key.' }
    $pemLines = @(($pem.Trim() -split '\r?\n') | ForEach-Object { '    "' + $_ + '\n"' })
    (@('static const char CA_PEM[] =') + $pemLines + @(';','#define CA_PEM_LEN (sizeof(CA_PEM))')) |
        Set-Content -LiteralPath $Destination -Encoding ascii
}
