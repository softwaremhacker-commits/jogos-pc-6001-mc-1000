/*
 * BREAK THROUGH MC-1000 - conversao homebrew para o CCE MC-1000
 * -------------------------------------------------------------
 * EXIGE ROM B + expansao PL48 (48 KB de RAM): nao roda no
 * MC-1000 base de 16 KB nem so com a ROM A. Conjunto
 * "PC 6001 - PL48 + MC 1000", pedido de Marcelo Coelho Silva
 * em 2026-12-18. Nao publicado ainda.
 *
 * Implementacao ORIGINAL, escrita do zero em C (z88dk, alvo
 * +mc1000), a partir do titulo e dos dados publicos do
 * Break Through da Compac para o NEC PC-6001 (Mode 2, Page 2
 * = 32 KB, conforme o catalogo de candidatos do PC-6001).
 * Nao foi localizada descricao publica detalhada da jogabilidade
 * original; a leitura adotada e a do genero sugerido pelo
 * titulo na epoca: abrir caminho ("break through") atraves de
 * muralhas de blocos com raquete e bola, aqui no escopo maior
 * que os 48 KB permitem (12 muralhas, multibola, capsulas,
 * laser, blocos explosivos e de aco, combo e particulas).
 * Nenhuma ROM foi baixada e nenhum codigo, desenho ou som do
 * original foi copiado: layouts, sprites e sons sao originais.
 * Credito: Preparado por Marcelo Coelho Silva.
 *
 * Motor reaproveitado dos portes anteriores (Freeway/H.E.R.O./
 * Pitfall!/Break Out MC-1000, provados no MAME4droid):
 *  - Modo de jogo do MC-1000: fita principal -subtype=gaming
 *    (TLOAD, origem 0x0100, entrada 0x0200), pagina de variaveis
 *    0x0100-0x01FF reinicializada na partida, placar espelhado em
 *    MC_SCOREA/MC_SCOREB e IRQ da ROM NAO encadeada. A versao
 *    BASIC (LOAD+RUN) e reserva e tambem exige PL48 + ROM B.
 *  - Memoria PL48: RAM 0x0000-0xBFFF, mas 0x8000-0x9FFF e a
 *    janela comutada da VRAM; codigo/dados/BSS ficam abaixo de
 *    0x8000 (conferido no.map) e a VRAM CG6 segue em 0x8000.
 *  - MC6847 em CG6: 128x192, 4 cores, VRAM em 0x8000, porta
 *    0x80 = 0x98 (CSS=0: verde/amarelo/azul/vermelho). CSS=0 e o
 *    certo aqui: fundo azul escuro do ceu noturno, fileiras em
 *    vermelho/amarelo/verde, aco verde com rebite amarelo,
 *    explosivo vermelho piscando e bola amarela de centro
 *    vermelho. CSS=1 (buff/ciano/magenta/laranja) daria fundo
 *    magenta e tiraria o verde da raquete e o vermelho do perigo.
 *  - Desenho incremental: muralha desenhada uma vez por fase;
 *    bloco quebrado apagado sozinho; bolas, capsula, laser e
 *    particulas apagados so no retangulo antigo (com redesenho
 *    dos blocos vivos sobrepostos). Nada de apagar a tela toda
 *    a cada quadro.
 *  - AY-3-8910 direto, reg7=0x5A reescrito a cada varredura da
 *    matriz; canal A efeitos, canal B linha de baixo, ruido no C.
 *  - Joystick 1 em paralelo a linha Y1 (esquerda=Y, direita=1,
 *    fogo=9). Quem comeca escolhe o modo: fogo = joystick;
 *    M/espaco = teclado (O/P movem, M/espaco lanca/atira).
 *    Nao misturar os modos no meio da partida.
 *  - IRQ propria de 368 Hz so contando ticks; movimento
 *    compensado por dt. Bolas andam pixel a pixel (acumuladores
 *    de 1/8 de pixel), conferindo colisao a cada pixel em cada
 *    eixo: sem atravessar bloco nem parede na velocidade maxima.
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
#define COLS        12
#define ROWS        8
#define BRICK_W     9
#define BRICK_H     4
#define BRICK_X0    4
#define BRICK_Y0    24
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
#define AY_MIXER 0x5A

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
 * Canal A: efeitos. Mixer 0x5A: IOA saida (bit6=1), IOB entrada
 * (bit7=0), tons A (efeitos) e B (baixo) ligados, ruido so no C.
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

/* ---------------- estado exposto (smoke test le pelo.map) ------- */
int paddle_x;
int ball_x, ball_y;             /* espelho da bola 0, px */
int ball_vx, ball_vy;           /* espelho da bola 0, 1/8 px/passo */
int ball_state;                 /* 0 no saque/colada, 1 voando */
unsigned int score;
int lives;
int phase;
int bricks_left;                /* so os destrutiveis */
int bricks_broken;
int speed_level;
int paddle_hits;
int wall_hits;
int n_balls;
int combo;
int difficulty;                 /* 1 facil, 2 normal, 3 dificil */
int cap_active;
int cap_type;                   /* 0 W 1 M 2 S 3 L 4 C 5 + 6 B */
int laser_timer;
int wide_timer;
int catch_timer;
int barrier_on;
int capsules_caught;
int total_broken;

#define MAXB 3
int bx[MAXB], by[MAXB], bvx[MAXB], bvy[MAXB];
static int bfx[MAXB], bfy[MAXB];
static unsigned char bactive[MAXB];

static unsigned int hi_score;
static int paddle_w;
static unsigned char brick_hp[ROWS * COLS];
static int serve_count;
static int next_extra;
static int frame_no;
static unsigned int rng_state;
static int catch_off;
static int fire_cooldown;
static int music_step;
static int music_timer;

int cap_x, cap_y;
static int bolt_x[4], bolt_y[4];
static unsigned char bolt_active[4];
static int part_x[24], part_y[24], part_vx[24], part_vy[24];
static unsigned char part_life[24];
static unsigned char part_col[24];
static int part_next;

static const unsigned char row_color[ROWS] = {
    COL_RED, COL_YELLOW, COL_GREEN, COL_RED,
    COL_YELLOW, COL_GREEN, COL_RED, COL_YELLOW
};
static const unsigned char row_points[ROWS] = {
    80, 70, 60, 50, 40, 30, 20, 10
};

/* 12 muralhas originais, 8 fileiras x 12 colunas:
 * '.' vazio  '1'..'3' pancadas  'X' aco indestrutivel
 * '*' explosivo (leva os vizinhos)  '?' guarda capsula */
static const char *const layouts[12] = {
    "111111111111"
    "111111111111"
    "222222222222"
    "111111111111"
    "1111?111?111"
    "111111111111"
    "111111111111"
    "111111111111",
    "1.1.1.1.1.1."
    ".1.1.1.1.1.1"
    "1.1.2.2.1.1."
    ".1.1??1.1.1."
    "1.1.1.1.1.1."
    ".1.1.1.1.1.1"
    "1.1.1.1.1.1."
    ".1.1.1.1.1.1",
    ".....11....."
    "....1221...."
    "...122221..."
    "..122??221.."
    ".1222222221."
    "122222222221"
    "111111111111"
    "1111....1111",
    "111..XX..111"
    "111..XX..111"
    "11...XX...11"
    "11...??...11"
    "11...XX...11"
    "111..XX..111"
    "111..XX..111"
    "1111....1111",
    "111111111111"
    "1..........1"
    "1.22222222.1"
    "1.2......2.1"
    "1.2.?**?.2.1"
    "1.2......2.1"
    "1.22222222.1"
    "111111111111",
    "..11....11.."
    ".1111..1111."
    "111111111111"
    "11?111111?11"
    ".1111111111."
    "..11111111.."
    "...111111..."
    "....1..1....",
    "X1111111111X"
    "X1........1X"
    "X1.333333.1X"
    "X1.3....3.1X"
    "X1.3.??.3.1X"
    "X1.333333.1X"
    "X1........1X"
    "X1111111111X",
    "111.111.111."
    "111.111.111."
    ".111.111.111"
    ".111.111.111"
    "111.111.111."
    "111.?11.111."
    ".111.111.111"
    ".111.111.111",
    "....XXXX...."
    "..XX1111XX.."
    ".X11222211X."
    "X1122??2211X"
    "X1122222211X"
    ".X11222211X."
    "..XX1111XX.."
    "....XXXX....",
    "1*11.11.11*1"
    "1111.11.1111"
    ".11..11..11."
    "..1..??..1.."
    "..1..11..1.."
    ".11..11..11."
    "1111.11.1111"
    "1*11.11.11*1",
    "222222222222"
    "2..........2"
    "2.11111111.2"
    "2.1*....*1.2"
    "2.1..??..1.2"
    "2.1*....*1.2"
    "2.11111111.2"
    "222222222222",
    "333333333333"
    "3X22222222X3"
    "32X111111X23"
    "321X????X123"
    "321X*11*X123"
    "32X111111X23"
    "3X22222222X3"
    "333333333333"
};
static const char *const phase_names[12] = {
    "A PRIMEIRA MURALHA", "XADREZ DE PEDRA", "A PIRAMIDE",
    "AS TORRES DE ACO", "O COFRE", "O CORACAO",
    "A FORTALEZA", "AS COLUNAS", "O ESCUDO",
    "CAMPO MINADO", "A CAIXA FORTE", "O MURO FINAL"
};
static const char cap_letter[7] = {'W', 'M', 'S', 'L', 'C', '+', 'B'};

static unsigned int rnd(void)
{
    rng_state ^= rng_state << 7;
    rng_state ^= rng_state >> 9;
    rng_state ^= rng_state << 8;
    return rng_state;
}

static void mirror_score(void)
{
    unsigned int a = score / 10;
    unsigned int b = hi_score / 10;
    *(volatile unsigned char *)0x0123 =
        (unsigned char)(a > 255 ? 255 : a);
    *(volatile unsigned char *)0x0124 =
        (unsigned char)(b > 255 ? 255 : b);
}

static void sync_ball0(void)
{
    ball_x = bx[0]; ball_y = by[0];
    ball_vx = bvx[0]; ball_vy = bvy[0];
}

/* linha de baixo original no canal B do AY */
static const unsigned char bass_line[16] = {
    214, 214, 0, 214, 180, 0, 214, 0,
    160, 160, 0, 160, 191, 0, 143, 0
};
static void music_tick(int dt)
{
    music_timer -= dt;
    if (music_timer > 0)
        return;
    music_timer = 7;
    music_step = (music_step + 1) & 15;
    if (bass_line[music_step])
        ay_tone(1, bass_line[music_step], 7);
    else
        ay_tone(1, 0, 0);
}
static void music_off(void)
{
    ay_tone(1, 0, 0);
}

static int hud_score, hud_lives, hud_phase, hud_combo, hud_power;
static void draw_hud(int force)
{
    if (force) {
        rect_fast(0, 0, 128, HUD_H, COL_BLUE);
        rect_fast(0, HUD_H - 1, 128, 1, COL_GREEN);
        draw_text(2, 4, "PONTOS", COL_GREEN, 1);
        draw_text(66, 4, "VIDAS", COL_GREEN, 1);
        draw_text(102, 4, "FASE", COL_GREEN, 1);
        hud_score = hud_lives = hud_phase = -1;
        hud_combo = hud_power = -1;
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
    if (combo != hud_combo) {
        hud_combo = combo;
        rect_fast(50, 4, 12, 5, COL_BLUE);
        if (combo >= 3) {
            char buf[4];
            buf[0] = 'X';
            buf[1] = (char)('0' + (combo > 9 ? 9 : combo));
            buf[2] = 0;
            draw_text(50, 4, buf, COL_RED, 1);
        }
    }
    {
        int p = -1;
        if (laser_timer > 0) p = 3;
        else if (catch_timer > 0) p = 4;
        else if (wide_timer > 0) p = 0;
        else if (barrier_on) p = 6;
        if (p != hud_power) {
            hud_power = p;
            rect_fast(58, 4, 5, 5, COL_BLUE);
            if (p >= 0) {
                char buf[2];
                buf[0] = cap_letter[p]; buf[1] = 0;
                draw_text(58, 4, buf, COL_GREEN, 1);
            }
        }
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
    if (hp == 9) {                      /* aco */
        rect_fast(x, y, BRICK_W, BRICK_H, COL_GREEN);
        plot(x + 1, y + 1, COL_YELLOW);
        plot(x + BRICK_W - 2, y + 1, COL_YELLOW);
        plot(x + 1, y + BRICK_H - 2, COL_YELLOW);
        plot(x + BRICK_W - 2, y + BRICK_H - 2, COL_YELLOW);
        return;
    }
    if (hp == 8) {                      /* explosivo */
        rect_fast(x, y, BRICK_W, BRICK_H, COL_RED);
        rect_fast(x + 3, y + 1, 3, 2, COL_YELLOW);
        return;
    }
    rect_fast(x, y, BRICK_W, BRICK_H, row_color[r]);
    rect_fast(x, y, BRICK_W, 1, COL_YELLOW);
    if (hp == 7)                        /* guarda capsula */
        rect_fast(x + 3, y + 2, 3, 1, COL_GREEN);
    else if (hp >= 2)
        rect_fast(x + 1, y + 2, BRICK_W - 2, 1, COL_BLUE);
    else
        rect_fast(x + 1, y + BRICK_H - 1, BRICK_W - 2, 1,
                  COL_BLUE);
}

static void draw_stars(void)
{
    int i;
    for (i = 0; i < 48; i++) {
        int sx = 4 + (i * 37 + 11) % 120;
        int sy = 70 + (i * 29 + 7) % 104;
        plot(sx, sy, (i & 3) == 0 ? COL_YELLOW : COL_GREEN);
    }
}

static void draw_walls(void)
{
    rect_fast(0, HUD_H, 128, 192 - HUD_H, COL_BLUE);
    rect_fast(0, HUD_H, WALL_L, 192 - HUD_H, COL_GREEN);
    rect_fast(WALL_R, HUD_H, 128 - WALL_R, 192 - HUD_H, COL_GREEN);
    rect_fast(0, HUD_H, 128, WALL_T - HUD_H, COL_GREEN);
    rect_fast(0, 188, 128, 4, COL_RED);   /* linha do fundo */
    draw_stars();
    if (barrier_on)
        rect_fast(WALL_L, 185, WALL_R - WALL_L, 2, COL_YELLOW);
}

static int base_paddle_w(void)
{
    if (difficulty == 1) return 24;
    if (difficulty == 3) return 16;
    return 20;
}

static void setup_phase(void)
{
    int r, c;
    const char *lay = layouts[(phase - 1) % 12];
    int cycle = (phase - 1) / 12;
    bricks_left = 0;
    speed_level = cycle > 3 ? 3 : cycle;
    combo = 0;
    wide_timer = laser_timer = catch_timer = 0;
    barrier_on = 0;
    cap_active = 0;
    for (r = 0; r < 4; r++) bolt_active[r] = 0;
    for (r = 0; r < 24; r++) part_life[r] = 0;
    paddle_w = base_paddle_w();
    for (r = 0; r < ROWS; r++)
        for (c = 0; c < COLS; c++) {
            char ch = lay[r * COLS + c];
            unsigned char hp = 0;
            if (ch >= '1' && ch <= '3') {
                hp = (unsigned char)(ch - '0');
                if (cycle > 0 && hp == 1 && ((r + c) & 3) == 0)
                    hp = 2;
            } else if (ch == 'X')
                hp = 9;
            else if (ch == '*')
                hp = 8;
            else if (ch == '?')
                hp = 7;
            brick_hp[r * COLS + c] = hp;
            if (hp != 0 && hp != 9)
                bricks_left++;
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
    if (laser_timer > 0) {
        rect_fast(paddle_x, PADDLE_Y - 3, 2, 3, COL_RED);
        rect_fast(paddle_x + paddle_w - 2, PADDLE_Y - 3, 2, 3,
                  COL_RED);
    }
    if (catch_timer > 0)
        rect_fast(paddle_x + 2, PADDLE_Y + 2, paddle_w - 4, 1,
                  COL_RED);
}
static void erase_paddle_at(int x)
{
    rect_fast(x, PADDLE_Y - 3, paddle_w, PADDLE_H + 3, COL_BLUE);
}

/* apaga um retangulo pequeno e redesenha o que havia sob ele:
 * blocos vivos, paredes, estrelas e a linha do muro */
static void erase_at(int x, int y, int w, int h)
{
    int r, c, i;
    rect_fast(x, y, w, h, COL_BLUE);
    if (y + h > BRICK_Y0 && y < brick_py(ROWS - 1) + BRICK_H)
        for (r = 0; r < ROWS; r++)
            for (c = 0; c < COLS; c++) {
                int bx2 = brick_px(c), by2 = brick_py(r);
                if (brick_hp[r * COLS + c] &&
                    x < bx2 + BRICK_W && x + w > bx2 &&
                    y < by2 + BRICK_H && y + h > by2)
                    draw_brick(r, c);
            }
    if (x < WALL_L)
        rect_fast(0, y, WALL_L, h, COL_GREEN);
    if (x + w > WALL_R)
        rect_fast(WALL_R, y, 128 - WALL_R, h, COL_GREEN);
    if (y < WALL_T)
        rect_fast(x, HUD_H, w, WALL_T - HUD_H, COL_GREEN);
    for (i = 0; i < 48; i++) {
        int sx = 4 + (i * 37 + 11) % 120;
        int sy = 70 + (i * 29 + 7) % 104;
        if (sx >= x && sx < x + w && sy >= y && sy < y + h)
            plot(sx, sy, (i & 3) == 0 ? COL_YELLOW : COL_GREEN);
    }
    if (barrier_on && y + h > 185 && y < 187)
        rect_fast(WALL_L, 185, WALL_R - WALL_L, 2, COL_YELLOW);
    if (y + h > 188)
        rect_fast(x, 188, w, 4, COL_RED);
}

static void draw_ball_i(int i)
{
    rect_fast(bx[i], by[i], BALL_S, BALL_S, COL_YELLOW);
    plot(bx[i] + 1, by[i] + 1, COL_RED);
}

/* ---------------- particulas ---------------- */
static void spawn_particles(int x, int y, unsigned char col)
{
    int k;
    for (k = 0; k < 6; k++) {
        int i = part_next;
        part_next = (part_next + 1) % 24;
        part_x[i] = x; part_y[i] = y;
        part_vx[i] = (int)(rnd() % 5) - 2;
        part_vy[i] = (int)(rnd() % 3) - 2;
        part_life[i] = 10;
        part_col[i] = col;
    }
}
static void step_particles(void)
{
    int i;
    for (i = 0; i < 24; i++) {
        if (!part_life[i])
            continue;
        erase_at(part_x[i], part_y[i], 1, 1);
        part_life[i]--;
        if (!part_life[i])
            continue;
        part_x[i] += part_vx[i];
        part_y[i] += part_vy[i];
        part_vy[i] += (frame_no & 1);
        if (part_x[i] < WALL_L || part_x[i] >= WALL_R ||
            part_y[i] < WALL_T || part_y[i] > 187) {
            part_life[i] = 0;
            continue;
        }
        plot(part_x[i], part_y[i], part_col[i]);
    }
}

/* ---------------- fisica ---------------- */

static int base_speed(void)
{
    int s = 13 + phase * 1 + speed_level * 2;
    if (difficulty == 1) s -= 2;
    if (difficulty == 3) s += 3;
    if (s > 30) s = 30;
    if (s < 10) s = 10;
    return s;
}

static void serve_ball(void)
{
    int i;
    ball_state = 0;
    n_balls = 1;
    for (i = 0; i < MAXB; i++) {
        bactive[i] = (i == 0);
        bvx[i] = 0; bvy[i] = 0; bfx[i] = 0; bfy[i] = 0;
    }
    bx[0] = paddle_x + paddle_w / 2 - 1;
    by[0] = PADDLE_Y - BALL_S;
    catch_off = paddle_w / 2 - 1;
    sync_ball0();
}

static void launch_ball(void)
{
    int s = base_speed();
    int i;
    ball_state = 1;
    serve_count++;
    for (i = 0; i < MAXB; i++) {
        if (!bactive[i])
            continue;
        if (catch_timer > 0 && i == 0) {
            int zone = (catch_off - paddle_w / 2) * 8 / paddle_w;
            bvx[i] = zone * s / 5;
            bvy[i] = -(s - (bvx[i] < 0 ? -bvx[i] : bvx[i]) / 2);
            if (bvy[i] > -8) bvy[i] = -8;
        } else if (bvy[i] == 0) {
            bvx[i] = (serve_count & 1) ? s / 3 : -s / 3;
            if (i == 1) bvx[i] = -bvx[i];
            if (i == 2) bvx[i] = 0;
            bvy[i] = -s;
        }
    }
    sfx_start(1, 0);
    sync_ball0();
}

static void add_score(int pts)
{
    score += (unsigned int)pts;
    if ((int)score >= next_extra) {
        next_extra += 8000;
        lives++;
        sfx_start(6, 0);
    }
}

static void spawn_capsule(int x, int y, int forced)
{
    if (cap_active)
        return;
    cap_active = 1;
    cap_x = x; cap_y = y;
    cap_type = forced >= 0 ? forced : (int)(rnd() % 7);
}

static void destroy_brick(int r, int c, int chain);

/* bloco atingido; devolve 1 se a muralha caiu */
static int hit_brick(int r, int c)
{
    unsigned char hp = brick_hp[r * COLS + c];
    if (hp == 9) {                      /* aco: so quica */
        wall_hits++;
        sfx_start(2, 0);
        return 0;
    }
    if (hp >= 2 && hp <= 3) {
        brick_hp[r * COLS + c] = (unsigned char)(hp - 1);
        draw_brick(r, c);
        add_score(5);
        sfx_start(3, r);
        return 0;
    }
    destroy_brick(r, c, 0);
    return bricks_left <= 0;
}

static void destroy_brick(int r, int c, int chain)
{
    unsigned char hp = brick_hp[r * COLS + c];
    int x, y;
    if (hp == 0 || hp == 9)
        return;
    brick_hp[r * COLS + c] = 0;
    x = brick_px(c); y = brick_py(r);
    draw_brick(r, c);
    bricks_left--;
    bricks_broken++;
    total_broken++;
    combo++;
    add_score(row_points[r] + (combo > 10 ? 50 : combo * 5));
    spawn_particles(x + 4, y + 2, row_color[r]);
    sfx_start(3, r);
    if (hp == 7)
        spawn_capsule(x + 2, y, -1);
    else if (bricks_broken % 8 == 0)
        spawn_capsule(x + 2, y, -1);
    if (bricks_broken % 10 == 0 && speed_level < 6) {
        int i;
        speed_level++;
        for (i = 0; i < MAXB; i++)
            if (bactive[i] && ball_state == 1) {
                bvx[i] = bvx[i] * 9 / 8;
                bvy[i] = bvy[i] * 9 / 8;
                if (bvy[i] > -8 && bvy[i] < 8)
                    bvy[i] = bvy[i] < 0 ? -8 : 8;
            }
    }
    if (hp == 8 && chain < 4) {         /* explosivo: vizinhos */
        int dr, dc;
        ay_noise(6, 12);
        for (dr = -1; dr <= 1; dr++)
            for (dc = -1; dc <= 1; dc++) {
                int rr = r + dr, cc = c + dc;
                if (rr >= 0 && rr < ROWS && cc >= 0 && cc < COLS &&
                    brick_hp[rr * COLS + cc] != 0 &&
                    brick_hp[rr * COLS + cc] != 9)
                    destroy_brick(rr, cc, chain + 1);
            }
    }
}

static int brick_under(int x, int y, int w, int h)
{
    int r, c;
    if (y + h <= BRICK_Y0 || y >= brick_py(ROWS - 1) + BRICK_H)
        return -1;
    for (r = 0; r < ROWS; r++) {
        int by2 = brick_py(r);
        if (y + h <= by2 || y >= by2 + BRICK_H)
            continue;
        for (c = 0; c < COLS; c++) {
            int bx2 = brick_px(c);
            if (brick_hp[r * COLS + c] &&
                x < bx2 + BRICK_W && x + w > bx2)
                return r * COLS + c;
        }
    }
    return -1;
}

static void paddle_bounce_i(int i)
{
    int center = paddle_x + paddle_w / 2;
    int off = bx[i] + 1 - center;
    int zone = off * 8 / paddle_w;
    int s = base_speed();
    int avx;
    if (zone < -4) zone = -4;
    if (zone > 4) zone = 4;
    bvx[i] = zone * s / 5;
    avx = bvx[i] < 0 ? -bvx[i] : bvx[i];
    bvy[i] = -(s - avx / 2);
    if (bvy[i] > -8) bvy[i] = -8;
    by[i] = PADDLE_Y - BALL_S;
    bfy[i] = 0;
    paddle_hits++;
    combo = 0;
    sfx_start(1, 0);
    if (catch_timer > 0 && i == 0) {
        ball_state = 0;
        catch_off = bx[i] - paddle_x;
        bvx[i] = 0; bvy[i] = 0;
    }
}

/* um passo de uma bola; 0 segue, 1 caiu, 2 muralha limpa */
static int step_ball_i(int i)
{
    int cell;
    if (ball_state == 0) {
        if (i == 0) {
            bx[0] = paddle_x + catch_off;
            by[0] = PADDLE_Y - BALL_S;
        }
        return 0;
    }
    bfx[i] += bvx[i];
    bfy[i] += bvy[i];
    while (bfx[i] >= 8 || bfx[i] <= -8) {
        int dir = bfx[i] >= 8 ? 1 : -1;
        bfx[i] -= dir * 8;
        bx[i] += dir;
        if (bx[i] < WALL_L) {
            bx[i] = WALL_L; bvx[i] = -bvx[i]; bfx[i] = 0;
            wall_hits++; sfx_start(2, 0);
            break;
        }
        if (bx[i] + BALL_S > WALL_R) {
            bx[i] = WALL_R - BALL_S; bvx[i] = -bvx[i]; bfx[i] = 0;
            wall_hits++; sfx_start(2, 0);
            break;
        }
        cell = brick_under(bx[i], by[i], BALL_S, BALL_S);
        if (cell >= 0) {
            bx[i] -= dir;
            bvx[i] = -bvx[i]; bfx[i] = 0;
            if (hit_brick(cell / COLS, cell % COLS))
                return 2;
            break;
        }
    }
    while (bfy[i] >= 8 || bfy[i] <= -8) {
        int dir = bfy[i] >= 8 ? 1 : -1;
        bfy[i] -= dir * 8;
        by[i] += dir;
        if (by[i] < WALL_T) {
            by[i] = WALL_T; bvy[i] = -bvy[i]; bfy[i] = 0;
            wall_hits++; sfx_start(2, 0);
            break;
        }
        if (dir > 0 && by[i] + BALL_S >= PADDLE_Y &&
            by[i] < PADDLE_Y + PADDLE_H &&
            bx[i] + BALL_S > paddle_x &&
            bx[i] < paddle_x + paddle_w) {
            paddle_bounce_i(i);
            break;
        }
        if (dir > 0 && barrier_on && by[i] + BALL_S >= 185) {
            by[i] = 185 - BALL_S;
            bvy[i] = -bvy[i]; bfy[i] = 0;
            barrier_on = 0;
            erase_at(WALL_L, 185, WALL_R - WALL_L, 2);
            sfx_start(2, 0);
            break;
        }
        cell = brick_under(bx[i], by[i], BALL_S, BALL_S);
        if (cell >= 0) {
            by[i] -= dir;
            bvy[i] = -bvy[i]; bfy[i] = 0;
            if (hit_brick(cell / COLS, cell % COLS))
                return 2;
            break;
        }
        if (by[i] > FLOOR_Y)
            return 1;
    }
    return 0;
}

static void move_paddle(int input)
{
    int old = paddle_x;
    int step = difficulty == 3 ? 3 : 4;
    if (input & MOVE_LEFT) paddle_x -= step;
    if (input & MOVE_RIGHT) paddle_x += step;
    if (paddle_x < WALL_L) paddle_x = WALL_L;
    if (paddle_x > WALL_R - paddle_w)
        paddle_x = WALL_R - paddle_w;
    if (paddle_x != old) {
        erase_paddle_at(old);
        draw_paddle();
    }
}

/* ---------------- capsula, laser ---------------- */
static void draw_capsule(void)
{
    char buf[2];
    rect_fast(cap_x, cap_y, 7, 7, COL_RED);
    rect_fast(cap_x, cap_y, 7, 1, COL_YELLOW);
    buf[0] = cap_letter[cap_type]; buf[1] = 0;
    draw_text(cap_x + 2, cap_y + 1, buf, COL_YELLOW, 1);
}

static void apply_capsule(void)
{
    int i;
    capsules_caught++;
    add_score(100);
    sfx_start(6, 0);
    if (cap_type == 0) {                /* W: raquete larga */
        erase_paddle_at(paddle_x);
        paddle_w = base_paddle_w() + 10;
        if (paddle_x > WALL_R - paddle_w)
            paddle_x = WALL_R - paddle_w;
        wide_timer = 900;
        draw_paddle();
    } else if (cap_type == 1) {         /* M: multibola */
        for (i = 1; i < MAXB; i++)
            if (!bactive[i]) {
                bactive[i] = 1;
                bx[i] = bx[0]; by[i] = by[0];
                bvx[i] = i == 1 ? -bvx[0] - 4 : 4;
                bvy[i] = bvy[0] == 0 ? -base_speed() : bvy[0];
                bfx[i] = 0; bfy[i] = 0;
                n_balls++;
            }
        if (ball_state == 0)
            launch_ball();
    } else if (cap_type == 2) {         /* S: lenta */
        speed_level = 0;
        for (i = 0; i < MAXB; i++)
            if (bactive[i] && ball_state == 1) {
                bvx[i] = bvx[i] * 2 / 3;
                bvy[i] = bvy[i] * 2 / 3;
                if (bvy[i] > -8 && bvy[i] < 8)
                    bvy[i] = bvy[i] < 0 ? -8 : 8;
            }
    } else if (cap_type == 3) {         /* L: laser */
        laser_timer = 900;
        draw_paddle();
    } else if (cap_type == 4) {         /* C: cola */
        catch_timer = 900;
        draw_paddle();
    } else if (cap_type == 5) {         /* +: vida */
        lives++;
    } else {                            /* B: muro no fundo */
        barrier_on = 1;
        rect_fast(WALL_L, 185, WALL_R - WALL_L, 2, COL_YELLOW);
    }
}

static void step_capsule(void)
{
    if (!cap_active)
        return;
    erase_at(cap_x, cap_y, 7, 7);
    cap_y += 1;
    if (cap_y + 7 >= PADDLE_Y && cap_y < PADDLE_Y + PADDLE_H &&
        cap_x + 7 > paddle_x && cap_x < paddle_x + paddle_w) {
        cap_active = 0;
        apply_capsule();
        draw_paddle();
        return;
    }
    if (cap_y > 186) {
        cap_active = 0;
        return;
    }
    draw_capsule();
}

static void fire_laser(void)
{
    int k, placed = 0;
    if (fire_cooldown > 0)
        return;
    fire_cooldown = 8;
    for (k = 0; k < 4 && placed < 2; k++)
        if (!bolt_active[k]) {
            bolt_active[k] = 1;
            bolt_x[k] = placed == 0 ? paddle_x + 1
                                    : paddle_x + paddle_w - 2;
            bolt_y[k] = PADDLE_Y - 6;
            placed++;
        }
    if (placed)
        ay_tone(0, 60, 10);
}

static int step_bolts(void)
{
    int k;
    for (k = 0; k < 4; k++) {
        int cell;
        if (!bolt_active[k])
            continue;
        erase_at(bolt_x[k], bolt_y[k], 1, 4);
        bolt_y[k] -= 4;
        if (bolt_y[k] < WALL_T) {
            bolt_active[k] = 0;
            continue;
        }
        cell = brick_under(bolt_x[k], bolt_y[k], 1, 4);
        if (cell >= 0) {
            bolt_active[k] = 0;
            if (hit_brick(cell / COLS, cell % COLS))
                return 2;
            continue;
        }
        rect_fast(bolt_x[k], bolt_y[k], 1, 4, COL_RED);
    }
    return 0;
}

static void wait_frames(int n)
{
    int i;
    for (i = 0; i < n; i++) {
        sfx_tick(1);
        frame_wait();
        frame_no++;
    }
}

static void phase_banner(void)
{
    char buf[16];
    draw_walls();
    draw_hud(1);
    rect_fast(10, 66, 108, 44, COL_GREEN);
    rect_fast(12, 68, 104, 40, COL_BLUE);
    draw_text_c(76, "FASE", COL_GREEN, 1);
    draw_num(72, 76, (unsigned int)phase, 2, COL_YELLOW);
    draw_text_c(88, phase_names[(phase - 1) % 12], COL_YELLOW, 1);
    buf[0] = 0;
    if ((phase - 1) / 12 > 0)
        draw_text_c(98, "CICLO MAIS RAPIDO", COL_RED, 1);
    wait_frames(45);
}

/* joga uma partida; devolve quando acabam as vidas */
static void play_game(void)
{
    int prev_input = 0xFFFF;
    unsigned int last_ticks = ticks;

    score = 0;
    lives = difficulty == 1 ? 4 : 3;
    phase = 1;
    bricks_broken = 0;
    total_broken = 0;
    paddle_hits = 0;
    wall_hits = 0;
    serve_count = 0;
    capsules_caught = 0;
    next_extra = 8000;
    rng_state = ticks | 1;
    paddle_w = base_paddle_w();
    paddle_x = 64 - paddle_w / 2;
    phase_banner();
    setup_phase();
    serve_ball();
    draw_paddle();
    draw_ball_i(0);
    sync_ball0();

    while (lives > 0) {
        int input, dt, step, i, result = 0;
        int old_x[MAXB], old_y[MAXB];
        unsigned char old_active[MAXB];
        unsigned int now = ticks;
        dt = (int)((now - last_ticks) / 12U);
        last_ticks = now;
        if (dt < 1) dt = 1;
        if (dt > 3) dt = 3;
        frame_no++;
        if (fire_cooldown > 0) fire_cooldown -= dt;
        if (wide_timer > 0) {
            wide_timer -= dt;
            if (wide_timer <= 0) {
                erase_paddle_at(paddle_x);
                paddle_w = base_paddle_w();
                draw_paddle();
            }
        }
        if (laser_timer > 0) {
            laser_timer -= dt;
            if (laser_timer <= 0) {
                erase_paddle_at(paddle_x);
                draw_paddle();
            }
        }
        if (catch_timer > 0) catch_timer -= dt;

        for (i = 0; i < MAXB; i++) {
            old_x[i] = bx[i]; old_y[i] = by[i];
            old_active[i] = bactive[i];
        }

        input = read_input();
        move_paddle(input);
        if ((input & MOVE_FIRE) && !(prev_input & MOVE_FIRE)) {
            if (ball_state == 0)
                launch_ball();
            else if (laser_timer > 0)
                fire_laser();
        }
        prev_input = input;

        for (step = 0; step < dt && result == 0; step++)
            for (i = 0; i < MAXB && result == 0; i++)
                if (bactive[i]) {
                    int r = step_ball_i(i);
                    if (r == 2)
                        result = 2;
                    else if (r == 1) {
                        bactive[i] = 0;
                        n_balls--;
                        if (n_balls <= 0)
                            result = 1;
                    }
                }
        if (result == 0 && step_bolts() == 2)
            result = 2;
        step_capsule();
        step_particles();

        for (i = 0; i < MAXB; i++) {
            if (old_active[i] &&
                (!bactive[i] || bx[i] != old_x[i] ||
                 by[i] != old_y[i]))
                erase_at(old_x[i], old_y[i], BALL_S, BALL_S);
            if (bactive[i])
                draw_ball_i(i);
        }
        if (by[0] + BALL_S >= PADDLE_Y - 2 || laser_timer > 0)
            draw_paddle();
        sync_ball0();
        draw_hud(0);
        sfx_tick(dt);
        music_tick(dt);

        if (result == 2) {              /* muralha caiu! */
            add_score(500 + phase * 50);
            phase++;
            bricks_broken = 0;
            sfx_start(5, 0);
            wait_frames(48);
            sound_off();
            music_off();
            paddle_w = base_paddle_w();
            paddle_x = 64 - paddle_w / 2;
            phase_banner();
            setup_phase();
            serve_ball();
            draw_paddle();
            draw_ball_i(0);
            sync_ball0();
            prev_input = 0xFFFF;
            last_ticks = ticks;
            continue;
        }
        if (result == 1) {              /* perdeu a ultima bola */
            lives--;
            draw_hud(0);
            sfx_start(4, 0);
            wait_frames(36);
            sound_off();
            music_off();
            if (lives <= 0)
                return;
            combo = 0;
            wide_timer = laser_timer = catch_timer = 0;
            paddle_w = base_paddle_w();
            paddle_x = 64 - paddle_w / 2;
            draw_walls();
            {
                int r, c;
                for (r = 0; r < ROWS; r++)
                    for (c = 0; c < COLS; c++)
                        if (brick_hp[r * COLS + c])
                            draw_brick(r, c);
            }
            cap_active = 0;
            for (i = 0; i < 4; i++) bolt_active[i] = 0;
            for (i = 0; i < 24; i++) part_life[i] = 0;
            draw_hud(1);
            serve_ball();
            draw_paddle();
            draw_ball_i(0);
            sync_ball0();
            prev_input = 0xFFFF;
            last_ticks = ticks;
            continue;
        }
        frame_wait();
    }
}

/* ---------------- titulo e fim de jogo -------------------------- */

static void draw_difficulty_line(void)
{
    rect_fast(8, 149, 112, 7, COL_BLUE);
    if (difficulty == 1)
        draw_text_c(150, "O P DIFICULDADE FACIL", COL_GREEN, 1);
    else if (difficulty == 3)
        draw_text_c(150, "O P DIFICULDADE DIFICIL", COL_RED, 1);
    else
        draw_text_c(150, "O P DIFICULDADE NORMAL", COL_YELLOW, 1);
}

static void draw_title(void)
{
    int r, c;
    phase = 1;
    score = 0;
    lives = difficulty == 1 ? 4 : 3;
    paddle_w = base_paddle_w();
    paddle_x = 64 - paddle_w / 2;
    barrier_on = 0;
    laser_timer = catch_timer = wide_timer = 0;
    combo = 0;
    {
        const char *lay = layouts[0];
        bricks_left = 0;
        for (r = 0; r < ROWS; r++)
            for (c = 0; c < COLS; c++) {
                char ch = lay[r * COLS + c];
                brick_hp[r * COLS + c] =
                    (ch >= '1' && ch <= '3') ? (unsigned char)(ch - '0')
                    : ch == '?' ? 7 : 0;
                if (brick_hp[r * COLS + c])
                    bricks_left++;
            }
    }
    draw_walls();
    for (r = 0; r < ROWS; r++)
        for (c = 0; c < COLS; c++)
            if (brick_hp[r * COLS + c])
                draw_brick(r, c);
    draw_hud(1);
    rect_fast(8, 66, 112, 34, COL_BLUE);
    draw_text_c(70, "BREAK", COL_RED, 3);
    draw_text_c(68, "BREAK", COL_YELLOW, 3);
    draw_text_c(86, "THROUGH", COL_RED, 2);
    draw_text_c(84, "THROUGH", COL_GREEN, 2);
    bx[0] = 62; by[0] = 112;
    n_balls = 1; bactive[0] = 1; ball_state = 0;
    draw_ball_i(0);
    draw_paddle();
    draw_text_c(124, "ATRAVESSE 12 MURALHAS", COL_YELLOW, 1);
    draw_text_c(134, "W LARGA M MULTI S LENTA", COL_GREEN, 1);
    draw_text_c(143, "L LASER C COLA + VIDA B MURO", COL_GREEN, 1);
    draw_difficulty_line();
    draw_text_c(159, "MARCELO COELHO SILVA", COL_YELLOW, 1);
    draw_text_c(167, "ROM B + PL48 48KB", COL_RED, 1);
    sync_ball0();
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
        if ((input & MOVE_LEFT) && !(prev & MOVE_LEFT)) {
            if (difficulty > 1) difficulty--;
            draw_difficulty_line();
        }
        if ((input & MOVE_RIGHT) && !(prev & MOVE_RIGHT)) {
            if (difficulty < 3) difficulty++;
            draw_difficulty_line();
        }
        prev = input;
        frame_wait();
        frame_no++;
        music_tick(1);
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
    music_off();
    rect_fast(14, 56, 100, 84, COL_GREEN);
    rect_fast(16, 58, 96, 80, COL_BLUE);
    draw_text_c(66, "FIM DE JOGO", COL_RED, 2);
    draw_text_c(64, "FIM DE JOGO", COL_YELLOW, 2);
    draw_text(28, 88, "PONTOS", COL_GREEN, 1);
    draw_num(58, 88, score, 5, COL_YELLOW);
    draw_text(28, 98, "FASE", COL_GREEN, 1);
    draw_num(58, 98, (unsigned int)phase, 2, COL_YELLOW);
    draw_text(28, 108, "BLOCOS", COL_GREEN, 1);
    draw_num(58, 108, (unsigned int)total_broken, 5, COL_YELLOW);
    draw_text(28, 118, "RECORDE", COL_GREEN, 1);
    draw_num(58, 118, hi_score, 5, COL_YELLOW);
    draw_text_c(130, "FOGO VOLTA", COL_GREEN, 1);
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
    difficulty = 2;
    rng_state = 0xACE1;
    music_step = 0;
    music_timer = 0;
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
        music_off();
        play_game();
        if (score > hi_score)
            hi_score = score;
        mirror_score();
        game_over_screen();
    }
    return 0;
}
