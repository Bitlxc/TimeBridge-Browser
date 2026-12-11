TimeBridge-AI 的 TLS 相关代码
==============================

这个包里是项目里**真正参与 TLS** 的全部代码，可以直接读、也可以当模板拿去用。

目录
  mbedtls/include/         mbedTLS 公共头（编译时 -I 指向这里）
  mbedtls/library/         mbedTLS 实现（109 个 .c，本项目的构建会全部编进去）
  mbedtls/LICENSE          许可证原文（Apache-2.0 OR GPL-2.0）
  src/net.c                ★ 本项目的 TLS/传输层（约 1300 行，重点看这个）
  src/net.h                对外接口：net_connect_tls / net_read / net_write ...
  src/mbedtls_config.h     ★ 本项目的 mbedTLS 构建配置（关掉了什么、为什么）
  src/cacert_data.h        生成文件：内嵌 CA 包（由 cacert.pem 转成的 C 数组）
  tools/embed_ca.py        生成 cacert_data.h 的脚本
  cacert.pem               运行时可信 CA（放 exe 同目录会额外追加信任）
  VERSION.txt              子模块 commit、TLS 版本、构建方式

为什么不是 WinInet
  Win95/98 自带的 WinInet 只到 SSL 3.0 / TLS 1.0，很多站点已经拒绝。
  所以这里把 mbedTLS 编进 EXE，自己建 TCP 连接、自己做 TLS 握手和证书校验，
  不依赖系统的 schannel、不需要装 IE 更新——代价是 EXE 大了约 400KB。

TLS 在项目里的调用链
  ui.c → worker.c（后台线程）→ agent.c（拼 JSON/解析 SSE）
       → http.c（HTTP 报文）→ net.c（socket + TLS）→ mbedTLS
  net.c 对外只有这几个函数：
      net_conn *net_connect_tls(host, port, timeout_ms, &err)
      net_err   net_write(conn, buf, len)
      net_err   net_read(conn, buf, cap, &got, deadline_ms)
      void      net_close(conn)
      const char *net_last_detail()      // 人话版的失败原因，给状态栏用

src/net.c 里值得看的几处
  1. TLS 1.2 锁死：ssl_conf_min/max_version = MBEDTLS_SSL_VERSION_TLS1_2
  2. 默认不省事：MBEDTLS_SSL_VERIFY_REQUIRED + 证书链 + SHA-256 指纹校验 + SNI
     （一旦校验失败，错误信息会区分 "expired" / "hostname mismatch" / "chain"）
  3. 不静态导入 ws2_32：LoadLibraryA("ws2_32.dll") 失败再退 wsock32.dll，
     GetProcAddress 取符号；FD_ISSET 自己实现，避开 ws2_32!__WSAFDIsSet 导入
  4. 非阻塞 + select 200ms 分片 + 绝对 deadline：读默认 30s、写 120s，
     每片之间问一次"用户是否按了停止"，所以取消是 0ms 生效而不是等超时
  5. 熵：CryptGenRandom 注册成唯一 STRONG 源；GetTickCount 那一套降为 WEAK，
     拿不到强熵时返回 NET_E_WEAK_ENTROPY 而不是偷偷用弱随机数
  6. CA：先 mbedtls_x509_crt_parse 内嵌包，再 fopen 读同目录 cacert.pem 追加
     （不用 MBEDTLS_FS_IO，避免把 mbedtls 的文件系统遍历代码拖进来）
  7. 连接阶段用 mbedtls_ssl_session_reset + 自定义 BIO，读写全部走上面第 4 条的
     分片循环，保证 UI 线程永远不阻塞

src/mbedtls_config.h 做了什么取舍
  - 只留 TLS 1.2 与客户端所需模块（不编 TLS 1.3、不编 server、不编 DTLS）
  - MBEDTLS_HAVE_TIME + MBEDTLS_HAVE_TIME_DATE：证书有效期必须能判
  - 去掉 MBEDTLS_FS_IO（那是 mbedtls_x509_crt_parse_path 用的，会带进
    FindFirstFileW，Win9x 的 kernel32 没有这个导出，EXE 直接起不来）
  - MBEDTLS_TEST_SW_INET_PTON：让 mbedTLS 用自带 inet_pton 实现
  - 关掉 MBEDTLS_DEBUG_C / DES / CHACHA20 / DHM / PADLOCK 等用不到的模块
  - 关掉静态 RSA 密钥交换（没有前向保密，且现代服务端基本不支持）

自己编一遍
  mbedtls 放回项目的 third_party/mbedtls（或直接把 mbedtls/ 加到 -I 和源码列表），
  编译命令大致是：
    gcc -m32 -std=c99 -Os -I mbedtls/include -DMBEDTLS_CONFIG_FILE='"src/mbedtls_config.h"' \
        -c mbedtls/library/*.c src/net.c
  注意 Windows 上别用 -DMBEDTLS_CONFIG_FILE 的引号写法去喂 MinGW（cmd 与 sh 的
  引号规则不同），本项目是把配置头复制成 include/mbedtls/mbedtls_config.h 来解决的。

许可证
  mbedTLS：Apache-2.0 OR GPL-2.0（见 mbedtls/LICENSE）
  本项目：GPL-3.0
  CA 数据：Mozilla Public License 2.0（来自 curl 的 CA 包）
  三者可以一起用：GPL-3.0 与 Apache-2.0 兼容，MPL-2.0 是文件级 copyleft。
