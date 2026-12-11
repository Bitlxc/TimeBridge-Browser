/* Win98 path: bypass the modern MinGW-w64 CRT startup. No constructors,
 * argc/argv, TLS setup or C++ runtime are used by the reading demo. */
#define WIN32_LEAN_AND_MEAN
#define WINVER 0x0400
#define _WIN32_WINNT 0x0400
#include <windows.h>
#include <stddef.h>

int WINAPI WinMain(HINSTANCE instance, HINSTANCE previous,
                   LPSTR command_line, int show_command);

#ifdef TB_WIN98_DIAGNOSTIC
static char g_log_path[MAX_PATH];

void tb_win98_trace(const char *stage)
{
    HANDLE file;
    DWORD written;
    DWORD n = 0;
    if (!g_log_path[0]) {
        DWORD length = GetModuleFileNameA(NULL, g_log_path, MAX_PATH);
        DWORD i;
        if (!length || length >= MAX_PATH - 19) {
            g_log_path[0] = 0;
            return;
        }
        for (i = length; i && g_log_path[i - 1] != '\\' &&
             g_log_path[i - 1] != '/'; --i) {}
        g_log_path[i] = 0;
        {
            const char *name = "tb_startup.log";
            DWORD j = 0;
            while (name[j]) { g_log_path[i + j] = name[j]; ++j; }
            g_log_path[i + j] = 0;
        }
    }
    file = CreateFileA(g_log_path, GENERIC_WRITE, FILE_SHARE_READ, NULL,
                       OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (file == INVALID_HANDLE_VALUE) return;
    SetFilePointer(file, 0, NULL, FILE_END);
    while (stage[n]) ++n;
    WriteFile(file, stage, n, &written, NULL);
    WriteFile(file, "\r\n", 2, &written, NULL);
    CloseHandle(file);
}

void tb_win98_failure(const char *stage, DWORD error)
{
    static const char hex[] = "0123456789ABCDEF";
    char text[128];
    const char *prefix = "TimeBridge failed: ";
    const char *suffix = "\r\nWin32 error: 0x";
    unsigned int i = 0;
    unsigned int j;
    for (j = 0; prefix[j] && i < 70; ++j) text[i++] = prefix[j];
    for (j = 0; stage[j] && i < 70; ++j) text[i++] = stage[j];
    for (j = 0; suffix[j]; ++j) text[i++] = suffix[j];
    for (j = 0; j < 8; ++j) text[i++] = hex[(error >> (28 - 4 * j)) & 15];
    text[i] = 0;
    tb_win98_trace(stage);
    MessageBoxA(NULL, text, "TimeBridge Win98 diagnosis", MB_OK | MB_ICONERROR);
}
#endif

void WinMainCRTStartup(void)
{
    int status;
#ifdef TB_WIN98_DIAGNOSTIC
    tb_win98_trace("entry");
#endif
    status = WinMain(GetModuleHandleA(NULL), NULL, NULL, SW_SHOW);
#ifdef TB_WIN98_DIAGNOSTIC
    tb_win98_trace("exit");
#endif
    ExitProcess((UINT)status);
}
