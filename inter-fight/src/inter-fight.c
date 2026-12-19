/*
 * INTER-FIGHT MC-1000 - conversao homebrew para o CCE MC-1000
 * ------------------------------------------------------------
 * Implementacao ORIGINAL, escrita do zero em C (z88dk, alvo
 * +mc1000), inspirada apenas na ideia geral do classico de
 * combate espacial Inter-Fight (AX-3, ASCII, 1982, PC-6001
 * Mode 1): duelo de naves numa arena. Nenhuma ROM, codigo,
 * desenho ou som do original foi copiado; regras, naves,
 * arena, fisica e sons sao novos, feitos para o MC-1000.
 * Sequencia 08 do conjunto "Jogos PC 6001 - MC 1000".
 * Preparado pelo Dr. Marcelo Coelho Silva, advogado OAB-ES 28266.
 *
 * O jogo: voce pilota uma nave (gira, acelera, atira, levanta
 * escudo) contra naves inimigas em ondas crescentes, numa
 * arena fechada com uma ESTRELA CENTRAL cuja gravidade puxa
 * todas as naves e quatro asteroides como obstaculos. Tiro,
 * propulsao e escudo consomem a mesma energia, que recarrega
 * com o tempo; o escudo bloqueia tiros enquanto houver carga.
 *
 * Motor no padrao provado dos portes anteriores (Pitfall!/
 * Freeway/H.E.R.O. MC-1000):
 *  - Modo de jogo do MC-1000: fita principal -subtype=gaming
 *    (TLOAD, origem 0x0100, entrada 0x0200), pagina de variaveis
 *    0x0100-0x01FF reinicializada na partida, placar espelhado
 *    em MC_SCOREA/MC_SCOREB e IRQ da ROM NAO encadeada.
 *  - MC6847 em CG6: 128x192, 4 cores, VRAM em 0x8000, porta
 *    0x80 = 0x98 (CSS=0: verde/amarelo/azul/vermelho). CSS=0 e
 *    o certo para o espaco aqui: azul e o fundo da arena,
 *    amarelo e a estrela central e a nave do jogador, verde
 *    sao as naves inimigas e o escudo, vermelho sao os tiros
 *    inimigos, os asteroides e o perigo. O CSS=1 (buff/ciano/
 *    magenta/laranja) nao tem azul nem verde: o fundo ficaria
 *    magenta e sumiria o contraste nave/tiro. O CG6 nao tem
 *    preto, entao o "espaco" e azul-escuro da paleta.
 *  - Desenho incremental com save-under: arena (estrelas,
 *    estrela central, asteroides) desenhada uma vez por onda;
 *    naves e tiros guardam os bytes da VRAM sob si antes de
 *    desenhar e os restauram ao apagar. Nada de apagar a tela
 *    toda a cada quadro.
 *  - AY-3-8910 direto, reg7 reescrito a cada varredura da
 *    matriz; IRQ propria de 368 Hz so contando ticks;
 *    movimento compensado por dt.
 *  - Joystick 1 em paralelo a linha Y1 (sobe=I, desce=Q,
 *    esquerda=Y, direita=1, fogo=9). Quem comeca escolhe o
 *    modo: fogo = joystick (cima acelera, baixo = escudo);
 *    M/espaco = teclado (O/P giram, Q acelera, A = escudo,
 *    M/espaco atira). Sem isso Q geraria sobe+desce.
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

#define HUD_H    16
#define ARENA_X0 2
#define ARENA_X1 125
#define ARENA_Y0 18
#define ARENA_Y1 189
#define STAR_X   64
#define STAR_Y   104
#define STAR_R   10
#define MAX_ENEMY 3
#define MAX_BULLET 8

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
    {'J', {1,1,1,5,2}}, {'K', {5,5,6,5,5}}, {'L', {4,4,4,4,7}},
    {'M', {5,7,7,5,5}}, {'N', {5,7,7,7,5}}, {'O', {2,5,5,5,2}},
    {'P', {6,5,6,4,4}}, {'Q', {2,5,5,6,3}}, {'R', {6,5,6,5,5}},
    {'S', {3,4,2,1,6}}, {'T', {7,2,2,2,2}}, {'U', {5,5,5,5,7}},
    {'V', {5,5,5,5,2}}, {'Y', {5,5,2,2,2}}, {'-', {0,0,7,0,0}}, {'!', {2,2,2,0,2}}, {':', {0,2,0,2,0}},
{'+', {0,2,7,2,0}},
    {0, {0,0,0,0,0}}
};

static int tx_r, tx_c;
static const struct glyph *tx_g;
static void draw_text(int x, int y, const char *s, unsigned char c,
                      int scale)
{
    for (; *s; s++) {
        tx_g = font;
        while (tx_g->ch && tx_g->ch != *s) tx_g++;
        for (tx_r = 0; tx_r < 5; tx_r++)
            for (tx_c = 0; tx_c < 3; tx_c++)
                if (tx_g->rows[tx_r] & (4 >> tx_c)) {
                    if (scale == 1)
                        plot(x + tx_c, y + tx_r, c);
                    else
                        rect_fast(x + tx_c * scale, y + tx_r * scale,
                                  scale, scale, c);
                }
        x += 4 * scale;
    }
}

static void draw_text_c(int y, const char *s, unsigned char c, int scale)
{
    tx_r = 0;
    while (s[tx_r])
        tx_r++;
    draw_text((128 - (tx_r * 4 * scale - scale)) >> 1, y, s, c, scale);
}

static char num_buf[7];
static int num_i;
static void draw_num(int x, int y, unsigned int value, int digits,
                     unsigned char c)
{
    for (num_i = digits - 1; num_i >= 0; num_i--) {
        num_buf[num_i] = (char)('0' + value % 10);
        value /= 10;
    }
    num_buf[digits] = 0;
    draw_text(x, y, num_buf, c, 1);
}

/* linha simples (Bresenham inteiro), para naves e escudo */
static int ln_x, ln_y, ln_x1, ln_y1, ln_dx, ln_dy, ln_sx, ln_sy, ln_err;
static void draw_line(int x0, int y0, int x1, int y1, unsigned char c)
{
    int e2, guard;
    ln_x = x0; ln_y = y0; ln_x1 = x1; ln_y1 = y1;
    ln_dx = x1 - x0; if (ln_dx < 0) ln_dx = -ln_dx;
    ln_dy = y1 - y0; if (ln_dy < 0) ln_dy = -ln_dy;
    ln_sx = x0 < x1 ? 1 : -1;
    ln_sy = y0 < y1 ? 1 : -1;
    ln_err = ln_dx - ln_dy;
    for (guard = 0; guard < 64; guard++) {
        plot(ln_x, ln_y, c);
        if (ln_x == ln_x1 && ln_y == ln_y1)
            break;
        e2 = ln_err << 1;
        if (e2 > -ln_dy) { ln_err -= ln_dy; ln_x += ln_sx; }
        if (e2 < ln_dx)  { ln_err += ln_dx; ln_y += ln_sy; }
    }
}

/* ---------------- entrada: matriz direta pelo AY ----------------
 * Y1 (0xFD): A=01 I/joy-sobe=02 Q/joy-desce=04 Y/joy-esq=08
 *            1/joy-dir=10 9/fogo=20
 * Y0 (0xFE): P=04   Y5 (0xDF): M=02   Y7 (0x7F): O=02
 * Y4 (0xEF): espaco=08 */
#define AY_MIXER 0x5C
static unsigned char scan_line(unsigned char latch);
#asm
_scan_line:
    push ix
    ld ix,0
    add ix,sp
    ld a,7
    out ($20),a
    ld a,$5C
    out ($60),a
    ld a,14
    out ($20),a
    ld a,(ix+4)
    out ($60),a
    ld a,15
    out ($20),a
    in a,($40)
    cpl
    ld l,a
    ld h,0
    pop ix
    ret
#endasm

int control_joystick_mode;
static int input_fire_joy;
static int input_fire_key;
static int in_val, in_prev;
static unsigned char in_y1;

static int read_input(void)
{
    in_val = 0;
    in_y1 = scan_line(0xFD);
    if (in_y1 & 0x02) in_val |= MOVE_UP;      /* joystick sobe ou I */
    if (in_y1 & 0x04)                         /* Q = desce do joystick */
        in_val |= control_joystick_mode ? MOVE_DOWN : MOVE_UP;
    if (in_y1 & 0x01) in_val |= MOVE_DOWN;    /* A = escudo */
    if (in_y1 & 0x08) in_val |= MOVE_LEFT;    /* joystick esq ou Y */
    if (in_y1 & 0x10) in_val |= MOVE_RIGHT;   /* joystick dir ou 1 */
    input_fire_joy = (in_y1 & 0x20) != 0;     /* fogo ou 9 */
    if (input_fire_joy) in_val |= MOVE_FIRE;
    if (scan_line(0x7F) & 0x02) in_val |= MOVE_LEFT;    /* O */
    if (scan_line(0xFE) & 0x04) in_val |= MOVE_RIGHT;   /* P */
    input_fire_key = 0;
    if (scan_line(0xDF) & 0x02) input_fire_key = 1;     /* M */
    if (scan_line(0xEF) & 0x08) input_fire_key = 1;     /* espaco */
    if (input_fire_key) in_val |= MOVE_FIRE;
    return in_val;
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
 * Canal A: efeitos tonais. Ruido no canal C: impactos/explosao.
 * Mixer 0x5C: IOA saida (bit6=1), IOB entrada (bit7=0), tom A
 * ligado, tons B/C desligados, ruido so no C. A varredura da
 * matriz reescreve este mesmo valor no reg7. */
static int sfx_frames;
static int sfx_kind; /*1 tiro 2 acerto 3 explosao 4 escudo 5 onda*/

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

static const unsigned char sfx_dur[6] = {0, 7, 10, 36, 8, 44};
static void sfx_start(int kind)
{
    if (sfx_kind == 3 && sfx_frames > 0 && kind != 3)
        return;                         /* explosao tem prioridade */
    sfx_kind = kind;
    sfx_frames = sfx_dur[kind];
}

static const unsigned char sfx_base[6] = {0, 22, 125, 30, 45, 63};
static const signed char sfx_step[6] = {0, 60, 0, 12, 0, -4};
static int sfx_age;
static void sfx_tick(int dt)
{
    if (sfx_frames <= 0)
        return;
    sfx_frames -= dt;
    if (sfx_frames <= 0) {
        ay_tone(0, 0, 0);
        ay_noise(16, 0);
        return;
    }
    sfx_age = (sfx_kind == 1) ? 7 - sfx_frames :
          (sfx_kind == 3) ? 36 - sfx_frames : 44 - sfx_frames;
    if (sfx_kind == 2) {
        ay_noise(6, 11);                        /* acerto */
    } else if (sfx_kind == 3) {
        ay_noise(10 + (sfx_age >> 2), 13);          /* explosao */
    }
    ay_tone(0, (sfx_base[sfx_kind] << 2) + sfx_age * sfx_step[sfx_kind],
            sfx_kind == 2 ? 8 : 10);
}

/* ---------------- estado exposto (smoke test le pelo .map) ------- */
int player_x, player_y;         /* pixels */
int player_angle;               /* 0..15, 0=direita, horario */
int energy;                     /* 0..100 do jogador */
int hull;                       /* 0..100 do jogador */
int lives;
int wave;
int enemies_alive;
unsigned int score;
int kills;
int shots_fired;
int hits_count;
int shield_on;
int thrust_on;

static unsigned int hi_score;
static int frame_no;
static unsigned int rng_state;

static int rnd8(void)
{
    rng_state = rng_state * 25173U + 13849U;
    return (int)((rng_state >> 8) & 255U);
}

/* direcoes: 16 rumos, componentes x16 (y para baixo) */
static const signed char dir_x[16] = {
    16, 15, 11, 6, 0, -6, -11, -15, -16, -15, -11, -6, 0, 6, 11, 15
};
static const signed char dir_y[16] = {
    0, 6, 11, 15, 16, 15, 11, 6, 0, -6, -11, -15, -16, -15, -11, -6
};

struct ship {
    int x, y;                   /* posicao x16 */
    int vx, vy;                 /* velocidade x16 por quadro */
    int angle;
    int hull;
    int energy;
    int alive;
    int cool;                   /* recarga do tiro */
    int shield;
    int thrusting;
    int invuln;
    int rot_cool;
    int boom;                   /* quadros de explosao restantes */
    int boom_x, boom_y;
};
static struct ship player;
static struct ship enemy[MAX_ENEMY];

/* tiros em vetores paralelos (acesso barato no sccz80) */
static int bul_x[MAX_BULLET], bul_y[MAX_BULLET];
static int bul_vx[MAX_BULLET], bul_vy[MAX_BULLET];
static unsigned char bul_life[MAX_BULLET];
static unsigned char bul_owner[MAX_BULLET]; /* 0 jogador, 1 inimigo */
/* nave "corrente": fisica/desenho/IA trabalham nesta copia escalar
 * (acesso direto), carregada/gravada por memcpy - bem menor que
 * acessar campos via ponteiro de struct a cada uso. */
static struct ship cur;
static int foe_x[MAX_ENEMY], foe_y[MAX_ENEMY];
static void load_ship(struct ship *s) { memcpy(&cur, s, sizeof(cur)); }
static void store_ship(struct ship *s) { memcpy(s, &cur, sizeof(cur)); }

/* obstaculos fixos: 4 asteroides (arranjo muda a cada onda)
 * mais a estrela central no slot 4 */
static const unsigned char rock_sets[36] = {
    32,44,7, 96,44,7, 32,164,7, 96,164,7,
    64,40,8, 64,168,8, 24,104,6, 104,104,6,
    40,64,6, 88,64,6, 40,144,6, 88,144,6
};
static int rock_x[5], rock_y[5], rock_r[5];
static void set_rocks(int idx)
{
    const unsigned char *q = rock_sets + idx * 12;
    int i;
    for (i = 0; i < 4; i++, q += 3) {
        rock_x[i] = q[0];
        rock_y[i] = q[1];
        rock_r[i] = q[2];
    }
    rock_x[4] = STAR_X;
    rock_y[4] = STAR_Y;
    rock_r[4] = STAR_R;
}

static int death_timer;
static int wave_timer;          /* intervalo entre ondas */

static int iabs(int v) { return v < 0 ? -v : v; }
/* rumo 0..15 mais proximo do vetor (dx,dy) */
static int at_adx, at_ady, at_base;
static int angle_to(int dx, int dy)
{
    at_adx = iabs(dx);
    at_ady = iabs(dy);
    if ((at_ady << 2) + at_ady < at_adx) at_base = 0;
    else if ((at_ady << 1) + at_ady < (at_adx << 1)) at_base = 1;
    else if ((at_ady << 1) < (at_adx << 1) + at_adx) at_base = 2;
    else if (at_ady < (at_adx << 2) + at_adx) at_base = 3;
    else at_base = 4;
    if (dx >= 0 && dy >= 0) return at_base;
    if (dx < 0 && dy >= 0) return 8 - at_base;
    if (dx < 0 && dy < 0) return (8 + at_base) & 15;
    return (16 - at_base) & 15;
}

/* ---------------- save-under (desenho incremental) --------------- */
#define NSLOT 12                /* 0-7 tiros, 8-10 inimigos, 11 jogador */
#define SAVE_W 5                /* bytes por linha = 20 pixels */
#define SAVE_H 16
static unsigned char save_buf_bul[8][SAVE_W * 6];
static unsigned char save_buf_ship[4][SAVE_W * SAVE_H];
static unsigned char save_bx[NSLOT], save_y[NSLOT], save_h[NSLOT];
static unsigned char save_on[NSLOT];

static void save_under(int slot, int cx, int cy, int h);
static void restore_under(int slot);
#asm
_save_under:
    push ix
    ld ix,0
    add ix,sp
    ld a,(ix+10)
    ld (su_slot),a
    ld a,(ix+4)
    ld (su_h),a
    ld a,(ix+8)
    sub 8
    jr nc,su_bxpos
    xor a
    jr su_bxdone
su_bxpos:
    sra a
    sra a
    cp 28
    jr c,su_bxdone
    ld a,27
su_bxdone:
    ld (su_bx),a
    ld a,(ix+4)
    srl a
    ld b,a
    ld a,(ix+6)
    sub b
    jr nc,su_ypos
    xor a
    jr su_ydone
su_ypos:
    ld b,a
    ld a,192
    sub (ix+4)
    cp b
    jr nc,su_ykeep
    jr su_ydone
su_ykeep:
    ld a,b
su_ydone:
    ld (su_y),a
    pop ix
    ld a,(su_slot)
    ld e,a
    ld d,0
    ld hl,_save_bx
    add hl,de
    ld a,(su_bx)
    ld (hl),a
    ld hl,_save_y
    add hl,de
    ld a,(su_y)
    ld (hl),a
    ld hl,_save_h
    add hl,de
    ld a,(su_h)
    ld (hl),a
    ld hl,_save_on
    add hl,de
    ld (hl),1
    ld a,(su_y)
    ld l,a
    ld h,0
    add hl,hl
    add hl,hl
    add hl,hl
    add hl,hl
    add hl,hl
    ld a,(su_bx)
    ld e,a
    ld d,0
    add hl,de
    ld de,$8000
    add hl,de
    push hl
    ld a,(su_slot)
    call su_bufaddr
    ex de,hl
    pop hl
    ld a,(su_h)
    ld (su_rows),a
su_row:
    ld bc,5
    push hl
    ldir
    pop hl
    ld bc,32
    add hl,bc
    ld a,(su_rows)
    dec a
    ld (su_rows),a
    jr nz,su_row
    ret
su_bufaddr:
    cp 8
    jr c,su_bulbuf
    sub 8
    ld l,a
    ld h,0
    add hl,hl
    add hl,hl
    add hl,hl
    add hl,hl
    ld d,h
    ld e,l
    add hl,hl
    add hl,hl
    add hl,de
    ld de,_save_buf_ship
    add hl,de
    ret
su_bulbuf:
    ld l,a
    ld h,0
    add hl,hl
    ld d,h
    ld e,l
    add hl,hl
    add hl,hl
    add hl,hl
    add hl,hl
    sbc hl,de
    ld de,_save_buf_bul
    add hl,de
    ret
_restore_under:
    push ix
    ld ix,0
    add ix,sp
    ld a,(ix+4)
    ld (su_slot),a
    pop ix
    ld a,(su_slot)
    ld e,a
    ld d,0
    ld hl,_save_on
    add hl,de
    ld a,(hl)
    or a
    ret z
    ld (hl),0
    ld hl,_save_y
    add hl,de
    ld a,(hl)
    ld (su_y),a
    ld hl,_save_bx
    add hl,de
    ld a,(hl)
    ld (su_bx),a
    ld hl,_save_h
    add hl,de
    ld a,(hl)
    ld (su_rows),a
    ld a,(su_y)
    ld l,a
    ld h,0
    add hl,hl
    add hl,hl
    add hl,hl
    add hl,hl
    add hl,hl
    ld a,(su_bx)
    ld e,a
    ld d,0
    add hl,de
    ld de,$8000
    add hl,de
    push hl
    ld a,(su_slot)
    call su_bufaddr
    pop de
su_rrow:
    ld bc,5
    push de
    ldir
    pop de
    ld bc,32
    ex de,hl
    add hl,bc
    ex de,hl
    ld a,(su_rows)
    dec a
    ld (su_rows),a
    jr nz,su_rrow
    ret
su_slot: db 0
su_bx: db 0
su_y: db 0
su_h: db 0
su_rows: db 0
#endasm

static void erase_entities(void)
{
    int i;
    for (i = NSLOT - 1; i >= 0; i--)
        restore_under(i);
}

/* ---------------- arena (desenhada uma vez por onda) ------------- */
static int dc_dy, dc_hw;
static void draw_circle_fill(int cx, int cy, int r, unsigned char c)
{
    static const unsigned char hw8[9] = {8, 8, 8, 7, 7, 6, 5, 4, 0};
    static const unsigned char hw10[11] =
        {10, 10, 10, 9, 9, 9, 8, 7, 6, 4, 0};
    for (dc_dy = -r; dc_dy <= r; dc_dy++) {
        dc_hw = r > 8 ? hw10[iabs(dc_dy)] : hw8[iabs(dc_dy)];
        if (dc_hw > r)
            dc_hw = r;
        rect_fast(cx - dc_hw, cy + dc_dy, dc_hw * 2 + 1, 1, c);
    }
}

static int ar_i, ar_x, ar_y;
static void draw_arena(void)
{
    rect_fast(0, HUD_H, 128, 192 - HUD_H, COL_BLUE);
    /* estrelas de fundo, deterministicas por onda */
    rng_state = 12345U + (unsigned int)wave * 777U;
    for (ar_i = 0; ar_i < 70; ar_i++) {
        ar_x = 3 + (rnd8() & 127);
        if (ar_x > 124) ar_x -= 16;
        ar_y = HUD_H + 3 + rnd8();
        if (ar_y > 188) ar_y -= 96;
        if (iabs(ar_x - STAR_X) < STAR_R + 3 &&
            iabs(ar_y - STAR_Y) < STAR_R + 3)
            continue;
        plot(ar_x, ar_y, (ar_i & 3) == 0 ? COL_YELLOW : COL_GREEN);
    }
    /* asteroides */
    for (ar_i = 0; ar_i < 4; ar_i++) {
        draw_circle_fill(rock_x[ar_i], rock_y[ar_i], rock_r[ar_i],
                         COL_RED);
        plot(rock_x[ar_i] - 2, rock_y[ar_i] - 1, COL_YELLOW);
        plot(rock_x[ar_i] + 2, rock_y[ar_i] + 2, COL_YELLOW);
    }
    /* estrela central: fonte da gravidade */
    for (ar_i = 0; ar_i < 16; ar_i += 2)
        plot(STAR_X + (dir_x[ar_i] * (STAR_R + 4) >> 4),
             STAR_Y + (dir_y[ar_i] * (STAR_R + 4) >> 4), COL_YELLOW);
    draw_circle_fill(STAR_X, STAR_Y, STAR_R, COL_YELLOW);
    draw_circle_fill(STAR_X, STAR_Y, 5, COL_RED);
    plot(STAR_X, STAR_Y, COL_YELLOW);
    /* moldura da arena */
    rect_fast(0, HUD_H, 128, 2, COL_GREEN);
    rect_fast(0, 190, 128, 2, COL_GREEN);
    rect_fast(0, HUD_H, 2, 192 - HUD_H, COL_GREEN);
    rect_fast(126, HUD_H, 2, 192 - HUD_H, COL_GREEN);
    for (ar_i = 0; ar_i < NSLOT; ar_i++)
        save_on[ar_i] = 0;
}

/* ---------------- HUD ---------------- */
static void mirror_score(void)
{
    *(volatile unsigned char *)0x0123 =
        (unsigned char)(score / 100 > 255 ? 255 : score / 100);
    *(volatile unsigned char *)0x0124 =
        (unsigned char)(hi_score / 100 > 255 ? 255 : hi_score / 100);
}

static int hud_score, hud_wave, hud_lives, hud_energy, hud_hull;

static void draw_bar(int x, int y, int value, unsigned char c)
{
    int fill = (value >> 2) + (value >> 4);
    if (fill > 32)
        fill = 32;
    rect_fast(x, y, 32, 4, COL_RED);
    if (fill > 0)
        rect_fast(x, y, fill, 4, c);
}

static void draw_hud(int force)
{
    if (force) {
        rect_fast(0, 0, 128, HUD_H, COL_BLUE);
        draw_text(2, 1, "PONTOS", COL_GREEN, 1);
        draw_text(62, 1, "ONDA", COL_GREEN, 1);
        draw_text(92, 1, "VIDAS", COL_GREEN, 1);
        draw_text(2, 9, "ENERGIA", COL_GREEN, 1);
        draw_text(76, 9, "CASCO", COL_GREEN, 1);
        hud_score = hud_wave = hud_lives = -1;
        hud_energy = hud_hull = -1;
    }
    if ((int)score != hud_score) {
        hud_score = (int)score;
        rect_fast(28, 1, 24, 5, COL_BLUE);
        draw_num(28, 1, score, 6, COL_YELLOW);
        mirror_score();
    }
    if (wave != hud_wave) {
        hud_wave = wave;
        rect_fast(82, 1, 8, 5, COL_BLUE);
        draw_num(82, 1, (unsigned int)wave, 2, COL_YELLOW);
    }
    if (lives != hud_lives) {
        hud_lives = lives;
        rect_fast(114, 1, 14, 5, COL_BLUE);
        draw_num(114, 1, (unsigned int)lives, 2, COL_YELLOW);
    }
    if (energy != hud_energy) {
        hud_energy = energy;
        draw_bar(34, 9, energy, COL_GREEN);
    }
    if (hull != hud_hull) {
        hud_hull = hull;
        draw_bar(96, 9, hull, COL_YELLOW);
    }
}

/* ---------------- desenho das naves e tiros ---------------- */
/* pontos da nave por rumo (bico, cauda, pontas das asas) */
static const signed char nose_x[16] = {7,6,4,2,0,-3,-5,-7,-7,-7,-5,-3,0,2,4,6};
static const signed char nose_y[16] = {0,2,4,6,7,6,4,2,0,-3,-5,-7,-7,-7,-5,-3};
static const signed char tail_x[16] = {-5,-4,-3,-1,0,2,4,5,5,5,4,2,0,-1,-3,-4};
static const signed char tail_y[16] = {0,-1,-3,-4,-5,-4,-3,-1,0,2,4,5,5,5,4,2};
static const signed char wingl_x[16] = {-5,-5,-6,-5,-5,-2,1,4,5,7,8,7,5,4,1,-2};
static const signed char wingl_y[16] = {5,3,0,-3,-5,-6,-7,-6,-5,-3,0,3,5,6,7,6};
static const signed char wingr_x[16] = {-5,-3,0,3,5,6,7,6,5,3,0,-3,-5,-6,-7,-6};
static const signed char wingr_y[16] = {-5,-5,-6,-5,-5,-2,1,4,5,7,8,7,5,4,1,-2};
static int sh_cx, sh_cy, sh_i;
static void draw_cur_ship(int slot, unsigned char body,
                          unsigned char cockpit, unsigned char shield_c)
{
    sh_cx = cur.x >> 4;
    sh_cy = cur.y >> 4;
    save_under(slot, sh_cx, sh_cy, SAVE_H);
    if (cur.shield) {
        for (sh_i = 0; sh_i < 16; sh_i++)
            plot(sh_cx + nose_x[sh_i], sh_cy + nose_y[sh_i], shield_c);
    }
    if (cur.thrusting && (frame_no & 1))
        draw_line(sh_cx + tail_x[cur.angle], sh_cy + tail_y[cur.angle],
                  sh_cx - (dir_x[cur.angle] >> 1),
                  sh_cy - (dir_y[cur.angle] >> 1), COL_RED);
    draw_line(sh_cx + nose_x[cur.angle], sh_cy + nose_y[cur.angle],
              sh_cx + wingl_x[cur.angle], sh_cy + wingl_y[cur.angle],
              body);
    draw_line(sh_cx + nose_x[cur.angle], sh_cy + nose_y[cur.angle],
              sh_cx + wingr_x[cur.angle], sh_cy + wingr_y[cur.angle],
              body);
    draw_line(sh_cx + wingl_x[cur.angle], sh_cy + wingl_y[cur.angle],
              sh_cx + wingr_x[cur.angle], sh_cy + wingr_y[cur.angle],
              body);
    plot(sh_cx, sh_cy, cockpit);
    plot(sh_cx + nose_x[cur.angle], sh_cy + nose_y[cur.angle], cockpit);
}

static void draw_boom(int slot, int bx, int by, int boom)
{
    int i, r = 3 + ((24 - boom) >> 3);
    save_under(slot, bx, by, SAVE_H);
    for (i = 0; i < 16; i += 2)
        draw_line(bx, by, bx + (dir_x[i] * r >> 4),
                  by + (dir_y[i] * r >> 4),
                  (i & 4) ? COL_RED : COL_YELLOW);
    plot(bx, by, COL_YELLOW);
}

static void draw_entities(void)
{
    for (ar_i = 0; ar_i < MAX_BULLET; ar_i++) {
        if (bul_life[ar_i] == 0)
            continue;
        save_under(ar_i, bul_x[ar_i] >> 4, bul_y[ar_i] >> 4, 6);
        rect_fast((bul_x[ar_i] >> 4) - 1, (bul_y[ar_i] >> 4) - 1, 3, 3,
                  bul_owner[ar_i] ? COL_RED : COL_YELLOW);
        plot(bul_x[ar_i] >> 4, bul_y[ar_i] >> 4, COL_GREEN);
    }
    for (ar_i = 0; ar_i < MAX_ENEMY; ar_i++) {
        if (enemy[ar_i].alive) {
            load_ship(&enemy[ar_i]);
            draw_cur_ship(8 + ar_i, COL_GREEN, COL_RED, COL_YELLOW);
        } else if (enemy[ar_i].boom > 0) {
            draw_boom(8 + ar_i, enemy[ar_i].boom_x,
                      enemy[ar_i].boom_y, enemy[ar_i].boom);
        }
    }
    if (player.alive) {
        if (player.invuln <= 0 || (frame_no & 4) == 0) {
            load_ship(&player);
            draw_cur_ship(11, COL_YELLOW, COL_GREEN, COL_GREEN);
        }
    } else if (player.boom > 0) {
        draw_boom(11, player.boom_x, player.boom_y, player.boom);
    }
}

/* ---------------- fisica e combate ---------------- */
static void sync_exposed(void)
{
    player_x = player.x >> 4;
    player_y = player.y >> 4;
    player_angle = player.angle;
    energy = player.energy;
    hull = player.hull > 0 ? player.hull : 0;
    shield_on = player.shield;
    thrust_on = player.thrusting;
}

static void fire_bullet(int owner)
{
    for (ar_i = 0; ar_i < MAX_BULLET; ar_i++) {
        if (bul_life[ar_i] > 0)
            continue;
        bul_x[ar_i] = cur.x + dir_x[cur.angle] * 9;
        bul_y[ar_i] = cur.y + dir_y[cur.angle] * 9;
        bul_vx[ar_i] = dir_x[cur.angle] * 3 + (cur.vx >> 1);
        bul_vy[ar_i] = dir_y[cur.angle] * 3 + (cur.vy >> 1);
        bul_life[ar_i] = 42;
        bul_owner[ar_i] = (unsigned char)owner;
        if (owner == 0)
            shots_fired++;
        sfx_start(1);
        return;
    }
}

static void player_die(void);
static void damage_player(int amount)
{
    if (!player.alive || player.invuln > 0)
        return;
    player.hull -= amount;
    player.invuln = 24;
    sfx_start(2);
    if (player.hull <= 0)
        player_die();
}

static void player_die(void)
{
    if (player.alive) {
        player.alive = 0;
        player.boom = 24;
        player.boom_x = player.x >> 4;
        player.boom_y = player.y >> 4;
        player.shield = 0;
        player.thrusting = 0;
        lives--;
        death_timer = 55;
        sfx_start(3);
    }
}

static void kill_enemy(int i)
{
    enemy[i].alive = 0;
    enemy[i].boom = 24;
    enemy[i].boom_x = enemy[i].x >> 4;
    enemy[i].boom_y = enemy[i].y >> 4;
    enemy[i].shield = 0;
    enemy[i].thrusting = 0;
    foe_x[i] = -50;
    enemies_alive--;
    kills++;
    score += 200U + (unsigned int)wave * 50U;
    sfx_start(3);
    if (enemies_alive <= 0 && player.alive)
        wave_timer = 75;
}

/* gravidade da estrela central + integracao + colisoes com
 * moldura, estrela e asteroides, sobre a nave corrente (cur).
 * Dano de colisao entra no casco de cur; quem chama grava a
 * nave e trata morte/abate. */
static int ph_px, ph_py, ph_dx, ph_dy, ph_i, ph_rr;
static int clamp_axis(int *pos, int *vel, int lo, int hi)
{
    int p = *pos >> 4;
    if (p < lo) {
        *pos = lo << 4;
        if (*vel < 0) *vel = -*vel >> 1;
        p = lo;
    }
    if (p > hi) {
        *pos = hi << 4;
        if (*vel > 0) *vel = -*vel >> 1;
        p = hi;
    }
    return p;
}
static void ship_physics(int is_player)
{
    ph_dx = STAR_X - (cur.x >> 4);
    ph_dy = STAR_Y - (cur.y >> 4);
    /* gravidade: puxa p/ a estrela, mais forte quanto mais perto */
    ph_i = iabs(ph_dx) + iabs(ph_dy);
    ph_rr = ph_i < 24 ? 3 : ph_i < 44 ? 4 : ph_i < 76 ? 5 : 6;
    cur.vx += ph_dx >> ph_rr;
    cur.vy += ph_dy >> ph_rr;
    cur.vx -= cur.vx >> 7;              /* arrasto leve */
    cur.vy -= cur.vy >> 7;
    if (cur.vx > 56) cur.vx = 56;
    if (cur.vx < -56) cur.vx = -56;
    if (cur.vy > 56) cur.vy = 56;
    if (cur.vy < -56) cur.vy = -56;
    cur.x += cur.vx;
    cur.y += cur.vy;
    /* moldura da arena: rebate sem dano */
    ph_px = clamp_axis(&cur.x, &cur.vx, ARENA_X0 + 6, ARENA_X1 - 6);
    ph_py = clamp_axis(&cur.y, &cur.vy, ARENA_Y0 + 6, ARENA_Y1 - 6);
    /* estrela (slot 4) e asteroides: empurra p/ fora e fere */
    for (ph_i = 0; ph_i < 5; ph_i++) {
        ph_rr = rock_r[ph_i] + 6;
        ph_dx = ph_px - rock_x[ph_i];
        ph_dy = ph_py - rock_y[ph_i];
        if (iabs(ph_dx) > ph_rr || iabs(ph_dy) > ph_rr)
            continue;
        if (ph_dx * ph_dx + ph_dy * ph_dy >= ph_rr * ph_rr)
            continue;
        if (iabs(ph_dx) >= iabs(ph_dy)) {
            ph_px = rock_x[ph_i] + (ph_dx >= 0 ? ph_rr : -ph_rr);
            cur.x = ph_px << 4;
            cur.vx = ph_dx >= 0 ? (iabs(cur.vx) >> 1) + 8
                                 : -((iabs(cur.vx) >> 1) + 8);
        } else {
            ph_py = rock_y[ph_i] + (ph_dy >= 0 ? ph_rr : -ph_rr);
            cur.y = ph_py << 4;
            cur.vy = ph_dy >= 0 ? (iabs(cur.vy) >> 1) + 8
                                 : -((iabs(cur.vy) >> 1) + 8);
        }
        if (cur.invuln <= 0) {
            cur.hull -= is_player ? (ph_i == 4 ? 20 : 10) : 1;
            cur.invuln = is_player ? 24 : 30;
            if (is_player)
                sfx_start(2);
        }
    }
}

static const signed char thr_x[16] = {
    3, 2, 2, 1, 0, -1, -2, -2, -3, -2, -2, -1, 0, 1, 2, 2
};
static const signed char thr_y[16] = {
    0, 1, 2, 2, 3, 2, 2, 1, 0, -1, -2, -2, -3, -2, -2, -1
};
static void ship_thrust(void)
{
    cur.vx += thr_x[cur.angle];
    cur.vy += thr_y[cur.angle];
}

/* temporizadores + escudo/propulsao/energia + tiro, comum ao
 * jogador e aos inimigos (sobre cur) */
static int ai_cool;
static void rotate_step(int step, int cool)
{
    cur.angle = (cur.angle + step) & 15;
    cur.rot_cool = cool;
}

static void ship_act(int shield_req, int thrust_req, int fire_req,
                     int owner)
{
    if (cur.cool > 0) cur.cool--;
    if (cur.invuln > 0) cur.invuln--;
    if (cur.rot_cool > 0) cur.rot_cool--;
    cur.shield = 0;
    cur.thrusting = 0;
    if (shield_req && cur.energy > 0) {
        cur.shield = 1;                 /* escudo: drena energia */
        cur.energy -= owner ? 2 : 1;
        if (cur.energy < 0)
            cur.energy = 0;
        if (owner == 0 && (frame_no & 7) == 0)
            sfx_start(4);
    } else if (thrust_req && cur.energy > 0) {
        cur.thrusting = 1;              /* propulsao: drena devagar */
        ship_thrust();
        if (frame_no & 1)
            cur.energy--;
    } else if (cur.energy < 100) {
        cur.energy += 2;                /* recarga */
        if (cur.energy > 100)
            cur.energy = 100;
    }
    if (fire_req && cur.cool <= 0 && cur.energy >= 4 && !cur.shield) {
        fire_bullet(owner);
        cur.energy -= 4;
        cur.cool = owner ? ai_cool : 8;
    }
}

static void update_player(int input)
{
    if (!player.alive)
        return;
    load_ship(&player);
    if (cur.rot_cool <= 0) {
        if (input & MOVE_LEFT)
            rotate_step(15, 2);
        else if (input & MOVE_RIGHT)
            rotate_step(1, 2);
    }
    ship_act(input & MOVE_DOWN, input & MOVE_UP, input & MOVE_FIRE, 0);
    ship_physics(1);
    store_ship(&player);
    if (player.hull <= 0)
        player_die();
}

static int ai_dx, ai_dy, ai_dist, ai_want, ai_diff, ai_j, ai_danger;
static void update_enemy(int i)
{
    if (!enemy[i].alive)
        return;
    load_ship(&enemy[i]);
    ai_dx = (player.x >> 4) - (cur.x >> 4);
    ai_dy = (player.y >> 4) - (cur.y >> 4);
    ai_dist = iabs(ai_dx) + iabs(ai_dy);
    ai_want = angle_to(ai_dx, ai_dy);
    /* fugir da estrela se estiver perto demais dela */
    if (iabs((cur.x >> 4) - STAR_X) < 26 &&
        iabs((cur.y >> 4) - STAR_Y) < 26)
        ai_want = angle_to((cur.x >> 4) - STAR_X,
                           (cur.y >> 4) - STAR_Y);
    ai_diff = (ai_want - cur.angle) & 15;
    if (ai_diff > 8)
        ai_diff -= 16;
    if (cur.rot_cool <= 0 && ai_diff != 0)
        rotate_step(ai_diff > 0 ? 1 : 15, wave >= 4 ? 2 : 3);
    /* escudo se um tiro do jogador vem perto */
    ai_danger = 0;
    for (ai_j = 0; ai_j < MAX_BULLET; ai_j++) {
        if (bul_life[ai_j] == 0 || bul_owner[ai_j] != 0)
            continue;
        if (iabs((bul_x[ai_j] >> 4) - (cur.x >> 4)) < 16 &&
            iabs((bul_y[ai_j] >> 4) - (cur.y >> 4)) < 16)
            ai_danger = 1;
    }
    ai_cool = 42 - wave * 3 + (rnd8() & 15);
    if (ai_cool < 18)
        ai_cool = 18;
    ship_act(ai_danger && wave >= 2, player.alive && ai_dist > 30,
             player.alive && iabs(ai_diff) <= 1 && ai_dist < 110, 1);
    ship_physics(0);
    foe_x[i] = cur.x >> 4;
    foe_y[i] = cur.y >> 4;
    store_ship(&enemy[i]);
    if (enemy[i].hull <= 0)
        kill_enemy(i);
}

static int bullet_blocked(int px, int py)
{
    if (px <= ARENA_X0 || px >= ARENA_X1 ||
        py <= ARENA_Y0 || py >= ARENA_Y1)
        return 1;
    for (ai_j = 0; ai_j < 5; ai_j++) {
        ai_dx = px - rock_x[ai_j];
        ai_dy = py - rock_y[ai_j];
        if (iabs(ai_dx) <= rock_r[ai_j] && iabs(ai_dy) <= rock_r[ai_j] &&
            ai_dx * ai_dx + ai_dy * ai_dy <= rock_r[ai_j] * rock_r[ai_j])
            return 1;
    }
    return 0;
}

static int bu_i, bu_j, bu_px, bu_py, bu_dx, bu_dy, bu_rr;
static void update_bullets(void)
{
    for (bu_i = 0; bu_i < MAX_BULLET; bu_i++) {
        if (bul_life[bu_i] == 0)
            continue;
        bul_life[bu_i]--;
        bul_x[bu_i] += bul_vx[bu_i];
        bul_y[bu_i] += bul_vy[bu_i];
        bu_px = bul_x[bu_i] >> 4;
        bu_py = bul_y[bu_i] >> 4;
        if (bul_life[bu_i] == 0 || bullet_blocked(bu_px, bu_py)) {
            bul_life[bu_i] = 0;
            continue;
        }
        if (bul_owner[bu_i] == 0) {
            for (bu_j = 0; bu_j < MAX_ENEMY; bu_j++) {
                bu_dx = bu_px - foe_x[bu_j];
                bu_dy = bu_py - foe_y[bu_j];
                if (iabs(bu_dx) > 11 || iabs(bu_dy) > 11)
                    continue;
                if (bu_dx * bu_dx + bu_dy * bu_dy > 11 * 11)
                    continue;
                load_ship(&enemy[bu_j]);
                bu_rr = cur.shield ? 11 : 7;
                if (bu_dx * bu_dx + bu_dy * bu_dy > bu_rr * bu_rr)
                    continue;
                bul_life[bu_i] = 0;
                if (cur.shield) {
                    cur.energy -= 8;
                    if (cur.energy < 0)
                        cur.energy = 0;
                    sfx_start(4);
                    store_ship(&enemy[bu_j]);
                } else {
                    cur.hull--;
                    store_ship(&enemy[bu_j]);
                    hits_count++;
                    score += 25U;
                    sfx_start(2);
                    if (enemy[bu_j].hull <= 0)
                        kill_enemy(bu_j);
                }
                break;
            }
        } else if (player.alive) {
            bu_rr = player.shield ? 11 : 7;
            bu_dx = bu_px - (player.x >> 4);
            bu_dy = bu_py - (player.y >> 4);
            if (iabs(bu_dx) <= 11 && iabs(bu_dy) <= 11 &&
                bu_dx * bu_dx + bu_dy * bu_dy <= bu_rr * bu_rr) {
                bul_life[bu_i] = 0;
                if (player.shield) {
                    player.energy -= 8;
                    if (player.energy < 0)
                        player.energy = 0;
                    sfx_start(4);
                } else {
                    damage_player(20);
                }
            }
        }
    }
}

/* colisao nave x nave: empurra e fere os dois */
static void ship_collisions(void)
{
    if (!player.alive || player.invuln > 0)
        return;
    for (ph_i = 0; ph_i < MAX_ENEMY; ph_i++) {
        ph_dx = (player.x >> 4) - foe_x[ph_i];
        ph_dy = (player.y >> 4) - foe_y[ph_i];
        if (iabs(ph_dx) > 13 || iabs(ph_dy) > 13)
            continue;
        if (ph_dx * ph_dx + ph_dy * ph_dy > 13 * 13)
            continue;
        player.vx += ph_dx >= 0 ? 20 : -20;
        player.vy += ph_dy >= 0 ? 20 : -20;
        load_ship(&enemy[ph_i]);
        cur.vx -= ph_dx >= 0 ? 20 : -20;
        cur.vy -= ph_dy >= 0 ? 20 : -20;
        if (!cur.shield && cur.invuln <= 0) {
            cur.hull--;
            cur.invuln = 30;
        }
        store_ship(&enemy[ph_i]);
        if (!player.shield)
            damage_player(15);
        if (enemy[ph_i].hull <= 0)
            kill_enemy(ph_i);
        break;
    }
}

/* ---------------- ondas e partida ---------------- */
static void spawn_player(void)
{
    memset(&player, 0, sizeof(player));
    player.x = 18 << 4;
    player.y = STAR_Y << 4;
    player.vy = -22;                    /* velocidade orbital inicial */
    player.angle = 0;
    player.hull = 100;
    player.energy = 100;
    player.alive = 1;
    player.invuln = 75;
}

static void spawn_wave(void)
{
    static const unsigned char sx[MAX_ENEMY] = {110, 110, 104};
    static const unsigned char sy[MAX_ENEMY] = {42, 166, 104};
    set_rocks((wave - 1) % 3);
    ai_dist = wave == 1 ? 1 : (wave == 2 ? 2 : MAX_ENEMY);
    enemies_alive = ai_dist;
    for (ar_i = 0; ar_i < MAX_ENEMY; ar_i++) {
        memset(&cur, 0, sizeof(cur));
        foe_x[ar_i] = -50;
        foe_y[ar_i] = -50;
        if (ar_i < ai_dist) {
            cur.x = sx[ar_i] << 4;
            cur.y = sy[ar_i] << 4;
            cur.vy = ar_i == 0 ? 18 : (ar_i == 1 ? -18 : 22);
            cur.angle = 8;
            cur.hull = 2 + ((wave + 1) >> 1);
            if (cur.hull > 6)
                cur.hull = 6;
            cur.energy = 100;
            cur.alive = 1;
            cur.cool = 45 + ar_i * 25;
            cur.invuln = 30;
            foe_x[ar_i] = sx[ar_i];
            foe_y[ar_i] = sy[ar_i];
        }
        store_ship(&enemy[ar_i]);
    }
    for (ar_i = 0; ar_i < MAX_BULLET; ar_i++)
        bul_life[ar_i] = 0;
    draw_arena();
    draw_hud(1);
}

static void draw_banner(const char *line1, const char *line2)
{
    rect_fast(24, 82, 80, 30, COL_GREEN);
    rect_fast(26, 84, 76, 26, COL_BLUE);
    draw_text_c(88, line1, COL_YELLOW, 1);
    draw_text_c(98, line2, COL_GREEN, 1);
}

static void draw_wave_banner(void)
{
    draw_banner("ONDA", "PREPARE-SE");
    draw_num(74, 88, (unsigned int)wave, 2, COL_YELLOW);
}

static int pg_dt, pg_step;
static unsigned int pg_last;
static int play_game(void)
{
    score = 0;
    lives = 3;
    wave = 1;
    kills = 0;
    shots_fired = 0;
    hits_count = 0;
    death_timer = 0;
    wave_timer = 0;
    spawn_player();
    spawn_wave();
    draw_banner("ONDA 1", "BOA CACADA");
    wave_timer = -45;
    sync_exposed();
    pg_last = ticks;
    for (;;) {
        frame_wait();
        frame_no++;
        pg_dt = (int)(ticks - pg_last) / 12;
        pg_last = ticks;
        if (pg_dt < 1) pg_dt = 1;
        if (pg_dt > 3) pg_dt = 3;
        read_input();
        erase_entities();
        for (pg_step = 0; pg_step < pg_dt; pg_step++) {
            update_player(in_val);
            for (bu_j = 0; bu_j < MAX_ENEMY; bu_j++) {
                update_enemy(bu_j);
                if (enemy[bu_j].boom > 0)
                    enemy[bu_j].boom--;
            }
            update_bullets();
            ship_collisions();
            if (player.boom > 0)
                player.boom--;
        }
        if (!player.alive && death_timer > 0) {
            death_timer--;
            if (death_timer <= 0) {
                if (lives <= 0) {
                    sync_exposed();
                    return 0;
                }
                spawn_player();
            }
        }
        if (wave_timer > 0 && player.alive) {
            wave_timer--;
            if (wave_timer == 74)
                draw_banner("ONDA VENCIDA", "+REPARO");
            if (wave_timer <= 0) {
                wave++;
                player.hull += 30;
                if (player.hull > 100)
                    player.hull = 100;
                player.energy = 100;
                spawn_wave();
                sfx_start(5);
                /* faixa da nova onda, some no redesenho seguinte */
                draw_wave_banner();
                wave_timer = -45;   /* segura a faixa um pouco */
            }
        } else if (wave_timer < 0) {
            wave_timer++;
            if (wave_timer == 0) {
                draw_arena();
                draw_hud(1);
            }
        }
        draw_entities();
        sync_exposed();
        draw_hud(0);
        sfx_tick(pg_dt);
    }
}

/* ---------------- titulo e fim de jogo -------------------------- */
static void draw_title(void)
{
    wave = 1;
    lives = 3;
    score = 0;
    set_rocks(0);
    spawn_player();
    player.invuln = 0;
    player.x = 30 << 4;
    player.y = 62 << 4;
    player.angle = 14;
    for (ar_i = 0; ar_i < MAX_ENEMY; ar_i++)
        memset(&enemy[ar_i], 0, sizeof(enemy[ar_i]));
    memset(&cur, 0, sizeof(cur));
    cur.x = 98 << 4;
    cur.y = 62 << 4;
    cur.angle = 10;
    cur.alive = 1;
    cur.shield = 1;
    store_ship(&enemy[0]);
    for (ar_i = 0; ar_i < MAX_BULLET; ar_i++)
        bul_life[ar_i] = 0;
    bul_x[0] = 52 << 4; bul_y[0] = 52 << 4;
    bul_life[0] = 1; bul_owner[0] = 0;
    bul_x[1] = 76 << 4; bul_y[1] = 72 << 4;
    bul_life[1] = 1; bul_owner[1] = 1;
    draw_arena();
    rect_fast(0, 0, 128, HUD_H, COL_BLUE);
    draw_text_c(22, "INTER-FIGHT", COL_RED, 2);
    draw_text_c(20, "INTER-FIGHT", COL_YELLOW, 2);
    draw_text_c(36, "MC-1000", COL_GREEN, 1);
    draw_entities();
    rect_fast(0, 126, 128, 66, COL_BLUE);
    draw_text_c(128, "DUELO GRAVITACIONAL", COL_YELLOW, 1);
    draw_text_c(138, "O P GIRA  Q ACELERA", COL_GREEN, 1);
    draw_text_c(146, "M ATIRA  A ESCUDO", COL_GREEN, 1);
    draw_text_c(156, "CUIDADO COM A ESTRELA", COL_RED, 1);
    draw_text_c(168, "MARCELO COELHO SILVA", COL_YELLOW, 1);
    if (hi_score > 0) {
        draw_text(30, 178, "RECORDE", COL_GREEN, 1);
        draw_num(62, 178, hi_score, 6, COL_YELLOW);
    }
    sync_exposed();
}

static void title_screen(void)
{
    draw_title();
    in_prev = 0xFFFF;
    for (;;) {
        read_input();
        if ((in_val & MOVE_FIRE) && !(in_prev & MOVE_FIRE)) {
            control_joystick_mode =
                input_fire_joy && !input_fire_key ? 1 : 0;
            return;
        }
        in_prev = in_val;
        frame_wait();
        frame_no++;
        if ((frame_no & 15) == 0) {
            rect_fast(8, 184, 112, 7, COL_BLUE);
            if ((frame_no >> 4) & 1)
                draw_text_c(185, "M TECLADO - FOGO JOYSTICK",
                            COL_YELLOW, 1);
        }
    }
}

static void stat_line(int y, const char *label, unsigned int value)
{
    draw_text(28, y, label, COL_GREEN, 1);
    draw_num(60, y, value, value > 99 ? 6 : 2, COL_YELLOW);
}

static void game_over_screen(void)
{
    erase_entities();
    rect_fast(14, 52, 100, 84, COL_GREEN);
    rect_fast(16, 54, 96, 80, COL_BLUE);
    draw_text_c(64, "FIM DE JOGO", COL_RED, 2);
    draw_text_c(62, "FIM DE JOGO", COL_YELLOW, 2);
    stat_line(86, "PONTOS", score);
    stat_line(96, "ONDAS", (unsigned int)wave);
    stat_line(106, "ABATES", (unsigned int)kills);
    stat_line(116, "RECORDE", hi_score);
    draw_text_c(126, "FOGO VOLTA", COL_GREEN, 1);
    in_prev = 0xFFFF;
    for (;;) {
        read_input();
        if ((in_val & MOVE_FIRE) && !(in_prev & MOVE_FIRE))
            return;
        in_prev = in_val;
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
    volatile unsigned char *page = (volatile unsigned char *)0x0100;
    memset((void *)page, 0xFF, 256);   /* musica/shape desligados */
    *MC_PLAY = 0x01;
    *MC_PLAYMX = 0x01;
    *MC_HEAD = 0x00;
    *MC_RCRDPT = 0x010B;
    memset((void *)MC_RECORD, 0, 16);
    memset((void *)MC_KEY0, 0xFF, 4);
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
    rng_state = 9876U;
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
