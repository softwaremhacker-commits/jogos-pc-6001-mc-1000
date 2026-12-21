/*
 * AERIAL MC-1000 - conversao homebrew para o CCE MC-1000
 * ----------------------------------------------------------------
 * EXIGE ROM B + expansao PL48 (48 KB de RAM): conjunto
 * "PC 6001 - PL48 + MC 1000". Codigo, dados e BSS ficam abaixo de
 * 0x8000, pois 0x8000-0x9FFF e a janela comutada da VRAM.
 *
 * Recriacao ORIGINAL, escrita do zero em C (z88dk, alvo +mc1000),
 * das regras publicamente descritas de Aerial (Inufuto, homebrew
 * de 32 KB para o NEC PC-6001): tiro lateral de biplano no estilo
 * Scramble, sem bombas e sem tiro para tras; o aviao inclina ao
 * subir/descer e o tiro sai em tres direcoes conforme a
 * inclinacao (para cima, reto, para baixo). Avioes inimigos vem
 * da frente e de tras atirando, canhoes e tanques atiram do solo,
 * silos lancam misseis teleguiados, depositos sao alvos; de vez
 * em quando um abate solta vida extra. Ao fim de cada nivel surge
 * um dirigivel-chefe grande que atira; do nivel 3 em diante sao
 * dois ao mesmo tempo. Niveis seguintes tem mais avioes atirando
 * com mais frequencia. O aviao nao colide com o solo (raspa o
 * terreno). Nenhuma ROM foi baixada e nenhum codigo, desenho ou
 * som do original foi copiado: sprites, telas, musica e sons sao
 * originais, feitos para o hardware do MC-1000.
 * Credito: Preparado por Marcelo Coelho Silva.
 *
 * Motor reaproveitado dos portes provados (Freeway/H.E.R.O./
 * Pitfall!/Canyon Climber MC-1000):
 *  - Modo de jogo: fita principal -subtype=gaming (TLOAD, origem
 *    0x0100, entrada 0x0200), pagina 0x0100-0x01FF reinicializada,
 *    placar espelhado em MC_SCOREA/MC_SCOREB, IRQ da ROM nao
 *    encadeada; IRQ propria de 368 Hz so contando ticks.
 *  - MC6847 em CG6: 128x192, 4 cores, VRAM em 0x8000, porta
 *    0x80 = 0x98 (CSS=0: verde/amarelo/azul/vermelho). CSS=0 e o
 *    certo aqui: azul do ceu, verde do solo, amarelo do biplano,
 *    das nuvens e do cume, vermelho das montanhas distantes, dos
 *    inimigos e do perigo. CSS=1 (buff/ciano/magenta/laranja)
 *    daria ceu magenta e tiraria o verde do solo e o vermelho.
 *    O RG6/HGR (256x192, 2 cores) foi descartado: sem cor nao se
 *    separa de relance aviao amigo, inimigo, tiro e alvo de solo.
 *  - Desenho incremental: paisagem redesenhada so na faixa do
 *    horizonte quando rola; entidades apagadas repintando o fundo
 *    sob elas (ceu/montanha/solo), nunca limpando a tela.
 *  - AY-3-8910 direto, reg7 reescrito a cada varredura da matriz
 *    (mixer 0x5A: tons A+B, ruido no C; B faz a linha de baixo).
 *  - Joystick 1 em paralelo a linha Y1 (sobe=I, desce=Q,
 *    esquerda=Y, direita=1, fogo=9). Quem comeca escolhe o modo:
 *    fogo = joystick (Q desce); M/espaco = teclado (Q sobe,
 *    A desce, O/P lados, M/espaco atira). Nao misturar.
 *
 * Controles: O/P ou joystick lados; Q/I/cima sobe inclinando,
 * A/baixo desce inclinando; fogo atira na inclinacao atual.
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


static const unsigned char spr_plane[] = { 0x00,0x00,0xFF,0x55,0xFF,0x55,0x00,0x00,0x0C,0x0C,0xC0,0x40,0x03,0x01,0x30,0x00,0x0F,0x0F,0xC3,0x42,0xC3,0x81,0x30,0x00,0x3F,0x3F,0xFF,0x55,0xFF,0x55,0xFC,0x50,0x0F,0x0F,0xC0,0x40,0x03,0x01,0x30,0x00,0x0C,0x0C,0xC0,0x40,0x03,0x01,0x30,0x00,0x00,0x00,0xFF,0x55,0xFF,0x55,0x00,0x00,0x00,0x00,0x30,0x00,0x0C,0x00,0x00,0x00,0x00,0x00,0xFC,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00 }; /* 16x10 wb=4 */
static const unsigned char spr_plane_up[] = { 0x00,0x00,0xF0,0x50,0x03,0x01,0x30,0x00,0x0C,0x0C,0xC3,0x42,0xC3,0x81,0xFC,0x50,0x0F,0x0F,0xCF,0x45,0xFF,0x55,0x30,0x00,0x3F,0x3F,0xF0,0x50,0x03,0x01,0x30,0x00,0x0F,0x0F,0xC0,0x40,0x03,0x01,0x00,0x00,0x0C,0x0C,0xCF,0x45,0xFF,0x55,0x00,0x00,0x00,0x00,0xF0,0x50,0x0C,0x00,0x00,0x00,0x00,0x00,0x3C,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0xF0,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00 }; /* 16x10 wb=4 */
static const unsigned char spr_plane_down[] = { 0x00,0x00,0xF0,0x50,0x00,0x00,0x00,0x00,0x0C,0x0C,0xCF,0x45,0xFF,0x55,0x00,0x00,0x0F,0x0F,0xC0,0x40,0x03,0x01,0x00,0x00,0x3F,0x3F,0xF3,0x52,0xC3,0x81,0x30,0x00,0x0F,0x0F,0xCF,0x45,0xFF,0x55,0x30,0x00,0x0C,0x0C,0xC0,0x40,0x03,0x01,0xFC,0x50,0x00,0x00,0xF0,0x50,0x03,0x01,0x30,0x00,0x00,0x00,0x3F,0x05,0xFF,0x55,0x30,0x00,0x00,0x00,0xF0,0x00,0x0C,0x00,0x00,0x00,0x00,0x00,0x0C,0x00,0x00,0x00,0x00,0x00 }; /* 16x10 wb=4 */
static const unsigned char spr_enemy[] = { 0x00,0x00,0xFF,0xFF,0xFF,0xFF,0x00,0x00,0x0C,0x04,0xC0,0xC0,0x03,0x03,0x30,0x00,0x0F,0x05,0xC3,0xC2,0xC3,0x83,0x30,0x00,0x3F,0x15,0xFF,0xFF,0xFF,0xFF,0xFC,0xF0,0x0F,0x05,0xC0,0xC0,0x03,0x03,0x30,0x00,0x0C,0x04,0xC0,0xC0,0x03,0x03,0x30,0x00,0x00,0x00,0xFF,0xFF,0xFF,0xFF,0x00,0x00,0x00,0x00,0x30,0x00,0x0C,0x00,0x00,0x00,0x00,0x00,0xFC,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00 }; /* 16x10 wb=4 */
static const unsigned char spr_blimp[] = { 0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x0F,0x0F,0xFF,0xF5,0xFF,0x55,0xFF,0xFF,0xFF,0xF5,0xF0,0x50,0x00,0x00,0x00,0x00,0x00,0x00,0xF0,0x50,0x00,0x00,0x0F,0x05,0xFF,0xFF,0xFF,0xF5,0xFF,0x55,0xFF,0xFF,0xFF,0xF5,0xFF,0x55,0xF0,0xF0,0x00,0x00,0x00,0x00,0xFC,0x54,0x00,0x00,0xFF,0x55,0xFF,0xFF,0xFF,0xF5,0xFF,0x55,0xFF,0xFF,0xFF,0xF5,0xFF,0x55,0xFF,0xFF,0x00,0x00,0x00,0x00,0x00,0x00,0x0F,0x05,0xFF,0x55,0xFF,0xFF,0xFF,0xF5,0xFF,0x55,0xFF,0xFF,0xFF,0xF5,0xFF,0x55,0xFF,0xFF,0xF0,0xF0,0x00,0x00,0x00,0x00,0xFF,0xF5,0xFF,0x55,0xFF,0xFF,0xFF,0xF5,0xFF,0x55,0xFF,0xFF,0xFF,0xF5,0xFF,0x55,0xFF,0xFF,0xFF,0xF5,0x00,0x00,0x03,0x03,0xFF,0xF5,0xFF,0x55,0xFF,0xFF,0xFF,0xF5,0xFF,0x55,0xFF,0xFF,0xFF,0xF5,0xFF,0x55,0xFF,0xFF,0xFF,0xF5,0xC0,0x40,0x0F,0x0F,0xFF,0xF5,0xFF,0x55,0xFF,0xFF,0xFF,0xF5,0xFF,0x55,0xFF,0xFF,0xFF,0xF5,0xFF,0x55,0xFF,0xFF,0xFF,0xF5,0xF0,0x50,0x0F,0x0F,0xFF,0xF5,0xFF,0x55,0xFF,0xFF,0xFF,0xF5,0xFF,0x55,0xFF,0xFF,0xFF,0xF5,0xFF,0x55,0xFF,0xFF,0xFF,0xF5,0xF0,0x50,0x0F,0x0A,0xFF,0xAA,0xFF,0xAA,0xFF,0xAA,0xFF,0xAA,0xFF,0xAA,0xFF,0xAA,0xFF,0xAA,0xFF,0xAA,0xFF,0xAA,0xFF,0xAA,0xF0,0xA0,0x0F,0x0A,0xFF,0xAA,0xFF,0xAA,0xFF,0xAA,0xFF,0xAA,0xFF,0xAA,0xFF,0xAA,0xFF,0xAA,0xFF,0xAA,0xFF,0xAA,0xFF,0xAA,0xF0,0xA0,0x0F,0x0F,0xFF,0xF5,0xFF,0x55,0xFF,0xFF,0xFF,0xF5,0xFF,0x55,0xFF,0xFF,0xFF,0xF5,0xFF,0x55,0xFF,0xFF,0xFF,0xF5,0xF0,0x50,0x0F,0x0F,0xFF,0xF5,0xFF,0x55,0xFF,0xFF,0xFF,0xF5,0xFF,0x55,0xFF,0xFF,0xFF,0xF5,0xFF,0x55,0xFF,0xFF,0xFF,0xF5,0xF0,0x50,0x03,0x03,0xFF,0xF5,0xFF,0x55,0xFF,0xFF,0xFF,0xF5,0xFF,0x55,0xFF,0xFF,0xFF,0xF5,0xFF,0x55,0xFF,0xFF,0xFF,0xF5,0xC0,0x40,0x00,0x00,0xFF,0xF5,0xFF,0x55,0xFF,0xFF,0xFF,0xF5,0xFF,0x55,0xFF,0xFF,0xFF,0xF5,0xFF,0x55,0xFF,0xFF,0xFF,0xF5,0x00,0x00,0x00,0x00,0x0F,0x05,0xFF,0x55,0xFF,0xFF,0xFF,0xF5,0xFF,0x55,0xFF,0xFF,0xFF,0xF5,0xFF,0x55,0xFF,0xFF,0xF0,0xF0,0x00,0x00,0xFC,0x54,0x00,0x00,0xFF,0x55,0xFF,0xFF,0xFF,0xF0,0xFF,0x00,0xFF,0x00,0xFF,0x05,0xFF,0x55,0xFF,0xFF,0x00,0x00,0x00,0x00,0xF0,0x50,0x00,0x00,0x0F,0x05,0xFF,0xFF,0xFF,0xF5,0xFF,0x28,0xFF,0x00,0xFF,0xA1,0xFF,0x55,0xF0,0xF0,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x0F,0x0F,0xFF,0xF5,0xFF,0x40,0xFF,0x00,0xFF,0x35,0xF0,0x50,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00 }; /* 48x20 wb=12 */
static const unsigned char spr_blimp_hit[] = { 0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x0F,0x05,0xFF,0x5F,0xFF,0xFF,0xFF,0x55,0xFF,0x5F,0xF0,0xF0,0x00,0x00,0x00,0x00,0x00,0x00,0xF0,0xF0,0x00,0x00,0x0F,0x0F,0xFF,0x55,0xFF,0x5F,0xFF,0xFF,0xFF,0x55,0xFF,0x5F,0xFF,0xFF,0xF0,0x50,0x00,0x00,0x00,0x00,0xFC,0xFC,0x00,0x00,0xFF,0xFF,0xFF,0x55,0xFF,0x5F,0xFF,0xFF,0xFF,0x55,0xFF,0x5F,0xFF,0xFF,0xFF,0x55,0x00,0x00,0x00,0x00,0x00,0x00,0x0F,0x0F,0xFF,0xFF,0xFF,0x55,0xFF,0x5F,0xFF,0xFF,0xFF,0x55,0xFF,0x5F,0xFF,0xFF,0xFF,0x55,0xF0,0x50,0x00,0x00,0x00,0x00,0xFF,0x5F,0xFF,0xFF,0xFF,0x55,0xFF,0x5F,0xFF,0xFF,0xFF,0x55,0xFF,0x5F,0xFF,0xFF,0xFF,0x55,0xFF,0x5F,0x00,0x00,0x03,0x01,0xFF,0x5F,0xFF,0xFF,0xFF,0x55,0xFF,0x5F,0xFF,0xFF,0xFF,0x55,0xFF,0x5F,0xFF,0xFF,0xFF,0x55,0xFF,0x5F,0xC0,0xC0,0x0F,0x05,0xFF,0x5F,0xFF,0xFF,0xFF,0x55,0xFF,0x5F,0xFF,0xFF,0xFF,0x55,0xFF,0x5F,0xFF,0xFF,0xFF,0x55,0xFF,0x5F,0xF0,0xF0,0x0F,0x05,0xFF,0x5F,0xFF,0xFF,0xFF,0x55,0xFF,0x5F,0xFF,0xFF,0xFF,0x55,0xFF,0x5F,0xFF,0xFF,0xFF,0x55,0xFF,0x5F,0xF0,0xF0,0x0F,0x0A,0xFF,0xAA,0xFF,0xAA,0xFF,0xAA,0xFF,0xAA,0xFF,0xAA,0xFF,0xAA,0xFF,0xAA,0xFF,0xAA,0xFF,0xAA,0xFF,0xAA,0xF0,0xA0,0x0F,0x0A,0xFF,0xAA,0xFF,0xAA,0xFF,0xAA,0xFF,0xAA,0xFF,0xAA,0xFF,0xAA,0xFF,0xAA,0xFF,0xAA,0xFF,0xAA,0xFF,0xAA,0xF0,0xA0,0x0F,0x05,0xFF,0x5F,0xFF,0xFF,0xFF,0x55,0xFF,0x5F,0xFF,0xFF,0xFF,0x55,0xFF,0x5F,0xFF,0xFF,0xFF,0x55,0xFF,0x5F,0xF0,0xF0,0x0F,0x05,0xFF,0x5F,0xFF,0xFF,0xFF,0x55,0xFF,0x5F,0xFF,0xFF,0xFF,0x55,0xFF,0x5F,0xFF,0xFF,0xFF,0x55,0xFF,0x5F,0xF0,0xF0,0x03,0x01,0xFF,0x5F,0xFF,0xFF,0xFF,0x55,0xFF,0x5F,0xFF,0xFF,0xFF,0x55,0xFF,0x5F,0xFF,0xFF,0xFF,0x55,0xFF,0x5F,0xC0,0xC0,0x00,0x00,0xFF,0x5F,0xFF,0xFF,0xFF,0x55,0xFF,0x5F,0xFF,0xFF,0xFF,0x55,0xFF,0x5F,0xFF,0xFF,0xFF,0x55,0xFF,0x5F,0x00,0x00,0x00,0x00,0x0F,0x0F,0xFF,0xFF,0xFF,0x55,0xFF,0x5F,0xFF,0xFF,0xFF,0x55,0xFF,0x5F,0xFF,0xFF,0xFF,0x55,0xF0,0x50,0x00,0x00,0xFC,0xFC,0x00,0x00,0xFF,0xFF,0xFF,0x55,0xFF,0x50,0xFF,0x00,0xFF,0x00,0xFF,0x0F,0xFF,0xFF,0xFF,0x55,0x00,0x00,0x00,0x00,0xF0,0xF0,0x00,0x00,0x0F,0x0F,0xFF,0x55,0xFF,0x5F,0xFF,0x28,0xFF,0x00,0xFF,0xA3,0xFF,0xFF,0xF0,0x50,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x0F,0x05,0xFF,0x5F,0xFF,0xC0,0xFF,0x00,0xFF,0x1F,0xF0,0xF0,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00 }; /* 48x20 wb=12 */
static const unsigned char spr_gun[] = { 0x00,0x00,0x3C,0x00,0x00,0x00,0x00,0x00,0x0F,0x00,0x00,0x00,0x00,0x00,0x03,0x00,0xC0,0x00,0x03,0x00,0xFF,0x00,0xF0,0x00,0x0F,0x01,0xFF,0x55,0xF0,0x40,0x0F,0x01,0xFF,0xFF,0xF0,0x40,0x3F,0x00,0xFF,0x00,0xFC,0x00,0xFF,0x00,0xFF,0x00,0xFF,0x00 }; /* 12x8 wb=3 */
static const unsigned char spr_silo[] = { 0x00,0x00,0xF0,0xF0,0x00,0x00,0x03,0x03,0xFC,0xFC,0x00,0x00,0x03,0x03,0xFC,0x5C,0x00,0x00,0x03,0x03,0xFC,0x5C,0x00,0x00,0x03,0x03,0xFC,0xFC,0x00,0x00,0x0F,0x00,0xFF,0x00,0x00,0x00,0x3F,0x05,0xFF,0x55,0xC0,0x00,0x3F,0x07,0xFF,0xFD,0xC0,0x00,0xFF,0x00,0xFF,0x00,0xF0,0x00,0xFF,0x00,0xFF,0x00,0xFF,0x00 }; /* 12x10 wb=3 */
static const unsigned char spr_depot[] = { 0x00,0x00,0x3F,0x00,0xFC,0x00,0x00,0x00,0x03,0x00,0xFF,0x15,0xFF,0x54,0xC0,0x00,0x0F,0x01,0xFF,0x55,0xFF,0x55,0xF0,0x40,0x3F,0x05,0xFF,0xF5,0xFF,0x5F,0xFC,0x50,0xFF,0x1E,0xFF,0xAA,0xFF,0xAA,0xFF,0xB4,0xFF,0x1E,0xFF,0x2A,0xFF,0xA8,0xFF,0xB4,0xFF,0x1E,0xFF,0xAA,0xFF,0xAA,0xFF,0xB4,0xFF,0x00,0xFF,0x00,0xFF,0x00,0xFF,0x00 }; /* 16x8 wb=4 */
static const unsigned char spr_tank[] = { 0x00,0x00,0x00,0x00,0xF0,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x3F,0x00,0x00,0x00,0x03,0x00,0xFF,0x00,0xFC,0x00,0x00,0x00,0x0F,0x01,0xFF,0x55,0xFF,0x54,0x00,0x00,0x3F,0x07,0xFF,0xFF,0xFF,0xFD,0xC0,0x00,0xFF,0x00,0xFF,0x00,0xFF,0x00,0xF0,0x00,0xFF,0x33,0xFF,0x33,0xFF,0x33,0xC0,0x00,0x3F,0x00,0xFF,0x00,0xFF,0x00,0xC0,0x00 }; /* 14x8 wb=4 */
static const unsigned char spr_missile[] = { 0x0F,0x0F,0x00,0x00,0x3F,0x35,0xC0,0xC0,0x3F,0x35,0xC0,0xC0,0x3F,0x3F,0xC0,0xC0,0x3F,0x35,0xC0,0xC0,0x3F,0x35,0xC0,0xC0,0xFF,0x3F,0xF0,0xC0,0xF0,0x00,0xF0,0x00,0xC0,0x40,0x30,0x10,0x00,0x00,0x00,0x00 }; /* 6x10 wb=2 */
static const unsigned char spr_star[] = { 0x03,0x01,0xC0,0x40,0x03,0x01,0xC0,0x40,0x3F,0x15,0xFC,0x54,0xFF,0x55,0xFF,0x55,0x3F,0x15,0xFC,0x54,0x0C,0x04,0x30,0x10,0x30,0x10,0x0C,0x04,0x00,0x00,0x00,0x00 }; /* 8x8 wb=2 */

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



#define AY_MIXER 0x5A /* tom A+B, ruido C */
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


/* ---------------- estado exposto (smoke test le pelo.map) ------- */
#define HUD_H   14
#define HERO_W  16
#define HERO_H  10
#define NEN     6
#define NBUL    6
#define NEBUL   10
#define NTGT    6
#define NMIS    3
#define NCLOUD  5
#define NPAR    40
#define LEVEL_LEN 900

int hero_x, hero_y;
int tilt;                       /* -1 sobe, 0 nivelado, 1 desce */
unsigned int score;
int lives;
int level_no;
int dist;                       /* avanco no nivel (passos de rolagem) */
int scroll_x;
int boss_on;
int boss_x[2], boss_y[2], boss_hp[2];
int kills, shots_fired, deaths_count, powerups_got, levels_cleared;
int invuln;
int enemy_on[NEN], enemy_x[NEN], enemy_y[NEN];
int tgt_on[NTGT], tgt_x[NTGT], tgt_y[NTGT], tgt_kind[NTGT];
int mis_on[NMIS], mis_x[NMIS], mis_y[NMIS];
int pow_on, pow_x, pow_y;
int enemy_speed;                /* velocidade dos avioes inimigos */

static unsigned int hi_score;
static int frame_no;
static int rng_state;
static int fire_cd;
static int enemy_timer, tgt_timer;
static int boss_flash[2], boss_phase[2];
static int enemy_vx[NEN], enemy_phase[NEN], enemy_fire[NEN];
static int bul_on[NBUL], bul_x[NBUL], bul_y[NBUL], bul_vy[NBUL];
static int ebul_on[NEBUL], ebul_x[NEBUL], ebul_y[NEBUL];
static int ebul_vx[NEBUL], ebul_vy[NEBUL];
static int tgt_fire[NTGT], tgt_hp[NTGT];
static int mis_vx[NMIS], mis_vy[NMIS], mis_age[NMIS];
static int cloud_x[NCLOUD], cloud_y[NCLOUD], cloud_w[NCLOUD];
static int par_on[NPAR], par_x[NPAR], par_y[NPAR];
static int par_vx[NPAR], par_vy[NPAR], par_life[NPAR];
static int music_step, music_timer;

/* configuracao por nivel (repete a ultima linha): intervalo de
 * surgimento de avioes, intervalo de tiro inimigo, velocidade,
 * HP do dirigivel, intervalo de alvos de solo */
static const unsigned char level_cfg[8][5] = {
    {95, 150, 2, 18, 130}, {85, 135, 2, 24, 120},
    {75, 120, 2, 30, 110}, {68, 110, 3, 36, 100},
    {60, 100, 3, 42, 95},  {54, 92, 3, 48, 88},
    {48, 85, 3, 54, 82},   {44, 78, 4, 60, 76}
};

/* perfis de terreno e de montanhas (deslocamentos, 4 temas) */
static const signed char ground_prof[4][64] = {
    {0,0,1,1,2,3,4,5,6,6,5,4,3,2,1,0,0,-1,-2,-3,-4,-4,-3,-2,-1,0,1,2,3,4,5,6,7,7,6,5,4,3,2,1,0,0,1,2,2,3,4,4,3,2,1,0,-1,-2,-3,-3,-2,-1,0,0,1,1,0,0},
    {4,4,3,2,1,0,-1,-2,-3,-4,-5,-5,-4,-3,-2,-1,0,1,2,3,4,5,6,6,5,4,3,2,1,0,0,-1,-2,-3,-4,-5,-6,-6,-5,-4,-3,-2,-1,0,1,2,3,4,5,5,4,3,2,1,0,-1,-2,-2,-1,0,1,2,3,4},
    {-3,-2,-1,0,1,2,3,4,5,6,7,8,8,7,6,5,4,3,2,1,0,-1,-2,-3,-4,-5,-5,-4,-3,-2,-1,0,1,2,3,4,5,6,6,5,4,3,2,1,0,-1,-2,-3,-4,-4,-3,-2,-1,0,1,2,3,3,2,1,0,-1,-2,-3},
    {2,3,4,5,6,6,5,4,3,2,1,0,-1,-2,-3,-4,-5,-6,-6,-5,-4,-3,-2,-1,0,1,2,3,4,5,6,7,7,6,5,4,3,2,1,0,-1,-2,-3,-4,-4,-3,-2,-1,0,1,2,3,4,4,3,2,1,0,-1,-2,-2,-1,0,1}
};
static const signed char mtn_prof[4][64] = {
    {0,-4,-8,-12,-16,-20,-24,-28,-32,-28,-24,-20,-16,-12,-8,-4,0,-6,-12,-18,-24,-30,-36,-30,-24,-18,-12,-6,0,-4,-8,-12,-16,-20,-24,-28,-24,-20,-16,-12,-8,-4,0,-8,-16,-24,-32,-24,-16,-8,0,-5,-10,-15,-20,-25,-20,-15,-10,-5,0,-3,-6,0},
    {-10,-16,-22,-28,-34,-28,-22,-16,-10,-4,0,-6,-12,-18,-24,-30,-24,-18,-12,-6,0,-8,-16,-24,-32,-40,-32,-24,-16,-8,0,-5,-10,-15,-20,-25,-30,-25,-20,-15,-10,-5,0,-7,-14,-21,-28,-35,-28,-21,-14,-7,0,-4,-8,-12,-16,-20,-16,-12,-8,-4,0,-6},
    {0,-8,-16,-24,-32,-40,-32,-24,-16,-8,0,-6,-12,-18,-24,-30,-36,-30,-24,-18,-12,-6,0,-10,-20,-30,-20,-10,0,-5,-10,-15,-20,-25,-30,-25,-20,-15,-10,-5,0,-9,-18,-27,-36,-27,-18,-9,0,-6,-12,-18,-24,-30,-24,-18,-12,-6,0,-4,-8,-4,0,0},
    {-20,-26,-32,-26,-20,-14,-8,-2,0,-8,-16,-24,-32,-24,-16,-8,0,-7,-14,-21,-28,-35,-28,-21,-14,-7,0,-6,-12,-18,-24,-30,-24,-18,-12,-6,0,-10,-20,-30,-40,-30,-20,-10,0,-5,-10,-15,-20,-25,-20,-15,-10,-5,0,-8,-16,-24,-16,-8,0,-4,0,0}
};

/* linha de baixo do AY (periodos), 64 passos, original */
static const unsigned int bass_line[64] = {
    382,0,382,0,286,0,382,0, 255,0,286,0,382,0,0,0,
    340,0,340,0,255,0,340,0, 227,0,255,0,340,0,0,0,
    286,0,286,0,214,0,286,0, 191,0,214,0,286,0,0,0,
    255,0,255,0,191,0,255,0, 340,0,286,0,255,0,382,0
};
/* melodia do titulo (canal B), original */
static const unsigned int title_line[64] = {
    191,0,143,0,127,0,143,0, 191,0,0,0,214,0,0,0,
    170,0,127,0,113,0,127,0, 170,0,0,0,191,0,0,0,
    143,0,107,0,95,0,107,0, 143,0,0,0,170,0,0,0,
    191,0,214,0,255,0,214,0, 191,0,0,0,0,0,0,0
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
}

static void mirror_score(void)
{
    *(volatile unsigned char *)0x0123 =
        (unsigned char)(score / 100 > 255 ? 255 : score / 100);
    *(volatile unsigned char *)0x0124 =
        (unsigned char)(hi_score / 100 > 255 ? 255 : hi_score / 100);
}

static const unsigned char *cfg(void)
{
    int i = level_no - 1;
    if (i > 7) i = 7;
    if (i < 0) i = 0;
    return level_cfg[i];
}

static int ground_top(int x)
{
    int theme = (level_no - 1) & 3;
    int idx = ((x + scroll_x) >> 2) & 63;
    return 170 + ground_prof[theme][idx];
}

static int mtn_top(int x)
{
    int theme = (level_no - 1) & 3;
    int idx = ((x + (scroll_x >> 1)) >> 2) & 63;
    return 162 + mtn_prof[theme][idx] / 2;
}

/* pinta o fundo (ceu, montanha, solo) num retangulo: e assim que
 * as entidades sao apagadas, sem limpar a tela */
static void paint_bg(int x, int y, int w, int h)
{
    int cx;
    if (x < 0) { w += x; x = 0; }
    if (y < HUD_H) { h -= HUD_H - y; y = HUD_H; }
    if (x + w > 128) w = 128 - x;
    if (y + h > 192) h = 192 - y;
    if (w <= 0) return;
    if (h <= 0) return;
    rect_fast(x, y, w, h, COL_BLUE);
    if (y + h <= 138)
        return;                 /* so ceu: montanha comeca ~142 */
    for (cx = x; cx < x + w; cx += 4) {
        int cw = 4;
        int mt = mtn_top(cx);
        int gt = ground_top(cx);
        if (cx + cw > x + w) cw = x + w - cx;
        if (mt < y + h) {
            int top = mt;
            if (top < y) top = y;
            if (gt > top)
                rect_fast(cx, top, cw, gt - top, COL_RED);
        }
        if (gt < y + h) {
            int top = gt;
            if (top < y) top = y;
            rect_fast(cx, top, cw, y + h - top, COL_GREEN);
            if (gt >= y) {
                if (gt < y + h)
                    rect_fast(cx, gt, cw, 2, COL_YELLOW);
            }
        }
    }
}

static void draw_landscape(void)
{
    paint_bg(0, HUD_H, 128, 192 - HUD_H);
}

static void draw_cloud(int i)
{
    int x = cloud_x[i], y = cloud_y[i], w = cloud_w[i];
    rect_fast(x + 3, y, w - 6, 4, COL_YELLOW);
    rect_fast(x, y + 3, w, 4, COL_YELLOW);
    rect_fast(x + 2, y + 7, w - 4, 2, COL_YELLOW);
}

/* ---------------- HUD ---------------- */
static int hud_score, hud_lives, hud_level, hud_bar;

static void draw_hud(int force)
{
    int i, bar;
    if (force) {
        rect_fast(0, 0, 128, HUD_H, COL_BLUE);
        rect_fast(0, HUD_H - 1, 128, 1, COL_GREEN);
        draw_text(2, 2, "PONTOS", COL_GREEN, 1);
        draw_text(2, 8, "NIVEL", COL_GREEN, 1);
        draw_text(84, 2, "VIDAS", COL_GREEN, 1);
        hud_score = hud_lives = hud_level = hud_bar = -1;
    }
    if ((int)score != hud_score) {
        hud_score = (int)score;
        rect_fast(28, 2, 20, 5, COL_BLUE);
        draw_num(28, 2, score, 5, COL_YELLOW);
        mirror_score();
    }
    if (level_no != hud_level) {
        hud_level = level_no;
        rect_fast(24, 8, 8, 5, COL_BLUE);
        draw_num(24, 8, level_no, 2, COL_YELLOW);
    }
    if (lives != hud_lives) {
        hud_lives = lives;
        rect_fast(108, 1, 20, 6, COL_BLUE);
        for (i = 0; i < lives; i++) {
            if (i < 5)
                rect_fast(108 + i * 4, 3, 3, 3, COL_YELLOW);
        }
    }
    if (boss_on) {
        int hp = boss_hp[0] + boss_hp[1];
        int maxhp = cfg()[3] * 2;
        bar = hp * 44 / maxhp;
        if (bar > 44) bar = 44;
    } else {
        bar = dist * 44 / LEVEL_LEN;
        if (bar > 44) bar = 44;
    }
    if (bar != hud_bar) {
        hud_bar = bar;
        rect_fast(38, 8, 46, 5, COL_BLUE);
        rect_fast(38, 8, 46, 1, COL_GREEN);
        rect_fast(38, 12, 46, 1, COL_GREEN);
        if (bar > 0)
            rect_fast(39, 9, bar, 3,
                      boss_on ? COL_RED : COL_YELLOW);
    }
}

/* ---------------- particulas / explosoes ---------------- */
static void explode(int x, int y, int n, unsigned char c)
{
    int i, done = 0;
    (void)c;
    for (i = 0; i < NPAR; i++) {
        if (!par_on[i]) {
            par_on[i] = 1;
            par_x[i] = x + rnd(7) - 3;
            par_y[i] = y + rnd(7) - 3;
            par_vx[i] = rnd(5) - 2;
            par_vy[i] = rnd(5) - 3;
            par_life[i] = 14 + rnd(16);
            done++;
            if (done >= n) return;
        }
    }
}

static void erase_particles(void)
{
    int i;
    for (i = 0; i < NPAR; i++)
        if (par_on[i])
            paint_bg(par_x[i], par_y[i], 2, 2);
}

static void update_draw_particles(void)
{
    int i;
    for (i = 0; i < NPAR; i++) {
        if (!par_on[i]) continue;
        par_life[i]--;
        if (par_life[i] <= 0) { par_on[i] = 0; continue; }
        par_x[i] += par_vx[i];
        par_y[i] += par_vy[i];
        if ((frame_no & 3) == 0)
            par_vy[i]++;
        if (par_x[i] < 0) par_on[i] = 0;
        if (par_x[i] > 126) par_on[i] = 0;
        if (par_y[i] < HUD_H) par_on[i] = 0;
        if (par_y[i] > 190) par_on[i] = 0;
        if (par_on[i])
            rect_fast(par_x[i], par_y[i], 2, 2,
                      (par_life[i] & 4) ? COL_RED : COL_YELLOW);
    }
}

/* ---------------- surgimento ---------------- */
static void spawn_enemy(void)
{
    int i;
    for (i = 0; i < NEN; i++) {
        if (!enemy_on[i]) {
            enemy_on[i] = 1;
            enemy_y[i] = HUD_H + 8 + rnd(105);
            enemy_phase[i] = rnd(16);
            enemy_fire[i] = 50 + rnd(cfg()[1]);
            if (rnd(4) == 0) {          /* vem de tras, pela esquerda */
                enemy_x[i] = -14;
                enemy_vx[i] = enemy_speed + 1;
            } else {                    /* de frente, pela direita */
                enemy_x[i] = 124;
                enemy_vx[i] = -enemy_speed;
            }
            return;
        }
    }
}

static void spawn_target(void)
{
    int i, kind;
    for (i = 0; i < NTGT; i++) {
        if (!tgt_on[i]) {
            kind = rnd(4);      /* 0 canhao 1 silo 2 deposito 3 tanque */
            tgt_on[i] = 1;
            tgt_kind[i] = kind;
            tgt_x[i] = 126;
            tgt_hp[i] = (kind == 2) ? 3 : 1;
            if (kind == 0) tgt_hp[i] = 2;
            tgt_fire[i] = 60 + rnd(90);
            tgt_y[i] = ground_top(132) - 10;
            return;
        }
    }
}

static int tgt_w(int kind) { return kind == 2 ? 16 : 14; }
static int tgt_h(int kind) { return kind == 2 ? 8 : 10; }

static void fire_ebullet(int x, int y, int vx, int vy)
{
    int i;
    for (i = 0; i < NEBUL; i++) {
        if (!ebul_on[i]) {
            ebul_on[i] = 1;
            ebul_x[i] = x;
            ebul_y[i] = y;
            ebul_vx[i] = vx;
            ebul_vy[i] = vy;
            return;
        }
    }
}

static void aimed_shot(int x, int y, int speed)
{
    int vx = speed;
    int vy = 0;
    if (hero_x + 8 < x) vx = -speed;
    if (hero_y + 5 < y - 18) vy = -1;
    if (hero_y + 5 > y + 18) vy = 1;
    fire_ebullet(x, y, vx, vy);
}

static void launch_missile(int x, int y)
{
    int i;
    for (i = 0; i < NMIS; i++) {
        if (!mis_on[i]) {
            mis_on[i] = 1;
            mis_x[i] = x;
            mis_y[i] = y - 10;
            mis_vx[i] = -1;
            mis_vy[i] = -3;
            mis_age[i] = 0;
            sfx_start(1);
            return;
        }
    }
}

static void maybe_drop_powerup(int x, int y)
{
    if (pow_on) return;
    if (rnd(8) != 0) return;
    pow_on = 1;
    pow_x = x;
    pow_y = y;
}

/* ---------------- apagar / desenhar entidades ---------------- */
static void erase_entities(void)
{
    int i;
    for (i = 0; i < NCLOUD; i++)
        paint_bg(cloud_x[i], cloud_y[i], cloud_w[i], 9);
    for (i = 0; i < NTGT; i++)
        if (tgt_on[i])
            paint_bg(tgt_x[i] - 1, tgt_y[i] - 1,
                     tgt_w(tgt_kind[i]) + 2, tgt_h(tgt_kind[i]) + 2);
    for (i = 0; i < 2; i++)
        if (boss_hp[i] > 0) {
            if (boss_on)
                paint_bg(boss_x[i] - 1, boss_y[i] - 1, 50, 22);
        }
    for (i = 0; i < NEN; i++)
        if (enemy_on[i])
            paint_bg(enemy_x[i] - 1, enemy_y[i] - 1, 18, 12);
    for (i = 0; i < NMIS; i++)
        if (mis_on[i])
            paint_bg(mis_x[i] - 1, mis_y[i] - 1, 8, 12);
    if (pow_on)
        paint_bg(pow_x - 1, pow_y - 1, 10, 10);
    for (i = 0; i < NBUL; i++)
        if (bul_on[i])
            paint_bg(bul_x[i] - 1, bul_y[i] - 1, 6, 4);
    for (i = 0; i < NEBUL; i++)
        if (ebul_on[i])
            paint_bg(ebul_x[i] - 1, ebul_y[i] - 1, 5, 4);
    erase_particles();
    paint_bg(hero_x - 1, hero_y - 1, HERO_W + 2, HERO_H + 2);
}

static void draw_entities(void)
{
    int i;
    for (i = 0; i < NCLOUD; i++)
        draw_cloud(i);
    for (i = 0; i < NTGT; i++) {
        if (!tgt_on[i]) continue;
        if (tgt_kind[i] == 0)
            blit_sprite(tgt_x[i], tgt_y[i] + 2, 3, 8, spr_gun, 0);
        else if (tgt_kind[i] == 1)
            blit_sprite(tgt_x[i], tgt_y[i], 3, 10, spr_silo, 0);
        else if (tgt_kind[i] == 2)
            blit_sprite(tgt_x[i], tgt_y[i] + 2, 4, 8, spr_depot, 0);
        else
            blit_sprite(tgt_x[i], tgt_y[i] + 2, 4, 8, spr_tank, 1);
    }
    for (i = 0; i < 2; i++) {
        if (boss_on) {
            if (boss_hp[i] > 0) {
                if (boss_flash[i] > 0)
                    blit_sprite(boss_x[i], boss_y[i], 12, 20,
                                spr_blimp_hit, 0);
                else
                    blit_sprite(boss_x[i], boss_y[i], 12, 20,
                                spr_blimp, 0);
            }
        }
    }
    for (i = 0; i < NEN; i++)
        if (enemy_on[i])
            blit_sprite(enemy_x[i], enemy_y[i], 4, 10, spr_enemy,
                        enemy_vx[i] < 0 ? 1 : 0);
    for (i = 0; i < NMIS; i++)
        if (mis_on[i])
            blit_sprite(mis_x[i], mis_y[i], 2, 10, spr_missile, 0);
    if (pow_on) {
        if ((frame_no >> 2) & 1)
            blit_sprite(pow_x, pow_y, 2, 8, spr_star, 0);
        else
            rect_fast(pow_x + 2, pow_y + 2, 4, 4, COL_RED);
    }
    for (i = 0; i < NBUL; i++)
        if (bul_on[i])
            rect_fast(bul_x[i], bul_y[i], 4, 2, COL_YELLOW);
    for (i = 0; i < NEBUL; i++)
        if (ebul_on[i])
            rect_fast(ebul_x[i], ebul_y[i], 3, 2, COL_RED);
    update_draw_particles();
    if (invuln > 0) {
        if ((frame_no >> 2) & 1)
            return;
    }
    if (tilt < 0)
        blit_sprite(hero_x, hero_y, 4, 10, spr_plane_up, 0);
    else if (tilt > 0)
        blit_sprite(hero_x, hero_y, 4, 10, spr_plane_down, 0);
    else
        blit_sprite(hero_x, hero_y, 4, 10, spr_plane, 0);
    /* helice */
    if ((frame_no >> 1) & 1)
        rect_fast(hero_x + 15, hero_y + 1, 1, 8, COL_GREEN);
    else
        rect_fast(hero_x + 15, hero_y + 4, 1, 2, COL_GREEN);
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

/* ---------------- atualizacao ---------------- */
static void clear_field(void)
{
    int i;
    for (i = 0; i < NEN; i++) enemy_on[i] = 0;
    for (i = 0; i < NBUL; i++) bul_on[i] = 0;
    for (i = 0; i < NEBUL; i++) ebul_on[i] = 0;
    for (i = 0; i < NMIS; i++) mis_on[i] = 0;
    for (i = 0; i < NPAR; i++) par_on[i] = 0;
    pow_on = 0;
}

static void start_boss(void)
{
    int i;
    boss_on = 1;
    for (i = 0; i < 2; i++) {
        boss_hp[i] = 0;
        boss_flash[i] = 0;
    }
    boss_hp[0] = cfg()[3];
    boss_x[0] = 122;
    boss_y[0] = 52;
    boss_phase[0] = 0;
    if (level_no >= 3) {        /* dois dirigiveis ao mesmo tempo */
        boss_hp[1] = cfg()[3] * 3 / 4;
        boss_x[1] = 122;
        boss_y[1] = 104;
        boss_phase[1] = 40;
    }
    for (i = 0; i < NEN; i++) enemy_on[i] = 0;
    for (i = 0; i < NMIS; i++) mis_on[i] = 0;
    sfx_start(6);
}

static void kill_enemy(int i)
{
    explode(enemy_x[i] + 8, enemy_y[i] + 5, 12, COL_RED);
    maybe_drop_powerup(enemy_x[i] + 4, enemy_y[i] + 2);
    enemy_on[i] = 0;
    kills++;
    add_score(100);
    sfx_start(5);
}

static void kill_target(int i)
{
    static const unsigned char pts[4] = {150, 200, 100, 150};
    explode(tgt_x[i] + 7, tgt_y[i] + 5, 12, COL_YELLOW);
    maybe_drop_powerup(tgt_x[i] + 4, tgt_y[i] - 6);
    tgt_on[i] = 0;
    kills++;
    add_score(pts[tgt_kind[i]]);
    sfx_start(5);
}

/* devolve 1 se o jogador morreu neste quadro */
static int update_world(int input, int scrolled)
{
    int i, j;
    /* jogador: move e inclina (a inclinacao mira o tiro) */
    tilt = 0;
    if (input & MOVE_UP) { hero_y -= 2; tilt = -1; }
    if (input & MOVE_DOWN) { hero_y += 2; tilt = 1; }
    if (input & MOVE_LEFT) hero_x -= 2;
    if (input & MOVE_RIGHT) hero_x += 2;
    if (hero_x < 2) hero_x = 2;
    if (hero_x > 100) hero_x = 100;
    if (hero_y < HUD_H + 2) hero_y = HUD_H + 2;
    {
        int floor_y = ground_top(hero_x + 8) - HERO_H - 2;
        if (hero_y > floor_y) hero_y = floor_y;  /* nao bate no solo */
    }
    if (fire_cd > 0) fire_cd--;
    if (input & MOVE_FIRE) {
        if (fire_cd <= 0) {
            for (i = 0; i < NBUL; i++) {
                if (!bul_on[i]) {
                    bul_on[i] = 1;
                    bul_x[i] = hero_x + HERO_W;
                    bul_y[i] = hero_y + 4;
                    bul_vy[i] = tilt * 2;
                    fire_cd = 7;
                    shots_fired++;
                    sfx_start(7);
                    break;
                }
            }
        }
    }

    /* rolagem e avanco do nivel */
    if (scrolled) {
        if (!boss_on) {
            scroll_x++;
            dist++;
            if (dist >= LEVEL_LEN)
                start_boss();
        }
        for (i = 0; i < NCLOUD; i++) {
            cloud_x[i]--;
            if (cloud_x[i] < -cloud_w[i]) {
                cloud_x[i] = 126;
                cloud_y[i] = HUD_H + 6 + rnd(70);
                cloud_w[i] = 14 + rnd(16);
            }
        }
        for (i = 0; i < NTGT; i++) {
            if (!tgt_on[i]) continue;
            tgt_x[i]--;
            if (tgt_kind[i] == 3) tgt_x[i]--;   /* tanque anda */
            tgt_y[i] = ground_top(tgt_x[i] + 7) - tgt_h(tgt_kind[i]);
            if (tgt_x[i] < -18) tgt_on[i] = 0;
        }
    }

    /* surgimento */
    if (!boss_on) {
        if (enemy_timer > 0) enemy_timer--;
        else {
            enemy_timer = cfg()[0] + rnd(40);
            spawn_enemy();
            if (level_no >= 4) {
                if (rnd(3) == 0) spawn_enemy();
            }
        }
        if (tgt_timer > 0) tgt_timer--;
        else {
            tgt_timer = cfg()[4] + rnd(50);
            spawn_target();
        }
    }

    /* avioes inimigos */
    for (i = 0; i < NEN; i++) {
        if (!enemy_on[i]) continue;
        enemy_x[i] += enemy_vx[i];
        if (((frame_no + enemy_phase[i]) >> 3) & 1)
            enemy_y[i]++;
        else
            enemy_y[i]--;
        if (enemy_y[i] < HUD_H + 2) enemy_y[i] = HUD_H + 2;
        if (enemy_y[i] > 150) enemy_y[i] = 150;
        if (enemy_x[i] < -20) enemy_on[i] = 0;
        if (enemy_x[i] > 140) enemy_on[i] = 0;
        if (enemy_on[i]) {
            if (enemy_fire[i] > 0) enemy_fire[i]--;
            else {
                enemy_fire[i] = cfg()[1] + rnd(70);
                aimed_shot(enemy_x[i] + 6, enemy_y[i] + 5, 3);
            }
        }
    }

    /* alvos de solo atiram / lancam */
    for (i = 0; i < NTGT; i++) {
        if (!tgt_on[i]) continue;
        if (tgt_x[i] > 118) continue;
        if (tgt_kind[i] == 2) continue;         /* deposito nao atira */
        if (tgt_fire[i] > 0) tgt_fire[i]--;
        else {
            if (tgt_kind[i] == 1) {
                tgt_fire[i] = 170 + rnd(90);
                launch_missile(tgt_x[i] + 4, tgt_y[i]);
            } else {
                tgt_fire[i] = cfg()[1] + 40 + rnd(70);
                aimed_shot(tgt_x[i] + 7, tgt_y[i], 2);
            }
        }
    }

    /* misseis teleguiados */
    for (i = 0; i < NMIS; i++) {
        if (!mis_on[i]) continue;
        mis_age[i]++;
        if (mis_age[i] > 24) {
            if (hero_y + 5 < mis_y[i] + 5) {
                if (mis_vy[i] > -2) mis_vy[i]--;
            } else if (hero_y + 5 > mis_y[i] + 5) {
                if (mis_vy[i] < 2) mis_vy[i]++;
            }
            mis_vx[i] = hero_x + 8 < mis_x[i] ? -2 : 1;
        }
        mis_x[i] += mis_vx[i];
        mis_y[i] += mis_vy[i];
        if (mis_age[i] > 320) mis_on[i] = 0;
        if (mis_x[i] < -10) mis_on[i] = 0;
        if (mis_x[i] > 134) mis_on[i] = 0;
        if (mis_y[i] < HUD_H) mis_on[i] = 0;
        if (mis_y[i] > 186) {
            explode(mis_x[i] + 3, 184, 8, COL_RED);
            mis_on[i] = 0;
        }
    }

    /* chefe: dirigivel(is) */
    if (boss_on) {
        for (i = 0; i < 2; i++) {
            if (boss_hp[i] <= 0) continue;
            if (boss_flash[i] > 0) boss_flash[i]--;
            boss_phase[i]++;
            if (boss_x[i] > 74) boss_x[i]--;
            if ((boss_phase[i] >> 4) & 1) boss_y[i]++;
            else boss_y[i]--;
            if (boss_y[i] < HUD_H + 6) boss_y[i] = HUD_H + 6;
            if (boss_y[i] > 128) boss_y[i] = 128;
            if (boss_x[i] <= 76) {
                int period = 95 - level_no * 4;
                if (period < 48) period = 48;
                if ((boss_phase[i] % period) == 0) {
                    aimed_shot(boss_x[i] + 20, boss_y[i] + 18, 3);
                    fire_ebullet(boss_x[i] + 8, boss_y[i] + 14, -3, -1);
                    fire_ebullet(boss_x[i] + 8, boss_y[i] + 14, -3, 1);
                }
            }
        }
    }

    /* vida extra flutuante */
    if (pow_on) {
        pow_x--;
        if ((frame_no >> 3) & 1) pow_y++;
        else pow_y--;
        if (pow_x < -10) pow_on = 0;
        if (pow_y < HUD_H + 2) pow_y = HUD_H + 2;
        if (pow_y > 160) pow_y = 160;
    }

    /* tiros do jogador */
    for (i = 0; i < NBUL; i++) {
        if (!bul_on[i]) continue;
        bul_x[i] += 4;
        bul_y[i] += bul_vy[i];
        if (bul_x[i] > 126) bul_on[i] = 0;
        if (bul_y[i] < HUD_H) bul_on[i] = 0;
        if (bul_y[i] > 190) bul_on[i] = 0;
        if (!bul_on[i]) continue;
        for (j = 0; j < NEN; j++) {
            if (!enemy_on[j]) continue;
            if (boxes_overlap(bul_x[i], bul_y[i], 4, 2,
                              enemy_x[j] + 1, enemy_y[j] + 1, 14, 8)) {
                bul_on[i] = 0;
                kill_enemy(j);
                break;
            }
        }
        if (!bul_on[i]) continue;
        for (j = 0; j < NTGT; j++) {
            if (!tgt_on[j]) continue;
            if (boxes_overlap(bul_x[i], bul_y[i], 4, 2,
                              tgt_x[j], tgt_y[j],
                              tgt_w(tgt_kind[j]), tgt_h(tgt_kind[j]))) {
                bul_on[i] = 0;
                tgt_hp[j]--;
                if (tgt_hp[j] <= 0) kill_target(j);
                else sfx_start(3);
                break;
            }
        }
        if (!bul_on[i]) continue;
        for (j = 0; j < NMIS; j++) {
            if (!mis_on[j]) continue;
            if (boxes_overlap(bul_x[i], bul_y[i], 4, 2,
                              mis_x[j], mis_y[j], 6, 10)) {
                bul_on[i] = 0;
                explode(mis_x[j] + 3, mis_y[j] + 5, 8, COL_RED);
                mis_on[j] = 0;
                kills++;
                add_score(50);
                sfx_start(5);
                break;
            }
        }
        if (!bul_on[i]) continue;
        if (boss_on) {
            for (j = 0; j < 2; j++) {
                if (boss_hp[j] <= 0) continue;
                if (boxes_overlap(bul_x[i], bul_y[i], 4, 2,
                                  boss_x[j] + 2, boss_y[j] + 1, 44, 18)) {
                    bul_on[i] = 0;
                    boss_hp[j]--;
                    boss_flash[j] = 4;
                    add_score(10);
                    if (boss_hp[j] <= 0) {
                        explode(boss_x[j] + 24, boss_y[j] + 10, 30,
                                COL_RED);
                        kills++;
                        add_score(1000);
                        sfx_start(6);
                    } else {
                        sfx_start(3);
                    }
                    break;
                }
            }
        }
    }

    /* tiros inimigos */
    for (i = 0; i < NEBUL; i++) {
        if (!ebul_on[i]) continue;
        ebul_x[i] += ebul_vx[i];
        ebul_y[i] += ebul_vy[i];
        if (ebul_x[i] < -6) ebul_on[i] = 0;
        if (ebul_x[i] > 130) ebul_on[i] = 0;
        if (ebul_y[i] < HUD_H) ebul_on[i] = 0;
        if (ebul_y[i] > 190) ebul_on[i] = 0;
    }

    /* vida extra recolhida */
    if (pow_on) {
        if (boxes_overlap(hero_x, hero_y, HERO_W, HERO_H,
                          pow_x, pow_y, 8, 8)) {
            pow_on = 0;
            powerups_got++;
            if (lives < 6) lives++;
            else add_score(500);
            sfx_start(2);
        }
    }

    /* colisoes com o jogador */
    if (invuln > 0) return 0;
    for (i = 0; i < NEBUL; i++) {
        if (!ebul_on[i]) continue;
        if (boxes_overlap(hero_x + 2, hero_y + 2, HERO_W - 4, HERO_H - 4,
                          ebul_x[i], ebul_y[i], 3, 2))
            return 1;
    }
    for (i = 0; i < NEN; i++) {
        if (!enemy_on[i]) continue;
        if (boxes_overlap(hero_x + 2, hero_y + 2, HERO_W - 4, HERO_H - 4,
                          enemy_x[i] + 2, enemy_y[i] + 2, 12, 6)) {
            kill_enemy(i);
            return 1;
        }
    }
    for (i = 0; i < NMIS; i++) {
        if (!mis_on[i]) continue;
        if (boxes_overlap(hero_x + 2, hero_y + 2, HERO_W - 4, HERO_H - 4,
                          mis_x[i] + 1, mis_y[i] + 1, 4, 8)) {
            mis_on[i] = 0;
            return 1;
        }
    }
    if (boss_on) {
        for (i = 0; i < 2; i++) {
            if (boss_hp[i] <= 0) continue;
            if (boxes_overlap(hero_x + 2, hero_y + 2,
                              HERO_W - 4, HERO_H - 4,
                              boss_x[i] + 4, boss_y[i] + 3, 40, 14))
                return 1;
        }
    }
    return 0;
}

static void music_tick(const unsigned int *line)
{
    if (music_timer > 0) { music_timer--; return; }
    music_timer = 7;
    {
        unsigned int period = line[music_step & 63];
        music_step++;
        if (period == 0)
            ay_tone(1, 0, 0);
        else
            ay_tone(1, (int)period, 7);
    }
}

static void music_off(void)
{
    ay_tone(1, 0, 0);
    music_step = 0;
    music_timer = 0;
}

/* ---------------- partida ---------------- */
static void reset_level_field(void)
{
    int i;
    clear_field();
    for (i = 0; i < NTGT; i++) tgt_on[i] = 0;
    boss_on = 0;
    boss_hp[0] = boss_hp[1] = 0;
    dist = 0;
    enemy_speed = cfg()[2];
    enemy_timer = 70;
    tgt_timer = 90;
    hero_x = 18;
    hero_y = 70;
    tilt = 0;
    invuln = 90;
    for (i = 0; i < NCLOUD; i++) {
        cloud_x[i] = 8 + i * 26;
        cloud_y[i] = HUD_H + 8 + (i * 17) % 64;
        cloud_w[i] = 16 + (i * 5) % 14;
    }
}

static void level_card(void)
{
    int i;
    draw_hud(1);
    draw_landscape();
    for (i = 0; i < NCLOUD; i++) draw_cloud(i);
    blit_sprite(hero_x, hero_y, 4, 10, spr_plane, 0);
    rect_fast(24, 62, 80, 34, COL_GREEN);
    rect_fast(26, 64, 76, 30, COL_BLUE);
    draw_text(44, 70, "NIVEL", COL_GREEN, 2);
    draw_num(84, 70, level_no, 2, COL_YELLOW);
    if (level_no >= 3)
        draw_text_c(86, "DOIS DIRIGIVEIS!", COL_RED, 1);
    else
        draw_text_c(86, "DERRUBE O DIRIGIVEL", COL_YELLOW, 1);
    for (i = 0; i < 55; i++) {
        frame_wait();
        frame_no++;
    }
    draw_landscape();
    draw_hud(1);
}

static void death_animation(void)
{
    int i;
    explode(hero_x + 8, hero_y + 5, 24, COL_YELLOW);
    sfx_start(4);
    music_off();
    for (i = 0; i < 42; i++) {
        erase_entities();
        if (hero_y < 160) hero_y += 2;
        draw_entities();
        sfx_tick(1);
        frame_wait();
        frame_no++;
    }
    sound_off();
}

static void play_game(void)
{
    score = 0;
    lives = 3;
    level_no = 1;
    kills = 0;
    shots_fired = 0;
    deaths_count = 0;
    powerups_got = 0;
    levels_cleared = 0;
    scroll_x = 0;
    rng_state = (int)ticks | 1;
    reset_level_field();
    level_card();
    music_off();

    while (lives > 0) {
        int input, dt, step, died = 0;
        unsigned int now = ticks;
        static unsigned int last_ticks;
        dt = (int)((now - last_ticks) / 12U);
        last_ticks = now;
        if (dt < 1) dt = 1;
        if (dt > 3) dt = 3;
        frame_no++;
        input = read_input();
        erase_entities();
        for (step = 0; step < dt; step++) {
            int scrolled = 0;
            if ((frame_no & 1) == 0) scrolled = 1;
            if (step > 0) scrolled = 1;
            if (!died)
                died = update_world(input, scrolled);
            if (invuln > 0) invuln--;
        }
        if (died) {
            lives--;
            deaths_count++;
            draw_hud(0);
            death_animation();
            if (lives <= 0) return;
            clear_field();
            hero_x = 18;
            hero_y = 70;
            tilt = 0;
            invuln = 120;
            draw_landscape();
            draw_hud(1);
            continue;
        }
        if (boss_on) {
            if (boss_hp[0] <= 0) {
                if (boss_hp[1] <= 0) {
                    levels_cleared++;
                    add_score(250 + level_no * 50);
                    level_no++;
                    reset_level_field();
                    level_card();
                    music_off();
                    continue;
                }
            }
        }
        draw_entities();
        draw_hud(0);
        sfx_tick(dt);
        music_tick(bass_line);
        frame_wait();
    }
}

/* ---------------- titulo e fim de jogo -------------------------- */
static void draw_title(void)
{
    int i;
    level_no = 1;
    score = 0;
    lives = 3;
    dist = 0;
    boss_on = 0;
    boss_hp[0] = boss_hp[1] = 0;
    clear_field();
    for (i = 0; i < NTGT; i++) tgt_on[i] = 0;
    for (i = 0; i < NCLOUD; i++) {
        cloud_x[i] = 6 + i * 27;
        cloud_y[i] = HUD_H + 6 + (i * 13) % 40;
        cloud_w[i] = 15 + (i * 6) % 13;
    }
    hero_x = 20;
    hero_y = 96;
    tilt = 0;
    invuln = 0;
    rect_fast(0, 0, 128, HUD_H, COL_BLUE);
    draw_landscape();
    for (i = 0; i < NCLOUD; i++) draw_cloud(i);
    blit_sprite(60, 56, 12, 20, spr_blimp, 0);
    blit_sprite(92, 86, 4, 10, spr_enemy, 1);
    blit_sprite(hero_x, hero_y, 4, 10, spr_plane, 0);
    blit_sprite(14, ground_top(20) - 8, 3, 8, spr_gun, 0);
    blit_sprite(96, ground_top(102) - 10, 3, 10, spr_silo, 0);
    rect_fast(10, 16, 108, 30, COL_BLUE);
    draw_text_c(20, "AERIAL", COL_RED, 3);
    draw_text_c(18, "AERIAL", COL_YELLOW, 3);
    draw_text_c(38, "MC-1000 PL48", COL_GREEN, 1);
    rect_fast(4, 116, 120, 46, COL_BLUE);
    draw_text_c(118, "O P Q A VOAM E INCLINAM", COL_GREEN, 1);
    draw_text_c(127, "FOGO ATIRA NA INCLINACAO", COL_GREEN, 1);
    draw_text_c(136, "AVIAO 100 CANHAO 150", COL_YELLOW, 1);
    draw_text_c(145, "SILO 200 DIRIGIVEL 1000", COL_YELLOW, 1);
    draw_text_c(154, "ESTRELA DA VIDA EXTRA", COL_RED, 1);
    if (hi_score > 0) {
        draw_text(30, 164, "RECORDE", COL_GREEN, 1);
        draw_num(62, 164, hi_score, 5, COL_YELLOW);
    }
}

static void title_screen(void)
{
    int input, prev = 0xFFFF;
    draw_title();
    music_off();
    for (;;) {
        input = read_input();
        if (input & MOVE_FIRE) {
            if (!(prev & MOVE_FIRE)) {
                if (input_fire_joy) {
                    if (!input_fire_key)
                        control_joystick_mode = 1;
                    else
                        control_joystick_mode = 0;
                } else {
                    control_joystick_mode = 0;
                }
                music_off();
                sound_off();
                return;
            }
        }
        prev = input;
        frame_wait();
        frame_no++;
        music_tick(title_line);
        if ((frame_no & 15) == 0) {
            rect_fast(8, 182, 112, 7, COL_GREEN);
            if ((frame_no >> 4) & 1)
                draw_text_c(183, "M TECLADO - FOGO JOYSTICK",
                            COL_YELLOW, 1);
        }
    }
}

static void game_over_screen(void)
{
    int input, prev = 0xFFFF;
    music_off();
    rect_fast(14, 48, 100, 92, COL_GREEN);
    rect_fast(16, 50, 96, 88, COL_BLUE);
    draw_text_c(58, "FIM DE JOGO", COL_RED, 2);
    draw_text_c(56, "FIM DE JOGO", COL_YELLOW, 2);
    draw_text(26, 80, "PONTOS", COL_GREEN, 1);
    draw_num(54, 80, score, 5, COL_YELLOW);
    draw_text(26, 90, "NIVEL", COL_GREEN, 1);
    draw_num(54, 90, level_no, 2, COL_YELLOW);
    draw_text(26, 100, "ABATES", COL_GREEN, 1);
    draw_num(54, 100, kills, 3, COL_YELLOW);
    draw_text(26, 110, "RECORDE", COL_GREEN, 1);
    draw_num(58, 110, hi_score, 5, COL_YELLOW);
    if (score >= hi_score) {
        if (score > 0)
            draw_text_c(122, "NOVO RECORDE!", COL_RED, 1);
    }
    draw_text_c(130, "FOGO VOLTA", COL_GREEN, 1);
    for (;;) {
        input = read_input();
        if (input & MOVE_FIRE) {
            if (!(prev & MOVE_FIRE)) return;
        }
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
