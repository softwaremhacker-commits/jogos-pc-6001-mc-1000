/*
 * PRO RACER MC-1000 - conversao homebrew para o CCE MC-1000
 * ---------------------------------------------------------
 * Implementacao ORIGINAL, escrita do zero em C (z88dk, alvo
 * +mc1000), recriando o genero da corrida vertical com rolagem
 * a partir de descricoes publicas do Pro Racer (Hudson Soft,
 * PC-6001 Mode 1): acelerar/frear, trocar de faixa, desviar de
 * carros rivais e obstaculos, ultrapassagens valendo pontos,
 * colisao custando velocidade (e vida, contra rival), distancia
 * e trechos com tempo, trechos seguintes mais rapidos e com
 * trafego mais denso, velocidade e distancia no HUD. Nenhuma
 * ROM foi baixada e nenhum codigo, grafico ou som original foi
 * copiado; carros, pista e sons sao originais.
 * Credito: Preparado pelo Dr. Marcelo Coelho Silva, advogado
 * OAB-ES 28266. Sequencia 01 do conjunto "Jogos PC 6001 -
 * MC 1000", pedido de Marcelo em 2026-12-18.
 *
 * Motor reaproveitado dos portes anteriores (Freeway/H.E.R.O./
 * Pitfall! MC-1000): modo de jogo (gaming, TLOAD, pagina
 * 0x0100-0x01FF reinicializada, placar espelhado, IRQ da ROM
 * nao encadeada), IRQ propria de 368 Hz, matriz AY direta com
 * reg7 reescrito a cada varredura, modo de entrada escolhido
 * por quem comeca (Q e o "baixo" do joystick 1), desenho
 * incremental com save-under e dt compensado.
 *
 * Video CG6 128x192/4 cores, VRAM 0x8000, porta 0x80=0x98
 * (CSS=0: verde/amarelo/azul/vermelho). CSS=0 e o certo para
 * a corrida: verde da grama, azul da pista e do HUD, amarelo
 * das faixas e de rivais, vermelho do carro do jogador, das
 * zebras e dos cones. CSS=1 (buff/ciano/magenta/laranja)
 * tiraria o verde da grama e o vermelho do carro.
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
#define HUD_H       20
#define ROAD_X      24
#define ROAD_W      80
#define PLAYER_Y    156
#define CAR_W       14
#define CAR_H       24
#define NRIVAL      5
#define NOBS        2
#define STAGE_LEN   1000
#define AY_MIXER 0x5C
#define FT_VINE  3
#define FT_SNAKE 4
#define FT_FIRE  5
#define FT_CROC  6
#define FT_SAND  7
#define FT_HOLE  8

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
    {'A', {2,5,7,5,5}}, {'B', {6,5,6,5,6}}, {'C', {3,4,4,4,3}},
    {'D', {6,5,5,5,6}}, {'E', {7,4,6,4,7}}, {'F', {7,4,6,4,4}},
    {'G', {3,4,5,5,3}}, {'H', {5,5,7,5,5}}, {'J', {1,1,1,5,2}}, {'K', {5,6,4,6,5}}, {'I', {7,2,2,2,7}},
    {'L', {4,4,4,4,7}},
    {'M', {5,7,7,5,5}}, {'N', {5,7,7,7,5}}, {'O', {2,5,5,5,2}},
    {'P', {6,5,6,4,4}}, {'Q', {2,5,5,6,3}}, {'R', {6,5,6,5,5}},
    {'S', {3,4,2,1,6}}, {'T', {7,2,2,2,2}}, {'V', {5,5,5,5,2}}, {'W', {5,5,7,7,5}}, {'X', {5,2,2,2,5}}, {'Z', {7,1,2,4,7}}, {'Y', {5,5,2,2,2}}, {'-', {0,0,7,0,0}}, {'!', {2,2,2,0,2}}, {'U', {5,5,5,5,7}}, {':', {0,2,0,2,0}},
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
 * Canal A: efeitos. Ruido no canal C: respingo/queda.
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

static void sfx_start(int kind)
{
    sfx_kind = kind;
    sfx_frames = (kind == 1) ? 10 : (kind == 2) ? 36 :
                 (kind == 3) ? 16 : (kind == 4) ? 40 :
                 (kind == 5) ? 8 : (kind == 6) ? 22 : 60;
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
        ay_tone(0, 191 - ((36 - sfx_frames) / 9) * 32, 11);
    } else if (sfx_kind == 3) {
        ay_tone(0, 300 - sfx_frames * 8, 11);          /* tombo */
    } else if (sfx_kind == 4) {
        ay_tone(0, 100 + (40 - sfx_frames) * 14, 12);  /* morte */
    } else if (sfx_kind == 5) {
        ay_tone(0, 700, 12);                           /* tronco */
    } else if (sfx_kind == 6) {
        ay_noise(8, 12);                               /* respingo */
        ay_tone(0, 400, 6);
    } else {
        ay_tone(0, 255 - ((60 - sfx_frames) / 12) * 40, 11);
    }
}


/* ---------------- estado exposto (smoke test le pelo .map) ------- */
int player_x, player_lane;
int speed;                      /* 0..16 (HUD mostra x18 km/h) */
unsigned int score;
int lives, stage, time_sec;
unsigned int distance_m;
int stage_dist_m;
int overtakes, crashes;
int invuln_frames;
int rival_lane[NRIVAL], rival_y[NRIVAL], rival_on[NRIVAL];
int rival_speed[NRIVAL];
int obs_lane[NOBS], obs_y[NOBS], obs_on[NOBS], obs_type[NOBS];

static unsigned int hi_score;
static int target_lane, frame_no, clip_top, player_draw_y;
static int decor_bottom = 192;
static int scroll_off, scroll_acc, dist_acc;
static int accel_timer, brake_timer, coast_timer;
static int spawn_timer, obs_timer, banner_timer, decor_dirty;
static unsigned int rng_state;
static int rival_acc[NRIVAL], rival_passed[NRIVAL], obs_acc[NOBS];

static int lane_x(int lane) { return 28 + lane * 20; } /* alinhado a byte: blit sem deslocamento */
static int max_speed(void)
{
    int m = 10 + stage;
    return m > 16 ? 16 : m;
}
static unsigned int rnd(void)
{
    rng_state = rng_state * 25173U + 13849U;
    return (rng_state >> 8) & 0xFF;
}

/* sprites originais 16px (mascara+dados, wb=4) */
static const unsigned char spr_player[] = { 0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0xFF,0xFF,0xF0,0xF0,0x00,0x00,0x0F,0x0F,0xFF,0xFF,0xFF,0xFF,0x00,0x00,0x3F,0x37,0xFF,0xEA,0xFF,0xF7,0x00,0x00,0x3F,0x3F,0xFF,0xEA,0xFF,0xFF,0x00,0x00,0xFF,0xFF,0xFF,0xEA,0xFF,0xFF,0xC0,0xC0,0xFF,0xFF,0xFF,0xEA,0xFF,0xFF,0xF0,0xD0,0xFF,0xFF,0xFF,0xEA,0xFF,0xFF,0xF0,0xD0,0xFF,0xFD,0xFF,0x55,0xFF,0x7F,0xF0,0xD0,0xFF,0xFD,0xFF,0xAA,0xFF,0x7F,0xF0,0xD0,0xFF,0xFD,0xFF,0xAA,0xFF,0x7F,0xC0,0xC0,0xFF,0xFD,0xFF,0x55,0xFF,0x7F,0xC0,0xC0,0xFF,0xFF,0xFF,0xEA,0xFF,0xFF,0xC0,0xC0,0xFF,0xFF,0xFF,0xEA,0xFF,0xFF,0xC0,0xC0,0xFF,0xFF,0xFF,0xEA,0xFF,0xFF,0xF0,0xD0,0xFF,0xFF,0xFF,0xEA,0xFF,0xFF,0xF0,0xD0,0xFF,0xFF,0xFF,0xEA,0xFF,0xFF,0xF0,0xD0,0xFF,0xFF,0xFF,0xEA,0xFF,0xFF,0xC0,0xC0,0xFF,0xFF,0xFF,0xEA,0xFF,0xFF,0xC0,0xC0,0x3F,0x3F,0xFF,0xEA,0xFF,0xFF,0x00,0x00,0x3F,0x3F,0xFF,0xEA,0xFF,0xFF,0x00,0x00,0xFF,0x55,0xFF,0x55,0xFF,0x55,0xF0,0x50,0xFF,0x55,0xFF,0x55,0xFF,0x55,0xF0,0x50,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00 };
static const unsigned char spr_rival_y[] = { 0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0xFF,0x55,0xF0,0x50,0x00,0x00,0x0F,0x05,0xFF,0x55,0xFF,0x55,0x00,0x00,0x3F,0x1D,0xFF,0x6A,0xFF,0x5D,0x00,0x00,0x3F,0x15,0xFF,0x6A,0xFF,0x55,0x00,0x00,0xFF,0x55,0xFF,0x6A,0xFF,0x55,0xC0,0x40,0xFF,0x55,0xFF,0x6A,0xFF,0x55,0xF0,0x70,0xFF,0x55,0xFF,0x6A,0xFF,0x55,0xF0,0x70,0xFF,0x57,0xFF,0xFF,0xFF,0xD5,0xF0,0x70,0xFF,0x57,0xFF,0xAA,0xFF,0xD5,0xF0,0x70,0xFF,0x57,0xFF,0xAA,0xFF,0xD5,0xC0,0x40,0xFF,0x57,0xFF,0xFF,0xFF,0xD5,0xC0,0x40,0xFF,0x55,0xFF,0x6A,0xFF,0x55,0xC0,0x40,0xFF,0x55,0xFF,0x6A,0xFF,0x55,0xC0,0x40,0xFF,0x55,0xFF,0x6A,0xFF,0x55,0xF0,0x70,0xFF,0x55,0xFF,0x6A,0xFF,0x55,0xF0,0x70,0xFF,0x55,0xFF,0x6A,0xFF,0x55,0xF0,0x70,0xFF,0x55,0xFF,0x6A,0xFF,0x55,0xC0,0x40,0xFF,0x55,0xFF,0x6A,0xFF,0x55,0xC0,0x40,0x3F,0x15,0xFF,0x6A,0xFF,0x55,0x00,0x00,0x3F,0x15,0xFF,0x6A,0xFF,0x55,0x00,0x00,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xF0,0xF0,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xF0,0xF0,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00 };
static const unsigned char spr_rival_g[] = { 0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0xFF,0x00,0xF0,0x00,0x00,0x00,0x0F,0x00,0xFF,0x00,0xFF,0x00,0x00,0x00,0x3F,0x04,0xFF,0x2A,0xFF,0x04,0x00,0x00,0x3F,0x00,0xFF,0x2A,0xFF,0x00,0x00,0x00,0xFF,0x00,0xFF,0x2A,0xFF,0x00,0xC0,0x00,0xFF,0x00,0xFF,0x2A,0xFF,0x00,0xF0,0x10,0xFF,0x00,0xFF,0x2A,0xFF,0x00,0xF0,0x10,0xFF,0x01,0xFF,0x55,0xFF,0x40,0xF0,0x10,0xFF,0x01,0xFF,0xAA,0xFF,0x40,0xF0,0x10,0xFF,0x01,0xFF,0xAA,0xFF,0x40,0xC0,0x00,0xFF,0x01,0xFF,0x55,0xFF,0x40,0xC0,0x00,0xFF,0x00,0xFF,0x2A,0xFF,0x00,0xC0,0x00,0xFF,0x00,0xFF,0x2A,0xFF,0x00,0xC0,0x00,0xFF,0x00,0xFF,0x2A,0xFF,0x00,0xF0,0x10,0xFF,0x00,0xFF,0x2A,0xFF,0x00,0xF0,0x10,0xFF,0x00,0xFF,0x2A,0xFF,0x00,0xF0,0x10,0xFF,0x00,0xFF,0x2A,0xFF,0x00,0xC0,0x00,0xFF,0x00,0xFF,0x2A,0xFF,0x00,0xC0,0x00,0x3F,0x00,0xFF,0x2A,0xFF,0x00,0x00,0x00,0x3F,0x00,0xFF,0x2A,0xFF,0x00,0x00,0x00,0xFF,0x55,0xFF,0x55,0xFF,0x55,0xF0,0x50,0xFF,0x55,0xFF,0x55,0xFF,0x55,0xF0,0x50,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00 };
static const unsigned char spr_cone[] = { 0x00,0x00,0x0F,0x0F,0x00,0x00,0x00,0x00,0x00,0x00,0x3F,0x3F,0xC0,0xC0,0x00,0x00,0x00,0x00,0x3F,0x3F,0xC0,0xC0,0x00,0x00,0x00,0x00,0xFF,0x55,0xF0,0x50,0x00,0x00,0x00,0x00,0xFF,0x55,0xF0,0x50,0x00,0x00,0x03,0x03,0xFF,0xFF,0xFC,0xFC,0x00,0x00,0x03,0x03,0xFF,0xFF,0xFC,0xFC,0x00,0x00,0x0F,0x05,0xFF,0x55,0xFF,0x55,0x00,0x00,0x0F,0x05,0xFF,0x55,0xFF,0x55,0x00,0x00,0x3F,0x3F,0xFF,0xFF,0xFF,0xFF,0xC0,0xC0,0xFF,0x55,0xFF,0x55,0xFF,0x55,0xF0,0x50,0xFF,0x55,0xFF,0x55,0xFF,0x55,0xF0,0x50 };
static const unsigned char spr_barrier[] = { 0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0xFF,0x55,0xFF,0x55,0xFF,0x55,0xF0,0x50,0xFF,0x5F,0xFF,0xD5,0xFF,0xFD,0xC0,0x40,0xFF,0x5F,0xFF,0xD5,0xFF,0xFD,0xC0,0x40,0xFF,0x5F,0xFF,0xD5,0xFF,0xFD,0xC0,0x40,0xFF,0x5F,0xFF,0xD5,0xFF,0xFD,0xC0,0x40,0xFF,0x55,0xFF,0x55,0xFF,0x55,0xF0,0x50,0x3F,0x3F,0x00,0x00,0x0F,0x0F,0xC0,0xC0,0x3F,0x3F,0x00,0x00,0x0F,0x0F,0xC0,0xC0,0x3F,0x3F,0x00,0x00,0x0F,0x0F,0xC0,0xC0,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00 };
static const unsigned char spr_oil[] = { 0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0xFF,0x00,0xF0,0x00,0x00,0x00,0x0F,0x00,0xFF,0x00,0xFF,0x00,0x00,0x00,0x3F,0x00,0xFF,0x15,0xFF,0x40,0xC0,0x00,0xFF,0x00,0xFF,0x00,0xFF,0x00,0xF0,0x00,0xFF,0x00,0xFF,0x00,0xFF,0x00,0xF0,0x00,0x3F,0x00,0xFF,0x00,0xFF,0x00,0xC0,0x00,0x0F,0x00,0xFF,0x00,0xFF,0x00,0x00,0x00,0x00,0x00,0xFF,0x00,0xF0,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00 };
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


/* ---- rotinas rapidas em assembly (pista, copia, sprite alinhado) -- */
static void decor_asm(void);
static void copy_rows(unsigned char *dst, const unsigned char *src,
                      int h, int dstride, int sstride);
static void blit16(int x, int y, int h, const unsigned char *spr);
#asm
_decor_asm:
    ld a,(_clip_top)
    ld l,a
    ld h,0
    add hl,hl
    add hl,hl
    add hl,hl
    add hl,hl
    add hl,hl
    ld de,$8000
    add hl,de
    push hl
    pop ix              ; ix = linha atual da VRAM
    ld hl,(_scroll_off)
    ld a,(_clip_top)
    ld e,a
    ld d,0
    add hl,de           ; hl = clip_top + scroll_off
    push hl
    ld de,24
decor_mod24:
    or a
    sbc hl,de
    jr nc,decor_mod24
    add hl,de
    ld a,l
    ld (decor_phase),a
    pop hl
    ld de,36
decor_mod36:
    or a
    sbc hl,de
    jr nc,decor_mod36
    add hl,de
    ld a,l
    ld (decor_pphase),a
    ld a,(_decor_bottom)
    ld hl,_clip_top
    sub (hl)
    ld (decor_rows),a
decor_loop:
    ld a,(decor_phase)
    cp 12
    jr c,decor_dash_on
    ld a,$AA
    ld (ix+11),a
    ld (ix+16),a
    ld (ix+21),a
    ld a,$55
    jr decor_edge
decor_dash_on:
    ld a,$5A
    ld (ix+11),a
    ld (ix+16),a
    ld (ix+21),a
    ld a,$FF
decor_edge:
    ld (ix+6),a
    ld (ix+25),a
    ld a,(decor_pphase)
    cp 3
    jr c,decor_post_red
    cp 9
    jr c,decor_post_yel
    xor a
    jr decor_post
decor_post_red:
    ld a,$FF
    jr decor_post
decor_post_yel:
    ld a,$55
decor_post:
    ld (ix+2),a
    ld (ix+3),a
    ld (ix+28),a
    ld (ix+29),a
    ld a,(decor_phase)
    inc a
    cp 24
    jr c,decor_ph_ok
    xor a
decor_ph_ok:
    ld (decor_phase),a
    ld a,(decor_pphase)
    inc a
    cp 36
    jr c,decor_pph_ok
    xor a
decor_pph_ok:
    ld (decor_pphase),a
    ld de,32
    add ix,de
    ld a,(decor_rows)
    dec a
    ld (decor_rows),a
    jr nz,decor_loop
    ret
decor_phase: db 0
decor_pphase: db 0
decor_rows: db 0

_copy_rows:
    push ix
    ld ix,0
    add ix,sp
    ld a,(ix+4)         ; sstride
    sub 5
    ld (cr_sadj),a
    ld a,(ix+6)         ; dstride
    sub 5
    ld (cr_dadj),a
    ld a,(ix+8)         ; h
    ld (cr_h),a
    ld l,(ix+10)        ; src
    ld h,(ix+11)
    ld e,(ix+12)        ; dst
    ld d,(ix+13)
    pop ix
cr_loop:
    ld bc,5
    ldir
    ld a,(cr_sadj)
    ld c,a
    ld b,0
    add hl,bc
    ld a,(cr_dadj)
    ld c,a
    ld b,0
    ex de,hl
    add hl,bc
    ex de,hl
    ld a,(cr_h)
    dec a
    ld (cr_h),a
    jr nz,cr_loop
    ret
cr_h: db 0
cr_sadj: db 0
cr_dadj: db 0

_blit16:
    push ix
    ld ix,0
    add ix,sp
    ld l,(ix+4)         ; spr
    ld h,(ix+5)
    ld a,(ix+6)         ; h
    ld (b16_h),a
    ld a,(ix+8)         ; y
    ld e,a
    ld d,0
    ex de,hl
    add hl,hl
    add hl,hl
    add hl,hl
    add hl,hl
    add hl,hl
    ld bc,$8000
    add hl,bc
    ld a,(ix+10)        ; x
    srl a
    srl a
    ld c,a
    ld b,0
    add hl,bc
    ex de,hl            ; de = dst, hl = spr
    pop ix
b16_row:
    ld b,4
b16_byte:
    ld a,(hl)
    inc hl
    ld c,(hl)
    inc hl
    or a
    jr z,b16_skip
    cpl
    push bc
    ld b,a
    ld a,(de)
    and b
    or c
    ld (de),a
    pop bc
b16_skip:
    inc de
    djnz b16_byte
    push hl
    ld hl,28
    add hl,de
    ex de,hl
    pop hl
    ld a,(b16_h)
    dec a
    ld (b16_h),a
    jr nz,b16_row
    ret
b16_h: db 0
#endasm

/* save-under incremental: bytes da VRAM sob cada entidade */
#define NSAVE 8
static unsigned char save_buf[NSAVE][120];
static unsigned char save_bx[NSAVE], save_y[NSAVE], save_h[NSAVE],
                     save_on[NSAVE];

static void save_under(int slot, int x, int y)
{
    int bx = x >> 2, y0 = y, h, r;
    unsigned char *dst = save_buf[slot];
    const unsigned char *src;
    if (y0 < clip_top) y0 = clip_top;
    h = y + CAR_H - y0;
    if (y0 + h > 192) h = 192 - y0;
    if (h <= 0) { save_on[slot] = 0; return; }
    if (bx < 0) bx = 0;
    if (bx > 27) bx = 27;
    save_bx[slot] = (unsigned char)bx;
    save_y[slot] = (unsigned char)y0;
    save_h[slot] = (unsigned char)h;
    save_on[slot] = 1;
    src = (const unsigned char *)(0x8000 + y0 * 32 + bx);
    copy_rows(dst, src, h, 5, 32);
    (void)r;
}

static void restore_under(int slot)
{
    int r;
    unsigned char *dst;
    const unsigned char *src = save_buf[slot];
    if (!save_on[slot])
        return;
    save_on[slot] = 0;
    dst = (unsigned char *)(0x8000 + save_y[slot] * 32 +
                            save_bx[slot]);
    copy_rows(dst, src, save_h[slot], 32, 5);
    (void)r;
}

static void erase_entities(void)
{
    int slot;
    for (slot = NSAVE - 1; slot >= 0; slot--)
        restore_under(slot);
}

static void blit_clip(int x, int y, int h,
                      const unsigned char *spr)
{
    if (y < clip_top) {
        spr += (clip_top - y) * 8;
        h -= clip_top - y;
        y = clip_top;
    }
    if (y + h > 192)
        h = 192 - y;
    if (h > 0) {
        if ((x & 3) == 0)
            blit16(x, y, h, spr);
        else
            blit_sprite(x, y, 4, h, spr, 0);
    }
}

static void draw_obstacle(int x, int y, int type)
{
    blit_clip(x, y, 12, type == 0 ? spr_cone :
              type == 1 ? spr_barrier : spr_oil);
}

/* ---------------- pista: grama, asfalto, faixas, zebras, postes --
 * A rolagem redesenha so as colunas de bytes das faixas (11/16/21),
 * das zebras (6/25) e dos postes (2-3/28-29), escrevendo direto na
 * VRAM: nada de apagar a tela, e barato o bastante para 30 fps. */
static void draw_decor(void) { decor_asm(); }

static void draw_road_bg(void)
{
    rect_fast(0, clip_top, 128, 192 - clip_top, COL_GREEN);
    rect_fast(ROAD_X, clip_top, ROAD_W, 192 - clip_top, COL_BLUE);
    draw_decor();
}

static void mirror_score(void)
{
    *(volatile unsigned char *)0x0123 =
        (unsigned char)(score / 100 > 255 ? 255 : score / 100);
    *(volatile unsigned char *)0x0124 =
        (unsigned char)(hi_score / 100 > 255 ? 255 : hi_score / 100);
}

static int hud_score, hud_time, hud_lives, hud_speed, hud_dist,
           hud_stage, hud_timer;

static void draw_hud(int force)
{
    if (!force && ++hud_timer < 10)
        return;
    hud_timer = 0;
    if (force) {
        rect_fast(0, 0, 128, HUD_H, COL_BLUE);
        rect_fast(0, HUD_H - 1, 128, 1, COL_GREEN);
        draw_text(2, 2, "PONTOS", COL_GREEN, 1);
        draw_text(52, 2, "TEMPO", COL_GREEN, 1);
        draw_text(90, 2, "VIDAS", COL_GREEN, 1);
        draw_text(2, 11, "VEL", COL_GREEN, 1);
        draw_text(34, 11, "DIST", COL_GREEN, 1);
        draw_text(78, 11, "TRECHO", COL_GREEN, 1);
        hud_score = hud_time = hud_lives = hud_speed = hud_dist =
            hud_stage = -1;
    }
    if ((int)score != hud_score) {
        hud_score = (int)score;
        rect_fast(28, 2, 20, 5, COL_BLUE);
        draw_num(28, 2, score, 5, COL_YELLOW);
        mirror_score();
    }
    if (time_sec != hud_time) {
        hud_time = time_sec;
        rect_fast(74, 2, 12, 5, COL_BLUE);
        draw_num(74, 2, (unsigned int)time_sec, 3, COL_YELLOW);
    }
    if (lives != hud_lives) {
        hud_lives = lives;
        rect_fast(114, 2, 8, 5, COL_BLUE);
        draw_num(114, 2, (unsigned int)lives, 1, COL_YELLOW);
    }
    if (speed != hud_speed) {
        hud_speed = speed;
        rect_fast(16, 11, 12, 5, COL_BLUE);
        draw_num(16, 11, (unsigned int)(speed * 18), 3, COL_YELLOW);
    }
    if ((int)distance_m != hud_dist) {
        hud_dist = (int)distance_m;
        rect_fast(54, 11, 20, 5, COL_BLUE);
        draw_num(54, 11, distance_m, 5, COL_YELLOW);
    }
    if (stage != hud_stage) {
        hud_stage = stage;
        rect_fast(104, 11, 8, 5, COL_BLUE);
        draw_num(104, 11, (unsigned int)stage, 2, COL_YELLOW);
    }
}

static void draw_entities(void)
{
    int i;
    for (i = 0; i < NOBS; i++)
        if (obs_on[i]) {
            save_under(i, lane_x(obs_lane[i]), obs_y[i]);
            draw_obstacle(lane_x(obs_lane[i]), obs_y[i],
                          obs_type[i]);
        }
    for (i = 0; i < NRIVAL; i++)
        if (rival_on[i]) {
            save_under(2 + i, lane_x(rival_lane[i]), rival_y[i]);
            blit_clip(lane_x(rival_lane[i]), rival_y[i], CAR_H,
                      (i & 1) ? spr_rival_g : spr_rival_y);
        }
    if (invuln_frames > 0 && ((frame_no >> 2) & 1))
        return;                                  /* piscada pos-batida */
    save_under(7, player_x, player_draw_y);
    blit_clip(player_x, player_draw_y, CAR_H, spr_player);
}

static void draw_banner(void)
{
    if (banner_timer <= 0 || (frame_no & 15) != 0)
        return;
    rect_fast(34, 76, 60, 22, COL_GREEN);
    rect_fast(36, 78, 56, 18, COL_BLUE);
    draw_text(44, 82, "TRECHO", COL_GREEN, 1);
    draw_num(70, 82, (unsigned int)stage, 2, COL_YELLOW);
    draw_text(42, 89, "TEMPO +20", COL_YELLOW, 1);
}

/* ---------------- logica da corrida ----------------------------- */
static void spawn_rival(void)
{
    int i, j, lane, active = 0, limit = 2 + stage;
    if (limit > NRIVAL) limit = NRIVAL;
    for (i = 0; i < NRIVAL; i++)
        if (rival_on[i]) active++;
    if (active >= limit)
        return;
    lane = (int)(rnd() & 3);
    for (j = 0; j < NRIVAL; j++)
        if (rival_on[j] && rival_lane[j] == lane &&
            rival_y[j] < 56)
            return;                              /* nao empilha */
    for (i = 0; i < NRIVAL; i++)
        if (!rival_on[i]) {
            rival_on[i] = 1;
            rival_lane[i] = lane;
            rival_y[i] = clip_top - CAR_H;
            rival_speed[i] = 3 + (int)(rnd() & 3) +
                             (stage > 3 ? 1 : 0);
            if (rival_speed[i] > 8) rival_speed[i] = 8;
            rival_acc[i] = 0;
            rival_passed[i] = 0;
            return;
        }
}

static void spawn_obstacle(void)
{
    int i;
    for (i = 0; i < NOBS; i++)
        if (!obs_on[i]) {
            obs_on[i] = 1;
            obs_lane[i] = (int)(rnd() & 3);
            obs_y[i] = clip_top - 12;
            obs_type[i] = (int)(rnd() % 3);
            obs_acc[i] = 0;
            return;
        }
}

static int overlap_car(int x, int y)
{
    return player_x + 1 < x + CAR_W - 1 &&
           x + 1 < player_x + CAR_W - 1 &&
           PLAYER_Y + 2 < y + CAR_H - 2 &&
           y + 2 < PLAYER_Y + CAR_H - 2;
}

static void update_game(int input, int left_edge, int right_edge)
{
    int i, px, tx;

    /* acelerar / frear / deixar rolar */
    if (input & (MOVE_UP | MOVE_FIRE)) {
        if (--accel_timer <= 0) {
            accel_timer = 4;
            if (speed < max_speed()) speed++;
        }
        coast_timer = 14;
    } else if (input & MOVE_DOWN) {
        if (--brake_timer <= 0) {
            brake_timer = 3;
            if (speed > 0) speed--;
        }
        coast_timer = 14;
    } else if (--coast_timer <= 0) {
        coast_timer = 14;
        if (speed > 0) speed--;
    }
    if (speed > max_speed()) speed = max_speed();

    /* trocar de faixa (suave) */
    if (left_edge && target_lane > 0) target_lane--;
    if (right_edge && target_lane < 3) target_lane++;
    player_lane = target_lane;
    tx = lane_x(target_lane);
    if (player_x < tx) {
        player_x += 3;
        if (player_x > tx) player_x = tx;
    } else if (player_x > tx) {
        player_x -= 3;
        if (player_x < tx) player_x = tx;
    }

    /* rolagem da pista proporcional a velocidade */
    scroll_acc += speed;
    px = scroll_acc / 4;
    scroll_acc -= px * 4;
    if (px > 0) {
        scroll_off += px;
        decor_dirty = 1;    /* redesenhado 1x por quadro */
    }

    /* distancia, pontos por distancia e trecho */
    dist_acc += speed;
    while (dist_acc >= 6) {
        dist_acc -= 6;
        distance_m++;
        stage_dist_m++;
        if ((distance_m % 10) == 0)
            score++;
    }
    if (stage_dist_m >= STAGE_LEN) {
        stage_dist_m -= STAGE_LEN;
        stage++;
        time_sec += 20;
        score += 500;
        banner_timer = 90;
        sfx_start(2);
    }
    if (banner_timer > 0 && --banner_timer == 0)
        draw_road_bg();                          /* apaga o aviso */

    /* trafego e obstaculos: quanto mais denso o trecho, menor
     * o intervalo entre nascimentos */
    if (--spawn_timer <= 0) {
        int iv = 74 - stage * 7;
        spawn_timer = iv < 30 ? 30 : iv;
        spawn_rival();
    }
    if (--obs_timer <= 0) {
        int iv = 170 - stage * 12;
        obs_timer = iv < 84 ? 84 : iv;
        spawn_obstacle();
    }

    for (i = 0; i < NRIVAL; i++) {
        int dy;
        if (!rival_on[i])
            continue;
        rival_acc[i] += speed - rival_speed[i];
        dy = rival_acc[i] / 3;
        rival_acc[i] -= dy * 3;
        rival_y[i] += dy;
        if (!rival_passed[i] && rival_y[i] > PLAYER_Y + CAR_H &&
            speed > rival_speed[i]) {
            rival_passed[i] = 1;
            overtakes++;
            score += (unsigned int)(100 + stage * 10);
            sfx_start(1);                        /* ultrapassou! */
        }
        if (rival_y[i] > 204 || rival_y[i] < clip_top - 44)
            rival_on[i] = 0;
    }
    for (i = 0; i < NOBS; i++) {
        int dy;
        if (!obs_on[i])
            continue;
        obs_acc[i] += speed;
        dy = obs_acc[i] / 3;
        obs_acc[i] -= dy * 3;
        obs_y[i] += dy;
        if (obs_y[i] > 204)
            obs_on[i] = 0;
    }

    /* colisoes */
    if (invuln_frames > 0)
        invuln_frames--;
    else {
        for (i = 0; i < NRIVAL; i++)
            if (rival_on[i] &&
                overlap_car(lane_x(rival_lane[i]), rival_y[i])) {
                rival_on[i] = 0;
                crashes++;
                lives--;                         /* rival: perde vida */
                speed = 2;
                invuln_frames = 90;
                sfx_start(4);
                break;
            }
        if (invuln_frames == 0)
            for (i = 0; i < NOBS; i++)
                if (obs_on[i] &&
                    player_x + 1 < lane_x(obs_lane[i]) + CAR_W - 1 &&
                    lane_x(obs_lane[i]) + 1 < player_x + CAR_W - 1 &&
                    PLAYER_Y + 2 < obs_y[i] + 12 &&
                    obs_y[i] < PLAYER_Y + CAR_H - 2) {
                    int type = obs_type[i];
                    obs_on[i] = 0;
                    crashes++;
                    speed /= 3;                  /* obstaculo: perde
                                                    velocidade */
                    if (score >= 50) score -= 50;
                    else score = 0;
                    invuln_frames = 60;
                    if (type == 2) {             /* oleo: joga de faixa */
                        if (target_lane < 3 &&
                            (target_lane == 0 || (rnd() & 1)))
                            target_lane++;
                        else if (target_lane > 0)
                            target_lane--;
                        player_lane = target_lane;
                    }
                    sfx_start(5);
                    break;
                }
    }
}

static int play_game(void)
{
    int prev_input = 0xFFFF, i;
    unsigned int last_ticks = ticks, sec_ticks = ticks;

    score = 0; lives = 3; stage = 1; time_sec = 60;
    distance_m = 0; stage_dist_m = 0;
    overtakes = 0; crashes = 0; speed = 0;
    target_lane = 1; player_lane = 1;
    player_x = lane_x(1); player_draw_y = PLAYER_Y;
    clip_top = HUD_H; decor_bottom = 192; invuln_frames = 0;
    scroll_off = 0; scroll_acc = 0; dist_acc = 0;
    accel_timer = brake_timer = coast_timer = 0;
    spawn_timer = 50; obs_timer = 220; banner_timer = 60;
    rng_state = (unsigned int)(ticks * 7U + 12345U);
    for (i = 0; i < NRIVAL; i++) rival_on[i] = 0;
    for (i = 0; i < NOBS; i++) obs_on[i] = 0;
    rival_on[0] = 1; rival_lane[0] = 0; rival_y[0] = 44;
    rival_speed[0] = 4; rival_acc[0] = 0; rival_passed[0] = 0;
    rival_on[1] = 1; rival_lane[1] = 2; rival_y[1] = 96;
    rival_speed[1] = 5; rival_acc[1] = 0; rival_passed[1] = 0;
    for (i = 0; i < NSAVE; i++) save_on[i] = 0;
    draw_hud(1);
    draw_road_bg();

    while (lives > 0 && time_sec > 0) {
        int input, dt, step;
        unsigned int now = ticks;
        dt = (int)((now - last_ticks) / 12U);
        last_ticks = now;
        if (dt < 1) dt = 1;
        if (dt > 3) dt = 3;
        frame_no++;
        input = read_input();
        erase_entities();
        for (step = 0; step < dt; step++) {
            int left_edge = step == 0 &&
                (input & MOVE_LEFT) && !(prev_input & MOVE_LEFT);
            int right_edge = step == 0 &&
                (input & MOVE_RIGHT) && !(prev_input & MOVE_RIGHT);
            update_game(input, left_edge, right_edge);
            if (lives <= 0)
                break;
        }
        prev_input = input;
        if (decor_dirty) {
            decor_dirty = 0;
            draw_decor();
        }
        if (now - sec_ticks >= 368U) {
            sec_ticks += 368U;
            time_sec--;
        }
        draw_entities();
        draw_banner();
        draw_hud(0);
        sfx_tick(dt);
        if (sfx_frames <= 0)                     /* ronco do motor */
            ay_tone(0, 520 - speed * 24, speed > 0 ? 7 : 0);
        frame_wait();
    }
    sound_off();
    if (lives <= 0) {
        sfx_start(4);
        for (i = 0; i < 40; i++) {
            sfx_tick(1);
            frame_wait();
            frame_no++;
        }
        sound_off();
    }
    return 0;
}

/* ---------------- titulo e fim de jogo -------------------------- */
static void draw_title(void)
{
    int i;
    clip_top = 62;
    decor_bottom = 164;
    player_draw_y = 126;
    player_x = lane_x(1); player_lane = 1; target_lane = 1;
    invuln_frames = 0; scroll_off = 0;
    for (i = 0; i < NRIVAL; i++) rival_on[i] = 0;
    for (i = 0; i < NOBS; i++) obs_on[i] = 0;
    rival_on[0] = 1; rival_lane[0] = 0; rival_y[0] = 78;
    rival_on[1] = 1; rival_lane[1] = 3; rival_y[1] = 104;
    for (i = 0; i < NSAVE; i++) save_on[i] = 0;
    draw_road_bg();
    rect_fast(0, 0, 128, 62, COL_BLUE);
    rect_fast(0, 61, 128, 1, COL_GREEN);
    draw_text_c(8, "PRO RACER", COL_RED, 3);
    draw_text_c(6, "PRO RACER", COL_YELLOW, 3);
    draw_text_c(28, "MC-1000", COL_YELLOW, 2);
    draw_text_c(42, "ULTRAPASSE E VENCA O TEMPO", COL_GREEN, 1);
    draw_text_c(51, "MARCELO COELHO SILVA", COL_YELLOW, 1);
    draw_entities();
    rect_fast(0, 164, 128, 28, COL_BLUE);
    draw_text_c(168, "Q ACELERA  A FREIA  O P FAIXA", COL_GREEN, 1);
    if (hi_score > 0) {
        draw_text(34, 177, "RECORDE", COL_GREEN, 1);
        draw_num(66, 177, hi_score, 5, COL_YELLOW);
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
        erase_entities();
        scroll_off += 2;                         /* pista rolando */
        draw_decor();
        draw_entities();
        if ((frame_no & 15) == 0) {
            rect_fast(8, 183, 112, 7, COL_BLUE);
            if ((frame_no >> 4) & 1)
                draw_text_c(184, "M TECLADO - FOGO JOYSTICK",
                            COL_YELLOW, 1);
        }
    }
}

static void game_over_screen(int won)
{
    int input, prev = 0xFFFF;
    (void)won;
    rect_fast(14, 52, 100, 92, COL_GREEN);
    rect_fast(16, 54, 96, 88, COL_BLUE);
    draw_text_c(62, "FIM DA CORRIDA", COL_RED, 1);
    draw_text_c(72, "PONTOS", COL_GREEN, 1);
    draw_num(52, 80, score, 5, COL_YELLOW);
    draw_text(30, 92, "DISTANCIA", COL_GREEN, 1);
    draw_num(70, 92, distance_m, 5, COL_YELLOW);
    draw_text(30, 102, "TRECHO", COL_GREEN, 1);
    draw_num(58, 102, (unsigned int)stage, 2, COL_YELLOW);
    draw_text(30, 112, "RECORDE", COL_GREEN, 1);
    draw_num(62, 112, hi_score, 5, COL_YELLOW);
    if (score >= hi_score && score > 0)
        draw_text_c(122, "NOVO RECORDE!", COL_RED, 1);
    draw_text_c(132, "FOGO VOLTA", COL_GREEN, 1);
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
        game_over_screen(0);
    }
    return 0;
}
