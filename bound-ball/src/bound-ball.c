/*
 * BOUND BALL MC-1000 - conversao homebrew para o CCE MC-1000
 * -----------------------------------------------------------
 * Recriacao ORIGINAL, escrita do zero em C (z88dk, alvo +mc1000),
 * inspirada na mecanica classica da bola quicando (Bound Ball,
 * Mycom BASIC 1988, PC-6001 Mode 1 Page 2): a bola quica sem
 * parar em plataformas e pinos, com gravidade e rebotes, e o
 * jogador a guia no ar ate a porta de saida, coletando todas as
 * estrelas da fase e evitando espinhos e quedas. Nenhum codigo,
 * grafico, fase ou som do original foi copiado; fases (8, uma
 * tela cada), desenhos e sons sao originais, feitos para o
 * hardware do MC-1000. Sequencia 12 do conjunto "Jogos PC 6001 -
 * MC 1000", pedido de Marcelo Coelho Silva em 2026-12-18.
 * Preparado pelo Dr. Marcelo Coelho Silva, advogado OAB-ES 28266.
 *
 * Motor reaproveitado dos portes anteriores (Freeway/H.E.R.O./
 * Pitfall! MC-1000, provados no MAME4droid do Marcelo):
 *  - Modo de jogo do MC-1000: fita principal -subtype=gaming
 *    (TLOAD, origem 0x0100, entrada 0x0200), pagina de variaveis
 *    0x0100-0x01FF reinicializada na partida, placar espelhado em
 *    MC_SCOREA/MC_SCOREB e IRQ da ROM NAO encadeada.
 *  - MC6847 em CG6: 128x192, 4 cores, VRAM em 0x8000, porta
 *    0x80 = 0x98 (CSS=0: verde/amarelo/azul/vermelho). CSS=0 e o
 *    certo aqui: azul e o fundo da arena, verde sao as
 *    plataformas, amarelo sao estrelas, porta e destaques e
 *    vermelho sao a bola, os pinos e os espinhos. O CSS=1 (buff/
 *    ciano/magenta/laranja) daria fundo magenta e tiraria o
 *    verde das plataformas e o azul da arena.
 *  - Desenho incremental: cena desenhada uma vez por fase (na
 *    transicao); dentro da fase so a bola (save-under), as
 *    plataformas moveis e o que muda (estrela coletada, porta
 *    que abre, plataforma fragil) sao apagados e redesenhados.
 *  - AY-3-8910 direto, reg7 reescrito a cada varredura da matriz.
 *  - Joystick 1 em paralelo a linha Y1 (sobe=I, desce=Q,
 *    esquerda=Y, direita=1, fogo=9). Quem comeca escolhe o modo:
 *    fogo = joystick (Q desce); M/espaco = teclado (Q flutua,
 *    A cai rapido, O/P lados, M/espaco flutua). Sem isso Q
 *    geraria sobe+desce e cancelaria.
 *  - IRQ propria de 368 Hz so contando ticks; movimento
 *    compensado por dt (passos de fisica por quadro). Fisica em
 *    ponto fixo 1/8 de pixel, 2 subpassos por quadro de 30 fps.
 *
 * Controles: esquerda/direita guiam a bola no ar; cima/fogo
 * segurados reduzem a gravidade (flutuar); baixo acelera a
 * queda e o rebote seguinte sai mais forte. A bola quica
 * sozinha ao tocar o topo de uma plataforma; pinos dao impulso
 * maior. Colete todas as estrelas para abrir a porta e entre
 * nela para passar de fase. Espinhos, queda e tempo esgotado
 * custam uma vida (3 vidas, 90 segundos por fase).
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

#define HUD_H       14
#define BALL_W      8
#define NLEVELS     8
#define MAX_PLAT    8
#define MAX_PIN     6
#define MAX_ITEM    6
#define MAX_SPIKE   4
#define AY_MIXER    0x5C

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
    {'B', {6,5,6,5,6}}, {'J', {7,1,1,5,2}},
    {'/', {1,1,2,4,4}}, {'>', {4,2,1,2,4}},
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
 * Canal A: efeitos. Ruido no canal C: morte/queda.
 * Mixer 0x5C: IOA saida (bit6=1), IOB entrada (bit7=0), tom A
 * ligado, tons B/C desligados, ruido so no C. A varredura da
 * matriz reescreve este mesmo valor no reg7. */
static int sfx_frames;
static int sfx_kind; /*1 rebote 2 estrela 3 morte 4 fase 5 pino 6 porta 7 vitoria*/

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
    if (kind == 1 && sfx_frames > 6)
        return;                     /* rebote nao corta efeito maior */
    sfx_kind = kind;
    sfx_frames = (kind == 1) ? 5 : (kind == 2) ? 24 :
                 (kind == 3) ? 40 : (kind == 4) ? 48 :
                 (kind == 5) ? 14 : (kind == 6) ? 32 : 72;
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
        ay_tone(0, 420 - sfx_frames * 40, 9);          /* rebote */
    } else if (sfx_kind == 2) {
        ay_tone(0, 191 - ((24 - sfx_frames) / 6) * 32, 11);
    } else if (sfx_kind == 3) {
        ay_tone(0, 120 + (40 - sfx_frames) * 16, 12);  /* morte */
        ay_noise(10, 8);
    } else if (sfx_kind == 4) {
        ay_tone(0, 255 - ((48 - sfx_frames) / 12) * 40, 11);
    } else if (sfx_kind == 5) {
        ay_tone(0, 340 - (14 - sfx_frames) * 18, 11);  /* pino */
    } else if (sfx_kind == 6) {
        ay_tone(0, 300 - ((32 - sfx_frames) / 8) * 45, 11);
    } else {
        ay_tone(0, 255 - ((72 - sfx_frames) / 12) * 32, 11);
    }
}

/* ---------------- fases originais (uma tela cada) ----------------
 * Plataforma: x, y (topo), largura, tipo, alcance.
 *   tipo 0 fixa, 1 movel horizontal, 2 fragil (some apos o
 *   rebote e volta depois de alguns segundos).
 * Pino/estrela: x, y do canto superior esquerdo (7x7).
 * Espinho: x, y (topo da plataforma onde nasce), largura.
 * Porta: canto superior esquerdo, 12x18, base sobre plataforma. */
struct plat_def { unsigned char x, y, w, type, range; };
struct pt_def { unsigned char x, y; };
struct spike_def { unsigned char x, y, w; };

static const struct plat_def level_plats[NLEVELS][MAX_PLAT] = {
    { {4,180,44,0,0}, {56,180,30,0,0}, {92,180,32,0,0},
      {16,140,36,0,0}, {64,112,36,0,0}, {20,84,36,0,0},
      {72,56,44,0,0}, {0,0,0,0,0} },
    { {4,180,36,0,0}, {88,180,36,0,0}, {44,146,32,1,20},
      {8,108,32,0,0}, {76,108,32,1,16}, {40,72,40,0,0},
      {88,44,32,0,0}, {0,0,0,0,0} },
    { {4,180,32,0,0}, {52,152,28,2,0}, {88,124,32,0,0},
      {48,96,28,2,0}, {8,68,32,0,0}, {64,44,52,0,0},
      {0,0,0,0,0}, {0,0,0,0,0} },
    { {88,180,36,0,0}, {52,148,32,0,0}, {8,116,32,0,0},
      {52,84,32,0,0}, {92,56,32,0,0}, {8,44,40,0,0},
      {0,0,0,0,0}, {0,0,0,0,0} },
    { {4,182,28,0,0}, {44,154,28,1,18}, {88,126,32,0,0},
      {44,98,28,2,0}, {8,70,28,1,20}, {72,46,48,0,0},
      {0,0,0,0,0}, {0,0,0,0,0} },
    { {4,182,40,0,0}, {84,182,40,0,0}, {44,138,40,0,0},
      {8,94,32,0,0}, {84,94,32,0,0}, {44,52,40,0,0},
      {0,0,0,0,0}, {0,0,0,0,0} },
    { {56,182,24,0,0}, {16,152,24,0,0}, {84,152,24,2,0},
      {48,120,24,1,24}, {12,88,24,0,0}, {88,88,24,0,0},
      {48,56,32,0,0}, {92,32,32,0,0} },
    { {4,182,30,0,0}, {50,156,26,1,20}, {92,128,32,0,0},
      {52,102,26,2,0}, {8,76,30,0,0}, {56,52,26,1,18},
      {92,32,32,0,0}, {0,0,0,0,0} }
};
static const unsigned char level_nplat[NLEVELS] =
    { 7, 7, 6, 6, 6, 6, 8, 7 };

static const struct pt_def level_pins[NLEVELS][MAX_PIN] = {
    { {100,164}, {0,0}, {0,0}, {0,0}, {0,0}, {0,0} },
    { {64,164}, {0,0}, {0,0}, {0,0}, {0,0}, {0,0} },
    { {16,164}, {0,0}, {0,0}, {0,0}, {0,0}, {0,0} },
    { {104,164}, {64,110}, {0,0}, {0,0}, {0,0}, {0,0} },
    { {12,166}, {104,142}, {0,0}, {0,0}, {0,0}, {0,0} },
    { {61,166}, {61,122}, {21,78}, {97,78}, {0,0}, {0,0} },
    { {61,166}, {21,104}, {0,0}, {0,0}, {0,0}, {0,0} },
    { {14,166}, {104,144}, {18,92}, {0,0}, {0,0}, {0,0} }
};
static const unsigned char level_npin[NLEVELS] =
    { 1, 1, 1, 2, 2, 4, 2, 3 };

static const struct pt_def level_items[NLEVELS][MAX_ITEM] = {
    { {28,124}, {78,96}, {36,68}, {0,0}, {0,0}, {0,0} },
    { {56,128}, {20,90}, {92,90}, {56,54}, {0,0}, {0,0} },
    { {62,134}, {100,106}, {58,78}, {20,50}, {84,26}, {0,0} },
    { {64,130}, {20,98}, {64,66}, {102,38}, {20,26}, {0,0} },
    { {54,136}, {100,108}, {54,80}, {18,52}, {88,28}, {0,0} },
    { {12,158}, {108,158}, {52,120}, {94,76}, {52,34}, {0,0} },
    { {24,134}, {92,134}, {56,102}, {20,70}, {96,70}, {58,38} },
    { {58,138}, {102,110}, {60,84}, {18,58}, {64,34}, {0,0} }
};
static const unsigned char level_nitem[NLEVELS] =
    { 3, 4, 5, 5, 5, 5, 6, 5 };

static const struct spike_def level_spikes[NLEVELS][MAX_SPIKE] = {
    { {58,180,10}, {0,0,0}, {0,0,0}, {0,0,0} },
    { {96,180,16}, {0,0,0}, {0,0,0}, {0,0,0} },
    { {24,180,10}, {0,0,0}, {0,0,0}, {0,0,0} },
    { {96,180,14}, {56,84,12}, {0,0,0}, {0,0,0} },
    { {92,126,12}, {76,46,12}, {0,0,0}, {0,0,0} },
    { {28,182,12}, {88,182,12}, {0,0,0}, {0,0,0} },
    { {70,182,8}, {0,0,0}, {0,0,0}, {0,0,0} },
    { {96,128,12}, {10,76,10}, {96,32,10}, {0,0,0} }
};
static const unsigned char level_nspike[NLEVELS] =
    { 1, 1, 1, 2, 2, 2, 1, 3 };

static const struct pt_def level_start[NLEVELS] = {
    {16,158}, {14,158}, {12,158}, {98,158},
    {10,160}, {30,160}, {60,160}, {12,160}
};
static const struct pt_def level_exit[NLEVELS] = {
    {100,38}, {104,26}, {102,26}, {14,26},
    {102,28}, {66,34}, {104,14}, {104,14}
};

/* ---------------- estado exposto (smoke test le pelo .map) ------- */
/* ball_x/ball_y/ball_vx/ball_vy em ponto fixo 1/8 de pixel */
int ball_x, ball_y;
int ball_vx, ball_vy;
int level_no;
unsigned int score;
int lives;
int time_sec;
int items_got;
int items_total;
int exit_open;
int bounces_count;
int pin_count;
int deaths_count;
int level_done_count;
int fragile_gone;
int moving_x;
int won_flag;

static unsigned int hi_score;
static int frame_no;
static int drawn_level;
static int invuln;
static int squash;
static int pin_cd;
static int item_taken[MAX_ITEM];
static int plat_cur_x[MAX_PLAT];
static int plat_timer[MAX_PLAT];  /* fragil: >0 some, <0 volta */
static int plat_gone[MAX_PLAT];
static int door_drawn_open;
static int ball_drawn_x, ball_drawn_y, ball_drawn_on;

/* save-under da bola: 4 bytes de largura x 8 linhas */
static unsigned char ball_buf[32];
static int save_bx, save_y, save_on;

static void save_under_ball(int x, int y)
{
    int bx = x >> 2, r;
    unsigned char *dst = ball_buf;
    const unsigned char *src;
    if (bx < 0) bx = 0;
    if (bx > 28) bx = 28;
    save_bx = bx;
    save_y = y;
    save_on = 1;
    src = (const unsigned char *)(0x8000 + y * 32 + bx);
    for (r = 0; r < BALL_W; r++, src += 32, dst += 4)
        memcpy(dst, src, 4);
}

static void restore_under_ball(void)
{
    int r;
    unsigned char *dst;
    const unsigned char *src = ball_buf;
    if (!save_on)
        return;
    save_on = 0;
    dst = (unsigned char *)(0x8000 + save_y * 32 + save_bx);
    for (r = 0; r < BALL_W; r++, dst += 32, src += 4)
        memcpy(dst, src, 4);
}

static void mirror_score(void)
{
    *(volatile unsigned char *)0x0123 =
        (unsigned char)(score / 100 > 255 ? 255 : score / 100);
    *(volatile unsigned char *)0x0124 =
        (unsigned char)(hi_score / 100 > 255 ? 255 : hi_score / 100);
}

static int hud_score, hud_lives, hud_time, hud_items, hud_level;

static void draw_hud(int force)
{
    int i;
    if (force) {
        rect_fast(0, 0, 128, HUD_H, COL_BLUE);
        rect_fast(0, HUD_H - 1, 128, 1, COL_GREEN);
        draw_text(2, 2, "PONTOS", COL_GREEN, 1);
        draw_text(2, 8, "TEMPO", COL_GREEN, 1);
        draw_text(62, 2, "VIDAS", COL_GREEN, 1);
        draw_text(62, 8, "ESTRELA", COL_GREEN, 1);
        draw_text(104, 2, "FASE", COL_GREEN, 1);
        hud_score = hud_lives = hud_time = hud_items = hud_level = -1;
    }
    if ((int)score != hud_score) {
        hud_score = (int)score;
        rect_fast(28, 2, 20, 5, COL_BLUE);
        draw_num(28, 2, score, 5, COL_YELLOW);
        mirror_score();
    }
    if (time_sec != hud_time) {
        hud_time = time_sec;
        rect_fast(28, 8, 20, 5, COL_BLUE);
        draw_num(28, 8, (unsigned int)time_sec, 3, COL_YELLOW);
    }
    if (lives != hud_lives) {
        hud_lives = lives;
        rect_fast(86, 1, 18, 6, COL_BLUE);
        for (i = 0; i < lives && i < 3; i++)
            rect_fast(86 + i * 6, 2, 4, 4, COL_RED);
    }
    if (items_got != hud_items) {
        hud_items = items_got;
        rect_fast(92, 8, 16, 5, COL_BLUE);
        draw_num(92, 8, (unsigned int)items_got, 1, COL_YELLOW);
        draw_text(96, 8, "/", COL_GREEN, 1);
        draw_num(100, 8, (unsigned int)items_total, 1, COL_YELLOW);
    }
    if (level_no != hud_level) {
        hud_level = level_no;
        rect_fast(108, 8, 16, 5, COL_BLUE);
        draw_num(108, 8, (unsigned int)(level_no + 1), 1, COL_YELLOW);
        draw_text(112, 8, "/", COL_GREEN, 1);
        draw_num(116, 8, NLEVELS, 1, COL_YELLOW);
    }
}

/* fundo da arena: azul com pontinhos verdes esparsos */
static void bg_rect(int x, int y, int w, int h)
{
    int px, py;
    rect_fast(x, y, w, h, COL_BLUE);
    /* so as posicoes dos pontinhos (varrer pixel a pixel e
     * lento demais no Z80: a cena levava segundos) */
    for (py = y + ((8 - y) & 15); py < y + h; py += 16)
        for (px = x + ((8 - x) & 15); px < x + w; px += 16)
            plot(px, py, COL_GREEN);
}

static void draw_platform(int i)
{
    const struct plat_def *p = &level_plats[level_no][i];
    int x = plat_cur_x[i];
    unsigned char top = COL_YELLOW;
    if (plat_gone[i])
        return;
    if (p->type == 2 && plat_timer[i] > 0)
        top = COL_RED;                  /* fragil rachando */
    rect_fast(x, p->y, p->w, 4, COL_GREEN);
    rect_fast(x, p->y, p->w, 1, top);
    rect_fast(x, p->y + 3, p->w, 1, COL_BLUE);
    if (p->type == 1) {                 /* movel: setas nas pontas */
        plot(x + 2, p->y + 1, COL_RED);
        plot(x + p->w - 3, p->y + 1, COL_RED);
    }
    if (p->type == 2) {                 /* fragil: rachaduras */
        plot(x + 4, p->y + 1, COL_BLUE);
        plot(x + p->w / 2, p->y + 2, COL_BLUE);
        plot(x + p->w - 5, p->y + 1, COL_BLUE);
    }
}

static void draw_pin(int i)
{
    const struct pt_def *p = &level_pins[level_no][i];
    rect_fast(p->x + 2, p->y, 3, 7, COL_RED);
    rect_fast(p->x, p->y + 2, 7, 3, COL_RED);
    rect_fast(p->x + 2, p->y + 2, 3, 3, COL_YELLOW);
}

static void draw_item(int i)
{
    const struct pt_def *p = &level_items[level_no][i];
    if (item_taken[i])
        return;
    plot(p->x + 3, p->y, COL_YELLOW);
    rect_fast(p->x + 2, p->y + 1, 3, 1, COL_YELLOW);
    rect_fast(p->x, p->y + 2, 7, 3, COL_YELLOW);
    rect_fast(p->x + 2, p->y + 5, 3, 1, COL_YELLOW);
    plot(p->x + 3, p->y + 6, COL_YELLOW);
    rect_fast(p->x + 2, p->y + 2, 3, 3, COL_RED);
}

static void draw_spikes(int i)
{
    const struct spike_def *s = &level_spikes[level_no][i];
    int x;
    for (x = s->x; x + 3 < s->x + s->w; x += 4) {
        plot(x + 1, s->y - 6, COL_RED);
        rect_fast(x + 1, s->y - 5, 2, 1, COL_RED);
        rect_fast(x, s->y - 4, 4, 4, COL_RED);
        plot(x + 1, s->y - 4, COL_YELLOW);
    }
}

static void draw_door(void)
{
    int x = level_exit[level_no].x;
    int y = level_exit[level_no].y;
    door_drawn_open = exit_open;
    rect_fast(x, y, 12, 18, COL_YELLOW);
    rect_fast(x + 2, y + 2, 8, 16, exit_open ? COL_GREEN : COL_RED);
    if (exit_open) {
        draw_text(x + 2, y + 6, ">", COL_YELLOW, 1);
        plot(x + 8, y + 9, COL_YELLOW);
    } else {
        rect_fast(x + 5, y + 7, 2, 4, COL_YELLOW);  /* cadeado */
    }
}

static void draw_ball(void)
{
    int x = ball_x >> 3;
    int y = ball_y >> 3;
    ball_drawn_x = x;
    ball_drawn_y = y;
    ball_drawn_on = 1;
    save_under_ball(x, y);
    if (invuln > 0 && (frame_no & 4))
        return;                         /* piscando: nao desenha */
    if (squash > 0) {                   /* achatada no rebote */
        rect_fast(x, y + 3, 8, 4, COL_RED);
        rect_fast(x + 1, y + 2, 6, 1, COL_RED);
        rect_fast(x + 2, y + 3, 2, 2, COL_YELLOW);
        return;
    }
    rect_fast(x + 2, y, 4, 1, COL_RED);
    rect_fast(x + 1, y + 1, 6, 1, COL_RED);
    rect_fast(x, y + 2, 8, 4, COL_RED);
    rect_fast(x + 1, y + 6, 6, 1, COL_RED);
    rect_fast(x + 2, y + 7, 4, 1, COL_RED);
    rect_fast(x + 2, y + 2, 2, 2, COL_YELLOW);  /* brilho */
    plot(x + 5, y + 5, COL_BLUE);
}

static void erase_ball(void)
{
    restore_under_ball();
    ball_drawn_on = 0;
}

/* cena inteira: so na troca de fase (transicao) */
static void draw_scene(void)
{
    int i;
    draw_hud(1);
    bg_rect(0, HUD_H, 128, 192 - HUD_H);
    rect_fast(0, HUD_H, 3, 192 - HUD_H, COL_GREEN);
    rect_fast(125, HUD_H, 3, 192 - HUD_H, COL_GREEN);
    for (i = 0; i < level_nplat[level_no]; i++)
        draw_platform(i);
    for (i = 0; i < level_npin[level_no]; i++)
        draw_pin(i);
    for (i = 0; i < level_nitem[level_no]; i++)
        draw_item(i);
    for (i = 0; i < level_nspike[level_no]; i++)
        draw_spikes(i);
    draw_door();
    draw_hud(0);
}

static void load_level(int keep_items)
{
    int i;
    drawn_level = level_no;
    items_total = level_nitem[level_no];
    if (!keep_items) {
        items_got = 0;
        for (i = 0; i < MAX_ITEM; i++)
            item_taken[i] = 0;
    }
    exit_open = items_got >= items_total;
    time_sec = 90;
    for (i = 0; i < MAX_PLAT; i++) {
        plat_cur_x[i] = level_plats[level_no][i].x;
        plat_timer[i] = 0;
        plat_gone[i] = 0;
    }
    fragile_gone = 0;
    moving_x = -1;
    for (i = 0; i < level_nplat[level_no]; i++)
        if (level_plats[level_no][i].type == 1) {
            moving_x = plat_cur_x[i];
            break;
        }
    ball_x = level_start[level_no].x << 3;
    ball_y = level_start[level_no].y << 3;
    ball_vx = 0;
    ball_vy = 0;
    pin_cd = 0;
    squash = 0;
    save_on = 0;
    ball_drawn_on = 0;
    draw_scene();
}

/* plataforma movel: posicao triangular a partir do quadro */
static int moving_pos(int i)
{
    const struct plat_def *p = &level_plats[level_no][i];
    int range = p->range;
    int ph;
    if (range <= 0)
        return p->x;
    ph = (frame_no + i * 37) % (range * 4);
    if (ph < range * 2)
        return p->x - range + ph / 2;
    return p->x + range - (ph - range * 2) / 2;
}

static int iabs(int v)
{
    return v < 0 ? -v : v;
}

/* um subpasso de fisica; devolve 0 segue, 1 morreu, 2 saiu */
static int physics_step(int input)
{
    int prev_x = ball_x >> 3;
    int prev_y = ball_y >> 3;
    int x, y, i, grav;

    if (input & MOVE_LEFT)
        ball_vx -= 1;
    if (input & MOVE_RIGHT)
        ball_vx += 1;
    if (!(input & (MOVE_LEFT | MOVE_RIGHT))) {
        if (ball_vx > 0)
            ball_vx -= 1;
        else if (ball_vx < 0)
            ball_vx += 1;
    }
    if (ball_vx > 12) ball_vx = 12;
    if (ball_vx < -12) ball_vx = -12;

    grav = 2;
    if (input & MOVE_DOWN)
        grav = 6;                       /* queda rapida */
    else if (input & (MOVE_UP | MOVE_FIRE))
        grav = 1;                       /* flutuar */
    ball_vy += grav;
    if (ball_vy > 48) ball_vy = 48;

    ball_x += ball_vx;
    ball_y += ball_vy;
    x = ball_x >> 3;
    y = ball_y >> 3;

    if (x < 3) {                        /* paredes rebatem */
        ball_x = 3 << 3;
        x = 3;
        if (ball_vx < 0)
            ball_vx = -ball_vx;
    }
    if (x > 117) {
        ball_x = 117 << 3;
        x = 117;
        if (ball_vx > 0)
            ball_vx = -ball_vx;
    }
    if (y < HUD_H) {
        ball_y = HUD_H << 3;
        y = HUD_H;
        if (ball_vy < 0)
            ball_vy = 8;
    }
    if (y > 192)
        return 1;                       /* caiu no vazio */

    /* plataformas: rebote no topo, batida embaixo */
    for (i = 0; i < level_nplat[level_no]; i++) {
        const struct plat_def *p = &level_plats[level_no][i];
        int px = plat_cur_x[i];
        if (plat_gone[i])
            continue;
        if (x + BALL_W - 1 < px || x > px + p->w - 1)
            continue;
        if (ball_vy > 0 && prev_y + BALL_W <= p->y + 2 &&
            y + BALL_W >= p->y) {
            ball_y = (p->y - BALL_W) << 3;
            y = p->y - BALL_W;
            if (input & MOVE_DOWN)
                ball_vy = -46;          /* rebote forte */
            else if (input & (MOVE_UP | MOVE_FIRE))
                ball_vy = -34;          /* rebote suave */
            else
                ball_vy = -40;
            squash = 3;
            bounces_count++;
            sfx_start(1);
            if (p->type == 2 && plat_timer[i] == 0) {
                plat_timer[i] = 12;     /* fragil vai sumir */
                draw_platform(i);
            }
        } else if (ball_vy < 0 && prev_y >= p->y + 4 &&
                   y < p->y + 4) {
            ball_y = (p->y + 4) << 3;
            y = p->y + 4;
            ball_vy = 10;
        }
    }

    /* pinos: impulso maior, empurrando para o lado do toque */
    if (pin_cd > 0)
        pin_cd--;
    for (i = 0; i < level_npin[level_no]; i++) {
        const struct pt_def *p = &level_pins[level_no][i];
        int dx = (x + 4) - (p->x + 3);
        int dy = (y + 4) - (p->y + 3);
        if (pin_cd == 0 && iabs(dx) < 7 && iabs(dy) < 7) {
            ball_vy = -54;
            if (dx > 0)
                ball_vx += 5;
            else if (dx < 0)
                ball_vx -= 5;
            if (ball_vx > 12) ball_vx = 12;
            if (ball_vx < -12) ball_vx = -12;
            pin_cd = 14;
            pin_count++;
            squash = 0;
            sfx_start(5);
        }
    }

    /* estrelas */
    for (i = 0; i < level_nitem[level_no]; i++) {
        const struct pt_def *p = &level_items[level_no][i];
        if (item_taken[i])
            continue;
        if (iabs((x + 4) - (p->x + 3)) < 8 &&
            iabs((y + 4) - (p->y + 3)) < 8) {
            item_taken[i] = 1;
            items_got++;
            score += 100;
            bg_rect(p->x, p->y, 7, 7);
            sfx_start(2);
            if (items_got >= items_total && !exit_open) {
                exit_open = 1;
                score += 250;
                draw_door();
                sfx_start(6);
            }
        }
    }

    /* espinhos */
    if (invuln == 0) {
        for (i = 0; i < level_nspike[level_no]; i++) {
            const struct spike_def *s = &level_spikes[level_no][i];
            if (x + BALL_W - 2 > s->x && x + 1 < s->x + s->w &&
                y + BALL_W > s->y - 5 && y < s->y)
                return 1;
        }
    }

    /* porta de saida */
    if (exit_open) {
        int ex = level_exit[level_no].x;
        int ey = level_exit[level_no].y;
        if (x + 4 > ex && x + 4 < ex + 12 &&
            y + 4 > ey && y + 4 < ey + 18)
            return 2;
    }
    (void)prev_x;
    return 0;
}

/* plataformas moveis e frageis, uma vez por quadro */
static void update_platforms(void)
{
    int i;
    for (i = 0; i < level_nplat[level_no]; i++) {
        const struct plat_def *p = &level_plats[level_no][i];
        if (p->type == 1) {
            int nx = moving_pos(i);
            if (nx != plat_cur_x[i]) {
                bg_rect(plat_cur_x[i], p->y, p->w, 4);
                plat_cur_x[i] = nx;
                draw_platform(i);
                if (moving_x >= 0)
                    moving_x = nx;
            }
        } else if (p->type == 2) {
            if (plat_timer[i] > 0) {
                plat_timer[i]--;
                if (plat_timer[i] == 0) {
                    plat_gone[i] = 1;
                    fragile_gone = 1;
                    plat_timer[i] = -150;   /* volta em 5 s */
                    bg_rect(plat_cur_x[i], p->y, p->w, 4);
                }
            } else if (plat_timer[i] < 0) {
                plat_timer[i]++;
                if (plat_timer[i] == 0) {
                    plat_gone[i] = 0;
                    fragile_gone = 0;
                    draw_platform(i);
                }
            }
        }
    }
}

static void death_animation(void)
{
    int i;
    sfx_start(3);
    for (i = 0; i < 36; i++) {
        erase_ball();
        if ((i & 6) < 3) {
            int x = ball_x >> 3;
            int y = ball_y >> 3;
            if (y > 180) y = 180;
            if (y < HUD_H) y = HUD_H;
            save_under_ball(x, y);
            rect_fast(x, y + 2, 8, 4, COL_YELLOW);
            rect_fast(x + 2, y, 4, 8, COL_YELLOW);
        }
        sfx_tick(1);
        frame_wait();
        frame_no++;
    }
    erase_ball();
    sound_off();
}

static int play_game(void)
{
    unsigned int last_ticks = ticks;
    unsigned int sec_ticks = ticks;

    score = 0;
    lives = 3;
    level_no = 0;
    bounces_count = 0;
    pin_count = 0;
    deaths_count = 0;
    level_done_count = 0;
    won_flag = 0;
    invuln = 0;
    load_level(0);

    while (lives > 0) {
        int input, dt, step, result = 0;
        unsigned int now = ticks;
        dt = (int)((now - last_ticks) / 12U);
        last_ticks = now;
        if (dt < 1) dt = 1;
        if (dt > 3) dt = 3;
        frame_no++;

        if (level_no != drawn_level)    /* transicao/poke externo */
            load_level(0);
        if (items_got >= items_total && !exit_open) {
            exit_open = 1;
            draw_door();
        }

        input = read_input();
        erase_ball();
        update_platforms();
        for (step = 0; step < dt * 2 && result == 0; step++)
            result = physics_step(input);
        if (invuln > 0)
            invuln -= dt;
        if (squash > 0)
            squash -= dt;

        if (now - sec_ticks >= 368U) {  /* relogio real */
            sec_ticks += 368U;
            time_sec--;
            if (time_sec <= 0 && result == 0)
                result = 1;             /* tempo esgotado */
        }

        if (result == 2) {              /* entrou na porta */
            level_done_count++;
            score += 500 + (unsigned int)time_sec * 5;
            draw_ball();
            draw_hud(0);
            sfx_start(level_no >= NLEVELS - 1 ? 7 : 4);
            {
                int i;
                for (i = 0; i < 56; i++) {
                    sfx_tick(1);
                    frame_wait();
                    frame_no++;
                }
            }
            sound_off();
            if (level_no >= NLEVELS - 1) {
                won_flag = 1;
                return 1;
            }
            level_no++;
            invuln = 0;
            load_level(0);
            last_ticks = ticks;
            sec_ticks = ticks;
            continue;
        }
        if (result == 1) {              /* morreu */
            deaths_count++;
            lives--;
            draw_hud(0);
            death_animation();
            if (lives <= 0)
                return 0;
            invuln = 90;
            load_level(1);              /* mantem estrelas da fase */
            last_ticks = ticks;
            sec_ticks = ticks;
            continue;
        }
        draw_ball();
        draw_hud(0);
        sfx_tick(dt);
        frame_wait();
    }
    return 0;
}

/* ---------------- titulo e fim de jogo -------------------------- */
static void draw_title(void)
{
    level_no = 0;
    score = 0; lives = 3; items_got = 0;
    load_level(0);
    rect_fast(14, 24, 100, 58, COL_GREEN);
    rect_fast(16, 26, 96, 54, COL_BLUE);
    draw_text_c(32, "BOUND", COL_RED, 3);
    draw_text_c(30, "BOUND", COL_YELLOW, 3);
    draw_text_c(50, "BALL", COL_RED, 3);
    draw_text_c(48, "BALL", COL_YELLOW, 3);
    draw_text_c(68, "MC-1000", COL_GREEN, 1);
    rect_fast(0, 128, 128, 50, COL_BLUE);
    draw_text_c(132, "COLETE AS ESTRELAS", COL_YELLOW, 1);
    draw_text_c(142, "E ENTRE NA PORTA", COL_YELLOW, 1);
    draw_text_c(154, "O P GUIA  Q FLUTUA  A CAI", COL_GREEN, 1);
    draw_text_c(164, "MARCELO COELHO SILVA", COL_YELLOW, 1);
    if (hi_score > 0) {
        draw_text(30, 174, "RECORDE", COL_GREEN, 1);
        draw_num(62, 174, hi_score, 5, COL_YELLOW);
    }
    ball_x = 60 << 3;
    ball_y = 96 << 3;
    ball_vx = 0;
    ball_vy = 0;
    invuln = 0;
    squash = 0;
    draw_ball();
}

static void title_screen(void)
{
    int input, prev = 0xFFFF;
    draw_title();
    for (;;) {
        input = read_input();
        if ((input & MOVE_FIRE) && !(prev & MOVE_FIRE)) {
            control_joystick_mode = input_fire_joy && !input_fire_key;
            return;
        }
        prev = input;
        /* bola de demonstracao quicando no painel */
        erase_ball();
        ball_vy += 2;
        ball_y += ball_vy;
        if (ball_y > (118 << 3)) {
            ball_y = 118 << 3;
            ball_vy = -40;
            squash = 3;
        }
        if (squash > 0)
            squash--;
        draw_ball();
        frame_wait();
        frame_no++;
        if ((frame_no & 15) == 0) {
            rect_fast(8, 182, 112, 7, COL_BLUE);
            if ((frame_no >> 4) & 1)
                draw_text_c(183, "M TECLADO - FOGO JOYSTICK",
                            COL_YELLOW, 1);
        }
    }
}

static void game_over_screen(int won)
{
    int input, prev = 0xFFFF;
    rect_fast(14, 52, 100, 84, COL_GREEN);
    rect_fast(16, 54, 96, 80, COL_BLUE);
    if (won) {
        draw_text_c(64, "VITORIA!", COL_RED, 2);
        draw_text_c(62, "VITORIA!", COL_YELLOW, 2);
    } else {
        draw_text_c(64, "FIM DE JOGO", COL_RED, 2);
        draw_text_c(62, "FIM DE JOGO", COL_YELLOW, 2);
    }
    draw_text(30, 86, "PONTOS", COL_GREEN, 1);
    draw_num(58, 86, score, 5, COL_YELLOW);
    draw_text(30, 96, "FASES", COL_GREEN, 1);
    draw_num(54, 96, (unsigned int)level_done_count, 1, COL_YELLOW);
    draw_text(30, 106, "RECORDE", COL_GREEN, 1);
    draw_num(62, 106, hi_score, 5, COL_YELLOW);
    if (score >= hi_score && score > 0)
        draw_text_c(118, "NOVO RECORDE!", COL_RED, 1);
    draw_text_c(126, "FOGO VOLTA", COL_GREEN, 1);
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
    int won;
    hi_score = 0;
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
        won = play_game();
        if (score > hi_score)
            hi_score = score;
        mirror_score();
        game_over_screen(won);
    }
    return 0;
}
