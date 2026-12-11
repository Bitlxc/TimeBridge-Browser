# Native image codecs

The Win98 client links the following C sources statically; builds do not download codecs. See `IMAGE-NOTICES.txt` (also included as a PE resource) and the original license files. This software is based in part on the work of the Independent JPEG Group.

|Directory|Upstream input|SHA-256 of downloaded input|
|---|---|---|
|ijg|https://www.ijg.org/files/jpegsrc.v9f.tar.gz|04705c110cb2469caa79fb71fba3d7bf834914706e9641a4589485c1f832565b|
|zlib|https://zlib.net/fossils/zlib-1.3.1.tar.gz|9a93b2b7dfdac77ceba5a558a580e74667dd6fede4585b91eefb60f03b72df23|
|spng|https://github.com/randy408/libspng/tree/v0.7.4/spng (`spng.c`, `spng.h`)|59243c1ca05956f124c7debef763b707378b52e4dbfeaf17e6192917dd8c8dc2; 3f398e878a94c49ba8735ba1b410a904a3667ffdf6924f82d6cf5bee61a87cb6|

Subset selection: copied IJG decompressor/common sources, headers, README and `jconfig.vc` as `jconfig.h`; zlib library subset, headers and LICENSE; libspng amalgamated C/header and LICENSE. TimeBridge modifies IJG `jmemmgr.c`, `jmemsys.h`, and `jmemnobs.c`, and adds private header `tbcoef.h`, to support opt-in bounded coefficient windows in a single application-owned temporary file. The IJG README, entropy decoders and inverse DCT are unchanged. `win32/build_images.py` disables libspng SIMD and passes the same no-SSE2 target flags as the application. Codecs may allocate during decoding on the single worker; the TimeBridge resampler and reader repaint do not allocate a frame-sized source buffer.
