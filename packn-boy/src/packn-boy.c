/*
 * PACK'N BOY MC-1000 - conversao homebrew para o CCE MC-1000
 * -----------------------------------------------------------
 * Recriacao ORIGINAL, escrita do zero em C (z88dk, alvo +mc1000),
 * das regras classicas do labirinto com pastilhas: comer todas as
 * pastilhas fugindo de 4 fantasmas (cacador, emboscada, patrulha
 * e ao acaso), pastilhas de poder que invertem os fantasmas por
 * tempo limitado (200/400/800/1600 em cadeia), fruta bonus,
 * tuneis laterais, olhos voltando para a casa, vidas e fases
 * cada vez mais rapidas. Inspirado em Pack'n Boy (Compac,
 * PC-6001, 1982). Nenhuma ROM foi baixada e nenhum codigo, arte
 * ou labirinto do original foi copiado: labirinto (16x21),
 * desenhos e sons sao proprios, feitos para o MC-1000.
 * Preparado pelo Dr. Marcelo Coelho Silva, advogado OAB-ES 28266.
 *
 * Motor reaproveitado dos portes anteriores (Freeway/H.E.R.O./
 * Pitfall! MC-1000, provados no MAME4droid do Marcelo):
 *  - Modo de jogo do MC-1000: fita principal -subtype=gaming
 *    (TLOAD, origem 0x0100, entrada 0x0200), pagina de variaveis
 *    0x0100-0x01FF reinicializada na partida, placar espelhado em
 *    MC_SCOREA/MC_SCOREB e IRQ da ROM NAO encadeada.
 *  - MC6847 em CG6: 128x192, 4 cores, VRAM em 0x8000, porta
 *    0x80 = 0x98 (CSS=0: verde/amarelo/azul/vermelho). CSS=0 e o
 *    certo aqui: azul e o fundo escuro dos corredores, verde sao
 *    as paredes, amarelo o heroi e as pastilhas, vermelho os
 *    fantasmas e a fruta. O CSS=1 (buff/ciano/magenta/laranja)
 *    nao tem fundo escuro nem o amarelo do heroi.
 *  - Desenho incremental com save-under: o labirinto e desenhado
 *    uma vez por fase; a cada quadro so os bytes da VRAM sob os
 *    5 sprites sao restaurados e regravados (as gravacoes sao
 *    feitas com a tela limpa de sprites, para sobreposicoes nao
 *    deixarem rastro), mais os tiles que mudaram (pastilha
 *    comida, poder piscando, fruta).
 *  - AY-3-8910 direto, reg7 reescrito a cada varredura da matriz.
 *  - Joystick 1 em paralelo a linha Y1 (sobe=I, desce=Q,
 *    esquerda=Y, direita=1, fogo=9). Quem comeca escolhe o modo:
 *    fogo = joystick (Q desce); M/espaco = teclado (Q sobe,
 *    A desce, O/P lados). Sem isso Q geraria sobe+desce.
 *  - IRQ propria de 368 Hz so contando ticks; movimento
 *    compensado por dt (passos por quadro), velocidades em
 *    ponto fixo (px/quadro x16) por entidade.
 *
 * Controles: 4 direcoes (a ultima apertada fica na fila e vira
 * na primeira esquina possivel; o sentido contrario inverte na
 * hora). Teclado: Q sobe, A desce, O esquerda, P direita.
 * Joystick: direcoes do joystick 1.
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

#define MAZE_Y   16             /* HUD de 16 px no topo */
#define COLS     16
#define ROWS     21
#define TUNNEL_ROW 10
#define DOOR_COL 7
#define DOOR_ROW 8
#define HOUSE_ROW 10
#define FRUIT_COL 7
#define FRUIT_ROW 15

/* direcoes */
#define DIR_R 0
#define DIR_L 1
#define DIR_U 2
#define DIR_D 3
static const signed char dir_dx[4] = { 1, -1, 0, 0 };
static const signed char dir_dy[4] = { 0, 0, -1, 1 };
static const unsigned char dir_rev[4] = { DIR_L, DIR_R, DIR_D, DIR_U };

/* estados do fantasma */
#define GH_HOUSE   0
#define GH_EXITING 1
#define GH_ACTIVE  2
#define GH_EYES    3
#define GH_ENTER   4

/* estados da partida */
#define GS_READY 1
#define GS_PLAY  2
#define GS_DYING 3
#define GS_CLEAR 4
#define GS_OVER  5
#define GS_DONE  6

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

/* fonte 3x5 original, glifos empacotados (5 linhas x 3 bits)
   para caber nos 16 KB */
static const char font_chars[] = "0123456789ABCDEFGHIJKLMNOPQRSTUVY-!\' ";
static const unsigned int font_bits[] = { 0x7B6F,0x2C97,0x73E7,0x72CF,0x5BC9,0x79CF,0x79EF,0x7292,0x7BEF,0x7BCF,0x2BED,0x6BAE,0x3923,0x6B6E,0x79A7,0x79A4,0x396B,0x5BED,0x7497,0x126A,0x5BAD,0x4927,0x5FED,0x5FFD,0x2B6A,0x6BA4,0x2B73,0x6BAD,0x388E,0x7492,0x5B6F,0x5B6A,0x5A92,0x01C0,0x2482,0x2400,0x0000 };

static void draw_text(int x, int y, const char *s, unsigned char c, int scale)
{
    int r, col, i;
    unsigned int g;
    for (; *s; s++) {
        i = 0;
        while (font_chars[i] && font_chars[i] != *s) i++;
        g = font_bits[i];
        for (r = 0; r < 5; r++) {
            int bits = (int)((g >> (12 - r * 3)) & 7);
            for (col = 0; col < 3; col++)
                if (bits & (4 >> col)) {
                    if (scale == 1)
                        plot(x + col, y + r, c);
                    else
                        rect_fast(x + col * scale, y + r * scale,
                             scale, scale, c);
                }
        }
        x += 4 * scale;
    }
}

static int text_w(const char *s, int scale)
{
    int n = 0;
    while (s[n]) n++;
    return n * 4 * scale - scale;
}

static void draw_text_c(int y, const char *s, unsigned char c, int scale)
{
    draw_text((128 - text_w(s, scale)) / 2, y, s, c, scale);
}

static void draw_num(int x, int y, unsigned int value, int digits,
                     unsigned char c)
{
    static const unsigned int place[6] =
        { 100000U, 10000U, 1000U, 100U, 10U, 1U };
    char buf[7];
    int i, p = 6 - digits;
    for (i = 0; i < digits; i++, p++) {
        int d = 0;
        while (value >= place[p]) {
            value -= place[p];
            d++;
        }
        buf[i] = (char)('0' + d);
    }
    buf[digits] = 0;
    draw_text(x, y, buf, c, 1);
}

/* ---------------- sprites 8x8 originais (mascara+dados) -------
   Conjunto enxuto para caber nos 16 KB: heroi direita boca
   aberta/fechada, cima, baixo (esquerda = espelho), 1 corpo por
   fantasma (olhos brancos no sprite, pupila plotada por
   direcao), assustado azul/vermelho, olhos, fruta. Pernas
   animam por balanco de 1 px no desenho. */
static const unsigned char spr_player[4][32] = {
{0x03,0x01,0xC0,0x40,0x3F,0x15,0xFC,0x54,0x3F,0x15,0xF0,0x50,0xFF,0x55,0xC0,0x40,0xFF,0x55,0xC0,0x40,0x3F,0x15,0xF0,0x50,0x3F,0x15,0xFC,0x54,0x03,0x01,0xC0,0x40},
    {0x03,0x01,0xC0,0x40,0x3F,0x15,0xFC,0x54,0x3F,0x15,0xFC,0x54,0xFF,0x55,0xFF,0x55,0xFF,0x55,0xFF,0x55,0x3F,0x15,0xFC,0x54,0x3F,0x15,0xFC,0x54,0x03,0x01,0xC0,0x40},
    {0x00,0x00,0x00,0x00,0x30,0x10,0x0C,0x04,0x3C,0x14,0x3C,0x14,0xFF,0x55,0xFF,0x55,0xFF,0x55,0xFF,0x55,0x3F,0x15,0xFC,0x54,0x3F,0x15,0xFC,0x54,0x03,0x01,0xC0,0x40},
    {0x03,0x01,0xC0,0x40,0x3F,0x15,0xFC,0x54,0x3F,0x15,0xFC,0x54,0xFF,0x55,0xFF,0x55,0xFF,0x55,0xFF,0x55,0x3C,0x14,0x3C,0x14,0x30,0x10,0x0C,0x04,0x00,0x00,0x00,0x00},
};
static const unsigned char spr_ghost[4][32] = {
    {0x0F,0x0F,0xF0,0xF0,0x3F,0x3F,0xFC,0xFC,0xFF,0xD7,0xFF,0xD7,0xFF,0xD7,0xFF,0xD7,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xCC,0xCC,0x33,0x33},
    {0x0F,0x00,0xF0,0x00,0x3F,0x00,0xFC,0x00,0xFF,0x14,0xFF,0x14,0xFF,0x14,0xFF,0x14,0xFF,0x00,0xFF,0x00,0xFF,0x00,0xFF,0x00,0xFF,0x00,0xFF,0x00,0xCC,0x00,0x33,0x00},
    {0x0F,0x05,0xF0,0x50,0x3F,0x15,0xFC,0x54,0xFF,0x55,0xFF,0x55,0xFF,0x55,0xFF,0x55,0xFF,0x55,0xFF,0x55,0xFF,0x55,0xFF,0x55,0xFF,0x55,0xFF,0x55,0xCC,0x44,0x33,0x11},
    {0x0F,0x0F,0xF0,0xF0,0x3F,0x3F,0xFC,0xFC,0xFF,0xD7,0xFF,0xD7,0xFF,0xD7,0xFF,0xD7,0xFF,0xFF,0xFF,0xFF,0xFF,0x00,0xFF,0x00,0xFF,0xFF,0xFF,0xFF,0xCC,0xCC,0x33,0x33},
};
static const unsigned char spr_fright[2][32] = {
    {0x0F,0x0A,0xF0,0xA0,0x3F,0x2A,0xFC,0xA8,0xFF,0xA6,0xFF,0x9A,0xFF,0xAA,0xFF,0xAA,0xFF,0xAA,0xFF,0xAA,0xFF,0x99,0xFF,0x66,0xFF,0xAA,0xFF,0xAA,0xCC,0x88,0x33,0x22},
    {0x0F,0x0F,0xF0,0xF0,0x3F,0x3F,0xFC,0xFC,0xFF,0xF7,0xFF,0xDF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xDD,0xFF,0x77,0xFF,0xFF,0xFF,0xFF,0xCC,0xCC,0x33,0x33},
};
static const unsigned char spr_eyes[8][32] = {
    {0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00},
    {0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00},
    {0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0xC0,0x40,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0xC0,0x40,0x00,0x00,0x00,0x00,0x00,0x00},
    {0x00,0x00,0x00,0x00,0xC0,0x40,0x00,0x00,0xC0,0x40,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0xC0,0x40,0x00,0x00,0xC0,0x40,0x00,0x00,0x00,0x00,0x00,0x00},
    {0x00,0x00,0x00,0x00,0xC0,0x40,0x00,0x00,0xC0,0x40,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0xC0,0x40,0x00,0x00,0xC0,0x40,0x00,0x00,0x00,0x00,0x00,0x00},
    {0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00},
    {0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00},
    {0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00},
};
static const unsigned char spr_fruit[1][32] = {
{0x00,0x00,0x30,0x00,0x00,0x00,0xC0,0x00,0x03,0x00,0x30,0x00,0x0C,0x0C,0x0C,0x00,0x3F,0x3F,0x3C,0x3C,0xFF,0xFF,0xFF,0xFF,0xFF,0xF7,0xFF,0xDF,0x3F,0x3F,0x3C,0x3C},
};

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

/* desenha sprite 8x8; nas bordas do tunel (x fora de 0..120)
   cai para plot pixel a pixel, que recorta */
static void draw_sprite(int x, int y, const unsigned char *spr,
                        int mirror)
{
    int px, py;
    if (x >= 0 && x <= 120) {
        blit_sprite(x, y, 2, 8, spr, mirror);
        return;
    }
    for (py = 0; py < 8; py++)
        for (px = 0; px < 8; px++) {
            int sx = mirror ? 7 - px : px;
            unsigned char mask = spr[py * 4 + (sx >> 2) * 2];
            unsigned char data = spr[py * 4 + (sx >> 2) * 2 + 1];
            int sh;
            sh = 6 - (sx & 3) * 2;
            if ((mask >> sh) & 3)
                plot(x + px, y + py, (unsigned char)((data >> sh) & 3));
        }
}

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
    if (scan_line(0x7F) & 0x02) input |= MOVE_LEFT;    /* O */
    if (scan_line(0xFE) & 0x04) input |= MOVE_RIGHT;   /* P */
    input_fire_key = 0;
    if (scan_line(0xDF) & 0x02) input_fire_key = 1;    /* M */
    if (scan_line(0xEF) & 0x08) input_fire_key = 1;    /* espaco */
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
    next_frame += 12;                   /* ~30 fps */
    if ((int)(ticks - next_frame) > 12)
        next_frame = ticks;
    while ((int)(ticks - next_frame) < 0)
        ;
}

/* ---------------- som (AY-3-8910), efeitos originais ----------
 * Canal A: efeitos. Mixer 0x5C: IOA saida (bit6=1), IOB entrada
 * (bit7=0), tom A ligado, tons B/C e ruido desligados. A
 * varredura da matriz reescreve este mesmo valor no reg7. */
static int sfx_frames;
static int sfx_kind; /*1 come 2 poder 3 fantasma 4 fruta 5 morte
                        6 pronto 7 fase 8 vida extra*/
static int waka_flip;

static void ay_write(unsigned char reg, unsigned char val)
{
    z80_outp(0x20, reg);
    z80_outp(0x60, val);
}

static void ay_tone(int period, int vol)
{
    ay_write(0, (unsigned char)(period & 0xFF));
    ay_write(1, (unsigned char)((period >> 8) & 0x0F));
    ay_write(8, (unsigned char)vol);
}

static void ay_init(void)
{
    int i;
    for (i = 0; i < 14; i++)
        ay_write((unsigned char)i, 0);
    ay_write(7, AY_MIXER);
    sfx_frames = 0;
}

static void sfx_start(int kind)
{
    static const unsigned char dur[9] =
        { 0, 5, 30, 24, 24, 55, 45, 45, 36 };
    if (kind == 1 && sfx_frames > 6 && sfx_kind != 1)
        return;                     /* nao corta efeito maior */
    sfx_kind = kind;
    sfx_frames = dur[kind];
}

static void sfx_tick(int dt)
{
    /* periodo = base + quadros_restantes * passo, por efeito */
    static const int sfx_base[9] =
        { 0, 0, 0, 60, 60, 695, 80, 50, 70 };
    static const signed char sfx_step[9] =
        { 0, 0, 0, 16, 8, -11, 2, 4, 4 };
    int t, period;
    if (sfx_frames <= 0)
        return;
    sfx_frames -= dt;
    if (sfx_frames <= 0) {
        ay_tone(0, 0);
        return;
    }
    t = sfx_frames;
    if (sfx_kind == 1)              /* "uaca" alternado */
        period = waka_flip ? 90 + (t << 4) + (t << 2) + (t << 1)
                           : 200 - (t << 4) - (t << 2) - (t << 1);
    else if (sfx_kind == 2)         /* poder: sirene baixa */
        period = ((t >> 2) & 1) ? 180 : 320;
    else
        period = sfx_base[sfx_kind];
        while (t-- > 0)
            period += sfx_step[sfx_kind];
    ay_tone(period, 10);
}

/* ---------------- estado exposto (smoke test le pelo .map) --- */
int player_x, player_y;         /* px, canto do sprite 8x8 */
int player_dir, player_want;
unsigned int score;
int lives;
int level;
int dots_left, dots_eaten;
int fright_timer;               /* quadros restantes de poder */
int chain;                      /* fantasmas em cadeia no poder */
int game_state;
int fruit_on;
int deaths, ghosts_eaten;
int ghost_x[4], ghost_y[4];
int ghost_dir[4], ghost_state[4], ghost_scared[4];
int ghost_timer[4];             /* saida da casa */

static unsigned int hi_score;
static int frame_no;
static int state_timer;
static int freeze_timer;
static int extra_life_done;
static int power_visible;
static int fruit_timer, fruit_kind, fruit_spawned;
static int player_acc, ghost_acc[4];
static int player_moving;
static int overlay_shown;
static int blink_count;
static int patrol_wp[4];
static unsigned int rng_state;

static int rng(void)
{
    rng_state ^= rng_state << 7;
    rng_state ^= rng_state >> 9;
    rng_state ^= rng_state << 8;
    return (int)((rng_state >> 8) & 0xFF);
}

/* labirinto original 16x21, paredes como mascara de bits por
   linha (bit = coluna) para caber nos 16 KB:
   ################   #......##......#   #.####.##.####.#
   #o####.##.####o#   #..............#   #.####.##.####.#
   #....#....#....#   ####.#....#.####      ..#DD#..
   ####.##DD##.####      .#HHHH#.        ####.######.####
   ####.#.##.#.####   #......##......#   #.####.##.####.#
   #o..#......#..o#   ##.#.#.##.#.#.##   #....#....#....#
   #.############.#   #......P.......#   ################
   (# parede, . pastilha, o poder, D porta, H casa, P largada) */
static const unsigned int wall_mask[ROWS] = { 0xFFFF,0x8181,0xBDBD,0xBDBD,0x8001,0xBDBD,0x8421,0xF42F,0x0240,0xF66F,0x0420,0xF7EF,0xF5AF,0x8181,0xBDBD,0x8811,0xD5AB,0x8421,0xBFFD,0x8001,0xFFFF };
static unsigned int dots_bits[ROWS];
static unsigned char power_eaten;   /* 1 bit por pastilha de poder */
#define TOTAL_DOTS 131

static char maze_at(int col, int row)
{
    if (row < 0 || row >= ROWS)
        return '#';
    if (col < 0 || col >= COLS)
        return (row == TUNNEL_ROW) ? ' ' : '#';
    if (wall_mask[row] & (1U << col))
        return '#';
    if ((row == 8 || row == 9) && (col == 7 || col == 8))
        return 'D';
    if (row == HOUSE_ROW && col >= 6 && col <= 9)
        return 'H';
    return ' ';
}

static int power_index(int col, int row)
{
    if ((col != 1 && col != 14) || (row != 3 && row != 15))
        return -1;
    return (row == 15 ? 2 : 0) + (col == 14 ? 1 : 0);
}

static int dot_state(int col, int row)  /* 0 nada, 1 pastilha, 2 poder */
{
    int pi = power_index(col, row);
    if (pi >= 0 && !(power_eaten & (1 << pi)))
        return 2;
    if (dots_bits[row] & (1U << col))
        return 1;
    return 0;
}

static void dot_clear(int col, int row)
{
    int pi = power_index(col, row);
    dots_bits[row] &= ~(1U << col);
    if (pi >= 0)
        power_eaten |= (unsigned char)(1 << pi);
}

static int passable(int col, int row)
{
    char c = maze_at(col, row);
    if (c == '#' || c == 'D' || c == 'H')
        return 0;
    return 1;
}

static int norm_col(int col)
{
    while (col < 0) col += COLS;
    while (col >= COLS) col -= COLS;
    return col;
}

/* tiles que mudaram sob os sprites, repintados apos o restore */
static unsigned char dirty_tile[12];  /* linha<<4 | coluna */
static int dirty_n;

static void mark_dirty(int col, int row)
{
    col = norm_col(col);
    if (row < 0 || row >= ROWS || dirty_n >= 12)
        return;
    dirty_tile[dirty_n] = (unsigned char)((row << 4) | col);
    dirty_n++;
}

static int wall_color = COL_GREEN;
static int tile_bg = 1;

static void draw_tile(int col, int row)
{
    int x = col * 8, y = MAZE_Y + row * 8;
    char c = maze_at(col, row);
    if (tile_bg)
        rect_fast(x, y, 8, 8, COL_BLUE);
    if (c == '#') {
        rect_fast(x + 1, y + 1, 6, 6, (unsigned char)wall_color);
    } else if (c == 'D') {
        rect_fast(x, y + 3, 8, 2, COL_RED);     /* porta da casa */
    }
    if (dot_state(col, row) == 1) {
        rect_fast(x + 3, y + 3, 2, 2, COL_YELLOW);
    } else if (dot_state(col, row) == 2 && power_visible) {
        rect_fast(x + 2, y + 1, 4, 6, COL_YELLOW);
        rect_fast(x + 1, y + 2, 6, 4, COL_YELLOW);
    }
    if (fruit_on && col == FRUIT_COL && row == FRUIT_ROW)
        draw_sprite(x, y, spr_fruit[fruit_kind], 0);
}

static void draw_maze(void)
{
    int col, row;
    rect_fast(0, MAZE_Y, 128, ROWS * 8, COL_BLUE);
    tile_bg = 0;
    for (row = 0; row < ROWS; row++)
        for (col = 0; col < COLS; col++)
            draw_tile(col, row);
    tile_bg = 1;
    dirty_n = 0;
}

static unsigned char score_hundreds(unsigned int v)
{
    int n = 0;
    while (v >= 100 && n < 255) {
        v -= 100;
        n++;
    }
    return (unsigned char)n;
}

static void mirror_score(void)
{
    *(volatile unsigned char *)0x0123 = score_hundreds(score);
    *(volatile unsigned char *)0x0124 = score_hundreds(hi_score);
}

static int hud_score, hud_level, hud_lives, hud_fruit;

static void draw_hud(int force)
{
    int i;
    if (force) {
        rect_fast(0, 0, 128, MAZE_Y, COL_BLUE);
        rect_fast(0, 184, 128, 8, COL_BLUE);
        draw_text(2, 1, "PONTOS", COL_GREEN, 1);
        draw_text(100, 1, "NIVEL", COL_GREEN, 1);
        hud_score = hud_level = hud_lives = hud_fruit = -1;
    }
    if ((int)score != hud_score) {
        hud_score = (int)score;
        rect_fast(2, 8, 24, 5, COL_BLUE);
        draw_num(2, 8, score, 6, COL_YELLOW);
        mirror_score();
    }
    if (level != hud_level) {
        hud_level = level;
        rect_fast(100, 8, 12, 5, COL_BLUE);
        draw_num(100, 8, (unsigned int)level, 2, COL_YELLOW);
    }
    if (lives != hud_lives) {
        hud_lives = lives;
        rect_fast(2, 184, 40, 8, COL_BLUE);
        for (i = 0; i < lives - 1 && i < 5; i++)
            draw_sprite(2 + (i << 3) + i, 184, spr_player[0], 0);
    }
    if (fruit_kind != hud_fruit || force) {
        hud_fruit = fruit_kind;
        rect_fast(116, 184, 10, 8, COL_BLUE);
        draw_sprite(118, 184, spr_fruit[fruit_kind], 0);
    }
}

/* save-under dos 5 sprites (heroi + 4 fantasmas): gravacao com
   a tela limpa de sprites, restauracao antes de redesenhar */
#define NSAVE 5
static unsigned char save_buf[NSAVE][24];
static unsigned char save_bx[NSAVE], save_y[NSAVE], save_on[NSAVE];

static void save_under(int slot, int x, int y)
{
    int bx = x >> 2, r;
    unsigned char *dst = save_buf[slot];
    const unsigned char *src;
    if (bx < 0) bx = 0;
    if (bx > 29) bx = 29;
    save_bx[slot] = (unsigned char)bx;
    save_y[slot] = (unsigned char)y;
    save_on[slot] = 1;
    src = (const unsigned char *)(0x8000 + y * 32 + bx);
    for (r = 0; r < 8; r++, src += 32, dst += 3) {
        dst[0] = src[0];
        dst[1] = src[1];
        dst[2] = src[2];
    }
}

static void restore_under(int slot)
{
    int r;
    unsigned char *dst;
    const unsigned char *src = save_buf[slot];
    if (!save_on[slot])
        return;
    save_on[slot] = 0;
    dst = (unsigned char *)(0x8000 + save_y[slot] * 32 + save_bx[slot]);
    for (r = 0; r < 8; r++, dst += 32, src += 3) {
        dst[0] = src[0];
        dst[1] = src[1];
        dst[2] = src[2];
    }
}

static void erase_entities(void)
{
    int i;
    for (i = NSAVE - 1; i >= 0; i--)
        restore_under(i);
}

static int ghost_draw_y(int i)
{
    if (ghost_state[i] == GH_HOUSE) {
        int bob = ((frame_no >> 3) + i * 2) & 3;
        return ghost_y[i] + (bob == 1 ? -2 : bob == 3 ? 2 : 0);
    }
    /* pernas: balanco de 1 px */
    return ghost_y[i] + (((frame_no >> 3) + i) & 1);
}

static const unsigned char *player_sprite(int dir, int frame,
                                          int *mirror)
{
    *mirror = 0;
    if (dir == DIR_L) {
        *mirror = 1;
        return spr_player[frame];
    }
    if (dir == DIR_U)
        return spr_player[2];
    if (dir == DIR_D)
        return spr_player[3];
    return spr_player[frame];
}

static void draw_pupils(int x, int y, int dir)
{
    int ox = (dir == DIR_R) ? 1 : 0;
    int oy = (dir == DIR_D) ? 1 : 0;
    if (dir == DIR_U)
        oy = 0;
    plot(x + 1 + ox, y + 2 + oy, COL_BLUE);
    plot(x + 5 + ox, y + 2 + oy, COL_BLUE);
}

static void draw_entities(void)
{
    int i, frame, mirror;
    /* grava todos os fundos antes de desenhar qualquer sprite */
    save_under(0, player_x, player_y);
    for (i = 0; i < 4; i++)
        save_under(1 + i, ghost_x[i], ghost_draw_y(i));
    if (game_state == GS_DYING) {
        /* boca abrindo ate sumir */
        if (state_timer > 12)
            draw_sprite(player_x, player_y,
                        player_sprite(player_dir,
                                      state_timer > 30 ? 0 : 1,
                                      &mirror),
                        mirror);
    } else if (game_state != GS_CLEAR) {
        frame = player_moving ? ((frame_no >> 2) & 1) : 1;
        draw_sprite(player_x, player_y,
                    player_sprite(player_dir, frame, &mirror),
                    mirror);
    }
    if (game_state == GS_DYING && state_timer <= 40)
        return;                     /* fantasmas somem na morte */
    if (game_state == GS_CLEAR)
        return;
    for (i = 0; i < 4; i++) {
        int gy = ghost_draw_y(i);
        if (ghost_state[i] == GH_EYES || ghost_state[i] == GH_ENTER) {
            draw_sprite(ghost_x[i], gy, spr_eyes[0], 0);
            draw_pupils(ghost_x[i], gy, ghost_dir[i]);
        } else if (ghost_scared[i]) {
            int flash = 0;
            if (fright_timer < 60 && ((frame_no >> 3) & 1))
                flash = 1;
            draw_sprite(ghost_x[i], gy, spr_fright[flash], 0);
        } else {
            draw_sprite(ghost_x[i], gy, spr_ghost[i], 0);
            draw_pupils(ghost_x[i], gy, ghost_dir[i]);
        }
    }
}

/* ---------------- partida ---------------- */

static void add_score(unsigned int pts)
{
    score += pts;
    if (score > hi_score)
        hi_score = score;
    if (!extra_life_done && score >= 10000) {
        extra_life_done = 1;
        lives++;
        sfx_start(8);
    }
}

static int fright_frames(void)
{
    int f = 210 - ((level - 1) << 5) + ((level - 1) << 1);
    if (f < 75) f = 75;
    return f;
}

static void reset_positions(int first)
{
    int i;
    player_x = 7 * 8;
    player_y = MAZE_Y + 19 * 8;
    player_dir = DIR_L;
    player_want = DIR_L;
    player_acc = 0;
    player_moving = 0;
    for (i = 0; i < 4; i++) {
        ghost_x[i] = (i == 2 ? 6 : i == 3 ? 8 : 7) * 8;
        ghost_y[i] = MAZE_Y + HOUSE_ROW * 8;
        ghost_dir[i] = DIR_L;
        ghost_scared[i] = 0;
        ghost_acc[i] = 0;
        patrol_wp[i] = i;
        if (i == 0) {
            ghost_state[i] = GH_ACTIVE;
            ghost_y[i] = MAZE_Y + 7 * 8;    /* fora, acima da casa */
            ghost_timer[i] = 0;
        } else {
            ghost_state[i] = GH_HOUSE;
            ghost_timer[i] = (i == 1 ? 90 : i == 2 ? 270 : 450)
                             - ((level - 1) << 5)
                             - ((level - 1) << 3)
                             - ((level - 1) << 2) - (level - 1);
            if (!first)
                ghost_timer[i] /= 2;
            if (ghost_timer[i] < 30)
                ghost_timer[i] = 30;
        }
    }
    fright_timer = 0;
    chain = 0;
    freeze_timer = 0;
    fruit_on = 0;
    fruit_timer = 0;
}

static void init_level(void)
{
    int col, row;
    dots_left = 0;
    power_eaten = 0;
    dots_eaten = 0;
    fruit_spawned = 0;
    fruit_kind = 0;
    for (row = 0; row < ROWS; row++) {
        dots_bits[row] = 0;
        for (col = 0; col < COLS; col++) {
            int no_dot = 0;
            if (!passable(col, row))
                continue;
            if ((row == 8 || row == TUNNEL_ROW) && (col < 4 || col > 11))
                no_dot = 1;         /* boca do tunel sem pastilha */
            if (row == 19 && col == 7)
                no_dot = 1;         /* largada */
            if (no_dot)
                continue;
            if (power_index(col, row) < 0)
                dots_bits[row] |= (1U << col);
            dots_left++;
        }
    }
    power_visible = 1;
    wall_color = COL_GREEN;
    reset_positions(1);
    game_state = GS_READY;
    state_timer = 60;
    draw_maze();
    draw_hud(1);
    sfx_start(6);
}

static void eat_at(int col, int row)
{
    int i;
    if (col < 0 || col >= COLS || row < 0 || row >= ROWS)
        return;
    if (dot_state(col, row) == 1) {
        dot_clear(col, row);
        dots_left--;
        dots_eaten++;
        add_score(10);
        waka_flip = !waka_flip;
        sfx_start(1);
        mark_dirty(col, row);
    } else if (dot_state(col, row) == 2) {
        dot_clear(col, row);
        dots_left--;
        dots_eaten++;
        add_score(50);
        mark_dirty(col, row);
        fright_timer = fright_frames();
        chain = 0;
        for (i = 0; i < 4; i++) {
            if (ghost_state[i] == GH_ACTIVE ||
                ghost_state[i] == GH_EXITING ||
                ghost_state[i] == GH_HOUSE) {
                ghost_scared[i] = 1;
                if (ghost_state[i] == GH_ACTIVE)
                    ghost_dir[i] = dir_rev[ghost_dir[i]];
            }
        }
        sfx_start(2);
    } else {
        return;
    }
    if (!fruit_on && fruit_spawned < 2 &&
        (dots_eaten == 50 || dots_eaten == 100)) {
        static const unsigned int fruit_pts[6] =
            { 100, 300, 500, 700, 1000, 2000 };
        fruit_on = 1;
        fruit_timer = 270;          /* ~9 s */
        fruit_spawned++;
        (void)fruit_pts;
        mark_dirty(FRUIT_COL, FRUIT_ROW);
    }
    if (dots_left <= 0) {
        game_state = GS_CLEAR;
        state_timer = 75;
        sfx_start(7);
    }
}

static void eat_fruit_check(int col, int row)
{
    int idx = level - 1, pts;
    if (!fruit_on || col != FRUIT_COL || row != FRUIT_ROW)
        return;
    if (idx > 5) idx = 5;
    pts = (idx < 4) ? 100 + (idx << 7) + (idx << 6) + (idx << 3)
                    : (idx == 4 ? 1000 : 2000);
    fruit_on = 0;
    add_score((unsigned int)pts);
    sfx_start(4);
    mark_dirty(FRUIT_COL, FRUIT_ROW);
}

/* um passo de 1 px do heroi */
static void player_step(void)
{
    int col, row;
    if ((player_x & 7) == 0 && ((player_y - MAZE_Y) & 7) == 0) {
        col = norm_col(player_x >> 3);
        row = (player_y - MAZE_Y) >> 3;
        eat_at(col, row);
        eat_fruit_check(col, row);
        if (game_state != GS_PLAY)
            return;
        if (player_want != player_dir &&
            passable(col + dir_dx[player_want],
                     row + dir_dy[player_want]))
            player_dir = player_want;
        if (!passable(col + dir_dx[player_dir],
                      row + dir_dy[player_dir])) {
            player_moving = 0;
            return;
        }
    }
    player_moving = 1;
    player_x += dir_dx[player_dir];
    player_y += dir_dy[player_dir];
    if (player_x < -8)
        player_x += 136;
    if (player_x > 127)
        player_x -= 136;
}

/* alvo de cada personalidade: 0 cacador, 1 emboscada,
   2 patrulha (cantos em ciclo), 3 ao acaso (sem alvo) */
static void ghost_target(int i, int *tx, int *ty)
{
    int pc = norm_col((player_x + 4) >> 3);
    int pr = (player_y + 4 - MAZE_Y) >> 3;
    if (i == 0) {
        *tx = pc;
        *ty = pr;
    } else if (i == 1) {
        *tx = pc + dir_dx[player_dir] * 4;
        *ty = pr + dir_dy[player_dir] * 4;
    } else {
        int gc = norm_col((ghost_x[i] + 4) >> 3);
        int gr = (ghost_y[i] + 4 - MAZE_Y) >> 3;
        int cx = (patrol_wp[i] == 1 || patrol_wp[i] == 2) ? 14 : 1;
        int cy = (patrol_wp[i] >= 2) ? 19 : 1;
        int dx = gc - cx;
        int dy = gr - cy;
        if (dx < 0) dx = -dx;
        if (dy < 0) dy = -dy;
        if (dx + dy <= 2) {
            patrol_wp[i] = (patrol_wp[i] + 1) & 3;
            cx = (patrol_wp[i] == 1 || patrol_wp[i] == 2) ? 14 : 1;
            cy = (patrol_wp[i] >= 2) ? 19 : 1;
        }
        *tx = cx;
        *ty = cy;
    }
}

static int ghost_choose_dir(int i, int col, int row)
{
    int d, best = -1, best_dist = 0, tx, ty;
    int random_pick;
    random_pick = ghost_scared[i];
    if (i == 3 && ghost_state[i] == GH_ACTIVE)
        random_pick = 1;
    ghost_target(i, &tx, &ty);
    if (random_pick) {
        int want = rng() & 3;
        for (d = 0; d < 4; d++) {
            int nd = (want + d) & 3;
            if (nd == dir_rev[ghost_dir[i]])
                continue;
            if (!passable(col + dir_dx[nd], row + dir_dy[nd]))
                continue;
            return nd;
        }
        return dir_rev[ghost_dir[i]];
    }
    for (d = 0; d < 4; d++) {
        int nc, nr, dx, dy, dist;
        if (d == dir_rev[ghost_dir[i]])
            continue;
        nc = col + dir_dx[d];
        nr = row + dir_dy[d];
        if (!passable(nc, nr))
            continue;
        dx = norm_col(nc) - tx;
        dy = nr - ty;
        if (dx < 0) dx = -dx;
        if (dy < 0) dy = -dy;
        dist = dx + dy;
        if (best < 0 || dist < best_dist) {
            best = d;
            best_dist = dist;
        }
    }
    if (best < 0)
        return dir_rev[ghost_dir[i]];
    return best;
}

/* Olhos: direcao de volta a porta para cada tile de corredor,
   pre-calculada por busca em largura sobre o labirinto e
   empacotada a 2 bits por tile (ordem de leitura). Sem isso a
   escolha gulosa pelo alvo entra em laco em varios pontos. */
static const unsigned char eyes_dir_packed[37] = {
    0x03,0x7C,0xD5,0xFF,0xFF,0x00,0x1C,0x57,0xE5,0x6B,0xF5,0x0F,
    0x28,0x97,0x00,0x86,0x55,0x0A,0xA0,0x55,0xEA,0x0B,0x58,0x60,
    0xA5,0x6A,0x61,0x18,0xE8,0xBA,0x58,0x86,0x60,0x6A,0x55,0x01,
    0x80
};

static int eyes_dir_at(int col, int row)
{
    int idx = 0, c, r;
    for (r = 0; r <= row; r++)
        for (c = 0; c < COLS; c++) {
            if (r == row && c == col)
                return (eyes_dir_packed[idx >> 2] >>
                        ((idx & 3) << 1)) & 3;
            if (passable(c, r))
                idx++;
        }
    return DIR_D;
}

/* um passo de 1 px do fantasma i */
static void ghost_step(int i)
{
    int col, row;
    if (ghost_state[i] == GH_HOUSE)
        return;
    if (ghost_state[i] == GH_EXITING) {
        int door_x = DOOR_COL * 8;
        int out_y = MAZE_Y + 7 * 8;
        if (ghost_x[i] < door_x) {
            ghost_x[i]++;
            ghost_dir[i] = DIR_R;
        } else if (ghost_x[i] > door_x) {
            ghost_x[i]--;
            ghost_dir[i] = DIR_L;
        } else if (ghost_y[i] > out_y) {
            ghost_y[i]--;
            ghost_dir[i] = DIR_U;
        } else {
            ghost_state[i] = GH_ACTIVE;
            ghost_dir[i] = (rng() & 1) ? DIR_L : DIR_R;
        }
        return;
    }
    if (ghost_state[i] == GH_ENTER) {
        ghost_dir[i] = DIR_D;
        if (ghost_y[i] < MAZE_Y + HOUSE_ROW * 8)
            ghost_y[i]++;
        else {
            ghost_scared[i] = 0;
            ghost_state[i] = GH_EXITING;
        }
        return;
    }
    /* ativo ou olhos */
    if ((ghost_x[i] & 7) == 0 && ((ghost_y[i] - MAZE_Y) & 7) == 0) {
        col = norm_col(ghost_x[i] >> 3);
        row = (ghost_y[i] - MAZE_Y) >> 3;
        if (ghost_state[i] == GH_EYES) {
            if (col == DOOR_COL && row == DOOR_ROW) {
                ghost_state[i] = GH_ENTER;
                return;
            }
            ghost_dir[i] = eyes_dir_at(col, row);
        } else {
            ghost_dir[i] = ghost_choose_dir(i, col, row);
        }
    }
    ghost_x[i] += dir_dx[ghost_dir[i]];
    ghost_y[i] += dir_dy[ghost_dir[i]];
    if (ghost_x[i] < -8)
        ghost_x[i] += 136;
    if (ghost_x[i] > 127)
        ghost_x[i] -= 136;
}

static int ghost_speed(int i)
{
    int col, row, sp;
    if (ghost_state[i] == GH_EYES || ghost_state[i] == GH_ENTER)
        return 42;
    if (ghost_state[i] == GH_EXITING)
        return 18;
    if (ghost_scared[i])
        return 17;
    sp = 25 + (level - 1) * 2;
    if (sp > 33) sp = 33;
    col = norm_col((ghost_x[i] + 4) >> 3);
    row = (ghost_y[i] + 4 - MAZE_Y) >> 3;
    if (row == TUNNEL_ROW && (col < 2 || col > 13))
        sp = 15;                    /* lento no tunel */
    return sp;
}

static void update_play(void)
{
    int i, sp;
    if (freeze_timer > 0) {
        freeze_timer--;
        return;
    }
    if (fright_timer > 0) {
        fright_timer--;
        if (fright_timer == 0) {
            for (i = 0; i < 4; i++)
                ghost_scared[i] = 0;
            chain = 0;
        }
    }
    if (fruit_on) {
        fruit_timer--;
        if (fruit_timer <= 0) {
            fruit_on = 0;
            mark_dirty(FRUIT_COL, FRUIT_ROW);
        }
    }
    /* heroi */
    sp = (level >= 3) ? 31 : 30;
    player_acc += sp;
    while (player_acc >= 16) {
        player_acc -= 16;
        player_step();
        if (game_state != GS_PLAY)
            return;
    }
    /* fantasmas */
    for (i = 0; i < 4; i++) {
        if (ghost_state[i] == GH_HOUSE) {
            if (ghost_timer[i] > 0)
                ghost_timer[i]--;
            if (ghost_timer[i] <= 0)
                ghost_state[i] = GH_EXITING;
            continue;
        }
        ghost_acc[i] += ghost_speed(i);
        while (ghost_acc[i] >= 16) {
            ghost_acc[i] -= 16;
            ghost_step(i);
        }
    }
    /* colisoes */
    for (i = 0; i < 4; i++) {
        int dx, dy;
        if (ghost_state[i] != GH_ACTIVE)
            continue;
        dx = ghost_x[i] - player_x;
        dy = ghost_y[i] - player_y;
        if (dx < 0) dx = -dx;
        if (dy < 0) dy = -dy;
        if (dx >= 6 || dy >= 6)
            continue;
        if (ghost_scared[i]) {
            chain++;
            if (chain > 4) chain = 4;
            add_score((unsigned int)(200 << (chain - 1)));
            ghosts_eaten++;
            ghost_scared[i] = 0;
            ghost_state[i] = GH_EYES;
            freeze_timer = 10;
            sfx_start(3);
            return;
        }
        deaths++;
        game_state = GS_DYING;
        state_timer = 55;
        sfx_start(5);
        return;
    }
}

static void repaint_dirty(void)
{
    int i;
    for (i = 0; i < dirty_n; i++)
        draw_tile(dirty_tile[i] & 15, dirty_tile[i] >> 4);
    dirty_n = 0;
}

static void overlay_text(const char *s, unsigned char c)
{
    int y = MAZE_Y + 12 * 8 + 1;
    rect_fast(24, y - 2, 80, 11, COL_BLUE);
    draw_text_c(y, s, c, 1);
}

static void clear_overlay(void)
{
    int col;
    for (col = 3; col <= 12; col++) {
        draw_tile(col, 12);
        draw_tile(col, 13);
    }
}

static void play_game(void)
{
    int prev_input = 0xFFFF;
    unsigned int last_ticks = ticks;
    score = 0;
    lives = 3;
    level = 1;
    deaths = 0;
    ghosts_eaten = 0;
    extra_life_done = 0;
    overlay_shown = 0;
    rng_state = (unsigned int)(ticks + frame_no + 12345);
    init_level();
    for (;;) {
        int input, dt, step;
        unsigned int now;
        frame_wait();
        now = ticks;
        dt = (now - last_ticks >= 36U) ? 3 :
             (now - last_ticks >= 24U) ? 2 : 1;
        last_ticks = now;
        input = read_input();
        if (input & MOVE_UP) player_want = DIR_U;
        if (input & MOVE_DOWN) player_want = DIR_D;
        if (input & MOVE_LEFT) player_want = DIR_L;
        if (input & MOVE_RIGHT) player_want = DIR_R;
        if (game_state == GS_PLAY &&
            player_want == dir_rev[player_dir])
            player_dir = player_want;   /* inversao imediata */
        for (step = 0; step < dt; step++) {
            frame_no++;
            if (game_state == GS_PLAY) {
                if (++blink_count >= 15) {
                    blink_count = 0;
                    power_visible = !power_visible;
                    mark_dirty(1, 3);
                    mark_dirty(14, 3);
                    mark_dirty(1, 15);
                    mark_dirty(14, 15);
                }
                update_play();
            } else if (game_state == GS_READY) {
                state_timer--;
                if (state_timer <= 0)
                    game_state = GS_PLAY;
            } else if (game_state == GS_DYING) {
                state_timer--;
                if (state_timer <= 0) {
                    lives--;
                    if (lives <= 0) {
                        game_state = GS_OVER;
                        state_timer = 150;
                    } else {
                        erase_entities();
                        clear_overlay();
                        reset_positions(0);
                        draw_maze();
                        game_state = GS_READY;
                        state_timer = 45;
                    }
                }
            } else if (game_state == GS_CLEAR) {
                state_timer--;
                if ((state_timer & 15) == 0) {
                    erase_entities();
                    wall_color = (wall_color == COL_GREEN)
                                 ? COL_RED : COL_GREEN;
                    draw_maze();
                }
                if (state_timer <= 0) {
                    level++;
                    erase_entities();
                    init_level();
                }
            } else if (game_state == GS_OVER) {
                state_timer--;
                if (state_timer <= 0 ||
                    ((input & MOVE_FIRE) && !(prev_input & MOVE_FIRE)))
                    return;
            }
        }
        prev_input = input;
        sfx_tick(dt);
        erase_entities();
        if (overlay_shown && game_state == GS_PLAY) {
            clear_overlay();
            overlay_shown = 0;
        }
        repaint_dirty();
        draw_hud(0);
        draw_entities();
        if (game_state == GS_READY) {
            overlay_text("PRONTO!", COL_YELLOW);
            overlay_shown = 1;
        } else if (game_state == GS_OVER) {
            overlay_text("FIM DE JOGO", COL_RED);
            overlay_shown = 1;
        }
    }
}

/* ---------------- titulo ---------------- */

static void draw_title(void)
{
    int i, x;
    rect_fast(0, 0, 128, 192, COL_BLUE);
    draw_text_c(10, "PACK'N", COL_RED, 3);
    draw_text_c(8, "PACK'N", COL_YELLOW, 3);
    draw_text_c(28, "BOY", COL_RED, 3);
    draw_text_c(26, "BOY", COL_YELLOW, 3);
    draw_text_c(46, "MC-1000", COL_GREEN, 1);
    /* corredor com heroi, pastilhas e os 4 fantasmas atras */
    rect_fast(0, 56, 128, 3, COL_GREEN);
    rect_fast(0, 72, 128, 3, COL_GREEN);
    for (x = 66; x < 124; x += 8)
        rect_fast(x, 64, 2, 2, COL_YELLOW);
    rect_fast(122, 62, 5, 5, COL_YELLOW);       /* poder */
    draw_sprite(54, 61, spr_player[0], 0);
    for (i = 0; i < 4; i++) {
        int gx = 38 - (i << 3) - (i << 1) - i;
        draw_sprite(gx, 61, spr_ghost[i], 0);
        plot(gx + 2, 63, COL_BLUE);
        plot(gx + 6, 63, COL_BLUE);
    }
    draw_text_c(88, "CACADOR EMBOSCA PATRULHA ACASO", COL_YELLOW, 1);
    draw_text_c(118, "PASTILHA 10 PODER 50", COL_GREEN, 1);
    draw_text_c(126, "FANTASMA 200-1600", COL_GREEN, 1);
    draw_text_c(138, "Q A O P OU JOYSTICK", COL_GREEN, 1);
    draw_text_c(154, "MARCELO COELHO SILVA", COL_YELLOW, 1);
    if (hi_score > 0) {
        draw_text(34, 166, "RECORDE", COL_GREEN, 1);
        draw_num(64, 166, hi_score, 6, COL_YELLOW);
    }
}

static void title_screen(void)
{
    int input, prev = 0xFFFF;
    game_state = 0;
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
        if ((frame_no & 7) == 0) {      /* boca do heroi */
            rect_fast(54, 61, 8, 8, COL_BLUE);
            draw_sprite(54, 61,
                        spr_player[(frame_no >> 3) & 1], 0);
        }
        if ((frame_no & 15) == 0) {
            rect_fast(8, 182, 112, 7, COL_BLUE);
            if ((frame_no >> 4) & 1)
                draw_text_c(183, "M TECLADO - FOGO JOYSTICK",
                            COL_YELLOW, 1);
        }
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
    }
    return 0;
}
