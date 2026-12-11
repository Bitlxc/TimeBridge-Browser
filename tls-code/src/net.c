/* net.c - TCP + TLS transport for Win9x (Windows 95/98/Me).
 *
 * Written to the 1995-1999 Win32 baseline, not to a modern Windows:
 *
 *  - Winsock is loaded with LoadLibrary()/GetProcAddress() instead of
 *    being imported statically. Windows 95 RTM has no ws2_32.dll until
 *    the Winsock 2 update is installed, and a static import would make
 *    the process die in the PE loader (before main) with a cryptic
 *    "cannot find ws2_32.dll" box. We try ws2_32.dll first, then the
 *    built-in wsock32.dll (Winsock 1.1). Every socket call goes through
 *    the resolved function table below.
 *  - No getaddrinfo / inet_pton / inet_addr / WSAPoll: IPv4 DNS only,
 *    through gethostbyname(), which every Win9x stack has.
 *  - Every wait (TCP connect, TLS handshake, read, write) is bounded by
 *    an absolute GetTickCount() deadline and parks in select(). A
 *    WSAEWOULDBLOCK is never turned into a busy loop, so a stalled
 *    server cannot peg the CPU at 100% or hang the worker forever.
 *  - The transport can be aborted from the UI thread: a cancel-check
 *    callback (net_set_cancel_check) is polled between select() slices.
 *  - Entropy comes from the Windows CryptoAPI RNG only. The weak
 *    timing-based pool is registered as a WEAK source (never counted
 *    towards strength); if CryptoAPI is missing we refuse the
 *    connection with NET_E_WEAK_ENTROPY instead of pretending that
 *    guessable timestamps are a secure RNG.
 *  - Certificate verification is VERIFY_REQUIRED and checks
 *    notBefore/notAfter (MBEDTLS_HAVE_TIME_DATE), with human-readable
 *    failure flags for the UI. net_set_insecure(1) is the explicit,
 *    user-visible opt-out.
 *  - No mbedTLS filesystem helpers (MBEDTLS_FS_IO is off): the
 *    optional cacert.pem is read with plain fopen/fread and passed to
 *    mbedtls_x509_crt_parse(), so the EXE imports neither
 *    FindFirstFileW nor FindNextFileW.
 */
#include "compat.h"
#include "net.h"

#include <winsock2.h>
#include <windows.h>
#include <wincrypt.h>   /* CryptoAPI types used with dynamic loading */
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

#include "mbedtls/ssl.h"
#include "mbedtls/entropy.h"
#include "mbedtls/ctr_drbg.h"
#include "mbedtls/x509_crt.h"
#include "mbedtls/x509.h"
#include "mbedtls/error.h"
#include "mbedtls/sha256.h"   /* mixes the weak (supplemental) pool */

/* Default operation budget when the caller passes 0. */
#define NET_TIMEOUT_DEFAULT_MS   30000UL
/* Uploads are one blocking call with no caller-supplied budget, and a
 * 1999 dial-up link needs more headroom than a read. */
#define NET_WRITE_TIMEOUT_MS    120000UL
/* How long a single select() parks before re-checking cancel/deadline.
 * Small enough that Cancel feels instant, large enough to not spin. */
#define NET_WAIT_SLICE_MS          200UL
/* Upper bound for the optional external CA file (never trust size). */
#define NET_CA_FILE_MAX_BYTES  (1024UL * 1024UL)
/* Bounded best-effort close_notify so closing cannot hang the UI. */
#define NET_CLOSE_NOTIFY_MS       1000UL

/* Wait results for wait_socket()/wait_connect_ready(). */
#define NET_WAIT_READY     1
#define NET_WAIT_TIMEOUT   0
#define NET_WAIT_CANCEL  (-1)
#define NET_WAIT_ERROR   (-2)

/* Our own BIO error codes: mbedTLS' net_sockets.c is NOT compiled
 * (MBEDTLS_NET_C off), so MBEDTLS_ERR_NET_* is unavailable. Values match
 * upstream net_sockets.h, which keeps diagnostics decodable. */
#ifndef MBEDTLS_ERR_NET_SEND_FAILED
#define MBEDTLS_ERR_NET_SEND_FAILED  -0x004E
#endif
#ifndef MBEDTLS_ERR_NET_RECV_FAILED
#define MBEDTLS_ERR_NET_RECV_FAILED  -0x004C
#endif

/* Lives on the connect caller's stack. No response bytes are retained. */
struct connect_timing {
    unsigned char ipv4[4];
    unsigned long dns_ms;
    unsigned long tcp_ms;
    unsigned long tls_start;
    unsigned long sent;
    unsigned long received;
    int port;
};

struct net_conn {
    SOCKET                    sock;
    mbedtls_ssl_context       ssl;
    mbedtls_ssl_config        conf;
    int                       plain;
    int                       handshaked;
    int                       broken;
    int                       peer_closed;
    int                       cancelled;
#ifndef TB_NET_SELECT_FIRST
    int                       read_hint;   /* last recv made progress, not a liveness guarantee */
#endif
#ifdef TB_NET_READ_TRACE
    net_read_calls            read_calls;
#endif
    unsigned long             op_deadline;  /* absolute tick for the BIO */
    struct connect_timing     *timing;       /* active only during handshake */
};

/* ---- module globals (one network thread at a time) ---- */
static int                       g_wsa_up = 0;
static char                      g_ca_path[260] = APP_CA_FILE;
static int                       g_insecure = 0;
static char                      g_detail[256] = "";
static const char               *g_ca_pem = NULL;   /* embedded bundle */
static unsigned long             g_ca_pem_len = 0;

/* Shared across connections (read-only after init): CA chain + RNG. */
static mbedtls_x509_crt         *g_ca_chain = NULL;
static mbedtls_entropy_context   g_entropy;
static mbedtls_ctr_drbg_context  g_ctr_drbg;
static int                       g_crypto_ready = 0;

/* Cancel predicate (set by the UI thread, polled by the network thread). */
static int (*g_cancel_fn)(void *) = NULL;
static void *g_cancel_user = NULL;

/* ---- small helpers ---- */

static void set_detail(const char *s)
{
    strncpy(g_detail, s, sizeof(g_detail) - 1);
    g_detail[sizeof(g_detail) - 1] = '\0';
}

static void set_detail_mbed(const char *ctx, int code)
{
    char buf[160];
    mbedtls_strerror(code, buf, sizeof(buf));
    compat_snprintf(g_detail, sizeof(g_detail), "%s: -0x%04X %s",
              ctx, (unsigned)(-code), buf);
    g_detail[sizeof(g_detail) - 1] = '\0';
}

const char *net_last_detail(void)
{
    return g_detail;
}

void net_set_ca_file(const char *pem_path)
{
    if (pem_path) {
        strncpy(g_ca_path, pem_path, sizeof(g_ca_path) - 1);
        g_ca_path[sizeof(g_ca_path) - 1] = '\0';
    }
}

void net_set_insecure(int allow)
{
    g_insecure = allow ? 1 : 0;
}

int net_is_insecure(void)
{
    return g_insecure;
}

void net_set_ca_pem(const char *pem, unsigned long len)
{
    g_ca_pem = pem;
    g_ca_pem_len = len;
}

void net_set_cancel_check(int (*fn)(void *), void *user)
{
    g_cancel_fn = fn;
    g_cancel_user = user;
}

static int cancel_requested(void)
{
    if (!g_cancel_fn) return 0;
    return g_cancel_fn(g_cancel_user) ? 1 : 0;
}

/* Wrap-safe "has the deadline passed" for a 32-bit millisecond tick. */
static int tick_reached(unsigned long now, unsigned long deadline)
{
    return ((long)(now - deadline) >= 0) ? 1 : 0;
}

static unsigned long deadline_after(unsigned long ms)
{
    return compat_tick_ms() + ms;
}

/* ---- Winsock 1.1/2.2 loaded at runtime (no static ws2_32 import) ---- */

typedef int        (WSAAPI *wsa_startup_fn)(WORD, LPWSADATA);
typedef int        (WSAAPI *wsa_cleanup_fn)(void);
typedef SOCKET     (WSAAPI *wsa_socket_fn)(int, int, int);
typedef int        (WSAAPI *wsa_closesocket_fn)(SOCKET);
typedef int        (WSAAPI *wsa_connect_fn)(SOCKET, const struct sockaddr *, int);
typedef int        (WSAAPI *wsa_select_fn)(int, fd_set *, fd_set *, fd_set *,
                                           const struct timeval *);
typedef int        (WSAAPI *wsa_recv_fn)(SOCKET, char *, int, int);
typedef int        (WSAAPI *wsa_send_fn)(SOCKET, const char *, int, int);
typedef int        (WSAAPI *wsa_ioctlsocket_fn)(SOCKET, long, u_long *);
typedef int        (WSAAPI *wsa_getsockopt_fn)(SOCKET, int, int, char *, int *);
typedef struct hostent *(WSAAPI *wsa_gethostbyname_fn)(const char *);
typedef int        (WSAAPI *wsa_getlasterror_fn)(void);

typedef struct {
    HMODULE               mod;
    int                   ver_major;
    int                   ver_minor;
    wsa_startup_fn        startup;
    wsa_cleanup_fn        cleanup;
    wsa_socket_fn         socket_fn;
    wsa_closesocket_fn    closesocket_fn;
    wsa_connect_fn        connect_fn;
    wsa_select_fn         select_fn;
    wsa_recv_fn           recv_fn;
    wsa_send_fn           send_fn;
    wsa_ioctlsocket_fn    ioctlsocket_fn;
    wsa_getsockopt_fn     getsockopt_fn;
    wsa_gethostbyname_fn  gethostbyname_fn;
    wsa_getlasterror_fn   getlasterror_fn;
} wsa_api;

static wsa_api g_wsa;   /* zero-initialised static storage */

static int wsa_load_dll(const char *dll, int major, int minor)
{
    HMODULE m;
    wsa_api api;

    memset(&api, 0, sizeof(api));
    m = LoadLibraryA(dll);
    if (!m) return 0;

    api.mod = m;
    api.ver_major = major;
    api.ver_minor = minor;
    api.startup = (wsa_startup_fn)GetProcAddress(m, "WSAStartup");
    api.cleanup = (wsa_cleanup_fn)GetProcAddress(m, "WSACleanup");
    api.socket_fn = (wsa_socket_fn)GetProcAddress(m, "socket");
    api.closesocket_fn = (wsa_closesocket_fn)GetProcAddress(m, "closesocket");
    api.connect_fn = (wsa_connect_fn)GetProcAddress(m, "connect");
    api.select_fn = (wsa_select_fn)GetProcAddress(m, "select");
    api.recv_fn = (wsa_recv_fn)GetProcAddress(m, "recv");
    api.send_fn = (wsa_send_fn)GetProcAddress(m, "send");
    api.ioctlsocket_fn = (wsa_ioctlsocket_fn)GetProcAddress(m, "ioctlsocket");
    api.getsockopt_fn = (wsa_getsockopt_fn)GetProcAddress(m, "getsockopt");
    api.gethostbyname_fn =
        (wsa_gethostbyname_fn)GetProcAddress(m, "gethostbyname");
    api.getlasterror_fn =
        (wsa_getlasterror_fn)GetProcAddress(m, "WSAGetLastError");

    if (!api.startup || !api.cleanup || !api.socket_fn ||
        !api.closesocket_fn || !api.connect_fn || !api.select_fn ||
        !api.recv_fn || !api.send_fn || !api.ioctlsocket_fn ||
        !api.getsockopt_fn || !api.gethostbyname_fn ||
        !api.getlasterror_fn) {
        FreeLibrary(m);
        return 0;
    }

    g_wsa = api;
    return 1;
}

static void wsa_unload(void)
{
    if (g_wsa.mod) {
        FreeLibrary(g_wsa.mod);
    }
    memset(&g_wsa, 0, sizeof(g_wsa));
}

static void crypto_cleanup(void);   /* defined with the RNG code below */

int net_global_init(void)
{
    WSADATA wsa;
    int rc;

    if (g_wsa_up) return 1;

    if (!g_wsa.startup) {
        if (!wsa_load_dll("ws2_32.dll", 2, 2) &&
            !wsa_load_dll("wsock32.dll", 1, 1)) {
            set_detail("Winsock unavailable: neither ws2_32.dll nor "
                       "wsock32.dll could be loaded. Install the TCP/IP "
                       "stack / Dial-Up Networking, then retry.");
            return 0;
        }
    }

    rc = g_wsa.startup(MAKEWORD(g_wsa.ver_major, g_wsa.ver_minor), &wsa);
    if (rc != 0 && g_wsa.ver_major != 1) {
        /* Last resort: a Winsock 2 DLL can exist while the registered
         * provider only supports 1.1 (patched Win95 boxes). */
        rc = g_wsa.startup(MAKEWORD(1, 1), &wsa);
    }
    if (rc != 0) {
        set_detail("WSAStartup failed. On Windows 95 install the Winsock 2 "
                   "update (w95ws2setup.exe) or check that TCP/IP is "
                   "installed in Network properties.");
        wsa_unload();
        return 0;
    }

    g_wsa_up = 1;
    return 1;
}

void net_global_cleanup(void)
{
    crypto_cleanup();
    if (g_wsa_up) {
        g_wsa.cleanup();
        g_wsa_up = 0;
    }
    wsa_unload();
}

/* ---- CA bundle ----
 * The embedded PEM bundle (compiled into the EXE) is the primary trust
 * source. An optional cacert.pem next to the EXE is parsed in addition
 * so roots can be refreshed in the field. Both go through
 * mbedtls_x509_crt_parse() on a memory buffer; mbedTLS' filesystem
 * helpers (which pull in FindFirstFileW on Windows) stay disabled. */

static int ca_chain_parse(const unsigned char *buf, size_t len)
{
    mbedtls_x509_crt *node;
    int rc;

    node = (mbedtls_x509_crt *)calloc(1, sizeof(mbedtls_x509_crt));
    if (!node) return MBEDTLS_ERR_X509_ALLOC_FAILED;
    mbedtls_x509_crt_init(node);

    rc = mbedtls_x509_crt_parse(node, buf, len);
    if (rc < 0) {
        mbedtls_x509_crt_free(node);
        free(node);
        return rc;
    }
    if (rc > 0) {
        /* mbedTLS returns the number of certificates it could not parse
         * (positive). The parsed ones are in the chain already, which is
         * what we can use; the usual cause is a root keyed on a curve
         * this build does not support. Only treat it as failure when
         * NOTHING parsed -- that is the case the old code silently
         * accepted as success. */
        if (node->raw.len == 0 && node->subject_raw.len == 0 &&
            node->next == NULL) {
            mbedtls_x509_crt_free(node);
            free(node);
            return MBEDTLS_ERR_X509_INVALID_FORMAT;
        }
    }

    if (!g_ca_chain) {
        g_ca_chain = node;
    } else {
        mbedtls_x509_crt *tail = g_ca_chain;
        while (tail->next) {
            tail = tail->next;
        }
        tail->next = node;
    }
    return 0;
}

/* Read the optional external CA file with plain CRT I/O, hard-capped.
 * Returns a malloc'ed buffer (NUL-terminated; *out_len includes the NUL
 * because PEM parsing expects it) or NULL when absent/unusable. */
static unsigned char *ca_read_file(size_t *out_len)
{
    FILE *f;
    long sz;
    unsigned char *buf;
    size_t rd;

    *out_len = 0;
    f = fopen(g_ca_path, "rb");
    if (!f) return NULL;

    buf = NULL;
    if (fseek(f, 0, SEEK_END) == 0) {
        sz = ftell(f);
        if (sz > 0 && (unsigned long)sz <= NET_CA_FILE_MAX_BYTES) {
            if (fseek(f, 0, SEEK_SET) == 0) {
                buf = (unsigned char *)malloc((size_t)sz + 1);
                if (buf) {
                    rd = fread(buf, 1, (size_t)sz, f);
                    if (rd == (size_t)sz) {
                        buf[sz] = '\0';
                        *out_len = (size_t)sz + 1;
                    } else {
                        free(buf);
                        buf = NULL;
                    }
                }
            }
        }
    }
    fclose(f);
    return buf;
}

/* ---- RNG ----
 * Win9x has no /dev/urandom equivalent; the only cryptographically
 * strong source is the CryptoAPI RNG (CryptGenRandom), which also needs
 * dynamic loading (bare Win95 without IE3 has no provider and may not
 * export the entry points). We DO NOT silently substitute a timing
 * pool for it: if CryptoAPI is missing, connections fail with
 * NET_E_WEAK_ENTROPY and a message the UI can show.
 *
 * The SHA-256 timing pool below is registered as MBEDTLS_ENTROPY_SOURCE_WEAK
 * so it can only ever add mixing, never satisfy the strength threshold. */

typedef BOOL (WINAPI *crypt_acquire_fn)(HCRYPTPROV *, LPCSTR, LPCSTR,
                                        DWORD, DWORD);
typedef BOOL (WINAPI *crypt_gen_fn)(HCRYPTPROV, DWORD, BYTE *);
typedef BOOL (WINAPI *crypt_release_fn)(HCRYPTPROV, DWORD);

static HCRYPTPROV        g_hprov = 0;
static int               g_hprov_tried = 0;
static crypt_acquire_fn  g_crypt_acquire = NULL;
static crypt_gen_fn      g_crypt_gen = NULL;
static crypt_release_fn  g_crypt_release = NULL;

static void entropy_open_provider(void)
{
    static const char *dlls[2] = { "advapi32.dll", "crypt32.dll" };
    int i;

    if (g_hprov_tried) return;
    g_hprov_tried = 1;

    for (i = 0; i < 2; i++) {
        HMODULE m = LoadLibraryA(dlls[i]);
        if (!m) continue;
        g_crypt_acquire = (crypt_acquire_fn)
            GetProcAddress(m, "CryptAcquireContextA");
        g_crypt_gen = (crypt_gen_fn)GetProcAddress(m, "CryptGenRandom");
        g_crypt_release = (crypt_release_fn)
            GetProcAddress(m, "CryptReleaseContext");
        if (g_crypt_acquire && g_crypt_gen && g_crypt_release) {
            break;
        }
        g_crypt_acquire = NULL;
        g_crypt_gen = NULL;
        g_crypt_release = NULL;
        FreeLibrary(m);
    }
    if (!g_crypt_acquire || !g_crypt_gen) {
        return;
    }
    /* CRYPT_VERIFYCONTEXT = RNG only, no key container needed. */
    if (!g_crypt_acquire(&g_hprov, NULL, NULL, PROV_RSA_FULL,
                         CRYPT_VERIFYCONTEXT)) {
        g_hprov = 0;
    }
}

static int entropy_poll_strong(void *data, unsigned char *output,
                               size_t len, size_t *olen)
{
    (void)data;
    *olen = 0;
    if (!g_hprov || !g_crypt_gen) return MBEDTLS_ERR_ENTROPY_SOURCE_FAILED;
    if (len > 0xFFFFUL) len = 0xFFFFUL;   /* CryptGenRandom takes a DWORD */
    if (!g_crypt_gen(g_hprov, (DWORD)len, output)) {
        return MBEDTLS_ERR_ENTROPY_SOURCE_FAILED;
    }
    *olen = len;
    return 0;
}

int net_random_bytes(unsigned char *out, size_t n)
{
    size_t got;
    entropy_open_provider();
    return entropy_poll_strong(NULL,out,n,&got)==0 && got==n;
}

/* Supplemental pool: changing system values hashed down. Weak on its
 * own -- it is registered as WEAK and never counted for strength. */
static void entropy_weak_fill(unsigned char *out, size_t len)
{
    static unsigned long counter = 0;
    while (len > 0) {
        unsigned char hash[32];
        struct {
            unsigned long tick;
            unsigned long pcount_lo, pcount_hi;
            unsigned long pid, tid;
            unsigned long ctr;
            POINT cursor;
            MEMORYSTATUS mem;
        } pool;
        LARGE_INTEGER pc;
        size_t take;

        pool.tick = GetTickCount();
        if (QueryPerformanceCounter(&pc)) {
            pool.pcount_lo = (unsigned long)pc.LowPart;
            pool.pcount_hi = (unsigned long)pc.HighPart;
        } else {
            pool.pcount_lo = pool.pcount_hi = pool.tick;
        }
        pool.pid = (unsigned long)GetCurrentProcessId();
        pool.tid = (unsigned long)GetCurrentThreadId();
        pool.ctr = ++counter;
        GetCursorPos(&pool.cursor);
        pool.mem.dwLength = sizeof(pool.mem);
        GlobalMemoryStatus(&pool.mem);

        mbedtls_sha256((const unsigned char *)&pool, sizeof(pool), hash, 0);
        take = (len < sizeof(hash)) ? len : sizeof(hash);
        memcpy(out, hash, take);
        out += take;
        len -= take;
    }
}

static int entropy_poll_weak(void *data, unsigned char *output,
                             size_t len, size_t *olen)
{
    (void)data;
    entropy_weak_fill(output, len);
    *olen = len;
    return 0;
}

/* ---- one-time crypto setup (RNG + trust anchors) ---- */

static void crypto_cleanup(void)
{
    if (g_crypto_ready) {
        if (g_ca_chain) {
            mbedtls_x509_crt_free(g_ca_chain);
            free(g_ca_chain);
            g_ca_chain = NULL;
        }
        mbedtls_ctr_drbg_free(&g_ctr_drbg);
        mbedtls_entropy_free(&g_entropy);
        g_crypto_ready = 0;
    }
    if (g_hprov && g_crypt_release) {
        g_crypt_release(g_hprov, 0);
    }
    g_hprov = 0;
    g_hprov_tried = 0;
    g_crypt_acquire = NULL;
    g_crypt_gen = NULL;
    g_crypt_release = NULL;
}

static net_err ensure_crypto(void)
{
    int rc;
    net_err err;
    char pers[64];
    size_t file_len;
    unsigned char *file_buf;

    if (g_crypto_ready) return NET_OK;

    entropy_open_provider();
    if (!g_hprov || !g_crypt_gen) {
        set_detail("No strong random source: the Windows CryptoAPI is not "
                   "available. On Windows 95 install Internet Explorer 3 or "
                   "later (CryptoAPI), then retry. Refusing to use guessable "
                   "timing data for TLS.");
        return NET_E_WEAK_ENTROPY;
    }

    mbedtls_entropy_init(&g_entropy);
    mbedtls_ctr_drbg_init(&g_ctr_drbg);
    err = NET_E_TLS;

    /* The only STRONG source. Threshold 32 bytes: mbedTLS will demand a
     * full block of strong material regardless of anything else. */
    rc = mbedtls_entropy_add_source(&g_entropy, entropy_poll_strong, NULL,
                                    32, MBEDTLS_ENTROPY_SOURCE_STRONG);
    if (rc != 0) {
        set_detail_mbed("entropy_add_source(strong)", rc);
        goto fail;
    }
    /* Supplemental mixing only; its failure is deliberately not fatal. */
    (void)mbedtls_entropy_add_source(&g_entropy, entropy_poll_weak, NULL,
                                     32, MBEDTLS_ENTROPY_SOURCE_WEAK);

    compat_snprintf(pers, sizeof(pers), "tb9x-%lu-%lu",
              (unsigned long)GetCurrentProcessId(), compat_tick_ms());
    pers[sizeof(pers) - 1] = '\0';

    rc = mbedtls_ctr_drbg_seed(&g_ctr_drbg, mbedtls_entropy_func, &g_entropy,
                               (const unsigned char *)pers, strlen(pers));
    if (rc != 0) {
        if (rc == MBEDTLS_ERR_ENTROPY_SOURCE_FAILED ||
            rc == MBEDTLS_ERR_ENTROPY_NO_STRONG_SOURCE) {
            set_detail("CryptoAPI RNG failed while seeding the TLS random "
                       "generator. Reboot and retry; if it persists, the "
                       "system CryptoAPI is damaged.");
            err = NET_E_WEAK_ENTROPY;
        } else {
            set_detail_mbed("drbg_seed", rc);
        }
        goto fail;
    }

    /* Trust anchors: embedded bundle first, optional external file after.
     * A partial parse (some certs bad) is treated as failure: we only
     * trust a bundle when every certificate in it parsed. */
    if (g_ca_pem && g_ca_pem_len) {
        rc = ca_chain_parse((const unsigned char *)g_ca_pem,
                            (size_t)g_ca_pem_len);
        if (rc != 0) {
            set_detail_mbed("ca_parse(embedded)", rc);
            if (!g_insecure) goto fail;
        }
    }

    file_buf = ca_read_file(&file_len);
    if (file_buf) {
        rc = ca_chain_parse(file_buf, file_len);
        free(file_buf);   /* parse copies; the buffer is not referenced */
        if (rc != 0) {
            /* Ignored on purpose: the bundled roots still work. */
        }
    }

    if (!g_ca_chain && !g_insecure) {
        if (g_detail[0] == '\0') {
            set_detail("No CA bundle available (embedded roots and "
                       "cacert.pem both missing or unreadable). Reinstall "
                       "the application or place cacert.pem next to it.");
        }
        err = NET_E_TLS;
        goto fail;
    }

    g_crypto_ready = 1;
    return NET_OK;

fail:
    if (g_ca_chain) {
        mbedtls_x509_crt_free(g_ca_chain);
        free(g_ca_chain);
        g_ca_chain = NULL;
    }
    mbedtls_ctr_drbg_free(&g_ctr_drbg);
    mbedtls_entropy_free(&g_entropy);
    return err;
}

/* ---- host normalization ---- */

/* Normalize a user-entered host into a bare DNS name. People routinely
 * paste "https://api.deepseek.com/v1" into the host field; gethostbyname
 * AND certificate CN/SAN verification need just "api.deepseek.com".
 * Strip any scheme, trailing path, and a trailing :port suffix. */
static void net_sanitize_host(const char *in, char *out, size_t outsz)
{
    const char *p = in;
    const char *scheme;
    size_t o = 0;

    if (outsz == 0) return;
    out[0] = '\0';
    if (!in) return;

    while (*p == ' ' || *p == '\t') p++;
    scheme = strstr(p, "://");
    if (scheme) p = scheme + 3;
    while (*p && *p != '/' && *p != ':' && *p != ' ' && *p != '\t'
           && o + 1 < outsz) {
        out[o++] = *p++;
    }
    out[o] = '\0';
}

/* ---- deadline-bounded waits on a non-blocking socket ---- */

/* Winsock's FD_ISSET macro expands to a call to __WSAFDIsSet, which is a
 * ws2_32.dll export. Using it would quietly re-introduce the static
 * import we are trying to avoid (Win95 RTM without the Winsock 2 update
 * cannot load such an EXE). fd_set's layout is the same in Winsock 1.1
 * and 2, so walk fd_array directly instead. */
static int sock_is_set(SOCKET s, const fd_set *set)
{
    unsigned int i;
    for (i = 0; i < set->fd_count; i++) {
        if (set->fd_array[i] == s) return 1;
    }
    return 0;
}

static int wait_socket(net_conn *c, int for_write)
{
    for (;;) {
        fd_set rfds, wfds, efds;
        struct timeval tv;
        unsigned long now, remain;
        int rc;

        if (cancel_requested()) {
            c->cancelled = 1;
            return NET_WAIT_CANCEL;
        }
        now = compat_tick_ms();
        if (tick_reached(now, c->op_deadline)) return NET_WAIT_TIMEOUT;
        remain = c->op_deadline - now;
        if (remain > NET_WAIT_SLICE_MS) remain = NET_WAIT_SLICE_MS;

        FD_ZERO(&rfds);
        FD_ZERO(&wfds);
        FD_ZERO(&efds);
        FD_SET(c->sock, &efds);
        if (for_write) {
            FD_SET(c->sock, &wfds);
        } else {
            FD_SET(c->sock, &rfds);
        }
        tv.tv_sec = (long)(remain / 1000UL);
        tv.tv_usec = (long)((remain % 1000UL) * 1000UL);

#ifdef TB_NET_READ_TRACE
        if (!for_write) ++c->read_calls.selects;
#endif
        rc = g_wsa.select_fn(0,
                             for_write ? (fd_set *)NULL : &rfds,
                             for_write ? &wfds : (fd_set *)NULL,
                             &efds, &tv);
        if (rc == SOCKET_ERROR) return NET_WAIT_ERROR;
        if (rc == 0) continue;   /* slice expired: re-check cancel+deadline */
        if (sock_is_set(c->sock, &efds)) return NET_WAIT_ERROR;
        return NET_WAIT_READY;
    }
}

static int wait_connect_ready(net_conn *c, unsigned long deadline)
{
    for (;;) {
        fd_set wfds, efds;
        struct timeval tv;
        unsigned long now, remain;
        int rc;

        if (cancel_requested()) return NET_WAIT_CANCEL;
        now = compat_tick_ms();
        if (tick_reached(now, deadline)) return NET_WAIT_TIMEOUT;
        remain = deadline - now;
        if (remain > NET_WAIT_SLICE_MS) remain = NET_WAIT_SLICE_MS;

        FD_ZERO(&wfds);
        FD_ZERO(&efds);
        FD_SET(c->sock, &wfds);
        FD_SET(c->sock, &efds);
        tv.tv_sec = (long)(remain / 1000UL);
        tv.tv_usec = (long)((remain % 1000UL) * 1000UL);

        rc = g_wsa.select_fn(0, NULL, &wfds, &efds, &tv);
        if (rc == SOCKET_ERROR) return NET_WAIT_ERROR;
        if (rc == 0) continue;
        /* Both completion sets require SO_ERROR; WSAGetLastError is only
         * meaningful when select itself failed. */
        return NET_WAIT_READY;
    }
}

/* ---- TCP connect (non-blocking from the start; the socket stays
 *      non-blocking for its whole life so every wait can use select) ---- */

static net_err tcp_connect(net_conn *c, const char *host,
                           unsigned long deadline, struct connect_timing *timing)
{
    struct hostent *he;
    struct sockaddr_in addr;
    unsigned long nb = 1;
    unsigned long started;
    int port = timing->port;
    int rc, werr, soerr, soerr_len, i, j, n=0;
    unsigned char candidates[4][4];
    char clean[256];

    net_sanitize_host(host, clean, sizeof(clean));
    if (clean[0] == '\0') {
        set_detail("Host is empty. Check the server address in Settings.");
        return NET_E_DNS;
    }

    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    /* Byte-swap by hand: htons() would be one more ws2_32 import for no
     * benefit, and the code is clearer about what the wire wants. */
    addr.sin_port = (unsigned short)(((unsigned int)port << 8 & 0xFF00) |
                                     (((unsigned int)port >> 8) & 0x00FF));

    if (cancel_requested()) {
        set_detail("Connect cancelled.");
        return NET_E_CANCELLED;
    }

    /* gethostbyname() handles both names and dotted-quad literals on
     * every Win9x stack (no inet_addr/getaddrinfo needed). It has no
     * cancellable timeout of its own; we check cancel before/after. */
    started = compat_tick_ms();
    he = g_wsa.gethostbyname_fn(clean);
    timing->dns_ms = compat_tick_ms() - started;
    if (cancel_requested()) {
        set_detail("Connect cancelled.");
        return NET_E_CANCELLED;
    }
    if (!he || !he->h_addr_list || !he->h_addr_list[0] || he->h_addrtype != AF_INET ||
        he->h_length != 4) {
        werr = g_wsa.getlasterror_fn();
        compat_snprintf(g_detail, sizeof(g_detail),
                  "DNS lookup failed for '%s' (WSA %d). Check the host in "
                  "Settings and that this machine has a working DNS server.",
                  clean, werr);
        g_detail[sizeof(g_detail) - 1] = '\0';
        return NET_E_DNS;
    }
    for(i=0;i<16 && n<4 && he->h_addr_list[i];++i){
        /* An unspecified result is not a remote endpoint; other A records
         * from the same resolver response can still be used normally. */
        static const unsigned char unspecified[4]={0,0,0,0};
        if(!memcmp(he->h_addr_list[i],unspecified,sizeof(unspecified)))continue;
        for(j=0;j<n;++j)if(!memcmp(candidates[j],he->h_addr_list[i],4))break;
        if(j==n)memcpy(candidates[n++],he->h_addr_list[i],4);
    }
    if(!n){
        compat_snprintf(g_detail, sizeof(g_detail),
                  "DNS for '%s' returned 0.0.0.0; no TCP attempt (DNS %lu ms).",
                  clean, timing->dns_ms);
        g_detail[sizeof(g_detail) - 1] = '\0';
        return NET_E_DNS;
    }
    started = compat_tick_ms();
    if (tick_reached(started, deadline)) {
        compat_snprintf(g_detail, sizeof(g_detail),
                  "Connection deadline expired after DNS (%lu ms).",
                  timing->dns_ms);
        return NET_E_CONNECT;
    }

    for(i=0;i<n;++i){
    unsigned long now=compat_tick_ms(),attempt_deadline;
    if(cancel_requested()){set_detail("Connect cancelled.");return NET_E_CANCELLED;}
    if(tick_reached(now,deadline))break;
    attempt_deadline=now+(deadline-now)/(unsigned long)(n-i);
    memcpy(timing->ipv4,candidates[i],4);
    memcpy(&addr.sin_addr,candidates[i],4);
    c->sock = g_wsa.socket_fn(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (c->sock == INVALID_SOCKET) {
        set_detail("socket() failed (no free socket handles?).");
        return NET_E_WINSOCK;
    }

    if (g_wsa.ioctlsocket_fn(c->sock, FIONBIO, &nb) == SOCKET_ERROR) {
        set_detail("ioctlsocket(FIONBIO) failed.");
        return NET_E_WINSOCK;
    }

    rc = g_wsa.connect_fn(c->sock, (struct sockaddr *)&addr, sizeof(addr));
    if (rc == SOCKET_ERROR) {
        werr = g_wsa.getlasterror_fn();
        if (werr != WSAEWOULDBLOCK && werr != WSAEINPROGRESS &&
            werr != WSAEALREADY) {
            goto attempt_failed;
        }
        rc = wait_connect_ready(c, attempt_deadline);
        if (rc == NET_WAIT_CANCEL) {
            set_detail("Connect cancelled.");
            return NET_E_CANCELLED;
        }
        if (rc == NET_WAIT_TIMEOUT) {
            werr=WSAETIMEDOUT;goto attempt_failed;
        }
        if (rc == NET_WAIT_ERROR) {
            werr=g_wsa.getlasterror_fn();goto attempt_failed;
        }
        soerr = 0;
        soerr_len = sizeof(soerr);
        if (g_wsa.getsockopt_fn(c->sock, SOL_SOCKET, SO_ERROR,
                                (char *)&soerr, &soerr_len) == SOCKET_ERROR){
            werr=g_wsa.getlasterror_fn();goto attempt_failed;
        }
        if(soerr){werr=soerr;goto attempt_failed;}
    }

    timing->tcp_ms = compat_tick_ms() - started;
    return NET_OK;
attempt_failed:
    compat_snprintf(g_detail,sizeof(g_detail),"TCP connect %s (%u.%u.%u.%u:%d, WSA %d, address %d/%d, DNS %lu ms, TCP %lu ms).",
            werr==WSAETIMEDOUT?"timed out":"failed",(unsigned)candidates[i][0],(unsigned)candidates[i][1],
            (unsigned)candidates[i][2],(unsigned)candidates[i][3],port,werr,i+1,n,timing->dns_ms,compat_tick_ms()-started);
    g_wsa.closesocket_fn(c->sock);c->sock=INVALID_SOCKET;
    }
    return NET_E_CONNECT;
}

/* ---- mbedTLS BIO callbacks bound to our non-blocking SOCKET ----
 * Park in select() up to the connection's current deadline when the socket
 * cannot make progress. A successful recv permits one optimistic next recv. On deadline expiry they return
 * WANT_READ/WANT_WRITE once; the caller's loop then re-checks the
 * deadline/cancel and reports NET_E_TIMEOUT/NET_E_CANCELLED. */

static int bio_send(void *ctx, const unsigned char *buf, size_t len)
{
    net_conn *c = (net_conn *)ctx;
    size_t off = 0;

    while (off < len) {
        int n, w;

        w = wait_socket(c, 1);
        if (w == NET_WAIT_CANCEL) return MBEDTLS_ERR_NET_SEND_FAILED;
        if (w == NET_WAIT_ERROR) return MBEDTLS_ERR_NET_SEND_FAILED;
        if (w == NET_WAIT_TIMEOUT) return MBEDTLS_ERR_SSL_WANT_WRITE;

        n = g_wsa.send_fn(c->sock, (const char *)(buf + off),
                          (int)(len - off), 0);
        if (n == SOCKET_ERROR) {
            int e = g_wsa.getlasterror_fn();
            if (e == WSAEWOULDBLOCK) continue;
            return MBEDTLS_ERR_NET_SEND_FAILED;
        }
        if (n <= 0) return MBEDTLS_ERR_NET_SEND_FAILED;
        if (c->timing) c->timing->sent += (unsigned long)n;
        return n; /* TLS and net_write both accept partial writes. */
    }
    return (int)len;
}

static int bio_recv(void *ctx, unsigned char *buf, size_t len)
{
    net_conn *c = (net_conn *)ctx;

    if (!len) return 0;
    for (;;) {
        int n;

        if (c->peer_closed) return MBEDTLS_ERR_NET_RECV_FAILED;
#ifndef TB_NET_SELECT_FIRST
        if (c->read_hint) {
            c->read_hint = 0;
            /* Same gates as wait_socket, even when data is already queued.
             * recv is strictly nonblocking on this connection. */
            if (cancel_requested()) {
                c->cancelled = 1;
                return MBEDTLS_ERR_NET_RECV_FAILED;
            }
            if (tick_reached(compat_tick_ms(), c->op_deadline)) return MBEDTLS_ERR_SSL_WANT_READ;
        } else
#endif
        {
            int w = wait_socket(c, 0);
            if (w == NET_WAIT_CANCEL || w == NET_WAIT_ERROR) return MBEDTLS_ERR_NET_RECV_FAILED;
            if (w == NET_WAIT_TIMEOUT) return MBEDTLS_ERR_SSL_WANT_READ;
        }

#ifdef TB_NET_READ_TRACE
        ++c->read_calls.recvs;
#endif
        n = g_wsa.recv_fn(c->sock, (char *)buf, (int)len, 0);
        if (n == SOCKET_ERROR) {
            int e = g_wsa.getlasterror_fn();
            if (e == WSAEWOULDBLOCK) {
#ifdef TB_NET_READ_TRACE
                ++c->read_calls.would_block;
#endif
                continue;
            }
            return MBEDTLS_ERR_NET_RECV_FAILED;
        }
        if (n == 0) {
            /* Orderly FIN without close_notify: report the honest code,
             * not PEER_CLOSE_NOTIFY (a truncated stream is not a
             * clean TLS shutdown, and the caller only needs "closed"). */
            c->peer_closed = 1;
            return MBEDTLS_ERR_SSL_CONN_EOF;
        }
#ifndef TB_NET_SELECT_FIRST
        c->read_hint = 1;
#endif
        if (c->timing) c->timing->received += (unsigned long)n;
        return n;
    }
}

/* ---- certificate failure detail, humanized for the UI ---- */

static int clock_looks_pre_2000(void)
{
    time_t now = time(NULL);
    /* 946684800 == 2000-01-01T00:00:00Z. A fresh Win95 install often has
     * a 1995 clock, which makes every modern certificate "not yet
     * valid"; say so explicitly instead of leaving the user guessing. */
    return (now > 0 && now < (time_t)946684800L) ? 1 : 0;
}

static void set_cert_detail(unsigned long flags)
{
    char vbuf[220];
    const char *hint;
    size_t i;

    vbuf[0] = '\0';
    mbedtls_x509_crt_verify_info(vbuf, sizeof(vbuf), " ", flags);
    for (i = 0; vbuf[i] != '\0'; i++) {
        if (vbuf[i] == '\n' || vbuf[i] == '\r') vbuf[i] = ' ';
    }

    hint = "";
    if ((flags & MBEDTLS_X509_BADCERT_FUTURE) && clock_looks_pre_2000()) {
        hint = " The system clock is set before year 2000; correct the "
               "date/time first.";
    } else if (flags & MBEDTLS_X509_BADCERT_EXPIRED) {
        hint = " The certificate or the bundled CA roots have expired; "
               "refresh cacert.pem or reinstall.";
    } else if (flags & MBEDTLS_X509_BADCERT_NOT_TRUSTED) {
        hint = " The server's CA is not in the bundled roots.";
    }

    compat_snprintf(g_detail, sizeof(g_detail),
              "certificate verify failed (0x%08lx):%s%s", flags, vbuf, hint);
    g_detail[sizeof(g_detail) - 1] = '\0';
}

/* ---- public: connect + handshake ---- */

static net_conn *net_connect(const char *host, int port, int tls,
                          unsigned long timeout_ms, net_err *err)
{
    net_conn *c;
    net_err local_err;
    net_err cerr;
    struct connect_timing timing = {0};
    unsigned long deadline;
    int rc;
    char clean_host[256];

    if (!err) err = &local_err;
    g_detail[0] = '\0';

    if (!host || port <= 0) {
        *err = NET_E_PARAM;
        set_detail("Invalid host/port.");
        return NULL;
    }
    if (!net_global_init()) {
        *err = NET_E_WINSOCK;
        return NULL;
    }

    cerr = tls ? ensure_crypto() : NET_OK;
    if (cerr != NET_OK) {
        *err = cerr;
        return NULL;
    }

    /* Normalize ONCE and use clean_host for DNS, SNI and CN/SAN
     * verification alike; a dirty host would pass DNS but fail the name
     * check with BADCERT_CN_MISMATCH. */
    net_sanitize_host(host, clean_host, sizeof(clean_host));
    if (clean_host[0] == '\0') {
        *err = NET_E_DNS;
        set_detail("Host is empty. Check the server address in Settings.");
        return NULL;
    }

    c = (net_conn *)calloc(1, sizeof(net_conn));
    if (!c) {
        *err = NET_E_OOM;
        set_detail("Out of memory allocating connection state.");
        return NULL;
    }
    c->sock = INVALID_SOCKET;

    deadline = deadline_after(timeout_ms ? timeout_ms : NET_TIMEOUT_DEFAULT_MS);

    timing.port = port;
    *err = tcp_connect(c, clean_host, deadline, &timing);
    if (*err != NET_OK) goto fail_free;

    if (!tls) { c->plain = 1; return c; }
    timing.tls_start = compat_tick_ms();
    mbedtls_ssl_init(&c->ssl);
    mbedtls_ssl_config_init(&c->conf);

    rc = mbedtls_ssl_config_defaults(&c->conf, MBEDTLS_SSL_IS_CLIENT,
                                     MBEDTLS_SSL_TRANSPORT_STREAM,
                                     MBEDTLS_SSL_PRESET_DEFAULT);
    if (rc != 0) {
        set_detail_mbed("config_defaults", rc);
        *err = NET_E_TLS;
        goto fail;
    }

    /* Pin TLS 1.2: this is what every current provider accepts, and the
     * review found the old minimum-version comment was never enforced. */
    mbedtls_ssl_conf_min_tls_version(&c->conf, MBEDTLS_SSL_VERSION_TLS1_2);
    mbedtls_ssl_conf_max_tls_version(&c->conf, MBEDTLS_SSL_VERSION_TLS1_2);

    /* Certificate verification: REQUIRED + validity dates unless the
     * user explicitly opted out. Never silently downgraded. */
    mbedtls_ssl_conf_authmode(&c->conf,
        g_insecure ? MBEDTLS_SSL_VERIFY_OPTIONAL : MBEDTLS_SSL_VERIFY_REQUIRED);
    mbedtls_ssl_conf_ca_chain(&c->conf, g_ca_chain, NULL);
    mbedtls_ssl_conf_rng(&c->conf, mbedtls_ctr_drbg_random, &g_ctr_drbg);

    rc = mbedtls_ssl_setup(&c->ssl, &c->conf);
    if (rc != 0) {
        set_detail_mbed("ssl_setup", rc);
        *err = NET_E_TLS;
        goto fail;
    }

    rc = mbedtls_ssl_set_hostname(&c->ssl, clean_host);
    if (rc != 0) {
        set_detail_mbed("set_hostname", rc);
        *err = NET_E_TLS;
        goto fail;
    }

    mbedtls_ssl_set_bio(&c->ssl, c, bio_send, bio_recv, NULL);
    c->timing = &timing;

    for (;;) {
        if (cancel_requested()) {
            set_detail("Connect cancelled.");
            *err = NET_E_CANCELLED;
            goto fail;
        }
        if (tick_reached(compat_tick_ms(), deadline)) {
            const unsigned char *ip = timing.ipv4;
            compat_snprintf(g_detail, sizeof(g_detail),
                      "TLS handshake timed out (%u.%u.%u.%u:%d, DNS %lu ms, "
                      "TCP %lu ms, TLS %lu ms, sent %lu B, received %lu B).",
                      (unsigned)ip[0], (unsigned)ip[1], (unsigned)ip[2],
                      (unsigned)ip[3], port, timing.dns_ms, timing.tcp_ms,
                      compat_tick_ms() - timing.tls_start, timing.sent, timing.received);
            *err = NET_E_TIMEOUT;
            goto fail;
        }

        c->op_deadline = deadline;
        rc = mbedtls_ssl_handshake(&c->ssl);
        if (rc == 0) break;
        if (rc == MBEDTLS_ERR_SSL_WANT_READ ||
            rc == MBEDTLS_ERR_SSL_WANT_WRITE) {
            continue;   /* BIO already waited; loop re-checks the deadline */
        }
        if (c->cancelled) {
            set_detail("Connect cancelled.");
            *err = NET_E_CANCELLED;
            goto fail;
        }
        if (rc == MBEDTLS_ERR_X509_CERT_VERIFY_FAILED) {
            set_cert_detail(mbedtls_ssl_get_verify_result(&c->ssl));
            *err = NET_E_CERT;
            goto fail;
        }
        if (rc == MBEDTLS_ERR_SSL_CONN_EOF) {
            set_detail("The server closed the connection during the TLS "
                       "handshake (wrong port, or a plaintext service).");
            *err = NET_E_TLS;
            goto fail;
        }
        set_detail_mbed("handshake", rc);
        *err = NET_E_TLS;
        goto fail;
    }

    /* Belt and braces: with VERIFY_REQUIRED the handshake already fails
     * on a bad chain, but surface the flags in case authmode changes. */
    if (!g_insecure) {
        unsigned long flags = mbedtls_ssl_get_verify_result(&c->ssl);
        if (flags != 0) {
            set_cert_detail(flags);
            *err = NET_E_CERT;
            goto fail;
        }
    }

    c->timing = NULL;
    c->handshaked = 1;
    *err = NET_OK;
    return c;

fail:
    mbedtls_ssl_free(&c->ssl);
    mbedtls_ssl_config_free(&c->conf);
fail_free:
    if (c->sock != INVALID_SOCKET) {
        g_wsa.closesocket_fn(c->sock);
        c->sock = INVALID_SOCKET;
    }
    free(c);
    return NULL;
}

#ifdef TB_NET_READ_TRACE
void net_get_read_calls(const net_conn *c, net_read_calls *out)
{
    *out=c->read_calls;
}
#endif

unsigned net_receive_buffer(net_conn *c)
{
    int bytes=0, size=sizeof(bytes);
    if (!c || c->sock==INVALID_SOCKET ||
        g_wsa.getsockopt_fn(c->sock,SOL_SOCKET,SO_RCVBUF,(char *)&bytes,&size)!=0 ||
        size!=sizeof(bytes) || bytes<=0)return 0;
    return (unsigned)bytes;
}

net_conn *net_connect_tls(const char *host, int port, unsigned long ms, net_err *err)
{
    return net_connect(host, port, 1, ms, err);
}

net_conn *net_connect_tcp(const char *host, int port, unsigned long ms, net_err *err)
{
    return net_connect(host, port, 0, ms, err);
}

/* ---- public: read/write ---- */

net_err net_write(net_conn *c, const void *buf, size_t n)
{
    return net_write_deadline(c, buf, n, NET_WRITE_TIMEOUT_MS);
}

net_err net_write_deadline(net_conn *c, const void *buf, size_t n, unsigned long timeout_ms)
{
    const unsigned char *p = (const unsigned char *)buf;
    size_t off = 0;
    unsigned long deadline;

    if (!c || !timeout_ms) return NET_E_PARAM;
    if (c->broken || c->peer_closed) return NET_E_IO;
    if (n == 0) return NET_OK;
#ifndef TB_NET_SELECT_FIRST
    c->read_hint = 0;
#endif

    deadline = deadline_after(timeout_ms);
    while (off < n) {
        int w;

        if (cancel_requested()) {
            set_detail("Operation cancelled.");
            return NET_E_CANCELLED;
        }
        if (tick_reached(compat_tick_ms(), deadline)) {
            set_detail("Write timed out.");
            return NET_E_TIMEOUT;
        }

        c->op_deadline = deadline;
        w = c->plain ? bio_send(c, p + off, n - off) : mbedtls_ssl_write(&c->ssl, p + off, n - off);
        /* BIO cancellation can surface as a transport error, not WANT_*. */
        if (c->cancelled) {
            c->broken = 1;
            set_detail("Operation cancelled.");
            return NET_E_CANCELLED;
        }
        if (w == MBEDTLS_ERR_SSL_WANT_READ || w == MBEDTLS_ERR_SSL_WANT_WRITE) continue;
        if (w <= 0) {
            c->broken = 1;
            set_detail_mbed("ssl_write", w);
            return NET_E_IO;
        }
        off += (size_t)w;
    }
    return NET_OK;
}

/* Shared read core: deadline is ABSOLUTE. */
static net_err net_read_until(net_conn *c, void *buf, size_t n,
                              size_t *got, unsigned long deadline)
{
    if (got) *got = 0;
    if (!c) return NET_E_PARAM;
    if (c->broken) return NET_E_IO;
    if (n == 0) return NET_OK;

    for (;;) {
        int r;

        if (cancel_requested()) {
            set_detail("Operation cancelled.");
            return NET_E_CANCELLED;
        }
        if (tick_reached(compat_tick_ms(), deadline)) {
            set_detail("Read timed out (no data from the server).");
            return NET_E_TIMEOUT;
        }

        c->op_deadline = deadline;
        r = c->plain ? bio_recv(c, buf, n) : mbedtls_ssl_read(&c->ssl, (unsigned char *)buf, n);

        /* BIO cancellation can surface as a transport error, not WANT_*. */
        if (c->cancelled) {
            c->broken = 1;
            set_detail("Operation cancelled.");
            return NET_E_CANCELLED;
        }
        if (r == MBEDTLS_ERR_SSL_WANT_READ || r == MBEDTLS_ERR_SSL_WANT_WRITE) continue;
        if (r == MBEDTLS_ERR_SSL_PEER_CLOSE_NOTIFY ||
            r == MBEDTLS_ERR_SSL_CONN_EOF ||
            r == 0) {
            c->peer_closed = 1;
            set_detail("The server closed the connection.");
            return NET_E_CLOSED;
        }
        if (r < 0) {
            c->broken = 1;
            set_detail_mbed("ssl_read", r);
            return NET_E_IO;
        }
        if (got) *got = (size_t)r;
        return NET_OK;
    }
}

net_err net_read(net_conn *c, void *buf, size_t n, size_t *got,
                 unsigned long timeout_ms)
{
    unsigned long deadline;

    deadline = deadline_after(timeout_ms ? timeout_ms : NET_TIMEOUT_DEFAULT_MS);
    return net_read_until(c, buf, n, got, deadline);
}

int net_read_timeout(void *tls, char *buf, int len, unsigned long deadline_ms)
{
    size_t got = 0;
    net_err e;
    unsigned long deadline;

    if (!tls || !buf || len <= 0) return -1;
    deadline = deadline_ms ? deadline_ms
                           : deadline_after(NET_TIMEOUT_DEFAULT_MS);
    e = net_read_until((net_conn *)tls, buf, (size_t)len, &got, deadline);
    if (e == NET_OK) return (int)got;
    if (e == NET_E_CLOSED) return 0;
    return -1;
}

/* ---- public: liveness / close ---- */

/* HTTP CSS only keeps a slot between complete responses. Never carry pending
 * application bytes or a readable socket into the next request. A TLS close
 * alert is also readable, so prefer reopening over probing/consuming it. */
int net_is_idle(net_conn *c)
{
    fd_set rfds;
    struct timeval tv={0,0};
    if(!c || (!c->plain && !c->handshaked) || c->broken || c->peer_closed ||
       (!c->plain && mbedtls_ssl_check_pending(&c->ssl)))return 0;
    FD_ZERO(&rfds);
    FD_SET(c->sock,&rfds);
    return g_wsa.select_fn(0,&rfds,NULL,NULL,&tv)==0;
}

int net_is_alive(net_conn *c)
{
    fd_set rfds;
    struct timeval tv;
    char ch;
    int n, rc;

    if (!c || (!c->plain && !c->handshaked) || c->broken || c->peer_closed) return 0;

    /* Decrypted bytes already buffered inside mbedTLS: alive, and the
     * socket may look idle. Do not consume them here. */
    if (!c->plain && mbedtls_ssl_get_bytes_avail(&c->ssl) > 0) return 1;

    FD_ZERO(&rfds);
    FD_SET(c->sock, &rfds);
    tv.tv_sec = 0;
    tv.tv_usec = 0;
    rc = g_wsa.select_fn(0, &rfds, NULL, NULL, &tv);
    if (rc == 0) return 1;           /* idle = still alive */
    if (rc == SOCKET_ERROR) return 0;

    /* Readable: peek WITHOUT consuming app data. 0 bytes = orderly FIN. */
    n = g_wsa.recv_fn(c->sock, &ch, 1, MSG_PEEK);
    if (n == 0) {
        c->peer_closed = 1;
        return 0;
    }
    if (n == SOCKET_ERROR) {
        int e = g_wsa.getlasterror_fn();
        if (e == WSAEWOULDBLOCK) return 1;
        return 0;
    }
    return 1;
}

void net_close(net_conn *c)
{
    if (!c) return;

    if (c->handshaked && !c->broken && !c->peer_closed &&
        g_wsa.closesocket_fn) {
        /* Best-effort close_notify with a short bound: a dead peer must
         * not make the UI hang on exit. */
        c->op_deadline = deadline_after(NET_CLOSE_NOTIFY_MS);
        (void)mbedtls_ssl_close_notify(&c->ssl);
    }

    mbedtls_ssl_free(&c->ssl);
    mbedtls_ssl_config_free(&c->conf);
    if (c->sock != INVALID_SOCKET && g_wsa.closesocket_fn) {
        g_wsa.closesocket_fn(c->sock);
        c->sock = INVALID_SOCKET;
    }
    free(c);
}
int tb_asset_sha256(const unsigned char *data,size_t length,unsigned char digest[32])
{
    return mbedtls_sha256(data,length,digest,0);
}
