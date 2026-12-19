/*
 * BINGO GAME MC-1000 - conversao homebrew para o CCE MC-1000
 * ----------------------------------------------------------
 * Implementacao ORIGINAL, escrita do zero em C (z88dk, alvo
 * +mc1000), recriando o genero do bingo de cartelas a partir de
 * descricoes publicas do Bingo Game (Hudson/Dempa DP-1000,
 * PC-6001 Mode 1): cartela 5x5 do jogador contra duas cartelas
 * do computador, sorteio de bolas 1-75 com chamada (letra
 * B/I/N/G/O + numero), marcacao automatica nas tres cartelas,
 * linha/coluna pagando 2x a aposta, diagonal 3x e cartela
 * cheia 10x encerrando a rodada, rodadas com aposta escolhida
 * (10/20/50) e pontos acumulados ate 1000 (campeao) ou sem
 * pontos para apostar (fim de jogo). Nenhuma ROM foi baixada e
 * nenhum codigo, grafico ou som original foi copiado; cartelas,
 * globo, bolas e sons sao originais.
 * Credito: Preparado pelo Dr. Marcelo Coelho Silva, advogado
 * OAB-ES 28266. Sequencia 04 do conjunto "Jogos PC 6001 -
 * MC 1000", pedido de Marcelo em 2026-12-18.
 *
 * Motor reaproveitado dos portes anteriores (Freeway/H.E.R.O./
 * Pitfall!/Pro Racer MC-1000): modo de jogo (gaming, TLOAD,
 * pagina 0x0100-0x01FF reinicializada, placar espelhado, IRQ
 * da ROM nao encadeada), IRQ propria de 368 Hz, matriz AY
 * direta com reg7 reescrito a cada varredura, modo de entrada
 * escolhido por quem comeca (Q e o "baixo" do joystick 1) e
 * desenho incremental (so a bola, a casa marcada, o ponto do
 * quadro de sorteadas e o HUD mudam a cada chamada).
 *
 * Video CG6 128x192/4 cores, VRAM 0x8000, porta 0x80=0x98
 * (CSS=0: verde/amarelo/azul/vermelho). CSS=0 e o certo para
 * o bingo: verde do feltro da mesa, amarelo das cartelas e da
 * bola chamada, azul do fundo/HUD e dos numeros, vermelho das
 * casas marcadas e dos destaques. CSS=1 (buff/ciano/magenta/
 * laranja) tiraria o verde do feltro e o vermelho da marcacao,
 * as duas cores que o jogador le de relance.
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
#define AY_MIXER 0x5C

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
    {'G', {3,4,5,5,3}}, {'H', {5,5,7,5,5}}, {'J', {1,1,1,5,2}}, {'K', {5,6,4,6,5}}, {'I', {7,2,2,2,7}},
    {'L', {4,4,4,4,7}},
    {'M', {5,7,7,5,5}}, {'N', {5,7,7,7,5}}, {'O', {2,5,5,5,2}},
    {'P', {6,5,6,4,4}}, {'Q', {2,5,5,6,3}}, {'R', {6,5,6,5,5}},
    {'S', {3,4,2,1,6}}, {'T', {7,2,2,2,2}}, {'V', {5,5,5,5,2}}, {'W', {5,5,7,7,5}}, {'X', {5,2,2,2,5}}, {'Z', {7,1,2,4,7}}, {'Y', {5,5,2,2,2}}, {'-', {0,0,7,0,0}}, {'!', {2,2,2,0,2}}, {'U', {5,5,5,5,7}}, {':', {0,2,0,2,0}},
    {'+', {0,2,7,2,0}}, {'/', {1,1,2,4,4}}, {'.', {0,0,0,0,2}},
    {'*', {5,2,5,0,0}}, {'?', {6,1,2,0,2}},
    {0, {0,0,0,0,0}}
};

static void draw_text(int x, int y, const char *s, unsigned char c, int scale)
{
    /* ponteiro cru sobre a fonte (6 bytes por glifo) e colunas
     * desenroladas: sem multiplicacao nem deslocamento variavel,
     * que custavam segundos de biblioteca a cada tela */
    int r, py;
    unsigned char bits;
    const unsigned char *p;
    for (; *s; s++) {
        p = (const unsigned char *)font;
        while (*p && *p != (unsigned char)*s)
            p += 6;
        p++;
        py = y;
        if (scale == 1) {
            for (r = 0; r < 5; r++) {
                bits = *p++;
                if (bits & 4) plot(x, py, c);
                if (bits & 2) plot(x + 1, py, c);
                if (bits & 1) plot(x + 2, py, c);
                py++;
            }
            x += 4;
        } else {
            for (r = 0; r < 5; r++) {
                bits = *p++;
                if (bits & 4) rect_fast(x, py, scale, scale, c);
                if (bits & 2)
                    rect_fast(x + scale, py, scale, scale, c);
                if (bits & 1)
                    rect_fast(x + scale + scale, py, scale, scale, c);
                py += scale;
            }
            x += scale + scale + scale + scale;
        }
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
    /* digitos por subtracao com tabela de casas, sem divisao */
    static const unsigned int places[5] = {1, 10, 100, 1000, 10000};
    char buf[6];
    int i, d;
    unsigned int place;
    for (i = 0; i < digits; i++) {
        place = places[digits - 1 - i];
        d = 0;
        while (value >= place) {
            value -= place;
            d++;
        }
        buf[i] = (char)('0' + d);
    }
    buf[digits] = 0;
    draw_text(x, y, buf, c, 1);
}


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
    if (y1 & 0x02) input |= MOVE_UP;
    if (y1 & 0x04)
        input |= control_joystick_mode ? MOVE_DOWN : MOVE_UP;
    if (y1 & 0x01) input |= MOVE_DOWN;
    if (y1 & 0x08) input |= MOVE_LEFT;
    if (y1 & 0x10) input |= MOVE_RIGHT;
    input_fire_joy = (y1 & 0x20) != 0;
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
 * Mixer 0x5C: IOA saida (bit6=1), IOB entrada (bit7=0), tom A
 * ligado, ruido so no canal C. A varredura reescreve o reg7. */
static int sfx_frames;
static int sfx_kind; /*1 clique 2 marcou 3 cpu marcou 4 linha
                        5 cheia 6 cpu cheia 7 confirma*/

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
    sfx_frames = (kind == 1) ? 3 : (kind == 2) ? 10 :
                 (kind == 3) ? 8 : (kind == 4) ? 36 :
                 (kind == 5) ? 70 : (kind == 6) ? 50 : 14;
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
        ay_noise(6, 8);                         /* clique do globo */
        ay_tone(0, 500, 6);
    } else if (sfx_kind == 2) {
        ay_tone(0, 220 - sfx_frames * 10, 11);  /* voce marcou */
    } else if (sfx_kind == 3) {
        ay_tone(0, 420, 8);                     /* cpu marcou */
    } else if (sfx_kind == 4) {
        ay_tone(0, 191 - ((36 - sfx_frames) / 9) * 32, 11);
    } else if (sfx_kind == 5) {
        ay_tone(0, 255 - ((70 - sfx_frames) / 14) * 36, 12);
    } else if (sfx_kind == 6) {
        ay_tone(0, 140 + (50 - sfx_frames) * 10, 11);
    } else {
        ay_tone(0, 160, 10);                    /* confirma */
    }
}

/* ---------------- estado exposto (smoke test le pelo .map) --- */
int score;              /* pontos do jogador */
int cpu_score;          /* pontos das cartelas do computador */
int bet;                /* aposta da rodada */
int pot;                /* pote (antes) da rodada */
int round_no;
int balls_drawn;
int last_ball;
int game_state;         /* 0 titulo 1 aposta 2 sorteio 3 fim da
                           rodada 4 fim de jogo */
int player_marks;
int cpu_marks;
int lines_won;
int cpu_lines;
int full_cards;
int last_result;        /* 1 campeao, 0 sem pontos */
int card_num[3][25];    /* 0 = jogador, 1 e 2 = computador */
unsigned char card_mark[3][25];
unsigned char card_line_done[3][12];
int draw_order[75];

static unsigned int hi_score;
static unsigned int rng_state;
static int bet_idx;
static int input_prev;
static int frame_no;
static unsigned char cell_hi[3][25];
static unsigned char called[76];
static char msg1[28];
static char msg2[28];
static const int bet_options[3] = {10, 20, 50};
static const char ball_letters[6] = "BINGO";

/* permutacao original (i*73+41) mod 256 */
static const unsigned char rng_perm[256] = {
    41,114,187,4,77,150,223,40,113,186,3,76,149,222,39,112,
    185,2,75,148,221,38,111,184,1,74,147,220,37,110,183,0,
    73,146,219,36,109,182,255,72,145,218,35,108,181,254,71,144,
    217,34,107,180,253,70,143,216,33,106,179,252,69,142,215,32,
    105,178,251,68,141,214,31,104,177,250,67,140,213,30,103,176,
    249,66,139,212,29,102,175,248,65,138,211,28,101,174,247,64,
    137,210,27,100,173,246,63,136,209,26,99,172,245,62,135,208,
    25,98,171,244,61,134,207,24,97,170,243,60,133,206,23,96,
    169,242,59,132,205,22,95,168,241,58,131,204,21,94,167,240,
    57,130,203,20,93,166,239,56,129,202,19,92,165,238,55,128,
    201,18,91,164,237,54,127,200,17,90,163,236,53,126,199,16,
    89,162,235,52,125,198,15,88,161,234,51,124,197,14,87,160,
    233,50,123,196,13,86,159,232,49,122,195,12,85,158,231,48,
    121,194,11,84,157,230,47,120,193,10,83,156,229,46,119,192,
    9,82,155,228,45,118,191,8,81,154,227,44,117,190,7,80,
    153,226,43,116,189,6,79,152,225,42,115,188,5,78,151,224
};

static unsigned char rng_next(void)
{
    /* sequencia de Weyl + permutacao: sem mul/mod/deslocamento
     * de biblioteca (byte alto lido direto da memoria) */
    rng_state += 0x9E37U;
    return rng_perm[((unsigned char *)&rng_state)[1]];
}

static int rng_below(int n)
{
    int prod = rng_next() * n;          /* 0..254*n */
    return ((unsigned char *)&prod)[1]; /* prod / 256 */
}

static void shuffle(int *v, int n)
{
    int i, j, t;
    for (i = n - 1; i > 0; i--) {
        j = rng_below(i + 1);
        t = v[i]; v[i] = v[j]; v[j] = t;
    }
}

static void mirror_score(void)
{
    int a = score / 10;
    int b = cpu_score / 10;
    if (a > 255) a = 255;
    if (a < 0) a = 0;
    if (b > 255) b = 255;
    if (b < 0) b = 0;
    *(volatile unsigned char *)0x0123 = (unsigned char)a;
    *(volatile unsigned char *)0x0124 = (unsigned char)b;
}

/* ---------------- cartelas e sorteio ---------------- */
static void gen_card(int k)
{
    int col, row, i, base;
    int pool[15];
    base = 1;
    for (col = 0; col < 5; col++) {
        for (i = 0; i < 15; i++)
            pool[i] = base + i;
        base += 15;
        shuffle(pool, 15);
        for (row = 0; row < 5; row++) {
            card_num[k][row * 5 + col] = pool[row];
            card_mark[k][row * 5 + col] = 0;
            cell_hi[k][row * 5 + col] = 0;
        }
    }
    card_num[k][12] = 0;                /* centro livre */
    card_mark[k][12] = 1;
    for (i = 0; i < 12; i++)
        card_line_done[k][i] = 0;
}

static void new_round_setup(void)
{
    int i;
    for (i = 0; i < 3; i++)
        gen_card(i);
    for (i = 0; i < 75; i++) {
        draw_order[i] = i + 1;
        called[i + 1] = 0;
    }
    shuffle(draw_order, 75);
    balls_drawn = 0;
    last_ball = 0;
    pot = 0;
    player_marks = 1;
    cpu_marks = 2;
}

/* as 12 linhas premiaveis: 5 linhas, 5 colunas, 2 diagonais */
static const unsigned char line_cells[60] = {
    0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 0, 5, 10, 15, 20, 1, 6, 11, 16, 21, 2, 7, 12, 17, 22, 3, 8, 13, 18, 23, 4, 9, 14, 19, 24, 0, 6, 12, 18, 24, 4, 8, 12, 16, 20
};

static int count_marks(int k)
{
    int i, n = 0;
    for (i = 0; i < 25; i++)
        if (card_mark[k][i])
            n++;
    return n;
}

/* ---------------- desenho ---------------- */
/* meias-larguras por linha dos raios usados (10/12/15/18),
 * sem multiplicacao a cada linha */
static const unsigned char circle_hw10[] = {
    0,4,6,7,8,8,9,9,9,9,10,9,9,9,9,8,8,7,6,4,0};
static const unsigned char circle_hw12[] = {
    0,4,6,7,8,9,10,10,11,11,11,11,12,11,11,11,11,10,10,9,8,7,6,4,0};
static const unsigned char circle_hw15[] = {
    0,5,7,9,10,11,12,12,13,13,14,14,14,14,14,15,
    14,14,14,14,14,13,13,12,12,11,10,9,7,5,0};
static const unsigned char circle_hw18[] = {
    0,5,8,9,11,12,13,14,14,15,16,16,16,17,17,17,17,17,18,
    17,17,17,17,17,16,16,16,15,14,14,13,12,11,9,8,5,0};

static void draw_circle(int cx, int cy, int r, unsigned char c)
{
    const unsigned char *hw = circle_hw10;
    int i, n;
    if (r == 12)
        hw = circle_hw12;
    else if (r == 15)
        hw = circle_hw15;
    else if (r == 18)
        hw = circle_hw18;
    n = r + r + 1;
    for (i = 0; i < n; i++)
        rect_fast(cx - hw[i], cy - r + i, hw[i] + hw[i] + 1, 1, c);
}

static void cell_geom(int k, int idx, int *x, int *y, int *w, int *h)
{
    int col = idx;
    int row = 0;
    while (col >= 5) {
        col -= 5;
        row++;
    }
    if (k == 0) {
        *x = 2 + col * 12; *y = 24 + row * 13; *w = 12; *h = 13;
    } else if (k == 1) {
        *x = 68 + col * 11; *y = 30 + row * 10; *w = 11; *h = 10;
    } else {
        *x = 68 + col * 11; *y = 92 + row * 10; *w = 11; *h = 10;
    }
}

static void draw_cell(int k, int idx)
{
    int x, y, w, h, num;
    unsigned char bg, fg;
    cell_geom(k, idx, &x, &y, &w, &h);
    if (cell_hi[k][idx]) {
        bg = COL_GREEN; fg = COL_BLUE;
    } else if (card_mark[k][idx]) {
        bg = COL_RED; fg = COL_YELLOW;
    } else {
        bg = COL_YELLOW; fg = COL_BLUE;
    }
    rect_fast(x, y, w, h, COL_BLUE);
    rect_fast(x + 1, y + 1, w - 2, h - 2, bg);
    num = card_num[k][idx];
    if (num == 0)
        draw_text(x + 4, y + (k == 0 ? 4 : 2), "*", fg, 1);
    else
        draw_num(x + 2, y + (k == 0 ? 4 : 2),
                 (unsigned int)num, 2, fg);
}

static void draw_card(int k)
{
    int i, col;
    char buf[2];
    if (k == 0) {
        buf[1] = 0;
        i = 6;
        for (col = 0; col < 5; col++) {
            buf[0] = ball_letters[col];
            draw_text(i, 17, buf, COL_YELLOW, 1);
            i += 12;
        }
        draw_text(10, 90, "SUA CARTELA", COL_YELLOW, 1);
    } else {
        draw_text(68, k == 1 ? 19 : 84,
                  k == 1 ? "CPU 1" : "CPU 2", COL_YELLOW, 1);
        draw_text(104, k == 1 ? 19 : 84, "BINGO", COL_RED, 1);
    }
    for (i = 0; i < 25; i++)
        draw_cell(k, i);
}

static void draw_hud(void)
{
    rect_fast(0, 0, 128, 16, COL_BLUE);
    draw_text(2, 2, "PTS", COL_GREEN, 1);
    draw_num(16, 2, (unsigned int)(score < 0 ? 0 : score), 5,
             COL_YELLOW);
    draw_text(44, 2, "CPU", COL_GREEN, 1);
    draw_num(58, 2, (unsigned int)(cpu_score < 0 ? 0 : cpu_score),
             5, COL_YELLOW);
    draw_text(88, 2, "ROD", COL_GREEN, 1);
    draw_num(102, 2, (unsigned int)round_no, 2, COL_YELLOW);
    draw_text(2, 9, "APOSTA", COL_GREEN, 1);
    draw_num(28, 9, (unsigned int)bet, 3, COL_RED);
    draw_text(46, 9, "POTE", COL_GREEN, 1);
    draw_num(64, 9, (unsigned int)pot, 3, COL_YELLOW);
    draw_text(84, 9, "BOLAS", COL_GREEN, 1);
    draw_num(106, 9, (unsigned int)balls_drawn, 2, COL_YELLOW);
    draw_text(114, 9, "/75", COL_GREEN, 1);
    mirror_score();
}

/* HUD incremental: redesenha so os campos numericos */
static void draw_hud_values(void)
{
    rect_fast(16, 2, 20, 5, COL_BLUE);
    draw_num(16, 2, (unsigned int)(score < 0 ? 0 : score), 5,
             COL_YELLOW);
    rect_fast(58, 2, 20, 5, COL_BLUE);
    draw_num(58, 2, (unsigned int)(cpu_score < 0 ? 0 : cpu_score),
             5, COL_YELLOW);
    rect_fast(102, 2, 8, 5, COL_BLUE);
    draw_num(102, 2, (unsigned int)round_no, 2, COL_YELLOW);
    rect_fast(28, 9, 12, 5, COL_BLUE);
    draw_num(28, 9, (unsigned int)bet, 3, COL_RED);
    rect_fast(64, 9, 12, 5, COL_BLUE);
    draw_num(64, 9, (unsigned int)pot, 3, COL_YELLOW);
    rect_fast(106, 9, 8, 5, COL_BLUE);
    draw_num(106, 9, (unsigned int)balls_drawn, 2, COL_YELLOW);
    mirror_score();
}

static void draw_called_dot(int n)
{
    int col = n - 1;
    int row = 0;
    while (col >= 15) {
        col -= 15;
        row++;
    }
    rect_fast(2 + col + col + col + col,
              108 + row + row + row + row, 3, 3,
              called[n] ? COL_YELLOW : COL_BLUE);
}

static void draw_called_board(void)
{
    int n, row, col;
    draw_text(2, 100, "SORTEADAS", COL_YELLOW, 1);
    n = 1;
    for (row = 0; row < 5; row++)
        for (col = 0; col < 15; col++) {
            rect_fast(2 + col + col + col + col,
                      108 + row + row + row + row, 3, 3,
                      called[n] ? COL_YELLOW : COL_BLUE);
            n++;
        }
    draw_text(2, 131, "LINHA2X DIAG3X", COL_YELLOW, 1);
    draw_text(2, 139, "CHEIA 10X APOSTA", COL_YELLOW, 1);
}

static void ball_text(int n, char *buf)
{
    int band = 0, t = n - 1, tens = 0, u = n;
    while (t >= 15) {
        t -= 15;
        band++;
    }
    buf[0] = ball_letters[band];
    if (n < 10) {
        buf[1] = (char)('0' + n);
        buf[2] = 0;
    } else {
        while (u >= 10) {
            u -= 10;
            tens++;
        }
        buf[1] = (char)('0' + tens);
        buf[2] = (char)('0' + u);
        buf[3] = 0;
    }
}

static void draw_ball_display(int n)
{
    char buf[4];
    rect_fast(2, 148, 44, 42, COL_BLUE);
    draw_circle(24, 168, 18, COL_RED);
    draw_circle(24, 168, 15, COL_YELLOW);
    if (n <= 0) {
        draw_text(16, 164, "--", COL_BLUE, 2);
    } else {
        ball_text(n, buf);
        draw_text(24 - text_w(buf, 2) / 2, 164, buf, COL_BLUE, 2);
    }
}

static void draw_history(void)
{
    int i, start, n;
    char buf[4];
    rect_fast(48, 168, 80, 14, COL_BLUE);
    draw_text(48, 168, "ULTIMAS", COL_GREEN, 1);
    start = balls_drawn > 5 ? balls_drawn - 5 : 0;
    n = 48;
    for (i = start; i < balls_drawn; i++) {
        ball_text(draw_order[i], buf);
        draw_text(n, 176, buf,
                  i == balls_drawn - 1 ? COL_RED : COL_YELLOW, 1);
        n += 16;
    }
}

static void draw_msg(void)
{
    rect_fast(48, 148, 80, 16, COL_BLUE);
    draw_text(48, 149, msg1, COL_YELLOW, 1);
    draw_text(48, 157, msg2, COL_GREEN, 1);
}

static void set_msg(const char *a, const char *b)
{
    int i;
    for (i = 0; i < 27 && a[i]; i++)
        msg1[i] = a[i];
    msg1[i] = 0;
    for (i = 0; i < 27 && b[i]; i++)
        msg2[i] = b[i];
    msg2[i] = 0;
    draw_msg();
}

/* mensagem com premio: "LINHA! +40" */
static void set_msg_prize(const char *a, int prize, const char *b)
{
    char buf[28];
    int i = 0, j;
    char digits[6];
    int nd = 0, v = prize;
    while (a[i] && i < 20) {
        buf[i] = a[i];
        i++;
    }
    buf[i++] = ' ';
    buf[i++] = '+';
    if (v == 0)
        digits[nd++] = '0';
    while (v > 0) {
        digits[nd++] = (char)('0' + v % 10);
        v /= 10;
    }
    for (j = nd - 1; j >= 0; j--)
        buf[i++] = digits[j];
    buf[i] = 0;
    set_msg(buf, b);
}

static void draw_scene(void)
{
    int k;
    rect_fast(0, 146, 128, 46, COL_BLUE);       /* faixa da bola */
    rect_fast(64, 16, 1, 130, COL_BLUE);
    rect_fast(0, 96, 64, 2, COL_BLUE);
    rect_fast(0, 16, 64, 80, COL_GREEN);        /* jogador */
    rect_fast(0, 98, 64, 48, COL_GREEN);        /* sorteadas */
    rect_fast(65, 16, 63, 130, COL_GREEN);      /* cpu */
    draw_hud();
    for (k = 0; k < 3; k++)
        draw_card(k);
    draw_called_board();
    draw_ball_display(last_ball);
    draw_history();
    draw_text(48, 185, "FOGO SORTEIA BOLA", COL_GREEN, 1);
    draw_msg();
}

/* ---------------- regras: marcar, linhas, cheia ---------------- */
/* Devolve 1 se alguma cartela fechou (cheia) nesta bola. */
static int reveal_ball(void)
{
    int k, i, line, j, idx, prize, hit_player, hit_cpu;
    int full_k, line_prize_total;
    int msg_owner, msg_line, msg_prize;  /* ultima linha premiada */
    msg_owner = -1;
    msg_line = 0;
    msg_prize = 0;
    last_ball = draw_order[balls_drawn];
    balls_drawn++;
    called[last_ball] = 1;
    draw_ball_display(last_ball);
    draw_called_dot(last_ball);
    draw_history();
    hit_player = 0;
    hit_cpu = 0;
    for (k = 0; k < 3; k++)
        for (i = 0; i < 25; i++)
            if (card_num[k][i] == last_ball && !card_mark[k][i]) {
                card_mark[k][i] = 1;
                draw_cell(k, i);
                if (k == 0)
                    hit_player = 1;
                else
                    hit_cpu = 1;
            }
    player_marks = count_marks(0);
    cpu_marks = count_marks(1) + count_marks(2);
    /* linhas, colunas e diagonais novas pagam na hora */
    line_prize_total = 0;
    for (k = 0; k < 3; k++) {
        const unsigned char *lc = line_cells;
        for (line = 0; line < 12; line++, lc += 5) {
            int complete = 1;
            if (card_line_done[k][line])
                continue;
            for (j = 0; j < 5; j++)
                if (!card_mark[k][lc[j]])
                    complete = 0;
            if (!complete)
                continue;
            card_line_done[k][line] = 1;
            prize = (line >= 10) ? 3 * bet : 2 * bet;
            for (j = 0; j < 5; j++) {
                idx = lc[j];
                cell_hi[k][idx] = 1;
                draw_cell(k, idx);
            }
            if (k == 0) {
                score += prize;
                lines_won++;
                line_prize_total += prize;
            } else {
                cpu_score += prize;
                cpu_lines++;
            }
            msg_owner = k;
            msg_line = line;
            msg_prize = prize;
        }
    }
    if (msg_owner >= 0) {
        sfx_start(4);
        if (msg_owner == 0)
            set_msg_prize(msg_line >= 10 ? "DIAGONAL!" :
                          (msg_line < 5 ? "LINHA!" : "COLUNA!"),
                          msg_prize, "VOCE PONTUOU");
        else
            set_msg_prize(msg_line >= 10 ? "CPU DIAGONAL" :
                          (msg_line < 5 ? "CPU LINHA" : "CPU COLUNA"),
                          msg_prize, "CPU PONTUOU");
    }
    /* cartela cheia encerra a rodada (jogador tem prioridade) */
    full_k = -1;
    for (k = 0; k < 3; k++)
        if (count_marks(k) == 25 && full_k < 0)
            full_k = k;
    if (full_k >= 0) {
        prize = 10 * bet;
        if (full_k == 0) {
            score += prize;
            full_cards++;
            set_msg_prize("CARTELA CHEIA!", prize,
                          "FOGO NOVA RODADA");
            sfx_start(5);
        } else {
            cpu_score += prize;
            set_msg_prize("CPU CHEIA", prize, "FOGO NOVA RODADA");
            sfx_start(6);
        }
        draw_hud_values();
        return 1;
    }
    if (line_prize_total == 0) {
        if (hit_player) {
            set_msg("VOCE MARCOU!", "FOGO SORTEIA");
            sfx_start(2);
        } else if (hit_cpu) {
            set_msg("CPU MARCOU", "FOGO SORTEIA");
            sfx_start(3);
        } else {
            set_msg("NINGUEM MARCOU", "FOGO SORTEIA");
            sfx_start(1);
        }
    }
    draw_hud_values();
    return 0;
}

static int max_bet_idx(void)
{
    int i, m = 0;
    for (i = 0; i < 3; i++)
        if (bet_options[i] <= score)
            m = i;
    return m;
}

/* uma rodada: aposta, sorteio, fim. Devolve 1 se o jogo acabou. */
static int play_round(void)
{
    int input, pressed, spin, auto_timer, queued;
    new_round_setup();
    if (bet_idx > max_bet_idx())
        bet_idx = max_bet_idx();
    bet = bet_options[bet_idx];
    game_state = 1;
    draw_scene();
    set_msg("ESCOLHA A APOSTA", "O P MUDA FOGO VAI");
    /* fase da aposta */
    for (;;) {
        input = read_input();
        pressed = input & ~input_prev;
        input_prev = input;
        if (pressed & MOVE_LEFT) {
            bet_idx = bet_idx > 0 ? bet_idx - 1 : max_bet_idx();
            bet = bet_options[bet_idx];
            draw_hud_values();
            sfx_start(1);
        }
        if (pressed & MOVE_RIGHT) {
            bet_idx = bet_idx < max_bet_idx() ? bet_idx + 1 : 0;
            bet = bet_options[bet_idx];
            draw_hud_values();
            sfx_start(1);
        }
        if (pressed & MOVE_FIRE)
            break;
        frame_wait();
        frame_no++;
        sfx_tick(1);
    }
    score -= bet;
    cpu_score -= 2 * bet;
    if (cpu_score < 0)
        cpu_score = 0;
    pot = 3 * bet;
    game_state = 2;
    draw_hud_values();
    set_msg("BOA SORTE!", "FOGO SORTEIA BOLA");
    sfx_start(7);
    /* fase do sorteio: fogo chama a bola, ou chama sozinho */
    spin = 0;
    auto_timer = 105;
    queued = 0;
    for (;;) {
        input = read_input();
        pressed = input & ~input_prev;
        input_prev = input;
        if (spin > 0) {
            if (pressed & MOVE_FIRE)
                queued = 1;
            spin--;
            if (spin > 0 && (spin % 3) == 0) {
                draw_ball_display(rng_below(75) + 1);
                sfx_start(1);
            }
            if (spin == 0) {
                if (reveal_ball()) {
                    game_state = 3;
                    break;
                }
                auto_timer = 105;
                if (queued) {
                    queued = 0;
                    spin = 10;
                }
            }
        } else {
            if (pressed & MOVE_FIRE) {
                spin = 10;
            } else {
                auto_timer--;
                if (auto_timer <= 0)
                    spin = 10;
            }
        }
        frame_wait();
        frame_no++;
        sfx_tick(1);
    }
    /* fim da rodada: espera o fogo */
    for (;;) {
        input = read_input();
        pressed = input & ~input_prev;
        input_prev = input;
        if (pressed & MOVE_FIRE)
            break;
        frame_wait();
        frame_no++;
        sfx_tick(1);
    }
    if (score >= 1000) {
        last_result = 1;
        return 1;
    }
    if (score < 10) {
        last_result = 0;
        return 1;
    }
    return 0;
}

static void game_over_screen(void)
{
    int input, pressed;
    game_state = 4;
    rect_fast(14, 52, 100, 92, COL_GREEN);
    rect_fast(16, 54, 96, 88, COL_BLUE);
    if (last_result) {
        draw_text_c(62, "CAMPEAO DO BINGO!", COL_YELLOW, 1);
        draw_text_c(74, "1000 PONTOS!", COL_RED, 1);
    } else {
        draw_text_c(62, "FIM DE JOGO", COL_RED, 1);
        draw_text_c(74, "SEM PONTOS P APOS", COL_GREEN, 1);
    }
    draw_text(30, 88, "PONTOS", COL_GREEN, 1);
    draw_num(62, 88, (unsigned int)(score < 0 ? 0 : score), 5,
             COL_YELLOW);
    draw_text(30, 98, "CPU", COL_GREEN, 1);
    draw_num(62, 98, (unsigned int)(cpu_score < 0 ? 0 : cpu_score),
             5, COL_YELLOW);
    draw_text(30, 108, "RODADAS", COL_GREEN, 1);
    draw_num(62, 108, (unsigned int)round_no, 2, COL_YELLOW);
    draw_text(30, 118, "LINHAS", COL_GREEN, 1);
    draw_num(62, 118, (unsigned int)lines_won, 2, COL_YELLOW);
    if ((unsigned int)score > hi_score && score > 0)
        draw_text_c(130, "NOVO RECORDE!", COL_RED, 1);
    input_prev = read_input();
    for (;;) {
        input = read_input();
        pressed = input & ~input_prev;
        input_prev = input;
        if (pressed & MOVE_FIRE)
            return;
        frame_wait();
        frame_no++;
        sfx_tick(1);
    }
}

static void play_game(void)
{
    score = 100;
    cpu_score = 200;
    round_no = 0;
    lines_won = 0;
    cpu_lines = 0;
    full_cards = 0;
    bet_idx = 0;
    bet = bet_options[0];
    rng_state = (unsigned int)(ticks * 7U + 24681U);
    input_prev = read_input();
    for (;;) {
        round_no++;
        if (play_round())
            break;
    }
    if ((unsigned int)score > hi_score)
        hi_score = (unsigned int)score;
    mirror_score();
    game_over_screen();
}

/* ---------------- titulo ---------------- */
static void draw_title(void)
{
    int i;
    static const unsigned char ball_col[5] = {
        COL_YELLOW, COL_RED, COL_BLUE, COL_YELLOW, COL_RED
    };
    char buf[2];
    rect_fast(0, 0, 128, 192, COL_BLUE);
    draw_text_c(14, "BINGO", COL_RED, 4);
    draw_text_c(12, "BINGO", COL_YELLOW, 4);
    draw_text_c(36, "GAME - MC-1000", COL_GREEN, 2);
    draw_text_c(52, "PC-6001", COL_GREEN, 1);
    rect_fast(4, 62, 120, 38, COL_GREEN);
    buf[1] = 0;
    for (i = 0; i < 5; i++) {
        draw_circle(20 + i * 22, 81, 10, ball_col[i]);
        buf[0] = ball_letters[i];
        draw_text(20 + i * 22 - 3, 77, buf,
                  ball_col[i] == COL_YELLOW ? COL_BLUE : COL_YELLOW,
                  2);
    }
    draw_text_c(106, "SUA CARTELA CONTRA 2 DA CPU", COL_YELLOW, 1);
    draw_text_c(116, "LINHA2X DIAG3X CHEIA10X", COL_GREEN, 1);
    draw_text_c(126, "APOSTE E CHAME AS BOLAS", COL_GREEN, 1);
    draw_text_c(140, "MARCELO COELHO SILVA", COL_YELLOW, 1);
    if (hi_score > 0) {
        draw_text(34, 152, "RECORDE", COL_GREEN, 1);
        draw_num(66, 152, hi_score, 5, COL_YELLOW);
    }
}

static void title_screen(void)
{
    int input, prev = 0xFFFF;
    game_state = 0;
    draw_title();
    for (;;) {
        input = read_input();
        if ((input & MOVE_FIRE) && !(prev & MOVE_FIRE)) {
            control_joystick_mode = input_fire_joy && !input_fire_key;
            return;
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
    score = 0;
    cpu_score = 0;
    bet = 10;
    round_no = 0;
    balls_drawn = 0;
    last_ball = 0;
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
    }
    return 0;
}
