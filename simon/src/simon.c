/*
 * SIMON MC-1000 - conversao homebrew para o CCE MC-1000
 * -----------------------------------------------------
 * Recriacao ORIGINAL, escrita do zero em C (z88dk, alvo +mc1000),
 * inspirada no classico jogo de memoria de sequencia de 4 paineis
 * coloridos com som (Simon, AX-1, ASCII, 1982, NEC PC-6001
 * Mode 1): o jogo acende uma sequencia de paineis, cada um com
 * seu tom, o jogador repete na ordem, a sequencia cresce 1 a
 * cada rodada, a velocidade aumenta e um erro (ou estourar o
 * tempo de resposta) encerra a partida. Nenhuma ROM, codigo,
 * arte ou som do original foi copiado; desenho, tons e regras
 * de detalhe sao originais, feitos para o hardware do MC-1000.
 * Sequencia 06 do conjunto "Jogos PC 6001 - MC 1000".
 * Credito: Preparado pelo Dr. Marcelo Coelho Silva, advogado
 * OAB-ES 28266.
 *
 * Video: MC6847 em CG6, 128x192, 4 cores, VRAM em 0x8000,
 * porta 0x80 = 0x98. Os 4 paineis usam as 4 cores do CSS
 * escolhido: CSS=0 da verde/amarelo/azul/vermelho, exatamente
 * as 4 cores classicas do Simon (1=verde, 2=amarelo, 3=azul,
 * 4=vermelho). O CSS=1 (buff/ciano/magenta/laranja) foi
 * descartado: nao tem verde, vermelho nem azul, e o buff e
 * claro demais para painel. Como o fundo azul e a cor do
 * painel 3, painel apagado e desenhado menor, com moldura fina
 * contrastante e numero pequeno; painel aceso cresce ate a
 * celula toda, com moldura grossa, numero grande e o tom do
 * painel - o sinal de aceso nao depende so da cor.
 *
 * Motor dos portes anteriores (Freeway/H.E.R.O./Pitfall,
 * provados no MAME4droid do Marcelo):
 *  - Modo de jogo do MC-1000: fita principal -subtype=gaming
 *    (TLOAD, origem 0x0100, entrada 0x0200), pagina de
 *    variaveis 0x0100-0x01FF reinicializada na partida, placar
 *    espelhado em MC_SCOREA/MC_SCOREB e IRQ da ROM NAO
 *    encadeada.
 *  - Desenho incremental: so o painel que acende/apaga, o campo
 *    do HUD que muda e a barra de tempo sao redesenhados.
 *  - AY-3-8910 direto, reg7 reescrito a cada varredura da
 *    matriz; tons por painel no canal A, ruido no erro.
 *  - IRQ propria de 368 Hz so contando ticks; temporizadores
 *    compensados por dt (quadros de ~30 fps).
 *  - Quem comeca escolhe o modo: M/espaco = teclado, paineis
 *    em Q (verde, sup. esq.), P (amarelo, sup. dir.), A (azul,
 *    inf. esq.) e M (vermelho, inf. dir.); fogo do joystick 1
 *    = joystick, paineis nas setas no sentido horario: cima
 *    verde, direita amarelo, esquerda azul, baixo vermelho.
 *    (Q e eletricamente o "baixo" do joystick 1, por isso os
 *    modos nao se misturam.)
 */

#include <stdint.h>
#include <string.h>
#include <arch/z80.h>

#define COL_GREEN   0
#define COL_YELLOW  1
#define COL_BLUE    2
#define COL_RED     3

#define MAX_SEQ     64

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
 * Y0 (0xFE): P=04   Y5 (0xDF): M=02   Y4 (0xEF): espaco=08
 * Paineis: 0=verde(sup.esq) 1=amarelo(sup.dir) 2=azul(inf.esq)
 *          3=vermelho(inf.dir). Bits 0-3 do retorno = paineis,
 * bit4 = comecar (M/espaco no teclado, fogo no joystick). */
#define AY_MIXER 0x5C
#define IN_START 16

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
    input_fire_joy = (y1 & 0x20) != 0;          /* fogo ou 9 */
    input_fire_key = 0;
    if (control_joystick_mode) {
        if (y1 & 0x02) input |= 1;              /* cima = verde */
        if (y1 & 0x10) input |= 2;              /* direita = amarelo */
        if (y1 & 0x08) input |= 4;              /* esquerda = azul */
        if (y1 & 0x04) input |= 8;              /* baixo = vermelho */
        if (input_fire_joy) input |= IN_START;
    } else {
        if (y1 & 0x04) input |= 1;              /* Q = verde */
        if (scan_line(0xFE) & 0x04) input |= 2; /* P = amarelo */
        if (y1 & 0x01) input |= 4;              /* A = azul */
        if (scan_line(0xDF) & 0x02) {           /* M = vermelho */
            input |= 8;
            input_fire_key = 1;
        }
        if (scan_line(0xEF) & 0x08)             /* espaco = comecar */
            input_fire_key = 1;
        if (input_fire_key) input |= IN_START;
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
 * Canal A: tom do painel. Ruido no canal C: erro.
 * Mixer 0x5C: IOA saida (bit6=1), IOB entrada (bit7=0), tom A
 * ligado, tons B/C desligados, ruido so no C. A varredura da
 * matriz reescreve este mesmo valor no reg7.
 * Periodos dos paineis (tons originais, escala agradavel):
 * verde 214, amarelo 170, azul 143, vermelho 107. */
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

/* ---------------- estado exposto (smoke test le pelo .map) ------- */
int game_state;         /* 0 titulo 1 mostrando 2 repetindo 3 fim */
int round_no;           /* rodada atual = tamanho da sequencia */
int seq_len;
int seq_pos;            /* posicao ja repetida na rodada */
int score;              /* rodadas completas */
int hi_score;           /* recorde de rodadas completas */
int lit_panel;          /* painel aceso, -1 = nenhum */
int last_panel;         /* ultimo painel mostrado/apertado */
int errors_count;
int show_lit_frames;    /* duracao do aceso na mostra (velocidade) */
int timeout_frames;     /* tempo restante p/ apertar */
unsigned int rng_state;
unsigned char seq[MAX_SEQ];

static const unsigned char panel_col[4] =
    { COL_GREEN, COL_YELLOW, COL_BLUE, COL_RED };
static const unsigned char panel_x[4] = { 16, 68, 16, 68 };
static const unsigned char panel_y[4] = { 30, 30, 82, 82 };
static const int panel_period[4] = { 214, 170, 143, 107 };
static const char panel_key[4] = { 'Q', 'P', 'A', 'M' };
static const char panel_arrow[4] = { '^', '>', '<', 'V' };

static int phase;
#define PH_PAUSE  0     /* pausa antes de mostrar ("OUCA") */
#define PH_LIT    1     /* painel aceso na mostra */
#define PH_GAP    2     /* intervalo entre paineis da mostra */
#define PH_INPUT  3     /* esperando o jogador repetir */
#define PH_FLASH  4     /* painel apertado aceso (acerto) */
#define PH_CLEAR  5     /* rodada completa: fanfarra curta */
#define PH_ERROR  6     /* erro: pisca o painel certo */
#define PH_OVER   7     /* tela de fim, esperando comecar */
static int phase_timer;
static int show_idx;
static int pressed_panel;
static int correct_panel;
static int won;
static int frame_no;
static int hud_round, hud_hi, hud_state, hud_pos, hud_bar;
static int tone_timer;
static int error_shown;

static void mirror_score(void)
{
    *(volatile unsigned char *)0x0123 = (unsigned char)score;
    *(volatile unsigned char *)0x0124 = (unsigned char)hi_score;
}

static int rng_panel(void)
{
    rng_state ^= (unsigned int)(rng_state << 7);
    rng_state ^= (unsigned int)(rng_state >> 9);
    rng_state ^= (unsigned int)(rng_state << 8);
    return (int)((rng_state >> 8) & 3);
}

/* velocidade crescente: aceso encurta a cada rodada */
static int lit_frames_for(int len)
{
    int f = 21 - len;
    if (f < 8) f = 8;
    return f;
}

static int timeout_for(int len)
{
    int f = 210 - len * 10;             /* 7 s -> minimo 3 s */
    if (f < 90) f = 90;
    return f;
}

/* ---------------- desenho ---------------- */
static unsigned char contrast_col(int p)
{
    return panel_col[p] == COL_YELLOW ? COL_BLUE : COL_YELLOW;
}

static void chamfer(int x, int y, int w, int h)
{
    int i;
    for (i = 0; i < 3; i++) {
        rect_fast(x, y + i, 3 - i, 1, COL_BLUE);
        rect_fast(x + w - (3 - i), y + i, 3 - i, 1, COL_BLUE);
        rect_fast(x, y + h - 1 - i, 3 - i, 1, COL_BLUE);
        rect_fast(x + w - (3 - i), y + h - 1 - i, 3 - i, 1, COL_BLUE);
    }
}

/* Desenha SO um painel (incremental): apagado menor com moldura
 * fina; aceso ocupa a celula, moldura grossa e numero grande. */
static void draw_panel(int p, int lit)
{
    int x = panel_x[p], y = panel_y[p];
    int inset = lit ? 0 : 4;
    int border = lit ? 3 : 2;
    int size = 44 - inset * 2;
    char buf[2];
    rect_fast(x, y, 44, 44, COL_BLUE);
    rect_fast(x + inset, y + inset, size, size, contrast_col(p));
    rect_fast(x + inset + border, y + inset + border,
              size - border * 2, size - border * 2, panel_col[p]);
    chamfer(x + inset, y + inset, size, size);
    buf[0] = (char)('1' + p);
    buf[1] = 0;
    if (lit)
        draw_text(x + 22 - 5, y + 22 - 8, buf, contrast_col(p), 3);
    else
        draw_text(x + 22 - 3, y + 22 - 5, buf, contrast_col(p), 2);
    buf[0] = control_joystick_mode ? panel_arrow[p] : panel_key[p];
    if (lit)
        draw_text(x + 36, y + 36, buf, contrast_col(p), 1);
    else
        draw_text(x + 32, y + 32, buf, contrast_col(p), 1);
}

static void draw_all_panels(void)
{
    int p;
    for (p = 0; p < 4; p++)
        draw_panel(p, p == lit_panel);
}

static void set_lit(int p, int with_tone)
{
    if (lit_panel >= 0 && lit_panel != p)
        draw_panel(lit_panel, 0);
    lit_panel = p;
    if (p >= 0) {
        draw_panel(p, 1);
        last_panel = p;
        if (with_tone)
            ay_tone(0, panel_period[p], 12);
    } else if (with_tone) {
        sound_off();
    }
}

static void draw_hud(int force)
{
    if (force || hud_round != round_no) {
        hud_round = round_no;
        rect_fast(2, 3, 44, 6, COL_BLUE);
        draw_text(2, 3, "RODADA", COL_GREEN, 1);
        draw_num(28, 3, (unsigned int)round_no, 2, COL_YELLOW);
    }
    if (force || hud_hi != hi_score) {
        hud_hi = hi_score;
        rect_fast(76, 3, 50, 6, COL_BLUE);
        draw_text(76, 3, "RECORDE", COL_GREEN, 1);
        draw_num(106, 3, (unsigned int)hi_score, 2, COL_YELLOW);
    }
    if (force || hud_state != game_state || hud_pos != seq_pos) {
        hud_state = game_state;
        hud_pos = seq_pos;
        rect_fast(0, 132, 128, 8, COL_BLUE);
        if (game_state == 1)
            draw_text_c(133, "OUCA A SEQUENCIA", COL_YELLOW, 1);
        else if (game_state == 2) {
            draw_text(34, 133, "REPITA", COL_GREEN, 1);
            draw_num(62, 133, (unsigned int)seq_pos, 2, COL_YELLOW);
            draw_text(71, 133, "/", COL_GREEN, 1);
            draw_num(76, 133, (unsigned int)seq_len, 2, COL_YELLOW);
        }
    }
}

static void draw_timeout_bar(int force)
{
    int w;
    if (game_state != 2) {
        if (force || hud_bar != -1) {
            hud_bar = -1;
            rect_fast(23, 143, 82, 6, COL_BLUE);
        }
        return;
    }
    w = timeout_frames * 78 / timeout_for(seq_len);
    if (w < 0) w = 0;
    if (w > 78) w = 78;
    if (force) {
        rect_fast(23, 143, 82, 6, COL_YELLOW);
        rect_fast(24, 144, 80, 4, COL_BLUE);
        hud_bar = -2;
    }
    if (w != hud_bar) {
        hud_bar = w;
        rect_fast(24, 144, 80, 4, COL_BLUE);
        if (w > 0)
            rect_fast(24, 144, w, 4,
                      timeout_frames < 60 ? COL_RED : COL_GREEN);
    }
}

static void draw_board(void)
{
    rect_fast(0, 0, 128, 192, COL_BLUE);
    draw_text_c(13, "SIMON", COL_YELLOW, 2);
    lit_panel = -1;
    draw_all_panels();
    if (control_joystick_mode) {
        draw_text_c(156, "CIMA VERDE  DIR AMARELO", COL_GREEN, 1);
        draw_text_c(166, "ESQ AZUL  BAIXO VERMELHO", COL_GREEN, 1);
    } else {
        draw_text_c(156, "Q VERDE  P AMARELO", COL_GREEN, 1);
        draw_text_c(166, "A AZUL  M VERMELHO", COL_GREEN, 1);
    }
    draw_text_c(182, "MARCELO COELHO SILVA", COL_YELLOW, 1);
    hud_round = hud_hi = hud_state = hud_pos = -1;
    hud_bar = -2;
    draw_hud(1);
    draw_timeout_bar(1);
}

/* ---------------- partida ---------------- */
static void start_round_show(void)
{
    game_state = 1;
    phase = PH_PAUSE;
    phase_timer = 24;
    show_idx = 0;
    seq_pos = 0;
    show_lit_frames = lit_frames_for(seq_len);
    set_lit(-1, 1);
    draw_hud(0);
    draw_timeout_bar(1);
}

static void start_game(void)
{
    int i;
    rng_state = (unsigned int)(ticks ^ 0xACE1U);
    if (rng_state == 0)
        rng_state = 0xACE1U;
    for (i = 0; i < MAX_SEQ; i++)
        seq[i] = (unsigned char)rng_panel();
    seq_len = 1;
    round_no = 1;
    score = 0;
    errors_count = 0;
    won = 0;
    lit_panel = -1;
    mirror_score();
    draw_board();
    start_round_show();
}

static void begin_input(void)
{
    game_state = 2;
    phase = PH_INPUT;
    seq_pos = 0;
    timeout_frames = timeout_for(seq_len);
    draw_hud(0);
    draw_timeout_bar(1);
}

static void game_over_overlay(void)
{
    rect_fast(14, 56, 100, 80, COL_GREEN);
    rect_fast(16, 58, 96, 76, COL_BLUE);
    if (won) {
        draw_text_c(66, "CAMPEAO!", COL_RED, 2);
        draw_text_c(64, "CAMPEAO!", COL_YELLOW, 2);
    } else {
        draw_text_c(66, "ERROU!", COL_RED, 2);
        draw_text_c(64, "ERROU!", COL_YELLOW, 2);
    }
    draw_text(34, 86, "RODADAS", COL_GREEN, 1);
    draw_num(66, 86, (unsigned int)score, 2, COL_YELLOW);
    draw_text(34, 96, "RECORDE", COL_GREEN, 1);
    draw_num(66, 96, (unsigned int)hi_score, 2, COL_YELLOW);
    if (score >= hi_score && score > 0)
        draw_text_c(108, "NOVO RECORDE!", COL_RED, 1);
    draw_text_c(122, control_joystick_mode ?
                "FOGO VOLTA" : "M OU ESPACO VOLTA", COL_GREEN, 1);
}

static void begin_error(int pressed)
{
    errors_count++;
    pressed_panel = pressed;
    correct_panel = seq[seq_pos];
    game_state = 3;
    phase = PH_ERROR;
    phase_timer = 54;
    ay_tone(0, 760, 13);                /* zumbido grave do erro */
    ay_noise(10, 10);
    if (pressed >= 0 && pressed != correct_panel)
        draw_panel(pressed, 1);
    draw_panel(correct_panel, 1);
    error_shown = 1;
    lit_panel = correct_panel;
    last_panel = correct_panel;
    draw_hud(0);
    draw_timeout_bar(1);
}

static void round_complete(void)
{
    score = seq_len;
    if (score > hi_score)
        hi_score = score;
    mirror_score();
    if (seq_len >= MAX_SEQ) {
        won = 1;
        game_state = 3;
        phase = PH_OVER;
        set_lit(-1, 1);
        game_over_overlay();
        return;
    }
    game_state = 1;
    phase = PH_CLEAR;
    phase_timer = 36;
    show_idx = -1;
    draw_hud(0);
    draw_timeout_bar(1);
}

static void press_panel(int p)
{
    last_panel = p;
    if (p != seq[seq_pos]) {
        begin_error(p);
        return;
    }
    seq_pos++;
    set_lit(p, 1);
    phase = PH_FLASH;
    phase_timer = 7;
    draw_hud(0);
}

static void play_game(void)
{
    int prev_input = 0xFFFF;
    unsigned int last_ticks = ticks;
    start_game();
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
        if (tone_timer > 0) {
            tone_timer -= dt;
            if (tone_timer <= 0 && phase == PH_INPUT)
                sound_off();
        }
        switch (phase) {
        case PH_PAUSE:
            phase_timer -= dt;
            if (phase_timer <= 0) {
                phase = PH_LIT;
                phase_timer = show_lit_frames;
                set_lit(seq[show_idx], 1);
            }
            break;
        case PH_LIT:
            phase_timer -= dt;
            if (phase_timer <= 0) {
                set_lit(-1, 1);
                show_idx++;
                if (show_idx >= seq_len) {
                    begin_input();
                } else {
                    phase = PH_GAP;
                    phase_timer = show_lit_frames / 2;
                    if (phase_timer < 3) phase_timer = 3;
                }
            }
            break;
        case PH_GAP:
            phase_timer -= dt;
            if (phase_timer <= 0) {
                phase = PH_LIT;
                phase_timer = show_lit_frames;
                set_lit(seq[show_idx], 1);
            }
            break;
        case PH_INPUT: {
            int p;
            timeout_frames -= dt;
            if (timeout_frames == 60 || timeout_frames == 30) {
                ay_tone(0, 120, 8);     /* aviso de tempo */
                tone_timer = 4;
            }
            draw_timeout_bar(0);
            if (timeout_frames <= 0) {
                begin_error(-1);
                break;
            }
            for (p = 0; p < 4; p++) {
                if (edge & (1 << p)) {
                    press_panel(p);
                    break;
                }
            }
            break;
        }
        case PH_FLASH:
            phase_timer -= dt;
            if (phase_timer <= 0) {
                set_lit(-1, 1);
                if (seq_pos >= seq_len) {
                    round_complete();
                } else {
                    phase = PH_INPUT;
                    timeout_frames = timeout_for(seq_len);
                    draw_timeout_bar(1);
                }
            }
            break;
        case PH_CLEAR: {
            int step = (36 - phase_timer) / 9;
            if (step > 3) step = 3;
            if (step != show_idx) {
                show_idx = step;
                set_lit(step, 1);       /* fanfarra 1-2-3-4 */
            }
            phase_timer -= dt;
            if (phase_timer <= 0) {
                seq_len++;
                round_no = seq_len;
                set_lit(-1, 1);
                draw_hud(0);
                start_round_show();
            }
            break;
        }
        case PH_ERROR:
            phase_timer -= dt;
            if (((phase_timer % 16) < 8) != error_shown) {
                error_shown = (phase_timer % 16) < 8;
                draw_panel(correct_panel, error_shown);
            }
            if (phase_timer <= 0) {
                sound_off();
                if (pressed_panel >= 0)
                    draw_panel(pressed_panel, 0);
                draw_panel(correct_panel, 0);
                lit_panel = -1;
                phase = PH_OVER;
                game_over_overlay();
            }
            break;
        case PH_OVER:
            if (edge & IN_START)
                return;
            break;
        }
        draw_hud(0);
    }
}

/* ---------------- titulo ---------------- */
static void draw_title(void)
{
    rect_fast(0, 0, 128, 192, COL_BLUE);
    draw_text_c(6, "SIMON", COL_RED, 4);
    draw_text_c(4, "SIMON", COL_YELLOW, 4);
    lit_panel = -1;
    draw_all_panels();
    draw_text_c(132, "REPITA A SEQUENCIA", COL_YELLOW, 1);
    draw_text_c(144, "Q P A M OU SETAS DO JOYSTICK", COL_GREEN, 1);
    draw_text_c(154, "ERROU OU DEMOROU: ACABOU", COL_GREEN, 1);
    if (hi_score > 0) {
        draw_text(38, 166, "RECORDE", COL_GREEN, 1);
        draw_num(70, 166, (unsigned int)hi_score, 2, COL_YELLOW);
    }
    draw_text_c(182, "MARCELO COELHO SILVA", COL_YELLOW, 1);
}

static void title_screen(void)
{
    int input, prev = 0xFFFF;
    int attract = 0, attract_timer = 0;
    game_state = 0;
    control_joystick_mode = 0;
    draw_title();
    for (;;) {
        frame_wait();
        frame_no++;
        /* le nos dois modos: fogo comeca joystick, M/espaco teclado */
        control_joystick_mode = 1;
        input = read_input();
        if ((input & IN_START) && !(prev & IN_START) &&
            input_fire_joy && !input_fire_key) {
            control_joystick_mode = 1;
            sound_off();
            return;
        }
        control_joystick_mode = 0;
        input = read_input();
        if ((input & IN_START) && !(prev & IN_START)) {
            control_joystick_mode = 0;
            sound_off();
            return;
        }
        prev = input;
        attract_timer++;
        if (attract_timer >= 18) {
            attract_timer = 0;
            set_lit(attract, 0);        /* vitrine sem som */
            attract = (attract + 1) & 3;
        }
        if ((frame_no & 15) == 0) {
            rect_fast(8, 174, 112, 7, COL_BLUE);
            if ((frame_no >> 4) & 1)
                draw_text_c(175, "M TECLADO - FOGO JOYSTICK",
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
    lit_panel = -1;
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
