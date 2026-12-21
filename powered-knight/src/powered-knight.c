/*
 * POWERED KNIGHT MC-1000 - conversao homebrew para o CCE MC-1000
 * ----------------------------------------------------------------
 * Recriacao ORIGINAL, escrita do zero em C (z88dk, alvo +mc1000),
 * inspirada nas descricoes publicas do Powered Knight (ASCII,
 * 1982), sub-jogo do AX-6 do NEC PC-6001 (Mode 2, 32 KB): acao/
 * aventura de um cavaleiro. As descricoes publicas localizadas
 * sao escassas (titulo, autoria de Junpei Ryotsu, ano e o fato de
 * ser acao/aventura), portanto salas, regras, sprites e sons sao
 * interpretacao original para o hardware do MC-1000. Nenhuma ROM
 * foi baixada e nenhum codigo, desenho ou som do original foi
 * copiado. Conjunto "PC 6001 - PL48 + MC 1000".
 * Credito: Preparado por Marcelo Coelho Silva.
 *
 * EXIGE ROM B + PL48 (48 KB): como o original e Mode 2/32 KB,
 * este titulo pertence ao conjunto PL48 e so deve ser carregado
 * com a expansao PL48 conectada (ROM B incorporada). Nao e titulo
 * da maquina base de 16 KB, ainda que o binario caiba nela.
 *
 * Motor reaproveitado dos portes provados (Freeway/H.E.R.O./
 * Canyon Climber MC-1000): modo de jogo (gaming/TLOAD), pagina
 * 0x0100 reinicializada, placar espelhado, IRQ da ROM nao
 * encadeada, IRQ propria de 368 Hz, matriz direta pelo AY-3-8910
 * com reg7 reescrito a cada varredura, modo de entrada escolhido
 * por quem comeca (M = teclado, fogo = joystick, sem misturar),
 * desenho incremental com save-under, dt compensado.
 *
 * Video CG6 128x192, 4 cores, VRAM 0x8000, porta 0x80=0x98,
 * CSS=0 (verde/amarelo/azul/vermelho): azul do chao de pedra e
 * do HUD, vermelho das paredes e do perigo, amarelo do cavaleiro,
 * da chave e das gemas, verde dos monstros e dos detalhes. CG6
 * vence o RG6/HGR (256x192, 2 cores) porque a aventura pede cor
 * para separar de relance parede, porta, chave, gema e monstro;
 * em 2 cores tudo viraria silhueta. Sem duvida real CG6 x RG6.
 *
 * Jogo: 4 salas do castelo em ciclo, cada volta um nivel mais
 * rapido. Em cada sala, pegue a chave, recolha as gemas de poder
 * (aumentam o poder da espada e pontuam) e saia pela porta do
 * topo. Monstros (gosma, morcego, esqueleto) perseguem ou
 * patrulham; a espada (fogo/M) golpeia na direcao olhada.
 * Encostar em monstro tira energia; sem energia, perde vida.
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
#define HERO_W      12
#define HERO_H      14
#define NROOM       4
#define NMON        4
#define NGEM        3
#define MAXBLOCK    6

static void plot(int x, int y, unsigned char c);
static void rect_fast(int x, int y, int w, int h, unsigned char c);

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
    {'W', {5,5,7,7,5}}, {'X', {5,5,2,5,5}}, {'Z', {7,1,2,4,7}},
    {'/', {1,1,2,4,4}}, {'+', {0,2,7,2,0}},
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



/* sprites originais (mascara+dados, 2bpp CG6) */
static const unsigned char spr_knight1[] = { 0x00,0x00,0xFC,0xFC,0x00,0x00,0x03,0x03,0xFF,0xFF,0x00,0x00,0x03,0x01,0xFF,0x55,0x00,0x00,0x0F,0x05,0xFF,0x55,0xC0,0x40,0x0F,0x04,0xFF,0x54,0xC0,0x40,0x0F,0x05,0xFF,0x55,0xC0,0x40,0x03,0x01,0xFF,0x55,0x00,0x00,0x3F,0x3C,0xFF,0x00,0xF0,0xF0,0x3F,0x3C,0xFF,0x44,0xF0,0xF0,0x0F,0x0C,0xFF,0x00,0xC0,0xC0,0x03,0x00,0xFF,0x00,0x00,0x00,0x03,0x00,0xCF,0x00,0x00,0x00,0x03,0x00,0xCF,0x00,0x00,0x00,0x0F,0x05,0xCF,0x45,0xC0,0x40 }; /* 12x14 wb=3 */
static const unsigned char spr_knight2[] = { 0x00,0x00,0xFC,0xFC,0x00,0x00,0x03,0x03,0xFF,0xFF,0x00,0x00,0x03,0x01,0xFF,0x55,0x00,0x00,0x0F,0x05,0xFF,0x55,0xC0,0x40,0x0F,0x04,0xFF,0x54,0xC0,0x40,0x0F,0x05,0xFF,0x55,0xC0,0x40,0x03,0x01,0xFF,0x55,0x00,0x00,0x3F,0x3C,0xFF,0x00,0xF0,0xF0,0x3F,0x3C,0xFF,0x44,0xF0,0xF0,0x0F,0x0C,0xFF,0x00,0xC0,0xC0,0x03,0x00,0xFF,0x00,0x00,0x00,0x0F,0x00,0x03,0x00,0xC0,0x00,0x0F,0x00,0x03,0x00,0xC0,0x00,0x3F,0x15,0x03,0x01,0xF0,0x50 }; /* 12x14 wb=3 */
static const unsigned char spr_slime[] = { 0x00,0x00,0x00,0x00,0x00,0x00,0x03,0x00,0xFF,0x00,0xC0,0x00,0x0F,0x00,0xFF,0x00,0xF0,0x00,0x3F,0x03,0xFF,0x00,0xFC,0xC0,0x3F,0x00,0xFF,0x00,0xFC,0x00,0xFF,0x00,0xFF,0x00,0xFF,0x00,0xFF,0x04,0xFF,0x00,0xFF,0x10,0xFF,0x00,0xFF,0x00,0xFF,0x00,0x3F,0x00,0xFF,0x00,0xFC,0x00,0x0F,0x00,0x3C,0x00,0xF0,0x00 }; /* 12x10 wb=3 */
static const unsigned char spr_bat[] = { 0xF0,0xF0,0x00,0x00,0x0F,0x0F,0xFC,0xFC,0x00,0x00,0x3F,0x3F,0x3F,0x3F,0x3C,0x00,0xFC,0xFC,0x0F,0x0F,0xFF,0x00,0xF0,0xF0,0x03,0x00,0xFF,0xC3,0xC0,0x00,0x03,0x00,0xFF,0x00,0xC0,0x00,0x00,0x00,0xFF,0x14,0x00,0x00,0x00,0x00,0xFF,0x00,0x00,0x00,0x03,0x00,0xC3,0x00,0xC0,0x00 }; /* 12x9 wb=3 */
static const unsigned char spr_skeleton[] = { 0x03,0x01,0xFF,0x55,0xC0,0x40,0x0F,0x05,0xFF,0x55,0xF0,0x50,0x0F,0x06,0xFF,0x96,0xF0,0x90,0x0F,0x05,0xFF,0x55,0xF0,0x50,0x03,0x01,0xFF,0x99,0x00,0x00,0x00,0x00,0xFF,0x55,0x00,0x00,0x33,0x11,0xFF,0x55,0xCC,0x44,0x3C,0x14,0xFF,0x7D,0x3C,0x14,0x00,0x00,0xFF,0x55,0x00,0x00,0x03,0x01,0xC3,0x41,0xC0,0x40,0x03,0x01,0xC3,0x41,0xC0,0x40,0x0F,0x05,0xC3,0x41,0xF0,0x50 }; /* 12x12 wb=3 */
static const unsigned char spr_gem[] = { 0x0F,0x05,0x00,0x00,0x3F,0x1F,0xC0,0x40,0xFF,0x7F,0xF0,0xD0,0x3F,0x1F,0xC0,0x40,0x0F,0x05,0x00,0x00,0x0F,0x05,0x00,0x00 }; /* 6x6 wb=2 */
static const unsigned char spr_key[] = { 0x3C,0x14,0x00,0x00,0x00,0x00,0xC3,0x41,0x3F,0x15,0xFC,0x54,0xC3,0x41,0xFC,0x54,0xCC,0x44,0x3C,0x14,0x00,0x00,0x00,0x00 }; /* 12x4 wb=3 */
static const unsigned char spr_sword[] = { 0x00,0x00,0x00,0x00,0x0F,0x05,0x00,0x00,0x00,0x00,0x3F,0x15,0xFF,0xFF,0xFF,0x55,0xF0,0x50,0xFF,0xFF,0xFF,0x55,0xF0,0x50,0x00,0x00,0x00,0x00,0x3F,0x15,0x00,0x00,0x00,0x00,0x0F,0x05 }; /* 12x6 wb=3 */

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
 * Canal A: efeitos. Ruido no canal C: golpe de espada.
 * Mixer 0x5C: IOA saida (bit6=1), IOB entrada (bit7=0), tom A
 * ligado, tons B/C desligados, ruido so no C. A varredura da
 * matriz reescreve este mesmo valor no reg7. */
static int sfx_frames;
static int sfx_kind; /*1 espada 2 gema 3 dano 4 morte
                        5 monstro morre 6 sala vencida 7 chave*/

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

/* ---------------- estado exposto (smoke test le pelo.map) ------- */
int hero_x, hero_y;
int screen_no;                  /* sala 0..3 */
int level_no;
unsigned int score;
int lives;
int hero_state;                 /* 0 livre, 1 golpeando */
int swings_count;
int kills_count;
int deaths_count;
int screens_cleared;
int gems_found;
int keys_found;
int has_key;
int power_level;
int energy;
int hazard_speed;               /* velocidade dos monstros x10 */
int mon_x[NMON], mon_y[NMON], mon_on[NMON], mon_hp[NMON];
int invuln;

static unsigned int hi_score;
static int facing;              /* 0 dir, 1 esq, 2 cima, 3 baixo */
static int frame_no;
static int drawn_screen;
static int run_anim;
static int rng_state;
static int swing_timer;
static int mon_dir[NMON], mon_kind[NMON], mon_phase[NMON];
static int gem_x[NGEM], gem_y[NGEM], gem_on[NGEM];
static int key_x, key_y, key_on;

/* blocos internos de cada sala: x,y,w,h (0 = fim) */
static const unsigned char block_data[NROOM][MAXBLOCK][4] = {
    {{28,52,28,8},{72,52,28,8},{28,116,28,8},{72,116,28,8},{52,84,24,8},{0,0,0,0}},
    {{20,44,8,44},{100,44,8,44},{20,124,8,44},{100,124,8,44},{44,84,40,8},{0,0,0,0}},
    {{16,64,40,8},{72,64,40,8},{16,132,40,8},{72,132,40,8},{60,88,8,32},{0,0,0,0}},
    {{32,40,64,8},{32,152,64,8},{16,84,32,8},{80,84,32,8},{56,96,16,16},{0,0,0,0}}
};
/* monstros: x,y,kind (0 gosma patrulha, 1 morcego rapido, 2 esqueleto persegue) */
static const unsigned char mon_data[NROOM][NMON][3] = {
    {{20,32,0},{96,32,0},{20,150,1},{96,150,2}},
    {{56,32,1},{56,150,2},{20,96,0},{96,96,0}},
    {{20,32,2},{96,32,1},{20,150,0},{96,150,2}},
    {{16,24,1},{100,24,1},{16,158,2},{100,158,2}}
};
static const unsigned char gem_data[NROOM][NGEM][2] = {
    {{12,24},{110,24},{12,160}},
    {{12,160},{110,160},{58,24}},
    {{58,24},{12,96},{110,96}},
    {{12,60},{110,60},{58,120}}
};
static const unsigned char key_data[NROOM][2] = {
    {58,24},{12,24},{110,160},{58,160}
};

/* save-under: 0 heroi, 1-4 monstros, 5 espada */
#define NSAVE 6
static unsigned char save_mem[6 * 64];
static unsigned char *save_buf[NSAVE] = {
    save_mem, save_mem + 64, save_mem + 128,
    save_mem + 192, save_mem + 256, save_mem + 320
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
    const unsigned char *src = save_buf[slot];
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

static void add_score(int points)
{
    score = (unsigned int)((int)score + points);
    if (score > 60000U)
        score = 60000U;
}

static void mirror_score(void)
{
    *(volatile unsigned char *)0x0123 =
        (unsigned char)(score / 100 > 255 ? 255 : score / 100);
    *(volatile unsigned char *)0x0124 =
        (unsigned char)(hi_score / 100 > 255 ? 255 : hi_score / 100);
}

static int boxes_overlap(int x1, int y1, int w1, int h1,
                         int x2, int y2, int w2, int h2)
{
    if (x1 + w1 <= x2) return 0;
    if (x2 + w2 <= x1) return 0;
    if (y1 + h1 <= y2) return 0;
    if (y2 + h2 <= y1) return 0;
    return 1;
}

/* colide com parede externa ou bloco? porta do topo: x 56..72 */
static int hits_wall(int x, int y, int w, int h, int is_hero)
{
    int i;
    if (x < 6) return 1;
    if (x + w > 122) return 1;
    if (y + h > 186) return 1;
    if (y < 22) {
        if (is_hero) {
            if (has_key) {
                if (x >= 56) {
                    if (x + w <= 72)
                        return 0;   /* porta aberta */
                }
            }
        }
        return 1;
    }
    for (i = 0; i < MAXBLOCK; i++) {
        int bw = block_data[screen_no][i][2];
        if (bw == 0)
            break;
        if (boxes_overlap(x, y, w, h,
                          block_data[screen_no][i][0],
                          block_data[screen_no][i][1], bw,
                          block_data[screen_no][i][3]))
            return 1;
    }
    return 0;
}

static void setup_room(void)
{
    int i;
    for (i = 0; i < NMON; i++) {
        mon_x[i] = mon_data[screen_no][i][0];
        mon_y[i] = mon_data[screen_no][i][1];
        mon_kind[i] = mon_data[screen_no][i][2];
        mon_dir[i] = 1;
        mon_phase[i] = i * 17;
        mon_on[i] = 1;
        mon_hp[i] = 1;
        if (mon_kind[i] == 2)
            mon_hp[i] = 2;
        if (level_no > 2) {
            if (mon_kind[i] == 2)
                mon_hp[i] = 3;
        }
    }
    for (i = 0; i < NGEM; i++) {
        gem_x[i] = gem_data[screen_no][i][0];
        gem_y[i] = gem_data[screen_no][i][1];
        gem_on[i] = 1;
    }
    key_x = key_data[screen_no][0];
    key_y = key_data[screen_no][1];
    key_on = 1;
    has_key = 0;
    hero_x = 58;
    hero_y = 164;
    facing = 2;
    swing_timer = 0;
    hero_state = 0;
    hazard_speed = 10 + (level_no - 1) * 3 + screen_no;
    if (hazard_speed > 24)
        hazard_speed = 24;
    drawn_screen = -1;
}

/* ---------------- HUD e cena ---------------- */
static int hud_score, hud_lives, hud_scr, hud_level, hud_energy,
           hud_power, hud_key;

static void draw_hud(int force)
{
    int i;
    if (force) {
        rect_fast(0, 0, 128, HUD_H, COL_BLUE);
        rect_fast(0, HUD_H - 1, 128, 1, COL_GREEN);
        draw_text(2, 2, "PONTOS", COL_GREEN, 1);
        draw_text(2, 8, "SALA", COL_GREEN, 1);
        draw_text(62, 2, "VIDAS", COL_GREEN, 1);
        draw_text(62, 8, "NIVEL", COL_GREEN, 1);
        hud_score = hud_lives = hud_scr = hud_level = -1;
        hud_energy = hud_power = hud_key = -1;
    }
    if ((int)score != hud_score) {
        hud_score = (int)score;
        rect_fast(28, 2, 20, 5, COL_BLUE);
        draw_num(28, 2, score, 5, COL_YELLOW);
        mirror_score();
    }
    if (screen_no != hud_scr) {
        hud_scr = screen_no;
        rect_fast(20, 8, 24, 5, COL_BLUE);
        draw_num(20, 8, screen_no + 1, 1, COL_YELLOW);
        draw_text(26, 8, "DE 4", COL_GREEN, 1);
    }
    if (lives != hud_lives) {
        hud_lives = lives;
        rect_fast(86, 1, 24, 6, COL_BLUE);
        for (i = 0; i < lives; i++) {
            if (i < 4) {
                rect_fast(86 + i * 6, 2, 4, 2, COL_YELLOW);
                rect_fast(86 + i * 6, 4, 4, 2, COL_RED);
            }
        }
    }
    if (level_no != hud_level) {
        hud_level = level_no;
        rect_fast(86, 8, 12, 5, COL_BLUE);
        draw_num(86, 8, level_no, 2, COL_YELLOW);
    }
    if (energy != hud_energy) {
        hud_energy = energy;
        rect_fast(100, 2, 26, 5, COL_BLUE);
        for (i = 0; i < energy; i++) {
            if (i < 6)
                rect_fast(100 + i * 4, 2, 3, 4, COL_RED);
        }
    }
    if (power_level != hud_power) {
        hud_power = power_level;
        rect_fast(100, 8, 26, 5, COL_BLUE);
        draw_text(100, 8, "P", COL_GREEN, 1);
        draw_num(105, 8, power_level, 2, COL_YELLOW);
    }
    if (has_key != hud_key) {
        hud_key = has_key;
        rect_fast(46, 8, 14, 5, COL_BLUE);
        if (has_key)
            draw_text(46, 8, "CHAVE", COL_YELLOW, 1);
    }
}

/* cena inteira: so na troca de sala (transicao) */
static void draw_scene(void)
{
    int i, x, y;
    rect_fast(0, HUD_H, 128, 192 - HUD_H, COL_BLUE);
    /* chao de pedra: pontos verdes esparsos */
    for (y = 26; y < 186; y += 16)
        for (x = 10 + ((y >> 4) & 1) * 8; x < 120; x += 16)
            rect_fast(x, y, 3, 2, COL_GREEN);
    /* paredes */
    rect_fast(0, HUD_H, 128, 8, COL_RED);
    rect_fast(0, 186, 128, 6, COL_RED);
    rect_fast(0, HUD_H, 6, 192 - HUD_H, COL_RED);
    rect_fast(122, HUD_H, 6, 192 - HUD_H, COL_RED);
    for (x = 0; x < 128; x += 8)
        rect_fast(x, HUD_H, 1, 8, COL_YELLOW);
    /* porta do topo */
    rect_fast(56, HUD_H, 16, 8, COL_YELLOW);
    rect_fast(58, HUD_H + 1, 12, 7, COL_BLUE);
    if (!has_key) {
        rect_fast(62, HUD_H + 2, 4, 4, COL_YELLOW);
    }
    /* blocos */
    for (i = 0; i < MAXBLOCK; i++) {
        int bw = block_data[screen_no][i][2];
        if (bw == 0)
            break;
        rect_fast(block_data[screen_no][i][0],
                  block_data[screen_no][i][1], bw,
                  block_data[screen_no][i][3], COL_RED);
        rect_fast(block_data[screen_no][i][0],
                  block_data[screen_no][i][1], bw, 2, COL_YELLOW);
    }
    /* gemas e chave fazem parte da cena; somem ao pegar */
    for (i = 0; i < NGEM; i++)
        if (gem_on[i])
            blit_sprite(gem_x[i], gem_y[i], 2, 6, spr_gem, 0);
    if (key_on)
        blit_sprite(key_x, key_y, 3, 4, spr_key, 0);
    draw_hud(1);
    drawn_screen = screen_no;
    for (i = 0; i < NSAVE; i++)
        save_on[i] = 0;
}

static void erase_entities(void)
{
    int i;
    for (i = NSAVE - 1; i >= 0; i--)
        restore_under(i);
}

static void draw_entities(void)
{
    int i;
    for (i = 0; i < NMON; i++) {
        if (!mon_on[i])
            continue;
        if (mon_kind[i] == 0) {
            save_under(1 + i, mon_x[i], mon_y[i], 10);
            blit_sprite(mon_x[i], mon_y[i], 3, 10, spr_slime,
                        mon_dir[i] < 0);
        } else if (mon_kind[i] == 1) {
            save_under(1 + i, mon_x[i], mon_y[i], 9);
            blit_sprite(mon_x[i], mon_y[i], 3, 9, spr_bat,
                        mon_dir[i] < 0);
        } else {
            save_under(1 + i, mon_x[i], mon_y[i], 12);
            blit_sprite(mon_x[i], mon_y[i], 3, 12, spr_skeleton,
                        mon_dir[i] < 0);
        }
    }
    if (swing_timer > 0) {
        int sx = hero_x, sy = hero_y + 4;
        if (facing == 0) sx = hero_x + 10;
        if (facing == 1) sx = hero_x - 10;
        if (facing == 2) { sx = hero_x; sy = hero_y - 8; }
        if (facing == 3) { sx = hero_x; sy = hero_y + 12; }
        save_under(5, sx, sy, 6);
        blit_sprite(sx, sy, 3, 6, spr_sword, facing == 1);
    }
    if (invuln > 0) {
        if ((frame_no & 2) != 0)
            return;                 /* pisca */
    }
    save_under(0, hero_x, hero_y, HERO_H);
    blit_sprite(hero_x, hero_y, 3, HERO_H,
                run_anim ? spr_knight1 : spr_knight2,
                facing == 1);
}

/* ---------------- logica ---------------- */
static void hurt_hero(void)
{
    if (invuln > 0)
        return;
    energy--;
    invuln = 60;
    sfx_start(3);
    if (energy <= 0) {
        lives--;
        deaths_count++;
        sfx_start(4);
        energy = 5;
        hero_x = 58;
        hero_y = 164;
        invuln = 90;
    }
}

static void update_monsters(int dt)
{
    int i;
    for (i = 0; i < NMON; i++) {
        int step, nx, ny;
        if (!mon_on[i])
            continue;
        mon_phase[i] += dt;
        step = 0;
        if (mon_kind[i] == 1) {
            if ((mon_phase[i] & 1) == 0)
                step = 1;           /* morcego: rapido */
        } else {
            if (mon_phase[i] >= 3) {
                mon_phase[i] = 0;
                step = 1;
            }
        }
        if (level_no > 1) {
            if ((frame_no & 7) == 0)
                step = 1;
        }
        if (!step)
            continue;
        nx = mon_x[i];
        ny = mon_y[i];
        if (mon_kind[i] == 0) {
            /* gosma patrulha na horizontal */
            nx += mon_dir[i];
            if (hits_wall(nx, ny, 12, 10, 0)) {
                mon_dir[i] = -mon_dir[i];
                nx = mon_x[i] + mon_dir[i];
            }
        } else {
            /* morcego e esqueleto perseguem (eixo maior) */
            int dx = hero_x - mon_x[i];
            int dy = hero_y - mon_y[i];
            int adx = dx < 0 ? -dx : dx;
            int ady = dy < 0 ? -dy : dy;
            if (adx >= ady) {
                if (dx > 0) { nx++; mon_dir[i] = 1; }
                if (dx < 0) { nx--; mon_dir[i] = -1; }
            } else {
                if (dy > 0) ny++;
                if (dy < 0) ny--;
            }
            if (hits_wall(nx, ny, 12, 12, 0)) {
                /* tenta o outro eixo */
                nx = mon_x[i];
                ny = mon_y[i];
                if (dy > 0) ny++;
                if (dy < 0) ny--;
                if (hits_wall(nx, ny, 12, 12, 0)) {
                    nx = mon_x[i];
                    ny = mon_y[i];
                }
            }
        }
        mon_x[i] = nx;
        mon_y[i] = ny;
    }
}

static void sword_hit(void)
{
    int i, sx = hero_x, sy = hero_y;
    if (facing == 0) { sx = hero_x + 10; sy = hero_y + 2; }
    if (facing == 1) { sx = hero_x - 12; sy = hero_y + 2; }
    if (facing == 2) { sx = hero_x; sy = hero_y - 10; }
    if (facing == 3) { sx = hero_x; sy = hero_y + 12; }
    for (i = 0; i < NMON; i++) {
        if (!mon_on[i])
            continue;
        if (boxes_overlap(sx, sy, 14, 12, mon_x[i], mon_y[i],
                          12, 12)) {
            mon_hp[i] -= power_level;
            if (mon_hp[i] <= 0) {
                mon_on[i] = 0;
                kills_count++;
                add_score(100);
                sfx_start(5);
            } else {
                /* empurra o monstro */
                if (facing == 0) mon_x[i] += 6;
                if (facing == 1) mon_x[i] -= 6;
                if (facing == 2) mon_y[i] -= 6;
                if (facing == 3) mon_y[i] += 6;
                if (hits_wall(mon_x[i], mon_y[i], 12, 12, 0)) {
                    if (facing == 0) mon_x[i] -= 6;
                    if (facing == 1) mon_x[i] += 6;
                    if (facing == 2) mon_y[i] += 6;
                    if (facing == 3) mon_y[i] -= 6;
                }
                sfx_start(1);
            }
        }
    }
}

static int update_hero(int input, int fire_edge, int dt)
{
    int nx = hero_x, ny = hero_y, moved = 0;
    int step = 2 * dt;
    if (input & MOVE_LEFT)  { nx -= step; facing = 1; }
    if (input & MOVE_RIGHT) { nx += step; facing = 0; }
    if (!hits_wall(nx, hero_y, HERO_W, HERO_H, 1)) {
        if (nx != hero_x)
            moved = 1;
        hero_x = nx;
    }
    if (input & MOVE_UP)   { ny -= step; facing = 2; }
    if (input & MOVE_DOWN) { ny += step; facing = 3; }
    if (!hits_wall(hero_x, ny, HERO_W, HERO_H, 1)) {
        if (ny != hero_y)
            moved = 1;
        hero_y = ny;
    }
    if (moved) {
        if ((frame_no & 3) == 0)
            run_anim = run_anim ? 0 : 1;
    }
    if (fire_edge) {
        if (swing_timer == 0) {
            swing_timer = 8;
            hero_state = 1;
            swings_count++;
            sfx_start(1);
            sword_hit();
        }
    }
    if (swing_timer > 0) {
        swing_timer -= dt;
        if (swing_timer <= 0) {
            swing_timer = 0;
            hero_state = 0;
        }
    }
    /* porta: saiu pelo topo com a chave */
    if (has_key) {
        if (hero_y < 16)
            return 1;
    }
    return 0;
}

static void check_pickups(void)
{
    int i;
    for (i = 0; i < NGEM; i++) {
        if (!gem_on[i])
            continue;
        if (boxes_overlap(hero_x, hero_y, HERO_W, HERO_H,
                          gem_x[i], gem_y[i], 6, 6)) {
            gem_on[i] = 0;
            gems_found++;
            add_score(200);
            sfx_start(2);
            if ((gems_found % 3) == 0) {
                power_level++;
                if (power_level > 5)
                    power_level = 5;
            }
            rect_fast(gem_x[i], gem_y[i], 6, 6, COL_BLUE);
        }
    }
    if (key_on) {
        if (boxes_overlap(hero_x, hero_y, HERO_W, HERO_H,
                          key_x, key_y, 12, 4)) {
            key_on = 0;
            has_key = 1;
            keys_found++;
            add_score(150);
            sfx_start(7);
            rect_fast(key_x, key_y, 12, 4, COL_BLUE);
            rect_fast(58, HUD_H + 1, 12, 7, COL_BLUE); /* porta abre */
        }
    }
}

static void check_monster_touch(void)
{
    int i;
    for (i = 0; i < NMON; i++) {
        if (!mon_on[i])
            continue;
        if (boxes_overlap(hero_x + 2, hero_y + 2, 8, 10,
                          mon_x[i] + 2, mon_y[i] + 2, 8, 8))
            hurt_hero();
    }
}

static void play_game(void)
{
    int input, prev = 0xFFFF;
    unsigned int last_tick;
    score = 0;
    lives = 3;
    energy = 5;
    power_level = 1;
    screen_no = 0;
    level_no = 1;
    swings_count = 0;
    kills_count = 0;
    deaths_count = 0;
    screens_cleared = 0;
    gems_found = 0;
    keys_found = 0;
    invuln = 0;
    rng_state = (int)(ticks & 0x7FFF) + 12345;
    setup_room();
    draw_scene();
    draw_entities();
    last_tick = ticks;
    while (lives > 0) {
        int dt, fire_edge, exited;
        frame_wait();
        frame_no++;
        dt = (int)(ticks - last_tick) / 12;
        last_tick = ticks;
        if (dt < 1) dt = 1;
        if (dt > 3) dt = 3;
        input = read_input();
        fire_edge = 0;
        if (input & MOVE_FIRE) {
            if (!(prev & MOVE_FIRE))
                fire_edge = 1;
        }
        prev = input;
        erase_entities();
        exited = update_hero(input, fire_edge, dt);
        update_monsters(dt);
        check_pickups();
        check_monster_touch();
        if (invuln > 0)
            invuln -= dt;
        sfx_tick(dt);
        if (exited) {
            screens_cleared++;
            add_score(500 + (level_no - 1) * 100);
            sfx_start(6);
            screen_no++;
            if (screen_no >= NROOM) {
                screen_no = 0;
                level_no++;
                energy = 5;
            }
            setup_room();
            invuln = 60;
            draw_scene();
        } else if (drawn_screen != screen_no) {
            draw_scene();
        }
        draw_entities();
        draw_hud(0);
        /* teste pode trocar de sala por poke: detecta e repinta */
        if (drawn_screen != screen_no) {
            setup_room();
            draw_scene();
            draw_entities();
        }
    }
    sound_off();
}

static void draw_title(void)
{
    screen_no = 0;
    level_no = 1;
    score = 0;
    lives = 3;
    energy = 5;
    power_level = 1;
    setup_room();
    {
        int i;
        for (i = 0; i < NMON; i++)
            mon_on[i] = 0;      /* titulo sem monstros */
    }
    draw_scene();
    rect_fast(0, 0, 128, HUD_H, COL_BLUE);
    rect_fast(10, 16, 108, 50, COL_BLUE);
    draw_text_c(20, "POWERED", COL_RED, 3);
    draw_text_c(18, "POWERED", COL_YELLOW, 3);
    draw_text_c(38, "KNIGHT", COL_RED, 3);
    draw_text_c(36, "KNIGHT", COL_YELLOW, 3);
    draw_text_c(54, "MC-1000 PL48", COL_GREEN, 1);
    hero_x = 58;
    hero_y = 100;
    facing = 0;
    invuln = 0;
    run_anim = 1;
    swing_timer = 0;
    draw_entities();
    rect_fast(0, 126, 128, 60, COL_BLUE);
    draw_text_c(130, "PEGUE A CHAVE E SAIA", COL_YELLOW, 1);
    draw_text_c(139, "PELA PORTA DO TOPO", COL_YELLOW, 1);
    draw_text_c(148, "GEMAS DAO PODER A ESPADA", COL_GREEN, 1);
    draw_text_c(157, "O P Q A MOVE - M ESPADA", COL_GREEN, 1);
    if (hi_score > 0) {
        draw_text(30, 168, "RECORDE", COL_GREEN, 1);
        draw_num(62, 168, hi_score, 5, COL_YELLOW);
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
        if ((frame_no & 7) == 0) {
            erase_entities();
            update_monsters(1);
            draw_entities();
        }
        if ((frame_no & 15) == 0) {
            rect_fast(8, 180, 112, 7, COL_BLUE);
            if ((frame_no >> 4) & 1)
                draw_text_c(181, "M TECLADO - FOGO JOYSTICK",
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
    draw_text(26, 96, "SALAS", COL_GREEN, 1);
    draw_num(54, 96, screens_cleared, 2, COL_YELLOW);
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
