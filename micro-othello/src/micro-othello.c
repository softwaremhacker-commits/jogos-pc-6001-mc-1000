/*
 * MICRO OTHELLO MC-1000 - conversao para o CCE MC-1000
 * -----------------------------------------------------
 * Sequencia 07 do conjunto "Jogos PC 6001 - MC 1000", pedido de
 * Marcelo Coelho Silva em 2026-12-18. Inspirado no Micro Othello
 * (AX-3, ASCII, 1982, NEC PC-6001 Mode 1): Othello/Reversi 8x8
 * contra o computador. Implementacao ORIGINAL, escrita do zero
 * em C (z88dk, alvo +mc1000): nenhum codigo, grafico, som ou
 * texto do original foi copiado; tabuleiro, pecas, cursor, IA e
 * sons sao novos, feitos para o hardware do MC-1000.
 * Preparado pelo Dr. Marcelo Coelho Silva, advogado OAB-ES 28266.
 *
 * Motor reaproveitado dos portes anteriores (Freeway/H.E.R.O./
 * Pitfall! MC-1000, provados no MAME4droid do Marcelo):
 *  - Modo de jogo do MC-1000: fita principal -subtype=gaming
 *    (TLOAD, origem 0x0100, entrada 0x0200), pagina de variaveis
 *    0x0100-0x01FF reinicializada na partida, placar espelhado em
 *    MC_SCOREA/MC_SCOREB e IRQ da ROM NAO encadeada.
 *  - MC6847 em CG6: 128x192, 4 cores, VRAM em 0x8000, porta
 *    0x80 = 0x98 (CSS=0: verde/amarelo/azul/vermelho). CSS=0 e o
 *    certo aqui: verde e o feltro classico do tabuleiro, amarelo
 *    sao as pecas claras (voce), azul as pecas escuras (CPU) e
 *    vermelho marca cursor, jogadas validas e ultima jogada.
 *    O CSS=1 (buff/ciano/magenta/laranja) tiraria o verde, a cor
 *    que define um tabuleiro de Othello.
 *  - Desenho incremental: tabuleiro desenhado uma vez; depois so
 *    a casa que muda (cursor, peca colocada/virada, dica) e o HUD
 *    quando a contagem muda. Nada de apagar a tela toda.
 *  - AY-3-8910 direto, reg7 reescrito a cada varredura da matriz.
 *  - Joystick 1 em paralelo a linha Y1 (sobe=I, desce=Q,
 *    esquerda=Y, direita=1, fogo=9). Quem comeca escolhe o modo:
 *    fogo = joystick (Q desce); M/espaco = teclado (Q sobe,
 *    A desce, O/P lados, M/espaco coloca a peca).
 *  - IRQ propria de 368 Hz so contando ticks.
 *
 * Regras: tabuleiro 8x8, 4 pecas centrais, voce (amarelo) comeca.
 * Coloque uma peca de modo a cercar pecas da CPU em linha reta
 * (horizontal, vertical ou diagonal); as cercadas viram suas.
 * As casas validas sao marcadas com ponto vermelho. Sem jogada
 * valida, a vez passa. No fim, quem tiver mais pecas vence.
 * IA em 3 niveis: 1 facil (gananciosa e distraida), 2 medio
 * (avaliacao posicional classica), 3 dificil (posicional +
 * mobilidade, olhando a melhor resposta do jogador, 2 lances).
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

#define CELL        13
#define BOARD_X     16
#define BOARD_Y     30
#define EMPTY       0
#define PLAYER      1
#define CPU         2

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
    {'J', {1,1,1,5,2}}, {'K', {5,6,4,6,5}}, {'L', {4,4,4,4,7}},
    {'M', {5,7,7,5,5}}, {'N', {5,7,7,7,5}}, {'O', {2,5,5,5,2}},
    {'P', {6,5,6,4,4}}, {'Q', {2,5,5,6,3}}, {'R', {6,5,6,5,5}},
    {'S', {3,4,2,1,6}}, {'T', {7,2,2,2,2}}, {'U', {5,5,5,5,7}},
    {'V', {5,5,5,5,2}}, {'W', {5,5,7,7,5}}, {'X', {5,5,2,5,5}},
    {'Y', {5,5,2,2,2}}, {'Z', {7,1,2,4,7}},
    {'-', {0,0,7,0,0}}, {'!', {2,2,2,0,2}}, {':', {0,2,0,2,0}},
    {'.', {0,0,0,0,2}}, {'/', {1,1,2,4,4}}, {'+', {0,2,7,2,0}},
    {'=', {0,7,0,7,0}}, {'<', {1,2,4,2,1}}, {'>', {4,2,1,2,4}},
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

/* ---------------- som (AY-3-8910) ----------------
 * Canal A: efeitos. Ruido no canal C: batida da peca.
 * Mixer 0x5C: IOA saida (bit6=1), IOB entrada (bit7=0), tom A
 * ligado, tons B/C desligados, ruido so no C. A varredura da
 * matriz reescreve este mesmo valor no reg7. */

static int sfx_frames;
static int sfx_kind; /*1 cursor 2 coloca 3 vira 4 invalida
                        5 passa 6 vitoria 7 derrota 8 empate*/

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
    ay_write(7, 0x5C);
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
    sfx_frames = (kind == 1) ? 4 : (kind == 2) ? 8 :
                 (kind == 3) ? 6 : (kind == 4) ? 18 :
                 (kind == 5) ? 30 : 70;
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
        ay_tone(0, 500, 7);                     /* cursor */
    } else if (sfx_kind == 2) {
        ay_noise(4, 11);                        /* coloca */
        ay_tone(0, 220, 10);
    } else if (sfx_kind == 3) {
        ay_tone(0, 340 - sfx_frames * 30, 9);   /* vira */
    } else if (sfx_kind == 4) {
        ay_tone(0, 900, 11);                    /* invalida */
    } else if (sfx_kind == 5) {
        ay_tone(0, 300 + (30 - sfx_frames) * 12, 10); /* passa */
    } else if (sfx_kind == 6) {
        ay_tone(0, 255 - ((70 - sfx_frames) / 14) * 36, 11);
    } else if (sfx_kind == 7) {
        ay_tone(0, 200 + ((70 - sfx_frames) / 14) * 45, 11);
    } else {
        ay_tone(0, 320, 10);                    /* empate */
    }
}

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


/* ---------------- estado exposto (smoke test le pelo .map) --- */
unsigned char board[64];        /* 0 vazio, 1 voce, 2 CPU */
int cursor_x, cursor_y;
int player_count, cpu_count;
int level;                      /* 1 facil, 2 medio, 3 dificil */
int turn;                       /* 1 voce, 2 CPU, 0 fim */
int game_state;                 /* 0 titulo, 1 jogando, 2 fim */
int moves_made;
int passes_count;
int invalid_count;
int valid_count;                /* jogadas validas de quem joga */
int last_x, last_y;             /* ultima peca colocada (-1 nenhuma) */
int winner;                     /* 0 empate, 1 voce, 2 CPU */
int cpu_moves;                  /* jogadas ja feitas pela CPU */

static int frame_no;
static unsigned int rng_state;
static int message_kind;        /* 0 nenhuma, 1 sua vez, 2 CPU,
                                   3 voce passa, 4 CPU passa,
                                   5 invalida, 6 fim */
static int message_timer;
static int hud_dirty;

static unsigned int rnd(void)
{
    rng_state = rng_state * 25173U + 13849U;
    return (rng_state >> 8) & 0xFF;
}

/* ---------------- regras do Othello ---------------- */

static const signed char dir_x[8] = {1,-1,0,0,1,1,-1,-1};
static const signed char dir_y[8] = {0,0,1,-1,1,-1,1,-1};

/* quantas pecas viram se color jogar em (x,y); 0 = invalida */
static int flip_count(const unsigned char *b, int x, int y,
                      int color)
{
    int d, total = 0;
    int other = (color == PLAYER) ? CPU : PLAYER;
    if (b[y * 8 + x] != EMPTY)
        return 0;
    for (d = 0; d < 8; d++) {
        int nx = x + dir_x[d];
        int ny = y + dir_y[d];
        int run = 0;
        while (nx >= 0 && nx < 8 && ny >= 0 && ny < 8 &&
               b[ny * 8 + nx] == other) {
            run++;
            nx += dir_x[d];
            ny += dir_y[d];
        }
        if (run > 0 && nx >= 0 && nx < 8 && ny >= 0 && ny < 8 &&
            b[ny * 8 + nx] == color)
            total += run;
    }
    return total;
}

/* coloca a peca e vira as cercadas; lista as viradas (indices)
 * em flips[] se flips != NULL; devolve quantas viraram */
static int apply_move(unsigned char *b, int x, int y, int color,
                      unsigned char *flips)
{
    int d, total = 0;
    int other = (color == PLAYER) ? CPU : PLAYER;
    b[y * 8 + x] = (unsigned char)color;
    for (d = 0; d < 8; d++) {
        int nx = x + dir_x[d];
        int ny = y + dir_y[d];
        int run = 0;
        while (nx >= 0 && nx < 8 && ny >= 0 && ny < 8 &&
               b[ny * 8 + nx] == other) {
            run++;
            nx += dir_x[d];
            ny += dir_y[d];
        }
        if (run > 0 && nx >= 0 && nx < 8 && ny >= 0 && ny < 8 &&
            b[ny * 8 + nx] == color) {
            int i, fx = x, fy = y;
            for (i = 0; i < run; i++) {
                fx += dir_x[d];
                fy += dir_y[d];
                b[fy * 8 + fx] = (unsigned char)color;
                if (flips != NULL)
                    flips[total] = (unsigned char)(fy * 8 + fx);
                total++;
            }
        }
    }
    return total;
}

/* lista as casas validas de color em out[] (indices); devolve n */
static int valid_moves(const unsigned char *b, int color,
                       unsigned char *out)
{
    int i, n = 0;
    int other = (color == PLAYER) ? CPU : PLAYER;
    for (i = 0; i < 64; i++) {
        int x, y, d, adj = 0;
        if (b[i] != EMPTY)
            continue;
        x = i & 7;
        y = i >> 3;
        /* so pode cercar quem esta ao lado de peca adversaria */
        for (d = 0; d < 8 && !adj; d++) {
            int nx = x + dir_x[d];
            int ny = y + dir_y[d];
            if (nx >= 0 && nx < 8 && ny >= 0 && ny < 8 &&
                b[ny * 8 + nx] == other)
                adj = 1;
        }
        if (adj && flip_count(b, x, y, color) > 0) {
            if (out != NULL)
                out[n] = (unsigned char)i;
            n++;
        }
    }
    return n;
}

static void recount(void)
{
    int i, p = 0, c = 0;
    for (i = 0; i < 64; i++) {
        if (board[i] == PLAYER) p++;
        else if (board[i] == CPU) c++;
    }
    if (p != player_count || c != cpu_count)
        hud_dirty = 1;
    player_count = p;
    cpu_count = c;
    /* placar espelhado nas variaveis do modo de jogo */
    *(volatile unsigned char *)0x0123 = (unsigned char)p;
    *(volatile unsigned char *)0x0124 = (unsigned char)c;
}

/* ---------------- IA ----------------
 * Avaliacao posicional classica: cantos valem muito, casas ao
 * lado do canto vazio (C e X) valem pouco. Nivel 1 joga pelo
 * numero de pecas viradas com distração; nivel 2 usa a tabela;
 * nivel 3 soma mobilidade e olha a melhor resposta do jogador. */

static const signed char weight[64] = {
    120,-20, 20,  5,  5, 20,-20,120,
    -20,-40, -5, -5, -5, -5,-40,-20,
     20, -5, 15,  3,  3, 15, -5, 20,
      5, -5,  3,  3,  3,  3, -5,  5,
      5, -5,  3,  3,  3,  3, -5,  5,
     20, -5, 15,  3,  3, 15, -5, 20,
    -20,-40, -5, -5, -5, -5,-40,-20,
    120,-20, 20,  5,  5, 20,-20,120
};

static int evaluate(const unsigned char *b)
{
    /* positivo = bom para a CPU */
    int i, score = 0, empties = 0;
    for (i = 0; i < 64; i++) {
        if (b[i] == CPU) score += weight[i];
        else if (b[i] == PLAYER) score -= weight[i];
        else empties++;
    }
    if (empties <= 12) {
        /* reta final: contar pecas passa a mandar */
        int diff = 0;
        for (i = 0; i < 64; i++) {
            if (b[i] == CPU) diff++;
            else if (b[i] == PLAYER) diff--;
        }
        score += diff * 10;
    }
    return score;
}

static int cpu_choose(void)
{
    unsigned char moves[32];
    int n = valid_moves(board, CPU, moves);
    int i, best = -30000, best_move = -1;
    if (n == 0)
        return -1;
    for (i = 0; i < n; i++) {
        int idx = moves[i];
        int x = idx & 7, y = idx >> 3;
        int score;
        if (level == 1) {
            /* gananciosa e distraida: vira muito, pensa pouco */
            score = flip_count(board, x, y, CPU) * 10 +
                    (int)(rnd() & 31) + weight[idx] / 4;
        } else {
            unsigned char copy[64];
            memcpy(copy, board, 64);
            apply_move(copy, x, y, CPU, NULL);
            score = evaluate(copy);
            if (level >= 3) {
                unsigned char reply[32];
                int rn = valid_moves(copy, PLAYER, reply);
                int j, worst = 30000;
                /* mobilidade: deixar o jogador sem opcoes e bom */
                score -= rn * 6;
                score += valid_moves(copy, CPU, NULL) * 3;
                if (rn == 0) {
                    score += 40;    /* jogador passa a vez */
                } else {
                    for (j = 0; j < rn; j++) {
                        unsigned char copy2[64];
                        int s2;
                        memcpy(copy2, copy, 64);
                        apply_move(copy2, reply[j] & 7,
                                   reply[j] >> 3, PLAYER, NULL);
                        s2 = evaluate(copy2);
                        if (s2 < worst)
                            worst = s2;
                    }
                    score = worst;
                }
            }
        }
        if (score > best) {
            best = score;
            best_move = idx;
        }
    }
    return best_move;
}

/* ---------------- desenho incremental ----------------
 * Tabuleiro verde (feltro classico) com grade azul, pecas
 * amarelas (voce) e azuis (CPU), ponto vermelho nas casas
 * validas e na ultima jogada, moldura vermelha piscando no
 * cursor. So a casa que muda e redesenhada. */

static const unsigned char disc_row[11][2] = {
    {4,5},{2,9},{1,11},{1,11},{1,11},{1,11},
    {1,11},{1,11},{1,11},{2,9},{4,5}
};

static void draw_disc(int px, int py, unsigned char c,
                      unsigned char shine)
{
    int r;
    for (r = 0; r < 11; r++)
        rect_fast(px + disc_row[r][0], py + 1 + r,
                  disc_row[r][1], 1, c);
    rect_fast(px + 4, py + 3, 3, 2, shine);     /* brilho */
}

static int cursor_shown;
static unsigned char hint_mask[64];

static void draw_cell(int x, int y)
{
    int px = BOARD_X + x * CELL;
    int py = BOARD_Y + y * CELL;
    unsigned char cell = board[y * 8 + x];
    rect_fast(px, py, CELL, CELL, COL_GREEN);
    rect_fast(px + CELL - 1, py, 1, CELL, COL_BLUE);
    rect_fast(px, py + CELL - 1, CELL, 1, COL_BLUE);
    if (cell == PLAYER)
        draw_disc(px, py, COL_YELLOW, COL_RED);
    else if (cell == CPU)
        draw_disc(px, py, COL_BLUE, COL_YELLOW);
    else if (game_state == 1 && turn == PLAYER &&
             hint_mask[y * 8 + x])
        rect_fast(px + 5, py + 5, 3, 3, COL_RED);   /* dica */
    if (x == last_x && y == last_y && cell != EMPTY)
        rect_fast(px + 5, py + 5, 3, 3, COL_RED);   /* ultima */
    if (game_state == 1 && turn == PLAYER && cursor_shown &&
        x == cursor_x && y == cursor_y) {
        /* moldura do cursor: cantos vermelhos */
        rect_fast(px + 1, py + 1, 4, 2, COL_RED);
        rect_fast(px + 1, py + 1, 2, 4, COL_RED);
        rect_fast(px + 8, py + 1, 4, 2, COL_RED);
        rect_fast(px + 10, py + 1, 2, 4, COL_RED);
        rect_fast(px + 1, py + 10, 4, 2, COL_RED);
        rect_fast(px + 1, py + 8, 2, 4, COL_RED);
        rect_fast(px + 8, py + 10, 4, 2, COL_RED);
        rect_fast(px + 10, py + 8, 2, 4, COL_RED);
    }
}

static void draw_all_cells(void)
{
    int x, y;
    for (y = 0; y < 8; y++)
        for (x = 0; x < 8; x++)
            draw_cell(x, y);
}

/* recalcula as dicas da vez do jogador e redesenha so as casas
 * cuja dica mudou (desenho incremental) */
static void update_hints(void)
{
    unsigned char moves[32];
    int i, n = 0;
    if (game_state == 1 && turn == PLAYER)
        n = valid_moves(board, PLAYER, moves);
    for (i = 0; i < 64; i++) {
        int want = 0, j;
        for (j = 0; j < n; j++)
            if (moves[j] == i)
                want = 1;
        if (hint_mask[i] != want) {
            hint_mask[i] = (unsigned char)want;
            draw_cell(i & 7, i >> 3);
        }
    }
    if (turn == PLAYER)
        valid_count = n;
}

static const char *message_text(void)
{
    switch (message_kind) {
    case 1: return "SUA VEZ - COLOQUE A PECA";
    case 2: return "VEZ DA CPU";
    case 3: return "SEM JOGADA - VOCE PASSA";
    case 4: return "SEM JOGADA - CPU PASSA";
    case 5: return "JOGADA INVALIDA";
    case 6: return "FIM DE JOGO";
    default: return "";
    }
}

static void draw_hud(void)
{
    rect_fast(0, 0, 128, 20, COL_BLUE);
    rect_fast(4, 5, 9, 9, COL_YELLOW);
    draw_text(16, 7, "VOCE", COL_YELLOW, 1);
    draw_num(34, 7, (unsigned int)player_count, 2, COL_YELLOW);
    draw_text(52, 7, "NIVEL", COL_GREEN, 1);
    draw_num(74, 7, (unsigned int)level, 1, COL_GREEN);
    rect_fast(88, 5, 9, 9, COL_YELLOW);
    rect_fast(89, 6, 7, 7, COL_BLUE);
    draw_text(100, 7, "CPU", COL_YELLOW, 1);
    draw_num(114, 7, (unsigned int)cpu_count, 2, COL_YELLOW);
    rect_fast(0, 139, 128, 13, COL_BLUE);
    draw_text_c(143, message_text(),
                message_kind == 5 ? COL_RED : COL_YELLOW, 1);
    hud_dirty = 0;
}

static void set_message(int kind)
{
    if (message_kind != kind) {
        message_kind = kind;
        hud_dirty = 1;
    }
}

static void draw_board_full(void)
{
    int i;
    char buf[2];
    rect_fast(0, 0, 128, 192, COL_BLUE);
    /* moldura amarela do tabuleiro */
    rect_fast(BOARD_X - 3, BOARD_Y - 3, 8 * CELL + 5,
              8 * CELL + 5, COL_YELLOW);
    rect_fast(BOARD_X - 1, BOARD_Y - 1, 8 * CELL + 1,
              8 * CELL + 1, COL_GREEN);
    buf[1] = 0;
    for (i = 0; i < 8; i++) {
        buf[0] = (char)('A' + i);
        draw_text(BOARD_X + i * CELL + 5, BOARD_Y - 10, buf,
                  COL_GREEN, 1);
        buf[0] = (char)('1' + i);
        draw_text(BOARD_X - 10, BOARD_Y + i * CELL + 4, buf,
                  COL_GREEN, 1);
    }
    draw_all_cells();
    draw_hud();
    if (control_joystick_mode)
        draw_text_c(156, "JOYSTICK MOVE - FOGO COLOCA",
                    COL_GREEN, 1);
    else
        draw_text_c(156, "O P Q A MOVE - M COLOCA", COL_GREEN, 1);
    draw_text_c(166, "PONTO VERMELHO = CASA VALIDA", COL_GREEN, 1);
    draw_text_c(182, "MARCELO COELHO SILVA", COL_YELLOW, 1);
}

/* ---------------- fluxo da partida ---------------- */

static unsigned char anim_flips[32];
static int anim_n, anim_i, anim_color, anim_timer, animating;
static int cpu_timer;
static int pass_timer, pass_to;
static int hold_dir, hold_frames;

static void start_move(int idx, int color)
{
    int other = (color == PLAYER) ? CPU : PLAYER;
    int i;
    anim_n = apply_move(board, idx & 7, idx >> 3, color,
                        anim_flips);
    /* volta as viradas no tabuleiro: a animacao as vira de novo,
     * uma a uma, redesenhando so a casa que muda */
    for (i = 0; i < anim_n; i++)
        board[anim_flips[i]] = (unsigned char)other;
    last_x = idx & 7;
    last_y = idx >> 3;
    anim_i = 0;
    anim_color = color;
    anim_timer = 7;
    animating = 1;
    if (color == PLAYER)
        moves_made++;
    else
        cpu_moves++;
    draw_cell(last_x, last_y);
    /* apaga as dicas enquanto a peca vira e a CPU joga */
    for (i = 0; i < 64; i++)
        if (hint_mask[i]) {
            hint_mask[i] = 0;
            if (i != idx)
                draw_cell(i & 7, i >> 3);
        }
    recount();
    hud_dirty = 1;
    sfx_start(2);
}

static int finish_game(void)
{
    recount();
    turn = 0;
    game_state = 2;
    valid_count = 0;
    winner = (player_count > cpu_count) ? PLAYER :
             (cpu_count > player_count) ? CPU : 0;
    set_message(6);
    update_hints();             /* sem dicas */
    draw_cell(cursor_x, cursor_y);
    draw_hud();
    sfx_start(winner == PLAYER ? 6 : winner == CPU ? 7 : 8);
    return 1;
}

/* depois de trocar a vez (ou a cada quadro, para tabuleiro
 * alterado de fora): sem jogada valida, passa; ninguem joga, fim.
 * Devolve 1 se a partida acabou. */
static int check_pass_or_end(void)
{
    int mine, theirs;
    if (animating || pass_timer > 0 || game_state != 1)
        return 0;
    mine = valid_moves(board, turn, NULL);
    valid_count = mine;
    if (mine > 0)
        return 0;
    theirs = valid_moves(board, turn == PLAYER ? CPU : PLAYER,
                         NULL);
    if (theirs == 0)
        return finish_game();
    passes_count++;
    set_message(turn == PLAYER ? 3 : 4);
    draw_hud();
    sfx_start(5);
    pass_to = (turn == PLAYER) ? CPU : PLAYER;
    pass_timer = 50;            /* ~1,6 s lendo o aviso */
    return 0;
}

static void switch_turn(void)
{
    turn = (turn == PLAYER) ? CPU : PLAYER;
    cpu_timer = 26;             /* CPU "pensa" ~0,9 s */
    set_message(turn == PLAYER ? 1 : 2);
    update_hints();             /* dicas so na vez do jogador */
    draw_cell(cursor_x, cursor_y);
    hud_dirty = 1;
}

static int play_game(void)
{
    int prev_input = 0xFFFF;
    int prev_blink = 1;

    memset(board, 0, sizeof(board));
    board[3 * 8 + 3] = PLAYER;
    board[4 * 8 + 4] = PLAYER;
    board[3 * 8 + 4] = CPU;
    board[4 * 8 + 3] = CPU;
    cursor_x = 2;
    cursor_y = 4;
    cursor_shown = 1;
    turn = PLAYER;
    game_state = 1;
    moves_made = 0;
    cpu_moves = 0;
    passes_count = 0;
    invalid_count = 0;
    last_x = -1;
    last_y = -1;
    winner = 0;
    animating = 0;
    pass_timer = 0;
    hold_dir = 0;
    hold_frames = 0;
    message_kind = 0;
    message_timer = 0;
    rng_state = (unsigned int)(ticks * 7U + 12345U);
    recount();
    memset(hint_mask, 0, sizeof(hint_mask));
    {
        unsigned char moves[32];
        int i;
        valid_count = valid_moves(board, PLAYER, moves);
        for (i = 0; i < valid_count; i++)
            hint_mask[moves[i]] = 1;
    }
    set_message(1);
    draw_board_full();

    for (;;) {
        int input = read_input();
        int edge = input & ~prev_input;
        int blink;
        prev_input = input;
        frame_no++;
        if ((frame_no & 31) == 0)
            recount();

        if (message_timer > 0 && --message_timer == 0 &&
            message_kind == 5)
            set_message(turn == PLAYER ? 1 : 2);

        if (animating) {
            if (--anim_timer <= 0) {
                if (anim_i < anim_n) {
                    int idx = anim_flips[anim_i++];
                    board[idx] = (unsigned char)anim_color;
                    draw_cell(idx & 7, idx >> 3);
                    recount();
                    sfx_start(3);
                    anim_timer = 5;
                } else {
                    animating = 0;
                    switch_turn();
                    if (check_pass_or_end())
                        return winner;
                }
            }
        } else if (pass_timer > 0) {
            if (--pass_timer == 0) {
                turn = pass_to;
                cpu_timer = 26;
                set_message(turn == PLAYER ? 1 : 2);
                update_hints();
                draw_cell(cursor_x, cursor_y);
                hud_dirty = 1;
                if (check_pass_or_end())
                    return winner;
            }
        } else if ((frame_no & 31) == 0 && check_pass_or_end()) {
            return winner;
        } else if (turn == CPU) {
            if (--cpu_timer <= 0) {
                int idx = cpu_choose();
                if (idx >= 0)
                    start_move(idx, CPU);
                else
                    cpu_timer = 10;   /* check_pass trata */
            }
        } else {
            /* vez do jogador: cursor com repeticao ao segurar */
            int dir = input & (MOVE_LEFT | MOVE_RIGHT |
                               MOVE_UP | MOVE_DOWN);
            int step = 0;
            if (dir != 0 && dir == hold_dir) {
                hold_frames++;
                if (hold_frames > 14 && (hold_frames & 3) == 0)
                    step = dir;
            } else {
                hold_dir = dir;
                hold_frames = 0;
                step = edge & (MOVE_LEFT | MOVE_RIGHT |
                               MOVE_UP | MOVE_DOWN);
            }
            if (step != 0) {
                int ox = cursor_x, oy = cursor_y;
                if (step & MOVE_LEFT) cursor_x--;
                if (step & MOVE_RIGHT) cursor_x++;
                if (step & MOVE_UP) cursor_y--;
                if (step & MOVE_DOWN) cursor_y++;
                if (cursor_x < 0) cursor_x = 0;
                if (cursor_x > 7) cursor_x = 7;
                if (cursor_y < 0) cursor_y = 0;
                if (cursor_y > 7) cursor_y = 7;
                if (cursor_x != ox || cursor_y != oy) {
                    cursor_shown = 1;
                    prev_blink = 1;
                    draw_cell(ox, oy);
                    draw_cell(cursor_x, cursor_y);
                    sfx_start(1);
                }
            }
            if (edge & MOVE_FIRE) {
                if (flip_count(board, cursor_x, cursor_y,
                               PLAYER) > 0) {
                    start_move(cursor_y * 8 + cursor_x, PLAYER);
                } else {
                    invalid_count++;
                    set_message(5);
                    message_timer = 45;
                    sfx_start(4);
                }
            }
        }

        blink = ((frame_no >> 4) & 1) == 0;
        if (blink != prev_blink) {
            prev_blink = blink;
            cursor_shown = blink;
            if (game_state == 1 && turn == PLAYER && !animating)
                draw_cell(cursor_x, cursor_y);
        }
        if (hud_dirty)
            draw_hud();
        sfx_tick(1);
        frame_wait();
    }
}

/* ---------------- titulo e fim de jogo ---------------- */

static const char *level_name(void)
{
    return level == 1 ? "FACIL" : level == 2 ? "MEDIO" : "DIFICIL";
}

static void draw_level_line(void)
{
    char buf[24];
    int i = 0;
    const char *s = "< NIVEL ";
    while (*s) buf[i++] = *s++;
    buf[i++] = (char)('0' + level);
    buf[i++] = ' ';
    s = level_name();
    while (*s) buf[i++] = *s++;
    buf[i++] = ' ';
    buf[i++] = '>';
    buf[i] = 0;
    rect_fast(0, 132, 128, 11, COL_BLUE);
    draw_text_c(135, buf, COL_YELLOW, 1);
}

static void draw_title(void)
{
    int x, y;
    rect_fast(0, 0, 128, 192, COL_BLUE);
    draw_text_c(10, "MICRO", COL_RED, 3);
    draw_text_c(8, "MICRO", COL_YELLOW, 3);
    draw_text_c(28, "OTHELLO", COL_RED, 3);
    draw_text_c(26, "OTHELLO", COL_YELLOW, 3);
    draw_text_c(46, "MC-1000", COL_GREEN, 2);
    /* tabuleirinho decorativo com a posicao inicial */
    rect_fast(30, 60, 68, 68, COL_YELLOW);
    rect_fast(32, 62, 64, 64, COL_GREEN);
    for (y = 0; y < 8; y++)
        for (x = 0; x < 8; x++) {
            rect_fast(32 + x * 8 + 7, 62 + y * 8, 1, 8, COL_BLUE);
            rect_fast(32 + x * 8, 62 + y * 8 + 7, 8, 1, COL_BLUE);
        }
    rect_fast(32 + 3 * 8 + 1, 62 + 3 * 8 + 1, 6, 6, COL_YELLOW);
    rect_fast(32 + 4 * 8 + 1, 62 + 4 * 8 + 1, 6, 6, COL_YELLOW);
    rect_fast(32 + 4 * 8 + 1, 62 + 3 * 8 + 1, 6, 6, COL_BLUE);
    rect_fast(32 + 3 * 8 + 1, 62 + 4 * 8 + 1, 6, 6, COL_BLUE);
    draw_level_line();
    draw_text_c(148, "O P MUDA O NIVEL", COL_GREEN, 1);
    draw_text_c(172, "MARCELO COELHO SILVA", COL_YELLOW, 1);
    draw_text_c(182, "OAB-ES 28266", COL_GREEN, 1);
}

static void title_screen(void)
{
    int prev = 0xFFFF;
    game_state = 0;
    turn = 0;
    draw_title();
    for (;;) {
        int input = read_input();
        int edge = input & ~prev;
        prev = input;
        frame_no++;
        if (edge & MOVE_LEFT) {
            level = level > 1 ? level - 1 : 3;
            draw_level_line();
            sfx_start(1);
        }
        if (edge & MOVE_RIGHT) {
            level = level < 3 ? level + 1 : 1;
            draw_level_line();
            sfx_start(1);
        }
        if ((input & MOVE_FIRE) && edge & MOVE_FIRE) {
            control_joystick_mode =
                input_fire_joy && !input_fire_key;
            sound_off();
            return;
        }
        if ((frame_no & 15) == 0) {
            rect_fast(0, 158, 128, 9, COL_BLUE);
            if ((frame_no >> 4) & 1)
                draw_text_c(160, "M TECLADO - FOGO JOYSTICK",
                            COL_YELLOW, 1);
        }
        sfx_tick(1);
        frame_wait();
    }
}

static void game_over_screen(void)
{
    int prev = 0xFFFF;
    rect_fast(12, 66, 104, 62, COL_YELLOW);
    rect_fast(14, 68, 100, 58, COL_BLUE);
    if (winner == PLAYER) {
        draw_text_c(76, "VOCE VENCEU!", COL_RED, 2);
        draw_text_c(74, "VOCE VENCEU!", COL_YELLOW, 2);
    } else if (winner == CPU) {
        draw_text_c(76, "CPU VENCEU", COL_RED, 2);
        draw_text_c(74, "CPU VENCEU", COL_GREEN, 2);
    } else {
        draw_text_c(76, "EMPATE", COL_RED, 2);
        draw_text_c(74, "EMPATE", COL_YELLOW, 2);
    }
    draw_text(28, 96, "VOCE", COL_YELLOW, 1);
    draw_num(46, 96, (unsigned int)player_count, 2, COL_YELLOW);
    draw_text(60, 96, "X", COL_GREEN, 1);
    draw_num(70, 96, (unsigned int)cpu_count, 2, COL_YELLOW);
    draw_text(82, 96, "CPU", COL_YELLOW, 1);
    draw_text_c(112, "FOGO VOLTA AO TITULO", COL_GREEN, 1);
    for (;;) {
        int input = read_input();
        int edge = input & ~prev;
        prev = input;
        frame_no++;
        if (edge & MOVE_FIRE) {
            sound_off();
            return;
        }
        sfx_tick(1);
        frame_wait();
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
    volatile unsigned char *page =
        (volatile unsigned char *)0x0100;
    for (i = 0; i < 256; i++)
        page[i] = 0xFF;         /* musica/shape/etc. desligados */
    *MC_PLAY = 0x01;
    *MC_PLAYMX = 0x01;
    *MC_HEAD = 0x00;
    *MC_RCRDPT = 0x010B;
    for (i = 0; i < 16; i++)
        MC_RECORD[i] = 0;
    for (i = 0; i < 4; i++)
        MC_KEY0[i] = 0xFF;
    *MC_JOB = 0xC9;             /* RET */
    *MC_SCOREA = 0;
    *MC_SCOREB = 0;
    *MC_SHAPE0 = 0xFF;
    *MC_JOBM = 0xC9;            /* RET */
    page[0x39] = 0;
    page[0x42] = 0;
    page[0x4B] = 0;
    page[0x5E] = 0;
    *MC_DSNAM = 0x8000;
    *MC_DENAM = 0x8200;
}

int main(void)
{
    level = 2;
    frame_no = 0;
    player_count = 0;
    cpu_count = 0;
    __asm__("\tdi\n");
    gaming_mode_init();
    z80_outp(0x80, 0x98);       /* MC6847 CG6, CSS=0 */
    ay_init();
    *(unsigned char *)0x0038 = 0xC3;
    *(unsigned int *)0x0039 = (unsigned int)tick_isr;
    ticks = 0;
    next_frame = 0;
    __asm__("\tei\n");
    for (;;) {
        title_screen();
        play_game();
        game_over_screen();
    }
    return 0;
}
