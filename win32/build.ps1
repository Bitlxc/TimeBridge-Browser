[CmdletBinding()]
param(
    [ValidateSet('Elegant', 'PinkGreen')][string]$Theme = 'Elegant',
    [ValidateSet('Desktop', 'Win98', 'Diagnostic', 'Smoke', 'Win98Smoke')][string]$Mode = 'Desktop',
    [switch]$AutoDebug,
    [switch]$ReadSelectFirst,
    [switch]$ImageTraceSummary,
    [string]$FaadSource,
    [string]$WssFixtureCa,
    [string]$Toolchain = 'C:\mingw32\mingw32\bin',
    [ValidatePattern('^[a-zA-Z0-9-]{1,24}$')][string]$Variant,
    [ValidateSet('C', 'X86', 'MMX')][string]$Pixels = 'MMX',
    [ValidatePattern('^[0-9a-fA-F]{40}$')][string]$SigningThumbprint
)

$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot 'signed_build.ps1')
$root = Split-Path -Parent $PSScriptRoot
Push-Location -LiteralPath $root
try {
    if (($Variant -in @('WssFixture', 'PictureTlsFixture', 'NetworkVideoFixture')) -ne [bool]$WssFixtureCa -or
        ($WssFixtureCa -and (!$AutoDebug -or $Mode -ne 'Win98'))) {
        throw 'An isolated TLS fixture requires -Mode Win98 -AutoDebug -WssFixtureCa <root PEM>.'
    }
    if ($ReadSelectFirst -and (!$AutoDebug -or !$Variant)) {
        throw '-ReadSelectFirst requires -AutoDebug and a distinct replay -Variant.'
    }
    if ($ImageTraceSummary -and (!$AutoDebug -or !$Variant)) {
        throw '-ImageTraceSummary requires -AutoDebug and a distinct diagnostic -Variant.'
    }
    $stem = "TimeBridge-Interactive-$Theme-$Mode"
    if ($Pixels -ne 'C') { $stem += "-$Pixels" }
    if ($Variant) { $stem += "-$Variant" }
    if ($AutoDebug) { $stem += '-AutoDebug' }
    $result = "build/$stem.exe"
    $resource = "build/$stem.res.o"
    New-Item -ItemType Directory -Force -Path 'build' | Out-Null
    & (Join-Path $Toolchain 'windres.exe') 'win32/ui_font/ui_font.rc' '-O' 'coff' $resource
    if ($LASTEXITCODE -ne 0) { throw 'windres failed.' }

    $flags = @('-std=c99', '-O2', '-Wall', '-Wextra', '-Werror', '-pedantic',
        '-march=i686', '-mno-sse', '-mno-sse2', '-mno-mmx')
    if ($ImageTraceSummary) { $flags += '-DTB_IMAGE_TRACE_SUMMARY' }
    if ($Theme -eq 'PinkGreen') {
        $flags += @('-DTB_UI_THEME=TB_THEME_PINK_GREEN', '-DTB_RENDER_TEXT_COLOR=0xFF3D3935u')
    } else {
        $flags += '-DTB_RENDER_TEXT_COLOR=0xFF3A4149u'
    }
    & python (Join-Path $root 'demo/bake_reading_css.py')
    if ($LASTEXITCODE -ne 0) { throw 'Reading style compilation failed.' }
    $sources = @('win32/html_entity.c','win32/article.c','win32/markdown.c', 'win32/author_css.c', 'win32/timebridge_win32.c', 'win32/geometric_ui.c', 'win32/browser_state.c', 'win32/folio.c',
        'win32/ui_font/aa_text.c', 'win32/ui_font/ui_font.c', 'src/document.c',
        'src/line_index.c', 'src/layout.c', 'src/render_layout.c', 'src/glyph_swar.c',
        'src/band_cache.c', 'src/progress_bar.c', 'demo/reading_font.c')
    if ($Pixels -ne 'C') {
        $flags += '-DTB_USE_X86_COPY'
        $sources += 'src/pixel_x86.S'
    }
    if ($Pixels -eq 'MMX') {
        $flags += '-DTB_USE_MMX'
    }
    $jsObject = "build/$stem-duktape.o"
    & (Join-Path $Toolchain 'gcc.exe') '-std=c99' '-Os' '-march=i686' '-mno-sse' '-mno-sse2' '-mno-mmx' '-D_WIN32_WINNT=0x0400' '-D__USE_MINGW_ANSI_STDIO=0' '-c' 'third_party/duktape/duktape.c' '-o' $jsObject
    if ($LASTEXITCODE -ne 0) { throw 'JavaScript engine compilation failed.' }
    $sources += @('src/image.c', 'src/svg_image.c', 'src/gif_image.c', 'win32/local_js.c', 'win32/websocket.c', $jsObject)
    $tlsOptions = @()
    if ($AutoDebug) { $tlsOptions += '--trace-read'; $flags += '-DTB_NET_READ_TRACE' }
    if ($ReadSelectFirst) { $tlsOptions += '--select-first' }
    $tlsArchive = & python (Join-Path $PSScriptRoot 'build_tls.py') $Toolchain @tlsOptions
    if ($LASTEXITCODE -ne 0) { throw 'TLS library build failed.' }
    $sources += @('win32/web.c', 'win32/resource_cache.c', 'win32/web_view.c', 'win32/search_panel.c', 'win32/web_scroll.c', 'win32/flow_layout.c', 'win32/reader_break.c', 'win32/reader_symbols.c', 'win32/package.c')
    $flags += @('-D__USE_MINGW_ANSI_STDIO=0', '-Wno-overlength-strings')
    $flags += @('-Itls-code/mbedtls/include','-Itls-code/src','-DMBEDTLS_CONFIG_FILE=<timebridge_tls.h>')
    $imgArchive = & python (Join-Path $PSScriptRoot 'build_images.py') $Toolchain
    if ($LASTEXITCODE -ne 0) { throw 'Image codec build failed.' }
    $link = @($imgArchive, $tlsArchive, '-mwindows', '-lgdi32', '-luser32', '-lkernel32')
    if ($Mode -in @('Win98', 'Diagnostic', 'Win98Smoke')) {
        $flags += @('-DTB_LEGACY_WIN98', '-nostartfiles')
        $sources += 'win32/legacy_entry.c'
        $link += '-Wl,-e,_WinMainCRTStartup'
    }
    if ($WssFixtureCa) {
        . (Join-Path $PSScriptRoot 'fixture_ca.ps1')
        $fixtureHeader = "build/$stem-fixture-ca.h"
        New-TlsFixtureHeader $WssFixtureCa $fixtureHeader
        $flags += @('-I.',('-DTB_WSS_TEST_CA=<' + $fixtureHeader + '>'))
        if ($Variant -eq 'NetworkVideoFixture') {
            $flags += ('-DTB_MEDIA_TEST_CA=<' + $fixtureHeader + '>')
        }
    }
    if ($AutoDebug) {
        $flags += '-DTB_AUTO_DEBUG'
        $sources += 'win32/auto_debug.c'
        if ($Variant -eq 'Fmp4Demux') {
            $flags += @('-DTB_FMP4_STARTUP_TEST', '-DTB_FMP4_EMBEDDED_TEST')
            $sources += @('src/isobmff.c', 'src/fmp4_demux.c', 'src/media_queue.c', 'src/media_session.c', 'src/media_file.c', 'tests/test_media_file.c', 'tests/media_colorbars.S', 'tests/test_fmp4_demux.c')
        }
        elseif ($Variant -eq 'AvcDecode') {
            $flags += @('-DTB_AVC_DECODE_STARTUP_TEST', '-DTB_AVC_DECODE_EMBEDDED')
            $sources += @('src/isobmff.c', 'src/fmp4_demux.c', 'src/media_queue.c', 'src/media_session.c', 'src/media_file.c', 'tests/media_colorbars.S', 'tests/media_colorbars_yuv.S','tests/media_reordered.S', 'tests/test_avc_decode.c', 'src/media_avc.c')
            $avcCompiler = Join-Path $Toolchain 'i686-w64-mingw32-gcc.exe'
            if (-not (Test-Path -LiteralPath $avcCompiler)) { $avcCompiler = Join-Path $Toolchain 'gcc.exe' }
            & (Join-Path $root 'tools/build_libavc_generic.ps1') -Compiler $avcCompiler `
                -Archiver (Join-Path $Toolchain 'ar.exe') -Objdump (Join-Path $Toolchain 'objdump.exe') `
                -Win98NoCrtFormat | Out-Host
            if (-not (Test-Path -LiteralPath (Join-Path $root 'build/libavc-generic/libavcdec-generic.a'))) {
                throw 'Generic-C libavc archive was not produced.'
            }
            $link += (Join-Path $root 'build/libavc-generic/libavcdec-generic.a')
        }
    }
    if ($Mode -eq 'Diagnostic') {
        $flags += '-DTB_WIN98_DIAGNOSTIC'
    }
    if ($Mode -eq 'Win98Smoke') { $flags += @('-DTB_WIN32_SMOKE_TEST', '-D__USE_MINGW_ANSI_STDIO=0') }
    if ($Mode -eq 'Smoke') {
        $flags += @('-DTB_WIN32_SMOKE_TEST', '-DTB_WIN32_PREVIEW')
        $sources += 'demo/bmp_writer.c'
    }
    if ($Mode -in @('Smoke', 'Win98Smoke')) {
        $flags += '-DTB_ISOBMFF_EMBEDDED_TEST'
        $flags += '-DTB_FMP4_EMBEDDED_TEST'
        $sources += @('src/isobmff.c', 'src/fmp4_demux.c', 'src/media_queue.c', 'src/media_session.c', 'src/media_file.c', 'tests/test_media_file.c', 'tests/media_colorbars.S', 'tests/test_isobmff.c', 'tests/test_fmp4_demux.c')
    }
    if ($Variant -in @('LocalVideoDev','NetworkVideoDev','NetworkVideoFixture')) {
        if (!$FaadSource -or $Mode -notin @('Win98', 'Desktop')) {
            throw 'Video development variants require -FaadSource and -Mode Win98 or Desktop.'
        }
        $FaadSource = (Resolve-Path -LiteralPath $FaadSource).Path
        $codecCompiler = Join-Path $Toolchain 'i686-w64-mingw32-gcc.exe'
        $objdump = Join-Path $Toolchain 'objdump.exe'
        $faad = & (Join-Path $root 'tools/build_faad_candidate.ps1') -FaadSource $FaadSource `
            -Toolchain $Toolchain -OutputDirectory "build/$stem-faad"
        & (Join-Path $root 'tools/build_libavc_generic.ps1') -Compiler $codecCompiler `
            -Archiver (Join-Path $Toolchain 'ar.exe') -Objdump $objdump -Win98NoCrtFormat | Out-Host
        $flags += @('-DTB_LOCAL_VIDEO', '-Ithird_party/libavc/common','-Ithird_party/libavc/decoder',
            '-Ithird_party/libavc/common/x86', "-I$FaadSource/include")
        $sources += @('win32/media_player.c','win32/wave_audio.c','src/media_local.c','src/media_avc.c',
            'src/media_aac.c','src/video_pixels.c','src/video_timing.c','src/isobmff.c','src/fmp4_demux.c',
            'src/media_queue.c','src/media_session.c','src/media_file.c') + $faad
        if ($Variant -in @('NetworkVideoDev','NetworkVideoFixture')) {
            $flags += '-DTB_NETWORK_VIDEO'
            $sources += @('win32/media_prefetch.c','win32/media_http.c')
        }
        $link += @('build/libavc-generic/libavcdec-generic.a', '-lcomdlg32','-lwinmm','-lm','-Wl,--gc-sections')
    } elseif ($FaadSource) {
        throw '-FaadSource is only accepted by the development-only video variants.'
    }
    $signing = @{}
    if ($SigningThumbprint) {
        $signing.Thumbprint = $SigningThumbprint
        $signedDir = New-Item -ItemType Directory -Force -Path 'build/signed'
        $result = Join-Path $signedDir.FullName "$stem.exe"
    }
    Build-SignedExecutable -Compiler (Join-Path $Toolchain 'gcc.exe') -Arguments ($flags + $sources + @($resource) + $link) -Destination $result @signing
} finally {
    Pop-Location
}

