/*
 * CAR RACE MC-1000 - conversao homebrew para o CCE MC-1000
 * ---------------------------------------------------------
 * Implementacao ORIGINAL, escrita do zero em C (z88dk, alvo
 * +mc1000), recriando o genero da corrida de carros a partir
 * de descricoes publicas do Car Race (ASCII, AX-4, PC-6001
 * Mode 1, 1982): circuito com curvas, marchas manuais,
 * ultrapassagem de rivais em voltas contra o tempo. Nenhuma
 * ROM foi baixada e nenhum codigo, grafico ou som original
 * foi copiado; carros, pista e sons sao originais.
 * Credito: Preparado pelo Dr. Marcelo Coelho Silva, advogado
 * OAB-ES 28266. Sequencia 09 do conjunto "Jogos PC 6001 -
 * MC 1000", pedido de Marcelo em 2026-12-18.
 *
 * Diferente do Pro Racer (reta de 4 faixas): aqui a pista
 * CURVA (centro deslocado por tabela, deriva centrifuga,
 * grama que segura o carro), o volante e continuo, as
 * MARCHAS 1-4 sao manuais (fogo sobe, freio desce, teto de
 * velocidade por marcha, marcha alta engasga) e a corrida e
 * em CIRCUITO: 3 voltas de 1800 m, posicao de largada 12,
 * ultrapassar sobe posicao, completar volta da tempo.
 *
 * Motor reaproveitado dos portes anteriores (Freeway/
 * H.E.R.O./Pitfall!/Pro Racer MC-1000): modo de jogo
 * (gaming, TLOAD, pagina 0x0100-0x01FF reinicializada,
 * placar espelhado, IRQ da ROM nao encadeada), IRQ propria
 * de 368 Hz, matriz AY direta com reg7 reescrito a cada
 * varredura, modo de entrada escolhido por quem comeca
 * (Q e o "baixo" do joystick 1), desenho incremental com
 * save-under e dt compensado. A pista curva e desenhada
 * por rotina assembly propria, linha a linha na VRAM.
 *
 * Video CG6 128x192/4 cores, VRAM 0x8000, porta 0x80=0x98
 * (CSS=0: verde/amarelo/azul/vermelho). CSS=0 e o certo:
 * verde da grama, azul do asfalto e do HUD, amarelo das
 * zebras/faixa e de rivais, vermelho do carro do jogador,
 * das zebras alternadas e dos cones. CSS=1 (buff/ciano/
 * magenta/laranja) tiraria o verde e o vermelho.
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
#define HUD_H       28
#define PLAYER_Y    156
#define CAR_W       14
#define CAR_H       22
#define NRIVAL      5
#define NOBS        2
#define LAP_LEN     1800
#define AY_MIXER 0x5C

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
    {'G', {3,4,5,5,3}}, {'H', {5,5,7,5,5}}, {'J', {1,1,1,5,2}}, {'K', {5,6,4,6,5}}, {'I', {7,2,2,2,7}},
    {'L', {4,4,4,4,7}},
    {'M', {5,7,7,5,5}}, {'N', {5,7,7,7,5}}, {'O', {2,5,5,5,2}},
    {'P', {6,5,6,4,4}}, {'Q', {2,5,5,6,3}}, {'R', {6,5,6,5,5}},
    {'S', {3,4,2,1,6}}, {'T', {7,2,2,2,2}}, {'V', {5,5,5,5,2}}, {'W', {5,5,7,7,5}}, {'X', {5,2,2,2,5}}, {'Z', {7,1,2,4,7}}, {'Y', {5,5,2,2,2}}, {'-', {0,0,7,0,0}}, {'!', {2,2,2,0,2}}, {'U', {5,5,5,5,7}}, {':', {0,2,0,2,0}},
    {'<', {1,2,4,2,1}}, {'>', {4,2,1,2,4}}, {'/', {1,1,2,4,4}},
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
 * Canal A: efeitos. Ruido no canal C: respingo/queda.
 * Mixer 0x5C: IOA saida (bit6=1), IOB entrada (bit7=0), tom A
 * ligado, tons B/C desligados, ruido so no C. A varredura da
 * matriz reescreve este mesmo valor no reg7. */

static int sfx_frames;
static int sfx_kind; /*1 ultrapassagem 2 volta 3 marcha 4 batida 5 obstaculo 6 oleo 7 vitoria*/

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
    sfx_frames = (kind == 1) ? 10 : (kind == 2) ? 36 :
                 (kind == 3) ? 16 : (kind == 4) ? 40 :
                 (kind == 5) ? 8 : (kind == 6) ? 22 : 60;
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
        ay_tone(0, 60 + sfx_frames * 18, 10);          /* pulo */
    } else if (sfx_kind == 2) {
        ay_tone(0, 191 - ((36 - sfx_frames) / 9) * 32, 11);
    } else if (sfx_kind == 3) {
        ay_tone(0, 300 - sfx_frames * 8, 11);          /* tombo */
    } else if (sfx_kind == 4) {
        ay_tone(0, 100 + (40 - sfx_frames) * 14, 12);  /* morte */
    } else if (sfx_kind == 5) {
        ay_tone(0, 700, 12);                           /* tronco */
    } else if (sfx_kind == 6) {
        ay_noise(8, 12);                               /* respingo */
        ay_tone(0, 400, 6);
    } else {
        ay_tone(0, 255 - ((60 - sfx_frames) / 12) * 40, 11);
    }
}


/* ---------------- estado exposto (smoke test le pelo .map) ------- */
int player_x;
int speed;                      /* 0..16 (HUD mostra x18 km/h) */
int gear;                       /* marcha manual 1..4 */
int lap;                        /* volta atual 1..3 */
int position;                   /* posicao na corrida 12..1 */
int curve_val;                  /* curva a frente: -14..14 */
int offroad;                    /* 1 = fora da pista (grama) */
int won;                        /* 1 = completou as 3 voltas */
unsigned int score;
int lives, time_sec;
unsigned int distance_m;
int lap_dist_m;
int overtakes, crashes;
int invuln_frames;
int scroll_off;
int rival_rel[NRIVAL], rival_y[NRIVAL], rival_on[NRIVAL];
int rival_speed[NRIVAL];
int obs_rel[NOBS], obs_y[NOBS], obs_on[NOBS], obs_type[NOBS];

static unsigned int hi_score;
static int frame_no, clip_top, player_draw_y;
static int decor_bottom = 192;
static int scroll_acc, dist_acc, drift_acc;
static int accel_timer, brake_timer, coast_timer, offroad_timer;
static int spawn_timer, obs_timer, banner_timer, decor_dirty;
static unsigned int rng_state;
static int rival_acc[NRIVAL], rival_passed[NRIVAL], obs_acc[NOBS];

/* Deslocamento do centro da pista ao longo do circuito (tabela
 * original de 64 pontos, amplitude 24 px, periodo de 1024 px de
 * rolagem): e ela que desenha as curvas em S do circuito. */
const signed char off_tab[64] = {
    0,2,5,7,9,11,13,15,17,19,20,21,22,23,24,24,
    24,24,24,23,22,21,20,19,17,15,13,11,9,7,5,2,
    0,-2,-5,-7,-9,-11,-13,-15,-17,-19,-20,-21,-22,-23,-24,-24,
    -24,-24,-24,-23,-22,-21,-20,-19,-17,-15,-13,-11,-9,-7,-5,-2
};

static int gear_max(void)
{
    return gear * 4;            /* 1a:4 2a:8 3a:12 4a:16 */
}

static unsigned int rnd(void)
{
    rng_state = rng_state * 25173U + 13849U;
    return (rng_state >> 8) & 0xFF;
}

/* centro da pista (px) na linha y da tela */
static int road_center_y(int y)
{
    int w = scroll_off + (PLAYER_Y - y) + 4096;
    return 64 + off_tab[(w >> 4) & 63];
}

static int rival_px(int i)
{
    return road_center_y(rival_y[i] + 12) + rival_rel[i] - 7;
}

static int obstacle_px(int i)
{
    return road_center_y(obs_y[i] + 6) + obs_rel[i] - 7;
}

/* sprites originais 16px (mascara+dados, wb=4) */
static const unsigned char spr_player[] = { 0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0xFF,0xFF,0xF0,0xF0,0x00,0x00,0x0F,0x0F,0xFF,0xFF,0xFF,0xFF,0x00,0x00,0x3F,0x37,0xFF,0xEA,0xFF,0xF7,0x00,0x00,0x3F,0x3F,0xFF,0xEA,0xFF,0xFF,0x00,0x00,0xFF,0xFF,0xFF,0xEA,0xFF,0xFF,0xC0,0xC0,0xFF,0xFF,0xFF,0xEA,0xFF,0xFF,0xF0,0xD0,0xFF,0xFF,0xFF,0xEA,0xFF,0xFF,0xF0,0xD0,0xFF,0xFD,0xFF,0x55,0xFF,0x7F,0xF0,0xD0,0xFF,0xFD,0xFF,0xAA,0xFF,0x7F,0xF0,0xD0,0xFF,0xFD,0xFF,0xAA,0xFF,0x7F,0xC0,0xC0,0xFF,0xFD,0xFF,0x55,0xFF,0x7F,0xC0,0xC0,0xFF,0xFF,0xFF,0xEA,0xFF,0xFF,0xC0,0xC0,0xFF,0xFF,0xFF,0xEA,0xFF,0xFF,0xC0,0xC0,0xFF,0xFF,0xFF,0xEA,0xFF,0xFF,0xF0,0xD0,0xFF,0xFF,0xFF,0xEA,0xFF,0xFF,0xF0,0xD0,0xFF,0xFF,0xFF,0xEA,0xFF,0xFF,0xF0,0xD0,0xFF,0xFF,0xFF,0xEA,0xFF,0xFF,0xC0,0xC0,0xFF,0xFF,0xFF,0xEA,0xFF,0xFF,0xC0,0xC0,0x3F,0x3F,0xFF,0xEA,0xFF,0xFF,0x00,0x00,0x3F,0x3F,0xFF,0xEA,0xFF,0xFF,0x00,0x00,0xFF,0x55,0xFF,0x55,0xFF,0x55,0xF0,0x50,0xFF,0x55,0xFF,0x55,0xFF,0x55,0xF0,0x50,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00 };
static const unsigned char spr_rival_y[] = { 0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0xFF,0x55,0xF0,0x50,0x00,0x00,0x0F,0x05,0xFF,0x55,0xFF,0x55,0x00,0x00,0x3F,0x1D,0xFF,0x6A,0xFF,0x5D,0x00,0x00,0x3F,0x15,0xFF,0x6A,0xFF,0x55,0x00,0x00,0xFF,0x55,0xFF,0x6A,0xFF,0x55,0xC0,0x40,0xFF,0x55,0xFF,0x6A,0xFF,0x55,0xF0,0x70,0xFF,0x55,0xFF,0x6A,0xFF,0x55,0xF0,0x70,0xFF,0x57,0xFF,0xFF,0xFF,0xD5,0xF0,0x70,0xFF,0x57,0xFF,0xAA,0xFF,0xD5,0xF0,0x70,0xFF,0x57,0xFF,0xAA,0xFF,0xD5,0xC0,0x40,0xFF,0x57,0xFF,0xFF,0xFF,0xD5,0xC0,0x40,0xFF,0x55,0xFF,0x6A,0xFF,0x55,0xC0,0x40,0xFF,0x55,0xFF,0x6A,0xFF,0x55,0xC0,0x40,0xFF,0x55,0xFF,0x6A,0xFF,0x55,0xF0,0x70,0xFF,0x55,0xFF,0x6A,0xFF,0x55,0xF0,0x70,0xFF,0x55,0xFF,0x6A,0xFF,0x55,0xF0,0x70,0xFF,0x55,0xFF,0x6A,0xFF,0x55,0xC0,0x40,0xFF,0x55,0xFF,0x6A,0xFF,0x55,0xC0,0x40,0x3F,0x15,0xFF,0x6A,0xFF,0x55,0x00,0x00,0x3F,0x15,0xFF,0x6A,0xFF,0x55,0x00,0x00,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xF0,0xF0,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xF0,0xF0,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00 };
static const unsigned char spr_rival_g[] = { 0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0xFF,0x00,0xF0,0x00,0x00,0x00,0x0F,0x00,0xFF,0x00,0xFF,0x00,0x00,0x00,0x3F,0x04,0xFF,0x2A,0xFF,0x04,0x00,0x00,0x3F,0x00,0xFF,0x2A,0xFF,0x00,0x00,0x00,0xFF,0x00,0xFF,0x2A,0xFF,0x00,0xC0,0x00,0xFF,0x00,0xFF,0x2A,0xFF,0x00,0xF0,0x10,0xFF,0x00,0xFF,0x2A,0xFF,0x00,0xF0,0x10,0xFF,0x01,0xFF,0x55,0xFF,0x40,0xF0,0x10,0xFF,0x01,0xFF,0xAA,0xFF,0x40,0xF0,0x10,0xFF,0x01,0xFF,0xAA,0xFF,0x40,0xC0,0x00,0xFF,0x01,0xFF,0x55,0xFF,0x40,0xC0,0x00,0xFF,0x00,0xFF,0x2A,0xFF,0x00,0xC0,0x00,0xFF,0x00,0xFF,0x2A,0xFF,0x00,0xC0,0x00,0xFF,0x00,0xFF,0x2A,0xFF,0x00,0xF0,0x10,0xFF,0x00,0xFF,0x2A,0xFF,0x00,0xF0,0x10,0xFF,0x00,0xFF,0x2A,0xFF,0x00,0xF0,0x10,0xFF,0x00,0xFF,0x2A,0xFF,0x00,0xC0,0x00,0xFF,0x00,0xFF,0x2A,0xFF,0x00,0xC0,0x00,0x3F,0x00,0xFF,0x2A,0xFF,0x00,0x00,0x00,0x3F,0x00,0xFF,0x2A,0xFF,0x00,0x00,0x00,0xFF,0x55,0xFF,0x55,0xFF,0x55,0xF0,0x50,0xFF,0x55,0xFF,0x55,0xFF,0x55,0xF0,0x50,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00 };
static const unsigned char spr_cone[] = { 0x00,0x00,0x0F,0x0F,0x00,0x00,0x00,0x00,0x00,0x00,0x3F,0x3F,0xC0,0xC0,0x00,0x00,0x00,0x00,0x3F,0x3F,0xC0,0xC0,0x00,0x00,0x00,0x00,0xFF,0x55,0xF0,0x50,0x00,0x00,0x00,0x00,0xFF,0x55,0xF0,0x50,0x00,0x00,0x03,0x03,0xFF,0xFF,0xFC,0xFC,0x00,0x00,0x03,0x03,0xFF,0xFF,0xFC,0xFC,0x00,0x00,0x0F,0x05,0xFF,0x55,0xFF,0x55,0x00,0x00,0x0F,0x05,0xFF,0x55,0xFF,0x55,0x00,0x00,0x3F,0x3F,0xFF,0xFF,0xFF,0xFF,0xC0,0xC0,0xFF,0x55,0xFF,0x55,0xFF,0x55,0xF0,0x50,0xFF,0x55,0xFF,0x55,0xFF,0x55,0xF0,0x50 };
static const unsigned char spr_barrier[] = { 0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0xFF,0x55,0xFF,0x55,0xFF,0x55,0xF0,0x50,0xFF,0x5F,0xFF,0xD5,0xFF,0xFD,0xC0,0x40,0xFF,0x5F,0xFF,0xD5,0xFF,0xFD,0xC0,0x40,0xFF,0x5F,0xFF,0xD5,0xFF,0xFD,0xC0,0x40,0xFF,0x5F,0xFF,0xD5,0xFF,0xFD,0xC0,0x40,0xFF,0x55,0xFF,0x55,0xFF,0x55,0xF0,0x50,0x3F,0x3F,0x00,0x00,0x0F,0x0F,0xC0,0xC0,0x3F,0x3F,0x00,0x00,0x0F,0x0F,0xC0,0xC0,0x3F,0x3F,0x00,0x00,0x0F,0x0F,0xC0,0xC0,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00 };
static const unsigned char spr_oil[] = { 0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0xFF,0x00,0xF0,0x00,0x00,0x00,0x0F,0x00,0xFF,0x00,0xFF,0x00,0x00,0x00,0x3F,0x00,0xFF,0x15,0xFF,0x40,0xC0,0x00,0xFF,0x00,0xFF,0x00,0xFF,0x00,0xF0,0x00,0xFF,0x00,0xFF,0x00,0xFF,0x00,0xF0,0x00,0x3F,0x00,0xFF,0x00,0xFF,0x00,0xC0,0x00,0x0F,0x00,0xFF,0x00,0xFF,0x00,0x00,0x00,0x00,0x00,0xFF,0x00,0xF0,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00 };



static void copy_rows(unsigned char *dst, const unsigned char *src,
                      int h, int dstride, int sstride);
static void blit16(int x, int y, int h, const unsigned char *spr);
#asm
_copy_rows:
    push ix
    ld ix,0
    add ix,sp
    ld a,(ix+4)         ; sstride
    sub 5
    ld (cr_sadj),a
    ld a,(ix+6)         ; dstride
    sub 5
    ld (cr_dadj),a
    ld a,(ix+8)         ; h
    ld (cr_h),a
    ld l,(ix+10)        ; src
    ld h,(ix+11)
    ld e,(ix+12)        ; dst
    ld d,(ix+13)
    pop ix
cr_loop:
    ld bc,5
    ldir
    ld a,(cr_sadj)
    ld c,a
    ld b,0
    add hl,bc
    ld a,(cr_dadj)
    ld c,a
    ld b,0
    ex de,hl
    add hl,bc
    ex de,hl
    ld a,(cr_h)
    dec a
    ld (cr_h),a
    jr nz,cr_loop
    ret
cr_h: db 0
cr_sadj: db 0
cr_dadj: db 0

_blit16:
    push ix
    ld ix,0
    add ix,sp
    ld l,(ix+4)         ; spr
    ld h,(ix+5)
    ld a,(ix+6)         ; h
    ld (b16_h),a
    ld a,(ix+8)         ; y
    ld e,a
    ld d,0
    ex de,hl
    add hl,hl
    add hl,hl
    add hl,hl
    add hl,hl
    add hl,hl
    ld bc,$8000
    add hl,bc
    ld a,(ix+10)        ; x
    srl a
    srl a
    ld c,a
    ld b,0
    add hl,bc
    ex de,hl            ; de = dst, hl = spr
    pop ix
b16_row:
    ld b,4
b16_byte:
    ld a,(hl)
    inc hl
    ld c,(hl)
    inc hl
    or a
    jr z,b16_skip
    cpl
    push bc
    ld b,a
    ld a,(de)
    and b
    or c
    ld (de),a
    pop bc
b16_skip:
    inc de
    djnz b16_byte
    push hl
    ld hl,28
    add hl,de
    ex de,hl
    pop hl
    ld a,(b16_h)
    dec a
    ld (b16_h),a
    jr nz,b16_row
    ret
b16_h: db 0
#endasm


/* save-under incremental: bytes da VRAM sob cada entidade */
#define NSAVE 8
static unsigned char save_buf[NSAVE][110];
static unsigned char save_bx[NSAVE], save_y[NSAVE], save_h[NSAVE],
                     save_on[NSAVE];

static void save_under(int slot, int x, int y)
{
    int bx = x >> 2, y0 = y, h, r;
    unsigned char *dst = save_buf[slot];
    const unsigned char *src;
    if (y0 < clip_top) y0 = clip_top;
    h = y + CAR_H - y0;
    if (y0 + h > 192) h = 192 - y0;
    if (h <= 0) { save_on[slot] = 0; return; }
    if (bx < 0) bx = 0;
    if (bx > 27) bx = 27;
    save_bx[slot] = (unsigned char)bx;
    save_y[slot] = (unsigned char)y0;
    save_h[slot] = (unsigned char)h;
    save_on[slot] = 1;
    src = (const unsigned char *)(0x8000 + y0 * 32 + bx);
    copy_rows(dst, src, h, 5, 32);
    (void)r;
}

static void restore_under(int slot)
{
    int r;
    unsigned char *dst;
    const unsigned char *src = save_buf[slot];
    if (!save_on[slot])
        return;
    save_on[slot] = 0;
    dst = (unsigned char *)(0x8000 + save_y[slot] * 32 +
                            save_bx[slot]);
    copy_rows(dst, src, save_h[slot], 32, 5);
    (void)r;
}

static void erase_entities(void)
{
    int slot;
    for (slot = NSAVE - 1; slot >= 0; slot--)
        restore_under(slot);
}

static void blit_clip(int x, int y, int h,
                      const unsigned char *spr)
{
    if (y < clip_top) {
        spr += (clip_top - y) * 8;
        h -= clip_top - y;
        y = clip_top;
    }
    if (y + h > 192)
        h = 192 - y;
    if (h > 0) {
        blit16(x, y, h, spr);   /* x quantizado em 4 px */
    }
}

static void draw_obstacle(int x, int y, int type)
{
    blit_clip(x, y, 12, type == 0 ? spr_cone :
              type == 1 ? spr_barrier : spr_oil);
}

/* ---------------- pista com curvas (assembly) -------------------
 * Cada linha da VRAM e montada direto dos bytes: grama 0x00,
 * asfalto 0xAA (16 bytes), zebras 0xFF/0x55 nas bordas, faixa
 * central tracejada 0x5A e postes na grama. O centro da linha
 * vem da off_tab conforme a rolagem, quantizado em 4 px para
 * alinhar em byte: e isso que curva a pista. Redesenha so
 * quando a rolagem muda (decor_dirty), nunca o HUD. */
static void road_asm(void);
static unsigned char row_state[164];    /* cache bx/fase por linha */
#asm
_road_asm:
    ld hl,(_scroll_off)
    ld (ra_scroll),hl
    ld a,(_clip_top)
    ld (ra_y),a
ra_row:
    ; w = scroll + 156 - y + 4096 (sempre positivo)
    ld hl,(ra_scroll)
    ld de,156+4096
    add hl,de
    ld a,(ra_y)
    ld e,a
    ld d,0
    or a
    sbc hl,de
    ld a,l
    and 8
    jr z,ra_ph0
    ld a,1
ra_ph0:
    ld (ra_phase),a     ; zebra/faixa alternam a cada 8 px
    ; idx = (w >> 4) & 63 ; cx = 64 + off_tab[idx], quantizado
    srl h
    rr l
    srl h
    rr l
    srl h
    rr l
    srl h
    rr l
    ld a,l
    and 63
    ld e,a
    ld d,0
    ld hl,_off_tab
    add hl,de
    ld a,(hl)
    add a,64
    and $FC
    srl a
    srl a               ; byte central (10..22)
    sub 8
    ld (ra_bx),a        ; byte inicial do asfalto (2..14)
    ; cache da linha: so redesenha o que mudou
    ld a,(ra_bx)
    add a,a
    ld b,a
    ld a,(ra_phase)
    or b
    ld (ra_enc),a
    ld hl,_row_state-28
    ld a,(ra_y)
    ld e,a
    ld d,0
    add hl,de
    ld a,(hl)
    ld a,(ra_enc)
    ld b,(hl)
    ld (hl),a
    ld a,b
    cp $FF
    jr z,ra_full
    ld b,a
    ld a,(ra_enc)
    cp b
    jp z,ra_next        ; linha igual: nada a fazer
    ld a,b
    srl a               ; bx antigo
    ld b,a
    ld a,(ra_bx)
    cp b
    jr nz,ra_full
    jp ra_phase_only    ; so a fase mudou: poucos bytes
ra_full:
    ; dst = $8000 + y*32
    ld a,(ra_y)
    ld l,a
    ld h,0
    add hl,hl
    add hl,hl
    add hl,hl
    add hl,hl
    add hl,hl
    ld de,$8000
    add hl,de
    push hl
    ld b,32
    xor a
ra_grass:
    ld (hl),a
    inc hl
    djnz ra_grass
    pop hl
    push hl
    ld a,(ra_bx)
    ld e,a
    ld d,0
    add hl,de
    ld b,16
    ld a,$AA
ra_asphalt:
    ld (hl),a
    inc hl
    djnz ra_asphalt
    pop hl
    jp ra_edges
ra_phase_only:
    ld a,(ra_y)
    ld l,a
    ld h,0
    add hl,hl
    add hl,hl
    add hl,hl
    add hl,hl
    add hl,hl
    ld de,$8000
    add hl,de
ra_edges:
    ; zebras nas bordas
    ld a,(ra_phase)
    or a
    jr z,ra_zebra_y
    ld a,$FF
    jr ra_zebra
ra_zebra_y:
    ld a,$55
ra_zebra:
    ld (ra_zcol),a
    push hl
    ld a,(ra_bx)
    dec a
    ld e,a
    ld d,0
    add hl,de
    ld a,(ra_zcol)
    ld (hl),a
    ld de,17
    add hl,de
    ld (hl),a
    pop hl
    ; faixa central tracejada
    push hl
    ld a,(ra_bx)
    add a,8
    ld e,a
    ld d,0
    add hl,de
    ld a,(ra_phase)
    or a
    jr nz,ra_dash_off
    ld (hl),$5A
    jr ra_dash_done
ra_dash_off:
    ld (hl),$AA
ra_dash_done:
    pop hl
    ; postes na grama (com guarda de borda)
    ld a,(ra_bx)
    cp 5
    jr c,ra_post_r
    push hl
    sub 5
    ld e,a
    ld d,0
    add hl,de
    ld a,(ra_phase)
    or a
    jr z,ra_post_l_off
    ld (hl),$55
    jr ra_post_l_done
ra_post_l_off:
    ld (hl),0
ra_post_l_done:
    pop hl
ra_post_r:
    ld a,(ra_bx)
    cp 12
    jr nc,ra_next
    push hl
    add a,20
    ld e,a
    ld d,0
    add hl,de
    ld a,(ra_phase)
    or a
    jr z,ra_post_r_off
    ld (hl),$55
    jr ra_post_r_done
ra_post_r_off:
    ld (hl),0
ra_post_r_done:
    pop hl
ra_next:
    ld a,(ra_y)
    inc a
    ld (ra_y),a
    ld hl,_decor_bottom
    cp (hl)
    jp nz,ra_row
    ret
ra_scroll: dw 0
ra_y: db 0
ra_bx: db 0
ra_phase: db 0
ra_enc: db 0
ra_zcol: db 0
#endasm

static void draw_decor(void) { road_asm(); }
static void draw_road_bg(void)
{
    memset(row_state, 0xFF, sizeof(row_state));
    road_asm();
}

static void mirror_score(void)
{
    *(volatile unsigned char *)0x0123 =
        (unsigned char)(score / 100 > 255 ? 255 : score / 100);
    *(volatile unsigned char *)0x0124 =
        (unsigned char)(hi_score / 100 > 255 ? 255 : hi_score / 100);
}

static int hud_score, hud_time, hud_lives, hud_speed, hud_lap,
           hud_gear, hud_pos, hud_curve, hud_dist, hud_over,
           hud_timer;

static int hud_slow;

static void draw_hud(int force)
{
    int do_slow;
    if (!force && ++hud_timer < 20)
        return;
    hud_timer = 0;
    do_slow = force || ++hud_slow >= 4;
    if (do_slow)
        hud_slow = 0;
    if (force) {
        rect_fast(0, 0, 128, HUD_H, COL_BLUE);
        rect_fast(0, HUD_H - 1, 128, 1, COL_GREEN);
        draw_text(2, 2, "PONTOS", COL_GREEN, 1);
        draw_text(52, 2, "TEMPO", COL_GREEN, 1);
        draw_text(90, 2, "VOLTA", COL_GREEN, 1);
        draw_text(2, 11, "VEL", COL_GREEN, 1);
        draw_text(34, 11, "MARCHA", COL_GREEN, 1);
        draw_text(70, 11, "POS", COL_GREEN, 1);
        draw_text(96, 11, "CURVA", COL_GREEN, 1);
        draw_text(2, 20, "VIDAS", COL_GREEN, 1);
        draw_text(34, 20, "DIST", COL_GREEN, 1);
        draw_text(78, 20, "ULTRAP", COL_GREEN, 1);
        hud_score = hud_time = hud_lives = hud_speed = hud_lap =
            hud_gear = hud_pos = hud_curve = hud_dist =
            hud_over = -999;
    }
    if (do_slow && (int)score != hud_score) {
        hud_score = (int)score;
        rect_fast(28, 2, 20, 5, COL_BLUE);
        draw_num(28, 2, score, 5, COL_YELLOW);
        mirror_score();
    }
    if (time_sec != hud_time) {
        hud_time = time_sec;
        rect_fast(74, 2, 12, 5, COL_BLUE);
        draw_num(74, 2, (unsigned int)time_sec, 3, COL_YELLOW);
    }
    if (lap != hud_lap) {
        hud_lap = lap;
        rect_fast(114, 2, 8, 5, COL_BLUE);
        draw_num(114, 2, (unsigned int)(lap > 3 ? 3 : lap), 1,
                 COL_YELLOW);
        draw_text(118, 2, "/3", COL_YELLOW, 1);
    }
    if (speed != hud_speed) {
        hud_speed = speed;
        rect_fast(16, 11, 12, 5, COL_BLUE);
        draw_num(16, 11, (unsigned int)(speed * 18), 3, COL_YELLOW);
    }
    if (gear != hud_gear) {
        hud_gear = gear;
        rect_fast(62, 11, 4, 5, COL_BLUE);
        draw_num(62, 11, (unsigned int)gear, 1, COL_YELLOW);
    }
    if (position != hud_pos) {
        hud_pos = position;
        rect_fast(86, 11, 8, 5, COL_BLUE);
        draw_num(86, 11, (unsigned int)position, 2, COL_YELLOW);
    }
    {
        int cs = curve_val > 5 ? 1 : curve_val < -5 ? -1 : 0;
        if (cs != hud_curve) {
            hud_curve = cs;
            rect_fast(118, 11, 8, 5, COL_BLUE);
            draw_text(118, 11, cs > 0 ? ">" : cs < 0 ? "<" : "-",
                      COL_RED, 1);
        }
    }
    if (lives != hud_lives) {
        hud_lives = lives;
        rect_fast(26, 20, 4, 5, COL_BLUE);
        draw_num(26, 20, (unsigned int)lives, 1, COL_YELLOW);
    }
    if (do_slow && (int)distance_m != hud_dist) {
        hud_dist = (int)distance_m;
        rect_fast(54, 20, 20, 5, COL_BLUE);
        draw_num(54, 20, distance_m, 5, COL_YELLOW);
    }
    if (do_slow && overtakes != hud_over) {
        hud_over = overtakes;
        rect_fast(106, 20, 12, 5, COL_BLUE);
        draw_num(106, 20, (unsigned int)overtakes, 3, COL_YELLOW);
    }
}

static void draw_entities(void)
{
    int i;
    for (i = 0; i < NOBS; i++)
        if (obs_on[i]) {
            int x = (obstacle_px(i) + 2) & ~3;
            save_under(i, x, obs_y[i]);
            draw_obstacle(x, obs_y[i], obs_type[i]);
        }
    for (i = 0; i < NRIVAL; i++)
        if (rival_on[i]) {
            int x = (rival_px(i) + 2) & ~3;
            save_under(2 + i, x, rival_y[i]);
            blit_clip(x, rival_y[i], CAR_H,
                      (i & 1) ? spr_rival_g + 16 : spr_rival_y + 16);
        }
    if (invuln_frames > 0 && ((frame_no >> 2) & 1))
        return;                                  /* piscada pos-batida */
    {
        int x = (player_x + 2) & ~3;
        save_under(7, x, player_draw_y);
        blit_clip(x, player_draw_y, CAR_H, spr_player + 16);
    }
}

static void draw_banner(void)
{
    if (banner_timer <= 0 || (frame_no & 15) != 0)
        return;
    rect_fast(34, 76, 60, 22, COL_GREEN);
    rect_fast(36, 78, 56, 18, COL_BLUE);
    draw_text(44, 82, "VOLTA", COL_GREEN, 1);
    draw_num(68, 82, (unsigned int)(lap > 3 ? 3 : lap), 1,
             COL_YELLOW);
    draw_text(42, 89, "TEMPO +35", COL_YELLOW, 1);
}

/* ---------------- logica da corrida ----------------------------- */
static const signed char rel_tab[4] = { -18, -6, 6, 18 };

static void spawn_rival(void)
{
    int i, j, rel, active = 0, limit = 2 + lap;
    if (limit > NRIVAL) limit = NRIVAL;
    for (i = 0; i < NRIVAL; i++)
        if (rival_on[i]) active++;
    if (active >= limit)
        return;
    rel = rel_tab[rnd() & 3];
    for (j = 0; j < NRIVAL; j++)
        if (rival_on[j] && rival_rel[j] == rel &&
            rival_y[j] < 56)
            return;                              /* nao empilha */
    for (i = 0; i < NRIVAL; i++)
        if (!rival_on[i]) {
            rival_on[i] = 1;
            rival_rel[i] = rel;
            rival_y[i] = clip_top - CAR_H;
            rival_speed[i] = 4 + (int)(rnd() & 3) +
                             (lap > 2 ? 1 : 0);
            if (rival_speed[i] > 8) rival_speed[i] = 8;
            rival_acc[i] = 0;
            rival_passed[i] = 0;
            return;
        }
}

static void spawn_obstacle(void)
{
    int i;
    for (i = 0; i < NOBS; i++)
        if (!obs_on[i]) {
            obs_on[i] = 1;
            obs_rel[i] = rel_tab[rnd() & 3];
            obs_y[i] = clip_top - 12;
            obs_type[i] = (int)(rnd() % 3);
            obs_acc[i] = 0;
            return;
        }
}

static int overlap_car(int x, int y)
{
    return player_x + 1 < x + CAR_W - 1 &&
           x + 1 < player_x + CAR_W - 1 &&
           PLAYER_Y + 2 < y + CAR_H - 2 &&
           y + 2 < PLAYER_Y + CAR_H - 2;
}

static void update_game(int input, int fire_edge, int brake_edge)
{
    int i, px, dx, steer;

    /* marchas manuais: fogo sobe, freio (toque) desce */
    if (fire_edge && gear < 4) {
        gear++;
        sfx_start(3);
    }
    if (brake_edge && gear > 1) {
        gear--;
        sfx_start(3);
    }

    /* curva a frente e fora-de-pista */
    curve_val = off_tab[((scroll_off + 96 + 4096) >> 4) & 63] -
                off_tab[((scroll_off + 4096) >> 4) & 63];
    dx = (player_x + 7) - road_center_y(PLAYER_Y + 12);
    offroad = (dx > 26 || dx < -26) ? 1 : 0;

    /* acelerar / frear / deixar rolar, limitado pela marcha;
     * marcha alta demais em baixa velocidade "engasga" (sobe
     * devagar) e na grama o teto cai para 4. */
    if (input & MOVE_UP) {
        int interval = speed < gear_max() - 4 ? 8 : 4;
        if (--accel_timer <= 0) {
            accel_timer = interval;
            if (speed < gear_max() && !(offroad && speed >= 4))
                speed++;
        }
        coast_timer = 14;
    } else if (input & MOVE_DOWN) {
        if (--brake_timer <= 0) {
            brake_timer = 3;
            if (speed > 0) speed--;
        }
        coast_timer = 14;
    } else if (--coast_timer <= 0) {
        coast_timer = 14;
        if (speed > 0) speed--;
    }
    if (speed > gear_max() + 2 && --brake_timer <= 0) {
        brake_timer = 4;                /* freio-motor */
        speed--;
    }
    if (offroad && speed > 4) {         /* grama segura o carro */
        if (++offroad_timer >= 3) {
            offroad_timer = 0;
            speed--;
        }
    } else
        offroad_timer = 0;

    /* volante continuo (sem faixas): mais rapido em velocidade */
    steer = speed >= 8 ? 2 : 1;
    if (input & MOVE_LEFT) player_x -= steer;
    if (input & MOVE_RIGHT) player_x += steer;
    /* deriva da curva: a pista vira, o carro tende a sair */
    drift_acc += curve_val * speed;
    while (drift_acc > 360) {
        drift_acc -= 360;
        player_x--;
    }
    while (drift_acc < -360) {
        drift_acc += 360;
        player_x++;
    }
    if (player_x < 2) player_x = 2;
    if (player_x > 112) player_x = 112;

    /* rolagem proporcional a velocidade */
    scroll_acc += speed;
    px = scroll_acc / 4;
    scroll_acc -= px * 4;
    if (px > 0) {
        scroll_off += px;
        decor_dirty = 1;
    }

    /* distancia, pontos e volta do circuito */
    dist_acc += speed;
    while (dist_acc >= 6) {
        dist_acc -= 6;
        distance_m++;
        lap_dist_m++;
        if ((distance_m % 10) == 0 && !offroad)
            score++;
    }
    if (lap_dist_m >= LAP_LEN) {
        lap_dist_m -= LAP_LEN;
        lap++;
        if (lap <= 3) {
            time_sec += 35;
            score += 500;
            banner_timer = 90;
            sfx_start(2);
        }
    }
    if (banner_timer > 0 && --banner_timer == 0)
        draw_road_bg();                          /* apaga o aviso */

    if (--spawn_timer <= 0) {
        int iv = 68 - lap * 8;
        spawn_timer = iv < 36 ? 36 : iv;
        spawn_rival();
    }
    if (--obs_timer <= 0) {
        int iv = 190 - lap * 14;
        obs_timer = iv < 100 ? 100 : iv;
        spawn_obstacle();
    }

    for (i = 0; i < NRIVAL; i++) {
        int dy;
        if (!rival_on[i])
            continue;
        rival_acc[i] += speed - rival_speed[i];
        dy = rival_acc[i] / 3;
        rival_acc[i] -= dy * 3;
        rival_y[i] += dy;
        if (!rival_passed[i] && rival_y[i] > PLAYER_Y + CAR_H &&
            speed > rival_speed[i]) {
            rival_passed[i] = 1;
            overtakes++;
            if (position > 1) position--;
            score += (unsigned int)(150 + lap * 25);
            sfx_start(1);                        /* ultrapassou! */
        }
        if (rival_y[i] > 204 || rival_y[i] < clip_top - 44)
            rival_on[i] = 0;
    }
    for (i = 0; i < NOBS; i++) {
        int dy;
        if (!obs_on[i])
            continue;
        obs_acc[i] += speed;
        dy = obs_acc[i] / 3;
        obs_acc[i] -= dy * 3;
        obs_y[i] += dy;
        if (obs_y[i] > 204)
            obs_on[i] = 0;
    }

    /* colisoes */
    if (invuln_frames > 0)
        invuln_frames--;
    else {
        for (i = 0; i < NRIVAL; i++)
            if (rival_on[i] &&
                overlap_car(rival_px(i), rival_y[i])) {
                rival_on[i] = 0;
                crashes++;
                lives--;                         /* rival: perde vida */
                speed = 0;
                gear = 1;
                if (position < 12) position++;
                invuln_frames = 90;
                sfx_start(4);
                break;
            }
        if (invuln_frames == 0)
            for (i = 0; i < NOBS; i++)
                if (obs_on[i] &&
                    player_x + 1 < obstacle_px(i) + CAR_W - 1 &&
                    obstacle_px(i) + 1 < player_x + CAR_W - 1 &&
                    PLAYER_Y + 2 < obs_y[i] + 12 &&
                    obs_y[i] < PLAYER_Y + CAR_H - 2) {
                    int type = obs_type[i];
                    obs_on[i] = 0;
                    crashes++;
                    speed /= 3;
                    if (score >= 50) score -= 50;
                    else score = 0;
                    invuln_frames = 60;
                    if (type == 2)               /* oleo: roda o carro */
                        player_x += (rnd() & 1) ? 12 : -12;
                    sfx_start(5);
                    break;
                }
    }
}

static int play_game(void)
{
    int prev_input = 0xFFFF, i;
    unsigned int last_ticks = ticks, sec_ticks = ticks;

    score = 0; lives = 3; lap = 1; time_sec = 60;
    gear = 1; position = 12; won = 0; curve_val = 0; offroad = 0;
    distance_m = 0; lap_dist_m = 0;
    overtakes = 0; crashes = 0; speed = 0;
    scroll_off = 0;
    player_x = road_center_y(PLAYER_Y + 12) - 7;
    player_draw_y = PLAYER_Y;
    clip_top = HUD_H; decor_bottom = 192; invuln_frames = 0;
    scroll_acc = 0; dist_acc = 0; drift_acc = 0;
    accel_timer = brake_timer = coast_timer = 0;
    spawn_timer = 50; obs_timer = 240; banner_timer = 0;
    rng_state = (unsigned int)(ticks * 7U + 12345U);
    for (i = 0; i < NRIVAL; i++) rival_on[i] = 0;
    for (i = 0; i < NOBS; i++) obs_on[i] = 0;
    rival_on[0] = 1; rival_rel[0] = -18; rival_y[0] = 44;
    rival_speed[0] = 4; rival_acc[0] = 0; rival_passed[0] = 0;
    rival_on[1] = 1; rival_rel[1] = 6; rival_y[1] = 96;
    rival_speed[1] = 5; rival_acc[1] = 0; rival_passed[1] = 0;
    for (i = 0; i < NSAVE; i++) save_on[i] = 0;
    draw_hud(1);
    draw_road_bg();

    while (lives > 0 && time_sec > 0 && lap <= 3) {
        int input, dt, step;
        unsigned int now = ticks;
        dt = (int)((now - last_ticks + 6U) / 12U);
        last_ticks = now;
        if (dt < 1) dt = 1;
        if (dt > 6) dt = 6;
        frame_no++;
        input = read_input();
        erase_entities();
        for (step = 0; step < dt; step++) {
            int fire_edge = step == 0 &&
                (input & MOVE_FIRE) && !(prev_input & MOVE_FIRE);
            int brake_edge = step == 0 &&
                (input & MOVE_DOWN) && !(prev_input & MOVE_DOWN);
            update_game(input, fire_edge, brake_edge);
            if (lives <= 0 || lap > 3)
                break;
        }
        prev_input = input;
        if (decor_dirty && (frame_no & 1) == 0) {
            decor_dirty = 0;
            draw_decor();       /* pista em quadros alternados */
        }
        if (now - sec_ticks >= 368U) {
            sec_ticks += 368U;
            time_sec--;
        }
        draw_entities();
        draw_banner();
        draw_hud(0);
        sfx_tick(dt);
        if (sfx_frames <= 0) {                   /* ronco por marcha */
            static int last_rpm = -1;
            int rpm = speed - (gear - 1) * 4;
            if (rpm < 0) rpm = 0;
            if (rpm != last_rpm) {
                last_rpm = rpm;
                ay_tone(0, 560 - rpm * 55, speed > 0 ? 7 : 0);
            }
        }
        frame_wait();
    }
    sound_off();
    if (lap > 3) {
        won = 1;
        score += (unsigned int)(time_sec * 20);
        sfx_start(7);
        for (i = 0; i < 60; i++) {
            sfx_tick(1);
            frame_wait();
            frame_no++;
        }
        sound_off();
    } else if (lives <= 0) {
        sfx_start(4);
        for (i = 0; i < 40; i++) {
            sfx_tick(1);
            frame_wait();
            frame_no++;
        }
        sound_off();
    }
    return won;
}

/* ---------------- titulo e fim de jogo -------------------------- */
static void draw_title(void)
{
    int i;
    clip_top = 62;
    decor_bottom = 164;
    player_draw_y = 126;
    scroll_off = 128;
    player_x = road_center_y(138) - 7;
    invuln_frames = 0;
    for (i = 0; i < NRIVAL; i++) rival_on[i] = 0;
    for (i = 0; i < NOBS; i++) obs_on[i] = 0;
    rival_on[0] = 1; rival_rel[0] = -18; rival_y[0] = 78;
    rival_on[1] = 1; rival_rel[1] = 18; rival_y[1] = 104;
    for (i = 0; i < NSAVE; i++) save_on[i] = 0;
    draw_road_bg();
    rect_fast(0, 0, 128, 62, COL_BLUE);
    rect_fast(0, 61, 128, 1, COL_GREEN);
    draw_text_c(8, "CAR RACE", COL_RED, 3);
    draw_text_c(6, "CAR RACE", COL_YELLOW, 3);
    draw_text_c(28, "MC-1000", COL_YELLOW, 2);
    draw_text_c(42, "CIRCUITO CURVAS E MARCHAS", COL_GREEN, 1);
    draw_text_c(51, "MARCELO COELHO SILVA", COL_YELLOW, 1);
    draw_entities();
    rect_fast(0, 164, 128, 28, COL_BLUE);
    draw_text_c(168, "Q ACELERA A FREIA O P VOLANTE", COL_GREEN, 1);
    draw_text_c(183, "M SOBE MARCHA - A DESCE", COL_YELLOW, 1);
    if (hi_score > 0) {
        draw_text(34, 177, "RECORDE", COL_GREEN, 1);
        draw_num(66, 177, hi_score, 5, COL_YELLOW);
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
            return;
        }
        prev = input;
        frame_wait();
        frame_no++;
        erase_entities();
        scroll_off += 3;                         /* pista rolando */
        player_x = road_center_y(138) - 7;       /* segue a curva */
        draw_decor();
        draw_entities();
    }
}

static void game_over_screen(int won_game)
{
    int input, prev = 0xFFFF;
    rect_fast(14, 52, 100, 92, COL_GREEN);
    rect_fast(16, 54, 96, 88, COL_BLUE);
    draw_text_c(62, won_game ? "VITORIA!" : "FIM DA CORRIDA",
                COL_RED, 1);
    draw_text_c(72, "PONTOS", COL_GREEN, 1);
    draw_num(52, 80, score, 5, COL_YELLOW);
    draw_text(30, 92, "POSICAO", COL_GREEN, 1);
    draw_num(66, 92, (unsigned int)position, 2, COL_YELLOW);
    draw_text(30, 102, "VOLTA", COL_GREEN, 1);
    draw_num(58, 102, (unsigned int)(lap > 3 ? 3 : lap), 1,
             COL_YELLOW);
    draw_text(30, 112, "RECORDE", COL_GREEN, 1);
    draw_num(62, 112, hi_score, 5, COL_YELLOW);
    if (score >= hi_score && score > 0)
        draw_text_c(122, "NOVO RECORDE!", COL_RED, 1);
    draw_text_c(132, "FOGO VOLTA", COL_GREEN, 1);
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
        int won_game;
        title_screen();
        won_game = play_game();
        if (score > hi_score)
            hi_score = score;
        mirror_score();
        game_over_screen(won_game);
    }
    return 0;
}
