/*
 * COSMIC REVO MC-1000 - conversao homebrew para o CCE MC-1000
 * -----------------------------------------------------------------
 * Recriacao ORIGINAL, escrita do zero em C (z88dk, alvo +mc1000),
 * inspirada apenas na descricao publica do classico espacial do
 * NEC PC-6001 (ASCII, 1982, AX-3, Mode 1): a nave orbita um
 * planeta central e atira em inimigos que orbitam no sentido
 * contrario, com gravidade simples puxando a nave para o planeta
 * quando ela freia e ameacando escapar quando acelera demais.
 * Nenhuma ROM, codigo, arte ou som do original foi copiado;
 * desenhos, regras, sons e textos sao originais, feitos para o
 * hardware do MC-1000. Sequencia 08 do conjunto "Jogos PC 6001 -
 * MC 1000".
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
 *    certo aqui: azul e o espaco (fundo), verde o planeta e o
 *    HUD, amarelo a nave, os tiros e os continentes, vermelho
 *    os inimigos e os avisos. O CSS=1 (buff/ciano/magenta/
 *    laranja) daria fundo magenta ou buff e tiraria o azul do
 *    espaco e o verde do planeta; o RG6 (256x192, 2 cores)
 *    tiraria a leitura por cor de nave/inimigo/planeta/tiro,
 *    entao nao houve duvida real: CG6 direto, sem segunda imagem.
 *  - Desenho incremental com save-under: fundo (espaco, estrelas,
 *    planeta e aneis de orbita) desenhado uma vez; a cada quadro
 *    so as entidades sao apagadas (bytes sob cada sprite
 *    restaurados, ordem inversa) e redesenhadas (salvando o
 *    fundo de todas antes de desenhar qualquer uma).
 *  - AY-3-8910 direto, reg7 reescrito a cada varredura da matriz.
 *  - Joystick 1 em paralelo a linha Y1 (sobe=I, desce=Q,
 *    esquerda=Y, direita=1, fogo=9). Quem comeca escolhe o modo:
 *    fogo = joystick (Q desce); M/espaco = teclado (Q afasta,
 *    A aproxima, O freia, P acelera, M/espaco atira).
 *  - IRQ propria de 368 Hz so contando ticks; movimento
 *    compensado por dt (passos por quadro).
 *
 * Controles: P/direita acelera (a orbita sobe); O/esquerda freia
 * (a gravidade puxa para o planeta); Q/cima empuxo para fora;
 * A/baixo empuxo para dentro; fogo atira radialmente para fora.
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
int ship_x, ship_y;             /* centro da nave */
int ship_angle;                 /* 0..255, sentido horario na tela */
int ship_radius;                /* raio orbital em pixels */
int ship_r_fp;                  /* raio orbital x16 */
int ship_angvel;                /* velocidade angular (unid./quadro) */
unsigned int score;
int lives;
int wave;
int kills_count;
int deaths_count;
int shots_fired;
int enemies_alive;
int enemies_spawned;
int wave_quota;
int invuln;
int en_on[6], en_x[6], en_y[6], en_angle[6], en_radius[6];
int en_ang_fp[6], en_rbase[6], en_hp[6];

static unsigned int hi_score;
static int frame_no;
static int ship_ang_fp;         /* angulo x16: 0..4095 */
static int ship_vrad;           /* velocidade radial x16/quadro */
static int fire_cool;
static int death_timer;
static int banner_timer;
static int spawn_timer;
static int e_fire_cool;
static int next_extra;
static int last_input;
static int warn_state;
static unsigned int rng_state;
static int en_vel[6], en_phase[6];
static int bul_on[4], bul_ang[4], bul_r[4], bul_x[4], bul_y[4];
static int ebul_on[3], ebul_ang[3], ebul_r[3], ebul_x[3], ebul_y[3];
static int star_x[36], star_y[36];
static int hud_score, hud_lives, hud_wave, hud_vel, hud_left;

#define CX 64
#define CY 108
#define NEN 6
#define NBUL 4
#define NEBUL 3
#define R_MIN 19                /* abaixo: cai no planeta */
#define R_MAX 62                /* acima: escapa da orbita */

/* seno x64, angulo 0..255 (tabela gerada, valores arredondados) */
static const signed char sin_tab[256] = {
    0,2,3,5,6,8,9,11,12,14,16,17,19,20,22,23,
    24,26,27,29,30,32,33,34,36,37,38,39,41,42,43,44,
    45,46,47,48,49,50,51,52,53,54,55,56,56,57,58,59,
    59,60,60,61,61,62,62,62,63,63,63,64,64,64,64,64,
    64,64,64,64,64,64,63,63,63,62,62,62,61,61,60,60,
    59,59,58,57,56,56,55,54,53,52,51,50,49,48,47,46,
    45,44,43,42,41,39,38,37,36,34,33,32,30,29,27,26,
    24,23,22,20,19,17,16,14,12,11,9,8,6,5,3,2,
    0,-2,-3,-5,-6,-8,-9,-11,-12,-14,-16,-17,-19,-20,-22,-23,
    -24,-26,-27,-29,-30,-32,-33,-34,-36,-37,-38,-39,-41,-42,-43,-44,
    -45,-46,-47,-48,-49,-50,-51,-52,-53,-54,-55,-56,-56,-57,-58,-59,
    -59,-60,-60,-61,-61,-62,-62,-62,-63,-63,-63,-64,-64,-64,-64,-64,
    -64,-64,-64,-64,-64,-64,-63,-63,-63,-62,-62,-62,-61,-61,-60,-60,
    -59,-59,-58,-57,-56,-56,-55,-54,-53,-52,-51,-50,-49,-48,-47,-46,
    -45,-44,-43,-42,-41,-39,-38,-37,-36,-34,-33,-32,-30,-29,-27,-26,
    -24,-23,-22,-20,-19,-17,-16,-14,-12,-11,-9,-8,-6,-5,-3,-2
};

static int sin_a(int a) { return sin_tab[a & 255]; }
static int cos_a(int a) { return sin_tab[(a + 64) & 255]; }

static void polar(int ang, int r, int *x, int *y)
{
    *x = CX + ((cos_a(ang) * r) >> 6);
    *y = CY + ((sin_a(ang) * r) >> 6);
}

/* save-under: 0 nave/explosao, 1-6 inimigos, 7-10 tiros,
 * 11-13 tiros inimigos. Salva TODOS antes de desenhar qualquer
 * um (fundo limpo: espaco, aneis de orbita e planeta) e restaura
 * na ordem inversa ao apagar. */
#define NSAVE 14
static unsigned char buf_ship[80], buf_en[264], buf_bul[40],
                     buf_ebul[30];
static unsigned char *save_buf[NSAVE] = {
    buf_ship,
    buf_en, buf_en + 44, buf_en + 88, buf_en + 132,
    buf_en + 176, buf_en + 220,
    buf_bul, buf_bul + 10, buf_bul + 20, buf_bul + 30,
    buf_ebul, buf_ebul + 10, buf_ebul + 20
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
    if ((int)score >= next_extra) {
        next_extra += 10000;
        if (lives < 9)
            lives++;
        sfx_start(7);
    }
    mirror_score();
}

static int ang_diff(int a, int b)
{
    int d = (a - b) & 255;
    if (d > 127)
        d -= 256;
    return d;
}

static int dist2(int x1, int y1, int x2, int y2)
{
    int dx = x1 - x2, dy = y1 - y2;
    return dx * dx + dy * dy;
}

/* ---------------- fundo: espaco, planeta e aneis ----------------- */
static void init_stars(void)
{
    int i, x, y, guard;
    for (i = 0; i < 36; i++) {
        guard = 0;
        do {
            x = (int)rnd() & 127;
            y = 20 + ((int)rnd() % 168);
            guard++;
        } while (dist2(x, y, CX, CY) < 500 && guard < 20);
        star_x[i] = x;
        star_y[i] = y;
    }
}

static void draw_planet(void)
{
    static const unsigned char halfw[15] = {
        14, 14, 14, 13, 13, 12, 12, 11, 11, 10, 9, 8, 7, 5, 2
    };
    int dy, a, x, y;
    for (dy = -14; dy <= 14; dy++) {
        int hw = halfw[dy < 0 ? -dy : dy];
        rect_fast(CX - hw, CY + dy, hw * 2 + 1, 1, COL_GREEN);
    }
    /* continentes e calota, desenho original */
    rect_fast(CX - 9, CY - 8, 7, 4, COL_YELLOW);
    rect_fast(CX - 6, CY - 4, 5, 3, COL_YELLOW);
    rect_fast(CX + 2, CY + 2, 8, 4, COL_YELLOW);
    rect_fast(CX + 5, CY + 6, 4, 3, COL_YELLOW);
    rect_fast(CX - 3, CY - 13, 7, 2, COL_YELLOW);
    rect_fast(CX + 8, CY - 6, 3, 3, COL_RED);
    /* atmosfera: anel pontilhado */
    for (a = 0; a < 256; a += 8) {
        polar(a, 16, &x, &y);
        plot(x, y, COL_YELLOW);
    }
    /* aneis-guia das orbitas */
    for (a = 0; a < 256; a += 12) {
        polar(a, 28, &x, &y);
        plot(x, y, COL_GREEN);
        polar(a + 6, 40, &x, &y);
        plot(x, y, COL_GREEN);
        polar(a, 52, &x, &y);
        plot(x, y, COL_GREEN);
    }
}

static void draw_space(void)
{
    int i;
    rect_fast(0, 0, 128, 192, COL_BLUE);
    for (i = 0; i < 36; i++)
        plot(star_x[i], star_y[i],
             (i & 3) == 0 ? COL_YELLOW : COL_GREEN);
    draw_planet();
}

static void draw_background(void)
{
    draw_space();
    rect_fast(0, 0, 128, 16, COL_GREEN);
    rect_fast(0, 16, 128, 2, COL_YELLOW);
    draw_text(2, 2, "PONTOS", COL_BLUE, 1);
    draw_text(72, 2, "ONDA", COL_BLUE, 1);
    draw_text(2, 9, "VEL", COL_BLUE, 1);
    draw_text(72, 9, "ALVOS", COL_BLUE, 1);
    hud_score = -1; hud_lives = -1; hud_wave = -1;
    hud_vel = -1; hud_left = -1;
    warn_state = -1;
}

static void draw_hud(void)
{
    int i, w, left;
    unsigned char c;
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
    if (hud_lives != lives) {
        hud_lives = lives;
        rect_fast(106, 1, 21, 7, COL_GREEN);
        for (i = 0; i < lives && i < 5; i++)
            rect_fast(106 + i * 4, 3, 3, 3, COL_RED);
    }
    if (hud_vel != ship_angvel) {
        hud_vel = ship_angvel;
        rect_fast(16, 9, 44, 5, COL_BLUE);
        w = ship_angvel - 10;           /* 12..44 -> 2..34 px */
        if (w < 0) w = 0;
        if (w > 34) w = 34;
        c = COL_GREEN;
        if (ship_angvel < 18) c = COL_RED;
        else if (ship_angvel > 38) c = COL_YELLOW;
        if (w > 0)
            rect_fast(17, 10, w, 3, c);
        plot(17 + 16, 9, COL_YELLOW);   /* marca da orbita estavel */
    }
    left = wave_quota - kills_count;
    if (left < 0) left = 0;
    if (hud_left != left) {
        hud_left = left;
        rect_fast(96, 9, 14, 5, COL_GREEN);
        draw_num(96, 9, (unsigned int)left, 2, COL_YELLOW);
    }
    /* aviso de gravidade / escape no rodape */
    {
        int ws = 0;
        if (ship_radius < 26) ws = 1;
        else if (ship_radius > 56) ws = 2;
        if (ws != warn_state) {
            warn_state = ws;
            rect_fast(24, 182, 80, 7, COL_BLUE);
            if (ws == 1)
                draw_text_c(183, "GRAVIDADE!", COL_RED, 1);
            else if (ws == 2)
                draw_text_c(183, "ESCAPANDO!", COL_RED, 1);
        }
    }
}

/* ---------------- entidades: desenhar ---------------------------- */
static void draw_ship_at(int x, int y, int ang, int thrust)
{
    int tx = -sin_a(ang), ty = cos_a(ang);   /* tangente (proa) */
    int rx = cos_a(ang), ry = sin_a(ang);    /* radial (asas) */
    int i;
    /* asas verdes no eixo radial */
    for (i = -4; i <= 4; i += 2)
        rect_fast(x + ((rx * i) >> 6) - 1, y + ((ry * i) >> 6) - 1,
                  2, 2, COL_GREEN);
    /* fuselagem amarela */
    rect_fast(x - 2, y - 2, 5, 5, COL_YELLOW);
    rect_fast(x - 1, y - 1, 2, 2, COL_BLUE);
    /* proa vermelha na direcao do voo */
    rect_fast(x + ((tx * 5) >> 6) - 1, y + ((ty * 5) >> 6) - 1,
              3, 3, COL_RED);
    if (thrust)
        rect_fast(x - ((tx * 5) >> 6) - 1, y - ((ty * 5) >> 6) - 1,
                  3, 3, (frame_no & 2) ? COL_RED : COL_YELLOW);
}

static void draw_enemy_at(int x, int y, int hp)
{
    /* losango vermelho original, nucleo amarelo (verde se blindado) */
    rect_fast(x - 1, y - 4, 3, 2, COL_RED);
    rect_fast(x - 3, y - 2, 7, 2, COL_RED);
    rect_fast(x - 4, y, 9, 1, COL_RED);
    rect_fast(x - 3, y + 1, 7, 2, COL_RED);
    rect_fast(x - 1, y + 3, 3, 2, COL_RED);
    rect_fast(x - 1, y - 1, 3, 3, hp > 1 ? COL_GREEN : COL_YELLOW);
}

static void draw_entities(void)
{
    int i, blink;
    /* salva o fundo de todos antes de desenhar qualquer um */
    for (i = 0; i < NEN; i++)
        if (en_on[i])
            save_under(1 + i, en_x[i] - 5, en_y[i] - 5, 4, 11);
    for (i = 0; i < NBUL; i++)
        if (bul_on[i])
            save_under(7 + i, bul_x[i] - 2, bul_y[i] - 2, 2, 5);
    for (i = 0; i < NEBUL; i++)
        if (ebul_on[i])
            save_under(11 + i, ebul_x[i] - 2, ebul_y[i] - 2, 2, 5);
    save_under(0, ship_x - 8, ship_y - 8, 5, 16);

    for (i = 0; i < NEN; i++)
        if (en_on[i])
            draw_enemy_at(en_x[i], en_y[i], en_hp[i]);
    for (i = 0; i < NBUL; i++)
        if (bul_on[i]) {
            int dx = cos_a(bul_ang[i]) >> 5;
            int dy = sin_a(bul_ang[i]) >> 5;
            plot(bul_x[i], bul_y[i], COL_YELLOW);
            plot(bul_x[i] - dx, bul_y[i] - dy, COL_YELLOW);
            rect_fast(bul_x[i] - 1, bul_y[i] - 1, 2, 2, COL_YELLOW);
        }
    for (i = 0; i < NEBUL; i++)
        if (ebul_on[i])
            rect_fast(ebul_x[i] - 1, ebul_y[i] - 1, 3, 3, COL_RED);
    blink = 0;
    if (invuln > 0 && ((frame_no >> 2) & 1))
        blink = 1;
    if (death_timer == 0 && !blink)
        draw_ship_at(ship_x, ship_y, ship_angle,
                     (last_input & (MOVE_UP | MOVE_DOWN |
                                    MOVE_RIGHT)) != 0);
    if (death_timer > 0) {
        int r = (36 - death_timer) / 3;
        if (r > 7) r = 7;
        rect_fast(ship_x - r, ship_y, r * 2, 2, COL_RED);
        rect_fast(ship_x, ship_y - r, 2, r * 2, COL_YELLOW);
        rect_fast(ship_x - r, ship_y - r, 3, 3, COL_YELLOW);
        rect_fast(ship_x + r - 2, ship_y + r - 2, 3, 3, COL_RED);
    }
}

/* ---------------- mundo ------------------------------------------ */
static void spawn_enemy(void)
{
    static const int bands[4] = { 26, 34, 42, 50 };
    int i, cap;
    cap = 3 + wave;
    if (cap > NEN) cap = NEN;
    if (enemies_alive >= cap)
        return;
    if (enemies_spawned >= wave_quota)
        return;
    for (i = 0; i < NEN; i++) {
        if (en_on[i])
            continue;
        en_on[i] = 1;
        en_ang_fp[i] = ((ship_angle + 110 + ((int)rnd() % 60))
                        & 255) << 4;
        en_rbase[i] = bands[rnd() & 3] + ((int)rnd() % 5) - 2;
        en_vel[i] = -(15 + wave * 2 + ((int)rnd() % 8));
        if (en_vel[i] < -38) en_vel[i] = -38;
        en_phase[i] = (int)rnd();
        en_hp[i] = 1;
        if (wave >= 3 && (rnd() & 3) == 0)
            en_hp[i] = 2;
        enemies_spawned++;
        enemies_alive++;
        en_angle[i] = en_ang_fp[i] >> 4;
        en_radius[i] = en_rbase[i];
        polar(en_angle[i], en_radius[i], &en_x[i], &en_y[i]);
        return;
    }
}

static void start_wave(void)
{
    wave_quota = 6 + wave * 2;
    enemies_spawned = 0;
    kills_count = 0;
    spawn_timer = 30;
    banner_timer = 70;
}

static void kill_ship(void)
{
    if (death_timer > 0)
        return;
    deaths_count++;
    death_timer = 36;
    sfx_start(4);
}

static void respawn(void)
{
    int i;
    ship_r_fp = 40 * 16;
    ship_radius = 40;
    ship_vrad = 0;
    ship_angvel = 26;
    invuln = 100;
    for (i = 0; i < NEBUL; i++)
        ebul_on[i] = 0;
    for (i = 0; i < NEN; i++)
        if (en_on[i] && ang_diff(en_angle[i], ship_angle) < 40 &&
            ang_diff(en_angle[i], ship_angle) > -40) {
            en_on[i] = 0;
            enemies_alive--;
            enemies_spawned--;  /* volta para a fila da onda */
        }
    polar(ship_angle, ship_radius, &ship_x, &ship_y);
}

static void update_world(int input)
{
    int i, j, accel, req;

    if (death_timer > 0) {
        death_timer--;
        if (death_timer == 0) {
            lives--;
            if (lives > 0)
                respawn();
        }
    } else {
        /* --- pilotagem orbital ---
         * P/direita: queima prograda, acelera e a orbita sobe.
         * O/esquerda: queima retrograda, freia e a gravidade
         * puxa a nave para baixo. Q/cima e A/baixo: empuxo
         * radial para fora / para dentro. */
        if ((frame_no & 1) == 0) {
            if (input & MOVE_RIGHT) {
                ship_angvel++;
                if (ship_angvel > 44) ship_angvel = 44;
            }
            if (input & MOVE_LEFT) {
                ship_angvel--;
                if (ship_angvel < 12) ship_angvel = 12;
            }
        }
        /* gravidade simples: a orbita de equilibrio cresce com a
         * velocidade angular; fora dela, a aceleracao radial
         * puxa de volta (para dentro se lento, para fora se
         * rapido), com amortecimento. */
        req = (14 + ship_angvel) * 16;
        accel = ((req - ship_r_fp) >> 6) - (ship_vrad >> 3);
        if (input & MOVE_UP) accel += 2;
        if (input & MOVE_DOWN) accel -= 2;
        ship_vrad += accel;
        if (ship_vrad > 28) ship_vrad = 28;
        if (ship_vrad < -28) ship_vrad = -28;
        ship_r_fp += ship_vrad;
        ship_radius = ship_r_fp >> 4;
        ship_ang_fp = (ship_ang_fp + ship_angvel) & 4095;
        ship_angle = ship_ang_fp >> 4;
        polar(ship_angle, ship_radius, &ship_x, &ship_y);
        if (ship_radius <= R_MIN || ship_radius >= R_MAX)
            kill_ship();
        if (fire_cool > 0) fire_cool--;
        if ((input & MOVE_FIRE) && fire_cool == 0 &&
            death_timer == 0) {
            for (i = 0; i < NBUL; i++)
                if (!bul_on[i]) {
                    bul_on[i] = 1;
                    bul_ang[i] = ship_angle;
                    bul_r[i] = ship_radius + 6;
                    polar(bul_ang[i], bul_r[i],
                          &bul_x[i], &bul_y[i]);
                    shots_fired++;
                    fire_cool = 8;
                    sfx_start(1);
                    break;
                }
        }
    }
    if (invuln > 0) invuln--;

    /* nascimento de inimigos da onda */
    spawn_timer--;
    if (spawn_timer <= 0) {
        spawn_timer = 45;
        spawn_enemy();
    }
    /* inimigos orbitam no sentido contrario, com leve ondulacao
     * radial; a partir da onda 2 atiram para dentro quando estao
     * alinhados por fora da nave */
    if (e_fire_cool > 0) e_fire_cool--;
    for (i = 0; i < NEN; i++) {
        if (!en_on[i])
            continue;
        en_ang_fp[i] = (en_ang_fp[i] + en_vel[i]) & 4095;
        en_angle[i] = en_ang_fp[i] >> 4;
        if ((frame_no & 1) == 0)
            en_phase[i] = (en_phase[i] + 1) & 255;
        en_radius[i] = en_rbase[i] + (sin_a(en_phase[i]) >> 4);
        polar(en_angle[i], en_radius[i], &en_x[i], &en_y[i]);
        if (wave >= 2 && e_fire_cool == 0 && death_timer == 0 &&
            en_radius[i] > ship_radius + 8 &&
            ang_diff(en_angle[i], ship_angle) < 14 &&
            ang_diff(en_angle[i], ship_angle) > -14) {
            for (j = 0; j < NEBUL; j++)
                if (!ebul_on[j]) {
                    ebul_on[j] = 1;
                    ebul_ang[j] = en_angle[i];
                    ebul_r[j] = en_radius[i] - 6;
                    polar(ebul_ang[j], ebul_r[j],
                          &ebul_x[j], &ebul_y[j]);
                    e_fire_cool = 70;
                    sfx_start(5);
                    break;
                }
        }
    }
    /* tiros da nave: radiais, para fora */
    for (i = 0; i < NBUL; i++) {
        if (!bul_on[i])
            continue;
        bul_r[i] += 3;
        if (bul_r[i] > 64) {
            bul_on[i] = 0;
            continue;
        }
        polar(bul_ang[i], bul_r[i], &bul_x[i], &bul_y[i]);
    }
    /* tiros inimigos: radiais, para dentro */
    for (i = 0; i < NEBUL; i++) {
        if (!ebul_on[i])
            continue;
        ebul_r[i] -= 3;
        if (ebul_r[i] < 17) {
            ebul_on[i] = 0;
            continue;
        }
        polar(ebul_ang[i], ebul_r[i], &ebul_x[i], &ebul_y[i]);
    }
    /* tiro x inimigo */
    for (i = 0; i < NBUL; i++) {
        if (!bul_on[i])
            continue;
        for (j = 0; j < NEN; j++) {
            if (!en_on[j])
                continue;
            if (dist2(bul_x[i], bul_y[i], en_x[j], en_y[j]) < 49) {
                bul_on[i] = 0;
                en_hp[j]--;
                if (en_hp[j] <= 0) {
                    en_on[j] = 0;
                    enemies_alive--;
                    kills_count++;
                    add_score(150);
                    sfx_start(6);
                } else {
                    add_score(50);
                    sfx_start(5);
                }
                break;
            }
        }
    }
    /* fim da onda */
    if (enemies_spawned >= wave_quota && enemies_alive == 0 &&
        death_timer == 0) {
        add_score(500);
        wave++;
        start_wave();
        if (invuln < 60) invuln = 60;
        sfx_start(7);
    }
    if (death_timer > 0)
        return;
    /* nave x inimigos e tiros inimigos */
    if (invuln == 0) {
        for (i = 0; i < NEN; i++) {
            if (!en_on[i])
                continue;
            if (dist2(ship_x, ship_y, en_x[i], en_y[i]) < 64) {
                en_on[i] = 0;
                enemies_alive--;
                enemies_spawned--;
                kill_ship();
                return;
            }
        }
        for (i = 0; i < NEBUL; i++) {
            if (!ebul_on[i])
                continue;
            if (dist2(ship_x, ship_y, ebul_x[i], ebul_y[i]) < 36) {
                ebul_on[i] = 0;
                kill_ship();
                return;
            }
        }
    }
}

static unsigned char banner_buf[360];   /* 20 bytes x 18 linhas */

static void draw_banner(void)
{
    int r;
    if (banner_timer > 0) {
        banner_timer--;
        if (banner_timer == 0) {
            /* restaura o fundo sob o banner (planeta/aneis) */
            unsigned char *dst = (unsigned char *)(0x8000 + 84 * 32 + 6);
            const unsigned char *src = banner_buf;
            for (r = 0; r < 18; r++, dst += 32, src += 20)
                memcpy(dst, src, 20);
        } else if (banner_timer == 69) {
            const unsigned char *src =
                (const unsigned char *)(0x8000 + 84 * 32 + 6);
            unsigned char *dst = banner_buf;
            for (r = 0; r < 18; r++, src += 32, dst += 20)
                memcpy(dst, src, 20);
            rect_fast(24, 84, 80, 18, COL_GREEN);
            draw_text(34, 88, "ONDA", COL_BLUE, 2);
            draw_num(68, 88, (unsigned int)wave, 2, COL_YELLOW);
            draw_text_c(97, "SENTIDO CONTRARIO", COL_YELLOW, 1);
        }
    }
}

static int play_game(void)
{
    int i, input, dt, step;
    unsigned int prev_ticks;
    score = 0;
    lives = 3;
    wave = 1;
    next_extra = 10000;
    deaths_count = 0;
    shots_fired = 0;
    enemies_alive = 0;
    death_timer = 0;
    invuln = 60;
    fire_cool = 0;
    e_fire_cool = 0;
    last_input = 0;
    ship_ang_fp = 192 << 4;     /* comeca embaixo, subindo pela direita */
    ship_angle = 192;
    ship_r_fp = 40 * 16;
    ship_radius = 40;
    ship_vrad = 0;
    ship_angvel = 26;
    polar(ship_angle, ship_radius, &ship_x, &ship_y);
    for (i = 0; i < NEN; i++) en_on[i] = 0;
    for (i = 0; i < NBUL; i++) bul_on[i] = 0;
    for (i = 0; i < NEBUL; i++) ebul_on[i] = 0;
    for (i = 0; i < NSAVE; i++) save_on[i] = 0;
    start_wave();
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
            if (lives <= 0)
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
    draw_space();
    draw_text_c(10, "COSMIC", COL_RED, 3);
    draw_text_c(8, "COSMIC", COL_YELLOW, 3);
    draw_text_c(32, "REVO", COL_GREEN, 3);
    draw_text_c(52, "ORBITA AO REDOR DO PLANETA", COL_YELLOW, 1);
    draw_text_c(60, "INIMIGOS NO SENTIDO CONTRARIO", COL_RED, 1);
}

static void title_screen(void)
{
    int input, prev = 0xFFFF;
    int deco_ang = 200, x, y;
    init_stars();
    draw_title();
    draw_text_c(150, "P ACELERA SOBE  O FREIA CAI", COL_GREEN, 1);
    draw_text_c(158, "Q AFASTA  A APROXIMA", COL_GREEN, 1);
    draw_text_c(166, "M OU ESPACO ATIRA P FORA", COL_YELLOW, 1);
    draw_text_c(174, "NAO CAIA NEM ESCAPE!", COL_RED, 1);
    draw_text_c(184, "MARCELO COELHO SILVA", COL_GREEN, 1);
    if (hi_score > 0) {
        draw_text(34, 74, "RECORDE", COL_GREEN, 1);
        draw_num(66, 74, hi_score, 6, COL_YELLOW);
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
        deco_ang = (deco_ang + 2) & 255;
        polar(deco_ang, 40, &x, &y);
        save_under(0, x - 8, y - 8, 5, 16);
        polar((256 - deco_ang) & 255, 40, &x, &y);
        save_under(1, x - 5, y - 5, 4, 11);
        polar(deco_ang, 40, &x, &y);
        draw_ship_at(x, y, deco_ang, 0);
        polar((256 - deco_ang) & 255, 40, &x, &y);
        draw_enemy_at(x, y, 1);
        if ((frame_no & 15) == 0) {
            rect_fast(8, 138, 112, 7, COL_BLUE);
            if ((frame_no >> 4) & 1)
                draw_text_c(139, "M TECLADO - FOGO JOYSTICK",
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
    draw_text(28, 96, "ONDA", COL_GREEN, 1);
    draw_num(58, 96, (unsigned int)wave, 2, COL_YELLOW);
    draw_text(28, 106, "RECORDE", COL_GREEN, 1);
    draw_num(62, 106, hi_score, 6, COL_YELLOW);
    if (score >= hi_score && score > 0)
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
