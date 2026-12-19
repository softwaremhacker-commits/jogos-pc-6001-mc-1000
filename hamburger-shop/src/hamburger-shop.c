/*
 * HAMBURGER SHOP MC-1000 - conversao homebrew para o CCE MC-1000
 * --------------------------------------------------------------
 * Implementacao ORIGINAL, escrita do zero em C (z88dk, alvo
 * +mc1000), a partir de descricoes publicas do classico de
 * gestao de lanchonete do NEC PC-6001 (Micom Basic, 1983,
 * Mode 1 Page 2, ja traduzido para ingles na fonte): clientes
 * chegam com pedidos, o jogador monta cada hamburguer pegando
 * os ingredientes nas estacoes NA ORDEM do pedido, contra a
 * paciencia de cada cliente, somando pontos e avancando para
 * dias seguintes mais corridos. Nenhuma ROM, codigo, arte ou
 * som do original foi copiado; desenhos, regras detalhadas e
 * sons sao originais, feitos para o hardware do MC-1000, e todo
 * o texto do jogo e em ingles/ASCII.
 * Credito: Preparado pelo Dr. Marcelo Coelho Silva, advogado
 * OAB-ES 28266. Sequencia 05 do conjunto "Jogos PC 6001 -
 * MC 1000".
 *
 * Motor reaproveitado dos portes anteriores (Freeway/H.E.R.O./
 * Pitfall! MC-1000, provados no MAME4droid do Marcelo):
 *  - Modo de jogo do MC-1000: fita principal -subtype=gaming
 *    (TLOAD, origem 0x0100, entrada 0x0200), pagina de variaveis
 *    0x0100-0x01FF reinicializada na partida, placar espelhado em
 *    MC_SCOREA/MC_SCOREB e IRQ da ROM NAO encadeada.
 *  - MC6847 em CG6: 128x192, 4 cores, VRAM em 0x8000, porta
 *    0x80 = 0x98 (CSS=0: verde/amarelo/azul/vermelho). CSS=0 e o
 *    certo para a lanchonete: verde da alface, amarelo do pao e
 *    do queijo, vermelho do tomate e da carne, azul da parede e
 *    do uniforme. O CSS=1 (buff/ciano/magenta/laranja) tiraria
 *    o verde e o vermelho, as cores que distinguem os
 *    ingredientes de relance.
 *  - Desenho incremental: cenario desenhado uma vez (titulo,
 *    inicio do dia); depois so o que muda e redesenhado -
 *    cliente que chega/sai, barra de paciencia, ticket do
 *    pedido, camada nova do hamburguer, destaque da estacao e
 *    o cozinheiro (apagado com a cor do piso e redesenhado so
 *    quando muda de pixel).
 *  - AY-3-8910 direto, reg7 reescrito a cada varredura da matriz.
 *  - Joystick 1 em paralelo a linha Y1 (sobe=I, desce=Q,
 *    esquerda=Y, direita=1, fogo=9). Quem comeca escolhe o modo:
 *    fogo = joystick (Q desce); M/espaco = teclado (Q sobe,
 *    A desce, O/P lados, M/espaco pega o ingrediente). Sem isso
 *    Q geraria sobe+desce e cancelaria.
 *  - IRQ propria de 368 Hz so contando ticks; paciencia e
 *    temporizadores compensados por dt (passos por quadro).
 *
 * Controles: esquerda/direita escolhe a estacao, cima/baixo
 * escolhe o cliente, fogo pega o ingrediente da estacao (ou
 * joga o hamburguer no lixo, na estacao BIN).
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

/* ingredientes (ordem das estacoes) */
#define ING_BUN     0
#define ING_MEAT    1
#define ING_CHEESE  2
#define ING_LETTUCE 3
#define ING_TOMATO  4
#define ING_TOP     5
#define ING_BIN     6
#define NSTATION    7

#define NCUST       3
#define MAXLEN      7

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
    {'K', {5,5,6,5,5}}, {'L', {4,4,4,4,7}}, {'M', {5,7,7,5,5}},
    {'N', {5,7,7,7,5}}, {'O', {2,5,5,5,2}}, {'P', {6,5,6,4,4}},
    {'Q', {2,5,5,6,3}}, {'R', {6,5,6,5,5}}, {'S', {3,4,2,1,6}},
    {'T', {7,2,2,2,2}}, {'U', {5,5,5,5,7}}, {'V', {5,5,5,5,2}},
    {'W', {5,5,7,7,5}}, {'X', {5,5,2,5,5}}, {'Y', {5,5,2,2,2}},
    {'-', {0,0,7,0,0}}, {'!', {2,2,2,0,2}}, {':', {0,2,0,2,0}},
    {'/', {1,1,2,4,4}}, {'>', {4,2,1,2,4}}, {'+', {0,2,7,2,0}},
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
 * Canal A: efeitos. Ruido no canal C: lixo/erro.
 * Mixer 0x5C: IOA saida (bit6=1), IOB entrada (bit7=0), tom A
 * ligado, tons B/C desligados, ruido so no C. A varredura da
 * matriz reescreve este mesmo valor no reg7. */

static int sfx_frames;
static int sfx_kind; /*1 camada 2 erro 3 servido 4 zangado 5 dia 6 lixo*/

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
    sfx_kind = kind;
    sfx_frames = (kind == 1) ? 8 : (kind == 2) ? 14 :
                 (kind == 3) ? 36 : (kind == 4) ? 36 :
                 (kind == 5) ? 60 : 12;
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
        ay_tone(0, 140, 10);                    /* camada posta */
    } else if (sfx_kind == 2) {
        ay_tone(0, 620, 11);                    /* ingrediente errado */
    } else if (sfx_kind == 3) {
        ay_tone(0, 191 - ((36 - sfx_frames) / 9) * 32, 11);
    } else if (sfx_kind == 4) {
        ay_tone(0, 120 + (36 - sfx_frames) * 12, 12);
    } else if (sfx_kind == 5) {
        ay_tone(0, 255 - ((60 - sfx_frames) / 12) * 40, 11);
    } else {
        ay_noise(10, 10);                       /* lixo */
        ay_tone(0, 500, 6);
    }
}

/* ---------------- estado exposto (smoke test le pelo .map) ------- */
unsigned int score;
int day;
int lives;
int served_day;
int quota;
int station;
int selected;
int stack_len;
int stack_ing[MAXLEN];
int cust_state[NCUST];          /* 0 vazio, 1 esperando */
int cust_len[NCUST];
int order_ing[NCUST][MAXLEN];
int patience[NCUST];
int patience_max;
int added_count;
int wrong_count;
int served_total;
int angry_total;
int chef_x;

static unsigned int hi_score;
static int frame_no;
static unsigned int rng_state;
static int spawn_timer[NCUST];
static int banner_timer;
static int cust_dirty[NCUST];
static int ticket_dirty[NCUST];
static int stack_dirty;
static int station_dirty;
static int chef_drawn_x;
static int hud_score, hud_day, hud_lives, hud_served;
static int blink_on;

static const char *ing_name[NSTATION] = {
    "BUN", "MEAT", "CHEESE", "LETTUCE", "TOMATO", "TOP", "BIN"
};
static const char *ing_short[NSTATION] = {
    "BUN", "MET", "CHS", "LET", "TOM", "TOP", "BIN"
};
static const char ing_letter[NSTATION] = {
    'B', 'M', 'C', 'L', 'T', 'U', 'X'
};

static unsigned int rnd(void)
{
    rng_state = rng_state * 251U + 13849U;
    return (rng_state >> 8) & 0xFFU;
}

static void mirror_score(void)
{
    *(volatile unsigned char *)0x0123 =
        (unsigned char)(score / 100 > 255 ? 255 : score / 100);
    *(volatile unsigned char *)0x0124 =
        (unsigned char)(hi_score / 100 > 255 ? 255 : hi_score / 100);
}

static void add_score(int points)
{
    if (points < 0 && (int)score < -points)
        score = 0;
    else
        score = (unsigned int)((int)score + points);
    if (score > 60000U)
        score = 60000U;
}

/* proximo ingrediente esperado do cliente escolhido, ou -1 se a
 * pilha atual nao e prefixo do pedido dele (ai so o lixo salva) */
static int next_needed(void)
{
    int i;
    if (cust_state[selected] == 0)
        return -1;
    if (stack_len >= cust_len[selected])
        return -1;
    for (i = 0; i < stack_len; i++)
        if (stack_ing[i] != order_ing[selected][i])
            return -1;
    return order_ing[selected][stack_len];
}

static void new_customer(int slot)
{
    int i, len, has_meat;
    len = 3 + day;
    if (len > MAXLEN)
        len = MAXLEN;
    cust_len[slot] = len;
    order_ing[slot][0] = ING_BUN;
    order_ing[slot][len - 1] = ING_TOP;
    has_meat = 0;
    for (i = 1; i < len - 1; i++) {
        order_ing[slot][i] = ING_MEAT + (int)(rnd() % 4U);
        if (order_ing[slot][i] == ING_MEAT)
            has_meat = 1;
    }
    if (!has_meat)
        order_ing[slot][1] = ING_MEAT;
    cust_state[slot] = 1;
    patience[slot] = patience_max;
    cust_dirty[slot] = 1;
    ticket_dirty[slot] = 1;
}

static void clear_customer(int slot, int delay)
{
    cust_state[slot] = 0;
    patience[slot] = 0;
    spawn_timer[slot] = delay;
    cust_dirty[slot] = 1;
    ticket_dirty[slot] = 1;
}

/* ---------------- desenho dos ingredientes ---------------------- */
/* icone de ingrediente: x,y canto; w largura; h altura (4 ou 8) */
static void draw_ing(int x, int y, int w, int h, int ing)
{
    int i;
    if (ing == ING_BUN) {
        rect_fast(x, y, w, h, COL_YELLOW);
        rect_fast(x, y + h - 1, w, 1, COL_RED);
        if (w >= 14)
            for (i = 3; i < w - 2; i += 6)
                plot(x + i, y + 1, COL_RED);
    } else if (ing == ING_MEAT) {
        rect_fast(x, y, w, h, COL_RED);
        if (w >= 14)
            for (i = 2; i < w - 2; i += 5)
                plot(x + i, y + h / 2, COL_YELLOW);
    } else if (ing == ING_CHEESE) {
        rect_fast(x, y, w, h - 1, COL_YELLOW);
        for (i = 2; i < w - 1; i += 6)
            rect_fast(x + i, y + h - 1, 2, 1, COL_YELLOW);
        if (w >= 14)
            for (i = 4; i < w - 2; i += 7)
                plot(x + i, y + 1, COL_RED);
    } else if (ing == ING_LETTUCE) {
        for (i = 0; i < w; i += 3)
            rect_fast(x + i, y, 2, 2, COL_GREEN);
        rect_fast(x, y + 2, w, h - 2, COL_GREEN);
    } else if (ing == ING_TOMATO) {
        rect_fast(x, y, w, h, COL_RED);
        rect_fast(x + 2, y + 1, w - 4, 1, COL_GREEN);
        if (h >= 8)
            rect_fast(x + 2, y + h - 2, w - 4, 1, COL_GREEN);
    } else if (ing == ING_TOP) {
        rect_fast(x + 3, y, w - 6, 2, COL_YELLOW);
        rect_fast(x + 1, y + 2, w - 2, h - 2, COL_YELLOW);
        if (w >= 14)
            for (i = 5; i < w - 4; i += 6)
                plot(x + i, y + 3, COL_RED);
    } else {                            /* BIN: lata de lixo */
        rect_fast(x + 1, y, w - 2, 2, COL_YELLOW);
        rect_fast(x + 2, y + 2, w - 4, h - 2, COL_BLUE);
        plot(x + w / 2, y + h / 2, COL_RED);
        if (w >= 14) {
            rect_fast(x + 4, y + 3, 1, h - 4, COL_GREEN);
            rect_fast(x + w - 5, y + 3, 1, h - 4, COL_GREEN);
        }
    }
}

static int station_x(int st)
{
    return 2 + st * 18;
}

static int cust_x(int slot)
{
    return 2 + slot * 42;
}

/* ---------------- HUD e cenario estatico ------------------------ */
static void draw_hud(int force)
{
    if (force) {
        rect_fast(0, 0, 128, 14, COL_BLUE);
        rect_fast(0, 13, 128, 1, COL_YELLOW);
        draw_text(2, 2, "SCORE", COL_GREEN, 1);
        draw_text(52, 2, "DAY", COL_GREEN, 1);
        draw_text(84, 2, "LIVES", COL_GREEN, 1);
        draw_text(2, 8, "SERVED", COL_GREEN, 1);
        hud_score = hud_day = hud_lives = hud_served = -1;
    }
    if ((int)score != hud_score) {
        hud_score = (int)score;
        rect_fast(24, 2, 20, 5, COL_BLUE);
        draw_num(24, 2, score, 5, COL_YELLOW);
        mirror_score();
    }
    if (day != hud_day) {
        hud_day = day;
        rect_fast(66, 2, 8, 5, COL_BLUE);
        draw_num(66, 2, (unsigned int)day, 2, COL_YELLOW);
    }
    if (lives != hud_lives) {
        int i;
        hud_lives = lives;
        rect_fast(106, 2, 20, 5, COL_BLUE);
        for (i = 0; i < lives && i < 3; i++) {
            rect_fast(106 + i * 7, 2, 5, 2, COL_YELLOW);
            rect_fast(106 + i * 7, 4, 5, 2, COL_RED);
        }
    }
    if (served_day != hud_served) {
        hud_served = served_day;
        rect_fast(28, 8, 24, 5, COL_BLUE);
        draw_num(28, 8, (unsigned int)served_day, 2, COL_YELLOW);
        draw_text(36, 8, "/", COL_YELLOW, 1);
        draw_num(40, 8, (unsigned int)quota, 2, COL_YELLOW);
        draw_text(58, 8, "CUSTOMERS", COL_GREEN, 1);
    }
}

static void draw_static(void)
{
    int i, st;
    rect_fast(0, 0, 128, 192, COL_BLUE);        /* parede */
    draw_hud(1);
    /* balcao */
    rect_fast(0, 64, 128, 2, COL_YELLOW);
    rect_fast(0, 66, 128, 4, COL_RED);
    /* area da bandeja */
    draw_text(44, 72, "YOUR BURGER", COL_GREEN, 1);
    rect_fast(46, 110, 36, 2, COL_YELLOW);      /* prato */
    rect_fast(50, 112, 28, 2, COL_RED);
    /* estacoes de ingredientes */
    for (st = 0; st < NSTATION; st++) {
        int x = station_x(st);
        rect_fast(x, 118, 16, 20, COL_BLUE);
        rect_fast(x, 118, 16, 1, COL_GREEN);
        rect_fast(x, 137, 16, 1, COL_GREEN);
        rect_fast(x, 118, 1, 20, COL_GREEN);
        rect_fast(x + 15, 118, 1, 20, COL_GREEN);
        draw_ing(x + 2, 121, 12, 7, st);
        draw_text(x + 2, 131, ing_short[st], COL_YELLOW, 1);
    }
    /* piso e dicas */
    rect_fast(0, 166, 128, 2, COL_YELLOW);
    rect_fast(0, 168, 128, 24, COL_RED);
    for (i = 0; i < 128; i += 16)
        rect_fast(i, 168, 1, 24, COL_BLUE);
    draw_text_c(172, "O P STATION  Q A CUSTOMER", COL_YELLOW, 1);
    draw_text_c(180, "M OR FIRE: ADD INGREDIENT", COL_YELLOW, 1);
    station_dirty = 1;
    stack_dirty = 1;
    chef_drawn_x = -100;
    for (i = 0; i < NCUST; i++) {
        cust_dirty[i] = 1;
        ticket_dirty[i] = 1;
    }
}

/* ---------------- desenho dinamico (incremental) ---------------- */
static void draw_ticket(int slot)
{
    int x = cust_x(slot);
    int i, need;
    rect_fast(x + 20, 16, 19, 46, COL_BLUE);
    if (cust_state[slot] == 0)
        return;
    rect_fast(x + 20, 16, 19, 46, COL_BLUE);    /* papel do pedido */
    rect_fast(x + 20, 16, 19, 1, COL_YELLOW);
    rect_fast(x + 20, 61, 19, 1, COL_YELLOW);
    rect_fast(x + 20, 16, 1, 46, COL_YELLOW);
    rect_fast(x + 38, 16, 1, 46, COL_YELLOW);
    need = (slot == selected) ? next_needed() : -2;
    for (i = 0; i < cust_len[slot]; i++) {
        int y = 19 + i * 6;
        int ing = order_ing[slot][i];
        char buf[2];
        draw_ing(x + 24, y, 9, 4, ing);
        buf[0] = ing_letter[ing];
        buf[1] = 0;
        draw_text(x + 34, y, buf, COL_YELLOW, 1);
        if (slot == selected && i == stack_len && need >= 0 &&
            blink_on)
            draw_text(x + 20, y, ">", COL_RED, 1);
        if (slot == selected && i < stack_len)
            rect_fast(x + 24, y + 2, 9, 1, COL_YELLOW); /* ja posto */
    }
}

static void draw_patience(int slot)
{
    int x = cust_x(slot);
    int w = 0;
    unsigned char c = COL_GREEN;
    if (cust_state[slot] != 0 && patience_max > 0) {
        w = patience[slot] * 16 / patience_max;
        if (w < 0) w = 0;
        if (w > 16) w = 16;
        if (patience[slot] * 3 < patience_max)
            c = COL_RED;
        else if (patience[slot] * 3 < patience_max * 2)
            c = COL_YELLOW;
    }
    rect_fast(x + 2, 57, 16, 4, COL_BLUE);
    rect_fast(x + 2, 57, 16, 1, COL_YELLOW);
    rect_fast(x + 2, 60, 16, 1, COL_YELLOW);
    if (w > 0)
        rect_fast(x + 2, 58, w, 2, c);
}

static void draw_customer(int slot)
{
    int x = cust_x(slot);
    static const unsigned char hair[NCUST] = {
        COL_RED, COL_BLUE, COL_GREEN
    };
    static const unsigned char shirt[NCUST] = {
        COL_GREEN, COL_RED, COL_GREEN
    };
    rect_fast(x, 16, 20, 46, COL_BLUE);
    if (cust_state[slot] == 0) {
        draw_text(x + 2, 30, "WAIT", COL_GREEN, 1);
        draw_patience(slot);
        return;
    }
    /* cabeca, cabelo, olhos, boca conforme a paciencia */
    rect_fast(x + 4, 18, 12, 14, COL_YELLOW);
    rect_fast(x + 4, 18, 12, 4, hair[slot]);
    rect_fast(x + 6, 25, 2, 2, COL_BLUE);
    rect_fast(x + 12, 25, 2, 2, COL_BLUE);
    if (patience[slot] * 3 < patience_max) {
        rect_fast(x + 7, 30, 6, 1, COL_RED);    /* boca zangada */
        plot(x + 6, 29, COL_RED);
        plot(x + 13, 29, COL_RED);
    } else {
        rect_fast(x + 7, 29, 6, 1, COL_RED);    /* sorriso */
        plot(x + 6, 28, COL_RED);
        plot(x + 13, 28, COL_RED);
    }
    /* corpo atras do balcao */
    rect_fast(x + 3, 33, 14, 14, shirt[slot]);
    rect_fast(x + 8, 33, 4, 14, COL_BLUE);
    rect_fast(x + 1, 38, 3, 8, shirt[slot]);
    rect_fast(x + 16, 38, 3, 8, shirt[slot]);
    /* numero do cliente e destaque do escolhido */
    draw_num(x + 8, 49, (unsigned int)(slot + 1), 1, COL_YELLOW);
    if (slot == selected) {
        rect_fast(x, 15, 40, 1, COL_YELLOW);
        rect_fast(x, 62, 40, 1, COL_YELLOW);
        rect_fast(x, 15, 1, 48, COL_YELLOW);
        rect_fast(x + 39, 15, 1, 48, COL_YELLOW);
    }
    draw_patience(slot);
}

static void draw_stack(void)
{
    int i, need;
    rect_fast(0, 78, 128, 32, COL_BLUE);
    /* para quem e a bandeja */
    draw_text(2, 80, "FOR", COL_GREEN, 1);
    draw_num(16, 80, (unsigned int)(selected + 1), 1, COL_YELLOW);
    if (cust_state[selected] == 0)
        draw_text(2, 88, "NO ONE", COL_RED, 1);
    /* camadas ja postas, de baixo para cima */
    for (i = 0; i < stack_len; i++)
        draw_ing(50, 104 - i * 5, 28, 5, stack_ing[i]);
    if (stack_len == 0)
        draw_text(52, 100, "EMPTY", COL_GREEN, 1);
    /* proximo ingrediente esperado */
    need = next_needed();
    draw_text(88, 80, "NEXT", COL_GREEN, 1);
    if (need >= 0) {
        draw_ing(88, 88, 24, 7, need);
        draw_text(88, 98, ing_name[need], COL_YELLOW, 1);
    } else if (stack_len > 0) {
        draw_text(88, 88, "WRONG", COL_RED, 1);
        draw_text(88, 96, "USE BIN", COL_RED, 1);
    } else {
        draw_text(88, 88, "PICK A", COL_YELLOW, 1);
        draw_text(88, 96, "CLIENT", COL_YELLOW, 1);
    }
}

static void draw_station_highlight(void)
{
    int st;
    for (st = 0; st < NSTATION; st++) {
        int x = station_x(st);
        unsigned char c = (st == station) ? COL_YELLOW : COL_BLUE;
        rect_fast(x - 1, 116, 18, 1, c);
        rect_fast(x - 1, 139, 18, 1, c);
        rect_fast(x - 1, 116, 1, 24, c);
        rect_fast(x + 16, 116, 1, 24, c);
    }
}

static void draw_chef(void)
{
    int x = chef_x;
    if (x == chef_drawn_x)
        return;
    if (chef_drawn_x > -50)
        rect_fast(chef_drawn_x, 141, 16, 25, COL_BLUE);
    chef_drawn_x = x;
    /* chapeu, rosto, lenco, camisa, calca, sapatos */
    rect_fast(x + 1, 141, 14, 4, COL_YELLOW);
    rect_fast(x + 3, 145, 10, 2, COL_YELLOW);
    rect_fast(x + 1, 147, 14, 1, COL_RED);
    rect_fast(x + 3, 148, 10, 6, COL_YELLOW);
    rect_fast(x + 5, 150, 2, 2, COL_BLUE);
    rect_fast(x + 9, 150, 2, 2, COL_BLUE);
    rect_fast(x + 6, 153, 4, 1, COL_RED);
    rect_fast(x + 2, 154, 12, 2, COL_RED);
    rect_fast(x + 2, 156, 12, 6, COL_GREEN);
    rect_fast(x, 157, 2, 5, COL_GREEN);
    rect_fast(x + 14, 157, 2, 5, COL_GREEN);
    rect_fast(x + 3, 162, 4, 3, COL_BLUE);
    rect_fast(x + 9, 162, 4, 3, COL_BLUE);
    rect_fast(x + 2, 165, 5, 1, COL_RED);
    rect_fast(x + 9, 165, 5, 1, COL_RED);
}

static void refresh_dynamic(void)
{
    int i;
    for (i = 0; i < NCUST; i++) {
        if (cust_dirty[i]) {
            draw_customer(i);
            cust_dirty[i] = 0;
            ticket_dirty[i] = 1;
        }
        if (ticket_dirty[i]) {
            draw_ticket(i);
            ticket_dirty[i] = 0;
        }
    }
    if (stack_dirty) {
        draw_stack();
        stack_dirty = 0;
        ticket_dirty[selected] = 1;
        draw_ticket(selected);
        ticket_dirty[selected] = 0;
    }
    if (station_dirty) {
        draw_station_highlight();
        station_dirty = 0;
    }
    draw_chef();
    draw_hud(0);
}

/* ---------------- regras do jogo -------------------------------- */
static int patience_bucket[NCUST];
static int hold_frames;

static void setup_day(void)
{
    int i, delay;
    quota = 4 + day;
    if (quota > 12)
        quota = 12;
    patience_max = 1050 - day * 90;
    if (patience_max < 450)
        patience_max = 450;
    stack_len = 0;
    station = 0;
    selected = 0;
    chef_x = station_x(0);
    delay = 150 - day * 15;
    if (delay < 30)
        delay = 30;
    for (i = 0; i < NCUST; i++) {
        cust_state[i] = 0;
        patience[i] = 0;
        patience_bucket[i] = -1;
        spawn_timer[i] = (i == 0) ? 1 : i * delay;
    }
    draw_static();
    refresh_dynamic();
}

static void select_next_waiting(void)
{
    int i;
    for (i = 0; i < NCUST; i++)
        if (cust_state[i] != 0) {
            if (i != selected) {
                cust_dirty[selected] = 1;
                selected = i;
                cust_dirty[selected] = 1;
                stack_dirty = 1;
            }
            return;
        }
}

static void serve_customer(void)
{
    int slot = selected;
    add_score(100 + patience[slot] / 12 + day * 20);
    served_day++;
    served_total++;
    sfx_start(3);
    stack_len = 0;
    stack_dirty = 1;
    clear_customer(slot, 90);
    select_next_waiting();
}

static void add_ingredient(void)
{
    int need;
    if (station == ING_BIN) {
        if (stack_len > 0) {
            stack_len = 0;
            stack_dirty = 1;
            sfx_start(6);
        }
        return;
    }
    need = next_needed();
    if (need < 0 || station != need) {
        wrong_count++;
        add_score(-10);
        if (cust_state[selected] != 0)
            patience[selected] -= 90;   /* cliente perde a paciencia */
        sfx_start(2);
        return;
    }
    stack_ing[stack_len] = station;
    stack_len++;
    added_count++;
    add_score(10);
    stack_dirty = 1;
    sfx_start(1);
    if (stack_len >= cust_len[selected])
        serve_customer();
}

static void angry_leave(int slot)
{
    lives--;
    angry_total++;
    sfx_start(4);
    if (slot == selected) {
        stack_len = 0;
        stack_dirty = 1;
    }
    clear_customer(slot, 150);
    if (slot == selected)
        select_next_waiting();
}

/* um passo de jogo (dt quadros); devolve 1 se o dia acabou */
static int update_game(int input, int prev_input, int dt)
{
    int i;
    /* escolher estacao (borda + repeticao ao segurar) */
    {
        int move = 0;
        if ((input & MOVE_LEFT) && !(prev_input & MOVE_LEFT))
            move = -1;
        if ((input & MOVE_RIGHT) && !(prev_input & MOVE_RIGHT))
            move = 1;
        if (input & (MOVE_LEFT | MOVE_RIGHT)) {
            hold_frames += dt;
            if (hold_frames > 24 && (hold_frames % 8) == 0)
                move = (input & MOVE_LEFT) ? -1 : 1;
        } else {
            hold_frames = 0;
        }
        if (move != 0) {
            station += move;
            if (station < 0)
                station = 0;
            if (station > NSTATION - 1)
                station = NSTATION - 1;
            station_dirty = 1;
        }
    }
    /* escolher cliente */
    if ((input & MOVE_UP) && !(prev_input & MOVE_UP)) {
        cust_dirty[selected] = 1;
        selected = (selected + NCUST - 1) % NCUST;
        cust_dirty[selected] = 1;
        stack_dirty = 1;
        sfx_start(1);
    }
    if ((input & MOVE_DOWN) && !(prev_input & MOVE_DOWN)) {
        cust_dirty[selected] = 1;
        selected = (selected + 1) % NCUST;
        cust_dirty[selected] = 1;
        stack_dirty = 1;
        sfx_start(1);
    }
    /* pegar ingrediente */
    if ((input & MOVE_FIRE) && !(prev_input & MOVE_FIRE))
        add_ingredient();

    /* cozinheiro anda ate a estacao */
    {
        int target = station_x(station);
        if (chef_x < target) {
            chef_x += 3 * dt;
            if (chef_x > target)
                chef_x = target;
        } else if (chef_x > target) {
            chef_x -= 3 * dt;
            if (chef_x < target)
                chef_x = target;
        }
    }

    /* chegadas e paciencia */
    for (i = 0; i < NCUST; i++) {
        if (cust_state[i] == 0) {
            if (spawn_timer[i] > 0) {
                spawn_timer[i] -= dt;
                if (spawn_timer[i] <= 0)
                    new_customer(i);
            }
        } else {
            int bucket;
            patience[i] -= dt;
            if (patience[i] <= 0) {
                angry_leave(i);
                if (lives <= 0)
                    return 0;
                continue;
            }
            bucket = patience[i] * 16 / patience_max;
            if (bucket != patience_bucket[i]) {
                int was_calm = patience_bucket[i] > 5;
                patience_bucket[i] = bucket;
                draw_patience(i);
                if (was_calm && bucket <= 5)
                    cust_dirty[i] = 1;  /* boca vira zangada */
            }
        }
    }

    if ((frame_no & 15) == 0) {
        blink_on = !blink_on;
        ticket_dirty[selected] = 1;
    }
    if (served_day >= quota)
        return 1;
    return 0;
}

static void day_banner(void)
{
    int i;
    rect_fast(14, 62, 100, 56, COL_GREEN);
    rect_fast(16, 64, 96, 52, COL_BLUE);
    draw_text_c(72, "DAY", COL_YELLOW, 2);
    draw_num(74, 72, (unsigned int)day, 2, COL_YELLOW);
    draw_text_c(90, "MORE CUSTOMERS!", COL_GREEN, 1);
    draw_text_c(100, "LESS PATIENCE!", COL_RED, 1);
    sfx_start(5);
    for (i = 0; i < 80; i++) {
        sfx_tick(1);
        frame_wait();
        frame_no++;
    }
    sound_off();
}

static void play_game(void)
{
    int prev_input = 0xFFFF;
    unsigned int last_ticks = ticks;

    score = 0;
    day = 1;
    lives = 3;
    served_day = 0;
    served_total = 0;
    angry_total = 0;
    added_count = 0;
    wrong_count = 0;
    banner_timer = 0;
    blink_on = 1;
    setup_day();

    while (lives > 0) {
        int input, dt, day_done;
        unsigned int now = ticks;
        dt = (int)((now - last_ticks) / 12U);
        last_ticks = now;
        if (dt < 1) dt = 1;
        if (dt > 3) dt = 3;
        frame_no++;

        input = read_input();
        day_done = update_game(input, prev_input, dt);
        prev_input = input;
        refresh_dynamic();
        sfx_tick(dt);
        frame_wait();

        if (day_done && lives > 0) {
            day++;
            served_day = 0;
            day_banner();
            setup_day();
            prev_input = 0xFFFF;
            last_ticks = ticks;
        }
    }
}

/* ---------------- titulo e fim de jogo -------------------------- */
static void draw_title_burger(int bob)
{
    int i;
    static const unsigned char layers[6] = {
        ING_BUN, ING_MEAT, ING_CHEESE, ING_LETTUCE, ING_TOMATO,
        ING_TOP
    };
    rect_fast(34, 52, 60, 44, COL_BLUE);
    for (i = 0; i < 6; i++)
        draw_ing(40, 88 - i * 6 + bob, 48, 6, layers[i]);
}

static void draw_title(void)
{
    rect_fast(0, 0, 128, 192, COL_BLUE);
    rect_fast(0, 0, 128, 8, COL_RED);
    rect_fast(0, 184, 128, 8, COL_RED);
    draw_text_c(14, "HAMBURGER", COL_RED, 3);
    draw_text_c(12, "HAMBURGER", COL_YELLOW, 3);
    draw_text_c(32, "SHOP", COL_YELLOW, 3);
    draw_title_burger(0);
    draw_text_c(102, "BUILD EACH ORDER IN ORDER!", COL_GREEN, 1);
    draw_text_c(112, "O P STATION  Q A CUSTOMER", COL_YELLOW, 1);
    draw_text_c(120, "M OR FIRE: ADD INGREDIENT", COL_YELLOW, 1);
    draw_text_c(130, "SERVE BEFORE PATIENCE RUNS OUT", COL_GREEN, 1);
    draw_text_c(142, "DR MARCELO COELHO SILVA", COL_YELLOW, 1);
    draw_text_c(150, "OAB-ES 28266", COL_YELLOW, 1);
    if (hi_score > 0) {
        draw_text(38, 160, "BEST", COL_GREEN, 1);
        draw_num(58, 160, hi_score, 5, COL_YELLOW);
    }
}

static void title_screen(void)
{
    int input, prev = 0xFFFF;
    draw_title();
    for (;;) {
        input = read_input();
        if ((input & MOVE_FIRE) && !(prev & MOVE_FIRE)) {
            control_joystick_mode = input_fire_joy && !input_fire_key;
            rng_state += (unsigned int)frame_no * 37U + 11U;
            return;
        }
        prev = input;
        frame_wait();
        frame_no++;
        if ((frame_no & 31) == 0)
            draw_title_burger((frame_no >> 5) & 1 ? 2 : 0);
        if ((frame_no & 15) == 0) {
            rect_fast(8, 170, 112, 7, COL_BLUE);
            if ((frame_no >> 4) & 1)
                draw_text_c(171, "M KEYBOARD - FIRE JOYSTICK",
                            COL_YELLOW, 1);
        }
    }
}

static void game_over_screen(void)
{
    int input, prev = 0xFFFF;
    rect_fast(14, 52, 100, 88, COL_GREEN);
    rect_fast(16, 54, 96, 84, COL_BLUE);
    draw_text_c(64, "SHOP CLOSED", COL_RED, 2);
    draw_text_c(62, "SHOP CLOSED", COL_YELLOW, 2);
    draw_text(30, 84, "SCORE", COL_GREEN, 1);
    draw_num(54, 84, score, 5, COL_YELLOW);
    draw_text(30, 94, "SERVED", COL_GREEN, 1);
    draw_num(58, 94, (unsigned int)served_total, 3, COL_YELLOW);
    draw_text(30, 104, "DAY", COL_GREEN, 1);
    draw_num(46, 104, (unsigned int)day, 2, COL_YELLOW);
    draw_text(30, 114, "BEST", COL_GREEN, 1);
    draw_num(50, 114, hi_score, 5, COL_YELLOW);
    if (score >= hi_score && score > 0)
        draw_text_c(124, "NEW BEST!", COL_RED, 1);
    draw_text_c(132, "FIRE TO RETURN", COL_GREEN, 1);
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
    rng_state = 0xACE1U;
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
