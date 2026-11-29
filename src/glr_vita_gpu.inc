/* ======================= parte de GPU (vitaGL) ======================= */

#define GLR_WIDTH 640
#define GLR_HEIGHT 448
#define GLR_GLOW_W 128
#define GLR_GLOW_H 112
#define GLR_HALF_W 256
#define GLR_HALF_H 224

/* um alvo de desenho: textura + framebuffer + tamanho (+ se tem Z/stencil) */
typedef struct Tgt {
    GLuint tex, fbo;
    int w, h, ds;
} Tgt;

static Tgt tPanel, tBloom;   /* tBloom: o brilho da meia tela, guardado de um quadro para o outro */
static int sBloomPend, sBloomSub;   /* (Vita) a soma do brilho na tela fica para a proxima vez que se desenha no quadro */
static uint32_t sBloomRgba, sBloomSig;
static unsigned sBloomFrame = 0xFFFFFFF0u;
static int glr_wide_now(void);
static int sPanelDirty = 1;
static Tgt tColor, tCopy, tHalf[3], tGlowB, tGlowA, tGlowFull, tVD, tRefl, tReflPrep, tMask, tShadow, tTintHalf,
    tSoft, tTv, tImg;
static GLuint sSceneDS, sReflDS;   /* Z/stencil da cena (compartilhado) e o do reflexo */
static GLuint sQuadVbo, sVbo, sIbo;
static int sZRemap;               /* (autoteste) a GPU recorta z < 0: z do GL [-w,w] levado a [0,w] */
static int sAttr = -1;             /* 0: vertices da cena, 1: quad */
static int sScale = 1, sWantScale = 1;
static int sStretch;               /* tela cheia esticada (config.txt "tela=esticada") */
static int sNoFx;                  /* config.txt "efeitos=desligados": sem os passos sobre o quadro (teste) */
static int sWide = 1;              /* tela=widescreen (padrao): 16:9 de verdade, o 3D ve mais dos lados */
/* neblina no shader: o passo de neblina do quadro (o primeiro na ordem) e se o desenho atual vem antes dele */
static const GlrDraw *sFogDraw;
static float sFogC0[4], sFogC1[4], sFogNear, sFogFar;
static int sFogOn;
static int sOk;

/* ---------------- shaders ---------------- */

static int sShaderErrors;

static GLuint shader_cg(GLenum type, const char *src, const char *what) {
    /* CG: tipo proprio do vitaGL (com GL_VERTEX_SHADER ele trataria o texto como GLSL) */
    GLuint s = glCreateShader(type == GL_VERTEX_SHADER ? GL_CG_VERTEX_SHADER_EXT : GL_CG_FRAGMENT_SHADER_EXT);
    GLint ok = 0;

    glShaderSource(s, 1, &src, NULL);
    glCompileShader(s);
    glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[2048];
        GLsizei n = 0;

        log[0] = 0;
        glGetShaderInfoLog(s, sizeof(log) - 1, &n, log);
        log[n > 0 && n < (GLsizei)sizeof(log) ? n : 0] = 0;
        if (sShaderErrors++ < 40) {
            hg_vita_log("[erro shader] %s nao compilou:\n%s\n--- fonte ---\n%s\n--- fim ---\n", what, log, src);
        }
        glDeleteShader(s);
        return 0;
    }
    return s;
}

/* os atributos: 0 posicao, 1 st, 2 cor */
static GLuint link_prog(GLuint vs, GLuint fs, int quad, const char *what) {
    GLuint p;
    GLint ok = 0;

    if (!vs || !fs) {
        return 0;
    }
    p = glCreateProgram();
    glAttachShader(p, vs);
    glAttachShader(p, fs);
    if (quad) {
        glBindAttribLocation(p, 0, "aPos");
    } else {
        glBindAttribLocation(p, 0, "aPos");
        glBindAttribLocation(p, 1, "aSt");
        glBindAttribLocation(p, 2, "aCol");
    }
    glLinkProgram(p);
    glGetProgramiv(p, GL_LINK_STATUS, &ok);
    if (!ok) {
        hg_vita_log("[erro shader] %s nao linkou\n", what);
        return 0;
    }
    return p;
}

#include <sys/stat.h>
#ifndef HG_DEFAULT_DATA
#define HG_DEFAULT_DATA "ux0:data/hg"
#endif
/* (Vita) cache dos programas ja compilados (ux0:data/hg/shaders): so a 1a vez compila (lento no Vita) */
static uint32_t fnv(const char *t, uint32_t h) {
    while (*t) {
        h = (h ^ (uint8_t)*t++) * 16777619u;
    }
    return h;
}
static uint32_t sMeshVsH, sMeshVsZH, sQuadVsH;
static int sCacheHits, sCacheMiss;
static uint8_t *sBinBuf;
#define BINBUF_SZ (512 * 1024)
static GLuint cached_prog(GLuint vs, uint32_t vsh, const char *fsrc, int quad, const char *what) {
    char path[128];
    uint32_t h1 = fnv(fsrc, vsh), h2 = fnv(fsrc, vsh ^ 0x9E3779B9u);
    FILE *f;
    GLuint p, fs;
    GLint ok = 0;

#ifndef GLR_HOSTCHECK
    if (sBinBuf == NULL) {
        sBinBuf = malloc(BINBUF_SZ);
    }
#endif
    snprintf(path, sizeof(path), "%s/shaders/%08x%08x.bin", HG_DEFAULT_DATA, (unsigned)h1, (unsigned)h2);
    f = sBinBuf != NULL ? fopen(path, "rb") : NULL;
    if (f != NULL) {
        long n = (long)fread(sBinBuf, 1, BINBUF_SZ, f);

        fclose(f);
        if (n > 64 && n < BINBUF_SZ) {
            p = glCreateProgram();
            glProgramBinary(p, 0, sBinBuf, (GLsizei)n);
            glGetProgramiv(p, GL_LINK_STATUS, &ok);
            if (ok) {
                sCacheHits++;
                return p;
            }
            glDeleteProgram(p);
        }
        remove(path);
        hg_vita_log("[render] cache de shader invalido (%s), compilando de novo\n", what);
    }
    hg_vita_log("[render] compilando shader %s\n", what);
    fs = shader_cg(GL_FRAGMENT_SHADER, fsrc, what);
    p = link_prog(vs, fs, quad, what);
    if (p != 0 && sBinBuf != NULL) {
        GLsizei len = 0;
        GLenum fmt = 0;

        sCacheMiss++;
        glGetProgramBinary(p, BINBUF_SZ, &len, &fmt, sBinBuf);
        if (len > 64 && len < BINBUF_SZ) {
            char dir[96];

            snprintf(dir, sizeof(dir), "%s/shaders", HG_DEFAULT_DATA);
            mkdir(dir, 0777);
            f = fopen(path, "wb");
            if (f != NULL) {
                fwrite(sBinBuf, 1, (size_t)len, f);
                fclose(f);
            }
        }
    }
    return p;
}

static GLuint sCurProg;
static void use(GLuint p) {
    if (p != sCurProg) {
        glUseProgram(p);
        sCurProg = p;
    }
}

/* posicao: PS2 clip space (GS 4096 x 4096, -1..1 = 2048 -+ 2047; a tela e os 512 x 448 do meio,
 * y para baixo, z maior = mais perto). uClip: 2,2 amplia a geometria de meia escala (sombras) */
static const char *kMeshVs =
    "void main(float4 aPos, float2 aSt, float4 aCol,\n"
    "  uniform float4 uM0, uniform float4 uM1, uniform float4 uM2, uniform float4 uM3, uniform float2 uClip, uniform float uClipX,\n"
    "  float4 out oPos : POSITION, float2 out vSt : TEXCOORD0, float4 out vCol : TEXCOORD1, float out vDepth : TEXCOORD2,\n"
    "  float out vClipO : TEXCOORD3) {\n"
    "  float4 p = aPos.x * uM0 + aPos.y * uM1 + aPos.z * uM2 + uM3;\n"
    "  vDepth = p.w;\n"
    /* (Vita) o recorte do PS2 (triangulo inteiro some se um vertice passa de |x|,|y|,|z| <= w): o vertice
     * de fora marca 1, o triangulo todo fica > 0 e o shader de cor descarta (antes: na CPU, ~7 ms) */
    "  vClipO = (abs(p.x) > p.w || abs(p.y) > p.w || abs(p.z) > p.w) ? uClipX : 0.0;\n"
    "  oPos = float4(p.x * (2047.0 / 256.0) * uClip.x, -p.y * (2047.0 / 224.0) * uClip.y, -p.z, p.w);\n"
    "ZREMAP"
    "  vCol = aCol * (255.0 / 128.0);\n"
    "  vSt = aSt;\n"
    "}\n";

/* variantes do shader de cor: tm 0 sem textura, 1 modula, 2 decal; tcc; keepA; vd: em vez da
 * cor, grava a profundidade de visao codificada (passo de profundidade) */
static GLuint sMeshVs, sMeshVsZ, sMeshProg[3][2][2][3];

static const char *mesh_vs_src(int zremap) {
    static char buf[2][1400];
    char *b = buf[zremap];
    const char *at = strstr(kMeshVs, "ZREMAP");
    size_t head = (size_t)(at - kMeshVs);

    memcpy(b, kMeshVs, head);
    b[head] = 0;
    if (zremap) {
        strcat(b, "  oPos.z = (oPos.z + oPos.w) * 0.5;\n");
    }
    strcat(b, at + 6);
    return b;
}
static unsigned char sMeshTried[3][2][2][3];   /* (o vitaGL numera programas a partir de 1: nada de valor "sentinela") */
static GLint sMeshLoc[3][2][2][3][12];
static float sMeshUV[3 * 2 * 2 * 3][12][4];
static unsigned char sMeshUOk[3 * 2 * 2 * 3][12];   /* uM0..uM3, uClip, uFba, uFixMul, uAlphaSet, neblina */
enum { ML_M0, ML_M1, ML_M2, ML_M3, ML_CLIP, ML_FBA, ML_FIX, ML_ASET, ML_FOG0, ML_FOG1, ML_FOGP, ML_CLIPX };

static GLuint mesh_prog(int tm, int tcc, int keepa, int vd) {
    char src[2600];
    GLuint *pp, fs;
    GLint *loc;
    int n = 0;

    if (tm == 0) {
        tcc = keepa = 0;
    }
    pp = &sMeshProg[tm][tcc][keepa][vd];
    loc = sMeshLoc[tm][tcc][keepa][vd];
    if (sMeshTried[tm][tcc][keepa][vd]) {
        return *pp;
    }
    sMeshTried[tm][tcc][keepa][vd] = 1;
    n += snprintf(src + n, sizeof(src) - n,
                  "float4 main(float2 vSt : TEXCOORD0, float4 vCol : TEXCOORD1, float vDepth : TEXCOORD2,%s\n"
                  "  uniform sampler2D uTex, uniform float uFba, uniform float3 uFixMul, uniform float uAlphaSet,\n"
                  "  uniform float4 uFogC0, uniform float4 uFogC1, uniform float4 uFogP) : COLOR {\n"
                  "%s"
                  "  float4 c = vCol;\n", vd != 2 ? " float vClipO : TEXCOORD3," : "",
                  vd != 2 ? "  if (vClipO > 0.0) discard;\n" : "");
    if (tm != 0) {
        n += snprintf(src + n, sizeof(src) - n, "  float4 t = tex2D(uTex, vSt);\n  t.a *= 255.0 / 128.0;\n");
        n += snprintf(src + n, sizeof(src) - n, tm == 1 ? "  c.rgb = c.rgb * t.rgb;\n" : "  c.rgb = t.rgb;\n");
        if (tcc) {
            n += snprintf(src + n, sizeof(src) - n, tm == 1 ? "  c.a = c.a * t.a;\n" : "  c.a = t.a;\n");
        }
        if (vd == 2) {
            /* (Vita) desenho opaco com textura sem buracos: sem discard (a GPU do Vita esconde o que fica atras) */
        } else if (keepa) {
            if (tcc) {
                n += snprintf(src + n, sizeof(src) - n, "  if (t.a < 1.0 / 255.0) discard;\n");
            }
        } else {
            n += snprintf(src + n, sizeof(src) - n, "  if (c.a < 1.0 / 255.0) discard;\n");
        }
    }
    if (vd == 1) {   /* profundidade de visao: log2(d+1)/32 em 24 bits, alfa 1 = desenhado */
        n += snprintf(src + n, sizeof(src) - n,
                      "  float v = min(log2(max(vDepth, 0.0) + 1.0) / 32.0, 0.99999);\n"
                      "  float3 e = frac(v * float3(1.0, 255.0, 65025.0));\n"
                      "  e -= e.yzz * float3(1.0 / 255.0, 1.0 / 255.0, 0.0);\n"
                      "  return float4(e, 1.0);\n}\n");
    } else {
        n += snprintf(src + n, sizeof(src) - n,
                      "  c = saturate(c);\n"
                      "  if (uFba > 0.5) c.a = 1.0;\n"
                      /* a neblina do quadro, aqui mesmo (o PC faz um passo depois, pela profundidade de cada
                       * pixel): uFogP = perto, longe, modo (1 opaco, 2 mistura, 3 soma/subtracao) */
                      "  if (uFogP.z > 0.5 && vDepth > uFogP.x) {\n"
                      "    float4 fc = lerp(uFogC0, uFogC1, saturate((vDepth - uFogP.x) / (uFogP.y - uFogP.x)));\n"
                      "    float fa = saturate(fc.a / 128.0) * uFogP.w;\n"
                      "    if (uFogP.z > 2.5) c.rgb *= 1.0 - fa;\n"
                      "    else c.rgb = lerp(c.rgb, fc.rgb / 255.0, fa);\n"
                      "    if (uFogP.z < 1.5) c.a = fa;\n"
                      "  }\n"
                      "  c.rgb *= uFixMul;\n"
                      "  if (uAlphaSet >= 0.0) c.a = uAlphaSet;\n"
                      "  return c;\n}\n");
    }
    {
        char what[64];

        snprintf(what, sizeof(what), "cena tm%d tcc%d keepa%d vd%d", tm, tcc, keepa, vd);
        (void)fs;
        *pp = cached_prog(sZRemap ? sMeshVsZ : sMeshVs, sZRemap ? sMeshVsZH : sMeshVsH, src, 0, what);
    }
    if (*pp == 0) {
        return 0;
    }
    use(*pp);
    memset(sMeshUOk[(int)((loc - &sMeshLoc[0][0][0][0][0]) / 12)], 0, 12);
    loc[ML_M0] = glGetUniformLocation(*pp, "uM0");
    loc[ML_M1] = glGetUniformLocation(*pp, "uM1");
    loc[ML_M2] = glGetUniformLocation(*pp, "uM2");
    loc[ML_M3] = glGetUniformLocation(*pp, "uM3");
    loc[ML_CLIP] = glGetUniformLocation(*pp, "uClip");
    loc[ML_FBA] = glGetUniformLocation(*pp, "uFba");
    loc[ML_FIX] = glGetUniformLocation(*pp, "uFixMul");
    loc[ML_ASET] = glGetUniformLocation(*pp, "uAlphaSet");
    loc[ML_FOG0] = glGetUniformLocation(*pp, "uFogC0");
    loc[ML_FOG1] = glGetUniformLocation(*pp, "uFogC1");
    loc[ML_FOGP] = glGetUniformLocation(*pp, "uFogP");
    loc[ML_CLIPX] = glGetUniformLocation(*pp, "uClipX");
    {
        GLint t = glGetUniformLocation(*pp, "uTex");

        if (t >= 0) {
            glUniform1i(t, 0);
        }
    }
    return *pp;
}

/* quad de tela cheia: vFrag = o gl_FragCoord do GL (pixel + 0,5, de baixo para cima) */
static const char *kQuadVs =
    "void main(float2 aPos, uniform float4 uVp,\n"
    "  float4 out oPos : POSITION, float2 out vUv : TEXCOORD0, float2 out vFrag : TEXCOORD1) {\n"
    "  oPos = float4(aPos, 0.0, 1.0);\n"
    "  vUv = aPos * 0.5 + 0.5;\n"
    "  vFrag = vUv * uVp.zw + uVp.xy;\n"
    "}\n";

/* os passos sobre o quadro, na aritmetica de 8 bits do GS (ver glr.c do OpenHuey, kPostFs) */
static const char *kPostHead =
    "uniform sampler2D uTex;\n"
    "uniform sampler2D uTex1;\n"
    "uniform sampler2D uTex2;\n"
    "uniform float4 uColor;\n"
    "uniform float4 uColor2;\n"
    "uniform float2 uRange;\n"
    "uniform float uS;\n"
    "uniform float4 uBand;\n"
    "uniform float2 uOff;\n"
    "uniform float uFix;\n"
    "uniform float2 uSz0;\n"
    "uniform float2 uSz1;\n"
    "uniform float2 uSz2;\n"
    "float4 rnd4(float4 x) { return floor(x + 0.5); }\n"
    "float rnd1(float x) { return floor(x + 0.5); }\n"
    "float trunc1(float x) { return x < 0.0 ? ceil(x) : floor(x); }\n"
    "float4 fetch0(float2 p) { return tex2D(uTex, (p + 0.5) / uSz0); }\n"
    "float4 fetch1(float2 p) { return tex2D(uTex1, (p + 0.5) / uSz1); }\n"
    "float4 fetch2(float2 p) { return tex2D(uTex2, (p + 0.5) / uSz2); }\n"
    "float4 at0(float2 p) {\n"
    "  if (p.x < 0.0 || p.y < 0.0 || p.x >= uSz0.x || p.y >= uSz0.y) return float4(0.0, 0.0, 0.0, 0.0);\n"
    "  return rnd4(fetch0(p) * 255.0);\n"
    "}\n"
    "float4 at1(float2 p) {\n"
    "  if (p.x < 0.0 || p.y < 0.0 || p.x >= uSz1.x || p.y >= uSz1.y) return float4(0.0, 0.0, 0.0, 0.0);\n"
    "  return rnd4(fetch1(p) * 255.0);\n"
    "}\n"
    "float vd(float4 e) {\n"   /* profundidade de visao decodificada; nada desenhado: muito longe */
    "  if (e.a < 0.5) return 1e30;\n"
    "  return exp2(dot(e.rgb, float3(1.0, 1.0 / 255.0, 1.0 / 65025.0)) * 32.0) - 1.0;\n"
    "}\n"
    "float2 game_px(float2 fc) { return float2(fc.x * (512.0 / 640.0), 448.0 * uS - fc.y) / uS; }\n"
    "float2 stretch_t(float2 fc, float2 sz) { return ((fc - 0.5) * sz / (float2(640.0, 448.0) * uS) + 0.5) / sz; }\n";

/* corpo de cada modo: p = pixel, fc = gl_FragCoord; termina com "return" ou deixa c em 0..255 */
typedef struct PostMode {
    int mode;
    const char *helpers;
    const char *body;
} PostMode;

static const PostMode kPost[] = {
    {0, "", "float4 b = at0(p); float4 a = floor(b * 0.5); c = b + floor((a - b) * 0.5);"},
    {1, "", "float4 h = rnd4(tex2D(uTex, stretch_t(fc, uSz0)) * 255.0); c = floor(h * 0.5);"},
    {6, "", "float4 h = rnd4(tex2D(uTex, stretch_t(fc, uSz0)) * 255.0); c = floor(floor(h * uColor / 128.0) * uFix / 128.0);"},
    {2, "", "c = at0(float2(floor(p.x * 2.0 * 1.25 * uS), floor((p.y * 2.0 + 1.0) * uS)));\n"
            "  if (uFix < 0.0 && c.a == 0.0) c = float4(0.0, 0.0, 0.0, 0.0);\n"
            "  return clamp(c, 0.0, 255.0) / 255.0;"},
    {3, "", "c = float4(0.0, 0.0, 0.0, 0.0);\n"
            "  c += floor(at0(p + float2(-1.0, -1.0)) * 0.5); c += floor(at0(p + float2(1.0, -1.0)) * 0.5);\n"
            "  c += floor(at0(p + float2(-1.0, 1.0)) * 0.5); c += floor(at0(p + float2(1.0, 1.0)) * 0.5);\n"
            "  c += floor(at0(p + float2(-2.0, 0.0)) * 0.5); c += floor(at0(p + float2(2.0, 0.0)) * 0.5);\n"
            "  c += floor(at0(p + float2(0.0, -2.0)) * 0.5); c += floor(at0(p + float2(0.0, 2.0)) * 0.5);"},
    {4, "", "c = at0(p);\n"
            "  c += floor(at1(p + float2(-3.0, 0.0)) / 8.0); c += floor(at1(p + float2(3.0, 0.0)) / 8.0);\n"
            "  c += floor(at1(p + float2(0.0, -3.0)) / 8.0); c += floor(at1(p + float2(0.0, 3.0)) / 8.0);\n"
            "  c += floor(at1(p + float2(-2.0, -2.0)) / 8.0); c += floor(at1(p + float2(2.0, 2.0)) / 8.0);\n"
            "  c += floor(at1(p + float2(2.0, -2.0)) / 8.0); c += floor(at1(p + float2(-2.0, 2.0)) / 8.0);"},
    {5, "", "c = at0(p) + floor(floor(at1(float2(p.x * 2.0, p.y * 2.0 + 1.0)) * 0.5) * 0.25);"},
    {7, "", "c = at0(p);\n"
            "  c += floor(at0(p + float2(-1.0, -1.0)) * 0.25); c += floor(at0(p + float2(1.0, -1.0)) * 0.25);\n"
            "  c += floor(at0(p + float2(-1.0, 1.0)) * 0.25); c += floor(at0(p + float2(1.0, 1.0)) * 0.25);\n"
            "  c += floor(at0(p + float2(-2.0, 0.0)) * 0.25); c += floor(at0(p + float2(2.0, 0.0)) * 0.25);\n"
            "  c += floor(at0(p + float2(0.0, -2.0)) * 0.25); c += floor(at0(p + float2(0.0, 2.0)) * 0.25);"},
    {8, "", "c = at0(p) + 8.0 * floor(at0(p) * 0.25);"},
    {9, "", "float4 cs = floor(rnd4(tex2D(uTex, stretch_t(fc, uSz0)) * 255.0) * uColor / 128.0);\n"
            "  float4 d = at1(p); c = d + floor((d - cs) * uFix / 128.0);"},
    {10, "", "float d = vd(fetch0(p));\n"
             "  if (!(uRange.y > uRange.x) || d <= uRange.x) discard;\n"
             "  float4 f = lerp(uColor, uColor2, saturate((d - uRange.x) / (uRange.y - uRange.x)));\n"
             "  return float4(f.rgb / 255.0, saturate(f.a / 128.0));"},
    {11, "float corner(float2 q, float2 c, float2 a, float2 b) {\n"
         "  float det = (a.y - b.y) * (c.x - b.x) + (b.x - a.x) * (c.y - b.y);\n"
         "  float wc = ((a.y - b.y) * (q.x - b.x) + (b.x - a.x) * (q.y - b.y)) / det;\n"
         "  float wa = ((b.y - c.y) * (q.x - b.x) + (c.x - b.x) * (q.y - b.y)) / det;\n"
         "  return (wc >= 0.0 && wa >= 0.0 && wc + wa <= 1.0) ? wc : 0.0;\n"
         "}\n",
     "float2 q = game_px(fc); float o = uRange.x; float w = 0.0;\n"
     "  w = max(w, corner(q, float2(0.0, 0.0), float2(256.0 + o, 0.0), float2(0.0, 224.0 - o)));\n"
     "  w = max(w, corner(q, float2(512.0, 0.0), float2(256.0 + o, 0.0), float2(512.0, 224.0 + o)));\n"
     "  w = max(w, corner(q, float2(0.0, 448.0), float2(256.0 - o, 448.0), float2(0.0, 224.0 - o)));\n"
     "  w = max(w, corner(q, float2(512.0, 448.0), float2(256.0 - o, 448.0), float2(512.0, 224.0 + o)));\n"
     "  float4 d = at0(p); c = d + floor(-d * floor(uFix * w) / 128.0);"},
    {12, "", "c = at0(p); if (rnd1(c.a * 128.0 / 255.0) < uFix) c = float4(0.0, 0.0, 0.0, 0.0);"},
    {13, "", "c = at0(p);\n"
             "  c += floor(at0(p + float2(-1.0, -1.0)) * 0.5); c += floor(at0(p + float2(-1.0, 1.0)) * 0.5);\n"
             "  c += floor(at0(p + float2(1.0, -1.0)) * 0.5); c += floor(at0(p + float2(1.0, 1.0)) * 0.5);"},
    {15, "", "c = at0(p); float2 q = p - uOff;\n"
             "  if (q.x >= 0.0 && q.y >= 0.0 && q.x < uSz1.x && q.y < uSz1.y) c += floor((at1(q) - c) * 0.5);"},
    {16, "", "float d = vd(fetch2(float2(floor(p.x * 2.0 * 1.25 * uS), floor((p.y * 2.0 + 1.0) * uS))));\n"
             "  float a = 128.0; float s1 = 0.25 * (uBand.y - uBand.x); float s2 = 0.25 * (uBand.w - uBand.z);\n"
             "  if (d >= uBand.x + 1.0 * s1) a = 96.0;\n"
             "  if (d >= uBand.x + 2.0 * s1) a = 64.0;\n"
             "  if (d >= uBand.x + 3.0 * s1) a = 32.0;\n"
             "  if (d >= uBand.x + 4.0 * s1) a = 0.0;\n"
             "  if (d >= uBand.z + 1.0 * s2) a = 32.0;\n"
             "  if (d >= uBand.z + 2.0 * s2) a = 64.0;\n"
             "  if (d >= uBand.z + 3.0 * s2) a = 96.0;\n"
             "  if (d >= uBand.z + 4.0 * s2) a = 128.0;\n"
             "  c = float4(at0(p).rgb, a);\n"
             "  return float4(clamp(c.rgb, 0.0, 255.0) / 255.0, c.a / 255.0);"},
    {17, "", "float4 h = tex2D(uTex, stretch_t(fc, uSz0)) * 255.0;\n"
             "  return float4(h.rgb / 255.0, saturate(h.a / 128.0));"},
    {18, "float4 refl(float2 q) { return rnd4(fetch0(float2(floor((160.0 + q.x * 1.25) * uS), floor((112.0 + q.y) * uS))) * 255.0); }\n"
         "float4 tap(float4 c, float2 q) {\n"
         "  if (q.x >= 0.0 && q.y >= 0.0 && q.x < 256.0 && q.y < 224.0) { float4 t = refl(q); return float4(c.rgb + floor((t.rgb - c.rgb) * 0.25), t.a); }\n"
         "  return c;\n"
         "}\n",
     "c = refl(p); float4 r = c;\n"
     "  c = tap(c, p - float2(-1.0, 1.0)); c = tap(c, p - float2(1.0, 1.0));\n"
     "  c = tap(c, p - float2(-1.0, -1.0)); c = tap(c, p - float2(1.0, -1.0));\n"
     "  c = r.a != 0.0 ? float4(c.rgb + floor((r.rgb - c.rgb) * 0.75), r.a) : float4(c.rgb, 0.0);\n"
     "  return saturate(c / 255.0);"},
    {21, "", "float2 g = game_px(fc);\n"
             "  float2 uv = uOff.x != 0.0 ? float2(g.x * 0.5, (448.0 - g.y) * 0.5) : float2((512.0 + uRange.x - g.x) * 0.5, g.y * 0.5);\n"
             "  if (uv.x < 0.0 || uv.x >= 256.0) discard;\n"
             "  if (uOff.y != 0.0 && fetch1(p).r == 0.0) discard;\n"
             "  float4 h = tex2D(uTex, float2(uv.x, 224.0 - uv.y) / float2(256.0, 224.0));\n"
             "  if (rnd1(h.a * 255.0) == 0.0) discard;\n"
             "  return float4(h.rgb, uFix);"},   /* alfa = FIX (blend SRC_ALPHA no lugar da cor constante) */
    {22, "", "float2 q = fc - float2(160.0, 112.0) * uS; float2 s = q * 2.0;\n"
             "  if (uOff.x != 0.0) s.y = 448.0 * uS - 1.0 - s.y; else s.x = 640.0 * uS - 1.0 - s.x;\n"
             "  return float4(fetch0(floor(s)).rgb, 0.0);"},
    {23, "", "return float4(uColor.rgb / 255.0, saturate(uColor.a / 128.0));"},
    /* 24: o buffer da camada 6 borrado. No Vita ele e a regiao do meio ampliada 2x (ver sombras) */
    {24, "float4 shs(float2 q) { return rnd4(fetch0(float2(2.0 * floor(1.25 * q.x) + 1.0, 2.0 * q.y + 1.0)) * 255.0); }\n"
         "float4 tap8(float2 q) { if (q.x >= 0.0 && q.y >= 0.0 && q.x < 256.0 && q.y < 224.0) return floor(shs(q) / 8.0); return float4(0.0, 0.0, 0.0, 0.0); }\n",
     "c = shs(p);\n"
     "  c += tap8(p + float2(-1.0, -1.0)); c += tap8(p + float2(1.0, -1.0)); c += tap8(p + float2(-1.0, 1.0)); c += tap8(p + float2(1.0, 1.0));\n"
     "  c += tap8(p + float2(-2.0, 0.0)); c += tap8(p + float2(2.0, 0.0)); c += tap8(p + float2(0.0, -2.0)); c += tap8(p + float2(0.0, 2.0));"},
    {25, "", "float4 d = at0(p);\n"
             "  if (d.a < 128.0) return d / 255.0;\n"
             "  float a = uColor.a;\n"
             "  if (uOff.x != 0.0) {\n"
             "    float as2 = fmod(a + 129.0, 256.0);\n"
             "    c = float4(d.rgb + floor((uColor.rgb - d.rgb) * as2 / 128.0), d.a);\n"
             "  } else {\n"
             "    float4 bg = floor(rnd4(tex2D(uTex1, stretch_t(fc, uSz1)) * 255.0) * float4(uColor.rgb, 128.0) / 128.0);\n"
             "    c = float4(d.rgb + floor((bg.rgb - d.rgb) * (128.0 - a) / 128.0), d.a);\n"
             "  }\n"
             "  return saturate(c / 255.0);"},
    {26, "", "float2 t = fc / (float2(640.0, 448.0) * uS);\n"
             "  float4 c4 = tex2D(uTex, float2(t.x, 1.0 - t.y));\n"
             "  return float4(c4.rgb, saturate(c4.a * 255.0 / 128.0));"},
    /* (Vita) um alvo desenhado aqui (sem inverter) num retangulo: o painel de efeitos */
    {47, "", "float2 t = (fc - uRange) / uColor2.xy;\n"
             "  return tex2D(uTex, t);"},
    {27, "", "float v = 255.0 - p.y;\n"
             "  float4 d = at0(float2(floor(p.x * 2.0 * 1.25 * uS), floor((447.0 - 1.75 * v) * uS)));\n"
             "  return d.a == 0.0 ? float4(0.0, 0.0, 0.0, 0.0) : d / 255.0;"},
    {28, "", "float2 g = game_px(fc);\n"
             "  float2 uv = float2((g.x + 1.0) * 256.0 / 513.0, (g.y + 1.0) * 256.0 / 449.0);\n"
             "  float4 h = tex2D(uTex, float2(uv.x, 256.0 - uv.y) / 256.0);\n"
             "  return float4(h.rgb, saturate(h.a * 255.0 / 128.0));"},
    {29, "", "float4 d = at0(float2(floor(p.x * 2.0 * 1.25 * uS), floor((p.y * 2.0 + 1.0) * uS)));\n"
             "  c = (d.a >= 128.0 && d.g >= 64.0) ? d : float4(0.0, 0.0, 0.0, 0.0);"},
    {30, "", "c = at0(p);\n"
             "  c += floor(at0(p + float2(-1.0, -1.0)) * 0.5); c += floor(at0(p + float2(1.0, -1.0)) * 0.5);\n"
             "  c += floor(at0(p + float2(-1.0, 1.0)) * 0.5); c += floor(at0(p + float2(1.0, 1.0)) * 0.5);\n"
             "  c += floor(at0(p + float2(-2.0, 0.0)) * 0.5); c += floor(at0(p + float2(2.0, 0.0)) * 0.5);\n"
             "  c += floor(at0(p + float2(0.0, -2.0)) * 0.5); c += floor(at0(p + float2(0.0, 2.0)) * 0.5);"},
    {31, "", "if (at0(p).a < 128.0) discard;\n  return float4(0.0, 0.0, 0.0, 0.0);"},
    {32, "float4 haze_at(float2 q) { return rnd4(tex2D(uTex, float2(q.x * 2.5 * uS, (448.0 - q.y * 2.0) * uS) / uSz0) * 255.0); }\n"
         "float haze_off(float k) { float a = uRange.x + k * 1.5707964; return trunc1(16.0 * sin(a) * (uBand.x + 0.5 * (1.0 + cos(a)))) / 16.0; }\n",
     "float2 g = game_px(fc); float2 h = floor(g * 0.5) + 0.5;\n"
     "  float4 d = at0(p); float4 hc = haze_at(h); float4 b = hc;\n"
     "  float u = h.x - uRange.y;\n"
     "  if (u >= 0.0 && u <= 256.0) {\n"
     "    float f = u / 8.0; float k = floor(f);\n"
     "    float v = h.y - lerp(haze_off(k), haze_off(k + 1.0), f - k);\n"
     "    if (v >= 0.0 && v < 224.0) b = hc + floor((haze_at(float2(u, v)) - hc) * 0.5);\n"
     "  }\n"
     "  float amt = uFix;\n"
     "  if (uBand.y > 0.0) amt = floor(floor(32.0 + 64.0 * (1.0 - abs(h.x - 128.0) / 128.0)) * 64.0 / 128.0);\n"
     "  c = d + floor((b - d) * amt / 128.0);"},
    {33, "", "c = max(float4(0.0, 0.0, 0.0, 0.0), 128.0 - at0(p));"},
    {34, "", "float2 g = game_px(fc);\n"
             "  float2 uv = float2((g.x + 16.0) * 512.0 / 544.0, (g.y + 16.0) * 448.0 / 480.0);\n"
             "  float4 z = rnd4(tex2D(uTex, float2(uv.x * 1.25 * uS, (448.0 - uv.y) * uS) / uSz0) * 255.0);\n"
             "  float4 d = at0(p); c = d + floor((z - d) * 64.0 / 128.0);"},
    {35, "", "float4 d = at0(p); float ga = rnd1(d.a * 128.0 / 255.0);\n"
             "  float idx = floor(d.g / 64.0) * 64.0 + fmod(ga, 64.0);\n"
             "  float4 cs = idx < uFix ? float4(0.0, 0.0, 0.0, 0.0) : float4(192.0, 192.0, 192.0, 192.0);\n"
             "  c = d + floor((cs - d) * uRange.x / 128.0);"},
    {36, "float marker_count(float2 g) {\n"
         "  float dist = length(g - uBand.xy);\n"
         "  if (dist >= (19.3 + max(uRange.x, 0.0)) * uBand.w) return 0.0;\n"
         "  float2 gl = float2(g.x * 1.25, 448.0 - g.y) * uS;\n"
         "  float zs = vd(fetch1(floor(clamp(gl, float2(0.0, 0.0), uSz1 - 1.0))));\n"
         "  float res = 0.0;\n"
         "  for (int i = 0; i < 32; i++) {\n"
         "    float k = 31.0 - float(i);\n"
         "    float r = 10.0 + 0.3 * k + (k > 0.0 ? uRange.x : 0.0);\n"
         "    float R = r * uBand.w;\n"
         "    if (dist < R && uBand.z - r * sqrt(1.0 - (dist / R) * (dist / R)) <= zs) res = 32.0 - k;\n"
         "  }\n"
         "  return res;\n"
         "}\n",
     "float2 g = game_px(fc); float2 h = (floor(g * 0.5) + 0.5) * 2.0;\n"
     "  float w = marker_count(h);\n"
     "  w += floor(marker_count(h + float2(2.0, 2.0)) * 64.0 / 128.0);\n"
     "  w += floor(marker_count(h + float2(-2.0, 2.0)) * 48.0 / 128.0);\n"
     "  w += floor(marker_count(h + float2(2.0, -2.0)) * 32.0 / 128.0);\n"
     "  w += floor(marker_count(h + float2(-2.0, -2.0)) * 16.0 / 128.0);\n"
     "  float4 d = at0(p); c = d + floor(floor(w * float4(128.0, 96.0, 48.0, 0.0) / 128.0) * uFix / 128.0);"},
    {37, "", "if (p.y >= 224.0) return float4(0.0, 0.0, 0.0, 0.0);\n"
             "  float4 s = at0(float2(floor(p.x * 2.0 * 1.25 * uS), floor((447.0 - p.y * 2.0) * uS)));\n"
             "  float g = dot(s.rgb, float3(0.299, 0.587, 0.114));\n"
             "  return float4(g / 255.0, g / 255.0, g / 255.0, 128.0 / 255.0);"},
    /* (Vita) 40: copia esticada (tela, reducao do brilho); 41: cor solida (uColor 0..1);
     * 42: brilho de resolucao cheia reduzido a 128x112 (amostra no centro do pixel pequeno) */
    {40, "", "return tex2D(uTex, (fc - uRange) / uColor2.xy);"},
    {41, "", "return uColor;"},
    {43, "float corner(float2 q, float2 c, float2 a, float2 b) {\n"
         "  float det = (a.y - b.y) * (c.x - b.x) + (b.x - a.x) * (c.y - b.y);\n"
         "  float wc = ((a.y - b.y) * (q.x - b.x) + (b.x - a.x) * (q.y - b.y)) / det;\n"
         "  float wa = ((b.y - c.y) * (q.x - b.x) + (c.x - b.x) * (q.y - b.y)) / det;\n"
         "  return (wc >= 0.0 && wa >= 0.0 && wc + wa <= 1.0) ? wc : 0.0;\n"
         "}\n",
     "float2 q = game_px(fc); float o = uRange.x; float w = 0.0;\n"
     "  w = max(w, corner(q, float2(0.0, 0.0), float2(256.0 + o, 0.0), float2(0.0, 224.0 - o)));\n"
     "  w = max(w, corner(q, float2(512.0, 0.0), float2(256.0 + o, 0.0), float2(512.0, 224.0 + o)));\n"
     "  w = max(w, corner(q, float2(0.0, 448.0), float2(256.0 - o, 448.0), float2(0.0, 224.0 - o)));\n"
     "  w = max(w, corner(q, float2(512.0, 448.0), float2(256.0 - o, 448.0), float2(512.0, 224.0 + o)));\n"
     "  float m = 1.0 - floor(uFix * w) / 128.0;\n"
     "  return float4(m, m, m, 1.0);"},
    {42, "", "return fetch0(floor((p + 0.5) * float2(640.0 / 128.0, 448.0 / 112.0)));"},
    /* (Vita) a vinheta calculada uma vez numa mascara pequena (128x112) e so multiplicada no quadro */
    {44, "float corner(float2 q, float2 c, float2 a, float2 b) {\n"
         "  float det = (a.y - b.y) * (c.x - b.x) + (b.x - a.x) * (c.y - b.y);\n"
         "  float wc = ((a.y - b.y) * (q.x - b.x) + (b.x - a.x) * (q.y - b.y)) / det;\n"
         "  float wa = ((b.y - c.y) * (q.x - b.x) + (c.x - b.x) * (q.y - b.y)) / det;\n"
         "  return (wc >= 0.0 && wa >= 0.0 && wc + wa <= 1.0) ? wc : 0.0;\n"
         "}\n",
     "float2 q = float2(fc.x * 4.0, 448.0 - fc.y * 4.0); float o = uRange.x; float w = 0.0;\n"
     "  w = max(w, corner(q, float2(0.0, 0.0), float2(256.0 + o, 0.0), float2(0.0, 224.0 - o)));\n"
     "  w = max(w, corner(q, float2(512.0, 0.0), float2(256.0 + o, 0.0), float2(512.0, 224.0 + o)));\n"
     "  w = max(w, corner(q, float2(0.0, 448.0), float2(256.0 - o, 448.0), float2(0.0, 224.0 - o)));\n"
     "  w = max(w, corner(q, float2(512.0, 448.0), float2(256.0 - o, 448.0), float2(512.0, 224.0 + o)));\n"
     "  float m = 1.0 - floor(uFix * w) / 128.0;\n"
     "  return float4(m, m, m, 1.0);"},
    {45, "", "return tex2D(uTex, stretch_t(fc, uSz0));"},
    {48, "", "c = float4(0.0, 0.0, 0.0, 0.0);"},
    {49, "", "c = float4(0.0, 0.0, 0.0, 0.0);"},
    /* (Vita) a imagem (filme) num retangulo: uRange = canto, uColor2.xy = tamanho, em pixels do alvo */
    {46, "", "float2 t = (fc - uRange) / uColor2.xy;\n"
             "  float4 c4 = tex2D(uTex, float2(t.x, 1.0 - t.y));\n"
             "  return float4(c4.rgb, saturate(c4.a * 255.0 / 128.0));"},
};
#define NPOST ((int)(sizeof(kPost) / sizeof(kPost[0])))

/* (Vita) versoes rapidas dos passos mais caros (com a perda media do arredondamento do PS2 descontada,
 * senao o brilho acumulado no buffer de brilho fica mais forte que no original): a mesma conta de 8 bits, mas somando as amostras antes
 * de arredondar (o PS2 arredondava cada uma) e sem testes de borda; diferenca de 1 a 4 niveis de cor,
 * 3 a 5 vezes menos contas (a GPU do Vita e limitada pelas contas, nao pelas amostras) */
#define F0(dx, dy) "tex2D(uTex, b0 + float2(" #dx ".0, " #dy ".0) * i0)"
#define F1(dx, dy) "tex2D(uTex1, b1 + float2(" #dx ".0, " #dy ".0) * i1)"
#define B0 "float2 i0 = 1.0 / uSz0; float2 b0 = (p + 0.5) * i0;\n  "
#define B1 "float2 i1 = 1.0 / uSz1; float2 b1 = (p + 0.5) * i1;\n  "
#define RING0 F0(-1,-1) " + " F0(1,-1) " + " F0(-1,1) " + " F0(1,1) " + " F0(-2,0) " + " F0(2,0) " + " F0(0,-2) " + " F0(0,2)
#define H0 "float4 h0(float2 q) {\n" \
    "  float4 c = tex2D(uTex, (float2(floor(q.x * 2.5 * uS), floor((q.y * 2.0 + 1.0) * uS)) + 0.5) / uSz0);\n" \
    "  return c.a == 0.0 ? float4(0.0, 0.0, 0.0, 0.0) : c;\n}\n"
static const PostMode kPostFast[] = {
    {6, "", "float4 h = tex2D(uTex, stretch_t(fc, uSz0)) * 255.0;\n"
            "  c = max(h * (uColor * (uFix / 16384.0)) - 1.0, 0.0);"},
    /* (Vita) o brilho sem o passo 2: o anel (3) e o centro (4) lidos direto do quadro */
    {48, H0, "float4 s = h0(p + float2(-1.0, -1.0)) + h0(p + float2(1.0, -1.0)) + h0(p + float2(-1.0, 1.0)) + h0(p + float2(1.0, 1.0))"
             " + h0(p + float2(-2.0, 0.0)) + h0(p + float2(2.0, 0.0)) + h0(p + float2(0.0, -2.0)) + h0(p + float2(0.0, 2.0));\n"
             "  c = floor(max(s * 127.5 - 2.0, 0.0));"},
    {49, H0, B1 "float4 s = " F1(-3,0) " + " F1(3,0) " + " F1(0,-3) " + " F1(0,3) " + " F1(-2,-2) " + " F1(2,2) " + " F1(2,-2) " + " F1(-2,2) ";\n"
             "  c = floor(h0(p) * 255.0 + 0.5) + floor(max(s * (255.0 / 8.0) - 3.5, 0.0));"},
    {2, "", "c = floor(tex2D(uTex, (float2(floor(p.x * 2.5 * uS), floor((p.y * 2.0 + 1.0) * uS)) + 0.5) / uSz0) * 255.0 + 0.5);\n"
            "  if (uFix < 0.0 && c.a == 0.0) c = float4(0.0, 0.0, 0.0, 0.0);\n"
            "  return clamp(c, 0.0, 255.0) / 255.0;"},
    {3, "", B0 "float4 s = " RING0 ";\n  c = floor(max(s * 127.5 - 2.0, 0.0));"},
    {4, "", B0 B1 "float4 s = " F1(-3,0) " + " F1(3,0) " + " F1(0,-3) " + " F1(0,3) " + " F1(-2,-2) " + " F1(2,2) " + " F1(2,-2) " + " F1(-2,2) ";\n"
            "  c = floor(tex2D(uTex, b0) * 255.0 + 0.5) + floor(max(s * (255.0 / 8.0) - 3.5, 0.0));"},
    {7, "", B0 "float4 s = " RING0 ";\n  c = floor(tex2D(uTex, b0) * 255.0 + 0.5) + floor(max(s * 63.75 - 3.0, 0.0));"},
    {13, "", B0 "float4 s = " F0(-1,-1) " + " F0(-1,1) " + " F0(1,-1) " + " F0(1,1) ";\n"
             "  c = floor(tex2D(uTex, b0) * 255.0 + 0.5) + floor(max(s * 127.5 - 1.0, 0.0));"},
    {9, "", "float4 cs = floor(floor(tex2D(uTex, stretch_t(fc, uSz0)) * 255.0 + 0.5) * uColor / 128.0);\n"
            "  float4 d = floor(tex2D(uTex1, (p + 0.5) / uSz1) * 255.0 + 0.5); c = d + floor((d - cs) * uFix / 128.0);"},
    {24, "float2 shq(float2 q) { return (float2(2.0 * floor(1.25 * q.x) + 1.0, 2.0 * q.y + 1.0) + 0.5) / uSz0; }\n",
     "float4 s = tex2D(uTex, shq(p + float2(-1.0, -1.0))) + tex2D(uTex, shq(p + float2(1.0, -1.0)))"
     " + tex2D(uTex, shq(p + float2(-1.0, 1.0))) + tex2D(uTex, shq(p + float2(1.0, 1.0)))"
     " + tex2D(uTex, shq(p + float2(-2.0, 0.0))) + tex2D(uTex, shq(p + float2(2.0, 0.0)))"
     " + tex2D(uTex, shq(p + float2(0.0, -2.0))) + tex2D(uTex, shq(p + float2(0.0, 2.0)));\n"
     "  c = floor(tex2D(uTex, shq(p)) * 255.0 + 0.5) + floor(max(s * (255.0 / 8.0) - 3.5, 0.0));"},
    {25, "", "float4 d = floor(tex2D(uTex, (p + 0.5) / uSz0) * 255.0 + 0.5);\n"
             "  if (d.a < 128.0) return d / 255.0;\n"
             "  float a = uColor.a;\n"
             "  if (uOff.x != 0.0) {\n"
             "    float as2 = fmod(a + 129.0, 256.0);\n"
             "    c = float4(d.rgb + floor((uColor.rgb - d.rgb) * as2 / 128.0), d.a);\n"
             "  } else {\n"
             "    float4 bg = floor(floor(tex2D(uTex1, stretch_t(fc, uSz1)) * 255.0 + 0.5) * float4(uColor.rgb, 128.0) / 128.0);\n"
             "    c = float4(d.rgb + floor((bg.rgb - d.rgb) * (128.0 - a) / 128.0), d.a);\n"
             "  }\n"
             "  return saturate(c / 255.0);"},
};
#define NPOSTFAST ((int)(sizeof(kPostFast) / sizeof(kPostFast[0])))
static int sExactFx;
static int sDiag;   /* (Vita) diagnostico=ligado: medicao da GPU a cada 3 s e fotos a cada 20 s (travam a tela) */
int glr_vita_diag(void) { return sDiag; }
static float sFogScale = 1.0f;   /* (Vita) neblina=suave (padrao, 60%) ou neblina=original */   /* config.txt "efeitos=exatos": as contas exatas do PS2 (mais lento) */


enum { PL_COLOR, PL_COLOR2, PL_RANGE, PL_S, PL_BAND, PL_OFF, PL_FIX, PL_SZ0, PL_SZ1, PL_SZ2, PL_VP, PL_N };
static GLuint sQuadVs, sPostProg[64];
static GLint sPostLoc[64][PL_N];
static unsigned char sPostTried[64];

static GLuint post_prog(int mode) {
    static char src[6000];
    const PostMode *pm = NULL;
    int i, n = 0;

    if (mode < 0 || mode >= 64) {
        return 0;
    }
    if (sPostTried[mode]) {
        return sPostProg[mode];
    }
    sPostTried[mode] = 1;
    for (i = 0; i < NPOST; i++) {
        if (kPost[i].mode == mode) {
            pm = &kPost[i];
        }
    }
    for (i = 0; i < NPOSTFAST && !sExactFx; i++) {
        if (kPostFast[i].mode == mode) {
            pm = &kPostFast[i];
        }
    }
    if (pm == NULL) {
        hg_vita_log("[render] modo de passo %d nao existe\n", mode);
        return 0;
    }
    n += snprintf(src + n, sizeof(src) - n, "%s%s", kPostHead, pm->helpers);
    n += snprintf(src + n, sizeof(src) - n,
                  "float4 main(float2 vUv : TEXCOORD0, float2 vFrag : TEXCOORD1) : COLOR {\n"
                  "  float2 fc = vFrag;\n  float2 p = floor(fc);\n  float4 c = float4(0.0, 0.0, 0.0, 0.0);\n  %s\n"
                  "  return float4(clamp(c.rgb, 0.0, 255.0) / 255.0, 1.0);\n}\n",
                  pm->body);
    {
        char what[48];
        GLuint fs, p;

        snprintf(what, sizeof(what), "passo modo %d", mode);
        (void)fs;
        p = cached_prog(sQuadVs, sQuadVsH, src, 1, what);
        sPostProg[mode] = p;
        if (p == 0) {
            return 0;
        }
        use(p);
        sPostLoc[mode][PL_COLOR] = glGetUniformLocation(p, "uColor");
        sPostLoc[mode][PL_COLOR2] = glGetUniformLocation(p, "uColor2");
        sPostLoc[mode][PL_RANGE] = glGetUniformLocation(p, "uRange");
        sPostLoc[mode][PL_S] = glGetUniformLocation(p, "uS");
        sPostLoc[mode][PL_BAND] = glGetUniformLocation(p, "uBand");
        sPostLoc[mode][PL_OFF] = glGetUniformLocation(p, "uOff");
        sPostLoc[mode][PL_FIX] = glGetUniformLocation(p, "uFix");
        sPostLoc[mode][PL_SZ0] = glGetUniformLocation(p, "uSz0");
        sPostLoc[mode][PL_SZ1] = glGetUniformLocation(p, "uSz1");
        sPostLoc[mode][PL_SZ2] = glGetUniformLocation(p, "uSz2");
        sPostLoc[mode][PL_VP] = glGetUniformLocation(p, "uVp");
        {
            GLint t;

            if ((t = glGetUniformLocation(p, "uTex")) >= 0) glUniform1i(t, 0);
            if ((t = glGetUniformLocation(p, "uTex1")) >= 0) glUniform1i(t, 1);
            if ((t = glGetUniformLocation(p, "uTex2")) >= 0) glUniform1i(t, 2);
        }
        if (sPostLoc[mode][PL_S] >= 0) glUniform1f(sPostLoc[mode][PL_S], (float)sScale);
    }
    return sPostProg[mode];
}

/* os valores dos passos, guardados como no GL (uniformes do programa compartilhado do PC);
 * aplicados ao programa do modo na hora de desenhar */
static float uColorV[4], uColor2V[4], uRangeV[2], uBandV[4], uOffV[2], uFixV;

static void pu_color(float r, float g, float b, float a) { uColorV[0] = r; uColorV[1] = g; uColorV[2] = b; uColorV[3] = a; }
static void pu_color2(float r, float g, float b, float a) { uColor2V[0] = r; uColor2V[1] = g; uColor2V[2] = b; uColor2V[3] = a; }
static void pu_range(float x, float y) { uRangeV[0] = x; uRangeV[1] = y; }
static void pu_band(float a, float b, float c, float d) { uBandV[0] = a; uBandV[1] = b; uBandV[2] = c; uBandV[3] = d; }
static void pu_off(int x, int y) { uOffV[0] = (float)x; uOffV[1] = (float)y; }
static void pu_fix(float f) { uFixV = f; }

/* ---------------- estado do GL (evita chamadas repetidas ao vitaGL) ---------------- */

/* estado do GL sem chamadas repetidas (cada mudanca de blend/profundidade custa no vitaGL) */
static GLenum cBe = 0xFFFF, cBs = 0xFFFF, cBd = 0xFFFF, cBsa = 0xFFFF, cBda = 0xFFFF, cDf = 0xFFFF;
static int cDm = -1;
static void blend_eq(GLenum e) { if (e != cBe) { (glBlendEquation)(e); cBe = e; } }
static void blend_sep(GLenum a, GLenum b, GLenum c, GLenum d) {
    if (a != cBs || b != cBd || c != cBsa || d != cBda) { (glBlendFuncSeparate)(a, b, c, d); cBs = a; cBd = b; cBsa = c; cBda = d; }
}
static void blend_func(GLenum a, GLenum b) { blend_sep(a, b, a, b); }
static void depth_func(GLenum f) { if (f != cDf) { (glDepthFunc)(f); cDf = f; } }
static void depth_mask(GLboolean m) { if ((int)(m != 0) != cDm) { (glDepthMask)(m); cDm = m != 0; } }

static GLuint sCurFbo = 0xFFFFFFFFu;
unsigned glr_vita_fbo_switches, glr_vita_vd_passes;
static int sCurFboDs;
static int wDepth, wStencil, wBlend, aDepth = -1, aStencil = -1, aBlend = -1;
static GLuint sBoundTex[3] = {0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu};
static int sActiveUnit = -1;

static GLboolean sCm[4] = {2, 2, 2, 2};
static void set_cm(GLboolean r, GLboolean g, GLboolean b, GLboolean a) {
    r = r != 0; g = g != 0; b = b != 0; a = a != 0;
    if (r != sCm[0] || g != sCm[1] || b != sCm[2] || a != sCm[3]) {
        glColorMask(r, g, b, a);
        sCm[0] = r; sCm[1] = g; sCm[2] = b; sCm[3] = a;
    }
}

static int sLastDS, sColorDSOn, sDoneUpTo, sForceDS;
static void bind_fbo(GLuint fbo, int ds) {
    if (fbo != sCurFbo && fbo == tColor.fbo && fbo != 0) {
        /* (Vita) guardar/recarregar o Z/stencil da cena (5 MB de memoria por troca) so enquanto
         * algum desenho ainda vai usa-lo; os efeitos do fim do quadro nao precisam */
        int want = sForceDS || sDoneUpTo <= sLastDS;

        if (want != sColorDSOn) {
            vglSetFramebufferStoreLoadMode(tColor.fbo, want, want);
            sColorDSOn = want;
        }
    }
    if (fbo != sCurFbo) {
        glBindFramebuffer(GL_FRAMEBUFFER, fbo);
        sCurFbo = fbo;
        glr_vita_fbo_switches++;
    }
    sCurFboDs = ds;
}

static void bind_tgt(const Tgt *t) {
    bind_fbo(t->fbo, t->ds);
    glViewport(0, 0, t->w, t->h);
}

static void set_depth(int on) { wDepth = on; }
static void set_stencil(int on) { wStencil = on; }
static void set_blend(int on) { wBlend = on; }

static void apply_state(void) {
    int d = wDepth && sCurFboDs, s = wStencil && sCurFboDs;

    if (d != aDepth) { if (d) glEnable(GL_DEPTH_TEST); else glDisable(GL_DEPTH_TEST); aDepth = d; }
    if (s != aStencil) { if (s) glEnable(GL_STENCIL_TEST); else glDisable(GL_STENCIL_TEST); aStencil = s; }
    if (wBlend != aBlend) { if (wBlend) glEnable(GL_BLEND); else glDisable(GL_BLEND); aBlend = wBlend; }
}

static void bind_tex(int unit, GLuint tex) {
    if (sBoundTex[unit] == tex) {
        return;
    }
    if (sActiveUnit != unit) {
        glActiveTexture(GL_TEXTURE0 + unit);
        sActiveUnit = unit;
    }
    glBindTexture(GL_TEXTURE_2D, tex);
    sBoundTex[unit] = tex;
}

static unsigned char sTexOpq[16384];   /* (Vita) por nome de textura: 1 = nenhum texel transparente */
/* (Vita) o alfa de cada textura: menor, maior e quanto dela (0..255) passa de 0x20 / 0x40 / 0x60 */
static unsigned char sTexAMin[16384], sTexAMax[16384], sTexAFrac[16384][3];
static GLuint sCausticTex;   /* a textura da grade da caustica neste quadro */
static void forget_tex(GLuint tex) {
    int u;

    if (tex < sizeof(sTexOpq)) {
        sTexOpq[tex] = 0;
    }

    for (u = 0; u < 3; u++) {
        if (sBoundTex[u] == tex) {
            sBoundTex[u] = 0xFFFFFFFFu;
        }
    }
}

static int sPtrSrc = -1;

static void attr_mesh(void) {
    if (sAttr == 0) {
        return;
    }
    glBindBuffer(GL_ARRAY_BUFFER, sVbo);
    glEnableVertexAttribArray(0);
    glEnableVertexAttribArray(1);
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(0, 4, GL_FLOAT, GL_FALSE, sizeof(GlrVertex), (void *)0);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, sizeof(GlrVertex), (void *)16);
    glVertexAttribPointer(2, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(GlrVertex), (void *)24);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, sIbo);
    sAttr = 0;
    sPtrSrc = 0;
}

/* os vertices: 0 = do quadro (sVbo), 1 = arena do cenario (sArenaVbo); os ponteiros so mudam
 * quando a origem muda (cada mudanca faz o vitaGL refazer o programa de vertices) */
static GLuint sArenaVbo, sArenaIbo;
static unsigned sArenaUploaded;
static int sArenaUploadedNI;

static void ptr_src(int src) {
    if (sPtrSrc == src && sAttr == 0) {
        return;
    }
    attr_mesh();
    if (sPtrSrc == src) {
        return;
    }
    glBindBuffer(GL_ARRAY_BUFFER, src ? sArenaVbo : sVbo);
    glVertexAttribPointer(0, 4, GL_FLOAT, GL_FALSE, sizeof(GlrVertex), (void *)0);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, sizeof(GlrVertex), (void *)16);
    glVertexAttribPointer(2, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(GlrVertex), (void *)24);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, src ? sArenaIbo : sIbo);
    sPtrSrc = src;
}

static int sStaticOk = 1;

/* (Vita) a arena na GPU em pedacos: cada entrada em sala nova manda so o que chegou, sem reenviar tudo */
#define ARENA_CHUNKS 48
typedef struct { GLuint vbo, ibo; int vfrom, vto, ifrom, ito; } ArenaChunk;
static ArenaChunk sChunk[ARENA_CHUNKS];
static int sNChunk, sUpV, sUpI, sChunkLast;
unsigned glr_vita_chunk_kb;   /* KB enviados (log) */

static void chunk_free_all(void) {
    int c;

    for (c = 0; c < sNChunk; c++) {
        glDeleteBuffers(1, &sChunk[c].vbo);
        glDeleteBuffers(1, &sChunk[c].ibo);
        sChunk[c].vbo = sChunk[c].ibo = 0;
    }
    sNChunk = 0;
    sUpV = sUpI = 0;
    sChunkLast = 0;
    sPtrSrc = -1;
}

/* (sob glr_lock) o pedaco c enviado de novo (ou pela primeira vez); 0 se um indice cai fora dele */
static int chunk_upload(ArenaChunk *c) {
    static uint32_t *tmp;
    static int tmpCap;
    int k, n = c->ito - c->ifrom;

    if (n > tmpCap) {
        tmpCap = n + 65536;
        tmp = realloc(tmp, (size_t)tmpCap * sizeof(uint32_t));
    }
    for (k = 0; k < n; k++) {
        uint32_t ix = sArenaI[c->ifrom + k];

        if ((int)ix < c->vfrom || (int)ix >= c->vto) {
            return 0;
        }
        tmp[k] = ix - (uint32_t)c->vfrom;
    }
    if (c->vbo == 0) {
        glGenBuffers(1, &c->vbo);
        glGenBuffers(1, &c->ibo);
    }
    glBindBuffer(GL_ARRAY_BUFFER, c->vbo);
    glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(c->vto - c->vfrom) * sizeof(GlrVertex), sArenaV + c->vfrom, GL_STATIC_DRAW);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, c->ibo);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)n * sizeof(uint32_t), tmp, GL_STATIC_DRAW);
    glr_vita_chunk_kb += (unsigned)(((c->vto - c->vfrom) * sizeof(GlrVertex) + n * 4) / 1024);
    sPtrSrc = -1;
    sAttr = -1;
    return 1;
}

/* (sob glr_lock) a arena da CPU para a GPU: pedaco novo para o que chegou, reenvio dos reescritos */
static void arena_sync(void) {
    int c, full = 0;

    if (sArenaReset || sArenaNV < sUpV || sArenaNI < sUpI) {
        sArenaReset = 0;
        chunk_free_all();
    }
    /* reescritos no meio */
    if (sDirtyV0 < sUpV || sDirtyI0 < sUpI) {
        for (c = 0; c < sNChunk && !full; c++) {
            ArenaChunk *k = &sChunk[c];

            if ((sDirtyV0 < k->vto && sDirtyV1 > k->vfrom) || (sDirtyI0 < k->ito && sDirtyI1 > k->ifrom)) {
                full = !chunk_upload(k);
            }
        }
    }
    sDirtyV0 = sDirtyI0 = 0x7FFFFFFF;
    sDirtyV1 = sDirtyI1 = 0;
    /* o novo do fim */
    if (!full && (sArenaNV > sUpV || sArenaNI > sUpI)) {
        if (sNChunk == ARENA_CHUNKS) {
            full = 1;
        } else {
            ArenaChunk *k = &sChunk[sNChunk];

            k->vfrom = sUpV; k->vto = sArenaNV; k->ifrom = sUpI; k->ito = sArenaNI;
            if (k->ito > k->ifrom && chunk_upload(k)) {
                sNChunk++;
                sUpV = sArenaNV;
                sUpI = sArenaNI;
            } else if (k->ito > k->ifrom) {
                full = 1;
            } else {
                sUpV = sArenaNV;
            }
        }
    }
    if (full) {   /* (raro) tudo num pedaco so, como antes */
        chunk_free_all();
        sChunk[0].vfrom = 0; sChunk[0].vto = sArenaNV; sChunk[0].ifrom = 0; sChunk[0].ito = sArenaNI;
        if (sArenaNI > 0 && chunk_upload(&sChunk[0])) {
            sNChunk = 1;
        }
        sUpV = sArenaNV;
        sUpI = sArenaNI;
    }
}

static int chunk_of(int ix) {
    int c;

    if (sChunkLast < sNChunk && ix >= sChunk[sChunkLast].ifrom && ix < sChunk[sChunkLast].ito) {
        return sChunkLast;
    }
    for (c = 0; c < sNChunk; c++) {
        if (ix >= sChunk[c].ifrom && ix < sChunk[c].ito) {
            return sChunkLast = c;
        }
    }
    return -1;
}

static void ptr_chunk(int c) {
    if (sPtrSrc == 100 + c && sAttr == 0) {
        return;
    }
    attr_mesh();
    if (sPtrSrc == 100 + c) {
        return;
    }
    glBindBuffer(GL_ARRAY_BUFFER, sChunk[c].vbo);
    glVertexAttribPointer(0, 4, GL_FLOAT, GL_FALSE, sizeof(GlrVertex), (void *)0);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, sizeof(GlrVertex), (void *)16);
    glVertexAttribPointer(2, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(GlrVertex), (void *)24);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, sChunk[c].ibo);
    sPtrSrc = 100 + c;
}
extern unsigned glr_vita_merged;   /* o cenario guardado vale para o quadro atual */

/* um desenho da cena (indices absolutos de 32 bits) */
/* (Vita) o recorte do PS2 no cenario, guardado: com a mesma camera (a maioria das salas do jogo
 * tem camera parada) a lista de triangulos que ficam e a mesma, ja na GPU; so refaz quando muda */
static void draw_tris(const GlrDraw *d) {
    if (d->stat) {
        int i0 = d->ifirst, i1 = d->ifirst + d->n;

        if (!sStaticOk || i1 > sUpI) {
            return;
        }
        while (i0 < i1) {
            int c = chunk_of(i0), e;

            if (c < 0) {
                return;
            }
            e = i1 < sChunk[c].ito ? i1 : sChunk[c].ito;
            ptr_chunk(c);
            glDrawElements(GL_TRIANGLES, e - i0, GL_UNSIGNED_INT, (void *)((uintptr_t)(i0 - sChunk[c].ifrom) * 4));
            i0 = e;
        }
        return;
    }
    ptr_src(0);
    glDrawElements(GL_TRIANGLES, d->n, GL_UNSIGNED_INT, (void *)((uintptr_t)d->ifirst * 4));
}

static void attr_quad(void) {
    if (sAttr == 1) {
        return;
    }
    sPtrSrc = -1;
    glBindBuffer(GL_ARRAY_BUFFER, sQuadVbo);
    glDisableVertexAttribArray(1);
    glDisableVertexAttribArray(2);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 2 * sizeof(float), (void *)0);
    sAttr = 1;
}

/* ---------------- alvos ---------------- */

static void tgt_tex(Tgt *t, int w, int h, int linear) {
    t->w = w;
    t->h = h;
    glGenTextures(1, &t->tex);
    forget_tex(t->tex);
    bind_tex(0, t->tex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, linear ? GL_LINEAR : GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, linear ? GL_LINEAR : GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
}

static int tgt_make(Tgt *t, int w, int h, int linear, GLuint ds, const char *name) {
    GLenum st;

    tgt_tex(t, w, h, linear);
    glGenFramebuffers(1, &t->fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, t->fbo);
    sCurFbo = t->fbo;
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, t->tex, 0);
    if (ds) {
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_RENDERBUFFER, ds);
    }
    t->ds = ds != 0;
    st = glCheckFramebufferStatus(GL_FRAMEBUFFER);
    if (st != GL_FRAMEBUFFER_COMPLETE) {
        hg_vita_log("[erro render] framebuffer %s incompleto (%#x)\n", name, st);
    }
    /* comeca preto e transparente */
    glViewport(0, 0, w, h);
    glClearColor(0, 0, 0, 0);
    glClear(GL_COLOR_BUFFER_BIT);
    if (ds && (t == &tColor || t == &tShadow)) {
        /* o Z/stencil tem de sobreviver as trocas de alvo no meio do quadro. (No vitaGL cada alvo tem o seu
         * Z/stencil escondido: os outros sao sempre limpos antes de usar, entao nao guardam nada - menos memoria movida) */
        vglSetFramebufferStoreLoadMode(t->fbo, GL_TRUE, GL_TRUE);
        if (t == &tColor) {
            sColorDSOn = 1;
        }
    }
    return 1;
}

static GLuint ds_make(int w, int h) {
    GLuint rb;

    glGenRenderbuffers(1, &rb);
    glBindRenderbuffer(GL_RENDERBUFFER, rb);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH24_STENCIL8, w, h);
    return rb;
}

/* ---------------- configuracao ---------------- */

void glr_set_scale(int scale) {
    sWantScale = scale;
}

int glr_scale(void) {
    return sWantScale;
}

static void write_config(void) {
    FILE *f = fopen("ux0:data/hg/config.txt", "w");

    if (f != NULL) {
        fprintf(f, "# Haunting Ground Vita\nversao=2\n"
                   "# tela=widescreen (16:9, ve mais dos lados), tela=4:3 (original) ou tela=esticada (4:3 esticado)\ntela=%s\n"
                   "# efeitos=ligados (rapidos), efeitos=exatos (contas exatas do PS2, mais lento) ou efeitos=desligados (teste)\nefeitos=%s\n",
                sWide ? "widescreen" : sStretch ? "esticada" : "4:3", sNoFx ? "desligados" : "ligados");
        fclose(f);
    }
}

extern volatile unsigned char glr_fx_off[32];
static int sTexCOff;   /* config guardar_texturas=desligado */
static void read_config(void) {
    FILE *f = fopen("ux0:data/hg/config.txt", "r");
    char line[128];
    int v2 = 0, wide = 1, stretch = 0, nofx = 0;

    if (f != NULL) {
        while (fgets(line, sizeof(line), f) != NULL) {
            if (strncmp(line, "versao=2", 8) == 0) v2 = 1;
            if (strncmp(line, "tela=esticada", 13) == 0) { stretch = 1; wide = 0; }
            if (strncmp(line, "tela=4:3", 8) == 0) { stretch = 0; wide = 0; }
            if (strncmp(line, "tela=widescreen", 15) == 0) { wide = 1; stretch = 0; }
            if (strncmp(line, "efeitos=desligados", 18) == 0) nofx = 1;
            if (strncmp(line, "efeitos=exatos", 14) == 0) sExactFx = 1;
            if (strncmp(line, "neblina=suave", 13) == 0) sFogScale = 0.6f;
            if (strncmp(line, "diagnostico=ligado", 18) == 0) sDiag = 1;
            if (strncmp(line, "opaco=desligado", 15) == 0) glr_fx_off[23] = 1;
            if (strncmp(line, "cilios=corte", 12) == 0) glr_fx_off[22] = 1;
            if (strncmp(line, "guardar_texturas=desligado", 26) == 0) sTexCOff = 1;
        }
        fclose(f);
    }
    if (!v2) {   /* arquivo antigo (ou nenhum): a tela passa a ser widescreen; os efeitos ficam como estavam */
        wide = 1;
        stretch = 0;
    }
    sWide = wide;
    sStretch = stretch;
    sNoFx = nofx;
    if (!v2) {
        write_config();
    }
}

unsigned long long glr_now_us(void);
static void self_test(void);
static void post_bench(void);
static void ui_progress(int done, int total);

int glr_init(void) {
    static const float kQuad[8] = {-1, -1, 1, -1, -1, 1, 1, 1};
    int i;

    read_config();
    hg_vita_log("[render] compilando shader de vertices da cena...\n");
    sMeshVsH = fnv(mesh_vs_src(0), 2166136261u);
    sMeshVs = shader_cg(GL_VERTEX_SHADER, mesh_vs_src(0), "vertices da cena");
    sMeshVsZH = fnv(mesh_vs_src(1), 2166136261u);
    sMeshVsZ = shader_cg(GL_VERTEX_SHADER, mesh_vs_src(1), "vertices da cena (z remapeado)");
    hg_vita_log("[render] ... %s; vertices do quad...\n", sMeshVs ? "ok" : "FALHOU");
    sQuadVsH = fnv(kQuadVs, 2166136261u);
    sQuadVs = shader_cg(GL_VERTEX_SHADER, kQuadVs, "vertices do quad");
    hg_vita_log("[render] ... %s; primeiro shader de cor...\n", sQuadVs ? "ok" : "FALHOU");
    if (sMeshVs && sQuadVs && mesh_prog(0, 0, 0, 0)) hg_vita_log("[render] ... ok; shader de copia...\n");
    if (!sMeshVs || !sQuadVs || !mesh_prog(0, 0, 0, 0) || !post_prog(40)) {
        hg_vita_log("[erro render] shaders basicos falharam (confira se ur0:data/libshacccg.suprx existe)\n");
        return 0;
    }
    hg_vita_log("[render] shaders basicos ok; criando alvos...\n");
    glGenBuffers(1, &sVbo);
    glGenBuffers(1, &sIbo);
    glGenBuffers(1, &sArenaVbo);
    glGenBuffers(1, &sArenaIbo);
    glGenBuffers(1, &sQuadVbo);
    glBindBuffer(GL_ARRAY_BUFFER, sQuadVbo);
    glBufferData(GL_ARRAY_BUFFER, sizeof(kQuad), kQuad, GL_STATIC_DRAW);

    sSceneDS = ds_make(GLR_WIDTH, GLR_HEIGHT);
    sReflDS = ds_make(GLR_WIDTH, GLR_HEIGHT);
    hg_vita_log("[render] Z/stencil ok\n");
    tgt_make(&tColor, GLR_WIDTH, GLR_HEIGHT, 1, sSceneDS, "cena");
    tgt_make(&tCopy, GLR_WIDTH, GLR_HEIGHT, 1, 0, "copia");
    tgt_make(&tVD, GLR_WIDTH, GLR_HEIGHT, 0, sSceneDS, "profundidade de visao");
    tgt_make(&tMask, GLR_WIDTH, GLR_HEIGHT, 0, sSceneDS, "mascara");
    tgt_make(&tShadow, GLR_WIDTH, GLR_HEIGHT, 0, sSceneDS, "sombra");
    tgt_make(&tGlowFull, GLR_WIDTH, GLR_HEIGHT, 0, sSceneDS, "brilho cheio");
    tgt_make(&tRefl, GLR_WIDTH, GLR_HEIGHT, 1, sReflDS, "reflexo");
    for (i = 0; i < 3; i++) {
        tgt_make(&tHalf[i], GLR_HALF_W, GLR_HALF_H, 1, 0, "metade");
    }
    tgt_make(&tReflPrep, GLR_HALF_W, GLR_HALF_H, 1, 0, "reflexo preparado");
    tgt_make(&tTintHalf, GLR_HALF_W, GLR_HALF_H, 0, 0, "fundo do esmaecimento");
    tgt_make(&tSoft, 256, 256, 1, 0, "camada 1C");
    tgt_make(&tGlowB, GLR_GLOW_W, GLR_GLOW_H, 1, 0, "brilho B");
    tgt_make(&tGlowA, GLR_GLOW_W, GLR_GLOW_H, 1, 0, "brilho A");
    glClearColor(0, 0, 0, 0);
    self_test();
    {   /* (Vita) todos os shaders ja no inicio (com a tela de progresso): compilar no meio do jogo dava as
         * travadas ao trocar de sala; da 2a vez em diante vem do cache (ux0:data/hg/shaders) */
        int k, tm, tcc, ka, vd, done = 0, total = NPOST + 3 + 2 * 2 * 2 * 3;
        unsigned long long t0 = glr_now_us();

        ui_progress(0, total);
        for (k = 0; k < NPOST; k++) {
            int miss = sCacheMiss;

            post_prog(kPost[k].mode);
            done++;
            if (sCacheMiss != miss || (done & 7) == 0) ui_progress(done, total);
        }
        for (tm = 0; tm < 3; tm++) for (tcc = 0; tcc < 2; tcc++) for (ka = 0; ka < 2; ka++) for (vd = 0; vd < 3; vd++) {
            int miss = sCacheMiss;

            if (tm == 0 && (tcc || ka)) continue;
            mesh_prog(tm, tcc, ka, vd);
            done++;
            if (sCacheMiss != miss || (done & 7) == 0) ui_progress(done, total);
        }
        ui_progress(total, total);
        hg_vita_log("[render] shaders prontos em %.1f s (%d do cache, %d compilados)\n", (glr_now_us() - t0) / 1e6,
                    sCacheHits, sCacheMiss);
    }
    post_bench();
    hg_vita_log("[render] pronto: cena 640x448, saida %s, efeitos %s; memoria livre do vitaGL %u KB\n",
                sWide ? "widescreen 16:9" : sStretch ? "esticada 960x544" : "4:3 (725x544)", sNoFx ? "DESLIGADOS" : "ligados",
                (unsigned)(vglMemFree(VGL_MEM_ALL) / 1024));
    sOk = 1;
    return 1;
}


/* ---------------- autoteste da GPU (no inicio, resultado no log) ---------------- */

static void clear_full(const Tgt *t, int color, int depth, int stencil, int stencilValue);

static GLuint st_prog(GLuint vs, const char *what) {
    static const char *fs =
        "float4 main(float2 vSt : TEXCOORD0, float4 vCol : TEXCOORD1, float vDepth : TEXCOORD2,\n"
        "  uniform float uFba, uniform float3 uFixMul, uniform float uAlphaSet) : COLOR {\n"
        "  float4 c = saturate(vCol);\n  if (uFba > 0.5) c.a = 1.0;\n  c.rgb *= uFixMul;\n"
        "  if (uAlphaSet >= 0.0) c.a = uAlphaSet;\n  return c;\n}\n";
    return link_prog(vs, shader_cg(GL_FRAGMENT_SHADER, fs, what), 0, what);
}

static void st_read(uint8_t *px) {
    px[0] = px[1] = px[2] = px[3] = 0;
    bind_fbo(tColor.fbo, 1);
    glReadPixels(320, 224, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, px);
}

/* um triangulo no meio da tela (z do GL = zgl), cor (200, 40, 0, 128); o pixel do meio */
static void st_draw(GLuint prog, float zgl, float shiftx, uint8_t *px) {
    GlrVertex v[6];
    static const uint32_t ix[3] = {3, 4, 5};
    float m[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    GlrDraw d;
    int k;

    memset(v, 0, sizeof(v));
    for (k = 0; k < 6; k++) {
        v[k].x = k < 3 ? 5.0f : (k == 3 ? -0.1f : k == 4 ? 0.1f : 0.0f);
        v[k].y = k < 3 ? 5.0f : (k == 5 ? -0.1f : 0.1f);
        v[k].z = -zgl;
        v[k].rgba[0] = 200; v[k].rgba[1] = 40; v[k].rgba[2] = 0; v[k].rgba[3] = 128;
    }
    m[12] = shiftx;
    clear_full(&tColor, 1, 1, 1, 0);
    bind_tgt(&tColor);
    set_cm(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    set_depth(0); set_stencil(0); set_blend(0);
    glBindBuffer(GL_ARRAY_BUFFER, sVbo);
    glBufferData(GL_ARRAY_BUFFER, sizeof(v), v, GL_STREAM_DRAW);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, sIbo);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, sizeof(ix), ix, GL_STREAM_DRAW);
    sAttr = -1;
    sPtrSrc = -1;
    attr_mesh();
    use(prog);
    glUniform4f(glGetUniformLocation(prog, "uM0"), m[0], m[1], m[2], m[3]);
    glUniform4f(glGetUniformLocation(prog, "uM1"), m[4], m[5], m[6], m[7]);
    glUniform4f(glGetUniformLocation(prog, "uM2"), m[8], m[9], m[10], m[11]);
    glUniform4f(glGetUniformLocation(prog, "uM3"), m[12], m[13], m[14], m[15]);
    glUniform2f(glGetUniformLocation(prog, "uClip"), 1.0f, 1.0f);
    glUniform1f(glGetUniformLocation(prog, "uFba"), 0.0f);
    glUniform3f(glGetUniformLocation(prog, "uFixMul"), 1.0f, 1.0f, 1.0f);
    glUniform1f(glGetUniformLocation(prog, "uAlphaSet"), -1.0f);
    apply_state();
    memset(&d, 0, sizeof(d));
    d.n = 3;
    d.ifirst = 0;
    draw_tris(&d);
    st_read(px);
}

static int st_lit(const uint8_t *px) { return px[0] > 180 && px[1] > 50 && px[1] < 110 && px[2] < 40; }

static void self_test(void) {
    uint8_t c[4], a[4], b[4], z1[4], z2[4], r1[4], r2[4], sh[4];
    GLuint pa = st_prog(sMeshVs, "autoteste"), pb = st_prog(sMeshVsZ, "autoteste z");

    /* a leitura funciona? (limpa de verde e le) */
    bind_tgt(&tColor);
    set_cm(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glClearColor(0.0f, 1.0f, 0.0f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);
    glClearColor(0, 0, 0, 0);
    st_read(c);
    hg_vita_log("[autoteste] leitura de pixel: %d %d %d (esperado 0 255 0) %s\n", c[0], c[1], c[2],
                c[1] > 200 && c[0] < 50 ? "ok" : "NAO FUNCIONA - autoteste inconclusivo");
    if (!(c[1] > 200 && c[0] < 50) || !pa || !pb) {
        return;
    }
    st_draw(pa, 0.0f, 0.0f, a);
    st_draw(pa, -0.5f, 0.0f, z1);
    st_draw(pa, 0.5f, 0.0f, z2);
    st_draw(pb, -0.5f, 0.0f, r1);
    st_draw(pb, 0.5f, 0.0f, r2);
    st_draw(pa, 0.0f, 0.5f, sh);
    memset(b, 0, sizeof(b));
    hg_vita_log("[autoteste] triangulo z=0: %d %d %d (esperado ~255 79 0) %s\n", a[0], a[1], a[2], st_lit(a) ? "ok" : "FALHOU");
    hg_vita_log("[autoteste] z=-0.5: %s, z=+0.5: %s | com z remapeado: z=-0.5 %s, z=+0.5 %s\n",
                st_lit(z1) ? "aparece" : "some", st_lit(z2) ? "aparece" : "some",
                st_lit(r1) ? "aparece" : "some", st_lit(r2) ? "aparece" : "some");
    hg_vita_log("[autoteste] matriz deslocada (deve sumir do meio): %s\n", st_lit(sh) ? "NAO sumiu - uniformes de vertice ignorados!" : "ok");
    if ((!st_lit(z1) || !st_lit(a)) && st_lit(r1) && st_lit(r2)) {
        sZRemap = 1;
        memset(sMeshProg, 0, sizeof(sMeshProg));
        memset(sMeshTried, 0, sizeof(sMeshTried));
        hg_vita_log("[autoteste] a GPU recorta z negativo: usando z remapeado\n");
    }
    clear_full(&tColor, 1, 1, 1, 0);
}

/* ---------------- passos ---------------- */

/* um passo (modo) em `dst` (viewport inteiro) com t0/t1/t2 */
static int sProfOn, sProfReq;
static double sModeUs[64];
static int sModeN[64];
unsigned long long glr_now_us(void);
static int post_vp(int mode, const Tgt *dst, int vx, int vy, int vw, int vh, const Tgt *t0, const Tgt *t1,
                   const Tgt *t2) {
    GLuint p = post_prog(mode);
    const GLint *l;

    if (p == 0) {
        return 0;
    }
    l = sPostLoc[mode];
    /* (Vita) so o quadro (tColor) e a tela guardam o alfa quando o passo nao o grava; os alvos de
     * trabalho gravam sempre o alfa (a caustica e o foco leem o alfa que o passo anterior fez) */
    int alphaForced = dst != &tColor && dst->fbo != 0 && !sCm[3];

    if (alphaForced) {
        set_cm(sCm[0], sCm[1], sCm[2], GL_TRUE);
    }
    bind_fbo(dst->fbo, dst->ds);
    glViewport(vx, vy, vw, vh);
    use(p);
    if (l[PL_VP] >= 0) glUniform4f(l[PL_VP], (float)vx, (float)vy, (float)vw, (float)vh);
    if (l[PL_COLOR] >= 0) glUniform4f(l[PL_COLOR], uColorV[0], uColorV[1], uColorV[2], uColorV[3]);
    if (l[PL_COLOR2] >= 0) glUniform4f(l[PL_COLOR2], uColor2V[0], uColor2V[1], uColor2V[2], uColor2V[3]);
    if (l[PL_RANGE] >= 0) glUniform2f(l[PL_RANGE], uRangeV[0], uRangeV[1]);
    if (l[PL_BAND] >= 0) glUniform4f(l[PL_BAND], uBandV[0], uBandV[1], uBandV[2], uBandV[3]);
    if (l[PL_OFF] >= 0) glUniform2f(l[PL_OFF], uOffV[0], uOffV[1]);
    if (l[PL_FIX] >= 0) glUniform1f(l[PL_FIX], uFixV);
    if (t0 != NULL) {
        bind_tex(0, t0->tex);
        if (l[PL_SZ0] >= 0) glUniform2f(l[PL_SZ0], (float)t0->w, (float)t0->h);
    }
    if (t1 != NULL) {
        bind_tex(1, t1->tex);
        if (l[PL_SZ1] >= 0) glUniform2f(l[PL_SZ1], (float)t1->w, (float)t1->h);
    }
    if (t2 != NULL) {
        bind_tex(2, t2->tex);
        if (l[PL_SZ2] >= 0) glUniform2f(l[PL_SZ2], (float)t2->w, (float)t2->h);
    }
    attr_quad();
    apply_state();
    if (sProfOn) {
        unsigned long long t0;

        glFinish();
        t0 = glr_now_us();
        glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
        glFinish();
        sModeUs[mode & 63] += (double)(glr_now_us() - t0);
        sModeN[mode & 63]++;
    } else {
        glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    }
    glr_vita_posts++;
    if (alphaForced) {
        set_cm(sCm[0], sCm[1], sCm[2], GL_FALSE);
    }
    return 1;
}

static int post(int mode, const Tgt *dst, const Tgt *t0, const Tgt *t1);

/* (Vita) tela de "preparando shaders": letras de 5x7 desenhadas com retangulos */
static const struct { char c; uint8_t r[7]; } kFont[] = {
    {'A', {14, 17, 17, 31, 17, 17, 17}}, {'D', {30, 17, 17, 17, 17, 17, 30}}, {'E', {31, 16, 16, 30, 16, 16, 31}},
    {'H', {17, 17, 17, 31, 17, 17, 17}}, {'I', {14, 4, 4, 4, 4, 4, 14}}, {'M', {17, 27, 21, 21, 17, 17, 17}},
    {'N', {17, 25, 21, 19, 17, 17, 17}}, {'O', {14, 17, 17, 17, 17, 17, 14}}, {'P', {30, 17, 17, 30, 16, 16, 16}},
    {'R', {30, 17, 17, 30, 20, 18, 17}}, {'S', {15, 16, 16, 14, 1, 1, 30}}, {'V', {17, 17, 17, 17, 17, 10, 4}},
    {'Z', {31, 1, 2, 4, 8, 16, 31}}, {'B', {30, 17, 17, 30, 17, 17, 30}}, {'C', {14, 17, 16, 16, 16, 17, 14}},
    {'F', {31, 16, 16, 30, 16, 16, 16}}, {'L', {16, 16, 16, 16, 16, 16, 31}}, {'T', {31, 4, 4, 4, 4, 4, 4}},
    {'U', {17, 17, 17, 17, 17, 17, 14}}, {'X', {17, 17, 10, 4, 10, 17, 17}}, {'G', {14, 17, 16, 23, 17, 17, 15}}, {'0', {14, 17, 19, 21, 25, 17, 14}}, {'1', {4, 12, 4, 4, 4, 4, 14}},
    {'2', {14, 17, 1, 2, 4, 8, 31}}, {'3', {30, 1, 1, 14, 1, 1, 30}}, {'4', {2, 6, 10, 18, 31, 2, 2}},
    {'5', {31, 16, 30, 1, 1, 17, 14}}, {'6', {6, 8, 16, 30, 17, 17, 14}}, {'7', {31, 1, 2, 4, 8, 8, 8}},
    {'8', {14, 17, 17, 14, 17, 17, 14}}, {'9', {14, 17, 17, 15, 1, 2, 12}}, {'%', {24, 25, 2, 4, 8, 19, 3}},
};
static const Tgt *sUiTgt;   /* NULL: a tela */
static int sUiX;
static void ui_rect(int x, int y, int w, int h, float r, float g, float b) {
    Tgt screen = {0, 0, 960, 544, 0};
    const Tgt *t = sUiTgt != NULL ? sUiTgt : &screen;

    pu_color(r, g, b, 1.0f);
    post_vp(41, t, x - sUiX, t->h - y - h, w, h, NULL, NULL, NULL);
}
static void ui_text(const char *t, int x, int y, int sc) {
    for (; *t; t++, x += 6 * sc) {
        int k, row, col;

        for (k = 0; k < (int)(sizeof(kFont) / sizeof(kFont[0])) && kFont[k].c != *t; k++) {
        }
        if (k == (int)(sizeof(kFont) / sizeof(kFont[0]))) {
            continue;
        }
        for (row = 0; row < 7; row++) {
            for (col = 0; col < 5; col++) {
                int run = 0;

                while (col + run < 5 && (kFont[k].r[row] >> (4 - col - run)) & 1) {
                    run++;
                }
                if (run) {
                    ui_rect(x + col * sc, y + row * sc, run * sc, sc, 0.85f, 0.8f, 0.7f);
                    col += run - 1;
                }
            }
        }
    }
}
/* (Vita) painel de efeitos na borda direita (toque): liga e desliga cada efeito na hora */
static int sShotPending, sShotScene, sShotN;
volatile unsigned char glr_fx_off[32];
volatile int glr_fx_panel;
static const struct { const char *name; int post; } kFxBtn[] = {
    {"NEBLINA", POST_FOG}, {"BRILHO", POST_BLOOM}, {"HALO", POST_GLOW}, {"TELA2", POST_SCREEN2},
    {"VINHETA", POST_VIGNETTE}, {"CAUSTICA", POST_CAUSTIC}, {"FOCO", POST_DOF}, {"REFLEXO", POST_REFL},
    {"SOMBRA", POST_SHADOW_FILL}, {"CALOR", POST_HAZE}, {"ZOOM", POST_ZOOM_BLUR}, {"PANICO", POST_PANIC},
    {"NEGATIVO", POST_NEGATIVE}, {"SUAVE", 24}, {"TINTA", 25}, {"LUZ", 26}, {"FADE", 27}, {"TODOS", 0}, {"FOTO", 28},
    {"SEM CENARIO", 29}, {"SEM PERSON", 30}, {"SEM OUTROS", 31},
};
#define FX_N ((int)(sizeof(kFxBtn) / sizeof(kFxBtn[0])))
/* (Vita) o painel em duas colunas (x 640..960), 11 botoes cada */
#define FX_PX 640
#define FX_PW 320
#define FX_W 152
#define FX_Y0 36
#define FX_H 34
#define FX_STEP 40
#define FX_ROWS 11
static int fx_bx(int k) { return FX_PX + 4 + (k / FX_ROWS) * 160; }
static int fx_by(int k) { return FX_Y0 + (k % FX_ROWS) * FX_STEP; }
static int fx_special(int post) { return post == 0 || post >= 28; }

/* um toque novo na tela frontal (pixels da tela, 960 x 544); 1 se foi do painel */
int glr_fx_touch(int x, int y) {
    int k, hit = -1;

    if (x >= 920 && y >= 0 && y < 30) {
        glr_fx_panel ^= 1;
        sPanelDirty = 1;
        return 1;
    }
    if (!glr_fx_panel || x < FX_PX) {
        return 0;
    }
    for (k = 0; k < FX_N; k++) {
        if (x >= fx_bx(k) && x < fx_bx(k) + FX_W && y >= fx_by(k) && y < fx_by(k) + FX_H) {
            hit = k;
        }
    }
    if (hit < 0) {
        return 1;
    }
    k = hit;
    if (kFxBtn[k].post == 28) {   /* foto da tela + resumo do quadro no log (diagnostico) */
        if (!sShotPending) {
            sShotPending = 1;
            sShotScene = 0;
        }
        sProfReq = 1;   /* (e um quadro medido: o que a GPU gasta em cada parte, no log) */
        hg_vita_log("[foto] pedida pelo painel\n");
        return 1;
    }
    if (kFxBtn[k].post == 0) {
        int j, anyOn = 0;

        for (j = 0; j < FX_N; j++) if (!fx_special(kFxBtn[j].post)) anyOn |= !glr_fx_off[kFxBtn[j].post];
        for (j = 0; j < FX_N; j++) if (!fx_special(kFxBtn[j].post)) glr_fx_off[kFxBtn[j].post] = (unsigned char)anyOn;
        hg_vita_log("[efeitos] todos %s\n", anyOn ? "desligados" : "ligados");
    } else {
        glr_fx_off[kFxBtn[k].post] ^= 1;
        hg_vita_log("[efeitos] %s %s\n", kFxBtn[k].name,
                    kFxBtn[k].post >= 29 ? (glr_fx_off[kFxBtn[k].post] ? "ATIVO" : "normal")
                                         : (glr_fx_off[kFxBtn[k].post] ? "desligado" : "ligado"));
    }
    sPanelDirty = 1;
    return 1;
}

/* o painel desenhado numa textura (320 x 544, de x 640) so quando muda; a cada quadro, um passo so */
static void fx_panel_render(void) {
    int k;

    sUiTgt = &tPanel;
    sUiX = FX_PX;
    set_cm(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    bind_tgt(&tPanel);
    glClearColor(0, 0, 0, 0);
    glClear(GL_COLOR_BUFFER_BIT);
    ui_rect(920, 0, 40, 30, 0.15f, 0.15f, 0.2f);
    ui_text("FX", 927, 8, 2);
    if (glr_fx_panel) {
        for (k = 0; k < FX_N; k++) {
            int x = fx_bx(k), y = fx_by(k), post = kFxBtn[k].post, off = post ? glr_fx_off[post] : 0;

            if (post == 0 || post == 28) {
                ui_rect(x, y, FX_W, FX_H, 0.2f, 0.2f, 0.3f);
            } else if (post >= 29) {   /* testes: azul normal, laranja ativo */
                if (off) ui_rect(x, y, FX_W, FX_H, 0.75f, 0.4f, 0.05f);
                else ui_rect(x, y, FX_W, FX_H, 0.1f, 0.2f, 0.45f);
            } else if (off) {
                ui_rect(x, y, FX_W, FX_H, 0.55f, 0.08f, 0.08f);
            } else {
                ui_rect(x, y, FX_W, FX_H, 0.08f, 0.42f, 0.12f);
            }
            ui_text(kFxBtn[k].name, x + 8, y + 10, 2);
        }
    }
    sUiTgt = NULL;
    sUiX = 0;
}

static void fx_panel_draw(void) {
    Tgt screen = {0, 0, 960, 544, 0};

    set_depth(0); set_stencil(0);
    if (tPanel.fbo == 0) {
        tgt_make(&tPanel, FX_PW, 544, 0, 0, "painel");
        sPanelDirty = 1;
    }
    if (sPanelDirty) {
        set_blend(0);
        fx_panel_render();
        sPanelDirty = 0;
    }
    set_cm(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    set_blend(1);
    blend_func(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    pu_range((float)FX_PX, 0.0f);
    pu_color2((float)FX_PW, 544.0f, 0.0f, 0.0f);
    post_vp(47, &screen, FX_PX, 0, FX_PW, 544, &tPanel, NULL, NULL);
    set_blend(0);
}

static void ui_progress(int done, int total) {
    char line[48];
    int pct = total > 0 ? done * 100 / total : 100, w = 600;

    set_depth(0); set_stencil(0); set_blend(0);
    set_cm(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    ui_rect(0, 0, 960, 544, 0.02f, 0.02f, 0.03f);
    snprintf(line, sizeof(line), "PREPARANDO SHADERS %d%%", pct);
    ui_text(line, 480 - (int)strlen(line) * 15, 200, 5);
    ui_rect(180, 280, w, 24, 0.25f, 0.22f, 0.2f);
    ui_rect(184, 284, (w - 8) * pct / 100, 16, 0.75f, 0.12f, 0.1f);
    ui_text("SO NA PRIMEIRA VEZ", 480 - 18 * 9, 340, 3);
#ifndef GLR_HOSTCHECK
    vglSwapBuffers(GL_FALSE);
#endif
}

/* (Vita) medicao no inicio: quanto a GPU leva em cada passo de efeito (sem jogo nenhum) */
static void post_bench(void) {
    static const struct { int mode; Tgt *dst, *t0, *t1; } k[] = {
        {41, &tColor, NULL, NULL}, {40, &tCopy, &tColor, NULL}, {2, &tHalf[0], &tColor, NULL},
        {3, &tHalf[1], &tHalf[0], NULL}, {4, &tHalf[2], &tHalf[0], &tHalf[1]}, {5, &tGlowA, &tGlowB, &tHalf[2]},
        {6, &tColor, &tHalf[2], NULL}, {7, &tHalf[1], &tHalf[0], NULL}, {8, &tHalf[1], &tHalf[0], NULL},
        {9, &tColor, &tHalf[1], &tCopy}, {25, &tColor, &tCopy, &tTintHalf}, {43, &tColor, NULL, NULL},
        {24, &tHalf[0], &tShadow, NULL}, {0, &tGlowA, &tGlowB, NULL}, {1, &tColor, &tGlowB, NULL},
    };
    char line[900];
    int i, n = 0, r;

    set_depth(0); set_stencil(0); set_blend(0);
    set_cm(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    pu_fix(64.0f); pu_color(128.0f, 128.0f, 128.0f, 128.0f); pu_range(0.0f, 0.0f);
    pu_color2((float)GLR_WIDTH, (float)GLR_HEIGHT, 0.0f, 0.0f);
    n += snprintf(line + n, sizeof(line) - n, "[bench] ms por passo (1 / 4 seguidos):");
    for (i = 0; i < (int)(sizeof(k) / sizeof(k[0])); i++) {
        unsigned long long t0, t1, t2;

        if (k[i].dst->fbo == 0 || !post(k[i].mode, k[i].dst, k[i].t0, k[i].t1)) {   /* (compila) */
            continue;
        }
        bind_fbo(0, 0);
        glFinish();
        t0 = glr_now_us();
        post(k[i].mode, k[i].dst, k[i].t0, k[i].t1);
        glFinish();
        t1 = glr_now_us();
        for (r = 0; r < 4; r++) {
            post(k[i].mode, k[i].dst, k[i].t0, k[i].t1);
        }
        glFinish();
        t2 = glr_now_us();
        n += snprintf(line + n, sizeof(line) - n, " m%d=%.2f/%.2f", k[i].mode, (t1 - t0) / 1000.0, (t2 - t1) / 4000.0);
    }
    hg_vita_log("%s\n", line);
}

static int post(int mode, const Tgt *dst, const Tgt *t0, const Tgt *t1) {
    return post_vp(mode, dst, 0, 0, dst->w, dst->h, t0, t1, NULL);
}

/* copia de cor de um alvo para outro do mesmo tamanho (no lugar do glBlitFramebuffer) */
static void copy_tgt(const Tgt *src, const Tgt *dst) {
    int b = wBlend, s = wStencil, d = wDepth;
    GLboolean cm[4] = {sCm[0], sCm[1], sCm[2], sCm[3]};

    set_cm(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    set_blend(0); set_stencil(0); set_depth(0);
    pu_range(0.0f, 0.0f);
    pu_color2((float)dst->w, (float)dst->h, 0.0f, 0.0f);
    post(40, dst, src, NULL);
    set_cm(cm[0], cm[1], cm[2], cm[3]);
    set_blend(b); set_stencil(s); set_depth(d);
}

/* limpar so os canais da mascara de cor atual (o glClear do vitaGL pode nao respeitar a mascara) */
static void fill_tgt(const Tgt *dst, float r, float g, float b, float a) {
    int bl = wBlend, s = wStencil, d = wDepth;

    set_blend(0); set_stencil(0); set_depth(0);
    pu_color(r, g, b, a);
    post(41, dst, NULL, NULL);
    set_blend(bl); set_stencil(s); set_depth(d);
}

static void clear_full(const Tgt *t, int color, int depth, int stencil, int stencilValue) {
    GLbitfield m = 0;
    GLboolean cm[4] = {sCm[0], sCm[1], sCm[2], sCm[3]};

    bind_tgt(t);
    set_cm(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    if (color) { glClearColor(0, 0, 0, 0); m |= GL_COLOR_BUFFER_BIT; }
    if (depth) { depth_mask(GL_TRUE); glClearDepthf(1.0f); m |= GL_DEPTH_BUFFER_BIT; }
    if (stencil) { glStencilMask(0xFF); glClearStencil(stencilValue); m |= GL_STENCIL_BUFFER_BIT; }
    glClear(m);
    set_cm(cm[0], cm[1], cm[2], cm[3]);
}

/* o alfa do quadro a 0 (o resto intacto) */
static void alpha_clear(const Tgt *t) {
    /* (Vita) pela mistura, alem da mascara: cor = destino, alfa = 0 (nao depende do color mask) */
    int bl = wBlend, s = wStencil, d = wDepth;

    set_cm(GL_FALSE, GL_FALSE, GL_FALSE, GL_TRUE);
    set_stencil(0); set_depth(0);
    set_blend(1);
    blend_sep(GL_ZERO, GL_ONE, GL_ZERO, GL_ZERO);
    pu_color(0, 0, 0, 0);
    post(41, t, NULL, NULL);
    set_blend(bl); set_stencil(s); set_depth(d);
}


/* ---------------- fotos de diagnostico (ux0:data/hg/foto_N_*.bmp) ---------------- */

static uint8_t *sShotBuf;

void glr_vita_request_shot(void) {
    if (sDiag && !sShotPending) {
        sShotPending = 2;
        sShotScene = 0;
    }
}

static void save_bmp(const char *path, const uint8_t *rgba, int w, int h) {
    FILE *f = fopen(path, "wb");
    uint8_t hd[54] = {'B', 'M'};
    uint32_t row = (uint32_t)w * 3, size = 54 + row * h, v;
    int x, y;
    static uint8_t line[960 * 3];

    if (f == NULL) {
        return;
    }
    v = size; memcpy(hd + 2, &v, 4);
    v = 54; memcpy(hd + 10, &v, 4);
    v = 40; memcpy(hd + 14, &v, 4);
    v = (uint32_t)w; memcpy(hd + 18, &v, 4);
    v = (uint32_t)h; memcpy(hd + 22, &v, 4);
    hd[26] = 1; hd[28] = 24;
    fwrite(hd, 1, 54, f);
    for (y = 0; y < h; y++) {   /* o GL le de baixo para cima, como o BMP */
        for (x = 0; x < w; x++) {
            line[x * 3] = rgba[(y * w + x) * 4 + 2];
            line[x * 3 + 1] = rgba[(y * w + x) * 4 + 1];
            line[x * 3 + 2] = rgba[(y * w + x) * 4];
        }
        fwrite(line, 1, row, f);
    }
    fclose(f);
}

static void shot(GLuint fbo, int w, int h, const char *name) {
    char path[96];

    if (sShotBuf == NULL) {
        sShotBuf = malloc(960 * 544 * 4);
        if (sShotBuf == NULL) {
            return;
        }
    }
    bind_fbo(fbo, 0);
    glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, sShotBuf);
    snprintf(path, sizeof(path), "ux0:data/hg/foto_%d_%s.bmp", sShotN, name);
    save_bmp(path, sShotBuf, w, h);
    hg_vita_log("[foto] %s\n", path);
}

/* ---------------- passo de profundidade de visao ---------------- */


static const GlrFrame *sF;          /* o quadro sendo mostrado */
static long long *sOrder;
static int sLastDS = 0x7FFFFFFF;    /* (Vita) o ultimo desenho (na ordem) que usa o Z/stencil da cena */
static int sColorDSOn = -1;
static int sDoneUpTo;               /* desenhos ja processados (na ordem) */
static int sVdValid;                /* tVD reflete os desenhos ate aqui */
static int sVdDraws;                /* desenhos que gravam profundidade de visao, ate aqui */
static int sVdDrawsAtBuild = -1;

static int writes_view_depth(const GlrDraw *d) {
    return !d->post && !(d->prim & (GLR_PRIM_STENCIL | GLR_PRIM_MASK | GLR_PRIM_NOZW)) && d->layer != 6 &&
           d->layer != 0x0D && d->layer != 0x17;
}

static int tex_mode_of(const GlrDraw *d, GLuint *tex);
static void mesh_uniforms(GLuint prog, const GLint *loc, const GlrDraw *d, float clip);

static unsigned sVdLastFrame = 0xFFFFFFF0u;
static uint32_t sVdLastSig;
extern unsigned glr_vita_drawn;

static uint32_t vd_camera_sig(void) {   /* a camera do cenario: a matriz do 1o desenho da camada 01 */
    int i;

    for (i = 0; i < sDoneUpTo; i++) {
        const GlrDraw *d = &sF->d[sOrder[i] & 0xFFFFFFFF];

        if (d->layer == 1 && writes_view_depth(d)) {
            uint32_t h = 2166136261u, w;
            int k;

            for (k = 0; k < 16; k++) {
                memcpy(&w, &d->mvp[k], 4);
                h = (h ^ w) * 16777619u;
            }
            return h;
        }
    }
    return 0;
}

static void view_depth_build(void) {
    int i, n = 0;
    uint32_t sig;

    if (sVdValid && sVdDrawsAtBuild == sVdDraws) {
        return;
    }
    /* (Vita) quadro sim, quadro nao, com a mesma camera: a profundidade do quadro anterior serve (o que
     * se mexe fica no maximo 1/30 s atrasado no desfoque; numa troca de camera e refeita na hora) */
    sig = vd_camera_sig();
    if (!sVdValid && sig != 0 && sig == sVdLastSig && sVdLastFrame + 1 == glr_vita_drawn) {
        sVdValid = 1;
        sVdDrawsAtBuild = sVdDraws;
        return;
    }
    sVdLastSig = sig;
    sVdLastFrame = glr_vita_drawn;
    glr_vita_vd_passes++;
    clear_full(&tVD, 1, 1, 0, 0);   /* (Vita) o Z deste alvo e so dele: limpo junto (senao nada passa no teste) */
    set_cm(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    depth_mask(GL_FALSE);
    depth_func(GL_LEQUAL);
    set_depth(1); set_stencil(0); set_blend(0);
    attr_mesh();
    for (i = 0; i < sDoneUpTo; i++) {
        const GlrDraw *d = &sF->d[sOrder[i] & 0xFFFFFFFF];
        GLuint t = 0, prog;
        int tm;

        if (!writes_view_depth(d)) {
            continue;
        }
        tm = tex_mode_of(d, &t);
        prog = mesh_prog(tm, tm ? (int)(d->tex0 >> 34) & 1 : 0, tm ? (d->prim & GLR_PRIM_KEEPA) != 0 : 0, 1);
        if (prog == 0) {
            continue;
        }
        use(prog);
        if (tm) {
            bind_tex(0, t);
        }
        {
            int tcc = tm ? (int)(d->tex0 >> 34) & 1 : 0, ka = tm ? (d->prim & GLR_PRIM_KEEPA) != 0 : 0;

            mesh_uniforms(prog, sMeshLoc[tm][tcc][ka][1], d, 1.0f);
        }
        if (d->prim & GLR_PRIM_NOZT) {
            set_depth(0);
        } else {
            set_depth(1);
        }
        apply_state();
        draw_tris(d);
        n++;
    }
    depth_func(GL_LESS);
    sVdValid = 1;
    sVdDrawsAtBuild = sVdDraws;
}

/* ---------------- texturas do jogo ---------------- */

static unsigned sTexChecked[1024];   /* o quadro em que o conteudo da entrada ja foi conferido */

unsigned long long glr_now_us(void);
static unsigned long long sTexUs, sArenaUs;   /* (Vita) tempo de texturas novas / arena no quadro (log [sala]) */
static int sTexNew;
static GLuint texture_for_impl(const TexEntry *t, int csa);

/* (Vita) texturas que sairam da memoria do jogo (troca de sala) ficam guardadas na GPU: voltar a
 * uma sala ja vista nao decodifica nem envia de novo (cada textura nova custava ~5 ms) */
#define TEXC_N 768
#define TEXC_BYTES (40u << 20)
typedef struct { uint32_t k1, k2; uint16_t w, h; uint8_t psm; int csa; GLuint tex; unsigned bytes, age; } TexCache;
static TexCache sTexC[TEXC_N];
static unsigned sTexCBytes, sTexCAge;
unsigned glr_vita_texcache_hits;

static uint32_t tex_k2(const TexEntry *t) {
    const uint8_t *img = (const uint8_t *)t + t->data;
    uint32_t n = ((uint32_t)t->imageQwc + t->clutQwc) * 16, c = 0x811C9DC5u ^ n, k, step;

    if (n < 4) return c;
    {   /* a paleta inteira */
        const uint8_t *clut = img + t->imageQwc * 16;
        uint32_t nc = (uint32_t)t->clutQwc * 16;

        for (k = 0; k + 4 <= nc; k += 4) {
            uint32_t v;

            memcpy(&v, clut + k, 4);
            c = (c ^ v) * 16777619u;
        }
    }
    step = (n / 4) / 8192 + 1;
    for (k = 0; k + 4 <= n; k += step * 4) {
        uint32_t v;

        memcpy(&v, img + k, 4);
        c = (c ^ v) * 16777619u;
    }
    return c;
}

static void texc_evict(TexCache *x) {
    if (x->tex != 0) {
        forget_tex(x->tex);
        glDeleteTextures(1, &x->tex);
        sTexCBytes -= x->bytes;
    }
    x->tex = 0;
}

static void texc_put(const GlrTex *e, const TexEntry *t) {
    int i, slot = -1;
    unsigned bytes = (unsigned)t->w * t->h * 4;

    for (i = 0; i < TEXC_N; i++) {
        if (sTexC[i].tex == 0) { slot = i; break; }
        if (slot < 0 || sTexC[i].age < sTexC[slot].age) slot = i;
    }
    texc_evict(&sTexC[slot]);
    while (sTexCBytes + bytes > TEXC_BYTES) {   /* as mais antigas saem */
        int old = -1;

        for (i = 0; i < TEXC_N; i++) {
            if (sTexC[i].tex != 0 && (old < 0 || sTexC[i].age < sTexC[old].age)) old = i;
        }
        if (old < 0) break;
        texc_evict(&sTexC[old]);
    }
    sTexC[slot].k1 = e->check; sTexC[slot].k2 = e->k2;
    sTexC[slot].w = t->w; sTexC[slot].h = t->h; sTexC[slot].psm = t->psm; sTexC[slot].csa = e->csa;
    sTexC[slot].tex = e->tex;
    sTexC[slot].bytes = bytes;
    sTexC[slot].age = ++sTexCAge;
    sTexCBytes += bytes;
}

static GLuint texc_take(uint32_t k1, uint32_t k2, const TexEntry *t, int csa) {
    int i;

    for (i = 0; i < TEXC_N; i++) {
        TexCache *x = &sTexC[i];

        if (x->tex != 0 && x->k1 == k1 && x->k2 == k2 && x->w == t->w && x->h == t->h && x->psm == t->psm && x->csa == csa) {
            GLuint r = x->tex;

            sTexCBytes -= x->bytes;
            x->tex = 0;
            return r;
        }
    }
    return 0;
}

static GLuint texture_for(const TexEntry *t, int csa) {
    unsigned long long t0 = glr_now_us();
    unsigned before = glr_vita_tex_uploads;
    GLuint r = texture_for_impl(t, csa);

    if (glr_vita_tex_uploads != before) {
        sTexUs += glr_now_us() - t0;
        sTexNew++;
    }
    return r;
}
static GLuint texture_for_impl(const TexEntry *t, int csa) {
    uint32_t h = ((uint32_t)(uintptr_t)t + (uint32_t)csa * 0x9E37u) * 2654435761u >> 22, check, i;
    GlrTex *e = NULL;

    for (i = 0; i < 1024; i++) {
        e = &sTex[(h + i) & 1023];
        if ((e->entry == t && e->csa == csa) || e->entry == NULL) {
            break;
        }
    }
    /* o hash do conteudo (centenas de leituras) so uma vez por quadro por textura */
    if (e->entry == t && e->csa == csa && sTexChecked[e - sTex] == glr_vita_drawn) {
        return e->tex;
    }
    check = tex_check(t);
    sTexChecked[e - sTex] = glr_vita_drawn;
    if (e->entry == t && e->csa == csa && e->check == check) {
        return e->tex;
    }
    if (e->tex != 0) {   /* (Vita) a antiga vai para o guarda */
        if (e->cw.w == 0) {
            forget_tex(e->tex);
            glDeleteTextures(1, &e->tex);
        } else {
            texc_put(e, &e->cw);
        }
        e->tex = 0;
    }
    e->entry = t;
    e->csa = csa;
    e->check = check;
    if (t->w == 0 || t->h == 0 || t->w > 1024 || t->h > 1024) {
        return 0;
    }
    e->k2 = tex_k2(t);
    e->cw = *t;
    {
        GLuint got = sTexCOff ? 0 : texc_take(check, e->k2, t, csa);

        if (got != 0) {
            e->tex = got;
            glr_vita_texcache_hits++;
            return got;
        }
    }
    if (sTexels == NULL) {
        sTexels = malloc(1024 * 1024 * sizeof(uint32_t));
    }
    if (!tex_decode(t, sTexels, csa)) {
        static int said[256];

        if (!said[t->psm]) {
            said[t->psm] = 1;
            hg_vita_log("[render] formato de textura 0x%02X nao tratado\n", t->psm);
        }
        return 0;
    }
    glGenTextures(1, &e->tex);
    forget_tex(e->tex);
    if (e->tex < sizeof(sTexOpq)) {
        uint32_t n = (uint32_t)t->w * t->h, k, mn = 255;

        uint32_t mx = 0, c1 = 0, c2 = 0, c3 = 0;

        for (k = 0; k < n; k++) {
            uint32_t a = sTexels[k] >> 24;
            mn = a < mn ? a : mn;
            mx = a > mx ? a : mx;
            c1 += a >= 0x20; c2 += a >= 0x40; c3 += a >= 0x60;
        }
        sTexOpq[e->tex] = mn >= 2;
        sTexAMin[e->tex] = (unsigned char)mn;
        sTexAMax[e->tex] = (unsigned char)mx;
        sTexAFrac[e->tex][0] = (unsigned char)(n ? c1 * 255 / n : 0);
        sTexAFrac[e->tex][1] = (unsigned char)(n ? c2 * 255 / n : 0);
        sTexAFrac[e->tex][2] = (unsigned char)(n ? c3 * 255 / n : 0);
    }
    bind_tex(0, e->tex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, t->w, t->h, 0, GL_RGBA, GL_UNSIGNED_BYTE, sTexels);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glr_vita_tex_uploads++;
    return e->tex;
}

/* ---------------- menu / hud do PC (teclado): nao usados no Vita ---------------- */

void glr_menu(const char *const *lines, int n, int sel) {
    (void)lines; (void)n; (void)sel;
}

void glr_hud(const char *const *lines, int n) {
    (void)lines; (void)n;
}

/* ---------------- o desenho do quadro ---------------- */

static int sTvCopied;

static int sFba;

static void mesh_state(void);
static int tex_mode_of(const GlrDraw *d, GLuint *tex);
static void draw_mesh(const GlrDraw *d, int tm, GLuint tex, float clip);
static void run_post(const GlrDraw *d);

static void tv_copy(void) {
    if (tTv.fbo == 0) {
        tgt_make(&tTv, 256, 256, 1, 0, "tv");
    }
    set_depth(0); set_blend(0); set_stencil(0);
    set_cm(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    post(37, &tTv, &tColor, NULL);
    mesh_state();
}



static void mesh_state(void) {   /* (nao troca o alvo: cada desenho escolhe o seu - trocar de alvo custa caro no Vita) */
    set_cm(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    sFba = 0;
    set_depth(1);
    depth_func(GL_LESS);
    depth_mask(GL_TRUE);
    set_blend(0);
    set_stencil(0);
    attr_mesh();
}

static void post_color(uint32_t rgba) {
    pu_color((float)(rgba & 0xFF), (float)((rgba >> 8) & 0xFF), (float)((rgba >> 16) & 0xFF), 0.0f);
    pu_fix((float)(rgba >> 25));   /* FIX: alfa / 2 */
}

/* os desenhos GLR_PRIM_GLOW juntados: desenhados em resolucao cheia contra o Z da cena e somados no B
 * de 128x112 (uma troca de alvo para todos, em vez de duas por desenho) */
static int sGlowList[1024], sGlowN, sGlowFullDirty, sGlowFullCleared;

static void glow_flush(void) {
    int b = wBlend, s = wStencil, dp = wDepth, k, fogWas = sFogOn;
    GLboolean cm[4] = {sCm[0], sCm[1], sCm[2], sCm[3]};

    if (sGlowN == 0) {
        return;
    }
    sFogOn = 0;
    clear_full(&tGlowFull, 1, 1, 0, 0);
    bind_tgt(&tGlowFull);
    set_cm(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    set_stencil(0);
    depth_mask(GL_FALSE);
    depth_func(GL_LESS);
    attr_mesh();
    sFba = 0;
    for (k = 0; k < sGlowN; k++) {
        const GlrDraw *d = &sF->d[sGlowList[k]];
        GLuint tex = 0;
        int tm = tex_mode_of(d, &tex);
        static int saidBlend;

        if (!saidBlend && (d->prim & 0x40) && !(d->prim & (GLR_PRIM_ADD | GLR_PRIM_FIXB))) {
            saidBlend = 1;
            hg_vita_log("[render] aviso: brilho com blend nao aditivo (aproximado como soma)\n");
        }
        bind_tgt(&tGlowFull);
        set_depth(!(d->prim & GLR_PRIM_NOZT));
        draw_mesh(d, tm, tex, 1.0f);
        if (d->prim & GLR_PRIM_SUB) {
            blend_eq(GL_FUNC_ADD);
        }
    }
    sGlowN = 0;
    set_cm(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    set_depth(0); set_stencil(0); set_blend(1);
    blend_eq(GL_FUNC_ADD);
    blend_sep(GL_ONE, GL_ONE, GL_ZERO, GL_ONE);
    post(42, &tGlowB, &tGlowFull, NULL);
    set_cm(cm[0], cm[1], cm[2], cm[3]);
    set_blend(b); set_stencil(s); set_depth(dp);
    depth_mask(GL_TRUE);
    sFogOn = fogWas;
}

static void glow_buffer_update(void) {   /* A -> B: (Vita) os dois trocam de lugar em vez de copiar (A e sempre
                                          * reescrito inteiro antes de ser lido de novo) */
    Tgt t = tGlowA;

    tGlowA = tGlowB;
    tGlowB = t;
}

static void shine_end(uint32_t col) {
    set_depth(0); set_blend(0);
    post(29, &tHalf[0], &tColor, NULL);
    post(30, &tHalf[1], &tHalf[0], NULL);
    set_cm(GL_TRUE, GL_TRUE, GL_TRUE, GL_FALSE);
    pu_color((float)(col & 0xFF), (float)((col >> 8) & 0xFF), (float)((col >> 16) & 0xFF), 0.0f);
    pu_fix(64.0f);
    set_blend(1);
    blend_func(GL_ONE, GL_ONE);
    post(6, &tColor, &tHalf[1], NULL);
    set_blend(0);
}

static void soft_begin(void) {
    alpha_clear(&tColor);
    set_cm(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
}

static void soft_end(void) {
    set_depth(0); set_blend(0);
    post(27, &tSoft, &tColor, NULL);
    set_cm(GL_TRUE, GL_TRUE, GL_TRUE, GL_FALSE);
    set_blend(1);
    blend_func(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    post(28, &tColor, &tSoft, NULL);
    set_blend(0);
}

static void tint_begin(void) {
    set_depth(0); set_blend(0);
    pu_fix(0.0f);
    post(2, &tTintHalf, &tColor, NULL);
    alpha_clear(&tColor);
}

static void tint_end(uint32_t t) {
    set_depth(0); set_blend(0);
    set_cm(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    copy_tgt(&tColor, &tCopy);
    set_cm(GL_TRUE, GL_TRUE, GL_TRUE, GL_FALSE);
    pu_color((float)(t & 0xFF), (float)((t >> 8) & 0xFF), (float)((t >> 16) & 0xFF), (float)(t >> 24));
    pu_off(t >= 0x81000000u, 0);
    post_vp(25, &tColor, 0, 0, GLR_WIDTH, GLR_HEIGHT, &tCopy, &tTintHalf, NULL);
}

static void shadow_end(void) {
    set_depth(0); set_blend(0);
    set_cm(GL_TRUE, GL_TRUE, GL_TRUE, GL_FALSE);
    post(24, &tHalf[0], &tShadow, NULL);
    pu_color(128.0f, 128.0f, 128.0f, 0.0f);
    pu_fix(64.0f);
    set_blend(1);
    blend_func(GL_ONE, GL_ONE);
    blend_eq(GL_FUNC_REVERSE_SUBTRACT);
    post(6, &tColor, &tHalf[0], NULL);
    blend_eq(GL_FUNC_ADD);
    set_blend(0);
}

static void bloom_flush(void);
static void late_end(const GlrFrame *f) {
    bloom_flush();
    GlrDraw g;
    int k;

    if (!f->late || glr_fx_off[27]) {
        return;
    }
    sForceDS++;   /* (Vita) o stencil da cena marca onde vao os efeitos: tem de sobreviver as trocas de alvo */
    clear_full(&tColor, 0, 0, 1, 0);
    copy_tgt(&tColor, &tCopy);
    set_depth(0);
    set_cm(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
    set_stencil(1);
    glStencilMask(0xFF);
    glStencilFunc(GL_ALWAYS, 1, 0xFF);
    glStencilOp(GL_KEEP, GL_KEEP, GL_REPLACE);
    post(31, &tColor, &tCopy, NULL);
    glStencilFunc(GL_EQUAL, 1, 0xFF);
    glStencilOp(GL_KEEP, GL_KEEP, GL_KEEP);
    memset(&g, 0, sizeof(g));
    for (k = 0; k < 2; k++) {
        if ((f->lateColor[k] >> 24) == 0) {
            continue;
        }
        g.post = POST_SCREEN2;
        g.tex0 = f->lateColor[k];
        g.prim = (uint32_t)(k == 1) | (uint32_t)(f->lateBlur != 0) << 1;
        run_post(&g);
    }
    for (k = f->nd - 1; k >= 0; k--) {
        if (f->d[k].post == POST_FOG) {
            run_post(&f->d[k]);
            break;
        }
    }
    set_stencil(0);
    sForceDS--;
}

unsigned long long glr_vita_post_us;
unsigned long long glr_now_us(void);

/* perfil da GPU: num quadro de vez em quando, espera a GPU (glFinish) entre as partes e mede */
static unsigned long long sProfLast;
static double sProfAcc[32];
/* (Vita) perfil por camada do jogo (layer): quanto da "geometria" vem de cada uma */
static double sLayerUs[256];
static int sLayerN[256], sProfLayer = -1;
static unsigned long long sLayerT0, sLayerPost0;
extern unsigned long long glr_vita_post_us;
static void prof_layer(int layer) {
    unsigned long long t;

    if (!sProfOn || layer == sProfLayer) {
        return;
    }
    glFinish();
    t = glr_now_us();
    if (sProfLayer >= 0) {
        double g = (double)(t - sLayerT0) - (double)(glr_vita_post_us - sLayerPost0);
        sLayerUs[sProfLayer & 255] += g > 0 ? g : 0;
        sLayerN[sProfLayer & 255]++;
    }
    sProfLayer = layer;
    sLayerT0 = t;
    sLayerPost0 = glr_vita_post_us;
}
static void prof_mark(int cat) {
    unsigned long long t;

    if (!sProfOn) {
        return;
    }
    glFinish();
    t = glr_now_us();
    sProfAcc[cat & 31] += (double)(t - sProfLast);
    sProfLast = t;
}
static void run_post_inner(const GlrDraw *d);

static void run_post(const GlrDraw *d) {
    unsigned long long t0 = glr_now_us();

    prof_mark(0);
    run_post_inner(d);
    prof_mark(d->post);
    glr_vita_post_us += glr_now_us() - t0;
}

static void post_color(uint32_t rgba);
/* (Vita) a soma do brilho no quadro, adiada: assim o brilho e o halo (camada 0x29) voltam ao quadro de uma vez so */
static void bloom_flush(void) {
    int b = wBlend, s = wStencil, dp = wDepth;

    if (!sBloomPend) {
        return;
    }
    sBloomPend = 0;
    set_depth(0); set_stencil(0);
    set_cm(GL_TRUE, GL_TRUE, GL_TRUE, GL_FALSE);
    post_color(sBloomRgba);
    set_blend(1);
    blend_func(GL_ONE, GL_ONE);
    blend_eq(sBloomSub ? GL_FUNC_REVERSE_SUBTRACT : GL_FUNC_ADD);
    post(6, &tColor, &tBloom, NULL);
    blend_eq(GL_FUNC_ADD);
    set_blend(b); set_stencil(s); set_depth(dp);
}

static uint32_t vd_camera_sig(void);
static void run_post_inner(const GlrDraw *d) {
    uint32_t rgba = (uint32_t)d->tex0;

    if (d->post != POST_GLOW) {
        bloom_flush();
    }

    if (sNoFx && d->post != POST_IMAGE && d->post != POST_ALPHA_CLEAR && d->post != POST_MASK_CLEAR) {
        return;
    }
    if (d->post < 32 && glr_fx_off[d->post] && d->post != POST_FOG) {   /* (Vita) desligado no painel */
        return;
    }
    set_depth(0);
    set_blend(0);
    set_cm(GL_TRUE, GL_TRUE, GL_TRUE, d->post == POST_FOG);
    switch (d->post) {
    case POST_ALPHA_CLEAR:
        alpha_clear(&tColor);
        break;
    case POST_CAUSTIC:
        {   /* (Vita) se o alfa da textura da grade passa do limite quase toda (nao e um desenho de luz,
             * e a grade inteira), o brilho cobriria o chao todo - o clarao: entao o brilho nao entra */
            GLuint ct = sCausticTex;
            int aref = (int)d->prim, b = aref >= 0x60 ? 2 : aref >= 0x40 ? 1 : 0, frac = 0, skip = 0;
            static GLuint lastTex = 0xFFFFFFFFu;
            static int lastRef = -1;

            if (ct != 0 && ct < sizeof(sTexAMin)) {
                frac = sTexAFrac[ct][b];
                skip = frac >= 180 || sTexAMin[ct] >= aref;
            }
            if (ct != lastTex || aref != lastRef) {
                lastTex = ct;
                lastRef = aref;
                hg_vita_log("[caustica] limite 0x%02X; textura da grade: alfa %u..%u, %d%% passa do limite -> brilho %s\n",
                            aref, ct < sizeof(sTexAMin) ? sTexAMin[ct] : 0, ct < sizeof(sTexAMax) ? sTexAMax[ct] : 0,
                            frac * 100 / 255, skip ? "DESLIGADO (cobriria a grade toda)" : "ligado");
            }
            sCausticTex = 0;
            if (skip) {
                break;
            }
        }
        pu_fix(0.0f);
        post(2, &tHalf[0], &tColor, NULL);
        pu_fix((float)d->prim);
        post(12, &tHalf[1], &tHalf[0], NULL);
        post(13, &tHalf[2], &tHalf[1], NULL);
        pu_color(128.0f, 128.0f, 128.0f, 0.0f);
        pu_fix(64.0f);
        set_blend(1);
        blend_func(GL_ONE, GL_ONE);
        post(6, &tColor, &tHalf[2], NULL);
        break;
    case POST_DOF: {
        static const int kOff[8][2] = {{-1, -1}, {-1, 1}, {1, -1}, {1, 1}, {-1, 0}, {1, 0}, {0, -1}, {0, 1}};
        int x = 0, y = 1, z = 2, k, t;

        view_depth_build();
        set_depth(0); set_blend(0);
        set_cm(GL_TRUE, GL_TRUE, GL_TRUE, GL_FALSE);
        pu_fix(0.0f);
        post(2, &tHalf[x], &tColor, NULL);
        copy_tgt(&tHalf[x], &tHalf[y]);
        for (k = 0; k < 8; k++) {
            int dst = k & 1 ? y : x, src = k & 1 ? x : y;

            pu_off(kOff[k][0], -kOff[k][1]);
            post(15, &tHalf[z], &tHalf[dst], &tHalf[src]);
            t = z;
            z = dst;
            if (k & 1) {
                y = t;
            } else {
                x = t;
            }
        }
        pu_band(d->mvp[0], d->mvp[1], d->mvp[2], d->mvp[3]);
        post_vp(16, &tHalf[z], 0, 0, GLR_HALF_W, GLR_HALF_H, &tHalf[y], NULL, &tVD);
        set_blend(1);
        blend_func(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        post(17, &tColor, &tHalf[z], NULL);
        break;
    }
    case POST_IMAGE:
        if (sImgDirty) {
            if (tImg.tex != 0) {
                forget_tex(tImg.tex);
                glDeleteTextures(1, &tImg.tex);
                tImg.tex = 0;
            }
            glr_lock();
            tgt_tex(&tImg, sImgW, sImgH, 1);
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, sImgW, sImgH, 0, GL_RGBA, GL_UNSIGNED_BYTE, sImgPixels);
            sImgDirty = 0;
            glr_unlock();
        }
        if (tImg.tex != 0) {
            if (sWide && (d->prim & 1)) {   /* (Vita) filme na tela toda: 4:3 no meio, faixas pretas dos lados */
                int vw = tColor.w * 3 / 4, vx = (tColor.w - vw) / 2;

                fill_tgt(&tColor, 0, 0, 0, 1);
                pu_range((float)vx, 0.0f);
                pu_color2((float)vw, (float)tColor.h, 0.0f, 0.0f);
                post_vp(46, &tColor, vx, 0, vw, tColor.h, &tImg, NULL, NULL);
                break;
            }
            if (!(d->prim & 1)) {
                set_blend(1);
                blend_func(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
            }
            post(26, &tColor, &tImg, NULL);
        }
        break;
    case POST_SHADOW_BEGIN:   /* a contagem volta a 0x7F (no stencil da cena) */
        clear_full(&tShadow, 0, 0, 1, 0x7F);
        break;
    case POST_SHADOW_FILL: {  /* a cor onde a contagem passa de 0x7F, dentro da caixa (coords ampliadas 2x) */
        int x0 = (int)(d->mvp[0] - 1728.0f), x1 = (int)(d->mvp[2] - 1728.0f);
        int y0 = (int)(2272.0f - d->mvp[3]), y1 = (int)(2272.0f - d->mvp[1]);
        int ex0 = (x0 - 160) * 2, ey0 = (y0 - 112) * 2, ex1 = (x1 + 1 - 160) * 2, ey1 = (y1 + 1 - 112) * 2;

        ex0 = ex0 < 0 ? 0 : ex0;
        ey0 = ey0 < 0 ? 0 : ey0;
        ex1 = ex1 > GLR_WIDTH ? GLR_WIDTH : ex1;
        ey1 = ey1 > GLR_HEIGHT ? GLR_HEIGHT : ey1;
        if (ex1 <= ex0 || ey1 <= ey0) {
            break;
        }
        bind_tgt(&tShadow);
        glEnable(GL_SCISSOR_TEST);
        glScissor(ex0, ey0, ex1 - ex0, ey1 - ey0);
        set_stencil(1);
        glStencilMask(0xFF);
        glStencilFunc(GL_LESS, 0x7F, 0xFF);
        glStencilOp(GL_KEEP, GL_KEEP, GL_KEEP);
        set_blend(1);
        blend_func(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        pu_color((float)(rgba & 0xFF), (float)((rgba >> 8) & 0xFF), (float)((rgba >> 16) & 0xFF), (float)(rgba >> 24));
        post(23, &tShadow, NULL, NULL);
        set_stencil(0);
        glDisable(GL_SCISSOR_TEST);
        break;
    }
    case POST_MASK_CLEAR:
        clear_full(&tMask, 1, 1, 0, 0);
        break;
    case POST_REFL: {
        float fix = (float)(int32_t)rgba / 128.0f;

        if (d->prim & 1) {
            post(18, &tReflPrep, &tRefl, NULL);
        }
        pu_off((d->prim >> 1) & 1, (d->prim >> 2) & 1);
        pu_range(d->mvp[0], 0.0f);
        pu_fix(fix > 1.0f ? 1.0f : fix);
        set_blend(1);
        blend_func(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        post(21, &tColor, &tReflPrep, &tMask);
        break;
    }
    case POST_HAZE:
        copy_tgt(&tColor, &tCopy);
        set_cm(GL_TRUE, GL_TRUE, GL_TRUE, GL_FALSE);
        pu_fix(rgba != 0 ? (float)(int32_t)rgba : 72.0f);
        pu_range(d->mvp[0], d->mvp[1]);
        pu_band(d->mvp[2], d->mvp[3], 0.0f, 0.0f);
        post(32, &tColor, &tCopy, NULL);
        break;
    case POST_MARKER:
        view_depth_build();
        set_depth(0); set_blend(0);
        copy_tgt(&tColor, &tCopy);
        set_cm(GL_TRUE, GL_TRUE, GL_TRUE, GL_FALSE);
        pu_fix((float)(int32_t)rgba);
        pu_range(d->mvp[4], 0.0f);
        pu_band(d->mvp[0], d->mvp[1], d->mvp[2], d->mvp[3]);
        post(36, &tColor, &tCopy, &tVD);
        break;
    case POST_NEGATIVE:
        copy_tgt(&tColor, &tCopy);
        set_cm(GL_TRUE, GL_TRUE, GL_TRUE, GL_FALSE);
        post(33, &tColor, &tCopy, NULL);
        break;
    case POST_ZOOM_BLUR:
        copy_tgt(&tColor, &tCopy);
        set_cm(GL_TRUE, GL_TRUE, GL_TRUE, GL_FALSE);
        post(34, &tColor, &tCopy, NULL);
        break;
    case POST_PANIC:
        copy_tgt(&tColor, &tCopy);
        set_cm(GL_TRUE, GL_TRUE, GL_TRUE, GL_FALSE);
        pu_fix((float)(int32_t)rgba);
        pu_range((float)((int32_t)d->prim >> 1), 0.0f);
        post(35, &tColor, &tCopy, NULL);
        break;
    case POST_VIGNETTE: {   /* (Vita) d * (1 - a/128): mascara pequena (so refeita quando muda) x o quadro */
        static Tgt tVig;
        static float lastFix = -1e9f, lastO = -1e9f;
        float fx = (float)(int32_t)rgba, o = (float)(int32_t)d->prim;

        if (tVig.fbo == 0) {
            tgt_make(&tVig, 128, 112, 1, 0, "vinheta");
        }
        if (fx != lastFix || o != lastO) {
            set_cm(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
            set_blend(0);
            pu_fix(fx);
            pu_range(o, 0.0f);
            post(44, &tVig, NULL, NULL);
            lastFix = fx;
            lastO = o;
        }
        set_cm(GL_TRUE, GL_TRUE, GL_TRUE, GL_FALSE);
        set_blend(1);
        blend_func(GL_ZERO, GL_SRC_COLOR);
        post(45, &tColor, &tVig, NULL);
        break;
    }
    case POST_FOG: {
        uint32_t c1 = (uint32_t)(d->tex0 >> 32);
        int st = wStencil;

        if (d == sFogDraw) {
            break;   /* ja aplicada nos desenhos (shader da cena) */
        }
        if (sShotPending && !sShotScene) {
            shot(tColor.fbo, GLR_WIDTH, GLR_HEIGHT, "cena_antes_da_neblina");
        }
        view_depth_build();
        if (sShotPending && !sShotScene) {
            shot(tVD.fbo, GLR_WIDTH, GLR_HEIGHT, "profundidade");
            sShotScene = 1;
        }
        set_depth(0);
        set_stencil(st);
        set_cm(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        pu_color2((float)(c1 & 0xFF), (float)((c1 >> 8) & 0xFF), (float)((c1 >> 16) & 0xFF), (float)(c1 >> 24));
        pu_color((float)(rgba & 0xFF), (float)((rgba >> 8) & 0xFF), (float)((rgba >> 16) & 0xFF), (float)(rgba >> 24));
        pu_range(d->mvp[0], d->mvp[1]);
        set_blend(1);
        blend_sep(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ZERO);
        post(10, &tColor, &tVD, NULL);
        break;
    }
    case POST_BLOOM: {
        /* (Vita) o brilho da meia tela (48 + 49) e refeito quadro sim, quadro nao com a camera parada; o
         * acumulo no halo (5) e a soma na tela acontecem todo quadro. A soma fica adiada (bloom_flush) */
        extern unsigned glr_vita_drawn;
        uint32_t sig = vd_camera_sig();
        int reuse = !sExactFx && tBloom.fbo != 0 && sig != 0 && sig == sBloomSig && sBloomFrame + 1 == glr_vita_drawn;

        glow_flush();
        if (tBloom.fbo == 0) {
            tgt_make(&tBloom, GLR_HALF_W, GLR_HALF_H, 1, 0, "brilho da meia tela");
        }
        set_cm(GL_TRUE, GL_TRUE, GL_TRUE, GL_FALSE);
        pu_fix(-1.0f);
        if (!reuse) {
            if (!sExactFx) {
                post(48, &tHalf[1], &tColor, NULL);
                post(49, &tBloom, &tColor, &tHalf[1]);
            } else {
                post(2, &tHalf[0], &tColor, NULL);
                post(3, &tHalf[1], &tHalf[0], NULL);
                post(4, &tBloom, &tHalf[0], &tHalf[1]);
            }
            sBloomSig = sig;
            sBloomFrame = glr_vita_drawn;
        }
        post(5, &tGlowA, &tGlowB, &tBloom);
        glow_buffer_update();
        sBloomRgba = rgba;
        sBloomSub = d->prim & 1;
        sBloomPend = 1;
        break;
    }
    case POST_GLOW:
        glow_flush();
        set_cm(GL_TRUE, GL_TRUE, GL_TRUE, GL_FALSE);
        post(0, &tGlowA, &tGlowB, NULL);
        glow_buffer_update();
        bloom_flush();   /* (o brilho e o halo entram no quadro juntos) */
        set_cm(GL_TRUE, GL_TRUE, GL_TRUE, GL_FALSE);
        set_blend(1);
        blend_func(GL_ONE, GL_ONE);
        post(1, &tColor, &tGlowB, NULL);
        break;
    case POST_SCREEN2:
        set_cm(GL_TRUE, GL_TRUE, GL_TRUE, GL_FALSE);
        pu_fix(0.0f);
        post(2, &tHalf[0], &tColor, NULL);
        post(d->prim & 2 ? 7 : 8, &tHalf[1], &tHalf[0], NULL);
        post_color(rgba);
        if (d->prim & 1) {
            copy_tgt(&tColor, &tCopy);
            set_cm(GL_TRUE, GL_TRUE, GL_TRUE, GL_FALSE);
            post(9, &tColor, &tHalf[1], &tCopy);
        } else {
            set_blend(1);
            blend_func(GL_ONE, GL_ONE);
            post(6, &tColor, &tHalf[1], NULL);
        }
        break;
    }
    set_blend(0);
}

static int cmp_order(const void *a, const void *b) {
    long long x = *(const long long *)a, y = *(const long long *)b;

    return x < y ? -1 : x > y;
}

/* modo de textura do desenho (0 sem, 1 modula, 2 decal) e a textura */
static int tex_mode_of(const GlrDraw *d, GLuint *tex) {
    GLuint t;

    if (!((d->prim & 0x10) && d->tex != NULL)) {
        return 0;
    }
    if (d->tex == &sScreenEntry) {
        if (!sTvCopied) {
            tv_copy();
            sTvCopied = 1;
        }
        t = tTv.tex;
    } else {
        t = texture_for((const TexEntry *)d->tex, (int)(d->tex0 >> 56) & 0x1F);
    }
    *tex = t;
    if (t == 0) {
        return 0;
    }
    return ((uint32_t)(d->tex0 >> 35) & 3) == 1 ? 2 : 1;
}

static const float kIdentity16[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};

/* uniformes do shader da cena so quando mudam (o mesmo valor de antes nao e reenviado) */

static void u4(const GLint *loc, int k, float x, float y, float z, float w) {
    int pi = (int)((loc - &sMeshLoc[0][0][0][0][0]) / 12);
    float *v;

    if (loc[k] < 0) {
        return;
    }
    if (pi < 0 || pi >= 3 * 2 * 2 * 3) {
        glUniform4f(loc[k], x, y, z, w);
        return;
    }
    v = sMeshUV[pi][k];
    if (sMeshUOk[pi][k] && v[0] == x && v[1] == y && v[2] == z && v[3] == w) {
        return;
    }
    v[0] = x; v[1] = y; v[2] = z; v[3] = w;
    sMeshUOk[pi][k] = 1;
    switch (k) {
    case ML_CLIP: glUniform2f(loc[k], x, y); break;
    case ML_FBA: case ML_ASET: case ML_CLIPX: glUniform1f(loc[k], x); break;
    case ML_FIX: glUniform3f(loc[k], x, y, z); break;
    default: glUniform4f(loc[k], x, y, z, w); break;
    }
}

static void mesh_uniforms(GLuint prog, const GLint *loc, const GlrDraw *d, float clip) {
    float cx = clip;

    (void)prog;
    if (sWide && d->flat != 1) {   /* 3D (flat 0) e 2D no formato 4:3 (flat 2) */
        cx *= 0.75f;   /* widescreen: o 3D ganha 1/3 a mais de largura (o 2D fica como esta) */
    }
    u4(loc, ML_M0, d->mvp[0], d->mvp[1], d->mvp[2], d->mvp[3]);
    u4(loc, ML_M1, d->mvp[4], d->mvp[5], d->mvp[6], d->mvp[7]);
    u4(loc, ML_M2, d->mvp[8], d->mvp[9], d->mvp[10], d->mvp[11]);
    u4(loc, ML_M3, d->mvp[12], d->mvp[13], d->mvp[14], d->mvp[15]);
    u4(loc, ML_CLIP, cx, clip, 0.0f, 0.0f);
    u4(loc, ML_CLIPX, d->clipx ? 1.0f : 0.0f, 0.0f, 0.0f, 0.0f);
}

/* um desenho da cena com o estado de blend do GS */
static void draw_mesh(const GlrDraw *d, int tm, GLuint tex, float clip) {
    int tcc = tm ? (int)(d->tex0 >> 34) & 1 : 0, ka = tm ? (d->prim & GLR_PRIM_KEEPA) != 0 : 0;
    /* (Vita) mistura comum (alfa/1-alfa) em que todo pixel sai com alfa >= 1.0 (textura e vertices >= 0x80):
     * o resultado e a propria cor, exatamente como opaco; sem a mistura a GPU do Vita esconde o que fica
     * atras sem pintar (o cenario do PS2 vem quase todo marcado como mistura) */
    int solid = (d->prim & 0x40) && !(d->prim & (GLR_PRIM_ADD | GLR_PRIM_SUB | GLR_PRIM_FIXB)) && !glr_fx_off[23] &&
                (tm && tcc ? tex < sizeof(sTexAMin) && sTexAMin[tex] >= 0x80 && (tm == 2 || d->vamin >= 0x80)
                           : d->vamin >= 0x80);
    /* (Vita) opaco e sem buracos na textura: variante sem discard (o recorte do PS2 precisa do discard) */
    int nd = tm && (!(d->prim & 0x40) || solid) && (!tcc || solid || (tex < sizeof(sTexOpq) && sTexOpq[tex])) &&
             !d->clipx ? 2 : 0;
    GLuint prog = mesh_prog(tm, tcc, ka, nd);
    const GLint *loc;
    float fixMul = 1.0f, aset = -1.0f;

    if (prog == 0) {
        prog = mesh_prog(0, 0, 0, 0);
        tm = tcc = ka = nd = 0;
        if (prog == 0) {
            return;
        }
    }
    loc = sMeshLoc[tm][tcc][ka][nd];
    if (d->layer == 0x19 && tm && (d->prim & GLR_PRIM_FIXB)) {
        sCausticTex = tex;
    }
    use(prog);
    if (tm) {
        bind_tex(0, tex);
    }
    if ((d->prim & 0x40) && !solid) {   /* ABE */
        set_blend(1);
        blend_eq(d->prim & GLR_PRIM_SUB ? GL_FUNC_REVERSE_SUBTRACT : GL_FUNC_ADD);
        if (d->prim & GLR_PRIM_FIXB) {
            float fix = (float)(d->prim >> 24) / 128.0f;

            if (d->prim & GLR_PRIM_LERP) {   /* (Cs - Cd) * FIX + Cd: alfa do shader = FIX */
                aset = fix > 1.0f ? 1.0f : fix;
                blend_sep(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ZERO);
            } else {                         /* Cs * FIX + Cd: cor pre-multiplicada, exato */
                fixMul = fix;
                blend_sep(GL_ONE, GL_ONE, GL_ONE, GL_ZERO);
            }
        } else {
            blend_sep(GL_SRC_ALPHA, d->prim & GLR_PRIM_ADD ? GL_ONE : GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ZERO);
        }
    } else {
        set_blend(0);
    }
    mesh_uniforms(prog, loc, d, clip);
    u4(loc, ML_FBA, (float)sFba, 0.0f, 0.0f, 0.0f);
    u4(loc, ML_FIX, fixMul, fixMul, fixMul, 0.0f);
    u4(loc, ML_ASET, aset, 0.0f, 0.0f, 0.0f);
    if (loc[ML_FOGP] >= 0) {
        float mode = 0.0f;

        if (sFogOn) {
            if (!(d->prim & 0x40)) {
                mode = 1.0f;   /* opaco: a cor vai para a neblina e o alfa do quadro vira o dela (como no PC) */
            } else if ((d->prim & (GLR_PRIM_ADD | GLR_PRIM_SUB)) || ((d->prim & GLR_PRIM_FIXB) && !(d->prim & GLR_PRIM_LERP))) {
                mode = 3.0f;   /* soma/subtracao: so some com a distancia */
            } else {
                mode = 2.0f;   /* mistura */
            }
        }
        u4(loc, ML_FOG0, sFogC0[0], sFogC0[1], sFogC0[2], sFogC0[3]);
        u4(loc, ML_FOG1, sFogC1[0], sFogC1[1], sFogC1[2], sFogC1[3]);
        u4(loc, ML_FOGP, sFogNear, sFogFar, mode, sFogScale);
    }
    apply_state();
    draw_tris(d);
    glr_vita_draws++;
}

int glr_present(int outW, int outH) {
    const GlrFrame *f;
    int i, fogIdx = -1, bloomMask = 0, maskCleared = 0, reflStarted = 0, inShadow = 0, tintLayer = -1, inSoft = 0, inShine = 0;

    if (!sOk) {
        return 0;
    }
    glr_lock();
    if (sReady < 0) {
        glr_unlock();
        return 0;   /* nenhum quadro novo do jogo: a tela fica como esta (economiza a GPU) */
    }
    sRendering = sReady;
    sReady = -1;
    glr_unlock();
    f = &sFrames[sRendering];
    sShownSerial = sFrameSerial;
    if (sProfReq || (sDiag && (glr_vita_drawn % 90) == 45)) {   /* quadro de medicao da GPU (FOTO ou diagnostico) */
        sProfReq = 0;
        glFinish();
        memset(sProfAcc, 0, sizeof(sProfAcc));
        sProfLast = glr_now_us();
        sProfOn = 1;
    }
#ifdef GLR_HOSTCHECK
    {   /* (teste no PC) todo indice dentro dos vertices certos */
        int k, q, bad = 0;

        for (k = 0; k < f->nd; k++) {
            const GlrDraw *d = &f->d[k];

            if (d->post) continue;
            for (q = d->ifirst; q < d->ifirst + d->n; q++) {
                uint32_t v = d->stat ? sArenaI[q] : f->ix[q];

                if (d->stat ? (q >= sArenaNI || (int)v >= sArenaNV) : (q >= f->nix || (int)v >= f->nv)) bad++;
            }
            if (d->n % 3) bad++;
        }
        printf("HOSTCHECK: %d desenhos, indices ruins %d\n", f->nd, bad);
    }
#endif
    /* a arena do cenario: enviada para a GPU quando mudou (ao entrar numa sala) */
    glr_lock();
    if (sTexUs + sArenaUs > 8000) {   /* (Vita) o quadro anterior pesou com coisa nova da sala */
        hg_vita_log("[sala] quadro pesado: %d texturas novas em %.1f ms, arena %.1f ms (%u KB enviados ate agora)\n",
                    sTexNew, sTexUs / 1000.0, sArenaUs / 1000.0, glr_vita_chunk_kb);
    }
    sTexUs = sArenaUs = 0;
    sTexNew = 0;
    if (sArenaVersion != sArenaUploaded) {
        unsigned long long ta = glr_now_us();

        arena_sync();
        sArenaUs = glr_now_us() - ta;
        glr_vita_static_builds++;
    }
    sArenaUploaded = sArenaVersion;
    sStaticOk = f->serial > sStaticDeadSerial + 1 || sStaticDeadSerial == 0;
    glr_unlock();    if (glr_vita_drawn < 3) hg_vita_log("[render] desenhando o quadro %u (%d desenhos, %d vertices)\n", glr_vita_drawn, f->nd, f->nv);
    sF = f;
    sTvCopied = 0;
    sVdValid = 0;
    sVdDraws = 0;
    sVdDrawsAtBuild = -1;
    sDoneUpTo = 0;
    sLastDS = 0x7FFFFFFF;
    sGlowN = 0;
    glr_vita_drawn++;

    if (sGlowClear) {
        clear_full(&tGlowB, 1, 0, 0, 0);
        sGlowClear = 0;
    }
    clear_full(&tColor, 1, 1, 1, 0);
    mesh_state();
    sFogDraw = NULL;
    sFogOn = 0;

    if (f->nd > 0) {
        static int cap;

        if (f->nd > cap) {
            cap = f->nd * 2;
            sOrder = realloc(sOrder, cap * sizeof(*sOrder));
        }
        for (i = 0; i < f->nd; i++) {
            sOrder[i] = (long long)(f->d[i].layer < 0 ? 1 : f->d[i].layer) << 32 | i;
        }
        qsort(sOrder, f->nd, sizeof(*sOrder), cmp_order);
        for (i = 0; i < f->nd; i++) {
            bloomMask |= f->d[i].layer == 0x26 && !f->d[i].post;
        }
        sLastDS = -1;
        for (i = f->nd - 1; i >= 0; i--) {
            const GlrDraw *d = &f->d[sOrder[i] & 0xFFFFFFFF];

            if (d->post == POST_FOG ||
                (!d->post && !(d->layer == 6 || d->layer == 0x0D) && !(d->prim & (GLR_PRIM_STENCIL | GLR_PRIM_MASK)) &&
                 (d->prim & (GLR_PRIM_NOZT | GLR_PRIM_NOZW)) != (GLR_PRIM_NOZT | GLR_PRIM_NOZW))) {
                sLastDS = i;
                break;
            }
        }
        fogIdx = -1;
        for (i = 0; i < f->nd && !sNoFx && !glr_fx_off[POST_FOG]; i++) {   /* a neblina do quadro: feita no shader de quem vem antes */
            const GlrDraw *d = &f->d[sOrder[i] & 0xFFFFFFFF];

            if (d->post == POST_FOG) {
                uint32_t c0 = (uint32_t)d->tex0, c1 = (uint32_t)(d->tex0 >> 32);

                if (d->mvp[1] > d->mvp[0]) {
                    float fa1;

                    sFogDraw = d;
                    fogIdx = i;
                    sFogC0[0] = (float)(c0 & 0xFF); sFogC0[1] = (float)((c0 >> 8) & 0xFF);
                    sFogC0[2] = (float)((c0 >> 16) & 0xFF); sFogC0[3] = (float)(c0 >> 24);
                    sFogC1[0] = (float)(c1 & 0xFF); sFogC1[1] = (float)((c1 >> 8) & 0xFF);
                    sFogC1[2] = (float)((c1 >> 16) & 0xFF); sFogC1[3] = (float)(c1 >> 24);
                    sFogNear = d->mvp[0];
                    sFogFar = d->mvp[1];
                    /* o fundo (onde nada e desenhado) fica com a cor de longe, como no PC */
                    fa1 = sFogC1[3] / 128.0f;
                    fa1 = (fa1 > 1.0f ? 1.0f : fa1) * sFogScale;
                    {   /* (Vita) os valores da neblina da sala, quando mudam (diagnostico) */
                        static uint32_t lc0, lc1; static float ln, lf;
                        if (c0 != lc0 || c1 != lc1 || d->mvp[0] != ln || d->mvp[1] != lf) {
                            lc0 = c0; lc1 = c1; ln = d->mvp[0]; lf = d->mvp[1];
                            hg_vita_log("[neblina] perto %08x longe %08x, de %.0f a %.0f (forca %.0f%%)\n", c0, c1, ln, lf, sFogScale * 100.0f);
                        }
                    }
                    bind_tgt(&tColor);
                    set_cm(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
                    glClearColor(sFogC1[0] / 255.0f * fa1, sFogC1[1] / 255.0f * fa1, sFogC1[2] / 255.0f * fa1, fa1);
                    glClear(GL_COLOR_BUFFER_BIT);
                    glClearColor(0, 0, 0, 0);
                }
                break;
            }
        }
        if (f->nv > 0) {
            glBindBuffer(GL_ARRAY_BUFFER, sVbo);
            glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)f->nv * sizeof(GlrVertex), f->v, GL_STREAM_DRAW);
            glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, sIbo);
            glBufferData(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)f->nix * sizeof(uint32_t), f->ix, GL_STREAM_DRAW);
            sAttr = -1;
            sPtrSrc = -1;
        }
        mesh_state();
        for (i = 0; i < f->nd; i++) {
            const GlrDraw *d = &f->d[sOrder[i] & 0xFFFFFFFF];
            GLuint tex = 0;
            int tm;

            sDoneUpTo = i;
            if (d->post == POST_NOP) {
                continue;
            }
            if (!d->post && !d->flat && d->layer < 0x30 &&   /* (Vita) testes do painel: esconder camadas */
                ((glr_fx_off[29] && d->layer == 0x01) || (glr_fx_off[30] && (d->layer == 0x0A || d->layer == 0x0B)) ||
                 (glr_fx_off[31] && d->layer != 0x01 && d->layer != 0x0A && d->layer != 0x0B && d->layer != 6))) {
                continue;
            }
            if (sBloomPend && !d->post) {
                bloom_flush();
                mesh_state();
            }
            prof_layer(d->layer & 255);
            if (inShine && d->layer != 0x14) {
                prof_mark(0); shine_end(f->shineColor); prof_mark(20);
                mesh_state();
                inShine = 0;
            }
            if (!inShine && d->layer == 0x14 && f->shine && !glr_fx_off[26]) {
                soft_begin();
                inShine = 1;
            }
            if (inSoft && d->layer != 0x1C) {
                prof_mark(0); soft_end(); prof_mark(20);
                mesh_state();
                inSoft = 0;
            }
            if (!inSoft && d->layer == 0x1C && f->soft && !glr_fx_off[24]) {
                soft_begin();
                inSoft = 1;
            }
            if (tintLayer >= 0 && d->layer != tintLayer) {
                prof_mark(0); tint_end(f->tint[tint_index(tintLayer)]); prof_mark(20);
                if (tintLayer == 0x23) {
                    prof_mark(0); late_end(f); prof_mark(20);
                }
                mesh_state();
                tintLayer = -1;
            }
            if (tintLayer < 0 && tint_index(d->layer) >= 0 && f->tinted[tint_index(d->layer)] && !glr_fx_off[25]) {
                tint_begin();
                mesh_state();
                tintLayer = d->layer;
            }
            if (inShadow && d->layer != inShadow) {
                prof_mark(0); shadow_end(); prof_mark(20);
                mesh_state();
                inShadow = 0;
            }
            if ((d->layer == 6 || d->layer == 0x0D) && !inShadow) {
                /* o buffer da sombra limpo; o Z e o da cena (compartilhado), sem copia */
                clear_full(&tShadow, 1, 0, 0, 0);
                mesh_state();
                inShadow = d->layer;
            }
            if (d->post) {
                run_post(d);
                mesh_state();
                continue;
            }
            if (d->prim & GLR_PRIM_STENCIL) {   /* volume de sombra: conta onde esta na frente */
                GLuint prog = mesh_prog(0, 0, 0, 0);

                bind_tgt(&tShadow);
                set_cm(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
                depth_mask(GL_FALSE);
                depth_func(GL_LEQUAL);
                set_depth(1);
                set_blend(0);
                set_stencil(1);
                glStencilMask(0xFF);
                glStencilFunc(GL_ALWAYS, 0, 0xFF);
                glStencilOp(GL_KEEP, GL_KEEP, d->prim & GLR_PRIM_STENCIL_INC ? GL_INCR : GL_DECR);
                if (prog) {
                    use(prog);
                    mesh_uniforms(prog, sMeshLoc[0][0][0][0], d, 2.0f);
                    u4(sMeshLoc[0][0][0][0], ML_FBA, 0.0f, 0.0f, 0.0f, 0.0f);
                    u4(sMeshLoc[0][0][0][0], ML_FIX, 1.0f, 1.0f, 1.0f, 0.0f);
                    u4(sMeshLoc[0][0][0][0], ML_ASET, -1.0f, 0.0f, 0.0f, 0.0f);
                    apply_state();
                    /* (Vita) o volume empurrado um pouco para tras: sem os pontilhados onde ele coincide com a
                     * propria superficie que faz a sombra (cabelo sobre o rosto) */
                    glEnable(GL_POLYGON_OFFSET_FILL);
                    glPolygonOffset(1.0f, 2.0f);
                    draw_tris(d);
                    glDisable(GL_POLYGON_OFFSET_FILL);
                }
                set_stencil(0);
                set_cm(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
                depth_func(GL_LESS);
                mesh_state();
                continue;
            }
            tm = tex_mode_of(d, &tex);
            sFogOn = sFogDraw != NULL && i < fogIdx && !(d->layer == 6 || d->layer == 0x0D || d->layer == 0x17 ||
                                                       (d->prim & GLR_PRIM_MASK));
            if (sTvCopied == 1) {   /* (a copia da TV trocou o alvo) */
                sTvCopied = 2;
                mesh_state();
            }
            {
                int mask = bloomMask && (d->layer == 0x25 || d->layer == 0x26);

                if (mask && !maskCleared) {
                    alpha_clear(&tColor);
                    maskCleared = 1;
                }
                set_cm(!mask, !mask, !mask, GL_TRUE);
                sFba = mask || d->layer == tintLayer;
            }
            set_depth(!(d->prim & GLR_PRIM_NOZT));
            depth_mask(d->prim & GLR_PRIM_NOZW ? GL_FALSE : GL_TRUE);
            if (d->layer == 6 || d->layer == 0x0D) {   /* os outros desenhos delas: no buffer, testados, sem Z */
                bind_tgt(&tShadow);
                depth_mask(GL_FALSE);
                draw_mesh(d, tm, tex, 2.0f);
                continue;
            }
            if (d->layer == 0x17 || (d->prim & GLR_PRIM_MASK)) {
                if (d->layer == 0x17 && !reflStarted) {
                    GLboolean cm[4] = {sCm[0], sCm[1], sCm[2], sCm[3]};

                    clear_full(&tRefl, 1, 1, 0, 0);
                    copy_tgt(&tColor, &tCopy);
                    set_depth(0);
                    set_blend(0);
                    set_cm(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
                    pu_off(sReflFlip, 0);
                    post_vp(22, &tRefl, 160, 112, 320, 224, &tCopy, NULL, NULL);
                    attr_mesh();
                    set_cm(cm[0], cm[1], cm[2], cm[3]);
                    set_depth(!(d->prim & GLR_PRIM_NOZT));
                    depth_mask(d->prim & GLR_PRIM_NOZW ? GL_FALSE : GL_TRUE);
                    reflStarted = 1;
                }
                if (d->prim & GLR_PRIM_MASK) {   /* quad que marca a mascara onde esta na frente */
                    bind_tgt(&tMask);
                    depth_func(GL_LEQUAL);
                    depth_mask(GL_FALSE);
                    glEnable(GL_POLYGON_OFFSET_FILL);
                    glPolygonOffset(-1.0f, -4.0f);
                    draw_mesh(d, 0, 0, 1.0f);
                    glDisable(GL_POLYGON_OFFSET_FILL);
                    depth_func(GL_LESS);
                } else {
                    bind_tgt(&tRefl);
                    draw_mesh(d, tm, tex, 1.0f);
                }
                continue;
            }
            bind_tgt(&tColor);
            {   /* desenhos seguidos com o mesmo estado e indices vizinhos viram um so */
                GlrDraw md;
                const GlrDraw *dd = d;
                int j = i;

                if (!(d->prim & GLR_PRIM_GLOW) && d->tex != &sScreenEntry) {
                    while (j + 1 < f->nd) {
                        const GlrDraw *e = &f->d[sOrder[j + 1] & 0xFFFFFFFF];
                        int endIdx = (dd == d ? d->ifirst + d->n : md.ifirst + md.n);

                        if (e->post || e->stat != d->stat || e->layer != d->layer || e->tex != d->tex || e->tex0 != d->tex0 ||
                            e->prim != d->prim || e->flat != d->flat || e->ifirst != endIdx || ((j + 1 < fogIdx) != (i < fogIdx)) ||
                            memcmp(e->mvp, d->mvp, sizeof(d->mvp)) != 0) {
                            break;
                        }
                        if (dd == d) {
                            md = *d;
                            dd = &md;
                        }
                        md.n += e->n;
                        md.clipx |= e->clipx;   /* (o recorte e exato para quem esta todo dentro) */
                        md.vamin = e->vamin < md.vamin ? e->vamin : md.vamin;
                        j++;
                        if (writes_view_depth(e)) {
                            sVdDraws++;
                        }
                        glr_vita_merged++;
                    }
                }
                draw_mesh(dd, tm, tex, 1.0f);
                i = j;
            }
            if (d->prim & GLR_PRIM_SUB) {
                blend_eq(GL_FUNC_ADD);
            }
            if (writes_view_depth(d)) {
                sVdDraws++;
            }
            if (d->prim & GLR_PRIM_GLOW) {   /* de novo no buffer de brilho: juntado e desenhado de uma vez */
                if (sGlowN < (int)(sizeof(sGlowList) / sizeof(sGlowList[0]))) {
                    sGlowList[sGlowN++] = (int)(sOrder[i] & 0xFFFFFFFF);
                }
            }
        }
        sDoneUpTo = f->nd;
        if (inShadow) {
            prof_mark(0); shadow_end(); prof_mark(20);
        }
        if (tintLayer >= 0) {
            prof_mark(0); tint_end(f->tint[tint_index(tintLayer)]); prof_mark(20);
            if (tintLayer == 0x23) {
                prof_mark(0); late_end(f); prof_mark(20);
            }
        }
        if (inSoft) {
            prof_mark(0); soft_end(); prof_mark(20);
        }
        if (inShine) {
            prof_mark(0); shine_end(f->shineColor); prof_mark(20);
        }
        prof_mark(0); glow_flush(); prof_mark(21);   /* o brilho deste quadro entra no B (que passa para o proximo) */
        set_blend(0);
        depth_mask(GL_TRUE);
        set_depth(0);
        set_cm(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    }

    bloom_flush();
    /* o overlay (fades da tela) */
    if (f->overlay >> 24) {
        float a = (float)(f->overlay >> 24) / 128.0f;

        bind_tgt(&tColor);
        set_depth(0);
        set_stencil(0);
        set_blend(1);
        blend_func(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        set_cm(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        pu_color((float)(f->overlay & 0xFF) / 255.0f, (float)((f->overlay >> 8) & 0xFF) / 255.0f,
                 (float)((f->overlay >> 16) & 0xFF) / 255.0f, a > 1.0f ? 1.0f : a);
        post(41, &tColor, NULL, NULL);
        set_blend(0);
    }

    prof_mark(0);
    if (sShotPending) {
        shot(tColor.fbo, GLR_WIDTH, GLR_HEIGHT, "cena_final");
        if (sShotPending == 1) {   /* (pedida no painel) o resumo do quadro */
            int cnt[64] = {0}, k2, n = 0;
            char line[700];

            for (k2 = 0; k2 < f->nd; k2++) {
                if (!f->d[k2].post) cnt[f->d[k2].layer & 63]++;
            }
            n += snprintf(line + n, sizeof(line) - n, "[foto] desenhos por camada:");
            for (k2 = 0; k2 < 64; k2++) if (cnt[k2]) n += snprintf(line + n, sizeof(line) - n, " %02X=%d", k2, cnt[k2]);
            hg_vita_log("%s\n", line);
            n = 0;
            n += snprintf(line + n, sizeof(line) - n, "[foto] passos:");
            for (k2 = 0; k2 < f->nd && n < 600; k2++) {
                if (f->d[k2].post) n += snprintf(line + n, sizeof(line) - n, " %d@%02X", f->d[k2].post, f->d[k2].layer & 255);
            }
            hg_vita_log("%s\n", line);
            hg_vita_log("[foto] overlay %08x, late %d, neblina %s\n", f->overlay, f->late, sFogDraw ? "sim" : "nao");
            for (k2 = 0; k2 < f->nd; k2++) {   /* a matriz do 1o desenho de cada camada 3D */
                const GlrDraw *g = &f->d[k2];
                static int seen[64];

                if (k2 == 0) memset(seen, 0, sizeof(seen));
                if (g->post || g->flat || seen[g->layer & 63]) continue;
                seen[g->layer & 63] = 1;
                hg_vita_log("[foto] camada %02X mvp %.3f %.3f %.3f %.3f | %.3f %.3f %.3f %.3f | %.3f %.3f %.3f %.3f | %.3f %.3f %.3f %.3f\n",
                            g->layer & 255, g->mvp[0], g->mvp[1], g->mvp[2], g->mvp[3], g->mvp[4], g->mvp[5], g->mvp[6],
                            g->mvp[7], g->mvp[8], g->mvp[9], g->mvp[10], g->mvp[11], g->mvp[12], g->mvp[13], g->mvp[14], g->mvp[15]);
            }
        }
    }
    /* para a tela do Vita: 4:3 centralizado (ou esticado) */
    {
        Tgt screen = {0, 0, outW, outH, 0};
        int vw = (sStretch || sWide) ? outW : outH * 4 / 3, vh = outH, x = (outW - vw) / 2, y = 0;

        bind_fbo(0, 0);
        glViewport(0, 0, outW, outH);
        set_cm(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        glClearColor(0, 0, 0, 1);
        glClear(GL_COLOR_BUFFER_BIT);
        glClearColor(0, 0, 0, 0);
        set_depth(0);
        set_stencil(0);
        set_blend(0);
        pu_range((float)x, (float)y);
        pu_color2((float)vw, (float)vh, 0.0f, 0.0f);
        post_vp(40, &screen, x, y, vw, vh, &tColor, NULL, NULL);
        fx_panel_draw();
    }
    prof_mark(22);
    if (sProfOn) {
        static const char *const kName[23] = {"geometria", "bloom", "brilho", "tela2", "neblina", "vinheta", "alfa0",
                                              "caustica", "foco", "mascara0", "reflexo", "sombra0", "sombra", "imagem",
                                              "calor", "negativo", "zoom", "panico", "marcador", "", "camadas", "brilho+", "tela"};
        char line[600];
        int k, n = 0;
        double tot = 0;

        for (k = 0; k < 23; k++) tot += sProfAcc[k];
        n += snprintf(line + n, sizeof(line) - n, "[GPU perfil] total %.1f ms:", tot / 1000.0);
        for (k = 0; k < 23; k++) {
            if (sProfAcc[k] >= 300.0) n += snprintf(line + n, sizeof(line) - n, " %s %.1f", kName[k], sProfAcc[k] / 1000.0);
        }
        hg_vita_log("%s | desenhos %d, vertices do quadro %d, indices %d, arena %d vertices\n", line, f->nd, f->nv, f->nix, sArenaNV);
        n = 0;
        n += snprintf(line + n, sizeof(line) - n, "[GPU passos] modo=ms(vezes):");
        for (k = 0; k < 64; k++) {
            if (sModeN[k]) n += snprintf(line + n, sizeof(line) - n, " %d=%.1f(%d)", k, sModeUs[k] / 1000.0, sModeN[k]);
        }
        hg_vita_log("%s\n", line);
        prof_layer(-2);
        n = 0;
        n += snprintf(line + n, sizeof(line) - n, "[GPU camadas] camada=ms:");
        for (k = 0; k < 256; k++) {
            if (sLayerUs[k] >= 300.0) n += snprintf(line + n, sizeof(line) - n, " %02X=%.1f", k, sLayerUs[k] / 1000.0);
        }
        hg_vita_log("%s\n", line);
        memset(sLayerUs, 0, sizeof(sLayerUs));
        memset(sLayerN, 0, sizeof(sLayerN));
        sProfLayer = -1;
        memset(sModeUs, 0, sizeof(sModeUs));
        memset(sModeN, 0, sizeof(sModeN));
        sProfOn = 0;
    }
    if (sShotPending) {
        shot(0, outW, outH, "tela");
        sShotPending = 0;
        sShotN++;
    }
    if (glr_vita_drawn <= 3) hg_vita_log("[render] quadro %u enviado\n", glr_vita_drawn);
    glr_lock();
    sRendering = -1;
    glr_unlock();
    sCurFbo = 0xFFFFFFFFu;   /* o vitaGL troca o framebuffer da tela a cada quadro */
    return 1;
}

void glr_read_pixels(uint32_t *out, int w, int h) {
    memset(out, 0, (size_t)w * h * 4);
}

unsigned glr_vita_merged;

unsigned glr_vita_frames_built(void) {
    return sFrameSerial;
}

static int glr_wide_now(void) { return sWide; }
