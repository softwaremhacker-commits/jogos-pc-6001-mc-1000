/*
 * TENNIS MC-1000 - conversao homebrew para o CCE MC-1000
 * -------------------------------------------------------
 * Implementacao ORIGINAL, escrita do zero em C (z88dk, alvo
 * +mc1000), a partir de descricoes publicas de Tennis (cartucho
 * norte-americano provavel do NEC PC-6001, NEC EUA a confirmar,
 * listado no manual de The Curse of Crowley Manor; nao confundir
 * com Love Match Tennis, fora do nucleo do catalogo). Nenhuma
 * ROM, codigo, arte ou som do original foi copiado; quadra,
 * desenhos, fisica, IA e sons sao originais, texto em ingles.
 * Sequencia 14 do conjunto "Jogos PC 6001 - MC 1000".
 * Preparado pelo Dr. Marcelo Coelho Silva, advogado OAB-ES 28266.
 *
 * Motor reaproveitado dos portes anteriores do conjunto (provados
 * no MAME4droid do Marcelo): modo de jogo do MC-1000 (fita
 * principal -subtype=gaming/TLOAD, pagina 0x0100 reinicializada,
 * placar espelhado em MC_SCOREA/B, IRQ da ROM nao encadeada),
 * IRQ propria de 368 Hz so contando ticks, matriz lida direto
 * pelo AY-3-8910 reescrevendo o reg7 a cada varredura, modo de
 * entrada escolhido por quem comeca (M/espaco = teclado, fogo =
 * joystick; Q e eletricamente o "baixo" do joystick 1), desenho
 * incremental com save-under (quadra desenhada uma vez; so os
 * retangulos de jogadores/bola/sombra sao restaurados) e
 * temporizacao compensada por dt.
 *
 * Video: CG6 128x192/4 cores, porta 0x80=0x98, CSS=0 (verde,
 * amarelo, azul, vermelho). A quadra vertical cabe bem em 128 px
 * de largura (linhas de simples/duplas e caixas de saque
 * legiveis) e a cor separa o que o RG6/HGR 256x192 monocromatico
 * misturaria: quadra verde, linhas amarelas, exterior azul,
 * rede vermelha, jogador de vermelho, CPU de azul/amarelo e bola
 * amarela com centro vermelho (com sombra no chao marcando a
 * altura). RG6 daria linhas mais finas, mas jogadores, bola e
 * linhas teriam todos a mesma cor - pior para ler o rally.
 *
 * Regras (formato enxuto): voce embaixo, CPU em cima. Saque
 * alterna a cada game, lado deuce/ad pela paridade dos pontos,
 * caixa de saque diagonal, falta e dupla falta. Rebatida com
 * M/fogo quando a bola esta ao alcance (vale voleio e depois do
 * quique; segundo quique perde o ponto; bola fora ou na rede
 * perde o ponto). Angulo: esquerda/direita miram os cantos, sem
 * direcao o angulo sai do deslocamento da bola no corpo. Forca:
 * cima = pancada forte e funda (mais erro se esticado), baixo =
 * lob alto e fundo, nada = bola normal. No saque, esquerda/
 * direita miram dentro da caixa, cima = saque forte, baixo =
 * saque seguro; cima+lado = excesso, falta. Placar de tenis
 * 15/30/40, deuce e vantagem; game com 4 pontos e 2 de diferenca;
 * set = primeiro a 3 games; partida = melhor de 3 sets.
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
/* quadra (pixels CG6) */
#define CT_DBL_L    14
#define CT_DBL_R    114
#define CT_SGL_L    24
#define CT_SGL_R    104
#define CT_TOP      26
#define CT_BOT      174
#define CT_NET      100
#define CT_SERV_T   66
#define CT_SERV_B   134
#define CT_CX       64

/* game_state */
#define ST_TITLE 0
#define ST_SERVE 1
#define ST_PLAY  2
#define ST_POINT 3
#define ST_END   4

static void plot(int x, int y, unsigned char c);
static void rect_fast(int x, int y, int w, int h, unsigned char c);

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
    {'J', {3,1,1,5,2}}, {'K', {5,5,6,5,5}}, {'L', {4,4,4,4,7}},
    {'M', {5,7,7,5,5}}, {'N', {5,7,7,7,5}}, {'O', {2,5,5,5,2}},
    {'P', {6,5,6,4,4}}, {'Q', {2,5,5,6,3}}, {'R', {6,5,6,5,5}},
    {'S', {3,4,2,1,6}}, {'T', {7,2,2,2,2}}, {'U', {5,5,5,5,7}},
    {'V', {5,5,5,5,2}}, {'W', {5,5,7,7,5}}, {'X', {5,5,2,5,5}},
    {'Y', {5,5,2,2,2}}, {'Z', {7,1,2,4,7}},
    {'-', {0,0,7,0,0}}, {'+', {0,2,7,2,0}}, {'!', {2,2,2,0,2}},
    {':', {0,2,0,2,0}}, {'/', {1,1,2,4,4}}, {'.', {0,0,0,0,2}},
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
 * Y1 (0xFD): A=01 I/joy-up=02 Q/joy-down=04 Y/joy-left=08
 *            1/joy-right=10 9/fire=20
 * Y0 (0xFE): P=04   Y5 (0xDF): M=02   Y7 (0x7F): O=02
 * Y4 (0xEF): space=08
 * Digitos: 0-7 = coluna 4 (bit 0x10), linhas 0-7;
 *          8 = linha 0 bit 0x20, 9 = linha 1 bit 0x20. */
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
    int i;
    static const unsigned char keys[4][3] = {
        {0x7F, 0x02, MOVE_LEFT},   /* O */
        {0xFE, 0x04, MOVE_RIGHT},  /* P */
        {0xDF, 0x02, MOVE_FIRE},   /* M */
        {0xEF, 0x08, MOVE_FIRE}    /* space */
    };
    if (y1 & 0x02) input |= MOVE_UP;      /* joystick up or I */
    if (y1 & 0x04)                        /* Q = joystick down */
        input |= control_joystick_mode ? MOVE_DOWN : MOVE_UP;
    if (y1 & 0x01) input |= MOVE_DOWN;    /* A */
    if (y1 & 0x08) input |= MOVE_LEFT;    /* joystick left or Y */
    if (y1 & 0x10) input |= MOVE_RIGHT;   /* joystick right or 1 */
    input_fire_joy = 0;
    if (y1 & 0x20) {                      /* fire or 9 */
        input_fire_joy = 1;
        input |= MOVE_FIRE;
    }
    input_fire_key = 0;
    for (i = 0; i < 4; i++)
        if (scan_line(keys[i][0]) & keys[i][1]) {
            input |= keys[i][2];
            if (keys[i][2] == MOVE_FIRE)
                input_fire_key = 1;
        }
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
 * Canal A: efeitos. Ruido no canal C: batida na bola/rede.
 * Mixer 0x5C: IOA saida, IOB entrada, tom A ligado, ruido no C.
 * A varredura da matriz reescreve este valor no reg7. */
static int sfx_frames;
static int sfx_kind; /*1 hit 2 bounce 3 net/fault 4 point 5 fanfare*/

static void ay_write(unsigned char reg, unsigned char val)
{
    z80_outp(0x20, reg);
    z80_outp(0x60, val);
}

static void ay_tone(int chan, int period, int vol)
{
    ay_write((unsigned char)(chan * 2),
             (unsigned char)(period & 0xFF));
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

static void sfx_start(int kind)
{
    sfx_kind = kind;
    sfx_frames = (kind == 1) ? 7 : (kind == 2) ? 5 :
                 (kind == 3) ? 22 : (kind == 4) ? 36 : 80;
}

static void sfx_tick(int dt)
{
    if (sfx_frames <= 0)
        return;
    sfx_frames -= dt;
    if (sfx_frames <= 0) {
        ay_tone(0, 0, 0);
        ay_noise(16, 0);
    } else if (sfx_kind == 1) {          /* raquetada: thock */
        ay_noise(3, 12);
        ay_tone(0, 460, 8);
    } else if (sfx_kind == 2) {          /* quique */
        ay_tone(0, 640, 7);
    } else if (sfx_kind == 3) {          /* rede/falta */
        ay_noise(11, 10);
        ay_tone(0, 300, 6);
    } else if (sfx_kind == 4) {          /* ponto */
        ay_tone(0, 255 - ((36 - sfx_frames) / 9) * 36, 11);
    } else {                             /* fanfarra da partida */
        ay_tone(0, 255 - ((80 - sfx_frames) / 16) * 34, 11);
    }
}

/* ---------------- estado exposto (smoke test le pelo .map) --- */
int game_state;
int player_x, player_y;         /* pes do jogador, pixels */
int cpu_x, cpu_y;
int ball_x, ball_y, ball_z;     /* sombra no chao + altura, pixels */
int pts_p, pts_c;               /* pontos no game (0,1,2,3...) */
int games_p, games_c;           /* games no set (primeiro a 3) */
int sets_p, sets_c;             /* sets (melhor de 3) */
int server;                     /* 0 = voce, 1 = CPU */
int faults;                     /* faltas no saque atual */
int last_hitter;                /* 0 = voce, 1 = CPU */
int hits_count;                 /* raquetadas na partida */
int serves_count;
int points_p, points_c;         /* pontos totais na partida */
int bx, by, bz;                 /* bola em ponto fixo x64 */
int vx, vy, vz;                 /* velocidade x64 por quadro */
int bounces;                    /* quiques desde a ultima batida */
int is_serve_shot;
int shot_tx, shot_ty;           /* alvo (ponto de quique) do golpe */
unsigned int rng_state;

static int pf_x, pf_y;          /* jogador x64 */
static int cf_x, cf_y;          /* CPU x64 */
static int frame_no;
static int point_timer;
static int cpu_serve_timer;
static int cpu_react;           /* atraso de reacao da CPU */
static int cpu_err_x;           /* erro de leitura da CPU no golpe */
static int swing_cooldown;
static int match_over;
static int fault_pending;
static const char *hud_msg;
static int hud_dirty;
static int dyn_on;
static int d_px, d_py, d_cx, d_cy;      /* posicoes desenhadas */
static int d_bx, d_by, d_sx, d_sy;      /* bola desenhada/sombra */

static int iabs(int v) { return v < 0 ? -v : v; }
static int clampi(int v, int lo, int hi)
{
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

static int rand100(void)
{
    rng_state ^= rng_state << 7;
    rng_state ^= rng_state >> 9;
    rng_state ^= rng_state << 8;
    return (int)((rng_state >> 8) % 100U);
}

static void mirror_score(void)
{
    *(volatile unsigned char *)0x0123 =
        (unsigned char)(sets_p * 10 + games_p);
    *(volatile unsigned char *)0x0124 =
        (unsigned char)(sets_c * 10 + games_c);
}

/* ---------------- quadra: fundo estatico ----------------
 * court_at e a fonte unica da cor do fundo: desenha a quadra e
 * restaura os retangulos dos sprites (save-under) sem apagar a
 * tela toda. */
static unsigned char court_at(int x, int y)
{
    if (y < HUD_H)
        return COL_BLUE;
    /* rede: faixa vermelha com topo amarelo e postes */
    if (y >= CT_NET - 1 && y <= CT_NET + 1 &&
        x >= CT_DBL_L - 2 && x <= CT_DBL_R + 2) {
        if (y == CT_NET - 1)
            return COL_YELLOW;
        if (x == CT_DBL_L - 2 || x == CT_DBL_R + 2)
            return COL_YELLOW;
        return (x & 1) ? COL_RED : COL_BLUE;
    }
    if (x < CT_DBL_L || x > CT_DBL_R || y < CT_TOP || y > CT_BOT)
        return COL_BLUE;
    /* linhas amarelas */
    if (x == CT_DBL_L || x == CT_DBL_R ||
        x == CT_SGL_L || x == CT_SGL_R ||
        y == CT_TOP || y == CT_BOT)
        return COL_YELLOW;
    if ((y == CT_SERV_T || y == CT_SERV_B) &&
        x >= CT_SGL_L && x <= CT_SGL_R)
        return COL_YELLOW;
    if (x == CT_CX && y >= CT_SERV_T && y <= CT_SERV_B)
        return COL_YELLOW;
    /* marcas centrais das linhas de fundo */
    if (x == CT_CX && (y <= CT_TOP + 3 || y >= CT_BOT - 3))
        return COL_YELLOW;
    return COL_GREEN;
}

static void draw_court(void)
{
    int x, y;
    rect_fast(0, HUD_H, 128, 192 - HUD_H, COL_BLUE);
    rect_fast(CT_DBL_L, CT_TOP, CT_DBL_R - CT_DBL_L + 1,
              CT_BOT - CT_TOP + 1, COL_GREEN);
    /* linhas */
    rect_fast(CT_DBL_L, CT_TOP, 1, CT_BOT - CT_TOP + 1, COL_YELLOW);
    rect_fast(CT_DBL_R, CT_TOP, 1, CT_BOT - CT_TOP + 1, COL_YELLOW);
    rect_fast(CT_SGL_L, CT_TOP, 1, CT_BOT - CT_TOP + 1, COL_YELLOW);
    rect_fast(CT_SGL_R, CT_TOP, 1, CT_BOT - CT_TOP + 1, COL_YELLOW);
    rect_fast(CT_DBL_L, CT_TOP, CT_DBL_R - CT_DBL_L + 1, 1, COL_YELLOW);
    rect_fast(CT_DBL_L, CT_BOT, CT_DBL_R - CT_DBL_L + 1, 1, COL_YELLOW);
    rect_fast(CT_SGL_L, CT_SERV_T, CT_SGL_R - CT_SGL_L + 1, 1, COL_YELLOW);
    rect_fast(CT_SGL_L, CT_SERV_B, CT_SGL_R - CT_SGL_L + 1, 1, COL_YELLOW);
    rect_fast(CT_CX, CT_SERV_T, 1, CT_SERV_B - CT_SERV_T + 1, COL_YELLOW);
    rect_fast(CT_CX, CT_TOP, 1, 4, COL_YELLOW);
    rect_fast(CT_CX, CT_BOT - 3, 1, 4, COL_YELLOW);
    /* rede por cima */
    for (y = CT_NET - 1; y <= CT_NET + 1; y++)
        for (x = CT_DBL_L - 2; x <= CT_DBL_R + 2; x++)
            plot(x, y, court_at(x, y));
    dyn_on = 0;
}

/* ---------------- sprites (save-under) ---------------- */
/* restaura um retangulo do fundo por faixas (rect_fast), sem
 * court_at pixel a pixel: azul fora, verde dentro da quadra e
 * as linhas/rede que cruzarem o retangulo */
static void erase_rect(int x0, int y0, int w, int h)
{
    static const unsigned char vlines[5] =
        { CT_DBL_L, CT_SGL_L, CT_CX, CT_SGL_R, CT_DBL_R };
    static const unsigned char hlines[4] =
        { CT_TOP, CT_SERV_T, CT_SERV_B, CT_BOT };
    int x1 = x0 + w - 1, y1 = y0 + h - 1;
    int i, lx, ly, a, b;
    rect_fast(x0, y0, w, h, COL_BLUE);
    a = x0 > CT_DBL_L ? x0 : CT_DBL_L;
    b = x1 < CT_DBL_R ? x1 : CT_DBL_R;
    if (b >= a) {
        int c = y0 > CT_TOP ? y0 : CT_TOP;
        int d = y1 < CT_BOT ? y1 : CT_BOT;
        if (d >= c)
            rect_fast(a, c, b - a + 1, d - c + 1, COL_GREEN);
    }
    for (i = 0; i < 5; i++) {
        lx = vlines[i];
        if (lx < x0 || lx > x1)
            continue;
        a = y0; b = y1;
        if (lx == CT_CX) {              /* linha central de saque */
            if (a < CT_SERV_T) a = CT_SERV_T;
            if (b > CT_SERV_B) b = CT_SERV_B;
            if (y0 <= CT_TOP + 3 && y1 >= CT_TOP) {
                int c = y0 > CT_TOP ? y0 : CT_TOP;
                int d = y1 < CT_TOP + 3 ? y1 : CT_TOP + 3;
                rect_fast(lx, c, 1, d - c + 1, COL_YELLOW);
            }
            if (y1 >= CT_BOT - 3 && y0 <= CT_BOT) {
                int c = y0 > CT_BOT - 3 ? y0 : CT_BOT - 3;
                int d = y1 < CT_BOT ? y1 : CT_BOT;
                rect_fast(lx, c, 1, d - c + 1, COL_YELLOW);
            }
        } else {
            if (a < CT_TOP) a = CT_TOP;
            if (b > CT_BOT) b = CT_BOT;
        }
        if (b >= a)
            rect_fast(lx, a, 1, b - a + 1, COL_YELLOW);
    }
    for (i = 0; i < 4; i++) {
        ly = hlines[i];
        if (ly < y0 || ly > y1)
            continue;
        a = x0; b = x1;
        if (ly == CT_SERV_T || ly == CT_SERV_B) {
            if (a < CT_SGL_L) a = CT_SGL_L;
            if (b > CT_SGL_R) b = CT_SGL_R;
        } else {
            if (a < CT_DBL_L) a = CT_DBL_L;
            if (b > CT_DBL_R) b = CT_DBL_R;
        }
        if (b >= a)
            rect_fast(a, ly, b - a + 1, 1, COL_YELLOW);
    }
    if (y1 >= CT_NET - 1 && y0 <= CT_NET + 1) {
        int c = y0 > CT_NET - 1 ? y0 : CT_NET - 1;
        int d = y1 < CT_NET + 1 ? y1 : CT_NET + 1;
        int x, y;
        for (y = c; y <= d; y++)
            for (x = x0; x <= x1; x++)
                plot(x, y, court_at(x, y));
    }
}

/* tenista de 13x19 com centro nos pes (x,y); raquete a direita
 * do jogador, a esquerda da CPU (espelhado) */
static void draw_player_sprite(int x, int y, int is_cpu)
{
    unsigned char shirt = is_cpu ? COL_BLUE : COL_RED;
    unsigned char trim = is_cpu ? COL_YELLOW : COL_BLUE;
    int rx = is_cpu ? x - 6 : x + 5;
    rect_fast(x - 1, y - 18, 3, 3, COL_YELLOW);     /* cabeca */
    rect_fast(x - 3, y - 15, 7, 6, shirt);          /* camisa */
    rect_fast(x - 3, y - 10, 7, 1, trim);
    rect_fast(x - 2, y - 9, 5, 3, trim);            /* shorts */
    rect_fast(x - 3, y - 6, 2, 6, COL_YELLOW);      /* pernas */
    rect_fast(x + 1, y - 6, 2, 6, COL_YELLOW);
    /* braco + raquete */
    rect_fast(is_cpu ? x - 5 : x + 3, y - 14, 3, 2, COL_YELLOW);
    plot(rx, y - 18, COL_YELLOW);
    plot(rx + 1, y - 18, COL_YELLOW);
    plot(rx - 1, y - 17, COL_YELLOW);
    plot(rx + 2, y - 17, COL_YELLOW);
    plot(rx - 1, y - 15, COL_YELLOW);
    plot(rx + 2, y - 15, COL_YELLOW);
    plot(rx, y - 14, COL_YELLOW);
    plot(rx + 1, y - 14, COL_YELLOW);
    plot(rx, y - 13, COL_RED);
}

static void erase_dynamic(void)
{
    if (!dyn_on)
        return;
    dyn_on = 0;
    erase_rect(d_bx - 2, d_by - 2, 5, 5);
    erase_rect(d_sx - 2, d_sy - 1, 5, 3);
    erase_rect(d_px - 7, d_py - 19, 15, 20);
    erase_rect(d_cx - 7, d_cy - 19, 15, 20);
}

static void draw_dynamic(void)
{
    unsigned char shadow;
    d_px = player_x; d_py = player_y;
    d_cx = cpu_x;    d_cy = cpu_y;
    d_sx = ball_x;   d_sy = ball_y;
    d_bx = ball_x;   d_by = ball_y - ball_z;
    /* sombra: cor oposta ao fundo para ler a altura */
    shadow = court_at(d_sx, d_sy) == COL_BLUE ? COL_GREEN : COL_BLUE;
    rect_fast(d_sx - 1, d_sy, 3, 1, shadow);
    draw_player_sprite(d_cx, d_cy, 1);
    draw_player_sprite(d_px, d_py, 0);
    plot(d_bx, d_by - 1, COL_YELLOW);
    plot(d_bx - 1, d_by, COL_YELLOW);
    plot(d_bx, d_by, COL_RED);
    plot(d_bx + 1, d_by, COL_YELLOW);
    plot(d_bx, d_by + 1, COL_YELLOW);
    dyn_on = 1;
}

static void refresh_dynamic(void)
{
    int nby = ball_y - ball_z;
    if (dyn_on && d_px == player_x && d_py == player_y &&
        d_cx == cpu_x && d_cy == cpu_y &&
        d_bx == ball_x && d_by == nby &&
        d_sx == ball_x && d_sy == ball_y)
        return;
    erase_dynamic();
    draw_dynamic();
}

/* ---------------- HUD ---------------- */
static const char *pts_label(int p, int o)
{
    if (p >= 3 && o >= 3) {
        if (p == o) return "40";
        if (p > o) return "AD";
        return "40";
    }
    if (p == 0) return "0";
    if (p == 1) return "15";
    if (p == 2) return "30";
    return "40";
}

static void draw_hud(int force)
{
    if (!force && !hud_dirty)
        return;
    hud_dirty = 0;
    rect_fast(0, 0, 128, 8, COL_BLUE);
    draw_text(2, 2, "YOU", COL_GREEN, 1);
    draw_text(16, 2, pts_label(pts_p, pts_c), COL_YELLOW, 1);
    draw_text(28, 2, "G", COL_GREEN, 1);
    draw_num(32, 2, (unsigned int)games_p, 1, COL_YELLOW);
    draw_text(38, 2, "S", COL_GREEN, 1);
    draw_num(42, 2, (unsigned int)sets_p, 1, COL_YELLOW);
    if (server == 0)
        plot(50, 4, COL_RED);
    draw_text(78, 2, "CPU", COL_GREEN, 1);
    draw_text(92, 2, pts_label(pts_c, pts_p), COL_YELLOW, 1);
    draw_text(104, 2, "G", COL_GREEN, 1);
    draw_num(108, 2, (unsigned int)games_c, 1, COL_YELLOW);
    draw_text(114, 2, "S", COL_GREEN, 1);
    draw_num(118, 2, (unsigned int)sets_c, 1, COL_YELLOW);
    if (server == 1)
        plot(74, 4, COL_RED);
    rect_fast(0, 8, 128, 8, COL_BLUE);
    if (hud_msg)
        draw_text_c(10, hud_msg, COL_YELLOW, 1);
    mirror_score();
}

static void set_msg(const char *m)
{
    hud_msg = m;
    hud_dirty = 1;
}

/* ---------------- golpes, fisica e placar ----------------
 * Bola com altura: sombra em (ball_x,ball_y), bola desenhada
 * ball_z px acima. Todo golpe mira um ponto de quique (tx,ty)
 * com tempo de voo T quadros; vz sai da gravidade para pousar
 * no alvo. Lob = T longo (alto), pancada = T curto (rapida,
 * pode pegar a rede se batida de perto sem altura). */
#define GRAV 7                  /* x64 por quadro^2 */

static void sync_ball(void)
{
    ball_x = bx >> 6;
    ball_y = by >> 6;
    ball_z = bz >> 6;
    if (ball_z < 0) ball_z = 0;
}

static void sync_players(void)
{
    player_x = pf_x >> 6;
    player_y = pf_y >> 6;
    cpu_x = cf_x >> 6;
    cpu_y = cf_y >> 6;
}

/* dispara a bola do ponto atual rumo ao quique (tx,ty) em T
 * quadros; hitter 0=voce 1=CPU */
static void launch(int hitter, int tx, int ty, int flight, int serve)
{
    int dx = tx - ball_x;
    int dy = ty - ball_y;
    if (flight < 14) flight = 14;
    shot_tx = tx;
    shot_ty = ty;
    vx = dx * 64 / flight;
    vy = dy * 64 / flight;
    vz = GRAV * flight / 2;
    bz = 6 * 64;
    bounces = 0;
    is_serve_shot = serve;
    last_hitter = hitter;
    hits_count++;
    cpu_react = 7;
    cpu_err_x = rand100() % 13 - 6;
    sfx_start(1);
    game_state = ST_PLAY;
}

static void setup_serve(int keep_faults);
static void award_point(int winner, const char *msg);
static void fault_or_double(void);

static int deuce_side(void)
{
    return ((pts_p + pts_c) & 1) == 0;
}

/* posicoes de saque/recepcao; lado deuce/ad pela paridade */
static void setup_serve(int keep_faults)
{
    int deuce = deuce_side();
    if (!keep_faults)
        faults = 0;
    fault_pending = 0;
    if (server == 0) {
        pf_x = (deuce ? 78 : 50) << 6;
        pf_y = 184 << 6;
        cf_x = (deuce ? 46 : 82) << 6;
        cf_y = 34 << 6;
        set_msg(faults ? "2ND SERVE - M" : "YOUR SERVE - M");
    } else {
        cf_x = (deuce ? 50 : 78) << 6;
        cf_y = 32 << 6;
        pf_x = (deuce ? 82 : 46) << 6;
        pf_y = 180 << 6;
        cpu_serve_timer = 55;
        set_msg(faults ? "CPU 2ND SERVE" : "CPU TO SERVE");
    }
    vx = vy = vz = 0;
    bounces = 0;
    is_serve_shot = 0;
    game_state = ST_SERVE;
    sync_players();
    /* bola na mao do sacador */
    if (server == 0) {
        bx = pf_x + (5 << 6);
        by = pf_y - (8 << 6);
    } else {
        bx = cf_x - (5 << 6);
        by = cf_y - (8 << 6);
    }
    bz = 6 << 6;
    sync_ball();
    hud_dirty = 1;
}

static void start_match(void)
{
    pts_p = pts_c = 0;
    games_p = games_c = 0;
    sets_p = sets_c = 0;
    points_p = points_c = 0;
    hits_count = 0;
    serves_count = 0;
    server = 0;
    match_over = 0;
    draw_court();
    setup_serve(0);
    draw_hud(1);
    refresh_dynamic();
}

/* ponto decidido: atualiza 15/30/40, game (4 pts, 2 de
 * diferenca), set (primeiro a 3 games) e partida (2 sets) */
static void award_point(int winner, const char *msg)
{
    const char *m = msg;
    int game_won = 0;
    if (winner == 0) { pts_p++; points_p++; }
    else             { pts_c++; points_c++; }
    if ((pts_p >= 4 || pts_c >= 4) && iabs(pts_p - pts_c) >= 2)
        game_won = 1;
    if (game_won) {
        if (winner == 0) games_p++; else games_c++;
        pts_p = pts_c = 0;
        server = 1 - server;
        m = winner == 0 ? "GAME YOU!" : "GAME CPU";
        if (games_p >= 3 || games_c >= 3) {
            if (winner == 0) sets_p++; else sets_c++;
            games_p = games_c = 0;
            m = winner == 0 ? "SET YOU!" : "SET CPU";
            if (sets_p >= 2 || sets_c >= 2) {
                match_over = 1;
                m = winner == 0 ? "MATCH YOU!" : "MATCH CPU";
            }
        }
    }
    set_msg(m);
    sfx_start(match_over ? 5 : 4);
    point_timer = match_over ? 110 : 75;
    game_state = ST_POINT;
    hud_dirty = 1;
}

static void fault_or_double(void)
{
    faults++;
    sfx_start(3);
    if (faults >= 2) {
        award_point(1 - server, "DOUBLE FAULT");
    } else {
        set_msg("FAULT");
        fault_pending = 1;
        point_timer = 55;
        game_state = ST_POINT;
        hud_dirty = 1;
    }
}

/* saque do jogador: lado mira dentro da caixa, cima = forte,
 * baixo = seguro, cima+lado = excesso (falta) */
static void player_serve(int input)
{
    int deuce = deuce_side();
    int tx = deuce ? 46 : 82;           /* centro da caixa */
    int ty = 82;
    int flight = 37;
    int side = 0;
    if (input & MOVE_LEFT)  { tx -= 11; side = 1; }
    if (input & MOVE_RIGHT) { tx += 11; side = 1; }
    if (input & MOVE_UP) {
        flight = 29;
        if (side)
            tx += (input & MOVE_LEFT) ? -16 : 16;   /* excesso */
    } else if (input & MOVE_DOWN) {
        flight = 46;
    }
    serves_count++;
    launch(0, tx, ty, flight, 1);
    set_msg("");
}

/* saque da CPU: 1o saque pode faltar; 2o e seguro e lento */
static void cpu_serve(void)
{
    int deuce = deuce_side();
    int tx = deuce ? 82 : 46;
    int ty = 118;
    int flight = 38;
    tx += (player_x < tx) ? 9 : -9;     /* longe do recebedor */
    if (faults == 0 && rand100() < 18) {
        ty = CT_SERV_B + 9;             /* longo: falta */
        flight = 33;
    } else if (faults > 0) {
        flight = 47;
        tx = deuce ? 82 : 46;
    }
    serves_count++;
    launch(1, tx, ty, flight, 1);
    set_msg("");
}

/* rebatida do jogador: angulo pelo lado segurado ou pelo
 * deslocamento da bola; cima = forte/fundo, baixo = lob */
static void player_hit(int input)
{
    int tx, ty, flight, dist, stretch;
    if (input & MOVE_LEFT)
        tx = 31;
    else if (input & MOVE_RIGHT)
        tx = 97;
    else
        tx = clampi(64 + (ball_x - player_x) * 4, 30, 98);
    ty = 40;
    dist = iabs(tx - ball_x) + iabs(ty - ball_y);
    flight = clampi(dist * 10 / 26, 26, 56);
    stretch = iabs(ball_x - player_x) + iabs(ball_y - (player_y - 6));
    if (input & MOVE_UP) {              /* pancada forte */
        ty = 30;
        flight = flight * 3 / 4;
        if (stretch > 13)
            ty -= 7;                    /* esticado: vai longo */
    } else if (input & MOVE_DOWN) {     /* lob alto e fundo */
        ty = 34;
        flight = flight * 3 / 2;
    }
    if (stretch > 15)                   /* no limite: espalha */
        tx += (tx < 64) ? -(stretch - 15) * 2 : (stretch - 15) * 2;
    launch(0, tx, ty, flight, 0);
}

/* rebatida da CPU: mira longe do jogador, erro cresce com o
 * esticamento e com a velocidade da bola que chega */
static void cpu_hit(void)
{
    int tx, ty, flight, dist, stretch, err;
    if (player_x < 56)
        tx = 94;
    else if (player_x > 72)
        tx = 34;
    else
        tx = (rand100() < 50) ? 36 : 92;
    ty = 164;
    if (player_y > 168 && rand100() < 22)
        ty = 122;                       /* curtinha */
    dist = iabs(tx - ball_x) + iabs(ty - ball_y);
    flight = clampi(dist * 10 / 25, 27, 56);
    stretch = iabs(ball_x - cpu_x) + iabs(ball_y - (cpu_y - 6));
    err = stretch * 3;
    if (iabs(vy) > 210)
        err += 14;
    if (rand100() < err) {
        if (rand100() < 50)
            tx += (tx < 64) ? -15 : 15; /* fora pelo lado */
        else
            ty += 13;                   /* longo */
    }
    launch(1, tx, ty, flight, 0);
}

static int ball_in_singles(int x, int y, int top_side)
{
    if (x < CT_SGL_L - 1 || x > CT_SGL_R + 1)
        return 0;
    if (top_side)
        return y >= CT_TOP - 1 && y < CT_NET;
    return y > CT_NET && y <= CT_BOT + 1;
}

static int serve_in_box(int x, int y)
{
    int deuce = deuce_side();
    if (server == 0) {                  /* caixa de cima */
        if (y < CT_SERV_T - 1 || y >= CT_NET)
            return 0;
        if (deuce)
            return x >= CT_SGL_L - 1 && x <= CT_CX;
        return x >= CT_CX && x <= CT_SGL_R + 1;
    }
    if (y <= CT_NET || y > CT_SERV_B + 1)
        return 0;
    if (deuce)
        return x >= CT_CX && x <= CT_SGL_R + 1;
    return x >= CT_SGL_L - 1 && x <= CT_CX;
}

/* um quadro de fisica da bola em jogo */
static void ball_step(void)
{
    int prev_y = ball_y;
    vz -= GRAV;
    bz += vz;
    bx += vx;
    by += vy;
    sync_ball();
    /* rede: cruzou o meio baixo demais */
    if (((prev_y < CT_NET && ball_y >= CT_NET) ||
         (prev_y > CT_NET && ball_y <= CT_NET)) &&
        bz < 6 * 64 && bounces == 0) {
        vx = vy = 0;
        vz = 0;
        bz = 0;
        sync_ball();
        if (is_serve_shot)
            fault_or_double();
        else
            award_point(1 - last_hitter, "INTO THE NET");
        return;
    }
    if (bz <= 0 && vz < 0) {
        bz = 0;
        bounces++;
        sync_ball();
        sfx_start(2);
        if (bounces == 1) {
            if (is_serve_shot) {
                if (!serve_in_box(ball_x, ball_y)) {
                    fault_or_double();
                    return;
                }
            } else if (!ball_in_singles(ball_x, ball_y,
                                         last_hitter == 0)) {
                award_point(1 - last_hitter, "OUT!");
                return;
            }
        } else {
            award_point(last_hitter,
                        last_hitter == 0 ? "POINT YOU" : "POINT CPU");
            return;
        }
        vz = -vz * 55 / 100;
        vx = vx * 85 / 100;
        vy = vy * 85 / 100;
    }
    /* bola escapou da tela depois de quicar dentro */
    if (bounces >= 1 &&
        (ball_x < 2 || ball_x > 126 || ball_y < 18 || ball_y > 190)) {
        award_point(last_hitter,
                    last_hitter == 0 ? "POINT YOU" : "POINT CPU");
    }
}

/* movimento da CPU: le o alvo do golpe, reage com atraso,
 * volta para casa quando a bola vai para o outro lado */
static void cpu_move(void)
{
    int tx = 64, ty = 38;
    int speed = 74 + sets_p * 7;        /* aperta se voce lidera */
    int dx, dy;
    if (game_state == ST_PLAY && last_hitter == 0) {
        if (cpu_react > 0) {
            cpu_react--;
            return;
        }
        if (bounces == 0) {
            tx = shot_tx + cpu_err_x;
            ty = shot_ty + 5;
        } else {
            tx = ball_x;
            ty = ball_y + 5;
        }
    } else if (game_state == ST_SERVE && server == 0) {
        tx = deuce_side() ? 46 : 82;
        ty = 34;
    }
    tx = clampi(tx, 10, 118);
    ty = clampi(ty, 30, 94);
    dx = (tx << 6) - cf_x;
    dy = (ty << 6) - cf_y;
    if (dx > speed) dx = speed;
    if (dx < -speed) dx = -speed;
    if (dy > speed) dy = speed;
    if (dy < -speed) dy = -speed;
    cf_x += dx;
    cf_y += dy;
    sync_players();
}

/* CPU rebate se alcanca (voleio so as vezes; o normal e
 * esperar o quique dentro da caixa/quadra) */
static void cpu_try_hit(void)
{
    if (game_state != ST_PLAY || last_hitter != 0)
        return;
    if (ball_y > CT_NET + 4)
        return;
    if (bounces == 0 && ball_y > CT_SERV_T)
        return;                         /* nao voleia na caixa */
    if (iabs(ball_x - cpu_x) <= 9 &&
        iabs(ball_y - (cpu_y - 6)) <= 11 && bz <= 17 * 64)
        cpu_hit();
}

/* ---------------- partida ---------------- */
static void player_move(int input, int dt)
{
    int sp = 96 * dt;                   /* 1,5 px/quadro */
    int dx = 0, dy = 0, axes = 0;
    if (input & MOVE_LEFT)  { dx -= sp; axes++; }
    if (input & MOVE_RIGHT) { dx += sp; axes++; }
    if (input & MOVE_UP)    { dy -= sp; axes++; }
    if (input & MOVE_DOWN)  { dy += sp; axes++; }
    if (axes == 2) {                    /* diagonal sem ganhar velocidade */
        dx = dx * 3 / 4;
        dy = dy * 3 / 4;
    }
    if (game_state == ST_SERVE && server == 0) {
        /* sacador anda so ao longo da linha de fundo, no seu lado */
        pf_x += dx;
        if (deuce_side())
            pf_x = clampi(pf_x, 66 << 6, 92 << 6);
        else
            pf_x = clampi(pf_x, 36 << 6, 62 << 6);
        pf_y = 184 << 6;
        bx = pf_x + (5 << 6);
        by = pf_y - (8 << 6);
        bz = 6 << 6;
        sync_ball();
    } else {
        pf_x = clampi(pf_x + dx, 8 << 6, 120 << 6);
        pf_y = clampi(pf_y + dy, 108 << 6, 188 << 6);
    }
    sync_players();
}

static int player_can_hit(void)
{
    if (last_hitter != 1 || ball_y < CT_NET - 4)
        return 0;
    if (iabs(ball_x - player_x) > 10)
        return 0;
    if (iabs(ball_y - (player_y - 6)) > 11)
        return 0;
    if (bz > 17 * 64)
        return 0;
    return 1;
}

static void play_match(void)
{
    int prev_input = 0xFFFF;
    unsigned int last_ticks = ticks;
    start_match();
    while (game_state != ST_END) {
        int input, dt, step;
        unsigned int now = ticks;
        dt = (int)((now - last_ticks) / 12U);
        last_ticks = now;
        if (dt < 1) dt = 1;
        if (dt > 3) dt = 3;
        input = read_input();
        rng_state += 0x9E37U;
        if (swing_cooldown > 0)
            swing_cooldown -= dt;
        if (game_state == ST_SERVE) {
            player_move(input, dt);
            cpu_move();
            if (server == 0) {
                if ((input & MOVE_FIRE) && !(prev_input & MOVE_FIRE))
                    player_serve(input);
            } else {
                cpu_serve_timer -= dt;
                if (cpu_serve_timer <= 0)
                    cpu_serve();
            }
        } else if (game_state == ST_PLAY) {
            player_move(input, dt);
            if ((input & MOVE_FIRE) && !(prev_input & MOVE_FIRE) &&
                swing_cooldown <= 0) {
                if (player_can_hit())
                    player_hit(input);
                else
                    swing_cooldown = 12;    /* passou no vazio */
            }
            for (step = 0; step < dt; step++) {
                if (game_state != ST_PLAY)
                    break;
                cpu_move();
                ball_step();
                if (game_state == ST_PLAY)
                    cpu_try_hit();
            }
        } else if (game_state == ST_POINT) {
            point_timer -= dt;
            if (point_timer <= 0) {
                if (fault_pending)
                    setup_serve(1);
                else if (match_over)
                    game_state = ST_END;
                else
                    setup_serve(0);
            }
        }
        prev_input = input;
        sfx_tick(dt);
        draw_hud(0);
        refresh_dynamic();
        frame_wait();
        frame_no++;
    }
}

/* ---------------- titulo e fim de partida ---------------- */
static void draw_title(void)
{
    pts_p = pts_c = games_p = games_c = sets_p = sets_c = 0;
    server = 0;
    hud_msg = "";
    draw_court();
    pf_x = 78 << 6; pf_y = 184 << 6;
    cf_x = 46 << 6; cf_y = 34 << 6;
    bx = pf_x + (5 << 6);
    by = pf_y - (8 << 6);
    bz = 6 << 6;
    sync_players();
    sync_ball();
    draw_hud(1);
    /* sem sprites no titulo: as caixas cobrem a quadra */
    rect_fast(14, 34, 100, 44, COL_BLUE);
    draw_text_c(40, "TENNIS", COL_RED, 3);
    draw_text_c(38, "TENNIS", COL_YELLOW, 3);
    draw_text_c(60, "MC-1000", COL_GREEN, 2);
    rect_fast(8, 116, 112, 62, COL_BLUE);
    draw_text_c(120, "O P Q A MOVE - M HIT", COL_GREEN, 1);
    draw_text_c(129, "UP POWER - DOWN LOB", COL_YELLOW, 1);
    draw_text_c(138, "SIDE AIMS THE CORNERS", COL_GREEN, 1);
    draw_text_c(147, "FIRST TO 3 GAMES", COL_YELLOW, 1);
    draw_text_c(156, "BEST OF 3 SETS", COL_GREEN, 1);
    draw_text_c(166, "DR MARCELO COELHO SILVA", COL_YELLOW, 1);
    draw_text_c(174, "OAB-ES 28266", COL_YELLOW, 1);
}

static void title_screen(void)
{
    int input, prev = 0xFFFF;
    game_state = ST_TITLE;
    draw_title();
    for (;;) {
        input = read_input();
        if ((input & MOVE_FIRE) && !(prev & MOVE_FIRE)) {
            control_joystick_mode = 0;
            if (input_fire_joy && !input_fire_key)
                control_joystick_mode = 1;
            return;
        }
        prev = input;
        frame_wait();
        frame_no++;
        if ((frame_no & 31) == 0) {
            rect_fast(8, 184, 112, 7, COL_BLUE);
            if ((frame_no >> 5) & 1)
                draw_text_c(185, "M KEYBOARD - FIRE JOYSTICK",
                            COL_YELLOW, 1);
        }
    }
}

static void end_screen(void)
{
    int input, prev = 0xFFFF;
    sfx_start(5);
    erase_dynamic();
    rect_fast(14, 52, 100, 76, COL_BLUE);
    if (sets_p > sets_c) {
        draw_text_c(60, "YOU WIN!", COL_RED, 2);
        draw_text_c(58, "YOU WIN!", COL_YELLOW, 2);
    } else {
        draw_text_c(60, "CPU WINS", COL_RED, 2);
        draw_text_c(58, "CPU WINS", COL_YELLOW, 2);
    }
    draw_text_c(78, "SETS", COL_GREEN, 1);
    draw_num(56, 88, (unsigned int)sets_p, 1, COL_YELLOW);
    draw_text(62, 88, "-", COL_GREEN, 1);
    draw_num(68, 88, (unsigned int)sets_c, 1, COL_YELLOW);
    draw_text_c(100, "POINTS", COL_GREEN, 1);
    draw_num(48, 110, (unsigned int)points_p, 2, COL_YELLOW);
    draw_text(58, 110, "-", COL_GREEN, 1);
    draw_num(64, 110, (unsigned int)points_c, 2, COL_YELLOW);
    rect_fast(8, 184, 112, 7, COL_BLUE);
    draw_text_c(185, "M OR FIRE - TITLE", COL_YELLOW, 1);
    mirror_score();
    for (;;) {
        input = read_input();
        if ((input & MOVE_FIRE) && !(prev & MOVE_FIRE))
            return;
        prev = input;
        sfx_tick(1);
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
    __asm__("\tdi\n");
    gaming_mode_init();
    z80_outp(0x80, 0x98);           /* MC6847 CG6, CSS=0 */
    ay_init();
    *(unsigned char *)0x0038 = 0xC3;
    *(unsigned int *)0x0039 = (unsigned int)tick_isr;
    ticks = 0;
    next_frame = 0;
    rng_state = 0xACE1U;
    __asm__("\tei\n");
    for (;;) {
        title_screen();
        play_match();
        end_screen();
    }
    return 0;
}
