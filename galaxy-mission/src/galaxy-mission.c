/*
 * GALAXY MISSION MC-1000 - conversao homebrew para o CCE MC-1000
 * ----------------------------------------------------------------
 * EXIGE ROM B + PL48 (48 KB): conjunto "PC 6001 - PL48 + MC 1000".
 * O original (AX-8 Galaxy Mission, ASCII, 1984) rodava no
 * PC-6001 em Mode 2 (32 KB); aqui a conversao mira a maquina
 * expandida de Marcelo e nao cabe nos 16 KB da maquina base.
 *
 * Recriacao ORIGINAL, escrita do zero em C (z88dk, alvo +mc1000),
 * a partir das descricoes publicas do jogo: um shooter espacial
 * de arena no espirito de Space Fury, com inercia simulada mas
 * controle direto de 8 direcoes (segurar a direcao move a nave
 * para la, sem a divisao classica entre giro e propulsao).
 * Missao por setor: destruir os cacas e os modulos que os
 * construtores acoplam a fortaleza central para derrubar o
 * escudo e so entao atacar o nucleo. Nenhuma ROM foi baixada e
 * nenhum codigo, desenho ou som do original foi copiado: arena,
 * naves, setores e sons sao originais, feitos para o MC-1000.
 * Credito: Preparado por Marcelo Coelho Silva.
 *
 * Motor reaproveitado dos portes provados (Freeway/H.E.R.O./
 * Pitfall!/Canyon Climber MC-1000):
 *  - Modo de jogo: fita principal -subtype=gaming (TLOAD, origem
 *    0x0100, entrada 0x0200), pagina 0x0100-0x01FF reinicializada,
 *    placar espelhado e IRQ da ROM NAO encadeada. A versao BASIC
 *    (LOAD+RUN) e reserva e tambem exige a PL48.
 *  - MC6847 em CG6: 128x192, 4 cores, VRAM em 0x8000, porta
 *    0x80 = 0x98 (CSS=0: verde/amarelo/azul/vermelho). CSS=0 e o
 *    certo para o espaco aqui: azul e o fundo da arena (o CG6
 *    nao tem preto), amarelo e a nave e os tiros dela, verde
 *    sao os cacas, o escudo e o planeta, vermelho sao a
 *    fortaleza, os modulos e os tiros inimigos. CSS=1
 *    (buff/ciano/magenta/laranja) daria fundo magenta e tiraria
 *    o azul/verde que separam nave, inimigo e escudo de relance.
 *    RG6 (256x192, 2 cores) foi descartado sem duvida real: a
 *    arena pede cor para distinguir os lados, nao resolucao.
 *  - Desenho incremental com save-under; cena uma vez por setor.
 *  - AY-3-8910 direto, reg7 reescrito a cada varredura.
 *  - Joystick 1 em paralelo a linha Y1 (sobe=I, desce=Q,
 *    esquerda=Y, direita=1, fogo=9). Quem comeca escolhe o modo:
 *    fogo = joystick (Q desce); M/espaco = teclado (Q sobe,
 *    A desce, O/P lados, M/espaco atira). Nao misturar.
 *  - IRQ propria de 368 Hz so contando ticks; dt compensado.
 */

#include <stdint.h>
#include <string.h>
#include <arch/z80.h>

#define MOVE_RIGHT 1
#define MOVE_LEFT  2
#define MOVE_DOWN  4
#define MOVE_UP    8
#define MOVE_FIRE  16

#define COL_GREEN   0
#define COL_YELLOW  1
#define COL_BLUE    2
#define COL_RED     3

#define HUD_H       14
#define NSECTOR     8
#define NENEMY      6
#define NASTER      3
#define NPSHOT      4
#define NESHOT      6

static void plot(int x, int y, unsigned char c);
static void rect_fast(int x, int y, int w, int h, unsigned char c);

/* plot/rect/rect_fast em assembly, reaproveitados do Freeway v2 */
#asm
_plot:
    push ix
    ld ix,0
    add ix,sp
    ld a,(ix+4)         ; cor
    and 3
    ld (plot_c),a
    ld l,(ix+6)         ; y
    ld h,(ix+7)
    ld (plot_y),hl
    ld l,(ix+8)         ; x
    ld h,(ix+9)
    ld (plot_x),hl
    pop ix
plot_core:
    ld hl,(plot_x)
    ld a,h
    or a
    ret nz
    ld a,l
    cp 128
    ret nc
    ld hl,(plot_y)
    ld a,h
    or a
    ret nz
    ld a,l
    cp 192
    ret nc
    ; p = $8000 + y*32 + x/4
    ld h,0
    add hl,hl
    add hl,hl
    add hl,hl
    add hl,hl
    add hl,hl
    ld de,$8000
    add hl,de
    ld a,(plot_x)
    srl a
    srl a
    ld e,a
    ld d,0
    add hl,de
    ; shift = 6 - (x&3)*2 ; mascara = 3<<shift ; padrao = cor<<shift
    ld a,(plot_x)
    and 3
    add a,a
    ld b,a
    ld a,6
    sub b
    ld b,a
    ld a,3
    ld c,a
    ld a,(plot_c)
    inc b
plot_shift:
    dec b
    jr z,plot_done
    sla c
    sla a
    jr plot_shift
plot_done:
    ld b,a              ; padrao
    ld a,c
    cpl
    and (hl)
    or b
    ld (hl),a
    ret
plot_x: dw 0
plot_y: dw 0
plot_c: db 0

rect_set_pat:
    and 3
    ld b,a
    rlca
    rlca
    or b
    rlca
    rlca
    or b
    rlca
    rlca
    or b
    ld (rect_pat),a
    ret

; span_small: retangulo pequeno com y/h ja validos; recorta so x.
; Entrada: span_x (dw, com sinal), span_y/w/h (db), rect_pat.
span_small:
    ld hl,(span_x)
    bit 7,h
    jr z,span_xok
    ld a,(span_w)
    ld e,a
    ld d,0
    add hl,de
    bit 7,h
    ret nz
    ld a,h
    or l
    ret z
    ld a,l
    ld (span_w),a
    ld hl,0
    ld (span_x),hl
span_xok:
    ld a,(span_x)
    cp 128
    ret nc
    ld b,a
    ld a,(span_w)
    or a
    ret z
    add a,b
    cp 129
    jr c,span_wok
    ld a,128
    sub b
    ld (span_w),a
span_wok:
    ld a,(span_x)
    ld b,a
    ld a,(span_w)
    add a,b
    dec a
    ld (span_x2),a
    ld a,b
    srl a
    srl a
    ld (span_bx),a
    ld a,(span_x2)
    srl a
    srl a
    ld c,a
    ld a,(span_bx)
    ld b,a
    ld a,c
    sub b
    ld (span_n),a
    ld a,(span_x)
    and 3
    ld e,a
    ld d,0
    ld hl,span_m1tab
    add hl,de
    ld a,(hl)
    ld (rect_m1v),a
    ld a,(span_x2)
    and 3
    ld e,a
    ld d,0
    ld hl,span_m2tab
    add hl,de
    ld a,(hl)
    ld (rect_m2v),a
    ld a,(rect_m1v)
    ld b,a
    cpl
    ld (rect_nm1),a
    ld a,(rect_pat)
    and b
    ld (rect_pat1),a
    ld a,(rect_m2v)
    ld b,a
    cpl
    ld (rect_nm2),a
    ld a,(rect_pat)
    and b
    ld (rect_pat2),a
    ld a,(rect_m1v)
    ld b,a
    ld a,(rect_m2v)
    and b
    ld b,a
    cpl
    ld (rect_nm),a
    ld a,(rect_pat)
    and b
    ld (rect_patm),a
    ld a,(span_y)
    ld l,a
    ld h,0
    add hl,hl
    add hl,hl
    add hl,hl
    add hl,hl
    add hl,hl
    ld de,$8000
    add hl,de
    ld a,(span_bx)
    ld e,a
    ld d,0
    add hl,de
    ld a,(span_h)
    ld (span_rows),a
span_row:
    push hl
    ld a,(span_n)
    or a
    jr z,span_single
    ld a,(rect_nm1)
    and (hl)
    ld b,a
    ld a,(rect_pat1)
    or b
    ld (hl),a
    inc hl
    ld a,(span_n)
    dec a
    jr z,span_last
    ld b,a
    ld a,(rect_pat)
span_mid:
    ld (hl),a
    inc hl
    djnz span_mid
span_last:
    ld a,(rect_nm2)
    and (hl)
    ld b,a
    ld a,(rect_pat2)
    or b
    ld (hl),a
    jr span_next
span_single:
    ld a,(rect_nm)
    and (hl)
    ld b,a
    ld a,(rect_patm)
    or b
    ld (hl),a
span_next:
    pop hl
    ld de,32
    add hl,de
    ld a,(span_rows)
    dec a
    ld (span_rows),a
    jr nz,span_row
    ret
rect_pat: db 0
rect_pat1: db 0
rect_pat2: db 0
rect_patm: db 0
rect_m1v: db 0
rect_m2v: db 0
rect_nm1: db 0
rect_nm2: db 0
rect_nm: db 0
span_m1tab: db $FF,$3F,$0F,$03
span_m2tab: db $C0,$F0,$FC,$FF
span_x: dw 0
span_y: db 0
span_w: db 0
span_h: db 0
span_bx: db 0
span_x2: db 0
span_n: db 0
span_rows: db 0

_rect_fast:
    push ix
    ld ix,0
    add ix,sp
    ld a,(ix+4)
    call rect_set_pat
    ld a,(ix+6)
    ld (span_h),a
    ld a,(ix+8)
    ld (span_w),a
    ld a,(ix+10)
    ld (span_y),a
    ld l,(ix+12)
    ld h,(ix+13)
    ld (span_x),hl
    pop ix
    jp span_small
#endasm

struct glyph { char ch; unsigned char rows[5]; };
static const struct glyph font[] = {
    {' ', {0,0,0,0,0}},
    {'0', {7,5,5,5,7}}, {'1', {2,6,2,2,7}}, {'2', {7,1,7,4,7}},
    {'3', {7,1,3,1,7}}, {'4', {5,5,7,1,1}}, {'5', {7,4,7,1,7}},
    {'6', {7,4,7,5,7}}, {'7', {7,1,2,2,2}}, {'8', {7,5,7,5,7}},
    {'9', {7,5,7,1,7}},
    {'A', {2,5,7,5,5}}, {'C', {3,4,4,4,3}},
    {'D', {6,5,5,5,6}}, {'E', {7,4,6,4,7}}, {'F', {7,4,6,4,4}},
    {'G', {3,4,5,5,3}}, {'H', {5,5,7,5,5}}, {'I', {7,2,2,2,7}},
    {'L', {4,4,4,4,7}},
    {'M', {5,7,7,5,5}}, {'N', {5,7,7,7,5}}, {'O', {2,5,5,5,2}},
    {'P', {6,5,6,4,4}}, {'Q', {2,5,5,6,3}}, {'R', {6,5,6,5,5}},
    {'S', {3,4,2,1,6}}, {'T', {7,2,2,2,2}}, {'V', {5,5,5,5,2}}, {'Y', {5,5,2,2,2}}, {'-', {0,0,7,0,0}}, {'!', {2,2,2,0,2}}, {'U', {5,5,5,5,7}}, {':', {0,2,0,2,0}},
    {'B', {6,5,6,5,6}}, {'J', {7,1,1,5,2}}, {'K', {5,5,6,5,5}},
    {'W', {5,5,5,7,5}}, {'X', {5,5,2,5,5}}, {'Z', {7,1,2,4,7}},
    {0, {0,0,0,0,0}}
};

static void draw_text(int x, int y, const char *s, unsigned char c, int scale)
{
    int r, col;
    const struct glyph *g;
    for (; *s; s++) {
        g = font;
        while (g->ch && g->ch != *s) g++;
        for (r = 0; r < 5; r++)
            for (col = 0; col < 3; col++)
                if (g->rows[r] & (4 >> col)) {
                    if (scale == 1)
                        plot(x + col, y + r, c);
                    else
                        rect_fast(x + col * scale, y + r * scale,
                             scale, scale, c);
                }
        x += 4 * scale;
    }
}

static int text_w(const char *s, int scale)
{
    return (int)strlen(s) * 4 * scale - scale;
}

static void draw_text_c(int y, const char *s, unsigned char c, int scale)
{
    draw_text((128 - text_w(s, scale)) / 2, y, s, c, scale);
}

static void draw_num(int x, int y, unsigned int value, int digits, unsigned char c)
{
    char buf[6];
    int i;
    for (i = digits - 1; i >= 0; i--) {
        buf[i] = (char)('0' + value % 10);
        value /= 10;
    }
    buf[digits] = 0;
    draw_text(x, y, buf, c, 1);
}


/* sprites originais (mascara+dados, 2bpp CG6), 8 direcoes */
static const unsigned char spr_ship0[] = { 0x00,0x00,0x3C,0x14,0x00,0x00,0x00,0x00,0x3C,0x14,0x00,0x00,0x00,0x00,0xFF,0x55,0x00,0x00,0x00,0x00,0xFF,0x7D,0x00,0x00,0x03,0x01,0xFF,0x55,0xC0,0x40,0x03,0x01,0xFF,0x00,0xC0,0x40,0x0F,0x05,0xFF,0x00,0xF0,0x50,0x0C,0x04,0xFF,0x41,0x30,0x10,0x3C,0x14,0x3C,0x14,0x3C,0x14,0x30,0x10,0x3C,0x14,0x0C,0x04,0x00,0x00,0x3C,0x3C,0x00,0x00,0x00,0x00,0xC3,0xC3,0x00,0x00 }; /* 12x12 wb=3 */
static const unsigned char spr_ship1[] = { 0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x30,0x10,0x00,0x00,0x03,0x01,0xFC,0x54,0x03,0x01,0xFF,0x57,0xF0,0x50,0xFF,0x55,0xFF,0x47,0xF0,0xD0,0xF0,0x50,0xFF,0x01,0xC0,0x40,0x00,0x00,0xFF,0x00,0xC0,0x40,0x03,0x01,0xFF,0x41,0xC0,0x40,0x0F,0x0D,0xC3,0x41,0xC0,0x40,0x0F,0x0F,0x03,0x01,0x00,0x00,0x00,0x00,0x0F,0x05,0x00,0x00,0x00,0x00,0x0F,0x05,0x00,0x00 }; /* 12x12 wb=3 */
static const unsigned char spr_ship2[] = { 0x00,0x00,0x00,0x00,0x00,0x00,0x0F,0x05,0x00,0x00,0x00,0x00,0x03,0x01,0xFC,0x54,0x00,0x00,0x00,0x00,0x3F,0x15,0x00,0x00,0x00,0x00,0x3F,0x01,0xF0,0x50,0x3F,0x35,0xFF,0x01,0xFF,0xD5,0x3F,0x35,0xFF,0x01,0xFF,0xD5,0x00,0x00,0x3F,0x01,0xF0,0x50,0x00,0x00,0x3F,0x15,0x00,0x00,0x0F,0x05,0xFC,0x54,0x00,0x00,0x0F,0x05,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00 }; /* 12x12 wb=3 */
static const unsigned char spr_ship3[] = { 0x00,0x00,0x0F,0x05,0x00,0x00,0x00,0x00,0x0F,0x05,0x00,0x00,0x0F,0x0F,0x03,0x01,0x00,0x00,0x0F,0x0D,0xC3,0x41,0xC0,0x40,0x03,0x01,0xFF,0x41,0xC0,0x40,0x00,0x00,0xFF,0x00,0xC0,0x40,0xF0,0x50,0xFF,0x01,0xC0,0x40,0xFF,0x55,0xFF,0x47,0xF0,0xD0,0x03,0x01,0xFF,0x57,0xF0,0x50,0x00,0x00,0x03,0x01,0xFC,0x54,0x00,0x00,0x00,0x00,0x30,0x10,0x00,0x00,0x00,0x00,0x00,0x00 }; /* 12x12 wb=3 */
static const unsigned char spr_ship4[] = { 0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x3C,0x3C,0x00,0x00,0x3C,0x14,0x3C,0x14,0x3C,0x14,0x3C,0x14,0x3C,0x14,0x3C,0x14,0x0C,0x04,0x3C,0x00,0x30,0x10,0x0F,0x05,0xFF,0x00,0xF0,0x50,0x0F,0x05,0xFF,0x00,0xF0,0x50,0x03,0x01,0xFF,0x55,0xC0,0x40,0x00,0x00,0xFF,0x7D,0x00,0x00,0x00,0x00,0xFF,0x55,0x00,0x00,0x00,0x00,0x3C,0x14,0x00,0x00,0x00,0x00,0x3C,0x14,0x00,0x00 }; /* 12x12 wb=3 */
static const unsigned char spr_ship5[] = { 0x00,0x00,0xF0,0x50,0x00,0x00,0x00,0x00,0xF0,0x50,0x00,0x00,0x00,0x00,0xC0,0x40,0xF0,0xF0,0x03,0x01,0xC3,0x41,0xF0,0x70,0x03,0x01,0xFF,0x41,0xC0,0x40,0x03,0x01,0xFF,0x00,0x00,0x00,0x03,0x01,0xFF,0x40,0x0F,0x05,0x0F,0x07,0xFF,0xD1,0xFF,0x55,0x0F,0x05,0xFF,0xD5,0xC0,0x40,0x3F,0x15,0xC0,0x40,0x00,0x00,0x0C,0x04,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00 }; /* 12x12 wb=3 */
static const unsigned char spr_ship6[] = { 0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0xF0,0x50,0x00,0x00,0x3F,0x15,0xC0,0x40,0x00,0x00,0xFC,0x54,0x00,0x00,0x0F,0x05,0xFC,0x40,0x00,0x00,0xFF,0x57,0xFF,0x40,0xFC,0x5C,0xFF,0x57,0xFF,0x40,0xFC,0x5C,0x0F,0x05,0xFC,0x40,0x00,0x00,0x00,0x00,0xFC,0x54,0x00,0x00,0x00,0x00,0x3F,0x15,0xF0,0x50,0x00,0x00,0x00,0x00,0xF0,0x50,0x00,0x00,0x00,0x00,0x00,0x00 }; /* 12x12 wb=3 */
static const unsigned char spr_ship7[] = { 0x00,0x00,0x00,0x00,0x00,0x00,0x0C,0x04,0x00,0x00,0x00,0x00,0x3F,0x15,0xC0,0x40,0x00,0x00,0x0F,0x05,0xFF,0xD5,0xC0,0x40,0x0F,0x07,0xFF,0xD1,0xFF,0x55,0x03,0x01,0xFF,0x40,0x0F,0x05,0x03,0x01,0xFF,0x00,0x00,0x00,0x03,0x01,0xFF,0x41,0xC0,0x40,0x03,0x01,0xC3,0x41,0xF0,0x70,0x00,0x00,0xC0,0x40,0xF0,0xF0,0x00,0x00,0xF0,0x50,0x00,0x00,0x00,0x00,0xF0,0x50,0x00,0x00 }; /* 12x12 wb=3 */
static const unsigned char spr_enemy0[] = { 0x00,0x00,0x3C,0x3C,0x00,0x00,0x00,0x00,0xFF,0xFF,0x00,0x00,0x03,0x03,0xFF,0x00,0xC0,0xC0,0x0F,0x0C,0xFF,0xFF,0xF0,0x30,0x0F,0x0C,0xFF,0x00,0xF0,0x30,0x3F,0x3C,0xFF,0x55,0xFC,0x3C,0x30,0x30,0xFF,0x00,0x0C,0x0C,0x00,0x00,0xFF,0xC3,0x00,0x00,0x03,0x03,0xC3,0xC3,0xC0,0xC0,0x0F,0x0F,0x00,0x00,0xF0,0xF0,0x0C,0x0C,0x00,0x00,0x30,0x30,0x00,0x00,0x00,0x00,0x00,0x00 }; /* 12x12 wb=3 */
static const unsigned char spr_enemy1[] = { 0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x3C,0x3C,0xF0,0xF0,0x0F,0x0F,0xFF,0xC0,0xFC,0xFC,0x0C,0x0C,0xFF,0x0F,0xFC,0x3C,0x00,0x00,0x3F,0x13,0xF0,0xC0,0x0C,0x0C,0xFF,0x04,0xFC,0xCC,0xFF,0xFF,0xFF,0x01,0xFC,0x0C,0x00,0x00,0x3C,0x00,0xF0,0x30,0x00,0x00,0x30,0x30,0x30,0x30,0x00,0x00,0x3C,0x3C,0xF0,0xF0,0x00,0x00,0x30,0x30,0x00,0x00,0x00,0x00,0x30,0x30,0x00,0x00 }; /* 12x12 wb=3 */
static const unsigned char spr_enemy2[] = { 0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x3C,0x3C,0x00,0x00,0x3C,0x3C,0x03,0x03,0xF0,0xF0,0x0F,0x0F,0x0F,0x00,0xF0,0x30,0x03,0x03,0xFF,0xC7,0xFF,0xCF,0x00,0x00,0xFF,0x04,0xFF,0xCF,0x00,0x00,0xFF,0x00,0xFF,0xCF,0x03,0x03,0x3F,0x04,0xFF,0xCF,0x0F,0x0F,0x0F,0x00,0xF0,0x30,0x30,0x30,0x03,0x03,0xF0,0xF0,0x00,0x00,0x3C,0x3C,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00 }; /* 12x12 wb=3 */
static const unsigned char spr_enemy3[] = { 0x00,0x00,0x30,0x30,0x00,0x00,0x00,0x00,0x30,0x30,0x00,0x00,0x00,0x00,0x3C,0x3C,0xF0,0xF0,0x00,0x00,0x30,0x30,0x30,0x30,0x00,0x00,0x3F,0x00,0xF0,0x30,0xFF,0xFF,0xFF,0x05,0xFC,0x0C,0x0C,0x0C,0xFF,0x00,0xFC,0xCC,0x00,0x00,0xFF,0x13,0xF0,0xC0,0x0C,0x0C,0xFF,0x0F,0xFC,0x3C,0x0F,0x0F,0xFF,0xC0,0xFC,0xFC,0x00,0x00,0x3C,0x3C,0xF0,0xF0,0x00,0x00,0x00,0x00,0x00,0x00 }; /* 12x12 wb=3 */
static const unsigned char spr_enemy4[] = { 0x00,0x00,0x00,0x00,0x00,0x00,0x0C,0x0C,0x00,0x00,0x30,0x30,0x03,0x03,0x00,0x00,0xC0,0xC0,0x03,0x03,0xC3,0xC3,0xC0,0xC0,0x00,0x00,0x3C,0x00,0x00,0x00,0x30,0x30,0xFF,0x04,0x0C,0x0C,0x33,0x30,0xFF,0x41,0xCC,0x0C,0x0F,0x0C,0xFF,0xC3,0xF0,0x30,0x0F,0x0C,0xFF,0xFF,0xF0,0x30,0x0F,0x0F,0xFF,0x00,0xF0,0xF0,0x00,0x00,0xFF,0xFF,0x00,0x00,0x00,0x00,0xFF,0xFF,0x00,0x00 }; /* 12x12 wb=3 */
static const unsigned char spr_enemy5[] = { 0x00,0x00,0x0C,0x0C,0x00,0x00,0x00,0x00,0x0C,0x0C,0x00,0x00,0x0F,0x0F,0x3C,0x3C,0x00,0x00,0x0C,0x0C,0x0C,0x0C,0x00,0x00,0x0F,0x0C,0xFC,0x00,0x00,0x00,0x3F,0x30,0xFF,0x44,0xFF,0xFF,0x3F,0x33,0xFF,0x00,0x30,0x30,0x0F,0x03,0xFF,0xC4,0x00,0x00,0x3F,0x3C,0xFF,0xF0,0x30,0x30,0x3F,0x3F,0xFF,0x03,0xF0,0xF0,0x0F,0x0F,0x3C,0x3C,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00 }; /* 12x12 wb=3 */
static const unsigned char spr_enemy6[] = { 0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x3C,0x3C,0x00,0x00,0x0F,0x0F,0xC0,0xC0,0x3C,0x3C,0x0F,0x0C,0xF0,0x00,0xF0,0xF0,0xFF,0xF3,0xFF,0xD3,0xC0,0xC0,0xFF,0xF3,0xFF,0x04,0x00,0x00,0xFF,0xF3,0xFF,0x00,0x00,0x00,0xFF,0xF3,0xFC,0x10,0xC0,0xC0,0x0F,0x0C,0xF0,0x00,0xF0,0xF0,0x0F,0x0F,0xC0,0xC0,0x0C,0x0C,0x00,0x00,0x3C,0x3C,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00 }; /* 12x12 wb=3 */
static const unsigned char spr_enemy7[] = { 0x00,0x00,0x00,0x00,0x00,0x00,0x0F,0x0F,0x3C,0x3C,0x00,0x00,0x3F,0x3F,0xFF,0x03,0xF0,0xF0,0x3F,0x3C,0xFF,0xF0,0x30,0x30,0x0F,0x03,0xFC,0xC4,0x00,0x00,0x3F,0x33,0xFF,0x04,0x30,0x30,0x3F,0x30,0xFF,0x40,0xFF,0xFF,0x0F,0x0C,0x3C,0x00,0x00,0x00,0x0C,0x0C,0x0C,0x0C,0x00,0x00,0x0F,0x0F,0x3C,0x3C,0x00,0x00,0x00,0x00,0x0C,0x0C,0x00,0x00,0x00,0x00,0x0C,0x0C,0x00,0x00 }; /* 12x12 wb=3 */
static const unsigned char spr_builder[] = { 0x00,0x00,0xFF,0x00,0x00,0x00,0x0F,0x00,0xFF,0x55,0xF0,0x00,0x3C,0x04,0x00,0x00,0x3C,0x10,0x30,0x00,0xFF,0xFF,0x0C,0x00,0x00,0x00,0xFF,0xD7,0x00,0x00,0x03,0x03,0xFF,0xD7,0xC0,0xC0,0x03,0x03,0x00,0x00,0xC0,0xC0,0x0F,0x00,0x00,0x00,0xF0,0x00 }; /* 12x8 wb=3 */
static const unsigned char spr_aster1[] = { 0x03,0x01,0xFC,0x54,0x00,0x00,0x3F,0x14,0xFF,0x15,0xC0,0x00,0xFF,0x45,0xFF,0x55,0xC0,0x00,0xFF,0x41,0xFF,0x45,0xC0,0x40,0x3F,0x15,0xFF,0x41,0xC0,0x40,0xFF,0x51,0xFF,0x55,0xC0,0x00,0x3F,0x15,0xFF,0x14,0x00,0x00,0x0F,0x05,0xFC,0x54,0x00,0x00 }; /* 10x8 wb=3 */
static const unsigned char spr_aster2[] = { 0x0F,0x05,0xFC,0x54,0x00,0x00,0x3F,0x11,0xFF,0x51,0xC0,0x40,0xFF,0x55,0xFF,0x15,0xC0,0x00,0xFF,0x41,0xFF,0x55,0xC0,0x40,0xFF,0x55,0xFF,0x50,0xC0,0x40,0x3F,0x11,0xFF,0x55,0x00,0x00,0xFF,0x51,0xFF,0x45,0x00,0x00,0x3F,0x15,0xFC,0x54,0x00,0x00 }; /* 10x8 wb=3 */
static const unsigned char spr_core[] = { 0x00,0x00,0x03,0x03,0xFF,0xFF,0xC0,0xC0,0x00,0x00,0x00,0x00,0x3F,0x3D,0xFF,0x55,0xFC,0x7C,0x00,0x00,0x00,0x00,0xF0,0xD0,0x00,0x00,0x0F,0x07,0x00,0x00,0x03,0x03,0xC3,0x40,0xFF,0x00,0xC3,0x01,0xC0,0xC0,0x0F,0x0D,0x0C,0x00,0x00,0x00,0x30,0x00,0xF0,0x70,0x0C,0x0C,0x30,0x00,0xFF,0xFF,0x0C,0x00,0x30,0x30,0x3C,0x34,0xC3,0x03,0xFF,0x55,0xC3,0xC0,0x3C,0x1C,0x30,0x30,0xC3,0x03,0xFF,0x7D,0xC3,0xC0,0x0C,0x0C,0xF0,0xD0,0xC3,0x03,0xFF,0x7D,0xC3,0xC0,0x0F,0x07,0xC0,0xC0,0xC0,0x00,0xFF,0xD7,0x03,0x00,0x03,0x03,0xC0,0xC0,0xC0,0x00,0xFF,0xD7,0x03,0x00,0x03,0x03,0xF0,0xD0,0xC3,0x03,0xFF,0x7D,0xC3,0xC0,0x0F,0x07,0x30,0x30,0xC3,0x03,0xFF,0x7D,0xC3,0xC0,0x0C,0x0C,0x3C,0x34,0xC3,0x03,0xFF,0x55,0xC3,0xC0,0x3C,0x1C,0x0C,0x0C,0x30,0x00,0xFF,0xFF,0x0C,0x00,0x30,0x30,0x0F,0x0D,0x0C,0x00,0x00,0x00,0x30,0x00,0xF0,0x70,0x03,0x03,0xC3,0x40,0xFF,0x00,0xC3,0x01,0xC0,0xC0,0x00,0x00,0xF0,0xD0,0x00,0x00,0x0F,0x07,0x00,0x00,0x00,0x00,0x3F,0x3D,0xFF,0x55,0xFC,0x7C,0x00,0x00,0x00,0x00,0x03,0x03,0xFF,0xFF,0xC0,0xC0,0x00,0x00 }; /* 20x20 wb=5 */
static const unsigned char spr_module[] = { 0x0F,0x0F,0xFF,0xFF,0xF0,0xF0,0x3F,0x35,0xFF,0x55,0xFC,0x5C,0xFF,0xD0,0xFF,0x00,0xFF,0x07,0xFC,0xD0,0xFF,0xFF,0x3F,0x07,0x3C,0x34,0xFF,0xD7,0x3C,0x1C,0x0F,0x0F,0xFF,0xD7,0xF0,0xF0,0x00,0x00,0xFF,0xD7,0x00,0x00,0x03,0x03,0xC3,0xC3,0xC0,0xC0 }; /* 12x8 wb=3 */

static void blit_sprite(int x, int y, int wb, int h,
                        const unsigned char *spr, int mirror);
#asm
_blit_sprite:
    push ix
    ld ix,0
    add ix,sp
    ld a,(ix+4)         ; mirror
    ld (bs_mirror),a
    ld l,(ix+6)         ; spr
    ld h,(ix+7)
    ld (bs_spr),hl
    ld a,(ix+8)         ; h
    ld (bs_h),a
    ld a,(ix+10)        ; wb
    ld (bs_wb),a
    ld l,(ix+12)        ; y
    ld h,0
    add hl,hl
    add hl,hl
    add hl,hl
    add hl,hl
    add hl,hl
    ld de,$8000
    add hl,de
    ld a,(ix+14)        ; x
    ld b,a
    srl a
    srl a
    ld e,a
    ld d,0
    add hl,de
    ld (bs_dst),hl
    ld a,b
    and 3
    add a,a
    ld (bs_shift),a
    pop ix
bs_row:
    xor a
    ld (bs_pm),a
    ld (bs_pd),a
    ld (bs_col),a
bs_col_loop:
    xor a
    ld (bs_m),a
    ld (bs_d),a
    ld a,(bs_col)
    ld b,a
    ld a,(bs_wb)
    cp b
    jr z,bs_have
    jr c,bs_have
    ld a,(bs_mirror)
    or a
    jr z,bs_idx_ok
    ld a,(bs_wb)
    dec a
    sub b
    ld b,a
bs_idx_ok:
    ld a,b
    add a,a
    ld e,a
    ld d,0
    ld hl,(bs_spr)
    add hl,de
    ld a,(hl)
    ld (bs_m),a
    inc hl
    ld a,(hl)
    ld (bs_d),a
    ld a,(bs_mirror)
    or a
    jr z,bs_have
    ld a,(bs_m)
    call bs_mirror_byte
    ld (bs_m),a
    ld a,(bs_d)
    call bs_mirror_byte
    ld (bs_d),a
bs_have:
    ld a,(bs_shift)
    or a
    jr z,bs_noshift
    ld b,a
    ld a,(bs_m)
    call bs_shr
    ld c,a
    ld a,(bs_shift)
    ld b,a
    ld a,8
    sub b
    ld b,a
    ld a,(bs_pm)
    call bs_shl
    or c
    ld (bs_om),a
    ld a,(bs_shift)
    ld b,a
    ld a,(bs_d)
    call bs_shr
    ld c,a
    ld a,(bs_shift)
    ld b,a
    ld a,8
    sub b
    ld b,a
    ld a,(bs_pd)
    call bs_shl
    or c
    ld (bs_od),a
    jr bs_write
bs_noshift:
    ld a,(bs_m)
    ld (bs_om),a
    ld a,(bs_d)
    ld (bs_od),a
bs_write:
    ld a,(bs_om)
    or a
    jr z,bs_next
    ld hl,(bs_dst)
    ld a,(bs_col)
    ld e,a
    ld d,0
    add hl,de
    ld a,(bs_om)
    cpl
    and (hl)
    ld b,a
    ld a,(bs_od)
    or b
    ld (hl),a
bs_next:
    ld a,(bs_m)
    ld (bs_pm),a
    ld a,(bs_d)
    ld (bs_pd),a
    ld a,(bs_col)
    inc a
    ld (bs_col),a
    ld b,a
    ld a,(bs_wb)
    cp b
    jp nc,bs_col_loop
    ld hl,(bs_spr)
    ld a,(bs_wb)
    add a,a
    ld e,a
    ld d,0
    add hl,de
    ld (bs_spr),hl
    ld hl,(bs_dst)
    ld de,32
    add hl,de
    ld (bs_dst),hl
    ld a,(bs_h)
    dec a
    ld (bs_h),a
    jp nz,bs_row
    ret
bs_mirror_byte:
    ld b,a
    srl a
    srl a
    and $33
    ld c,a
    ld a,b
    sla a
    sla a
    and $CC
    or c
    rlca
    rlca
    rlca
    rlca
    ret
bs_shr:
    srl a
    djnz bs_shr
    ret
bs_shl:
    sla a
    djnz bs_shl
    ret
bs_dst: dw 0
bs_spr: dw 0
bs_wb: db 0
bs_h: db 0
bs_shift: db 0
bs_mirror: db 0
bs_col: db 0
bs_m: db 0
bs_d: db 0
bs_pm: db 0
bs_pd: db 0
bs_om: db 0
bs_od: db 0
#endasm

#define AY_MIXER 0x5C
/* ---------------- entrada: matriz direta pelo AY ----------------
 * Y1 (0xFD): A=01 I/joy-sobe=02 Q/joy-desce=04 Y/joy-esq=08
 *            1/joy-dir=10 9/fogo=20
 * Y0 (0xFE): P=04   Y5 (0xDF): M=02   Y7 (0x7F): O=02
 * Y4 (0xEF): espaco=08 */
static unsigned char scan_line(unsigned char latch)
{
    z80_outp(0x20, 7);
    z80_outp(0x60, AY_MIXER);
    z80_outp(0x20, 14);
    z80_outp(0x60, latch);
    z80_outp(0x20, 15);
    return (unsigned char)~z80_inp(0x40);
}

int control_joystick_mode;
static int input_fire_joy;
static int input_fire_key;

static int read_input(void)
{
    int input = 0;
    unsigned char y1 = scan_line(0xFD);
    if (y1 & 0x02) input |= MOVE_UP;      /* joystick sobe ou I */
    if (y1 & 0x04)                        /* Q = desce do joystick */
        input |= control_joystick_mode ? MOVE_DOWN : MOVE_UP;
    if (y1 & 0x01) input |= MOVE_DOWN;    /* A */
    if (y1 & 0x08) input |= MOVE_LEFT;    /* joystick esq ou Y */
    if (y1 & 0x10) input |= MOVE_RIGHT;   /* joystick dir ou 1 */
    input_fire_joy = (y1 & 0x20) != 0;    /* fogo ou 9 */
    if (input_fire_joy) input |= MOVE_FIRE;
    {
        static const unsigned char keys[4][3] = {
            {0x7F, 0x02, MOVE_LEFT},   /* O */
            {0xFE, 0x04, MOVE_RIGHT},  /* P */
            {0xDF, 0x02, MOVE_FIRE},   /* M */
            {0xEF, 0x08, MOVE_FIRE}    /* espaco */
        };
        int i;
        input_fire_key = 0;
        for (i = 0; i < 4; i++)
            if (scan_line(keys[i][0]) & keys[i][1]) {
                input |= keys[i][2];
                if (keys[i][2] == MOVE_FIRE)
                    input_fire_key = 1;
            }
    }
    if (input_fire_key) input |= MOVE_FIRE;
    return input;
}


/* IRQ propria de 368 Hz, sem encadear a da ROM */
volatile unsigned int ticks;
static unsigned int next_frame;

extern void tick_isr(void);
#asm
_tick_isr:
    push    hl
    ld      hl, (_ticks)
    inc     hl
    ld      (_ticks), hl
    pop     hl
    ei
    reti
#endasm

static void frame_wait(void)
{
    unsigned int guard = 0;
    next_frame += 12;                   /* ~30 fps */
    if ((int)(ticks - next_frame) > 12)
        next_frame = ticks;
    while ((int)(ticks - next_frame) < 0) {
        if (++guard > 20000U) {
            next_frame = ticks;
            break;
        }
    }
}




/* ---------------- som (AY-3-8910) ----------------
 * Canal A: efeitos. Ruido no canal C: flecha/queda no rio.
 * Mixer 0x5C: IOA saida (bit6=1), IOB entrada (bit7=0), tom A
 * ligado, tons B/C desligados, ruido so no C. A varredura da
 * matriz reescreve este mesmo valor no reg7. */
static int sfx_frames;
static int sfx_kind; /*1 pulo 2 tesouro 3 empurrao 4 morte
                        5 pedra quebra 6 tela vencida 7 flecha*/

static void ay_write(unsigned char reg, unsigned char val)
{
    z80_outp(0x20, reg);
    z80_outp(0x60, val);
}

static void ay_tone(int chan, int period, int vol)
{
    ay_write((unsigned char)(chan * 2), (unsigned char)(period & 0xFF));
    ay_write((unsigned char)(chan * 2 + 1),
             (unsigned char)((period >> 8) & 0x0F));
    ay_write((unsigned char)(8 + chan), (unsigned char)vol);
}

static void ay_noise(int period, int vol)
{
    ay_write(6, (unsigned char)(period & 0x1F));
    ay_write(10, (unsigned char)vol);
}

static void ay_init(void)
{
    ay_write(7, AY_MIXER);
    ay_tone(0, 0, 0);
    ay_tone(1, 0, 0);
    ay_tone(2, 0, 0);
    ay_noise(16, 0);
    sfx_frames = 0;
}

static void sound_off(void)
{
    ay_tone(0, 0, 0);
    ay_noise(16, 0);
    sfx_frames = 0;
}

static void sfx_start(int kind)
{
    sfx_kind = kind;
    if (kind == 1) sfx_frames = 10;
    else if (kind == 2) sfx_frames = 30;
    else if (kind == 3) sfx_frames = 12;
    else if (kind == 4) sfx_frames = 40;
    else if (kind == 5) sfx_frames = 8;
    else if (kind == 6) sfx_frames = 60;
    else sfx_frames = 14;
}

static void sfx_tick(int dt)
{
    if (sfx_frames <= 0)
        return;
    sfx_frames -= dt;
    if (sfx_frames <= 0) {
        ay_tone(0, 0, 0);
        ay_noise(16, 0);
    } else if (sfx_kind == 1) {
        ay_tone(0, 60 + sfx_frames * 18, 10);          /* pulo */
    } else if (sfx_kind == 2) {
        ay_tone(0, 191 - ((30 - sfx_frames) / 8) * 32, 11);
    } else if (sfx_kind == 3) {
        ay_tone(0, 500 - sfx_frames * 20, 11);         /* empurrao */
    } else if (sfx_kind == 4) {
        ay_tone(0, 100 + (40 - sfx_frames) * 14, 12);  /* morte */
    } else if (sfx_kind == 5) {
        ay_tone(0, 700, 12);                           /* pedra */
        ay_noise(4, 8);
    } else if (sfx_kind == 6) {
        ay_tone(0, 255 - ((60 - sfx_frames) / 12) * 40, 11);
    } else {
        ay_noise(6, 10);                               /* flecha */
    }
}

/* estado exposto (smoke test le pelo.map) */
int ship_x, ship_y;             /* pixels */
int ship_vx, ship_vy;           /* subpixel (x8) por quadro */
int facing_dir;                 /* 0=cima.. 7=cima-esquerda */
int sector_no;                  /* 1..8, depois repete mais dificil */
int level_no;                   /* volta completa pelos 8 setores */
unsigned int score;
int lives;
int quota_left;                 /* cacas que faltam destruir */
int core_hp;
int shield_on;
int docked_count;
int shots_fired, kills_count, deaths_count, sectors_cleared;
int dockings_count, core_hits, shield_hits;
int enemy_on[NENEMY], enemy_x[NENEMY], enemy_y[NENEMY];
int builder_on, builder_x, builder_y;
int module_on[3];
int aster_on[NASTER], aster_x[NASTER], aster_y[NASTER];
int pshot_on[NPSHOT], eshot_on[NESHOT];
int invuln;

static unsigned int hi_score;
static int ship_x8, ship_y8;
static int frame_no, rng_state;
static int fire_cool, spawn_timer, builder_timer, core_timer;
static int spawned_count, builders_sent, extra_life_at;
static int core_dirty, scene_dirty;
static int enemy_x8[NENEMY], enemy_y8[NENEMY];
static int enemy_vx[NENEMY], enemy_vy[NENEMY];
static int enemy_hp[NENEMY], enemy_dir[NENEMY], enemy_timer[NENEMY];
static int builder_x8, builder_y8, builder_slot;
static int module_hp[3], module_timer[3];
static int aster_x8[NASTER], aster_y8[NASTER];
static int aster_vx[NASTER], aster_vy[NASTER], aster_hp[NASTER];
static int pshot_x8[NPSHOT], pshot_y8[NPSHOT];
static int pshot_vx[NPSHOT], pshot_vy[NPSHOT], pshot_life[NPSHOT];
static int eshot_x8[NESHOT], eshot_y8[NESHOT];
static int eshot_vx[NESHOT], eshot_vy[NESHOT], eshot_life[NESHOT];
#define NPART 14
static int part_x[NPART], part_y[NPART], part_vx[NPART],
           part_vy[NPART], part_life[NPART];

static const signed char dir_dx[8] = { 0, 1, 1, 1, 0,-1,-1,-1 };
static const signed char dir_dy[8] = {-1,-1, 0, 1, 1, 1, 0,-1 };
/* direcao a partir de dx,dy em -1..1: [dy+1][dx+1] */
static const signed char dir_tab[3][3] = {
    {7, 0, 1}, {6,-1, 2}, {5, 4, 3}
};
static const int dock_x[3] = { 58, 40, 76 };
static const int dock_y[3] = { 82, 99, 99 };

struct sector_def {
    const char *name;
    const char *brief1;
    const char *brief2;
    unsigned char quota, core_hp, speed, fire, builders, asters;
};
static const struct sector_def sectors[NSECTOR] = {
    {"ORION",   "DESTRUA OS CACAS E",   "OS MODULOS ACOPLADOS",  6,  8, 7, 150, 2, 2},
    {"VEGA",    "O ESCUDO CAI SEM",     "CACAS NEM MODULOS",     8, 10, 8, 135, 2, 2},
    {"LYRA",    "CONSTRUTORES REPOEM",  "O ESCUDO DA FORTALEZA",10, 12, 8, 120, 3, 3},
    {"CYGNUS",  "ASTEROIDES CRUZAM",    "A ARENA - DESVIE",     12, 14, 9, 110, 3, 3},
    {"AQUILA",  "CACAS REFORCADOS",     "AGUENTAM DOIS TIROS",  12, 16,10, 100, 3, 3},
    {"PERSEUS", "A FORTALEZA ATIRA",    "MESMO COM ESCUDO",     14, 18,10,  90, 4, 3},
    {"DRACO",   "NAO DEIXE ACOPLAR",    "NENHUM MODULO NOVO",   16, 20,11,  82, 4, 3},
    {"GALAXIA", "ULTIMO SETOR DA",      "MISSAO - BOA SORTE",   18, 24,12,  75, 5, 3}
};
static const unsigned char *ship_spr[8] = {
    spr_ship0, spr_ship1, spr_ship2, spr_ship3,
    spr_ship4, spr_ship5, spr_ship6, spr_ship7
};
static const unsigned char *enemy_spr[8] = {
    spr_enemy0, spr_enemy1, spr_enemy2, spr_enemy3,
    spr_enemy4, spr_enemy5, spr_enemy6, spr_enemy7
};

/* save-under: 24 slots de 80 bytes (4 bytes x 20 linhas) */
#define NSAVE 24
static unsigned char save_mem[NSAVE * 80];
static unsigned char save_bx[NSAVE], save_y[NSAVE], save_h[NSAVE],
                     save_on[NSAVE];

static void save_under(int slot, int x, int y, int h)
{
    int bx = x >> 2, r;
    unsigned char *dst = save_mem + slot * 80;
    const unsigned char *src;
    if (bx < 0) bx = 0;
    if (bx > 28) bx = 28;
    if (y < 0) y = 0;
    if (y + h > 192) h = 192 - y;
    save_bx[slot] = (unsigned char)bx;
    save_y[slot] = (unsigned char)y;
    save_h[slot] = (unsigned char)h;
    save_on[slot] = 1;
    src = (const unsigned char *)(0x8000 + y * 32 + bx);
    for (r = 0; r < h; r++, src += 32, dst += 4)
        memcpy(dst, src, 4);
}

static void restore_under(int slot)
{
    int r;
    unsigned char *dst;
    const unsigned char *src = save_mem + slot * 80;
    if (!save_on[slot])
        return;
    save_on[slot] = 0;
    dst = (unsigned char *)(0x8000 + save_y[slot] * 32 +
                            save_bx[slot]);
    for (r = 0; r < save_h[slot]; r++, dst += 32, src += 4)
        memcpy(dst, src, 4);
}

static int rnd(int n)
{
    rng_state = rng_state * 25173 + 13849;
    return ((rng_state >> 8) & 0x7FFF) % n;
}

static int iabs(int v) { return v < 0 ? -v : v; }
static int isign(int v)
{
    if (v > 0) return 1;
    if (v < 0) return -1;
    return 0;
}
static int approach(int v, int target, int step)
{
    if (v < target) {
        v += step;
        if (v > target) v = target;
    } else if (v > target) {
        v -= step;
        if (v < target) v = target;
    }
    return v;
}

static void add_score(int points)
{
    score = (unsigned int)((int)score + points);
    if (score > 60000U)
        score = 60000U;
    if ((int)score >= extra_life_at) {
        extra_life_at += 8000;
        if (lives < 5) {
            lives++;
            sfx_start(6);
        }
    }
}

static void mirror_score(void)
{
    *(volatile unsigned char *)0x0123 =
        (unsigned char)(score / 100 > 255 ? 255 : score / 100);
    *(volatile unsigned char *)0x0124 =
        (unsigned char)(hi_score / 100 > 255 ? 255 : hi_score / 100);
}

static int sector_idx(void) { return (sector_no - 1) % NSECTOR; }

static void explode(int cx, int cy)
{
    int i;
    for (i = 0; i < NPART; i++) {
        part_x[i] = cx;
        part_y[i] = cy;
        part_vx[i] = rnd(7) - 3;
        part_vy[i] = rnd(7) - 3;
        part_life[i] = 14 + rnd(14);
    }
}

static void setup_sector(void)
{
    const struct sector_def *sd = &sectors[sector_idx()];
    int i;
    quota_left = sd->quota + (level_no - 1) * 2;
    spawned_count = 0;
    core_hp = sd->core_hp + (level_no - 1) * 4;
    builders_sent = 0;
    builder_on = 0;
    docked_count = 0;
    shield_on = 1;
    for (i = 0; i < 3; i++) {
        module_on[i] = 0;
        module_hp[i] = 2;
        module_timer[i] = 90 + i * 40;
    }
    for (i = 0; i < NENEMY; i++)
        enemy_on[i] = 0;
    for (i = 0; i < NPSHOT; i++)
        pshot_on[i] = 0;
    for (i = 0; i < NESHOT; i++)
        eshot_on[i] = 0;
    for (i = 0; i < NPART; i++)
        part_life[i] = 0;
    for (i = 0; i < NASTER; i++) {
        aster_on[i] = 0;
        if (i < sd->asters) {
            aster_on[i] = 1;
            aster_hp[i] = 2;
            aster_x8[i] = (12 + rnd(100)) << 3;
            aster_y8[i] = (24 + rnd(50)) << 3;
            if (i == 1)
                aster_y8[i] = (140 + rnd(36)) << 3;
            aster_vx[i] = rnd(2) ? 5 : -5;
            aster_vy[i] = rnd(2) ? 3 : -3;
            aster_x[i] = aster_x8[i] >> 3;
            aster_y[i] = aster_y8[i] >> 3;
        }
    }
    spawn_timer = 30;
    builder_timer = 600;
    core_timer = 200;
    ship_x8 = 58 << 3;
    ship_y8 = 168 << 3;
    ship_x = 58;
    ship_y = 168;
    ship_vx = 0;
    ship_vy = 0;
    facing_dir = 0;
    invuln = 90;
    fire_cool = 0;
    scene_dirty = 1;
    core_dirty = 1;
}

/* ---------------- HUD e cena ---------------- */
static int hud_score, hud_lives, hud_sector, hud_quota, hud_core;

static void draw_hud(int force)
{
    int i;
    if (force) {
        rect_fast(0, 0, 128, HUD_H, COL_BLUE);
        rect_fast(0, HUD_H - 1, 128, 1, COL_GREEN);
        draw_text(2, 2, "PONTOS", COL_GREEN, 1);
        draw_text(2, 8, "SETOR", COL_GREEN, 1);
        draw_text(74, 2, "VIDAS", COL_GREEN, 1);
        draw_text(74, 8, "RESTAM", COL_GREEN, 1);
        hud_score = hud_lives = hud_sector = -1;
        hud_quota = hud_core = -1;
    }
    if ((int)score != hud_score) {
        hud_score = (int)score;
        rect_fast(28, 2, 20, 5, COL_BLUE);
        draw_num(28, 2, score, 5, COL_YELLOW);
        mirror_score();
    }
    if (sector_no != hud_sector) {
        hud_sector = sector_no;
        rect_fast(24, 8, 44, 5, COL_BLUE);
        draw_num(24, 8, (unsigned int)sector_no, 1, COL_YELLOW);
        draw_text(30, 8, sectors[sector_idx()].name, COL_YELLOW, 1);
    }
    if (lives != hud_lives) {
        hud_lives = lives;
        rect_fast(96, 1, 30, 6, COL_BLUE);
        for (i = 0; i < lives; i++) {
            if (i < 5) {
                rect_fast(96 + i * 6, 2, 4, 2, COL_YELLOW);
                rect_fast(96 + i * 6, 4, 4, 2, COL_RED);
            }
        }
    }
    if (quota_left != hud_quota) {
        hud_quota = quota_left;
        rect_fast(100, 8, 12, 5, COL_BLUE);
        draw_num(100, 8, (unsigned int)(quota_left < 0 ? 0 :
                 quota_left), 2, COL_YELLOW);
    }
    if (core_hp != hud_core) {
        int w;
        hud_core = core_hp;
        rect_fast(114, 8, 12, 5, COL_BLUE);
        w = core_hp;
        if (w > 12) w = 12;
        if (w < 0) w = 0;
        if (w > 0)
            rect_fast(114, 9, w, 3, shield_on ? COL_GREEN : COL_RED);
    }
}

static void draw_core(void)
{
    rect_fast(50, 89, 28, 28, COL_BLUE);
    if (shield_on) {
        /* anel do escudo ao redor da fortaleza */
        rect_fast(50, 89, 28, 2, COL_GREEN);
        rect_fast(50, 115, 28, 2, COL_GREEN);
        rect_fast(50, 89, 2, 28, COL_GREEN);
        rect_fast(76, 89, 2, 28, COL_GREEN);
        plot(52, 91, COL_YELLOW);
        plot(75, 91, COL_YELLOW);
        plot(52, 114, COL_YELLOW);
        plot(75, 114, COL_YELLOW);
    }
    blit_sprite(54, 93, 5, 20, spr_core, 0);
    /* rachaduras conforme o nucleo apanha */
    if (core_hp <= 12)
        rect_fast(58, 97, 5, 1, COL_RED);
    if (core_hp <= 8)
        rect_fast(66, 104, 6, 1, COL_RED);
    if (core_hp <= 4)
        rect_fast(59, 108, 8, 2, COL_RED);
    core_dirty = 0;
}

static void draw_scene(void)
{
    int i, x, y, s;
    draw_hud(1);
    rect_fast(0, HUD_H, 128, 192 - HUD_H, COL_BLUE);
    /* estrelas deterministicas por setor */
    s = 12345 + sector_no * 777;
    for (i = 0; i < 90; i++) {
        s = s * 25173 + 13849;
        x = ((s >> 8) & 0x7F) % 126 + 1;
        s = s * 25173 + 13849;
        y = HUD_H + 2 + (((s >> 8) & 0xFF) % 172);
        plot(x, y, (i & 3) == 0 ? COL_YELLOW : COL_GREEN);
    }
    /* nebulosa pontilhada e planeta no canto */
    for (i = 0; i < 26; i++) {
        x = 6 + (i * 37) % 34;
        y = 24 + (i * 23) % 40;
        plot(x, y, COL_RED);
    }
    rect_fast(104, 158, 20, 20, COL_GREEN);
    rect_fast(108, 154, 12, 4, COL_GREEN);
    rect_fast(108, 178, 12, 4, COL_GREEN);
    rect_fast(104, 166, 20, 3, COL_YELLOW);
    rect_fast(110, 160, 5, 5, COL_BLUE);
    /* moldura da arena */
    rect_fast(0, HUD_H, 128, 1, COL_RED);
    rect_fast(0, 191, 128, 1, COL_RED);
    rect_fast(0, HUD_H, 1, 192 - HUD_H, COL_RED);
    rect_fast(127, HUD_H, 1, 192 - HUD_H, COL_RED);
    draw_core();
    scene_dirty = 0;
}

/* ---------------- entidades: apagar / desenhar ------------------- */
static void erase_entities(void)
{
    int slot;
    for (slot = NSAVE - 1; slot >= 0; slot--)
        restore_under(slot);
    /* particulas: apaga com azul (pode comer uma estrela) */
    {
        int i;
        for (i = 0; i < NPART; i++)
            if (part_life[i] > 0)
                rect_fast(part_x[i], part_y[i], 2, 2, COL_BLUE);
    }
}

static void draw_entities(void)
{
    int i;
    for (i = 0; i < NASTER; i++)
        if (aster_on[i]) {
            save_under(11 + i, aster_x[i] - 1, aster_y[i], 10);
            blit_sprite(aster_x[i], aster_y[i], 3, 8,
                        ((frame_no >> 3) + i) & 1 ? spr_aster2 :
                        spr_aster1, 0);
        }
    for (i = 0; i < 3; i++)
        if (module_on[i]) {
            save_under(8 + i, dock_x[i] - 1, dock_y[i], 8);
            blit_sprite(dock_x[i], dock_y[i], 3, 8, spr_module, 0);
        }
    if (builder_on) {
        save_under(7, builder_x - 1, builder_y, 8);
        blit_sprite(builder_x, builder_y, 3, 8, spr_builder, 0);
    }
    for (i = 0; i < NENEMY; i++)
        if (enemy_on[i]) {
            save_under(1 + i, enemy_x[i] - 1, enemy_y[i], 12);
            blit_sprite(enemy_x[i], enemy_y[i], 3, 12,
                        enemy_spr[enemy_dir[i]], 0);
        }
    for (i = 0; i < NPSHOT; i++)
        if (pshot_on[i]) {
            int x = pshot_x8[i] >> 3, y = pshot_y8[i] >> 3;
            save_under(14 + i, x - 1, y, 3);
            rect_fast(x, y, 3, 3, COL_YELLOW);
            plot(x + 1, y + 1, COL_RED);
        }
    for (i = 0; i < NESHOT; i++)
        if (eshot_on[i]) {
            int x = eshot_x8[i] >> 3, y = eshot_y8[i] >> 3;
            save_under(18 + i, x - 1, y, 3);
            rect_fast(x, y, 3, 3, COL_RED);
            plot(x + 1, y + 1, COL_YELLOW);
        }
    for (i = 0; i < NPART; i++)
        if (part_life[i] > 0)
            rect_fast(part_x[i], part_y[i], 2, 2,
                      (i & 1) ? COL_YELLOW : COL_RED);
    if (invuln > 0) {
        if ((frame_no >> 2) & 1)
            return;
    }
    save_under(0, ship_x - 1, ship_y, 12);
    blit_sprite(ship_x, ship_y, 3, 12, ship_spr[facing_dir], 0);
}

static int boxes_overlap(int x1, int y1, int w1, int h1,
                         int x2, int y2, int w2, int h2)
{
    if (x1 >= x2 + w2) return 0;
    if (x2 >= x1 + w1) return 0;
    if (y1 >= y2 + h2) return 0;
    if (y2 >= y1 + h1) return 0;
    return 1;
}

static int dir_toward(int dx, int dy)
{
    int ax = iabs(dx), ay = iabs(dy);
    int sx = isign(dx), sy = isign(dy);
    if (ax > ay * 2)
        sy = 0;
    else if (ay > ax * 2)
        sx = 0;
    if (sx == 0) {
        if (sy == 0)
            return 0;
    }
    return dir_tab[sy + 1][sx + 1];
}

static void enemy_shoot(int x, int y)
{
    int i, d;
    for (i = 0; i < NESHOT; i++)
        if (!eshot_on[i]) {
            d = dir_toward(ship_x + 6 - x, ship_y + 6 - y);
            eshot_on[i] = 1;
            eshot_x8[i] = x << 3;
            eshot_y8[i] = y << 3;
            eshot_vx[i] = dir_dx[d] * 14;
            eshot_vy[i] = dir_dy[d] * 14;
            if (dir_dx[d] != 0) {
                if (dir_dy[d] != 0) {
                    eshot_vx[i] = dir_dx[d] * 10;
                    eshot_vy[i] = dir_dy[d] * 10;
                }
            }
            eshot_life[i] = 70;
            return;
        }
}

static void spawn_enemy(void)
{
    int i, side;
    for (i = 0; i < NENEMY; i++)
        if (!enemy_on[i]) {
            enemy_on[i] = 1;
            enemy_hp[i] = 1;
            if (sector_no >= 5) {
                if ((spawned_count & 1) == 0)
                    enemy_hp[i] = 2;
            }
            side = rnd(4);
            if (side == 0) {
                enemy_x8[i] = (8 + rnd(104)) << 3;
                enemy_y8[i] = 18 << 3;
            } else if (side == 1) {
                enemy_x8[i] = (8 + rnd(104)) << 3;
                enemy_y8[i] = 176 << 3;
            } else if (side == 2) {
                enemy_x8[i] = 4 << 3;
                enemy_y8[i] = (30 + rnd(130)) << 3;
            } else {
                enemy_x8[i] = 112 << 3;
                enemy_y8[i] = (30 + rnd(130)) << 3;
            }
            enemy_vx[i] = 0;
            enemy_vy[i] = 0;
            enemy_dir[i] = 4;
            enemy_timer[i] = 80 + rnd(80);
            enemy_x[i] = enemy_x8[i] >> 3;
            enemy_y[i] = enemy_y8[i] >> 3;
            spawned_count++;
            return;
        }
}

static void spawn_builder(void)
{
    int i;
    builder_slot = -1;
    for (i = 0; i < 3; i++)
        if (!module_on[i]) {
            builder_slot = i;
            break;
        }
    if (builder_slot < 0)
        return;
    builder_on = 1;
    builders_sent++;
    if (rnd(2)) {
        builder_x8 = 4 << 3;
    } else {
        builder_x8 = 112 << 3;
    }
    builder_y8 = (40 + rnd(90)) << 3;
    builder_x = builder_x8 >> 3;
    builder_y = builder_y8 >> 3;
}

/* devolve: 0 normal, 1 nave destruida, 2 setor vencido */
static int update_world(int input)
{
    const struct sector_def *sd = &sectors[sector_idx()];
    int i, j, dx, dy, d;
    int want_dx = 0, want_dy = 0;

    /* escudo: ligado enquanto houver cacas ou modulos */
    docked_count = 0;
    for (i = 0; i < 3; i++)
        if (module_on[i])
            docked_count++;
    {
        int sh = 0;
        if (quota_left > 0)
            sh = 1;
        if (docked_count > 0)
            sh = 1;
        if (sh != shield_on) {
            shield_on = sh;
            core_dirty = 1;
            if (!sh)
                sfx_start(7);
        }
    }

    /* --- nave: 8 direcoes diretas com inercia --- */
    if (input & MOVE_LEFT) want_dx = -1;
    if (input & MOVE_RIGHT) want_dx = 1;
    if (input & MOVE_UP) want_dy = -1;
    if (input & MOVE_DOWN) want_dy = 1;
    if (want_dx != 0) {
        d = dir_tab[want_dy + 1][want_dx + 1];
        facing_dir = d;
    } else if (want_dy != 0) {
        d = dir_tab[want_dy + 1][want_dx + 1];
        facing_dir = d;
    }
    {
        int tvx = 0, tvy = 0, step = 1;
        if (want_dx != 0) {
            tvx = want_dx * 16;
            step = 3;
        }
        if (want_dy != 0) {
            tvy = want_dy * 16;
            step = 3;
        }
        if (want_dx != 0) {
            if (want_dy != 0) {
                tvx = want_dx * 11;
                tvy = want_dy * 11;
            }
        }
        ship_vx = approach(ship_vx, tvx, step);
        ship_vy = approach(ship_vy, tvy, step);
    }
    ship_x8 += ship_vx;
    ship_y8 += ship_vy;
    if (ship_x8 < 2 << 3) { ship_x8 = 2 << 3; ship_vx = 0; }
    if (ship_x8 > 114 << 3) { ship_x8 = 114 << 3; ship_vx = 0; }
    if (ship_y8 < 16 << 3) { ship_y8 = 16 << 3; ship_vy = 0; }
    if (ship_y8 > 178 << 3) { ship_y8 = 178 << 3; ship_vy = 0; }
    ship_x = ship_x8 >> 3;
    ship_y = ship_y8 >> 3;

    /* --- tiro da nave --- */
    if (fire_cool > 0)
        fire_cool--;
    if (input & MOVE_FIRE) {
        if (fire_cool <= 0) {
            for (i = 0; i < NPSHOT; i++)
                if (!pshot_on[i]) {
                    pshot_on[i] = 1;
                    pshot_x8[i] = (ship_x + 5) << 3;
                    pshot_y8[i] = (ship_y + 5) << 3;
                    pshot_vx[i] = dir_dx[facing_dir] * 32;
                    pshot_vy[i] = dir_dy[facing_dir] * 32;
                    if (dir_dx[facing_dir] != 0) {
                        if (dir_dy[facing_dir] != 0) {
                            pshot_vx[i] = dir_dx[facing_dir] * 23;
                            pshot_vy[i] = dir_dy[facing_dir] * 23;
                        }
                    }
                    pshot_life[i] = 42;
                    shots_fired++;
                    fire_cool = 9;
                    sfx_start(1);
                    break;
                }
        }
    }

    /* --- surgimento de cacas e construtores --- */
    if (spawn_timer > 0)
        spawn_timer--;
    else {
        int alive = 0, maxalive = 3 + sector_no / 2;
        if (maxalive > NENEMY) maxalive = NENEMY;
        for (i = 0; i < NENEMY; i++)
            if (enemy_on[i])
                alive++;
        spawn_timer = 70;
        if (alive < maxalive) {
            if (spawned_count < sd->quota + (level_no - 1) * 2)
                spawn_enemy();
        }
    }
    if (builder_timer > 0)
        builder_timer--;
    else {
        builder_timer = 650;
        if (!builder_on) {
            if (builders_sent < sd->builders) {
                if (docked_count < 3)
                    spawn_builder();
            }
        }
    }

    /* --- cacas: perseguem com inercia e atiram --- */
    for (i = 0; i < NENEMY; i++) {
        int tvx, tvy;
        if (!enemy_on[i])
            continue;
        dx = ship_x - enemy_x[i];
        dy = ship_y - enemy_y[i];
        d = dir_toward(dx, dy);
        enemy_dir[i] = d;
        tvx = dir_dx[d] * sd->speed;
        tvy = dir_dy[d] * sd->speed;
        if (iabs(dx) < 14) {
            if (iabs(dy) < 14) {
                tvx = -tvx;         /* orbita em vez de colar */
                tvy = -tvy;
            }
        }
        enemy_vx[i] = approach(enemy_vx[i], tvx, 1);
        enemy_vy[i] = approach(enemy_vy[i], tvy, 1);
        enemy_x8[i] += enemy_vx[i];
        enemy_y8[i] += enemy_vy[i];
        if (enemy_x8[i] < 2 << 3) enemy_x8[i] = 2 << 3;
        if (enemy_x8[i] > 114 << 3) enemy_x8[i] = 114 << 3;
        if (enemy_y8[i] < 16 << 3) enemy_y8[i] = 16 << 3;
        if (enemy_y8[i] > 178 << 3) enemy_y8[i] = 178 << 3;
        enemy_x[i] = enemy_x8[i] >> 3;
        enemy_y[i] = enemy_y8[i] >> 3;
        if (enemy_timer[i] > 0)
            enemy_timer[i]--;
        else {
            enemy_timer[i] = sd->fire + rnd(60);
            enemy_shoot(enemy_x[i] + 5, enemy_y[i] + 5);
        }
    }

    /* --- construtor: voa ate o encaixe e acopla --- */
    if (builder_on) {
        int tx = dock_x[builder_slot], ty = dock_y[builder_slot];
        builder_x8 += isign(tx - builder_x) * 7;
        builder_y8 += isign(ty - builder_y) * 7;
        builder_x = builder_x8 >> 3;
        builder_y = builder_y8 >> 3;
        if (iabs(tx - builder_x) <= 1) {
            if (iabs(ty - builder_y) <= 1) {
                builder_on = 0;
                module_on[builder_slot] = 1;
                module_hp[builder_slot] = 2;
                module_timer[builder_slot] = 100;
                dockings_count++;
                sfx_start(3);
            }
        }
    }

    /* --- modulos e fortaleza atiram --- */
    for (i = 0; i < 3; i++) {
        if (!module_on[i])
            continue;
        if (module_timer[i] > 0)
            module_timer[i]--;
        else {
            module_timer[i] = sd->fire + 40 + rnd(50);
            enemy_shoot(dock_x[i] + 5, dock_y[i] + 4);
        }
    }
    if (core_timer > 0)
        core_timer--;
    else {
        core_timer = shield_on ? 260 : 150;
        if (sector_no >= 2) {
            if (!shield_on)
                enemy_shoot(62, 101);
            else if (sector_no >= 6)
                enemy_shoot(62, 101);
        }
    }

    /* --- asteroides a deriva --- */
    for (i = 0; i < NASTER; i++) {
        if (!aster_on[i])
            continue;
        aster_x8[i] += aster_vx[i];
        aster_y8[i] += aster_vy[i];
        if (aster_x8[i] < 2 << 3) aster_vx[i] = iabs(aster_vx[i]);
        if (aster_x8[i] > 116 << 3) aster_vx[i] = -iabs(aster_vx[i]);
        if (aster_y8[i] < 16 << 3) aster_vy[i] = iabs(aster_vy[i]);
        if (aster_y8[i] > 182 << 3) aster_vy[i] = -iabs(aster_vy[i]);
        aster_x[i] = aster_x8[i] >> 3;
        aster_y[i] = aster_y8[i] >> 3;
    }

    /* --- tiros da nave --- */
    for (i = 0; i < NPSHOT; i++) {
        int x, y;
        if (!pshot_on[i])
            continue;
        pshot_x8[i] += pshot_vx[i];
        pshot_y8[i] += pshot_vy[i];
        if (--pshot_life[i] <= 0) {
            pshot_on[i] = 0;
            continue;
        }
        x = pshot_x8[i] >> 3;
        y = pshot_y8[i] >> 3;
        if (x < 1) pshot_on[i] = 0;
        if (x > 124) pshot_on[i] = 0;
        if (y < HUD_H) pshot_on[i] = 0;
        if (y > 188) pshot_on[i] = 0;
        if (!pshot_on[i])
            continue;
        for (j = 0; j < NENEMY; j++) {
            if (!enemy_on[j])
                continue;
            if (boxes_overlap(x, y, 3, 3, enemy_x[j] + 1,
                              enemy_y[j] + 1, 10, 10)) {
                pshot_on[i] = 0;
                enemy_hp[j]--;
                if (enemy_hp[j] <= 0) {
                    enemy_on[j] = 0;
                    kills_count++;
                    if (quota_left > 0)
                        quota_left--;
                    add_score(100);
                    explode(enemy_x[j] + 6, enemy_y[j] + 6);
                    sfx_start(2);
                } else {
                    sfx_start(5);
                }
                break;
            }
        }
        if (!pshot_on[i])
            continue;
        if (builder_on) {
            if (boxes_overlap(x, y, 3, 3, builder_x, builder_y,
                              12, 8)) {
                pshot_on[i] = 0;
                builder_on = 0;
                add_score(150);
                explode(builder_x + 6, builder_y + 4);
                sfx_start(2);
                continue;
            }
        }
        for (j = 0; j < 3; j++) {
            if (!module_on[j])
                continue;
            if (boxes_overlap(x, y, 3, 3, dock_x[j], dock_y[j],
                              12, 8)) {
                pshot_on[i] = 0;
                module_hp[j]--;
                if (module_hp[j] <= 0) {
                    module_on[j] = 0;
                    add_score(200);
                    explode(dock_x[j] + 6, dock_y[j] + 4);
                    sfx_start(2);
                } else {
                    sfx_start(5);
                }
                break;
            }
        }
        if (!pshot_on[i])
            continue;
        for (j = 0; j < NASTER; j++) {
            if (!aster_on[j])
                continue;
            if (boxes_overlap(x, y, 3, 3, aster_x[j], aster_y[j],
                              10, 8)) {
                pshot_on[i] = 0;
                aster_hp[j]--;
                if (aster_hp[j] <= 0) {
                    aster_on[j] = 0;
                    add_score(50);
                    explode(aster_x[j] + 5, aster_y[j] + 4);
                    sfx_start(2);
                }
                break;
            }
        }
        if (!pshot_on[i])
            continue;
        if (boxes_overlap(x, y, 3, 3, 54, 93, 20, 20)) {
            pshot_on[i] = 0;
            if (shield_on) {
                shield_hits++;
                sfx_start(5);
            } else {
                core_hp--;
                core_hits++;
                add_score(25);
                core_dirty = 1;
                sfx_start(5);
                if (core_hp <= 0)
                    return 2;
            }
        }
    }

    /* --- tiros inimigos --- */
    for (i = 0; i < NESHOT; i++) {
        int x, y;
        if (!eshot_on[i])
            continue;
        eshot_x8[i] += eshot_vx[i];
        eshot_y8[i] += eshot_vy[i];
        if (--eshot_life[i] <= 0) {
            eshot_on[i] = 0;
            continue;
        }
        x = eshot_x8[i] >> 3;
        y = eshot_y8[i] >> 3;
        if (x < 1) eshot_on[i] = 0;
        if (x > 124) eshot_on[i] = 0;
        if (y < HUD_H) eshot_on[i] = 0;
        if (y > 188) eshot_on[i] = 0;
        if (!eshot_on[i])
            continue;
        if (invuln <= 0) {
            if (boxes_overlap(x, y, 3, 3, ship_x + 2, ship_y + 2,
                              8, 8))
                return 1;
        }
    }

    /* --- colisoes com a nave --- */
    if (invuln <= 0) {
        for (i = 0; i < NENEMY; i++) {
            if (!enemy_on[i])
                continue;
            if (boxes_overlap(ship_x + 2, ship_y + 2, 8, 8,
                              enemy_x[i] + 2, enemy_y[i] + 2, 8, 8)) {
                enemy_on[i] = 0;
                if (quota_left > 0)
                    quota_left--;
                return 1;
            }
        }
        for (i = 0; i < NASTER; i++) {
            if (!aster_on[i])
                continue;
            if (boxes_overlap(ship_x + 2, ship_y + 2, 8, 8,
                              aster_x[i] + 1, aster_y[i] + 1, 8, 6))
                return 1;
        }
        if (builder_on) {
            if (boxes_overlap(ship_x + 2, ship_y + 2, 8, 8,
                              builder_x + 1, builder_y + 1, 10, 6))
                return 1;
        }
        for (i = 0; i < 3; i++) {
            if (!module_on[i])
                continue;
            if (boxes_overlap(ship_x + 2, ship_y + 2, 8, 8,
                              dock_x[i] + 1, dock_y[i] + 1, 10, 6))
                return 1;
        }
        if (boxes_overlap(ship_x + 2, ship_y + 2, 8, 8,
                          56, 95, 16, 16))
            return 1;
    }

    /* --- particulas --- */
    for (i = 0; i < NPART; i++) {
        if (part_life[i] <= 0)
            continue;
        part_life[i]--;
        part_x[i] += part_vx[i];
        part_y[i] += part_vy[i];
        if (part_x[i] < 2) part_x[i] = 2;
        if (part_x[i] > 124) part_x[i] = 124;
        if (part_y[i] < HUD_H + 1) part_y[i] = HUD_H + 1;
        if (part_y[i] > 188) part_y[i] = 188;
    }
    return 0;
}

static void briefing(void)
{
    const struct sector_def *sd = &sectors[sector_idx()];
    int i;
    draw_scene();
    rect_fast(14, 34, 100, 52, COL_GREEN);
    rect_fast(16, 36, 96, 48, COL_BLUE);
    draw_text(24, 40, "SETOR", COL_GREEN, 1);
    draw_num(46, 40, (unsigned int)sector_no, 1, COL_YELLOW);
    draw_text_c(48, sd->name, COL_YELLOW, 2);
    draw_text_c(62, sd->brief1, COL_GREEN, 1);
    draw_text_c(70, sd->brief2, COL_GREEN, 1);
    draw_text_c(78, "ESCUDO CAI SEM CACAS", COL_RED, 1);
    draw_entities();
    for (i = 0; i < 80; i++) {
        frame_wait();
        frame_no++;
    }
    erase_entities();
    draw_scene();
}

static void play_game(void)
{
    int prev_input = 0xFFFF;
    (void)prev_input;
    score = 0;
    lives = 3;
    sector_no = 1;
    level_no = 1;
    shots_fired = 0;
    kills_count = 0;
    deaths_count = 0;
    sectors_cleared = 0;
    dockings_count = 0;
    core_hits = 0;
    shield_hits = 0;
    extra_life_at = 8000;
    rng_state = (int)ticks | 1;
    setup_sector();
    briefing();

    while (lives > 0) {
        int input, dt, step, result = 0;
        unsigned int now = ticks;
        static unsigned int last_ticks;
        dt = (int)((now - last_ticks) / 12U);
        last_ticks = now;
        if (dt < 1) dt = 1;
        if (dt > 3) dt = 3;
        frame_no++;

        if (scene_dirty)
            draw_scene();
        input = read_input();
        erase_entities();
        if (core_dirty)
            draw_core();
        for (step = 0; step < dt; step++) {
            if (result == 0)
                result = update_world(input);
            if (invuln > 0)
                invuln--;
        }
        prev_input = input;

        if (result == 2) {                  /* setor vencido */
            int i;
            sectors_cleared++;
            add_score(1000 + sector_no * 250);
            explode(64, 103);
            draw_entities();
            draw_hud(0);
            sfx_start(6);
            for (i = 0; i < 55; i++) {
                erase_entities();
                {
                    int j;
                    for (j = 0; j < NPART; j++) {
                        if (part_life[j] > 0) {
                            part_life[j]--;
                            part_x[j] += part_vx[j];
                            part_y[j] += part_vy[j];
                        }
                    }
                }
                draw_entities();
                sfx_tick(1);
                frame_wait();
                frame_no++;
            }
            sound_off();
            sector_no++;
            if (sector_no > NSECTOR) {
                sector_no = 1;
                level_no++;
            }
            setup_sector();
            briefing();
            continue;
        }
        if (result == 1) {                  /* nave destruida */
            int i;
            lives--;
            deaths_count++;
            explode(ship_x + 6, ship_y + 6);
            draw_hud(0);
            sfx_start(4);
            for (i = 0; i < 40; i++) {
                erase_entities();
                {
                    int j;
                    for (j = 0; j < NPART; j++) {
                        if (part_life[j] > 0) {
                            part_life[j]--;
                            part_x[j] += part_vx[j];
                            part_y[j] += part_vy[j];
                        }
                    }
                }
                draw_entities();
                sfx_tick(1);
                frame_wait();
                frame_no++;
            }
            sound_off();
            if (lives <= 0)
                return;
            /* renasce embaixo, tiros inimigos limpos */
            for (i = 0; i < NESHOT; i++)
                eshot_on[i] = 0;
            ship_x8 = 58 << 3;
            ship_y8 = 168 << 3;
            ship_x = 58;
            ship_y = 168;
            ship_vx = 0;
            ship_vy = 0;
            facing_dir = 0;
            invuln = 120;
            scene_dirty = 1;
            continue;
        }
        draw_entities();
        draw_hud(0);
        sfx_tick(dt);
        frame_wait();
    }
}

/* ---------------- titulo e fim de jogo -------------------------- */
static void draw_title(void)
{
    sector_no = 1;
    level_no = 1;
    score = 0;
    lives = 3;
    setup_sector();
    draw_scene();
    rect_fast(0, 0, 128, HUD_H, COL_BLUE);
    rect_fast(10, 16, 108, 52, COL_BLUE);
    draw_text_c(20, "GALAXY", COL_RED, 3);
    draw_text_c(18, "GALAXY", COL_YELLOW, 3);
    draw_text_c(38, "MISSION", COL_RED, 3);
    draw_text_c(36, "MISSION", COL_YELLOW, 3);
    draw_text_c(56, "MC-1000 PL48", COL_GREEN, 1);
    {
        int i;
        for (i = 0; i < NASTER; i++)
            aster_on[i] = 0;
    }
    builder_on = 0;
    ship_x = 58;
    ship_y = 74;
    facing_dir = 0;
    invuln = 0;
    enemy_on[0] = 1;
    enemy_x[0] = 22;
    enemy_y[0] = 76;
    enemy_dir[0] = 2;
    enemy_on[1] = 1;
    enemy_x[1] = 94;
    enemy_y[1] = 76;
    enemy_dir[1] = 6;
    draw_entities();
    rect_fast(0, 128, 128, 52, COL_BLUE);
    draw_text_c(132, "8 DIRECOES COM INERCIA", COL_YELLOW, 1);
    draw_text_c(141, "DESTRUA CACAS E MODULOS", COL_GREEN, 1);
    draw_text_c(150, "SEM ESCUDO, ATAQUE O NUCLEO", COL_GREEN, 1);
    draw_text_c(159, "O P Q A MOVE - M ATIRA", COL_GREEN, 1);
    if (hi_score > 0) {
        draw_text(30, 170, "RECORDE", COL_GREEN, 1);
        draw_num(62, 170, hi_score, 5, COL_YELLOW);
    }
}

static void title_screen(void)
{
    int input, prev = 0xFFFF;
    draw_title();
    for (;;) {
        input = read_input();
        if (input & MOVE_FIRE) {
            if (!(prev & MOVE_FIRE)) {
                control_joystick_mode =
                    input_fire_joy && !input_fire_key;
                return;
            }
        }
        prev = input;
        frame_wait();
        frame_no++;
        if ((frame_no & 15) == 0) {
            rect_fast(8, 182, 112, 7, COL_BLUE);
            if ((frame_no >> 4) & 1)
                draw_text_c(183, "M TECLADO - FOGO JOYSTICK",
                            COL_YELLOW, 1);
        }
    }
}

static void game_over_screen(void)
{
    int input, prev = 0xFFFF;
    rect_fast(14, 52, 100, 84, COL_GREEN);
    rect_fast(16, 54, 96, 80, COL_BLUE);
    draw_text_c(64, "FIM DE JOGO", COL_RED, 2);
    draw_text_c(62, "FIM DE JOGO", COL_YELLOW, 2);
    draw_text(26, 86, "PONTOS", COL_GREEN, 1);
    draw_num(54, 86, score, 5, COL_YELLOW);
    draw_text(26, 96, "SETORES", COL_GREEN, 1);
    draw_num(58, 96, (unsigned int)sectors_cleared, 2, COL_YELLOW);
    draw_text(26, 106, "RECORDE", COL_GREEN, 1);
    draw_num(58, 106, hi_score, 5, COL_YELLOW);
    if (score >= hi_score) {
        if (score > 0)
            draw_text_c(118, "NOVO RECORDE!", COL_RED, 1);
    }
    draw_text_c(126, "FOGO VOLTA", COL_GREEN, 1);
    for (;;) {
        input = read_input();
        if (input & MOVE_FIRE) {
            if (!(prev & MOVE_FIRE))
                return;
        }
        prev = input;
        frame_wait();
        frame_no++;
    }
}

#define MC_PLAY    ((volatile unsigned char *)0x0104)
#define MC_PLAYMX  ((volatile unsigned char *)0x0105)
#define MC_HEAD    ((volatile unsigned char *)0x0106)
#define MC_RCRDPT  ((volatile unsigned int *)0x0109)
#define MC_RECORD  ((volatile unsigned char *)0x010B)
#define MC_KEY0    ((volatile unsigned char *)0x011B)
#define MC_JOB     ((volatile unsigned char *)0x0120)
#define MC_SCOREA  ((volatile unsigned char *)0x0123)
#define MC_SCOREB  ((volatile unsigned char *)0x0124)
#define MC_SHAPE0  ((volatile unsigned char *)0x0125)
#define MC_JOBM    ((volatile unsigned char *)0x0130)
#define MC_DSNAM   ((volatile unsigned int *)0x0163)
#define MC_DENAM   ((volatile unsigned int *)0x0165)

static void gaming_mode_init(void)
{
    int i;
    volatile unsigned char *page = (volatile unsigned char *)0x0100;
    for (i = 0; i < 256; i++)
        page[i] = 0xFF;             /* musica/shape/etc. desligados */
    *MC_PLAY = 0x01;
    *MC_PLAYMX = 0x01;
    *MC_HEAD = 0x00;
    *MC_RCRDPT = 0x010B;
    for (i = 0; i < 16; i++)
        MC_RECORD[i] = 0;
    for (i = 0; i < 4; i++)
        MC_KEY0[i] = 0xFF;
    *MC_JOB = 0xC9;                 /* RET */
    *MC_SCOREA = 0;
    *MC_SCOREB = 0;
    *MC_SHAPE0 = 0xFF;
    *MC_JOBM = 0xC9;                /* RET */
    page[0x39] = 0;
    page[0x42] = 0;
    page[0x4B] = 0;
    page[0x5E] = 0;
    *MC_DSNAM = 0x8000;
    *MC_DENAM = 0x8200;
}


int main(void)
{
    hi_score = 0;
    __asm__("\tdi\n");
    gaming_mode_init();
    z80_outp(0x80, 0x98);           /* MC6847 CG6, CSS=0 */
    ay_init();
    *(unsigned char *)0x0038 = 0xC3;
    *(unsigned int *)0x0039 = (unsigned int)tick_isr;
    ticks = 0;
    next_frame = 0;
    __asm__("\tei\n");
    for (;;) {
        title_screen();
        play_game();
        if (score > hi_score)
            hi_score = score;
        mirror_score();
        game_over_screen();
    }
    return 0;
}
