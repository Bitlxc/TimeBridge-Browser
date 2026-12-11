# License scope and third-party notices

The root [GNU General Public License, version 3 only](LICENSE) (SPDX: `GPL-3.0-only`) applies to original TimeBridge Browser material that Bitlxc has the right to license. It does not relicense imported code, libraries, fonts, certificate data, or other external assets. Existing file headers and upstream notices remain in effect.

| Component | Terms and provenance |
| --- | --- |
| TimeBridge-AI font engine (`ui_font.c`, `ui_font.h`, `aa_text.c`, `aa_text.h`) | GPL-3.0-only; see [font port notes](win32/ui_font/README.md) and [GPL text](win32/ui_font/LICENSE). |
| TimeBridge-AI TLS port | Imported code retains GPL-3.0; see [TLS provenance](tls-code/README-TLS.md) and [GPL text](win32/ui_font/LICENSE). |
| Mbed TLS | [Upstream terms](tls-code/mbedtls/LICENSE). |
| curl/Mozilla CA bundle and its generated C representation | MPL-2.0; see [TLS provenance](tls-code/README-TLS.md). |
| Duktape | [MIT](third_party/duktape/LICENSE.txt). |
| Independent JPEG Group, libspng, zlib | This software is based in part on the work of the Independent JPEG Group. See [image notices](third_party/IMAGE-NOTICES.txt), [libspng license](third_party/spng/LICENSE), and [zlib license](third_party/zlib/LICENSE). |
| libavc (experimental video build) | [Apache-2.0](third_party/libavc/LICENSE); see [NOTICE](third_party/libavc/NOTICE). Separately supplied AAC decoder sources retain their own terms. |
| Embedded and baked fonts | SIL Open Font License; see [Noto Sans](win32/ui_font/OFL-Noto.txt), [Noto Emoji](win32/ui_font/OFL-Emoji.txt), and [reading fonts](demo/reading_fonts/OFL.txt). |

The standard browser executable includes GPL-covered code. When distributing a binary, follow GPLv3 for the combined executable, including its conditions for making the Corresponding Source available. Keep the required upstream notices. A release should identify the exact source revision and build instructions for its binaries; a link to the moving default branch is not a substitute. This documentation change does not modify existing release assets.
