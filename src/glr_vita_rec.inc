/* Renderizador do PS Vita (vitaGL / GXM, shaders CG compilados no aparelho).
 *
 * A parte que GRAVA os desenhos de cada quadro e identica ao glr.c do OpenHuey (PC). A parte
 * que DESENHA foi reescrita para o vitaGL, que nao tem: GLSL, MRT (2 saidas por shader), cor
 * constante de blend (glBlendColor), DSA, nem copia de profundidade entre framebuffers.
 * Como foi contornado:
 *  - profundidade de visao (neblina, profundidade de campo, marcador): um 2o passo redesenha so
 *    a geometria que conta num alvo RGBA8 (profundidade codificada), testando contra o
 *    Z-buffer da cena (o mesmo, compartilhado) - so quando um efeito precisa e algo mudou
 *  - sombras (camada 6 / 0x0D): os volumes contam no stencil da propria cena, com a geometria
 *    de meia escala ampliada 2x (em vez de copiar o Z-buffer para um buffer a parte)
 *  - brilho (GLR_PRIM_GLOW): desenhado em resolucao cheia contra o Z da cena e depois reduzido
 *    para o buffer de brilho de 128x112 (aditivo; aproximado para brilhos nao aditivos)
 *  - FIX (cor constante): aditivo exato (cor pre-multiplicada no shader); "mistura" (LERP) e o
 *    reflexo usam o alfa do shader (a cor sai igual, o alfa gravado no quadro e aproximado)
 * Erros de shader e efeitos que faltam vao para ux0:data/hg/log.txt. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <vitaGL.h>

#include "glr.h"

void hg_vita_log(const char *fmt, ...);
unsigned glr_vita_drawn, glr_vita_draws, glr_vita_tex_uploads, glr_vita_posts;
static unsigned sFrameSerial, sShownSerial = 0xFFFFFFFFu;

/* ---- the frame's strips ---- */

typedef struct GlrVertex {
    float x, y, z, w;
    float s, t;
    uint8_t rgba[4];
    uint32_t pad;   /* (Vita) 32 bytes: o inicio de cada desenho alinhado (a GPU le errado fora do alinhamento) */
} GlrVertex;

typedef struct GlrDraw {
    float mvp[16];
    int first, n;   /* (Vita) primeiro vertice da tira; n = quantos indices (triangulos x 3) */
    int ifirst, nverts;
    int flat;   /* (Vita) desenho 2D da tela (glr_prim2d): fica igual em widescreen */
    int stat;   /* (Vita) 1: geometria fixa do cenario (indices na "arena" guardada na GPU); 0: do quadro */
    const uint8_t *tex;
    uint64_t tex0;
    uint32_t prim;
    int layer;   /* the renderer layer it was sent in (glr_layer; -1: none) */
    int post;    /* not a strip but a pass over the frame (POST_*; colour tex0, arguments prim) */
    int clipx;   /* (Vita) cenario que passa da area de recorte do PS2: so os triangulos inteiros dentro */
    int vamin;   /* (Vita) o menor alfa dos vertices (0x80 = 1.0): mistura que nao mistura nada vira opaca */
} GlrDraw;

enum { POST_BLOOM = 1, POST_GLOW, POST_SCREEN2, POST_FOG, POST_VIGNETTE, POST_ALPHA_CLEAR, POST_CAUSTIC, POST_DOF, POST_MASK_CLEAR, POST_REFL, POST_SHADOW_BEGIN, POST_SHADOW_FILL, POST_IMAGE, POST_HAZE, POST_NEGATIVE, POST_ZOOM_BLUR, POST_PANIC, POST_MARKER, POST_NOP };

typedef struct GlrFrame {
    uint32_t overlay;   /* a full-screen tint over the frame (RGBA, alpha 0x80 = 1.0; 0: none) */
    uint32_t tint[4];   /* the fading layers' (0x0F, 0x1A, 0x23; 0x11 on PC) tint when drawn this frame */
    int soft;           /* layer 0x1C was set up this frame */
    int shine;          /* layer 0x14 was, with this colour */
    uint32_t shineColor;
    int late;           /* layer 0x23's re-run of the two-colour effect (colours, blurred) */
    uint32_t lateColor[2];
    int lateBlur;
    int tinted[4];
    GlrVertex *v;
    int nv, capv;
    unsigned serial;   /* (Vita) numero do quadro */
    uint32_t *ix;   /* (Vita) indices dos triangulos (absolutos no quadro) */
    int nix, capix;
    GlrDraw *d;
    int nd, capd;
} GlrFrame;

/* (Vita) 3 quadros: um sendo gravado pelo jogo, um pronto, um sendo desenhado pela thread de
 * video (outro nucleo). Trocas sob glr_lock(). */
static GlrFrame sFrames[3];
static int sBuilding, sReady = -1, sRendering = -1;
unsigned glr_vita_dropped;
void glr_lock(void);
void glr_unlock(void);
void glr_frame_ready(void);
static int sLayer = -1;
static int sIn2D;
static int glr_wide_now(void);   /* (Vita) dentro de glr_prim2d */

void glr_layer(int layer) {
    sLayer = layer;
}

/* The strip's w words are GS XYZ2 / XYZ3 flags, not coordinates: bit 15 (ADC) set means the
 * triangle ending at that vertex isn't drawn, which is how one VU1 batch holds many strips. The
 * strip becomes a triangle list without those. */
/* (Vita) a tira no desenho d (indices e vertices no fim do quadro); 0 se nao sobrou triangulo */
static int strip_fill(GlrFrame *f, GlrDraw *d, const float mvp[16], int n, const float *xyzw, const float *st,
                      const uint8_t *rgba, const void *tex, uint64_t tex0, uint32_t prim) {
    int i, max = (n - 2) * 3;
    uint32_t *ix, base;

    if (n < 3) {
        return 0;
    }
    if (f->nv + n > f->capv) {
        f->capv = (f->nv + n) * 2 + 4096;
        f->v = realloc(f->v, f->capv * sizeof(GlrVertex));
    }
    if (f->nix + max > f->capix) {
        f->capix = (f->nix + max) * 2 + 8192;
        f->ix = realloc(f->ix, f->capix * sizeof(uint32_t));
    }
    base = (uint32_t)f->nv;
    d->ifirst = f->nix;
    ix = f->ix + f->nix;
    for (i = 2; i < n; i++) {
        uint32_t flags;

        memcpy(&flags, &xyzw[i * 4 + 3], 4);
        if (flags & 0x8000) {
            continue;
        }
        ix[0] = base + (uint32_t)i - 2;
        ix[1] = base + (uint32_t)i - 1;
        ix[2] = base + (uint32_t)i;
        ix += 3;
    }
    d->n = (int)(ix - (f->ix + f->nix));
    if (d->n == 0) {
        return 0;
    }
    f->nix += d->n;
    d->first = f->nv;
    d->nverts = n;
    {
        GlrVertex *v = &f->v[f->nv];
        int amin = 255;

        for (i = 0; i < n; i++, v++) {
            memcpy(&v->x, xyzw + i * 4, 16);
            v->s = st[i * 2];
            v->t = st[i * 2 + 1];
            memcpy(v->rgba, rgba + i * 4, 4);
            if (rgba[i * 4 + 3] < amin) amin = rgba[i * 4 + 3];
        }
        d->vamin = amin;
    }
    d->clipx = 0;
    f->nv += n;
    memcpy(d->mvp, mvp, 16 * sizeof(float));
    d->tex = tex;
    d->tex0 = tex0;
    d->prim = prim;
    d->layer = sLayer;
    d->post = 0;
    d->stat = 0;
    d->flat = sIn2D;
    return 1;
}

void glr_strip(const float mvp[16], int n, const float *xyzw, const float *st, const uint8_t *rgba,
               const void *tex, uint64_t tex0, uint32_t prim) {
    GlrFrame *f = &sFrames[sBuilding];

    if (f->nd + 1 > f->capd) {
        f->capd = f->capd * 2 + 256;
        f->d = realloc(f->d, f->capd * sizeof(GlrDraw));
    }
    if (strip_fill(f, &f->d[f->nd], mvp, n, xyzw, st, rgba, tex, tex0, prim)) {
        f->nd++;
    }
}

/* (Vita) lugares guardados no quadro, na ordem de agora, para desenhos que chegam depois (as
 * personagens calculadas em paralelo): ate la sao passos vazios (POST_NOP) */
int glr_reserve(int k) {
    GlrFrame *f = &sFrames[sBuilding];
    int first = f->nd, i;

    if (f->nd + k > f->capd) {
        f->capd = (f->nd + k) * 2 + 256;
        f->d = realloc(f->d, f->capd * sizeof(GlrDraw));
    }
    for (i = 0; i < k; i++) {
        GlrDraw *d = &f->d[first + i];

        memset(d, 0, sizeof(*d));
        d->post = POST_NOP;
        d->layer = sLayer;
    }
    f->nd += k;
    return first;
}

/* (Vita) a tira no lugar guardado `slot` (camada `layer`); clipx: o recorte do PS2 na GPU */
void glr_strip_slot(int slot, int layer, int clipx, const float mvp[16], int n, const float *xyzw, const float *st,
                    const uint8_t *rgba, const void *tex, uint64_t tex0, uint32_t prim) {
    GlrFrame *f = &sFrames[sBuilding];
    GlrDraw *d;
    int keepL = sLayer, keep2D = sIn2D;

    if (slot < 0 || slot >= f->nd || f->d[slot].post != POST_NOP) {
        return;
    }
    d = &f->d[slot];
    sLayer = layer;
    sIn2D = 0;
    if (strip_fill(f, d, mvp, n, xyzw, st, rgba, tex, tex0, prim)) {
        d->clipx = clipx;
    } else {
        memset(d, 0, sizeof(*d));
        d->post = POST_NOP;
        d->layer = layer;
    }
    sLayer = keepL;
    sIn2D = keep2D;
}

/* ---- (Vita) geometria fixa do cenario: guardada uma vez numa "arena" e reaproveitada ----
 * O cenario manda as mesmas tiras (dados do arquivo da sala) todo quadro. Cada tira entra uma vez
 * numa arena (vertices + indices absolutos); a thread de video envia a arena para a GPU quando ela
 * muda (ao entrar numa sala). Conferida por uma amostra do conteudo de cada tira. Todos os desenhos
 * do cenario usam o mesmo buffer, e tiras vizinhas com o mesmo estado viram um desenho so. */
typedef struct GlrStatic {
    const float *xyz;
    const void *st;
    const uint8_t *rgba;
    int n;
    uint32_t check;
    int vbase, ifirst, nix;
    float bb[6];   /* (Vita) a caixa da tira (x, y, z minimos e maximos) */
    int amin;      /* (Vita) o menor alfa dos vertices */
    struct GlrStatic *next;
} GlrStatic;

#define GLR_STATIC_HASH 4096
#define GLR_ARENA_MAX_V 450000
static GlrStatic *sStatic[GLR_STATIC_HASH];
static GlrVertex *sArenaV;
static uint32_t *sArenaI;
static int sArenaNV, sArenaNI, sArenaCapV, sArenaCapI;
static unsigned sArenaVersion = 1, sStaticDeadSerial;
static int sArenaReset;
/* (Vita) o que mudou na arena desde o ultimo envio (vertices e indices, [lo, hi)); o novo do fim e
 * enviado num pedaco novo, so o que foi reescrito no meio reenvia o pedaco dele */
static int sDirtyV0 = 0x7FFFFFFF, sDirtyV1, sDirtyI0 = 0x7FFFFFFF, sDirtyI1;
unsigned glr_vita_static_builds;

static uint32_t static_check(const float *xyz, const float *st, const uint8_t *rgba, int n) {
    uint32_t c = 2166136261u;
    int k, step = n > 8 ? n / 8 : 1;

    for (k = 0; k < n; k += step) {
        uint32_t w[4];

        memcpy(w, xyz + k * 4, 16);
        c = (c ^ w[0]) * 16777619u; c = (c ^ w[1]) * 16777619u; c = (c ^ w[2]) * 16777619u; c = (c ^ w[3]) * 16777619u;
        memcpy(w, rgba + k * 4, 4);
        c = (c ^ w[0]) * 16777619u;
        memcpy(w, st + k * 2, 8);
        c = (c ^ w[0]) * 16777619u; c = (c ^ w[1]) * 16777619u;
    }
    return c;
}

/* (sob glr_lock) os vertices em vbase e os indices em ifirst (ou no fim, se nao couberem) */
static void static_fill(GlrStatic *e, const float *xyzw, const float *st, const uint8_t *rgba, int n) {
    int i, cnt = 0, max = (n - 2) * 3;
    uint32_t *ix;

    e->bb[0] = e->bb[1] = e->bb[2] = 1e30f;
    e->bb[3] = e->bb[4] = e->bb[5] = -1e30f;
    for (i = 0; i < n; i++) {
        GlrVertex *v = &sArenaV[e->vbase + i];
        int c;

        for (c = 0; c < 3; c++) {
            float q = xyzw[i * 4 + c];

            e->bb[c] = q < e->bb[c] ? q : e->bb[c];
            e->bb[3 + c] = q > e->bb[3 + c] ? q : e->bb[3 + c];
        }
        memcpy(&v->x, xyzw + i * 4, 16);
        v->s = st[i * 2];
        v->t = st[i * 2 + 1];
        memcpy(v->rgba, rgba + i * 4, 4);
        v->pad = 0;
    }
    e->amin = 255;
    for (i = 0; i < n; i++) {
        if (rgba[i * 4 + 3] < e->amin) e->amin = rgba[i * 4 + 3];
    }
    for (i = 2; i < n; i++) {
        uint32_t flags;

        memcpy(&flags, &xyzw[i * 4 + 3], 4);
        cnt += !(flags & 0x8000);
    }
    cnt *= 3;
    if (cnt > e->nix) {   /* (novo, ou mais triangulos que antes) */
        if (sArenaNI + max > sArenaCapI) {
            sArenaCapI = (sArenaNI + max) * 2 + 65536;
            sArenaI = realloc(sArenaI, (size_t)sArenaCapI * sizeof(uint32_t));
        }
        e->ifirst = sArenaNI;
        sArenaNI += cnt;
    }
    ix = sArenaI + e->ifirst;
    for (i = 2; i < n; i++) {
        uint32_t flags;

        memcpy(&flags, &xyzw[i * 4 + 3], 4);
        if (flags & 0x8000) {
            continue;
        }
        ix[0] = (uint32_t)(e->vbase + i - 2);
        ix[1] = (uint32_t)(e->vbase + i - 1);
        ix[2] = (uint32_t)(e->vbase + i);
        ix += 3;
    }
    e->nix = cnt;
    if (e->vbase < sDirtyV0) sDirtyV0 = e->vbase;
    if (e->vbase + n > sDirtyV1) sDirtyV1 = e->vbase + n;
    if (e->ifirst < sDirtyI0) sDirtyI0 = e->ifirst;
    if (e->ifirst + cnt > sDirtyI1) sDirtyI1 = e->ifirst + cnt;
    sArenaVersion++;
}

void glr_strip_static(const float mvp[16], int n, const float *xyzw, const float *st, const uint8_t *rgba,
                      const void *tex, uint64_t tex0, uint32_t prim) {
    GlrFrame *f = &sFrames[sBuilding];
    uint32_t h, check;
    GlrStatic *e;
    GlrDraw *d;

    if (n < 3) {
        return;
    }
    h = (((uint32_t)(uintptr_t)xyzw >> 4) ^ ((uint32_t)(uintptr_t)st >> 6) ^ (uint32_t)n * 2654435761u) & (GLR_STATIC_HASH - 1);
    for (e = sStatic[h]; e != NULL; e = e->next) {
        if (e->xyz == xyzw && e->st == (const void *)st && e->rgba == rgba && e->n == n) {
            break;
        }
    }
    check = static_check(xyzw, st, rgba, n);
    if (e == NULL) {
        glr_lock();
        if (sArenaNV + n > GLR_ARENA_MAX_V) {   /* arena cheia (varias salas): recomeca do zero */
            int k;

            for (k = 0; k < GLR_STATIC_HASH; k++) {
                while (sStatic[k] != NULL) {
                    GlrStatic *x = sStatic[k];

                    sStatic[k] = x->next;
                    free(x);
                }
            }
            sArenaNV = sArenaNI = 0;
            sStaticDeadSerial = sFrameSerial;   /* quadros ate o proximo nao desenham o cenario antigo */
            sArenaReset = 1;
            sArenaVersion++;
        }
        if (sArenaNV + n > sArenaCapV) {
            sArenaCapV = (sArenaNV + n) * 2 + 32768;
            if (sArenaCapV > GLR_ARENA_MAX_V) sArenaCapV = GLR_ARENA_MAX_V;
            sArenaV = realloc(sArenaV, (size_t)sArenaCapV * sizeof(GlrVertex));
        }
        e = calloc(1, sizeof(*e));
        e->xyz = xyzw;
        e->st = st;
        e->rgba = rgba;
        e->n = n;
        e->vbase = sArenaNV;
        sArenaNV += n;
        e->next = sStatic[h];
        sStatic[h] = e;
        static_fill(e, xyzw, st, rgba, n);
        e->check = check;
        glr_unlock();
    } else if (e->check != check) {   /* mudou: reescreve no mesmo lugar */
        glr_lock();
        static_fill(e, xyzw, st, rgba, n);
        e->check = check;
        glr_unlock();
    }
    if (e->nix == 0) {
        return;
    }
    if (f->nd + 1 > f->capd) {
        f->capd = f->capd * 2 + 256;
        f->d = realloc(f->d, f->capd * sizeof(GlrDraw));
    }
    d = &f->d[f->nd++];
    memset(d, 0, sizeof(*d));
    d->stat = 1;
    d->vamin = e->amin;
    d->ifirst = e->ifirst;
    d->n = e->nix;
    memcpy(d->mvp, mvp, sizeof(d->mvp));
    d->tex = tex;
    d->tex0 = tex0;
    d->prim = prim;
    d->layer = sLayer;
    {   /* (Vita) os 8 cantos da caixa dentro de |x|, |y|, |z| <= w (o recorte do PS2)? senao, recorte por triangulo */
        int k, inside = 1;

        for (k = 0; k < 8 && inside; k++) {
            float x = e->bb[(k & 1) ? 3 : 0], y = e->bb[(k & 2) ? 4 : 1], z = e->bb[(k & 4) ? 5 : 2];
            float cx = mvp[0] * x + mvp[4] * y + mvp[8] * z + mvp[12];
            float cy = mvp[1] * x + mvp[5] * y + mvp[9] * z + mvp[13];
            float cz = mvp[2] * x + mvp[6] * y + mvp[10] * z + mvp[14];
            float cw = mvp[3] * x + mvp[7] * y + mvp[11] * z + mvp[15];

            inside = cx <= cw && cx >= -cw && cy <= cw && cy >= -cw && cz <= cw && cz >= -cw;
        }
        d->clipx = !inside;
    }
}

void glr_prim2d(int layer, int kind, int n, const float *xy, const float *st, const uint8_t *rgba, const void *tex,
                int csa, uint32_t prim) {
    /* identity: the vertex shader takes PS2 clip space (GS units around 2048 / 2047), z 1 the
     * nearest; GL samples pixels at their centres (+0.5), the GS at whole coordinates */
    static const float kIdentity[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    static const float kNoSt[8] = {0};
    float xyzw[64][4], tst[64][2];
    uint8_t trgba[64][4];
    uint64_t tex0 = 1ull << 34 | (uint64_t)(csa & 0x1F) << 56;
    int k, keep = sLayer;

    prim = (tex != NULL ? 0x10 : 0) | (prim & ~0x10u) | GLR_PRIM_NOZW | GLR_PRIM_NOZT;
    if (n < 3 || n > 64) {
        return;
    }
    for (k = 0; k < n; k++) {
        xyzw[k][0] = (xy[k * 2] + 0.5f - 256.0f) / 2047.0f;
        xyzw[k][1] = (xy[k * 2 + 1] + 0.5f - 224.0f) / 2047.0f;
        xyzw[k][2] = 1.0f;
        xyzw[k][3] = 0.0f;   /* (flags: drawn) */
        tst[k][0] = tex != NULL ? st[k * 2] : 0.0f;
        tst[k][1] = tex != NULL ? st[k * 2 + 1] : 0.0f;
        memcpy(trgba[k], rgba + k * 4, 4);
    }
    if (layer >= 0) {   /* (-1: the layer being drawn, for drawers run by the renderer) */
        sLayer = layer;
    }
    {   /* (Vita) widescreen: todo o 2D fica em 4:3 no meio (2), para as pecas de uma tela (fundo, molduras,
         * botoes, texto) continuarem alinhadas; so as cores lisas de lado a lado (fades, escurecer a tela)
         * esticam (1). As faixas pretas das cenas (56 pixels em cima e embaixo) saem em widescreen. */
        float mn = 1e9f, mx = -1e9f, my = 1e9f, My = -1e9f;
        int black = 1;

        for (k = 0; k < n; k++) {
            mn = xy[k * 2] < mn ? xy[k * 2] : mn;
            mx = xy[k * 2] > mx ? xy[k * 2] : mx;
            my = xy[k * 2 + 1] < my ? xy[k * 2 + 1] : my;
            My = xy[k * 2 + 1] > My ? xy[k * 2 + 1] : My;
            black &= rgba[k * 4] < 8 && rgba[k * 4 + 1] < 8 && rgba[k * 4 + 2] < 8 && rgba[k * 4 + 3] >= 0x70;
        }
        if (glr_wide_now() && tex == NULL && black && mn <= 0.0f && mx >= 512.0f &&
            ((my <= 0.0f && My >= 55.0f && My <= 57.0f) || (my >= 391.0f && my <= 393.0f && My >= 448.0f))) {
            sLayer = keep;
            return;
        }
        sIn2D = (mn <= 8.0f && mx >= 504.0f && tex == NULL) ? 1 : 2;
    }
    if (kind == GLR_2D_FAN) {   /* each triangle (0, k - 1, k) as its own strip */
        for (k = 2; k < n; k++) {
            float fx[3][4];
            float fs[3][2];
            uint8_t fc[3][4];
            int j, idx[3] = {0, k - 1, k};

            for (j = 0; j < 3; j++) {
                memcpy(fx[j], xyzw[idx[j]], sizeof(fx[j]));
                memcpy(fs[j], tst[idx[j]], sizeof(fs[j]));
                memcpy(fc[j], trgba[idx[j]], sizeof(fc[j]));
            }
            glr_strip(kIdentity, 3, &fx[0][0], &fs[0][0], &fc[0][0], tex, tex0, prim);
        }
    } else {
        glr_strip(kIdentity, n, &xyzw[0][0], tex != NULL ? &tst[0][0] : kNoSt, &trgba[0][0], tex, tex0, prim);
    }
    sIn2D = 0;
    sLayer = keep;
}

/* a draw path that still builds PS2 packets only: reported once, drawn as nothing */
void glr_todo(const char *what) {
    static const char *seen[64];
    static int n;
    int i;

    for (i = 0; i < n; i++) {
        if (seen[i] == what) {
            return;
        }
    }
    if (n < 64) {
        seen[n++] = what;
    }
    fprintf(stderr, "glr: %s not drawn with OpenGL yet\n", what);
}

void hg_models_flush(void) __attribute__((weak));
void hg_models_flush(void) {}

void glr_end_frame(void) {
    int k;
    GlrFrame *b;

    hg_models_flush();   /* (Vita) as personagens calculadas em paralelo entram nos lugares guardados */

    glr_lock();
    sFrameSerial++;
    if (sReady >= 0) {
        glr_vita_dropped++;   /* o video nao pegou o anterior a tempo: fica so o mais novo */
    }
    sReady = sBuilding;
    sFrames[sReady].serial = sFrameSerial;
    for (k = 0; k < 3 && (k == sReady || k == sRendering); k++) {
    }
    sBuilding = k;
    b = &sFrames[sBuilding];
    b->nv = 0;
    b->nix = 0;
    b->nd = 0;
    b->overlay = 0;
    b->tinted[0] = b->tinted[1] = b->tinted[2] = b->tinted[3] = 0;
    b->soft = 0;
    b->shine = 0;
    b->late = 0;
    glr_unlock();
    glr_frame_ready();
}


/* the fading layers: which of 0x0F / 0x1A / 0x23 (-1 none) */
static int tint_index(int layer) {
    return layer == 0x0F ? 0 : layer == 0x1A ? 1 : layer == 0x23 ? 2 : layer == 0x11 ? 3 : -1;
}

void glr_tint_layer(int layer, uint32_t tint) {
    int k = tint_index(layer);

    if (k >= 0) {
        sFrames[sBuilding].tint[k] = tint;
        sFrames[sBuilding].tinted[k] = 1;
    }
}

void glr_late_layer(uint32_t add, uint32_t contrast, int blur) {
    sFrames[sBuilding].late = 1;
    sFrames[sBuilding].lateColor[0] = add;
    sFrames[sBuilding].lateColor[1] = contrast;
    sFrames[sBuilding].lateBlur = blur;
}

void glr_shine_layer(uint32_t rgba) {
    sFrames[sBuilding].shine = 1;
    sFrames[sBuilding].shineColor = rgba;
}

void glr_soft_layer(void) {
    sFrames[sBuilding].soft = 1;
}

void glr_overlay(uint32_t rgba) {
    sFrames[sBuilding].overlay = rgba;
}

static int sGlowClear = 1;   /* clear the glow buffer at the next present */

/* a pass over the frame, in `layer` */
static GlrDraw *put_post(int kind, int layer, uint64_t rgba, uint32_t args) {
    GlrFrame *f = &sFrames[sBuilding];
    GlrDraw *d;

    if (f->nd + 1 > f->capd) {
        f->capd = f->capd * 2 + 256;
        f->d = realloc(f->d, f->capd * sizeof(GlrDraw));
    }
    d = &f->d[f->nd++];
    memset(d, 0, sizeof(*d));
    d->post = kind;
    d->layer = layer;
    d->tex0 = rgba;
    d->prim = args;
    return d;
}

/* the fog (func_002BB3E0, which the game draws in its own layer): colours c0 / c1 (low / high
 * word of tex0), view depths in mvp[0] / mvp[1] */
void glr_fog(uint32_t c0, uint32_t c1, float nearZ, float farZ) {
    GlrDraw *d = put_post(POST_FOG, sLayer, c0 | (uint64_t)c1 << 32, 0);

    d->mvp[0] = nearZ;
    d->mvp[1] = farZ;
}

void glr_glow(void) {
    put_post(POST_GLOW, 0x29, 0, 0);   /* the original's packet goes in layer 0x29 */
}

void glr_glow_clear(void) {
    sGlowClear = 1;
}

void glr_bloom(uint32_t rgba, int subtract) {
    put_post(POST_BLOOM, sLayer, rgba, subtract != 0);
}

void glr_vignette(int strength, int offset) {
    put_post(POST_VIGNETTE, 0x2A, (uint32_t)strength, (uint32_t)offset);   /* its packet's layer */
}

/* room 0x61's haze (LightShaft_Draw, its packet's layer 0x2A): phase of the columns' waves, and
 * how far right all of it is moved */
void glr_haze(float phase, float sway) {
    GlrDraw *d = put_post(POST_HAZE, 0x2A, 0, 0);

    d->mvp[0] = phase;
    d->mvp[1] = sway;
    d->mvp[2] = 2.0f;   /* the waves' base strength */
    d->mvp[3] = 0.0f;   /* over the screen at 0x48 */
}

/* as glr_haze, over the screen at `fix` / 128 (Room49Effect_vtable's, Room49Effect_Draw: 0x60) */
void glr_haze_fix(float phase, float sway, int fix) {
    GlrDraw *d = put_post(POST_HAZE, 0x2A, (uint32_t)fix, 0);

    d->mvp[0] = phase;
    d->mvp[1] = sway;
    d->mvp[2] = 2.0f;
    d->mvp[3] = 0.0f;
}

/* the heat haze effect Room92Effect_vtable (Room92Effect_Draw, layer 0x2A): as room 0x61's with the waves'
 * base strength `size` and no sway, over the screen by a horizontal alpha ramp (0x20 at the
 * edges, 0x60 in the middle, halved) */
void glr_haze2(float phase, float size) {
    GlrDraw *d = put_post(POST_HAZE, 0x2A, 0, 0);

    d->mvp[0] = phase;
    d->mvp[1] = 0.0f;
    d->mvp[2] = size;
    d->mvp[3] = 1.0f;
}

/* the panic screens (func_0021E1B0 / func_0021D290 / func_0021D8F0, their packets' layer 0x2A):
 * the negative, the zoom blur, and the threshold overlay (index below `limit` black, else
 * grey 0xC0, over the screen at amount / 2 of 128) */
void glr_negative(void) {
    put_post(POST_NEGATIVE, 0x2A, 0, 0);
}

void glr_zoom_blur(void) {
    put_post(POST_ZOOM_BLUR, 0x2A, 0, 0);
}

void glr_panic(int limit, int amount) {
    put_post(POST_PANIC, 0x2A, (uint32_t)limit, (uint32_t)amount);
}

/* the marker glow (Marker_Draw, layer 0xB): 32 spheres about a point (radius 10 + 0.3 k, the
 * later ones + `jitter`) counted where they show in front of the scene, blurred, and added over
 * the screen in orange at `fix` / 128. The point: game pixels (x, y), view depth z, `scale`
 * game pixels per unit there */
void glr_marker(float x, float y, float z, float scale, float jitter, int fix) {
    GlrDraw *d = put_post(POST_MARKER, 0xB, (uint32_t)fix, 0);

    d->mvp[0] = x;
    d->mvp[1] = y;
    d->mvp[2] = z;
    d->mvp[3] = scale;
    d->mvp[4] = jitter;
}

void glr_dof(float a, float from, float to, float b) {
    GlrDraw *d = put_post(POST_DOF, sLayer, 0, 0);

    d->mvp[0] = a;
    d->mvp[1] = from;
    d->mvp[2] = to;
    d->mvp[3] = b;
}

static int sReflFlip;   /* the reflection's mirror (renderer +0x8C): 0 left / right, 1 top / bottom */

void glr_refl_flip(int flip) {
    sReflFlip = flip;
}

void glr_mask_clear(void) {
    put_post(POST_MASK_CLEAR, sLayer, 0, 0);
}

void glr_refl(int prep, int fix, int flip, int masked, float dx) {
    GlrDraw *d = put_post(POST_REFL, sLayer, (uint32_t)fix, (prep != 0) | (flip != 0) << 1 | (masked != 0) << 2);

    d->mvp[0] = dx;
}

static int sShadowMark = -1, sShadowMarkV, sShadowMarkI;   /* where this shadow's entries began (glr_shadow_cancel) */

void glr_shadow_begin(void) {
    GlrFrame *f = &sFrames[sBuilding];

    sShadowMark = f->nd;
    sShadowMarkV = f->nv;
    sShadowMarkI = f->nix;
    put_post(POST_SHADOW_BEGIN, sLayer, 0, 0);
}

void glr_shadow_cancel(void) {
    GlrFrame *f = &sFrames[sBuilding];

    if (sShadowMark >= 0 && sShadowMark <= f->nd) {
        f->nd = sShadowMark;
        f->nv = sShadowMarkV;
        f->nix = sShadowMarkI;
    }
    sShadowMark = -1;
}

/* a shadow volume quad (4 points in clip space, strip order), counting +1 (`inc`) or -1 */
void glr_shadow_quad(const float *xyz, int inc) {
    static const float kIdentity[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    float xyzw[4][4], st[4][2] = {{0}};
    uint8_t rgba[4][4] = {{0}};
    int k;

    for (k = 0; k < 4; k++) {
        uint32_t flags = k < 2 ? 0x8000 : 0;

        xyzw[k][0] = xyz[k * 3];
        xyzw[k][1] = xyz[k * 3 + 1];
        xyzw[k][2] = xyz[k * 3 + 2];
        memcpy(&xyzw[k][3], &flags, 4);
    }
    glr_strip(kIdentity, 4, &xyzw[0][0], &st[0][0], &rgba[0][0], NULL, 0,
              GLR_PRIM_STENCIL | (inc ? GLR_PRIM_STENCIL_INC : 0));
}

void glr_shadow_fill(float x0, float y0, float x1, float y1, uint32_t rgba) {
    GlrDraw *d = put_post(POST_SHADOW_FILL, sLayer, rgba, 0);

    d->mvp[0] = x0;
    d->mvp[1] = y0;
    d->mvp[2] = x1;
    d->mvp[3] = y1;
    sShadowMark = -1;
}

/* images the game sent to VRAM (renderer +0x40) that it then shows whole: the last one */
static uint32_t sImgAddr = 0xFFFFFFFF;
static uint8_t *sImgPixels;
static int sImgW, sImgH, sImgDirty;
static GLuint sImgTex;

void glr_vram_upload(uint32_t addr, const void *rgba, int w, int h) {
    if (w <= 0 || h <= 0 || w > 1024 || h > 1024) {
        return;
    }
    if (sImgPixels == NULL) {
        sImgPixels = malloc(1024 * 1024 * 4);
    }
    glr_lock();
    memcpy(sImgPixels, rgba, (size_t)w * h * 4);
    sImgAddr = addr;
    sImgW = w;
    sImgH = h;
    sImgDirty = 1;
    glr_unlock();
}

void glr_vram_draw(uint32_t addr, int layer) {
    if (addr == sImgAddr) {
        put_post(POST_IMAGE, layer, 0, 0);
    }
}

/* an image sent straight into the frame (address 0x88000, the screen): it replaces it */
void glr_vram_blit(int layer) {
    put_post(POST_IMAGE, layer, 0, 1);
}

void glr_caustic_begin(void) {
    put_post(POST_ALPHA_CLEAR, sLayer, 0, 0);
}

void glr_caustic_glow(int aref) {
    put_post(POST_CAUSTIC, sLayer, 0, (uint32_t)aref);
}

void glr_screen2(uint32_t rgba, int contrast, int blur) {
    put_post(POST_SCREEN2, sLayer, rgba, (contrast != 0) | (blur != 0) << 1);
}

/* ---- textures: decoded from the game's .TEX entries in memory ---- */

/* a .TEX entry (as src/game/renderer.c's TexHeader): the image (rows of w pixels in `psm`)
 * then the CLUT (a 16 x 16 block of `cpsm` colours as uploaded; indexed formats look entries up
 * in the GS's CSM1 order), both from the entry */
typedef struct TexEntry {
    uint8_t psm, cpsm, pad[2];
    uint16_t w, h, imageQwc, clutQwc;
    int32_t data;
} TexEntry;

enum { PSMCT32 = 0x00, PSMCT24 = 0x01, PSMCT16 = 0x02, PSMT8 = 0x13, PSMT4 = 0x14 };

static uint32_t ct16(uint16_t c) {   /* alpha bit set: 0x80 */
    return (uint32_t)(c & 0x1F) << 3 | (uint32_t)((c >> 5) & 0x1F) << 11 | (uint32_t)((c >> 10) & 0x1F) << 19 |
           (c & 0x8000 ? 0x80000000u : 0);
}

/* palette entry i of n (16-colour palettes: palette `csa` of those in the 16-wide CLUT image,
 * each an 8 x 2 block) */
static uint32_t clut_entry(const TexEntry *t, const uint8_t *clut, int i, int n, int csa) {
    int x, y, k;

    if (n == 256) {   /* CSM1: entries 8..15 and 16..23 of each 32 swapped */
        x = i % 8 + ((i / 16) % 2) * 8;
        y = (i / 32) * 2 + (i / 8) % 2;
    } else {
        x = (i & 7) + (csa & 1) * 8;
        y = (i >> 3) + (csa >> 1) * 2;
    }
    k = y * 16 + x;
    if (t->cpsm == PSMCT16) {
        return k * 2 < t->clutQwc * 16 ? ct16((uint16_t)(clut[k * 2] | clut[k * 2 + 1] << 8)) : 0;
    }
    if (k * 4 >= t->clutQwc * 16) {
        return 0;
    }
    return (uint32_t)clut[k * 4] | (uint32_t)clut[k * 4 + 1] << 8 | (uint32_t)clut[k * 4 + 2] << 16 |
           (uint32_t)clut[k * 4 + 3] << 24;
}

/* RGBA8 texels (alpha as the GS keeps it, 0x80 = 1.0); 0 for a format not handled */
static int tex_decode(const TexEntry *t, uint32_t *out, int csa) {
    const uint8_t *img = (const uint8_t *)t + t->data, *clut = img + t->imageQwc * 16;
    uint32_t pal[256];
    int w = t->w, h = t->h, i, n;

    switch (t->psm) {
    case PSMT8:
    case PSMT4:
        n = t->psm == PSMT8 ? 256 : 16;
        for (i = 0; i < n; i++) {
            pal[i] = clut_entry(t, clut, i, n, csa);
        }
        for (i = 0; i < w * h; i++) {
            out[i] = t->psm == PSMT8 ? pal[img[i]] : pal[(img[i >> 1] >> ((i & 1) * 4)) & 0xF];
        }
        return 1;
    case PSMCT32:
        memcpy(out, img, (size_t)w * h * 4);
        return 1;
    case PSMCT24:
        for (i = 0; i < w * h; i++) {
            out[i] = (uint32_t)img[i * 3] | (uint32_t)img[i * 3 + 1] << 8 | (uint32_t)img[i * 3 + 2] << 16 | 0x80000000u;
        }
        return 1;
    case PSMCT16:
        for (i = 0; i < w * h; i++) {
            out[i] = ct16((uint16_t)(img[i * 2] | img[i * 2 + 1] << 8));
        }
        return 1;
    }
    return 0;
}

typedef struct GlrTex {
    const TexEntry *entry;   /* NULL: free */
    uint32_t check;          /* the entry's contents when decoded (a room's file reloads in place) */
    int csa;                 /* its palette (16-colour textures) */
    GLuint tex;
    uint32_t k2;             /* (Vita) a second, denser hash (the cache across rooms) */
    TexEntry cw;             /* (Vita) the header when decoded (the entry itself gets overwritten) */
} GlrTex;

static GlrTex sTex[1024];
static uint32_t *sTexels;

static uint32_t tex_check(const TexEntry *t) {
    const uint8_t *img = (const uint8_t *)t + t->data;
    uint32_t c = 2166136261u;
    int i;

    for (i = 0; i < 16; i++) {
        c = (c ^ ((const uint8_t *)t)[i]) * 16777619u;
    }
    for (i = 0; i < 64 && i < t->imageQwc * 16; i++) {
        c = (c ^ img[i]) * 16777619u;
    }
    /* (Vita) the whole palette: the same picture with another palette (a room's darker/lighter
     * version) must not pass for the one already decoded */
    {
        const uint8_t *clut = img + t->imageQwc * 16;
        uint32_t k, nc = (uint32_t)t->clutQwc * 16;

        for (k = 0; k + 4 <= nc; k += 4) {
            uint32_t v;

            memcpy(&v, clut + k, 4);
            c = (c ^ v) * 16777619u;
        }
    }
    /* and samples through the whole image and palette: pictures loaded in turn into one buffer
     * (the item tab's) can share their first rows */
    {
        uint32_t n = ((uint32_t)t->imageQwc + t->clutQwc) * 16, k;

        if (n >= 4) {
            for (k = 0; k < 256; k++) {
                uint32_t at = (uint32_t)(((uint64_t)(n - 4) * k) / 255), v;

                memcpy(&v, img + at, 4);
                c = (c ^ v) * 16777619u;
            }
        }
    }
    return c;
}

/* PC approximation of the TVs' live feed (Movie_PageTex0 copies the frame drawn so far, at half
 * size, through palette 3 / 4 into a texture page): a sprite showing glr_screen_copy() gets the
 * screen so far, at 256 x 224 in grey, once a frame. Not the original's palettes. */
static const TexEntry sScreenEntry = {0, 0, {0, 0}, 256, 256, 0, 0, 0};
static GLuint sTvTex, sTvFbo;

const void *glr_screen_copy(void) {
    return &sScreenEntry;
}
