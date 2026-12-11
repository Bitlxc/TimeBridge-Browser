/* net.h - TCP + TLS transport for Win9x.
 *
 * THE critical layer. Win9x's own HTTPS stack (WinInet/SChannel) tops
 * out at SSL3/TLS1.0 with no modern cipher suites, so every modern AI
 * endpoint rejects it. We therefore do TLS ourselves in user space via
 * mbedTLS, on top of a raw Winsock TCP socket. Nothing here touches
 * the system TLS provider.
 *
 * Win9x (1995-1999) constraints this header/implementation respect:
 *  - No static ws2_32.dll import: Win95 RTM only ships Winsock 1.1
 *    (wsock32.dll). The implementation loads Winsock dynamically and
 *    reports a friendly error instead of dying in the PE loader.
 *  - No getaddrinfo/inet_pton/WSAPoll (NT-only). IPv4 only, via
 *    gethostbyname(), which every Win9x stack provides.
 *  - Every wait (TCP connect, TLS handshake, read, write) is bounded
 *    by an explicit deadline and parks in select(); WSAEWOULDBLOCK is
 *    never turned into a busy loop.
 *  - One connection object per request thread; never shared.
 *  - keep-alive supported so repeated turns skip the costly handshake
 *    (ECDHE on a Pentium is ~1-2s; we only want to pay it once).
 *
 * Threading: net_* functions are called from ONE network/worker thread
 * at a time. net_set_cancel_check() lets the UI thread arm a cancel
 * predicate that is polled while the network thread waits.
 */
#ifndef NET_H
#define NET_H

#include <stddef.h>

typedef enum {
    NET_OK = 0,
    NET_E_WINSOCK,     /* WSAStartup / socket creation failed */
    NET_E_DNS,         /* no usable IPv4 resolution */
    NET_E_CONNECT,     /* TCP connect failed/timed out */
    NET_E_TLS,         /* TLS handshake failed (often: cert/cipher) */
    NET_E_CERT,        /* certificate verification failed specifically */
    NET_E_IO,          /* read/write error after connect */
    NET_E_TIMEOUT,     /* operation exceeded deadline */
    NET_E_CLOSED,      /* peer closed connection */
    NET_E_PARAM,
    NET_E_OOM,
    /* Appended AFTER the values above: http.c/agent.c compare against
     * these by number, so never reorder or renumber the existing ones. */
    NET_E_CANCELLED,   /* user/worker cancelled via net_set_cancel_check */
    NET_E_WEAK_ENTROPY /* no strong RNG source (CryptoAPI missing) */
} net_err;

typedef struct net_conn net_conn;  /* opaque */

/* Process-wide init/teardown of Winsock. Call once at startup/exit.
 * Returns 1 on success; on failure net_last_detail() says what is
 * missing (e.g. Winsock 1.1/2 update on Windows 95). */
int net_random_bytes(unsigned char *out, size_t n);
int  net_global_init(void);
void net_global_cleanup(void);

/* Path to the CA bundle (PEM). Loaded lazily on first connect and
 * cached. Returning an updatable file path (not hardcoded certs) is
 * deliberate: CA roots expire and must be replaceable by the user.
 *
 * For the single-file EXE build the primary CA source is compiled into
 * the binary (see net_set_ca_pem). This optional external file, if it
 * exists next to the EXE, is loaded IN ADDITION so the bundle can be
 * refreshed in the field without recompiling. Either source is enough.
 * The file is read with fopen/fread (no mbedTLS filesystem helpers). */
void net_set_ca_file(const char *pem_path);

/* Provide CA roots as an in-memory PEM blob compiled into the EXE. The
 * pointer must stay valid for the process lifetime (a static array is
 * ideal). This is what makes the app a genuine single-file build: no
 * cacert.pem needs to ship alongside it. Call before the first connect. */
void net_set_ca_pem(const char *pem, unsigned long len);

/* If verification keeps failing in the field (expired bundle), the user
 * can opt out. Off by default; we warn loudly in the UI when enabled. */
void net_set_insecure(int allow_insecure);

/* Current insecure-mode state, so the UI/status line can show it. */
int  net_is_insecure(void);

/* Install a cancel predicate. fn is polled by the network thread while
 * it waits in select()/between BIO operations; a non-zero return aborts
 * the pending connect/handshake/read/write with NET_E_CANCELLED.
 * Pass fn == NULL (user ignored) to clear. The callback runs on the
 * network thread, so it must be cheap and thread-safe. */
void net_set_cancel_check(int (*fn)(void *), void *user);

/* Open a TLS connection to host:port, sending SNI=host. timeout_ms caps
 * the whole connect+handshake; 0 means the 30s default. On failure
 * returns NULL and sets *err. Certificate verification is REQUIRED and
 * includes notBefore/notAfter checks unless net_set_insecure(1). */
net_conn *net_connect_tcp(const char *host, int port, unsigned long timeout_ms, net_err *err);
net_conn *net_connect_tls(const char *host, int port,
                          unsigned long timeout_ms, net_err *err);

/* Blocking write of exactly n bytes (loops internally). Bounded by a
 * generous 2-minute deadline (dial-up friendly) and by the cancel
 * predicate. */
net_err net_write(net_conn *c, const void *buf, size_t n);
/* Same operation with a nonzero caller-supplied deadline in milliseconds. */
net_err net_write_deadline(net_conn *c, const void *buf, size_t n, unsigned long timeout_ms);

/* Read up to n bytes; *got receives the count (>0). Returns NET_E_CLOSED
 * when the peer has closed and no more data is available. timeout_ms
 * bounds this single read (0 = the 30s default). Returns
 * NET_E_TIMEOUT / NET_E_CANCELLED instead of spinning forever. */
net_err net_read(net_conn *c, void *buf, size_t n, size_t *got,
                 unsigned long timeout_ms);

/* deadline_ms is an ABSOLUTE deadline in compat_tick_ms() units, so a
 * streaming caller can compute "now + budget" once for a whole
 * response. 0 means "the 30s default from now".
 *
 * Returns the number of bytes read (> 0), 0 when the peer closed
 * cleanly, or -1 on timeout/cancel/error (net_last_detail() has the
 * reason). Kept as int because this is the frozen docs section 7
 * signature. */
int net_read_timeout(void *tls, char *buf, int len,
                     unsigned long deadline_ms);

/* Non-zero if the underlying socket/TLS session still looks usable for a
 * keep-alive reuse. Detects an orderly peer close without consuming
 * application data. */
int  net_is_alive(net_conn *c);
/* True only for an open connection with no pending input before the next request. */
int  net_is_idle(net_conn *c);

/* Diagnostic snapshot of the socket receive buffer in bytes, not the
 * advertised TCP receive window. Returns zero if unavailable. */
unsigned net_receive_buffer(net_conn *c);

#ifdef TB_NET_READ_TRACE
/* AutoDebug-only per-socket counters. No timings, data, addresses or payload. */
typedef struct { unsigned long selects, recvs, would_block; } net_read_calls;
void net_get_read_calls(const net_conn *c, net_read_calls *out);
#endif

/* Close and free the connection. Safe to call on NULL, and safe on a
 * connection whose handshake failed. The pointer is invalid afterwards. */
void net_close(net_conn *c);

/* Human-readable last error detail (e.g. mbedTLS code), for the UI.
 * Contains no key material. */
const char *net_last_detail(void);

#endif /* NET_H */
