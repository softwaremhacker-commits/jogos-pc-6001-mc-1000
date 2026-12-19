/*
 * TUTANKHAM MC-1000 - conversao homebrew para o CCE MC-1000
 * ---------------------------------------------------------
 * Implementacao ORIGINAL, escrita do zero em C (z88dk, alvo
 * +mc1000), das regras publicamente descritas do classico de
 * exploracao de tumba (Konami, 1982; versao NEC PC-6001):
 * atravessar camaras-labirinto horizontais interligadas, atirar
 * SOMENTE na horizontal (esquerda/direita, conforme o lado para
 * o qual o explorador esta virado), pegar chaves para abrir as
 * portas trancadas, recolher tesouros e fugir/atirar nos
 * monstros e no morcego que perseguem o explorador. Nenhuma ROM
 * foi baixada e nenhum codigo, desenho ou som do original foi
 * copiado: camaras, sprites e sons sao originais, feitos para o
 * hardware do MC-1000. Sequencia 02 do conjunto
 * "Jogos PC 6001 - MC 1000".
 * Credito: Preparado pelo Dr. Marcelo Coelho Silva, advogado
 * OAB-ES 28266.
 *
 * Motor reaproveitado dos portes anteriores (Freeway/H.E.R.O./
 * Pitfall! MC-1000): modo de jogo (gaming) com fita principal
 * -subtype=gaming (TLOAD, origem 0x0100, entrada 0x0200), pagina
 * de variaveis 0x0100-0x01FF reinicializada na partida, placar
 * espelhado em MC_SCOREA/MC_SCOREB, IRQ da ROM NAO encadeada,
 * IRQ propria de 368 Hz so contando ticks, matriz do AY-3-8910
 * direta (reg7 reescrito a cada varredura), modo de entrada
 * escolhido por quem comeca e desenho incremental com
 * save-under (a cena so e desenhada na troca de camara ou quando
 * chave/tesouro/porta muda).
 *
 * Video: MC6847 em CG6, 128x192, 4 cores, VRAM em 0x8000, porta
 * 0x80 = 0x98 (CSS=0: verde/amarelo/azul/vermelho). CSS=0 e o
 * certo para a tumba: amarelo e a pedra arenosa das paredes e o
 * ouro, azul e o escuro das camaras, vermelho sao portas,
 * monstros e perigo, verde sao o explorador e as gemas. O CSS=1
 * (buff/ciano/magenta/laranja) daria fundo magenta/buff claro e
 * tiraria o azul do escuro e o verde das gemas.
 *
 * Controles: O/P ou joystick esquerda/direita andam; Q/A (teclado)
 * ou joystick cima/baixo sobem/descem pelos corredores; fogo
 * (M/espaco ou botao) atira na horizontal.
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
#define GRID_Y      16          /* topo da grade de celulas */
#define COLS        16
#define ROWS        21
#define NCHAMBER    8           /* camaras por fase */
#define MAXMON      4
#define MON_MUMMY   0
#define MON_SCORP   1
#define MON_BAT     2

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
    {'A', {2,5,7,5,5}}, {'C', {3,4,4,4,3}},
    {'D', {6,5,5,5,6}}, {'E', {7,4,6,4,7}}, {'F', {7,4,6,4,4}},
    {'G', {3,4,5,5,3}}, {'H', {5,5,7,5,5}}, {'I', {7,2,2,2,7}},
    {'L', {4,4,4,4,7}},
    {'M', {5,7,7,5,5}}, {'N', {5,7,7,7,5}}, {'O', {2,5,5,5,2}},
    {'P', {6,5,6,4,4}}, {'Q', {2,5,5,6,3}}, {'R', {6,5,6,5,5}},
    {'S', {3,4,2,1,6}}, {'T', {7,2,2,2,2}}, {'V', {5,5,5,5,2}}, {'Y', {5,5,2,2,2}}, {'-', {0,0,7,0,0}}, {'!', {2,2,2,0,2}}, {'U', {5,5,5,5,7}}, {':', {0,2,0,2,0}},
    {'J', {7,1,1,5,2}}, {'K', {5,5,6,5,5}}, {'Z', {7,1,2,4,7}},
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


/* ---------------- sprites originais deste porte ---------------- */
static const unsigned char spr_hero1[] = { 0x00,0x00,0xFF,0x55,0x00,0x00,0x0F,0x05,0xFF,0x55,0xF0,0x50,0x00,0x00,0xFF,0x69,0x00,0x00,0x00,0x00,0xFF,0x55,0x00,0x00,0x03,0x00,0xFF,0x00,0xC0,0x00,0x0F,0x00,0xFF,0x00,0xFC,0x04,0x0F,0x04,0xFF,0x00,0xF0,0x50,0x03,0x00,0xFF,0x00,0xC0,0x00,0x03,0x03,0xFF,0xFF,0xC0,0xC0,0x03,0x03,0xC3,0xC3,0xC0,0xC0,0x03,0x03,0xC3,0xC3,0xC0,0xC0,0x0F,0x0F,0x00,0x00,0xF0,0xF0,0x0F,0x05,0x00,0x00,0xF0,0x50,0x3F,0x15,0x00,0x00,0xFC,0x54 }; /* 12x14 wb=3 */
static const unsigned char spr_hero2[] = { 0x00,0x00,0xFF,0x55,0x00,0x00,0x0F,0x05,0xFF,0x55,0xF0,0x50,0x00,0x00,0xFF,0x69,0x00,0x00,0x00,0x00,0xFF,0x55,0x00,0x00,0x03,0x00,0xFF,0x00,0xC0,0x00,0x0F,0x00,0xFF,0x00,0xFC,0x04,0x0F,0x04,0xFF,0x00,0xF0,0x50,0x03,0x00,0xFF,0x00,0xC0,0x00,0x03,0x03,0xFF,0xFF,0xC0,0xC0,0x00,0x00,0xFF,0xFF,0x00,0x00,0x03,0x03,0xC3,0xC3,0xC0,0xC0,0x00,0x00,0xC3,0xC3,0x00,0x00,0x03,0x01,0xC3,0x41,0xC0,0x40,0x0F,0x05,0xC3,0x41,0xF0,0x50 }; /* 12x14 wb=3 */
static const unsigned char spr_mummy[] = { 0x03,0x01,0xFF,0x55,0xC0,0x40,0x0F,0x05,0xFF,0x55,0xF0,0x50,0x0F,0x07,0xFF,0x55,0xF0,0xD0,0x0F,0x0A,0xFF,0xAA,0xF0,0xA0,0x03,0x01,0xFF,0x55,0xC0,0x40,0x3F,0x15,0xFF,0x55,0xFC,0x54,0xCF,0x45,0xFF,0xAA,0xF0,0x50,0x03,0x01,0xFF,0x55,0xC0,0x40,0x0F,0x05,0xFF,0x55,0xF0,0x50,0x0F,0x05,0xFF,0x96,0xF0,0x50,0x0F,0x05,0x00,0x00,0xF0,0x50,0x0F,0x05,0x00,0x00,0xF0,0x50 }; /* 12x12 wb=3 */
static const unsigned char spr_scorpion[] = { 0x00,0x00,0x00,0x00,0x3C,0x3C,0x00,0x00,0x00,0x00,0xC3,0xC3,0x0F,0x0F,0x03,0x03,0xC0,0xC0,0x30,0x30,0xFF,0xFF,0xC0,0xC0,0x3F,0x3F,0xFF,0xFF,0xF0,0xF0,0x0F,0x0D,0xFF,0x55,0xC0,0xC0,0x33,0x33,0x33,0x33,0x30,0x30,0xC3,0xC3,0x33,0x33,0x0C,0x0C }; /* 12x8 wb=3 */
static const unsigned char spr_bat1[] = { 0xF0,0xF0,0x00,0x00,0x0F,0x0F,0xFC,0xFC,0x00,0x00,0x3F,0x3F,0x3F,0x3F,0x3C,0x3C,0xFC,0xFC,0x0F,0x0F,0xFF,0xFF,0xF0,0xF0,0x03,0x03,0xFF,0x7D,0xC0,0xC0,0x00,0x00,0xFF,0xFF,0x00,0x00,0x00,0x00,0x3C,0x3C,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00 }; /* 12x8 wb=3 */
static const unsigned char spr_bat2[] = { 0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x3C,0x3C,0x00,0x00,0x0F,0x0F,0xFF,0xFF,0xF0,0xF0,0x3F,0x3F,0xFF,0x7D,0xFC,0xFC,0xFC,0xFC,0xFF,0xFF,0x3F,0x3F,0xF0,0xF0,0x3C,0x3C,0x0F,0x0F,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00 }; /* 12x8 wb=3 */
static const unsigned char spr_key[] = { 0x3C,0x14,0x00,0x00,0xC3,0x41,0x00,0x00,0x3C,0x14,0xFF,0x55,0x03,0x01,0x33,0x11,0x00,0x00,0x0C,0x04,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00 }; /* 8x8 wb=2 */
static const unsigned char spr_gem[] = { 0x0F,0x00,0xF0,0x00,0x3F,0x04,0xFC,0x10,0xFF,0x00,0xFF,0x00,0x3F,0x00,0xFC,0x00,0x0F,0x00,0xF0,0x00,0x03,0x00,0xC0,0x00,0x03,0x00,0xC0,0x00,0x00,0x00,0x00,0x00 }; /* 8x8 wb=2 */
static const unsigned char spr_chalice[] = { 0xFF,0x55,0xFF,0x55,0xFF,0x7D,0xFF,0x7D,0x3F,0x15,0xFC,0x54,0x0F,0x05,0xF0,0x50,0x03,0x01,0xC0,0x40,0x03,0x01,0xC0,0x40,0x0F,0x05,0xF0,0x50,0x3F,0x15,0xFC,0x54 }; /* 8x8 wb=2 */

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
 * Canal A: efeitos. Ruido no canal C: tiro/morte.
 * Mixer 0x5C: IOA saida (bit6=1), IOB entrada (bit7=0), tom A
 * ligado, tons B/C desligados, ruido so no C. A varredura da
 * matriz reescreve este mesmo valor no reg7. */
static int sfx_frames;
static int sfx_kind; /*1 tiro 2 chave 3 porta 4 tesouro 5 monstro
                        6 morte 7 fase*/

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

static void sfx_start(int kind)
{
    sfx_kind = kind;
    sfx_frames = (kind == 1) ? 8 : (kind == 2) ? 24 :
                 (kind == 3) ? 30 : (kind == 4) ? 36 :
                 (kind == 5) ? 18 : (kind == 6) ? 44 : 64;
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
        ay_noise(4, 11);                        /* tiro */
        ay_tone(0, 180 + (8 - sfx_frames) * 60, 8);
    } else if (sfx_kind == 2) {
        ay_tone(0, 160 - ((24 - sfx_frames) / 8) * 40, 11);
    } else if (sfx_kind == 3) {
        ay_tone(0, 420 - (30 - sfx_frames) * 8, 11);  /* porta */
        ay_noise(20, 5);
    } else if (sfx_kind == 4) {
        ay_tone(0, 191 - ((36 - sfx_frames) / 9) * 32, 11);
    } else if (sfx_kind == 5) {
        ay_tone(0, 120 + (18 - sfx_frames) * 30, 12);
        ay_noise(10, 8);
    } else if (sfx_kind == 6) {
        ay_tone(0, 100 + (44 - sfx_frames) * 13, 12); /* morte */
    } else {
        ay_tone(0, 255 - ((64 - sfx_frames) / 16) * 42, 11);
    }
}

/* ---------------- estado exposto (smoke test le pelo .map) ------- */
int hero_x, hero_y;
unsigned int score;
int lives;
int chamber_no;
int fase;
int keys_held;
int treasures_found;
int kills;
int shots_fired;
int doors_opened;
int monsters_alive;
int bullet_active;
int invuln;
int key_x, key_y;
int door_x, door_y;
int tre_x[2], tre_y[2];
int mon_x[MAXMON], mon_y[MAXMON], mon_type[MAXMON];

static unsigned int hi_score;
static int hero_fx, hero_fy;            /* posicao x16 */
static int facing;                      /* 1 direita, -1 esquerda */
static int moving;
static int frame_no;
static int drawn_chamber;
static int scene_dirty;
static int clear_on, clear_x, clear_y, door_dirty;
static unsigned char wall[ROWS][COLS];
static unsigned char ch_door_open[NCHAMBER];
static unsigned char ch_key_taken[NCHAMBER];
static unsigned char ch_tre_mask[NCHAMBER];
static int door_is_exit;                /* 1 = porta na saida */
static int mon_fx[MAXMON], mon_fy[MAXMON];
static int mon_dir[MAXMON];
static int spawn_timer;
static int spawn_count;
static int bullet_x, bullet_y, bullet_dir;
static unsigned int next_extra;

/* save-under: bytes da VRAM sob cada entidade, restaurados ao
 * apagar (desenho incremental, sem repintar o fundo) */
#define NSAVE 6
static unsigned char buf_hero[56], buf_mon[192], buf_bullet[8];
static unsigned char *save_buf[NSAVE] = {
    buf_hero, buf_mon, buf_mon + 48, buf_mon + 96, buf_mon + 144,
    buf_bullet
};
static unsigned char save_bx[NSAVE], save_y[NSAVE], save_h[NSAVE],
                     save_on[NSAVE];

static void save_under(int slot, int x, int y, int h)
{
    int bx = x >> 2, r;
    unsigned char *dst = save_buf[slot];
    const unsigned char *src;
    if (bx < 0) bx = 0;
    if (bx > 28) bx = 28;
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
    const unsigned char *src = save_buf[slot];
    if (!save_on[slot])
        return;
    save_on[slot] = 0;
    dst = (unsigned char *)(0x8000 + save_y[slot] * 32 +
                            save_bx[slot]);
    for (r = 0; r < save_h[slot]; r++, dst += 32, src += 4)
        memcpy(dst, src, 4);
}

static void erase_entities(void)
{
    int i;
    for (i = NSAVE - 1; i >= 0; i--)
        restore_under(i);
}

/* ---------------- camara: labirinto horizontal ----------------
 * Grade 16x21 de celulas de 8 px. Faixas horizontais de parede
 * (linhas 4/8/12/16) com uma passagem de cada lado, pilares
 * verticais nos corredores e, nas camaras pares, uma parede
 * divisoria na coluna 8 com porta trancada no corredor central
 * (a chave fica do lado da entrada). Nas impares nao ha divisoria
 * e quem esta trancada e a porta de saida, na borda direita (a
 * chave fica longe, no fundo da camara). Entrada e saida ficam no
 * corredor central (linhas 9-11): atravessar a borda direita leva
 * a camara seguinte, a esquerda volta a anterior. */
static void setup_chamber(void)
{
    int tx, ty, band, i;
    static const unsigned char seg_row[4] = {1, 5, 13, 17};
    for (ty = 0; ty < ROWS; ty++)
        for (tx = 0; tx < COLS; tx++)
            wall[ty][tx] = 0;
    for (tx = 0; tx < COLS; tx++) {
        wall[0][tx] = 1;
        wall[ROWS - 1][tx] = 1;
    }
    for (ty = 0; ty < ROWS; ty++) {
        wall[ty][0] = 1;
        wall[ty][COLS - 1] = 1;
    }
    for (ty = 9; ty <= 11; ty++) {      /* entrada e saida */
        wall[ty][0] = 0;
        wall[ty][COLS - 1] = 0;
    }
    for (band = 0; band < 4; band++) {
        int row = 4 + band * 4;
        int gap_l = 2 + ((chamber_no * 3 + band * 2 + fase) % 3);
        int gap_r = 10 + ((chamber_no + band * 3) % 3);
        for (tx = 1; tx < COLS - 1; tx++)
            wall[row][tx] = 1;
        wall[row][gap_l] = 0;
        wall[row][gap_l + 1] = 0;
        wall[row][gap_r] = 0;
        wall[row][gap_r + 1] = 0;
    }
    for (i = 0; i < 4; i++) {           /* pilares nos corredores */
        int col = 3 + ((chamber_no + i * 3) % 10);
        if (col == 8)
            col = 7;
        wall[seg_row[i] + ((chamber_no + i) & 1) * 2][col] = 1;
    }
    door_is_exit = chamber_no & 1;
    if (!door_is_exit) {                /* divisoria com porta */
        for (ty = 1; ty < ROWS - 1; ty++)
            wall[ty][8] = 1;
        wall[10][8] = 0;                /* celulas da porta */
        wall[11][8] = 0;
        door_x = 8 * 8;
        door_y = GRID_Y + 10 * 8;
    } else {                            /* porta de saida */
        door_x = 15 * 8;
        door_y = GRID_Y + 10 * 8;
        if (!ch_door_open[chamber_no])
            for (ty = 9; ty <= 11; ty++)
                wall[ty][COLS - 1] = 1;
    }
    /* chave e tesouros (celulas sempre livres) */
    if (!door_is_exit) {
        if ((chamber_no & 3) == 0) { key_x = 2 * 8; key_y = GRID_Y + 2 * 8; }
        else { key_x = 5 * 8; key_y = GRID_Y + 18 * 8; }
        tre_x[0] = 13 * 8; tre_y[0] = GRID_Y + 2 * 8;
        tre_x[1] = 13 * 8; tre_y[1] = GRID_Y + 18 * 8;
    } else {
        if ((chamber_no & 3) == 1) { key_x = 13 * 8; key_y = GRID_Y + 2 * 8; }
        else { key_x = 13 * 8; key_y = GRID_Y + 18 * 8; }
        tre_x[0] = 7 * 8; tre_y[0] = GRID_Y + 2 * 8;
        tre_x[1] = 7 * 8; tre_y[1] = GRID_Y + 18 * 8;
    }
    wall[(key_y - GRID_Y) / 8][key_x / 8] = 0;
    for (i = 0; i < 2; i++)
        wall[(tre_y[i] - GRID_Y) / 8][tre_x[i] / 8] = 0;
    monsters_alive = 0;
    bullet_active = 0;
    spawn_timer = 50;
    drawn_chamber = chamber_no;
    scene_dirty = 1;
}

static int box_hits_wall(int x, int y, int w, int h)
{
    int tx, ty, tx0, tx1, ty0, ty1;
    if (x < 0 || x + w > 128 || y < GRID_Y || y + h > GRID_Y + ROWS * 8)
        return 1;
    tx0 = x / 8; tx1 = (x + w - 1) / 8;
    ty0 = (y - GRID_Y) / 8; ty1 = (y + h - 1 - GRID_Y) / 8;
    for (ty = ty0; ty <= ty1; ty++)
        for (tx = tx0; tx <= tx1; tx++)
            if (wall[ty][tx])
                return 1;
    if (!door_is_exit && !ch_door_open[chamber_no]) {
        if (x < door_x + 8 && x + w > door_x &&
            y < door_y + 16 && y + h > door_y)
            return 1;
    }
    return 0;
}

static int boxes_overlap(int ax, int ay, int aw, int ah,
                         int bx, int by, int bw, int bh)
{
    if (ax + aw <= bx || bx + bw <= ax)
        return 0;
    if (ay + ah <= by || by + bh <= ay)
        return 0;
    return 1;
}

static void mirror_score(void)
{
    *(volatile unsigned char *)0x0123 =
        (unsigned char)(score / 100 > 255 ? 255 : score / 100);
    *(volatile unsigned char *)0x0124 =
        (unsigned char)(hi_score / 100 > 255 ? 255 : hi_score / 100);
}

static void add_score(unsigned int pts)
{
    score += pts;
    if (score >= next_extra) {
        next_extra += 10000U;
        if (lives < 5)
            lives++;
        sfx_start(7);
    }
    mirror_score();
}

/* ---------------- HUD e cena ---------------- */
static int hud_score, hud_lives, hud_keys, hud_tre, hud_ch, hud_fase;

static void draw_hud(int force)
{
    int i;
    if (force) {
        rect_fast(0, 0, 128, HUD_H, COL_BLUE);
        rect_fast(0, HUD_H - 1, 128, 1, COL_YELLOW);
        draw_text(2, 2, "PONTOS", COL_GREEN, 1);
        draw_text(58, 2, "VIDAS", COL_GREEN, 1);
        draw_text(102, 2, "FASE", COL_GREEN, 1);
        draw_text(2, 8, "CHAVE", COL_GREEN, 1);
        draw_text(44, 8, "TESOURO", COL_GREEN, 1);
        draw_text(90, 8, "CAMARA", COL_GREEN, 1);
        hud_score = hud_lives = hud_keys = hud_tre = -1;
        hud_ch = hud_fase = -1;
    }
    if ((int)score != hud_score) {
        hud_score = (int)score;
        rect_fast(28, 2, 20, 5, COL_BLUE);
        draw_num(28, 2, score, 5, COL_YELLOW);
        mirror_score();
    }
    if (lives != hud_lives) {
        hud_lives = lives;
        rect_fast(82, 1, 18, 6, COL_BLUE);
        for (i = 0; i < lives && i < 3; i++) {
            rect_fast(82 + i * 6, 2, 4, 2, COL_YELLOW);
            rect_fast(82 + i * 6, 4, 4, 2, COL_GREEN);
        }
    }
    if (fase != hud_fase) {
        hud_fase = fase;
        rect_fast(120, 2, 8, 5, COL_BLUE);
        draw_num(120, 2, (unsigned int)fase, 2, COL_YELLOW);
    }
    if (keys_held != hud_keys) {
        hud_keys = keys_held;
        rect_fast(24, 8, 8, 5, COL_BLUE);
        draw_num(24, 8, (unsigned int)keys_held, 2, COL_YELLOW);
    }
    if (treasures_found != hud_tre) {
        hud_tre = treasures_found;
        rect_fast(74, 8, 12, 5, COL_BLUE);
        draw_num(74, 8, (unsigned int)treasures_found, 2, COL_YELLOW);
    }
    if (chamber_no != hud_ch) {
        hud_ch = chamber_no;
        rect_fast(116, 8, 12, 5, COL_BLUE);
        draw_num(116, 8, (unsigned int)(chamber_no + 1), 1, COL_YELLOW);
        draw_text(120, 8, "/", COL_YELLOW, 1);
        draw_num(124, 8, NCHAMBER, 1, COL_YELLOW);
    }
}

static void draw_door(void)
{
    int i;
    if (door_is_exit) {
        if (ch_door_open[chamber_no]) {
            rect_fast(120, GRID_Y + 72, 8, 24, COL_BLUE);
            rect_fast(120, GRID_Y + 72, 1, 24, COL_YELLOW);
        } else {
            rect_fast(120, GRID_Y + 72, 8, 24, COL_RED);
            for (i = 0; i < 3; i++)
                rect_fast(121 + i * 3, GRID_Y + 72, 1, 24, COL_YELLOW);
            rect_fast(123, door_y + 3, 3, 3, COL_BLUE); /* fechadura */
        }
    } else {
        if (ch_door_open[chamber_no]) {
            rect_fast(door_x, door_y, 8, 16, COL_BLUE);
            rect_fast(door_x, door_y, 1, 16, COL_YELLOW);
            rect_fast(door_x + 7, door_y, 1, 16, COL_YELLOW);
        } else {
            rect_fast(door_x, door_y, 8, 16, COL_RED);
            rect_fast(door_x + 2, door_y, 1, 16, COL_YELLOW);
            rect_fast(door_x + 5, door_y, 1, 16, COL_YELLOW);
            rect_fast(door_x + 3, door_y + 7, 2, 2, COL_BLUE);
        }
    }
}

/* cena inteira: so na troca de camara e no titulo. Coletar item
 * ou abrir porta redesenha so aquele retangulo (ver play_game),
 * para nao congelar o jogo a cada chave/tesouro. */
static void draw_scene(void)
{
    int tx, ty, i;
    draw_hud(1);
    rect_fast(0, GRID_Y, 128, ROWS * 8, COL_BLUE);
    for (ty = 0; ty < ROWS; ty++)
        for (tx = 0; tx < COLS; tx++) {
            int x = tx * 8, y = GRID_Y + ty * 8;
            if (wall[ty][tx]) {
                rect_fast(x, y, 8, 8, COL_YELLOW);
                rect_fast(x, y + 7, 8, 1, COL_RED);
                if ((tx + ty) & 1)
                    rect_fast(x + 3, y + 2, 2, 2, COL_RED);
                else
                    rect_fast(x + 1, y + 3, 3, 1, COL_BLUE);
            } else if (((tx * 7 + ty * 13) % 11) == 0) {
                plot(x + 3, y + 4, COL_GREEN);
            }
        }
    rect_fast(0, GRID_Y + 72, 1, 24, COL_YELLOW);
    rect_fast(9, GRID_Y + 66, 2, 5, COL_YELLOW);
    rect_fast(8, GRID_Y + 62, 4, 4, COL_RED);
    rect_fast(117, GRID_Y + 66, 2, 5, COL_YELLOW);
    rect_fast(116, GRID_Y + 62, 4, 4, COL_RED);
    draw_door();
    if (!ch_key_taken[chamber_no])
        blit_sprite(key_x, key_y, 2, 8, spr_key, 0);
    for (i = 0; i < 2; i++)
        if (!(ch_tre_mask[chamber_no] & (1 << i)))
            blit_sprite(tre_x[i], tre_y[i], 2, 8,
                        i ? spr_chalice : spr_gem, 0);
    rect_fast(0, 184, 128, 8, COL_YELLOW);
    for (i = 0; i < 128; i += 8)
        rect_fast(i + 3, 187, 2, 2, COL_RED);
    scene_dirty = 0;
}

static void draw_entities(void)
{
    int i;
    for (i = 0; i < monsters_alive; i++) {
        const unsigned char *spr;
        int h;
        if (mon_type[i] == MON_BAT) {
            spr = ((frame_no >> 2) & 1) ? spr_bat2 : spr_bat1;
            h = 8;
        } else if (mon_type[i] == MON_SCORP) {
            spr = spr_scorpion;
            h = 8;
        } else {
            spr = spr_mummy;
            h = 12;
        }
        save_under(1 + i, mon_x[i], mon_y[i], h);
        blit_sprite(mon_x[i], mon_y[i], 3, h, spr,
                    mon_dir[i] < 0 ? 1 : 0);
    }
    if (bullet_active) {
        save_under(5, bullet_x, bullet_y, 2);
        rect_fast(bullet_x, bullet_y, 6, 2, COL_YELLOW);
        rect_fast(bullet_dir > 0 ? bullet_x + 5 : bullet_x,
                  bullet_y, 1, 2, COL_RED);
    }
    if (invuln <= 0 || ((frame_no >> 2) & 1) == 0) {
        save_under(0, hero_x, hero_y, 14);
        blit_sprite(hero_x, hero_y, 3, 14,
                    (moving && ((frame_no >> 2) & 1)) ?
                        spr_hero2 : spr_hero1,
                    facing < 0 ? 1 : 0);
    }
}

/* ---------------- monstros e morcego ---------------- */
static int mon_speed(int type)
{
    int base = (type == MON_MUMMY) ? 13 :
               (type == MON_SCORP) ? 16 : 15;
    int sp = base + (fase - 1) * 2;    /* fases seguintes: +rapido */
    if (sp > 27)
        sp = 27;
    return sp;
}

static void spawn_monster(void)
{
    static const unsigned char rows[5] = {2, 6, 10, 14, 18};
    int i = monsters_alive;
    int side = spawn_count & 1;
    int x = side ? 106 : 10;
    int y = GRID_Y + rows[spawn_count % 5] * 8 - 2;
    if (i >= MAXMON)
        return;
    if (x > hero_x - 44 && x < hero_x + 44 &&
        y > hero_y - 30 && y < hero_y + 30)
        x = side ? 10 : 106;
    mon_type[i] = spawn_count % 3;
    mon_fx[i] = x * 16;
    mon_fy[i] = y * 16;
    mon_x[i] = x;
    mon_y[i] = y;
    mon_dir[i] = side ? -1 : 1;
    monsters_alive++;
    spawn_count++;
}

static void kill_monster(int i)
{
    add_score(mon_type[i] == MON_BAT ? 200U : 100U);
    kills++;
    monsters_alive--;
    if (i != monsters_alive) {
        mon_type[i] = mon_type[monsters_alive];
        mon_fx[i] = mon_fx[monsters_alive];
        mon_fy[i] = mon_fy[monsters_alive];
        mon_x[i] = mon_x[monsters_alive];
        mon_y[i] = mon_y[monsters_alive];
        mon_dir[i] = mon_dir[monsters_alive];
    }
    sfx_start(5);
}

/* move um monstro em direcao ao explorador (perseguicao);
 * o morcego voa por cima das paredes, os outros contornam */
static void move_monster(int i)
{
    int sp = mon_speed(mon_type[i]);
    int tx = hero_x + ((i & 1) ? 8 : -8);
    int ty = hero_y;
    int dx = tx - mon_x[i];
    int dy = ty - mon_y[i];
    int stepx = 0, stepy = 0;
    if (dx > 1) stepx = sp;
    else if (dx < -1) stepx = -sp;
    if (dy > 1) stepy = sp;
    else if (dy < -1) stepy = -sp;
    if (stepx != 0)
        mon_dir[i] = stepx > 0 ? 1 : -1;
    if (mon_type[i] == MON_BAT) {
        int diag = (stepx != 0 && stepy != 0) ? (sp * 3) / 4 : sp;
        if (stepx > 0) stepx = diag;
        else if (stepx < 0) stepx = -diag;
        if (stepy > 0) stepy = diag;
        else if (stepy < 0) stepy = -diag;
        mon_fx[i] += stepx;
        mon_fy[i] += stepy;
        if (mon_fx[i] < 8 * 16) mon_fx[i] = 8 * 16;
        if (mon_fx[i] > 108 * 16) mon_fx[i] = 108 * 16;
        if (mon_fy[i] < (GRID_Y + 8) * 16) mon_fy[i] = (GRID_Y + 8) * 16;
        if (mon_fy[i] > 168 * 16) mon_fy[i] = 168 * 16;
    } else {
        int adx = dx < 0 ? -dx : dx;
        int ady = dy < 0 ? -dy : dy;
        int first_x = adx >= ady;
        int tries;
        for (tries = 0; tries < 2; tries++) {
            int use_x = (tries == 0) ? first_x : !first_x;
            int nx = mon_fx[i], ny = mon_fy[i];
            if (use_x) {
                if (stepx == 0) continue;
                nx += stepx;
            } else {
                if (stepy == 0) continue;
                ny += stepy;
            }
            if (!box_hits_wall(nx / 16 + 1, ny / 16 + 2, 10, 7)) {
                mon_fx[i] = nx;
                mon_fy[i] = ny;
                break;
            }
        }
    }
    mon_x[i] = mon_fx[i] / 16;
    mon_y[i] = mon_fy[i] / 16;
}

/* ---------------- partida ---------------- */
static void reset_fase_state(void)
{
    int i;
    for (i = 0; i < NCHAMBER; i++) {
        ch_door_open[i] = 0;
        ch_key_taken[i] = 0;
        ch_tre_mask[i] = 0;
    }
}

static void enter_chamber(int from_left)
{
    setup_chamber();
    hero_x = from_left ? 10 : 104;
    hero_y = GRID_Y + 10 * 8 - 3;
    hero_fx = hero_x * 16;
    hero_fy = hero_y * 16;
    facing = from_left ? 1 : -1;
}

static int play_game(void)
{
    int input, prev_input = 0xFFFF;
    unsigned int last_ticks;
    score = 0;
    lives = 3;
    fase = 1;
    chamber_no = 0;
    keys_held = 0;
    treasures_found = 0;
    kills = 0;
    shots_fired = 0;
    doors_opened = 0;
    spawn_count = 0;
    invuln = 0;
    next_extra = 10000U;
    reset_fase_state();
    enter_chamber(1);
    draw_scene();
    draw_entities();
    last_ticks = ticks;
    for (;;) {
        unsigned int now = ticks;
        int dt = (int)(now - last_ticks);
        int steps, s, i;
        last_ticks = now;
        if (dt < 0) dt = 0;
        if (dt > 36) dt = 36;
        steps = (dt + 6) / 12;
        if (steps < 1) steps = 1;
        if (steps > 3) steps = 3;
        input = read_input();
        if (chamber_no != drawn_chamber)   /* poke do smoke test */
            setup_chamber();
        if (hero_x != hero_fx / 16)
            hero_fx = hero_x * 16;
        if (hero_y != hero_fy / 16)
            hero_fy = hero_y * 16;
        for (i = 0; i < monsters_alive; i++) {
            if (mon_x[i] != mon_fx[i] / 16)
                mon_fx[i] = mon_x[i] * 16;
            if (mon_y[i] != mon_fy[i] / 16)
                mon_fy[i] = mon_y[i] * 16;
        }
        erase_entities();
        for (s = 0; s < steps; s++) {
            int dx = 0, dy = 0;
            /* explorador: 4 direcoes pelos corredores */
            if (input & MOVE_LEFT) dx = -1;
            else if (input & MOVE_RIGHT) dx = 1;
            else if (input & MOVE_UP) dy = -1;
            else if (input & MOVE_DOWN) dy = 1;
            moving = (dx != 0 || dy != 0) ? 1 : 0;
            if (dx != 0)
                facing = dx;
            if (dx != 0) {
                int nx = hero_fx + dx * 30;
                if (!box_hits_wall(nx / 16 + 2, hero_y + 5, 7, 7))
                    hero_fx = nx;
            }
            if (dy != 0) {
                int ny = hero_fy + dy * 30;
                if (!box_hits_wall(hero_x + 2, ny / 16 + 5, 7, 7))
                    hero_fy = ny;
            }
            hero_x = hero_fx / 16;
            hero_y = hero_fy / 16;
            /* tiro: somente horizontal, para o lado virado */
            if (s == 0 && (input & MOVE_FIRE) &&
                !(prev_input & MOVE_FIRE) && !bullet_active) {
                bullet_active = 1;
                bullet_dir = facing;
                bullet_x = facing > 0 ? hero_x + 11 : hero_x - 5;
                bullet_y = hero_y + 6;
                shots_fired++;
                sfx_start(1);
            }
            if (bullet_active) {
                bullet_x += bullet_dir * 4;
                if (bullet_x < 2 || bullet_x > 120 ||
                    box_hits_wall(bullet_x, bullet_y, 6, 2)) {
                    bullet_active = 0;
                } else {
                    for (i = 0; i < monsters_alive; i++) {
                        if (boxes_overlap(bullet_x, bullet_y, 6, 2,
                                          mon_x[i] + 1, mon_y[i] + 1,
                                          10, 9)) {
                            bullet_active = 0;
                            kill_monster(i);
                            break;
                        }
                    }
                }
            }
            for (i = 0; i < monsters_alive; i++)
                move_monster(i);
            /* chave */
            if (!ch_key_taken[chamber_no] &&
                boxes_overlap(hero_x + 2, hero_y + 5, 7, 7,
                              key_x, key_y, 8, 8)) {
                ch_key_taken[chamber_no] = 1;
                keys_held++;
                add_score(50U);
                sfx_start(2);
                clear_on = 1; clear_x = key_x; clear_y = key_y;
            }
            /* tesouros */
            for (i = 0; i < 2; i++) {
                if (!(ch_tre_mask[chamber_no] & (1 << i)) &&
                    boxes_overlap(hero_x + 2, hero_y + 5, 7, 7,
                                  tre_x[i], tre_y[i], 8, 8)) {
                    ch_tre_mask[chamber_no] |= (unsigned char)(1 << i);
                    treasures_found++;
                    add_score(i ? 1000U : 500U);
                    sfx_start(4);
                    clear_on = 1;
                    clear_x = tre_x[i]; clear_y = tre_y[i];
                }
            }
            /* porta trancada: encostar com chave abre */
            if (!ch_door_open[chamber_no] && keys_held > 0) {
                int dh = door_is_exit ? 24 : 16;
                int dyy = door_is_exit ? GRID_Y + 72 : door_y;
                if (boxes_overlap(hero_x - 2, hero_y, 15, 14,
                                  door_x, dyy, 8, dh)) {
                    ch_door_open[chamber_no] = 1;
                    keys_held--;
                    doors_opened++;
                    add_score(100U);
                    sfx_start(3);
                    if (door_is_exit) {
                        int ty;
                        for (ty = 9; ty <= 11; ty++)
                            wall[ty][COLS - 1] = 0;
                    }
                    door_dirty = 1;
                }
            }
            /* bordas: camara seguinte / anterior */
            if (hero_x >= 112 && hero_y > GRID_Y + 64 &&
                hero_y < GRID_Y + 104) {
                chamber_no++;
                if (chamber_no >= NCHAMBER) {
                    chamber_no = 0;
                    fase++;
                    reset_fase_state();
                    add_score(1000U);
                    sfx_start(7);
                }
                enter_chamber(1);
                break;
            }
            if (hero_x <= 4 && hero_y > GRID_Y + 64 &&
                hero_y < GRID_Y + 104 && chamber_no > 0) {
                chamber_no--;
                enter_chamber(0);
                break;
            }
            if (hero_x < 6) {
                hero_x = 6;
                hero_fx = hero_x * 16;
            }
            /* contato com monstro/morcego: perde vida */
            if (invuln <= 0) {
                int dead = 0;
                for (i = 0; i < monsters_alive; i++)
                    if (boxes_overlap(hero_x + 2, hero_y + 3, 8, 10,
                                      mon_x[i] + 1, mon_y[i] + 1,
                                      10, 9))
                        dead = 1;
                if (dead) {
                    lives--;
                    sfx_start(6);
                    if (lives <= 0)
                        return 0;
                    enter_chamber(1);
                    invuln = 180;
                    break;
                }
            }
        }
        prev_input = input;
        if (invuln > 0)
            invuln--;
        if (spawn_timer > 0)
            spawn_timer--;
        else {
            int maxmon = 2 + fase;
            if (maxmon > MAXMON) maxmon = MAXMON;
            if (monsters_alive < maxmon)
                spawn_monster();
            spawn_timer = 130 - fase * 10;
            if (spawn_timer < 60)
                spawn_timer = 60;
        }
        if (scene_dirty) {
            draw_scene();
            clear_on = 0;
            door_dirty = 0;
        } else {
            if (clear_on) {
                rect_fast(clear_x, clear_y, 8, 8, COL_BLUE);
                clear_on = 0;
            }
            if (door_dirty) {
                draw_door();
                door_dirty = 0;
            }
        }
        draw_entities();
        draw_hud(0);
        sfx_tick(dt);
        frame_no++;
        frame_wait();
    }
}

/* ---------------- titulo e fim de jogo -------------------------- */
static void draw_title(void)
{
    fase = 1;
    chamber_no = 0;
    score = 0; lives = 3; keys_held = 0; treasures_found = 0;
    reset_fase_state();
    setup_chamber();
    draw_scene();
    rect_fast(0, 0, 128, HUD_H, COL_BLUE);
    rect_fast(10, 30, 108, 74, COL_YELLOW);
    rect_fast(12, 32, 104, 70, COL_BLUE);
    draw_text_c(38, "TUTANKHAM", COL_RED, 2);
    draw_text_c(36, "TUTANKHAM", COL_YELLOW, 2);
    draw_text_c(52, "MC-1000", COL_GREEN, 2);
    draw_text_c(68, "PEGUE A CHAVE", COL_YELLOW, 1);
    draw_text_c(84, "TIRO SO HORIZONTAL", COL_GREEN, 1);
    hero_x = 18; hero_y = GRID_Y + 10 * 8 - 3; facing = 1;
    moving = 0; invuln = 0;
    mon_type[0] = MON_MUMMY; mon_x[0] = 88;
    mon_y[0] = GRID_Y + 10 * 8 - 3; mon_dir[0] = -1;
    mon_type[1] = MON_BAT; mon_x[1] = 56;
    mon_y[1] = GRID_Y + 14 * 8; mon_dir[1] = 1;
    monsters_alive = 2;
    bullet_active = 0;
    draw_entities();
    rect_fast(0, 148, 128, 36, COL_BLUE);
    draw_text_c(152, "O P ANDA  Q A SOBE DESCE", COL_GREEN, 1);
    draw_text_c(160, "M OU FOGO ATIRA", COL_GREEN, 1);
    draw_text_c(170, "MARCELO COELHO SILVA", COL_YELLOW, 1);
    if (hi_score > 0) {
        draw_text(30, 178, "RECORDE", COL_GREEN, 1);
        draw_num(62, 178, hi_score, 5, COL_YELLOW);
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
        if ((frame_no & 3) == 0) {      /* anima morcego/heroi */
            erase_entities();
            moving = 1;
            draw_entities();
        }
        if ((frame_no & 15) == 0) {
            rect_fast(8, 184, 112, 7, COL_YELLOW);
            if ((frame_no >> 4) & 1)
                draw_text_c(185, "M TECLADO - FOGO JOYSTICK",
                            COL_RED, 1);
        }
    }
}

static void game_over_screen(void)
{
    int input, prev = 0xFFFF;
    rect_fast(14, 52, 100, 84, COL_YELLOW);
    rect_fast(16, 54, 96, 80, COL_BLUE);
    draw_text_c(64, "FIM DE JOGO", COL_RED, 2);
    draw_text_c(62, "FIM DE JOGO", COL_YELLOW, 2);
    draw_text(30, 86, "PONTOS", COL_GREEN, 1);
    draw_num(58, 86, score, 5, COL_YELLOW);
    draw_text(30, 96, "TESOUROS", COL_GREEN, 1);
    draw_num(66, 96, (unsigned int)treasures_found, 2, COL_YELLOW);
    draw_text(30, 106, "RECORDE", COL_GREEN, 1);
    draw_num(62, 106, hi_score, 5, COL_YELLOW);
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
    frame_no = 0;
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
