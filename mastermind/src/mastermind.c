/*
 * MASTERMIND MC-1000 - conversao homebrew para o CCE MC-1000
 * ----------------------------------------------------------
 * Recriacao ORIGINAL, escrita do zero em C (z88dk, alvo +mc1000),
 * inspirada no classico jogo de deducao de codigo (Mastermind,
 * AX-6, ASCII, 1982, NEC PC-6001 Mode 1): o computador sorteia
 * um codigo secreto de 4 pinos e o jogador tem 10 tentativas
 * para deduzi-lo. Cada tentativa recebe pinos de retorno:
 * PRETO = cor certa no lugar certo; BRANCO = cor certa em
 * outro lugar (sem contar duas vezes quando ha repeticoes).
 * Nenhuma ROM, codigo, arte ou som do original foi copiado;
 * desenho, sons e regras de detalhe sao originais, feitos para
 * o hardware do MC-1000. Sequencia 09 do conjunto
 * "Jogos PC 6001 - MC 1000".
 * Credito: Preparado pelo Dr. Marcelo Coelho Silva, advogado
 * OAB-ES 28266.
 *
 * Niveis (escolhidos no titulo com O/P ou esquerda/direita do
 * joystick; vencer sobe de nivel ate o 3):
 *   1 FACIL   - 4 tipos de pino, segredo SEM repeticao;
 *   2 MEDIO   - 6 tipos de pino, segredo COM repeticao;
 *   3 DIFICIL - 8 tipos de pino, segredo COM repeticao.
 * Sempre 4 pinos no codigo e 10 tentativas.
 *
 * Video: MC6847 em CG6, 128x192, 4 cores, VRAM em 0x8000,
 * porta 0x80 = 0x98 (CSS=0: verde/amarelo/azul/vermelho).
 * CSS=0 e o certo aqui: os 4 pinos solidos usam exatamente as
 * 4 cores (1 verde, 2 amarelo, 3 azul, 4 vermelho) e o fundo
 * azul escuro serve de "preto" dos pinos de retorno, com o
 * amarelo claro fazendo o papel do "branco" (o CG6 nao tem
 * preto nem branco em nenhum CSS; o CSS=1, buff/ciano/
 * magenta/laranja, perderia o verde, o azul e o vermelho e o
 * fundo ficaria claro demais para destacar os pinos). Como 4
 * cores nao bastam para os niveis 2 e 3, os tipos 5 a 8 sao
 * PADROES de duas cores (xadrez verde-amarelo, listras
 * vermelho-amarelo, listras azul-verde e diagonal
 * vermelho-azul). Todo pino leva moldura contrastante e o
 * numero do tipo no centro, para a leitura nao depender so
 * da cor.
 *
 * Motor dos portes anteriores (Freeway/H.E.R.O./Pitfall/Simon,
 * provados no MAME4droid do Marcelo):
 *  - Modo de jogo do MC-1000: fita principal -subtype=gaming
 *    (TLOAD, origem 0x0100, entrada 0x0200), pagina de
 *    variaveis 0x0100-0x01FF reinicializada na partida, placar
 *    espelhado em MC_SCOREA/MC_SCOREB e IRQ da ROM NAO
 *    encadeada.
 *  - Desenho incremental: so a casa/pino que muda, a linha da
 *    tentativa enviada, o campo do HUD que muda e a mensagem
 *    sao redesenhados; o tabuleiro inteiro so na troca de tela.
 *  - AY-3-8910 direto, reg7 reescrito a cada varredura da
 *    matriz; tom por tipo de pino no canal A, ruido no erro.
 *  - IRQ propria de 368 Hz so contando ticks; quadros de
 *    ~30 fps compensados por dt.
 *  - Quem comeca escolhe o modo: M/espaco = teclado (O/P move
 *    a casa, Q/A troca o pino, M/espaco envia a tentativa);
 *    fogo do joystick 1 = joystick (esquerda/direita move,
 *    cima/baixo troca o pino, fogo envia). A tecla Q e
 *    eletricamente o "baixo" do joystick 1, por isso os modos
 *    nao se misturam.
 */

#include <stdint.h>
#include <string.h>
#include <arch/z80.h>

#define COL_GREEN   0
#define COL_YELLOW  1
#define COL_BLUE    2
#define COL_RED     3

#define MAX_ATTEMPTS 10
#define CODE_LEN     4
#define MAX_TYPES    8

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
    {'A', {2,5,7,5,5}}, {'C', {3,4,4,4,3}},
    {'D', {6,5,5,5,6}}, {'E', {7,4,6,4,7}}, {'F', {7,4,6,4,4}},
    {'G', {3,4,5,5,3}}, {'H', {5,5,7,5,5}}, {'I', {7,2,2,2,7}},
    {'L', {4,4,4,4,7}},
    {'M', {5,7,7,5,5}}, {'N', {5,7,7,7,5}}, {'O', {2,5,5,5,2}},
    {'P', {6,5,6,4,4}}, {'Q', {2,5,5,6,3}}, {'R', {6,5,6,5,5}},
    {'S', {3,4,2,1,6}}, {'T', {7,2,2,2,2}}, {'V', {5,5,5,5,2}}, {'Y', {5,5,2,2,2}}, {'-', {0,0,7,0,0}}, {'!', {2,2,2,0,2}}, {'U', {5,5,5,5,7}}, {':', {0,2,0,2,0}},
    {'B', {6,5,6,5,6}}, {'J', {7,1,1,5,2}}, {'K', {5,5,6,5,5}},
    {'W', {5,5,7,7,5}}, {'X', {5,5,2,5,5}}, {'Z', {7,1,2,4,7}},
    {'^', {2,5,0,0,0}}, {'>', {4,2,1,2,4}}, {'<', {1,2,4,2,1}},
    {'?', {7,1,3,0,2}}, {'.', {0,0,0,0,2}},
    {'+', {0,2,7,2,0}}, {'=', {0,7,0,7,0}}, {'/', {1,1,2,4,4}},
    {0, {0,0,0,0,0}}
};

/* Texto em escala 1 em assembly: o laco em C, com uma chamada
 * por pixel/corrida, levava segundos para desenhar as telas
 * com muito texto (titulo/tabuleiro). Busca o glifo na tabela
 * e plota direto pelo plot_core do motor. */
static void draw_text_fast(int x, int y, const char *s, unsigned char c);
#asm
_draw_text_fast:
    push ix
    ld ix,0
    add ix,sp
    ld a,(ix+4)         ; cor
    ld (dt_c),a
    ld l,(ix+6)         ; texto
    ld h,(ix+7)
    ld (dt_ptr),hl
    ld l,(ix+8)         ; y
    ld h,(ix+9)
    ld (dt_y),hl
    ld l,(ix+10)        ; x
    ld h,(ix+11)
    ld (dt_x),hl
    pop ix
dt_char:
    ld hl,(dt_ptr)
    ld a,(hl)
    or a
    ret z
    inc hl
    ld (dt_ptr),hl
    ld (dt_ch),a
    ld hl,_font
dt_find:
    ld a,(hl)
    or a
    jr z,dt_found
    ld b,a
    ld a,(dt_ch)
    cp b
    jr z,dt_found
    ld de,6
    add hl,de
    jr dt_find
dt_found:
    inc hl
    ld (dt_rows),hl
    xor a
    ld (dt_r),a
dt_row:
    ld a,(dt_r)
    cp 5
    jr z,dt_next
    ld hl,(dt_rows)
    ld e,a
    ld d,0
    add hl,de
    ld a,(hl)
    ld (dt_bits),a
    xor a
    ld (dt_col),a
    ld a,(dt_bits)
    and 4
    call nz,dt_plot
    ld a,1
    ld (dt_col),a
    ld a,(dt_bits)
    and 2
    call nz,dt_plot
    ld a,2
    ld (dt_col),a
    ld a,(dt_bits)
    and 1
    call nz,dt_plot
    ld a,(dt_r)
    inc a
    ld (dt_r),a
    jr dt_row
dt_next:
    ld hl,(dt_x)
    ld de,4
    add hl,de
    ld (dt_x),hl
    jr dt_char
dt_plot:
    ld a,(dt_c)
    ld (plot_c),a
    ld hl,(dt_x)
    ld a,(dt_col)
    ld e,a
    ld d,0
    add hl,de
    ld (plot_x),hl
    ld hl,(dt_y)
    ld a,(dt_r)
    ld e,a
    ld d,0
    add hl,de
    ld (plot_y),hl
    jp plot_core
dt_ptr: dw 0
dt_x: dw 0
dt_y: dw 0
dt_rows: dw 0
dt_c: db 0
dt_ch: db 0
dt_r: db 0
dt_col: db 0
dt_bits: db 0
#endasm

static void draw_text(int x, int y, const char *s, unsigned char c, int scale)
{
    int r, col, run;
    const struct glyph *g;
    if (scale == 1) {
        draw_text_fast(x, y, s, c);
        return;
    }
    for (; *s; s++) {
        g = font;
        while (g->ch && g->ch != *s) g++;
        for (r = 0; r < 5; r++) {
            col = 0;
            while (col < 3) {
                if (g->rows[r] & (4 >> col)) {
                    run = 1;
                    while (col + run < 3
                           && (g->rows[r] & (4 >> (col + run))))
                        run++;
                    rect_fast(x + col * scale, y + r * scale,
                              run * scale, scale, c);
                    col += run;
                } else {
                    col++;
                }
            }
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

/* ---------------- entrada: matriz direta pelo AY ----------------
 * Linhas provadas nos portes anteriores:
 * Y1 (0xFD): A=01 I/joy-cima=02 Q/joy-baixo=04 Y/joy-esq=08
 *            1/joy-dir=10 9/fogo=20
 * Y0 (0xFE): P=04   Y5 (0xDF): M=02   Y7 (0x7F): O=02
 * Y4 (0xEF): espaco=08
 * Teclado: O/P move a casa, Q/A troca o pino, M/espaco envia.
 * Joystick: esquerda/direita move, cima/baixo troca, fogo envia. */
#define AY_MIXER 0x5C
#define IN_LEFT  1
#define IN_RIGHT 2
#define IN_UP    4
#define IN_DOWN  8
#define IN_FIRE  16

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
    input_fire_joy = 0;
    input_fire_key = 0;
    if (control_joystick_mode) {
        if (y1 & 0x08) input |= IN_LEFT;
        if (y1 & 0x10) input |= IN_RIGHT;
        if (y1 & 0x02) input |= IN_UP;
        if (y1 & 0x04) input |= IN_DOWN;
        if (y1 & 0x20) {
            input |= IN_FIRE;
            input_fire_joy = 1;
        }
    } else {
        if (scan_line(0x7F) & 0x02) input |= IN_LEFT;   /* O */
        if (scan_line(0xFE) & 0x04) input |= IN_RIGHT;  /* P */
        if (y1 & 0x04) input |= IN_UP;                  /* Q */
        if (y1 & 0x01) input |= IN_DOWN;                /* A */
        if (scan_line(0xDF) & 0x02) input_fire_key = 1; /* M */
        if (scan_line(0xEF) & 0x08) input_fire_key = 1; /* espaco */
        if (input_fire_key) input |= IN_FIRE;
    }
    return input;
}

/* Titulo: le os dois modos ao mesmo tempo. O/P ou esquerda/
 * direita do joystick escolhem o nivel; M/espaco comeca no
 * teclado e o fogo comeca no joystick. */
#define TI_LEFT  1
#define TI_RIGHT 2
#define TI_KEY   4
#define TI_JOY   8

static int read_title_input(void)
{
    int input = 0;
    unsigned char y1 = scan_line(0xFD);
    if (scan_line(0x7F) & 0x02) input |= TI_LEFT;       /* O */
    if (y1 & 0x08) input |= TI_LEFT;                    /* joy esq */
    if (scan_line(0xFE) & 0x04) input |= TI_RIGHT;      /* P */
    if (y1 & 0x10) input |= TI_RIGHT;                   /* joy dir */
    if (scan_line(0xDF) & 0x02) input |= TI_KEY;        /* M */
    if (scan_line(0xEF) & 0x08) input |= TI_KEY;        /* espaco */
    if (y1 & 0x20) input |= TI_JOY;                     /* fogo/9 */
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
 * Canal A: tom do pino/acao. Ruido no canal C: erro.
 * Mixer 0x5C: IOA saida (bit6=1), IOB entrada (bit7=0), tom A
 * ligado, tons B/C desligados, ruido so no C. A varredura da
 * matriz reescreve este mesmo valor no reg7. */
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
}

static void sound_off(void)
{
    ay_tone(0, 0, 0);
    ay_noise(16, 0);
}

static int sound_timer;

static void play_tone(int period, int vol, int frames)
{
    ay_tone(0, period, vol);
    sound_timer = frames;
}

/* ---------------- estado exposto (smoke test le pelo .map) ------- */
int game_state;         /* 0 titulo 1 jogando 2 resultado */
int level;              /* nivel do codigo atual (1..3) */
int selected_level;     /* nivel escolhido no titulo */
int types_count;        /* tipos de pino do nivel (4/6/8) */
int allow_repeat;       /* segredo pode repetir pino (nivel 2+) */
int attempts_used;
int attempts_max;
int cursor_pos;         /* casa atual da tentativa (0..3) */
int score;
int hi_score;
int round_no;           /* codigo atual da partida */
int won;                /* resultado do ultimo codigo */
int last_black;         /* pinos pretos da ultima tentativa */
int last_white;         /* pinos brancos da ultima tentativa */
int last_points;        /* pontos ganhos no ultimo codigo */
unsigned int rng_state;
unsigned char secret[CODE_LEN];
signed char guess[CODE_LEN];            /* -1 = casa vazia */
signed char hist[MAX_ATTEMPTS][CODE_LEN];
signed char hist_black[MAX_ATTEMPTS];
signed char hist_white[MAX_ATTEMPTS];

static int frame_no;
static int revealed;
static int result_timer;
static int result_step;
static char message[33];
static int hud_level, hud_round, hud_score;
static int palette_highlight;

static const unsigned char pin_border[MAX_TYPES] = {
    COL_YELLOW, COL_RED, COL_YELLOW, COL_YELLOW,
    COL_RED, COL_GREEN, COL_YELLOW, COL_YELLOW
};
static const unsigned char pin_num_col[MAX_TYPES] = {
    COL_BLUE, COL_BLUE, COL_YELLOW, COL_YELLOW,
    COL_BLUE, COL_BLUE, COL_YELLOW, COL_YELLOW
};
static const int pin_period[MAX_TYPES] = {
    214, 190, 170, 143, 128, 114, 101, 90
};

static void mirror_score(void)
{
    int a = score / 10;
    int b = hi_score / 10;
    if (a > 255) a = 255;
    if (b > 255) b = 255;
    *(volatile unsigned char *)0x0123 = (unsigned char)a;
    *(volatile unsigned char *)0x0124 = (unsigned char)b;
}

static unsigned int rng_next(void)
{
    rng_state ^= (unsigned int)(rng_state << 7);
    rng_state ^= (unsigned int)(rng_state >> 9);
    rng_state ^= (unsigned int)(rng_state << 8);
    return rng_state;
}

static int rng_below(int n)
{
    return (int)((rng_next() >> 8) % (unsigned int)n);
}

/* ---------------- desenho dos pinos ----------------
 * Pino de 12x12: moldura de 2 px, miolo de 8x8 (solido nos
 * tipos 1-4, padrao de duas cores nos tipos 5-8), numero do
 * tipo no centro e cantos cortados para parecer redondo. */
#define PIN_X(i) (20 + (i) * 16)
#define ROW_Y(r) (26 + (r) * 13)
#define SECRET_Y 12
#define PALETTE_X(i) (6 + (i) * 15)
#define PALETTE_Y 166

/* Cor do bloco 2x2 (bx,by em 0..3) do miolo do pino. */
static unsigned char pin_block(int type, int bx, int by)
{
    if (type < 4)
        return (unsigned char)type;     /* 0 verde 1 amarelo 2 azul 3 vermelho */
    if (type == 4) {                    /* xadrez verde-amarelo */
        if ((bx + by) & 1)
            return COL_YELLOW;
        return COL_GREEN;
    }
    if (type == 5) {                    /* listras vermelho-amarelo */
        if (by & 1)
            return COL_YELLOW;
        return COL_RED;
    }
    if (type == 6) {                    /* listras azul-verde */
        if (bx & 1)
            return COL_GREEN;
        return COL_BLUE;
    }
    /* diagonal vermelho-azul */
    if ((bx + by) & 1)
        return COL_BLUE;
    return COL_RED;
}

static void draw_pin(int x, int y, int type)
{
    int bx, by;
    char buf[2];
    rect_fast(x, y, 12, 12, pin_border[type]);
    if (type < 4) {
        rect_fast(x + 2, y + 2, 8, 8, (unsigned char)type);
    } else {
        for (by = 0; by < 4; by++)
            for (bx = 0; bx < 4; bx++)
                rect_fast(x + 2 + bx * 2, y + 2 + by * 2, 2, 2,
                          pin_block(type, bx, by));
    }
    buf[0] = (char)('1' + type);
    buf[1] = 0;
    draw_text(x + 4, y + 3, buf, pin_num_col[type], 1);
}

static void draw_empty_slot(int x, int y)
{
    rect_fast(x, y, 12, 12, COL_GREEN);
    rect_fast(x + 2, y + 2, 8, 8, COL_BLUE);
}

static void draw_covered(int x, int y)
{
    rect_fast(x, y, 12, 12, COL_YELLOW);
    rect_fast(x + 2, y + 2, 8, 8, COL_RED);
    draw_text(x + 4, y + 3, "?", COL_YELLOW, 1);
}

static void draw_locked(int x, int y, int type)
{
    char buf[2];
    rect_fast(x, y, 12, 12, COL_GREEN);
    rect_fast(x + 2, y + 2, 8, 8, COL_BLUE);
    buf[0] = (char)('1' + type);
    buf[1] = 0;
    draw_text(x + 4, y + 3, buf, COL_GREEN, 1);
}

/* Pino de retorno de 6x6: preto = miolo azul (o "preto" do
 * CSS=0) com moldura amarela; branco = miolo amarelo claro
 * com moldura vermelha; vazio = contorno verde. */
#define FB_EMPTY 0
#define FB_BLACK 1
#define FB_WHITE 2

static void draw_feedback_peg(int x, int y, int kind)
{
    if (kind == FB_BLACK) {
        rect_fast(x, y, 6, 6, COL_YELLOW);
        rect_fast(x + 1, y + 1, 4, 4, COL_BLUE);
    } else if (kind == FB_WHITE) {
        rect_fast(x, y, 6, 6, COL_RED);
        rect_fast(x + 1, y + 1, 4, 4, COL_YELLOW);
    } else {
        rect_fast(x, y, 6, 6, COL_GREEN);
        rect_fast(x + 1, y + 1, 4, 4, COL_BLUE);
        plot(x + 2, y + 2, COL_GREEN);
        plot(x + 3, y + 3, COL_GREEN);
    }
}

static void draw_frame(int x, int y, int w, int h, unsigned char c)
{
    rect_fast(x, y, w, 1, c);
    rect_fast(x, y + h - 1, w, 1, c);
    rect_fast(x, y, 1, h, c);
    rect_fast(x + w - 1, y, 1, h, c);
}

/* ---------------- tabuleiro ---------------- */
static void set_message(const char *s)
{
    int i = 0;
    while (s[i] && i < 32) {
        message[i] = s[i];
        i++;
    }
    message[i] = 0;
}

static void draw_message(void)
{
    rect_fast(0, 157, 128, 7, COL_BLUE);
    draw_text_c(158, message, COL_YELLOW, 1);
}

static void draw_hud(int force)
{
    if (force || hud_level != level) {
        hud_level = level;
        rect_fast(2, 2, 32, 6, COL_BLUE);
        draw_text(2, 2, "NIVEL", COL_GREEN, 1);
        draw_num(24, 2, (unsigned int)level, 1, COL_YELLOW);
    }
    if (force || hud_round != round_no) {
        hud_round = round_no;
        rect_fast(38, 2, 36, 6, COL_BLUE);
        draw_text(38, 2, "CODIGO", COL_GREEN, 1);
        draw_num(64, 2, (unsigned int)round_no, 2, COL_YELLOW);
    }
    if (force || hud_score != score) {
        hud_score = score;
        rect_fast(78, 2, 48, 6, COL_BLUE);
        draw_text(78, 2, "PONTOS", COL_GREEN, 1);
        draw_num(104, 2, (unsigned int)score, 4, COL_YELLOW);
    }
}

static void draw_secret_row(void)
{
    int i;
    rect_fast(18, SECRET_Y - 1, 66, 14, COL_BLUE);
    for (i = 0; i < CODE_LEN; i++) {
        if (revealed)
            draw_pin(PIN_X(i), SECRET_Y, secret[i]);
        else
            draw_covered(PIN_X(i), SECRET_Y);
    }
    rect_fast(86, SECRET_Y, 40, 12, COL_BLUE);
    draw_text(86, SECRET_Y + 3, "SEGREDO", COL_GREEN, 1);
}

static void draw_row(int r)
{
    int i, y = ROW_Y(r);
    int submitted = r < attempts_used;
    int current = 0;
    if (game_state == 1 && r == attempts_used)
        current = 1;
    rect_fast(0, y - 1, 128, 14, COL_BLUE);
    draw_num(2, y + 3, (unsigned int)(r + 1), 2,
             current ? COL_YELLOW : COL_GREEN);
    if (current)
        draw_text(11, y + 3, ">", COL_RED, 1);
    for (i = 0; i < CODE_LEN; i++) {
        if (submitted)
            draw_pin(PIN_X(i), y, hist[r][i]);
        else if (current && guess[i] >= 0)
            draw_pin(PIN_X(i), y, guess[i]);
        else
            draw_empty_slot(PIN_X(i), y);
    }
    if (current) {
        unsigned char fc = COL_YELLOW;
        if ((frame_no >> 4) & 1)
            fc = COL_RED;
        draw_frame(PIN_X(cursor_pos) - 1, y - 1, 14, 14, fc);
    }
    /* retorno: pretos primeiro, depois brancos, 2x2 */
    for (i = 0; i < 4; i++) {
        int kind = FB_EMPTY;
        int fx = 88 + (i & 1) * 8;
        int fy = y + (i >> 1) * 7;
        if (submitted) {
            if (i < hist_black[r])
                kind = FB_BLACK;
            else if (i < hist_black[r] + hist_white[r])
                kind = FB_WHITE;
        }
        draw_feedback_peg(fx, fy, kind);
    }
    if (submitted) {
        char buf[5];
        buf[0] = (char)('0' + hist_black[r]);
        buf[1] = 'P';
        buf[2] = (char)('0' + hist_white[r]);
        buf[3] = 'B';
        buf[4] = 0;
        draw_text(106, y + 3, buf, COL_YELLOW, 1);
    }
    rect_fast(18, y + 12, 66, 1, COL_GREEN);
}

/* Redesenha so a casa atual (cursor/pino mudado/piscada). */
static void draw_current_slot(int slot)
{
    int y = ROW_Y(attempts_used);
    rect_fast(PIN_X(slot) - 1, y - 1, 14, 14, COL_BLUE);
    if (guess[slot] >= 0)
        draw_pin(PIN_X(slot), y, guess[slot]);
    else
        draw_empty_slot(PIN_X(slot), y);
    if (slot == cursor_pos && game_state == 1) {
        unsigned char fc = COL_YELLOW;
        if ((frame_no >> 4) & 1)
            fc = COL_RED;
        draw_frame(PIN_X(slot) - 1, y - 1, 14, 14, fc);
    }
    rect_fast(18, y + 12, 66, 1, COL_GREEN);
}

static void draw_palette_pin(int type)
{
    int x = PALETTE_X(type);
    rect_fast(x - 1, PALETTE_Y - 1, 14, 14, COL_BLUE);
    if (type < types_count)
        draw_pin(x, PALETTE_Y, type);
    else
        draw_locked(x, PALETTE_Y, type);
    if (type == palette_highlight)
        draw_frame(x - 1, PALETTE_Y - 1, 14, 14, COL_RED);
}

static void update_palette_highlight(void)
{
    int want = -1;
    if (game_state == 1)
        want = guess[cursor_pos];
    if (want == palette_highlight)
        return;
    if (palette_highlight >= 0) {
        int old = palette_highlight;
        palette_highlight = -1;
        draw_palette_pin(old);
    }
    palette_highlight = want;
    if (palette_highlight >= 0)
        draw_palette_pin(palette_highlight);
}

static void draw_board(void)
{
    int r, i;
    rect_fast(0, 0, 128, 192, COL_BLUE);
    hud_level = hud_round = hud_score = -1;
    draw_hud(1);
    rect_fast(0, 9, 128, 1, COL_GREEN);
    draw_secret_row();
    for (r = 0; r < MAX_ATTEMPTS; r++)
        draw_row(r);
    draw_message();
    palette_highlight = -1;
    for (i = 0; i < MAX_TYPES; i++)
        draw_palette_pin(i);
    update_palette_highlight();
    draw_text_c(183, "MARCELO COELHO SILVA", COL_YELLOW, 1);
}


/* ---------------- regras ---------------- */
static void make_secret(void)
{
    int i, j, tmp;
    unsigned char pool[MAX_TYPES];
    if (level == 1) {
        types_count = 4;
        allow_repeat = 0;
    } else if (level == 2) {
        types_count = 6;
        allow_repeat = 1;
    } else {
        types_count = 8;
        allow_repeat = 1;
    }
    if (allow_repeat) {
        for (i = 0; i < CODE_LEN; i++)
            secret[i] = (unsigned char)rng_below(types_count);
    } else {
        for (i = 0; i < types_count; i++)
            pool[i] = (unsigned char)i;
        for (i = types_count - 1; i > 0; i--) {
            j = rng_below(i + 1);
            tmp = pool[i];
            pool[i] = pool[j];
            pool[j] = (unsigned char)tmp;
        }
        for (i = 0; i < CODE_LEN; i++)
            secret[i] = pool[i];
    }
}

/* Pretos: cor e lugar certos. Brancos: cor certa em outro
 * lugar, contando cada pino do segredo uma unica vez, mesmo
 * com repeticoes na tentativa ou no segredo. */
static void score_guess(int *black_out, int *white_out)
{
    int i, t;
    int black = 0;
    int white = 0;
    int secret_left[MAX_TYPES];
    int guess_left[MAX_TYPES];
    for (t = 0; t < MAX_TYPES; t++) {
        secret_left[t] = 0;
        guess_left[t] = 0;
    }
    for (i = 0; i < CODE_LEN; i++) {
        if (guess[i] == secret[i]) {
            black++;
        } else {
            secret_left[secret[i]]++;
            guess_left[guess[i]]++;
        }
    }
    for (t = 0; t < MAX_TYPES; t++) {
        if (secret_left[t] < guess_left[t])
            white += secret_left[t];
        else
            white += guess_left[t];
    }
    *black_out = black;
    *white_out = white;
}

static void append_str(char *buf, const char *s)
{
    int i = 0;
    int j = 0;
    while (buf[i])
        i++;
    while (s[j]) {
        buf[i] = s[j];
        i++;
        j++;
    }
    buf[i] = 0;
}

static void append_num(char *buf, int value)
{
    char tmp[8];
    int n = 0;
    int i = 0;
    if (value == 0)
        tmp[n++] = '0';
    while (value > 0) {
        tmp[n++] = (char)('0' + value % 10);
        value /= 10;
    }
    while (buf[i])
        i++;
    while (n > 0) {
        n--;
        buf[i] = tmp[n];
        i++;
    }
    buf[i] = 0;
}

static const char *hint_message(void)
{
    if (control_joystick_mode)
        return "SETAS MOVE/PINO FOGO ENVIA";
    return "O/P MOVE Q/A PINO M ENVIA";
}

static void start_code(void)
{
    int i, r;
    make_secret();
    attempts_max = MAX_ATTEMPTS;
    attempts_used = 0;
    cursor_pos = 0;
    won = 0;
    revealed = 0;
    last_black = 0;
    last_white = 0;
    last_points = 0;
    for (i = 0; i < CODE_LEN; i++)
        guess[i] = -1;
    for (r = 0; r < MAX_ATTEMPTS; r++) {
        hist_black[r] = 0;
        hist_white[r] = 0;
        for (i = 0; i < CODE_LEN; i++)
            hist[r][i] = -1;
    }
    game_state = 1;
    set_message(hint_message());
    draw_board();
}

static void cycle_pin(int dir)
{
    int v = guess[cursor_pos];
    if (v < 0) {
        if (dir > 0)
            v = 0;
        else
            v = types_count - 1;
    } else {
        v += dir;
        if (v >= types_count)
            v = 0;
        if (v < 0)
            v = types_count - 1;
    }
    guess[cursor_pos] = (signed char)v;
    draw_current_slot(cursor_pos);
    update_palette_highlight();
    play_tone(pin_period[v], 11, 5);
}

static void move_cursor(int dir)
{
    int old = cursor_pos;
    cursor_pos += dir;
    if (cursor_pos < 0)
        cursor_pos = CODE_LEN - 1;
    if (cursor_pos >= CODE_LEN)
        cursor_pos = 0;
    draw_current_slot(old);
    draw_current_slot(cursor_pos);
    update_palette_highlight();
    play_tone(320, 6, 3);
}

static void submit_guess(void)
{
    int i, black, white;
    char buf[33];
    for (i = 0; i < CODE_LEN; i++) {
        if (guess[i] < 0) {
            int old = cursor_pos;
            cursor_pos = i;
            draw_current_slot(old);
            draw_current_slot(cursor_pos);
            update_palette_highlight();
            set_message("FALTAM PINOS NA TENTATIVA!");
            draw_message();
            ay_tone(0, 760, 12);
            ay_noise(10, 8);
            sound_timer = 8;
            return;
        }
    }
    score_guess(&black, &white);
    last_black = black;
    last_white = white;
    for (i = 0; i < CODE_LEN; i++)
        hist[attempts_used][i] = guess[i];
    hist_black[attempts_used] = (signed char)black;
    hist_white[attempts_used] = (signed char)white;
    attempts_used++;
    if (black == CODE_LEN) {
        won = 1;
        revealed = 1;
        game_state = 2;
        last_points = level * 100
            + (attempts_max - attempts_used + 1) * 10;
        score += last_points;
        if (score > hi_score)
            hi_score = score;
        mirror_score();
        draw_row(attempts_used - 1);
        draw_secret_row();
        draw_hud(0);
        update_palette_highlight();
        buf[0] = 0;
        append_str(buf, "ACERTOU! +");
        append_num(buf, last_points);
        if (control_joystick_mode)
            append_str(buf, " FOGO CONTINUA");
        else
            append_str(buf, " M CONTINUA");
        set_message(buf);
        draw_message();
        result_timer = 0;
        result_step = -1;
        return;
    }
    if (attempts_used >= attempts_max) {
        won = 0;
        revealed = 1;
        game_state = 2;
        draw_row(attempts_used - 1);
        draw_secret_row();
        update_palette_highlight();
        if (control_joystick_mode)
            set_message("FIM! CODIGO ACIMA - FOGO VOLTA");
        else
            set_message("FIM! CODIGO ACIMA - M VOLTA");
        draw_message();
        ay_tone(0, 640, 12);
        ay_noise(14, 8);
        sound_timer = 24;
        result_timer = 0;
        result_step = -1;
        return;
    }
    draw_row(attempts_used - 1);
    for (i = 0; i < CODE_LEN; i++)
        guess[i] = -1;
    cursor_pos = 0;
    draw_row(attempts_used);
    update_palette_highlight();
    buf[0] = 0;
    append_num(buf, black);
    if (black == 1)
        append_str(buf, " PRETO  ");
    else
        append_str(buf, " PRETOS  ");
    append_num(buf, white);
    if (white == 1)
        append_str(buf, " BRANCO");
    else
        append_str(buf, " BRANCOS");
    set_message(buf);
    draw_message();
    play_tone(120, 10, 6);
}

/* Joga um codigo ate o resultado; devolve 1 se acertou. */
static int play_code(void)
{
    int prev_input = 0xFFFF;
    int blink_phase = 0;
    unsigned int last_ticks = ticks;
    start_code();
    for (;;) {
        int input, edge, dt;
        unsigned int now;
        frame_wait();
        frame_no++;
        now = ticks;
        dt = (int)((now - last_ticks) / 12U);
        last_ticks = now;
        if (dt < 1) dt = 1;
        if (dt > 3) dt = 3;
        input = read_input();
        edge = input & ~prev_input;
        prev_input = input;
        if (sound_timer > 0) {
            sound_timer -= dt;
            if (sound_timer <= 0)
                sound_off();
        }
        if (game_state == 1) {
            int phase = (frame_no >> 4) & 1;
            if (phase != blink_phase) {
                blink_phase = phase;
                draw_current_slot(cursor_pos);
            }
            if (edge & IN_LEFT)
                move_cursor(-1);
            else if (edge & IN_RIGHT)
                move_cursor(1);
            else if (edge & IN_UP)
                cycle_pin(1);
            else if (edge & IN_DOWN)
                cycle_pin(-1);
            else if (edge & IN_FIRE)
                submit_guess();
        } else {
            /* resultado: fanfarra se acertou, espera o fogo/M */
            result_timer += dt;
            if (won) {
                int step = result_timer / 9;
                if (step > 3) step = 3;
                if (step != result_step) {
                    static const int fanfare[4] = { 214, 170, 143, 107 };
                    result_step = step;
                    ay_tone(0, fanfare[step], 12);
                    sound_timer = 8;
                }
            }
            if (edge & IN_FIRE) {
                sound_off();
                return won;
            }
        }
    }
}

/* ---------------- titulo ---------------- */
static void draw_level_rows(void)
{
    static const char *names[3] = {
        "1 FACIL 4 PINOS SEM REPETIR",
        "2 MEDIO 6 PINOS COM REPETIR",
        "3 DIFICIL 8 PINOS COM REPETIR"
    };
    int i;
    rect_fast(0, 68, 128, 40, COL_BLUE);
    for (i = 0; i < 3; i++) {
        int y = 72 + i * 12;
        unsigned char c = COL_GREEN;
        if (i + 1 == selected_level) {
            c = COL_YELLOW;
            draw_frame(2, y - 3, 124, 11, COL_RED);
        }
        draw_text_c(y, names[i], c, 1);
    }
}

static void draw_title(void)
{
    int i;
    rect_fast(0, 0, 128, 192, COL_BLUE);
    draw_text_c(5, "MASTERMIND", COL_RED, 3);
    draw_text_c(3, "MASTERMIND", COL_YELLOW, 3);
    draw_text_c(22, "DEDUZA O CODIGO SECRETO", COL_GREEN, 1);
    for (i = 0; i < CODE_LEN; i++)
        draw_pin(24 + i * 16, 32, (i * 2 + 1) & 7);
    draw_feedback_peg(92, 32, FB_BLACK);
    draw_feedback_peg(100, 32, FB_BLACK);
    draw_feedback_peg(92, 40, FB_WHITE);
    draw_feedback_peg(100, 40, FB_EMPTY);
    draw_text(106, 35, "2P1B", COL_YELLOW, 1);
    draw_feedback_peg(14, 50, FB_BLACK);
    draw_text(24, 50, "P = COR E LUGAR", COL_YELLOW, 1);
    draw_feedback_peg(14, 59, FB_WHITE);
    draw_text(24, 59, "B = COR, OUTRO LUGAR", COL_YELLOW, 1);
    draw_level_rows();
    draw_text_c(110, "4 PINOS - 10 TENTATIVAS", COL_GREEN, 1);
    draw_text_c(122, "O/P ESCOLHE O NIVEL", COL_GREEN, 1);
    draw_text_c(132, "M TECLADO OU FOGO JOYSTICK", COL_GREEN, 1);
    draw_text_c(142, "JOGO: O/P MOVE Q/A PINO M ENVIA",
                COL_GREEN, 1);
    draw_text_c(152, "JOY: SETAS MOVE/PINO FOGO ENVIA",
                COL_GREEN, 1);
    if (hi_score > 0) {
        draw_text(38, 163, "RECORDE", COL_GREEN, 1);
        draw_num(70, 163, (unsigned int)hi_score, 4, COL_YELLOW);
    }
    draw_text_c(173, "PREPARADO PELO DR.", COL_YELLOW, 1);
    draw_text_c(183, "MARCELO COELHO SILVA", COL_YELLOW, 1);
}

static void title_screen(void)
{
    int input, prev = 0xFFFF;
    int attract = 0, attract_timer = 0;
    game_state = 0;
    control_joystick_mode = 0;
    draw_title();
    for (;;) {
        int i;
        frame_wait();
        frame_no++;
        input = read_title_input();
        if ((input & TI_JOY) && !(prev & TI_JOY)) {
            control_joystick_mode = 1;
            sound_off();
            return;
        }
        if ((input & TI_KEY) && !(prev & TI_KEY)) {
            control_joystick_mode = 0;
            sound_off();
            return;
        }
        if ((input & TI_LEFT) && !(prev & TI_LEFT)) {
            selected_level--;
            if (selected_level < 1)
                selected_level = 3;
            draw_level_rows();
            play_tone(190, 9, 4);
        }
        if ((input & TI_RIGHT) && !(prev & TI_RIGHT)) {
            selected_level++;
            if (selected_level > 3)
                selected_level = 1;
            draw_level_rows();
            play_tone(143, 9, 4);
        }
        prev = input;
        if (sound_timer > 0) {
            sound_timer--;
            if (sound_timer <= 0)
                sound_off();
        }
        attract_timer++;
        if (attract_timer >= 18) {
            attract_timer = 0;
            attract = (attract + 1) & 7;
            for (i = 0; i < CODE_LEN; i++)
                draw_pin(24 + i * 16, 32, (attract + i * 2 + 1) & 7);
        }
        if ((frame_no & 15) == 0) {
            rect_fast(8, 163, 112, 7, COL_BLUE);
            if (hi_score > 0 && ((frame_no >> 4) & 1)) {
                draw_text(38, 163, "RECORDE", COL_GREEN, 1);
                draw_num(70, 163, (unsigned int)hi_score, 4,
                         COL_YELLOW);
            } else if ((frame_no >> 4) & 1) {
                draw_text_c(163, "APERTE M OU FOGO", COL_YELLOW, 1);
            }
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
    selected_level = 1;
    level = 1;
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
        rng_state ^= (unsigned int)(ticks + 0xACE1U);
        if (rng_state == 0)
            rng_state = 0xACE1U;
        score = 0;
        level = selected_level;
        round_no = 1;
        mirror_score();
        for (;;) {
            if (!play_code())
                break;
            if (level < 3)
                level++;
            round_no++;
        }
    }
    return 0;
}
