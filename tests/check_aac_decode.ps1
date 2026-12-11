[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$FaadSource,
    [string]$Toolchain = 'C:\mingw32\mingw32\bin',
    [switch]$WaveOut,
    [switch]$LocalAv,
    [switch]$Player,
    [switch]$NetworkAv,
    [string]$NetworkFixtureCa,
    [switch]$Device
)
$ErrorActionPreference = 'Stop'
if ($NetworkAv -and ($Player -or $WaveOut)) { throw "-NetworkAv requires the A/V probe." }
if ($NetworkFixtureCa -and !$NetworkAv) { throw "The test CA requires -NetworkAv." }
if ($NetworkAv) { $LocalAv = $true }
if (($LocalAv -and $WaveOut) -or ($Player -and ($LocalAv -or $WaveOut)) -or ($Device -and !$LocalAv)) { throw "Select a single probe; -Device requires -LocalAv." }
$oldDevice = $env:TB_MEDIA_TEST_DEVICE
. (Join-Path $PSScriptRoot '../win32/signed_build.ps1')
$FaadSource = (Resolve-Path -LiteralPath $FaadSource).Path

Push-Location -LiteralPath (Split-Path -Parent $PSScriptRoot)
try {
    $gcc = Join-Path $Toolchain 'i686-w64-mingw32-gcc.exe'
    $objdump = Join-Path $Toolchain 'objdump.exe'
    $dir = 'build/aac-decode-probe'
    $objects = & ./tools/build_faad_candidate.ps1 -FaadSource $FaadSource -Toolchain $Toolchain -OutputDirectory $dir
    $targetFlags = @('-O2','-march=i686','-mno-sse','-mno-sse2','-mno-mmx',
        '-D_WIN32_WINNT=0x0400','-DWINVER=0x0400','-D__USE_MINGW_ANSI_STDIO=0')
    $sources = @('tests/test_aac_decode.c','tests/media_colorbars.S',
        'tests/media_colorbars_pcm.S','src/isobmff.c','src/fmp4_demux.c',
        'src/media_queue.c','src/media_session.c','src/media_file.c','win32/legacy_entry.c')
    $flags = @('-std=c99','-Wall','-Wextra','-Werror','-pedantic',"-I$FaadSource/include")
    $name = 'test_aac_decode.exe'
    $extraLibs = @()
    if ($WaveOut) {
        $name = 'test_aac_wave.exe'
        $flags += '-DTB_AAC_PROBE_WAVE'
        $sources += 'win32/wave_audio.c'
        $extraLibs += '-lwinmm'
    }
    if ($LocalAv -or $Player) {
        ./tools/build_libavc_generic.ps1 -Compiler $gcc -Archiver (Join-Path $Toolchain 'ar.exe') -Objdump $objdump -Win98NoCrtFormat | Out-Host
        $name = 'test_media_local.exe'
        $sources[0] = 'tests/test_media_local.c'
        $sources += 'tests/media_video_only.S'
        $flags += @('-Ithird_party/libavc/common','-Ithird_party/libavc/decoder','-Ithird_party/libavc/common/x86')
        $sources += @('tests/media_reordered.S','tests/media_colorbars_bgra.S','src/media_local.c',
            'src/media_avc.c','src/media_aac.c','src/video_timing.c','src/video_pixels.c','win32/wave_audio.c')
        $extraLibs += @('build/libavc-generic/libavcdec-generic.a','-lwinmm','-lgdi32')
        if (!$NetworkAv -and !$Player) {
            $sources += 'tests/media_sync_cues.S'
            $flags += '-DTB_TEST_SYNC_CUES'
        }
        if ($NetworkAv) {
            $name = 'test_media_network_av.exe'
            $flags += @('-DTB_TEST_NETWORK_AV','-Wno-overlength-strings')
            if ($NetworkFixtureCa) {
                $name = 'test_media_network_av_tls_fixture.exe'
                . (Join-Path $PSScriptRoot '../win32/fixture_ca.ps1')
                $fixtureHeader = "$dir/media-av-fixture-ca.h"
                New-TlsFixtureHeader $NetworkFixtureCa $fixtureHeader
                $flags += @('-I.',('-DTB_MEDIA_TEST_CA=<' + $fixtureHeader + '>'))
            }
            $sources += @('win32/media_http.c','win32/media_prefetch.c')
            $tls = & python ./win32/build_tls.py $Toolchain
            if ($LASTEXITCODE) { throw 'TLS build failed.' }
            $extraLibs += $tls
        }
        if ($Player) {
            $name = 'test_media_player.exe'
            $sources = @($sources | Where-Object { $_ -notin @('tests/test_media_local.c',
                'tests/media_reordered.S','tests/media_colorbars_pcm.S','tests/media_colorbars_bgra.S') }) +
                @('tests/test_media_player.c','win32/media_player.c','demo/bmp_writer.c')
            $flags += @('-DTB_LEGACY_WIN98','-DTB_PLAYER_TEST_CAPTURE')
            $extraLibs += @('-mwindows','-lcomdlg32','-ladvapi32')
        }
    }
    Build-SignedExecutable -Compiler $gcc -Arguments ($targetFlags + $flags + $sources +
        $objects + @('-nostartfiles','-Wl,-e,_WinMainCRTStartup','-Wl,--gc-sections',
        '-Wl,--major-subsystem-version,4,--minor-subsystem-version,0','-lm') + $extraLibs) `
        -Destination "build/$name" | Out-Null
    & $objdump '-p' "build/$name" | Set-Content -LiteralPath "$dir/$name.imports.txt" -Encoding ascii
    if ($LASTEXITCODE) { throw 'Could not inspect the signed AAC probe.' }
    if ($NetworkAv) { return } # network probe needs its controlled origin
    $env:TB_MEDIA_TEST_DEVICE = if ($Device) { '1' } else { '0' }
    & ./win32/run.ps1 -Name $name
    if ($LASTEXITCODE) { throw "Media probe failed: $name" }
} finally {
    $env:TB_MEDIA_TEST_DEVICE = $oldDevice
    Pop-Location
}
