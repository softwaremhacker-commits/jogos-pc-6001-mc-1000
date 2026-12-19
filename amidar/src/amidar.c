/*
 * AMIDAR MC-1000 - conversao homebrew para o CCE MC-1000
 * ------------------------------------------------------
 * Implementacao ORIGINAL, escrita do zero em C (z88dk, alvo
 * +mc1000), das regras publicamente descritas do classico de
 * pintar a grade (Amidar, Konami; versao NEC PC-6001): o gorila
 * (nas fases pares, o pintor) percorre as linhas de uma grade de
 * retangulos; ao fechar o contorno de um retangulo, ele e
 * pintado; pintar todos avanca a fase. Perseguidores patrulham
 * em rotas previsiveis (preferencia fixa de curva em cada
 * cruzamento) e um cacador escolhe, em cada cruzamento, o
 * caminho que mais aproxima do jogador. O pulo, limitado por
 * fase, faz os perseguidores inverterem o sentido e o cacador
 * fugir por alguns segundos. Nenhuma ROM foi baixada e nenhum
 * codigo, desenho ou som do original foi copiado: grade,
 * sprites e sons sao originais, para o hardware do MC-1000.
 * Sequencia 02 do conjunto "Jogos PC 6001 - MC 1000".
 * Credito: Preparado pelo Dr. Marcelo Coelho Silva, advogado
 * OAB-ES 28266.
 *
 * Motor reaproveitado dos portes anteriores (Freeway, H.E.R.O.,
 * Pitfall! MC-1000):
 *  - Modo de jogo do MC-1000: fita principal -subtype=gaming
 *    (TLOAD, origem 0x0100, entrada 0x0200), pagina de variaveis
 *    0x0100-0x01FF reinicializada na partida, placar espelhado em
 *    MC_SCOREA/MC_SCOREB e IRQ da ROM NAO encadeada.
 *  - MC6847 em CG6: 128x192, 4 cores, VRAM em 0x8000, porta
 *    0x80 = 0x98 (CSS=0: verde/amarelo/azul/vermelho). CSS=0 e o
 *    certo aqui: a grade pede verde (selva / tinta), amarelo
 *    (retangulo pintado / tela do pintor), azul (moldura e linha
 *    ja pintada) e vermelho (linha por pintar e perigo). O CSS=1
 *    (buff/ciano/magenta/laranja) tiraria o verde da selva e
 *    deixaria a grade magenta, sem o contraste pintado/por pintar.
 *  - Desenho incremental: a cena e desenhada uma vez por fase;
 *    dentro dela so as entidades que mudam sao apagadas
 *    (recompondo o fundo da grade sob a caixa do sprite, celula
 *    a celula) e redesenhadas, e so o segmento/retangulo que
 *    muda de estado e repintado.
 *  - AY-3-8910 direto, reg7 reescrito a cada varredura da matriz.
 *  - Joystick 1 em paralelo a linha Y1 (sobe=I, desce=Q,
 *    esquerda=Y, direita=1, fogo=9). Quem comeca escolhe o modo:
 *    fogo = joystick (Q desce); M/espaco = teclado (Q sobe,
 *    A desce, O/P lados, M/espaco pula). Sem isso Q geraria
 *    sobe+desce e cancelaria.
 *  - IRQ propria de 368 Hz so contando ticks; movimento
 *    compensado por dt (quadros decorridos, com teto).
 *
 * Controles: direcoes movem pela grade; fogo pula (inverte os
 * perseguidores), com numero limitado de pulos por fase.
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
#define NCOL        6           /* nos na horizontal */
#define NROW        8           /* nos na vertical */
#define RECTS_X     5
#define RECTS_Y     7
#define RECTS_TOTAL 35
#define MAX_ENEMIES 6
#define JUMPS_PER_LEVEL 3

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
    {'J', {7,1,1,5,2}}, {'L', {4,4,4,4,7}}, {'M', {5,7,7,5,5}},
    {'N', {5,7,7,7,5}}, {'O', {2,5,5,5,2}}, {'P', {6,5,6,4,4}},
    {'Q', {2,5,5,6,3}}, {'R', {6,5,6,5,5}}, {'S', {3,4,2,1,6}},
    {'T', {7,2,2,2,2}}, {'U', {5,5,5,5,7}}, {'V', {5,5,5,5,2}},
    {'Y', {5,5,2,2,2}}, {'-', {0,0,7,0,0}}, {'!', {2,2,2,0,2}},
    {':', {0,2,0,2,0}}, {'.', {0,0,0,0,2}},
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

static void draw_num(int x, int y, unsigned int value, int digits,
                     unsigned char c)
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
    input_fire_joy = 0;
    if (y1 & 0x20) input_fire_joy = 1;    /* fogo ou 9 */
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

/* espera o proximo quadro (~30 fps) e devolve quantos quadros
 * decorreram desde o anterior (1..3), para compensar o dt */
static int frame_wait(void)
{
    unsigned int guard = 0;
    int elapsed;
    next_frame += 12;
    elapsed = (int)(ticks - next_frame) / 12;
    if (elapsed > 2) {
        next_frame = ticks;
        return 3;
    }
    while ((int)(ticks - next_frame) < 0) {
        if (++guard > 20000U) {
            next_frame = ticks;
            break;
        }
    }
    if (elapsed < 0)
        return 1;
    return elapsed + 1;
}

/* ---------------- som (AY-3-8910) ----------------
 * Canal A: efeitos. Ruido no canal C: morte.
 * Mixer 0x5C: IOA saida (bit6=1), IOB entrada (bit7=0), tom A
 * ligado, tons B/C desligados, ruido so no C. A varredura da
 * matriz reescreve este mesmo valor no reg7. */
static int sfx_frames;
static int sfx_kind; /*1 pulo 2 retangulo 3 morte 4 fase 5 vida extra*/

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
    sfx_frames = (kind == 1) ? 12 : (kind == 2) ? 18 :
                 (kind == 3) ? 40 : (kind == 4) ? 60 : 36;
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
        ay_tone(0, 320 - sfx_frames * 18, 10);         /* pulo */
    } else if (sfx_kind == 2) {
        ay_tone(0, 191 - ((18 - sfx_frames) / 6) * 32, 11);
    } else if (sfx_kind == 3) {
        ay_tone(0, 100 + (40 - sfx_frames) * 14, 12);  /* morte */
        ay_noise(10, 8);
    } else if (sfx_kind == 4) {
        ay_tone(0, 255 - ((60 - sfx_frames) / 12) * 40, 11);
    } else {
        ay_tone(0, 160 - ((36 - sfx_frames) / 9) * 24, 11);
    }
}

/* ---------------- estado exposto (smoke test le pelo .map) ------- */
int player_x, player_y;         /* pixels */
int player_dir;
unsigned int score;
int lives;
int level;
int rects_filled;
int painted_edges;
int jumps_left;
int jump_timer;
int flee_timer;
int enemy_count;
int enemy0_dir;
int hunter_x, hunter_y;         /* pixels */
int deaths;
int redraw_request;
unsigned char edges_h[NROW * RECTS_X];  /* [linha*5+cx] */
unsigned char edges_v[RECTS_Y * NCOL];  /* [ry*6+col] */
unsigned char rect_filled_arr[RECTS_Y * RECTS_X]; /* [ry*5+cx] */

static unsigned int hi_score;
static int desired_dir;
static int invuln_timer;
static int intro_timer;
static int death_timer;
static int clear_timer;
static int frame_no;
static unsigned int next_extra_life;
/* segmento que o jogador esta percorrendo (pinta na metade) */
static int seg_dir, seg_is_h, seg_a, seg_b, seg_len, seg_pos, seg_painted;

/* grade: nos (pixels). Colunas quase regulares, ultima mais
 * estreita; linhas de 23-24 px. Retangulos: 5 x 7 = 35. */
static const int node_x[NCOL] = { 7, 31, 55, 79, 103, 121 };
static const int node_y[NROW] = { 22, 46, 70, 93, 117, 140, 164, 187 };

/* posicoes em quartos de pixel (x4) para velocidades fracionarias */
struct ent {
    int x4, y4;
    unsigned char dir;
    unsigned char speed;        /* quartos de pixel por quadro */
    unsigned char pref;         /* 0 prefere esquerda, 1 direita */
    unsigned char prev_x, prev_y, prev_h; /* caixa desenhada */
    unsigned char drawn;
    unsigned char node_col, node_row;     /* ultimo cruzamento */
    unsigned char next_col, next_row;     /* cruzamento de destino */
    unsigned char steps_left;   /* quartos de pixel ate o destino */
    unsigned char seg_len_q;    /* comprimento do segmento atual */
};
static struct ent player;
static struct ent enemies[MAX_ENEMIES];
static int hunter_idx;

static const signed char dir_dx_tab[9] = {0,1,-1,0,0,0,0,0,0};
static const signed char dir_dy_tab[9] = {0,0,0,0,1,0,0,0,-1};
static const unsigned char dir_opp_tab[9] = {0,2,1,0,8,0,0,0,4};
static const unsigned char dir_left_tab[9] = {0,8,4,0,1,0,0,0,2};
static const unsigned char dir_right_tab[9] = {0,4,8,0,2,0,0,0,1};
#define dir_dx(d) dir_dx_tab[d]
#define dir_dy(d) dir_dy_tab[d]
#define dir_opposite(d) dir_opp_tab[d]
#define dir_turn(d, left) ((left) ? dir_left_tab[d] : dir_right_tab[d])

static int dir_valid_at(int col, int row, int dir)
{
    if (dir == MOVE_RIGHT) return col < NCOL - 1;
    if (dir == MOVE_LEFT) return col > 0;
    if (dir == MOVE_DOWN) return row < NROW - 1;
    if (dir == MOVE_UP) return row > 0;
    return 0;
}

static void mirror_score(void)
{
    *(volatile unsigned char *)0x0123 =
        (unsigned char)(score / 100 > 255 ? 255 : score / 100);
    *(volatile unsigned char *)0x0124 =
        (unsigned char)(hi_score / 100 > 255 ? 255 : hi_score / 100);
}

static void add_score(unsigned int pts)
{
    score += pts;
    if (score >= next_extra_life) {
        next_extra_life += 8000;
        if (lives < 5) {
            lives++;
            sfx_start(5);
        }
    }
    mirror_score();
}

/* ---------------- desenho da grade ---------------- */
/* fases impares: selva (por pintar verde, pintado amarelo);
 * fases pares: pintor (tela amarela, tinta verde) */
static unsigned char interior_color(int filled)
{
    if (level & 1)
        return filled ? COL_YELLOW : COL_GREEN;
    return filled ? COL_GREEN : COL_YELLOW;
}

static void draw_rect_interior(int cx, int ry)
{
    rect_fast(node_x[cx] + 2, node_y[ry] + 2,
              node_x[cx + 1] - node_x[cx] - 3,
              node_y[ry + 1] - node_y[ry] - 3,
              interior_color(rect_filled_arr[(ry) * RECTS_X + (cx)]));
}

static void draw_edge_h(int row, int cx)
{
    if (edges_h[(row) * RECTS_X + (cx)])
        rect_fast(node_x[cx], node_y[row] - 1,
                  node_x[cx + 1] - node_x[cx] + 1, 3, COL_BLUE);
    else
        rect_fast(node_x[cx], node_y[row], node_x[cx + 1] - node_x[cx] + 1,
                  1, COL_RED);
}

static void draw_edge_v(int ry, int col)
{
    if (edges_v[(ry) * NCOL + (col)])
        rect_fast(node_x[col] - 1, node_y[ry], 3,
                  node_y[ry + 1] - node_y[ry] + 1, COL_BLUE);
    else
        rect_fast(node_x[col], node_y[ry], 1,
                  node_y[ry + 1] - node_y[ry] + 1, COL_RED);
}

static void draw_node(int col, int row)
{
    int painted = 0;
    if (col > 0 && edges_h[(row) * RECTS_X + (col - 1)]) painted = 1;
    if (col < NCOL - 1 && edges_h[(row) * RECTS_X + (col)]) painted = 1;
    if (row > 0 && edges_v[(row - 1) * NCOL + (col)]) painted = 1;
    if (row < NROW - 1 && edges_v[(row) * NCOL + (col)]) painted = 1;
    if (painted)
        rect_fast(node_x[col] - 1, node_y[row] - 1, 3, 3, COL_BLUE);
}

static int hud_score, hud_lives, hud_level, hud_jumps, hud_rects;

static void draw_hud(int force)
{
    int i;
    if (force) {
        rect_fast(0, 0, 128, HUD_H, COL_BLUE);
        rect_fast(0, HUD_H - 1, 128, 1, COL_GREEN);
        draw_text(2, 2, "PONTOS", COL_GREEN, 1);
        draw_text(2, 8, "FASE", COL_GREEN, 1);
        draw_text(66, 2, "VIDAS", COL_GREEN, 1);
        draw_text(66, 8, "PULOS", COL_GREEN, 1);
        hud_score = hud_lives = hud_level = hud_jumps = hud_rects = -1;
    }
    if ((int)score != hud_score) {
        hud_score = (int)score;
        rect_fast(28, 2, 24, 5, COL_BLUE);
        draw_num(28, 2, score, 6, COL_YELLOW);
        mirror_score();
    }
    if (level != hud_level) {
        hud_level = level;
        rect_fast(20, 8, 40, 5, COL_BLUE);
        draw_num(20, 8, (unsigned int)level, 2, COL_YELLOW);
        draw_text(30, 8, (level & 1) ? "GORILA" : "PINTOR", COL_YELLOW, 1);
    }
    if (lives != hud_lives) {
        hud_lives = lives;
        rect_fast(90, 1, 36, 6, COL_BLUE);
        for (i = 0; i < lives && i < 5; i++) {
            rect_fast(90 + i * 7, 2, 5, 2, COL_RED);
            rect_fast(91 + i * 7, 4, 3, 2, COL_YELLOW);
        }
    }
    if (jumps_left != hud_jumps || rects_filled != hud_rects) {
        hud_jumps = jumps_left;
        hud_rects = rects_filled;
        rect_fast(90, 8, 36, 5, COL_BLUE);
        for (i = 0; i < jumps_left && i < 5; i++)
            draw_text(90 + i * 7, 8, "J", COL_YELLOW, 1);
        draw_num(112, 8, (unsigned int)(RECTS_TOTAL - rects_filled), 2,
                 COL_GREEN);
    }
}

static void draw_scene(void)
{
    int cx, ry, col, row;
    rect_fast(0, HUD_H, 128, 192 - HUD_H, COL_BLUE);
    /* interiores: fundo uniforme + so os ja pintados */
    rect_fast(node_x[0], node_y[0], node_x[NCOL - 1] - node_x[0] + 1,
              node_y[NROW - 1] - node_y[0] + 1, interior_color(0));
    {
        unsigned char *p = rect_filled_arr;
        for (ry = 0; ry < RECTS_Y; ry++)
            for (cx = 0; cx < RECTS_X; cx++)
                if (*p++)
                    draw_rect_interior(cx, ry);
    }
    /* linhas por pintar: tracos continuos vermelhos */
    for (col = 0; col < NCOL; col++)
        rect_fast(node_x[col], node_y[0], 1,
                  node_y[NROW - 1] - node_y[0] + 1, COL_RED);
    for (row = 0; row < NROW; row++)
        rect_fast(node_x[0], node_y[row],
                  node_x[NCOL - 1] - node_x[0] + 1, 1, COL_RED);
    /* segmentos ja pintados por cima, em azul grosso */
    {
        unsigned char *p = edges_h;
        for (row = 0; row < NROW; row++)
            for (cx = 0; cx < RECTS_X; cx++)
                if (*p++)
                    draw_edge_h(row, cx);
        p = edges_v;
        for (ry = 0; ry < RECTS_Y; ry++)
            for (col = 0; col < NCOL; col++)
                if (*p++)
                    draw_edge_v(ry, col);
    }
    for (row = 0; row < NROW; row++)
        for (col = 0; col < NCOL; col++)
            draw_node(col, row);
    draw_hud(1);
    player.drawn = 0;
    for (col = 0; col < MAX_ENEMIES; col++)
        enemies[col].drawn = 0;
}

/* ---------------- sprites originais (bitmaps mascara+dados) --- */
/* gorila (fases impares) e pintor de chapeu (pares): corpo
 * vermelho, rosto amarelo; mascara verde de olhos vermelhos;
 * cacador de chifres vermelhos e rosto amarelo. Desenhos
 * originais, gerados dos blocos descritos no README. */
static const unsigned char spr_gorilla[] = { 0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x03,0x03,0xFF,0xFF,0xC0,0xC0,0x03,0x03,0xFF,0x55,0xC0,0xC0,0x03,0x03,0xFF,0x66,0xC0,0xC0,0x03,0x03,0xFF,0x55,0xC0,0xC0,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0x55,0xFF,0xFF,0xFF,0xFF,0xFF,0x55,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFA,0xC3,0x82,0xFF,0xAF,0x0F,0x0A,0xC3,0x82,0xF0,0xA0,0x0F,0x0A,0xC3,0x82,0xF0,0xA0 }; /* 12x14 wb=3 */
static const unsigned char spr_painter[] = { 0x03,0x00,0xFF,0x00,0xC0,0x00,0x03,0x00,0xFF,0x00,0xC0,0x00,0x3F,0x2A,0xFF,0xAA,0xFC,0xA8,0x3F,0x2B,0xFF,0xFF,0xFC,0xE8,0x03,0x03,0xFF,0x55,0xC0,0xC0,0x03,0x03,0xFF,0x66,0xC0,0xC0,0x03,0x03,0xFF,0x55,0xC0,0xC0,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0x55,0xFF,0xFF,0xFF,0xFF,0xFF,0x55,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFA,0xC3,0x82,0xFF,0xAF,0x0F,0x0A,0xC3,0x82,0xF0,0xA0,0x0F,0x0A,0xC3,0x82,0xF0,0xA0 }; /* 12x14 wb=3 */
static const unsigned char spr_patroller[] = { 0x0F,0x00,0xFF,0x00,0xF0,0x00,0x0F,0x00,0xFF,0x00,0xF0,0x00,0x0F,0x03,0xFF,0xC3,0xF0,0xC0,0x0F,0x03,0xFF,0xC3,0xF0,0xC0,0x0F,0x00,0xFF,0x14,0xF0,0x00,0x0F,0x00,0xFF,0x00,0xF0,0x00,0x3F,0x02,0xFF,0xAA,0xFC,0x80,0x3F,0x02,0xFF,0xAA,0xFC,0x80,0x3F,0x02,0xFF,0xAA,0xFC,0x80,0x3F,0x03,0xC3,0xC3,0xFC,0xC0,0x03,0x03,0xC3,0xC3,0xC0,0xC0,0x03,0x03,0xC3,0xC3,0xC0,0xC0 }; /* 12x12 wb=3 */
static const unsigned char spr_hunter[] = { 0x3C,0x3C,0x00,0x00,0x3C,0x3C,0x3F,0x3D,0xFF,0x55,0xFC,0x7C,0x3F,0x3D,0xFF,0x55,0xFC,0x7C,0x03,0x01,0xFF,0x96,0xC0,0x40,0x03,0x01,0xFF,0x7D,0xC0,0x40,0x03,0x01,0xFF,0x55,0xC0,0x40,0xFF,0x5F,0xFF,0xFF,0xFF,0xF5,0xFF,0x5F,0xFF,0xFF,0xFF,0xF5,0xFF,0x5F,0xFF,0xFF,0xFF,0xF5,0xFF,0x50,0xC3,0x00,0xFF,0x05,0x0F,0x00,0xC3,0x00,0xF0,0x00,0x0F,0x00,0xC3,0x00,0xF0,0x00 }; /* 12x12 wb=3 */
static void blit_sprite(int x, int y, int wb, int h,
                        const unsigned char *spr, int mirror);
#asm
; blit especializado: largura fixa de 3 bytes (12 px), sem espelho.
; wb/mirror ignorados (sempre 3/0 neste jogo).
_blit_sprite:
    push ix
    ld ix,0
    add ix,sp
    ld a,(ix+8)         ; h
    ld (bs_rows),a
    ld e,(ix+6)         ; spr
    ld d,(ix+7)
    ld l,(ix+12)        ; y
    ld h,0
    add hl,hl
    add hl,hl
    add hl,hl
    add hl,hl
    add hl,hl
    ld bc,$8000
    add hl,bc
    ld a,(ix+14)        ; x
    and 3
    add a,a
    ld (bs_shift),a
    ld a,(ix+14)
    srl a
    srl a
    add a,l
    ld l,a
    jr nc,bs_dstok
    inc h
bs_dstok:
    pop ix
bs_row:
    xor a
    ld (bs_pm),a
    ld (bs_pd),a
    ld a,3
    ld (bs_cols),a
bs_col:
    ld a,(de)
    ld (bs_m),a
    inc de
    ld a,(de)
    ld (bs_d),a
    inc de
    call bs_write_col
    ld a,(bs_m)
    ld (bs_pm),a
    ld a,(bs_d)
    ld (bs_pd),a
    ld a,(bs_cols)
    dec a
    ld (bs_cols),a
    jr nz,bs_col
    xor a
    ld (bs_m),a
    ld (bs_d),a
    call bs_write_col
    ld bc,28
    add hl,bc
    ld a,(bs_rows)
    dec a
    ld (bs_rows),a
    jr nz,bs_row
    ret
bs_write_col:
    ld a,(bs_shift)
    or a
    jr z,bs_noshift
    ld a,(bs_m)
    call bs_shr
    ld (bs_om),a
    ld a,(bs_pm)
    call bs_shl
    ld b,a
    ld a,(bs_om)
    or b
    ld (bs_om),a
    ld a,(bs_d)
    call bs_shr
    ld (bs_od),a
    ld a,(bs_pd)
    call bs_shl
    ld b,a
    ld a,(bs_od)
    or b
    ld (bs_od),a
    jr bs_wr
bs_noshift:
    ld a,(bs_m)
    ld (bs_om),a
    ld a,(bs_d)
    ld (bs_od),a
bs_wr:
    ld a,(bs_om)
    or a
    jr z,bs_skip
    cpl
    and (hl)
    ld b,a
    ld a,(bs_od)
    or b
    ld (hl),a
bs_skip:
    inc hl
    ret
bs_shr:                 ; a >>= bs_shift (2, 4 ou 6)
    ld b,a
    ld a,(bs_shift)
    cp 2
    jr z,bs_shr2
    cp 4
    jr z,bs_shr4
    ld a,b
    srl a
    srl a
    srl a
    srl a
    srl a
    srl a
    ret
bs_shr2:
    ld a,b
    srl a
    srl a
    ret
bs_shr4:
    ld a,b
    srl a
    srl a
    srl a
    srl a
    ret
bs_shl:                 ; a <<= 8-bs_shift (6, 4 ou 2)
    ld b,a
    ld a,(bs_shift)
    cp 2
    jr z,bs_shl6
    cp 4
    jr z,bs_shl4
    ld a,b
    sla a
    sla a
    ret
bs_shl6:
    ld a,b
    sla a
    sla a
    sla a
    sla a
    sla a
    sla a
    ret
bs_shl4:
    ld a,b
    sla a
    sla a
    sla a
    sla a
    ret
bs_rows: db 0
bs_cols: db 0
bs_shift: db 0
bs_m: db 0
bs_d: db 0
bs_pm: db 0
bs_pd: db 0
bs_om: db 0
bs_od: db 0
#endasm

/* save-under em duas fases: primeiro guarda o fundo sob TODOS
 * os sprites (a cena limpa, pois o quadro anterior ja apagou),
 * depois desenha todos. Restaurar devolve a cena exata mesmo
 * quando os sprites se sobrepoem, sem recompor a grade. A ordem
 * do quadro e apagar todos, mover/pintar, HUD e so entao
 * guardar+desenhar: a pintura nova entra no fundo guardado. */
static unsigned char under_player[56];          /* 4 bytes x 14 linhas */
static unsigned char under_enemy[MAX_ENEMIES][48]; /* 4 x 12 */

static void copy_under(int x, int y, int h, unsigned char *buf,
                       int restore);
#asm
_copy_under:
    push ix
    ld ix,0
    add ix,sp
    ld l,(ix+10)        ; y
    ld h,0
    add hl,hl
    add hl,hl
    add hl,hl
    add hl,hl
    add hl,hl
    ld de,$8000
    add hl,de
    ld a,(ix+12)        ; x
    srl a
    srl a
    add a,l
    ld l,a
    jr nc,cu_dstok
    inc h
cu_dstok:
    ld e,(ix+6)         ; buf
    ld d,(ix+7)
    ld a,(ix+8)         ; h
    ld (cu_rows),a
    ld a,(ix+4)         ; restore
    or a
    pop ix
    jr nz,cu_restore
cu_save_row:
    ldi
    ldi
    ldi
    ldi
    ld bc,28
    add hl,bc
    ld a,(cu_rows)
    dec a
    ld (cu_rows),a
    jr nz,cu_save_row
    ret
cu_restore:
    ex de,hl            ; hl=buf, de=VRAM
cu_res_row:
    ldi
    ldi
    ldi
    ldi
    ld a,e
    add a,28
    ld e,a
    jr nc,cu_res_ok
    inc d
cu_res_ok:
    ld a,(cu_rows)
    dec a
    ld (cu_rows),a
    jr nz,cu_res_row
    ret
cu_rows: db 0
#endasm

static void erase_entities(void)
{
    int i;
    if (player.drawn) {
        copy_under(player.prev_x, player.prev_y, player.prev_h,
                   under_player, 1);
        player.drawn = 0;
    }
    for (i = 0; i < enemy_count; i++)
        if (enemies[i].drawn) {
            copy_under(enemies[i].prev_x, enemies[i].prev_y,
                       enemies[i].prev_h, under_enemy[i], 1);
            enemies[i].drawn = 0;
        }
}

static void draw_entities(void)
{
    int i, lift;
    lift = 0;
    if (jump_timer > 0) {
        lift = jump_timer;
        if (lift > 12) lift = 24 - lift;
        lift = lift / 2;        /* sobe e desce, ate 6 px */
    }
    /* fase 1: guarda o fundo sob todos */
    for (i = 0; i < enemy_count; i++) {
        enemies[i].prev_x = enemies[i].x4 >> 2 - 6;
        enemies[i].prev_y = enemies[i].y4 >> 2 - 6;
        enemies[i].prev_h = 12;
        copy_under(enemies[i].prev_x, enemies[i].prev_y, 12,
                   under_enemy[i], 0);
    }
    player.prev_x = player.x4 >> 2 - 6;
    player.prev_y = player.y4 >> 2 - 8 - lift;
    player.prev_h = 14;
    copy_under(player.prev_x, player.prev_y, 14, under_player, 0);
    /* fase 2: desenha todos */
    for (i = 0; i < enemy_count; i++) {
        if (i == hunter_idx)
            blit_sprite(enemies[i].prev_x, enemies[i].prev_y, 3, 12,
                        spr_hunter, 0);
        else
            blit_sprite(enemies[i].prev_x, enemies[i].prev_y, 3, 12,
                        spr_patroller, 0);
        enemies[i].drawn = 1;
    }
    if (invuln_timer > 0 && (frame_no & 2))
        return;                 /* piscando apos renascer */
    blit_sprite(player.prev_x, player.prev_y, 3, 14,
                (level & 1) ? spr_gorilla : spr_painter, 0);
    player.drawn = 1;
}

/* ---------------- pintar segmentos e retangulos ---------------- */
static void check_rect(int cx, int ry)
{
    if (cx < 0 || cx >= RECTS_X || ry < 0 || ry >= RECTS_Y)
        return;
    if (rect_filled_arr[(ry) * RECTS_X + (cx)])
        return;
    if (edges_h[(ry) * RECTS_X + (cx)] && edges_h[(ry + 1) * RECTS_X + (cx)] &&
        edges_v[(ry) * NCOL + (cx)] && edges_v[(ry) * NCOL + (cx + 1)]) {
        rect_filled_arr[(ry) * RECTS_X + (cx)] = 1;
        rects_filled++;
        draw_rect_interior(cx, ry);
        /* redesenha as bordas sobre o interior novo */
        draw_edge_h(ry, cx);
        draw_edge_h(ry + 1, cx);
        draw_edge_v(ry, cx);
        draw_edge_v(ry, cx + 1);
        add_score(100);
        sfx_start(2);
        if (rects_filled >= RECTS_TOTAL)
            clear_timer = 90;
    }
}

static void paint_edge_h(int row, int cx)
{
    if (edges_h[(row) * RECTS_X + (cx)])
        return;
    edges_h[(row) * RECTS_X + (cx)] = 1;
    painted_edges++;
    draw_edge_h(row, cx);
    draw_node(cx, row);
    draw_node(cx + 1, row);
    add_score(10);
    check_rect(cx, row - 1);
    check_rect(cx, row);
}

static void paint_edge_v(int ry, int col)
{
    if (edges_v[(ry) * NCOL + (col)])
        return;
    edges_v[(ry) * NCOL + (col)] = 1;
    painted_edges++;
    draw_edge_v(ry, col);
    draw_node(col, ry);
    draw_node(col, ry + 1);
    add_score(10);
    check_rect(col - 1, ry);
    check_rect(col, ry);
}

/* ao sair de um cruzamento, registra o segmento; ao passar da
 * metade dele, o segmento e pintado */
static void seg_setup(int col, int row)
{
    seg_dir = player.dir;
    seg_painted = 0;
    if (seg_dir == MOVE_RIGHT || seg_dir == MOVE_LEFT) {
        seg_is_h = 1;
        seg_a = row;
        seg_b = col;
        if (seg_dir == MOVE_LEFT) seg_b = col - 1;
        seg_len = (node_x[seg_b + 1] - node_x[seg_b]) * 4;
        seg_pos = seg_dir == MOVE_RIGHT ? 0 : seg_len;
        if (edges_h[seg_a * RECTS_X + seg_b]) seg_painted = 1;
    } else if (seg_dir != 0) {
        seg_is_h = 0;
        seg_a = row;
        if (seg_dir == MOVE_UP) seg_a = row - 1;
        seg_b = col;
        seg_len = (node_y[seg_a + 1] - node_y[seg_a]) * 4;
        seg_pos = seg_dir == MOVE_DOWN ? 0 : seg_len;
        if (edges_v[seg_a * NCOL + seg_b]) seg_painted = 1;
    }
}

static void seg_advance(int dist)
{
    if (seg_dir == 0 || seg_painted)
        return;
    if (player.dir == seg_dir)
        seg_pos += dist;
    else
        seg_pos -= dist;
    if ((seg_dir == MOVE_RIGHT || seg_dir == MOVE_DOWN) ?
        seg_pos * 2 >= seg_len : seg_pos * 2 <= seg_len) {
        seg_painted = 1;
        if (seg_is_h)
            paint_edge_h(seg_a, seg_b);
        else
            paint_edge_v(seg_a, seg_b);
    }
}

/* ---------------- inteligencia dos perseguidores ---------------- */
/* patrulheiro: rota previsivel - em cada cruzamento prefere
 * sempre a mesma curva (esquerda ou direita, conforme o seu
 * tipo), depois seguir reto, depois a outra curva; so volta
 * se nao houver saida. O pulo inverte o sentido dele. */
static int patroller_choose(struct ent *e, int col, int row)
{
    int d;
    d = dir_turn(e->dir, e->pref == 0);
    if (dir_valid_at(col, row, d))
        return d;
    if (dir_valid_at(col, row, e->dir))
        return e->dir;
    d = dir_turn(e->dir, e->pref != 0);
    if (dir_valid_at(col, row, d))
        return d;
    return dir_opposite(e->dir);
}

/* cacador: em cada cruzamento escolhe a saida que mais aproxima
 * (ou, fugindo apos o pulo, a que mais afasta) do jogador,
 * sem inverter o sentido salvo se for a unica saida */
static int hunter_choose(struct ent *e, int col, int row)
{
    int dir, dist, best, best_dist, pcol, prow, d;
    pcol = (player.x4 >> 2 - 7) / 24;
    if (pcol < 0) pcol = 0;
    if (pcol > NCOL - 1) pcol = NCOL - 1;
    prow = (player.y4 >> 2 - 22) / 24;
    if (prow < 0) prow = 0;
    if (prow > NROW - 1) prow = NROW - 1;
    best = 0;
    best_dist = flee_timer > 0 ? -1 : 100;
    for (dir = 1; dir <= 8; dir <<= 1) {
        if (dir == dir_opposite(e->dir))
            continue;
        if (!dir_valid_at(col, row, dir))
            continue;
        d = col + dir_dx(dir) - pcol;
        dist = d < 0 ? -d : d;
        d = row + dir_dy(dir) - prow;
        dist += d < 0 ? -d : d;
        if (flee_timer > 0) {
            if (dist > best_dist) {
                best_dist = dist;
                best = dir;
            }
        } else if (dist < best_dist) {
            best_dist = dist;
            best = dir;
        }
    }
    if (best == 0)
        best = dir_opposite(e->dir);
    return best;
}

/* inverte o sentido no meio do segmento (pulo / tecla oposta) */
static void reverse_ent(struct ent *e)
{
    int t;
    if (e->steps_left <= 0)
        return;
    e->steps_left = e->seg_len_q - e->steps_left;
    t = e->node_col; e->node_col = e->next_col; e->next_col = t;
    t = e->node_row; e->node_row = e->next_row; e->next_row = t;
}

static void move_ent(struct ent *e, int is_player, int is_hunter)
{
    int remaining, dist, col, row;
    remaining = e->speed;
    while (remaining > 0) {
        if (e->steps_left <= 0) {
            col = e->node_col;
            row = e->node_row;
            if (is_player) {
                if (desired_dir != 0 &&
                    dir_valid_at(col, row, desired_dir))
                    e->dir = desired_dir;
                if (!dir_valid_at(col, row, e->dir))
                    e->dir = 0;
                seg_setup(col, row);
            } else if (is_hunter) {
                e->dir = hunter_choose(e, col, row);
            } else {
                e->dir = patroller_choose(e, col, row);
            }
            if (e->dir == 0)
                return;
            e->next_col = col + dir_dx(e->dir);
            e->next_row = row + dir_dy(e->dir);
            if (e->dir == MOVE_RIGHT || e->dir == MOVE_LEFT)
                e->seg_len_q =
                    (node_x[e->next_col] - node_x[col]) * 4;
            else
                e->seg_len_q =
                    (node_y[e->next_row] - node_y[row]) * 4;
            if (e->seg_len_q < 0)
                e->seg_len_q = -e->seg_len_q;
            e->steps_left = e->seg_len_q;
        }
        dist = remaining < e->steps_left ? remaining : e->steps_left;
        if (e->dir == MOVE_RIGHT)
            e->x4 += dist;
        else if (e->dir == MOVE_LEFT)
            e->x4 -= dist;
        else if (e->dir == MOVE_DOWN)
            e->y4 += dist;
        else
            e->y4 -= dist;
        e->steps_left -= dist;
        remaining -= dist;
        if (e->steps_left <= 0) {
            e->node_col = e->next_col;
            e->node_row = e->next_row;
        }
        if (is_player)
            seg_advance(dist);
    }
}

static void place_ent(struct ent *e, int col, int row, int dir, int speed,
                      int pref)
{
    e->x4 = node_x[col] * 4;
    e->y4 = node_y[row] * 4;
    e->dir = dir;
    e->speed = speed;
    e->pref = pref;
    e->drawn = 0;
    e->node_col = col;
    e->node_row = row;
    e->next_col = col;
    e->next_row = row;
    e->steps_left = 0;
    e->seg_len_q = 0;
}

static void reset_positions(void)
{
    int pat_speed, hunt_speed, i;
    pat_speed = 5;
    if (level >= 3) pat_speed = 6;
    hunt_speed = 6;
    if (level >= 5) hunt_speed = 7;
    place_ent(&player, 0, NROW - 1, 0, 8, 0);
    desired_dir = 0;
    player_dir = 0;
    seg_dir = 0;
    jump_timer = 0;
    flee_timer = 0;
    enemy_count = 3 + level;
    if (enemy_count > MAX_ENEMIES) enemy_count = MAX_ENEMIES;
    hunter_idx = enemy_count - 1;
    place_ent(&enemies[0], NCOL - 1, NROW - 1, MOVE_LEFT, pat_speed, 0);
    place_ent(&enemies[1], 0, 0, MOVE_RIGHT, pat_speed, 1);
    place_ent(&enemies[2], 3, 3, MOVE_UP, pat_speed, 0);
    if (enemy_count > 4)
        place_ent(&enemies[3], 2, 0, MOVE_DOWN, pat_speed, 1);
    if (enemy_count > 5)
        place_ent(&enemies[4], NCOL - 1, 3, MOVE_LEFT, pat_speed, 0);
    place_ent(&enemies[hunter_idx], NCOL - 1, 0, MOVE_LEFT, hunt_speed, 0);
    for (i = 0; i < enemy_count; i++)
        enemies[i].drawn = 0;
    player.drawn = 0;
}

static void start_level(void)
{
    memset(edges_h, 0, sizeof(edges_h));
    memset(edges_v, 0, sizeof(edges_v));
    memset(rect_filled_arr, 0, sizeof(rect_filled_arr));
    rects_filled = 0;
    painted_edges = 0;
    jumps_left = JUMPS_PER_LEVEL;
    clear_timer = 0;
    death_timer = 0;
    reset_positions();
    invuln_timer = 60;
    draw_scene();
    draw_entities();
    intro_timer = 30;
    rect_fast(0, 0, 128, HUD_H - 1, COL_RED);
    draw_text_c(4, (level & 1) ? "GORILA - PINTE TUDO!" :
                "PINTOR - PINTE TUDO!", COL_YELLOW, 1);
}

static void sync_exposed(void)
{
    player_x = player.x4 >> 2;
    player_y = player.y4 >> 2;
    player_dir = player.dir;
    enemy0_dir = enemy_count > 0 ? enemies[0].dir : 0;
    hunter_x = enemies[hunter_idx].x4 >> 2;
    hunter_y = enemies[hunter_idx].y4 >> 2;
}

static void do_jump(void)
{
    int i;
    if (jumps_left <= 0 || jump_timer > 0)
        return;
    jumps_left--;
    jump_timer = 24;
    flee_timer = 90;
    for (i = 0; i < enemy_count; i++) {
        reverse_ent(&enemies[i]);
        enemies[i].dir = dir_opposite(enemies[i].dir);
    }
    sfx_start(1);
}

static int play_game(void)
{
    int input, prev_input, dt, i, dx, dy;
    score = 0;
    lives = 3;
    level = 1;
    deaths = 0;
    next_extra_life = 8000;
    mirror_score();
    start_level();
    sync_exposed();
    prev_input = 0;
    frame_no = 0;
    for (;;) {
        dt = frame_wait();
        frame_no += dt;
        input = read_input();
        if (redraw_request) {
            redraw_request = 0;
            draw_scene();
            draw_entities();
        }
        if (intro_timer > 0) {
            intro_timer -= dt;
            if (intro_timer <= 0)
                draw_hud(1);
            prev_input = input;
            sfx_tick(dt);
            continue;
        }
        if (clear_timer > 0) {
            clear_timer -= dt;
            if (clear_timer <= 0) {
                add_score(500);
                add_score((unsigned int)jumps_left * 100);
                level++;
                sfx_start(4);
                start_level();
                sync_exposed();
            }
            prev_input = input;
            sfx_tick(dt);
            continue;
        }
        if (death_timer > 0) {
            death_timer -= dt;
            if (death_timer <= 0) {
                if (lives <= 0)
                    return 0;
                reset_positions();
                invuln_timer = 90;
                draw_scene();
                draw_entities();
                sync_exposed();
            }
            prev_input = input;
            sfx_tick(dt);
            continue;
        }
        /* direcao desejada: a tecla nova manda; senao mantem a
         * desejada enquanto segurada */
        {
            int dir, fresh;
            fresh = input & ~prev_input;
            for (dir = 1; dir <= 8; dir <<= 1)
                if (fresh & dir)
                    desired_dir = dir;
            if (desired_dir != 0 && (input & desired_dir) == 0) {
                desired_dir = 0;
                for (dir = 1; dir <= 8; dir <<= 1)
                    if (input & dir)
                        desired_dir = dir;
            }
        }
        if ((input & MOVE_FIRE) && !(prev_input & MOVE_FIRE))
            do_jump();
        prev_input = input;
        erase_entities();
        for (i = 0; i < dt; i++) {
            if (desired_dir != 0 &&
                desired_dir == dir_opposite(player.dir)) {
                reverse_ent(&player);
                player.dir = desired_dir;
            }
            move_ent(&player, 1, 0);
            if (clear_timer > 0)
                break;
            for (dx = 0; dx < enemy_count; dx++)
                move_ent(&enemies[dx], 0, dx == hunter_idx);
            if (jump_timer > 0) jump_timer--;
            if (flee_timer > 0) flee_timer--;
            if (invuln_timer > 0) invuln_timer--;
            /* colisao */
            if (jump_timer <= 0 && invuln_timer <= 0) {
                for (dx = 0; dx < enemy_count; dx++) {
                    int ex = enemies[dx].x4 >> 2 - player.x4 >> 2;
                    int ey = enemies[dx].y4 >> 2 - player.y4 >> 2;
                    if (ex < 0) ex = -ex;
                    if (ey < 0) ey = -ey;
                    if (ex < 7 && ey < 7) {
                        lives--;
                        deaths++;
                        death_timer = 60;
                        sfx_start(3);
                        break;
                    }
                }
            }
            if (death_timer > 0 || clear_timer > 0)
                break;
        }
        draw_hud(0);
        draw_entities();
        if (clear_timer > 0)
            draw_text_c(96, "FASE COMPLETA!", COL_RED, 1);
        if (death_timer > 0)
            draw_text_c(96, "PEGARAM VOCE!", COL_RED, 1);
        sync_exposed();
        sfx_tick(dt);
    }
}

/* ---------------- telas ---------------- */
static void title_screen(void)
{
    int input, prev, i, cx, ry;
    rect_fast(0, 0, 128, 192, COL_BLUE);
    /* grade decorativa */
    for (ry = 0; ry < 3; ry++)
        for (cx = 0; cx < 4; cx++)
            rect_fast(16 + cx * 24, 58 + ry * 22, 21, 19,
                      ((cx + ry) & 1) ? COL_YELLOW : COL_GREEN);
    for (i = 0; i < 5; i++)
        rect_fast(14 + i * 24, 56, 2, 68, COL_RED);
    for (i = 0; i < 4; i++)
        rect_fast(14, 56 + i * 22, 98, 2, COL_RED);
    draw_text_c(10, "AMIDAR", COL_YELLOW, 3);
    draw_text_c(34, "PINTE OS RETANGULOS", COL_GREEN, 1);
    blit_sprite(20, 82, 3, 14, spr_gorilla, 0);
    blit_sprite(56, 84, 3, 12, spr_patroller, 0);
    blit_sprite(92, 84, 3, 12, spr_hunter, 0);
    draw_text_c(132, "FECHE O CONTORNO E PINTE", COL_YELLOW, 1);
    draw_text_c(142, "FOGO PULA E INVERTE OS", COL_YELLOW, 1);
    draw_text_c(150, "PERSEGUIDORES", COL_YELLOW, 1);
    draw_text_c(164, "M COMECA TECLADO", COL_GREEN, 1);
    draw_text_c(174, "FOGO COMECA JOYSTICK", COL_GREEN, 1);
    if (hi_score > 0) {
        draw_text(34, 184, "RECORDE", COL_RED, 1);
        draw_num(66, 184, hi_score, 6, COL_RED);
    }
    sound_off();
    prev = read_input();
    for (;;) {
        input = read_input();
        if (input_fire_key && !prev)
            control_joystick_mode = 0;
        else if (input_fire_joy && !prev)
            control_joystick_mode = 1;
        else {
            prev = input & MOVE_FIRE;
            frame_wait();
            continue;
        }
        return;
    }
}

static void game_over_screen(void)
{
    int input, prev;
    rect_fast(0, 0, 128, 192, COL_BLUE);
    draw_text_c(40, "FIM DE JOGO", COL_RED, 2);
    draw_text_c(76, "PONTOS", COL_GREEN, 1);
    draw_num(52, 86, score, 6, COL_YELLOW);
    draw_text_c(104, "RECORDE", COL_GREEN, 1);
    draw_num(52, 114, hi_score, 6, COL_YELLOW);
    draw_text_c(140, "FASE", COL_GREEN, 1);
    draw_num(60, 150, (unsigned int)level, 2, COL_YELLOW);
    draw_text_c(170, "FOGO VOLTA", COL_GREEN, 1);
    sound_off();
    prev = read_input() & MOVE_FIRE;
    for (;;) {
        input = read_input() & MOVE_FIRE;
        if (input && !prev)
            return;
        prev = input;
        frame_wait();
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
    volatile unsigned char *page = (volatile unsigned char *)0x0100;
    memset((void *)page, 0xFF, 256); /* musica/shape/etc. desligados */
    *MC_PLAY = 0x01;
    *MC_PLAYMX = 0x01;
    *MC_HEAD = 0x00;
    *MC_RCRDPT = 0x010B;
    memset((void *)MC_RECORD, 0, 16);
    memset((void *)MC_KEY0, 0xFF, 4);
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
    level = 1;
    redraw_request = 0;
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
