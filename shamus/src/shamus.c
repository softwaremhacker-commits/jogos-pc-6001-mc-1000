/*
 * SHAMUS MC-1000 - conversao homebrew para o CCE MC-1000
 * -----------------------------------------------------
 * Recriacao ORIGINAL, escrita do zero em C (z88dk, alvo +mc1000),
 * inspirada na mecanica classica do detetive de salas do cartucho
 * norte-americano de PC-6001A: explorar 16 salas interligadas
 * (grade 4x4) com portas nos quatro lados, atirar nos robos que
 * patrulham e cacam, recolher chaves, gemas e vida extra, abrir
 * com chave as portas gradeadas do cofre (sala 16), pegar o
 * trofeu e avancar de nivel - sem demorar numa sala, porque a
 * sombra perseguidora (indestrutivel, atravessa moveis) aparece
 * atras do detetive. Nenhum codigo, grafico, mapa ou som do
 * cartucho original foi copiado; salas, desenhos e sons sao
 * originais, feitos para o hardware do MC-1000.
 * Sequencia 13 do conjunto "Jogos PC 6001 - MC 1000".
 * Credito: Preparado pelo Dr. Marcelo Coelho Silva,
 * advogado OAB-ES 28266.
 *
 * Motor reaproveitado dos portes anteriores (Freeway/H.E.R.O./
 * Pitfall! MC-1000, provados no MAME4droid do Marcelo):
 *  - Modo de jogo do MC-1000: fita principal -subtype=gaming
 *    (TLOAD, origem 0x0100, entrada 0x0200), pagina de variaveis
 *    0x0100-0x01FF reinicializada na partida, placar espelhado em
 *    MC_SCOREA/MC_SCOREB e IRQ da ROM NAO encadeada.
 *  - MC6847 em CG6: 128x192, 4 cores, VRAM em 0x8000, porta
 *    0x80 = 0x98 (CSS=0: verde/amarelo/azul/vermelho). CSS=0 e o
 *    certo para o interior: azul escuro do piso, verde das
 *    paredes e do sobretudo, amarelo do rosto/chaves/trofeu e
 *    vermelho dos robos e das grades do cofre. O CSS=1 (buff/
 *    ciano/magenta/laranja) tiraria o azul do piso e o verde
 *    das paredes, as duas cores que dao leitura de "sala".
 *  - Desenho incremental: sala desenhada uma vez na transicao;
 *    dentro dela so as entidades que mudam sao apagadas
 *    (save-under) e redesenhadas.
 *  - AY-3-8910 direto, reg7 reescrito a cada varredura da matriz.
 *  - Joystick 1 em paralelo a linha Y1 (sobe=I, desce=Q,
 *    esquerda=Y, direita=1, fogo=9). Quem comeca escolhe o modo:
 *    fogo = joystick (Q desce); M/espaco = teclado (Q sobe,
 *    A desce, O/P lados, M/espaco atira).
 *  - IRQ propria de 368 Hz so contando ticks; movimento
 *    compensado por dt (passos por quadro).
 *
 * Controles: quatro direcoes movem (e viram o detetive);
 * fogo atira na direcao encarada.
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
    {'J', {1,1,1,5,2}}, {'K', {5,5,6,5,5}}, {'L', {4,4,4,4,7}},
    {'M', {5,7,7,5,5}}, {'N', {5,7,7,7,5}}, {'O', {2,5,5,5,2}},
    {'P', {6,5,6,4,4}}, {'Q', {2,5,5,6,3}}, {'R', {6,5,6,5,5}},
    {'S', {3,4,2,1,6}}, {'T', {7,2,2,2,2}}, {'U', {5,5,5,5,7}},
    {'V', {5,5,5,5,2}}, {'W', {5,5,7,7,5}}, {'X', {5,5,2,5,5}},
    {'Y', {5,5,2,2,2}}, {'Z', {7,1,2,4,7}},
    {'-', {0,0,7,0,0}}, {'!', {2,2,2,0,2}}, {':', {0,2,0,2,0}},
    {'.', {0,0,0,0,2}}, {'/', {1,1,2,4,4}},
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
    char buf[6];
    int i;
    for (i = digits - 1; i >= 0; i--) {
        buf[i] = (char)('0' + value % 10);
        value /= 10;
    }
    buf[digits] = 0;
    draw_text(x, y, buf, c, 1);
}

/* ---------------- som (AY-3-8910) ----------------
 * Canal A: efeitos. Ruido no canal C: tiro/explosao.
 * Mixer 0x5C: IOA saida, IOB entrada, tom A ligado, ruido no C.
 * A varredura da matriz reescreve o mesmo valor no reg7. */
#define AY_MIXER 0x5C

static int sfx_frames;
static int sfx_kind; /*1 tiro 2 robo 3 item 4 morte 5 porta 6 sombra 7 nivel*/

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
    sfx_frames = (kind == 1) ? 8 : (kind == 2) ? 18 :
                 (kind == 3) ? 30 : (kind == 4) ? 42 :
                 (kind == 5) ? 24 : (kind == 6) ? 36 : 60;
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
        ay_noise(4, 11);                       /* tiro */
        ay_tone(0, 180 + (8 - sfx_frames) * 60, 9);
    } else if (sfx_kind == 2) {
        ay_noise(10, 12);                      /* robo explode */
        ay_tone(0, 500 - sfx_frames * 10, 10);
    } else if (sfx_kind == 3) {
        ay_tone(0, 220 - ((30 - sfx_frames) / 8) * 36, 11);
    } else if (sfx_kind == 4) {
        ay_tone(0, 110 + (42 - sfx_frames) * 15, 12);
    } else if (sfx_kind == 5) {
        ay_tone(0, 340 - ((24 - sfx_frames) / 6) * 45, 11);
    } else if (sfx_kind == 6) {
        ay_tone(0, 620 - sfx_frames * 6, 11);  /* sombra chega */
    } else {
        ay_tone(0, 255 - ((60 - sfx_frames) / 12) * 40, 11);
    }
}

/* ---------------- estado exposto (smoke le pelo .map) ---------- */
int hero_x, hero_y;
int room_no;
unsigned int score;
int lives;
int keys_held;
int keys_found;
int robots_killed;
int shots_fired;
int shadow_on;
int level;
int bullet_on;
int facing;                 /* 0 cima 1 direita 2 baixo 3 esquerda */
int linger_frames;
int robot_x[3], robot_y[3], robot_alive[3];

static unsigned int hi_score;
static int frame_no;
static int drawn_room;
static int invuln;
static int fire_cool;
static int bullet_x, bullet_y, bullet_dir;
static int robot_dir[3], robot_kind[3];
static int shadow_x, shadow_y;
static unsigned int item_taken;     /* bit por sala */
static int unlocked;                /* bit0 porta 14-15, bit1 11-15 */
static int obs_x[3], obs_y[3];
#define OBS_W 16
#define OBS_H 12
#define HERO_W 8
#define HERO_H 12
#define ITEM_X 60
#define ITEM_Y 98

/* item por sala: 0 nada 1 chave 2 gema 3 coracao 4 trofeu (cofre) */
static const unsigned char item_type[16] = {
    0, 2, 1, 0,
    1, 0, 2, 1,
    1, 2, 3, 0,
    2, 1, 0, 4
};
/* obstaculos: vagas longe das faixas das portas (cruz central) */
static const unsigned char obs_slot_x[6] = { 14, 92, 14, 92, 30, 82 };
static const unsigned char obs_slot_y[6] = { 30, 30, 146, 146, 62, 128 };
static const unsigned char rob_slot_x[6] = { 16, 104, 16, 104, 40, 80 };
static const unsigned char rob_slot_y[6] = { 34, 34, 158, 158, 150, 40 };

static void setup_room(void)
{
    int i, base;
    base = room_no * 2 + level;
    for (i = 0; i < 3; i++) {
        int s = (base + i * 2) % 6;
        obs_x[i] = obs_slot_x[s];
        obs_y[i] = obs_slot_y[s];
        s = (base + 1 + i * 2) % 6;
        robot_x[i] = rob_slot_x[s];
        robot_y[i] = rob_slot_y[s];
        robot_alive[i] = 1;
        robot_kind[i] = i;          /* 0 patrulha H, 1 patrulha V, 2 cacador */
        robot_dir[i] = (room_no + i) & 1 ? 1 : -1;
    }
    bullet_on = 0;
    shadow_on = 0;
    linger_frames = 0;
}

static int boxes_overlap(int x1, int y1, int w1, int h1,
                         int x2, int y2, int w2, int h2)
{
    return x1 < x2 + w2 && x2 < x1 + w1 &&
           y1 < y2 + h2 && y2 < y1 + h1;
}

static int hits_obstacle(int x, int y, int w, int h)
{
    int i;
    for (i = 0; i < 3; i++)
        if (boxes_overlap(x, y, w, h, obs_x[i], obs_y[i], OBS_W, OBS_H))
            return 1;
    return 0;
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

/* portas: existe vizinho? trancada? (so as do cofre, sala 15) */
static int door_locked(int from, int dir)
{
    if (from == 14 && dir == 1)
        return (unlocked & 1) ? 0 : 1;
    if (from == 15 && dir == 3)
        return (unlocked & 1) ? 0 : 1;
    if (from == 11 && dir == 2)
        return (unlocked & 2) ? 0 : 1;
    if (from == 15 && dir == 0)
        return (unlocked & 2) ? 0 : 1;
    return 0;
}

static void unlock_door(int from, int dir)
{
    if ((from == 14 && dir == 1) || (from == 15 && dir == 3))
        unlocked |= 1;
    if ((from == 11 && dir == 2) || (from == 15 && dir == 0))
        unlocked |= 2;
}

/* ---------------- cena da sala (uma vez por sala) -------------- */
static int hud_score, hud_lives, hud_keys, hud_room, hud_level;

static void draw_hud(int force)
{
    int i;
    if (force) {
        rect_fast(0, 0, 128, 14, COL_BLUE);
        rect_fast(0, 13, 128, 1, COL_GREEN);
        draw_text(2, 2, "PONTOS", COL_GREEN, 1);
        draw_text(2, 8, "VIDAS", COL_GREEN, 1);
        draw_text(58, 2, "CHAVES", COL_GREEN, 1);
        draw_text(58, 8, "SALA", COL_GREEN, 1);
        draw_text(96, 2, "NIVEL", COL_GREEN, 1);
        draw_text(96, 8, "ROBOS", COL_GREEN, 1);
        hud_score = hud_lives = hud_keys = hud_room = hud_level = -1;
    }
    if ((int)score != hud_score) {
        hud_score = (int)score;
        rect_fast(28, 2, 20, 5, COL_BLUE);
        draw_num(28, 2, score, 5, COL_YELLOW);
        mirror_score();
    }
    if (lives != hud_lives) {
        hud_lives = lives;
        rect_fast(26, 8, 30, 5, COL_BLUE);
        for (i = 0; i < lives && i < 5; i++) {
            rect_fast(26 + i * 6, 8, 4, 2, COL_RED);
            rect_fast(26 + i * 6, 10, 4, 2, COL_YELLOW);
        }
    }
    if (keys_held != hud_keys) {
        hud_keys = keys_held;
        rect_fast(84, 2, 8, 5, COL_BLUE);
        draw_num(84, 2, (unsigned int)keys_held, 1, COL_YELLOW);
    }
    if (room_no != hud_room) {
        hud_room = room_no;
        rect_fast(78, 8, 12, 5, COL_BLUE);
        draw_num(78, 8, (unsigned int)(room_no + 1), 2, COL_YELLOW);
    }
    if (level != hud_level) {
        hud_level = level;
        rect_fast(120, 2, 8, 5, COL_BLUE);
        draw_num(120, 2, (unsigned int)level, 1, COL_YELLOW);
        rect_fast(120, 8, 8, 5, COL_BLUE);
        draw_num(120, 8, (unsigned int)robots_killed, 1, COL_YELLOW);
    }
}

static void draw_item(void)
{
    int t;
    if (item_taken & (1U << room_no))
        return;
    t = item_type[room_no];
    if (t == 1) {                       /* chave */
        rect_fast(ITEM_X, ITEM_Y + 2, 4, 4, COL_YELLOW);
        rect_fast(ITEM_X + 1, ITEM_Y + 3, 2, 2, COL_BLUE);
        rect_fast(ITEM_X + 4, ITEM_Y + 3, 6, 2, COL_YELLOW);
        rect_fast(ITEM_X + 7, ITEM_Y + 5, 2, 3, COL_YELLOW);
        rect_fast(ITEM_X + 10, ITEM_Y + 5, 2, 3, COL_YELLOW);
    } else if (t == 2) {                /* gema */
        rect_fast(ITEM_X + 2, ITEM_Y, 6, 2, COL_RED);
        rect_fast(ITEM_X, ITEM_Y + 2, 10, 3, COL_YELLOW);
        rect_fast(ITEM_X + 2, ITEM_Y + 5, 6, 2, COL_RED);
        rect_fast(ITEM_X + 4, ITEM_Y + 7, 2, 2, COL_RED);
    } else if (t == 3) {                /* coracao/vida */
        rect_fast(ITEM_X, ITEM_Y, 4, 4, COL_RED);
        rect_fast(ITEM_X + 6, ITEM_Y, 4, 4, COL_RED);
        rect_fast(ITEM_X, ITEM_Y + 3, 10, 3, COL_RED);
        rect_fast(ITEM_X + 2, ITEM_Y + 6, 6, 2, COL_RED);
        rect_fast(ITEM_X + 4, ITEM_Y + 8, 2, 2, COL_RED);
    } else if (t == 4) {                /* trofeu do cofre */
        rect_fast(ITEM_X, ITEM_Y, 10, 5, COL_YELLOW);
        rect_fast(ITEM_X + 2, ITEM_Y + 1, 6, 2, COL_RED);
        rect_fast(ITEM_X + 4, ITEM_Y + 5, 2, 3, COL_YELLOW);
        rect_fast(ITEM_X + 2, ITEM_Y + 8, 6, 2, COL_YELLOW);
    }
}

static void draw_scene(void)
{
    int i, x, y;
    int col = room_no & 3, row = room_no >> 2;
    draw_hud(1);
    rect_fast(0, 14, 128, 178, COL_BLUE);            /* piso */
    for (y = 26; y < 186; y += 16)                  /* tapete pontilhado */
        for (x = 12; x < 124; x += 16)
            plot(x, y, COL_GREEN);
    /* paredes verdes com vaos de porta onde ha vizinho */
    rect_fast(0, 14, 128, 4, COL_GREEN);
    rect_fast(0, 188, 128, 4, COL_GREEN);
    rect_fast(0, 14, 4, 178, COL_GREEN);
    rect_fast(124, 14, 4, 178, COL_GREEN);
    if (row > 0) rect_fast(56, 14, 16, 4, COL_BLUE);
    if (row < 3) rect_fast(56, 188, 16, 4, COL_BLUE);
    if (col > 0) rect_fast(0, 96, 4, 16, COL_BLUE);
    if (col < 3) rect_fast(124, 96, 4, 16, COL_BLUE);
    /* batentes amarelos das portas */
    if (row > 0) { rect_fast(54, 14, 2, 6, COL_YELLOW);
                   rect_fast(72, 14, 2, 6, COL_YELLOW); }
    if (row < 3) { rect_fast(54, 186, 2, 6, COL_YELLOW);
                   rect_fast(72, 186, 2, 6, COL_YELLOW); }
    if (col > 0) { rect_fast(0, 94, 6, 2, COL_YELLOW);
                   rect_fast(0, 112, 6, 2, COL_YELLOW); }
    if (col < 3) { rect_fast(122, 94, 6, 2, COL_YELLOW);
                   rect_fast(122, 112, 6, 2, COL_YELLOW); }
    /* grades vermelhas nas portas trancadas do cofre */
    if (door_locked(room_no, 0))
        for (x = 57; x < 72; x += 3) rect_fast(x, 14, 2, 4, COL_RED);
    if (door_locked(room_no, 2))
        for (x = 57; x < 72; x += 3) rect_fast(x, 188, 2, 4, COL_RED);
    if (door_locked(room_no, 3))
        for (y = 97; y < 112; y += 3) rect_fast(0, y, 4, 2, COL_RED);
    if (door_locked(room_no, 1))
        for (y = 97; y < 112; y += 3) rect_fast(124, y, 4, 2, COL_RED);
    if (room_no == 15)                              /* cofre: moldura */
        rect_fast(48, 84, 32, 2, COL_YELLOW);
    for (i = 0; i < 3; i++) {                       /* moveis/blocos */
        rect_fast(obs_x[i], obs_y[i], OBS_W, OBS_H, COL_RED);
        rect_fast(obs_x[i] + 2, obs_y[i] + 2, OBS_W - 4, 2, COL_YELLOW);
        rect_fast(obs_x[i] + 2, obs_y[i] + OBS_H - 4, OBS_W - 4, 2,
                  COL_YELLOW);
    }
    draw_item();
    drawn_room = room_no;
}

/* ------------- entidades com save-under (incremental) ---------- */
#define NSAVE 6                 /* 3 robos, sombra, bala, detetive */
static unsigned char save_buf_data[NSAVE][64];
static unsigned char save_bx[NSAVE], save_y[NSAVE], save_h[NSAVE],
                     save_on[NSAVE];

static void save_under(int slot, int x, int y, int h)
{
    int bx = x >> 2, r;
    unsigned char *dst = save_buf_data[slot];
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
    const unsigned char *src = save_buf_data[slot];
    if (!save_on[slot])
        return;
    save_on[slot] = 0;
    dst = (unsigned char *)(0x8000 + save_y[slot] * 32 + save_bx[slot]);
    for (r = 0; r < save_h[slot]; r++, dst += 32, src += 4)
        memcpy(dst, src, 4);
}

static void erase_entities(void)
{
    int slot;
    for (slot = NSAVE - 1; slot >= 0; slot--)
        restore_under(slot);
}

static void draw_detective(int x, int y)
{
    int step = (frame_no >> 2) & 1;
    rect_fast(x, y, 8, 2, COL_RED);                 /* chapeu */
    rect_fast(x + 1, y - 2, 6, 2, COL_RED);
    rect_fast(x + 2, y + 2, 4, 3, COL_YELLOW);      /* rosto */
    if (facing == 1) plot(x + 5, y + 3, COL_BLUE);
    if (facing == 3) plot(x + 2, y + 3, COL_BLUE);
    rect_fast(x + 1, y + 5, 6, 4, COL_GREEN);       /* sobretudo */
    rect_fast(x + 3, y + 5, 2, 4, COL_YELLOW);
    if (facing == 1) rect_fast(x + 7, y + 6, 3, 2, COL_YELLOW);
    if (facing == 3) rect_fast(x - 2, y + 6, 3, 2, COL_YELLOW);
    if (facing == 0) rect_fast(x + 3, y + 3, 2, 2, COL_YELLOW);
    if (facing == 2) rect_fast(x + 3, y + 9, 2, 2, COL_YELLOW);
    rect_fast(x + 1, y + 9, 2, 3, COL_YELLOW);      /* pernas */
    rect_fast(x + 5, y + 9, 2, 3, COL_YELLOW);
    rect_fast(x + (step ? 0 : 1), y + 11, 3, 1, COL_RED);
    rect_fast(x + (step ? 5 : 4), y + 11, 3, 1, COL_RED);
}

static void draw_robot(int x, int y, int kind)
{
    rect_fast(x + 3, y - 3, 2, 3, COL_YELLOW);      /* antena */
    plot(x + 3, y - 4, COL_RED);
    plot(x + 4, y - 4, COL_RED);
    rect_fast(x, y, 8, 5, COL_RED);                 /* cabeca */
    rect_fast(x + 1, y + 2, 2, 2, COL_YELLOW);      /* olhos */
    rect_fast(x + 5, y + 2, 2, 2, COL_YELLOW);
    rect_fast(x + 1, y + 5, 6, 4, kind == 2 ? COL_YELLOW : COL_GREEN);
    rect_fast(x - 2, y + 5, 2, 4, COL_RED);         /* bracos */
    rect_fast(x + 8, y + 5, 2, 4, COL_RED);
    rect_fast(x + 1, y + 9, 6, 2, COL_RED);         /* base */
    rect_fast(x, y + 11, 3, 1, COL_YELLOW);
    rect_fast(x + 5, y + 11, 3, 1, COL_YELLOW);
}

static void draw_shadow(int x, int y)
{
    rect_fast(x, y, 8, 2, COL_GREEN);               /* chapeu da sombra */
    rect_fast(x + 1, y - 2, 6, 2, COL_GREEN);
    rect_fast(x + 1, y + 2, 6, 8, COL_GREEN);       /* vulto */
    plot(x + 2, y + 4, COL_RED);                    /* olhos */
    plot(x + 5, y + 4, COL_RED);
    rect_fast(x + 1, y + 10, 2, 2, COL_GREEN);
    rect_fast(x + 5, y + 10, 2, 2, COL_GREEN);
}

static void draw_entities(void)
{
    int i;
    for (i = 0; i < 3; i++)
        if (robot_alive[i]) {
            save_under(i, robot_x[i] - 3, robot_y[i] - 4, 16);
            draw_robot(robot_x[i], robot_y[i], robot_kind[i]);
        }
    if (shadow_on) {
        save_under(3, shadow_x - 1, shadow_y - 2, 14);
        draw_shadow(shadow_x, shadow_y);
    }
    if (bullet_on) {
        save_under(4, bullet_x - 1, bullet_y - 1, 5);
        rect_fast(bullet_x, bullet_y, 3, 3, COL_YELLOW);
        plot(bullet_x + 1, bullet_y + 1, COL_RED);
    }
    if (invuln > 0 && ((frame_no >> 2) & 1))
        return;                                     /* piscada */
    save_under(5, hero_x - 3, hero_y - 2, 14);
    draw_detective(hero_x, hero_y);
}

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



/* ---------------- logica do jogo ------------------------------- */
/* tenta cruzar a porta dir; 1 = cruzou (sala trocada) */
static int try_door(int dir)
{
    int col = room_no & 3, row = room_no >> 2;
    if (dir == 0 && row == 0) return 0;
    if (dir == 2 && row == 3) return 0;
    if (dir == 3 && col == 0) return 0;
    if (dir == 1 && col == 3) return 0;
    if (door_locked(room_no, dir)) {
        if (keys_held <= 0)
            return 0;
        keys_held--;
        unlock_door(room_no, dir);
        sfx_start(5);
    }
    if (dir == 0) { room_no -= 4; hero_y = 174; }
    if (dir == 2) { room_no += 4; hero_y = 20; }
    if (dir == 3) { room_no -= 1; hero_x = 114; }
    if (dir == 1) { room_no += 1; hero_x = 6; }
    setup_room();
    draw_scene();
    return 1;
}

/* devolve: 0 normal, 1 morreu, 2 pegou o trofeu */
static int update_hero(int input, int fire_edge)
{
    int nx, ny, t;
    if (input & MOVE_UP) facing = 0;
    if (input & MOVE_RIGHT) facing = 1;
    if (input & MOVE_DOWN) facing = 2;
    if (input & MOVE_LEFT) facing = 3;

    nx = hero_x;
    ny = hero_y;
    if (input & MOVE_LEFT) nx -= 2;
    if (input & MOVE_RIGHT) nx += 2;
    if (!hits_obstacle(nx, hero_y, HERO_W, HERO_H))
        hero_x = nx;
    if (input & MOVE_UP) ny -= 2;
    if (input & MOVE_DOWN) ny += 2;
    if (!hits_obstacle(hero_x, ny, HERO_W, HERO_H))
        hero_y = ny;

    /* paredes e portas */
    if (hero_x < 4) {
        if (hero_y >= 94 && hero_y <= 102 && try_door(3))
            return 0;
        hero_x = 4;
    }
    if (hero_x > 116) {
        if (hero_y >= 94 && hero_y <= 102 && try_door(1))
            return 0;
        hero_x = 116;
    }
    if (hero_y < 18) {
        if (hero_x >= 58 && hero_x <= 66 && try_door(0))
            return 0;
        hero_y = 18;
    }
    if (hero_y > 176) {
        if (hero_x >= 58 && hero_x <= 66 && try_door(2))
            return 0;
        hero_y = 176;
    }

    /* atirar na direcao encarada */
    if (fire_cool > 0)
        fire_cool--;
    if (fire_edge && !bullet_on && fire_cool <= 0) {
        bullet_on = 1;
        bullet_dir = facing;
        bullet_x = hero_x + 3;
        bullet_y = hero_y + 5;
        if (facing == 1) bullet_x = hero_x + 9;
        if (facing == 3) bullet_x = hero_x - 4;
        if (facing == 0) bullet_y = hero_y - 5;
        if (facing == 2) bullet_y = hero_y + 13;
        fire_cool = 10;
        shots_fired++;
        sfx_start(1);
    }

    /* item da sala */
    if (!(item_taken & (1U << room_no))) {
        t = item_type[room_no];
        if (t != 0 && boxes_overlap(hero_x, hero_y, HERO_W, HERO_H,
                                    ITEM_X, ITEM_Y, 12, 10)) {
            item_taken |= (1U << room_no);
            if (t == 1) {
                keys_held++;
                keys_found++;
                add_score(250);
                sfx_start(3);
            } else if (t == 2) {
                add_score(500);
                sfx_start(3);
            } else if (t == 3) {
                if (lives < 5) lives++;
                add_score(500);
                sfx_start(3);
            } else if (t == 4) {
                add_score(1000);
                return 2;
            }
            draw_scene();       /* apaga o item do fundo */
        }
    }
    return 0;
}

static void update_bullet(void)
{
    int i;
    if (!bullet_on)
        return;
    if (bullet_dir == 0) bullet_y -= 4;
    if (bullet_dir == 2) bullet_y += 4;
    if (bullet_dir == 3) bullet_x -= 4;
    if (bullet_dir == 1) bullet_x += 4;
    if (bullet_x < 4 || bullet_x > 121 || bullet_y < 18 ||
        bullet_y > 185 || hits_obstacle(bullet_x, bullet_y, 3, 3)) {
        bullet_on = 0;
        return;
    }
    for (i = 0; i < 3; i++)
        if (robot_alive[i] &&
            boxes_overlap(bullet_x, bullet_y, 3, 3,
                          robot_x[i] - 2, robot_y[i] - 4, 12, 16)) {
            robot_alive[i] = 0;
            bullet_on = 0;
            robots_killed++;
            hud_level = -1;             /* forca redesenho do contador */
            add_score(100);
            sfx_start(2);
            return;
        }
}

/* devolve 1 se algum robo ou a sombra pegou o detetive */
static int update_enemies(void)
{
    int i, nx, ny, speed;
    speed = level >= 3 ? 1 : 0;         /* nivel 3+: robos todo quadro */
    for (i = 0; i < 3; i++) {
        if (!robot_alive[i])
            continue;
        if (((frame_no + i) & 1) && !speed)
            continue;                   /* robos: 1 px a cada 2 quadros */
        nx = robot_x[i];
        ny = robot_y[i];
        if (robot_kind[i] == 0) {
            nx += robot_dir[i];
        } else if (robot_kind[i] == 1) {
            ny += robot_dir[i];
        } else {                        /* cacador: eixo maior */
            int dx = hero_x - robot_x[i];
            int dy = hero_y - robot_y[i];
            int adx = dx < 0 ? -dx : dx;
            int ady = dy < 0 ? -dy : dy;
            if (adx >= ady)
                nx += dx > 0 ? 1 : -1;
            else
                ny += dy > 0 ? 1 : -1;
        }
        if (nx < 6 || nx > 114 || ny < 22 || ny > 174 ||
            hits_obstacle(nx, ny, 8, 12)) {
            robot_dir[i] = -robot_dir[i];
        } else {
            robot_x[i] = nx;
            robot_y[i] = ny;
        }
    }
    /* a sombra: aparece se demorar na sala, atravessa moveis */
    linger_frames++;
    if (!shadow_on) {
        int limit = (26 - level * 2) * 30;
        if (limit < 360) limit = 360;
        if (linger_frames >= limit) {
            shadow_on = 1;
            shadow_x = hero_x < 64 ? 108 : 12;
            shadow_y = hero_y < 100 ? 160 : 30;
            sfx_start(6);
        }
    } else if ((frame_no & 1) == 0) {
        if (shadow_x < hero_x) shadow_x++;
        if (shadow_x > hero_x) shadow_x--;
        if (shadow_y < hero_y) shadow_y++;
        if (shadow_y > hero_y) shadow_y--;
    }
    if (invuln > 0)
        return 0;
    for (i = 0; i < 3; i++)
        if (robot_alive[i] &&
            boxes_overlap(hero_x + 1, hero_y + 1, HERO_W - 2,
                          HERO_H - 2, robot_x[i], robot_y[i], 8, 12))
            return 1;
    if (shadow_on &&
        boxes_overlap(hero_x + 1, hero_y + 1, HERO_W - 2, HERO_H - 2,
                      shadow_x, shadow_y, 8, 12))
        return 1;
    return 0;
}

static void banner(const char *line1, const char *line2, int frames)
{
    int i;
    rect_fast(14, 66, 100, 52, COL_GREEN);
    rect_fast(16, 68, 96, 48, COL_BLUE);
    draw_text_c(78, line1, COL_YELLOW, 2);
    draw_text_c(98, line2, COL_GREEN, 1);
    for (i = 0; i < frames; i++) {
        sfx_tick(1);
        frame_wait();
        frame_no++;
    }
    draw_scene();
}

/* joga uma partida; devolve 1 = venceu um nivel ao menos e acabou
 * sem vidas depois, 0 = fim sem trofeu (titulo mostra o placar) */
static int play_game(void)
{
    int prev_input = 0xFFFF;
    unsigned int last_ticks = ticks;
    int won_level = 0;

    score = 0;
    lives = 3;
    level = 1;
    keys_held = 0;
    keys_found = 0;
    robots_killed = 0;
    shots_fired = 0;
    item_taken = 0;
    unlocked = 0;
    room_no = 0;
    hero_x = 16; hero_y = 98;
    facing = 1;
    invuln = 60;
    fire_cool = 0;
    setup_room();
    draw_scene();

    while (lives > 0) {
        int input, dt, step, result = 0;
        unsigned int now = ticks;
        dt = (int)((now - last_ticks) / 12U);
        last_ticks = now;
        if (dt < 1) dt = 1;
        if (dt > 3) dt = 3;
        frame_no++;

        if (room_no != drawn_room) {    /* poke/transicao externa */
            setup_room();
            draw_scene();
        }
        input = read_input();
        erase_entities();
        for (step = 0; step < dt && result == 0; step++) {
            int fire_edge = step == 0 &&
                ((input & MOVE_FIRE) && !(prev_input & MOVE_FIRE));
            result = update_hero(input, fire_edge);
            if (result == 0) {
                update_bullet();
                if (update_enemies())
                    result = 1;
            }
            if (invuln > 0)
                invuln--;
        }
        prev_input = input;

        if (result == 2) {              /* trofeu: proximo nivel */
            won_level = 1;
            level++;
            item_taken = 0;
            unlocked = 0;
            room_no = 0;
            hero_x = 16; hero_y = 98;
            facing = 1;
            invuln = 90;
            setup_room();
            draw_entities();
            draw_hud(0);
            sfx_start(7);
            banner("NIVEL COMPLETO!", "ROBOS MAIS RAPIDOS", 70);
            sound_off();
            prev_input = 0xFFFF;
            last_ticks = ticks;
            continue;
        }
        if (result == 1) {              /* morreu */
            lives--;
            draw_entities();
            draw_hud(0);
            sfx_start(4);
            banner(lives > 0 ? "PEGO!" : "FIM DA LINHA",
                   "A SOMBRA VENCEU ESTA", 50);
            sound_off();
            if (lives <= 0)
                return won_level;
            room_no = 0;
            hero_x = 16; hero_y = 98;
            facing = 1;
            invuln = 90;
            setup_room();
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
    return won_level;
}

/* ---------------- titulo e fim de jogo -------------------------- */
static void draw_title(void)
{
    room_no = 5;
    level = 1;
    score = 0; lives = 3; keys_held = 0; robots_killed = 0;
    item_taken = 0; unlocked = 0;
    setup_room();
    draw_scene();
    rect_fast(0, 0, 128, 14, COL_BLUE);
    rect_fast(20, 18, 88, 40, COL_BLUE);    /* fundo limpo do titulo */
    draw_text_c(24, "SHAMUS", COL_RED, 3);
    draw_text_c(22, "SHAMUS", COL_YELLOW, 3);
    draw_text_c(42, "MC-1000", COL_YELLOW, 2);
    hero_x = 24; hero_y = 98; facing = 1; invuln = 0;
    shadow_on = 1; shadow_x = 92; shadow_y = 98;
    draw_entities();
    rect_fast(0, 128, 128, 56, COL_BLUE);
    draw_text_c(132, "16 SALAS - ROBOS - CHAVES", COL_YELLOW, 1);
    draw_text_c(142, "ABRA O COFRE E PEGUE O TROFEU", COL_GREEN, 1);
    draw_text_c(152, "NAO DEMORE: A SOMBRA VEM", COL_RED, 1);
    draw_text_c(162, "O P Q A MOVE - M ATIRA", COL_GREEN, 1);
    draw_text_c(172, "MARCELO COELHO SILVA", COL_YELLOW, 1);
    if (hi_score > 0) {
        draw_text(30, 182, "RECORDE", COL_GREEN, 1);
        draw_num(62, 182, hi_score, 5, COL_YELLOW);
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
            rect_fast(8, 182, 112, 7, COL_BLUE);
            if (hi_score > 0 && ((frame_no >> 4) & 1) == 0) {
                draw_text(30, 183, "RECORDE", COL_GREEN, 1);
                draw_num(62, 183, hi_score, 5, COL_YELLOW);
            } else if ((frame_no >> 4) & 1) {
                draw_text_c(183, "M TECLADO - FOGO JOYSTICK",
                            COL_YELLOW, 1);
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
        draw_text_c(64, "CASO RESOLVIDO", COL_RED, 1);
        draw_text_c(62, "CASO RESOLVIDO", COL_YELLOW, 1);
    } else {
        draw_text_c(64, "FIM DE JOGO", COL_RED, 2);
        draw_text_c(62, "FIM DE JOGO", COL_YELLOW, 2);
    }
    draw_text(30, 82, "PONTOS", COL_GREEN, 1);
    draw_num(58, 82, score, 5, COL_YELLOW);
    draw_text(30, 92, "NIVEL", COL_GREEN, 1);
    draw_num(58, 92, (unsigned int)level, 1, COL_YELLOW);
    draw_text(30, 102, "ROBOS", COL_GREEN, 1);
    draw_num(58, 102, (unsigned int)robots_killed, 2, COL_YELLOW);
    draw_text(30, 112, "RECORDE", COL_GREEN, 1);
    draw_num(62, 112, hi_score, 5, COL_YELLOW);
    if (score >= hi_score && score > 0)
        draw_text_c(122, "NOVO RECORDE!", COL_RED, 1);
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
