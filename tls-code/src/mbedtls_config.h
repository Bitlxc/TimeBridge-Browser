/* mbedtls_config.h - trimmed mbedTLS configuration for Win9x.
 *
 * Goals:
 *  - TLS 1.2 client ONLY (what DeepSeek/OpenAI/etc. require; TLS 1.3 is
 *    optional and heavier, left off to keep the binary small and fast on
 *    old CPUs, but can be enabled if a provider mandates it).
 *  - Cipher suites modern servers actually negotiate: ECDHE key exchange
 *    with RSA/ECDSA auth and AES-GCM. Without these the handshake fails,
 *    which is the whole reason we ship our own TLS instead of SChannel.
 *  - No filesystem/threading features we don't use. In particular
 *    MBEDTLS_FS_IO is OFF: on Windows it pulls in FindFirstFileW/
 *    FindNextFileW through x509_crt_parse_path(), which Windows 95 does
 *    not export. The updatable cacert.pem bundle is read with plain
 *    fopen/fread in net.c and parsed from memory instead.
 *  - Self-contained PRNG (CTR_DRBG + entropy) since Win9x lacks a modern
 *    OS RNG.
 *
 * Point the build at this file via:
 *   -DMBEDTLS_CONFIG_FILE="<mbedtls_config.h>"
 */
#ifndef MBEDTLS_CONFIG_WIN9X_H
#define MBEDTLS_CONFIG_WIN9X_H

/* ---- platform ---- */
#define MBEDTLS_PLATFORM_C
#define MBEDTLS_PLATFORM_MEMORY            /* use our malloc/free */
#define MBEDTLS_HAVE_ASM                   /* allow inline asm where useful */
/* Win9x is little-endian x86; no special endianness defines needed. */

/* ---- time ----
 * MBEDTLS_HAVE_TIME_DATE is what makes x509_crt.c actually compare
 * notBefore/notAfter. Without it the whole validity check is compiled out
 * (x509_crt.c:2565-2574) and an expired certificate is accepted -- the bug
 * found in the review. Win9x msvcrt 4.0 does provide time()/localtime(), and
 * MBEDTLS_PLATFORM_C routes the calls through library/platform.c. */
#define MBEDTLS_HAVE_TIME
#define MBEDTLS_HAVE_TIME_DATE

/* ---- RNG / entropy (no OS RNG on Win9x) ---- */
#define MBEDTLS_ENTROPY_C
#define MBEDTLS_CTR_DRBG_C
/* mbedtls' default entropy sources include a timing-based fallback;
 * combined with our pid+tick personalization in net.c this is adequate
 * for a TLS client whose security rests on verifying the server cert. */
#define MBEDTLS_NO_PLATFORM_ENTROPY        /* don't expect /dev/urandom etc. */

/* ---- big numbers / public key ---- */
#define MBEDTLS_BIGNUM_C
#define MBEDTLS_OID_C
#define MBEDTLS_ASN1_PARSE_C
#define MBEDTLS_ASN1_WRITE_C
#define MBEDTLS_PK_C
#define MBEDTLS_PK_PARSE_C
#define MBEDTLS_RSA_C
#define MBEDTLS_PKCS1_V15
#define MBEDTLS_PKCS1_V21

/* ---- elliptic curve (ECDHE is mandatory for modern servers) ---- */
#define MBEDTLS_ECP_C
#define MBEDTLS_ECDH_C
#define MBEDTLS_ECDSA_C
#define MBEDTLS_ECP_DP_SECP256R1_ENABLED
#define MBEDTLS_ECP_DP_SECP384R1_ENABLED
#define MBEDTLS_ECP_DP_CURVE25519_ENABLED

/* ---- symmetric crypto ---- */
#define MBEDTLS_AES_C
#define MBEDTLS_GCM_C
#define MBEDTLS_CCM_C
#define MBEDTLS_CIPHER_C
#define MBEDTLS_CIPHER_MODE_CBC            /* fallback for older endpoints */

/* ---- hashes ---- */
#define MBEDTLS_MD_C
#define MBEDTLS_MD5_C                      /* needed by some cert chains */
#define MBEDTLS_SHA1_C                     /* legacy cert support */
#define MBEDTLS_SHA224_C
#define MBEDTLS_SHA256_C
#define MBEDTLS_SHA384_C
#define MBEDTLS_SHA512_C

/* ---- X.509 (verify server certs against the embedded CA bundle) ---- */
#define MBEDTLS_X509_USE_C
#define MBEDTLS_X509_CRT_PARSE_C
#define MBEDTLS_PEM_PARSE_C
#define MBEDTLS_BASE64_C
/* NO MBEDTLS_FS_IO on purpose: x509_crt_parse_file()/-path() would add
 * kernel32!FindFirstFileW/FindNextFileW imports, which do not exist on
 * Windows 95. net.c reads cacert.pem itself (fopen/fread) and calls
 * mbedtls_x509_crt_parse() on the buffer. */

/* Force mbedTLS' portable inet_pton (used only to recognise IP-literal
 * CN/SAN entries) instead of the platform one. With MinGW-w64 the
 * default _WIN32_WINNT is >= 0x0600, so x509_crt.c:2693 would include
 * <ws2tcpip.h> and call inet_pton(), adding a ws2_32!inet_pton import
 * that is absent on Win9x. This define selects the local implementation
 * (x509_crt.c:2723). Belt-and-braces: the mbedTLS objects should also be
 * compiled with -D_WIN32_WINNT=0x0400 -DWINVER=0x0400. */
#define MBEDTLS_TEST_SW_INET_PTON

/* ---- TLS core ---- */
#define MBEDTLS_SSL_TLS_C
#define MBEDTLS_SSL_CLI_C
#define MBEDTLS_SSL_PROTO_TLS1_2
#define MBEDTLS_SSL_SERVER_NAME_INDICATION /* SNI: required by virtual hosts */
#define MBEDTLS_SSL_ENCRYPT_THEN_MAC
#define MBEDTLS_SSL_EXTENDED_MASTER_SECRET
#define MBEDTLS_SSL_KEEP_PEER_CERTIFICATE
#define MBEDTLS_SSL_MAX_FRAGMENT_LENGTH

/* Key exchanges we want offered, in rough server-preference order.
 * Static-RSA (MBEDTLS_KEY_EXCHANGE_RSA_ENABLED) is deliberately NOT enabled:
 * it has no forward secrecy, and every current provider supports ECDHE. */
#define MBEDTLS_KEY_EXCHANGE_ECDHE_RSA_ENABLED
#define MBEDTLS_KEY_EXCHANGE_ECDHE_ECDSA_ENABLED

/* ---- error strings (so the UI can show real diagnostics) ---- */
#define MBEDTLS_ERROR_C
#define MBEDTLS_VERSION_C

/* ---- memory footprint tuning for old machines ----
 * Cap the incoming record buffer; chat payloads are modest. Keeps RAM
 * use low on 32-64MB machines. 16KB is the TLS max record anyway. */
#define MBEDTLS_SSL_IN_CONTENT_LEN   16384
#define MBEDTLS_SSL_OUT_CONTENT_LEN  16384

/* 注意：不要在本文件末尾 #undef 任何东西。这个配置是独立文件（不 include
 * mbedtls 的默认配置），没打开的功能本来就是关的；写在 include guard 之外的
 * #undef 在第二次 include 时会把已定义项撤掉，属于隐蔽的自伤。 */

#endif /* MBEDTLS_CONFIG_WIN9X_H */
