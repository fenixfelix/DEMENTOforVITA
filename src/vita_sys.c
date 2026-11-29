/* Haunting Ground Vita - sistema: log, memoria, clocks, thread do jogo.
 * Log em ux0:data/hg/log.txt (tudo que o jogo escreve em stderr/stdout vai junto). */
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/power.h>
#include <psp2/io/stat.h>
#include <psp2/ctrl.h>
#include <psp2/touch.h>
#include <psp2/apputil.h>
#include <psp2/kernel/sysmem.h>
#include <stdio.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>

#define HG_BUILD 37

/* heap: o jogo (RAM do PS2 = 32 MB + IOP/SPU) e os buffers do renderizador.
 * O resto da RAM do app fica para o vitaGL (texturas/FBOs). */
unsigned int _newlib_heap_size_user = 160 * 1024 * 1024;
unsigned int sceUserMainThreadStackSize = 1 * 1024 * 1024;

static SceUID sLogLock = -1;
void hg_vita_log(const char *fmt, ...) {
    va_list ap;
    if (sLogLock >= 0) sceKernelLockMutex(sLogLock, 1, NULL);
    va_start(ap, fmt);
    vfprintf(stderr, fmt, ap);
    va_end(ap);
    if (sLogLock >= 0) sceKernelUnlockMutex(sLogLock, 1);
}

void hg_vita_memlog(const char *when) {
    SceKernelFreeMemorySizeInfo mi;
    mi.size = sizeof(mi);
    if (sceKernelGetFreeMemorySize(&mi) >= 0)
        hg_vita_log("[memoria] %s: livre usuario %d KB, CDRAM %d KB, phycont %d KB\n", when,
                    mi.size_user / 1024, mi.size_cdram / 1024, mi.size_phycont / 1024);
}

extern int hg_main(int argc, char **argv);   /* main.c do OpenHuey, renomeado */

static int game_thread(SceSize args, void *argp) {
    static char *argv[] = { "hg", "ux0:data/hg/DATA.CVM", NULL };
    (void)args; (void)argp;
    {   /* o video liga antes do jogo (como no RE0): memoria ainda intacta */
        extern void hg_video_early_init(void);
        hg_video_early_init();
    }
    int r = hg_main(2, argv);
    hg_vita_log("[fim] o jogo saiu (codigo %d)\n", r);
    return r;
}


/* (Vita) vigia: se o jogo para de montar quadros por 15 s seguidos (travou), registra e forca uma
 * queda de proposito, para o sistema gerar o arquivo de erro com onde cada thread estava */
extern unsigned glr_vita_frames_built(void);
extern unsigned glr_vita_drawn;
static int watchdog_thread(SceSize args, void *argp) {
    unsigned last = 0, lastDrawn = 0;
    int still = 0;

    (void)args; (void)argp;
    for (;;) {
        unsigned b = glr_vita_frames_built(), d = glr_vita_drawn;

        sceKernelDelayThread(1000 * 1000);
        if (b == last && b != 0) {
            still++;
        } else {
            still = 0;
        }
        last = b;
        if (still == 15) {
            hg_vita_log("[travou] o jogo parou de montar quadros ha 15 s (quadros montados %u, desenhados %u, antes %u); "
                        "gerando o arquivo de erro de proposito para ver onde parou\n", b, d, lastDrawn);
            sceKernelDelayThread(300 * 1000);
            *(volatile int *)0x8 = 0x7EAD;
        }
        lastDrawn = d;
    }
    return 0;
}

int main(void) {
    sceIoMkdir("ux0:data/hg", 0777);
    freopen("ux0:data/hg/log.txt", "w", stderr);
    freopen("ux0:data/hg/stdout.txt", "w", stdout);
    setvbuf(stderr, NULL, _IOLBF, 4096);   /* linha a linha: se cair, o log fica */
    setvbuf(stdout, NULL, _IOLBF, 4096);
    sLogLock = sceKernelCreateMutex("hg_log", SCE_KERNEL_MUTEX_ATTR_RECURSIVE, 0, NULL);
    hg_vita_log("[boot] Haunting Ground Vita (OpenHuey) - build %d\n", HG_BUILD);
    hg_vita_memlog("inicio");
    {
        SceUID wdt = sceKernelCreateThread("hg_vigia", watchdog_thread, 0x40, 0x4000, 0, 0, NULL);
        if (wdt >= 0) sceKernelStartThread(wdt, 0, NULL);
    }
    /* (HG_ROOMLOG desligado: escrevia no cartao varias vezes por quadro durante perseguicoes) */

    /* 444 MHz e o maximo permitido a apps sem plugin; 500 se o sistema deixar */
    scePowerSetArmClockFrequency(500);
    if (scePowerGetArmClockFrequency() < 444) scePowerSetArmClockFrequency(444);
    scePowerSetBusClockFrequency(222);
    scePowerSetGpuClockFrequency(222);
    scePowerSetGpuXbarClockFrequency(166);
    hg_vita_log("[boot] clocks: CPU %d MHz, GPU %d MHz, barramento %d MHz\n",
                scePowerGetArmClockFrequency(), scePowerGetGpuClockFrequency(), scePowerGetBusClockFrequency());

    sceCtrlSetSamplingMode(SCE_CTRL_MODE_ANALOG_WIDE);
    sceTouchSetSamplingState(SCE_TOUCH_PORT_BACK, SCE_TOUCH_SAMPLING_STATE_START);
    sceTouchSetSamplingState(SCE_TOUCH_PORT_FRONT, SCE_TOUCH_SAMPLING_STATE_START);

    /* checa os dados antes de tudo, com mensagem clara */
    {
        SceIoStat st;
        if (sceIoGetstat("ux0:data/hg/DATA.CVM", &st) < 0)
            hg_vita_log("[erro] falta ux0:data/hg/DATA.CVM (extraia o DATA.CVM da ISO do seu disco de Haunting Ground USA)\n");
        else
            hg_vita_log("[boot] DATA.CVM: %lld bytes %s\n", (long long)st.st_size,
                        st.st_size == 1577156608LL ? "(tamanho confere)" : "(TAMANHO DIFERENTE do esperado 1577156608)");
    }

    {
        SceIoStat st;
        if (sceIoGetstat("ur0:data/libshacccg.suprx", &st) < 0 && sceIoGetstat("ur0:data/external/libshacccg.suprx", &st) < 0)
            hg_vita_log("[erro] falta ur0:data/libshacccg.suprx (compilador de shaders do Vita): o jogo nao vai ter imagem\n");
    }
    /* o jogo roda numa thread de pilha grande (o PC tem 8 MB; o compilador de
     * shaders do Vita tambem usa bastante pilha) no nucleo 0; o audio vai no 1 */
    SceUID th = sceKernelCreateThread("hg_jogo", game_thread, 0x48, 16 * 1024 * 1024, 0, SCE_KERNEL_CPU_MASK_USER_0, NULL);
    if (th < 0) {
        hg_vita_log("[erro] nao consegui criar a thread do jogo (%#x)\n", th);
        sceKernelExitProcess(0);
        return 0;
    }
    sceKernelStartThread(th, 0, NULL);
    sceKernelWaitThreadEnd(th, NULL, NULL);
    fflush(stderr);
    sceKernelExitProcess(0);
    return 0;
}

/* exit() do jogo (ex.: funcao nao descompilada) -> registra e fecha o app */

/* (Vita) personagem que o roteiro pede mas nao existe (slot 0xFF): objeto vazio, sem crash */
extern void *gCharacters[];
static unsigned char sDummyChar[0x4000] __attribute__((aligned(64)));
static unsigned char sDummyMotion[0x4000] __attribute__((aligned(64)));
void *hg_char_at(unsigned i) {
    static int warned;

    if (i < 6 && gCharacters[i] != NULL) {
        return gCharacters[i];
    }
    if (warned < 5) {
        warned++;
        hg_vita_log("[aviso] o roteiro pediu uma personagem que nao esta carregada (slot %u); ignorado\n", i);
    }
    *(void **)(sDummyChar + 0xF0) = sDummyMotion;
    return sDummyChar;
}
