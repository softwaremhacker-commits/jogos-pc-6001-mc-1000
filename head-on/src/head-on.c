/*
 * HEAD-ON MC-1000 - conversao homebrew para o CCE MC-1000
 * --------------------------------------------------------
 * Recriacao ORIGINAL, escrita do zero em C (z88dk, alvo +mc1000),
 * inspirada na mecanica classica da pista circular (Head-On,
 * AX-6, ASCII, 1982, PC-6001 Mode 1): dirigir por pistas
 * concentricas coletando todos os pontos da pista enquanto
 * carros vem em sentido contrario e ameacam colisao frontal;
 * trocar de pista e a unica defesa. Nenhuma ROM, codigo, arte
 * ou som do original foi copiado; desenhos, tabelas trigonometricas
 * e sons sao originais, feitos para o hardware do MC-1000.
 * Sequencia 10 do conjunto "Jogos PC 6001 - MC 1000".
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
 *    certo aqui: verde e a grama (fora e ilha central), azul e o
 *    asfalto da pista, amarelo sao o carro do jogador, as faixas
 *    tracejadas e as bordas, vermelho sao os carros contrarios.
 *    O CSS=1 (buff/ciano/magenta/laranja) tiraria o verde da
 *    grama e o azul do asfalto, as duas cores da cena.
 *  - Desenho incremental: a pista (asfalto, ilha, faixas, pontos)
 *    e desenhada uma vez por fase; a cada quadro so os carros sao
 *    apagados (save-under: bytes da VRAM sob cada carro guardados
 *    antes de desenhar e restaurados ao apagar) e redesenhados.
 *  - AY-3-8910 direto, reg7 reescrito a cada varredura da matriz.
 *  - Joystick 1 em paralelo a linha Y1 (sobe=I, desce=Q,
 *    esquerda=Y, direita=1, fogo=9). Quem comeca escolhe o modo:
 *    fogo = joystick (Q desce/para fora); M/espaco = teclado
 *    (Q para dentro, A para fora). Sem isso Q geraria sobe+desce
 *    e cancelaria.
 *  - IRQ propria de 368 Hz so contando ticks; movimento
 *    compensado por dt (passos por quadro).
 *
 * Regras desta versao:
 *  - 4 pistas concentricas (elipses). O jogador gira num sentido,
 *    os carros contrarios no outro: todo encontro e frontal.
 *  - 48 pontos (12 por pista). Coletar todos avanca de fase
 *    (bonus 100 x fase). Ponto vale 10, ou 20 em turbo (fogo).
 *  - 3 vidas; colisao frontal perde uma e reposiciona os carros
 *    com invulnerabilidade breve. Vida extra a cada 5000 pontos.
 *  - Fases sobem o numero de carros contrarios (2, 3, 4, 4...)
 *    e a velocidade deles; eles tambem trocam de pista, as vezes
 *    mirando a pista do jogador.
 *
 * Controles: cima = pista de dentro, baixo = pista de fora,
 * fogo/M/espaco (segurado) = turbo.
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
#define CX          64
#define CY          103
#define NLANES      4
#define NDOTS       48          /* 12 por pista */
#define MAXENEMY    4
#define ANG_FULL    2048        /* 128 passos x 16 (ponto fixo) */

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
    {'V', {5,5,5,5,2}}, {'W', {5,5,5,7,5}}, {'X', {5,5,2,5,5}},
    {'Y', {5,5,2,2,2}}, {'Z', {7,1,2,4,7}},
    {'-', {0,0,7,0,0}}, {'!', {2,2,2,0,2}}, {':', {0,2,0,2,0}},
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

/* ------- geometria da pista (tabelas originais, geradas) ------- */
/* cosseno/seno de 128 passos, escala 127; passo 0 = leste,
 * 32 = sul, 64 = oeste, 96 = norte (sentido horario na tela) */
static const signed char cos128[128] = {
127,127,126,126,125,123,122,120,117,115,112,109,106,102,98,94,
90,85,81,76,71,65,60,54,49,43,37,31,25,19,12,6,
0,-6,-12,-19,-25,-31,-37,-43,-49,-54,-60,-65,-71,-76,-81,-85,
-90,-94,-98,-102,-106,-109,-112,-115,-117,-120,-122,-123,-125,-126,-126,-127,
-127,-127,-126,-126,-125,-123,-122,-120,-117,-115,-112,-109,-106,-102,-98,-94,
-90,-85,-81,-76,-71,-65,-60,-54,-49,-43,-37,-31,-25,-19,-12,-6,
0,6,12,19,25,31,37,43,49,54,60,65,71,76,81,85,
90,94,98,102,106,109,112,115,117,120,122,123,125,126,126,127
};
static const signed char sin128[128] = {
0,6,12,19,25,31,37,43,49,54,60,65,71,76,81,85,
90,94,98,102,106,109,112,115,117,120,122,123,125,126,126,127,
127,127,126,126,125,123,122,120,117,115,112,109,106,102,98,94,
90,85,81,76,71,65,60,54,49,43,37,31,25,19,12,6,
0,-6,-12,-19,-25,-31,-37,-43,-49,-54,-60,-65,-71,-76,-81,-85,
-90,-94,-98,-102,-106,-109,-112,-115,-117,-120,-122,-123,-125,-126,-126,-127,
-127,-127,-126,-126,-125,-123,-122,-120,-117,-115,-112,-109,-106,-102,-98,-94,
-90,-85,-81,-76,-71,-65,-60,-54,-49,-43,-37,-31,-25,-19,-12,-6
};
/* semilargura da elipse externa (rx61 ry85) e da ilha (rx21 ry33) */
static const unsigned char hw_outer[86] = {
61,61,61,61,61,61,61,61,61,61,61,60,60,60,60,60,
60,60,60,59,59,59,59,59,59,58,58,58,58,57,57,57,
57,56,56,56,55,55,55,54,54,53,53,53,52,52,51,51,
50,50,49,49,48,48,47,47,46,45,45,44,43,42,42,41,
40,39,38,38,37,36,35,34,32,31,30,29,27,26,24,23,
21,18,16,13,9,0
};
static const unsigned char hw_inner[34] = {
21,21,21,21,21,21,21,21,20,20,20,20,20,19,19,19,
18,18,18,17,17,16,16,15,14,14,13,12,11,10,9,7,
5,0
};
static const unsigned char lane_rx[NLANES] = {26, 36, 46, 56};
static const unsigned char lane_ry[NLANES] = {38, 52, 66, 80};
static const unsigned char div_rx[3] = {31, 41, 51};
static const unsigned char div_ry[3] = {45, 59, 73};
static const unsigned char dot_ang[12] = {
    0, 11, 21, 32, 43, 53, 64, 75, 85, 96, 107, 117
};

/* posicao na tela de um angulo (ponto fixo x16) e pista
 * (ponto fixo x256, 0..768), com interpolacao dos dois */
static void pos_from(int angle_fp, int lane_pos, int *ox, int *oy)
{
    int a = (angle_fp >> 4) & 127;
    int af = angle_fp & 15;
    int a2 = (a + 1) & 127;
    int c = cos128[a] + ((cos128[a2] - cos128[a]) * af) / 16;
    int s = sin128[a] + ((sin128[a2] - sin128[a]) * af) / 16;
    int lane = lane_pos >> 8;
    int lf = lane_pos & 255;
    int rx, ry;
    if (lane < 0) { lane = 0; lf = 0; }
    if (lane > 3) { lane = 3; lf = 0; }
    rx = lane_rx[lane];
    ry = lane_ry[lane];
    if (lane < 3) {
        rx += (10 * lf) / 256;
        ry += (14 * lf) / 256;
    }
    *ox = CX + (rx * c) / 127;
    *oy = CY + (ry * s) / 127;
}

static int ang_diff(int a, int b)
{
    int d = a - b;
    if (d < 0) d = -d;
    d &= (ANG_FULL - 1);
    if (d > ANG_FULL / 2) d = ANG_FULL - d;
    return d;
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
 * Canal A: efeitos e ronco do motor. Ruido no canal C: batida.
 * Mixer 0x5C: IOA saida (bit6=1), IOB entrada (bit7=0), tom A
 * ligado, tons B/C desligados, ruido so no C. A varredura da
 * matriz reescreve este mesmo valor no reg7. */
static int sfx_frames;
static int sfx_kind; /*1 ponto 2 batida 3 fase 4 pista 5 extra*/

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
    sfx_frames = (kind == 1) ? 6 : (kind == 2) ? 30 :
                 (kind == 3) ? 45 : (kind == 4) ? 5 : 36;
}

static void sfx_tick(int dt, int engine_period)
{
    if (sfx_frames > 0) {
        sfx_frames -= dt;
        if (sfx_frames <= 0) {
            ay_noise(16, 0);
        } else if (sfx_kind == 1) {
            ay_tone(0, 120, 11);                    /* ponto */
            return;
        } else if (sfx_kind == 2) {
            ay_noise(10, 13);                       /* batida */
            ay_tone(0, 500 + (30 - sfx_frames) * 10, 10);
            return;
        } else if (sfx_kind == 3) {
            ay_tone(0, 255 - ((45 - sfx_frames) / 9) * 36, 11);
            return;
        } else if (sfx_kind == 4) {
            ay_tone(0, 300, 7);                     /* troca de pista */
            return;
        } else {
            ay_tone(0, 191 - ((36 - sfx_frames) / 9) * 32, 11);
            return;
        }
    }
    if (engine_period > 0)                          /* motor */
        ay_tone(0, engine_period, 5);
    else
        ay_tone(0, 0, 0);
}

/* ---------------- estado exposto (smoke test le pelo .map) ------- */
unsigned int score;
int lives;
int phase;
int dots_left;
int dots_collected;
int enemy_count;
int crashes;
int game_state;                 /* 0 titulo 1 jogando 2 fim */
int player_lane;                /* pista alvo 0..3 (0 = interna) */
int player_lane_pos;            /* pista em ponto fixo x256 */
int player_angle_fp;            /* angulo em ponto fixo x16 */
int player_x, player_y;
int turbo_on;
int enemy_angle_fp[MAXENEMY];
int enemy_lane_pos[MAXENEMY];
int enemy_lane[MAXENEMY];

static unsigned int hi_score;
static unsigned int next_extra;
static int frame_no;
static int invuln;
static int lane_cooldown;
static int prev_input;
static unsigned int rng_state;
static int enemy_speed[MAXENEMY];
static int enemy_timer[MAXENEMY];
static int enemy_x[MAXENEMY], enemy_y[MAXENEMY];
static unsigned char dot_on[NDOTS];
static unsigned char dot_x[NDOTS], dot_y[NDOTS];

static unsigned int rand16(void)
{
    rng_state ^= rng_state << 7;
    rng_state ^= rng_state >> 9;
    rng_state ^= rng_state << 8;
    return rng_state;
}

/* save-under: caixa 14x14 por carro (jogador + 4 contrarios) */
#define NSAVE 5
static unsigned char save_buf[NSAVE][56];
static unsigned char save_bx[NSAVE], save_y[NSAVE], save_on[NSAVE];

static void save_under(int slot, int x, int y)
{
    int bx = (x - 7) >> 2, r;
    unsigned char *dst = save_buf[slot];
    const unsigned char *src;
    if (bx < 0) bx = 0;
    if (bx > 28) bx = 28;
    save_bx[slot] = (unsigned char)bx;
    save_y[slot] = (unsigned char)(y - 7);
    save_on[slot] = 1;
    src = (const unsigned char *)(0x8000 + (y - 7) * 32 + bx);
    for (r = 0; r < 14; r++, src += 32, dst += 4)
        memcpy(dst, src, 4);
}

static void restore_under(int slot)
{
    int r;
    unsigned char *dst;
    const unsigned char *src = save_buf[slot];
    if (!save_on[slot])
        return;
    save_on[slot] = 0;
    dst = (unsigned char *)(0x8000 + save_y[slot] * 32 + save_bx[slot]);
    for (r = 0; r < 14; r++, dst += 32, src += 4)
        memcpy(dst, src, 4);
}

static void erase_cars(void)
{
    int i;
    for (i = 0; i < NSAVE; i++)
        restore_under(i);
}

static void mirror_score(void)
{
    *(volatile unsigned char *)0x0123 =
        (unsigned char)(score / 10 > 255 ? 255 : score / 10);
    *(volatile unsigned char *)0x0124 =
        (unsigned char)(hi_score / 10 > 255 ? 255 : hi_score / 10);
}

static int hud_score, hud_lives, hud_phase, hud_dots;

static void draw_hud(int force)
{
    int i;
    if (force) {
        rect_fast(0, 0, 128, HUD_H, COL_BLUE);
        rect_fast(0, HUD_H - 1, 128, 1, COL_YELLOW);
        draw_text(2, 1, "PONTOS", COL_GREEN, 1);
        draw_text(2, 7, "FALTAM", COL_GREEN, 1);
        draw_text(62, 1, "VIDAS", COL_GREEN, 1);
        draw_text(62, 7, "FASE", COL_GREEN, 1);
        hud_score = hud_lives = hud_phase = hud_dots = -1;
    }
    if ((int)score != hud_score) {
        hud_score = (int)score;
        rect_fast(28, 1, 20, 5, COL_BLUE);
        draw_num(28, 1, score, 5, COL_YELLOW);
        mirror_score();
    }
    if (dots_left != hud_dots) {
        hud_dots = dots_left;
        rect_fast(28, 7, 12, 5, COL_BLUE);
        draw_num(28, 7, (unsigned int)dots_left, 2, COL_YELLOW);
    }
    if (lives != hud_lives) {
        hud_lives = lives;
        rect_fast(86, 1, 24, 6, COL_BLUE);
        for (i = 0; i < lives && i < 4; i++) {
            rect_fast(86 + i * 6, 1, 4, 2, COL_YELLOW);
            rect_fast(86 + i * 6, 3, 4, 2, COL_RED);
        }
    }
    if (phase != hud_phase) {
        hud_phase = phase;
        rect_fast(82, 7, 12, 5, COL_BLUE);
        draw_num(82, 7, (unsigned int)phase, 2, COL_YELLOW);
    }
}

/* um ponto da pista: 3x3 verde com centro amarelo sobre o asfalto */
static void draw_dot(int i)
{
    rect_fast(dot_x[i] - 1, dot_y[i] - 1, 3, 3, COL_GREEN);
    plot(dot_x[i], dot_y[i], COL_YELLOW);
}

static void erase_dot(int i)
{
    rect_fast(dot_x[i] - 1, dot_y[i] - 1, 3, 3, COL_BLUE);
}

/* pista inteira: so na troca de fase (transicao) */
static void draw_track(void)
{
    int dy, a, i, x, y;
    draw_hud(1);
    rect_fast(0, HUD_H, 128, 192 - HUD_H, COL_GREEN);   /* grama */
    for (dy = -85; dy <= 85; dy++) {                    /* asfalto */
        int hw = hw_outer[dy < 0 ? -dy : dy];
        if (hw > 0)
            rect_fast(CX - hw, CY + dy, hw * 2 + 1, 1, COL_BLUE);
    }
    for (dy = -33; dy <= 33; dy++) {                    /* ilha */
        int hw = hw_inner[dy < 0 ? -dy : dy];
        if (hw > 0)
            rect_fast(CX - hw, CY + dy, hw * 2 + 1, 1, COL_GREEN);
    }
    /* bordas tracejadas amarela (fora) e vermelha (ilha) */
    for (a = 0; a < 128; a += 2) {
        if ((a & 3) == 0) {
            x = CX + (60 * cos128[a]) / 127;
            y = CY + (84 * sin128[a]) / 127;
            rect_fast(x - 1, y - 1, 2, 2, COL_YELLOW);
            x = CX + (22 * cos128[a]) / 127;
            y = CY + (34 * sin128[a]) / 127;
            rect_fast(x - 1, y - 1, 2, 2, COL_RED);
        }
    }
    /* faixas divisorias tracejadas entre as pistas */
    for (i = 0; i < 3; i++)
        for (a = 0; a < 128; a += 2)
            if ((a & 3) == 0) {
                x = CX + (div_rx[i] * cos128[a]) / 127;
                y = CY + (div_ry[i] * sin128[a]) / 127;
                rect_fast(x, y, 2, 1, COL_YELLOW);
            }
    /* linha de largada quadriculada no sul (angulo 32) */
    for (i = 0; i < 5; i++) {
        rect_fast(61 + (i & 1) * 3, 163 + i * 4, 3, 4, COL_YELLOW);
        rect_fast(61 + ((i + 1) & 1) * 3, 163 + i * 4, 3, 4, COL_BLUE);
    }
    /* bandeira quadriculada na ilha */
    for (i = 0; i < 8; i++) {
        rect_fast(48 + i * 4, 94, 4, 4,
                  (i & 1) ? COL_YELLOW : COL_BLUE);
        rect_fast(48 + i * 4, 98, 4, 4,
                  (i & 1) ? COL_BLUE : COL_YELLOW);
    }
    draw_text_c(106, "HEAD ON", COL_YELLOW, 1);
    for (i = 0; i < NDOTS; i++)
        if (dot_on[i])
            draw_dot(i);
}

/* carro original: corpo, cabine, faixa e rodas; orientacao em
 * 3 poses (horizontal, vertical, diagonal) conforme o angulo */
static void draw_car(int x, int y, int angle_fp,
                     unsigned char body, unsigned char cabin,
                     unsigned char stripe)
{
    int a = (angle_fp >> 4) & 127;
    int diag = 0;
    if (a >= 10 && a <= 22) diag = 1;
    if (a >= 42 && a <= 54) diag = 1;
    if (a >= 74 && a <= 86) diag = 1;
    if (a >= 106 && a <= 118) diag = 1;
    if (diag) {
        rect_fast(x - 4, y - 4, 9, 9, body);
        rect_fast(x - 2, y - 2, 5, 5, cabin);
        plot(x - 4, y - 4, COL_BLUE);
        plot(x + 4, y - 4, COL_BLUE);
        plot(x - 4, y + 4, COL_BLUE);
        plot(x + 4, y + 4, COL_BLUE);
        plot(x, y, stripe);
    } else if ((a >= 16 && a <= 48) || (a >= 80 && a <= 112)) {
        rect_fast(x - 6, y - 3, 12, 7, body);       /* horizontal */
        rect_fast(x - 3, y - 2, 6, 5, cabin);
        rect_fast(x - 6, y, 12, 1, stripe);
        rect_fast(x - 5, y - 4, 3, 1, COL_BLUE);
        rect_fast(x + 2, y - 4, 3, 1, COL_BLUE);
        rect_fast(x - 5, y + 4, 3, 1, COL_BLUE);
        rect_fast(x + 2, y + 4, 3, 1, COL_BLUE);
    } else {
        rect_fast(x - 3, y - 6, 7, 12, body);       /* vertical */
        rect_fast(x - 2, y - 3, 5, 6, cabin);
        rect_fast(x, y - 6, 1, 12, stripe);
        rect_fast(x - 4, y - 5, 1, 3, COL_BLUE);
        rect_fast(x + 4, y - 5, 1, 3, COL_BLUE);
        rect_fast(x - 4, y + 2, 1, 3, COL_BLUE);
        rect_fast(x + 4, y + 2, 1, 3, COL_BLUE);
    }
}

static void draw_cars(void)
{
    int i;
    pos_from(player_angle_fp, player_lane_pos, &player_x, &player_y);
    if (invuln <= 0 || ((frame_no >> 2) & 1) == 0) {
        save_under(0, player_x, player_y);
        draw_car(player_x, player_y, player_angle_fp,
                 COL_YELLOW, COL_BLUE, COL_RED);
    }
    for (i = 0; i < enemy_count; i++) {
        pos_from(enemy_angle_fp[i], enemy_lane_pos[i],
                 &enemy_x[i], &enemy_y[i]);
        save_under(i + 1, enemy_x[i], enemy_y[i]);
        draw_car(enemy_x[i], enemy_y[i], enemy_angle_fp[i],
                 COL_RED, COL_YELLOW, COL_BLUE);
    }
}

/* reposiciona jogador (sul) e contrarios (longe dele) */
static void reset_cars(void)
{
    static const unsigned char spawn_ang[MAXENEMY] = {96, 64, 0, 112};
    static const unsigned char spawn_lane[MAXENEMY] = {1, 3, 0, 2};
    int i;
    player_angle_fp = 32 * 16;
    player_lane = 2;
    player_lane_pos = 2 * 256;
    turbo_on = 0;
    for (i = 0; i < MAXENEMY; i++) {
        enemy_angle_fp[i] = spawn_ang[i] * 16;
        enemy_lane[i] = spawn_lane[i];
        enemy_lane_pos[i] = spawn_lane[i] * 256;
        enemy_timer[i] = 200 + i * 110;
    }
    lane_cooldown = 0;
}

static void setup_phase(void)
{
    int i, lane, x, y;
    enemy_count = phase + 1;
    if (enemy_count > MAXENEMY) enemy_count = MAXENEMY;
    for (i = 0; i < MAXENEMY; i++) {
        enemy_speed[i] = 4 + phase + (i & 1);
        if (enemy_speed[i] > 10) enemy_speed[i] = 10;
    }
    dots_left = NDOTS;
    for (lane = 0; lane < NLANES; lane++)
        for (i = 0; i < 12; i++) {
            int idx = lane * 12 + i;
            int ang = (dot_ang[i] + lane * 3) & 127;
            dot_on[idx] = 1;
            pos_from(ang * 16, lane * 256, &x, &y);
            dot_x[idx] = (unsigned char)x;
            dot_y[idx] = (unsigned char)y;
        }
    reset_cars();
    invuln = 60;
}

static void add_score(unsigned int pts)
{
    score += pts;
    if (score >= next_extra) {
        next_extra += 5000;
        if (lives < 5) {
            lives++;
            sfx_start(5);
        }
    }
}

/* explosao original: aneis de retangulos vermelho/amarelo */
static void draw_explosion(int x, int y, int r)
{
    rect_fast(x - r, y - 1, r * 2 + 1, 3, COL_RED);
    rect_fast(x - 1, y - r, 3, r * 2 + 1, COL_RED);
    rect_fast(x - r + 2, y - r + 2, 3, 3, COL_YELLOW);
    rect_fast(x + r - 4, y - r + 2, 3, 3, COL_YELLOW);
    rect_fast(x - r + 2, y + r - 4, 3, 3, COL_YELLOW);
    rect_fast(x + r - 4, y + r - 4, 3, 3, COL_YELLOW);
    rect_fast(x - 2, y - 2, 5, 5, COL_YELLOW);
}

/* espera com a cena parada (batida / troca de fase), ~frames */
static void freeze_frames(int frames)
{
    int i;
    for (i = 0; i < frames; i++) {
        sfx_tick(1, 0);
        frame_wait();
        frame_no++;
    }
}

/* move uma pista em direcao ao alvo (passo por quadro) */
static int approach_lane(int pos, int target_lane, int step)
{
    int target = target_lane * 256;
    if (pos < target) {
        pos += step;
        if (pos > target) pos = target;
    } else if (pos > target) {
        pos -= step;
        if (pos < target) pos = target;
    }
    return pos;
}

static int play_game(void)
{
    unsigned int last_tick = ticks;
    score = 0;
    lives = 3;
    phase = 1;
    dots_collected = 0;
    crashes = 0;
    next_extra = 5000;
    rng_state = (unsigned int)(ticks | 1);
    game_state = 1;
    setup_phase();
    erase_cars();
    draw_track();
    draw_cars();
    prev_input = 0xFFFF;
    for (;;) {
        int input = read_input();
        int dt, i, crashed, phase_done;
        unsigned int now = ticks;
        dt = (int)(now - last_tick) / 12;
        last_tick = now;
        if (dt < 1) dt = 1;
        if (dt > 3) dt = 3;

        /* troca de pista: cima = dentro, baixo = fora */
        if (lane_cooldown > 0) lane_cooldown -= dt;
        if (lane_cooldown <= 0) {
            if ((input & MOVE_UP) && player_lane > 0) {
                player_lane--;
                lane_cooldown = 11;
                sfx_start(4);
            } else if ((input & MOVE_DOWN) && player_lane < 3) {
                player_lane++;
                lane_cooldown = 11;
                sfx_start(4);
            }
        }
        turbo_on = (input & MOVE_FIRE) != 0;
        prev_input = input;

        /* avanco: jogador num sentido, contrarios no outro */
        player_angle_fp += (turbo_on ? 16 : 10) * dt;
        player_angle_fp &= (ANG_FULL - 1);
        player_lane_pos = approach_lane(player_lane_pos, player_lane,
                                        26 * dt);
        for (i = 0; i < enemy_count; i++) {
            enemy_angle_fp[i] -= enemy_speed[i] * dt;
            enemy_angle_fp[i] &= (ANG_FULL - 1);
            enemy_lane_pos[i] = approach_lane(enemy_lane_pos[i],
                                              enemy_lane[i], 13 * dt);
            /* troca de pista do contrario: as vezes mira o jogador */
            enemy_timer[i] -= dt;
            if (enemy_timer[i] <= 0) {
                enemy_timer[i] = 170 + (int)(rand16() % 190);
                if ((rand16() & 1) && enemy_lane[i] != player_lane) {
                    if (enemy_lane[i] < player_lane)
                        enemy_lane[i]++;
                    else
                        enemy_lane[i]--;
                } else if (rand16() & 1) {
                    if (enemy_lane[i] < 3) enemy_lane[i]++;
                } else {
                    if (enemy_lane[i] > 0) enemy_lane[i]--;
                }
            }
        }
        if (invuln > 0) invuln -= dt;

        erase_cars();

        /* coleta de pontos na pista atual */
        phase_done = 0;
        for (i = 0; i < NDOTS; i++) {
            int lane, ang, dl;
            if (!dot_on[i])
                continue;
            lane = i / 12;
            dl = player_lane_pos - lane * 256;
            if (dl < 0) dl = -dl;
            if (dl > 110)
                continue;
            ang = ((dot_ang[i % 12] + lane * 3) & 127) * 16;
            if (ang_diff(player_angle_fp, ang) < 30) {
                dot_on[i] = 0;
                erase_dot(i);
                dots_left--;
                dots_collected++;
                add_score(turbo_on ? 20 : 10);
                if (sfx_frames <= 0)
                    sfx_start(1);
                if (dots_left <= 0)
                    phase_done = 1;
            }
        }

        /* colisao frontal: mesma pista e angulos encostando.
         * A janela angular encolhe nas pistas de fora, onde o
         * mesmo angulo vale mais pixels, mantendo ~8 px. */
        crashed = 0;
        if (invuln <= 0 && !phase_done) {
            for (i = 0; i < enemy_count; i++) {
                int dl = player_lane_pos - enemy_lane_pos[i];
                int thr;
                if (dl < 0) dl = -dl;
                if (dl > 120)
                    continue;
                thr = 74 - ((player_lane_pos >> 8) * 12);
                if (ang_diff(player_angle_fp, enemy_angle_fp[i]) < thr)
                    crashed = 1;
            }
        }

        draw_cars();
        draw_hud(0);

        if (phase_done) {
            add_score((unsigned int)phase * 100);
            phase++;
            sfx_start(3);
            draw_hud(0);
            rect_fast(34, 88, 60, 26, COL_BLUE);
            rect_fast(36, 90, 56, 22, COL_GREEN);
            draw_text_c(94, "FASE", COL_YELLOW, 2);
            draw_num(82, 94, (unsigned int)phase, 2, COL_YELLOW);
            freeze_frames(55);
            setup_phase();
            erase_cars();
            draw_track();
            draw_cars();
            last_tick = ticks;
            continue;
        }
        if (crashed) {
            crashes++;
            lives--;
            sfx_start(2);
            erase_cars();
            pos_from(player_angle_fp, player_lane_pos,
                     &player_x, &player_y);
            draw_explosion(player_x, player_y, 9);
            draw_hud(0);
            freeze_frames(50);
            if (lives <= 0) {
                game_state = 2;
                sound_off();
                return 0;
            }
            reset_cars();
            invuln = 90;
            erase_cars();
            draw_track();
            draw_cars();
            last_tick = ticks;
            continue;
        }
        sfx_tick(dt, turbo_on ? 190 : 300);
        frame_wait();
        frame_no++;
    }
}

/* ---------------- titulo e fim de jogo -------------------------- */
static void draw_banner_title(void)
{
    rect_fast(22, 76, 84, 54, COL_BLUE);
    rect_fast(24, 78, 80, 50, COL_GREEN);
    draw_text_c(82, "HEAD-ON", COL_RED, 2);
    draw_text_c(80, "HEAD-ON", COL_YELLOW, 2);
    draw_text_c(96, "Q DENTRO  A FORA", COL_YELLOW, 1);
    draw_text_c(104, "FOGO TURBO", COL_YELLOW, 1);
    draw_text_c(114, "MARCELO COELHO SILVA", COL_YELLOW, 1);
}

static void title_screen(void)
{
    int input, prev = 0xFFFF, i;
    game_state = 0;
    score = 0; lives = 3; phase = 1;
    setup_phase();
    erase_cars();
    draw_track();
    draw_banner_title();
    for (;;) {
        input = read_input();
        if ((input & MOVE_FIRE) && !(prev & MOVE_FIRE)) {
            control_joystick_mode = input_fire_joy && !input_fire_key;
            sound_off();
            return;
        }
        prev = input;
        /* demonstracao: carros girando em sentidos contrarios */
        player_angle_fp += 8;
        player_angle_fp &= (ANG_FULL - 1);
        for (i = 0; i < enemy_count; i++) {
            enemy_angle_fp[i] -= 6;
            enemy_angle_fp[i] &= (ANG_FULL - 1);
        }
        invuln = 0;
        erase_cars();
        draw_cars();
        if ((frame_no & 15) == 0) {
            rect_fast(14, 184, 100, 7, COL_GREEN);
            if ((frame_no >> 4) & 1)
                draw_text_c(185, "M TECLADO - FOGO JOYSTICK",
                            COL_YELLOW, 1);
        }
        frame_wait();
        frame_no++;
    }
}

static void game_over_screen(void)
{
    int input, prev = 0xFFFF;
    rect_fast(22, 76, 84, 54, COL_BLUE);
    rect_fast(24, 78, 80, 50, COL_GREEN);
    draw_text_c(82, "FIM DE JOGO", COL_RED, 1);
    draw_text_c(80, "FIM DE JOGO", COL_YELLOW, 1);
    draw_text(34, 94, "PONTOS", COL_YELLOW, 1);
    draw_num(62, 94, score, 5, COL_YELLOW);
    draw_text(34, 102, "FASE", COL_YELLOW, 1);
    draw_num(62, 102, (unsigned int)phase, 2, COL_YELLOW);
    draw_text(34, 110, "RECORDE", COL_YELLOW, 1);
    draw_num(62, 110, hi_score, 5, COL_YELLOW);
    draw_text_c(120, "FOGO VOLTA", COL_YELLOW, 1);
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
