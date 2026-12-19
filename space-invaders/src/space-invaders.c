/*
 * SPACE INVADERS MC-1000 - conversao para o CCE MC-1000
 * -----------------------------------------------------
 * Sequencia 03 do conjunto "Jogos PC 6001 - MC 1000": recriacao
 * ORIGINAL, escrita do zero em C (z88dk, alvo +mc1000), a partir
 * de descricoes publicas do Space Invaders da Compac para o NEC
 * PC-6001 (Mode 1, fita covermount da revista I/O, 1982), um
 * clone do classico canhao contra a formacao de invasores.
 * Nenhuma ROM, codigo, desenho ou som do original foi copiado:
 * sprites, sons e regras de detalhe sao novos, feitos para o
 * hardware do MC-1000.
 * Credito: Preparado pelo Dr. Marcelo Coelho Silva, advogado OAB-ES 28266.
 *
 * Identidade propria dentro do conjunto (para nao confundir com
 * o Shooting Invaders, da Pony Canyon, outro clone do mesmo
 * classico): formacao larga de 5 fileiras x 8 colunas (40
 * invasores) com tres especies pontuando 30/20/10, marcha em
 * passos de 2 px cujo intervalo encurta conforme a formacao
 * encolhe (o ritmo acelera com as baixas, com baixo de 4 notas
 * a cada passo), 4 escudos amarelos erodiveis celula a celula,
 * nave-mae vermelha misteriosa cruzando o topo (50 a 300
 * pontos), um unico tiro do canhao por vez, bombas em zigue-
 * zague, vida extra aos 1500 pontos e ondas que comecam cada
 * vez mais baixas.
 *
 * Motor reaproveitado dos portes anteriores (Freeway/H.E.R.O./
 * Pitfall! MC-1000, provados no MAME4droid do Marcelo):
 *  - Modo de jogo do MC-1000: fita principal -subtype=gaming
 *    (TLOAD, origem 0x0100, entrada 0x0200), pagina de variaveis
 *    0x0100-0x01FF reinicializada na partida, placar espelhado em
 *    MC_SCOREA/MC_SCOREB e IRQ da ROM NAO encadeada.
 *  - MC6847 em CG6: 128x192, 4 cores, VRAM em 0x8000, porta
 *    0x80 = 0x98 (CSS=0: verde/amarelo/azul/vermelho). CSS=0 e o
 *    certo aqui: o PC-6001 em Mode 1 e colorido, e a cena pede
 *    fileiras vermelha/amarela/verde, escudos amarelos, canhao
 *    verde e nave-mae vermelha sobre o azul do espaco (o CG6 nao
 *    tem preto). O CSS=1 (buff/ciano/magenta/laranja) tiraria o
 *    verde e o vermelho, as cores-assinatura da formacao.
 *  - Desenho incremental: cena desenhada uma vez por onda; a
 *    formacao so e apagada/redesenhada no passo da marcha e as
 *    entidades moveis sao apagadas pela propria caixa e
 *    redesenhadas - nada de apagar a tela toda a cada quadro.
 *  - AY-3-8910 direto, reg7 reescrito a cada varredura da matriz.
 *  - Joystick 1 em paralelo a linha Y1 (sobe=I, desce=Q,
 *    esquerda=Y, direita=1, fogo=9). Quem comeca escolhe o modo:
 *    fogo = joystick; M/espaco = teclado (O/P lados, M/espaco
 *    atira). Sem isso Q geraria sobe+desce e cancelaria.
 *  - IRQ propria de 368 Hz so contando ticks; movimento
 *    compensado por dt (passos por quadro).
 *
 * Controles: esquerda/direita move o canhao; fogo atira.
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

#define HUD_H       12
#define MOTHER_Y    14
#define COLS        8
#define ROWS        5
#define INV_DX      12
#define INV_DY      11
#define INV_W       10
#define INV_H       8
#define FORM_TOP    28
#define SHIELD_Y    138
#define SH_W        16
#define SH_H        11
#define CANNON_Y    166
#define CANNON_W    12
#define GROUND_Y    178
#define MAX_BOMBS   4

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
    {'J', {3,1,1,5,2}}, {'K', {5,5,6,5,5}}, {'L', {4,4,4,4,7}},
    {'M', {5,7,7,5,5}}, {'N', {5,7,7,7,5}}, {'O', {2,5,5,5,2}},
    {'P', {6,5,6,4,4}}, {'Q', {2,5,5,6,3}}, {'R', {6,5,6,5,5}},
    {'S', {3,4,2,1,6}}, {'T', {7,2,2,2,2}}, {'U', {5,5,5,5,7}},
    {'V', {5,5,5,5,2}}, {'W', {5,5,7,7,5}}, {'X', {5,5,2,5,5}},
    {'Y', {5,5,2,2,2}}, {'Z', {7,1,2,4,7}},
    {'-', {0,0,7,0,0}}, {'!', {2,2,2,0,2}}, {':', {0,2,0,2,0}},
    {'=', {0,7,0,7,0}}, {'/', {1,1,2,4,4}},
    {0, {0,0,0,0,0}}
};

static void draw_text(int x, int y, const char *s, unsigned char c,
                      int scale)
{
    int r, col, adv = 4 * scale;
    const struct glyph *g;
    for (; *s; s++) {
        /* fonte ordenada: espaco, 0-9, A-Z, extras */
        if (*s >= '0' && *s <= '9')
            g = &font[1 + *s - '0'];
        else if (*s >= 'A' && *s <= 'Z')
            g = &font[11 + *s - 'A'];
        else {
            g = font;
            while (g->ch && g->ch != *s) g++;
        }
        for (r = 0; r < 5; r++) {
            int cx = x;
            for (col = 0; col < 3; col++, cx += scale)
                if (g->rows[r] & (4 >> col)) {
                    if (scale == 1)
                        plot(cx, y + r, c);
                    else
                        rect_fast(cx, y + r * scale, scale, scale, c);
                }
        }
        x += adv;
    }
}

static int text_w(const char *s, int scale)
{
    return (int)strlen(s) * 4 * scale - scale;
}

static void draw_text_c(int y, const char *s, unsigned char c,
                        int scale)
{
    draw_text((128 - text_w(s, scale)) / 2, y, s, c, scale);
}

static void draw_num(int x, int y, unsigned int value, int digits,
                     unsigned char c)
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

/* ---------------- sprites originais (mascara + dados) ----------
 * Tres especies em dois quadros de marcha (pernas abertas/
 * fechadas): lula vermelha (30), caranguejo amarelo (20) e
 * polvo verde (10); canhao verde, nave-mae vermelha com janelas
 * amarelas e explosao. Desenhos novos, sem copiar arte alguma. */
static const unsigned char spr_squid1[] = { 0x00,0x00,0xF0,0xF0,0x00,0x00,0x03,0x03,0xFC,0xFC,0x00,0x00,0x0F,0x0F,0xFF,0xFF,0x00,0x00,0x3F,0x3F,0x0F,0x0F,0xC0,0xC0,0xFF,0xFF,0xFF,0xFF,0xF0,0xF0,0xCF,0xCF,0xFF,0xFF,0x30,0x30,0xCC,0xCC,0x03,0x03,0x30,0x30,0x03,0x03,0x0C,0x0C,0x00,0x00 }; /* 10x8 wb=3 */
static const unsigned char spr_squid2[] = { 0x00,0x00,0xF0,0xF0,0x00,0x00,0x03,0x03,0xFC,0xFC,0x00,0x00,0x0F,0x0F,0xFF,0xFF,0x00,0x00,0x3F,0x3F,0x0F,0x0F,0xC0,0xC0,0xFF,0xFF,0xFF,0xFF,0xF0,0xF0,0x3F,0x3F,0xFF,0xFF,0xC0,0xC0,0x0C,0x0C,0xF3,0xF3,0x00,0x00,0x30,0x30,0x00,0x00,0xC0,0xC0 }; /* 10x8 wb=3 */
static const unsigned char spr_crab1[] = { 0xC0,0x40,0x00,0x00,0x30,0x10,0x30,0x10,0x00,0x00,0xC0,0x40,0x3F,0x15,0xFF,0x55,0xC0,0x40,0xF3,0x51,0xFC,0x54,0xF0,0x50,0xFF,0x55,0xFF,0x55,0xF0,0x50,0x3F,0x15,0xFF,0x55,0xC0,0x40,0xCC,0x44,0x03,0x01,0x30,0x10,0x0C,0x04,0x03,0x01,0x00,0x00 }; /* 10x8 wb=3 */
static const unsigned char spr_crab2[] = { 0xC0,0x40,0x00,0x00,0x30,0x10,0xCC,0x44,0x03,0x01,0x30,0x10,0x3F,0x15,0xFF,0x55,0xC0,0x40,0xF3,0x51,0xFC,0x54,0xF0,0x50,0xFF,0x55,0xFF,0x55,0xF0,0x50,0xFF,0x55,0xFF,0x55,0xF0,0x50,0x30,0x10,0x00,0x00,0xC0,0x40,0xC0,0x40,0x00,0x00,0x30,0x10 }; /* 10x8 wb=3 */
static const unsigned char spr_octo1[] = { 0x03,0x00,0xFC,0x00,0x00,0x00,0x3F,0x00,0xFF,0x00,0xC0,0x00,0xFF,0x00,0xFF,0x00,0xF0,0x00,0xFC,0x00,0xF3,0x00,0xF0,0x00,0xFF,0x00,0xFF,0x00,0xF0,0x00,0x0F,0x00,0x0F,0x00,0x00,0x00,0x3C,0x00,0xF3,0x00,0xC0,0x00,0xF0,0x00,0x00,0x00,0xF0,0x00 }; /* 10x8 wb=3 */
static const unsigned char spr_octo2[] = { 0x03,0x00,0xFC,0x00,0x00,0x00,0x3F,0x00,0xFF,0x00,0xC0,0x00,0xFF,0x00,0xFF,0x00,0xF0,0x00,0xFC,0x00,0xF3,0x00,0xF0,0x00,0xFF,0x00,0xFF,0x00,0xF0,0x00,0x3C,0x00,0x03,0x00,0xC0,0x00,0xF0,0x00,0x00,0x00,0xF0,0x00,0x30,0x00,0x00,0x00,0xC0,0x00 }; /* 10x8 wb=3 */
static const unsigned char spr_cannon[] = { 0x00,0x00,0x3C,0x14,0x00,0x00,0x00,0x00,0x3C,0x14,0x00,0x00,0x00,0x00,0xFF,0x00,0x00,0x00,0x00,0x00,0xFF,0x00,0x00,0x00,0x3F,0x00,0xFF,0x00,0xFC,0x00,0xFF,0x00,0xFF,0x00,0xFF,0x00,0xFF,0x00,0xFF,0x00,0xFF,0x00,0xFF,0x00,0xFF,0x00,0xFF,0x00 }; /* 12x8 wb=3 */
static const unsigned char spr_mother[] = { 0x00,0x00,0x3F,0x3F,0xFC,0xFC,0x00,0x00,0x03,0x03,0xFF,0xFF,0xFF,0xFF,0xC0,0xC0,0x3F,0x3F,0xFF,0xFF,0xFF,0xFF,0xFC,0xFC,0xFF,0xF7,0xFF,0xDF,0xFF,0x7D,0xFF,0xF7,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0x3F,0x3F,0x0F,0x0F,0xF0,0xF0,0xFC,0xFC,0x03,0x03,0x00,0x00,0x00,0x00,0xC0,0xC0 }; /* 16x7 wb=4 */
static const unsigned char spr_boom[] = { 0xC3,0x41,0x00,0x00,0xC3,0x41,0x30,0x10,0xC3,0x41,0x0C,0x04,0x0C,0x04,0xFF,0xFF,0x30,0x10,0x03,0x03,0xFF,0xFF,0xC0,0xC0,0xF3,0x53,0xFF,0xD7,0xCF,0xC5,0x03,0x03,0xFF,0xFF,0xC0,0xC0,0x0C,0x04,0xFF,0xFF,0x30,0x10,0x30,0x10,0xC3,0x41,0x0C,0x04 }; /* 12x8 wb=3 */

static const unsigned char *inv_spr[3][2] = {
    { spr_squid1, spr_squid2 },
    { spr_crab1,  spr_crab2 },
    { spr_octo1,  spr_octo2 }
};
/* Invasores pre-deslocados para a marcha: form_x e sempre par
 * (comeca em 10, passo de 2) e as colunas distam 12, logo x%4
 * so pode ser 0 ou 2. Cada sprite ja vem como os 3 bytes de
 * VRAM por linha (12 px com o fundo azul incluido), gravados
 * direto na VRAM em assembly - redesenhar os 40 invasores com
 * o blit generico demorava a ponto de a formacao piscar
 * fileira a fileira a cada passo. */
static const unsigned char fast_squid1_s0[] = { 0xAA,0xFA,0xAA,0xAB,0xFE,0xAA,0xAF,0xFF,0xAA,0xBF,0xAF,0xEA,0xFF,0xFF,0xFA,0xEF,0xFF,0xBA,0xEE,0xAB,0xBA,0xAB,0xAE,0xAA };
static const unsigned char fast_squid1_s2[] = { 0xAA,0xAF,0xAA,0xAA,0xBF,0xEA,0xAA,0xFF,0xFA,0xAB,0xFA,0xFE,0xAF,0xFF,0xFF,0xAE,0xFF,0xFB,0xAE,0xEA,0xBB,0xAA,0xBA,0xEA };
static const unsigned char fast_squid2_s0[] = { 0xAA,0xFA,0xAA,0xAB,0xFE,0xAA,0xAF,0xFF,0xAA,0xBF,0xAF,0xEA,0xFF,0xFF,0xFA,0xBF,0xFF,0xEA,0xAE,0xFB,0xAA,0xBA,0xAA,0xEA };
static const unsigned char fast_squid2_s2[] = { 0xAA,0xAF,0xAA,0xAA,0xBF,0xEA,0xAA,0xFF,0xFA,0xAB,0xFA,0xFE,0xAF,0xFF,0xFF,0xAB,0xFF,0xFE,0xAA,0xEF,0xBA,0xAB,0xAA,0xAE };
static const unsigned char fast_crab1_s0[] = { 0x6A,0xAA,0x9A,0x9A,0xAA,0x6A,0x95,0x55,0x6A,0x59,0x56,0x5A,0x55,0x55,0x5A,0x95,0x55,0x6A,0x66,0xA9,0x9A,0xA6,0xA9,0xAA };
static const unsigned char fast_crab1_s2[] = { 0xA6,0xAA,0xA9,0xA9,0xAA,0xA6,0xA9,0x55,0x56,0xA5,0x95,0x65,0xA5,0x55,0x55,0xA9,0x55,0x56,0xA6,0x6A,0x99,0xAA,0x6A,0x9A };
static const unsigned char fast_crab2_s0[] = { 0x6A,0xAA,0x9A,0x66,0xA9,0x9A,0x95,0x55,0x6A,0x59,0x56,0x5A,0x55,0x55,0x5A,0x55,0x55,0x5A,0x9A,0xAA,0x6A,0x6A,0xAA,0x9A };
static const unsigned char fast_crab2_s2[] = { 0xA6,0xAA,0xA9,0xA6,0x6A,0x99,0xA9,0x55,0x56,0xA5,0x95,0x65,0xA5,0x55,0x55,0xA5,0x55,0x55,0xA9,0xAA,0xA6,0xA6,0xAA,0xA9 };
static const unsigned char fast_octo1_s0[] = { 0xA8,0x02,0xAA,0x80,0x00,0x2A,0x00,0x00,0x0A,0x02,0x08,0x0A,0x00,0x00,0x0A,0xA0,0xA0,0xAA,0x82,0x08,0x2A,0x0A,0xAA,0x0A };
static const unsigned char fast_octo1_s2[] = { 0xAA,0x80,0x2A,0xA8,0x00,0x02,0xA0,0x00,0x00,0xA0,0x20,0x80,0xA0,0x00,0x00,0xAA,0x0A,0x0A,0xA8,0x20,0x82,0xA0,0xAA,0xA0 };
static const unsigned char fast_octo2_s0[] = { 0xA8,0x02,0xAA,0x80,0x00,0x2A,0x00,0x00,0x0A,0x02,0x08,0x0A,0x00,0x00,0x0A,0x82,0xA8,0x2A,0x0A,0xAA,0x0A,0x8A,0xAA,0x2A };
static const unsigned char fast_octo2_s2[] = { 0xAA,0x80,0x2A,0xA8,0x00,0x02,0xA0,0x00,0x00,0xA0,0x20,0x80,0xA0,0x00,0x00,0xA8,0x2A,0x82,0xA0,0xAA,0xA0,0xA8,0xAA,0xA2 };
static const unsigned char *inv_fast[3][2][2] = {
    { { fast_squid1_s0, fast_squid1_s2 },
      { fast_squid2_s0, fast_squid2_s2 } },
    { { fast_crab1_s0, fast_crab1_s2 },
      { fast_crab2_s0, fast_crab2_s2 } },
    { { fast_octo1_s0, fast_octo1_s2 },
      { fast_octo2_s0, fast_octo2_s2 } }
};

static void draw_invader(int x, int y, const unsigned char *spr);
#asm
_draw_invader:
    push ix
    ld ix,0
    add ix,sp
    ld l,(ix+4)         ; spr
    ld h,(ix+5)
    ld e,(ix+6)         ; y
    ld d,0
    ex de,hl
    add hl,hl
    add hl,hl
    add hl,hl
    add hl,hl
    add hl,hl
    ld bc,$8000
    add hl,bc
    ld a,(ix+8)         ; x (par)
    srl a
    srl a
    ld c,a
    ld b,0
    add hl,bc
    pop ix
    ld b,8
di_row:
    ld a,(de)
    ld (hl),a
    inc de
    inc hl
    ld a,(de)
    ld (hl),a
    inc de
    inc hl
    ld a,(de)
    ld (hl),a
    inc de
    ld a,l
    add a,30
    ld l,a
    jr nc,di_next
    inc h
di_next:
    djnz di_row
    ret
#endasm

static const unsigned char row_kind[ROWS] = { 0, 1, 1, 2, 2 };
static const unsigned char row_points[ROWS] = { 30, 20, 20, 10, 10 };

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

/* ---------------- entrada: matriz direta pelo AY ----------------
 * Y1 (0xFD): A=01 I/joy-sobe=02 Q/joy-desce=04 Y/joy-esq=08
 *            1/joy-dir=10 9/fogo=20
 * Y0 (0xFE): P=04   Y5 (0xDF): M=02   Y7 (0x7F): O=02
 * Y4 (0xEF): espaco=08 */
#define AY_MIXER 0x5A
/* Mixer 0x5A: IOA saida (bit6=1), IOB entrada (bit7=0), tons A
 * (efeitos) e B (baixo da marcha) ligados, tom C desligado,
 * ruido so no C (explosoes). A varredura da matriz reescreve
 * este mesmo valor no reg7 a cada leitura. */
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
    /* o passo da marcha redesenha 40 invasores e estoura o
     * orcamento do quadro: o atraso e compensado com passos
     * extras de logica (dt) em vez de descartado, para o ritmo
     * do jogo nao depender do custo de desenho */
    if ((int)(ticks - next_frame) > 72)
        next_frame = ticks - 72;
    while ((int)(ticks - next_frame) < 0) {
        if (++guard > 20000U) {
            next_frame = ticks;
            break;
        }
    }
}

/* ---------------- som (AY-3-8910) ----------------
 * Canal A: efeitos. Canal B: baixo de 4 notas da marcha, um
 * toque por passo (o ritmo acelera com as baixas). Ruido no
 * canal C: explosoes. */
static int sfx_frames;
static int sfx_kind; /*1 tiro 2 invasor 3 canhao 4 nave-mae
                        5 vida extra 6 onda limpa*/
static int march_snd_frames;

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
    march_snd_frames = 0;
}

static void sound_off(void)
{
    ay_tone(0, 0, 0);
    ay_tone(1, 0, 0);
    ay_noise(16, 0);
    sfx_frames = 0;
    march_snd_frames = 0;
}

static void sfx_start(int kind)
{
    sfx_kind = kind;
    sfx_frames = (kind == 1) ? 8 : (kind == 2) ? 12 :
                 (kind == 3) ? 36 : (kind == 4) ? 16 :
                 (kind == 5) ? 40 : 48;
}

static const int march_notes[4] = { 760, 700, 640, 580 };

static void march_note(int step)
{
    ay_tone(1, march_notes[step & 3], 11);
    march_snd_frames = 5;
}

static void sfx_tick(int dt)
{
    if (march_snd_frames > 0) {
        march_snd_frames -= dt;
        if (march_snd_frames <= 0)
            ay_tone(1, 0, 0);
    }
    if (sfx_frames <= 0)
        return;
    sfx_frames -= dt;
    if (sfx_frames <= 0) {
        ay_tone(0, 0, 0);
        ay_noise(16, 0);
    } else if (sfx_kind == 1) {
        ay_tone(0, 70 + (8 - sfx_frames) * 22, 10);    /* tiro */
    } else if (sfx_kind == 2) {
        ay_noise(10, 11);                              /* invasor */
        ay_tone(0, 320 - sfx_frames * 14, 9);
    } else if (sfx_kind == 3) {
        ay_noise(20, 13);                              /* canhao */
        ay_tone(0, 120 + (36 - sfx_frames) * 12, 10);
    } else if (sfx_kind == 4) {
        ay_tone(0, (sfx_frames & 4) ? 180 : 260, 10);  /* nave-mae */
    } else if (sfx_kind == 5) {
        ay_tone(0, 240 - ((40 - sfx_frames) / 10) * 45, 11);
    } else {
        ay_tone(0, 260 - ((48 - sfx_frames) / 12) * 50, 11);
    }
}

/* ---------------- estado exposto (smoke test le pelo .map) ------- */
unsigned int score;
unsigned int hi_score;
int lives;
int wave;
int cannon_x;
int form_x, form_y;
int invaders_alive;
int kills;
int shots_fired;
int bombs_dropped;
int shield_hits;
int march_steps;
int shot_active, shot_x, shot_y;
int bomb_active[MAX_BOMBS], bomb_x[MAX_BOMBS], bomb_y[MAX_BOMBS];
int mothership_active, mothership_x, mothership_timer;
int game_state;                 /* 0 titulo 1 jogando 2 fim */

static unsigned char alive[ROWS][COLS];
static int form_dir;
static int anim_frame;
static int march_timer;
static int form_dirty;
static int bomb_timer;
static int mother_dir;
static int mother_snd_timer;
static int boom_x, boom_y, boom_timer;
static int extra_life_given;
static int frame_no;
static unsigned int rng_state;

static unsigned int rng_next(void)
{
    rng_state ^= rng_state << 7;
    rng_state ^= rng_state >> 9;
    rng_state ^= rng_state << 8;
    return rng_state;
}

/* ---------------- escudos erodiveis ----------------
 * 4 escudos de 16x11 celulas (1 bit por celula, bit 15 = coluna
 * da esquerda), com o arco classico embaixo. Tiro e bomba
 * arrancam um pedaco de 5x4 celulas ao acertar. */
static const unsigned int shield_shape[SH_H] = {
    0x0FF0, 0x3FFC, 0x7FFE, 0xFFFF, 0xFFFF, 0xFFFF,
    0xFFFF, 0xF83F, 0xF00F, 0xF00F, 0xF00F
};
static unsigned int shield[4][SH_H];
static const unsigned char shield_x[4] = { 10, 40, 70, 100 };

static void shields_reset(void)
{
    int i, r;
    for (i = 0; i < 4; i++)
        for (r = 0; r < SH_H; r++)
            shield[i][r] = shield_shape[r];
}

static void draw_shield(int i)
{
    int r, c, run;
    rect_fast(shield_x[i], SHIELD_Y, SH_W, SH_H, COL_BLUE);
    for (r = 0; r < SH_H; r++) {
        run = -1;
        for (c = 0; c <= SH_W; c++) {
            int on = c < SH_W &&
                     (shield[i][r] & (0x8000U >> c)) != 0;
            if (on && run < 0)
                run = c;
            if (!on && run >= 0) {
                rect_fast(shield_x[i] + run, SHIELD_Y + r,
                          c - run, 1, COL_YELLOW);
                run = -1;
            }
        }
    }
}

static void draw_shields(void)
{
    int i;
    for (i = 0; i < 4; i++)
        draw_shield(i);
}

/* apaga uma caixa com o fundo; se ela cruza a faixa dos escudos,
 * repinta os escudos atingidos (o tiro/bomba pode ter passado
 * pelo arco sem acertar celula nenhuma) */
static void erase_box(int x, int y, int w, int h)
{
    int i;
    rect_fast(x, y, w, h, COL_BLUE);
    if (y + h > SHIELD_Y && y < SHIELD_Y + SH_H)
        for (i = 0; i < 4; i++)
            if (x + w > shield_x[i] && x < shield_x[i] + SH_W)
                draw_shield(i);
}

/* ponto (px,py) acertou celula de escudo? erode e devolve 1 */
static int shield_hit_at(int px, int py)
{
    int i, c, r, dc, dr;
    if (py < SHIELD_Y || py >= SHIELD_Y + SH_H)
        return 0;
    for (i = 0; i < 4; i++) {
        if (px < shield_x[i] || px >= shield_x[i] + SH_W)
            continue;
        c = px - shield_x[i];
        r = py - SHIELD_Y;
        if (!(shield[i][r] & (0x8000U >> c)))
            return 0;
        for (dr = -1; dr <= 2; dr++)
            for (dc = -2; dc <= 2; dc++) {
                int cc = c + dc, rr = r + dr;
                if (cc >= 0 && cc < SH_W && rr >= 0 && rr < SH_H)
                    shield[i][rr] &= ~(0x8000U >> cc);
            }
        shield_hits++;
        draw_shield(i);
        return 1;
    }
    return 0;
}

/* ---------------- desenho incremental ---------------- */

static void mirror_score(void)
{
    *(volatile unsigned char *)0x0123 =
        (unsigned char)(score / 10 > 255 ? 255 : score / 10);
    *(volatile unsigned char *)0x0124 =
        (unsigned char)(hi_score / 10 > 255 ? 255 : hi_score / 10);
}

static int hud_score, hud_lives, hud_wave;

static void draw_hud(int force)
{
    int i;
    if (force) {
        rect_fast(0, 0, 128, HUD_H, COL_BLUE);
        rect_fast(0, HUD_H - 1, 128, 1, COL_GREEN);
        draw_text(2, 2, "PONTOS", COL_GREEN, 1);
        draw_text(52, 2, "RECORDE", COL_GREEN, 1);
        draw_text(100, 2, "ONDA", COL_GREEN, 1);
        hud_score = hud_lives = hud_wave = -1;
    }
    if ((int)score != hud_score) {
        hud_score = (int)score;
        rect_fast(28, 2, 24, 5, COL_BLUE);
        draw_num(28, 2, score, 5, COL_YELLOW);
        rect_fast(82, 2, 16, 5, COL_BLUE);
        draw_num(82, 2, hi_score > score ? hi_score : score, 4,
                 COL_YELLOW);
        mirror_score();
    }
    if (wave != hud_wave) {
        hud_wave = wave;
        rect_fast(118, 2, 8, 5, COL_BLUE);
        draw_num(118, 2, (unsigned int)wave, 2, COL_YELLOW);
    }
    if (lives != hud_lives) {
        hud_lives = lives;
        rect_fast(2, GROUND_Y + 3, 60, 8, COL_BLUE);
        draw_num(2, GROUND_Y + 4, (unsigned int)(lives > 0 ?
                 lives : 0), 1, COL_YELLOW);
        for (i = 1; i < lives && i < 5; i++)
            blit_sprite(2 + i * 14, GROUND_Y + 3, 3, 8,
                        spr_cannon, 0);
    }
}

static void draw_formation(void)
{
    int r, c;
    for (r = 0; r < ROWS; r++)
        for (c = 0; c < COLS; c++)
            if (alive[r][c]) {
                int ix = form_x + c * INV_DX;
                draw_invader(ix, form_y + r * INV_DY,
                             inv_fast[row_kind[r]][anim_frame]
                                     [(ix & 2) >> 1]);
            }
}

/* apaga a formacao por fileira (5 retangulos): os vao entre os
 * invasores ja sao fundo, e tiro/bomba cruzando a fileira sao
 * redesenhados logo depois pelas entidades */
static void erase_formation(void)
{
    int r;
    for (r = 0; r < ROWS; r++)
        erase_box(form_x, form_y + r * INV_DY,
                  (COLS - 1) * INV_DX + INV_W, INV_H);
}

static int drawn_cannon_x = -1;

static void draw_entities(void)
{
    int i;
    if (cannon_x != drawn_cannon_x) {
        if (drawn_cannon_x >= 0)
            erase_box(drawn_cannon_x, CANNON_Y, CANNON_W, 8);
        blit_sprite(cannon_x, CANNON_Y, 3, 8, spr_cannon, 0);
        drawn_cannon_x = cannon_x;
    }
    if (shot_active)
        rect_fast(shot_x, shot_y, 1, 5, COL_YELLOW);
    for (i = 0; i < MAX_BOMBS; i++)
        if (bomb_active[i]) {
            int zig = (bomb_y[i] >> 2) & 1;
            rect_fast(bomb_x[i] + zig, bomb_y[i], 1, 3, COL_RED);
            rect_fast(bomb_x[i] + 1 - zig, bomb_y[i] + 3, 1, 3,
                      COL_RED);
        }
    if (mothership_active)
        blit_sprite(mothership_x, MOTHER_Y, 4, 7, spr_mother, 0);
}

static void erase_entities(void)
{
    int i;
    if (shot_active)
        erase_box(shot_x, shot_y, 1, 5);
    for (i = 0; i < MAX_BOMBS; i++)
        if (bomb_active[i]) {
            erase_box(bomb_x[i], bomb_y[i], 2, 6);
            if (bomb_y[i] + 6 > CANNON_Y)
                drawn_cannon_x = -1;
        }
    if (mothership_active)
        erase_box(mothership_x, MOTHER_Y, 16, 7);
    if (boom_timer > 0) {
        boom_timer--;
        if (boom_timer == 0)
            erase_box(boom_x, boom_y, 12, 8);
    }
}

static void draw_scene(void)
{
    drawn_cannon_x = -1;
    rect_fast(0, HUD_H, 128, 192 - HUD_H, COL_BLUE);
    rect_fast(0, GROUND_Y, 128, 2, COL_GREEN);
    draw_hud(1);
    draw_shields();
    draw_formation();
    draw_entities();
}

/* ---------------- regras ---------------- */

static void add_score(int pts)
{
    score += (unsigned int)pts;
    if (!extra_life_given && score >= 1500) {
        extra_life_given = 1;
        lives++;
        sfx_start(5);
    }
}

static void setup_wave(void)
{
    int r, c, i, drop;
    for (r = 0; r < ROWS; r++)
        for (c = 0; c < COLS; c++)
            alive[r][c] = 1;
    invaders_alive = ROWS * COLS;
    form_x = 10;
    drop = wave - 1;
    if (drop > 4)
        drop = 4;
    form_y = FORM_TOP + drop * 6;
    form_dir = 1;
    anim_frame = 0;
    march_timer = 20;
    form_dirty = 0;
    bomb_timer = 70;
    shot_active = 0;
    for (i = 0; i < MAX_BOMBS; i++)
        bomb_active[i] = 0;
    mothership_active = 0;
    mothership_timer = 700;
    boom_timer = 0;
    shields_reset();
}

static int march_interval(void)
{
    int iv = 4 + invaders_alive / 3 - (wave - 1);
    if (iv < 3)
        iv = 3;
    return iv;
}

static void march_step(void)
{
    int r, c, min_c = COLS, max_c = -1, next_x;
    for (c = 0; c < COLS; c++)
        for (r = 0; r < ROWS; r++)
            if (alive[r][c]) {
                if (c < min_c) min_c = c;
                if (c > max_c) max_c = c;
            }
    if (max_c < 0)
        return;
    erase_formation();
    next_x = form_x + form_dir * 2;
    if (next_x + min_c * INV_DX < 3 ||
        next_x + max_c * INV_DX + INV_W > 125) {
        form_dir = -form_dir;
        form_y += 5;
    } else {
        form_x = next_x;
    }
    anim_frame ^= 1;
    march_steps++;
    march_note(march_steps);
    form_dirty = 1;
    /* invasores alcancando os escudos os destroem */
    if (form_y + (ROWS - 1) * INV_DY + INV_H >= SHIELD_Y) {
        int i, rr;
        for (i = 0; i < 4; i++)
            for (rr = 0; rr < SH_H; rr++)
                shield[i][rr] = 0;
    }
}

static void drop_bomb(void)
{
    int i, c, r, tries, max_bombs;
    max_bombs = 1 + wave;
    if (max_bombs > MAX_BOMBS)
        max_bombs = MAX_BOMBS;
    for (i = 0; i < max_bombs; i++)
        if (!bomb_active[i])
            break;
    if (i >= max_bombs)
        return;
    for (tries = 0; tries < 8; tries++) {
        c = (int)(rng_next() % COLS);
        for (r = ROWS - 1; r >= 0; r--)
            if (alive[r][c]) {
                bomb_active[i] = 1;
                bomb_x[i] = form_x + c * INV_DX + 4;
                bomb_y[i] = form_y + r * INV_DY + INV_H;
                bombs_dropped++;
                return;
            }
    }
}

/* tiro do canhao contra a formacao; 1 = acertou */
static int shot_hits_invader(void)
{
    int probe;
    for (probe = 0; probe < 2; probe++) {
        int py = shot_y + probe * 4;
        int r = (py - form_y) / INV_DY;
        int c = (shot_x - form_x) / INV_DX;
        if (py < form_y || r < 0 || r >= ROWS ||
            shot_x < form_x || c < 0 || c >= COLS)
            continue;
        if (alive[r][c] &&
            py < form_y + r * INV_DY + INV_H &&
            shot_x < form_x + c * INV_DX + INV_W) {
            alive[r][c] = 0;
            invaders_alive--;
            kills++;
            add_score(row_points[r]);
            erase_box(form_x + c * INV_DX, form_y + r * INV_DY,
                      INV_W, INV_H);
            boom_x = form_x + c * INV_DX - 1;
            boom_y = form_y + r * INV_DY;
            boom_timer = 7;
            blit_sprite(boom_x, boom_y, 3, 8, spr_boom, 0);
            sfx_start(2);
            return 1;
        }
    }
    return 0;
}

static const unsigned char mother_points[4] = { 50, 100, 150, 0 };
/* indice 3 vale 300 (nao cabe num byte) */

/* um passo de jogo; devolve 0 normal, 1 canhao atingido,
 * 2 onda limpa, 3 invasao consumada (fim de jogo) */
static int game_step(int input)
{
    int i;

    /* canhao */
    if (input & MOVE_LEFT)
        cannon_x -= 2;
    if (input & MOVE_RIGHT)
        cannon_x += 2;
    if (cannon_x < 2)
        cannon_x = 2;
    if (cannon_x > 128 - CANNON_W - 2)
        cannon_x = 128 - CANNON_W - 2;
    if ((input & MOVE_FIRE) && !shot_active) {
        shot_active = 1;
        shot_x = cannon_x + 5;
        shot_y = CANNON_Y - 6;
        shots_fired++;
        sfx_start(1);
    }

    /* tiro do canhao */
    if (shot_active) {
        shot_y -= 5;
        if (shot_y < HUD_H + 2) {
            shot_active = 0;
        } else if (mothership_active &&
                   shot_x >= mothership_x &&
                   shot_x < mothership_x + 16 &&
                   shot_y < MOTHER_Y + 7 &&
                   shot_y + 5 > MOTHER_Y) {
            int idx = (shots_fired * 7 + kills) & 3;
            add_score(idx == 3 ? 300 : mother_points[idx]);
            boom_x = mothership_x + 2;
            boom_y = MOTHER_Y;
            boom_timer = 10;
            blit_sprite(boom_x, boom_y, 3, 8, spr_boom, 0);
            mothership_active = 0;
            mothership_timer = 800 + (int)(rng_next() % 500);
            shot_active = 0;
            sfx_start(2);
        } else if (shot_hits_invader()) {
            shot_active = 0;
            if (invaders_alive <= 0)
                return 2;
        } else if (shield_hit_at(shot_x, shot_y) ||
                   shield_hit_at(shot_x, shot_y + 4)) {
            shot_active = 0;
        } else {
            for (i = 0; i < MAX_BOMBS; i++)
                if (bomb_active[i] &&
                    shot_x >= bomb_x[i] && shot_x <= bomb_x[i] + 1 &&
                    shot_y < bomb_y[i] + 6 &&
                    shot_y + 5 > bomb_y[i]) {
                    erase_box(bomb_x[i], bomb_y[i], 2, 6);
                    bomb_active[i] = 0;
                    shot_active = 0;
                    break;
                }
        }
    }

    /* marcha da formacao: acelera com as baixas */
    if (--march_timer <= 0) {
        march_timer = march_interval();
        march_step();
        if (form_y + (ROWS - 1) * INV_DY + INV_H >= CANNON_Y)
            return 3;
    }

    /* bombas dos invasores */
    if (--bomb_timer <= 0) {
        int iv = 46 - wave * 4 - (40 - invaders_alive) / 2;
        if (iv < 16)
            iv = 16;
        bomb_timer = iv;
        drop_bomb();
    }
    for (i = 0; i < MAX_BOMBS; i++) {
        if (!bomb_active[i])
            continue;
        bomb_y[i] += (wave >= 3) ? 3 : 2;
        if (bomb_y[i] + 6 >= GROUND_Y) {
            bomb_active[i] = 0;
        } else if (shield_hit_at(bomb_x[i], bomb_y[i] + 5) ||
                   shield_hit_at(bomb_x[i] + 1, bomb_y[i] + 5)) {
            bomb_active[i] = 0;
        } else if (bomb_y[i] + 6 >= CANNON_Y &&
                   bomb_y[i] < CANNON_Y + 8 &&
                   bomb_x[i] + 1 >= cannon_x &&
                   bomb_x[i] < cannon_x + CANNON_W) {
            bomb_active[i] = 0;
            return 1;
        }
    }

    /* nave-mae misteriosa */
    if (mothership_active) {
        mothership_x += mother_dir;
        if (--mother_snd_timer <= 0) {
            mother_snd_timer = 18;
            sfx_start(4);
        }
        if (mothership_x < 0 || mothership_x > 112) {
            /* apaga a ultima posicao desenhada antes de sair
             * (o blit nao recorta: fora da tela ele vazaria
             * para a linha seguinte da VRAM) */
            erase_box(mothership_x - mother_dir, MOTHER_Y, 16, 7);
            mothership_active = 0;
            mothership_timer = 800 + (int)(rng_next() % 500);
        }
    } else if (--mothership_timer <= 0) {
        mothership_active = 1;
        mother_dir = (rng_next() & 1) ? 1 : -1;
        mothership_x = mother_dir > 0 ? 0 : 112;
        mother_snd_timer = 0;
    }
    return 0;
}

static void banner(const char *line1, const char *line2)
{
    rect_fast(14, 74, 100, 40, COL_GREEN);
    rect_fast(16, 76, 96, 36, COL_BLUE);
    draw_text_c(84, line1, COL_YELLOW, 2);
    if (line2)
        draw_text_c(100, line2, COL_GREEN, 1);
}

static void wait_frames(int n)
{
    int i;
    for (i = 0; i < n; i++) {
        sfx_tick(1);
        frame_wait();
        frame_no++;
    }
}

/* joga uma partida; devolve 1 = invasao consumada, 0 = sem vidas */
static int play_game(void)
{
    unsigned int last_ticks = ticks;

    score = 0;
    lives = 3;
    wave = 1;
    kills = 0;
    shots_fired = 0;
    bombs_dropped = 0;
    shield_hits = 0;
    march_steps = 0;
    extra_life_given = 0;
    cannon_x = 58;
    rng_state = ticks | 1;
    game_state = 1;
    setup_wave();
    draw_scene();

    for (;;) {
        int input, dt, step, result = 0;
        unsigned int now = ticks;
        dt = (int)((now - last_ticks) / 12U);
        last_ticks = now;
        if (dt < 1) dt = 1;
        if (dt > 6) dt = 6;
        frame_no++;

        input = read_input();
        erase_entities();
        for (step = 0; step < dt && result == 0; step++)
            result = game_step(input);

        if (result == 1) {              /* canhao atingido */
            lives--;
            draw_hud(0);
            blit_sprite(cannon_x, CANNON_Y, 3, 8, spr_boom, 0);
            sfx_start(3);
            wait_frames(36);
            sound_off();
            if (lives <= 0) {
                game_state = 2;
                return 0;
            }
            cannon_x = 58;
            shot_active = 0;
            {
                int i;
                for (i = 0; i < MAX_BOMBS; i++)
                    bomb_active[i] = 0;
            }
            draw_scene();
            last_ticks = ticks;
            continue;
        }
        if (result == 2) {              /* onda limpa */
            wave++;
            sfx_start(6);
            draw_entities();
            banner("ONDA", NULL);
            draw_num(76, 84, (unsigned int)wave, 2, COL_YELLOW);
            wait_frames(60);
            sound_off();
            cannon_x = 58;
            setup_wave();
            draw_scene();
            last_ticks = ticks;
            continue;
        }
        if (result == 3) {              /* invasores pousaram */
            if (form_dirty) {
                draw_formation();
                form_dirty = 0;
            }
            draw_entities();
            game_state = 2;
            return 1;
        }
        if (form_dirty) {
            draw_formation();
            form_dirty = 0;
        }
        draw_entities();
        draw_hud(0);
        sfx_tick(dt);
        frame_wait();
    }
}

/* ---------------- titulo e fim de jogo -------------------------- */

static void draw_title_invader(int kind, int x, int y, int frame)
{
    blit_sprite(x, y, 3, INV_H, inv_spr[kind][frame], 0);
}

static void draw_title(void)
{
    int i;
    game_state = 0;
    score = 0;
    lives = 3;
    wave = 1;
    rect_fast(0, 0, 128, 192, COL_BLUE);
    draw_text_c(10, "SPACE", COL_RED, 3);
    draw_text_c(8, "SPACE", COL_YELLOW, 3);
    draw_text_c(28, "INVADERS", COL_RED, 2);
    draw_text_c(26, "INVADERS", COL_GREEN, 2);
    draw_text_c(44, "VERSAO PC-6001 COMPAC", COL_YELLOW, 1);
    /* tabela de pontos com as tres especies e a nave-mae */
    blit_sprite(34, 58, 4, 7, spr_mother, 0);
    draw_text(56, 60, "= ? MISTERIO", COL_RED, 1);
    draw_title_invader(0, 38, 72, 0);
    draw_text(56, 74, "= 30 PONTOS", COL_RED, 1);
    draw_title_invader(1, 38, 86, 0);
    draw_text(56, 88, "= 20 PONTOS", COL_YELLOW, 1);
    draw_title_invader(2, 38, 100, 0);
    draw_text(56, 102, "= 10 PONTOS", COL_GREEN, 1);
    shields_reset();
    for (i = 0; i < 4; i++)
        draw_shield(i);
    blit_sprite(58, CANNON_Y, 3, 8, spr_cannon, 0);
    rect_fast(0, GROUND_Y, 128, 2, COL_GREEN);
    draw_text_c(116, "O P MOVE  M ATIRA", COL_GREEN, 1);
    draw_text_c(124, "VIDA EXTRA AOS 1500", COL_GREEN, 1);
    draw_text_c(184, "MARCELO COELHO SILVA", COL_YELLOW, 1);
    if (hi_score > 0) {
        draw_text(34, 176, "RECORDE", COL_GREEN, 1);
        draw_num(66, 176, hi_score, 5, COL_YELLOW);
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
        if ((frame_no & 15) == 0) {
            int f = (frame_no >> 4) & 1;
            erase_box(38, 72, INV_W, INV_H);
            erase_box(38, 86, INV_W, INV_H);
            erase_box(38, 100, INV_W, INV_H);
            draw_title_invader(0, 38, 72, f);
            draw_title_invader(1, 38, 86, f);
            draw_title_invader(2, 38, 100, f);
            rect_fast(8, 156, 112, 7, COL_BLUE);
            if (f)
                draw_text_c(157, "M TECLADO - FOGO JOYSTICK",
                            COL_YELLOW, 1);
        }
    }
}

static void game_over_screen(int invaded)
{
    int input, prev = 0xFFFF;
    rect_fast(14, 52, 100, 84, COL_GREEN);
    rect_fast(16, 54, 96, 80, COL_BLUE);
    if (invaded) {
        draw_text_c(62, "INVASAO!", COL_RED, 2);
        draw_text_c(60, "INVASAO!", COL_YELLOW, 2);
    } else {
        draw_text_c(62, "FIM DE JOGO", COL_RED, 2);
        draw_text_c(60, "FIM DE JOGO", COL_YELLOW, 2);
    }
    draw_text(30, 84, "PONTOS", COL_GREEN, 1);
    draw_num(58, 84, score, 5, COL_YELLOW);
    draw_text(30, 94, "ONDA", COL_GREEN, 1);
    draw_num(58, 94, (unsigned int)wave, 2, COL_YELLOW);
    draw_text(30, 104, "RECORDE", COL_GREEN, 1);
    draw_num(62, 104, hi_score, 5, COL_YELLOW);
    if (score >= hi_score && score > 0)
        draw_text_c(116, "NOVO RECORDE!", COL_RED, 1);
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
    int invaded;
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
        invaded = play_game();
        if (score > hi_score)
            hi_score = score;
        mirror_score();
        game_over_screen(invaded);
    }
    return 0;
}
