param(
    [string]$BindIP,
    [Alias('GuestIP')][string]$Win98IP,
    [ValidateRange(1, 65535)][int]$Port = 17890
)
$ErrorActionPreference = 'Stop'

function Confirm-IPv4([string]$Text) {
    $ip = $null
    if (-not [Net.IPAddress]::TryParse($Text, [ref]$ip) -or
        $ip.AddressFamily -ne [Net.Sockets.AddressFamily]::InterNetwork -or
        $ip.ToString() -ne $Text -or $Text -eq '0.0.0.0' -or $ip.GetAddressBytes()[0] -ge 224) {
        throw "Specify a single IPv4 address: $Text"
    }
}

if (-not $Win98IP) {
    $Win98IP = (Read-Host 'Win98 IPv4 address (run winipcfg on the Win98 PC)').Trim()
}
Confirm-IPv4 $Win98IP
if (-not $BindIP) {
    $routes = @(Find-NetRoute -RemoteIPAddress $Win98IP)
    $source = $routes | Where-Object IPAddress | Select-Object -First 1
    $route = $routes | Where-Object DestinationPrefix | Select-Object -First 1
    if (-not $source -or -not $route -or $route.NextHop -ne '0.0.0.0') {
        throw 'Win98 is not on a directly connected subnet. Check its IP address or specify -BindIP.'
    }
    $BindIP = $source.IPAddress
}
Confirm-IPv4 $BindIP
if (-not (Get-NetIPAddress -AddressFamily IPv4 -IPAddress $BindIP -ErrorAction SilentlyContinue)) {
    throw "IPv4 $BindIP is not configured on this PC. Set -BindIP to the adapter Win98 can reach."
}

$subscription = '__SUBSCRIPTION__'
$engine = Join-Path $PSScriptRoot 'mihomo.exe'
$state = Join-Path $PSScriptRoot 'data'
$guestFolder = Join-Path (Split-Path -Parent $PSScriptRoot) 'Win98'
if (-not (Test-Path -LiteralPath $engine -PathType Leaf)) { throw 'Missing mihomo.exe.' }
if ($subscription -notmatch '^https://') { throw 'Missing HTTPS subscription.' }
if (Get-NetTCPConnection -LocalPort $Port -State Listen -ErrorAction SilentlyContinue |
        Where-Object { $_.LocalAddress -in @($BindIP, '0.0.0.0', '::') }) {
    throw "Port $Port is already in use on $BindIP."
}

New-Item -ItemType Directory -Force -Path $state | Out-Null
$config = Join-Path $state 'config.yaml'
$yamlUrl = $subscription | ConvertTo-Json -Compress
@"
mixed-port: $Port
allow-lan: true
bind-address: '$BindIP'
lan-allowed-ips:
  - '$Win98IP/32'
ipv6: false
mode: rule
log-level: info
proxy-providers:
  subscription:
    type: http
    url: $yamlUrl
    path: ./providers/subscription.yaml
    interval: 3600
    proxy: DIRECT
    header:
      User-Agent:
        - 'Clash.Meta'
    health-check:
      enable: true
      lazy: false
      url: https://www.gstatic.com/generate_204
      interval: 300
proxy-groups:
  - name: PROXY
    type: select
    use:
      - subscription
    filter: "^\U0001F1FA\U0001F1F8 \u7F8E\u56FD02 \u5883\u5916\u4E2D\u8F6C$"
    empty-fallback: REJECT
rules:
  - MATCH,PROXY
"@ | Set-Content -LiteralPath $config -Encoding ascii

@"
[Proxy]
Host=$BindIP
HostPort=$Port
LocalPort=7890
"@ | Set-Content -LiteralPath (Join-Path $guestFolder 'Proxy98.ini') -Encoding ascii

Write-Host "Proxy98 host $($BindIP):$Port. Allowed Win98 IP $Win98IP. Press Ctrl+C to stop."
& $engine -d $state -f $config
exit $LASTEXITCODE
