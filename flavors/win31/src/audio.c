#include "sr.h"
#include <mmsystem.h>

#define AUDIO_BUF_SIZE 8192
#define AUDIO_BUFS 2

static HWAVEOUT g_hwo = NULL;
static WAVEHDR g_hdr[AUDIO_BUFS];
static unsigned char g_buf[AUDIO_BUFS][AUDIO_BUF_SIZE];
static FILE *g_file = NULL;
static long g_dataStart = 0;
static long g_dataBytes = 0;
static long g_dataRead = 0;
static int g_active = 0;
static int g_finishedLogged = 0;
static int g_headerInUse[AUDIO_BUFS];
static PCMWAVEFORMAT g_wfx;

static unsigned long rd32(const unsigned char *p) {
    return (unsigned long)p[0] | ((unsigned long)p[1] << 8) |
           ((unsigned long)p[2] << 16) | ((unsigned long)p[3] << 24);
}

static unsigned int rd16(const unsigned char *p) {
    return (unsigned int)p[0] | ((unsigned int)p[1] << 8);
}

void audio_stop(void) {
    int i;
    g_active = 0;
    g_finishedLogged = 0;
    if (g_hwo != NULL) {
        waveOutReset(g_hwo);
        for (i = 0; i < AUDIO_BUFS; ++i) {
            if (g_headerInUse[i]) {
                waveOutUnprepareHeader(g_hwo, &g_hdr[i], sizeof(WAVEHDR));
                g_headerInUse[i] = 0;
            }
        }
        waveOutClose(g_hwo);
        g_hwo = NULL;
    }
    if (g_file != NULL) {
        fclose(g_file);
        g_file = NULL;
    }
    memset(g_hdr, 0, sizeof(g_hdr));
    memset(g_headerInUse, 0, sizeof(g_headerInUse));
    g_dataRead = 0;
}

static int fill_and_queue(int slot) {
    long remain;
    long want;
    size_t got;
    if (g_file == NULL || g_dataRead >= g_dataBytes) {
        return 0;
    }
    if (g_headerInUse[slot]) {
        waveOutUnprepareHeader(g_hwo, &g_hdr[slot], sizeof(WAVEHDR));
        g_headerInUse[slot] = 0;
    }
    remain = g_dataBytes - g_dataRead;
    want = remain > AUDIO_BUF_SIZE ? AUDIO_BUF_SIZE : remain;
    if (fseek(g_file, g_dataStart + g_dataRead, SEEK_SET) != 0) {
        return 0;
    }
    got = fread(g_buf[slot], 1, (size_t)want, g_file);
    if (got == 0) {
        return 0;
    }
    g_dataRead += (long)got;
    memset(&g_hdr[slot], 0, sizeof(WAVEHDR));
    g_hdr[slot].lpData = (LPSTR)g_buf[slot];
    g_hdr[slot].dwBufferLength = (DWORD)got;
    if (waveOutPrepareHeader(g_hwo, &g_hdr[slot], sizeof(WAVEHDR)) != 0) {
        return 0;
    }
    g_headerInUse[slot] = 1;
    if (waveOutWrite(g_hwo, &g_hdr[slot], sizeof(WAVEHDR)) != 0) {
        return 0;
    }
    return 1;
}

static int parse_wav(FILE *f) {
    unsigned char hdr[12];
    unsigned char chunk[8];
    int haveFmt = 0;
    int haveData = 0;
    if (fread(hdr, 1, 12, f) != 12) {
        return 0;
    }
    if (memcmp(hdr, "RIFF", 4) != 0 || memcmp(hdr + 8, "WAVE", 4) != 0) {
        return 0;
    }
    while (fread(chunk, 1, 8, f) == 8) {
        unsigned long size = rd32(chunk + 4);
        if (memcmp(chunk, "fmt ", 4) == 0 && size >= 16) {
            unsigned char fmt[16];
            if (fread(fmt, 1, 16, f) != 16) {
                return 0;
            }
            if (size > 16) {
                fseek(f, (long)(size - 16), SEEK_CUR);
            }
            memset(&g_wfx, 0, sizeof(g_wfx));
            g_wfx.wf.wFormatTag = (WORD)rd16(fmt + 0);
            g_wfx.wf.nChannels = (WORD)rd16(fmt + 2);
            g_wfx.wf.nSamplesPerSec = rd32(fmt + 4);
            g_wfx.wf.nAvgBytesPerSec = rd32(fmt + 8);
            g_wfx.wf.nBlockAlign = (WORD)rd16(fmt + 12);
            g_wfx.wBitsPerSample = 8;
            if (g_wfx.wf.wFormatTag != 1 || g_wfx.wf.nChannels != 1 ||
                g_wfx.wf.nSamplesPerSec == 0) {
                return 0;
            }
            haveFmt = 1;
        } else if (memcmp(chunk, "data", 4) == 0) {
            g_dataStart = ftell(f);
            g_dataBytes = (long)size;
            haveData = 1;
            if (haveFmt) {
                return 1;
            }
            fseek(f, (long)size, SEEK_CUR);
        } else {
            fseek(f, (long)size + (long)(size & 1), SEEK_CUR);
        }
    }
    return haveFmt && haveData;
}

void audio_play(const char *path) {
    audio_stop();
    if (path == NULL || path[0] == '\0') {
        return;
    }
    g_file = fopen(path, "rb");
    if (g_file == NULL) {
        sr_log("audio: file open failed");
        return;
    }
    if (!parse_wav(g_file)) {
        sr_log("audio: unsupported WAV (need PCM 8-bit mono)");
        audio_stop();
        return;
    }
    {
        UINT rc;
        char b[128];
        unsigned int nd = (unsigned int)waveOutGetNumDevs();
        rc = waveOutOpen(&g_hwo, (UINT)WAVE_MAPPER, &g_wfx.wf, 0, 0,
                         (DWORD)CALLBACK_NULL);
        sprintf(b, "audio: devs=%u open_rc=%u fmt=%u ch=%u rate=%lu bits=%u",
                nd, (unsigned int)rc, (unsigned int)g_wfx.wf.wFormatTag,
                (unsigned int)g_wfx.wf.nChannels,
                (unsigned long)g_wfx.wf.nSamplesPerSec,
                (unsigned int)g_wfx.wBitsPerSample);
        sr_log(b);
        if (rc != 0) {
            sr_log("audio: waveOutOpen failed; running silent");
            audio_stop();
            return;
        }
    }
    g_active = 1;
    if (!fill_and_queue(0) || !fill_and_queue(1)) {
        /* A very short WAV may fit one buffer only; keep going if any queued. */
        if (g_dataRead == 0) {
            audio_stop();
            return;
        }
    }
    sr_log("audio: waveOut streaming started");
}

void audio_update(void) {
    int i;
    if (!g_active || g_hwo == NULL) {
        return;
    }
    for (i = 0; i < AUDIO_BUFS; ++i) {
        if (g_headerInUse[i] && (g_hdr[i].dwFlags & WHDR_DONE)) {
            waveOutUnprepareHeader(g_hwo, &g_hdr[i], sizeof(WAVEHDR));
            g_headerInUse[i] = 0;
            fill_and_queue(i);
        }
    }
    if (g_dataRead >= g_dataBytes && !g_headerInUse[0] && !g_headerInUse[1]) {
        if (!g_finishedLogged) {
            g_finishedLogged = 1;
            sr_log("audio: stream finished");
        }
        g_active = 0;
    }
}
