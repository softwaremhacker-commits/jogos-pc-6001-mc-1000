/*
 * GALAXY FIGHT MC-1000 - conversao homebrew para o CCE MC-1000
 * ------------------------------------------------------------
 * Implementacao ORIGINAL, escrita do zero em C (z88dk, alvo
 * +mc1000), inspirada apenas na ideia geral do classico de
 * combate espacial Galaxy Fight (AX-7, ASCII, 1983, PC-6001
 * Mode 1): uma nave contra esquadroes inimigos numa arena.
 * Nenhuma ROM, codigo, desenho ou som do original foi copiado;
 * regras, naves, arena, formacoes e sons sao novos, feitos
 * para o MC-1000. Sequencia 10 do conjunto
 * "Jogos PC 6001 - MC 1000".
 * Preparado pelo Dr. Marcelo Coelho Silva, advogado OAB-ES 28266.
 *
 * O jogo: voce pilota uma nave (gira, acelera, atira, levanta
 * escudo) numa arena espacial aberta contra ESQUADROES que
 * voam em formacao em V, oscilando pela metade de cima da
 * arena. De tempos em tempos um esquadrante sai da formacao e
 * MERGULHA sobre voce atirando, depois volta ao posto. A cada
 * 4 ondas vem uma NAVE-CHEFE maior, que patrulha o topo e
 * atira leques de 3 tiros, escoltada por 2 cacas. Tiro,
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
 *    amarelo e a nave do jogador e os tiros dela, verde sao
 *    os cacas do esquadrao e o escudo, vermelho sao a
 *    nave-chefe, os tiros inimigos e a nebulosa. O CSS=1
 *    (buff/ciano/magenta/laranja) nao tem azul nem verde: o
 *    fundo ficaria magenta e sumiria o contraste nave/tiro.
 *    O CG6 nao tem preto, entao o "espaco" e azul da paleta.
 *  - Desenho incremental com save-under: arena (estrelas,
 *    nebulosa, planeta) desenhada uma vez por onda; naves e
 *    tiros guardam os bytes da VRAM sob si antes de desenhar
 *    e os restauram ao apagar. Nada de apagar a tela toda a
 *    cada quadro.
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
#define MAX_ENEMY 5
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
    {'V', {5,5,5,5,2}}, {'X', {5,5,2,5,5}}, {'Y', {5,5,2,2,2}}, {'-', {0,0,7,0,0}}, {'!', {2,2,2,0,2}}, {':', {0,2,0,2,0}},
    {'/', {1,1,2,4,4}}, {'+', {0,2,7,2,0}},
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

static void draw_text_c(int y, const char *s, unsigned char c, int scale)
{
    draw_text((128 - text_w(s, scale)) / 2, y, s, c, scale);
}

static void draw_num(int x, int y, unsigned int value, int digits,
                     unsigned char c)
{
    char buf[7];
    int i;
    for (i = digits - 1; i >= 0; i--) {
        buf[i] = (char)('0' + value % 10);
        value /= 10;
    }
    buf[digits] = 0;
    draw_text(x, y, buf, c, 1);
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

static int read_input(void)
{
    int input = 0;
    unsigned char y1 = scan_line(0xFD);
    if (y1 & 0x02) input |= MOVE_UP;      /* joystick sobe ou I */
    if (y1 & 0x04)                        /* Q = desce do joystick */
        input |= control_joystick_mode ? MOVE_DOWN : MOVE_UP;
    if (y1 & 0x01) input |= MOVE_DOWN;    /* A = escudo */
    if (y1 & 0x08) input |= MOVE_LEFT;    /* joystick esq ou Y */
    if (y1 & 0x10) input |= MOVE_RIGHT;   /* joystick dir ou 1 */
    input_fire_joy = (y1 & 0x20) != 0;    /* fogo ou 9 */
    if (input_fire_joy) input |= MOVE_FIRE;
    if (scan_line(0x7F) & 0x02) input |= MOVE_LEFT;    /* O */
    if (scan_line(0xFE) & 0x04) input |= MOVE_RIGHT;   /* P */
    input_fire_key = 0;
    if (scan_line(0xDF) & 0x02) input_fire_key = 1;    /* M */
    if (scan_line(0xEF) & 0x08) input_fire_key = 1;    /* espaco */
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

static const int sfx_base[6] = {0, 90, 500, 120, 180, 255};
static const int sfx_step[6] = {0, 60, 0, 12, 0, -4};
static void sfx_tick(int dt)
{
    int age;
    if (sfx_frames <= 0)
        return;
    sfx_frames -= dt;
    if (sfx_frames <= 0) {
        ay_tone(0, 0, 0);
        ay_noise(16, 0);
        return;
    }
    age = sfx_dur[sfx_kind] - sfx_frames;
    if (sfx_kind == 2) {
        ay_noise(6, 11);                        /* acerto */
    } else if (sfx_kind == 3) {
        ay_noise(10 + (age >> 2), 13);          /* explosao */
    }
    ay_tone(0, sfx_base[sfx_kind] + age * sfx_step[sfx_kind],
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
int boss_alive;                 /* 1 na onda de chefe, com ele vivo */
int boss_hull;                  /* casco restante do chefe (0 sem chefe) */

static unsigned int hi_score;
static int frame_no;
static unsigned int rng_state;
static int dive_timer;          /* contagem p/ proximo mergulho */
static int dive_next;           /* proximo a mergulhar (rodizio) */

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
    int shield;                 /* jogador: escudo levantado */
    int thrusting;
    int invuln;
    int rot_cool;
    int boom;                   /* quadros de explosao restantes */
    int boom_x, boom_y;
    int state;                  /* inimigo: 0 formacao 1 mergulho 2 volta */
    int state_t;                /* tempo no estado */
    int boss;                   /* 1 = nave-chefe */
};
struct ship player;
struct ship enemy[MAX_ENEMY];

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

static int death_timer;
static int wave_timer;          /* intervalo entre ondas */

static int iabs(int v) { return v < 0 ? -v : v; }
static int iclamp(int v, int lo, int hi)
{
    return v < lo ? lo : (v > hi ? hi : v);
}

/* rumo (multiplo de 2) mais proximo do vetor (dx,dy) */
static int angle_to(int dx, int dy)
{
    int adx = iabs(dx), ady = iabs(dy), base;
    if ((ady << 1) < adx) base = 0;
    else if ((adx << 1) < ady) base = 4;
    else base = 2;
    if (dx >= 0 && dy >= 0) return base;
    if (dx < 0 && dy >= 0) return 8 - base;
    if (dx < 0 && dy < 0) return (8 + base) & 15;
    return (16 - base) & 15;
}

/* onda triangular -32..31 a partir de uma fase, p/ a ancora da
 * formacao e a patrulha do chefe oscilarem sem tabela de seno */
static int tri(int phase)
{
    int p = phase & 127;
    return (p < 64 ? p : 127 - p) - 32;
}

/* ---------------- save-under (desenho incremental) --------------- */
#define NSLOT 14                /* 0-7 tiros, 8-12 inimigos, 13 jogador */
#define SAVE_W 5                /* bytes por linha = 20 pixels */
#define SAVE_H 16
static unsigned char save_buf_bul[8][SAVE_W * 4];
static unsigned char save_buf_ship[6][SAVE_W * SAVE_H];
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
    add hl,hl
    ld d,h
    ld e,l
    add hl,hl
    add hl,hl
    add hl,de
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

/* ---------------- arena (desenhada uma vez por onda) -------------
 * Espaco aberto: estrelas, faixas de nebulosa e um planeta no
 * canto inferior esquerdo como cenario (sem colisao - e fundo).
 * A moldura verde fecha a arena e rebate as naves. */
static void draw_arena(void)
{
    int i, x, y;
    rect_fast(0, HUD_H, 128, 192 - HUD_H, COL_BLUE);
    rng_state = 54321U + (unsigned int)wave * 131U;
    for (i = 0; i < 85; i++) {
        x = 3 + (rnd8() & 127);
        if (x > 124) x -= 16;
        y = HUD_H + 3 + rnd8();
        if (y > 188) y -= 96;
        plot(x, y, (i & 3) == 0 ? COL_YELLOW : COL_GREEN);
        if (i < 40)                     /* nebulosa pontilhada */
            rect_fast(6 + i * 3, 34 + i + (rnd8() & 15), 3, 1,
                      i & 1 ? COL_RED : COL_GREEN);
    }
    /* planeta no canto inferior esquerdo (cenario, sem colisao) */
    rect_fast(0, 178, 30, 12, COL_GREEN);
    rect_fast(0, 182, 30, 2, COL_YELLOW);
    rect_fast(0, HUD_H, 128, 2, COL_GREEN);
    rect_fast(0, 190, 128, 2, COL_GREEN);
    rect_fast(0, HUD_H, 2, 192 - HUD_H, COL_GREEN);
    rect_fast(126, HUD_H, 2, 192 - HUD_H, COL_GREEN);
    for (i = 0; i < NSLOT; i++)
        save_on[i] = 0;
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
static int hud_boss;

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
    int i;
    if (force) {
        rect_fast(0, 0, 128, HUD_H, COL_BLUE);
        draw_text(2, 1, "PONTOS", COL_GREEN, 1);
        draw_text(62, 1, "ONDA", COL_GREEN, 1);
        draw_text(92, 1, "VIDAS", COL_GREEN, 1);
        draw_text(2, 9, "ENERGIA", COL_GREEN, 1);
        draw_text(76, 9, "CASCO", COL_GREEN, 1);
        hud_score = hud_wave = hud_lives = -1;
        hud_energy = hud_hull = hud_boss = -1;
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
        draw_num(116, 1, (unsigned int)lives, 1, COL_YELLOW);
    }
    if (energy != hud_energy) {
        hud_energy = energy;
        draw_bar(34, 9, energy, COL_GREEN);
    }
    if (hull != hud_hull) {
        hud_hull = hull;
        draw_bar(96, 9, hull, COL_YELLOW);
    }
    if (boss_hull != hud_boss) {        /* barra do chefe, y=14 */
        hud_boss = boss_hull;
        rect_fast(2, 14, 94, 2, COL_BLUE);
        if (boss_alive) {
            draw_text(2, 14, "CHEFE", COL_RED, 1);
            rect_fast(24, 14, 72, 2, COL_RED);
            i = boss_hull * 3;
            if (i > 72) i = 72;
            rect_fast(24, 14, i, 2, COL_YELLOW);
        }
    }
}

/* ---------------- desenho das naves e tiros ---------------- */
static void draw_cur_ship(int slot, unsigned char body,
                          unsigned char cockpit, unsigned char shield_c)
{
    int cx = cur.x >> 4, cy = cur.y >> 4;
    int dx = dir_x[cur.angle], dy = dir_y[cur.angle];
    int nose = 7;
    int nx = cx + (dx * nose >> 4), ny = cy + (dy * nose >> 4);
    int tx = cx - (dx * 5 >> 4), ty = cy - (dy * 5 >> 4);
    int lx = tx - (dy * 6 >> 4), ly = ty + (dx * 6 >> 4);
    int rx = tx + (dy * 6 >> 4), ry = ty - (dx * 6 >> 4);
    int i;
    save_under(slot, cx, cy, SAVE_H);
    if (cur.shield || cur.boss) {
        for (i = 0; i < 16; i++)
            plot(cx + (dir_x[i] * 7 >> 4), cy + (dir_y[i] * 7 >> 4),
                 cur.boss ? COL_RED : shield_c);
    }
    if (cur.thrusting && (frame_no & 1)) {
        draw_line(tx, ty, cx - (dx >> 1), cy - (dy >> 1), COL_RED);
        plot(cx - (dx >> 1), cy - (dy >> 1), COL_YELLOW);
    }
    draw_line(nx, ny, lx, ly, body);
    draw_line(nx, ny, rx, ry, body);
    draw_line(lx, ly, rx, ry, body);
    draw_line(nx, ny, tx, ty, body);
    plot(cx, cy, cockpit);
    plot(nx, ny, cockpit);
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
    int i;
    for (i = 0; i < MAX_BULLET; i++) {
        if (bul_life[i] == 0)
            continue;
        save_under(i, bul_x[i] >> 4, bul_y[i] >> 4, 4);
        rect_fast((bul_x[i] >> 4) - 1, (bul_y[i] >> 4) - 1, 2, 2,
                  bul_owner[i] ? COL_RED : COL_YELLOW);
    }
    for (i = 0; i < MAX_ENEMY; i++) {
        if (enemy[i].alive) {
            load_ship(&enemy[i]);
            if (cur.boss)
                draw_cur_ship(8 + i, COL_RED, COL_YELLOW, COL_RED);
            else
                draw_cur_ship(8 + i, COL_GREEN, COL_RED, COL_YELLOW);
        } else if (enemy[i].boom > 0) {
            draw_boom(8 + i, enemy[i].boom_x, enemy[i].boom_y,
                      enemy[i].boom);
        }
    }
    if (player.alive) {
        if (player.invuln <= 0 || (frame_no & 4) == 0) {
            load_ship(&player);
            draw_cur_ship(13, COL_YELLOW, COL_GREEN, COL_GREEN);
        }
    } else if (player.boom > 0) {
        draw_boom(13, player.boom_x, player.boom_y, player.boom);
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
    boss_alive = enemy[0].alive && enemy[0].boss ? 1 : 0;
    boss_hull = boss_alive ? enemy[0].hull : 0;
}

/* atira com a nave corrente; angulo < 0 usa o rumo da nave */
static void fire_bullet(int owner, int angle)
{
    int i, a = angle < 0 ? cur.angle : angle & 15;
    for (i = 0; i < MAX_BULLET; i++) {
        if (bul_life[i] > 0)
            continue;
        bul_x[i] = cur.x + dir_x[a] * 9;
        bul_y[i] = cur.y + dir_y[a] * 9;
        bul_vx[i] = dir_x[a] * 3 + (cur.vx >> 1);
        bul_vy[i] = dir_y[a] * 3 + (cur.vy >> 1);
        bul_life[i] = 42;
        bul_owner[i] = (unsigned char)owner;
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
    score += enemy[i].boss ? 1000U : 150U + (unsigned int)wave * 10U;
    sfx_start(3);
    if (enemies_alive <= 0 && player.alive)
        wave_timer = 75;
}

/* integracao + rebate na moldura, sobre a nave corrente (cur).
 * Sem gravidade nem obstaculos: arena aberta, arrasto moderado
 * para a nave nao derivar para sempre. */
static void ship_physics(void)
{
    int px, py;
    cur.vx -= cur.vx >> 5;
    cur.vy -= cur.vy >> 5;
    cur.vx = iclamp(cur.vx, -52, 52);
    cur.vy = iclamp(cur.vy, -52, 52);
    cur.x += cur.vx;
    cur.y += cur.vy;
    px = cur.x >> 4;
    py = cur.y >> 4;
    if (px < ARENA_X0 + 7) {
        cur.x = (ARENA_X0 + 7) << 4;
        if (cur.vx < 0) cur.vx = -cur.vx >> 1;
    }
    if (px > ARENA_X1 - 7) {
        cur.x = (ARENA_X1 - 7) << 4;
        if (cur.vx > 0) cur.vx = -cur.vx >> 1;
    }
    if (py < ARENA_Y0 + 7) {
        cur.y = (ARENA_Y0 + 7) << 4;
        if (cur.vy < 0) cur.vy = -cur.vy >> 1;
    }
    if (py > ARENA_Y1 - 7) {
        cur.y = (ARENA_Y1 - 7) << 4;
        if (cur.vy > 0) cur.vy = -cur.vy >> 1;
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

static void update_player(int input)
{
    if (!player.alive)
        return;
    load_ship(&player);
    if (cur.cool > 0) cur.cool--;
    if (cur.invuln > 0) cur.invuln--;
    if (cur.rot_cool > 0) cur.rot_cool--;
    if (cur.rot_cool <= 0) {
        if (input & MOVE_LEFT) {
            cur.angle = (cur.angle + 15) & 15;
            cur.rot_cool = 2;
        } else if (input & MOVE_RIGHT) {
            cur.angle = (cur.angle + 1) & 15;
            cur.rot_cool = 2;
        }
    }
    cur.shield = 0;
    cur.thrusting = 0;
    if ((input & MOVE_DOWN) && cur.energy > 0) {
        cur.shield = 1;                 /* escudo: drena energia */
        cur.energy--;
        if ((frame_no & 7) == 0)
            sfx_start(4);
    } else if ((input & MOVE_UP) && cur.energy > 0) {
        cur.thrusting = 1;              /* propulsao: drena devagar */
        ship_thrust();
        if (frame_no & 1)
            cur.energy--;
    } else if (cur.energy < 100) {
        cur.energy += 2;                /* recarga */
        if (cur.energy > 100)
            cur.energy = 100;
    }
    if ((input & MOVE_FIRE) && cur.cool <= 0 &&
        cur.energy >= 4 && !cur.shield) {
        fire_bullet(0, -1);
        cur.energy -= 4;
        cur.cool = 8;
    }
    ship_physics();
    store_ship(&player);
}

/* posicoes do esquadrante em V (lider na frente, embaixo) */
static const signed char slot_x[MAX_ENEMY] = {0, -17, 17, -34, 34};
static const signed char slot_y[MAX_ENEMY] = {11, 0, 0, -11, -11};

/* ancora da formacao: oscila devagar pela metade de cima da arena */
static int form_ax, form_ay;
static void formation_anchor(void)
{
    form_ax = 64 + (tri(frame_no >> 1) >> 1);
    form_ay = 56 + (tri(frame_no >> 3) >> 2);
}

/* gira a nave corrente um passo rumo a "want", com cadencia */
static void turn_toward(int want, int cadence)
{
    int diff = (want - cur.angle) & 15;
    if (diff > 8)
        diff -= 16;
    if (cur.rot_cool <= 0 && diff != 0) {
        cur.angle = (cur.angle + (diff > 0 ? 1 : 15)) & 15;
        cur.rot_cool = cadence;
    }
}

/* acelera a nave corrente rumo ao ponto (tx,ty), com teto de vel. */
static void steer_to(int tx, int ty, int vmax)
{
    int dvx = iclamp((tx - (cur.x >> 4)) << 1, -vmax, vmax);
    int dvy = iclamp((ty - (cur.y >> 4)) << 1, -vmax, vmax);
    cur.vx += (dvx - cur.vx) >> 2;
    cur.vy += (dvy - cur.vy) >> 2;
    cur.thrusting = 1;
}

static void enemy_cool(int base, int floor_v, int jitter)
{
    cur.cool = base - wave * 2;
    if (cur.cool < floor_v)
        cur.cool = floor_v;
    cur.cool += rnd8() & jitter;
}

static void update_enemy(int i)
{
    int dx, dy, dist, want, diff;
    if (!enemy[i].alive)
        return;
    load_ship(&enemy[i]);
    if (cur.cool > 0) cur.cool--;
    if (cur.rot_cool > 0) cur.rot_cool--;
    cur.thrusting = 0;
    dx = (player.x >> 4) - (cur.x >> 4);
    dy = (player.y >> 4) - (cur.y >> 4);
    dist = iabs(dx) + iabs(dy);
    want = angle_to(dx, dy);
    diff = (want - cur.angle) & 15;
    if (diff > 8)
        diff -= 16;
    formation_anchor();
    if (cur.boss) {
        /* chefe: patrulha o topo e atira leque de 3 tiros */
        steer_to(64 + tri(frame_no >> 2), 46, 20);
        turn_toward(want, 3);
        if (player.alive && cur.cool <= 0) {
            fire_bullet(1, want - 2);
            fire_bullet(1, want);
            fire_bullet(1, want + 2);
            enemy_cool(86, 46, 0);
        }
    } else if (cur.state == 1) {
        /* mergulho: persegue o jogador acelerando */
        cur.state_t--;
        turn_toward(want, 2);
        ship_thrust();
        cur.thrusting = 1;
        if (player.alive && cur.cool <= 0 && iabs(diff) <= 1 &&
            dist < 115) {
            fire_bullet(1, -1);
            enemy_cool(40, 22, 15);
        }
        if (cur.state_t <= 0 || dist < 18)
            cur.state = 2;              /* passou: volta a formacao */
    } else {
        /* formacao (0) ou volta (2): busca o posto no V */
        steer_to(form_ax + slot_x[i], form_ay + slot_y[i],
                 cur.state == 2 ? 40 : 30);
        turn_toward(want, 3);
        if (cur.state == 2 &&
            iabs(form_ax + slot_x[i] - (cur.x >> 4)) < 5 &&
            iabs(form_ay + slot_y[i] - (cur.y >> 4)) < 5)
            cur.state = 0;
        /* tiro ocasional da formacao, so bem alinhado */
        if (player.alive && cur.state == 0 && cur.cool <= 0 &&
            diff == 0 && dist < 120) {
            fire_bullet(1, -1);
            enemy_cool(76, 34, 31);
        }
    }
    ship_physics();
    foe_x[i] = cur.x >> 4;
    foe_y[i] = cur.y >> 4;
    store_ship(&enemy[i]);
}

/* de tempos em tempos manda um esquadrante mergulhar (rodizio) */
static void update_dives(void)
{
    int tries;
    if (boss_alive || !player.alive || enemies_alive <= 0)
        return;
    if (dive_timer > 0) {
        dive_timer--;
        return;
    }
    dive_timer = 95 - wave * 6;
    if (dive_timer < 42)
        dive_timer = 42;
    for (tries = 0; tries < MAX_ENEMY; tries++) {
        int i = dive_next;
        dive_next = dive_next + 1 >= MAX_ENEMY ? 0 : dive_next + 1;
        if (enemy[i].alive && enemy[i].state == 0) {
            enemy[i].state = 1;
            enemy[i].state_t = 85;
            if (enemy[i].cool > 25)
                enemy[i].cool = 25;
            sfx_start(4);
            return;
        }
    }
}

static void update_bullets(void)
{
    int i, j, px, py, dx, dy;
    for (i = 0; i < MAX_BULLET; i++) {
        if (bul_life[i] == 0)
            continue;
        bul_life[i]--;
        bul_x[i] += bul_vx[i];
        bul_y[i] += bul_vy[i];
        px = bul_x[i] >> 4;
        py = bul_y[i] >> 4;
        if (bul_life[i] == 0 || px <= ARENA_X0 || px >= ARENA_X1 ||
            py <= ARENA_Y0 || py >= ARENA_Y1) {
            bul_life[i] = 0;
            continue;
        }
        if (bul_owner[i] == 0) {
            for (j = 0; j < MAX_ENEMY; j++) {
                int rr;
                if (!enemy[j].alive)
                    continue;
                dx = px - foe_x[j];
                dy = py - foe_y[j];
                rr = enemy[j].boss ? 13 : 7;
                if (dx * dx + dy * dy > rr * rr)
                    continue;
                bul_life[i] = 0;
                enemy[j].hull--;
                hits_count++;
                score += enemy[j].boss ? 50U : 25U;
                sfx_start(2);
                if (enemy[j].hull <= 0)
                    kill_enemy(j);
                break;
            }
        } else if (player.alive) {
            int rr = player.shield ? 11 : 7;
            dx = px - (player.x >> 4);
            dy = py - (player.y >> 4);
            if (dx * dx + dy * dy <= rr * rr) {
                bul_life[i] = 0;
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
    int i, dx, dy;
    if (!player.alive || player.invuln > 0)
        return;
    for (i = 0; i < MAX_ENEMY; i++) {
        if (!enemy[i].alive)
            continue;
        dx = (player.x >> 4) - foe_x[i];
        dy = (player.y >> 4) - foe_y[i];
        if (dx * dx + dy * dy > 13 * 13)
            continue;
        player.vx += dx >= 0 ? 20 : -20;
        player.vy += dy >= 0 ? 20 : -20;
        enemy[i].vx -= dx >= 0 ? 20 : -20;
        enemy[i].vy -= dy >= 0 ? 20 : -20;
        if (!player.shield)
            damage_player(15);
        break;
    }
}

/* ---------------- ondas e partida ---------------- */
static void spawn_player(void)
{
    memset(&player, 0, sizeof(player));
    player.x = 64 << 4;
    player.y = 158 << 4;
    player.vy = -12;
    player.angle = 12;                  /* mirando para cima */
    player.hull = 100;
    player.energy = 100;
    player.alive = 1;
    player.invuln = 75;
}

static void spawn_wave(void)
{
    int i, n, boss_wave;
    boss_wave = (wave & 3) == 0;
    n = boss_wave ? 3 : (wave == 1 ? 3 : (wave == 2 ? 4 : MAX_ENEMY));
    enemies_alive = n;
    dive_timer = 110;
    dive_next = 0;
    formation_anchor();
    for (i = 0; i < MAX_ENEMY; i++) {
        memset(&cur, 0, sizeof(cur));
        foe_x[i] = -50;
            if (i < n) {
            if (boss_wave && i == 0) {
                cur.x = 64 << 4;
                cur.y = 46 << 4;
                cur.hull = 16 + wave;
                cur.boss = 1;
                cur.cool = 70;
            } else {
                cur.x = (form_ax + slot_x[i]) << 4;
                cur.y = (form_ay + slot_y[i]) << 4;
                cur.hull = boss_wave ? 3
                           : (wave < 3 ? 2 : (wave < 7 ? 3 : 4));
                cur.cool = 55 + i * 22;
            }
            cur.angle = 4;              /* mirando para baixo */
            cur.alive = 1;
            foe_x[i] = cur.x >> 4;
            foe_y[i] = cur.y >> 4;
        }
        store_ship(&enemy[i]);
    }
    for (i = 0; i < MAX_BULLET; i++)
        bul_life[i] = 0;
    draw_arena();
    sync_exposed();
    draw_hud(1);
}

static void draw_banner(const char *line1, const char *line2)
{
    rect_fast(20, 82, 88, 30, COL_GREEN);
    rect_fast(22, 84, 84, 26, COL_BLUE);
    draw_text_c(88, line1, COL_YELLOW, 1);
    draw_text_c(98, line2, COL_GREEN, 1);
}

static void draw_wave_banner(void)
{
    char buf[10];
    buf[0] = 'O'; buf[1] = 'N'; buf[2] = 'D';
    buf[3] = 'A'; buf[4] = ' ';
    buf[5] = (char)('0' + (wave / 10) % 10);
    buf[6] = (char)('0' + wave % 10);
    buf[7] = 0;
    draw_banner(buf, (wave & 3) == 0 ? "ALERTA: CHEFE"
                                     : "ESQUADRAO INIMIGO");
}

static int play_game(void)
{
    int input, dt, step;
    unsigned int last_tick;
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
    last_tick = ticks;
    for (;;) {
        frame_wait();
        dt = (int)(ticks - last_tick) / 12;
        last_tick = ticks;
        if (dt < 1) dt = 1;
        if (dt > 3) dt = 3;
        frame_no += dt;                 /* tempo de jogo, em passos */
        input = read_input();
        erase_entities();
        for (step = 0; step < dt; step++) {
            int i;
            update_player(input);
            update_dives();
            for (i = 0; i < MAX_ENEMY; i++) {
                update_enemy(i);
                if (enemy[i].boom > 0)
                    enemy[i].boom--;
            }
            update_bullets();
            ship_collisions();
            if (player.boom > 0)
                player.boom--;
        }
        if (!player.alive && death_timer > 0) {
            death_timer -= dt;
            if (death_timer <= 0) {
                if (lives <= 0) {
                    sync_exposed();
                    return 0;
                }
                spawn_player();
            }
        }
        if (wave_timer > 0 && player.alive) {
            wave_timer -= dt;
            if (wave_timer <= 0) {
                wave++;
                player.hull += 30;
                if (player.hull > 100)
                    player.hull = 100;
                player.energy = 100;
                spawn_wave();
                sfx_start(5);
                draw_wave_banner();
                wave_timer = -45;   /* segura a faixa um pouco */
            }
        } else if (wave_timer < 0) {
            wave_timer += dt;
            if (wave_timer >= 0) {
                wave_timer = 0;
                draw_arena();
                sync_exposed();
                draw_hud(1);
            }
        }
        draw_entities();
        if (wave_timer < 0 && (frame_no & 3) == 0)
            draw_wave_banner();         /* faixa: redesenha 1/4 */
        sync_exposed();
        draw_hud(0);
        sfx_tick(dt);
    }
}

/* ---------------- titulo e fim de jogo -------------------------- */
static void draw_title(void)
{
    int i;
    wave = 1;
    lives = 3;
    score = 0;
    spawn_player();
    player.invuln = 0;
    player.y = 118 << 4;
    formation_anchor();
    for (i = 0; i < MAX_ENEMY; i++) {
        memset(&cur, 0, sizeof(cur));
        cur.x = (form_ax + slot_x[i]) << 4;
        cur.y = (form_ay + 14 + slot_y[i]) << 4;
        cur.angle = 4;
        cur.alive = 1;
        store_ship(&enemy[i]);
        foe_x[i] = cur.x >> 4;
        foe_y[i] = cur.y >> 4;
    }
    for (i = 0; i < MAX_BULLET; i++)
        bul_life[i] = 0;
    draw_arena();
    rect_fast(0, 0, 128, HUD_H, COL_BLUE);
    draw_text_c(20, "GALAXY", COL_RED, 2);
    draw_text_c(18, "GALAXY", COL_YELLOW, 2);
    draw_text_c(34, "FIGHT", COL_RED, 2);
    draw_text_c(32, "FIGHT", COL_YELLOW, 2);
    draw_entities();
    rect_fast(0, 130, 128, 62, COL_BLUE);
    draw_text_c(132, "ESQUADROES E CHEFES", COL_YELLOW, 1);
    draw_text_c(142, "O P GIRA  Q ACELERA", COL_GREEN, 1);
    draw_text_c(150, "M ATIRA  A ESCUDO", COL_GREEN, 1);
    draw_text_c(160, "CHEFE A CADA 4 ONDAS", COL_RED, 1);
    draw_text_c(172, "MARCELO COELHO SILVA", COL_YELLOW, 1);
    sync_exposed();
}

static void title_screen(void)
{
    int input, prev = 0xFFFF;
    draw_title();
    for (;;) {
        input = read_input();
        if ((input & MOVE_FIRE) && !(prev & MOVE_FIRE)) {
            control_joystick_mode =
                input_fire_joy && !input_fire_key ? 1 : 0;
            return;
        }
        prev = input;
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

static void game_over_screen(void)
{
    int input, prev = 0xFFFF;
    erase_entities();
    rect_fast(14, 52, 100, 84, COL_GREEN);
    rect_fast(16, 54, 96, 80, COL_BLUE);
    draw_text_c(64, "FIM DE JOGO", COL_RED, 2);
    draw_text_c(62, "FIM DE JOGO", COL_YELLOW, 2);
    draw_text(28, 86, "PONTOS", COL_GREEN, 1);
    draw_num(56, 86, score, 6, COL_YELLOW);
    draw_text(28, 106, "ABATES", COL_GREEN, 1);
    draw_num(56, 106, (unsigned int)kills, 2, COL_YELLOW);
    draw_text(28, 116, "RECORDE", COL_GREEN, 1);
    draw_num(60, 116, hi_score, 6, COL_YELLOW);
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
