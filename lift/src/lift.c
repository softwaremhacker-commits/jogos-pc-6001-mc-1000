/*
 * LIFT MC-1000 - conversao homebrew para o CCE MC-1000
 * ----------------------------------------------------------------
 * EXIGE ROM B + expansao PL48 (48 KB de RAM): conjunto
 * "PC 6001 - PL48 + MC 1000". O original do NEC PC-6001 e um
 * homebrew de 32 KB do Inufuto; esta e uma implementacao
 * ORIGINAL, escrita do zero em C (z88dk, alvo +mc1000), das
 * regras publicamente descritas: predio de andares sem rolagem,
 * recolher todas as bandeiras antes do tempo acabar (bandeiras
 * vem em pares; pegar as duas do mesmo tipo em sequencia paga
 * bonus), elevadores que so sobem e servem ao heroi e aos
 * perseguidores, sem pulo - so esquerda/direita, o resto e
 * queda e elevador, podendo trocar de direcao no ar. Dez fases,
 * mais perseguidores nas ultimas, bonus pelo tempo que sobra e,
 * ao fim das dez, volta a primeira mais rapido. Nenhuma ROM foi
 * baixada e nenhum codigo, desenho, fase ou som do original foi
 * copiado: predios, sprites, musica e sons sao originais.
 * Credito: Preparado por Marcelo Coelho Silva.
 *
 * Motor dos portes provados: modo de jogo (gaming/TLOAD, pagina
 * 0x0100 reinicializada, placar espelhado, IRQ da ROM nao
 * encadeada), CG6 128x192 CSS=0 (verde/amarelo/azul/vermelho:
 * azul do predio, amarelo dos andares, verde dos elevadores,
 * vermelho do perigo e de bandeiras), desenho incremental com
 * save-under, matriz direta pelo AY reescrevendo o reg7 a cada
 * varredura, quem comeca (M ou fogo) escolhe teclado/joystick
 * sem misturar, IRQ propria de 368 Hz e dt compensado.
 * Codigo/dados/BSS abaixo de 0x8000 (janela da VRAM); a PL48 da
 * o espaco para as 10 fases, 3 perseguidores, particulas e
 * musica no canal B do AY.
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
#define NLEVEL      10
#define NFLOOR      5
#define NFLAG       8
#define NENEMY      3
#define NELEV       3
#define NPART       24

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
    {'.', {0,0,0,0,2}}, {',', {0,0,0,2,4}}, {'+', {0,2,7,2,0}},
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
static const unsigned char spr_hero1[] = {0x03,0x01,0xFC,0x54,0x00,0x00,0x0F,0x05,0xFF,0x55,0x00,0x00,0x03,0x01,0xFC,0x54,0x00,0x00,0x03,0x01,0xFC,0x54,0x00,0x00,0x0F,0x00,0xFF,0x00,0x00,0x00,0x3F,0x10,0xFF,0x00,0xC0,0x40,0x3F,0x13,0xFF,0xFC,0xC0,0x40,0x0F,0x03,0xFF,0xFC,0x00,0x00,0x0F,0x0F,0x0F,0x0F,0x00,0x00,0x0F,0x0F,0x0F,0x0F,0x00,0x00,0x0F,0x0F,0x0F,0x0F,0x00,0x00,0x3C,0x3C,0x03,0x03,0xC0,0xC0,0x3C,0x14,0x03,0x01,0xC0,0x40}; /* 12x13 wb=3 */
static const unsigned char spr_hero2[] = {0x03,0x01,0xFC,0x54,0x00,0x00,0x0F,0x05,0xFF,0x55,0x00,0x00,0x03,0x01,0xFC,0x54,0x00,0x00,0x03,0x01,0xFC,0x54,0x00,0x00,0x0F,0x00,0xFF,0x00,0x00,0x00,0x3F,0x10,0xFF,0x00,0xC0,0x40,0x0F,0x03,0xFF,0xFC,0x00,0x00,0x0F,0x03,0xFF,0xFC,0x00,0x00,0x03,0x03,0xFC,0xFC,0x00,0x00,0x03,0x03,0x0C,0x0C,0x00,0x00,0x0F,0x0F,0x0F,0x0F,0x00,0x00,0x0C,0x0C,0x03,0x03,0x00,0x00,0x3C,0x14,0x03,0x01,0xC0,0x40}; /* 12x13 wb=3 */
static const unsigned char spr_cat1[] = {0x30,0x30,0x00,0x00,0xC0,0xC0,0x3C,0x3C,0x03,0x03,0xC0,0xC0,0x3F,0x3F,0xFF,0xFF,0xC0,0xC0,0x3F,0x37,0xFF,0xFD,0xC0,0xC0,0x3F,0x3F,0xFF,0xFF,0xC0,0xC0,0x0F,0x0F,0xFF,0x5F,0x00,0x00,0x3F,0x3F,0xFF,0xFF,0xC0,0xC0,0xFF,0xFF,0xFF,0xFF,0xFC,0xFC,0x3F,0x3F,0xFF,0xFF,0xC0,0xC0,0x0F,0x0F,0x0F,0x0F,0x00,0x00,0x0F,0x0F,0x0F,0x0F,0x00,0x00,0x3C,0x14,0x03,0x01,0xC0,0x40}; /* 12x12 wb=3 */
static const unsigned char spr_cat2[] = {0x30,0x30,0x00,0x00,0xC0,0xC0,0x3C,0x3C,0x03,0x03,0xC0,0xC0,0x3F,0x3F,0xFF,0xFF,0xC0,0xC0,0x3F,0x37,0xFF,0xFD,0xC0,0xC0,0x3F,0x3F,0xFF,0xFF,0xC0,0xC0,0x0F,0x0F,0xFF,0x5F,0x00,0x00,0x3F,0x3F,0xFF,0xFF,0xC0,0xC0,0x3F,0x3F,0xFF,0xFF,0xF0,0xF0,0x3F,0x3F,0xFF,0xFF,0xC0,0xC0,0x03,0x03,0xFC,0xFC,0x00,0x00,0x0F,0x0F,0x0F,0x0F,0x00,0x00,0x3C,0x14,0x03,0x01,0xC0,0x40}; /* 12x12 wb=3 */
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




#define AY_MIXER 0x5A /* tom A+B, ruido C, IOA saida, IOB entrada */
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





/* ---------------- som: efeitos no A, musica no B, ruido no C ---- */
static int sfx_frames;
static int sfx_kind; /*1 bandeira 2 par 3 morte 4 fase 5 elevador 6 tempo*/
static int music_on;
static int music_step;
static int music_timer;
/* melodia original simples (periodos AY; 0 = pausa) */
static const unsigned int melody[32] = {
    191, 0, 160, 0, 143, 0, 160, 0, 191, 0, 214, 0, 191, 0, 0, 0,
    170, 0, 143, 0, 127, 0, 143, 0, 160, 0, 191, 0, 214, 0, 0, 0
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
    if (kind == 1) sfx_frames = 14;
    else if (kind == 2) sfx_frames = 36;
    else if (kind == 3) sfx_frames = 42;
    else if (kind == 4) sfx_frames = 66;
    else if (kind == 5) sfx_frames = 10;
    else sfx_frames = 18;
}

static void sfx_tick(int dt)
{
    if (music_on) {
        music_timer -= dt;
        if (music_timer <= 0) {
            unsigned int p;
            music_timer = 9;
            p = melody[music_step & 31];
            music_step++;
            if (p == 0)
                ay_tone(1, 0, 0);
            else
                ay_tone(1, (int)p * 2, 6);   /* linha grave */
        }
    }
    if (sfx_frames <= 0)
        return;
    sfx_frames -= dt;
    if (sfx_frames <= 0) {
        ay_tone(0, 0, 0);
        ay_noise(16, 0);
    } else if (sfx_kind == 1) {
        ay_tone(0, 220 - sfx_frames * 8, 11);          /* bandeira */
    } else if (sfx_kind == 2) {
        ay_tone(0, 200 - ((36 - sfx_frames) / 9) * 34, 12); /* par */
    } else if (sfx_kind == 3) {
        ay_tone(0, 90 + (42 - sfx_frames) * 13, 12);   /* morte */
        ay_noise(10, 7);
    } else if (sfx_kind == 4) {
        ay_tone(0, 255 - ((66 - sfx_frames) / 11) * 30, 12);
    } else if (sfx_kind == 5) {
        ay_tone(0, 480, 8);                            /* elevador */
    } else {
        ay_tone(0, 320, 10);                           /* tempo */
    }
}

/* ---------------- estado exposto (smoke test le pelo.map) ------- */
int hero_x, hero_y;
int level_no;                   /* 1..10 */
int loop_no;                    /* volta completa = +1 */
unsigned int score;
int lives;
int flags_left;
int flags_got;
int pair_bonuses;
int time_left;
int deaths_count;
int levels_cleared;
int hero_riding;                /* -1 ou indice do elevador */
int enemy_x[NENEMY], enemy_y[NENEMY], enemy_on[NENEMY];
int elev_x[NELEV], elev_y[NELEV], elev_on[NELEV]; /* elev_y = pes */
int invuln;

static unsigned int hi_score;
static int facing;
static int hero_vy;
static int hero_grounded;
static int hero_acc;
static int frame_no;
static int drawn_level;
static int rng_state;
static int last_flag_type;
static int chain;               /* pares seguidos */
static int time_frames;
static int next_extra;
static int enemy_vy[NENEMY], enemy_grounded[NENEMY];
static int enemy_riding[NENEMY], enemy_dir[NENEMY], enemy_acc[NENEMY];
static int enemy_facing[NENEMY];
static int flag_x[NFLAG], flag_floor[NFLAG], flag_type[NFLAG];
static int flag_on[NFLAG];
static int elev_acc;
static int part_x[NPART], part_y[NPART], part_vx[NPART];
static int part_vy[NPART], part_life[NPART];

/* andares: pes de cada andar, do topo ao terreo */
static const unsigned char floor_feet[NFLOOR] = {48, 82, 116, 150, 184};
/* predios originais: 8 colunas x 5 andares; '#' andar, '.' vao,
 * 'S' poco do elevador (sem andar); terreo sempre inteiro */
static const char *level_rows[NLEVEL][NFLOOR] = {
    {"##S##S##", "##S##S.#", "##S##S#.", "#.S##S##", "########"},
    {"#S####S#", "#S#.##S#", "#S##.#S#", "#S.###S#", "########"},
    {"##S#S###", "##S#S#.#", "#.S#S###", "##S#S.##", "########"},
    {"S###S###", "S#.#S##.", "S###S#.#", "S.##S###", "########"},
    {"##S###S#", "#.S#.#S#", "##S###S#", "##S.##S#", "########"},
    {"###S##S#", "#.#S##S#", "###S.#S#", ".##S##S#", "########"},
    {"#S##S#S#", "#S.#S#S#", "#S##S.S#", "#S#.S#S#", "########"},
    {"S##S##S#", "S##S#.S#", "S.#S##S#", "S##S.#S#", "########"},
    {"##S#S#S#", ".#S#S.S#", "##S.S#S#", "#.S#S#S#", "########"},
    {"#S#S#S##", "#S#S#S.#", ".S#S#S#.", "#S.S#S##", "########"}
};
/* bandeiras por fase: coluna, andar, tipo (pares 0,0,1,1,2,2,3,3) */
static const unsigned char flag_data[NLEVEL][NFLAG][3] = {
    {{0,0,0},{4,1,0},{4,2,1},{5,4,1},{3,0,2},{2,4,2},{1,1,3},{7,4,3}},
    {{0,0,0},{5,1,0},{5,2,1},{5,4,1},{3,0,2},{2,4,2},{2,1,3},{7,4,3}},
    {{0,0,0},{5,1,0},{6,2,1},{5,4,1},{3,0,2},{2,4,2},{1,1,3},{7,4,3}},
    {{1,0,0},{6,1,0},{7,2,1},{5,4,1},{3,0,2},{2,4,2},{3,1,3},{7,4,3}},
    {{0,0,0},{7,1,0},{5,2,1},{5,4,1},{3,0,2},{2,4,2},{3,1,3},{7,4,3}},
    {{0,0,0},{5,1,0},{5,2,1},{5,4,1},{2,0,2},{2,4,2},{2,1,3},{7,4,3}},
    {{0,0,0},{7,1,0},{7,2,1},{5,4,1},{3,0,2},{2,4,2},{3,1,3},{7,4,3}},
    {{1,0,0},{7,1,0},{7,2,1},{5,4,1},{4,0,2},{2,4,2},{2,1,3},{7,4,3}},
    {{0,0,0},{0,2,0},{0,3,1},{5,4,1},{3,0,2},{2,4,2},{3,1,3},{7,4,3}},
    {{0,0,0},{7,1,0},{0,3,1},{5,4,1},{4,0,2},{2,4,2},{2,1,3},{7,4,3}}
};
static const unsigned char enemy_count[NLEVEL] =
    {1, 1, 2, 2, 2, 3, 3, 3, 3, 3};
static const unsigned char level_time[NLEVEL] =
    {80, 78, 76, 74, 72, 70, 68, 66, 64, 62};
/* cor de cada tipo de bandeira (CSS=0) */
static const unsigned char flag_col[4] =
    {COL_RED, COL_YELLOW, COL_GREEN, COL_RED};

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
        next_extra += 10000;
        if (lives < 5)
            lives++;
    }
}

static void mirror_score(void)
{
    *(volatile unsigned char *)0x0123 =
        (unsigned char)(score / 100 > 255 ? 255 : score / 100);
    *(volatile unsigned char *)0x0124 =
        (unsigned char)(hi_score / 100 > 255 ? 255 : hi_score / 100);
}

static char cell_at(int col, int row)
{
    if (col < 0) col = 0;
    if (col > 7) col = 7;
    return level_rows[level_no - 1][row][col];
}

static int floor_index_of(int feet)
{
    int i;
    for (i = 0; i < NFLOOR; i++)
        if (floor_feet[i] == feet)
            return i;
    return -1;
}

/* ha andar sob o centro cx com pes exatamente em feet? */
static int support_at(int cx, int feet)
{
    int row = floor_index_of(feet);
    if (row < 0)
        return 0;
    if (row == NFLOOR - 1)
        return 1;                       /* terreo inteiro */
    return cell_at(cx >> 4, row) == '#';
}

static int shaft_col(int idx)
{
    int c, seen = 0;
    for (c = 0; c < 8; c++) {
        if (cell_at(c, 0) == 'S') {
            if (seen == idx)
                return c;
            seen++;
        }
    }
    return -1;
}

static void setup_level(void)
{
    int i, c;
    flags_left = NFLAG;
    flags_got = 0;
    last_flag_type = -1;
    chain = 0;
    time_left = level_time[level_no - 1];
    if (loop_no > 1) {
        time_left -= (loop_no - 1) * 5;
        if (time_left < 40)
            time_left = 40;
    }
    time_frames = 0;
    for (i = 0; i < NFLAG; i++) {
        flag_x[i] = flag_data[level_no - 1][i][0] * 16 + 3;
        flag_floor[i] = flag_data[level_no - 1][i][1];
        flag_type[i] = flag_data[level_no - 1][i][2];
        flag_on[i] = 1;
    }
    for (i = 0; i < NELEV; i++) {
        c = shaft_col(i);
        if (c < 0) {
            elev_on[i] = 0;
            elev_x[i] = -32;
            elev_y[i] = 184;
        } else {
            elev_on[i] = 1;
            elev_x[i] = c * 16 + 1;
            elev_y[i] = 184 - i * 52;
            if (elev_y[i] < 52)
                elev_y[i] += 120;
        }
    }
    elev_acc = 0;
    for (i = 0; i < NENEMY; i++) {
        enemy_on[i] = i < enemy_count[level_no - 1] ? 1 : 0;
        enemy_x[i] = 104 - i * 36;
        enemy_y[i] = floor_feet[i % 3] - 12;
        enemy_vy[i] = 0;
        enemy_grounded[i] = 1;
        enemy_riding[i] = -1;
        enemy_dir[i] = -1;
        enemy_facing[i] = -1;
        enemy_acc[i] = 0;
    }
    for (i = 0; i < NPART; i++)
        part_life[i] = 0;
    hero_x = 8;
    hero_y = 184 - HERO_H;
    facing = 1;
    hero_vy = 0;
    hero_grounded = 1;
    hero_riding = -1;
    hero_acc = 0;
    invuln = 60;
    drawn_level = level_no;
}

/* save-under das entidades (desenho incremental) */
#define NSAVE 7
static unsigned char save_mem[NSAVE * 104];
static unsigned char save_bx[NSAVE], save_y[NSAVE], save_h[NSAVE];
static unsigned char save_on[NSAVE];

static void save_under(int slot, int x, int y, int h)
{
    int bx = x >> 2, r;
    unsigned char *dst = save_mem + slot * 104;
    const unsigned char *src;
    if (bx < 0) bx = 0;
    if (bx > 28) bx = 28;
    if (y < 0) { h += y; y = 0; }
    if (y + h > 192) h = 192 - y;
    if (h < 0) h = 0;
    if (h > 26) h = 26;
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
    const unsigned char *src = save_mem + slot * 104;
    if (!save_on[slot])
        return;
    save_on[slot] = 0;
    dst = (unsigned char *)(0x8000 + save_y[slot] * 32 + save_bx[slot]);
    for (r = 0; r < save_h[slot]; r++, dst += 32, src += 4)
        memcpy(dst, src, 4);
}

static void erase_entities(void)
{
    int slot;
    for (slot = NSAVE - 1; slot >= 0; slot--)
        restore_under(slot);
}

/* ---------------- HUD e cena ---------------- */
static int hud_score, hud_lives, hud_level, hud_time, hud_flags;

static void draw_hud(int force)
{
    int i;
    if (force) {
        rect_fast(0, 0, 128, HUD_H, COL_BLUE);
        rect_fast(0, HUD_H - 1, 128, 1, COL_GREEN);
        draw_text(2, 2, "PONTOS", COL_GREEN, 1);
        draw_text(2, 8, "FASE", COL_GREEN, 1);
        draw_text(66, 2, "VIDAS", COL_GREEN, 1);
        draw_text(66, 8, "TEMPO", COL_GREEN, 1);
        hud_score = hud_lives = hud_level = hud_time = hud_flags = -1;
    }
    if ((int)score != hud_score) {
        hud_score = (int)score;
        rect_fast(28, 2, 20, 5, COL_BLUE);
        draw_num(28, 2, score, 5, COL_YELLOW);
        mirror_score();
    }
    if (level_no != hud_level) {
        hud_level = level_no;
        rect_fast(20, 8, 24, 5, COL_BLUE);
        draw_num(20, 8, (unsigned int)level_no, 2, COL_YELLOW);
        draw_text(31, 8, "DE 10", COL_GREEN, 1);
    }
    if (lives != hud_lives) {
        hud_lives = lives;
        rect_fast(90, 1, 30, 6, COL_BLUE);
        for (i = 0; i < lives; i++) {
            if (i < 5) {
                rect_fast(90 + i * 6, 2, 4, 2, COL_YELLOW);
                rect_fast(90 + i * 6, 4, 4, 2, COL_GREEN);
            }
        }
    }
    if (time_left != hud_time) {
        hud_time = time_left;
        rect_fast(90, 8, 16, 5, COL_BLUE);
        draw_num(90, 8, (unsigned int)(time_left < 0 ? 0 : time_left),
                 3, time_left <= 10 ? COL_RED : COL_YELLOW);
    }
    if (flags_left != hud_flags) {
        hud_flags = flags_left;
        rect_fast(112, 2, 14, 5, COL_BLUE);
        draw_text(112, 2, "B", COL_GREEN, 1);
        draw_num(117, 2, (unsigned int)flags_left, 1, COL_YELLOW);
    }
}

static void draw_flag(int i)
{
    int feet = floor_feet[flag_floor[i]];
    int x = flag_x[i];
    unsigned char c = flag_col[flag_type[i]];
    rect_fast(x + 3, feet - 13, 1, 13, COL_YELLOW);     /* mastro */
    rect_fast(x + 4, feet - 13, 8, 6, c);               /* flanela */
    if (flag_type[i] == 3)
        rect_fast(x + 4, feet - 11, 8, 2, COL_YELLOW);  /* faixa */
    if (flag_type[i] == 1)
        rect_fast(x + 7, feet - 13, 2, 6, COL_RED);
    if (flag_type[i] == 2)
        rect_fast(x + 4, feet - 8, 8, 1, COL_YELLOW);
}

static void erase_flag(int i)
{
    int feet = floor_feet[flag_floor[i]];
    rect_fast(flag_x[i] + 2, feet - 14, 12, 14, COL_BLUE);
}

/* cena inteira: so na troca de fase (transicao) */
static void draw_scene(void)
{
    int r, c, i, x, y;
    draw_hud(1);
    rect_fast(0, HUD_H, 128, 192 - HUD_H, COL_BLUE);    /* predio */
    /* janelas e tijolos decorativos */
    for (r = 0; r < NFLOOR; r++) {
        for (c = 0; c < 8; c++) {
            x = c * 16;
            y = floor_feet[r] - 30;
            if (cell_at(c, r) == 'S')
                continue;
            if (((c + r) & 1) == 0) {
                rect_fast(x + 3, y, 9, 12, COL_YELLOW);
                rect_fast(x + 4, y + 1, 7, 10, COL_BLUE);
                rect_fast(x + 7, y + 1, 1, 10, COL_YELLOW);
            } else {
                rect_fast(x + 2, y + 4, 12, 2, COL_RED);
                rect_fast(x + 5, y + 10, 8, 2, COL_RED);
            }
        }
    }
    /* pocos dos elevadores: guias verdes e setas para cima */
    for (i = 0; i < NELEV; i++) {
        if (!elev_on[i])
            continue;
        x = elev_x[i];
        rect_fast(x - 1, HUD_H, 1, 192 - HUD_H, COL_GREEN);
        rect_fast(x + 14, HUD_H, 1, 192 - HUD_H, COL_GREEN);
        for (y = 26; y < 184; y += 34) {
            rect_fast(x + 6, y, 2, 6, COL_GREEN);
            rect_fast(x + 4, y + 2, 6, 2, COL_GREEN);
        }
    }
    /* andares */
    for (r = 0; r < NFLOOR; r++) {
        for (c = 0; c < 8; c++) {
            if (r < NFLOOR - 1) {
                if (cell_at(c, r) != '#')
                    continue;
            }
            x = c * 16;
            y = floor_feet[r];
            rect_fast(x, y, 16, 3, COL_YELLOW);
            rect_fast(x, y + 3, 16, 2, COL_RED);
        }
    }
    rect_fast(0, 189, 128, 3, COL_RED);                 /* base */
    for (i = 0; i < NFLAG; i++)
        if (flag_on[i])
            draw_flag(i);
    drawn_level = level_no;
}

static void draw_elevator(int i)
{
    int x = elev_x[i];
    int feet = elev_y[i];
    save_under(i, x - 1, feet - 22, 24);
    rect_fast(x, feet - 22, 14, 2, COL_GREEN);          /* teto */
    rect_fast(x, feet - 22, 2, 22, COL_GREEN);
    rect_fast(x + 12, feet - 22, 2, 22, COL_GREEN);
    rect_fast(x + 2, feet - 12, 10, 1, COL_YELLOW);     /* grade */
    rect_fast(x, feet - 2, 14, 2, COL_YELLOW);          /* piso */
    rect_fast(x + 6, feet - 26, 2, 4, COL_GREEN);       /* cabo */
}

static void draw_entities(void)
{
    int i;
    for (i = 0; i < NELEV; i++)
        if (elev_on[i])
            draw_elevator(i);
    for (i = 0; i < NENEMY; i++) {
        if (!enemy_on[i])
            continue;
        save_under(3 + i, enemy_x[i] - 1, enemy_y[i], 12);
        if ((frame_no >> 2) & 1)
            blit_sprite(enemy_x[i] - 1, enemy_y[i], 3, 12,
                        spr_cat1, enemy_facing[i] < 0);
        else
            blit_sprite(enemy_x[i] - 1, enemy_y[i], 3, 12,
                        spr_cat2, enemy_facing[i] < 0);
    }
    if (invuln > 0) {
        if ((frame_no >> 2) & 1)
            return;                             /* piscada */
    }
    save_under(6, hero_x - 1, hero_y, HERO_H);
    if ((frame_no >> 2) & 1)
        blit_sprite(hero_x - 1, hero_y + 1, 3, 13, spr_hero1,
                    facing < 0);
    else
        blit_sprite(hero_x - 1, hero_y + 1, 3, 13, spr_hero2,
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

static void spawn_particles(int x, int y, int n)
{
    int i, made = 0;
    for (i = 0; i < NPART; i++) {
        if (part_life[i] > 0)
            continue;
        part_x[i] = x;
        part_y[i] = y;
        part_vx[i] = rnd(5) - 2;
        part_vy[i] = -rnd(4);
        part_life[i] = 14 + rnd(10);
        made++;
        if (made >= n)
            return;
    }
}

static void update_particles(void)
{
    int i;
    for (i = 0; i < NPART; i++) {
        if (part_life[i] <= 0)
            continue;
        rect_fast(part_x[i], part_y[i], 2, 2, COL_BLUE);
        part_life[i]--;
        if (part_life[i] <= 0)
            continue;
        part_x[i] += part_vx[i];
        part_y[i] += part_vy[i];
        if ((frame_no & 1) == 0)
            part_vy[i]++;
        if (part_x[i] < 0) part_x[i] = 0;
        if (part_x[i] > 126) part_x[i] = 126;
        if (part_y[i] < HUD_H) part_y[i] = HUD_H;
        if (part_y[i] > 188) part_y[i] = 188;
        rect_fast(part_x[i], part_y[i], 2, 2,
                  (i & 1) ? COL_YELLOW : COL_RED);
    }
}

/* ---------------- fisica: queda e elevador, sem pulo ------------ */
static void update_elevators(void)
{
    int i, speed;
    speed = 9 + level_no / 2 + (loop_no - 1) * 2;
    if (speed > 17)
        speed = 17;
    elev_acc += speed;
    while (elev_acc >= 10) {
        elev_acc -= 10;
        for (i = 0; i < NELEV; i++) {
            if (!elev_on[i])
                continue;
            elev_y[i]--;                /* elevador so sobe */
            if (elev_y[i] < 44) {
                /* volta ao terreo; quem ficou dentro cai */
                if (hero_riding == i) {
                    hero_riding = -1;
                    hero_grounded = 0;
                    hero_vy = 1;
                }
                {
                    int e;
                    for (e = 0; e < NENEMY; e++) {
                        if (enemy_riding[e] == i) {
                            enemy_riding[e] = -1;
                            enemy_grounded[e] = 0;
                            enemy_vy[e] = 1;
                        }
                    }
                }
                elev_y[i] = 184;
            }
        }
    }
}

/* move uma entidade; dir -1/0/1, speed em decimos de px/quadro */
static void move_entity(int *px, int *py, int *pvy, int *pgrounded,
                        int *priding, int dir, int speed, int *pacc,
                        int height)
{
    int cx, feet, i, step;
    *pacc += speed;
    step = 0;
    while (*pacc >= 10) {
        *pacc -= 10;
        step++;
    }
    if (*priding >= 0) {
        i = *priding;
        *py = elev_y[i] - height;
        *px += dir * step;
        if (*px < 0) *px = 0;
        if (*px > 118) *px = 118;
        cx = *px + 5;
        feet = *py + height;
        if (cx < elev_x[i]) {
            *priding = -1;
        } else if (cx >= elev_x[i] + 14) {
            *priding = -1;
        }
        if (*priding < 0) {
            if (support_at(cx, feet)) {
                *pgrounded = 1;
                *pvy = 0;
            } else {
                *pgrounded = 0;
                *pvy = 1;
            }
        }
        return;
    }
    *px += dir * step;                  /* no ar tambem vira */
    if (*px < 0) *px = 0;
    if (*px > 118) *px = 118;
    cx = *px + 5;
    feet = *py + height;
    if (*pgrounded) {
        /* elevador que chega por baixo recolhe quem esta no poco */
        for (i = 0; i < NELEV; i++) {
            if (!elev_on[i])
                continue;
            if (cx >= elev_x[i]) {
                if (cx < elev_x[i] + 14) {
                    if (elev_y[i] <= feet + 4) {
                        if (elev_y[i] >= feet - 6) {
                            *priding = i;
                            *py = elev_y[i] - height;
                            return;
                        }
                    }
                }
            }
        }
        if (!support_at(cx, feet)) {
            *pgrounded = 0;
            *pvy = 1;
        }
        return;
    }
    /* queda */
    {
        int prev_feet = feet;
        *py += *pvy;
        if ((frame_no & 1) == 0) {
            if (*pvy < 6)
                (*pvy)++;
        }
        feet = *py + height;
        cx = *px + 5;
        /* pouso no piso do elevador */
        for (i = 0; i < NELEV; i++) {
            if (!elev_on[i])
                continue;
            if (cx >= elev_x[i]) {
                if (cx < elev_x[i] + 14) {
                    if (feet >= elev_y[i]) {
                        if (feet <= elev_y[i] + 9) {
                            if (prev_feet <= elev_y[i] + 9) {
                                *priding = i;
                                *pgrounded = 1;
                                *pvy = 0;
                                *py = elev_y[i] - height;
                                return;
                            }
                        }
                    }
                }
            }
        }
        /* pouso num andar */
        for (i = 0; i < NFLOOR; i++) {
            int pf = floor_feet[i];
            if (prev_feet <= pf) {
                if (feet >= pf) {
                    if (support_at(cx, pf)) {
                        *py = pf - height;
                        *pgrounded = 1;
                        *pvy = 0;
                        return;
                    }
                }
            }
        }
        if (feet >= 184) {              /* terreo, sempre */
            *py = 184 - height;
            *pgrounded = 1;
            *pvy = 0;
        }
    }
}

/* ---------------- perseguidores: mesma fisica do heroi ----------- */
static int enemy_decide(int e)
{
    int cx = enemy_x[e] + 5;
    int feet = enemy_y[e] + 12;
    int hero_feet = hero_y + HERO_H;
    int i, best, bestd, dir;
    if (enemy_riding[e] >= 0) {
        i = enemy_riding[e];
        if (elev_y[i] <= hero_feet + 2) {
            /* chegou ao andar do heroi (ou passou): sai do lado dele */
            if (hero_x + 5 < elev_x[i] + 7)
                return -1;
            return 1;
        }
        /* fica no meio da cabine enquanto sobe */
        if (cx < elev_x[i] + 6) return 1;
        if (cx > elev_x[i] + 8) return -1;
        return 0;
    }
    if (!enemy_grounded[e]) {
        if (hero_x > enemy_x[e] + 2) return 1;
        if (hero_x < enemy_x[e] - 2) return -1;
        return 0;
    }
    if (hero_feet < feet - 12) {
        /* heroi acima: procura o poco mais perto e espera o
         * elevador chegar por baixo antes de entrar */
        best = -1;
        bestd = 999;
        for (i = 0; i < NELEV; i++) {
            int d;
            if (!elev_on[i])
                continue;
            d = elev_x[i] + 7 - cx;
            if (d < 0) d = -d;
            if (d < bestd) {
                bestd = d;
                best = i;
            }
        }
        if (best < 0)
            return 0;
        if (elev_y[best] <= feet + 30) {
            if (elev_y[best] >= feet - 8) {
                /* elevador chegando: entra no poco */
                if (cx < elev_x[best] + 7) return 1;
                if (cx > elev_x[best] + 7) return -1;
                return 0;
            }
        }
        /* espera na beira do poco */
        {
            int wait_x = elev_x[best] + 7;
            if (cx < wait_x)
                wait_x -= 13;
            else
                wait_x += 13;
            if (cx < wait_x - 1) return 1;
            if (cx > wait_x + 1) return -1;
            return 0;
        }
    }
    if (hero_feet > feet + 12) {
        /* heroi abaixo: procura um vao ou poco para descer */
        int row = floor_index_of(feet);
        if (row >= 0) {
            if (row < NFLOOR - 1) {
                best = -1;
                bestd = 999;
                for (i = 0; i < 8; i++) {
                    int d;
                    if (cell_at(i, row) == '#')
                        continue;
                    d = i * 16 + 8 - cx;
                    if (d < 0) d = -d;
                    if (d < bestd) {
                        bestd = d;
                        best = i;
                    }
                }
                if (best >= 0) {
                    if (cx < best * 16 + 8) return 1;
                    if (cx > best * 16 + 8) return -1;
                    return 0;
                }
            }
        }
    }
    dir = 0;
    if (hero_x > enemy_x[e] + 1) dir = 1;
    if (hero_x < enemy_x[e] - 1) dir = -1;
    return dir;
}

static void update_enemies(void)
{
    int e, speed;
    speed = 9 + level_no / 2 + (loop_no - 1) * 2;
    if (speed > 15)
        speed = 15;
    for (e = 0; e < NENEMY; e++) {
        if (!enemy_on[e])
            continue;
        enemy_dir[e] = enemy_decide(e);
        if (enemy_dir[e] != 0)
            enemy_facing[e] = enemy_dir[e];
        move_entity(&enemy_x[e], &enemy_y[e], &enemy_vy[e],
                    &enemy_grounded[e], &enemy_riding[e],
                    enemy_dir[e], speed, &enemy_acc[e], 12);
    }
}

/* heroi: devolve 0 normal, 1 morreu, 2 fase vencida */
static int update_hero(int input)
{
    int dir = 0, i;
    if (input & MOVE_LEFT) {
        dir = -1;
        facing = -1;
    }
    if (input & MOVE_RIGHT) {
        dir = 1;
        facing = 1;
    }
    move_entity(&hero_x, &hero_y, &hero_vy, &hero_grounded,
                &hero_riding, dir, 17, &hero_acc, HERO_H);
    /* bandeiras */
    for (i = 0; i < NFLAG; i++) {
        if (!flag_on[i])
            continue;
        if (boxes_overlap(hero_x, hero_y, 10, HERO_H,
                          flag_x[i] + 2,
                          floor_feet[flag_floor[i]] - 13, 10, 13)) {
            flag_on[i] = 0;
            flags_left--;
            flags_got++;
            erase_flag(i);
            spawn_particles(flag_x[i] + 6,
                            floor_feet[flag_floor[i]] - 10, 8);
            if (flag_type[i] == last_flag_type) {
                chain++;
                pair_bonuses++;
                add_score(100 + 200 * chain);
                last_flag_type = -1;
                sfx_start(2);
            } else {
                last_flag_type = flag_type[i];
                add_score(100);
                sfx_start(1);
            }
            if (flags_left <= 0)
                return 2;
        }
    }
    /* perseguidor encostou: perde vida */
    if (invuln <= 0) {
        for (i = 0; i < NENEMY; i++) {
            if (!enemy_on[i])
                continue;
            if (boxes_overlap(hero_x + 1, hero_y + 2, 8, HERO_H - 2,
                              enemy_x[i] + 1, enemy_y[i] + 2, 8, 10))
                return 1;
        }
    }
    return 0;
}

static void death_animation(void)
{
    int i;
    sfx_start(3);
    spawn_particles(hero_x + 5, hero_y + 6, 14);
    for (i = 0; i < 36; i++) {
        erase_entities();
        update_particles();
        draw_entities();
        sfx_tick(1);
        frame_wait();
        frame_no++;
    }
    sound_off();
}

static void level_intro(void)
{
    int i;
    draw_scene();
    draw_entities();
    rect_fast(24, 74, 80, 34, COL_GREEN);
    rect_fast(26, 76, 76, 30, COL_BLUE);
    draw_text_c(82, "FASE", COL_YELLOW, 2);
    draw_num(76, 82, (unsigned int)level_no, 2, COL_YELLOW);
    draw_text_c(96, "PEGUE AS BANDEIRAS", COL_GREEN, 1);
    for (i = 0; i < 45; i++) {
        sfx_tick(1);
        frame_wait();
        frame_no++;
    }
    draw_scene();
    draw_entities();
}

/* joga uma partida; devolve quando acabam as vidas */
static void play_game(void)
{
    score = 0;
    lives = 3;
    level_no = 1;
    loop_no = 1;
    deaths_count = 0;
    levels_cleared = 0;
    pair_bonuses = 0;
    next_extra = 10000;
    rng_state = (int)ticks | 1;
    setup_level();
    music_on = 1;
    music_step = 0;
    level_intro();

    while (lives > 0) {
        int input, dt, step, result = 0;
        unsigned int now = ticks;
        static unsigned int last_ticks;
        dt = (int)((now - last_ticks) / 12U);
        last_ticks = now;
        if (dt < 1) dt = 1;
        if (dt > 3) dt = 3;
        frame_no++;

        if (level_no != drawn_level) {  /* transicao/poke externo */
            setup_level();
            draw_scene();
        }
        input = read_input();
        erase_entities();
        update_particles();
        for (step = 0; step < dt; step++) {
            update_elevators();
            if (result == 0)
                result = update_hero(input);
            update_enemies();
            if (invuln > 0)
                invuln--;
            time_frames++;
            if (time_frames >= 30) {
                time_frames = 0;
                time_left--;
                if (time_left == 10)
                    sfx_start(6);
                if (time_left <= 0) {
                    if (result == 0)
                        result = 1;     /* tempo acabou */
                }
            }
        }
        if (result == 2) {              /* fase vencida */
            int bonus = time_left * 10;
            int i;
            levels_cleared++;
            draw_entities();
            draw_hud(0);
            sfx_start(4);
            rect_fast(18, 70, 92, 42, COL_GREEN);
            rect_fast(20, 72, 88, 38, COL_BLUE);
            draw_text_c(78, "FASE COMPLETA!", COL_YELLOW, 1);
            draw_text(30, 90, "BONUS TEMPO", COL_GREEN, 1);
            draw_num(78, 90, (unsigned int)bonus, 4, COL_YELLOW);
            add_score(bonus);
            for (i = 0; i < 70; i++) {
                sfx_tick(1);
                frame_wait();
                frame_no++;
            }
            sound_off();
            music_on = 1;
            level_no++;
            if (level_no > NLEVEL) {
                level_no = 1;
                loop_no++;
            }
            setup_level();
            level_intro();
            continue;
        }
        if (result == 1) {              /* morreu / tempo */
            lives--;
            deaths_count++;
            draw_hud(0);
            death_animation();
            if (lives <= 0)
                return;
            music_on = 1;
            setup_level();              /* refaz a fase do zero */
            level_intro();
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
    level_no = 1;
    loop_no = 1;
    score = 0;
    lives = 3;
    setup_level();
    invuln = 0;
    draw_scene();
    rect_fast(0, 0, 128, HUD_H, COL_BLUE);
    rect_fast(28, 16, 72, 40, COL_BLUE);
    draw_text_c(20, "LIFT", COL_RED, 4);
    draw_text_c(18, "LIFT", COL_YELLOW, 4);
    draw_text_c(44, "MC-1000", COL_YELLOW, 2);
    hero_x = 52;
    hero_y = 184 - HERO_H;
    facing = 1;
    draw_entities();
    rect_fast(0, 128, 128, 44, COL_BLUE);
    draw_text_c(132, "PEGUE AS 8 BANDEIRAS", COL_YELLOW, 1);
    draw_text_c(141, "PAR EM SEGUIDA DA BONUS", COL_GREEN, 1);
    draw_text_c(150, "ELEVADOR SO SOBE - SEM PULO", COL_GREEN, 1);
    draw_text_c(159, "O P OU JOYSTICK: ESQ DIR", COL_GREEN, 1);
    if (hi_score > 0) {
        draw_text(30, 174, "RECORDE", COL_GREEN, 1);
        draw_num(62, 174, hi_score, 5, COL_YELLOW);
    }
}

static void title_screen(void)
{
    int input, prev = 0xFFFF;
    draw_title();
    music_on = 1;
    music_step = 0;
    for (;;) {
        input = read_input();
        if (input & MOVE_FIRE) {
            if (!(prev & MOVE_FIRE)) {
                control_joystick_mode =
                    input_fire_joy && !input_fire_key;
                sound_off();
                return;
            }
        }
        prev = input;
        erase_entities();
        update_elevators();
        draw_entities();
        sfx_tick(1);
        frame_wait();
        frame_no++;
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
    sound_off();
    rect_fast(14, 52, 100, 84, COL_GREEN);
    rect_fast(16, 54, 96, 80, COL_BLUE);
    draw_text_c(64, "FIM DE JOGO", COL_RED, 2);
    draw_text_c(62, "FIM DE JOGO", COL_YELLOW, 2);
    draw_text(26, 86, "PONTOS", COL_GREEN, 1);
    draw_num(54, 86, score, 5, COL_YELLOW);
    draw_text(26, 96, "FASES", COL_GREEN, 1);
    draw_num(54, 96, (unsigned int)levels_cleared, 2, COL_YELLOW);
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
