/*
 * ISLAND ESCAPE MC-1000 - conversao para o CCE MC-1000
 * -----------------------------------------------------
 * Implementacao ORIGINAL, escrita do zero em C (z88dk, alvo
 * +mc1000), a partir apenas das regras publicas conhecidas do
 * jogo de fuga da ilha misteriosa (ONION software, PC-6001
 * RAM16K Page1, 1982): esquerda/direita move o fugitivo,
 * cima/baixo muda a velocidade da corrida e avancar a
 * distancia da fase a fecha, desviando de obstaculos e
 * inimigos pelo caminho. Nenhuma ROM, codigo, arte ou som do
 * original foi copiado ou consultado; desenhos, fases e sons
 * sao originais, feitos para o hardware do MC-1000.
 * Preparado pelo Dr. Marcelo Coelho Silva, advogado OAB-ES 28266.
 * Sequencia 04 do conjunto "Jogos PC 6001 - MC 1000".
 *
 * Motor no padrao provado dos portes anteriores (Freeway,
 * H.E.R.O., Pitfall! MC-1000):
 *  - Modo de jogo do MC-1000: fita principal -subtype=gaming
 *    (TLOAD, origem 0x0100, entrada 0x0200), pagina de variaveis
 *    0x0100-0x01FF reinicializada na partida, placar espelhado
 *    em MC_SCOREA/MC_SCOREB e IRQ da ROM NAO encadeada.
 *  - MC6847 em CG6: 128x192, 4 cores, VRAM em 0x8000, porta
 *    0x80 = 0x98 (CSS=0: verde/amarelo/azul/vermelho). CSS=0 e
 *    o certo para a ilha: azul do mar dos dois lados da praia,
 *    amarelo da areia do caminho e do fugitivo, verde da mata
 *    nas margens e das cobras, vermelho dos caranguejos, dos
 *    troncos e dos perigos. O CSS=1 (buff/ciano/magenta/
 *    laranja) tiraria o verde da mata e o azul do mar, as duas
 *    cores que definem a cena.
 *  - Desenho incremental: o cenario (mar, areia, mata) e
 *    desenhado uma vez por fase; a cada quadro so as entidades
 *    que se movem (fugitivo, obstaculos, inimigos, fruta e as
 *    marcas de rolagem das margens) sao apagadas com save-under
 *    (bytes da VRAM sob o sprite guardados antes de desenhar e
 *    restaurados ao apagar) e redesenhadas. Nada de apagar a
 *    tela toda a cada quadro.
 *  - AY-3-8910 direto, reg7 reescrito a cada varredura da
 *    matriz; joystick 1 em paralelo a linha Y1 (sobe=I,
 *    desce=Q, esquerda=Y, direita=1, fogo=9). Quem comeca
 *    escolhe o modo: fogo = joystick; M/espaco = teclado
 *    (O/P lados, Q acelera, A freia). Sem isso Q geraria
 *    sobe+desce e cancelaria.
 *  - IRQ propria de 368 Hz so contando ticks; movimento
 *    compensado por dt (passos por quadro).
 *
 * O jogo: o fugitivo corre sozinho praia acima rumo ao barco.
 * Esquerda/direita desvia; cima acelera (velocidade 1 a 4,
 * mais pontos por metro, menos tempo para desviar) e baixo
 * freia. Completar a distancia da fase avanca para a proxima
 * (5 fases ate o barco; depois, vitoria). Pedras e troncos
 * sao fixos no caminho; caranguejos andam de lado, cobras
 * serpenteiam e cocos rolam mais rapido que o cenario. Frutas
 * valem 100 pontos. Bater perde uma vida (3 no total).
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

#define HUD_H       16
#define PLAYER_Y    158
#define PLAYER_W    12
#define PLAYER_H    16
#define PATH_X0     24
#define PATH_X1     104         /* margem direita exclusiva */
#define MAXOBS      7
#define NSTAGE      5

/* tipos de obstaculo/inimigo */
#define OB_ROCK   0
#define OB_CRAB   1
#define OB_SNAKE  2
#define OB_COCONUT 3
#define OB_TRUNK  4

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
    {'J', {3,1,1,5,2}}, {'L', {4,4,4,4,7}}, {'M', {5,7,7,5,5}},
    {'N', {5,7,7,7,5}}, {'O', {2,5,5,5,2}}, {'P', {6,5,6,4,4}},
    {'Q', {2,5,5,6,3}}, {'R', {6,5,6,5,5}}, {'S', {3,4,2,1,6}},
    {'T', {7,2,2,2,2}}, {'U', {5,5,5,5,7}}, {'V', {5,5,5,5,2}},
    {'X', {5,5,2,5,5}}, {'Y', {5,5,2,2,2}},
    {'-', {0,0,7,0,0}}, {'!', {2,2,2,0,2}}, {':', {0,2,0,2,0}},
    {'/', {1,1,2,4,4}},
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

static void draw_text_c(int y, const char *s, unsigned char c,
                        int scale)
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

/* ---------------- entrada: matriz direta pelo AY ----------------
 * Y1 (0xFD): A=01 I/joy-sobe=02 Q/joy-desce=04 Y/joy-esq=08
 *            1/joy-dir=10 9/fogo=20
 * Y0 (0xFE): P=04   Y5 (0xDF): M=02   Y7 (0x7F): O=02
 * Y4 (0xEF): espaco=08 */
#define AY_MIXER 0x5C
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
 * Canal A: efeitos. Ruido no canal C: batida/queda.
 * Mixer 0x5C: IOA saida (bit6=1), IOB entrada (bit7=0), tom A
 * ligado, tons B/C desligados, ruido so no C. A varredura da
 * matriz reescreve este mesmo valor no reg7. */

static int sfx_frames;
static int sfx_kind; /*1 acelera 2 fruta 3 batida 4 fase 5 vitoria
                        6 freia 7 passo*/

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
    else if (kind == 2) sfx_frames = 24;
    else if (kind == 3) sfx_frames = 34;
    else if (kind == 4) sfx_frames = 48;
    else if (kind == 5) sfx_frames = 72;
    else if (kind == 6) sfx_frames = 10;
    else sfx_frames = 5;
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
        ay_tone(0, 320 - (10 - sfx_frames) * 24, 10);  /* acelera */
    } else if (sfx_kind == 2) {
        ay_tone(0, 170 - ((24 - sfx_frames) / 8) * 30, 11);
    } else if (sfx_kind == 3) {
        ay_noise(10, 13);                              /* batida */
        ay_tone(0, 120 + (34 - sfx_frames) * 10, 11);
    } else if (sfx_kind == 4) {
        ay_tone(0, 255 - ((48 - sfx_frames) / 12) * 36, 11);
    } else if (sfx_kind == 5) {
        ay_tone(0, 255 - ((72 - sfx_frames) / 12) * 30, 11);
    } else if (sfx_kind == 6) {
        ay_tone(0, 120 + (10 - sfx_frames) * 24, 10);  /* freia */
    } else {
        ay_noise(24, 5);                               /* passo */
    }
}

/* ---------------- estado exposto (smoke test le pelo .map) ------- */
int player_x, player_y;
unsigned int score;
int lives;
int stage;
int speed_level;
int distance;
int goal_distance;
int hits_count;
int pickups_count;
int obstacles_active;
int stages_cleared;

static unsigned int hi_score;
static int frame_no;
static int invuln;
static int run_anim;
static unsigned int rng_state;

struct obstacle {
    int x, y, base_x, vx, type, active, phase;
};
static struct obstacle obs[MAXOBS];
static int fruit_x, fruit_y, fruit_active;
static int last_spawn_dist;
static int last_fruit_dist;
static int marker_y[6];

/* save-under: bytes da VRAM sob cada entidade, restaurados ao
 * apagar (desenho incremental, sem repintar o fundo).
 * Slots: 0 fugitivo, 1..7 obstaculos, 8 fruta, 9..14 marcas. */
#define NSAVE 15
static unsigned char save_buf[NSAVE][72];
static unsigned char save_bx[NSAVE], save_y[NSAVE], save_h[NSAVE],
                     save_on[NSAVE];

static void save_under(int slot, int x, int y, int h)
{
    int bx = x >> 2, r;
    unsigned char *dst = save_buf[slot];
    const unsigned char *src;
    if (bx < 0) bx = 0;
    if (bx > 28) bx = 28;
    if (y < 0) y = 0;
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
    const unsigned char *src = save_buf[slot];
    if (!save_on[slot])
        return;
    save_on[slot] = 0;
    dst = (unsigned char *)(0x8000 + save_y[slot] * 32 +
                            save_bx[slot]);
    for (r = 0; r < save_h[slot]; r++, dst += 32, src += 4)
        memcpy(dst, src, 4);
}

static void erase_entities(void)
{
    /* ordem inversa do desenho (fugitivo por ultimo ao desenhar,
     * primeiro ao apagar), senao o save-under de quem esta por
     * baixo restaura pixels de quem esta por cima e deixa rastro */
    int i;
    restore_under(0);
    for (i = MAXOBS; i >= 1; i--)
        restore_under(i);
    restore_under(8);
    for (i = NSAVE - 1; i >= 9; i--)
        restore_under(i);
}

static unsigned int rnd(void)
{
    rng_state = rng_state * 25173U + 13849U;
    return (rng_state >> 8) & 0xFF;
}

static void mirror_score(void)
{
    *(volatile unsigned char *)0x0123 =
        (unsigned char)(score / 100 > 255 ? 255 : score / 100);
    *(volatile unsigned char *)0x0124 =
        (unsigned char)(hi_score / 100 > 255 ? 255 : hi_score / 100);
}

/* ---------------- desenho das entidades (original) ---------------- */

static void draw_player(int x, int y, int anim)
{
    /* chapeu verde, cabeca amarela, camisa vermelha, pernas azuis */
    rect_fast(x + 2, y, 8, 2, COL_GREEN);
    rect_fast(x + 3, y + 2, 6, 3, COL_YELLOW);
    plot(x + 3, y + 2, COL_RED);
    plot(x + 8, y + 2, COL_RED);
    plot(x + 5, y + 3, COL_BLUE);
    plot(x + 7, y + 3, COL_BLUE);
    rect_fast(x + 3, y + 5, 6, 5, COL_BLUE);
    if (anim & 1) {
        rect_fast(x + 1, y + 5, 2, 4, COL_RED);
        rect_fast(x + 9, y + 6, 2, 4, COL_RED);
        rect_fast(x + 3, y + 10, 2, 5, COL_RED);
        rect_fast(x + 7, y + 10, 2, 3, COL_RED);
        rect_fast(x + 7, y + 13, 3, 2, COL_RED);
        rect_fast(x + 2, y + 15, 3, 1, COL_RED);
    } else {
        rect_fast(x + 1, y + 6, 2, 4, COL_RED);
        rect_fast(x + 9, y + 5, 2, 4, COL_RED);
        rect_fast(x + 3, y + 10, 2, 3, COL_RED);
        rect_fast(x + 7, y + 10, 2, 5, COL_RED);
        rect_fast(x + 2, y + 13, 3, 2, COL_RED);
        rect_fast(x + 7, y + 15, 3, 1, COL_RED);
    }
}

static int obstacle_h(int type)
{
    if (type == OB_TRUNK) return 7;
    if (type == OB_CRAB) return 8;
    if (type == OB_SNAKE) return 7;
    if (type == OB_COCONUT) return 8;
    return 9;                   /* pedra */
}

static void draw_obstacle(int x, int y, int type, int phase)
{
    int i;
    if (type == OB_ROCK) {
        rect_fast(x + 2, y, 8, 2, COL_BLUE);
        rect_fast(x, y + 2, 12, 5, COL_BLUE);
        rect_fast(x + 1, y + 7, 10, 2, COL_BLUE);
        plot(x + 3, y + 2, COL_YELLOW);
        plot(x + 4, y + 2, COL_YELLOW);
        plot(x + 8, y + 4, COL_RED);
    } else if (type == OB_TRUNK) {
        rect_fast(x, y + 1, 12, 5, COL_RED);
        rect_fast(x, y, 12, 1, COL_YELLOW);
        rect_fast(x, y + 6, 12, 1, COL_YELLOW);
        plot(x + 2, y + 3, COL_YELLOW);
        plot(x + 6, y + 3, COL_YELLOW);
        plot(x + 9, y + 3, COL_YELLOW);
    } else if (type == OB_CRAB) {
        /* caranguejo vermelho de garras levantadas */
        rect_fast(x, y, 3, 3, COL_RED);
        rect_fast(x + 9, y, 3, 3, COL_RED);
        rect_fast(x + 3, y + 2, 6, 4, COL_RED);
        plot(x + 4, y + 3, COL_YELLOW);
        plot(x + 7, y + 3, COL_YELLOW);
        for (i = 0; i < 3; i++) {
            int off = (phase + i) & 1;
            rect_fast(x + i * 2, y + 6 + off, 2, 1, COL_RED);
            rect_fast(x + 8 + i * 2 - 2, y + 7 - off, 2, 1, COL_RED);
        }
    } else if (type == OB_SNAKE) {
        /* cobra verde serpenteando, cabeca vermelha */
        for (i = 0; i < 6; i++) {
            int yy = y + ((i + phase) & 1) * 2;
            rect_fast(x + i * 2, yy + 2, 2, 3, COL_GREEN);
        }
        rect_fast(x + 9, y, 3, 3, COL_RED);
        plot(x + 11, y + 1, COL_YELLOW);
    } else {
        /* coco rolando */
        rect_fast(x + 3, y, 6, 2, COL_RED);
        rect_fast(x + 1, y + 2, 10, 4, COL_RED);
        rect_fast(x + 3, y + 6, 6, 2, COL_RED);
        plot(x + 4 + (phase & 3), y + 3, COL_YELLOW);
        plot(x + 4 + (phase & 3), y + 4, COL_YELLOW);
    }
}

static void draw_fruit(int x, int y)
{
    rect_fast(x + 5, y, 2, 2, COL_GREEN);
    rect_fast(x + 2, y + 2, 8, 2, COL_RED);
    rect_fast(x + 1, y + 4, 10, 4, COL_RED);
    rect_fast(x + 3, y + 8, 6, 2, COL_RED);
    plot(x + 3, y + 4, COL_YELLOW);
}

static void draw_entities(void)
{
    int i;
    /* marcas de rolagem: ondas no mar e tufos na mata */
    for (i = 0; i < 6; i++) {
        int slot = 9 + i;
        int mx = (i & 1) ? 114 : 4;
        if (i >= 4)
            mx = (i & 1) ? 106 : 17;
        save_under(slot, mx, marker_y[i], 3);
        if (i >= 4)
            rect_fast(mx, marker_y[i], 5, 3, COL_YELLOW);
        else
            rect_fast(mx, marker_y[i], 7, 2, COL_YELLOW);
    }
    if (fruit_active) {
        save_under(8, fruit_x, fruit_y, 10);
        draw_fruit(fruit_x, fruit_y);
    }
    for (i = 0; i < MAXOBS; i++) {
        if (obs[i].active) {
            int h = obstacle_h(obs[i].type);
            save_under(1 + i, obs[i].x, obs[i].y, h);
            draw_obstacle(obs[i].x, obs[i].y, obs[i].type,
                          obs[i].phase);
        }
    }
    if (invuln <= 0 || (frame_no & 4) == 0) {
        save_under(0, player_x, player_y, PLAYER_H);
        draw_player(player_x, player_y, run_anim);
    }
}

/* ---------------- cenario e HUD ---------------- */

static int hud_score, hud_lives, hud_stage, hud_speed, hud_prog;

static void draw_hud(int force)
{
    int i, prog;
    if (force) {
        rect_fast(0, 0, 128, HUD_H, COL_BLUE);
        draw_text(2, 1, "PTS", COL_GREEN, 1);
        draw_text(42, 1, "FASE", COL_GREEN, 1);
        draw_text(74, 1, "VIDAS", COL_GREEN, 1);
        draw_text(108, 1, "VEL", COL_GREEN, 1);
        rect_fast(19, 9, 92, 5, COL_YELLOW);
        rect_fast(20, 10, 90, 3, COL_BLUE);
        draw_text(2, 9, "META", COL_GREEN, 1);
        hud_score = hud_lives = hud_stage = hud_speed = -1;
        hud_prog = -1;
    }
    /* pontos sobem todo quadro: redesenha de 10 em 10 */
    if (hud_score < 0 || (int)score - hud_score >= 10) {
        hud_score = (int)score;
        rect_fast(16, 1, 24, 5, COL_BLUE);
        draw_num(16, 1, score, 5, COL_YELLOW);
        mirror_score();
    }
    if (stage != hud_stage) {
        hud_stage = stage;
        rect_fast(60, 1, 8, 5, COL_BLUE);
        draw_num(60, 1, (unsigned int)stage, 1, COL_YELLOW);
        draw_text(64, 1, "/", COL_YELLOW, 1);
        draw_num(68, 1, NSTAGE, 1, COL_YELLOW);
    }
    if (lives != hud_lives) {
        hud_lives = lives;
        rect_fast(94, 1, 13, 5, COL_BLUE);
        for (i = 0; i < lives && i < 3; i++)
            rect_fast(94 + i * 4, 2, 3, 3, COL_RED);
    }
    if (speed_level != hud_speed) {
        hud_speed = speed_level;
        rect_fast(120, 1, 8, 5, COL_BLUE);
        for (i = 0; i < speed_level; i++)
            rect_fast(120 + i * 2, 5 - i, 1, 1 + i, COL_YELLOW);
    }
    prog = goal_distance > 0 ? (distance >> 3) * 90 / (goal_distance >> 3) : 90;
    if (prog > 90) prog = 90;
    if (prog != hud_prog) {
        hud_prog = prog;
        rect_fast(20, 10, 90, 3, COL_BLUE);
        if (prog > 0)
            rect_fast(20, 10, prog, 3, COL_GREEN);
    }
}

static void draw_scene(void)
{
    int i, x, y;
    /* mar dos dois lados, areia no meio, mata nas margens */
    rect_fast(0, HUD_H, 128, 192 - HUD_H, COL_YELLOW);
    rect_fast(0, HUD_H, 16, 192 - HUD_H, COL_BLUE);
    rect_fast(112, HUD_H, 16, 192 - HUD_H, COL_BLUE);
    rect_fast(16, HUD_H, 8, 192 - HUD_H, COL_GREEN);
    rect_fast(104, HUD_H, 8, 192 - HUD_H, COL_GREEN);
    /* palmeiras fixas nas margens */
    for (i = 0; i < 4; i++) {
        int py = 30 + i * 44;
        rect_fast(19, py, 2, 10, COL_RED);
        rect_fast(13, py - 3, 14, 3, COL_GREEN);
        rect_fast(107, py + 20, 2, 10, COL_RED);
        rect_fast(101, py + 17, 14, 3, COL_GREEN);
    }
    /* pegadas/pedrinhas na areia */
    for (y = HUD_H + 8; y < 192; y += 16)
        for (x = 30; x < 100; x += 14)
            plot(x + ((y >> 4) & 1) * 5, y, COL_RED);
    draw_hud(1);
}

static void clear_entities_state(void)
{
    int i;
    for (i = 0; i < MAXOBS; i++)
        obs[i].active = 0;
    obstacles_active = 0;
    fruit_active = 0;
    for (i = 0; i < NSAVE; i++)
        save_on[i] = 0;
}

static void setup_stage(void)
{
    int i;
    distance = 0;
    goal_distance = 700 + stage * 150;
    last_spawn_dist = -60;
    last_fruit_dist = -40;
    speed_level = 1;
    player_x = 58;
    player_y = PLAYER_Y;
    clear_entities_state();
    for (i = 0; i < 6; i++)
        marker_y[i] = HUD_H + 6 + i * 29;
    draw_scene();
}

static int boxes_overlap(int ax, int ay, int aw, int ah,
                         int bx, int by, int bw, int bh)
{
    return ax < bx + bw && bx < ax + aw &&
           ay < by + bh && by < ay + ah;
}

static const signed char snake_off[8] = {0, 3, 5, 3, 0, -3, -5, -3};

static void spawn_obstacle(void)
{
    int i;
    for (i = 0; i < MAXOBS; i++) {
        if (!obs[i].active) {
            int types = stage >= 2 ? 5 : 4;
            obs[i].type = (int)(rnd() % (unsigned int)types);
            obs[i].base_x = 26 + (int)(rnd() % 66);
            obs[i].x = obs[i].base_x;
            obs[i].y = HUD_H + 2;
            obs[i].vx = (rnd() & 1) ? 1 : -1;
            obs[i].phase = (int)(rnd() & 7);
            obs[i].active = 1;
            obstacles_active++;
            return;
        }
    }
}

/* um passo de jogo; devolve 0 normal, 1 bateu, 2 fase completa */
static int step_game(int input, int up_edge, int down_edge)
{
    int i, spacing;
    if (input & MOVE_LEFT) player_x -= 2;
    if (input & MOVE_RIGHT) player_x += 2;
    if (player_x < PATH_X0) player_x = PATH_X0;
    if (player_x > PATH_X1 - PLAYER_W)
        player_x = PATH_X1 - PLAYER_W;
    if (up_edge && speed_level < 4) {
        speed_level++;
        sfx_start(1);
    }
    if (down_edge && speed_level > 1) {
        speed_level--;
        sfx_start(6);
    }
    distance += speed_level;
    score += (unsigned int)speed_level;
    run_anim = (distance >> 3) & 1;
    if ((distance & 31) == 0 && sfx_frames <= 0)
        sfx_start(7);

    for (i = 0; i < 6; i++) {
        marker_y[i] += speed_level;
        if (marker_y[i] > 188)
            marker_y[i] = HUD_H + 2;
    }

    spacing = 52 - stage * 3;
    if (spacing < 34) spacing = 34;
    if (distance - last_spawn_dist >= spacing &&
        distance < goal_distance - 40) {
        last_spawn_dist = distance;
        spawn_obstacle();
    }
    if (!fruit_active && distance - last_fruit_dist >= 190 &&
        distance < goal_distance - 60) {
        last_fruit_dist = distance;
        fruit_x = 28 + (int)(rnd() % 62);
        fruit_y = HUD_H + 2;
        fruit_active = 1;
    }

    for (i = 0; i < MAXOBS; i++) {
        int dy;
        if (!obs[i].active)
            continue;
        dy = speed_level;
        if (obs[i].type == OB_COCONUT)
            dy += 1;            /* coco rola ao encontro */
        obs[i].y += dy;
        obs[i].phase++;
        if (obs[i].type == OB_CRAB && (frame_no & 1) == 0) {
            obs[i].x += obs[i].vx;
            if (obs[i].x < PATH_X0) {
                obs[i].x = PATH_X0;
                obs[i].vx = 1;
            }
            if (obs[i].x > PATH_X1 - 12) {
                obs[i].x = PATH_X1 - 12;
                obs[i].vx = -1;
            }
        } else if (obs[i].type == OB_SNAKE) {
            obs[i].x = obs[i].base_x +
                       snake_off[(obs[i].phase >> 2) & 7];
        } else if (obs[i].type == OB_COCONUT &&
                   (frame_no & 3) == 0) {
            obs[i].x += obs[i].vx;
            if (obs[i].x < PATH_X0 || obs[i].x > PATH_X1 - 12)
                obs[i].vx = -obs[i].vx;
        }
        if (obs[i].y > 190) {
            obs[i].active = 0;
            obstacles_active--;
            score += 10;        /* desviou! */
            continue;
        }
        if (invuln <= 0 &&
            boxes_overlap(player_x + 2, player_y + 3, 8, 12,
                          obs[i].x + 1, obs[i].y + 1, 10,
                          obstacle_h(obs[i].type) - 2))
            return 1;
    }

    if (fruit_active) {
        fruit_y += speed_level;
        if (fruit_y > 190) {
            fruit_active = 0;
        } else if (boxes_overlap(player_x, player_y, PLAYER_W,
                                 PLAYER_H, fruit_x, fruit_y,
                                 12, 10)) {
            fruit_active = 0;
            pickups_count++;
            score += 100;
            sfx_start(2);
        }
    }

    if (distance >= goal_distance)
        return 2;
    return 0;
}

static void banner(const char *line1, const char *line2, int frames)
{
    int i;
    rect_fast(14, 70, 100, 44, COL_GREEN);
    rect_fast(16, 72, 96, 40, COL_BLUE);
    draw_text_c(80, line1, COL_YELLOW, 2);
    draw_text_c(98, line2, COL_GREEN, 1);
    for (i = 0; i < frames; i++) {
        sfx_tick(1);
        frame_wait();
        frame_no++;
    }
}

/* joga uma partida; devolve 1 = escapou (5 fases), 0 = fim */
static int play_game(void)
{
    int prev_input = 0xFFFF;
    unsigned int last_ticks = ticks;

    score = 0;
    lives = 3;
    stage = 1;
    hits_count = 0;
    pickups_count = 0;
    stages_cleared = 0;
    invuln = 0;
    rng_state = (unsigned int)(ticks * 37U + 12345U);
    setup_stage();
    draw_entities();

    while (lives > 0) {
        int input, dt, step, result = 0;
        unsigned int now = ticks;
        dt = (int)((now - last_ticks) / 12U);
        last_ticks = now;
        if (dt < 1) dt = 1;
        if (dt > 3) dt = 3;
        frame_no++;

        input = read_input();
        erase_entities();
        for (step = 0; step < dt && result == 0; step++) {
            int up_edge = step == 0 &&
                (input & MOVE_UP) && !(prev_input & MOVE_UP);
            int down_edge = step == 0 &&
                (input & MOVE_DOWN) && !(prev_input & MOVE_DOWN);
            result = step_game(input, up_edge, down_edge);
            if (invuln > 0)
                invuln--;
        }
        prev_input = input;

        if (result == 2) {              /* completou a distancia */
            stages_cleared++;
            score += (unsigned int)(250 * stage);
            draw_entities();
            draw_hud(0);
            sfx_start(4);
            if (stage >= NSTAGE) {
                banner("ESCAPOU!", "O BARCO ESPERAVA", 90);
                sound_off();
                return 1;
            }
            banner("FASE OK!", "SIGA A PRAIA", 60);
            sound_off();
            stage++;
            invuln = 60;
            setup_stage();
            prev_input = 0xFFFF;
            last_ticks = ticks;
            continue;
        }
        if (result == 1) {              /* bateu */
            int i;
            lives--;
            hits_count++;
            draw_entities();
            draw_hud(0);
            sfx_start(3);
            for (i = 0; i < 36; i++) {
                sfx_tick(1);
                frame_wait();
                frame_no++;
            }
            sound_off();
            if (lives <= 0)
                return 0;
            invuln = 90;
            speed_level = 1;
            /* limpa o caminho para retomar justo */
            for (i = 0; i < MAXOBS; i++)
                obs[i].active = 0;
            obstacles_active = 0;
            fruit_active = 0;
            last_spawn_dist = distance;
            erase_entities();
            draw_scene();
            prev_input = 0xFFFF;
            last_ticks = ticks;
            continue;
        }
        draw_entities();
        draw_hud(0);
        sfx_tick(dt);
        frame_wait();
    }
    return 0;
}

/* ---------------- titulo e fim de jogo -------------------------- */

static void draw_boat(int x, int y)
{
    rect_fast(x + 8, y - 12, 2, 12, COL_RED);
    rect_fast(x + 10, y - 12, 8, 7, COL_BLUE);
    rect_fast(x, y, 24, 4, COL_RED);
    rect_fast(x + 3, y + 4, 18, 3, COL_RED);
}

static void draw_title(void)
{
    score = 0; lives = 3; stage = 1; speed_level = 1;
    distance = 0; goal_distance = 850;
    player_x = 58; player_y = PLAYER_Y;
    invuln = 0; run_anim = 1;
    clear_entities_state();
    marker_y[0] = 40; marker_y[1] = 90; marker_y[2] = 140;
    marker_y[3] = 65; marker_y[4] = 115; marker_y[5] = 165;
    draw_scene();
    rect_fast(0, 0, 128, HUD_H, COL_BLUE);
    rect_fast(22, 17, 84, 52, COL_BLUE);
    rect_fast(22, 17, 84, 2, COL_GREEN);
    rect_fast(22, 67, 84, 2, COL_GREEN);
    draw_text_c(22, "ISLAND", COL_RED, 3);
    draw_text_c(20, "ISLAND", COL_YELLOW, 3);
    draw_text_c(38, "ESCAPE", COL_RED, 3);
    draw_text_c(36, "ESCAPE", COL_YELLOW, 3);
    draw_text_c(54, "MC-1000", COL_YELLOW, 2);
    draw_boat(52, 84);
    draw_obstacle(34, 120, OB_CRAB, 0);
    draw_obstacle(84, 128, OB_SNAKE, 2);
    draw_obstacle(30, 150, OB_ROCK, 0);
    draw_fruit(88, 152);
    draw_player(player_x, player_y, 1);
    rect_fast(8, 104, 112, 1, COL_GREEN);
    if (hi_score > 0) {
        draw_text(34, 94, "RECORDE", COL_RED, 1);
        draw_num(64, 94, hi_score, 5, COL_RED);
    }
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
        if ((frame_no & 15) == 0) {
            rect_fast(4, 178, 120, 12, COL_BLUE);
            if ((frame_no >> 4) & 1) {
                draw_text_c(179, "O P DESVIA - Q ACELERA",
                            COL_YELLOW, 1);
                draw_text_c(185, "A FREIA - M OU FOGO COMECA",
                            COL_GREEN, 1);
            }
        }
    }
}

static void game_over_screen(int won)
{
    int input, prev = 0xFFFF;
    rect_fast(14, 52, 100, 84, COL_GREEN);
    rect_fast(16, 54, 96, 80, COL_BLUE);
    if (won) {
        draw_text_c(64, "VITORIA!", COL_RED, 2);
        draw_text_c(62, "VITORIA!", COL_YELLOW, 2);
        draw_text_c(78, "FUGA COMPLETA", COL_GREEN, 1);
    } else {
        draw_text_c(64, "FIM DE JOGO", COL_RED, 2);
        draw_text_c(62, "FIM DE JOGO", COL_YELLOW, 2);
        draw_text_c(78, "A ILHA VENCEU", COL_GREEN, 1);
    }
    draw_text(30, 90, "PONTOS", COL_GREEN, 1);
    draw_num(58, 90, score, 5, COL_YELLOW);
    draw_text(30, 100, "FASES", COL_GREEN, 1);
    draw_num(58, 100, (unsigned int)stages_cleared, 1, COL_YELLOW);
    draw_text(30, 110, "FRUTAS", COL_GREEN, 1);
    draw_num(58, 110, (unsigned int)pickups_count, 2, COL_YELLOW);
    draw_text(30, 120, "RECORDE", COL_GREEN, 1);
    draw_num(62, 120, hi_score, 5, COL_YELLOW);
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
    int won;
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
        won = play_game();
        if (score > hi_score)
            hi_score = score;
        mirror_score();
        game_over_screen(won);
    }
    return 0;
}
