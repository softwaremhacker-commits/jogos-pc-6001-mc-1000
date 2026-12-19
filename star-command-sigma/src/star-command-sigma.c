/*
 * STAR COMMAND SIGMA MC-1000 - conversao homebrew para o CCE MC-1000
 * -----------------------------------------------------------------
 * Recriacao ORIGINAL, escrita do zero em C (z88dk, alvo +mc1000),
 * inspirada apenas na descricao publica do jogo espacial do
 * NEC PC-6000 Note No.1 (ASCII, 1983, Mode 1): comando de
 * frota/base defendendo setores, mirando e atirando contra
 * ondas de invasores. Nenhuma ROM, codigo, arte ou som do
 * original foi copiado; desenhos, regras, sons e textos sao
 * originais, feitos para o hardware do MC-1000. Sequencia 11 do
 * conjunto "Jogos PC 6001 - MC 1000".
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
 *    certo aqui: azul e o espaco (fundo), verde o terreno, o HUD
 *    e as torres, amarelo as cupulas, a mira e os interceptadores,
 *    vermelho os invasores e os avisos. O CSS=1 (buff/ciano/
 *    magenta/laranja) daria fundo magenta ou buff e tiraria o
 *    azul do espaco e o verde do terreno; o RG6 (256x192, 2
 *    cores) tiraria a leitura por cor de base/invasor/mira/tiro,
 *    entao nao houve duvida real: CG6 direto, sem segunda imagem.
 *  - Desenho incremental com save-under: fundo (espaco, estrelas,
 *    divisas de setor, terreno e bases) desenhado uma vez; a cada
 *    quadro so as entidades sao apagadas (bytes sob cada sprite
 *    restaurados, ordem inversa) e redesenhadas (salvando o
 *    fundo de todas antes de desenhar qualquer uma). Bases so
 *    sao redesenhadas quando o HP muda.
 *  - AY-3-8910 direto, reg7 reescrito a cada varredura da matriz.
 *  - Joystick 1 em paralelo a linha Y1 (sobe=I, desce=Q,
 *    esquerda=Y, direita=1, fogo=9). Quem comeca escolhe o modo:
 *    fogo = joystick; M/espaco = teclado (O/P/Q/A miram).
 *  - IRQ propria de 368 Hz so contando ticks; movimento
 *    compensado por dt (passos por quadro).
 *
 * Regras originais: quatro bases de setor (A-D, 3 HP cada) no
 * rodape; invasores descem mirando uma base viva e causam dano
 * ao chegar (cruzador causa 2). A mira se move livre; atirar
 * lanca um interceptador da base viva mais perto ate o ponto
 * mirado, onde explode com raio de dano. Ondas com cota
 * crescente; limpar a onda paga bonus por base viva e repara
 * 1 HP de cada base viva. Perder as quatro bases encerra.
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
int aim_x, aim_y;               /* mira do comando */
unsigned int score;
int lives;                      /* = bases vivas (espelho p/ HUD) */
int wave;
int kills_count;
int shots_fired;
int enemies_alive;
int enemies_spawned;
int wave_quota;
int resolved_count;             /* destruidos + que atingiram base */
int base_hits;
int sectors_lost;
int bases_alive;
int base_hp[4];
int en_on[8], en_x[8], en_y[8], en_hp[8], en_target[8], en_kind[8];

static unsigned int hi_score;
static int frame_no;
static int fire_cool;
static int banner_timer;
static int spawn_timer;
static int last_input;
static int base_drawn_hp[4];
static unsigned int rng_state;
static int en_xfp[8], en_yfp[8], en_vx[8], en_vy[8];
static int bolt_on[3], bolt_x[3], bolt_y[3], bolt_tx[3], bolt_ty[3];
static int bolt_vx[3], bolt_vy[3], bolt_from[3];
static int boom_on[3], boom_x[3], boom_y[3], boom_r[3], boom_t[3];
static int star_x[40], star_y[40];
static int hud_score, hud_wave, hud_left, hud_bases;

#define NEN 8
#define NBOLT 3
#define NBOOM 3
#define GROUND_Y 160
static const int base_cx[4] = { 16, 48, 80, 112 };

/* save-under: 0 mira, 1-8 inimigos, 9-11 interceptadores,
 * 12-14 explosoes. Salva TODOS antes de desenhar qualquer um e
 * restaura na ordem inversa ao apagar. */
#define NSAVE 15
static unsigned char buf_aim[44], buf_en[416], buf_bolt[72],
                     buf_boom[234];
static unsigned char *save_buf[NSAVE] = {
    buf_aim,
    buf_en, buf_en + 52, buf_en + 104, buf_en + 156,
    buf_en + 208, buf_en + 260, buf_en + 312, buf_en + 364,
    buf_bolt, buf_bolt + 24, buf_bolt + 48,
    buf_boom, buf_boom + 78, buf_boom + 156
};
static unsigned char save_bx[NSAVE], save_y[NSAVE], save_bw[NSAVE],
                     save_h[NSAVE], save_on[NSAVE];

static void save_under(int slot, int x, int y, int bw, int h)
{
    int bx = x >> 2, r;
    unsigned char *dst = save_buf[slot];
    const unsigned char *src;
    if (bx < 0) bx = 0;
    if (bx > 32 - bw) bx = 32 - bw;
    if (y < 0) y = 0;
    if (y > 192 - h) y = 192 - h;
    save_bx[slot] = (unsigned char)bx;
    save_y[slot] = (unsigned char)y;
    save_bw[slot] = (unsigned char)bw;
    save_h[slot] = (unsigned char)h;
    save_on[slot] = 1;
    src = (const unsigned char *)(0x8000 + y * 32 + bx);
    for (r = 0; r < h; r++, src += 32, dst += bw)
        memcpy(dst, src, bw);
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
    mirror_score();
}

static int dist2(int x1, int y1, int x2, int y2)
{
    int dx = x1 - x2, dy = y1 - y2;
    return dx * dx + dy * dy;
}

static int iabs(int v) { return v < 0 ? -v : v; }

/* ---------------- fundo: espaco, setores e bases ----------------- */
static void init_stars(void)
{
    int i;
    for (i = 0; i < 40; i++) {
        star_x[i] = (int)rnd() & 127;
        star_y[i] = 20 + ((int)rnd() % 136);
    }
}

static void draw_base(int b)
{
    int cx = base_cx[b], hp = base_hp[b], i;
    rect_fast(cx - 15, GROUND_Y, 31, 32, COL_BLUE);
    rect_fast(cx - 15, GROUND_Y + 14, 31, 18, COL_GREEN);
    rect_fast(cx - 15, GROUND_Y + 14, 31, 2, COL_YELLOW);
    if (hp <= 0) {
        /* escombros do setor perdido */
        rect_fast(cx - 10, GROUND_Y + 10, 6, 4, COL_RED);
        rect_fast(cx - 2, GROUND_Y + 8, 5, 6, COL_RED);
        rect_fast(cx + 5, GROUND_Y + 11, 7, 3, COL_RED);
        draw_text(cx - 2, GROUND_Y + 20, "X", COL_RED, 1);
    } else {
        unsigned char dome = hp == 3 ? COL_YELLOW :
                             hp == 2 ? COL_GREEN : COL_RED;
        /* cupula e torre de lancamento, desenho original */
        rect_fast(cx - 7, GROUND_Y + 8, 15, 6, dome);
        rect_fast(cx - 4, GROUND_Y + 5, 9, 3, dome);
        rect_fast(cx - 1, GROUND_Y - 4, 3, 10, COL_GREEN);
        rect_fast(cx - 3, GROUND_Y - 6, 7, 3, COL_YELLOW);
        rect_fast(cx - 1, GROUND_Y + 9, 3, 3, COL_BLUE);
        rect_fast(cx - 11, GROUND_Y + 11, 4, 3, COL_GREEN);
        rect_fast(cx + 8, GROUND_Y + 11, 4, 3, COL_GREEN);
        for (i = 0; i < hp; i++)
            rect_fast(cx - 6 + i * 5, GROUND_Y + 19, 4, 3, COL_YELLOW);
    }
    draw_text(cx - 10, GROUND_Y + 26, "SETOR", COL_BLUE, 1);
    {
        char buf[2];
        buf[0] = (char)('A' + b);
        buf[1] = 0;
        draw_text(cx + 11, GROUND_Y + 26, buf, COL_YELLOW, 1);
    }
    base_drawn_hp[b] = hp;
}

static void draw_space(void)
{
    int i, y;
    rect_fast(0, 0, 128, 192, COL_BLUE);
    for (i = 0; i < 40; i++)
        plot(star_x[i], star_y[i],
             (i & 3) == 0 ? COL_YELLOW : COL_GREEN);
    /* divisas pontilhadas dos quatro setores */
    for (y = 22; y < GROUND_Y; y += 6) {
        plot(32, y, COL_GREEN);
        plot(64, y, COL_GREEN);
        plot(96, y, COL_GREEN);
    }
}

static void draw_background(void)
{
    int b;
    draw_space();
    rect_fast(0, 0, 128, 16, COL_GREEN);
    rect_fast(0, 16, 128, 2, COL_YELLOW);
    draw_text(2, 2, "PONTOS", COL_BLUE, 1);
    draw_text(72, 2, "ONDA", COL_BLUE, 1);
    draw_text(2, 9, "BASES", COL_BLUE, 1);
    draw_text(72, 9, "ALVOS", COL_BLUE, 1);
    for (b = 0; b < 4; b++)
        draw_base(b);
    hud_score = -1; hud_wave = -1; hud_left = -1; hud_bases = -1;
}

static void draw_hud(void)
{
    int left, b;
    if (hud_score != (int)score) {
        hud_score = (int)score;
        rect_fast(28, 2, 34, 5, COL_GREEN);
        draw_num(28, 2, score, 6, COL_YELLOW);
    }
    if (hud_wave != wave) {
        hud_wave = wave;
        rect_fast(92, 2, 10, 5, COL_GREEN);
        draw_num(92, 2, (unsigned int)wave, 2, COL_YELLOW);
    }
    if (hud_bases != bases_alive) {
        hud_bases = bases_alive;
        rect_fast(26, 8, 34, 7, COL_GREEN);
        for (b = 0; b < 4; b++)
            if (base_hp[b] > 0)
                rect_fast(27 + b * 8, 10, 6, 3, COL_YELLOW);
            else
                rect_fast(27 + b * 8, 10, 6, 3, COL_RED);
    }
    left = wave_quota - resolved_count;
    if (left < 0) left = 0;
    if (hud_left != left) {
        hud_left = left;
        rect_fast(96, 9, 14, 5, COL_GREEN);
        draw_num(96, 9, (unsigned int)left, 2, COL_YELLOW);
    }
    for (b = 0; b < 4; b++)
        if (base_drawn_hp[b] != base_hp[b])
            draw_base(b);
}

/* ---------------- entidades: desenhar ---------------------------- */
static void draw_enemy_at(int x, int y, int kind, int hp)
{
    if (kind == 1) {            /* dardo: pequeno e rapido */
        rect_fast(x - 1, y - 3, 3, 3, COL_RED);
        rect_fast(x - 3, y, 7, 2, COL_RED);
        plot(x, y + 3, COL_YELLOW);
    } else if (kind == 2) {     /* cruzador: grande, blindado */
        rect_fast(x - 6, y - 3, 13, 3, COL_RED);
        rect_fast(x - 4, y, 9, 3, COL_RED);
        rect_fast(x - 2, y + 3, 5, 2, COL_RED);
        rect_fast(x - 2, y - 6, 5, 3, COL_RED);
        rect_fast(x - 1, y - 2, 3, 3,
                  hp > 1 ? COL_GREEN : COL_YELLOW);
    } else {                    /* invasor padrao */
        rect_fast(x - 4, y - 3, 9, 3, COL_RED);
        rect_fast(x - 2, y, 5, 3, COL_RED);
        rect_fast(x - 5, y - 1, 2, 2, COL_YELLOW);
        rect_fast(x + 4, y - 1, 2, 2, COL_YELLOW);
        plot(x, y + 4, COL_YELLOW);
    }
}

static void draw_entities(void)
{
    int i, a;
    /* salva o fundo de todos antes de desenhar qualquer um */
    for (i = 0; i < NEN; i++)
        if (en_on[i])
            save_under(1 + i, en_x[i] - 7, en_y[i] - 7, 4, 13);
    for (i = 0; i < NBOLT; i++)
        if (bolt_on[i])
            save_under(9 + i, bolt_x[i] - 7, bolt_y[i] - 3, 4, 6);
    for (i = 0; i < NBOOM; i++)
        if (boom_on[i])
            save_under(12 + i, boom_x[i] - 11, boom_y[i] - 6, 6, 13);
    save_under(0, aim_x - 7, aim_y - 5, 4, 11);

    for (i = 0; i < NEN; i++)
        if (en_on[i])
            draw_enemy_at(en_x[i], en_y[i], en_kind[i], en_hp[i]);
    for (i = 0; i < NBOLT; i++)
        if (bolt_on[i]) {
            plot(bolt_x[i] - (bolt_vx[i] >> 5),
                 bolt_y[i] - (bolt_vy[i] >> 5), COL_GREEN);
            rect_fast(bolt_x[i] - 1, bolt_y[i] - 1, 3, 3, COL_YELLOW);
        }
    for (i = 0; i < NBOOM; i++)
        if (boom_on[i]) {
            int r = boom_r[i];
            rect_fast(boom_x[i] - r, boom_y[i] - 1, r * 2, 2,
                      COL_YELLOW);
            rect_fast(boom_x[i] - 1, boom_y[i] - r / 2, 2, r,
                      COL_RED);
            for (a = 0; a < 8; a++) {
                static const signed char dx[8] =
                    { 1, 1, 0, -1, -1, -1, 0, 1 };
                static const signed char dy[8] =
                    { 0, 1, 1, 1, 0, -1, -1, -1 };
                plot(boom_x[i] + dx[a] * r,
                     boom_y[i] + dy[a] * r / 2,
                     (a & 1) ? COL_RED : COL_YELLOW);
            }
        }
    /* mira do comando: circulo aberto com cruz central */
    {
        unsigned char c = fire_cool > 0 ? COL_GREEN : COL_YELLOW;
        rect_fast(aim_x - 6, aim_y, 4, 1, c);
        rect_fast(aim_x + 3, aim_y, 4, 1, c);
        rect_fast(aim_x, aim_y - 5, 1, 4, c);
        rect_fast(aim_x, aim_y + 2, 1, 4, c);
        plot(aim_x, aim_y, COL_RED);
    }
}

/* ---------------- mundo ------------------------------------------ */
static int pick_target(void)
{
    int i, n = 0, pick, seen = 0;
    for (i = 0; i < 4; i++)
        if (base_hp[i] > 0)
            n++;
    if (n == 0)
        return 0;
    pick = (int)rnd() % n;
    for (i = 0; i < 4; i++)
        if (base_hp[i] > 0) {
            if (seen == pick)
                return i;
            seen++;
        }
    return 0;
}

static void spawn_enemy(void)
{
    int i, cap, tx, ty, dx, dy, steps, speed;
    cap = 3 + wave;
    if (cap > NEN) cap = NEN;
    if (enemies_alive >= cap)
        return;
    if (enemies_spawned >= wave_quota)
        return;
    if (bases_alive <= 0)
        return;
    for (i = 0; i < NEN; i++) {
        if (en_on[i])
            continue;
        en_on[i] = 1;
        en_target[i] = pick_target();
        en_xfp[i] = (8 + ((int)rnd() % 112)) << 4;
        en_yfp[i] = 22 << 4;
        en_kind[i] = 0;
        en_hp[i] = 1;
        speed = 5 + wave;
        if (wave >= 2 && (rnd() & 3) == 0) {
            en_kind[i] = 1;             /* dardo */
            speed += 5;
        } else if (wave >= 3 && (rnd() % 5) == 0) {
            en_kind[i] = 2;             /* cruzador */
            en_hp[i] = 2;
            if (wave >= 6)
                en_hp[i] = 3;
            speed = 4 + wave / 2;
        }
        if (speed > 16) speed = 16;
        tx = base_cx[en_target[i]];
        ty = GROUND_Y + 6;
        dx = tx - (en_xfp[i] >> 4);
        dy = ty - 22;
        steps = dy * 16 / speed;
        if (steps < 1) steps = 1;
        en_vx[i] = dx * 16 / steps;
        en_vy[i] = speed;
        enemies_spawned++;
        enemies_alive++;
        en_x[i] = en_xfp[i] >> 4;
        en_y[i] = en_yfp[i] >> 4;
        return;
    }
}

static void start_wave(void)
{
    wave_quota = 8 + wave * 3;
    enemies_spawned = 0;
    resolved_count = 0;
    kills_count = 0;
    spawn_timer = 25;
    banner_timer = 70;
}

static void start_boom(int x, int y)
{
    int i;
    for (i = 0; i < NBOOM; i++)
        if (!boom_on[i]) {
            boom_on[i] = 1;
            boom_x[i] = x;
            boom_y[i] = y;
            boom_r[i] = 3;
            boom_t[i] = 14;
            return;
        }
}

static void damage_base(int b, int dmg)
{
    if (base_hp[b] <= 0)
        return;
    base_hp[b] -= dmg;
    base_hits++;
    sfx_start(6);
    if (base_hp[b] <= 0) {
        base_hp[b] = 0;
        bases_alive--;
        lives = bases_alive;
        sectors_lost++;
        start_boom(base_cx[b], GROUND_Y + 4);
        sfx_start(4);
        /* invasores mirando o setor perdido escolhem outro alvo */
        {
            int i;
            for (i = 0; i < NEN; i++)
                if (en_on[i] && en_target[i] == b &&
                    bases_alive > 0) {
                    int tx, dx, dy, steps;
                    en_target[i] = pick_target();
                    tx = base_cx[en_target[i]];
                    dx = tx - en_x[i];
                    dy = GROUND_Y + 6 - en_y[i];
                    if (dy < 8) dy = 8;
                    steps = dy * 16 / en_vy[i];
                    if (steps < 1) steps = 1;
                    en_vx[i] = dx * 16 / steps;
                }
        }
    }
}

static void fire_bolt(void)
{
    int i, b, best = -1, bestd = 0, dx, dy, steps;
    for (b = 0; b < 4; b++)
        if (base_hp[b] > 0) {
            int d = iabs(base_cx[b] - aim_x);
            if (best < 0 || d < bestd) {
                best = b;
                bestd = d;
            }
        }
    if (best < 0)
        return;
    for (i = 0; i < NBOLT; i++)
        if (!bolt_on[i]) {
            bolt_on[i] = 1;
            bolt_from[i] = best;
            bolt_x[i] = base_cx[best];
            bolt_y[i] = GROUND_Y - 6;
            bolt_tx[i] = aim_x;
            bolt_ty[i] = aim_y;
            dx = aim_x - bolt_x[i];
            dy = aim_y - bolt_y[i];
            steps = iabs(dy);
            if (iabs(dx) > steps) steps = iabs(dx);
            steps = steps / 5;
            if (steps < 4) steps = 4;
            bolt_vx[i] = dx * 16 / steps;
            bolt_vy[i] = dy * 16 / steps;
            shots_fired++;
            fire_cool = 10;
            sfx_start(1);
            return;
        }
}

static void update_world(int input)
{
    int i, j;

    /* mira do comando */
    if (input & MOVE_LEFT) aim_x -= 2;
    if (input & MOVE_RIGHT) aim_x += 2;
    if (input & MOVE_UP) aim_y -= 2;
    if (input & MOVE_DOWN) aim_y += 2;
    if (aim_x < 6) aim_x = 6;
    if (aim_x > 121) aim_x = 121;
    if (aim_y < 24) aim_y = 24;
    if (aim_y > GROUND_Y - 8) aim_y = GROUND_Y - 8;
    if (fire_cool > 0) fire_cool--;
    if ((input & MOVE_FIRE) && fire_cool == 0)
        fire_bolt();

    spawn_timer--;
    if (spawn_timer <= 0) {
        spawn_timer = 55 - wave * 3;
        if (spawn_timer < 22) spawn_timer = 22;
        spawn_enemy();
    }
    /* invasores descem rumo a base alvo */
    for (i = 0; i < NEN; i++) {
        if (!en_on[i])
            continue;
        en_xfp[i] += en_vx[i];
        en_yfp[i] += en_vy[i];
        en_x[i] = en_xfp[i] >> 4;
        en_y[i] = en_yfp[i] >> 4;
        if (en_y[i] >= GROUND_Y + 2) {
            int dmg = en_kind[i] == 2 ? 2 : 1;
            en_on[i] = 0;
            enemies_alive--;
            resolved_count++;
            start_boom(en_x[i], GROUND_Y);
            damage_base(en_target[i], dmg);
        }
    }
    /* interceptadores voam ate o ponto mirado e explodem */
    for (i = 0; i < NBOLT; i++) {
        if (!bolt_on[i])
            continue;
        bolt_x[i] += bolt_vx[i] >> 4;
        bolt_y[i] += bolt_vy[i] >> 4;
        if (dist2(bolt_x[i], bolt_y[i], bolt_tx[i], bolt_ty[i]) < 36 ||
            bolt_y[i] <= bolt_ty[i]) {
            bolt_on[i] = 0;
            start_boom(bolt_tx[i], bolt_ty[i]);
            sfx_start(6);
            for (j = 0; j < NEN; j++) {
                if (!en_on[j])
                    continue;
                if (dist2(bolt_tx[i], bolt_ty[i],
                          en_x[j], en_y[j]) < 144) {
                    en_hp[j]--;
                    if (en_hp[j] <= 0) {
                        en_on[j] = 0;
                        enemies_alive--;
                        resolved_count++;
                        kills_count++;
                        add_score(en_kind[j] == 2 ? 300 :
                                  en_kind[j] == 1 ? 150 : 100);
                    } else {
                        add_score(50);
                        sfx_start(5);
                    }
                }
            }
        }
    }
    for (i = 0; i < NBOOM; i++)
        if (boom_on[i]) {
            boom_t[i]--;
            if (boom_r[i] < 11)
                boom_r[i] += 2;
            if (boom_t[i] <= 0)
                boom_on[i] = 0;
        }
    /* fim da onda: bonus por base viva e reparo parcial */
    if (enemies_spawned >= wave_quota && enemies_alive == 0 &&
        bases_alive > 0) {
        int b;
        add_score(200 * bases_alive);
        for (b = 0; b < 4; b++)
            if (base_hp[b] > 0 && base_hp[b] < 3)
                base_hp[b]++;
        wave++;
        start_wave();
        sfx_start(7);
    }
}

static unsigned char banner_buf[360];   /* 20 bytes x 18 linhas */

static void draw_banner(void)
{
    int r;
    if (banner_timer > 0) {
        banner_timer--;
        if (banner_timer == 0) {
            unsigned char *dst = (unsigned char *)(0x8000 + 70 * 32 + 6);
            const unsigned char *src = banner_buf;
            for (r = 0; r < 18; r++, dst += 32, src += 20)
                memcpy(dst, src, 20);
        } else if (banner_timer == 69) {
            const unsigned char *src =
                (const unsigned char *)(0x8000 + 70 * 32 + 6);
            unsigned char *dst = banner_buf;
            for (r = 0; r < 18; r++, src += 32, dst += 20)
                memcpy(dst, src, 20);
            rect_fast(24, 70, 80, 18, COL_GREEN);
            draw_text(34, 74, "ONDA", COL_BLUE, 2);
            draw_num(68, 74, (unsigned int)wave, 2, COL_YELLOW);
            draw_text_c(83, "DEFENDA OS SETORES", COL_YELLOW, 1);
        }
    }
}

static int play_game(void)
{
    int i, input, dt, step;
    unsigned int prev_ticks;
    score = 0;
    wave = 1;
    base_hits = 0;
    sectors_lost = 0;
    bases_alive = 4;
    lives = 4;
    enemies_alive = 0;
    fire_cool = 0;
    last_input = 0;
    aim_x = 64;
    aim_y = 80;
    for (i = 0; i < 4; i++)
        base_hp[i] = 3;
    for (i = 0; i < NEN; i++) en_on[i] = 0;
    for (i = 0; i < NBOLT; i++) bolt_on[i] = 0;
    for (i = 0; i < NBOOM; i++) boom_on[i] = 0;
    for (i = 0; i < NSAVE; i++) save_on[i] = 0;
    start_wave();
    mirror_score();
    init_stars();
    draw_background();
    draw_hud();
    draw_entities();
    prev_ticks = ticks;
    while (bases_alive > 0) {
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
            if (bases_alive <= 0)
                break;
        }
        draw_hud();
        draw_banner();
        draw_entities();
        sfx_tick(dt);
    }
    sound_off();
    return 0;
}

/* ---------------- titulo e fim de jogo -------------------------- */
static void draw_title(void)
{
    int b;
    draw_space();
    for (b = 0; b < 4; b++) {
        base_hp[b] = 3;
        draw_base(b);
    }
    draw_text_c(8, "STAR", COL_RED, 3);
    draw_text_c(6, "STAR", COL_YELLOW, 3);
    draw_text_c(28, "COMMAND", COL_GREEN, 2);
    draw_text_c(44, "SIGMA", COL_YELLOW, 3);
    draw_text_c(64, "COMANDO DE FROTA", COL_YELLOW, 1);
    draw_text_c(72, "DEFENDA OS 4 SETORES", COL_RED, 1);
}

static void title_screen(void)
{
    int input, prev = 0xFFFF;
    int deco_x = 20, deco_y = 92, dir = 1;
    init_stars();
    draw_title();
    draw_text_c(114, "O P Q A MIRAM A MIRA", COL_GREEN, 1);
    draw_text_c(122, "M OU ESPACO ATIRA", COL_YELLOW, 1);
    draw_text_c(130, "BASE PERTO DISPARA", COL_GREEN, 1);
    draw_text_c(138, "NAO PERCA OS SETORES!", COL_RED, 1);
    draw_text_c(147, "MARCELO COELHO SILVA", COL_GREEN, 1);
    if (hi_score > 0) {
        draw_text(34, 84, "RECORDE", COL_GREEN, 1);
        draw_num(66, 84, hi_score, 6, COL_YELLOW);
    }
    for (input = 0; input < NSAVE; input++)
        save_on[input] = 0;
    aim_x = 64; aim_y = 92; fire_cool = 0;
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
        if (deco_x > 108) dir = -1;
        if (deco_x < 20) dir = 1;
        save_under(1, deco_x - 7, deco_y - 7, 4, 13);
        save_under(0, aim_x - 7, aim_y - 5, 4, 11);
        draw_enemy_at(deco_x, deco_y, 0, 1);
        {
            rect_fast(aim_x - 6, aim_y, 4, 1, COL_YELLOW);
            rect_fast(aim_x + 3, aim_y, 4, 1, COL_YELLOW);
            rect_fast(aim_x, aim_y - 5, 1, 4, COL_YELLOW);
            rect_fast(aim_x, aim_y + 2, 1, 4, COL_YELLOW);
            plot(aim_x, aim_y, COL_RED);
        }
        if ((frame_no & 15) == 0) {
            rect_fast(8, 104, 112, 7, COL_BLUE);
            if ((frame_no >> 4) & 1)
                draw_text_c(105, "M TECLADO - FOGO JOYSTICK",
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
    draw_text_c(78, "SETORES PERDIDOS", COL_RED, 1);
    draw_text(28, 90, "PONTOS", COL_GREEN, 1);
    draw_num(58, 90, score, 6, COL_YELLOW);
    draw_text(28, 100, "ONDA", COL_GREEN, 1);
    draw_num(58, 100, (unsigned int)wave, 2, COL_YELLOW);
    draw_text(28, 110, "RECORDE", COL_GREEN, 1);
    draw_num(62, 110, hi_score, 6, COL_YELLOW);
    if (score >= hi_score && score > 0)
        draw_text_c(120, "NOVO RECORDE!", COL_RED, 1);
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
    rng_state = 0x5EED;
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
