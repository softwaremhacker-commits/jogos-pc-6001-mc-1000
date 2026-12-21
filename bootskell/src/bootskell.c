/*
 * BOOTSKELL MC-1000 - conversao homebrew para o CCE MC-1000
 * ----------------------------------------------------------------
 * EXIGE ROM B + expansao PL48 (48 KB de RAM): conjunto
 * "PC 6001 - PL48 + MC 1000". Nao roda no MC-1000 base de
 * 16 KB nem so com a ROM A - o binario passa de 16 KB de
 * proposito (32 labirintos, sprites e musica), e codigo/dados/
 * BSS ficam abaixo de 0x8000 (janela da VRAM), dentro dos
 * 48 KB da PL48.
 *
 * Recriacao ORIGINAL, escrita do zero em C (z88dk, +mc1000),
 * das regras publicamente descritas de Bootskell (homebrew
 * de Inufuto, versao NEC PC-6001 de 32 KB): clone de Pengo em
 * labirinto de blocos de gelo na Antartida - chutar blocos
 * para esmagar os fantasmas roxos, que tambem empurram e
 * quebram blocos; limite de tempo por nivel e muitos niveis.
 * Nenhuma ROM foi baixada e nenhum codigo, desenho ou som do
 * original foi copiado: labirintos, sprites, musica e sons
 * sao originais, feitos para o hardware do MC-1000.
 * Credito: Preparado por Marcelo Coelho Silva.
 *
 * Motor reaproveitado dos portes provados (Freeway/H.E.R.O./
 * Canyon Climber MC-1000): modo de jogo (gaming/TLOAD,
 * pagina 0x0100 reinicializada, placar espelhado, IRQ da ROM
 * nao encadeada, IRQ propria de 368 Hz), matriz direta pelo
 * AY-3-8910 reescrevendo o reg7 a cada varredura, quem comeca
 * escolhe teclado (M) ou joystick (fogo) sem misturar, e
 * desenho incremental (cena so na transicao; entidade apagada
 * por retangulo + celulas nao vazias, bloco muda = celula redesenhada).
 *
 * Video CG6 128x192, porta 0x80 = 0x9A (CSS=1: buff, ciano,
 * magenta, laranja): ciano e o gelo/chao, buff sao os blocos
 * e o esqueleto, magenta sao os fantasmas roxos e as paredes,
 * laranja sao as botas, as gemas e o perigo. CSS=0 (verde/
 * amarelo/azul/vermelho) nao tem o roxo dos fantasmas nem o
 * buff do esqueleto. RG6 (256x192, 2 cores) perderia a cor
 * que separa bloco, fantasma, gema e heroi de relance.
 */
#include <stdint.h>
#include <string.h>
#include <arch/z80.h>

#define MOVE_RIGHT 1
#define MOVE_LEFT  2
#define MOVE_DOWN  4
#define MOVE_UP    8
#define MOVE_FIRE  16

#define COL_BUFF    0
#define COL_CYAN    1
#define COL_MAGENTA 2
#define COL_ORANGE  3

#define HUD_H       16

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
    {'W', {5,5,7,7,5}}, {'X', {5,5,2,5,5}},
    {'Z', {7,1,2,4,7}}, {'/', {1,1,2,4,4}},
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


static const unsigned char spr_pl_down1[] = { 0x00,0x00,0xFF,0x00,0x00,0x00,0x0F,0x00,0xFF,0x00,0xF0,0x00,0x3F,0x00,0xFF,0x00,0xFC,0x00,0x3F,0x02,0xFF,0x82,0xFC,0x80,0x3F,0x00,0xFF,0x00,0xFC,0x00,0x0F,0x00,0xFF,0x28,0xF0,0x00,0x03,0x00,0xFF,0x00,0xC0,0x00,0x0F,0x0F,0xFF,0xFF,0xF0,0xF0,0x3F,0x33,0xFF,0xFF,0xFC,0xCC,0x0F,0x0F,0xFF,0xFF,0xF0,0xF0,0x03,0x00,0xC3,0x00,0xC0,0x00,0x0F,0x0F,0xC3,0xC3,0xF0,0xF0 }; /* 12x12 wb=3 */
static const unsigned char spr_pl_down2[] = { 0x00,0x00,0xFF,0x00,0x00,0x00,0x0F,0x00,0xFF,0x00,0xF0,0x00,0x3F,0x00,0xFF,0x00,0xFC,0x00,0x3F,0x02,0xFF,0x82,0xFC,0x80,0x3F,0x00,0xFF,0x00,0xFC,0x00,0x0F,0x00,0xFF,0x28,0xF0,0x00,0x03,0x00,0xFF,0x00,0xC0,0x00,0x0F,0x0F,0xFF,0xFF,0xF0,0xF0,0x3F,0x33,0xFF,0xFF,0xFC,0xCC,0x0F,0x0F,0xFF,0xFF,0xF0,0xF0,0x00,0x00,0xFF,0x00,0x00,0x00,0x03,0x03,0xC3,0xC3,0xC0,0xC0 }; /* 12x12 wb=3 */
static const unsigned char spr_pl_up1[] = { 0x00,0x00,0xFF,0x00,0x00,0x00,0x0F,0x00,0xFF,0x00,0xF0,0x00,0x3F,0x00,0xFF,0x00,0xFC,0x00,0x3F,0x02,0xFF,0x82,0xFC,0x80,0x3F,0x00,0xFF,0x00,0xFC,0x00,0x0F,0x00,0xFF,0x28,0xF0,0x00,0x03,0x00,0xFF,0x00,0xC0,0x00,0x0F,0x0F,0xFF,0xFF,0xF0,0xF0,0x3F,0x33,0xFF,0xFF,0xFC,0xCC,0x0F,0x0F,0xFF,0x55,0xF0,0xF0,0x03,0x00,0xC3,0x00,0xC0,0x00,0x0F,0x0F,0xC3,0xC3,0xF0,0xF0 }; /* 12x12 wb=3 */
static const unsigned char spr_pl_up2[] = { 0x00,0x00,0xFF,0x00,0x00,0x00,0x0F,0x00,0xFF,0x00,0xF0,0x00,0x3F,0x00,0xFF,0x00,0xFC,0x00,0x3F,0x02,0xFF,0x82,0xFC,0x80,0x3F,0x00,0xFF,0x00,0xFC,0x00,0x0F,0x00,0xFF,0x28,0xF0,0x00,0x03,0x00,0xFF,0x00,0xC0,0x00,0x0F,0x0F,0xFF,0xFF,0xF0,0xF0,0x3F,0x33,0xFF,0xFF,0xFC,0xCC,0x0F,0x0F,0xFF,0x55,0xF0,0xF0,0x00,0x00,0xFF,0x00,0x00,0x00,0x03,0x03,0xC3,0xC3,0xC0,0xC0 }; /* 12x12 wb=3 */
static const unsigned char spr_pl_side1[] = { 0x00,0x00,0xFF,0x00,0x00,0x00,0x0F,0x00,0xFF,0x00,0xF0,0x00,0x3F,0x00,0xFF,0x00,0xFC,0x00,0x3F,0x02,0xFF,0x82,0xFC,0x80,0x3F,0x00,0xFF,0x00,0xFC,0x00,0x0F,0x00,0xFF,0x28,0xF0,0x00,0x03,0x00,0xFF,0x00,0xC0,0x00,0x03,0x03,0xFF,0xFF,0xC0,0xC0,0x0F,0x0C,0xFF,0xFF,0xF0,0xC0,0x03,0x03,0xFF,0xFF,0xC0,0xC0,0x00,0x00,0xF3,0x00,0x00,0x00,0x03,0x03,0xF3,0xF3,0xC0,0xC0 }; /* 12x12 wb=3 */
static const unsigned char spr_pl_side2[] = { 0x00,0x00,0xFF,0x00,0x00,0x00,0x0F,0x00,0xFF,0x00,0xF0,0x00,0x3F,0x00,0xFF,0x00,0xFC,0x00,0x3F,0x02,0xFF,0x82,0xFC,0x80,0x3F,0x00,0xFF,0x00,0xFC,0x00,0x0F,0x00,0xFF,0x28,0xF0,0x00,0x03,0x00,0xFF,0x00,0xC0,0x00,0x03,0x03,0xFF,0xFF,0xC0,0xC0,0x0F,0x0C,0xFF,0xFF,0xF0,0xC0,0x03,0x03,0xFF,0xFF,0xC0,0xC0,0x00,0x00,0x3C,0x00,0x00,0x00,0x00,0x00,0xFF,0xFF,0x00,0x00 }; /* 12x12 wb=3 */
static const unsigned char spr_gh_mag1[] = { 0x00,0x00,0xFF,0xAA,0x00,0x00,0x0F,0x0A,0xFF,0xAA,0xF0,0xA0,0x3F,0x2A,0xFF,0xAA,0xFC,0xA8,0x3F,0x28,0xFF,0x28,0xFC,0x28,0x3F,0x2A,0xFF,0x2A,0xFC,0x28,0x3F,0x2A,0xFF,0xAA,0xFC,0xA8,0x3F,0x2A,0xFF,0x82,0xFC,0xA8,0x3F,0x2A,0xFF,0xAA,0xFC,0xA8,0x3F,0x2A,0xFF,0xAA,0xFC,0xA8,0x3F,0x2A,0xFF,0xAA,0xFC,0xA8,0x33,0x22,0x33,0x22,0x30,0x20,0x00,0x00,0x00,0x00,0x00,0x00 }; /* 12x12 wb=3 */
static const unsigned char spr_gh_mag2[] = { 0x00,0x00,0xFF,0xAA,0x00,0x00,0x0F,0x0A,0xFF,0xAA,0xF0,0xA0,0x3F,0x2A,0xFF,0xAA,0xFC,0xA8,0x3F,0x28,0xFF,0x28,0xFC,0x28,0x3F,0x2A,0xFF,0x2A,0xFC,0x28,0x3F,0x2A,0xFF,0xAA,0xFC,0xA8,0x3F,0x2A,0xFF,0x82,0xFC,0xA8,0x3F,0x2A,0xFF,0xAA,0xFC,0xA8,0x3F,0x2A,0xFF,0xAA,0xFC,0xA8,0x3F,0x2A,0xFF,0xAA,0xFC,0xA8,0x0C,0x08,0xCC,0x88,0xCC,0x88,0x00,0x00,0x00,0x00,0x00,0x00 }; /* 12x12 wb=3 */
static const unsigned char spr_gh_org1[] = { 0x00,0x00,0xFF,0xFF,0x00,0x00,0x0F,0x0F,0xFF,0xFF,0xF0,0xF0,0x3F,0x3F,0xFF,0xFF,0xFC,0xFC,0x3F,0x3C,0xFF,0x3C,0xFC,0x3C,0x3F,0x3E,0xFF,0x3E,0xFC,0x3C,0x3F,0x3F,0xFF,0xFF,0xFC,0xFC,0x3F,0x3F,0xFF,0xC3,0xFC,0xFC,0x3F,0x3F,0xFF,0xFF,0xFC,0xFC,0x3F,0x3F,0xFF,0xFF,0xFC,0xFC,0x3F,0x3F,0xFF,0xFF,0xFC,0xFC,0x33,0x33,0x33,0x33,0x30,0x30,0x00,0x00,0x00,0x00,0x00,0x00 }; /* 12x12 wb=3 */
static const unsigned char spr_gh_org2[] = { 0x00,0x00,0xFF,0xFF,0x00,0x00,0x0F,0x0F,0xFF,0xFF,0xF0,0xF0,0x3F,0x3F,0xFF,0xFF,0xFC,0xFC,0x3F,0x3C,0xFF,0x3C,0xFC,0x3C,0x3F,0x3E,0xFF,0x3E,0xFC,0x3C,0x3F,0x3F,0xFF,0xFF,0xFC,0xFC,0x3F,0x3F,0xFF,0xC3,0xFC,0xFC,0x3F,0x3F,0xFF,0xFF,0xFC,0xFC,0x3F,0x3F,0xFF,0xFF,0xFC,0xFC,0x3F,0x3F,0xFF,0xFF,0xFC,0xFC,0x0C,0x0C,0xCC,0xCC,0xCC,0xCC,0x00,0x00,0x00,0x00,0x00,0x00 }; /* 12x12 wb=3 */
static const unsigned char spr_gh_buf1[] = { 0x00,0x00,0xFF,0x00,0x00,0x00,0x0F,0x00,0xFF,0x00,0xF0,0x00,0x3F,0x00,0xFF,0x00,0xFC,0x00,0x3F,0x00,0xFF,0x00,0xFC,0x00,0x3F,0x02,0xFF,0x02,0xFC,0x00,0x3F,0x00,0xFF,0x00,0xFC,0x00,0x3F,0x00,0xFF,0x00,0xFC,0x00,0x3F,0x00,0xFF,0x00,0xFC,0x00,0x3F,0x00,0xFF,0x00,0xFC,0x00,0x3F,0x00,0xFF,0x00,0xFC,0x00,0x33,0x00,0x33,0x00,0x30,0x00,0x00,0x00,0x00,0x00,0x00,0x00 }; /* 12x12 wb=3 */
static const unsigned char spr_gh_buf2[] = { 0x00,0x00,0xFF,0x00,0x00,0x00,0x0F,0x00,0xFF,0x00,0xF0,0x00,0x3F,0x00,0xFF,0x00,0xFC,0x00,0x3F,0x00,0xFF,0x00,0xFC,0x00,0x3F,0x02,0xFF,0x02,0xFC,0x00,0x3F,0x00,0xFF,0x00,0xFC,0x00,0x3F,0x00,0xFF,0x00,0xFC,0x00,0x3F,0x00,0xFF,0x00,0xFC,0x00,0x3F,0x00,0xFF,0x00,0xFC,0x00,0x3F,0x00,0xFF,0x00,0xFC,0x00,0x0C,0x00,0xCC,0x00,0xCC,0x00,0x00,0x00,0x00,0x00,0x00,0x00 }; /* 12x12 wb=3 */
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



#define AY_MIXER 0x5A /* tom A+B, ruido C, IOA saida, IOB entrada */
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
    ay_tone(1, 0, 0);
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


/* ---------------- Bootskell: estado e regras ---------------- */
#define GRID_W 12
#define GRID_H 16
#define NLEVELS 32
#define CELL_W 10
#define CELL_H 11
#define OX 4
#define OY 16
#define NGHOST 6
#define NSLIDE 4
#define NPART 16
/* celulas */
#define C_EMPTY 0
#define C_ICE 1
#define C_EGG 2
#define C_GEM 3
#define C_WALL 4
/* direcoes 0 direita 1 esquerda 2 baixo 3 cima */
static const int dir_dx[4] = {1, -1, 0, 0};
static const int dir_dy[4] = {0, 0, 1, -1};

int hero_x, hero_y;             /* pixel (canto do sprite) */
int hero_gx, hero_gy;
int hero_dir;
int level_no;
unsigned int score;
int lives;
int time_left;                  /* segundos */
int ghosts_alive;
int ghosts_reserve;
int ghosts_left;                /* vivos + reserva */
int blocks_pushed;
int blocks_broken;
int ghost_blocks_broken;
int ghosts_crushed;
int deaths_count;
int levels_cleared;
int gem_bonus_count;
int wall_stuns;
int extra_lives;
int ghost_x[NGHOST], ghost_y[NGHOST], ghost_on[NGHOST];
int ghost_gx[NGHOST], ghost_gy[NGHOST], ghost_type[NGHOST];
int ghost_stun[NGHOST];
int slide_on[NSLIDE], slide_x[NSLIDE], slide_y[NSLIDE];
int slide_gx[NSLIDE], slide_gy[NSLIDE], slide_dir[NSLIDE];
int slide_kind[NSLIDE], slide_owner[NSLIDE], slide_kills[NSLIDE];
unsigned char grid[GRID_W * GRID_H];
int gem_check_pending;
int invuln;
int rng_state;

static unsigned int hi_score;
static int frame_no;
static int hero_tx, hero_ty, hero_moving;
static int ghost_tx[NGHOST], ghost_ty[NGHOST], ghost_moving[NGHOST];
static int ghost_dir[NGHOST], ghost_break_t[NGHOST];
static int ghost_break_gx[NGHOST], ghost_break_gy[NGHOST];
static int push_cooldown;
static int time_frames;
static int hatch_timer;
static int gem_bonus_done;
static int next_extra;
static int music_step, music_timer;
static int drawn_level;
static int spawn_gx[NGHOST], spawn_gy[NGHOST], nspawn;
static int part_active;
static int part_x[NPART], part_y[NPART], part_vx[NPART];
static int part_vy[NPART], part_life[NPART], part_col[NPART];

static const char *level_names[NLEVELS] = {
    "GELO QUEBRADO",
    "CORREDOR FRIO",
    "BOTA NO GELO",
    "FANTASMAS ROXOS",
    "LABIRINTO AZUL",
    "SALAO DAS GEMAS",
    "VENTO DO SUL",
    "COVIL GELADO",
    "PASSAGEM ESTREITA",
    "NOITE ANTARTICA",
    "BLOCO PESADO",
    "CERCO ROXO",
    "RIO CONGELADO",
    "TORRE DE GELO",
    "FENDA PROFUNDA",
    "ULTIMA BOTA",
    "NEVE E OSSOS",
    "CAMARA FRIA",
    "ECO NO GELO",
    "PONTE QUEBRADA",
    "GUARDA ROXA",
    "POCO SEM FUNDO",
    "DANCA DOS BLOCOS",
    "MURALHA FRIA",
    "OLHOS NO ESCURO",
    "CHUTE CERTEIRO",
    "VALE GELADO",
    "TRONO DE GELO",
    "ARMADILHA ROXA",
    "FIM DA NEVE",
    "CORACAO FRIO",
    "BOOTSKELL FINAL"
};
static const char level_data[NLEVELS][GRID_H][GRID_W+1] = {
    { /* 1 GELO QUEBRADO */
        "############",
        "#G......I.G#",
        "#.I.I.I....#",
        "#..D.....I.#",
        "#IIIII.I..D#",
        "#EI........#",
        "#II.II.II..#",
        "#.I.....I..#",
        "#I...P.I...#",
        "#..I.......#",
        "#I.I..IIII.#",
        "#..E...I..I#",
        "#..I.......#",
        "#..I.ID....#",
        "#G...I...I.#",
        "############"
    },
    { /* 2 CORREDOR FRIO */
        "############",
        "#G.I.I....G#",
        "#......IIII#",
        "#IE.II..II.#",
        "#..DIII...I#",
        "#..I...IDI.#",
        "#I....III.I#",
        "#........I.#",
        "#.II.P.E...#",
        "#.I......II#",
        "#.....I..DI#",
        "#......I.II#",
        "#.I........#",
        "#.......I..#",
        "#G......I.G#",
        "############"
    },
    { /* 3 BOTA NO GELO */
        "############",
        "#G.I....I.G#",
        "#I..DDII.I.#",
        "#I.ID......#",
        "#II...I.I.I#",
        "#......II..#",
        "#.IIII.....#",
        "#.I....I..G#",
        "#EI..P.I...#",
        "#II.......I#",
        "#..I.......#",
        "#EII.......#",
        "#........I.#",
        "#III....II.#",
        "#G.....II.G#",
        "############"
    },
    { /* 4 FANTASMAS ROXOS */
        "############",
        "#G..I.IEIDG#",
        "#...I.I..I.#",
        "#........II#",
        "#..I.I..I.I#",
        "#..I.....I.#",
        "#.I.IE.II.I#",
        "#G.....I..G#",
        "#I...P.I..I#",
        "#I.....II..#",
        "#...E...IDE#",
        "#.II..II...#",
        "#..I.....D.#",
        "#....I.I...#",
        "#G..II.I..G#",
        "############"
    },
    { /* 5 LABIRINTO AZUL */
        "############",
        "#G.I......G#",
        "#I.I.I.EI.I#",
        "#D.II......#",
        "#.IDI.II..I#",
        "#.IIIEII.I.#",
        "#.I...I....#",
        "#I......I..#",
        "#..I.P.I...#",
        "#......II.I#",
        "#.I...I..I.#",
        "#E...I...I.#",
        "#.......II.#",
        "#DIEI.III..#",
        "#G...I.I...#",
        "############"
    },
    { /* 6 SALAO DAS GEMAS */
        "############",
        "#G...IIII.G#",
        "#D..IE.....#",
        "#.II...D.DI#",
        "#I.I.I....I#",
        "#..I..I....#",
        "#...I..I...#",
        "#.I........#",
        "#I.I.P.I...#",
        "#.........I#",
        "#...EII..I.#",
        "#II....I.II#",
        "#......I.II#",
        "#..II..I.I.#",
        "#G...I....G#",
        "############"
    },
    { /* 7 VENTO DO SUL */
        "############",
        "#G..E...I.G#",
        "#II......II#",
        "#..II.I...I#",
        "#...D.IIIII#",
        "#...I..II.D#",
        "#II.E.II.II#",
        "#.EI....I.G#",
        "#I...P.I..E#",
        "#I.....II..#",
        "#.I.II.....#",
        "#I.....I...#",
        "#.I..II....#",
        "#IDIIEI.II.#",
        "#G.I.IEI..G#",
        "############"
    },
    { /* 8 COVIL GELADO */
        "############",
        "#G....I.I.G#",
        "#IIII.II..D#",
        "#IIE......I#",
        "#I.II.I....#",
        "#..I.I...I.#",
        "#.I....II..#",
        "#G......I.G#",
        "#I...P.I...#",
        "#I......I..#",
        "#..I.II...I#",
        "#..D.....I.#",
        "#.II....II.#",
        "#I.II.IIE..#",
        "#G..IE.II.G#",
        "############"
    },
    { /* 9 PASSAGEM ESTREITA */
        "############",
        "#G..III...G#",
        "#D.......I.#",
        "#I...I.E.II#",
        "#E.I.I..I.D#",
        "#.........I#",
        "#I.....EI..#",
        "#......II..#",
        "#I...P.I...#",
        "#.........I#",
        "#I......I..#",
        "#...IE.....#",
        "#D.........#",
        "#.....II...#",
        "#G....I....#",
        "############"
    },
    { /* 10 NOITE ANTARTICA */
        "############",
        "#G........G#",
        "#.......I..#",
        "#E......I..#",
        "#II.D.....I#",
        "#IE.EE..I..#",
        "#.......I.I#",
        "#..I.......#",
        "#.IE.P.I..I#",
        "#.E.....II.#",
        "#..I.I..II.#",
        "#..I...DI..#",
        "#I.I.II...I#",
        "#I....D.I..#",
        "#G..III.I.G#",
        "############"
    },
    { /* 11 BLOCO PESADO */
        "############",
        "#G......I.G#",
        "#..DIIII...#",
        "#.IIII.I.DI#",
        "#..I...I.I.#",
        "#.IIII.I..I#",
        "#....II...I#",
        "#.........G#",
        "#....P.I..I#",
        "#........I.#",
        "#.......D..#",
        "#..........#",
        "#...I....I.#",
        "#......I...#",
        "#G..I...I.G#",
        "############"
    },
    { /* 12 CERCO ROXO */
        "############",
        "#G.II...D.G#",
        "#I..III.III#",
        "#I..II..ID.#",
        "#....I.E.I.#",
        "#..I.I.I.II#",
        "#I.I.I..E..#",
        "#G.....I..G#",
        "#.I..P.I...#",
        "#......I...#",
        "#...II.....#",
        "#..I...EIDE#",
        "#.I.II.....#",
        "#...I..EI.I#",
        "#G....I...G#",
        "############"
    },
    { /* 13 RIO CONGELADO */
        "############",
        "#G.E.I.II.G#",
        "#..I.......#",
        "#I.......EI#",
        "#...I..I.DI#",
        "#..I......E#",
        "#..I.......#",
        "#.I....I.DI#",
        "#.I..P.I...#",
        "#DE......I.#",
        "#.E..EI.I.I#",
        "#II.I..I.II#",
        "#I..II..II.#",
        "#..I.I.III.#",
        "#G.....II.I#",
        "############"
    },
    { /* 14 TORRE DE GELO */
        "############",
        "#G.E......G#",
        "#II.I...II.#",
        "#......I..I#",
        "#I.I....EI.#",
        "#..D.....E.#",
        "#DI..I.I...#",
        "#I.I...II.I#",
        "#.II.P.I..D#",
        "#I.E....II.#",
        "#..III.III.#",
        "#.I.EI.I.I.#",
        "#.I....E.I.#",
        "#I.I..I...I#",
        "#G.II..I..G#",
        "############"
    },
    { /* 15 FENDA PROFUNDA */
        "############",
        "#GD.......G#",
        "#IE.....II.#",
        "#.E...I.I.I#",
        "#II.......I#",
        "#I.II..I..D#",
        "#...I.II...#",
        "#..I....I.G#",
        "#.I..P.I...#",
        "#......II.I#",
        "#II..I.I...#",
        "#II....II.I#",
        "#.II.I..I..#",
        "#.II.ID..II#",
        "#G...I.I..G#",
        "############"
    },
    { /* 16 ULTIMA BOTA */
        "############",
        "#G..I.I...G#",
        "#II...I....#",
        "#III.I.DII.#",
        "#.I..I.II..#",
        "#.I...II.I.#",
        "#.IIIII.III#",
        "#G........G#",
        "#I.I.P.I...#",
        "#.I........#",
        "#.III.II.I.#",
        "#......EIII#",
        "#.I......I.#",
        "#I..II....D#",
        "#G.I..II..G#",
        "############"
    },
    { /* 17 NEVE E OSSOS */
        "############",
        "#G........G#",
        "#....I.....#",
        "#..........#",
        "#.I...II.I.#",
        "#..I.......#",
        "#..........#",
        "#..I.......#",
        "#....P.I...#",
        "#III.....II#",
        "#III.....II#",
        "#...I....I.#",
        "#I.EI.II..D#",
        "#D..I.I.I..#",
        "#GD..I.I.E.#",
        "############"
    },
    { /* 18 CAMARA FRIA */
        "############",
        "#G...II...G#",
        "#.I.I....DI#",
        "#.....D..EE#",
        "#.I.I...E.I#",
        "#EI........#",
        "#..I......I#",
        "#I.I...IIII#",
        "#..I.P.I..I#",
        "#.......III#",
        "#..I.I..II.#",
        "#........I.#",
        "#.....I..ID#",
        "#.I...IIII.#",
        "#G.I...II.G#",
        "############"
    },
    { /* 19 ECO NO GELO */
        "############",
        "#G....I...G#",
        "#..IIIII.I.#",
        "#...I...II.#",
        "#..IIIII.ED#",
        "#I.DI.I.I.I#",
        "#.I.I.III.I#",
        "#.II...I..G#",
        "#.II.P.I..I#",
        "#......IID.#",
        "#.I.I....I.#",
        "#........II#",
        "#.I.II.II..#",
        "#...I...II.#",
        "#G........G#",
        "############"
    },
    { /* 20 PONTE QUEBRADA */
        "############",
        "#G.I.II.I.G#",
        "#.II.I...I.#",
        "#.I.IIID...#",
        "#I..III.E..#",
        "#.....E....#",
        "#.II.E.....#",
        "#G........G#",
        "#I...P.I...#",
        "#.......I..#",
        "#I.I..E....#",
        "#..II.....I#",
        "#.....I.I.I#",
        "#.IIII.I.I.#",
        "#G.II.....G#",
        "############"
    },
    { /* 21 GUARDA ROXA */
        "############",
        "#G.I.D..I.G#",
        "#...II...II#",
        "#....E...II#",
        "#.II..I.II.#",
        "#.I........#",
        "#II........#",
        "#I.......I.#",
        "#....P.I...#",
        "#..........#",
        "#.......D..#",
        "#...III.I..#",
        "#...IEI....#",
        "#I......D.I#",
        "#G.........#",
        "############"
    },
    { /* 22 POCO SEM FUNDO */
        "############",
        "#G.I.II.I.G#",
        "#.IE....EII#",
        "#...I.....I#",
        "#.EI.IIII..#",
        "#.I...I....#",
        "#D.I.I..I.D#",
        "#.EI......I#",
        "#..I.P.I...#",
        "#..........#",
        "#..III..IEI#",
        "#...III....#",
        "#.III..ID..#",
        "#.II..I.I.I#",
        "#G...II.I.G#",
        "############"
    },
    { /* 23 DANCA DOS BLOCOS */
        "############",
        "#G.II.....G#",
        "#DI..I.EDII#",
        "#.I....II.I#",
        "#.II.II...E#",
        "#..IIII....#",
        "#.II.I..I..#",
        "#III...I..G#",
        "#I.I.P.E...#",
        "#.II...III.#",
        "#.I..II...I#",
        "#.....I.I..#",
        "#..II......#",
        "#I...I.I...#",
        "#G..IE.II.G#",
        "############"
    },
    { /* 24 MURALHA FRIA */
        "############",
        "#G....III.G#",
        "#II.I.E..II#",
        "#.E.I......#",
        "#I.II.....E#",
        "#III...D...#",
        "#I.II......#",
        "#G........G#",
        "#II..P.I...#",
        "#..I.....I.#",
        "#DI.I..I...#",
        "#II.I.IIII.#",
        "#.I...E.I..#",
        "#.I........#",
        "#G.I....I.G#",
        "############"
    },
    { /* 25 OLHOS NO ESCURO */
        "############",
        "#G.III....G#",
        "#..IIII...I#",
        "#I.I....IED#",
        "#I...I..I..#",
        "#........ID#",
        "#.E..I...I.#",
        "#......I..I#",
        "#....P.I..I#",
        "#I.........#",
        "#..I...I...#",
        "#I...I..I..#",
        "#..I..DI.I.#",
        "#I...E.....#",
        "#G...I.I.I.#",
        "############"
    },
    { /* 26 CHUTE CERTEIRO */
        "############",
        "#G...I....G#",
        "#....II.D.I#",
        "#..........#",
        "#D.IE..EIII#",
        "#..........#",
        "#.....III..#",
        "#.I......I.#",
        "#..I.P.I...#",
        "#.E.....I..#",
        "#I...I..I..#",
        "#..I...I..I#",
        "#IIII..I.IE#",
        "#EEI..DIIII#",
        "#G........G#",
        "############"
    },
    { /* 27 VALE GELADO */
        "############",
        "#G..I..D..G#",
        "#.II...E...#",
        "#...II...D.#",
        "#..II...II.#",
        "#..I..II...#",
        "#.II..I...I#",
        "#.I....E..G#",
        "#.I..P.I..I#",
        "#II......I.#",
        "#I.E.I..D..#",
        "#..III..III#",
        "#....I..I..#",
        "#.I........#",
        "#G....I...G#",
        "############"
    },
    { /* 28 TRONO DE GELO */
        "############",
        "#G.EI.....G#",
        "#.II...I...#",
        "#I..I.I...I#",
        "#III..I....#",
        "#.......I..#",
        "#........IE#",
        "#G........G#",
        "#....P.I...#",
        "#.......II.#",
        "#II...I.I.I#",
        "#I.D..II..I#",
        "#ID.E..EIID#",
        "#.....E....#",
        "#G..I..II.G#",
        "############"
    },
    { /* 29 ARMADILHA ROXA */
        "############",
        "#G.I.II.I.G#",
        "#...I....DD#",
        "#.E..E..I.I#",
        "#....I..I..#",
        "#..I......I#",
        "#....I..III#",
        "#I........I#",
        "#III.P.E..I#",
        "#..........#",
        "#.I......I.#",
        "#I....I..I.#",
        "#I..I.I....#",
        "#I.I...IID.#",
        "#G......I..#",
        "############"
    },
    { /* 30 FIM DA NEVE */
        "############",
        "#G..I.....G#",
        "#IIEI.....I#",
        "#I.E..I...I#",
        "#I.I......E#",
        "#IDIII....D#",
        "#.E.II.III.#",
        "#II....I..I#",
        "#.I..P.I...#",
        "#.II.......#",
        "#I...I.I.I.#",
        "#I.II.I.I.D#",
        "#..II....I.#",
        "#.I......II#",
        "#G.E......G#",
        "############"
    },
    { /* 31 CORACAO FRIO */
        "############",
        "#G.DII....G#",
        "#I.I..I..E.#",
        "#I...D.....#",
        "#.I.I.D....#",
        "#II........#",
        "#..I.......#",
        "#I.....II.G#",
        "#.I..P.I...#",
        "#..I.....II#",
        "#.III....II#",
        "#.....I.EI.#",
        "#...I.I.II.#",
        "#I.I.I.....#",
        "#G.I......G#",
        "############"
    },
    { /* 32 BOOTSKELL FINAL */
        "############",
        "#G....D...G#",
        "#E.II.IEI..#",
        "#I..I.II...#",
        "#..I...II..#",
        "#...I.IIII.#",
        "#II.I......#",
        "#G........G#",
        "#....P.I..I#",
        "#......I..I#",
        "#I..IE....I#",
        "#I...I.I..D#",
        "#.IIDIII...#",
        "#..III...I.#",
        "#G....EI..G#",
        "############"
    },
};


/* musica original (canal B): periodos do AY, 0 = pausa.
   Linha simples em do maior, 64 passos, repetida. */
static const unsigned int music_notes[64] = {
    191,0,143,0,127,0,143,0, 191,0,143,0,127,0,95,0,
    191,0,143,0,127,0,143,0, 170,0,191,0,255,0,0,0,
    127,0,95,0,85,0,95,0,   127,0,143,0,191,0,0,0,
    191,0,143,0,127,0,143,0, 170,0,143,0,191,0,0,0
};
static const unsigned int music_bass[64] = {
    382,0,0,382,0,0,286,0, 382,0,0,382,0,0,286,0,
    382,0,0,382,0,0,286,0, 340,0,0,340,0,0,255,0,
    255,0,0,255,0,0,191,0, 255,0,0,255,0,0,286,0,
    382,0,0,382,0,0,286,0, 340,0,0,382,0,0,0,0
};

static int rnd(int n)
{
    rng_state = rng_state * 25173 + 13849;
    return ((rng_state >> 8) & 0x7FFF) % n;
}

static void add_score(int points)
{
    score = (unsigned int)((int)score + points);
    if (score > 60000U)
        score = 60000U;
    if ((int)score >= next_extra) {
        next_extra += 10000;
        if (lives < 6) {
            lives++;
            extra_lives++;
            sfx_start(2);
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

static int cell_at(int gx, int gy)
{
    if ((unsigned int)gx < GRID_W) {
        if ((unsigned int)gy < GRID_H)
            return grid[gy * GRID_W + gx];
    }
    return C_WALL;
}

static int cell_px(int gx) { return OX + gx * CELL_W - 1; }
static int cell_py(int gy) { return OY + gy * CELL_H - 1; }

/* ---------------- desenho incremental ---------------- */
static void draw_cell(int gx, int gy)
{
    int x = OX + gx * CELL_W;
    int y = OY + gy * CELL_H;
    int c = cell_at(gx, gy);
    if (c == C_WALL) {
        rect_fast(x, y, CELL_W, CELL_H, COL_MAGENTA);
        rect_fast(x + 1, y + 1, CELL_W - 2, 2, COL_BUFF);
        plot(x + 2, y + 7, COL_BUFF);
        plot(x + 7, y + 7, COL_BUFF);
    } else if (c == C_EMPTY) {
        rect_fast(x, y, CELL_W, CELL_H, COL_CYAN);
        if (((gx + gy) & 1) == 0)
            plot(x + 4, y + 5, COL_BUFF);
    } else if (c == C_GEM) {
        rect_fast(x, y, CELL_W, CELL_H, COL_CYAN);
        rect_fast(x + 1, y + 1, CELL_W - 2, CELL_H - 2, COL_ORANGE);
        rect_fast(x + 3, y + 2, 4, 3, COL_BUFF);
        rect_fast(x + 4, y + 5, 2, 4, COL_MAGENTA);
        plot(x + 2, y + 2, COL_BUFF);
        plot(x + 7, y + 8, COL_BUFF);
    } else {                            /* gelo, com ou sem ovo */
        rect_fast(x, y, CELL_W, CELL_H, COL_BUFF);
        rect_fast(x, y, CELL_W, 2, COL_CYAN);
        rect_fast(x, y + CELL_H - 2, CELL_W, 2, COL_CYAN);
        plot(x + 2, y + 4, COL_CYAN);
        plot(x + 3, y + 5, COL_CYAN);
        plot(x + 7, y + 6, COL_CYAN);
        if (c == C_EGG) {
            rect_fast(x + 3, y + 3, 4, 5, COL_MAGENTA);
            plot(x + 4, y + 4, COL_BUFF);
        }
    }
}

static int hud_score, hud_lives, hud_level, hud_time, hud_ghosts;

static void draw_hud(int force)
{
    int i;
    if (force) {
        rect_fast(0, 0, 128, HUD_H, COL_MAGENTA);
        draw_text(2, 2, "PONTOS", COL_BUFF, 1);
        draw_text(2, 9, "NIVEL", COL_BUFF, 1);
        draw_text(58, 2, "TEMPO", COL_BUFF, 1);
        draw_text(58, 9, "FANT", COL_BUFF, 1);
        draw_text(96, 2, "VIDAS", COL_BUFF, 1);
        hud_score = hud_lives = hud_level = hud_time = hud_ghosts = -1;
    }
    if ((int)score != hud_score) {
        hud_score = (int)score;
        rect_fast(28, 2, 22, 5, COL_MAGENTA);
        draw_num(28, 2, score, 5, COL_ORANGE);
        mirror_score();
    }
    if (level_no != hud_level) {
        hud_level = level_no;
        rect_fast(28, 9, 10, 5, COL_MAGENTA);
        draw_num(28, 9, level_no, 2, COL_ORANGE);
    }
    if (time_left != hud_time) {
        hud_time = time_left;
        rect_fast(84, 2, 12, 5, COL_MAGENTA);
        draw_num(84, 2, (unsigned int)time_left, 2,
                 time_left <= 10 ? COL_ORANGE : COL_BUFF);
    }
    if (ghosts_left != hud_ghosts) {
        hud_ghosts = ghosts_left;
        rect_fast(84, 9, 10, 5, COL_MAGENTA);
        draw_num(84, 9, (unsigned int)ghosts_left, 2, COL_ORANGE);
    }
    if (lives != hud_lives) {
        hud_lives = lives;
        rect_fast(96, 9, 30, 5, COL_MAGENTA);
        for (i = 0; i < lives; i++) {
            if (i < 5) {
                rect_fast(96 + i * 6, 9, 4, 3, COL_BUFF);
                rect_fast(96 + i * 6, 12, 4, 2, COL_ORANGE);
            }
        }
    }
}

static void draw_scene(void)
{
    int gx, gy;
    rect_fast(0, 0, 128, 192, COL_CYAN);
    for (gy = 0; gy < GRID_H; gy++)
        for (gx = 0; gx < GRID_W; gx++)
            draw_cell(gx, gy);
    draw_hud(1);
    drawn_level = level_no;
}

static void spawn_particles(int x, int y, int col, int n)
{
    int i, made = 0;
    for (i = 0; i < NPART; i++) {
        if (part_life[i] <= 0) {
            part_x[i] = x + 4;
            part_y[i] = y + 4;
            part_vx[i] = rnd(5) - 2;
            part_vy[i] = rnd(5) - 3;
            part_life[i] = 8 + rnd(10);
            part_col[i] = col;
            part_active++;
            made++;
            if (made >= n)
                return;
        }
    }
}

static void erase_particles(void)
{
    int i;
    if (part_active <= 0)
        return;
    for (i = 0; i < NPART; i++) {
        if (part_life[i] > 0) {
            int gx = (part_x[i] - OX) / CELL_W;
            int gy = (part_y[i] - OY) / CELL_H;
            if (gx >= 0) {
                if (gx < GRID_W) {
                    if (gy >= 0) {
                        if (gy < GRID_H)
                            draw_cell(gx, gy);
                    }
                }
            }
        }
    }
}

static void update_draw_particles(void)
{
    int i;
    if (part_active <= 0)
        return;
    for (i = 0; i < NPART; i++) {
        if (part_life[i] > 0) {
            part_life[i]--;
            if (part_life[i] == 0)
                part_active--;
            part_x[i] += part_vx[i];
            part_y[i] += part_vy[i];
            part_vy[i]++;
            if (part_vy[i] > 3)
                part_vy[i] = 3;
            if (part_life[i] > 0) {
                if (part_x[i] >= 0) {
                    if (part_x[i] < 126) {
                        if (part_y[i] >= OY) {
                            if (part_y[i] < 190)
                                rect_fast(part_x[i], part_y[i], 2, 2,
                                          (unsigned char)part_col[i]);
                        }
                    }
                }
            }
        }
    }
}

static const unsigned char *player_sprite(void)
{
    int f = (frame_no >> 2) & 1;
    if (hero_dir == 2)
        return f ? spr_pl_down2 : spr_pl_down1;
    if (hero_dir == 3)
        return f ? spr_pl_up2 : spr_pl_up1;
    return f ? spr_pl_side2 : spr_pl_side1;
}

static const unsigned char *ghost_sprite(int i)
{
    int f = (frame_no >> 2) & 1;
    if (ghost_type[i] == 1)
        return f ? spr_gh_org2 : spr_gh_org1;
    if (ghost_type[i] == 2)
        return f ? spr_gh_buf2 : spr_gh_buf1;
    return f ? spr_gh_mag2 : spr_gh_mag1;
}

static void draw_block_px(int x, int y, int kind)
{
    /* bloco deslizando: mesma arte da celula, em pixel livre */
    int gx = (x + 1 - OX) / CELL_W;
    int gy = (y + 1 - OY) / CELL_H;
    (void)gx; (void)gy;
    if (kind == C_GEM) {
        rect_fast(x + 1, y + 1, 10, 11, COL_ORANGE);
        rect_fast(x + 4, y + 2, 4, 3, COL_BUFF);
        rect_fast(x + 5, y + 5, 2, 4, COL_MAGENTA);
    } else {
        rect_fast(x + 1, y + 1, 10, 11, COL_BUFF);
        rect_fast(x + 1, y + 1, 10, 2, COL_CYAN);
        rect_fast(x + 1, y + 10, 10, 2, COL_CYAN);
        plot(x + 3, y + 5, COL_CYAN);
        plot(x + 8, y + 7, COL_CYAN);
        if (kind == C_EGG) {
            rect_fast(x + 4, y + 4, 4, 5, COL_MAGENTA);
            plot(x + 5, y + 5, COL_BUFF);
        }
    }
}

static void erase_one(int x, int y)
{
    int gx, gy, gx1, gy1;
    rect_fast(x, y, 12, 12, COL_CYAN);
    gx = (x - OX) / CELL_W;
    gy = (y - OY) / CELL_H;
    gx1 = (x + 11 - OX) / CELL_W;
    gy1 = (y + 11 - OY) / CELL_H;
    for (; gy <= gy1; gy++) {
        int xx;
        for (xx = gx; xx <= gx1; xx++) {
            if (cell_at(xx, gy) != C_EMPTY)
                draw_cell(xx, gy);
        }
    }
}

static void erase_entities(void)
{
    int i;
    erase_particles();
    for (i = 0; i < NSLIDE; i++) {
        if (slide_on[i])
            erase_one(slide_x[i], slide_y[i]);
    }
    for (i = 0; i < NGHOST; i++) {
        if (ghost_on[i])
            erase_one(ghost_x[i], ghost_y[i]);
    }
    erase_one(hero_x, hero_y);
}

static void draw_entities(void)
{
    int i;
    for (i = 0; i < NSLIDE; i++) {
        if (slide_on[i]) {
            draw_block_px(slide_x[i], slide_y[i], slide_kind[i]);
        }
    }
    for (i = 0; i < NGHOST; i++) {
        if (ghost_on[i]) {
            if (ghost_stun[i] > 0) {
                if ((frame_no & 4) == 0)
                    blit_sprite(ghost_x[i], ghost_y[i], 3, 12,
                                ghost_sprite(i), 0);
            } else {
                blit_sprite(ghost_x[i], ghost_y[i], 3, 12,
                            ghost_sprite(i), 0);
            }
        }
    }
    if (invuln > 0) {
        if ((frame_no & 2) == 0)
            blit_sprite(hero_x, hero_y, 3, 12, player_sprite(),
                        hero_dir == 1);
    } else {
        blit_sprite(hero_x, hero_y, 3, 12, player_sprite(),
                    hero_dir == 1);
    }
    update_draw_particles();
}

/* ---------------- montagem do nivel ---------------- */
static void setup_level(void)
{
    int gx, gy, i;
    const char (*rows)[GRID_W + 1] =
        level_data[(level_no - 1) % NLEVELS];
    nspawn = 0;
    hero_gx = 5; hero_gy = 8;
    for (gy = 0; gy < GRID_H; gy++) {
        for (gx = 0; gx < GRID_W; gx++) {
            char ch = rows[gy][gx];
            int c = C_EMPTY;
            if (ch == '#') c = C_WALL;
            else if (ch == 'I') c = C_ICE;
            else if (ch == 'E') c = C_EGG;
            else if (ch == 'D') c = C_GEM;
            else if (ch == 'P') { hero_gx = gx; hero_gy = gy; }
            else if (ch == 'G') {
                if (nspawn < NGHOST) {
                    spawn_gx[nspawn] = gx;
                    spawn_gy[nspawn] = gy;
                    nspawn++;
                }
            }
            grid[gy * GRID_W + gx] = (unsigned char)c;
        }
    }
    hero_x = cell_px(hero_gx);
    hero_y = cell_py(hero_gy);
    hero_tx = hero_gx; hero_ty = hero_gy;
    hero_moving = 0;
    hero_dir = 2;
    /* fantasmas: comeca com ate 4, reserva cresce com o nivel */
    ghosts_alive = 0;
    for (i = 0; i < NGHOST; i++) {
        ghost_on[i] = 0;
        ghost_moving[i] = 0;
        ghost_stun[i] = 0;
        ghost_break_t[i] = 0;
    }
    for (i = 0; i < NSLIDE; i++)
        slide_on[i] = 0;
    {
        int want = 3;
        if (level_no >= 3) want = 4;
        if (level_no >= 9) want = 5;
        if (want > nspawn) want = nspawn;
        for (i = 0; i < want; i++) {
            ghost_on[i] = 1;
            ghost_gx[i] = spawn_gx[i];
            ghost_gy[i] = spawn_gy[i];
            ghost_x[i] = cell_px(ghost_gx[i]);
            ghost_y[i] = cell_py(ghost_gy[i]);
            ghost_tx[i] = ghost_gx[i];
            ghost_ty[i] = ghost_gy[i];
            ghost_dir[i] = rnd(4);
            ghost_type[i] = i % 3;   /* 0 roxo 1 quebra 2 empurra */
            ghosts_alive++;
        }
        ghosts_reserve = 3 + level_no / 2;
        if (ghosts_reserve > 10) ghosts_reserve = 10;
    }
    ghosts_left = ghosts_alive + ghosts_reserve;
    time_left = 99;
    time_frames = 0;
    hatch_timer = 360;
    gem_bonus_done = 0;
    gem_check_pending = 0;
    push_cooldown = 0;
    invuln = 60;
    for (i = 0; i < NPART; i++)
        part_life[i] = 0;
    part_active = 0;
    draw_scene();
}

static void level_intro(void)
{
    int i, gx, gy;
    draw_entities();
    rect_fast(14, 70, 100, 44, COL_MAGENTA);
    rect_fast(16, 72, 96, 40, COL_CYAN);
    draw_text_c(78, "NIVEL", COL_MAGENTA, 2);
    draw_num(74, 78, (unsigned int)level_no, 2, COL_MAGENTA);
    draw_text_c(94, level_names[(level_no - 1) % NLEVELS],
                COL_MAGENTA, 1);
    draw_text_c(104, "ESMAGE OS FANTASMAS", COL_BUFF, 1);
    for (i = 0; i < 30; i++) {
        frame_wait();
        frame_no++;
    }
    for (gy = 4; gy < 10; gy++)
        for (gx = 1; gx < 11; gx++)
            draw_cell(gx, gy);
    erase_entities();
    draw_entities();
}

/* ---------------- blocos: chutar, quebrar, deslizar ---------------- */
static int actor_at_cell(int gx, int gy, int skip_ghost)
{
    int i;
    if (hero_gx == gx) {
        if (hero_gy == gy)
            return 1;
    }
    for (i = 0; i < NGHOST; i++) {
        if (i != skip_ghost) {
            if (ghost_on[i]) {
                if (ghost_gx[i] == gx) {
                    if (ghost_gy[i] == gy)
                        return 1;
                }
            }
        }
    }
    return 0;
}

static int start_slide(int gx, int gy, int dir, int owner)
{
    int i;
    for (i = 0; i < NSLIDE; i++) {
        if (!slide_on[i]) {
            slide_on[i] = 1;
            slide_gx[i] = gx;
            slide_gy[i] = gy;
            slide_x[i] = cell_px(gx);
            slide_y[i] = cell_py(gy);
            slide_dir[i] = dir;
            slide_kind[i] = cell_at(gx, gy);
            slide_owner[i] = owner;  /* 0 heroi, 1 fantasma */
            slide_kills[i] = 0;
            grid[gy * GRID_W + gx] = C_EMPTY;
            draw_cell(gx, gy);
            return 1;
        }
    }
    return 0;
}

/* tenta chutar o bloco em (gx,gy) na direcao dir.
   Devolve 1 se algo aconteceu. */
static int try_kick(int gx, int gy, int dir, int owner)
{
    int c = cell_at(gx, gy);
    int bx = gx + dir_dx[dir];
    int by = gy + dir_dy[dir];
    int beyond = cell_at(bx, by);
    if (c == C_WALL) {
        if (owner == 0) {
            /* empurrar a parede atordoa fantasmas encostados nela */
            int i, hit = 0;
            for (i = 0; i < NGHOST; i++) {
                if (ghost_on[i]) {
                    if (ghost_gx[i] == 1 || ghost_gx[i] == GRID_W - 2 ||
                        ghost_gy[i] == 1 || ghost_gy[i] == GRID_H - 2) {
                        ghost_stun[i] = 120;
                        hit = 1;
                    }
                }
            }
            if (hit) {
                wall_stuns++;
                add_score(50);
                sfx_start(5);
            } else {
                sfx_start(3);
            }
            spawn_particles(cell_px(gx), cell_py(gy), COL_BUFF, 4);
            return 1;
        }
        return 0;
    }
    if (c != C_ICE) {
        if (c != C_EGG) {
            if (c != C_GEM)
                return 0;
        }
    }
    if (beyond == C_EMPTY) {
        if (start_slide(gx, gy, dir, owner)) {
            if (owner == 0) {
                blocks_pushed++;
                sfx_start(1);
            }
            return 1;
        }
        return 0;
    }
    /* encostado em algo: gelo quebra, gema nao */
    if (c == C_GEM) {
        sfx_start(3);
        return 1;
    }
    grid[gy * GRID_W + gx] = C_EMPTY;
    draw_cell(gx, gy);
    spawn_particles(cell_px(gx), cell_py(gy), COL_BUFF, 6);
    if (owner == 0) {
        blocks_broken++;
        add_score(10);
        sfx_start(5);
    } else {
        ghost_blocks_broken++;
        sfx_start(5);
    }
    if (c == C_EGG) {
        /* ovo quebrado: nasce fantasma se houver reserva */
        if (ghosts_reserve > 0) {
            int i;
            for (i = 0; i < NGHOST; i++) {
                if (!ghost_on[i]) {
                    ghosts_reserve--;
                    ghost_on[i] = 1;
                    ghost_gx[i] = gx; ghost_gy[i] = gy;
                    ghost_x[i] = cell_px(gx);
                    ghost_y[i] = cell_py(gy);
                    ghost_tx[i] = gx; ghost_ty[i] = gy;
                    ghost_moving[i] = 0;
                    ghost_stun[i] = 30;
                    ghost_break_t[i] = 0;
                    ghost_type[i] = rnd(3);
                    ghost_dir[i] = rnd(4);
                    ghosts_alive++;
                    ghosts_left = ghosts_alive + ghosts_reserve;
                    break;
                }
            }
        }
    }
    return 1;
}

static void crush_ghost(int i, int combo)
{
    ghost_on[i] = 0;
    ghost_moving[i] = 0;
    ghosts_alive--;
    ghosts_left = ghosts_alive + ghosts_reserve;
    ghosts_crushed++;
    add_score(100 * combo);
    spawn_particles(ghost_x[i], ghost_y[i], COL_MAGENTA, 8);
    sfx_start(2);
    if (ghosts_reserve > 0) {
        if (hatch_timer > 150)
            hatch_timer = 150;
    }
}

static int update_slides(void)  /* devolve 1 se heroi esmagado */
{
    int i, s;
    for (i = 0; i < NSLIDE; i++) {
        if (!slide_on[i])
            continue;
        for (s = 0; s < 4; s++) {
            int dir = slide_dir[i];
            int nx = slide_x[i] + dir_dx[dir];
            int ny = slide_y[i] + dir_dy[dir];
            /* alinhado numa celula? olha a proxima (so no eixo
               do movimento: no outro eixo sempre estaria) */
            {
                int aligned = 0;
                if (dir_dx[dir] != 0) {
                    if (nx == cell_px(slide_gx[i]) +
                              dir_dx[dir] * CELL_W)
                        aligned = 1;
                } else if (ny == cell_py(slide_gy[i]) +
                                  dir_dy[dir] * CELL_H) {
                    aligned = 1;
                }
                if (aligned) {
                int tg_x = slide_gx[i] + dir_dx[dir];
                int tg_y = slide_gy[i] + dir_dy[dir];
                if (cell_at(tg_x, tg_y) != C_EMPTY) {
                    /* para na celula atual */
                    slide_x[i] = cell_px(slide_gx[i]);
                    slide_y[i] = cell_py(slide_gy[i]);
                    grid[slide_gy[i] * GRID_W + slide_gx[i]] =
                        (unsigned char)slide_kind[i];
                    draw_cell(slide_gx[i], slide_gy[i]);
                    slide_on[i] = 0;
                    sfx_start(3);
                    gem_check_pending = 1;
                    break;
                }
                slide_gx[i] = tg_x;
                slide_gy[i] = tg_y;
                }
            }
            slide_x[i] = nx;
            slide_y[i] = ny;
            /* esmaga quem estiver no caminho */
            {
                int g;
                for (g = 0; g < NGHOST; g++) {
                    if (ghost_on[g]) {
                        int dx = ghost_x[g] - slide_x[i];
                        int dy = ghost_y[g] - slide_y[i];
                        if (dx > -7) {
                            if (dx < 7) {
                                if (dy > -7) {
                                    if (dy < 7) {
                                        slide_kills[i]++;
                                        crush_ghost(g, slide_kills[i]);
                                    }
                                }
                            }
                        }
                    }
                }
                if (slide_owner[i] == 1) {
                    int dx = hero_x - slide_x[i];
                    int dy = hero_y - slide_y[i];
                    if (invuln <= 0) {
                        if (dx > -7) {
                            if (dx < 7) {
                                if (dy > -7) {
                                    if (dy < 7)
                                        return 1;
                                }
                            }
                        }
                    }
                }
            }
        }
    }
    return 0;
}

static void check_gem_bonus(void)
{
    int gx, gy;
    if (gem_bonus_done)
        return;
    for (gy = 0; gy < GRID_H; gy++) {
        for (gx = 0; gx + 2 < GRID_W; gx++) {
            if (cell_at(gx, gy) == C_GEM) {
                if (cell_at(gx + 1, gy) == C_GEM) {
                    if (cell_at(gx + 2, gy) == C_GEM)
                        goto bonus;
                }
            }
        }
    }
    for (gx = 0; gx < GRID_W; gx++) {
        for (gy = 0; gy + 2 < GRID_H; gy++) {
            if (cell_at(gx, gy) == C_GEM) {
                if (cell_at(gx, gy + 1) == C_GEM) {
                    if (cell_at(gx, gy + 2) == C_GEM)
                        goto bonus;
                }
            }
        }
    }
    return;
bonus:
    gem_bonus_done = 1;
    gem_bonus_count++;
    add_score(1000);
    sfx_start(6);
}

/* ---------------- heroi ---------------- */
static int dir_from_input(int input)
{
    if (input & MOVE_RIGHT) return 0;
    if (input & MOVE_LEFT) return 1;
    if (input & MOVE_DOWN) return 2;
    if (input & MOVE_UP) return 3;
    return -1;
}

static void update_hero(int input, int fire_edge)
{
    if (push_cooldown > 0)
        push_cooldown--;
    if (hero_moving) {
        int tx = cell_px(hero_tx);
        int ty = cell_py(hero_ty);
        int step;
        for (step = 0; step < 2; step++) {
            if (hero_x < tx) hero_x++;
            else if (hero_x > tx) hero_x--;
            if (hero_y < ty) hero_y++;
            else if (hero_y > ty) hero_y--;
        }
        if (hero_x == tx) {
            if (hero_y == ty) {
                hero_gx = hero_tx;
                hero_gy = hero_ty;
                hero_moving = 0;
            }
        }
        return;
    }
    hero_gx = (hero_x + 1 - OX) / CELL_W;
    hero_gy = (hero_y + 1 - OY) / CELL_H;
    {
        int d = dir_from_input(input);
        if (d >= 0) {
            int nx, ny, c;
            hero_dir = d;
            nx = hero_gx + dir_dx[d];
            ny = hero_gy + dir_dy[d];
            c = cell_at(nx, ny);
            if (c == C_EMPTY) {
                hero_tx = nx; hero_ty = ny;
                hero_moving = 1;
            } else if (push_cooldown <= 0) {
                if (try_kick(nx, ny, d, 0))
                    push_cooldown = 10;
            }
        } else if (fire_edge) {
            int nx = hero_gx + dir_dx[hero_dir];
            int ny = hero_gy + dir_dy[hero_dir];
            if (push_cooldown <= 0) {
                if (try_kick(nx, ny, hero_dir, 0))
                    push_cooldown = 10;
            }
        }
    }
}

/* ---------------- fantasmas ---------------- */
static int ghost_speed_step(int i)
{
    /* 1 px/quadro; niveis altos e tipo 2 as vezes 2 */
    if (level_no >= 5) {
        if (((frame_no + i) & 3) == 0)
            return 2;
    }
    if (ghost_type[i] == 2) {
        if (((frame_no + i) & 7) == 0)
            return 2;
    }
    return 1;
}

static void update_ghost(int i)
{
    int step, steps;
    if (!ghost_on[i])
        return;
    if (ghost_stun[i] > 0) {
        ghost_stun[i]--;
        return;
    }
    if (ghost_break_t[i] > 0) {
        ghost_break_t[i]--;
        ghost_x[i] = cell_px(ghost_gx[i]) + ((frame_no & 2) ? 1 : -1);
        if (ghost_break_t[i] == 0) {
            ghost_x[i] = cell_px(ghost_gx[i]);
            /* quebra o bloco a frente (sem deslizar) */
            {
                int bx = ghost_break_gx[i];
                int by = ghost_break_gy[i];
                int c = cell_at(bx, by);
                if (c == C_ICE || c == C_EGG) {
                    grid[by * GRID_W + bx] = C_EMPTY;
                    draw_cell(bx, by);
                    ghost_blocks_broken++;
                    spawn_particles(cell_px(bx), cell_py(by),
                                    COL_BUFF, 8);
                    sfx_start(5);
                }
            }
        }
        return;
    }
    if (ghost_moving[i]) {
        int tx = cell_px(ghost_tx[i]);
        int ty = cell_py(ghost_ty[i]);
        steps = ghost_speed_step(i);
        for (step = 0; step < steps; step++) {
            if (ghost_x[i] < tx) ghost_x[i]++;
            else if (ghost_x[i] > tx) ghost_x[i]--;
            if (ghost_y[i] < ty) ghost_y[i]++;
            else if (ghost_y[i] > ty) ghost_y[i]--;
        }
        if (ghost_x[i] == tx) {
            if (ghost_y[i] == ty) {
                ghost_gx[i] = ghost_tx[i];
                ghost_gy[i] = ghost_ty[i];
                ghost_moving[i] = 0;
            }
        }
        return;
    }
    ghost_gx[i] = (ghost_x[i] + 1 - OX) / CELL_W;
    ghost_gy[i] = (ghost_y[i] + 1 - OY) / CELL_H;
    /* decide: persegue, vagueia, quebra ou empurra */
    {
        int tries, d = ghost_dir[i];
        int want = -1;
        if (rnd(100) < 45 + level_no * 2) {
            int dx = hero_gx - ghost_gx[i];
            int dy = hero_gy - ghost_gy[i];
            if (dx > 0) want = 0;
            else if (dx < 0) want = 1;
            if (dy > 0) {
                if (rnd(2)) want = 2;
            } else if (dy < 0) {
                if (rnd(2)) want = 3;
            }
            if (want >= 0)
                d = want;
        }
        for (tries = 0; tries < 4; tries++) {
            int nx = ghost_gx[i] + dir_dx[d];
            int ny = ghost_gy[i] + dir_dy[d];
            int c = cell_at(nx, ny);
            if (c == C_EMPTY) {
                if (!actor_at_cell(nx, ny, i) || rnd(4) == 0) {
                    ghost_dir[i] = d;
                    ghost_tx[i] = nx;
                    ghost_ty[i] = ny;
                    ghost_moving[i] = 1;
                    return;
                }
            } else if (c == C_ICE || c == C_EGG) {
                int beyond = cell_at(nx + dir_dx[d], ny + dir_dy[d]);
                int act = 0;
                if (ghost_type[i] == 1) {
                    if (rnd(100) < 55) act = 1;      /* quebra */
                } else if (ghost_type[i] == 2) {
                    if (beyond == C_EMPTY) {
                        if (rnd(100) < 45) act = 2;  /* empurra */
                    } else if (rnd(100) < 20) act = 1;
                } else {
                    if (rnd(100) < 18) act = 1;
                    else if (beyond == C_EMPTY) {
                        if (rnd(100) < 15) act = 2;
                    }
                }
                if (act == 1) {
                    ghost_dir[i] = d;
                    ghost_break_gx[i] = nx;
                    ghost_break_gy[i] = ny;
                    ghost_break_t[i] = 18;
                    return;
                }
                if (act == 2) {
                    ghost_dir[i] = d;
                    if (start_slide(nx, ny, d, 1)) {
                        sfx_start(1);
                        return;
                    }
                }
            }
            d = (d + 1 + rnd(3)) & 3;
        }
        ghost_dir[i] = d;
    }
}

static void hatch_reserve(void)
{
    int i, gx, gy, tries;
    if (ghosts_reserve <= 0)
        return;
    if (ghosts_alive >= NGHOST)
        return;
    /* nasce de um ovo, se houver; senao num ponto de nascimento */
    for (tries = 0; tries < 40; tries++) {
        gx = 1 + rnd(GRID_W - 2);
        gy = 1 + rnd(GRID_H - 2);
        if (cell_at(gx, gy) == C_EGG) {
            grid[gy * GRID_W + gx] = C_EMPTY;
            draw_cell(gx, gy);
            goto born;
        }
    }
    for (i = 0; i < nspawn; i++) {
        gx = spawn_gx[i];
        gy = spawn_gy[i];
        if (cell_at(gx, gy) == C_EMPTY) {
            if (!actor_at_cell(gx, gy, -1))
                goto born;
        }
    }
    return;
born:
    for (i = 0; i < NGHOST; i++) {
        if (!ghost_on[i]) {
            ghosts_reserve--;
            ghost_on[i] = 1;
            ghost_gx[i] = gx; ghost_gy[i] = gy;
            ghost_x[i] = cell_px(gx);
            ghost_y[i] = cell_py(gy);
            ghost_tx[i] = gx; ghost_ty[i] = gy;
            ghost_moving[i] = 0;
            ghost_stun[i] = 30;
            ghost_break_t[i] = 0;
            ghost_type[i] = rnd(3);
            ghost_dir[i] = rnd(4);
            ghosts_alive++;
            ghosts_left = ghosts_alive + ghosts_reserve;
            spawn_particles(ghost_x[i], ghost_y[i], COL_MAGENTA, 8);
            sfx_start(5);
            return;
        }
    }
}

static int hero_touched(void)
{
    int i;
    if (invuln > 0)
        return 0;
    for (i = 0; i < NGHOST; i++) {
        if (ghost_on[i]) {
            if (ghost_stun[i] <= 0) {
                int dx = ghost_x[i] - hero_x;
                int dy = ghost_y[i] - hero_y;
                if (dx > -7) {
                    if (dx < 7) {
                        if (dy > -7) {
                            if (dy < 7)
                                return 1;
                        }
                    }
                }
            }
        }
    }
    return 0;
}

static void music_tick(void)
{
    if (music_timer > 0) {
        music_timer--;
        return;
    }
    music_timer = 7;
    {
        unsigned int n = music_notes[music_step];
        unsigned int b = music_bass[music_step];
        music_step = (music_step + 1) & 63;
        /* melodia no canal B (o A e dos efeitos) */
        if (n)
            ay_tone(1, (int)n, 6);
        else if (b)
            ay_tone(1, (int)b, 5);
        else
            ay_tone(1, 0, 0);
    }
}

static void banner(const char *a, const char *b, int frames)
{
    int i;
    rect_fast(14, 74, 100, 40, COL_MAGENTA);
    rect_fast(16, 76, 96, 36, COL_CYAN);
    draw_text_c(84, a, COL_MAGENTA, 2);
    draw_text_c(102, b, COL_BUFF, 1);
    for (i = 0; i < frames; i++) {
        sfx_tick(1);
        frame_wait();
        frame_no++;
    }
    sound_off();
}

static void play_game(void)
{
    int prev_input = 0xFFFF;
    score = 0;
    lives = 3;
    level_no = 1;
    blocks_pushed = 0;
    blocks_broken = 0;
    ghost_blocks_broken = 0;
    ghosts_crushed = 0;
    deaths_count = 0;
    levels_cleared = 0;
    gem_bonus_count = 0;
    wall_stuns = 0;
    extra_lives = 0;
    next_extra = 10000;
    music_step = 0;
    music_timer = 0;
    rng_state = (int)ticks | 1;
    setup_level();
    level_intro();

    while (lives > 0) {
        int input, dt, step, died = 0;
        unsigned int now = ticks;
        static unsigned int last_ticks;
        dt = (int)((now - last_ticks) / 12U);
        last_ticks = now;
        if (dt < 1) dt = 1;
        if (dt > 6) dt = 6;
        frame_no++;
        if (level_no != drawn_level) {   /* poke/transicao externa */
            setup_level();
        }
        input = read_input();
        erase_entities();
        for (step = 0; step < dt; step++) {
            int fire_edge = 0;
            int i;
            if (step == 0) {
                if (input & MOVE_FIRE) {
                    if (!(prev_input & MOVE_FIRE))
                        fire_edge = 1;
                }
            }
            update_hero(input, fire_edge);
            for (i = 0; i < NGHOST; i++)
                update_ghost(i);
            if (update_slides())
                died = 1;
            if (gem_check_pending) {
                gem_check_pending = 0;
                check_gem_bonus();
            }
            if (invuln > 0)
                invuln--;
            if (hatch_timer > 0) {
                hatch_timer--;
                if (hatch_timer == 0) {
                    hatch_reserve();
                    hatch_timer = 360;
                }
            }
            time_frames++;
            if (time_frames >= 30) {
                time_frames = 0;
                if (time_left > 0)
                    time_left--;
                if (time_left <= 0)
                    died = 2;
            }
            if (hero_touched())
                died = 1;
        }
        prev_input = input;

        if (ghosts_left <= 0) {
            levels_cleared++;
            add_score(time_left * 10 + 200);
            draw_entities();
            draw_hud(0);
            sfx_start(6);
            banner("NIVEL OK!", "BONUS DE TEMPO", 55);
            level_no++;
            setup_level();
            level_intro();
            prev_input = 0xFFFF;
            continue;
        }
        if (died) {
            lives--;
            deaths_count++;
            draw_entities();
            draw_hud(0);
            sfx_start(4);
            banner(died == 2 ? "SEM TEMPO!" : "PEGARAM VOCE!",
                   lives > 0 ? "TENTE DE NOVO" : "FIM", 55);
            if (lives <= 0)
                return;
            setup_level();
            prev_input = 0xFFFF;
            continue;
        }
        draw_entities();
        draw_hud(0);
        sfx_tick(dt);
        music_tick();
        frame_wait();
    }
}

/* ---------------- titulo e fim de jogo ---------------- */
static void draw_title(void)
{
    level_no = 1;
    score = 0;
    lives = 3;
    setup_level();
    draw_entities();
    rect_fast(10, 18, 108, 62, COL_MAGENTA);
    rect_fast(12, 20, 104, 58, COL_CYAN);
    draw_text_c(26, "BOOTSKELL", COL_MAGENTA, 3);
    draw_text_c(24, "BOOTSKELL", COL_BUFF, 3);
    draw_text_c(46, "MC-1000 PL48", COL_MAGENTA, 2);
    draw_text_c(62, "ROM B + PL48 48KB", COL_MAGENTA, 1);
    blit_sprite(28, 84, 3, 12, spr_pl_down1, 0);
    blit_sprite(88, 84, 3, 12, spr_gh_mag1, 0);
    rect_fast(8, 104, 112, 62, COL_MAGENTA);
    draw_text_c(108, "CHUTE BLOCOS DE GELO", COL_BUFF, 1);
    draw_text_c(117, "ESMAGE OS FANTASMAS", COL_BUFF, 1);
    draw_text_c(126, "ELES QUEBRAM E EMPURRAM", COL_CYAN, 1);
    draw_text_c(135, "ALINHE 3 GEMAS - BONUS", COL_ORANGE, 1);
    draw_text_c(144, "O P Q A MOVE - M CHUTA", COL_CYAN, 1);
    draw_text_c(153, "PAREDE ATORDOA FANTASMA", COL_CYAN, 1);
    if (hi_score > 0) {
        draw_text(30, 170, "RECORDE", COL_MAGENTA, 1);
        draw_num(62, 170, hi_score, 5, COL_MAGENTA);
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
                sound_off();
                return;
            }
        }
        prev = input;
        frame_wait();
        frame_no++;
        music_tick();
        if ((frame_no & 15) == 0) {
            rect_fast(8, 180, 112, 9, COL_CYAN);
            if ((frame_no >> 4) & 1)
                draw_text_c(182, "M TECLADO - FOGO JOYSTICK",
                            COL_MAGENTA, 1);
        }
    }
}

static void game_over_screen(void)
{
    int input, prev = 0xFFFF;
    draw_scene();
    draw_entities();
    rect_fast(14, 52, 100, 84, COL_MAGENTA);
    rect_fast(16, 54, 96, 80, COL_CYAN);
    draw_text_c(64, "FIM DE JOGO", COL_MAGENTA, 2);
    draw_text_c(62, "FIM DE JOGO", COL_BUFF, 2);
    draw_text(26, 86, "PONTOS", COL_MAGENTA, 1);
    draw_num(54, 86, score, 5, COL_MAGENTA);
    draw_text(26, 96, "NIVEIS", COL_MAGENTA, 1);
    draw_num(54, 96, (unsigned int)levels_cleared, 2, COL_MAGENTA);
    draw_text(26, 106, "ESMAGADOS", COL_MAGENTA, 1);
    draw_num(66, 106, (unsigned int)ghosts_crushed, 2, COL_MAGENTA);
    draw_text(26, 116, "RECORDE", COL_MAGENTA, 1);
    draw_num(58, 116, hi_score, 5, COL_MAGENTA);
    if (score >= hi_score) {
        if (score > 0)
            draw_text_c(128, "NOVO RECORDE!", COL_ORANGE, 1);
    }
    for (;;) {
        input = read_input();
        if (input & MOVE_FIRE) {
            if (!(prev & MOVE_FIRE)) {
                sound_off();
                return;
            }
        }
        prev = input;
        frame_wait();
        frame_no++;
        if ((frame_no & 15) == 0) {
            rect_fast(24, 140, 80, 8, COL_CYAN);
            if ((frame_no >> 4) & 1)
                draw_text_c(142, "FOGO VOLTA", COL_MAGENTA, 1);
        }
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
        page[i] = 0xFF;
    *MC_PLAY = 0x01;
    *MC_PLAYMX = 0x01;
    *MC_HEAD = 0x00;
    *MC_RCRDPT = 0x010B;
    for (i = 0; i < 16; i++)
        MC_RECORD[i] = 0;
    for (i = 0; i < 4; i++)
        MC_KEY0[i] = 0xFF;
    *MC_JOB = 0xC9;
    *MC_SCOREA = 0;
    *MC_SCOREB = 0;
    *MC_SHAPE0 = 0xFF;
    *MC_JOBM = 0xC9;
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
    z80_outp(0x80, 0x9A);           /* MC6847 CG6, CSS=1 */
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
