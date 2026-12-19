/*
 * SPACE SATAN 2 MC-1000 - conversao homebrew para o CCE MC-1000
 * -----------------------------------------------------------------
 * Recriacao ORIGINAL, escrita do zero em C (z88dk, alvo +mc1000),
 * inspirada apenas no registro de catalogo do classico espacial
 * do NEC PC-6001 (Space Satan 2, PC-6000 Note No.1, ASCII, 1983,
 * Mode 1 Page 1): jogo espacial parte 2/continacao, sem descricao
 * detalhada localizada. Como nao ha regras publicas do original,
 * esta e uma implementacao original de tiro espacial com
 * identidade de "parte 2": setores, inimigos e chefao proprios,
 * sem depender do Space Satan 1. Nenhuma ROM, codigo, arte ou som
 * do original foi copiado. Sequencia 11 do conjunto "Jogos
 * PC 6001 - MC 1000".
 * Credito: Preparado pelo Dr. Marcelo Coelho Silva, advogado
 * OAB-ES 28266.
 *
 * Motor reaproveitado dos portes anteriores (Freeway/H.E.R.O./
 * Pitfall! MC-1000, provados no MAME4droid do Marcelo):
 *  - Modo de jogo do MC-1000: fita principal -subtype=gaming
 *    (TLOAD, origem 0x0100, entrada 0x0200), pagina de variaveis
 *    0x0100-0x01FF reinicializada na partida, placar espelhado em
 *    MC_SCOREA/MC_SCOREB (pontos/100) e IRQ da ROM NAO encadeada.
 *  - MC6847 em CG6: 128x192, 4 cores, VRAM em 0x8000, porta
 *    0x80 = 0x98 (CSS=0: verde/amarelo/azul/vermelho). CSS=0 e o
 *    certo aqui: azul e o espaco (fundo), vermelho sao os demonios
 *    e o chefao, amarelo a nave, os tiros e os olhos, verde o HUD
 *    e os orbes. O CSS=1 (buff/ciano/magenta/laranja) tiraria o
 *    azul do espaco e o vermelho dos demonios; o RG6 (256x192,
 *    2 cores) tiraria a leitura por cor nave/inimigo/tiro/orbe,
 *    entao nao houve duvida real: CG6 direto, sem segunda imagem.
 *  - Desenho incremental com save-under: fundo (espaco, nebulosa
 *    e planeta distante) desenhado uma vez; a cada quadro so as
 *    entidades e as estrelas em rolagem sao apagadas (bytes sob
 *    cada sprite restaurados, ordem inversa) e redesenhadas.
 *  - AY-3-8910 direto, reg7 reescrito a cada varredura da matriz.
 *  - Joystick 1 em paralelo a linha Y1 (sobe=I, desce=Q,
 *    esquerda=Y, direita=1, fogo=9). Quem comeca escolhe o modo:
 *    fogo = joystick (Q desce); M/espaco = teclado (Q sobe,
 *    A desce, O/P lados, M/espaco atira).
 *  - IRQ propria de 368 Hz so contando ticks; movimento
 *    compensado por dt (passos por quadro).
 */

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
    {'A', {2,5,7,5,5}}, {'B', {6,5,6,5,6}},
    {'J', {7,1,1,5,2}}, {'K', {5,5,6,5,5}},
    {'W', {5,5,7,7,5}}, {'X', {5,5,2,5,5}}, {'Z', {7,1,2,4,7}}, {'C', {3,4,4,4,3}},
    {'D', {6,5,5,5,6}}, {'E', {7,4,6,4,7}}, {'F', {7,4,6,4,4}},
    {'G', {3,4,5,5,3}}, {'H', {5,5,7,5,5}}, {'I', {7,2,2,2,7}},
    {'L', {4,4,4,4,7}},
    {'M', {5,7,7,5,5}}, {'N', {5,7,7,7,5}}, {'O', {2,5,5,5,2}},
    {'P', {6,5,6,4,4}}, {'Q', {2,5,5,6,3}}, {'R', {6,5,6,5,5}},
    {'S', {3,4,2,1,6}}, {'T', {7,2,2,2,2}}, {'V', {5,5,5,5,2}}, {'Y', {5,5,2,2,2}}, {'-', {0,0,7,0,0}}, {'!', {2,2,2,0,2}}, {'U', {5,5,5,5,7}}, {':', {0,2,0,2,0}},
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
    char buf[8];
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
 * Canal A: efeitos. Ruido no canal C: respingo/queda.
 * Mixer 0x5C: IOA saida (bit6=1), IOB entrada (bit7=0), tom A
 * ligado, tons B/C desligados, ruido so no C. A varredura da
 * matriz reescreve este mesmo valor no reg7. */
#define AY_MIXER 0x5C

static int sfx_frames;
static int sfx_kind; /*1 tiro 2 bonus 3 - 4 morte 5 impacto 6 explosao 7 setor*/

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
        ay_tone(0, 60 + sfx_frames * 18, 10);          /* tiro */
    } else if (sfx_kind == 2) {
        ay_tone(0, 191 - ((36 - sfx_frames) / 9) * 32, 11);
    } else if (sfx_kind == 3) {
        ay_tone(0, 300 - sfx_frames * 8, 11);          /* tiro inimigo */
    } else if (sfx_kind == 4) {
        ay_tone(0, 100 + (40 - sfx_frames) * 14, 12);  /* morte */
    } else if (sfx_kind == 5) {
        ay_tone(0, 700, 12);                           /* impacto */
    } else if (sfx_kind == 6) {
        ay_noise(8, 12);                               /* explosao */
        ay_tone(0, 400, 6);
    } else {
        ay_tone(0, 255 - ((60 - sfx_frames) / 12) * 40, 11);
    }
}



/* ---------------- estado exposto (smoke test le pelo .map) ------- */
typedef unsigned char u8;
typedef signed char s8;
u8 ship_x, ship_y;
unsigned int score;
u8 lives;
u8 sector;
u8 kills_count;
u8 deaths_count;
int shots_fired;
u8 enemies_alive;
u8 enemies_spawned;
u8 sector_quota;
u8 invuln;
u8 boss_on;
u8 boss_hp;
u8 boss_x, boss_y;
u8 weapon;
u8 won;
u8 en_on[8], en_x[8], en_y[8], en_type[8], en_hp[8];

static unsigned int hi_score;
static int frame_no;
static u8 fire_cool, death_timer, banner_timer, banner_kind,
          banner_drawn;
static u8 spawn_timer, boss_timer, boss_phase, kills_since_orb;
static int next_extra;
static int last_input;
static unsigned int rng_state;
static s8 en_vx[8];
static u8 en_phase[8], en_fire[8];
static u8 bul_on[6], bul_x[6], bul_y[6];
static s8 bul_vx[6];
static u8 ebul_on[6], ebul_x[6], ebul_y[6];
static s8 ebul_vx[6];
static u8 orb_on, orb_x, orb_y;
static u8 star_x[8], star_y[8];
static int hud_score, hud_left, hud_boss;
static s8 hud_lives, hud_sector, hud_weapon;

#define NEN 8
#define NBUL 6
#define NEBUL 6
#define NSTAR 8

static const s8 sin_tab[64] = {
    0,6,12,18,24,30,35,40,45,49,53,56,59,61,62,63,
    64,63,62,61,59,56,53,49,45,40,35,30,24,18,12,6,
    0,-6,-12,-18,-24,-30,-35,-40,-45,-49,-53,-56,-59,-61,-62,-63,
    -64,-63,-62,-61,-59,-56,-53,-49,-45,-40,-35,-30,-24,-18,-12,-6
};
static int sin_a(int a) { return sin_tab[a & 63]; }

/* save-under: 0 nave, 1-8 inimigos, 9-14 tiros, 15-20 tiros
 * inimigos, 21 chefao (tambem guarda o fundo do banner),
 * 22 orbe, 23-34 estrelas em rolagem. Salva TODOS antes de
 * desenhar qualquer um e restaura na ordem inversa. */
#define NSAVE 35
static u8 buf_ship[80], buf_en[416], buf_bul[72], buf_ebul[60],
          buf_boss[390], buf_orb[24], buf_star[24];
static u8 *save_buf[NSAVE];
static u8 save_bx[NSAVE], save_y[NSAVE], save_bw[NSAVE],
          save_h[NSAVE], save_on[NSAVE];

static void init_save_bufs(void)
{
    int i;
    save_buf[0] = buf_ship;
    for (i = 0; i < NEN; i++) save_buf[1 + i] = buf_en + i * 52;
    for (i = 0; i < NBUL; i++) save_buf[9 + i] = buf_bul + i * 12;
    for (i = 0; i < NEBUL; i++) save_buf[15 + i] = buf_ebul + i * 10;
    save_buf[21] = buf_boss;
    save_buf[22] = buf_orb;
    for (i = 0; i < NSTAR; i++) save_buf[23 + i] = buf_star + i * 2;
}

static void save_under(int slot, int x, int y, int bw, int h)
{
    int bx = x >> 2, r;
    u8 *dst = save_buf[slot];
    const u8 *src;
    if (bx < 0) bx = 0;
    if (bx > 32 - bw) bx = 32 - bw;
    if (y < 0) y = 0;
    if (y > 192 - h) y = 192 - h;
    save_bx[slot] = (u8)bx;
    save_y[slot] = (u8)y;
    save_bw[slot] = (u8)bw;
    save_h[slot] = (u8)h;
    save_on[slot] = 1;
    src = (const u8 *)(0x8000 + y * 32 + bx);
    for (r = 0; r < h; r++, src += 32, dst += bw)
        memcpy(dst, src, bw);
}

static void restore_under(int slot)
{
    int r;
    u8 *dst;
    const u8 *src = save_buf[slot];
    if (!save_on[slot])
        return;
    save_on[slot] = 0;
    dst = (u8 *)(0x8000 + save_y[slot] * 32 + save_bx[slot]);
    for (r = 0; r < save_h[slot]; r++, dst += 32, src += save_bw[slot])
        memcpy(dst, src, save_bw[slot]);
}

static void erase_entities(void)
{
    int i;
    for (i = NSAVE - 1; i >= 0; i--)
        restore_under(i);
}

static unsigned int rnd(void)
{
    rng_state = rng_state * 25173U + 13849U;
    return (rng_state >> 8) & 0xFF;
}

#define MC_SCOREA  ((volatile unsigned char *)0x0123)
#define MC_SCOREB  ((volatile unsigned char *)0x0124)

static void mirror_score(void)
{
    unsigned int s = score / 100;
    *MC_SCOREA = (unsigned char)(s & 0xFF);
    *MC_SCOREB = (unsigned char)((s >> 8) & 0xFF);
}

static void add_score(int points)
{
    score += (unsigned int)points;
    if ((int)score >= next_extra) {
        next_extra += 10000;
        if (lives < 9)
            lives++;
        sfx_start(7);
    }
    mirror_score();
}

static int near_box(int x1, int y1, int x2, int y2, int r)
{
    int dx = x1 - x2, dy = y1 - y2;
    if (dx < 0) dx = -dx;
    if (dy < 0) dy = -dy;
    if (dx >= r) return 0;
    if (dy >= r) return 0;
    return 1;
}

/* sprites por tabela: {dx, dy, w, h, cor} - desenho original */
static void draw_spr(int x, int y, const s8 *t, int n)
{
    int i;
    for (i = 0; i < n; i++, t += 5)
        rect_fast(x + t[0], y + t[1], t[2], t[3], (u8)t[4]);
}
static const s8 spr_ship[] = {
    -1,-7,3,5,1, -3,-3,7,6,1, -7,1,5,3,0, 3,1,5,3,0,
    -1,-4,3,3,2, -1,-8,3,2,3
};
static const s8 spr_imp[] = {          /* diabrete */
    -4,-5,3,3,1, 2,-5,3,3,1, -4,-3,9,7,3, -3,4,7,2,3,
    -2,-1,1,1,1, 2,-1,1,1,1, -2,2,5,1,1
};
static const s8 spr_garg[] = {         /* gargula */
    -6,-4,5,3,0, 2,-4,5,3,0, -3,-4,7,9,3,
    -1,-2,1,1,1, 1,-2,1,1,1, -1,5,3,2,1
};
static const s8 spr_disco[] = {        /* disco cultista */
    -2,-5,5,4,3, -6,-1,13,3,0, -4,2,9,2,1, 0,-3,1,1,1
};
static const s8 spr_boss[] = {         /* Satanas espacial */
    -21,-13,6,9,1, 16,-13,6,9,1, -17,-7,35,18,3,
    -11,11,23,5,3, -13,-2,8,5,1, 6,-2,8,5,1,
    -11,-1,3,3,2, 9,-1,3,3,2, -8,6,17,3,2,
    -6,9,3,4,1, 4,9,3,4,1, -24,2,6,5,0, 19,2,6,5,0
};
static const s8 spr_orb[] = { -2,-3,5,7,0, -1,-2,3,5,1, 0,0,1,1,3 };

/* ---------------- fundo: espaco, nebulosa, planeta -------------- */
static void init_stars(void)
{
    int i;
    for (i = 0; i < NSTAR; i++) {
        star_x[i] = 4 + (rnd() % 120);
        star_y[i] = 20 + (rnd() % 166);
    }
}

static void draw_space(void)
{
    int i;
    rect_fast(0, 0, 128, 192, COL_BLUE);
    for (i = 0; i < 22; i++)            /* nebulosa ao fundo */
        rect_fast(6 + (rnd() % 112), 24 + (rnd() % 130), 5, 2,
                  (i & 1) ? COL_RED : COL_GREEN);
    rect_fast(0, 180, 16, 12, COL_GREEN);   /* planeta distante */
    rect_fast(3, 184, 6, 3, COL_YELLOW);
    rect_fast(0, 178, 20, 2, COL_YELLOW);   /* anel */
    for (i = 0; i < 26; i++)
        plot(rnd() & 127, 20 + (rnd() % 168),
             (i & 3) == 0 ? COL_YELLOW : COL_GREEN);
}

static void draw_background(void)
{
    draw_space();
    rect_fast(0, 0, 128, 16, COL_GREEN);
    rect_fast(0, 16, 128, 2, COL_YELLOW);
    draw_text(2, 2, "PONTOS", COL_BLUE, 1);
    draw_text(72, 2, "SETOR", COL_BLUE, 1);
    draw_text(2, 9, "ARMA", COL_BLUE, 1);
    draw_text(72, 9, "ALVOS", COL_BLUE, 1);
    hud_score = -1; hud_lives = -1; hud_sector = -1;
    hud_weapon = -1; hud_left = -1; hud_boss = -1;
}

static void draw_hud(void)
{
    int i, left, bw;
    if (hud_score != (int)score) {
        hud_score = (int)score;
        rect_fast(28, 2, 34, 5, COL_GREEN);
        draw_num(28, 2, score, 6, COL_YELLOW);
    }
    if (hud_sector != (s8)sector) {
        hud_sector = (s8)sector;
        rect_fast(94, 2, 10, 5, COL_GREEN);
        draw_num(94, 2, sector, 2, COL_YELLOW);
    }
    if (hud_lives != (s8)lives) {
        hud_lives = (s8)lives;
        rect_fast(106, 1, 21, 7, COL_GREEN);
        for (i = 0; i < lives && i < 5; i++)
            rect_fast(106 + i * 4, 3, 3, 3, COL_RED);
    }
    if (hud_weapon != (s8)weapon) {
        hud_weapon = (s8)weapon;
        rect_fast(20, 9, 16, 5, COL_GREEN);
        for (i = 0; i < weapon; i++)
            rect_fast(20 + i * 5, 10, 4, 3, COL_RED);
    }
    if (boss_on) {
        if (hud_boss != boss_hp) {
            hud_boss = boss_hp;
            hud_left = -1;
            rect_fast(96, 9, 30, 5, COL_GREEN);
            bw = boss_hp;
            if (bw > 28) bw = 28;
            if (bw > 0)
                rect_fast(96, 10, bw, 3, COL_RED);
        }
    } else {
        left = sector_quota - kills_count;
        if (left < 0) left = 0;
        if (hud_left != left) {
            hud_left = left;
            hud_boss = -1;
            rect_fast(96, 9, 30, 5, COL_GREEN);
            draw_num(96, 9, (unsigned int)left, 2, COL_YELLOW);
        }
    }
}

static void draw_entities(void)
{
    int i, blink;
    for (i = 0; i < NSTAR; i++)
        save_under(23 + i, star_x[i], star_y[i], 1, 2);
    if (boss_on)
        save_under(21, boss_x - 25, boss_y - 14, 13, 30);
    for (i = 0; i < NEN; i++)
        if (en_on[i])
            save_under(1 + i, en_x[i] - 7, en_y[i] - 6, 4, 13);
    if (orb_on)
        save_under(22, orb_x - 4, orb_y - 4, 3, 8);
    for (i = 0; i < NBUL; i++)
        if (bul_on[i])
            save_under(9 + i, bul_x[i] - 2, bul_y[i] - 4, 2, 6);
    for (i = 0; i < NEBUL; i++)
        if (ebul_on[i])
            save_under(15 + i, ebul_x[i] - 2, ebul_y[i] - 2, 2, 5);
    save_under(0, ship_x - 8, ship_y - 9, 5, 16);

    for (i = 0; i < NSTAR; i++)
        plot(star_x[i], star_y[i],
             (i & 3) == 0 ? COL_YELLOW : COL_GREEN);
    if (boss_on) {
        draw_spr(boss_x, boss_y, spr_boss, 13);
        if (boss_timer > 0 && (frame_no & 2))
            rect_fast(boss_x - 17, boss_y - 7, 35, 3, COL_YELLOW);
    }
    for (i = 0; i < NEN; i++)
        if (en_on[i]) {
            if (en_type[i] == 0)
                draw_spr(en_x[i], en_y[i], spr_imp, 7);
            else if (en_type[i] == 1)
                draw_spr(en_x[i], en_y[i], spr_garg, 6);
            else
                draw_spr(en_x[i], en_y[i], spr_disco, 4);
        }
    if (orb_on)
        draw_spr(orb_x, orb_y, spr_orb, 3);
    for (i = 0; i < NBUL; i++)
        if (bul_on[i])
            rect_fast(bul_x[i] - 1, bul_y[i] - 3, 2, 5, COL_YELLOW);
    for (i = 0; i < NEBUL; i++)
        if (ebul_on[i])
            rect_fast(ebul_x[i] - 1, ebul_y[i] - 1, 3, 3, COL_RED);
    blink = 0;
    if (invuln > 0 && ((frame_no >> 2) & 1))
        blink = 1;
    if (death_timer == 0 && !blink) {
        draw_spr(ship_x, ship_y, spr_ship, 6);
        if (last_input & (MOVE_UP | MOVE_LEFT | MOVE_RIGHT))
            rect_fast(ship_x - 1, ship_y + 4, 3, 3,
                      (frame_no & 2) ? COL_RED : COL_YELLOW);
    }
    if (death_timer > 0) {
        int r = (36 - death_timer) / 3;
        if (r > 7) r = 7;
        rect_fast(ship_x - r, ship_y, r * 2, 2, COL_RED);
        rect_fast(ship_x, ship_y - r, 2, r * 2, COL_YELLOW);
        rect_fast(ship_x - r, ship_y - r, 3, 3, COL_YELLOW);
    }
}

/* ---------------- mundo ------------------------------------------ */
static void spawn_enemy(int from_boss)
{
    int i, cap, roll;
    cap = 3 + sector;
    if (cap > 7) cap = 7;
    if (!from_boss) {
        if (enemies_alive >= cap)
            return;
        if (enemies_spawned >= sector_quota)
            return;
    }
    for (i = 0; i < NEN; i++) {
        if (en_on[i])
            continue;
        en_on[i] = 1;
        roll = rnd() % 100;
        if (from_boss || sector == 1 || roll < 55)
            en_type[i] = 0;
        else if (sector == 2 || roll < 85)
            en_type[i] = 1;
        else
            en_type[i] = 2;
        en_x[i] = 14 + (rnd() % 100);
        en_y[i] = 26;
        if (from_boss) {
            en_x[i] = boss_x + ((rnd() & 1) ? -24 : 24);
            en_y[i] = boss_y + 14;
        }
        en_phase[i] = rnd() & 63;
        en_vx[i] = (rnd() & 1) ? 1 : -1;
        en_fire[i] = 40 + (rnd() % 50);
        en_hp[i] = en_type[i] + 1;
        enemies_alive++;
        if (!from_boss)
            enemies_spawned++;
        return;
    }
}

static void start_sector(void)
{
    sector_quota = 10 + sector * 4;
    enemies_spawned = 0;
    kills_count = 0;
    boss_on = 0;
    spawn_timer = 30;
    banner_timer = 70;
    banner_kind = 1;
    banner_drawn = 0;
}

static void start_boss(void)
{
    boss_on = 1;
    boss_hp = 24 + sector * 14;
    boss_x = 64;
    boss_y = 48;
    boss_phase = 0;
    boss_timer = 0;
    banner_timer = 70;
    banner_kind = 2;
    banner_drawn = 0;
    sfx_start(3);
}

static void kill_ship(void)
{
    if (death_timer > 0)
        return;
    deaths_count++;
    death_timer = 36;
    weapon = 1;
    sfx_start(4);
}

static void enemy_shoot(int x, int y, int vx)
{
    int j;
    for (j = 0; j < NEBUL; j++)
        if (!ebul_on[j]) {
            ebul_on[j] = 1;
            ebul_x[j] = (u8)x;
            ebul_y[j] = (u8)y;
            ebul_vx[j] = (s8)vx;
            return;
        }
}

static void update_world(int input)
{
    int i, j;

    for (i = 0; i < NSTAR; i++) {       /* rolagem das estrelas */
        star_y[i] += 2;
        if (star_y[i] > 190) {
            star_y[i] = 20;
            star_x[i] = 4 + (rnd() % 120);
        }
    }

    if (death_timer > 0) {
        death_timer--;
        if (death_timer == 0) {
            lives--;
            if (lives > 0) {
                ship_x = 64;
                ship_y = 168;
                invuln = 100;
                for (i = 0; i < NEBUL; i++)
                    ebul_on[i] = 0;
            }
        }
    } else {
        if (input & MOVE_LEFT) ship_x -= 2;
        if (input & MOVE_RIGHT) ship_x += 2;
        if (input & MOVE_UP) ship_y -= 2;
        if (input & MOVE_DOWN) ship_y += 2;
        if (ship_x < 9) ship_x = 9;
        if (ship_x > 119) ship_x = 119;
        if (ship_y < 96) ship_y = 96;
        if (ship_y > 182) ship_y = 182;
        if (fire_cool > 0) fire_cool--;
        if ((input & MOVE_FIRE) && fire_cool == 0) {
            int made = 0;
            for (i = 0; i < NBUL && made < weapon; i++) {
                if (bul_on[i])
                    continue;
                bul_on[i] = 1;
                bul_y[i] = ship_y - 9;
                if (weapon == 1) {
                    bul_x[i] = ship_x;
                    bul_vx[i] = 0;
                } else if (weapon == 2) {
                    bul_x[i] = ship_x + (made == 0 ? -4 : 4);
                    bul_vx[i] = 0;
                } else {
                    bul_x[i] = ship_x + (made - 1) * 4;
                    bul_vx[i] = (s8)(made - 1);
                }
                made++;
                shots_fired++;
            }
            if (made > 0) {
                fire_cool = 7;
                sfx_start(1);
            }
        }
    }
    if (invuln > 0) invuln--;

    if (!boss_on) {
        spawn_timer--;
        if (spawn_timer <= 0) {
            spawn_timer = 42 - sector * 3;
            if (spawn_timer < 18) spawn_timer = 18;
            spawn_enemy(0);
        }
        if (enemies_spawned >= sector_quota && enemies_alive == 0 &&
            death_timer == 0)
            start_boss();
    }

    if (boss_on) {                      /* chefao */
        boss_phase = (boss_phase + 1) & 63;
        boss_x = 64 + ((sin_a(boss_phase) * 34) >> 6);
        boss_y = 48 + ((sin_a(boss_phase * 2) * 8) >> 6);
        if (boss_timer > 0) boss_timer--;
        if ((frame_no % 55) == 0 && death_timer == 0) {
            enemy_shoot(boss_x - 10, boss_y + 16, -1);
            enemy_shoot(boss_x, boss_y + 18, 0);
            enemy_shoot(boss_x + 10, boss_y + 16, 1);
            sfx_start(5);
        }
        if ((frame_no % 170) == 0 && enemies_alive < 3)
            spawn_enemy(1);
    }

    for (i = 0; i < NEN; i++) {         /* inimigos */
        if (!en_on[i])
            continue;
        en_phase[i] = (en_phase[i] + 1) & 63;
        if (en_type[i] == 0) {          /* diabrete ondulando */
            en_y[i] += 1;
            if ((frame_no & 1) == 0 && sector >= 3)
                en_y[i] += 1;
            en_x[i] += (sin_a(en_phase[i] * 2) >> 5);
        } else if (en_type[i] == 1) {   /* gargula zigue-zague */
            if ((frame_no & 1) == 0)
                en_y[i] += 1;
            en_x[i] += en_vx[i] * 2;
            if (en_x[i] < 14 || en_x[i] > 114)
                en_vx[i] = -en_vx[i];
        } else {                        /* disco persegue coluna */
            if (en_y[i] < 52)
                en_y[i] += 1;
            else if (en_x[i] < ship_x - 2)
                en_x[i] += 1;
            else if (en_x[i] > ship_x + 2)
                en_x[i] -= 1;
        }
        if (en_x[i] < 9) en_x[i] = 9;
        if (en_x[i] > 119) en_x[i] = 119;
        if (en_y[i] > 188) {            /* escapou: volta a fila */
            en_on[i] = 0;
            enemies_alive--;
            if (!boss_on && enemies_spawned > 0)
                enemies_spawned--;
            continue;
        }
        if (en_type[i] > 0 && death_timer == 0) {
            en_fire[i]--;
            if (en_fire[i] == 0) {
                en_fire[i] = 90 - sector * 6;
                if (en_fire[i] < 45) en_fire[i] = 45;
                j = 0;
                if (ship_x < en_x[i] - 12) j = -1;
                if (ship_x > en_x[i] + 12) j = 1;
                enemy_shoot(en_x[i], en_y[i] + 7, j);
            }
        }
    }

    for (i = 0; i < NBUL; i++) {
        if (!bul_on[i])
            continue;
        bul_y[i] -= 4;
        bul_x[i] += bul_vx[i];
        if (bul_y[i] < 20 || bul_x[i] < 2 || bul_x[i] > 126)
            bul_on[i] = 0;
    }
    for (i = 0; i < NEBUL; i++) {
        if (!ebul_on[i])
            continue;
        ebul_y[i] += 3;
        ebul_x[i] += ebul_vx[i];
        if (ebul_y[i] > 190 || ebul_x[i] < 2 || ebul_x[i] > 126)
            ebul_on[i] = 0;
    }
    if (orb_on) {
        orb_y += 1;
        if (orb_y > 190)
            orb_on = 0;
    }

    for (i = 0; i < NBUL; i++) {        /* tiro x inimigos/chefao */
        if (!bul_on[i])
            continue;
        for (j = 0; j < NEN; j++) {
            if (!en_on[j])
                continue;
            if (near_box(bul_x[i], bul_y[i], en_x[j], en_y[j], 8)) {
                bul_on[i] = 0;
                en_hp[j]--;
                if (en_hp[j] == 0) {
                    en_on[j] = 0;
                    enemies_alive--;
                    if (!boss_on)
                        kills_count++;
                    add_score(100 * (en_type[j] + 1));
                    sfx_start(6);
                    kills_since_orb++;
                    if (kills_since_orb >= 8 && !orb_on &&
                        weapon < 3) {
                        kills_since_orb = 0;
                        orb_on = 1;
                        orb_x = en_x[j];
                        orb_y = en_y[j];
                    }
                } else {
                    add_score(25);
                    sfx_start(5);
                }
                break;
            }
        }
        if (bul_on[i] && boss_on &&
            bul_x[i] > boss_x - 24 && bul_x[i] < boss_x + 24 &&
            bul_y[i] > boss_y - 14 && bul_y[i] < boss_y + 18) {
            bul_on[i] = 0;
            boss_hp--;
            boss_timer = 6;
            add_score(50);
            sfx_start(5);
            if (boss_hp == 0) {
                boss_on = 0;
                add_score(2000 + sector * 500);
                for (j = 0; j < NEBUL; j++)
                    ebul_on[j] = 0;
                for (j = 0; j < NEN; j++)
                    en_on[j] = 0;
                enemies_alive = 0;
                if (sector == 4)
                    won = 1;
                sector++;
                if (invuln < 80) invuln = 80;
                start_sector();
                if (won && sector == 5) {
                    banner_kind = 3;
                    banner_timer = 110;
                    banner_drawn = 0;
                }
                sfx_start(7);
            }
        }
    }

    if (death_timer > 0)
        return;
    if (orb_on && near_box(ship_x, ship_y, orb_x, orb_y, 10)) {
        orb_on = 0;
        if (weapon < 3)
            weapon++;
        add_score(250);
        sfx_start(2);
    }
    if (invuln > 0)
        return;
    for (i = 0; i < NEN; i++) {
        if (!en_on[i])
            continue;
        if (near_box(ship_x, ship_y, en_x[i], en_y[i], 9)) {
            en_on[i] = 0;
            enemies_alive--;
            if (!boss_on && enemies_spawned > 0)
                enemies_spawned--;
            kill_ship();
            return;
        }
    }
    if (boss_on && ship_x > boss_x - 26 && ship_x < boss_x + 26 &&
        ship_y > boss_y - 16 && ship_y < boss_y + 20) {
        kill_ship();
        return;
    }
    for (i = 0; i < NEBUL; i++) {
        if (!ebul_on[i])
            continue;
        if (near_box(ship_x, ship_y, ebul_x[i], ebul_y[i], 7)) {
            ebul_on[i] = 0;
            kill_ship();
            return;
        }
    }
}

static void draw_banner(int dt)
{
    /* banner sem save-under: ao expirar, o fundo e redesenhado
     * uma unica vez (entidades ja apagadas neste ponto do quadro).
     * O timer anda por dt, nao por quadro desenhado. */
    if (banner_timer == 0)
        return;
    if (!banner_drawn) {
        banner_drawn = 1;
        rect_fast(24, 84, 80, 18, COL_GREEN);
        if (banner_kind == 1) {
            draw_text(34, 88, "SETOR", COL_BLUE, 2);
            draw_num(76, 88, sector, 2, COL_YELLOW);
            draw_text_c(97, "DESTRUA A LEGIAO", COL_YELLOW, 1);
        } else if (banner_kind == 2) {
            draw_text_c(88, "SATANAS", COL_RED, 2);
            draw_text_c(97, "O CHEFAO CHEGOU!", COL_YELLOW, 1);
        } else {
            draw_text_c(88, "VITORIA!", COL_RED, 2);
            draw_text_c(97, "MAS ELE VOLTA...", COL_YELLOW, 1);
        }
    }
    if (banner_timer <= dt) {
        banner_timer = 0;
        draw_background();
        draw_hud();
    } else
        banner_timer -= dt;
}

static int play_game(void)
{
    int i, input, dt, step;
    unsigned int prev_ticks;
    score = 0;
    lives = 3;
    sector = 1;
    weapon = 1;
    won = 0;
    next_extra = 10000;
    deaths_count = 0;
    shots_fired = 0;
    enemies_alive = 0;
    death_timer = 0;
    invuln = 60;
    fire_cool = 0;
    kills_since_orb = 0;
    last_input = 0;
    ship_x = 64;
    ship_y = 168;
    boss_on = 0;
    orb_on = 0;
    for (i = 0; i < NEN; i++) en_on[i] = 0;
    for (i = 0; i < NBUL; i++) bul_on[i] = 0;
    for (i = 0; i < NEBUL; i++) ebul_on[i] = 0;
    for (i = 0; i < NSAVE; i++) save_on[i] = 0;
    start_sector();
    mirror_score();
    init_stars();
    draw_background();
    draw_hud();
    draw_entities();
    prev_ticks = ticks;
    while (lives > 0) {
        input = read_input();
        last_input = input;
        frame_wait();
        dt = (int)(ticks - prev_ticks) / 12;
        prev_ticks = ticks;
        if (dt < 1) dt = 1;
        if (dt > 3) dt = 3;
        erase_entities();
        for (step = 0; step < dt; step++) {
            frame_no++;
            update_world(input);
            if (lives == 0)
                break;
        }
        draw_hud();
        draw_banner(dt);
        draw_entities();
        sfx_tick(dt);
    }
    sound_off();
    return 0;
}

/* ---------------- titulo e fim de jogo -------------------------- */
static void title_screen(void)
{
    int input, prev = 0xFFFF;
    int deco_x = 20, dir = 1;
    init_stars();
    draw_space();
    draw_text_c(12, "SPACE", COL_RED, 3);
    draw_text_c(10, "SPACE", COL_YELLOW, 3);
    draw_text_c(32, "SATAN 2", COL_RED, 3);
    draw_text_c(54, "A LEGIAO VOLTOU - PARTE 2", COL_YELLOW, 1);
    draw_spr(64, 82, spr_boss, 13);
    draw_text_c(110, "4 SETORES E O CHEFAO", COL_GREEN, 1);
    draw_text_c(118, "PEGUE ORBES P ARMA TRIPLA", COL_GREEN, 1);
    draw_text_c(148, "O P LADOS  Q SOBE  A DESCE", COL_GREEN, 1);
    draw_text_c(156, "M OU ESPACO ATIRA", COL_YELLOW, 1);
    draw_text_c(184, "MARCELO COELHO SILVA", COL_GREEN, 1);
    if (hi_score > 0) {
        draw_text(34, 128, "RECORDE", COL_GREEN, 1);
        draw_num(66, 128, hi_score, 6, COL_YELLOW);
    }
    for (input = 0; input < NSAVE; input++)
        save_on[input] = 0;
    prev = 0xFFFF;
    for (;;) {
        input = read_input();
        if ((input & MOVE_FIRE) && !(prev & MOVE_FIRE)) {
            control_joystick_mode = input_fire_joy && !input_fire_key;
            erase_entities();
            return;
        }
        prev = input;
        frame_wait();
        frame_no++;
        erase_entities();
        deco_x += dir;
        if (deco_x > 104 || deco_x < 24)
            dir = -dir;
        save_under(0, deco_x - 8, 132, 5, 16);
        save_under(1, 128 - deco_x - 7, 132, 4, 13);
        draw_spr(deco_x, 141, spr_ship, 6);
        draw_spr(128 - deco_x, 137, spr_imp, 7);
        if ((frame_no & 15) == 0) {
            rect_fast(8, 166, 112, 7, COL_BLUE);
            if ((frame_no >> 4) & 1)
                draw_text_c(167, "M TECLADO FOGO JOYSTICK",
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
    draw_text(28, 86, "PONTOS", COL_GREEN, 1);
    draw_num(58, 86, score, 6, COL_YELLOW);
    draw_text(28, 96, "SETOR", COL_GREEN, 1);
    draw_num(58, 96, sector, 2, COL_YELLOW);
    draw_text(28, 106, "RECORDE", COL_GREEN, 1);
    draw_num(62, 106, hi_score, 6, COL_YELLOW);
    if (won)
        draw_text_c(118, "SATANAS DERROTADO!", COL_RED, 1);
    else if (score >= hi_score && score > 0)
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
    rng_state = 0xACE1;
    init_save_bufs();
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
