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
/* ---------------------------------------------------------------
 * BATTLOT MC-1000 (PL48) - conversao homebrew para o CCE MC-1000
 * EXIGE ROM B + expansao PL48 (48 KB de RAM): o binario passa
 * dos 16 KB da maquina base de proposito, para caber o escopo.
 * Conjunto "PC 6001 - PL48 + MC 1000", pedido de Marcelo Coelho
 * Silva em 2026-12-18. Nao publicado ainda.
 *
 * Recriacao ORIGINAL, escrita do zero em C (z88dk, alvo
 * +mc1000), a partir da descricao publica do homebrew Battlot
 * (Inufuto, versao NEC PC-6001 de 32 KB): mover e atirar com o
 * tanque, destruir a base inimiga para vencer a fase e impedir
 * que a base aliada seja destruida - se ela cair 3 vezes, e
 * fim de jogo. Nenhuma ROM foi baixada e nenhum codigo, desenho
 * ou som do original foi copiado: arenas, sprites, sons e as
 * regras de detalhe (tipos de tanque, power-ups, pontuacao)
 * sao originais, feitos para o hardware do MC-1000 com PL48.
 * Credito: Preparado por Marcelo Coelho Silva.
 *
 * Motor reaproveitado dos portes provados (Freeway/H.E.R.O./
 * Canyon Climber MC-1000):
 *  - Modo de jogo do MC-1000: fita principal -subtype=gaming
 *    (TLOAD, origem 0x0100, entrada 0x0200), pagina de
 *    variaveis 0x0100-0x01FF reinicializada, placar espelhado
 *    em MC_SCOREA/MC_SCOREB, IRQ da ROM NAO encadeada.
 *  - MC6847 em CG6: 128x192, 4 cores, VRAM em 0x8000, porta
 *    0x80 = 0x98 (CSS=0: verde/amarelo/azul/vermelho). CSS=0 e
 *    o certo aqui: campo verde, agua e floresta azuis, tijolo
 *    e inimigos vermelhos, aco e tanque do jogador amarelos.
 *    O CSS=1 (buff/ciano/magenta/laranja) tiraria o verde do
 *    campo e o vermelho do perigo.
 *  - Memoria PL48: RAM 0x0000-0xBFFF, mas 0x8000-0x9FFF e a
 *    janela comutada da VRAM; codigo, dados e BSS ficam
 *    abaixo de 0x8000 (conferido no.map).
 *  - Desenho incremental: cena desenhada uma vez por fase;
 *    tanques, tiros e power-up com save-under, particulas
 *    apagadas redesenhando o tile, floresta redesenhada so
 *    sobre quem passa por ela. Nada de apagar a tela toda.
 *  - AY-3-8910 direto, reg7 reescrito a cada varredura da
 *    matriz; efeitos no canal A, linha de baixo no B, ruido
 *    no C.
 *  - Joystick 1 em paralelo a linha Y1 (sobe=I, desce=Q,
 *    esquerda=Y, direita=1, fogo=9). Quem comeca escolhe o
 *    modo: fogo = joystick (Q desce); M/espaco = teclado
 *    (Q sobe, A desce, O/P lados, M/espaco atira).
 *  - IRQ propria de 368 Hz so contando ticks; movimento
 *    compensado por dt.
 * --------------------------------------------------------------- */

static void plot(int x, int y, unsigned char c);
static void rect_fast(int x, int y, int w, int h, unsigned char c);

#define HUD_H       16
#define ARENA_Y     16
#define COLS        16
#define ROWS        22
#define NSTAGE      8
#define MAXE        6
#define MAXPB       3
#define MAXEB       10
#define MAXPART     24

#define T_EMPTY     0
#define T_BRICK     1
#define T_STEEL     2
#define T_WATER     3
#define T_FOREST    4
#define T_EBASE     5
#define T_ABASE     6

#define DIR_UP      0
#define DIR_RIGHT   1
#define DIR_DOWN    2
#define DIR_LEFT    3

/* estado exposto (smoke test le pelo.map) */
int player_x, player_y, player_dir, player_on;
int stage_no;                   /* 0..7 */
int level_no;                   /* volta pelas 8 fases = nivel+1 */
unsigned int score;
int base_lives;                 /* bases aliadas restantes (3) */
int ally_hp, enemy_hp;          /* integridade das bases */
int enemies_left;               /* cota restante da fase */
int enemies_alive;
int kills, deaths, stages_cleared, shots_fired;
int brick_broken, powerups_taken, bases_lost;
int game_state;                 /* 0 titulo 1 jogando 2 fim */
int difficulty;                 /* 1 facil 2 normal 3 dificil */
int invuln;
int enemy_x[MAXE], enemy_y[MAXE], enemy_on[MAXE];
int enemy_hp_tank[MAXE], enemy_type[MAXE];
int pb_on[MAXPB];
int eb_x[MAXEB], eb_y[MAXEB], eb_on[MAXEB], eb_dir[MAXEB];
int powerup_on, powerup_kind;

static unsigned int hi_score;
static int frame_no;
static int drawn_stage;
static int rng_state;
static unsigned char grid[COLS * ROWS];
static unsigned char bfs_dist[COLS * ROWS];
static int bfs_queue[COLS * ROWS];
static int player_cool, player_anim, respawn_timer;
static int shield_timer, rapid_timer, ring_timer;
static int spawn_timer, spawn_point, quota_total;
static int enemy_dir_[MAXE], enemy_cool[MAXE], enemy_think[MAXE];
static int enemy_acc[MAXE], enemy_inv[MAXE], enemy_target[MAXE];
static int pb_x[MAXPB], pb_y[MAXPB], pb_dir[MAXPB];
static int eb_speed[MAXEB];
static int part_x[MAXPART], part_y[MAXPART];
static int part_vx[MAXPART], part_vy[MAXPART];
static int part_life[MAXPART], part_col[MAXPART];
int powerup_x, powerup_y, powerup_timer;
static int drop_counter;
static unsigned char forest_list[64], water_list[64];
static int forest_count, water_count;
static int event_flag;          /* 1 fase vencida 2 base perdida */
static int bfs_cache_tx, bfs_cache_ty, bfs_cache_frame;
static int grid_dirty;
static int next_extra;
static int hud_cache[8];
static const int dir_dx[4] = {0, 1, 0, -1};
static const int dir_dy[4] = {-1, 0, 1, 0};

/* tipos inimigos: HP, velocidade (16avos de px/quadro), pontos,
 * cadencia base de tiro (quadros) */
static const unsigned char etype_hp[5]    = {1, 2, 4, 2, 2};
static const unsigned char etype_speed[5] = {13, 10, 7, 10, 11};
static const unsigned int  etype_score[5] = {100, 200, 400, 300, 300};
static const unsigned char etype_cool[5]  = {90, 80, 110, 55, 70};
static const char *etype_name[5] = {
    "BATEDOR", "PADRAO", "PESADO", "ATIRADOR", "ENGENHEIRO"
};

static const char *stage_name[NSTAGE] = {
    "CAMPO ABERTO", "FORTIM DUPLO", "MATA FECHADA", "RIO CRUZADO",
    "LABIRINTO", "BASTIAO DE ACO", "CANAL", "ULTIMA LINHA"
};
static const char *stage_hint[NSTAGE] = {
    "AVANCE E DESTRUA A BASE VERMELHA",
    "O ACO NAO QUEBRA - CONTORNE",
    "A FLORESTA ESCONDE OS TANQUES",
    "A AGUA BARRA TANQUE, NAO TIRO",
    "QUEBRE TIJOLO PARA ABRIR CAMINHO",
    "PESADOS GUARDAM O CENTRO",
    "USE A PONTE DO MEIO DO CANAL",
    "SEGURE A BASE A QUALQUER CUSTO"
};

/* arenas originais 16x22:. vazio # tijolo S aco ~ agua F mata
 * E base inimiga (cols 7-8, linhas 0-1), A base aliada
 * (cols 7-8, linhas 20-21), anel de tijolo em volta das duas */
static const char maps[NSTAGE][ROWS][COLS + 1] = {
{   "......#EE#......","......#EE#......","..##..####..##..",
    "..##........##..","....##.##.##....",".##....##....##.",
    ".##..F....F..##.","....F.####.F....","..#....##....#..",
    "..#..##..##..#..",".....#....#.....",".##..#.SS.#..##.",
    ".##....SS....##.","....##....##....","..F..##..##..F..",
    "..F....##....F..",".##..#....#..##.",".##..#.##.#..##.",
    "....##.##.##....","..##..####..##..","......#AA#......",
    "......#AA#......" },
{   "......#EE#......","......#EE#......",".##...####...##.",
    ".##..........##.","...SSSS..SSSS...","......#..#......",
    ".##...#FF#...##.",".##...#FF#...##.","....##....##....",
    "..#....##....#..","..#.##.##.##.#..","....#......#....",
    ".##.#.####.#.##.",".##...#..#...##.","....F.#..#.F....",
    "..##..#..#..##..","..##....##....##",".#....#....#..#.",
    "...##.#.##.#.##.",".##...####...##.","......#AA#......",
    "......#AA#......" },
{   "......#EE#......","......#EE#......","....#.####.#....",
    ".##.#......#.##.",".##.###..###.##.","....#..FF..#....",
    "..#.#.FFFF.#.#..","..#....FF....#..",".###.######.###.",
    ".....#....#.....","..S..#.##.#..S..","..S....##....S..",
    ".....#....#.....",".###.######.###.","..#....FF....#..",
    "..#.#.FFFF.#.#..","....#..FF..#....",".##.###..###.##.",
    ".##.#......#.##.","....#.####.#....","......#AA#......",
    "......#AA#......" },
{   "......#EE#......","......#EE#......","..#...####...#..",
    "..#..........#..","..#.~~~~~~~~.#..","..#....##....#..",
    ".##..#.##.#..##.",".....#....#.....",".##..#.SS.#..##.",
    ".##....SS....##.","....##....##....","..#....##....#..",
    "..#.##....##.#..",".....#.FF.#.....",".##..#.FF.#..##.",
    "..#....##....#..","..#.~~~~~~~~.#..","..#..........#..",
    "..#...#..#...#..","..#...####...#..","......#AA#......",
    "......#AA#......" },
{   "......#EE#......","......#EE#......",".#....####....#.",
    ".#.##......##.#.",".#..#..##..#..#.","....#..##..#....",
    ".##.#......#.##.",".##.###..###.##.","......#FF#......",
    "..##..#FF#..##..","..##....##....##",".#....#..#....#.",
    ".#.##.#..#.##.#.","....#......#....",".##.###..###.##.",
    ".##.#......#.##.","....#..##..#....",".#..#..##..#..#.",
    ".#.##......##.#.",".#....####....#.","......#AA#......",
    "......#AA#......" },
{   "......#EE#......","......#EE#......","....#.####.#....",
    "..##.#....#.##..","..##...##...##..",".#....#FF#....#.",
    ".#.##.#FF#.##.#.","....#......#....",".##.#.SSSS.#.##.",
    ".##...S..S...##.","......S..S......","..##..S..S..##..",
    "..##...SS...##..",".#....#..#....#.",".#.##.#..#.##.#.",
    "....#......#....","..##...##...##..","..##.#....#.##..",
    "....#......#....","....#.####.#....","......#AA#......",
    "......#AA#......" },
{   "......#EE#......","......#EE#......",".##...####...##.",
    ".##..........##.","....##.~~.##....","..#....~~....#..",
    "..#.F..~~..F.#..","....#.~~.#......",".##.#.~~.#.##...",
    ".##...~~...##...",".....#..#.......","..##.#..#.##....",
    "..##...~~...##..","....#..~~..#....",".#..F..~~..F..#.",
    ".#.....~~.....#.","....##.~~.##....","..#....~~....#..",
    "..#..........#..",".##...####...##.","......#AA#......",
    "......#AA#......" },
{   "......#EE#......","......#EE#......","..#...####...#..",
    ".###........###.",".#...##..##...#.","...#.#.FF.#.#...",
    "..#..#.FF.#..#..",".##..#....#..##.",".##.###SS###.##.",
    "......#..#......","..S...#..#...S..","..S...#..#...S..",
    "......#..#......",".##.###SS###.##.",".##..#....#..##.",
    "..#..#.FF.#..#..","...#.#.FF.#.#...",".#...##..##...#.",
    ".###........###.","..#...####...#..","......#AA#......",
    "......#AA#......" }
};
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

/* ---------------- som: efeitos A, baixo B, ruido C -------- */
static int sfx_kind;
static int music_step, music_timer, music_on;

static void sfx_start(int kind)
{
    sfx_kind = kind;
    if (kind == 1) sfx_frames = 6;        /* tiro */
    else if (kind == 2) sfx_frames = 8;   /* tijolo */
    else if (kind == 3) sfx_frames = 30;  /* explosao */
    else if (kind == 4) sfx_frames = 45;  /* tanque perdido */
    else if (kind == 5) sfx_frames = 20;  /* base atingida */
    else if (kind == 6) sfx_frames = 30;  /* power-up */
    else if (kind == 7) sfx_frames = 70;  /* fanfarra */
    else if (kind == 8) sfx_frames = 24;  /* alarme */
    else if (kind == 9) sfx_frames = 6;   /* aco */
    else sfx_frames = 12;                 /* nascimento */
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
        ay_tone(0, 180 + (6 - sfx_frames) * 60, 10);
        ay_noise(8, 6);
    } else if (sfx_kind == 2) {
        ay_noise(5, 11);
        ay_tone(0, 700, 8);
    } else if (sfx_kind == 3) {
        ay_noise(10 + (30 - sfx_frames) / 3, 13);
        ay_tone(0, 300 + (30 - sfx_frames) * 18, 10);
    } else if (sfx_kind == 4) {
        ay_noise(14, 12);
        ay_tone(0, 140 + (45 - sfx_frames) * 16, 12);
    } else if (sfx_kind == 5) {
        ay_noise(9, 13);
        ay_tone(0, 500 - sfx_frames * 12, 12);
    } else if (sfx_kind == 6) {
        ay_tone(0, 382 - ((30 - sfx_frames) / 6) * 48, 11);
    } else if (sfx_kind == 7) {
        ay_tone(0, 255 - ((70 - sfx_frames) / 14) * 36, 11);
    } else if (sfx_kind == 8) {
        if ((sfx_frames / 6) & 1)
            ay_tone(0, 160, 12);
        else
            ay_tone(0, 240, 12);
    } else if (sfx_kind == 9) {
        ay_tone(0, 90, 9);
    } else {
        ay_tone(0, 600 - sfx_frames * 30, 8);
    }
}

/* linha de baixo original (periodos AY, 0 = pausa) */
static const unsigned int bass_line[32] = {
    478, 0, 478, 0, 358, 0, 478, 0, 319, 0, 319, 0, 358, 0, 478, 0,
    478, 0, 478, 0, 358, 0, 478, 0, 268, 0, 319, 358, 478, 0, 0, 0
};
static const unsigned int bass_title[32] = {
    478, 0, 0, 358, 0, 0, 319, 0, 0, 358, 0, 0, 478, 0, 0, 0,
    478, 0, 0, 358, 0, 0, 268, 0, 0, 319, 0, 0, 478, 0, 0, 0
};

static void music_tick(int in_game)
{
    unsigned int period;
    if (!music_on) {
        ay_tone(1, 0, 0);
        return;
    }
    if (--music_timer > 0)
        return;
    music_timer = in_game ? 7 : 11;
    period = in_game ? bass_line[music_step & 31]
                     : bass_title[music_step & 31];
    music_step++;
    if (period)
        ay_tone(1, (int)period, in_game ? 7 : 6);
    else
        ay_tone(1, 0, 0);
}

/* ---------------- save-under (desenho incremental) -------- */
/* slots: 0 jogador, 1-6 inimigos, 7-9 tiros do jogador,
 * 10-19 tiros inimigos, 20 power-up. Cada slot guarda 4 bytes
 * por linha x 12 linhas da VRAM sob a entidade. */
#define NSAVE 21
#define SAVE_STRIDE 48
static unsigned char save_mem[NSAVE * SAVE_STRIDE];
static unsigned char save_bx[NSAVE], save_y[NSAVE];
static unsigned char save_h[NSAVE], save_on[NSAVE];

static void save_under(int slot, int x, int y, int h)
{
    int bx = x >> 2, r;
    unsigned char *dst = save_mem + slot * SAVE_STRIDE;
    const unsigned char *src;
    if (bx < 0) bx = 0;
    if (bx > 28) bx = 28;
    if (y < 0) y = 0;
    if (y + h > 192) h = 192 - y;
    if (h > 12) h = 12;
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
    const unsigned char *src = save_mem + slot * SAVE_STRIDE;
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

static void add_score(int points)
{
    score = (unsigned int)((int)score + points);
    if (score > 60000U)
        score = 60000U;
    if ((int)score >= next_extra) {
        next_extra += 10000;
        if (base_lives < 5) {
            base_lives++;
            sfx_start(6);
        }
    }
}

static void mirror_score(void)
{
    *(volatile unsigned char *)0x0123 =
        (unsigned char)(score / 100 > 255 ? 255 : score / 100);
    *(volatile unsigned char *)0x0124 =
        (unsigned char)(hi_score / 100 > 255 ? 255 : hi_score / 100);
}

static int tile_at(int tx, int ty)
{
    if (tx < 0 || tx >= COLS || ty < 0 || ty >= ROWS)
        return T_STEEL;
    return grid[ty * COLS + tx];
}

static int solid_tank(int t)
{
    if (t == T_BRICK || t == T_STEEL || t == T_WATER)
        return 1;
    if (t == T_EBASE || t == T_ABASE)
        return 1;
    return 0;
}

/* caixa 8x8 do tanque bate em tile solido? */
static int box_hits_wall(int x, int y)
{
    int tx, ty;
    if (x < 0 || x > 120 || y < ARENA_Y || y > 184)
        return 1;
    for (ty = (y - ARENA_Y) >> 3; ty <= (y + 7 - ARENA_Y) >> 3; ty++)
        for (tx = x >> 3; tx <= (x + 7) >> 3; tx++)
            if (solid_tank(tile_at(tx, ty)))
                return 1;
    return 0;
}

static int boxes_overlap(int x1, int y1, int w1, int h1,
                         int x2, int y2, int w2, int h2)
{
    if (x1 + w1 <= x2 || x2 + w2 <= x1)
        return 0;
    if (y1 + h1 <= y2 || y2 + h2 <= y1)
        return 0;
    return 1;
}

/* tanque (self = -1 jogador, 0..5 inimigo) pode ir para x,y? */
static int tank_blocked(int self, int x, int y)
{
    int i;
    if (box_hits_wall(x, y))
        return 1;
    if (self != -1 && player_on &&
        boxes_overlap(x, y, 8, 8, player_x, player_y, 8, 8))
        return 1;
    for (i = 0; i < MAXE; i++) {
        if (i == self || !enemy_on[i])
            continue;
        if (boxes_overlap(x, y, 8, 8, enemy_x[i], enemy_y[i], 8, 8))
            return 1;
    }
    return 0;
}

/* ---------------- desenho de tiles, bases e HUD ----------- */
/* padroes de tile 8x8 originais, 2 bytes por linha CG6:
 * escrita direta na VRAM (rapida; cena inteira sem custo) */
static const unsigned char tile_pat[7][16] = {
    {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0},                  /* vazio */
    {0xF7,0xDF,0xF7,0xDF,0x55,0x55,0x7D,0xF7,
     0x7D,0xF7,0x55,0x55,0xF7,0xDF,0xF7,0xDF},           /* tijolo */
    {0xAA,0xAA,0x95,0x56,0x99,0x66,0x94,0x16,
     0x94,0x16,0x99,0x66,0x95,0x56,0xAA,0xAA},           /* aco */
    {0xAA,0xAA,0x95,0xAA,0xAA,0xAA,0xAA,0x56,
     0xAA,0xAA,0x95,0xAA,0xAA,0xAA,0xAA,0xA2},           /* agua */
    {0xA8,0x2A,0xA0,0x0A,0x80,0x02,0x00,0x00,
     0x04,0x10,0x00,0x00,0xAB,0xEA,0xAB,0xEA},           /* mata */
    {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0},                  /* base E */
    {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0}                   /* base A */
};
static const unsigned char water_pat1[16] = {
    0xAA,0xAA,0xAA,0x56,0xAA,0xAA,0x95,0xAA,
    0xAA,0xAA,0xAA,0x56,0xAA,0xAA,0x8A,0xAA
};
static const unsigned char speck_pat[16] = {
    0,0,0,0x10,0,0,0x08,0,0,0,0,0,0,0,0,0
};

static void draw_tile(int tx, int ty)
{
    int t, r;
    const unsigned char *pat;
    unsigned char *dst;
    t = tile_at(tx, ty);
    if (t == T_EBASE || t == T_ABASE)
        return;                     /* draw_base desenha 16x16 */
    pat = &tile_pat[0][0] + (t << 4);
    if (t == T_WATER && ((frame_no >> 4) & 1))
        pat = water_pat1;
    if (t == T_EMPTY && (((tx * 7 + ty * 13) & 3) == 0))
        pat = speck_pat;
    dst = (unsigned char *)(0x8200 + (ty << 8) + tx * 2);
    for (r = 0; r < 8; r++, dst += 32) {
        dst[0] = pat[r * 2];
        dst[1] = pat[r * 2 + 1];
    }
}

static void draw_base(int enemy)
{
    int x = 56, y, hp, maxhp, body, accent, i;
    if (enemy) {
        y = ARENA_Y;
        hp = enemy_hp;
        maxhp = 5 + stage_no + (level_no - 1) * 2;
        body = COL_RED;
        accent = COL_YELLOW;
    } else {
        y = ARENA_Y + 20 * 8;
        hp = ally_hp;
        maxhp = 6;
        body = COL_YELLOW;
        accent = COL_BLUE;
    }
    rect_fast(x, y, 16, 16, body);
    rect_fast(x, y, 16, 2, accent);
    rect_fast(x, y + 14, 16, 2, accent);
    rect_fast(x, y, 2, 16, accent);
    rect_fast(x + 14, y, 2, 16, accent);
    /* estrela da base */
    rect_fast(x + 7, y + 3, 2, 10, accent);
    rect_fast(x + 3, y + 7, 10, 2, accent);
    rect_fast(x + 5, y + 5, 6, 6, enemy ? COL_BLUE : COL_GREEN);
    rect_fast(x + 7, y + 7, 2, 2, accent);
    /* rachaduras conforme o dano */
    if (hp * 2 <= maxhp) {
        for (i = 0; i < 6; i++)
            plot(x + 2 + i, y + 3 + i, COL_BLUE);
    }
    if (hp * 4 <= maxhp) {
        for (i = 0; i < 6; i++)
            plot(x + 13 - i, y + 4 + i, COL_BLUE);
        rect_fast(x + 4, y + 11, 8, 2, COL_BLUE);
    }
}

static void draw_hud(int force)
{
    int vals[8], i, changed;
    vals[0] = (int)score;
    vals[1] = stage_no;
    vals[2] = level_no;
    vals[3] = base_lives;
    vals[4] = ally_hp;
    vals[5] = enemy_hp;
    vals[6] = enemies_left + enemies_alive;
    vals[7] = difficulty;
    changed = force;
    for (i = 0; i < 8; i++)
        if (vals[i] != hud_cache[i])
            changed = 1;
    if (!changed)
        return;
    for (i = 0; i < 8; i++)
        hud_cache[i] = vals[i];
    rect_fast(0, 0, 128, HUD_H, COL_BLUE);
    draw_text(2, 1, "PTS", COL_GREEN, 1);
    draw_num(16, 1, score, 5, COL_YELLOW);
    draw_text(40, 1, "FASE", COL_GREEN, 1);
    draw_num(58, 1, (unsigned int)(stage_no + 1), 1, COL_YELLOW);
    draw_text(66, 1, "NIV", COL_GREEN, 1);
    draw_num(80, 1, (unsigned int)level_no, 1, COL_YELLOW);
    draw_text(88, 1, "BASES", COL_GREEN, 1);
    for (i = 0; i < base_lives && i < 5; i++)
        rect_fast(110 + i * 4, 1, 3, 5, COL_YELLOW);
    draw_text(2, 9, "ALIADA", COL_GREEN, 1);
    rect_fast(28, 9, 30, 5, COL_RED);
    if (ally_hp > 0)
        rect_fast(28, 9, ally_hp * 5, 5, COL_YELLOW);
    draw_text(62, 9, "INIM", COL_GREEN, 1);
    rect_fast(80, 9, 24, 5, COL_GREEN);
    {
        int maxhp = 5 + stage_no + (level_no - 1) * 2;
        int w = maxhp > 0 ? enemy_hp * 24 / maxhp : 0;
        if (w > 24) w = 24;
        if (w > 0)
            rect_fast(80, 9, w, 5, COL_RED);
    }
    draw_text(106, 9, "TQ", COL_GREEN, 1);
    draw_num(116, 9, (unsigned int)(enemies_left + enemies_alive),
             2, COL_YELLOW);
    mirror_score();
}

static void draw_scene(void)
{
    int tx, ty;
    rect_fast(0, ARENA_Y, 128, 176, COL_GREEN);
    for (ty = 0; ty < ROWS; ty++)
        for (tx = 0; tx < COLS; tx++)
            if (grid[(ty << 4) + tx] != T_EMPTY)
                draw_tile(tx, ty);
    draw_base(1);
    draw_base(0);
    draw_hud(1);
}

/* tanque 8x8 original desenhado por retangulos */
static void draw_tank(int x, int y, int dir, int body, int accent,
                      int anim, int heavy)
{
    int i;
    /* esteiras */
    if (dir == DIR_UP || dir == DIR_DOWN) {
        rect_fast(x, y, 2, 8, COL_BLUE);
        rect_fast(x + 6, y, 2, 8, COL_BLUE);
        for (i = 0; i < 4; i++) {
            plot(x + (anim & 1), y + i * 2, accent);
            plot(x + 6 + (anim & 1), y + i * 2, accent);
        }
        rect_fast(x + 2, y + 1, 4, 6, body);
        rect_fast(x + 3, y + 3, 2, 2, accent);
        if (dir == DIR_UP)
            rect_fast(x + 3, y - 2, 2, 3, accent);
        else
            rect_fast(x + 3, y + 7, 2, 3, accent);
    } else {
        rect_fast(x, y, 8, 2, COL_BLUE);
        rect_fast(x, y + 6, 8, 2, COL_BLUE);
        for (i = 0; i < 4; i++) {
            plot(x + i * 2, y + (anim & 1), accent);
            plot(x + i * 2, y + 6 + (anim & 1), accent);
        }
        rect_fast(x + 1, y + 2, 6, 4, body);
        rect_fast(x + 3, y + 3, 2, 2, accent);
        if (dir == DIR_LEFT)
            rect_fast(x - 2, y + 3, 3, 2, accent);
        else
            rect_fast(x + 7, y + 3, 3, 2, accent);
    }
    if (heavy) {
        plot(x + 1, y + 1, COL_YELLOW);
        plot(x + 6, y + 1, COL_YELLOW);
        plot(x + 1, y + 6, COL_YELLOW);
        plot(x + 6, y + 6, COL_YELLOW);
    }
}

static void erase_entities(void)
{
    int i;
    restore_under(20);
    for (i = MAXEB - 1; i >= 0; i--)
        restore_under(10 + i);
    for (i = MAXPB - 1; i >= 0; i--)
        restore_under(7 + i);
    for (i = MAXE - 1; i >= 0; i--)
        restore_under(1 + i);
    restore_under(0);
}

static void draw_entities(void)
{
    int i, tx, ty;
    if (powerup_on) {
        static const char pu_letter[5] = {'R', 'E', 'D', 'B', 'A'};
        char buf[2];
        save_under(20, powerup_x, powerup_y, 8);
        rect_fast(powerup_x, powerup_y, 8, 8,
                  (frame_no >> 3) & 1 ? COL_YELLOW : COL_RED);
        rect_fast(powerup_x + 1, powerup_y + 1, 6, 6, COL_BLUE);
        buf[0] = pu_letter[powerup_kind];
        buf[1] = 0;
        draw_text(powerup_x + 2, powerup_y + 1, buf, COL_YELLOW, 1);
    }
    for (i = 0; i < MAXE; i++) {
        if (!enemy_on[i])
            continue;
        save_under(1 + i, enemy_x[i] - 2, enemy_y[i] - 2, 12);
        if (enemy_inv[i] > 0 && ((frame_no >> 2) & 1))
            continue;               /* piscando ao nascer */
        draw_tank(enemy_x[i], enemy_y[i], enemy_dir_[i],
                  enemy_type[i] == 2 ? COL_YELLOW : COL_RED,
                  enemy_type[i] == 3 ? COL_GREEN : COL_YELLOW,
                  (frame_no >> 2) + i, enemy_type[i] == 2);
        if (enemy_hp_tank[i] == 1 && etype_hp[enemy_type[i]] > 1)
            plot(enemy_x[i] + 3, enemy_y[i] + 3, COL_BLUE);
    }
    if (player_on) {
        save_under(0, player_x - 2, player_y - 2, 12);
        if (!(invuln > 0 && ((frame_no >> 2) & 1))) {
            draw_tank(player_x, player_y, player_dir,
                      COL_YELLOW, COL_GREEN, player_anim, 0);
            if (shield_timer > 0) {
                rect_fast(player_x - 2, player_y - 2, 12, 1,
                          COL_GREEN);
                rect_fast(player_x - 2, player_y + 9, 12, 1,
                          COL_GREEN);
            }
        }
    }
    for (i = 0; i < MAXPB; i++) {
        if (!pb_on[i])
            continue;
        save_under(7 + i, pb_x[i], pb_y[i], 3);
        rect_fast(pb_x[i], pb_y[i], 2, 2, COL_YELLOW);
    }
    for (i = 0; i < MAXEB; i++) {
        if (!eb_on[i])
            continue;
        save_under(10 + i, eb_x[i], eb_y[i], 3);
        rect_fast(eb_x[i], eb_y[i], 2, 2, COL_RED);
    }
    /* floresta por cima de quem passa por ela (so os tiles
     * de floresta da fase, lista montada no setup) */
    for (i = 0; i < forest_count; i++) {
        int fx = (forest_list[i] & 15) * 8;
        int fy = ARENA_Y + (forest_list[i] >> 4) * 8;
        int k, over;
        over = 0;
        if (player_on &&
            boxes_overlap(fx, fy, 8, 8,
                          player_x - 2, player_y - 2, 12, 12))
            over = 1;
        if (!over) {
            for (k = 0; k < MAXE; k++)
                if (enemy_on[k] &&
                    boxes_overlap(fx, fy, 8, 8,
                                  enemy_x[k] - 2, enemy_y[k] - 2,
                                  12, 12)) {
                    over = 1;
                    break;
                }
        }
        if (over)
            draw_tile(forest_list[i] & 15, forest_list[i] >> 4);
    }
}

/* particulas: apagadas redesenhando o tile sob cada uma */
static void erase_particles(void)
{
    int i, tx, ty;
    for (i = 0; i < MAXPART; i++) {
        if (part_life[i] <= 0)
            continue;
        tx = part_x[i] >> 3;
        ty = (part_y[i] - ARENA_Y) >> 3;
        if (tx >= 0 && tx < COLS && ty >= 0 && ty < ROWS) {
            if (tile_at(tx, ty) == T_EBASE)
                draw_base(1);
            else if (tile_at(tx, ty) == T_ABASE)
                draw_base(0);
            else
                draw_tile(tx, ty);
        }
    }
}

static void spawn_explosion(int cx, int cy, int big)
{
    int i, n;
    n = big ? 16 : 8;
    for (i = 0; i < MAXPART && n > 0; i++) {
        if (part_life[i] > 0)
            continue;
        part_x[i] = cx;
        part_y[i] = cy;
        part_vx[i] = rnd(5) - 2;
        part_vy[i] = rnd(5) - 2;
        if (part_vx[i] == 0 && part_vy[i] == 0)
            part_vx[i] = 1;
        part_life[i] = 10 + rnd(14);
        part_col[i] = rnd(3) == 0 ? COL_RED : COL_YELLOW;
        n--;
    }
}

static void update_particles(void)
{
    int i;
    for (i = 0; i < MAXPART; i++) {
        if (part_life[i] <= 0)
            continue;
        part_life[i]--;
        part_x[i] += part_vx[i];
        part_y[i] += part_vy[i];
        if (part_x[i] < 0) part_x[i] = 0;
        if (part_x[i] > 127) part_x[i] = 127;
        if (part_y[i] < ARENA_Y) part_y[i] = ARENA_Y;
        if (part_y[i] > 191) part_y[i] = 191;
    }
}

static void draw_particles(void)
{
    int i;
    for (i = 0; i < MAXPART; i++)
        if (part_life[i] > 0)
            rect_fast(part_x[i], part_y[i], 2, 2, part_col[i]);
}

/* ---------------- fase, nascimento e IA ------------------- */
static void setup_stage(void)
{
    int tx, ty, i;
    char c;
    for (ty = 0; ty < ROWS; ty++) {
        const char *row = maps[stage_no][ty];
        for (tx = 0; tx < COLS; tx++) {
            c = row[tx];
            if (c == '#') grid[ty * COLS + tx] = T_BRICK;
            else if (c == 'S') grid[ty * COLS + tx] = T_STEEL;
            else if (c == '~') grid[ty * COLS + tx] = T_WATER;
            else if (c == 'F') grid[ty * COLS + tx] = T_FOREST;
            else if (c == 'E') grid[ty * COLS + tx] = T_EBASE;
            else if (c == 'A') grid[ty * COLS + tx] = T_ABASE;
            else grid[ty * COLS + tx] = T_EMPTY;
        }
    }
    enemy_hp = 5 + stage_no + (level_no - 1) * 2;
    ally_hp = 6;
    quota_total = 8 + stage_no + (level_no - 1) * 2 +
                  (difficulty - 1) * 2;
    enemies_left = quota_total;
    enemies_alive = 0;
    spawn_timer = 30;
    spawn_point = 0;
    drop_counter = 0;
    player_x = 32;
    player_y = ARENA_Y + 20 * 8;
    player_dir = DIR_UP;
    player_on = 1;
    player_cool = 0;
    respawn_timer = 0;
    invuln = 90;
    shield_timer = 0;
    rapid_timer = 0;
    ring_timer = 0;
    powerup_on = 0;
    event_flag = 0;
    for (i = 0; i < MAXE; i++) enemy_on[i] = 0;
    for (i = 0; i < MAXPB; i++) pb_on[i] = 0;
    for (i = 0; i < MAXEB; i++) eb_on[i] = 0;
    for (i = 0; i < MAXPART; i++) part_life[i] = 0;
    for (i = 0; i < NSAVE; i++) save_on[i] = 0;
    forest_count = 0;
    water_count = 0;
    for (i = 0; i < COLS * ROWS; i++) {
        if (grid[i] == T_FOREST && forest_count < 64)
            forest_list[forest_count++] = (unsigned char)i;
        if (grid[i] == T_WATER && water_count < 64)
            water_list[water_count++] = (unsigned char)i;
    }
    grid_dirty = 1;
    bfs_cache_tx = -1;
    drawn_stage = stage_no;
    draw_scene();
}

static int concurrent_max(void)
{
    int n = 2 + difficulty + stage_no / 3 + (level_no - 1);
    if (n > MAXE) n = MAXE;
    return n;
}

static const unsigned char spawn_xy[4][2] = {
    {0, 0}, {15, 0}, {3, 0}, {12, 0}
};

static void spawn_enemy(void)
{
    int i, k, type, idx;
    if (enemies_left <= 0 || enemies_alive >= concurrent_max())
        return;
    for (i = 0; i < MAXE; i++)
        if (!enemy_on[i])
            break;
    if (i >= MAXE)
        return;
    for (k = 0; k < 4; k++) {
        int sx = spawn_xy[spawn_point][0] * 8;
        int sy = ARENA_Y + spawn_xy[spawn_point][1] * 8;
        spawn_point = (spawn_point + 1) & 3;
        if (!tank_blocked(i, sx, sy)) {
            enemy_x[i] = sx;
            enemy_y[i] = sy;
            break;
        }
        if (k == 3)
            return;
    }
    idx = quota_total - enemies_left;
    type = 1;
    if (idx % 7 == 6 && stage_no >= 1)
        type = 2;                   /* pesado */
    else if (idx % 5 == 4 && stage_no >= 2)
        type = 3;                   /* atirador */
    else if (idx % 4 == 3 && stage_no >= 3)
        type = 4;                   /* engenheiro */
    else if (idx % 3 == 2)
        type = 0;                   /* batedor */
    enemy_type[i] = type;
    enemy_hp_tank[i] = etype_hp[type];
    if (difficulty == 3 && type == 2)
        enemy_hp_tank[i]++;
    enemy_dir_[i] = DIR_DOWN;
    enemy_cool[i] = 50 + rnd(50);
    enemy_think[i] = rnd(20);
    enemy_acc[i] = 0;
    enemy_inv[i] = 45;
    enemy_target[i] = (type == 4 || rnd(10) < 7) ? 0 : 1;
    enemy_on[i] = 1;
    enemies_left--;
    enemies_alive++;
    sfx_start(10);
}

/* BFS a partir do alvo: distancia por tile (tijolo e
 * atravessavel no plano - o tanque atira para abrir caminho;
 * aco, agua e bases barram). */
static void bfs_from(int tx, int ty)
{
    int i, head, tail, idx, cx, cy, nidx, d;
    unsigned char nd;
    if (tx == bfs_cache_tx && ty == bfs_cache_ty &&
        frame_no - bfs_cache_frame < 60)
        return;                     /* reusa o mapa de distancias */
    bfs_cache_tx = tx;
    bfs_cache_ty = ty;
    bfs_cache_frame = frame_no;
    grid_dirty = 0;
    for (i = 0; i < COLS * ROWS; i++)
        bfs_dist[i] = 255;
    if (tx < 0 || tx >= COLS || ty < 0 || ty >= ROWS)
        return;
    head = 0;
    tail = 0;
    idx = (ty << 4) + tx;
    bfs_queue[tail++] = idx;
    bfs_dist[idx] = 0;
    while (head < tail) {
        idx = bfs_queue[head++];
        cx = idx & 15;
        cy = idx >> 4;
        nd = (unsigned char)(bfs_dist[idx] + 1);
        if (cy > 0) {
            nidx = idx - 16;
            if (bfs_dist[nidx] == 255) {
                d = grid[nidx];
                if (d != T_STEEL && d != T_WATER &&
                    d != T_EBASE && d != T_ABASE) {
                    bfs_dist[nidx] = nd;
                    bfs_queue[tail++] = nidx;
                }
            }
        }
        if (cy < ROWS - 1) {
            nidx = idx + 16;
            if (bfs_dist[nidx] == 255) {
                d = grid[nidx];
                if (d != T_STEEL && d != T_WATER &&
                    d != T_EBASE && d != T_ABASE) {
                    bfs_dist[nidx] = nd;
                    bfs_queue[tail++] = nidx;
                }
            }
        }
        if (cx > 0) {
            nidx = idx - 1;
            if (bfs_dist[nidx] == 255) {
                d = grid[nidx];
                if (d != T_STEEL && d != T_WATER &&
                    d != T_EBASE && d != T_ABASE) {
                    bfs_dist[nidx] = nd;
                    bfs_queue[tail++] = nidx;
                }
            }
        }
        if (cx < COLS - 1) {
            nidx = idx + 1;
            if (bfs_dist[nidx] == 255) {
                d = grid[nidx];
                if (d != T_STEEL && d != T_WATER &&
                    d != T_EBASE && d != T_ABASE) {
                    bfs_dist[nidx] = nd;
                    bfs_queue[tail++] = nidx;
                }
            }
        }
    }
}

static int enemy_choose_dir(int i)
{
    int tx, ty, d, best_dir, best_dist, nx, ny;
    if (enemy_target[i] == 1 && player_on)
        bfs_from((player_x + 4) >> 3,
                 (player_y + 4 - ARENA_Y) >> 3);
    else
        bfs_from(7, 19);            /* frente da base aliada */
    tx = (enemy_x[i] + 4) >> 3;
    ty = (enemy_y[i] + 4 - ARENA_Y) >> 3;
    best_dir = enemy_dir_[i];
    best_dist = 255;
    for (d = 0; d < 4; d++) {
        nx = tx + dir_dx[d];
        ny = ty + dir_dy[d];
        if (nx < 0 || nx >= COLS || ny < 0 || ny >= ROWS)
            continue;
        if (bfs_dist[ny * COLS + nx] < best_dist) {
            best_dist = bfs_dist[ny * COLS + nx];
            best_dir = d;
        }
    }
    if (best_dist == 255)
        return rnd(4);
    /* um pouco de imprevisibilidade */
    if (rnd(12) == 0)
        return rnd(4);
    return best_dir;
}

static int line_of_sight(int i)
{
    int cx, cy;
    cx = enemy_x[i] + 4;
    cy = enemy_y[i] + 4;
    if (player_on) {
        if (enemy_dir_[i] == DIR_UP && player_y < enemy_y[i] &&
            player_x + 8 > cx - 2 && player_x < cx + 2)
            return 1;
        if (enemy_dir_[i] == DIR_DOWN && player_y > enemy_y[i] &&
            player_x + 8 > cx - 2 && player_x < cx + 2)
            return 1;
        if (enemy_dir_[i] == DIR_LEFT && player_x < enemy_x[i] &&
            player_y + 8 > cy - 2 && player_y < cy + 2)
            return 1;
        if (enemy_dir_[i] == DIR_RIGHT && player_x > enemy_x[i] &&
            player_y + 8 > cy - 2 && player_y < cy + 2)
            return 1;
    }
    /* base aliada na mira (centro x=64, y=184) */
    if (enemy_dir_[i] == DIR_DOWN && cx >= 54 && cx <= 74 &&
        enemy_y[i] < ARENA_Y + 20 * 8)
        return 1;
    if (enemy_dir_[i] == DIR_LEFT && cy >= ARENA_Y + 20 * 8 &&
        enemy_x[i] > 72)
        return 1;
    if (enemy_dir_[i] == DIR_RIGHT && cy >= ARENA_Y + 20 * 8 &&
        enemy_x[i] < 48)
        return 1;
    return 0;
}

static void enemy_fire(int i)
{
    int b;
    for (b = 0; b < MAXEB; b++)
        if (!eb_on[b])
            break;
    if (b >= MAXEB)
        return;
    eb_dir[b] = enemy_dir_[i];
    eb_x[b] = enemy_x[i] + 3 + dir_dx[eb_dir[b]] * 6;
    eb_y[b] = enemy_y[i] + 3 + dir_dy[eb_dir[b]] * 6;
    eb_speed[b] = enemy_type[i] == 3 ? 3 : 2;
    eb_on[b] = 1;
    enemy_cool[i] = etype_cool[enemy_type[i]] +
                    rnd(50) - difficulty * 12 - (level_no - 1) * 6;
    if (enemy_cool[i] < 28)
        enemy_cool[i] = 28;
    sfx_start(1);
}

static void update_enemy(int i)
{
    int speed, nx, ny, front_tx, front_ty, front_t;
    if (enemy_inv[i] > 0)
        enemy_inv[i]--;
    if (enemy_cool[i] > 0)
        enemy_cool[i]--;
    if (--enemy_think[i] <= 0) {
        enemy_think[i] = 40 + rnd(40);
        if (enemy_type[i] != 4 && rnd(10) == 0)
            enemy_target[i] = enemy_target[i] ? 0 : 1;
        enemy_dir_[i] = enemy_choose_dir(i);
    }
    if (enemy_cool[i] <= 0 && line_of_sight(i))
        enemy_fire(i);
    speed = etype_speed[enemy_type[i]] + (level_no - 1);
    if (speed > 15)
        speed = 15;
    enemy_acc[i] += speed;
    while (enemy_acc[i] >= 16) {
        enemy_acc[i] -= 16;
        nx = enemy_x[i] + dir_dx[enemy_dir_[i]];
        ny = enemy_y[i] + dir_dy[enemy_dir_[i]];
        if (tank_blocked(i, nx, ny)) {
            front_tx = (enemy_x[i] + 4 +
                        dir_dx[enemy_dir_[i]] * 6) >> 3;
            front_ty = (enemy_y[i] + 4 - ARENA_Y +
                        dir_dy[enemy_dir_[i]] * 6) >> 3;
            front_t = tile_at(front_tx, front_ty);
            if (front_t == T_BRICK && enemy_cool[i] <= 0)
                enemy_fire(i);
            else if (front_t == T_ABASE && enemy_cool[i] <= 0)
                enemy_fire(i);
            else {
                enemy_think[i] = 0;
                enemy_acc[i] = 0;
            }
            break;
        }
        enemy_x[i] = nx;
        enemy_y[i] = ny;
    }
}

/* ---------------- tiros, dano e power-ups ----------------- */
static void player_fire(void)
{
    int b, maxb;
    maxb = rapid_timer > 0 ? MAXPB : 2;
    for (b = 0; b < maxb; b++)
        if (!pb_on[b])
            break;
    if (b >= maxb)
        return;
    pb_dir[b] = player_dir;
    pb_x[b] = player_x + 3 + dir_dx[player_dir] * 6;
    pb_y[b] = player_y + 3 + dir_dy[player_dir] * 6;
    pb_on[b] = 1;
    player_cool = rapid_timer > 0 ? 7 : 13;
    shots_fired++;
    sfx_start(1);
}

static void drop_powerup(int x, int y)
{
    if (powerup_on)
        return;
    powerup_x = x;
    powerup_y = y;
    powerup_kind = rnd(5);
    powerup_timer = 600;
    powerup_on = 1;
}

static void apply_powerup(void)
{
    int tx, ty;
    powerups_taken++;
    add_score(50);
    sfx_start(6);
    if (powerup_kind == 0) {                /* R: reparo */
        ally_hp += 3;
        if (ally_hp > 6)
            ally_hp = 6;
        draw_base(0);
    } else if (powerup_kind == 1) {         /* E: escudo */
        shield_timer = 900;
    } else if (powerup_kind == 2) {         /* D: tiro duplo/rapido */
        rapid_timer = 600;
    } else if (powerup_kind == 3) {         /* B: bomba */
        int i;
        for (i = 0; i < MAXE; i++) {
            if (!enemy_on[i])
                continue;
            spawn_explosion(enemy_x[i] + 4, enemy_y[i] + 4, 1);
            add_score((int)etype_score[enemy_type[i]] / 2);
            enemy_on[i] = 0;
            enemies_alive--;
            kills++;
        }
        sfx_start(3);
    } else {                                /* A: anel de aco */
        ring_timer = 600;
        for (ty = 19; ty <= 21; ty++)
            for (tx = 6; tx <= 9; tx++) {
                if (grid[ty * COLS + tx] == T_BRICK) {
                    grid[ty * COLS + tx] = T_STEEL;
                    draw_tile(tx, ty);
                }
            }
    }
    powerup_on = 0;
}

static void ring_expire(void)
{
    int tx, ty;
    for (ty = 19; ty <= 21; ty++)
        for (tx = 6; tx <= 9; tx++) {
            if (grid[ty * COLS + tx] == T_STEEL &&
                maps[stage_no][ty][tx] == '#') {
                grid[ty * COLS + tx] = T_BRICK;
                draw_tile(tx, ty);
            }
        }
}

static void kill_enemy(int i)
{
    spawn_explosion(enemy_x[i] + 4, enemy_y[i] + 4,
                    enemy_type[i] == 2);
    add_score((int)etype_score[enemy_type[i]]);
    enemy_on[i] = 0;
    enemies_alive--;
    kills++;
    drop_counter++;
    if (drop_counter >= 5) {
        drop_counter = 0;
        drop_powerup(enemy_x[i], enemy_y[i]);
    }
    sfx_start(3);
}

static void hit_player(void)
{
    if (invuln > 0)
        return;
    if (shield_timer > 0) {
        shield_timer = 0;
        invuln = 60;
        sfx_start(9);
        return;
    }
    spawn_explosion(player_x + 4, player_y + 4, 1);
    player_on = 0;
    respawn_timer = 70;
    deaths++;
    sfx_start(4);
}

static void damage_enemy_base(void)
{
    enemy_hp--;
    spawn_explosion(64, ARENA_Y + 8, 1);
    if (enemy_hp <= 0) {
        enemy_hp = 0;
        event_flag = 1;
        sfx_start(3);
    } else {
        draw_base(1);
        sfx_start(5);
    }
}

static void damage_ally_base(void)
{
    ally_hp--;
    spawn_explosion(64, ARENA_Y + 20 * 8 + 8, 1);
    if (ally_hp <= 0) {
        ally_hp = 0;
        event_flag = 2;
        sfx_start(3);
    } else {
        draw_base(0);
        if (ally_hp <= 2)
            sfx_start(8);           /* alarme */
        else
            sfx_start(5);
    }
}

/* um passo de 1 px de um tiro; devolve 1 se o tiro acabou */
static int bullet_step(int x, int y, int from_player)
{
    int tx, ty, t, i;
    if (x < 0 || x > 126 || y < ARENA_Y || y > 190)
        return 1;
    tx = (x + 1) >> 3;
    ty = (y + 1 - ARENA_Y) >> 3;
    t = tile_at(tx, ty);
    if (t == T_BRICK) {
        grid[ty * COLS + tx] = T_EMPTY;
        grid_dirty = 1;
        draw_tile(tx, ty);
        if (from_player)
            brick_broken++;
        spawn_explosion(x + 1, y + 1, 0);
        sfx_start(2);
        return 1;
    }
    if (t == T_STEEL) {
        sfx_start(9);
        return 1;
    }
    if (t == T_EBASE) {
        if (from_player)
            damage_enemy_base();
        else
            sfx_start(9);
        return 1;
    }
    if (t == T_ABASE) {
        if (from_player)
            sfx_start(9);           /* fogo amigo nao danifica */
        else
            damage_ally_base();
        return 1;
    }
    if (from_player) {
        for (i = 0; i < MAXE; i++) {
            if (!enemy_on[i] || enemy_inv[i] > 30)
                continue;
            if (boxes_overlap(x, y, 2, 2,
                              enemy_x[i], enemy_y[i], 8, 8)) {
                enemy_hp_tank[i]--;
                if (enemy_hp_tank[i] <= 0)
                    kill_enemy(i);
                else
                    sfx_start(2);
                return 1;
            }
        }
    } else {
        if (player_on &&
            boxes_overlap(x, y, 2, 2, player_x, player_y, 8, 8)) {
            hit_player();
            return 1;
        }
    }
    return 0;
}

static void update_bullets(void)
{
    int b, e, s;
    for (b = 0; b < MAXPB; b++) {
        if (!pb_on[b])
            continue;
        for (s = 0; s < 3 && pb_on[b]; s++) {
            pb_x[b] += dir_dx[pb_dir[b]];
            pb_y[b] += dir_dy[pb_dir[b]];
            if (bullet_step(pb_x[b], pb_y[b], 1))
                pb_on[b] = 0;
        }
    }
    for (b = 0; b < MAXEB; b++) {
        if (!eb_on[b])
            continue;
        if (eb_speed[b] <= 0)
            eb_speed[b] = 2;
        for (s = 0; s < eb_speed[b] && eb_on[b]; s++) {
            eb_x[b] += dir_dx[eb_dir[b]];
            eb_y[b] += dir_dy[eb_dir[b]];
            if (bullet_step(eb_x[b], eb_y[b], 0))
                eb_on[b] = 0;
        }
    }
    /* tiro contra tiro: os dois se anulam */
    for (b = 0; b < MAXPB; b++) {
        if (!pb_on[b])
            continue;
        for (e = 0; e < MAXEB; e++) {
            if (!eb_on[e])
                continue;
            if (boxes_overlap(pb_x[b], pb_y[b], 2, 2,
                              eb_x[e], eb_y[e], 2, 2)) {
                pb_on[b] = 0;
                eb_on[e] = 0;
                spawn_explosion(pb_x[b] + 1, pb_y[b] + 1, 0);
                sfx_start(2);
                break;
            }
        }
    }
}

/* ---------------- mundo: um passo de jogo ----------------- */
static void update_world(int input, int fire_edge)
{
    int i, want_dir, nx, ny;
    if (stage_no != drawn_stage)    /* transicao externa (smoke) */
        setup_stage();
    if (invuln > 0)
        invuln--;
    if (player_cool > 0)
        player_cool--;
    if (shield_timer > 0)
        shield_timer--;
    if (rapid_timer > 0)
        rapid_timer--;
    if (ring_timer > 0) {
        ring_timer--;
        if (ring_timer == 0)
            ring_expire();
    }
    if (powerup_on) {
        if (--powerup_timer <= 0)
            powerup_on = 0;
    }
    if (!player_on && respawn_timer > 0) {
        respawn_timer--;
        if (respawn_timer == 0) {
            player_x = 32;
            player_y = ARENA_Y + 20 * 8;
            player_dir = DIR_UP;
            if (!tank_blocked(-1, player_x, player_y)) {
                player_on = 1;
                invuln = 90;
                sfx_start(10);
            } else {
                respawn_timer = 20;
            }
        }
    }
    if (player_on) {
        want_dir = -1;
        if ((input & MOVE_UP) && !(input & MOVE_DOWN))
            want_dir = DIR_UP;
        else if ((input & MOVE_DOWN) && !(input & MOVE_UP))
            want_dir = DIR_DOWN;
        else if ((input & MOVE_LEFT) && !(input & MOVE_RIGHT))
            want_dir = DIR_LEFT;
        else if ((input & MOVE_RIGHT) && !(input & MOVE_LEFT))
            want_dir = DIR_RIGHT;
        if (want_dir >= 0) {
            if (want_dir != player_dir) {
                /* ajuda de alinhamento ao virar */
                if (want_dir == DIR_UP || want_dir == DIR_DOWN) {
                    int snap = (player_x + 2) & ~3;
                    if (!tank_blocked(-1, snap, player_y))
                        player_x = snap;
                } else {
                    int snap = ((player_y - ARENA_Y + 2) & ~3) +
                               ARENA_Y;
                    if (!tank_blocked(-1, player_x, snap))
                        player_y = snap;
                }
                player_dir = want_dir;
            }
            nx = player_x + dir_dx[player_dir];
            ny = player_y + dir_dy[player_dir];
            if (!tank_blocked(-1, nx, ny)) {
                player_x = nx;
                player_y = ny;
                player_anim++;
            }
        }
        if (fire_edge && player_cool <= 0)
            player_fire();
        else if ((input & MOVE_FIRE) && rapid_timer > 0 &&
                 player_cool <= 0)
            player_fire();
        if (powerup_on &&
            boxes_overlap(player_x, player_y, 8, 8,
                          powerup_x, powerup_y, 8, 8))
            apply_powerup();
    }
    if (--spawn_timer <= 0) {
        spawn_timer = 80 - difficulty * 12 - stage_no * 3;
        if (spawn_timer < 30)
            spawn_timer = 30;
        spawn_enemy();
    }
    for (i = 0; i < MAXE; i++)
        if (enemy_on[i])
            update_enemy(i);
    update_bullets();
    update_particles();
    /* agua animada: redesenha so os tiles de agua de tempos
     * em tempos (incremental, nao a cena toda) */
    if ((frame_no & 31) == 0) {
        int k;
        for (k = 0; k < water_count; k++)
            draw_tile(water_list[k] & 15, water_list[k] >> 4);
    }
}

/* ---------------- banners, partida, titulo e fim ---------- */
static void redraw_panel_area(void)
{
    int tx, ty;
    for (ty = 6; ty <= 13; ty++)
        for (tx = 0; tx < COLS; tx++) {
            if (grid[(ty << 4) + tx] == T_EMPTY)
                rect_fast(tx * 8, ARENA_Y + ty * 8, 8, 8,
                          COL_GREEN);
            else
                draw_tile(tx, ty);
        }
}

static void banner(const char *l1, const char *l2, int frames)
{
    int i;
    erase_particles();
    erase_entities();
    draw_entities();
    rect_fast(10, 74, 108, 44, COL_BLUE);
    rect_fast(10, 74, 108, 2, COL_YELLOW);
    rect_fast(10, 116, 108, 2, COL_YELLOW);
    draw_text_c(82, l1, COL_YELLOW, 2);
    if (l2)
        draw_text_c(102, l2, COL_GREEN, 1);
    for (i = 0; i < frames; i++) {
        sfx_tick(1);
        music_tick(1);
        frame_wait();
        frame_no++;
    }
    redraw_panel_area();
}

static void stage_intro(void)
{
    char buf[16];
    int i;
    erase_particles();
    erase_entities();
    draw_entities();
    rect_fast(6, 70, 116, 52, COL_BLUE);
    rect_fast(6, 70, 116, 2, COL_RED);
    rect_fast(6, 120, 116, 2, COL_RED);
    buf[0] = 'F'; buf[1] = 'A'; buf[2] = 'S'; buf[3] = 'E';
    buf[4] = ' ';
    buf[5] = (char)('1' + stage_no);
    buf[6] = 0;
    draw_text_c(78, buf, COL_YELLOW, 2);
    draw_text_c(96, stage_name[stage_no], COL_GREEN, 1);
    draw_text_c(106, stage_hint[stage_no], COL_YELLOW, 1);
    sfx_start(10);
    for (i = 0; i < 45; i++) {
        sfx_tick(1);
        music_tick(1);
        frame_wait();
        frame_no++;
    }
    redraw_panel_area();
}

/* joga uma partida; devolve no fim de jogo (3 bases perdidas) */
static void play_game(void)
{
    int prev_input = 0xFFFF;
    static unsigned int last_ticks;

    score = 0;
    base_lives = 3;
    stage_no = 0;
    level_no = 1;
    kills = 0;
    deaths = 0;
    stages_cleared = 0;
    shots_fired = 0;
    brick_broken = 0;
    powerups_taken = 0;
    bases_lost = 0;
    next_extra = 10000;
    rng_state = (int)ticks | 1;
    game_state = 1;
    music_on = 1;
    setup_stage();
    stage_intro();
    last_ticks = ticks;

    for (;;) {
        int input, dt, step, fire_edge;
        unsigned int now;
        now = ticks;
        dt = (int)((now - last_ticks) / 12U);
        last_ticks = now;
        if (dt < 1) dt = 1;
        if (dt > 3) dt = 3;
        frame_no++;
        input = read_input();
        fire_edge = 0;
        if (input & MOVE_FIRE) {
            if (!(prev_input & MOVE_FIRE))
                fire_edge = 1;
        }
        prev_input = input;
        erase_particles();
        erase_entities();
        for (step = 0; step < dt; step++) {
            update_world(input, step == 0 ? fire_edge : 0);
            if (event_flag)
                break;
        }
        draw_entities();
        draw_particles();
        draw_hud(0);
        sfx_tick(dt);
        music_tick(1);
        frame_wait();

        if (event_flag == 1) {          /* base inimiga destruida */
            int bonus;
            stages_cleared++;
            bonus = 1000 + ally_hp * 100 + stage_no * 100;
            add_score(bonus);
            draw_hud(0);
            sfx_start(7);
            banner("FASE VENCIDA", "BASE INIMIGA DESTRUIDA", 55);
            sound_off();
            stage_no++;
            if (stage_no >= NSTAGE) {
                stage_no = 0;
                level_no++;
                banner("NIVEL NOVO", "INIMIGOS MAIS RAPIDOS", 50);
            }
            setup_stage();
            stage_intro();
            prev_input = 0xFFFF;
            last_ticks = ticks;
        } else if (event_flag == 2) {   /* base aliada destruida */
            bases_lost++;
            base_lives--;
            draw_hud(0);
            sfx_start(4);
            if (base_lives <= 0) {
                banner("BASE PERDIDA", "ERA A ULTIMA", 60);
                sound_off();
                music_on = 0;
                ay_tone(1, 0, 0);
                game_state = 2;
                return;
            }
            banner("BASE PERDIDA", "RECONSTRUINDO A DEFESA", 60);
            sound_off();
            setup_stage();              /* mesma fase, de novo */
            stage_intro();
            prev_input = 0xFFFF;
            last_ticks = ticks;
        }
    }
}

static void draw_title(void)
{
    static const char *diff_name[4] = {"", "FACIL", "NORMAL",
                                       "DIFICIL"};
    stage_no = 0;
    level_no = 1;
    score = 0;
    base_lives = 3;
    setup_stage();
    erase_entities();
    draw_entities();
    rect_fast(0, 0, 128, HUD_H, COL_BLUE);
    rect_fast(12, 22, 104, 46, COL_BLUE);
    rect_fast(12, 22, 104, 2, COL_RED);
    rect_fast(12, 66, 104, 2, COL_RED);
    draw_text_c(28, "BATTLOT", COL_RED, 3);
    draw_text_c(26, "BATTLOT", COL_YELLOW, 3);
    draw_text_c(48, "MC-1000 PL48", COL_GREEN, 1);
    draw_text_c(57, "ROM B + PL48 48K", COL_YELLOW, 1);
    rect_fast(4, 118, 120, 62, COL_BLUE);
    draw_text_c(122, "DESTRUA A BASE VERMELHA", COL_YELLOW, 1);
    draw_text_c(131, "SE A SUA CAIR 3 VEZES ACABA", COL_GREEN, 1);
    draw_text_c(140, "Q A O P MOVE - M ATIRA", COL_GREEN, 1);
    draw_text(18, 150, "DIFICULDADE O P", COL_GREEN, 1);
    draw_text(86, 150, diff_name[difficulty], COL_YELLOW, 1);
    if (hi_score > 0) {
        draw_text(30, 160, "RECORDE", COL_GREEN, 1);
        draw_num(62, 160, hi_score, 5, COL_YELLOW);
    }
    draw_tank(24, 96, DIR_RIGHT, COL_YELLOW, COL_GREEN, 0, 0);
    draw_tank(96, 96, DIR_LEFT, COL_RED, COL_YELLOW, 1, 0);
}

static void draw_difficulty(void)
{
    static const char *diff_name[4] = {"", "FACIL", "NORMAL",
                                       "DIFICIL"};
    rect_fast(86, 150, 34, 7, COL_BLUE);
    draw_text(86, 150, diff_name[difficulty], COL_YELLOW, 1);
}

static void title_screen(void)
{
    int input, prev = 0xFFFF;
    game_state = 0;
    music_on = 1;
    draw_title();
    for (;;) {
        input = read_input();
        if (input & MOVE_FIRE) {
            if (!(prev & MOVE_FIRE)) {
                control_joystick_mode =
                    input_fire_joy && !input_fire_key;
                sound_off();
                ay_tone(1, 0, 0);
                return;
            }
        }
        if ((input & MOVE_LEFT) && !(prev & MOVE_LEFT)) {
            if (difficulty > 1) {
                difficulty--;
                draw_difficulty();
            }
        }
        if ((input & MOVE_RIGHT) && !(prev & MOVE_RIGHT)) {
            if (difficulty < 3) {
                difficulty++;
                draw_difficulty();
            }
        }
        prev = input;
        music_tick(0);
        frame_wait();
        frame_no++;
        if ((frame_no & 15) == 0) {
            rect_fast(8, 170, 112, 8, COL_BLUE);
            if ((frame_no >> 4) & 1)
                draw_text_c(171, "M TECLADO - FOGO JOYSTICK",
                            COL_YELLOW, 1);
        }
    }
}

static void game_over_screen(void)
{
    int input, prev = 0xFFFF;
    rect_fast(12, 48, 104, 96, COL_GREEN);
    rect_fast(14, 50, 100, 92, COL_BLUE);
    draw_text_c(58, "FIM DE JOGO", COL_RED, 2);
    draw_text_c(56, "FIM DE JOGO", COL_YELLOW, 2);
    draw_text(24, 78, "PONTOS", COL_GREEN, 1);
    draw_num(52, 78, score, 5, COL_YELLOW);
    draw_text(24, 88, "FASES VENCIDAS", COL_GREEN, 1);
    draw_num(84, 88, (unsigned int)stages_cleared, 2, COL_YELLOW);
    draw_text(24, 98, "TANQUES DESTRUIDOS", COL_GREEN, 1);
    draw_num(96, 98, (unsigned int)kills, 2, COL_YELLOW);
    draw_text(24, 108, "RECORDE", COL_GREEN, 1);
    draw_num(56, 108, hi_score, 5, COL_YELLOW);
    if (score >= hi_score && score > 0)
        draw_text_c(120, "NOVO RECORDE!", COL_RED, 1);
    draw_text_c(132, "FOGO VOLTA", COL_GREEN, 1);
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
    difficulty = 2;
    drawn_stage = -1;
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
