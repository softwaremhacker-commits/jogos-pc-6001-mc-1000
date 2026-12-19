/*
 * PILLBOX MC-1000 - conversao homebrew para o CCE MC-1000
 * -------------------------------------------------------
 * Recriacao ORIGINAL, escrita do zero em C (z88dk, alvo
 * +mc1000), inspirada na mecanica classica do cartucho
 * norte-americano PC-6001A de acao/defesa: defender a casamata
 * (pillbox) no centro do campo contra tanques que avancam pelos
 * dois lados e avioes que bombardeiam, mirando o canhao em arco
 * (angulo + forca, projetil com gravidade), com municao limitada
 * e kits de reparo para restaurar a casamata entre os ataques.
 * Nenhum codigo, grafico ou som do cartucho original foi copiado;
 * desenhos, regras detalhadas e sons sao originais, feitos para
 * o hardware do MC-1000. Sequencia 13 do conjunto
 * "Jogos PC 6001 - MC 1000".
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
 *    certo aqui: azul do ceu, verde do campo e dos sacos de
 *    areia, amarelo da terra, da cupula e dos projeteis e
 *    vermelho dos tanques, avioes e explosoes. O CSS=1
 *    (buff/ciano/magenta/laranja) daria ceu magenta e tiraria o
 *    verde do campo e o azul do ceu, as cores principais.
 *  - Desenho incremental: cena desenhada uma vez (titulo, inicio
 *    e virada de onda); entidades que se movem sao apagadas com
 *    save-under (bytes da VRAM sob cada uma guardados antes de
 *    desenhar e restaurados ao apagar) e redesenhadas so onde
 *    mudaram. Nada de apagar a tela toda a cada quadro.
 *  - AY-3-8910 direto, reg7 reescrito a cada varredura da matriz.
 *  - Joystick 1 em paralelo a linha Y1 (sobe=I, desce=Q,
 *    esquerda=Y, direita=1, fogo=9). Quem comeca escolhe o modo:
 *    fogo = joystick (Q desce); M/espaco = teclado (Q sobe a
 *    forca, A desce, O/P miram, M/espaco atira). Sem isso Q
 *    geraria sobe+desce e cancelaria.
 *  - IRQ propria de 368 Hz so contando ticks; movimento
 *    compensado por dt (passos por quadro).
 *
 * Controles: esquerda/direita ajustam o angulo do canhao;
 * cima/baixo ajustam a forca do tiro; fogo atira em arco;
 * baixo+fogo juntos gastam um kit de reparo (+25 de casamata).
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
#define SURF_FEET   100
#define TUN_FEET    172
#define HERO_W      10
#define HERO_H      16
#define WORLD       64          /* telas interligadas (anel) */
#define NTREASURE   16

/* tipos de tela (feature_type) */
#define FT_PLAIN 0
#define FT_LOGS  1
#define FT_TAR   2
#define FT_VINE  3
#define FT_SNAKE 4
#define FT_FIRE  5
#define FT_CROC  6
#define FT_SAND  7
#define FT_HOLE  8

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
    {'-', {0,0,7,0,0}}, {'!', {2,2,2,0,2}}, {':', {0,2,0,2,0}},
    {'+', {0,2,7,2,0}},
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
 * Canal A: tons. Ruido no canal C: tiro/explosao.
 * Mixer 0x5C: IOA saida (bit6=1), IOB entrada (bit7=0), tom A
 * ligado, tons B/C desligados, ruido so no C. A varredura da
 * matriz reescreve este mesmo valor no reg7. */

static int sfx_frames;
static int sfx_kind; /*1 tiro 2 explosao 3 impacto 4 reparo
                        5 onda 6 sem municao 7 fim*/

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
    sfx_frames = (kind == 1) ? 12 : (kind == 2) ? 24 :
                 (kind == 3) ? 18 : (kind == 4) ? 30 :
                 (kind == 5) ? 48 : (kind == 6) ? 8 : 60;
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
        ay_noise(6, 13);                               /* tiro */
        ay_tone(0, 90 + (12 - sfx_frames) * 22, 10);
    } else if (sfx_kind == 2) {
        ay_noise(14, 14);                              /* explosao */
        ay_tone(0, 500, 8);
    } else if (sfx_kind == 3) {
        ay_noise(10, 12);                              /* impacto */
        ay_tone(0, 700 - sfx_frames * 10, 11);
    } else if (sfx_kind == 4) {
        ay_tone(0, 255 - ((30 - sfx_frames) / 10) * 48, 11);
    } else if (sfx_kind == 5) {
        ay_tone(0, 191 - ((48 - sfx_frames) / 12) * 32, 11);
    } else if (sfx_kind == 6) {
        ay_tone(0, 900, 9);                            /* clique seco */
    } else {
        ay_tone(0, 160 + (60 - sfx_frames) * 9, 11);   /* fim */
    }
}

/* ---------------- estado (smoke test le pelo .map) -------------- */
#define GROUND_Y 158
#define MUZZLE_X 64
#define MUZZLE_Y 136
#define MAXT 4
#define MAXP 3
#define MAXS 4
#define MAXE 4

unsigned int score;
int bunker_hp;                  /* 0..100 */
int ammo;
int repair_kits;
int wave;
int angle_idx;                  /* 0..10, 5 = para cima */
int power;                      /* 1..5 */
int shots_fired;
int kills;
int repairs_done;
int enemies_alive;
int shells_active;
int game_over_reason;           /* 0 jogando 1 destruida 2 sem municao */

int tank_x[MAXT], tank_dir[MAXT], tank_on[MAXT], tank_timer[MAXT];
int plane_x[MAXP], plane_y[MAXP], plane_dir[MAXP], plane_on[MAXP],
    plane_timer[MAXP];

static unsigned int hi_score;
static int frame_no;
static int shell_xfp[MAXS], shell_yfp[MAXS], shell_vx[MAXS],
           shell_vy[MAXS], shell_on[MAXS];
static int eshot_xfp[MAXE], eshot_yfp[MAXE], eshot_vx[MAXE],
           eshot_vy[MAXE], eshot_on[MAXE], eshot_kind[MAXE];
static int spawn_timer, spawned, quota, spawn_side;
static int fire_cooldown, repair_cooldown, banner_timer;
static int expl_x, expl_y, expl_timer;
static int drawn_angle, drawn_power;

/* direcao do canhao por indice de angulo (componentes x16) */
static const signed char aim_dx[11] =
    {-15,-14,-11,-8,-4,0,4,8,11,14,15};
static const signed char aim_dy[11] =
    {-4,-8,-11,-14,-15,-16,-15,-14,-11,-8,-4};

/* save-under: bytes da VRAM sob cada entidade (5 bytes/linha),
 * restaurados ao apagar - desenho incremental, sem repintar o
 * fundo inteiro. Slots: tanques 0-3, avioes 4-6, tiros 7-10,
 * projeteis inimigos 11-14. */
#define NSAVE 15
/* pool empacotado pelo tamanho real: tanque 60, aviao 40,
 * tiro 15, projetil inimigo 20 bytes */
static unsigned char save_pool[500];
static const unsigned int save_off[NSAVE] = {
    0, 60, 120, 180, 240, 280, 320,
    360, 375, 390, 405, 420, 440, 460, 480
};
static unsigned char save_bx[NSAVE], save_y[NSAVE], save_h[NSAVE],
                     save_on[NSAVE];

static void save_under(int slot, int x, int y, int h)
{
    int bx = (x - 1) >> 2, r;
    unsigned char *dst = save_pool + save_off[slot];
    const unsigned char *src;
    if (bx < 0) bx = 0;
    if (bx > 27) bx = 27;
    if (y < 0) y = 0;
    if (y + h > 192) h = 192 - y;
    save_bx[slot] = (unsigned char)bx;
    save_y[slot] = (unsigned char)y;
    save_h[slot] = (unsigned char)h;
    save_on[slot] = 1;
    src = (const unsigned char *)(0x8000 + y * 32 + bx);
    for (r = 0; r < h; r++, src += 32, dst += 5)
        memcpy(dst, src, 5);
}

static void restore_under(int slot)
{
    int r;
    unsigned char *dst;
    const unsigned char *src = save_pool + save_off[slot];
    if (!save_on[slot])
        return;
    save_on[slot] = 0;
    dst = (unsigned char *)(0x8000 + save_y[slot] * 32 +
                            save_bx[slot]);
    for (r = 0; r < save_h[slot]; r++, dst += 32, src += 5)
        memcpy(dst, src, 5);
}

static void mirror_score(void)
{
    *(volatile unsigned char *)0x0123 =
        (unsigned char)(score / 10 > 255 ? 255 : score / 10);
    *(volatile unsigned char *)0x0124 =
        (unsigned char)(hi_score / 10 > 255 ? 255 : hi_score / 10);
}

/* ---------------- fundo estatico ----------------
 * bg_color_at e a fonte da verdade do fundo: draw_scene desenha
 * com retangulos (so na transicao) e apagar canhao/mira/explosao
 * repinta pixel a pixel por ela. */
static unsigned char bg_color_at(int x, int y)
{
    int dx;
    if (y < 14)
        return COL_BLUE;                        /* HUD */
    /* nuvens */
    if (y >= 28 && y <= 32 && x >= 14 && x <= 36)
        return COL_YELLOW;
    if (y >= 22 && y <= 26 && x >= 88 && x <= 114)
        return COL_YELLOW;
    if (y >= 46 && y <= 49 && x >= 50 && x <= 68)
        return COL_YELLOW;
    /* casamata: cupula amarela, topo e fresta, porta azul */
    if (y >= 132 && y < GROUND_Y) {
        int hw = 8 + (y - 132) * 12 / 26;
        dx = x - 64;
        if (dx < 0) dx = -dx;
        if (dx <= hw) {
            if (y < 136)
                return COL_RED;
            if (y >= 140 && y <= 143 && x >= 57 && x <= 71)
                return COL_BLUE;                /* fresta de tiro */
            if (y >= 148 && x >= 61 && x <= 67)
                return COL_BLUE;                /* porta */
            return COL_YELLOW;
        }
        /* sacos de areia dos dois lados */
        if (y >= 152 && ((x >= 38 && x <= 51) ||
                         (x >= 77 && x <= 90)))
            return ((x >> 2) & 1) ? COL_GREEN : COL_YELLOW;
    }
    /* morros ao fundo */
    if (y >= 146 && y < GROUND_Y && (x < 40 || x > 88))
        return COL_GREEN;
    if (y >= GROUND_Y) {
        if (y < GROUND_Y + 5)
            return COL_GREEN;                   /* grama */
        if (y >= 182)
            return COL_RED;                     /* terra funda */
        return COL_YELLOW;                      /* terra */
    }
    return COL_BLUE;                            /* ceu */
}

static void clear_box_bg(int x, int y, int w, int h)
{
    int px, py;
    for (py = y; py < y + h; py++)
        for (px = x; px < x + w; px++)
            plot(px, py, bg_color_at(px, py));
}

static int hud_score, hud_wave, hud_ammo, hud_kits, hud_hp,
           hud_power;

static void draw_hud(int force)
{
    int i;
    if (force) {
        rect_fast(0, 0, 128, 14, COL_BLUE);
        rect_fast(0, 13, 128, 1, COL_GREEN);
        draw_text(2, 2, "PTS", COL_GREEN, 1);
        draw_text(46, 2, "ONDA", COL_GREEN, 1);
        draw_text(78, 2, "MUN", COL_GREEN, 1);
        draw_text(106, 2, "KIT", COL_GREEN, 1);
        draw_text(2, 8, "CASAMATA", COL_GREEN, 1);
        draw_text(88, 8, "FORCA", COL_GREEN, 1);
        hud_score = hud_wave = hud_ammo = hud_kits = hud_hp =
            hud_power = -1;
    }
    if ((int)score != hud_score) {
        hud_score = (int)score;
        rect_fast(16, 2, 24, 5, COL_BLUE);
        draw_num(16, 2, score, 5, COL_YELLOW);
        mirror_score();
    }
    if (wave != hud_wave) {
        hud_wave = wave;
        rect_fast(64, 2, 10, 5, COL_BLUE);
        draw_num(64, 2, (unsigned int)wave, 2, COL_YELLOW);
    }
    if (ammo != hud_ammo) {
        hud_ammo = ammo;
        rect_fast(92, 2, 10, 5, COL_BLUE);
        draw_num(92, 2, (unsigned int)(ammo < 0 ? 0 : ammo), 2,
                 ammo <= 5 ? COL_RED : COL_YELLOW);
    }
    if (repair_kits != hud_kits) {
        hud_kits = repair_kits;
        rect_fast(120, 2, 6, 5, COL_BLUE);
        draw_num(120, 2, (unsigned int)repair_kits, 1, COL_YELLOW);
    }
    if (bunker_hp != hud_hp) {
        int w;
        hud_hp = bunker_hp;
        rect_fast(38, 8, 46, 5, COL_BLUE);
        w = bunker_hp * 44 / 100;
        if (w > 0)
            rect_fast(38, 8, w, 5,
                      bunker_hp <= 25 ? COL_RED : COL_GREEN);
        rect_fast(38, 8, 44, 1, COL_YELLOW);
    }
    if (power != hud_power) {
        hud_power = power;
        rect_fast(110, 8, 16, 5, COL_BLUE);
        for (i = 0; i < power; i++)
            rect_fast(110 + i * 3, 8, 2, 5, COL_YELLOW);
    }
}

/* cena inteira: so no titulo, no inicio e na virada de onda */
static void draw_scene(void)
{
    int y, x;
    draw_hud(1);
    rect_fast(0, 14, 128, GROUND_Y - 14, COL_BLUE);     /* ceu */
    rect_fast(14, 28, 23, 5, COL_YELLOW);               /* nuvens */
    rect_fast(88, 22, 27, 5, COL_YELLOW);
    rect_fast(50, 46, 19, 4, COL_YELLOW);
    rect_fast(0, 146, 40, GROUND_Y - 146, COL_GREEN);   /* morros */
    rect_fast(89, 146, 39, GROUND_Y - 146, COL_GREEN);
    rect_fast(0, GROUND_Y, 128, 5, COL_GREEN);          /* grama */
    rect_fast(0, GROUND_Y + 5, 128, 182 - GROUND_Y - 5, COL_YELLOW);
    rect_fast(0, 182, 128, 10, COL_RED);
    for (x = 6; x < 128; x += 18)                       /* pedras */
        rect_fast(x, 168 + (x % 7), 4, 2, COL_RED);
    for (y = 132; y < GROUND_Y; y++) {                  /* cupula */
        int hw = 8 + (y - 132) * 12 / 26;
        rect_fast(64 - hw, y, hw * 2 + 1, 1,
                  y < 136 ? COL_RED : COL_YELLOW);
    }
    rect_fast(57, 140, 15, 4, COL_BLUE);                /* fresta */
    rect_fast(61, 148, 7, GROUND_Y - 148, COL_BLUE);    /* porta */
    for (x = 38; x <= 90; x += 4)                      /* sacos */
        if (x <= 48 || x >= 77)
            rect_fast(x, 152, 4, 6,
                      ((x >> 2) & 1) ? COL_GREEN : COL_YELLOW);
    drawn_angle = -1;                   /* forca redesenhar a mira */
}

/* ---------------- entidades: apagar / desenhar ------------------- */
static void draw_aim(int erase)
{
    int i, xfp, yfp, vx, vy, x, y;
    int dx = aim_dx[drawn_angle], dy = aim_dy[drawn_angle];
    /* canhao: linha grossa a partir da cupula */
    for (i = 0; i <= 14; i++) {
        x = MUZZLE_X + dx * i / 16;
        y = MUZZLE_Y + dy * i / 16;
        if (erase) {
            plot(x, y, bg_color_at(x, y));
            plot(x, y + 1, bg_color_at(x, y + 1));
        } else {
            plot(x, y, COL_RED);
            plot(x, y + 1, COL_RED);
        }
    }
    /* pontinhos da trajetoria prevista (mesma fisica do tiro) */
    xfp = MUZZLE_X << 4;
    yfp = MUZZLE_Y << 4;
    vx = dx * (3 + drawn_power);
    vy = dy * (3 + drawn_power);
    for (i = 1; i <= 20; i++) {
        xfp += vx;
        yfp += vy;
        vy += 5;
        if (i % 4 != 0)
            continue;
        x = xfp >> 4;
        y = yfp >> 4;
        if (x < 1 || x > 125 || y < 16 || y > GROUND_Y - 2)
            continue;
        if (erase)
            clear_box_bg(x, y, 2, 2);
        else
            rect_fast(x, y, 2, 2, COL_RED);
    }
}

static void erase_entities(void)
{
    int slot;
    if (expl_timer > 0)
        clear_box_bg(expl_x - 6, expl_y - 6, 14, 14);
    for (slot = NSAVE - 1; slot >= 0; slot--)
        restore_under(slot);
    if (drawn_angle >= 0)
        draw_aim(1);
}

static void draw_tank(int i)
{
    int x = tank_x[i];
    save_under(i, x - 4, 146, 12);
    rect_fast(x + 4, 146, 7, 4, COL_RED);               /* torre */
    if (tank_dir[i] > 0)
        rect_fast(x + 11, 147, 6, 2, COL_YELLOW);       /* cano */
    else
        rect_fast(x - 3, 147, 6, 2, COL_YELLOW);
    rect_fast(x, 150, 14, 6, COL_RED);                  /* casco */
    rect_fast(x + 2, 152, 10, 2, COL_YELLOW);
    rect_fast(x, 156, 14, 2, COL_BLUE);                 /* lagartas */
    rect_fast(x + 2, 156, 2, 2, COL_YELLOW);
    rect_fast(x + 10, 156, 2, 2, COL_YELLOW);
}

static void draw_plane(int i)
{
    int x = plane_x[i], y = plane_y[i], d = plane_dir[i];
    save_under(MAXT + i, x, y, 8);
    rect_fast(x, y + 2, 16, 4, COL_RED);                /* fuselagem */
    rect_fast(x + 6, y, 4, 8, COL_YELLOW);              /* asa */
    if (d > 0) {
        rect_fast(x, y, 3, 3, COL_YELLOW);              /* cauda */
        rect_fast(x + 14, y + 3, 2, 2, COL_BLUE);       /* cabine */
    } else {
        rect_fast(x + 13, y, 3, 3, COL_YELLOW);
        rect_fast(x, y + 3, 2, 2, COL_BLUE);
    }
}

static void draw_entities(void)
{
    int i;
    drawn_angle = angle_idx;
    drawn_power = power;
    draw_aim(0);
    for (i = 0; i < MAXT; i++)
        if (tank_on[i] && tank_x[i] >= -2 && tank_x[i] <= 114)
            draw_tank(i);
    for (i = 0; i < MAXP; i++)
        if (plane_on[i] && plane_x[i] >= -2 && plane_x[i] <= 112)
            draw_plane(i);
    for (i = 0; i < MAXS; i++)
        if (shell_on[i]) {
            int x = shell_xfp[i] >> 4, y = shell_yfp[i] >> 4;
            if (x >= 0 && x <= 125 && y >= 14 && y <= 189) {
                save_under(MAXT + MAXP + i, x, y, 3);
                rect_fast(x, y, 3, 3, COL_YELLOW);
                plot(x + 1, y + 1, COL_RED);
            }
        }
    for (i = 0; i < MAXE; i++)
        if (eshot_on[i]) {
            int x = eshot_xfp[i] >> 4, y = eshot_yfp[i] >> 4;
            if (x >= 0 && x <= 125 && y >= 14 && y <= 188) {
                save_under(MAXT + MAXP + MAXS + i, x, y, 4);
                if (eshot_kind[i] == 1)                 /* bomba */
                    rect_fast(x, y, 3, 4, COL_RED);
                else                                    /* tiro */
                    rect_fast(x, y, 3, 2, COL_RED);
            }
        }
    if (expl_timer > 0) {                               /* explosao */
        int r = expl_timer > 8 ? 6 : 3;
        rect_fast(expl_x - r, expl_y - 1, r * 2 + 1, 3, COL_RED);
        rect_fast(expl_x - 1, expl_y - r, 3, r * 2 + 1, COL_YELLOW);
        rect_fast(expl_x - 2, expl_y - 2, 5, 5, COL_YELLOW);
    }
    if (banner_timer > 0)
        draw_text_c(70, "NOVA ONDA", COL_YELLOW, 2);
}

static int boxes_overlap(int x1, int y1, int w1, int h1,
                         int x2, int y2, int w2, int h2)
{
    return x1 < x2 + w2 && x2 < x1 + w1 &&
           y1 < y2 + h2 && y2 < y1 + h1;
}

static void explode_at(int x, int y)
{
    expl_x = x;
    expl_y = y;
    expl_timer = 12;
}

static void damage_bunker(int dmg)
{
    bunker_hp -= dmg;
    if (bunker_hp < 0)
        bunker_hp = 0;
    sfx_start(3);
}

/* ---------------- atualizacao do mundo ---------------- */
static void spawn_enemy(void)
{
    int i;
    spawn_side = !spawn_side;
    if (spawned % 3 == 2) {                             /* aviao */
        for (i = 0; i < MAXP; i++)
            if (!plane_on[i]) {
                plane_on[i] = 1;
                plane_dir[i] = spawn_side ? 1 : -1;
                plane_x[i] = spawn_side ? -14 : 126;
                plane_y[i] = 30 + (spawned * 13) % 36;
                plane_timer[i] = 45 + (spawned * 7) % 40;
                spawned++;
                return;
            }
    } else {                                            /* tanque */
        for (i = 0; i < MAXT; i++)
            if (!tank_on[i]) {
                tank_on[i] = 1;
                tank_dir[i] = spawn_side ? 1 : -1;
                tank_x[i] = spawn_side ? -12 : 126;
                tank_timer[i] = 80;
                spawned++;
                return;
            }
    }
}

static void fire_shell(void)
{
    int i;
    if (ammo <= 0) {
        sfx_start(6);
        return;
    }
    for (i = 0; i < MAXS; i++)
        if (!shell_on[i]) {
            shell_on[i] = 1;
            shell_xfp[i] = MUZZLE_X << 4;
            shell_yfp[i] = MUZZLE_Y << 4;
            shell_vx[i] = aim_dx[angle_idx] * (3 + power);
            shell_vy[i] = aim_dy[angle_idx] * (3 + power);
            ammo--;
            shots_fired++;
            fire_cooldown = 10;
            sfx_start(1);
            return;
        }
}

static void enemy_shoot(int x, int y, int vx, int vy, int kind)
{
    int i;
    for (i = 0; i < MAXE; i++)
        if (!eshot_on[i]) {
            eshot_on[i] = 1;
            eshot_kind[i] = kind;
            eshot_xfp[i] = x << 4;
            eshot_yfp[i] = y << 4;
            eshot_vx[i] = vx;
            eshot_vy[i] = vy;
            return;
        }
}

static void update_world(void)
{
    int i, j;
    if (fire_cooldown > 0) fire_cooldown--;
    if (repair_cooldown > 0) repair_cooldown--;
    if (expl_timer > 0) expl_timer--;
    if (banner_timer > 0) {
        banner_timer--;
        if (banner_timer == 0)
            draw_scene();       /* limpa o letreiro da onda */
    }

    /* surgimento de inimigos da onda */
    if (spawned < quota) {
        if (spawn_timer > 0)
            spawn_timer--;
        else {
            spawn_enemy();
            spawn_timer = 105 - wave * 7;
            if (spawn_timer < 42)
                spawn_timer = 42;
        }
    }

    /* tanques: avancam ate a distancia de tiro e bombardeiam */
    for (i = 0; i < MAXT; i++) {
        if (!tank_on[i])
            continue;
        if ((tank_dir[i] > 0 && tank_x[i] < 22) ||
            (tank_dir[i] < 0 && tank_x[i] > 92)) {
            if ((frame_no & 3) == 0)
                tank_x[i] += tank_dir[i];
        } else {
            if (tank_timer[i] > 0)
                tank_timer[i]--;
            else {
                tank_timer[i] = 95 - wave * 4;
                if (tank_timer[i] < 55)
                    tank_timer[i] = 55;
                enemy_shoot(tank_x[i] + (tank_dir[i] > 0 ? 16 : -2),
                            146, tank_dir[i] * 34,
                            -50 - ((frame_no + i * 17) % 22), 0);
                sfx_start(1);
            }
        }
        if (tank_x[i] < -16 || tank_x[i] > 130)
            tank_on[i] = 0;
    }

    /* avioes: cruzam o ceu e soltam bombas */
    for (i = 0; i < MAXP; i++) {
        if (!plane_on[i])
            continue;
        plane_x[i] += plane_dir[i];
        if (plane_timer[i] > 0)
            plane_timer[i]--;
        else if (plane_x[i] > 8 && plane_x[i] < 104) {
            plane_timer[i] = 110;
            enemy_shoot(plane_x[i] + 7, plane_y[i] + 8,
                        plane_dir[i] * 14, 0, 1);
        }
        if (plane_x[i] < -18 || plane_x[i] > 130)
            plane_on[i] = 0;
    }

    /* projeteis do jogador: arco com gravidade */
    shells_active = 0;
    for (i = 0; i < MAXS; i++) {
        int x, y, hit = 0;
        if (!shell_on[i])
            continue;
        shell_xfp[i] += shell_vx[i];
        shell_yfp[i] += shell_vy[i];
        shell_vy[i] += 5;                       /* gravidade */
        x = shell_xfp[i] >> 4;
        y = shell_yfp[i] >> 4;
        for (j = 0; j < MAXT && !hit; j++)
            if (tank_on[j] &&
                boxes_overlap(x, y, 3, 3, tank_x[j], 146, 14, 12)) {
                tank_on[j] = 0;
                kills++;
                score += 100;
                explode_at(tank_x[j] + 7, 151);
                sfx_start(2);
                hit = 1;
            }
        for (j = 0; j < MAXP && !hit; j++)
            if (plane_on[j] &&
                boxes_overlap(x, y, 3, 3, plane_x[j], plane_y[j],
                              16, 8)) {
                plane_on[j] = 0;
                kills++;
                score += 150;
                explode_at(plane_x[j] + 8, plane_y[j] + 4);
                sfx_start(2);
                hit = 1;
            }
        if (hit || y >= GROUND_Y || x < -4 || x > 130) {
            if (!hit && y >= GROUND_Y && x >= 0 && x <= 127)
                explode_at(x, GROUND_Y - 2);
            shell_on[i] = 0;
        } else
            shells_active++;
    }

    /* projeteis inimigos contra a casamata */
    for (i = 0; i < MAXE; i++) {
        int x, y;
        if (!eshot_on[i])
            continue;
        eshot_xfp[i] += eshot_vx[i];
        eshot_yfp[i] += eshot_vy[i];
        eshot_vy[i] += eshot_kind[i] == 1 ? 4 : 5;
        x = eshot_xfp[i] >> 4;
        y = eshot_yfp[i] >> 4;
        if (boxes_overlap(x, y, 3, 3, 46, 132, 36, 26)) {
            explode_at(x, y);
            damage_bunker(eshot_kind[i] == 1 ? 10 : 6);
            eshot_on[i] = 0;
        } else if (y >= GROUND_Y) {
            explode_at(x, GROUND_Y - 2);
            if (x > 38 && x < 90)               /* caiu perto */
                damage_bunker(eshot_kind[i] == 1 ? 5 : 3);
            else
                sfx_start(2);
            eshot_on[i] = 0;
        } else if (x < -4 || x > 130)
            eshot_on[i] = 0;
    }

    enemies_alive = 0;
    for (i = 0; i < MAXT; i++)
        if (tank_on[i]) enemies_alive++;
    for (i = 0; i < MAXP; i++)
        if (plane_on[i]) enemies_alive++;

    /* virada de onda: bonus, municao, kit e reparo parcial */
    if (spawned >= quota && enemies_alive == 0 && bunker_hp > 0) {
        wave++;
        score += 250;
        ammo += 18;
        if (repair_kits < 5)
            repair_kits++;
        bunker_hp += 15;
        if (bunker_hp > 100)
            bunker_hp = 100;
        quota = 6 + wave * 2;
        spawned = 0;
        spawn_timer = 70;
        banner_timer = 75;
        draw_scene();
        sfx_start(5);
    }
}

/* joga uma partida; devolve o motivo do fim (1 ou 2) */
static int play_game(void)
{
    int prev_input = 0xFFFF;
    int i;
    unsigned int last_ticks = ticks;

    score = 0;
    bunker_hp = 100;
    ammo = 30;
    repair_kits = 3;
    wave = 1;
    angle_idx = 5;
    power = 3;
    shots_fired = 0;
    kills = 0;
    repairs_done = 0;
    game_over_reason = 0;
    quota = 8;
    spawned = 0;
    spawn_timer = 30;
    spawn_side = 0;
    fire_cooldown = 0;
    repair_cooldown = 0;
    banner_timer = 0;
    expl_timer = 0;
    for (i = 0; i < MAXT; i++) tank_on[i] = 0;
    for (i = 0; i < MAXP; i++) plane_on[i] = 0;
    for (i = 0; i < MAXS; i++) shell_on[i] = 0;
    for (i = 0; i < MAXE; i++) eshot_on[i] = 0;
    enemies_alive = 0;
    shells_active = 0;
    draw_scene();

    while (bunker_hp > 0) {
        int input, dt, step;
        unsigned int now = ticks;
        dt = (int)((now - last_ticks) / 12U);
        last_ticks = now;
        if (dt < 1) dt = 1;
        if (dt > 3) dt = 3;
        frame_no++;

        input = read_input();
        erase_entities();

        /* mira: esquerda/direita = angulo, cima/baixo = forca
         * (toque ou segurar com repeticao); baixo+fogo = reparo */
        if ((input & MOVE_LEFT) &&
            (!(prev_input & MOVE_LEFT) || (frame_no % 8) == 0)) {
            if (angle_idx > 0) angle_idx--;
        }
        if ((input & MOVE_RIGHT) &&
            (!(prev_input & MOVE_RIGHT) || (frame_no % 8) == 0)) {
            if (angle_idx < 10) angle_idx++;
        }
        if ((input & MOVE_UP) &&
            (!(prev_input & MOVE_UP) || (frame_no % 10) == 0)) {
            if (power < 5) power++;
        }
        if ((input & MOVE_DOWN) && !(input & MOVE_FIRE) &&
            (!(prev_input & MOVE_DOWN) || (frame_no % 10) == 0)) {
            if (power > 1) power--;
        }
        if ((input & MOVE_DOWN) && (input & MOVE_FIRE)) {
            /* reparo: gasta um kit, restaura 25 da casamata */
            if (repair_cooldown == 0 && repair_kits > 0 &&
                bunker_hp < 100) {
                repair_kits--;
                bunker_hp += 25;
                if (bunker_hp > 100)
                    bunker_hp = 100;
                repairs_done++;
                repair_cooldown = 30;
                sfx_start(4);
            }
        } else if ((input & MOVE_FIRE) && !(prev_input & MOVE_FIRE) &&
                   fire_cooldown == 0) {
            fire_shell();
        }
        prev_input = input;

        for (step = 0; step < dt; step++)
            update_world();

        draw_entities();
        draw_hud(0);
        sfx_tick(dt);
        frame_wait();

        if (bunker_hp <= 0) {
            game_over_reason = 1;
            break;
        }
        if (ammo <= 0 && shells_active == 0 && enemies_alive > 0) {
            game_over_reason = 2;       /* sem municao, com inimigos */
            break;
        }
    }
    if (game_over_reason == 0)
        game_over_reason = 1;
    /* explosao final da casamata / pausa de fim */
    explode_at(64, 144);
    sfx_start(7);
    for (i = 0; i < 45; i++) {
        erase_entities();
        if (expl_timer > 0)
            expl_timer--;
        draw_entities();
        sfx_tick(1);
        frame_wait();
        frame_no++;
    }
    sound_off();
    return game_over_reason;
}

/* ---------------- titulo e fim de jogo -------------------------- */
static void draw_title(void)
{
    int i;
    score = 0; bunker_hp = 100; ammo = 30; repair_kits = 3;
    wave = 1; angle_idx = 8; power = 4;
    banner_timer = 0;
    expl_timer = 0;
    for (i = 0; i < MAXT; i++) tank_on[i] = 0;
    for (i = 0; i < MAXP; i++) plane_on[i] = 0;
    for (i = 0; i < MAXS; i++) shell_on[i] = 0;
    for (i = 0; i < MAXE; i++) eshot_on[i] = 0;
    tank_on[0] = 1; tank_x[0] = 8;   tank_dir[0] = 1;
    tank_on[1] = 1; tank_x[1] = 106; tank_dir[1] = -1;
    plane_on[0] = 1; plane_x[0] = 84; plane_y[0] = 58;
    plane_dir[0] = -1;
    draw_scene();
    rect_fast(0, 0, 128, 14, COL_BLUE);
    draw_text_c(18, "PILLBOX", COL_RED, 3);
    draw_text_c(16, "PILLBOX", COL_YELLOW, 3);
    draw_text_c(36, "MC-1000", COL_YELLOW, 2);
    draw_entities();
    rect_fast(0, 164, 128, 28, COL_BLUE);
    draw_text_c(166, "DEFENDA A CASAMATA", COL_YELLOW, 1);
    draw_text_c(174, "O P MIRA  Q A FORCA  M ATIRA", COL_GREEN, 1);
    draw_text_c(182, "A+M REPARA - MARCELO C SILVA", COL_GREEN, 1);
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
        if ((frame_no & 3) == 0) {      /* aviao cruza o titulo */
            erase_entities();
            plane_x[0] += plane_dir[0];
            if (plane_x[0] < -16) {
                plane_x[0] = 126;
                plane_dir[0] = -1;
            }
            draw_entities();    /* faixa de texto fica intacta */
        }
        if ((frame_no & 15) == 0) {
            rect_fast(8, 112, 112, 7, COL_BLUE);
            if ((frame_no >> 4) & 1)
                draw_text_c(113, "M TECLADO - FOGO JOYSTICK",
                            COL_YELLOW, 1);
            if (hi_score > 0) {
                draw_text(30, 122, "RECORDE", COL_GREEN, 1);
                draw_num(62, 122, hi_score, 5, COL_YELLOW);
            }
        }
    }
}

static void game_over_screen(void)
{
    int input, prev = 0xFFFF;
    rect_fast(14, 52, 100, 84, COL_GREEN);
    rect_fast(16, 54, 96, 80, COL_BLUE);
    draw_text_c(64, "FIM DE JOGO", COL_RED, 2);
    draw_text_c(62, "FIM DE JOGO", COL_YELLOW, 2);
    draw_text_c(80, game_over_reason == 2 ? "SEM MUNICAO"
                                          : "CASAMATA DESTRUIDA",
                COL_RED, 1);
    draw_text(30, 92, "PONTOS", COL_GREEN, 1);
    draw_num(58, 92, score, 5, COL_YELLOW);
    draw_text(30, 102, "ONDA", COL_GREEN, 1);
    draw_num(50, 102, (unsigned int)wave, 2, COL_YELLOW);
    draw_text(70, 102, "ABATES", COL_GREEN, 1);
    draw_num(98, 102, (unsigned int)kills, 2, COL_YELLOW);
    draw_text(30, 112, "RECORDE", COL_GREEN, 1);
    draw_num(62, 112, hi_score, 5, COL_YELLOW);
    if (score >= hi_score && score > 0)
        draw_text_c(122, "NOVO RECORDE!", COL_RED, 1);
    draw_text_c(128, "FOGO VOLTA", COL_GREEN, 1);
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
