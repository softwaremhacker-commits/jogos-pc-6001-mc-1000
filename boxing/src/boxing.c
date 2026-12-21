/*
 * BOXING MC-1000 - conversao homebrew para o CCE MC-1000
 * ----------------------------------------------------------------
 * EXIGE ROM B + expansao PL48 (48 KB). Conjunto
 * "PC 6001 - PL48 + MC 1000" de Marcelo Coelho Silva. Nao e
 * versao para a maquina base de 16 KB nem para a ROM A sozinha.
 *
 * Recriacao ORIGINAL, escrita do zero em C (z88dk, alvo +mc1000),
 * a partir da descricao publica escassa de Boxing (System Soft,
 * Model G 60-9; NEC PC-6001, 32 KB): um jogo de boxe. A mecanica
 * concreta e interpretacao nossa, declarada no README: ringue
 * lateral, escada de 5 adversarios, lutas de 3 rounds de 60 s,
 * jab, gancho, bloqueio, energia e folego, knockdown com
 * contagem ate 10, TKO com 3 knockdowns no round, KO e decisao
 * dos juizes por pontos. Nenhuma ROM foi baixada e nenhum
 * codigo, desenho ou som do original foi copiado: ringue,
 * lutadores e sons sao originais, feitos para o MC-1000.
 * Credito: Preparado por Marcelo Coelho Silva.
 *
 * Motor reaproveitado dos portes provados (Freeway/H.E.R.O./
 * Pitfall!/Canyon Climber MC-1000): modo de jogo do MC-1000
 * (TLOAD, origem 0x0100, entrada 0x0200, pagina de variaveis
 * reinicializada, placar espelhado, IRQ da ROM nao encadeada),
 * IRQ propria de 368 Hz so contando ticks, leitura direta da
 * matriz pelo AY-3-8910 (reg7 reescrito a cada varredura),
 * modo de entrada escolhido por quem comeca (M = teclado,
 * fogo = joystick; nao misturar: Q e o "baixo" do joystick 1),
 * desenho incremental com save-under, dt compensado.
 *
 * Video CG6 128x192, 4 cores, VRAM 0x8000, porta 0x80=0x98,
 * CSS=0 (verde/amarelo/azul/vermelho): azul da arena,
 * verde do tablado e do adversario, amarelo da pele/cordas/texto,
 * vermelho das luvas/calcao do jogador e do perigo. Sem
 * duvida real contra o RG6: a cor separa os dois lutadores,
 * as luvas e o ringue de relance; 256x192 em 2 cores nao
 * acrescentaria leitura a uma cena lateral de 2 lutadores.
 *
 * Controles: O/P ou joystick movem; fogo = jab; cima+fogo =
 * gancho; baixo segurado = bloqueio. Caido, aperte o fogo
 * repetidamente para levantar antes do 10.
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

#define FEET_Y      158
#define BOXER_H     80
#define RING_MIN    26
#define RING_MAX    102
#define MIN_DIST    24

/* estados da luta */
#define ST_INTRO 0
#define ST_FIGHT 1
#define ST_COUNT 2
#define ST_REST  3
#define ST_END   4

/* poses */
#define POSE_IDLE  0
#define POSE_JAB   1
#define POSE_HOOK  2
#define POSE_BLOCK 3
#define POSE_HURT  4
#define POSE_DOWN  5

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
    {'B', {6,5,6,5,6}}, {'W', {5,5,5,7,5}}, {'X', {5,5,2,5,5}},
    {'Z', {7,1,2,4,7}}, {'+', {0,2,7,2,0}}, {'/', {1,1,2,4,4}}, {'J', {7,1,1,5,2}}, {'K', {5,5,6,5,5}},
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


/* sprites originais (mascara+dados, 2bpp CG6) */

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
 * Canal A: efeitos. Ruido no canal C: soco e impacto.
 * Mixer 0x5C: IOA saida (bit6=1), IOB entrada (bit7=0), tom A
 * ligado, tons B/C desligados, ruido so no C. A varredura da
 * matriz reescreve este mesmo valor no reg7. */
static int sfx_frames;
static int sfx_kind; /*1 soco no ar 2 impacto 3 sino 4 contagem
                        5 fanfarra 6 dor 7 bloqueio*/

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
    if (kind == 1) sfx_frames = 6;
    else if (kind == 2) sfx_frames = 10;
    else if (kind == 3) sfx_frames = 36;
    else if (kind == 4) sfx_frames = 12;
    else if (kind == 5) sfx_frames = 60;
    else if (kind == 6) sfx_frames = 16;
    else sfx_frames = 8;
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
        ay_noise(3, 7);                         /* soco no ar */
    } else if (sfx_kind == 2) {
        ay_tone(0, 640, 13);                    /* impacto */
        ay_noise(5, 11);
    } else if (sfx_kind == 3) {
        ay_tone(0, 143, 12);                    /* sino */
    } else if (sfx_kind == 4) {
        ay_tone(0, 255, 11);                    /* contagem */
    } else if (sfx_kind == 5) {
        ay_tone(0, 255 - ((60 - sfx_frames) / 12) * 40, 11);
    } else if (sfx_kind == 6) {
        ay_tone(0, 300 + (16 - sfx_frames) * 22, 12); /* dor */
        ay_noise(7, 8);
    } else {
        ay_tone(0, 480, 10);                    /* bloqueio */
    }
}

/* ---------------- estado exposto (smoke test le pelo.map) ------- */
int player_x, cpu_x;
int player_hp, cpu_hp;
int player_stam, cpu_stam;
int round_no;                   /* 1..3 */
int opp_no;                     /* 1..5 */
int game_state;                 /* ST_* */
int time_left;                  /* quadros do round */
unsigned int score;
int wins, losses;
int punches_landed, hooks_landed, blocks_count;
int knockdowns_cpu, knockdowns_player;
int player_kd_round, cpu_kd_round;
int cpu_state;                  /* 0 espera 1 avanca 2 recua 3 bloqueia
                                   4 socando 5 atordoado */
int cpu_timer;
int cpu_punch_t, cpu_punch_kind;
int player_punch_t, player_punch_kind;
int match_result;               /* 0 - 1 vitoria 2 derrota 3 empate */
int down_who;                   /* 1 jogador 2 cpu */
int count_num;
int rise_meter;
int match_points;               /* pontos so desta luta (juizes) */

static unsigned int hi_score;
static int frame_no;
static int rng_state;
static int phase_timer;
static int player_pose, cpu_pose;
static int player_hurt_t, cpu_hurt_t;
int player_blocking, cpu_blocking;
static int player_hit_done, cpu_hit_done;
static int cpu_stun_t;
static int count_timer;
static int cpu_rise_at;
static int drawn_hp_p, drawn_hp_c, drawn_st_p, drawn_st_c;
static int drawn_time, drawn_round, drawn_score;
static int banner_on;

static const char *opp_names[5] = {
    "ZE LUVA", "TROVAO", "MURALHA", "FALCAO", "CAMPEAO"
};
/* por adversario: vida, dano jab, agressividade (%), velocidade
   (move a cada N quadros), defesa (%) */
static const unsigned char opp_data[5][5] = {
    { 80, 3, 35, 2, 10 },
    { 90, 4, 45, 2, 18 },
    {105, 4, 50, 2, 30 },
    {100, 5, 62, 1, 25 },
    {120, 6, 72, 1, 38 }
};

static int rnd(int n)
{
    rng_state = rng_state * 25173 + 13849;
    return ((rng_state >> 8) & 0x7FFF) % n;
}

static void add_score(int points)
{
    score = (unsigned int)((int)score + points);
    if (score > 60000U)
        score = 60000U;
}

static void mirror_score(void)
{
    *(volatile unsigned char *)0x0123 =
        (unsigned char)(score / 100 > 255 ? 255 : score / 100);
    *(volatile unsigned char *)0x0124 =
        (unsigned char)(hi_score / 100 > 255 ? 255 : hi_score / 100);
}

static int clampi(int v, int lo, int hi)
{
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

/* ---------------- save-under dos lutadores -----------------------
 * 2 slots de 48x84 px (12 bytes/linha). Captura sempre sobre o
 * fundo limpo (depois de apagar os dois), restaura na ordem
 * inversa: desenho incremental, sem apagar a tela. */
#define SAVE_WB 12
#define SAVE_H  84
static unsigned char save_mem[2 * SAVE_WB * SAVE_H];
static unsigned char save_bx[2], save_y[2], save_on[2];

static void save_under(int slot, int cx)
{
    int bx = (cx - 24) >> 2;
    int y = FEET_Y - BOXER_H - 2;
    int r;
    unsigned char *dst = save_mem + slot * SAVE_WB * SAVE_H;
    const unsigned char *src;
    if (bx < 0) bx = 0;
    if (bx > 32 - SAVE_WB) bx = 32 - SAVE_WB;
    save_bx[slot] = (unsigned char)bx;
    save_y[slot] = (unsigned char)y;
    save_on[slot] = 1;
    src = (const unsigned char *)(0x8000 + y * 32 + bx);
    for (r = 0; r < SAVE_H; r++, src += 32, dst += SAVE_WB)
        memcpy(dst, src, SAVE_WB);
}

static void restore_under(int slot)
{
    int r;
    unsigned char *dst;
    const unsigned char *src = save_mem + slot * SAVE_WB * SAVE_H;
    if (!save_on[slot])
        return;
    save_on[slot] = 0;
    dst = (unsigned char *)(0x8000 + save_y[slot] * 32 +
                            save_bx[slot]);
    for (r = 0; r < SAVE_H; r++, dst += 32, src += SAVE_WB)
        memcpy(dst, src, SAVE_WB);
}

static void erase_boxers(void)
{
    restore_under(1);
    restore_under(0);
}

/* ---------------- desenho do ringue e dos lutadores -------------- */
static void draw_ring(void)
{
    int i;
    rect_fast(0, 0, 128, 192, COL_BLUE);
    /* holofotes e torcida (pontos deterministicos) */
    rect_fast(0, 0, 128, 26, COL_BLUE);
    for (i = 0; i < 90; i++) {
        int x = (i * 37 + 11) % 128;
        int y = 28 + ((i * 23 + 7) % 34);
        plot(x, y, (unsigned char)(i % 3 == 0 ? COL_YELLOW :
                                   (i % 3 == 1 ? COL_GREEN :
                                                 COL_RED)));
    }
    rect_fast(18, 2, 4, 10, COL_YELLOW);
    rect_fast(106, 2, 4, 10, COL_YELLOW);
    /* cordas atras */
    rect_fast(8, 88, 112, 2, COL_RED);
    rect_fast(8, 106, 112, 2, COL_YELLOW);
    rect_fast(8, 124, 112, 2, COL_RED);
    /* postes */
    rect_fast(6, 68, 5, 92, COL_RED);
    rect_fast(117, 68, 5, 92, COL_GREEN);
    rect_fast(6, 68, 5, 8, COL_YELLOW);
    rect_fast(117, 68, 5, 8, COL_YELLOW);
    /* tablado */
    rect_fast(4, FEET_Y, 120, 26, COL_GREEN);
    rect_fast(4, FEET_Y, 120, 3, COL_YELLOW);
    rect_fast(4, FEET_Y + 23, 120, 3, COL_BLUE);
    /* emblema central do tablado */
    rect_fast(54, FEET_Y + 8, 20, 2, COL_YELLOW);
    rect_fast(54, FEET_Y + 15, 20, 2, COL_YELLOW);
    rect_fast(54, FEET_Y + 8, 2, 9, COL_YELLOW);
    rect_fast(72, FEET_Y + 8, 2, 9, COL_YELLOW);
    save_on[0] = 0;
    save_on[1] = 0;
}

/* retangulo relativo ao centro, espelhado por dir (+1/-1) */
static void rrect(int cx, int dir, int dx, int y, int w, int h,
                  unsigned char c)
{
    int x;
    if (dir > 0)
        x = cx + dx;
    else
        x = cx - dx - w;
    rect_fast(x, y, w, h, c);
}

static void draw_boxer(int cx, int dir, int pose, int bob,
                       unsigned char main_c, unsigned char hair_c)
{
    int top = FEET_Y - BOXER_H + bob;   /* topo da cabeca */
    int lean = 0;
    if (pose == POSE_DOWN) {
        /* caido de costas no tablado */
        rect_fast(cx - 22, FEET_Y - 10, 16, 7, COL_YELLOW);
        rect_fast(cx - 24, FEET_Y - 12, 8, 8, COL_YELLOW);
        rect_fast(cx - 24, FEET_Y - 12, 8, 3, hair_c);
        rect_fast(cx - 6, FEET_Y - 10, 12, 8, main_c);
        rect_fast(cx + 6, FEET_Y - 8, 14, 4, COL_YELLOW);
        rect_fast(cx + 6, FEET_Y - 13, 12, 4, COL_YELLOW);
        rect_fast(cx + 19, FEET_Y - 8, 5, 5, main_c);
        rect_fast(cx - 14, FEET_Y - 17, 7, 7, main_c);
        return;
    }
    if (pose == POSE_HURT)
        lean = -3;
    /* pernas e sapatilhas */
    rrect(cx, dir, -8, top + 52, 6, 24, COL_YELLOW);
    rrect(cx, dir, 3, top + 52, 6, 24, COL_YELLOW);
    rrect(cx, dir, -10, FEET_Y - 4, 10, 4, main_c);
    rrect(cx, dir, 2, FEET_Y - 4, 10, 4, main_c);
    /* calcao */
    rrect(cx, dir, -9, top + 42, 19, 13, main_c);
    rrect(cx, dir, -9, top + 42, 19, 3, COL_YELLOW);
    /* tronco */
    rrect(cx, dir, -8 + lean, top + 20, 17, 23, COL_YELLOW);
    rrect(cx, dir, -8 + lean, top + 36, 17, 3, main_c);
    /* cabeca */
    rrect(cx, dir, -6 + lean, top, 13, 16, COL_YELLOW);
    rrect(cx, dir, -6 + lean, top, 13, 5, hair_c);
    rrect(cx, dir, 3 + lean, top + 8, 2, 2, COL_BLUE);
    rrect(cx, dir, 4 + lean, top + 13, 4, 2, COL_RED);
    /* bracos e luvas por pose */
    if (pose == POSE_JAB) {
        rrect(cx, dir, 6, top + 24, 20, 5, COL_YELLOW);
        rrect(cx, dir, 24, top + 21, 9, 10, main_c);
        rrect(cx, dir, 0, top + 30, 8, 5, COL_YELLOW);
        rrect(cx, dir, 6, top + 27, 8, 9, main_c);
    } else if (pose == POSE_HOOK) {
        rrect(cx, dir, 6, top + 30, 12, 5, COL_YELLOW);
        rrect(cx, dir, 15, top + 18, 6, 14, COL_YELLOW);
        rrect(cx, dir, 14, top + 8, 10, 11, main_c);
        rrect(cx, dir, 0, top + 30, 8, 5, COL_YELLOW);
        rrect(cx, dir, 6, top + 27, 8, 9, main_c);
    } else if (pose == POSE_BLOCK) {
        rrect(cx, dir, 2, top + 26, 8, 5, COL_YELLOW);
        rrect(cx, dir, 7, top + 12, 9, 12, main_c);
        rrect(cx, dir, 2, top + 34, 8, 5, COL_YELLOW);
        rrect(cx, dir, 7, top + 24, 9, 11, main_c);
    } else if (pose == POSE_HURT) {
        rrect(cx, dir, -2, top + 30, 7, 12, COL_YELLOW);
        rrect(cx, dir, -4, top + 40, 8, 9, main_c);
        rrect(cx, dir, 6, top + 30, 7, 12, COL_YELLOW);
        rrect(cx, dir, 6, top + 40, 8, 9, main_c);
    } else {                            /* guarda */
        rrect(cx, dir, 2, top + 26, 9, 5, COL_YELLOW);
        rrect(cx, dir, 9, top + 20, 9, 10, main_c);
        rrect(cx, dir, 0, top + 34, 8, 5, COL_YELLOW);
        rrect(cx, dir, 6, top + 29, 8, 9, main_c);
    }
}

static void draw_boxers(void)
{
    int bob_p = 0;
    int bob_c = 0;
    if (game_state == ST_FIGHT) {
        if ((frame_no >> 3) & 1)
            bob_p = 1;
        if ((frame_no >> 3) & 1)
            bob_c = 0;
        else
            bob_c = 1;
    }
    save_under(0, player_x);
    save_under(1, cpu_x);
    draw_boxer(cpu_x, -1, cpu_pose, bob_c, COL_GREEN, COL_GREEN);
    draw_boxer(player_x, 1, player_pose, bob_p, COL_RED, COL_RED);
}

/* ---------------- HUD incremental -------------------------------- */
static void draw_bar(int x, int y, int value, int maxv,
                     unsigned char c)
{
    int w = value * 44 / maxv;
    if (w < 0) w = 0;
    if (w > 44) w = 44;
    rect_fast(x, y, 44, 5, COL_BLUE);
    if (w > 0)
        rect_fast(x, y, w, 5, c);
    rect_fast(x, y + 5, 44, 1, COL_YELLOW);
}

static void draw_hud(int force)
{
    int secs = (time_left + 29) / 30;
    if (force) {
        rect_fast(0, 0, 128, 27, COL_BLUE);
        draw_text(2, 2, "VOCE", COL_YELLOW, 1);
        draw_text(82, 2, opp_names[opp_no - 1], COL_YELLOW, 1);
        draw_text(52, 2, "R", COL_GREEN, 1);
        drawn_hp_p = -1; drawn_hp_c = -1;
        drawn_st_p = -1; drawn_st_c = -1;
        drawn_time = -1; drawn_round = -1; drawn_score = -1;
    }
    if (player_hp != drawn_hp_p) {
        draw_bar(2, 9, player_hp, 100, COL_RED);
        drawn_hp_p = player_hp;
    }
    if (cpu_hp != drawn_hp_c) {
        draw_bar(82, 9, cpu_hp, opp_data[opp_no - 1][0], COL_GREEN);
        drawn_hp_c = cpu_hp;
    }
    if (player_stam != drawn_st_p) {
        draw_bar(2, 17, player_stam, 100, COL_YELLOW);
        drawn_st_p = player_stam;
    }
    if (cpu_stam != drawn_st_c) {
        draw_bar(82, 17, cpu_stam, 100, COL_YELLOW);
        drawn_st_c = cpu_stam;
    }
    if (round_no != drawn_round) {
        rect_fast(56, 2, 8, 6, COL_BLUE);
        draw_num(56, 2, (unsigned int)round_no, 1, COL_YELLOW);
        drawn_round = round_no;
    }
    if (secs != drawn_time) {
        rect_fast(54, 10, 20, 12, COL_BLUE);
        draw_num(56, 10, (unsigned int)secs, 2, COL_YELLOW);
        drawn_time = secs;
    }
    if ((int)score != drawn_score) {
        rect_fast(44, 184, 44, 7, COL_BLUE);
        draw_text(44, 185, "PTS", COL_GREEN, 1);
        draw_num(58, 185, score, 5, COL_YELLOW);
        drawn_score = (int)score;
    }
}

static void banner(const char *s, unsigned char c)
{
    rect_fast(14, 40, 100, 20, COL_BLUE);
    rect_fast(14, 40, 100, 2, COL_YELLOW);
    rect_fast(14, 58, 100, 2, COL_YELLOW);
    draw_text_c(47, s, c, 2);
    banner_on = 1;
}

static void banner_clear(void)
{
    if (banner_on) {
        erase_boxers();
        draw_ring();
        draw_hud(1);
        banner_on = 0;
    }
}

/* ---------------- mecanica da luta ------------------------------- */
static void start_count(int who)
{
    game_state = ST_COUNT;
    down_who = who;
    count_num = 0;
    count_timer = 30;
    rise_meter = 0;
    player_punch_t = 0;
    cpu_punch_t = 0;
    if (who == 1) {
        player_pose = POSE_DOWN;
        cpu_pose = POSE_IDLE;
        knockdowns_player++;
        player_kd_round++;
    } else {
        cpu_pose = POSE_DOWN;
        player_pose = POSE_IDLE;
        knockdowns_cpu++;
        cpu_kd_round++;
        add_score(200);
        match_points += 100;
    }
    sfx_start(2);
}

static void end_match(int result)
{
    match_result = result;
    game_state = ST_END;
    phase_timer = 150;
    if (result == 1) {
        wins++;
        add_score(1000);
        sfx_start(5);
    } else if (result == 2) {
        losses++;
        sfx_start(6);
    } else {
        sfx_start(3);
    }
    mirror_score();
}

/* resolve o golpe no quadro ativo; attacker 1=jogador 2=cpu,
   kind 1=jab 2=gancho */
static void resolve_punch(int attacker, int kind)
{
    int dist = cpu_x - player_x;
    int reach = 38;
    int dmg;
    if (kind == 2)
        reach = 32;
    if (dist < 0)
        dist = -dist;
    if (dist > reach)
        return;                         /* socou o ar */
    if (attacker == 1) {
        dmg = 4;
        if (kind == 2)
            dmg = 9;
        if (player_stam < 25)
            dmg = dmg / 2;
        if (cpu_blocking) {
            cpu_hp -= 1;
            cpu_stam = clampi(cpu_stam - 8, 0, 100);
            blocks_count++;
            sfx_start(7);
        } else {
            cpu_hp -= dmg;
            cpu_hurt_t = 10;
            cpu_pose = POSE_HURT;
            cpu_x = clampi(cpu_x + 3, RING_MIN, RING_MAX);
            punches_landed++;
            if (kind == 2)
                hooks_landed++;
            add_score(kind == 2 ? 25 : 10);
            match_points += kind == 2 ? 25 : 10;
            sfx_start(2);
            if (kind == 2)
                cpu_stun_t = 18;
        }
        if (cpu_hp <= 0) {
            cpu_hp = 0;
            start_count(2);
        }
    } else {
        dmg = opp_data[opp_no - 1][1];
        if (kind == 2)
            dmg = dmg + 5;
        if (player_blocking) {
            player_hp -= 1;
            player_stam = clampi(player_stam - 8, 0, 100);
            blocks_count++;
            sfx_start(7);
        } else {
            player_hp -= dmg;
            player_hurt_t = 10;
            player_pose = POSE_HURT;
            player_x = clampi(player_x - 3, RING_MIN, RING_MAX);
            sfx_start(6);
        }
        if (player_hp <= 0) {
            player_hp = 0;
            start_count(1);
        }
    }
}

static void player_try_punch(int kind)
{
    int cost = 6;
    if (kind == 2)
        cost = 14;
    if (player_punch_t > 0)
        return;
    if (player_stam < cost)
        return;                         /* sem folego */
    player_stam -= cost;
    player_punch_kind = kind;
    player_hit_done = 0;
    if (kind == 1) {
        player_punch_t = 12;
        player_pose = POSE_JAB;
    } else {
        player_punch_t = 18;
        player_pose = POSE_HOOK;
    }
    sfx_start(1);
}

static void cpu_try_punch(int kind)
{
    int cost = 6;
    if (kind == 2)
        cost = 14;
    if (cpu_stam < cost)
        return;
    cpu_stam -= cost;
    cpu_punch_kind = kind;
    cpu_hit_done = 0;
    cpu_state = 4;
    if (kind == 1) {
        cpu_punch_t = 13;
        cpu_pose = POSE_JAB;
    } else {
        cpu_punch_t = 19;
        cpu_pose = POSE_HOOK;
    }
    sfx_start(1);
}

static void cpu_ai(void)
{
    int dist = cpu_x - player_x;
    int aggr = opp_data[opp_no - 1][2];
    int speed_div = opp_data[opp_no - 1][3];
    int defense = opp_data[opp_no - 1][4];
    if (cpu_stun_t > 0) {
        cpu_stun_t--;
        cpu_blocking = 0;
        return;
    }
    if (cpu_punch_t > 0)
        return;
    if (cpu_timer > 0) {
        cpu_timer--;
    } else {
        int r = rnd(100);
        cpu_timer = 10 + rnd(14);
        cpu_blocking = 0;
        if (player_punch_t > 6 && r < defense + 25) {
            cpu_state = 3;              /* bloqueia o golpe */
            cpu_blocking = 1;
            cpu_timer = 12;
        } else if (dist > 36) {
            cpu_state = 1;              /* avanca */
        } else if (r < aggr) {
            if (dist <= 32 && rnd(100) < 35)
                cpu_try_punch(2);
            else
                cpu_try_punch(1);
        } else if (r < aggr + 18) {
            cpu_state = 2;              /* recua */
        } else if (r < aggr + 18 + defense / 2) {
            cpu_state = 3;
            cpu_blocking = 1;
        } else {
            cpu_state = 0;
        }
    }
    if (cpu_state == 1) {
        if ((frame_no % speed_div) == 0)
            cpu_x--;
    } else if (cpu_state == 2) {
        if ((frame_no % speed_div) == 0)
            cpu_x++;
    }
    if (cpu_blocking)
        cpu_pose = POSE_BLOCK;
    else if (cpu_hurt_t <= 0)
        cpu_pose = POSE_IDLE;
    cpu_x = clampi(cpu_x, RING_MIN, RING_MAX);
    if (cpu_x - player_x < MIN_DIST)
        cpu_x = player_x + MIN_DIST;
    if (cpu_x > RING_MAX)
        cpu_x = RING_MAX;
}

static void setup_round(int heal)
{
    player_x = 38;
    cpu_x = 90;
    player_pose = POSE_IDLE;
    cpu_pose = POSE_IDLE;
    player_punch_t = 0;
    cpu_punch_t = 0;
    player_blocking = 0;
    cpu_blocking = 0;
    player_hurt_t = 0;
    cpu_hurt_t = 0;
    cpu_stun_t = 0;
    cpu_state = 0;
    cpu_timer = 30;
    player_kd_round = 0;
    cpu_kd_round = 0;
    time_left = 60 * 30;
    if (heal) {
        player_stam = 100;
        cpu_stam = 100;
        player_hp = clampi(player_hp + 12, 0, 100);
        cpu_hp = clampi(cpu_hp + 12, 0,
                        opp_data[opp_no - 1][0]);
    }
    game_state = ST_INTRO;
    phase_timer = 70;
    draw_ring();
    draw_hud(1);
    banner(round_no == 1 ? "ROUND 1" :
           (round_no == 2 ? "ROUND 2" : "ROUND 3"), COL_YELLOW);
}

static void setup_match(void)
{
    round_no = 1;
    player_hp = 100;
    cpu_hp = opp_data[opp_no - 1][0];
    player_stam = 100;
    cpu_stam = 100;
    match_result = 0;
    match_points = 0;
    setup_round(0);
}

/* um passo de luta; devolve 1 se a partida acabou de vez
   (derrota/empate/campeao) apos a tela de resultado */
static int update_fight(int input, int fire_edge)
{
    if (game_state == ST_INTRO) {
        phase_timer--;
        if (phase_timer == 25)
            banner("LUTEM!", COL_RED);
        if (phase_timer <= 0) {
            banner_clear();
            game_state = ST_FIGHT;
            sfx_start(3);               /* sino */
        }
        return 0;
    }
    if (game_state == ST_REST) {
        phase_timer--;
        if (phase_timer <= 0) {
            round_no++;
            setup_round(1);
        }
        return 0;
    }
    if (game_state == ST_END) {
        phase_timer--;
        if (phase_timer <= 0)
            return 1;
        return 0;
    }
    if (game_state == ST_COUNT) {
        /* TKO: 3 knockdowns no round encerra na hora */
        if (down_who == 2 && cpu_kd_round >= 3) {
            banner("TKO! VOCE VENCE", COL_YELLOW);
            end_match(1);
            return 0;
        }
        if (down_who == 1 && player_kd_round >= 3) {
            banner("TKO! DERROTA", COL_RED);
            end_match(2);
            return 0;
        }
        count_timer--;
        if (count_timer <= 0) {
            count_timer = 30;
            count_num++;
            sfx_start(4);
            if (count_num >= 1 && count_num <= 9) {
                char buf[2];
                buf[0] = (char)('0' + count_num);
                buf[1] = 0;
                banner(buf, COL_YELLOW);
            }
            if (count_num >= 10) {
                if (down_who == 2) {
                    banner("KO! VOCE VENCE", COL_YELLOW);
                    end_match(1);
                } else {
                    banner("KO! DERROTA", COL_RED);
                    end_match(2);
                }
                return 0;
            }
        }
        if (down_who == 1 && fire_edge)
            rise_meter += 14;
        if (count_num >= 3) {
            if (down_who == 1) {
                if (rise_meter >= 56 + knockdowns_player * 14) {
                    player_hp = clampi(34 - knockdowns_player * 5,
                                       14, 34);
                    player_stam = clampi(player_stam, 20, 100);
                    player_pose = POSE_IDLE;
                    banner_clear();
                    game_state = ST_FIGHT;
                }
            } else {
                if (count_num >= cpu_rise_at) {
                    cpu_hp = clampi(30 - knockdowns_cpu * 4, 12, 30);
                    cpu_stam = clampi(cpu_stam, 20, 100);
                    cpu_pose = POSE_IDLE;
                    cpu_state = 2;
                    cpu_timer = 20;
                    banner_clear();
                    game_state = ST_FIGHT;
                }
            }
        }
        return 0;
    }
    /* ST_FIGHT */
    time_left--;
    if (time_left <= 0) {
        sfx_start(3);
        if (round_no >= 3) {
            /* decisao dos juizes: pontos da luta + vida restante */
            int judge = match_points;
            if (player_hp > cpu_hp)
                judge += 50;
            if (judge > 220 + opp_no * 30) {
                banner("DECISAO: VOCE!", COL_YELLOW);
                end_match(1);
            } else if (judge < 120 + opp_no * 20) {
                banner("DECISAO: ELE", COL_RED);
                end_match(2);
            } else {
                banner("EMPATE", COL_GREEN);
                end_match(3);
            }
        } else {
            banner("FIM DO ROUND", COL_YELLOW);
            game_state = ST_REST;
            phase_timer = 90;
            player_pose = POSE_IDLE;
            cpu_pose = POSE_IDLE;
        }
        return 0;
    }
    /* jogador */
    player_blocking = 0;
    if (player_punch_t > 0) {
        player_punch_t--;
        if (!player_hit_done) {
            int active = 7;
            if (player_punch_kind == 2)
                active = 11;
            if (player_punch_t == active) {
                player_hit_done = 1;
                resolve_punch(1, player_punch_kind);
                if (game_state != ST_FIGHT)
                    return 0;
            }
        }
        if (player_punch_t == 0 && player_hurt_t <= 0)
            player_pose = POSE_IDLE;
    } else if (input & MOVE_DOWN) {
        player_blocking = 1;
        player_pose = POSE_BLOCK;
    } else {
        if (input & MOVE_LEFT)
            player_x--;
        if (input & MOVE_RIGHT)
            player_x++;
        if (fire_edge) {
            if (input & MOVE_UP)
                player_try_punch(2);
            else
                player_try_punch(1);
        } else if (player_hurt_t <= 0) {
            player_pose = POSE_IDLE;
        }
    }
    player_x = clampi(player_x, RING_MIN, RING_MAX);
    if (cpu_x - player_x < MIN_DIST)
        player_x = cpu_x - MIN_DIST;
    if (player_hurt_t > 0)
        player_hurt_t--;
    if ((frame_no & 3) == 0 && player_punch_t == 0)
        player_stam = clampi(player_stam + 1, 0, 100);
    /* cpu */
    cpu_ai();
    if (cpu_punch_t > 0) {
        cpu_punch_t--;
        if (!cpu_hit_done) {
            int active = 7;
            if (cpu_punch_kind == 2)
                active = 11;
            if (cpu_punch_t == active) {
                cpu_hit_done = 1;
                resolve_punch(2, cpu_punch_kind);
                if (game_state != ST_FIGHT) {
                    if (down_who == 1)
                        cpu_rise_at = 99;
                    return 0;
                }
            }
        }
        if (cpu_punch_t == 0) {
            cpu_state = 0;
            cpu_timer = 8 + rnd(10);
            if (cpu_hurt_t <= 0)
                cpu_pose = POSE_IDLE;
        }
    }
    if (cpu_hurt_t > 0)
        cpu_hurt_t--;
    if ((frame_no & 3) == 0 && cpu_punch_t == 0)
        cpu_stam = clampi(cpu_stam + 1, 0, 100);
    /* sorteia em que numero o cpu levantaria, se cair */
    cpu_rise_at = 4 + rnd(4) + knockdowns_cpu;
    if (cpu_hp < 25)
        cpu_rise_at += 2;
    return 0;
}

/* joga a escada inteira; devolve na derrota/empate ou ao
   vencer o campeao (e recomecar a escada mais dura) */
static void play_game(void)
{
    int prev_input = 0xFFFF;
    score = 0;
    wins = 0;
    losses = 0;
    opp_no = 1;
    punches_landed = 0;
    hooks_landed = 0;
    blocks_count = 0;
    knockdowns_cpu = 0;
    knockdowns_player = 0;
    rng_state = (int)ticks | 1;
    setup_match();

    for (;;) {
        int input, dt, step, done = 0;
        unsigned int now = ticks;
        static unsigned int last_ticks;
        dt = (int)((now - last_ticks) / 12U);
        last_ticks = now;
        if (dt < 1) dt = 1;
        if (dt > 3) dt = 3;
        frame_no++;
        input = read_input();
        erase_boxers();
        for (step = 0; step < dt; step++) {
            int fire_edge = 0;
            if (step == 0) {
                if (input & MOVE_FIRE) {
                    if (!(prev_input & MOVE_FIRE))
                        fire_edge = 1;
                }
            }
            if (!done)
                done = update_fight(input, fire_edge);
            frame_no++;
        }
        prev_input = input;
        draw_boxers();
        draw_hud(0);
        mirror_score();
        sfx_tick(dt);
        frame_wait();
        if (done) {
            banner_clear();
            if (match_result == 1) {
                if (opp_no >= 5) {
                    /* campeao vencido: escada recomeca */
                    opp_no = 1;
                    knockdowns_cpu = 0;
                    knockdowns_player = 0;
                    banner("NOVO CAMPEAO!", COL_YELLOW);
                    draw_boxers();
                    {
                        int i;
                        for (i = 0; i < 90; i++) {
                            sfx_tick(1);
                            frame_wait();
                        }
                    }
                    banner_clear();
                } else {
                    opp_no++;
                }
                setup_match();
                prev_input = 0xFFFF;
                continue;
            }
            return;                     /* derrota ou empate */
        }
    }
}

/* ---------------- titulo e fim de jogo -------------------------- */
static void draw_title(void)
{
    opp_no = 1;
    round_no = 1;
    score = 0;
    player_hp = 100;
    cpu_hp = 80;
    player_stam = 100;
    cpu_stam = 100;
    time_left = 60 * 30;
    game_state = ST_INTRO;
    player_x = 40;
    cpu_x = 88;
    player_pose = POSE_JAB;
    cpu_pose = POSE_BLOCK;
    banner_on = 0;
    draw_ring();
    draw_hud(1);
    draw_boxers();
    rect_fast(16, 30, 96, 30, COL_BLUE);
    draw_text_c(34, "BOXING", COL_RED, 3);
    draw_text_c(32, "BOXING", COL_YELLOW, 3);
    draw_text_c(50, "MC-1000 PL48", COL_GREEN, 1);
    rect_fast(0, 186, 128, 6, COL_BLUE);
    if (hi_score > 0) {
        draw_text(30, 186, "RECORDE", COL_GREEN, 1);
        draw_num(62, 186, hi_score, 5, COL_YELLOW);
    }
}

static void title_screen(void)
{
    int input, prev = 0xFFFF;
    draw_title();
    for (;;) {
        input = read_input();
        if (input & MOVE_FIRE) {
            if (!(prev & MOVE_FIRE)) {
                if (input_fire_joy) {
                    if (!input_fire_key)
                        control_joystick_mode = 1;
                    else
                        control_joystick_mode = 0;
                } else {
                    control_joystick_mode = 0;
                }
                return;
            }
        }
        prev = input;
        frame_wait();
        frame_no++;
        if ((frame_no & 31) == 0) {
            rect_fast(4, 185, 120, 7, COL_BLUE);
            if ((frame_no >> 5) & 1)
                draw_text_c(186, "M TECLADO - FOGO JOYSTICK",
                            COL_YELLOW, 1);
            else
                draw_text_c(186, "O P MOVE FOGO JAB Q+FOGO GANCHO",
                            COL_GREEN, 1);
        }
    }
}

static void game_over_screen(void)
{
    int input, prev = 0xFFFF;
    erase_boxers();
    rect_fast(14, 52, 100, 84, COL_GREEN);
    rect_fast(16, 54, 96, 80, COL_BLUE);
    draw_text_c(62, "FIM DA LUTA", COL_YELLOW, 2);
    draw_text(26, 86, "VITORIAS", COL_GREEN, 1);
    draw_num(62, 86, (unsigned int)wins, 2, COL_YELLOW);
    draw_text(26, 96, "PONTOS", COL_GREEN, 1);
    draw_num(54, 96, score, 5, COL_YELLOW);
    draw_text(26, 106, "RECORDE", COL_GREEN, 1);
    draw_num(58, 106, hi_score, 5, COL_YELLOW);
    if (score >= hi_score) {
        if (score > 0)
            draw_text_c(118, "NOVO RECORDE!", COL_RED, 1);
    }
    draw_text_c(126, "FOGO VOLTA", COL_GREEN, 1);
    for (;;) {
        input = read_input();
        if (input & MOVE_FIRE) {
            if (!(prev & MOVE_FIRE))
                return;
        }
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
