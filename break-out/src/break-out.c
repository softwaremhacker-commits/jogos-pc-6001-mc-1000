/*
 * BREAK OUT MC-1000 - conversao homebrew para o CCE MC-1000
 * ---------------------------------------------------------
 * Implementacao ORIGINAL, escrita do zero em C (z88dk, alvo
 * +mc1000), das regras classicas do breakout (referencia: Break
 * Out, AX-1, ASCII, 1982, NEC PC-6001 Mode 1): raquete na base,
 * bola que quica com angulo conforme o ponto de impacto na
 * raquete, fileiras de blocos coloridos para quebrar, velocidade
 * crescente a cada serie de blocos e a cada fase, vidas e fases
 * com padroes diferentes. Nenhuma ROM foi baixada e nenhum
 * codigo, desenho ou som do original foi copiado.
 * Sequencia 06 do conjunto "Jogos PC 6001 - MC 1000".
 * Credito: Preparado pelo Dr. Marcelo Coelho Silva, advogado
 * OAB-ES 28266.
 *
 * Motor reaproveitado dos portes anteriores (Freeway/H.E.R.O./
 * Pitfall! MC-1000, provados no MAME4droid do Marcelo):
 *  - Modo de jogo do MC-1000: fita principal -subtype=gaming
 *    (TLOAD, origem 0x0100, entrada 0x0200), pagina de variaveis
 *    0x0100-0x01FF reinicializada na partida, placar espelhado em
 *    MC_SCOREA/MC_SCOREB e IRQ da ROM NAO encadeada.
 *  - MC6847 em CG6: 128x192, 4 cores, VRAM em 0x8000, porta
 *    0x80 = 0x98 (CSS=0: verde/amarelo/azul/vermelho). CSS=0 e o
 *    certo aqui: fundo azul (a bola amarela e a raquete verde se
 *    destacam), fileiras de blocos em vermelho/amarelo/verde e
 *    paredes verdes. O CSS=1 (buff/ciano/magenta/laranja) daria
 *    fundo magenta ou buff claro, pior para enxergar a bola.
 *  - Desenho incremental: parede de blocos desenhada uma vez por
 *    fase; bloco quebrado e apagado sozinho; bola e raquete sao
 *    apagadas so no retangulo antigo (com redesenho dos blocos
 *    vivos que a bola sobrepunha) e redesenhadas na posicao nova.
 *    Nada de apagar a tela toda a cada quadro.
 *  - AY-3-8910 direto, reg7 reescrito a cada varredura da matriz.
 *  - Joystick 1 em paralelo a linha Y1 (esquerda=Y, direita=1,
 *    fogo=9). Quem comeca escolhe o modo: fogo = joystick;
 *    M/espaco = teclado (O/P movem, M/espaco lanca a bola).
 *  - IRQ propria de 368 Hz so contando ticks; movimento
 *    compensado por dt (passos por quadro). A bola anda pixel a
 *    pixel (acumuladores de 1/8 de pixel), conferindo colisao a
 *    cada pixel em cada eixo: sem atravessar bloco nem parede
 *    mesmo na velocidade maxima.
 */

#include <stdint.h>
#include <string.h>
#include <arch/z80.h>

#define MOVE_RIGHT 1
#define MOVE_LEFT  2
#define MOVE_FIRE  16

#define COL_GREEN   0
#define COL_YELLOW  1
#define COL_BLUE    2
#define COL_RED     3

#define HUD_H       14
#define WALL_L      4           /* face interna da parede esq. */
#define WALL_R      124         /* face interna da parede dir. */
#define WALL_T      18          /* face interna do teto */
#define COLS        10
#define ROWS        6
#define BRICK_W     11
#define BRICK_H     5
#define BRICK_X0    4
#define BRICK_Y0    26
#define PADDLE_Y    176
#define PADDLE_H    4
#define BALL_S      3
#define FLOOR_Y     190         /* bola perdida abaixo disto */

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
    {'J', {7,1,1,5,2}}, {'K', {5,5,6,5,5}}, {'L', {4,4,4,4,7}},
    {'M', {5,7,7,5,5}}, {'N', {5,7,7,7,5}}, {'O', {2,5,5,5,2}},
    {'P', {6,5,6,4,4}}, {'Q', {2,5,5,6,3}}, {'R', {6,5,6,5,5}},
    {'S', {3,4,2,1,6}}, {'T', {7,2,2,2,2}}, {'U', {5,5,5,5,7}},
    {'V', {5,5,5,5,2}}, {'W', {5,5,7,7,5}}, {'X', {5,5,2,5,5}},
    {'Y', {5,5,2,2,2}}, {'Z', {7,1,2,4,7}},
    {'-', {0,0,7,0,0}}, {'!', {2,2,2,0,2}}, {':', {0,2,0,2,0}},
    {'.', {0,0,0,0,2}}, {'/', {1,1,2,4,4}},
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
    char buf[6];
    int i;
    for (i = digits - 1; i >= 0; i--) {
        buf[i] = (char)('0' + value % 10);
        value /= 10;
    }
    buf[digits] = 0;
    draw_text(x, y, buf, c, 1);
}

/* ---------------- entrada: matriz direta pelo AY ----------------
 * Y1 (0xFD): Y/joy-esq=08 1/joy-dir=10 9/fogo=20
 * Y0 (0xFE): P=04   Y5 (0xDF): M=02   Y7 (0x7F): O=02
 * Y4 (0xEF): espaco=08 */
#define AY_MIXER 0x5C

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
    if (y1 & 0x08) input |= MOVE_LEFT;    /* joystick esq ou Y */
    if (y1 & 0x10) input |= MOVE_RIGHT;   /* joystick dir ou 1 */
    input_fire_joy = 0;
    if (y1 & 0x20) {                      /* fogo ou 9 */
        input_fire_joy = 1;
        input |= MOVE_FIRE;
    }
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
 * Canal A: efeitos. Mixer 0x5C: IOA saida (bit6=1), IOB entrada
 * (bit7=0), tom A ligado, tons B/C desligados, ruido so no C.
 * A varredura da matriz reescreve este mesmo valor no reg7. */
static int sfx_frames;
static int sfx_kind; /*1 raquete 2 parede 3 bloco 4 perda 5 fase 6 vida*/
static int sfx_row;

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

static void sfx_start(int kind, int row)
{
    sfx_kind = kind;
    sfx_row = row;
    if (kind == 1 || kind == 2 || kind == 3)
        sfx_frames = 4;
    else if (kind == 4)
        sfx_frames = 36;
    else if (kind == 5)
        sfx_frames = 48;
    else
        sfx_frames = 36;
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
        ay_tone(0, 220, 11);                    /* raquete */
    } else if (sfx_kind == 2) {
        ay_tone(0, 330, 9);                     /* parede/teto */
    } else if (sfx_kind == 3) {
        /* bloco: fileira de cima soa mais aguda */
        ay_tone(0, 90 + sfx_row * 36, 12);
    } else if (sfx_kind == 4) {
        ay_tone(0, 120 + (36 - sfx_frames) * 16, 12);  /* perda */
        ay_noise(10, 8);
    } else if (sfx_kind == 5) {
        ay_tone(0, 255 - ((48 - sfx_frames) / 12) * 42, 11);
    } else {
        ay_tone(0, 191 - ((36 - sfx_frames) / 9) * 32, 11);
    }
}

/* ---------------- estado exposto (smoke test le pelo .map) ------- */
int paddle_x;
int ball_x, ball_y;             /* canto superior esquerdo, px */
int ball_vx, ball_vy;           /* 1/8 de pixel por passo */
int ball_state;                 /* 0 no saque, 1 voando */
unsigned int score;
int lives;
int phase;
int bricks_left;
int bricks_broken;
int speed_level;                /* aceleracoes na fase */
int paddle_hits;
int wall_hits;

static unsigned int hi_score;
static int paddle_w;
static int ball_fx, ball_fy;    /* acumuladores de 1/8 px */
static unsigned char brick_hp[ROWS * COLS];
static int serve_count;
static int next_extra;          /* proxima vida extra (pontos) */
static int frame_no;

static const unsigned char row_color[ROWS] = {
    COL_RED, COL_YELLOW, COL_GREEN,
    COL_RED, COL_YELLOW, COL_GREEN
};
static const unsigned char row_points[ROWS] = {
    60, 50, 40, 30, 20, 10
};

static void mirror_score(void)
{
    unsigned int a = score / 10;
    unsigned int b = hi_score / 10;
    *(volatile unsigned char *)0x0123 =
        (unsigned char)(a > 255 ? 255 : a);
    *(volatile unsigned char *)0x0124 =
        (unsigned char)(b > 255 ? 255 : b);
}

static int hud_score, hud_lives, hud_phase;

static void draw_hud(int force)
{
    if (force) {
        rect_fast(0, 0, 128, HUD_H, COL_BLUE);
        rect_fast(0, HUD_H - 1, 128, 1, COL_GREEN);
        draw_text(2, 4, "PONTOS", COL_GREEN, 1);
        draw_text(66, 4, "VIDAS", COL_GREEN, 1);
        draw_text(102, 4, "FASE", COL_GREEN, 1);
        hud_score = hud_lives = hud_phase = -1;
    }
    if ((int)score != hud_score) {
        hud_score = (int)score;
        rect_fast(28, 4, 20, 5, COL_BLUE);
        draw_num(28, 4, score, 5, COL_YELLOW);
        mirror_score();
    }
    if (lives != hud_lives) {
        hud_lives = lives;
        rect_fast(90, 4, 8, 5, COL_BLUE);
        draw_num(90, 4, (unsigned int)(lives < 0 ? 0 : lives),
                 2, COL_YELLOW);
    }
    if (phase != hud_phase) {
        hud_phase = phase;
        rect_fast(120, 4, 8, 5, COL_BLUE);
        draw_num(120, 4, (unsigned int)phase, 2, COL_YELLOW);
    }
}

/* ---------------- cenario e blocos ---------------- */

static int brick_px(int c) { return BRICK_X0 + c * (BRICK_W + 1); }
static int brick_py(int r) { return BRICK_Y0 + r * (BRICK_H + 1); }

static void draw_brick(int r, int c)
{
    int x = brick_px(c), y = brick_py(r);
    unsigned char hp = brick_hp[r * COLS + c];
    if (hp == 0) {
        rect_fast(x, y, BRICK_W, BRICK_H, COL_BLUE);
        return;
    }
    rect_fast(x, y, BRICK_W, BRICK_H, row_color[r]);
    /* brilho na borda de cima; bloco de 2 pancadas tem faixa
     * azul no meio (some depois da primeira pancada) */
    rect_fast(x, y, BRICK_W, 1, COL_YELLOW);
    if (hp >= 2)
        rect_fast(x + 1, y + 2, BRICK_W - 2, 1, COL_BLUE);
    else
        rect_fast(x + 1, y + BRICK_H - 1, BRICK_W - 2, 1,
                  COL_BLUE);
}

static void draw_walls(void)
{
    rect_fast(0, HUD_H, 128, 192 - HUD_H, COL_BLUE);
    rect_fast(0, HUD_H, WALL_L, 192 - HUD_H, COL_GREEN);
    rect_fast(WALL_R, HUD_H, 128 - WALL_R, 192 - HUD_H, COL_GREEN);
    rect_fast(0, HUD_H, 128, WALL_T - HUD_H, COL_GREEN);
    rect_fast(0, 188, 128, 4, COL_RED);   /* linha do fundo */
}

/* padrao da fase: 0 parede cheia, 1 xadrez, 2 piramide,
 * 3 colunas; fases seguintes repetem com mais blocos duros */
static int pattern_alive(int r, int c)
{
    int p = (phase - 1) % 4;
    if (p == 0)
        return 1;
    if (p == 1)
        return r == 0 || ((r + c) & 1) == 0;
    if (p == 2)
        return c >= r && c < COLS - r;
    return r < 2 || (c % 3) != 2;
}

static void setup_phase(void)
{
    int r, c;
    bricks_left = 0;
    speed_level = 0;
    paddle_w = phase >= 4 ? 16 : 20;
    for (r = 0; r < ROWS; r++)
        for (c = 0; c < COLS; c++) {
            unsigned char hp = 0;
            if (pattern_alive(r, c)) {
                hp = 1;
                if (phase >= 3 && r == 0)
                    hp = 2;
                if (phase >= 5 && r == 1)
                    hp = 2;
                bricks_left++;
            }
            brick_hp[r * COLS + c] = hp;
        }
    draw_walls();
    for (r = 0; r < ROWS; r++)
        for (c = 0; c < COLS; c++)
            if (brick_hp[r * COLS + c])
                draw_brick(r, c);
    draw_hud(1);
}

static void draw_paddle(void)
{
    rect_fast(paddle_x, PADDLE_Y, paddle_w, PADDLE_H, COL_GREEN);
    rect_fast(paddle_x, PADDLE_Y, paddle_w, 1, COL_YELLOW);
    rect_fast(paddle_x + paddle_w / 2 - 1, PADDLE_Y + 1, 2,
              PADDLE_H - 1, COL_YELLOW);
}

static void erase_paddle_at(int x)
{
    rect_fast(x, PADDLE_Y, paddle_w, PADDLE_H, COL_BLUE);
}

static void draw_ball(void)
{
    rect_fast(ball_x, ball_y, BALL_S, BALL_S, COL_YELLOW);
    plot(ball_x + 1, ball_y + 1, COL_RED);
}

/* apaga a bola na posicao antiga e redesenha os blocos vivos
 * que ela sobrepunha (o fundo ali nao e so azul) */
static void erase_ball_at(int x, int y)
{
    int r, c;
    rect_fast(x, y, BALL_S, BALL_S, COL_BLUE);
    if (y + BALL_S <= BRICK_Y0 ||
        y >= brick_py(ROWS - 1) + BRICK_H)
        return;
    for (r = 0; r < ROWS; r++)
        for (c = 0; c < COLS; c++) {
            int bx = brick_px(c), by = brick_py(r);
            if (brick_hp[r * COLS + c] &&
                x < bx + BRICK_W && x + BALL_S > bx &&
                y < by + BRICK_H && y + BALL_S > by)
                draw_brick(r, c);
        }
    if (x < WALL_L)
        rect_fast(0, y, WALL_L, BALL_S, COL_GREEN);
    if (x + BALL_S > WALL_R)
        rect_fast(WALL_R, y, 128 - WALL_R, BALL_S, COL_GREEN);
}

/* ---------------- fisica ---------------- */

/* velocidade-base da fase em 1/8 px por passo (~30 passos/s) */
static int base_speed(void)
{
    int s = 13 + phase * 2 + speed_level * 2;
    if (s > 30)
        s = 30;
    return s;
}

static void serve_ball(void)
{
    ball_state = 0;
    ball_vx = 0;
    ball_vy = 0;
    ball_fx = 0;
    ball_fy = 0;
    ball_x = paddle_x + paddle_w / 2 - 1;
    ball_y = PADDLE_Y - BALL_S;
}

static void launch_ball(void)
{
    int s = base_speed();
    ball_state = 1;
    serve_count++;
    ball_vx = (serve_count & 1) ? s / 3 : -s / 3;
    ball_vy = -s;
    sfx_start(1, 0);
}

static void add_score(int pts)
{
    score += (unsigned int)pts;
    if ((int)score >= next_extra) {
        next_extra += 1500;
        lives++;
        sfx_start(6, 0);
    }
}

/* bloco atingido na celula (r,c); devolve 1 se a fase acabou */
static int hit_brick(int r, int c)
{
    unsigned char *hp = &brick_hp[r * COLS + c];
    if (*hp >= 2) {
        (*hp)--;
        draw_brick(r, c);
        add_score(5);
        sfx_start(3, r);
        return 0;
    }
    *hp = 0;
    draw_brick(r, c);                   /* apaga o bloco */
    bricks_left--;
    bricks_broken++;
    add_score(row_points[r]);
    sfx_start(3, r);
    /* velocidade crescente: a cada 6 blocos, acelera */
    if (bricks_broken % 6 == 0 && speed_level < 6) {
        speed_level++;
        ball_vx = ball_vx * 9 / 8;
        ball_vy = ball_vy * 9 / 8;
        if (ball_vy > -8 && ball_vy < 8)
            ball_vy = ball_vy < 0 ? -8 : 8;
    }
    return bricks_left <= 0;
}

/* celula de bloco sob o retangulo da bola; -1 = nenhuma.
 * Devolve r*COLS+c da primeira celula viva sobreposta. */
static int brick_under_ball(void)
{
    int r, c;
    if (ball_y + BALL_S <= BRICK_Y0 ||
        ball_y >= brick_py(ROWS - 1) + BRICK_H)
        return -1;
    for (r = 0; r < ROWS; r++) {
        int by = brick_py(r);
        if (ball_y + BALL_S <= by || ball_y >= by + BRICK_H)
            continue;
        for (c = 0; c < COLS; c++) {
            int bx = brick_px(c);
            if (brick_hp[r * COLS + c] &&
                ball_x < bx + BRICK_W && ball_x + BALL_S > bx)
                return r * COLS + c;
        }
    }
    return -1;
}

/* quique na raquete: o angulo sai da zona do impacto
 * (-4..+4 do centro a borda); borda = saida bem inclinada */
static void paddle_bounce(void)
{
    int center = paddle_x + paddle_w / 2;
    int off = ball_x + 1 - center;
    int zone = off * 8 / paddle_w;      /* -4..+3 aprox. */
    int s = base_speed();
    int avx;
    if (zone < -4) zone = -4;
    if (zone > 4) zone = 4;
    ball_vx = zone * s / 5;
    avx = ball_vx < 0 ? -ball_vx : ball_vx;
    ball_vy = -(s - avx / 2);
    if (ball_vy > -8)
        ball_vy = -8;
    ball_y = PADDLE_Y - BALL_S;
    ball_fy = 0;
    paddle_hits++;
    sfx_start(1, 0);
}

/* um passo de fisica; devolve 0 segue, 1 perdeu a bola,
 * 2 limpou a fase */
static int step_ball(void)
{
    int cell;
    if (ball_state == 0) {              /* saque: segue a raquete */
        ball_x = paddle_x + paddle_w / 2 - 1;
        ball_y = PADDLE_Y - BALL_S;
        return 0;
    }
    ball_fx += ball_vx;
    ball_fy += ball_vy;
    /* eixo X, pixel a pixel */
    while (ball_fx >= 8 || ball_fx <= -8) {
        int dir = ball_fx >= 8 ? 1 : -1;
        ball_fx -= dir * 8;
        ball_x += dir;
        if (ball_x < WALL_L) {
            ball_x = WALL_L;
            ball_vx = -ball_vx;
            ball_fx = 0;
            wall_hits++;
            sfx_start(2, 0);
            break;
        }
        if (ball_x + BALL_S > WALL_R) {
            ball_x = WALL_R - BALL_S;
            ball_vx = -ball_vx;
            ball_fx = 0;
            wall_hits++;
            sfx_start(2, 0);
            break;
        }
        cell = brick_under_ball();
        if (cell >= 0) {
            ball_x -= dir;              /* volta e quica */
            ball_vx = -ball_vx;
            ball_fx = 0;
            if (hit_brick(cell / COLS, cell % COLS))
                return 2;
            break;
        }
    }
    /* eixo Y, pixel a pixel */
    while (ball_fy >= 8 || ball_fy <= -8) {
        int dir = ball_fy >= 8 ? 1 : -1;
        ball_fy -= dir * 8;
        ball_y += dir;
        if (ball_y < WALL_T) {
            ball_y = WALL_T;
            ball_vy = -ball_vy;
            ball_fy = 0;
            wall_hits++;
            sfx_start(2, 0);
            break;
        }
        if (dir > 0 && ball_y + BALL_S >= PADDLE_Y &&
            ball_y < PADDLE_Y + PADDLE_H &&
            ball_x + BALL_S > paddle_x &&
            ball_x < paddle_x + paddle_w) {
            paddle_bounce();
            break;
        }
        cell = brick_under_ball();
        if (cell >= 0) {
            ball_y -= dir;
            ball_vy = -ball_vy;
            ball_fy = 0;
            if (hit_brick(cell / COLS, cell % COLS))
                return 2;
            break;
        }
        if (ball_y > FLOOR_Y)
            return 1;                   /* perdeu a bola */
    }
    return 0;
}

static void move_paddle(int input)
{
    int old = paddle_x;
    if (input & MOVE_LEFT)
        paddle_x -= 3;
    if (input & MOVE_RIGHT)
        paddle_x += 3;
    if (paddle_x < WALL_L)
        paddle_x = WALL_L;
    if (paddle_x > WALL_R - paddle_w)
        paddle_x = WALL_R - paddle_w;
    if (paddle_x != old) {
        erase_paddle_at(old);
        draw_paddle();
    }
}

/* joga uma partida; devolve quando acabam as vidas */
static void play_game(void)
{
    int prev_input = 0xFFFF;
    unsigned int last_ticks = ticks;

    score = 0;
    lives = 3;
    phase = 1;
    bricks_broken = 0;
    paddle_hits = 0;
    wall_hits = 0;
    serve_count = 0;
    next_extra = 1500;
    paddle_x = 64 - 10;
    setup_phase();
    serve_ball();
    draw_paddle();
    draw_ball();

    while (lives > 0) {
        int input, dt, step, result = 0;
        int old_bx = ball_x, old_by = ball_y;
        unsigned int now = ticks;
        dt = (int)((now - last_ticks) / 12U);
        last_ticks = now;
        if (dt < 1) dt = 1;
        if (dt > 3) dt = 3;
        frame_no++;

        input = read_input();
        move_paddle(input);
        if (ball_state == 0 && (input & MOVE_FIRE) &&
            !(prev_input & MOVE_FIRE))
            launch_ball();
        prev_input = input;

        for (step = 0; step < dt && result == 0; step++)
            result = step_ball();

        if (ball_x != old_bx || ball_y != old_by) {
            erase_ball_at(old_bx, old_by);
            draw_ball();
        }
        /* a raquete pode ter sido apagada pela bola ao quicar */
        if (ball_y + BALL_S >= PADDLE_Y - 2)
            draw_paddle();
        draw_hud(0);
        sfx_tick(dt);

        if (result == 2) {              /* fase limpa! */
            phase++;
            sfx_start(5, 0);
            {
                int i;
                for (i = 0; i < 48; i++) {
                    sfx_tick(1);
                    frame_wait();
                    frame_no++;
                }
            }
            sound_off();
            paddle_x = 64 - paddle_w / 2;
            setup_phase();
            paddle_x = 64 - paddle_w / 2;
            serve_ball();
            draw_paddle();
            draw_ball();
            prev_input = 0xFFFF;
            last_ticks = ticks;
            continue;
        }
        if (result == 1) {              /* perdeu a bola */
            lives--;
            draw_hud(0);
            sfx_start(4, 0);
            {
                int i;
                for (i = 0; i < 36; i++) {
                    sfx_tick(1);
                    frame_wait();
                    frame_no++;
                }
            }
            sound_off();
            if (lives <= 0)
                return;
            erase_ball_at(ball_x, ball_y);
            paddle_x = 64 - paddle_w / 2;
            erase_paddle_at(paddle_x);
            draw_walls();
            {
                int r, c;
                for (r = 0; r < ROWS; r++)
                    for (c = 0; c < COLS; c++)
                        if (brick_hp[r * COLS + c])
                            draw_brick(r, c);
            }
            draw_hud(1);
            serve_ball();
            draw_paddle();
            draw_ball();
            prev_input = 0xFFFF;
            last_ticks = ticks;
            continue;
        }
        frame_wait();
    }
}

/* ---------------- titulo e fim de jogo -------------------------- */

static void draw_title(void)
{
    int r, c;
    phase = 1;
    score = 0;
    lives = 3;
    paddle_w = 20;
    paddle_x = 54;
    for (r = 0; r < ROWS; r++)
        for (c = 0; c < COLS; c++)
            brick_hp[r * COLS + c] = 1;
    bricks_left = ROWS * COLS;
    draw_walls();
    for (r = 0; r < ROWS; r++)
        for (c = 0; c < COLS; c++)
            draw_brick(r, c);
    draw_hud(1);
    rect_fast(14, 74, 100, 30, COL_BLUE);
    draw_text_c(78, "BREAK OUT", COL_RED, 3);
    draw_text_c(76, "BREAK OUT", COL_YELLOW, 3);
    draw_text_c(94, "MC-1000", COL_GREEN, 1);
    ball_x = 62;
    ball_y = 130;
    draw_ball();
    draw_paddle();
    draw_text_c(118, "QUEBRE TODOS OS BLOCOS", COL_YELLOW, 1);
    draw_text_c(140, "O P MOVE  M LANCA", COL_GREEN, 1);
    draw_text_c(150, "BORDA DA RAQUETE INCLINA", COL_GREEN, 1);
    draw_text_c(164, "MARCELO COELHO SILVA", COL_YELLOW, 1);
    if (hi_score > 0) {
        draw_text(30, 182, "RECORDE", COL_GREEN, 1);
        draw_num(62, 182, hi_score, 5, COL_YELLOW);
    }
}

static void title_screen(void)
{
    int input, prev = 0xFFFF;
    draw_title();
    for (;;) {
        input = read_input();
        if ((input & MOVE_FIRE) && !(prev & MOVE_FIRE)) {
            control_joystick_mode = 0;
            if (input_fire_joy && !input_fire_key)
                control_joystick_mode = 1;
            return;
        }
        prev = input;
        frame_wait();
        frame_no++;
        if ((frame_no & 15) == 0) {
            rect_fast(8, 182, 112, 7, COL_BLUE);
            if ((frame_no >> 4) & 1)
                draw_text_c(183, "M TECLADO - FOGO JOYSTICK",
                            COL_YELLOW, 1);
            else if (hi_score > 0) {
                draw_text(30, 183, "RECORDE", COL_GREEN, 1);
                draw_num(62, 183, hi_score, 5, COL_YELLOW);
            }
        }
    }
}

static void game_over_screen(void)
{
    int input, prev = 0xFFFF;
    rect_fast(14, 62, 100, 72, COL_GREEN);
    rect_fast(16, 64, 96, 68, COL_BLUE);
    draw_text_c(72, "FIM DE JOGO", COL_RED, 2);
    draw_text_c(70, "FIM DE JOGO", COL_YELLOW, 2);
    draw_text(30, 92, "PONTOS", COL_GREEN, 1);
    draw_num(58, 92, score, 5, COL_YELLOW);
    draw_text(30, 102, "FASE", COL_GREEN, 1);
    draw_num(58, 102, (unsigned int)phase, 2, COL_YELLOW);
    draw_text(30, 112, "RECORDE", COL_GREEN, 1);
    draw_num(58, 112, hi_score, 5, COL_YELLOW);
    draw_text_c(124, "FOGO VOLTA", COL_GREEN, 1);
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
