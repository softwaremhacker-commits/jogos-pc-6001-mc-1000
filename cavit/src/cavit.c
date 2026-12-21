/*
 * CAVIT MC-1000 - conversao homebrew para o CCE MC-1000
 * ----------------------------------------------------------------
 * EXIGE ROM B + EXPANSAO PL48 (48 KB de RAM). Nao roda no
 * MC-1000 base de 16 KB nem so com a ROM A: o binario passa de
 * 16 KB de proposito, para caber o escopo maior (12 cavernas,
 * 4 tipos de inimigo, particulas, linha de baixo no AY, telas
 * de ajuda rotativas e final). Conjunto "PC 6001 - PL48 +
 * MC 1000", pedido de Marcelo Coelho Silva em 2026-12-18.
 *
 * Recriacao ORIGINAL, escrita do zero em C (z88dk, alvo
 * +mc1000), das regras publicamente descritas de Cavit
 * (homebrew de Inufuto para o NEC PC-6001 de 32 KB): cavar
 * tuneis debaixo da terra para recolher TODOS os baus de
 * tesouro enterrados, contra o relogio, desviando dos
 * monstros subterraneos; derrubar as grandes pedras sobre os
 * inimigos e opcional, mas rende pontos (e combos). Nenhuma
 * ROM foi baixada e nenhum codigo, desenho ou som do original
 * foi copiado: cavernas, sprites e sons sao originais, feitos
 * para o hardware do MC-1000.
 * Credito: Preparado por Marcelo Coelho Silva.
 *
 * Motor reaproveitado dos portes provados (Freeway/H.E.R.O./
 * Pitfall!/Canyon Climber MC-1000):
 *  - Modo de jogo do MC-1000: fita principal -subtype=gaming
 *    (TLOAD, origem 0x0100, entrada 0x0200), pagina de
 *    variaveis 0x0100-0x01FF reinicializada na partida, placar
 *    espelhado em MC_SCOREA/MC_SCOREB e IRQ da ROM NAO
 *    encadeada. Codigo/dados/BSS abaixo de 0x8000 (a janela
 *    da VRAM); a PL48 da os 48 KB.
 *  - MC6847 em CG6: 128x192, 4 cores, VRAM em 0x8000, porta
 *    0x80 = 0x98 (CSS=0: verde/amarelo/azul/vermelho). CSS=0 e
 *    o certo debaixo da terra: vermelho e a terra, azul e o
 *    tunel cavado, amarelo sao os baus e as pedras e verde e
 *    o cavador e a grama da superficie. O CSS=1 (buff/ciano/
 *    magenta/laranja) daria terra magenta e tiraria o azul do
 *    tunel e o verde, as cores que separam cavado de nao
 *    cavado de relance. O RG6/HGR (256x192, 2 cores) foi
 *    descartado: a grade de celulas pede cor, nao resolucao.
 *  - Desenho incremental: a caverna e desenhada uma vez por
 *    nivel/transicao; dentro do nivel so a celula cavada e
 *    redesenhada e as entidades usam save-under (bytes da
 *    VRAM sob o sprite guardados e restaurados).
 *  - AY-3-8910 direto, reg7 reescrito a cada varredura da
 *    matriz (0x58: tom A = efeitos, tom B = linha de baixo,
 *    ruido no C, IOA saida, IOB entrada).
 *  - Joystick 1 em paralelo a linha Y1 (sobe=I, desce=Q,
 *    esquerda=Y, direita=1, fogo=9). Quem comeca escolhe o
 *    modo: fogo = joystick (Q desce); M/espaco = teclado
 *    (Q sobe, A desce, O/P lados). Sem isso Q geraria
 *    sobe+desce e cancelaria. Nao misture os modos.
 *  - IRQ propria de 368 Hz so contando ticks; movimento
 *    compensado por dt (passos por quadro).
 *
 * Controles: O/P ou joystick esquerda/direita; Q/I/cima sobe,
 * A/baixo desce; cavar e andar contra a terra. Fogo/M/espaco
 * pausa. No titulo, O/P (ou esquerda/direita) escolhe a
 * dificuldade e M/fogo comeca.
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

#define COLS 16
#define ROWS 14
#define CELL_W 8
#define CELL_H 12
#define TOP_Y 24            /* HUD 14 + superficie 10 */
#define NLEVEL 12
#define MAXENEMY 6
#define MAXROCK 8
#define MAXPART 24

#define CELL_SOIL 0
#define CELL_TUNNEL 1
#define CELL_CHEST 2
#define CELL_ROCK 3
#define CELL_BEDROCK 4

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
    {'W', {5,5,7,7,5}}, {'X', {5,2,2,2,5}}, {'Z', {7,1,2,4,7}},
    {0, {0,0,0,0,0}}
};

static const struct glyph *glyph_cache[96];
static void draw_text(int x, int y, const char *s, unsigned char c, int scale)
{
    int r, col;
    const struct glyph *g;
    for (; *s; s++) {
        if (*s >= 32 && *s < 128 && glyph_cache[*s - 32]) {
            g = glyph_cache[*s - 32];
        } else {
            g = font;
            while (g->ch && g->ch != *s) g++;
            if (*s >= 32 && *s < 128)
                glyph_cache[*s - 32] = g;
        }
        if (scale == 1) {
            /* direto na VRAM: 3 pixels de 2 bits em 2 bytes */
            if (x >= 0 && x < 125 && y >= 0 && y < 188) {
                int shift = (x & 3) * 2;
                unsigned char *dst = (unsigned char *)
                    (0x8000 + y * 32 + (x >> 2));
                for (r = 0; r < 5; r++, dst += 32) {
                    unsigned int mask = 0, data = 0;
                    unsigned char bits = g->rows[r];
                    if (bits & 4) {
                        mask |= 0xC000;
                        data |= (unsigned int)c << 14;
                    }
                    if (bits & 2) {
                        mask |= 0x3000;
                        data |= (unsigned int)c << 12;
                    }
                    if (bits & 1) {
                        mask |= 0x0C00;
                        data |= (unsigned int)c << 10;
                    }
                    mask >>= shift;
                    data >>= shift;
                    dst[0] = (unsigned char)
                        ((dst[0] & ~(mask >> 8)) | (data >> 8));
                    dst[1] = (unsigned char)
                        ((dst[1] & ~(mask & 0xFF)) | (data & 0xFF));
                }
            }
        } else {
            for (r = 0; r < 5; r++)
                for (col = 0; col < 3; col++)
                    if (g->rows[r] & (4 >> col))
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


/* sprites originais 8x12 (mascara+dados, 2bpp CG6, wb=2) */
static const unsigned char spr_hero1[] = { 0x0F,0x05,0xF0,0x50,0x3F,0x15,0xFC,0x54,0xFF,0x50,0xFF,0x05,0x0F,0x07,0xF0,0xD0,0x3F,0x00,0xFC,0x00,0xFF,0x05,0xFF,0x50,0xCF,0x00,0xF3,0x00,0x0F,0x00,0xF0,0x00,0x0C,0x00,0x30,0x00,0x0C,0x00,0x30,0x00,0x3C,0x3C,0x3C,0x3C,0xFC,0xFC,0x3F,0x3F };
static const unsigned char spr_hero2[] = { 0x0F,0x05,0xF0,0x50,0x3F,0x15,0xFC,0x54,0xFF,0x50,0xFF,0x05,0x0F,0x07,0xF0,0xD0,0x3F,0x00,0xFC,0x00,0xFF,0x05,0xFF,0x50,0x3F,0x00,0xF3,0x00,0x0F,0x00,0xF0,0x00,0x3C,0x00,0x3C,0x00,0x30,0x00,0x0C,0x00,0xF0,0xF0,0x0F,0x0F,0xFC,0xFC,0x3F,0x3F };
static const unsigned char spr_enemy0[] = { 0x3C,0x3C,0x3C,0x3C,0xFF,0xFF,0xFF,0xFF,0xFF,0xD7,0xFF,0xD7,0xFF,0xDB,0xFF,0xE7,0xFF,0xFF,0xFF,0xFF,0x3F,0x3F,0xFC,0xFC,0xCF,0xCF,0xF3,0xF3,0x0F,0x0F,0xF0,0xF0,0x33,0x33,0xCC,0xCC,0xC3,0xC3,0xC3,0xC3,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00 };
static const unsigned char spr_enemy1[] = { 0x0F,0x00,0xF0,0x00,0x3F,0x00,0xFC,0x00,0xFF,0x05,0xFF,0x00,0xFF,0x06,0xFF,0x00,0xFF,0x00,0xFF,0x07,0x3F,0x00,0xFC,0x00,0xFF,0x00,0xF0,0x00,0x3F,0x00,0xC0,0x00,0xCF,0x00,0x30,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00 };
static const unsigned char spr_enemy2[] = { 0x03,0x01,0xC0,0x40,0x0F,0x05,0xF0,0x50,0x3F,0x1F,0xFC,0xF4,0x3F,0x1D,0xFC,0x74,0x3F,0x15,0xFC,0x54,0xCF,0x45,0xF3,0x51,0xCF,0x45,0xF3,0x51,0x0C,0x04,0x30,0x10,0x30,0x10,0x0C,0x04,0xC0,0x40,0x03,0x01,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00 };
static const unsigned char spr_enemy3[] = { 0xC0,0xC0,0x03,0x03,0xF0,0xF0,0x0F,0x0F,0x3F,0x3F,0xFC,0xFC,0xFF,0xD7,0xFF,0xD7,0xFF,0xDB,0xFF,0xE7,0xFF,0xFF,0xFF,0xFF,0x3F,0x35,0xFC,0x5C,0x0F,0x0F,0xF0,0xF0,0x3C,0x3C,0x3C,0x3C,0xCC,0xCC,0x33,0x33,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00 };
static const unsigned char spr_chest[] = { 0x3F,0x15,0xFC,0x54,0xFF,0x41,0xFF,0x41,0xFF,0x55,0xFF,0x55,0xFF,0x00,0xFF,0x00,0xFF,0x56,0xFF,0x95,0xFF,0x56,0xFF,0x95,0xFF,0x55,0xFF,0x55,0xFF,0x41,0xFF,0x41,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00 };
static const unsigned char spr_rock[] = { 0x0F,0x05,0xF0,0x50,0x3F,0x15,0xFC,0x54,0xFF,0x51,0xFF,0x55,0xFF,0x55,0xFC,0x44,0xFF,0x45,0xFF,0x55,0xFF,0x55,0xFF,0x51,0xFF,0x51,0xFF,0x55,0x3F,0x15,0xFC,0x54,0x0F,0x05,0xF0,0x50,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00 };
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


#define AY_MIXER 0x58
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

/* ---------------- som (AY-3-8910) ----------------
 * Canal A: efeitos. Canal B: linha de baixo. Ruido no canal
 * C: cavar/pedra quebrando. Mixer 0x58: IOA saida (bit6=1),
 * IOB entrada (bit7=0), tons A e B ligados, tom C desligado,
 * ruido so no C. A varredura da matriz reescreve este mesmo
 * valor no reg7. */
static int sfx_frames;
static int sfx_kind; /*1 cavar 2 bau 3 esmagar 4 morte
                        5 pedra quebra 6 nivel vencido
                        7 aviso de tempo 8 vida extra
                        9 rocha-mae 10 pedra caindo*/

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
    if (kind == 1) sfx_frames = 8;
    else if (kind == 2) sfx_frames = 30;
    else if (kind == 3) sfx_frames = 16;
    else if (kind == 4) sfx_frames = 44;
    else if (kind == 5) sfx_frames = 10;
    else if (kind == 6) sfx_frames = 72;
    else if (kind == 7) sfx_frames = 8;
    else if (kind == 8) sfx_frames = 48;
    else if (kind == 9) sfx_frames = 6;
    else sfx_frames = 20;
}

static void sfx_tick(int dt)
{
    if (sfx_frames <= 0)
        return;
    sfx_frames -= dt;
    if (sfx_frames <= 0) {
        ay_tone(0, 0, 0);
        ay_noise(16, 0);
    } else if (sfx_kind == 1) {          /* cavar */
        ay_noise(10, 7);
    } else if (sfx_kind == 2) {          /* bau */
        ay_tone(0, 191 - ((30 - sfx_frames) / 6) * 24, 11);
    } else if (sfx_kind == 3) {          /* esmagar */
        ay_tone(0, 620 - sfx_frames * 22, 12);
        ay_noise(5, 9);
    } else if (sfx_kind == 4) {          /* morte */
        ay_tone(0, 110 + (44 - sfx_frames) * 13, 12);
    } else if (sfx_kind == 5) {          /* pedra quebra */
        ay_tone(0, 760, 12);
        ay_noise(3, 10);
    } else if (sfx_kind == 6) {          /* nivel vencido */
        ay_tone(0, 255 - ((72 - sfx_frames) / 12) * 32, 11);
    } else if (sfx_kind == 7) {          /* aviso */
        ay_tone(0, 140, 10);
    } else if (sfx_kind == 8) {          /* vida extra */
        ay_tone(0, 255 - ((48 - sfx_frames) / 8) * 28, 11);
    } else if (sfx_kind == 9) {          /* rocha-mae */
        ay_tone(0, 900, 9);
    } else {                             /* pedra caindo */
        ay_tone(0, 300 + sfx_frames * 16, 8);
    }
}

/* linha de baixo original, canal B, uma nota a cada 9 quadros */
static const unsigned int bass_line[32] = {
    428, 0, 428, 0, 360, 0, 428, 0,
    321, 0, 321, 0, 428, 0, 0, 0,
    428, 0, 428, 0, 360, 0, 428, 0,
    286, 0, 321, 0, 255, 0, 0, 0
};
static int bass_step;
static int bass_timer;
static int music_on;

static void music_tick(int dt)
{
    unsigned int period;
    if (!music_on)
        return;
    bass_timer -= dt;
    if (bass_timer > 0)
        return;
    bass_timer = 9;
    period = bass_line[bass_step];
    bass_step = (bass_step + 1) & 31;
    if (period == 0)
        ay_tone(1, 0, 0);
    else
        ay_tone(1, (int)period, 7);
}

/* ---------------- estado exposto (smoke test le pelo.map) ------- */
int hero_x, hero_y;             /* pixel do canto do sprite */
int hero_cx, hero_cy;           /* celula atual */
int level_no;                   /* 1..12, depois volta mais dificil */
int cycle_no;                   /* voltas completas das 12 cavernas */
unsigned int score;
int lives;
int chests_left;
int chests_found;
int enemies_crushed;
int deaths_count;
int levels_cleared;
int digs_count;
int time_left;                  /* segundos restantes */
int difficulty;                 /* 0 facil, 1 normal, 2 dificil */
int game_state;                 /* 0 titulo 1 intro 2 jogando
                                   3 morrendo 4 nivel vencido
                                   5 pausa 6 fim 7 final */
int invuln;
int enemy_x[MAXENEMY], enemy_y[MAXENEMY];
int enemy_on[MAXENEMY], enemy_type[MAXENEMY], enemy_ghost[MAXENEMY];
int rock_x[MAXROCK], rock_y[MAXROCK];
int rock_state[MAXROCK];        /* 0 embutida 1 tremendo 2 caindo
                                   3 quebrada */
int first_chest_x, first_chest_y;   /* celula do 1o bau (teste) */
int enemy_count;
int rock_count;

static unsigned int hi_score;
static int frame_no;
static int rng_state;
static unsigned char grid[ROWS][COLS];
static int hero_dir;            /* 0 dir 1 esq 2 cima 3 baixo */
static int hero_moving;
static int hero_from_x, hero_from_y, hero_to_x, hero_to_y;
static int hero_prog, hero_dur;
static int dig_timer, dig_cx, dig_cy, dig_dir;
static int next_extra;
static int time_frames;
static int state_timer;
static int death_cause;         /* 1 inimigo 2 pedra 3 tempo */

static int enemy_cx[MAXENEMY], enemy_cy[MAXENEMY];
static int enemy_from_x[MAXENEMY], enemy_from_y[MAXENEMY];
static int enemy_to_x[MAXENEMY], enemy_to_y[MAXENEMY];
static int enemy_prog[MAXENEMY], enemy_dur[MAXENEMY];
static int enemy_dir[MAXENEMY];
static int enemy_spawn_x[MAXENEMY], enemy_spawn_y[MAXENEMY];
static int enemy_ghost_timer[MAXENEMY];

static int rock_cx[MAXROCK], rock_cy[MAXROCK];
static int rock_timer[MAXROCK];
static int rock_vy[MAXROCK];
static int rock_combo[MAXROCK];
static int rock_fell[MAXROCK];

static int part_x[MAXPART], part_y[MAXPART];
static int part_vx[MAXPART], part_vy[MAXPART];
static int part_life[MAXPART], part_col[MAXPART];
static int part_next;

static int rnd(int n)
{
    int v;
    rng_state = rng_state * 25173 + 13849;
    v = (rng_state >> 8) & 0xFF;
    if (n <= 64)
        return (v * n) >> 8;        /* sem divisao no caminho quente */
    return ((rng_state >> 4) & 0x1FF) % n;
}

static void add_score(int points)
{
    score = (unsigned int)((int)score + points);
    if (score > 60000U)
        score = 60000U;
    if ((int)score >= next_extra) {
        next_extra += 10000;
        if (lives < 9) {
            lives++;
            sfx_start(8);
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

static int cell_px(int cx) { return cx * CELL_W; }
static int cell_py(int cy) { return TOP_Y + cy * CELL_H; }
static int in_grid(int cx, int cy)
{
    if (cx < 0 || cx >= COLS)
        return 0;
    if (cy < 0 || cy >= ROWS)
        return 0;
    return 1;
}
static int cell_at(int cx, int cy)
{
    if (!in_grid(cx, cy))
        return CELL_BEDROCK;
    return grid[cy][cx];
}
static const int dir_dx[4] = {1, -1, 0, 0};
static const int dir_dy[4] = {0, 0, -1, 1};
static const int dir_rev[4] = {1, 0, 3, 2};

/* ---------------- as 12 cavernas ----------------
 * baus, inimigos, pedras, rocha-mae, segundos, tema de estrato */
static const unsigned char level_data[NLEVEL][6] = {
    {4, 2, 3, 0, 150, 0},
    {4, 3, 3, 2, 150, 1},
    {5, 3, 4, 4, 160, 2},
    {5, 4, 4, 6, 160, 3},
    {6, 4, 5, 8, 170, 0},
    {6, 5, 5, 10, 170, 1},
    {6, 5, 6, 12, 180, 2},
    {7, 5, 6, 14, 180, 3},
    {7, 6, 6, 16, 190, 0},
    {8, 6, 7, 18, 190, 1},
    {8, 6, 7, 20, 200, 2},
    {8, 6, 8, 24, 210, 3}
};
static const char *level_name[NLEVEL] = {
    "A PRIMEIRA ESCAVACAO", "TOCA DAS TOUPEIRAS",
    "GALERIA ESTREITA", "O POCO DOS BAUS",
    "CAMARA DE PEDRA", "NINHO DOS ESCAVADORES",
    "LABIRINTO DE TERRA", "A VEIA PROFUNDA",
    "CAVERNA DOS VELOZES", "O TESOURO ENTERRADO",
    "GALERIA DA ROCHA-MAE", "O FUNDO DA MINA"
};
static const char *level_hint[NLEVEL] = {
    "CAVE ATE OS BAUS AMARELOS",
    "A TOUPEIRA PATRULHA EM LINHA",
    "ROCHA-MAE NAO SE CAVA",
    "CAVE POR BAIXO DA PEDRA",
    "PEDRA NA CABECA RENDE COMBO",
    "O AMARELO ATRAVESSA A TERRA",
    "NAO FIQUE SEM SAIDA",
    "BAU FUNDO VALE MAIS",
    "O VELOZ NAO PERDOA",
    "OLHO NO RELOGIO",
    "PLANEJE A QUEDA DAS PEDRAS",
    "TODOS OS BAUS - BOA SORTE"
};
/* tuneis ja cavados de cada caverna: x, y, comprimento, dir */
static const unsigned char level_segs[NLEVEL][5][4] = {
    {{2,3,5,0},{10,5,4,0},{4,8,6,0},{12,10,3,1},{3,11,4,0}},
    {{1,4,6,0},{9,3,5,0},{5,7,7,0},{13,8,4,1},{2,11,6,0}},
    {{7,2,1,1},{2,5,5,0},{10,6,5,0},{4,9,8,0},{12,11,3,0}},
    {{3,3,4,1},{10,4,4,0},{1,8,6,0},{9,9,6,0},{6,12,5,0}},
    {{2,2,7,0},{11,4,4,1},{3,6,5,0},{8,9,7,0},{2,12,6,0}},
    {{12,2,3,1},{2,5,8,0},{6,7,4,1},{10,10,5,0},{1,12,7,0}},
    {{1,3,5,0},{8,4,6,0},{4,6,4,1},{11,9,4,0},{3,11,9,0}},
    {{6,2,5,0},{2,5,4,1},{9,7,6,0},{1,10,7,0},{10,12,5,0}},
    {{3,2,6,0},{12,4,3,1},{2,7,9,0},{7,9,4,1},{4,12,8,0}},
    {{10,2,5,0},{1,4,6,0},{6,6,5,1},{11,10,4,0},{2,11,8,0}},
    {{2,3,8,0},{12,5,4,1},{4,8,7,0},{1,11,5,0},{9,12,6,0}},
    {{5,2,6,0},{1,5,5,0},{9,6,6,0},{3,9,9,0},{11,11,3,1}}
};
static int level_theme;
static void reset_actors(int full_invuln);
static void ending_screen(void);


/* ---------------- desenho da caverna ---------------- */
static void draw_cell(int cx, int cy)
{
    int x = cell_px(cx);
    int y = cell_py(cy);
    int cell = cell_at(cx, cy);
    int hash = (cx * 37 + cy * 17 + level_theme * 11) & 15;
    int band = (cy + level_theme) & 3;
    if (cell == CELL_TUNNEL) {
        rect_fast(x, y, CELL_W, CELL_H, COL_BLUE);
        if (hash == 3)
            plot(x + 2, y + 8, COL_GREEN);
        if (hash == 9)
            plot(x + 5, y + 3, COL_GREEN);
    } else if (cell == CELL_BEDROCK) {
        rect_fast(x, y, CELL_W, CELL_H, COL_GREEN);
        rect_fast(x, y, CELL_W, 2, COL_RED);
        rect_fast(x, y + CELL_H - 2, CELL_W, 2, COL_RED);
        plot(x + 2, y + 5, COL_YELLOW);
        plot(x + 5, y + 7, COL_YELLOW);
    } else {
        /* terra: vermelho com pintas do estrato */
        rect_fast(x, y, CELL_W, CELL_H, COL_RED);
        if (band == 0) {
            plot(x + (hash & 7), y + 3, COL_YELLOW);
            plot(x + ((hash + 3) & 7), y + 8, COL_YELLOW);
        } else if (band == 1) {
            plot(x + (hash & 7), y + 4, COL_GREEN);
            plot(x + ((hash + 5) & 7), y + 9, COL_YELLOW);
        } else if (band == 2) {
            rect_fast(x, y + 5, CELL_W, 2, COL_YELLOW);
            plot(x + (hash & 7), y + 2, COL_GREEN);
        } else {
            plot(x + (hash & 7), y + 2, COL_BLUE);
            plot(x + ((hash + 2) & 7), y + 7, COL_YELLOW);
            plot(x + ((hash + 6) & 7), y + 10, COL_GREEN);
        }
        if (cell == CELL_CHEST)
            blit_sprite(x, y + 2, 2, 12, spr_chest, 0);
        else if (cell == CELL_ROCK)
            blit_sprite(x, y + 1, 2, 12, spr_rock, 0);
    }
}

static int hud_score, hud_lives, hud_level, hud_time, hud_chests;

static void draw_hud(int force)
{
    int bar;
    if (force) {
        rect_fast(0, 0, 128, 14, COL_BLUE);
        draw_text(2, 2, "PONTOS", COL_GREEN, 1);
        draw_text(2, 8, "NIVEL", COL_GREEN, 1);
        draw_text(58, 2, "VIDAS", COL_GREEN, 1);
        draw_text(58, 8, "BAUS", COL_GREEN, 1);
        draw_text(92, 2, "TEMPO", COL_GREEN, 1);
        hud_score = -1;
        hud_lives = -1;
        hud_level = -1;
        hud_time = -1;
        hud_chests = -1;
    }
    if (hud_score != (int)score) {
        hud_score = (int)score;
        rect_fast(28, 2, 24, 5, COL_BLUE);
        draw_num(28, 2, score, 5, COL_YELLOW);
        mirror_score();
    }
    if (hud_level != level_no) {
        hud_level = level_no;
        rect_fast(28, 8, 16, 5, COL_BLUE);
        draw_num(28, 8, (unsigned int)level_no, 2, COL_YELLOW);
    }
    if (hud_lives != lives) {
        hud_lives = lives;
        rect_fast(82, 2, 8, 5, COL_BLUE);
        draw_num(82, 2, (unsigned int)lives, 1, COL_YELLOW);
    }
    if (hud_chests != chests_left) {
        hud_chests = chests_left;
        rect_fast(82, 8, 8, 5, COL_BLUE);
        draw_num(82, 8, (unsigned int)chests_left, 1, COL_YELLOW);
    }
    if (hud_time != time_left) {
        hud_time = time_left;
        rect_fast(114, 2, 12, 5, COL_BLUE);
        draw_num(114, 2, (unsigned int)time_left, 3,
                 time_left <= 15 ? COL_RED : COL_YELLOW);
        bar = time_left;
        if (bar > 60)
            bar = 60;
        rect_fast(92, 8, 34, 4, COL_BLUE);
        if (bar > 0)
            rect_fast(92, 8, bar * 34 / 60, 4,
                      time_left <= 15 ? COL_RED : COL_GREEN);
    }
}

static void draw_surface(void)
{
    int x;
    rect_fast(0, 14, 128, 6, COL_BLUE);         /* ceu */
    rect_fast(0, 20, 128, 4, COL_GREEN);        /* grama */
    for (x = 4; x < 128; x += 16) {
        plot(x, 18, COL_GREEN);
        plot(x + 6, 19, COL_GREEN);
    }
    /* boca do poco inicial */
    rect_fast(cell_px(7), 14, CELL_W, 10, COL_BLUE);
    rect_fast(cell_px(7) - 2, 20, 2, 4, COL_YELLOW);
    rect_fast(cell_px(7) + CELL_W, 20, 2, 4, COL_YELLOW);
    /* sol e nuvem originais */
    rect_fast(112, 15, 6, 4, COL_YELLOW);
}

/* cena inteira direto na VRAM (transicao de nivel): padrao de
 * 2 bytes por celula e linha, sem plot por pixel. A celula
 * cavada depois e redesenhada com detalhe por draw_cell. */
#define NSAVE 11
static unsigned char save_on[NSAVE];
static void draw_scene(void)
{
    int cx, cy, r;
    for (cx = 0; cx < NSAVE; cx++)
        save_on[cx] = 0;    /* cena nova: save-under antigo invalido */
    draw_hud(1);
    draw_surface();
    for (cy = 0; cy < ROWS; cy++) {
        int band = (cy + level_theme) & 3;
        for (r = 0; r < CELL_H; r++) {
            unsigned char *dst = (unsigned char *)
                (0x8000 + (TOP_Y + cy * CELL_H + r) * 32);
            unsigned char *row = grid[cy];
            unsigned char soil_b =
                (band == 2 && (r == 5 || r == 6)) ? 0x55 : 0xFF;
            unsigned char bed_b = (r < 2 || r > 9) ? 0xFF : 0x00;
            for (cx = 0; cx < COLS; cx++) {
                unsigned char cell = *row++;
                unsigned char b;
                if (cell == CELL_TUNNEL)
                    b = 0xAA;               /* azul */
                else if (cell == CELL_BEDROCK)
                    b = bed_b;
                else
                    b = soil_b;             /* terra vermelha */
                *dst++ = b;
                *dst++ = b;
            }
        }
        for (cx = 0; cx < COLS; cx++) {
            if (grid[cy][cx] == CELL_CHEST)
                blit_sprite(cell_px(cx), cell_py(cy) + 2, 2, 12,
                            spr_chest, 0);
            else if (grid[cy][cx] == CELL_ROCK)
                blit_sprite(cell_px(cx), cell_py(cy) + 1, 2, 12,
                            spr_rock, 0);
        }
    }
}

/* save-under: slots 0 cavador, 1-6 inimigos, 7-10 pedras caindo */
static unsigned char save_mem[NSAVE * 36];
static unsigned char save_bx[NSAVE], save_y[NSAVE], save_h[NSAVE];

static void save_under(int slot, int x, int y, int h)
{
    int bx = x >> 2, r;
    unsigned char *dst = save_mem + slot * 36;
    const unsigned char *src;
    if (bx < 0) bx = 0;
    if (bx > 29) bx = 29;
    if (y < 0) y = 0;
    if (y + h > 192) h = 192 - y;
    save_bx[slot] = (unsigned char)bx;
    save_y[slot] = (unsigned char)y;
    save_h[slot] = (unsigned char)h;
    save_on[slot] = 1;
    src = (const unsigned char *)(0x8000 + y * 32 + bx);
    for (r = 0; r < h; r++, src += 32, dst += 3)
        memcpy(dst, src, 3);
}

static void restore_under(int slot)
{
    int r;
    unsigned char *dst;
    const unsigned char *src = save_mem + slot * 36;
    if (!save_on[slot])
        return;
    save_on[slot] = 0;
    dst = (unsigned char *)(0x8000 + save_y[slot] * 32 +
                            save_bx[slot]);
    for (r = 0; r < save_h[slot]; r++, dst += 32, src += 3)
        memcpy(dst, src, 3);
}

static void erase_entities(void)
{
    int i;
    for (i = NSAVE - 1; i >= 0; i--)
        restore_under(i);
}

static const unsigned char *enemy_sprite(int type)
{
    if (type == 0) return spr_enemy0;
    if (type == 1) return spr_enemy1;
    if (type == 2) return spr_enemy2;
    return spr_enemy3;
}

static void draw_entities(void)
{
    int i, slot, bob;
    /* pedras tremendo/caindo */
    slot = 7;
    for (i = 0; i < rock_count && slot < NSAVE; i++) {
        if (rock_state[i] == 2) {
            save_under(slot, rock_x[i], rock_y[i], 12);
            blit_sprite(rock_x[i], rock_y[i], 2, 12, spr_rock, 0);
            slot++;
        } else if (rock_state[i] == 1) {
            int shake = (frame_no & 2) ? 1 : -1;
            save_under(slot, rock_x[i] + shake, rock_y[i], 12);
            blit_sprite(rock_x[i] + shake, rock_y[i], 2, 12,
                        spr_rock, 0);
            slot++;
        }
    }
    for (i = 0; i < enemy_count; i++) {
        if (!enemy_on[i])
            continue;
        if (enemy_ghost[i] && (frame_no & 4))
            continue;               /* fantasma piscando */
        bob = (frame_no >> 2) & 1;
        save_under(1 + i, enemy_x[i], enemy_y[i] + bob, 12);
        blit_sprite(enemy_x[i], enemy_y[i] + bob, 2, 12,
                    enemy_sprite(enemy_type[i]),
                    enemy_dir[i] == 1 ? 1 : 0);
    }
    if (game_state != 3 || (frame_no & 2)) {
        if (!(invuln > 0 && (frame_no & 4) && game_state == 2)) {
            const unsigned char *spr =
                ((frame_no >> 2) & 1) ? spr_hero2 : spr_hero1;
            int shake = 0;
            if (dig_timer > 0)
                shake = (frame_no & 2) ? 1 : -1;
            save_under(0, hero_x + shake, hero_y, 12);
            blit_sprite(hero_x + shake, hero_y, 2, 12, spr,
                        hero_dir == 1 ? 1 : 0);
        }
    }
}

/* particulas: apagadas redesenhando a celula sob elas */
static void spawn_particles(int x, int y, int col, int n)
{
    int i;
    for (i = 0; i < n; i++) {
        int p = part_next;
        part_next = (part_next + 1) % MAXPART;
        part_x[p] = x + rnd(7);
        part_y[p] = y + rnd(7);
        part_vx[p] = rnd(5) - 2;
        part_vy[p] = rnd(3) - 3;
        part_life[p] = 10 + rnd(10);
        part_col[p] = col;
    }
}

static void erase_particles(void)
{
    int i, cx, cy;
    for (i = 0; i < MAXPART; i++) {
        if (part_life[i] <= 0)
            continue;
        cx = part_x[i] / CELL_W;
        cy = (part_y[i] - TOP_Y) / CELL_H;
        if (in_grid(cx, cy))
            draw_cell(cx, cy);
    }
}

static void update_particles(int dt)
{
    int i;
    for (i = 0; i < MAXPART; i++) {
        if (part_life[i] <= 0)
            continue;
        part_life[i] -= dt;
        part_x[i] += part_vx[i] * dt;
        part_y[i] += part_vy[i] * dt;
        part_vy[i] += dt;
        if (part_y[i] >= 192 || part_x[i] < 0 || part_x[i] >= 128)
            part_life[i] = 0;
    }
}

static void draw_particles(void)
{
    int i;
    for (i = 0; i < MAXPART; i++) {
        if (part_life[i] <= 0)
            continue;
        if (part_x[i] >= 0 && part_x[i] < 128 &&
            part_y[i] >= TOP_Y && part_y[i] < 192)
            plot(part_x[i], part_y[i],
                 (unsigned char)part_col[i]);
    }
}

/* ---------------- geracao da caverna ---------------- */
static int far_from_hero(int cx, int cy, int dist)
{
    int d = cx - 7;
    if (d < 0) d = -d;
    d += cy;
    return d >= dist;
}

static void carve(int cx, int cy)
{
    if (in_grid(cx, cy))
        grid[cy][cx] = CELL_TUNNEL;
}

static void setup_level(void)
{
    int li = (level_no - 1) % NLEVEL;
    int cx, cy, i, tries, placed;
    int nchest = level_data[li][0];
    int nenemy = level_data[li][1];
    int nrock = level_data[li][2];
    int nbed = level_data[li][3];
    level_theme = level_data[li][5];
    rng_state = 1234 + level_no * 777 + cycle_no * 131 +
                difficulty * 17;
    for (cy = 0; cy < ROWS; cy++)
        for (cx = 0; cx < COLS; cx++)
            grid[cy][cx] = CELL_SOIL;
    /* poco inicial */
    carve(7, 0);
    carve(7, 1);
    carve(6, 1);
    carve(8, 1);
    /* tuneis ja cavados */
    for (i = 0; i < 5; i++) {
        int sx = level_segs[li][i][0];
        int sy;
        int len, dir, k;
        sy = level_segs[li][i][1];
        len = level_segs[li][i][2];
        dir = level_segs[li][i][3];
        if (cycle_no & 1)
            sx = COLS - 1 - sx;     /* espelha na volta seguinte */
        for (k = 0; k < len; k++) {
            int px = sx;
            int py = sy;
            if (dir == 0)
                px = (cycle_no & 1) ? sx - k : sx + k;
            else
                py = sy + k;
            carve(px, py);
        }
    }
    /* bolsos dos inimigos */
    enemy_count = nenemy;
    for (i = 0; i < nenemy; i++) {
        tries = 0;
        do {
            cx = 1 + rnd(COLS - 2);
            cy = 3 + rnd(ROWS - 4);
            tries++;
        } while (tries < 60 &&
                 (!far_from_hero(cx, cy, 8) ||
                  cell_at(cx, cy) != CELL_SOIL));
        enemy_spawn_x[i] = cx;
        enemy_spawn_y[i] = cy;
        carve(cx - 1, cy);
        carve(cx, cy);
        carve(cx + 1, cy);
        enemy_type[i] = (i + li) % 4;
        if (li < 2 && enemy_type[i] == 3)
            enemy_type[i] = 0;      /* veloz so do nivel 3 em diante */
        if (li < 4 && enemy_type[i] == 2)
            enemy_type[i] = 1;      /* escavador so do nivel 5 */
    }
    /* rocha-mae */
    placed = 0;
    tries = 0;
    while (placed < nbed && tries < 300) {
        tries++;
        cx = rnd(COLS);
        cy = 2 + rnd(ROWS - 2);
        if (cell_at(cx, cy) != CELL_SOIL)
            continue;
        if (!far_from_hero(cx, cy, 4))
            continue;
        grid[cy][cx] = CELL_BEDROCK;
        placed++;
    }
    /* baus enterrados */
    chests_left = 0;
    first_chest_x = -1;
    first_chest_y = -1;
    tries = 0;
    while (chests_left < nchest && tries < 600) {
        int open = 0;
        tries++;
        cx = rnd(COLS);
        cy = 3 + rnd(ROWS - 3);
        if (cell_at(cx, cy) != CELL_SOIL)
            continue;
        if (!far_from_hero(cx, cy, 6))
            continue;
        if (cell_at(cx - 1, cy) != CELL_BEDROCK) open++;
        if (cell_at(cx + 1, cy) != CELL_BEDROCK) open++;
        if (cell_at(cx, cy - 1) != CELL_BEDROCK) open++;
        if (cell_at(cx, cy + 1) != CELL_BEDROCK) open++;
        if (open < 2)
            continue;
        grid[cy][cx] = CELL_CHEST;
        if (first_chest_x < 0) {
            first_chest_x = cx;
            first_chest_y = cy;
        }
        chests_left++;
    }
    /* pedras grandes embutidas, com terra embaixo */
    rock_count = 0;
    tries = 0;
    while (rock_count < nrock && tries < 600) {
        tries++;
        cx = rnd(COLS);
        cy = 1 + rnd(ROWS - 3);
        if (cell_at(cx, cy) != CELL_SOIL)
            continue;
        if (cell_at(cx, cy + 1) != CELL_SOIL)
            continue;
        if (!far_from_hero(cx, cy, 4))
            continue;
        grid[cy][cx] = CELL_ROCK;
        rock_cx[rock_count] = cx;
        rock_cy[rock_count] = cy;
        rock_x[rock_count] = cell_px(cx);
        rock_y[rock_count] = cell_py(cy) + 1;
        rock_state[rock_count] = 0;
        rock_timer[rock_count] = 0;
        rock_vy[rock_count] = 0;
        rock_combo[rock_count] = 0;
        rock_fell[rock_count] = 0;
        rock_count++;
    }
    for (i = rock_count; i < MAXROCK; i++)
        rock_state[i] = 3;
    /* tempo conforme dificuldade */
    time_left = level_data[li][4];
    if (difficulty == 0)
        time_left = time_left * 13 / 10;
    else if (difficulty == 2)
        time_left = time_left * 4 / 5;
    time_frames = time_left * 30;
    reset_actors(1);
}

static void reset_actors(int full_invuln)
{
    int i;
    hero_cx = 7;
    hero_cy = 0;
    hero_x = cell_px(7);
    hero_y = cell_py(0);
    hero_dir = 3;
    hero_moving = 0;
    dig_timer = 0;
    invuln = full_invuln ? 60 : 90;
    for (i = 0; i < enemy_count; i++) {
        enemy_on[i] = 1;
        enemy_ghost[i] = 0;
        enemy_cx[i] = enemy_spawn_x[i];
        enemy_cy[i] = enemy_spawn_y[i];
        enemy_x[i] = cell_px(enemy_cx[i]);
        enemy_y[i] = cell_py(enemy_cy[i]);
        enemy_from_x[i] = enemy_cx[i];
        enemy_from_y[i] = enemy_cy[i];
        enemy_to_x[i] = enemy_cx[i];
        enemy_to_y[i] = enemy_cy[i];
        enemy_prog[i] = 0;
        enemy_dur[i] = 1;
        enemy_dir[i] = (i & 1) ? 1 : 0;
        enemy_ghost_timer[i] = 240 + rnd(240);
    }
    for (i = enemy_count; i < MAXENEMY; i++)
        enemy_on[i] = 0;
    for (i = 0; i < MAXPART; i++)
        part_life[i] = 0;
}

/* ---------------- cavador ---------------- */
static int input_dir(int input)
{
    if (input & MOVE_LEFT) return 1;
    if (input & MOVE_RIGHT) return 0;
    if (input & MOVE_UP) return 2;
    if (input & MOVE_DOWN) return 3;
    return -1;
}

static void hero_start_move(int dir, int dur)
{
    hero_from_x = hero_cx;
    hero_from_y = hero_cy;
    hero_to_x = hero_cx + dir_dx[dir];
    hero_to_y = hero_cy + dir_dy[dir];
    hero_prog = 0;
    hero_dur = dur;
    hero_moving = 1;
    hero_dir = dir;
}

static void collect_chest(int cx, int cy)
{
    int points = 100 + cy * 50;
    if (difficulty == 2)
        points *= 2;
    add_score(points);
    chests_found++;
    chests_left--;
    sfx_start(2);
    spawn_particles(cell_px(cx), cell_py(cy), COL_YELLOW, 10);
}

static void update_hero(int input, int dt)
{
    int dir, nx, ny, cell;
    if (invuln > 0)
        invuln -= dt;
    if (dig_timer > 0) {
        dig_timer -= dt;
        if ((frame_no & 3) == 0)
            spawn_particles(cell_px(dig_cx), cell_py(dig_cy),
                            COL_RED, 2);
        if (dig_timer <= 0) {
            cell = cell_at(dig_cx, dig_cy);
            grid[dig_cy][dig_cx] = CELL_TUNNEL;
            draw_cell(dig_cx, dig_cy);
            digs_count++;
            add_score(10);
            if (cell == CELL_CHEST)
                collect_chest(dig_cx, dig_cy);
            hero_start_move(dig_dir, 5);
        }
        return;
    }
    if (hero_moving) {
        hero_prog += dt;
        if (hero_prog >= hero_dur) {
            hero_cx = hero_to_x;
            hero_cy = hero_to_y;
            hero_moving = 0;
        } else {
            hero_x = cell_px(hero_from_x) +
                (cell_px(hero_to_x) - cell_px(hero_from_x)) *
                hero_prog / hero_dur;
            hero_y = cell_py(hero_from_y) +
                (cell_py(hero_to_y) - cell_py(hero_from_y)) *
                hero_prog / hero_dur;
            return;
        }
    }
    hero_x = cell_px(hero_cx);
    hero_y = cell_py(hero_cy);
    dir = input_dir(input);
    if (dir < 0)
        return;
    hero_dir = dir;
    nx = hero_cx + dir_dx[dir];
    ny = hero_cy + dir_dy[dir];
    if (!in_grid(nx, ny))
        return;
    cell = cell_at(nx, ny);
    if (cell == CELL_TUNNEL) {
        hero_start_move(dir, 4);
    } else if (cell == CELL_SOIL || cell == CELL_CHEST) {
        dig_cx = nx;
        dig_cy = ny;
        dig_dir = dir;
        dig_timer = 9;
        sfx_start(1);
    } else if (cell == CELL_BEDROCK) {
        if ((frame_no & 15) == 0)
            sfx_start(9);
    }
    /* pedra embutida: nao se cava nem se atravessa */
}

/* ---------------- inimigos ---------------- */
static int enemy_passable(int i, int cx, int cy)
{
    int cell = cell_at(cx, cy);
    if (enemy_ghost[i]) {
        if (cell == CELL_SOIL || cell == CELL_TUNNEL)
            return 1;
        return 0;
    }
    return cell == CELL_TUNNEL;
}

static int enemy_base_dur(int i)
{
    int dur;
    if (enemy_type[i] == 0) dur = 12;
    else if (enemy_type[i] == 1) dur = 14;
    else if (enemy_type[i] == 2) dur = 13;
    else dur = 9;
    dur -= (level_no - 1) / 3;
    dur -= cycle_no;
    if (difficulty == 0) dur += 2;
    else if (difficulty == 2) dur -= 2;
    if (enemy_ghost[i])
        dur += 8;
    if (dur < 6) dur = 6;
    return dur;
}

static void enemy_choose_dir(int i)
{
    int d, best_dir = -1, best_score = 999, score_d, nx, ny;
    int rev = dir_rev[enemy_dir[i]];
    if (enemy_type[i] == 1 && !enemy_ghost[i]) {
        /* patrulha: segue reto, vira na parede, as vezes desvia */
        nx = enemy_cx[i] + dir_dx[enemy_dir[i]];
        ny = enemy_cy[i] + dir_dy[enemy_dir[i]];
        if (enemy_passable(i, nx, ny) && rnd(8) != 0)
            return;
    }
    for (d = 0; d < 4; d++) {
        nx = enemy_cx[i] + dir_dx[d];
        ny = enemy_cy[i] + dir_dy[d];
        if (!enemy_passable(i, nx, ny))
            continue;
        if (d == rev && !enemy_ghost[i])
            score_d = 60;
        else {
            score_d = nx - hero_cx;
            if (score_d < 0) score_d = -score_d;
            score_d += (ny > hero_cy) ? ny - hero_cy
                                      : hero_cy - ny;
            score_d = score_d * 4 + rnd(5);
            if (enemy_type[i] == 1)
                score_d = rnd(40);  /* patrulha sem mira */
        }
        if (score_d < best_score) {
            best_score = score_d;
            best_dir = d;
        }
    }
    if (best_dir >= 0)
        enemy_dir[i] = best_dir;
}

static void update_enemy(int i, int dt)
{
    int nx, ny;
    if (!enemy_on[i])
        return;
    if (!enemy_ghost[i]) {
        enemy_ghost_timer[i] -= dt;
        if (enemy_ghost_timer[i] <= 0) {
            int dist = enemy_cx[i] - hero_cx;
            if (dist < 0) dist = -dist;
            dist += (enemy_cy[i] > hero_cy)
                  ? enemy_cy[i] - hero_cy : hero_cy - enemy_cy[i];
            if (dist > 3) {
                enemy_ghost[i] = 1;
            }
            if (enemy_type[i] == 2)
                enemy_ghost_timer[i] = 300 + rnd(240);
            else
                enemy_ghost_timer[i] = 600 + rnd(480);
            if (difficulty == 0)
                enemy_ghost_timer[i] += 240;
            else if (difficulty == 2)
                enemy_ghost_timer[i] -= 120;
        }
    }
    enemy_prog[i] += dt;
    if (enemy_prog[i] < enemy_dur[i]) {
        enemy_x[i] = cell_px(enemy_from_x[i]) +
            (cell_px(enemy_to_x[i]) - cell_px(enemy_from_x[i])) *
            enemy_prog[i] / enemy_dur[i];
        enemy_y[i] = cell_py(enemy_from_y[i]) +
            (cell_py(enemy_to_y[i]) - cell_py(enemy_from_y[i])) *
            enemy_prog[i] / enemy_dur[i];
        return;
    }
    enemy_cx[i] = enemy_to_x[i];
    enemy_cy[i] = enemy_to_y[i];
    enemy_x[i] = cell_px(enemy_cx[i]);
    enemy_y[i] = cell_py(enemy_cy[i]);
    if (enemy_ghost[i] &&
        cell_at(enemy_cx[i], enemy_cy[i]) == CELL_TUNNEL) {
        int dist = enemy_cx[i] - hero_cx;
        if (dist < 0) dist = -dist;
        dist += (enemy_cy[i] > hero_cy)
              ? enemy_cy[i] - hero_cy : hero_cy - enemy_cy[i];
        if (dist <= 4)
            enemy_ghost[i] = 0;     /* materializa perto do cavador */
    }
    enemy_choose_dir(i);
    nx = enemy_cx[i] + dir_dx[enemy_dir[i]];
    ny = enemy_cy[i] + dir_dy[enemy_dir[i]];
    if (!enemy_passable(i, nx, ny)) {
        enemy_from_x[i] = enemy_cx[i];
        enemy_from_y[i] = enemy_cy[i];
        enemy_to_x[i] = enemy_cx[i];
        enemy_to_y[i] = enemy_cy[i];
        enemy_prog[i] = 0;
        enemy_dur[i] = 8;
        enemy_dir[i] = dir_rev[enemy_dir[i]];
        return;
    }
    enemy_from_x[i] = enemy_cx[i];
    enemy_from_y[i] = enemy_cy[i];
    enemy_to_x[i] = nx;
    enemy_to_y[i] = ny;
    enemy_prog[i] = 0;
    enemy_dur[i] = enemy_base_dur(i);
}

/* ---------------- pedras grandes ---------------- */
static int boxes_overlap(int x1, int y1, int x2, int y2)
{
    if (x1 + 6 <= x2 + 1) return 0;
    if (x2 + 6 <= x1 + 1) return 0;
    if (y1 + 10 <= y2 + 1) return 0;
    if (y2 + 10 <= y1 + 1) return 0;
    return 1;
}

static int rock_support_below(int i)
{
    int cy = (rock_y[i] - TOP_Y) / CELL_H;
    int below = cell_at(rock_cx[i], cy + 1);
    if (below == CELL_TUNNEL)
        return 0;
    return 1;
}

static void update_rocks(int dt)
{
    int i, j;
    for (i = 0; i < rock_count; i++) {
        if (rock_state[i] == 0) {
            /* embutida: se cavarem embaixo, treme e cai */
            if (cell_at(rock_cx[i], rock_cy[i] + 1) ==
                CELL_TUNNEL) {
                rock_state[i] = 1;
                rock_timer[i] = 22;
                grid[rock_cy[i]][rock_cx[i]] = CELL_TUNNEL;
                draw_cell(rock_cx[i], rock_cy[i]);
            }
        } else if (rock_state[i] == 1) {
            rock_timer[i] -= dt;
            if (rock_timer[i] <= 0) {
                rock_state[i] = 2;
                rock_vy[i] = 1;
                rock_fell[i] = 0;
                rock_combo[i] = 0;
                sfx_start(10);
            }
        } else if (rock_state[i] == 2) {
            int steps = dt;
            while (steps-- > 0) {
                int cy = (rock_y[i] - TOP_Y) / CELL_H;
                int next_top = cell_py(cy + 1);
                if (rock_support_below(i) &&
                    rock_y[i] + CELL_H >= next_top + 1) {
                    rock_y[i] = next_top - CELL_H + 1;
                    rock_state[i] = 3;
                    sfx_start(5);
                    spawn_particles(rock_x[i], rock_y[i] + 6,
                                    COL_YELLOW, 12);
                    break;
                }
                rock_y[i] += rock_vy[i];
                if (rock_vy[i] < 4 && (frame_no & 3) == 0)
                    rock_vy[i]++;
                if ((rock_y[i] - TOP_Y) / CELL_H > cy)
                    rock_fell[i]++;
                /* esmaga quem estiver no caminho */
                for (j = 0; j < enemy_count; j++) {
                    if (!enemy_on[j])
                        continue;
                    if (boxes_overlap(rock_x[i], rock_y[i],
                                      enemy_x[j], enemy_y[j])) {
                        int points = 200 << rock_combo[i];
                        if (difficulty == 2)
                            points *= 2;
                        if (points > 3200)
                            points = 3200;
                        add_score(points);
                        rock_combo[i]++;
                        enemies_crushed++;
                        enemy_on[j] = 0;
                        sfx_start(3);
                        spawn_particles(enemy_x[j], enemy_y[j],
                                        COL_RED, 12);
                    }
                }
                if (invuln <= 0 &&
                    boxes_overlap(rock_x[i], rock_y[i],
                                  hero_x, hero_y)) {
                    death_cause = 2;
                    game_state = 3;
                    state_timer = 50;
                    sfx_start(4);
                    music_on = 0;
                    ay_tone(1, 0, 0);
                }
            }
        }
    }
}

static void check_enemy_touch(void)
{
    int i;
    if (invuln > 0 || game_state != 2)
        return;
    for (i = 0; i < enemy_count; i++) {
        if (!enemy_on[i] || enemy_ghost[i])
            continue;
        if (boxes_overlap(hero_x, hero_y, enemy_x[i], enemy_y[i])) {
            death_cause = 1;
            game_state = 3;
            state_timer = 50;
            sfx_start(4);
            music_on = 0;
            ay_tone(1, 0, 0);
            spawn_particles(hero_x, hero_y, COL_GREEN, 12);
            return;
        }
    }
}

/* ---------------- titulo e ajuda rotativa ---------------- */
static void draw_title_scene(void)
{
    int x, y;
    rect_fast(0, 0, 128, 14, COL_BLUE);
    draw_surface();
    /* terra decorativa com estratos */
    for (y = TOP_Y; y < 192; y += CELL_H) {
        int band = ((y - TOP_Y) / CELL_H) & 3;
        rect_fast(0, y, 128, CELL_H, COL_RED);
        if (band == 2)
            rect_fast(0, y + 5, 128, 2, COL_YELLOW);
        for (x = (y * 7) & 15; x < 128; x += 17)
            plot(x, y + 3 + (x & 3), band == 1 ? COL_GREEN
                                               : COL_YELLOW);
    }
    /* tunel decorativo em S */
    rect_fast(56, TOP_Y, 16, 36, COL_BLUE);
    rect_fast(24, TOP_Y + 24, 48, 12, COL_BLUE);
    rect_fast(24, TOP_Y + 24, 8, 48, COL_BLUE);
    rect_fast(24, TOP_Y + 60, 72, 12, COL_BLUE);
    rect_fast(88, TOP_Y + 60, 8, 48, COL_BLUE);
    rect_fast(48, TOP_Y + 96, 48, 12, COL_BLUE);
    blit_sprite(56, TOP_Y + 1, 2, 12, spr_hero1, 0);
    blit_sprite(32, TOP_Y + 25, 2, 12, spr_enemy0, 0);
    blit_sprite(64, TOP_Y + 61, 2, 12, spr_chest, 0);
    blit_sprite(88, TOP_Y + 97, 2, 12, spr_rock, 0);
    blit_sprite(48, TOP_Y + 97, 2, 12, spr_enemy2, 0);
}

static const char *diff_name[3] = {"FACIL", "NORMAL", "DIFICIL"};

static void draw_difficulty(void);
static void draw_title_panel(int panel)
{
    rect_fast(0, 128, 128, 64, COL_BLUE);
    rect_fast(0, 128, 128, 2, COL_YELLOW);
    if (panel == 0) {
        draw_text_c(134, "CAVE E PEGUE TODOS OS BAUS", COL_YELLOW, 1);
        draw_text_c(143, "ANTES QUE O TEMPO ACABE", COL_GREEN, 1);
        draw_text_c(152, "CAVAR POR BAIXO DA PEDRA", COL_GREEN, 1);
        draw_text_c(161, "ESMAGA O MONSTRO E RENDE COMBO", COL_GREEN, 1);
    } else if (panel == 1) {
        draw_text_c(134, "VERMELHO PERSEGUE VERDE PATRULHA", COL_YELLOW, 1);
        draw_text_c(143, "AMARELO ATRAVESSA A TERRA", COL_GREEN, 1);
        draw_text_c(152, "CHIFRUDO E VELOZ - CUIDADO", COL_GREEN, 1);
        draw_text_c(161, "FANTASMA PISCANDO NAO MATA", COL_GREEN, 1);
    } else {
        draw_text_c(134, "BAU FUNDO VALE MAIS PONTOS", COL_YELLOW, 1);
        draw_text_c(143, "COMBO DA PEDRA DOBRA A CADA UM", COL_GREEN, 1);
        draw_text_c(152, "VIDA EXTRA A CADA 10000", COL_GREEN, 1);
        draw_text_c(161, "12 CAVERNAS ATE O FUNDO DA MINA", COL_GREEN, 1);
    }
    draw_text(14, 170, "NIVEL DE DIFICULDADE", COL_GREEN, 1);
    draw_difficulty();
    draw_text_c(186, "O P ESCOLHE - M OU FOGO COMECA", COL_GREEN, 1);
}

static void draw_difficulty(void)
{
    rect_fast(46, 177, 36, 7, COL_BLUE);
    draw_text_c(178, diff_name[difficulty], COL_YELLOW, 1);
}

static void title_screen(void)
{
    int prev = 0, panel = 0, panel_timer = 0;
    game_state = 0;
    music_on = 0;
    sound_off();
    draw_title_scene();
    rect_fast(4, 26, 120, 62, COL_BLUE);
    rect_fast(4, 26, 120, 2, COL_YELLOW);
    rect_fast(4, 86, 120, 2, COL_YELLOW);
    draw_text_c(32, "CAVIT", COL_RED, 4);
    draw_text_c(30, "CAVIT", COL_YELLOW, 4);
    draw_text_c(54, "MC-1000 - PL48", COL_YELLOW, 2);
    draw_text_c(68, "ROM B + PL48 OBRIGATORIOS", COL_GREEN, 1);
    draw_text_c(77, "CAVE - PEGUE OS BAUS - FUJA", COL_GREEN, 1);
    if (hi_score > 0) {
        draw_text(34, 88, "RECORDE", COL_GREEN, 1);
        draw_num(66, 88, hi_score, 5, COL_YELLOW);
    }
    draw_title_panel(0);
    for (;;) {
        int input = read_input();
        int edge = input & ~prev;
        if (edge & MOVE_LEFT) {
            if (difficulty > 0)
                difficulty--;
            draw_difficulty();
        }
        if (edge & MOVE_RIGHT) {
            if (difficulty < 2)
                difficulty++;
            draw_difficulty();
        }
        if (input_fire_key) {
            control_joystick_mode = 0;
            return;
        }
        if (input_fire_joy) {
            control_joystick_mode = 1;
            return;
        }
        prev = input;
        panel_timer++;
        if (panel_timer > 180) {
            panel_timer = 0;
            panel = (panel + 1) % 3;
            draw_title_panel(panel);
        }
        frame_wait();
        frame_no++;
    }
}

static unsigned char box_save[1232];
static void box_save_region(int bx, int y, int bw, int h)
{
    int r;
    unsigned char *dst = box_save;
    const unsigned char *src =
        (const unsigned char *)(0x8000 + y * 32 + bx);
    for (r = 0; r < h; r++, src += 32, dst += bw)
        memcpy(dst, src, bw);
}
static void box_restore_region(int bx, int y, int bw, int h)
{
    int r;
    unsigned char *dst = (unsigned char *)(0x8000 + y * 32 + bx);
    const unsigned char *src = box_save;
    for (r = 0; r < h; r++, dst += 32, src += bw)
        memcpy(dst, src, bw);
}

static void level_intro(void)
{
    int li = (level_no - 1) % NLEVEL;
    game_state = 1;
    draw_scene();
    draw_entities();
    box_save_region(2, 74, 28, 44);
    rect_fast(8, 74, 112, 44, COL_BLUE);
    rect_fast(8, 74, 112, 2, COL_YELLOW);
    rect_fast(8, 116, 112, 2, COL_YELLOW);
    draw_text(38, 80, "NIVEL", COL_GREEN, 1);
    draw_num(62, 80, (unsigned int)level_no, 2, COL_YELLOW);
    draw_text_c(90, level_name[li], COL_YELLOW, 1);
    draw_text_c(100, level_hint[li], COL_GREEN, 1);
    draw_text(30, 108, "BAUS", COL_GREEN, 1);
    draw_num(50, 108, (unsigned int)chests_left, 1, COL_YELLOW);
    draw_text(62, 108, "TEMPO", COL_GREEN, 1);
    draw_num(88, 108, (unsigned int)time_left, 3, COL_YELLOW);
    state_timer = 40;
    while (state_timer > 0) {
        state_timer--;
        read_input();
        frame_wait();
        frame_no++;
    }
    box_restore_region(2, 74, 28, 44);
    erase_entities();
    draw_entities();
}

static void play_game(void)
{
    int prev = 0;
    score = 0;
    lives = 3;
    level_no = 1;
    cycle_no = 0;
    chests_found = 0;
    enemies_crushed = 0;
    deaths_count = 0;
    levels_cleared = 0;
    digs_count = 0;
    next_extra = 10000;
    setup_level();
    level_intro();
    game_state = 2;
    music_on = 1;
    bass_step = 0;
    bass_timer = 0;
    prev = read_input();    /* fogo segurado do titulo nao pausa */
    {
        unsigned int last_ticks = ticks;
        for (;;) {
        int dt, input;
        frame_wait();
        dt = (int)(ticks - last_ticks) / 12;
        last_ticks = ticks;
        if (dt < 1) dt = 1;
        if (dt > 3) dt = 3;
        frame_no += dt;
        input = read_input();
        if (game_state == 2 && (input & MOVE_FIRE) &&
            !(prev & MOVE_FIRE)) {
            game_state = 5;
            music_on = 0;
            ay_tone(1, 0, 0);
            box_save_region(8, 88, 16, 18);
            rect_fast(34, 88, 60, 18, COL_BLUE);
            rect_fast(34, 88, 60, 2, COL_YELLOW);
            draw_text_c(95, "PAUSA", COL_YELLOW, 1);
            prev = input;
            continue;
        }
        if (game_state == 5) {
            if ((input & MOVE_FIRE) && !(prev & MOVE_FIRE)) {
                game_state = 2;
                music_on = 1;
                box_restore_region(8, 88, 16, 18);
            }
            prev = input;
            continue;
        }
        prev = input;
        erase_particles();
        erase_entities();
        if (game_state == 2) {
            int i;
            time_frames -= dt;
            time_left = (time_frames + 29) / 30;
            if (time_left <= 10 && time_left > 0 &&
                (time_frames % 30) < dt)
                sfx_start(7);
            if (time_frames <= 0) {
                death_cause = 3;
                game_state = 3;
                state_timer = 50;
                sfx_start(4);
                music_on = 0;
                ay_tone(1, 0, 0);
            } else {
                update_hero(input, dt);
                for (i = 0; i < enemy_count; i++)
                    update_enemy(i, dt);
                update_rocks(dt);
                check_enemy_touch();
                if (game_state == 2 && chests_left <= 0) {
                    game_state = 4;
                    state_timer = 70;
                    levels_cleared++;
                    add_score(time_left * 10);
                    sfx_start(6);
                    music_on = 0;
                    ay_tone(1, 0, 0);
                    spawn_particles(hero_x, hero_y, COL_YELLOW, 16);
                }
            }
        } else if (game_state == 3) {
            state_timer -= dt;
            if (state_timer <= 0) {
                deaths_count++;
                lives--;
                if (lives <= 0) {
                    sound_off();
                    return;
                }
                if (death_cause == 3) {
                    time_frames = 45 * 30;
                    time_left = 45;
                }
                reset_actors(0);
                draw_scene();
                game_state = 2;
                music_on = 1;
            }
        } else if (game_state == 4) {
            state_timer -= dt;
            if (state_timer <= 0) {
                if (level_no == NLEVEL && cycle_no == 0) {
                    game_state = 7;
                    ending_screen();
                    level_no = 1;
                    cycle_no++;
                } else {
                    level_no++;
                    if (level_no > NLEVEL) {
                        level_no = 1;
                        cycle_no++;
                    }
                }
                setup_level();
                level_intro();
                game_state = 2;
                music_on = 1;
                bass_step = 0;
            }
        }
        update_particles(dt);
        draw_hud(0);
        draw_entities();
        draw_particles();
        sfx_tick(dt);
        music_tick(dt);
        }
    }
}

static void ending_screen(void)
{
    int prev = 0;
    draw_title_scene();
    rect_fast(8, 40, 112, 84, COL_BLUE);
    rect_fast(8, 40, 112, 2, COL_YELLOW);
    rect_fast(8, 122, 112, 2, COL_YELLOW);
    draw_text_c(50, "FUNDO DA MINA!", COL_YELLOW, 2);
    draw_text_c(70, "TODAS AS 12 CAVERNAS", COL_GREEN, 1);
    draw_text_c(79, "FORAM ESCAVADAS", COL_GREEN, 1);
    draw_text(26, 92, "PONTOS", COL_GREEN, 1);
    draw_num(56, 92, score, 5, COL_YELLOW);
    draw_text(26, 101, "BAUS", COL_GREEN, 1);
    draw_num(56, 101, (unsigned int)chests_found, 3, COL_YELLOW);
    draw_text(26, 110, "ESMAGADOS", COL_GREEN, 1);
    draw_num(66, 110, (unsigned int)enemies_crushed, 2, COL_YELLOW);
    draw_text_c(132, "M OU FOGO CONTINUA", COL_YELLOW, 1);
    draw_text_c(141, "VOLTA MAIS DIFICIL - PONTOS FICAM", COL_GREEN, 1);
    for (;;) {
        int input = read_input();
        if ((input & MOVE_FIRE) && !(prev & MOVE_FIRE))
            return;
        prev = input;
        frame_wait();
        frame_no++;
    }
}

static void game_over_screen(void)
{
    int prev = 0;
    game_state = 6;
    music_on = 0;
    sound_off();
    rect_fast(0, 0, 128, 14, COL_BLUE);
    draw_surface();
    draw_text_c(64, "FIM DE JOGO", COL_RED, 2);
    draw_text_c(62, "FIM DE JOGO", COL_YELLOW, 2);
    draw_text(26, 86, "PONTOS", COL_GREEN, 1);
    draw_num(56, 86, score, 5, COL_YELLOW);
    draw_text(26, 96, "NIVEL", COL_GREEN, 1);
    draw_num(56, 96, (unsigned int)level_no, 2, COL_YELLOW);
    draw_text(26, 106, "BAUS", COL_GREEN, 1);
    draw_num(56, 106, (unsigned int)chests_found, 3, COL_YELLOW);
    draw_text(26, 116, "ESMAGADOS", COL_GREEN, 1);
    draw_num(66, 116, (unsigned int)enemies_crushed, 2, COL_YELLOW);
    draw_text(26, 126, "RECORDE", COL_GREEN, 1);
    draw_num(60, 126, hi_score, 5, COL_YELLOW);
    if (score >= hi_score && score > 0)
        draw_text_c(138, "NOVO RECORDE!", COL_RED, 1);
    draw_text_c(152, "M OU FOGO VOLTA", COL_GREEN, 1);
    for (;;) {
        int input = read_input();
        if ((input & MOVE_FIRE) && !(prev & MOVE_FIRE))
            return;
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
    difficulty = 1;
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
