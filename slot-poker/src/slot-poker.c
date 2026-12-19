/*
 * SLOT POKER MC-1000 - conversao homebrew para o CCE MC-1000
 * ----------------------------------------------------------
 * Recriacao ORIGINAL, escrita do zero em C (z88dk, +mc1000),
 * inspirada no genero video poker (Slot Poker, ASCII 1982,
 * PC-6001 Mode 1): apostar creditos, receber 5 cartas,
 * segurar as que quiser, trocar as demais uma unica vez e
 * receber pela tabela de premios (par de valetes ou melhor
 * paga). Nenhuma ROM foi baixada e nenhum codigo, grafico ou
 * som original foi copiado; cartas, naipes, mesa e sons sao
 * originais, feitos para o hardware do MC-1000.
 * Sequencia 08 do conjunto "Jogos PC 6001 - MC 1000".
 * Credito: Preparado pelo Dr. Marcelo Coelho Silva,
 * advogado OAB-ES 28266.
 *
 * Motor dos portes anteriores (Freeway/H.E.R.O./Pitfall!):
 *  - Modo de jogo: fita -subtype=gaming (TLOAD, origem
 *    0x0100, entrada 0x0200), pagina 0x0100-0x01FF
 *    reinicializada, creditos espelhados em MC_SCOREA/B e
 *    IRQ da ROM NAO encadeada.
 *  - MC6847 CG6 128x192, VRAM 0x8000, porta 0x80=0x98
 *    (CSS=0 verde/amarelo/azul/vermelho): verde = feltro da
 *    mesa, amarelo = face das cartas e moedas, azul = verso
 *    das cartas e naipes pretos (espadas/paus), vermelho =
 *    naipes vermelhos (copas/ouros) e destaques. CSS=1
 *    tiraria o verde do feltro e o vermelho dos naipes.
 *  - Desenho incremental: mesa e tabela uma vez por tela;
 *    depois so mudam a carta virada, o cursor, o rotulo
 *    SEGURA, a linha premiada e os numeros do HUD.
 *  - AY-3-8910 direto, reg7 reescrito a cada varredura.
 *  - Joystick 1 em paralelo a linha Y1 (sobe=I, desce=Q,
 *    esquerda=Y, direita=1, fogo=9). Quem comeca escolhe:
 *    fogo = joystick; M/espaco = teclado (O/P cursor e
 *    aposta, M segurar/soltar, espaco dar/trocar).
 *  - IRQ propria de 368 Hz so contando ticks.
 *
 * Regras: comeca com 100 creditos; aposta de 1 a 5 por mao;
 * premios = multiplicador x aposta (tabela na tela); royal
 * flush paga 250x. Creditos acumulam entre maos; zerou,
 * M/espaco/fogo recomeca com 100.
 */

#include <stdint.h>
#include <string.h>
#include <arch/z80.h>

#define MOVE_RIGHT 1
#define MOVE_LEFT  2
#define MOVE_DOWN  4
#define MOVE_UP    8
#define MOVE_FIRE  16
#define KEY_M      32
#define KEY_SPACE  64

#define COL_GREEN   0
#define COL_YELLOW  1
#define COL_BLUE    2
#define COL_RED     3

#define ST_TITLE 0
#define ST_BET   1
#define ST_HOLD  2
#define ST_RESULT 3
#define ST_BROKE 4

/* categorias da mao (indice na tabela de premios) */
#define HAND_NONE    0
#define HAND_JACKS   1
#define HAND_TWOPAIR 2
#define HAND_TRIPS   3
#define HAND_STRAIGHT 4
#define HAND_FLUSH   5
#define HAND_FULL    6
#define HAND_QUADS   7
#define HAND_SFLUSH  8
#define HAND_ROYAL   9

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
    {'J', {7,1,1,5,2}}, {'K', {5,5,6,5,5}}, {'L', {4,4,4,4,7}},
    {'M', {5,7,7,5,5}}, {'N', {5,7,7,7,5}}, {'O', {2,5,5,5,2}},
    {'P', {6,5,6,4,4}}, {'Q', {2,5,5,6,3}}, {'R', {6,5,6,5,5}},
    {'S', {3,4,2,1,6}}, {'T', {7,2,2,2,2}}, {'U', {5,5,5,5,7}},
    {'V', {5,5,5,5,2}}, {'W', {5,5,7,7,5}}, {'X', {5,5,2,5,5}},
    {'Y', {5,5,2,2,2}}, {'Z', {7,1,2,4,7}},
    {'-', {0,0,7,0,0}}, {'!', {2,2,2,0,2}}, {':', {0,2,0,2,0}},
    {'+', {0,2,7,2,0}}, {'/', {1,1,2,4,4}}, {'.', {0,0,0,0,2}},
    {'x', {0,5,2,5,0}},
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

static void draw_num(int x, int y, unsigned int value, int digits,
                     unsigned char c)
{
    char buf[7];
    int i;
    for (i = digits - 1; i >= 0; i--) {
        buf[i] = (char)('0' + value % 10);
        value /= 10;
    }
    buf[digits] = 0;
    draw_text(x, y, buf, c, 1);
}

/* ---------------- entrada: matriz direta pelo AY ----------------
 * Y1 (0xFD): A=01 I/joy-sobe=02 Q/joy-desce=04 Y/joy-esq=08
 *            1/joy-dir=10 9/fogo=20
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
    if (y1 & 0x02) input |= MOVE_UP;      /* joystick sobe ou I */
    if (y1 & 0x04)                        /* Q = desce do joystick */
        input |= control_joystick_mode ? MOVE_DOWN : MOVE_UP;
    if (y1 & 0x01) input |= MOVE_DOWN;    /* A */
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
            {0xDF, 0x02, KEY_M},       /* M */
            {0xEF, 0x08, KEY_SPACE}    /* espaco */
        };
        int i;
        input_fire_key = 0;
        for (i = 0; i < 4; i++)
            if (scan_line(keys[i][0]) & keys[i][1]) {
                input |= keys[i][2];
                if (keys[i][2] == KEY_M)
                    input_fire_key = 1;
                if (keys[i][2] == KEY_SPACE)
                    input_fire_key = 1;
            }
    }
    if (input & KEY_M) input |= MOVE_FIRE;
    if (input & KEY_SPACE) input |= MOVE_FIRE;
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

static void wait_frames(int n)
{
    int i;
    for (i = 0; i < n; i++)
        frame_wait();
}

/* ---------------- som (AY-3-8910) ----------------
 * Canal A: efeitos. Mixer 0x5C: IOA saida, IOB entrada, tom A
 * ligado, ruido so no canal C. A varredura reescreve o reg7. */
static int sfx_frames;
static int sfx_kind; /*1 clique 2 carta 3 segurar 4 moeda
                        5 premio 6 perdeu 7 aposta*/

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

static void sfx_start(int kind)
{
    sfx_kind = kind;
    if (kind == 1) sfx_frames = 3;
    else if (kind == 2) sfx_frames = 6;
    else if (kind == 3) sfx_frames = 8;
    else if (kind == 4) sfx_frames = 4;
    else if (kind == 5) sfx_frames = 60;
    else if (kind == 6) sfx_frames = 30;
    else sfx_frames = 10;
}

static void sfx_tick(void)
{
    static const int win_notes[8] = {191, 151, 127, 95, 191, 127, 95, 64};
    if (sfx_frames <= 0)
        return;
    sfx_frames--;
    if (sfx_frames == 0) {
        ay_tone(0, 0, 0);
        ay_noise(16, 0);
        return;
    }
    if (sfx_kind == 1)
        ay_tone(0, 120, 9);                       /* clique */
    else if (sfx_kind == 2) {
        ay_noise(6, 8);                           /* carta virando */
        ay_tone(0, 300 - sfx_frames * 20, 6);
    } else if (sfx_kind == 3)
        ay_tone(0, 140 - sfx_frames * 6, 10);     /* segurar */
    else if (sfx_kind == 4)
        ay_tone(0, 64, 10);                       /* moeda */
    else if (sfx_kind == 5)
        ay_tone(0, win_notes[(59 - sfx_frames) / 8], 12);
    else if (sfx_kind == 6)
        ay_tone(0, 320 + (29 - sfx_frames) * 8, 10); /* perdeu */
    else
        ay_tone(0, 90 + sfx_frames * 4, 10);      /* aposta */
}

/* ---------------- estado do jogo ---------------- */
int credits;
int hi_credits;
int bet;
int game_state;
int cursor;
int held_mask;
int last_hand;
int last_payout;
int hands_played;
unsigned char hand_cards[5];
static unsigned char deck[52];
static int deck_pos;
static unsigned int rng_state;
static int frame_count;

static unsigned int rng_next(void)
{
    /* LFSR de 16 bits, semente do relogio de ticks */
    unsigned int x = rng_state;
    x ^= x << 7;
    x ^= x >> 9;
    x ^= x << 8;
    rng_state = x;
    return x;
}

static void shuffle_deck(void)
{
    int i, j;
    unsigned char tmp;
    rng_state ^= ticks;
    rng_state ^= (unsigned int)(frame_count * 257);
    if (rng_state == 0)
        rng_state = 0xACE1;
    for (i = 0; i < 52; i++)
        deck[i] = (unsigned char)i;
    for (i = 51; i > 0; i--) {
        j = (int)(rng_next() % (unsigned int)(i + 1));
        tmp = deck[i];
        deck[i] = deck[j];
        deck[j] = tmp;
    }
    deck_pos = 0;
}

/* carta: id 0..51; valor 2..14 (11=J 12=Q 13=K 14=A);
 * naipe 0=copas 1=ouros 2=espadas 3=paus */
static int card_rank(unsigned char id) { return id % 13 + 2; }
static int card_suit(unsigned char id) { return id / 13; }

static const int pay_mult[10] = {0, 1, 2, 3, 4, 6, 9, 25, 50, 250};
static const char *pay_name[10] = {
    "SEM PREMIO", "PAR J OU MAIS", "DOIS PARES", "TRINCA",
    "STRAIGHT", "FLUSH", "FULL HOUSE", "QUADRA",
    "STRAIGHT FLUSH", "ROYAL FLUSH"
};

static int evaluate_hand(void)
{
    int count[15];
    int i, r, pairs, trips, quads, pair_rank;
    int flush, straight, distinct, min_rank, max_rank;
    for (r = 0; r < 15; r++)
        count[r] = 0;
    for (i = 0; i < 5; i++)
        count[card_rank(hand_cards[i])]++;
    pairs = 0; trips = 0; quads = 0; pair_rank = 0;
    distinct = 0; min_rank = 15; max_rank = 0;
    for (r = 2; r <= 14; r++) {
        if (count[r] > 0) {
            distinct++;
            if (r < min_rank) min_rank = r;
            if (r > max_rank) max_rank = r;
        }
        if (count[r] == 2) { pairs++; pair_rank = r; }
        if (count[r] == 3) trips++;
        if (count[r] == 4) quads++;
    }
    flush = 1;
    for (i = 1; i < 5; i++)
        if (card_suit(hand_cards[i]) != card_suit(hand_cards[0]))
            flush = 0;
    straight = 0;
    if (distinct == 5) {
        if (max_rank - min_rank == 4)
            straight = 1;
        /* roda: A-2-3-4-5 */
        if (count[14] == 1 && count[2] == 1 && count[3] == 1 &&
            count[4] == 1 && count[5] == 1)
            straight = 1;
    }
    if (straight && flush) {
        if (min_rank == 10)
            return HAND_ROYAL;
        return HAND_SFLUSH;
    }
    if (quads == 1) return HAND_QUADS;
    if (trips == 1 && pairs == 1) return HAND_FULL;
    if (flush) return HAND_FLUSH;
    if (straight) return HAND_STRAIGHT;
    if (trips == 1) return HAND_TRIPS;
    if (pairs == 2) return HAND_TWOPAIR;
    if (pairs == 1 && pair_rank >= 11) return HAND_JACKS;
    return HAND_NONE;
}

/* ---------------- desenho ---------------- */
#define CARD_W 22
#define CARD_H 36
#define CARD_Y 78
static int card_x(int i) { return 3 + i * (CARD_W + 3); }

/* naipes originais 9x9, linhas como bits (bit8 = esquerda) */
static const unsigned int suit_bits[4][9] = {
    /* copas */ {0x0B6,0x1FF,0x1FF,0x1FF,0x0FE,0x07C,0x038,0x010,0x000},
    /* ouros */ {0x010,0x038,0x07C,0x0FE,0x1FF,0x0FE,0x07C,0x038,0x010},
    /* espadas */ {0x010,0x038,0x07C,0x0FE,0x1FF,0x1FF,0x0B6,0x010,0x038},
    /* paus */ {0x038,0x07C,0x038,0x1FF,0x1FF,0x0B6,0x010,0x010,0x038}
};

static void draw_suit(int x, int y, int suit, unsigned char c)
{
    int r, col;
    for (r = 0; r < 9; r++)
        for (col = 0; col < 9; col++)
            if (suit_bits[suit][r] & (0x100 >> col))
                plot(x + col, y + r, c);
}

static const char rank_ch[15] = {
    0,0,'2','3','4','5','6','7','8','9','1','J','Q','K','A'
};

static void draw_card_face(int i)
{
    int x = card_x(i);
    int rank = card_rank(hand_cards[i]);
    int suit = card_suit(hand_cards[i]);
    unsigned char c = (suit < 2) ? COL_RED : COL_BLUE;
    char buf[3];
    rect_fast(x, CARD_Y, CARD_W, CARD_H, COL_YELLOW);
    rect_fast(x, CARD_Y, CARD_W, 1, c);
    rect_fast(x, CARD_Y + CARD_H - 1, CARD_W, 1, c);
    rect_fast(x, CARD_Y, 1, CARD_H, c);
    rect_fast(x + CARD_W - 1, CARD_Y, 1, CARD_H, c);
    if (rank == 10) {
        buf[0] = '1'; buf[1] = '0'; buf[2] = 0;
        draw_text(x + 2, CARD_Y + 2, buf, c, 1);
    } else {
        buf[0] = rank_ch[rank]; buf[1] = 0;
        draw_text(x + 2, CARD_Y + 2, buf, c, 2);
    }
    draw_suit(x + 7, CARD_Y + 15, suit, c);
    if (rank == 10) {
        buf[0] = '1'; buf[1] = '0'; buf[2] = 0;
        draw_text(x + CARD_W - 9, CARD_Y + CARD_H - 7, buf, c, 1);
    } else {
        buf[0] = rank_ch[rank]; buf[1] = 0;
        draw_text(x + CARD_W - 8, CARD_Y + CARD_H - 12, buf, c, 2);
    }
}

static void draw_card_back(int i)
{
    int x = card_x(i);
    int dx, dy;
    rect_fast(x, CARD_Y, CARD_W, CARD_H, COL_BLUE);
    rect_fast(x, CARD_Y, CARD_W, 1, COL_YELLOW);
    rect_fast(x, CARD_Y + CARD_H - 1, CARD_W, 1, COL_YELLOW);
    rect_fast(x, CARD_Y, 1, CARD_H, COL_YELLOW);
    rect_fast(x + CARD_W - 1, CARD_Y, 1, CARD_H, COL_YELLOW);
    for (dy = 4; dy < CARD_H - 3; dy += 6)
        for (dx = 4; dx < CARD_W - 3; dx += 6)
            plot(x + dx, CARD_Y + dy, COL_YELLOW);
    draw_text_c(CARD_Y + 16, "", COL_YELLOW, 1);
}

static void draw_hold_label(int i)
{
    int x = card_x(i);
    if (held_mask & (1 << i)) {
        rect_fast(x, CARD_Y + CARD_H + 2, CARD_W, 7, COL_RED);
        draw_text(x + 1, CARD_Y + CARD_H + 3, "SEGURA", COL_YELLOW, 1);
    } else {
        rect_fast(x, CARD_Y + CARD_H + 2, CARD_W, 7, COL_GREEN);
    }
}

static void draw_cursor(int i, int show)
{
    int x = card_x(i);
    rect_fast(x, CARD_Y - 5, CARD_W, 3,
              show ? COL_YELLOW : COL_GREEN);
    if (show) {
        plot(x + CARD_W / 2 - 1, CARD_Y - 2, COL_YELLOW);
        plot(x + CARD_W / 2, CARD_Y - 2, COL_YELLOW);
    }
}

static void mirror_score(void)
{
    *(volatile unsigned char *)0x0123 =
        (unsigned char)(credits > 255 ? 255 : credits);
    *(volatile unsigned char *)0x0124 =
        (unsigned char)(hi_credits > 255 ? 255 : hi_credits);
}

static int hud_credits, hud_bet, hud_hi;
static void draw_hud(int force)
{
    if (force) {
        rect_fast(0, 0, 128, 13, COL_BLUE);
        draw_text(2, 2, "CREDITOS", COL_GREEN, 1);
        draw_text(2, 8, "APOSTA", COL_GREEN, 1);
        draw_text(74, 2, "RECORDE", COL_GREEN, 1);
        draw_text(74, 8, "SLOT POKER", COL_YELLOW, 1);
        hud_credits = -1; hud_bet = -1; hud_hi = -1;
    }
    if (credits != hud_credits) {
        hud_credits = credits;
        rect_fast(36, 2, 24, 5, COL_BLUE);
        draw_num(36, 2, (unsigned int)credits, 5, COL_YELLOW);
        mirror_score();
    }
    if (bet != hud_bet) {
        int i;
        hud_bet = bet;
        rect_fast(36, 8, 34, 5, COL_BLUE);
        draw_num(36, 8, (unsigned int)bet, 1, COL_YELLOW);
        for (i = 0; i < bet; i++)
            rect_fast(44 + i * 5, 8, 4, 4, COL_YELLOW);
    }
    if (hi_credits != hud_hi) {
        hud_hi = hi_credits;
        rect_fast(106, 2, 20, 5, COL_BLUE);
        draw_num(106, 2, (unsigned int)hi_credits, 5, COL_YELLOW);
        mirror_score();
    }
}

/* tabela de premios: 9 linhas, y=16..70 (passo 6) */
#define PAY_Y 16
static void draw_pay_row(int hand, int highlight)
{
    int y = PAY_Y + (9 - hand) * 6;
    rect_fast(2, y - 1, 124, 7, highlight ? COL_RED : COL_GREEN);
    draw_text(4, y, pay_name[hand],
              highlight ? COL_YELLOW : COL_YELLOW, 1);
    draw_text(76, y, "x", COL_YELLOW, 1);
    draw_num(82, y, (unsigned int)pay_mult[hand], 3, COL_YELLOW);
    draw_text(96, y, "=", COL_YELLOW, 1);
    draw_num(104, y, (unsigned int)(pay_mult[hand] * bet), 3,
             COL_YELLOW);
}

static void draw_paytable(void)
{
    int hand;
    for (hand = 1; hand <= 9; hand++)
        draw_pay_row(hand, 0);
}

/* so a coluna do premio (aposta mudou): redesenho barato */
static void draw_pay_prizes(void)
{
    int hand, y;
    for (hand = 1; hand <= 9; hand++) {
        y = PAY_Y + (9 - hand) * 6;
        rect_fast(104, y, 20, 5, COL_GREEN);
        draw_num(104, y, (unsigned int)(pay_mult[hand] * bet), 3,
                 COL_YELLOW);
    }
}

static void draw_message(const char *s, unsigned char c)
{
    rect_fast(0, 130, 128, 9, COL_GREEN);
    draw_text_c(132, s, c, 1);
}

static void draw_help(const char *s1, const char *s2)
{
    rect_fast(0, 176, 128, 16, COL_BLUE);
    draw_text_c(178, s1, COL_GREEN, 1);
    draw_text_c(185, s2, COL_GREEN, 1);
}

static void draw_table(void)
{
    int i;
    rect_fast(0, 0, 128, 192, COL_GREEN);
    draw_hud(1);
    draw_paytable();
    for (i = 0; i < 5; i++) {
        draw_card_back(i);
        draw_hold_label(i);
    }
}

/* ---------------- fluxo da partida ---------------- */
static int tick_input(void)
{
    frame_wait();
    frame_count++;
    sfx_tick();
    return read_input();
}

static void wait_release(void)
{
    int guard = 0;
    while (read_input() & MOVE_FIRE) {
        frame_wait();
        frame_count++;
        sfx_tick();
        if (++guard > 300)
            break;
    }
}

static int confirm_pressed(int input, int prev)
{
    if (control_joystick_mode) {
        if ((input & MOVE_FIRE) && !(prev & MOVE_FIRE))
            return 1;
        return 0;
    }
    if ((input & KEY_SPACE) && !(prev & KEY_SPACE))
        return 1;
    return 0;
}

static void title_screen(void)
{
    int i, prev = 0, blink = 0;
    game_state = ST_TITLE;
    rect_fast(0, 0, 128, 192, COL_GREEN);
    rect_fast(0, 0, 128, 34, COL_BLUE);
    draw_text_c(4, "SLOT", COL_YELLOW, 3);
    draw_text_c(20, "POKER", COL_YELLOW, 2);
    for (i = 0; i < 8; i++)
        rect_fast(4 + i * 16, 36, 6, 4,
                  (i & 1) ? COL_RED : COL_YELLOW);
    /* royal flush de copas de vitrine */
    hand_cards[0] = 8;    /* 10 */
    hand_cards[1] = 9;    /* J */
    hand_cards[2] = 10;   /* Q */
    hand_cards[3] = 11;   /* K */
    hand_cards[4] = 12;   /* A */
    held_mask = 0;
    for (i = 0; i < 5; i++)
        draw_card_face(i);
    draw_text_c(122, "APOSTE 1 A 5 CREDITOS", COL_YELLOW, 1);
    draw_text_c(132, "SEGURE E TROQUE 1 VEZ", COL_YELLOW, 1);
    draw_text_c(142, "PAR DE J OU MAIS PAGA", COL_YELLOW, 1);
    draw_text_c(154, "ROYAL FLUSH PAGA 250x", COL_RED, 1);
    draw_help("M/ESPACO: TECLADO", "FOGO: JOYSTICK");
    for (;;) {
        int input = tick_input();
        blink++;
        if (blink == 20)
            draw_text_c(166, "APERTE PARA JOGAR", COL_YELLOW, 1);
        if (blink >= 40) {
            blink = 0;
            rect_fast(0, 164, 128, 9, COL_GREEN);
        }
        if (input_fire_joy && !(prev & MOVE_FIRE)) {
            control_joystick_mode = 1;
            break;
        }
        if ((input & (KEY_M | KEY_SPACE)) &&
            !(prev & (KEY_M | KEY_SPACE))) {
            control_joystick_mode = 0;
            break;
        }
        prev = input;
    }
    sfx_start(7);
    wait_release();
}

static void deal_cards(void)
{
    int i;
    shuffle_deck();
    credits -= bet;
    hands_played++;
    held_mask = 0;
    cursor = 0;
    draw_hud(0);
    for (i = 0; i < 5; i++) {
        draw_card_back(i);
        draw_hold_label(i);
        sfx_start(2);
        wait_frames(7);
        hand_cards[i] = deck[deck_pos++];
        draw_card_face(i);
        wait_frames(4);
    }
}

static void draw_phase(void)
{
    int i;
    draw_cursor(cursor, 0);
    for (i = 0; i < 5; i++) {
        if (held_mask & (1 << i))
            continue;
        draw_card_back(i);
        sfx_start(2);
        wait_frames(9);
        hand_cards[i] = deck[deck_pos++];
        draw_card_face(i);
        wait_frames(5);
    }
}

static void settle_hand(void)
{
    int step, left;
    char buf[8];
    last_hand = evaluate_hand();
    last_payout = pay_mult[last_hand] * bet;
    if (last_hand >= 1)
        draw_pay_row(last_hand, 1);
    draw_message(pay_name[last_hand],
                 last_payout > 0 ? COL_YELLOW : COL_RED);
    rect_fast(0, 142, 128, 24, COL_GREEN);
    if (last_payout > 0) {
        buf[0] = '+';
        buf[1] = (char)('0' + (last_payout / 1000) % 10);
        buf[2] = (char)('0' + (last_payout / 100) % 10);
        buf[3] = (char)('0' + (last_payout / 10) % 10);
        buf[4] = (char)('0' + last_payout % 10);
        buf[5] = 0;
        draw_text_c(146, buf, COL_YELLOW, 2);
        sfx_start(5);
        wait_frames(20);
        step = last_payout / 25 + 1;
        left = last_payout;
        while (left > 0) {
            int add = step;
            if (add > left)
                add = left;
            credits += add;
            left -= add;
            if (credits > hi_credits)
                hi_credits = credits;
            draw_hud(0);
            sfx_start(4);
            wait_frames(2);
            sfx_tick();
        }
    } else {
        draw_text_c(146, "TENTE OUTRA", COL_RED, 1);
        sfx_start(6);
        wait_frames(24);
    }
    if (credits > hi_credits)
        hi_credits = credits;
    draw_hud(0);
}

static void play_session(void)
{
    int input, prev;
    credits = 100;
    bet = 1;
    last_hand = HAND_NONE;
    last_payout = 0;
    hands_played = 0;
    draw_table();
    for (;;) {
        /* ---- aposta ---- */
        game_state = ST_BET;
        if (bet > credits)
            bet = credits;
        if (bet < 1)
            bet = 1;
        draw_pay_prizes();
        draw_hud(0);
        draw_message("SUA APOSTA", COL_YELLOW);
        if (control_joystick_mode)
            draw_help("ESQ/DIR: APOSTA 1 A 5", "FOGO: DAR AS CARTAS");
        else
            draw_help("O/P: APOSTA 1 A 5", "ESPACO: DAR AS CARTAS");
        prev = read_input();
        for (;;) {
            input = tick_input();
            if ((input & MOVE_LEFT) && !(prev & MOVE_LEFT)) {
                if (bet > 1) {
                    bet--;
                    sfx_start(1);
                    draw_hud(0);
                    draw_pay_prizes();
                }
            }
            if ((input & MOVE_RIGHT) && !(prev & MOVE_RIGHT)) {
                if (bet < 5 && bet < credits) {
                    bet++;
                    sfx_start(1);
                    draw_hud(0);
                    draw_pay_prizes();
                }
            }
            if (confirm_pressed(input, prev))
                break;
            if (!control_joystick_mode &&
                (input & KEY_M) && !(prev & KEY_M))
                break;
            prev = input;
        }
        wait_release();
        deal_cards();
        /* ---- segurar / trocar ---- */
        game_state = ST_HOLD;
        draw_message("SEGURE AS BOAS", COL_YELLOW);
        if (control_joystick_mode)
            draw_help("ESQ/DIR: CURSOR CIMA: SEGURA",
                      "FOGO: TROCAR AS OUTRAS");
        else
            draw_help("O/P: CURSOR M: SEGURA/SOLTA",
                      "ESPACO: TROCAR AS OUTRAS");
        draw_cursor(cursor, 1);
        prev = read_input();
        {
            int blink = 0;
            for (;;) {
                input = tick_input();
                blink++;
                if (blink == 16)
                    draw_cursor(cursor, 0);
                if (blink >= 32) {
                    blink = 0;
                    draw_cursor(cursor, 1);
                }
                if ((input & MOVE_LEFT) && !(prev & MOVE_LEFT)) {
                    draw_cursor(cursor, 0);
                    cursor = (cursor + 4) % 5;
                    draw_cursor(cursor, 1);
                    blink = 0;
                    sfx_start(1);
                }
                if ((input & MOVE_RIGHT) && !(prev & MOVE_RIGHT)) {
                    draw_cursor(cursor, 0);
                    cursor = (cursor + 1) % 5;
                    draw_cursor(cursor, 1);
                    blink = 0;
                    sfx_start(1);
                }
                if (control_joystick_mode) {
                    if (((input & (MOVE_UP | MOVE_DOWN)) != 0) &&
                        ((prev & (MOVE_UP | MOVE_DOWN)) == 0)) {
                        held_mask ^= (1 << cursor);
                        draw_hold_label(cursor);
                        sfx_start(3);
                    }
                } else {
                    if ((input & KEY_M) && !(prev & KEY_M)) {
                        held_mask ^= (1 << cursor);
                        draw_hold_label(cursor);
                        sfx_start(3);
                    }
                }
                if (confirm_pressed(input, prev))
                    break;
                prev = input;
            }
        }
        wait_release();
        draw_phase();
        /* ---- resultado ---- */
        game_state = ST_RESULT;
        settle_hand();
        if (control_joystick_mode)
            draw_help("FOGO: NOVA MAO", "");
        else
            draw_help("ESPACO: NOVA MAO", "");
        prev = read_input();
        for (;;) {
            input = tick_input();
            if (confirm_pressed(input, prev))
                break;
            if (!control_joystick_mode &&
                (input & KEY_M) && !(prev & KEY_M))
                break;
            prev = input;
        }
        wait_release();
        if (last_hand >= 1)
            draw_pay_row(last_hand, 0);
        rect_fast(0, 142, 128, 24, COL_GREEN);
        if (credits <= 0) {
            game_state = ST_BROKE;
            draw_message("SEM CREDITOS!", COL_RED);
            draw_text_c(146, "A BANCA QUEBROU VOCE", COL_YELLOW, 1);
            if (control_joystick_mode)
                draw_help("FOGO: NOVOS 100 CREDITOS", "");
            else
                draw_help("ESPACO: NOVOS 100 CREDITOS", "");
            prev = read_input();
            for (;;) {
                input = tick_input();
                if (confirm_pressed(input, prev))
                    break;
                if (!control_joystick_mode &&
                    (input & KEY_M) && !(prev & KEY_M))
                    break;
                prev = input;
            }
            wait_release();
            credits = 100;
            bet = 1;
            rect_fast(0, 142, 128, 24, COL_GREEN);
            draw_table();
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
    hi_credits = 100;
    credits = 100;
    bet = 1;
    rng_state = 0xACE1;
    frame_count = 0;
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
        play_session();
    }
    return 0;
}
