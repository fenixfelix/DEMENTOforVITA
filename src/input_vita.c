/* Controle do Vita -> dados de DualShock 2 (formato scePad2Read: 2 bytes de botoes ativos em 0,
 * analogicos direito X/Y, esquerdo X/Y e pressoes).
 *
 * Mapeamento:
 *   X/O/Quadrado/Triangulo -> iguais;  L/R -> L1/R1;  START/SELECT -> iguais
 *   direcional -> direcional; analogicos -> analogicos
 *   touch frontal (tela): canto inferior esquerdo = L2, inferior direito = R2;
 *                         canto superior esquerdo = L3, superior direito = R3
 *   touch traseiro: desligado (a mao encostava nele ao segurar o Vita) */
#include <psp2/ctrl.h>
#include <psp2/touch.h>
#include <string.h>

enum {
    B_SELECT = 0, B_L3, B_R3, B_START, B_UP, B_RIGHT, B_DOWN, B_LEFT,
    B_L2, B_R2, B_L1, B_R1, B_TRIANGLE, B_CIRCLE, B_CROSS, B_SQUARE
};
/* (Vita) menu de trapacas: L1 + Triangulo abre e fecha; direcional escolhe, X liga/desliga, O fecha */
volatile unsigned char hg_cheat[8];
volatile int hg_cheat_open, hg_cheat_sel, hg_cheat_dirty = 1;
volatile int hg_quick_slot = 1;   /* (Vita) o espaco de salvamento rapido escolhido (1..9) */
#define HG_CHEAT_N 4              /* (Vita) so as 4 trapacas: o salvamento rapido foi tirado (estragava o progresso) */

static const signed char sPressure[16] = { -1, -1, -1, -1, 6, 4, 7, 5, 14, 15, 12, 13, 8, 9, 10, 11 };

void hg_input_read(unsigned char *data) {
    SceCtrlData c;
    SceTouchData t;
    unsigned b = 0;
    int i;

    memset(&c, 0, sizeof(c));
    sceCtrlPeekBufferPositive(0, &c, 1);
    if (c.buttons & SCE_CTRL_UP) b |= 1u << B_UP;
    if (c.buttons & SCE_CTRL_DOWN) b |= 1u << B_DOWN;
    if (c.buttons & SCE_CTRL_LEFT) b |= 1u << B_LEFT;
    if (c.buttons & SCE_CTRL_RIGHT) b |= 1u << B_RIGHT;
    if (c.buttons & SCE_CTRL_CROSS) b |= 1u << B_CROSS;
    if (c.buttons & SCE_CTRL_CIRCLE) b |= 1u << B_CIRCLE;
    if (c.buttons & SCE_CTRL_SQUARE) b |= 1u << B_SQUARE;
    if (c.buttons & SCE_CTRL_TRIANGLE) b |= 1u << B_TRIANGLE;
    if (c.buttons & SCE_CTRL_LTRIGGER) b |= 1u << B_L1;
    if (c.buttons & SCE_CTRL_RTRIGGER) b |= 1u << B_R1;
    if (c.buttons & SCE_CTRL_START) b |= 1u << B_START;
    if (c.buttons & SCE_CTRL_SELECT) b |= 1u << B_SELECT;

    if (sceTouchPeek(SCE_TOUCH_PORT_FRONT, &t, 1) > 0) {
        extern int glr_fx_touch(int x, int y);
        extern volatile int glr_fx_panel;
        static int was;
        int down = t.reportNum > 0;

        if (down && !was) {   /* (Vita) painel de efeitos: aba FX no canto superior direito */
            glr_fx_touch(t.report[0].x / 2, t.report[0].y / 2);
        }
        was = down;
        for (i = 0; i < (int)t.reportNum; i++) {   /* frontal: 1920 x 1088 */
            int sx = t.report[i].x / 2, sy = t.report[i].y / 2;

            extern const int hg_slus_stripped;

            if (!hg_slus_stripped && ((sx >= 920 && sy < 30) || (glr_fx_panel && sx >= 640))) {
                continue;   /* (toque do painel, nao do jogo) */
            }
            if (t.report[i].y > 788) {          /* faixa de baixo (ultimos ~150 de 544 pontos) */
                if (t.report[i].x < 400) b |= 1u << B_L2;
                else if (t.report[i].x > 1520) b |= 1u << B_R2;
            } else if (t.report[i].y < 300) {   /* faixa de cima */
                if (t.report[i].x < 400) b |= 1u << B_L3;
                else if (t.report[i].x > 1520) b |= 1u << B_R3;
            }
        }
    }
    {
        extern int hg_options_open(void);
        if (hg_options_open()) { b = 0; c.lx = c.ly = c.rx = c.ry = 0x80; }
    }
    {   /* (Vita) menu de trapacas */
        static unsigned prev;
        static int comboHeld;
        unsigned now = b, edge = now & ~prev;
        int combo = 0;   /* (Vita) menu de trapacas removido: L1+Triangulo vai para o jogo */

        prev = now;
        if (combo && !comboHeld) {
            hg_cheat_open = !hg_cheat_open;
            hg_cheat_dirty = 1;
        }
        comboHeld = combo;
        if (hg_cheat_open) {
            if (edge & (1u << B_UP)) { hg_cheat_sel = (hg_cheat_sel + HG_CHEAT_N - 1) % HG_CHEAT_N; hg_cheat_dirty = 1; }
            if (edge & (1u << B_DOWN)) { hg_cheat_sel = (hg_cheat_sel + 1) % HG_CHEAT_N; hg_cheat_dirty = 1; }
            if (hg_cheat_sel == 4 && (edge & (1u << B_LEFT))) { hg_quick_slot = hg_quick_slot > 1 ? hg_quick_slot - 1 : 9; hg_cheat_dirty = 1; }
            if (hg_cheat_sel == 4 && (edge & (1u << B_RIGHT))) { hg_quick_slot = hg_quick_slot < 9 ? hg_quick_slot + 1 : 1; hg_cheat_dirty = 1; }
            if (edge & (1u << B_CROSS)) {
                extern void hg_quick_ask(int save, int slot);

                (void)hg_quick_ask;
                if (hg_cheat_sel < 4) {
                    hg_cheat[hg_cheat_sel] = !hg_cheat[hg_cheat_sel];
                }
                hg_cheat_dirty = 1;
            }
            if (edge & (1u << B_CIRCLE)) { hg_cheat_open = 0; hg_cheat_dirty = 1; }
        }
        if (hg_cheat_open || comboHeld) {   /* (o jogo nao recebe nada com o menu aberto, nem o combo) */
            b = 0;
            c.lx = c.ly = c.rx = c.ry = 0x80;
        }
    }
    data[0] = (unsigned char)~(b & 0xFF);
    data[1] = (unsigned char)~(b >> 8);
    data[2] = c.rx;
    data[3] = c.ry;
    data[4] = c.lx;
    data[5] = c.ly;
    for (i = 6; i < 18; i++) data[i] = 0;
    for (i = 0; i < 16; i++)
        if (sPressure[i] >= 0 && (b & (1u << i))) data[2 + sPressure[i]] = 0xFF;
}
