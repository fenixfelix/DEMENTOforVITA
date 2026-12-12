/* Video no Vita: uma thread propria (nucleo 2) com o vitaGL. O jogo (nucleo 0) grava cada quadro
 * (glr_*); quando termina um, a thread de video o desenha e mostra, enquanto o jogo ja faz o
 * proximo. Se o video atrasar, o jogo nao espera: fica so o quadro mais novo.
 *
 * Log a cada ~2 s:
 *   CPU jogo  = tempo de CPU do jogo por quadro novo (logica + gravar desenhos), nucleo 0
 *   render    = CPU da thread de video para montar e enviar um quadro, nucleo 2
 *   GPU       = amostra: quanto a GPU ainda tinha de trabalho ao fim do envio (glFinish)
 *   som       = % de um nucleo usado pela mistura de som (nucleo 1) */
#include <stdio.h>
#include <stdlib.h>
#include <vitaGL.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/kernel/sysmem.h>
#include <psp2/io/stat.h>

#include "glr.h"

void hg_vita_log(const char *fmt, ...);
int glr_vita_diag(void);
void hg_vita_memlog(const char *when);
unsigned hg_video_frame;
volatile unsigned long long hg_perf_wait_ns;
extern volatile unsigned hg_snd_mix_us;
extern unsigned glr_vita_drawn, glr_vita_dropped;
extern unsigned glr_vita_draws, glr_vita_tex_uploads, glr_vita_posts, glr_vita_fbo_switches, glr_vita_vd_passes;
extern volatile unsigned long long hg_prof_model_us, hg_prof_room_us, hg_prof_placed_us, hg_prof_strip_us, hg_prof_gfm_us;
extern void glr_vita_request_shot(void);

unsigned long long glr_now_us(void) { return sceKernelGetProcessTimeWide(); }
extern unsigned long long glr_vita_post_us;
extern unsigned glr_vita_static_builds, glr_vita_merged;
static unsigned sWinMerged;
static unsigned long long sWinPostUs;
static unsigned sWinStatic;

/* ---- trava e aviso entre o jogo e o video ---- */
static SceUID sLock = -1, sSema = -1, sInitSema = -1;

void glr_lock(void) {
    if (sLock >= 0) sceKernelLockMutex(sLock, 1, NULL);
}
void glr_unlock(void) {
    if (sLock >= 0) sceKernelUnlockMutex(sLock, 1);
}
void glr_frame_ready(void) {
    if (sSema >= 0) sceKernelSignalSema(sSema, 1);
}

/* ---- thread de video ---- */
static volatile int sGl = -1;
static volatile unsigned long long sAccRender, sAccSwap, sAccGpu;
static volatile unsigned sGpuSamples;

static int video_thread(SceSize args, void *argp) {
    unsigned n = 0;
    (void)args; (void)argp;

    hg_vita_memlog("antes do vitaGL");
    hg_vita_log("[video] iniciando vitaGL (thread de video, nucleo 2)...\n");
    {
        /* (este vitaGL devolve GL_FALSE mesmo quando liga certo: o retorno so diz se a
         * resolucao pedida foi reduzida; nao e erro) */
        /* cada alvo de desenho (framebuffer) pode receber varias cenas por quadro sem a CPU parar para
         * esperar a GPU (o padrao do vitaGL e 1: cada volta ao mesmo alvo travava a CPU) */
        vglSetupRenderTargetScenesNum(1, 8);
        /* buffers da GPU maiores: o cenario do jogo tem muita geometria; com o buffer de parametros
         * pequeno (16 MB) a GPU tem de fazer renderizacoes parciais (muito lentas) */
        vglSetParamBufferSize(48 * 1024 * 1024);
        vglSetVertexBufferSize(8 * 1024 * 1024);
        vglSetFragmentBufferSize(2 * 1024 * 1024);
        vglSetVDMBufferSize(512 * 1024);
        GLboolean r = vglInitExtended(0, 960, 544, 16 * 1024 * 1024, SCE_GXM_MULTISAMPLE_NONE);
        hg_vita_log("[video] vitaGL iniciado (retorno %d, ignorado)\n", (int)r);
    }
    vglWaitVblankStart(GL_FALSE);
    hg_vita_memlog("depois do vitaGL");
    sGl = glr_init();
    hg_vita_log("[video] renderizador: %s\n", sGl ? "ok" : "FALHOU (o jogo roda sem imagem)");
    {
        extern void hg_options_load(void *w);
        if (sGl) hg_options_load(NULL);
    }
    sceKernelSignalSema(sInitSema, 1);
    if (!sGl) {
        return 0;
    }
    for (;;) {
        SceUInt timeout = 200000;
        SceUInt64 t0, t1, t2;

        sceKernelWaitSema(sSema, 1, &timeout);
        t0 = sceKernelGetProcessTimeWide();
        if (!glr_present(960, 544)) {
            continue;
        }
        t1 = sceKernelGetProcessTimeWide();
        /* (Vita) a amostra da GPU para a fila da GPU (um tranco por segundo): so no diagnostico */
        if (glr_vita_diag() && (++n % 30) == 0) {   /* amostra da GPU: espera ela terminar este quadro */
            glFinish();
            t2 = sceKernelGetProcessTimeWide();
            sAccGpu += t2 - t1;
            sGpuSamples++;
            t1 = t2;
        }
        vglSwapBuffers(GL_FALSE);
        t2 = sceKernelGetProcessTimeWide();
        sAccRender += t1 - t0;
        sAccSwap += t2 - t1;
    }
    return 0;
}

void hg_video_early_init(void) {
    SceUID th;

    if (sGl >= 0) return;
    sLock = sceKernelCreateMutex("hg_glr", SCE_KERNEL_MUTEX_ATTR_RECURSIVE, 0, NULL);
    sSema = sceKernelCreateSema("hg_quadro", 0, 0, 1000, NULL);
    sInitSema = sceKernelCreateSema("hg_video_ok", 0, 0, 1, NULL);
    th = sceKernelCreateThread("hg_video", video_thread, 0x40, 16 * 1024 * 1024, 0, SCE_KERNEL_CPU_MASK_USER_2, NULL);
    if (th < 0) {
        hg_vita_log("[erro] nao consegui criar a thread de video (%#x)\n", th);
        sGl = 0;
        return;
    }
    sceKernelStartThread(th, 0, NULL);
    sceKernelWaitSema(sInitSema, 1, NULL);   /* espera o vitaGL e os shaders basicos */
}

/* ---- no jogo: cada vblank ---- */
extern unsigned long long hg_prof_mwait_us;
extern unsigned hg_mstat_v[2];
static SceUInt64 sLastEnd, sAccGame, sWinStart, sNextShot;
static unsigned sWinFrames, sWinDrawn, sWinDraws, sWinTex, sWinSw, sWinPosts, sWinVd, sWinDrop, sShots;
static unsigned sWinSerial;
extern unsigned glr_vita_frames_built(void);

void hg_frame(void) {
    SceUInt64 t0;

    if (sGl < 0) hg_video_early_init();
    t0 = sceKernelGetProcessTimeWide();
    if (sLastEnd == 0) sLastEnd = sWinStart = t0;
    sAccGame += t0 - sLastEnd;
    if ((hg_video_frame & 63) == 0) sceKernelPowerTick(SCE_KERNEL_POWER_TICK_DISABLE_AUTO_SUSPEND);
    hg_video_frame++;
    sWinFrames++;
    if (sNextShot == 0) sNextShot = t0 + 15000000;
    if (t0 >= sNextShot && sShots < 10) {   /* fotos de diagnostico a cada 20 s */
        glr_vita_request_shot();
        sShots++;
        sNextShot = t0 + 20000000;
    }
    if (t0 - sWinStart >= 2000000) {
        double sec = (t0 - sWinStart) / 1e6, n = sWinFrames;
        unsigned built = glr_vita_frames_built() - sWinSerial, nf = glr_vita_drawn - sWinDrawn;
        double pb = built ? 1.0 / built : 0.0, pf = nf ? 1.0 / nf : 0.0, waitms = hg_perf_wait_ns / 1e6;
        unsigned gs = sGpuSamples;

        hg_vita_log("[desempenho] quadro %u: jogo %.1f quadros/s, tela %.1f quadros/s (%.1f vblanks/s) | CPU jogo %.1f ms/quadro "
                    "(modelos %.1f [espera %.1f, ajudante %u%% de %u vertices], cenario %.1f, efeitos %.1f, gravar %.1f) | video: render %.1f ms (passos %.1f), troca %.1f ms, GPU %.1f ms (amostra) | "
                    "desenhos %u (+%u juntados), trocas de alvo %u, passos %u, prof. %u, texturas novas %u, cenario enviado p/ GPU %u, descartados %u | som %.0f%%\n",
                    hg_video_frame, built / sec, nf / sec, n / sec,
                    (sAccGame / 1000.0 - waitms) * pb, hg_prof_model_us / 1000.0 * pb, hg_prof_mwait_us / 1000.0 * pb, (hg_mstat_v[0] + hg_mstat_v[1]) ? hg_mstat_v[0] * 100u / (hg_mstat_v[0] + hg_mstat_v[1]) : 0u, built ? (hg_mstat_v[0] + hg_mstat_v[1]) / built : 0u, hg_prof_room_us / 1000.0 * pb,
                    (hg_prof_gfm_us + hg_prof_placed_us) / 1000.0 * pb, hg_prof_strip_us / 1000.0 * pb,
                    sAccRender / 1000.0 * pf, (glr_vita_post_us - sWinPostUs) / 1000.0 * pf, sAccSwap / 1000.0 * pf, gs ? sAccGpu / 1000.0 / gs : 0.0,
                    nf ? (glr_vita_draws - sWinDraws) / nf : 0, nf ? (glr_vita_merged - sWinMerged) / nf : 0,
                    nf ? (glr_vita_fbo_switches - sWinSw) / nf : 0,
                    nf ? (glr_vita_posts - sWinPosts) / nf : 0, nf ? (glr_vita_vd_passes - sWinVd) / nf : 0,
                    glr_vita_tex_uploads - sWinTex, glr_vita_static_builds - sWinStatic, glr_vita_dropped - sWinDrop, hg_snd_mix_us / (sec * 1e4));
        {   /* (Vita, build 139) tela lenta: um quadro medido sozinho (o que a GPU gasta em cada camada), ate 6 vezes */
            extern volatile int glr_auto_prof;
            static int nAuto;

            if (sAccSwap / 1000.0 * pf > 50.0 && nAuto < 6) {
                nAuto++;
                glr_auto_prof = 1;
                hg_vita_log("[lento] a GPU esta demorando %.0f ms por quadro: medindo o proximo quadro (%d de 6)\n", sAccSwap / 1000.0 * pf, nAuto);
            }
        }
        {   /* (Vita, build 144) os efeitos de tela que rodaram nessa janela (numeros dos POST_*) */
            extern unsigned long long glr_vita_post_mask;
            extern volatile int hg_roupa_mode;
            char b[200];
            int k, o = 0;

            for (k = 0; k < 64 && o < 180; k++) {
                if (glr_vita_post_mask >> k & 1) o += snprintf(b + o, sizeof(b) - o, " %d", k);
            }
            b[o] = 0;
            hg_vita_log("[passos] efeitos de tela:%s | teste ROUPA %d\n", b, hg_roupa_mode);
            glr_vita_post_mask = 0;
        }
        hg_vita_log("[memoria] livre: VRAM %u KB, RAM %u KB, contigua %u KB, CDLG %u KB, newlib %u KB\n",   /* (Vita, build 137) */
                    (unsigned)(vglMemFree(VGL_MEM_VRAM) >> 10), (unsigned)(vglMemFree(VGL_MEM_RAM) >> 10),
                    (unsigned)(vglMemFree(VGL_MEM_PHYCONT) >> 10), (unsigned)(vglMemFree(VGL_MEM_BUDGET) >> 10),
                    (unsigned)(vglMemFree(VGL_MEM_EXTERNAL) >> 10));
        {   /* (Vita) o custo de cada tipo de parte das personagens (us por 1000 vertices) */
            extern unsigned hg_mstat_kus[3], hg_mstat_kn[3];
            unsigned nn = hg_mstat_kn[0] + hg_mstat_kn[1] + hg_mstat_kn[2];

            if (nn > 0 && built > 0) {
                hg_vita_log("[pers] por quadro: pele %u vert %.1f ms (%.0f us/mil), rigidas %u vert %.1f ms, rosto/maos %u vert %.1f ms\n",
                            hg_mstat_kn[0] / built, hg_mstat_kus[0] / 1000.0 / built, hg_mstat_kn[0] ? hg_mstat_kus[0] * 1000.0 / hg_mstat_kn[0] : 0.0,
                            hg_mstat_kn[1] / built, hg_mstat_kus[1] / 1000.0 / built, hg_mstat_kn[2] / built, hg_mstat_kus[2] / 1000.0 / built);
            }
            memset(hg_mstat_kus, 0, sizeof(hg_mstat_kus));
            memset(hg_mstat_kn, 0, sizeof(hg_mstat_kn));
        }
        sWinStart = t0; sWinFrames = 0; sAccGame = 0; sAccRender = sAccSwap = sAccGpu = 0; sGpuSamples = 0;
        hg_perf_wait_ns = 0; hg_snd_mix_us = 0;
        hg_prof_mwait_us = 0;
        hg_mstat_v[0] = hg_mstat_v[1] = 0;
        hg_prof_model_us = hg_prof_room_us = hg_prof_placed_us = hg_prof_strip_us = hg_prof_gfm_us = 0;
        sWinDrawn = glr_vita_drawn; sWinDraws = glr_vita_draws; sWinTex = glr_vita_tex_uploads;
        sWinSw = glr_vita_fbo_switches; sWinPosts = glr_vita_posts; sWinVd = glr_vita_vd_passes;
        sWinDrop = glr_vita_dropped; sWinSerial = glr_vita_frames_built();
        sWinPostUs = glr_vita_post_us; sWinStatic = glr_vita_static_builds; sWinMerged = glr_vita_merged;
    }
    sLastEnd = sceKernelGetProcessTimeWide();
}
