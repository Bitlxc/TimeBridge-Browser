/* Tiny signed UI probe for the same popup/worker used by the browser. It
 * runs one baked fixture, never a command or filename from the script. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <mmsystem.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "../win32/media_player.h"
#include "../demo/bmp_writer.h"

extern const unsigned char tb_media_colorbars[];
extern const uint32_t tb_media_colorbars_size;
extern const unsigned char tb_media_video_only[];
extern const uint32_t tb_media_video_only_size;
static const char marker[] __attribute__((used)) = "TBDEBUG 1";
#define PLAYER_CLASS "TimeBridgeLocalVideo"
#define CLIENT_W 640
#define CLIENT_H 398

static int script_ok(void)
{
    char line[32];
    FILE *f = fopen("test.tbs", "r");
    int ok;
    if (!f) return 0;
    ok = fgets(line, sizeof(line), f) && strlen(line) == sizeof(marker) &&
        !memcmp(line, marker, sizeof(marker)-1) && line[sizeof(marker)-1] == '\n' &&
        fgets(line, sizeof(line), f) && !strcmp(line, "EXIT\n") && fgetc(f) == EOF && !ferror(f);
    fclose(f);
    return ok;
}

static BOOL CALLBACK popup(HWND hwnd, LPARAM out)
{
    char name[48] = "";
    if (GetClassNameA(hwnd, name, sizeof(name)) && !strcmp(name, PLAYER_CLASS)) {
        *(HWND *)out = hwnd;
        return FALSE;
    }
    return TRUE;
}

static void pump(void)
{
    MSG msg;
    while (PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE)) {
        TranslateMessage(&msg);
        DispatchMessageA(&msg);
    }
}

static int wait_title(HWND player, const char *target)
{
    DWORD start = GetTickCount();
    char title[120] = "";
    do {
        pump();
        if (!GetWindowTextA(player, title, sizeof(title))) return 0;
        if (!strcmp(title, target)) return 1;
        Sleep(10);
    } while (GetTickCount()-start < 5000u);
    return 0;
}

static int screenshot(HWND hwnd, const char *path)
{
    BITMAPINFO info;
    HDC win = GetDC(hwnd), dc = NULL;
    HBITMAP dib = NULL;
    HGDIOBJ old = NULL;
    void *pixels = NULL;
    int ok = 0;
    if (!win) return 0;
    memset(&info, 0, sizeof(info));
    info.bmiHeader.biSize = sizeof(info.bmiHeader);
    info.bmiHeader.biWidth = CLIENT_W; info.bmiHeader.biHeight = -CLIENT_H;
    info.bmiHeader.biPlanes = 1; info.bmiHeader.biBitCount = 32;
    if ((dc = CreateCompatibleDC(win)) != NULL &&
        (dib = CreateDIBSection(win, &info, DIB_RGB_COLORS, &pixels, NULL, 0)) != NULL) {
        old = SelectObject(dc, dib);
        if (old && old != HGDI_ERROR && SendMessageA(hwnd, WM_PRINTCLIENT, (WPARAM)dc, PRF_CLIENT) && GdiFlush())
            ok = save_bmp_24(pixels, CLIENT_W, CLIENT_H, path) == 0;
    }
    if (old && old != HGDI_ERROR) SelectObject(dc, old);
    if (dib) DeleteObject(dib);
    if (dc) DeleteDC(dc);
    ReleaseDC(hwnd, win);
    return ok;
}

/* Win9x hardware enumeration is read-only and limited to AudioPCI. A Driver
 * value proves a binding was recorded, not that hardware is active. */
static void audio_pci(FILE *log)
{
    HKEY pci;
    unsigned found = 0;
    LONG rc = RegOpenKeyExA(HKEY_LOCAL_MACHINE, "Enum\\PCI", 0, KEY_READ, &pci);
    if (rc != ERROR_SUCCESS) {
        fprintf(log, "Legacy PCI enum unavailable (Win32 %ld)\n", rc);
        return;
    }
    for (DWORD i = 0; i < 512u; ++i) {
        char key[128];
        HKEY device;
        rc = RegEnumKeyA(pci, i, key, sizeof(key));
        if (rc == ERROR_NO_MORE_ITEMS) break;
        if (rc != ERROR_SUCCESS || _strnicmp(key, "VEN_1274&DEV_", sizeof("VEN_1274&DEV_")-1u)) continue;
        if (RegOpenKeyExA(pci, key, 0, KEY_READ, &device) != ERROR_SUCCESS) continue;
        ++found;
        /* Vendor/device ID only, not the PCI instance identifier. */
        fprintf(log, "AudioPCI key: %.17s\n", key);
        for (DWORD j = 0; j < 16u; ++j) {
            char part[128], driver[64];
            HKEY instance;
            DWORD size = sizeof(driver)-1u, type;
            rc = RegEnumKeyA(device, j, part, sizeof(part));
            if (rc == ERROR_NO_MORE_ITEMS) break;
            if (rc != ERROR_SUCCESS || RegOpenKeyExA(device, part, 0, KEY_READ, &instance) != ERROR_SUCCESS) continue;
            rc = RegQueryValueExA(instance, "Driver", NULL, &type, (LPBYTE)driver, &size);
            RegCloseKey(instance);
            if (rc == ERROR_SUCCESS && type == REG_SZ && size && driver[0]) {
                driver[size] = 0;
                fprintf(log, "AudioPCI driver binding: %s\n", driver);
            } else fputs("AudioPCI instance: no Driver binding\n", log);
        }
        RegCloseKey(device);
    }
    RegCloseKey(pci);
    if (!found) fputs("No AudioPCI entry in Win9x PCI enum\n", log);
}

int WINAPI WinMain(HINSTANCE instance, HINSTANCE prev, LPSTR cmd, int show)
{
    char path[MAX_PATH] = "";
    FILE *log = NULL, *sample = NULL, *result;
    HWND owner = NULL, player = NULL;
    DWORD start;
    int guest = 0, ok = 0, video_only;
    char value[16];
    const char *stage = "init";
    unsigned devices = waveOutGetNumDevs();
    (void)prev; (void)cmd; (void)show;
    if (GetPrivateProfileStringA("Debug", "auto_develop", "", value, sizeof(value), ".\\timebridge.ini") &&
        lstrcmpiA(value, "true") == 0) {
        guest = 1;
        if (!script_ok() || !(log = fopen("OUT/DEBUG.LOG", "w"))) return 1;
    } else log = stdout;
    fprintf(log, "waveOut devices=%u\n", devices);
    if (!devices) audio_pci(log);
    if (!GetTempFileNameA(".", "TBV", 0, path)) { path[0] = 0; goto done; }
    owner = CreateWindowExA(0, "STATIC", "TimeBridge video regression owner", WS_OVERLAPPEDWINDOW,
                            0, 0, 720, 480, NULL, NULL, instance, NULL);
    if (!owner) goto done;
    ShowWindow(owner, SW_SHOW);
    for (video_only = 0; video_only <= 1; ++video_only) {
        const unsigned char *data = video_only ? tb_media_video_only : tb_media_colorbars;
        uint32_t size = video_only ? tb_media_video_only_size : tb_media_colorbars_size;
        stage = video_only ? "write video-only fixture" : "write A/V fixture";
        if (!(sample = fopen(path, "wb"))) goto done;
        ok = fwrite(data, 1, size, sample) == size;
        if (fclose(sample)) ok = 0;
        if (!ok) goto done;
        ok = 0;
        stage = "open popup";
        if (!tb_player_open(owner, path)) goto done;
        EnumThreadWindows(GetCurrentThreadId(), popup, (LPARAM)&player);
        if (!player || IsWindowEnabled(owner)) goto done;
        if (devices || video_only) {
            stage = "playing";
            if (!wait_title(player, "TimeBridge - Playing local video")) goto done;
            SendMessageA(player, WM_KEYDOWN, VK_SPACE, 0);
            stage = "paused";
            if (!wait_title(player, "TimeBridge - Paused")) goto done;
        } else if (!wait_title(player, "TimeBridge - No waveOut audio device. Video was not started.")) goto done;
        fprintf(log, "%s popup reached %s\n", video_only ? "Video-only" : "A/V",
                devices || video_only ? "pause" : "no-device error");
        stage = "screenshot";
        if (guest) UpdateWindow(player);
        if (guest && !screenshot(player, video_only ? "OUT/002-2-videoonly.bmp" : "OUT/001-1-localvideo.bmp"))
            goto done;
        if (video_only) {
            SendMessageA(player, WM_KEYDOWN, VK_SPACE, 0);
            stage = "end of file";
            if (!wait_title(player, "TimeBridge - Playback finished")) goto done;
            fputs("Video-only resumed and reached EOF\n", log);
        }
        stage = "close popup";
        SendMessageA(player, WM_CLOSE, 0, 0);
        start = GetTickCount();
        while (IsWindow(player) && GetTickCount()-start < 5000u) { pump(); Sleep(10); }
        if (IsWindow(player) || !IsWindowEnabled(owner)) goto done;
        player = NULL;
        fputs("Player closed and restored owner enable state\n", log);
    }
    ok = 1;
done:
    if (!ok) {
        char title[120] = "";
        if (player) GetWindowTextA(player, title, sizeof(title));
        fprintf(log, "Stage %s failed, popup title %s\n", stage, title);
    }
    if (player && IsWindow(player)) SendMessageA(player, WM_CLOSE, 0, 0);
    if (owner && (!player || !IsWindow(player))) DestroyWindow(owner);
    if (path[0]) DeleteFileA(path);
    if (guest) {
        if (fclose(log)) ok = 0;
        if (!(result = fopen("OUT/RESULT.TXT", "w"))) return 1;
        if (fputs(ok ? "status=ok\n" : "status=failed\n", result) == EOF) ok = 0;
        if (fclose(result)) ok = 0;
    }
    return ok ? 0 : 1;
}
