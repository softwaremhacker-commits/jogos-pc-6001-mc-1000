/*
 * 3D FLIGHT SIMULATOR MC-1000 - conversao homebrew
 * ----------------------------------------------------------------
 * EXIGE ROM B + expansao PL48 (48 KB de RAM). Conjunto
 * "PC 6001 - PL48 + MC 1000", pedido de Marcelo Coelho Silva
 * em 2026-12-18. Nao roda no MC-1000 base de 16 KB.
 *
 * Recriacao ORIGINAL, escrita do zero em C (z88dk, alvo
 * +mc1000), a partir de descricoes publicas do simulador de voo
 * 3D Flight Simulator (AX-9, ASCII, 1984; NEC PC-6001, 32 KB):
 * voo em primeira pessoa a partir da cabine, com horizonte,
 * pista em perspectiva, instrumentos (velocidade, altitude,
 * rumo, variometro, manete, combustivel), decolagem, voo por
 * pontos de passagem e pouso pontuado. Nenhuma ROM foi baixada
 * e nenhum codigo, desenho ou som do original foi copiado:
 * modelo de voo, terreno, missoes, telas e sons sao originais,
 * feitos para o hardware do MC-1000.
 * Credito: Preparado por Marcelo Coelho Silva.
 *
 * Motor reaproveitado dos portes provados (Canyon Climber e
 * anteriores): modo de jogo do MC-1000 (TLOAD, pagina de
 * variaveis reinicializada, placar espelhado, IRQ da ROM nao
 * encadeada), IRQ propria de 368 Hz, matriz direta pelo
 * AY-3-8910 com reg7 reescrito a cada varredura, quem comeca
 * escolhe teclado/joystick (M ou fogo, sem misturar), desenho
 * incremental (painel fixo uma vez; janela 3D e instrumentos
 * so redesenham o que mudou de posicao/valor).
 *
 * Video CG6 128x192, CSS=0 (verde/amarelo/azul/vermelho):
 * azul do ceu e do painel, verde do solo, vermelho da pista,
 * das montanhas e dos alertas, amarelo das marcacoes, dos
 * portoes e dos instrumentos. O RG6/HGR (256x192, 2 cores)
 * daria linhas mais finas, mas tiraria a separacao ceu/solo/
 * pista de relance, que e a leitura principal num simulador;
 * por isso CG6, sem duvida de modo a apresentar.
 *
 * Controles: O/P ou joystick inclina (bank); Q/cima cabra
 * (pitch up), A/baixo pica; M/espaco/fogo segurado aumenta a
 * manete; B reduz a manete/freia no solo. Decole, passe pelos
 * 3 portoes de cada missao e pouse na pista.
 */

#include <stdint.h>
#include <string.h>
#include <arch/z80.h>

#define MOVE_RIGHT 1
#define MOVE_LEFT  2
#define MOVE_DOWN  4
#define MOVE_UP    8
#define MOVE_FIRE  16
#define MOVE_BRAKE 32

#define COL_GREEN   0
#define COL_YELLOW  1
#define COL_BLUE    2
#define COL_RED     3

#define VIEW_Y0 14
#define VIEW_Y1 117
#define PANEL_Y 118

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
    {'A', {2,5,7,5,5}}, {'B', {6,5,6,5,6}}, {'C', {3,4,4,4,3}},
    {'D', {6,5,5,5,6}}, {'E', {7,4,6,4,7}}, {'F', {7,4,6,4,4}},
    {'G', {3,4,5,5,3}}, {'H', {5,5,7,5,5}}, {'I', {7,2,2,2,7}},
    {'J', {7,1,1,5,2}}, {'K', {5,5,6,5,5}}, {'L', {4,4,4,4,7}},
    {'M', {5,7,7,5,5}}, {'N', {5,7,7,7,5}}, {'O', {2,5,5,5,2}},
    {'P', {6,5,6,4,4}}, {'Q', {2,5,5,6,3}}, {'R', {6,5,6,5,5}},
    {'S', {3,4,2,1,6}}, {'T', {7,2,2,2,2}}, {'U', {5,5,5,5,7}},
    {'V', {5,5,5,5,2}}, {'W', {5,5,7,7,5}}, {'X', {5,5,2,5,5}},
    {'Y', {5,5,2,2,2}}, {'Z', {7,1,2,4,7}},
    {'-', {0,0,7,0,0}}, {'!', {2,2,2,0,2}}, {':', {0,2,0,2,0}},
    {'/', {1,1,2,4,4}}, {'+', {0,2,7,2,0}}, {'.', {0,0,0,0,2}},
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
    char buf[7];
    static const unsigned int pow10[5] = {10000,1000,100,10,1};
    int i, d;
    for (i = 0; i < digits; i++) {
        unsigned int p = pow10[5 - digits + i];
        d = 0;
        while (value >= p) {
            value -= p;
            d++;
        }
        buf[i] = (char)('0' + d);
    }
    buf[digits] = 0;
    draw_text(x, y, buf, c, 1);
}


/* numero rapido alinhado a byte (x multiplo de 4), fundo azul:
 * 5 escritas por digito, sem plot pixel a pixel */
static const unsigned char glyph_byte[4][8] = {
    {170,162,138,130,42,34,10,2},
    {170,166,154,150,106,102,90,86},
    {170,170,170,170,170,170,170,170},
    {170,174,186,190,234,238,250,254},
};
static void draw_num_fast(int x, int y, unsigned int value,
                          int digits, unsigned char c)
{
    static const unsigned int pow10[5] = {10000,1000,100,10,1};
    int i, r, d;
    unsigned char *row = (unsigned char *)(0x8000 + y * 32 + (x >> 2));
    for (i = 0; i < digits; i++) {
        unsigned int p = pow10[5 - digits + i];
        const struct glyph *g;
        d = 0;
        while (value >= p) {
            value -= p;
            d++;
        }
        g = font + 1 + d;               /* '0'..'9' apos o espaco */
        for (r = 0; r < 5; r++)
            row[r * 32 + i] = glyph_byte[c][g->rows[r] & 7];
    }
}

static void draw_snum(int x, int y, int value, unsigned char c)
{
    if (value < 0) {
        draw_text(x, y, "-", c, 1);
        draw_num(x + 4, y, (unsigned int)(-value), 4, c);
    } else {
        draw_text(x, y, "+", c, 1);
        draw_num(x + 4, y, (unsigned int)value, 4, c);
    }
}

static int iabs(int v) { return v < 0 ? -v : v; }
static int clampi(int v, int lo, int hi)
{
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

static void draw_line(int x0, int y0, int x1, int y1,
                      unsigned char c)
{
    int dx, dy, sx, sy, err, e2, guard;
    dx = iabs(x1 - x0);
    dy = -iabs(y1 - y0);
    sx = x0 < x1 ? 1 : -1;
    sy = y0 < y1 ? 1 : -1;
    err = dx + dy;
    guard = 0;
    for (;;) {
        plot(x0, y0, c);
        if (x0 == x1 && y0 == y1) break;
        if (++guard > 400) break;
        e2 = err * 2;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}


/* faixa horizontal rapida direto na VRAM (memset no meio) */
static void hspan(int y, int x0, int x1, unsigned char c)
{
    unsigned char *row;
    unsigned char pat;
    int bx0, bx1;
    static const unsigned char lmask[4] = {0xFF,0x3F,0x0F,0x03};
    static const unsigned char rmask[4] = {0xC0,0xF0,0xFC,0xFF};
    if (y < 0 || y > 191)
        return;
    if (x0 < 0) x0 = 0;
    if (x1 > 128) x1 = 128;
    if (x1 <= x0)
        return;
    row = (unsigned char *)(0x8000 + y * 32);
    pat = (unsigned char)(c * 0x55);
    bx0 = x0 >> 2;
    bx1 = (x1 - 1) >> 2;
    if (bx0 == bx1) {
        unsigned char m = lmask[x0 & 3] & rmask[(x1 - 1) & 3];
        row[bx0] = (row[bx0] & ~m) | (pat & m);
        return;
    }
    row[bx0] = (row[bx0] & ~lmask[x0 & 3]) | (pat & lmask[x0 & 3]);
    if (bx1 > bx0 + 1)
        memset(row + bx0 + 1, pat, bx1 - bx0 - 1);
    row[bx1] = (row[bx1] & ~rmask[(x1 - 1) & 3]) |
               (pat & rmask[(x1 - 1) & 3]);
}

static void fill_rows(int y0, int y1, unsigned char c)
{
    if (y1 <= y0)
        return;
    memset((unsigned char *)(0x8000 + y0 * 32),
           c * 0x55, (y1 - y0) * 32);
}

static void frame_rect(int x, int y, int w, int h, unsigned char c)
{
    rect_fast(x, y, w, 1, c);
    rect_fast(x, y + h - 1, w, 1, c);
    rect_fast(x, y, 1, h, c);
    rect_fast(x + w - 1, y, 1, h, c);
}

#define AY_MIXER 0x5C
/* ---------------- entrada: matriz direta pelo AY ----------------
 * Y1 (0xFD): A=01 I/joy-sobe=02 Q/joy-desce=04 Y/joy-esq=08
 *            1/joy-dir=10 9/fogo=20
 * Y0 (0xFE): P=04   Y5 (0xDF): M=02   Y7 (0x7F): O=02
 * Y4 (0xEF): espaco=08   Y2 (0xFB): B=01 (manete -/freio) */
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
        static const unsigned char keys[5][3] = {
            {0x7F, 0x02, MOVE_LEFT},   /* O */
            {0xFE, 0x04, MOVE_RIGHT},  /* P */
            {0xDF, 0x02, MOVE_FIRE},   /* M */
            {0xEF, 0x08, MOVE_FIRE},   /* espaco */
            {0xFB, 0x01, MOVE_BRAKE}   /* B */
        };
        int i;
        input_fire_key = 0;
        for (i = 0; i < 5; i++)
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
 * Canal A: avisos/fanfarra. Canal B: motor continuo (periodo
 * segue a manete). Ruido no canal C: vento/queda. Mixer 0x5C:
 * IOA saida, IOB entrada, tons A+B ligados, ruido so no C. */
static int sfx_frames;
static int sfx_kind; /*1 portao 2 pouso 3 queda 4 missao
                        5 stall 6 decolagem*/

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
    ay_tone(1, 0, 0);
    ay_noise(16, 0);
    sfx_frames = 0;
}

static void sfx_start(int kind)
{
    sfx_kind = kind;
    if (kind == 1) sfx_frames = 24;
    else if (kind == 2) sfx_frames = 36;
    else if (kind == 3) sfx_frames = 50;
    else if (kind == 4) sfx_frames = 70;
    else if (kind == 5) sfx_frames = 12;
    else sfx_frames = 30;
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
        ay_tone(0, 191 - ((24 - sfx_frames) / 8) * 32, 11);
    } else if (sfx_kind == 2) {
        ay_tone(0, 300 - ((36 - sfx_frames) / 9) * 40, 10);
        ay_noise(10, 5);
    } else if (sfx_kind == 3) {
        ay_tone(0, 90 + (50 - sfx_frames) * 12, 12);
        ay_noise(5, 12);
    } else if (sfx_kind == 4) {
        ay_tone(0, 255 - ((70 - sfx_frames) / 14) * 36, 11);
    } else if (sfx_kind == 5) {
        ay_tone(0, 160, 12);              /* aviso de stall */
    } else {
        ay_tone(0, 340 - (30 - sfx_frames) * 6, 10);
    }
}

/* ---------------- estado exposto (smoke test le pelo.map) ------- */
unsigned int score;
int lives;
int mission_no;                 /* 1..4 */
int altitude;                   /* pes */
int airspeed;                   /* nos */
int heading;                    /* graus 0..359, 0 = norte */
int throttle;                   /* 0..100 */
int pitch;                      /* graus, + cabra */
int bank;                       /* graus, + direita */
int vspeed;                     /* pes/min */
int fuel;                       /* 0..100 */
int gate_no;                    /* proximo portao 0..3 */
int gates_passed;
int takeoffs_count;
int landings_count;
int crashes_count;
int missions_done;
int flight_state;               /* 0 solo, 1 voando */
int pos_x, pos_y;               /* metros; pista no centro, norte +y */
int stall_flag;
int wind_speed;                 /* m/s */
int objective;                  /* 0 decolar 1 portoes 2 pousar */

static unsigned int hi_score;
static int frame_no;
static int sim_step;
static int taken_off;
static int event_code;          /* 0 nenhum 1 queda 2 missao
                                   3 pouso parcial */
static int event_timer;
static int event_drawn;
static int wind_x, wind_y;      /* vetor do vento, m/s */
static int sin_h, cos_h;        /* seno/cosseno do rumo x128 */
static int head_acc, pos_acc_x, pos_acc_y, alt_acc, fuel_acc;
static int speed_acc, thr_acc;
static int stall_beep;
static long dist_travelled;

/* seno x128 a cada 10 graus */
static const int sin_tab[36] = {
    0,22,44,64,82,98,111,120,126,128,126,120,111,98,82,64,44,22,0,-22,-44,-64,-82,-98,-111,-120,-126,-128,-126,-120,-111,-98,-82,-64,-44,-22
};
static int sin100(int deg)
{
    int i, f, a, b;
    deg %= 360;
    if (deg < 0) deg += 360;
    i = deg / 10;
    f = deg % 10;
    a = sin_tab[i];
    b = sin_tab[(i + 1) % 36];
    return a + (b - a) * f / 10;
}
static int cos100(int deg) { return sin100(deg + 90); }

/* Missoes originais: vento (x,y m/s) e 3 portoes (x,y,alt pes).
 * A pista fica no centro, orientada norte-sul (cabeceiras 36/18),
 * 1600 m de comprimento por 120 m de largura no modelo. */
struct mission {
    const char *name;
    int wx, wy;
    int gate[3][3];
};
static const struct mission missions[4] = {
    {"CIRCUITO", 0, 0,
     {{0,2600,800},{2200,2600,1200},{2200,-600,800}}},
    {"VENTO OESTE", 5, 0,
     {{-2400,1800,1000},{-2400,-1800,1400},{600,-2600,700}}},
    {"MONTANHA", -4, 3,
     {{2600,2400,1800},{-2600,2400,2000},{-2600,-1200,1200}}},
    {"NOITE FECHADA", 6, -4,
     {{0,3200,1500},{3000,-400,1800},{-1800,-2800,900}}}
};

/* picos e nuvens originais do cenario (x,y,altura/alt pes) */
static const int peaks[8][3] = {
    {-3200,3600,1400},{1800,4200,1800},{4200,800,1200},
    {-4400,-600,1600},{3600,-3400,1500},{-2200,-4200,1100},
    {800,5200,2200},{-5200,2400,1900}
};
static const int clouds[6][3] = {
    {-1500,3000,2200},{2000,1500,2600},{-3000,-1500,2400},
    {2800,-2600,2100},{500,-3800,2800},{-800,4600,3000}
};

/* mapa de alturas do terreno 32x32 (pes/10), celula de 300 m
 * sobre -4800..4800; gerado dos picos acima, pista aplainada */
static const unsigned char heightmap[1024] = {
    4,9,17,29,44,62,79,93,99,96,85,68,50,33,20,11,5,5,4,4,5,9,16,26,38,50,60,66,66,60,50,38,
    5,10,18,31,48,68,87,102,108,105,93,75,55,37,22,12,6,4,3,3,7,13,23,37,53,71,85,93,93,85,71,53,
    5,10,18,31,48,68,87,102,108,105,93,75,55,37,22,12,6,4,3,4,9,17,30,47,68,90,109,119,119,109,90,68,
    4,9,17,29,44,62,79,93,99,96,85,68,50,33,20,11,5,4,3,5,10,20,35,55,80,105,127,139,139,127,105,80,
    3,7,14,24,37,52,66,77,82,79,70,57,42,28,17,9,5,4,3,5,11,21,37,59,85,112,135,148,148,135,112,85,
    5,5,10,18,28,39,50,58,62,60,53,43,31,21,13,7,5,4,3,5,10,20,36,57,82,109,131,143,143,131,109,82,
    11,12,11,12,19,27,34,40,43,42,37,30,22,14,9,6,5,4,3,4,9,18,32,50,73,96,115,127,127,115,96,73,
    22,22,21,18,14,17,22,25,27,26,23,18,13,9,7,6,5,4,3,3,7,14,25,40,59,77,93,102,102,93,77,59,
    38,39,37,32,25,17,12,14,15,15,13,10,8,7,6,6,5,5,4,4,5,10,19,30,43,57,68,75,75,68,57,43,
    61,63,59,50,39,28,18,11,8,8,7,6,6,6,6,6,5,5,5,5,5,7,12,20,29,38,46,50,50,46,38,29,
    88,91,85,73,57,41,26,15,8,5,5,5,5,5,5,5,6,6,6,6,6,6,7,12,17,23,28,31,31,28,23,17,
    116,119,112,96,75,54,35,20,11,5,4,4,4,5,5,5,6,6,6,7,7,7,7,6,10,13,15,17,17,15,13,10,
    139,144,135,116,91,65,42,25,13,6,3,3,3,4,0,0,0,0,7,8,8,8,7,7,6,8,11,15,18,20,20,18,
    153,157,148,127,99,71,46,27,14,7,3,2,3,3,0,0,0,0,8,8,9,8,8,7,8,13,20,26,31,34,34,31,
    153,157,148,127,99,71,46,27,14,7,3,2,2,3,0,0,0,0,8,9,9,9,9,8,13,21,30,40,48,53,53,48,
    139,144,135,116,91,65,42,25,13,6,3,2,2,3,0,0,0,0,8,9,9,9,9,10,18,29,43,56,68,74,74,68,
    116,119,112,96,75,54,35,20,11,5,2,2,2,3,0,0,0,0,8,9,9,9,9,13,24,38,55,72,87,95,95,87,
    88,91,85,73,57,41,26,15,8,4,2,2,2,3,0,0,0,0,8,9,9,9,9,16,28,44,64,84,101,111,111,101,
    61,63,59,50,39,28,18,11,5,3,3,2,3,3,0,0,0,0,8,8,9,8,9,17,29,47,68,89,108,118,118,108,
    64,51,38,32,25,17,11,6,4,4,3,3,3,4,0,0,0,0,7,8,8,8,8,16,28,45,66,87,104,114,114,104,
    92,74,55,37,22,12,9,8,6,4,4,4,4,5,5,5,6,6,6,7,7,7,7,14,25,40,58,77,92,101,101,92,
    122,98,72,48,29,20,18,16,12,9,5,5,5,5,5,5,6,6,6,6,6,6,6,11,20,32,47,62,74,82,82,74,
    146,118,87,58,35,34,32,28,22,15,10,6,6,6,6,6,5,5,7,10,12,13,13,12,15,24,34,45,55,60,60,55,
    160,129,95,64,53,55,51,44,34,24,16,9,7,7,6,6,6,10,14,19,23,25,25,23,19,16,23,30,37,40,40,37,
    160,129,95,68,77,79,74,64,50,35,23,13,8,8,7,6,11,17,25,33,40,44,44,40,33,25,17,18,22,24,24,22,
    146,118,87,90,101,104,98,84,66,47,30,18,9,8,7,10,17,28,40,53,64,70,70,64,53,40,28,17,12,13,13,12,
    122,98,87,108,122,126,118,101,79,56,37,22,11,8,11,16,25,40,58,76,92,101,101,92,76,58,40,25,14,9,9,9,
    92,74,95,118,134,138,130,111,87,62,40,24,13,13,20,29,37,53,76,101,121,133,133,121,101,76,53,33,19,10,9,9,
    64,70,95,118,134,138,130,111,87,62,40,24,13,22,33,47,60,70,92,121,146,160,160,146,121,92,64,40,23,12,9,9,
    43,64,87,108,122,126,118,101,79,56,37,22,19,32,50,70,90,105,111,133,160,175,175,160,133,101,70,44,25,13,9,9,
    35,53,72,90,101,104,98,84,66,47,30,18,26,44,68,96,122,142,151,147,160,175,175,160,133,101,70,44,25,13,8,8,
    27,40,55,68,77,79,74,64,50,35,23,17,32,55,84,118,151,177,188,182,161,160,160,146,121,92,64,40,23,12,7,7,
};

static int terrain_height(int x, int y)
{
    int ix, iy;
    if (x >= -90 && x <= 90 && y >= -900 && y <= 900)
        return 0;                       /* area da pista */
    ix = (x + 4800) / 300;
    iy = (y + 4800) / 300;
    if (ix < 0) ix = 0;
    if (ix > 31) ix = 31;
    if (iy < 0) iy = 0;
    if (iy > 31) iy = 31;
    return heightmap[iy * 32 + ix] * 10;
}

static int on_runway(int x, int y)
{
    return x >= -60 && x <= 60 && y >= -800 && y <= 800;
}

static void mirror_score(void)
{
    volatile unsigned char *a = (volatile unsigned char *)0x0123;
    volatile unsigned char *b = (volatile unsigned char *)0x0124;
    unsigned int v = score / 10;
    *a = (unsigned char)(v > 255 ? 255 : v);
    *b = (unsigned char)(v > 255 ? 255 : v);
}

static void add_score(int points)
{
    score += (unsigned int)points;
    mirror_score();
}

/* projeta um ponto do mundo: devolve 1 se a frente da cabine.
 * sx/sy na janela 3D, escala = tamanho aparente por metro. */
static int project(int wx, int wy, int walt, int *sx, int *sy,
                   int *scale)
{
    long dx, dy, fwd, right;
    int horizon;
    dx = (long)wx - pos_x;
    dy = (long)wy - pos_y;
    fwd = (dx * sin_h + dy * cos_h) >> 7;
    right = (dx * cos_h - dy * sin_h) >> 7;
    if (fwd < 60)
        return 0;
    if (right > fwd * 2 || right < -fwd * 2)
        return 0;                       /* fora do campo de visao */
    horizon = 66 - pitch * 2;
    *sx = 64 + (int)(right * 70 / fwd);
    *sy = horizon - (int)(((long)walt - altitude) * 70 / fwd);
    *scale = (int)(7000 / fwd);
    if (*scale < 1) *scale = 1;
    return 1;
}

static long gate_distance(void)
{
    long dx, dy;
    if (gate_no >= 3)
        return 0;
    dx = (long)missions[mission_no - 1].gate[gate_no][0] - pos_x;
    dy = (long)missions[mission_no - 1].gate[gate_no][1] - pos_y;
    /* distancia aproximada (max + min/2), sem raiz */
    if (dx < 0) dx = -dx;
    if (dy < 0) dy = -dy;
    if (dx > dy)
        return dx + dy / 2;
    return dy + dx / 2;
}

/* ---------------- desenho incremental ----------------
 * Painel e rotulos: uma vez por tentativa. Janela 3D: so
 * quando a chave quantizada da vista muda (horizonte, bank,
 * rumo, pista, portao, fase do solo). Instrumentos: so o
 * valor/barra que mudou. Nada de apagar a tela toda. */
static int view_key;
static int hud_cache[8];
static int panel_drawn;

static void draw_panel_static(void)
{
    rect_fast(0, PANEL_Y, 128, 192 - PANEL_Y, COL_BLUE);
    rect_fast(0, PANEL_Y, 128, 2, COL_YELLOW);
    draw_text(4, 124, "SPD", COL_GREEN, 1);
    draw_text(4, 134, "ALT", COL_GREEN, 1);
    draw_text(4, 144, "HDG", COL_GREEN, 1);
    draw_text(4, 154, "FUEL", COL_GREEN, 1);
    frame_rect(46, 122, 36, 32, COL_YELLOW);
    draw_text(88, 124, "VSI", COL_GREEN, 1);
    draw_text(88, 134, "GATE", COL_GREEN, 1);
    draw_text(88, 144, "WIND", COL_GREEN, 1);
    draw_text(88, 154, "THR", COL_GREEN, 1);
    frame_rect(46, 158, 36, 7, COL_YELLOW);
    frame_rect(4, 164, 40, 7, COL_YELLOW);
    frame_rect(84, 164, 40, 7, COL_YELLOW);
    panel_drawn = 1;
    hud_cache[0] = hud_cache[1] = hud_cache[2] = hud_cache[3] = -9999;
    hud_cache[4] = hud_cache[5] = hud_cache[6] = hud_cache[7] = -9999;
    view_key = -1;
}

static void draw_hud(void)
{
    /* barra superior: missao, pontos, vidas, objetivo */
    static int last_score = -1, last_misc = -1;
    int misc = mission_no * 100 + lives * 10 + objective;
    if ((int)score != last_score || misc != last_misc) {
        const char *obj = objective == 0 ? "DECOLE" :
                          objective == 1 ? "PORTAO" : "POUSE";
        rect_fast(0, 0, 128, VIEW_Y0, COL_BLUE);
        draw_text(2, 4, "MIS", COL_GREEN, 1);
        draw_num(18, 4, (unsigned int)mission_no, 1, COL_YELLOW);
        draw_text(26, 4, obj, COL_YELLOW, 1);
        if (objective == 1)
            draw_num(52, 4, (unsigned int)(gate_no + 1), 1,
                     COL_YELLOW);
        draw_num(72, 4, score, 5, COL_YELLOW);
        draw_text(98, 4, "VID", COL_GREEN, 1);
        draw_num(114, 4, (unsigned int)lives, 1, COL_YELLOW);
        last_score = (int)score;
        last_misc = misc;
    }
}

static void draw_instruments(void)
{
    int v;
    v = airspeed;
    if (v != hud_cache[0]) {
        rect_fast(20, 124, 20, 6, COL_BLUE);
        draw_num_fast(20, 124, (unsigned int)clampi(v, 0, 999), 3,
                 stall_flag ? COL_RED : COL_YELLOW);
        hud_cache[0] = v;
    }
    v = altitude;
    if (v != hud_cache[1]) {
        rect_fast(20, 134, 24, 6, COL_BLUE);
        draw_num_fast(20, 134, (unsigned int)clampi(v, 0, 9999), 4,
                 COL_YELLOW);
        hud_cache[1] = v;
    }
    v = heading;
    if (v != hud_cache[2]) {
        rect_fast(20, 144, 20, 6, COL_BLUE);
        draw_num_fast(20, 144, (unsigned int)v, 3, COL_YELLOW);
        hud_cache[2] = v;
    }
    v = vspeed >> 7;
    if (v != hud_cache[3]) {
        rect_fast(104, 124, 24, 6, COL_BLUE);
        draw_text(104, 124, vspeed < 0 ? "-" : "+", COL_YELLOW, 1);
        draw_num_fast(108, 124,
                      (unsigned int)(vspeed < 0 ? -vspeed : vspeed),
                      4, COL_YELLOW);
        hud_cache[3] = v;
    }
    v = (int)(gate_distance() / 100);
    if (v != hud_cache[4]) {
        rect_fast(104, 134, 24, 6, COL_BLUE);
        if (gate_no < 3)
            draw_num_fast(104, 134, (unsigned int)clampi(v, 0, 99), 2,
                     COL_YELLOW);
        else
            draw_text(104, 134, "RWY", COL_YELLOW, 1);
        hud_cache[4] = v;
    }
    v = wind_speed;
    if (v != hud_cache[5]) {
        rect_fast(104, 144, 20, 6, COL_BLUE);
        draw_num_fast(104, 144, (unsigned int)v, 2, COL_YELLOW);
        hud_cache[5] = v;
    }
    v = throttle >> 2;
    if (v != hud_cache[6]) {
        rect_fast(47, 159, 34, 5, COL_GREEN);
        rect_fast(47, 159, (throttle * 43) >> 7, 5, COL_YELLOW);
        rect_fast(104, 154, 20, 6, COL_BLUE);
        draw_num_fast(104, 154, (unsigned int)throttle, 3, COL_YELLOW);
        hud_cache[6] = v;
    }
    v = fuel >> 2;
    if (v != hud_cache[7]) {
        rect_fast(5, 165, 38, 5, COL_RED);
        rect_fast(5, 165, (fuel * 49) >> 7, 5, COL_GREEN);
        /* barra do portao: proximidade */
        rect_fast(85, 165, 38, 5, COL_GREEN);
        if (gate_no < 3) {
            int prox = 38 - (int)(gate_distance() / 100);
            if (prox > 0)
                rect_fast(85, 165, clampi(prox, 0, 38), 5,
                          COL_YELLOW);
        } else {
            rect_fast(85, 165, 38, 5, COL_YELLOW);
        }
        hud_cache[7] = v;
    }
    /* horizonte artificial mini, so quando pitch/bank muda */
    v = ((pitch + 16) >> 1) * 32 + ((bank + 40) >> 3);
    {
        static int last_att = -9999;
        if (v != last_att) {
            int y, hy, xb_fp, xb_step;
            last_att = v;
            hy = 138 + pitch;
            if (bank > 4 || bank < -4)
                xb_step = (36 << 7) / bank;
            else
                xb_step = 0;
            xb_fp = (64 << 7) + (123 - hy) * xb_step;
            if (hy - 8 > 123)
                rect_fast(47, 123, 34, hy - 8 - 123, COL_BLUE);
            if (hy + 9 < 153)
                rect_fast(47, hy + 9, 34, 153 - hy - 9, COL_GREEN);
            for (y = 123; y < 153; y++) {
                int xb;
                if (xb_step != 0)
                    xb = xb_fp >> 7;
                else
                    xb = y < hy ? 82 : 46;
                xb_fp += xb_step;
                if (y < hy - 8 || y > hy + 8)
                    continue;
                xb = clampi(xb, 46, 82);
                if (bank >= 0) {
                    hspan(y, 47, xb, COL_BLUE);
                    hspan(y, xb, 81, COL_GREEN);
                } else {
                    hspan(y, 47, xb, COL_GREEN);
                    hspan(y, xb, 81, COL_BLUE);
                }
            }
            rect_fast(52, 137, 10, 2, COL_YELLOW);  /* asas fixas */
            rect_fast(66, 137, 10, 2, COL_YELLOW);
            rect_fast(63, 136, 2, 4, COL_YELLOW);
        }
    }
    /* linha de aviso/instrucao */
    {
        static int last_warn = -1;
        int warn = stall_flag ? 1 : fuel <= 15 ? 2 :
                   objective == 0 ? 3 : objective == 2 ? 4 : 0;
        if (warn != last_warn) {
            last_warn = warn;
            rect_fast(0, 176, 128, 14, COL_BLUE);
            if (warn == 1)
                draw_text_c(180, "! STALL - PIQUE !", COL_RED, 1);
            else if (warn == 2)
                draw_text_c(180, "COMBUSTIVEL BAIXO", COL_RED, 1);
            else if (warn == 3)
                draw_text_c(180, "FOGO MANETE - Q CABRA", COL_GREEN, 1);
            else if (warn == 4)
                draw_text_c(180, "POUSE NA PISTA 36", COL_GREEN, 1);
            else
                draw_text_c(180, "SIGA O PORTAO AMARELO",
                            COL_GREEN, 1);
        }
    }
}

static void draw_viewport(int force)
{
    int horizon, y, i, key;
    int sx, sy, scale;
    horizon = clampi(66 - pitch * 2, 26, 104);
    key = horizon * 131 + bank * 17 + heading +
          (pos_x / 40) * 3 + (pos_y / 40) * 5 +
          (altitude / 40) * 7 + (int)((dist_travelled >> 5) & 7);
    if (!force && key == view_key)
        return;
    view_key = key;

    /* ceu e solo por faixas, horizonte inclinado pelo bank */
    {
        int slope = bank * 64 / 45;
        int half_slope = iabs(slope) >> 1;
        int top = horizon - half_slope;
        int bot = horizon + half_slope + 1;
        if (top > VIEW_Y1 + 1) top = VIEW_Y1 + 1;
        if (bot < VIEW_Y0) bot = VIEW_Y0;
        fill_rows(VIEW_Y0, top, COL_BLUE);
        fill_rows(bot, VIEW_Y1 + 1, COL_GREEN);
        for (y = top; y < bot; y++) {
            if (y < VIEW_Y0 || y > VIEW_Y1)
                continue;
            if (bank == 0) {
                hspan(y, 0, 128, y < horizon ? COL_BLUE : COL_GREEN);
            } else {
                int xb = 64 + (y - horizon) * 64 / slope;
                xb = clampi(xb, 0, 128);
                if (bank > 0) {
                    hspan(y, 0, xb, COL_BLUE);
                    hspan(y, xb, 128, COL_GREEN);
                } else {
                    hspan(y, 0, xb, COL_GREEN);
                    hspan(y, xb, 128, COL_BLUE);
                }
            }
        }
    }
    /* linhas do solo em perspectiva, fase pelo deslocamento */
    {
        int phase = (int)((dist_travelled / 25) % 6);
        int row;
        for (row = 0; row < 7; row++) {
            int gy = horizon + 4 + (row * row + phase * row) / 2;
            if (gy > VIEW_Y1)
                break;
            if (gy > horizon + 2)
                memset((unsigned char *)(0x8000 + gy * 32),
                       0x55, 32);
        }
    }
    /* montanhas */
    for (i = 0; i < 8; i++) {
        if (project(peaks[i][0], peaks[i][1], 0, &sx, &sy, &scale)) {
            int h = peaks[i][2] * scale / 60;
            int w;
            if (h < 6) continue;
            if (h > 44) h = 44;
            if (sy > VIEW_Y1 + 12) continue;
            w = h;
            if (sx < -w || sx > 128 + w) continue;
            {
                int half_fp = (w << 6);
                int half_step = (w << 6) / h;
            for (y = 0; y < h; y += 3) {
                int half = half_fp >> 7;
                int yy = sy - y - 1;
                half_fp -= half_step * 3;
                if (yy < VIEW_Y0 || yy > VIEW_Y1) continue;
                rect_fast(sx - half, yy, half * 2 + 1, 3,
                          y > h - 6 ? COL_YELLOW : COL_RED);
            }
            }
        }
    }
    /* nuvens */
    for (i = 0; i < 6; i++) {
        if (project(clouds[i][0], clouds[i][1], clouds[i][2],
                    &sx, &sy, &scale)) {
            int w = clampi(scale * 2, 4, 24);
            if (sy >= VIEW_Y0 && sy < horizon)
                rect_fast(sx - w / 2, sy, w, 3, COL_YELLOW);
        }
    }
    /* pista em perspectiva: trapezio entre as cabeceiras */
    {
        int fx, fy, fs, nx, ny, ns;
        int have_far = project(0, 800, 0, &fx, &fy, &fs);
        int have_near = project(0, -800, 0, &nx, &ny, &ns);
        if (!have_near && flight_state == 0) {
            nx = 64; ny = VIEW_Y1; ns = 90; have_near = 1;
        }
        if (have_far && have_near && ny > fy) {
            int rows = ny - fy;
            int cx_fp, cx_step, half_fp, half_step;
            if (rows > 90) rows = 90;
            cx_fp = fx << 7;
            cx_step = ((nx - fx) << 7) / (rows + 1);
            half_fp = 3 << 7;
            half_step = ((clampi(ns, 4, 42) - 3) << 7) / (rows + 1);
            for (y = 0; y <= rows; y += 3) {
                int yy = fy + y;
                int cx = cx_fp >> 7;
                int half = half_fp >> 7;
                cx_fp += cx_step * 3;
                half_fp += half_step * 3;
                if (yy < VIEW_Y0 || yy > VIEW_Y1) continue;
                rect_fast(cx - half, yy, half * 2, 3, COL_RED);
                if ((y & 7) < 4)
                    rect_fast(cx - 1, yy, 2, 3, COL_YELLOW);
            }
            /* cabeceira distante */
            rect_fast(fx - 4, fy - 2, 8, 2, COL_YELLOW);
        }
    }
    /* portao atual: anel amarelo/vermelho */
    if (gate_no < 3 &&
        project(missions[mission_no - 1].gate[gate_no][0],
                missions[mission_no - 1].gate[gate_no][1],
                missions[mission_no - 1].gate[gate_no][2],
                &sx, &sy, &scale)) {
        int s = clampi(scale * 3, 6, 44);
        if (sx > -s && sx < 128 + s && sy > VIEW_Y0 - s &&
            sy < VIEW_Y1 + s) {
            frame_rect(sx - s / 2, sy - s / 2, s, s, COL_YELLOW);
            rect_fast(sx - 2, sy - 2, 4, 4, COL_RED);
        }
    }
    /* moldura da cabine e nariz */
    frame_rect(0, VIEW_Y0, 128, VIEW_Y1 - VIEW_Y0 + 1, COL_RED);
    for (y = 0; y < 12; y += 2) {
        int half = 4 + y * 2;
        rect_fast(64 - half, VIEW_Y1 - 11 + y, half * 2, 2,
                  COL_RED);
    }
    rect_fast(62, VIEW_Y1 - 14, 4, 4, COL_YELLOW);
    /* mira central */
    rect_fast(58, 65, 5, 1, COL_YELLOW);
    rect_fast(66, 65, 5, 1, COL_YELLOW);
    rect_fast(64, 61, 1, 4, COL_YELLOW);
    rect_fast(64, 68, 1, 4, COL_YELLOW);
}

static void draw_event_message(void)
{
    if (event_drawn)
        return;
    event_drawn = 1;
    rect_fast(14, 44, 100, 40, COL_BLUE);
    frame_rect(14, 44, 100, 40, COL_YELLOW);
    if (event_code == 1) {
        draw_text_c(52, "QUEDA!", COL_RED, 2);
        draw_text_c(72, "TENTE DE NOVO", COL_YELLOW, 1);
    } else if (event_code == 2) {
        draw_text_c(52, "MISSAO OK!", COL_YELLOW, 2);
        draw_text_c(72, "POUSO PONTUADO", COL_GREEN, 1);
    } else {
        draw_text_c(52, "POUSOU", COL_YELLOW, 2);
        draw_text_c(72, "DECOLE E SIGA", COL_GREEN, 1);
    }
}

/* ---------------- modelo de voo (original, simplificado) ------- */
static void reset_attempt(void)
{
    const struct mission *m = &missions[mission_no - 1];
    pos_x = 0;
    pos_y = -700;
    altitude = 0;
    airspeed = 0;
    heading = 0;
    throttle = 0;
    pitch = 0;
    bank = 0;
    vspeed = 0;
    fuel = 100;
    gate_no = 0;
    flight_state = 0;
    stall_flag = 0;
    taken_off = 0;
    objective = 0;
    sin_h = sin100(heading);
    cos_h = cos100(heading);
    wind_x = m->wx;
    wind_y = m->wy;
    wind_speed = iabs(wind_x) + iabs(wind_y);
    head_acc = pos_acc_x = pos_acc_y = alt_acc = fuel_acc = 0;
    speed_acc = thr_acc = stall_beep = 0;
    dist_travelled = 0;
    event_code = 0;
    event_timer = 0;
    event_drawn = 0;
    draw_panel_static();
    draw_hud();
    draw_viewport(1);
    draw_instruments();
}

static void start_crash(void)
{
    crashes_count++;
    lives--;
    flight_state = 0;
    vspeed = 0;
    event_code = 1;
    event_timer = 90;
    event_drawn = 0;
    sfx_start(3);
    sound_off();
    ay_noise(5, 12);
}

static void start_landing(int vs_before)
{
    int quality;
    landings_count++;
    flight_state = 0;
    altitude = 0;
    vspeed = 0;
    pitch = 0;
    bank = 0;
    throttle = 0;
    quality = 400 + (85 - airspeed) * 5 +
              (600 - iabs(vs_before)) / 2;
    if (quality < 200) quality = 200;
    if (quality > 1000) quality = 1000;
    add_score(quality);
    if (gate_no >= 3) {
        missions_done++;
        add_score(fuel * 2);
        event_code = 2;
        event_timer = 110;
        sfx_start(4);
    } else {
        event_code = 3;
        event_timer = 60;
        sfx_start(2);
    }
    event_drawn = 0;
    if (airspeed > 35)
        airspeed = 35;
}

static void update_flight(int input)
{
    int target_speed, target_vs, terr;
    sim_step++;

    /* manete: fogo segurado sobe, B desce */
    thr_acc++;
    if (input & MOVE_FIRE) {
        if (thr_acc >= 1 && throttle < 100)
            throttle++;
    }
    if (input & MOVE_BRAKE) {
        if (throttle > 0)
            throttle--;
        if (flight_state == 0 && airspeed > 0 && (sim_step & 1))
            airspeed--;                 /* freio no solo */
    }
    if (fuel <= 0)
        throttle = 0;

    /* bank e pitch com retorno ao neutro */
    if (input & MOVE_LEFT) {
        if (bank > -40) bank -= 3;
    } else if (input & MOVE_RIGHT) {
        if (bank < 40) bank += 3;
    } else if (bank > 0) {
        bank -= 2;
        if (bank < 0) bank = 0;
    } else if (bank < 0) {
        bank += 2;
        if (bank > 0) bank = 0;
    }
    if (input & MOVE_UP) {
        if (pitch < 16) pitch++;
    } else if (input & MOVE_DOWN) {
        if (pitch > -14) pitch--;
    } else if ((sim_step & 3) == 0) {
        if (pitch > 0) pitch--;
        else if (pitch < 0) pitch++;
    }
    if (flight_state == 0 && airspeed < 45 && pitch > 6)
        pitch = 6;

    /* rumo: curva pelo bank (no solo, esterco lento) */
    if (flight_state == 1 || airspeed > 15) {
        int rate = flight_state == 1 ? 90 : 220;
        head_acc += bank;
        while (head_acc >= rate) {
            heading++;
            head_acc -= rate;
        }
        while (head_acc <= -rate) {
            heading--;
            head_acc += rate;
        }
        heading %= 360;
        if (heading < 0) heading += 360;
        sin_h = sin100(heading);
        cos_h = cos100(heading);
    }

    /* velocidade: alvo pela manete, pitch e bank */
    target_speed = throttle + (throttle >> 2) + (throttle >> 3)
                   - pitch * 2 - (iabs(bank) >> 2);
    if (flight_state == 1 && throttle == 0 && target_speed < 55)
        target_speed = 55;              /* planeio */
    if (target_speed < 0) target_speed = 0;
    if (target_speed > 150) target_speed = 150;
    speed_acc += target_speed - airspeed;
    while (speed_acc >= 28) {
        airspeed++;
        speed_acc -= 28;
    }
    while (speed_acc <= -28) {
        airspeed--;
        speed_acc += 28;
    }
    if (airspeed < 0) airspeed = 0;

    /* decolagem */
    if (flight_state == 0 && airspeed >= 55 && pitch >= 6 &&
        on_runway(pos_x, pos_y)) {
        flight_state = 1;
        takeoffs_count++;
        if (!taken_off) {
            taken_off = 1;
            add_score(200);
            objective = 1;
            sfx_start(6);
        }
    }

    /* variometro e altitude */
    if (flight_state == 1) {
        stall_flag = airspeed < 48 ? 1 : 0;
        target_vs = pitch * airspeed + (pitch * airspeed >> 1)
                    - 120 - iabs(bank) * 4;
        if (stall_flag) {
            target_vs = -950;
            if (pitch > -6 && (sim_step & 3) == 0)
                pitch--;                /* nariz cai no stall */
        }
        vspeed += (target_vs - vspeed) >> 3;
        alt_acc += vspeed;
        while (alt_acc >= 1800) {
            altitude++;
            alt_acc -= 1800;
        }
        while (alt_acc <= -1800) {
            altitude--;
            alt_acc += 1800;
        }
        if (altitude > 3500) {
            altitude = 3500;
            if (vspeed > 0) vspeed = 0;
        }
    } else {
        stall_flag = 0;
        vspeed = 0;
        altitude = 0;
    }

    /* posicao no mundo + deriva do vento */
    pos_acc_x += sin_h * airspeed + wind_x * 247;
    pos_acc_y += cos_h * airspeed + wind_y * 247;
    while (pos_acc_x >= 7424) { pos_x++; pos_acc_x -= 7424; }
    while (pos_acc_x <= -7424) { pos_x--; pos_acc_x += 7424; }
    while (pos_acc_y >= 7424) { pos_y++; pos_acc_y -= 7424; }
    while (pos_acc_y <= -7424) { pos_y--; pos_acc_y += 7424; }
    pos_x = clampi(pos_x, -6000, 6000);
    pos_y = clampi(pos_y, -6000, 6000);
    dist_travelled += airspeed >> 4;

    /* combustivel */
    if (throttle > 0) {
        fuel_acc += throttle;
        while (fuel_acc >= 900) {
            fuel_acc -= 900;
            if (fuel > 0) fuel--;
        }
    }

    /* portao atual */
    if (flight_state == 1 && gate_no < 3) {
        const int *g = missions[mission_no - 1].gate[gate_no];
        long dx = (long)g[0] - pos_x;
        long dy = (long)g[1] - pos_y;
        if (dx * dx + dy * dy < 160000L &&
            iabs(altitude - g[2]) <= 350) {
            gate_no++;
            gates_passed++;
            add_score(300);
            sfx_start(1);
            if (gate_no >= 3)
                objective = 2;
        }
    }

    /* contato com o solo/terreno */
    terr = terrain_height(pos_x, pos_y);
    if (flight_state == 1 &&
        (altitude < terr || (altitude == terr && vspeed < 0))) {
        int head_err = heading;
        if (head_err > 180) head_err = 360 - head_err;
        if (terr == 0 && on_runway(pos_x, pos_y) &&
            (head_err <= 20 || head_err >= 160) &&
            airspeed >= 42 && airspeed <= 88 &&
            vspeed >= -650 && iabs(bank) <= 16) {
            start_landing(vspeed);
        } else {
            start_crash();
        }
    } else if (flight_state == 0 && terr > 0 && airspeed > 25) {
        start_crash();                  /* saiu da pista e bateu */
    }
}

static void engine_sound(void)
{
    if (event_code == 1)
        return;
    if (throttle > 0 || airspeed > 20) {
        int period = 420 - throttle * 3 - airspeed;
        if (period < 60) period = 60;
        ay_tone(1, period, 4 + throttle / 14);
        ay_noise(14, airspeed > 70 ? 4 : 0);
    } else {
        ay_tone(1, 0, 0);
        ay_noise(16, 0);
    }
}

static void play_game(void)
{
    int prev_input = 0xFFFF;
    unsigned int last_ticks = ticks;

    score = 0;
    lives = 3;
    gates_passed = 0;
    takeoffs_count = 0;
    landings_count = 0;
    crashes_count = 0;
    missions_done = 0;
    mirror_score();
    reset_attempt();

    while (lives > 0 && missions_done < 4) {
        int input, dt, step;
        unsigned int now = ticks;
        dt = (int)((now - last_ticks + 6U) / 12U);
        last_ticks = now;
        if (dt < 1) dt = 1;
        if (dt > 8) dt = 8;
        frame_no++;
        input = read_input();

        if (event_timer > 0) {
            event_timer -= dt;
            draw_viewport(0);
            draw_event_message();
            draw_hud();
            draw_instruments();
            sfx_tick(dt);
            if (event_timer <= 0) {
                int code = event_code;
                event_code = 0;
                event_drawn = 0;
                sound_off();
                if (code == 1) {
                    if (lives > 0)
                        reset_attempt();
                } else if (code == 2) {
                    if (missions_done < 4) {
                        mission_no++;
                        reset_attempt();
                    }
                } else {
                    view_key = -1;      /* segue rolando/decola */
                }
                prev_input = 0xFFFF;
            }
            frame_wait();
            continue;
        }

        for (step = 0; step < dt; step++) {
            if (event_timer == 0)
                update_flight(input);
        }
        prev_input = input;
        (void)prev_input;

        if (stall_flag) {
            stall_beep -= dt;
            if (stall_beep <= 0) {
                stall_beep = 24;
                sfx_start(5);
            }
        }
        draw_viewport(0);
        if (event_timer > 0)
            draw_event_message();
        draw_hud();
        if ((frame_no & 1) == 0 || event_timer > 0)
            draw_instruments();
        engine_sound();
        sfx_tick(dt);
        frame_wait();
    }
    sound_off();
}

/* ---------------- titulo e fim de jogo -------------------------- */
static void draw_title_scene(void)
{
    int y, i;
    rect_fast(0, 0, 128, 118, COL_BLUE);
    rect_fast(0, 118, 128, 74, COL_GREEN);
    /* montanhas e pista originais do titulo */
    for (i = 0; i < 3; i++) {
        int cx = 18 + i * 46;
        int h = 34 + (i & 1) * 14;
        for (y = 0; y < h; y++) {
            int half = (h - y) / 2;
            rect_fast(cx - half, 118 - y, half * 2 + 1, 1,
                      y > h - 5 ? COL_YELLOW : COL_RED);
        }
    }
    for (y = 0; y < 58; y++) {
        int half = 3 + y * 38 / 58;
        rect_fast(64 - half, 118 + y, half * 2, 1, COL_RED);
        if ((y & 7) < 4)
            rect_fast(63, 118 + y, 2, 1, COL_YELLOW);
    }
    /* aviao visto de frente, desenho original */
    rect_fast(20, 96, 88, 4, COL_YELLOW);
    rect_fast(58, 86, 12, 18, COL_YELLOW);
    rect_fast(61, 78, 6, 10, COL_RED);
    rect_fast(52, 104, 24, 3, COL_RED);
    rect_fast(28, 0, 72, 44, COL_BLUE);
    draw_text_c(4, "3D FLIGHT", COL_RED, 2);
    draw_text_c(3, "3D FLIGHT", COL_YELLOW, 2);
    draw_text_c(16, "SIMULATOR", COL_RED, 2);
    draw_text_c(15, "SIMULATOR", COL_YELLOW, 2);
    draw_text_c(30, "MC-1000 PL48", COL_GREEN, 1);
    draw_text_c(38, "EXIGE ROM B + PL48", COL_RED, 1);
}

static void draw_title_mission(void)
{
    rect_fast(0, 178, 128, 14, COL_GREEN);
    draw_text(8, 182, "MISSAO", COL_BLUE, 1);
    draw_num(36, 182, (unsigned int)mission_no, 1, COL_RED);
    draw_text(46, 182, missions[mission_no - 1].name, COL_BLUE, 1);
}

static void title_screen(void)
{
    int input, prev;
    if (mission_no < 1 || mission_no > 4)
        mission_no = 1;
    draw_title_scene();
    rect_fast(0, 150, 128, 28, COL_GREEN);
    draw_text_c(152, "DECOLE - PORTOES - POUSE", COL_BLUE, 1);
    draw_text_c(161, "O P INCLINA Q A PITCH", COL_BLUE, 1);
    draw_text_c(170, "FOGO MANETE B REDUZ", COL_BLUE, 1);
    draw_title_mission();
    prev = read_input();
    if (hi_score > 0) {
        draw_text(30, 140, "RECORDE", COL_YELLOW, 1);
        draw_num(62, 140, hi_score, 5, COL_YELLOW);
    }
    for (;;) {
        input = read_input();
        if (input & MOVE_FIRE) {
            if (!(prev & MOVE_FIRE)) {
                control_joystick_mode =
                    input_fire_joy && !input_fire_key;
                return;
            }
        }
        if ((input & MOVE_LEFT) && !(prev & MOVE_LEFT)) {
            mission_no--;
            if (mission_no < 1) mission_no = 4;
            draw_title_mission();
        }
        if ((input & MOVE_RIGHT) && !(prev & MOVE_RIGHT)) {
            mission_no++;
            if (mission_no > 4) mission_no = 1;
            draw_title_mission();
        }
        prev = input;
        frame_wait();
        frame_no++;
        if ((frame_no & 15) == 0) {
            rect_fast(8, 132, 112, 7, COL_BLUE);
            if ((frame_no >> 4) & 1)
                draw_text_c(133, "M TECLADO - FOGO JOYSTICK",
                            COL_YELLOW, 1);
        }
    }
}

static void game_over_screen(void)
{
    int input, prev = read_input();
    rect_fast(12, 48, 104, 92, COL_GREEN);
    rect_fast(14, 50, 100, 88, COL_BLUE);
    if (missions_done >= 4) {
        draw_text_c(60, "VOO COMPLETO!", COL_YELLOW, 1);
        draw_text_c(70, "4 MISSOES OK", COL_GREEN, 1);
    } else {
        draw_text_c(60, "FIM DE JOGO", COL_RED, 2);
        draw_text_c(58, "FIM DE JOGO", COL_YELLOW, 2);
    }
    draw_text(26, 84, "PONTOS", COL_GREEN, 1);
    draw_num(54, 84, score, 5, COL_YELLOW);
    draw_text(26, 94, "POUSOS", COL_GREEN, 1);
    draw_num(54, 94, (unsigned int)landings_count, 2, COL_YELLOW);
    draw_text(26, 104, "PORTOES", COL_GREEN, 1);
    draw_num(58, 104, (unsigned int)gates_passed, 2, COL_YELLOW);
    draw_text(26, 114, "RECORDE", COL_GREEN, 1);
    draw_num(58, 114, hi_score, 5, COL_YELLOW);
    if (score >= hi_score && score > 0)
        draw_text_c(124, "NOVO RECORDE!", COL_RED, 1);
    draw_text_c(132, "FOGO VOLTA", COL_GREEN, 1);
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
    mirror_score();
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
    mission_no = 1;
    score = 0;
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
        mission_no = 1;
    }
    return 0;
}
