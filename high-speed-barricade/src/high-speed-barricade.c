/*
 * HIGH SPEED BARRICADE MC-1000 - conversao homebrew para o
 * CCE MC-1000
 * -------------------------------------------------------
 * Implementacao ORIGINAL, escrita do zero em C (z88dk, alvo
 * +mc1000), recriando as regras classicas do duelo de
 * rastros (High Speed Barricade, AX-1, ASCII, PC-6001
 * Mode 1, 1982) a partir da descricao das regras: o jogador
 * e o(s) oponente(s) de computador avancam sem parar e
 * deixam rastros solidos atras de si; bater na parede, num
 * rastro (o proprio ou o do adversario) ou de frente com
 * outro corredor elimina o corredor; vence a rodada quem
 * sobreviver por ultimo. Rodadas seguidas, velocidade
 * crescente a cada rodada e dentro da rodada, placar de
 * rodadas vencidas (primeiro a 5 vence a partida) e mais
 * oponentes conforme as rodadas avancam (1, depois 2,
 * depois 3). Nenhuma ROM foi baixada e nenhum codigo,
 * desenho ou som do original foi copiado: arena, IA e sons
 * sao originais, feitos para o hardware do MC-1000.
 * Sequencia 06 do conjunto "Jogos PC 6001 - MC 1000".
 * Preparado pelo Dr. Marcelo Coelho Silva, advogado OAB-ES 28266.
 *
 * Motor no padrao dos portes anteriores (Freeway/H.E.R.O./
 * Pitfall!/Turpin MC-1000):
 *  - Modo de jogo (gaming) do MC-1000: fita principal
 *    -subtype=gaming (TLOAD, origem 0x0100, entrada 0x0200),
 *    pagina de variaveis 0x0100-0x01FF reinicializada na
 *    partida, placar espelhado em MC_SCOREA/MC_SCOREB e IRQ
 *    da ROM NAO encadeada (servicos de musica/shape/teclado
 *    desligados; eles mexem no AY e na tela no meio do quadro).
 *  - IRQ propria de 368 Hz so contando ticks; o passo dos
 *    corredores e compensado pelo relogio (periodo em ticks),
 *    nao pela taxa de quadros.
 *  - Matriz de teclado/joystick lida direto pelo AY-3-8910,
 *    registrador de direcao (reg7) reescrito a cada varredura.
 *    Joystick 1 em paralelo a linha Y1 (sobe=I, desce=Q,
 *    esquerda=Y, direita=1, fogo=9): quem comeca escolhe o
 *    modo - fogo = joystick (Q desce); M/espaco = teclado
 *    (Q sobe, A desce, O/P lados). Sem isso Q geraria
 *    sobe+desce e cancelaria.
 *  - MC6847 em CG6: 128x192, 4 cores, 2 bits/pixel, VRAM em
 *    0x8000 (32 bytes/linha, 6 KB), porta 0x80 = 0x98:
 *    bit7 A/G=1, bits4-2 GM=110 (CG6), bit1 CSS=0, bit0=0.
 *    CSS=0 (verde/amarelo/azul/vermelho) e o certo aqui:
 *    azul e a arena, verde e o rastro do jogador, vermelho
 *    e o rastro do oponente principal (perigo), amarelo sao
 *    a moldura, a cabeca do jogador e o segundo oponente.
 *    O CSS=1 (buff/ciano/magenta/laranja) trocaria a arena
 *    azul por magenta e tiraria o verde do jogador.
 *  - Desenho incremental: a arena e desenhada uma vez por
 *    rodada; a cada passo so a celula que vira rastro e a
 *    nova cabeca sao desenhadas (2x2 px por celula da grade
 *    de 60x84) - nada de apagar a tela toda por quadro.
 *
 * Controles: direcoes viram o corredor (a re nao e aceita);
 * a direcao pedida fica guardada e vale no proximo passo.
 * Fogo/M/espaco comeca a partida e avanca as telas.
 */

#include <stdint.h>
#include <string.h> /* memcpy */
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

#define GRID_W      60          /* arena 60x84 celulas de 2px */
#define GRID_H      84
#define ARENA_X     4           /* canto da arena em pixels */
#define ARENA_Y     20
#define MAX_RACERS  4           /* jogador + ate 3 oponentes */
#define WINS_NEEDED 5           /* rodadas para vencer a partida */

/* direcoes 0..3: direita, esquerda, baixo, cima */
#define DIR_R 0
#define DIR_L 1
#define DIR_D 2
#define DIR_U 3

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
    {'J', {3,1,1,5,2}}, {'K', {5,5,6,5,5}}, {'L', {4,4,4,4,7}},
    {'M', {5,7,7,5,5}}, {'N', {5,7,7,7,5}}, {'O', {2,5,5,5,2}},
    {'P', {6,5,6,4,4}}, {'Q', {2,5,5,6,3}}, {'R', {6,5,6,5,5}},
    {'S', {3,4,2,1,6}}, {'T', {7,2,2,2,2}}, {'U', {5,5,5,5,7}},
    {'V', {5,5,5,5,2}}, {'W', {5,5,7,7,5}}, {'X', {5,5,2,5,5}},
    {'Y', {5,5,2,2,2}}, {'Z', {7,1,2,4,7}},
    {'-', {0,0,7,0,0}}, {'!', {2,2,2,0,2}},
    {'/', {1,1,2,4,4}},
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
    int n = 0;
    while (s[n])
        n++;
    return n * 4 * scale - scale;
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
 * Canal A: efeitos. Ruido no canal C: explosao.
 * Mixer 0x5C: IOA saida (bit6=1), IOB entrada (bit7=0), tom A
 * ligado, tons B/C desligados, ruido so no C. A varredura da
 * matriz reescreve este mesmo valor no reg7. */
static int sfx_frames;
static int sfx_kind; /*1 bipe 2 largada 3 velocidade 4 explosao
                        5 derrota 6 vitoria 7 recorde*/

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

static void sfx_start(int kind)
{
    static const unsigned char len[8] = {
        0, 10, 26, 14, 34, 46, 54, 48
    };
    sfx_kind = kind;
    sfx_frames = len[kind];
}

static void sfx_tick(int dt)
{
    if (sfx_frames <= 0)
        return;
    sfx_frames -= dt;
    if (sfx_frames <= 0) {
        ay_tone(0, 0, 0);
        ay_noise(16, 0);
    } else if (sfx_kind == 4) {         /* explosao */
        ay_noise(6, 13);
        ay_tone(0, 420 + (30 - sfx_frames) * 10, 8);
    } else if (sfx_kind == 3) {         /* velocidade sobe */
        ay_tone(0, 500, 9);
    } else if (sfx_kind == 5) {         /* derrota: tom desce */
        ay_tone(0, 700 - sfx_frames * 10, 12);
    } else {                            /* bipe/largada/vitoria:
                                           tom sobe */
        ay_tone(0, 110 + sfx_frames * 3, 11);
    }
}

/* ---------------- estado exposto (smoke test le pelo .map) -- */
int head_x[MAX_RACERS], head_y[MAX_RACERS];   /* celulas */
int head_dir[MAX_RACERS];
int head_alive[MAX_RACERS];                   /* 1 vivo, 0 fora */
int player_x, player_y;                       /* espelho do jogador */
unsigned int score;
int round_no;                   /* rodada atual, de 1 em diante */
int player_wins, cpu_wins;      /* placar de rodadas */
int opponents;                  /* oponentes nesta rodada: 1..3 */
int speed_level;                /* nivel de velocidade atual */
int round_result;               /* 0 jogando 1 jogador 2 cpu 3 empate */
int match_over;                 /* 1 quando alguem chega a 5 */
int steps_count;                /* passos dados na rodada */
int cpu_crashes;                /* oponentes que bateram (partida) */
int player_crashes;             /* vezes que o jogador bateu */

static unsigned int hi_score;
static int frame_no;
static unsigned int rng_state;
static int queued_dir;          /* direcao pedida pelo jogador */
static int round_steps_total;   /* passos desde a largada */
static int ai_wait[MAX_RACERS]; /* passos ate reavaliar o rumo */

/* ocupacao da arena: 1 bit por celula, rastro e parede */
static unsigned char occ[(GRID_W * GRID_H) / 8];
static const unsigned char bit_mask[8] = {
    0x80, 0x40, 0x20, 0x10, 0x08, 0x04, 0x02, 0x01
};
/* base de cada linha da grade em occ (y * GRID_W), para a IA
 * nao multiplicar a cada celula examinada */
static const unsigned int row_base[GRID_H] = {
    0,60,120,180,240,300,360,420,480,540,600,660,720,780,840,900,
    960,1020,1080,1140,1200,1260,1320,1380,1440,1500,1560,1620,
    1680,1740,1800,1860,1920,1980,2040,2100,2160,2220,2280,2340,
    2400,2460,2520,2580,2640,2700,2760,2820,2880,2940,3000,3060,
    3120,3180,3240,3300,3360,3420,3480,3540,3600,3660,3720,3780,
    3840,3900,3960,4020,4080,4140,4200,4260,4320,4380,4440,4500,
    4560,4620,4680,4740,4800,4860,4920,4980
};
static const int dir_idx[4] = { 1, -1, GRID_W, -GRID_W };
static const signed char dir_dx[4] = { 1, -1, 0, 0 };
static const signed char dir_dy[4] = { 0, 0, 1, -1 };
static const unsigned char dir_opp[4] = { DIR_L, DIR_R, DIR_U, DIR_D };
/* virar a esquerda/direita de quem anda (relativo ao rumo) */
static const unsigned char dir_left[4] = { DIR_U, DIR_D, DIR_R, DIR_L };
static const unsigned char dir_right[4] = { DIR_D, DIR_U, DIR_L, DIR_R };
/* cores: jogador verde, oponentes vermelho/amarelo/xadrez */
static const unsigned char trail_col[MAX_RACERS] = {
    COL_GREEN, COL_RED, COL_YELLOW, COL_RED
};
static const unsigned char head_col[MAX_RACERS] = {
    COL_YELLOW, COL_YELLOW, COL_RED, COL_GREEN
};

static int rng_next(void)
{
    /* xorshift16: barato no Z80, sem multiplicacao */
    rng_state ^= (unsigned int)(rng_state << 7);
    rng_state ^= (unsigned int)(rng_state >> 9);
    rng_state ^= (unsigned int)(rng_state << 8);
    return (int)(rng_state >> 8) & 0xFF;
}

static int cell_blocked(int x, int y)
{
    int idx;
    if (x < 0 || x >= GRID_W || y < 0 || y >= GRID_H)
        return 1;                       /* parede da arena */
    idx = (int)row_base[y] + x;
    if (occ[idx >> 3] & bit_mask[idx & 7])
        return 1;                       /* rastro solido */
    return 0;
}

static void cell_occupy(int x, int y)
{
    int idx = (int)row_base[y] + x;
    occ[idx >> 3] = (unsigned char)(occ[idx >> 3] |
                                    bit_mask[idx & 7]);
}

/* desenha uma celula 2x2; o 3o oponente e xadrez
 * vermelho/amarelo para se distinguir dos outros rastros */
static void draw_cell(int who, int x, int y, int head)
{
    int px = ARENA_X + x * 2;
    int py = ARENA_Y + y * 2;
    if (head) {
        rect_fast(px, py, 2, 2, head_col[who]);
    } else if (who == 3) {
        plot(px, py, COL_RED);
        plot(px + 1, py, COL_YELLOW);
        plot(px, py + 1, COL_YELLOW);
        plot(px + 1, py + 1, COL_RED);
    } else {
        rect_fast(px, py, 2, 2, trail_col[who]);
    }
}

static int mirror_rest;         /* pontos ainda nao espelhados */

static void mirror_score(void)
{
    mirror_rest = 0;
    *(volatile unsigned char *)0x0123 =
        (unsigned char)(score / 10 > 255 ? 255 : score / 10);
    *(volatile unsigned char *)0x0124 =
        (unsigned char)(hi_score / 10 > 255 ? 255 : hi_score / 10);
}

static void add_score(int points)
{
    score = (unsigned int)((int)score + points);
    mirror_rest += points;
    while (mirror_rest >= 10) {
        mirror_rest -= 10;
        if (*(volatile unsigned char *)0x0123 < 255)
            *(volatile unsigned char *)0x0123 =
                (unsigned char)(*(volatile unsigned char *)0x0123 + 1);
    }
}

/* ---------------- HUD e arena ---------------- */

static int hud_wins_p, hud_wins_c, hud_round, hud_speed;
static unsigned int hud_score;

static void draw_pips(int x, int wins, unsigned char c)
{
    int i;
    rect_fast(x, 11, 5 * 6, 4, COL_BLUE);
    for (i = 0; i < wins && i < WINS_NEEDED; i++)
        rect_fast(x + i * 6, 11, 4, 4, c);
}

static void draw_hud(int force)
{
    if (force) {
        rect_fast(0, 0, 128, 18, COL_BLUE);
        draw_text(2, 3, "VOCE", COL_GREEN, 1);
        draw_text(36, 3, "CPU", COL_RED, 1);
        draw_text(58, 3, "ROD", COL_YELLOW, 1);
        draw_text(82, 3, "VEL", COL_YELLOW, 1);
        hud_wins_p = hud_wins_c = hud_round = hud_speed = -1;
        hud_score = 0xFFFFU;
    }
    if (player_wins != hud_wins_p) {
        hud_wins_p = player_wins;
        draw_pips(2, player_wins, COL_GREEN);
    }
    if (cpu_wins != hud_wins_c) {
        hud_wins_c = cpu_wins;
        draw_pips(36, cpu_wins, COL_RED);
    }
    if (round_no != hud_round) {
        hud_round = round_no;
        rect_fast(70, 3, 9, 5, COL_BLUE);
        draw_num(70, 3, (unsigned int)round_no, 2, COL_YELLOW);
    }
    if (speed_level != hud_speed) {
        hud_speed = speed_level;
        rect_fast(94, 3, 9, 5, COL_BLUE);
        draw_num(94, 3, (unsigned int)speed_level, 2, COL_YELLOW);
    }
    if (force == 2)
        hud_score = 0xFFFFU;
    if (score != hud_score &&
        (force == 2 || score < hud_score ||
         score >= hud_score + 10U)) {
        hud_score = score;
        rect_fast(104, 3, 22, 5, COL_BLUE);
        draw_num(104, 3, score, 5, COL_YELLOW);
        rect_fast(104, 11, 22, 5, COL_BLUE);
        draw_text(104, 11, "PTS", COL_GREEN, 1);
    }
}

/* arena limpa: moldura amarela, interior azul, rastros fora.
 * So na largada de cada rodada - durante o duelo o desenho
 * e incremental, celula a celula. */
static void draw_arena(void)
{
    rect_fast(2, 18, 124, 172, COL_YELLOW);
    rect_fast(ARENA_X, ARENA_Y, GRID_W * 2, GRID_H * 2, COL_BLUE);
}

static void banner(const char *line1, const char *line2, int frames)
{
    int i;
    rect_fast(14, 78, 100, 36, COL_YELLOW);
    rect_fast(16, 80, 96, 32, COL_BLUE);
    draw_text_c(86, line1, COL_YELLOW, 2);
    if (line2)
        draw_text_c(102, line2, COL_GREEN, 1);
    for (i = 0; i < frames; i++) {
        sfx_tick(1);
        frame_wait();
        frame_no++;
    }
}

/* ---------------- inteligencia dos oponentes ----------------
 * A cada passo o oponente olha reto, para a esquerda e para
 * a direita (a re nunca entra): pontua cada rumo pelo
 * comprimento livre a frente, pelo espaco livre numa janela
 * adiante e por uma pitada de acaso, e escolhe o melhor.
 * Nas primeiras rodadas o acaso e o erro sao maiores; com as
 * rodadas o oponente fica mais frio. E uma IA original e
 * simples, nao a do programa de 1982. */

/* quantas celulas livres em linha reta a partir de (x,y) */
static int ray_free(int x, int y, int dir, int limit)
{
    int n = 0;
    int idx = (int)row_base[y] + x;
    while (n < limit) {
        x += dir_dx[dir];
        y += dir_dy[dir];
        idx += dir_idx[dir];
        if (x < 0 || x >= GRID_W || y < 0 || y >= GRID_H)
            break;
        if (occ[idx >> 3] & bit_mask[idx & 7])
            break;
        n++;
    }
    return n;
}

/* espaco livre numa janela 5x5 centrada 3 celulas adiante:
 * quem entra num beco sem saida perde, mesmo com a reta livre */
static int space_ahead(int x, int y, int dir)
{
    int cx = x + dir_dx[dir] * 3;
    int cy = y + dir_dy[dir] * 3;
    int dx, dy, free_cells = 0;
    for (dy = -2; dy <= 2; dy++) {
        int yy = cy + dy;
        int idx;
        unsigned char mask;
        const unsigned char *byte_ptr;
        if (yy < 0 || yy >= GRID_H)
            continue;
        idx = (int)row_base[yy] + cx - 2;
        byte_ptr = occ + (idx >> 3);
        mask = bit_mask[idx & 7];
        for (dx = -2; dx <= 2; dx++) {
            int xx = cx + dx;
            if (xx >= 0 && xx < GRID_W && !(*byte_ptr & mask))
                free_cells++;
            mask = (unsigned char)(mask >> 1);
            if (mask == 0) {
                mask = 0x80;
                byte_ptr++;
            }
        }
    }
    return free_cells;
}

static int ai_choose(int who)
{
    int cur = head_dir[who];
    int cand[3];
    int value[3];
    int i, best, noise, err;
    cand[0] = cur;
    cand[1] = dir_left[cur];
    cand[2] = dir_right[cur];
    noise = 15;                         /* mascara do acaso */
    if (round_no >= 3)
        noise = 7;
    if (round_no >= 5)
        noise = 3;
    for (i = 0; i < 3; i++) {
        int dir = cand[i];
        int nx = head_x[who] + dir_dx[dir];
        int ny = head_y[who] + dir_dy[dir];
        int ray = ray_free(head_x[who], head_y[who], dir, 14);
        if (ray == 0) {
            value[i] = -1000;           /* bate no passo seguinte */
        } else {
            value[i] = ray * 4 + space_ahead(nx, ny, dir);
            if (i == 0)
                value[i] += 8;          /* prefere seguir reto */
            /* leve atracao pelo jogador: duelo, nao passeio */
            if (nx < head_x[0] && dir == DIR_R)
                value[i] += 3;
            if (nx > head_x[0] && dir == DIR_L)
                value[i] += 3;
            if (ny < head_y[0] && dir == DIR_D)
                value[i] += 3;
            if (ny > head_y[0] && dir == DIR_U)
                value[i] += 3;
            value[i] += rng_next() & noise;
        }
    }
    /* erro humano ocasional: escolhe outro rumo nao fatal */
    err = 9 - round_no;                 /* em 128: ~6% na rodada 1 */
    if (err < 1)
        err = 1;
    if ((rng_next() & 127) < err) {
        int pick = rng_next() & 3;
        if (pick == 3)
            pick = 0;
        if (value[pick] > -1000)
            return cand[pick];
    }
    best = 0;
    for (i = 1; i < 3; i++)
        if (value[i] > value[best])
            best = i;
    return cand[best];
}

/* ---------------- o passo do duelo ----------------
 * Todos avancam ao mesmo tempo: primeiro calculam-se os
 * destinos e as batidas (parede, rastro e encontro de
 * frente, dois corredores entrando na mesma celula), so
 * depois quem sobreviveu anda e deixa rastro. */
static int step_duel(void)
{
    int nx[MAX_RACERS], ny[MAX_RACERS], dead[MAX_RACERS];
    int i, j, racers, cpu_alive;

    racers = opponents + 1;
    if (head_alive[0] && queued_dir != dir_opp[head_dir[0]])
        head_dir[0] = queued_dir;
    for (i = 1; i < racers; i++)
        if (head_alive[i]) {
            /* avaliacao completa so com obstaculo perto ou a
             * cada poucos passos: com a reta livre o oponente
             * segue o rumo (e o Z80 respira com 3 oponentes) */
            if (ai_wait[i] > 0 &&
                ray_free(head_x[i], head_y[i], head_dir[i], 6) > 5) {
                ai_wait[i]--;
            } else {
                head_dir[i] = ai_choose(i);
                ai_wait[i] = 3;
            }
        }

    for (i = 0; i < racers; i++) {
        dead[i] = 0;
        nx[i] = head_x[i] + dir_dx[head_dir[i]];
        ny[i] = head_y[i] + dir_dy[head_dir[i]];
        if (head_alive[i] && cell_blocked(nx[i], ny[i]))
            dead[i] = 1;                /* parede ou rastro */
    }
    for (i = 0; i < racers; i++)
        for (j = i + 1; j < racers; j++)
            if (head_alive[i] && head_alive[j] &&
                nx[i] == nx[j] && ny[i] == ny[j]) {
                dead[i] = 1;            /* encontro de frente */
                dead[j] = 1;
            }

    for (i = 0; i < racers; i++) {
        if (!head_alive[i])
            continue;
        if (dead[i]) {
            head_alive[i] = 0;
            /* marca da batida sobre a cabeca */
            plot(ARENA_X + head_x[i] * 2, ARENA_Y + head_y[i] * 2,
                 COL_YELLOW);
            plot(ARENA_X + head_x[i] * 2 + 1,
                 ARENA_Y + head_y[i] * 2 + 1, COL_YELLOW);
            plot(ARENA_X + head_x[i] * 2 + 1,
                 ARENA_Y + head_y[i] * 2, COL_RED);
            plot(ARENA_X + head_x[i] * 2,
                 ARENA_Y + head_y[i] * 2 + 1, COL_RED);
            if (i == 0) {
                player_crashes++;
            } else {
                cpu_crashes++;
                add_score(100);
            }
            sfx_start(4);               /* explosao */
        } else {
            draw_cell(i, head_x[i], head_y[i], 0);   /* vira rastro */
            head_x[i] = nx[i];
            head_y[i] = ny[i];
            cell_occupy(nx[i], ny[i]);
            draw_cell(i, nx[i], ny[i], 1);           /* nova cabeca */
        }
    }
    player_x = head_x[0];
    player_y = head_y[0];
    steps_count++;
    round_steps_total++;
    if (head_alive[0])
        add_score(2);                   /* pontos por sobreviver */

    cpu_alive = 0;
    for (i = 1; i < racers; i++)
        if (head_alive[i])
            cpu_alive++;
    if (!head_alive[0] && cpu_alive == 0)
        return 3;                       /* empate: todos bateram */
    if (!head_alive[0])
        return 2;                       /* CPU vence a rodada */
    if (cpu_alive == 0)
        return 1;                       /* jogador vence a rodada */
    return 0;
}

/* periodo do passo em ticks de 368 Hz: a velocidade sobe
 * com o nivel (rodada + aceleracoes dentro da rodada) */
static int step_period(void)
{
    int period = 34 - speed_level * 3;
    if (period < 12)
        period = 12;
    return period;
}

static void input_to_dir(int input)
{
    if (input & MOVE_RIGHT)
        queued_dir = DIR_R;
    if (input & MOVE_LEFT)
        queued_dir = DIR_L;
    if (input & MOVE_DOWN)
        queued_dir = DIR_D;
    if (input & MOVE_UP)
        queued_dir = DIR_U;
}

/* posicoes de largada, frente a frente como no duelo */
static void setup_round(void)
{
    static const unsigned char start_x[MAX_RACERS] = { 10, 49, 30, 30 };
    static const unsigned char start_y[MAX_RACERS] = { 42, 42, 10, 73 };
    static const unsigned char start_d[MAX_RACERS] = {
        DIR_R, DIR_L, DIR_D, DIR_U
    };
    int i, racers;
    opponents = 1 + (round_no - 1) / 2;
    if (opponents > 3)
        opponents = 3;
    racers = opponents + 1;
    memset(occ, 0, sizeof(occ));
    for (i = 0; i < MAX_RACERS; i++) {
        head_x[i] = start_x[i];
        head_y[i] = start_y[i];
        head_dir[i] = start_d[i];
        head_alive[i] = 0;
        ai_wait[i] = 0;
    }
    for (i = 0; i < racers; i++) {
        head_alive[i] = 1;
        cell_occupy(head_x[i], head_y[i]);
    }
    player_x = head_x[0];
    player_y = head_y[0];
    queued_dir = DIR_R;
    steps_count = 0;
    round_steps_total = 0;
    round_result = 0;
    speed_level = round_no;
    draw_arena();
    draw_hud(1);
    for (i = 0; i < racers; i++)
        draw_cell(i, head_x[i], head_y[i], 1);
}

/* joga uma partida inteira: rodadas ate alguem vencer 5 */
static void play_game(void)
{
    score = 0;
    player_wins = 0;
    cpu_wins = 0;
    round_no = 1;
    cpu_crashes = 0;
    player_crashes = 0;
    match_over = 0;
    rng_state = (unsigned int)(ticks + 12345U);
    mirror_score();

    while (!match_over) {
        int result, i;
        unsigned int last_step, speed_timer;
        char buf[10];

        setup_round();
        buf[0] = 'R'; buf[1] = 'O'; buf[2] = 'D'; buf[3] = 'A';
        buf[4] = 'D'; buf[5] = 'A'; buf[6] = ' ';
        buf[7] = (char)('0' + (round_no / 10) % 10);
        buf[8] = (char)('0' + round_no % 10);
        buf[9] = 0;
        /* contagem da largada: ja da para escolher o rumo */
        rect_fast(14, 78, 100, 36, COL_YELLOW);
        rect_fast(16, 80, 96, 32, COL_BLUE);
        draw_text_c(86, buf, COL_YELLOW, 2);
        draw_text_c(102, "NAO BATA NO RASTRO", COL_GREEN, 1);
        sfx_start(1);
        for (i = 0; i < 36; i++) {
            input_to_dir(read_input());
            sfx_tick(1);
            frame_wait();
            frame_no++;
        }
        draw_arena();
        for (i = 0; i < opponents + 1; i++)
            draw_cell(i, head_x[i], head_y[i], 1);
        sfx_start(2);                   /* largada */

        result = 0;
        last_step = ticks;
        speed_timer = ticks;
        while (result == 0) {
            int guard = 0;
            input_to_dir(read_input());
            while ((int)(ticks - last_step) >= step_period() &&
                   result == 0 && guard < 4) {
                last_step += (unsigned int)step_period();
                result = step_duel();
                guard++;
            }
            if (guard == 4)
                last_step = ticks;      /* atraso nao vira salto */
            if (ticks - speed_timer >= 368U * 6U) {
                speed_timer += 368U * 6U;
                if (step_period() > 12) {
                    speed_level++;      /* acelera na rodada */
                    sfx_start(3);
                }
            }
            draw_hud(0);
            sfx_tick(1);
            frame_wait();
            frame_no++;
        }
        round_result = result;
        if (result == 1) {
            player_wins++;
            add_score(250);
            sfx_start(6);
            draw_hud(2);
            banner("VOCE VENCEU", "RODADA SUA", 60);
        } else if (result == 2) {
            cpu_wins++;
            sfx_start(5);
            draw_hud(2);
            banner("CPU VENCEU", "RODADA DA CPU", 60);
        } else {
            sfx_start(1);
            draw_hud(2);
            banner("EMPATE", "NINGUEM PONTUA", 60);
        }
        sound_off();
        if (player_wins >= WINS_NEEDED || cpu_wins >= WINS_NEEDED)
            match_over = 1;
        else
            round_no++;
    }
}

/* ---------------- titulo e fim de partida ---------------- */

static void draw_title(void)
{
    round_no = 1;
    player_wins = 0;
    cpu_wins = 0;
    opponents = 1;
    speed_level = 1;
    score = 0;
    rect_fast(0, 0, 128, 192, COL_BLUE);
    draw_hud(1);
    draw_arena();
    /* rastros decorativos originais atras do painel */
    rect_fast(5, 70, 2, 70, COL_GREEN);
    rect_fast(121, 50, 2, 70, COL_YELLOW);
    rect_fast(18, 34, 52, 4, COL_RED);
    rect_fast(18, 34, 4, 30, COL_RED);
    rect_fast(8, 44, 112, 104, COL_YELLOW);
    rect_fast(10, 46, 108, 100, COL_BLUE);
    draw_text_c(54, "HIGH SPEED", COL_RED, 2);
    draw_text_c(52, "HIGH SPEED", COL_YELLOW, 2);
    draw_text_c(70, "BARRICADE", COL_RED, 3);
    draw_text_c(68, "BARRICADE", COL_GREEN, 3);
    draw_text_c(92, "MC-1000", COL_YELLOW, 2);
    draw_text_c(110, "DEIXE SEU RASTRO", COL_GREEN, 1);
    draw_text_c(118, "NAO BATA EM NADA", COL_GREEN, 1);
    draw_text_c(128, "VENCA 5 RODADAS", COL_RED, 1);
    draw_text_c(156, "DR MARCELO COELHO SILVA", COL_YELLOW, 1);
    draw_text_c(164, "ADVOGADO OAB-ES 28266", COL_YELLOW, 1);
}

static void title_screen(void)
{
    int input, prev;
    draw_title();
    prev = 0xFFFF;
    for (;;) {
        input = read_input();
        if ((input & MOVE_FIRE) && !(prev & MOVE_FIRE)) {
            control_joystick_mode =
                input_fire_joy && !input_fire_key;
            return;
        }
        prev = input;
        frame_wait();
        frame_no++;
        if ((frame_no & 15) == 0) {
            rect_fast(12, 176, 104, 12, COL_BLUE);
            if ((frame_no >> 4) & 1) {
                draw_text_c(176, "M TECLADO", COL_YELLOW, 1);
                draw_text_c(182, "FOGO JOYSTICK", COL_YELLOW, 1);
            }
        }
    }
}

static void game_over_screen(void)
{
    int input, prev;
    rect_fast(14, 52, 100, 88, COL_YELLOW);
    rect_fast(16, 54, 96, 84, COL_BLUE);
    if (player_wins >= WINS_NEEDED) {
        draw_text_c(64, "VITORIA!", COL_RED, 2);
        draw_text_c(62, "VITORIA!", COL_GREEN, 2);
    } else {
        draw_text_c(64, "DERROTA", COL_GREEN, 2);
        draw_text_c(62, "DERROTA", COL_RED, 2);
    }
    draw_text(26, 84, "RODADAS", COL_GREEN, 1);
    draw_num(58, 84, (unsigned int)player_wins, 1, COL_YELLOW);
    draw_text(62, 84, "-", COL_YELLOW, 1);
    draw_num(66, 84, (unsigned int)cpu_wins, 1, COL_YELLOW);
    draw_text(26, 96, "PONTOS", COL_GREEN, 1);
    draw_num(58, 96, score, 5, COL_YELLOW);
    draw_text(26, 108, "RECORDE", COL_GREEN, 1);
    draw_num(58, 108, hi_score, 5, COL_YELLOW);
    draw_text_c(126, "FOGO VOLTA", COL_GREEN, 1);
    prev = 0xFFFF;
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
    frame_no = 0;
    __asm__("\tdi\n");
    gaming_mode_init();
    z80_outp(0x80, 0x98);               /* MC6847 CG6, CSS=0 */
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
