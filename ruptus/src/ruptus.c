/*
 * RUPTUS MC-1000 - conversao homebrew para o CCE MC-1000
 * ----------------------------------------------------------------
 * EXIGE ROM B + expansao PL48 (48 KB de RAM), conjunto
 * "PC 6001 - PL48 + MC 1000" de Marcelo. Nao roda no MC-1000
 * base de 16 KB nem so com a ROM A.
 *
 * Recriacao ORIGINAL, escrita do zero em C (z88dk, alvo
 * +mc1000), das regras publicamente descritas de Ruptus
 * (homebrew de Inufuto para o NEC PC-6001, 32 KB): tiro
 * multidirecional em voo livre sobre um campo rolante maior
 * que a tela, destruindo bases gigantes (nucleo cercado de
 * seis canhoes) enquanto cacadores perseguem a nave; tiro
 * simultaneo para a frente e para tras, minas, nave espia que
 * dispara o alerta se escapar e radar das bases. Nenhuma ROM
 * foi baixada e nenhum codigo, desenho ou som do original foi
 * copiado: mundo, sprites e sons sao originais, feitos para o
 * hardware do MC-1000.
 * Credito: Preparado por Marcelo Coelho Silva.
 *
 * Motor reaproveitado dos portes provados (Freeway/H.E.R.O./
 * Canyon Climber MC-1000, testados no MAME4droid do Marcelo):
 *  - Modo de jogo do MC-1000: fita principal -subtype=gaming
 *    (TLOAD, origem 0x0100, entrada 0x0200), pagina de variaveis
 *    0x0100-0x01FF reinicializada na partida, placar espelhado em
 *    MC_SCOREA/MC_SCOREB e IRQ da ROM NAO encadeada. A reserva
 *    BASIC (LOAD+RUN) roda o mesmo codigo.
 *  - MC6847 em CG6: 128x192, 4 cores, VRAM em 0x8000, porta
 *    0x80 = 0x98 (CSS=0: verde/amarelo/azul/vermelho). CSS=0 e o
 *    certo aqui: azul e o espaco (o CG6 nao tem preto), verde e
 *    a nave e os canhoes, amarelo sao tiros/minas/nucleo e
 *    vermelho cacadores, nucleo e perigo. CSS=1 (buff/ciano/
 *    magenta/laranja) daria espaco magenta e tiraria verde e
 *    vermelho. RG6 (256x192, 2 cores) foi descartado: separar
 *    nave, base, cacador e tiro por cor vale mais que resolucao.
 *  - Desenho incremental: a tela nunca e apagada por quadro;
 *    estrelas, bases (caixa propria), entidades (save-under),
 *    tiros e particulas sao apagados e redesenhados so onde
 *    mudam, com a nave fixa no centro e o mundo rolando.
 *  - AY-3-8910 direto, reg7 reescrito a cada varredura da matriz.
 *  - Joystick 1 em paralelo a linha Y1 (sobe=I, desce=Q,
 *    esquerda=Y, direita=1, fogo=9). Quem comeca escolhe o modo:
 *    fogo = joystick; M/espaco = teclado (O/P/Q/A rumo, M fogo).
 *    Sem isso Q geraria sobe+desce e cancelaria.
 *  - IRQ propria de 368 Hz so contando ticks; movimento
 *    compensado por dt (passos por quadro).
 *  - Memoria PL48: codigo/dados/BSS abaixo de 0x8000 (a janela
 *    0x8000-0x9FFF e a VRAM comutada); tamanhos no README.
 *
 * Controles: O/P/Q/A ou joystick mudam o rumo (8 direcoes, a
 * nave voa sempre); M/espaco ou fogo atira para a frente e
 * para tras ao mesmo tempo. Destrua todas as bases do nivel.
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

#define HUD_H       20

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
    ; mascara/padrao por tabela (x&3, cor)
    push hl
    ld a,(plot_x)
    and 3
    ld e,a
    ld d,0
    ld hl,plot_masktab
    add hl,de
    ld b,(hl)
    ld a,(plot_c)
    add a,a
    add a,a
    add a,e
    ld e,a
    ld hl,plot_pattab
    add hl,de
    ld c,(hl)
    pop hl
    ld a,b
    cpl
    and (hl)
    or c
    ld (hl),a
    ret
plot_masktab: db $C0,$30,$0C,$03
plot_pattab: db 0,0,0,0,$40,$10,$04,$01,$80,$20,$08,$02,$C0,$30,$0C,$03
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
    next_frame += 18;                   /* ~20 fps */
    if ((int)(ticks - next_frame) > 18)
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
static int sfx_kind; /*1 pulo 2 tesouro 3 empurrao 4 morte
                        5 pedra quebra 6 tela vencida 7 flecha*/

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
    if (kind == 1) sfx_frames = 10;
    else if (kind == 2) sfx_frames = 30;
    else if (kind == 3) sfx_frames = 12;
    else if (kind == 4) sfx_frames = 40;
    else if (kind == 5) sfx_frames = 8;
    else if (kind == 6) sfx_frames = 60;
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
        ay_tone(0, 60 + sfx_frames * 18, 10);          /* pulo */
    } else if (sfx_kind == 2) {
        ay_tone(0, 191 - ((30 - sfx_frames) / 8) * 32, 11);
    } else if (sfx_kind == 3) {
        ay_tone(0, 500 - sfx_frames * 20, 11);         /* empurrao */
    } else if (sfx_kind == 4) {
        ay_tone(0, 100 + (40 - sfx_frames) * 14, 12);  /* morte */
    } else if (sfx_kind == 5) {
        ay_tone(0, 700, 12);                           /* pedra */
        ay_noise(4, 8);
    } else if (sfx_kind == 6) {
        ay_tone(0, 255 - ((60 - sfx_frames) / 12) * 40, 11);
    } else {
        ay_noise(6, 10);                               /* flecha */
    }
}

/* ---------------- estado exposto (smoke test le pelo.map) ------- */
#define WORLD_W 640
#define WORLD_H 480
#define MAXBASE 6
#define MAXFIGHT 6
#define MAXMINE 12
#define MAXBUL 14
#define MAXEBUL 12
#define MAXPART 28
#define NSTARS 24
#define NCANNON 6
#define SHIP_SX 64
#define SHIP_SY 106

int ship_hx, ship_hy;           /* posicao em meios-pixels */
int ship_wx, ship_wy;
int heading;                    /* 0=cima, sentido horario, 8 direcoes */
unsigned int score;
int lives;
int level_no;
int bases_left;
int fighters_on;
int bullets_on;
int kills_count;
int bases_destroyed;
int cannons_destroyed;
int deaths_count;
int alert_on;
int spy_on;
int invuln;
int base_x[MAXBASE], base_y[MAXBASE], base_on[MAXBASE];
int base_hp[MAXBASE], cannon_mask[MAXBASE];
int fighter_x[MAXFIGHT], fighter_y[MAXFIGHT], fighter_on[MAXFIGHT];
int mine_x[MAXMINE], mine_y[MAXMINE], mine_on[MAXMINE];

static unsigned int hi_score;
int frame_no;
static int rng_state;
static int fire_timer;
static int spawn_timer;
int spy_x, spy_y, spy_vx, spy_vy, spy_seen;
static int spy_timer;
static int next_extra;
static int fighter_t[MAXFIGHT];
static int bul_x[MAXBUL], bul_y[MAXBUL], bul_vx[MAXBUL],
           bul_vy[MAXBUL], bul_on[MAXBUL], bul_life[MAXBUL];
static int bul_px[MAXBUL], bul_py[MAXBUL], bul_drawn[MAXBUL];
static int ebul_x[MAXEBUL], ebul_y[MAXEBUL], ebul_vx[MAXEBUL],
           ebul_vy[MAXEBUL], ebul_on[MAXEBUL], ebul_life[MAXEBUL];
static int ebul_px[MAXEBUL], ebul_py[MAXEBUL], ebul_drawn[MAXEBUL];
static int part_x[MAXPART], part_y[MAXPART], part_vx[MAXPART],
           part_vy[MAXPART], part_life[MAXPART];
static unsigned char part_col[MAXPART];
static int star_x[NSTARS], star_y[NSTARS];
static int star_px[NSTARS], star_py[NSTARS], star_drawn[NSTARS];

static const signed char dir_x[8] = {0, 1, 1, 1, 0, -1, -1, -1};
static const signed char dir_y[8] = {-1, -1, 0, 1, 1, 1, 0, -1};
static const signed char cannon_ox[NCANNON] =
    {-19, 0, 19, -19, 0, 19};
static const signed char cannon_oy[NCANNON] =
    {-13, -17, -13, 13, 17, 13};
static const int base_pat_x[MAXBASE] =
    {120, 520, 120, 520, 320, 320};
static const int base_pat_y[MAXBASE] =
    {90, 90, 390, 390, 64, 416};

/* save-under: slots 0-11 minas, 12-17 cacadores, 18 espiao, 19 nave */
#define NSAVE 20
static unsigned char save_mem[NSAVE * 64];
static unsigned char save_bx[NSAVE], save_y[NSAVE], save_h[NSAVE],
                     save_on[NSAVE];

static void save_under(int slot, int x, int y, int h)
{
    int bx = x >> 2, r;
    unsigned char *dst = save_mem + slot * 64;
    const unsigned char *src;
    if (bx < 0) bx = 0;
    if (bx > 28) bx = 28;
    if (y < 0) y = 0;
    if (h > 16) h = 16;
    if (y + h > 192) h = 192 - y;
    save_bx[slot] = (unsigned char)bx;
    save_y[slot] = (unsigned char)y;
    save_h[slot] = (unsigned char)h;
    save_on[slot] = 1;
    src = (const unsigned char *)(0x8000 + y * 32 + bx);
    for (r = 0; r < h; r++, src += 32, dst += 4)
        memcpy(dst, src, 4);
}

static void restore_under(int slot)
{
    int r;
    unsigned char *dst;
    const unsigned char *src = save_mem + slot * 64;
    if (!save_on[slot])
        return;
    save_on[slot] = 0;
    dst = (unsigned char *)(0x8000 + save_y[slot] * 32 +
                            save_bx[slot]);
    for (r = 0; r < save_h[slot]; r++, dst += 32, src += 4)
        memcpy(dst, src, 4);
}

static int rnd(int n)
{
    rng_state = rng_state * 25173 + 13849;
    return ((rng_state >> 8) & 0x7FFF) % n;
}

/* Funcoes quentes em assembly: sao centenas de chamadas por
 * quadro (delta/relativo/abs/sinal/wrap de cada entidade) e a
 * versao C do sccz80 custava o quadro inteiro (6 fps medidos);
 * como macros, inchavam o codigo para dentro da janela da VRAM.
 * Todos os chamadores de wrap_w passam v a menos de um periodo
 * do intervalo [0,size): basta um ajuste, sem modulo. */
static int delta_x(int d);
static int delta_y(int d);
static int rel_sx(int wx);
static int rel_sy(int wy);
static int sgn(int v);
static int iabs(int v);
static int wrap_w(int v, int size);
#asm
; nucleo: HL=d, DE=periodo, BC=meio periodo -> HL=d enrolado
delta_core:
    add hl,bc           ; d + meio
    bit 7,h
    jr z,delta_pos
    add hl,de           ; negativo: + periodo
    jr delta_fin
delta_pos:
    push hl
    or a
    sbc hl,de
    jr nc,delta_sub     ; HL ja e d+meio-periodo
    pop hl
    jr delta_fin
delta_sub:
    pop de              ; descarta o valor guardado
    ld de,0             ; (periodo nao e mais necessario)
delta_fin:
    or a
    sbc hl,bc
    ret
_delta_x:
    push ix
    ld ix,0
    add ix,sp
    ld l,(ix+4)
    ld h,(ix+5)
    pop ix
    ld de,640
    ld bc,320
    jp delta_core
_delta_y:
    push ix
    ld ix,0
    add ix,sp
    ld l,(ix+4)
    ld h,(ix+5)
    pop ix
    ld de,480
    ld bc,240
    jp delta_core
_rel_sx:
    push ix
    ld ix,0
    add ix,sp
    ld l,(ix+4)
    ld h,(ix+5)
    pop ix
    ld de,(_ship_wx)
    or a
    sbc hl,de
    ld de,640
    ld bc,320
    call delta_core
    ld de,64
    add hl,de
    ret
_rel_sy:
    push ix
    ld ix,0
    add ix,sp
    ld l,(ix+4)
    ld h,(ix+5)
    pop ix
    ld de,(_ship_wy)
    or a
    sbc hl,de
    ld de,480
    ld bc,240
    call delta_core
    ld de,106
    add hl,de
    ret
_iabs:
    push ix
    ld ix,0
    add ix,sp
    ld l,(ix+4)
    ld h,(ix+5)
    pop ix
    bit 7,h
    ret z
    xor a
    sub l
    ld l,a
    ld a,0
    sbc a,h
    ld h,a
    ret
_sgn:
    push ix
    ld ix,0
    add ix,sp
    ld l,(ix+4)
    ld h,(ix+5)
    pop ix
    ld a,h
    or l
    jr z,sgn_zero
    bit 7,h
    jr nz,sgn_neg
    ld hl,1
    ret
sgn_neg:
    ld hl,-1
    ret
sgn_zero:
    ld hl,0
    ret
_wrap_w:
    push ix
    ld ix,0
    add ix,sp
    ld e,(ix+4)         ; size
    ld d,(ix+5)
    ld l,(ix+6)         ; v
    ld h,(ix+7)
    pop ix
    bit 7,h
    jr nz,wrap_neg
    push hl
    or a
    sbc hl,de
    jr nc,wrap_done     ; HL = v-size
    pop hl
    ret
wrap_done:
    pop de
    ret
wrap_neg:
    add hl,de
    ret
#endasm

static void add_score(int points)
{
    score = (unsigned int)((int)score + points);
    if (score > 60000U)
        score = 60000U;
    if ((int)score >= next_extra) {
        next_extra += 10000;
        if (lives < 9)
            lives++;
        sfx_start(2);
    }
}

static void mirror_score(void)
{
    *(volatile unsigned char *)0x0123 =
        (unsigned char)(score / 100 > 255 ? 255 : score / 100);
    *(volatile unsigned char *)0x0124 =
        (unsigned char)(hi_score / 100 > 255 ? 255 : hi_score / 100);
}

static void spawn_particles(int sx, int sy, int n, unsigned char c)
{
    int i, made = 0;
    for (i = 0; i < MAXPART; i++) {
        if (part_life[i] <= 0) {
            part_x[i] = sx;
            part_y[i] = sy;
            part_vx[i] = rnd(5) - 2;
            part_vy[i] = rnd(5) - 2;
            if (part_vx[i] == 0) {
                if (part_vy[i] == 0)
                    part_vy[i] = 1;
            }
            part_life[i] = 10 + rnd(14);
            part_col[i] = c;
            made++;
            if (made >= n)
                return;
        }
    }
}

static void draw_line(int x0, int y0, int x1, int y1,
                      unsigned char c)
{
    int dx = iabs(x1 - x0), dy = -iabs(y1 - y0);
    int sx = sgn(x1 - x0), sy = sgn(y1 - y0);
    int err = dx + dy, e2, guard = 0;
    if (sx == 0) sx = 1;
    if (sy == 0) sy = 1;
    for (;;) {
        plot(x0, y0, c);
        if (x0 == x1) {
            if (y0 == y1)
                break;
        }
        e2 = 2 * err;
        if (e2 >= dy) {
            err += dy;
            x0 += sx;
        }
        if (e2 <= dx) {
            err += dx;
            y0 += sy;
        }
        if (++guard > 40)
            break;
    }
}

/* ---------------- HUD e radar ---------------- */
static int hud_score, hud_lives, hud_bases, hud_level, hud_alert;

static void draw_radar(void)
{
    int i, rx, ry;
    rect_fast(94, 1, 33, 18, COL_GREEN);
    rect_fast(95, 2, 31, 16, COL_BLUE);
    for (i = 0; i < MAXBASE; i++) {
        if (base_on[i]) {
            rx = 95 + (base_x[i] >> 5) + (base_x[i] >> 6);
            ry = 2 + (base_y[i] >> 5);
            rect_fast(rx, ry, 2, 2, COL_RED);
        }
    }
    for (i = 0; i < MAXFIGHT; i++) {
        if (fighter_on[i]) {
            rx = 95 + (fighter_x[i] >> 5) + (fighter_x[i] >> 6);
            ry = 2 + (fighter_y[i] >> 5);
            plot(rx, ry, COL_YELLOW);
        }
    }
    rx = 95 + (ship_wx >> 5) + (ship_wx >> 6);
    ry = 2 + (ship_wy >> 5);
    rect_fast(rx, ry, 2, 2, COL_GREEN);
}

static void draw_hud(int force)
{
    int i;
    if (force) {
        rect_fast(0, 0, 128, HUD_H, COL_BLUE);
        rect_fast(0, HUD_H - 1, 128, 1, COL_GREEN);
        draw_text(2, 2, "PONTOS", COL_GREEN, 1);
        draw_text(2, 9, "BASES", COL_GREEN, 1);
        draw_text(50, 2, "VIDAS", COL_GREEN, 1);
        draw_text(50, 9, "NIVEL", COL_GREEN, 1);
        hud_score = hud_lives = hud_bases = hud_level = -1;
        hud_alert = -1;
        draw_radar();
    }
    if ((int)score != hud_score) {
        hud_score = (int)score;
        rect_fast(28, 2, 20, 5, COL_BLUE);
        draw_num(28, 2, score, 5, COL_YELLOW);
        mirror_score();
    }
    if (bases_left != hud_bases) {
        hud_bases = bases_left;
        rect_fast(24, 9, 8, 5, COL_BLUE);
        draw_num(24, 9, bases_left, 1, COL_RED);
    }
    if (lives != hud_lives) {
        hud_lives = lives;
        rect_fast(72, 1, 22, 6, COL_BLUE);
        for (i = 0; i < lives; i++) {
            if (i < 4) {
                rect_fast(72 + i * 6, 2, 4, 2, COL_GREEN);
                rect_fast(72 + i * 6, 4, 4, 2, COL_YELLOW);
            }
        }
    }
    if (level_no != hud_level) {
        hud_level = level_no;
        rect_fast(72, 9, 10, 5, COL_BLUE);
        draw_num(72, 9, level_no, 2, COL_YELLOW);
    }
    {
        int show = 0;
        if (alert_on) {
            if ((frame_no >> 4) & 1)
                show = 1;
        }
        if (show != hud_alert) {
            hud_alert = show;
            rect_fast(48, 9, 44, 5, COL_BLUE);
            if (show)
                draw_text(50, 9, "ALERTA", COL_RED, 1);
            else {
                draw_text(50, 9, "NIVEL", COL_GREEN, 1);
                hud_level = -1;
            }
        }
    }
    if ((frame_no & 7) == 0)
        draw_radar();
}

/* ---------------- desenho das entidades ---------------- */
static void draw_ship_at(int cx, int cy, int dir)
{
    int dx = dir_x[dir], dy = dir_y[dir];
    int px = -dy, py = dx;
    int nx = cx + dx * 7, ny = cy + dy * 7;
    int lx = cx - dx * 4 + px * 6, ly = cy - dy * 4 + py * 6;
    int rx = cx - dx * 4 - px * 6, ry = cy - dy * 4 - py * 6;
    draw_line(nx, ny, cx - dx * 5, cy - dy * 5, COL_GREEN);
    draw_line(lx, ly, rx, ry, COL_GREEN);
    draw_line(nx, ny, lx, ly, COL_GREEN);
    draw_line(nx, ny, rx, ry, COL_GREEN);
    rect_fast(cx - 1, cy - 1, 3, 3, COL_YELLOW);
    plot(nx, ny, COL_RED);
    plot(lx, ly, COL_YELLOW);
    plot(rx, ry, COL_YELLOW);
}

static void draw_fighter_at(int cx, int cy)
{
    rect_fast(cx - 5, cy - 1, 11, 3, COL_RED);
    rect_fast(cx - 2, cy - 4, 5, 9, COL_RED);
    rect_fast(cx - 1, cy - 1, 3, 3, COL_YELLOW);
    plot(cx - 6, cy, COL_YELLOW);
    plot(cx + 6, cy, COL_YELLOW);
}

static void draw_mine_at(int cx, int cy)
{
    rect_fast(cx - 2, cy - 2, 5, 5, COL_YELLOW);
    rect_fast(cx - 1, cy - 1, 3, 3, COL_RED);
    rect_fast(cx, cy - 5, 1, 11, COL_YELLOW);
    rect_fast(cx - 5, cy, 11, 1, COL_YELLOW);
    plot(cx - 4, cy - 4, COL_YELLOW);
    plot(cx + 4, cy - 4, COL_YELLOW);
    plot(cx - 4, cy + 4, COL_YELLOW);
    plot(cx + 4, cy + 4, COL_YELLOW);
}

static void draw_spy_at(int cx, int cy)
{
    rect_fast(cx - 7, cy - 2, 15, 5, COL_GREEN);
    rect_fast(cx - 3, cy - 4, 7, 9, COL_GREEN);
    rect_fast(cx - 1, cy - 1, 3, 3, COL_RED);
    if ((frame_no >> 2) & 1)
        plot(cx + 8, cy, COL_YELLOW);
}

static void draw_base(int b)
{
    int cx = rel_sx(base_x[b]), cy = rel_sy(base_y[b]);
    int i, x, y, top, h;
    if (cx < -30) return;
    if (cx > 158) return;
    if (cy < -6) return;
    if (cy > 218) return;
    /* apaga a caixa da base (regiao incremental) e redesenha */
    top = cy - 22;
    h = 44;
    if (top < HUD_H) {
        h -= HUD_H - top;
        top = HUD_H;
    }
    if (top + h > 192)
        h = 192 - top;
    if (h > 0)
        rect_fast(cx - 26, top, 52, h, COL_BLUE);
    /* bracos ligando os canhoes ao nucleo */
    rect_fast(cx - 21, cy - 15, 42, 3, COL_YELLOW);
    rect_fast(cx - 21, cy + 12, 42, 3, COL_YELLOW);
    rect_fast(cx - 2, cy - 19, 4, 38, COL_YELLOW);
    /* nucleo */
    rect_fast(cx - 9, cy - 7, 18, 14, COL_RED);
    rect_fast(cx - 6, cy - 4, 12, 8, COL_YELLOW);
    if ((frame_no >> 3) & 1)
        rect_fast(cx - 3, cy - 2, 6, 4, COL_RED);
    else
        rect_fast(cx - 3, cy - 2, 6, 4, COL_GREEN);
    /* canhoes */
    for (i = 0; i < NCANNON; i++) {
        if (cannon_mask[b] & (1 << i)) {
            x = cx + cannon_ox[i];
            y = cy + cannon_oy[i];
            rect_fast(x - 4, y - 4, 9, 9, COL_GREEN);
            rect_fast(x - 2, y - 2, 5, 5, COL_YELLOW);
            plot(x, y, COL_RED);
        }
    }
}

static void erase_entities(void)
{
    int slot, i;
    for (slot = 0; slot < NSAVE; slot++)
        restore_under(slot);
    for (i = 0; i < MAXBUL; i++) {
        if (bul_drawn[i]) {
            rect_fast(bul_px[i], bul_py[i], 2, 2, COL_BLUE);
            bul_drawn[i] = 0;
        }
    }
    for (i = 0; i < MAXEBUL; i++) {
        if (ebul_drawn[i]) {
            rect_fast(ebul_px[i], ebul_py[i], 2, 2, COL_BLUE);
            ebul_drawn[i] = 0;
        }
    }
    for (i = 0; i < MAXPART; i++) {
        if (part_life[i] > 0)
            plot(part_x[i], part_y[i], COL_BLUE);
    }
    for (i = 0; i < NSTARS; i++) {
        if (star_drawn[i]) {
            plot(star_px[i], star_py[i], COL_BLUE);
            star_drawn[i] = 0;
        }
    }
}

static void draw_entities(void)
{
    int i, sx, sy;
    /* estrelas (fundo rolante) */
    for (i = 0; i < NSTARS; i++) {
        sx = rel_sx(star_x[i]);
        sy = rel_sy(star_y[i]);
        if (sx >= 0) {
            if (sx < 128) {
                if (sy >= HUD_H) {
                    if (sy < 192) {
                        plot(sx, sy, (i & 3) == 0 ?
                             COL_YELLOW : COL_GREEN);
                        star_px[i] = sx;
                        star_py[i] = sy;
                        star_drawn[i] = 1;
                    }
                }
            }
        }
    }
    /* bases gigantes */
    for (i = 0; i < MAXBASE; i++) {
        if (base_on[i])
            draw_base(i);
    }
    /* nave (pisca na invulnerabilidade) */
    {
        int blink = 0;
        if (invuln > 0) {
            if ((frame_no >> 2) & 1)
                blink = 1;
        }
        if (!blink) {
            save_under(19, SHIP_SX - 8, SHIP_SY - 8, 16);
            draw_ship_at(SHIP_SX, SHIP_SY, heading);
        }
    }
    /* minas */
    for (i = 0; i < MAXMINE; i++) {
        if (mine_on[i]) {
            sx = rel_sx(mine_x[i]);
            sy = rel_sy(mine_y[i]);
            if (sx >= -6) {
                if (sx <= 134) {
                    if (sy >= HUD_H + 6) {
                        if (sy <= 186) {
                            save_under(i, sx - 6, sy - 6, 12);
                            draw_mine_at(sx, sy);
                        }
                    }
                }
            }
        }
    }
    /* cacadores */
    for (i = 0; i < MAXFIGHT; i++) {
        if (fighter_on[i]) {
            sx = rel_sx(fighter_x[i]);
            sy = rel_sy(fighter_y[i]);
            if (sx >= -7) {
                if (sx <= 135) {
                    if (sy >= HUD_H + 5) {
                        if (sy <= 187) {
                            save_under(12 + i, sx - 7, sy - 5, 10);
                            draw_fighter_at(sx, sy);
                        }
                    }
                }
            }
        }
    }
    /* espiao */
    if (spy_on) {
        sx = rel_sx(spy_x);
        sy = rel_sy(spy_y);
        if (sx >= -8) {
            if (sx <= 136) {
                if (sy >= HUD_H + 5) {
                    if (sy <= 187) {
                        save_under(18, sx - 8, sy - 5, 10);
                        draw_spy_at(sx, sy);
                    }
                }
            }
        }
    }
    /* tiros da nave (frente e tras) e tiros inimigos */
    for (i = 0; i < MAXBUL; i++) {
        if (bul_on[i]) {
            sx = rel_sx(bul_x[i]);
            sy = rel_sy(bul_y[i]);
            if (sx >= 0) {
                if (sx < 127) {
                    if (sy >= HUD_H) {
                        if (sy < 191) {
                            rect_fast(sx, sy, 2, 2, COL_YELLOW);
                            bul_px[i] = sx;
                            bul_py[i] = sy;
                            bul_drawn[i] = 1;
                        }
                    }
                }
            }
        }
    }
    for (i = 0; i < MAXEBUL; i++) {
        if (ebul_on[i]) {
            sx = rel_sx(ebul_x[i]);
            sy = rel_sy(ebul_y[i]);
            if (sx >= 0) {
                if (sx < 127) {
                    if (sy >= HUD_H) {
                        if (sy < 191) {
                            rect_fast(sx, sy, 2, 2, COL_RED);
                            ebul_px[i] = sx;
                            ebul_py[i] = sy;
                            ebul_drawn[i] = 1;
                        }
                    }
                }
            }
        }
    }
    /* particulas */
    for (i = 0; i < MAXPART; i++) {
        if (part_life[i] > 0)
            plot(part_x[i], part_y[i], part_col[i]);
    }
}

static void clear_screen_blue(void)
{
    int i;
    for (i = 0; i < NSAVE; i++)
        save_on[i] = 0;
    for (i = 0; i < MAXBUL; i++)
        bul_drawn[i] = 0;
    for (i = 0; i < MAXEBUL; i++)
        ebul_drawn[i] = 0;
    for (i = 0; i < NSTARS; i++)
        star_drawn[i] = 0;
    rect_fast(0, 0, 128, 192, COL_BLUE);
}

/* ---------------- montagem do nivel ---------------- */
static void setup_level(void)
{
    int i, j, tries, ok, dx, dy;
    bases_left = level_no + 3;
    if (bases_left > MAXBASE)
        bases_left = MAXBASE;
    for (i = 0; i < MAXBASE; i++) {
        if (i < bases_left) {
            base_on[i] = 1;
            base_x[i] = wrap_w(base_pat_x[i] +
                               ((level_no - 1) & 7) * 53, WORLD_W);
            base_y[i] = wrap_w(base_pat_y[i] +
                               ((level_no - 1) & 7) * 37, WORLD_H);
            base_hp[i] = 3 + level_no / 2;
            if (base_hp[i] > 6)
                base_hp[i] = 6;
            cannon_mask[i] = 0x3F;
        } else {
            base_on[i] = 0;
            cannon_mask[i] = 0;
        }
    }
    for (i = 0; i < MAXMINE; i++) {
        mine_on[i] = 0;
        for (tries = 0; tries < 12; tries++) {
            mine_x[i] = rnd(WORLD_W);
            mine_y[i] = rnd(WORLD_H);
            ok = 1;
            dx = delta_x(mine_x[i] - 320);
            dy = delta_y(mine_y[i] - 240);
            if (iabs(dx) < 70) {
                if (iabs(dy) < 70)
                    ok = 0;
            }
            for (j = 0; j < MAXBASE; j++) {
                if (base_on[j]) {
                    dx = delta_x(mine_x[i] - base_x[j]);
                    dy = delta_y(mine_y[i] - base_y[j]);
                    if (iabs(dx) < 44) {
                        if (iabs(dy) < 40)
                            ok = 0;
                    }
                }
            }
            if (ok) {
                mine_on[i] = 1;
                break;
            }
        }
    }
    for (i = 0; i < NSTARS; i++) {
        star_x[i] = rnd(WORLD_W);
        star_y[i] = rnd(WORLD_H);
        star_drawn[i] = 0;
    }
    for (i = 0; i < MAXFIGHT; i++)
        fighter_on[i] = 0;
    for (i = 0; i < MAXBUL; i++) {
        bul_on[i] = 0;
        bul_drawn[i] = 0;
    }
    for (i = 0; i < MAXEBUL; i++) {
        ebul_on[i] = 0;
        ebul_drawn[i] = 0;
    }
    for (i = 0; i < MAXPART; i++)
        part_life[i] = 0;
    fighters_on = 0;
    bullets_on = 0;
    alert_on = 0;
    spy_on = 0;
    spy_timer = 900;
    spawn_timer = 120;
    ship_hx = 320 * 2;
    ship_hy = 240 * 2;
    ship_wx = 320;
    ship_wy = 240;
    heading = 0;
    invuln = 90;
}

static void respawn_ship(void)
{
    int i;
    ship_hx = 320 * 2;
    ship_hy = 240 * 2;
    ship_wx = 320;
    ship_wy = 240;
    heading = 0;
    invuln = 120;
    for (i = 0; i < MAXFIGHT; i++)
        fighter_on[i] = 0;
    for (i = 0; i < MAXEBUL; i++)
        ebul_on[i] = 0;
    fighters_on = 0;
    spawn_timer = 150;
}

/* ---------------- tiros ---------------- */
static void fire_pair(void)
{
    int i, made = 0;
    for (i = 0; i < MAXBUL; i++) {
        if (!bul_on[i]) {
            int s = made == 0 ? 1 : -1;
            bul_on[i] = 1;
            bul_x[i] = wrap_w(ship_wx + dir_x[heading] * 9 * s,
                              WORLD_W);
            bul_y[i] = wrap_w(ship_wy + dir_y[heading] * 9 * s,
                              WORLD_H);
            bul_vx[i] = dir_x[heading] * 5 * s;
            bul_vy[i] = dir_y[heading] * 5 * s;
            bul_life[i] = 26;
            made++;
            if (made >= 2)
                break;
        }
    }
    if (made > 0)
        sfx_start(1);
}

static void enemy_shoot(int wx, int wy)
{
    int i, dx, dy;
    dx = delta_x(ship_wx - wx);
    dy = delta_y(ship_wy - wy);
    for (i = 0; i < MAXEBUL; i++) {
        if (!ebul_on[i]) {
            ebul_on[i] = 1;
            ebul_x[i] = wx;
            ebul_y[i] = wy;
            ebul_vx[i] = sgn(dx) * 2;
            ebul_vy[i] = sgn(dy) * 2;
            if (ebul_vx[i] == 0) {
                if (ebul_vy[i] == 0)
                    ebul_vy[i] = 2;
            }
            ebul_life[i] = 70;
            return;
        }
    }
}

static void destroy_base(int b, int by_core)
{
    int i, alive = 0;
    for (i = 0; i < NCANNON; i++) {
        if (cannon_mask[b] & (1 << i))
            alive++;
    }
    base_on[b] = 0;
    bases_left--;
    bases_destroyed++;
    spawn_particles(rel_sx(base_x[b]), rel_sy(base_y[b]), 22,
                    COL_RED);
    spawn_particles(rel_sx(base_x[b]), rel_sy(base_y[b]), 10,
                    COL_YELLOW);
    if (by_core)
        add_score(1000 + alive * 100);
    else
        add_score(500);
    sfx_start(5);
}

/* devolve 1 se o tiro acertou algo */
static int bullet_hits(int b)
{
    int i, j, dx, dy;
    for (i = 0; i < MAXFIGHT; i++) {
        if (fighter_on[i]) {
            dx = delta_x(bul_x[b] - fighter_x[i]);
            dy = delta_y(bul_y[b] - fighter_y[i]);
            if (iabs(dx) <= 7) {
                if (iabs(dy) <= 6) {
                    fighter_on[i] = 0;
                    kills_count++;
                    add_score(100);
                    spawn_particles(rel_sx(fighter_x[i]),
                                    rel_sy(fighter_y[i]), 10,
                                    COL_RED);
                    sfx_start(5);
                    return 1;
                }
            }
        }
    }
    for (i = 0; i < MAXMINE; i++) {
        if (mine_on[i]) {
            dx = delta_x(bul_x[b] - mine_x[i]);
            dy = delta_y(bul_y[b] - mine_y[i]);
            if (iabs(dx) <= 6) {
                if (iabs(dy) <= 6) {
                    mine_on[i] = 0;
                    add_score(50);
                    spawn_particles(rel_sx(mine_x[i]),
                                    rel_sy(mine_y[i]), 8,
                                    COL_YELLOW);
                    sfx_start(5);
                    return 1;
                }
            }
        }
    }
    if (spy_on) {
        dx = delta_x(bul_x[b] - spy_x);
        dy = delta_y(bul_y[b] - spy_y);
        if (iabs(dx) <= 8) {
            if (iabs(dy) <= 6) {
                spy_on = 0;
                add_score(500);
                spawn_particles(rel_sx(spy_x), rel_sy(spy_y), 12,
                                COL_GREEN);
                sfx_start(2);
                return 1;
            }
        }
    }
    for (i = 0; i < MAXBASE; i++) {
        if (!base_on[i])
            continue;
        dx = delta_x(bul_x[b] - base_x[i]);
        dy = delta_y(bul_y[b] - base_y[i]);
        if (iabs(dx) > 30)
            continue;
        if (iabs(dy) > 26)
            continue;
        for (j = 0; j < NCANNON; j++) {
            if (cannon_mask[i] & (1 << j)) {
                dx = delta_x(bul_x[b] - (base_x[i] + cannon_ox[j]));
                dy = delta_y(bul_y[b] - (base_y[i] + cannon_oy[j]));
                if (iabs(dx) <= 6) {
                    if (iabs(dy) <= 6) {
                        cannon_mask[i] &= ~(1 << j);
                        cannons_destroyed++;
                        add_score(200);
                        spawn_particles(rel_sx(base_x[i] +
                                               cannon_ox[j]),
                                        rel_sy(base_y[i] +
                                               cannon_oy[j]),
                                        8, COL_YELLOW);
                        sfx_start(3);
                        if (cannon_mask[i] == 0)
                            destroy_base(i, 0);
                        return 1;
                    }
                }
            }
        }
        dx = delta_x(bul_x[b] - base_x[i]);
        dy = delta_y(bul_y[b] - base_y[i]);
        if (iabs(dx) <= 10) {
            if (iabs(dy) <= 8) {
                base_hp[i]--;
                spawn_particles(rel_sx(base_x[i]),
                                rel_sy(base_y[i]), 8, COL_RED);
                if (base_hp[i] <= 0)
                    destroy_base(i, 1);
                else
                    sfx_start(3);
                return 1;
            }
        }
    }
    return 0;
}

/* ---------------- atualizacao do mundo ----------------
 * devolve: 0 normal, 1 nave destruida, 2 nivel vencido */
static int update_world(int input)
{
    int i, j, ix, iy, dx, dy;
    static const signed char dir_table[3][3] = {
        {7, 0, 1}, {6, -1, 2}, {5, 4, 3}
    };

    /* rumo: 8 direcoes pelo comando; a nave voa sempre */
    ix = 0;
    iy = 0;
    if (input & MOVE_LEFT) ix = -1;
    if (input & MOVE_RIGHT) ix = 1;
    if (input & MOVE_UP) iy = -1;
    if (input & MOVE_DOWN) iy = 1;
    if (ix != 0) {
        heading = dir_table[iy + 1][ix + 1];
    } else if (iy != 0) {
        heading = dir_table[iy + 1][ix + 1];
    }
    ship_hx = wrap_w(ship_hx + dir_x[heading] * 3, WORLD_W * 2);
    ship_hy = wrap_w(ship_hy + dir_y[heading] * 3, WORLD_H * 2);
    ship_wx = ship_hx >> 1;
    ship_wy = ship_hy >> 1;

    if (fire_timer > 0)
        fire_timer--;
    if (input & MOVE_FIRE) {
        if (fire_timer <= 0) {
            fire_pair();
            fire_timer = 7;
        }
    }

    /* tiros da nave */
    bullets_on = 0;
    for (i = 0; i < MAXBUL; i++) {
        if (bul_on[i]) {
            bul_x[i] = wrap_w(bul_x[i] + bul_vx[i], WORLD_W);
            bul_y[i] = wrap_w(bul_y[i] + bul_vy[i], WORLD_H);
            bul_life[i]--;
            if (bul_life[i] <= 0)
                bul_on[i] = 0;
            else if (bullet_hits(i))
                bul_on[i] = 0;
            if (bul_on[i])
                bullets_on++;
        }
    }
    if (bases_left <= 0)
        return 2;

    /* surgimento de cacadores */
    if (spawn_timer > 0)
        spawn_timer--;
    else {
        int interval = 230 - level_no * 18;
        int maxf = 2 + level_no;
        if (interval < 80)
            interval = 80;
        if (alert_on)
            interval /= 2;
        if (maxf > MAXFIGHT)
            maxf = MAXFIGHT;
        spawn_timer = interval;
        fighters_on = 0;
        for (i = 0; i < MAXFIGHT; i++) {
            if (fighter_on[i])
                fighters_on++;
        }
        if (fighters_on < maxf) {
            for (i = 0; i < MAXFIGHT; i++) {
                if (!fighter_on[i]) {
                    int a = rnd(8);
                    fighter_on[i] = 1;
                    fighter_x[i] = wrap_w(ship_wx +
                                          dir_x[a] * 150, WORLD_W);
                    fighter_y[i] = wrap_w(ship_wy +
                                          dir_y[a] * 130, WORLD_H);
                    fighter_t[i] = 90 + rnd(90);
                    break;
                }
            }
        }
    }

    /* cacadores perseguem e atiram */
    fighters_on = 0;
    for (i = 0; i < MAXFIGHT; i++) {
        if (!fighter_on[i])
            continue;
        fighters_on++;
        dx = delta_x(ship_wx - fighter_x[i]);
        dy = delta_y(ship_wy - fighter_y[i]);
        if ((frame_no & 1) == 0) {
            fighter_x[i] = wrap_w(fighter_x[i] + sgn(dx), WORLD_W);
            fighter_y[i] = wrap_w(fighter_y[i] + sgn(dy), WORLD_H);
        }
        if (level_no >= 3) {
            if ((frame_no & 3) == 0) {
                fighter_x[i] = wrap_w(fighter_x[i] + sgn(dx),
                                      WORLD_W);
                fighter_y[i] = wrap_w(fighter_y[i] + sgn(dy),
                                      WORLD_H);
            }
        }
        fighter_t[i]--;
        if (fighter_t[i] <= 0) {
            fighter_t[i] = 150 + rnd(120) - level_no * 8;
            if (fighter_t[i] < 70)
                fighter_t[i] = 70;
            if (iabs(dx) < 95) {
                if (iabs(dy) < 95)
                    enemy_shoot(fighter_x[i], fighter_y[i]);
            }
        }
    }

    /* canhoes das bases atiram quando a nave chega perto */
    if ((frame_no & 31) == 0) {
        for (i = 0; i < MAXBASE; i++) {
            if (!base_on[i])
                continue;
            dx = delta_x(ship_wx - base_x[i]);
            dy = delta_y(ship_wy - base_y[i]);
            if (iabs(dx) < 85) {
                if (iabs(dy) < 75) {
                    for (j = 0; j < NCANNON; j++) {
                        if (cannon_mask[i] & (1 << j)) {
                            enemy_shoot(base_x[i] + cannon_ox[j],
                                        base_y[i] + cannon_oy[j]);
                            break;
                        }
                    }
                }
            }
        }
    }

    /* espiao: se escapar, dispara o ALERTA */
    if (!spy_on) {
        if (spy_timer > 0)
            spy_timer--;
        else {
            spy_on = 1;
            spy_seen = 0;
            spy_x = wrap_w(ship_wx - 170, WORLD_W);
            spy_y = wrap_w(ship_wy - 60 + rnd(120), WORLD_H);
            spy_vx = 2;
            spy_vy = 0;
            spy_timer = 1400;
        }
    } else {
        spy_x = wrap_w(spy_x + spy_vx, WORLD_W);
        spy_y = wrap_w(spy_y + spy_vy, WORLD_H);
        dx = delta_x(spy_x - ship_wx);
        dy = delta_y(spy_y - ship_wy);
        if (iabs(dx) < 70) {
            if (iabs(dy) < 70)
                spy_seen = 1;
        }
        if (spy_seen) {
            if (iabs(dx) > 240) {
                spy_on = 0;
                if (!alert_on) {
                    alert_on = 1;
                    sfx_start(7);
                }
            }
        }
    }

    /* tiros inimigos */
    for (i = 0; i < MAXEBUL; i++) {
        if (ebul_on[i]) {
            ebul_x[i] = wrap_w(ebul_x[i] + ebul_vx[i], WORLD_W);
            ebul_y[i] = wrap_w(ebul_y[i] + ebul_vy[i], WORLD_H);
            ebul_life[i]--;
            if (ebul_life[i] <= 0)
                ebul_on[i] = 0;
        }
    }

    /* particulas */
    for (i = 0; i < MAXPART; i++) {
        if (part_life[i] > 0) {
            part_x[i] += part_vx[i];
            part_y[i] += part_vy[i];
            part_life[i]--;
        }
    }

    if (invuln > 0) {
        invuln--;
        return 0;
    }

    /* colisoes com a nave */
    for (i = 0; i < MAXFIGHT; i++) {
        if (fighter_on[i]) {
            dx = delta_x(fighter_x[i] - ship_wx);
            dy = delta_y(fighter_y[i] - ship_wy);
            if (iabs(dx) <= 9) {
                if (iabs(dy) <= 8)
                    return 1;
            }
        }
    }
    for (i = 0; i < MAXMINE; i++) {
        if (mine_on[i]) {
            dx = delta_x(mine_x[i] - ship_wx);
            dy = delta_y(mine_y[i] - ship_wy);
            if (iabs(dx) <= 8) {
                if (iabs(dy) <= 8)
                    return 1;
            }
        }
    }
    for (i = 0; i < MAXBASE; i++) {
        if (!base_on[i])
            continue;
        dx = delta_x(base_x[i] - ship_wx);
        dy = delta_y(base_y[i] - ship_wy);
        if (iabs(dx) <= 12) {
            if (iabs(dy) <= 10)
                return 1;
        }
        for (j = 0; j < NCANNON; j++) {
            if (cannon_mask[i] & (1 << j)) {
                dx = delta_x(base_x[i] + cannon_ox[j] - ship_wx);
                dy = delta_y(base_y[i] + cannon_oy[j] - ship_wy);
                if (iabs(dx) <= 8) {
                    if (iabs(dy) <= 8)
                        return 1;
                }
            }
        }
    }
    for (i = 0; i < MAXEBUL; i++) {
        if (ebul_on[i]) {
            dx = delta_x(ebul_x[i] - ship_wx);
            dy = delta_y(ebul_y[i] - ship_wy);
            if (iabs(dx) <= 6) {
                if (iabs(dy) <= 6)
                    return 1;
            }
        }
    }
    return 0;
}

static void explosion_animation(void)
{
    int i, f;
    spawn_particles(SHIP_SX, SHIP_SY, 24, COL_YELLOW);
    spawn_particles(SHIP_SX, SHIP_SY, 12, COL_RED);
    sfx_start(4);
    for (f = 0; f < 42; f++) {
        erase_entities();
        for (i = 0; i < MAXPART; i++) {
            if (part_life[i] > 0) {
                part_x[i] += part_vx[i];
                part_y[i] += part_vy[i];
                part_life[i]--;
            }
        }
        invuln = 2;             /* nave some durante a explosao */
        draw_entities();
        sfx_tick(1);
        frame_wait();
        frame_no++;
    }
    sound_off();
}

static void play_game(void)
{
    score = 0;
    lives = 3;
    level_no = 1;
    kills_count = 0;
    bases_destroyed = 0;
    cannons_destroyed = 0;
    deaths_count = 0;
    next_extra = 10000;
    rng_state = (int)ticks | 1;
    setup_level();
    clear_screen_blue();
    draw_hud(1);

    while (lives > 0) {
        int input, dt, step, result = 0;
        unsigned int now = ticks;
        static unsigned int last_ticks;
        dt = (int)((now - last_ticks) / 12U);
        last_ticks = now;
        if (dt < 1) dt = 1;
        if (dt > 2) dt = 2;
        frame_no++;
        input = read_input();
        erase_entities();
        for (step = 0; step < dt; step++) {
            if (result == 0)
                result = update_world(input);
        }
        if (result == 2) {                      /* nivel vencido */
            add_score(500 * level_no);
            draw_entities();
            draw_hud(0);
            sfx_start(6);
            {
                int i;
                for (i = 0; i < 55; i++) {
                    sfx_tick(1);
                    frame_wait();
                    frame_no++;
                }
            }
            sound_off();
            level_no++;
            setup_level();
            clear_screen_blue();
            draw_hud(1);
            continue;
        }
        if (result == 1) {                      /* nave destruida */
            lives--;
            deaths_count++;
            draw_hud(0);
            explosion_animation();
            if (lives <= 0)
                return;
            respawn_ship();
            clear_screen_blue();
            draw_hud(1);
            continue;
        }
        draw_entities();
        draw_hud(0);
        sfx_tick(dt);
        frame_wait();
    }
}

/* ---------------- titulo e fim de jogo -------------------------- */
static void draw_title(void)
{
    int i;
    score = 0;
    lives = 3;
    level_no = 1;
    rng_state = 12345;
    setup_level();
    clear_screen_blue();
    for (i = 0; i < NSTARS; i++) {
        plot(rnd(128), 20 + rnd(168),
             (i & 3) == 0 ? COL_YELLOW : COL_GREEN);
    }
    draw_text_c(16, "RUPTUS", COL_RED, 3);
    draw_text_c(14, "RUPTUS", COL_YELLOW, 3);
    draw_text_c(34, "MC-1000 PL48", COL_GREEN, 2);
    /* base decorativa com a nave ao lado */
    ship_wx = 320;
    ship_wy = 240;
    base_x[0] = 320;
    base_y[0] = 240;
    base_on[0] = 1;
    cannon_mask[0] = 0x3F;
    draw_base(0);
    draw_ship_at(24, 150, 1);
    draw_fighter_at(104, 146);
    draw_mine_at(24, 84);
    draw_spy_at(104, 84);
    rect_fast(0, 128, 128, 46, COL_BLUE);
    draw_text_c(130, "DESTRUA AS BASES", COL_YELLOW, 1);
    draw_text_c(139, "NUCLEO OU 6 CANHOES", COL_GREEN, 1);
    draw_text_c(148, "TIRO PARA FRENTE E TRAS", COL_GREEN, 1);
    draw_text_c(157, "O P Q A RUMO - M FOGO", COL_GREEN, 1);
    draw_text_c(166, "ESPIAO FUGIU - ALERTA", COL_RED, 1);
    if (hi_score > 0) {
        draw_text(30, 176, "RECORDE", COL_GREEN, 1);
        draw_num(62, 176, hi_score, 5, COL_YELLOW);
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
                control_joystick_mode =
                    input_fire_joy && !input_fire_key;
                return;
            }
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
    rect_fast(14, 52, 100, 84, COL_GREEN);
    rect_fast(16, 54, 96, 80, COL_BLUE);
    draw_text_c(64, "FIM DE JOGO", COL_RED, 2);
    draw_text_c(62, "FIM DE JOGO", COL_YELLOW, 2);
    draw_text(26, 86, "PONTOS", COL_GREEN, 1);
    draw_num(54, 86, score, 5, COL_YELLOW);
    draw_text(26, 96, "BASES", COL_GREEN, 1);
    draw_num(50, 96, bases_destroyed, 2, COL_YELLOW);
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
