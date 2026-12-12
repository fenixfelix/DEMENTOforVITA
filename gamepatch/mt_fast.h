/* (Vita) os vertices das personagens com NEON, sem idas e voltas entre os registradores de ponto flutuante e
 * os do processador. No Cortex-A9 do Vita cada comparacao de float que vira desvio (vcmp + vmrs) e cada
 * float que vira inteiro num registrador comum custa dezenas de ciclos; o codigo antigo fazia ~15 disso por
 * vertice (os pesos, a normal empacotada, o teste de recorte). Aqui: pesos testados como inteiros, a normal
 * empacotada e gravada direto do NEON, o teste de recorte acumulado em mascara e lido uma vez por parte.
 * Usado so com a luz na GPU (o padrao); a luz na CPU continua no caminho antigo. */
#ifndef MT_FAST_H
#define MT_FAST_H

typedef struct {
    float32x4_t c0, c1, c2, c3;   /* a matriz de recorte, por colunas (como o teste antigo: cx = mv[0]x + mv[4]y ...) */
    int32x4_t out;                /* algum lane negativo: algum vertice fora de |x|,|y|,|z| <= w */
} MtfClip;

/* (s16 x, y, z) -> float (x, y, z, 0) * k, so no NEON (sem passar pelos registradores comuns) */
static inline float32x4_t mtf_s16x3(const s16 *p, f32 k) {
    int16x4_t t = vdup_n_s16(0);

    t = vld1_lane_s16(p, t, 0);
    t = vld1_lane_s16(p + 1, t, 1);
    t = vld1_lane_s16(p + 2, t, 2);
    return vmulq_n_f32(vcvtq_f32_s32(vmovl_s16(t)), k);
}

static inline void mtf_clip_init(MtfClip *c, const f32 *mv) {
    c->c0 = vld1q_f32(mv);
    c->c1 = vld1q_f32(mv + 4);
    c->c2 = vld1q_f32(mv + 8);
    c->c3 = vld1q_f32(mv + 12);
    c->out = vdupq_n_s32(0);
}

static inline void mtf_clip_add(MtfClip *c, float32x4_t p) {
    float32x2_t lo = vget_low_f32(p), hi = vget_high_f32(p);
    float32x4_t q = vmlaq_lane_f32(vmlaq_lane_f32(vmlaq_lane_f32(c->c3, c->c0, lo, 0), c->c1, lo, 1), c->c2, hi, 0);
    float32x4_t w = vdupq_lane_f32(vget_high_f32(q), 1);

    /* w - |q| < 0 (bit de sinal) = fora; sem comparacao de float (o GCC as faz uma a uma, pela CPU) */
    c->out = vorrq_s32(c->out, vreinterpretq_s32_f32(vsubq_f32(w, vabsq_f32(q))));
}

/* 1: a parte toda dentro (sem o recorte por pixel) */
static inline int mtf_clip_inside(const MtfClip *c) {
    int32x2_t m = vorr_s32(vget_low_s32(c->out), vget_high_s32(c->out));

    m = vpmin_s32(m, m);
    return vget_lane_s32(m, 0) >= 0;
}

/* a normal (x, y, z em N) normalizada, 128 = 0, alfa 0x7F, gravada direto em dst (4 bytes) */
static inline void mtf_nrm_store(u8 *dst, float32x4_t N) {
    float32x4_t sq = vmulq_f32(N, N);
    float32x2_t s = vpadd_f32(vget_low_f32(sq), vget_low_f32(sq));
    float32x2_t r;
    uint32x4_t v;
    uint16x4_t h;
    uint8x8_t b;
    static const uint32_t kA[4] = {0, 0, 0, 0xFFFFFFFFu};

    s = vadd_f32(s, vdup_lane_f32(vget_high_f32(sq), 0));
    r = vrsqrte_f32(s);
    r = vmul_f32(r, vrsqrts_f32(vmul_f32(s, r), r));
    r = vmul_f32(r, vrsqrts_f32(vmul_f32(s, r), r));
    r = vreinterpret_f32_u32(vand_u32(vreinterpret_u32_f32(vmul_f32(r, vdup_n_f32(127.0f))),
                                      vcgt_s32(vreinterpret_s32_f32(s), vdup_n_s32(0))));   /* (comprimento 0: normal 0) */
    v = vcvtq_u32_f32(vmaxq_f32(vmlaq_lane_f32(vdupq_n_f32(128.5f), N, r, 0), vdupq_n_f32(0.0f)));
    v = vmaxq_u32(vminq_u32(v, vdupq_n_u32(255)), vdupq_n_u32(1));
    v = vbslq_u32(vld1q_u32(kA), vdupq_n_u32(0x7F), v);
    h = vmovn_u32(v);
    b = vmovn_u16(vcombine_u16(h, h));
    vst1_lane_u32((uint32_t *)(void *)dst, vreinterpret_u32_u8(b), 0);
}

/* M (4 linhas) x (x, y, z, w) como sceVu0ApplyMatrix */
static inline float32x4_t mtf_apply(const float32x4_t *M, float32x4_t v) {
    float32x2_t lo = vget_low_f32(v), hi = vget_high_f32(v);

    return vmlaq_lane_f32(vmlaq_lane_f32(vmlaq_lane_f32(vmulq_lane_f32(M[0], lo, 0), M[1], lo, 1), M[2], hi, 0), M[3], hi, 1);
}

static inline float32x4_t mtf_apply3(const float32x4_t *M, float32x4_t v) {
    float32x2_t lo = vget_low_f32(v), hi = vget_high_f32(v);

    return vmlaq_lane_f32(vmlaq_lane_f32(vmulq_lane_f32(M[0], lo, 0), M[1], lo, 1), M[2], hi, 0);
}

static inline void mtf_vtx(f32 *vx, f32 *st, s32 i, float32x4_t p, u16 u, u16 v, u32 noTri) {
    vst1q_f32(&vx[i * 4], p);
    *(u32 *)(void *)&vx[i * 4 + 3] = noTri ? 0x8000 : 0;
    st[i * 2] = (f32)u * (1.0f / 32768.0f);
    st[i * 2 + 1] = (f32)v * (1.0f / 32768.0f);
}

/* pele: n vertices a partir de o; devolve 1 se todos dentro do recorte */
static int mtf_skin(f32 *vx, f32 *st, u8 *rgba, s32 o, s32 n, s32 infl, s32 npal, f32 (*pal)[4][4], const f32 *clip,
                    const s32 *start, const s16 *d, const u16 *uv, const s16 *nrm, const u16 *w, const u8 *bi, const u8 *fl) {
    s32 k, i;
    int32x4_t X = vsetq_lane_s32(start[2], vsetq_lane_s32(start[1], vsetq_lane_s32(start[0], vdupq_n_s32(0), 0), 1), 2);
    MtfClip C;

    mtf_clip_init(&C, clip);
    for (k = 0; k < n; k++) {
        float32x4_t B0 = vdupq_n_f32(0.0f), B1 = B0, B2 = B0, B3 = B0, O, N, P;
        const u16 *wk = w + k * infl;
        const u8 *bk = bi + k * infl;
        u32 ws = 0;
        int16x4_t dd = vdup_n_s16(0);

        dd = vld1_lane_s16(d + k * 3, dd, 0);
        dd = vld1_lane_s16(d + k * 3 + 1, dd, 1);
        dd = vld1_lane_s16(d + k * 3 + 2, dd, 2);
        X = vaddq_s32(X, vmovl_s16(dd));
        for (i = 0; i < infl; i++) {
            ws += wk[i];
        }
        for (i = 0; i < infl; i++) {   /* (os mesmos pesos e a mesma ordem do antigo, com testes de inteiro) */
            s32 sb = bk[i] >> 2;
            f32 wt;
            const f32 *Q;

            if (sb >= npal) {
                continue;
            }
            if (ws == 0) {
                if (i != 0) continue;
                wt = 1.0f;
            } else {
                if (wk[i] == 0) continue;
                wt = (f32)wk[i] * (1.0f / 32768.0f);
            }
            Q = &pal[sb][0][0];
            B0 = vmlaq_n_f32(B0, vld1q_f32(Q), wt);
            B1 = vmlaq_n_f32(B1, vld1q_f32(Q + 4), wt);
            B2 = vmlaq_n_f32(B2, vld1q_f32(Q + 8), wt);
            B3 = vmlaq_n_f32(B3, vld1q_f32(Q + 12), wt);
        }
        {
            float32x4_t Ms[4];

            Ms[0] = B0; Ms[1] = B1; Ms[2] = B2; Ms[3] = B3;
            P = vmulq_n_f32(vcvtq_f32_s32(X), 1.0f / 4096.0f);
            O = mtf_apply3(Ms, P);
            O = vaddq_f32(O, B3);   /* (como o antigo: B0 x + B1 y + B2 z, depois + B3) */
            N = mtf_apply3(Ms, mtf_s16x3(nrm + k * 3, 1.0f / 32768.0f));
        }
        mtf_vtx(vx, st, o + k, O, uv[k * 2], uv[k * 2 + 1], fl[k] & 1);
        mtf_nrm_store(rgba + (o + k) * 4, N);
        mtf_clip_add(&C, O);
    }
    return mtf_clip_inside(&C);
}

/* rigida: um osso */
static int mtf_rigid(f32 *vx, f32 *st, u8 *rgba, s32 o, s32 n, f32 (*b)[4], const f32 *clip,
                     const s32 *start, const s16 *d, const u16 *uv, const s16 *nrm, const u8 *fl) {
    s32 k;
    int32x4_t X = vsetq_lane_s32(start[2], vsetq_lane_s32(start[1], vsetq_lane_s32(start[0], vdupq_n_s32(0), 0), 1), 2);
    float32x4_t M[4];
    MtfClip C;

    M[0] = vld1q_f32(b[0]); M[1] = vld1q_f32(b[1]); M[2] = vld1q_f32(b[2]); M[3] = vld1q_f32(b[3]);
    mtf_clip_init(&C, clip);
    for (k = 0; k < n; k++) {
        float32x4_t O, N;
        int16x4_t dd = vdup_n_s16(0);

        dd = vld1_lane_s16(d + k * 3, dd, 0);
        dd = vld1_lane_s16(d + k * 3 + 1, dd, 1);
        dd = vld1_lane_s16(d + k * 3 + 2, dd, 2);
        X = vaddq_s32(X, vmovl_s16(dd));
        O = vaddq_f32(mtf_apply3(M, vmulq_n_f32(vcvtq_f32_s32(X), 1.0f / 4096.0f)), M[3]);   /* (o w = 1: + a linha 4) */
        N = mtf_apply3(M, mtf_s16x3(nrm + k * 3, 1.0f / 32768.0f));
        mtf_vtx(vx, st, o + k, O, uv[k * 2], uv[k * 2 + 1], fl[k] & 1);
        mtf_nrm_store(rgba + (o + k) * 4, N);
        mtf_clip_add(&C, O);
    }
    return mtf_clip_inside(&C);
}

/* rosto / maos: formas misturadas (ate 4), um osso */
static int mtf_morph(f32 *vx, f32 *st, u8 *rgba, s32 o, s32 n, f32 (*b)[4], const f32 *clip, const s32 *base,
                     s32 ns, const s16 *const *sp, const s16 *const *sn, const f32 *sw, const u16 *uv, const u8 *fl, s32 face) {
    s32 k, j;
    float32x4_t M[4], Bv = vdupq_n_f32(0.0f);
    MtfClip C;

    M[0] = vld1q_f32(b[0]); M[1] = vld1q_f32(b[1]); M[2] = vld1q_f32(b[2]); M[3] = vld1q_f32(b[3]);
    Bv = vsetq_lane_f32((f32)base[0], Bv, 0);
    Bv = vsetq_lane_f32((f32)base[1], Bv, 1);
    Bv = vsetq_lane_f32((f32)base[2], Bv, 2);
    mtf_clip_init(&C, clip);
    for (k = 0; k < n; k++) {
        float32x4_t Pp = vdupq_n_f32(0.0f), Pn = Pp, A, O, N;

        for (j = 0; j < ns; j++) {   /* (mesma ordem de soma do antigo: forma a forma) */
            Pp = vmlaq_n_f32(Pp, mtf_s16x3(sp[j] + k * 3, 1.0f), sw[j]);
            Pn = vmlaq_n_f32(Pn, mtf_s16x3(sn[j] + k * 3, 1.0f), sw[j]);
        }
        A = vmulq_n_f32(vaddq_f32(Bv, Pp), 1.0f / 4096.0f);
        O = vaddq_f32(mtf_apply3(M, A), M[3]);
        N = mtf_apply3(M, Pn);
        mtf_vtx(vx, st, o + k, O, uv[k * 2], uv[k * 2 + 1], face ? (*(const u32 *)(const void *)(fl + k * 4) & 0x8000) : (fl[k] & 1));
        mtf_nrm_store(rgba + (o + k) * 4, N);
        mtf_clip_add(&C, O);
    }
    return mtf_clip_inside(&C);
}

#endif
