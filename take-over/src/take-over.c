/*
 * TAKE OVER MC-1000 - conversao homebrew para o CCE MC-1000
 * ----------------------------------------------------------------
 * Recriacao ORIGINAL, escrita do zero em C (z88dk, alvo +mc1000),
 * a partir da descricao publica do Take Over (MA soft/ONION soft,
 * 1984, NEC PC-6001, RAM32K Page2): acao/historia em busca do
 * Dark Star Diamond. Como o original pede 32K, esta versao e do
 * conjunto "PC 6001 - PL48 + MC 1000" e EXIGE ROM B + expansao
 * PL48 (48 KB). Nenhuma ROM foi baixada e nenhum codigo, desenho
 * ou som do original foi copiado: a fortaleza de 8 salas, as 3
 * chaves estrela, os guardas robo, sprites e sons sao originais,
 * feitos para o hardware do MC-1000. A descricao publica e escassa
 * (genero, tema e RAM); as regras concretas sao recriacao propria.
 * Credito: Preparado por Marcelo Coelho Silva.
 *
 * Motor reaproveitado dos portes provados (Freeway/H.E.R.O./
 * Canyon Climber MC-1000): modo de jogo (gaming/TLOAD, pagina
 * 0x0100 reinicializada, placar espelhado, IRQ da ROM nao
 * encadeada), MC6847 em CG6 128x192 CSS=0 (verde/amarelo/azul/
 * vermelho: piso azul, paredes vermelhas, detalhes amarelos,
 * saida/pedestal verdes), desenho incremental com save-under,
 * matriz direta pelo AY-3-8910 com reg7 reescrito a cada
 * varredura, modo de entrada escolhido por quem comeca (M =
 * teclado, Q sobe; fogo = joystick, Q e o baixo), IRQ propria
 * de 368 Hz e movimento compensado por dt.
 *
 * Controles: O/P ou joystick lados, Q/I/cima e A/baixo verticais,
 * M/espaco ou fogo atira na direcao que encara.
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
    {'W', {5,5,7,7,5}}, {'X', {5,2,2,2,5}}, {'Z', {7,1,2,4,7}},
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
static const unsigned char spr_hero[] = { 0x0F,0x05,0xF0,0x50,0x3F,0x15,0xFC,0x54,0x3F,0x1A,0xFC,0xA4,0x0F,0x05,0xF0,0x50,0x3F,0x3F,0xFC,0xFC,0xFF,0xFD,0xFF,0x7F,0xCF,0xCD,0xF3,0x73,0x0F,0x0A,0xF0,0xA0,0x0C,0x08,0x30,0x20,0x3C,0x28,0x3C,0x28,0x3C,0x14,0x3C,0x14,0xF0,0x50,0x0F,0x05 }; /* 8x12 */
static const unsigned char spr_hero2[] = { 0x0F,0x05,0xF0,0x50,0x3F,0x15,0xFC,0x54,0x3F,0x1A,0xFC,0xA4,0x0F,0x05,0xF0,0x50,0x3F,0x3F,0xFC,0xFC,0xFF,0xFD,0xFF,0x7F,0xCF,0xCD,0xF3,0x73,0x0F,0x0A,0xF0,0xA0,0x03,0x02,0xC0,0x80,0x0C,0x08,0x30,0x20,0x3C,0x14,0x3C,0x14,0x3C,0x14,0x3C,0x14 }; /* 8x12 */
static const unsigned char spr_guard[] = { 0x3F,0x00,0xFC,0x00,0xFF,0x15,0xFF,0x54,0xFF,0x1F,0xFF,0xF4,0xFF,0x15,0xFF,0x54,0x3F,0x00,0xFC,0x00,0x0F,0x05,0xF0,0x50,0x3F,0x00,0xFC,0x00,0xFF,0x07,0xFF,0xD0,0xCF,0x00,0xF3,0x00,0x0C,0x00,0x30,0x00,0x3C,0x00,0x3C,0x00,0xF0,0x00,0x0F,0x00 }; /* 8x12 */
static const unsigned char spr_diamond[] = { 0x03,0x01,0xC0,0x40,0x0F,0x06,0xF0,0x90,0x3F,0x19,0xFC,0x64,0xFF,0x6A,0xFF,0xA9,0x3F,0x1A,0xFC,0xA4,0x0F,0x06,0xF0,0x90,0x03,0x01,0xC0,0x40,0x00,0x00,0x00,0x00 }; /* 8x8 */
static const unsigned char spr_key[] = { 0x3F,0x15,0x00,0x00,0xC0,0x40,0xC0,0x40,0xCC,0x44,0xC0,0x40,0x3F,0x15,0x00,0x00,0x0C,0x04,0x00,0x00,0x0F,0x05,0xF0,0x50,0x0C,0x04,0x00,0x00,0x0F,0x05,0x00,0x00 }; /* 8x8 */
static const unsigned char spr_gem[] = { 0x00,0x00,0x00,0x00,0x03,0x00,0xC0,0x00,0x0F,0x01,0xF0,0x40,0x3F,0x05,0xFC,0x50,0x0F,0x01,0xF0,0x40,0x03,0x00,0xC0,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00 }; /* 8x8 */
static const unsigned char spr_energy[] = { 0x03,0x01,0xC0,0x40,0x0F,0x05,0x00,0x00,0x3F,0x15,0xC0,0x40,0x0F,0x05,0x00,0x00,0x3C,0x14,0x00,0x00,0xF0,0x50,0x00,0x00,0xC0,0x40,0x00,0x00,0x00,0x00,0x00,0x00 }; /* 8x8 */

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
 * Canal A: efeitos. Ruido no canal C: impactos.
 * Mixer 0x5C: IOA saida (bit6=1), IOB entrada (bit7=0), tom A
 * ligado, tons B/C desligados, ruido so no C. A varredura da
 * matriz reescreve este mesmo valor no reg7. */
static int sfx_frames;
static int sfx_kind; /*1 tiro 2 item 3 dano 4 morte
                        5 impacto 6 vitoria 7 ruido*/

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
        ay_tone(0, 700, 12);                           /* impacto */
        ay_noise(4, 8);
    } else if (sfx_kind == 6) {
        ay_tone(0, 255 - ((60 - sfx_frames) / 12) * 40, 11);
    } else {
        ay_noise(6, 10);                               /* ruido */
    }
}

/* ---------------- estado exposto (smoke test le pelo.map) ------- */

/* ---------------- estado exposto (smoke test le pelo.map) ------- */
int hero_x, hero_y;
int room_no;                    /* 0..7, grade 4x2 da fortaleza */
int level_no;
unsigned int score;
int lives;
int energy;                     /* 0..100 */
int keys_found;                 /* 0..3 chaves estrela */
int has_diamond;
int kills_count;
int deaths_count;
int shots_fired;
int gems_found;
int wins_count;
int guard_x[3], guard_y[3], guard_on[3];
int bullet_on;
int invuln;

static unsigned int hi_score;
static int facing;              /* 0 dir 1 esq 2 cima 3 baixo */
static int frame_no;
static int drawn_room;
static int rng_state;
static int run_anim;
static int fire_cool;
static int guard_dir[3], guard_axis[3], guard_min[3], guard_max[3];
static int guard_hp[3], guard_shot_t[3];
static int bullet_x, bullet_y, bullet_dx, bullet_dy;
static int ebullet_on[2], ebullet_x[2], ebullet_y[2];
static int ebullet_dx[2], ebullet_dy[2];
static int item_taken[8][2];
static const char *msg_text;
static int msg_frames;

/* blocos internos por sala: x,y,w,h (w=0 encerra) */
static const unsigned char blocks[8][5][4] = {
    {{40,48,8,40},{80,104,8,40},{40,128,32,8},{0,0,0,0},{0,0,0,0}},
    {{32,40,40,8},{88,72,8,48},{32,136,40,8},{0,0,0,0},{0,0,0,0}},
    {{56,40,8,48},{56,112,8,48},{24,88,24,8},{88,88,24,8},{0,0,0,0}},
    {{24,56,32,8},{72,56,32,8},{48,112,32,8},{0,0,0,0},{0,0,0,0}},
    {{24,40,8,56},{96,104,8,56},{48,88,32,8},{0,0,0,0},{0,0,0,0}},
    {{40,64,48,8},{40,120,48,8},{60,88,8,32},{0,0,0,0},{0,0,0,0}},
    {{32,48,8,64},{88,48,8,64},{48,88,32,8},{0,0,0,0},{0,0,0,0}},
    {{32,56,16,8},{80,56,16,8},{32,128,16,8},{80,128,16,8},{48,104,32,8}}
};
/* itens por sala: tipo(1 chave 2 gema 3 energia), x, y */
static const unsigned char items[8][2][3] = {
    {{2,104,32},{0,0,0}},
    {{2,104,144},{0,0,0}},
    {{3,16,144},{2,104,32}},
    {{1,60,32},{2,16,144}},
    {{1,104,144},{2,16,32}},
    {{1,104,32},{2,16,144}},
    {{3,60,144},{2,104,32}},
    {{2,16,32},{2,104,144}}
};
/* guardas por sala: x,y,eixo(0 horiz 1 vert),min,max (x=0: vazio) */
static const unsigned char guards_data[8][3][5] = {
    {{64,92,0,24,104},{0,0,0,0,0},{0,0,0,0,0}},
    {{64,92,0,16,104},{32,64,1,32,144},{0,0,0,0,0}},
    {{32,64,1,32,144},{88,64,1,32,144},{0,0,0,0,0}},
    {{64,84,0,16,104},{64,140,0,16,104},{0,0,0,0,0}},
    {{64,64,0,16,104},{32,120,1,104,152},{96,64,1,32,80}},
    {{24,92,1,32,144},{96,92,1,32,144},{64,36,0,16,104}},
    {{60,64,1,32,72},{60,128,1,104,152},{24,92,0,16,104}},
    {{24,92,1,40,144},{96,92,1,40,144},{64,36,0,24,96}}
};
static const char *room_names[8] = {
    "ENTRADA", "CORREDOR", "LABORATORIO", "ARQUIVO",
    "DEPOSITO", "GERADOR", "SEGURANCA", "COFRE"
};

/* save-under: 0 heroi, 1-3 guardas, 4 tiro, 5-6 tiros inimigos */
#define NSAVE 7
static unsigned char save_mem[7 * 48];
static unsigned char save_bx[NSAVE], save_y[NSAVE], save_h[NSAVE],
                     save_on[NSAVE];

static void save_under(int slot, int x, int y, int h)
{
    int bx = x >> 2, r;
    unsigned char *dst = save_mem + slot * 48;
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
    const unsigned char *src = save_mem + slot * 48;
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

static void set_msg(const char *s)
{
    msg_text = s;
    msg_frames = 150;
}

/* portas da sala atual conforme a grade 4x2 */
static int door_west(void)  { return (room_no & 3) != 0; }
static int door_east(void)  { return (room_no & 3) != 3; }
static int door_north(void) { return room_no >= 4; }
static int door_south(void) { return room_no < 4; }

static int wall_at(int px, int py)
{
    int i;
    if (px < 8) {
        if (door_west()) {
            if (py >= 88) {
                if (py < 104)
                    return 0;
            }
        }
        return 1;
    }
    if (px >= 120) {
        if (door_east()) {
            if (py >= 88) {
                if (py < 104)
                    return 0;
            }
        }
        return 1;
    }
    if (py < 24) {
        if (door_north()) {
            if (px >= 56) {
                if (px < 72)
                    return 0;
            }
        }
        return 1;
    }
    if (py >= 168) {
        if (door_south()) {
            if (px >= 56) {
                if (px < 72)
                    return 0;
            }
        }
        return 1;
    }
    for (i = 0; i < 5; i++) {
        int bx = blocks[room_no][i][0];
        int by = blocks[room_no][i][1];
        int bw = blocks[room_no][i][2];
        int bh = blocks[room_no][i][3];
        if (bw == 0)
            break;
        if (px >= bx) {
            if (px < bx + bw) {
                if (py >= by) {
                    if (py < by + bh)
                        return 1;
                }
            }
        }
    }
    if (room_no == 7) {         /* pedestal do diamante */
        if (px >= 56) {
            if (px < 72) {
                if (py >= 96) {
                    if (py < 104)
                        return 1;
                }
            }
        }
    }
    return 0;
}

static int box_hits_wall(int x, int y, int w, int h)
{
    if (wall_at(x, y)) return 1;
    if (wall_at(x + w - 1, y)) return 1;
    if (wall_at(x, y + h - 1)) return 1;
    if (wall_at(x + w - 1, y + h - 1)) return 1;
    if (wall_at(x + w / 2, y)) return 1;
    if (wall_at(x + w / 2, y + h - 1)) return 1;
    if (wall_at(x, y + h / 2)) return 1;
    if (wall_at(x + w - 1, y + h / 2)) return 1;
    return 0;
}

static int boxes_overlap(int x1, int y1, int w1, int h1,
                         int x2, int y2, int w2, int h2)
{
    if (x1 + w1 <= x2) return 0;
    if (x2 + w2 <= x1) return 0;
    if (y1 + h1 <= y2) return 0;
    if (y2 + h2 <= y1) return 0;
    return 1;
}

static void setup_room(void)
{
    int i;
    for (i = 0; i < 3; i++) {
        guard_x[i] = guards_data[room_no][i][0];
        guard_y[i] = guards_data[room_no][i][1];
        guard_axis[i] = guards_data[room_no][i][2];
        guard_min[i] = guards_data[room_no][i][3];
        guard_max[i] = guards_data[room_no][i][4];
        guard_dir[i] = 1;
        guard_hp[i] = 2;
        guard_shot_t[i] = 60 + rnd(90);
        guard_on[i] = guard_x[i] > 0;
    }
    bullet_on = 0;
    ebullet_on[0] = 0;
    ebullet_on[1] = 0;
    for (i = 0; i < NSAVE; i++)
        save_on[i] = 0;
    drawn_room = room_no;
}

/* ---------------- HUD, cena e mensagens ---------------- */
static int hud_score, hud_lives, hud_energy, hud_keys, hud_room,
           hud_level, hud_diamond;

static void draw_hud(int force)
{
    if (force) {
        rect_fast(0, 0, 128, 16, COL_BLUE);
        rect_fast(0, 15, 128, 1, COL_GREEN);
        draw_text(2, 2, "PONTOS", COL_GREEN, 1);
        draw_text(2, 9, "ENERGIA", COL_GREEN, 1);
        draw_text(74, 2, "VIDAS", COL_GREEN, 1);
        draw_text(74, 9, "CHAVES", COL_GREEN, 1);
        hud_score = hud_lives = hud_energy = hud_keys = -1;
        hud_room = hud_level = hud_diamond = -1;
    }
    if ((int)score != hud_score) {
        hud_score = (int)score;
        rect_fast(28, 2, 20, 5, COL_BLUE);
        draw_num(28, 2, score, 5, COL_YELLOW);
        mirror_score();
    }
    if (energy != hud_energy) {
        int w = energy / 4;
        hud_energy = energy;
        rect_fast(32, 9, 26, 5, COL_RED);
        if (w > 0)
            rect_fast(32, 9, w, 5, COL_GREEN);
    }
    if (lives != hud_lives) {
        int i;
        hud_lives = lives;
        rect_fast(98, 1, 24, 6, COL_BLUE);
        for (i = 0; i < lives; i++) {
            if (i < 4) {
                rect_fast(98 + i * 6, 2, 4, 2, COL_YELLOW);
                rect_fast(98 + i * 6, 4, 4, 2, COL_RED);
            }
        }
    }
    if (keys_found != hud_keys) {
        hud_keys = keys_found;
        rect_fast(100, 9, 20, 5, COL_BLUE);
        draw_num(100, 9, (unsigned int)keys_found, 1, COL_YELLOW);
        draw_text(105, 9, "DE 3", COL_GREEN, 1);
    }
}

static void draw_footer(void)
{
    rect_fast(0, 176, 128, 16, COL_BLUE);
    rect_fast(0, 176, 128, 1, COL_GREEN);
    if (msg_frames > 0) {
        draw_text_c(182, msg_text, COL_YELLOW, 1);
    } else {
        draw_text(4, 182, room_names[room_no], COL_GREEN, 1);
        draw_text(76, 182, "SALA", COL_GREEN, 1);
        draw_num(96, 182, (unsigned int)(room_no + 1), 1,
                 COL_YELLOW);
        draw_text(104, 182, "NIVEL", COL_GREEN, 1);
        draw_num(124, 182, (unsigned int)level_no, 1, COL_YELLOW);
    }
    if (has_diamond)
        blit_sprite(116, 178, 2, 8, spr_diamond, 0);
}

static void draw_scene(void)
{
    int i, x, y;
    rect_fast(0, 16, 128, 160, COL_BLUE);       /* piso */
    for (y = 24; y < 168; y += 16)              /* grade do piso */
        for (x = 16; x < 120; x += 16)
            rect_fast(x, y, 1, 1, COL_GREEN);
    /* paredes da borda com vao das portas */
    rect_fast(0, 16, 128, 8, COL_RED);
    rect_fast(0, 168, 128, 8, COL_RED);
    rect_fast(0, 16, 8, 160, COL_RED);
    rect_fast(120, 16, 8, 160, COL_RED);
    if (door_west()) rect_fast(0, 88, 8, 16, COL_BLUE);
    if (door_east()) rect_fast(120, 88, 8, 16, COL_BLUE);
    if (door_north()) rect_fast(56, 16, 16, 8, COL_BLUE);
    if (door_south()) rect_fast(56, 168, 16, 8, COL_BLUE);
    /* tracos amarelos nas paredes */
    for (x = 4; x < 128; x += 12) {
        rect_fast(x, 19, 4, 2, COL_YELLOW);
        rect_fast(x, 171, 4, 2, COL_YELLOW);
    }
    for (y = 28; y < 168; y += 12) {
        rect_fast(3, y, 2, 4, COL_YELLOW);
        rect_fast(123, y, 2, 4, COL_YELLOW);
    }
    if (door_west()) rect_fast(0, 88, 8, 16, COL_BLUE);
    if (door_east()) rect_fast(120, 88, 8, 16, COL_BLUE);
    if (door_north()) rect_fast(56, 16, 16, 8, COL_BLUE);
    if (door_south()) rect_fast(56, 168, 16, 8, COL_BLUE);
    /* blocos internos */
    for (i = 0; i < 5; i++) {
        int bx = blocks[room_no][i][0];
        int by = blocks[room_no][i][1];
        int bw = blocks[room_no][i][2];
        int bh = blocks[room_no][i][3];
        if (bw == 0)
            break;
        rect_fast(bx, by, bw, bh, COL_RED);
        rect_fast(bx, by, bw, 2, COL_YELLOW);
        rect_fast(bx, by + bh - 2, bw, 2, COL_GREEN);
    }
    if (room_no == 0) {         /* plataforma de saida */
        rect_fast(8, 152, 16, 16, COL_GREEN);
        rect_fast(10, 154, 12, 12, COL_YELLOW);
        draw_text(11, 157, "SAI", COL_RED, 1);
    }
    if (room_no == 7) {         /* pedestal + diamante */
        rect_fast(56, 96, 16, 8, COL_GREEN);
        rect_fast(56, 96, 16, 2, COL_YELLOW);
        if (!has_diamond)
            blit_sprite(60, 86, 2, 8, spr_diamond, 0);
    }
    for (i = 0; i < 2; i++) {
        int t = items[room_no][i][0];
        if (t == 0) continue;
        if (item_taken[room_no][i]) continue;
        if (t == 1)
            blit_sprite(items[room_no][i][1], items[room_no][i][2],
                        2, 8, spr_key, 0);
        else if (t == 2)
            blit_sprite(items[room_no][i][1], items[room_no][i][2],
                        2, 8, spr_gem, 0);
        else
            blit_sprite(items[room_no][i][1], items[room_no][i][2],
                        2, 8, spr_energy, 0);
    }
    draw_hud(1);
    draw_footer();
}

static void erase_entities(void)
{
    int i;
    for (i = NSAVE - 1; i >= 0; i--)
        restore_under(i);
}

static void draw_entities(void)
{
    int i;
    for (i = 0; i < 3; i++) {
        if (!guard_on[i]) continue;
        save_under(1 + i, guard_x[i], guard_y[i], 12);
        blit_sprite(guard_x[i], guard_y[i], 2, 12, spr_guard,
                    guard_dir[i] < 0);
    }
    if (bullet_on) {
        save_under(4, bullet_x, bullet_y, 4);
        rect_fast(bullet_x, bullet_y, 4, 4, COL_YELLOW);
        rect_fast(bullet_x + 1, bullet_y + 1, 2, 2, COL_RED);
    }
    for (i = 0; i < 2; i++) {
        if (!ebullet_on[i]) continue;
        save_under(5 + i, ebullet_x[i], ebullet_y[i], 4);
        rect_fast(ebullet_x[i], ebullet_y[i], 4, 4, COL_RED);
        rect_fast(ebullet_x[i] + 1, ebullet_y[i] + 1, 2, 2,
                  COL_YELLOW);
    }
    if (invuln > 0) {
        if (frame_no & 2)
            return;             /* pisca */
    }
    save_under(0, hero_x, hero_y, 12);
    blit_sprite(hero_x, hero_y, 2, 12,
                run_anim ? spr_hero2 : spr_hero, facing == 1);
}

/* ---------------- logica ---------------- */
static int hurt(int amount)
{
    if (invuln > 0)
        return 0;
    energy -= amount;
    invuln = 45;
    sfx_start(3);
    if (energy <= 0) {
        energy = 0;
        return 1;
    }
    return 0;
}

static int try_enter(int target)
{
    if (target == 7) {
        if (keys_found < 3) {
            set_msg("COFRE TRANCADO - 3 CHAVES");
            sfx_start(5);
            return 0;
        }
    }
    room_no = target;
    setup_room();
    draw_scene();
    return 1;
}

static int update_hero(int input, int fire_edge)
{
    int dx = 0, dy = 0, nx, ny, i;
    if (input & MOVE_LEFT)  { dx = -2; facing = 1; }
    if (input & MOVE_RIGHT) { dx = 2;  facing = 0; }
    if (input & MOVE_UP)    { dy = -2; facing = 2; }
    if (input & MOVE_DOWN)  { dy = 2;  facing = 3; }
    if (dx != 0) {
        if (dy != 0)
            dy = 0;             /* 4 direcoes, sem diagonal */
    }
    if (dx != 0) run_anim = (frame_no >> 2) & 1;
    if (dy != 0) run_anim = (frame_no >> 2) & 1;

    nx = hero_x + dx;
    ny = hero_y + dy;
    /* transicoes pelas portas */
    if (dx < 0) {
        if (hero_x <= 6) {
            if (door_west()) {
                if (hero_y + 6 >= 88) {
                    if (hero_y + 6 < 104) {
                        if (try_enter(room_no - 1)) {
                            hero_x = 110;
                            return 0;
                        }
                        return 0;
                    }
                }
            }
        }
    }
    if (dx > 0) {
        if (hero_x >= 112) {
            if (door_east()) {
                if (hero_y + 6 >= 88) {
                    if (hero_y + 6 < 104) {
                        if (try_enter(room_no + 1)) {
                            hero_x = 10;
                            return 0;
                        }
                        return 0;
                    }
                }
            }
        }
    }
    if (dy < 0) {
        if (hero_y <= 22) {
            if (door_north()) {
                if (hero_x + 4 >= 56) {
                    if (hero_x + 4 < 72) {
                        if (try_enter(room_no - 4)) {
                            hero_y = 154;
                            return 0;
                        }
                        return 0;
                    }
                }
            }
        }
    }
    if (dy > 0) {
        if (hero_y >= 156) {
            if (door_south()) {
                if (hero_x + 4 >= 56) {
                    if (hero_x + 4 < 72) {
                        if (try_enter(room_no + 4)) {
                            hero_y = 26;
                            return 0;
                        }
                        return 0;
                    }
                }
            }
        }
    }
    if (!box_hits_wall(nx + 1, hero_y + 1, 6, 10))
        hero_x = nx;
    if (!box_hits_wall(hero_x + 1, ny + 1, 6, 10))
        hero_y = ny;
    if (hero_x < 2) hero_x = 2;
    if (hero_x > 118) hero_x = 118;
    if (hero_y < 18) hero_y = 18;
    if (hero_y > 162) hero_y = 162;

    if (fire_cool > 0)
        fire_cool--;
    if (fire_edge) {
        if (!bullet_on) {
            if (fire_cool == 0) {
                bullet_on = 1;
                shots_fired++;
                fire_cool = 10;
                bullet_x = hero_x + 2;
                bullet_y = hero_y + 4;
                bullet_dx = 0;
                bullet_dy = 0;
                if (facing == 0) bullet_dx = 3;
                if (facing == 1) bullet_dx = -3;
                if (facing == 2) bullet_dy = -3;
                if (facing == 3) bullet_dy = 3;
                sfx_start(1);
            }
        }
    }

    /* itens */
    for (i = 0; i < 2; i++) {
        int t = items[room_no][i][0];
        if (t == 0) continue;
        if (item_taken[room_no][i]) continue;
        if (boxes_overlap(hero_x, hero_y, 8, 12,
                          items[room_no][i][1],
                          items[room_no][i][2], 8, 8)) {
            item_taken[room_no][i] = 1;
            rect_fast(items[room_no][i][1], items[room_no][i][2],
                      8, 8, COL_BLUE);
            if (t == 1) {
                keys_found++;
                add_score(250);
                set_msg("CHAVE ESTRELA!");
                sfx_start(2);
            } else if (t == 2) {
                gems_found++;
                add_score(100);
                set_msg("GEMA +100");
                sfx_start(2);
            } else {
                energy += 40;
                if (energy > 100) energy = 100;
                set_msg("ENERGIA +40");
                sfx_start(2);
            }
        }
    }
    /* diamante */
    if (room_no == 7) {
        if (!has_diamond) {
            if (boxes_overlap(hero_x, hero_y, 8, 12, 60, 86, 8, 8)) {
                has_diamond = 1;
                add_score(1000);
                rect_fast(60, 86, 8, 8, COL_BLUE);
                set_msg("DARK STAR! VOLTE A SAIDA");
                sfx_start(6);
                draw_footer();
            }
        }
    }
    /* saida com o diamante: toma a fortaleza */
    if (room_no == 0) {
        if (has_diamond) {
            if (boxes_overlap(hero_x, hero_y, 8, 12, 8, 152, 16, 16))
                return 2;
        }
    }
    return 0;
}

static int update_bullets(void)
{
    int i, j;
    if (bullet_on) {
        bullet_x += bullet_dx;
        bullet_y += bullet_dy;
        if (wall_at(bullet_x + 2, bullet_y + 2))
            bullet_on = 0;
        if (bullet_x < 2) bullet_on = 0;
        if (bullet_x > 122) bullet_on = 0;
        if (bullet_y < 18) bullet_on = 0;
        if (bullet_y > 170) bullet_on = 0;
        if (bullet_on) {
            for (i = 0; i < 3; i++) {
                if (!guard_on[i]) continue;
                if (boxes_overlap(bullet_x, bullet_y, 4, 4,
                                  guard_x[i], guard_y[i], 8, 12)) {
                    bullet_on = 0;
                    guard_hp[i]--;
                    sfx_start(5);
                    if (guard_hp[i] <= 0) {
                        guard_on[i] = 0;
                        kills_count++;
                        add_score(150);
                        set_msg("GUARDA DESTRUIDO +150");
                    }
                    break;
                }
            }
        }
    }
    for (j = 0; j < 2; j++) {
        if (!ebullet_on[j]) continue;
        ebullet_x[j] += ebullet_dx[j];
        ebullet_y[j] += ebullet_dy[j];
        if (wall_at(ebullet_x[j] + 2, ebullet_y[j] + 2))
            ebullet_on[j] = 0;
        if (ebullet_x[j] < 2) ebullet_on[j] = 0;
        if (ebullet_x[j] > 122) ebullet_on[j] = 0;
        if (ebullet_y[j] < 18) ebullet_on[j] = 0;
        if (ebullet_y[j] > 170) ebullet_on[j] = 0;
        if (ebullet_on[j]) {
            if (boxes_overlap(ebullet_x[j], ebullet_y[j], 4, 4,
                              hero_x, hero_y, 8, 12)) {
                ebullet_on[j] = 0;
                if (hurt(20))
                    return 1;
            }
        }
    }
    return 0;
}

static int update_guards(void)
{
    int i;
    int step_every = 4 - level_no;
    if (step_every < 1) step_every = 1;
    for (i = 0; i < 3; i++) {
        int nx, ny;
        if (!guard_on[i]) continue;
        if ((frame_no % step_every) == 0) {
            nx = guard_x[i];
            ny = guard_y[i];
            if (guard_axis[i] == 0)
                nx += guard_dir[i];
            else
                ny += guard_dir[i];
            if (guard_axis[i] == 0) {
                if (nx < guard_min[i]) { nx = guard_min[i]; guard_dir[i] = 1; }
                if (nx > guard_max[i]) { nx = guard_max[i]; guard_dir[i] = -1; }
            } else {
                if (ny < guard_min[i]) { ny = guard_min[i]; guard_dir[i] = 1; }
                if (ny > guard_max[i]) { ny = guard_max[i]; guard_dir[i] = -1; }
            }
            if (!box_hits_wall(nx + 1, ny + 1, 6, 10)) {
                guard_x[i] = nx;
                guard_y[i] = ny;
            } else {
                guard_dir[i] = -guard_dir[i];
            }
        }
        /* tiro do guarda quando alinhado */
        if (guard_shot_t[i] > 0)
            guard_shot_t[i]--;
        if (guard_shot_t[i] == 0) {
            int slot = -1;
            int adx = hero_x - guard_x[i];
            int ady = hero_y - guard_y[i];
            if (adx < 0) adx = -adx;
            if (ady < 0) ady = -ady;
            if (!ebullet_on[0]) slot = 0;
            else if (!ebullet_on[1]) slot = 1;
            if (slot >= 0) {
                if (adx < 7) {
                    if (ady > 16) {
                        ebullet_on[slot] = 1;
                        ebullet_x[slot] = guard_x[i] + 2;
                        ebullet_y[slot] = guard_y[i] + 4;
                        ebullet_dx[slot] = 0;
                        ebullet_dy[slot] = hero_y > guard_y[i] ? 2 : -2;
                        guard_shot_t[i] = 110 + rnd(90) - level_no * 8;
                    }
                } else if (ady < 7) {
                    if (adx > 16) {
                        ebullet_on[slot] = 1;
                        ebullet_x[slot] = guard_x[i] + 2;
                        ebullet_y[slot] = guard_y[i] + 4;
                        ebullet_dy[slot] = 0;
                        ebullet_dx[slot] = hero_x > guard_x[i] ? 2 : -2;
                        guard_shot_t[i] = 110 + rnd(90) - level_no * 8;
                    }
                }
            }
            if (guard_shot_t[i] <= 0)
                guard_shot_t[i] = 40;
            if (guard_shot_t[i] < 35)
                guard_shot_t[i] = 35;
        }
        if (boxes_overlap(hero_x, hero_y, 8, 12,
                          guard_x[i], guard_y[i], 8, 12)) {
            if (hurt(15))
                return 1;
        }
    }
    return 0;
}

static void reset_level(void)
{
    int i, j;
    keys_found = 0;
    has_diamond = 0;
    energy = 100;
    room_no = 0;
    hero_x = 24;
    hero_y = 92;
    facing = 0;
    invuln = 60;
    for (i = 0; i < 8; i++)
        for (j = 0; j < 2; j++)
            item_taken[i][j] = 0;
    setup_room();
    draw_scene();
}

static void play_game(void)
{
    int prev_input = 0xFFFF;
    static unsigned int last_ticks;

    score = 0;
    lives = 3;
    level_no = 1;
    kills_count = 0;
    deaths_count = 0;
    shots_fired = 0;
    gems_found = 0;
    wins_count = 0;
    rng_state = (int)ticks | 1;
    msg_frames = 0;
    msg_text = "";
    reset_level();
    set_msg("ACHE 3 CHAVES E O DIAMANTE");
    draw_footer();
    last_ticks = ticks;

    while (lives > 0) {
        int input, dt, step, result = 0;
        unsigned int now = ticks;
        dt = (int)((now - last_ticks) / 12U);
        last_ticks = now;
        if (dt < 1) dt = 1;
        if (dt > 3) dt = 3;
        frame_no++;

        if (room_no != drawn_room) {    /* poke/transicao externa */
            setup_room();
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
                result = update_hero(input, fire_edge);
            if (result == 0)
                result = update_bullets();
            if (result == 0)
                result = update_guards();
            if (invuln > 0)
                invuln--;
        }
        prev_input = input;

        if (msg_frames > 0) {
            msg_frames--;
            if (msg_frames == 0)
                draw_footer();
        }

        if (result == 2) {              /* tomou a fortaleza */
            int i;
            wins_count++;
            add_score(2000 + energy * 10);
            draw_entities();
            draw_hud(0);
            sfx_start(6);
            rect_fast(14, 64, 100, 56, COL_GREEN);
            rect_fast(16, 66, 96, 52, COL_BLUE);
            draw_text_c(72, "FORTALEZA TOMADA!", COL_YELLOW, 1);
            draw_text_c(84, "DARK STAR DIAMOND", COL_GREEN, 1);
            draw_text_c(94, "E SEU!", COL_GREEN, 1);
            draw_text(36, 106, "PONTOS", COL_GREEN, 1);
            draw_num(62, 106, score, 5, COL_YELLOW);
            for (i = 0; i < 90; i++) {
                sfx_tick(1);
                frame_wait();
                frame_no++;
            }
            sound_off();
            level_no++;
            reset_level();
            set_msg("NIVEL NOVO - GUARDAS RAPIDOS");
            draw_footer();
            prev_input = 0xFFFF;
            continue;
        }
        if (result == 1) {              /* morreu */
            int i;
            lives--;
            deaths_count++;
            draw_hud(0);
            sfx_start(4);
            for (i = 0; i < 40; i++) {
                if (i & 4)
                    rect_fast(hero_x, hero_y, 8, 12, COL_RED);
                else
                    rect_fast(hero_x, hero_y, 8, 12, COL_YELLOW);
                sfx_tick(1);
                frame_wait();
                frame_no++;
            }
            sound_off();
            if (lives <= 0)
                return;
            energy = 100;
            room_no = 0;
            hero_x = 24;
            hero_y = 92;
            invuln = 90;
            setup_room();
            draw_scene();
            set_msg("DE VOLTA A ENTRADA");
            draw_footer();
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
    rect_fast(0, 0, 128, 192, COL_BLUE);
    rect_fast(0, 0, 128, 10, COL_RED);
    rect_fast(0, 182, 128, 10, COL_RED);
    for (i = 4; i < 128; i += 12) {
        rect_fast(i, 3, 4, 3, COL_YELLOW);
        rect_fast(i, 185, 4, 3, COL_YELLOW);
    }
    draw_text_c(20, "TAKE", COL_RED, 4);
    draw_text_c(18, "TAKE", COL_YELLOW, 4);
    draw_text_c(42, "OVER", COL_RED, 4);
    draw_text_c(40, "OVER", COL_YELLOW, 4);
    draw_text_c(64, "MC-1000", COL_GREEN, 2);
    rect_fast(20, 88, 16, 3, COL_GREEN);
    rect_fast(56, 88, 16, 3, COL_GREEN);
    rect_fast(92, 88, 16, 3, COL_GREEN);
    blit_sprite(60, 78, 2, 8, spr_diamond, 0);
    draw_text_c(96, "O DARK STAR DIAMOND", COL_YELLOW, 1);
    draw_text_c(105, "ESTA NO COFRE DA FORTALEZA", COL_GREEN, 1);
    draw_text_c(114, "ACHE 3 CHAVES ESTRELA", COL_GREEN, 1);
    draw_text_c(123, "PEGUE O DIAMANTE E SAIA", COL_GREEN, 1);
    draw_text_c(134, "O P MOVE - Q SOBE A DESCE", COL_YELLOW, 1);
    draw_text_c(143, "M OU FOGO ATIRA", COL_YELLOW, 1);
    draw_text_c(154, "EXIGE ROM B + PL48 48K", COL_RED, 1);
    if (hi_score > 0) {
        draw_text(30, 164, "RECORDE", COL_GREEN, 1);
        draw_num(62, 164, hi_score, 5, COL_YELLOW);
    }
    hero_x = 24;
    hero_y = 76;
    guard_x[0] = 96;
    guard_y[0] = 76;
    guard_on[0] = 1;
    guard_on[1] = 0;
    guard_on[2] = 0;
    bullet_on = 0;
    ebullet_on[0] = 0;
    ebullet_on[1] = 0;
    invuln = 0;
    facing = 0;
    run_anim = 0;
    for (i = 0; i < NSAVE; i++)
        save_on[i] = 0;
    draw_entities();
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
            rect_fast(8, 170, 112, 7, COL_BLUE);
            if ((frame_no >> 4) & 1)
                draw_text_c(171, "M TECLADO - FOGO JOYSTICK",
                            COL_YELLOW, 1);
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
    draw_text(26, 86, "PONTOS", COL_GREEN, 1);
    draw_num(54, 86, score, 5, COL_YELLOW);
    draw_text(26, 96, "GUARDAS", COL_GREEN, 1);
    draw_num(58, 96, (unsigned int)kills_count, 2, COL_YELLOW);
    draw_text(26, 106, "RECORDE", COL_GREEN, 1);
    draw_num(58, 106, hi_score, 5, COL_YELLOW);
    if (score >= hi_score) {
        if (score > 0)
            draw_text_c(118, "NOVO RECORDE!", COL_RED, 1);
    }
    draw_text_c(128, "FOGO VOLTA", COL_GREEN, 1);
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
