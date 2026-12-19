/*
 * DUAL ALIEN MC-1000 - conversao homebrew para o CCE MC-1000
 * ----------------------------------------------------------
 * Recriacao original, escrita do zero em C (z88dk, alvo +mc1000),
 * inspirada na mecanica classica do Dual Alien (AX-2, ASCII,
 * 1982, NEC PC-6001 Mode 1): mistura de Pac-Man e puzzle num
 * labirinto, em que a nave tem DUAS FACES (verde e vermelha) e
 * troca de cor com o botao de fogo. Alienigena da MESMA cor da
 * face ativa foge da nave e pode ser cacado (+200); alienigena
 * da OUTRA cor caca a nave e mata no contato. Comer toda a
 * energia do labirinto passa de nivel. Nenhum codigo, grafico
 * ou som do original foi copiado; labirintos, desenhos e sons
 * sao originais, feitos para o hardware do MC-1000.
 * Credito: Preparado pelo Dr. Marcelo Coelho Silva, advogado
 * OAB-ES 28266.
 *
 * Motor reaproveitado dos portes anteriores (Freeway/H.E.R.O./
 * Pitfall! MC-1000, provados no MAME4droid do Marcelo):
 *  - Modo de jogo do MC-1000: fita principal -subtype=gaming
 *    (TLOAD, origem 0x0100, entrada 0x0200), pagina de variaveis
 *    0x0100-0x01FF reinicializada na partida, placar espelhado em
 *    MC_SCOREA/MC_SCOREB e IRQ da ROM NAO encadeada.
 *  - MC6847 em CG6: 128x192, 4 cores, VRAM em 0x8000, porta
 *    0x80 = 0x98 (CSS=0: verde/amarelo/azul/vermelho). CSS=0 e o
 *    certo aqui: o jogo inteiro gira em torno do par verde x
 *    vermelho (as duas faces e os dois tipos de alienigena),
 *    com azul de fundo espacial/corredores e amarelo para a
 *    energia e o cristal. O CSS=1 (buff/ciano/magenta/laranja)
 *    nao tem verde nem vermelho, e magenta x laranja sao
 *    proximos demais para ler "cacador ou presa" de relance.
 *  - Desenho incremental: labirinto desenhado uma vez por nivel;
 *    dentro do nivel so as entidades que mudam sao apagadas
 *    (save-under: bytes da VRAM sob o sprite guardados antes de
 *    desenhar e restaurados ao apagar, em ordem inversa) e
 *    redesenhadas. Nada de apagar a tela toda a cada quadro.
 *  - AY-3-8910 direto, reg7 reescrito a cada varredura da matriz.
 *  - Joystick 1 em paralelo a linha Y1 (sobe=I, desce=Q,
 *    esquerda=Y, direita=1, fogo=9). Quem comeca escolhe o modo:
 *    fogo = joystick (Q desce); M/espaco = teclado (Q sobe,
 *    A desce, O/P lados, M/espaco troca a face). Sem isso Q
 *    geraria sobe+desce e cancelaria.
 *  - IRQ propria de 368 Hz so contando ticks; movimento
 *    compensado por dt (passos por quadro).
 *
 * Controles: direcoes movem a nave no labirinto; fogo (M/espaco
 * no teclado) troca a face verde/vermelha.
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

#define GRID_W      16
#define GRID_H      20
#define CELL        8
#define OY          16          /* topo do labirinto (abaixo HUD) */
#define NALIEN      4
#define FACE_GREEN  0
#define FACE_RED    1

/* direcoes: 0 direita, 1 esquerda, 2 cima, 3 baixo */
static const signed char dir_dx[4] = { 1, -1, 0, 0 };
static const signed char dir_dy[4] = { 0, 0, -1, 1 };
static const unsigned char dir_rev[4] = { 1, 0, 3, 2 };
static const unsigned char face_col[2] = { COL_GREEN, COL_RED };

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
    {'J', {3,1,1,5,2}}, {'K', {5,5,6,5,5}}, {'L', {4,4,4,4,7}},
    {'M', {5,7,7,5,5}}, {'N', {5,7,7,7,5}}, {'O', {2,5,5,5,2}},
    {'P', {6,5,6,4,4}}, {'Q', {2,5,5,6,3}}, {'R', {6,5,6,5,5}},
    {'S', {3,4,2,1,6}}, {'T', {7,2,2,2,2}}, {'U', {5,5,5,5,7}},
    {'V', {5,5,5,5,2}}, {'W', {5,5,7,7,5}}, {'X', {5,5,2,5,5}},
    {'Y', {5,5,2,2,2}}, {'Z', {7,1,2,4,7}},
    {'-', {0,0,7,0,0}}, {'!', {2,2,2,0,2}}, {':', {0,2,0,2,0}},
    {'/', {1,1,2,4,4}}, {'.', {0,0,0,0,2}},
    {0, {0,0,0,0,0}}
};

static void draw_text(int x, int y, const char *s, unsigned char c,
                      int scale)
{
    int r, col, idx, dx, dy;
    const struct glyph *g;
    for (; *s; s++) {
        /* fonte em ordem: espaco, 0-9, A-Z, - ! : / . */
        if (*s >= '0' && *s <= '9') idx = *s - '0' + 1;
        else if (*s >= 'A' && *s <= 'Z') idx = *s - 'A' + 11;
        else if (*s == '-') idx = 37;
        else if (*s == '!') idx = 38;
        else if (*s == ':') idx = 39;
        else if (*s == '/') idx = 40;
        else if (*s == '.') idx = 41;
        else idx = 0;
        g = font + idx;
        dy = 0;
        for (r = 0; r < 5; r++) {
            dx = 0;
            for (col = 0; col < 3; col++) {
                if (g->rows[r] & (4 >> col)) {
                    if (scale == 1)
                        plot(x + col, y + r, c);
                    else
                        rect_fast(x + dx, y + dy, scale, scale, c);
                }
                dx += scale;
            }
            dy += scale;
        }
        x += scale + scale + scale + scale;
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
 * Canal A: efeitos. Ruido no canal C: explosao.
 * Mixer 0x5C: IOA saida (bit6=1), IOB entrada (bit7=0), tom A
 * ligado, tons B/C desligados, ruido so no C. A varredura da
 * matriz reescreve este mesmo valor no reg7. */

static int sfx_frames;
static int sfx_kind; /*1 troca face 2 energia 3 caca alien
                        4 morte 5 cristal 6 nivel 7 vida extra*/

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
    if (kind == 1) sfx_frames = 12;
    else if (kind == 2) sfx_frames = 5;
    else if (kind == 3) sfx_frames = 30;
    else if (kind == 4) sfx_frames = 45;
    else if (kind == 5) sfx_frames = 36;
    else if (kind == 6) sfx_frames = 60;
    else sfx_frames = 48;
}

int face;           /* face ativa: 0 verde, 1 vermelha */

static void sfx_tick(int dt)
{
    if (sfx_frames <= 0)
        return;
    sfx_frames -= dt;
    if (sfx_frames <= 0) {
        ay_tone(0, 0, 0);
        ay_noise(16, 0);
    } else if (sfx_kind == 1) {
        /* troca de face: sobe p/ verde, desce p/ vermelha */
        if (face == FACE_GREEN)
            ay_tone(0, 80 + sfx_frames * 22, 11);
        else
            ay_tone(0, 340 - sfx_frames * 22, 11);
    } else if (sfx_kind == 2) {
        ay_tone(0, 120, 7);                    /* energia */
    } else if (sfx_kind == 3) {
        ay_tone(0, 200 - ((30 - sfx_frames) / 6) * 30, 12);
        ay_noise(6, 8);                        /* caca */
    } else if (sfx_kind == 4) {
        ay_tone(0, 90 + (45 - sfx_frames) * 12, 12);
        ay_noise(10, 10);                      /* morte */
    } else if (sfx_kind == 5) {
        ay_tone(0, 160 - ((36 - sfx_frames) / 9) * 28, 11);
    } else if (sfx_kind == 6) {
        ay_tone(0, 255 - ((60 - sfx_frames) / 12) * 36, 11);
    } else {
        ay_tone(0, 220 - ((48 - sfx_frames) / 12) * 36, 11);
    }
}

/* ---------------- estado exposto (smoke test le pelo .map) ------- */
int player_x, player_y;
int player_dir;
unsigned int score;
int lives;
int level;
int pellets_left;
int aliens_eaten;
int flips_count;
int deaths_count;
int crystal_active;
int alien_x[NALIEN], alien_y[NALIEN];
int alien_color[NALIEN];        /* 0 verde, 1 vermelho */
int alien_active[NALIEN];

static unsigned int hi_score;
static int wanted_dir;
static int player_moving;
static int invuln;
static int flip_cool;
static int frame_no;
static int step_no;
static int maze_idx;
static int pellets_eaten;
static int extra_life_given;
static unsigned int rng_state;
static int alien_dir[NALIEN];
static int alien_timer[NALIEN];
static int alien_age[NALIEN];
static int crystal_timer;
#define CRYSTAL_CX 7
#define CRYSTAL_CY 9

/* labirintos originais 16x20, todos com corredores conectados;
 * centro (7,9)-(8,10) e a base da nave (7,18) sempre abertos */
static const char *const mazes[3][GRID_H] = {
    {
        "################",
        "#......##......#",
        "#.####.##.####.#",
        "#.#..........#.#",
        "#.#.###..###.#.#",
        "#...#......#...#",
        "###.#.####.#.###",
        "#...#......#...#",
        "#.###.#..#.###.#",
        "#.....#..#.....#",
        "#.....#..#.....#",
        "#.###.#..#.###.#",
        "#...#......#...#",
        "###.#.####.#.###",
        "#...#......#...#",
        "#.#.###..###.#.#",
        "#.#..........#.#",
        "#.###.#..#.###.#",
        "#.....#..#.....#",
        "################"
    },
    {
        "################",
        "#....#....#....#",
        "#.##.#.##.#.##.#",
        "#.#....##....#.#",
        "#.#.########.#.#",
        "#...#......#...#",
        "#.###.####.###.#",
        "#.....#..#.....#",
        "###.#.#..#.#.###",
        "#...#......#...#",
        "#...#......#...#",
        "###.#.#..#.#.###",
        "#.....#..#.....#",
        "#.###.####.###.#",
        "#...#......#...#",
        "#.#.########.#.#",
        "#.#....##....#.#",
        "#.##.#.##.#.##.#",
        "#....#....#....#",
        "################"
    },
    {
        "################",
        "#..#........#..#",
        "#..#.######.#..#",
        "#....#....#....#",
        "####.#.##.#.####",
        "#......##......#",
        "#.####.##.####.#",
        "#.#..........#.#",
        "#.#.###..###.#.#",
        "#...#......#...#",
        "#...#......#...#",
        "#.#.###..###.#.#",
        "#.#..........#.#",
        "#.####.##.####.#",
        "#......##......#",
        "####.#.##.#.####",
        "#....#....#....#",
        "#..#.######.#..#",
        "#..#........#..#",
        "################"
    }
};

/* energia: 1 bit por celula (2 bytes por linha) */
static unsigned char pellet[GRID_H][2];

/* paredes do labirinto atual em bitmap (1 bit por celula),
 * montado uma vez por nivel: wall_at nao indexa a tabela de
 * strings no caminho quente do movimento */
static unsigned char wall_bits[GRID_H][2];

static void build_walls(void)
{
    int cx, cy;
    for (cy = 0; cy < GRID_H; cy++) {
        const char *row = mazes[maze_idx][cy];
        wall_bits[cy][0] = 0;
        wall_bits[cy][1] = 0;
        for (cx = 0; cx < GRID_W; cx++)
            if (row[cx] == '#')
                wall_bits[cy][cx >> 3] |=
                    (unsigned char)(1 << (cx & 7));
    }
}

static int wall_at(int cx, int cy)
{
    if (cx < 0 || cx >= GRID_W || cy < 0 || cy >= GRID_H)
        return 1;
    return (wall_bits[cy][cx >> 3] >> (cx & 7)) & 1;
}

static int pellet_at(int cx, int cy)
{
    return (pellet[cy][cx >> 3] >> (cx & 7)) & 1;
}

static void pellet_clear(int cx, int cy)
{
    pellet[cy][cx >> 3] &= (unsigned char)~(1 << (cx & 7));
}

static unsigned int rng_next(void)
{
    /* xorshift16: sem multiplicacao de biblioteca */
    rng_state ^= (unsigned int)(rng_state << 7);
    rng_state ^= (unsigned int)(rng_state >> 9);
    rng_state ^= (unsigned int)(rng_state << 8);
    return rng_state;
}

/* save-under: bytes da VRAM sob cada entidade, restaurados ao
 * apagar na ordem inversa do desenho (cristal, alienigenas,
 * nave), para sobreposicoes nao deixarem rastro */
#define NSAVE 6
static unsigned char save_buf[NSAVE][32];
static unsigned char save_bx[NSAVE], save_y[NSAVE], save_on[NSAVE];

static void save_under(int slot, int x, int y)
{
    int bx = x >> 2, r;
    unsigned char *dst = save_buf[slot];
    const unsigned char *src;
    if (bx < 0) bx = 0;
    if (bx > 28) bx = 28;
    save_bx[slot] = (unsigned char)bx;
    save_y[slot] = (unsigned char)y;
    save_on[slot] = 1;
    src = (const unsigned char *)(0x8000 + y * 32 + bx);
    for (r = 0; r < CELL; r++, src += 32, dst += 4) {
        dst[0] = src[0]; dst[1] = src[1];
        dst[2] = src[2]; dst[3] = src[3];
    }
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
    for (r = 0; r < CELL; r++, dst += 32, src += 4) {
        dst[0] = src[0]; dst[1] = src[1];
        dst[2] = src[2]; dst[3] = src[3];
    }
}

static void mirror_score(void)
{
    unsigned int v = score / 10;
    unsigned int h = hi_score / 10;
    *(volatile unsigned char *)0x0123 =
        (unsigned char)(v > 255 ? 255 : v);
    *(volatile unsigned char *)0x0124 =
        (unsigned char)(h > 255 ? 255 : h);
}

static void add_score(int points)
{
    score = (unsigned int)((int)score + points);
    if (score > 60000U)
        score = 60000U;
    if (!extra_life_given && score >= 10000U) {
        extra_life_given = 1;
        lives++;
        sfx_start(7);
    }
}

/* ---------------- HUD e faixa inferior ---------------- */
static int hud_score, hud_lives, hud_level, hud_face, hud_pellets;

static void draw_hud(int force)
{
    int i;
    if (force) {
        rect_fast(0, 0, 128, OY, COL_BLUE);
        rect_fast(0, OY - 1, 128, 1, COL_GREEN);
        draw_text(2, 2, "PONTOS", COL_GREEN, 1);
        draw_text(2, 9, "NIVEL", COL_GREEN, 1);
        draw_text(62, 2, "VIDAS", COL_GREEN, 1);
        draw_text(62, 9, "RECORDE", COL_GREEN, 1);
        hud_score = hud_lives = hud_level = -1;
    }
    if ((int)score != hud_score) {
        hud_score = (int)score;
        rect_fast(28, 2, 20, 5, COL_BLUE);
        draw_num(28, 2, score, 5, COL_YELLOW);
        mirror_score();
    }
    if (level != hud_level) {
        hud_level = level;
        rect_fast(24, 9, 12, 5, COL_BLUE);
        draw_num(24, 9, (unsigned int)level, 2, COL_YELLOW);
        rect_fast(92, 9, 20, 5, COL_BLUE);
        draw_num(92, 9, hi_score, 5, COL_YELLOW);
    }
    if (lives != hud_lives) {
        hud_lives = lives;
        rect_fast(86, 1, 30, 7, COL_BLUE);
        for (i = 0; i < lives && i < 5; i++) {
            rect_fast(87 + i * 6, 2, 2, 2, COL_GREEN);
            rect_fast(89 + i * 6, 2, 2, 2, COL_RED);
            rect_fast(88 + i * 6, 4, 2, 2, COL_YELLOW);
        }
    }
}

static void draw_bottom(int force)
{
    if (force) {
        rect_fast(0, OY + GRID_H * CELL, 128, 16, COL_BLUE);
        rect_fast(0, OY + GRID_H * CELL, 128, 1, COL_GREEN);
        draw_text(2, 179, "FACE", COL_GREEN, 1);
        draw_text(62, 179, "ENERGIA", COL_GREEN, 1);
        draw_text_c(186, "MESMA COR CACA - OUTRA FOGE",
                    COL_YELLOW, 1);
        hud_face = hud_pellets = -1;
    }
    if (face != hud_face) {
        hud_face = face;
        rect_fast(20, 178, 40, 7, COL_BLUE);
        rect_fast(20, 179, 5, 5, face_col[face]);
        draw_text(27, 179, face == FACE_GREEN ? "VERDE" : "VERM",
                  face_col[face], 1);
    }
    if (pellets_left != hud_pellets) {
        hud_pellets = pellets_left;
        rect_fast(92, 179, 12, 5, COL_BLUE);
        draw_num(92, 179, (unsigned int)pellets_left, 3, COL_YELLOW);
    }
}

/* labirinto inteiro: so na troca de nivel/morte/titulo.
 * Fundo azul de uma vez, paredes em trechos horizontais com
 * faixa amarela de tijolo e energia por poke direto na VRAM
 * (2x2 amarelo no centro da celula), para a troca de nivel
 * nao demorar segundos. */
static void draw_maze(void)
{
    int cx, cy;
    unsigned char *vram = (unsigned char *)0x8000;
    draw_hud(1);
    draw_bottom(1);
    rect_fast(0, OY, 128, GRID_H * CELL, COL_BLUE);
    for (cy = 0; cy < GRID_H; cy++) {
        int y = OY + cy * CELL;
        cx = 0;
        while (cx < GRID_W) {
            int run;
            if (!wall_at(cx, cy)) {
                cx++;
                continue;
            }
            run = 1;
            while (cx + run < GRID_W && wall_at(cx + run, cy))
                run++;
            rect_fast(cx * CELL, y, run * CELL, CELL, COL_GREEN);
            rect_fast(cx * CELL, y + 4, run * CELL, 1, COL_YELLOW);
            cx += run;
        }
        for (cx = 0; cx < GRID_W; cx++)
            if (!wall_at(cx, cy) && pellet_at(cx, cy)) {
                unsigned char *p = vram + (y + 3) * 32 + cx * 2;
                p[0] = (unsigned char)((p[0] & 0xFC) | 0x01);
                p[1] = (unsigned char)((p[1] & 0x3F) | 0x40);
                p[32] = (unsigned char)((p[32] & 0xFC) | 0x01);
                p[33] = (unsigned char)((p[33] & 0x3F) | 0x40);
            }
    }
}

/* ---------------- entidades: apagar / desenhar ------------------- */
/* Sprites originais 8x8 (mascara+dados, wb=2) desenhados com o
 * blit em assembly dos portes anteriores: uma chamada por
 * entidade, em vez de dezenas de rect/plot por quadro.
 * Nave: metade esquerda = face ativa, direita = a outra cor;
 * trocar a face usa o sprite invertido. Alienigena: quem caca
 * (outra cor) tem olhos de 2px, quem foge (mesma cor) de 1px;
 * pes alternam em 2 quadros. */
static const unsigned char spr_ship_green[] = { 0x03,0x00,0xC0,0xC0,0x0F,0x00,0xF0,0xF0,0x3F,0x00,0xFC,0xFC,0xFF,0x02,0xFF,0xBF,0xFF,0x00,0xFF,0xFF,0x3F,0x00,0xFC,0xFC,0x0F,0x00,0xF0,0xF0,0x03,0x00,0xC0,0xC0 }; /* 8x8 wb=2 */
static const unsigned char spr_ship_red[] = { 0x03,0x03,0xC0,0x00,0x0F,0x0F,0xF0,0x00,0x3F,0x3F,0xFC,0x00,0xFF,0xFE,0xFF,0x80,0xFF,0xFF,0xFF,0x00,0x3F,0x3F,0xFC,0x00,0x0F,0x0F,0xF0,0x00,0x03,0x03,0xC0,0x00 }; /* 8x8 wb=2 */
static const unsigned char spr_alien_green_0_0[] = { 0x30,0x00,0x0C,0x00,0x0F,0x00,0xF0,0x00,0x3F,0x00,0xFC,0x00,0x3F,0x08,0xFC,0x20,0x3F,0x00,0xFC,0x00,0x3F,0x02,0xFC,0x80,0x0F,0x00,0xF0,0x00,0x0F,0x00,0xF0,0x00 }; /* 8x8 wb=2 */
static const unsigned char spr_alien_green_0_1[] = { 0x30,0x00,0x0C,0x00,0x0F,0x00,0xF0,0x00,0x3F,0x00,0xFC,0x00,0x3F,0x08,0xFC,0x20,0x3F,0x00,0xFC,0x00,0x3F,0x02,0xFC,0x80,0x0F,0x00,0xF0,0x00,0x3C,0x00,0x3C,0x00 }; /* 8x8 wb=2 */
static const unsigned char spr_alien_green_1_0[] = { 0x30,0x00,0x0C,0x00,0x0F,0x00,0xF0,0x00,0x3F,0x00,0xFC,0x00,0x3F,0x08,0xFC,0x20,0x3F,0x08,0xFC,0x20,0x3F,0x02,0xFC,0x80,0x0F,0x00,0xF0,0x00,0x0F,0x00,0xF0,0x00 }; /* 8x8 wb=2 */
static const unsigned char spr_alien_green_1_1[] = { 0x30,0x00,0x0C,0x00,0x0F,0x00,0xF0,0x00,0x3F,0x00,0xFC,0x00,0x3F,0x08,0xFC,0x20,0x3F,0x08,0xFC,0x20,0x3F,0x02,0xFC,0x80,0x0F,0x00,0xF0,0x00,0x3C,0x00,0x3C,0x00 }; /* 8x8 wb=2 */
static const unsigned char spr_alien_red_0_0[] = { 0x30,0x30,0x0C,0x0C,0x0F,0x0F,0xF0,0xF0,0x3F,0x3F,0xFC,0xFC,0x3F,0x0B,0xFC,0xE0,0x3F,0x3F,0xFC,0xFC,0x3F,0x3E,0xFC,0xBC,0x0F,0x0F,0xF0,0xF0,0x0F,0x0F,0xF0,0xF0 }; /* 8x8 wb=2 */
static const unsigned char spr_alien_red_0_1[] = { 0x30,0x30,0x0C,0x0C,0x0F,0x0F,0xF0,0xF0,0x3F,0x3F,0xFC,0xFC,0x3F,0x0B,0xFC,0xE0,0x3F,0x3F,0xFC,0xFC,0x3F,0x3E,0xFC,0xBC,0x0F,0x0F,0xF0,0xF0,0x3C,0x3C,0x3C,0x3C }; /* 8x8 wb=2 */
static const unsigned char spr_alien_red_1_0[] = { 0x30,0x30,0x0C,0x0C,0x0F,0x0F,0xF0,0xF0,0x3F,0x3F,0xFC,0xFC,0x3F,0x0B,0xFC,0xE0,0x3F,0x0B,0xFC,0xE0,0x3F,0x3E,0xFC,0xBC,0x0F,0x0F,0xF0,0xF0,0x0F,0x0F,0xF0,0xF0 }; /* 8x8 wb=2 */
static const unsigned char spr_alien_red_1_1[] = { 0x30,0x30,0x0C,0x0C,0x0F,0x0F,0xF0,0xF0,0x3F,0x3F,0xFC,0xFC,0x3F,0x0B,0xFC,0xE0,0x3F,0x0B,0xFC,0xE0,0x3F,0x3E,0xFC,0xBC,0x0F,0x0F,0xF0,0xF0,0x3C,0x3C,0x3C,0x3C }; /* 8x8 wb=2 */
static const unsigned char spr_crystal[] = { 0x00,0x00,0x00,0x00,0x03,0x01,0xC0,0x40,0x0F,0x05,0xF0,0x50,0x3F,0x15,0xFC,0x14,0x3F,0x15,0xFC,0x74,0x0F,0x05,0xF0,0x50,0x03,0x01,0xC0,0x40,0x00,0x00,0x00,0x00 }; /* 8x8 wb=2 */
static const unsigned char *const spr_ship[2] = { spr_ship_green, spr_ship_red };
static const unsigned char *const spr_alien[8] = { spr_alien_green_0_0, spr_alien_green_0_1, spr_alien_green_1_0, spr_alien_green_1_1, spr_alien_red_0_0, spr_alien_red_0_1, spr_alien_red_1_0, spr_alien_red_1_1 };
static void blit_sprite(int x, int y, int wb, int h,
                        const unsigned char *spr, int mirror);
#asm
_blit_sprite:
    push ix
    ld ix,0
    add ix,sp
    ld a,(ix+4)         ; mirror
    ld (bs_mirror),a
    ld l,(ix+6)         ; spr
    ld h,(ix+7)
    ld (bs_spr),hl
    ld a,(ix+8)         ; h
    ld (bs_h),a
    ld a,(ix+10)        ; wb
    ld (bs_wb),a
    ld l,(ix+12)        ; y
    ld h,0
    add hl,hl
    add hl,hl
    add hl,hl
    add hl,hl
    add hl,hl
    ld de,$8000
    add hl,de
    ld a,(ix+14)        ; x
    ld b,a
    srl a
    srl a
    ld e,a
    ld d,0
    add hl,de
    ld (bs_dst),hl
    ld a,b
    and 3
    add a,a
    ld (bs_shift),a
    pop ix
bs_row:
    xor a
    ld (bs_pm),a
    ld (bs_pd),a
    ld (bs_col),a
bs_col_loop:
    xor a
    ld (bs_m),a
    ld (bs_d),a
    ld a,(bs_col)
    ld b,a
    ld a,(bs_wb)
    cp b
    jr z,bs_have
    jr c,bs_have
    ld a,(bs_mirror)
    or a
    jr z,bs_idx_ok
    ld a,(bs_wb)
    dec a
    sub b
    ld b,a
bs_idx_ok:
    ld a,b
    add a,a
    ld e,a
    ld d,0
    ld hl,(bs_spr)
    add hl,de
    ld a,(hl)
    ld (bs_m),a
    inc hl
    ld a,(hl)
    ld (bs_d),a
    ld a,(bs_mirror)
    or a
    jr z,bs_have
    ld a,(bs_m)
    call bs_mirror_byte
    ld (bs_m),a
    ld a,(bs_d)
    call bs_mirror_byte
    ld (bs_d),a
bs_have:
    ld a,(bs_shift)
    or a
    jr z,bs_noshift
    ld b,a
    ld a,(bs_m)
    call bs_shr
    ld c,a
    ld a,(bs_shift)
    ld b,a
    ld a,8
    sub b
    ld b,a
    ld a,(bs_pm)
    call bs_shl
    or c
    ld (bs_om),a
    ld a,(bs_shift)
    ld b,a
    ld a,(bs_d)
    call bs_shr
    ld c,a
    ld a,(bs_shift)
    ld b,a
    ld a,8
    sub b
    ld b,a
    ld a,(bs_pd)
    call bs_shl
    or c
    ld (bs_od),a
    jr bs_write
bs_noshift:
    ld a,(bs_m)
    ld (bs_om),a
    ld a,(bs_d)
    ld (bs_od),a
bs_write:
    ld a,(bs_om)
    or a
    jr z,bs_next
    ld hl,(bs_dst)
    ld a,(bs_col)
    ld e,a
    ld d,0
    add hl,de
    ld a,(bs_om)
    cpl
    and (hl)
    ld b,a
    ld a,(bs_od)
    or b
    ld (hl),a
bs_next:
    ld a,(bs_m)
    ld (bs_pm),a
    ld a,(bs_d)
    ld (bs_pd),a
    ld a,(bs_col)
    inc a
    ld (bs_col),a
    ld b,a
    ld a,(bs_wb)
    cp b
    jp nc,bs_col_loop
    ld hl,(bs_spr)
    ld a,(bs_wb)
    add a,a
    ld e,a
    ld d,0
    add hl,de
    ld (bs_spr),hl
    ld hl,(bs_dst)
    ld de,32
    add hl,de
    ld (bs_dst),hl
    ld a,(bs_h)
    dec a
    ld (bs_h),a
    jp nz,bs_row
    ret
bs_mirror_byte:
    ld b,a
    srl a
    srl a
    and $33
    ld c,a
    ld a,b
    sla a
    sla a
    and $CC
    or c
    rlca
    rlca
    rlca
    rlca
    ret
bs_shr:
    srl a
    djnz bs_shr
    ret
bs_shl:
    sla a
    djnz bs_shl
    ret
bs_dst: dw 0
bs_spr: dw 0
bs_wb: db 0
bs_h: db 0
bs_shift: db 0
bs_mirror: db 0
bs_col: db 0
bs_m: db 0
bs_d: db 0
bs_pm: db 0
bs_pd: db 0
bs_om: db 0
bs_od: db 0
#endasm

static void draw_ship(int x, int y)
{
    blit_sprite(x, y, 2, 8, spr_ship[face], 0);
    if (player_dir == 0) plot(x + 7, y + 3, COL_YELLOW);
    else if (player_dir == 1) plot(x, y + 3, COL_YELLOW);
    else if (player_dir == 2) plot(x + 3, y, COL_YELLOW);
    else plot(x + 3, y + 7, COL_YELLOW);
}

static void draw_alien(int i)
{
    int hunting = alien_color[i] != face;
    int step = (step_no >> 2) & 1;
    int idx = ((alien_color[i] << 1) + hunting) * 2 + step;
    blit_sprite(alien_x[i], alien_y[i], 2, 8, spr_alien[idx], 0);
}

static void draw_crystal(void)
{
    blit_sprite(CRYSTAL_CX * CELL, OY + CRYSTAL_CY * CELL,
                2, 8, spr_crystal, 0);
}

static void erase_entities(void)
{
    int slot;
    for (slot = NSAVE - 1; slot >= 0; slot--)
        restore_under(slot);
}

static void draw_entities(void)
{
    int i;
    if (crystal_active) {
        save_under(0, CRYSTAL_CX * CELL, OY + CRYSTAL_CY * CELL);
        draw_crystal();
    }
    for (i = 0; i < NALIEN; i++)
        if (alien_active[i]) {
            save_under(1 + i, alien_x[i], alien_y[i]);
            draw_alien(i);
        }
    if (invuln > 0 && ((frame_no >> 2) & 1))
        return;                     /* piscada pos-morte */
    save_under(5, player_x, player_y);
    draw_ship(player_x, player_y);
}

/* ---------------- montagem do nivel ---------------- */
static const unsigned char alien_home_cx[NALIEN] = {7, 8, 7, 8};
static const unsigned char alien_home_cy[NALIEN] = {9, 9, 10, 10};

static void reset_positions(void)
{
    int i;
    player_x = 7 * CELL;
    player_y = OY + 18 * CELL;
    player_dir = 0;
    wanted_dir = 0;
    player_moving = 0;
    for (i = 0; i < NALIEN; i++) {
        alien_x[i] = alien_home_cx[i] * CELL;
        alien_y[i] = OY + alien_home_cy[i] * CELL;
        alien_color[i] = i >> 1;    /* 2 verdes, 2 vermelhos */
        alien_active[i] = 1;
        alien_dir[i] = i & 3;
        alien_timer[i] = 0;
        alien_age[i] = 0;
    }
    crystal_active = 0;
    crystal_timer = 0;
}

static void init_pellets(void)
{
    int cx, cy;
    pellets_left = 0;
    pellets_eaten = 0;
    for (cy = 0; cy < GRID_H; cy++) {
        pellet[cy][0] = 0;
        pellet[cy][1] = 0;
        for (cx = 0; cx < GRID_W; cx++) {
            if (wall_at(cx, cy))
                continue;
            if (cx == 7 && cy == 18)
                continue;           /* base da nave */
            if ((cx == 7 || cx == 8) && (cy == 9 || cy == 10))
                continue;           /* toca dos alienigenas */
            pellet[cy][cx >> 3] |= (unsigned char)(1 << (cx & 7));
            pellets_left++;
        }
    }
}

static void setup_level(void)
{
    maze_idx = (level - 1) % 3;
    build_walls();
    init_pellets();
    reset_positions();
    invuln = 60;
    flip_cool = 0;
    draw_maze();
}

/* ---------------- movimento ---------------- */
static int aligned(int x, int y)
{
    return ((x & 7) == 0) && (((y - OY) & 7) == 0);
}

/* devolve 0 normal, 1 morreu, 2 nivel limpo */
static int update_player(void)
{
    int cx, cy;
    if (aligned(player_x, player_y)) {
        cx = player_x >> 3;
        cy = (player_y - OY) >> 3;
        if (!wall_at(cx + dir_dx[wanted_dir],
                     cy + dir_dy[wanted_dir]))
            player_dir = wanted_dir;
        player_moving = !wall_at(cx + dir_dx[player_dir],
                                 cy + dir_dy[player_dir]);
    }
    if (player_moving) {
        player_x += dir_dx[player_dir];
        player_y += dir_dy[player_dir];
    }
    /* energia e cristal: valem ao alinhar na celula */
    if (aligned(player_x, player_y)) {
        cx = player_x >> 3;
        cy = (player_y - OY) >> 3;
        if (pellet_at(cx, cy)) {
            pellet_clear(cx, cy);
            pellets_left--;
            pellets_eaten++;
            add_score(10);
            rect_fast(cx * CELL + 3, OY + cy * CELL + 3, 2, 2,
                      COL_BLUE);
            if (sfx_frames <= 0)
                sfx_start(2);
            if (!crystal_active && pellets_eaten % 40 == 0) {
                crystal_active = 1;
                crystal_timer = 300;    /* 10 s no centro */
            }
            if (pellets_left <= 0)
                return 2;
        }
        if (crystal_active && cx == CRYSTAL_CX && cy == CRYSTAL_CY) {
            crystal_active = 0;
            add_score(500);
            sfx_start(5);
        }
    }
    return 0;
}

static int iabs(int v)
{
    return v < 0 ? -v : v;
}

static void alien_decide(int i)
{
    int cx = alien_x[i] >> 3;
    int cy = (alien_y[i] - OY) >> 3;
    int pcx = (player_x + 4) >> 3;
    int pcy = (player_y + 4 - OY) >> 3;
    int fleeing = alien_color[i] == face;
    int d, best_dir = -1, best_val = 0, options = 0;
    /* personalidades: 0/3 direto, 1 mira a frente da nave,
     * 2 mira atras; fugindo, todos maximizam a distancia */
    if (!fleeing && i == 1) {
        pcx += dir_dx[player_dir] * 2;
        pcy += dir_dy[player_dir] * 2;
    } else if (!fleeing && i == 2) {
        pcx -= dir_dx[player_dir] * 2;
        pcy -= dir_dy[player_dir] * 2;
    }
    for (d = 0; d < 4; d++) {
        int nx = cx + dir_dx[d];
        int ny = cy + dir_dy[d];
        int dist, val;
        if (wall_at(nx, ny))
            continue;
        if (d == dir_rev[alien_dir[i]])
            continue;               /* nao volta, salvo beco */
        options++;
        dist = iabs(nx - pcx) + iabs(ny - pcy);
        val = dist * 4 + (int)((rng_next() >> 8) & 3);
        if (best_dir < 0 ||
            (fleeing && val > best_val) ||
            (!fleeing && val < best_val)) {
            best_dir = d;
            best_val = val;
        }
    }
    if (options == 0)
        alien_dir[i] = dir_rev[alien_dir[i]];
    else
        alien_dir[i] = best_dir;
}

static void update_aliens(void)
{
    int i, period;
    if (level >= 5) period = 6;
    else if (level == 4) period = 5;
    else if (level == 3) period = 4;
    else period = 3;                /* nivel 1-2: 2/3 da nave */
    for (i = 0; i < NALIEN; i++) {
        int p;
        if (!alien_active[i]) {
            if (alien_timer[i] > 0)
                alien_timer[i]--;
            if (alien_timer[i] <= 0) {
                alien_active[i] = 1;
                alien_x[i] = alien_home_cx[i] * CELL;
                alien_y[i] = OY + alien_home_cy[i] * CELL;
                alien_dir[i] = i & 3;
                alien_age[i] = 0;
            }
            continue;
        }
        alien_age[i]++;
        p = period;
        if (alien_color[i] == face)
            p += 2;                 /* presa foge mais devagar */
        if (((step_no + i) % p) == 0)
            continue;               /* passo pulado = mais lento */
        if (aligned(alien_x[i], alien_y[i]))
            alien_decide(i);
        alien_x[i] += dir_dx[alien_dir[i]];
        alien_y[i] += dir_dy[alien_dir[i]];
    }
    if (crystal_active && crystal_timer > 0) {
        crystal_timer--;
        if (crystal_timer <= 0)
            crystal_active = 0;
    }
}

/* devolve 1 se a nave morreu neste passo */
static int check_collisions(void)
{
    int i;
    for (i = 0; i < NALIEN; i++) {
        if (!alien_active[i] || alien_age[i] <= 20)
            continue;
        if (iabs(alien_x[i] - player_x) >= 6 ||
            iabs(alien_y[i] - player_y) >= 6)
            continue;
        if (alien_color[i] == face) {
            /* mesma cor: a nave caca */
            alien_active[i] = 0;
            alien_timer[i] = 90;
            aliens_eaten++;
            add_score(200 + (level - 1) * 50);
            sfx_start(3);
        } else if (invuln <= 0) {
            return 1;               /* outra cor: a nave e a presa */
        }
    }
    return 0;
}

static void pause_frames(int n, int animate)
{
    int i;
    for (i = 0; i < n; i++) {
        if (animate) {
            erase_entities();
            step_no++;
            draw_entities();
        }
        sfx_tick(1);
        frame_wait();
        frame_no++;
    }
    sound_off();
}

/* joga uma partida; devolve o nivel alcancado */
static int play_game(void)
{
    int prev_input = 0xFFFF;
    unsigned int last_ticks = ticks;

    score = 0;
    lives = 3;
    level = 1;
    face = FACE_GREEN;
    aliens_eaten = 0;
    flips_count = 0;
    deaths_count = 0;
    extra_life_given = 0;
    rng_state = (unsigned int)(ticks | 1);
    setup_level();

    while (lives > 0) {
        int input, dt, step, result = 0;
        unsigned int now = ticks;
        dt = (int)((now - last_ticks) / 12U);
        last_ticks = now;
        if (dt < 1) dt = 1;
        if (dt > 3) dt = 3;
        frame_no++;

        input = read_input();
        if (input & MOVE_RIGHT) wanted_dir = 0;
        if (input & MOVE_LEFT) wanted_dir = 1;
        if (input & MOVE_UP) wanted_dir = 2;
        if (input & MOVE_DOWN) wanted_dir = 3;
        if ((input & MOVE_FIRE) && !(prev_input & MOVE_FIRE) &&
            flip_cool <= 0) {
            face ^= 1;              /* troca a face da nave */
            flips_count++;
            flip_cool = 12;
            sfx_start(1);
        }
        prev_input = input;

        erase_entities();
        for (step = 0; step < dt && result == 0; step++) {
            step_no++;
            if (invuln > 0) invuln--;
            if (flip_cool > 0) flip_cool--;
            result = update_player();
            if (result == 0) {
                update_aliens();
                if (check_collisions())
                    result = 1;
            }
        }

        if (result == 2) {          /* nivel limpo */
            draw_entities();
            draw_hud(0);
            draw_bottom(0);
            add_score(1000);
            sfx_start(6);
            pause_frames(60, 1);
            level++;
            setup_level();
            prev_input = 0xFFFF;
            last_ticks = ticks;
            continue;
        }
        if (result == 1) {          /* morreu */
            lives--;
            deaths_count++;
            draw_entities();
            draw_hud(0);
            sfx_start(4);
            pause_frames(45, 0);
            if (lives <= 0)
                break;
            reset_positions();
            invuln = 90;
            draw_maze();            /* energia restante fica */
            prev_input = 0xFFFF;
            last_ticks = ticks;
            continue;
        }
        draw_entities();
        draw_hud(0);
        draw_bottom(0);
        sfx_tick(dt);
        frame_wait();
    }
    return level;
}

/* ---------------- titulo e fim de jogo -------------------------- */
static void draw_title(void)
{
    level = 1;
    score = 0;
    lives = 3;
    face = FACE_GREEN;
    maze_idx = 0;
    build_walls();
    init_pellets();
    reset_positions();
    invuln = 0;
    /* alienigenas nos cantos para a vitrine do titulo */
    alien_x[0] = 1 * CELL;  alien_y[0] = OY + 1 * CELL;
    alien_x[1] = 14 * CELL; alien_y[1] = OY + 1 * CELL;
    alien_x[2] = 1 * CELL;  alien_y[2] = OY + 18 * CELL;
    alien_x[3] = 14 * CELL; alien_y[3] = OY + 18 * CELL;
    draw_maze();
    rect_fast(12, 50, 104, 112, COL_GREEN);
    rect_fast(14, 52, 100, 108, COL_BLUE);
    draw_text_c(60, "DUAL", COL_RED, 3);
    draw_text_c(58, "DUAL", COL_GREEN, 3);
    draw_text_c(78, "ALIEN", COL_GREEN, 3);
    draw_text_c(76, "ALIEN", COL_RED, 3);
    draw_text_c(96, "MC-1000", COL_YELLOW, 2);
    draw_text_c(112, "MESMA COR CACA", COL_YELLOW, 1);
    draw_text_c(120, "OUTRA COR FOGE", COL_YELLOW, 1);
    draw_text_c(132, "FOGO TROCA A FACE", COL_GREEN, 1);
    draw_text_c(140, "COMA TODA A ENERGIA", COL_GREEN, 1);
    draw_text_c(150, "MARCELO COELHO SILVA", COL_YELLOW, 1);
    draw_entities();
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
        if ((frame_no % 45) == 0) { /* vitrine: a nave troca a face */
            face ^= 1;
            erase_entities();
            step_no++;
            draw_entities();
            draw_bottom(0);
        }
        if ((frame_no & 15) == 0) {
            rect_fast(0, 186, 128, 6, COL_BLUE);
            if ((frame_no >> 4) & 1)
                draw_text_c(186, "M TECLADO - FOGO JOYSTICK",
                            COL_YELLOW, 1);
            else
                draw_text_c(186, "MESMA COR CACA - OUTRA FOGE",
                            COL_YELLOW, 1);
        }
    }
}

static void game_over_screen(void)
{
    int input, prev = 0xFFFF;
    erase_entities();
    rect_fast(14, 52, 100, 88, COL_RED);
    rect_fast(16, 54, 96, 84, COL_BLUE);
    draw_text_c(64, "FIM DE JOGO", COL_GREEN, 2);
    draw_text_c(62, "FIM DE JOGO", COL_YELLOW, 2);
    draw_text(30, 86, "PONTOS", COL_GREEN, 1);
    draw_num(58, 86, score, 5, COL_YELLOW);
    draw_text(30, 96, "NIVEL", COL_GREEN, 1);
    draw_num(54, 96, (unsigned int)level, 2, COL_YELLOW);
    draw_text(30, 106, "CACADOS", COL_GREEN, 1);
    draw_num(62, 106, (unsigned int)aliens_eaten, 3, COL_YELLOW);
    draw_text(30, 116, "RECORDE", COL_GREEN, 1);
    draw_num(62, 116, hi_score, 5, COL_YELLOW);
    if (score >= hi_score && score > 0)
        draw_text_c(126, "NOVO RECORDE!", COL_RED, 1);
    draw_text_c(134, "FOGO VOLTA", COL_GREEN, 1);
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
