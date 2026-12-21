/*
 * 3D ASTEROID FIRE MC-1000 - conversao homebrew para o CCE MC-1000
 * ----------------------------------------------------------------
 * EXIGE ROM B + expansao PL48 (48 KB). Conjunto
 * "PC 6001 - PL48 + MC 1000" de Marcelo Coelho Silva. Nao e versao
 * para a maquina base de 16 KB nem para a ROM A sozinha.
 *
 * Recriacao ORIGINAL, escrita do zero em C (z88dk, alvo +mc1000),
 * a partir das descricoes publicas escassas de 3D Asteroid Fire
 * (T&E Soft, 1982; NEC PC-6001, Mode 2/Page 4 = 32 KB): tiro em
 * primeira pessoa contra asteroides que se aproximam em 3D,
 * crescendo na tela ate passar pela nave ou bater nela. Nenhuma
 * ROM foi baixada e nenhum codigo, desenho ou som do original foi
 * copiado: projecao, sprites (discos), telas e sons sao originais,
 * feitos para o hardware do MC-1000. As regras finas (pontos,
 * escudo, ondas, fragmentacao, drone) sao recriacao generica do
 * genero, declarada no README, porque a descricao publica
 * localizada nao detalha placar nem estrutura de fases.
 * Credito: Preparado por Marcelo Coelho Silva.
 *
 * Motor reaproveitado dos portes provados (Freeway/H.E.R.O./
 * Canyon Climber MC-1000):
 *  - Modo de jogo do MC-1000: fita principal -subtype=gaming
 *    (TLOAD, origem 0x0100, entrada 0x0200), pagina de variaveis
 *    0x0100-0x01FF reinicializada na partida, placar espelhado em
 *    MC_SCOREA/MC_SCOREB e IRQ da ROM NAO encadeada.
 *  - MC6847 em CG6: 128x192, 4 cores, VRAM em 0x8000, porta
 *    0x80 = 0x98 (CSS=0: verde/amarelo/azul/vermelho). CSS=0 e o
 *    certo aqui: azul e o espaco, e verde -> amarelo -> vermelho
 *    codifica a distancia do asteroide (longe/perto/impacto),
 *    informacao de jogo de relance; a mira e verde e os tiros
 *    amarelos. O CSS=1 (buff/ciano/magenta/laranja) daria fundo
 *    magenta ou buff claro, sem o azul do espaco nem o verde da
 *    mira. O RG6 (256x192, 2 cores) daria mira mais fina, mas
 *    perderia o codigo de cores por distancia, que e o coracao
 *    da leitura 3D neste porte; por isso CG6, sem duvida real.
 *  - Desenho incremental: cabine/HUD desenhados uma vez; por
 *    quadro so as entidades dinamicas sao apagadas (disco azul
 *    no lugar anterior) e redesenhadas, com as estrelas
 *    redesenhadas sob o que foi apagado. Nada de apagar a tela.
 *  - AY-3-8910 direto, reg7 reescrito a cada varredura da matriz.
 *  - Joystick 1 em paralelo a linha Y1 (sobe=I, desce=Q,
 *    esquerda=Y, direita=1, fogo=9). Quem comeca escolhe o modo:
 *    fogo = joystick (Q desce a mira); M/espaco = teclado (Q sobe
 *    a mira, A desce, O/P lados, M/espaco atira). Sem isso Q
 *    geraria sobe+desce e cancelaria.
 *  - IRQ propria de 368 Hz so contando ticks; movimento
 *    compensado por dt (passos por quadro).
 *
 * Controles: O/P/Q/A ou joystick movem a mira; M/espaco/fogo
 * atira. Destrua a cota de asteroides de cada onda sem deixar o
 * escudo zerar.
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

#define CX 64
#define CY 92
#define NAST 10
#define NSTAR 12
#define NPART 24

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
    char buf[8];  /* 6 digitos + terminador */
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




/* ---------------- som (AY-3-8910) ----------------
 * Canal A: efeitos. Ruido no canal C: flecha/queda no rio.
 * Mixer 0x5C: IOA saida (bit6=1), IOB entrada (bit7=0), tom A
 * ligado, tons B/C desligados, ruido so no C. A varredura da
 * matriz reescreve este mesmo valor no reg7. */
static int sfx_frames;
static int sfx_kind; /*1 tiro 2 explosao 3 impacto 4 morte
                        5 onda vencida 6 drone 7 passagem*/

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
    if (kind == 1) sfx_frames = 8;
    else if (kind == 2) sfx_frames = 22;
    else if (kind == 3) sfx_frames = 18;
    else if (kind == 4) sfx_frames = 45;
    else if (kind == 5) sfx_frames = 60;
    else if (kind == 6) sfx_frames = 12;
    else sfx_frames = 14;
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
        ay_tone(0, 40 + (8 - sfx_frames) * 45, 10);
    } else if (sfx_kind == 2) {
        ay_noise(10, 12);
        ay_tone(0, 300 + (22 - sfx_frames) * 25, 8);
    } else if (sfx_kind == 3) {
        ay_tone(0, 700 - sfx_frames * 15, 12);
        ay_noise(6, 9);
    } else if (sfx_kind == 4) {
        ay_noise(14, 12);
        ay_tone(0, 120 + (45 - sfx_frames) * 16, 11);
    } else if (sfx_kind == 5) {
        ay_tone(0, 255 - ((60 - sfx_frames) / 12) * 40, 11);
    } else if (sfx_kind == 6) {
        ay_tone(0, 180, 9);
    } else {
        ay_noise(4, 8);
    }
}

/* ---------------- estado exposto (smoke test le pelo.map) ------- */
int cross_x, cross_y;
int wave_no;
unsigned int score;
int lives;
int shield;                     /* 0..100 */
int kills_count;
int shots_count;
int hits_count;
int deaths_count;
int waves_cleared;
int passed_count;
int quota;                      /* abates para vencer a onda */
int kills_wave;
int invuln;
int ast_wx[NAST], ast_wy[NAST], ast_z[NAST];
int ast_sx[NAST], ast_sy[NAST], ast_r[NAST];
int ast_size[NAST];             /* 2 grande, 1 fragmento */
int ast_on[NAST];
int drone_on, drone_x, drone_y;
int bolt_on;

static unsigned int hi_score;
static int frame_no;
static int rng_state;
static int ast_vx[NAST], ast_vy[NAST];
static int ast_psx[NAST], ast_psy[NAST], ast_pr[NAST], ast_drawn[NAST];
static int spawn_timer;
static int fire_cool;
static int tracer_t, tracer_x, tracer_y;
static int flash_t;
static int drone_wx, drone_dir, drone_timer, drone_fire_t;
static int drone_psx, drone_psy, drone_drawn;
static int bolt_t, bolt_sx, bolt_sy, bolt_psx, bolt_psy, bolt_pr, bolt_drawn;
static int star_x[NSTAR], star_y[NSTAR], star_c[NSTAR];
static int part_x[NPART], part_y[NPART], part_vx[NPART],
           part_vy[NPART], part_t[NPART], part_c[NPART];
static int part_px[NPART], part_py[NPART], part_drawn[NPART];
static int cross_px, cross_py, cross_drawn;
static int hud_score, hud_lives, hud_wave, hud_shield, hud_quota;
static int extra_life_at;

static int rnd(int n)
{
    rng_state = rng_state * 251 + 13849;
    return ((rng_state >> 8) & 0x7FFF) % n;
}

static void mirror_score(void)
{
    unsigned int v = score / 100;
    if (v > 255) v = 255;
    *(volatile unsigned char *)0x0123 = (unsigned char)v;
    *(volatile unsigned char *)0x0124 = (unsigned char)v;
}

static void add_score(int points)
{
    score += (unsigned int)points;
    if ((int)score >= extra_life_at) {
        lives++;
        extra_life_at += 10000;
        sfx_start(5);
    }
    mirror_score();
}

/* ---------------- desenho basico ---------------- */
static void line(int x0, int y0, int x1, int y1, unsigned char c)
{
    int dx, dy, sx, sy, err, e2, guard;
    dx = x1 - x0; if (dx < 0) dx = -dx;
    dy = y1 - y0; if (dy < 0) dy = -dy;
    sx = 1; if (x0 > x1) sx = -1;
    sy = 1; if (y0 > y1) sy = -1;
    err = dx - dy;
    guard = 0;
    for (;;) {
        plot(x0, y0, c);
        if (x0 == x1) { if (y0 == y1) break; }
        e2 = err * 2;
        if (e2 > -dy) { err -= dy; x0 += sx; }
        if (e2 < dx) { err += dx; y0 += sy; }
        guard++;
        if (guard > 300) break;
    }
}

/* meias-larguras do disco por raio (0..16) e |dy| (0..16):
   tabela pre-calculada, sem raiz nem multiplicacao em C */
static const unsigned char disc_hw[17][17] = {
    {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0},
    {1,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0},
    {2,1,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0},
    {3,2,2,0,0,0,0,0,0,0,0,0,0,0,0,0,0},
    {4,3,3,2,0,0,0,0,0,0,0,0,0,0,0,0,0},
    {5,4,4,4,3,0,0,0,0,0,0,0,0,0,0,0,0},
    {6,5,5,5,4,3,0,0,0,0,0,0,0,0,0,0,0},
    {7,6,6,6,5,4,3,0,0,0,0,0,0,0,0,0,0},
    {8,7,7,7,6,6,5,3,0,0,0,0,0,0,0,0,0},
    {9,8,8,8,8,7,6,5,4,0,0,0,0,0,0,0,0},
    {10,9,9,9,9,8,8,7,6,4,0,0,0,0,0,0,0},
    {11,10,10,10,10,9,9,8,7,6,4,0,0,0,0,0,0},
    {12,11,11,11,11,10,10,9,8,7,6,4,0,0,0,0,0},
    {13,12,12,12,12,12,11,10,9,9,8,6,5,0,0,0,0},
    {14,13,13,13,13,13,12,12,11,10,9,8,7,5,0,0,0},
    {15,14,14,14,14,14,13,13,12,12,11,10,8,7,5,0,0},
    {16,15,15,15,15,15,14,14,13,13,12,11,10,9,7,5,0}
};

static void disc(int cx, int cy, int r, unsigned char c)
{
    int dy, hw, hw2, ady;
    const unsigned char *row;
    if (r < 1) { plot(cx, cy, c); return; }
    if (r > 16) r = 16;
    row = disc_hw[r];
    for (dy = -r; dy <= r; dy += 2) {
        ady = dy;
        if (ady < 0) ady = -ady;
        hw = row[ady];
        if (dy + 1 <= r) {
            ady = dy + 1;
            if (ady < 0) ady = -ady;
            hw2 = row[ady];
            if (hw2 < hw) hw = hw2;
            rect_fast(cx - hw, cy + dy, hw * 2 + 1, 2, c);
        } else {
            rect_fast(cx - hw, cy + dy, hw * 2 + 1, 1, c);
        }
    }
}

static void ring(int cx, int cy, int r, unsigned char c)
{
    int i, x, y;
    for (i = 0; i < 24; i++) {
        /* circulo por tabela de senos x16 */
        static const signed char sn[24] = {
            0,4,8,11,14,15,16,15,14,11,8,4,
            0,-4,-8,-11,-14,-15,-16,-15,-14,-11,-8,-4 };
        x = cx + sn[(i + 6) % 24] * r / 16;
        y = cy + sn[i] * r / 16;
        plot(x, y, c);
    }
}

static void draw_cross(int x, int y, unsigned char c)
{
    rect_fast(x - 7, y, 6, 1, c);
    rect_fast(x + 2, y, 6, 1, c);
    rect_fast(x, y - 7, 1, 6, c);
    rect_fast(x, y + 2, 1, 6, c);
    plot(x, y, c);
}

static void draw_stars(void)
{
    int i;
    for (i = 0; i < NSTAR; i++)
        plot(star_x[i], star_y[i], (unsigned char)star_c[i]);
}

static void init_stars(void)
{
    int i;
    for (i = 0; i < NSTAR; i++) {
        star_x[i] = 4 + rnd(120);
        star_y[i] = 18 + rnd(146);
        star_c[i] = COL_YELLOW;
        if (rnd(3) == 0) star_c[i] = COL_GREEN;
    }
}

static void update_stars(void)
{
    int i, dx, dy, ax, ay;
    for (i = 0; i < NSTAR; i++) {
        plot(star_x[i], star_y[i], COL_BLUE);
        dx = star_x[i] - CX;
        dy = star_y[i] - CY;
        ax = dx; if (ax < 0) ax = -ax;
        ay = dy; if (ay < 0) ay = -ay;
        if (dx > 0) star_x[i]++;
        if (dx < 0) star_x[i]--;
        if (ax > 34) { if (dx > 0) star_x[i]++; else star_x[i]--; }
        if (dy > 0) star_y[i]++;
        if (dy < 0) star_y[i]--;
        if (ay > 26) { if (dy > 0) star_y[i]++; else star_y[i]--; }
        if (star_x[i] < 3 || star_x[i] > 124 ||
            star_y[i] < 17 || star_y[i] > 165) {
            star_x[i] = CX - 20 + rnd(41);
            star_y[i] = CY - 14 + rnd(29);
        }
    }
}

/* ---------------- cena estatica: cabine e HUD ---------------- */
static void draw_hud(int force)
{
    int left;
    left = quota - kills_wave;
    if (left < 0) left = 0;
    if (force || hud_score != (int)score) {
        rect_fast(34, 2, 30, 6, COL_BLUE);
        draw_num(34, 2, score, 6, COL_YELLOW);
        hud_score = (int)score;
    }
    if (force || hud_lives != lives) {
        rect_fast(88, 2, 10, 6, COL_BLUE);
        draw_num(88, 2, (unsigned int)lives, 1, COL_YELLOW);
        hud_lives = lives;
    }
    if (force || hud_wave != wave_no) {
        rect_fast(34, 9, 18, 6, COL_BLUE);
        draw_num(34, 9, (unsigned int)wave_no, 2, COL_YELLOW);
        hud_wave = wave_no;
    }
    if (force || hud_quota != left) {
        rect_fast(88, 9, 18, 6, COL_BLUE);
        draw_num(88, 9, (unsigned int)left, 2, COL_YELLOW);
        hud_quota = left;
    }
}

static void draw_dashboard(int force)
{
    int i, w, c, rx, ry;
    if (force || hud_shield != shield) {
        rect_fast(38, 176, 52, 6, COL_BLUE);
        w = shield * 50 / 100;
        c = COL_GREEN;
        if (shield < 55) c = COL_YELLOW;
        if (shield < 28) c = COL_RED;
        if (w > 0) rect_fast(39, 177, w, 4, (unsigned char)c);
        hud_shield = shield;
    }
    /* radar: caixa a direita, pontos = asteroides (x, z) */
    rect_fast(97, 173, 27, 15, COL_BLUE);
    for (i = 0; i < NAST; i++) {
        if (ast_on[i]) {
            rx = 110 + (ast_wx[i] >> 3);
            ry = 187 - (ast_z[i] >> 4);
            if (rx < 98) rx = 98;
            if (rx > 123) rx = 123;
            if (ry < 174) ry = 174;
            if (ry > 187) ry = 187;
            plot(rx, ry, ast_z[i] < 70 ? COL_RED : COL_YELLOW);
        }
    }
    plot(110, 187, COL_GREEN);
}

static void draw_scene(void)
{
    memset((void *)0x8000, 0xAA, 6144);   /* azul CG6 */
    draw_text(2, 2, "PONTOS", COL_GREEN, 1);
    draw_text(66, 2, "VIDAS", COL_GREEN, 1);
    draw_text(2, 9, "ONDA", COL_GREEN, 1);
    draw_text(62, 9, "FALTAM", COL_GREEN, 1);
    /* moldura da cabine */
    rect_fast(0, 15, 128, 2, COL_GREEN);
    rect_fast(0, 167, 128, 2, COL_GREEN);
    rect_fast(0, 15, 2, 154, COL_GREEN);
    rect_fast(126, 15, 2, 154, COL_GREEN);
    line(2, 167, 26, 140, COL_GREEN);
    line(125, 167, 101, 140, COL_GREEN);
    line(2, 17, 22, 38, COL_GREEN);
    line(125, 17, 105, 38, COL_GREEN);
    draw_text(2, 176, "ESCUDO", COL_GREEN, 1);
    rect_fast(38, 176, 52, 6, COL_GREEN);
    rect_fast(96, 172, 29, 17, COL_GREEN);
    rect_fast(97, 173, 27, 15, COL_BLUE);
    draw_text(2, 185, "MIRA O P Q A", COL_GREEN, 1);
    init_stars();
    draw_stars();
    hud_score = -1; hud_lives = -1; hud_wave = -1;
    hud_shield = -1; hud_quota = -1;
    draw_hud(1);
    draw_dashboard(1);
}

/* ---------------- entidades ---------------- */
/* projecao por tabelas (indice z/8): sem divisao por quadro */
static const int proj_sx[36] = { 288,240,206,180,160,144,131,120,111,103,96,90,85,80,76,72,69,65,63,60,58,55,53,51,50,48,46,45,44,42,41,40,39,38,37,36 };
static const int proj_sy[36] = { 224,187,160,140,124,112,102,93,86,80,75,70,66,62,59,56,53,51,49,47,45,43,41,40,39,37,36,35,34,33,32,31,30,29,29,28 };
static const unsigned char proj_rl[36] = { 16,16,13,11,10,9,8,7,7,6,6,5,5,5,4,4,4,4,3,3,3,3,3,3,3,2,2,2,2,2,2,2,2,2,2,2 };
static const unsigned char proj_rf[36] = { 12,10,8,7,6,5,5,4,4,4,3,3,3,3,2,2,2,2,2,2,2,2,2,2,2,2,2,2,2,2,2,2,2,2,2,2 };

static void project(int i)
{
    int k;
    k = ast_z[i] >> 3;
    if (k < 0) k = 0;
    if (k > 35) k = 35;
    ast_sx[i] = CX + ((ast_wx[i] * proj_sx[k]) >> 7);
    ast_sy[i] = CY + ((ast_wy[i] * proj_sy[k]) >> 7);
    if (ast_size[i] == 2) ast_r[i] = proj_rl[k];
    else ast_r[i] = proj_rf[k];
}

static int ast_color(int i)
{
    if (ast_z[i] > 165) return COL_GREEN;
    if (ast_z[i] > 75) return COL_YELLOW;
    return COL_RED;
}

static void draw_ast(int i)
{
    int r, c;
    project(i);
    r = ast_r[i];
    c = ast_color(i);
    disc(ast_sx[i], ast_sy[i], r, (unsigned char)c);
    if (r >= 4) {
        disc(ast_sx[i] - r / 3, ast_sy[i] - r / 4, r / 4, COL_BLUE);
        plot(ast_sx[i] + r / 3, ast_sy[i] + r / 3, COL_BLUE);
        plot(ast_sx[i] + r / 2, ast_sy[i] - r / 3, COL_BLUE);
    }
    ast_psx[i] = ast_sx[i]; ast_psy[i] = ast_sy[i];
    ast_pr[i] = r; ast_drawn[i] = 1;
}

static void erase_dynamic(void)
{
    int i;
    for (i = 0; i < NAST; i++)
        if (ast_drawn[i]) {
            rect_fast(ast_psx[i] - ast_pr[i] - 1,
                      ast_psy[i] - ast_pr[i] - 1,
                      ast_pr[i] * 2 + 3, ast_pr[i] * 2 + 3, COL_BLUE);
            ast_drawn[i] = 0;
        }
    if (drone_drawn) {
        rect_fast(drone_psx - 8, drone_psy - 4, 17, 9, COL_BLUE);
        drone_drawn = 0;
    }
    if (bolt_drawn) {
        rect_fast(bolt_psx - bolt_pr - 1, bolt_psy - bolt_pr - 1,
                  bolt_pr * 2 + 3, bolt_pr * 2 + 3, COL_BLUE);
        bolt_drawn = 0;
    }
    for (i = 0; i < NPART; i++)
        if (part_drawn[i]) {
            plot(part_px[i], part_py[i], COL_BLUE);
            part_drawn[i] = 0;
        }
    if (tracer_t > 0) {
        line(14, 166, tracer_x, tracer_y, COL_BLUE);
        line(113, 166, tracer_x, tracer_y, COL_BLUE);
    }
    if (cross_drawn) {
        draw_cross(cross_px, cross_py, COL_BLUE);
        cross_drawn = 0;
    }
    if (flash_t > 0) {
        rect_fast(2, 17, 124, 2, COL_BLUE);
        rect_fast(2, 163, 124, 2, COL_BLUE);
    }
}

static void spawn_ast(int size, int wx, int wy, int z, int vx, int vy)
{
    int i;
    for (i = 0; i < NAST; i++) {
        if (!ast_on[i]) {
            ast_on[i] = 1;
            ast_size[i] = size;
            ast_wx[i] = wx; ast_wy[i] = wy; ast_z[i] = z;
            ast_vx[i] = vx; ast_vy[i] = vy;
            ast_drawn[i] = 0;
            project(i);
            return;
        }
    }
}

static void spawn_random(void)
{
    int wx, wy;
    wx = rnd(121) - 60;
    wy = rnd(91) - 45;
    spawn_ast(2, wx, wy, 250 + rnd(30), rnd(3) - 1, rnd(3) - 1);
}

static void explode(int x, int y, int big)
{
    int i, n;
    n = 0;
    for (i = 0; i < NPART; i++) {
        if (part_t[i] <= 0) {
            part_x[i] = x; part_y[i] = y;
            part_vx[i] = rnd(7) - 3;
            part_vy[i] = rnd(7) - 3;
            if (part_vx[i] == 0) { if (part_vy[i] == 0) part_vy[i] = 2; }
            part_t[i] = 10 + rnd(14);
            part_c[i] = COL_YELLOW;
            if (rnd(3) == 0) part_c[i] = COL_RED;
            n++;
            if (n >= (big ? 14 : 8)) break;
        }
    }
}

static void damage(int amount)
{
    if (invuln > 0) return;
    shield -= amount;
    flash_t = 6;
    sfx_start(3);
    if (shield < 0) shield = 0;
}

static void fire(void)
{
    int i, best, dx, dy, rr, pts;
    if (fire_cool > 0) return;
    fire_cool = 7;
    shots_count++;
    tracer_t = 3;
    tracer_x = cross_x; tracer_y = cross_y;
    sfx_start(1);
    /* alvo mais proximo sob a mira */
    best = -1;
    for (i = 0; i < NAST; i++) {
        if (ast_on[i]) {
            dx = cross_x - ast_sx[i];
            dy = cross_y - ast_sy[i];
            rr = ast_r[i] + 3;
            if (dx * dx + dy * dy <= rr * rr) {
                if (best < 0) best = i;
                else if (ast_z[i] < ast_z[best]) best = i;
            }
        }
    }
    if (best >= 0) {
        i = best;
        hits_count++;
        kills_count++;
        kills_wave++;
        pts = 100;
        if (ast_size[i] == 1) pts = 150;
        pts += (ast_z[i] / 20) * 10;
        add_score(pts);
        explode(ast_sx[i], ast_sy[i], ast_size[i] == 2);
        sfx_start(2);
        if (ast_size[i] == 2) {
            int wx, wy, z;
            wx = ast_wx[i]; wy = ast_wy[i]; z = ast_z[i] + 12;
            ast_on[i] = 0;
            spawn_ast(1, wx - 11, wy - 6, z, -1, 0);
            spawn_ast(1, wx + 11, wy + 6, z, 1, 0);
        } else {
            ast_on[i] = 0;
        }
        return;
    }
    if (drone_on) {
        dx = cross_x - drone_x;
        dy = cross_y - drone_y;
        if (dx * dx + dy * dy <= 64) {
            drone_on = 0;
            hits_count++;
            add_score(300);
            explode(drone_x, drone_y, 1);
            sfx_start(2);
            return;
        }
    }
    if (bolt_on) {
        dx = cross_x - bolt_sx;
        dy = cross_y - bolt_sy;
        if (dx * dx + dy * dy <= 49) {
            bolt_on = 0;
            hits_count++;
            add_score(50);
            explode(bolt_sx, bolt_sy, 0);
            sfx_start(2);
        }
    }
}

static void setup_wave(void)
{
    int i;
    quota = 8 + wave_no * 2;
    kills_wave = 0;
    for (i = 0; i < NAST; i++) { ast_on[i] = 0; ast_drawn[i] = 0; }
    drone_on = 0; bolt_on = 0;
    spawn_timer = 10;
    drone_timer = 700;
    for (i = 0; i < 3; i++) spawn_random();
    for (i = 0; i < NAST; i++)
        if (ast_on[i]) ast_z[i] = 190 + i * 35;
}

static void banner(const char *a, const char *b, int frames)
{
    int i;
    rect_fast(14, 74, 100, 34, COL_BLUE);
    rect_fast(14, 74, 100, 2, COL_GREEN);
    rect_fast(14, 106, 100, 2, COL_GREEN);
    draw_text_c(82, a, COL_YELLOW, 2);
    if (b) draw_text_c(98, b, COL_GREEN, 1);
    for (i = 0; i < frames; i++) {
        frame_wait();
        sfx_tick(1);
    }
    rect_fast(14, 74, 100, 34, COL_BLUE);
    draw_stars();
}

static int update_step(int input, int fire_edge)
{
    int i, speed, dx, dy;
    frame_no++;
    if (invuln > 0) invuln--;
    if (fire_cool > 0) fire_cool--;
    if (tracer_t > 0) tracer_t--;
    if (flash_t > 0) flash_t--;

    if (input & MOVE_LEFT) cross_x -= 3;
    if (input & MOVE_RIGHT) cross_x += 3;
    if (input & MOVE_UP) cross_y -= 3;
    if (input & MOVE_DOWN) cross_y += 3;
    if (cross_x < 8) cross_x = 8;
    if (cross_x > 119) cross_x = 119;
    if (cross_y < 24) cross_y = 24;
    if (cross_y > 159) cross_y = 159;
    if (fire_edge) fire();

    /* surgimento */
    spawn_timer--;
    if (spawn_timer <= 0) {
        spawn_random();
        spawn_timer = 95 - wave_no * 7;
        if (spawn_timer < 34) spawn_timer = 34;
    }

    speed = 2;
    if (wave_no >= 3) speed = 3;
    if (wave_no >= 6) speed = 4;
    for (i = 0; i < NAST; i++) {
        if (ast_on[i]) {
            ast_z[i] -= speed;
            ast_wx[i] += ast_vx[i];
            ast_wy[i] += ast_vy[i];
            if (ast_wx[i] > 85) ast_vx[i] = -1;
            if (ast_wx[i] < -85) ast_vx[i] = 1;
            if (ast_wy[i] > 65) ast_vy[i] = -1;
            if (ast_wy[i] < -65) ast_vy[i] = 1;
            if (ast_z[i] <= 4) {
                project(i);
                dx = ast_sx[i] - CX;
                if (dx < 0) dx = -dx;
                dy = ast_sy[i] - CY;
                if (dy < 0) dy = -dy;
                if (dx <= ast_r[i] + 7) {
                    if (dy <= ast_r[i] + 7) {
                        explode(CX, CY, 1);
                        damage(ast_size[i] == 2 ? 25 : 15);
                    } else {
                        passed_count++;
                        add_score(10);
                        sfx_start(7);
                    }
                } else {
                    passed_count++;
                    add_score(10);
                    sfx_start(7);
                }
                ast_on[i] = 0;
            }
        }
    }

    /* drone que atravessa ao fundo e atira */
    if (!drone_on) {
        drone_timer--;
        if (drone_timer <= 0) {
            drone_on = 1;
            drone_dir = 1;
            drone_wx = -95;
            if (rnd(2)) { drone_dir = -1; drone_wx = 95; }
            drone_fire_t = 80;
            sfx_start(6);
        }
    } else {
        drone_wx += drone_dir * 2;
        drone_x = CX + drone_wx * 90 / 190;
        drone_y = 52 + ((frame_no >> 3) & 7);
        if (drone_wx > 105 || drone_wx < -105) {
            drone_on = 0;
            drone_timer = 800;
        } else {
            drone_fire_t--;
            if (drone_fire_t <= 0) {
                if (!bolt_on) {
                    bolt_on = 1;
                    bolt_t = 55;
                    bolt_sx = drone_x; bolt_sy = drone_y;
                }
                drone_fire_t = 110;
            }
        }
    }
    if (bolt_on) {
        bolt_t--;
        bolt_sx += (CX - bolt_sx) / 9;
        bolt_sy += (CY - bolt_sy) / 9;
        if (bolt_t <= 0) {
            bolt_on = 0;
            explode(CX, CY, 0);
            damage(10);
        }
    }

    for (i = 0; i < NPART; i++) {
        if (part_t[i] > 0) {
            part_t[i]--;
            part_x[i] += part_vx[i];
            part_y[i] += part_vy[i];
        }
    }
    if ((frame_no & 1) == 0) update_stars();
    return 0;
}

static void draw_entities(void)
{
    int i, pass;
    /* longe para perto: o perto cobre o longe */
    for (pass = 0; pass < 3; pass++) {
        for (i = 0; i < NAST; i++) {
            if (ast_on[i]) {
                int p;
                p = 2;
                if (ast_z[i] > 165) p = 0;
                else if (ast_z[i] > 75) p = 1;
                if (p == pass) draw_ast(i);
            }
        }
    }
    if (drone_on) {
        disc(drone_x, drone_y, 5, COL_GREEN);
        rect_fast(drone_x - 8, drone_y - 1, 17, 3, COL_YELLOW);
        plot(drone_x, drone_y, COL_RED);
        drone_psx = drone_x; drone_psy = drone_y; drone_drawn = 1;
    }
    if (bolt_on) {
        int r;
        r = 2 + (55 - bolt_t) / 9;
        if (r > 7) r = 7;
        disc(bolt_sx, bolt_sy, r, COL_RED);
        plot(bolt_sx, bolt_sy, COL_YELLOW);
        bolt_psx = bolt_sx; bolt_psy = bolt_sy;
        bolt_pr = r; bolt_drawn = 1;
    }
    for (i = 0; i < NPART; i++) {
        if (part_t[i] > 0) {
            plot(part_x[i], part_y[i], (unsigned char)part_c[i]);
            part_px[i] = part_x[i]; part_py[i] = part_y[i];
            part_drawn[i] = 1;
        }
    }
    if (tracer_t > 0) {
        line(14, 166, tracer_x, tracer_y, COL_YELLOW);
        line(113, 166, tracer_x, tracer_y, COL_YELLOW);
    }
    if (flash_t > 0) {
        rect_fast(2, 17, 124, 2, COL_RED);
        rect_fast(2, 163, 124, 2, COL_RED);
    }
    if (invuln > 0) {
        if ((frame_no >> 2) & 1)
            draw_cross(cross_x, cross_y, COL_YELLOW);
        else
            draw_cross(cross_x, cross_y, COL_GREEN);
    } else {
        draw_cross(cross_x, cross_y, COL_GREEN);
    }
    cross_px = cross_x; cross_py = cross_y; cross_drawn = 1;
}

static void play_game(void)
{
    int prev_input, i;
    score = 0;
    lives = 3;
    wave_no = 1;
    shield = 100;
    kills_count = 0; shots_count = 0; hits_count = 0;
    deaths_count = 0; waves_cleared = 0; passed_count = 0;
    extra_life_at = 10000;
    cross_x = CX; cross_y = CY;
    invuln = 90;
    fire_cool = 0; tracer_t = 0; flash_t = 0;
    for (i = 0; i < NPART; i++) part_t[i] = 0;
    mirror_score();
    setup_wave();
    draw_scene();
    banner("ONDA 1", "DESTRUA OS ASTEROIDES", 55);
    prev_input = 0xFFFF;
    {
        unsigned int prev_t;
        prev_t = ticks;
    for (;;) {
        unsigned int now;
        int input, dt, step, fire_edge;
        now = ticks;
        dt = (int)(now - prev_t) / 12;
        prev_t = now;
        if (dt < 1) dt = 1;
        if (dt > 3) dt = 3;
        frame_wait();
        input = read_input();
        fire_edge = 0;
        if (input & MOVE_FIRE) {
            if (!(prev_input & MOVE_FIRE)) fire_edge = 1;
        }
        erase_dynamic();
        for (step = 0; step < dt; step++) {
            update_step(input, fire_edge);
            fire_edge = 0;
            input = input & ~MOVE_FIRE;
        }
        draw_stars();
        draw_entities();
        draw_hud(0);
        if ((frame_no & 15) == 0) draw_dashboard(0);
        sfx_tick(dt);
        prev_input = input;

        if (kills_wave >= quota) {
            waves_cleared++;
            add_score(250 + wave_no * 50);
            if (shield < 80) shield += 20;
            if (shield > 100) shield = 100;
            sfx_start(5);
            wave_no++;
            erase_dynamic();
            setup_wave();
            draw_hud(1);
            draw_dashboard(1);
            {
                char buf[10];
                buf[0] = 'O'; buf[1] = 'N'; buf[2] = 'D';
                buf[3] = 'A'; buf[4] = ' ';
                buf[5] = (char)('0' + (wave_no / 10) % 10);
                buf[6] = (char)('0' + wave_no % 10);
                buf[7] = 0;
                banner(buf, "MAIS RAPIDOS AGORA", 55);
            }
            invuln = 60;
            prev_input = 0xFFFF;
        }
        if (shield <= 0) {
            deaths_count++;
            lives--;
            sfx_start(4);
            explode(CX, CY, 1);
            erase_dynamic();
            draw_stars();
            draw_entities();
            banner("NAVE ATINGIDA", lives > 0 ? "ESCUDO RESTAURADO" : 0, 70);
            if (lives <= 0) return;
            shield = 100;
            invuln = 120;
            setup_wave();
            draw_hud(1);
            draw_dashboard(1);
            prev_input = 0xFFFF;
        }
    }
    }
}

static void draw_title(void)
{
    memset((void *)0x8000, 0xAA, 6144);
    init_stars();
    draw_stars();
    disc(24, 108, 13, COL_RED);
    disc(20, 103, 4, COL_BLUE);
    disc(104, 116, 10, COL_YELLOW);
    disc(101, 112, 3, COL_BLUE);
    disc(64, 122, 6, COL_GREEN);
    draw_cross(64, 122, COL_YELLOW);
    draw_text_c(16, "3D", COL_RED, 3);
    draw_text_c(14, "3D", COL_YELLOW, 3);
    draw_text_c(36, "ASTEROID", COL_RED, 2);
    draw_text_c(34, "ASTEROID", COL_YELLOW, 2);
    draw_text_c(52, "FIRE", COL_RED, 3);
    draw_text_c(50, "FIRE", COL_YELLOW, 3);
    draw_text_c(72, "MC-1000 PL48", COL_GREEN, 1);
    draw_text_c(138, "ELES CRESCEM AO CHEGAR", COL_YELLOW, 1);
    draw_text_c(147, "VERDE LONGE VERMELHO PERTO", COL_GREEN, 1);
    draw_text_c(156, "GRANDE VIRA DOIS FRAGMENTOS", COL_GREEN, 1);
    draw_text_c(165, "O P Q A MIRA - M ATIRA", COL_GREEN, 1);
    if (hi_score > 0) {
        draw_text(30, 176, "RECORDE", COL_GREEN, 1);
        draw_num(62, 176, hi_score, 6, COL_YELLOW);
    }
}

static void title_screen(void)
{
    int input, prev, blink;
    draw_title();
    prev = 0xFFFF;
    blink = 0;
    for (;;) {
        frame_wait();
        input = read_input();
        if (input & MOVE_FIRE) {
            if (!(prev & MOVE_FIRE)) {
                control_joystick_mode =
                    input_fire_joy && !input_fire_key;
                sound_off();
                return;
            }
        }
        prev = input;
        blink++;
        if ((blink & 31) == 0) {
            if (blink & 32)
                draw_text_c(186, "M TECLADO - FOGO JOYSTICK",
                            COL_YELLOW, 1);
            else
                rect_fast(8, 186, 112, 6, COL_BLUE);
        }
        sfx_tick(1);
    }
}

static void game_over_screen(void)
{
    int input, prev;
    memset((void *)0x8000, 0xAA, 6144);
    init_stars();
    draw_stars();
    draw_text_c(54, "FIM DE JOGO", COL_RED, 2);
    draw_text_c(52, "FIM DE JOGO", COL_YELLOW, 2);
    draw_text(26, 82, "PONTOS", COL_GREEN, 1);
    draw_num(62, 82, score, 6, COL_YELLOW);
    draw_text(26, 92, "ONDAS", COL_GREEN, 1);
    draw_num(62, 92, (unsigned int)waves_cleared, 2, COL_YELLOW);
    draw_text(26, 102, "ABATES", COL_GREEN, 1);
    draw_num(62, 102, (unsigned int)kills_count, 3, COL_YELLOW);
    draw_text(26, 112, "RECORDE", COL_GREEN, 1);
    draw_num(62, 112, hi_score, 6, COL_YELLOW);
    if (score >= hi_score) {
        if (score > 0)
            draw_text_c(126, "NOVO RECORDE!", COL_RED, 1);
    }
    draw_text_c(140, "FOGO VOLTA", COL_GREEN, 1);
    prev = 0xFFFF;
    for (;;) {
        frame_wait();
        input = read_input();
        if (input & MOVE_FIRE) {
            if (!(prev & MOVE_FIRE)) {
                sound_off();
                return;
            }
        }
        prev = input;
        sfx_tick(1);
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
        page[i] = 0xFF;
    *MC_PLAY = 0x01;
    *MC_PLAYMX = 0x01;
    *MC_HEAD = 0x00;
    *MC_RCRDPT = 0x010B;
    for (i = 0; i < 16; i++)
        MC_RECORD[i] = 0;
    for (i = 0; i < 4; i++)
        MC_KEY0[i] = 0xFF;
    *MC_JOB = 0xC9;
    *MC_SCOREA = 0;
    *MC_SCOREB = 0;
    *MC_SHAPE0 = 0xFF;
    *MC_JOBM = 0xC9;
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
    rng_state = 12345;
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
