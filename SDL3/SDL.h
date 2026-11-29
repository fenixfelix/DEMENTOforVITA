/* SDL3 minimo para o PS Vita: so o que os arquivos do OpenHuey mantidos sem
 * alteracao usam (disc.c, slus.c, sofdec.c, intc.c, options.c, quicksave.c).
 * Janela, controle e som tem versoes proprias do Vita (video_vita.c,
 * input_vita.c, snd_mix_vita.c). */
#ifndef HG_VITA_SDL_H
#define HG_VITA_SDL_H
#include <stdint.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <math.h>
#include <sys/stat.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/io/stat.h>

typedef uint64_t Uint64;
typedef uint32_t Uint32;
typedef uint8_t Uint8;
#define SDLCALL

typedef struct SDL_Window SDL_Window;
typedef int SDL_Scancode;
enum { SDL_SCANCODE_UNKNOWN = 0, SDL_SCANCODE_RETURN = 40, SDL_SCANCODE_ESCAPE = 41, SDL_SCANCODE_GRAVE = 53,
       SDL_SCANCODE_F5 = 62, SDL_SCANCODE_F9 = 66, SDL_SCANCODE_RIGHT = 79, SDL_SCANCODE_LEFT = 80,
       SDL_SCANCODE_DOWN = 81, SDL_SCANCODE_UP = 82 };
typedef struct SDL_Event { uint32_t type; } SDL_Event;
#define SDL_INIT_VIDEO 0x20u
#define SDL_MESSAGEBOX_ERROR 0x10u
#define SDL_MESSAGEBOX_INFORMATION 0x40u
#define SDL_arraysize(a) (sizeof(a) / sizeof((a)[0]))

void hg_vita_log(const char* fmt, ...);
static inline const char* SDL_GetError(void) { return "(sem SDL no Vita)"; }
static inline bool SDL_Init(uint32_t f) { (void)f; return false; }   /* sem janela de escolha de arquivo */
static inline void SDL_free(void* p) { free(p); }
static inline bool SDL_ShowSimpleMessageBox(uint32_t f, const char* t, const char* m, SDL_Window* w) {
    (void)f; (void)w; hg_vita_log("[aviso] %s: %s\n", t, m); return true;
}
static inline bool SDL_SetWindowFullscreen(SDL_Window* w, bool on) { (void)w; (void)on; return true; }

/* relogio e espera */
static inline Uint64 SDL_GetTicksNS(void) { return (Uint64)sceKernelGetProcessTimeWide() * 1000ull; }
static inline void SDL_DelayPrecise(Uint64 ns) { if (ns >= 1000) sceKernelDelayThread((SceUInt)(ns / 1000)); }
static inline float SDL_powf(float a, float b) { return powf(a, b); }

/* arquivos */
typedef enum { SDL_PATHTYPE_NONE, SDL_PATHTYPE_FILE, SDL_PATHTYPE_DIRECTORY, SDL_PATHTYPE_OTHER } SDL_PathType;
typedef struct SDL_PathInfo { SDL_PathType type; Uint64 size; } SDL_PathInfo;
static inline bool SDL_GetPathInfo(const char* path, SDL_PathInfo* info) {
    SceIoStat st;
    if (sceIoGetstat(path, &st) < 0) return false;
    info->type = SCE_S_ISDIR(st.st_mode) ? SDL_PATHTYPE_DIRECTORY : SDL_PATHTYPE_FILE;
    info->size = (Uint64)st.st_size;
    return true;
}
static inline char* SDL_GetPrefPath(const char* org, const char* app) { (void)org; (void)app; return strdup("ux0:data/hg/"); }
static inline bool SDL_CreateDirectory(const char* path) { sceIoMkdir(path, 0777); return true; }

/* atomicos e dialogo de arquivo (nao usados no Vita: SDL_Init falha antes) */
typedef struct SDL_AtomicInt { volatile int value; } SDL_AtomicInt;
static inline int SDL_GetAtomicInt(SDL_AtomicInt* a) { return __atomic_load_n(&a->value, __ATOMIC_SEQ_CST); }
static inline int SDL_SetAtomicInt(SDL_AtomicInt* a, int v) { return __atomic_exchange_n(&a->value, v, __ATOMIC_SEQ_CST); }
typedef uint32_t SDL_PropertiesID;
typedef struct SDL_DialogFileFilter { const char* name; const char* pattern; } SDL_DialogFileFilter;
#define SDL_FILEDIALOG_OPENFILE 0
#define SDL_PROP_FILE_DIALOG_FILTERS_POINTER "filters"
#define SDL_PROP_FILE_DIALOG_NFILTERS_NUMBER "nfilters"
#define SDL_PROP_FILE_DIALOG_TITLE_STRING "title"
static inline SDL_PropertiesID SDL_CreateProperties(void) { return 1; }
static inline void SDL_DestroyProperties(SDL_PropertiesID p) { (void)p; }
static inline bool SDL_SetPointerProperty(SDL_PropertiesID p, const char* n, void* v) { (void)p; (void)n; (void)v; return true; }
static inline bool SDL_SetNumberProperty(SDL_PropertiesID p, const char* n, long long v) { (void)p; (void)n; (void)v; return true; }
static inline bool SDL_SetStringProperty(SDL_PropertiesID p, const char* n, const char* v) { (void)p; (void)n; (void)v; return true; }
typedef void (*SDL_DialogFileCallback)(void*, const char* const*, int);
static inline void SDL_ShowFileDialogWithProperties(int t, SDL_DialogFileCallback cb, void* ud, SDL_PropertiesID p) {
    static const char* none[1] = { NULL }; (void)t; (void)p; cb(ud, none, -1);
}
static inline bool SDL_WaitEventTimeout(SDL_Event* e, int ms) { (void)e; (void)ms; return false; }
#endif
