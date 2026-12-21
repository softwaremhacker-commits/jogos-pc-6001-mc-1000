/*
 * SUPER BALL MC-1000 - conversao homebrew para o CCE MC-1000
 * ----------------------------------------------------------------
 * Implementacao ORIGINAL, escrita do zero em C (z88dk, alvo
 * +mc1000), inspirada apenas no registro publico do titulo
 * Super Ball do NEC PC-6001 (homebrew, Mode 2/Page 2, 32 KB):
 * o catalogo do conjunto o descreve somente como "acao com
 * bola, pelo titulo", sem regras, telas ou sons documentados
 * localizados. Portanto NAO ha regra original reproduzida:
 * arena, fases, fisica, sprites e sons sao criacao nova para
 * o hardware do MC-1000. Nenhuma ROM foi baixada e nenhum
 * codigo, desenho ou som de terceiros foi copiado.
 * Conjunto "PC 6001 - PL48 + MC 1000".
 * Credito: Preparado por Marcelo Coelho Silva.
 *
 * EXIGE ROM B + expansao PL48 (48 KB): as 36 fases tabeladas,
 * os temas, as musicas e o motor passam dos 16 KB da maquina
 * base (ver README para os tamanhos exatos do build).
 *
 * O jogo: a raquete (movel nos dois eixos) mantem a bola no
 * ar numa arena fechada. A bola apaga as estrelas-alvo, bate
 * nos pinos que a desviam e nao pode cair no ralo nem tocar
 * os espinhos. Alvos em sequencia sem tocar a raquete valem
 * combo multiplicado; o medidor SUPER, cheio, ativa com o
 * fogo uma bola rapida que vale o dobro e quebra espinhos.
 *
 * Motor reaproveitado dos portes provados (Freeway/H.E.R.O./
 * Pitfall!/Canyon Climber MC-1000): modo de jogo do MC-1000
 * (fita -subtype=gaming/TLOAD, pagina 0x0100 reinicializada,
 * placar espelhado, IRQ da ROM nao encadeada), MC6847 CG6
 * 128x192 CSS=0, desenho incremental com save-under, matriz
 * direta pelo AY-3-8910 com reg7 reescrito a cada varredura,
 * modo de entrada escolhido por quem comeca (M = teclado,
 * fogo = joystick; Q e eletricamente o "baixo" do joystick),
 * IRQ propria de 368 Hz e movimento compensado por dt.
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

#define HUD_H       20
#define ARENA_L     6
#define ARENA_R     122
#define ARENA_T     24
#define DRAIN_Y     186
#define NLEVEL      36
#define NTARGET     10
#define NPEG        6
#define NSPIKE      4
#define BALL_W      8
#define TARGET_W    10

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
    {'W', {5,5,5,7,5}}, {'X', {5,5,2,5,5}},
    {'Z', {7,1,2,4,7}},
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
static const unsigned char spr_ball[] = { 0x0F,0x05,0xF0,0x50,0x3F,0x15,0xFC,0x54,0xFF,0x5F,0xFF,0x55,0xFF,0x7F,0xFF,0x55,0xFF,0x55,0xFF,0x55,0xFF,0x55,0xFF,0xF5,0x3F,0x15,0xFC,0x54,0x0F,0x05,0xF0,0x50 }; /* 8x8 wb=2 */
static const unsigned char spr_ball_super[] = { 0x0F,0x0F,0xF0,0xF0,0x3F,0x3F,0xFC,0xFC,0xFF,0xF5,0xFF,0xFF,0xFF,0xD5,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0x5F,0x3F,0x3F,0xFC,0xFC,0x0F,0x0F,0xF0,0xF0 }; /* 8x8 wb=2 */
static const unsigned char spr_star[] = { 0x00,0x00,0xC0,0x40,0x00,0x00,0x00,0x00,0xC0,0x40,0x00,0x00,0x30,0x10,0xC3,0x41,0x00,0x00,0x0F,0x05,0xFF,0x75,0xC0,0x40,0x03,0x01,0xFF,0xFD,0x00,0x00,0x0F,0x05,0xFF,0xFD,0xC0,0x40,0x30,0x10,0xFC,0x74,0x30,0x10,0xC0,0x40,0x30,0x10,0x00,0x00,0x00,0x00,0xCC,0x44,0x00,0x00,0x03,0x01,0x03,0x01,0x00,0x00 }; /* 10x10 wb=3 */
static const unsigned char spr_star_gold[] = { 0x00,0x00,0xC0,0xC0,0x00,0x00,0x00,0x00,0xC0,0xC0,0x00,0x00,0x30,0x30,0xC3,0xC3,0x00,0x00,0x0F,0x0F,0xFF,0xDF,0xC0,0xC0,0x03,0x03,0xFF,0x57,0x00,0x00,0x0F,0x0F,0xFF,0x57,0xC0,0xC0,0x30,0x30,0xFC,0xDC,0x30,0x30,0xC0,0xC0,0x30,0x30,0x00,0x00,0x00,0x00,0xCC,0xCC,0x00,0x00,0x03,0x03,0x03,0x03,0x00,0x00 }; /* 10x10 wb=3 */
static const unsigned char spr_star_red[] = { 0x00,0x00,0xC0,0xC0,0x00,0x00,0x00,0x00,0xC0,0xC0,0x00,0x00,0x30,0x30,0xC3,0xC3,0x00,0x00,0x0F,0x0F,0xFF,0xDF,0xC0,0xC0,0x03,0x03,0xFF,0x57,0x00,0x00,0x0F,0x0F,0xFF,0x57,0xC0,0xC0,0x30,0x30,0xFC,0xDC,0x30,0x30,0xC0,0xC0,0x30,0x30,0x00,0x00,0x00,0x00,0xCC,0xCC,0x00,0x00,0x03,0x03,0x03,0x03,0x00,0x00 }; /* 10x10 wb=3 */
static const unsigned char spr_star_green[] = { 0x00,0x00,0xC0,0x00,0x00,0x00,0x00,0x00,0xC0,0x00,0x00,0x00,0x30,0x00,0xC3,0x00,0x00,0x00,0x0F,0x00,0xFF,0x10,0xC0,0x00,0x03,0x00,0xFF,0x54,0x00,0x00,0x0F,0x00,0xFF,0x54,0xC0,0x00,0x30,0x00,0xFC,0x10,0x30,0x00,0xC0,0x00,0x30,0x00,0x00,0x00,0x00,0x00,0xCC,0x00,0x00,0x00,0x03,0x00,0x03,0x00,0x00,0x00 }; /* 10x10 wb=3 */
static const unsigned char spr_peg[] = { 0x0F,0x00,0xF0,0x00,0x3F,0x05,0xFC,0x50,0xFF,0x1F,0xFF,0xF4,0xFF,0x1D,0xFF,0x74,0xFF,0x1D,0xFF,0x74,0xFF,0x1F,0xFF,0xF4,0x3F,0x05,0xFC,0x50,0x0F,0x00,0xF0,0x00 }; /* 8x8 wb=2 */
static const unsigned char spr_spike[] = { 0xC0,0xC0,0xC0,0xC0,0xC0,0xC0,0xF0,0xF0,0xF0,0xF0,0xF0,0xF0,0xFC,0xFC,0xFC,0xFC,0xFC,0xFC,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xDD,0xFF,0xDD,0xFF,0xDD,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00 }; /* 12x8 wb=3 */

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




#define AY_MIXER 0x5A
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






/* ---------------- som e musica (AY-3-8910) ----------------
 * Canal A: efeitos. Canal B: musica (titulo/introducao/fim).
 * Ruido no canal C: estouro e quebra de espinho.
 * Mixer 0x5A: IOA saida (bit6=1), IOB entrada (bit7=0), tons
 * A e B ligados, tom C desligado, ruido so no C. A varredura
 * da matriz reescreve este mesmo valor no reg7. */
static int sfx_frames;
static int sfx_kind; /*1 raquete 2 alvo 3 pino 4 morte 5 parede
                        6 fase 7 super 8 lancamento 9 vida extra
                        10 espinho quebrado*/
static int sfx_pitch;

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
    if (kind == 1) sfx_frames = 8;
    else if (kind == 2) sfx_frames = 14;
    else if (kind == 3) sfx_frames = 10;
    else if (kind == 4) sfx_frames = 42;
    else if (kind == 5) sfx_frames = 6;
    else if (kind == 6) sfx_frames = 66;
    else if (kind == 7) sfx_frames = 30;
    else if (kind == 8) sfx_frames = 12;
    else if (kind == 9) sfx_frames = 48;
    else sfx_frames = 18;
}

static void sfx_tick(int dt)
{
    int step;
    if (sfx_frames <= 0)
        return;
    sfx_frames -= dt;
    if (sfx_frames <= 0) {
        ay_tone(0, 0, 0);
        ay_noise(16, 0);
        return;
    }
    if (sfx_kind == 1) {
        ay_tone(0, 300 - sfx_frames * 22, 11);         /* raquete */
    } else if (sfx_kind == 2) {
        step = sfx_pitch;
        if (step > 8) step = 8;
        ay_tone(0, 340 - step * 30 - (14 - sfx_frames) * 6, 12);
    } else if (sfx_kind == 3) {
        ay_tone(0, 180 + sfx_frames * 14, 10);         /* pino */
    } else if (sfx_kind == 4) {
        ay_tone(0, 90 + (42 - sfx_frames) * 16, 12);   /* morte */
        ay_noise(8, 7);
    } else if (sfx_kind == 5) {
        ay_tone(0, 420, 8);                            /* parede */
    } else if (sfx_kind == 6) {
        step = (66 - sfx_frames) / 11;
        ay_tone(0, 286 - step * 34, 11);               /* fanfarra */
    } else if (sfx_kind == 7) {
        ay_tone(0, 420 - (30 - sfx_frames) * 11, 12);  /* super */
    } else if (sfx_kind == 8) {
        ay_tone(0, 360 - (12 - sfx_frames) * 20, 10);  /* lance */
    } else if (sfx_kind == 9) {
        step = (48 - sfx_frames) / 12;
        ay_tone(0, 255 - step * 42, 11);               /* vida */
    } else {
        ay_tone(0, 620, 11);                           /* espinho */
        ay_noise(3, 10);
    }
}

/* musicas originais curtas: periodos do AY e duracoes em
 * quadros (30 fps); periodo 0 = pausa. 4 temas de 24 notas. */
static const unsigned int tune_period[4][24] = {
    { 214,170,143,170,127,143,170,214,190,170,160,170,190,0,285,0,214,170,143,170,127,143,127,107 },
    { 285,214,170,143,170,214,190,170,160,127,143,170,190,226,214,0,285,214,170,143,127,143,170,190 },
    { 170,190,214,190,170,170,170,0,190,190,190,0,170,143,143,0,170,190,214,190,170,170,170,170 },
    { 254,285,320,339,381,339,320,381,428,381,339,428,381,0,0,0,508,428,339,254,285,320,339,381 },
};
static const unsigned char tune_dur[4][24] = {
    { 9,9,9,9,9,9,9,9,9,9,9,9,9,9,9,9,9,9,9,9,9,9,9,9 },
    { 9,9,9,9,9,9,9,9,9,9,9,9,9,9,9,9,9,9,9,9,9,9,9,9 },
    { 9,9,9,9,9,9,9,9,9,9,9,9,9,9,9,9,9,9,9,9,9,9,9,9 },
    { 9,9,9,9,9,9,9,9,9,9,9,9,9,9,9,9,9,9,9,9,9,9,9,9 },
};

static int music_tune;
static int music_note;
static int music_timer;
static int music_on;
static int music_loop;

static void music_start(int tune, int loop)
{
    music_tune = tune;
    music_note = 0;
    music_timer = 0;
    music_on = 1;
    music_loop = loop;
}

static void music_stop(void)
{
    music_on = 0;
    ay_tone(1, 0, 0);
}

static void music_tick(int dt)
{
    int period;
    if (!music_on)
        return;
    music_timer -= dt;
    if (music_timer > 0)
        return;
    if (music_note >= 24) {
        if (music_loop) {
            music_note = 0;
        } else {
            music_stop();
            return;
        }
    }
    period = tune_period[music_tune][music_note];
    music_timer = tune_dur[music_tune][music_note];
    music_note++;
    if (period > 0)
        ay_tone(1, period, 9);
    else
        ay_tone(1, 0, 0);
}

/* ---------------- estado exposto (smoke test le pelo.map) --- */
int paddle_x, paddle_y;
int ball_x, ball_y;
int ball_vx8, ball_vy8;         /* velocidade em 1/8 px/quadro */
int ball_state;                 /* 0 presa, 1 em jogo, 2 estourando */
int level_no;                   /* 1..36 */
int loop_no;                    /* voltas completas apos a fase 36 */
unsigned int score;
int lives;
int targets_left;
int targets_hit;
int combo;
int super_meter;                /* 0..8; SUPER custa 4 */
int super_on;                   /* quadros restantes do SUPER */
int bounces_count;
int launches_count;
int peg_hits;
int spikes_smashed;
int deaths_count;
int levels_cleared;
int extra_lives;
int time_left;                  /* segundos da fase */
int target_x[NTARGET], target_y[NTARGET], target_on[NTARGET];
int peg_x[NPEG], peg_y[NPEG];
int spike_x[NSPIKE], spike_y[NSPIKE], spike_on[NSPIKE];

static unsigned int hi_score;
static unsigned int next_extra;
static int ball_bx8, ball_by8;  /* posicao em 1/8 de pixel */
static int paddle_w;
static int paddle_vx, paddle_vy;
static int frame_no;
static int drawn_level;
static int rng_state;
static int launch_dir;
static int golden_idx;
static int moving_targets;
static int theme_no;
static int tier_no;
static int peg_cool;
static int wall_cool;
static int time_frames;
static int spark_x, spark_y, spark_timer;
static int title_ball_vx, title_ball_vy;

/* 36 fases originais tabeladas: alvos, pinos, espinhos e
 * parametros (tema, largura da raquete, tempo, alvos moveis) */
static const unsigned char level_targets[NLEVEL][NTARGET][2] = {
    { {17,36}, {38,39}, {55,36}, {79,33}, {102,34}, {15,62}, {34,60}, {60,60}, {79,64}, {102,60} },
    { {8,78}, {15,62}, {24,46}, {31,36}, {49,36}, {66,35}, {80,41}, {93,50}, {107,59}, {108,76} },
    { {15,42}, {23,73}, {32,37}, {48,76}, {58,38}, {64,74}, {80,42}, {90,71}, {100,40}, {108,72} },
    { {57,28}, {37,49}, {82,44}, {16,64}, {56,66}, {102,62}, {35,85}, {79,86}, {61,99}, {59,118} },
    { {14,37}, {16,87}, {34,38}, {37,87}, {56,37}, {58,87}, {79,39}, {78,84}, {101,35}, {99,83} },
    { {58,28}, {56,55}, {59,75}, {61,95}, {31,66}, {91,66}, {17,32}, {102,31}, {12,101}, {102,100} },
    { {104,66}, {94,89}, {73,102}, {42,99}, {26,88}, {15,67}, {22,45}, {43,31}, {72,29}, {92,41} },
    { {10,106}, {23,94}, {34,89}, {46,83}, {57,72}, {62,65}, {76,59}, {85,46}, {101,41}, {108,33} },
    { {106,33}, {15,59}, {106,58}, {17,34}, {61,55}, {102,105}, {84,33}, {62,37}, {83,107}, {87,60} },
    { {10,59}, {66,57}, {14,43}, {70,43}, {31,36}, {87,31}, {50,42}, {102,39}, {54,60}, {108,58} },
    { {16,37}, {35,33}, {58,38}, {79,38}, {99,39}, {14,60}, {38,59}, {59,65}, {77,61}, {105,62} },
    { {8,80}, {13,59}, {25,51}, {35,37}, {50,31}, {68,36}, {79,39}, {94,47}, {106,60}, {108,80} },
    { {14,38}, {23,76}, {34,41}, {42,76}, {56,41}, {69,73}, {81,41}, {89,72}, {100,39}, {108,76} },
    { {56,30}, {41,44}, {79,43}, {16,62}, {56,63}, {102,61}, {39,83}, {78,85}, {62,101}, {59,119} },
    { {12,38}, {16,85}, {34,35}, {38,83}, {56,39}, {59,86}, {81,41}, {79,85}, {100,36}, {105,86} },
    { {58,32}, {56,54}, {60,72}, {56,94}, {32,61}, {91,66}, {15,31}, {102,32}, {11,99}, {101,100} },
    { {102,69}, {92,89}, {70,97}, {44,97}, {24,88}, {15,67}, {21,44}, {45,29}, {73,30}, {97,45} },
    { {11,104}, {22,93}, {30,90}, {46,82}, {51,70}, {63,63}, {78,56}, {87,49}, {95,39}, {107,29} },
    { {63,32}, {65,84}, {36,61}, {14,85}, {87,104}, {88,34}, {104,55}, {104,82}, {85,59}, {38,34} },
    { {11,60}, {67,60}, {19,43}, {68,39}, {29,33}, {84,37}, {50,44}, {100,38}, {53,61}, {105,59} },
    { {16,34}, {38,38}, {56,33}, {81,38}, {99,37}, {15,61}, {33,65}, {60,63}, {83,59}, {104,64} },
    { {12,77}, {16,65}, {20,52}, {37,36}, {47,32}, {64,34}, {85,40}, {94,52}, {106,63}, {104,77} },
    { {15,38}, {22,76}, {34,38}, {44,71}, {53,37}, {70,75}, {79,41}, {91,76}, {102,43}, {108,73} },
    { {59,28}, {41,43}, {78,48}, {17,66}, {56,62}, {101,66}, {41,87}, {82,83}, {58,99}, {60,119} },
    { {15,40}, {14,83}, {34,41}, {38,85}, {56,40}, {56,88}, {81,41}, {83,86}, {100,40}, {102,87} },
    { {57,28}, {56,54}, {61,71}, {59,96}, {32,60}, {89,66}, {14,35}, {107,33}, {16,101}, {105,98} },
    { {106,64}, {91,86}, {75,99}, {44,102}, {20,84}, {13,65}, {21,46}, {45,33}, {72,32}, {93,43} },
    { {8,103}, {19,98}, {33,88}, {42,81}, {55,70}, {63,65}, {79,59}, {85,50}, {101,37}, {108,32} },
    { {60,37}, {12,85}, {12,104}, {89,37}, {105,80}, {12,58}, {62,55}, {36,85}, {63,106}, {105,56} },
    { {8,61}, {67,61}, {18,44}, {67,38}, {29,32}, {83,33}, {47,40}, {99,44}, {55,60}, {105,58} },
    { {11,34}, {36,37}, {58,34}, {80,34}, {99,37}, {17,59}, {35,63}, {57,59}, {78,62}, {105,59} },
    { {9,77}, {13,61}, {22,52}, {37,36}, {50,31}, {67,33}, {85,37}, {92,47}, {103,62}, {105,75} },
    { {9,38}, {20,74}, {31,43}, {48,77}, {57,43}, {69,71}, {81,39}, {87,73}, {103,40}, {108,77} },
    { {61,31}, {38,48}, {83,49}, {20,61}, {58,63}, {100,61}, {37,81}, {77,87}, {62,104}, {62,120} },
    { {11,40}, {16,86}, {35,40}, {38,89}, {61,39}, {61,86}, {77,39}, {80,89}, {105,36}, {102,87} },
    { {58,31}, {59,53}, {56,77}, {60,94}, {27,65}, {91,65}, {16,32}, {101,32}, {15,98}, {104,99} },
};
static const unsigned char level_pegs[NLEVEL][NPEG][2] = {
    { {41,90}, {62,102}, {26,108}, {74,128}, {100,131}, {94,96} },
    { {21,121}, {53,71}, {64,95}, {81,123}, {39,100}, {47,53} },
    { {17,104}, {49,92}, {26,135}, {42,54}, {85,114}, {90,135} },
    { {36,115}, {12,119}, {107,91}, {103,109}, {21,137}, {78,135} },
    { {48,110}, {54,55}, {108,119}, {75,66}, {26,62}, {67,129} },
    { {90,119}, {41,118}, {15,130}, {93,47}, {16,82}, {78,137} },
    { {75,120}, {91,138}, {67,72}, {12,106}, {47,136}, {53,116} },
    { {71,136}, {16,137}, {86,100}, {42,112}, {97,72}, {108,125} },
    { {16,101}, {21,138}, {41,110}, {94,89}, {64,102}, {32,60} },
    { {16,132}, {102,80}, {63,122}, {20,83}, {94,99}, {92,132} },
    { {58,89}, {13,105}, {55,115}, {37,85}, {85,118}, {64,137} },
    { {54,138}, {82,136}, {35,87}, {55,71}, {67,115}, {107,105} },
    { {93,109}, {26,130}, {38,104}, {62,110}, {63,133}, {101,135} },
    { {72,63}, {21,99}, {33,127}, {108,135}, {108,79}, {92,103} },
    { {37,65}, {32,117}, {57,121}, {107,117}, {65,67}, {107,65} },
    { {75,46}, {35,106}, {85,90}, {35,124}, {15,137}, {85,118} },
    { {104,132}, {92,109}, {108,89}, {24,135}, {65,62}, {71,126} },
    { {105,116}, {89,87}, {61,107}, {22,71}, {31,113}, {43,47} },
    { {13,50}, {80,126}, {13,109}, {107,113}, {65,100}, {33,95} },
    { {37,103}, {108,109}, {59,90}, {108,79}, {62,108}, {83,110} },
    { {82,102}, {29,133}, {61,124}, {89,135}, {40,85}, {29,113} },
    { {64,118}, {98,103}, {17,130}, {43,66}, {44,134}, {74,79} },
    { {83,110}, {60,98}, {23,54}, {32,123}, {67,130}, {14,98} },
    { {16,113}, {12,88}, {88,101}, {103,49}, {79,132}, {36,106} },
    { {81,135}, {41,123}, {84,110}, {31,66}, {13,128}, {19,104} },
    { {29,127}, {30,44}, {85,121}, {83,92}, {30,85}, {64,112} },
    { {46,118}, {79,130}, {26,133}, {71,73}, {40,56}, {12,108} },
    { {92,105}, {63,116}, {65,89}, {97,80}, {32,46}, {40,132} },
    { {32,122}, {94,116}, {84,90}, {32,69}, {78,63}, {65,135} },
    { {62,121}, {73,77}, {94,129}, {16,123}, {60,100}, {82,106} },
    { {33,93}, {71,119}, {108,100}, {57,77}, {84,79}, {36,137} },
    { {42,138}, {96,96}, {53,95}, {77,135}, {26,114}, {76,101} },
    { {71,126}, {38,61}, {34,109}, {97,134}, {103,98}, {62,93} },
    { {42,106}, {89,118}, {77,136}, {36,133}, {20,87}, {96,82} },
    { {55,56}, {101,58}, {30,61}, {51,130}, {12,115}, {93,115} },
    { {17,138}, {40,113}, {87,117}, {14,115}, {43,47}, {101,82} },
};
static const unsigned char level_spikes[NLEVEL][NSPIKE][2] = {
    { {10,149}, {95,114}, {255,0}, {255,0} },
    { {62,115}, {89,102}, {255,0}, {255,0} },
    { {78,96}, {47,113}, {255,0}, {255,0} },
    { {78,116}, {103,132}, {255,0}, {255,0} },
    { {86,112}, {34,130}, {255,0}, {255,0} },
    { {24,150}, {72,114}, {255,0}, {255,0} },
    { {22,142}, {95,106}, {255,0}, {255,0} },
    { {87,120}, {64,97}, {255,0}, {255,0} },
    { {102,135}, {23,117}, {255,0}, {255,0} },
    { {26,148}, {68,106}, {255,0}, {255,0} },
    { {97,101}, {85,149}, {255,0}, {255,0} },
    { {26,121}, {11,144}, {255,0}, {255,0} },
    { {15,146}, {17,99}, {255,0}, {255,0} },
    { {41,99}, {34,145}, {86,133}, {255,0} },
    { {77,116}, {93,141}, {35,143}, {255,0} },
    { {60,114}, {90,141}, {36,149}, {255,0} },
    { {23,110}, {48,114}, {104,148}, {255,0} },
    { {93,138}, {31,145}, {10,123}, {255,0} },
    { {102,146}, {102,129}, {21,144}, {255,0} },
    { {19,142}, {91,135}, {13,107}, {255,0} },
    { {85,118}, {32,150}, {62,96}, {255,0} },
    { {28,104}, {76,100}, {97,123}, {255,0} },
    { {92,149}, {95,133}, {35,97}, {255,0} },
    { {12,143}, {37,134}, {97,124}, {255,0} },
    { {104,132}, {55,104}, {26,148}, {104,112} },
    { {100,143}, {10,126}, {16,145}, {37,102} },
    { {101,147}, {103,116}, {15,150}, {255,0} },
    { {91,125}, {15,150}, {26,115}, {95,144} },
    { {103,98}, {10,140}, {104,133}, {42,104} },
    { {93,146}, {30,143}, {102,103}, {40,109} },
    { {15,147}, {90,102}, {54,103}, {93,126} },
    { {95,138}, {27,96}, {90,118}, {22,145} },
    { {26,140}, {80,102}, {92,150}, {104,118} },
    { {17,135}, {10,117}, {100,137}, {102,101} },
    { {58,112}, {99,143}, {24,133}, {32,113} },
    { {37,141}, {100,148}, {59,112}, {40,96} },
};
static const unsigned char level_params[NLEVEL][4] = {
    {0,30,105,0},
    {1,30,105,0},
    {2,30,105,0},
    {3,30,105,0},
    {4,30,105,0},
    {5,30,105,0},
    {0,28,97,1},
    {1,28,97,0},
    {2,28,97,1},
    {3,28,97,0},
    {4,28,97,1},
    {5,28,97,0},
    {0,26,89,1},
    {1,26,89,0},
    {2,26,89,1},
    {3,26,89,0},
    {4,26,89,1},
    {5,26,89,0},
    {0,24,81,1},
    {1,24,81,0},
    {2,24,81,1},
    {3,24,81,0},
    {4,24,81,1},
    {5,24,81,0},
    {0,22,73,1},
    {1,22,73,0},
    {2,22,73,1},
    {3,22,73,0},
    {4,22,73,1},
    {5,22,73,0},
    {0,20,65,1},
    {1,20,65,0},
    {2,20,65,1},
    {3,20,65,0},
    {4,20,65,1},
    {5,20,65,0},
};
static const char *level_names[NLEVEL] = {
    "PRIMEIRO QUICANTE", "FILEIRAS DO CEU",
    "ARCO IRIS", "ZIGUEZAGUE",
    "DIAMANTE", "COLUNAS",
    "CRUZ DO SUL", "ANEL DE ESTRELAS",
    "CHUVA FINA", "ESCADARIA",
    "ESPELHO", "CORACAO",
    "PIRAMIDE", "VALE FUNDO",
    "TORRES", "LABIRINTO LEVE",
    "COMETA", "ORBITA",
    "PONTE AEREA", "CACHOEIRA",
    "ESPIRAL", "FORTALEZA",
    "JARDIM SUSPENSO", "TEMPESTADE",
    "ECLIPSE", "CATEDRAL",
    "VORTICE", "ARQUIPELAGO",
    "MONTANHA RUSSA", "GALAXIA",
    "LABIRINTO DURO", "ANEL FINAL",
    "CEU DE ESPINHOS", "DANCA DAS BOLAS",
    "PENULTIMA ARENA", "A SUPER ARENA",
};


/* temas: fundo, parede, detalhe, alvo (cores CSS=0) */
static const unsigned char theme_data[6][4] = {
    {COL_BLUE,  COL_GREEN,  COL_YELLOW, COL_YELLOW},
    {COL_GREEN, COL_BLUE,   COL_YELLOW, COL_RED},
    {COL_BLUE,  COL_RED,    COL_GREEN,  COL_YELLOW},
    {COL_RED,   COL_YELLOW, COL_BLUE,   COL_GREEN},
    {COL_GREEN, COL_RED,    COL_BLUE,   COL_YELLOW},
    {COL_BLUE,  COL_YELLOW, COL_RED,    COL_GREEN}
};

static int theme_bg(void) { return theme_data[theme_no][0]; }
static int theme_wall(void) { return theme_data[theme_no][1]; }
static int theme_accent(void) { return theme_data[theme_no][2]; }
static int theme_target(void) { return theme_data[theme_no][3]; }

static int rnd(int n)
{
    rng_state = rng_state * 25173 + 13849;
    return ((rng_state >> 8) & 0x7FFF) % n;
}

static void mirror_score(void)
{
    *(volatile unsigned char *)0x0123 =
        (unsigned char)(score / 100 > 255 ? 255 : score / 100);
    *(volatile unsigned char *)0x0124 =
        (unsigned char)(hi_score / 100 > 255 ? 255 : hi_score / 100);
}

static void add_score(int points)
{
    score = (unsigned int)((int)score + points);
    if (score > 60000U)
        score = 60000U;
    while (score >= next_extra) {
        next_extra += 5000U;
        if (lives < 6) {
            lives++;
            extra_lives++;
            sfx_start(9);
        }
    }
    mirror_score();
}

/* save-under generico: bytes da VRAM sob cada entidade,
 * restaurados ao apagar (desenho incremental, sem repintar
 * a cena). Slots: 0 bola, 1 raquete, 2..11 alvos, 12 faisca. */
#define NSAVE 13
static unsigned char save_mem[760];
static unsigned char *save_buf[NSAVE] = {
    save_mem, save_mem + 64, save_mem + 136, save_mem + 184,
    save_mem + 232, save_mem + 280, save_mem + 328,
    save_mem + 376, save_mem + 424, save_mem + 472,
    save_mem + 520, save_mem + 568, save_mem + 616
};
static unsigned char save_bx[NSAVE], save_y[NSAVE], save_h[NSAVE],
                     save_wb[NSAVE], save_on[NSAVE];

static void save_under(int slot, int x, int y, int wb, int h)
{
    int bx = x >> 2, r;
    unsigned char *dst = save_buf[slot];
    const unsigned char *src;
    if (bx < 0) bx = 0;
    if (bx + wb > 32) bx = 32 - wb;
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
    int r;
    unsigned char *dst;
    const unsigned char *src = save_buf[slot];
    if (!save_on[slot])
        return;
    save_on[slot] = 0;
    dst = (unsigned char *)(0x8000 + save_y[slot] * 32 +
                            save_bx[slot]);
    for (r = 0; r < save_h[slot]; r++, dst += 32, src += save_wb[slot])
        memcpy(dst, src, save_wb[slot]);
}

static void erase_entities(void)
{
    int slot;
    for (slot = NSAVE - 1; slot >= 0; slot--)
        restore_under(slot);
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

/* ---------------- fase, HUD e cena ---------------- */
static void setup_level(void)
{
    int i;
    int li = level_no - 1;
    theme_no = level_params[li][0];
    paddle_w = level_params[li][1];
    time_left = level_params[li][2];
    moving_targets = level_params[li][3];
    tier_no = li / 6;
    targets_left = NTARGET;
    golden_idx = li % NTARGET;
    for (i = 0; i < NTARGET; i++) {
        target_x[i] = level_targets[li][i][0];
        target_y[i] = level_targets[li][i][1];
        target_on[i] = 1;
    }
    for (i = 0; i < NPEG; i++) {
        peg_x[i] = level_pegs[li][i][0];
        peg_y[i] = level_pegs[li][i][1];
    }
    for (i = 0; i < NSPIKE; i++) {
        spike_x[i] = level_spikes[li][i][0];
        spike_y[i] = level_spikes[li][i][1];
        spike_on[i] = 0;
        if (spike_x[i] != 255)
            spike_on[i] = 1;
    }
    paddle_x = 64 - paddle_w / 2;
    paddle_y = 172;
    paddle_vx = 0;
    paddle_vy = 0;
    ball_state = 0;
    ball_vx8 = 0;
    ball_vy8 = 0;
    combo = 0;
    super_on = 0;
    peg_cool = 0;
    wall_cool = 0;
    time_frames = 0;
    spark_timer = 0;
    ball_x = paddle_x + paddle_w / 2 - 4;
    ball_y = paddle_y - BALL_W;
    ball_bx8 = ball_x * 8;
    ball_by8 = ball_y * 8;
}

static int hud_score, hud_lives, hud_level, hud_targets,
           hud_time, hud_meter, hud_super;

static void draw_hud(int force)
{
    int i;
    if (force) {
        rect_fast(0, 0, 128, HUD_H, COL_BLUE);
        rect_fast(0, HUD_H - 1, 128, 1, COL_GREEN);
        draw_text(2, 2, "PONTOS", COL_GREEN, 1);
        draw_text(58, 2, "VIDAS", COL_GREEN, 1);
        draw_text(2, 11, "FASE", COL_GREEN, 1);
        draw_text(38, 11, "ALVOS", COL_GREEN, 1);
        draw_text(76, 11, "TEMPO", COL_GREEN, 1);
        draw_text(108, 2, "S", COL_GREEN, 1);
        hud_score = hud_lives = hud_level = hud_targets = -1;
        hud_time = hud_meter = hud_super = -1;
    }
    if ((int)score != hud_score) {
        hud_score = (int)score;
        rect_fast(28, 2, 20, 5, COL_BLUE);
        draw_num(28, 2, score, 5, COL_YELLOW);
        mirror_score();
    }
    if (lives != hud_lives) {
        hud_lives = lives;
        rect_fast(80, 1, 26, 6, COL_BLUE);
        for (i = 0; i < lives; i++) {
            if (i < 6) {
                rect_fast(80 + i * 5, 2, 4, 4, COL_YELLOW);
                rect_fast(81 + i * 5, 3, 2, 2, COL_RED);
            }
        }
    }
    if (level_no != hud_level) {
        hud_level = level_no;
        rect_fast(20, 11, 10, 5, COL_BLUE);
        draw_num(20, 11, (unsigned int)level_no, 2, COL_YELLOW);
    }
    if (targets_left != hud_targets) {
        hud_targets = targets_left;
        rect_fast(60, 11, 10, 5, COL_BLUE);
        draw_num(60, 11, (unsigned int)targets_left, 2, COL_YELLOW);
    }
    if (time_left != hud_time) {
        hud_time = time_left;
        rect_fast(98, 11, 14, 5, COL_BLUE);
        draw_num(98, 11, (unsigned int)time_left, 3,
                 time_left <= 10 ? COL_RED : COL_YELLOW);
    }
    if (super_meter != hud_meter) {
        hud_meter = super_meter;
        rect_fast(113, 2, 14, 5, COL_BLUE);
        rect_fast(113, 2, 14, 1, COL_GREEN);
        rect_fast(113, 6, 14, 1, COL_GREEN);
        if (super_meter > 0)
            rect_fast(113, 3, super_meter * 14 / 8, 3,
                      super_meter >= 4 ? COL_RED : COL_YELLOW);
    }
    if ((super_on > 0) != (hud_super > 0)) {
        hud_super = super_on;
        rect_fast(104, 11, 24, 5, COL_BLUE);
        if (super_on > 0)
            draw_text(104, 11, "SUPER", COL_RED, 1);
    }
}

static void draw_target_sprite(int i)
{
    if (i == golden_idx)
        blit_sprite(target_x[i], target_y[i], 3, 10,
                    spr_star_gold, 0);
    else if (theme_target() == COL_RED)
        blit_sprite(target_x[i], target_y[i], 3, 10,
                    spr_star_red, 0);
    else if (theme_target() == COL_GREEN)
        blit_sprite(target_x[i], target_y[i], 3, 10,
                    spr_star_green, 0);
    else
        blit_sprite(target_x[i], target_y[i], 3, 10,
                    spr_star, 0);
}

/* cena inteira: so na troca de fase (transicao) */
static void draw_scene(void)
{
    int i, x, y;
    int bg = theme_bg();
    draw_hud(1);
    rect_fast(0, HUD_H, 128, 192 - HUD_H, bg);
    /* paredes, teto e ralo */
    rect_fast(0, HUD_H, ARENA_L, 192 - HUD_H, theme_wall());
    rect_fast(ARENA_R, HUD_H, 128 - ARENA_R, 192 - HUD_H,
              theme_wall());
    rect_fast(0, HUD_H, 128, ARENA_T - HUD_H, theme_wall());
    rect_fast(0, 188, 128, 4, theme_wall());
    for (x = 10; x < 120; x += 8) {             /* setas do ralo */
        plot(x, 189, COL_RED);
        plot(x + 1, 190, COL_RED);
        plot(x + 2, 189, COL_RED);
    }
    for (y = 32; y < 184; y += 16) {            /* rebites */
        rect_fast(2, y, 2, 2, theme_accent());
        rect_fast(124, y, 2, 2, theme_accent());
    }
    /* estrelas de fundo, padrao proprio de cada fase */
    rng_state = 1234 + level_no * 777;
    for (i = 0; i < 42; i++) {
        x = ARENA_L + 2 + rnd(112);
        y = ARENA_T + 2 + rnd(150);
        plot(x, y, theme_accent());
    }
    /* pinos fixos */
    for (i = 0; i < NPEG; i++)
        if (peg_x[i] != 255)
            blit_sprite(peg_x[i], peg_y[i], 2, 8, spr_peg, 0);
    /* espinhos */
    for (i = 0; i < NSPIKE; i++)
        if (spike_on[i])
            blit_sprite(spike_x[i], spike_y[i], 3, 8, spr_spike, 0);
    /* alvos estaticos fazem parte da cena (desenho incremental:
     * so bola, raquete, faisca e alvos moveis sao redesenhados
     * a cada quadro; o save-under deles restaura os alvos) */
    if (!moving_targets) {
        for (i = 0; i < NTARGET; i++)
            if (target_on[i])
                draw_target_sprite(i);
    }
    drawn_level = level_no;
}

/* ---------------- entidades: desenhar ---------------- */
static void draw_entities(void)
{
    int i;
    /* fase 1: guardar o fundo sob TODAS as entidades antes de
     * desenhar qualquer uma (bola e raquete se sobrepoem; se o
     * save-under fosse entrelacado com o desenho, uma entidade
     * capturaria a outra e a restauraria como rastro) */
    if (moving_targets) {
        for (i = 0; i < NTARGET; i++)
            if (target_on[i])
                save_under(2 + i, target_x[i] - 2,
                           target_y[i] - 1, 4, 12);
    }
    save_under(1, paddle_x - 2, paddle_y - 1, 9, 8);
    if (spark_timer > 0)
        save_under(12, spark_x - 6, spark_y - 6, 4, 12);
    if (ball_state != 2)
        save_under(0, ball_x - 4, ball_y - 4, 4, 16);
    /* fase 2: desenhar */
    if (moving_targets) {
        for (i = 0; i < NTARGET; i++)
            if (target_on[i])
                draw_target_sprite(i);
    }
    /* raquete */
    rect_fast(paddle_x, paddle_y, paddle_w, 5, COL_GREEN);
    rect_fast(paddle_x, paddle_y, paddle_w, 2, COL_YELLOW);
    rect_fast(paddle_x, paddle_y, 3, 5, COL_RED);
    rect_fast(paddle_x + paddle_w - 3, paddle_y, 3, 5, COL_RED);
    if (super_meter >= 4) {
        if ((frame_no >> 2) & 1)
            rect_fast(paddle_x + paddle_w / 2 - 2, paddle_y + 2,
                      4, 2, COL_RED);
    }
    /* faisca de alvo apagado */
    if (spark_timer > 0) {
        plot(spark_x - 5, spark_y, COL_YELLOW);
        plot(spark_x + 5, spark_y, COL_YELLOW);
        plot(spark_x, spark_y - 5, COL_YELLOW);
        plot(spark_x, spark_y + 5, COL_YELLOW);
        plot(spark_x - 4, spark_y - 4, COL_RED);
        plot(spark_x + 4, spark_y + 4, COL_RED);
    }
    /* bola (com margem no save-under para o rastro do SUPER) */
    if (ball_state != 2) {
        if (super_on > 0) {
            plot(ball_x - 3, ball_y + 3, COL_RED);
            plot(ball_x + 10, ball_y + 3, COL_RED);
            plot(ball_x + 3, ball_y - 3, COL_YELLOW);
            plot(ball_x + 3, ball_y + 10, COL_YELLOW);
            blit_sprite(ball_x, ball_y, 2, 8, spr_ball_super, 0);
        } else {
            blit_sprite(ball_x, ball_y, 2, 8, spr_ball, 0);
        }
    }
}
/* ---------------- fisica e regras ----------------
 * devolve: 0 normal, 1 perdeu a bola, 2 fase completa */
static int clamp_int(int v, int lo, int hi)
{
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

static void charge_super(int amount)
{
    super_meter += amount;
    if (super_meter > 8)
        super_meter = 8;
}

static int update_play(int input, int fire_edge)
{
    int i;
    int prev_bottom;
    int center;
    int offset;

    /* raquete nos dois eixos */
    paddle_vx = 0;
    paddle_vy = 0;
    if (input & MOVE_LEFT) paddle_vx = -3;
    if (input & MOVE_RIGHT) paddle_vx = 3;
    if (input & MOVE_UP) paddle_vy = -2;
    if (input & MOVE_DOWN) paddle_vy = 2;
    paddle_x = clamp_int(paddle_x + paddle_vx, ARENA_L,
                         ARENA_R - paddle_w);
    paddle_y = clamp_int(paddle_y + paddle_vy, 146, 180);

    if (peg_cool > 0) peg_cool--;
    if (wall_cool > 0) wall_cool--;
    if (spark_timer > 0) spark_timer--;
    if (super_on > 0) super_on--;

    /* alvos moveis oscilam na horizontal */
    if (moving_targets) {
        int li = level_no - 1;
        for (i = 0; i < NTARGET; i++) {
            int phase;
            int tri;
            if (!target_on[i])
                continue;
            phase = ((frame_no >> 2) + i * 3) & 15;
            tri = phase;
            if (tri > 8) tri = 16 - tri;
            target_x[i] = level_targets[li][i][0] + tri - 4;
            target_x[i] = clamp_int(target_x[i], ARENA_L + 1,
                                    ARENA_R - TARGET_W - 1);
        }
    }

    if (ball_state == 0) {                      /* bola presa */
        ball_x = paddle_x + paddle_w / 2 - 4;
        ball_y = paddle_y - BALL_W;
        ball_bx8 = ball_x * 8;
        ball_by8 = ball_y * 8;
        if (fire_edge) {
            ball_state = 1;
            launches_count++;
            ball_vy8 = -62 - tier_no * 2;
            if (paddle_vx != 0)
                ball_vx8 = paddle_vx * 7;
            else {
                launch_dir = -launch_dir;
                ball_vx8 = launch_dir * 18;
            }
            sfx_start(8);
        }
        return 0;
    }
    if (ball_state != 1)
        return 0;

    /* SUPER: fogo em jogo, com medidor de pelo menos 4 */
    if (fire_edge) {
        if (super_on <= 0) {
            if (super_meter >= 4) {
                super_meter -= 4;
                super_on = 180;
                sfx_start(7);
            }
        }
    }

    /* relogio da fase (so com a bola em jogo) */
    time_frames++;
    if (time_frames >= 30) {
        time_frames = 0;
        time_left--;
        if (time_left <= 0) {
            time_left = 0;
            return 1;                           /* tempo esgotado */
        }
    }

    prev_bottom = ball_y + BALL_W;
    ball_vy8 += 2;                              /* gravidade */
    if (ball_vy8 > 76) ball_vy8 = 76;
    ball_bx8 += ball_vx8;
    ball_by8 += ball_vy8;
    ball_x = ball_bx8 >> 3;
    ball_y = ball_by8 >> 3;

    /* paredes e teto */
    if (ball_x < ARENA_L) {
        ball_x = ARENA_L;
        ball_bx8 = ball_x * 8;
        if (ball_vx8 < 0) ball_vx8 = -ball_vx8;
        if (wall_cool <= 0) { sfx_start(5); wall_cool = 10; }
    }
    if (ball_x > ARENA_R - BALL_W) {
        ball_x = ARENA_R - BALL_W;
        ball_bx8 = ball_x * 8;
        if (ball_vx8 > 0) ball_vx8 = -ball_vx8;
        if (wall_cool <= 0) { sfx_start(5); wall_cool = 10; }
    }
    if (ball_y < ARENA_T) {
        ball_y = ARENA_T;
        ball_by8 = ball_y * 8;
        if (ball_vy8 < 0) ball_vy8 = -ball_vy8;
        if (wall_cool <= 0) { sfx_start(5); wall_cool = 10; }
    }

    /* raquete: so descendo e cruzando o topo dela */
    if (ball_vy8 > 0) {
        if (prev_bottom <= paddle_y + 4) {
            if (ball_y + BALL_W >= paddle_y) {
                if (ball_x + BALL_W > paddle_x) {
                    if (ball_x < paddle_x + paddle_w) {
                        center = ball_x + 4;
                        offset = center - (paddle_x + paddle_w / 2);
                        ball_y = paddle_y - BALL_W;
                        ball_by8 = ball_y * 8;
                        ball_vx8 = clamp_int(offset * 3 +
                                             paddle_vx * 5,
                                             -52, 52);
                        if (ball_vx8 > -10) {
                            if (ball_vx8 < 10) {
                                if (offset < 0)
                                    ball_vx8 = -12;
                                else
                                    ball_vx8 = 12;
                            }
                        }
                        ball_vy8 = -58 - tier_no * 3 - loop_no * 2;
                        if (paddle_vy < 0) ball_vy8 -= 8;
                        if (paddle_vy > 0) ball_vy8 += 6;
                        if (super_on > 0) ball_vy8 -= 6;
                        combo = 0;
                        bounces_count++;
                        charge_super(1);
                        sfx_start(1);
                    }
                }
            }
        }
    }

    /* pinos: desviam a bola e carregam o SUPER */
    if (peg_cool <= 0) {
        for (i = 0; i < NPEG; i++) {
            if (peg_x[i] == 255)
                continue;
            if (boxes_overlap(ball_x, ball_y, BALL_W, BALL_W,
                              peg_x[i], peg_y[i], 8, 8)) {
                int dx = (ball_x + 4) - (peg_x[i] + 4);
                int dy = (ball_y + 4) - (peg_y[i] + 4);
                int adx = dx < 0 ? -dx : dx;
                int ady = dy < 0 ? -dy : dy;
                if (adx > ady) {
                    if (dx < 0) {
                        ball_x = peg_x[i] - BALL_W;
                        if (ball_vx8 > 0) ball_vx8 = -ball_vx8;
                        ball_vx8 -= 6;
                    } else {
                        ball_x = peg_x[i] + 8;
                        if (ball_vx8 < 0) ball_vx8 = -ball_vx8;
                        ball_vx8 += 6;
                    }
                    ball_bx8 = ball_x * 8;
                } else {
                    if (dy < 0) {
                        ball_y = peg_y[i] - BALL_W;
                        if (ball_vy8 > 0) ball_vy8 = -ball_vy8;
                        ball_vy8 -= 8;
                    } else {
                        ball_y = peg_y[i] + 8;
                        if (ball_vy8 < 0) ball_vy8 = -ball_vy8;
                        ball_vy8 += 8;
                    }
                    ball_by8 = ball_y * 8;
                }
                ball_vx8 = clamp_int(ball_vx8, -56, 56);
                ball_vy8 = clamp_int(ball_vy8, -80, 76);
                peg_hits++;
                peg_cool = 8;
                charge_super(1);
                add_score(10);
                sfx_start(3);
                break;
            }
        }
    }

    /* estrelas-alvo */
    for (i = 0; i < NTARGET; i++) {
        if (!target_on[i])
            continue;
        if (boxes_overlap(ball_x, ball_y, BALL_W, BALL_W,
                          target_x[i], target_y[i],
                          TARGET_W, 10)) {
            int mult;
            int points;
            target_on[i] = 0;
            targets_left--;
            targets_hit++;
            combo++;
            mult = combo;
            if (mult > 5) mult = 5;
            points = 100 * mult;
            if (i == golden_idx) points *= 2;
            if (super_on > 0) points *= 2;
            spark_x = target_x[i] + 5;
            spark_y = target_y[i] + 5;
            spark_timer = 10;
            rect_fast(target_x[i] - 2, target_y[i] - 1, 14, 12,
                      theme_bg());
            charge_super(1);
            sfx_pitch = combo;
            add_score(points);
            sfx_start(2);
            if (targets_left <= 0)
                return 2;
            break;
        }
    }

    /* espinhos estouram a bola; no SUPER, a bola os quebra */
    for (i = 0; i < NSPIKE; i++) {
        if (!spike_on[i])
            continue;
        if (boxes_overlap(ball_x + 1, ball_y + 1, 6, 6,
                          spike_x[i] + 2, spike_y[i] + 2, 8, 6)) {
            if (super_on > 0) {
                spike_on[i] = 0;
                spikes_smashed++;
                rect_fast(spike_x[i], spike_y[i], 12, 8,
                          theme_bg());
                spark_x = spike_x[i] + 6;
                spark_y = spike_y[i] + 4;
                spark_timer = 10;
                add_score(150);
                sfx_start(10);
            } else {
                return 1;
            }
            break;
        }
    }

    if (ball_y > DRAIN_Y)
        return 1;                               /* caiu no ralo */
    return 0;
}

static void banner(const char *line1, const char *line2,
                   int frames)
{
    int i;
    erase_entities();
    rect_fast(14, 74, 100, 40, COL_GREEN);
    rect_fast(16, 76, 96, 36, COL_BLUE);
    draw_text_c(82, line1, COL_YELLOW, 2);
    if (line2[0])
        draw_text_c(100, line2, COL_GREEN, 1);
    for (i = 0; i < frames; i++) {
        music_tick(1);
        sfx_tick(1);
        frame_wait();
        frame_no++;
    }
    sound_off();
    music_stop();
}

static void level_intro(void)
{
    char buf[16];
    int i = 0;
    const char *name = level_names[level_no - 1];
    buf[i++] = 'F'; buf[i++] = 'A'; buf[i++] = 'S';
    buf[i++] = 'E'; buf[i++] = ' ';
    buf[i++] = (char)('0' + level_no / 10);
    buf[i++] = (char)('0' + level_no % 10);
    buf[i] = 0;
    draw_scene();
    draw_entities();
    music_start(theme_no & 3, 0);
    banner(buf, name, 42);
    draw_scene();
    draw_entities();
    draw_hud(0);
}

static void death_animation(void)
{
    int i;
    ball_state = 2;
    spark_x = ball_x + 4;
    spark_y = ball_y + 4;
    spark_timer = 24;
    sfx_start(4);
    for (i = 0; i < 34; i++) {
        erase_entities();
        if (spark_timer > 0)
            spark_timer--;
        draw_entities();
        sfx_tick(1);
        frame_wait();
        frame_no++;
    }
    sound_off();
}

/* joga uma partida; devolve quando acabam as vidas */
static void play_game(void)
{
    int prev_input = 0xFFFF;
    static unsigned int last_ticks;

    score = 0;
    lives = 3;
    level_no = 1;
    loop_no = 0;
    targets_hit = 0;
    bounces_count = 0;
    launches_count = 0;
    peg_hits = 0;
    spikes_smashed = 0;
    deaths_count = 0;
    levels_cleared = 0;
    extra_lives = 0;
    super_meter = 0;
    next_extra = 5000U;
    launch_dir = 1;
    rng_state = (int)ticks | 1;
    setup_level();
    level_intro();
    last_ticks = ticks;

    while (lives > 0) {
        int input, dt, step, result = 0;
        unsigned int now = ticks;
        dt = (int)((now - last_ticks) / 12U);
        last_ticks = now;
        if (dt < 1) dt = 1;
        if (dt > 3) dt = 3;
        frame_no++;

        if (level_no != drawn_level) {  /* transicao externa */
            setup_level();
            draw_scene();
        }
        input = read_input();
        erase_entities();
        for (step = 0; step < dt; step++) {
            int fire_edge = 0;
            if (step == 0) {
                if (input & MOVE_FIRE) {
                    if (!(prev_input & MOVE_FIRE))
                        fire_edge = 1;
                }
            }
            if (result == 0)
                result = update_play(input, fire_edge);
        }
        prev_input = input;

        if (result == 2) {                      /* fase completa */
            int bonus = 250 + time_left * 10;
            levels_cleared++;
            draw_entities();
            draw_hud(0);
            add_score(bonus);
            sfx_start(6);
            music_start(1, 0);
            if (level_no >= NLEVEL) {
                add_score(2000);
                banner("CAMPEAO!", "BONUS DE 2000 PONTOS", 80);
                level_no = 1;
                loop_no++;
            } else {
                banner("FASE COMPLETA", "BONUS DE TEMPO SOMADO",
                       52);
                level_no++;
            }
            setup_level();
            level_intro();
            prev_input = 0xFFFF;
            last_ticks = ticks;
            continue;
        }
        if (result == 1) {                      /* perdeu a bola */
            int timed_out = 0;
            if (time_left <= 0)
                timed_out = 1;
            lives--;
            deaths_count++;
            draw_hud(0);
            death_animation();
            if (lives <= 0)
                return;
            ball_state = 0;
            ball_vx8 = 0;
            ball_vy8 = 0;
            combo = 0;
            super_on = 0;
            if (timed_out)
                time_left = level_params[level_no - 1][2];
            paddle_x = 64 - paddle_w / 2;
            paddle_y = 172;
            ball_x = paddle_x + paddle_w / 2 - 4;
            ball_y = paddle_y - BALL_W;
            ball_bx8 = ball_x * 8;
            ball_by8 = ball_y * 8;
            draw_scene();
            draw_entities();
            draw_hud(0);
            prev_input = 0xFFFF;
            last_ticks = ticks;
            continue;
        }
        draw_entities();
        draw_hud(0);
        sfx_tick(dt);
        music_tick(dt);
        frame_wait();
    }
}

/* ---------------- titulo e fim de jogo ---------------- */
static const char *help_pages[3][3] = {
    { "APAGUE TODAS AS ESTRELAS", "A BOLA NAO PODE CAIR",
      "NEM TOCAR OS ESPINHOS" },
    { "ALVOS SEM RAQUETE VALEM", "COMBO DE ATE 5 VEZES",
      "A ESTRELA VERMELHA VALE 2X" },
    { "MEDIDOR S CHEIO: FOGO", "ATIVA O SUPER POR 6 SEG",
      "DOBRO DE PONTOS E QUEBRA" }
};

static void draw_title(void)
{
    level_no = 1;
    loop_no = 0;
    score = 0;
    lives = 3;
    super_meter = 4;
    setup_level();
    draw_scene();
    rect_fast(0, 0, 128, HUD_H, COL_BLUE);
    rect_fast(10, 22, 108, 44, COL_BLUE);
    draw_text_c(26, "SUPER", COL_RED, 3);
    draw_text_c(24, "SUPER", COL_YELLOW, 3);
    draw_text_c(44, "BALL", COL_RED, 3);
    draw_text_c(42, "BALL", COL_YELLOW, 3);
    draw_text_c(60, "MC-1000 - PL48", COL_GREEN, 1);
    rect_fast(0, 138, 128, 54, COL_BLUE);
    paddle_y = 128;
    ball_x = 30;
    ball_y = 84;
    title_ball_vx = 2;
    title_ball_vy = -3;
    ball_state = 1;
    super_on = 0;
    draw_entities();
}

static void title_screen(void)
{
    int input, prev = 0xFFFF;
    int page = -1;
    draw_title();
    music_start(0, 1);
    for (;;) {
        input = read_input();
        if (input & MOVE_FIRE) {
            if (!(prev & MOVE_FIRE)) {
                control_joystick_mode = 0;
                if (input_fire_joy) {
                    if (!input_fire_key)
                        control_joystick_mode = 1;
                }
                music_stop();
                sound_off();
                return;
            }
        }
        prev = input;
        frame_wait();
        frame_no++;
        music_tick(1);
        if ((frame_no & 1) == 0) {      /* bola de demonstracao */
            erase_entities();
            title_ball_vy++;
            if (title_ball_vy > 5) title_ball_vy = 5;
            ball_x += title_ball_vx;
            ball_y += title_ball_vy;
            if (ball_x < ARENA_L) {
                ball_x = ARENA_L;
                title_ball_vx = 2;
            }
            if (ball_x > ARENA_R - BALL_W) {
                ball_x = ARENA_R - BALL_W;
                title_ball_vx = -2;
            }
            if (ball_y < 72) {
                ball_y = 72;
                title_ball_vy = 2;
            }
            if (ball_y + BALL_W >= paddle_y) {
                if (title_ball_vy > 0) {
                    ball_y = paddle_y - BALL_W;
                    title_ball_vy = -6;
                }
            }
            paddle_x = clamp_int(ball_x + 4 - paddle_w / 2,
                                 ARENA_L, ARENA_R - paddle_w);
            draw_entities();
        }
        if (((frame_no / 130) % 3) != page) {
            int i;
            page = (frame_no / 130) % 3;
            rect_fast(0, 140, 128, 30, COL_BLUE);
            for (i = 0; i < 3; i++)
                draw_text_c(142 + i * 9, help_pages[page][i],
                            i == 0 ? COL_YELLOW : COL_GREEN, 1);
        }
        if ((frame_no & 15) == 0) {
            rect_fast(8, 172, 112, 16, COL_BLUE);
            if ((frame_no >> 4) & 1)
                draw_text_c(172, "M TECLADO - FOGO JOYSTICK",
                            COL_YELLOW, 1);
            if (hi_score > 0) {
                draw_text(30, 182, "RECORDE", COL_GREEN, 1);
                draw_num(62, 182, hi_score, 5, COL_YELLOW);
            }
        }
    }
}

static void game_over_screen(void)
{
    int input, prev = 0xFFFF;
    erase_entities();
    rect_fast(12, 44, 104, 100, COL_GREEN);
    rect_fast(14, 46, 100, 96, COL_BLUE);
    draw_text_c(54, "FIM DE JOGO", COL_RED, 2);
    draw_text_c(52, "FIM DE JOGO", COL_YELLOW, 2);
    draw_text(26, 74, "PONTOS", COL_GREEN, 1);
    draw_num(58, 74, score, 5, COL_YELLOW);
    draw_text(26, 84, "FASES", COL_GREEN, 1);
    draw_num(58, 84, (unsigned int)levels_cleared, 2, COL_YELLOW);
    draw_text(26, 94, "ALVOS", COL_GREEN, 1);
    draw_num(58, 94, (unsigned int)targets_hit, 3, COL_YELLOW);
    draw_text(26, 104, "RECORDE", COL_GREEN, 1);
    draw_num(62, 104, hi_score, 5, COL_YELLOW);
    if (score >= hi_score) {
        if (score > 0)
            draw_text_c(116, "NOVO RECORDE!", COL_RED, 1);
    }
    draw_text_c(130, "FOGO VOLTA", COL_GREEN, 1);
    music_start(3, 0);
    for (;;) {
        input = read_input();
        if (input & MOVE_FIRE) {
            if (!(prev & MOVE_FIRE)) {
                music_stop();
                return;
            }
        }
        prev = input;
        frame_wait();
        frame_no++;
        music_tick(1);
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
