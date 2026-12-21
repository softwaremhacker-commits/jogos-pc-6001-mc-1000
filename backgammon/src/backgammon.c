/*
 * BACKGAMMON MC-1000 - conversao homebrew para o CCE MC-1000
 * ----------------------------------------------------------------
 * EXIGE ROM B + expansao PL48 (48 KB de RAM): conjunto
 * "PC 6001 - PL48 + MC 1000", pedido de Marcelo Coelho Silva em
 * 2026-12-18. Nao roda no MC-1000 base de 16 KB nem so com a
 * ROM A. Codigo, dados e BSS ficam abaixo de 0x8000 (janela da
 * VRAM CG6); tamanhos exatos no README, conferidos no.map.
 *
 * Recriacao ORIGINAL, escrita do zero em C (z88dk, alvo +mc1000),
 * do jogo de gamao (backgammon) da versao de 32 KB do NEC
 * PC-6001: regras classicas do gamao - 24 casas, 15 pecas por
 * lado, dois dados (duplos jogam quatro vezes), bater peca
 * solta para a barra, reentrar pela casa do adversario, fechar
 * casas com 2+ pecas, retirar as pecas (bear off) so com todas
 * em casa, gamao/backgamao valendo 2x/3x, cubo de dobra e
 * partida ate 5 pontos contra a CPU. Nenhuma ROM foi baixada e
 * nenhum codigo, desenho ou som do original foi copiado:
 * tabuleiro, pecas, IA e sons sao originais, feitos para o
 * hardware do MC-1000.
 * Credito: Preparado por Marcelo Coelho Silva.
 *
 * Motor reaproveitado dos portes provados (Freeway/H.E.R.O./
 * Canyon Climber MC-1000, testados no MAME4droid do Marcelo):
 *  - Modo de jogo do MC-1000: fita principal -subtype=gaming
 *    (TLOAD, origem 0x0100, entrada 0x0200), pagina de variaveis
 *    0x0100-0x01FF reinicializada na partida, placar espelhado em
 *    MC_SCOREA/MC_SCOREB e IRQ da ROM NAO encadeada. A versao
 *    BASIC (LOAD+RUN) e so reserva e tambem exige PL48+ROM B.
 *  - MC6847 em CG6: 128x192, 4 cores, VRAM em 0x8000, porta
 *    0x80 = 0x98 (CSS=0: verde/amarelo/azul/vermelho). CG6 e o
 *    modo certo aqui (e nao o RG6/HGR 256x192 em 2 cores): o
 *    tabuleiro pede cor para separar de relance feltro verde,
 *    triangulos amarelos/azuis alternados, pecas amarelas do
 *    jogador e vermelhas da CPU. CSS=1 (buff/ciano/magenta/
 *    laranja) daria feltro ciano/magenta e tiraria o verde do
 *    feltro e o vermelho das pecas da CPU.
 *  - Desenho incremental: tabuleiro desenhado uma vez por
 *    transicao; durante a partida so as casas que mudam (origem,
 *    destino, barra, bandeja), os dados, o HUD e o cursor sao
 *    redesenhados. Nada de apagar a tela toda a cada quadro.
 *  - AY-3-8910 direto, reg7 reescrito a cada varredura da matriz.
 *  - Joystick 1 em paralelo a linha Y1 (sobe=I, desce=Q,
 *    esquerda=Y, direita=1, fogo=9). Quem comeca escolhe o modo:
 *    fogo = joystick (Q desce); M/espaco = teclado (Q sobe,
 *    A desce, O/P lados, M/espaco confirma). Sem isso Q geraria
 *    sobe+desce e cancelaria. Nao misturar no meio da partida.
 *  - IRQ propria de 368 Hz so contando ticks; temporizacao por
 *    quadros compensados.
 *
 * IA original: nos niveis normal/dificil a CPU enumera todas as
 * sequencias legais dos dois dados (nas duas ordens; duplos ate
 * 4 lances, com teto de nos) e avalia a posicao final por
 * contagem de pips, pecas na barra/fora, casas fechadas, prime,
 * pecas soltas expostas e casa interna. No facil joga lance a
 * lance com ruido. Regra de usar o maximo de dados (e o dado
 * maior quando so um cabe) vale para os dois lados.
 *
 * Controles: O/P ou joystick move o cursor; Q/A (ou cima/baixo)
 * troca de fileira; M/espaco ou fogo confirma (rolar, escolher
 * peca, confirmar destino); com a peca escolhida, O/P alterna
 * os destinos legais e A/baixo cancela. Antes de rolar, Q/cima
 * oferece dobra do cubo. No titulo, O/P escolhe a dificuldade.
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

/* fases da partida */
#define PH_TITLE    0
#define PH_ROLL     1   /* jogador: rolar (ou dobrar) */
#define PH_MOVE     2   /* jogador: mover pecas */
#define PH_CPU      3   /* CPU: dobrar? rolar e mover */
#define PH_OVER     4   /* fim do jogo/partida */
#define PH_CUBE     5   /* CPU ofereceu dobra: aceitar? */

#define SIDE_HUMAN  0
#define SIDE_CPU    1
#define SRC_BAR     24
#define DST_OFF     25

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

/* fonte 3x5 indexada por (caractere - 32), acesso direto */
struct glyph { unsigned char rows[5]; };
static const struct glyph font[] = {
    {{0,0,0,0,0}}, /*   */
    {{2,2,2,0,2}}, /* ! */
    {{0,0,0,0,0}}, /* " */
    {{0,0,0,0,0}}, /* # */
    {{0,0,0,0,0}}, /* $ */
    {{0,0,0,0,0}}, /* % */
    {{0,0,0,0,0}}, /* & */
    {{0,0,0,0,0}}, /* ' */
    {{1,2,2,2,1}}, /* ( */
    {{4,2,2,2,4}}, /* ) */
    {{0,0,0,0,0}}, /* simbolo */
    {{0,2,7,2,0}}, /* + */
    {{0,0,0,0,0}}, /* , */
    {{0,0,7,0,0}}, /* - */
    {{0,0,0,0,2}}, /*. */
    {{1,1,2,4,4}}, /* simbolo */
    {{7,5,5,5,7}}, /* 0 */
    {{2,6,2,2,7}}, /* 1 */
    {{7,1,7,4,7}}, /* 2 */
    {{7,1,3,1,7}}, /* 3 */
    {{5,5,7,1,1}}, /* 4 */
    {{7,4,7,1,7}}, /* 5 */
    {{7,4,7,5,7}}, /* 6 */
    {{7,1,2,2,2}}, /* 7 */
    {{7,5,7,5,7}}, /* 8 */
    {{7,5,7,1,7}}, /* 9 */
    {{0,2,0,2,0}}, /* : */
    {{0,0,0,0,0}}, /* ; */
    {{0,0,0,0,0}}, /* < */
    {{0,0,0,0,0}}, /* = */
    {{0,0,0,0,0}}, /* > */
    {{0,0,0,0,0}}, /* ? */
    {{0,0,0,0,0}}, /* @ */
    {{2,5,7,5,5}}, /* A */
    {{6,5,6,5,6}}, /* B */
    {{3,4,4,4,3}}, /* C */
    {{6,5,5,5,6}}, /* D */
    {{7,4,6,4,7}}, /* E */
    {{7,4,6,4,4}}, /* F */
    {{3,4,5,5,3}}, /* G */
    {{5,5,7,5,5}}, /* H */
    {{7,2,2,2,7}}, /* I */
    {{7,1,1,5,2}}, /* J */
    {{5,5,6,5,5}}, /* K */
    {{4,4,4,4,7}}, /* L */
    {{5,7,7,5,5}}, /* M */
    {{5,7,7,7,5}}, /* N */
    {{2,5,5,5,2}}, /* O */
    {{6,5,6,4,4}}, /* P */
    {{2,5,5,6,3}}, /* Q */
    {{6,5,6,5,5}}, /* R */
    {{3,4,2,1,6}}, /* S */
    {{7,2,2,2,2}}, /* T */
    {{5,5,5,5,7}}, /* U */
    {{5,5,5,5,2}}, /* V */
    {{5,5,5,7,5}}, /* W */
    {{5,5,2,5,5}}, /* X */
    {{5,5,2,2,2}}, /* Y */
    {{7,1,2,4,7}}, /* Z */
};

static void draw_text(int x, int y, const char *s, unsigned char c, int scale)
{
    int r;
    const struct glyph *g;
    for (; *s; s++) {
        if (*s < 32) {
            g = font;
        } else if (*s > 90) {
            g = font;
        } else {
            g = font + (*s - 32);
        }
        for (r = 0; r < 5; r++) {
            unsigned char bits = g->rows[r];
            if (bits == 7) {
                if (scale == 1)
                    rect_fast(x, y + r, 3, 1, c);
                else
                    rect_fast(x, y + r + r, 6, 2, c);
            } else if (bits != 0) {
                if (bits & 4) {
                    if (scale == 1)
                        rect_fast(x, y + r, 1, 1, c);
                    else
                        rect_fast(x, y + r + r, 2, 2, c);
                }
                if (bits & 2) {
                    if (scale == 1)
                        rect_fast(x + 1, y + r, 1, 1, c);
                    else
                        rect_fast(x + 2, y + r + r, 2, 2, c);
                }
                if (bits & 1) {
                    if (scale == 1)
                        rect_fast(x + 2, y + r, 1, 1, c);
                    else
                        rect_fast(x + 4, y + r + r, 2, 2, c);
                }
            }
        }
        x += scale == 1 ? 4 : 8;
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

static void wait_frames(int n)
{
    int i;
    for (i = 0; i < n; i++)
        frame_wait();
}

/* ---------------- som (AY-3-8910) ----------------
 * Canal A: efeitos. Ruido no canal C: bater peca/dados.
 * Mixer 0x5C: IOA saida (bit6=1), IOB entrada (bit7=0), tom A
 * ligado, tons B/C desligados, ruido so no C. A varredura da
 * matriz reescreve este mesmo valor no reg7. */
static int sfx_frames;
static int sfx_kind; /*1 dados 2 mover 3 bater 4 retirar 5 vitoria
                        6 derrota 7 escolher 8 erro 9 cubo*/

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
    if (kind == 1) sfx_frames = 24;
    else if (kind == 2) sfx_frames = 8;
    else if (kind == 3) sfx_frames = 18;
    else if (kind == 4) sfx_frames = 16;
    else if (kind == 5) sfx_frames = 75;
    else if (kind == 6) sfx_frames = 60;
    else if (kind == 7) sfx_frames = 6;
    else if (kind == 8) sfx_frames = 14;
    else sfx_frames = 30;
}

static void sfx_tick(void)
{
    if (sfx_frames <= 0)
        return;
    sfx_frames--;
    if (sfx_frames <= 0) {
        ay_tone(0, 0, 0);
        ay_noise(16, 0);
    } else if (sfx_kind == 1) {
        ay_noise(3 + (sfx_frames & 7), 9);              /* dados */
        ay_tone(0, 300 + (sfx_frames & 3) * 90, 7);
    } else if (sfx_kind == 2) {
        ay_tone(0, 220, 10);                            /* mover */
    } else if (sfx_kind == 3) {
        ay_tone(0, 140 + (18 - sfx_frames) * 22, 12);   /* bater */
        ay_noise(5, 10);
    } else if (sfx_kind == 4) {
        ay_tone(0, 255 - ((16 - sfx_frames) / 4) * 45, 11);
    } else if (sfx_kind == 5) {
        ay_tone(0, 255 - ((75 - sfx_frames) / 15) * 38, 11);
    } else if (sfx_kind == 6) {
        ay_tone(0, 160 + ((60 - sfx_frames) / 15) * 55, 11);
    } else if (sfx_kind == 7) {
        ay_tone(0, 180, 9);                             /* escolher */
    } else if (sfx_kind == 8) {
        ay_tone(0, 700, 10);                            /* erro */
    } else {
        ay_tone(0, 191 - ((30 - sfx_frames) / 8) * 30, 11);
    }
}

/* espera n quadros mantendo som e varredura da matriz */
static void pause_frames(int n)
{
    int i;
    for (i = 0; i < n; i++) {
        (void)read_input();
        sfx_tick();
        frame_wait();
    }
}

static int rng_state;
static int rnd(int n)
{
    rng_state = rng_state * 25173 + 13849;
    return ((rng_state >> 8) & 0x7FFF) % n;
}

/* ---------------- estado exposto (smoke test le pelo.map) -------
 * board[p]: >0 pecas do jogador, <0 pecas da CPU (modulo).
 * Casas 0-5 casa do jogador (move diminuindo, retira alem de 0);
 * casas 18-23 casa da CPU (move aumentando, retira alem de 23). */
int board[24];
int bar_h, bar_c;               /* pecas na barra */
int off_h, off_c;               /* pecas retiradas */
int dice1, dice2;               /* dados rolados */
int rem[4];                     /* dados ainda por usar */
int nrem;                       /* quantos dados restam */
int phase;                      /* PH_* */
int turn_side;                  /* SIDE_* de quem joga */
int cursor;                     /* 0-23 casa, 24 barra, 25 bandeja */
int selected;                   /* casa escolhida ou -1 */
int score_h, score_c;           /* pontos da partida (ate 5) */
int cube;                       /* valor do cubo: 1,2,4,... */
int cube_owner;                 /* -1 centro, 0 jogador, 1 CPU */
int difficulty;                 /* 0 facil, 1 normal, 2 dificil */
int winner;                     /* -1 ninguem, 0 jogador, 1 CPU */
int win_points;                 /* pontos do ultimo jogo */
int moves_made;                 /* lances do jogador (total) */
int cpu_moves_made;             /* lances da CPU (total) */
int hits_count;                 /* pecas batidas pelo jogador */
int cpu_hits_count;             /* pecas batidas pela CPU */
int passes_count;               /* vezes sem lance possivel */
int games_played;               /* jogos concluidos */
int doubles_count;              /* duplos rolados */
int pip_h, pip_c;               /* contagem de pips atual */
int force_dice1, force_dice2;   /* gancho do smoke test (0=normal) */

static int frame_no;
static int dest_list[8];        /* destinos legais da peca escolhida */
static int dest_die[8];         /* dado usado em cada destino */
static int ndest;
static int dest_idx;
static char msg_buf[34];

static int own_count(int side, int p)
{
    if (side == SIDE_HUMAN)
        return board[p] > 0 ? board[p] : 0;
    return board[p] < 0 ? -board[p] : 0;
}

static int opp_count(int side, int p)
{
    return own_count(side == SIDE_HUMAN ? SIDE_CPU : SIDE_HUMAN, p);
}

static int bar_of(int side)
{
    return side == SIDE_HUMAN ? bar_h : bar_c;
}

static int all_home(int side)
{
    int p;
    if (bar_of(side) > 0)
        return 0;
    if (side == SIDE_HUMAN) {
        for (p = 6; p < 24; p++)
            if (board[p] > 0)
                return 0;
    } else {
        for (p = 0; p < 18; p++)
            if (board[p] < 0)
                return 0;
    }
    return 1;
}

/* Lance (side, src, die) e legal? src=SRC_BAR reentra da barra.
 * Se for, *dst recebe a casa destino ou DST_OFF (retirar).
 * Retorna 1 legal, 0 ilegal. Nao altera o tabuleiro. */
static int legal_move(int side, int src, int die, int *dst)
{
    int d;
    if (die < 1) {
        if (die > 6)
            return 0;
        return 0;
    }
    if (die > 6)
        return 0;
    if (bar_of(side) > 0) {
        if (src != SRC_BAR)
            return 0;
        d = side == SIDE_HUMAN ? 24 - die : die - 1;
        if (opp_count(side, d) >= 2)
            return 0;
        *dst = d;
        return 1;
    }
    if (src < 0) {
        return 0;
    }
    if (src > 23)
        return 0;
    if (own_count(side, src) == 0)
        return 0;
    d = side == SIDE_HUMAN ? src - die : src + die;
    if (side == SIDE_HUMAN) {
        if (d < 0) {
            /* retirar: todas em casa; exato ou dado maior sem
             * peca em casa mais alta da casa interna */
            int p;
            if (!all_home(side))
                return 0;
            if (d < -1) {
                for (p = src + 1; p < 6; p++)
                    if (board[p] > 0)
                        return 0;
            }
            *dst = DST_OFF;
            return 1;
        }
    } else {
        if (d > 23) {
            int p;
            if (!all_home(side))
                return 0;
            if (d > 24) {
                for (p = 18; p < src; p++)
                    if (board[p] < 0)
                        return 0;
            }
            *dst = DST_OFF;
            return 1;
        }
    }
    if (opp_count(side, d) >= 2)
        return 0;
    *dst = d;
    return 1;
}

/* aplica o lance; retorna 1 se bateu peca solta (foi p/ barra) */
static int apply_move(int side, int src, int dst)
{
    int hit = 0;
    if (src == SRC_BAR) {
        if (side == SIDE_HUMAN) bar_h--; else bar_c--;
    } else if (side == SIDE_HUMAN) {
        board[src]--;
    } else {
        board[src]++;
    }
    if (dst == DST_OFF) {
        if (side == SIDE_HUMAN) off_h++; else off_c++;
        return 0;
    }
    if (opp_count(side, dst) == 1) {
        hit = 1;
        board[dst] = 0;
        if (side == SIDE_HUMAN) bar_c++; else bar_h++;
    }
    if (side == SIDE_HUMAN) board[dst]++; else board[dst]--;
    return hit;
}

static void undo_move(int side, int src, int dst, int hit)
{
    if (dst == DST_OFF) {
        if (side == SIDE_HUMAN) off_h--; else off_c--;
    } else {
        if (side == SIDE_HUMAN) board[dst]--; else board[dst]++;
        if (hit) {
            if (side == SIDE_HUMAN) {
                board[dst] = -1;
                bar_c--;
            } else {
                board[dst] = 1;
                bar_h--;
            }
        }
    }
    if (src == SRC_BAR) {
        if (side == SIDE_HUMAN) bar_h++; else bar_c++;
    } else if (side == SIDE_HUMAN) {
        board[src]++;
    } else {
        board[src]--;
    }
}

/* gera lances legais de um dado: srcs[]/dsts[], retorna a conta */
static int gen_moves(int side, int die, int *srcs, int *dsts)
{
    int n = 0, src, dst;
    if (bar_of(side) > 0) {
        if (legal_move(side, SRC_BAR, die, &dst)) {
            srcs[0] = SRC_BAR;
            dsts[0] = dst;
            return 1;
        }
        return 0;
    }
    for (src = 0; src < 24; src++) {
        if (own_count(side, src) == 0)
            continue;
        if (legal_move(side, src, die, &dst)) {
            srcs[n] = src;
            dsts[n] = dst;
            n++;
        }
    }
    return n;
}

static int any_legal(int side, int die)
{
    int srcs[24], dsts[24];
    return gen_moves(side, die, srcs, dsts) > 0;
}

/* maximo de dados (da lista dice[0..n-1], nesta ordem ou em
 * qualquer ordem) que o lado consegue usar de fato */
static int max_usable_rec(int side, int *dice, int n, int idx)
{
    int srcs[24], dsts[24], nm, i, best, sub, hit;
    if (idx >= n)
        return 0;
    nm = gen_moves(side, dice[idx], srcs, dsts);
    if (nm == 0)
        return max_usable_rec(side, dice, n, idx + 1) > 0 ? 1 : 0;
    best = 1;
    for (i = 0; i < nm; i++) {
        hit = apply_move(side, srcs[i], dsts[i]);
        sub = 1 + max_usable_rec(side, dice, n, idx + 1);
        undo_move(side, srcs[i], dsts[i], hit);
        if (sub > best)
            best = sub;
        if (best >= n - idx)
            break;
    }
    return best;
}

static int max_usable(int side, int *dice, int n)
{
    int swapped[4], i, a, b;
    if (n <= 0)
        return 0;
    a = max_usable_rec(side, dice, n, 0);
    if (n == 2) {
        if (dice[0] != dice[1]) {
            swapped[0] = dice[1];
            swapped[1] = dice[0];
            b = max_usable_rec(side, swapped, n, 0);
            if (b > a)
                a = b;
        }
    }
    (void)i;
    return a;
}

static void compute_pips(void)
{
    int p;
    pip_h = bar_h * 25;
    pip_c = bar_c * 25;
    for (p = 0; p < 24; p++) {
        int n = board[p];
        if (n > 0) {
            while (n > 0) {
                pip_h += p + 1;
                n--;
            }
        } else if (n < 0) {
            while (n < 0) {
                pip_c += 24 - p;
                n++;
            }
        }
    }
}

/* avaliacao da posicao do ponto de vista da CPU (maior=melhor) */
static int evaluate(void)
{
    int p, score, made_c, made_h, run_c, run_h, best_c, best_h;
    int max_human_pt = -1, min_cpu_pt = 24;
    compute_pips();
    for (p = 0; p < 24; p++) {
        if (board[p] > 0)
            max_human_pt = p;
        if (board[p] < 0) {
            if (p < min_cpu_pt)
                min_cpu_pt = p;
        }
    }
    score = (pip_h - pip_c) * 4;
    score += off_c * 28 - off_h * 28;
    score += bar_h * 55 - bar_c * 55;
    made_c = made_h = run_c = run_h = best_c = best_h = 0;
    for (p = 0; p < 24; p++) {
        if (board[p] <= -2) {
            made_c++;
            run_c++;
            if (run_c > best_c) best_c = run_c;
            if (p >= 18) score += 14;        /* casa interna CPU */
            else score += 7;
        } else {
            run_c = 0;
        }
        if (board[p] >= 2) {
            made_h++;
            run_h++;
            if (run_h > best_h) best_h = run_h;
            if (p < 6) score -= 14;
            else score -= 7;
        } else {
            run_h = 0;
        }
        if (board[p] == -1) {
            /* peca solta da CPU exposta (jogador ainda atras) */
            if (p < max_human_pt) {
                score -= difficulty == 2 ? 16 : 11;
            } else if (bar_h > 0) {
                score -= difficulty == 2 ? 16 : 11;
            } else {
                score -= 2;
            }
        }
        if (board[p] == 1) {
            if (p > min_cpu_pt)
                score += 6;
            else if (bar_c > 0)
                score += 6;
        }
        /* pilha alta demais desperdiça peca */
        if (board[p] < -5)
            score -= (-board[p] - 5) * 3;
        if (board[p] > 5)
            score += (board[p] - 5) * 3;
    }
    score += best_c * best_c * 4 - best_h * best_h * 4;  /* prime */
    score += made_c * 3 - made_h * 3;
    if (off_c >= 15)
        score += 10000;
    if (off_h >= 15)
        score -= 10000;
    return score;
}

/* busca da melhor sequencia da CPU */
static int best_seq_src[4], best_seq_dst[4], best_seq_len;
static int cur_seq_src[4], cur_seq_dst[4];
static int best_seq_used, best_seq_eval, search_nodes;
static int cur_first_die, best_first_die;

static void search_rec(int *dice, int n, int idx, int used)
{
    int srcs[24], dsts[24], nm, i, hit, ev;
    search_nodes++;
    if (idx >= n) {
        ev = evaluate();
        if (difficulty == 1)
            ev += rnd(9) - 4;               /* variacao no normal */
        if (used > best_seq_used) {
            best_seq_used = used;
            best_seq_eval = ev;
            best_first_die = cur_first_die;
            best_seq_len = used;
            for (i = 0; i < used; i++) {
                best_seq_src[i] = cur_seq_src[i];
                best_seq_dst[i] = cur_seq_dst[i];
            }
        } else if (used == best_seq_used) {
            int take = 0;
            if (ev > best_seq_eval)
                take = 1;
            /* so um dado cabe: tem de ser o maior */
            if (used == 1) {
                if (cur_first_die > best_first_die)
                    take = 1;
                else if (cur_first_die < best_first_die)
                    take = 0;
            }
            if (take) {
                best_seq_eval = ev;
                best_first_die = cur_first_die;
                best_seq_len = used;
                for (i = 0; i < used; i++) {
                    best_seq_src[i] = cur_seq_src[i];
                    best_seq_dst[i] = cur_seq_dst[i];
                }
            }
        }
        return;
    }
    nm = gen_moves(SIDE_CPU, dice[idx], srcs, dsts);
    if (nm == 0) {
        /* dado nao cabe: encerra a sequencia aqui (a outra ordem
         * e tentada fora; usar o maximo e forcado por used) */
        search_rec(dice, idx, idx, used);
        return;
    }
    if (search_nodes > 12000) {
        search_rec(dice, idx, idx, used);
        return;
    }
    for (i = 0; i < nm; i++) {
        hit = apply_move(SIDE_CPU, srcs[i], dsts[i]);
        cur_seq_src[used] = srcs[i];
        cur_seq_dst[used] = dsts[i];
        search_rec(dice, n, idx + 1, used + 1);
        undo_move(SIDE_CPU, srcs[i], dsts[i], hit);
    }
}

/* escolhe a sequencia da CPU para os dados rem[0..nrem-1];
 * preenche best_seq_* e retorna quantos lances usa */
static int cpu_choose(void)
{
    int order[4], i;
    best_seq_used = -1;
    best_seq_eval = -30000;
    best_seq_len = 0;
    search_nodes = 0;
    if (difficulty == 0) {
        /* facil: lance a lance, melhor avaliacao imediata + ruido */
        int used = 0;
        for (i = 0; i < nrem; i++) {
            int srcs[24], dsts[24], nm, j, hit, ev, bj;
            nm = gen_moves(SIDE_CPU, rem[i], srcs, dsts);
            if (nm == 0)
                break;
            bj = 0;
            best_seq_eval = -30000;
            for (j = 0; j < nm; j++) {
                hit = apply_move(SIDE_CPU, srcs[j], dsts[j]);
                ev = evaluate() + rnd(70);
                undo_move(SIDE_CPU, srcs[j], dsts[j], hit);
                if (ev > best_seq_eval) {
                    best_seq_eval = ev;
                    bj = j;
                }
            }
            cur_seq_src[used] =
                apply_move(SIDE_CPU, srcs[bj], dsts[bj]);
            best_seq_src[used] = srcs[bj];
            best_seq_dst[used] = dsts[bj];
            used++;
        }
        /* desfaz para o chamador aplicar com animacao */
        for (i = used - 1; i >= 0; i--) {
            /* hit desconhecido: recomputa pelo estado? guardado
             * abaixo em cur_seq_src como flag */
            undo_move(SIDE_CPU, best_seq_src[i], best_seq_dst[i],
                      cur_seq_src[i]);
        }
        best_seq_len = used;
        best_seq_used = used;
        return used;
    }
    for (i = 0; i < nrem; i++)
        order[i] = rem[i];
    cur_first_die = nrem > 0 ? order[0] : 0;
    best_first_die = 0;
    search_rec(order, nrem, 0, 0);
    if (nrem == 2) {
        if (rem[0] != rem[1]) {
            order[0] = rem[1];
            order[1] = rem[0];
            cur_first_die = order[0];
            search_rec(order, nrem, 0, 0);
        }
    }
    return best_seq_len;
}

/* ---------------- desenho (CG6, incremental) ----------------
 * Colunas visuais 0-5 (esquerda), barra, 6-11 (direita),
 * bandeja de retiradas a direita. Fileira de cima: casas
 * 12-17 | 18-23. Fileira de baixo: 11-6 | 5-0. */
#define BOARD_Y0 16
#define TRI_H    60
#define TOP_Y    18
#define BOT_Y    118          /* topo da fileira de baixo */
#define BOT_BASE 178

static int col_x(int col)
{
    int x = 6 + col * 8;
    if (col >= 6)
        x += 8;               /* barra */
    return x;
}

static int point_col(int p)
{
    if (p >= 18) return p - 12;         /* 18-23 -> 6-11 */
    if (p >= 12) return p - 12;         /* 12-17 -> 0-5 */
    if (p >= 6) return 11 - p;          /* 11-6 -> 0-5 */
    return 11 - p;                      /* 5-0 -> 6-11 */
}

static int point_top(int p)
{
    return p >= 12 ? 1 : 0;
}

static void draw_checker(int x, int y, int side)
{
    static const unsigned char wid[7] = {3, 5, 7, 7, 7, 5, 3};
    static const unsigned char off[7] = {2, 1, 0, 0, 0, 1, 2};
    unsigned char edge = side == SIDE_HUMAN ? COL_BLUE : COL_YELLOW;
    unsigned char fill = side == SIDE_HUMAN ? COL_YELLOW : COL_RED;
    int r;
    for (r = 0; r < 7; r++)
        rect_fast(x + off[r], y + r, wid[r], 1, edge);
    for (r = 1; r < 6; r++)
        rect_fast(x + off[r] + 1, y + r, wid[r] - 2, 1, fill);
    plot(x + 3, y + 3, edge);
}

/* redesenha uma casa (triangulo + pecas), sem cursor */
static void draw_point(int p)
{
    int col = point_col(p);
    int x = col_x(col);
    int top = point_top(p);
    int y0 = top ? TOP_Y : BOT_Y;
    unsigned char tri = (p & 1) ? COL_BLUE : COL_YELLOW;
    int n, side, i, step;
    rect_fast(x, y0, 8, TRI_H, COL_GREEN);
    /* triangulo em 7 segmentos decrescentes (rapido, sem divisao) */
    for (i = 0; i < 7; i++) {
        int w = 7 - i;
        int h = i < 6 ? 9 : 6;
        int yy = top ? y0 + i * 9 : y0 + TRI_H - (i * 9 + h);
        rect_fast(x + i / 2, yy, w, h, tri);
    }
    n = board[p] > 0 ? board[p] : -board[p];
    side = board[p] > 0 ? SIDE_HUMAN : SIDE_CPU;
    if (n == 0)
        return;
    step = 7;
    if (n > 5)
        step = 52 / n;
    for (i = 0; i < n; i++) {
        int cy = top ? y0 + 1 + i * step
                     : BOT_BASE - 7 - i * step;
        draw_checker(x, cy, side);
    }
    if (n > 5) {
        int ny = top ? y0 + TRI_H - 7 : y0 + 1;
        rect_fast(x + 1, ny, 7, 7, COL_BLUE);
        draw_num(x + 3, ny + 1, (unsigned int)n, 1, COL_YELLOW);
    }
}

static void draw_bar(void)
{
    int i;
    rect_fast(54, BOARD_Y0, 8, BOT_BASE - BOARD_Y0, COL_BLUE);
    rect_fast(57, BOARD_Y0, 2, BOT_BASE - BOARD_Y0, COL_YELLOW);
    for (i = 0; i < bar_c; i++)
        draw_checker(54, TOP_Y + 2 + i * 7, SIDE_CPU);
    for (i = 0; i < bar_h; i++)
        draw_checker(54, BOT_BASE - 9 - i * 7, SIDE_HUMAN);
}

static void draw_tray(void)
{
    int i;
    rect_fast(112, BOARD_Y0, 14, BOT_BASE - BOARD_Y0, COL_BLUE);
    rect_fast(112, 94, 14, 2, COL_YELLOW);
    for (i = 0; i < off_c; i++)
        rect_fast(114, TOP_Y + 2 + i * 5, 10, 4, COL_RED);
    for (i = 0; i < off_h; i++)
        rect_fast(114, BOT_BASE - 6 - i * 5, 10, 4, COL_YELLOW);
    draw_num(116, 86, (unsigned int)off_c, 2, COL_YELLOW);
    draw_num(116, 100, (unsigned int)off_h, 2, COL_YELLOW);
}

static void draw_die(int x, int y, int value, unsigned char bg)
{
    static const unsigned char pipx[7][6] = {
        {0,0,0,0,0,0}, {4,0,0,0,0,0}, {1,7,0,0,0,0},
        {1,4,7,0,0,0}, {1,7,1,7,0,0}, {1,7,4,1,7,0},
        {1,7,1,7,1,7}
    };
    static const unsigned char pipy[7][6] = {
        {0,0,0,0,0,0}, {4,0,0,0,0,0}, {1,7,0,0,0,0},
        {1,4,7,0,0,0}, {1,1,7,7,0,0}, {1,1,4,7,7,0},
        {1,1,4,4,7,7}
    };
    int i;
    rect_fast(x, y, 11, 11, bg);
    rect_fast(x, y, 11, 1, COL_BLUE);
    rect_fast(x, y + 10, 11, 1, COL_BLUE);
    rect_fast(x, y, 1, 11, COL_BLUE);
    rect_fast(x + 10, y, 1, 11, COL_BLUE);
    if (value < 1) {
        if (value > 6)
            return;
        return;
    }
    if (value > 6)
        return;
    for (i = 0; i < value; i++)
        rect_fast(x + pipx[value][i], y + pipy[value][i], 2, 2,
                  COL_BLUE);
}

static void draw_dice(void)
{
    unsigned char bg = turn_side == SIDE_HUMAN ? COL_YELLOW : COL_RED;
    rect_fast(38, 84, 44, 24, COL_GREEN);
    if (dice1 > 0) {
        draw_die(42, 90, dice1, bg);
        draw_die(66, 90, dice2, bg);
        if (nrem > 2)
            draw_text(56, 86, "X4", COL_YELLOW, 1);
        else if (nrem == 1)
            draw_text(56, 86, "1", COL_YELLOW, 1);
    }
    /* cubo no meio da barra */
    rect_fast(53, 90, 10, 12, COL_YELLOW);
    draw_num(55, 93, (unsigned int)cube, cube >= 10 ? 2 : 1,
             COL_BLUE);
    if (cube_owner == SIDE_HUMAN)
        plot(57, 104, COL_YELLOW);
    else if (cube_owner == SIDE_CPU)
        plot(57, 87, COL_RED);
}

static void draw_hud_values(void)
{
    rect_fast(20, 2, 12, 5, COL_BLUE);
    draw_num(20, 2, (unsigned int)score_h, 2, COL_YELLOW);
    rect_fast(50, 2, 12, 5, COL_BLUE);
    draw_num(50, 2, (unsigned int)score_c, 2, COL_RED);
    rect_fast(84, 2, 12, 5, COL_BLUE);
    draw_num(84, 2, (unsigned int)cube, 2, COL_YELLOW);
    compute_pips();
    rect_fast(20, 9, 12, 5, COL_BLUE);
    draw_num(20, 9, (unsigned int)pip_h, 3, COL_YELLOW);
    rect_fast(50, 9, 12, 5, COL_BLUE);
    draw_num(50, 9, (unsigned int)pip_c, 3, COL_RED);
}

static void draw_hud(void)
{
    rect_fast(0, 0, 128, 15, COL_BLUE);
    draw_text(2, 2, "VOCE", COL_YELLOW, 1);
    draw_text(36, 2, "CPU", COL_RED, 1);
    draw_text(66, 2, "CUBO", COL_YELLOW, 1);
    draw_text(98, 2, "ATE 5", COL_GREEN, 1);
    draw_text(2, 9, "PIPS", COL_GREEN, 1);
    draw_text(66, 9, difficulty == 0 ? "FACIL" :
              difficulty == 1 ? "NORMAL" : "DIFICIL",
              COL_GREEN, 1);
    draw_hud_values();
}

static void draw_msg(const char *s)
{
    int i;
    for (i = 0; s[i]; i++)
        if (i < 33)
            msg_buf[i] = s[i];
    msg_buf[i < 33 ? i : 33] = 0;
    rect_fast(0, 180, 128, 12, COL_BLUE);
    draw_text_c(183, msg_buf, COL_YELLOW, 1);
}

static void draw_board_all(void)
{
    int p;
    rect_fast(0, BOARD_Y0, 128, BOT_BASE - BOARD_Y0, COL_GREEN);
    rect_fast(0, BOARD_Y0, 128, 2, COL_BLUE);
    rect_fast(0, BOT_BASE - 2, 112, 2, COL_BLUE);
    for (p = 0; p < 24; p++)
        draw_point(p);
    draw_bar();
    draw_tray();
    draw_dice();
    draw_hud();
}

/* cursor: cantos piscando ao redor da casa/barra/bandeja */
static void draw_cursor(int pos, unsigned char c)
{
    int x, y, w, h;
    if (pos == SRC_BAR) {
        x = 53; y = BOT_Y; w = 10; h = TRI_H;
    } else if (pos == DST_OFF) {
        x = 111; y = BOT_Y; w = 16; h = TRI_H;
    } else {
        x = col_x(point_col(pos)) - 1;
        y = point_top(pos) ? TOP_Y - 1 : BOT_Y - 1;
        w = 10; h = TRI_H + 2;
    }
    rect_fast(x, y, 4, 2, c);
    rect_fast(x + w - 4, y, 4, 2, c);
    rect_fast(x, y + h - 2, 4, 2, c);
    rect_fast(x + w - 4, y + h - 2, 4, 2, c);
    rect_fast(x, y, 2, 6, c);
    rect_fast(x + w - 2, y, 2, 6, c);
    rect_fast(x, y + h - 6, 2, 6, c);
    rect_fast(x + w - 2, y + h - 6, 2, 6, c);
}

static void erase_cursor(int pos)
{
    if (pos == SRC_BAR) {
        draw_bar();
    } else if (pos == DST_OFF) {
        draw_tray();
    } else if (pos >= 0) {
        if (pos < 24)
            draw_point(pos);
    }
    draw_dice();
}

/* marcador de destino legal (losango na ponta do triangulo) */
static void draw_dest_marker(int dst)
{
    int x, y;
    if (dst == DST_OFF) {
        rect_fast(116, 130, 6, 6, COL_RED);
        rect_fast(118, 128, 2, 10, COL_RED);
        return;
    }
    x = col_x(point_col(dst)) + 2;
    y = point_top(dst) ? TOP_Y + TRI_H - 6 : BOT_Y + 2;
    rect_fast(x, y, 4, 4, COL_RED);
    plot(x + 1, y - 1, COL_RED);
    plot(x + 2, y - 1, COL_RED);
    plot(x + 1, y + 4, COL_RED);
    plot(x + 2, y + 4, COL_RED);
}

static void redraw_after_move(int src, int dst)
{
    if (src == SRC_BAR)
        draw_bar();
    else
        draw_point(src);
    if (dst == DST_OFF)
        draw_tray();
    else
        draw_point(dst);
    draw_bar();                 /* peca batida pode ter ido p/ barra */
    draw_dice();
    draw_hud_values();
}

/* ---------------- fluxo da partida ---------------- */
static int prev_input;

static void mirror_score(void)
{
    *(volatile unsigned char *)0x0123 = (unsigned char)score_h;
    *(volatile unsigned char *)0x0124 = (unsigned char)score_c;
}

static void msg_num(const char *pre, int value, const char *post)
{
    char buf[48];
    char num[6];
    int i = 0, j;
    if (value == 0)
        num[i++] = '0';
    else {
        char rev[6];
        int r = 0;
        while (value > 0) {
            rev[r++] = (char)('0' + value % 10);
            value /= 10;
        }
        while (r > 0)
            num[i++] = rev[--r];
    }
    num[i] = 0;
    buf[0] = 0;
    strcat(buf, pre);
    strcat(buf, num);
    strcat(buf, post);
    for (j = 0; buf[j]; j++)
        if (j >= 33)
            buf[j] = 0;
    draw_msg(buf);
}

static void setup_game(void)
{
    int p;
    for (p = 0; p < 24; p++)
        board[p] = 0;
    board[23] = 2;  board[12] = 5;  board[7] = 3;  board[5] = 5;
    board[0] = -2;  board[11] = -5; board[16] = -3; board[18] = -5;
    bar_h = bar_c = off_h = off_c = 0;
    dice1 = dice2 = 0;
    nrem = 0;
    cube = 1;
    cube_owner = -1;
    winner = -1;
    win_points = 0;
    selected = -1;
    ndest = 0;
    cursor = 5;
    compute_pips();
    if (games_played & 1) {
        turn_side = SIDE_CPU;
        phase = PH_CPU;
    } else {
        turn_side = SIDE_HUMAN;
        phase = PH_ROLL;
    }
    draw_board_all();
    draw_msg(turn_side == SIDE_HUMAN ?
             "SUA VEZ: FOGO ROLA, CIMA DOBRA" : "CPU COMECA O JOGO");
    mirror_score();
}

static void finish_game(int side, int mult, const char *how)
{
    winner = side;
    win_points = cube * mult;
    if (side == SIDE_HUMAN)
        score_h += win_points;
    else
        score_c += win_points;
    games_played++;
    phase = PH_OVER;
    selected = -1;
    draw_board_all();
    msg_num(how, win_points, " PTS FOGO");
    sfx_start(side == SIDE_HUMAN ? 5 : 6);
    mirror_score();
}

static void check_win(int side)
{
    int loser_off, p, back = 0;
    if (side == SIDE_HUMAN) {
        if (off_h < 15)
            return;
        loser_off = off_c;
        if (bar_c > 0)
            back = 1;
        for (p = 0; p < 6; p++)
            if (board[p] < 0)
                back = 1;
    } else {
        if (off_c < 15)
            return;
        loser_off = off_h;
        if (bar_h > 0)
            back = 1;
        for (p = 18; p < 24; p++)
            if (board[p] > 0)
                back = 1;
    }
    if (loser_off > 0)
        finish_game(side, 1, side == SIDE_HUMAN ?
                    "VOCE VENCEU! +" : "CPU VENCEU! +");
    else if (back)
        finish_game(side, 3, side == SIDE_HUMAN ?
                    "BACKGAMAO! VOCE +" : "BACKGAMAO! CPU +");
    else
        finish_game(side, 2, side == SIDE_HUMAN ?
                    "GAMAO! VOCE +" : "GAMAO! CPU +");
}

static void roll_dice(int side)
{
    int i;
    turn_side = side;
    sfx_start(1);
    for (i = 0; i < 6; i++) {
        dice1 = 1 + rnd(6);
        dice2 = 1 + rnd(6);
        nrem = 2;
        draw_dice();
        pause_frames(1);
    }
    if (force_dice1 >= 1) {
        if (force_dice1 <= 6)
            dice1 = force_dice1;
    }
    if (force_dice2 >= 1) {
        if (force_dice2 <= 6)
            dice2 = force_dice2;
    }
    if (dice1 == dice2) {
        rem[0] = rem[1] = rem[2] = rem[3] = dice1;
        nrem = 4;
        doubles_count++;
    } else {
        rem[0] = dice1;
        rem[1] = dice2;
        nrem = 2;
    }
    draw_dice();
    draw_hud_values();
}

/* lance candidato do jogador respeita usar o maximo de dados
 * (e o dado maior quando so um cabe)? */
static int candidate_ok(int src, int dst, int die)
{
    int max_before, max_after, rem2[4], n2, i, removed, hit;
    max_before = max_usable(SIDE_HUMAN, rem, nrem);
    if (max_before == 0)
        return 0;
    if (max_before == 1) {
        if (nrem == 2) {
            if (rem[0] != rem[1]) {
                int higher = rem[0] > rem[1] ? rem[0] : rem[1];
                if (die != higher) {
                    if (any_legal(SIDE_HUMAN, higher))
                        return 0;
                }
            }
        }
    }
    hit = 0;
    if (dst != DST_OFF) {
        if (board[dst] == -1)
            hit = 1;
    }
    apply_move(SIDE_HUMAN, src, dst);
    n2 = 0;
    removed = 0;
    for (i = 0; i < nrem; i++) {
        if (!removed) {
            if (rem[i] == die) {
                removed = 1;
                continue;
            }
        }
        rem2[n2++] = rem[i];
    }
    max_after = max_usable(SIDE_HUMAN, rem2, n2);
    undo_move(SIDE_HUMAN, src, dst, hit);
    return 1 + max_after >= max_before ? 1 : 0;
}

/* destinos legais da peca em src (com o dado de cada um) */
static int compute_dests(int src)
{
    int i, j, die, dst, seen;
    ndest = 0;
    if (src == DST_OFF)
        return 0;
    for (i = 0; i < nrem; i++) {
        die = rem[i];
        seen = 0;
        for (j = 0; j < i; j++)
            if (rem[j] == die)
                seen = 1;
        if (seen)
            continue;
        if (!legal_move(SIDE_HUMAN, src, die, &dst))
            continue;
        if (!candidate_ok(src, dst, die))
            continue;
        dest_list[ndest] = dst;
        dest_die[ndest] = die;
        ndest++;
    }
    return ndest;
}

static int human_has_move(void)
{
    return max_usable(SIDE_HUMAN, rem, nrem) > 0;
}

static void remove_die(int die)
{
    int i, j;
    for (i = 0; i < nrem; i++) {
        if (rem[i] == die) {
            for (j = i; j < nrem - 1; j++)
                rem[j] = rem[j + 1];
            nrem--;
            return;
        }
    }
}

static void pass_turn(const char *who)
{
    passes_count++;
    draw_msg(who);
    sfx_start(8);
    pause_frames(35);
}

/* oferta de dobra do jogador (antes de rolar) */
static void human_offer_cube(void)
{
    if (cube_owner == SIDE_CPU) {
        draw_msg("O CUBO E DA CPU");
        sfx_start(8);
        return;
    }
    if (cube >= 64) {
        draw_msg("CUBO NO MAXIMO");
        sfx_start(8);
        return;
    }
    compute_pips();
    sfx_start(9);
    msg_num("VOCE DOBRA PARA ", cube * 2, "...");
    pause_frames(40);
    /* CPU aceita se nao estiver muito atras na corrida */
    if (pip_c <= pip_h + 18) {
        cube *= 2;
        cube_owner = SIDE_CPU;
        msg_num("CPU ACEITA! CUBO ", cube, " - ROLE");
        draw_board_all();
        msg_num("CPU ACEITA! CUBO ", cube, " - ROLE");
    } else {
        finish_game(SIDE_HUMAN, 1, "CPU RECUSOU! VOCE +");
    }
}

/* turno completo da CPU (bloqueante, com animacao) */
static void cpu_turn(void)
{
    int len, i;
    turn_side = SIDE_CPU;
    compute_pips();
    /* CPU oferece dobra se estiver bem na frente */
    if (cube_owner != SIDE_HUMAN) {
        if (cube < 64) {
            if (pip_h - pip_c >= 14) {
                if (off_c >= off_h) {
                    phase = PH_CUBE;
                    sfx_start(9);
                    msg_num("CPU DOBRA PARA ", cube * 2,
                            ": FOGO=SIM BAIXO=NAO");
                    for (;;) {
                        int input = read_input();
                        int edge = input & ~prev_input;
                        prev_input = input;
                        sfx_tick();
                        frame_wait();
                        frame_no++;
                        if (edge & MOVE_FIRE) {
                            cube *= 2;
                            cube_owner = SIDE_HUMAN;
                            msg_num("VOCE ACEITOU! CUBO ", cube, "");
                            draw_board_all();
                            msg_num("VOCE ACEITOU! CUBO ", cube, "");
                            pause_frames(30);
                            break;
                        }
                        if (edge & MOVE_DOWN) {
                            finish_game(SIDE_CPU, 1,
                                        "VOCE RECUSOU! CPU +");
                            return;
                        }
                    }
                }
            }
        }
    }
    phase = PH_CPU;
    roll_dice(SIDE_CPU);
    {
        char buf[34];
        buf[0] = 0;
        strcat(buf, "CPU ROLOU ");
        buf[10] = (char)('0' + dice1);
        buf[11] = ' ';
        buf[12] = 'E';
        buf[13] = ' ';
        buf[14] = (char)('0' + dice2);
        buf[15] = 0;
        draw_msg(buf);
    }
    pause_frames(25);
    len = cpu_choose();
    if (len == 0) {
        pass_turn("CPU SEM LANCE! SUA VEZ");
        phase = PH_ROLL;
        turn_side = SIDE_HUMAN;
        nrem = 0;
        draw_msg("SUA VEZ: FOGO ROLA, CIMA DOBRA");
        return;
    }
    for (i = 0; i < len; i++) {
        int src = best_seq_src[i];
        int dst = best_seq_dst[i];
        int hit;
        draw_cursor(src == SRC_BAR ? SRC_BAR : src, COL_RED);
        pause_frames(10);
        hit = apply_move(SIDE_CPU, src, dst);
        cpu_moves_made++;
        if (hit)
            cpu_hits_count++;
        redraw_after_move(src, dst);
        sfx_start(hit ? 3 : dst == DST_OFF ? 4 : 2);
        pause_frames(12);
        if (off_c >= 15) {
            check_win(SIDE_CPU);
            return;
        }
    }
    nrem = 0;
    draw_dice();
    if (len < (dice1 == dice2 ? 4 : 2)) {
        pass_turn("CPU NAO USOU TODOS OS DADOS");
    }
    phase = PH_ROLL;
    turn_side = SIDE_HUMAN;
    cursor = bar_h > 0 ? SRC_BAR : 5;
    draw_msg("SUA VEZ: FOGO ROLA, CIMA DOBRA");
}

/* cursor: coluna visual 0-13 (6=barra, 13=bandeja) e fileira */
static void cursor_vcol_row(int pos, int *vcol, int *top)
{
    if (pos == SRC_BAR) {
        *vcol = 6;
        *top = 0;
    } else if (pos == DST_OFF) {
        *vcol = 13;
        *top = 0;
    } else {
        int col = point_col(pos);
        *vcol = col < 6 ? col : col + 1;
        *top = point_top(pos);
    }
}

static int pos_from_vcol_row(int vcol, int top)
{
    int col;
    if (vcol == 6)
        return SRC_BAR;
    if (vcol == 13)
        return DST_OFF;
    col = vcol < 6 ? vcol : vcol - 1;
    return top ? 12 + col : 11 - col;
}

static void move_cursor(int dvcol, int set_top)
{
    int vcol, top, old = cursor;
    cursor_vcol_row(cursor, &vcol, &top);
    if (dvcol != 0) {
        vcol += dvcol;
        if (vcol < 0) vcol = 13;
        if (vcol > 13) vcol = 0;
    }
    if (set_top >= 0)
        top = set_top;
    cursor = pos_from_vcol_row(vcol, top);
    erase_cursor(old);
    if (selected >= 0) {
        int i;
        for (i = 0; i < ndest; i++)
            draw_dest_marker(dest_list[i]);
        draw_cursor(selected, COL_RED);
    }
    draw_cursor(cursor, COL_YELLOW);
    sfx_start(7);
}

static void human_confirm_move(void)
{
    int src = selected;
    int dst = dest_list[dest_idx];
    int die = dest_die[dest_idx];
    int hit;
    hit = apply_move(SIDE_HUMAN, src, dst);
    remove_die(die);
    moves_made++;
    if (hit)
        hits_count++;
    selected = -1;
    {
        int i;
        for (i = 0; i < ndest; i++)
            erase_cursor(dest_list[i]);   /* limpa marcadores */
    }
    ndest = 0;
    redraw_after_move(src, dst);
    sfx_start(hit ? 3 : dst == DST_OFF ? 4 : 2);
    if (hit)
        draw_msg("BATEU! PECA DA CPU NA BARRA");
    else if (dst == DST_OFF)
        draw_msg("PECA RETIRADA!");
    cursor = dst == DST_OFF ? 5 : dst;
    if (off_h >= 15) {
        check_win(SIDE_HUMAN);
        return;
    }
    if (nrem == 0) {
        phase = PH_CPU;
        draw_msg("VEZ DA CPU...");
        pause_frames(20);
        return;
    }
    if (!human_has_move()) {
        pass_turn("SEM LANCE COM O DADO RESTANTE");
        phase = PH_CPU;
        return;
    }
    msg_num("DADOS RESTANTES: ", nrem, "");
    draw_cursor(cursor, COL_YELLOW);
}

static void draw_title_banner(void)
{
    rect_fast(8, 62, 112, 66, COL_BLUE);
    rect_fast(8, 62, 112, 2, COL_YELLOW);
    rect_fast(8, 126, 112, 2, COL_YELLOW);
    draw_text_c(68, "BACKGAMMON", COL_YELLOW, 2);
    draw_text_c(84, "GAMAO - PL48 + ROM B", COL_GREEN, 1);
    draw_text_c(94, difficulty == 0 ? "O/P: FACIL" :
                 difficulty == 1 ? "O/P: NORMAL" : "O/P: DIFICIL",
                 COL_YELLOW, 1);
    draw_text_c(106, "PARTIDA ATE 5 PONTOS", COL_GREEN, 1);
    draw_text_c(116, "M COMECA (TECLADO)", COL_YELLOW, 1);
}

static void title_screen(void)
{
    int p;
    for (p = 0; p < 24; p++)
        board[p] = 0;
    board[23] = 2;  board[12] = 5;  board[7] = 3;  board[5] = 5;
    board[0] = -2;  board[11] = -5; board[16] = -3; board[18] = -5;
    bar_h = bar_c = off_h = off_c = 0;
    dice1 = 3;
    dice2 = 1;
    nrem = 0;
    cube = 1;
    cube_owner = -1;
    turn_side = SIDE_HUMAN;
    phase = PH_TITLE;
    score_h = 0;
    score_c = 0;
    draw_board_all();
    draw_title_banner();
    draw_msg("OU FOGO COMECA (JOYSTICK)");
    prev_input = 0;
    for (;;) {
        int input = read_input();
        int edge = input & ~prev_input;
        prev_input = input;
        sfx_tick();
        frame_wait();
        frame_no++;
        if (edge & MOVE_LEFT) {
            difficulty = difficulty == 0 ? 2 : difficulty - 1;
            draw_title_banner();
            sfx_start(7);
        }
        if (edge & MOVE_RIGHT) {
            difficulty = difficulty == 2 ? 0 : difficulty + 1;
            draw_title_banner();
            sfx_start(7);
        }
        if (edge & MOVE_FIRE) {
            /* quem comeca escolhe o modo, sem misturar */
            control_joystick_mode = input_fire_key ? 0 : 1;
            rng_state = (int)ticks | 1;
            sfx_start(9);
            return;
        }
    }
}

static void play_match(void)
{
    score_h = 0;
    score_c = 0;
    games_played = 0;
    setup_game();
    prev_input = 0;
    for (;;) {
        int input, edge;
        if (phase == PH_CPU) {
            cpu_turn();
            prev_input = read_input();
            continue;
        }
        input = read_input();
        edge = input & ~prev_input;
        prev_input = input;
        sfx_tick();
        frame_wait();
        frame_no++;
        if (phase == PH_ROLL) {
            if (frame_no % 15 == 0) {
                erase_cursor(cursor);
                draw_cursor(cursor, (frame_no / 15) & 1 ?
                            COL_RED : COL_YELLOW);
            }
            if (edge & MOVE_UP) {
                human_offer_cube();
            } else if (edge & MOVE_FIRE) {
                roll_dice(SIDE_HUMAN);
                if (!human_has_move()) {
                    pass_turn("SEM LANCE! VEZ DA CPU");
                    phase = PH_CPU;
                } else {
                    phase = PH_MOVE;
                    selected = -1;
                    cursor = bar_h > 0 ? SRC_BAR : 5;
                    draw_msg("ESCOLHA A PECA: FOGO SELECIONA");
                    draw_cursor(cursor, COL_YELLOW);
                }
            } else if (edge & MOVE_LEFT) {
                move_cursor(-1, -1);
            } else if (edge & MOVE_RIGHT) {
                move_cursor(1, -1);
            }
        } else if (phase == PH_MOVE) {
            if (frame_no % 15 == 0) {
                erase_cursor(cursor);
                if (selected >= 0) {
                    int i;
                    for (i = 0; i < ndest; i++)
                        draw_dest_marker(dest_list[i]);
                    draw_cursor(selected, COL_RED);
                }
                draw_cursor(cursor, (frame_no / 15) & 1 ?
                            COL_RED : COL_YELLOW);
            }
            if (selected >= 0) {
                if (edge & MOVE_LEFT) {
                    dest_idx = dest_idx == 0 ? ndest - 1
                                             : dest_idx - 1;
                    erase_cursor(cursor);
                    cursor = dest_list[dest_idx];
                    {
                        int i;
                        for (i = 0; i < ndest; i++)
                            draw_dest_marker(dest_list[i]);
                    }
                    draw_cursor(selected, COL_RED);
                    draw_cursor(cursor, COL_YELLOW);
                    msg_num("DADO ", dest_die[dest_idx],
                            ": FOGO MOVE BAIXO CANCELA");
                    sfx_start(7);
                } else if (edge & MOVE_RIGHT) {
                    dest_idx = dest_idx >= ndest - 1 ? 0
                                                     : dest_idx + 1;
                    erase_cursor(cursor);
                    cursor = dest_list[dest_idx];
                    {
                        int i;
                        for (i = 0; i < ndest; i++)
                            draw_dest_marker(dest_list[i]);
                    }
                    draw_cursor(selected, COL_RED);
                    draw_cursor(cursor, COL_YELLOW);
                    msg_num("DADO ", dest_die[dest_idx],
                            ": FOGO MOVE BAIXO CANCELA");
                    sfx_start(7);
                } else if (edge & MOVE_DOWN) {
                    int i, src = selected;
                    for (i = 0; i < ndest; i++)
                        erase_cursor(dest_list[i]);
                    erase_cursor(src);
                    selected = -1;
                    ndest = 0;
                    cursor = src;
                    draw_cursor(cursor, COL_YELLOW);
                    draw_msg("ESCOLHA A PECA: FOGO SELECIONA");
                } else if (edge & MOVE_FIRE) {
                    human_confirm_move();
                }
            } else {
                if (edge & MOVE_LEFT) {
                    move_cursor(-1, -1);
                } else if (edge & MOVE_RIGHT) {
                    move_cursor(1, -1);
                } else if (edge & MOVE_UP) {
                    move_cursor(0, 1);
                } else if (edge & MOVE_DOWN) {
                    move_cursor(0, 0);
                } else if (edge & MOVE_FIRE) {
                    if (compute_dests(cursor) > 0) {
                        int i;
                        selected = cursor;
                        dest_idx = 0;
                        erase_cursor(cursor);
                        for (i = 0; i < ndest; i++)
                            draw_dest_marker(dest_list[i]);
                        draw_cursor(selected, COL_RED);
                        cursor = dest_list[0];
                        draw_cursor(cursor, COL_YELLOW);
                        msg_num("DADO ", dest_die[0],
                                ": FOGO MOVE BAIXO CANCELA");
                        sfx_start(7);
                    } else {
                        draw_msg("SEM LANCE DESSA CASA");
                        sfx_start(8);
                    }
                }
            }
        } else if (phase == PH_OVER) {
            if (edge & MOVE_FIRE) {
                if (score_h >= 5) {
                    draw_msg("VOCE VENCEU A PARTIDA!");
                    pause_frames(60);
                    return;
                }
                if (score_c >= 5) {
                    draw_msg("CPU VENCEU A PARTIDA");
                    pause_frames(60);
                    return;
                }
                setup_game();
            }
        } else if (phase == PH_TITLE) {
            return;
        }
        /* PH_CUBE e tratado dentro de cpu_turn() */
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
    difficulty = 1;
    moves_made = 0;
    cpu_moves_made = 0;
    hits_count = 0;
    cpu_hits_count = 0;
    passes_count = 0;
    doubles_count = 0;
    force_dice1 = 0;
    force_dice2 = 0;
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
    }
    return 0;
}
