#define WIN32_LEAN_AND_MEAN
#include "../win32/wave_audio.h"
#include <stdio.h>
#include <string.h>

#define PCM_RATE 44100u
#define PCM_FRAMES (109u * TB_WAVE_FRAMES)
#define REQUIRE(expr) do { if (!(expr)) { \
    fprintf(log, "waveOut line %u: %s\n", (unsigned)__LINE__, #expr); \
    return 0; \
} } while (0)
#define WAVE_OK(call) do { MMRESULT mm = (call); if (mm != MMSYSERR_NOERROR) { \
    fprintf(log, "waveOut line %u: %s => %u\n", (unsigned)__LINE__, #call, (unsigned)mm); \
    return 0; \
} } while (0)

extern const uint8_t tb_media_colorbars_pcm[];
extern const uint32_t tb_media_colorbars_pcm_size;
static TbWaveAudio player;

static int clock_cases(FILE *log)
{
    TbWaveClock t = {0};
    REQUIRE(tb_wave_clock_update(&t, TIME_SAMPLES, 0xfffffff0u, PCM_RATE, 4,
                                UINT64_C(0x100000040)));
    REQUIRE(tb_wave_clock_update(&t, TIME_SAMPLES, 0x20, PCM_RATE, 4,
                                UINT64_C(0x100000040)));
    REQUIRE(t.frames == UINT64_C(0x100000020));
    REQUIRE(!tb_wave_clock_update(&t, TIME_SAMPLES, 0x1f, PCM_RATE, 4,
                                  UINT64_C(0x100000040)));
    REQUIRE(!tb_wave_clock_update(&t, TIME_BYTES, 0x25, PCM_RATE, 4,
                                  UINT64_C(0x100000040)));
    REQUIRE(t.last == 0x20 && t.frames == UINT64_C(0x100000020));
    memset(&t, 0, sizeof(t));
    REQUIRE(!tb_wave_clock_update(&t, TIME_SMPTE, 0, PCM_RATE, 4, 0) && !t.type);
    REQUIRE(tb_wave_clock_update(&t, TIME_BYTES, 0xffffffffu, PCM_RATE, 4,
                                UINT64_C(0x40000004)));
    REQUIRE(tb_wave_clock_update(&t, TIME_BYTES, 5, PCM_RATE, 4,
                                UINT64_C(0x40000004)));
    REQUIRE(t.frames == UINT64_C(0x40000001));
    memset(&t, 0, sizeof(t));
    REQUIRE(tb_wave_clock_update(&t, TIME_MS, 603, PCM_RATE, 4, 26565) &&
            t.frames == 26565);
    REQUIRE(!tb_wave_clock_update(&t, TIME_MS, 605, PCM_RATE, 4, 26565));
    REQUIRE(tb_wave_clock_update(&t, TIME_MS, 0xfffffff0u, 8000, 2,
                                UINT64_C(0x800000040)));
    REQUIRE(tb_wave_clock_update(&t, TIME_MS, 5, 8000, 2,
                                UINT64_C(0x800000040)) && t.frames == UINT64_C(0x800000028));
    fputs("Clock models: sample/byte/millisecond conversion, wrap and rejection passed\n", log);
    return 1;
}

static int queue_pcm(unsigned *offset, FILE *log)
{
    while (*offset < PCM_FRAMES) {
        unsigned frames = PCM_FRAMES - *offset;
        int16_t *pcm = tb_wave_acquire(&player);
        if (!pcm) break;
        /* Two deliberately partial headers; total stays exactly the fixture. */
        if (frames > TB_WAVE_FRAMES) frames = *offset ? TB_WAVE_FRAMES : 370u;
        memcpy(pcm, tb_media_colorbars_pcm + *offset * 4u, frames * 4u);
        WAVE_OK(tb_wave_commit(&player, frames));
        *offset += frames;
    }
    return 1;
}

static void registry_text(HKEY key, const char *name, char *out, DWORD capacity)
{
    DWORD type = 0, size = capacity;
    if (RegQueryValueExA(key, name, NULL, &type, (BYTE *)out, &size) != ERROR_SUCCESS ||
        type != REG_SZ || !size || size > capacity) out[0] = 0;
    out[capacity - 1] = 0;
}

static void win98_pci_audio(FILE *log)
{
    HKEY pci;
    LONG status = RegOpenKeyExA(HKEY_LOCAL_MACHINE, "Enum\\PCI", 0, KEY_READ, &pci);
    unsigned matches = 0;
    fprintf(log, "Win9x PCI registry status=%ld\n", (long)status);
    if (status != ERROR_SUCCESS) return;
    for (DWORD i = 0; i < 256; ++i) {
        char device[128];
        HKEY model;
        status = RegEnumKeyA(pci, i, device, sizeof(device));
        if (status == ERROR_NO_MORE_ITEMS) break;
        if (status != ERROR_SUCCESS || _strnicmp(device, "VEN_1274&DEV_", 13) != 0 ||
            RegOpenKeyExA(pci, device, 0, KEY_READ, &model) != ERROR_SUCCESS) continue;
        ++matches;
        for (DWORD j = 0; j < 16; ++j) {
            char slot[128], kind[48], driver[64];
            HKEY entry;
            DWORD flags = 0, type = 0, size = sizeof(flags);
            status = RegEnumKeyA(model, j, slot, sizeof(slot));
            if (status == ERROR_NO_MORE_ITEMS) break;
            if (status != ERROR_SUCCESS ||
                RegOpenKeyExA(model, slot, 0, KEY_READ, &entry) != ERROR_SUCCESS) continue;
            registry_text(entry, "Class", kind, sizeof(kind));
            registry_text(entry, "Driver", driver, sizeof(driver));
            status = RegQueryValueExA(entry, "ConfigFlags", NULL, &type, (BYTE *)&flags, &size);
            fprintf(log, "Win9x PCI %s class=%s driver=%s ", device,
                    *kind ? kind : "(none)", *driver ? driver : "(none)");
            if (status == ERROR_SUCCESS && type == REG_DWORD && size == sizeof(flags))
                fprintf(log, "config_flags=0x%08lx\n", (unsigned long)flags);
            else fputs("config_flags=unavailable\n", log);
            RegCloseKey(entry);
        }
        RegCloseKey(model);
    }
    RegCloseKey(pci);
    fprintf(log, "Win9x Ensoniq PCI model keys=%u\n", matches);
}

static int device_cases(FILE *log)
{
    uint64_t frames = 0, last = 0, paused_at, final;
    unsigned offset = 0, i, pause_count = 0, underruns = 0;
    DWORD begin, pause_elapsed, elapsed, position_type;
    int16_t *pcm;
    REQUIRE(tb_media_colorbars_pcm_size == PCM_FRAMES * 4u);
    fprintf(log, "waveOut output devices=%u\n", (unsigned)waveOutGetNumDevs());
    if (GetVersion() & 0x80000000UL) win98_pci_audio(log);
    {
        WAVEFORMATEX format = {WAVE_FORMAT_PCM, 2, PCM_RATE, PCM_RATE * 4u, 4, 16, 0};
        MMRESULT mm = waveOutOpen(NULL, WAVE_MAPPER, &format, 0, 0, WAVE_FORMAT_QUERY);
        fprintf(log, "waveOut mapper 44100 Hz stereo PCM16 query=%u\n", (unsigned)mm);
    }
    WAVE_OK(tb_wave_open(&player, PCM_RATE, 2));
    REQUIRE(player.prepared == TB_WAVE_SLOTS);
    pcm = tb_wave_acquire(&player);
    REQUIRE(pcm && !tb_wave_acquire(&player));
    REQUIRE(tb_wave_commit(&player, TB_WAVE_FRAMES + 1u) == MMSYSERR_INVALPARAM);
    WAVE_OK(tb_wave_commit(&player, 0));
    REQUIRE(queue_pcm(&offset, log));
    REQUIRE(offset == 370u + 3u * TB_WAVE_FRAMES &&
            tb_wave_pending(&player) == TB_WAVE_SLOTS && !tb_wave_acquire(&player));
    Sleep(80);
    WAVE_OK(tb_wave_position(&player, &frames));
    REQUIRE(!frames && tb_wave_pending(&player) == TB_WAVE_SLOTS);
    WAVE_OK(tb_wave_set_paused(&player, 0));
    begin = GetTickCount();
    while (1) {
        WAVE_OK(tb_wave_position(&player, &frames));
        REQUIRE(frames >= last && frames <= offset);
        if (offset < PCM_FRAMES && !tb_wave_pending(&player)) ++underruns;
        REQUIRE(queue_pcm(&offset, log));
        if (!pause_count && frames >= PCM_RATE / 3u && frames < PCM_RATE) {
            DWORD pause_start;
            WAVE_OK(tb_wave_set_paused(&player, 1));
            WAVE_OK(tb_wave_position(&player, &paused_at));
            REQUIRE(paused_at >= frames && paused_at <= offset);
            pause_start = GetTickCount();
            Sleep(160);
            WAVE_OK(tb_wave_position(&player, &frames));
            REQUIRE(frames == paused_at);
            WAVE_OK(tb_wave_set_paused(&player, 0));
            pause_elapsed = GetTickCount() - pause_start;
            ++pause_count;
        }
        last = frames;
        if (offset == PCM_FRAMES && !tb_wave_pending(&player)) break;
        REQUIRE(GetTickCount() - begin < 7000u);
        Sleep(5);
    }
    elapsed = GetTickCount() - begin;
    WAVE_OK(tb_wave_position(&player, &final));
    position_type = player.clock.type;
    REQUIRE(pause_count == 1 && final <= PCM_FRAMES && final >= PCM_FRAMES - PCM_RATE / 20u);
    REQUIRE(elapsed >= 2250u && elapsed < 7000u);
    fprintf(log, "waveOut fixture: submitted=%lu played=%lu position_type=%lu elapsed_ms=%lu "
                 "pause_ms=%lu observed_empty=%u PCM_capacity=%u\n", (unsigned long)offset,
            (unsigned long)final, (unsigned long)position_type, (unsigned long)elapsed,
            (unsigned long)pause_elapsed, underruns, (unsigned)sizeof(player.pcm));
    WAVE_OK(tb_wave_reset(&player));
    WAVE_OK(tb_wave_position(&player, &frames));
    REQUIRE(!frames && !player.submitted && !tb_wave_pending(&player));
    for (i = 0; i < 20; ++i) {
        if (i) WAVE_OK(tb_wave_open(&player, PCM_RATE, 2));
        offset = 0;
        REQUIRE(queue_pcm(&offset, log) && tb_wave_pending(&player) == TB_WAVE_SLOTS);
        if (i & 1u) WAVE_OK(tb_wave_set_paused(&player, 0));
        WAVE_OK(tb_wave_close(&player));
        REQUIRE(!player.device && !player.prepared && !tb_wave_pending(&player));
    }
    fputs("Pause/restart, reset, and 20 queued cancellations cleaned up\n", log);
    return 1;
}

int WINAPI WinMain(HINSTANCE instance, HINSTANCE previous, LPSTR cmd, int show)
{
    static const char debug_header[] __attribute__((used)) = "TBDEBUG 1";
    char value[16];
    FILE *log = stdout;
    int ok, debug = 0, clock_only = 0;
    (void)instance; (void)previous; (void)cmd; (void)show;
    if (GetPrivateProfileStringA("Debug", "auto_develop", "", value, sizeof(value),
                                ".\\timebridge.ini") && lstrcmpiA(value, "true") == 0) {
        char line[32];
        FILE *script = fopen("test.tbs", "r");
        if (!script) return 1;
        ok = fgets(line, sizeof(line), script) &&
             strlen(line) == sizeof(debug_header) &&
             memcmp(line, debug_header, sizeof(debug_header) - 1u) == 0 &&
             line[sizeof(debug_header) - 1u] == '\n' &&
             fgets(line, sizeof(line), script) && strcmp(line, "EXIT\n") == 0 &&
             fgetc(script) == EOF && !ferror(script);
        fclose(script);
        if (!ok || !(log = fopen("OUT/DEBUG.LOG", "w"))) return 1;
        debug = 1;
    } else {
        clock_only = GetEnvironmentVariableA("TB_WAVE_CLOCK_ONLY", value, sizeof(value)) == 1 &&
                     value[0] == '1';
    }
    ok = clock_cases(log) && (clock_only || device_cases(log));
    if (clock_only) fputs("Clock-only run: waveOut device not tested\n", log);
    if (player.device) {
        MMRESULT result = tb_wave_close(&player);
        if (result != MMSYSERR_NOERROR) {
            fprintf(log, "waveOut cleanup failed: %u\n", (unsigned)result);
            ok = 0;
        }
    }
    if (debug) {
        if (fclose(log)) ok = 0;
        log = fopen("OUT/RESULT.TXT", "w");
        if (!log) return 1;
        if (fputs(ok ? "status=ok\n" : "status=failed\n", log) == EOF) ok = 0;
        if (fclose(log)) ok = 0;
    }
    return ok ? 0 : 1;
}
