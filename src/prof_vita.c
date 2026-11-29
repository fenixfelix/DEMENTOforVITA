/* Medidor simples do tempo de CPU do jogo por parte (log de desempenho). */
#include <stdint.h>
#include <psp2/kernel/processmgr.h>
#include "glr.h"

volatile unsigned long long hg_prof_model_us, hg_prof_room_us, hg_prof_placed_us, hg_prof_strip_us, hg_prof_gfm_us;
unsigned long long hg_prof_now(void) { return sceKernelGetProcessTimeWide(); }

typedef unsigned char u8;
typedef int s32;
typedef float f32;

s32 __real_RoomMesh_Draw(u8 *o);
s32 __wrap_RoomMesh_Draw(u8 *o) {
    unsigned long long t = hg_prof_now();
    s32 r = __real_RoomMesh_Draw(o);
    hg_prof_room_us += hg_prof_now() - t;
    return r;
}

s32 __real_PlacedMesh_Draw(u8 *o);
s32 __wrap_PlacedMesh_Draw(u8 *o) {
    unsigned long long t = hg_prof_now();
    s32 r = __real_PlacedMesh_Draw(o);
    hg_prof_placed_us += hg_prof_now() - t;
    return r;
}

u8 *__real_gl_gfm_part(u8 *part, f32 (*mvp)[4], const u8 *tex, s32 csa);
u8 *__wrap_gl_gfm_part(u8 *part, f32 (*mvp)[4], const u8 *tex, s32 csa) {
    unsigned long long t = hg_prof_now();
    u8 *r = __real_gl_gfm_part(part, mvp, tex, csa);
    hg_prof_gfm_us += hg_prof_now() - t;
    return r;
}

void __real_glr_strip(const float mvp[16], int n, const float *xyzw, const float *st, const uint8_t *rgba,
                      const void *tex, uint64_t tex0, uint32_t prim);
void __wrap_glr_strip(const float mvp[16], int n, const float *xyzw, const float *st, const uint8_t *rgba,
                      const void *tex, uint64_t tex0, uint32_t prim) {
    unsigned long long t = hg_prof_now();
    __real_glr_strip(mvp, n, xyzw, st, rgba, tex, tex0, prim);
    hg_prof_strip_us += hg_prof_now() - t;
}
