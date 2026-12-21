/*
 * PYRAMID MC-1000 - conversao homebrew para o CCE MC-1000
 * ----------------------------------------------------------------
 * Recriacao ORIGINAL, escrita do zero em C (z88dk, alvo +mc1000),
 * inspirada no Pyramid do NEC PC-6001 (aventura em tempo real de
 * escavacao/climb dentro da piramide; ver README sobre a
 * identificacao nas descricoes publicas). Nenhuma ROM foi baixada
 * e nenhum codigo, desenho ou som do original foi copiado:
 * camaras, sprites e sons sao originais. Conjunto
 * "PC 6001 - PL48 + MC 1000": EXIGE ROM B + expansao PL48
 * (48 KB) - o binario passa dos 16 KB da maquina base.
 * Credito: Preparado por Marcelo Coelho Silva.
 *
 * Motor reaproveitado dos portes provados (Freeway/H.E.R.O./
 * Canyon Climber MC-1000): modo de jogo (gaming/TLOAD), pagina
 * de variaveis reinicializada, placar espelhado, IRQ da ROM NAO
 * encadeada, IRQ propria de 368 Hz, matriz direta pelo AY-3-8910
 * reescrevendo o reg7 a cada varredura, modo de entrada escolhido
 * por quem comeca (M = teclado, fogo = joystick; sem misturar),
 * desenho incremental com save-under.
 *
 * Video CG6 128x192, CSS=0 (verde/amarelo/azul/vermelho): azul e
 * a sombra do interior, vermelho a pedra, amarelo a areia e o
 * tesouro, verde escadas/porta/espinhos. CSS=1 tiraria o azul e
 * o verde que separam sombra, escada e perigo.
 *
 * Jogo: 12 camaras; pegue os 3 tesouros e a chave, suba as
 * escadas e saia pela porta. Fogo cava a areia a frente (o
 * buraco fecha em segundos e enterra quem estiver dentro),
 * mumias perseguem e sobem escadas, escorpioes patrulham,
 * espinhos e a pedra rolante matam, o ar acaba.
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
#define NCHAMBER    12
#define NENEMY      3
static void plot(int x, int y, unsigned char c);
static void rect_fast(int x, int y, int w, int h, unsigned char c);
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



/* sprites originais */
static const unsigned char spr_hero1[] = { 0x3F,0x15,0xFC,0x54,0xFF,0x55,0xFF,0x55,0x3F,0x15,0xFC,0x54,0x0F,0x07,0xF0,0xD0,0x0F,0x05,0xF0,0x50,0x3F,0x00,0xFC,0x00,0xFF,0x00,0xFF,0x00,0xCF,0x00,0xF3,0x00,0x0F,0x0A,0xF0,0xA0,0x3F,0x2A,0xFC,0xA8,0x3C,0x28,0x3C,0x28,0x3C,0x28,0x3C,0x28,0x3C,0x28,0x3C,0x28,0xF0,0xF0,0x0F,0x0F }; /* 8x14 wb=2 */
static const unsigned char spr_hero2[] = { 0x3F,0x15,0xFC,0x54,0xFF,0x55,0xFF,0x55,0x3F,0x15,0xFC,0x54,0x0F,0x07,0xF0,0xD0,0x0F,0x05,0xF0,0x50,0x3F,0x00,0xFC,0x00,0xFF,0x00,0xFF,0x00,0x3F,0x00,0xFC,0x00,0x0F,0x0A,0xF0,0xA0,0x3F,0x2A,0xFC,0xA8,0x0F,0x0A,0xF0,0xA0,0x3C,0x28,0x3C,0x28,0xF0,0xA0,0x0F,0x0A,0xF0,0xF0,0x0F,0x0F }; /* 8x14 wb=2 */
static const unsigned char spr_mummy1[] = { 0x3F,0x15,0xFC,0x54,0xFF,0x55,0xFF,0x55,0xFF,0x7D,0xFF,0x7D,0x3F,0x15,0xFC,0x54,0xFF,0x05,0xFF,0x50,0x3F,0x15,0xFC,0x54,0xFF,0x55,0xFF,0x55,0xCF,0x41,0xF3,0x41,0x3F,0x15,0xFC,0x54,0x3C,0x14,0x3C,0x14,0x3C,0x14,0x3C,0x14,0x3C,0x14,0x3C,0x14,0x3C,0x14,0x3C,0x14,0xF0,0x00,0x0F,0x00 }; /* 8x14 wb=2 */
static const unsigned char spr_mummy2[] = { 0x3F,0x15,0xFC,0x54,0xFF,0x55,0xFF,0x55,0xFF,0x7D,0xFF,0x7D,0x3F,0x15,0xFC,0x54,0x3F,0x15,0xFC,0x54,0xFF,0x05,0xFF,0x50,0xFF,0x55,0xFF,0x55,0x3F,0x10,0xFC,0x04,0x3F,0x15,0xFC,0x54,0x0F,0x05,0xF0,0x50,0x3C,0x14,0x3C,0x14,0xF0,0x50,0x0F,0x05,0xF0,0x50,0x0F,0x05,0xF0,0x00,0x0F,0x00 }; /* 8x14 wb=2 */
static const unsigned char spr_scorp[] = { 0xC0,0xC0,0x00,0x00,0x03,0x03,0xF0,0xF0,0x00,0x00,0x0F,0x0F,0x3F,0x3F,0x00,0x00,0xFC,0xFC,0x0F,0x0F,0xFF,0xFF,0xF0,0xF0,0x3F,0x35,0xFF,0x55,0xFC,0x5C,0xFF,0xF7,0xFF,0x7D,0xFF,0xDF,0xCC,0xCC,0xC3,0xC3,0x33,0x33,0x00,0x00,0x00,0x00,0x00,0x00 }; /* 12x8 wb=3 */
static const unsigned char spr_key[] = { 0x3C,0x14,0x00,0x00,0xC3,0x41,0x00,0x00,0xC3,0x41,0xFF,0x55,0x3C,0x14,0xCC,0x44,0x00,0x00,0xCC,0x44,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00 }; /* 8x8 wb=2 */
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

/* camaras originais */
static const char *chamber_map[NCHAMBER][11] = {
    { "################", "#..T.......D.B.#", "#####H##########", "#....H..T......#", "##########H#####", "#.K....M..H....#", "####H###########", "#...H....T..S..#", "#######====H####", "#.P........H^..#", "################" },
    { "################", "#BD.........T..#", "##########H#####", "#.T.......H..K.#", "#####H##########", "#....H..M......#", "#######====#H###", "#.....T..S..H..#", "###H#####===####", "#..H..^^.....P.#", "################" },
    { "################", "#.....B.T....D.#", "####H###########", "#...H.....T....#", "######====##H###", "#..M........H..#", "######H#########", "#.T...H..S...K.#", "###====######H##", "#P...M..^....H.#", "################" },
    { "################", "#...T..D.....KB#", "#####===###H####", "#..........HT..#", "###H############", "#..H......M....#", "########====#H##", "#.S.....T....H.#", "#####H##########", "#.P..H...^^.M..#", "################" },
    { "################", "#..D....B...T..#", "######H#########", "#.....H.T......#", "########===##H##", "#.....M.....KH.#", "###H############", "#..H..S.....T..#", "#####=====H#####", "#.M.......H.^P.#", "################" },
    { "################", "#.B..D...T.....#", "#############H##", "#.K.........TH.#", "######H#########", "#.....H.M......#", "#####====##H####", "#.......T..H.S.#", "####H######===##", "#P..H.^..M.....#", "################" },
    { "################", "#..T..B......D.#", "#########H######", "#........H..T..#", "##H##=====######", "#.H......M.....#", "#####H##########", "#..T.H..K...S..#", "#######====#H###", "#...M.....^^HP.#", "################" },
    { "################", "#B.........TD..#", "###H#####====###", "#..H.T.........#", "########H#######", "#...K...H..M...#", "###====######H##", "#...S.....T..H.#", "######H#########", "#.P...H.^......#", "################" },
    { "################", "#.K....B.T..D..#", "#####H##########", "#..T.H.........#", "###########H####", "#...M......H...#", "#######H##===###", "#..S...H....T..#", "#########====H##", "#P....M...^..H.#", "################" },
    { "################", "#.D...T..B.....#", "############H###", "#...........HT.#", "####H##====#####", "#...H.......M..#", "##########H#####", "#.....S.T.H..K.#", "###H#====#######", "#..H...^^....P.#", "################" },
    { "################", "#...B.......TD.#", "#######H##===###", "#..K...H.T.....#", "############H###", "#.......M...H..#", "####H#=====#####", "#.T.H......S...#", "#########H######", "#P...M...H..^..#", "################" },
    { "################", "#...T.D......B.#", "##########H#####", "#.........H.T..#", "#####H#####===##", "#....H...M...K.#", "#######===##H###", "#....S......HT.#", "###====H########", "#.P....H.^..M..#", "################" },
};
static const char *chamber_name[NCHAMBER] = { "ENTRADA", "GALERIA", "TUMBA", "OFERENDAS", "ESCORPIOES", "MUMIAS", "AREIA MOVEDICA", "CAMARA DO SOL", "RIO SUBTERRANEO", "GUARDIOES", "TESOURO", "FARAO" };
static const char *chamber_hint[NCHAMBER] = { "PEGUE TESOUROS E A CHAVE", "CAVE A AREIA COM O FOGO", "MUMIAS SEGUEM VOCE", "ESPINHOS MATAM", "ESCORPIOES PATRULHAM", "ENTERRE A MUMIA NA AREIA", "A AREIA VOLTA EM SEGUNDOS", "CUIDADO COM A PEDRA", "O AR ACABA - CORRA", "A PORTA ABRE COM A CHAVE", "QUASE LA - SUBA", "O TESOURO DO FARAO" };
static const unsigned char frieze[NCHAMBER][192] = {
    { 197,7,137,142,17,147,228,239,77,130,198,248,211,102,8,65,146,152,89,153,207,134,237,162,106,71,74,20,204,207,189,160,102,192,29,180,71,60,11,72,227,9,143,53,87,133,244,37,128,4,70,191,30,239,169,130,229,175,126,237,1,177,225,20,125,57,28,205,46,36,3,23,155,52,39,242,93,210,167,105,176,206,8,42,106,211,195,36,29,71,45,201,169,241,130,40,221,209,116,155,57,105,50,62,174,151,239,236,223,87,60,157,78,27,8,48,236,34,232,232,111,231,145,63,111,116,225,254,201,208,32,204,203,69,17,80,143,181,55,193,140,20,225,149,35,207,13,163,246,64,194,94,226,73,191,130,138,251,5,173,240,170,203,88,101,163,253,248,14,35,148,152,204,14,201,20,74,151,0,39,131,161,177,185,85,105,161,192,142,65,215,249 },
    { 87,95,148,45,249,155,210,73,165,80,87,134,235,82,231,134,153,73,97,226,239,87,186,168,207,20,209,244,174,116,237,199,211,83,221,98,202,117,3,122,57,219,68,251,67,102,143,247,254,218,70,161,141,17,137,250,4,23,76,148,84,240,18,37,116,209,84,42,0,1,212,198,101,95,60,226,200,141,172,229,252,218,157,220,99,122,27,192,34,24,185,129,223,52,140,223,184,120,96,108,251,214,103,118,136,58,212,225,255,224,221,27,11,235,221,224,95,149,47,11,103,176,196,85,38,146,160,93,62,218,155,122,215,214,178,217,53,57,43,48,12,97,154,94,13,174,72,64,57,209,55,235,12,84,82,127,118,223,177,124,217,39,245,83,13,242,84,34,66,203,24,150,222,1,143,102,39,226,224,35,114,111,14,249,200,234,33,31,2,221,215,82 },
    { 192,37,19,1,181,123,60,44,150,40,211,142,155,83,14,146,42,132,218,45,9,145,208,126,43,187,186,209,3,111,61,81,84,160,240,211,36,171,80,8,197,218,135,85,242,43,158,36,53,125,235,108,78,233,33,113,181,48,243,134,64,81,100,48,125,114,183,87,248,31,176,67,2,45,184,84,63,202,36,82,7,236,177,73,25,89,244,78,226,12,42,195,37,134,222,248,150,134,248,240,203,56,119,135,163,2,153,46,38,141,172,109,108,208,102,203,199,253,49,253,71,165,191,219,174,169,141,185,82,244,114,196,28,140,73,178,221,165,243,7,64,190,79,78,28,8,169,203,48,244,121,232,27,154,231,188,247,209,129,229,131,78,62,252,176,82,40,36,157,1,151,216,56,150,227,154,77,117,201,2,229,36,143,160,61,10,31,220,216,72,20,8 },
    { 9,59,119,162,113,204,150,225,250,175,43,181,20,111,58,29,2,69,159,232,70,254,18,93,117,162,0,79,217,254,243,83,16,85,253,211,27,197,225,39,218,78,45,113,53,11,157,204,58,84,236,1,131,219,206,159,127,97,29,162,141,136,71,50,160,143,218,163,227,10,201,207,224,53,121,241,156,40,243,202,201,63,15,124,60,224,238,128,177,71,51,108,236,234,229,51,68,194,222,73,5,254,84,14,151,23,12,172,236,141,190,165,100,45,41,239,144,73,84,154,126,220,242,128,16,128,42,101,229,12,123,216,188,95,62,231,139,145,117,23,23,158,208,201,106,118,27,191,200,216,162,186,219,59,40,139,244,22,159,164,164,222,44,197,22,145,52,105,196,133,227,206,247,198,171,3,209,74,180,124,35,84,44,190,243,95,134,145,203,85,39,68 },
    { 193,190,191,194,58,187,96,168,151,48,168,10,233,221,153,211,221,56,99,52,114,214,29,12,233,36,8,161,88,141,129,248,111,238,180,253,135,148,138,111,102,89,140,97,208,243,48,49,24,219,173,99,61,173,175,208,5,232,134,33,103,77,78,35,190,238,202,83,126,77,20,160,146,216,52,57,148,236,1,221,99,177,185,188,194,170,107,9,89,38,106,51,164,63,27,195,111,164,89,198,39,157,93,195,94,229,107,243,11,254,42,149,169,243,135,170,120,157,229,238,8,161,53,198,243,231,119,193,151,122,19,252,89,211,156,81,97,242,41,165,16,68,93,73,76,210,34,4,23,180,44,190,76,0,208,109,175,159,241,195,245,163,16,10,116,93,161,84,35,22,116,38,162,249,57,163,99,67,229,199,157,229,36,115,121,95,222,94,111,24,2,36 },
    { 120,102,178,70,101,131,109,153,114,212,207,69,86,108,53,194,246,231,143,161,14,120,72,254,97,198,46,192,13,5,234,195,94,185,132,221,31,163,229,251,210,186,7,232,225,21,125,199,11,180,46,6,48,92,118,158,246,182,240,158,202,253,99,163,237,114,251,155,12,27,174,139,22,38,99,102,12,13,98,90,216,31,98,163,105,237,58,225,149,244,128,224,59,8,102,156,149,139,230,144,134,129,29,45,244,11,188,234,76,6,45,62,134,179,182,167,156,94,207,244,195,40,41,49,224,35,243,20,193,5,220,174,138,246,106,180,130,34,17,165,242,112,50,59,63,102,126,170,165,120,46,11,53,34,228,11,177,133,248,79,71,122,8,36,230,77,239,15,215,79,162,64,140,17,199,54,77,154,31,165,122,97,111,39,153,121,140,30,108,150,156,231 },
    { 166,107,94,79,76,94,177,189,135,115,228,153,121,42,139,197,91,138,87,51,150,84,30,170,89,31,221,209,26,228,59,194,209,174,105,107,8,204,225,210,89,79,98,60,136,3,141,80,28,137,219,235,103,19,126,135,113,160,69,33,116,158,221,228,99,230,64,217,95,127,173,157,205,25,142,205,254,153,129,156,221,8,246,132,253,161,117,159,22,77,64,47,116,60,149,145,190,40,3,205,154,179,199,222,217,229,204,1,20,145,175,42,66,147,120,230,77,130,19,245,202,114,228,226,179,91,80,0,143,140,208,230,163,160,105,174,110,67,41,14,65,202,95,178,58,193,106,63,115,3,110,189,30,167,51,226,81,231,192,125,135,113,82,39,152,230,157,6,130,238,169,131,104,18,39,52,42,157,76,201,150,231,107,7,30,159,49,231,222,240,211,163 },
    { 202,231,129,100,14,159,149,111,66,32,70,254,69,225,201,157,30,102,232,143,136,45,7,51,76,36,217,112,185,151,223,156,150,72,70,77,214,180,209,114,40,96,134,177,44,58,58,22,68,199,31,95,233,51,159,225,174,160,223,128,60,192,206,171,177,175,116,140,1,247,135,199,229,212,119,29,76,98,14,30,117,235,84,191,178,91,53,202,0,217,121,253,150,132,114,43,0,83,56,107,189,139,178,176,215,63,57,54,24,52,162,164,73,109,4,244,80,163,68,36,82,216,93,115,238,237,132,54,74,233,93,65,99,116,10,179,95,113,69,146,232,53,11,252,130,147,52,96,190,224,156,198,19,44,207,74,249,202,65,17,175,158,41,253,185,26,106,87,111,141,66,130,72,19,243,251,226,212,252,225,206,136,12,52,43,36,194,246,81,50,62,7 },
    { 122,212,148,18,183,39,9,100,86,235,85,164,140,249,251,73,112,145,250,92,46,85,226,240,52,8,252,88,102,57,85,151,156,183,25,79,78,77,245,145,224,165,19,54,41,94,65,131,218,210,28,58,171,52,53,228,85,154,156,108,14,81,201,183,93,65,53,4,220,110,16,126,238,155,52,94,122,72,49,65,69,210,37,33,101,242,209,3,17,158,56,168,44,153,91,69,200,121,56,239,86,225,17,157,127,237,136,184,105,34,125,123,82,0,216,208,127,238,40,192,9,195,93,42,179,147,253,88,190,27,105,236,152,145,171,39,193,245,207,49,227,240,193,246,58,242,32,193,146,186,109,99,110,231,157,56,175,106,168,206,247,53,183,111,170,225,11,58,143,81,114,38,110,7,69,155,219,190,231,116,69,46,176,189,231,95,38,5,0,172,254,121 },
    { 185,90,131,65,99,79,146,87,146,108,238,235,115,170,164,186,105,232,238,216,161,230,76,1,231,241,44,103,222,109,206,209,225,44,245,55,95,90,0,117,157,147,161,32,102,70,67,70,29,64,131,107,44,136,89,85,223,255,172,158,247,186,252,0,190,16,210,203,9,15,228,89,93,182,212,252,100,5,138,46,107,251,155,41,67,138,10,18,124,172,154,230,3,199,194,226,73,25,254,214,150,169,90,220,96,174,107,89,43,194,79,239,147,75,200,119,148,127,65,76,74,37,102,140,37,146,59,191,133,165,70,176,127,141,106,181,230,148,63,101,200,225,183,0,250,187,235,166,171,8,17,255,21,29,110,10,40,72,217,85,193,214,132,112,232,91,163,180,5,39,8,78,84,173,85,193,108,39,160,119,194,117,69,57,251,10,205,246,40,41,40,0 },
    { 225,124,5,13,203,149,231,191,233,76,128,208,21,10,229,141,249,138,155,183,195,171,217,99,18,179,21,221,113,197,187,201,15,154,69,114,97,39,16,228,174,76,182,11,155,60,65,160,183,91,50,102,214,61,159,17,169,143,59,149,20,178,50,156,143,39,149,164,209,29,131,96,57,219,123,30,23,25,194,23,96,239,169,146,133,205,182,146,187,53,99,191,190,198,242,8,65,59,94,174,36,106,72,196,91,69,170,175,5,126,52,39,94,150,52,34,1,50,80,204,99,130,173,250,99,171,73,25,186,126,185,208,133,125,77,197,249,149,53,182,210,19,225,123,173,87,244,139,90,129,214,216,213,193,160,12,75,230,139,238,18,59,66,248,52,49,180,79,57,97,39,175,201,81,56,221,13,100,198,154,186,186,34,100,38,126,183,52,196,94,4,3 },
    { 25,97,140,133,4,209,239,81,109,77,185,220,113,76,229,150,4,182,0,140,213,68,128,195,109,207,118,5,57,125,64,45,203,185,4,115,24,102,0,171,129,182,213,252,223,126,213,13,56,140,108,50,147,62,207,79,249,232,67,253,255,121,75,143,83,88,42,108,4,182,123,98,103,21,90,174,123,1,13,115,43,112,182,177,110,209,80,133,217,177,181,32,210,97,4,119,222,216,59,174,227,220,34,19,205,232,125,125,187,116,118,181,45,127,92,153,55,90,34,218,20,180,173,64,165,44,37,60,134,42,31,26,118,165,97,64,4,210,175,83,181,246,132,104,192,5,183,38,33,7,109,127,219,68,103,193,192,122,217,192,60,164,110,227,31,157,188,27,197,244,140,151,50,3,228,151,183,145,131,130,232,62,173,202,64,103,248,158,190,9,90,28 },
};
/* ---------------- som (AY-3-8910) ----------------
 * Canal A: efeitos e musica original simples. Mixer 0x5C: IOA
 * saida, IOB entrada (matriz), tom A ligado. A varredura da
 * matriz reescreve este mesmo valor no reg7. */
static int sfx_frames;
static int sfx_kind; /*1 pulo 2 tesouro 3 cavar 4 morte 5 enterrada
                        6 camara vencida 7 chave 8 pedra rolando*/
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
static void ay_init(void)
{
    ay_write(7, AY_MIXER);
    ay_tone(0, 0, 0);
    ay_tone(1, 0, 0);
    ay_tone(2, 0, 0);
    sfx_frames = 0;
}
static void sound_off(void)
{
    ay_tone(0, 0, 0);
    sfx_frames = 0;
}
static void sfx_start(int kind)
{
    sfx_kind = kind;
    if (kind == 1) sfx_frames = 10;
    else if (kind == 2) sfx_frames = 24;
    else if (kind == 3) sfx_frames = 12;
    else if (kind == 4) sfx_frames = 40;
    else if (kind == 5) sfx_frames = 20;
    else if (kind == 6) sfx_frames = 60;
    else if (kind == 7) sfx_frames = 30;
    else sfx_frames = 16;
}
/* melodia original curta (periodos AY), toca sem efeito */
static const int tune[32] = {
    382,382,0,303,382,0,255,303, 382,382,0,303,227,0,255,0,
    303,303,0,255,303,0,227,255, 191,0,227,0,255,0,0,0
};
static int tune_pos;
static int tune_timer;
static void sfx_tick(int dt)
{
    if (sfx_frames > 0) {
        sfx_frames -= dt;
        if (sfx_frames <= 0) {
            ay_tone(0, 0, 0);
        } else if (sfx_kind == 1) {
            ay_tone(0, 60 + sfx_frames * 18, 10);
        } else if (sfx_kind == 2) {
            ay_tone(0, 191 - ((24 - sfx_frames) / 6) * 32, 11);
        } else if (sfx_kind == 3) {
            ay_tone(0, 900 - sfx_frames * 40, 9);
        } else if (sfx_kind == 4) {
            ay_tone(0, 100 + (40 - sfx_frames) * 14, 12);
        } else if (sfx_kind == 5) {
            ay_tone(0, 500 - sfx_frames * 18, 11);
        } else if (sfx_kind == 6) {
            ay_tone(0, 255 - ((60 - sfx_frames) / 12) * 40, 11);
        } else if (sfx_kind == 7) {
            ay_tone(0, 160 - ((30 - sfx_frames) / 10) * 40, 11);
        } else {
            ay_tone(0, 700, 8);
        }
        return;
    }
    tune_timer -= dt;
    if (tune_timer <= 0) {
        int p;
        tune_timer = 14;
        p = tune[tune_pos];
        tune_pos++;
        if (tune_pos >= 32)
            tune_pos = 0;
        if (p > 0)
            ay_tone(0, p, 6);
        else
            ay_tone(0, 0, 0);
    }
}

/* ---------------- estado exposto (smoke test le pelo.map) ------- */
int hero_x, hero_y;
int screen_no;                  /* camara 0..11 */
int level_no;                   /* volta completa = nivel + 1 */
unsigned int score;
int lives;
int hero_state;                 /* 0 livre, 1 na escada */
int jumps_count;
int digs_count;
int deaths_count;
int screens_cleared;
int treasures_found;
int treasures_total;
int has_key;
int time_left;
int hole_count;
int buried_count;
int enemy_x[NENEMY], enemy_y[NENEMY], enemy_on[NENEMY];
int enemy_type[NENEMY];         /* 0 mumia, 1 escorpiao */
int boulder_x, boulder_y, boulder_on;
int invuln;
int hazard_speed;

static unsigned int hi_score;
static int facing;
static int hero_vy;
static int grounded;
static int frame_no;
static int drawn_screen;
static int rng_state;
static int start_x, start_y;
static int door_col;
static int chute_col;
static int enemy_dir[NENEMY];
static int enemy_vy[NENEMY];
static int enemy_climb[NENEMY];
static int enemy_spawn_x[NENEMY], enemy_spawn_y[NENEMY];
static int enemy_spawn_type[NENEMY];
static int n_enemy_spawn;
static int boulder_dir, boulder_vy, boulder_timer;
static int time_timer;
static int banner_frames;
static int run_anim;
static char grid[11][16];
static unsigned char hole_t[11][16];
static int tile_dirty[11][16];
static int dirty_row[24], dirty_col[24], n_dirty;
static int hole_row[8], hole_col[8];
static void mark_dirty(int row, int col)
{
    if (tile_dirty[row][col]) return;
    tile_dirty[row][col] = 1;
    if (n_dirty < 24) {
        dirty_row[n_dirty] = row;
        dirty_col[n_dirty] = col;
        n_dirty++;
    }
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

/* ---------------- grade da camara ---------------- */
static char tile_at(int col, int row)
{
    if (col < 0) return '#';
    if (col > 15) return '#';
    if (row < 0) return '#';
    if (row > 10) return '#';
    return grid[row][col];
}
static int tile_solid(int col, int row)
{
    char t = tile_at(col, row);
    if (t == '#') return 1;
    if (t == '=') return 1;
    return 0;
}
static int solid_px(int x, int y)
{
    char t;
    if (y < HUD_H) return 1;
    if (x < 0) return 1;
    if (x > 127) return 1;
    t = grid[(y - HUD_H) >> 4][x >> 3];
    if (t == '#') return 1;
    if (t == '=') return 1;
    return 0;
}
static int ladder_px(int x, int y)
{
    if (y < HUD_H) return 0;
    if (grid[(y - HUD_H) >> 4][x >> 3] == 'H') return 1;
    return 0;
}
static int support_px(int x, int feet)
{
    if (solid_px(x + 1, feet)) return 1;
    if (solid_px(x + 6, feet)) return 1;
    return 0;
}
static int box_solid(int x, int y)
{
    if (solid_px(x + 1, y + 2)) return 1;
    if (solid_px(x + 6, y + 2)) return 1;
    if (solid_px(x + 1, y + 7)) return 1;
    if (solid_px(x + 6, y + 7)) return 1;
    if (solid_px(x + 1, y + 12)) return 1;
    if (solid_px(x + 6, y + 12)) return 1;
    return 0;
}

static void setup_chamber(void)
{
    int r, c, i;
    treasures_found = 0;
    treasures_total = 0;
    has_key = 0;
    hole_count = 0;
    n_dirty = 0;
    n_enemy_spawn = 0;
    door_col = 13;
    chute_col = 13;
    start_x = 16;
    start_y = HUD_H + 9 * 16 + 2;
    for (r = 0; r < 11; r++)
        for (c = 0; c < 16; c++) {
            char t = chamber_map[screen_no][r][c];
            hole_t[r][c] = 0;
            tile_dirty[r][c] = 0;
            if (t == 'P') {
                start_x = c * 8;
                start_y = HUD_H + r * 16 + 2;
                t = '.';
            } else if (t == 'M' || t == 'S') {
                if (n_enemy_spawn < NENEMY) {
                    i = n_enemy_spawn;
                    enemy_spawn_x[i] = c * 8;
                    enemy_spawn_y[i] = HUD_H + r * 16 + 2;
                    enemy_spawn_type[i] = (t == 'S') ? 1 : 0;
                    n_enemy_spawn++;
                }
                t = '.';
            } else if (t == 'B') {
                chute_col = c;
                t = '.';
            } else if (t == 'D') {
                door_col = c;
            } else if (t == 'T') {
                treasures_total++;
            }
            grid[r][c] = t;
        }
    time_left = 95 - screen_no * 2 - (level_no - 1) * 10;
    if (time_left < 55) time_left = 55;
    time_timer = 0;
    hazard_speed = 10 + (level_no - 1) * 4 + screen_no / 3;
    if (hazard_speed > 26) hazard_speed = 26;
}
static void reset_entities(void)
{
    int i;
    hero_x = start_x;
    hero_y = start_y;
    facing = 1;
    hero_vy = 0;
    grounded = 1;
    hero_state = 0;
    invuln = 90;
    for (i = 0; i < NENEMY; i++) {
        if (i < n_enemy_spawn) {
            enemy_on[i] = 1;
            enemy_x[i] = enemy_spawn_x[i];
            enemy_y[i] = enemy_spawn_y[i];
            enemy_type[i] = enemy_spawn_type[i];
            enemy_dir[i] = (i & 1) ? 1 : -1;
            enemy_vy[i] = 0;
            enemy_climb[i] = 0;
        } else {
            enemy_on[i] = 0;
            enemy_x[i] = -16;
            enemy_y[i] = -16;
        }
    }
    boulder_on = 0;
    boulder_x = chute_col * 8;
    boulder_y = HUD_H + 16 + 8;
    boulder_dir = (chute_col < 8) ? 1 : -1;
    boulder_vy = 0;
    boulder_timer = 360;
}

/* save-under das entidades (desenho incremental) */
#define NSAVE 5
static unsigned char save_mem[NSAVE * 64];
static unsigned char save_bx[NSAVE], save_y[NSAVE], save_h[NSAVE],
                     save_on[NSAVE];
static void save_under(int slot, int x, int y, int h)
{
    int bx = x >> 2, r;
    unsigned char *dst = save_mem + slot * 64;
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
    for (r = 0; r < h; r++, src += 32, dst += 4) {
        dst[0] = src[0]; dst[1] = src[1];
        dst[2] = src[2]; dst[3] = src[3];
    }
}
static void restore_under(int slot)
{
    int r;
    unsigned char *dst;
    const unsigned char *src = save_mem + slot * 64;
    if (!save_on[slot])
        return;
    save_on[slot] = 0;
    dst = (unsigned char *)(0x8000 + save_y[slot] * 32 + save_bx[slot]);
    for (r = 0; r < save_h[slot]; r++, dst += 32, src += 4) {
        dst[0] = src[0]; dst[1] = src[1];
        dst[2] = src[2]; dst[3] = src[3];
    }
}
static void erase_entities(void)
{
    int slot;
    for (slot = NSAVE - 1; slot >= 0; slot--)
        restore_under(slot);
}

/* ---------------- HUD e cena ---------------- */
static int hud_score, hud_lives, hud_scr, hud_time, hud_tre, hud_key;
static void draw_hud(int force)
{
    int i;
    if (force) {
        rect_fast(0, 0, 128, HUD_H, COL_BLUE);
        rect_fast(0, HUD_H - 1, 128, 1, COL_YELLOW);
        draw_text(2, 2, "PONTOS", COL_GREEN, 1);
        draw_text(2, 8, "CAMARA", COL_GREEN, 1);
        draw_text(64, 2, "VIDAS", COL_GREEN, 1);
        draw_text(64, 8, "AR", COL_GREEN, 1);
        draw_text(94, 2, "TES", COL_GREEN, 1);
        draw_text(94, 8, "CHAVE", COL_GREEN, 1);
        hud_score = hud_lives = hud_scr = hud_time = -1;
        hud_tre = hud_key = -1;
    }
    if ((int)score != hud_score) {
        hud_score = (int)score;
        rect_fast(28, 2, 20, 5, COL_BLUE);
        draw_num(28, 2, score, 5, COL_YELLOW);
        mirror_score();
    }
    if (screen_no != hud_scr) {
        hud_scr = screen_no;
        rect_fast(28, 8, 16, 5, COL_BLUE);
        draw_num(28, 8, (unsigned int)(screen_no + 1), 2, COL_YELLOW);
    }
    if (lives != hud_lives) {
        hud_lives = lives;
        rect_fast(84, 1, 10, 6, COL_BLUE);
        for (i = 0; i < lives; i++)
            if (i < 3)
                rect_fast(84 + i * 4, 2, 3, 4, COL_YELLOW);
    }
    if (time_left != hud_time) {
        hud_time = time_left;
        rect_fast(74, 8, 12, 5, COL_BLUE);
        draw_num(74, 8, (unsigned int)time_left, 2,
                 time_left <= 15 ? COL_RED : COL_YELLOW);
    }
    if (treasures_found != hud_tre) {
        hud_tre = treasures_found;
        rect_fast(106, 2, 20, 5, COL_BLUE);
        draw_num(106, 2, (unsigned int)treasures_found, 1, COL_YELLOW);
        draw_text(110, 2, "DE", COL_GREEN, 1);
        draw_num(118, 2, (unsigned int)treasures_total, 1, COL_YELLOW);
    }
    if (has_key != hud_key) {
        hud_key = has_key;
        rect_fast(114, 8, 12, 5, COL_BLUE);
        if (has_key)
            draw_text(114, 8, "SIM", COL_YELLOW, 1);
        else
            draw_text(114, 8, "NAO", COL_RED, 1);
    }
}

unsigned int dt_dst, dt_pat;
static void tile_blit(void);
#asm
_tile_blit:
    ld hl,(_dt_dst)
    ld de,(_dt_pat)
    ld b,16
dt_loop:
    ld a,(de)
    ld (hl),a
    inc hl
    inc de
    ld a,(de)
    ld (hl),a
    inc de
    ld a,31
    add a,l
    ld l,a
    jr nc,dt_nc
    inc h
dt_nc:
    djnz dt_loop
    ret
#endasm
static const unsigned char tile_pat[10][32] = {
    { 0xAA,0xAA,0xAA,0xAA,0xAA,0xAA,0xAA,0xAA,0xAA,0xAA,0xAA,0xAA,0xAA,0xAA,0xAA,0xAA,0xAA,0xAA,0xAA,0xAA,0xAA,0xAA,0xAA,0xAA,0xAA,0xAA,0xAA,0xAA,0xAA,0xAA,0xAA,0xAA }, /* empty */
    { 0x55,0x55,0x55,0x55,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFE,0xFF,0xFF,0xFF,0xFF,0xFF,0x55,0x55,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFB,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF }, /* stone */
    { 0xFF,0xFF,0xFF,0xFF,0x55,0x55,0x55,0x55,0x55,0x55,0x7D,0x7D,0x55,0x55,0x55,0x55,0x55,0x55,0x55,0x55,0x55,0x55,0xD7,0xD7,0x55,0x55,0x55,0x55,0x55,0x55,0x55,0x55 }, /* sand */
    { 0x55,0x55,0x55,0x55,0x55,0x55,0xAA,0xAA,0xAA,0xAA,0xAA,0xAA,0xAA,0xAA,0xAA,0xAA,0xAA,0xAA,0xAA,0xAA,0xAA,0xAA,0xAA,0xAA,0xAA,0xAA,0xAA,0xAA,0xAA,0xAA,0xAA,0xAA }, /* hole */
    { 0x55,0x55,0x55,0x55,0x55,0x55,0xAA,0xAA,0xAA,0xAA,0xAA,0xAA,0xAB,0xEA,0xAB,0xEA,0xAB,0xEA,0xAB,0xEA,0xAA,0xAA,0xAA,0xAA,0xAA,0xAA,0x55,0x55,0x55,0x55,0x55,0x55 }, /* holew */
    { 0xA0,0x0A,0xA0,0x0A,0x15,0x54,0xA0,0x0A,0xA0,0x0A,0xA0,0x0A,0x15,0x54,0xA0,0x0A,0xA0,0x0A,0xA0,0x0A,0x15,0x54,0xA0,0x0A,0xA0,0x0A,0xA0,0x0A,0x15,0x54,0xA0,0x0A }, /* ladder */
    { 0xAA,0xAA,0xAA,0xAA,0xAA,0xAA,0xAA,0xAA,0xAA,0xAA,0xAA,0xAA,0xAA,0xAA,0xAA,0xAA,0xAA,0xAA,0x55,0x55,0x03,0xC3,0x03,0xC3,0x03,0xC3,0x03,0xC3,0x03,0xC3,0x03,0xC3 }, /* spike */
    { 0xAA,0xAA,0xAA,0xAA,0xAA,0xAA,0xAA,0xAA,0xAA,0xA8,0xAE,0xAA,0xAA,0xAA,0xAA,0xAA,0xFF,0xFF,0xFF,0xFF,0x5A,0xA5,0x5A,0xA5,0x5A,0xA5,0x55,0x55,0x55,0x55,0xAA,0xAA }, /* tre */
    { 0x00,0x00,0x0A,0xA0,0x0A,0xA0,0x0A,0xA0,0x0A,0xA0,0x0A,0xA0,0x0A,0xA0,0x0B,0xB0,0x0B,0xB0,0x0B,0xB0,0x0A,0xA0,0x0A,0xA0,0x0A,0xA0,0x0A,0xA0,0x0A,0xA0,0x0A,0xA0 }, /* doorc */
    { 0x00,0x00,0x05,0x50,0x05,0x50,0x05,0x50,0x05,0x50,0x05,0x50,0x05,0x50,0x05,0x50,0x05,0x50,0x05,0x50,0x05,0x50,0x05,0x50,0x05,0x50,0x05,0x50,0x05,0x50,0x05,0x50 }, /* dooro */
};
static void draw_tile(int col, int row)
{
    unsigned char *dst = (unsigned char *)(0x8000 +
                         (HUD_H + row * 16) * 32 + col * 2);
    const unsigned char *pat;
    char t = grid[row][col];
    int r, idx = 0;
    if (t == '#') idx = 1;
    else if (t == '=') idx = 2;
    else if (t == 'o') idx = (hole_t[row][col] < 45) ? 4 : 3;
    else if (t == 'H') idx = 5;
    else if (t == '^') idx = 6;
    else if (t == 'T') idx = 7;
    else if (t == 'D') {
        idx = 8;
        if (has_key) {
            if (treasures_found >= treasures_total)
                idx = 9;
        }
    }
    pat = tile_pat[idx];
    dt_dst = (unsigned int)dst;
    dt_pat = (unsigned int)pat;
    r = 0;
    tile_blit();
    if (t == 'K')
        blit_sprite(col * 8, HUD_H + row * 16 + 4, 2, 8, spr_key, 0);
}
static void draw_scene(void)
{
    int r, c;
    draw_hud(1);
    for (r = 0; r < 11; r++)
        for (c = 0; c < 16; c++)
            draw_tile(c, r);
    /* calha da pedra no topo */
    rect_fast(chute_col * 8 + 1, HUD_H + 16, 6, 3, COL_GREEN);
    drawn_screen = screen_no;
}
static void draw_dirty_tiles(void)
{
    int i;
    for (i = 0; i < n_dirty; i++) {
        tile_dirty[dirty_row[i]][dirty_col[i]] = 0;
        draw_tile(dirty_col[i], dirty_row[i]);
    }
    n_dirty = 0;
}
static void draw_entities(void)
{
    int i;
    for (i = 0; i < NENEMY; i++) {
        if (!enemy_on[i]) continue;
        if (enemy_type[i] == 1) {
            save_under(i, enemy_x[i] - 2, enemy_y[i] + 6, 8);
            blit_sprite(enemy_x[i] - 2, enemy_y[i] + 6, 3, 8,
                        spr_scorp, enemy_dir[i] < 0);
        } else {
            save_under(i, enemy_x[i] - 1, enemy_y[i], 14);
            if ((frame_no >> 3) & 1)
                blit_sprite(enemy_x[i], enemy_y[i], 2, 14,
                            spr_mummy1, enemy_dir[i] < 0);
            else
                blit_sprite(enemy_x[i], enemy_y[i], 2, 14,
                            spr_mummy2, enemy_dir[i] < 0);
        }
    }
    if (boulder_on) {
        save_under(3, boulder_x - 1, boulder_y, 8);
        rect_fast(boulder_x + 1, boulder_y, 6, 8, COL_RED);
        rect_fast(boulder_x, boulder_y + 2, 8, 4, COL_RED);
        rect_fast(boulder_x + 2, boulder_y + 2, 3, 3, COL_YELLOW);
    }
    if (invuln > 0) {
        if ((frame_no >> 2) & 1)
            return;
    }
    save_under(4, hero_x - 1, hero_y, 14);
    if (run_anim) {
        if ((frame_no >> 2) & 1)
            blit_sprite(hero_x, hero_y, 2, 14, spr_hero1, facing < 0);
        else
            blit_sprite(hero_x, hero_y, 2, 14, spr_hero2, facing < 0);
    } else {
        blit_sprite(hero_x, hero_y, 2, 14, spr_hero1, facing < 0);
    }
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

/* ---------------- escavacao ---------------- */
static void try_dig(void)
{
    int feet = hero_y + 14;
    int col = (hero_x + 4) >> 3;
    int row = (feet - HUD_H) >> 4;
    int tcol = col + facing;
    if (tile_at(tcol, row) == '=') {
        grid[row][tcol] = 'o';
        hole_t[row][tcol] = 240;
        tile_dirty[row][tcol] = 1;
        digs_count++;
        if (hole_count < 8) {
            hole_row[hole_count] = row;
            hole_col[hole_count] = tcol;
            hole_count++;
        }
        add_score(10);
        sfx_start(3);
        return;
    }
    row = (hero_y + 7 - HUD_H) >> 4;   /* parede de areia a frente */
    if (tile_at(tcol, row) == '=') {
        grid[row][tcol] = 'o';
        hole_t[row][tcol] = 240;
        tile_dirty[row][tcol] = 1;
        digs_count++;
        if (hole_count < 8) {
            hole_row[hole_count] = row;
            hole_col[hole_count] = tcol;
            hole_count++;
        }
        add_score(10);
        sfx_start(3);
    }
}
static int update_holes(void)
{
    int i, j, r, c;
    for (i = hole_count - 1; i >= 0; i--) {
        r = hole_row[i];
        c = hole_col[i];
        if (grid[r][c] != 'o') continue;
        if (hole_t[r][c] == 45)
            mark_dirty(r, c);      /* aviso visual */
        if (hole_t[r][c] > 0)
            hole_t[r][c]--;
        if (hole_t[r][c] == 0) {
            grid[r][c] = '=';
            mark_dirty(r, c);
            hole_count--;
            hole_row[i] = hole_row[hole_count];
            hole_col[i] = hole_col[hole_count];
            if (boxes_overlap(hero_x, hero_y, 8, 14,
                              c * 8, HUD_H + r * 16, 8, 16))
                return 1;
            for (j = 0; j < NENEMY; j++) {
                if (!enemy_on[j]) continue;
                if (boxes_overlap(enemy_x[j], enemy_y[j], 8, 14,
                                  c * 8, HUD_H + r * 16, 8, 16)) {
                    enemy_on[j] = 0;
                    buried_count++;
                    add_score(200);
                    sfx_start(5);
                }
            }
        }
    }
    return 0;
}

/* ---------------- inimigos e pedra ---------------- */
static void move_enemy(int i)
{
    int feet, nx;
    if (enemy_climb[i]) {
        if (hero_y < enemy_y[i] - 4)
            enemy_y[i]--;
        else if (hero_y > enemy_y[i] + 4)
            enemy_y[i]++;
        else
            enemy_climb[i] = 0;
        if (!ladder_px(enemy_x[i] + 4, enemy_y[i] + 7))
            enemy_climb[i] = 0;
        return;
    }
    feet = enemy_y[i] + 14;
    if (!support_px(enemy_x[i], feet)) {
        enemy_vy[i]++;
        if (enemy_vy[i] > 4) enemy_vy[i] = 4;
        enemy_y[i] += enemy_vy[i];
        while (support_px(enemy_x[i], enemy_y[i] + 14) &&
               enemy_vy[i] > 0) {
            enemy_y[i]--;
            if (support_px(enemy_x[i], enemy_y[i] + 14) == 0)
                break;
        }
        if (enemy_y[i] > 176) {
            enemy_y[i] = 176;
            enemy_vy[i] = 0;
        }
        return;
    }
    enemy_vy[i] = 0;
    if (enemy_type[i] == 0) {          /* mumia: persegue */
        int dy = hero_y - enemy_y[i];
        if (dy < 0) dy = -dy;
        if (dy < 20) {
            if (hero_x > enemy_x[i] + 2) enemy_dir[i] = 1;
            else if (hero_x < enemy_x[i] - 2) enemy_dir[i] = -1;
        }
        if (ladder_px(enemy_x[i] + 4, enemy_y[i] + 7)) {
            if (hero_y < enemy_y[i] - 18) {
                if ((frame_no & 31) == 0) {
                    enemy_x[i] = ((enemy_x[i] + 4) >> 3) * 8;
                    enemy_climb[i] = 1;
                    return;
                }
            } else if (hero_y > enemy_y[i] + 18) {
                if (ladder_px(enemy_x[i] + 4, feet + 2)) {
                    if ((frame_no & 31) == 0) {
                        enemy_x[i] = ((enemy_x[i] + 4) >> 3) * 8;
                        enemy_climb[i] = 1;
                        return;
                    }
                }
            }
        }
    }
    nx = enemy_x[i] + enemy_dir[i];
    if (box_solid(nx, enemy_y[i])) {
        enemy_dir[i] = -enemy_dir[i];
        return;
    }
    if (enemy_type[i] == 1) {          /* escorpiao nao cai da borda */
        int ahead = nx + (enemy_dir[i] > 0 ? 7 : 0);
        if (!solid_px(ahead, feet)) {
            if (!ladder_px(ahead, feet)) {
                enemy_dir[i] = -enemy_dir[i];
                return;
            }
        }
    }
    enemy_x[i] = nx;
}
static void update_boulder(void)
{
    int feet;
    if (!boulder_on) {
        boulder_timer--;
        if (boulder_timer <= 0) {
            boulder_on = 1;
            boulder_x = chute_col * 8;
            boulder_y = HUD_H + 16 + 8;
            boulder_dir = (chute_col < 8) ? 1 : -1;
            boulder_vy = 0;
            sfx_start(8);
        }
        return;
    }
    feet = boulder_y + 8;
    if (!solid_px(boulder_x + 4, feet)) {
        boulder_vy++;
        if (boulder_vy > 5) boulder_vy = 5;
        boulder_y += boulder_vy;
        while (solid_px(boulder_x + 4, boulder_y + 8)) {
            boulder_y--;
            if (!solid_px(boulder_x + 4, boulder_y + 8))
                break;
        }
        if (boulder_y > 182) {
            boulder_on = 0;
            boulder_timer = 420 - level_no * 30;
            if (boulder_timer < 180) boulder_timer = 180;
        }
        return;
    }
    boulder_vy = 0;
    if ((frame_no & 1) == 0) {
        int nx = boulder_x + boulder_dir;
        if (solid_px(nx + (boulder_dir > 0 ? 7 : 0), boulder_y + 4))
            boulder_dir = -boulder_dir;
        else
            boulder_x = nx;
    }
}

/* ---------------- heroi ---------------- */
/* devolve 0 normal, 1 morreu, 2 venceu a camara */
static int update_hero(int input, int jump_edge, int dig_edge)
{
    int feet, col, row, i;
    run_anim = 0;
    feet = hero_y + 14;
    grounded = support_px(hero_x, feet);
    if (!grounded) {
        /* topo da escada: apoia na plataforma ao lado do vao */
        if (ladder_px(hero_x + 4, feet + 2)) {
            if (solid_px(hero_x - 1, feet) ||
                solid_px(hero_x + 8, feet))
                grounded = 1;
        }
    }
    if (hero_state == 1) {             /* na escada */
        if (input & MOVE_UP) {
            if (ladder_px(hero_x + 4, hero_y + 7) ||
                ladder_px(hero_x + 4, feet - 2)) {
                hero_y -= 2;
                run_anim = 1;
                feet = hero_y + 14;
                if (!ladder_px(hero_x + 4, hero_y + 7)) {
                    if (solid_px(hero_x - 1, feet) ||
                        solid_px(hero_x + 8, feet)) {
                        hero_y = ((feet - HUD_H) >> 4) * 16 +
                                 HUD_H - 14;
                        hero_state = 0;
                    }
                }
            } else {
                hero_state = 0;
            }
        } else if (input & MOVE_DOWN) {
            if (support_px(hero_x, feet)) {
                if (!ladder_px(hero_x + 4, feet + 2))
                    hero_state = 0;
                else {
                    hero_y += 2;
                    run_anim = 1;
                }
            } else {
                hero_y += 2;
                run_anim = 1;
            }
        }
        if (input & MOVE_LEFT) facing = -1;
        if (input & MOVE_RIGHT) facing = 1;
        feet = hero_y + 14;
        if (!ladder_px(hero_x + 4, hero_y + 7)) {
            hero_state = 0;
            hero_vy = 0;
        } else if (support_px(hero_x, feet)) {
            if (input & (MOVE_LEFT | MOVE_RIGHT)) {
                if (!(input & (MOVE_UP | MOVE_DOWN)))
                    hero_state = 0;
            }
        }
        if (jump_edge) {
            hero_state = 0;
            hero_vy = -5;
            jumps_count++;
            sfx_start(1);
        }
    } else {
        int want_climb = 0;
        if (input & MOVE_UP) {
            if (ladder_px(hero_x + 4, hero_y + 7))
                want_climb = 1;
        }
        if (input & MOVE_DOWN) {
            if (ladder_px(hero_x + 4, feet + 2))
                want_climb = 1;
            else if (ladder_px(hero_x + 4, hero_y + 7))
                want_climb = 1;
        }
        if (want_climb) {
            hero_state = 1;
            hero_x = ((hero_x + 4) >> 3) * 8;
            hero_vy = 0;
        } else {
            if (input & MOVE_LEFT) {
                facing = -1;
                run_anim = 1;
                if (!box_solid(hero_x - 1, hero_y))
                    hero_x--;
            }
            if (input & MOVE_RIGHT) {
                facing = 1;
                run_anim = 1;
                if (!box_solid(hero_x + 1, hero_y))
                    hero_x++;
            }
            if (hero_x < 8) hero_x = 8;
            if (hero_x > 112) hero_x = 112;
            if (jump_edge) {
                if (grounded) {
                    hero_vy = -5;
                    grounded = 0;
                    jumps_count++;
                    sfx_start(1);
                }
            }
            if (!grounded || hero_vy < 0) {
                hero_y += hero_vy;
                hero_vy++;
                if (hero_vy > 5) hero_vy = 5;
                if (hero_vy > 0) {
                    while (support_px(hero_x, hero_y + 14)) {
                        hero_y--;
                        if (!support_px(hero_x, hero_y + 14))
                            break;
                    }
                } else if (hero_vy < 0) {
                    if (box_solid(hero_x, hero_y)) {
                        hero_y++;
                        hero_vy = 0;
                    }
                }
                if (hero_y > 176) hero_y = 176;
                if (hero_y < HUD_H) hero_y = HUD_H;
            }
            if (dig_edge) {
                if (grounded)
                    try_dig();
            }
        }
    }
    /* coleta e perigos no tile do heroi */
    col = (hero_x + 4) >> 3;
    row = (hero_y + 7 - HUD_H) >> 4;
    {
        char t = tile_at(col, row);
        if (t == 'T') {
            grid[row][col] = '.';
            mark_dirty(row, col);
            treasures_found++;
            add_score(250);
            sfx_start(2);
            if (treasures_found >= treasures_total) {
                if (has_key)
                    mark_dirty(1, door_col);
            }
        } else if (t == 'K') {
            grid[row][col] = '.';
            mark_dirty(row, col);
            has_key = 1;
            add_score(100);
            sfx_start(7);
            if (treasures_found >= treasures_total)
                mark_dirty(1, door_col);
        } else if (t == '^') {
            if (invuln <= 0)
                return 1;
        } else if (t == 'D') {
            if (has_key) {
                if (treasures_found >= treasures_total)
                    return 2;
            }
        }
    }
    row = (hero_y + 13 - HUD_H) >> 4;
    if (tile_at(col, row) == '^') {
        if (invuln <= 0)
            return 1;
    }
    if (invuln <= 0) {
        for (i = 0; i < NENEMY; i++) {
            if (!enemy_on[i]) continue;
            if (boxes_overlap(hero_x + 1, hero_y + 2, 6, 12,
                              enemy_x[i] + 1, enemy_y[i] + 2, 6, 12))
                return 1;
        }
        if (boulder_on) {
            if (boxes_overlap(hero_x + 1, hero_y + 2, 6, 12,
                              boulder_x, boulder_y, 8, 8))
                return 1;
        }
    }
    return 0;
}

static void death_animation(void)
{
    int i;
    sfx_start(4);
    for (i = 0; i < 40; i++) {
        erase_entities();
        if (i < 20)
            hero_y--;
        else
            hero_y++;
        draw_entities();
        sfx_tick(1);
        frame_wait();
        frame_no++;
    }
    sound_off();
}

static void draw_banner(void)
{
    rect_fast(14, 78, 100, 36, COL_GREEN);
    rect_fast(16, 80, 96, 32, COL_BLUE);
    draw_text_c(84, chamber_name[screen_no], COL_YELLOW, 1);
    draw_text_c(94, chamber_hint[screen_no], COL_GREEN, 1);
    draw_text_c(104, "CAMARA", COL_GREEN, 1);
    draw_num(76, 104, (unsigned int)(screen_no + 1), 2, COL_YELLOW);
}

static void play_game(void)
{
    int prev_input = 0xFFFF;
    score = 0;
    lives = 3;
    level_no = 1;
    screen_no = 0;
    jumps_count = 0;
    digs_count = 0;
    deaths_count = 0;
    screens_cleared = 0;
    buried_count = 0;
    rng_state = (int)ticks | 1;
    setup_chamber();
    reset_entities();
    draw_scene();
    draw_banner();
    banner_frames = 30;
    while (lives > 0) {
        int input, dt, step, result = 0;
        unsigned int now = ticks;
        static unsigned int last_ticks;
        dt = (int)((now - last_ticks) / 12U);
        last_ticks = now;
        if (dt < 1) dt = 1;
        if (dt > 3) dt = 3;
        frame_no++;
        if (banner_frames > 0) {
            banner_frames--;
            if (banner_frames == 0) {
                int r, c;
                for (r = 4; r <= 6; r++)
                    for (c = 1; c <= 14; c++)
                        draw_tile(c, r);
            }
            frame_wait();
            continue;
        }
        if (screen_no != drawn_screen) {  /* poke/transicao externa */
            setup_chamber();
            reset_entities();
            draw_scene();
        }
        input = read_input();
        erase_entities();
        for (step = 0; step < dt; step++) {
            int jump_edge = 0, dig_edge = 0, i;
            if (step == 0) {
                if (input & MOVE_UP) {
                    if (!(prev_input & MOVE_UP))
                        jump_edge = 1;
                }
                if (input & MOVE_FIRE) {
                    if (!(prev_input & MOVE_FIRE))
                        dig_edge = 1;
                }
            }
            if (result == 0)
                result = update_hero(input, jump_edge, dig_edge);
            if (result == 0) {
                if (update_holes())
                    result = 1;
            }
            for (i = 0; i < NENEMY; i++) {
                if (!enemy_on[i]) continue;
                if (enemy_type[i] == 1) {
                    move_enemy(i);
                } else if ((frame_no + i) & 1) {
                    move_enemy(i);
                } else if (hazard_speed >= 18) {
                    move_enemy(i);
                }
            }
            update_boulder();
            if (invuln > 0)
                invuln--;
            time_timer++;
            if (time_timer >= 30) {
                time_timer = 0;
                time_left--;
                if (time_left <= 0) {
                    time_left = 0;
                    if (result == 0)
                        result = 1;
                }
            }
        }
        prev_input = input;
        draw_dirty_tiles();
        if (result == 2) {                      /* venceu a camara */
            screens_cleared++;
            add_score(500 + time_left * 10 + (level_no - 1) * 100);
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
            if (screen_no >= NCHAMBER) {
                screen_no = 0;
                level_no++;
                lives++;
                if (lives > 5) lives = 5;
            }
            setup_chamber();
            reset_entities();
            draw_scene();
            draw_banner();
            banner_frames = 30;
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
            reset_entities();      /* tesouros/chave ja pegos ficam */
            time_left = 70;
            draw_scene();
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
    int i, w;
    screen_no = 0;
    level_no = 1;
    score = 0;
    lives = 3;
    setup_chamber();
    reset_entities();
    rect_fast(0, 0, 128, 192, COL_BLUE);
    rect_fast(0, 0, 128, HUD_H, COL_BLUE);
    /* sol e piramide em degraus (desenho original) */
    rect_fast(112, 16, 12, 12, COL_YELLOW);
    rect_fast(115, 13, 6, 18, COL_YELLOW);
    for (i = 0; i < 9; i++) {
        w = 16 + i * 12;
        rect_fast(64 - w / 2, 44 + i * 9, w, 9, COL_YELLOW);
        rect_fast(64 - w / 2, 44 + i * 9, w, 2, COL_RED);
        rect_fast(64, 44 + i * 9, w / 2, 9, COL_RED);
        rect_fast(64, 44 + i * 9, w / 2, 2, COL_YELLOW);
    }
    rect_fast(60, 108, 8, 17, COL_BLUE);       /* entrada */
    rect_fast(0, 125, 128, 67, COL_RED);       /* areia */
    rect_fast(0, 125, 128, 3, COL_YELLOW);
    for (i = 0; i < 20; i++)
        plot((i * 37) % 126, 134 + (i * 13) % 50, COL_YELLOW);
    draw_text_c(20, "PYRAMID", COL_RED, 3);
    draw_text_c(18, "PYRAMID", COL_YELLOW, 3);
    hero_x = 24;
    hero_y = 125 - 14;
    facing = 1;
    run_anim = 1;
    invuln = 0;
    enemy_on[0] = 1;
    enemy_type[0] = 0;
    enemy_x[0] = 92;
    enemy_y[0] = 125 - 14;
    enemy_dir[0] = -1;
    enemy_on[1] = 0;
    enemy_on[2] = 0;
    boulder_on = 0;
    draw_entities();
    rect_fast(0, 132, 128, 48, COL_BLUE);
    draw_text_c(136, "CAVE - SUBA - FUJA", COL_YELLOW, 1);
    draw_text_c(145, "TESOUROS E CHAVE ABREM", COL_GREEN, 1);
    draw_text_c(154, "A PORTA - MUMIAS MATAM", COL_GREEN, 1);
    draw_text_c(163, "EXIGE PL48 E ROM B", COL_RED, 1);
    if (hi_score > 0) {
        draw_text(30, 172, "RECORDE", COL_GREEN, 1);
        draw_num(62, 172, hi_score, 5, COL_YELLOW);
    }
    drawn_screen = -1;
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
        if ((frame_no & 3) == 0) {
            erase_entities();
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
    draw_text(26, 96, "CAMARAS", COL_GREEN, 1);
    draw_num(58, 96, (unsigned int)screens_cleared, 2, COL_YELLOW);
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
    tune_pos = 0;
    tune_timer = 0;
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
