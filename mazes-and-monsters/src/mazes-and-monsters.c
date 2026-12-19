/*
 * MAZES & MONSTERS MC-1000 - conversao homebrew para o CCE MC-1000
 * ----------------------------------------------------------------
 * Recriacao ORIGINAL, escrita do zero em C (z88dk, alvo +mc1000),
 * inspirada apenas na ideia geral de labirinto com monstros do
 * cartucho norte-americano provavel do PC-6001 (NEC EUA, a
 * confirmar; genero labirinto no catalogo do conjunto). Nenhuma
 * ROM, codigo, arte, mapa ou som do original foi copiado ou
 * baixado: labirintos sao gerados por algoritmo proprio a cada
 * fase, e desenhos, regras e sons sao originais.
 * Sequencia 14 do conjunto "Jogos PC 6001 - MC 1000".
 * Preparado pelo Dr. Marcelo Coelho Silva, advogado OAB-ES 28266.
 *
 * Motor reaproveitado dos portes anteriores (Freeway/H.E.R.O./
 * Pitfall!/Head-On MC-1000):
 *  - Modo de jogo: fita principal -subtype=gaming (TLOAD, origem
 *    0x0100, entrada 0x0200), pagina 0x0100-0x01FF reinicializada,
 *    placar espelhado em MC_SCOREA/MC_SCOREB, IRQ da ROM NAO
 *    encadeada; IRQ propria de 368 Hz so contando ticks.
 *  - MC6847 em CG6 128x192/4 cores, VRAM 0x8000, porta 0x80=0x98
 *    (CSS=0: verde/amarelo/azul/vermelho). CG6 e o certo aqui (e
 *    nao o RG6/HGR 256x192/2 cores): o labirinto pede cor para
 *    separar de relance chao azul, muros verdes de musgo, heroi e
 *    tesouros amarelos e monstros/porta vermelhos; em 2 cores
 *    monstro, tesouro e heroi se confundiriam. CSS=1 (buff/ciano/
 *    magenta/laranja) tiraria o azul do chao e o verde dos muros.
 *    Celulas de 8x8 dao grade 15x21 legivel nas 128 colunas.
 *  - Desenho incremental: labirinto desenhado uma vez por fase;
 *    heroi e monstros apagados com save-under (bytes da VRAM sob
 *    cada um guardados e restaurados) - sem apagar a tela toda.
 *  - AY-3-8910 direto, reg7 reescrito a cada varredura da matriz.
 *  - Joystick 1 em paralelo a linha Y1 (sobe=I, desce=Q,
 *    esquerda=Y, direita=1, fogo=9). Quem comeca escolhe o modo:
 *    fogo = joystick (Q desce); M/espaco = teclado (Q sobe, A
 *    desce, O/P lados). Sem isso Q geraria sobe+desce e cancelaria.
 *  - Movimento compensado por dt (passos por quadro).
 *
 * Regras desta versao:
 *  - Pegue a CHAVE amarela e fuja pela PORTA vermelha (canto
 *    superior direito); GEMAS valem pontos no caminho.
 *  - Monstros cacam o heroi pelos corredores; encostar custa
 *    uma vida. A ESPADA (cantos) da poder por alguns segundos:
 *    monstros fogem (azuis) e podem ser cacados por pontos.
 *  - Relogio por fase; 5 fases geradas (mais monstros, mais
 *    rapidos e mais atalhos a cada fase), 3 vidas, vida extra a
 *    cada 5000 pontos. Vencer a 5a fase e vitoria.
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

#define HUD_H 14
#define MW 15
#define MH 21
#define OX 4
#define OY 16
#define MAXMON 4
/* direcoes: 0 direita 1 esquerda 2 baixo 3 cima */
static const signed char dir_dx[4] = {1, -1, 0, 0};
static const signed char dir_dy[4] = {0, 0, 1, -1};
static const unsigned char dir_opp[4] = {1, 0, 3, 2};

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
    {'J', {7,1,1,5,2}}, {'K', {5,5,6,5,5}}, {'L', {4,4,4,4,7}},
    {'M', {5,7,7,5,5}}, {'N', {5,7,7,7,5}}, {'O', {2,5,5,5,2}},
    {'P', {6,5,6,4,4}}, {'Q', {2,5,5,6,3}}, {'R', {6,5,6,5,5}},
    {'S', {3,4,2,1,6}}, {'T', {7,2,2,2,2}}, {'U', {5,5,5,5,7}},
    {'V', {5,5,5,5,2}}, {'W', {5,5,5,7,5}}, {'X', {5,5,2,5,5}},
    {'Y', {5,5,2,2,2}}, {'Z', {7,1,2,4,7}},
    {'-', {0,0,7,0,0}}, {'!', {2,2,2,0,2}}, {':', {0,2,0,2,0}},
    {0, {0,0,0,0,0}}
};

/* Padroes de byte por cor e linha de glifo (3 bits). Texto exige
 * x multiplo de 4: o glifo de 3 px cabe num byte (escala 1) ou
 * em dois (escala 2), sem deslocamento variavel por pixel. */
static const unsigned char pat1[4][8] = {
 {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00},
 {0x00, 0x04, 0x10, 0x14, 0x40, 0x44, 0x50, 0x54},
 {0x00, 0x08, 0x20, 0x28, 0x80, 0x88, 0xA0, 0xA8},
 {0x00, 0x0C, 0x30, 0x3C, 0xC0, 0xCC, 0xF0, 0xFC}
};
static const unsigned char pat2[4][8][2] = {
 {{0x00,0x00}, {0x00,0x00}, {0x00,0x00}, {0x00,0x00},
  {0x00,0x00}, {0x00,0x00}, {0x00,0x00}, {0x00,0x00}},
 {{0x00,0x00}, {0x00,0x50}, {0x05,0x00}, {0x05,0x50},
  {0x50,0x00}, {0x50,0x50}, {0x55,0x00}, {0x55,0x50}},
 {{0x00,0x00}, {0x00,0xA0}, {0x0A,0x00}, {0x0A,0xA0},
  {0xA0,0x00}, {0xA0,0xA0}, {0xAA,0x00}, {0xAA,0xA0}},
 {{0x00,0x00}, {0x00,0xF0}, {0x0F,0x00}, {0x0F,0xF0},
  {0xF0,0x00}, {0xF0,0xF0}, {0xFF,0x00}, {0xFF,0xF0}}
};

static void draw_text(int x, int y, const char *s, unsigned char c,
                      int scale)
{
    int r;
    const struct glyph *g;
    unsigned char *vp = (unsigned char *)(0x8000 + (y << 5) + (x >> 2));
    for (; *s; s++) {
        unsigned char *q = vp;
        if (*s >= '0' && *s <= '9')
            g = &font[1 + *s - '0'];
        else if (*s >= 'A' && *s <= 'Z')
            g = &font[11 + *s - 'A'];
        else if (*s == '-')
            g = &font[37];
        else if (*s == '!')
            g = &font[38];
        else if (*s == ':')
            g = &font[39];
        else
            g = &font[0];
        if (scale == 1) {
            for (r = 0; r < 5; r++, q += 32)
                *q = (unsigned char)((*q & ~pat1[3][g->rows[r]]) |
                                     pat1[c][g->rows[r]]);
            vp++;
        } else {
            for (r = 0; r < 5; r++) {
                unsigned char b0 = pat2[c][g->rows[r]][0];
                unsigned char b1 = pat2[c][g->rows[r]][1];
                q[0] = (unsigned char)
                    ((q[0] & ~pat2[3][g->rows[r]][0]) | b0);
                q[1] = (unsigned char)
                    ((q[1] & ~pat2[3][g->rows[r]][1]) | b1);
                q += 32;
                q[0] = (unsigned char)
                    ((q[0] & ~pat2[3][g->rows[r]][0]) | b0);
                q[1] = (unsigned char)
                    ((q[1] & ~pat2[3][g->rows[r]][1]) | b1);
                q += 32;
            }
            vp += 2;
        }
    }
}

static int text_w(const char *s, int scale)
{
    int n = 0;
    while (*s++)
        n++;
    return n * 4 * scale - scale;
}

static void draw_text_c(int y, const char *s, unsigned char c, int scale)
{
    draw_text(((128 - text_w(s, scale)) / 2) & ~3, y, s, c, scale);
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
 * Canal A: efeitos e ronco do motor. Ruido no canal C: batida.
 * Mixer 0x5C: IOA saida (bit6=1), IOB entrada (bit7=0), tom A
 * ligado, tons B/C desligados, ruido so no C. A varredura da
 * matriz reescreve este mesmo valor no reg7. */
static int sfx_frames;
static int sfx_kind; /*1 ponto 2 batida 3 fase 4 pista 5 extra*/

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
    sfx_frames = (kind == 1) ? 6 : (kind == 2) ? 30 :
                 (kind == 3) ? 45 : (kind == 4) ? 5 : 36;
}

static void sfx_tick(int dt, int engine_period)
{
    if (sfx_frames > 0) {
        sfx_frames -= dt;
        if (sfx_frames <= 0) {
            ay_noise(16, 0);
        } else if (sfx_kind == 1) {
            ay_tone(0, 120, 11);                    /* ponto */
            return;
        } else if (sfx_kind == 2) {
            ay_noise(10, 13);                       /* batida */
            ay_tone(0, 500 + (30 - sfx_frames) * 10, 10);
            return;
        } else if (sfx_kind == 3) {
            ay_tone(0, 255 - ((45 - sfx_frames) / 9) * 36, 11);
            return;
        } else if (sfx_kind == 4) {
            ay_tone(0, 300, 7);                     /* troca de pista */
            return;
        } else {
            ay_tone(0, 191 - ((36 - sfx_frames) / 9) * 32, 11);
            return;
        }
    }
    if (engine_period > 0)                          /* motor */
        ay_tone(0, engine_period, 5);
    else
        ay_tone(0, 0, 0);
}

/* ---------------- estado exposto (smoke test le pelo .map) ------- */
unsigned int score;
int lives;
int phase;
int game_state;                 /* 0 titulo 1 jogando 2 fim */
int won;
int player_x, player_y;         /* pixels (sprite 6x6) */
int player_dir;
int gems_left;
int gems_collected;
int has_key;
int monster_count;
int monsters_killed;
int deaths;
int power_timer;                /* quadros de poder restantes */
int time_left;                  /* segundos da fase */
int invuln;
int monster_x[MAXMON], monster_y[MAXMON];
unsigned char maze_map[MW * MH];   /* 1 = muro */
unsigned char item_map[MW * MH];   /* 1 gema 2 chave 3 espada 4 porta */

static unsigned int hi_score;
static unsigned int next_extra;
static int frame_no;
static int prev_input;
static unsigned int rng_state;
static int want_dir;
static int monster_dir[MAXMON];
static int monster_acc[MAXMON];
static int monster_wait[MAXMON];
static int time_acc;
static int msg_state;

static unsigned int rand16(void)
{
    rng_state ^= rng_state << 7;
    rng_state ^= rng_state >> 9;
    rng_state ^= rng_state << 8;
    return rng_state;
}

#define tile_at(tx, ty) maze_map[(((ty) << 4) - (ty) + (tx))]

static int px_tile_x(int x) { return (x + 3 - OX) / 8; }
static int px_tile_y(int y) { return (y + 3 - OY) / 8; }
static int tile_px_x(int tx) { return OX + tx * 8 + 1; }
static int tile_px_y(int ty) { return OY + ty * 8 + 1; }
static int aligned(int x, int y)
{
    return ((x - OX - 1) & 7) == 0 && ((y - OY - 1) & 7) == 0;
}

static int can_go(int tx, int ty, int dir)
{
    return tile_at(tx + dir_dx[dir], ty + dir_dy[dir]) == 0;
}

/* save-under: caixa 8x8 sob cada entidade (3 bytes x 8 linhas) */
#define NSAVE 5
static unsigned char save_buf[NSAVE][24];
static unsigned char save_bx[NSAVE], save_y[NSAVE], save_on[NSAVE];

static void save_under(int slot, int x, int y)
{
    int bx = (x - 1) >> 2, r;
    unsigned char *dst = save_buf[slot];
    const unsigned char *src;
    if (bx < 0) bx = 0;
    if (bx > 29) bx = 29;
    save_bx[slot] = (unsigned char)bx;
    save_y[slot] = (unsigned char)(y - 1);
    save_on[slot] = 1;
    src = (const unsigned char *)(0x8000 + (y - 1) * 32 + bx);
    for (r = 0; r < 8; r++, src += 32, dst += 3)
        memcpy(dst, src, 3);
}

static void restore_under(int slot)
{
    int r;
    unsigned char *dst;
    const unsigned char *src = save_buf[slot];
    if (!save_on[slot])
        return;
    save_on[slot] = 0;
    dst = (unsigned char *)(0x8000 + save_y[slot] * 32 + save_bx[slot]);
    for (r = 0; r < 8; r++, dst += 32, src += 3)
        memcpy(dst, src, 3);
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
        (unsigned char)(score / 10 > 255 ? 255 : score / 10);
    *(volatile unsigned char *)0x0124 =
        (unsigned char)(hi_score / 10 > 255 ? 255 : hi_score / 10);
}

static int hud_score, hud_lives, hud_phase, hud_gems, hud_time, hud_key;

static void draw_hud(int force)
{
    int i;
    if (force) {
        rect_fast(0, 0, 128, HUD_H, COL_BLUE);
        rect_fast(0, HUD_H - 1, 128, 1, COL_YELLOW);
        draw_text(4, 1, "PONTOS", COL_GREEN, 1);
        draw_text(4, 7, "GEMAS", COL_GREEN, 1);
        draw_text(56, 1, "VIDAS", COL_GREEN, 1);
        draw_text(56, 7, "FASE", COL_GREEN, 1);
        draw_text(92, 1, "TEMPO", COL_GREEN, 1);
        draw_text(92, 7, "CHAVE", COL_GREEN, 1);
        hud_score = hud_lives = hud_phase = -1;
        hud_gems = hud_time = hud_key = -1;
    }
    if ((int)score != hud_score) {
        hud_score = (int)score;
        rect_fast(28, 1, 20, 5, COL_BLUE);
        draw_num(28, 1, score, 5, COL_YELLOW);
        mirror_score();
    }
    if (gems_left != hud_gems) {
        hud_gems = gems_left;
        rect_fast(28, 7, 12, 5, COL_BLUE);
        draw_num(28, 7, (unsigned int)gems_left, 2, COL_YELLOW);
    }
    if (lives != hud_lives) {
        hud_lives = lives;
        rect_fast(80, 1, 12, 6, COL_BLUE);
        for (i = 0; i < lives && i < 3; i++)
            rect_fast(80 + i * 4, 1, 3, 5, COL_YELLOW);
    }
    if (phase != hud_phase) {
        hud_phase = phase;
        rect_fast(80, 7, 12, 5, COL_BLUE);
        draw_num(80, 7, (unsigned int)phase, 2, COL_YELLOW);
    }
    if (time_left != hud_time) {
        hud_time = time_left;
        rect_fast(112, 1, 12, 5, COL_BLUE);
        draw_num(112, 1, (unsigned int)time_left, 2,
                 time_left <= 10 ? COL_RED : COL_YELLOW);
    }
    if (has_key != hud_key) {
        hud_key = has_key;
        rect_fast(114, 7, 12, 5, COL_BLUE);
        if (has_key) {
            rect_fast(114, 8, 3, 3, COL_YELLOW);
            rect_fast(117, 9, 6, 1, COL_YELLOW);
            rect_fast(121, 10, 1, 2, COL_YELLOW);
        } else {
            draw_text(112, 7, "-", COL_GREEN, 1);
        }
    }
}

static void draw_msg(void)
{
    int want = has_key ? 1 : 0;
    if (want == msg_state)
        return;
    msg_state = want;
    rect_fast(0, 184, 128, 8, COL_BLUE);
    if (power_timer > 0)
        draw_text_c(185, "PODER! CACE OS MONSTROS", COL_YELLOW, 1);
    else if (has_key)
        draw_text_c(185, "CHAVE NA MAO - VA A PORTA", COL_YELLOW, 1);
    else
        draw_text_c(185, "PEGUE A CHAVE E FUJA", COL_GREEN, 1);
}

/* ---------------- desenho do labirinto (uma vez por fase) -------- */
/* OX=4: cada tile de 8 px sao 2 bytes alinhados na VRAM;
 * escrever os padroes direto nos bytes (verde=0x00, amarelo=0x55,
 * azul=0xAA, vermelho=0xFF) e muito mais rapido que retangulos. */
static void tile_pattern(unsigned char *vp, int wall, int speckle)
{
    unsigned char *q = vp;
    int r;
    if (wall) {
        q[0] = 0x55; q[1] = 0x55; q += 32;     /* topo amarelo */
        for (r = 1; r < 7; r++, q += 32) {
            q[0] = 0x00;                       /* muro verde */
            q[1] = 0x00;
        }
        vp[96] = 0x20;                          /* musgo/fendas */
        vp[161] = 0x08;
        q[0] = 0xAA; q[1] = 0xAA;              /* base azul */
    } else {
        for (r = 0; r < 8; r++, q += 32) {
            q[0] = 0xAA;                       /* chao azul */
            q[1] = 0xAA;
        }
        if (speckle)
            vp[160] = 0xA2;                     /* pinta verde */
    }
}

static void draw_tile(int tx, int ty)
{
    int x = OX + (tx << 3), y = OY + (ty << 3);
    int item;
    unsigned char *vp =
        (unsigned char *)(0x8000 + (y << 5) + 1 + (tx << 1));
    tile_pattern(vp, tile_at(tx, ty),
                 (((tx << 3) - tx + (ty << 4) - ty - ty - ty) % 5)
                     == 0);
    if (tile_at(tx, ty))
        return;
    item = item_map[((ty << 4) - ty + tx)];
    if (item == 1) {                    /* gema */
        plot(x + 3, y + 1, COL_YELLOW);
        rect_fast(x + 2, y + 2, 4, 2, COL_YELLOW);
        rect_fast(x + 3, y + 4, 2, 2, COL_YELLOW);
        plot(x + 3, y + 2, COL_RED);
    } else if (item == 2) {             /* chave */
        rect_fast(x + 1, y + 2, 3, 3, COL_YELLOW);
        plot(x + 2, y + 3, COL_BLUE);
        rect_fast(x + 4, y + 3, 3, 1, COL_YELLOW);
        rect_fast(x + 6, y + 4, 1, 2, COL_YELLOW);
    } else if (item == 3) {             /* espada */
        rect_fast(x + 3, y + 1, 2, 4, COL_YELLOW);
        rect_fast(x + 1, y + 5, 6, 1, COL_RED);
        rect_fast(x + 3, y + 6, 2, 1, COL_GREEN);
    } else if (item == 4) {             /* porta de saida */
        rect_fast(x, y, 8, 8, COL_RED);
        rect_fast(x + 1, y + 1, 6, 7, has_key ? COL_GREEN : COL_BLUE);
        rect_fast(x + 3, y, 2, 8, COL_RED);
        plot(x + 5, y + 4, COL_YELLOW);
    }
}

static void draw_maze(void)
{
    int tx, ty;
    unsigned char *mp = maze_map;
    unsigned char *ip = item_map;
    draw_hud(1);
    rect_fast(0, HUD_H, 128, 192 - HUD_H, COL_BLUE);
    for (ty = 0; ty < MH; ty++) {
        unsigned char *rowp =
            (unsigned char *)(0x8000 + ((OY + (ty << 3)) << 5) + 1);
        for (tx = 0; tx < MW; tx++, mp++, ip++) {
            if (*ip)
                draw_tile(tx, ty);
            else
                tile_pattern(rowp + (tx << 1), *mp,
                    (((tx << 3) - tx + (ty << 4) - ty - ty - ty) % 5)
                        == 0);
        }
    }
    msg_state = -1;
    draw_msg();
}

/* heroi e monstros originais, 6x6 */
static void draw_hero(int x, int y)
{
    if (invuln > 0 && ((frame_no >> 2) & 1))
        return;
    rect_fast(x + 1, y, 4, 2, COL_RED);         /* elmo */
    rect_fast(x, y + 2, 6, 2, COL_YELLOW);      /* rosto */
    plot(x + 1, y + 2, COL_BLUE);
    plot(x + 4, y + 2, COL_BLUE);
    rect_fast(x + 1, y + 4, 4, 1, COL_GREEN);   /* tunica */
    rect_fast(x, y + 5, 2, 1, COL_YELLOW);
    rect_fast(x + 4, y + 5, 2, 1, COL_YELLOW);
    if (power_timer > 0)                        /* espada erguida */
        rect_fast(x + 5, y - 1, 1, 4, COL_YELLOW);
}

static void draw_monster(int x, int y, int fleeing)
{
    unsigned char body = fleeing ? COL_BLUE : COL_RED;
    plot(x, y, COL_GREEN);                      /* chifres */
    plot(x + 5, y, COL_GREEN);
    rect_fast(x, y + 1, 6, 4, body);
    plot(x + 1, y + 2, COL_YELLOW);             /* olhos */
    plot(x + 4, y + 2, COL_YELLOW);
    plot(x + 2, y + 4, COL_YELLOW);             /* presas */
    plot(x + 3, y + 4, COL_YELLOW);
    rect_fast(x, y + 5, 2, 1, COL_GREEN);       /* pes */
    rect_fast(x + 4, y + 5, 2, 1, COL_GREEN);
    if (fleeing)
        rect_fast(x, y + 1, 6, 1, COL_YELLOW);
}

static void draw_entities(void)
{
    int i;
    save_under(0, player_x, player_y);
    draw_hero(player_x, player_y);
    for (i = 0; i < monster_count; i++) {
        if (monster_wait[i] > 0)
            continue;
        save_under(i + 1, monster_x[i], monster_y[i]);
        draw_monster(monster_x[i], monster_y[i], power_timer > 0);
    }
}

/* ---------------- geracao do labirinto (original) ---------------- */
/* Celulas 7x10 nos tiles impares; escavacao iterativa com pilha,
 * depois alguns muros internos removidos viram atalhos. */
static void gen_maze(void)
{
    static unsigned char visited[70];
    static unsigned char stack[70];
    int i, sp, cx, cy, tx, ty;
    for (i = 0; i < MW * MH; i++) {
        maze_map[i] = 1;
        item_map[i] = 0;
        if (i < 70)
            visited[i] = 0;
    }
    cx = 0; cy = 9;
    visited[cy * 7 + cx] = 1;
    maze_map[(1 + cy * 2) * MW + (1 + cx * 2)] = 0;
    sp = 0;
    stack[sp++] = (unsigned char)((cy << 3) | cx);
    while (sp > 0) {
        int opts[4], nopts, dir, nx, ny;
        cx = stack[sp - 1] & 7;
        cy = stack[sp - 1] >> 3;
        nopts = 0;
        for (dir = 0; dir < 4; dir++) {
            nx = cx + dir_dx[dir];
            ny = cy + dir_dy[dir];
            if (nx >= 0 && nx < 7 && ny >= 0 && ny < 10 &&
                !visited[ny * 7 + nx])
                opts[nopts++] = dir;
        }
        if (nopts == 0) {
            sp--;
            continue;
        }
        {
            int r = (int)(rand16() & 3);
            if (r >= nopts) r -= nopts;
            if (r >= nopts) r = 0;
            dir = opts[r];
        }
        nx = cx + dir_dx[dir];
        ny = cy + dir_dy[dir];
        maze_map[(1 + cy * 2 + dir_dy[dir]) * MW +
                 (1 + cx * 2 + dir_dx[dir])] = 0;
        maze_map[(1 + ny * 2) * MW + (1 + nx * 2)] = 0;
        visited[ny * 7 + nx] = 1;
        stack[sp++] = (unsigned char)((ny << 3) | nx);
    }
    /* atalhos: remove muros entre dois corredores */
    for (i = 0; i < 8 + phase * 2; i++) {
        tx = 1 + (int)(rand16() & 15);
        ty = 1 + (int)(rand16() & 31);
        if (tx > 13 || ty > 19)
            continue;
        if (tile_at(tx, ty) == 0)
            continue;
        if (tile_at(tx - 1, ty) == 0 && tile_at(tx + 1, ty) == 0)
            maze_map[((ty << 4) - ty + tx)] = 0;
        else if (tile_at(tx, ty - 1) == 0 && tile_at(tx, ty + 1) == 0)
            maze_map[((ty << 4) - ty + tx)] = 0;
    }
}

/* sorteia um tile de chao livre longe da largada (1,19);
 * devolve o indice no mapa ou -1. Sem BFS: o labirinto e todo
 * conectado, qualquer tile de chao e alcancavel. */
static int rand_tile_far(int min_d)
{
    int i, tx, ty, tries, d;
    for (tries = 0; tries < 300; tries++) {
        tx = 1 + (int)(rand16() & 15);
        ty = 1 + (int)(rand16() & 31);
        if (tx > 13 || ty > 19)
            continue;
        i = ((ty << 4) - ty + tx);
        d = tx - 1;
        if (d < 0) d = -d;
        d += 19 - ty;
        if (maze_map[i] == 0 && item_map[i] == 0 && d > min_d)
            return i;
    }
    return -1;
}

static void place_items(void)
{
    int i, tx, ty, placed;
    item_map[1 * MW + 13] = 4;          /* porta, canto sup. direito */
    item_map[1 * MW + 1] = 3;           /* espadas nos outros cantos */
    item_map[19 * MW + 13] = 3;
    i = rand_tile_far(14);              /* chave bem longe */
    if (i >= 0) {
        item_map[i] = 2;
    } else {                            /* varredura de reserva */
        placed = 0;
        for (ty = 1; ty < 10 && !placed; ty++)
            for (tx = 1; tx < MW - 1 && !placed; tx++) {
                i = ((ty << 4) - ty + tx);
                if (maze_map[i] == 0 && item_map[i] == 0) {
                    item_map[i] = 2;
                    placed = 1;
                }
            }
    }
    gems_left = 14 + phase * 2;         /* gemas espalhadas */
    if (gems_left > 24)
        gems_left = 24;
    placed = 0;
    while (placed < gems_left) {
        i = rand_tile_far(5);
        if (i < 0)
            break;
        item_map[i] = 1;
        placed++;
    }
    gems_left = placed;
}

static void reset_positions(void)
{
    static const unsigned char spawn_tx[MAXMON] = {13, 7, 13, 1};
    static const unsigned char spawn_ty[MAXMON] = {19, 1, 9, 9};
    int i;
    player_x = tile_px_x(1);
    player_y = tile_px_y(19);
    player_dir = 0;
    want_dir = 0;
    power_timer = 0;
    for (i = 0; i < MAXMON; i++) {
        monster_x[i] = tile_px_x(spawn_tx[i]);
        monster_y[i] = tile_px_y(spawn_ty[i]);
        monster_dir[i] = 1;
        monster_acc[i] = 0;
        monster_wait[i] = 0;
    }
}

static void setup_phase(void)
{
    monster_count = phase + 1;
    if (monster_count > MAXMON)
        monster_count = MAXMON;
    gen_maze();
    place_items();
    has_key = 0;
    time_left = 100 - phase * 5;
    if (time_left < 60)
        time_left = 60;
    time_acc = 0;
    reset_positions();
    invuln = 60;
}

static void add_score(unsigned int pts)
{
    score += pts;
    if (score >= next_extra) {
        next_extra += 5000;
        if (lives < 5) {
            lives++;
            sfx_start(5);
        }
    }
}

static void freeze_frames(int frames)
{
    int i;
    for (i = 0; i < frames; i++) {
        sfx_tick(1, 0);
        frame_wait();
        frame_no++;
    }
}

/* um passo de 1 pixel do heroi, com virada so no alinhamento */
static void hero_step(void)
{
    int tx, ty;
    if (aligned(player_x, player_y)) {
        tx = px_tile_x(player_x);
        ty = px_tile_y(player_y);
        if (can_go(tx, ty, want_dir))
            player_dir = want_dir;
        if (!can_go(tx, ty, player_dir))
            return;
    }
    player_x += dir_dx[player_dir];
    player_y += dir_dy[player_dir];
}

/* decisao do monstro num cruzamento: caca (ou foge, com poder) */
static void monster_decide(int i)
{
    int tx = px_tile_x(monster_x[i]);
    int ty = px_tile_y(monster_y[i]);
    int ptx = px_tile_x(player_x);
    int pty = px_tile_y(player_y);
    int dir, best_dir, best_score, nopts;
    if ((rand16() & 3) == 0) {         /* um toque de acaso */
        int opts[4];
        nopts = 0;
        for (dir = 0; dir < 4; dir++)
            if (can_go(tx, ty, dir) && dir != dir_opp[monster_dir[i]])
                opts[nopts++] = dir;
        if (nopts > 0) {
            {
                int r = (int)(rand16() & 3);
                if (r >= nopts) r -= nopts;
                if (r >= nopts) r = 0;
                monster_dir[i] = opts[r];
            }
            return;
        }
    }
    best_dir = -1;
    best_score = power_timer > 0 ? -9999 : 9999;
    for (dir = 0; dir < 4; dir++) {
        int d;
        if (!can_go(tx, ty, dir))
            continue;
        if (dir == dir_opp[monster_dir[i]])
            continue;
        d = tx + dir_dx[dir] - ptx;
        if (d < 0) d = -d;
        {
            int e = ty + dir_dy[dir] - pty;
            if (e < 0) e = -e;
            d += e;
        }
        if (power_timer > 0) {
            if (d > best_score) {
                best_score = d;
                best_dir = dir;
            }
        } else if (d < best_score) {
            best_score = d;
            best_dir = dir;
        }
    }
    if (best_dir < 0)
        best_dir = dir_opp[monster_dir[i]];
    monster_dir[i] = best_dir;
}

static void monster_step(int i)
{
    if (aligned(monster_x[i], monster_y[i]))
        monster_decide(i);
    monster_x[i] += dir_dx[monster_dir[i]];
    monster_y[i] += dir_dy[monster_dir[i]];
}

/* coleta no tile do heroi; devolve 1 se saiu pela porta */
static int hero_collect(void)
{
    int tx, ty, item;
    if (!aligned(player_x, player_y))
        return 0;
    tx = px_tile_x(player_x);
    ty = px_tile_y(player_y);
    item = item_map[((ty << 4) - ty + tx)];
    if (item == 1) {
        item_map[((ty << 4) - ty + tx)] = 0;
        draw_tile(tx, ty);
        gems_left--;
        gems_collected++;
        add_score(50);
        sfx_start(1);
    } else if (item == 2) {
        item_map[((ty << 4) - ty + tx)] = 0;
        draw_tile(tx, ty);
        has_key = 1;
        add_score(200);
        sfx_start(4);
        draw_tile(13, 1);               /* porta abre (verde) */
        msg_state = -1;
    } else if (item == 3) {
        item_map[((ty << 4) - ty + tx)] = 0;
        draw_tile(tx, ty);
        power_timer = 270;
        add_score(100);
        sfx_start(4);
        msg_state = -1;
    } else if (item == 4 && has_key) {
        return 1;
    }
    return 0;
}

static int play_game(void)
{
    unsigned int last_tick = ticks;
    score = 0;
    lives = 3;
    phase = 1;
    gems_collected = 0;
    monsters_killed = 0;
    deaths = 0;
    won = 0;
    next_extra = 5000;
    rng_state = (unsigned int)(ticks | 1);
    game_state = 1;
    setup_phase();
    erase_entities();
    draw_maze();
    draw_entities();
    prev_input = 0xFFFF;
    for (;;) {
        int input = read_input();
        int dt, i, step, died, escaped;
        unsigned int now = ticks;
        dt = (int)(now - last_tick) / 12;
        last_tick = now;
        if (dt < 1) dt = 1;
        if (dt > 3) dt = 3;

        if (input & MOVE_RIGHT) want_dir = 0;
        else if (input & MOVE_LEFT) want_dir = 1;
        else if (input & MOVE_DOWN) want_dir = 2;
        else if (input & MOVE_UP) want_dir = 3;
        prev_input = input;

        erase_entities();

        escaped = hero_collect();
        for (step = 0; step < dt; step++) {
            hero_step();
            if (hero_collect())
                escaped = 1;
        }
        /* monstros: fracao de pixel por quadro, sobe por fase */
        for (i = 0; i < monster_count; i++) {
            if (monster_wait[i] > 0) {
                monster_wait[i] -= dt;
                continue;
            }
            monster_acc[i] += (5 + phase) * dt;
            while (monster_acc[i] >= 8) {
                monster_acc[i] -= 8;
                monster_step(i);
            }
        }
        if (power_timer > 0) {
            power_timer -= dt;
            if (power_timer <= 0) {
                power_timer = 0;
                msg_state = -1;
            }
        }
        if (invuln > 0)
            invuln -= dt;
        time_acc += dt;
        if (time_acc >= 30) {
            time_acc -= 30;
            if (time_left > 0)
                time_left--;
        }

        /* encontro com monstro */
        died = 0;
        if (time_left <= 0)
            died = 1;
        for (i = 0; i < monster_count; i++) {
            int dx, dy;
            if (monster_wait[i] > 0)
                continue;
            dx = player_x - monster_x[i];
            if (dx < 0) dx = -dx;
            dy = player_y - monster_y[i];
            if (dy < 0) dy = -dy;
            if (dx < 5 && dy < 5) {
                if (power_timer > 0) {
                    monsters_killed++;
                    add_score(200);
                    sfx_start(1);
                    monster_wait[i] = 150;
                    monster_x[i] = tile_px_x(7);
                    monster_y[i] = tile_px_y(1);
                } else if (invuln <= 0) {
                    died = 1;
                }
            }
        }

        draw_entities();
        draw_hud(0);
        draw_msg();

        if (escaped) {
            add_score((unsigned int)phase * 100 +
                      (unsigned int)time_left * 5);
            sfx_start(3);
            draw_hud(0);
            if (phase >= 5) {
                won = 1;
                game_state = 2;
                sound_off();
                return 0;
            }
            phase++;
            rect_fast(34, 88, 60, 26, COL_BLUE);
            rect_fast(36, 90, 56, 22, COL_GREEN);
            draw_text_c(94, "FASE", COL_YELLOW, 2);
            draw_num(80, 94, (unsigned int)phase, 2, COL_YELLOW);
            freeze_frames(55);
            setup_phase();
            erase_entities();
            draw_maze();
            draw_entities();
            last_tick = ticks;
            continue;
        }
        if (died) {
            deaths++;
            lives--;
            sfx_start(2);
            erase_entities();
            draw_monster(player_x, player_y, 0);
            rect_fast(player_x - 2, player_y - 2, 10, 2, COL_RED);
            rect_fast(player_x - 2, player_y + 6, 10, 2, COL_RED);
            draw_hud(0);
            freeze_frames(50);
            if (lives <= 0) {
                game_state = 2;
                sound_off();
                return 0;
            }
            if (time_left <= 0)
                time_left = 45;
            reset_positions();
            invuln = 90;
            erase_entities();
            draw_maze();
            draw_entities();
            last_tick = ticks;
            continue;
        }
        sfx_tick(dt, 0);
        frame_wait();
        frame_no++;
    }
}

/* ---------------- titulo e fim de jogo -------------------------- */
static void draw_banner_title(void)
{
    rect_fast(14, 66, 100, 62, COL_BLUE);
    rect_fast(16, 68, 96, 58, COL_GREEN);
    draw_text_c(72, "MAZES", COL_RED, 2);
    draw_text_c(70, "MAZES", COL_YELLOW, 2);
    draw_text_c(84, "E MONSTROS", COL_YELLOW, 1);
    draw_text_c(94, "PEGUE A CHAVE", COL_YELLOW, 1);
    draw_text_c(102, "E FUJA PELA PORTA", COL_YELLOW, 1);
    draw_text_c(112, "MARCELO COELHO SILVA", COL_YELLOW, 1);
}

static void title_screen(void)
{
    int input, prev = 0xFFFF;
    game_state = 0;
    score = 0; lives = 3; phase = 1;
    rng_state = 0xBEEF;
    setup_phase();
    invuln = 0;
    erase_entities();
    draw_maze();
    draw_entities();
    draw_banner_title();
    rect_fast(8, 184, 112, 7, COL_BLUE);
    draw_text_c(185, "M TECLADO - FOGO JOYSTICK", COL_YELLOW, 1);
    for (;;) {
        input = read_input();
        if ((input & MOVE_FIRE) && !(prev & MOVE_FIRE)) {
            control_joystick_mode = input_fire_joy && !input_fire_key;
            sound_off();
            return;
        }
        prev = input;
        frame_wait();
        frame_no++;
    }
}

static void game_over_screen(void)
{
    int input, prev = 0xFFFF;
    rect_fast(22, 76, 84, 54, COL_BLUE);
    rect_fast(24, 78, 80, 50, COL_GREEN);
    if (won) {
        draw_text_c(82, "VITORIA!", COL_RED, 1);
        draw_text_c(80, "VITORIA!", COL_YELLOW, 1);
    } else {
        draw_text_c(82, "FIM DE JOGO", COL_RED, 1);
        draw_text_c(80, "FIM DE JOGO", COL_YELLOW, 1);
    }
    draw_text(32, 94, "PONTOS", COL_YELLOW, 1);
    draw_num(64, 94, score, 5, COL_YELLOW);
    draw_text(32, 102, "FASE", COL_YELLOW, 1);
    draw_num(64, 102, (unsigned int)phase, 2, COL_YELLOW);
    draw_text(32, 110, "RECORDE", COL_YELLOW, 1);
    draw_num(64, 110, hi_score, 5, COL_YELLOW);
    draw_text_c(120, "FOGO VOLTA", COL_YELLOW, 1);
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
