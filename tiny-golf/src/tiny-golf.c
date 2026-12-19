/*
 * TINY GOLF MC-1000 - conversao homebrew para o CCE MC-1000
 * ---------------------------------------------------------
 * Implementacao ORIGINAL, escrita do zero em C (z88dk, alvo
 * +mc1000), a partir de descricoes publicas de Tiny Golf
 * (Program Pochette, 1987, NEC PC-6001 Mode 1 Page 2): minigolfe
 * de 9 buracos, par 4 em todos, uma tela por buraco, mirar a
 * direcao e escolher a forca da tacada nas teclas 0-9. Nenhuma
 * ROM, codigo, arte ou som do original foi copiado; campo,
 * desenhos, fisica e sons sao originais, texto em ingles/ASCII.
 * Sequencia 05 do conjunto "Jogos PC 6001 - MC 1000".
 * Preparado pelo Dr. Marcelo Coelho Silva, advogado OAB-ES 28266.
 *
 * Motor reaproveitado dos portes anteriores (Freeway/H.E.R.O./
 * Pitfall! MC-1000, provados no MAME4droid do Marcelo):
 *  - Modo de jogo do MC-1000: fita principal -subtype=gaming
 *    (TLOAD, origem 0x0100, entrada 0x0200), pagina de variaveis
 *    0x0100-0x01FF reinicializada na partida, placar espelhado em
 *    MC_SCOREA/MC_SCOREB (tacadas totais x par total 36) e IRQ
 *    da ROM NAO encadeada.
 *  - MC6847 em CG6: 128x192, 4 cores, VRAM em 0x8000, porta
 *    0x80 = 0x98 (CSS=0: verde/amarelo/azul/vermelho). CSS=0 e o
 *    certo para golfe: verde e o gramado, azul e a agua (e o
 *    fundo do buraco), amarelo e a areia (e a bola/anel do
 *    buraco), vermelho sao muros/arvores/bandeira. O CSS=1
 *    (buff/ciano/magenta/laranja) tiraria o verde do gramado e
 *    o azul da agua, as duas cores que definem a cena.
 *  - Desenho incremental: campo desenhado uma vez por buraco;
 *    bola e seta de mira sao apagadas restaurando a cor do
 *    terreno (funcao terrain_at, fonte unica do fundo) e
 *    redesenhadas so quando mudam de pixel.
 *  - AY-3-8910 direto, reg7 reescrito a cada varredura da matriz.
 *  - Joystick 1 em paralelo a linha Y1 (sobe=I, desce=Q,
 *    esquerda=Y, direita=1, fogo=9). Quem comeca escolhe o modo
 *    (fogo = joystick; M/espaco = teclado). A forca e sempre nas
 *    teclas 0-9 do teclado, como no original: digitos 0-7 na
 *    coluna 4 da matriz (linhas 0-7), 8/9 na coluna 5 (linhas
 *    0/1). Como 1 = direita do joystick e 9 = fogo, a fase de
 *    forca so aceita digito depois que todas as teclas forem
 *    soltas (power_armed), para o confirmar nao virar tacada.
 *  - IRQ propria de 368 Hz so contando ticks; fisica compensada
 *    por dt (passos por quadro).
 *
 * Regras: 9 buracos, par 4 cada (par total 36), um por tela.
 * O/P ou joystick esquerda/direita giram a mira; M/espaco/fogo
 * confirma; tecla 0-9 bate com essa forca (0 = toque curto,
 * 9 = tacada cheia); A cancela e volta a mirar. Bola com atrito
 * (areia freia muito, green freia um pouco mais), rebotes em
 * muros/arvores/bordas, agua devolve a bola a posicao anterior
 * com +1 de penalidade (em alta velocidade ela quica sobre a
 * agua), buraco captura em baixa velocidade. Maximo de 10
 * tacadas por buraco. Cartao de pontos no fim dos 9 buracos.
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

#define HUD_H       16
#define NHOLES      9
#define PAR         4
#define MAX_STROKES 10

/* game_state */
#define ST_TITLE 0
#define ST_AIM   1
#define ST_POWER 2
#define ST_ROLL  3
#define ST_HOLED 4
#define ST_CARD  5

/* tipos de forma do campo */
#define SH_WALL  1
#define SH_WATER 2
#define SH_SAND  3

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
    {'J', {3,1,1,5,2}}, {'K', {5,5,6,5,5}}, {'L', {4,4,4,4,7}},
    {'M', {5,7,7,5,5}}, {'N', {5,7,7,7,5}}, {'O', {2,5,5,5,2}},
    {'P', {6,5,6,4,4}}, {'Q', {2,5,5,6,3}}, {'R', {6,5,6,5,5}},
    {'S', {3,4,2,1,6}}, {'T', {7,2,2,2,2}}, {'U', {5,5,5,5,7}},
    {'V', {5,5,5,5,2}}, {'W', {5,5,7,7,5}}, {'X', {5,5,2,5,5}},
    {'Y', {5,5,2,2,2}}, {'Z', {7,1,2,4,7}},
    {'-', {0,0,7,0,0}}, {'+', {0,2,7,2,0}}, {'!', {2,2,2,0,2}},
    {':', {0,2,0,2,0}}, {'/', {1,1,2,4,4}}, {'.', {0,0,0,0,2}},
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
 * Y1 (0xFD): A=01 I/joy-up=02 Q/joy-down=04 Y/joy-left=08
 *            1/joy-right=10 9/fire=20
 * Y0 (0xFE): P=04   Y5 (0xDF): M=02   Y7 (0x7F): O=02
 * Y4 (0xEF): space=08
 * Digitos: 0-7 = coluna 4 (bit 0x10), linhas 0-7;
 *          8 = linha 0 bit 0x20, 9 = linha 1 bit 0x20. */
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
    int i;
    static const unsigned char keys[4][3] = {
        {0x7F, 0x02, MOVE_LEFT},   /* O */
        {0xFE, 0x04, MOVE_RIGHT},  /* P */
        {0xDF, 0x02, MOVE_FIRE},   /* M */
        {0xEF, 0x08, MOVE_FIRE}    /* space */
    };
    if (y1 & 0x02) input |= MOVE_UP;      /* joystick up or I */
    if (y1 & 0x04)                        /* Q = joystick down */
        input |= control_joystick_mode ? MOVE_DOWN : MOVE_UP;
    if (y1 & 0x01) input |= MOVE_DOWN;    /* A */
    if (y1 & 0x08) input |= MOVE_LEFT;    /* joystick left or Y */
    if (y1 & 0x10) input |= MOVE_RIGHT;   /* joystick right or 1 */
    input_fire_joy = 0;
    if (y1 & 0x20) {                      /* fire or 9 */
        input_fire_joy = 1;
        input |= MOVE_FIRE;
    }
    input_fire_key = 0;
    for (i = 0; i < 4; i++)
        if (scan_line(keys[i][0]) & keys[i][1]) {
            input |= keys[i][2];
            if (keys[i][2] == MOVE_FIRE)
                input_fire_key = 1;
        }
    return input;
}

/* digito 0-9 pressionado, ou -1 (menor digito se varios) */
static int read_digit(void)
{
    int d;
    for (d = 0; d < 8; d++)
        if (scan_line((unsigned char)~(1 << d)) & 0x10)
            return d;
    if (scan_line(0xFE) & 0x20)
        return 8;
    if (scan_line(0xFD) & 0x20)
        return 9;
    return -1;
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
 * Canal A: efeitos. Ruido no canal C: tacada/respingo.
 * Mixer 0x5C: IOA saida (bit6=1), IOB entrada (bit7=0), tom A
 * ligado, tons B/C desligados, ruido so no C. A varredura da
 * matriz reescreve este mesmo valor no reg7. */
static int sfx_frames;
static int sfx_kind; /*1 hit 2 bounce 3 splash 4 holed 5 fanfare*/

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
    sfx_frames = (kind == 1) ? 8 : (kind == 2) ? 6 :
                 (kind == 3) ? 26 : (kind == 4) ? 42 : 72;
}

static void sfx_tick(int dt)
{
    if (sfx_frames <= 0)
        return;
    sfx_frames -= dt;
    if (sfx_frames <= 0) {
        ay_tone(0, 0, 0);
        ay_noise(16, 0);
    } else if (sfx_kind == 1) {          /* tacada: thock */
        ay_noise(4, 12);
        ay_tone(0, 500, 8);
    } else if (sfx_kind == 2) {          /* rebote */
        ay_tone(0, 320, 9);
    } else if (sfx_kind == 3) {          /* respingo */
        ay_noise(9, 12);
        ay_tone(0, 420 - sfx_frames * 6, 6);
    } else if (sfx_kind == 4) {          /* bola no buraco */
        ay_tone(0, 255 - ((42 - sfx_frames) / 10) * 42, 11);
    } else {                             /* fanfarra do cartao */
        ay_tone(0, 255 - ((72 - sfx_frames) / 18) * 40, 11);
    }
}

/* ---------------- o campo: 9 buracos originais ----------------
 * Coordenadas na tela CG6 128x192; area de jogo y 16..191 com
 * borda vermelha de 3 px. Formas: {x, y, w, h, tipo}, w=0 fecha. */
struct shape { unsigned char x, y, w, h, type; };
struct hole_def {
    unsigned char tee_x, tee_y, cup_x, cup_y;
    struct shape shapes[8];
};

static const struct hole_def holes[NHOLES] = {
    /* 1: abertura franca, areia guardando o green */
    { 14, 170, 108, 42, {
        { 52, 96, 26, 6, SH_WALL },
        { 88, 56, 28, 12, SH_SAND },
        { 30, 58, 7, 7, SH_WALL },
        { 94, 124, 7, 7, SH_WALL },
        { 0, 0, 0, 0, 0 } } },
    /* 2: lago no meio, contornar pelos lados */
    { 14, 40, 110, 162, {
        { 40, 90, 48, 16, SH_WATER },
        { 70, 38, 6, 36, SH_WALL },
        { 90, 136, 30, 12, SH_SAND },
        { 24, 140, 7, 7, SH_WALL },
        { 0, 0, 0, 0, 0 } } },
    /* 3: zig-zag de muros */
    { 64, 178, 64, 36, {
        { 10, 132, 72, 6, SH_WALL },
        { 46, 86, 72, 6, SH_WALL },
        { 50, 50, 28, 10, SH_SAND },
        { 12, 30, 18, 18, SH_WATER },
        { 98, 30, 18, 18, SH_WATER },
        { 0, 0, 0, 0, 0 } } },
    /* 4: lago central, areia dos dois lados do green */
    { 16, 104, 112, 104, {
        { 48, 80, 32, 48, SH_WATER },
        { 92, 82, 22, 10, SH_SAND },
        { 92, 116, 22, 10, SH_SAND },
        { 30, 52, 7, 7, SH_WALL },
        { 30, 152, 7, 7, SH_WALL },
        { 0, 0, 0, 0, 0 } } },
    /* 5: escada de muros e lago a direita */
    { 14, 176, 114, 34, {
        { 34, 138, 30, 6, SH_WALL },
        { 58, 102, 30, 6, SH_WALL },
        { 82, 66, 30, 6, SH_WALL },
        { 84, 124, 36, 16, SH_WATER },
        { 92, 46, 30, 10, SH_SAND },
        { 0, 0, 0, 0, 0 } } },
    /* 6: corredor estreito com areia na saida */
    { 112, 176, 18, 38, {
        { 62, 60, 6, 84, SH_WALL },
        { 62, 60, 44, 6, SH_WALL },
        { 24, 120, 6, 44, SH_WALL },
        { 34, 54, 26, 12, SH_SAND },
        { 84, 160, 26, 12, SH_SAND },
        { 0, 0, 0, 0, 0 } } },
    /* 7: green em ilha, entrada por baixo */
    { 64, 178, 64, 58, {
        { 34, 34, 60, 8, SH_WATER },
        { 34, 34, 8, 44, SH_WATER },
        { 86, 34, 8, 44, SH_WATER },
        { 34, 70, 20, 8, SH_WATER },
        { 74, 70, 20, 8, SH_WATER },
        { 18, 118, 26, 12, SH_SAND },
        { 84, 118, 26, 12, SH_SAND },
        { 0, 0, 0, 0, 0 } } },
    /* 8: muro longo com passagem e lago no canto */
    { 16, 34, 112, 168, {
        { 10, 96, 78, 6, SH_WALL },
        { 88, 130, 32, 24, SH_WATER },
        { 44, 140, 26, 12, SH_SAND },
        { 96, 44, 7, 7, SH_WALL },
        { 40, 62, 7, 7, SH_WALL },
        { 0, 0, 0, 0, 0 } } },
    /* 9: final - rio com ponte, muros e areia no green */
    { 64, 180, 64, 34, {
        { 8, 104, 44, 14, SH_WATER },
        { 76, 104, 44, 14, SH_WATER },
        { 18, 66, 34, 6, SH_WALL },
        { 76, 66, 34, 6, SH_WALL },
        { 44, 48, 40, 10, SH_SAND },
        { 18, 150, 7, 7, SH_WALL },
        { 103, 150, 7, 7, SH_WALL },
        { 0, 0, 0, 0, 0 } } }
};

/* direcoes da mira: 64 rumos, cos/sin x256 (y cresce p/ baixo) */
static const int dir_cos[64] = {
    256,255,251,245,237,226,213,198,181,162,142,121,98,74,50,25,
    0,-25,-50,-74,-98,-121,-142,-162,-181,-198,-213,-226,-237,
    -245,-251,-255,-256,-255,-251,-245,-237,-226,-213,-198,-181,
    -162,-142,-121,-98,-74,-50,-25,0,25,50,74,98,121,142,162,181,
    198,213,226,237,245,251,255 };
static const int dir_sin[64] = {
    0,25,50,74,98,121,142,162,181,198,213,226,237,245,251,255,
    256,255,251,245,237,226,213,198,181,162,142,121,98,74,50,25,
    0,-25,-50,-74,-98,-121,-142,-162,-181,-198,-213,-226,-237,
    -245,-251,-255,-256,-255,-251,-245,-237,-226,-213,-198,-181,
    -162,-142,-121,-98,-74,-50,-25 };

/* ---------------- estado exposto (smoke test le pelo .map) --- */
int hole_no;                    /* 1..9 */
int strokes;                    /* tacadas no buraco atual */
int total_strokes;              /* tacadas na volta */
int ball_x, ball_y;             /* bola em pixels */
int game_state;
int aim_dir;                    /* 0..63 */
int power_sel;                  /* ultima forca usada, -1 = nenhuma */
int shots_count;
int holed_count;
int water_count;
int card[NHOLES];
int card_total;

static int bx, by;              /* bola em ponto fixo x128
                                 * (x256 estouraria o int: 188*256) */
static int vx, vy;              /* velocidade x128 por quadro */
static int lie_x, lie_y;        /* posicao antes da tacada */
static int power_armed;
static int msg_frames;
static int frame_no;
static int arrow_x[5], arrow_y[5], arrow_on;
static int ball_drawn_x, ball_drawn_y, ball_on;
static const char *hud_msg;
static int hud_hole, hud_strokes, hud_total;
static const char *hud_msg_drawn;

static const struct hole_def *cur_hd;
static int cur_hole_no;
static int cup_x, cup_y, tee_x, tee_y;

static void refresh_hole_cache(void)
{
    if (cur_hole_no != hole_no) {
        cur_hole_no = hole_no;
        cur_hd = &holes[hole_no - 1];
        cup_x = cur_hd->cup_x;
        cup_y = cur_hd->cup_y;
        tee_x = cur_hd->tee_x;
        tee_y = cur_hd->tee_y;
    }
}

static void mirror_score(void)
{
    *(volatile unsigned char *)0x0123 =
        (unsigned char)(total_strokes > 255 ? 255 : total_strokes);
    *(volatile unsigned char *)0x0124 = (unsigned char)(PAR * NHOLES);
}

/* tipo de terreno num pixel: 0 gramado, SH_* nas formas,
 * 9 = borda/muro (solido), 8 = green ao redor do buraco */
static int terrain_type(int x, int y)
{
    const struct shape *s;
    int i, dx, dy;
    if (x < 3 || x > 124 || y < HUD_H + 3 || y > 188)
        return 9;
    s = cur_hd->shapes;
    for (i = 0; i < 8 && s->w; i++, s++) {
        if (x >= s->x && x < s->x + s->w &&
            y >= s->y && y < s->y + s->h)
            return s->type;
    }
    dx = x - cup_x;
    dy = y - cup_y;
    if (dx >= -15 && dx <= 15 && dy >= -15 && dy <= 15 &&
        dx * dx + dy * dy <= 225)
        return 8;
    return 0;
}

static int is_solid(int x, int y)
{
    int t = terrain_type(x, y);
    if (t == 9 || t == SH_WALL)
        return 1;
    return 0;
}

/* cor do fundo estatico num pixel (fonte unica p/ desenhar e
 * para apagar bola/seta restaurando o terreno) */
static unsigned char terrain_at(int x, int y)
{
    int t = terrain_type(x, y);
    int dx = x - cup_x;
    int dy = y - cup_y;
    /* bandeira e buraco por cima de tudo */
    if (x == cup_x && y >= cup_y - 13 && y < cup_y)
        return COL_RED;
    if (y >= cup_y - 13 && y <= cup_y - 9 &&
        x > cup_x && x <= cup_x + (cup_y - 8 - y))
        return COL_RED;
    if (dx >= -3 && dx <= 3 && dy >= -3 && dy <= 3) {
        int d2 = dx * dx + dy * dy;
        if (d2 <= 4)
            return COL_BLUE;
        if (d2 <= 9)
            return COL_YELLOW;
    }
    if (t == 9 || t == SH_WALL)
        return COL_RED;
    if (t == SH_WATER) {
        if (((x + (y << 2)) & 15) == 0)
            return COL_GREEN;
        return COL_BLUE;
    }
    if (t == SH_SAND) {
        if (((x + (y << 3) + y) & 15) == 0)
            return COL_RED;
        return COL_YELLOW;
    }
    /* marca do tee */
    dx = x - tee_x;
    dy = y - tee_y;
    if (dx >= -2 && dx <= 2 && dy >= -2 && dy <= 2 &&
        dx * dx + dy * dy <= 4)
        return COL_YELLOW;
    if (t == 8 && ((x + y + y) & 7) == 0)
        return COL_YELLOW;
    return COL_GREEN;
}

static void draw_shape(const struct shape *s)
{
    unsigned char base = s->type == SH_WATER ? COL_BLUE :
                         s->type == SH_SAND ? COL_YELLOW : COL_RED;
    int x, y;
    rect_fast(s->x, s->y, s->w, s->h, base);
    if (s->type == SH_WALL)
        return;
    /* salpicos: padrao de periodo 16 em x, passo direto */
    for (y = s->y; y < s->y + s->h; y++) {
        int k = s->type == SH_WATER ? (y << 2) : (y << 3) + y;
        int off = (16 - ((s->x + k) & 15)) & 15;
        for (x = s->x + off; x < s->x + s->w; x += 16)
            plot(x, y, s->type == SH_WATER ? COL_GREEN : COL_RED);
    }
}

static void draw_course(void)
{
    const struct shape *sh;
    int i, x, y, dx, dy;
    cur_hole_no = 0;
    refresh_hole_cache();
    rect_fast(0, HUD_H, 128, 192 - HUD_H, COL_GREEN);
    /* green salpicado ao redor do buraco (formas vem depois);
     * padrao de periodo 8 em x, passo direto */
    for (y = cup_y - 15; y <= cup_y + 15; y++) {
        int off = (8 - (((cup_x - 15) + y + y) & 7)) & 7;
        if (y < HUD_H || y >= 192)
            continue;
        for (x = cup_x - 15 + off; x <= cup_x + 15; x += 8) {
            dx = x - cup_x;
            dy = y - cup_y;
            if (x >= 0 && x < 128 && dx * dx + dy * dy <= 225)
                plot(x, y, COL_YELLOW);
        }
    }
    sh = cur_hd->shapes;
    for (i = 0; i < 8 && sh->w; i++, sh++)
        draw_shape(sh);
    /* borda */
    rect_fast(0, HUD_H, 128, 3, COL_RED);
    rect_fast(0, 189, 128, 3, COL_RED);
    rect_fast(0, HUD_H, 3, 192 - HUD_H, COL_RED);
    rect_fast(125, HUD_H, 3, 192 - HUD_H, COL_RED);
    /* tee, buraco e bandeira por cima (desenho direto, sem
     * terrain_at por pixel; o fundo ja esta desenhado) */
    for (y = tee_y - 2; y <= tee_y + 2; y++)
        for (x = tee_x - 2; x <= tee_x + 2; x++) {
            dx = x - tee_x;
            dy = y - tee_y;
            if (dx * dx + dy * dy <= 4)
                plot(x, y, COL_YELLOW);
        }
    for (y = cup_y - 3; y <= cup_y + 3; y++)
        for (x = cup_x - 3; x <= cup_x + 3; x++) {
            dx = x - cup_x;
            dy = y - cup_y;
            if (dx * dx + dy * dy <= 4)
                plot(x, y, COL_BLUE);
            else if (dx * dx + dy * dy <= 9)
                plot(x, y, COL_YELLOW);
        }
    for (y = cup_y - 13; y < cup_y; y++)
        plot(cup_x, y, COL_RED);
    for (y = cup_y - 13; y <= cup_y - 9; y++)
        for (x = cup_x + 1; x <= cup_x + (cup_y - 8 - y); x++)
            plot(x, y, COL_RED);
    arrow_on = 0;
    ball_on = 0;
}

/* ---------------- bola e seta (desenho incremental) ---------- */
static void erase_ball(void)
{
    int dx, dy;
    if (!ball_on)
        return;
    ball_on = 0;
    for (dy = -1; dy <= 1; dy++)
        for (dx = -1; dx <= 1; dx++)
            plot(ball_drawn_x + dx, ball_drawn_y + dy,
                 terrain_at(ball_drawn_x + dx, ball_drawn_y + dy));
}

static void draw_ball(void)
{
    ball_drawn_x = ball_x;
    ball_drawn_y = ball_y;
    ball_on = 1;
    plot(ball_x, ball_y - 1, COL_YELLOW);
    plot(ball_x - 1, ball_y, COL_YELLOW);
    plot(ball_x, ball_y, COL_RED);
    plot(ball_x + 1, ball_y, COL_YELLOW);
    plot(ball_x, ball_y + 1, COL_YELLOW);
}

static void erase_arrow(void)
{
    int i;
    if (!arrow_on)
        return;
    arrow_on = 0;
    for (i = 0; i < 5; i++)
        plot(arrow_x[i], arrow_y[i],
             terrain_at(arrow_x[i], arrow_y[i]));
}

static void draw_arrow(void)
{
    int i, d;
    erase_arrow();
    for (i = 0; i < 5; i++) {
        d = 7 + i * 5;
        arrow_x[i] = ball_x + dir_cos[aim_dir] * d / 256;
        arrow_y[i] = ball_y + dir_sin[aim_dir] * d / 256;
        plot(arrow_x[i], arrow_y[i],
             terrain_at(arrow_x[i], arrow_y[i]) == COL_YELLOW ?
             COL_RED : COL_YELLOW);
    }
    arrow_on = 1;
}

/* ---------------- HUD ---------------- */
static void draw_hud(int force)
{
    int rel, i;
    if (force || hud_hole != hole_no || hud_strokes != strokes ||
        hud_total != total_strokes) {
        hud_hole = hole_no;
        hud_strokes = strokes;
        hud_total = total_strokes;
        rect_fast(0, 0, 128, 8, COL_BLUE);
        draw_text(2, 2, "HOLE", COL_GREEN, 1);
        draw_num(20, 2, (unsigned int)hole_no, 1, COL_YELLOW);
        draw_text(26, 2, "/9 PAR4", COL_GREEN, 1);
        draw_text(58, 2, "STR", COL_GREEN, 1);
        draw_num(72, 2, (unsigned int)strokes, 2, COL_YELLOW);
        draw_text(82, 2, "TOT", COL_GREEN, 1);
        rel = total_strokes - PAR * (hole_no - 1);
        if (rel > 0) {
            draw_text(96, 2, "+", COL_YELLOW, 1);
            draw_num(100, 2, (unsigned int)rel, 2, COL_YELLOW);
        } else if (rel < 0) {
            draw_text(96, 2, "-", COL_YELLOW, 1);
            draw_num(100, 2, (unsigned int)(-rel), 2, COL_YELLOW);
        } else {
            draw_text(96, 2, "EVEN", COL_YELLOW, 1);
        }
        mirror_score();
    }
    if (force || hud_msg_drawn != hud_msg) {
        hud_msg_drawn = hud_msg;
        rect_fast(0, 8, 128, 8, COL_BLUE);
        if (hud_msg)
            draw_text_c(10, hud_msg, COL_YELLOW, 1);
        if (game_state == ST_POWER) {
            /* escala de forca 0-9 na segunda linha */
            for (i = 0; i < 10; i++) {
                rect_fast(34 + i * 6, 9, 5, 6,
                          i < 4 ? COL_GREEN :
                          i < 7 ? COL_YELLOW : COL_RED);
                draw_num(35 + i * 6, 10, (unsigned int)i, 1,
                         COL_BLUE);
            }
        }
    }
}

static void set_msg(const char *m, int frames)
{
    hud_msg = m;
    msg_frames = frames;
}

/* ---------------- fisica da bola ---------------- */
static int speed2(void)
{
    int ax = vx / 8, ay = vy / 8;
    return ax * ax + ay * ay;   /* (v/8)^2, sem overflow 16-bit */
}

static void aim_at_cup(void)
{
    int dx = (cup_x - ball_x) / 4;
    int dy = (cup_y - ball_y) / 4;
    int i, best = 0;
    int best_cross = 32767;
    for (i = 0; i < 64; i++) {
        int dot = dx * dir_cos[i] + dy * dir_sin[i];
        int cross;
        if (dot <= 0)
            continue;
        cross = dx * dir_sin[i] - dy * dir_cos[i];
        if (cross < 0)
            cross = -cross;
        if (cross < best_cross) {
            best_cross = cross;
            best = i;
        }
    }
    aim_dir = best;
}

static void place_ball(int x, int y)
{
    erase_arrow();
    erase_ball();
    bx = x * 128;
    by = y * 128;
    ball_x = x;
    ball_y = y;
    vx = vy = 0;
    draw_ball();
}

static void start_hole(void)
{
    strokes = 0;
    power_sel = -1;
    draw_course();
    ball_x = tee_x;
    ball_y = tee_y;
    bx = ball_x * 128;
    by = ball_y * 128;
    vx = vy = 0;
    draw_ball();
    aim_at_cup();
    draw_arrow();
    game_state = ST_AIM;
    set_msg("O P AIM - M OK", 0);
    draw_hud(1);
}

static void shoot(int power)
{
    int v = 75 + power * 45;        /* 0.59 .. 3.75 px/quadro, x128;
                                 * alcance ~10..124 px no gramado */
    power_sel = power;
    lie_x = ball_x;
    lie_y = ball_y;
    strokes++;
    shots_count++;
    erase_arrow();
    /* long aqui: v*cos passa de 32767 (overflow de int 16-bit) */
    vx = (int)((long)v * dir_cos[aim_dir] / 256);
    vy = (int)((long)v * dir_sin[aim_dir] / 256);
    game_state = ST_ROLL;
    set_msg("", 0);
    sfx_start(1);
    draw_hud(0);
}

/* um passo de fisica; devolve 1 se a bola parou/resolveu */
static int roll_step(void)
{
    int t, fric, nx, ny, dx, dy;
    t = terrain_type(ball_x, ball_y);
    /* atrito por perda fracionaria loss/256 por subpasso
     * (vx*fric estouraria o int de 16 bits) */
    fric = 3;                               /* gramado */
    if (t == SH_SAND)
        fric = 9;                           /* areia freia muito */
    else if (t == SH_WATER)
        fric = 14;                          /* quicando na agua */
    else if (t == 8)
        fric = 5;                           /* green */
    /* +1: sem o termo constante o truncamento inteiro zeraria
     * o atrito em baixa velocidade e a bola rolaria p/ sempre */
    if (vx > 0) {
        vx -= 1 + vx * fric / 256;
        if (vx < 0) vx = 0;
    } else if (vx < 0) {
        vx += 1 + (-vx) * fric / 256;
        if (vx > 0) vx = 0;
    }
    if (vy > 0) {
        vy -= 1 + vy * fric / 256;
        if (vy < 0) vy = 0;
    } else if (vy < 0) {
        vy += 1 + (-vy) * fric / 256;
        if (vy > 0) vy = 0;
    }
    /* move em x, depois em y: rebote por eixo */
    nx = bx + vx / 2;
    if (is_solid(nx / 128, ball_y)) {
        if (vx > 45 || vx < -45)
            sfx_start(2);
        vx = -vx * 3 / 4;
    } else {
        bx = nx;
    }
    ny = by + vy / 2;
    if (is_solid(bx / 128, ny / 128)) {
        if (vy > 45 || vy < -45)
            sfx_start(2);
        vy = -vy * 3 / 4;
    } else {
        by = ny;
    }
    ball_x = bx / 128;
    ball_y = by / 128;
    /* agua: devagar afunda (+1 e volta); rapido quica por cima */
    if (terrain_type(ball_x, ball_y) == SH_WATER &&
        speed2() < 350) {
        strokes++;
        water_count++;
        sfx_start(3);
        place_ball(lie_x, lie_y);
        aim_at_cup();
        draw_arrow();
        game_state = ST_AIM;
        set_msg("WATER! +1 PENALTY", 150);
        draw_hud(0);
        return 1;
    }
    /* buraco captura em baixa velocidade */
    dx = ball_x - cup_x;
    dy = ball_y - cup_y;
    if (dx * dx + dy * dy <= 10 && speed2() < 275) {
        place_ball(cup_x, cup_y);
        game_state = ST_HOLED;
        msg_frames = 110;
        sfx_start(4);
        return 1;
    }
    if (speed2() < 3) {                    /* parou */
        vx = vy = 0;
        if (strokes >= MAX_STROKES) {
            game_state = ST_HOLED;
            msg_frames = 110;
            set_msg("PICKED UP - 10", 0);
        } else {
            aim_at_cup();
            draw_arrow();
            game_state = ST_AIM;
            set_msg("O P AIM - M OK", 0);
        }
        draw_hud(0);
        return 1;
    }
    return 0;
}

static const char *hole_result_msg(void)
{
    if (strokes == 1) return "HOLE IN ONE!";
    if (strokes == PAR - 2) return "EAGLE!";
    if (strokes == PAR - 1) return "BIRDIE!";
    if (strokes == PAR) return "PAR";
    if (strokes == PAR + 1) return "BOGEY";
    if (strokes == PAR + 2) return "DOUBLE BOGEY";
    return "HOLE DONE";
}

static void finish_hole(void)
{
    card[hole_no - 1] = strokes;
    total_strokes += strokes;
    holed_count++;
    mirror_score();
    if (hole_no >= NHOLES) {
        card_total = total_strokes;
        game_state = ST_CARD;
    } else {
        hole_no++;
        start_hole();
    }
}

/* ---------------- partida ---------------- */
static void play_round(void)
{
    int prev_input = 0xFFFF;
    int rotate_wait = 0;
    unsigned int last_ticks = ticks;
    int i;
    hole_no = 1;
    total_strokes = 0;
    shots_count = 0;
    holed_count = 0;
    water_count = 0;
    card_total = 0;
    for (i = 0; i < NHOLES; i++)
        card[i] = 0;
    hud_hole = -1;
    hud_msg_drawn = 0;
    start_hole();
    while (game_state != ST_CARD) {
        int input, dt, step;
        unsigned int now = ticks;
        dt = (int)((now - last_ticks) / 12U);
        last_ticks = now;
        if (dt < 1) dt = 1;
        if (dt > 3) dt = 3;
        refresh_hole_cache();
        input = read_input();
        if (msg_frames > 0) {
            msg_frames -= dt;
            if (msg_frames <= 0 && game_state == ST_AIM)
                set_msg("O P AIM - M OK", 0);
        }
        if (game_state == ST_AIM) {
            if (rotate_wait > 0)
                rotate_wait -= dt;
            if (rotate_wait <= 0 &&
                (input & (MOVE_LEFT | MOVE_RIGHT))) {
                if (input & MOVE_LEFT)
                    aim_dir = (aim_dir + 63) & 63;
                if (input & MOVE_RIGHT)
                    aim_dir = (aim_dir + 1) & 63;
                draw_arrow();
                rotate_wait = 3;
            }
            if ((input & MOVE_FIRE) && !(prev_input & MOVE_FIRE)) {
                game_state = ST_POWER;
                power_armed = 0;
                set_msg("POWER? PRESS 0-9", 0);
                hud_msg_drawn = 0;
                draw_hud(0);
            }
        } else if (game_state == ST_POWER) {
            int d = read_digit();
            if (!power_armed) {
                if (d < 0 && !(input & MOVE_FIRE))
                    power_armed = 1;
            } else if (d >= 0) {
                shoot(d);
            } else if ((input & MOVE_DOWN) &&
                       !(prev_input & MOVE_DOWN)) {
                game_state = ST_AIM;        /* A cancela */
                set_msg("O P AIM - M OK", 0);
                hud_msg_drawn = 0;
                draw_hud(0);
            }
        } else if (game_state == ST_ROLL) {
            for (step = 0; step < dt * 2; step++) {
                if (game_state != ST_ROLL)
                    break;
                roll_step();
            }
            if (ball_x != ball_drawn_x || ball_y != ball_drawn_y) {
                erase_ball();
                draw_ball();
            }
        } else if (game_state == ST_HOLED) {
            if (msg_frames > 0) {
                if (hud_msg_drawn != hole_result_msg() &&
                    strokes < MAX_STROKES)
                    set_msg(hole_result_msg(), msg_frames);
                draw_hud(0);
            } else {
                finish_hole();
            }
        }
        prev_input = input;
        sfx_tick(dt);
        draw_hud(0);
        frame_wait();
        frame_no++;
    }
}

/* ---------------- titulo e cartao de pontos ---------------- */
static void draw_title(void)
{
    int x, y;
    hole_no = 1;                    /* cenario: buraco 1 ao fundo */
    strokes = 0;
    total_strokes = 0;
    draw_course();
    ball_x = tee_x;
    ball_y = tee_y;
    draw_ball();
    aim_at_cup();
    draw_arrow();
    rect_fast(0, 0, 128, HUD_H, COL_BLUE);
    rect_fast(8, 22, 112, 52, COL_BLUE);
    draw_text_c(27, "TINY GOLF", COL_RED, 3);
    draw_text_c(25, "TINY GOLF", COL_YELLOW, 3);
    draw_text_c(44, "MC-1000", COL_GREEN, 2);
    draw_text_c(58, "9 HOLES - PAR 4 EACH", COL_YELLOW, 1);
    rect_fast(8, 128, 112, 56, COL_BLUE);
    draw_text_c(132, "O P AIM - M CONFIRM", COL_GREEN, 1);
    draw_text_c(141, "THEN PRESS 0-9 POWER", COL_YELLOW, 1);
    draw_text_c(150, "RED WALL  BLUE WATER", COL_GREEN, 1);
    draw_text_c(159, "YELLOW SAND +1 WATER", COL_GREEN, 1);
    draw_text_c(170, "DR MARCELO COELHO SILVA", COL_YELLOW, 1);
    draw_text_c(178, "OAB-ES 28266", COL_YELLOW, 1);
    (void)x; (void)y;
}

static void title_screen(void)
{
    int input, prev = 0xFFFF;
    game_state = ST_TITLE;
    draw_title();
    for (;;) {
        input = read_input();
        if ((input & MOVE_FIRE) && !(prev & MOVE_FIRE)) {
            control_joystick_mode = 0;
            if (input_fire_joy && !input_fire_key)
                control_joystick_mode = 1;
            return;
        }
        prev = input;
        frame_wait();
        frame_no++;
        if ((frame_no & 31) == 0) {
            rect_fast(8, 184, 112, 7, COL_BLUE);
            if ((frame_no >> 5) & 1)
                draw_text_c(185, "M KEYBOARD - FIRE JOYSTICK",
                            COL_YELLOW, 1);
        }
    }
}

static void card_screen(void)
{
    int input, prev = 0xFFFF;
    int i, rel;
    sfx_start(5);
    rect_fast(0, 0, 128, 192, COL_BLUE);
    draw_text_c(8, "SCORECARD", COL_RED, 2);
    draw_text_c(6, "SCORECARD", COL_YELLOW, 2);
    draw_text(18, 30, "HOLE", COL_GREEN, 1);
    draw_text(52, 30, "PAR", COL_GREEN, 1);
    draw_text(80, 30, "YOU", COL_GREEN, 1);
    for (i = 0; i < NHOLES; i++) {
        int y = 42 + i * 10;
        draw_num(24, y, (unsigned int)(i + 1), 1, COL_YELLOW);
        draw_num(56, y, PAR, 1, COL_GREEN);
        draw_num(84, y, (unsigned int)card[i], 2,
                 card[i] < PAR ? COL_YELLOW :
                 card[i] == PAR ? COL_GREEN : COL_RED);
    }
    rect_fast(14, 134, 100, 1, COL_GREEN);
    draw_text(18, 140, "TOTAL", COL_GREEN, 1);
    draw_num(52, 140, PAR * NHOLES, 2, COL_GREEN);
    draw_num(84, 140, (unsigned int)card_total, 2, COL_YELLOW);
    rel = card_total - PAR * NHOLES;
    if (rel < 0) {
        draw_text_c(154, "UNDER PAR - GREAT ROUND!", COL_YELLOW, 1);
    } else if (rel == 0) {
        draw_text_c(154, "EVEN PAR - FINE ROUND!", COL_YELLOW, 1);
    } else if (rel <= 9) {
        draw_text_c(154, "OVER PAR - KEEP SWINGING", COL_YELLOW, 1);
    } else {
        draw_text_c(154, "THE COURSE WINS TODAY", COL_YELLOW, 1);
    }
    draw_text_c(168, "DR MARCELO COELHO SILVA", COL_GREEN, 1);
    draw_text_c(180, "M OR FIRE - TITLE", COL_GREEN, 1);
    mirror_score();
    for (;;) {
        input = read_input();
        if ((input & MOVE_FIRE) && !(prev & MOVE_FIRE))
            return;
        prev = input;
        sfx_tick(1);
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
    *MC_SCOREB = (unsigned char)(PAR * NHOLES);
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
        play_round();
        card_screen();
    }
    return 0;
}
