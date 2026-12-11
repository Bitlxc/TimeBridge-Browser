#define WIN32_LEAN_AND_MEAN
#include "wave_audio.h"
#include <string.h>

int tb_wave_clock_update(TbWaveClock *clock, DWORD type, DWORD value,
                         DWORD rate, unsigned align, uint64_t submitted)
{
    uint64_t ticks, frames;
    DWORD delta;
    if (!rate || !align || (clock->type && type != clock->type)) return 0;
    delta = clock->type ? value - clock->last : value;
    if (UINT64_MAX - clock->ticks < delta) return 0;
    ticks = clock->ticks + delta;
    if (type == TIME_SAMPLES) frames = ticks;
    else if (type == TIME_BYTES) frames = ticks / align;
    else if (type == TIME_MS) {
        if (ticks > UINT64_MAX / rate) return 0;
        frames = ticks * rate / 1000u;
        /* Some drivers round to a millisecond rather than truncating. */
        if (frames > submitted && frames - submitted <= (rate + 999u) / 1000u)
            frames = submitted;
    } else return 0;
    if (frames < clock->frames || frames > submitted) return 0;
    clock->type = type;
    clock->last = value;
    clock->ticks = ticks;
    clock->frames = frames;
    return 1;
}

static int usable(const TbWaveAudio *out)
{
    return out->device && !out->closing && out->prepared == TB_WAVE_SLOTS;
}

static MMRESULT read_position(TbWaveAudio *out)
{
    MMTIME pos = {0};
    DWORD value;
    MMRESULT result;
    pos.wType = out->clock.type ? out->clock.type : TIME_SAMPLES;
    result = waveOutGetPosition(out->device, &pos, sizeof(pos));
    if (result != MMSYSERR_NOERROR) return result;
    switch (pos.wType) {
    case TIME_SAMPLES: value = pos.u.sample; break;
    case TIME_BYTES: value = pos.u.cb; break;
    case TIME_MS: value = pos.u.ms; break;
    default: return MMSYSERR_NOTSUPPORTED;
    }
    return tb_wave_clock_update(&out->clock, pos.wType, value, out->rate,
                                out->align, out->submitted) ?
           MMSYSERR_NOERROR : MMSYSERR_ERROR;
}

MMRESULT tb_wave_open(TbWaveAudio *out, DWORD rate, unsigned channels)
{
    WAVEFORMATEX format = {0};
    HWAVEOUT device = NULL;
    MMRESULT result;
    if (!out || out->device || rate < 8000 || rate > 96000 ||
        (channels != 1 && channels != 2)) return MMSYSERR_INVALPARAM;
    format.wFormatTag = WAVE_FORMAT_PCM;
    format.nChannels = (WORD)channels;
    format.nSamplesPerSec = rate;
    format.wBitsPerSample = 16;
    format.nBlockAlign = (WORD)(channels * 2u);
    format.nAvgBytesPerSec = rate * format.nBlockAlign;
    result = waveOutOpen(NULL, WAVE_MAPPER, &format, 0, 0, WAVE_FORMAT_QUERY);
    if (result != MMSYSERR_NOERROR) return result;
    /* Poll only from the owner thread; no window messages or audio callbacks. */
    result = waveOutOpen(&device, WAVE_MAPPER, &format, 0, 0, CALLBACK_NULL);
    if (result != MMSYSERR_NOERROR) return result;
    memset(out, 0, sizeof(*out));
    out->device = device;
    out->rate = rate;
    out->align = format.nBlockAlign;
    out->lease = -1;
    result = waveOutPause(device);
    if (result == MMSYSERR_NOERROR) {
        out->paused = 1;
        for (; out->prepared < TB_WAVE_SLOTS; ++out->prepared) {
            WAVEHDR *hdr = &out->headers[out->prepared];
            hdr->lpData = (LPSTR)out->pcm[out->prepared];
            hdr->dwBufferLength = TB_WAVE_FRAMES * out->align;
            result = waveOutPrepareHeader(device, hdr, sizeof(*hdr));
            if (result != MMSYSERR_NOERROR) break;
        }
    }
    if (result != MMSYSERR_NOERROR) (void)tb_wave_close(out);
    return result;
}

unsigned tb_wave_pending(TbWaveAudio *out)
{
    unsigned i, count = 0;
    for (i = 0; i < TB_WAVE_SLOTS; ++i) {
        unsigned bit = 1u << i;
        if (out->busy & bit) {
            if (((volatile WAVEHDR *)&out->headers[i])->dwFlags & WHDR_DONE)
                out->busy &= ~bit;
            else ++count;
        }
    }
    return count;
}

int16_t *tb_wave_acquire(TbWaveAudio *out)
{
    unsigned i;
    if (!usable(out) || out->lease >= 0) return NULL;
    i = out->next;
    if (out->busy & (1u << i)) {
        (void)tb_wave_pending(out);
        if (out->busy & (1u << i)) return NULL;
    }
    out->lease = (int)i;
    return out->pcm[i];
}

MMRESULT tb_wave_commit(TbWaveAudio *out, unsigned frames)
{
    unsigned i;
    WAVEHDR *hdr;
    MMRESULT result;
    if (!usable(out) || out->lease < 0 || frames > TB_WAVE_FRAMES ||
        UINT64_MAX - out->submitted < frames) return MMSYSERR_INVALPARAM;
    if (!frames) {
        out->lease = -1;
        return MMSYSERR_NOERROR;
    }
    i = (unsigned)out->lease;
    hdr = &out->headers[i];
    hdr->dwBufferLength = frames * out->align;
    result = waveOutWrite(out->device, hdr, sizeof(*hdr));
    if (result == MMSYSERR_NOERROR) {
        out->busy |= 1u << i;
        out->submitted += frames;
        out->lease = -1;
        out->next = (i + 1u) % TB_WAVE_SLOTS;
    }
    return result;
}

MMRESULT tb_wave_set_paused(TbWaveAudio *out, int paused)
{
    MMRESULT result;
    if (!usable(out)) return MMSYSERR_INVALHANDLE;
    if (out->paused == !!paused) return MMSYSERR_NOERROR;
    if (paused) {
        result = waveOutPause(out->device);
        if (result == MMSYSERR_NOERROR) {
            /* Freeze at the final position AFTER the device has stopped. */
            out->paused = 1;
            result = read_position(out);
        }
    } else {
        result = waveOutRestart(out->device);
        if (result == MMSYSERR_NOERROR) out->paused = 0;
    }
    return result;
}

MMRESULT tb_wave_position(TbWaveAudio *out, uint64_t *frames)
{
    MMRESULT result = MMSYSERR_NOERROR;
    if (!usable(out) || !frames) return MMSYSERR_INVALPARAM;
    if (!out->paused) result = read_position(out);
    if (result == MMSYSERR_NOERROR) *frames = out->clock.frames;
    return result;
}

MMRESULT tb_wave_reset(TbWaveAudio *out)
{
    MMRESULT result;
    if (!usable(out)) return MMSYSERR_INVALHANDLE;
    result = waveOutReset(out->device);
    if (result != MMSYSERR_NOERROR) {
        out->closing = 1;
        return result;
    }
    out->lease = -1;
    out->busy = out->next = 0;
    out->submitted = 0;
    memset(&out->clock, 0, sizeof(out->clock));
    result = waveOutPause(out->device);
    out->paused = result == MMSYSERR_NOERROR;
    if (!out->paused) out->closing = 1;
    return result;
}

MMRESULT tb_wave_close(TbWaveAudio *out)
{
    MMRESULT result;
    if (!out->device) return MMSYSERR_NOERROR;
    out->closing = 1;
    result = waveOutReset(out->device);
    if (result != MMSYSERR_NOERROR) return result;
    while (out->prepared) {
        WAVEHDR *hdr = &out->headers[out->prepared - 1u];
        hdr->dwBufferLength = TB_WAVE_FRAMES * out->align;
        result = waveOutUnprepareHeader(out->device, hdr, sizeof(*hdr));
        if (result != MMSYSERR_NOERROR) return result;
        --out->prepared;
    }
    result = waveOutClose(out->device);
    if (result == MMSYSERR_NOERROR) {
        out->device = NULL;
        out->busy = out->next = 0;
        out->lease = -1;
    }
    return result;
}
