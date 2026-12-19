/*
 * CANYON CLIMBER MC-1000 - conversao homebrew para o CCE MC-1000
 * ----------------------------------------------------------------
 * Recriacao ORIGINAL, escrita do zero em C (z88dk, alvo +mc1000),
 * das regras publicamente descritas do classico de plataformas
 * Canyon Climber (Datasoft, 1982; versao PC-6001): escalar as
 * plataformas e escadas de um canion ate o topo de cada tela,
 * desviando de cabras que empurram o escalador, pedras que caem
 * e flechas disparadas das margens; na tela do rio, atravessar
 * as pontes sobre a agua. Tres telas fixas que se repetem cada
 * vez mais rapidas, vidas, pontos por altura alcancada, por
 * tesouros recolhidos no caminho e por tela vencida. Nenhuma
 * ROM foi baixada e nenhum codigo, desenho ou som do original
 * foi copiado: telas, sprites e sons sao originais, feitos para
 * o hardware do MC-1000. Sequencia 01 do conjunto
 * "Jogos PC 6001 - MC 1000".
 * Credito: Preparado pelo Dr. Marcelo Coelho Silva, advogado
 * OAB-ES 28266.
 *
 * Motor reaproveitado dos portes provados (Freeway/H.E.R.O./
 * Pitfall! MC-1000, testados no MAME4droid do Marcelo):
 *  - Modo de jogo do MC-1000: fita principal -subtype=gaming
 *    (TLOAD, origem 0x0100, entrada 0x0200), pagina de variaveis
 *    0x0100-0x01FF reinicializada na partida, placar espelhado em
 *    MC_SCOREA/MC_SCOREB e IRQ da ROM NAO encadeada.
 *  - MC6847 em CG6: 128x192, 4 cores, VRAM em 0x8000, porta
 *    0x80 = 0x98 (CSS=0: verde/amarelo/azul/vermelho). CSS=0 e o
 *    certo para o canion: azul do ceu e do rio, vermelho da
 *    rocha, amarelo das plataformas/pontes/tesouro e verde das
 *    escadas e da vegetacao. O CSS=1 (buff/ciano/magenta/
 *    laranja) daria ceu magenta e tiraria o verde e o azul do
 *    rio, as cores que separam agua, escada e perigo de relance.
 *  - Desenho incremental: cena desenhada uma vez por tela; dentro
 *    da tela so as entidades que mudam sao apagadas (save-under:
 *    bytes da VRAM sob o sprite guardados antes de desenhar e
 *    restaurados ao apagar) e redesenhadas.
 *  - AY-3-8910 direto, reg7 reescrito a cada varredura da matriz.
 *  - Joystick 1 em paralelo a linha Y1 (sobe=I, desce=Q,
 *    esquerda=Y, direita=1, fogo=9). Quem comeca escolhe o modo:
 *    fogo = joystick (Q desce); M/espaco = teclado (Q sobe/pula,
 *    A desce, O/P lados, M/espaco pula). Sem isso Q geraria
 *    sobe+desce e cancelaria.
 *  - IRQ propria de 368 Hz so contando ticks; movimento
 *    compensado por dt (passos por quadro).
 *
 * Controles: O/P ou joystick correr; Q/I/cima sobre a escada
 * sobe, A/baixo desce; fora da escada Q/cima ou fogo pula.
 * Chegar a bandeira no topo vence a tela.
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
#define HERO_W      10
#define HERO_H      14
#define NSCREEN     3
#define MAXPLAT     8
#define MAXLAD      5
#define NGOAT       3
#define NROCK       3
#define NARROW      2
#define NTRE        2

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
static const unsigned char spr_hero_run1[] = { 0x03,0x01,0xFF,0x55,0xC0,0x40,0x0F,0x05,0xFF,0x55,0xF0,0x50,0x00,0x00,0xFF,0x55,0x00,0x00,0x00,0x00,0xFF,0x7D,0x00,0x00,0x03,0x03,0xFF,0xFF,0xC0,0xC0,0x0F,0x0F,0xFF,0xFF,0xF0,0xF0,0x0C,0x04,0xFF,0xFF,0x30,0x10,0x00,0x00,0xFF,0xFF,0x00,0x00,0x03,0x00,0xFF,0x00,0xC0,0x00,0x03,0x00,0xC3,0x00,0xC0,0x00,0x0F,0x00,0x00,0x00,0xF0,0x00,0x0F,0x00,0x00,0x00,0x3C,0x00,0x3F,0x00,0x00,0x00,0x0F,0x00,0x3F,0x3F,0x00,0x00,0x3F,0x3F }; /* 12x14 wb=3 */
static const unsigned char spr_hero_run2[] = { 0x03,0x01,0xFF,0x55,0xC0,0x40,0x0F,0x05,0xFF,0x55,0xF0,0x50,0x00,0x00,0xFF,0x55,0x00,0x00,0x00,0x00,0xFF,0x7D,0x00,0x00,0x03,0x03,0xFF,0xFF,0xC0,0xC0,0x0F,0x0F,0xFF,0xFF,0xF0,0xF0,0x0C,0x04,0xFF,0xFF,0x30,0x10,0x00,0x00,0xFF,0xFF,0x00,0x00,0x03,0x00,0xFF,0x00,0xC0,0x00,0x00,0x00,0xFF,0x00,0x00,0x00,0x03,0x00,0xC3,0x00,0xC0,0x00,0x03,0x00,0xC3,0x00,0xC0,0x00,0x03,0x00,0xC3,0x00,0xC0,0x00,0x0F,0x0F,0xC3,0xC3,0xF0,0xF0 }; /* 12x14 wb=3 */
static const unsigned char spr_goat[] = { 0x00,0x00,0x00,0x00,0x33,0x00,0x00,0x00,0x00,0x00,0x3F,0x00,0x0F,0x05,0xF0,0x50,0xFF,0x55,0x3F,0x15,0xFF,0x55,0xFC,0x54,0xFF,0x55,0xFF,0x55,0xF0,0x70,0x3F,0x15,0xFF,0x55,0xC0,0x40,0x0C,0x04,0x30,0x10,0xC0,0x40,0x0C,0x04,0x30,0x10,0xC0,0x40,0x3C,0x3C,0x3C,0x3C,0xF0,0xF0 }; /* 12x9 wb=3 */
static const unsigned char spr_rock[] = { 0x0F,0x0F,0xF0,0xF0,0x3F,0x35,0xFC,0x5C,0xFF,0xDF,0xFF,0x5F,0xFF,0xF5,0xFF,0x5F,0xFF,0xDF,0xFF,0xF7,0x3F,0x35,0xFC,0x5C,0x0F,0x0F,0xF0,0xF0,0x00,0x00,0x00,0x00 }; /* 8x8 wb=2 */
static const unsigned char spr_treasure[] = { 0x00,0x00,0xF0,0xF0,0x00,0x00,0x03,0x03,0xFC,0x5C,0x00,0x00,0x0F,0x05,0xFF,0x55,0x00,0x00,0x3F,0x1D,0xFF,0xF7,0xC0,0x40,0xFF,0x55,0xFF,0x55,0xF0,0x50,0xFF,0x77,0xFF,0x5D,0xF0,0xD0,0x3F,0x15,0xFF,0x55,0xC0,0x40,0x0F,0x05,0xFF,0x55,0x00,0x00 }; /* 12x8 wb=3 */
static const unsigned char spr_arrow[] = { 0xF0,0x00,0x00,0x00,0x00,0x00,0xFF,0x01,0xFF,0x55,0xFF,0x7F,0xF0,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00 }; /* 12x4 wb=3 */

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

/* ---------------- estado exposto (smoke test le pelo .map) ------- */
int hero_x, hero_y;
int screen_no;                  /* 0 canion, 1 rio, 2 pico */
int level_no;                   /* volta completa = nivel + 1 */
unsigned int score;
int lives;
int hero_state;                 /* 0 livre, 1 na escada */
int jumps_count;
int pushes_count;
int deaths_count;
int screens_cleared;
int treasures_found;
int hazard_speed;               /* passos de perigo por quadro x10 */
int goat_x[NGOAT];
int rock_x[NROCK], rock_y[NROCK], rock_on[NROCK];
int arrow_x[NARROW], arrow_y[NARROW], arrow_on[NARROW];

static unsigned int hi_score;
static int facing;
static int hero_vy;
static int air_vx;
static int grounded;
static int invuln;
static int frame_no;
static int drawn_screen;
static int best_feet;
static int run_anim;
static int rng_state;
static int rock_timer, arrow_timer;
static int goat_feet[NGOAT], goat_min[NGOAT], goat_max[NGOAT];
static int goat_dir[NGOAT], goat_on[NGOAT];
static int rock_vy[NROCK];
static int arrow_dir[NARROW];
static int tre_x[NTRE], tre_feet[NTRE], tre_on[NTRE];
static int goal_x, goal_feet;
static int start_x, start_feet;

/* plataformas por tela: x, largura, pes (y do topo); w=0 encerra */
static const unsigned char plat_data[NSCREEN][MAXPLAT][3] = {
    {   /* 0: o canion */
        {0, 128, 186}, {8, 72, 152}, {48, 72, 118},
        {8, 72, 84}, {40, 64, 50}, {0, 0, 0}, {0, 0, 0}, {0, 0, 0}
    },
    {   /* 1: o rio e as pontes */
        {0, 28, 186}, {100, 28, 186}, {32, 24, 178}, {64, 24, 178},
        {8, 64, 144}, {56, 64, 110}, {8, 64, 76}, {44, 60, 46}
    },
    {   /* 2: o pico */
        {0, 128, 186}, {16, 48, 152}, {64, 48, 118},
        {16, 48, 84}, {52, 44, 50}, {0, 0, 0}, {0, 0, 0}, {0, 0, 0}
    }
};
/* escadas por tela: x, pes de baixo, pes de cima; x=255 encerra */
static const unsigned char lad_data[NSCREEN][MAXLAD][3] = {
    { {16, 186, 152}, {72, 152, 118}, {56, 118, 84},
      {48, 84, 50}, {255, 0, 0} },
    { {16, 186, 144}, {64, 144, 110}, {60, 110, 76},
      {52, 76, 46}, {255, 0, 0} },
    { {24, 186, 152}, {60, 152, 118}, {60, 118, 84},
      {56, 84, 50}, {255, 0, 0} }
};
/* cabras por tela: x inicial, pes, min, max; pes=0 = sem cabra */
static const unsigned char goat_data[NSCREEN][NGOAT][4] = {
    { {40, 152, 12, 66}, {40, 84, 12, 66}, {0, 0, 0, 0} },
    { {36, 144, 12, 58}, {36, 76, 12, 58}, {0, 0, 0, 0} },
    { {90, 186, 70, 112}, {84, 118, 68, 98}, {36, 84, 20, 50} }
};
/* tesouros por tela: x, pes */
static const unsigned char tre_data[NSCREEN][NTRE][2] = {
    { {100, 118}, {16, 84} },
    { {70, 178}, {104, 110} },
    { {20, 152}, {96, 118} }
};
static const unsigned char goal_data[NSCREEN][2] = {
    {88, 50}, {88, 46}, {80, 50}
};

/* save-under: bytes da VRAM sob cada entidade, restaurados ao
 * apagar (desenho incremental rapido, sem repintar o fundo).
 * Slots: 0-2 cabras, 3-5 pedras, 6-7 flechas, 8 heroi. */
#define NSAVE 9
static unsigned char save_mem[292];
static unsigned char *save_buf[NSAVE] = {
    save_mem, save_mem + 36, save_mem + 72,
    save_mem + 108, save_mem + 140, save_mem + 172,
    save_mem + 204, save_mem + 220, save_mem + 236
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

static void setup_screen(void)
{
    int i;
    for (i = 0; i < NGOAT; i++) {
        goat_x[i] = goat_data[screen_no][i][0];
        goat_feet[i] = goat_data[screen_no][i][1];
        goat_min[i] = goat_data[screen_no][i][2];
        goat_max[i] = goat_data[screen_no][i][3];
        goat_dir[i] = 1;
        goat_on[i] = goat_feet[i] > 0;
    }
    for (i = 0; i < NTRE; i++) {
        tre_x[i] = tre_data[screen_no][i][0];
        tre_feet[i] = tre_data[screen_no][i][1];
        tre_on[i] = 1;
    }
    for (i = 0; i < NROCK; i++) {
        rock_on[i] = 0;
        rock_y[i] = -16;
    }
    for (i = 0; i < NARROW; i++) {
        arrow_on[i] = 0;
        arrow_y[i] = -16;
    }
    goal_x = goal_data[screen_no][0];
    goal_feet = goal_data[screen_no][1];
    start_x = 8;
    start_feet = 186;
    best_feet = start_feet;
    rock_timer = 90;
    arrow_timer = 160;
    hazard_speed = 10 + (level_no - 1) * 3 + screen_no;
    if (hazard_speed > 24)
        hazard_speed = 24;
}

/* plataforma sob o centro cx com pes exatamente em feet? */
static int support_at(int cx, int feet)
{
    int i;
    for (i = 0; i < MAXPLAT; i++) {
        int px = plat_data[screen_no][i][0];
        int pw = plat_data[screen_no][i][1];
        int pf = plat_data[screen_no][i][2];
        if (pw == 0)
            break;
        if (pf == feet) {
            if (cx >= px) {
                if (cx < px + pw)
                    return 1;
            }
        }
    }
    return 0;
}

/* ---------------- HUD e cena ---------------- */
static int hud_score, hud_lives, hud_scr, hud_level;

static void draw_hud(int force)
{
    int i;
    if (force) {
        rect_fast(0, 0, 128, HUD_H, COL_BLUE);
        rect_fast(0, HUD_H - 1, 128, 1, COL_GREEN);
        draw_text(2, 2, "PONTOS", COL_GREEN, 1);
        draw_text(2, 8, "TELA", COL_GREEN, 1);
        draw_text(62, 2, "VIDAS", COL_GREEN, 1);
        draw_text(62, 8, "NIVEL", COL_GREEN, 1);
        hud_score = hud_lives = hud_scr = hud_level = -1;
    }
    if ((int)score != hud_score) {
        hud_score = (int)score;
        rect_fast(28, 2, 20, 5, COL_BLUE);
        draw_num(28, 2, score, 5, COL_YELLOW);
        mirror_score();
    }
    if (screen_no != hud_scr) {
        hud_scr = screen_no;
        rect_fast(22, 8, 8, 5, COL_BLUE);
        draw_num(22, 8, screen_no + 1, 1, COL_YELLOW);
        draw_text(28, 8, "DE 3", COL_GREEN, 1);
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
}

/* cena inteira: so na troca de tela (transicao) */
static void draw_scene(void)
{
    int i, x, y;
    draw_hud(1);
    rect_fast(0, HUD_H, 128, 192 - HUD_H, COL_BLUE);     /* ceu */
    /* mesas distantes e paredes do canion */
    rect_fast(0, 34, 22, 158, COL_RED);
    rect_fast(106, 28, 22, 164, COL_RED);
    rect_fast(0, 34, 22, 3, COL_YELLOW);
    rect_fast(106, 28, 22, 3, COL_YELLOW);
    for (y = 52; y < 192; y += 18) {                     /* estratos */
        rect_fast(0, y, 22, 2, COL_YELLOW);
        rect_fast(106, y - 6, 22, 2, COL_YELLOW);
    }
    for (i = 0; i < 5; i++) {                            /* arbustos */
        x = 26 + i * 20;
        rect_fast(x, 180, 8, 6, COL_GREEN);
    }
    if (screen_no == 1) {                                /* o rio */
        rect_fast(24, 182, 80, 10, COL_BLUE);
        for (x = 26; x < 102; x += 8)
            rect_fast(x, 184 + ((x >> 3) & 1) * 4, 5, 1, COL_GREEN);
        rect_fast(24, 180, 80, 2, COL_GREEN);
    }
    /* plataformas e pontes */
    for (i = 0; i < MAXPLAT; i++) {
        int px = plat_data[screen_no][i][0];
        int pw = plat_data[screen_no][i][1];
        int pf = plat_data[screen_no][i][2];
        if (pw == 0)
            break;
        rect_fast(px, pf, pw, 3, COL_YELLOW);
        rect_fast(px, pf + 3, pw, 2, COL_RED);
        for (x = px + 4; x < px + pw - 2; x += 12)
            rect_fast(x, pf + 5, 2, 4, COL_RED);   /* escoras */
    }
    /* escadas */
    for (i = 0; i < MAXLAD; i++) {
        int lx = lad_data[screen_no][i][0];
        int lb = lad_data[screen_no][i][1];
        int lt = lad_data[screen_no][i][2];
        if (lx == 255)
            break;
        rect_fast(lx, lt, 1, lb - lt, COL_GREEN);
        rect_fast(lx + 7, lt, 1, lb - lt, COL_GREEN);
        for (y = lt + 3; y < lb; y += 6)
            rect_fast(lx, y, 8, 1, COL_YELLOW);
    }
    /* tesouros */
    for (i = 0; i < NTRE; i++)
        if (tre_on[i])
            blit_sprite(tre_x[i], tre_feet[i] - 8, 3, 8,
                        spr_treasure, 0);
    /* bandeira e bau do topo */
    rect_fast(goal_x + 8, goal_feet - 18, 2, 18, COL_GREEN);
    rect_fast(goal_x + 10, goal_feet - 18, 8, 5, COL_RED);
    rect_fast(goal_x - 2, goal_feet - 7, 10, 7, COL_YELLOW);
    rect_fast(goal_x - 2, goal_feet - 7, 10, 2, COL_RED);
    drawn_screen = screen_no;
}

/* ---------------- entidades: apagar / desenhar ------------------- */
static void erase_entities(void)
{
    int slot;
    for (slot = NSAVE - 1; slot >= 0; slot--)
        restore_under(slot);
}

static void draw_entities(void)
{
    int i, hx;
    for (i = 0; i < NGOAT; i++)
        if (goat_on[i]) {
            save_under(i, goat_x[i] - 1, goat_feet[i] - 9, 9);
            blit_sprite(goat_x[i], goat_feet[i] - 9, 3, 9,
                        spr_goat, goat_dir[i] < 0);
        }
    for (i = 0; i < NROCK; i++)
        if (rock_on[i]) {
            if (rock_y[i] >= HUD_H) {
                save_under(3 + i, rock_x[i] - 1, rock_y[i], 8);
                blit_sprite(rock_x[i], rock_y[i], 2, 8, spr_rock,
                            (frame_no >> 2) & 1);
            }
        }
    for (i = 0; i < NARROW; i++)
        if (arrow_on[i]) {
            save_under(6 + i, arrow_x[i] - 1, arrow_y[i], 4);
            blit_sprite(arrow_x[i], arrow_y[i], 3, 4, spr_arrow,
                        arrow_dir[i] < 0);
        }
    if (invuln > 0) {
        if ((frame_no >> 2) & 1)
            return;                         /* piscada pos-empurrao */
    }
    hx = hero_x;
    if (hx < 1) hx = 1;
    if (hx > 117) hx = 117;
    save_under(8, hx - 1, hero_y, HERO_H);
    if (hero_state == 1)
        blit_sprite(hx - 1, hero_y, 3, HERO_H, spr_hero_run2,
                    (frame_no >> 3) & 1);
    else if (!grounded)
        blit_sprite(hx - 1, hero_y, 3, HERO_H, spr_hero_run1,
                    facing < 0);
    else if (run_anim) {
        if ((frame_no >> 2) & 1)
            blit_sprite(hx - 1, hero_y, 3, HERO_H, spr_hero_run1,
                        facing < 0);
        else
            blit_sprite(hx - 1, hero_y, 3, HERO_H, spr_hero_run2,
                        facing < 0);
    } else
        blit_sprite(hx - 1, hero_y, 3, HERO_H, spr_hero_run2,
                    facing < 0);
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

/* ---------------- perigos ---------------- */
static void update_goats(void)
{
    int i;
    for (i = 0; i < NGOAT; i++) {
        if (!goat_on[i])
            continue;
        goat_x[i] += goat_dir[i];
        if (goat_x[i] <= goat_min[i]) {
            goat_x[i] = goat_min[i];
            goat_dir[i] = 1;
        }
        if (goat_x[i] >= goat_max[i]) {
            goat_x[i] = goat_max[i];
            goat_dir[i] = -1;
        }
    }
}

static void spawn_rock(void)
{
    int i;
    for (i = 0; i < NROCK; i++)
        if (!rock_on[i]) {
            rock_on[i] = 1;
            rock_x[i] = 14 + rnd(100);
            rock_y[i] = HUD_H;
            rock_vy[i] = 2;
            return;
        }
}

static void spawn_arrow(void)
{
    int i, p;
    for (i = 0; i < NARROW; i++)
        if (!arrow_on[i]) {
            p = 1 + rnd(4);            /* plataforma-alvo */
            if (p >= MAXPLAT)
                p = MAXPLAT - 1;
            if (plat_data[screen_no][p][1] == 0)
                p = 1;
            arrow_on[i] = 1;
            arrow_y[i] = plat_data[screen_no][p][2] - 10;
            if (rnd(2)) {
                arrow_dir[i] = 1;
                arrow_x[i] = 0;
            } else {
                arrow_dir[i] = -1;
                arrow_x[i] = 116;
            }
            sfx_start(7);
            return;
        }
}

static void update_hazards(void)
{
    int i, cx, feet;
    /* ritmo: hazard_speed/10 passos por quadro, em media */
    if ((frame_no * hazard_speed / 10) ==
        ((frame_no - 1) * hazard_speed / 10))
        return;
    update_goats();
    for (i = 0; i < NROCK; i++) {
        if (!rock_on[i])
            continue;
        rock_y[i] += rock_vy[i];
        if ((frame_no & 3) == 0) {
            if (rock_vy[i] < 5)
                rock_vy[i]++;
        }
        cx = rock_x[i] + 4;
        feet = rock_y[i] + 8;
        if (feet >= 192) {
            rock_on[i] = 0;
            sfx_start(5);
        } else {
            int j;
            for (j = 0; j < MAXPLAT; j++) {
                int px = plat_data[screen_no][j][0];
                int pw = plat_data[screen_no][j][1];
                int pf = plat_data[screen_no][j][2];
                if (pw == 0)
                    break;
                if (feet >= pf) {
                    if (feet <= pf + 6) {
                        if (cx >= px) {
                            if (cx < px + pw) {
                                rock_on[i] = 0;
                                sfx_start(5);
                            }
                        }
                    }
                }
            }
        }
    }
    for (i = 0; i < NARROW; i++) {
        if (!arrow_on[i])
            continue;
        arrow_x[i] += arrow_dir[i] * 3;
        if (arrow_x[i] < -10)
            arrow_on[i] = 0;
        if (arrow_x[i] > 126)
            arrow_on[i] = 0;
    }
    if (rock_timer > 0)
        rock_timer--;
    else {
        int base = 170 - (level_no - 1) * 18 - screen_no * 12;
        if (base < 70)
            base = 70;
        rock_timer = base + rnd(60);
        spawn_rock();
    }
    if (arrow_timer > 0)
        arrow_timer--;
    else {
        int base = 260 - (level_no - 1) * 25 - screen_no * 20;
        if (base < 110)
            base = 110;
        arrow_timer = base + rnd(80);
        spawn_arrow();
    }
}

/* ---------------- heroi ----------------
 * devolve: 0 normal, 1 morreu, 2 venceu a tela */
static int ladder_at(int cx, int feet, int going_up)
{
    int i;
    for (i = 0; i < MAXLAD; i++) {
        int lx = lad_data[screen_no][i][0];
        int lb = lad_data[screen_no][i][1];
        int lt = lad_data[screen_no][i][2];
        if (lx == 255)
            break;
        if (cx >= lx - 2) {
            if (cx <= lx + 10) {
                if (going_up) {
                    if (feet == lb)
                        return i;
                } else {
                    if (feet == lt)
                        return i;
                }
            }
        }
    }
    return -1;
}

static int update_hero(int input, int jump_edge)
{
    int cx = hero_x + HERO_W / 2;
    int feet = hero_y + HERO_H;
    int i, lad;
    run_anim = 0;

    if (hero_state == 1) {                      /* na escada */
        lad = -1;
        for (i = 0; i < MAXLAD; i++) {
            if (lad_data[screen_no][i][0] == hero_x + 1)
                lad = i;
        }
        if (lad < 0) {
            hero_state = 0;
            grounded = 0;
            hero_vy = 1;
            return 0;
        }
        if (input & MOVE_UP)
            hero_y -= 2;
        if (input & MOVE_DOWN)
            hero_y += 2;
        feet = hero_y + HERO_H;
        if (feet <= lad_data[screen_no][lad][2]) {
            hero_y = lad_data[screen_no][lad][2] - HERO_H;
            hero_state = 0;
            grounded = 1;
            hero_vy = 0;
        } else if (feet >= lad_data[screen_no][lad][1]) {
            hero_y = lad_data[screen_no][lad][1] - HERO_H;
            hero_state = 0;
            grounded = 1;
            hero_vy = 0;
        } else if (jump_edge) {
            if (input & MOVE_FIRE) {            /* pula da escada */
                hero_state = 0;
                grounded = 0;
                hero_vy = -5;
                air_vx = 0;
                if (input & MOVE_LEFT) air_vx = -2;
                if (input & MOVE_RIGHT) air_vx = 2;
                jumps_count++;
                sfx_start(1);
            }
        } else if (input & (MOVE_LEFT | MOVE_RIGHT)) {
            if (support_at(cx, feet)) {         /* sai de lado */
                hero_state = 0;
                grounded = 1;
                hero_vy = 0;
            }
        }
        return 0;
    }

    /* entrar na escada: cima no pe dela, baixo no topo dela */
    if (grounded) {
        if (input & MOVE_UP) {
            lad = ladder_at(cx, feet, 1);
            if (lad >= 0) {
                hero_state = 1;
                hero_x = lad_data[screen_no][lad][0] - 1;
                hero_y -= 2;
                return 0;
            }
        }
        if (input & MOVE_DOWN) {
            lad = ladder_at(cx, feet, 0);
            if (lad >= 0) {
                hero_state = 1;
                hero_x = lad_data[screen_no][lad][0] - 1;
                hero_y += 2;
                return 0;
            }
        }
    }

    /* horizontal */
    {
        int vx = 0;
        if (input & MOVE_LEFT) { vx = -2; facing = -1; }
        if (input & MOVE_RIGHT) { vx = 2; facing = 1; }
        if (!grounded) {
            if (vx == 0)
                vx = air_vx;
        }
        if (vx != 0) {
            if (grounded)
                run_anim = 1;
        }
        hero_x += vx;
        if (hero_x < 0) hero_x = 0;
        if (hero_x > 118) hero_x = 118;
    }
    cx = hero_x + HERO_W / 2;
    feet = hero_y + HERO_H;

    /* pulo (fora da escada) */
    if (jump_edge) {
        if (grounded) {
            grounded = 0;
            hero_vy = -6;
            air_vx = 0;
            if (input & MOVE_RIGHT) air_vx = 2;
            if (input & MOVE_LEFT) air_vx = -2;
            jumps_count++;
            sfx_start(1);
        }
    }

    if (!grounded) {
        int prev_feet = feet;
        int prev_head = hero_y;
        hero_y += hero_vy;
        if ((frame_no & 1) == 0) {
            if (hero_vy < 6)
                hero_vy++;
        }
        feet = hero_y + HERO_H;
        if (hero_vy >= 0) {                     /* pouso */
            for (i = 0; i < MAXPLAT; i++) {
                int px = plat_data[screen_no][i][0];
                int pw = plat_data[screen_no][i][1];
                int pf = plat_data[screen_no][i][2];
                if (pw == 0)
                    break;
                if (prev_feet <= pf) {
                    if (feet >= pf) {
                        if (cx >= px) {
                            if (cx < px + pw) {
                                hero_y = pf - HERO_H;
                                grounded = 1;
                                hero_vy = 0;
                                air_vx = 0;
                                feet = pf;
                                break;
                            }
                        }
                    }
                }
            }
        } else {                                /* teto da plataforma */
            for (i = 0; i < MAXPLAT; i++) {
                int px = plat_data[screen_no][i][0];
                int pw = plat_data[screen_no][i][1];
                int pf = plat_data[screen_no][i][2];
                if (pw == 0)
                    break;
                if (prev_head >= pf + 5) {
                    if (hero_y < pf + 5) {
                        if (cx >= px) {
                            if (cx < px + pw) {
                                hero_y = pf + 5;
                                hero_vy = 1;
                                break;
                            }
                        }
                    }
                }
            }
        }
    } else {
        if (!support_at(cx, feet)) {            /* saiu da borda */
            grounded = 0;
            hero_vy = 1;
            air_vx = 0;
        }
    }
    feet = hero_y + HERO_H;

    /* rio e queda fora da tela */
    if (screen_no == 1) {
        if (feet >= 188) {
            if (cx >= 24) {
                if (cx < 104)
                    return 1;                   /* caiu no rio */
            }
        }
    }
    if (feet > 196)
        return 1;

    /* pontos por altura: cada patamar novo vale 50 */
    if (feet < best_feet - 30) {
        best_feet = feet;
        add_score(50);
    }

    /* tesouros do caminho */
    for (i = 0; i < NTRE; i++) {
        if (tre_on[i]) {
            if (boxes_overlap(hero_x, hero_y, HERO_W, HERO_H,
                              tre_x[i], tre_feet[i] - 8, 10, 8)) {
                tre_on[i] = 0;
                treasures_found++;
                add_score(200);
                rect_fast(tre_x[i] - 1, tre_feet[i] - 8, 12, 8,
                          COL_BLUE);
                sfx_start(2);
            }
        }
    }

    /* bandeira do topo: venceu a tela */
    if (grounded) {
        if (feet == goal_feet) {
            if (hero_x + HERO_W >= goal_x)
                return 2;
        }
    }

    /* cabras empurram (nao matam direto) */
    if (invuln <= 0) {
        for (i = 0; i < NGOAT; i++) {
            if (goat_on[i]) {
                if (boxes_overlap(hero_x + 1, hero_y + 3,
                                  HERO_W - 2, HERO_H - 3,
                                  goat_x[i] + 1, goat_feet[i] - 9,
                                  10, 9)) {
                    int push = goat_dir[i] * 7;
                    if (hero_x + HERO_W / 2 < goat_x[i] + 6)
                        push = -7;
                    else
                        push = 7;
                    hero_x += push;
                    if (hero_x < 0) hero_x = 0;
                    if (hero_x > 118) hero_x = 118;
                    invuln = 45;
                    pushes_count++;
                    sfx_start(3);
                    break;
                }
            }
        }
    }

    /* pedras e flechas matam */
    if (invuln <= 0) {
        for (i = 0; i < NROCK; i++) {
            if (rock_on[i]) {
                if (boxes_overlap(hero_x + 1, hero_y, HERO_W - 2,
                                  HERO_H, rock_x[i] + 1, rock_y[i],
                                  6, 8))
                    return 1;
            }
        }
        for (i = 0; i < NARROW; i++) {
            if (arrow_on[i]) {
                if (boxes_overlap(hero_x + 1, hero_y + 2,
                                  HERO_W - 2, HERO_H - 4,
                                  arrow_x[i], arrow_y[i], 12, 4))
                    return 1;
            }
        }
    }
    return 0;
}

static void death_animation(void)
{
    int i;
    sfx_start(4);
    for (i = 0; i < 36; i++) {
        erase_entities();
        if (hero_y < 178)
            hero_y++;
        draw_entities();
        sfx_tick(1);
        frame_wait();
        frame_no++;
    }
    sound_off();
}

static void respawn(int keep_best)
{
    int bf = best_feet;
    hero_x = start_x;
    hero_y = start_feet - HERO_H;
    facing = 1;
    hero_vy = 0;
    air_vx = 0;
    grounded = 1;
    hero_state = 0;
    invuln = 90;
    setup_screen();
    if (keep_best) {
        if (bf < best_feet)
            best_feet = bf;     /* altura ja pontuada nao repete */
    }
    draw_scene();
}

/* joga uma partida; devolve quando acabam as vidas */
static void play_game(void)
{
    int prev_input = 0xFFFF;

    score = 0;
    lives = 3;
    level_no = 1;
    screen_no = 0;
    jumps_count = 0;
    pushes_count = 0;
    deaths_count = 0;
    screens_cleared = 0;
    treasures_found = 0;
    rng_state = (int)ticks | 1;
    setup_screen();
    respawn(0);

    while (lives > 0) {
        int input, dt, step, result = 0;
        unsigned int now = ticks;
        static unsigned int last_ticks;
        dt = (int)((now - last_ticks) / 12U);
        last_ticks = now;
        if (dt < 1) dt = 1;
        if (dt > 3) dt = 3;
        frame_no++;

        if (screen_no != drawn_screen) {  /* poke/transicao externa */
            setup_screen();
            draw_scene();
        }
        input = read_input();
        erase_entities();
        for (step = 0; step < dt; step++) {
            int jump_edge = 0;
            if (step == 0) {
                if (input & (MOVE_UP | MOVE_FIRE)) {
                    if (!(prev_input & (MOVE_UP | MOVE_FIRE)))
                        jump_edge = 1;
                }
            }
            if (result == 0)
                result = update_hero(input, jump_edge);
            update_hazards();
            if (invuln > 0)
                invuln--;
        }
        prev_input = input;

        if (result == 2) {                      /* venceu a tela */
            screens_cleared++;
            add_score(500 + (level_no - 1) * 100);
            draw_entities();
            draw_hud(0);
            sfx_start(6);
            {
                int i;
                for (i = 0; i < 50; i++) {
                    sfx_tick(1);
                    frame_wait();
                    frame_no++;
                }
            }
            sound_off();
            screen_no++;
            if (screen_no >= NSCREEN) {
                screen_no = 0;
                level_no++;
            }
            setup_screen();
            respawn(0);
            prev_input = 0xFFFF;
            continue;
        }
        if (result == 1) {                      /* morreu */
            lives--;
            deaths_count++;
            draw_hud(0);
            death_animation();
            if (lives <= 0)
                return;
            respawn(1);
            prev_input = 0xFFFF;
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
    screen_no = 0;
    level_no = 1;
    score = 0;
    lives = 3;
    setup_screen();
    draw_scene();
    rect_fast(0, 0, 128, HUD_H, COL_BLUE);
    rect_fast(16, 14, 96, 54, COL_BLUE);
    draw_text_c(18, "CANYON", COL_RED, 3);
    draw_text_c(16, "CANYON", COL_YELLOW, 3);
    draw_text_c(34, "CLIMBER", COL_RED, 3);
    draw_text_c(32, "CLIMBER", COL_YELLOW, 3);
    draw_text_c(52, "MC-1000", COL_YELLOW, 2);
    hero_x = 26;
    hero_y = 84 - HERO_H;
    facing = 1;
    grounded = 1;
    hero_state = 0;
    invuln = 0;
    run_anim = 1;
    draw_entities();
    rect_fast(0, 132, 128, 48, COL_BLUE);
    draw_text_c(136, "SUBA ATE A BANDEIRA", COL_YELLOW, 1);
    draw_text_c(145, "CABRAS EMPURRAM - CUIDADO", COL_GREEN, 1);
    draw_text_c(154, "PEDRAS E FLECHAS MATAM", COL_GREEN, 1);
    draw_text_c(163, "O P CORRE Q SOBE A DESCE", COL_GREEN, 1);
    if (hi_score > 0) {
        draw_text(30, 172, "RECORDE", COL_GREEN, 1);
        draw_num(62, 172, hi_score, 5, COL_YELLOW);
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
        if ((frame_no & 3) == 0) {      /* anima cabras do titulo */
            erase_entities();
            update_goats();
            draw_entities();
        }
        if ((frame_no & 15) == 0) {
            rect_fast(8, 182, 112, 7, COL_BLUE);
            if ((frame_no >> 4) & 1)
                draw_text_c(183, "M TECLADO - FOGO JOYSTICK",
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
    draw_text(26, 96, "TELAS", COL_GREEN, 1);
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
