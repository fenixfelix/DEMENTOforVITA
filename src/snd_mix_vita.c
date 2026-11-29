/* Saida de som no Vita: uma thread no nucleo 1 mistura as fontes do jogo (ADX, filmes, SPU)
 * em float 48 kHz estereo e toca com sceAudioOut. Mesmo contrato do snd_mix.c do PC:
 * o jogo muda as fontes sob snd_lock(). */
#include <psp2/audioout.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/kernel/processmgr.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

#include "snd.h"
#include "iop_mem.h"

void hg_vita_log(const char *fmt, ...);

#define CHUNK 512
static SceUID sLock = -1;
static int sTried, sOk;
volatile unsigned hg_snd_mix_us;   /* tempo gasto misturando (para o log de desempenho) */

static void lock_make(void) {
    if (sLock < 0) sLock = sceKernelCreateMutex("hg_snd", SCE_KERNEL_MUTEX_ATTR_RECURSIVE, 0, NULL);
}

static int snd_thread(SceSize args, void *argp) {
    static float buf[CHUNK * 2];
    static short out[2][CHUNK * 2];
    int port, cur = 0, i;
    (void)args; (void)argp;

    port = sceAudioOutOpenPort(SCE_AUDIO_OUT_PORT_TYPE_BGM, CHUNK, SND_RATE, SCE_AUDIO_OUT_MODE_STEREO);
    if (port < 0) {
        hg_vita_log("[som] nao consegui abrir a saida de audio (%#x): jogo sem som\n", port);
        return 0;
    }
    {
        int vol[2] = { SCE_AUDIO_VOLUME_0DB, SCE_AUDIO_VOLUME_0DB };
        sceAudioOutSetVolume(port, SCE_AUDIO_VOLUME_FLAG_L_CH | SCE_AUDIO_VOLUME_FLAG_R_CH, vol);
    }
    hg_vita_log("[som] saida aberta: %d Hz estereo, blocos de %d\n", SND_RATE, CHUNK);
    for (;;) {
        SceUInt64 t0 = sceKernelGetProcessTimeWide();
        memset(buf, 0, sizeof(buf));
        sceKernelLockMutex(sLock, 1, NULL);
        adx_render(buf, CHUNK);
        sfd_render(buf, CHUNK);
        seq_tick((double)CHUNK / SND_RATE);
        spu_render(buf, CHUNK);
        sceKernelUnlockMutex(sLock, 1);
        for (i = 0; i < CHUNK * 2; i++) {
            float v = buf[i] * 32767.0f;
            out[cur][i] = (short)(v > 32767.0f ? 32767 : v < -32768.0f ? -32768 : (int)v);
        }
        hg_snd_mix_us += (unsigned)(sceKernelGetProcessTimeWide() - t0);
        sceAudioOutOutput(port, out[cur]);   /* bloqueia ate o bloco anterior tocar */
        cur ^= 1;
    }
    return 0;
}

int snd_init(void) {
    SceUID th;
    if (sTried) return sOk;
    sTried = 1;
    lock_make();
    th = sceKernelCreateThread("hg_som", snd_thread, 0x40, 256 * 1024, 0,
                               SCE_KERNEL_CPU_MASK_USER_1, NULL);
    if (th < 0) {
        hg_vita_log("[som] nao consegui criar a thread de som (%#x)\n", th);
        return 0;
    }
    sceKernelStartThread(th, 0, NULL);
    sOk = 1;
    return 1;
}

void snd_lock(void) { lock_make(); sceKernelLockMutex(sLock, 1, NULL); }
void snd_unlock(void) { sceKernelUnlockMutex(sLock, 1); }

float snd_db10(int db10) {
    if (db10 <= -999) return 0.0f;
    if (db10 > 0) db10 = 0;
    return powf(10.0f, (float)db10 / 200.0f);
}
