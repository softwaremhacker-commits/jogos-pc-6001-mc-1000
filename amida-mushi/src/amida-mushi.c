/*
 * AMIDA MUSHI MC-1000 - conversao homebrew para o CCE MC-1000
 * ------------------------------------------------------------
 * Sequencia 12 do conjunto "Jogos PC 6001 - MC 1000".
 * Recriacao ORIGINAL, escrita do zero em C (z88dk, alvo
 * +mc1000), da ideia classica da escada de Amida (ghost leg;
 * referencia: Amida Mushi, Mycom BASIC 1988, PC-6001 Mode 1
 * Page 2): o inseto desce por um de seis trilhos verticais e
 * cada degrau horizontal o obriga a trocar de trilho com o
 * vizinho, como no sorteio de Amida. Embaixo esperam premios
 * (flor +100, mel +50, folha +20), nada (0) e armadilhas
 * (espinho -50, aranha -100), embaralhados a cada rodada.
 * O jogador escolhe o trilho de partida e, durante a descida,
 * tem 3 pulos laterais por rodada para desviar de um degrau
 * ou corrigir a rota rumo ao premio. Partida de 5 rodadas,
 * descida e escada mais densas a cada rodada, recorde da
 * sessao. Nenhum codigo, grafico ou som do original foi
 * copiado; desenhos e sons sao originais, feitos para o
 * hardware do MC-1000.
 * Preparado pelo Dr. Marcelo Coelho Silva, advogado OAB-ES 28266.
 *
 * Motor reaproveitado dos portes anteriores (Freeway/H.E.R.O./
 * Pitfall! MC-1000, provados no MAME4droid):
 *  - Modo de jogo: fita principal -subtype=gaming (TLOAD,
 *    origem 0x0100, entrada 0x0200), pagina de variaveis
 *    0x0100-0x01FF reinicializada, placar espelhado em
 *    MC_SCOREA (pontos/10) e MC_SCOREB (recorde/10), IRQ da
 *    ROM NAO encadeada; IRQ propria de 368 Hz so contando
 *    ticks, temporizacao por quadros de ~30 fps.
 *  - AY-3-8910 direto, reg7 reescrito a cada varredura.
 *  - Joystick 1 em paralelo a linha Y1 (sobe=I, desce=Q,
 *    esquerda=Y, direita=1, fogo=9). Quem comeca escolhe:
 *    fogo = joystick; M/espaco = teclado (O/P lados).
 *  - Desenho incremental: a escada e desenhada uma vez por
 *    rodada; so o inseto (apagando e redesenhando o trecho de
 *    trilho/degrau sob ele), o HUD e o status mudam por quadro.
 *
 * VIDEO: CG6 do MC6847, 128x192, 4 cores, 2 bits/pixel, VRAM
 * em 0x8000 (32 bytes/linha, 6 KB), porta 0x80 = 0x98:
 * A/G=1, GM2/GM1/GM0=110 (CG6), CSS=0. CSS=0 (verde, amarelo,
 * azul, vermelho) e o conjunto certo aqui: verde e o fundo de
 * mata/folhagem onde o inseto vive, amarelo sao os trilhos,
 * degraus, flor e mel, vermelho e o corpo do inseto e as
 * armadilhas, azul sao patas/antenas, folha e aranha. O CSS=1
 * (buff, ciano, magenta, laranja) tiraria o verde do fundo e
 * o vermelho do inseto/perigo, as duas cores principais.
 * O RG6 (256x192, 2 cores) daria trilhos mais finos, mas sem
 * cor nao se distingue premio de armadilha de relance, que e
 * a leitura central do jogo; por isso CG6, sem duvida real.
 *
 * Controles: O/P ou esquerda/direita escolhem o trilho e, na
 * descida, pulam de trilho (3 por rodada); M, espaco ou fogo
 * soltam o inseto.
 */

#include <stdint.h>
#include <string.h>
#include <arch/z80.h>

#define MOVE_RIGHT 1
#define MOVE_LEFT  2
#define MOVE_DOWN  4
#define MOVE_UP    8
#define MOVE_FIRE  16
#define MOVE_CONFIRM 32

#define COL_GREEN  0
#define COL_YELLOW 1
#define COL_BLUE   2
#define COL_RED    3

#define RAILS   6
#define LEVELS  11
#define ROUNDS  5
#define PHASE_CHOOSE 0
#define PHASE_DESCEND 1
#define PHASE_RESULT 2
#define PHASE_MATCH_END 3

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
    {'J', {1,1,1,5,2}}, {'K', {5,5,6,5,5}}, {'L', {4,4,4,4,7}},
    {'M', {5,7,5,5,5}}, {'N', {5,6,7,3,5}}, {'O', {2,5,5,5,2}},
    {'P', {6,5,6,4,4}}, {'Q', {2,5,5,6,3}}, {'R', {6,5,6,5,5}},
    {'S', {3,4,2,1,6}}, {'T', {7,2,2,2,2}}, {'U', {5,5,5,5,7}},
    {'V', {5,5,5,5,2}}, {'W', {5,5,7,7,5}}, {'X', {5,5,2,5,5}},
    {'Y', {5,5,2,2,2}}, {'Z', {7,1,2,4,7}},
    {'+', {0,2,7,2,0}}, {'-', {0,0,7,0,0}}, {'.', {0,0,0,0,2}},
    {'!', {2,2,2,0,2}}, {':', {0,2,0,2,0}}, {'/', {1,1,2,4,4}},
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

static void draw_text_c(int y, const char *s, unsigned char c, int scale)
{
    draw_text((128 - text_w(s, scale)) / 2, y, s, c, scale);
}

static void draw_num(int x, int y, int value, int digits,
                     unsigned char c)
{
    char buf[8];
    int i;
    if (value < 0) value = 0;
    for (i = digits - 1; i >= 0; i--) {
        buf[i] = (char)('0' + value % 10);
        value /= 10;
    }
    buf[digits] = 0;
    draw_text(x, y, buf, c, 1);
}

static void clear_screen(void)
{
    memset((void *)0x8000, 0, 6144);    /* verde em tudo */
}

static int iabs(int v) { return v < 0 ? -v : v; }

static void draw_line(int x0, int y0, int x1, int y1, unsigned char c)
{
    int dx = iabs(x1 - x0), dy = -iabs(y1 - y0);
    int sx = x0 < x1 ? 1 : -1, sy = y0 < y1 ? 1 : -1;
    int err = dx + dy, e2;
    for (;;) {
        plot(x0, y0, c);
        if (x0 == x1 && y0 == y1)
            break;
        e2 = 2 * err;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}

/* ---------------- som (AY-3-8910) ----------------
 * Mixer 0x5C: IOA saida, IOB entrada, tons A/B ligados,
 * ruido so no C. A varredura reescreve o mesmo reg7. */
#define AY_MIXER 0x5C
static int sfx_frames;
static int sfx_kind; /* 1 clique 2 degrau 3 pulo 4 premio
                        5 armadilha 6 solta 7 fim */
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
    if (kind == 4) sfx_frames = 40;
    else if (kind == 5) sfx_frames = 34;
    else if (kind == 6) sfx_frames = 20;
    else if (kind == 7) sfx_frames = 48;
    else sfx_frames = 6;
}

static void sfx_tick(int dt)
{
    if (sfx_frames <= 0)
        return;
    sfx_frames -= dt;
    if (sfx_frames <= 0) {
        ay_tone(0, 0, 0);
        ay_noise(8, 0);
    } else if (sfx_kind == 1) {
        ay_tone(0, 500, 8);
    } else if (sfx_kind == 2) {
        ay_tone(0, 190, 10);
    } else if (sfx_kind == 3) {
        ay_tone(0, 320 - (6 - sfx_frames) * 30, 10);
    } else if (sfx_kind == 4) {
        static const int notes[5] = { 255, 191, 152, 127, 95 };
        ay_tone(0, notes[(40 - sfx_frames) / 8], 11);
    } else if (sfx_kind == 5) {
        ay_tone(0, 240 + (34 - sfx_frames) * 14, 10);
        ay_noise(10, 7);
    } else if (sfx_kind == 6) {
        ay_tone(0, 160 + (20 - sfx_frames) * 18, 9);
    } else {
        static const int notes_end[6] = { 255, 191, 152, 127, 95, 76 };
        ay_tone(0, notes_end[(48 - sfx_frames) / 8], 11);
    }
}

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
static int input_confirm_key;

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
            {0xEF, 0x08, MOVE_CONFIRM} /* espaco */
        };
        int i;
        input_fire_key = 0;
        input_confirm_key = 0;
        for (i = 0; i < 4; i++)
            if (scan_line(keys[i][0]) & keys[i][1]) {
                input |= keys[i][2];
                if (keys[i][2] == MOVE_FIRE)
                    input_fire_key = 1;
                if (keys[i][2] == MOVE_CONFIRM)
                    input_confirm_key = 1;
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

/* ---------------- estado do jogo ---------------- */
int score;
int best_score;
int best_set;
int round_no;
int phase;
int start_rail;
int insect_rail;
int insect_x;           /* centro, em pixels */
int insect_y;           /* centro, em pixels */
int traversing;
int target_rail;
int hops_left;
int swaps;              /* trocas de degrau na partida */
int prizes;
int traps;
int last_points;
int last_outcome;       /* tipo 0..5 do resultado */
int rung_mask[LEVELS];  /* bit i = degrau entre trilho i e i+1 */
int outcome[RAILS];     /* tipo embaixo de cada trilho */
int force_layout;       /* gancho de teste (smoke): 1 = fixo */
static int phase_timer, frame_no;
static unsigned int rng_state;

static const int outcome_points[6] = { 100, 50, 20, 0, -50, -100 };
static const char *outcome_name[6] = {
    "FLOR", "MEL", "FOLHA", "NADA", "ESPINHO", "ARANHA"
};

static unsigned int rnd(void)
{
    rng_state = rng_state * 25173U + 13849U;
    return (rng_state >> 8) & 0xFF;
}

static void mirror_score(void)
{
    *(volatile unsigned char *)0x0123 =
        (unsigned char)((score / 10) & 0xFF);
    *(volatile unsigned char *)0x0124 =
        (unsigned char)((best_score / 10) & 0xFF);
}

static int rail_x(int i) { return 14 + i * 20; }
static int rung_y(int level) { return 40 + level * 10; }

/* ---------------- desenho incremental ---------------- */
static void draw_hud(void)
{
    rect_fast(0, 0, 128, 13, COL_GREEN);
    draw_text(2, 3, "R", COL_YELLOW, 1);
    draw_num(6, 3, round_no, 1, COL_YELLOW);
    draw_text(10, 3, "/5", COL_YELLOW, 1);
    draw_text(30, 3, "PTS", COL_YELLOW, 1);
    draw_num(44, 3, score, 4, COL_YELLOW);
    draw_text(78, 3, "PULOS", COL_BLUE, 1);
    draw_num(102, 3, hops_left, 1, COL_BLUE);
    rect_fast(0, 12, 128, 1, COL_YELLOW);
}

static void draw_ladder(void)
{
    int i, level;
    for (i = 0; i < RAILS; i++)
        rect_fast(rail_x(i) - 1, 24, 2, 132, COL_YELLOW);
    for (level = 0; level < LEVELS; level++)
        for (i = 0; i < RAILS - 1; i++)
            if (rung_mask[level] & (1 << i))
                rect_fast(rail_x(i), rung_y(level) - 1, 20, 2,
                          COL_YELLOW);
}

static void draw_outcome_icon(int rail)
{
    int cx = rail_x(rail);
    int type = outcome[rail];
    rect_fast(cx - 9, 158, 19, 25, COL_GREEN);
    if (type == 0) {                    /* flor */
        rect_fast(cx - 1, 168, 2, 7, COL_BLUE);
        rect_fast(cx - 5, 159, 4, 4, COL_YELLOW);
        rect_fast(cx + 2, 159, 4, 4, COL_YELLOW);
        rect_fast(cx - 5, 164, 4, 4, COL_YELLOW);
        rect_fast(cx + 2, 164, 4, 4, COL_YELLOW);
        rect_fast(cx - 2, 162, 5, 5, COL_RED);
        draw_text(cx - 6, 176, "100", COL_YELLOW, 1);
    } else if (type == 1) {             /* pote de mel */
        rect_fast(cx - 5, 161, 11, 3, COL_RED);
        rect_fast(cx - 6, 164, 13, 9, COL_YELLOW);
        rect_fast(cx - 6, 167, 13, 2, COL_RED);
        draw_text(cx - 4, 176, "50", COL_YELLOW, 1);
    } else if (type == 2) {             /* folha */
        rect_fast(cx - 5, 162, 11, 7, COL_BLUE);
        rect_fast(cx - 3, 160, 7, 11, COL_BLUE);
        draw_line(cx - 5, 170, cx + 5, 161, COL_YELLOW);
        draw_text(cx - 4, 176, "20", COL_YELLOW, 1);
    } else if (type == 3) {             /* nada */
        draw_line(cx - 4, 162, cx + 4, 162, COL_BLUE);
        draw_line(cx + 4, 162, cx + 4, 170, COL_BLUE);
        draw_line(cx + 4, 170, cx - 4, 170, COL_BLUE);
        draw_line(cx - 4, 170, cx - 4, 162, COL_BLUE);
        draw_text(cx - 2, 176, "0", COL_BLUE, 1);
    } else if (type == 4) {             /* espinhos */
        draw_line(cx - 7, 173, cx - 3, 161, COL_RED);
        draw_line(cx - 3, 161, cx, 173, COL_RED);
        draw_line(cx - 1, 173, cx + 3, 160, COL_RED);
        draw_line(cx + 3, 160, cx + 7, 173, COL_RED);
        draw_text(cx - 6, 176, "-50", COL_RED, 1);
    } else {                            /* aranha */
        draw_line(cx - 8, 161, cx - 3, 166, COL_BLUE);
        draw_line(cx + 8, 161, cx + 3, 166, COL_BLUE);
        draw_line(cx - 8, 172, cx - 3, 168, COL_BLUE);
        draw_line(cx + 8, 172, cx + 3, 168, COL_BLUE);
        rect_fast(cx - 4, 162, 9, 9, COL_BLUE);
        plot(cx - 2, 165, COL_RED);
        plot(cx + 2, 165, COL_RED);
        draw_text(cx - 8, 176, "-100", COL_RED, 1);
    }
}

static void draw_outcomes(void)
{
    int i;
    for (i = 0; i < RAILS; i++)
        draw_outcome_icon(i);
}

static void draw_status(void)
{
    rect_fast(0, 183, 128, 9, COL_GREEN);
    if (phase == PHASE_CHOOSE) {
        if (control_joystick_mode)
            draw_text_c(185, "ESCOLHA O TRILHO E FOGO", COL_YELLOW, 1);
        else
            draw_text_c(185, "O/P ESCOLHE - M SOLTA", COL_YELLOW, 1);
    } else if (phase == PHASE_DESCEND) {
        if (control_joystick_mode)
            draw_text_c(185, "ESQ/DIR PULA DE TRILHO", COL_YELLOW, 1);
        else
            draw_text_c(185, "O/P PULA DE TRILHO", COL_YELLOW, 1);
    } else if (phase == PHASE_RESULT) {
        char buf[24];
        int n = 0;
        const char *name = outcome_name[last_outcome];
        while (*name) buf[n++] = *name++;
        buf[n++] = '!';
        buf[n++] = ' ';
        if (last_points > 0) {
            buf[n++] = '+';
            if (last_points >= 100) buf[n++] = '1';
            buf[n++] = (char)('0' + (last_points / 10) % 10);
            buf[n++] = '0';
        } else if (last_points < 0) {
            int v = -last_points;
            buf[n++] = '-';
            if (v >= 100) buf[n++] = '1';
            buf[n++] = (char)('0' + (v / 10) % 10);
            buf[n++] = '0';
        } else {
            buf[n++] = '0';
        }
        buf[n] = 0;
        draw_text_c(185, buf,
                    last_points < 0 ? COL_RED : COL_YELLOW, 1);
    }
}

static const char *insect_sprite[9] = {
    "..B...B..",
    "...B.B...",
    "..RRRRR..",
    ".RRYRYRR.",
    "B.RRRRR.B",
    ".RRYRYRR.",
    "B.RRRRR.B",
    "..RRRRR..",
    "..R.R.R.."
};

static void draw_insect(void)
{
    int r, c;
    for (r = 0; r < 9; r++)
        for (c = 0; c < 9; c++) {
            char p = insect_sprite[r][c];
            if (p == 'R')
                plot(insect_x - 4 + c, insect_y - 4 + r, COL_RED);
            else if (p == 'Y')
                plot(insect_x - 4 + c, insect_y - 4 + r, COL_YELLOW);
            else if (p == 'B')
                plot(insect_x - 4 + c, insect_y - 4 + r, COL_BLUE);
        }
}

/* apaga o inseto e redesenha o trecho de escada sob ele */
static void erase_insect(void)
{
    int i, level, y0, y1;
    y0 = insect_y - 5;
    y1 = insect_y + 5;
    rect_fast(insect_x - 5, y0, 11, 11, COL_GREEN);
    for (i = 0; i < RAILS; i++) {
        int x = rail_x(i);
        if (x >= insect_x - 6 && x <= insect_x + 6) {
            int top = y0 < 24 ? 24 : y0;
            int bot = y1 > 155 ? 155 : y1;
            if (bot >= top)
                rect_fast(x - 1, top, 2, bot - top + 1, COL_YELLOW);
        }
    }
    for (level = 0; level < LEVELS; level++) {
        int y = rung_y(level);
        if (y >= y0 && y <= y1)
            for (i = 0; i < RAILS - 1; i++)
                if (rung_mask[level] & (1 << i)) {
                    int x0 = rail_x(i);
                    int x1 = rail_x(i + 1);
                    if (x1 >= insect_x - 5 && x0 <= insect_x + 5) {
                        int a = x0 < insect_x - 5 ? insect_x - 5 : x0;
                        int b = x1 > insect_x + 5 ? insect_x + 5 : x1;
                        rect_fast(a, y - 1, b - a + 1, 2, COL_YELLOW);
                    }
                }
    }
}

static void draw_board(void)
{
    clear_screen();
    draw_hud();
    draw_ladder();
    draw_outcomes();
    draw_status();
    draw_insect();
}

/* ---------------- fluxo da partida ---------------- */
static void gen_layout(void)
{
    int i, level, density;
    if (force_layout) {
        force_layout = 0;
        for (level = 0; level < LEVELS; level++)
            rung_mask[level] = 0;
        rung_mask[0] = 0x01;            /* so entre trilho 0 e 1 */
        for (i = 0; i < RAILS; i++)
            outcome[i] = i;             /* flor no trilho 0 etc. */
        return;
    }
    density = 36 + round_no * 5;
    if (density > 60) density = 60;
    for (level = 0; level < LEVELS; level++) {
        rung_mask[level] = 0;
        for (i = 0; i < RAILS - 1; i++) {
            if (i > 0 && (rung_mask[level] & (1 << (i - 1))))
                continue;               /* degraus nao se tocam */
            if ((int)(rnd() % 100) < density)
                rung_mask[level] |= (1 << i);
        }
    }
    for (i = 0; i < RAILS; i++)
        outcome[i] = i;
    for (i = RAILS - 1; i > 0; i--) {
        int j = (int)(rnd() % (unsigned int)(i + 1));
        int tmp = outcome[i];
        outcome[i] = outcome[j];
        outcome[j] = tmp;
    }
}

static void start_round(void)
{
    gen_layout();
    start_rail = 2;
    insect_rail = start_rail;
    insect_x = rail_x(start_rail);
    insect_y = 20;
    traversing = 0;
    target_rail = start_rail;
    hops_left = 3;
    phase = PHASE_CHOOSE;
    draw_board();
}

static void finish_descent(void)
{
    last_outcome = outcome[insect_rail];
    last_points = outcome_points[last_outcome];
    score += last_points;
    if (score < 0) score = 0;
    if (last_points > 0) {
        prizes++;
        sfx_start(4);
    } else if (last_points < 0) {
        traps++;
        sfx_start(5);
    } else {
        sfx_start(1);
    }
    phase = PHASE_RESULT;
    phase_timer = 105;
    mirror_score();
    draw_hud();
    draw_status();
}

static void move_down_one(void)
{
    int level;
    insect_y++;
    for (level = 0; level < LEVELS; level++) {
        if (insect_y == rung_y(level)) {
            int pair = -1;
            if (insect_rail > 0 &&
                (rung_mask[level] & (1 << (insect_rail - 1))))
                pair = insect_rail - 1;
            else if (insect_rail < RAILS - 1 &&
                     (rung_mask[level] & (1 << insect_rail)))
                pair = insect_rail;
            if (pair >= 0) {
                target_rail = (pair == insect_rail)
                    ? insect_rail + 1 : insect_rail - 1;
                traversing = 1;
                swaps++;
                sfx_start(2);
            }
            break;
        }
    }
    if (insect_y >= 150 && !traversing)
        finish_descent();
}

static void step_insect(void)
{
    erase_insect();
    if (traversing) {
        int tx = rail_x(target_rail);
        if (insect_x < tx) {
            insect_x += 2;
            if (insect_x >= tx) insect_x = tx;
        } else if (insect_x > tx) {
            insect_x -= 2;
            if (insect_x <= tx) insect_x = tx;
        }
        if (insect_x == tx) {
            insect_rail = target_rail;
            traversing = 0;
        }
    } else {
        move_down_one();
        if (phase == PHASE_DESCEND && !traversing && round_no >= 3 &&
            (frame_no & 1) == 0)
            move_down_one();
    }
    draw_insect();
}

static void hop(int dir)
{
    int target;
    if (phase != PHASE_DESCEND || traversing || hops_left <= 0)
        return;
    target = insect_rail + dir;
    if (target < 0 || target >= RAILS)
        return;
    hops_left--;
    target_rail = target;
    traversing = 1;
    sfx_start(3);
    draw_hud();
}

static void draw_match_end(void)
{
    rect_fast(14, 52, 100, 88, COL_GREEN);
    rect_fast(14, 52, 100, 2, COL_YELLOW);
    rect_fast(14, 138, 100, 2, COL_YELLOW);
    rect_fast(14, 52, 2, 88, COL_YELLOW);
    rect_fast(112, 52, 2, 88, COL_YELLOW);
    draw_text_c(60, "FIM DA PARTIDA", COL_YELLOW, 1);
    draw_text(34, 76, "PONTOS", COL_YELLOW, 1);
    draw_num(62, 76, score, 4, COL_YELLOW);
    draw_text(34, 88, "PREMIOS", COL_YELLOW, 1);
    draw_num(66, 88, prizes, 1, COL_YELLOW);
    draw_text(34, 100, "ARMADILHAS", COL_RED, 1);
    draw_num(78, 100, traps, 1, COL_RED);
    draw_text(34, 112, "MELHOR", COL_BLUE, 1);
    draw_num(62, 112, best_score, 4, COL_BLUE);
    draw_text_c(126, "M OU FOGO VOLTA", COL_YELLOW, 1);
}

static void play_match(void)
{
    int input, prev = 0xFFFF;
    score = 0;
    round_no = 1;
    swaps = 0;
    prizes = 0;
    traps = 0;
    last_points = 0;
    mirror_score();
    start_round();
    for (;;) {
        input = read_input();
        {
            int pressed = input & ~prev;
            if (phase == PHASE_MATCH_END) {
                if (pressed & MOVE_FIRE) return;
                if (pressed & MOVE_CONFIRM) return;
            } else if (phase == PHASE_CHOOSE) {
                if (pressed & MOVE_LEFT) {
                    if (start_rail > 0) {
                        erase_insect();
                        start_rail--;
                        insect_rail = start_rail;
                        insect_x = rail_x(start_rail);
                        draw_insect();
                        sfx_start(1);
                    }
                }
                if (pressed & MOVE_RIGHT) {
                    if (start_rail < RAILS - 1) {
                        erase_insect();
                        start_rail++;
                        insect_rail = start_rail;
                        insect_x = rail_x(start_rail);
                        draw_insect();
                        sfx_start(1);
                    }
                }
                if ((pressed & MOVE_FIRE) ||
                    (pressed & MOVE_CONFIRM)) {
                    phase = PHASE_DESCEND;
                    sfx_start(6);
                    draw_status();
                }
            } else if (phase == PHASE_DESCEND) {
                if (pressed & MOVE_LEFT) hop(-1);
                if (pressed & MOVE_RIGHT) hop(1);
            }
        }
        prev = input;

        if (phase == PHASE_DESCEND) {
            step_insect();
        } else if (phase == PHASE_RESULT) {
            phase_timer--;
            if (phase_timer <= 0) {
                if (round_no >= ROUNDS) {
                    if (!best_set) {
                        best_score = score;
                        best_set = 1;
                    } else if (score > best_score) {
                        best_score = score;
                    }
                    phase = PHASE_MATCH_END;
                    mirror_score();
                    sfx_start(7);
                    draw_match_end();
                } else {
                    round_no++;
                    start_round();
                }
            }
        }
        sfx_tick(1);
        frame_wait();
        frame_no++;
    }
}

/* ---------------- titulo ---------------- */
static void draw_title(void)
{
    round_no = 1;
    hops_left = 3;
    gen_layout();
    start_rail = 2;
    insect_rail = 2;
    insect_x = rail_x(2);
    insect_y = 20;
    phase = PHASE_CHOOSE;
    clear_screen();
    draw_ladder();
    draw_outcomes();
    draw_insect();
    rect_fast(0, 0, 128, 14, COL_GREEN);
    draw_text_c(1, "AMIDA MUSHI", COL_RED, 2);
    rect_fast(0, 183, 128, 9, COL_GREEN);
    draw_text_c(185, "DESCA A ESCADA ATE O PREMIO", COL_YELLOW, 1);
    if (best_set) {
        rect_fast(34, 14, 60, 8, COL_GREEN);
        draw_text(40, 15, "MELHOR", COL_BLUE, 1);
        draw_num(68, 15, best_score, 4, COL_BLUE);
    }
}

static void title_screen(void)
{
    int input, prev = 0xFFFF;
    draw_title();
    for (;;) {
        input = read_input();
        if (((input & MOVE_FIRE) && !(prev & MOVE_FIRE)) ||
            ((input & MOVE_CONFIRM) && !(prev & MOVE_CONFIRM))) {
            control_joystick_mode = input_fire_joy && !input_fire_key;
            rng_state ^= (unsigned int)ticks;
            sound_off();
            return;
        }
        prev = input;
        frame_wait();
        frame_no++;
        if ((frame_no & 15) == 0) {
            rect_fast(0, 183, 128, 9, COL_GREEN);
            if ((frame_no >> 4) & 1)
                draw_text_c(185, "M TECLADO - FOGO JOYSTICK",
                            COL_YELLOW, 1);
            else
                draw_text_c(185, "DESCA A ESCADA ATE O PREMIO",
                            COL_YELLOW, 1);
        }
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
    best_score = 0;
    best_set = 0;
    score = 0;
    force_layout = 0;
    rng_state = 0xACE1;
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
        play_match();
        sound_off();
    }
    return 0;
}
