/*
 * TACOM ISLAND MC-1000 - conversao para o CCE MC-1000
 * ---------------------------------------------------
 * Implementacao ORIGINAL, escrita do zero em C (z88dk, alvo
 * +mc1000), a partir apenas da descricao publica do jogo de
 * acao em ilha Tacom Island (ONION software, PC-6001 RAM16K
 * Page1, 1982, primeiro da "Island series"): atravessar a
 * ilha coletando itens, desviando de inimigos e obstaculos,
 * e avancar para as fases seguintes. Nenhuma ROM, codigo,
 * arte ou som do original foi copiado ou consultado;
 * desenhos, fases, regras detalhadas e sons sao originais,
 * feitos para o hardware do MC-1000.
 * Preparado pelo Dr. Marcelo Coelho Silva, advogado OAB-ES 28266.
 * Sequencia 05 do conjunto "Jogos PC 6001 - MC 1000".
 *
 * Motor no padrao provado dos portes anteriores (Freeway,
 * H.E.R.O., Pitfall! MC-1000):
 *  - Modo de jogo do MC-1000: fita principal -subtype=gaming
 *    (TLOAD, origem 0x0100, entrada 0x0200), pagina de variaveis
 *    0x0100-0x01FF reinicializada na partida, placar espelhado
 *    em MC_SCOREA/MC_SCOREB e IRQ da ROM NAO encadeada.
 *  - MC6847 em CG6: 128x192, 4 cores, VRAM em 0x8000, porta
 *    0x80 = 0x98 (CSS=0: verde/amarelo/azul/vermelho). CSS=0 e
 *    o certo para a ilha vista de cima: azul do mar ao redor,
 *    amarelo da areia, verde da mata e das palmeiras, vermelho
 *    dos caranguejos, da jangada e dos tesouros. O CSS=1
 *    (buff/ciano/magenta/laranja) tiraria o verde da mata e o
 *    azul do mar, as duas cores que definem a cena.
 *  - Desenho incremental: a ilha (mar, areia, mata, palmeiras,
 *    pedras e jangada) e desenhada uma vez por fase; a cada
 *    quadro so as entidades que se movem ou piscam (explorador,
 *    inimigos, tesouros e pedra arremessada) sao apagadas com
 *    save-under (bytes da VRAM sob o sprite guardados antes de
 *    desenhar e restaurados ao apagar) e redesenhadas. Nada de
 *    apagar a tela toda a cada quadro.
 *  - AY-3-8910 direto, reg7 reescrito a cada varredura da
 *    matriz; joystick 1 em paralelo a linha Y1 (sobe=I,
 *    desce=Q, esquerda=Y, direita=1, fogo=9). Quem comeca
 *    escolhe o modo: fogo = joystick; M/espaco = teclado
 *    (O/P lados, Q sobe, A desce, M/espaco arremessa).
 *    Sem isso Q geraria sobe+desce e cancelaria.
 *  - IRQ propria de 368 Hz so contando ticks; movimento
 *    compensado por dt (passos por quadro).
 *
 * O jogo: em cada uma das 5 ilhas, coletar todos os tesouros
 * (6 a 10, 100 pontos cada) e alcancar a jangada no topo
 * antes de o tempo acabar. Caranguejos patrulham na
 * horizontal, cobras na vertical e morcegos em diagonal;
 * palmeiras e pedras sao solidas. O fogo arremessa uma pedra
 * na direcao em que o explorador olha: acertar um inimigo o
 * atordoa por alguns segundos (+50). Encostar num inimigo
 * acordado ou deixar o tempo acabar perde uma vida (3 no
 * total). Fechar a ilha da bonus de 250 x fase mais 5 por
 * segundo restante; fechar a 5a ilha e vitoria.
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
#define PLAYER_W    10
#define PLAYER_H    14
#define MAXITEM     10
#define MAXENEMY    6
#define MAXOBS      6
#define NSTAGE      5

/* tipos de inimigo */
#define EN_CRAB  0
#define EN_SNAKE 1
#define EN_BAT   2

/* tipos de obstaculo solido */
#define OB_PALM 0
#define OB_ROCK 1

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
    {'A', {2,5,7,5,5}}, {'C', {3,4,4,4,3}},
    {'D', {6,5,5,5,6}}, {'E', {7,4,6,4,7}}, {'F', {7,4,6,4,4}},
    {'G', {3,4,5,5,3}}, {'H', {5,5,7,5,5}}, {'I', {7,2,2,2,7}},
    {'J', {3,1,1,5,2}}, {'L', {4,4,4,4,7}}, {'M', {5,7,7,5,5}},
    {'N', {5,7,7,7,5}}, {'O', {2,5,5,5,2}}, {'P', {6,5,6,4,4}},
    {'Q', {2,5,5,6,3}}, {'R', {6,5,6,5,5}}, {'S', {3,4,2,1,6}},
    {'T', {7,2,2,2,2}}, {'U', {5,5,5,5,7}}, {'V', {5,5,5,5,2}},
    {'X', {5,5,2,5,5}}, 
    {'-', {0,0,7,0,0}}, {'!', {2,2,2,0,2}}, {'/', {1,1,2,4,4}},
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
static int sfx_kind; /*1 arremessa 2 tesouro 3 batida 4 fase 5 vitoria
                        6 atordoa 7 passo*/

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
        ay_tone(0, 320 - (10 - sfx_frames) * 24, 10);  /* arremessa */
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
        ay_tone(0, 120 + (10 - sfx_frames) * 24, 10);  /* atordoa */
    } else {
        ay_noise(24, 5);                               /* passo */
    }
}

/* ---------------- estado exposto (smoke test le pelo .map) ------- */
int player_x, player_y;
unsigned int score;
int lives;
int stage;
int items_left;
int items_collected;
int hits_count;
int stages_cleared;
int enemies_active;
int time_left;                  /* segundos restantes da ilha */
int stone_active;
int invuln;

static unsigned int hi_score;
static int frame_no;
static int walk_anim;
static int facing;              /* MOVE_UP/DOWN/LEFT/RIGHT */
static int time_frames;
static int stone_x, stone_y, stone_vx, stone_vy, stone_cool;

struct enemy {
    int x, y, vx, vy, type, stun, active;
};
struct enemy enemies[MAXENEMY];

struct item {
    int x, y, active;
};
struct item items[MAXITEM];

struct obstacle {
    int x, y, type;
};
static struct obstacle obstacles[MAXOBS];

/* save-under: bytes da VRAM sob cada entidade, restaurados ao
 * apagar (desenho incremental, sem repintar o fundo).
 * Slots: 0 explorador, 1..6 inimigos, 7 pedra. Os tesouros
 * sao estaticos: entram no cenario e sao apagados ao coletar. */
#define NSAVE 8
static unsigned char save_buf[NSAVE][56]; /* 14 linhas x 4 bytes */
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
    int i;
    for (i = NSAVE - 1; i >= 0; i--)
        restore_under(i);
}

static void mirror_score(void)
{
    *(volatile unsigned char *)0x0123 =
        (unsigned char)(score / 100 > 255 ? 255 : score / 100);
    *(volatile unsigned char *)0x0124 =
        (unsigned char)(hi_score / 100 > 255 ? 255 : hi_score / 100);
}

static int boxes_overlap(int ax, int ay, int aw, int ah,
                         int bx, int by, int bw, int bh)
{
    return ax < bx + bw && bx < ax + aw &&
           ay < by + bh && by < ay + ah;
}

/* ---------------- desenho das entidades (original) ---------------- */

static void draw_player(int x, int y, int anim)
{
    /* chapeu verde, cabeca amarela, camisa vermelha, pernas azuis */
    rect_fast(x + 1, y, 8, 2, COL_GREEN);
    rect_fast(x + 2, y + 2, 6, 3, COL_YELLOW);
    plot(x + 3, y + 3, COL_BLUE);
    plot(x + 6, y + 3, COL_BLUE);
    rect_fast(x + 2, y + 5, 6, 4, COL_RED);
    if (anim & 1) {
        rect_fast(x, y + 5, 2, 4, COL_RED);
        rect_fast(x + 8, y + 6, 2, 4, COL_RED);
        rect_fast(x + 2, y + 9, 2, 4, COL_BLUE);
        rect_fast(x + 6, y + 9, 2, 3, COL_BLUE);
        rect_fast(x + 6, y + 12, 3, 2, COL_RED);
        rect_fast(x + 1, y + 13, 3, 1, COL_RED);
    } else {
        rect_fast(x, y + 6, 2, 4, COL_RED);
        rect_fast(x + 8, y + 5, 2, 4, COL_RED);
        rect_fast(x + 2, y + 9, 2, 3, COL_BLUE);
        rect_fast(x + 6, y + 9, 2, 4, COL_BLUE);
        rect_fast(x + 1, y + 12, 3, 2, COL_RED);
        rect_fast(x + 6, y + 13, 3, 1, COL_RED);
    }
}

static void draw_enemy(int x, int y, int type, int phase, int stunned)
{
    int i;
    if (type == EN_CRAB) {
        /* caranguejo vermelho de garras levantadas */
        rect_fast(x, y, 3, 3, COL_RED);
        rect_fast(x + 9, y, 3, 3, COL_RED);
        rect_fast(x + 3, y + 2, 6, 4, COL_RED);
        plot(x + 4, y + 3, COL_YELLOW);
        plot(x + 7, y + 3, COL_YELLOW);
        for (i = 0; i < 3; i++) {
            int off = (phase + i) & 1;
            rect_fast(x + i * 2, y + 6 + off, 2, 1, COL_RED);
            rect_fast(x + 6 + i * 2, y + 7 - off, 2, 1, COL_RED);
        }
    } else if (type == EN_SNAKE) {
        /* cobra verde serpenteando, cabeca vermelha */
        for (i = 0; i < 6; i++) {
            int yy = y + ((i + phase) & 1) * 2;
            rect_fast(x + i * 2, yy + 3, 2, 3, COL_GREEN);
        }
        rect_fast(x + 9, y + 1, 3, 3, COL_RED);
        plot(x + 11, y + 2, COL_YELLOW);
    } else {
        /* morcego azul de asas batendo */
        int up = phase & 1;
        rect_fast(x + 4, y + 3, 4, 4, COL_BLUE);
        plot(x + 5, y + 4, COL_RED);
        plot(x + 7, y + 4, COL_RED);
        rect_fast(x, y + (up ? 0 : 5), 4, 2, COL_BLUE);
        rect_fast(x + 8, y + (up ? 0 : 5), 4, 2, COL_BLUE);
    }
    if (stunned) {
        /* estrelinhas do atordoamento */
        plot(x + 2, y - 2, COL_YELLOW);
        plot(x + 6, y - 3, COL_YELLOW);
        plot(x + 10, y - 2, COL_YELLOW);
    }
}

static void draw_item(int x, int y, int phase)
{
    /* bau do tesouro: caixa vermelha, tampa e fecho amarelos */
    rect_fast(x + 1, y + 3, 8, 6, COL_RED);
    rect_fast(x, y + 1, 10, 3, COL_RED);
    rect_fast(x, y + 3, 10, 1, COL_YELLOW);
    rect_fast(x + 4, y + 4, 2, 3, COL_YELLOW);
    if (phase & 1)
        plot(x + 5, y - 1, COL_YELLOW);     /* brilho */
}

static void draw_entities(void)
{
    int i;
    for (i = 0; i < MAXENEMY; i++) {
        if (enemies[i].active) {
            save_under(1 + i, enemies[i].x, enemies[i].y - 3, 11);
            draw_enemy(enemies[i].x, enemies[i].y,
                       enemies[i].type, frame_no >> 2,
                       enemies[i].stun > 0);
        }
    }
    if (stone_active) {
        save_under(7, stone_x, stone_y, 4);
        rect_fast(stone_x, stone_y, 4, 4, COL_BLUE);
        plot(stone_x + 1, stone_y + 1, COL_YELLOW);
    }
    if (invuln <= 0 || (frame_no & 4) == 0) {
        save_under(0, player_x, player_y, PLAYER_H);
        draw_player(player_x, player_y, walk_anim);
    }
}

/* ---------------- cenario e HUD ---------------- */

static int hud_score, hud_lives, hud_stage, hud_items, hud_time;

static void draw_hud(int force)
{
    int i;
    if (force) {
        rect_fast(0, 0, 128, HUD_H, COL_BLUE);
        draw_text(2, 1, "PTS", COL_GREEN, 1);
        draw_text(44, 1, "FASE", COL_GREEN, 1);
        draw_text(78, 1, "VIDAS", COL_GREEN, 1);
        draw_text(2, 9, "TESOUROS", COL_GREEN, 1);
        draw_text(62, 9, "TEMPO", COL_GREEN, 1);
        hud_score = hud_lives = hud_stage = hud_items = -1;
        hud_time = -1;
    }
    if ((int)score != hud_score) {
        hud_score = (int)score;
        rect_fast(16, 1, 24, 5, COL_BLUE);
        draw_num(16, 1, score, 5, COL_YELLOW);
        mirror_score();
    }
    if (stage != hud_stage) {
        hud_stage = stage;
        rect_fast(62, 1, 12, 5, COL_BLUE);
        draw_num(62, 1, (unsigned int)stage, 1, COL_YELLOW);
        draw_text(66, 1, "/", COL_YELLOW, 1);
        draw_num(70, 1, NSTAGE, 1, COL_YELLOW);
    }
    if (lives != hud_lives) {
        hud_lives = lives;
        rect_fast(100, 1, 24, 5, COL_BLUE);
        for (i = 0; i < lives && i < 5; i++)
            rect_fast(100 + i * 5, 2, 3, 3, COL_RED);
    }
    if (items_left != hud_items) {
        hud_items = items_left;
        rect_fast(36, 9, 12, 5, COL_BLUE);
        draw_num(36, 9, (unsigned int)items_left, 2, COL_YELLOW);
    }
    if (time_left != hud_time) {
        hud_time = time_left;
        rect_fast(84, 9, 12, 5, COL_BLUE);
        draw_num(84, 9, (unsigned int)time_left, 2,
                 time_left <= 10 ? COL_RED : COL_YELLOW);
    }
}

static void draw_obstacle(int x, int y, int type)
{
    if (type == OB_PALM) {
        rect_fast(x + 5, y + 5, 2, 9, COL_RED);
        rect_fast(x, y, 12, 3, COL_GREEN);
        rect_fast(x + 1, y + 3, 10, 2, COL_GREEN);
        plot(x + 4, y + 5, COL_YELLOW);
        plot(x + 7, y + 5, COL_YELLOW);
    } else {
        rect_fast(x + 2, y, 8, 2, COL_BLUE);
        rect_fast(x, y + 2, 12, 5, COL_BLUE);
        rect_fast(x + 1, y + 7, 10, 2, COL_BLUE);
        plot(x + 3, y + 2, COL_YELLOW);
        plot(x + 8, y + 4, COL_RED);
    }
}

static void draw_raft(void)
{
    /* jangada no topo, bandeira verde quando liberada */
    int x = 52, y = 18;
    rect_fast(x + 11, y - 1, 2, 9, COL_RED);
    rect_fast(x + 13, y - 1, 7, 4,
              items_left <= 0 ? COL_GREEN : COL_RED);
    rect_fast(x, y + 7, 24, 3, COL_RED);
    rect_fast(x + 2, y + 10, 20, 2, COL_YELLOW);
}

static void draw_scene(void)
{
    int i, x, y;
    /* mar ao redor, areia no meio, mata em manchas */
    rect_fast(0, HUD_H, 128, 192 - HUD_H, COL_BLUE);
    rect_fast(8, HUD_H + 8, 112, 160, COL_YELLOW);
    rect_fast(8, 52, 26, 22, COL_GREEN);
    rect_fast(94, 52, 26, 22, COL_GREEN);
    rect_fast(8, 118, 26, 22, COL_GREEN);
    rect_fast(94, 118, 26, 22, COL_GREEN);
    rect_fast(46, 84, 36, 20, COL_GREEN);
    /* ondinhas no mar e pedrinhas na areia */
    for (x = 2; x < 124; x += 12) {
        plot(x, HUD_H + 3, COL_YELLOW);
        plot(x + 5, 188, COL_YELLOW);
    }
    for (y = 34; y < 180; y += 18)
        for (x = 14; x < 112; x += 16)
            plot(x + ((y >> 3) & 1) * 6, y, COL_RED);
    for (i = 0; i < MAXOBS; i++)
        draw_obstacle(obstacles[i].x, obstacles[i].y,
                      obstacles[i].type);
    for (i = 0; i < MAXITEM; i++)
        if (items[i].active)
            draw_item(items[i].x, items[i].y, 0);
    draw_raft();
    draw_hud(1);
}

/* ---------------- fases ----------------
 * Obstaculos solidos por ilha (x, y, tipo); os pontos de
 * tesouro sao fixos e escolhidos em rotacao pela fase, longe
 * dos obstaculos, da partida e da jangada. */
static const unsigned char obs_table[NSTAGE][MAXOBS][3] = {
    {{26,44,0},{90,44,0},{26,104,1},{90,104,0},{58,66,1},{58,138,0}},
    {{40,40,1},{76,40,0},{30,76,0},{86,76,1},{40,140,0},{76,140,1}},
    {{18,40,0},{98,40,0},{52,58,1},{18,100,1},{98,100,0},{52,146,0}},
    {{34,52,0},{82,52,1},{58,92,0},{18,132,1},{98,132,0},{30,160,1}},
    {{24,60,1},{92,60,0},{44,84,0},{72,84,1},{24,148,0},{92,148,1}}
};

static const unsigned char item_spots[12][2] = {
    {14,32},{104,32},{14,84},{104,84},{59,36},{30,122},
    {88,122},{59,112},{14,158},{104,158},{38,68},{80,68}
};

static const struct {
    unsigned char type, x, y;
    signed char vx, vy;
} en_table[MAXENEMY] = {
    {EN_CRAB,16,62,1,0},{EN_SNAKE,36,40,0,1},{EN_CRAB,100,128,-1,0},
    {EN_SNAKE,82,146,0,-1},{EN_BAT,20,34,1,1},{EN_CRAB,58,96,-1,0}
};

static void setup_enemies(void)
{
    int i, count = 2 + stage;
    if (count > MAXENEMY) count = MAXENEMY;
    enemies_active = count;
    for (i = 0; i < MAXENEMY; i++) {
        enemies[i].type = en_table[i].type;
        /* desloca as patrulhas a cada ilha para variar o caminho */
        enemies[i].x = en_table[i].x + (stage - 1) * 4;
        if (enemies[i].x > 104) enemies[i].x = 104;
        enemies[i].y = en_table[i].y;
        enemies[i].vx = en_table[i].vx;
        enemies[i].vy = en_table[i].vy;
        enemies[i].stun = 0;
        enemies[i].active = i < count;
    }
}

static void setup_stage(void)
{
    int i, count = 5 + stage;
    if (count > MAXITEM) count = MAXITEM;
    items_left = count;
    for (i = 0; i < MAXITEM; i++) {
        int spot = (i + (stage - 1) * 2) % 12;
        items[i].x = item_spots[spot][0];
        items[i].y = item_spots[spot][1];
        items[i].active = i < count;
    }
    for (i = 0; i < MAXOBS; i++) {
        obstacles[i].x = obs_table[stage - 1][i][0];
        obstacles[i].y = obs_table[stage - 1][i][1];
        obstacles[i].type = obs_table[stage - 1][i][2];
    }
    player_x = 59;
    player_y = 166;
    facing = MOVE_UP;
    stone_active = 0;
    stone_cool = 0;
    time_frames = (95 - stage * 5) * 30;
    time_left = time_frames / 30;
    setup_enemies();
    for (i = 0; i < NSAVE; i++)
        save_on[i] = 0;
    draw_scene();
}

static int player_blocked(int x, int y)
{
    int i;
    if (x < 8 || x > 110 || y < 20 || y > 170)
        return 1;
    /* jangada so recebe com todos os tesouros */
    if (items_left > 0 &&
        boxes_overlap(x, y, PLAYER_W, PLAYER_H, 52, 18, 24, 14))
        return 1;
    for (i = 0; i < MAXOBS; i++) {
        int h = obstacles[i].type == OB_PALM ? 14 : 9;
        if (boxes_overlap(x + 1, y + 6, 8, 8,
                          obstacles[i].x + 1, obstacles[i].y + 3,
                          10, h - 3))
            return 1;
    }
    return 0;
}

static void erase_item_bg(int x, int y)
{
    /* fundo sob o tesouro: areia, ou mata nas manchas verdes */
    /* so os tesouros da fileira y=122 ficam sobre a mata */
    rect_fast(x, y - 1, 10, 11, y == 122 ? COL_GREEN : COL_YELLOW);
}

/* um passo de jogo; devolve 0 normal, 1 encostou em inimigo,
 * 2 ilha completa, 3 tempo acabou */
static int step_game(int input, int fire_edge)
{
    int i, nx, ny, moved = 0;
    nx = player_x;
    ny = player_y;
    if (input & MOVE_LEFT) { nx -= 2; facing = MOVE_LEFT; }
    if (input & MOVE_RIGHT) { nx += 2; facing = MOVE_RIGHT; }
    if (nx != player_x && !player_blocked(nx, player_y)) {
        player_x = nx;
        moved = 1;
    }
    if (input & MOVE_UP) { ny -= 2; facing = MOVE_UP; }
    if (input & MOVE_DOWN) { ny += 2; facing = MOVE_DOWN; }
    if (ny != player_y && !player_blocked(player_x, ny)) {
        player_y = ny;
        moved = 1;
    }
    if (moved) {
        walk_anim = (frame_no >> 2) & 1;
        if ((frame_no & 15) == 0 && sfx_frames <= 0)
            sfx_start(7);
    }

    if (stone_cool > 0)
        stone_cool--;
    if (fire_edge && !stone_active && stone_cool <= 0) {
        stone_active = 1;
        stone_cool = 18;
        stone_x = player_x + 3;
        stone_y = player_y + 5;
        stone_vx = 0;
        stone_vy = 0;
        if (facing == MOVE_LEFT) stone_vx = -4;
        if (facing == MOVE_RIGHT) stone_vx = 4;
        if (facing == MOVE_UP) stone_vy = -4;
        if (facing == MOVE_DOWN) stone_vy = 4;
        sfx_start(1);
    }
    if (stone_active) {
        stone_x += stone_vx;
        stone_y += stone_vy;
        if (stone_x < 8 || stone_x > 116 ||
            stone_y < 20 || stone_y > 180) {
            stone_active = 0;
        } else {
            for (i = 0; i < MAXOBS; i++) {
                int h = obstacles[i].type == OB_PALM ? 14 : 9;
                if (boxes_overlap(stone_x, stone_y, 4, 4,
                                  obstacles[i].x, obstacles[i].y,
                                  12, h)) {
                    stone_active = 0;
                    break;
                }
            }
        }
        if (stone_active) {
            for (i = 0; i < MAXENEMY; i++) {
                if (enemies[i].active && enemies[i].stun <= 0 &&
                    boxes_overlap(stone_x, stone_y, 4, 4,
                                  enemies[i].x, enemies[i].y,
                                  12, 8)) {
                    enemies[i].stun = 150;
                    stone_active = 0;
                    score += 50;
                    sfx_start(6);
                    break;
                }
            }
        }
    }

    /* inimigos patrulham; ilhas seguintes andam mais rapido */
    if (stage >= 3 || (frame_no & 1) == 0) {
        for (i = 0; i < MAXENEMY; i++) {
            if (!enemies[i].active || enemies[i].stun > 0)
                continue;
            enemies[i].x += enemies[i].vx;
            enemies[i].y += enemies[i].vy;
            if (enemies[i].type == EN_CRAB) {
                if (enemies[i].x < 12) {
                    enemies[i].x = 12;
                    enemies[i].vx = 1;
                }
                if (enemies[i].x > 104) {
                    enemies[i].x = 104;
                    enemies[i].vx = -1;
                }
            } else if (enemies[i].type == EN_SNAKE) {
                if (enemies[i].y < 30) {
                    enemies[i].y = 30;
                    enemies[i].vy = 1;
                }
                if (enemies[i].y > 166) {
                    enemies[i].y = 166;
                    enemies[i].vy = -1;
                }
            } else {
                if (enemies[i].x < 12 || enemies[i].x > 104)
                    enemies[i].vx = -enemies[i].vx;
                if (enemies[i].y < 30 || enemies[i].y > 166)
                    enemies[i].vy = -enemies[i].vy;
                if (enemies[i].x < 12) enemies[i].x = 12;
                if (enemies[i].x > 104) enemies[i].x = 104;
                if (enemies[i].y < 30) enemies[i].y = 30;
                if (enemies[i].y > 166) enemies[i].y = 166;
            }
        }
    }
    for (i = 0; i < MAXENEMY; i++) {
        if (enemies[i].stun > 0)
            enemies[i].stun--;
        if (enemies[i].active && enemies[i].stun <= 0 &&
            invuln <= 0 &&
            boxes_overlap(player_x + 1, player_y + 2, 8, 11,
                          enemies[i].x + 1, enemies[i].y + 1,
                          10, 7))
            return 1;
    }

    for (i = 0; i < MAXITEM; i++) {
        if (items[i].active &&
            boxes_overlap(player_x, player_y, PLAYER_W, PLAYER_H,
                          items[i].x, items[i].y, 10, 10)) {
            items[i].active = 0;
            erase_item_bg(items[i].x, items[i].y);
            items_left--;
            items_collected++;
            score += 100;
            sfx_start(2);
            if (items_left == 0)
                draw_raft();    /* bandeira verde: liberada */
        }
    }

    if (items_left <= 0 &&
        boxes_overlap(player_x, player_y, PLAYER_W, PLAYER_H,
                      52, 18, 24, 14))
        return 2;

    time_frames--;
    time_left = time_frames / 30;
    if (time_frames <= 0) {
        time_left = 0;
        return 3;
    }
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

/* joga uma partida; devolve 1 = venceu as 5 ilhas, 0 = fim */
static int play_game(void)
{
    int prev_input = 0xFFFF;
    unsigned int last_ticks = ticks;

    score = 0;
    lives = 3;
    stage = 1;
    hits_count = 0;
    items_collected = 0;
    stages_cleared = 0;
    invuln = 0;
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
            int fire_edge = 0;
            if (step == 0 && (input & MOVE_FIRE) &&
                !(prev_input & MOVE_FIRE))
                fire_edge = 1;
            result = step_game(input, fire_edge);
            if (invuln > 0)
                invuln--;
        }
        prev_input = input;

        if (result == 2) {              /* ilha completa */
            stages_cleared++;
            score += (unsigned int)(250 * stage + time_left * 5);
            draw_entities();
            draw_hud(0);
            sfx_start(4);
            if (stage >= NSTAGE) {
                banner("VITORIA!", "TODAS AS ILHAS", 90);
                sound_off();
                return 1;
            }
            banner("ILHA OK!", "PROXIMA ILHA", 60);
            sound_off();
            stage++;
            if (stage == 4 && lives < 5)
                lives++;                /* vida extra na 4a ilha */
            invuln = 60;
            setup_stage();
            prev_input = 0xFFFF;
            last_ticks = ticks;
            continue;
        }
        if (result == 1 || result == 3) {   /* inimigo ou tempo */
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
            /* renasce na praia; tesouros coletados ficam */
            player_x = 59;
            player_y = 166;
            facing = MOVE_UP;
            stone_active = 0;
            invuln = 90;
            setup_enemies();
            if (result == 3) {
                time_frames = (95 - stage * 5) * 30;
                time_left = time_frames / 30;
            }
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

static void draw_title(void)
{
    int i;
    score = 0; lives = 3; stage = 1;
    items_left = 6; time_left = 90;
    player_x = 59; player_y = 166;
    invuln = 0; walk_anim = 1;
    stone_active = 0;
    for (i = 0; i < MAXITEM; i++)
        items[i].active = 0;
    for (i = 0; i < MAXENEMY; i++)
        enemies[i].active = 0;
    enemies_active = 0;
    for (i = 0; i < MAXOBS; i++) {
        obstacles[i].x = obs_table[0][i][0];
        obstacles[i].y = obs_table[0][i][1];
        obstacles[i].type = obs_table[0][i][2];
    }
    for (i = 0; i < NSAVE; i++)
        save_on[i] = 0;
    draw_scene();
    rect_fast(0, 0, 128, HUD_H, COL_BLUE);
    rect_fast(16, 20, 96, 52, COL_BLUE);
    rect_fast(16, 20, 96, 2, COL_GREEN);
    rect_fast(16, 70, 96, 2, COL_GREEN);
    draw_text_c(25, "TACOM", COL_RED, 3);
    draw_text_c(23, "TACOM", COL_YELLOW, 3);
    draw_text_c(43, "ISLAND", COL_RED, 3);
    draw_text_c(41, "ISLAND", COL_YELLOW, 3);
    draw_text_c(59, "MC-1000", COL_YELLOW, 2);
    draw_enemy(24, 88, EN_CRAB, 0, 0);
    draw_enemy(92, 88, EN_SNAKE, 2, 0);
    draw_enemy(58, 82, EN_BAT, 1, 0);
    draw_item(28, 128, 1);
    draw_item(90, 128, 0);
    draw_player(player_x, player_y, 1);
    if (hi_score > 0) {
        draw_text(34, 150, "RECORDE", COL_RED, 1);
        draw_num(64, 150, hi_score, 5, COL_RED);
    }
}

static void title_screen(void)
{
    int input, prev = 0xFFFF;
    draw_title();
    for (;;) {
        input = read_input();
        if ((input & MOVE_FIRE) && !(prev & MOVE_FIRE)) {
            if (input_fire_joy && !input_fire_key)
                control_joystick_mode = 1;
            else
                control_joystick_mode = 0;
            return;
        }
        prev = input;
        frame_wait();
        frame_no++;
        if ((frame_no & 15) == 0) {
            rect_fast(4, 178, 120, 12, COL_BLUE);
            draw_text_c(179, "O P Q A MOVE - M ATIRA",
                        COL_YELLOW, 1);
            if ((frame_no >> 4) & 1)
                draw_text_c(185, "PEGUE TUDO E VA A JANGADA",
                            COL_GREEN, 1);
            else
                draw_text_c(185, "M OU FOGO COMECA",
                            COL_GREEN, 1);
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
        draw_text_c(78, "ILHAS COMPLETAS", COL_GREEN, 1);
    } else {
        draw_text_c(64, "FIM DE JOGO", COL_RED, 2);
        draw_text_c(62, "FIM DE JOGO", COL_YELLOW, 2);
        draw_text_c(78, "A ILHA VENCEU", COL_GREEN, 1);
    }
    draw_text(26, 90, "PONTOS", COL_GREEN, 1);
    draw_num(54, 90, score, 5, COL_YELLOW);
    draw_text(26, 100, "ILHAS", COL_GREEN, 1);
    draw_num(54, 100, (unsigned int)stages_cleared, 1, COL_YELLOW);
    draw_text(26, 110, "RECORDE", COL_GREEN, 1);
    draw_num(58, 110, hi_score, 5, COL_YELLOW);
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
