/*
 * JINTORI GAME MC-1000 - conversao homebrew para o CCE MC-1000
 * ----------------------------------------------------------------
 * Recriacao ORIGINAL, escrita do zero em C (z88dk, alvo +mc1000),
 * das regras publicamente descritas do Jintori Game (Hudson,
 * NEC PC-6001 Mode 1): conquista de territorio estilo light-cycle.
 * Jogador e oponente(s) de computador correm sem parar deixando
 * rastro fora do proprio territorio; voltar ao territorio fecha
 * a area cercada, que e pintada da cor de quem cercou e pontua.
 * Bater em parede, em rastro (proprio ou alheio) ou no territorio
 * do oponente perde vida. O percentual do campo pintado decide a
 * fase: quem alcancar a meta primeiro vence a fase; a cada fase
 * os oponentes ficam mais rapidos (e da fase 2 em diante sao
 * dois). Nenhuma ROM foi baixada e nenhum codigo, desenho ou som
 * do original foi copiado: campo, cores e sons sao originais,
 * feitos para o hardware do MC-1000. Sequencia 04 do conjunto
 * "Jogos PC 6001 - MC 1000".
 * Credito: Preparado pelo Dr. Marcelo Coelho Silva, advogado
 * OAB-ES 28266.
 *
 * Motor reaproveitado dos portes provados (Freeway/H.E.R.O./
 * Pitfall!/Canyon Climber MC-1000, testados no MAME4droid):
 *  - Modo de jogo do MC-1000: fita principal -subtype=gaming
 *    (TLOAD, origem 0x0100, entrada 0x0200), pagina de variaveis
 *    0x0100-0x01FF reinicializada na partida, placar espelhado em
 *    MC_SCOREA/MC_SCOREB e IRQ da ROM NAO encadeada.
 *  - MC6847 em CG6: 128x192, 4 cores, VRAM em 0x8000, porta
 *    0x80 = 0x98 (CSS=0: verde/amarelo/azul/vermelho). CSS=0 e o
 *    certo aqui: verde = seu territorio, vermelho = territorio
 *    da CPU, azul = campo livre, amarelo = parede e cabecas. O
 *    CSS=1 (buff/ciano/magenta/laranja) tiraria o verde/vermelho
 *    que separam os dois lados de relance, justamente a leitura
 *    central do jogo. Rastro e o territorio da cor do dono com
 *    miolo azul, para nao confundir rastro com area pintada.
 *  - Desenho incremental: campo desenhado uma vez por fase;
 *    dentro da fase so as celulas que mudam (cabecas, rastro,
 *    area capturada) sao redesenhadas, celula a celula.
 *  - AY-3-8910 direto, reg7 reescrito a cada varredura da matriz.
 *  - Joystick 1 em paralelo a linha Y1 (sobe=I, desce=Q,
 *    esquerda=Y, direita=1, fogo=9). Quem comeca escolhe o modo:
 *    fogo = joystick (Q desce); M/espaco = teclado (Q sobe,
 *    A desce, O/P lados). Sem isso Q geraria sobe+desce.
 *  - IRQ propria de 368 Hz so contando ticks; movimento em
 *    passos de celula compensados por dt (quadros por passo).
 *
 * Campo: grade 32x40 de celulas de 4x4 px. Parede amarela na
 * borda; seu territorio comeca na faixa esquerda (3 colunas),
 * o da CPU na direita. Voce corre sem parar e nao pode inverter
 * o sentido de uma vez; vire com O/P/Q/A ou o joystick.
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

#define GW 32
#define GH 40
#define FIELD_Y 16
#define INTERIOR 1140        /* 30 x 38 celulas jogaveis */
#define MAXCPU 2

#define C_EMPTY 0
#define C_PTERR 1
#define C_CTERR 2
#define C_PTRAIL 3
#define C_CTRAIL 4
#define C_WALL 5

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
    {'X', {5,5,2,5,5}}, {'Z', {7,1,2,4,7}}, {'W', {5,5,7,7,5}},
    {'%', {5,1,2,4,5}},
    {0, {0,0,0,0,0}}
};

static unsigned char font_idx[64];      /* ch-32 -> posicao+1 */
static int font_idx_ready;

static void draw_text(int x, int y, const char *s, unsigned char c, int scale)
{
    int r, col;
    if (!font_idx_ready) {
        int i;
        font_idx_ready = 1;
        for (i = 0; font[i].ch; i++)
            if (font[i].ch >= 32 && font[i].ch < 96)
                font_idx[font[i].ch - 32] = (unsigned char)(i + 1);
    }
    for (; *s; s++) {
        const struct glyph *g = font;
        unsigned char fi = 0;
        if (*s >= 32 && *s < 96)
            fi = font_idx[*s - 32];
        if (fi)
            g = font + (fi - 1);
        if (scale == 1) {
            for (r = 0; r < 5; r++) {
                unsigned char bits = g->rows[r];
                if (bits & 4) plot(x, y + r, c);
                if (bits & 2) plot(x + 1, y + r, c);
                if (bits & 1) plot(x + 2, y + r, c);
            }
        } else {
            for (r = 0; r < 5; r++)
                for (col = 0; col < 3; col++)
                    if (g->rows[r] & (4 >> col))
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


/* sprites originais (mascara+dados, 2bpp CG6) */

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
 * Canal A: efeitos. Ruido no canal C: captura da CPU.
 * Mixer 0x5C: IOA saida (bit6=1), IOB entrada (bit7=0), tom A
 * ligado, tons B/C desligados, ruido so no C. A varredura da
 * matriz reescreve este mesmo valor no reg7. */
static int sfx_frames;
static int sfx_kind; /*1 virada 2 captura 3 CPU morre 4 morte
                        5 batida 6 fase vencida 7 captura da CPU*/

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
    else if (kind == 2) sfx_frames = 30;
    else if (kind == 3) sfx_frames = 12;
    else if (kind == 4) sfx_frames = 40;
    else if (kind == 5) sfx_frames = 8;
    else if (kind == 6) sfx_frames = 60;
    else sfx_frames = 14;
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
        ay_tone(0, 60 + sfx_frames * 18, 10);          /* virada */
    } else if (sfx_kind == 2) {
        ay_tone(0, 191 - ((30 - sfx_frames) / 8) * 32, 11);
    } else if (sfx_kind == 3) {
        ay_tone(0, 500 - sfx_frames * 20, 11);         /* CPU morre */
    } else if (sfx_kind == 4) {
        ay_tone(0, 100 + (40 - sfx_frames) * 14, 12);  /* morte */
    } else if (sfx_kind == 5) {
        ay_tone(0, 700, 12);                           /* batida */
        ay_noise(4, 8);
    } else if (sfx_kind == 6) {
        ay_tone(0, 255 - ((60 - sfx_frames) / 12) * 40, 11);
    } else {
        ay_noise(6, 10);                               /* captura da CPU */
    }
}

/* ---------------- estado exposto (smoke test le pelo .map) ------- */

/* ---------------- estado exposto (smoke test le pelo .map) ------- */
int player_x, player_y;         /* celula da cabeca do jogador */
int player_dir;                 /* 0 dir, 1 baixo, 2 esq, 3 cima */
int player_trail_len;
int cpu_x[MAXCPU], cpu_y[MAXCPU], cpu_dir[MAXCPU];
int cpu_count;                  /* 1 na fase 1, 2 da fase 2 em diante */
int cpu_speed;                  /* passos da CPU por 100 quadros */
unsigned int score;
int lives;
int level_no;
int player_pct, cpu_pct;        /* percentual do campo pintado */
int target_pct;                 /* meta da fase */
int player_cells, cpu_cells;
int deaths_count;
int captures_count;             /* fechamentos do jogador */
int cpu_captures_count;
int cpu_deaths;
int phases_cleared;

static unsigned int hi_score;
static int rng_state;
static int frame_no;
static int queued_dir;
static int player_timer;
static int cpu_timer[MAXCPU];
static int cpu_alive[MAXCPU];
static int cpu_respawn[MAXCPU];
static int cpu_trail_len[MAXCPU];
static int cpu_phase[MAXCPU];   /* 0 sai, 1 vertical, 2 volta */
static int cpu_wx[MAXCPU], cpu_wy[MAXCPU];
static int pending_result;      /* 1 morreu, 2 venceu, 3 CPU venceu */
static unsigned char grid[GW * GH];
/* fila circular do flood-fill; a marca de visitado e o bit alto
 * da propria celula livre (valores 0..5), sem vetor extra. */
static unsigned short bfs_queue[512];

static const signed char dir_dx[4] = {1, 0, -1, 0};
static const signed char dir_dy[4] = {0, 1, 0, -1};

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
}

static void mirror_score(void)
{
    *(volatile unsigned char *)0x0123 =
        (unsigned char)(score / 100 > 255 ? 255 : score / 100);
    *(volatile unsigned char *)0x0124 =
        (unsigned char)(hi_score / 100 > 255 ? 255 : hi_score / 100);
}

static int cell_at(int x, int y)
{
    if (x < 0 || x >= GW || y < 0 || y >= GH)
        return C_WALL;
    return grid[y * GW + x];
}

/* Celula de 4 px = exatamente 1 byte CG6 (4 px x 2 bpp): escrita
 * direta na VRAM, sem rect_fast. Rastro: cor do dono com miolo
 * azul nas duas linhas do meio. */
static void draw_cell(int x, int y)
{
    unsigned char *p = (unsigned char *)
        (0x8000 + FIELD_Y * 32 + (y << 7) + x);
    int c = grid[(y << 5) + x];
    unsigned char pat, mid;
    if (c == C_WALL) {
        pat = 0x55;                     /* amarelo */
        mid = pat;
    } else if (c == C_PTERR) {
        pat = 0x00;                     /* verde */
        mid = pat;
    } else if (c == C_CTERR) {
        pat = 0xFF;                     /* vermelho */
        mid = pat;
    } else if (c == C_PTRAIL) {
        pat = 0x00;
        mid = 0x28;                     /* verde azul azul verde */
    } else if (c == C_CTRAIL) {
        pat = 0xFF;
        mid = 0xE8;                     /* vermelho azul azul vermelho */
    } else {
        pat = 0xAA;                     /* azul */
        mid = pat;
    }
    p[0] = pat;
    p[32] = mid;
    p[64] = mid;
    p[96] = pat;
}

static void draw_head(int x, int y, unsigned char owner_col)
{
    unsigned char *p = (unsigned char *)
        (0x8000 + FIELD_Y * 32 + (y << 7) + x);
    unsigned char mid = (unsigned char)
        (0x40 | (owner_col << 4) | (owner_col << 2) | 0x01);
    p[0] = 0x55;                        /* amarelo */
    p[32] = mid;
    p[64] = mid;
    p[96] = 0x55;
}

static void draw_heads(void)
{
    int i;
    draw_head(player_x, player_y, COL_GREEN);
    for (i = 0; i < cpu_count; i++)
        if (cpu_alive[i])
            draw_head(cpu_x[i], cpu_y[i], COL_RED);
}

/* conta celulas de territorio em assembly (varredura em C da
 * grade inteira custa ~0,2 s por passagem no sccz80) */
static void recount_cells(void);
#asm
_recount_cells:
    ld hl,0
    ld (_player_cells),hl
    ld (_cpu_cells),hl
    ld hl,_grid
    ld bc,1280
recount_loop:
    ld a,(hl)
    cp 1
    jr z,recount_player
    cp 2
    jr z,recount_cpu
    jr recount_next
recount_player:
    push hl
    push bc
    ld hl,(_player_cells)
    inc hl
    ld (_player_cells),hl
    pop bc
    pop hl
    jr recount_next
recount_cpu:
    push hl
    push bc
    ld hl,(_cpu_cells)
    inc hl
    ld (_cpu_cells),hl
    pop bc
    pop hl
recount_next:
    inc hl
    dec bc
    ld a,b
    or c
    jr nz,recount_loop
    ret
#endasm

static void recount(void)
{
    recount_cells();
    /* celulas*100 estouraria o int de 16 bits; *10/114 e o mesmo */
    player_pct = player_cells * 10 / 114;
    cpu_pct = cpu_cells * 10 / 114;
}

/* HUD: pontos/vidas/fase em cima; percentuais e barra embaixo */
static int hud_score, hud_lives, hud_level, hud_ppct, hud_cpct;

static void draw_hud(int force)
{
    int i;
    if (force) {
        rect_fast(0, 0, 128, FIELD_Y, COL_BLUE);
        rect_fast(0, FIELD_Y - 1, 128, 1, COL_GREEN);
        draw_text(2, 2, "PONTOS", COL_GREEN, 1);
        draw_text(2, 9, "FASE", COL_GREEN, 1);
        draw_text(62, 2, "VIDAS", COL_GREEN, 1);
        draw_text(62, 9, "META", COL_GREEN, 1);
        rect_fast(0, 176, 128, 16, COL_BLUE);
        hud_score = hud_lives = hud_level = -1;
        hud_ppct = hud_cpct = -1;
    }
    if ((int)score != hud_score) {
        hud_score = (int)score;
        rect_fast(28, 2, 20, 5, COL_BLUE);
        draw_num(28, 2, score, 5, COL_YELLOW);
        mirror_score();
    }
    if (level_no != hud_level) {
        hud_level = level_no;
        rect_fast(20, 9, 8, 5, COL_BLUE);
        draw_num(20, 9, (unsigned int)level_no, 2, COL_YELLOW);
        rect_fast(82, 9, 16, 5, COL_BLUE);
        draw_num(82, 9, (unsigned int)target_pct, 2, COL_YELLOW);
        draw_text(90, 9, "%", COL_GREEN, 1);
    }
    if (lives != hud_lives) {
        hud_lives = lives;
        rect_fast(86, 1, 30, 6, COL_BLUE);
        for (i = 0; i < lives; i++) {
            if (i < 5) {
                rect_fast(86 + i * 6, 2, 4, 2, COL_YELLOW);
                rect_fast(86 + i * 6, 4, 4, 2, COL_GREEN);
            }
        }
    }
    if (player_pct != hud_ppct || cpu_pct != hud_cpct) {
        int pw, cw;
        hud_ppct = player_pct;
        hud_cpct = cpu_pct;
        rect_fast(0, 177, 128, 7, COL_BLUE);
        draw_text(2, 178, "VOCE", COL_GREEN, 1);
        draw_num(20, 178, (unsigned int)player_pct, 2, COL_YELLOW);
        draw_text(28, 178, "%", COL_GREEN, 1);
        draw_text(44, 178, "CPU", COL_RED, 1);
        draw_num(58, 178, (unsigned int)cpu_pct, 2, COL_YELLOW);
        draw_text(66, 178, "%", COL_RED, 1);
        draw_text(82, 178, "META", COL_GREEN, 1);
        draw_num(100, 178, (unsigned int)target_pct, 2, COL_YELLOW);
        draw_text(108, 178, "%", COL_GREEN, 1);
        pw = player_pct * 128 / 100;
        cw = cpu_pct * 128 / 100;
        rect_fast(0, 186, 128, 5, COL_BLUE);
        if (pw > 0)
            rect_fast(0, 186, pw, 5, COL_GREEN);
        if (cw > 0)
            rect_fast(128 - cw, 186, cw, 5, COL_RED);
        rect_fast(target_pct * 128 / 100, 185, 1, 7, COL_YELLOW);
        rect_fast(127 - target_pct * 128 / 100, 185, 1, 7, COL_YELLOW);
    }
}

static const unsigned char cell_pat[6] =
    {0xAA, 0x00, 0xFF, 0x00, 0xFF, 0x55};
static const unsigned char cell_mid[6] =
    {0xAA, 0x00, 0xFF, 0x28, 0xE8, 0x55};

static void draw_field(void)
{
    int y;
    unsigned char *g = grid;
    unsigned char *row = (unsigned char *)(0x8000 + FIELD_Y * 32);
    for (y = 0; y < GH; y++) {
        unsigned char *p = row;
        int x = GW;
        while (x--) {
            unsigned char c = *g++;
            p[0] = cell_pat[c];
            p[32] = cell_mid[c];
            p[64] = cell_mid[c];
            p[96] = cell_pat[c];
            p++;
        }
        row += 128;
    }
    draw_heads();
    draw_hud(1);
    draw_hud(0);
}

/* plano retangular da CPU: sai, sobe/desce, volta ao territorio */
static void cpu_new_plan(int i)
{
    int depth = 6 + rnd(11);            /* 6..16 colunas p/ dentro */
    int height = 6 + rnd(9);            /* 6..14 linhas */
    int ty;
    if (rnd(2))
        ty = cpu_y[i] - height;
    else
        ty = cpu_y[i] + height;
    if (ty < 2) ty = 2;
    if (ty > GH - 3) ty = GH - 3;
    cpu_phase[i] = 0;
    cpu_wx[i] = 28 - depth;
    cpu_wy[i] = cpu_y[i];
    cpu_respawn[i] = ty;                /* guarda o y da vertical */
}

static void cpu_spawn(int i)
{
    cpu_alive[i] = 1;
    cpu_x[i] = 28;
    cpu_y[i] = i ? 6 : 20;
    cpu_dir[i] = 2;
    cpu_trail_len[i] = 0;
    cpu_timer[i] = 2 + i * 2;
    cpu_new_plan(i);
    draw_head(cpu_x[i], cpu_y[i], COL_RED);
}

static void player_spawn(void)
{
    player_x = 3;
    player_y = 20;
    player_dir = 0;
    queued_dir = 0;
    player_trail_len = 0;
    player_timer = 4;
    draw_head(player_x, player_y, COL_GREEN);
}

static void reset_field(int draw)
{
    int x, y, i, idx = 0;
    for (y = 0; y < GH; y++) {
        for (x = 0; x < GW; x++) {
            int c = C_EMPTY;
            if (x == 0 || y == 0 || x == GW - 1 || y == GH - 1)
                c = C_WALL;
            else if (x <= 3)
                c = C_PTERR;
            else if (x >= 28)
                c = C_CTERR;
            grid[idx++] = (unsigned char)c;
        }
    }
    cpu_count = level_no >= 2 ? MAXCPU : 1;
    target_pct = 40 + (level_no - 1) * 5;
    if (target_pct > 60)
        target_pct = 60;
    {
        int step_frames = 6 - level_no; /* fase1:5 ... fase3+:3 */
        if (step_frames < 3)
            step_frames = 3;
        cpu_speed = 100 / step_frames;
    }
    pending_result = 0;
    player_spawn();
    for (i = 0; i < MAXCPU; i++) {
        if (i < cpu_count)
            cpu_spawn(i);
        else {
            cpu_alive[i] = 0;
            cpu_x[i] = -1;
            cpu_y[i] = -1;
        }
    }
    recount();
    if (draw)
        draw_field();
}

/* BFS de celulas livres a partir de start: marca o componente
 * com o bit alto das celulas e devolve o tamanho. Em assembly:
 * o componente maior tem ~900 celulas e em C (sccz80) a captura
 * pausava o jogo por segundos. Fila circular de 512 indices;
 * a fronteira de uma grade 32 de largura fica bem abaixo disso. */
static int flood_empty(int start);
#asm
_flood_empty:
    push ix
    ld ix,0
    add ix,sp
    ld l,(ix+4)         ; start
    ld h,(ix+5)
    pop ix
    ld (flood_cur),hl
    ld de,_grid
    add hl,de
    set 7,(hl)          ; bit7=visitado na passagem
    set 6,(hl)          ; bit6=componente atual
    ld hl,_bfs_queue
    ld (flood_head),hl
    ld de,(flood_cur)
    ld (hl),e
    inc hl
    ld (hl),d
    inc hl
    ld (flood_tail),hl
    ld hl,0
    ld (flood_count),hl
flood_loop:
    ld hl,(flood_head)
    ld de,(flood_tail)
    ld a,h
    cp d
    jr nz,flood_pop
    ld a,l
    cp e
    jr nz,flood_pop
    ld hl,(flood_count)
    ret
flood_pop:
    ld e,(hl)
    inc hl
    ld d,(hl)
    inc hl
    ld (flood_cur),de
    ld de,_bfs_queue+1024
    ld a,h
    cp d
    jr nz,flood_head_ok
    ld a,l
    cp e
    jr nz,flood_head_ok
    ld hl,_bfs_queue
flood_head_ok:
    ld (flood_head),hl
    ld hl,(flood_count)
    inc hl
    ld (flood_count),hl
    ld hl,(flood_cur)
    ld a,l
    and 31
    ld (flood_cx),a
    ; vizinho de cima: cur-32 (a parede da linha 0 barra)
    ld hl,(flood_cur)
    ld de,-32
    add hl,de
    call flood_try
    ; vizinho de baixo: cur+32
    ld hl,(flood_cur)
    ld de,32
    add hl,de
    call flood_try
    ; esquerda, se cx>0
    ld a,(flood_cx)
    or a
    jr z,flood_right
    ld hl,(flood_cur)
    dec hl
    call flood_try
flood_right:
    ld a,(flood_cx)
    cp 31
    jr z,flood_loop
    ld hl,(flood_cur)
    inc hl
    call flood_try
    jp flood_loop
; flood_try: HL=indice; se livre e sem marca, marca e enfileira
flood_try:
    push hl
    ld de,_grid
    add hl,de
    ld a,(hl)
    or a
    jr nz,flood_try_done
    set 7,(hl)
    set 6,(hl)
    pop hl
    push hl
    ld de,(flood_tail)
    ld a,l
    ld (de),a
    inc de
    ld a,h
    ld (de),a
    inc de
    ld hl,_bfs_queue+1024
    ld a,d
    cp h
    jr nz,flood_tail_ok
    ld a,e
    cp l
    jr nz,flood_tail_ok
    ld de,_bfs_queue
flood_tail_ok:
    ld (flood_tail),de
flood_try_done:
    pop hl
    ret
flood_cur: dw 0
flood_head: dw 0
flood_tail: dw 0
flood_count: dw 0
flood_cx: db 0
#endasm

/* AND em todas as celulas da grade, em assembly */
static void grid_and(int mask);
#asm
_grid_and:
    push ix
    ld ix,0
    add ix,sp
    ld e,(ix+4)
    pop ix
    ld hl,_grid
    ld bc,1280
grid_and_loop:
    ld a,(hl)
    and e
    ld (hl),a
    inc hl
    dec bc
    ld a,b
    or c
    jr nz,grid_and_loop
    ret
#endasm

static void clear_marks(void)
{
    grid_and(0x3F);
}

/* apaga so a marca do componente atual (bit6), mantendo a de
 * visitado (bit7) para nao refazer o flood do mesmo componente */
static void clear_current(void)
{
    grid_and(0xBF);
}

/* Fecha o rastro do dono (0 jogador, 1 CPU): o rastro vira
 * territorio e toda area livre cercada (componente menor que o
 * maior componente livre e sem a cabeca do oponente) e pintada.
 * Devolve quantas celulas foram pintadas. */
static int capture_area(int owner)
{
    int i, painted = 0, largest = 0;
    int trail = owner ? C_CTRAIL : C_PTRAIL;
    int terr = owner ? C_CTERR : C_PTERR;
    unsigned char *p;
    p = grid;
    for (i = 0; i < GW * GH; i++) {
        if (*p == trail) {
            *p = (unsigned char)terr;
            draw_cell(i & 31, i >> 5);
            painted++;
        }
        p++;
    }
    p = grid;
    for (i = 0; i < GW * GH; i++) {
        if (*p == C_EMPTY) {
            int n = flood_empty(i);
            if (n > largest)
                largest = n;
            clear_current();
        }
        p++;
    }
    clear_marks();
    p = grid;
    for (i = 0; i < GW * GH; i++) {
        if (*p == C_EMPTY) {
            int n = flood_empty(i);
            int has_opp = 0;
            if (n < largest) {
                if (owner == 0) {
                    int k;
                    for (k = 0; k < cpu_count; k++)
                        if (cpu_alive[k]
                                && (grid[cpu_y[k] * GW + cpu_x[k]]
                                    & 0x40))
                            has_opp = 1;
                } else {
                    if (grid[player_y * GW + player_x] & 0x40)
                        has_opp = 1;
                }
            }
            if (n < largest && !has_opp) {
                unsigned char *q = grid;
                int j;
                for (j = 0; j < GW * GH; j++) {
                    if (*q & 0x40) {
                        *q = (unsigned char)terr;
                        draw_cell(j & 31, j >> 5);
                        painted++;
                    }
                    q++;
                }
            } else
                clear_current();
        }
        p++;
    }
    clear_marks();
    recount();
    draw_heads();
    return painted;
}

static void clear_trail(int owner)
{
    int i;
    int trail = owner ? C_CTRAIL : C_PTRAIL;
    for (i = 0; i < GW * GH; i++) {
        if (grid[i] == trail) {
            grid[i] = C_EMPTY;
            draw_cell(i & 31, i >> 5);
        }
    }
    draw_heads();
}

static int cpu_head_at(int x, int y)
{
    int i;
    for (i = 0; i < cpu_count; i++)
        if (cpu_alive[i] && cpu_x[i] == x && cpu_y[i] == y)
            return 1;
    return 0;
}

static void player_step(void)
{
    int nx, ny, c;
    if (queued_dir != ((player_dir + 2) & 3))
        player_dir = queued_dir;
    nx = player_x + dir_dx[player_dir];
    ny = player_y + dir_dy[player_dir];
    c = cell_at(nx, ny);
    if (c == C_WALL || c == C_PTRAIL || c == C_CTRAIL
            || c == C_CTERR || cpu_head_at(nx, ny)) {
        pending_result = 1;             /* bateu: perde vida */
        return;
    }
    draw_cell(player_x, player_y);
    player_x = nx;
    player_y = ny;
    if (c == C_EMPTY) {
        grid[ny * GW + nx] = C_PTRAIL;
        player_trail_len++;
        draw_cell(nx, ny);
    }
    draw_head(player_x, player_y, COL_GREEN);
    if (c == C_PTERR && player_trail_len > 0) {
        int painted = capture_area(0);
        player_trail_len = 0;
        captures_count++;
        add_score(painted * 10);
        sfx_start(2);
        draw_hud(0);
        if (player_pct >= target_pct)
            pending_result = 2;
    }
}

static void cpu_die(int i)
{
    cpu_alive[i] = 0;
    cpu_deaths++;
    cpu_trail_len[i] = 0;
    cpu_respawn[i] = 60;                /* renasce em ~2 s */
    draw_cell(cpu_x[i], cpu_y[i]);
    clear_trail(1);
    add_score(200);
    sfx_start(3);
    draw_hud(0);
}

static int cpu_cell_safe(int i, int x, int y, int strict)
{
    int c = cell_at(x, y);
    if (c == C_WALL || c == C_PTRAIL || c == C_CTRAIL || c == C_PTERR)
        return 0;
    if (player_x == x && player_y == y)
        return 0;
    {
        int k;
        for (k = 0; k < cpu_count; k++)
            if (k != i && cpu_alive[k] && cpu_x[k] == x && cpu_y[k] == y)
                return 0;
    }
    if (strict && c == C_CTERR && cpu_phase[i] < 2
            && cpu_trail_len[i] > 0)
        return 0;                       /* nao fecha cedo demais */
    return 1;
}

static void cpu_step(int i)
{
    int want, tries, pass, chosen = -1;
    int order[4];
    /* avanca o plano quando chega ao ponto */
    if (cpu_phase[i] == 0 && cpu_x[i] <= cpu_wx[i]) {
        cpu_phase[i] = 1;
        cpu_wy[i] = cpu_respawn[i];
    }
    if (cpu_phase[i] == 1 && cpu_y[i] == cpu_wy[i])
        cpu_phase[i] = 2;
    if (cpu_phase[i] == 0)
        want = 2;                       /* para dentro do campo */
    else if (cpu_phase[i] == 1)
        want = cpu_wy[i] > cpu_y[i] ? 1 : 3;
    else
        want = 0;                       /* de volta ao territorio */
    order[0] = want;
    order[1] = cpu_dir[i];
    order[2] = (cpu_dir[i] + 1) & 3;
    order[3] = (cpu_dir[i] + 3) & 3;
    for (pass = 0; pass < 2 && chosen < 0; pass++) {
        for (tries = 0; tries < 4; tries++) {
            int d = order[tries];
            int nx, ny;
            if (d == ((cpu_dir[i] + 2) & 3))
                continue;               /* nao inverte */
            nx = cpu_x[i] + dir_dx[d];
            ny = cpu_y[i] + dir_dy[d];
            if (cpu_cell_safe(i, nx, ny, pass == 0)) {
                chosen = d;
                break;
            }
        }
    }
    if (chosen < 0) {
        cpu_die(i);                     /* encurralada */
        return;
    }
    cpu_dir[i] = chosen;
    {
        int nx = cpu_x[i] + dir_dx[chosen];
        int ny = cpu_y[i] + dir_dy[chosen];
        int c = cell_at(nx, ny);
        draw_cell(cpu_x[i], cpu_y[i]);
        cpu_x[i] = nx;
        cpu_y[i] = ny;
        if (c == C_EMPTY) {
            grid[ny * GW + nx] = C_CTRAIL;
            cpu_trail_len[i]++;
            draw_cell(nx, ny);
        }
        draw_head(cpu_x[i], cpu_y[i], COL_RED);
        if (c == C_CTERR && cpu_trail_len[i] > 0) {
            capture_area(1);
            cpu_trail_len[i] = 0;
            cpu_captures_count++;
            sfx_start(7);
            draw_hud(0);
            cpu_new_plan(i);
            if (cpu_pct >= target_pct && pending_result == 0)
                pending_result = 3;
        }
    }
}

static void banner(const char *line1, const char *line2, int frames)
{
    int i;
    rect_fast(14, 78, 100, 36, COL_YELLOW);
    rect_fast(16, 80, 96, 32, COL_BLUE);
    draw_text_c(86, line1, COL_YELLOW, 1);
    if (line2)
        draw_text_c(96, line2, COL_GREEN, 1);
    for (i = 0; i < frames; i++) {
        sfx_tick(1);
        frame_wait();
        frame_no++;
    }
    sound_off();
}

static void play_game(void)
{
    score = 0;
    lives = 3;
    level_no = 1;
    deaths_count = 0;
    captures_count = 0;
    cpu_captures_count = 0;
    cpu_deaths = 0;
    phases_cleared = 0;
    rng_state = (int)ticks | 1;
    reset_field(1);

    while (lives > 0) {
        int input, dt, step;
        unsigned int now = ticks;
        static unsigned int last_ticks;
        dt = (int)((now - last_ticks) / 12U);
        last_ticks = now;
        if (dt < 1) dt = 1;
        if (dt > 3) dt = 3;
        frame_no++;

        input = read_input();
        if (input & MOVE_RIGHT) queued_dir = 0;
        else if (input & MOVE_DOWN) queued_dir = 1;
        else if (input & MOVE_LEFT) queued_dir = 2;
        else if (input & MOVE_UP) queued_dir = 3;

        for (step = 0; step < dt; step++) {
            int i;
            if (pending_result)
                break;
            if (--player_timer <= 0) {
                player_timer = 4;       /* ~7,5 celulas/s */
                player_step();
            }
            for (i = 0; i < cpu_count; i++) {
                if (pending_result)
                    break;
                if (!cpu_alive[i]) {
                    if (--cpu_respawn[i] <= 0)
                        cpu_spawn(i);
                    continue;
                }
                if (--cpu_timer[i] <= 0) {
                    int step_frames = 6 - level_no;
                    if (step_frames < 3)
                        step_frames = 3;
                    cpu_timer[i] = step_frames;
                    cpu_step(i);
                }
            }
        }
        sfx_tick(dt);
        draw_hud(0);

        if (pending_result == 1) {      /* bateu: perde vida */
            lives--;
            deaths_count++;
            sfx_start(4);
            draw_hud(0);
            banner("BATEU!", lives > 0 ? "DE NOVO" : NULL, 45);
            if (lives <= 0)
                return;
            clear_trail(0);
            draw_cell(player_x, player_y);
            player_spawn();
            pending_result = 0;
            continue;
        }
        if (pending_result == 2) {      /* meta alcancada */
            phases_cleared++;
            add_score(500 + (level_no - 1) * 100);
            sfx_start(6);
            draw_hud(0);
            banner("FASE COMPLETA!", "CPU MAIS RAPIDA", 60);
            level_no++;
            reset_field(1);
            continue;
        }
        if (pending_result == 3) {      /* CPU alcancou a meta */
            lives--;
            deaths_count++;
            sfx_start(4);
            draw_hud(0);
            banner("CPU VENCEU A FASE", lives > 0 ? "DE NOVO" : NULL,
                   60);
            if (lives <= 0)
                return;
            reset_field(1);
            continue;
        }
        frame_wait();
    }
}

/* ---------------- titulo e fim de jogo -------------------------- */
static void draw_title(void)
{
    int x, y;
    level_no = 1;
    score = 0;
    lives = 3;
    reset_field(0);
    /* rastro de demonstracao em volta de uma area verde */
    for (x = 4; x <= 13; x++) {
        grid[12 * GW + x] = C_PTRAIL;
        grid[24 * GW + x] = C_PTRAIL;
    }
    for (y = 12; y <= 24; y++)
        grid[y * GW + 13] = C_PTRAIL;
    for (y = 13; y < 24; y++)
        for (x = 5; x < 13; x++)
            grid[y * GW + x] = C_PTERR;
    for (x = 20; x <= 27; x++) {
        grid[16 * GW + x] = C_CTRAIL;
        grid[28 * GW + x] = C_CTRAIL;
    }
    for (y = 16; y <= 28; y++)
        grid[y * GW + 20] = C_CTRAIL;
    recount();
    draw_field();
    rect_fast(8, 20, 112, 46, COL_BLUE);
    draw_text_c(24, "JINTORI", COL_RED, 3);
    draw_text_c(22, "JINTORI", COL_YELLOW, 3);
    draw_text_c(44, "GAME MC-1000", COL_YELLOW, 2);
    rect_fast(4, 132, 120, 40, COL_BLUE);
    draw_text_c(136, "CERQUE E PINTE O CAMPO", COL_YELLOW, 1);
    draw_text_c(145, "VOLTE AO SEU TERRITORIO", COL_GREEN, 1);
    draw_text_c(154, "NAO BATA EM RASTROS", COL_GREEN, 1);
    draw_text_c(163, "O P Q A OU JOYSTICK VIRA", COL_GREEN, 1);
    if (hi_score > 0) {
        draw_text(30, 178, "RECORDE", COL_GREEN, 1);
        draw_num(62, 178, hi_score, 5, COL_YELLOW);
    }
}

static void title_screen(void)
{
    int input, prev = 0xFFFF;
    draw_title();
    for (;;) {
        input = read_input();
        if (input & MOVE_FIRE) {
            if (!(prev & MOVE_FIRE)) {
                control_joystick_mode =
                    input_fire_joy && !input_fire_key;
                return;
            }
        }
        prev = input;
        frame_wait();
        frame_no++;
        if ((frame_no & 15) == 0) {
            rect_fast(0, 177, 128, 7, COL_BLUE);
            if ((frame_no >> 4) & 1)
                draw_text_c(178, "M TECLADO - FOGO JOYSTICK",
                            COL_YELLOW, 1);
        }
    }
}

static void game_over_screen(void)
{
    int input, prev = 0xFFFF;
    rect_fast(14, 52, 100, 84, COL_YELLOW);
    rect_fast(16, 54, 96, 80, COL_BLUE);
    draw_text_c(64, "FIM DE JOGO", COL_RED, 2);
    draw_text_c(62, "FIM DE JOGO", COL_YELLOW, 2);
    draw_text(26, 86, "PONTOS", COL_GREEN, 1);
    draw_num(54, 86, score, 5, COL_YELLOW);
    draw_text(26, 96, "FASES", COL_GREEN, 1);
    draw_num(54, 96, (unsigned int)phases_cleared, 2, COL_YELLOW);
    draw_text(26, 106, "RECORDE", COL_GREEN, 1);
    draw_num(58, 106, hi_score, 5, COL_YELLOW);
    if (score >= hi_score && score > 0)
        draw_text_c(118, "NOVO RECORDE!", COL_RED, 1);
    draw_text_c(126, "FOGO VOLTA", COL_GREEN, 1);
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
