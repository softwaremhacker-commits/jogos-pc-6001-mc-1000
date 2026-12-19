/*
 * POLICE & GANG MC-1000 - conversao homebrew para o CCE MC-1000
 * -------------------------------------------------------------
 * Implementacao ORIGINAL, escrita do zero em C (z88dk, alvo
 * +mc1000), recriando as regras classicas de perseguicao
 * urbana (Police & Gang, ASCII, PC-6001 1983, cartucho AX-7,
 * Mode 1) a partir da descricao do pedido: a viatura persegue
 * a gangue pelas ruas de um quarteirao/labirinto urbano e
 * prende cada integrante encostando nele; a gangue foge da
 * viatura e, no caminho, coleta sacos de dinheiro - se
 * roubarem 4 sacos, escapam com o lucro e a fase recomeca
 * com uma vida a menos. A viatura tambem pode recolher os
 * sacos antes (dinheiro apreendido). Relogio por fase, bonus
 * de tempo e fases seguintes com mais integrantes e mais
 * velocidade. Fogo e a sirene/turbo: enquanto segurado, a
 * viatura anda bem mais rapido, com a luz piscando.
 * Nenhuma ROM foi baixada e nenhum codigo, desenho ou som do
 * original foi copiado: quarteiroes, sprites e sons sao
 * originais, feitos para o hardware do MC-1000.
 * Sequencia 10 do conjunto "Jogos PC 6001 - MC 1000".
 * Preparado pelo Dr. Marcelo Coelho Silva, advogado OAB-ES 28266.
 *
 * Motor no padrao dos portes anteriores (Freeway/H.E.R.O./
 * Pitfall!/Turpin MC-1000):
 *  - Modo de jogo (gaming) do MC-1000: fita principal
 *    -subtype=gaming (TLOAD, origem 0x0100, entrada 0x0200),
 *    pagina de variaveis 0x0100-0x01FF reinicializada na
 *    partida, placar espelhado em MC_SCOREA/MC_SCOREB e IRQ
 *    da ROM NAO encadeada (servicos de musica/shape/teclado
 *    desligados; eles mexem no AY e na tela no meio do quadro).
 *  - IRQ propria de 368 Hz so contando ticks; movimento
 *    compensado por dt (passos por quadro).
 *  - Matriz de teclado/joystick lida direto pelo AY-3-8910,
 *    registrador de direcao (reg7) reescrito a cada varredura.
 *    Joystick 1 em paralelo a linha Y1 (sobe=I, desce=Q,
 *    esquerda=Y, direita=1, fogo=9): quem comeca escolhe o
 *    modo - fogo = joystick (Q desce); M/espaco = teclado
 *    (Q sobe, A desce, O/P lados, M/espaco sirene/turbo).
 *    Sem isso Q geraria sobe+desce e cancelaria.
 *  - MC6847 em CG6: 128x192, 4 cores, 2 bits/pixel, VRAM em
 *    0x8000 (32 bytes/linha, 6 KB), porta 0x80 = 0x98:
 *    bit7 A/G=1, bits4-2 GM=110 (CG6), bit1 CSS=0, bit0=0.
 *    CSS=0 (verde/amarelo/azul/vermelho) e o certo aqui:
 *    azul e o asfalto das ruas a noite, amarelo sao os
 *    predios iluminados e os sacos de dinheiro, vermelho e a
 *    viatura, a luz da sirene e o perigo, verde e o dinheiro
 *    (cifrao dos sacos) e a roupa da gangue. O CSS=1 (buff/
 *    ciano/magenta/laranja) tiraria o azul do asfalto e o
 *    verde do dinheiro, e daria predios magenta.
 *  - Desenho incremental: quarteirao desenhado uma vez por
 *    fase; entidades apagadas com save-under (bytes da VRAM
 *    sob o sprite guardados e restaurados) e redesenhadas
 *    so onde mudaram - nada de apagar a tela toda por quadro.
 *  - IA da gangue: busca em largura (BFS) a partir da
 *    viatura da a distancia de cada rua ate ela; cada
 *    integrante sobe esse gradiente (foge) e ao mesmo tempo
 *    e atraido pelo saco de dinheiro mais proximo, com um
 *    pouco de acaso para nao andarem em fila. Fugir pesa
 *    mais que o saco: encurralado, ele larga o dinheiro.
 *
 * Controles: direcoes dirigem a viatura (a direcao pedida
 * fica guardada e a curva e feita no cruzamento); fogo
 * segurado liga a sirene/turbo.
 */

#include <stdint.h>
#include <string.h> /* memcpy */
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

#define HUD_H       14          /* faixa do placar no topo */
#define TILE        8
#define COLS        16          /* quarteirao 16x22 casas */
#define ROWS        22
#define NBAG        6           /* sacos de dinheiro */
#define NGANG       4           /* maximo da gangue */
#define LEVEL_TIME  99          /* segundos por fase */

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
    {'J', {3,1,1,5,2}}, {'K', {5,5,6,5,5}}, {'L', {4,4,4,4,7}},
    {'M', {5,7,7,5,5}}, {'N', {5,7,7,7,5}}, {'O', {2,5,5,5,2}},
    {'P', {6,5,6,4,4}}, {'R', {6,5,6,5,5}},
    {'S', {3,4,2,1,6}}, {'T', {7,2,2,2,2}}, {'U', {5,5,5,5,7}},
    {'V', {5,5,5,5,2}}, {'Y', {5,5,2,2,2}},
    {'L', {4,4,4,4,7}}, {'Q', {2,5,5,6,3}},
    {'V', {5,5,5,5,2}}, {'W', {5,5,7,7,5}},
    {'X', {5,5,2,5,5}}, {'Z', {7,1,2,4,7}},
    {'&', {2,5,2,5,3}}, {'$', {2,7,6,3,7}},
    {'-', {0,0,7,0,0}}, {'!', {2,2,2,0,2}},
    {'/', {1,1,2,4,4}},
    {0, {0,0,0,0,0}}
};

static void draw_text(int x, int y, const char *s, unsigned char c,
                      int scale)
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
    int n = 0;
    while (s[n])
        n++;
    return n * 4 * scale - scale;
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

/* ---------------- sprites originais 8x8 (mascara,dado) ------- */

static const unsigned char spr_car_side[] = {
    0x00, 0x00, 0xC0, 0xC0, 0x0F, 0x0F, 0xF0, 0xF0, 0x3F, 0x15, 0xFC, 0x54, 0x3F, 0x1A, 0xFC, 0xA4, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xD5, 0xFF, 0x57, 0x3C, 0x00, 0x3C, 0x00, 0x00, 0x00, 0x00, 0x00 };
static const unsigned char spr_car_up[] = {
    0x30, 0x30, 0x0C, 0x0C, 0xFF, 0xF5, 0xFF, 0x5F, 0xFF, 0xEA, 0xFF, 0xAB, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xD5, 0xFF, 0x57, 0xFF, 0xEA, 0xFF, 0xAB, 0xFF, 0xF5, 0xFF, 0x5F, 0x30, 0x00, 0x0C, 0x00 };
static const unsigned char spr_gang1[] = {
    0x0F, 0x05, 0xC0, 0x40, 0x0F, 0x0F, 0xC0, 0xC0, 0x0F, 0x05, 0xC0, 0x40, 0x3F, 0x00, 0xF0, 0x00, 0xFF, 0x00, 0xFC, 0x00, 0x0F, 0x0A, 0xC0, 0x80, 0x30, 0x20, 0x30, 0x20, 0xF0, 0xA0, 0x3C, 0x28 };
static const unsigned char spr_gang2[] = {
    0x0F, 0x05, 0xC0, 0x40, 0x0F, 0x0F, 0xC0, 0xC0, 0x0F, 0x05, 0xC0, 0x40, 0x3F, 0x00, 0xF0, 0x00, 0x3F, 0x00, 0xF0, 0x00, 0x0F, 0x0A, 0xC0, 0x80, 0x0C, 0x08, 0xC0, 0x80, 0x3C, 0x28, 0xF0, 0xA0 };
static const unsigned char spr_bag[] = {
    0x03, 0x00, 0xC0, 0x00, 0x0F, 0x01, 0xF0, 0x40, 0x3F, 0x15, 0xFC, 0x54, 0xFF, 0x50, 0xFF, 0x05, 0xFF, 0x51, 0xFF, 0x45, 0xFF, 0x50, 0xFF, 0x05, 0x3F, 0x15, 0xFC, 0x54, 0x0F, 0x05, 0xF0, 0x50 };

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
 * Canal A: efeitos. Ruido no canal C: explosao.
 * Mixer 0x5C: IOA saida (bit6=1), IOB entrada (bit7=0), tom A
 * ligado, tons B/C desligados, ruido so no C. A varredura da
 * matriz reescreve este mesmo valor no reg7. */
static int sfx_frames;
static int sfx_kind; /*1 apreende saco 2 prende 3 sirene
                        4 roubo 5 escaparam 6 fase
                        7 vida extra*/

static void ay_write(unsigned char reg, unsigned char val)
{
    z80_outp(0x20, reg);
    z80_outp(0x60, val);
}

static void ay_tone(int chan, int period, int vol)
{
    ay_write((unsigned char)(chan * 2),
             (unsigned char)(period & 0xFF));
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
    static const unsigned char len[8] = {
        0, 18, 36, 16, 30, 44, 72, 48
    };
    sfx_kind = kind;
    sfx_frames = len[kind];
}

static void sfx_tick(int dt)
{
    if (sfx_frames <= 0)
        return;
    sfx_frames -= dt;
    if (sfx_frames <= 0) {
        ay_tone(0, 0, 0);
        ay_noise(16, 0);
    } else if (sfx_kind == 3) {         /* sirene: dois tons */
        if ((sfx_frames >> 2) & 1)
            ay_tone(0, 180, 10);
        else
            ay_tone(0, 270, 10);
    } else if (sfx_kind == 4) {         /* roubo: tom desce */
        ay_tone(0, 300 + sfx_frames * 12, 11);
    } else if (sfx_kind == 5) {         /* escaparam: desce */
        ay_tone(0, 700 - sfx_frames * 10, 12);
    } else {                            /* apreende/prende/
                                           fase: tom sobe */
        ay_tone(0, 110 + sfx_frames * 3, 11);
    }
}

/* ---------------- quarteiroes originais (16x22) -------------
 * Predios amarelos, ruas azuis, delegacia 2x2 no centro.
 * Os tres sao totalmente conexos (conferido por busca em
 * largura fora do jogo); fases seguintes repetem os desenhos
 * com mais integrantes da gangue e mais velocidade. */
/* predios empacotados em bits (1 = predio), 44 bytes por
 * desenho; a delegacia (7..8, 10..11) e tratada a parte em
 * tile_at. Desenhos conferidos conexos fora do jogo. */
static const unsigned char wall_bits[3][44] = {
    { 0xFF,0xFF,0x81,0x01,0xBC,0x7D,0xA0,0x45,0xAF,0xD5,0x88,
      0x51,0xEB,0x1D,0x88,0x41,0xBE,0xFD,0x82,0x05,0x90,0x11,
      0x90,0x01,0xBD,0xED,0x84,0x09,0xF5,0xEB,0x84,0x21,0xBF,
      0xDD,0x81,0x01,0xBD,0x7D,0xA1,0x05,0x88,0x11,0xFF,0xFF },
    { 0xFF,0xFF,0x84,0x11,0xB5,0xD5,0xA1,0x15,0xAF,0xD1,0x88,
      0x57,0xFB,0x51,0x82,0x55,0xBE,0xC5,0xA2,0x1D,0xA8,0x01,
      0x88,0x39,0xE8,0x45,0x8F,0xD5,0xB0,0x51,0x97,0x5F,0x84,
      0x41,0xBD,0xFD,0xA1,0x05,0xAD,0x75,0x88,0x11,0xFF,0xFF },
    { 0xFF,0xFF,0x81,0x11,0xBD,0x55,0xA4,0x45,0xA7,0xDD,0xA0,
      0x41,0xBF,0x5F,0x81,0x41,0xF5,0x7D,0x85,0x05,0xB0,0x3D,
      0x96,0x05,0x90,0xF5,0xBE,0x15,0x82,0xD1,0xFA,0x9F,0x8A,
      0x81,0xA8,0xFD,0xAF,0x85,0xA0,0x35,0x88,0x11,0xFF,0xFF }
};

/* sacos de dinheiro por desenho (casa x,y) */
static const unsigned char bag_pos[3][NBAG][2] = {
    {{2,1},{13,1},{1,7},{14,7},{2,20},{13,20}},
    {{1,1},{14,1},{1,11},{14,10},{2,20},{13,20}},
    {{2,1},{13,1},{1,7},{14,7},{2,20},{13,20}}
};
/* esconderijos da gangue: cantos, longe da viatura */
static const unsigned char gang_home[NGANG][2] = {
    {14,1},{1,20},{14,20},{1,1}
};

/* ---------------- estado exposto (smoke test le pelo .map) -- */
int player_x, player_y;         /* pixels da viatura */
unsigned int score;
int lives;
int level;
int arrests_phase;              /* presos nesta fase */
int gang_total;                 /* integrantes nesta fase */
int gang_left;                  /* ainda soltos */
int bags_stolen;                /* roubados nesta fase */
int bags_secured;               /* apreendidos nesta fase */
int arrests_count;              /* presos na partida */
int stolen_count;               /* roubados na partida */
int secured_count;              /* apreendidos na partida */
int escapes_count;              /* fugas/tempos esgotados */
int boost_count;                /* acionamentos da sirene */
int siren_on;                   /* sirene/turbo ligado */
int time_sec;
int gang_x[NGANG], gang_y[NGANG];
int gang_state[NGANG];          /* 1 solto, 0 preso/ausente */
int bag_state[NBAG];            /* 0 na rua, 1 roubado,
                                   2 apreendido */

static unsigned int hi_score;
static int layout;              /* desenho atual 0..2 */
static const unsigned char *wall_ptr;
static int player_dir, player_want, player_face;
static int player_acc;
static int frame_no;
static int gang_dir[NGANG];
static int gang_acc[NGANG];
static int gang_count;          /* integrantes nesta fase */
static unsigned int rng_state;
static unsigned int next_extra; /* proxima vida extra */
static union {
    unsigned char dist[COLS * ROWS];
    unsigned char save[5][24];
} overlay;
#define dist_map overlay.dist
static unsigned char bfs_qx[64], bfs_qy[64];
static int bfs_timer;

/* save-under: 0 viatura, 1..4 gangue */
#define NSAVE 5
#define save_buf overlay.save
static unsigned char save_bx[NSAVE], save_y[NSAVE], save_on[NSAVE];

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
    src = (const unsigned char *)(0x8000 + (y << 5) + bx);
    for (r = 0; r < 8; r++, src += 32, dst += 3)
        memcpy(dst, src, 3);
}

static void restore_under(int slot)
{
    int r;
    unsigned char *dst;
    const unsigned char *src = save_buf[slot];
    if (!save_on[slot])
        return;
    save_on[slot] = 0;
    dst = (unsigned char *)(0x8000 + (save_y[slot] << 5) +
                            save_bx[slot]);
    for (r = 0; r < 8; r++, dst += 32, src += 3)
        memcpy(dst, src, 3);
}

static const int dirs4[4] = {
    MOVE_RIGHT, MOVE_LEFT, MOVE_DOWN, MOVE_UP
};
static const signed char dx4[4] = { 1, -1, 0, 0 };
static const signed char dy4[4] = { 0, 0, 1, -1 };
static const unsigned char bit_mask[8] = {
    0x80, 0x40, 0x20, 0x10, 0x08, 0x04, 0x02, 0x01
};

static int rng_next(void)
{
    rng_state = rng_state * 25173U + 13849U;
    return (int)(rng_state >> 8) & 0xFF;
}

static char tile_at(int tx, int ty)
{
    int idx;
    if (tx < 0 || tx >= COLS || ty < 0 || ty >= ROWS)
        return '#';
    if (tx >= 7 && tx <= 8 && ty >= 10 && ty <= 11)
        return 'H';
    idx = (ty << 4) + tx;
    if (wall_ptr[idx >> 3] & bit_mask[idx & 7])
        return '#';
    return '.';
}

static int tile_open(int tx, int ty)
{
    return tile_at(tx, ty) == '.';
}

static int dir_dx(int dir)
{
    if (dir == MOVE_RIGHT) return 1;
    if (dir == MOVE_LEFT) return -1;
    return 0;
}

static int dir_dy(int dir)
{
    if (dir == MOVE_DOWN) return 1;
    if (dir == MOVE_UP) return -1;
    return 0;
}

static int dir_reverse(int dir)
{
    if (dir == MOVE_RIGHT) return MOVE_LEFT;
    if (dir == MOVE_LEFT) return MOVE_RIGHT;
    if (dir == MOVE_DOWN) return MOVE_UP;
    if (dir == MOVE_UP) return MOVE_DOWN;
    return 0;
}

static int aligned(int x, int y)
{
    if (x & 7)
        return 0;
    if ((y - HUD_H) & 7)
        return 0;
    return 1;
}

static void mirror_score(void)
{
    *(volatile unsigned char *)0x0123 =
        (unsigned char)(score / 10 > 255 ? 255 : score / 10);
    *(volatile unsigned char *)0x0124 =
        (unsigned char)(hi_score / 10 > 255 ? 255 : hi_score / 10);
}

static void add_score(int points)
{
    score = (unsigned int)((int)score + points);
    if (score >= next_extra) {
        next_extra += 5000U;
        if (lives < 5)
            lives++;
        sfx_start(7);
    }
    mirror_score();
}

/* distancia (em casas) de cada rua ate a viatura: a gangue
 * sobe esse gradiente (foge), atraida tambem pelos sacos */
static void compute_dist(void)
{
    int i, head, tail, tx, ty, d;
    for (i = 0; i < COLS * ROWS; i++)
        dist_map[i] = 255;
    tx = (player_x + 4) >> 3;
    ty = (player_y - HUD_H + 4) >> 3;
    if (!tile_open(tx, ty))
        return;
    head = 0;
    tail = 0;
    bfs_qx[tail] = (unsigned char)tx;
    bfs_qy[tail] = (unsigned char)ty;
    tail++;
    dist_map[(ty << 4) + tx] = 0;
    while (head != tail) {
        int cx = bfs_qx[head];
        int cy = bfs_qy[head];
        head = (head + 1) & 63;
        d = dist_map[(cy << 4) + cx] + 1;
        for (i = 0; i < 4; i++) {
            int nx = cx + dx4[i];
            int ny = cy + dy4[i];
            if (nx < 0 || nx >= COLS || ny < 0 || ny >= ROWS)
                continue;
            if (nx >= 7 && nx <= 8 && ny >= 10 && ny <= 11)
                continue;               /* delegacia */
            if (wall_ptr[(ny << 1) + (nx >> 3)] &
                bit_mask[nx & 7])
                continue;               /* predio */
            if (dist_map[(ny << 4) + nx] != 255)
                continue;
            dist_map[(ny << 4) + nx] = (unsigned char)d;
            bfs_qx[tail] = (unsigned char)nx;
            bfs_qy[tail] = (unsigned char)ny;
            tail = (tail + 1) & 63;
        }
    }
}

/* ---------------- desenho do quarteirao e do HUD ------------- */

static void decorate_tile(int tx, int ty)
{
    int x = tx << 3;
    int y = HUD_H + (ty << 3);
    char c = tile_at(tx, ty);
    if (c == '#') {                     /* janelas acesas */
        if (((tx + ty) & 1) == 0) {
            plot(x + 2, y + 2, COL_BLUE);
            plot(x + 5, y + 5, COL_BLUE);
        } else {
            plot(x + 5, y + 2, COL_RED);
            plot(x + 2, y + 5, COL_BLUE);
        }
    } else if (c == '.') {              /* faixa da rua */
        if ((tx + ty) & 1)
            plot(x + 3, y + 3, COL_YELLOW);
    }
}

static void draw_tile(int tx, int ty)
{
    int x = tx << 3;
    int y = HUD_H + (ty << 3);
    char c = tile_at(tx, ty);
    if (c == '#')                       /* predio amarelo */
        rect_fast(x, y, 8, 8, COL_YELLOW);
    else if (c == '.')                  /* rua azul */
        rect_fast(x, y, 8, 8, COL_BLUE);
    /* 'H' e desenhado junto, como delegacia 2x2 */
    decorate_tile(tx, ty);
}

static void draw_station(void)
{
    int x = 7 * TILE;                   /* delegacia nas casas */
    int y = HUD_H + 10 * TILE;          /* 7-8 e linhas 10-11 */
    rect_fast(x, y, 16, 16, COL_GREEN);         /* paredes */
    rect_fast(x, y, 16, 4, COL_RED);            /* telhado */
    rect_fast(x + 2, y - 2, 12, 2, COL_RED);
    rect_fast(x + 6, y + 8, 4, 8, COL_YELLOW);  /* porta */
    draw_text(x + 1, y + 5, "DP", COL_BLUE, 1);
    plot(x + 13, y + 6, COL_BLUE);              /* janela */
}

static void draw_bag(int i)
{
    if (bag_state[i] == 0)
        blit_sprite(bag_pos[layout][i][0] * TILE,
                    HUD_H + bag_pos[layout][i][1] * TILE,
                    2, 8, spr_bag, 0);
}

static int hud_score, hud_lives, hud_level, hud_arrests;
static int hud_bags, hud_time;

static void draw_hud(int force)
{
    int i;
    if (force) {
        rect_fast(0, 0, 128, HUD_H, COL_BLUE);
        rect_fast(0, HUD_H - 1, 128, 1, COL_YELLOW);
        draw_text(2, 2, "PONTOS", COL_YELLOW, 1);
        draw_text(54, 2, "FASE", COL_YELLOW, 1);
        draw_text(84, 2, "TEMPO", COL_YELLOW, 1);
        draw_text(2, 8, "VIDAS", COL_YELLOW, 1);
        draw_text(54, 8, "PRESOS", COL_YELLOW, 1);
        hud_score = hud_lives = hud_level = -1;
        hud_arrests = hud_bags = hud_time = -1;
    }
    if ((int)score != hud_score) {
        hud_score = (int)score;
        rect_fast(28, 2, 20, 5, COL_BLUE);
        draw_num(28, 2, score, 5, COL_YELLOW);
        mirror_score();
    }
    if (level != hud_level) {
        hud_level = level;
        rect_fast(72, 2, 8, 5, COL_BLUE);
        draw_num(72, 2, (unsigned int)level, 2, COL_YELLOW);
    }
    if (time_sec != hud_time) {
        hud_time = time_sec;
        rect_fast(108, 2, 12, 5, COL_BLUE);
        draw_num(108, 2, (unsigned int)time_sec, 3,
                 time_sec <= 10 ? COL_RED : COL_YELLOW);
    }
    if (lives != hud_lives) {
        hud_lives = lives;
        rect_fast(26, 8, 24, 5, COL_BLUE);
        for (i = 0; i < lives && i < 5; i++) {
            rect_fast(26 + i * 5, 8, 4, 2, COL_YELLOW);
            rect_fast(26 + i * 5, 10, 4, 2, COL_RED);
        }
    }
    if (arrests_phase * 10 + gang_total != hud_arrests) {
        hud_arrests = arrests_phase * 10 + gang_total;
        rect_fast(80, 8, 14, 5, COL_BLUE);
        draw_num(80, 8, (unsigned int)arrests_phase, 1,
                 COL_YELLOW);
        draw_text(84, 8, "/", COL_YELLOW, 1);
        draw_num(88, 8, (unsigned int)gang_total, 1,
                 COL_YELLOW);
    }
    if (bags_stolen * 10 + bags_secured != hud_bags) {
        hud_bags = bags_stolen * 10 + bags_secured;
        rect_fast(98, 8, 24, 5, COL_BLUE);
        draw_text(98, 8, "$", COL_GREEN, 1);
        draw_num(103, 8, (unsigned int)bags_stolen, 1,
                 COL_RED);
        draw_text(107, 8, "/", COL_YELLOW, 1);
        draw_num(111, 8, (unsigned int)bags_secured, 1,
                 COL_GREEN);
    }
}

/* linhas do quarteirao por sequencias (runs) da mesma cor:
 * uma chamada a rect_fast por sequencia, nao por casa -
 * 352 casas uma a uma no sccz80 levavam segundos. */
static void draw_maze_rows(int ty0, int ty1)
{
    int tx, ty, run_start, run_wall, wall;
    unsigned int bits, mask;
    for (ty = ty0; ty <= ty1; ty++) {
        bits = ((unsigned int)wall_ptr[ty * 2] << 8) |
               wall_ptr[ty * 2 + 1];
        mask = 0x8000U;
        run_start = 0;
        run_wall = (bits & mask) != 0;
        for (tx = 1; tx <= COLS; tx++) {
            mask >>= 1;
            wall = (tx < COLS) ? (bits & mask) != 0 : !run_wall;
            if (wall != run_wall) {
                rect_fast(run_start << 3, HUD_H + (ty << 3),
                          (tx - run_start) << 3, 8,
                          run_wall ? COL_YELLOW : COL_BLUE);
                run_start = tx;
                run_wall = wall;
            }
        }
    }
}

/* cena inteira: so na troca de fase/renascimento */
static void draw_scene(void)
{
    int i, tx, ty;
    for (i = 0; i < NSAVE; i++)
        save_on[i] = 0;
    draw_hud(1);
    draw_maze_rows(0, ROWS - 1);
    for (ty = 0; ty < ROWS; ty++)
        for (tx = 0; tx < COLS; tx++)
            decorate_tile(tx, ty);
    draw_station();
    for (i = 0; i < NBAG; i++)
        draw_bag(i);
    rect_fast(0, HUD_H + ROWS * TILE, 128, 2, COL_YELLOW);
}

/* repinta so a area coberta pela faixa (banner) */
static void redraw_banner_area(void)
{
    int i, tx, ty;
    draw_maze_rows(8, 12);
    for (ty = 8; ty <= 12; ty++)
        for (tx = 0; tx < COLS; tx++)
            decorate_tile(tx, ty);
    draw_station();
    for (i = 0; i < NBAG; i++)
        draw_bag(i);
}

static void erase_entities(void)
{
    int i;
    restore_under(0);                   /* viatura */
    for (i = NGANG - 1; i >= 0; i--)
        restore_under(1 + i);
}

static void draw_entities(void)
{
    int i;
    for (i = 0; i < gang_count; i++) {
        if (gang_state[i] == 1) {
            save_under(1 + i, gang_x[i], gang_y[i]);
            blit_sprite(gang_x[i], gang_y[i], 2, 8,
                        (frame_no & 4) ? spr_gang1 : spr_gang2,
                        0);
        }
    }
    save_under(0, player_x, player_y);
    if (player_face == MOVE_UP || player_face == MOVE_DOWN)
        blit_sprite(player_x, player_y, 2, 8, spr_car_up,
                    player_face == MOVE_DOWN);
    else
        blit_sprite(player_x, player_y, 2, 8, spr_car_side,
                    player_face == MOVE_LEFT);
    if (siren_on) {                     /* luz da sirene */
        if (frame_no & 2)
            rect_fast(player_x + 3, player_y, 2, 2, COL_YELLOW);
        else
            rect_fast(player_x + 3, player_y, 2, 2, COL_RED);
    }
}

/* ---------------- regras ---------------- */

static void reset_positions(void)
{
    int i;
    player_x = 6 * TILE;                /* ao lado da delegacia */
    player_y = HUD_H + 10 * TILE;
    player_dir = 0;
    player_want = 0;
    player_face = MOVE_RIGHT;
    player_acc = 0;
    siren_on = 0;
    for (i = 0; i < NGANG; i++) {
        gang_x[i] = gang_home[i][0] * TILE;
        gang_y[i] = HUD_H + gang_home[i][1] * TILE;
        gang_dir[i] = 0;
        gang_acc[i] = 0;
        gang_state[i] = (i < gang_count) ? 1 : 0;
    }
    gang_left = gang_count;
    arrests_phase = 0;
    bfs_timer = 0;
    compute_dist();
}

static void setup_level(void)
{
    int i;
    layout = (level - 1) % 3;
    wall_ptr = wall_bits[layout];
    gang_count = 2 + (level - 1);
    if (gang_count > NGANG)
        gang_count = NGANG;
    gang_total = gang_count;
    bags_stolen = 0;
    bags_secured = 0;
    for (i = 0; i < NBAG; i++)
        bag_state[i] = 0;
    time_sec = LEVEL_TIME;
    reset_positions();
    draw_scene();
}

/* um passo de 1 pixel, com curva so no alinhamento da casa */
static void step_pixel(int *x, int *y, int *dir, int want)
{
    int tx, ty;
    if (aligned(*x, *y)) {
        tx = *x >> 3;
        ty = (*y - HUD_H) >> 3;
        if (want != 0 && want != *dir &&
            tile_open(tx + dir_dx(want), ty + dir_dy(want)))
            *dir = want;
        if (*dir != 0 &&
            !tile_open(tx + dir_dx(*dir), ty + dir_dy(*dir)))
            *dir = 0;
    }
    *x += dir_dx(*dir);
    *y += dir_dy(*dir);
}

static int boxes_touch(int ax, int ay, int bx, int by)
{
    if (ax + 6 <= bx + 1)
        return 0;
    if (bx + 6 <= ax + 1)
        return 0;
    if (ay + 6 <= by + 1)
        return 0;
    if (by + 6 <= ay + 1)
        return 0;
    return 1;
}

/* a gangue foge da viatura (sobe o gradiente de distancia)
 * e e atraida pelo saco mais proximo; fugir pesa mais */
static void gang_choose_dir(int i)
{
    int tx, ty, k, best_dir, best_cost, jitter_max;
    tx = gang_x[i] >> 3;
    ty = (gang_y[i] - HUD_H) >> 3;
    best_dir = 0;
    best_cost = -10000;
    jitter_max = (level < 3) ? 16 : 8;
    for (k = 0; k < 4; k++) {
        int nx, ny, cost, dist, bag_dist, j;
        if (dirs4[k] == dir_reverse(gang_dir[i]))
            continue;                   /* nao volta, se der */
        nx = tx + dir_dx(dirs4[k]);
        ny = ty + dir_dy(dirs4[k]);
        if (!tile_open(nx, ny))
            continue;
        dist = dist_map[(ny << 4) + nx];
        if (dist > 40)
            dist = 40;
        bag_dist = 20;
        for (j = 0; j < NBAG; j++) {
            int d;
            if (bag_state[j] != 0)
                continue;
            d = nx - bag_pos[layout][j][0];
            if (d < 0)
                d = -d;
            if (ny - bag_pos[layout][j][1] >= 0)
                d += ny - bag_pos[layout][j][1];
            else
                d += bag_pos[layout][j][1] - ny;
            if (d < bag_dist)
                bag_dist = d;
        }
        cost = dist * 8 + (20 - bag_dist) * 6 +
               (rng_next() & (jitter_max - 1));
        if (cost > best_cost) {
            best_cost = cost;
            best_dir = dirs4[k];
        }
    }
    if (best_dir == 0)
        best_dir = dir_reverse(gang_dir[i]);
    gang_dir[i] = best_dir;
}

/* um passo de logica (~1/30 s); devolve 0 jogando,
 * 1 gangue escapou com o lucro, 2 fase completa */
static int update_step(int input, int fire_edge)
{
    int i, tx, ty, speed;

    if (input & MOVE_UP) player_want = MOVE_UP;
    if (input & MOVE_DOWN) player_want = MOVE_DOWN;
    if (input & MOVE_LEFT) player_want = MOVE_LEFT;
    if (input & MOVE_RIGHT) player_want = MOVE_RIGHT;
    if (input & MOVE_FIRE)
        siren_on = 1;
    else
        siren_on = 0;
    if (fire_edge)
        boost_count++;
    if (siren_on && sfx_frames <= 0)
        sfx_start(3);                   /* sirene soando */

    player_acc += siren_on ? 215 : 150; /* turbo com a sirene */
    while (player_acc >= 100) {
        player_acc -= 100;
        step_pixel(&player_x, &player_y, &player_dir,
                   player_want);
        if (player_dir != 0)
            player_face = player_dir;
    }

    if (++bfs_timer >= 15) {
        bfs_timer = 0;
        compute_dist();
    }

    speed = 92 + (level - 1) * 8;       /* gangue acelera */
    if (speed > 126)
        speed = 126;
    for (i = 0; i < gang_count; i++) {
        if (gang_state[i] != 1)
            continue;
        gang_acc[i] += speed - i * 4;
        while (gang_acc[i] >= 100) {
            gang_acc[i] -= 100;
            if (aligned(gang_x[i], gang_y[i]))
                gang_choose_dir(i);
            step_pixel(&gang_x[i], &gang_y[i],
                       &gang_dir[i], gang_dir[i]);
        }
    }

    tx = (player_x + 4) >> 3;
    ty = (player_y - HUD_H + 4) >> 3;

    for (i = 0; i < NBAG; i++) {        /* apreende o saco */
        if (bag_state[i] == 0 &&
            tx == bag_pos[layout][i][0] &&
            ty == bag_pos[layout][i][1]) {
            bag_state[i] = 2;
            bags_secured++;
            secured_count++;
            add_score(100);
            draw_tile(tx, ty);          /* saco some da rua */
            sfx_start(1);
            break;
        }
    }

    for (i = 0; i < gang_count; i++) {  /* prende encostando */
        if (gang_state[i] == 1 &&
            boxes_touch(player_x, player_y,
                        gang_x[i], gang_y[i])) {
            gang_state[i] = 0;
            gang_left--;
            arrests_phase++;
            arrests_count++;
            add_score(300);
            sfx_start(2);
            if (gang_left <= 0)
                return 2;
        }
    }

    for (i = 0; i < gang_count; i++) {  /* gangue rouba saco */
        int gx, gy, j;
        if (gang_state[i] != 1)
            continue;
        gx = (gang_x[i] + 4) >> 3;
        gy = (gang_y[i] - HUD_H + 4) >> 3;
        for (j = 0; j < NBAG; j++) {
            if (bag_state[j] == 0 &&
                gx == bag_pos[layout][j][0] &&
                gy == bag_pos[layout][j][1]) {
                bag_state[j] = 1;
                bags_stolen++;
                stolen_count++;
                if (score >= 100)
                    add_score(-100);
                else {
                    score = 0;
                    mirror_score();
                }
                draw_tile(gx, gy);
                sfx_start(4);
                if (bags_stolen >= 4)
                    return 1;   /* escaparam com o lucro */
                break;
            }
        }
    }
    return 0;
}

static void banner(const char *line1, const char *line2, int frames)
{
    int i;
    rect_fast(14, 78, 100, 36, COL_YELLOW);
    rect_fast(16, 80, 96, 32, COL_BLUE);
    draw_text_c(86, line1, COL_YELLOW, 2);
    if (line2)
        draw_text_c(102, line2, COL_YELLOW, 1);
    for (i = 0; i < frames; i++) {
        sfx_tick(1);
        frame_wait();
        frame_no++;
    }
}

/* joga uma partida inteira (fases seguidas) */
static void play_game(void)
{
    int prev_input;
    unsigned int last_ticks, sec_ticks;

    score = 0;
    lives = 3;
    level = 1;
    arrests_count = 0;
    stolen_count = 0;
    secured_count = 0;
    escapes_count = 0;
    boost_count = 0;
    next_extra = 5000U;
    rng_state = (unsigned int)(ticks + 12345U);
    mirror_score();

    for (;;) {
        int result;
        char buf[8];
        setup_level();
        buf[0] = 'F'; buf[1] = 'A'; buf[2] = 'S'; buf[3] = 'E';
        buf[4] = ' ';
        buf[5] = (char)('0' + (level / 10) % 10);
        buf[6] = (char)('0' + level % 10);
        buf[7] = 0;
        draw_entities();
        banner(buf, "PRENDA A GANGUE", 24);
        redraw_banner_area();

        prev_input = 0xFFFF;
        last_ticks = ticks;
        sec_ticks = ticks;
        result = 0;
        while (result == 0) {
            int input, dt, step;
            unsigned int now = ticks;
            dt = (int)((now - last_ticks) / 12U);
            if (dt < 1) {
                dt = 1;
                last_ticks = now;
            } else if (dt > 3) {
                dt = 3;
                last_ticks = now;
            } else {
                /* guarda o resto: a velocidade do jogo segue
                 * o relogio mesmo se o quadro demorar */
                last_ticks += (unsigned int)(dt * 12);
            }
            frame_no++;
            input = read_input();
            erase_entities();
            for (step = 0; step < dt && result == 0; step++) {
                int fire_edge = step == 0 &&
                    ((input & MOVE_FIRE) &&
                     !(prev_input & MOVE_FIRE));
                result = update_step(input, fire_edge);
            }
            prev_input = input;
            if (now - sec_ticks >= 368U) {
                sec_ticks += 368U;
                time_sec--;
                if (time_sec <= 0) {
                    time_sec = 0;
                    result = 1;         /* acabou o tempo */
                }
            }
            draw_entities();
            draw_hud(0);
            sfx_tick(dt);
            frame_wait();
        }

        if (result == 2) {              /* gangue toda presa */
            int bonus = time_sec * 10;
            add_score(bonus);
            draw_hud(0);
            sfx_start(6);
            banner("GANGUE PRESA!", "BONUS DE TEMPO", 54);
            sound_off();
            level++;
            continue;
        }

        /* escaparam com o lucro ou acabou o tempo */
        lives--;
        escapes_count++;
        draw_hud(0);
        sfx_start(5);
        banner("ESCAPARAM!", lives > 0 ? "TENTE DE NOVO" : 0,
               40);
        sound_off();
        if (lives <= 0)
            return;
        /* mesma fase recomeca: sacos e gangue de volta */
    }
}

/* ---------------- titulo e fim de jogo ---------------- */

static void draw_title(void)
{
    int i;
    layout = 0;
    wall_ptr = wall_bits[0];
    level = 1;
    score = 0;
    lives = 3;
    time_sec = LEVEL_TIME;
    gang_count = 2;
    gang_total = 2;
    bags_stolen = 0;
    bags_secured = 0;
    for (i = 0; i < NBAG; i++)
        bag_state[i] = 0;
    reset_positions();
    draw_scene();
    rect_fast(8, 30, 112, 118, COL_YELLOW);
    rect_fast(10, 32, 108, 114, COL_BLUE);
    draw_text_c(42, "POLICE", COL_RED, 3);
    draw_text_c(40, "POLICE", COL_YELLOW, 3);
    draw_text_c(58, "& GANG", COL_YELLOW, 2);
    blit_sprite(28, 76, 2, 8, spr_car_side, 0);
    blit_sprite(52, 76, 2, 8, spr_gang1, 0);
    blit_sprite(76, 76, 2, 8, spr_bag, 0);
    blit_sprite(96, 76, 2, 8, spr_gang2, 0);
    draw_text_c(92, "PRENDA A GANGUE", COL_YELLOW, 1);
    draw_text_c(102, "ENCOSTE PARA PRENDER", COL_YELLOW, 1);
    draw_text_c(112, "NAO DEIXE ROUBAR 4 $", COL_RED, 1);
    draw_text_c(128, "DR MARCELO COELHO SILVA", COL_YELLOW, 1);
    draw_text_c(138, "ADVOGADO OAB-ES 28266", COL_YELLOW, 1);
}

static void title_screen(void)
{
    int input, prev;
    draw_title();
    prev = 0xFFFF;
    for (;;) {
        input = read_input();
        if ((input & MOVE_FIRE) && !(prev & MOVE_FIRE)) {
            control_joystick_mode =
                input_fire_joy && !input_fire_key;
            return;
        }
        prev = input;
        frame_wait();
        frame_no++;
        if ((frame_no & 15) == 0) {
            rect_fast(12, 160, 104, 12, COL_BLUE);
            if ((frame_no >> 4) & 1) {
                draw_text_c(160, "M TECLADO", COL_YELLOW, 1);
                draw_text_c(166, "FOGO JOYSTICK", COL_YELLOW, 1);
            }
        }
    }
}

static void game_over_screen(void)
{
    int input, prev;
    rect_fast(14, 52, 100, 88, COL_YELLOW);
    rect_fast(16, 54, 96, 84, COL_BLUE);
    draw_text_c(64, "FIM DE JOGO", COL_RED, 2);
    draw_text_c(62, "FIM DE JOGO", COL_YELLOW, 2);
    draw_text(26, 84, "PONTOS", COL_YELLOW, 1);
    draw_num(54, 84, score, 5, COL_YELLOW);
    draw_text(26, 96, "PRESOS", COL_YELLOW, 1);
    draw_num(54, 96, (unsigned int)arrests_count, 2,
             COL_YELLOW);
    draw_text(26, 108, "RECORDE", COL_YELLOW, 1);
    draw_num(58, 108, hi_score, 5, COL_YELLOW);
    draw_text_c(132, "FOGO VOLTA", COL_YELLOW, 1);
    prev = 0xFFFF;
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
    z80_outp(0x80, 0x98);               /* MC6847 CG6, CSS=0 */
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
