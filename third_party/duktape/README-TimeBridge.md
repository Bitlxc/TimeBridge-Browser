# Duktape in TimeBridge

`duktape.c`, `duktape.h`, `duk_config.h`, the license and author list come from the upstream Duktape 2.7.0 release. The source archive has SHA-256 `90f8d2fa8b5567c6899830ddef2c03f3c27960b11aca222fa17aa7ac613c2890`.

The configuration enables the interpreter interrupt counter and connects it to the embedding callback `tb_js_expired`. Windows timezone lookup uses the bundled no-DST provider for compatibility with old system imports. Script numbers use the engine's number representation. The compiler builds the engine for i686 with x87 floating point and `-mno-sse -mno-sse2`. The native layout pipeline retains its fixed-point contract.
