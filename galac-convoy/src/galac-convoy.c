/*
 * GALAC CONVOY MC-1000 - conversao homebrew para o CCE MC-1000
 * ------------------------------------------------------------
 * Recriacao ORIGINAL, escrita do zero em C (z88dk, alvo +mc1000),
 * a partir das descricoes publicas de Galac Convoy (PonyCa,
 * NEC PC-6001 Mode 1): escoltar um comboio de naves de carga que
 * atravessa a tela, atirando nos atacantes que se aproximam e
 * mergulham sobre os cargueiros. Cargueiro atingido e perdido;
 * pontos por atacante abatido e por carga que sai a salvo, em
 * ondas seguintes cada vez mais densas e rapidas. Nenhuma ROM foi
 * baixada e nenhum codigo, desenho ou som do original foi copiado;
 * sprites, cenario e sons sao originais, feitos para o MC-1000.
 * Sequencia 03 do conjunto "Jogos PC 6001 - MC 1000".
 * Credito: Preparado pelo Dr. Marcelo Coelho Silva, advogado
 * OAB-ES 28266.
 *
 * Motor reaproveitado dos portes anteriores (Freeway/H.E.R.O./
 * Pitfall! MC-1000, provados no MAME4droid do Marcelo):
 *  - Modo de jogo do MC-1000: fita principal -subtype=gaming
 *    (TLOAD, origem 0x0100, entrada 0x0200), pagina de variaveis
 *    0x0100-0x01FF reinicializada na partida, placar espelhado em
 *    MC_SCOREA/MC_SCOREB e IRQ da ROM NAO encadeada.
 *  - MC6847 em CG6: 128x192, 4 cores, VRAM em 0x8000, porta
 *    0x80 = 0x98 (CSS=0: verde/amarelo/azul/vermelho). CSS=0 e o
 *    certo para o espaco profundo: azul e o fundo estrelado,
 *    amarelo sao a escolta e os cargueiros, vermelho sao os
 *    atacantes e suas explosoes, verde sao conteineres, tiros e
 *    marcadores da rota. O CSS=1 (buff/ciano/magenta/laranja)
 *    daria fundo magenta e tiraria o azul do espaco e o verde.
 *  - Desenho incremental: cenario (estrelas + rota) desenhado uma
 *    vez por onda; dentro da onda so as entidades que mudam sao
 *    apagadas (save-under: bytes da VRAM sob o sprite guardados
 *    antes de desenhar e restaurados ao apagar, na ordem inversa
 *    do desenho) e redesenhadas.
 *  - AY-3-8910 direto, reg7 reescrito a cada varredura da matriz.
 *  - Joystick 1 em paralelo a linha Y1 (sobe=I, desce=Q,
 *    esquerda=Y, direita=1, fogo=9). Quem comeca escolhe o modo:
 *    fogo = joystick (Q desce); M/espaco = teclado (Q sobe,
 *    A desce, O/P lados, M/espaco atira). Sem isso Q geraria
 *    sobe+desce e cancelaria.
 *  - IRQ propria de 368 Hz so contando ticks; movimento
 *    compensado por dt (passos por quadro).
 *
 * Controles: mover a escolta nos quatro sentidos e atirar para
 * cima. Proteja os 5 cargueiros ate sairem pela direita.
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
#define NCARGO      5
#define CARGO_Y     54
#define NATK        6
#define NBOLT       3
#define NEBOLT      3
#define NEXP        4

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
/* ---------------- fonte 3x5 original ---------------- */

struct glyph { char ch; unsigned char rows[5]; };
static const struct glyph font[] = {
    {' ', {0,0,0,0,0}},
    {'0', {7,5,5,5,7}}, {'1', {2,6,2,2,7}}, {'2', {7,1,7,4,7}},
    {'3', {7,1,3,1,7}}, {'4', {5,5,7,1,1}}, {'5', {7,4,7,1,7}},
    {'6', {7,4,7,5,7}}, {'7', {7,1,2,2,2}}, {'8', {7,5,7,5,7}},
    {'9', {7,5,7,1,7}},
    {'A', {2,5,7,5,5}}, {'B', {6,5,6,5,6}}, {'J', {7,1,1,5,2}},
    {'C', {3,4,4,4,3}},
    {'D', {6,5,5,5,6}}, {'E', {7,4,6,4,7}}, {'F', {7,4,6,4,4}},
    {'G', {3,4,5,5,3}}, {'H', {5,5,7,5,5}}, {'I', {7,2,2,2,7}},
    {'L', {4,4,4,4,7}},
    {'M', {5,7,7,5,5}}, {'N', {5,7,7,7,5}}, {'O', {2,5,5,5,2}},
    {'P', {6,5,6,4,4}}, {'Q', {2,5,5,6,3}}, {'R', {6,5,6,5,5}},
    {'S', {3,4,2,1,6}}, {'T', {7,2,2,2,2}}, {'V', {5,5,5,5,2}}, {'Y', {5,5,2,2,2}}, {'-', {0,0,7,0,0}}, {'!', {2,2,2,0,2}}, {'U', {5,5,5,5,7}}, {':', {0,2,0,2,0}},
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

static const unsigned char spr_hero_run1[] = { 0x0F,0x05,0xFF,0x55,0x00,0x00,0x3F,0x15,0xFF,0x55,0xC0,0x40,0x03,0x01,0xFC,0x54,0x00,0x00,0x03,0x01,0xFC,0xF4,0x00,0x00,0x00,0x00,0xF0,0x50,0x00,0x00,0x0F,0x00,0xFF,0x00,0x00,0x00,0x3F,0x00,0xFF,0x00,0xC0,0x00,0x3F,0x10,0xFF,0x00,0xC0,0x40,0x0F,0x00,0xFF,0x00,0x00,0x00,0x03,0x03,0xFC,0xFC,0x00,0x00,0x0F,0x0F,0x0F,0x0F,0x00,0x00,0x3C,0x3C,0x03,0x03,0xC0,0xC0,0x3C,0x3C,0x00,0x00,0xF0,0xF0,0xF0,0xF0,0x00,0x00,0x30,0x30,0xF0,0x50,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00 }; /* 12x16 wb=3 */
static const unsigned char spr_hero_run2[] = { 0x0F,0x05,0xFF,0x55,0x00,0x00,0x3F,0x15,0xFF,0x55,0xC0,0x40,0x03,0x01,0xFC,0x54,0x00,0x00,0x03,0x01,0xFC,0xF4,0x00,0x00,0x00,0x00,0xF0,0x50,0x00,0x00,0x0F,0x00,0xFF,0x00,0x00,0x00,0x3F,0x00,0xFF,0x00,0xC0,0x00,0x3F,0x10,0xFF,0x00,0xC0,0x40,0x0F,0x00,0xFF,0x00,0x00,0x00,0x03,0x03,0xFC,0xFC,0x00,0x00,0x03,0x03,0xFC,0xFC,0x00,0x00,0x00,0x00,0xF0,0xF0,0x00,0x00,0x03,0x03,0x0C,0x0C,0x00,0x00,0x0C,0x0C,0x03,0x03,0x00,0x00,0x3C,0x14,0x03,0x01,0xC0,0x40,0x00,0x00,0x00,0x00,0x00,0x00 }; /* 12x16 wb=3 */
static const unsigned char spr_hero_jump[] = { 0x0F,0x05,0xFF,0x55,0x00,0x00,0x3F,0x15,0xFF,0x55,0xC0,0x40,0x03,0x01,0xFC,0x54,0x00,0x00,0x03,0x01,0xFC,0xF4,0x00,0x00,0x00,0x00,0xF0,0x50,0x00,0x00,0x0F,0x00,0xFF,0x00,0x00,0x00,0x3F,0x00,0xFF,0x00,0xC0,0x00,0x3F,0x10,0xFF,0x00,0xC0,0x40,0x0F,0x00,0xFF,0x00,0x00,0x00,0x03,0x03,0xFC,0xFC,0x00,0x00,0x0F,0x0F,0x0F,0x0F,0x00,0x00,0x3C,0x3C,0x03,0x03,0xC0,0xC0,0xF0,0xF0,0x00,0x00,0xF0,0xF0,0xF0,0x50,0x00,0x00,0xF0,0x50,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00 }; /* 12x16 wb=3 */
static const unsigned char spr_log[] = { 0x0F,0x0F,0xFF,0xFF,0x00,0x00,0x3F,0x35,0xFF,0x55,0xC0,0xC0,0xFF,0xDD,0xFF,0x57,0xF0,0x70,0xFF,0xDD,0xFF,0x57,0xF0,0x70,0x3F,0x35,0xFF,0x55,0xC0,0xC0,0x0F,0x0F,0xFF,0xFF,0x00,0x00 }; /* 12x6 wb=3 */
static const unsigned char spr_scorpion[] = { 0xC0,0xC0,0x00,0x00,0x0C,0x0C,0xF0,0xF0,0x00,0x00,0x0F,0x0F,0x3C,0x3C,0x3C,0x3C,0x3C,0x3C,0x0F,0x0F,0xFF,0xFF,0xF0,0xF0,0x3F,0x3F,0xFF,0xFF,0xFC,0xFC,0xF3,0xF3,0xFF,0xFF,0xCF,0xCF,0xC3,0xC3,0x3C,0x3C,0xC3,0xC3,0x00,0x00,0xC3,0xC3,0x00,0x00 }; /* 12x8 wb=3 */
static const unsigned char spr_snake[] = { 0x00,0x00,0xFC,0x00,0x00,0x00,0x03,0x00,0xFF,0xC0,0x00,0x00,0x00,0x00,0xFC,0x00,0x00,0x00,0x03,0x00,0xC0,0x00,0x00,0x00,0x0F,0x00,0xFF,0x00,0x00,0x00,0x3F,0x00,0xFF,0x00,0xF0,0x00,0xFF,0x00,0xFF,0x00,0xFC,0x00,0x3C,0x3C,0xF3,0xF3,0xC0,0xC0 }; /* 12x8 wb=3 */
static const unsigned char spr_fire1[] = { 0x00,0x00,0x30,0x30,0x00,0x00,0x00,0x00,0xFC,0xFC,0x00,0x00,0x03,0x03,0xFF,0xDF,0x00,0x00,0x0F,0x0F,0xFF,0x57,0xC0,0xC0,0x0F,0x0D,0xFF,0x57,0x00,0x00,0x0F,0x0D,0xFF,0x55,0xC0,0xC0,0x3F,0x3D,0xFF,0x55,0xF0,0xF0,0x3F,0x3F,0xFF,0xFF,0xF0,0xF0 }; /* 12x8 wb=3 */
static const unsigned char spr_croc_closed[] = { 0x0F,0x00,0xFF,0x00,0xF0,0x00,0x00,0x00,0x3F,0x00,0xFF,0x00,0xFF,0x00,0x00,0x00,0xFF,0x04,0xFF,0x00,0xFF,0x00,0xF0,0x00,0xFF,0x00,0xFF,0x00,0xFF,0x00,0xF0,0x00,0x3F,0x15,0xFF,0x55,0xFC,0x54,0x00,0x00,0x0F,0x00,0xFF,0x00,0xF0,0x00,0x00,0x00 }; /* 16x6 wb=4 */
static const unsigned char spr_croc_open[] = { 0x0F,0x00,0xFF,0x00,0xF0,0x00,0x00,0x00,0x3F,0x00,0xFF,0x00,0xFF,0x00,0x00,0x00,0xFF,0x04,0xFF,0x00,0xFF,0x00,0xF0,0x00,0x3F,0x3F,0xFF,0xFF,0xFF,0xFF,0x00,0x00,0x33,0x11,0x33,0x11,0x30,0x10,0x00,0x00,0x0F,0x00,0xFF,0x00,0xF0,0x00,0x00,0x00 }; /* 16x6 wb=4 */
static const unsigned char spr_tre_bag[] = { 0x03,0x01,0xC0,0x40,0x00,0x00,0x0F,0x07,0xF0,0xD0,0x00,0x00,0x3F,0x15,0xFC,0x54,0x00,0x00,0xFF,0x55,0xFF,0x55,0x00,0x00,0xFF,0x5D,0xFF,0x75,0x00,0x00,0xFF,0x55,0xFF,0x55,0x00,0x00,0x3F,0x15,0xFC,0x54,0x00,0x00,0x0F,0x05,0xF0,0x50,0x00,0x00 }; /* 12x8 wb=3 */
static const unsigned char spr_tre_silver[] = { 0x0F,0x0A,0xFF,0xAA,0x00,0x00,0x3F,0x26,0xFF,0xA9,0xC0,0x80,0xFF,0xAA,0xFF,0xAA,0xF0,0xA0,0xFF,0x9A,0xFF,0xAA,0xF0,0x60,0xFF,0xAA,0xFF,0xAA,0xF0,0xA0,0x3F,0x2A,0xFF,0xAA,0xC0,0x80,0x0F,0x0A,0xFF,0xAA,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00 }; /* 12x8 wb=3 */
static const unsigned char spr_tre_gold[] = { 0x0F,0x05,0xFF,0x55,0x00,0x00,0x3F,0x1D,0xFF,0x57,0xC0,0x40,0xFF,0x55,0xFF,0x55,0xF0,0x50,0xFF,0x75,0xFF,0x55,0xF0,0xD0,0xFF,0x55,0xFF,0x55,0xF0,0x50,0x3F,0x15,0xFF,0x55,0xC0,0x40,0x0F,0x05,0xFF,0x55,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00 }; /* 12x8 wb=3 */
static const unsigned char spr_tre_ring[] = { 0x00,0x00,0xF0,0x50,0x00,0x00,0x03,0x01,0xFC,0xA4,0x00,0x00,0x00,0x00,0xF0,0x50,0x00,0x00,0x0F,0x05,0xFF,0x55,0x00,0x00,0x3C,0x14,0x03,0x01,0xC0,0x40,0xF0,0x50,0x00,0x00,0xF0,0x50,0xF0,0x50,0x00,0x00,0xF0,0x50,0x3C,0x14,0x03,0x01,0xC0,0x40,0x0F,0x05,0xFF,0x55,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00 }; /* 12x10 wb=3 */
/* sprites originais 12 px (mascara,dado por byte) */
static const unsigned char spr_cargo[] = { 0x00,0x00,0xFF,0x00,0x00,0x00,0x0F,0x00,0xFF,0x00,0xF0,0x00,0x3F,0x14,0xFF,0x14,0xFC,0x14,0xFF,0x55,0xFF,0x55,0xFC,0x5C,0xFF,0x77,0xFF,0x77,0xFF,0x77,0xFF,0x55,0xFF,0x55,0xFC,0x5C,0x3C,0x14,0x3C,0x14,0x3C,0x14,0x0C,0x0C,0x00,0x00,0x30,0x30 }; /* 12x8 wb=3 */
static const unsigned char spr_escort[] = { 0x00,0x00,0x3C,0x14,0x00,0x00,0x00,0x00,0x3C,0x14,0x00,0x00,0x00,0x00,0xFF,0x41,0x00,0x00,0x00,0x00,0xFF,0x41,0x00,0x00,0x03,0x01,0xFF,0x55,0xC0,0x40,0x0F,0x05,0xFF,0x00,0xF0,0x50,0x3F,0x15,0xFF,0x00,0xFC,0x54,0xF3,0x51,0xFF,0x55,0xCF,0x45,0xC0,0xC0,0xFF,0x7D,0x03,0x03,0x00,0x00,0xC3,0xC3,0x00,0x00 }; /* 12x10 wb=3 */
static const unsigned char spr_attacker[] = { 0xC0,0xC0,0x00,0x00,0x03,0x03,0xF0,0xF0,0x00,0x00,0x0F,0x0F,0x3F,0x3F,0x00,0x00,0xFC,0xFC,0x0F,0x0F,0xFF,0x55,0xF0,0xF0,0x03,0x03,0xFF,0xD7,0xC0,0xC0,0x00,0x00,0xFF,0xFF,0x00,0x00,0x00,0x00,0x3C,0x3C,0x00,0x00,0x00,0x00,0x3C,0x14,0x00,0x00 }; /* 12x8 wb=3 */
static const unsigned char spr_attacker2[] = { 0x00,0x00,0x00,0x00,0x00,0x00,0x3C,0x3C,0x00,0x00,0x3C,0x3C,0x0F,0x0F,0xC3,0xC3,0xF0,0xF0,0x03,0x03,0xFF,0x55,0xC0,0xC0,0x03,0x03,0xFF,0xD7,0xC0,0xC0,0x00,0x00,0xFF,0xFF,0x00,0x00,0x00,0x00,0x3C,0x3C,0x00,0x00,0x00,0x00,0x3C,0x14,0x00,0x00 }; /* 12x8 wb=3 */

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
 * Canal A: efeitos. Ruido no canal C: explosoes.
 * Mixer 0x5C: IOA saida (bit6=1), IOB entrada (bit7=0), tom A
 * ligado, tons B/C desligados, ruido so no C. A varredura da
 * matriz reescreve este mesmo valor no reg7. */

static int sfx_frames;
static int sfx_kind; /*1 pulo 2 tesouro 3 tombo 4 morte 5 tronco 6 respingo 7 vitoria*/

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


/* ---------------- efeitos sonoros (AY, canal A + ruido C) ------- */
static void sfx_start(int kind)
{
    /* 1 tiro 2 explosao 3 carga salva 4 morte 5 onda limpa
       6 cargueiro perdido */
    sfx_kind = kind;
    sfx_frames = (kind == 1) ? 7 : (kind == 2) ? 24 :
                 (kind == 3) ? 30 : (kind == 4) ? 44 :
                 (kind == 5) ? 56 : 36;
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
        ay_tone(0, 90 + (7 - sfx_frames) * 42, 9);      /* tiro */
    } else if (sfx_kind == 2) {
        ay_noise(6, 12);                                /* explosao */
        ay_tone(0, 320 + (24 - sfx_frames) * 10, 7);
    } else if (sfx_kind == 3) {
        ay_tone(0, 255 - ((30 - sfx_frames) / 8) * 42, 11);
    } else if (sfx_kind == 4) {
        ay_noise(10, 11);
        ay_tone(0, 110 + (44 - sfx_frames) * 13, 12);   /* morte */
    } else if (sfx_kind == 5) {
        ay_tone(0, 255 - ((56 - sfx_frames) / 12) * 34, 11);
    } else {
        ay_tone(0, 200 + (36 - sfx_frames) * 9, 11);    /* carga perdida */
        ay_noise(12, 8);
    }
}

/* ---------------- estado exposto (smoke test le pelo .map) ------- */
int player_x, player_y;
unsigned int score;
int lives;
int wave;
int cargo_alive;                /* cargueiros ainda navegando */
int cargo_saved;                /* total salvo na partida */
int kills;
int shots_fired;
int convoy_lead_x;              /* x do cargueiro da frente */
int cargo_x[NCARGO];
int cargo_state[NCARGO];        /* 0 navegando 1 salvo 2 destruido */
unsigned char atk_x[NATK], atk_y[NATK];
unsigned char atk_state[NATK];  /* 0 fora 1 aproximacao 2 mergulho */

static unsigned int hi_score;
static int frame_no;
static unsigned int rng;
static int invuln;
static int player_dead;
static int fire_cool;
static int spawn_timer;
static int convoy_acc;
static int saved_this_wave;
static unsigned char atk_target[NATK]; /* 255 = mira a escolta */
static unsigned char atk_timer[NATK];
static unsigned char bolt_x[NBOLT], bolt_y[NBOLT], bolt_on[NBOLT];
static unsigned char ebolt_x[NEBOLT], ebolt_y[NEBOLT], ebolt_on[NEBOLT];
static signed char ebolt_vx[NEBOLT];
static unsigned char exp_x[NEXP], exp_y[NEXP], exp_t[NEXP];

static int rand8(void)
{
    rng = rng * 25173U + 13849U;
    return (int)(rng >> 8) & 0xFF;
}

static void add_score(int points)
{
    score = (unsigned int)((int)score + points);
    if (score > 60000U)
        score = 60000U;
}

static void mirror_score(void)
{
    *(volatile unsigned char *)0x0123 =
        (unsigned char)(score / 10 > 255 ? 255 : score / 10);
    *(volatile unsigned char *)0x0124 =
        (unsigned char)(hi_score / 10 > 255 ? 255 : hi_score / 10);
}

/* save-under: bytes da VRAM sob cada entidade, restaurados ao
 * apagar na ordem inversa do desenho (desenho incremental).
 * Slots: 0-4 cargueiros, 5-10 atacantes, 11-13 tiros da escolta,
 * 14-16 tiros inimigos, 17 escolta, 18-21 explosoes. */
#define NSAVE 22
/* pool justo: slots 0-10 guardam 8 linhas, 11-16 guardam 6,
 * 17-21 guardam 10 (4 bytes por linha) */
static unsigned char save_pool[11 * 32 + 6 * 24 + 5 * 40];
static unsigned char save_bx[NSAVE], save_y[NSAVE], save_h[NSAVE];

static unsigned char *save_buf(int slot)
{
    if (slot < 11)
        return save_pool + slot * 32;
    if (slot < 17)
        return save_pool + 352 + (slot - 11) * 24;
    return save_pool + 496 + (slot - 17) * 40;
}

static void save_under(int slot, int x, int y, int h)
{
    int bx = x >> 2, r;
    unsigned char *dst = save_buf(slot);
    const unsigned char *src;
    if (bx < 0) bx = 0;
    if (bx > 28) bx = 28;
    if (y < 0) y = 0;
    if (y + h > 192) h = 192 - y;
    save_bx[slot] = (unsigned char)bx;
    save_y[slot] = (unsigned char)y;
    save_h[slot] = (unsigned char)h;
    src = (const unsigned char *)(0x8000 + y * 32 + bx);
    for (r = 0; r < h; r++, src += 32, dst += 4) {
        dst[0] = src[0]; dst[1] = src[1];
        dst[2] = src[2]; dst[3] = src[3];
    }
}

static void restore_under(int slot)
{
    int r;
    unsigned char *dst;
    const unsigned char *src = save_buf(slot);
    if (!save_h[slot])
        return;
    dst = (unsigned char *)(0x8000 + save_y[slot] * 32 +
                            save_bx[slot]);
    for (r = 0; r < save_h[slot]; r++, dst += 32, src += 4) {
        dst[0] = src[0]; dst[1] = src[1];
        dst[2] = src[2]; dst[3] = src[3];
    }
    save_h[slot] = 0;
}

/* sprite com recorte nas bordas (cargueiro entrando/saindo):
 * dentro da tela usa o blit rapido; encostado na borda, plota
 * pixel a pixel so a parte visivel. */
static void draw_sprite(int x, int y, int wb, int h,
                        const unsigned char *spr)
{
    int px, py;
    if (x >= 0 && x <= 128 - wb * 4) {
        blit_sprite(x, y, wb, h, spr, 0);
        return;
    }
    for (py = 0; py < h; py++)
        for (px = 0; px < wb * 4; px++) {
            int sx = x + px;
            const unsigned char *cell;
            int shift;
            if (sx < 0 || sx >= 128)
                continue;
            cell = spr + (py * wb + (px >> 2)) * 2;
            shift = 6 - (px & 3) * 2;
            if ((cell[0] >> shift) & 3)
                plot(sx, y + py,
                     (unsigned char)((cell[1] >> shift) & 3));
        }
}

/* ---------------- cenario e HUD ---------------- */
static int hud_score, hud_wave, hud_lives;
static signed char hud_cargo[NCARGO];

static void draw_hud(int force)
{
    int i;
    if (force) {
        rect_fast(0, 0, 128, HUD_H, COL_BLUE);
        rect_fast(0, HUD_H - 1, 128, 1, COL_GREEN);
        draw_text(2, 2, "PONTOS", COL_GREEN, 1);
        draw_text(2, 8, "ONDA", COL_GREEN, 1);
        draw_text(66, 2, "VIDAS", COL_GREEN, 1);
        draw_text(66, 8, "CARGA", COL_GREEN, 1);
        hud_score = hud_wave = hud_lives = -1;
        for (i = 0; i < NCARGO; i++)
            hud_cargo[i] = -1;
    }
    if ((int)score != hud_score) {
        hud_score = (int)score;
        rect_fast(28, 2, 20, 5, COL_BLUE);
        draw_num(28, 2, score, 5, COL_YELLOW);
        mirror_score();
    }
    if (wave != hud_wave) {
        hud_wave = wave;
        rect_fast(28, 8, 12, 5, COL_BLUE);
        draw_num(28, 8, (unsigned int)wave, 2, COL_YELLOW);
    }
    if (lives != hud_lives) {
        hud_lives = lives;
        rect_fast(88, 1, 20, 6, COL_BLUE);
        for (i = 0; i < lives && i < 3; i++) {
            rect_fast(88 + i * 6, 2, 4, 2, COL_YELLOW);
            rect_fast(88 + i * 6, 4, 4, 2, COL_GREEN);
        }
    }
    for (i = 0; i < NCARGO; i++)
        if (cargo_state[i] != hud_cargo[i]) {
            unsigned char c = cargo_state[i] == 0 ? COL_YELLOW :
                              cargo_state[i] == 1 ? COL_GREEN
                                                  : COL_RED;
            hud_cargo[i] = cargo_state[i];
            rect_fast(88 + i * 6, 8, 4, 4, c);
        }
}

/* espaco estrelado + marcadores da rota do comboio: desenhado
 * uma vez por onda; as entidades restauram o fundo via save-under */
static void draw_scene(void)
{
    int i, x;
    unsigned int s = 0xACE1U;
    rect_fast(0, HUD_H, 128, 192 - HUD_H, COL_BLUE);
    for (i = 0; i < 80; i++) {
        int sx, sy;
        unsigned char c;
        s = s * 25173U + 13849U;
        sx = (int)(s >> 8) & 127;
        s = s * 25173U + 13849U;
        sy = HUD_H + 2 + ((int)(s >> 8) % 172);
        c = (i % 5 == 0) ? COL_RED :
            (i % 3 == 0) ? COL_YELLOW : COL_GREEN;
        plot(sx, sy, c);
    }
    for (x = 2; x < 128; x += 8) {      /* rota do comboio */
        plot(x, CARGO_Y - 5, COL_GREEN);
        plot(x, CARGO_Y + 12, COL_GREEN);
    }
    draw_hud(1);
}

/* ---------------- entidades: apagar / desenhar ------------------- */
static void erase_entities(void)
{
    int i;
    restore_under(17);                          /* escolta */
    for (i = NBOLT - 1; i >= 0; i--)
        restore_under(11 + i);                  /* tiros da escolta */
    for (i = NEBOLT - 1; i >= 0; i--)
        restore_under(14 + i);                  /* tiros inimigos */
    for (i = NEXP - 1; i >= 0; i--)
        restore_under(18 + i);                  /* explosoes */
    for (i = NATK - 1; i >= 0; i--)
        restore_under(5 + i);                   /* atacantes */
    for (i = NCARGO - 1; i >= 0; i--)
        restore_under(i);                       /* cargueiros */
}

static void draw_entities(void)
{
    int i;
    for (i = 0; i < NCARGO; i++)
        if (cargo_state[i] == 0 && cargo_x[i] > -12 &&
            cargo_x[i] < 128) {
            save_under(i, cargo_x[i] - 1, CARGO_Y, 8);
            draw_sprite(cargo_x[i], CARGO_Y, 3, 8, spr_cargo);
        }
    for (i = 0; i < NATK; i++)
        if (atk_state[i] != 0) {
            save_under(5 + i, atk_x[i] - 1, atk_y[i], 8);
            draw_sprite(atk_x[i], atk_y[i], 3, 8,
                        ((frame_no >> 2) & 1) ? spr_attacker
                                              : spr_attacker2);
        }
    for (i = 0; i < NEXP; i++)
        if (exp_t[i] > 0) {
            int r = (14 - exp_t[i]) / 2;
            if (r < 1) r = 1;
            if (r > 6) r = 6;
            save_under(18 + i, exp_x[i] - 7, exp_y[i] - 1, 10);
            rect_fast(exp_x[i] + 5 - r, exp_y[i] + 3, r * 2, 2,
                      COL_RED);
            rect_fast(exp_x[i] + 5, exp_y[i] + 4 - r, 2, r * 2,
                      COL_YELLOW);
            rect_fast(exp_x[i] + 4, exp_y[i] + 3, 4, 2, COL_YELLOW);
        }
    for (i = 0; i < NEBOLT; i++)
        if (ebolt_on[i]) {
            save_under(14 + i, ebolt_x[i] - 1, ebolt_y[i], 5);
            rect_fast(ebolt_x[i], ebolt_y[i], 2, 5, COL_RED);
            rect_fast(ebolt_x[i], ebolt_y[i] + 3, 2, 2, COL_YELLOW);
        }
    for (i = 0; i < NBOLT; i++)
        if (bolt_on[i]) {
            save_under(11 + i, bolt_x[i] - 1, bolt_y[i], 6);
            rect_fast(bolt_x[i], bolt_y[i], 2, 6, COL_GREEN);
            rect_fast(bolt_x[i], bolt_y[i], 2, 2, COL_YELLOW);
        }
    if (!player_dead && !(invuln > 0 && ((frame_no >> 2) & 1))) {
        save_under(17, player_x - 1, player_y, 10);
        draw_sprite(player_x, player_y, 3, 10, spr_escort);
    }
}

static int boxes_overlap(int x1, int y1, int w1, int h1,
                         int x2, int y2, int w2, int h2)
{
    return x1 < x2 + w2 && x2 < x1 + w1 &&
           y1 < y2 + h2 && y2 < y1 + h1;
}

static void spawn_explosion(int x, int y)
{
    int i;
    for (i = 0; i < NEXP; i++)
        if (exp_t[i] <= 0) {
            exp_x[i] = x;
            exp_y[i] = y;
            exp_t[i] = 14;
            return;
        }
}

/* ---------------- onda / comboio / atacantes --------------------- */
static void start_wave(void)
{
    int i;
    for (i = 0; i < NCARGO; i++) {
        cargo_x[i] = -14 - i * 22;
        cargo_state[i] = 0;
    }
    cargo_alive = NCARGO;
    saved_this_wave = 0;
    convoy_acc = 0;
    convoy_lead_x = cargo_x[0];
    for (i = 0; i < NATK; i++)
        atk_state[i] = 0;
    for (i = 0; i < NBOLT; i++)
        bolt_on[i] = 0;
    for (i = 0; i < NEBOLT; i++)
        ebolt_on[i] = 0;
    for (i = 0; i < NEXP; i++)
        exp_t[i] = 0;
    spawn_timer = 50;
    draw_scene();
}

static unsigned char pick_target(void)
{
    int i, start = rand8() % NCARGO;
    for (i = 0; i < NCARGO; i++) {
        int idx = (start + i) % NCARGO;
        if (cargo_state[idx] == 0)
            return (unsigned char)idx;
    }
    return 255;                         /* sem carga: mira a escolta */
}

static void spawn_attacker(void)
{
    int i, active = 0, max_active = 2 + wave;
    if (max_active > NATK)
        max_active = NATK;
    for (i = 0; i < NATK; i++)
        if (atk_state[i] != 0)
            active++;
    if (active >= max_active)
        return;
    for (i = 0; i < NATK; i++)
        if (atk_state[i] == 0) {
            atk_state[i] = 1;           /* aproximacao */
            atk_x[i] = 4 + (rand8() & 111);
            atk_y[i] = HUD_H + 2;
            atk_timer[i] = 0;
            atk_target[i] = pick_target();
            return;
        }
}

static void fire_ebolt(int x, int y)
{
    int i;
    for (i = 0; i < NEBOLT; i++)
        if (!ebolt_on[i]) {
            ebolt_on[i] = 1;
            ebolt_x[i] = x;
            ebolt_y[i] = y;
            ebolt_vx[i] = player_x + 6 > x + 1 ? 1 :
                          player_x + 6 < x - 1 ? -1 : 0;
            return;
        }
}

/* devolve: 0 normal, 1 escolta destruida */
static int update_world(int input)
{
    int i, j;

    /* escolta */
    if (!player_dead) {
        if (input & MOVE_LEFT)  player_x -= 2;
        if (input & MOVE_RIGHT) player_x += 2;
        if (input & MOVE_UP)    player_y -= 2;
        if (input & MOVE_DOWN)  player_y += 2;
        if (player_x < 1) player_x = 1;
        if (player_x > 115) player_x = 115;
        if (player_y < 84) player_y = 84;
        if (player_y > 178) player_y = 178;
        if (fire_cool > 0)
            fire_cool--;
        if ((input & MOVE_FIRE) && fire_cool <= 0) {
            for (i = 0; i < NBOLT; i++)
                if (!bolt_on[i]) {
                    bolt_on[i] = 1;
                    bolt_x[i] = player_x + 5;
                    bolt_y[i] = player_y - 6;
                    shots_fired++;
                    fire_cool = 7;
                    sfx_start(1);
                    break;
                }
        }
    }

    /* comboio atravessando a tela */
    convoy_acc += 11 + wave;
    if (convoy_acc >= 32) {
        convoy_acc -= 32;
        for (i = 0; i < NCARGO; i++)
            if (cargo_state[i] == 0) {
                cargo_x[i]++;
                if (cargo_x[i] >= 128) {
                    cargo_state[i] = 1;         /* saiu a salvo */
                    cargo_alive--;
                    cargo_saved++;
                    saved_this_wave++;
                    add_score(200);
                    sfx_start(3);
                }
            }
    }
    convoy_lead_x = cargo_x[0];

    /* surgimento de atacantes */
    if (spawn_timer > 0)
        spawn_timer--;
    else {
        int interval = 66 - wave * 5;
        spawn_attacker();
        spawn_timer = interval < 26 ? 26 : interval;
    }

    /* atacantes: aproximacao por cima, depois mergulho */
    for (i = 0; i < NATK; i++) {
        int tx, ty;
        if (atk_state[i] == 0)
            continue;
        if (atk_target[i] != 255 &&
            cargo_state[atk_target[i]] != 0)
            atk_target[i] = pick_target();
        if (atk_target[i] != 255) {
            tx = cargo_x[atk_target[i]];
            ty = CARGO_Y;
        } else {
            tx = player_x;
            ty = player_y;
        }
        atk_timer[i]++;
        if (atk_state[i] == 1) {
            int cruise_y = HUD_H + 8 + (i % 3) * 7;
            if (atk_y[i] < cruise_y)
                atk_y[i]++;
            if (atk_x[i] < tx - 1) atk_x[i] += 2;
            else if (atk_x[i] > tx + 1) atk_x[i] -= 2;
            if (atk_timer[i] > 40 &&
                atk_x[i] >= tx - 4 && atk_x[i] <= tx + 4)
                atk_state[i] = 2;
            else if (atk_timer[i] > 130)
                atk_state[i] = 2;
            if (atk_state[i] == 2)
                atk_timer[i] = 0;
        } else {
            int fast_after = 16 - wave * 2;
            if (fast_after < 6)
                fast_after = 6;
            atk_y[i] += atk_timer[i] > fast_after ? 2 : 1;
            if ((atk_timer[i] & 1) == 0) {
                if (atk_x[i] < tx) atk_x[i]++;
                else if (atk_x[i] > tx) atk_x[i]--;
            }
            if (atk_y[i] > ty + 26 && atk_target[i] != 255)
                atk_target[i] = 255;   /* passou: ameaca a escolta */
            if (atk_y[i] > 186) {       /* volta por cima */
                atk_state[i] = 1;
                atk_y[i] = HUD_H + 2;
                atk_x[i] = 4 + (rand8() & 111);
                atk_timer[i] = 0;
                atk_target[i] = pick_target();
                continue;
            }
            if ((rand8() & 63) < 1 + wave && atk_y[i] < player_y - 20)
                fire_ebolt(atk_x[i] + 5, atk_y[i] + 8);
        }
        if (atk_x[i] < 1) atk_x[i] = 1;
        if (atk_x[i] > 115) atk_x[i] = 115;
    }

    /* tiros */
    for (i = 0; i < NBOLT; i++)
        if (bolt_on[i]) {
            bolt_y[i] -= 4;
            if (bolt_y[i] < HUD_H)
                bolt_on[i] = 0;
        }
    for (i = 0; i < NEBOLT; i++)
        if (ebolt_on[i]) {
            ebolt_y[i] += 3;
            if ((frame_no & 1) == 0)
                ebolt_x[i] += ebolt_vx[i];
            if (ebolt_y[i] > 188 || ebolt_x[i] < 0 ||
                ebolt_x[i] > 126)
                ebolt_on[i] = 0;
        }
    for (i = 0; i < NEXP; i++)
        if (exp_t[i] > 0)
            exp_t[i]--;

    /* tiro da escolta x atacante */
    for (i = 0; i < NBOLT; i++)
        if (bolt_on[i])
            for (j = 0; j < NATK; j++)
                if (atk_state[j] != 0 &&
                    boxes_overlap(bolt_x[i], bolt_y[i], 2, 6,
                                  atk_x[j] + 1, atk_y[j], 10, 8)) {
                    bolt_on[i] = 0;
                    atk_state[j] = 0;
                    kills++;
                    add_score(100);
                    spawn_explosion(atk_x[j], atk_y[j]);
                    sfx_start(2);
                    break;
                }

    /* atacante x cargueiro: a carga e perdida */
    for (i = 0; i < NATK; i++)
        if (atk_state[i] != 0)
            for (j = 0; j < NCARGO; j++)
                if (cargo_state[j] == 0 && cargo_x[j] > -10 &&
                    boxes_overlap(atk_x[i] + 2, atk_y[i] + 2, 8, 6,
                                  cargo_x[j] + 1, CARGO_Y + 1,
                                  10, 6)) {
                    atk_state[i] = 0;
                    cargo_state[j] = 2;
                    cargo_alive--;
                    spawn_explosion(cargo_x[j], CARGO_Y);
                    sfx_start(6);
                    break;
                }

    /* atacante / tiro inimigo x escolta */
    if (!player_dead && invuln <= 0) {
        for (i = 0; i < NATK; i++)
            if (atk_state[i] != 0 &&
                boxes_overlap(atk_x[i] + 2, atk_y[i] + 2, 8, 6,
                              player_x + 2, player_y + 2, 8, 8)) {
                atk_state[i] = 0;
                spawn_explosion(player_x, player_y);
                return 1;
            }
        for (i = 0; i < NEBOLT; i++)
            if (ebolt_on[i] &&
                boxes_overlap(ebolt_x[i], ebolt_y[i], 2, 5,
                              player_x + 2, player_y + 2, 8, 8)) {
                ebolt_on[i] = 0;
                spawn_explosion(player_x, player_y);
                return 1;
            }
    }
    return 0;
}

static int wave_resolved(void)
{
    int i;
    for (i = 0; i < NCARGO; i++)
        if (cargo_state[i] == 0)
            return 0;
    return 1;
}

static void banner(const char *line1, const char *line2, int frames)
{
    int i;
    erase_entities();
    draw_entities();
    rect_fast(14, 78, 100, 36, COL_GREEN);
    rect_fast(16, 80, 96, 32, COL_BLUE);
    draw_text_c(86, line1, COL_YELLOW, 2);
    if (line2)
        draw_text_c(102, line2, COL_GREEN, 1);
    for (i = 0; i < frames; i++) {
        sfx_tick(1);
        frame_wait();
        frame_no++;
    }
    draw_scene();
}

/* joga uma partida; devolve quando vidas acabam */
static void play_game(void)
{
    int prev_input = 0xFFFF;
    unsigned int last_ticks = ticks;
    char wave_line[12];

    score = 0;
    lives = 3;
    wave = 1;
    kills = 0;
    shots_fired = 0;
    cargo_saved = 0;
    player_x = 58;
    player_y = 164;
    player_dead = 0;
    invuln = 60;
    fire_cool = 0;
    rng = (unsigned int)(ticks * 7U + 0x1234U);
    start_wave();
    wave_line[0] = 'O'; wave_line[1] = 'N'; wave_line[2] = 'D';
    wave_line[3] = 'A'; wave_line[4] = ' ';
    wave_line[5] = (char)('0' + wave / 10);
    wave_line[6] = (char)('0' + wave % 10);
    wave_line[7] = 0;
    banner(wave_line, "PROTEJA O COMBOIO", 42);
    last_ticks = ticks;
    prev_input = 0xFFFF;

    while (lives > 0) {
        int input, dt, step, result = 0;
        unsigned int now = ticks;
        dt = (int)((now - last_ticks) / 12U);
        last_ticks = now;
        if (dt < 1) dt = 1;
        if (dt > 3) dt = 3;
        frame_no++;
        input = read_input();
        erase_entities();
        for (step = 0; step < dt && result == 0; step++) {
            result = update_world(input);
            if (invuln > 0)
                invuln--;
        }
        prev_input = input;
        (void)prev_input;

        if (result == 1) {              /* escolta destruida */
            int i;
            lives--;
            player_dead = 1;
            draw_entities();
            draw_hud(0);
            sfx_start(4);
            for (i = 0; i < 42; i++) {
                erase_entities();
                for (step = 0; step < NEXP; step++)
                    if (exp_t[step] > 0)
                        exp_t[step]--;
                draw_entities();
                sfx_tick(1);
                frame_wait();
                frame_no++;
            }
            sound_off();
            if (lives <= 0)
                return;
            player_x = 58;
            player_y = 164;
            player_dead = 0;
            invuln = 100;
            for (i = 0; i < NEBOLT; i++)
                ebolt_on[i] = 0;
            draw_scene();
            last_ticks = ticks;
            continue;
        }

        draw_entities();
        draw_hud(0);
        sfx_tick(dt);
        frame_wait();

        if (wave_resolved()) {
            if (saved_this_wave == 0) {
                /* comboio inteiro perdido: perde vida, repete */
                lives--;
                draw_hud(0);
                sfx_start(6);
                banner("PERDIDO", "COMBOIO INTEIRO PERDIDO", 52);
                if (lives <= 0)
                    return;
            } else {
                if (saved_this_wave == NCARGO)
                    add_score(500);
                wave++;
                sfx_start(5);
                wave_line[5] = (char)('0' + (wave / 10) % 10);
                wave_line[6] = (char)('0' + wave % 10);
                banner(wave_line, "CARGA SALVA: BONUS", 46);
            }
            player_x = 58;
            player_y = 164;
            invuln = 60;
            start_wave();
            last_ticks = ticks;
        }
    }
}

/* ---------------- titulo e fim de jogo -------------------------- */
static void draw_title(void)
{
    int i;
    wave = 1;
    lives = 3;
    score = 0;
    for (i = 0; i < NCARGO; i++) {
        cargo_x[i] = 16 + i * 24;
        cargo_state[i] = 0;
    }
    draw_scene();
    rect_fast(0, 0, 128, HUD_H, COL_BLUE);
    draw_text_c(18, "GALAC", COL_RED, 3);
    draw_text_c(16, "GALAC", COL_YELLOW, 3);
    draw_text_c(34, "CONVOY", COL_YELLOW, 3);
    for (i = 0; i < 3; i++)
        draw_sprite(22 + i * 36, CARGO_Y + 8, 3, 8, spr_cargo);
    draw_sprite(58, 96, 3, 10, spr_escort);
    draw_sprite(20, 84, 3, 8, spr_attacker);
    draw_sprite(96, 84, 3, 8, spr_attacker2);
    rect_fast(0, 118, 128, 62, COL_BLUE);
    draw_text_c(122, "ESCOLTE O COMBOIO", COL_YELLOW, 1);
    draw_text_c(132, "O P Q A MOVE  M ATIRA", COL_GREEN, 1);
    draw_text_c(141, "ATACANTE 100  CARGA 200", COL_GREEN, 1);
    draw_text_c(152, "MARCELO COELHO SILVA", COL_YELLOW, 1);
    draw_text_c(160, "OAB-ES 28266", COL_GREEN, 1);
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
        if ((input & MOVE_FIRE) && !(prev & MOVE_FIRE)) {
            control_joystick_mode = input_fire_joy && !input_fire_key;
            return;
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
    rect_fast(14, 56, 100, 80, COL_GREEN);
    rect_fast(16, 58, 96, 76, COL_BLUE);
    draw_text_c(66, "FIM DE JOGO", COL_RED, 2);
    draw_text_c(64, "FIM DE JOGO", COL_YELLOW, 2);
    draw_text(30, 88, "PONTOS", COL_GREEN, 1);
    draw_num(58, 88, score, 5, COL_YELLOW);
    draw_text(30, 98, "ONDA", COL_GREEN, 1);
    draw_num(50, 98, (unsigned int)wave, 2, COL_YELLOW);
    draw_text(30, 108, "CARGAS SALVAS", COL_GREEN, 1);
    draw_num(86, 108, (unsigned int)cargo_saved, 2, COL_YELLOW);
    draw_text(30, 118, "RECORDE", COL_GREEN, 1);
    draw_num(62, 118, hi_score, 5, COL_YELLOW);
    draw_text_c(126, "FOGO VOLTA", COL_GREEN, 1);
    for (;;) {
        input = read_input();
        if ((input & MOVE_FIRE) && !(prev & MOVE_FIRE))
            return;
        prev = input;
        frame_wait();
        frame_no++;
    }
}

/* ---------------- modo de jogo e partida ---------------- */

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
