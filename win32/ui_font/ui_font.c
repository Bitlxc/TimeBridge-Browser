/* SPDX-License-Identifier: GPL-3.0-only
 * From TimeBridge-AI, adapted for TimeBridge Browser. See README.md.
 */
/* Register the bundled TrueType font via Win9x ANSI GDI.
 * Keep the private on-disk copy until all UI font handles are released. */
#include <windows.h>
#include <string.h>

#include "resource.h"
#include "ui_font.h"

static char g_path[MAX_PATH];
static char g_face[LF_FACESIZE];
static int  g_registered = 0;

/* Family names to probe for, most likely first.  The open fonts are listed
 * before the system faces so a build that embeds one of them does not quietly
 * fall back to a font that merely happens to be installed on the build
 * machine; on Win9x none of these exist, so the embedded one wins. */
static const char *const CANDIDATES[] = {
    "TimeBridge Reader",
    "Noto Sans SC",
    "Noto Sans CJK SC",
    "Source Han Sans SC",
    "Source Han Sans CN",
    "WenQuanYi Micro Hei",
    "WenQuanYi Zen Hei",
    "Microsoft YaHei UI",
    "Microsoft YaHei",
    "DengXian",
    "SimHei"
};

static int face_is_available(const char *face)
{
    HDC dc;
    HFONT f;
    HGDIOBJ old;
    char got[LF_FACESIZE];

    dc = GetDC(NULL);
    if (!dc)
        return 0;
    f = CreateFontA(-14, 0, 0, 0, FW_NORMAL, 0, 0, 0, GB2312_CHARSET,
                    OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, DEFAULT_QUALITY,
                    DEFAULT_PITCH | FF_DONTCARE, face);
    if (!f) {
        ReleaseDC(NULL, dc);
        return 0;
    }
    old = SelectObject(dc, f);
    got[0] = '\0';
    GetTextFaceA(dc, (int)sizeof(got), got);
    SelectObject(dc, old);
    DeleteObject(f);
    ReleaseDC(NULL, dc);
    return got[0] && _stricmp(got, face) == 0;
}

/* Give each instance a unique font file and delete only its own copy. */
static int write_copy_in(const char *dir, const unsigned char *data, DWORD len)
{
    char path[MAX_PATH];
    size_t prefix;
    HANDLE file;
    DWORD wrote = 0;
    int ok;
    if (!GetTempFileNameA(dir, "tbb", 0, path)) {
        return 0;
    }
    prefix = strlen(path);
    if (prefix + sizeof(".ttf") > sizeof(g_path)) {
        DeleteFileA(path);
        return 0;
    }
    memcpy(g_path, path, prefix);
    memcpy(g_path + prefix, ".ttf", sizeof(".ttf"));
    file = CreateFileA(g_path, GENERIC_WRITE, 0, NULL, CREATE_NEW,
                       FILE_ATTRIBUTE_TEMPORARY, NULL);
    DeleteFileA(path);
    if (file == INVALID_HANDLE_VALUE) {
        g_path[0] = '\0';
        return 0;
    }
    ok = WriteFile(file, data, len, &wrote, NULL) && wrote == len;
    CloseHandle(file);
    if (!ok) {
        DeleteFileA(g_path);
        g_path[0] = '\0';
    }
    return ok;
}

/* The font has to exist as a file: Win9x has no AddFontMemResourceEx.  %TEMP%
 * is the natural place, but it can be missing or read-only, so fall back to
 * the directory the executable lives in. */
static int write_temp_copy(const unsigned char *data, unsigned long len)
{
    char dir[MAX_PATH];
    char exe[MAX_PATH];
    DWORD n;

    n = GetTempPathA((DWORD)sizeof(dir), dir);
    if (n > 0 && n < (DWORD)sizeof(dir) && write_copy_in(dir, data, len))
        return 1;
    n = GetModuleFileNameA(NULL, exe, (DWORD)sizeof(exe));
    if (n > 0 && n < (DWORD)sizeof(exe)) {
        char *slash = strrchr(exe, '\\');
        if (slash) {
            *slash = '\0';
            if (write_copy_in(exe, data, len))
                return 1;
        }
    }
    if (write_copy_in(".", data, len))
        return 1;
    return 0;
}

int ui_font_embed_init(void)
{
    HRSRC res;
    HGLOBAL glob;
    const unsigned char *blob;
    DWORD len;
    int i;

    if (g_face[0])
        return 1;
    res = FindResourceA(NULL, MAKEINTRESOURCEA(IDR_UI_FONT), RT_RCDATA);
    if (!res) {
        return 0;
    }
    len = SizeofResource(NULL, res);
    if (len == 0)
        return 0;
    glob = LoadResource(NULL, res);
    if (!glob)
        return 0;
    blob = (const unsigned char *)LockResource(glob);
    if (!blob)
        return 0;
    if (!write_temp_copy(blob, (unsigned long)len)) {
        return 0;
    }
    if (AddFontResourceA(g_path) <= 0) {
        DeleteFileA(g_path);
        g_path[0] = '\0';
        return 0;
    }
    g_registered = 1;
    for (i = 0; i < (int)(sizeof(CANDIDATES) / sizeof(CANDIDATES[0])); i++) {
        if (face_is_available(CANDIDATES[i])) {
            lstrcpynA(g_face, CANDIDATES[i], (int)sizeof(g_face));
            return 1;
        }
    }
    /* Registered under a name we did not guess: keep using a system face, but
     * still clean the temp file up on shutdown. */
    return 0;
}

const char *ui_font_face(void)
{
    return g_face[0] ? g_face : NULL;
}

void ui_font_embed_shutdown(void)
{
    if (!g_registered)
        return;
    RemoveFontResourceA(g_path);
    g_registered = 0;
    if (g_path[0])
        DeleteFileA(g_path);
    g_path[0] = '\0';
    g_face[0] = '\0';
}
