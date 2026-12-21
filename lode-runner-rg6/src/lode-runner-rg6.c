/*
 * LODE RUNNER RG6 MC-1000 - conversao homebrew para o CCE MC-1000
 * ----------------------------------------------------------------
 * VARIANTE RG6/HGR DE GRADE LARGA do Lode Runner do conjunto
 * "PC 6001 - PL48 + MC 1000", ao lado da versao CG6 ja pronta
 * (decisao de Marcelo em 2026-12-18: ficam as duas). EXIGE a
 * expansao PL48 (48 KB de RAM) com a ROM B (MC-1000B), como o
 * original de PC-6001 pedia Mode 2/32 KB; o crt0 do z88dk
 * detecta os 48 KB e poe a pilha em 0xBFFF. Sem a PL48 nao
 * carrega direito: nao e defeito, e o requisito do conjunto.
 *
 * Recriacao ORIGINAL, escrita do zero em C (z88dk, alvo
 * +mc1000), das regras publicamente descritas do classico
 * Lode Runner (Broderbund, 1983; versao PC-6001 em Mode 2):
 * pegar todo o ouro da tela fugindo dos guardas, cavando
 * buracos nos tijolos para aprisiona-los (o buraco fecha
 * sozinho depois de alguns segundos), subindo escadas e
 * atravessando cordas; com o ouro todo recolhido aparece a
 * escada de saida ate o topo. Nenhuma ROM foi baixada e nenhum
 * codigo, desenho, som ou fase do original foi copiado: as 16
 * fases de grade larga, os sprites e os sons sao originais.
 * Credito: Preparado por Marcelo Coelho Silva.
 *
 * Motor reaproveitado da versao CG6 (e dos portes provados
 * Freeway/H.E.R.O./Pitfall!/Canyon Climber MC-1000): modo de
 * jogo do MC-1000 (fita principal -subtype=gaming/TLOAD,
 * pagina 0x0100 reinicializada, placar espelhado, IRQ da ROM
 * nao encadeada), IRQ propria de 368 Hz, matriz direta pelo
 * AY-3-8910 com o reg7 reescrito a cada varredura, modo de
 * entrada escolhido por quem comeca (M = teclado, fogo =
 * joystick, sem misturar) e desenho incremental com save-under.
 *
 * Video RG6/HGR 256x192, 2 cores (branco sobre preto, CSS=1),
 * porta 0x80 = 0x9E, como nos outros RG6 do workspace (Missile
 * Command, Asteroids, Shut the Box, Space Invaders RG6):
 * bit7 A/G=1, bits4-2 GM=111 (RG6), bit1 CSS=1, bit0=0.
 * Grade larga de 32x14 blocos de 8x12 sob o HUD de 16 px -
 * mais larga que a classica 28x16 e o dobro das 16 colunas da
 * versao CG6. Sem cor, cada bloco tem padrao proprio legivel:
 * tijolo oco com argamassa, solido xadrez denso, falso
 * identico ao tijolo (e o truque dele), escada de trilhos e
 * degraus, corda com no, ouro em barra solida com brilho,
 * buraco com bordas estreitas; heroi de contorno e guarda de
 * chapeu largo e corpo bloco.
 *
 * Controles: O/P ou joystick correr; Q/I/cima e A/baixo
 * escadas; na corda, lados atravessam e baixo larga;
 * M/espaco ou fogo cava o tijolo diagonal-abaixo (no sentido
 * segurado, ou no sentido do olhar). Quem comeca escolhe o
 * modo: fogo = joystick (Q desce); M = teclado (Q sobe).
*/

#include <stdint.h>
#include <string.h>
#include <arch/z80.h>

#define MOVE_RIGHT 1
#define MOVE_LEFT  2
#define MOVE_DOWN  4
#define MOVE_UP    8
#define MOVE_FIRE  16

#define COL_BLACK   0
#define COL_WHITE   1

#define HUD_H   16
#define COLS    32
#define ROWS    14
#define TW      8
#define TH      12
#define OY      16
#define NLEVEL  16
#define NGUARD  4
#define MAXHOLE 10

#define T_EMPTY  0
#define T_BRICK  1
#define T_SOLID  2
#define T_LADDER 3
#define T_ROPE   4
#define T_GOLD   5
#define T_HOLE   6
#define T_FALSE  7

static void plot(int x, int y, unsigned char c);
static void rect_fast(int x, int y, int w, int h, unsigned char c);

/* plot/rect_fast em assembly no formato RG6 (1 bit/pixel,
 * 32 bytes por linha), reaproveitados do Shut the Box RG6 */
/* plot em assembly no formato RG6 (1 bit/pixel, 32 bytes/linha) */
#asm
_plot:
    push ix
    ld ix,0
    add ix,sp
    ld a,(ix+4)         ; cor (0/1)
    ld (plot_c),a
    ld l,(ix+6)         ; y
    ld h,(ix+7)
    ld (plot_y),hl
    ld l,(ix+8)         ; x
    ld h,(ix+9)
    ld (plot_x),hl
    pop ix
    ld a,h
    or a
    ret nz              ; x fora de 0..255 (inclui negativos)
    ld hl,(plot_y)
    ld a,h
    or a
    ret nz
    ld a,l
    cp 192
    ret nc
    ; p = $8000 + y*32 + x/8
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
    srl a
    ld e,a
    ld d,0
    add hl,de
    ; mascara = $80 >> (x&7)
    ld a,(plot_x)
    and 7
    ld b,a
    ld a,$80
    inc b
plot_sh:
    dec b
    jr z,plot_msk
    srl a
    jr plot_sh
plot_msk:
    ld b,a
    ld a,(plot_c)
    or a
    jr z,plot_off
    ld a,b
    or (hl)
    ld (hl),a
    ret
plot_off:
    ld a,b
    cpl
    and (hl)
    ld (hl),a
    ret
plot_x: dw 0
plot_y: dw 0
plot_c: db 0
#endasm

#asm
_rect_fast:
    push ix
    ld ix,0
    add ix,sp
    ld a,(ix+4)         ; cor
    or a
    ld a,0
    jr z,rf_fill
    ld a,$FF
rf_fill:
    ld (rf_pat),a
    ld a,(ix+6)         ; h
    ld (rf_h),a
    ld a,(ix+7)
    or a
    jp nz,rf_ret
    ld a,(rf_h)
    or a
    jp z,rf_ret
    ld l,(ix+8)         ; w
    ld h,(ix+9)
    ld (rf_w),hl
    ld a,(ix+10)        ; y
    ld (rf_y),a
    ld a,(ix+11)
    or a
    jp nz,rf_ret
    ld a,(rf_y)
    cp 192
    jp nc,rf_ret
    ld l,(ix+12)        ; x
    ld h,(ix+13)
    ld (rf_x),hl
    pop ix
    ; recorte vertical: y+h <= 192
    ld a,(rf_y)
    ld b,a
    ld a,(rf_h)
    add a,b
    jr nc,rf_hok
    ld a,192
    sub b
    ld (rf_h),a
rf_hok:
    ld a,b
    ld c,a
    ld a,(rf_h)
    add a,c
    cp 193
    jr c,rf_hok2
    ld a,192
    sub c
    ld (rf_h),a
rf_hok2:
    ; recorte a esquerda
    ld hl,(rf_x)
    bit 7,h
    jr z,rf_xok
    ld de,(rf_w)
    add hl,de
    bit 7,h
    ret nz
    ld a,h
    or l
    ret z
    ld (rf_w),hl
    ld hl,0
    ld (rf_x),hl
rf_xok:
    ld a,(rf_x+1)
    or a
    ret nz
    ld hl,(rf_w)
    bit 7,h
    ret nz
    ld a,h
    or l
    ret z
    ld de,(rf_x)
    add hl,de
    ld a,h
    or a
    jr z,rf_wok
    ld hl,(rf_x)
    ld a,l
    neg
    ld l,a
    ld h,0
    ld (rf_w),hl
rf_wok:
    ld hl,(rf_x)
    ld de,(rf_w)
    add hl,de
    dec hl
    ld a,l
    srl a
    srl a
    srl a
    ld (rf_b2),a
    ld a,(rf_x)
    srl a
    srl a
    srl a
    ld (rf_b1),a
    ld b,a
    ld a,(rf_b2)
    sub b
    ld (rf_n),a
    ld a,(rf_x)
    and 7
    ld e,a
    ld d,0
    ld hl,rf_m1tab
    add hl,de
    ld a,(hl)
    ld (rf_m1),a
    ld hl,(rf_x)
    ld de,(rf_w)
    add hl,de
    dec hl
    ld a,l
    and 7
    ld e,a
    ld d,0
    ld hl,rf_m2tab
    add hl,de
    ld a,(hl)
    ld (rf_m2),a
    ; p = $8000 + y*32 + b1
    ld a,(rf_y)
    ld l,a
    ld h,0
    add hl,hl
    add hl,hl
    add hl,hl
    add hl,hl
    add hl,hl
    ld de,$8000
    add hl,de
    ld a,(rf_b1)
    ld e,a
    ld d,0
    add hl,de
    ld (rf_p),hl
    ld a,(rf_h)
    ld (rf_rows),a
rf_row:
    ld hl,(rf_p)
    ld a,(rf_n)
    or a
    jr z,rf_single
    ld a,(rf_m1)
    ld b,a
    cpl
    and (hl)
    ld c,a
    ld a,(rf_pat)
    and b
    or c
    ld (hl),a
    inc hl
    ld a,(rf_n)
    dec a
    jr z,rf_last
    ld b,a
    ld a,(rf_pat)
rf_mid:
    ld (hl),a
    inc hl
    djnz rf_mid
rf_last:
    ld a,(rf_m2)
    ld b,a
    cpl
    and (hl)
    ld c,a
    ld a,(rf_pat)
    and b
    or c
    ld (hl),a
    jr rf_next
rf_single:
    ld a,(rf_m1)
    ld b,a
    ld a,(rf_m2)
    and b
    ld b,a
    cpl
    and (hl)
    ld c,a
    ld a,(rf_pat)
    and b
    or c
    ld (hl),a
rf_next:
    ld hl,(rf_p)
    ld de,32
    add hl,de
    ld (rf_p),hl
    ld a,(rf_rows)
    dec a
    ld (rf_rows),a
    jr nz,rf_row
    ret
rf_ret:
    pop ix
    ret
rf_m1tab: db $FF,$7F,$3F,$1F,$0F,$07,$03,$01
rf_m2tab: db $80,$C0,$E0,$F0,$F8,$FC,$FE,$FF
rf_x: dw 0
rf_w: dw 0
rf_p: dw 0
rf_y: db 0
rf_h: db 0
rf_pat: db 0
rf_b1: db 0
rf_b2: db 0
rf_n: db 0
rf_m1: db 0
rf_m2: db 0
rf_rows: db 0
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
    int cx[3], ry[5];
    const struct glyph *g;
    ry[0] = y;
    for (r = 1; r < 5; r++)
        ry[r] = ry[r - 1] + scale;
    for (; *s; s++) {
        g = font;
        while (g->ch && g->ch != *s) g++;
        cx[0] = x;
        cx[1] = x + scale;
        cx[2] = cx[1] + scale;
        for (r = 0; r < 5; r++)
            for (col = 0; col < 3; col++)
                if (g->rows[r] & (4 >> col)) {
                    if (scale == 1)
                        plot(cx[col], ry[r], c);
                    else
                        rect_fast(cx[col], ry[r], scale, scale, c);
                }
        x = cx[2] + scale + scale;
    }
}

static int text_w(const char *s, int scale)
{
    return (int)strlen(s) * 4 * scale - scale;
}

static void draw_text_c(int y, const char *s, unsigned char c, int scale)
{
    draw_text((256 - text_w(s, scale)) / 2, y, s, c, scale);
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


/* sprites originais 8x11 monocromaticos (mascara+dados,
 * 1bpp RG6; heroi de contorno, guarda de chapeu e bloco).
 * O blit desloca em assembly, sem tabelas pre-deslocadas. */
static const unsigned char spr_hero1[] = { 0x30,0x30,0x78,0x48,0x78,0x48,0x30,0x30,0x78,0x78,0xFC,0xB4,0x30,0x30,0x48,0x48,0x84,0x84,0x82,0x82,0xC3,0xC3 };
static const unsigned char spr_hero1_m[] = { 0x0C,0x0C,0x1E,0x12,0x1E,0x12,0x0C,0x0C,0x1E,0x1E,0x3F,0x2D,0x0C,0x0C,0x12,0x12,0x21,0x21,0x41,0x41,0xC3,0xC3 };
static const unsigned char spr_hero2[] = { 0x30,0x30,0x78,0x48,0x78,0x48,0x30,0x30,0x78,0x78,0xFC,0xB4,0x30,0x30,0x28,0x28,0x30,0x30,0x48,0x48,0x86,0x86 };
static const unsigned char spr_hero2_m[] = { 0x0C,0x0C,0x1E,0x12,0x1E,0x12,0x0C,0x0C,0x1E,0x1E,0x3F,0x2D,0x0C,0x0C,0x14,0x14,0x0C,0x0C,0x12,0x12,0x61,0x61 };
static const unsigned char spr_hero_climb[] = { 0x99,0x99,0xBD,0xA5,0x5A,0x5A,0x3C,0x3C,0x7E,0x3C,0x3C,0x3C,0x42,0x42,0x42,0x42,0x81,0x81,0x81,0x81,0xC3,0xC3 };
static const unsigned char spr_hero_climb_m[] = { 0x99,0x99,0xBD,0xA5,0x5A,0x5A,0x3C,0x3C,0x7E,0x3C,0x3C,0x3C,0x42,0x42,0x42,0x42,0x81,0x81,0x81,0x81,0xC3,0xC3 };
static const unsigned char spr_guard1[] = { 0x7E,0x7E,0xFF,0xFF,0x7E,0x5A,0x3C,0x3C,0x7E,0x7E,0xFF,0x81,0xFF,0x81,0x7E,0x7E,0x66,0x66,0x66,0x66,0xE7,0xE7 };
static const unsigned char spr_guard1_m[] = { 0x7E,0x7E,0xFF,0xFF,0x7E,0x5A,0x3C,0x3C,0x7E,0x7E,0xFF,0x81,0xFF,0x81,0x7E,0x7E,0x66,0x66,0x66,0x66,0xE7,0xE7 };
static const unsigned char spr_guard2[] = { 0x7E,0x7E,0xFF,0xFF,0x7E,0x5A,0x3C,0x3C,0x7E,0x7E,0xFF,0x81,0xFF,0x81,0x7E,0x7E,0x3C,0x3C,0x66,0x66,0xC3,0xC3 };
static const unsigned char spr_guard2_m[] = { 0x7E,0x7E,0xFF,0xFF,0x7E,0x5A,0x3C,0x3C,0x7E,0x7E,0xFF,0x81,0xFF,0x81,0x7E,0x7E,0x3C,0x3C,0x66,0x66,0xC3,0xC3 };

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
 * Canal A: efeitos. Ruido no canal C: cavar/morte.
 * Mixer 0x5C: IOA saida (bit6=1), IOB entrada (bit7=0), tom A
 * ligado, tons B/C desligados, ruido so no C. A varredura da
 * matriz reescreve este mesmo valor no reg7. */
static int sfx_frames;
static int sfx_kind; /*1 cavar 2 ouro 3 guarda preso 4 morte
                        5 saida aberta 6 fase vencida 7 queda*/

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
    if (kind == 1) sfx_frames = 12;
    else if (kind == 2) sfx_frames = 24;
    else if (kind == 3) sfx_frames = 16;
    else if (kind == 4) sfx_frames = 42;
    else if (kind == 5) sfx_frames = 44;
    else if (kind == 6) sfx_frames = 56;
    else sfx_frames = 10;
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
        ay_tone(0, 420, 10);                           /* cavar */
        ay_noise(5, 9);
    } else if (sfx_kind == 2) {
        ay_tone(0, 191 - ((24 - sfx_frames) / 6) * 36, 11);
    } else if (sfx_kind == 3) {
        ay_tone(0, 300 + sfx_frames * 16, 11);         /* preso */
    } else if (sfx_kind == 4) {
        ay_tone(0, 90 + (42 - sfx_frames) * 13, 12);   /* morte */
        ay_noise(9, 6);
    } else if (sfx_kind == 5) {
        ay_tone(0, 255 - ((44 - sfx_frames) / 11) * 42, 11);
    } else if (sfx_kind == 6) {
        ay_tone(0, 255 - ((56 - sfx_frames) / 14) * 40, 11);
    } else {
        ay_noise(12, 7);                               /* queda */
    }
}

/* ---------------- estado exposto (smoke test le pelo.map) ------- */
int hero_x, hero_y;
int hero_state;        /* 0 normal, 1 escada, 2 corda, 3 saindo do buraco */
int hero_falling;
int level_no;          /* fase atual, 1..16 */
int cycle_no;          /* volta completa nas 16 fases */
unsigned int score;
int lives;
int gold_left, gold_total;
int exit_revealed;
int digs_count;
int deaths_count;
int levels_cleared;
int guards_trapped_count;
int guards_dead_count;
int guard_x[NGUARD], guard_y[NGUARD];
int guard_state[NGUARD]; /* 0 ativo, 1 preso no buraco, 2 subindo,
                            3 esperando renascer, 4 desligado */
int holes_open;
int last_input;         /* depuracao/smoke */
int fire_edges;

static unsigned int hi_score;
static unsigned char grid[ROWS * COLS];
static int exit_col, exit_row;
static int start_col, start_row;
static int facing;
static int frame_no;
static int rng_state;
static int hero_dig_timer;
static int hero_climb_dir;
static int no_rope_row;         /* linha da corda recem-largada */
static int guard_mode[NGUARD];  /* 0 normal, 1 escada, 2 corda */
static int guard_falling[NGUARD];
static int guard_dir[NGUARD];
static int guard_timer[NGUARD];
static int guard_carry[NGUARD];
static int guard_no_rope[NGUARD];
static int guard_target[NGUARD];
static int guard_target_row[NGUARD];
static int hole_col[MAXHOLE], hole_row[MAXHOLE];
int hole_timer[MAXHOLE]; /* exposto p/ smoke test */
static int hole_blink[MAXHOLE];
static int drawn_level;
static int skip_hud;

static const char *level_data[NLEVEL][ROWS] = {
    { /* fase 1 */
        "................................",
        "................................",
        "................................",
        "......$.........G.........HX....",
        ".#########################H####.",
        "..........................H.....",
        "........$...........H...G.H.....",
        ".###################H##########.",
        "....................H...........",
        "....G.......H...$...H...........",
        ".###########H##################.",
        "............H...................",
        "....P.$.....H...........$...G...",
        "@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@",
    },
    { /* fase 2 */
        "................................",
        "................................",
        "................................",
        "..X.......H.......G.....$.......",
        ".#########H####################.",
        "..........H.....................",
        "....$.H...H.............H.$.....",
        ".#####H#######--------##H######.",
        "......H.................H.......",
        "......H...$.............H..GH...",
        ".#####H#####################H##.",
        "......H.....................H...",
        "...P..H..$..........G.......H$..",
        "@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@",
    },
    { /* fase 3 */
        "................................",
        "................................",
        "................................",
        "..........$.........G......HX...",
        "..@@@@@@@@@@@@@@@@@@@@@@@@@H@@..",
        "...........................H....",
        "......G.........H....$...H.H....",
        ".#############@@H@@###F##H#####.",
        "................H........H......",
        ".....H...$......H.......HH..G...",
        ".####H##F###############H######.",
        ".....H..................H.......",
        "..P..H......$.......G...H....$..",
        "@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@",
    },
    { /* fase 4 */
        "................................",
        "................................",
        "................................",
        "......$.........$.....HX........",
        ".#####################H##.......",
        "......................H.........",
        "...........H..G.......H...$.....",
        ".........##H###################.",
        "...........H....................",
        "....H...$..H....G...H...........",
        ".###H###############H##.........",
        "....H...............H...........",
        "....H.G.......$.....H.....P...$.",
        "@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@",
    },
    { /* fase 5 */
        "................................",
        "................................",
        "................................",
        "..X...H...$................G....",
        ".#####H##########--------##H###.",
        "......H....................H....",
        ".....HH.....G.....H.$......H$...",
        ".####H############H############.",
        ".....H............H.............",
        "....$H..H.........H.....$.H.....",
        ".#######H####--------#####H####.",
        "........H.................H.....",
        "...P....H.......$.......G.H.....",
        "@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@",
    },
    { /* fase 6 */
        "................................",
        "................................",
        "................................",
        "...X....H.....$.......G.....H...",
        ".#######H###################H##.",
        "........H...................H...",
        "........H...H...$...H.....G.H...",
        ".###########H#######H##########.",
        "............H..@@...H...........",
        "....$.H.....H..@@...G....H......",
        ".#####H########@@########H#####.",
        "......H........@@........H......",
        "..P...H...$....@@.....$..H...G..",
        "@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@",
    },
    { /* fase 7 */
        "................................",
        "................................",
        "................................",
        "..H.........$...........G....X..",
        ".#H############################.",
        "..H.............................",
        "..H.....$.............G......H..",
        ".############################H#.",
        ".............................H..",
        "..H.........G.......$........H..",
        ".#H##########################H#.",
        "..H..........................H..",
        "..H..G..$.......P.......$....H..",
        "@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@",
    },
    { /* fase 8 */
        "................................",
        "................................",
        "................................",
        "..X...$.........G...........H...",
        ".###########################H##.",
        "............................H...",
        "........$......H............HG..",
        ".#####F########H###--------#H##.",
        "...............H............H...",
        ".....G...H.....H..$.........H...",
        ".########H##########F#######H##.",
        ".........H..................H...",
        "...P.....H....$........G....H.$.",
        "@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@",
    },
    { /* fase 9 */
        "................................",
        "................................",
        "................................",
        "............$...HX..G...........",
        "..........######H######.........",
        "................H...............",
        "...$.H..........H...G...H....$..",
        ".####H##################H######.",
        ".....H..................H.......",
        ".....H..$.....H.........H...G...",
        ".#############H################.",
        "..............H.................",
        "....P.....$...H.......G.....$...",
        "@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@",
    },
    { /* fase 10 */
        "................................",
        "................................",
        "................................",
        "..........$.........G......HX...",
        ".##########################H###.",
        "...........................H....",
        "......$.....H..G..H........H.$..",
        ".###########H#####H############.",
        "............H.....H.............",
        "....H...G...H.....H.H...$.......",
        ".###H###############H##########.",
        "....H...............H...........",
        "..$.H...P.......$...H.....G.....",
        "@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@",
    },
    { /* fase 11 */
        "................................",
        "................................",
        "................................",
        "..X..H....................$H....",
        ".####H###---------------###H###.",
        ".....H.....................H....",
        "....GH......$.......$.H....H....",
        ".#####################H########.",
        "......................H.........",
        "......$...H.......G...H.....$...",
        ".#########H####################.",
        "..........H.....................",
        "...P......H.....$.........G.....",
        "@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@",
    },
    { /* fase 12 */
        "................................",
        "................................",
        "................................",
        "........$...H...G...........HX..",
        ".###########H#####@@@@@@@###H##.",
        "............H...............H...",
        ".....$......H...H....G......H...",
        ".#######@@@@@@##H##############.",
        "................H...............",
        "......H...G.....H.......$.......",
        ".#####H###############@@@@@@###.",
        "......H.........................",
        "..P...H.....$.......G........$..",
        "@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@",
    },
    { /* fase 13 */
        "................................",
        "................................",
        "................................",
        "..X.....$.........G.....H.......",
        ".#######################H######.",
        "........................H.......",
        "..........$...H.........H.G.H...",
        ".######F######HF#######F####H##.",
        "..............H.............H...",
        ".....H..$.....H.....G.......$...",
        ".####H####F#######F#######F#H##.",
        ".....H......................H...",
        "...P.H........$.......G.....H...",
        "@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@",
    },
    { /* fase 14 */
        "................................",
        "................................",
        "................................",
        "..............$...H.....G....X..",
        "...........#######H############.",
        "..................H.............",
        "....$...H.......G.H.............",
        ".#######H############...........",
        "........H.......................",
        "......H.H...G.........$.H.......",
        "....##H#################H###....",
        "......H.................H.......",
        "..P...H.......$.....$...H....G..",
        "@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@",
    },
    { /* fase 15 */
        "................................",
        "................................",
        "................................",
        ".....$..H...............G..H.X..",
        ".#######H####---------#####H###.",
        "........H..................H....",
        ".....H..H.G.....H...$.....$H....",
        ".####H##########H##############.",
        ".....H..........H...............",
        "....$HH.........H......$.H......",
        ".#####H####---------#####H#####.",
        "......H..................H......",
        "...P..H........$.........H..G...",
        "@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@",
    },
    { /* fase 16 */
        "................................",
        "................................",
        "................................",
        "...X.....H....$.......H..G......",
        ".#####@@@H@#########F#H########.",
        ".........H............H.........",
        ".....$...H...H..$.....H.....$...",
        ".############H###--------###H##.",
        ".............H..............H...",
        ".....H..G....H....$........GH...",
        ".####H########F#############H##.",
        ".....H......................H...",
        "..P..H....$.........G.......H$..",
        "@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@",
    },
};


/* save-under: slots 0..3 guardas, 4 heroi (3 bytes/linha x 13;
 * a linha extra acima guarda o indicador de ouro do guarda) */
#define NSAVE 5
static unsigned char save_mem[NSAVE * 39];
static unsigned char save_bx[NSAVE], save_y[NSAVE], save_on[NSAVE];
static void copy_block(const unsigned char *src, unsigned char *dst,
                       int to_vram);

static void save_under(int slot, int x, int y)
{
    int bx = x >> 3;
    unsigned char *dst = save_mem + (slot << 5) + (slot << 2) +
                         (slot << 1) + slot;
    const unsigned char *src;
    if (bx < 0) bx = 0;
    if (bx > 29) bx = 29;
    if (y < 0) y = 0;
    if (y > 179) y = 179;
    save_bx[slot] = (unsigned char)bx;
    save_y[slot] = (unsigned char)y;
    save_on[slot] = 1;
    src = (const unsigned char *)(0x8000 + (y << 5) + bx);
    copy_block(src, dst, 0);
}

/* sprite 8x11 1bpp em assembly: desloca mascara e dados de
 * x&7 bits e compoe nos 2 bytes da VRAM (save-under cobre 3) */
static void blit_ps(int x, int y, const unsigned char *ps);
#asm
_blit_ps:
    push ix
    ld ix,0
    add ix,sp
    ld l,(ix+4)         ; ps
    ld h,(ix+5)
    ex de,hl            ; de = sprite (mascara,dados por linha)
    ld a,(ix+8)         ; x
    and 7
    ld (bp_shift),a
    ld l,(ix+6)         ; y
    ld h,0
    add hl,hl
    add hl,hl
    add hl,hl
    add hl,hl
    add hl,hl
    ld bc,$8000
    add hl,bc
    ld a,(ix+8)
    srl a
    srl a
    srl a
    ld c,a
    ld b,0
    add hl,bc
    ld (bp_dest),hl
    pop ix
    ld b,11
bp_row:
    push bc
    ld a,(de)
    inc de
    ld h,a
    ld l,0              ; hl = mascara deslocavel
    ld a,(de)
    inc de
    push de
    ld d,a
    ld e,0              ; de = dados deslocaveis
    ld a,(bp_shift)
    or a
    jr z,bp_shifted
    ld b,a
bp_sh:
    srl h
    rr l
    srl d
    rr e
    djnz bp_sh
bp_shifted:
    ld a,h
    ld (bp_m1),a
    ld a,l
    ld (bp_m2),a
    ld a,d
    ld (bp_d1),a
    ld a,e
    ld (bp_d2),a
    pop de
    ld hl,(bp_dest)
    ld a,(bp_m1)
    cpl
    and (hl)
    ld c,a
    ld a,(bp_d1)
    or c
    ld (hl),a
    inc hl
    ld a,(bp_m2)
    cpl
    and (hl)
    ld c,a
    ld a,(bp_d2)
    or c
    ld (hl),a
    ld hl,(bp_dest)
    ld bc,32
    add hl,bc
    ld (bp_dest),hl
    pop bc
    djnz bp_row
    ret
bp_dest: dw 0
bp_shift: db 0
bp_m1: db 0
bp_m2: db 0
bp_d1: db 0
bp_d2: db 0
#endasm

/* copia 13 linhas x 3 bytes da VRAM (passo 32) p/ buffer e volta */
static void copy_block(const unsigned char *src, unsigned char *dst,
                       int to_vram);
#asm
_copy_block:
    push ix
    ld ix,0
    add ix,sp
    ld a,(ix+4)         ; to_vram
    or a
    jr nz,cb_to_vram
    ld l,(ix+8)         ; src (VRAM)
    ld h,(ix+9)
    ld e,(ix+6)         ; dst (buffer)
    ld d,(ix+7)
    pop ix
    ld b,13
cb_row1:
    push bc
    ldi
    ldi
    ldi
    ld bc,29
    add hl,bc
    pop bc
    djnz cb_row1
    ret
cb_to_vram:
    ld l,(ix+8)         ; src (buffer) -> hl
    ld h,(ix+9)
    ld e,(ix+6)         ; dst (VRAM) -> de
    ld d,(ix+7)
    pop ix
    ld b,13
cb_row2:
    push bc
    ldi
    ldi
    ldi
    ex de,hl
    ld bc,29
    add hl,bc
    ex de,hl
    pop bc
    djnz cb_row2
    ret
#endasm

static void restore_under(int slot)
{
    unsigned char *dst;
    const unsigned char *src = save_mem + (slot << 5) +
                               (slot << 2) + (slot << 1) + slot;
    if (!save_on[slot])
        return;
    save_on[slot] = 0;
    dst = (unsigned char *)(0x8000 + (save_y[slot] << 5) +
                            save_bx[slot]);
    copy_block(src, dst, 1);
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

/* ---------------- grade ---------------- */
static int tile_at(int c, int r)
{
    if (c < 0)
        return T_SOLID;
    if (c >= COLS)
        return T_SOLID;
    if (r < 0)
        return T_EMPTY;
    if (r >= ROWS)
        return T_SOLID;
    return grid[((r) << 5) + (c)];
}

static int body_solid(int c, int r)
{
    int t = tile_at(c, r);
    if (t == T_BRICK)
        return 1;
    if (t == T_SOLID)
        return 1;
    return 0;
}

/* apoio para quem esta alinhado na celula (c,r) */
static int support_at(int c, int r)
{
    int t = tile_at(c, r);
    int below;
    if (t == T_LADDER)
        return 1;
    if (t == T_ROPE)
        return 1;
    if (t == T_HOLE)
        return 1;               /* preso dentro do buraco */
    below = tile_at(c, r + 1);
    if (below == T_BRICK)
        return 1;
    if (below == T_SOLID)
        return 1;
    if (below == T_LADDER)
        return 1;
    return 0;
}

static const unsigned char row_tab[192] = {
    0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
    0,0,0,0,0,0,1,1,1,1,1,1,1,1,1,1,
    1,1,2,2,2,2,2,2,2,2,2,2,2,2,3,3,
    3,3,3,3,3,3,3,3,3,3,4,4,4,4,4,4,
    4,4,4,4,4,4,5,5,5,5,5,5,5,5,5,5,
    5,5,6,6,6,6,6,6,6,6,6,6,6,6,7,7,
    7,7,7,7,7,7,7,7,7,7,8,8,8,8,8,8,
    8,8,8,8,8,8,9,9,9,9,9,9,9,9,9,9,
    9,9,10,10,10,10,10,10,10,10,10,10,10,10,11,11,
    11,11,11,11,11,11,11,11,11,11,12,12,12,12,12,12,
    12,12,12,12,12,12,13,13,13,13,13,13,13,13,13,13,
    13,13,13,13,13,13,13,13,13,13,13,13,13,13,13,13,
};
static const char aligned_tab[192] = {
    -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,
    -1,0,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,1,-1,-1,
    -1,-1,-1,-1,-1,-1,-1,-1,-1,2,-1,-1,-1,-1,-1,-1,
    -1,-1,-1,-1,-1,3,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,
    -1,4,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,5,-1,-1,
    -1,-1,-1,-1,-1,-1,-1,-1,-1,6,-1,-1,-1,-1,-1,-1,
    -1,-1,-1,-1,-1,7,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,
    -1,8,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,9,-1,-1,
    -1,-1,-1,-1,-1,-1,-1,-1,-1,10,-1,-1,-1,-1,-1,-1,
    -1,-1,-1,-1,-1,11,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,
    -1,12,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,13,-1,-1,
    -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,
};

#define center_col(x) (((x) + 4) >> 3)
#define row_of(y) (row_tab[y])
#define aligned_row(y) (aligned_tab[y])
#define row_y(r) (OY + 1 + ((r) << 3) + ((r) << 2))

/* ---------------- desenho de blocos ---------------- */
/* padroes de bloco 8x12 em bytes RG6 (1 byte/linha): desenho
 * direto na VRAM, cena inteira num instante na troca de fase.
 * Sem cor, o padrao separa: tijolo oco, solido xadrez, escada
 * de trilhos, corda com no, ouro solido, buraco estreito. */
static const unsigned char tile_pat[8 * 12] = {
    /* vazio: preto */
      0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,
    /* tijolo: oco, argamassa e junta desencontrada */
      0xFF,0x89,0x89,0x89,0x89,0xFF,0x81,0x81,0x81,0x81,0x81,0xFF,
    /* solido: xadrez denso com moldura (nao cava) */
      0xFF,0xDB,0xBD,0xDB,0xBD,0xDB,0xBD,0xDB,0xBD,0xDB,0xBD,0xFF,
    /* escada: trilhos e degraus */
      0x42,0x42,0x7E,0x42,0x42,0x7E,0x42,0x42,0x7E,0x42,0x42,0x7E,
    /* corda: linha com no no meio */
      0x00,0xFF,0xFF,0x18,0x18,0x00,0x00,0x00,0x00,0x00,0x00,0x00,
    /* ouro: barra solida com brilho */
      0x00,0x10,0x38,0x10,0x00,0x00,0x18,0x3C,0x7E,0xFF,0xFF,0x7E,
    /* buraco cavado: bordas estreitas e fundo */
      0xC3,0xC3,0xC3,0xC3,0xC3,0xC3,0xC3,0xC3,0xC3,0xC3,0xC3,0xFF,
    /* tijolo falso: identico ao tijolo (e o truque dele) */
      0xFF,0x89,0x89,0x89,0x89,0xFF,0x81,0x81,0x81,0x81,0x81,0xFF
};

static const int tile_off[ROWS] = {
    512, 896, 1280, 1664, 2048, 2432, 2816, 3200,
    3584, 3968, 4352, 4736, 5120, 5504
};
static void draw_tile(int c, int r)
{
    int x = c << 3;
    int y = OY;
    int t = tile_at(c, r);
    const unsigned char *pat = tile_pat + (t << 3) + (t << 2);
    unsigned char *dst =
        (unsigned char *)(0x8000 + tile_off[r] + c);
    int i;
    for (i = 0; i < TH; i++, dst += 32, pat++)
        dst[0] = pat[0];
    if (r == 0 && c == exit_col) {     /* porta de saida no topo */
        rect_fast(x + 1, y + 1, 6, 1, COL_WHITE);
        rect_fast(x + 1, y + 1, 1, TH - 1, COL_WHITE);
        rect_fast(x + 6, y + 1, 1, TH - 1, COL_WHITE);
        if (exit_revealed)
            rect_fast(x + 3, y + 4, 2, 3, COL_WHITE);
    }
}

static int hud_score, hud_lives, hud_level, hud_gold;

static void draw_hud(int force)
{
    int i;
    if (force) {
        rect_fast(0, 0, 256, HUD_H, COL_BLACK);
        rect_fast(0, HUD_H - 1, 256, 1, COL_WHITE);
        draw_text(4, 2, "PONTOS", COL_WHITE, 1);
        draw_text(4, 9, "FASE", COL_WHITE, 1);
        draw_text(110, 2, "VIDAS", COL_WHITE, 1);
        draw_text(110, 9, "OURO", COL_WHITE, 1);
        draw_text(208, 2, "LODE RG6", COL_WHITE, 1);
        draw_text(224, 9, "PL48", COL_WHITE, 1);
        hud_score = hud_lives = hud_level = hud_gold = -1;
    }
    if ((int)score != hud_score) {
        hud_score = (int)score;
        rect_fast(36, 2, 20, 5, COL_BLACK);
        draw_num(36, 2, score, 5, COL_WHITE);
        mirror_score();
    }
    if (level_no != hud_level) {
        hud_level = level_no;
        rect_fast(28, 9, 36, 5, COL_BLACK);
        draw_num(28, 9, level_no, 2, COL_WHITE);
        draw_text(40, 9, "DE 16", COL_WHITE, 1);
    }
    if (lives != hud_lives) {
        hud_lives = lives;
        rect_fast(142, 1, 60, 6, COL_BLACK);
        for (i = 0; i < lives; i++) {
            if (i < 9) {
                rect_fast(142 + i * 6, 2, 4, 2, COL_WHITE);
                rect_fast(143 + i * 6, 5, 2, 2, COL_WHITE);
            }
        }
    }
    if (gold_left != hud_gold) {
        hud_gold = gold_left;
        rect_fast(142, 9, 40, 5, COL_BLACK);
        draw_num(142, 9, gold_left, 2, COL_WHITE);
        draw_text(154, 9, "RESTA", COL_WHITE, 1);
    }
}

/* cena inteira: so na troca de fase / renascimento */
static void draw_scene(void)
{
    int c, r;
    if (!skip_hud)
        draw_hud(1);
    for (r = 0; r < ROWS; r++)
        for (c = 0; c < COLS; c++)
            draw_tile(c, r);
    rect_fast(0, OY + ROWS * TH, 256, 192 - OY - ROWS * TH,
              COL_BLACK);
    rect_fast(0, OY + ROWS * TH, 256, 1, COL_WHITE);
}

static void erase_entities(void)
{
    int slot;
    for (slot = NSAVE - 1; slot >= 0; slot--)
        restore_under(slot);
}

static void draw_entities(void)
{
    int i;
    for (i = 0; i < NGUARD; i++) {
        if (guard_state[i] == 4)
            continue;
        if (guard_state[i] == 3)
            continue;
        save_under(i, guard_x[i] - 1, guard_y[i] - 2);
        if (guard_mode[i] == 1) {
            if ((frame_no >> 3) & 1)
                blit_ps(guard_x[i], guard_y[i], spr_guard1_m);
            else
                blit_ps(guard_x[i], guard_y[i], spr_guard1);
        } else if ((frame_no >> 2) & 1) {
            if (guard_dir[i] < 0)
                blit_ps(guard_x[i], guard_y[i], spr_guard1_m);
            else
                blit_ps(guard_x[i], guard_y[i], spr_guard1);
        } else {
            if (guard_dir[i] < 0)
                blit_ps(guard_x[i], guard_y[i], spr_guard2_m);
            else
                blit_ps(guard_x[i], guard_y[i], spr_guard2);
        }
        if (guard_carry[i])
            rect_fast(guard_x[i] + 2, guard_y[i] - 2, 4, 2,
                      COL_WHITE);
    }
    save_under(4, hero_x - 1, hero_y);
    if (hero_state == 1) {
        if ((frame_no >> 3) & 1)
            blit_ps(hero_x, hero_y, spr_hero_climb_m);
        else
            blit_ps(hero_x, hero_y, spr_hero_climb);
    } else if (hero_falling) {
        if (facing < 0)
            blit_ps(hero_x, hero_y, spr_hero1_m);
        else
            blit_ps(hero_x, hero_y, spr_hero1);
    } else if ((frame_no >> 2) & 1) {
        if (facing < 0)
            blit_ps(hero_x, hero_y, spr_hero1_m);
        else
            blit_ps(hero_x, hero_y, spr_hero1);
    } else {
        if (facing < 0)
            blit_ps(hero_x, hero_y, spr_hero2_m);
        else
            blit_ps(hero_x, hero_y, spr_hero2);
    }
}

/* ---------------- fase ---------------- */
static void setup_level(void)
{
    int c, r, gi;
    const char *row;
    gi = 0;
    gold_total = 0;
    exit_revealed = 0;
    holes_open = 0;
    for (r = 0; r < ROWS; r++) {
        row = level_data[level_no - 1][r];
        for (c = 0; c < COLS; c++) {
            char ch = row[c];
            grid[((r) << 5) + (c)] = T_EMPTY;
            if (ch == '#')
                grid[((r) << 5) + (c)] = T_BRICK;
            else if (ch == '@')
                grid[((r) << 5) + (c)] = T_SOLID;
            else if (ch == 'H')
                grid[((r) << 5) + (c)] = T_LADDER;
            else if (ch == '-')
                grid[((r) << 5) + (c)] = T_ROPE;
            else if (ch == 'F')
                grid[((r) << 5) + (c)] = T_FALSE;
            else if (ch == '$') {
                grid[((r) << 5) + (c)] = T_GOLD;
                gold_total++;
            } else if (ch == 'P') {
                start_col = c;
                start_row = r;
            } else if (ch == 'X') {
                exit_col = c;
                exit_row = r;
            } else if (ch == 'G') {
                if (gi < NGUARD) {
                    guard_x[gi] = c * TW;
                    guard_y[gi] = row_y(r);
                    guard_state[gi] = 0;
                    guard_mode[gi] = 0;
                    guard_falling[gi] = 0;
                    guard_dir[gi] = -1;
                    guard_timer[gi] = 0;
                    guard_carry[gi] = 0;
                    guard_no_rope[gi] = -1;
                    guard_target[gi] = -2;
                    guard_target_row[gi] = -1;
                    gi++;
                }
            }
        }
    }
    for (; gi < NGUARD; gi++)
        guard_state[gi] = 4;
    gold_left = gold_total;
    hero_x = start_col * TW;
    hero_y = row_y(start_row);
    hero_state = 0;
    hero_falling = 0;
    hero_dig_timer = 0;
    no_rope_row = -1;
    facing = 1;
    drawn_level = level_no;
    for (c = 0; c < NSAVE; c++)
        save_on[c] = 0;
    draw_scene();
}

static void reveal_exit(void)
{
    int r;
    exit_revealed = 1;
    for (r = exit_row; r >= 0; r--) {
        if (grid[((r) << 5) + (exit_col)] == T_EMPTY) {
            grid[((r) << 5) + (exit_col)] = T_LADDER;
            draw_tile(exit_col, r);
        }
    }
    draw_tile(exit_col, 0);
    sfx_start(5);
}

/* ---------------- fisica compartilhada ---------------- */
/* move na horizontal com colisao; devolve o novo x */
static int move_x(int x, int y, int dir, int speed)
{
    int nx = x + dir * speed;
    int edge, ec, r1, r2;
    if (nx < 0)
        nx = 0;
    if (nx > 248)
        nx = 248;
    if (dir > 0)
        edge = nx + 7;
    else
        edge = nx;
    ec = edge >> 3;
    r1 = row_tab[y - 5];
    r2 = row_tab[y + 4];
    if (body_solid(ec, r1) || body_solid(ec, r2)) {
        if (dir > 0)
            nx = ec * TW - TW;
        else
            nx = (ec + 1) * TW;
        if (nx < 0)
            nx = 0;
        if (nx > 248)
            nx = 248;
    }
    return nx;
}

/* cai speed pixels; devolve 1 se pousou alinhado com apoio/corda */
static int fall_step(int x, int *py, int speed, int skip_rope_row)
{
    int i, r, c;
    for (i = 0; i < speed; i++) {
        *py += 1;
        r = aligned_row(*py);
        if (r >= 0) {
            c = center_col(x);
            if (tile_at(c, r) == T_ROPE) {
                if (r != skip_rope_row)
                    return 2;           /* agarrou a corda */
            }
            if (support_at(c, r))
                return 1;
        }
        if (*py > row_y(ROWS - 1)) {
            *py = row_y(ROWS - 1);
            return 1;
        }
    }
    return 0;
}

static int in_hole(int x, int y)
{
    int r = aligned_row(y);
    if (r < 0)
        return 0;
    if (tile_at(center_col(x), r) == T_HOLE)
        return 1;
    return 0;
}

/* ---------------- buracos ---------------- */
static void dig_hole(int c, int r)
{
    int i;
    for (i = 0; i < MAXHOLE; i++) {
        if (hole_timer[i] <= 0) {
            hole_col[i] = c;
            hole_row[i] = r;
            hole_timer[i] = 170;        /* ~5,7 s aberto */
            hole_blink[i] = 0;
            grid[((r) << 5) + (c)] = T_HOLE;
            draw_tile(c, r);
            holes_open++;
            digs_count++;
            hero_dig_timer = 5;
            sfx_start(1);
            return;
        }
    }
}

/* devolve 1 se o heroi morreu esmagado */
static int update_holes(void)
{
    int i, j, died;
    died = 0;
    for (i = 0; i < MAXHOLE; i++) {
        if (hole_timer[i] <= 0)
            continue;
        hole_timer[i]--;
        if (hole_timer[i] == 0) {
            int c = hole_col[i];
            int r = hole_row[i];
            grid[((r) << 5) + (c)] = T_BRICK;
            draw_tile(c, r);
            holes_open--;
            if (aligned_row(hero_y) == r) {
                if (center_col(hero_x) == c)
                    died = 1;
            }
            for (j = 0; j < NGUARD; j++) {
                if (guard_state[j] == 1 || guard_state[j] == 2) {
                    if (aligned_row(guard_y[j]) == r) {
                        if (center_col(guard_x[j]) == c) {
                            guard_state[j] = 3;
                            guard_timer[j] = 70;
                            guard_mode[j] = 0;
                            guards_dead_count++;
                            add_score(150);
                            if (guard_carry[j]) {
                                guard_carry[j] = 0;
                                /* ouro reaparece num piso livre */
                                {
                                    int cc, rr, done;
                                    done = 0;
                                    for (rr = 3; rr < ROWS && !done;
                                         rr++)
                                        for (cc = 0; cc < COLS &&
                                             !done; cc++)
                                            if (grid[((rr) << 5) + (cc)] ==
                                                T_EMPTY) {
                                                if (support_at(cc,
                                                               rr)) {
                                                    grid[((rr) << 5) + (cc)] =
                                                        T_GOLD;
                                                    draw_tile(cc,
                                                              rr);
                                                    done = 1;
                                                }
                                            }
                                }
                            }
                        }
                    }
                }
            }
        } else if (hole_timer[i] < 45) {
            int phase = (hole_timer[i] >> 3) & 1;
            if (phase != hole_blink[i]) {
                hole_blink[i] = phase;
                if (phase) {
                    int c = hole_col[i];
                    int r = hole_row[i];
                    rect_fast(c * TW + 2, OY + r * TH + 4, 4, 4,
                              COL_WHITE);
                } else {
                    draw_tile(hole_col[i], hole_row[i]);
                }
            }
        }
    }
    return died;
}

/* ---------------- ouro ---------------- */
static void collect_gold_hero(void)
{
    int c = center_col(hero_x);
    int r = row_of(hero_y);
    if (r < 0 || r >= ROWS)
        return;
    if (grid[((r) << 5) + (c)] == T_GOLD) {
        grid[((r) << 5) + (c)] = T_EMPTY;
        draw_tile(c, r);
        gold_left--;
        add_score(100);
        sfx_start(2);
    }
}

static void guard_gold(int i)
{
    int c = center_col(guard_x[i]);
    int r = row_of(guard_y[i]);
    if (r < 0 || r >= ROWS)
        return;
    if (guard_carry[i])
        return;
    if (grid[((r) << 5) + (c)] == T_GOLD) {
        grid[((r) << 5) + (c)] = T_EMPTY;
        draw_tile(c, r);
        guard_carry[i] = 1;
    }
}

static void guard_drop_gold(int i)
{
    int c, r;
    if (!guard_carry[i])
        return;
    c = center_col(guard_x[i]);
    r = aligned_row(guard_y[i]) - 1;
    if (r >= 0) {
        if (grid[((r) << 5) + (c)] == T_EMPTY) {
            grid[((r) << 5) + (c)] = T_GOLD;
            draw_tile(c, r);
            guard_carry[i] = 0;
        }
    }
}

/* ---------------- heroi ----------------
 * devolve: 0 normal, 1 morreu, 2 venceu a fase */
static int update_hero(int input, int fire_edge)
{
    int c = center_col(hero_x);
    int r = aligned_row(hero_y);
    int dir = 0;

    if (input & MOVE_LEFT) {
        dir = -1;
        facing = -1;
    }
    if (input & MOVE_RIGHT) {
        dir = 1;
        facing = 1;
    }
    if (hero_dig_timer > 0) {
        hero_dig_timer--;
        collect_gold_hero();
        return 0;
    }

    /* saindo do buraco na diagonal */
    if (hero_state == 3) {
        hero_x += hero_climb_dir * 2;
        hero_y -= 2;
        if (aligned_row(hero_y) >= 0) {
            if ((hero_x & 7) == 0) {
                hero_state = 0;
                if (tile_at(center_col(hero_x),
                            aligned_row(hero_y)) == T_ROPE)
                    hero_state = 2;
            }
        }
        collect_gold_hero();
        return 0;
    }

    /* caindo */
    if (hero_falling) {
        int landed;
        if (dir != 0)
            hero_x = move_x(hero_x, hero_y, dir, 1);
        landed = fall_step(hero_x, &hero_y, 3, no_rope_row);
        if (landed == 2) {
            hero_falling = 0;
            hero_state = 2;
            no_rope_row = -1;
        } else if (landed == 1) {
            hero_falling = 0;
            hero_state = 0;
            no_rope_row = -1;
            if (tile_at(center_col(hero_x),
                        aligned_row(hero_y)) == T_LADDER)
                hero_state = 1;
        }
        collect_gold_hero();
        return 0;
    }

    /* na escada */
    if (hero_state == 1) {
        if (input & MOVE_UP) {
            if (hero_y > row_y(0))
                hero_y -= 2;
        } else if (input & MOVE_DOWN) {
            int rr = aligned_row(hero_y);
            int can = 1;
            if (rr >= 0) {
                if (tile_at(c, rr + 1) != T_LADDER) {
                    if (support_at(c, rr))
                        can = 0;
                }
            }
            if (can)
                hero_y += 2;
            else
                hero_state = 0;
        } else if (dir != 0) {
            if (r >= 0) {
                int nc = c + dir;
                if (!body_solid(nc, r)) {
                    hero_x = move_x(hero_x, hero_y, dir, 2);
                    if (center_col(hero_x) != c) {
                        if (tile_at(center_col(hero_x), r) ==
                            T_ROPE)
                            hero_state = 2;
                        else if (support_at(center_col(hero_x),
                                            r))
                            hero_state = 0;
                        else {
                            hero_state = 0;
                            hero_falling = 1;
                        }
                    }
                }
            }
        }
        r = aligned_row(hero_y);
        if (r >= 0) {
            if (tile_at(c, r) != T_LADDER) {
                if (tile_at(c, r + 1) != T_LADDER) {
                    if (support_at(c, r))
                        hero_state = 0;
                    else {
                        hero_state = 0;
                        hero_falling = 1;
                    }
                }
            }
        }
        collect_gold_hero();
        if (exit_revealed) {
            if (r == 0 && c == exit_col)
                return 2;
        }
        return 0;
    }

    /* na corda */
    if (hero_state == 2) {
        if (input & MOVE_DOWN) {
            no_rope_row = r;
            hero_state = 0;
            hero_falling = 1;
            hero_y += 2;
            return 0;
        }
        if (input & MOVE_UP) {
            if (tile_at(c, r) == T_LADDER) {
                hero_state = 1;
                hero_x = c * TW;
                return 0;
            }
        }
        if (dir != 0) {
            hero_x = move_x(hero_x, hero_y, dir, 2);
            c = center_col(hero_x);
            if (tile_at(c, r) == T_LADDER) {
                /* corda cruza escada: continua pendurado */
            } else if (tile_at(c, r) != T_ROPE) {
                if (support_at(c, r))
                    hero_state = 0;
                else {
                    hero_state = 0;
                    hero_falling = 1;
                }
            }
        }
        collect_gold_hero();
        return 0;
    }

    /* no chao (alinhado) */
    if (r < 0) {
        hero_falling = 1;
        return 0;
    }
    /* apoio: piso, escada, corda ou cabeca de guarda preso */
    {
        int sup = support_at(c, r);
        int i;
        if (!sup) {
            for (i = 0; i < NGUARD; i++) {
                if (guard_state[i] == 1) {
                    if (center_col(guard_x[i]) == c) {
                        if (aligned_row(guard_y[i]) == r + 1)
                            sup = 1;
                    }
                }
            }
        }
        if (!sup) {
            hero_falling = 1;
            return 0;
        }
    }
    if (tile_at(c, r) == T_ROPE) {
        hero_state = 2;
        return 0;
    }

    /* cavar */
    if (fire_edge) {
        int d = facing;
        if (input & MOVE_LEFT)
            d = -1;
        if (input & MOVE_RIGHT)
            d = 1;
        if (tile_at(c + d, r + 1) == T_BRICK) {
            if (tile_at(c + d, r) == T_EMPTY) {
                dig_hole(c + d, r + 1);
                collect_gold_hero();
                return 0;
            }
        }
    }

    /* entrar na escada */
    if (input & MOVE_UP) {
        if (tile_at(c, r) == T_LADDER) {
            hero_state = 1;
            hero_x = c * TW;
            hero_y -= 2;
            collect_gold_hero();
            return 0;
        }
    }
    if (input & MOVE_DOWN) {
        if (tile_at(c, r + 1) == T_LADDER) {
            if (tile_at(c, r) != T_LADDER) {
                hero_state = 1;
                hero_x = c * TW;
                hero_y += 2;
                collect_gold_hero();
                return 0;
            }
        }
        if (tile_at(c, r) == T_LADDER) {
            if (!body_solid(c, r + 1)) {
                hero_state = 1;
                hero_x = c * TW;
                hero_y += 2;
                collect_gold_hero();
                return 0;
            }
        }
    }

    /* sair do buraco / andar */
    if (dir != 0) {
        if (in_hole(hero_x, hero_y)) {
            int nc = c + dir;
            if (body_solid(nc, r)) {
                if (!body_solid(nc, r - 1)) {
                    hero_state = 3;
                    hero_climb_dir = dir;
                    collect_gold_hero();
                    return 0;
                }
            }
        }
        hero_x = move_x(hero_x, hero_y, dir, 2);
    }
    collect_gold_hero();
    if (exit_revealed) {
        if (r == 0 && center_col(hero_x) == exit_col)
            return 2;
    }
    return 0;
}

/* ---------------- guardas ---------------- */
static int guard_speed_extra(void)
{
    int base = level_no + (cycle_no - 1) * 6;
    if (base >= 13)
        return (frame_no & 1) == 0;
    if (base >= 9)
        return (frame_no & 3) == 0;
    if (base >= 5)
        return (frame_no & 7) == 0;
    return 0;
}

/* coluna da escada mais perto que sobe a partir da linha r */
static int find_ladder_up(int gc, int r)
{
    int d, c;
    unsigned char *rowp = grid + (r << 5);
    for (d = 0; d < COLS; d++) {
        c = gc + d;
        if (c < COLS) {
            if (rowp[c] == T_LADDER)
                return c;
        }
        c = gc - d;
        if (c >= 0) {
            if (rowp[c] == T_LADDER)
                return c;
        }
    }
    return -1;
}

static int find_ladder_down(int gc, int r)
{
    int d, c;
    unsigned char *rowp = grid + (r << 5);
    unsigned char *below = grid + ((r + 1) << 5);
    for (d = 0; d < COLS; d++) {
        c = gc + d;
        if (c < COLS) {
            if (below[c] == T_LADDER)
                return c;
        }
        c = gc - d;
        if (c >= 0) {
            if (below[c] == T_LADDER)
                return c;
        }
    }
    return -1;
}

static void update_guard(int i)
{
    int gc, gr, hc, hr, steps, s;
    if (guard_state[i] == 4)
        return;
    if (guard_state[i] == 3) {          /* esperando renascer */
        guard_timer[i]--;
        if (guard_timer[i] <= 0) {
            int tries;
            for (tries = 0; tries < 32; tries++) {
                int c = rnd(COLS);
                if (tile_at(c, 1) == T_EMPTY) {
                    guard_x[i] = c * TW;
                    guard_y[i] = row_y(1);
                    guard_state[i] = 0;
                    guard_mode[i] = 0;
                    guard_falling[i] = 1;
                    guard_carry[i] = 0;
                    return;
                }
            }
            guard_timer[i] = 30;
        }
        return;
    }
    if (guard_state[i] == 1) {          /* preso no buraco */
        guard_timer[i]--;
        if (guard_timer[i] <= 0)
            guard_state[i] = 2;
        return;
    }
    if (guard_state[i] == 2) {          /* subindo do buraco */
        guard_y[i] -= 1;
        if (aligned_row(guard_y[i]) >= 0) {
            if (tile_at(center_col(guard_x[i]),
                        aligned_row(guard_y[i])) != T_HOLE) {
                guard_state[i] = 0;
                guard_mode[i] = 0;
                if (!support_at(center_col(guard_x[i]),
                                aligned_row(guard_y[i])))
                    guard_falling[i] = 1;
            }
        }
        return;
    }

    hc = center_col(hero_x);
    hr = row_of(hero_y);
    steps = 1;
    if (guard_speed_extra())
        steps = 2;

    for (s = 0; s < steps; s++) {
        gc = center_col(guard_x[i]);
        gr = aligned_row(guard_y[i]);

        if (guard_falling[i]) {
            int landed = fall_step(guard_x[i], &guard_y[i], 3,
                                   guard_no_rope[i]);
            if (landed == 2) {
                guard_falling[i] = 0;
                guard_mode[i] = 2;
                guard_no_rope[i] = -1;
            } else if (landed == 1) {
                guard_falling[i] = 0;
                guard_mode[i] = 0;
                guard_no_rope[i] = -1;
                if (in_hole(guard_x[i], guard_y[i])) {
                    guard_state[i] = 1;
                    guard_timer[i] = 95;   /* ~3,2 s preso */
                    guards_trapped_count++;
                    add_score(50);
                    guard_drop_gold(i);
                    sfx_start(3);
                    return;
                }
                if (tile_at(center_col(guard_x[i]),
                            aligned_row(guard_y[i])) == T_LADDER)
                    guard_mode[i] = 1;
            }
            guard_gold(i);
            continue;
        }

        if (guard_mode[i] == 1) {       /* na escada */
            int grow = row_of(guard_y[i]);
            if (gr >= 0) {
                if (grow == hr) {
                    int d = 0;
                    if (hc > gc)
                        d = 1;
                    if (hc < gc)
                        d = -1;
                    if (d != 0) {
                        if (!body_solid(gc + d, gr)) {
                            guard_dir[i] = d;
                            guard_x[i] = move_x(guard_x[i],
                                                guard_y[i], d, 1);
                            if (center_col(guard_x[i]) != gc) {
                                if (tile_at(center_col(
                                                guard_x[i]),
                                            gr) == T_ROPE)
                                    guard_mode[i] = 2;
                                else if (support_at(
                                             center_col(
                                                 guard_x[i]), gr))
                                    guard_mode[i] = 0;
                                else {
                                    guard_mode[i] = 0;
                                    guard_falling[i] = 1;
                                }
                            }
                            guard_gold(i);
                            continue;
                        }
                    }
                }
            }
            if (hr < grow) {
                if (guard_y[i] > row_y(0))
                    guard_y[i] -= 1;
            } else if (hr > grow) {
                int can = 1;
                if (gr >= 0) {
                    if (tile_at(gc, gr + 1) != T_LADDER) {
                        if (support_at(gc, gr))
                            can = 0;
                    }
                }
                if (can)
                    guard_y[i] += 1;
                else
                    guard_mode[i] = 0;
            } else {
                /* mesma linha mas nao saiu: segue subindo/descendo
                 * no sentido do heroi na horizontal nao se aplica */
                guard_mode[i] = 0;
            }
            gr = aligned_row(guard_y[i]);
            if (gr >= 0) {
                if (tile_at(gc, gr) != T_LADDER) {
                    if (tile_at(gc, gr + 1) != T_LADDER) {
                        if (support_at(gc, gr))
                            guard_mode[i] = 0;
                        else {
                            guard_mode[i] = 0;
                            guard_falling[i] = 1;
                        }
                    }
                }
            }
            guard_gold(i);
            continue;
        }

        if (guard_mode[i] == 2) {       /* na corda */
            int d = 0;
            if (hc > gc)
                d = 1;
            if (hc < gc)
                d = -1;
            if (hr > gr) {
                if (hc == gc) {
                    guard_no_rope[i] = gr;
                    guard_mode[i] = 0;
                    guard_falling[i] = 1;
                    guard_y[i] += 2;
                    continue;
                }
            }
            if (d != 0) {
                guard_dir[i] = d;
                guard_x[i] = move_x(guard_x[i], guard_y[i], d, 1);
                gc = center_col(guard_x[i]);
                if (tile_at(gc, gr) != T_ROPE) {
                    if (tile_at(gc, gr) != T_LADDER) {
                        if (support_at(gc, gr))
                            guard_mode[i] = 0;
                        else {
                            guard_mode[i] = 0;
                            guard_falling[i] = 1;
                        }
                    }
                }
            }
            guard_gold(i);
            continue;
        }

        /* no chao */
        if (gr < 0) {
            guard_falling[i] = 1;
            continue;
        }
        if (!support_at(gc, gr)) {
            guard_falling[i] = 1;
            continue;
        }
        if (tile_at(gc, gr) == T_ROPE) {
            guard_mode[i] = 2;
            continue;
        }
        {
            int target = -1;
            int d = 0;
            if (guard_target_row[i] != gr) {
                guard_target[i] = -2;
                guard_target_row[i] = gr;
            }
            if (((frame_no + i) & 7) == 0)
                guard_target[i] = -2;
            if (hr < gr) {
                if (guard_target[i] == -2)
                    guard_target[i] = find_ladder_up(gc, gr);
                target = guard_target[i];
                if (target >= 0) {
                    if (gc == target) {
                        guard_mode[i] = 1;
                        guard_x[i] = gc * TW;
                        guard_y[i] -= 1;
                        guard_gold(i);
                        continue;
                    }
                }
            } else if (hr > gr) {
                if (guard_target[i] == -2)
                    guard_target[i] = find_ladder_down(gc, gr);
                target = guard_target[i];
                if (target >= 0) {
                    if (gc == target) {
                        guard_mode[i] = 1;
                        guard_x[i] = gc * TW;
                        guard_y[i] += 1;
                        guard_gold(i);
                        continue;
                    }
                }
            }
            if (target >= 0) {
                if (target * TW > guard_x[i])
                    d = 1;
                if (target * TW < guard_x[i])
                    d = -1;
            } else {
                if (hero_x > guard_x[i])
                    d = 1;
                if (hero_x < guard_x[i])
                    d = -1;
            }
            if (d != 0) {
                int oldx = guard_x[i];
                guard_dir[i] = d;
                guard_x[i] = move_x(guard_x[i], guard_y[i], d, 1);
                if (guard_x[i] == oldx) {
                    /* parede: tenta o outro lado (sai do beco) */
                    guard_dir[i] = -d;
                    guard_x[i] = move_x(guard_x[i], guard_y[i],
                                        -d, 1);
                }
            }
        }
        guard_gold(i);
    }
}

static int hero_touched(void)
{
    int i;
    for (i = 0; i < NGUARD; i++) {
        if (guard_state[i] != 0)
            continue;
        if (hero_x + 6 <= guard_x[i] + 1)
            continue;
        if (guard_x[i] + 6 <= hero_x + 1)
            continue;
        if (hero_y + 10 <= guard_y[i] + 1)
            continue;
        if (guard_y[i] + 10 <= hero_y + 1)
            continue;
        return 1;
    }
    return 0;
}

/* ---------------- partida ---------------- */
static void death_animation(void)
{
    int i;
    sfx_start(4);
    for (i = 0; i < 40; i++) {
        erase_entities();
        if ((i & 3) == 0) {
            if (hero_y < row_y(ROWS - 1))
                hero_y++;
        }
        draw_entities();
        sfx_tick(1);
        frame_wait();
        frame_no++;
    }
    sound_off();
}

static void play_game(void)
{
    int prev_input = 0xFFFF;
    int i;

    score = 0;
    lives = 5;
    level_no = 1;
    cycle_no = 1;
    digs_count = 0;
    deaths_count = 0;
    levels_cleared = 0;
    guards_trapped_count = 0;
    guards_dead_count = 0;
    for (i = 0; i < MAXHOLE; i++)
        hole_timer[i] = 0;
    rng_state = (int)ticks | 1;
    setup_level();

    while (lives > 0) {
        int input, dt, step, result;
        unsigned int now = ticks;
        static unsigned int last_ticks;
        dt = (int)((now - last_ticks) / 12U);
        last_ticks = now;
        if (dt < 1) dt = 1;
        if (dt > 3) dt = 3;
        frame_no++;
        if (level_no != drawn_level)  /* poke/transicao externa */
            setup_level();

        input = read_input();
        last_input = input;
        erase_entities();
        result = 0;
        for (step = 0; step < dt; step++) {
            int fire_edge = 0;
            if (step == 0) {
                if (input & MOVE_FIRE) {
                    if (!(prev_input & MOVE_FIRE)) {
                        fire_edge = 1;
                        fire_edges++;
                    }
                }
            }
            if (result == 0)
                result = update_hero(input, fire_edge);
            for (i = 0; i < NGUARD; i++)
                update_guard(i);
            if (update_holes())
                result = 1;
            if (result == 0) {
                if (hero_touched())
                    result = 1;
            }
            if (gold_left <= 0) {
                if (!exit_revealed)
                    reveal_exit();
            }
        }
        prev_input = input;

        if (result == 2) {              /* venceu a fase */
            levels_cleared++;
            add_score(500);
            if (lives < 9)
                lives++;                /* vida extra por fase */
            draw_entities();
            draw_hud(0);
            sfx_start(6);
            for (i = 0; i < 50; i++) {
                sfx_tick(1);
                frame_wait();
                frame_no++;
            }
            sound_off();
            level_no++;
            if (level_no > NLEVEL) {
                level_no = 1;
                cycle_no++;
            }
            for (i = 0; i < MAXHOLE; i++)
                hole_timer[i] = 0;
            setup_level();
            prev_input = 0xFFFF;
            continue;
        }
        if (result == 1) {              /* morreu */
            lives--;
            deaths_count++;
            draw_hud(0);
            death_animation();
            if (lives <= 0)
                return;
            for (i = 0; i < MAXHOLE; i++)
                hole_timer[i] = 0;
            setup_level();              /* fase recomeca, ouro volta */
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
    level_no = 1;
    cycle_no = 1;
    score = 0;
    lives = 5;
    skip_hud = 1;
    setup_level();
    skip_hud = 0;
    rect_fast(0, 0, 256, HUD_H, COL_BLACK);
    draw_entities();
    rect_fast(28, 16, 200, 64, COL_BLACK);
    rect_fast(28, 16, 200, 2, COL_WHITE);
    rect_fast(28, 78, 200, 2, COL_WHITE);
    rect_fast(28, 16, 2, 64, COL_WHITE);
    rect_fast(226, 16, 2, 64, COL_WHITE);
    draw_text_c(22, "LODE RUNNER", COL_WHITE, 4);
    draw_text_c(48, "RG6 GRADE LARGA", COL_WHITE, 2);
    draw_text_c(66, "MC-1000 PL48 - 16 FASES ORIGINAIS",
                COL_WHITE, 1);
    rect_fast(0, 148, 256, 36, COL_BLACK);
    draw_text_c(150, "PEGUE TODO O OURO DA MINA", COL_WHITE, 1);
    draw_text_c(158, "CAVE BURACOS COM M OU FOGO", COL_WHITE, 1);
    draw_text_c(166, "O P CORRE - Q SOBE - A DESCE", COL_WHITE, 1);
    draw_text_c(174, "FUJA DOS GUARDAS", COL_WHITE, 1);
    if (hi_score > 0) {
        draw_text(98, 188, "RECORDE", COL_WHITE, 1);
        draw_num(130, 188, hi_score, 5, COL_WHITE);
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
            rect_fast(48, 185, 160, 6, COL_BLACK);
            if ((frame_no >> 4) & 1)
                draw_text_c(185, "M TECLADO - FOGO JOYSTICK",
                            COL_WHITE, 1);
        }
    }
}

static void game_over_screen(void)
{
    int input, prev = 0xFFFF;
    rect_fast(58, 52, 140, 84, COL_WHITE);
    rect_fast(60, 54, 136, 80, COL_BLACK);
    draw_text_c(62, "FIM DE JOGO", COL_WHITE, 2);
    draw_text(88, 86, "PONTOS", COL_WHITE, 1);
    draw_num(120, 86, score, 5, COL_WHITE);
    draw_text(88, 96, "FASES", COL_WHITE, 1);
    draw_num(120, 96, levels_cleared, 2, COL_WHITE);
    draw_text(84, 106, "RECORDE", COL_WHITE, 1);
    draw_num(120, 106, hi_score, 5, COL_WHITE);
    if (score >= hi_score) {
        if (score > 0)
            draw_text_c(118, "NOVO RECORDE!", COL_WHITE, 1);
    }
    draw_text_c(126, "FOGO VOLTA", COL_WHITE, 1);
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
    z80_outp(0x80, 0x9E);           /* MC6847 RG6, CSS=1 */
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
