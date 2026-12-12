/* CRI file system (ROFS directories + ADXF reads) on PC: files come from the game data (disc.c:
 * the disc image or the extracted DATA.CVM folder). The game names files "FOLDER\FILE"; the
 * loader keeps one directory listing buffer per folder, which here just holds the folder's name. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "disc.h"

#define SECTOR 2048

/* listing buffer contents (our own format: the game only passes the buffer around) */
#define DIR_MAGIC 0x52494447u   /* "GDIR" */

typedef struct HostDir {
    unsigned magic;
    char name[64];
} HostDir;

/* ROFS_LoadDir(folder, listing, max entries): 0 = done */
int ROFS_LoadDir(const char *dir, void *list, int max) {
    HostDir *d = list;

    (void)max;
    d->magic = DIR_MAGIC;
    snprintf(d->name, sizeof(d->name), "%s", strcmp(dir, ".") == 0 ? "" : dir);
    return 0;
}

/* A file handle (ADXF): the game only checks it for NULL and passes it back. */
typedef struct HostFile {
    HgFile *f;
    long pos;         /* sectors */
    volatile long lastRead;    /* sectors */
    volatile int stat;
#ifdef __vita__
    int nsct;
    void *dst;
    volatile int busy, stopReq;
#endif
} HostFile;

enum { ADXF_STAT_STOP = 1, ADXF_STAT_READING = 2, ADXF_STAT_READEND = 3, ADXF_STAT_ERROR = 4 };
#ifdef __vita__
static void wait_idle(HostFile *h);
#endif

/* for the sound streams (snd.h): a listing's folder, and opening a file in one */
const char *crifs_folder(const void *list) {
    const HostDir *d = list;

    return d != NULL && d->magic == DIR_MAGIC ? d->name : "";
}

HgFile *crifs_open(const char *folder, const char *name) { return hg_file_open(folder, name); }

volatile int hg_cur_room = -1;   /* (Vita) a sala atual (numero do ST1_xxx.HD), -1 se nao sabida */

/* ADXF open of `name` in the folder whose listing is `list` (NULL handle if missing) */
void *ADXF_OpenInDir(const char *name, void *list) {
    const char *dir = crifs_folder(list);
    HostFile *h;
    HgFile *f = hg_file_open(dir, name);

    if (f == NULL) {
        fprintf(stderr, "crifs: can't open %s/%s\n", dir, name);
        return NULL;
    }
    h = calloc(1, sizeof(*h));
    h->f = f;
    h->stat = ADXF_STAT_STOP;
    fprintf(stderr, "crifs: open %s/%s (%ld bytes)\n", dir, name, hg_file_size(f));
    {   /* (Vita) a sala atual: o banco de som da sala (ST1_xxx.HD) so e aberto ao entrar nela */
        unsigned r;
        char ext[8];

        if (sscanf(name, "ST1_%3x.%3s", &r, ext) == 2 && (ext[0] == 'H' || ext[0] == 'h')) {
            hg_cur_room = (int)r;
        }
    }
    return h;
}

/* ADXF_Close */
void ADXF_Close(HostFile *h) {
    if (h != NULL) {
#ifdef __vita__
        wait_idle(h);
#endif
        hg_file_close(h->f);
        free(h);
    }
}

/* ADXF_GetFsizeSct-based size in sectors */
int ADXF_FileSectors(HostFile *h) { return (int)((hg_file_size(h->f) + SECTOR - 1) / SECTOR); }
int ADXF_GetFsizeSct(HostFile *h) { return ADXF_FileSectors(h); }

/* PS2 buffer addresses may carry the uncached / accelerated segment bits */
static void *host_ptr(unsigned addr) {
    /* (only those: a PC pointer may be anywhere, e.g. a big block high up) */
    if ((addr >> 28) == 2 || (addr >> 28) == 3) {
        addr &= 0x0FFFFFFFu;
    }
    return (void *)addr;
}

#ifdef __vita__
/* (Vita) as leituras do carregador numa thread propria, como no PS2 (o disco le enquanto o jogo
 * segue): o jogo pergunta o estado a cada quadro (ADXF_GetStat) e so usa os dados no fim. Antes
 * a leitura de um .PAC de 2 MB parava o jogo inteiro no meio da sala. */
#include <psp2/kernel/threadmgr.h>
#include <psp2/kernel/processmgr.h>
void hg_vita_log(const char *fmt, ...);
#define RQ 16
static HostFile *volatile sQ[RQ];
static volatile int sQHead, sQTail;
static int sQSema = -1, sQLock = -1;

static void do_read(HostFile *h) {
    size_t n;
    SceUInt64 t0 = sceKernelGetProcessTimeWide();

    hg_file_seek(h->f, h->pos * SECTOR);
    n = hg_file_read(h->f, h->dst, (size_t)h->nsct * SECTOR);
    h->pos += (long)((n + SECTOR - 1) / SECTOR);
    h->lastRead = (long)((n + SECTOR - 1) / SECTOR);
    {
        unsigned ms = (unsigned)((sceKernelGetProcessTimeWide() - t0) / 1000);

        if (ms >= 30) hg_vita_log("[disco] leitura de %u KB em %u ms (em segundo plano)\n", (unsigned)(n / 1024), ms);
    }
}

static int reader_thread(SceSize a, void *b) {
    (void)a; (void)b;
    for (;;) {
        HostFile *h;

        sceKernelWaitSema(sQSema, 1, NULL);
        sceKernelLockMutex(sQLock, 1, NULL);
        h = sQ[sQHead % RQ];
        sQHead++;
        sceKernelUnlockMutex(sQLock, 1);
        do_read(h);
        __sync_synchronize();   /* os dados antes do estado (o jogo roda em outro nucleo) */
        h->stat = h->stopReq ? ADXF_STAT_STOP : ADXF_STAT_READEND;
        h->busy = 0;
    }
    return 0;
}

static int reader_start(void) {
    SceUID th;

    if (sQSema >= 0) return 1;
    sQSema = sceKernelCreateSema("hg_disco_s", 0, 0, RQ, NULL);
    sQLock = sceKernelCreateMutex("hg_disco_m", 0, 0, NULL);
    th = sceKernelCreateThread("hg_disco", reader_thread, 0x48, 64 * 1024, 0, SCE_KERNEL_CPU_MASK_USER_1, NULL);
    if (sQSema < 0 || sQLock < 0 || th < 0 || sceKernelStartThread(th, 0, NULL) < 0) {
        hg_vita_log("[disco] sem thread de leitura (%#x): leituras na hora\n", th);
        sQSema = -2;
        return 0;
    }
    return 1;
}

static void wait_idle(HostFile *h) {
    while (h->busy) {
        sceKernelDelayThread(500);
    }
}
#endif

/* ADXF_ReadNw(h, sectors, buffer): reads complete immediately (Vita: in the background) */
int ADXF_ReadNw(HostFile *h, int nsct, unsigned buf) {
#ifdef __vita__
    if (sQSema != -2 && reader_start()) {
        int full;

        wait_idle(h);
        sceKernelLockMutex(sQLock, 1, NULL);
        full = sQTail - sQHead >= RQ;
        if (!full) {
            h->nsct = nsct;
            h->dst = host_ptr(buf);
            h->stopReq = 0;
            h->lastRead = 0;
            h->busy = 1;
            h->stat = ADXF_STAT_READING;
            sQ[sQTail % RQ] = h;
            sQTail++;
        }
        sceKernelUnlockMutex(sQLock, 1);
        if (!full) {
            sceKernelSignalSema(sQSema, 1);
            return nsct;   /* (o carregador so quer saber se nao foi 0) */
        }
    }
#endif
    {
    size_t n;

    hg_file_seek(h->f, h->pos * SECTOR);
    n = hg_file_read(h->f, host_ptr(buf), (size_t)nsct * SECTOR);
    h->lastRead = (long)((n + SECTOR - 1) / SECTOR);
    h->pos += h->lastRead;
    h->stat = ADXF_STAT_READEND;
    return (int)h->lastRead;
    }
}

int ADXF_ReadNw32(HostFile *h, int nsct, unsigned buf) { return ADXF_ReadNw(h, nsct, buf); }

/* ADXF_Seek(h, sector, whence) */
int ADXF_Seek(HostFile *h, int pos, int type) {
#ifdef __vita__
    wait_idle(h);
#endif
    if (type == 0) {
        h->pos = pos;
    } else if (type == 1) {
        h->pos += pos;
    } else {
        h->pos = ADXF_FileSectors(h) + pos;
    }
    return (int)h->pos;
}

int ADXF_Tell(HostFile *h) { return (int)h->pos; }
int ADXF_GetStat(HostFile *h) { int st = h != NULL ? h->stat : ADXF_STAT_ERROR; __sync_synchronize(); return st; }
int ADXF_GetNumReadSct(HostFile *h) { return (int)h->lastRead; }
#ifdef __vita__
void ADXF_Stop(HostFile *h) { if (h->busy) h->stopReq = 1; else h->stat = ADXF_STAT_STOP; }
void ADXF_StopNw(HostFile *h) { if (h->busy) h->stopReq = 1; else h->stat = ADXF_STAT_STOP; }
#else
void ADXF_Stop(HostFile *h) { h->stat = ADXF_STAT_STOP; }
void ADXF_StopNw(HostFile *h) { h->stat = ADXF_STAT_STOP; }
#endif
