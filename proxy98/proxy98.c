#define WIN32_LEAN_AND_MEAN
#define WINVER 0x0400
#define _WIN32_WINNT 0x0400
#include <windows.h>
#include <winsock.h>

#define CONNECTION_LIMIT 24
#define BUFFER_SIZE 4096
#define CONNECT_MS 8000u
#define IDLE_MS 300000u
#define SHUTDOWN_SEND 1
#define WM_SOCKET_READY (WM_USER + 1)
#define WM_PUMP_PROXY (WM_USER + 2)

struct lane {
    char data[BUFFER_SIZE];
    int offset, length, eof, finished;
};

struct connection {
    SOCKET client, server;
    struct lane upload, download;
    DWORD activity;
    int used, connecting;
};

static SOCKET listener = INVALID_SOCKET;
static struct sockaddr_in upstream;
static struct connection connections[CONNECTION_LIMIT];
static unsigned long active, connected, failures;
static int last_wsa_error, pump_posted;
static HWND status_text;

static void close_connection(struct connection *pair)
{
    closesocket(pair->client);
    if (pair->server != INVALID_SOCKET)
        closesocket(pair->server);
    pair->used = 0;
    --active;
}

static void upstream_failure(struct connection *pair, int code)
{
    ++failures;
    last_wsa_error = code;
    close_connection(pair);
}

static void accept_client(HWND window, DWORD now)
{
    SOCKET client = accept(listener, NULL, NULL);
    struct connection *pair;
    int i;
    if (client == INVALID_SOCKET)
        return;
    for (i = 0; i < CONNECTION_LIMIT && connections[i].used; ++i) {}
    if (i == CONNECTION_LIMIT) {
        closesocket(client);
        return;
    }
    pair = &connections[i];
    pair->client = client;
    pair->server = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    pair->upload.offset = pair->upload.length = pair->upload.eof = pair->upload.finished = 0;
    pair->download.offset = pair->download.length = pair->download.eof = pair->download.finished = 0;
    pair->activity = now;
    pair->used = 1;
    pair->connecting = 1;
    ++active;
    if (pair->server == INVALID_SOCKET ||
        WSAAsyncSelect(pair->client, window, WM_SOCKET_READY, FD_READ | FD_WRITE | FD_CLOSE) ||
        WSAAsyncSelect(pair->server, window, WM_SOCKET_READY, FD_CONNECT | FD_READ | FD_WRITE | FD_CLOSE)) {
        upstream_failure(pair, WSAGetLastError());
        return;
    }
    if (connect(pair->server, (struct sockaddr *)&upstream, sizeof(upstream)) == 0) {
        pair->connecting = 0;
        ++connected;
    } else {
        int code = WSAGetLastError();
        if (code != WSAEWOULDBLOCK)
            upstream_failure(pair, code);
    }
}

static void watch_lane(struct lane *lane, SOCKET from, SOCKET to,
                       fd_set *reads, fd_set *writes)
{
    if (lane->length) {
        FD_SET(to, writes);
    } else if (!lane->eof) {
        FD_SET(from, reads);
    } else if (!lane->finished) {
        shutdown(to, SHUTDOWN_SEND);
        lane->finished = 1;
    }
}

/* Return 1 for progress, 0 when waiting, and -1 on a terminal socket error. */
static int transfer(struct lane *lane, SOCKET from, SOCKET to,
                    fd_set *reads, fd_set *writes)
{
    int count;
    if (lane->length && FD_ISSET(to, writes)) {
        count = send(to, lane->data + lane->offset, lane->length, 0);
        if (count <= 0)
            return count == SOCKET_ERROR && WSAGetLastError() == WSAEWOULDBLOCK ? 0 : -1;
        lane->offset += count;
        lane->length -= count;
        return 1;
    }
    if (!lane->eof && FD_ISSET(from, reads)) {
        count = recv(from, lane->data, sizeof(lane->data), 0);
        if (count == SOCKET_ERROR)
            return WSAGetLastError() == WSAEWOULDBLOCK ? 0 : -1;
        lane->offset = 0;
        lane->length = count;
        lane->eof = count == 0;
        return 1;
    }
    return 0;
}

static int pump_once(HWND window)
{
    fd_set reads, writes, errors;
    struct timeval immediate = {0, 0};
    DWORD now = GetTickCount();
    int i, progress = 0;
    FD_ZERO(&reads);
    FD_ZERO(&writes);
    FD_ZERO(&errors);
    FD_SET(listener, &reads);
    for (i = 0; i < CONNECTION_LIMIT; ++i) {
        struct connection *pair = &connections[i];
        if (!pair->used)
            continue;
        if (pair->connecting) {
            if (now - pair->activity >= CONNECT_MS) {
                upstream_failure(pair, WSAETIMEDOUT);
            } else {
                FD_SET(pair->server, &writes);
                FD_SET(pair->server, &errors);
            }
            continue;
        }
        if (now - pair->activity >= IDLE_MS) {
            close_connection(pair);
            continue;
        }
        watch_lane(&pair->upload, pair->client, pair->server, &reads, &writes);
        watch_lane(&pair->download, pair->server, pair->client, &reads, &writes);
        if (pair->upload.finished && pair->download.finished)
            close_connection(pair);
    }
    if (select(0, &reads, &writes, &errors, &immediate) <= 0)
        return 0;
    for (i = 0; i < CONNECTION_LIMIT; ++i) {
        struct connection *pair = &connections[i];
        int upload, download;
        if (!pair->used)
            continue;
        if (pair->connecting) {
            int code = 0, length = sizeof(code);
            int failed = FD_ISSET(pair->server, &errors);
            if (!failed && !FD_ISSET(pair->server, &writes))
                continue;
            if (getsockopt(pair->server, SOL_SOCKET, SO_ERROR, (char *)&code, &length))
                code = WSAGetLastError();
            if (code || failed) {
                upstream_failure(pair, code ? code : WSAECONNREFUSED);
            } else {
                pair->connecting = 0;
                pair->activity = now;
                ++connected;
            }
            progress = 1;
            continue;
        }
        upload = transfer(&pair->upload, pair->client, pair->server, &reads, &writes);
        download = transfer(&pair->download, pair->server, pair->client, &reads, &writes);
        if (upload < 0 || download < 0) {
            close_connection(pair);
        } else if (upload || download) {
            pair->activity = now;
            progress = 1;
        }
    }
    if (FD_ISSET(listener, &reads)) {
        accept_client(window, now);
        progress = 1;
    }
    return progress;
}

static void schedule_pump(HWND window)
{
    if (!pump_posted)
        pump_posted = PostMessageA(window, WM_PUMP_PROXY, 0, 0);
}

static LRESULT CALLBACK window_proc(HWND window, UINT message, WPARAM wparam, LPARAM lparam)
{
    if (message == WM_SOCKET_READY) {
        /* Notifications can outlive their sockets. Check current readiness in the pump. */
        schedule_pump(window);
        return 0;
    }
    if (message == WM_PUMP_PROXY) {
        int pass;
        pump_posted = 0;
        for (pass = 0; pass < 8 && pump_once(window); ++pass) {}
        if (pass == 8)
            schedule_pump(window);
        return 0;
    }
    if (message == WM_TIMER) {
        char text[128];
        schedule_pump(window);
        wsprintfA(text, "Active: %lu   Connected: %lu\r\nUpstream failures: %lu   Last WSA error: %d",
                  active, connected, failures, last_wsa_error);
        SetWindowTextA(status_text, text);
        return 0;
    }
    if (message == WM_DESTROY) {
        int i;
        KillTimer(window, 1);
        if (listener != INVALID_SOCKET) {
            closesocket(listener);
            listener = INVALID_SOCKET;
        }
        for (i = 0; i < CONNECTION_LIMIT; ++i) {
            if (connections[i].used)
                close_connection(&connections[i]);
        }
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcA(window, message, wparam, lparam);
}

static int error(const char *message)
{
    MessageBoxA(NULL, message, "Proxy98", MB_OK | MB_ICONERROR);
    return 1;
}

int WINAPI WinMain(HINSTANCE instance, HINSTANCE previous, LPSTR cmd, int show)
{
    char path[MAX_PATH], host[32], description[160];
    DWORD length = GetModuleFileNameA(NULL, path, MAX_PATH);
    UINT local_port, remote_port;
    struct sockaddr_in local = {0};
    WNDCLASSA wc = {0};
    WSADATA wsa;
    HWND window;
    MSG message;
    (void)previous;
    (void)cmd;
    if (!length || length >= MAX_PATH)
        return error("Cannot locate Proxy98.ini.");
    while (length && path[length - 1] != '\\')
        --length;
    if (length + sizeof("Proxy98.ini") > MAX_PATH)
        return error("Proxy98.ini path is too long.");
    lstrcpyA(path + length, "Proxy98.ini");
    GetPrivateProfileStringA("Proxy", "Host", "", host, sizeof(host), path);
    local_port = GetPrivateProfileIntA("Proxy", "LocalPort", 7890, path);
    remote_port = GetPrivateProfileIntA("Proxy", "HostPort", 17890, path);
    if (WSAStartup(MAKEWORD(1, 1), &wsa))
        return error("Cannot initialize Winsock 1.1.");
    upstream.sin_family = AF_INET;
    upstream.sin_addr.s_addr = inet_addr(host);
    if (!local_port || local_port > 65535 || !remote_port || remote_port > 65535 ||
        upstream.sin_addr.s_addr == INADDR_NONE || upstream.sin_addr.s_addr == INADDR_ANY ||
        (upstream.sin_addr.s_addr == inet_addr("127.0.0.1") && local_port == remote_port))
        return error("Set the modern PC's IPv4 address in Proxy98.ini (or copy the INI generated by Start-Host.cmd).");
    upstream.sin_port = htons((u_short)remote_port);

    local.sin_family = AF_INET;
    local.sin_addr.s_addr = inet_addr("127.0.0.1");
    local.sin_port = htons((u_short)local_port);
    listener = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (listener == INVALID_SOCKET ||
        bind(listener, (struct sockaddr *)&local, sizeof(local)) == SOCKET_ERROR ||
        listen(listener, SOMAXCONN) == SOCKET_ERROR)
        return error("Cannot listen on the local port. Close the other instance or change LocalPort in Proxy98.ini.");

    wc.lpfnWndProc = window_proc;
    wc.hInstance = instance;
    wc.hCursor = LoadCursorA(NULL, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
    wc.lpszClassName = "Proxy98Main";
    if (!RegisterClassA(&wc))
        return error("Cannot register the Proxy98 window.");
    window = CreateWindowA(wc.lpszClassName, "Proxy98 0.2", WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX,
                           CW_USEDEFAULT, CW_USEDEFAULT, 390, 165, NULL, NULL, instance, NULL);
    if (!window)
        return error("Cannot open the Proxy98 window.");
    wsprintfA(description, "HTTP / SOCKS5: 127.0.0.1:%u\r\nUpstream: %s:%u", local_port, host, remote_port);
    CreateWindowA("STATIC", description, WS_CHILD | WS_VISIBLE,
                  12, 12, 350, 47, window, NULL, instance, NULL);
    status_text = CreateWindowA("STATIC", "Waiting for connections...", WS_CHILD | WS_VISIBLE,
                                12, 68, 350, 44, window, NULL, instance, NULL);
    if (WSAAsyncSelect(listener, window, WM_SOCKET_READY, FD_ACCEPT)) {
        char failure[96];
        wsprintfA(failure, "Cannot enable listener notifications. Winsock error %d.", WSAGetLastError());
        DestroyWindow(window);
        WSACleanup();
        return error(failure);
    }
    if (!SetTimer(window, 1, 250, NULL)) {
        DestroyWindow(window);
        WSACleanup();
        return error("Cannot start the proxy timer.");
    }
    ShowWindow(window, show);
    while (GetMessageA(&message, NULL, 0, 0) > 0) {
        TranslateMessage(&message);
        DispatchMessageA(&message);
    }
    WSACleanup();
    return 0;
}
