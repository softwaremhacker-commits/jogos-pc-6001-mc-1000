/*
 * TINY XEVIOUS MC-1000 - conversao homebrew para o CCE MC-1000
 * ----------------------------------------------------------------
 * Recriacao ORIGINAL, escrita do zero em C (z88dk, alvo +mc1000),
 * das regras publicamente descritas de Tiny Xevious (Dempa
 * Micomsoft, 1983, versao NEC PC-6001 em Mode 4/32 KB do classico
 * Xevious): shoot'em up vertical com rolagem sobre floresta, rio
 * e estradas; a nave tem duas armas independentes - o zapper
 * (tiro para a frente, contra alvos aereos) e o blaster (bomba
 * lancada na mira a frente da nave, contra instalacoes no solo);
 * formacoes aereas, torres que atiram, estrutura escondida no
 * solo (sol) revelada pela bomba e a nave-mae Andor Genesis ao
 * fim de cada area, vulneravel no nucleo. Nenhuma ROM foi baixada
 * e nenhum codigo, desenho ou som do original foi copiado:
 * terreno, sprites e sons sao originais, feitos para o hardware
 * do MC-1000. Conjunto "PC 6001 - PL48 + MC 1000": EXIGE ROM B +
 * expansao PL48 (48 KB), como o original exigia 32 KB/Mode 4.
 * Credito: Preparado por Marcelo Coelho Silva.
 *
 * Motor reaproveitado dos portes provados (Freeway/H.E.R.O./
 * Canyon Climber MC-1000):
 *  - Modo de jogo do MC-1000: fita principal -subtype=gaming
 *    (TLOAD, origem 0x0100, entrada 0x0200), pagina de variaveis
 *    0x0100-0x01FF reinicializada na partida, placar espelhado em
 *    MC_SCOREA/MC_SCOREB e IRQ da ROM NAO encadeada.
 *  - MC6847 em CG6: 128x192, 4 cores, VRAM em 0x8000, porta
 *    0x80 = 0x98 (CSS=0: verde/amarelo/azul/vermelho). CSS=0 e o
 *    certo aqui: verde e a terra/floresta, azul o rio, amarelo
 *    estradas, desenho no solo e a nave, vermelho os inimigos e
 *    instalacoes. O CSS=1 (buff/ciano/magenta/laranja) tiraria o
 *    verde da floresta e o azul do rio, as duas referencias do
 *    cenario. RG6 (256x192, 2 cores) foi descartado: sem cor nao
 *    se separa de relance rio, estrada, alvo terrestre e aereo.
 *  - Desenho incremental: a rolagem desloca a faixa de jogo da
 *    VRAM com LDDR (bloco de 4 pixels a cada 4 quadros) e desenha
 *    so as linhas novas do
 *    topo; entidades apagam restaurando o fundo salvo sob elas
 *    (save-under) antes do deslocamento. Nada de apagar a tela.
 *  - AY-3-8910 direto, reg7 reescrito a cada varredura da matriz.
 *  - Joystick 1 em paralelo a linha Y1 (sobe=I, desce=Q,
 *    esquerda=Y, direita=1, fogo=9). Quem comeca escolhe o modo:
 *    fogo = joystick (Q desce; o unico botao dispara zapper e
 *    bomba juntos); M = teclado (Q sobe, A desce, O/P lados,
 *    M zapper, espaco bomba). Sem isso Q geraria sobe+desce.
 *  - IRQ propria de 368 Hz so contando ticks; quadro a ~30 fps.
 */

#include <stdint.h>
#include <string.h>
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
    {'B', {6,5,6,5,6}}, {'W', {5,5,5,7,5}},
    {'X', {5,5,2,5,5}}, {'Z', {7,1,2,4,7}}, {'J', {7,1,1,5,2}}, {'K', {5,5,6,5,5}},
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


/* sprites originais (mascara+dados, 2bpp CG6), desenhados
 * para esta conversao; nenhum desenho do original copiado */
static const unsigned char spr_ship[] = { 0x00,0x00,0x3C,0x14,0x00,0x00,0x00,0x00,0xFF,0x69,0x00,0x00,0x00,0x00,0xFF,0x69,0x00,0x00,0x03,0x01,0xFF,0x55,0xC0,0x40,0x0F,0x05,0xFF,0xAA,0xF0,0x50,0x3F,0x15,0xFF,0xAA,0xFC,0x54,0xF3,0x51,0xFF,0xAA,0xCF,0x45,0xC3,0x41,0xFF,0xAA,0xC3,0x41,0x03,0x01,0x3C,0x14,0xC0,0x40,0x0F,0x05,0x00,0x00,0xF0,0x50,0x3C,0x3C,0x00,0x00,0x3C,0x3C,0x00,0x00,0x00,0x00,0x00,0x00 }; /* 12x12 wb=3 */
static const unsigned char spr_disc[] = { 0x00,0x00,0xFF,0xFF,0x00,0x00,0x0F,0x0F,0xFF,0x55,0xF0,0xF0,0x3F,0x36,0xFF,0xAA,0xFC,0x9C,0xFF,0xDA,0xFF,0x55,0xFF,0xA7,0xFF,0xDA,0xFF,0x7D,0xFF,0xA7,0x3F,0x36,0xFF,0xAA,0xFC,0x9C,0x0F,0x0F,0xFF,0x55,0xF0,0xF0,0x00,0x00,0xC3,0xC3,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00 }; /* 12x10 wb=3 */
static const unsigned char spr_dart[] = { 0x00,0x00,0x3C,0x3C,0x00,0x00,0x00,0x00,0xFF,0xD7,0x00,0x00,0x00,0x00,0xFF,0xD7,0x00,0x00,0x03,0x03,0xFF,0xD7,0xC0,0xC0,0x0F,0x0F,0xFF,0xD7,0xF0,0xF0,0x3C,0x3C,0xFF,0xD7,0x3C,0x3C,0xF0,0xF0,0xFF,0xD7,0x0F,0x0F,0x00,0x00,0xC3,0xC3,0x00,0x00,0x03,0x03,0xC3,0xC3,0xC0,0xC0,0x00,0x00,0x00,0x00,0x00,0x00 }; /* 12x10 wb=3 */
static const unsigned char spr_spinner[] = { 0x0C,0x0C,0x00,0x00,0x30,0x30,0x03,0x03,0x00,0x00,0xC0,0xC0,0x00,0x00,0xFF,0xFF,0x00,0x00,0x33,0x33,0xFF,0x55,0xCC,0xCC,0x0F,0x0D,0xFF,0xAA,0xF0,0x70,0x0F,0x0D,0xFF,0xBE,0xF0,0x70,0x0F,0x0D,0xFF,0xAA,0xF0,0x70,0x33,0x33,0xFF,0x55,0xCC,0xCC,0x00,0x00,0xFF,0xFF,0x00,0x00,0x03,0x03,0x00,0x00,0xC0,0xC0 }; /* 12x10 wb=3 */
static const unsigned char spr_dome[] = { 0x00,0x00,0xFF,0xFF,0x00,0x00,0x0F,0x0F,0xFF,0x55,0xF0,0xF0,0x3F,0x35,0xFF,0xAA,0xFC,0x5C,0xFF,0xDA,0xFF,0xAA,0xFF,0xA7,0xFF,0xDA,0xFF,0xFF,0xFF,0xA7,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xD7,0xFF,0x5D,0xFF,0x77,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0x3C,0x3C,0x00,0x00,0x3C,0x3C,0x00,0x00,0x00,0x00,0x00,0x00 }; /* 12x10 wb=3 */
static const unsigned char spr_turret[] = { 0x00,0x00,0x3C,0x14,0x00,0x00,0x00,0x00,0x3C,0x14,0x00,0x00,0x00,0x00,0xFF,0xFF,0x00,0x00,0x03,0x03,0xFF,0x55,0xC0,0xC0,0x0F,0x0D,0xFF,0xAA,0xF0,0x70,0x0F,0x0D,0xFF,0xBE,0xF0,0x70,0x3F,0x3D,0xFF,0x55,0xFC,0x7C,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xD7,0xFF,0x5D,0xFF,0x77,0x3C,0x3C,0x00,0x00,0x3C,0x3C }; /* 12x10 wb=3 */
static const unsigned char spr_tank[] = { 0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0xFF,0xFF,0x00,0x00,0x03,0x03,0xFF,0x55,0xC0,0xC0,0x0F,0x0F,0xFF,0xFF,0xF0,0xF0,0x3F,0x3D,0xFF,0x55,0xFC,0x7C,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xDD,0xFF,0xDD,0xFF,0xDD,0x3F,0x3F,0xFF,0xFF,0xFC,0xFC,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00 }; /* 12x10 wb=3 */
static const unsigned char spr_sol[] = { 0x00,0x00,0x3C,0x14,0x00,0x00,0x00,0x00,0xFF,0x69,0x00,0x00,0x00,0x00,0xFF,0x69,0x00,0x00,0x03,0x01,0xFF,0x55,0xC0,0x40,0x0F,0x05,0xFF,0xAA,0xF0,0x50,0x0F,0x06,0xFF,0xAA,0xF0,0x90,0x0F,0x06,0xC3,0x41,0xF0,0x90,0x0F,0x06,0xFF,0xAA,0xF0,0x90,0x3F,0x15,0xFF,0x55,0xFC,0x54,0x3F,0x1F,0xFF,0x55,0xFC,0xF4,0xFF,0x55,0xFF,0x55,0xFF,0x55,0x00,0x00,0x00,0x00,0x00,0x00 }; /* 12x12 wb=3 */
static const unsigned char spr_expl[] = { 0x30,0x30,0xC3,0x43,0x0C,0x04,0x0C,0x0C,0xCC,0x44,0xC0,0xC0,0xC3,0x43,0xFF,0x57,0x0C,0x0C,0x3C,0x34,0xFF,0x7D,0x3C,0x1C,0xCF,0xC7,0xFF,0xFF,0xCC,0x4C,0x3F,0x1F,0xFF,0x5F,0xC0,0x40,0xCF,0xC7,0xFF,0xFF,0xCC,0x44,0x3C,0x34,0xFF,0x7D,0x30,0x30,0xC3,0x43,0xFF,0x57,0x0C,0x04,0x0C,0x0C,0xCC,0x44,0xC0,0xC0 }; /* 12x10 wb=3 */
static const unsigned char spr_boss[] = { 0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x0F,0x0F,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xF0,0xF0,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x03,0x03,0xFF,0xFF,0xFF,0xFD,0xFF,0x55,0xFF,0xD5,0xFF,0x7F,0xFF,0xFF,0xC0,0xC0,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0xFF,0xFF,0xFF,0xF5,0xFF,0xD5,0xFF,0x55,0xFF,0xD5,0xFF,0x55,0xFF,0xDF,0xFF,0xFF,0x00,0x00,0x00,0x00,0x00,0x00,0x0F,0x0F,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xF0,0xF0,0x00,0x00,0x00,0x00,0x3F,0x3F,0xFF,0xD5,0xFF,0x55,0xFF,0xEA,0xFF,0xAA,0xFF,0xEA,0xFF,0xA9,0xFF,0xD5,0xFF,0x57,0xFC,0xFC,0x00,0x00,0x03,0x03,0xFF,0xFF,0xFF,0xD5,0xFF,0x5A,0xFF,0xEA,0xFF,0xAA,0xFF,0xEA,0xFF,0xAA,0xFF,0xE5,0xFF,0x55,0xFF,0xFF,0xC0,0xC0,0x0F,0x0F,0xFF,0xF5,0xFF,0xD5,0xFF,0xAA,0xFF,0xEA,0xFF,0xAA,0xFF,0xEA,0xFF,0xAA,0xFF,0xEA,0xFF,0x55,0xFF,0xDF,0xF0,0xF0,0x0F,0x0F,0xFF,0xD5,0xFF,0xD6,0xFF,0xAA,0xFF,0xEA,0xFF,0xFF,0xFF,0xFF,0xFF,0xAA,0xFF,0xEA,0xFF,0x95,0xFF,0xD7,0xF0,0xF0,0x3F,0x3F,0xFF,0xD5,0xFF,0xDA,0xFF,0xAA,0xFF,0xEA,0xFF,0xFF,0xFF,0xFF,0xFF,0xAA,0xFF,0xEA,0xFF,0xA5,0xFF,0xD7,0xFC,0xFC,0x3F,0x3F,0xFF,0x55,0xFF,0xEA,0xFF,0xAA,0xFF,0xEA,0xFF,0xFF,0xFF,0xFF,0xFF,0xAA,0xFF,0xEA,0xFF,0xA9,0xFF,0xD5,0xFC,0xFC,0x3F,0x3F,0xFF,0x55,0xFF,0xEA,0xFF,0xAA,0xFF,0xEA,0xFF,0xFF,0xFF,0xFF,0xFF,0xAA,0xFF,0xEA,0xFF,0xA9,0xFF,0xD5,0xFC,0xFC,0x3F,0x3F,0xFF,0x55,0xFF,0xEA,0xFF,0xAA,0xFF,0xEA,0xFF,0xFF,0xFF,0xFF,0xFF,0xAA,0xFF,0xEA,0xFF,0xA9,0xFF,0xD5,0xFC,0xFC,0x3F,0x3F,0xFF,0x55,0xFF,0xEA,0xFF,0xAA,0xFF,0xEA,0xFF,0xFF,0xFF,0xFF,0xFF,0xAA,0xFF,0xEA,0xFF,0xA9,0xFF,0xD5,0xFC,0xFC,0x3F,0x3F,0xFF,0xD5,0xFF,0xDA,0xFF,0xAA,0xFF,0xEA,0xFF,0xFF,0xFF,0xFF,0xFF,0xAA,0xFF,0xEA,0xFF,0xA5,0xFF,0xD7,0xFC,0xFC,0x0F,0x0F,0xFF,0xD5,0xFF,0xD6,0xFF,0xAA,0xFF,0xEA,0xFF,0xFF,0xFF,0xFF,0xFF,0xAA,0xFF,0xEA,0xFF,0x95,0xFF,0xD7,0xF0,0xF0,0x0F,0x0F,0xFF,0xF5,0xFF,0xD5,0xFF,0xAA,0xFF,0xEA,0xFF,0xAA,0xFF,0xEA,0xFF,0xAA,0xFF,0xEA,0xFF,0x55,0xFF,0xDF,0xF0,0xF0,0x03,0x03,0xFF,0xFF,0xFF,0xD5,0xFF,0x5A,0xFF,0xEA,0xFF,0xAA,0xFF,0xEA,0xFF,0xAA,0xFF,0xE5,0xFF,0x55,0xFF,0xFF,0xC0,0xC0,0x00,0x00,0x3F,0x3F,0xFF,0xD5,0xFF,0x55,0xFF,0xEA,0xFF,0xAA,0xFF,0xEA,0xFF,0xA9,0xFF,0xD5,0xFF,0x57,0xFC,0xFC,0x00,0x00,0x00,0x00,0x0F,0x0F,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xF0,0xF0,0x00,0x00,0x00,0x00,0x00,0x00,0xFF,0xFF,0xFF,0xF5,0xFF,0xD5,0xFF,0x55,0xFF,0xD5,0xFF,0x55,0xFF,0xDF,0xFF,0xFF,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x03,0x03,0xFF,0xFF,0xFF,0xFD,0xFF,0x55,0xFF,0xD5,0xFF,0x7F,0xFF,0xFF,0xC0,0xC0,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x0F,0x0F,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xF0,0xF0,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00 }; /* 48x24 wb=12 */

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
    if (input_fire_joy) input |= MOVE_FIRE | MOVE_BOMB;
    {
        static const unsigned char keys[4][3] = {
            {0x7F, 0x02, MOVE_LEFT},   /* O */
            {0xFE, 0x04, MOVE_RIGHT},  /* P */
            {0xDF, 0x02, MOVE_FIRE},   /* M */
            {0xEF, 0x08, MOVE_BOMB}    /* espaco: bomba */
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
 * Canal A: efeitos. Ruido no canal C: explosao/tiro inimigo.
 * Mixer 0x5C: IOA saida (bit6=1), IOB entrada (bit7=0), tom A
 * ligado, tons B/C desligados, ruido so no C. A varredura da
 * matriz reescreve este mesmo valor no reg7. */
static int sfx_frames;
static int sfx_kind; /*1 zapper 2 explosao aerea 3 bomba 4 morte
                        5 explosao no solo 6 fanfarra 7 tiro inimigo*/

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
        ay_tone(0, 60 + sfx_frames * 18, 10);          /* zapper */
    } else if (sfx_kind == 2) {
        ay_tone(0, 191 - ((30 - sfx_frames) / 8) * 32, 11);
    } else if (sfx_kind == 3) {
        ay_tone(0, 500 - sfx_frames * 20, 11);         /* bomba caindo */
    } else if (sfx_kind == 4) {
        ay_tone(0, 100 + (40 - sfx_frames) * 14, 12);  /* morte */
    } else if (sfx_kind == 5) {
        ay_tone(0, 700, 12);                           /* explosao solo */
        ay_noise(4, 8);
    } else if (sfx_kind == 6) {
        ay_tone(0, 255 - ((60 - sfx_frames) / 12) * 40, 11);
    } else {
        ay_noise(6, 10);                               /* tiro inimigo */
    }
}

/* ---------------- estado exposto (smoke test le pelo.map) ------- */
int ship_x, ship_y;
unsigned int score;
int lives;
int area_no;
int scroll_dist;
int shots_fired;
int bombs_dropped;
int air_kills;
int ground_kills;
int deaths_count;
int sols_found;
int bosses_killed;
int boss_on;
int boss_x, boss_y, boss_hp;
int sight_lock;
int invuln;
int air_on[6], air_x[6], air_y[6], air_type[6];
int ground_on[6], ground_x[6], ground_y[6], ground_type[6];
int bullet_on[3], bullet_x[3], bullet_y[3];
int bomb_on, bomb_tx, bomb_ty;
int ebul_on[4], ebul_x[4], ebul_y[4];

static unsigned int hi_score;
static int frame_no;
static int rng_state;
static int fire_cd, bomb_cd;
static int bomb_t, bomb_sx, bomb_sy;
static int air_vx[6], air_age[6];
static int ebul_vx[4], ebul_vy[4];
static int ground_next, air_next, wave_no, ground_seq;
static int enemy_fire_t, boss_dir, boss_t;
static int boss_fire_t, boss_spawn_t, scroll_acc;
static int next_extra;
static int sol_on, sol_state, sol_x, sol_y, sol_dist;
static int expl_on[4], expl_x[4], expl_y[4], expl_t[4];
static int hud_score, hud_lives, hud_area;

#define HUD_H 14
#define AREA_LEN 1800
#define NAIR 6
#define NGROUND 6
#define NBUL 3
#define NEBUL 4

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
        if (lives < 5)
            lives++;
        sfx_start(6);
    }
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
    if (x1 >= x2 + w2) return 0;
    if (x2 >= x1 + w1) return 0;
    if (y1 >= y2 + h2) return 0;
    if (y2 >= y1 + h1) return 0;
    return 1;
}

/* save-under generico: slots 0 nave, 1 mira, 2-4 tiros, 5 bomba,
 * 6-11 aereos, 12-17 terrestres, 18-21 tiros inimigos, 22 chefe,
 * 23 sol escondido, 24-27 explosoes. */
#define NSAVE 28
static unsigned char save_mem[2560];
static unsigned char save_bx[NSAVE], save_bw[NSAVE];
static unsigned char save_y[NSAVE], save_h[NSAVE], save_on[NSAVE];

static unsigned char *save_buf(int slot)
{
    if (slot < 22)
        return save_mem + slot * 80;
    if (slot == 22)
        return save_mem + 1760;
    return save_mem + 2160 + (slot - 23) * 80;
}

static void save_under(int slot, int x, int y, int w, int h)
{
    int bx = x >> 2;
    int bw = ((x + w + 3) >> 2) - bx;
    int r;
    unsigned char *dst = save_buf(slot);
    const unsigned char *src;
    if (bx < 0) bx = 0;
    if (bx > 31) bx = 31;
    if (bw < 1) bw = 1;
    if (bx + bw > 32) bw = 32 - bx;
    if (y < 0) y = 0;
    if (y + h > 192) h = 192 - y;
    if (h < 0) h = 0;
    save_bx[slot] = (unsigned char)bx;
    save_bw[slot] = (unsigned char)bw;
    save_y[slot] = (unsigned char)y;
    save_h[slot] = (unsigned char)h;
    save_on[slot] = 1;
    src = (const unsigned char *)(0x8000 + y * 32 + bx);
    for (r = 0; r < h; r++, src += 32, dst += bw)
        memcpy(dst, src, bw);
}

static void restore_under(int slot)
{
    int r, bw;
    unsigned char *dst;
    const unsigned char *src = save_buf(slot);
    if (!save_on[slot])
        return;
    save_on[slot] = 0;
    bw = save_bw[slot];
    dst = (unsigned char *)(0x8000 + save_y[slot] * 32 +
                            save_bx[slot]);
    for (r = 0; r < save_h[slot]; r++, dst += 32, src += bw)
        memcpy(dst, src, bw);
}

static void erase_entities(void)
{
    /* ordem inversa do desenho: quem foi desenhado por cima
     * (explosoes, nave, mira) apaga antes de quem esta embaixo
     * (terrestres), senao o save-under de cima repinta o sprite
     * de baixo ja apagado e a rolagem arrasta o fantasma. */
    static const unsigned char order[NSAVE] = {
        24, 25, 26, 27, 0, 1, 5, 18, 19, 20, 21,
        2, 3, 4, 6, 7, 8, 9, 10, 11, 22, 23,
        12, 13, 14, 15, 16, 17
    };
    int i;
    for (i = 0; i < NSAVE; i++)
        restore_under(order[i]);
}

/* rolagem: desloca a faixa de jogo (y=14..191) para baixo com
 * LDDR e desenha so a linha nova do topo (incremental). */
static unsigned char *sv_src, *sv_dst;
static int sv_count;
static void scroll_vram(void);
#asm
_scroll_vram:
    ld hl,(_sv_src)
    ld de,(_sv_dst)
    ld bc,(_sv_count)
    lddr
    ret
#endasm

/* ---------------- terreno procedural original ---------------- */
static const signed char river_tab[32] = {
    0, 6, 12, 17, 22, 26, 28, 29, 28, 26, 22, 17, 12, 6, 0, -6,
    -12, -17, -22, -26, -28, -29, -28, -26, -22, -17, -12, -6,
    0, 6, 12, 17
};

static void draw_terrain_row(int y, int wy)
{
    int center, width, band, cx, hash;
    unsigned char *row = (unsigned char *)(0x8000 + y * 32);
    memset(row, 0, 32);                          /* terra/floresta */
    band = wy & 255;
    if (band < 12)                               /* estrada */
        memset(row, 0x55, 32);
    center = 64 + river_tab[(wy >> 5) & 31];
    width = 16;
    if ((wy >> 6) & 1)
        width = 22;
    rect_fast(center - width / 2, y, width, 1, COL_BLUE); /* rio */
    if (band < 12) {                             /* ponte */
        rect_fast(center - width / 2, y, width, 1, COL_YELLOW);
        if (band == 0)
            rect_fast(center - width / 2, y, width, 1, COL_RED);
        if (band == 11)
            rect_fast(center - width / 2, y, width, 1, COL_RED);
    }
    if ((wy & 7) == 0) {                         /* mata/pontos */
        for (cx = 0; cx < 32; cx++) {
            hash = (cx * 5 + (wy >> 3)) & 7;
            if (hash == 0)
                rect_fast(cx * 4, y, 3, 1, COL_YELLOW);
            if (hash == 4)
                rect_fast(cx * 4 + 1, y, 2, 1, COL_BLUE);
        }
    }
    band = wy & 511;                             /* desenho no solo */
    if (band >= 380) {
        if (band < 430) {
            int t = band - 380;
            rect_fast(14 + t, y, 8, 1, COL_YELLOW);
            rect_fast(106 - t, y, 8, 1, COL_YELLOW);
            if ((t & 7) == 0)
                rect_fast(56, y, 16, 1, COL_YELLOW);
        }
    }
}

static void draw_playfield(void)
{
    int y;
    for (y = HUD_H; y < 192; y++)
        draw_terrain_row(y, scroll_dist + (191 - y));
}

static void scroll_terrain(int step)
{
    int y;
    sv_dst = (unsigned char *)(0x8000 + 191 * 32 + 31);
    sv_src = sv_dst - step * 32;
    sv_count = (192 - HUD_H - step) * 32;
    scroll_vram();
    scroll_dist += step;
    for (y = HUD_H; y < HUD_H + step; y++)
        draw_terrain_row(y, scroll_dist + (191 - y));
}

/* ---------------- HUD ---------------- */
static void draw_hud(int force)
{
    int i;
    if (force) {
        rect_fast(0, 0, 128, HUD_H, COL_BLUE);
        rect_fast(0, HUD_H - 1, 128, 1, COL_GREEN);
        draw_text(2, 2, "PONTOS", COL_GREEN, 1);
        draw_text(2, 8, "AREA", COL_GREEN, 1);
        draw_text(70, 2, "VIDAS", COL_GREEN, 1);
        hud_score = hud_lives = hud_area = -1;
    }
    if ((int)score != hud_score) {
        hud_score = (int)score;
        rect_fast(28, 2, 20, 5, COL_BLUE);
        draw_num(28, 2, score, 5, COL_YELLOW);
        mirror_score();
    }
    if (area_no != hud_area) {
        hud_area = area_no;
        rect_fast(22, 8, 12, 5, COL_BLUE);
        draw_num(22, 8, area_no, 2, COL_YELLOW);
    }
    if (lives != hud_lives) {
        hud_lives = lives;
        rect_fast(94, 1, 30, 6, COL_BLUE);
        for (i = 0; i < lives; i++) {
            if (i < 5) {
                rect_fast(94 + i * 6 + 1, 2, 3, 2, COL_YELLOW);
                rect_fast(94 + i * 6, 4, 5, 2, COL_RED);
            }
        }
    }
}

/* ---------------- entidades: desenho ---------------- */
static void spawn_explosion(int x, int y)
{
    int i;
    for (i = 0; i < 4; i++)
        if (!expl_on[i]) {
            expl_on[i] = 1;
            expl_x[i] = x;
            expl_y[i] = y;
            expl_t[i] = 12;
            return;
        }
}

static int sight_cx(void) { return ship_x + 6; }
static int sight_cy(void) { return ship_y - 28; }

static void compute_sight_lock(void)
{
    int i, dx, dy;
    sight_lock = 0;
    for (i = 0; i < NGROUND; i++) {
        if (ground_on[i]) {
            dx = ground_x[i] + 6 - sight_cx();
            if (dx < 0) dx = -dx;
            dy = ground_y[i] + 5 - sight_cy();
            if (dy < 0) dy = -dy;
            if (dx <= 14) {
                if (dy <= 12)
                    sight_lock = 1;
            }
        }
    }
    if (sol_on) {
        if (sol_state == 0) {
            dx = sol_x + 6 - sight_cx();
            if (dx < 0) dx = -dx;
            dy = sol_y + 6 - sight_cy();
            if (dy < 0) dy = -dy;
            if (dx <= 14) {
                if (dy <= 12)
                    sight_lock = 1;
            }
        }
    }
}

static void draw_entities(void)
{
    int i, c;
    for (i = 0; i < NGROUND; i++) {
        if (ground_on[i]) {
            if (ground_y[i] >= HUD_H) {
                if (ground_y[i] < 182) {
                    save_under(12 + i, ground_x[i], ground_y[i],
                               12, 10);
                    if (ground_type[i] == 0)
                        blit_sprite(ground_x[i], ground_y[i], 3, 10,
                                    spr_dome, 0);
                    else if (ground_type[i] == 1)
                        blit_sprite(ground_x[i], ground_y[i], 3, 10,
                                    spr_turret, 0);
                    else
                        blit_sprite(ground_x[i], ground_y[i], 3, 10,
                                    spr_tank, (frame_no >> 3) & 1);
                }
            }
        }
    }
    if (sol_on) {
        if (sol_state == 1) {
            if (sol_y >= HUD_H) {
                if (sol_y < 180) {
                    save_under(23, sol_x, sol_y, 12, 12);
                    blit_sprite(sol_x, sol_y, 3, 12, spr_sol, 0);
                }
            }
        }
    }
    if (boss_on) {
        save_under(22, boss_x, boss_y, 48, 24);
        blit_sprite(boss_x, boss_y, 12, 24, spr_boss, 0);
        /* nucleo pulsa */
        if ((frame_no >> 2) & 1)
            rect_fast(boss_x + 21, boss_y + 9, 6, 6, COL_YELLOW);
        else
            rect_fast(boss_x + 21, boss_y + 9, 6, 6, COL_RED);
    }
    for (i = 0; i < NAIR; i++) {
        if (air_on[i]) {
            if (air_y[i] >= HUD_H) {
                if (air_y[i] < 182) {
                    save_under(6 + i, air_x[i], air_y[i], 12, 10);
                    if (air_type[i] == 0)
                        blit_sprite(air_x[i], air_y[i], 3, 10,
                                    spr_disc, 0);
                    else if (air_type[i] == 1)
                        blit_sprite(air_x[i], air_y[i], 3, 10,
                                    spr_dart, air_vx[i] < 0);
                    else
                        blit_sprite(air_x[i], air_y[i], 3, 10,
                                    spr_spinner, (frame_no >> 2) & 1);
                }
            }
        }
    }
    for (i = 0; i < NBUL; i++) {
        if (bullet_on[i]) {
            save_under(2 + i, bullet_x[i], bullet_y[i], 2, 6);
            rect_fast(bullet_x[i], bullet_y[i], 2, 6, COL_YELLOW);
        }
    }
    for (i = 0; i < NEBUL; i++) {
        if (ebul_on[i]) {
            save_under(18 + i, ebul_x[i], ebul_y[i], 2, 4);
            rect_fast(ebul_x[i], ebul_y[i], 2, 4, COL_RED);
        }
    }
    if (bomb_on) {
        int bx = bomb_sx + (bomb_tx - bomb_sx) * bomb_t / 16;
        int by = bomb_sy + (bomb_ty - bomb_sy) * bomb_t / 16;
        int sz = 5 - bomb_t / 5;
        if (sz < 2) sz = 2;
        save_under(5, bx - 2, by - 2, 6, 6);
        rect_fast(bx - sz / 2, by - sz / 2, sz, sz, COL_RED);
        rect_fast(bx - 1, by - 1, 2, 2, COL_YELLOW);
    }
    /* mira da bomba, a frente da nave */
    compute_sight_lock();
    c = COL_YELLOW;
    if (sight_lock) {
        if ((frame_no >> 1) & 1)
            c = COL_RED;
    }
    save_under(1, sight_cx() - 6, sight_cy() - 6, 12, 13); /* ponta inferior incluida */
    rect_fast(sight_cx() - 6, sight_cy(), 4, 1, c);
    rect_fast(sight_cx() + 3, sight_cy(), 4, 1, c);
    rect_fast(sight_cx(), sight_cy() - 6, 1, 4, c);
    rect_fast(sight_cx(), sight_cy() + 3, 1, 4, c);
    rect_fast(sight_cx() - 1, sight_cy() - 1, 2, 2, c);
    /* nave */
    if (invuln > 0) {
        if ((frame_no >> 2) & 1)
            goto explosions;
    }
    save_under(0, ship_x, ship_y, 12, 12);
    blit_sprite(ship_x, ship_y, 3, 12, spr_ship, 0);
explosions:
    for (i = 0; i < 4; i++) {
        if (expl_on[i]) {
            if (expl_y[i] >= HUD_H) {
                if (expl_y[i] < 182) {
                    save_under(24 + i, expl_x[i], expl_y[i], 12, 10);
                    blit_sprite(expl_x[i], expl_y[i], 3, 10,
                                spr_expl, (expl_t[i] >> 2) & 1);
                }
            }
        }
    }
}

/* ---------------- geracao de inimigos ---------------- */
static void spawn_ground_at(int x, int y, int type)
{
    int i;
    for (i = 0; i < NGROUND; i++)
        if (!ground_on[i]) {
            ground_on[i] = 1;
            ground_x[i] = x;
            ground_y[i] = y;
            ground_type[i] = type;
            return;
        }
}

static void spawn_air_at(int x, int y, int type, int vx)
{
    int i;
    for (i = 0; i < NAIR; i++)
        if (!air_on[i]) {
            air_on[i] = 1;
            air_x[i] = x;
            air_y[i] = y;
            air_type[i] = type;
            air_vx[i] = vx;
            air_age[i] = 0;
            return;
        }
}

static void spawn_wave(void)
{
    int type = wave_no % 3;
    int base = 16 + rnd(72);
    int i;
    wave_no++;
    if (type == 0) {                    /* formacao de discos */
        for (i = 0; i < 4; i++)
            spawn_air_at(base + (i % 2) * 24 - 12,
                         HUD_H + (i / 2) * 16, 0, 0);
    } else if (type == 1) {             /* dardos diagonais */
        for (i = 0; i < 3; i++) {
            if (base < 64)
                spawn_air_at(base + i * 18, HUD_H + i * 14, 1, 1);
            else
                spawn_air_at(base - i * 18, HUD_H + i * 14, 1, -1);
        }
    } else {                            /* giradores */
        spawn_air_at(base, HUD_H, 2, 1);
        spawn_air_at(116 - base, HUD_H + 20, 2, -1);
    }
}

static void fire_ebullet(int x, int y)
{
    int i;
    for (i = 0; i < NEBUL; i++)
        if (!ebul_on[i]) {
            ebul_on[i] = 1;
            ebul_x[i] = x;
            ebul_y[i] = y;
            ebul_vy[i] = 3;
            ebul_vx[i] = 0;
            if (ship_x + 6 > x + 12)
                ebul_vx[i] = 1;
            if (ship_x + 6 < x - 12)
                ebul_vx[i] = -1;
            sfx_start(7);
            return;
        }
}

static void setup_area(void)
{
    int i;
    scroll_dist = 0;
    boss_on = 0;
    for (i = 0; i < NAIR; i++) air_on[i] = 0;
    for (i = 0; i < NGROUND; i++) ground_on[i] = 0;
    for (i = 0; i < NBUL; i++) bullet_on[i] = 0;
    for (i = 0; i < NEBUL; i++) ebul_on[i] = 0;
    for (i = 0; i < 4; i++) expl_on[i] = 0;
    bomb_on = 0;
    ground_next = 260;
    air_next = 240;
    wave_no = area_no - 1;
    ground_seq = 0;
    enemy_fire_t = 150;
    scroll_acc = 0;
    sol_on = 0;
    sol_state = 0;
    sol_dist = 700 + rnd(700);
    sol_x = 14 + rnd(92);
    sol_y = -20;
    /* primeiros alvos terrestres da area */
    spawn_ground_at(58, 124, 0);
    spawn_ground_at(18, 56, 1);
    spawn_ground_at(94, 82, 2);
    draw_hud(1);
    draw_playfield();
}

static void respawn_ship(void)
{
    int i;
    ship_x = 58;
    ship_y = 158;
    invuln = 120;
    for (i = 0; i < NEBUL; i++) ebul_on[i] = 0;
    for (i = 0; i < NBUL; i++) bullet_on[i] = 0;
    bomb_on = 0;
}

/* ---------------- atualizacao ----------------
 * devolve 1 se a nave morreu neste quadro */
static int update_game(int input)
{
    int i, j, died = 0;

    /* nave */
    if (input & MOVE_LEFT) ship_x -= 2;
    if (input & MOVE_RIGHT) ship_x += 2;
    if (input & MOVE_UP) ship_y -= 2;
    if (input & MOVE_DOWN) ship_y += 2;
    if (ship_x < 2) ship_x = 2;
    if (ship_x > 114) ship_x = 114;
    if (ship_y < 64) ship_y = 64;
    if (ship_y > 176) ship_y = 176;
    if (invuln > 0) invuln--;
    if (fire_cd > 0) fire_cd--;
    if (bomb_cd > 0) bomb_cd--;

    /* zapper: tiro contra alvos aereos */
    if (input & MOVE_FIRE) {
        if (fire_cd == 0) {
            for (i = 0; i < NBUL; i++) {
                if (!bullet_on[i]) {
                    bullet_on[i] = 1;
                    bullet_x[i] = ship_x + 5;
                    bullet_y[i] = ship_y - 6;
                    shots_fired++;
                    fire_cd = 7;
                    sfx_start(1);
                    break;
                }
            }
        }
    }
    /* blaster: bomba na mira, contra alvos terrestres */
    if (input & MOVE_BOMB) {
        if (bomb_cd == 0) {
            if (!bomb_on) {
                bomb_on = 1;
                bomb_t = 0;
                bomb_sx = ship_x + 6;
                bomb_sy = ship_y + 4;
                bomb_tx = sight_cx();
                bomb_ty = sight_cy();
                bombs_dropped++;
                bomb_cd = 28;
                sfx_start(3);
            }
        }
    }

    /* rolagem e geracao (pausa durante a nave-mae): bloco de
     * 4 pixels a cada 4 quadros, para o LDDR nao comer o quadro */
    if (!boss_on) {
        scroll_acc++;
        if (scroll_acc >= 4) {
            scroll_acc = 0;
            scroll_terrain(4);
            for (i = 0; i < NGROUND; i++) {
                if (ground_on[i]) {
                    ground_y[i] += 4;
                    if (ground_y[i] > 190)
                        ground_on[i] = 0;
                }
            }
            if (sol_on) {
                sol_y += 4;
                if (sol_y > 190)
                    sol_on = 0;
            }
            for (i = 0; i < 4; i++) {
                if (expl_on[i])
                    expl_y[i] += 4;
            }
            if (bomb_on) {
                bomb_ty += 4;
                bomb_sy += 4;
            }
            if (scroll_dist >= sol_dist) {
                if (!sol_on) {
                    if (sol_state == 0) {
                        sol_on = 1;
                        sol_y = HUD_H;
                    }
                }
            }
            if (scroll_dist >= ground_next) {
                int gap = 120 - area_no * 8;
                if (gap < 62) gap = 62;
                ground_next = scroll_dist + gap + rnd(60);
                spawn_ground_at(6 + rnd(104), HUD_H, ground_seq % 3);
                ground_seq++;
            }
            if (scroll_dist >= air_next) {
                int gap = 300 - area_no * 20;
                if (gap < 170) gap = 170;
                air_next = scroll_dist + gap + rnd(80);
                spawn_wave();
            }
            if (scroll_dist >= AREA_LEN) {
                boss_on = 1;
                boss_x = 40;
                boss_y = 24;
                boss_dir = 1;
                boss_t = 0;
                boss_fire_t = 75;
                boss_spawn_t = 170;
                boss_hp = 20 + area_no * 6;
                for (i = 0; i < NAIR; i++) air_on[i] = 0;
                sfx_start(6);
            }
        }
    }

    /* nave-mae */
    if (boss_on) {
        boss_t++;
        if ((boss_t & 1) == 0)
            boss_x += boss_dir;
        if (boss_x <= 6) boss_dir = 1;
        if (boss_x >= 74) boss_dir = -1;
        boss_y = 24 + ((boss_t >> 4) & 7);
        if (--boss_fire_t <= 0) {
            boss_fire_t = 75;
            fire_ebullet(boss_x + 6, boss_y + 22);
            fire_ebullet(boss_x + 23, boss_y + 24);
            fire_ebullet(boss_x + 40, boss_y + 22);
        }
        if (--boss_spawn_t <= 0) {
            boss_spawn_t = 170;
            spawn_air_at(boss_x + 18, boss_y + 26, 0, 0);
        }
    }

    /* aereos */
    for (i = 0; i < NAIR; i++) {
        if (!air_on[i])
            continue;
        air_age[i]++;
        if (air_type[i] == 0) {                 /* disco */
            air_y[i] += 2;
            if ((air_age[i] & 3) == 0) {
                if ((air_age[i] >> 4) & 1)
                    air_x[i]++;
                else
                    air_x[i]--;
            }
        } else if (air_type[i] == 1) {          /* dardo */
            air_y[i] += 3;
            air_x[i] += air_vx[i];
            if (air_x[i] <= 2) air_vx[i] = 1;
            if (air_x[i] >= 114) air_vx[i] = -1;
        } else {                                /* girador */
            air_y[i] += 1;
            if ((air_age[i] & 1) == 0) {
                if ((air_age[i] >> 3) & 1)
                    air_x[i] += 2;
                else
                    air_x[i] -= 2;
            }
        }
        if (air_x[i] < 0) air_x[i] = 0;
        if (air_x[i] > 116) air_x[i] = 116;
        if (air_y[i] > 190)
            air_on[i] = 0;
    }

    /* tiros inimigos: torres e giradores */
    if (enemy_fire_t > 0)
        enemy_fire_t--;
    else {
        int base = 130 - area_no * 10;
        if (base < 60) base = 60;
        enemy_fire_t = base + rnd(50);
        for (i = 0; i < NGROUND; i++) {
            if (ground_on[i]) {
                if (ground_type[i] == 1) {
                    if (ground_y[i] > 30) {
                        if (ground_y[i] < 150) {
                            fire_ebullet(ground_x[i] + 5,
                                         ground_y[i] + 10);
                            break;
                        }
                    }
                }
            }
        }
    }

    /* tiros da nave */
    for (i = 0; i < NBUL; i++) {
        if (!bullet_on[i])
            continue;
        bullet_y[i] -= 6;
        if (bullet_y[i] < HUD_H) {
            bullet_on[i] = 0;
            continue;
        }
        for (j = 0; j < NAIR; j++) {
            if (air_on[j]) {
                if (boxes_overlap(bullet_x[i], bullet_y[i], 2, 6,
                                  air_x[j] + 1, air_y[j], 10, 10)) {
                    bullet_on[i] = 0;
                    air_on[j] = 0;
                    air_kills++;
                    if (air_type[j] == 0) add_score(100);
                    else if (air_type[j] == 1) add_score(150);
                    else add_score(200);
                    spawn_explosion(air_x[j], air_y[j]);
                    sfx_start(2);
                    break;
                }
            }
        }
        if (bullet_on[i]) {
            if (boss_on) {
                if (boxes_overlap(bullet_x[i], bullet_y[i], 2, 6,
                                  boss_x + 20, boss_y + 8, 8, 8)) {
                    bullet_on[i] = 0;
                    boss_hp--;
                    spawn_explosion(boss_x + 18, boss_y + 6);
                    sfx_start(2);
                    if (boss_hp <= 0) {
                        boss_on = 0;
                        bosses_killed++;
                        add_score(2000);
                        spawn_explosion(boss_x + 4, boss_y + 6);
                        spawn_explosion(boss_x + 34, boss_y + 6);
                        sfx_start(6);
                        area_no++;
                        setup_area();
                        respawn_ship();
                        invuln = 150;
                    }
                }
            }
        }
    }

    /* bomba: explode na mira */
    if (bomb_on) {
        bomb_t++;
        if (bomb_t >= 16) {
            bomb_on = 0;
            spawn_explosion(bomb_tx - 6, bomb_ty - 5);
            sfx_start(5);
            for (i = 0; i < NGROUND; i++) {
                if (ground_on[i]) {
                    int dx = ground_x[i] + 6 - bomb_tx;
                    int dy = ground_y[i] + 5 - bomb_ty;
                    if (dx < 0) dx = -dx;
                    if (dy < 0) dy = -dy;
                    if (dx <= 15) {
                        if (dy <= 13) {
                            ground_on[i] = 0;
                            ground_kills++;
                            if (ground_type[i] == 0) add_score(200);
                            else if (ground_type[i] == 1)
                                add_score(300);
                            else add_score(250);
                        }
                    }
                }
            }
            if (sol_on) {
                if (sol_state == 0) {
                    int dx = sol_x + 6 - bomb_tx;
                    int dy = sol_y + 6 - bomb_ty;
                    if (dx < 0) dx = -dx;
                    if (dy < 0) dy = -dy;
                    if (dx <= 15) {
                        if (dy <= 13) {
                            sol_state = 1;
                            sols_found++;
                            add_score(1000);
                            sfx_start(6);
                        }
                    }
                }
            }
        }
    }

    /* tiros inimigos em voo */
    for (i = 0; i < NEBUL; i++) {
        if (!ebul_on[i])
            continue;
        ebul_y[i] += ebul_vy[i];
        ebul_x[i] += ebul_vx[i];
        if (ebul_y[i] > 190) ebul_on[i] = 0;
        if (ebul_x[i] < 0) ebul_on[i] = 0;
        if (ebul_x[i] > 126) ebul_on[i] = 0;
    }

    for (i = 0; i < 4; i++) {
        if (expl_on[i]) {
            expl_t[i]--;
            if (expl_t[i] <= 0)
                expl_on[i] = 0;
        }
    }

    /* morte da nave */
    if (invuln <= 0) {
        for (i = 0; i < NAIR; i++) {
            if (air_on[i]) {
                if (boxes_overlap(ship_x + 2, ship_y + 2, 8, 9,
                                  air_x[i] + 1, air_y[i] + 1,
                                  10, 8))
                    died = 1;
            }
        }
        for (i = 0; i < NEBUL; i++) {
            if (ebul_on[i]) {
                if (boxes_overlap(ship_x + 2, ship_y + 2, 8, 9,
                                  ebul_x[i], ebul_y[i], 2, 4))
                    died = 1;
            }
        }
        if (boss_on) {
            if (boxes_overlap(ship_x + 2, ship_y + 2, 8, 9,
                              boss_x + 2, boss_y + 2, 44, 20))
                died = 1;
        }
    }
    return died;
}

static void play_game(void)
{
    score = 0;
    lives = 3;
    area_no = 1;
    shots_fired = 0;
    bombs_dropped = 0;
    air_kills = 0;
    ground_kills = 0;
    deaths_count = 0;
    sols_found = 0;
    bosses_killed = 0;
    next_extra = 10000;
    fire_cd = 0;
    bomb_cd = 0;
    rng_state = (int)ticks | 1;
    setup_area();
    respawn_ship();
    invuln = 60;

    while (lives > 0) {
        int input, died, i, j, dt, step;
        unsigned int now = ticks;
        static unsigned int last_ticks;
        dt = (int)((now - last_ticks) / 12U);
        last_ticks = now;
        if (dt < 1) dt = 1;
        if (dt > 3) dt = 3;
        frame_no++;
        input = read_input();
        erase_entities();
        died = 0;
        for (step = 0; step < dt; step++) {
            if (!died)
                died = update_game(input);
        }
        if (died) {
            lives--;
            deaths_count++;
            draw_hud(0);
            sfx_start(4);
            spawn_explosion(ship_x, ship_y);
            for (i = 0; i < 24; i++) {
                erase_entities();
                if (!boss_on) {
                    if ((i & 3) == 3) {
                        scroll_terrain(4);
                        for (j = 0; j < NGROUND; j++) {
                            if (ground_on[j]) {
                                ground_y[j] += 4;
                                if (ground_y[j] > 190)
                                    ground_on[j] = 0;
                            }
                        }
                    }
                }
                draw_entities();
                sfx_tick(2);
                frame_wait();
                frame_no++;
            }
            sound_off();
            if (lives <= 0)
                return;
            respawn_ship();
            continue;
        }
        draw_entities();
        draw_hud(0);
        sfx_tick(dt);
        frame_wait();
    }
}

/* ---------------- titulo e fim de jogo -------------------------- */
static void draw_title(void)
{
    int i;
    area_no = 1;
    score = 0;
    lives = 3;
    rng_state = 12345;
    setup_area();
    ship_x = 58;
    ship_y = 112;
    invuln = 0;
    spawn_air_at(24, 96, 0, 0);
    spawn_air_at(92, 96, 0, 0);
    spawn_air_at(58, 78, 2, 1);
    draw_entities();
    rect_fast(0, 0, 128, HUD_H, COL_BLUE);
    rect_fast(8, 16, 112, 52, COL_BLUE);
    draw_text_c(18, "TINY", COL_YELLOW, 3);
    draw_text_c(36, "XEVIOUS", COL_YELLOW, 3);
    draw_text_c(56, "MC-1000 PL48", COL_YELLOW, 1);
    rect_fast(4, 132, 120, 60, COL_BLUE);
    draw_text_c(136, "TIRO NOS AEREOS", COL_YELLOW, 1);
    draw_text_c(145, "BOMBA NA MIRA - SOLO", COL_GREEN, 1);
    draw_text_c(154, "O P Q A MOVE M TIRO", COL_GREEN, 1);
    draw_text_c(163, "ESPACO BOMBA", COL_GREEN, 1);
    if (hi_score > 0) {
        draw_text(30, 172, "RECORDE", COL_GREEN, 1);
        draw_num(62, 172, hi_score, 5, COL_YELLOW);
    }
    rect_fast(8, 183, 112, 7, COL_BLUE);
    draw_text_c(184, "M TECLADO - FOGO JOYSTICK", COL_YELLOW, 1);
    for (i = 0; i < NSAVE; i++)
        save_on[i] = 0;         /* titulo estatico, sem apagar */
}

static void title_screen(void)
{
    int input, prev = 0xFFFF;
    draw_title();
    for (;;) {
        input = read_input();
        if (input & MOVE_FIRE) {
            if (!(prev & MOVE_FIRE)) {
                control_joystick_mode = 0;
                if (input_fire_joy) {
                    if (!input_fire_key)
                        control_joystick_mode = 1;
                }
                return;
            }
        }
        prev = input;
        frame_wait();
        frame_no++;
    }
}

static void game_over_screen(void)
{
    int input, prev = 0xFFFF;
    rect_fast(14, 52, 100, 88, COL_GREEN);
    rect_fast(16, 54, 96, 84, COL_BLUE);
    draw_text_c(64, "FIM DE JOGO", COL_RED, 2);
    draw_text_c(62, "FIM DE JOGO", COL_YELLOW, 2);
    draw_text(26, 86, "PONTOS", COL_GREEN, 1);
    draw_num(54, 86, score, 5, COL_YELLOW);
    draw_text(26, 96, "AREA", COL_GREEN, 1);
    draw_num(54, 96, area_no, 2, COL_YELLOW);
    draw_text(26, 106, "RECORDE", COL_GREEN, 1);
    draw_num(58, 106, hi_score, 5, COL_YELLOW);
    if (score >= hi_score) {
        if (score > 0)
            draw_text_c(120, "NOVO RECORDE!", COL_RED, 1);
    }
    draw_text_c(130, "FOGO VOLTA", COL_GREEN, 1);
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
