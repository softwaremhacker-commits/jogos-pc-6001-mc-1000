/*
 * MOON RAIDERS MC-1000 - conversao homebrew para o CCE MC-1000
 * ----------------------------------------------------------------
 * EXIGE ROM B + expansao PL48 (48 KB de RAM). NAO roda na maquina
 * base de 16 KB nem so com a ROM A: o binario passa de 16 KB de
 * proposito, para caber o escopo maior. Conjunto
 * "PC 6001 - PL48 + MC 1000", pedido de Marcelo Coelho Silva
 * em 2026-12-18. Nao publicado ainda.
 *
 * Recriacao ORIGINAL, escrita do zero em C (z88dk, +mc1000), a
 * partir das descricoes publicas localizadas do Moon Raiders do
 * NEC PC-6001 (homebrew de 2010 em cartucho, RAM=32k na fonte de
 * colecionadores; acao espacial). Nenhuma descricao publica de
 * regras detalhadas foi localizada, entao as regras de detalhe
 * abaixo sao originais, criadas para o titulo: defender os seis
 * cristais de minerio da colonia lunar dos saqueadores que
 * descem com raio trator para rouba-los. Nenhuma ROM foi baixada
 * e nenhum codigo, desenho ou som do original foi copiado:
 * sprites, sons, setores e regras sao originais.
 * Preparado por Marcelo Coelho Silva.
 *
 * Memoria PL48: RAM 0x0000-0xBFFF, mas 0x8000-0x9FFF e a janela
 * da VRAM (bit0 da porta 0x80 = 0), por isso codigo/dados/BSS
 * ficam abaixo de 0x8000 (conferido no.map) e a VRAM CG6 segue
 * em 0x8000. Motor dos portes provados: modo de jogo/TLOAD,
 * pagina 0x0100 reinicializada, placar espelhado, IRQ propria de
 * 368 Hz sem encadear a da ROM, matriz direta pelo AY (reg7
 * reescrito a cada varredura), modo escolhido por quem comeca
 * (M = teclado, fogo = joystick; nao misturar: Q e o "baixo" do
 * joystick 1), desenho incremental com save-under.
 * Video CG6 128x192, porta 0x80=0x98, CSS=0 (verde/amarelo/azul/
 * vermelho): azul e o ceu lunar, amarelo o solo e os cristais,
 * verde a nave e a colonia, vermelho os saqueadores e o perigo.
 * CSS=1 daria ceu magenta e tiraria verde e vermelho.
 */

#include <stdint.h>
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
#define MAXE        12
#define MAXPB       6
#define MAXEB       12
#define MAXPART     48
#define NCR         6
#define NSAVE       24
#define SLOT_SHIP   0
#define SLOT_EN     1
#define SLOT_BOSS   13
#define SLOT_CR     16
#define SLOT_PU     22

/* tipos de saqueador */
#define TP_SCOUT    0
#define TP_THIEF    1
#define TP_HUNTER   2
#define TP_CARRIER  3
#define TP_ARMOR    4
#define TP_DRONE    5

/* estados do saqueador */
#define EN_DEAD     0
#define EN_ENTER    1
#define EN_SEEK     2
#define EN_BEAM     3
#define EN_CARRY    4
#define EN_HUNT     5
#define EN_DIVE     6
#define EN_LEAVE    7
#define EN_BOOM     8

/* estados do cristal */
#define CR_LOST     0
#define CR_GROUND   1
#define CR_LIFTED   2
#define CR_FALLING  3
#define CR_CARRIED  4

/* estados da partida */
#define ST_PREPARE  0
#define ST_PLAY     1
#define ST_DEATH    2
#define ST_CLEAR    3
#define ST_OVER     4

static void plot(int x, int y, unsigned char c);
static void rect_fast(int x, int y, int w, int h, unsigned char c);

/* plot/rect_fast em assembly, reaproveitados do Freeway v2 */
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
    {'A', {2,5,7,5,5}}, {'B', {6,5,6,5,6}}, {'C', {3,4,4,4,3}},
    {'D', {6,5,5,5,6}}, {'E', {7,4,6,4,7}}, {'F', {7,4,6,4,4}},
    {'G', {3,4,5,5,3}}, {'H', {5,5,7,5,5}}, {'I', {7,2,2,2,7}},
    {'J', {1,1,1,5,2}}, {'L', {4,4,4,4,7}},
    {'M', {5,7,7,5,5}}, {'N', {5,7,7,7,5}}, {'O', {2,5,5,5,2}},
    {'P', {6,5,6,4,4}}, {'R', {6,5,6,5,5}},
    {'S', {3,4,2,1,6}}, {'T', {7,2,2,2,2}}, {'U', {5,5,5,5,7}},
    {'V', {5,5,5,5,2}}, 
    {'Y', {5,5,2,2,2}}, {'K', {5,5,6,5,5}},
    {'Q', {2,5,5,6,3}}, {'W', {5,5,7,7,5}},
    {'X', {5,5,2,5,5}}, {'Z', {7,1,2,4,7}},
    {':', {0,2,0,2,0}}, {'+', {0,2,7,2,0}},
    {'-', {0,0,7,0,0}}, {'!', {2,2,2,0,2}}, 
    {'/', {1,1,2,4,4}},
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
    int n = 0;
    while (s[n])
        n++;
    return n * 4 * scale - scale;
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
        unsigned int q = 0;
        while (value >= 10) {
            value -= 10;
            q++;
        }
        buf[i] = (char)('0' + value);
        value = q;
    }
    buf[digits] = 0;
    draw_text(x, y, buf, c, 1);
}


/* ---------------- sprites originais 12x8 (mascara+dados) ------- */
static const unsigned char spr_ship1[] = { 0x00,0x00,0x3C,0x14,0x00,0x00,0x00,0x00,0xFF,0x41,0x00,0x00,0x00,0x00,0xFF,0x00,0x00,0x00,0x03,0x00,0xFF,0x14,0xC0,0x00,0x0F,0x00,0xFF,0x00,0xF0,0x00,0x3F,0x00,0x00,0x00,0xFC,0x00,0xF0,0x00,0x00,0x00,0x0F,0x00,0x30,0x30,0x00,0x00,0x0C,0x0C }; /* 12x8 */
static const unsigned char spr_ship2[] = { 0x00,0x00,0x3C,0x14,0x00,0x00,0x00,0x00,0xFF,0x14,0x00,0x00,0x00,0x00,0xFF,0x00,0x00,0x00,0x03,0x01,0xFF,0x41,0xC0,0x40,0x0F,0x00,0xFF,0x00,0xF0,0x00,0x3F,0x15,0x00,0x00,0xFC,0x54,0xF0,0x00,0x00,0x00,0x0F,0x00,0x30,0x30,0x00,0x00,0x0C,0x0C }; /* 12x8 */
static const unsigned char spr_scout1[] = { 0x00,0x00,0xFF,0xFF,0x00,0x00,0x0F,0x0F,0xFF,0x55,0xF0,0xF0,0x3F,0x35,0xFF,0x55,0xFC,0x5C,0xFF,0xF7,0xFF,0xFF,0xFF,0xDF,0x3F,0x3F,0xFF,0xFF,0xFC,0xFC,0x0C,0x0C,0xC3,0xC3,0x30,0x30,0x00,0x00,0xC3,0xC3,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00 }; /* 12x8 */
static const unsigned char spr_scout2[] = { 0x00,0x00,0xFF,0xFF,0x00,0x00,0x0F,0x0F,0xFF,0x00,0xF0,0xF0,0x3F,0x35,0xFF,0x55,0xFC,0x5C,0xFF,0xF3,0xFF,0xFF,0xFF,0xCF,0x3F,0x3F,0xFF,0xFF,0xFC,0xFC,0x0C,0x0C,0xC3,0xC3,0x30,0x30,0x00,0x00,0xC3,0xC3,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00 }; /* 12x8 */
static const unsigned char spr_thief1[] = { 0x00,0x00,0x3C,0x14,0x00,0x00,0x03,0x03,0xFF,0xFF,0xC0,0xC0,0x0F,0x0D,0xFF,0x55,0xF0,0x70,0x3F,0x37,0xFF,0x55,0xFC,0xDC,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0x33,0x33,0xFF,0xD7,0xCC,0xCC,0x0C,0x0C,0x00,0x00,0x30,0x30,0x30,0x10,0x00,0x00,0x0C,0x04 }; /* 12x8 */
static const unsigned char spr_thief2[] = { 0x00,0x00,0x3C,0x14,0x00,0x00,0x03,0x03,0xFF,0xFF,0xC0,0xC0,0x0F,0x0D,0xFF,0x55,0xF0,0x70,0x3F,0x33,0xFF,0x00,0xFC,0xCC,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0x33,0x33,0xFF,0xC3,0xCC,0xCC,0x0C,0x0C,0x00,0x00,0x30,0x30,0x30,0x00,0x00,0x00,0x0C,0x00 }; /* 12x8 */
static const unsigned char spr_hunter1[] = { 0xC0,0xC0,0x3C,0x3C,0x03,0x03,0xF0,0xF0,0xFF,0xD7,0x0F,0x0F,0x3F,0x3F,0xFF,0xFF,0xFC,0xFC,0x0F,0x0D,0xFF,0xFF,0xF0,0x70,0x03,0x03,0xFF,0xFF,0xC0,0xC0,0x0F,0x0F,0x3C,0x14,0xF0,0xF0,0x3C,0x3C,0x00,0x00,0x3C,0x3C,0xC0,0xC0,0x00,0x00,0x03,0x03 }; /* 12x8 */
static const unsigned char spr_hunter2[] = { 0xC0,0xC0,0x3C,0x3C,0x03,0x03,0xF0,0xF0,0xFF,0xC3,0x0F,0x0F,0x3F,0x3F,0xFF,0xFF,0xFC,0xFC,0x0F,0x0C,0xFF,0xFF,0xF0,0x30,0x03,0x03,0xFF,0xFF,0xC0,0xC0,0x0F,0x0F,0x3C,0x00,0xF0,0xF0,0x3C,0x3C,0x00,0x00,0x3C,0x3C,0xC0,0xC0,0x00,0x00,0x03,0x03 }; /* 12x8 */
static const unsigned char spr_carrier1[] = { 0x0F,0x0F,0xFF,0xFF,0xF0,0xF0,0x3F,0x35,0xFF,0x55,0xFC,0x5C,0xFF,0xF7,0xFF,0xFF,0xFF,0xDF,0xFF,0xFF,0xFF,0x55,0xFF,0xFF,0x3F,0x3F,0xFF,0xFF,0xFC,0xFC,0x0C,0x0C,0xFF,0xD7,0x30,0x30,0x30,0x30,0x3C,0x14,0x0C,0x0C,0x00,0x00,0x00,0x00,0x00,0x00 }; /* 12x8 */
static const unsigned char spr_carrier2[] = { 0x0F,0x0F,0xFF,0xFF,0xF0,0xF0,0x3F,0x30,0xFF,0x00,0xFC,0x0C,0xFF,0xF7,0xFF,0xFF,0xFF,0xDF,0xFF,0xFF,0xFF,0x00,0xFF,0xFF,0x3F,0x3F,0xFF,0xFF,0xFC,0xFC,0x0C,0x0C,0xFF,0xC3,0x30,0x30,0x30,0x30,0x3C,0x14,0x0C,0x0C,0x00,0x00,0x00,0x00,0x00,0x00 }; /* 12x8 */
static const unsigned char spr_armor1[] = { 0x03,0x01,0xFF,0x55,0xC0,0x40,0x0F,0x07,0xFF,0xFF,0xF0,0xD0,0x3F,0x1D,0xFF,0x55,0xFC,0x74,0xFF,0x77,0xFF,0x55,0xFF,0xDD,0xFF,0x7F,0xFF,0xFF,0xFF,0xFD,0x3F,0x1F,0xFF,0x55,0xFC,0xF4,0x0F,0x05,0xFF,0xD7,0xF0,0x50,0x03,0x01,0x00,0x00,0xC0,0x40 }; /* 12x8 */
static const unsigned char spr_armor2[] = { 0x03,0x01,0xFF,0x55,0xC0,0x40,0x0F,0x03,0xFF,0xFF,0xF0,0xC0,0x3F,0x1D,0xFF,0x55,0xFC,0x74,0xFF,0x33,0xFF,0x00,0xFF,0xCC,0xFF,0x7F,0xFF,0xFF,0xFF,0xFD,0x3F,0x0F,0xFF,0x00,0xFC,0xF0,0x0F,0x05,0xFF,0xD7,0xF0,0x50,0x03,0x00,0x00,0x00,0xC0,0x00 }; /* 12x8 */
static const unsigned char spr_drone1[] = { 0x00,0x00,0x3C,0x3C,0x00,0x00,0x00,0x00,0xFF,0xD7,0x00,0x00,0x03,0x03,0xFF,0xFF,0xC0,0xC0,0x0F,0x0D,0xFF,0xFF,0xF0,0x70,0x03,0x03,0xFF,0xFF,0xC0,0xC0,0x00,0x00,0xC3,0xC3,0x00,0x00,0x03,0x03,0x00,0x00,0xC0,0xC0,0x00,0x00,0x00,0x00,0x00,0x00 }; /* 12x8 */
static const unsigned char spr_drone2[] = { 0x00,0x00,0x3C,0x3C,0x00,0x00,0x00,0x00,0xFF,0xC3,0x00,0x00,0x03,0x03,0xFF,0xFF,0xC0,0xC0,0x0F,0x0C,0xFF,0xFF,0xF0,0x30,0x03,0x03,0xFF,0xFF,0xC0,0xC0,0x00,0x00,0xC3,0xC3,0x00,0x00,0x03,0x03,0x00,0x00,0xC0,0xC0,0x00,0x00,0x00,0x00,0x00,0x00 }; /* 12x8 */
static const unsigned char spr_boom[] = { 0xC0,0xC0,0xC3,0x41,0x03,0x03,0x30,0x30,0xFF,0x7D,0x0C,0x0C,0x0F,0x0D,0xFF,0xFF,0xF0,0x70,0xFF,0x7D,0xFF,0x55,0xFF,0x7D,0xFF,0x7D,0xFF,0x55,0xFF,0x7D,0x0F,0x0D,0xFF,0xFF,0xF0,0x70,0x30,0x30,0xFF,0x7D,0x0C,0x0C,0xC0,0xC0,0xC3,0x41,0x03,0x03 }; /* 12x8 */
static const unsigned char spr_crystal1[] = { 0x00,0x00,0x3C,0x14,0x00,0x00,0x00,0x00,0xFF,0x55,0x00,0x00,0x03,0x01,0xFF,0x41,0xC0,0x40,0x03,0x01,0xFF,0x00,0xC0,0x40,0x03,0x01,0xFF,0x00,0xC0,0x40,0x00,0x00,0xFF,0x41,0x00,0x00,0x00,0x00,0xFF,0x55,0x00,0x00,0x00,0x00,0x3C,0x14,0x00,0x00 }; /* 12x8 */
static const unsigned char spr_crystal2[] = { 0x00,0x00,0x3C,0x14,0x00,0x00,0x00,0x00,0xFF,0x00,0x00,0x00,0x03,0x01,0xFF,0x41,0xC0,0x40,0x03,0x00,0xFF,0x55,0xC0,0x00,0x03,0x01,0xFF,0x00,0xC0,0x40,0x00,0x00,0xFF,0x14,0x00,0x00,0x00,0x00,0xFF,0x55,0x00,0x00,0x00,0x00,0x3C,0x00,0x00,0x00 }; /* 12x8 */
static const unsigned char spr_power[] = { 0x0F,0x00,0xFF,0x00,0xF0,0x00,0x3F,0x05,0xFF,0x55,0xFC,0x50,0xF0,0x10,0x00,0x00,0x0F,0x04,0xF0,0x10,0x00,0x00,0x0F,0x04,0xF0,0x10,0x00,0x00,0x0F,0x04,0xF0,0x10,0x00,0x00,0x0F,0x04,0x3F,0x05,0xFF,0x55,0xFC,0x50,0x0F,0x00,0xFF,0x00,0xF0,0x00 }; /* 12x8 */

static void blit_sprite(int x, int y, int wb, int h,
                        const unsigned char *spr, int mirror);
/* blit especializado 12x8 (wb=3, h=8, sem espelho): shifts de
 * 0/2/4/6 bits desenrolados com rrca/rlca+mascara, sem laco de
 * deslocamento por byte (o generico dos portes anteriores era
 * lento demais com 18 inimigos por quadro). */
#asm
_blit_sprite:
    push ix
    ld ix,0
    add ix,sp
    ld l,(ix+6)         ; spr
    ld h,(ix+7)
    ld (bs_spr),hl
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
    ld a,8
    ld (bs_rows),a
bs_row:
    ; linha do sprite: m0 d0 m1 d1 m2 d2 (intercalado)
    ld hl,(bs_spr)
    ld a,(hl)
    ld (bs_m),a
    inc hl
    ld a,(hl)
    ld (bs_d),a
    inc hl
    ld a,(hl)
    ld (bs_m+1),a
    inc hl
    ld a,(hl)
    ld (bs_d+1),a
    inc hl
    ld a,(hl)
    ld (bs_m+2),a
    inc hl
    ld a,(hl)
    ld (bs_d+2),a
    inc hl
    ld (bs_spr),hl
    ld hl,bs_m
    ld de,bs_om
    call bs_shift3
    ld hl,bs_d
    ld de,bs_od
    call bs_shift3
    ld hl,(bs_dst)
    ld de,bs_om
    ld bc,bs_od
    ld a,4
    ld (bs_cols),a
bs_merge:
    ld a,(de)
    or a
    jr z,bs_skip
    cpl
    and (hl)
    ld (bs_tmp),a
    ld a,(bc)
    push hl
    ld hl,bs_tmp
    or (hl)
    pop hl
    ld (hl),a
bs_skip:
    inc hl
    inc de
    inc bc
    ld a,(bs_cols)
    dec a
    ld (bs_cols),a
    jr nz,bs_merge
    ld hl,(bs_dst)
    ld de,32
    add hl,de
    ld (bs_dst),hl
    ld a,(bs_rows)
    dec a
    ld (bs_rows),a
    jr nz,bs_row
    ret
; bs_shift3: hl=3 bytes fonte, de=4 bytes destino, bs_shift=0/2/4/6
bs_shift3:
    ld a,(bs_shift)
    or a
    jp z,bs_s0
    cp 2
    jp z,bs_s2
    cp 4
    jp z,bs_s4
    ; shift 6: out0=a>>6 out1=a<<2|b>>6 out2=b<<2|c>>6 out3=c<<2
    ld a,(hl)
    rlca
    rlca
    and $03
    ld (de),a
    inc de
    ld a,(hl)
    rlca
    rlca
    and $FC
    ld (bs_tmp),a
    inc hl
    ld a,(hl)
    rlca
    rlca
    and $03
    push hl
    ld hl,bs_tmp
    or (hl)
    pop hl
    ld (de),a
    inc de
    ld a,(hl)
    rlca
    rlca
    and $FC
    ld (bs_tmp),a
    inc hl
    ld a,(hl)
    rlca
    rlca
    and $03
    push hl
    ld hl,bs_tmp
    or (hl)
    pop hl
    ld (de),a
    inc de
    ld a,(hl)
    rlca
    rlca
    and $FC
    ld (de),a
    ret
bs_s0:
    ld a,(hl)
    ld (de),a
    inc hl
    inc de
    ld a,(hl)
    ld (de),a
    inc hl
    inc de
    ld a,(hl)
    ld (de),a
    inc de
    xor a
    ld (de),a
    ret
bs_s2:
    ld a,(hl)
    rrca
    rrca
    and $3F
    ld (de),a
    inc de
    ld a,(hl)
    rlca
    rlca
    and $C0
    ld (bs_tmp),a
    inc hl
    ld a,(hl)
    rrca
    rrca
    and $3F
    push hl
    ld hl,bs_tmp
    or (hl)
    pop hl
    ld (de),a
    inc de
    ld a,(hl)
    rlca
    rlca
    and $C0
    ld (bs_tmp),a
    inc hl
    ld a,(hl)
    rrca
    rrca
    and $3F
    push hl
    ld hl,bs_tmp
    or (hl)
    pop hl
    ld (de),a
    inc de
    ld a,(hl)
    rlca
    rlca
    and $C0
    ld (de),a
    ret
bs_s4:
    ld a,(hl)
    rrca
    rrca
    rrca
    rrca
    and $0F
    ld (de),a
    inc de
    ld a,(hl)
    rlca
    rlca
    rlca
    rlca
    and $F0
    ld (bs_tmp),a
    inc hl
    ld a,(hl)
    rrca
    rrca
    rrca
    rrca
    and $0F
    push hl
    ld hl,bs_tmp
    or (hl)
    pop hl
    ld (de),a
    inc de
    ld a,(hl)
    rlca
    rlca
    rlca
    rlca
    and $F0
    ld (bs_tmp),a
    inc hl
    ld a,(hl)
    rrca
    rrca
    rrca
    rrca
    and $0F
    push hl
    ld hl,bs_tmp
    or (hl)
    pop hl
    ld (de),a
    inc de
    ld a,(hl)
    rlca
    rlca
    rlca
    rlca
    and $F0
    ld (de),a
    ret
bs_dst: dw 0
bs_spr: dw 0
bs_shift: db 0
bs_rows: db 0
bs_cols: db 0
bs_tmp: db 0
bs_m: ds 3
bs_d: ds 3
bs_om: ds 4
bs_od: ds 4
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
 * Canal A: efeitos. Ruido no canal C: explosoes.
 * Mixer 0x5C: IOA saida (bit6=1), IOB entrada (bit7=0), tom A
 * ligado, tons B/C desligados, ruido so no C. A varredura da
 * matriz reescreve este mesmo valor no reg7. */

static int sfx_frames;
static int music_on;
static int music_step;
static int game_frame_fwd;
static int sfx_kind; /*1 tiro 2 explosao 3 mergulho 4 impacto
                       5 onda completa 6 vida extra*/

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
    int chan;
    ay_write(7, AY_MIXER);
    for (chan = 0; chan < 3; chan++)
        ay_tone(chan, 0, 0);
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
/* Linha de baixo original (canal B), 32 passos; 0 = pausa. */
static const unsigned int bass_line[32] = {
    428,0,428,0,340,0,428,0, 321,0,321,0,285,0,321,0,
    382,0,382,0,303,0,382,0, 255,0,285,0,321,0,340,0
};
static void music_tick(void)
{
    unsigned int per;
    if (!music_on) { ay_tone(1, 0, 0); return; }
    if ((game_frame_fwd & 7) != 0)
        return;
    per = bass_line[music_step & 31];
    music_step++;
    if (per)
        ay_tone(1, (int)per, 7);
    else
        ay_tone(1, 0, 0);
}

static void sfx_start(int kind)
{
    if (kind == 1 && sfx_kind == 2 && sfx_frames > 4)
        return;                     /* nao corta a explosao */
    static const unsigned char dur[9] = {0, 7, 26, 28, 34, 60, 48, 36, 72};
    sfx_kind = kind;
    sfx_frames = dur[kind];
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
        ay_tone(0, 90 + (7 - sfx_frames) * 55, 10);    /* tiro */
    } else if (sfx_kind == 2) {
        ay_noise(6 + (26 - sfx_frames) / 3, 13);       /* explosao */
        ay_tone(0, 220 + (26 - sfx_frames) * 16, 7);
    } else if (sfx_kind == 3) {
        int ph = (28 - sfx_frames) & 7;                /* sirene */
        ay_tone(0, ph < 4 ? 340 - ph * 45 : 160 + (ph - 4) * 45, 9);
    } else if (sfx_kind == 4) {
        ay_noise(10, 13);                              /* impacto */
        ay_tone(0, 140 + (34 - sfx_frames) * 12, 11);
    } else if (sfx_kind == 5) {
        ay_tone(0, 255 - ((60 - sfx_frames) / 12) * 40, 11);
    } else if (sfx_kind == 6) {
        ay_tone(0, 191 - ((48 - sfx_frames) / 12) * 32, 11);
    } else if (sfx_kind == 7) {          /* power-up */
        ay_tone(0, 255 - ((36 - sfx_frames) / 6) * 30, 11);
    } else {                             /* nave-mae */
        int ph = (72 - sfx_frames) & 15;
        ay_tone(0, 180 + ph * 18, 11);
        ay_noise(12, 8);
    }
}


/* ---------------- dados dos setores, ondas e fundo ------------- */
struct sector_info { const char *name; const char *brief; const char *brief2; unsigned char earth_x; unsigned char dome_x; unsigned char tower_x; };
static const struct sector_info sectors[8] = {
    {"MARE DA TRANQUILIDADE", "OS LADROES QUEREM O MINERIO", "SEGURE OS CRISTAIS", 96, 8, 104},
    {"CRATERA TYCHO", "RAIOS TRATORES AO SUL", "APARE O QUE CAIR", 8, 100, 20},
    {"OCEANO DAS TEMPESTADES", "CACADORES EM PATRULHA", "CUIDADO COM O FOGO", 100, 16, 108},
    {"MARE DA SERENIDADE", "PORTA-DRONES A CAMINHO", "DERRUBE O CARREGADOR", 16, 92, 36},
    {"CRATERA COPERNICO", "BLINDADOS DESCEM LENTO", "TRES TIROS NELES", 92, 24, 112},
    {"MARE DAS CHUVAS", "A COLONIA PEDE SOCORRO", "NAO PERCA O ULTIMO", 24, 104, 12},
    {"PLANALTO DE ARISTARCO", "SAQUE EM FORCA TOTAL", "USE A BOMBA B", 88, 12, 100},
    {"LADO OCULTO", "SEM SINAL DA TERRA", "A NAVE-MAE VOLTA", 48, 84, 28},
};
static const unsigned char sector_terrain[8][32] = {
    {176,178,181,181,181,180,178,178,178,179,180,181,181,179,177,174,171,170,169,170,172,173,174,173,172,171,170,171,173,176,179,181},
    {180,182,183,183,181,179,177,177,177,177,178,178,177,175,173,170,168,168,169,171,173,174,175,175,174,173,173,175,177,180,182,183},
    {182,183,183,182,179,177,175,174,174,175,176,176,174,172,170,168,168,168,171,173,176,177,177,177,176,176,176,178,180,182,183,183},
    {183,182,181,178,176,173,172,171,172,173,174,174,172,171,169,169,169,171,174,177,179,180,180,179,178,177,178,179,181,182,182,181},
    {181,180,177,174,171,170,169,170,171,173,174,173,173,171,171,171,173,175,178,181,182,182,181,179,178,177,178,179,180,180,179,177},
    {178,176,173,171,168,168,168,170,172,174,175,175,174,174,173,175,177,179,182,183,183,182,180,178,176,175,176,177,177,177,175,173},
    {175,173,170,169,168,168,170,173,175,177,178,177,177,176,176,177,179,181,183,183,182,180,177,174,173,173,173,174,175,174,173,171},
    {173,171,170,169,169,171,174,177,179,180,180,179,178,177,178,179,180,181,182,181,179,176,173,171,170,171,172,173,174,173,172,170},
};
static const unsigned char star_xy[96][2] = {
    {28,22},{70,78},{57,51},{26,38},{108,24},{7,39},
    {55,75},{6,66},{107,72},{114,87},{1,56},{108,103},
    {71,55},{55,102},{26,39},{97,40},{91,104},{67,27},
    {117,47},{96,36},{75,108},{49,33},{11,74},{74,36},
    {59,41},{97,87},{116,109},{41,110},{90,69},{68,34},
    {43,78},{41,134},{97,85},{56,99},{14,74},{8,96},
    {102,84},{16,70},{80,70},{127,117},{117,52},{67,51},
    {63,83},{109,118},{92,72},{35,146},{126,39},{12,44},
    {39,56},{108,32},{98,113},{119,80},{2,45},{68,103},
    {28,91},{111,56},{116,16},{67,144},{45,145},{27,92},
    {50,55},{95,57},{0,98},{125,20},{28,108},{78,77},
    {14,77},{20,37},{124,33},{32,48},{121,58},{67,124},
    {54,67},{79,118},{95,128},{115,46},{63,73},{16,102},
    {5,74},{56,17},{18,31},{58,33},{8,100},{18,147},
    {60,87},{124,70},{33,137},{62,137},{104,64},{24,40},
    {110,106},{108,121},{119,29},{25,31},{103,102},{27,79},
};
struct enemy_info { const char *name; int points; unsigned char hp; };
static const struct enemy_info enemy_info[6] = {
    {"BATEDOR", 50, 1},
    {"LADRAO", 150, 1},
    {"CACADOR", 100, 1},
    {"PORTA-DRONES", 200, 2},
    {"BLINDADO", 250, 3},
    {"DRONE", 80, 1},
};
static const unsigned char wave_quota[16] = {10,12,14,16,16,18,20,20,22,24,24,24,26,28,28,28};
static const unsigned char spawn_script[16][28] = {
    {1,1,0,1,1,0,1,0,0,1,0,0,1,0,1,1,0,0,1,1,1,1,0,1,1,0,1,0},
    {2,0,0,2,1,0,1,0,0,1,0,2,1,0,1,0,0,2,0,1,2,0,0,2,1,0,1,0},
    {1,0,2,1,1,2,0,0,2,1,0,2,0,0,1,0,0,1,0,1,1,0,2,1,1,2,0,0},
    {0,0,2,0,1,2,0,0,3,1,0,1,0,2,1,0,2,3,0,1,0,0,2,0,1,2,3,0},
    {0,0,1,0,1,1,4,2,3,1,2,0,0,4,1,0,2,3,0,1,4,0,1,0,1,1,3,4},
    {0,2,0,0,1,0,4,2,3,1,1,0,0,4,1,2,1,3,2,1,4,2,0,0,1,0,3,4},
    {0,1,0,0,1,0,4,1,3,1,0,0,2,4,1,2,0,3,2,1,4,1,0,0,1,0,3,4},
    {2,0,0,2,1,0,4,0,3,1,0,0,1,4,1,1,0,3,1,1,4,0,0,2,1,0,3,4},
    {2,0,0,1,1,0,4,0,3,1,0,2,0,4,1,0,0,3,0,1,4,0,0,1,1,0,3,4},
    {1,0,2,0,1,2,4,0,3,1,0,2,0,4,1,0,0,3,0,1,4,0,2,0,1,2,3,4},
    {0,0,2,0,1,1,4,0,3,1,2,1,0,4,1,0,2,3,0,1,4,0,2,0,1,1,3,4},
    {0,2,1,0,1,0,4,2,3,1,2,0,0,4,1,0,1,3,0,1,4,2,1,0,1,0,3,4},
    {0,2,0,0,1,0,4,1,3,1,1,0,2,4,1,2,0,3,2,1,4,2,0,0,1,0,3,4},
    {0,1,0,2,1,0,4,0,3,1,0,0,2,4,1,2,0,3,1,1,4,1,0,2,1,0,3,4},
    {2,0,0,2,1,0,4,0,3,1,0,0,1,4,1,1,0,3,0,1,4,0,0,2,1,0,3,4},
    {1,0,0,1,1,2,4,0,3,1,0,2,0,4,1,0,0,3,0,1,4,0,0,1,1,2,3,4},
};

/* ---------------- estado exposto (smoke test le pelo.map) ------- */
int ship_x, ship_y;
unsigned int score;
int lives;
int wave;
int enemies_alive;
int kills;
int shots_fired;
int enemy_shots_fired;
int crystals_left;
int crystals_lost;
int rescued;
int raiders_left;
int base_destroyed;       /* colonia sem cristais */
int carrying;
int boss_on;
int boss_hp;
int boss_x;
int boss_y;
int pu_on;
int pu_type;
int pu_x;
int pu_y;
int shield_timer;
int power_timer;
int difficulty;
int sector;
int particles_on;
unsigned char en_state[MAXE];
signed char en_x[MAXE];
unsigned char en_y[MAXE];
unsigned char en_type[MAXE];
unsigned char cr_state[NCR];
signed char cr_x[NCR];
unsigned char cr_y[NCR];
unsigned char eb_on[MAXEB];
signed char eb_x[MAXEB];
unsigned char eb_y[MAXEB];

static unsigned int hi_score;
static int game_frame;
static signed char game_state;
static signed char state_timer;
static signed char invuln;
static signed char fire_cool;
static unsigned int next_extra;
static unsigned int rng_state;
static int spawn_timer;
int spawn_index;
int resolved;
static int quota;
static int boss_timer;
static int boss_vx;
static int triple_timer;
static int rapid_timer;
int pu_timer;
static int carry_cr;
static signed char en_vx[MAXE];
static signed char en_vy[MAXE];
signed char en_timer[MAXE];
signed char en_target[MAXE];   /* cristal alvo ou -1 */
static unsigned char en_hp[MAXE];
static unsigned char en_quota[MAXE];
static unsigned char en_hover_y[MAXE];
static signed char cr_vy[NCR];
static unsigned char cr_fall[NCR];
signed char cr_holder[NCR];
static unsigned char pb_on[MAXPB];
static unsigned char pb_x[MAXPB];
static unsigned char pb_y[MAXPB];
static signed char pb_vx[MAXPB];
static signed char eb_vx[MAXEB];
static signed char eb_vy[MAXEB];
static int part_x[MAXPART];
static int part_y[MAXPART];
static signed char part_vx[MAXPART];
static signed char part_vy[MAXPART];
static unsigned char part_life[MAXPART];
static unsigned char part_col[MAXPART];
static unsigned char beam_x[MAXE];
static unsigned char beam_y0[MAXE];
static unsigned char beam_y1[MAXE];

static int rnd(int n)
{
    int r;
    rng_state = rng_state * 25173U + 13849U;
    r = (int)((rng_state >> 8) & 127);
    while (r >= n)
        r -= n;
    return r;
}

static void mirror_score(void)
{
    unsigned int a = 0, b = 0, v = score;
    while (v >= 10) { v -= 10; a++; }
    v = hi_score;
    while (v >= 10) { v -= 10; b++; }
    *(volatile unsigned char *)0x0123 =
        (unsigned char)(a > 255 ? 255 : a);
    *(volatile unsigned char *)0x0124 =
        (unsigned char)(b > 255 ? 255 : b);
}

static void add_score(int pts)
{
    score += (unsigned int)pts;
    if (score >= next_extra) {
        next_extra += 10000;
        lives++;
        sfx_start(6);
    }
    mirror_score();
}

static int terrain_y(int x)
{
    int col = x >> 2;
    if (col < 0) col = 0;
    if (col > 31) col = 31;
    return sector_terrain[sector][col];
}

/* ---------------- save-under (desenho incremental) --------------- */
static unsigned char save_pool[NSAVE * 32];
static unsigned char save_bx[NSAVE], save_y[NSAVE], save_h[NSAVE],
                     save_on[NSAVE];

static void save_under(int slot, int x, int y, int h);
static void restore_under(int slot);
/* save/restore-under em assembly (a versao em C custava 562
 * bytes e era lenta com 19 slots): copia 4 bytes x h linhas
 * entre a VRAM e o pool do slot. */
#asm
_save_under:
    push ix
    ld ix,0
    add ix,sp
    ld a,(ix+4)         ; h
    ld (su_h),a
    ld a,(ix+6)         ; y
    ld (su_y),a
    ld a,(ix+8)         ; x
    srl a
    srl a
    cp 29
    jr c,su_bxok
    ld a,28
su_bxok:
    ld (su_bx),a
    ld a,(ix+10)        ; slot
    ld (su_slot),a
    pop ix
    ld e,a
    ld d,0
    ld hl,_save_bx
    add hl,de
    ld a,(su_bx)
    ld (hl),a
    ld hl,_save_y
    add hl,de
    ld a,(su_y)
    ld (hl),a
    ld hl,_save_h
    add hl,de
    ld a,(su_h)
    ld (hl),a
    ld hl,_save_on
    add hl,de
    ld (hl),1
    ; src = $8000 + y*32 + bx ; dst = pool + slot*32
    ld a,(su_y)
    ld l,a
    ld h,0
    add hl,hl
    add hl,hl
    add hl,hl
    add hl,hl
    add hl,hl
    ld de,$8000
    add hl,de
    ld a,(su_bx)
    ld e,a
    ld d,0
    add hl,de
    ex de,hl            ; de = src (VRAM)
    ld a,(su_slot)
    ld l,a
    ld h,0
    add hl,hl
    add hl,hl
    add hl,hl
    add hl,hl
    add hl,hl
    ld bc,_save_pool
    add hl,bc           ; hl = dst (pool)
    ld bc,28
    ld (su_sadd),bc     ; src (VRAM) salta 28 apos 4 bytes
    ld bc,0
    ld (su_dadd),bc
    ex de,hl            ; hl=src, de=dst
    jp su_copy
_restore_under:
    push ix
    ld ix,0
    add ix,sp
    ld a,(ix+4)         ; slot
    ld (su_slot),a
    pop ix
    ld e,a
    ld d,0
    ld hl,_save_on
    add hl,de
    ld a,(hl)
    or a
    ret z
    ld (hl),0
    ld hl,_save_h
    add hl,de
    ld a,(hl)
    ld (su_h),a
    ld hl,_save_y
    add hl,de
    ld a,(hl)
    ld l,a
    ld h,0
    add hl,hl
    add hl,hl
    add hl,hl
    add hl,hl
    add hl,hl
    ld bc,$8000
    add hl,bc
    push hl
    ld a,(su_slot)
    ld e,a
    ld d,0
    ld hl,_save_bx
    add hl,de
    ld a,(hl)
    ld e,a
    ld d,0
    pop hl
    add hl,de
    ex de,hl            ; de = dst (VRAM)
    ld a,(su_slot)
    ld l,a
    ld h,0
    add hl,hl
    add hl,hl
    add hl,hl
    add hl,hl
    add hl,hl
    ld bc,_save_pool
    add hl,bc           ; hl = src (pool)
    ld bc,0
    ld (su_sadd),bc
    ld bc,28
    ld (su_dadd),bc
su_copy:
    ld a,(su_h)
    ld (su_rows),a
su_row:
    ld a,(hl)
    ld (de),a
    inc hl
    inc de
    ld a,(hl)
    ld (de),a
    inc hl
    inc de
    ld a,(hl)
    ld (de),a
    inc hl
    inc de
    ld a,(hl)
    ld (de),a
    inc hl
    inc de
    push de
    ld de,(su_sadd)
    add hl,de
    pop de
    push hl
    ld hl,(su_dadd)
    add hl,de
    ex de,hl
    pop hl
    ld a,(su_rows)
    dec a
    ld (su_rows),a
    jr nz,su_row
    ret
su_slot: db 0
su_bx: db 0
su_y: db 0
su_h: db 0
su_rows: db 0
su_sadd: dw 0
su_dadd: dw 0
#endasm



/* ---------------- cena: ceu, Terra, solo, colonia, HUD --------- */
static int hud_score, hud_wave, hud_cr, hud_lives, hud_left;

static void draw_scene(void)
{
    int i, x, y;
    const struct sector_info *si = &sectors[sector];
    rect_fast(0, 0, 128, 192, COL_BLUE);
    /* estrelas */
    for (i = 0; i < 96; i++) {
        x = star_xy[i][0];
        y = star_xy[i][1];
        if (y > HUD_H)
            plot(x, y, (i & 3) == 0 ? COL_YELLOW : COL_GREEN);
    }
    /* a Terra no ceu */
    x = si->earth_x;
    rect_fast(x + 3, 22, 10, 3, COL_GREEN);
    rect_fast(x, 25, 16, 8, COL_GREEN);
    rect_fast(x + 3, 33, 10, 3, COL_GREEN);
    rect_fast(x + 2, 27, 5, 3, COL_YELLOW);
    rect_fast(x + 9, 30, 4, 2, COL_YELLOW);
    /* montanhas ao fundo */
    {
        static const unsigned char peak[32] = {
            148,142,138,144,152,146,140,136,143,150,155,149,
            141,137,145,153,147,139,135,142,150,156,148,140,
            136,144,151,146,138,143,149,154
        };
        for (x = 0; x < 128; x += 4) {
            y = peak[((x >> 2) + sector * 5) & 31];
            rect_fast(x, y, 4, terrain_y(x) - y, COL_RED);
            plot(x + 1, y - 1, COL_YELLOW);
        }
    }
    /* solo lunar por colunas de 4 px */
    for (x = 0; x < 128; x += 4) {
        y = terrain_y(x);
        rect_fast(x, y, 4, 192 - y, COL_YELLOW);
        rect_fast(x, y, 4, 2, COL_GREEN);
    }
    /* crateras */
    for (i = 0; i < 14; i++) {
        x = (i * 37 + sector * 11) % 120;
        y = terrain_y(x) + 5 + (i % 3) * 3;
        if (y < 189)
            rect_fast(x, y, 6, 2, COL_RED);
    }
    /* cupula da colonia e torre de mineracao */
    x = si->dome_x;
    y = terrain_y(x + 8);
    rect_fast(x + 3, y - 10, 10, 3, COL_GREEN);
    rect_fast(x, y - 7, 16, 7, COL_GREEN);
    rect_fast(x + 6, y - 5, 4, 5, COL_BLUE);
    plot(x + 8, y - 12, COL_RED);
    x = si->tower_x;
    y = terrain_y(x + 4);
    rect_fast(x + 3, y - 18, 2, 18, COL_RED);
    rect_fast(x, y - 20, 8, 3, COL_RED);
    plot(x + 4, y - 22, COL_YELLOW);
    /* plataforma de pouso */
    rect_fast(52, terrain_y(60) - 2, 24, 2, COL_RED);
    hud_score = -1; hud_wave = -1; hud_cr = -1;
    hud_lives = -1; hud_left = -1;
}

static void draw_hud(int force)
{
    int i;
    if (force || hud_score != (int)score) {
        rect_fast(0, 0, 44, 8, COL_BLUE);
        draw_text(1, 1, "PTS", COL_GREEN, 1);
        draw_num(14, 1, score, 6, COL_YELLOW);
        hud_score = (int)score;
    }
    if (force || hud_wave != wave) {
        rect_fast(46, 0, 28, 8, COL_BLUE);
        draw_text(47, 1, "ONDA", COL_GREEN, 1);
        draw_num(64, 1, (unsigned int)wave, 2, COL_YELLOW);
        hud_wave = wave;
    }
    if (force || hud_left != raiders_left) {
        rect_fast(76, 0, 24, 8, COL_BLUE);
        draw_text(77, 1, "SAQ", COL_RED, 1);
        draw_num(90, 1, (unsigned int)raiders_left, 2, COL_YELLOW);
        hud_left = raiders_left;
    }
    if (force || hud_cr != crystals_left) {
        rect_fast(102, 0, 26, 8, COL_BLUE);
        for (i = 0; i < NCR; i++)
            if (i < crystals_left)
                rect_fast(103 + i * 4, 1, 3, 5, COL_YELLOW);
        hud_cr = crystals_left;
    }
    if (force || hud_lives != lives) {
        rect_fast(0, 8, 44, 6, COL_BLUE);
        for (i = 0; i < lives && i < 6; i++)
            rect_fast(2 + i * 7, 9, 5, 3, COL_GREEN);
        if (shield_timer > 0)
            draw_text(46, 8, "ESCUDO", COL_GREEN, 1);
        else if (triple_timer > 0)
            draw_text(46, 8, "TRIPLO", COL_YELLOW, 1);
        else if (rapid_timer > 0)
            draw_text(46, 8, "RAPIDO", COL_YELLOW, 1);
        else
            rect_fast(46, 8, 30, 6, COL_BLUE);
        hud_lives = lives;
    }
    if (force)
        rect_fast(0, 13, 128, 1, COL_GREEN);
}

static void draw_banner(const char *l1, const char *l2,
                        const char *l3)
{
    rect_fast(8, 66, 112, 44, COL_GREEN);
    rect_fast(10, 68, 108, 40, COL_BLUE);
    draw_text_c(74, l1, COL_YELLOW, 2);
    if (l2)
        draw_text_c(90, l2, COL_GREEN, 1);
    if (l3)
        draw_text_c(99, l3, COL_YELLOW, 1);
}

/* ---------------- desenho das entidades (save-under) ------------ */
static const unsigned char *enemy_sprite(int i)
{
    int f = (game_frame >> 3) & 1;
    if (en_state[i] == EN_BOOM)
        return spr_boom;
    switch (en_type[i]) {
    case TP_THIEF:   return f ? spr_thief2 : spr_thief1;
    case TP_HUNTER:  return f ? spr_hunter2 : spr_hunter1;
    case TP_CARRIER: return f ? spr_carrier2 : spr_carrier1;
    case TP_ARMOR:   return f ? spr_armor2 : spr_armor1;
    case TP_DRONE:   return f ? spr_drone2 : spr_drone1;
    default:         return f ? spr_scout2 : spr_scout1;
    }
}

static void erase_entities(int force)
{
    int i;
    for (i = 0; i < MAXPB; i++)
        if (pb_on[i])
            rect_fast(pb_x[i], pb_y[i], 2, 5, COL_BLUE);
    for (i = 0; i < MAXEB; i++)
        if (eb_on[i])
            rect_fast(eb_x[i], eb_y[i], 2, 4, COL_BLUE);
    for (i = 0; i < MAXPART; i++)
        if (part_life[i])
            plot(part_x[i], part_y[i], COL_BLUE);
    for (i = 0; i < MAXE; i++)
        if (beam_y1[i] > beam_y0[i]) {
            rect_fast(beam_x[i], beam_y0[i], 3,
                      beam_y1[i] - beam_y0[i], COL_BLUE);
            beam_y1[i] = beam_y0[i];
        }
    for (i = NSAVE - 1; i >= 0; i--) {
        /* cristal no chao fica desenhado (incremental) */
        if (!force && i >= SLOT_CR && i < SLOT_CR + NCR &&
            cr_state[i - SLOT_CR] == CR_GROUND)
            continue;
        restore_under(i);
    }
}

static void draw_entities(void)
{
    int i;
    /* cristais */
    for (i = 0; i < NCR; i++) {
        if (cr_state[i] == CR_LOST)
            continue;
        if (cr_state[i] == CR_GROUND && save_on[SLOT_CR + i])
            continue;               /* ja desenhado no chao */
        save_under(SLOT_CR + i, cr_x[i], cr_y[i], 8);
        blit_sprite(cr_x[i], cr_y[i], 3, 8,
                    ((game_frame >> 3) & 1) ? spr_crystal2
                                            : spr_crystal1, 0);
    }
    /* power-up */
    if (pu_on) {
        static const char *lbl = "TERB+";
        char s[2];
        save_under(SLOT_PU, pu_x, pu_y, 8);
        blit_sprite(pu_x, pu_y, 3, 8, spr_power, 0);
        s[0] = lbl[pu_type]; s[1] = 0;
        draw_text(pu_x + 4, pu_y + 2, s, COL_BLUE, 1);
    }
    /* raios tratores */
    for (i = 0; i < MAXE; i++) {
        beam_x[i] = 0; beam_y0[i] = 0; beam_y1[i] = 0;
        if (en_state[i] == EN_BEAM || en_state[i] == EN_CARRY) {
            int t = en_target[i];
            int y1;
            if (t < 0)
                continue;
            y1 = cr_y[t];
            if (y1 <= en_y[i] + 8)
                continue;
            beam_x[i] = en_x[i] + 5;
            beam_y0[i] = en_y[i] + 8;
            beam_y1[i] = y1;
            rect_fast(beam_x[i], beam_y0[i], 1,
                      y1 - beam_y0[i],
                      ((game_frame >> 2) & 1) ? COL_YELLOW
                                              : COL_GREEN);
            rect_fast(beam_x[i] + 2, beam_y0[i], 1,
                      y1 - beam_y0[i], COL_GREEN);
        }
    }
    /* saqueadores */
    for (i = 0; i < MAXE; i++) {
        if (en_state[i] == EN_DEAD)
            continue;
        save_under(SLOT_EN + i, en_x[i], en_y[i], 8);
        blit_sprite(en_x[i], en_y[i], 3, 8, enemy_sprite(i), 0);
        if (en_type[i] == TP_ARMOR && en_hp[i] > 1)
            plot(en_x[i] + 5, en_y[i], COL_YELLOW);
    }
    /* nave-mae: tres sprites lado a lado */
    if (boss_on) {
        save_under(SLOT_BOSS, boss_x, boss_y, 8);
        save_under(SLOT_BOSS + 1, boss_x + 12, boss_y, 8);
        save_under(SLOT_BOSS + 2, boss_x + 24, boss_y, 8);
        rect_fast(boss_x + 2, boss_y + 2, 32, 5, COL_RED);
        blit_sprite(boss_x, boss_y, 3, 8, spr_carrier1, 0);
        blit_sprite(boss_x + 12, boss_y, 3, 8, spr_armor1, 0);
        blit_sprite(boss_x + 24, boss_y, 3, 8, spr_carrier2, 0);
        rect_fast(boss_x + 14, boss_y + 6, 8, 2, COL_YELLOW);
    }
    /* nave do jogador (pisca na invulnerabilidade) */
    if (game_state != ST_DEATH &&
        !(invuln > 0 && ((game_frame >> 2) & 1))) {
        save_under(SLOT_SHIP, ship_x, ship_y, 8);
        blit_sprite(ship_x, ship_y, 3, 8,
                    ((game_frame >> 3) & 1) ? spr_ship2 : spr_ship1,
                    0);
        if (shield_timer > 0) {
            plot(ship_x, ship_y, COL_YELLOW);
            plot(ship_x + 11, ship_y, COL_YELLOW);
            plot(ship_x, ship_y + 7, COL_YELLOW);
            plot(ship_x + 11, ship_y + 7, COL_YELLOW);
        }
    }
    /* tiros e particulas por cima */
    for (i = 0; i < MAXPB; i++)
        if (pb_on[i])
            rect_fast(pb_x[i], pb_y[i], 2, 5, COL_YELLOW);
    for (i = 0; i < MAXEB; i++)
        if (eb_on[i])
            rect_fast(eb_x[i], eb_y[i], 2, 4, COL_RED);
    particles_on = 0;
    for (i = 0; i < MAXPART; i++)
        if (part_life[i]) {
            plot(part_x[i], part_y[i], part_col[i]);
            particles_on++;
        }
}

/* ---------------- onda / setores -------------------------------- */
static void recount(void)
{
    int i;
    enemies_alive = 0;
    for (i = 0; i < MAXE; i++)
        if (en_state[i] != EN_DEAD && en_state[i] != EN_BOOM)
            enemies_alive++;
    crystals_left = 0;
    for (i = 0; i < NCR; i++)
        if (cr_state[i] != CR_LOST)
            crystals_left++;
    crystals_lost = NCR - crystals_left;
    raiders_left = quota - resolved;
    if (raiders_left < 0)
        raiders_left = 0;
    if (boss_on)
        raiders_left++;
}

static void place_crystals(void)
{
    int i;
    static const unsigned char cx[NCR] = {8, 28, 48, 72, 92, 110};
    for (i = 0; i < NCR; i++) {
        if (cr_state[i] == CR_LOST)
            continue;
        cr_state[i] = CR_GROUND;
        cr_x[i] = cx[i];
        cr_y[i] = terrain_y(cx[i] + 6) - 8;
        cr_vy[i] = 0;
        cr_holder[i] = -1;
    }
    carrying = 0;
    carry_cr = -1;
}

static void setup_wave(void)
{
    int i;
    sector = (wave - 1) % 8;
    quota = wave_quota[(wave - 1) % 16];
    resolved = 0;
    spawn_index = 0;
    spawn_timer = 30;
    boss_on = 0;
    boss_timer = 0;
    if ((wave % 4) == 0) {
        boss_on = 1;
        boss_hp = 26 + wave * 2 + difficulty * 6;
        boss_x = 46;
        boss_y = 24;
        boss_vx = 1;
        quota = quota / 2;
    }
    for (i = 0; i < MAXE; i++) {
        en_state[i] = EN_DEAD;
        en_target[i] = -1;
        beam_y0[i] = 0;
        beam_y1[i] = 0;
    }
    for (i = 0; i < MAXPB; i++) pb_on[i] = 0;
    for (i = 0; i < MAXEB; i++) eb_on[i] = 0;
    for (i = 0; i < MAXPART; i++) part_life[i] = 0;
    pu_on = 0;
    place_crystals();
    recount();
}

static void spawn_particles(int x, int y, unsigned char col)
{
    int i, made = 0;
    for (i = 0; i < MAXPART && made < 10; i++) {
        if (part_life[i])
            continue;
        part_x[i] = x;
        part_y[i] = y;
        part_vx[i] = rnd(5) - 2;
        part_vy[i] = rnd(5) - 3;
        part_life[i] = 14 + rnd(14);
        part_col[i] = col;
        made++;
    }
}

static void update_particles(void)
{
    int i;
    for (i = 0; i < MAXPART; i++) {
        if (!part_life[i])
            continue;
        part_life[i]--;
        part_x[i] += part_vx[i];
        part_y[i] += part_vy[i];
        if ((game_frame & 3) == 0 && part_vy[i] < 2)
            part_vy[i]++;
        if (part_x[i] < 0 || part_x[i] > 127 ||
            part_y[i] < HUD_H || part_y[i] > 190)
            part_life[i] = 0;
    }
}

static void maybe_drop_powerup(int x, int y)
{
    if (pu_on || rnd(100) >= 16)
        return;
    pu_on = 1;
    pu_type = rnd(5);
    pu_x = x;
    pu_y = y;
    pu_timer = 420;
}

static void enemy_boom(int i)
{
    int t = en_target[i];
    if (t >= 0 && cr_state[t] == CR_LIFTED &&
        cr_holder[t] == i) {
        cr_state[t] = CR_FALLING;
        cr_vy[t] = 0;
        cr_fall[t] = 0;
        cr_holder[t] = -1;
    }
    en_state[i] = EN_BOOM;
    en_timer[i] = 16;
    en_target[i] = -1;
    spawn_particles(en_x[i] + 6, en_y[i] + 4, COL_RED);
    spawn_particles(en_x[i] + 6, en_y[i] + 4, COL_YELLOW);
}

static void resolve_enemy(int i)
{
    if (en_quota[i])
        resolved++;
    en_state[i] = EN_DEAD;
    en_target[i] = -1;
}

static int free_crystal_target(void)
{
    int i, best = -1;
    for (i = 0; i < NCR; i++)
        if (cr_state[i] == CR_GROUND) {
            int taken = 0, j;
            for (j = 0; j < MAXE; j++)
                if (en_state[j] != EN_DEAD &&
                    en_state[j] != EN_BOOM &&
                    en_target[j] == i)
                    taken = 1;
            if (!taken) {
                best = i;
                if (rnd(2))
                    return best;
            }
        }
    return best;
}

static void spawn_raider(int type, int is_quota, int sx, int sy)
{
    int i;
    for (i = 0; i < MAXE; i++)
        if (en_state[i] == EN_DEAD)
            break;
    if (i >= MAXE)
        return;
    en_type[i] = type;
    en_quota[i] = is_quota;
    en_hp[i] = enemy_info[type].hp;
    en_timer[i] = 60 + rnd(90);
    en_target[i] = -1;
    en_x[i] = sx;
    en_y[i] = sy;
    en_vx[i] = sx < 64 ? 1 : -1;
    en_vy[i] = 1;
    en_hover_y[i] = 36 + rnd(44);
    if (type == TP_THIEF || type == TP_ARMOR) {
        en_target[i] = free_crystal_target();
        en_state[i] = EN_SEEK;
    } else if (type == TP_DRONE) {
        en_state[i] = EN_DIVE;
    } else {
        en_state[i] = EN_ENTER;
    }
    recount();
}

static void schedule_spawns(void)
{
    int concurrent = 3 + wave / 2 + difficulty;
    if (concurrent > 8) concurrent = 8;
    if (spawn_index >= quota)
        return;
    if (enemies_alive >= concurrent)
        return;
    if (--spawn_timer > 0)
        return;
    spawn_timer = 150 - wave * 6 - difficulty * 25;
    if (spawn_timer < 45) spawn_timer = 45;
    {
        int type = spawn_script[(wave - 1) % 16][spawn_index % 28];
        int sx = rnd(2) ? 2 : 114;
        spawn_raider(type, 1, sx, 18 + rnd(20));
        spawn_index++;
    }
}

static void enemy_fire(int i)
{
    int j;
    for (j = 0; j < MAXEB; j++) {
        if (eb_on[j])
            continue;
        eb_on[j] = 1;
        eb_x[j] = en_x[i] + 5;
        eb_y[j] = en_y[i] + 8;
        eb_vy[j] = 2;
        eb_vx[j] = 0;
        if (ship_x > en_x[i] + 14)
            eb_vx[j] = 1;
        else if (ship_x + 14 < en_x[i])
            eb_vx[j] = -1;
        enemy_shots_fired++;
        return;
    }
}

static void ship_hit(void);

static void update_enemies(void)
{
    int i;
    int speed_div = difficulty == 2 ? 1 : 2;
    for (i = 0; i < MAXE; i++) {
        int st = en_state[i];
        if (st == EN_DEAD)
            continue;
        if (st == EN_BOOM) {
            if (--en_timer[i] <= 0)
                resolve_enemy(i);
            continue;
        }
        if (en_timer[i] > 0)
            en_timer[i]--;
        switch (st) {
        case EN_ENTER:
            en_x[i] += en_vx[i];
            if ((game_frame & 3) == 0)
                en_y[i] += en_y[i] < en_hover_y[i] ? 1 : 0;
            if (en_x[i] < 2) { en_x[i] = 2; en_vx[i] = 1; }
            if (en_x[i] > 114) { en_x[i] = 114; en_vx[i] = -1; }
            if (en_y[i] >= en_hover_y[i])
                en_state[i] = EN_HUNT;
            break;
        case EN_HUNT:
            if ((game_frame % speed_div) == 0)
                en_x[i] += en_vx[i];
            if ((game_frame & 15) == 0)
                en_y[i] += rnd(3) - 1;
            if (en_y[i] < 20) en_y[i] = 20;
            if (en_y[i] > 96) en_y[i] = 96;
            if (en_x[i] < 2) { en_x[i] = 2; en_vx[i] = 1; }
            if (en_x[i] > 114) { en_x[i] = 114; en_vx[i] = -1; }
            if (en_type[i] == TP_SCOUT &&
                ((game_frame >> 4) & 1))
                en_y[i] += ((game_frame >> 5) & 1) ? 1 : -1;
            if (en_type[i] == TP_CARRIER && en_timer[i] <= 0) {
                spawn_raider(TP_DRONE, 0, en_x[i], en_y[i] + 9);
                en_timer[i] = 260 - difficulty * 40;
                sfx_start(3);
            }
            if (en_timer[i] <= 0 &&
                en_type[i] != TP_CARRIER) {
                if (game_state == ST_PLAY)
                    enemy_fire(i);
                en_timer[i] = 150 - wave * 5 - difficulty * 30
                              + rnd(70);
                if (en_timer[i] < 55) en_timer[i] = 55;
            }
            break;
        case EN_SEEK: {
            int t = en_target[i];
            int tx, ty;
            if (t < 0 || cr_state[t] != CR_GROUND) {
                en_target[i] = free_crystal_target();
                t = en_target[i];
                if (t < 0) {
                    en_state[i] = EN_HUNT;
                    break;
                }
            }
            tx = cr_x[t];
            ty = cr_y[t] - 36;
            if (ty < 30) ty = 30;
            if ((game_frame % speed_div) == 0) {
                if (en_x[i] < tx) en_x[i]++;
                else if (en_x[i] > tx) en_x[i]--;
            }
            if ((game_frame & 1) == 0) {
                if (en_y[i] < ty) en_y[i]++;
                else if (en_y[i] > ty) en_y[i]--;
            }
            if (en_x[i] == tx && en_y[i] == ty) {
                en_state[i] = EN_BEAM;
                en_timer[i] = 55;
                sfx_start(3);
            }
            break;
        }
        case EN_BEAM: {
            int t = en_target[i];
            if (t < 0 || cr_state[t] != CR_GROUND) {
                en_state[i] = EN_SEEK;
                en_target[i] = -1;
                break;
            }
            if (en_timer[i] <= 0) {
                cr_state[t] = CR_LIFTED;
                cr_holder[t] = i;
                en_state[i] = EN_CARRY;
                sfx_start(7);
            }
            break;
        }
        case EN_CARRY: {
            int t = en_target[i];
            if ((game_frame & 1) == 0 && en_y[i] > 14)
                en_y[i]--;
            if (t >= 0 && cr_state[t] == CR_LIFTED) {
                cr_x[t] = en_x[i];
                cr_y[t] = en_y[i] + 12;
                if (cr_y[t] > 180) cr_y[t] = 180;
            }
            if (en_y[i] <= 15) {
                if (t >= 0 && cr_state[t] == CR_LIFTED) {
                    cr_state[t] = CR_LOST;
                    cr_holder[t] = -1;
                    sfx_start(4);
                }
                resolve_enemy(i);
                recount();
            }
            break;
        }
        case EN_DIVE:
            if ((game_frame & 1) == 0) {
                if (en_x[i] < ship_x) en_x[i]++;
                else if (en_x[i] > ship_x) en_x[i]--;
            }
            en_y[i]++;
            if (en_y[i] > 178)
                resolve_enemy(i);
            break;
        default: /* EN_LEAVE */
            en_y[i]--;
            if (en_y[i] <= 14)
                resolve_enemy(i);
            break;
        }
        /* colisao com a nave */
        if (game_state == ST_PLAY && en_state[i] != EN_DEAD &&
            en_state[i] != EN_BOOM &&
            en_x[i] + 10 > ship_x + 2 && en_x[i] + 2 < ship_x + 10 &&
            en_y[i] + 7 > ship_y && en_y[i] < ship_y + 8) {
            if (en_type[i] == TP_ARMOR && en_hp[i] > 1) {
                en_hp[i]--;
                en_y[i] -= 10;
            } else {
                enemy_boom(i);
                kills++;
                add_score(enemy_info[en_type[i]].points);
            }
            ship_hit();
        }
    }
    recount();
}

static void update_boss(void)
{
    int j;
    if (!boss_on)
        return;
    if ((game_frame & 1) == 0)
        boss_x += boss_vx;
    if (boss_x < 4) { boss_x = 4; boss_vx = 1; }
    if (boss_x > 88) { boss_x = 88; boss_vx = -1; }
    boss_y = 24 + ((game_frame >> 5) & 3);
    if (--boss_timer <= 0 && game_state == ST_PLAY) {
        boss_timer = 110 - difficulty * 20;
        for (j = -1; j <= 1; j++) {
            int k;
            for (k = 0; k < MAXEB; k++) {
                if (eb_on[k])
                    continue;
                eb_on[k] = 1;
                eb_x[k] = boss_x + 17;
                eb_y[k] = boss_y + 12;
                eb_vx[k] = j;
                eb_vy[k] = 2;
                enemy_shots_fired++;
                break;
            }
        }
        sfx_start(3);
    }
}

static void update_crystals(void)
{
    int i;
    for (i = 0; i < NCR; i++) {
        if (cr_state[i] == CR_FALLING) {
            if ((game_frame & 7) == 0 && cr_vy[i] < 3)
                cr_vy[i]++;
            cr_y[i] += cr_vy[i];
            cr_fall[i] += cr_vy[i];
            /* a nave apara o cristal */
            if (game_state == ST_PLAY && !carrying &&
                cr_x[i] + 9 > ship_x && cr_x[i] + 3 < ship_x + 12 &&
                cr_y[i] + 8 >= ship_y && cr_y[i] < ship_y + 8) {
                cr_state[i] = CR_CARRIED;
                carrying = 1;
                carry_cr = i;
                rescued++;
                add_score(300);
                sfx_start(7);
                continue;
            }
            if (cr_y[i] + 8 >= terrain_y(cr_x[i] + 6)) {
                cr_y[i] = terrain_y(cr_x[i] + 6) - 8;
                if (cr_vy[i] <= 1 || cr_fall[i] < 36) {
                    cr_state[i] = CR_GROUND;
                    add_score(100);
                } else {
                    cr_state[i] = CR_LOST;
                    spawn_particles(cr_x[i] + 6, cr_y[i] + 4,
                                    COL_YELLOW);
                    sfx_start(4);
                }
                recount();
            }
        } else if (cr_state[i] == CR_CARRIED) {
            cr_x[i] = ship_x;
            cr_y[i] = ship_y + 8;
            if (cr_y[i] + 8 >= terrain_y(cr_x[i] + 6)) {
                cr_y[i] = terrain_y(cr_x[i] + 6) - 8;
                cr_state[i] = CR_GROUND;
                carrying = 0;
                carry_cr = -1;
                add_score(200);
                sfx_start(5);
                recount();
            }
        }
    }
}

static void update_powerup(void)
{
    if (!pu_on)
        return;
    if ((game_frame & 1) == 0)
        pu_y++;
    if (--pu_timer <= 0 || pu_y > 182) {
        pu_on = 0;
        return;
    }
    if (game_state == ST_PLAY &&
        pu_x + 10 > ship_x && pu_x + 2 < ship_x + 12 &&
        pu_y + 8 > ship_y && pu_y < ship_y + 8) {
        int i;
        pu_on = 0;
        add_score(50);
        sfx_start(7);
        switch (pu_type) {
        case 0: triple_timer = 900; break;
        case 1: shield_timer = 900; break;
        case 2: rapid_timer = 900; break;
        case 3: /* bomba: limpa a tela (nave-mae so sofre dano) */
            for (i = 0; i < MAXE; i++)
                if (en_state[i] != EN_DEAD &&
                    en_state[i] != EN_BOOM) {
                    add_score(enemy_info[en_type[i]].points);
                    kills++;
                    enemy_boom(i);
                }
            for (i = 0; i < MAXEB; i++)
                eb_on[i] = 0;
            if (boss_on) {
                boss_hp -= 6;
                if (boss_hp <= 0) {
                    boss_on = 0;
                    add_score(1500);
                    spawn_particles(boss_x + 18, boss_y + 6,
                                    COL_RED);
                }
            }
            sfx_start(2);
            break;
        default: /* + : nova carga de cristal */
            for (i = 0; i < NCR; i++)
                if (cr_state[i] == CR_LOST) {
                    cr_state[i] = CR_GROUND;
                    cr_x[i] = 8 + i * 20;
                    if (cr_x[i] > 110) cr_x[i] = 110;
                    cr_y[i] = terrain_y(cr_x[i] + 6) - 8;
                    break;
                }
            recount();
            break;
        }
        hud_lives = -1;
    }
}

static void ship_hit(void)
{
    if (game_state != ST_PLAY || invuln > 0)
        return;
    if (shield_timer > 0) {
        shield_timer = 0;
        invuln = 70;
        hud_lives = -1;
        sfx_start(4);
        return;
    }
    spawn_particles(ship_x + 6, ship_y + 4, COL_GREEN);
    spawn_particles(ship_x + 6, ship_y + 4, COL_YELLOW);
    if (carrying && carry_cr >= 0) {
        cr_state[carry_cr] = CR_FALLING;
        cr_vy[carry_cr] = 0;
        cr_fall[carry_cr] = 0;
        carrying = 0;
        carry_cr = -1;
    }
    sfx_start(2);
    game_state = ST_DEATH;
    state_timer = 55;
}

static void update_bullets(void)
{
    int i, j;
    for (i = 0; i < MAXPB; i++) {
        if (!pb_on[i])
            continue;
        pb_y[i] -= 4;
        pb_x[i] += pb_vx[i];
        if (pb_y[i] < HUD_H + 2 || pb_x[i] < 1 || pb_x[i] > 125) {
            pb_on[i] = 0;
            continue;
        }
        if (boss_on &&
            pb_x[i] + 2 > boss_x && pb_x[i] < boss_x + 36 &&
            pb_y[i] < boss_y + 12 && pb_y[i] + 5 > boss_y) {
            pb_on[i] = 0;
            boss_hp--;
            spawn_particles(pb_x[i], pb_y[i], COL_YELLOW);
            if (boss_hp <= 0) {
                boss_on = 0;
                kills++;
                add_score(1500);
                spawn_particles(boss_x + 18, boss_y + 6, COL_RED);
                spawn_particles(boss_x + 10, boss_y + 6,
                                COL_YELLOW);
                sfx_start(2);
            } else {
                sfx_start(4);
            }
            continue;
        }
        for (j = 0; j < MAXE; j++) {
            if (en_state[j] == EN_DEAD || en_state[j] == EN_BOOM)
                continue;
            if (pb_x[i] + 2 > en_x[j] + 1 &&
                pb_x[i] < en_x[j] + 11 &&
                pb_y[i] < en_y[j] + 8 && pb_y[i] + 5 > en_y[j]) {
                pb_on[i] = 0;
                en_hp[j]--;
                if (en_hp[j] <= 0) {
                    int pts = enemy_info[en_type[j]].points;
                    if (en_state[j] == EN_CARRY)
                        pts += 100;   /* resgate no ar */
                    add_score(pts);
                    kills++;
                    maybe_drop_powerup(en_x[j] + 2, en_y[j] + 8);
                    enemy_boom(j);
                    sfx_start(2);
                } else {
                    spawn_particles(pb_x[i], pb_y[i], COL_YELLOW);
                    sfx_start(4);
                }
                break;
            }
        }
    }
    for (i = 0; i < MAXEB; i++) {
        if (!eb_on[i])
            continue;
        eb_x[i] += eb_vx[i];
        eb_y[i] += eb_vy[i];
        if (eb_x[i] < 0 || eb_x[i] > 126 ||
            eb_y[i] >= terrain_y(eb_x[i])) {
            eb_on[i] = 0;
            continue;
        }
        if (game_state == ST_PLAY && invuln <= 0 &&
            eb_x[i] + 2 > ship_x + 2 && eb_x[i] < ship_x + 10 &&
            eb_y[i] + 4 > ship_y && eb_y[i] < ship_y + 8) {
            eb_on[i] = 0;
            ship_hit();
        }
    }
    recount();
}

static void update_ship(int input)
{
    int i, floor_y;
    int step = carrying ? 1 : 2;
    if (input & MOVE_LEFT) ship_x -= step;
    if (input & MOVE_RIGHT) ship_x += step;
    if (input & MOVE_UP) ship_y -= 2;
    if (input & MOVE_DOWN) ship_y += 2;
    if (!(input & MOVE_UP) && (game_frame & 3) == 0)
        ship_y++;                    /* gravidade lunar leve */
    if (ship_x < 2) ship_x = 2;
    if (ship_x > 114) ship_x = 114;
    if (ship_y < HUD_H + 4) ship_y = HUD_H + 4;
    floor_y = terrain_y(ship_x + 6) - 8;
    if (carrying)
        floor_y -= 8;
    if (ship_y > floor_y)
        ship_y = floor_y;
    if (fire_cool > 0)
        fire_cool--;
    if ((input & MOVE_FIRE) && fire_cool <= 0) {
        int want = triple_timer > 0 ? 3 : 2;
        int made = 0;
        static const signed char spread[3] = {0, -1, 1};
        for (i = 0; i < MAXPB && made < want; i++)
            if (!pb_on[i]) {
                pb_on[i] = 1;
                pb_x[i] = ship_x + 5;
                pb_y[i] = ship_y - 6;
                pb_vx[i] = want == 3 ? spread[made] : 0;
                shots_fired++;
                made++;
            }
        if (made) {
            fire_cool = rapid_timer > 0 ? 4 : 8;
            sfx_start(1);
        }
    }
}

/* ---------------- partida: maquina de estados ------------------- */
static signed char need_redraw;
static signed char banner_kind; /*0 nenhum 1 onda 2 salva 3 caiu*/
static signed char finished;

static void tick_booms(void)
{
    int i;
    for (i = 0; i < MAXE; i++)
        if (en_state[i] == EN_BOOM && --en_timer[i] <= 0)
            resolve_enemy(i);
}

static void to_state(int st, int timer, int banner)
{
    game_state = st;
    state_timer = timer;
    banner_kind = banner;
    need_redraw = 1;
}

static void step_game(int input)
{
    int i;
    game_frame++; game_frame_fwd = game_frame;
    if (shield_timer > 0) shield_timer--;
    if (triple_timer > 0) triple_timer--;
    if (rapid_timer > 0) rapid_timer--;
    power_timer = triple_timer > rapid_timer ? triple_timer
                                             : rapid_timer;
    update_particles();
    update_powerup();
    update_crystals();
    recount();
    if (game_state == ST_PREPARE) {
        update_ship(input);
        update_boss();
        update_enemies();
        update_bullets();
        if (invuln > 0)
            invuln--;
        if (--state_timer <= 0)
            to_state(ST_PLAY, 0, 0);
        return;
    }
    if (game_state == ST_PLAY) {
        update_ship(input);
        schedule_spawns();
        update_boss();
        update_enemies();
        update_bullets();
        recount();
        if (invuln > 0)
            invuln--;
        if (game_state == ST_PLAY && crystals_left <= 0) {
            base_destroyed = 1;
            sfx_start(4);
            to_state(ST_OVER, 80, 3);
        } else if (game_state == ST_PLAY &&
                   spawn_index >= quota && enemies_alive <= 0 &&
                   !boss_on) {
            add_score(crystals_left * 200 + wave * 100);
            sfx_start(5);
            to_state(ST_CLEAR, 80, 2);
        }
        return;
    }
    if (game_state == ST_DEATH) {
        tick_booms();
        update_crystals();
        if (crystals_left <= 0) {
            base_destroyed = 1;
            to_state(ST_OVER, 80, 3);
            return;
        }
        if (--state_timer <= 0) {
            lives--;
            if (lives <= 0) {
                to_state(ST_OVER, 40, 0);
            } else {
                ship_x = 58;
                ship_y = 120;
                invuln = 90;
                for (i = 0; i < MAXPB; i++) pb_on[i] = 0;
                for (i = 0; i < MAXEB; i++) eb_on[i] = 0;
                recount();
                to_state(ST_PLAY, 0, 0);
            }
        }
        return;
    }
    if (game_state == ST_CLEAR) {
        tick_booms();
        if (--state_timer <= 0) {
            int restored = 0;
            wave++;
            /* nova carga: um cristal reposto entre ondas */
            for (i = 0; i < NCR && !restored; i++)
                if (cr_state[i] == CR_LOST) {
                    cr_state[i] = CR_GROUND;
                    restored = 1;
                }
            setup_wave();
            invuln = 60;
            recount();
            to_state(ST_PREPARE, 70, 1);
        }
        return;
    }
    /* ST_OVER */
    tick_booms();
    if (--state_timer <= 0)
        finished = 1;
}

static void draw_wave_banner(void)
{
    static char line1[20];
    int k = 0;
    const char *pre = boss_on ? "NAVE-MAE! ONDA " : "ONDA ";
    while (pre[k]) { line1[k] = pre[k]; k++; }
    if (wave >= 10)
        line1[k++] = (char)('0' + wave / 10);
    line1[k++] = (char)('0' + wave % 10);
    line1[k] = 0;
    draw_banner(line1, sectors[sector].name,
                sectors[sector].brief);
}

static int play_game(void)
{
    unsigned int last_ticks = ticks;
    int i;
    score = 0;
    lives = 3;
    wave = 1;
    kills = 0;
    shots_fired = 0;
    enemy_shots_fired = 0;
    rescued = 0;
    base_destroyed = 0;
    next_extra = 10000;
    shield_timer = 0;
    triple_timer = 0;
    rapid_timer = 0;
    power_timer = 0;
    music_on = 1;
    music_step = 0;
    ship_x = 58;
    ship_y = 120;
    invuln = 0;
    rng_state = (ticks * 40503U) ^ 0x9E37U;
    if (rng_state == 0)
        rng_state = 0xACE1U;
    for (i = 0; i < NCR; i++)
        cr_state[i] = CR_GROUND;
    for (i = 0; i < NSAVE; i++) save_on[i] = 0;
    setup_wave();
    recount();
    mirror_score();
    game_state = ST_PREPARE;
    state_timer = 70;
    banner_kind = 1;
    need_redraw = 0;
    finished = 0;
    draw_scene();
    draw_wave_banner();
    draw_entities();
    draw_hud(1);
    while (!finished) {
        int input, dt, step;
        unsigned int now = ticks;
        dt = 0;
        while ((int)(now - last_ticks) >= 12) {
            last_ticks += 12;
            dt++;
        }
        if (dt < 1) dt = 1;
        if (dt > 3) {
            dt = 3;
            last_ticks = now;   /* descarta atraso grande */
        }
        input = read_input();
        erase_entities(0);
        for (step = 0; step < dt && !finished; step++)
            step_game(input);
        if (need_redraw) {
            need_redraw = 0;
            erase_entities(1);
            draw_scene();
            if (banner_kind == 1)
                draw_wave_banner();
            else if (banner_kind == 2)
                draw_banner("COLONIA SALVA!",
                            sectors[sector].name,
                            "BONUS POR CRISTAL");
            else if (banner_kind == 3)
                draw_banner("SEM CRISTAIS!",
                            "A COLONIA CAIU", 0);
        }
        draw_entities();
        draw_hud(0);
        sfx_tick(dt);
        music_tick();
        frame_wait();
    }
    sound_off();
    return base_destroyed;
}

/* ---------------- titulo e fim de jogo -------------------------- */
static void draw_title_table(void)
{
    static const unsigned char *spr[6] = {
        spr_thief1, spr_armor1, spr_hunter1,
        spr_carrier1, spr_scout1, spr_drone1
    };
    static const char *txt[6] = {
        "150 LADRAO DO RAIO", "250 BLINDADO X3",
        "100 CACADOR", "200 PORTA-DRONES",
        "50 BATEDOR", "80 DRONE"
    };
    static const char *dif[3] = {
        "DIFICULDADE: FACIL", "DIFICULDADE: NORMAL",
        "DIFICULDADE: DIFICIL"
    };
    int i;
    rect_fast(10, 56, 108, 76, COL_BLUE);
    for (i = 0; i < 6; i++) {
        blit_sprite(14, 58 + i * 11, 3, 8, spr[i], 0);
        draw_text(30, 60 + i * 11, txt[i],
                  i < 2 ? COL_RED : COL_YELLOW, 1);
    }
    draw_text_c(126, dif[difficulty], COL_GREEN, 1);
}

static void title_screen(void)
{
    int input, prev = 0xFFFF;
    int i;
    score = 0;
    lives = 3;
    wave = 1;
    base_destroyed = 0;
    ship_x = 58;
    ship_y = 120;
    invuln = 0;
    game_state = ST_PREPARE;
    for (i = 0; i < NCR; i++)
        cr_state[i] = CR_GROUND;
    music_on = 1;
    for (i = 0; i < NSAVE; i++) save_on[i] = 0;
    setup_wave();
    recount();
    draw_scene();
    draw_text_c(16, "MOON", COL_RED, 3);
    draw_text_c(14, "MOON", COL_YELLOW, 3);
    draw_text_c(34, "RAIDERS", COL_RED, 3);
    draw_text_c(32, "RAIDERS", COL_YELLOW, 3);
    draw_text_c(50, "PL48 - SALVE OS 6 CRISTAIS", COL_GREEN, 1);
    draw_title_table();
    draw_text_c(136, "O P DIFICULDADE NO TITULO", COL_GREEN, 1);
    draw_text_c(144, "APARE O CRISTAL QUE CAI", COL_YELLOW, 1);
    draw_text_c(152, "MARCELO COELHO SILVA", COL_GREEN, 1);
    draw_entities();
    for (;;) {
        input = read_input();
        if ((input & MOVE_FIRE) && !(prev & MOVE_FIRE)) {
            control_joystick_mode =
                input_fire_joy && !input_fire_key;
            return;
        }
        if ((input & MOVE_LEFT) && !(prev & MOVE_LEFT)) {
            difficulty = difficulty > 0 ? difficulty - 1 : 2;
            draw_title_table();
        }
        if ((input & MOVE_RIGHT) && !(prev & MOVE_RIGHT)) {
            difficulty = difficulty < 2 ? difficulty + 1 : 0;
            draw_title_table();
        }
        prev = input;
        frame_wait();
        game_frame++; game_frame_fwd = game_frame;
        music_tick();
        if ((game_frame & 15) == 0) {
            rect_fast(8, 162, 112, 7, COL_BLUE);
            if ((game_frame >> 4) & 1)
                draw_text_c(163, "M TECLADO - FOGO JOYSTICK",
                            COL_YELLOW, 1);
        }
    }
}

static void game_over_screen(int colony_fell)
{
    int input, prev = 0xFFFF;
    rect_fast(14, 46, 100, 96, COL_GREEN);
    rect_fast(16, 48, 96, 92, COL_BLUE);
    if (colony_fell) {
        draw_text_c(56, "SEM CRISTAIS", COL_RED, 2);
        draw_text_c(54, "SEM CRISTAIS", COL_YELLOW, 2);
    } else {
        draw_text_c(56, "FIM DE JOGO", COL_RED, 2);
        draw_text_c(54, "FIM DE JOGO", COL_YELLOW, 2);
    }
    {
        static const char *lbl[5] = {
            "PONTOS", "ONDA", "ABATES", "RESCATES", "RECORDE"
        };
        unsigned int val[5];
        int i;
        val[0] = score;
        val[1] = (unsigned int)wave;
        val[2] = (unsigned int)kills;
        val[3] = (unsigned int)rescued;
        val[4] = hi_score;
        for (i = 0; i < 5; i++) {
            draw_text(28, 76 + i * 10, lbl[i], COL_GREEN, 1);
            draw_num(66, 76 + i * 10, val[i], i == 1 ? 2 : 5,
                     COL_YELLOW);
        }
    }
    if (score >= hi_score && score > 0)
        draw_text_c(128, "NOVO RECORDE!", COL_RED, 1);
    draw_text_c(132, "FOGO VOLTA", COL_GREEN, 1);
    for (;;) {
        input = read_input();
        if ((input & MOVE_FIRE) && !(prev & MOVE_FIRE))
            return;
        prev = input;
        frame_wait();
        game_frame++; game_frame_fwd = game_frame;
    }
}

/* ---------------- modo de jogo e partida ------------------------ */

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
    int colony_fell;
    hi_score = 0;
    difficulty = 1;
    game_frame = 0; game_frame_fwd = 0;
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
        colony_fell = play_game();
        if (score > hi_score)
            hi_score = score;
        mirror_score();
        game_over_screen(colony_fell);
    }
    return 0;
}
