/*
 * EGGY MC-1000 - conversao homebrew para o CCE MC-1000
 * ----------------------------------------------------------------
 * EXIGE ROM B + expansao PL48 (48 KB de RAM): o original do
 * NEC PC-6001 e de 32 KB e esta conversao usa o escopo maior
 * (mundo de 512 px que gira em loop, 20 fases, 5 setores,
 * radar, particulas, baixo no AY). Nao roda no MC-1000 base
 * de 16 KB. Conjunto "PC 6001 - PL48 + MC 1000".
 *
 * Recriacao ORIGINAL, escrita do zero em C (z88dk, alvo
 * +mc1000), das regras publicamente descritas de Eggy
 * (Bothtec, 1985; PC-6001): o robo bipede Ena defende o
 * planeta Eggy num plano horizontal que gira sem fim,
 * recolhendo suprimentos lancados de paraquedas. A arma so
 * atira no ar, na diagonal para baixo; para pular e preciso
 * agachar segurando para baixo e soltar (a altura depende do
 * tempo agachado). O combustivel e ao mesmo tempo relogio e
 * vida: acaba, fim de jogo. Zorums atingidos uma vez ficam
 * piscando e podem ser colhidos ao passar por cima para
 * repor combustivel; humanos atingidos viram Zorums. Cada
 * fase pede uma cota de suprimentos e paga bonus pelos
 * civis vivos. Nenhuma ROM foi baixada e nenhum codigo,
 * desenho ou som do original foi copiado: sprites, telas e
 * sons sao originais, feitos para o hardware do MC-1000.
 * Credito: Preparado por Marcelo Coelho Silva.
 *
 * Motor reaproveitado dos portes provados (Freeway/H.E.R.O./
 * Canyon Climber MC-1000):
 *  - Modo de jogo do MC-1000: fita principal -subtype=gaming
 *    (TLOAD, origem 0x0100, entrada 0x0200), pagina de
 *    variaveis 0x0100-0x01FF reinicializada na partida,
 *    placar espelhado em MC_SCOREA/MC_SCOREB e IRQ da ROM
 *    NAO encadeada. Codigo/dados/BSS abaixo de 0x8000 (a
 *    janela 0x8000-0x9FFF e a VRAM comutada).
 *  - MC6847 em CG6: 128x192, 4 cores, VRAM em 0x8000, porta
 *    0x80 = 0x98 (CSS=0: verde/amarelo/azul/vermelho). CSS=0
 *    e o certo aqui: azul do ceu e do radar, verde das
 *    colinas e dos paraquedas, amarelo da Ena e dos
 *    suprimentos, vermelho dos Zorums e do perigo. O CSS=1
 *    (buff/ciano/magenta/laranja) daria ceu magenta e
 *    tiraria o verde e o vermelho que separam aliado de
 *    inimigo de relance. RG6 (256x192, 2 cores) foi
 *    descartado: o radar e os estados (Zorum piscando,
 *    suprimento, civil) pedem cor mais do que resolucao.
 *  - Desenho incremental: entidades apagadas por save-under;
 *    a rolagem desloca so a faixa do solo (y 100-167) em
 *    passos de 4 px e desenha a coluna nova que entra; o
 *    ceu nao e repintado. HUD e radar atualizam so quando
 *    mudam (radar a cada poucos quadros, area pequena).
 *  - AY-3-8910 direto, reg7 reescrito a cada varredura da
 *    matriz; efeitos no canal A, baixo no B, ruido no C.
 *  - Joystick 1 em paralelo a linha Y1 (sobe=I, desce=Q,
 *    esquerda=Y, direita=1, fogo=9). Quem comeca escolhe o
 *    modo: fogo = joystick (Q agacha); M/espaco = teclado
 *    (A agacha, O/P lados, M/espaco fogo). Sem isso Q
 *    geraria sobe+desce e cancelaria.
 *  - IRQ propria de 368 Hz so contando ticks; movimento
 *    compensado por dt (passos por quadro).
 *
 * Controles: O/P ou joystick andar; segurar A/baixo agacha,
 * soltar pula; fogo (M/espaco ou botao) so atira no ar, na
 * diagonal para baixo na direcao encarada.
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

#define HUD_H       16
#define GROUND_FEET 164
#define ENA_W       14
#define ENA_H       16
#define WORLD_W     512
#define NSUP        4
#define NZOR        6
#define NHUM        4
#define NDRONE      3
#define NBUL        6
#define NESHT       6
#define NMINE       6
#define NPART       24
#define NSTAGE      20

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
    {'W', {5,5,7,7,5}}, {'X', {5,5,2,5,5}}, {'Z', {7,1,2,4,7}},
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


static const unsigned char spr_ena[] = { 0x00,0x00,0xFF,0x55,0xF0,0x50,0x00,0x00,0x0F,0x05,0xFF,0x00,0xFF,0x05,0x00,0x00,0x3F,0x10,0xFF,0x55,0xFF,0x50,0xC0,0x40,0x3F,0x11,0xFF,0x6A,0xFF,0x94,0xC0,0x40,0xFF,0x51,0xFF,0x65,0xFF,0x94,0xF0,0x50,0xFF,0x51,0xFF,0x55,0xFF,0x54,0xF0,0x50,0x3F,0x10,0xFF,0x7F,0xFF,0xD0,0xC0,0x40,0x0F,0x05,0xFF,0x3F,0xFF,0xC5,0x00,0x00,0x03,0x01,0xFF,0x55,0xFC,0x54,0x00,0x00,0x0F,0x00,0xFF,0x55,0xFF,0x50,0x00,0x00,0x3F,0x00,0xFF,0x55,0xFF,0x50,0xC0,0x00,0x3C,0x00,0x3F,0x15,0xC3,0x40,0xC0,0x00,0x00,0x00,0x30,0x10,0xC0,0x40,0x00,0x00,0x00,0x00,0xF0,0x50,0xF0,0x50,0x00,0x00,0x03,0x01,0xF0,0x50,0xFC,0x54,0x00,0x00,0x0F,0x0F,0xF0,0xF0,0xFF,0xFF,0x00,0x00 }; /* 14x16 wb=4 */
static const unsigned char spr_ena_crouch[] = { 0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0xFF,0x55,0xF0,0x50,0x00,0x00,0x0F,0x05,0xFF,0x00,0xFF,0x05,0x00,0x00,0x3F,0x10,0xFF,0x55,0xFF,0x50,0xC0,0x40,0x3F,0x11,0xFF,0x6A,0xFF,0x94,0xC0,0x40,0xFF,0x51,0xFF,0x65,0xFF,0x94,0xF0,0x50,0xFF,0x51,0xFF,0x55,0xFF,0x54,0xF0,0x50,0x3F,0x10,0xFF,0x7F,0xFF,0xD0,0xC0,0x40,0x0F,0x05,0xFF,0x3F,0xFF,0xC5,0x00,0x00,0x3F,0x00,0xFF,0x55,0xFF,0x50,0xC0,0x00,0xFF,0x00,0xFF,0x55,0xFF,0x50,0xF0,0x00,0x0F,0x0F,0xF0,0xF0,0xFF,0xFF,0x00,0x00,0x3F,0x3F,0xF0,0xF0,0xFF,0xFF,0xC0,0xC0 }; /* 14x16 wb=4 */
static const unsigned char spr_ena_air[] = { 0x00,0x00,0xFF,0x55,0xF0,0x50,0x00,0x00,0x0F,0x05,0xFF,0x00,0xFF,0x05,0x00,0x00,0x3F,0x10,0xFF,0x55,0xFF,0x50,0xC0,0x40,0x3F,0x11,0xFF,0x6A,0xFF,0x94,0xC0,0x40,0xFF,0x51,0xFF,0x65,0xFF,0x94,0xF0,0x50,0xFF,0x51,0xFF,0x55,0xFF,0x54,0xF0,0x50,0x3F,0x10,0xFF,0x7F,0xFF,0xD0,0xC0,0x40,0x0F,0x05,0xFF,0x3F,0xFF,0xC5,0x00,0x00,0x03,0x01,0xFF,0x55,0xFC,0x54,0x00,0x00,0x0F,0x00,0xFF,0x55,0xFF,0x50,0x00,0x00,0x3F,0x00,0xFF,0x55,0xFF,0x50,0xC0,0x00,0x3C,0x00,0x3F,0x15,0xC3,0x40,0xC0,0x00,0x00,0x00,0xF0,0x50,0xF0,0x50,0x00,0x00,0x03,0x01,0xC0,0x40,0x3C,0x14,0x00,0x00,0x0F,0x05,0x00,0x00,0x0F,0x05,0x00,0x00,0x3F,0x3F,0x00,0x00,0x0F,0x0F,0xC0,0xC0 }; /* 14x16 wb=4 */
static const unsigned char spr_zorum[] = { 0x03,0x03,0xFF,0xFF,0xC0,0xC0,0x3F,0x3D,0xFF,0x55,0xFC,0x7C,0xFF,0xDF,0xFF,0xD7,0xFF,0xF7,0xFF,0xDE,0xFF,0xAA,0xFF,0xB7,0x3F,0x3D,0xFF,0x96,0xFC,0x7C,0x0F,0x0F,0xFF,0x55,0xF0,0xF0,0x3F,0x3F,0xFF,0xFF,0xFC,0xFC,0xFC,0xFC,0xFF,0x55,0x3F,0x3F,0xF0,0xF0,0xFF,0x7D,0x0F,0x0F,0x00,0x00,0xC3,0xC3,0x00,0x00,0x03,0x03,0xC3,0xC3,0xC0,0xC0,0x0F,0x0F,0xC3,0xC3,0xF0,0xF0 }; /* 12x12 wb=3 */
static const unsigned char spr_zorum2[] = { 0x03,0x03,0xFF,0xFF,0xC0,0xC0,0x3F,0x3D,0xFF,0x55,0xFC,0x7C,0xFF,0xDF,0xFF,0xD7,0xFF,0xF7,0xFF,0xDE,0xFF,0xAA,0xFF,0xB7,0x3F,0x3D,0xFF,0x96,0xFC,0x7C,0x0F,0x0F,0xFF,0x55,0xF0,0xF0,0x3F,0x3F,0xFF,0xFF,0xFC,0xFC,0xFC,0xFC,0xFF,0x55,0x3F,0x3F,0xF0,0xF0,0xFF,0x7D,0x0F,0x0F,0x03,0x03,0x00,0x00,0xC0,0xC0,0x0F,0x0F,0x00,0x00,0xF0,0xF0,0x3F,0x3F,0x00,0x00,0xFC,0xFC }; /* 12x12 wb=3 */
static const unsigned char spr_human[] = { 0x0F,0x05,0xF0,0x50,0x3F,0x10,0xFC,0x04,0x3F,0x11,0xFC,0x44,0x0F,0x05,0xF0,0x50,0x03,0x00,0xC0,0x00,0x0F,0x00,0xF0,0x00,0x3F,0x00,0xFC,0x00,0xCF,0x00,0xF3,0x00,0x03,0x00,0xC0,0x00,0x0C,0x00,0x30,0x00,0x3C,0x00,0x3C,0x00,0xF0,0x50,0x0F,0x05 }; /* 8x12 wb=2 */
static const unsigned char spr_supply[] = { 0x0F,0x00,0xFF,0x00,0xF0,0x00,0x3F,0x05,0xFF,0x55,0xFC,0x50,0xFF,0x10,0xFF,0x00,0xFF,0x04,0xC3,0x00,0x00,0x00,0xC3,0x00,0x30,0x00,0xC3,0x00,0x0C,0x00,0x0C,0x00,0x3C,0x00,0x30,0x00,0x03,0x00,0x00,0x00,0xC0,0x00,0x00,0x00,0xFF,0x55,0x00,0x00,0x03,0x01,0xFF,0xFF,0xC0,0x40,0x03,0x01,0xFF,0xD7,0xC0,0x40,0x03,0x01,0xFF,0xFF,0xC0,0x40,0x03,0x01,0xFF,0xD7,0xC0,0x40,0x03,0x01,0xFF,0xFF,0xC0,0x40,0x00,0x00,0xFF,0x55,0x00,0x00 }; /* 12x14 wb=3 */
static const unsigned char spr_drone[] = { 0x00,0x00,0x3C,0x3C,0x00,0x00,0x03,0x03,0xFF,0xFF,0xC0,0xC0,0x3F,0x3D,0xFF,0x55,0xFC,0x7C,0xFF,0xFD,0xFF,0xAA,0xFF,0x7F,0xFF,0xFD,0xFF,0x55,0xFF,0x7F,0x3C,0x3C,0xFF,0xFF,0x3C,0x3C,0x00,0x00,0xC3,0xC3,0x00,0x00,0x03,0x03,0xC3,0xC3,0xC0,0xC0 }; /* 12x8 wb=3 */
static const unsigned char spr_mine[] = { 0x00,0x00,0x3C,0x14,0x00,0x00,0x00,0x00,0xFF,0x7D,0x00,0x00,0x03,0x03,0xFF,0xFF,0xC0,0xC0,0x0F,0x0F,0xFF,0x7D,0xF0,0xF0,0x3F,0x3F,0xFF,0xFF,0xFC,0xFC,0xFF,0xFF,0xFF,0x55,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0x00,0x00,0x00,0x00,0x00,0x00 }; /* 12x8 wb=3 */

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
 * Canal A: efeitos. Canal B: linha de baixo. Ruido no C.
 * Mixer 0x5C: IOA saida (bit6=1), IOB entrada (bit7=0),
 * tons A/B ligados, tom C desligado, ruido so no C. A
 * varredura da matriz reescreve este mesmo valor no reg7. */
static int sfx_frames;
static int sfx_kind; /*1 pulo 2 tiro 3 suprimento 4 colheita
                        5 dano 6 explosao 7 fase 8 transformacao*/
static int music_on;
static int music_step;
static int music_timer;
static const unsigned char bass_line[16] = {
    214, 214, 0, 214, 180, 0, 214, 0,
    160, 160, 0, 160, 191, 0, 143, 0
};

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
    music_on = 0;
    music_step = 0;
    music_timer = 0;
}

static void sound_off(void)
{
    ay_tone(0, 0, 0);
    ay_tone(1, 0, 0);
    ay_noise(16, 0);
    sfx_frames = 0;
    music_on = 0;
}

static void sfx_start(int kind)
{
    sfx_kind = kind;
    if (kind == 1) sfx_frames = 10;
    else if (kind == 2) sfx_frames = 5;
    else if (kind == 3) sfx_frames = 24;
    else if (kind == 4) sfx_frames = 30;
    else if (kind == 5) sfx_frames = 16;
    else if (kind == 6) sfx_frames = 36;
    else if (kind == 7) sfx_frames = 70;
    else sfx_frames = 22;
}

static void sfx_tick(int dt)
{
    if (music_on) {
        music_timer -= dt;
        if (music_timer <= 0) {
            int period = bass_line[music_step & 15];
            music_timer = 9;
            music_step++;
            if (period > 0)
                ay_tone(1, period * 2, 6);
            else
                ay_tone(1, 0, 0);
        }
    }
    if (sfx_frames <= 0)
        return;
    sfx_frames -= dt;
    if (sfx_frames <= 0) {
        ay_tone(0, 0, 0);
        ay_noise(16, 0);
    } else if (sfx_kind == 1) {
        ay_tone(0, 70 + sfx_frames * 16, 10);          /* pulo */
    } else if (sfx_kind == 2) {
        ay_noise(3, 9);                                /* tiro */
        ay_tone(0, 90, 7);
    } else if (sfx_kind == 3) {
        ay_tone(0, 191 - ((24 - sfx_frames) / 6) * 32, 11);
    } else if (sfx_kind == 4) {
        ay_tone(0, 255 - ((30 - sfx_frames) / 6) * 28, 11);
    } else if (sfx_kind == 5) {
        ay_tone(0, 320 - sfx_frames * 8, 12);          /* dano */
        ay_noise(8, 7);
    } else if (sfx_kind == 6) {
        ay_noise(12, 12);                              /* explosao */
        ay_tone(0, 500 - sfx_frames * 6, 10);
    } else if (sfx_kind == 7) {
        ay_tone(0, 255 - ((70 - sfx_frames) / 14) * 36, 11);
    } else {
        ay_tone(0, 140 + (22 - sfx_frames) * 12, 11);  /* virou Zorum */
    }
}

/* ---------------- estado exposto (smoke test le pelo.map) ------- */
int ena_x, ena_y;               /* mundo 0-511, topo do sprite */
int cam_x;                      /* camera desenhada (mundo) */
int stage_no;                   /* 1..20 */
int cycle_no;                   /* voltas completas de 20 fases */
unsigned int score;
int fuel;                       /* 0..1000: relogio e vida */
int quota;                      /* suprimentos da fase */
int collected;
int civilians;                  /* civis vivos na fase */
int crouch_charge;
int grounded;
int jumps_count;
int shots_fired;
int harvests;
int transforms;
int stages_cleared;
int supplies_lost;
int invuln;
int supply_x[NSUP], supply_y[NSUP], supply_on[NSUP];
int supply_state[NSUP];         /* 0 caindo, 1 no chao */
int zorum_x[NZOR], zorum_on[NZOR];
int zorum_state[NZOR];          /* 1 ativo, 2 piscando/colhivel */
int human_x[NHUM], human_on[NHUM];
int drone_x[NDRONE], drone_y[NDRONE], drone_on[NDRONE];
int bullet_on[NBUL];
int enemy_shots_on;

static unsigned int hi_score;
static int facing;
static int ena_vy;
static int frame_no;
static int rng_state;
static int fire_timer;
static int supply_timer, zorum_timer, drone_timer;
static int supply_sway[NSUP], supply_life[NSUP];
static int zorum_timer2[NZOR], zorum_dir[NZOR];
static int human_dir[NHUM], human_timer[NHUM];
static int drone_dir[NDRONE], drone_shot_timer[NDRONE];
static int bullet_x[NBUL], bullet_y[NBUL];
static int bullet_vx[NBUL];
int bullet_life[NBUL];
static int eshot_x[NESHT], eshot_y[NESHT];
static int eshot_vx[NESHT], eshot_on[NESHT];
static int mine_x[NMINE], mine_on[NMINE];
static int part_x[NPART], part_y[NPART];
static int part_vx[NPART], part_vy[NPART];
static int part_life[NPART], part_col[NPART];
static int part_drawn[NPART];
static int sector_no;

/* setores: colina, chao, destaque (cores CG6 CSS=0) */
static const unsigned char sector_cols[5][3] = {
    {COL_GREEN, COL_RED, COL_YELLOW},
    {COL_RED, COL_GREEN, COL_YELLOW},
    {COL_GREEN, COL_YELLOW, COL_RED},
    {COL_YELLOW, COL_RED, COL_GREEN},
    {COL_RED, COL_YELLOW, COL_GREEN}
};
static const char *sector_names[5] = {
    "PLANICIE VERDE", "DESERTO VERMELHO", "CAMPOS DOURADOS",
    "COLINAS DO SOL", "VALE DAS RUINAS"
};
/* altura das colinas por segmento de 16 px (32 segmentos) */
static const unsigned char hill_h[32] = {
    4, 8, 14, 20, 24, 20, 14, 8, 2, 6, 12, 18, 22, 26, 22, 16,
    10, 4, 0, 6, 12, 20, 26, 22, 16, 10, 6, 12, 18, 14, 8, 4
};

static int rnd(int n)
{
    rng_state = rng_state * 25173 + 13849;
    return ((rng_state >> 8) & 0x7FFF) % n;
}

static int wrap_x(int x)
{
    return x & (WORLD_W - 1);
}

/* distancia com sinal no mundo que gira: -256..255 */
static int wrap_diff(int a, int b)
{
    int d = (a - b) & (WORLD_W - 1);
    if (d >= WORLD_W / 2)
        d -= WORLD_W;
    return d;
}

static int screen_x(int wx)
{
    return wrap_diff(wx, cam_x);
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

/* save-under: bytes da VRAM sob cada entidade, restaurados ao
 * apagar (desenho incremental, sem repintar o fundo).
 * Slots: 0 Ena, 1-4 suprimentos, 5-10 Zorums, 11-14 humanos,
 * 15-17 drones, 18-23 tiros, 24-29 tiros inimigos, 30-35 minas.
 * Cada slot guarda ate 5 bytes de largura x 16 linhas. */
#define NSAVE 36
#define SAVE_STRIDE 80
static unsigned char save_mem[NSAVE * SAVE_STRIDE];
static unsigned char save_bx[NSAVE], save_y[NSAVE];
static unsigned char save_h[NSAVE], save_wb[NSAVE], save_on[NSAVE];

static void save_under(int slot, int x, int y, int wb, int h)
{
    int bx = x >> 2, r;
    unsigned char *dst = save_mem + slot * SAVE_STRIDE;
    const unsigned char *src;
    if (bx < 0) bx = 0;
    if (bx > 32 - wb) bx = 32 - wb;
    if (y < 0) y = 0;
    if (y + h > 192) h = 192 - y;
    save_bx[slot] = (unsigned char)bx;
    save_y[slot] = (unsigned char)y;
    save_h[slot] = (unsigned char)h;
    save_wb[slot] = (unsigned char)wb;
    save_on[slot] = 1;
    src = (const unsigned char *)(0x8000 + y * 32 + bx);
    for (r = 0; r < h; r++, src += 32, dst += wb)
        memcpy(dst, src, wb);
}

static void restore_under(int slot)
{
    int r, wb = save_wb[slot];
    unsigned char *dst;
    const unsigned char *src = save_mem + slot * SAVE_STRIDE;
    if (!save_on[slot])
        return;
    save_on[slot] = 0;
    dst = (unsigned char *)(0x8000 + save_y[slot] * 32 +
                            save_bx[slot]);
    for (r = 0; r < save_h[slot]; r++, dst += 32, src += wb)
        memcpy(dst, src, wb);
}

static void erase_entities(void)
{
    int slot;
    for (slot = NSAVE - 1; slot >= 0; slot--)
        restore_under(slot);
}

/* desloca a faixa do solo (y 100-167) de 4 px: dir>0 camera
 * para a direita (imagem para a esquerda), dir<0 o contrario */
static void shift_band(int dir);
#asm
_shift_band:
    push ix
    ld ix,0
    add ix,sp
    ld a,(ix+4)
    ld (sb_dir),a
    pop ix
    ld hl,$8000+100*32
    ld b,68
sb_row:
    push bc
    push hl
    ld a,(sb_dir)
    bit 7,a
    jr nz,sb_right
    ld d,h
    ld e,l
    inc hl
    ld bc,31
    ldir
    jr sb_next
sb_right:
    ld de,31
    add hl,de
    ld d,h
    ld e,l
    dec hl
    ld bc,31
    lddr
sb_next:
    pop hl
    ld de,32
    add hl,de
    pop bc
    djnz sb_row
    ret
sb_dir: db 0
#endasm

/* ---------------- cenario ---------------- */
static int hill_top(int wx)
{
    return 142 - hill_h[(wx >> 4) & 31];
}

/* coluna de 4 px do cenario, funcao so do x do mundo (a
 * rolagem desenha a coluna que entra igual a que saiu) */
static void draw_bg_column(int sx, int wx)
{
    int top = hill_top(wx);
    int off = wx & 127;
    if (top > 100)
        rect_fast(sx, 100, 4, top - 100, COL_BLUE);
    rect_fast(sx, top, 4, GROUND_FEET - top,
              sector_cols[sector_no][0]);
    rect_fast(sx, top, 4, 2, sector_cols[sector_no][2]);
    if (((wx >> 2) * 11 + sector_no) % 7 == 0)
        rect_fast(sx + 1, top + 10 + ((wx >> 2) & 3) * 7, 2, 1,
                  COL_BLUE);
    if (off >= 84) {                    /* torre em ruinas */
        if (off < 96) {
            rect_fast(sx, 114, 4, GROUND_FEET - 114, COL_RED);
            if ((off & 7) == 4)
                rect_fast(sx + 1, 122, 2, 3, COL_YELLOW);
            if ((off & 7) == 0)
                rect_fast(sx + 1, 136, 2, 3, COL_BLUE);
        }
    }
    if (off >= 20) {                    /* antena quebrada */
        if (off < 24) {
            rect_fast(sx + 1, 120, 1, GROUND_FEET - 120,
                      sector_cols[sector_no][2]);
            rect_fast(sx, 120, 4, 1, COL_RED);
        }
    }
    rect_fast(sx, GROUND_FEET, 4, 4, sector_cols[sector_no][1]);
    if (((wx >> 2) * 7 + sector_no * 3) % 5 == 0)
        rect_fast(sx + 1, GROUND_FEET + 1, 2, 1, COL_YELLOW);
}

static int hud_score, hud_fuel, hud_stage, hud_coll, hud_civ;

static void draw_hud(int force)
{
    if (force) {
        rect_fast(0, 0, 128, HUD_H, COL_BLUE);
        rect_fast(0, HUD_H - 1, 128, 1, COL_GREEN);
        draw_text(2, 2, "PONTOS", COL_GREEN, 1);
        draw_text(54, 2, "FASE", COL_GREEN, 1);
        draw_text(84, 2, "META", COL_GREEN, 1);
        draw_text(2, 9, "COMB", COL_GREEN, 1);
        draw_text(84, 9, "CIVIS", COL_GREEN, 1);
        hud_score = hud_fuel = hud_stage = hud_coll = hud_civ = -1;
    }
    if ((int)score != hud_score) {
        hud_score = (int)score;
        rect_fast(28, 2, 20, 5, COL_BLUE);
        draw_num(28, 2, score, 5, COL_YELLOW);
        mirror_score();
    }
    if (stage_no != hud_stage) {
        hud_stage = stage_no;
        rect_fast(72, 2, 8, 5, COL_BLUE);
        draw_num(72, 2, stage_no, 2, COL_YELLOW);
    }
    if (collected != hud_coll) {
        hud_coll = collected;
        rect_fast(104, 2, 20, 5, COL_BLUE);
        draw_num(104, 2, collected, 2, COL_YELLOW);
        draw_text(112, 2, "-", COL_GREEN, 1);
        draw_num(116, 2, quota, 2, COL_YELLOW);
    }
    if (civilians != hud_civ) {
        hud_civ = civilians;
        rect_fast(108, 9, 8, 5, COL_BLUE);
        draw_num(108, 9, civilians, 1, COL_YELLOW);
    }
    if (fuel != hud_fuel) {
        int w;
        hud_fuel = fuel;
        w = fuel * 52 / 1000;
        rect_fast(22, 9, 54, 5, COL_BLUE);
        rect_fast(22, 9, 54, 1, COL_GREEN);
        rect_fast(22, 13, 54, 1, COL_GREEN);
        if (w > 0)
            rect_fast(23, 10, w, 3,
                      fuel > 250 ? COL_GREEN : COL_RED);
    }
}

/* radar: o mundo inteiro (512 px) em 128 px na faixa inferior */
static void draw_radar(void)
{
    int i;
    rect_fast(0, 168, 128, 24, COL_BLUE);
    rect_fast(0, 168, 128, 1, COL_GREEN);
    rect_fast(0, 186, 128, 2, sector_cols[sector_no][1]);
    for (i = 0; i < NSUP; i++)
        if (supply_on[i])
            rect_fast(supply_x[i] >> 2, 172, 2, 2, COL_YELLOW);
    for (i = 0; i < NHUM; i++)
        if (human_on[i])
            rect_fast(human_x[i] >> 2, 182, 2, 2, COL_GREEN);
    for (i = 0; i < NZOR; i++)
        if (zorum_on[i])
            rect_fast(zorum_x[i] >> 2, 180, 2, 2,
                      zorum_state[i] == 2 ? COL_YELLOW : COL_RED);
    for (i = 0; i < NDRONE; i++)
        if (drone_on[i])
            rect_fast(drone_x[i] >> 2, 170, 2, 2, COL_RED);
    rect_fast(ena_x >> 2, 178, 3, 4, COL_YELLOW);
}

static void draw_scene(void)
{
    int sx, i;
    draw_hud(1);
    rect_fast(0, HUD_H, 128, 84, COL_BLUE);          /* ceu */
    for (i = 0; i < 26; i++) {                       /* estrelas */
        int x = (i * 37 + sector_no * 11) & 127;
        int y = HUD_H + 4 + (i * 23) % 70;
        plot(x, y, COL_YELLOW);
    }
    rect_fast(96, 24, 14, 10, COL_YELLOW);           /* sol */
    rect_fast(98, 22, 10, 14, COL_YELLOW);
    for (sx = 0; sx < 128; sx += 4)
        draw_bg_column(sx, wrap_x(cam_x + sx));
    draw_radar();
}

/* rolagem incremental: desloca a faixa do solo e desenha a
 * coluna nova; chamada com as entidades ja apagadas */
static void camera_scroll(void)
{
    int desired = wrap_x(ena_x - 56);
    int delta = wrap_diff(desired, cam_x);
    while (delta >= 4) {
        shift_band(1);
        cam_x = wrap_x(cam_x + 4);
        draw_bg_column(124, wrap_x(cam_x + 124));
        delta -= 4;
    }
    while (delta <= -4) {
        shift_band(-1);
        cam_x = wrap_x(cam_x - 4);
        draw_bg_column(0, cam_x);
        delta += 4;
    }
}

/* ---------------- particulas (explosoes) ---------------- */
static void spawn_particles(int wx, int y, int col, int n)
{
    int i, done = 0;
    for (i = 0; i < NPART; i++) {
        if (part_life[i] <= 0) {
            part_x[i] = screen_x(wx);
            part_y[i] = y;
            part_vx[i] = rnd(5) - 2;
            part_vy[i] = rnd(5) - 3;
            part_life[i] = 12 + rnd(14);
            part_col[i] = col;
            part_drawn[i] = 0;
            done++;
            if (done >= n)
                return;
        }
    }
}

static void erase_particles(void)
{
    int i;
    for (i = 0; i < NPART; i++) {
        if (part_drawn[i]) {
            int bg = COL_BLUE;
            if (part_y[i] >= GROUND_FEET)
                bg = sector_cols[sector_no][1];
            else if (part_y[i] >= 120)
                bg = sector_cols[sector_no][0];
            rect_fast(part_x[i], part_y[i], 2, 2, bg);
            part_drawn[i] = 0;
        }
    }
}

static void update_particles(void)
{
    int i;
    for (i = 0; i < NPART; i++) {
        if (part_life[i] > 0) {
            part_life[i]--;
            part_x[i] += part_vx[i];
            part_y[i] += part_vy[i];
            if ((frame_no & 1) == 0)
                part_vy[i]++;
        }
    }
}

static void draw_particles(void)
{
    int i;
    for (i = 0; i < NPART; i++) {
        if (part_life[i] > 0) {
            if (part_x[i] >= 0) {
                if (part_x[i] < 126) {
                    if (part_y[i] >= HUD_H) {
                        if (part_y[i] < 166) {
                            rect_fast(part_x[i], part_y[i], 2, 2,
                                      part_col[i]);
                            part_drawn[i] = 1;
                        }
                    }
                }
            }
        }
    }
}

/* ---------------- desenho das entidades ---------------- */
static int on_screen(int sx, int w)
{
    if (sx < 0)
        return 0;
    if (sx > 128 - w)
        return 0;
    return 1;
}

static void draw_entities(void)
{
    int i, sx;
    for (i = 0; i < NMINE; i++) {
        if (mine_on[i]) {
            sx = screen_x(mine_x[i]);
            if (on_screen(sx, 12)) {
                save_under(30 + i, sx - 1, GROUND_FEET - 8, 4, 8);
                blit_sprite(sx, GROUND_FEET - 8, 3, 8, spr_mine,
                            (frame_no >> 3) & 1);
            }
        }
    }
    for (i = 0; i < NHUM; i++) {
        if (human_on[i]) {
            sx = screen_x(human_x[i]);
            if (on_screen(sx, 8)) {
                save_under(11 + i, sx - 1, GROUND_FEET - 12, 3, 12);
                blit_sprite(sx, GROUND_FEET - 12, 2, 12, spr_human,
                            human_dir[i] < 0);
            }
        }
    }
    for (i = 0; i < NZOR; i++) {
        if (zorum_on[i]) {
            if (zorum_state[i] == 2) {
                if ((frame_no >> 2) & 1)
                    continue;           /* piscando: colhivel */
            }
            sx = screen_x(zorum_x[i]);
            if (on_screen(sx, 12)) {
                save_under(5 + i, sx - 1, GROUND_FEET - 12, 4, 12);
                if ((frame_no >> 3) & 1)
                    blit_sprite(sx, GROUND_FEET - 12, 3, 12,
                                spr_zorum2, zorum_dir[i] < 0);
                else
                    blit_sprite(sx, GROUND_FEET - 12, 3, 12,
                                spr_zorum, zorum_dir[i] < 0);
            }
        }
    }
    for (i = 0; i < NSUP; i++) {
        if (supply_on[i]) {
            sx = screen_x(supply_x[i]);
            if (on_screen(sx, 12)) {
                save_under(1 + i, sx - 1, supply_y[i], 4, 14);
                blit_sprite(sx, supply_y[i], 3, 14, spr_supply, 0);
            }
        }
    }
    for (i = 0; i < NDRONE; i++) {
        if (drone_on[i]) {
            sx = screen_x(drone_x[i]);
            if (on_screen(sx, 12)) {
                save_under(15 + i, sx - 1, drone_y[i], 4, 8);
                blit_sprite(sx, drone_y[i], 3, 8, spr_drone,
                            drone_dir[i] < 0);
            }
        }
    }
    for (i = 0; i < NBUL; i++) {
        if (bullet_on[i]) {
            sx = screen_x(bullet_x[i]);
            if (on_screen(sx, 4)) {
                save_under(18 + i, sx - 1, bullet_y[i], 2, 3);
                rect_fast(sx, bullet_y[i], 4, 2, COL_YELLOW);
            }
        }
    }
    for (i = 0; i < NESHT; i++) {
        if (eshot_on[i]) {
            sx = screen_x(eshot_x[i]);
            if (on_screen(sx, 3)) {
                save_under(24 + i, sx - 1, eshot_y[i], 2, 3);
                rect_fast(sx, eshot_y[i], 3, 3, COL_RED);
            }
        }
    }
    if (invuln > 0) {
        if ((frame_no >> 2) & 1)
            return;                     /* piscada pos-dano */
    }
    sx = screen_x(ena_x);
    if (sx < 0) sx = 0;
    if (sx > 114) sx = 114;
    save_under(0, sx - 1, ena_y, 5, ENA_H);
    if (grounded) {
        if (crouch_charge > 2)
            blit_sprite(sx, ena_y, 4, ENA_H, spr_ena_crouch,
                        facing < 0);
        else
            blit_sprite(sx, ena_y, 4, ENA_H, spr_ena, facing < 0);
    } else
        blit_sprite(sx, ena_y, 4, ENA_H, spr_ena_air, facing < 0);
}

/* ---------------- fases e entidades ---------------- */
static int desired_zorums(void)
{
    int n = 3 + stage_no / 3 + cycle_no;
    if (n > NZOR - 1)
        n = NZOR - 1;
    return n;
}

static int desired_drones(void)
{
    int n;
    if (stage_no < 2)
        return 0;
    n = 1 + stage_no / 6 + cycle_no;
    if (n > NDRONE)
        n = NDRONE;
    return n;
}

static int count_on(const int *arr, int n)
{
    int i, c = 0;
    for (i = 0; i < n; i++)
        if (arr[i])
            c++;
    return c;
}

static void spawn_zorum_at(int wx)
{
    int i;
    for (i = 0; i < NZOR; i++) {
        if (!zorum_on[i]) {
            zorum_on[i] = 1;
            zorum_state[i] = 1;
            zorum_x[i] = wrap_x(wx);
            zorum_dir[i] = 1;
            zorum_timer2[i] = 0;
            return;
        }
    }
}

static void spawn_drone(void)
{
    int i;
    for (i = 0; i < NDRONE; i++) {
        if (!drone_on[i]) {
            drone_on[i] = 1;
            drone_dir[i] = rnd(2) ? 1 : -1;
            drone_x[i] = wrap_x(ena_x + drone_dir[i] * -200);
            drone_y[i] = 44 + rnd(30);
            drone_shot_timer[i] = 70 + rnd(60);
            return;
        }
    }
}

static void spawn_supply(void)
{
    int i;
    for (i = 0; i < NSUP; i++) {
        if (!supply_on[i]) {
            supply_on[i] = 1;
            supply_state[i] = 0;
            supply_x[i] = wrap_x(ena_x + rnd(361) - 180);
            supply_y[i] = HUD_H + 2;
            supply_sway[i] = rnd(32);
            supply_life[i] = 0;
            return;
        }
    }
}

static void setup_stage(void)
{
    int i;
    sector_no = (stage_no - 1) % 5;
    quota = 4 + stage_no / 2;
    if (quota > 12)
        quota = 12;
    collected = 0;
    civilians = NHUM;
    for (i = 0; i < NSUP; i++) supply_on[i] = 0;
    for (i = 0; i < NZOR; i++) zorum_on[i] = 0;
    for (i = 0; i < NHUM; i++) {
        human_on[i] = 1;
        human_x[i] = wrap_x(ena_x + 60 + i * 110);
        human_dir[i] = (i & 1) ? -1 : 1;
        human_timer[i] = 60 + rnd(120);
    }
    for (i = 0; i < NDRONE; i++) drone_on[i] = 0;
    for (i = 0; i < NBUL; i++) bullet_on[i] = 0;
    for (i = 0; i < NESHT; i++) eshot_on[i] = 0;
    enemy_shots_on = 0;
    for (i = 0; i < NMINE; i++) {
        mine_on[i] = 1;
        mine_x[i] = wrap_x(ena_x + 90 + i * 80 + rnd(40));
    }
    for (i = 0; i < NPART; i++) {
        part_life[i] = 0;
        part_drawn[i] = 0;
    }
    for (i = 0; i < desired_zorums(); i++)
        spawn_zorum_at(ena_x + 140 + i * 90);
    supply_timer = 50;
    zorum_timer = 240;
    drone_timer = 300;
    crouch_charge = 0;
    ena_vy = 0;
    grounded = 1;
    ena_y = GROUND_FEET - ENA_H;
    invuln = 60;
}

static void damage_ena(int amount, int from_x)
{
    if (invuln > 0)
        return;
    if (fuel <= 0)
        return;
    fuel -= amount;
    if (fuel < 0)
        fuel = 0;
    invuln = 60;
    ena_x = wrap_x(ena_x + (wrap_diff(ena_x, from_x) >= 0 ? 10 : -10));
    spawn_particles(ena_x + 7, ena_y + 8, COL_RED, 8);
    sfx_start(5);
}

/* devolve 0 normal, 1 fase completa, 2 combustivel acabou */
static int update_world(int input)
{
    int i, j, d;
    /* combustivel: relogio e vida */
    if ((frame_no % 6) == 0) {
        if (fuel > 0)
            fuel--;
    }
    if (fuel <= 0)
        return 2;

    /* --- Ena: andar, agachar/soltar para pular, atirar no ar --- */
    if (input & MOVE_LEFT) facing = -1;
    if (input & MOVE_RIGHT) facing = 1;
    if (grounded) {
        if (input & MOVE_DOWN) {
            if (crouch_charge < 30)
                crouch_charge++;
        } else {
            if (crouch_charge >= 3) {
                ena_vy = -(4 + crouch_charge / 4);
                if (ena_vy < -11)
                    ena_vy = -11;
                grounded = 0;
                jumps_count++;
                sfx_start(1);
            }
            crouch_charge = 0;
            if (input & MOVE_LEFT)
                ena_x = wrap_x(ena_x - 2);
            if (input & MOVE_RIGHT)
                ena_x = wrap_x(ena_x + 2);
        }
    } else {
        if (input & MOVE_LEFT)
            ena_x = wrap_x(ena_x - 2);
        if (input & MOVE_RIGHT)
            ena_x = wrap_x(ena_x + 2);
        ena_y += ena_vy;
        if ((frame_no & 1) == 0) {
            if (ena_vy < 7)
                ena_vy++;
        }
        if (ena_y >= GROUND_FEET - ENA_H) {
            ena_y = GROUND_FEET - ENA_H;
            grounded = 1;
            ena_vy = 0;
            crouch_charge = 0;
        }
        if (ena_y < HUD_H + 2) {
            ena_y = HUD_H + 2;
            ena_vy = 1;
        }
        /* arma so no ar, diagonal para baixo */
        if (fire_timer > 0)
            fire_timer--;
        if (input & MOVE_FIRE) {
            if (fire_timer <= 0) {
                for (i = 0; i < NBUL; i++) {
                    if (!bullet_on[i]) {
                        bullet_on[i] = 1;
                        bullet_x[i] = wrap_x(ena_x + 7 +
                                             facing * 8);
                        bullet_y[i] = ena_y + 9;
                        bullet_vx[i] = facing * 4;
                        bullet_life[i] = 42;
                        fire_timer = 6;
                        shots_fired++;
                        sfx_start(2);
                        break;
                    }
                }
            }
        }
    }
    if (fire_timer > 0) {
        if (grounded)
            fire_timer--;
    }

    /* --- suprimentos de paraquedas --- */
    if (supply_timer > 0)
        supply_timer--;
    else {
        supply_timer = 200 + rnd(120);
        if (count_on(supply_on, NSUP) < 2)
            spawn_supply();
    }
    for (i = 0; i < NSUP; i++) {
        if (!supply_on[i])
            continue;
        if (supply_state[i] == 0) {
            supply_sway[i]++;
            if ((frame_no & 1) == 0)
                supply_y[i]++;
            if ((supply_sway[i] & 15) == 0)
                supply_x[i] = wrap_x(supply_x[i] +
                    (((supply_sway[i] >> 4) & 1) ? 1 : -1));
            if (supply_y[i] >= GROUND_FEET - 14) {
                supply_y[i] = GROUND_FEET - 14;
                supply_state[i] = 1;
                supply_life[i] = 600;
            }
        } else {
            supply_life[i]--;
            if (supply_life[i] <= 0) {
                supply_on[i] = 0;
                supplies_lost++;
                continue;
            }
        }
        d = wrap_diff(supply_x[i] + 6, ena_x + 7);
        if (d > -13) {
            if (d < 13) {
                if (supply_y[i] + 14 > ena_y) {
                    if (supply_y[i] < ena_y + ENA_H) {
                        supply_on[i] = 0;
                        collected++;
                        add_score(200);
                        spawn_particles(supply_x[i] + 6,
                                        supply_y[i] + 7,
                                        COL_YELLOW, 6);
                        sfx_start(3);
                        if (collected >= quota)
                            return 1;
                    }
                }
            }
        }
    }

    /* --- Zorums: perseguem; atingidos piscam e sao colhidos --- */
    if (zorum_timer > 0)
        zorum_timer--;
    else {
        zorum_timer = 200;
        if (count_on(zorum_on, NZOR) < desired_zorums())
            spawn_zorum_at(ena_x + (rnd(2) ? 190 : -190));
    }
    for (i = 0; i < NZOR; i++) {
        if (!zorum_on[i])
            continue;
        if (zorum_state[i] == 2) {
            zorum_timer2[i]--;
            if (zorum_timer2[i] <= 0)
                zorum_state[i] = 1;     /* revive se nao colher */
        } else {
            d = wrap_diff(ena_x, zorum_x[i]);
            zorum_dir[i] = d >= 0 ? 1 : -1;
            if ((frame_no & 1) == 0)
                zorum_x[i] = wrap_x(zorum_x[i] + zorum_dir[i]);
            if (stage_no >= 4) {
                if ((frame_no % 3) == 0)
                    zorum_x[i] = wrap_x(zorum_x[i] + zorum_dir[i]);
            }
        }
        d = wrap_diff(zorum_x[i] + 6, ena_x + 7);
        if (d > -12) {
            if (d < 12) {
                if (ena_y + ENA_H > GROUND_FEET - 12) {
                    if (zorum_state[i] == 2) {
                        zorum_on[i] = 0;
                        harvests++;
                        fuel += 170;
                        if (fuel > 1000)
                            fuel = 1000;
                        add_score(100);
                        spawn_particles(zorum_x[i] + 6,
                                        GROUND_FEET - 6,
                                        COL_GREEN, 8);
                        sfx_start(4);
                    } else
                        damage_ena(70, zorum_x[i]);
                }
            }
        }
    }

    /* --- humanos: correm pelo campo; atingidos viram Zorum --- */
    for (i = 0; i < NHUM; i++) {
        if (!human_on[i])
            continue;
        human_timer[i]--;
        if (human_timer[i] <= 0) {
            human_timer[i] = 90 + rnd(150);
            human_dir[i] = -human_dir[i];
        }
        if ((frame_no % 3) != 0)
            human_x[i] = wrap_x(human_x[i] + human_dir[i]);
    }

    /* --- drones Gusp: voam baixo e atiram --- */
    if (drone_timer > 0)
        drone_timer--;
    else {
        drone_timer = 260;
        if (count_on(drone_on, NDRONE) < desired_drones())
            spawn_drone();
    }
    for (i = 0; i < NDRONE; i++) {
        if (!drone_on[i])
            continue;
        drone_x[i] = wrap_x(drone_x[i] + drone_dir[i] * 2);
        d = wrap_diff(ena_x, drone_x[i]);
        if (d > -70) {
            if (d < 70) {
                if (drone_y[i] < 92)
                    drone_y[i]++;
            } else if (drone_y[i] > 46)
                drone_y[i]--;
        } else if (drone_y[i] > 46)
            drone_y[i]--;
        drone_shot_timer[i]--;
        if (drone_shot_timer[i] <= 0) {
            drone_shot_timer[i] = 130 - stage_no * 3;
            if (drone_shot_timer[i] < 55)
                drone_shot_timer[i] = 55;
            if (d > -90) {
                if (d < 90) {
                    for (j = 0; j < NESHT; j++) {
                        if (!eshot_on[j]) {
                            eshot_on[j] = 1;
                            eshot_x[j] = wrap_x(drone_x[i] + 6);
                            eshot_y[j] = drone_y[i] + 8;
                            eshot_vx[j] = d >= 0 ? 2 : -2;
                            break;
                        }
                    }
                }
            }
        }
    }

    /* --- tiros da Ena --- */
    for (i = 0; i < NBUL; i++) {
        if (!bullet_on[i])
            continue;
        bullet_x[i] = wrap_x(bullet_x[i] + bullet_vx[i]);
        bullet_y[i] += 3;
        bullet_life[i]--;
        if (bullet_life[i] <= 0) {
            bullet_on[i] = 0;
            continue;
        }
        if (bullet_y[i] >= GROUND_FEET - 2) {
            bullet_on[i] = 0;
            spawn_particles(bullet_x[i], GROUND_FEET - 4,
                            COL_YELLOW, 3);
            continue;
        }
        for (j = 0; j < NZOR; j++) {
            if (!zorum_on[j])
                continue;
            d = wrap_diff(bullet_x[i], zorum_x[j] + 6);
            if (d > -8) {
                if (d < 8) {
                    if (bullet_y[i] + 2 > GROUND_FEET - 12) {
                        bullet_on[i] = 0;
                        if (zorum_state[j] == 1) {
                            zorum_state[j] = 2;
                            zorum_timer2[j] = 240;
                            add_score(50);
                            sfx_start(3);
                        } else {
                            zorum_on[j] = 0;   /* 2o tiro destroi */
                            add_score(50);
                            spawn_particles(zorum_x[j] + 6,
                                            GROUND_FEET - 6,
                                            COL_RED, 10);
                            sfx_start(6);
                        }
                        break;
                    }
                }
            }
        }
        if (!bullet_on[i])
            continue;
        for (j = 0; j < NHUM; j++) {
            if (!human_on[j])
                continue;
            d = wrap_diff(bullet_x[i], human_x[j] + 4);
            if (d > -7) {
                if (d < 7) {
                    if (bullet_y[i] + 2 > GROUND_FEET - 12) {
                        bullet_on[i] = 0;
                        human_on[j] = 0;
                        civilians--;
                        transforms++;
                        spawn_zorum_at(human_x[j]);
                        spawn_particles(human_x[j] + 4,
                                        GROUND_FEET - 6,
                                        COL_RED, 8);
                        sfx_start(8);
                        break;
                    }
                }
            }
        }
        if (!bullet_on[i])
            continue;
        for (j = 0; j < NDRONE; j++) {
            if (!drone_on[j])
                continue;
            d = wrap_diff(bullet_x[i], drone_x[j] + 6);
            if (d > -8) {
                if (d < 8) {
                    if (bullet_y[i] + 2 > drone_y[j]) {
                        if (bullet_y[i] < drone_y[j] + 8) {
                            bullet_on[i] = 0;
                            drone_on[j] = 0;
                            add_score(150);
                            spawn_particles(drone_x[j] + 6,
                                            drone_y[j] + 4,
                                            COL_RED, 12);
                            sfx_start(6);
                            break;
                        }
                    }
                }
            }
        }
    }

    /* --- tiros inimigos e minas --- */
    enemy_shots_on = count_on(eshot_on, NESHT);
    for (i = 0; i < NESHT; i++) {
        if (!eshot_on[i])
            continue;
        eshot_x[i] = wrap_x(eshot_x[i] + eshot_vx[i]);
        eshot_y[i] += 2;
        if (eshot_y[i] >= GROUND_FEET) {
            eshot_on[i] = 0;
            continue;
        }
        d = wrap_diff(eshot_x[i], ena_x + 7);
        if (d > -8) {
            if (d < 8) {
                if (eshot_y[i] + 3 > ena_y) {
                    if (eshot_y[i] < ena_y + ENA_H) {
                        eshot_on[i] = 0;
                        damage_ena(50, eshot_x[i]);
                    }
                }
            }
        }
    }
    if (grounded) {
        for (i = 0; i < NMINE; i++) {
            if (!mine_on[i])
                continue;
            d = wrap_diff(mine_x[i] + 6, ena_x + 7);
            if (d > -10) {
                if (d < 10) {
                    mine_on[i] = 0;
                    spawn_particles(mine_x[i] + 6, GROUND_FEET - 4,
                                    COL_RED, 12);
                    sfx_start(6);
                    damage_ena(90, mine_x[i]);
                }
            }
        }
    }
    if (invuln > 0)
        invuln--;
    if (fuel <= 0)
        return 2;
    return 0;
}

static void intermission(int bonus)
{
    int i;
    rect_fast(14, 44, 100, 76, COL_GREEN);
    rect_fast(16, 46, 96, 72, COL_BLUE);
    draw_text_c(54, "FASE COMPLETA", COL_RED, 2);
    draw_text_c(52, "FASE COMPLETA", COL_YELLOW, 2);
    draw_text(30, 76, "CIVIS VIVOS", COL_GREEN, 1);
    draw_num(78, 76, civilians, 1, COL_YELLOW);
    draw_text(30, 86, "BONUS", COL_GREEN, 1);
    draw_num(58, 86, bonus, 4, COL_YELLOW);
    draw_text_c(100, sector_names[sector_no], COL_GREEN, 1);
    sfx_start(7);
    for (i = 0; i < 95; i++) {
        sfx_tick(1);
        frame_wait();
        frame_no++;
    }
    sound_off();
    music_on = 1;
}

/* joga uma partida; devolve quando o combustivel acaba */
static void play_game(void)
{
    int prev_input = 0xFFFF;
    static unsigned int last_ticks;

    score = 0;
    stage_no = 1;
    cycle_no = 0;
    fuel = 1000;
    jumps_count = 0;
    shots_fired = 0;
    harvests = 0;
    transforms = 0;
    stages_cleared = 0;
    supplies_lost = 0;
    ena_x = 64;
    facing = 1;
    fire_timer = 0;
    rng_state = (int)ticks | 1;
    setup_stage();
    cam_x = wrap_x(ena_x - 56);
    draw_scene();
    draw_entities();
    music_on = 1;
    last_ticks = ticks;

    for (;;) {
        int input, dt, step, result = 0;
        unsigned int now = ticks;
        dt = (int)((now - last_ticks + 6U) / 12U);
        last_ticks = now;
        if (dt < 1) dt = 1;
        if (dt > 3) dt = 3;
        frame_no++;
        input = read_input();
        erase_entities();
        erase_particles();
        for (step = 0; step < dt; step++) {
            if (result == 0)
                result = update_world(input);
            update_particles();
            frame_no++;
        }
        prev_input = input;
        (void)prev_input;
        camera_scroll();
        draw_entities();
        draw_particles();
        draw_hud(0);
        if ((frame_no & 3) == 0)
            draw_radar();
        sfx_tick(dt);

        if (result == 1) {              /* cota cumprida */
            int bonus = civilians * 100 + fuel / 10;
            stages_cleared++;
            add_score(bonus);
            draw_hud(0);
            music_on = 0;
            intermission(bonus);
            stage_no++;
            if (stage_no > NSTAGE) {
                stage_no = 1;
                cycle_no++;
            }
            fuel += 400;
            if (fuel > 1000)
                fuel = 1000;
            setup_stage();
            cam_x = wrap_x(ena_x - 56);
            draw_scene();
            draw_entities();
            last_ticks = ticks;
            continue;
        }
        if (result == 2) {              /* combustivel acabou */
            int i;
            music_on = 0;
            sfx_start(6);
            spawn_particles(ena_x + 7, ena_y + 8, COL_RED, 16);
            for (i = 0; i < 45; i++) {
                erase_entities();
                erase_particles();
                update_particles();
                draw_particles();
                sfx_tick(1);
                frame_wait();
                frame_no++;
            }
            sound_off();
            return;
        }
        frame_wait();
    }
}

/* ---------------- titulo e fim de jogo -------------------------- */
static void draw_title_help(int phase)
{
    rect_fast(0, 100, 128, 34, COL_BLUE);
    if (phase) {
        draw_text_c(102, "SEGURE A P AGACHAR", COL_GREEN, 1);
        draw_text_c(111, "SOLTE P PULAR", COL_GREEN, 1);
        draw_text_c(120, "FOGO SO NO AR", COL_YELLOW, 1);
    } else {
        draw_text_c(102, "PEGUE SUPRIMENTOS", COL_GREEN, 1);
        draw_text_c(111, "COLHA ZORUM PISCANDO", COL_GREEN, 1);
        draw_text_c(120, "P REPOR COMBUSTIVEL", COL_YELLOW, 1);
    }
}

static void draw_title(void)
{
    stage_no = 1;
    cycle_no = 0;
    score = 0;
    fuel = 1000;
    ena_x = 64;
    facing = 1;
    setup_stage();
    cam_x = wrap_x(ena_x - 56);
    supply_on[0] = 1;
    supply_state[0] = 0;
    supply_x[0] = wrap_x(ena_x + 46);
    supply_y[0] = 62;
    draw_scene();
    rect_fast(0, 0, 128, HUD_H, COL_BLUE);
    rect_fast(10, 18, 108, 58, COL_BLUE);
    draw_text_c(24, "EGGY", COL_RED, 4);
    draw_text_c(22, "EGGY", COL_YELLOW, 4);
    draw_text_c(46, "ENA DEFENDE O PLANETA", COL_GREEN, 1);
    draw_text_c(56, "EXIGE ROM B E PL48", COL_RED, 1);
    draw_entities();
    rect_fast(0, 96, 128, 4, COL_BLUE);
    draw_title_help(0);
    if (hi_score > 0) {
        draw_text(34, 90, "RECORDE", COL_GREEN, 1);
        draw_num(66, 90, hi_score, 5, COL_YELLOW);
    }
}

static void title_screen(void)
{
    int input, prev = 0xFFFF, help_phase = 0;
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
        if (((frame_no >> 7) & 1) != help_phase) {
            help_phase = (frame_no >> 7) & 1;
            draw_title_help(help_phase);
        }
        if ((frame_no & 31) == 0) {
            rect_fast(8, 182, 112, 7, COL_BLUE);
            if ((frame_no >> 5) & 1)
                draw_text_c(183, "M TECLADO - FOGO JOYSTICK",
                            COL_YELLOW, 1);
        }
    }
}

static void game_over_screen(void)
{
    int input, prev = 0xFFFF;
    rect_fast(14, 44, 100, 88, COL_GREEN);
    rect_fast(16, 46, 96, 84, COL_BLUE);
    draw_text_c(56, "SEM COMBUSTIVEL", COL_RED, 1);
    draw_text_c(66, "FIM DE JOGO", COL_RED, 2);
    draw_text_c(64, "FIM DE JOGO", COL_YELLOW, 2);
    draw_text(28, 86, "PONTOS", COL_GREEN, 1);
    draw_num(56, 86, score, 5, COL_YELLOW);
    draw_text(28, 96, "FASES", COL_GREEN, 1);
    draw_num(56, 96, stages_cleared, 2, COL_YELLOW);
    draw_text(28, 106, "RECORDE", COL_GREEN, 1);
    draw_num(60, 106, hi_score, 5, COL_YELLOW);
    if (score >= hi_score) {
        if (score > 0)
            draw_text_c(118, "NOVO RECORDE!", COL_RED, 1);
    }
    draw_text_c(124, "FOGO VOLTA", COL_GREEN, 1);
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
