/*
 * SLENDER ISLAND MC-1000 - conversao homebrew para o CCE MC-1000
 * ----------------------------------------------------------------
 * EXIGE ROM B + expansao PL48 (48 KB). Conjunto
 * "PC 6001 - PL48 + MC 1000" de Marcelo Coelho Silva.
 * Recriacao ORIGINAL, escrita do zero em C (z88dk, alvo +mc1000),
 * a partir da descricao publica escassa de Slender Island
 * (ONION software/Pax Softonica, 1983; NEC PC-6001, RAM32K):
 * derrubar esquadroes sobre a ilha, com inercia dificil.
 * Interpretacao nossa, declarada: caca defensor voando sobre uma
 * ilha estreita no mar, com empuxo e inercia forte (a velocidade
 * persiste e o atrito e pequeno), atirando para cima contra
 * esquadroes inimigos em formacao que descem sobre a ilha; quem
 * atravessa bombardeia a ilha. Nenhuma ROM foi baixada e nenhum
 * codigo, desenho ou som do original foi copiado.
 * Credito: Preparado por Marcelo Coelho Silva.
 *
 * Motor reaproveitado dos portes provados: modo de jogo (TLOAD,
 * pagina 0x0100 reinicializada, placar espelhado, IRQ da ROM nao
 * encadeada), CG6 CSS=0 (verde/amarelo/azul/vermelho: mar azul,
 * areia amarela, vegetacao verde, inimigos vermelhos), desenho
 * incremental com save-under, matriz direta pelo AY (reg7
 * reescrito a cada varredura), IRQ propria de 368 Hz, dt.
 * Quem comeca escolhe o modo: M/espaco = teclado (Q empurra p/
 * cima, A p/ baixo, O/P lados, M/espaco atira); fogo = joystick
 * (direcoes empurram, fogo atira). Nao misturar: Q e o mesmo
 * ponto eletrico do "baixo" do joystick 1.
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


/* sprites originais (mascara+dados, 2bpp CG6) */

/* sprites originais (mascara+dados, 2bpp CG6) */

/* sprites originais (mascara+dados, 2bpp CG6): caca p/ cima,
 * inimigos p/ baixo, lider com faixa verde */
static const unsigned char spr_hero[] = { 0x00,0x00,0x3C,0x14,0x00,0x00,0x00,0x00,0x3C,0x14,0x00,0x00,0x00,0x00,0xFF,0x7D,0x00,0x00,0x00,0x00,0xFF,0x7D,0x00,0x00,0x3F,0x15,0xFF,0x7D,0xFC,0x54,0xFF,0x55,0xFF,0x7D,0xFF,0x55,0xF0,0x50,0xFF,0x7D,0x0F,0x05,0x00,0x00,0xFF,0x7D,0x00,0x00,0x03,0x01,0xFF,0x7D,0xC0,0x40,0x0F,0x05,0x00,0x00,0xF0,0x50 }; /* 12x10 wb=3 */
static const unsigned char spr_enemy[] = { 0x0F,0x0F,0x00,0x00,0xF0,0xF0,0x03,0x03,0xFF,0xD7,0xC0,0xC0,0x00,0x00,0xFF,0xD7,0x00,0x00,0xF0,0xF0,0xFF,0xD7,0x0F,0x0F,0xFF,0xFF,0xFF,0xD7,0xFF,0xFF,0x3F,0x3F,0xFF,0xD7,0xFC,0xFC,0x00,0x00,0xFF,0xD7,0x00,0x00,0x00,0x00,0xFF,0xD7,0x00,0x00,0x00,0x00,0x3C,0x3C,0x00,0x00,0x00,0x00,0x3C,0x3C,0x00,0x00 }; /* 12x10 wb=3 */
static const unsigned char spr_leader[] = { 0x0F,0x0F,0x00,0x00,0xF0,0xF0,0x03,0x03,0xFF,0xC3,0xC0,0xC0,0x00,0x00,0xFF,0xC3,0x00,0x00,0xF0,0xF0,0xFF,0xC3,0x0F,0x0F,0xFF,0xFF,0xFF,0xC3,0xFF,0xFF,0x3F,0x3F,0xFF,0xC3,0xFC,0xFC,0x00,0x00,0xFF,0xC3,0x00,0x00,0x00,0x00,0xFF,0xC3,0x00,0x00,0x00,0x00,0x3C,0x3C,0x00,0x00,0x00,0x00,0x3C,0x3C,0x00,0x00 }; /* 12x10 wb=3 */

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
static int sfx_kind; /*1 tiro 2 vida extra 3 raio 4 morte
                        5 batida 6 onda limpa 7 explosao*/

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
        ay_tone(0, 60 + sfx_frames * 18, 10);          /* tiro */
    } else if (sfx_kind == 2) {
        ay_tone(0, 191 - ((30 - sfx_frames) / 8) * 32, 11);
    } else if (sfx_kind == 3) {
        ay_tone(0, 500 - sfx_frames * 20, 11);         /* raio */
    } else if (sfx_kind == 4) {
        ay_tone(0, 100 + (40 - sfx_frames) * 14, 12);  /* morte */
    } else if (sfx_kind == 5) {
        ay_tone(0, 700, 12);                           /* batida */
        ay_noise(4, 8);
    } else if (sfx_kind == 6) {
        ay_tone(0, 255 - ((60 - sfx_frames) / 12) * 40, 11);
    } else {
        ay_noise(6, 10);                               /* explosao */
    }
}



/* ---------------- estado exposto (smoke test le pelo.map) ------- */
#define NENEMY 8
#define NBOLT  4
#define NEBOLT 4
#define HERO_W 12
#define HERO_H 10

int hero_x, hero_y;
int vel_x, vel_y;               /* velocidade, 1/16 px por quadro */
int wave_no;
unsigned int score;
int lives;
int invuln;
int kills_count;
int shots_count;
int deaths_count;
int waves_cleared;
int targets_left;               /* inimigos por surgir + em voo */
int island_hp;                  /* 6 bombardeios destroem a ilha */
int escapes_count;
int enemy_x[NENEMY], enemy_y[NENEMY], enemy_on[NENEMY];
int bolt_x[NBOLT], bolt_y[NBOLT], bolt_on[NBOLT];
int ebolt_x[NEBOLT], ebolt_y[NEBOLT], ebolt_on[NEBOLT];

static unsigned int hi_score;
static int frame_no;
static int rng_state;
static int frac_x, frac_y;
static int fire_cd;
static int spawn_timer;
static int spawned;             /* ja surgidos na onda */
static int quota;               /* total da onda */
static int squad_no;
static int next_extra;
static int drawn_wave;
static int enemy_vy[NENEMY];
static int enemy_phase[NENEMY];
static int enemy_leader[NENEMY];
static int enemy_frac[NENEMY];

/* save-under: slots 0-7 inimigos, 8-11 tiros, 12-15 tiros
 * inimigos, 16 caca. Desenho incremental, sem repintar a cena. */
#define NSAVE 17
static unsigned char save_mem[560];
static unsigned char *save_buf[NSAVE] = {
    save_mem, save_mem + 40, save_mem + 80, save_mem + 120,
    save_mem + 160, save_mem + 200, save_mem + 240,
    save_mem + 280, save_mem + 320, save_mem + 340,
    save_mem + 360, save_mem + 380, save_mem + 400,
    save_mem + 420, save_mem + 440, save_mem + 460,
    save_mem + 480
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
    if ((int)score >= next_extra) {
        next_extra += 5000;
        if (lives < 5)
            lives++;
        sfx_start(2);
    }
}

static void mirror_score(void)
{
    *(volatile unsigned char *)0x0123 =
        (unsigned char)(score / 100 > 255 ? 255 : score / 100);
    *(volatile unsigned char *)0x0124 =
        (unsigned char)(hi_score / 100 > 255 ? 255 : hi_score / 100);
}

static int count_active(void)
{
    int i, n = 0;
    for (i = 0; i < NENEMY; i++)
        if (enemy_on[i])
            n++;
    return n;
}

static void setup_wave(void)
{
    int i;
    quota = 8 + wave_no * 4;            /* onda 1: 12 avioes */
    spawned = 0;
    squad_no = 0;
    spawn_timer = 30;
    for (i = 0; i < NENEMY; i++)
        enemy_on[i] = 0;
    for (i = 0; i < NBOLT; i++)
        bolt_on[i] = 0;
    for (i = 0; i < NEBOLT; i++)
        ebolt_on[i] = 0;
    targets_left = quota;
}

/* um esquadrao: formacao em V, linha ou losango, descendo */
static void spawn_squadron(void)
{
    static const int form_v[5][2] = {
        {0, 0}, {-16, -12}, {16, -12}, {-32, -24}, {32, -24}
    };
    static const int form_line[5][2] = {
        {-32, 0}, {-16, 0}, {0, 0}, {16, 0}, {32, 0}
    };
    static const int form_dia[5][2] = {
        {0, 0}, {-16, -12}, {16, -12}, {0, -24}, {0, -12}
    };
    int i, size, cx, form, vy;
    size = 4;
    if (wave_no >= 3)
        size = 5;
    if (spawned + size > quota)
        size = quota - spawned;
    if (size <= 0)
        return;
    cx = 34 + rnd(60);                  /* sobre a ilha e o mar */
    form = squad_no % 3;
    vy = 11 + wave_no;                  /* 1/16 px por quadro */
    if (vy > 22)
        vy = 22;
    for (i = 0; i < size; i++) {
        int j, dx, dy;
        for (j = 0; j < NENEMY; j++)
            if (!enemy_on[j])
                break;
        if (j >= NENEMY)
            return;
        if (form == 0) {
            dx = form_v[i][0]; dy = form_v[i][1];
        } else if (form == 1) {
            dx = form_line[i][0]; dy = form_line[i][1];
        } else {
            dx = form_dia[i][0]; dy = form_dia[i][1];
        }
        enemy_on[j] = 1;
        enemy_x[j] = cx + dx;
        if (enemy_x[j] < 2) enemy_x[j] = 2;
        if (enemy_x[j] > 114) enemy_x[j] = 114;
        enemy_y[j] = HUD_H + 2 + dy;
        if (enemy_y[j] < HUD_H + 1) enemy_y[j] = HUD_H + 1;
        enemy_vy[j] = vy;
        enemy_phase[j] = rnd(64);
        enemy_leader[j] = (i == 0) ? 1 : 0;
        enemy_frac[j] = 0;
        spawned++;
    }
    squad_no++;
    spawn_timer = 210 - wave_no * 12;
    if (spawn_timer < 110)
        spawn_timer = 110;
}

/* ---------------- HUD e cena ---------------- */
static int hud_score, hud_lives, hud_wave, hud_island;

static void draw_hud(int force)
{
    int i;
    if (force) {
        rect_fast(0, 0, 128, HUD_H, COL_BLUE);
        rect_fast(0, HUD_H - 1, 128, 1, COL_GREEN);
        draw_text(2, 2, "PONTOS", COL_GREEN, 1);
        draw_text(2, 8, "ONDA", COL_GREEN, 1);
        draw_text(62, 2, "VIDAS", COL_GREEN, 1);
        draw_text(62, 8, "ILHA", COL_GREEN, 1);
        hud_score = hud_lives = hud_wave = hud_island = -1;
    }
    if ((int)score != hud_score) {
        hud_score = (int)score;
        rect_fast(28, 2, 20, 5, COL_BLUE);
        draw_num(28, 2, score, 5, COL_YELLOW);
        mirror_score();
    }
    if (wave_no != hud_wave) {
        hud_wave = wave_no;
        rect_fast(22, 8, 12, 5, COL_BLUE);
        draw_num(22, 8, wave_no, 2, COL_YELLOW);
    }
    if (lives != hud_lives) {
        hud_lives = lives;
        rect_fast(86, 1, 30, 6, COL_BLUE);
        for (i = 0; i < lives; i++) {
            if (i < 5) {
                rect_fast(86 + i * 6, 2, 4, 2, COL_YELLOW);
                rect_fast(86 + i * 6, 4, 4, 2, COL_RED);
            }
        }
    }
    if (island_hp != hud_island) {
        hud_island = island_hp;
        rect_fast(82, 8, 42, 5, COL_BLUE);
        for (i = 0; i < 6; i++) {
            if (i < island_hp)
                rect_fast(82 + i * 7, 9, 5, 3, COL_GREEN);
            else
                rect_fast(82 + i * 7, 9, 5, 3, COL_RED);
        }
    }
}

/* ilha estreita ("slender"): faixa de areia afunilada no meio do
 * mar, vegetacao, palmeiras, casas e pista. So nas transicoes. */
static void draw_scene(void)
{
    int y, i;
    draw_hud(1);
    rect_fast(0, HUD_H, 128, 192 - HUD_H, COL_BLUE);     /* mar */
    for (i = 0; i < 46; i++) {                           /* ondas */
        int x = (i * 37 + 11) % 124;
        int yy = HUD_H + 6 + (i * 53) % 168;
        if (x < 44 || x > 82)
            rect_fast(x, yy, 4, 1, COL_GREEN);
    }
    for (y = HUD_H + 4; y < 190; y += 2) {
        int t = y - HUD_H;              /* afunila nas pontas */
        int half = 13;
        if (t < 26) half = 4 + t / 3;
        if (t > 150) half = 13 - (t - 150) / 3;
        if (half < 3) half = 3;
        rect_fast(64 - half, y, half * 2, 2, COL_YELLOW);
        if (half > 6)
            rect_fast(64 - half + 3, y, (half - 3) * 2, 2,
                      COL_GREEN);
    }
    rect_fast(62, 40, 4, 128, COL_YELLOW);               /* pista */
    for (y = 46; y < 164; y += 12)
        rect_fast(63, y, 2, 5, COL_RED);
    for (i = 0; i < 7; i++) {                           /* palmeiras */
        int x = 54 + (i % 2) * 16;
        int yy = 34 + i * 22;
        rect_fast(x + 2, yy, 1, 6, COL_RED);
        rect_fast(x, yy - 2, 5, 2, COL_GREEN);
    }
    rect_fast(54, 96, 7, 6, COL_RED);                    /* casas */
    rect_fast(68, 118, 7, 6, COL_RED);
    rect_fast(55, 97, 5, 2, COL_YELLOW);
    rect_fast(69, 119, 5, 2, COL_YELLOW);
    for (i = 0; i < 6 - island_hp; i++) {                /* crateras */
        if (i < 6)
            rect_fast(56 + (i % 3) * 7, 52 + i * 20, 5, 4,
                      COL_RED);
    }
    drawn_wave = wave_no;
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
    int i;
    for (i = 0; i < NENEMY; i++)
        if (enemy_on[i]) {
            save_under(i, enemy_x[i] - 1, enemy_y[i], 10);
            if (enemy_leader[i])
                blit_sprite(enemy_x[i], enemy_y[i], 3, 10,
                            spr_leader, 0);
            else
                blit_sprite(enemy_x[i], enemy_y[i], 3, 10,
                            spr_enemy, 0);
        }
    for (i = 0; i < NBOLT; i++)
        if (bolt_on[i]) {
            save_under(8 + i, bolt_x[i] - 1, bolt_y[i], 5);
            rect_fast(bolt_x[i], bolt_y[i], 2, 5, COL_YELLOW);
        }
    for (i = 0; i < NEBOLT; i++)
        if (ebolt_on[i]) {
            save_under(12 + i, ebolt_x[i] - 1, ebolt_y[i], 5);
            rect_fast(ebolt_x[i], ebolt_y[i], 3, 3, COL_RED);
            rect_fast(ebolt_x[i] + 1, ebolt_y[i] + 1, 1, 1,
                      COL_YELLOW);
        }
    if (invuln > 0) {
        if ((frame_no >> 2) & 1)
            return;                         /* piscada pos-morte */
    }
    save_under(16, hero_x - 1, hero_y, HERO_H);
    blit_sprite(hero_x, hero_y, 3, HERO_H, spr_hero, 0);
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

/* ---------------- acao ----------------
 * devolve: 0 normal, 1 morreu, 2 onda limpa, 3 ilha destruida */
static void fire_bolt(void)
{
    int i;
    for (i = 0; i < NBOLT; i++)
        if (!bolt_on[i]) {
            bolt_on[i] = 1;
            bolt_x[i] = hero_x + 5;
            bolt_y[i] = hero_y - 5;
            shots_count++;
            fire_cd = 9;
            sfx_start(1);
            return;
        }
}

static int update_game(int input, int prev_input)
{
    int i, j;
    (void)prev_input;

    /* empuxo: direcao acelera; sem tecla, a inercia manda.
     * Atrito pequeno de proposito: parar exige empuxo contrario. */
    if (input & MOVE_LEFT)  vel_x -= 3;
    if (input & MOVE_RIGHT) vel_x += 3;
    if (input & MOVE_UP)    vel_y -= 3;
    if (input & MOVE_DOWN)  vel_y += 3;
    vel_x -= vel_x / 24;
    vel_y -= vel_y / 24;
    if (vel_x > 52) vel_x = 52;
    if (vel_x < -52) vel_x = -52;
    if (vel_y > 52) vel_y = 52;
    if (vel_y < -52) vel_y = -52;
    frac_x += vel_x;
    frac_y += vel_y;
    while (frac_x >= 16) { hero_x++; frac_x -= 16; }
    while (frac_x <= -16) { hero_x--; frac_x += 16; }
    while (frac_y >= 16) { hero_y++; frac_y -= 16; }
    while (frac_y <= -16) { hero_y--; frac_y += 16; }
    /* bordas do mar: rebate perdendo metade da velocidade */
    if (hero_x < 2)   { hero_x = 2;   vel_x = -vel_x / 2; }
    if (hero_x > 114) { hero_x = 114; vel_x = -vel_x / 2; }
    if (hero_y < HUD_H + 2) {
        hero_y = HUD_H + 2;
        vel_y = -vel_y / 2;
    }
    if (hero_y > 180) { hero_y = 180; vel_y = -vel_y / 2; }

    if (fire_cd > 0)
        fire_cd--;
    if (input & MOVE_FIRE) {
        if (fire_cd <= 0)
            fire_bolt();
    }

    /* esquadroes surgem ate cumprir a cota da onda */
    if (spawned < quota) {
        if (spawn_timer > 0)
            spawn_timer--;
        if (spawn_timer <= 0) {
            if (count_active() <= 3)
                spawn_squadron();
            else
                spawn_timer = 30;
        }
    }

    /* inimigos descem serpenteando; lider atira as vezes */
    for (i = 0; i < NENEMY; i++) {
        int sway;
        if (!enemy_on[i])
            continue;
        enemy_phase[i] = (enemy_phase[i] + 1) & 63;
        sway = (enemy_phase[i] >> 4) & 3;
        if (sway == 1)
            enemy_x[i]++;
        else if (sway == 3)
            enemy_x[i]--;
        if (enemy_x[i] < 2) enemy_x[i] = 2;
        if (enemy_x[i] > 114) enemy_x[i] = 114;
        enemy_frac[i] += enemy_vy[i];
        while (enemy_frac[i] >= 16) {
            enemy_y[i]++;
            enemy_frac[i] -= 16;
        }
        if (enemy_y[i] > 182) {         /* bombardeou a ilha */
            enemy_on[i] = 0;
            escapes_count++;
            island_hp--;
            sfx_start(5);
            if (island_hp <= 0)
                return 3;
            continue;
        }
        if (enemy_leader[i]) {
            if (wave_no >= 2) {
                if ((frame_no % 80) == (i * 13) % 80) {
                    for (j = 0; j < NEBOLT; j++)
                        if (!ebolt_on[j]) {
                            ebolt_on[j] = 1;
                            ebolt_x[j] = enemy_x[i] + 5;
                            ebolt_y[j] = enemy_y[i] + 10;
                            break;
                        }
                }
            }
        }
    }

    /* tiros do caca sobem e derrubam */
    for (i = 0; i < NBOLT; i++) {
        if (!bolt_on[i])
            continue;
        bolt_y[i] -= 4;
        if (bolt_y[i] < HUD_H + 1) {
            bolt_on[i] = 0;
            continue;
        }
        for (j = 0; j < NENEMY; j++) {
            if (enemy_on[j]) {
                if (boxes_overlap(bolt_x[i], bolt_y[i], 2, 5,
                                  enemy_x[j], enemy_y[j],
                                  12, 10)) {
                    int pts = 100;
                    if (enemy_leader[j])
                        pts = 200;
                    enemy_on[j] = 0;
                    bolt_on[i] = 0;
                    kills_count++;
                    add_score(pts);
                    sfx_start(7);
                    break;
                }
            }
        }
    }

    /* tiros inimigos descem */
    for (i = 0; i < NEBOLT; i++) {
        if (!ebolt_on[i])
            continue;
        ebolt_y[i] += 3;
        if (ebolt_y[i] > 186)
            ebolt_on[i] = 0;
    }

    /* colisao com inimigo ou tiro inimigo mata */
    if (invuln <= 0) {
        for (i = 0; i < NENEMY; i++) {
            if (enemy_on[i]) {
                if (boxes_overlap(hero_x + 1, hero_y + 1,
                                  HERO_W - 2, HERO_H - 2,
                                  enemy_x[i] + 1, enemy_y[i] + 1,
                                  10, 8))
                    return 1;
            }
        }
        for (i = 0; i < NEBOLT; i++) {
            if (ebolt_on[i]) {
                if (boxes_overlap(hero_x + 1, hero_y + 1,
                                  HERO_W - 2, HERO_H - 2,
                                  ebolt_x[i], ebolt_y[i], 3, 3))
                    return 1;
            }
        }
    }

    targets_left = (quota - spawned) + count_active();
    if (targets_left <= 0)
        return 2;
    return 0;
}

static void death_animation(void)
{
    int i;
    sfx_start(4);
    invuln = 999;
    for (i = 0; i < 36; i++) {
        erase_entities();
        draw_entities();
        sfx_tick(1);
        frame_wait();
        frame_no++;
    }
    sound_off();
}

static void respawn(void)
{
    int i;
    hero_x = 58;
    hero_y = 164;
    vel_x = 0;
    vel_y = 0;
    frac_x = 0;
    frac_y = 0;
    fire_cd = 0;
    invuln = 90;
    for (i = 0; i < NBOLT; i++)
        bolt_on[i] = 0;
    for (i = 0; i < NEBOLT; i++)
        ebolt_on[i] = 0;
    targets_left = (quota - spawned) + count_active();
    draw_scene();
}

/* joga uma partida; devolve quando acabam as vidas ou a ilha */
static void play_game(void)
{
    int prev_input = 0xFFFF;
    static unsigned int last_ticks;

    score = 0;
    lives = 3;
    wave_no = 1;
    island_hp = 6;
    kills_count = 0;
    shots_count = 0;
    deaths_count = 0;
    waves_cleared = 0;
    escapes_count = 0;
    next_extra = 5000;
    rng_state = (int)ticks | 1;
    setup_wave();
    respawn();
    last_ticks = ticks;

    while (lives > 0) {
        int input, dt, step, result = 0;
        unsigned int now = ticks;
        dt = (int)((now - last_ticks) / 12U);
        last_ticks = now;
        if (dt < 1) dt = 1;
        if (dt > 3) dt = 3;

        if (wave_no != drawn_wave) {    /* poke/transicao externa */
            setup_wave();
            draw_scene();
        }
        input = read_input();
        erase_entities();
        for (step = 0; step < dt; step++) {
            if (result == 0) {
                result = update_game(input,
                                     step == 0 ? prev_input : input);
            }
            if (invuln > 0 && invuln < 900)
                invuln--;
            frame_no++;
        }
        prev_input = input;

        if (result == 2) {                      /* onda limpa */
            waves_cleared++;
            add_score(250 + wave_no * 50);
            if (island_hp < 6)
                island_hp++;                    /* reparo parcial */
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
            wave_no++;
            setup_wave();
            respawn();
            prev_input = 0xFFFF;
            continue;
        }
        if (result == 3) {                      /* ilha destruida */
            draw_hud(0);
            death_animation();
            lives = 0;
            return;
        }
        if (result == 1) {                      /* morreu */
            lives--;
            deaths_count++;
            draw_hud(0);
            death_animation();
            if (lives <= 0)
                return;
            respawn();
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
    int i;
    wave_no = 1;
    score = 0;
    lives = 3;
    island_hp = 6;
    setup_wave();
    draw_scene();
    rect_fast(0, 0, 128, HUD_H, COL_BLUE);
    rect_fast(8, 18, 112, 52, COL_BLUE);
    draw_text_c(24, "SLENDER", COL_RED, 3);
    draw_text_c(22, "SLENDER", COL_YELLOW, 3);
    draw_text_c(42, "ISLAND", COL_RED, 3);
    draw_text_c(40, "ISLAND", COL_YELLOW, 3);
    draw_text_c(60, "MC-1000 PL48 ROM B", COL_GREEN, 1);
    /* um esquadrao de enfeite e o caca defensor */
    for (i = 0; i < 3; i++) {
        enemy_on[i] = 1;
        enemy_leader[i] = (i == 1) ? 1 : 0;
        enemy_x[i] = 26 + i * 32;
        enemy_y[i] = 78 + ((i == 1) ? 0 : 10);
    }
    hero_x = 58;
    hero_y = 150;
    invuln = 0;
    draw_entities();
    rect_fast(0, 166, 128, 26, COL_BLUE);
    draw_text_c(168, "DERRUBE OS ESQUADROES", COL_YELLOW, 1);
    draw_text_c(177, "INERCIA: EMPUXO CONTRARIO FREIA", COL_GREEN, 1);
    if (hi_score > 0) {
        draw_text(30, 186, "RECORDE", COL_GREEN, 1);
        draw_num(62, 186, hi_score, 5, COL_YELLOW);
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
        if ((frame_no & 15) == 0) {
            rect_fast(8, 118, 112, 16, COL_BLUE);
            if ((frame_no >> 4) & 1)
                draw_text_c(122, "M TECLADO - FOGO JOYSTICK",
                            COL_YELLOW, 1);
            else
                draw_text_c(122, "O P Q A EMPUXO - M ATIRA",
                            COL_GREEN, 1);
        }
    }
}

static void game_over_screen(void)
{
    int input, prev = 0xFFFF;
    rect_fast(14, 52, 100, 88, COL_GREEN);
    rect_fast(16, 54, 96, 84, COL_BLUE);
    draw_text_c(64, "FIM DE JOGO", COL_RED, 2);
    draw_text_c(62, "FIM DE JOGO", COL_YELLOW, 2);
    if (island_hp <= 0)
        draw_text_c(76, "A ILHA CAIU", COL_RED, 1);
    draw_text(26, 88, "PONTOS", COL_GREEN, 1);
    draw_num(54, 88, score, 5, COL_YELLOW);
    draw_text(26, 98, "ABATES", COL_GREEN, 1);
    draw_num(54, 98, kills_count, 3, COL_YELLOW);
    draw_text(26, 108, "RECORDE", COL_GREEN, 1);
    draw_num(58, 108, hi_score, 5, COL_YELLOW);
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
