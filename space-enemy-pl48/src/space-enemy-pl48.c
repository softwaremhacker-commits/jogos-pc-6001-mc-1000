/*
 * SPACE ENEMY PL48 MC-1000 - conversao homebrew para o CCE MC-1000
 * ----------------------------------------------------------------
 * EXIGE ROM B + expansao PL48 (48 KB de RAM). NAO roda na maquina
 * base de 16 KB nem so com a ROM A: o binario passa de 16 KB de
 * proposito. Conjunto "PC 6001 - PL48 + MC 1000", pedido de
 * Marcelo Coelho Silva em 2026-12-18.
 *
 * Recriacao ORIGINAL, escrita do zero em C (z88dk, +mc1000), do
 * Space Enemy avulso de 32 KB do NEC PC-6001 (a versao maior, de
 * Mode 4) -- NAO e a versao do AX-6/Mode 1 ja feita no conjunto
 * de 16 KB (space-enemy-mc1000: 18 inimigos, 3 cupulas, 2 tiros).
 * Aqui o escopo maior que os 48 KB permitem: 28 inimigos em
 * 6 formacoes, 5 tipos (2 quadros de animacao cada), 4 cupulas,
 * nave-mae a cada 5 ondas, power-ups, particulas, 5 setores com
 * fundo proprio, musica no canal B do AY e 3 dificuldades.
 * Nenhuma ROM foi baixada e nenhum codigo, desenho ou som do
 * original foi copiado: sprites, sons e regras de detalhe sao
 * originais. Preparado por Marcelo Coelho Silva.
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
 * vermelho): azul e o espaco, verde a nave/batedores, amarelo
 * cacadores/cupulas, vermelho comandantes/perigo. CSS=1 daria
 * espaco magenta e tiraria verde e vermelho.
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
#define MAXE        28
#define MAXPB       4
#define MAXEB       10
#define NSAVE       29          /* nave + 28 inimigos */
#define SLOT_SHIP   0
#define SLOT_EN     1
#define DOME_Y      172
#define GROUND_Y    186
#define SHIP_MIN_Y  138
#define SHIP_MAX_Y  162

/* estados do inimigo */
#define EN_DEAD     0
#define EN_FORM     1
#define EN_DIVE     2
#define EN_RETURN   3
#define EN_BOOM     4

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
static const unsigned char spr_ship1[] = { 0x00,0x00,0x3C,0x14,0x00,0x00,0x00,0x00,0x3C,0x14,0x00,0x00,0x00,0x00,0xFF,0x41,0x00,0x00,0x00,0x00,0xFF,0x00,0x00,0x00,0x0F,0x00,0xFF,0x00,0xF0,0x00,0x3F,0x01,0xFF,0x00,0xFC,0x40,0xFF,0x00,0xFF,0x00,0xFF,0x00,0xF0,0xF0,0xFF,0x00,0x0F,0x0F }; /* 12x8 */
static const unsigned char spr_ship2[] = { 0x00,0x00,0x3C,0x14,0x00,0x00,0x00,0x00,0xFF,0x41,0x00,0x00,0x00,0x00,0xFF,0x00,0x00,0x00,0x03,0x00,0xFF,0x00,0xC0,0x00,0x0F,0x00,0xFF,0x00,0xF0,0x00,0x3F,0x01,0xFF,0x00,0xFC,0x40,0xFF,0x00,0xFF,0x00,0xFF,0x00,0xC0,0xC0,0xFF,0x00,0x03,0x03 }; /* 12x8 */
static const unsigned char spr_scout1[] = { 0xF0,0x00,0x00,0x00,0x0F,0x00,0x3C,0x00,0x00,0x00,0x3C,0x00,0x0F,0x00,0xFF,0x00,0xF0,0x00,0x3F,0x03,0xFF,0x00,0xFC,0xC0,0xFF,0x00,0xFF,0x00,0xFF,0x00,0x0F,0x00,0x00,0x00,0xF0,0x00,0x3C,0x00,0x00,0x00,0x3C,0x00,0xF0,0x00,0x00,0x00,0x0F,0x00 }; /* 12x8 */
static const unsigned char spr_scout2[] = { 0x0F,0x00,0x00,0x00,0xF0,0x00,0x03,0x00,0xFF,0x00,0xC0,0x00,0x0F,0x00,0xFF,0x00,0xF0,0x00,0x3F,0x03,0xFF,0x00,0xFC,0xC0,0xFF,0x00,0xFF,0x00,0xFF,0x00,0x3F,0x00,0x00,0x00,0xFC,0x00,0xF0,0x00,0x00,0x00,0x0F,0x00,0x00,0x00,0x00,0x00,0x00,0x00 }; /* 12x8 */
static const unsigned char spr_fighter1[] = { 0xF0,0x50,0x00,0x00,0x0F,0x05,0x3F,0x15,0x00,0x00,0xFC,0x54,0x0F,0x05,0xFF,0x55,0xF0,0x50,0x3F,0x17,0xFF,0x55,0xFC,0xD4,0xFF,0x55,0xFF,0x55,0xFF,0x55,0x0F,0x05,0x3C,0x14,0x3C,0x14,0x3C,0x14,0x00,0x00,0x3C,0x14,0xF0,0x50,0x00,0x00,0x0F,0x05 }; /* 12x8 */
static const unsigned char spr_fighter2[] = { 0x0F,0x05,0x00,0x00,0xF0,0x50,0x03,0x01,0xFF,0x55,0xC0,0x40,0x0F,0x05,0xFF,0x55,0xF0,0x50,0x3F,0x17,0xFF,0x55,0xFC,0xD4,0xFF,0x55,0xFF,0x55,0xFF,0x55,0x3F,0x15,0x3C,0x14,0xFC,0x54,0xF0,0x50,0x00,0x00,0x0F,0x05,0x00,0x00,0x00,0x00,0x00,0x00 }; /* 12x8 */
static const unsigned char spr_commander1[] = { 0xFC,0xFC,0x00,0x00,0x3F,0x3F,0x3F,0x3F,0xC3,0xC3,0xFC,0xFC,0x0F,0x0F,0xFF,0xFF,0xF0,0xF0,0x3F,0x3D,0xFF,0xFF,0xFC,0x7C,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0x3F,0x3F,0x3C,0x3C,0xFC,0xFC,0x0F,0x0F,0x00,0x00,0xF0,0xF0,0x3C,0x3C,0x00,0x00,0x3C,0x3C }; /* 12x8 */
static const unsigned char spr_commander2[] = { 0x3F,0x3F,0x00,0x00,0xFC,0xFC,0x0F,0x0F,0xFF,0xFF,0xF0,0xF0,0x3F,0x3F,0xFF,0xFF,0xFC,0xFC,0xFF,0xFD,0xFF,0xFF,0xFF,0x7F,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0x0F,0x0F,0x3C,0x3C,0xF0,0xF0,0x3C,0x3C,0x00,0x00,0x3C,0x3C,0xF0,0xF0,0x00,0x00,0x0F,0x0F }; /* 12x8 */
static const unsigned char spr_elite1[] = { 0x3F,0x01,0xFF,0x55,0xFC,0x40,0xFF,0x05,0xFF,0x55,0xFF,0x50,0xFF,0x1F,0xFF,0x55,0xFF,0xF4,0xFF,0x15,0xFF,0x55,0xFF,0x54,0x3F,0x05,0xFF,0x00,0xFC,0x50,0x0F,0x01,0xFF,0x55,0xF0,0x40,0x3C,0x00,0x3C,0x14,0x3C,0x00,0xF0,0x00,0x00,0x00,0x0F,0x00 }; /* 12x8 */
static const unsigned char spr_elite2[] = { 0xFF,0x05,0xFF,0x55,0xFF,0x50,0x3F,0x05,0xFF,0x55,0xFC,0x50,0xFF,0x1F,0xFF,0x55,0xFF,0xF4,0xFF,0x15,0xFF,0x55,0xFF,0x54,0x3F,0x05,0xFF,0x00,0xFC,0x50,0x3F,0x01,0xFF,0x55,0xFC,0x40,0xF0,0x00,0x3C,0x14,0x0F,0x00,0x00,0x00,0x00,0x00,0x00,0x00 }; /* 12x8 */
static const unsigned char spr_weaver1[] = { 0xF0,0x00,0xFF,0xFF,0x0F,0x00,0x3C,0x00,0xFF,0xFF,0x3C,0x00,0x0F,0x00,0xFF,0xFF,0xF0,0x00,0x03,0x00,0xFF,0xFF,0xC0,0x00,0x0F,0x00,0xFF,0xFF,0xF0,0x00,0x3C,0x00,0xFF,0xFF,0x3C,0x00,0xF0,0x00,0xFF,0xFF,0x0F,0x00,0x00,0x00,0xC3,0xC3,0x00,0x00 }; /* 12x8 */
static const unsigned char spr_weaver2[] = { 0x00,0x00,0xFF,0xFF,0x00,0x00,0x3C,0x00,0xFF,0xFF,0x3C,0x00,0xFF,0x00,0xFF,0xFF,0xFF,0x00,0x0F,0x00,0xFF,0xFF,0xF0,0x00,0x0F,0x00,0xFF,0xFF,0xF0,0x00,0xFF,0x00,0xFF,0xFF,0xFF,0x00,0x3C,0x00,0xFF,0xFF,0x3C,0x00,0x00,0x00,0xC3,0xC3,0x00,0x00 }; /* 12x8 */
static const unsigned char spr_boom[] = { 0xC3,0xC1,0x00,0x00,0xC3,0x43,0x30,0x30,0xC3,0x41,0x0C,0x0C,0x0F,0x0D,0xFF,0xFF,0xF0,0x70,0xFF,0x57,0xFF,0xD7,0xFF,0xD5,0xFF,0x57,0xFF,0x55,0xFF,0xD5,0x0F,0x0D,0xFF,0xFF,0xF0,0x70,0x30,0x30,0xC3,0x41,0x0C,0x0C,0xC3,0xC1,0x00,0x00,0xC3,0x43 }; /* 12x8 */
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

/* ---------------- estado exposto (smoke test le pelo.map) ------- */
int ship_x, ship_y;
unsigned int score;
int lives;
int wave;
int enemies_alive;
int divers_count;
int kills;
int shots_fired;
int dives_count;
int enemy_shots_fired;
int base_hp_total;
int base_destroyed;
unsigned char en_state[MAXE];
signed char en_x[MAXE];
unsigned char en_y[MAXE];
unsigned char en_kami[MAXE];
signed char dome_hp[4];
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
int formation;
int sector;
int particles_on;
unsigned char eb_on[MAXEB];
signed char eb_x[MAXEB];
unsigned char eb_y[MAXEB];

static unsigned int hi_score;
static int game_frame;
static signed char game_state;
static signed char state_timer;
static signed char invuln;
static signed char fire_cool;
static unsigned char dive_timer;
static unsigned char form_fire_timer;
static unsigned int next_extra;
static unsigned int rng_state;

static unsigned char en_type[MAXE];
static signed char en_vx[MAXE];
static signed char en_vy[MAXE];
static signed char en_timer[MAXE];
static signed char en_slot_x[MAXE];
static unsigned char en_slot_y[MAXE];
static signed char en_target_x[MAXE];
static unsigned char en_pull_y[MAXE];
static unsigned char en_hp[MAXE];
static signed char pb_vx[MAXPB];
static unsigned char pb_on[MAXPB];
static int boss_vx;
static int boss_timer;
static int boss_spawn_timer;
static int rapid_timer;
static int triple_timer;
static int pu_timer;
#define MAXPART 48
static signed char part_x[MAXPART];
static signed char part_y[MAXPART];
static signed char part_vx[MAXPART];
static signed char part_vy[MAXPART];
static unsigned char part_life[MAXPART];
static unsigned char part_col[MAXPART];
static unsigned char pb_x[MAXPB];
static unsigned char pb_y[MAXPB];
static signed char eb_vx[MAXEB];
static signed char eb_vy[MAXEB];

static const int dome_x[4] = { 4, 36, 68, 100 };
/* balanco da formacao: seno aproximado, periodo 32 */
static const signed char sway_tab[32] = {
    0,1,2,3,4,5,5,6,6,6,5,5,4,3,2,1,
    0,-1,-2,-3,-4,-5,-5,-6,-6,-6,-5,-5,-4,-3,-2,-1
};

static int rnd(int n)
{
    int r;
    rng_state = rng_state * 25173U + 13849U;
    r = (int)((rng_state >> 8) & 127);
    while (r >= n)
        r -= n;
    return r;
}

static int sway(void)
{
    return sway_tab[(game_frame >> 4) & 31]; /* lento: redesenha pouco */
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
        next_extra += 8000;
        lives++;
        sfx_start(6);
    }
    mirror_score();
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


static void draw_domes(void);

static signed char drawn_sway;
static signed char drawn_bob;

static int bob(void)
{
    return (game_frame >> 4) & 1;   /* bob + quadro de animacao */
}

/* Apaga so quem vai mudar de posicao/aparencia: a formacao
 * estavel (mesmo balanco) fica desenhada; mergulhadores,
 * retornando, explosoes e a nave apagam sempre. Transicoes
 * durante o passo (mergulho, explosao) restauram o slot na
 * hora, e draw_entities redesenha quem estiver sem save-under. */
static void erase_entities(int force)
{
    int i;
    int form_stale = force || sway() != drawn_sway ||
                     bob() != drawn_bob;
    restore_under(SLOT_SHIP);
    for (i = MAXE - 1; i >= 0; i--)
        if (form_stale || en_state[i] != EN_FORM)
            restore_under(SLOT_EN + i);
    /* tiros: apagam pela propria caixa (fundo azul do espaco);
     * tiro inimigo baixo pode ter tocado a cupula: redesenha */
    for (i = 0; i < MAXEB; i++)
        if (eb_on[i]) {
            rect_fast(eb_x[i], eb_y[i], 2, 5, COL_BLUE);
            if (eb_y[i] > 158)
                draw_domes();
        }
    for (i = 0; i < MAXPB; i++)
        if (pb_on[i])
            rect_fast(pb_x[i], pb_y[i], 2, 6, COL_BLUE);
    if (particles_on)
        for (i = 0; i < MAXPART; i++)
            if (part_life[i])
                plot(part_x[i], part_y[i], COL_BLUE);
    if (pu_on)
        rect_fast(pu_x, pu_y, 8, 8, COL_BLUE);
    if (boss_on)
        rect_fast(boss_x, boss_y, 44, 16, COL_BLUE);
}

/* ---------------- cena: estrelas, solo, cupulas, HUD ------------ */
static int hud_score, hud_wave, hud_base, hud_lives, hud_bar;

static void draw_dome(int d)
{
    int x = dome_x[d];
    int hp = dome_hp[d];
    int i;
    rect_fast(x - 2, DOME_Y - 4, 28, 18, COL_BLUE);
    if (hp <= 0) {                  /* escombros */
        rect_fast(x, GROUND_Y - 3, 24, 3, COL_RED);
        rect_fast(x + 3, GROUND_Y - 5, 6, 2, COL_RED);
        rect_fast(x + 14, GROUND_Y - 4, 5, 1, COL_YELLOW);
        return;
    }
    if (hp >= 4)
        rect_fast(x + 8, DOME_Y - 2, 8, 2, COL_GREEN);
    if (hp >= 3)
        rect_fast(x + 6, DOME_Y, 12, 2, COL_YELLOW);
    if (hp >= 2)
        rect_fast(x + 3, DOME_Y + 2, 18, 2, COL_YELLOW);
    rect_fast(x + 1, DOME_Y + 4, 22, 3, COL_YELLOW);
    rect_fast(x, DOME_Y + 7, 24, 7, COL_YELLOW);
    rect_fast(x + 9, DOME_Y + 8, 6, 6, COL_BLUE);   /* porta */
    rect_fast(x + 4, DOME_Y + 5, 3, 2, COL_GREEN);  /* janela */
    rect_fast(x + 17, DOME_Y + 5, 3, 2, COL_GREEN);
    if (hp <= 2) {                  /* rachaduras */
        rect_fast(x + 7, DOME_Y + 3, 2, 4, COL_RED);
        rect_fast(x + 15, DOME_Y + 6, 2, 4, COL_RED);
    }
    if (hp == 1) {
        rect_fast(x + 2, DOME_Y + 9, 5, 2, COL_RED);
        rect_fast(x + 18, DOME_Y + 10, 4, 2, COL_RED);
    }
    for (i = 0; i < 5; i++)         /* pips de integridade */
        rect_fast(x + 2 + i * 4, DOME_Y - 4, 3, 2,
                  i < hp ? COL_GREEN : COL_RED);
}

static void draw_domes(void)
{
    int d;
    for (d = 0; d < 4; d++)
        draw_dome(d);
}

static void hud_seg(int x, const char *lbl, int val)
{
    rect_fast(x, 0, 32, 12, COL_BLUE);
    draw_text(x + 2, 3, lbl, COL_GREEN, 1);
    draw_num(x + 20, 3, (unsigned int)val, 2, COL_YELLOW);
}

static void draw_hud(int force)
{
    int i;
    if (force || (int)score != hud_score) {
        hud_score = (int)score;
        rect_fast(0, 0, 26, 12, COL_BLUE);
        draw_num(2, 3, score, 5, COL_YELLOW);
    }
    if (force || wave != hud_wave) {
        hud_wave = wave;
        hud_seg(28, "ONDA", wave);
    }
    if (force || base_hp_total != hud_base) {
        hud_base = base_hp_total;
        hud_seg(58, "BASE", base_hp_total);
    }
    if (force || lives != hud_lives) {
        hud_lives = lives;
        rect_fast(92, 0, 36, 12, COL_BLUE);
        for (i = 0; i < lives && i < 4; i++) {
            int x = 94 + i * 9;
            rect_fast(x + 3, 2, 2, 3, COL_YELLOW);
            rect_fast(x, 5, 8, 3, COL_GREEN);
            rect_fast(x, 8, 2, 2, COL_RED);
            rect_fast(x + 6, 8, 2, 2, COL_RED);
        }
    }
    {
        int bar = shield_timer > 0 ? 2 :
                  (triple_timer > 0 || rapid_timer > 0) ? 1 : 0;
        if (force || bar != hud_bar) {
            hud_bar = bar;
            rect_fast(92, 11, 34, 2, bar == 2 ? COL_GREEN :
                      bar == 1 ? COL_YELLOW : COL_BLUE);
        }
    }
    if (force)
        rect_fast(0, HUD_H - 1, 128, 1, COL_GREEN);
}

static const char *sector_name(int sec)
{
    static const char *names[5] = {
        "SETOR ALFA", "SETOR BETA", "SETOR GAMA",
        "SETOR DELTA", "SETOR OMEGA"
    };
    return names[sec % 5];
}
static void draw_sector_bg(void)
{
    int sec = sector % 5;
    int i;
    if (sec == 0) {                 /* planeta com anel */
        rect_fast(96, 98, 24, 4, COL_GREEN);
        rect_fast(92, 102, 32, 8, COL_GREEN);
        rect_fast(96, 110, 24, 4, COL_GREEN);
        rect_fast(88, 105, 40, 2, COL_YELLOW);
        rect_fast(100, 103, 8, 3, COL_RED);
    } else if (sec == 1) {          /* montanhas */
        for (i = 0; i < 4; i++) {
            int bx = i * 34;
            rect_fast(bx + 12, 148, 10, 6, COL_RED);
            rect_fast(bx + 8, 154, 18, 8, COL_RED);
            rect_fast(bx + 4, 162, 26, 10, COL_RED);
            rect_fast(bx + 14, 146, 6, 3, COL_YELLOW);
        }
    } else if (sec == 2) {          /* lua e crateras */
        rect_fast(8, 20, 20, 4, COL_YELLOW);
        rect_fast(4, 24, 28, 10, COL_YELLOW);
        rect_fast(8, 34, 20, 4, COL_YELLOW);
        rect_fast(12, 26, 5, 4, COL_RED);
        rect_fast(22, 30, 4, 3, COL_RED);
    } else if (sec == 3) {          /* torres da base */
        for (i = 0; i < 3; i++) {
            int bx = 14 + i * 44;
            rect_fast(bx, 150, 4, 22, COL_GREEN);
            rect_fast(bx - 3, 146, 10, 4, COL_YELLOW);
            plot(bx + 1, 143, COL_RED);
            plot(bx + 2, 143, COL_RED);
        }
    } else {                        /* nebulosa em faixas */
        for (i = 0; i < 6; i++) {
            rect_fast(6 + i * 9, 96 + i * 7, 34, 3,
                      (i & 1) ? COL_RED : COL_GREEN);
            rect_fast(70 - i * 6, 30 + i * 6, 28, 2, COL_GREEN);
        }
    }
}
static void draw_scene(void)
{
    int i;
    unsigned int s = 0xACE1U;
    rect_fast(0, 0, 128, 192, COL_BLUE);
    for (i = 0; i < 44; i++) {      /* estrelas deterministicas */
        int x, y;
        s = s * 25173U + 13849U;
        x = (int)((s >> 8) & 127);
        s = s * 25173U + 13849U;
        y = HUD_H + 2 + (int)((s >> 8) % 150);
        plot(x, y, (i & 3) == 0 ? COL_YELLOW : COL_GREEN);
    }
    draw_sector_bg();
    rect_fast(0, GROUND_Y, 128, 6, COL_GREEN);
    rect_fast(0, GROUND_Y, 128, 1, COL_YELLOW);
    draw_domes();
    hud_score = hud_wave = hud_base = hud_lives = hud_bar = -1;
    draw_hud(1);
}

static void draw_banner(const char *line1, const char *line2)
{
    rect_fast(14, 78, 100, 36, COL_GREEN);
    rect_fast(16, 80, 96, 32, COL_BLUE);
    draw_text_c(86, line1, COL_YELLOW, 2);
    if (line2)
        draw_text_c(102, line2, COL_GREEN, 1);
}

/* ---------------- desenho das entidades (save-under) ------------ */
static const unsigned char *enemy_sprite(int i)
{
    static const unsigned char *frame1[5] = {
        spr_scout1, spr_fighter1, spr_commander1,
        spr_elite1, spr_weaver1
    };
    static const unsigned char *frame2[5] = {
        spr_scout2, spr_fighter2, spr_commander2,
        spr_elite2, spr_weaver2
    };
    if (en_state[i] == EN_BOOM)
        return spr_boom;
    if (en_kami[i] && en_state[i] == EN_DIVE && (game_frame & 2))
        return spr_commander1;
    if (en_type[i] == 3 && en_hp[i] <= 1 && (game_frame & 2))
        return spr_commander2;      /* elite avariado pisca */
    return (game_frame & 16) ? frame2[en_type[i]]
                            : frame1[en_type[i]];
}
static void draw_boss(void)
{
    int i;
    if (!boss_on)
        return;
    rect_fast(boss_x + 6, boss_y, 32, 4, COL_RED);
    rect_fast(boss_x + 2, boss_y + 4, 40, 6, COL_RED);
    rect_fast(boss_x, boss_y + 10, 44, 3, COL_YELLOW);
    rect_fast(boss_x + 16, boss_y + 2, 12, 6, COL_YELLOW);
    rect_fast(boss_x + 20, boss_y + 4, 4, 3, COL_GREEN);
    for (i = 0; i < 5; i++)
        rect_fast(boss_x + 4 + i * 8, boss_y + 11, 4, 2,
                  ((game_frame >> 3) + i) & 1 ? COL_GREEN
                                              : COL_RED);
    rect_fast(boss_x + 18, boss_y + 13, 8, 3, COL_GREEN);
    /* barra de vida da nave-mae */
    rect_fast(24, HUD_H + 1, 80, 3, COL_RED);
    if (boss_hp > 0)
        rect_fast(24, HUD_H + 1, boss_hp * 80 / 40, 3, COL_GREEN);
}
static void draw_powerup(void)
{
    static const unsigned char col[5] = {
        COL_YELLOW, COL_GREEN, COL_GREEN, COL_RED, COL_RED
    };
    static const char *lbl[5] = { "3", "E", "+", "R", "B" };
    if (!pu_on)
        return;
    rect_fast(pu_x, pu_y, 8, 8, col[pu_type]);
    rect_fast(pu_x + 1, pu_y + 1, 6, 6, COL_BLUE);
    draw_text(pu_x + 3, pu_y + 2, lbl[pu_type], col[pu_type], 1);
}

static void draw_entities(void)
{
    int i;
    for (i = 0; i < MAXPB; i++)
        if (pb_on[i]) {
            rect_fast(pb_x[i], pb_y[i], 2, 6, COL_YELLOW);
        }
    for (i = 0; i < MAXEB; i++)
        if (eb_on[i]) {
            rect_fast(eb_x[i], eb_y[i], 2, 5, COL_RED);
        }
    for (i = 0; i < MAXE; i++)
        if (en_state[i] != EN_DEAD && !save_on[SLOT_EN + i]) {
            save_under(SLOT_EN + i, en_x[i], en_y[i], 8);
            blit_sprite(en_x[i], en_y[i], 3, 8, enemy_sprite(i), 0);
        }
    draw_boss();
    draw_powerup();
    if (particles_on) {
        int k;
        for (k = 0; k < MAXPART; k++)
            if (part_life[k])
                plot(part_x[k], part_y[k], part_col[k]);
    }
    drawn_sway = (signed char)sway();
    drawn_bob = (signed char)bob();
    if (game_state == ST_DEATH) {
        save_under(SLOT_SHIP, ship_x, ship_y, 8);
        blit_sprite(ship_x, ship_y, 3, 8, spr_boom, 0);
    } else if (invuln <= 0 || (game_frame & 2)) {
        save_under(SLOT_SHIP, ship_x, ship_y, 8);
        blit_sprite(ship_x, ship_y, 3, 8,
                    (game_frame & 16) ? spr_ship2 : spr_ship1, 0);
        if (shield_timer > 0) {
            rect_fast(ship_x - 2, ship_y - 2, 16, 1, COL_GREEN);
            rect_fast(ship_x - 2, ship_y + 9, 16, 1, COL_GREEN);
            rect_fast(ship_x - 2, ship_y - 2, 1, 12, COL_GREEN);
            rect_fast(ship_x + 13, ship_y - 2, 1, 12, COL_GREEN);
        }
    }
}

/* ---------------- onda / formacao ------------------------------- */
static const char *formation_name(int f)
{
    static const char *names[6] = {
        "FORMACAO GRADE", "FORMACAO V", "FORMACAO ARCO",
        "FORMACAO COLUNAS", "FORMACAO DIAMANTE", "FORMACAO ESCADA"
    };
    return names[f % 6];
}
static void setup_wave(void)
{
    int r, c, i = 0;
    static const signed char arc[7] = {9,4,1,0,1,4,9};
    formation = (wave - 1) % 6;
    sector = (wave - 1) / 2;
    boss_on = 0;
    boss_hp = 0;
    pu_on = 0;
    for (i = 0; i < MAXPART; i++) part_life[i] = 0;
    particles_on = 0;
    if (wave % 5 == 0) {            /* onda da nave-mae */
        boss_on = 1;
        boss_hp = 24 + wave * 2;
        if (boss_hp > 40) boss_hp = 40;
        boss_x = 42;
        boss_y = 20;
        boss_vx = 1;
        boss_timer = 50;
        boss_spawn_timer = 240;
        sfx_start(8);
    }
    i = 0;
    for (r = 0; r < 4; r++)
        for (c = 0; c < 7; c++, i++) {
            int x, y, type;
            if (boss_on && r >= 2) {    /* so 14 escoltas */
                en_state[i] = EN_DEAD;
                en_type[i] = 0;
                en_hp[i] = 0;
                en_kami[i] = 0;
                continue;
            }
            x = 9 + c * 15;
            y = 26 + r * 13;
            if (formation == 1)         /* V */
                y = 22 + (c < 3 ? 3 - c : c - 3) * 6 + r * 11;
            else if (formation == 2)    /* arco */
                y = 22 + arc[c] + r * 12;
            else if (formation == 3) {  /* colunas */
                x += (r & 1) ? 4 : 0;
                y = 24 + r * 14;
            } else if (formation == 4) { /* diamante */
                int sp = (r == 0 || r == 3) ? 11 : 15;
                x = 58 + (c - 3) * sp;
                y = 24 + r * 13;
            } else if (formation == 5)  /* escada */
                y = 18 + c * 3 + r * 12;
            if (boss_on)
                y = 52 + r * 14;
            if (r == 0)
                type = (c & 1) ? 3 : 2;         /* elite/comandante */
            else if (r == 1)
                type = (c % 3 == 0) ? 3 : 1;    /* elite/cacador */
            else if (r == 2)
                type = (wave >= 2 && (c & 1)) ? 4 : 1; /* tecelao */
            else
                type = (wave >= 3 && c % 3 == 1) ? 4 : 0;
            en_state[i] = EN_FORM;
            en_type[i] = (unsigned char)type;
            en_hp[i] = type == 3 ? 2 : 1;
            en_slot_x[i] = (signed char)x;
            en_slot_y[i] = (unsigned char)y;
            en_x[i] = (signed char)x;
            en_y[i] = (unsigned char)y;
            en_kami[i] = 0;
            en_vx[i] = 0;
            en_vy[i] = 0;
            en_timer[i] = 0;
        }
    for (i = 0; i < MAXPB; i++) pb_on[i] = 0;
    for (i = 0; i < MAXEB; i++) eb_on[i] = 0;
    dive_timer = 75;
    form_fire_timer = 90;
    fire_cool = 0;
}

static void recount(void)
{
    int i;
    enemies_alive = 0;
    divers_count = 0;
    for (i = 0; i < MAXE; i++) {
        if (en_state[i] == EN_FORM || en_state[i] == EN_DIVE ||
            en_state[i] == EN_RETURN)
            enemies_alive++;
        if (en_state[i] == EN_DIVE)
            divers_count++;
    }
    base_hp_total = dome_hp[0] + dome_hp[1] + dome_hp[2] + dome_hp[3];
}

static int dome_at(int cx)
{
    int d;
    for (d = 0; d < 4; d++)
        if (cx >= dome_x[d] - 2 && cx < dome_x[d] + 26)
            return d;
    return -1;
}

static void damage_dome(int d, int dmg)
{
    if (d < 0 || dome_hp[d] <= 0)
        return;
    dome_hp[d] -= dmg;
    if (dome_hp[d] < 0)
        dome_hp[d] = 0;
    draw_domes();
    sfx_start(4);
}

static void spawn_particles(int x, int y, unsigned char col)
{
    int i, n = 0;
    for (i = 0; i < MAXPART && n < 10; i++)
        if (!part_life[i]) {
            part_life[i] = 14 + rnd(14);
            part_x[i] = (signed char)(x + rnd(9) - 4);
            part_y[i] = (signed char)(y + rnd(7) - 3);
            part_vx[i] = (signed char)(rnd(5) - 2);
            part_vy[i] = (signed char)(rnd(5) - 2);
            part_col[i] = (n & 1) ? COL_YELLOW : col;
            n++;
        }
    particles_on = 1;
}
static void maybe_drop_powerup(int x, int y)
{
    if (pu_on || rnd(100) >= 20)
        return;
    pu_on = 1;
    pu_type = rnd(5);
    pu_x = x;
    pu_y = y;
}
static void enemy_boom(int i)
{
    restore_under(SLOT_EN + i);
    en_state[i] = EN_BOOM;
    en_timer[i] = 16;
    en_kami[i] = 0;
    spawn_particles(en_x[i] + 6, en_y[i] + 4, COL_RED);
}

static int enemy_points(int i)
{
    static const unsigned char pts[5] = {30, 40, 60, 80, 50};
    int base = pts[en_type[i]];
    if (en_state[i] == EN_DIVE || en_state[i] == EN_RETURN)
        return base * 2;
    return base;
}

static void fire_enemy_bullet(int x, int y, int vx, int vy)
{
    int i;
    for (i = 0; i < MAXEB; i++)
        if (!eb_on[i]) {
            eb_on[i] = 1;
            eb_x[i] = x;
            eb_y[i] = y;
            eb_vx[i] = vx;
            eb_vy[i] = vy;
            enemy_shots_fired++;
            return;
        }
}

static void start_dive(int i)
{
    int kami_pct = 14 + wave * 4 + difficulty * 6;
    if (kami_pct > 45)
        kami_pct = 45;
    restore_under(SLOT_EN + i);
    en_state[i] = EN_DIVE;
    en_kami[i] = rnd(100) < kami_pct ? 1 : 0;
    en_vx[i] = en_x[i] < 58 ? 1 : -1;
    en_vy[i] = 1;
    en_timer[i] = 18 + rnd(24);
    en_pull_y[i] = 124 + rnd(26);
    if (en_kami[i]) {
        int d = rnd(4);
        int tries = 0;
        while (dome_hp[d] <= 0 && tries < 4) {
            d = (d + 1) % 4;
            tries++;
        }
        en_target_x[i] = dome_x[d] + 12;
    } else {
        en_target_x[i] = ship_x + 6;
    }
    dives_count++;
    sfx_start(3);
}

static int pick_form(void)
{
    int i, tries;
    for (tries = 0; tries < 16; tries++) {
        i = rnd(MAXE);
        if (en_state[i] == EN_FORM)
            return i;
    }
    return -1;
}

static void schedule_dives(void)
{
    int max_divers = 2 + wave / 2;
    int interval = 125 - wave * 11 - difficulty * 14;
    int pick;
    if (max_divers > 6)
        max_divers = 6;
    if (enemies_alive <= 7)
        max_divers = 6;
    if (interval < 42)
        interval = 42;
    if (enemies_alive <= 6 && interval > 36)
        interval = 36;
    if (dive_timer > 0) {
        dive_timer--;
        if (dive_timer > 0)
            return;
    }
    dive_timer = (unsigned char)interval;
    if (divers_count >= max_divers)
        return;
    pick = pick_form();
    if (pick >= 0)
        start_dive(pick);
}

static void formation_fire(void)
{
    int pick;
    int interval = 105 - wave * 8 - difficulty * 12;
    if (interval < 48)
        interval = 48;
    if (form_fire_timer > 0) {
        form_fire_timer--;
        if (form_fire_timer > 0)
            return;
    }
    form_fire_timer = (unsigned char)interval;
    pick = pick_form();
    if (pick >= 0)
        fire_enemy_bullet(en_x[pick] + 5, en_y[pick] + 8, 0,
                          wave >= 4 ? 3 : 2);
}

/* ---------------- passo de jogo (1/30 s) ------------------------ */
static void ship_hit(void)
{
    if (invuln > 0 || game_state != ST_PLAY)
        return;
    if (shield_timer > 0) {
        shield_timer = 0;
        invuln = 60;
        spawn_particles(ship_x + 6, ship_y + 4, COL_GREEN);
        sfx_start(7);
        return;
    }
    game_state = ST_DEATH;
    state_timer = 48;
    sfx_start(4);
}

static void update_enemies(void)
{
    int i;
    for (i = 0; i < MAXE; i++) {
        int cx;
        if (en_state[i] == EN_DEAD)
            continue;
        if (en_state[i] == EN_BOOM) {
            if (--en_timer[i] <= 0)
                en_state[i] = EN_DEAD;
            continue;
        }
        if (en_state[i] == EN_FORM) {
            en_x[i] = en_slot_x[i] + sway();
            en_y[i] = en_slot_y[i] + ((game_frame >> 4) & 1);
            continue;
        }
        if (en_state[i] == EN_RETURN) {
            int tx = en_slot_x[i] + sway();
            int ty = en_slot_y[i];
            if (en_x[i] < tx - 1) en_x[i] += 2;
            else if (en_x[i] > tx + 1) en_x[i] -= 2;
            else en_x[i] = tx;
            if (en_y[i] < ty - 1) en_y[i] += 2;
            else if (en_y[i] > ty + 1) en_y[i] -= 2;
            else en_y[i] = ty;
            if (en_x[i] == tx && en_y[i] == ty)
                en_state[i] = EN_FORM;
            continue;
        }
        /* EN_DIVE: mergulho curvo mirado */
        if ((game_frame & 1) == 0) {
            cx = en_x[i] + 6;
            if (cx < en_target_x[i] - 4 && en_vx[i] < 2)
                en_vx[i]++;
            else if (cx > en_target_x[i] + 4 && en_vx[i] > -2)
                en_vx[i]--;
        }
        if (en_type[i] == 4)    /* tecelao: mergulho em S */
            en_vx[i] = sway_tab[(game_frame >> 1) & 31] / 3;
        en_vy[i] = en_y[i] < (en_kami[i] ? 52 : 66) ? 1 :
                   en_y[i] < (en_kami[i] ? 96 : 112) ? 2 : 3;
        en_x[i] += en_vx[i];
        en_y[i] += en_vy[i];
        if (en_x[i] < 0) { en_x[i] = 0; en_vx[i] = 1; }
        if (en_x[i] > 116) { en_x[i] = 116; en_vx[i] = -1; }
        if (--en_timer[i] <= 0 && en_y[i] < 148) {
            int vx = 0;
            cx = en_x[i] + 6;
            if (ship_x + 6 < cx - 14) vx = -1;
            else if (ship_x + 6 > cx + 14) vx = 1;
            fire_enemy_bullet(cx - 1, en_y[i] + 8, vx,
                              wave >= 3 ? 3 : 2);
            if (!en_kami[i])
                en_target_x[i] = ship_x + 6;
            en_timer[i] = 58 + rnd(42) - wave * 3;
            if (en_timer[i] < 34)
                en_timer[i] = 34;
        }
        /* colisao com a nave */
        if (game_state == ST_PLAY &&
            en_x[i] + 10 > ship_x && en_x[i] + 2 < ship_x + 12 &&
            en_y[i] + 7 > ship_y && en_y[i] < ship_y + 8) {
            enemy_boom(i);
            sfx_start(2);
            ship_hit();
            continue;
        }
        if (!en_kami[i] && en_y[i] >= en_pull_y[i]) {
            en_state[i] = EN_RETURN;    /* puxa para cima e volta */
            continue;
        }
        if (en_y[i] >= DOME_Y - 8) {    /* kamikaze bate na base */
            int d = dome_at(en_x[i] + 6);
            en_y[i] = DOME_Y - 8;
            enemy_boom(i);
            if (d >= 0 && dome_hp[d] > 0)
                damage_dome(d, 2);
            else
                sfx_start(2);
            continue;
        }
    }
}

static void update_boss(void)
{
    int i;
    if (!boss_on)
        return;
    boss_x += boss_vx;
    if (boss_x < 6) { boss_x = 6; boss_vx = 1; }
    if (boss_x > 78) { boss_x = 78; boss_vx = -1; }
    boss_y = 20 + ((game_frame >> 4) & 3);
    if (--boss_timer <= 0) {        /* leque de 3 tiros */
        boss_timer = 64 - difficulty * 10;
        if (boss_timer < 34) boss_timer = 34;
        fire_enemy_bullet(boss_x + 21, boss_y + 16, -1, 2);
        fire_enemy_bullet(boss_x + 21, boss_y + 16, 0, 3);
        fire_enemy_bullet(boss_x + 21, boss_y + 16, 1, 2);
    }
    if (--boss_spawn_timer <= 0) {  /* relanca escolta morta */
        boss_spawn_timer = 300;
        for (i = 0; i < 14; i++)
            if (en_state[i] == EN_DEAD) {
                en_state[i] = EN_DIVE;
                en_x[i] = (signed char)(boss_x + 16);
                en_y[i] = (unsigned char)(boss_y + 16);
                en_vx[i] = 0;
                en_vy[i] = 2;
                en_hp[i] = 1;
                en_kami[i] = 0;
                en_timer[i] = 40;
                en_pull_y[i] = 130;
                en_target_x[i] = ship_x + 6;
                dives_count++;
                break;
            }
    }
    if (game_state == ST_PLAY && invuln <= 0 &&
        ship_x + 10 > boss_x && ship_x + 2 < boss_x + 44 &&
        ship_y < boss_y + 16 && ship_y + 8 > boss_y)
        ship_hit();
}
static void update_particles(void)
{
    int i;
    if (!particles_on)
        return;
    particles_on = 0;
    for (i = 0; i < MAXPART; i++)
        if (part_life[i]) {
            particles_on = 1;
            part_life[i]--;
            part_x[i] += part_vx[i];
            part_y[i] += part_vy[i];
            if (part_x[i] < 0 || part_x[i] > 127 ||
                part_y[i] < HUD_H || part_y[i] > 190)
                part_life[i] = 0;
        }
}
static void apply_powerup(void)
{
    int i, weakest;
    sfx_start(7);
    add_score(50);
    if (pu_type == 0) {             /* tiro triplo */
        triple_timer = 600;
    } else if (pu_type == 1) {      /* escudo */
        shield_timer = 900;
    } else if (pu_type == 2) {      /* reparo da cupula fraca */
        weakest = -1;
        for (i = 0; i < 4; i++)
            if (dome_hp[i] > 0 && dome_hp[i] < 5 &&
                (weakest < 0 || dome_hp[i] < dome_hp[weakest]))
                weakest = i;
        if (weakest >= 0) {
            dome_hp[weakest]++;
            draw_domes();
        } else
            add_score(200);
    } else if (pu_type == 3) {      /* tiro rapido */
        rapid_timer = 600;
    } else {                        /* bomba: derruba mergulhadores */
        for (i = 0; i < MAXE; i++)
            if (en_state[i] == EN_DIVE) {
                add_score(enemy_points(i));
                kills++;
                enemy_boom(i);
            }
        spawn_particles(64, 90, COL_YELLOW);
        sfx_start(2);
    }
    pu_on = 0;
}
static void update_powerup(void)
{
    if (!pu_on)
        return;
    if ((game_frame & 1) == 0)
        pu_y++;
    if (pu_y > GROUND_Y - 8) {
        pu_on = 0;
        return;
    }
    if (game_state == ST_PLAY &&
        pu_x + 8 > ship_x && pu_x < ship_x + 12 &&
        pu_y + 8 > ship_y && pu_y < ship_y + 8)
        apply_powerup();
}
static void update_bullets(void)
{
    int i, j;
    for (i = 0; i < MAXPB; i++) {
        if (!pb_on[i])
            continue;
        pb_y[i] -= 4;
        pb_x[i] += pb_vx[i];
        if (pb_x[i] < 1 || pb_x[i] > 125) {
            pb_on[i] = 0;
            continue;
        }
        if (boss_on && pb_x[i] + 2 > boss_x &&
            pb_x[i] < boss_x + 44 && pb_y[i] < boss_y + 16 &&
            pb_y[i] + 6 > boss_y) {
            pb_on[i] = 0;
            boss_hp--;
            spawn_particles(pb_x[i], pb_y[i], COL_YELLOW);
            if (boss_hp <= 0) {
                boss_on = 0;
                add_score(1000);
                kills++;
                spawn_particles(boss_x + 22, boss_y + 8, COL_RED);
                spawn_particles(boss_x + 10, boss_y + 8, COL_YELLOW);
                maybe_drop_powerup(boss_x + 18, boss_y + 16);
                sfx_start(2);
                rect_fast(24, HUD_H + 1, 80, 3, COL_BLUE);
            } else
                sfx_start(1);
            continue;
        }
        if (pb_y[i] < HUD_H + 2) {
            pb_on[i] = 0;
            continue;
        }
        for (j = 0; j < MAXE; j++) {
            if (en_state[j] == EN_DEAD || en_state[j] == EN_BOOM)
                continue;
            if (pb_x[i] + 2 > en_x[j] && pb_x[i] < en_x[j] + 12 &&
                pb_y[i] < en_y[j] + 8 && pb_y[i] + 6 > en_y[j]) {
                pb_on[i] = 0;
                if (en_hp[j] > 1) {     /* elite blindado */
                    en_hp[j]--;
                    spawn_particles(en_x[j] + 6, en_y[j] + 4,
                                    COL_YELLOW);
                    sfx_start(4);
                } else {
                    add_score(enemy_points(j));
                    kills++;
                    maybe_drop_powerup(en_x[j] + 2, en_y[j] + 8);
                    enemy_boom(j);
                    sfx_start(2);
                }
                break;
            }
        }
    }
    for (i = 0; i < MAXEB; i++) {
        int d;
        if (!eb_on[i])
            continue;
        eb_x[i] += eb_vx[i];
        eb_y[i] += eb_vy[i];
        if (eb_x[i] < 0 || eb_x[i] > 126 || eb_y[i] >= GROUND_Y) {
            eb_on[i] = 0;
            continue;
        }
        if (game_state == ST_PLAY && invuln <= 0 &&
            eb_x[i] + 2 > ship_x + 2 && eb_x[i] < ship_x + 10 &&
            eb_y[i] + 5 > ship_y && eb_y[i] < ship_y + 8) {
            eb_on[i] = 0;
            ship_hit();
            continue;
        }
        if (eb_y[i] + 5 >= DOME_Y) {
            d = dome_at(eb_x[i] + 1);
            if (d >= 0 && dome_hp[d] > 0) {
                eb_on[i] = 0;
                damage_dome(d, 1);
            }
        }
    }
}

static void update_ship(int input)
{
    int i;
    if (input & MOVE_LEFT) ship_x -= 2;
    if (input & MOVE_RIGHT) ship_x += 2;
    if (input & MOVE_UP) ship_y -= 2;
    if (input & MOVE_DOWN) ship_y += 2;
    if (ship_x < 2) ship_x = 2;
    if (ship_x > 114) ship_x = 114;
    if (ship_y < SHIP_MIN_Y) ship_y = SHIP_MIN_Y;
    if (ship_y > SHIP_MAX_Y) ship_y = SHIP_MAX_Y;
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
static signed char banner_kind; /*0 nenhum 1 prepare 2 salva 3 caiu*/
static signed char finished;

static void tick_booms(void)
{
    int i;
    for (i = 0; i < MAXE; i++)
        if (en_state[i] == EN_BOOM && --en_timer[i] <= 0)
            en_state[i] = EN_DEAD;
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
        schedule_dives();
        formation_fire();
        update_boss();
        update_enemies();
        update_bullets();
        recount();
        if (invuln > 0)
            invuln--;
        if (game_state == ST_PLAY && base_hp_total <= 0) {
            base_destroyed = 1;
            sfx_start(4);
            to_state(ST_OVER, 80, 3);
        } else if (game_state == ST_PLAY && enemies_alive <= 0 &&
                   !boss_on) {
            add_score(base_hp_total * 50 + wave * 100);
            sfx_start(5);
            to_state(ST_CLEAR, 80, 2);
        }
        return;
    }
    if (game_state == ST_DEATH) {
        tick_booms();
        if (base_hp_total <= 0) {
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
                ship_y = 156;
                invuln = 90;
                for (i = 0; i < MAXPB; i++) pb_on[i] = 0;
                for (i = 0; i < MAXEB; i++) eb_on[i] = 0;
                for (i = 0; i < MAXE; i++)
                    if (en_state[i] == EN_DIVE) {
                        en_state[i] = EN_RETURN;
                        en_kami[i] = 0;
                    }
                recount();
                to_state(ST_PLAY, 0, 0);
            }
        }
        return;
    }
    if (game_state == ST_CLEAR) {
        tick_booms();
        if (--state_timer <= 0) {
            wave++;
            for (i = 0; i < 4; i++)
                if (dome_hp[i] > 0 && dome_hp[i] < 5)
                    dome_hp[i]++;   /* reparo parcial entre ondas */
            setup_wave();
            invuln = 60;
            recount();
            to_state(ST_PREPARE, 60, 1);
        }
        return;
    }
    /* ST_OVER */
    tick_booms();
    if (--state_timer <= 0)
        finished = 1;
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
    dives_count = 0;
    enemy_shots_fired = 0;
    base_destroyed = 0;
    next_extra = 8000;
    shield_timer = 0;
    triple_timer = 0;
    rapid_timer = 0;
    power_timer = 0;
    music_on = 1;
    music_step = 0;
    ship_x = 58;
    ship_y = 156;
    invuln = 0;
    rng_state = (ticks * 40503U) ^ 0x9E37U;
    if (rng_state == 0)
        rng_state = 0xACE1U;
    for (i = 0; i < 4; i++)
        dome_hp[i] = 5;
    for (i = 0; i < NSAVE; i++) save_on[i] = 0;
    drawn_sway = 99;
    drawn_bob = 99;
    setup_wave();
    recount();
    mirror_score();
    game_state = ST_PREPARE;
    state_timer = 60;
    banner_kind = 1;
    need_redraw = 0;
    finished = 0;
    draw_scene();
    draw_banner("ONDA 1", "DEFENDA AS 4 CUPULAS");
    draw_entities();
    while (!finished) {
        int input, dt, step;
        unsigned int now = ticks;
        dt = 0;
        while ((int)(now - last_ticks) >= 12) {
            last_ticks += 12;
            dt++;
        }
        if (dt > 0)
            last_ticks = now;
        if (dt < 1) dt = 1;
        if (dt > 3) dt = 3;
        input = read_input();
        erase_entities(0);
        for (step = 0; step < dt && !finished; step++)
            step_game(input);
        if (need_redraw) {
            need_redraw = 0;
            erase_entities(1);
            draw_scene();
            if (banner_kind == 1) {
                static char line1[16];
                int k = 0;
                const char *pre = boss_on ? "NAVE-MAE! ONDA "
                                          : "ONDA ";
                while (pre[k]) { line1[k] = pre[k]; k++; }
                if (wave >= 10)
                    line1[k++] = (char)('0' + wave / 10);
                line1[k++] = (char)('0' + wave % 10);
                line1[k] = 0;
                draw_banner(line1, boss_on ? sector_name(sector)
                                           : formation_name(formation));
            } else if (banner_kind == 2) {
                draw_banner("BASE SALVA!", sector_name(sector));
            } else if (banner_kind == 3) {
                draw_banner("BASE CAIU!", "CUPULAS CAIRAM");
            }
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
static void draw_title_enemies(void)
{
    static const unsigned char *spr[5] = {
        spr_commander1, spr_elite1, spr_weaver1,
        spr_fighter1, spr_scout1
    };
    static const char *txt[5] = {
        "60 COMANDANTE", "80 ELITE X2", "50 TECELAO",
        "40 CACADOR", "30 BATEDOR"
    };
    static const unsigned char col[5] = {
        COL_RED, COL_YELLOW, COL_GREEN, COL_YELLOW, COL_GREEN
    };
    static const char *dif[3] = {
        "DIFICULDADE: FACIL", "DIFICULDADE: NORMAL",
        "DIFICULDADE: DIFICIL"
    };
    int i;
    rect_fast(18, 58, 96, 62, COL_BLUE);
    for (i = 0; i < 5; i++) {
        blit_sprite(22, 60 + i * 11, 3, 8, spr[i], 0);
        draw_text(40, 62 + i * 11, txt[i], col[i], 1);
    }
    draw_text_c(122, dif[difficulty], COL_YELLOW, 1);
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
    ship_y = 156;
    invuln = 0;
    game_state = ST_PREPARE;
    for (i = 0; i < 4; i++)
        dome_hp[i] = 5;
    music_on = 1;
    for (i = 0; i < NSAVE; i++) save_on[i] = 0;
    drawn_sway = 99;
    drawn_bob = 99;
    setup_wave();
    recount();
    draw_scene();
    draw_text_c(18, "SPACE", COL_YELLOW, 3);
    draw_text_c(36, "ENEMY", COL_RED, 3);
    draw_text_c(52, "PL48 - DEFENDA AS 4 CUPULAS", COL_GREEN, 1);
    draw_title_enemies();
    draw_text_c(132, "O P DIFICULDADE NO TITULO", COL_GREEN, 1);
    draw_text_c(140, "MARCELO COELHO SILVA", COL_YELLOW, 1);
    blit_sprite(ship_x, ship_y, 3, 8, spr_ship1, 0);
    for (;;) {
        input = read_input();
        if ((input & MOVE_FIRE) && !(prev & MOVE_FIRE)) {
            control_joystick_mode = input_fire_joy && !input_fire_key;
            return;
        }
        if ((input & MOVE_LEFT) && !(prev & MOVE_LEFT)) {
            difficulty = difficulty > 0 ? difficulty - 1 : 2;
            draw_title_enemies();
        }
        if ((input & MOVE_RIGHT) && !(prev & MOVE_RIGHT)) {
            difficulty = difficulty < 2 ? difficulty + 1 : 0;
            draw_title_enemies();
        }
        prev = input;
        frame_wait();
        game_frame++; game_frame_fwd = game_frame;
        music_tick();
        if ((game_frame & 15) == 0) {
            rect_fast(8, 167, 112, 7, COL_BLUE);
            if ((game_frame >> 4) & 1)
                draw_text_c(168, "M TECLADO - FOGO JOYSTICK",
                            COL_YELLOW, 1);
        }
    }
}

static void game_over_screen(int base_fell)
{
    int input, prev = 0xFFFF;
    rect_fast(14, 52, 100, 84, COL_GREEN);
    rect_fast(16, 54, 96, 80, COL_BLUE);
    if (base_fell) {
        draw_text_c(64, "BASE CAIU!", COL_RED, 2);
        draw_text_c(62, "BASE CAIU!", COL_YELLOW, 2);
    } else {
        draw_text_c(64, "FIM DE JOGO", COL_RED, 2);
        draw_text_c(62, "FIM DE JOGO", COL_YELLOW, 2);
    }
    {
        static const char *lbl[4] = {
            "PONTOS", "ONDA", "ABATES", "RECORDE"
        };
        unsigned int val[4];
        int i;
        val[0] = score;
        val[1] = (unsigned int)wave;
        val[2] = (unsigned int)kills;
        val[3] = hi_score;
        for (i = 0; i < 4; i++) {
            draw_text(30, 86 + i * 10, lbl[i], COL_GREEN, 1);
            draw_num(62, 86 + i * 10, val[i], i == 1 ? 2 : 5,
                     COL_YELLOW);
        }
    }
    if (score >= hi_score && score > 0)
        draw_text_c(126, "NOVO RECORDE!", COL_RED, 1);
    draw_text_c(124, "FOGO VOLTA", COL_GREEN, 1);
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
    int base_fell;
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
        base_fell = play_game();
        if (score > hi_score)
            hi_score = score;
        mirror_score();
        game_over_screen(base_fell);
    }
    return 0;
}
