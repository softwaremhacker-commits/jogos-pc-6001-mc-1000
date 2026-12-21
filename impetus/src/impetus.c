/*
 * IMPETUS MC-1000 - conversao homebrew para o CCE MC-1000
 * ----------------------------------------------------------------
 * EXIGE ROM B + expansao PL48 (48 KB de RAM). NAO roda na maquina
 * base de 16 KB nem so com a ROM A: o binario passa de 16 KB de
 * proposito (8 areas com terreno proprio, fortaleza, 5 tipos
 * aereos e 6 de solo). Conjunto "PC 6001 - PL48 + MC 1000",
 * pedido de Marcelo Coelho Silva em 2026-12-18.
 *
 * Recriacao ORIGINAL, escrita do zero em C (z88dk, +mc1000), do
 * Impetus homebrew de Inufuto para o NEC PC-6001 (32 KB): tiro
 * vertical de rolagem continua no molde classico de duas armas
 * -- tiro para frente contra alvos aereos e bomba com mira a
 * frente da nave contra instalacoes de solo. Nenhuma ROM foi
 * baixada e nenhum codigo, desenho ou som do original foi
 * copiado: areas, sprites, sons e regras de detalhe sao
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
 * joystick 1), desenho incremental com save-under; o terreno
 * rola por copia de linhas da VRAM e faixa nova desenhada no
 * topo, alvos de solo fazem parte do terreno e rolam com ele.
 * Video CG6 128x192, porta 0x80=0x98, CSS=0 (verde/amarelo/azul/
 * vermelho): verde e o campo, azul o rio/mar, amarelo estrada/
 * areia/tiros, vermelho perigo/instalacoes. CSS=1 tiraria o
 * verde do campo e o azul do rio.
 */
#include <stdint.h>
#include <arch/z80.h>
#define MOVE_RIGHT 1
#define MOVE_LEFT  2
#define MOVE_DOWN  4
#define MOVE_UP    8
#define MOVE_FIRE  16
#define MOVE_BOMB  32
#define COL_GREEN   0
#define COL_YELLOW  1
#define COL_BLUE    2
#define COL_RED     3
#define HUD_H       14
#define MAXE        8
#define MAXG        10
#define MAXPB       4
#define MAXEB       8
#define NSAVE       34
#define SLOT_SHIP   0
#define SLOT_RET    1
#define SLOT_EN     2
#define SLOT_PB     10
#define SLOT_EB     14
#define SLOT_BOMB   22
#define SLOT_PU     23
#define SLOT_GT     24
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
    int r, col, gi;
    const struct glyph *g;
    for (; *s; s++) {
        for (gi = 0; font[gi].ch; gi++)
            if (font[gi].ch == *s) break;
        g = &font[gi];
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
/* sprites originais 12x8 (mascara+dados intercalados) */
static const unsigned char spr_ship1[] = { 0x00,0x00,0x3C,0x3C,0x00,0x00,0x00,0x00,0x3C,0x3C,0x00,0x00,0x00,0x00,0xFF,0xD7,0x00,0x00,0x00,0x00,0xFF,0x55,0x00,0x00,0x3C,0x14,0xFF,0x7D,0x3C,0x14,0xFF,0x55,0xFF,0x55,0xFF,0x55,0xCC,0x44,0xFF,0x55,0x33,0x11,0x00,0x00,0xC3,0xC3,0x00,0x00 };
static const unsigned char spr_ship2[] = { 0x00,0x00,0x3C,0x3C,0x00,0x00,0x00,0x00,0x3C,0x3C,0x00,0x00,0x00,0x00,0xFF,0xD7,0x00,0x00,0x00,0x00,0xFF,0x55,0x00,0x00,0x3C,0x14,0xFF,0x7D,0x3C,0x14,0xFF,0x55,0xFF,0x55,0xFF,0x55,0x0C,0x04,0xFF,0x55,0x30,0x10,0x03,0x03,0x00,0x00,0xC0,0xC0 };
static const unsigned char spr_drone1[] = { 0xC0,0xC0,0x00,0x00,0x03,0x03,0xF0,0xF0,0x00,0x00,0x0F,0x0F,0x3F,0x3F,0x00,0x00,0xFC,0xFC,0x0F,0x0F,0xFF,0xFF,0xF0,0xF0,0x03,0x03,0xFF,0x55,0xC0,0xC0,0x00,0x00,0xFF,0xFF,0x00,0x00,0x03,0x03,0x00,0x00,0xC0,0xC0,0x0C,0x0C,0x00,0x00,0x30,0x30 };
static const unsigned char spr_drone2[] = { 0x00,0x00,0x00,0x00,0x00,0x00,0xF0,0xF0,0x00,0x00,0x0F,0x0F,0x3F,0x3F,0x00,0x00,0xFC,0xFC,0x0F,0x0F,0xFF,0xFF,0xF0,0xF0,0x03,0x03,0xFF,0x55,0xC0,0xC0,0x00,0x00,0xFF,0xFF,0x00,0x00,0x0C,0x0C,0x00,0x00,0x30,0x30,0x30,0x30,0x00,0x00,0x0C,0x0C };
static const unsigned char spr_weaver1[] = { 0x00,0x00,0xFF,0x55,0x00,0x00,0x03,0x01,0xFF,0x55,0xC0,0x40,0xF3,0x51,0xFF,0xFF,0xCF,0x45,0xFF,0x55,0xFF,0x55,0xFF,0x55,0x3C,0x14,0xFF,0x55,0x3C,0x14,0x00,0x00,0xC3,0x41,0x00,0x00,0x03,0x01,0x00,0x00,0xC0,0x40,0x0C,0x04,0x00,0x00,0x30,0x10 };
static const unsigned char spr_weaver2[] = { 0x00,0x00,0xFF,0x55,0x00,0x00,0x03,0x01,0xFF,0x55,0xC0,0x40,0x33,0x11,0xFF,0xFF,0xCC,0x44,0xFF,0x55,0xFF,0x55,0xFF,0x55,0xF0,0x50,0xFF,0x55,0x0F,0x05,0x00,0x00,0xC3,0x41,0x00,0x00,0x0C,0x04,0x00,0x00,0x30,0x10,0x30,0x10,0x00,0x00,0x0C,0x04 };
static const unsigned char spr_diver1[] = { 0x00,0x00,0x3C,0x3C,0x00,0x00,0x00,0x00,0xFF,0xFF,0x00,0x00,0x00,0x00,0xFF,0xD7,0x00,0x00,0x3C,0x3C,0xFF,0xFF,0x3C,0x3C,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0x30,0x30,0xFF,0xFF,0x0C,0x0C,0x00,0x00,0xC3,0xC3,0x00,0x00,0x03,0x03,0x00,0x00,0xC0,0xC0 };
static const unsigned char spr_diver2[] = { 0x00,0x00,0x3C,0x3C,0x00,0x00,0x00,0x00,0xFF,0xFF,0x00,0x00,0x00,0x00,0xFF,0xD7,0x00,0x00,0x0C,0x0C,0xFF,0xFF,0x30,0x30,0x3F,0x3F,0xFF,0xFF,0xFC,0xFC,0xF0,0xF0,0xFF,0xFF,0x0F,0x0F,0x00,0x00,0xC3,0xC3,0x00,0x00,0x0C,0x0C,0x00,0x00,0x30,0x30 };
static const unsigned char spr_carrier1[] = { 0x0F,0x00,0xFF,0x00,0xF0,0x00,0x3F,0x05,0xFF,0x55,0xFC,0x50,0xFF,0x1F,0xFF,0x55,0xFF,0xF4,0xFF,0x15,0xFF,0x55,0xFF,0x54,0x3F,0x00,0xFF,0x00,0xFC,0x00,0x0C,0x00,0xC3,0x00,0x30,0x00,0x30,0x00,0xC3,0x00,0x0C,0x00,0x00,0x00,0x00,0x00,0x00,0x00 };
static const unsigned char spr_carrier2[] = { 0x0F,0x00,0xFF,0x00,0xF0,0x00,0x3F,0x05,0xFF,0x55,0xFC,0x50,0xFF,0x1F,0xFF,0x55,0xFF,0xF4,0xFF,0x15,0xFF,0x55,0xFF,0x54,0x3F,0x00,0xFF,0x00,0xFC,0x00,0x30,0x00,0xC3,0x00,0x0C,0x00,0x0C,0x00,0xC3,0x00,0x30,0x00,0x00,0x00,0x00,0x00,0x00,0x00 };
static const unsigned char spr_gunship1[] = { 0x3F,0x3F,0x00,0x00,0xFC,0xFC,0xFF,0xFF,0xC3,0xC3,0xFF,0xFF,0xFF,0xD7,0xFF,0xFF,0xFF,0xD7,0x3F,0x3F,0xFF,0xD7,0xFC,0xFC,0x0F,0x0F,0xFF,0xFF,0xF0,0xF0,0x3C,0x3C,0xFF,0xFF,0x3C,0x3C,0xF0,0xF0,0xFF,0xD7,0x0F,0x0F,0x00,0x00,0xC3,0xC3,0x00,0x00 };
static const unsigned char spr_gunship2[] = { 0x3F,0x3F,0x00,0x00,0xFC,0xFC,0xFF,0xFF,0xC3,0xC3,0xFF,0xFF,0xFF,0xD7,0xFF,0xFF,0xFF,0xD7,0x3F,0x3F,0xFF,0xD7,0xFC,0xFC,0x0F,0x0F,0xFF,0xFF,0xF0,0xF0,0xF0,0xF0,0xFF,0xFF,0x0F,0x0F,0x30,0x30,0xFF,0xD7,0x0C,0x0C,0x03,0x03,0x00,0x00,0xC0,0xC0 };
static const unsigned char spr_boom[] = { 0xC3,0x41,0x00,0x00,0xC3,0x41,0x30,0x10,0xC3,0x41,0x0C,0x04,0x0C,0x04,0xFF,0x55,0x30,0x10,0xFF,0x57,0xFF,0xFF,0xFF,0xD5,0x0F,0x07,0xFF,0xD7,0xF0,0xD0,0x33,0x11,0xFF,0x55,0xCC,0x44,0xC3,0x41,0x3C,0x14,0xC3,0x41,0x03,0x01,0x00,0x00,0xC0,0x40 };
static const unsigned char spr_tank[] = { 0x00,0x00,0xFF,0xFF,0x00,0x00,0x03,0x03,0xFF,0xD7,0xC0,0xC0,0x0F,0x0F,0xFF,0xFF,0xF0,0xF0,0x3F,0x00,0xFF,0x00,0xFC,0x00,0xFF,0x00,0xFF,0x00,0xFF,0x00,0xCC,0x00,0xC3,0x00,0x33,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00 };
static const unsigned char spr_turret[] = { 0x00,0x00,0x3C,0x14,0x00,0x00,0x00,0x00,0xFF,0x55,0x00,0x00,0x03,0x01,0xFF,0xFF,0xC0,0x40,0x0F,0x0F,0xFF,0xFF,0xF0,0xF0,0x3F,0x3F,0xFF,0xFF,0xFC,0xFC,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xCC,0xCC,0xFF,0xFF,0x33,0x33,0x00,0x00,0x00,0x00,0x00,0x00 };
static const unsigned char spr_bunker[] = { 0x0F,0x05,0xFF,0x55,0xF0,0x50,0x3F,0x1F,0xFF,0xFF,0xFC,0xF4,0xFF,0x7F,0xFF,0x55,0xFF,0xFD,0xFF,0x7F,0xFF,0xFF,0xFF,0xFD,0xFF,0x7F,0xFF,0xFF,0xFF,0xFD,0xFF,0x55,0xFF,0x55,0xFF,0x55,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00 };
static const unsigned char spr_radar[] = { 0x00,0x00,0xFF,0x55,0x00,0x00,0x0F,0x05,0x00,0x00,0xF0,0x50,0x30,0x10,0xFF,0x7D,0x0C,0x04,0xC0,0x40,0x3C,0x14,0x03,0x01,0x30,0x10,0x3C,0x14,0x0C,0x04,0x0C,0x04,0x3C,0x14,0x30,0x10,0x00,0x00,0xFF,0x55,0x00,0x00,0x03,0x00,0xFF,0x00,0xC0,0x00 };
static const unsigned char spr_depot[] = { 0x3F,0x15,0xFF,0x55,0xFC,0x54,0xFF,0x7F,0xFF,0xFF,0xFF,0xFD,0xFF,0x77,0xFF,0x55,0xFF,0xDD,0xFF,0x7F,0xFF,0xFF,0xFF,0xFD,0x3F,0x15,0xFF,0x55,0xFC,0x54,0x0C,0x00,0x00,0x00,0x30,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00 };
static const unsigned char spr_bridge[] = { 0xFF,0x55,0xFF,0x55,0xFF,0x55,0xCC,0xCC,0xC3,0xC3,0x33,0x33,0xFF,0x55,0xFF,0x55,0xFF,0x55,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00 };
static const unsigned char spr_core[] = { 0x0F,0x0F,0xFF,0xFF,0xF0,0xF0,0x3F,0x35,0xFF,0x55,0xFC,0x5C,0xFF,0xDF,0xFF,0xFF,0xFF,0xF7,0xFF,0xDD,0xFF,0x55,0xFF,0x77,0xFF,0xDF,0xFF,0xFF,0xFF,0xF7,0x3F,0x35,0xFF,0x55,0xFC,0x5C,0x0F,0x0F,0xFF,0xFF,0xF0,0xF0,0x00,0x00,0x00,0x00,0x00,0x00 };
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
            {0xEF, 0x08, MOVE_BOMB}    /* espaco = bomba */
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
    push    af
    push    hl
    ld      hl, (_ticks)
    inc     hl
    ld      (_ticks), hl
    pop     hl
    pop     af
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
    321,0,321,428,0,321,0,255, 285,0,285,382,0,285,0,240,
    321,0,321,428,0,321,0,255, 214,0,240,255,285,0,321,0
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


/* ---------------- estado exposto (smoke test le pelo.map) ------- */
int ship_x, ship_y;
unsigned int score;
int lives, area_no, kills, ground_kills, deaths, areas_cleared;
int bombs_dropped, shots_fired, weapon_level, fortress_on;
unsigned int scroll_pos, area_pos;
int reticle_x, reticle_y, bomb_on, bomb_x, bomb_y;
int invuln, game_state;
unsigned char en_on[MAXE], en_type[MAXE], en_hp[MAXE];
int en_x[MAXE], en_y[MAXE];
unsigned char gt_on[MAXG], gt_type[MAXG], gt_hp[MAXG];
int gt_x[MAXG], gt_y[MAXG];

static unsigned int hi_score, next_extra, rng_state;
static int game_frame, state_timer, fire_cool, bomb_cool;
static int spawn_air_timer, spawn_gnd_timer, wave_idx, scroll_div;
static int bomb_tx, bomb_ty, bomb_t, bomb_sx, bomb_sy, boom_timer;
static int pu_on, pu_x, pu_y, depot_chain, fortress_spawned;
static signed char en_vx[MAXE], en_vy[MAXE], en_timer[MAXE];
static unsigned char pb_on[MAXPB];
static int pb_x[MAXPB], pb_y[MAXPB];
static signed char pb_vx[MAXPB];
static unsigned char eb_on[MAXEB];
static int eb_x[MAXEB], eb_y[MAXEB];
static signed char eb_vx[MAXEB], eb_vy[MAXEB];
static int hud_score, hud_lives, hud_area, hud_weapon;
static int banner_drawn;

#define AREA_LEN 1000
static const char *area_name[8] = {
    "VALE VERDE", "DESERTO", "COSTA AZUL", "FLORESTA",
    "CANION", "PLANALTO", "VULCAO", "FORTALEZA"
};
/* base, detalhe, rio(0 nao 1 azul 2 lava), estrada, mar a direita,
 * paredes de canion */
static const unsigned char area_par[8][6] = {
    {COL_GREEN, COL_YELLOW, 1, 1, 0, 0},
    {COL_YELLOW, COL_RED, 0, 1, 0, 0},
    {COL_GREEN, COL_YELLOW, 0, 1, 1, 0},
    {COL_GREEN, COL_RED, 1, 0, 0, 0},
    {COL_YELLOW, COL_RED, 1, 0, 0, 1},
    {COL_YELLOW, COL_GREEN, 1, 1, 0, 0},
    {COL_RED, COL_YELLOW, 2, 0, 0, 1},
    {COL_GREEN, COL_RED, 0, 1, 0, 1}
};
static const signed char sine_tab[32] = {
    0,8,15,22,28,33,37,39,40,39,37,33,28,22,15,8,
    0,-8,-15,-22,-28,-33,-37,-39,-40,-39,-37,-33,-28,-22,-15,-8
};
static const int air_points[5] = {100, 150, 200, 500, 400};
static const int gnd_points[7] = {150, 200, 300, 250, 200, 100, 1000};
static const unsigned char air_hp_tab[5] = {1, 1, 2, 6, 8};
static const unsigned char gnd_hp_tab[7] = {1, 2, 3, 2, 1, 1, 12};

static int rnd(int n)
{
    rng_state = rng_state * 25173U + 13849U;
    return (int)((rng_state >> 8) % (unsigned int)n);
}
static int iabs(int v) { return v < 0 ? -v : v; }
static int isign(int v)
{
    if (v > 0) return 1;
    if (v < 0) return -1;
    return 0;
}
static void mirror_score(void)
{
    unsigned int v = score / 10U;
    *(volatile unsigned char *)0x0123 = (unsigned char)(v & 0xFF);
    *(volatile unsigned char *)0x0124 = (unsigned char)(v >> 8);
}
static void add_score(int pts)
{
    score += (unsigned int)pts;
    if (score >= next_extra) {
        next_extra += 10000U;
        lives++;
        sfx_start(6);
    }
    mirror_score();
}

/* ---------------- terreno com rolagem --------------------------- */
#asm
_scroll2:
    ld hl,$8000+191*32+31
    ld de,$8000+191*32+31
    ld bc,176*32
    ; src = dest - 64
    push hl
    ld hl,-64
    add hl,de
    ex de,hl
    pop hl
    lddr
    ret
#endasm
static void scroll2(void);

static const unsigned char col_pat[4] = {0x00, 0x55, 0xAA, 0xFF};
static unsigned char tp_base, tp_detail, tp_river, tp_road,
                     tp_sea, tp_wall, tp_center, tp_edge,
                     tp_hash, tp_dash;
static unsigned char *tp_row;
static void draw_strip_asm(void);
/* faixa de terreno em assembly: o laco em C custava ~100 mil
 * ciclos por faixa no sccz80 (operacoes de pilha por bloco) */
#asm
_draw_strip_asm:
    ld ix,(_tp_row)
    ld b,0
ds_loop:
    ld a,b
    add a,a
    add a,a
    add a,2
    ld c,a
    ld a,(_tp_wall)
    or a
    jp z,ds_nowall
    ld a,(_tp_edge)
    cp c
    jp nc,ds_red
    ld d,a
    ld a,127
    sub d
    cp c
    jp c,ds_red
ds_nowall:
    ld a,(_tp_sea)
    or a
    jp z,ds_nosea
    ld a,c
    cp 87
    jp c,ds_nosea
    cp 93
    jp c,ds_yellow
    jp ds_blue
ds_nosea:
    ld a,(_tp_river)
    or a
    jp z,ds_noriver
    ld a,(_tp_center)
    sub c
    jp nc,ds_dpos
    neg
ds_dpos:
    cp 9
    jp c,ds_riverin
    cp 12
    jp nc,ds_noriver
    ld a,(_tp_river)
    cp 2
    jp z,ds_red
    jp ds_yellow
ds_riverin:
    ld a,(_tp_river)
    cp 2
    jp z,ds_yellow
    jp ds_blue
ds_noriver:
    ld a,(_tp_road)
    or a
    jp z,ds_noroad
    ld a,c
    cp 100
    jp c,ds_noroad
    cp 108
    jp nc,ds_noroad
    cp 103
    jp c,ds_yellow
    cp 105
    jp nc,ds_yellow
    ld a,(_tp_dash)
    or a
    jp z,ds_yellow
    jp ds_red
ds_noroad:
    ld a,b
    ld hl,_tp_hash
    add a,(hl)
    and 31
    cp 3
    jp z,ds_detail
    and 15
    jp nz,ds_base
    ld a,(_tp_base)
    or a
    jp nz,ds_base
    jp ds_yellow
ds_detail:
    ld a,(_tp_detail)
    jp ds_store
ds_base:
    ld a,(_tp_base)
    jp ds_store
ds_red:
    ld a,3
    jp ds_store
ds_yellow:
    ld a,1
    jp ds_store
ds_blue:
    ld a,2
ds_store:
    ld hl,_col_pat
    ld e,a
    ld d,0
    add hl,de
    ld a,(hl)
    ld (ix+0),a
    ld (ix+32),a
    inc ix
    inc b
    ld a,b
    cp 32
    jp nz,ds_loop
    ret
#endasm
static void draw_strip(int y, unsigned int wy)
{
    const unsigned char *par = area_par[area_no & 7];
    tp_base = par[0]; tp_detail = par[1]; tp_river = par[2];
    tp_road = par[3]; tp_sea = par[4]; tp_wall = par[5];
    tp_center = (unsigned char)(58 + sine_tab[(wy >> 4) & 31U]);
    tp_edge = (unsigned char)(12 + ((wy >> 4) & 7U));
    tp_hash = (unsigned char)((wy >> 3) & 31U);
    tp_dash = (unsigned char)((wy >> 3) & 1U);
    tp_row = (unsigned char *)0x8000 + (y << 5);
    draw_strip_asm();
}
static void fill_terrain(void)
{
    int y;
    for (y = HUD_H; y < 192; y += 2)
        draw_strip(y, scroll_pos - (unsigned int)(y - HUD_H));
}
static void restore_all(void)
{
    int i;
    for (i = NSAVE - 1; i >= 0; i--)
        restore_under(i);
}

/* ---------------- alvos de solo (parte do terreno) -------------- */
static const unsigned char *gnd_sprite(int type)
{
    static const unsigned char *tab[7] = {
        spr_tank, spr_turret, spr_bunker, spr_radar,
        spr_depot, spr_bridge, spr_core
    };
    return tab[type];
}
static int spawn_ground(int type, int x, int y)
{
    int i;
    for (i = 0; i < MAXG; i++) {
        if (!gt_on[i]) {
            gt_on[i] = 1;
            gt_type[i] = (unsigned char)type;
            gt_x[i] = x;
            gt_y[i] = y;
            gt_hp[i] = gnd_hp_tab[type];
            if (type == 6)
                gt_hp[i] = (unsigned char)(10 + area_no * 2);
            return i;   /* desenhado por save-under a cada quadro */
        }
    }
    return -1;
}
static void crater(int x, int y)
{
    rect_fast(x, y, 12, 8, COL_RED);
    rect_fast(x + 2, y + 2, 8, 4, COL_YELLOW);
    rect_fast(x + 4, y + 3, 4, 2, COL_RED);
}
static void ground_destroyed(int i)
{
    int type = gt_type[i];
    gt_on[i] = 0;
    crater(gt_x[i], gt_y[i]);
    ground_kills++;
    if (type == 4) {                    /* deposito: cadeia */
        depot_chain++;
        add_score(gnd_points[type] * depot_chain);
    } else {
        add_score(gnd_points[type]);
    }
    sfx_start(2);
    if (type == 6) {                    /* nucleo da fortaleza */
        fortress_on = 0;
        areas_cleared++;
        add_score(1000);
        game_state = ST_CLEAR;
        banner_drawn = 0;
        state_timer = 90;
        sfx_start(5);
    }
}
static void spawn_fortress(void)
{
    int i;
    fortress_spawned = 1;
    fortress_on = 1;
    rect_fast(8, 14, 112, 4, COL_RED);
    rect_fast(8, 14, 4, 22, COL_RED);
    rect_fast(116, 14, 4, 22, COL_RED);
    rect_fast(8, 32, 112, 4, COL_YELLOW);
    for (i = 0; i < 6; i++)
        rect_fast(16 + i * 18, 20, 8, 4, COL_YELLOW);
    spawn_ground(1, 18, 22);
    spawn_ground(1, 98, 22);
    spawn_ground(2, 38, 22);
    spawn_ground(2, 78, 22);
    spawn_ground(6, 58, 20);
    sfx_start(8);
}

/* ---------------- inimigos aereos ------------------------------- */
static const unsigned char *air_sprite(int type, int frame)
{
    if (type == 0) return frame ? spr_drone2 : spr_drone1;
    if (type == 1) return frame ? spr_weaver2 : spr_weaver1;
    if (type == 2) return frame ? spr_diver2 : spr_diver1;
    if (type == 3) return frame ? spr_carrier2 : spr_carrier1;
    return frame ? spr_gunship2 : spr_gunship1;
}
static int spawn_air(int type, int x, int y, int vx, int vy)
{
    int i;
    for (i = 0; i < MAXE; i++) {
        if (!en_on[i]) {
            en_on[i] = 1;
            en_type[i] = (unsigned char)type;
            en_x[i] = x;
            en_y[i] = y;
            en_vx[i] = (signed char)vx;
            en_vy[i] = (signed char)vy;
            en_hp[i] = air_hp_tab[type];
            en_timer[i] = (signed char)rnd(40);
            return i;
        }
    }
    return -1;
}
static void spawn_wave(void)
{
    int kind = wave_idx % 5;
    int base = 14 + rnd(72);
    int i;
    wave_idx++;
    if (kind == 0) {                    /* linha de drones */
        for (i = 0; i < 5; i++)
            spawn_air(0, 10 + i * 24, 16, 0, 1);
    } else if (kind == 1) {             /* V de teceloes */
        for (i = 0; i < 5; i++)
            spawn_air(1, base + (i - 2) * 14, 16 + iabs(i - 2) * 8,
                      i < 2 ? -1 : 1, 1);
    } else if (kind == 2) {             /* mergulhadores */
        spawn_air(2, base, 16, 1, 2);
        spawn_air(2, 104 - base, 16, -1, 2);
        if (area_no >= 2)
            spawn_air(2, 58, 16, 0, 2);
    } else if (kind == 3) {             /* cargueiro + escolta */
        spawn_air(3, base, 16, 0, 1);
        spawn_air(0, base - 18, 24, 0, 1);
        spawn_air(0, base + 18, 24, 0, 1);
    } else {                            /* canhoneiras / misto */
        if (area_no >= 1)
            spawn_air(4, base, 16, 1, 1);
        spawn_air(1, 20, 16, 1, 1);
        spawn_air(1, 96, 16, -1, 1);
        if (area_no >= 4)
            spawn_air(4, 104 - base, 16, -1, 1);
    }
}
static void spawn_ground_random(void)
{
    int r = rnd(100);
    int type, x;
    if (r < 26) type = 0;
    else if (r < 48) type = 1;
    else if (r < 64) type = 2;
    else if (r < 78) type = 3;
    else if (r < 92) type = 4;
    else type = 5;
    x = 6 + rnd(104);
    if (type == 5) {                    /* ponte sobre o rio */
        int center = 58 + sine_tab[(scroll_pos >> 4) & 31];
        x = center - 6;
        if (x < 2) x = 2;
        if (x > 114) x = 114;
    }
    spawn_ground(type, x, 16);
}
static void enemy_shoot(int x, int y)
{
    int i;
    for (i = 0; i < MAXEB; i++) {
        if (!eb_on[i]) {
            eb_on[i] = 1;
            eb_x[i] = x;
            eb_y[i] = y;
            eb_vx[i] = (signed char)isign(ship_x + 6 - x);
            eb_vy[i] = 2;
            return;
        }
    }
}
static void ship_hit(void)
{
    if (invuln > 0 || game_state != ST_PLAY)
        return;
    lives--;
    deaths++;
    weapon_level = weapon_level > 0 ? weapon_level - 1 : 0;
    sfx_start(4);
    game_state = ST_DEATH;
    state_timer = 70;
}

/* ---------------- atualizacao ----------------------------------- */
static void update_bomb(void)
{
    int i, r;
    if (boom_timer > 0)
        boom_timer--;
    if (!bomb_on)
        return;
    bomb_t++;
    bomb_x = bomb_sx + (bomb_tx - bomb_sx) * bomb_t / 16;
    bomb_y = bomb_sy + (bomb_ty - bomb_sy) * bomb_t / 16;
    if (bomb_t < 16)
        return;
    bomb_on = 0;
    boom_timer = 12;
    bomb_x = bomb_tx;
    bomb_y = bomb_ty;
    r = weapon_level >= 3 ? 17 : 13;
    sfx_start(2);
    for (i = 0; i < MAXG; i++) {
        if (gt_on[i] &&
            iabs(gt_x[i] + 6 - bomb_tx) <= r &&
            iabs(gt_y[i] + 4 - bomb_ty) <= r) {
            gt_hp[i]--;
            if (gt_hp[i] == 0)
                ground_destroyed(i);
            else
                blit_sprite(gt_x[i], gt_y[i], 3, 8,
                            gnd_sprite(gt_type[i]), 0);
        }
    }
}
static void logic_step(int input)
{
    int i, j;
    game_frame++;
    game_frame_fwd = game_frame;
    if (invuln > 0)
        invuln--;
    if (fire_cool > 0)
        fire_cool--;
    if (bomb_cool > 0)
        bomb_cool--;

    if (game_state == ST_PREPARE || game_state == ST_CLEAR) {
        if (--state_timer <= 0) {
            if (game_state == ST_CLEAR) {
                area_no = (area_no + 1) & 7;
                area_pos = 0;
                fortress_spawned = 0;
                fortress_on = 0;
                for (i = 0; i < MAXE; i++) en_on[i] = 0;
                for (i = 0; i < MAXG; i++) gt_on[i] = 0;
                for (i = 0; i < MAXEB; i++) eb_on[i] = 0;
                fill_terrain();
                hud_area = -1;
            }
            game_state = ST_PLAY;
            banner_drawn = 0;
            fill_terrain();
        }
        return;
    }
    if (game_state == ST_DEATH) {
        if (--state_timer <= 0) {
            if (lives <= 0) {
                game_state = ST_OVER;
            } else {
                ship_x = 58;
                ship_y = 164;
                invuln = 90;
                for (i = 0; i < MAXEB; i++) eb_on[i] = 0;
                game_state = ST_PLAY;
            }
        }
        return;
    }
    if (game_state != ST_PLAY)
        return;

    /* rolagem: 2 px a cada 3 quadros (~20 px/s) */
    if (++scroll_div >= 3) {
        scroll_div = 0;
        scroll2();
        scroll_pos += 2;
        area_pos += 2;
        draw_strip(HUD_H, scroll_pos);
        for (i = 0; i < MAXG; i++) {
            if (gt_on[i]) {
                gt_y[i] += 2;
                if (gt_y[i] > 184) {
                    if (gt_type[i] == 4)
                        depot_chain = 0;
                    if (gt_type[i] == 6) {  /* fortaleza passou */
                        gt_on[i] = 0;
                        fortress_on = 0;
                        game_state = ST_CLEAR;
                        banner_drawn = 0;
                        state_timer = 90;
                    } else {
                        gt_on[i] = 0;
                    }
                }
            }
        }
        if (area_pos >= AREA_LEN && !fortress_spawned)
            spawn_fortress();
    }

    /* nave */
    if (input & MOVE_LEFT) ship_x -= 2;
    if (input & MOVE_RIGHT) ship_x += 2;
    if (input & MOVE_UP) ship_y -= 2;
    if (input & MOVE_DOWN) ship_y += 2;
    if (ship_x < 2) ship_x = 2;
    if (ship_x > 114) ship_x = 114;
    if (ship_y < 96) ship_y = 96;
    if (ship_y > 178) ship_y = 178;
    reticle_x = ship_x;
    reticle_y = ship_y - 38;
    if (reticle_y < 18) reticle_y = 18;

    /* tiro aereo */
    if ((input & MOVE_FIRE) && fire_cool <= 0) {
        int want = weapon_level >= 2 ? 3 : (weapon_level >= 1 ? 2 : 1);
        int made = 0;
        static const signed char off[3] = {0, -4, 4};
        static const signed char spr[3] = {0, -1, 1};
        for (i = 0; i < MAXPB && made < want; i++) {
            if (!pb_on[i]) {
                pb_on[i] = 1;
                pb_x[i] = ship_x + 5 + (want == 1 ? 0 : off[made]);
                pb_y[i] = ship_y - 6;
                pb_vx[i] = want == 3 ? spr[made] : 0;
                made++;
            }
        }
        if (made) {
            shots_fired++;
            fire_cool = 7;
            sfx_start(1);
        }
    }
    /* bomba de solo: espaco no teclado; no joystick o mesmo
     * botao de fogo solta a bomba (um botao so) */
    {
        int want_bomb = 0;
        if (input & MOVE_BOMB)
            want_bomb = 1;
        if (control_joystick_mode && (input & MOVE_FIRE))
            want_bomb = 1;
        if (want_bomb && bomb_cool <= 0 && !bomb_on) {
            bomb_on = 1;
            bomb_t = 0;
            bomb_sx = ship_x + 4;
            bomb_sy = ship_y;
            bomb_tx = reticle_x + 6;
            bomb_ty = reticle_y + 4;
            bomb_x = bomb_sx;
            bomb_y = bomb_sy;
            bombs_dropped++;
            bomb_cool = 26;
            sfx_start(3);
        }
    }
    update_bomb();

    /* surgimento */
    if (!fortress_on) {
        if (--spawn_air_timer <= 0) {
            spawn_wave();
            spawn_air_timer = 150 - area_no * 8;
            if (spawn_air_timer < 80) spawn_air_timer = 80;
        }
        if (--spawn_gnd_timer <= 0) {
            spawn_ground_random();
            spawn_gnd_timer = 95 - area_no * 5;
            if (spawn_gnd_timer < 55) spawn_gnd_timer = 55;
        }
    }

    /* inimigos aereos */
    for (i = 0; i < MAXE; i++) {
        if (!en_on[i])
            continue;
        en_timer[i]++;
        if (en_type[i] == 1) {          /* tecelao em S */
            if ((en_timer[i] & 15) == 0)
                en_vx[i] = (signed char)-en_vx[i];
        } else if (en_type[i] == 2) {   /* mergulhador mira */
            if ((en_timer[i] & 15) == 0)
                en_vx[i] = (signed char)isign(ship_x - en_x[i]);
        } else if (en_type[i] == 4) {   /* canhoneira atira */
            if (en_x[i] < 6 || en_x[i] > 110)
                en_vx[i] = (signed char)-en_vx[i];
            if (en_timer[i] > 55) {
                en_timer[i] = 0;
                enemy_shoot(en_x[i] + 6, en_y[i] + 8);
            }
        }
        en_x[i] += en_vx[i];
        en_y[i] += en_vy[i];
        if (en_x[i] < 0) en_x[i] = 0;
        if (en_x[i] > 116) en_x[i] = 116;
        if (en_y[i] > 186) {
            en_on[i] = 0;
            continue;
        }
        if (invuln <= 0 &&
            iabs(en_x[i] - ship_x) < 9 && iabs(en_y[i] - ship_y) < 7) {
            en_on[i] = 0;
            ship_hit();
            return;
        }
    }
    /* torres de solo atiram */
    for (i = 0; i < MAXG; i++) {
        if (gt_on[i] && gt_type[i] == 1 && gt_y[i] > 30 &&
            rnd(220) == 0)
            enemy_shoot(gt_x[i] + 6, gt_y[i] + 8);
    }
    /* tiros da nave x aereos (solo so com bomba) */
    for (i = 0; i < MAXPB; i++) {
        if (!pb_on[i])
            continue;
        pb_y[i] -= 4;
        if ((game_frame & 1) == 0)
            pb_x[i] += pb_vx[i];
        if (pb_y[i] < HUD_H || pb_x[i] < 0 || pb_x[i] > 126) {
            pb_on[i] = 0;
            continue;
        }
        for (j = 0; j < MAXE; j++) {
            if (en_on[j] && pb_x[i] >= en_x[j] &&
                pb_x[i] < en_x[j] + 12 && pb_y[i] >= en_y[j] &&
                pb_y[i] < en_y[j] + 8) {
                pb_on[i] = 0;
                en_hp[j]--;
                if (en_hp[j] == 0) {
                    int type = en_type[j];
                    en_on[j] = 0;
                    kills++;
                    add_score(air_points[type]);
                    sfx_start(2);
                    if (type == 3 && !pu_on) {
                        pu_on = 1;
                        pu_x = en_x[j] + 3;
                        pu_y = en_y[j] + 8;
                    }
                } else {
                    sfx_start(4);
                }
                break;
            }
        }
    }
    /* tiros inimigos */
    for (i = 0; i < MAXEB; i++) {
        if (!eb_on[i])
            continue;
        eb_x[i] += eb_vx[i];
        eb_y[i] += eb_vy[i];
        if (eb_x[i] < 0 || eb_x[i] > 126 || eb_y[i] > 188) {
            eb_on[i] = 0;
            continue;
        }
        if (invuln <= 0 &&
            iabs(eb_x[i] - (ship_x + 6)) < 5 &&
            eb_y[i] >= ship_y && eb_y[i] < ship_y + 8) {
            eb_on[i] = 0;
            ship_hit();
            return;
        }
    }
    /* power-up do cargueiro */
    if (pu_on) {
        pu_y += 2;
        if (pu_y > 186)
            pu_on = 0;
        else if (iabs(pu_x - ship_x) < 10 &&
                 iabs(pu_y - ship_y) < 8) {
            pu_on = 0;
            if (weapon_level < 3)
                weapon_level++;
            else
                add_score(500);
            sfx_start(7);
        }
    }
}

/* ---------------- desenho incremental --------------------------- */
static void draw_hud(int force)
{
    int i;
    if (force) {
        rect_fast(0, 0, 128, HUD_H, COL_BLUE);
        hud_score = -1;
        hud_lives = -1;
        hud_area = -1;
        hud_weapon = -1;
    }
    if (hud_score != (int)score) {
        hud_score = (int)score;
        rect_fast(0, 1, 52, 12, COL_BLUE);
        draw_text(2, 2, "PONTOS", COL_YELLOW, 1);
        draw_num(2, 8, score, 6, COL_GREEN);
    }
    if (hud_area != area_no) {
        hud_area = area_no;
        rect_fast(54, 1, 40, 12, COL_BLUE);
        draw_text(56, 2, "AREA", COL_YELLOW, 1);
        draw_num(78, 2, (unsigned int)(area_no + 1), 1, COL_GREEN);
        draw_text(54, 8, area_name[area_no & 7], COL_GREEN, 1);
    }
    if (hud_weapon != weapon_level) {
        hud_weapon = weapon_level;
        rect_fast(96, 1, 14, 12, COL_BLUE);
        draw_text(96, 2, "ARMA", COL_YELLOW, 1);
        draw_num(100, 8, (unsigned int)(weapon_level + 1), 1,
                 COL_GREEN);
    }
    if (hud_lives != lives) {
        hud_lives = lives;
        rect_fast(112, 1, 16, 12, COL_BLUE);
        for (i = 0; i < lives && i < 4; i++)
            rect_fast(113 + i * 4, 4, 3, 6, COL_GREEN);
    }
}
static void draw_entities(void)
{
    int i, frame = (game_frame >> 3) & 1;
    /* mira da bomba (pisca) */
    if (game_state == ST_PLAY) {
        save_under(SLOT_RET, reticle_x, reticle_y, 8);
        if ((game_frame >> 2) & 1) {
            rect_fast(reticle_x, reticle_y, 3, 2, COL_RED);
            rect_fast(reticle_x + 9, reticle_y, 3, 2, COL_RED);
            rect_fast(reticle_x, reticle_y + 6, 3, 2, COL_RED);
            rect_fast(reticle_x + 9, reticle_y + 6, 3, 2, COL_RED);
            plot(reticle_x + 6, reticle_y + 4, COL_YELLOW);
        }
    }
    for (i = 0; i < MAXG; i++) {
        if (gt_on[i]) {
            save_under(SLOT_GT + i, gt_x[i], gt_y[i], 8);
            blit_sprite(gt_x[i], gt_y[i], 3, 8,
                        gnd_sprite(gt_type[i]), 0);
        }
    }
    for (i = 0; i < MAXE; i++) {
        if (en_on[i]) {
            save_under(SLOT_EN + i, en_x[i], en_y[i], 8);
            blit_sprite(en_x[i], en_y[i], 3, 8,
                        air_sprite(en_type[i], frame), 0);
        }
    }
    for (i = 0; i < MAXPB; i++) {
        if (pb_on[i]) {
            save_under(SLOT_PB + i, pb_x[i], pb_y[i], 5);
            rect_fast(pb_x[i], pb_y[i], 2, 5, COL_YELLOW);
        }
    }
    for (i = 0; i < MAXEB; i++) {
        if (eb_on[i]) {
            save_under(SLOT_EB + i, eb_x[i], eb_y[i], 4);
            rect_fast(eb_x[i], eb_y[i], 2, 4, COL_RED);
        }
    }
    if (bomb_on || boom_timer > 0) {
        int bx = bomb_x - 5, by = bomb_y - 4;
        if (bx < 0) bx = 0;
        if (bx > 116) bx = 116;
        if (by < HUD_H) by = HUD_H;
        if (by > 184) by = 184;
        save_under(SLOT_BOMB, bx, by, 8);
        if (boom_timer > 0)
            blit_sprite(bx, by, 3, 8, spr_boom, 0);
        else
            rect_fast(bomb_x - 1, bomb_y - 1, 3, 3, COL_RED);
    }
    if (pu_on) {
        save_under(SLOT_PU, pu_x, pu_y, 7);
        rect_fast(pu_x, pu_y, 7, 7, COL_YELLOW);
        draw_text(pu_x + 2, pu_y + 1, "P", COL_RED, 1);
    }
    if (game_state == ST_DEATH) {
        save_under(SLOT_SHIP, ship_x, ship_y, 8);
        blit_sprite(ship_x, ship_y, 3, 8, spr_boom, 0);
    } else if (game_state == ST_PLAY || game_state == ST_PREPARE ||
               game_state == ST_CLEAR) {
        if (invuln <= 0 || ((game_frame >> 2) & 1)) {
            save_under(SLOT_SHIP, ship_x, ship_y, 8);
            blit_sprite(ship_x, ship_y, 3, 8,
                        frame ? spr_ship2 : spr_ship1, 0);
        }
    }
    if (game_state == ST_PREPARE && !banner_drawn) {
        banner_drawn = 1;
        rect_fast(24, 74, 80, 22, COL_BLUE);
        draw_text_c(78, "AREA", COL_YELLOW, 1);
        draw_num(72, 78, (unsigned int)(area_no + 1), 1, COL_GREEN);
        draw_text_c(86, area_name[area_no & 7], COL_GREEN, 1);
    } else if (game_state == ST_CLEAR && !banner_drawn) {
        banner_drawn = 1;
        rect_fast(18, 74, 92, 22, COL_BLUE);
        draw_text_c(80, "AREA VENCIDA!", COL_YELLOW, 1);
        draw_text_c(88, "+1000 FORTALEZA", COL_GREEN, 1);
    }
}
static void play_game(void)
{
    int i;
    unsigned int last_ticks = ticks;
    score = 0;
    lives = 3;
    area_no = 0;
    kills = 0;
    ground_kills = 0;
    deaths = 0;
    areas_cleared = 0;
    bombs_dropped = 0;
    shots_fired = 0;
    weapon_level = 0;
    depot_chain = 0;
    next_extra = 10000U;
    scroll_pos = 2000;
    area_pos = 0;
    fortress_on = 0;
    fortress_spawned = 0;
    ship_x = 58;
    ship_y = 164;
    reticle_x = ship_x;
    reticle_y = ship_y - 38;
    invuln = 60;
    bomb_on = 0;
    boom_timer = 0;
    pu_on = 0;
    fire_cool = 0;
    bomb_cool = 0;
    scroll_div = 0;
    wave_idx = 0;
    spawn_air_timer = 40;
    spawn_gnd_timer = 25;
    rng_state = (unsigned int)(ticks + 12345U);
    for (i = 0; i < MAXE; i++) en_on[i] = 0;
    for (i = 0; i < MAXG; i++) gt_on[i] = 0;
    for (i = 0; i < MAXPB; i++) pb_on[i] = 0;
    for (i = 0; i < MAXEB; i++) eb_on[i] = 0;
    for (i = 0; i < NSAVE; i++) save_on[i] = 0;
    fill_terrain();
    draw_hud(1);
    mirror_score();
    music_on = 1;
    game_state = ST_PREPARE;
    banner_drawn = 0;
    state_timer = 70;
    while (game_state != ST_OVER) {
        int input = read_input();
        unsigned int now = ticks;
        int dt = 0;
        while ((int)(now - last_ticks) >= 12) {
            last_ticks += 12;
            dt++;
            if (dt >= 3)
                break;
        }
        if ((int)(now - last_ticks) >= 36)
            last_ticks = now;
        if (dt < 1) dt = 1;
        if (dt > 3) dt = 3;
        restore_all();
        for (i = 0; i < dt; i++)
            logic_step(input);
        draw_entities();
        draw_hud(0);
        sfx_tick(dt);
        music_tick();
        frame_wait();
    }
    restore_all();
    sound_off();
    music_on = 0;
}

/* ---------------- titulo e fim de jogo -------------------------- */
static void title_screen(void)
{
    int input, prev = 0xFFFF;
    int i;
    static const unsigned char *spr[5] = {
        spr_drone1, spr_weaver1, spr_diver1, spr_carrier1,
        spr_gunship1
    };
    static const char *txt[5] = {
        "100 DRONE", "150 TECELAO", "200 MERGULHO",
        "500 CARGUEIRO P", "400 CANHONEIRA"
    };
    area_no = 0;
    scroll_pos = 2000;
    ship_x = 58;
    ship_y = 164;
    game_state = ST_PREPARE;
    for (i = 0; i < NSAVE; i++) save_on[i] = 0;
    fill_terrain();
    rect_fast(0, 0, 128, HUD_H, COL_BLUE);
    draw_text_c(3, "PL48 + ROM B", COL_YELLOW, 1);
    rect_fast(4, 16, 120, 34, COL_BLUE);
    draw_text_c(22, "IMPETUS", COL_RED, 3);
    draw_text_c(20, "IMPETUS", COL_YELLOW, 3);
    draw_text_c(42, "TIRO NO AR - BOMBA NO SOLO", COL_GREEN, 1);
    rect_fast(16, 52, 96, 62, COL_BLUE);
    for (i = 0; i < 5; i++) {
        blit_sprite(20, 54 + i * 11, 3, 8, spr[i], 0);
        draw_text(38, 56 + i * 11, txt[i], COL_YELLOW, 1);
    }
    rect_fast(8, 116, 112, 28, COL_BLUE);
    draw_text_c(118, "M TIRO - ESPACO BOMBA", COL_YELLOW, 1);
    draw_text_c(126, "FOGO JOYSTICK: OS DOIS", COL_GREEN, 1);
    draw_text_c(136, "MARCELO COELHO SILVA", COL_RED, 1);
    blit_sprite(ship_x, ship_y, 3, 8, spr_ship1, 0);
    rect_fast(52, 126, 3, 2, COL_RED);
    rect_fast(61, 126, 3, 2, COL_RED);
    music_on = 1;
    for (;;) {
        input = read_input();
        if ((input & MOVE_FIRE) && !(prev & MOVE_FIRE)) {
            control_joystick_mode = 0;
            if (input_fire_joy && !input_fire_key)
                control_joystick_mode = 1;
            return;
        }
        prev = input;
        frame_wait();
        game_frame++;
        game_frame_fwd = game_frame;
        music_tick();
        if ((game_frame & 15) == 0) {
            rect_fast(8, 180, 112, 7, COL_BLUE);
            if ((game_frame >> 4) & 1)
                draw_text_c(181, "M TECLADO - FOGO JOYSTICK",
                            COL_YELLOW, 1);
        }
    }
}
static void game_over_screen(void)
{
    int input, prev = 0xFFFF;
    static const char *lbl[5] = {
        "PONTOS", "AREA", "ABATES", "SOLO", "RECORDE"
    };
    unsigned int val[5];
    int i;
    val[0] = score;
    val[1] = (unsigned int)(area_no + 1);
    val[2] = (unsigned int)kills;
    val[3] = (unsigned int)ground_kills;
    val[4] = hi_score;
    rect_fast(14, 48, 100, 96, COL_GREEN);
    rect_fast(16, 50, 96, 92, COL_BLUE);
    draw_text_c(58, "FIM DE JOGO", COL_RED, 2);
    draw_text_c(56, "FIM DE JOGO", COL_YELLOW, 2);
    for (i = 0; i < 5; i++) {
        draw_text(28, 78 + i * 10, lbl[i], COL_GREEN, 1);
        draw_num(66, 78 + i * 10, val[i], i == 1 ? 2 : 5,
                 COL_YELLOW);
    }
    if (score >= hi_score && score > 0)
        draw_text_c(130, "NOVO RECORDE!", COL_RED, 1);
    draw_text_c(128, "FOGO VOLTA", COL_GREEN, 1);
    for (;;) {
        input = read_input();
        if ((input & MOVE_FIRE) && !(prev & MOVE_FIRE))
            return;
        prev = input;
        frame_wait();
        game_frame++;
        game_frame_fwd = game_frame;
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
    page[0x23] = 0;
    page[0x24] = 0;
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
    game_frame = 0;
    game_frame_fwd = 0;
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
