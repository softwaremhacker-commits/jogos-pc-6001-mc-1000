/*
 * NOSTROMO MC-1000 - conversao homebrew para o CCE MC-1000
 * ---------------------------------------------------------
 * Recriacao ORIGINAL, escrita do zero em C (z88dk, alvo +mc1000),
 * inspirada na mecanica classica de furtividade a bordo de uma
 * nave (Nostromo, AX-2, ASCII, 1982, PC-6001 Mode 1): percorrer
 * salas e corredores coletando os itens necessarios e alcancar
 * a escotilha de saida, enquanto um alienigena INVISIVEL ronda a
 * nave e so se revela ao detectar o tripulante (ou sob o pulso
 * do sensor de movimento, limitado pela bateria). Nenhuma ROM,
 * codigo, mapa ou arte do original foi copiado; mapas, desenhos
 * e sons sao originais, feitos para o hardware do MC-1000.
 * Sequencia 06 do conjunto "Jogos PC 6001 - MC 1000".
 * Credito: Preparado pelo Dr. Marcelo Coelho Silva, advogado
 * OAB-ES 28266.
 *
 * Motor reaproveitado dos portes anteriores (Freeway/H.E.R.O./
 * Pitfall! MC-1000, provados no MAME4droid do Marcelo):
 *  - Modo de jogo do MC-1000: fita principal -subtype=gaming
 *    (TLOAD, origem 0x0100, entrada 0x0200), pagina de variaveis
 *    0x0100-0x01FF reinicializada na partida, placar espelhado em
 *    MC_SCOREA/MC_SCOREB e IRQ da ROM NAO encadeada.
 *  - MC6847 em CG6: 128x192, 4 cores, VRAM em 0x8000, porta
 *    0x80 = 0x98 (CSS=0: verde/amarelo/azul/vermelho). CSS=0 e o
 *    certo para a nave: azul e o piso/casco escuro, verde sao
 *    terminais, portas e itens, amarelo e o tripulante e a luz
 *    do sensor, vermelho e o alienigena e o alerta. O CSS=1
 *    (buff/ciano/magenta/laranja) tiraria o azul escuro do piso
 *    e o verde dos terminais, as duas cores da cena.
 *  - Desenho incremental: o mapa e desenhado uma vez por fase;
 *    tripulante e alienigena (quando visivel) sao apagados com
 *    save-under (bytes da VRAM sob o sprite guardados antes de
 *    desenhar e restaurados ao apagar). O alienigena invisivel
 *    simplesmente nao e desenhado: so o sensor o denuncia.
 *  - AY-3-8910 direto, reg7 reescrito a cada varredura da matriz.
 *  - Joystick 1 em paralelo a linha Y1 (sobe=I, desce=Q,
 *    esquerda=Y, direita=1, fogo=9). Quem comeca escolhe o modo:
 *    fogo = joystick (Q desce); M/espaco = teclado (Q sobe,
 *    A desce, O/P lados, M/espaco = pulso do sensor).
 *  - IRQ propria de 368 Hz so contando ticks; movimento
 *    compensado por dt (passos por quadro).
 *
 * Controles: direcoes andam (parado = furtivo, o alienigena
 * detecta de muito mais perto); fogo dispara o pulso do sensor
 * (consome bateria, revela o alienigena no raio por instantes).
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

#define HUD_H   16
#define TILE    8
#define MAP_W   16
#define MAP_H   20
#define PLAY_Y  HUD_H            /* mapa: y 16..175, barra em 176 */

static void plot(int x, int y, unsigned char c);
static void rect_fast(int x, int y, int w, int h, unsigned char c);

/* tipos de tela (feature_type) */
#define FT_PLAIN 0
#define FT_LOGS  1
#define FT_TAR   2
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

static const unsigned char font_rows[59][5] = {
    {0,0,0,0,0},
    {2,2,2,0,2},
    {0,0,0,0,0},
    {0,0,0,0,0},
    {0,0,0,0,0},
    {0,0,0,0,0},
    {0,0,0,0,0},
    {0,0,0,0,0},
    {0,0,0,0,0},
    {0,0,0,0,0},
    {0,0,0,0,0},
    {0,2,7,2,0},
    {0,0,0,0,0},
    {0,0,7,0,0},
    {0,0,0,0,0},
    {1,1,2,4,4},
    {7,5,5,5,7},
    {2,6,2,2,7},
    {7,1,7,4,7},
    {7,1,3,1,7},
    {5,5,7,1,1},
    {7,4,7,1,7},
    {7,4,7,5,7},
    {7,1,2,2,2},
    {7,5,7,5,7},
    {7,5,7,1,7},
    {0,2,0,2,0},
    {0,0,0,0,0},
    {0,0,0,0,0},
    {0,0,0,0,0},
    {0,0,0,0,0},
    {0,0,0,0,0},
    {0,0,0,0,0},
    {2,5,7,5,5},
    {6,5,6,5,6},
    {3,4,4,4,3},
    {6,5,5,5,6},
    {7,4,6,4,7},
    {7,4,6,4,4},
    {3,4,5,5,3},
    {5,5,7,5,5},
    {7,2,2,2,7},
    {7,1,1,5,2},
    {5,5,6,5,5},
    {4,4,4,4,7},
    {5,7,7,5,5},
    {5,7,7,7,5},
    {2,5,5,5,2},
    {6,5,6,4,4},
    {2,5,5,6,3},
    {6,5,6,5,5},
    {3,4,2,1,6},
    {7,2,2,2,2},
    {5,5,5,5,7},
    {5,5,5,5,2},
    {5,5,7,7,5},
    {5,5,2,5,5},
    {5,5,2,2,2},
    {7,1,2,4,7},
};

static void draw_text(int x, int y, const char *s, unsigned char c, int scale)
{
    int r, col;
    const unsigned char *rows;
    for (; *s; s++) {
        rows = font_rows[(*s >= 32 && *s <= 90) ? *s - 32 : 0];
        for (r = 0; r < 5; r++)
            for (col = 0; col < 3; col++)
                if (rows[r] & (4 >> col)) {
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
static const unsigned char spr_crew[] = { 0x0F,0x05,0xF0,0x50,0x3F,0x1A,0xFC,0xA4,0x3F,0x1A,0xFC,0xA4,0x0F,0x05,0xF0,0x50,0x3F,0x05,0xFC,0x50,0x3F,0x04,0xFC,0x10,0x0C,0x00,0x30,0x00,0x3C,0x00,0x3C,0x00 }; /* 8x8 wb=2 */
static const unsigned char spr_crew2[] = { 0x0F,0x05,0xF0,0x50,0x3F,0x1A,0xFC,0xA4,0x3F,0x1A,0xFC,0xA4,0x0F,0x05,0xF0,0x50,0x3F,0x05,0xFC,0x50,0x3F,0x04,0xFC,0x10,0x30,0x00,0x0C,0x00,0xF0,0x00,0x0F,0x00 }; /* 8x8 wb=2 */
static const unsigned char spr_alien[] = { 0xC3,0xC3,0xC3,0xC3,0x3F,0x3F,0xFC,0xFC,0xFF,0xFD,0xFF,0x7F,0x3F,0x3F,0xFC,0xFC,0x0F,0x0F,0xF0,0xF0,0x3C,0x3C,0x3C,0x3C,0xCC,0xCC,0x33,0x33,0xC0,0xC0,0x03,0x03 }; /* 8x8 wb=2 */
static const unsigned char spr_item[] = { 0x0F,0x00,0x00,0x00,0x3F,0x05,0xC0,0x00,0xFF,0x1F,0xF0,0x40,0xFF,0x1F,0xF0,0x40,0x3F,0x05,0xC0,0x00,0x0F,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00 }; /* 8x8 wb=2 */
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
 * Canal A: efeitos. Ruido no canal C: respingo/queda.
 * Mixer 0x5C: IOA saida (bit6=1), IOB entrada (bit7=0), tom A
 * ligado, tons B/C desligados, ruido so no C. A varredura da
 * matriz reescreve este mesmo valor no reg7. */
#define AY_MIXER 0x5C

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

static const char *ship_map[3][20] = {
    {
        "################",
        "#P...#....#....#",
        "#....D....D....#",
        "#....#....#....#",
        "##.####.#####.##",
        "#.....#.....#..#",
        "#.....D..A..D..#",
        "#.....#.....#..#",
        "#####.#####..###",
        "#....#.....#...#",
        "#....D.....D.E.#",
        "#....#.....#...#",
        "#.##########.###",
        "#......#.......#",
        "#......D.......#",
        "#......#.......#",
        "####.######.####",
        "#....#....#....#",
        "#....D....D....#",
        "################",
    },
    {
        "################",
        "#....#.....#...#",
        "#.P..D..#..D.E.#",
        "#....#..#..#...#",
        "###.####.#####.#",
        "#...#......#...#",
        "#...D..##..D...#",
        "#.###..##..###.#",
        "#......##......#",
        "#.####.#####.#.#",
        "#.#....#...#.#.#",
        "#.#.##.D.A.D.#.#",
        "#...##.#...#...#",
        "#####.######.###",
        "#......#.......#",
        "#.####.D.####..#",
        "#....#...#...#.#",
        "#....D...D...#.#",
        "#....#...#.....#",
        "################",
    },
    {
        "################",
        "#P...#....#....#",
        "#....D....D..E.#",
        "#.####.####.####",
        "#......#.......#",
        "####.#.#####.#.#",
        "#....#.....#.#.#",
        "#.########.#.#.#",
        "#..........#...#",
        "#.######.#####.#",
        "#.#....#.....#.#",
        "#.#.##.#####.#.#",
        "#...##.....#...#",
        "#####.####.#.###",
        "#.....#....#...#",
        "#.###.D.##.D...#",
        "#...#...##...#.#",
        "#...D....A...#.#",
        "#...#........#.#",
        "################",
    },
};
static const unsigned char item_spot[3][6][2] = {
    { {13,2}, {2,6}, {7,10}, {3,14}, {11,14}, {13,17} },
    { {13,1}, {2,5}, {13,8}, {2,14}, {7,17}, {12,16} },
    { {13,4}, {1,8}, {12,10}, {2,14}, {12,15}, {7,18} },
};

/* ---------------- estado exposto (smoke test le pelo .map) ------- */
int hero_x, hero_y;             /* pixels, origem no mapa (y+16) */
int alien_x, alien_y;
int alien_visible;              /* desenhado neste quadro */
int alien_state;                /* 0 ronda invisivel, 1 cacando */
int phase;
int items_found, items_needed;
int item_x, item_y;             /* 1o item restante (pixels) */
int exit_x, exit_y;             /* escotilha (pixels) */
int battery;                    /* 0..100 */
int sensor_pings;
int deaths_count;
unsigned int score;
int lives;
int time_sec;                   /* oxigenio da fase */

static unsigned int hi_score;
static int map_no;
static int start_x, start_y, alien_home_x, alien_home_y;
static unsigned char item_taken[6];
static int reveal_timer;        /* quadros de alienigena visivel */
static int hunt_timer;          /* quadros ate perder o rastro */
static int alien_dir_x, alien_dir_y;
static int alien_stuck;
static int frame_no;
static int msg_timer;
static const char *msg_text;
static unsigned int rng_state;
static int hero_moving;
static int beep_timer;
static int drawn_phase;         /* fase desenhada (poke externo) */
static int exit_unlocked_drawn;

/* save-under: tripulante (slot 0) e alienigena (slot 1) */
static unsigned char buf_hero[40], buf_alien[40];
static unsigned char *save_buf[2] = { buf_hero, buf_alien };
static unsigned char save_bx[2], save_y[2], save_on[2];

static void save_under(int slot, int x, int y)
{
    int bx = x >> 2, r;
    unsigned char *dst = save_buf[slot];
    const unsigned char *src;
    if (bx < 0) bx = 0;
    if (bx > 28) bx = 28;
    save_bx[slot] = (unsigned char)bx;
    save_y[slot] = (unsigned char)y;
    save_on[slot] = 1;
    src = (const unsigned char *)(0x8000 + y * 32 + bx);
    for (r = 0; r < 8; r++, src += 32, dst += 4)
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
    dst = (unsigned char *)(0x8000 + save_y[slot] * 32 + save_bx[slot]);
    for (r = 0; r < 8; r++, dst += 32, src += 4)
        memcpy(dst, src, 4);
}

static unsigned int rnd(void)
{
    rng_state = rng_state * 25173U + 13849U;
    return (rng_state >> 8) & 0xFF;
}

static char tile_at(int tx, int ty)
{
    if (tx < 0 || tx >= MAP_W || ty < 0 || ty >= MAP_H)
        return '#';
    return ship_map[map_no][ty][tx];
}

/* escotilha trancada e solida ate coletar todos os itens */
static int solid_tile(int tx, int ty)
{
    char c = tile_at(tx, ty);
    if (c == '#')
        return 1;
    if (c == 'E' && items_found < items_needed)
        return 1;
    return 0;
}

static int box_blocked(int x, int y)
{
    return solid_tile((x + 1) >> 3, (y + 1) >> 3) ||
           solid_tile((x + 6) >> 3, (y + 1) >> 3) ||
           solid_tile((x + 1) >> 3, (y + 6) >> 3) ||
           solid_tile((x + 6) >> 3, (y + 6) >> 3);
}

static void mirror_score(void)
{
    *(volatile unsigned char *)0x0123 =
        (unsigned char)(score / 10 > 255 ? 255 : score / 10);
    *(volatile unsigned char *)0x0124 =
        (unsigned char)(hi_score / 10 > 255 ? 255 : hi_score / 10);
}

static void set_msg(const char *s)
{
    msg_text = s;
    msg_timer = 90;
}

/* ---------------- desenho do mapa e HUD ------------------------- */
/* padroes de tile 8x8 (2 bytes/linha, 2 bits/pixel) desenhados
 * direto na VRAM: o mapa inteiro sai rapido na transicao */
static const unsigned char tile_pat[6][16] = {
    /* 0 piso par (grade) */ { 0xAA,0xAA, 0x8A,0xAA, 0xAA,0xAA, 0xAA,0xAA,
                               0xAA,0xAA, 0xAA,0xAA, 0xAA,0xA2, 0xAA,0xAA },
    /* 1 piso impar */       { 0xAA,0xAA, 0xAA,0xAA, 0xAA,0xAA, 0xAA,0xAA,
                               0xAA,0xAA, 0xAA,0xAA, 0xAA,0xAA, 0xAA,0xAA },
    /* 2 parede */           { 0x00,0x00, 0x2A,0xA8, 0x2A,0xA8, 0x28,0xA8,
                               0x2A,0x28, 0x2A,0xA8, 0x2A,0xA8, 0x00,0x00 },
    /* 3 porta */            { 0x00,0x00, 0x2A,0xA8, 0x2A,0xA8, 0x29,0xA8,
                               0x2A,0x68, 0x2A,0xA8, 0x2A,0xA8, 0x00,0x00 },
    /* 4 escotilha trancada */{ 0xFF,0xFF, 0xFF,0xFF, 0xFA,0xAF, 0xFA,0xAF,
                               0xFA,0xAF, 0xFA,0xAF, 0xFF,0xFF, 0xFF,0xFF },
    /* 5 escotilha aberta */ { 0x55,0x55, 0x55,0x55, 0x5A,0xA5, 0x5A,0xA5,
                               0x5A,0xA5, 0x5A,0xA5, 0x55,0x55, 0x55,0x55 }
};

static void draw_tile(int tx, int ty)
{
    char c = tile_at(tx, ty);
    int pat = c == '#' ? 2 : c == 'D' ? 3 :
              c == 'E' ? (items_found >= items_needed ? 5 : 4) :
              ((tx + ty) & 1) ? 1 : 0;
    const unsigned char *src = tile_pat[pat];
    unsigned char *dst = (unsigned char *)
        (0x8000 + (PLAY_Y + ty * TILE) * 32 + tx * 2);
    int r;
    for (r = 0; r < 8; r++, dst += 32, src += 2) {
        dst[0] = src[0];
        dst[1] = src[1];
    }
}

static void draw_items(void)
{
    int i;
    item_x = item_y = -1;
    for (i = 0; i < items_needed; i++) {
        if (item_taken[i])
            continue;
        if (item_x < 0) {
            item_x = item_spot[map_no][i][0] * TILE;
            item_y = item_spot[map_no][i][1] * TILE;
        }
        blit_sprite(item_spot[map_no][i][0] * TILE + 1,
                    PLAY_Y + item_spot[map_no][i][1] * TILE,
                    2, 8, spr_item, 0);
    }
}

static int hud_score, hud_lives, hud_phase, hud_items, hud_time,
           hud_batt, hud_sensor;

static int alien_dist(void)
{
    int dx = hero_x - alien_x, dy = hero_y - alien_y;
    if (dx < 0) dx = -dx;
    if (dy < 0) dy = -dy;
    return dx + dy;
}

static void draw_hud(int force)
{
    int i, seg;
    if (force) {
        rect_fast(0, 0, 128, HUD_H, COL_BLUE);
        rect_fast(0, HUD_H - 1, 128, 1, COL_GREEN);
        draw_text(2, 2, "PONTOS", COL_GREEN, 1);
        draw_text(2, 9, "O2", COL_GREEN, 1);
        draw_text(52, 2, "FASE", COL_GREEN, 1);
        draw_text(52, 9, "ITENS", COL_GREEN, 1);
        draw_text(92, 2, "VIDAS", COL_GREEN, 1);
        draw_text(92, 9, "SENSOR", COL_GREEN, 1);
        hud_score = hud_lives = hud_phase = hud_items = -1;
        hud_time = hud_batt = hud_sensor = -1;
    }
    if ((int)score != hud_score) {
        hud_score = (int)score;
        rect_fast(28, 2, 20, 5, COL_BLUE);
        draw_num(28, 2, score, 5, COL_YELLOW);
        mirror_score();
    }
    if (time_sec != hud_time) {
        hud_time = time_sec;
        rect_fast(12, 9, 20, 5, COL_BLUE);
        draw_num(12, 9, time_sec / 60, 1, COL_YELLOW);
        draw_text(16, 9, ":", COL_YELLOW, 1);
        draw_num(20, 9, time_sec % 60, 2, COL_YELLOW);
    }
    if (phase != hud_phase) {
        hud_phase = phase;
        rect_fast(72, 2, 8, 5, COL_BLUE);
        draw_num(72, 2, phase, 2, COL_YELLOW);
    }
    if (items_found * 16 + items_needed != hud_items) {
        hud_items = items_found * 16 + items_needed;
        rect_fast(76, 9, 12, 5, COL_BLUE);
        draw_num(76, 9, items_found, 1, COL_YELLOW);
        draw_text(80, 9, "/", COL_YELLOW, 1);
        draw_num(84, 9, items_needed, 1, COL_YELLOW);
    }
    if (lives != hud_lives) {
        hud_lives = lives;
        rect_fast(116, 2, 12, 5, COL_BLUE);
        for (i = 0; i < lives && i < 3; i++)
            rect_fast(116 + i * 4, 3, 3, 4, COL_YELLOW);
    }
    /* barra do sensor: segmentos vermelhos = proximidade */
    seg = alien_dist() > 96 ? 0 : alien_dist() > 72 ? 1 :
          alien_dist() > 52 ? 2 : alien_dist() > 36 ? 3 :
          alien_dist() > 22 ? 4 : 5;
    if (seg != hud_sensor || force) {
        hud_sensor = seg;
        rect_fast(116, 9, 12, 5, COL_BLUE);
        for (i = 0; i < seg; i++)
            rect_fast(116 + i * 2, 9, 2, 5, COL_RED);
        if (seg == 0)
            rect_fast(116, 11, 2, 1, COL_GREEN);
    }
    /* barra inferior: bateria + mensagem */
    if (battery != hud_batt || force) {
        hud_batt = battery;
        rect_fast(0, 176, 128, 16, COL_BLUE);
        rect_fast(0, 176, 128, 1, COL_GREEN);
        draw_text(2, 180, "BATERIA", COL_GREEN, 1);
        rect_fast(32, 180, 42, 5, COL_GREEN);
        rect_fast(33, 181, battery * 40 / 100, 3,
                  battery > 25 ? COL_YELLOW : COL_RED);
        if (msg_timer > 0 && msg_text)
            draw_text_c(186, msg_text, COL_YELLOW, 1);
    }
}

static void draw_scene_hud(int with_hud)
{
    int tx, ty;
    if (with_hud)
        draw_hud(1);
    for (ty = 0; ty < MAP_H; ty++) {
        const char *row = ship_map[map_no][ty];
        unsigned char *dst = (unsigned char *)
            (0x8000 + (PLAY_Y + ty * TILE) * 32);
        for (tx = 0; tx < MAP_W; tx++, dst += 2) {
            char c = row[tx];
            const unsigned char *src = tile_pat[
                c == '#' ? 2 : c == 'D' ? 3 :
                c == 'E' ? (items_found >= items_needed ? 5 : 4) :
                ((tx + ty) & 1) ? 1 : 0];
            dst[0] = src[0];   dst[1] = src[1];
            dst[32] = src[2];  dst[33] = src[3];
            dst[64] = src[4];  dst[65] = src[5];
            dst[96] = src[6];  dst[97] = src[7];
            dst[128] = src[8]; dst[129] = src[9];
            dst[160] = src[10]; dst[161] = src[11];
            dst[192] = src[12]; dst[193] = src[13];
            dst[224] = src[14]; dst[225] = src[15];
        }
    }
    draw_items();
    drawn_phase = phase;
    exit_unlocked_drawn = items_found >= items_needed;
}

static void draw_scene(void)
{
    draw_scene_hud(1);
}

/* ---------------- fase / entidades ------------------------------ */
static void setup_phase(void)
{
    int tx, ty, i;
    map_no = (phase - 1) % 3;
    items_needed = 2 + phase;
    if (items_needed > 6)
        items_needed = 6;
    items_found = 0;
    for (i = 0; i < 6; i++)
        item_taken[i] = 0;
    for (ty = 0; ty < MAP_H; ty++)
        for (tx = 0; tx < MAP_W; tx++) {
            char c = tile_at(tx, ty);
            if (c == 'P') { start_x = tx * TILE; start_y = ty * TILE; }
            if (c == 'A') {
                alien_home_x = tx * TILE;
                alien_home_y = ty * TILE;
            }
            if (c == 'E') { exit_x = tx * TILE; exit_y = ty * TILE; }
        }
    hero_x = start_x; hero_y = start_y;
    alien_x = alien_home_x; alien_y = alien_home_y;
    alien_state = 0;
    alien_visible = 0;
    reveal_timer = 0;
    hunt_timer = 0;
    alien_dir_x = 1; alien_dir_y = 0;
    alien_stuck = 0;
    battery = 100;
    time_sec = 180;
    hero_moving = 0;
    beep_timer = 0;
    save_on[0] = save_on[1] = 0;
    set_msg("COLETE OS ITENS");
}

static void erase_entities(void)
{
    restore_under(1);
    restore_under(0);
    alien_visible = 0;
}

static void draw_entities(void)
{
    if (reveal_timer > 0 || alien_state == 1) {
        save_under(1, alien_x - 1, PLAY_Y + alien_y);
        blit_sprite(alien_x, PLAY_Y + alien_y, 2, 8, spr_alien,
                    (frame_no >> 2) & 1);
        alien_visible = 1;
    }
    save_under(0, hero_x - 1, PLAY_Y + hero_y);
    blit_sprite(hero_x, PLAY_Y + hero_y, 2, 8,
                hero_moving && ((frame_no >> 2) & 1) ? spr_crew2
                                                     : spr_crew,
                0);
}

/* alienigena some pelos dutos e reaparece longe do tripulante */
static void alien_relocate(void)
{
    int tries, tx, ty;
    for (tries = 0; tries < 40; tries++) {
        tx = 1 + (rnd() % 14);
        ty = 1 + (rnd() % 18);
        if (tile_at(tx, ty) == '#' || tile_at(tx, ty) == 'E')
            continue;
        alien_x = tx * TILE;
        alien_y = ty * TILE;
        if (alien_dist() > 72)
            return;
    }
    alien_x = alien_home_x;
    alien_y = alien_home_y;
}

static int alien_step(int dx, int dy)
{
    int nx = alien_x + dx, ny = alien_y + dy;
    if (box_blocked(nx, ny))
        return 0;
    alien_x = nx;
    alien_y = ny;
    return 1;
}

static void update_alien(void)
{
    int dist = alien_dist();
    int detect_r = hero_moving ? 44 + phase * 2 : 18;
    int speed, moved = 0, s;

    if (detect_r > 64)
        detect_r = 64;
    if (alien_state == 0 && dist < detect_r) {
        alien_state = 1;                /* detectou: se revela! */
        hunt_timer = 150;
        sfx_start(4);
        set_msg("ELE VIU VOCE!");
    }
    if (alien_state == 1) {
        if (dist < detect_r + 16)
            hunt_timer = 150;
        else if (--hunt_timer <= 0) {
            alien_state = 0;            /* perdeu o rastro: some */
            set_msg("ELE SUMIU...");
        }
    }
    if (reveal_timer > 0)
        reveal_timer--;

    speed = alien_state == 1 ? 2 : 1;
    if (phase >= 4 && alien_state == 1 && (frame_no & 3) == 0)
        speed = 3;
    for (s = 0; s < speed; s++) {
        int dx = 0, dy = 0;
        if (alien_state == 1) {         /* caca: eixo maior primeiro */
            int ddx = hero_x - alien_x, ddy = hero_y - alien_y;
            int adx = ddx < 0 ? -ddx : ddx;
            int ady = ddy < 0 ? -ddy : ddy;
            if (adx >= ady && ddx != 0)
                dx = ddx > 0 ? 1 : -1;
            else if (ddy != 0)
                dy = ddy > 0 ? 1 : -1;
            if (!alien_step(dx, dy)) {
                if (dx != 0 && ddy != 0)
                    moved = alien_step(0, ddy > 0 ? 1 : -1);
                else if (dy != 0 && ddx != 0)
                    moved = alien_step(ddx > 0 ? 1 : -1, 0);
                if (!moved)
                    moved = alien_step(-dy, dx) ||
                            alien_step(dy, -dx);
            } else
                moved = 1;
        } else {                        /* ronda invisivel */
            if ((frame_no & 1) == 0)
                break;                  /* ronda devagar */
            if (alien_step(alien_dir_x, alien_dir_y)) {
                moved = 1;
            } else {
                int r = rnd() & 3;
                alien_dir_x = r == 0 ? 1 : r == 1 ? -1 : 0;
                alien_dir_y = r == 2 ? 1 : r == 3 ? -1 : 0;
                moved = alien_step(alien_dir_x, alien_dir_y);
            }
            if ((rnd() & 63) == 0) {   /* muda de rumo as vezes */
                int r = rnd() & 3;
                alien_dir_x = r == 0 ? 1 : r == 1 ? -1 : 0;
                alien_dir_y = r == 2 ? 1 : r == 3 ? -1 : 0;
            }
        }
    }
    if (moved)
        alien_stuck = 0;
    else if (++alien_stuck > 240) {     /* preso: usa os dutos */
        alien_stuck = 0;
        if (alien_state == 0)
            alien_relocate();
    }
}

/* devolve: 0 normal, 1 morreu, 2 fase completa */
static int update_hero(int input, int fire_edge)
{
    int dx = 0, dy = 0, i;
    if (input & MOVE_LEFT) dx = -2;
    if (input & MOVE_RIGHT) dx = 2;
    if (input & MOVE_UP) dy = -2;
    if (input & MOVE_DOWN) dy = 2;
    hero_moving = dx != 0 || dy != 0;
    if (dx != 0 && !box_blocked(hero_x + dx, hero_y))
        hero_x += dx;
    else if (dx != 0 && !box_blocked(hero_x + dx / 2, hero_y))
        hero_x += dx / 2;
    if (dy != 0 && !box_blocked(hero_x, hero_y + dy))
        hero_y += dy;
    else if (dy != 0 && !box_blocked(hero_x, hero_y + dy / 2))
        hero_y += dy / 2;

    /* pulso do sensor: revela o alienigena no raio, gasta bateria */
    if (fire_edge) {
        if (battery >= 25) {
            battery -= 25;
            sensor_pings++;
            sfx_start(2);
            if (alien_dist() < 72) {
                reveal_timer = 45;
                set_msg("CONTATO NO SENSOR!");
            } else
                set_msg("SEM CONTATO");
        } else {
            sfx_start(5);
            set_msg("BATERIA FRACA");
        }
    }

    /* coleta de itens */
    for (i = 0; i < items_needed; i++) {
        int ix, iy;
        if (item_taken[i])
            continue;
        ix = item_spot[map_no][i][0] * TILE;
        iy = item_spot[map_no][i][1] * TILE;
        if (hero_x + 6 > ix && hero_x < ix + 6 &&
            hero_y + 6 > iy && hero_y < iy + 6) {
            item_taken[i] = 1;
            items_found++;
            score += 200;
            sfx_start(2);
            draw_tile(item_spot[map_no][i][0],
                      item_spot[map_no][i][1]);
            draw_items();
            if (items_found >= items_needed) {
                set_msg("ESCOTILHA ABERTA!");
                draw_tile(exit_x >> 3, exit_y >> 3);
            } else
                set_msg("ITEM COLETADO");
        }
    }

    /* escotilha */
    if (items_found >= items_needed &&
        hero_x + 4 > exit_x && hero_x + 4 < exit_x + 8 &&
        hero_y + 4 > exit_y && hero_y + 4 < exit_y + 8)
        return 2;

    /* o alienigena pegou o tripulante */
    if (alien_dist() < 7)
        return 1;
    return 0;
}

static void death_animation(void)
{
    int i;
    reveal_timer = 60;                  /* ele se mostra no ataque */
    sfx_start(4);
    for (i = 0; i < 45; i++) {
        erase_entities();
        if ((i & 3) == 0)
            alien_step(hero_x > alien_x ? 1 : -1,
                       hero_y > alien_y ? 1 : -1);
        draw_entities();
        sfx_tick(1);
        frame_wait();
        frame_no++;
    }
    sound_off();
}

/* joga uma partida; devolve 1 se saiu vivo de alguma fase */
static int play_game(void)
{
    int prev_input = 0xFFFF;
    unsigned int last_ticks = ticks;
    unsigned int sec_ticks = ticks;

    score = 0;
    lives = 3;
    phase = 1;
    sensor_pings = 0;
    deaths_count = 0;
    rng_state = (unsigned int)(ticks + 12345U);
    setup_phase();
    draw_scene();
    draw_entities();

    while (lives > 0) {
        int input, dt, step, result = 0;
        unsigned int now = ticks;
        dt = (int)((now - last_ticks) / 12U);
        last_ticks = now;
        if (dt < 1) dt = 1;
        if (dt > 3) dt = 3;
        frame_no++;

        if (phase != drawn_phase) {     /* poke/transicao externa */
            setup_phase();
            draw_scene();
        }
        input = read_input();
        erase_entities();
        for (step = 0; step < dt && result == 0; step++) {
            int fire_edge = step == 0 &&
                ((input & MOVE_FIRE) && !(prev_input & MOVE_FIRE));
            result = update_hero(input, fire_edge);
            if (result == 0)
                update_alien();
            if (result == 0 && alien_dist() < 7)
                result = 1;
        }
        prev_input = input;

        if (now - sec_ticks >= 368U) {  /* oxigenio + recarga */
            sec_ticks += 368U;
            if (--time_sec <= 0)
                result = 1;
            if (battery < 100)
                battery += 4;
            if (battery > 100)
                battery = 100;
        }
        /* bip do sensor: mais rapido quanto mais perto ele esta */
        if (result == 0 && --beep_timer <= 0) {
            int d = alien_dist();
            beep_timer = d > 96 ? 90 : d > 64 ? 45 : d > 40 ? 24 :
                         d > 24 ? 12 : 6;
            if (d <= 96)
                sfx_start(1);
        }
        if (msg_timer > 0 && --msg_timer == 0)
            hud_batt = -1;              /* limpa a mensagem */

        if (result == 2) {              /* fase completa */
            score += 1000 + (unsigned int)time_sec * 2;
            sfx_start(7);
            draw_entities();
            draw_hud(0);
            {
                int i;
                for (i = 0; i < 50; i++) {
                    sfx_tick(1);
                    frame_wait();
                    frame_no++;
                }
            }
            sound_off();
            phase++;
            setup_phase();
            draw_scene();
            draw_entities();
            prev_input = 0xFFFF;
            last_ticks = ticks;
            sec_ticks = ticks;
            continue;
        }
        if (result == 1) {              /* morreu */
            lives--;
            deaths_count++;
            draw_hud(0);
            death_animation();
            if (lives <= 0)
                return phase > 1;
            hero_x = start_x;
            hero_y = start_y;
            alien_state = 0;
            reveal_timer = 0;
            hunt_timer = 0;
            if (time_sec < 60)
                time_sec = 60;
            alien_relocate();           /* ele some pelos dutos */
            erase_entities();
            draw_scene();
            draw_entities();
            set_msg("FUJA DELE!");
            prev_input = 0xFFFF;
            last_ticks = ticks;
            sec_ticks = ticks;
            continue;
        }
        draw_entities();
        draw_hud(0);
        sfx_tick(dt);
        frame_wait();
    }
    return 0;
}

/* ---------------- titulo e fim de jogo -------------------------- */
static void draw_title(void)
{
    phase = 1;
    score = 0; lives = 3;
    setup_phase();
    rect_fast(0, 0, 128, HUD_H, COL_BLUE);
    rect_fast(0, 176, 128, 16, COL_BLUE);
    draw_scene_hud(0);
    rect_fast(14, 34, 100, 62, COL_GREEN);
    rect_fast(16, 36, 96, 58, COL_BLUE);
    draw_text_c(42, "NOSTROMO", COL_YELLOW, 2);
    draw_text_c(58, "MC-1000", COL_YELLOW, 1);
    draw_text_c(76, "ELE E INVISIVEL", COL_RED, 1);
    draw_text_c(84, "PARADO E FURTIVO", COL_GREEN, 1);
    rect_fast(8, 132, 112, 40, COL_BLUE);
    draw_text_c(136, "O P Q A ANDA", COL_GREEN, 1);
    draw_text_c(144, "M PULSO DO SENSOR", COL_GREEN, 1);
    draw_text_c(154, "MARCELO COELHO SILVA", COL_YELLOW, 1);
    draw_text_c(162, "OAB-ES 28266", COL_YELLOW, 1);
    if (hi_score > 0) {
        draw_text(36, 184, "RECORDE", COL_GREEN, 1);
        draw_num(68, 184, hi_score, 5, COL_YELLOW);
    }
    hero_x = 24; hero_y = 104;
    alien_x = 96; alien_y = 104;
    reveal_timer = 9999;
    alien_state = 1;
    draw_entities();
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
        if ((frame_no & 15) == 0) {
            rect_fast(8, 182, 112, 7, COL_BLUE);
            if ((frame_no >> 4) & 1)
                draw_text_c(183, "M TECLADO - FOGO JOYSTICK",
                            COL_YELLOW, 1);
            else if (hi_score > 0) {
                draw_text(36, 184, "RECORDE", COL_GREEN, 1);
                draw_num(68, 184, hi_score, 5, COL_YELLOW);
            }
        }
    }
}

static void game_over_screen(int escaped)
{
    int input, prev = 0xFFFF;
    rect_fast(14, 52, 100, 84, COL_GREEN);
    rect_fast(16, 54, 96, 80, COL_BLUE);
    draw_text_c(64, "FIM DE JOGO", COL_RED, 2);
    draw_text_c(62, "FIM DE JOGO", COL_YELLOW, 2);
    draw_text(30, 86, "PONTOS", COL_GREEN, 1);
    draw_num(58, 86, score, 5, COL_YELLOW);
    draw_text(30, 96, "FASE", COL_GREEN, 1);
    draw_num(58, 96, phase, 2, COL_YELLOW);
    draw_text(30, 106, "RECORDE", COL_GREEN, 1);
    draw_num(62, 106, hi_score, 5, COL_YELLOW);
    if (escaped)
        draw_text_c(116, "VOCE ESCAPOU ANTES", COL_GREEN, 1);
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
    int escaped;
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
        escaped = play_game();
        if (score > hi_score)
            hi_score = score;
        mirror_score();
        game_over_screen(escaped);
    }
    return 0;
}
