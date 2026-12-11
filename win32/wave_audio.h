#ifndef TB_WAVE_AUDIO_H
#define TB_WAVE_AUDIO_H

#include <windows.h>
#include <mmsystem.h>
#include <stdint.h>

/* Four AAC-LC frames: 16 KiB of PCM at stereo, ~93 ms at 44.1 kHz.
 * The owner must keep the object at a stable address until close succeeds.
 * All calls (including polling) belong to one playback worker. */
#define TB_WAVE_SLOTS 4u
#define TB_WAVE_FRAMES 1024u

typedef struct {
    uint64_t ticks, frames;
    DWORD type, last;
} TbWaveClock;

typedef struct {
    HWAVEOUT device;
    WAVEHDR headers[TB_WAVE_SLOTS];
    int16_t pcm[TB_WAVE_SLOTS][TB_WAVE_FRAMES * 2u];
    TbWaveClock clock;
    uint64_t submitted;
    DWORD rate;
    unsigned align, prepared, next, busy;
    int lease, paused, closing;
} TbWaveAudio;

/* Internal arithmetic seam: rejects unsupported units, unit changes, and
 * positions incompatible with audio submitted since reset. On failure the
 * previously accepted position remains intact. */
int tb_wave_clock_update(TbWaveClock *clock, DWORD type, DWORD value,
                         DWORD rate, unsigned align, uint64_t submitted);

/* Initialize a zeroed object. Opens in paused state for prebuffering. */
MMRESULT tb_wave_open(TbWaveAudio *out, DWORD rate, unsigned channels);
/* Lease one writable slot, or NULL for backpressure. One lease at a time;
 * a zero-frame commit drops it. No PCM copy is performed by the adapter. */
int16_t *tb_wave_acquire(TbWaveAudio *out);
MMRESULT tb_wave_commit(TbWaveAudio *out, unsigned frames);
MMRESULT tb_wave_set_paused(TbWaveAudio *out, int paused);
MMRESULT tb_wave_position(TbWaveAudio *out, uint64_t *frames);
/* Reap completed slots; a leased, unsubmitted slot is not counted. */
unsigned tb_wave_pending(TbWaveAudio *out);
/* Cancel queued audio, invalidate the lease, rebase the clock and pause. */
MMRESULT tb_wave_reset(TbWaveAudio *out);
/* Reset before releasing headers. On failure, keep owning the object and
 * retry close; do not reuse PCM or free the object while a device owns it. */
MMRESULT tb_wave_close(TbWaveAudio *out);

#endif
