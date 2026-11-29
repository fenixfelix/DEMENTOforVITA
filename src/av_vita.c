/* (Vita) o FFmpeg (so os decodificadores MPEG-1/2, LGPL) ligado direto no executavel, no lugar do
 * dlopen do port de PC: os filmes do jogo (Sofdec) passam a tocar */
#include <string.h>
#include <libavcodec/avcodec.h>
#include <libavutil/mem.h>
#include <libavutil/frame.h>

void *hg_av_resolve(const char *name) {
    static const struct { const char *n; void *p; } k[] = {
        {"avcodec_find_decoder", (void *)avcodec_find_decoder},
        {"avcodec_alloc_context3", (void *)avcodec_alloc_context3},
        {"avcodec_open2", (void *)avcodec_open2},
        {"avcodec_free_context", (void *)avcodec_free_context},
        {"avcodec_send_packet", (void *)avcodec_send_packet},
        {"avcodec_receive_frame", (void *)avcodec_receive_frame},
        {"av_parser_init", (void *)av_parser_init},
        {"av_parser_parse2", (void *)av_parser_parse2},
        {"av_parser_close", (void *)av_parser_close},
        {"av_packet_alloc", (void *)av_packet_alloc},
        {"av_packet_free", (void *)av_packet_free},
        {"av_packet_from_data", (void *)av_packet_from_data},
        {"av_packet_unref", (void *)av_packet_unref},
        {"av_frame_alloc", (void *)av_frame_alloc},
        {"av_frame_free", (void *)av_frame_free},
        {"av_malloc", (void *)av_malloc},
        {"av_free", (void *)av_free},
    };
    size_t i;

    for (i = 0; i < sizeof(k) / sizeof(k[0]); i++) {
        if (strcmp(k[i].n, name) == 0) {
            return k[i].p;
        }
    }
    return NULL;
}

/* (Vita) atalhos permitidos pelo MPEG-2 que nao mudam a imagem de forma visivel */
void hg_av_tune(void *ctx) {
    AVCodecContext *c = ctx;

    if (c != NULL) {
        c->flags2 |= AV_CODEC_FLAG2_FAST;
    }
}
