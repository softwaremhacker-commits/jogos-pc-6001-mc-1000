/*
 * AMERICAN FOOTBALL MC-1000 - conversao homebrew p/ o CCE MC-1000
 * ---------------------------------------------------------------
 * Sequencia 09 do conjunto "Jogos PC 6001 - MC 1000", inspirada
 * no American Football (AX-4, ASCII, 1982, PC-6001 Mode 1).
 * Implementacao ORIGINAL, escrita do zero em C (z88dk, +mc1000):
 * nenhum codigo, grafico ou som do original foi copiado; regras
 * simplificadas recriadas p/ o hardware do MC-1000, texto em
 * ingles/ASCII. Credito: Dr. Marcelo Coelho Silva, OAB-ES 28266.
 *
 * Motor dos portes anteriores (provado no MAME4droid):
 *  - Modo de jogo: fita -subtype=gaming (TLOAD, origem 0x0100,
 *    entrada 0x0200), pagina 0x0100-0x01FF reinicializada,
 *    placar espelhado em MC_SCOREA/MC_SCOREB, IRQ da ROM nao
 *    encadeada; IRQ propria de 368 Hz so contando ticks.
 *  - CG6 128x192, VRAM 0x8000, porta 0x80=0x98 (CSS=0: verde/
 *    amarelo/azul/vermelho). CSS justificado: verde e o campo,
 *    amarelo sao linhas/traves/capacetes, azul e o seu time e
 *    a sua end zone, vermelho e a CPU e a end zone dela. O
 *    CSS=1 (buff/ciano/magenta/laranja) tiraria o verde do
 *    gramado, a cor principal da cena.
 *  - Desenho incremental com save-under: campo desenhado uma
 *    vez por fase; jogadores/bola apagados restaurando os
 *    bytes da VRAM guardados sob eles e redesenhados.
 *  - Matriz do teclado direta pelo AY-3-8910, reg7 reescrito a
 *    cada varredura. Joystick 1 em paralelo a linha Y1 (sobe=I,
 *    desce=Q, esquerda=Y, direita=1, fogo=9): quem comeca
 *    escolhe o modo (fogo=joystick; M/espaco=teclado, Q sobe,
 *    A desce, O/P lados, M/espaco acao).
 *
 * Regras simplificadas: escolha RUN/PASS/KICK, avance 10 jardas
 * em 4 descidas, touchdown 7, field goal 3, safety 2, punt,
 * interceptacao, turnover on downs; na posse da CPU voce
 * controla um defensor azul e tenta o tackle. 4 quartos de
 * 2:00 (huddle consome 12s por jogada), intervalo com kickoff
 * p/ a CPU e prorrogacao de morte subita se empatar.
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

static void rect_fast(int x, int y, int w, int h, unsigned char c);

/* plot/rect/rect_fast em assembly, reaproveitados do Freeway v2 */
#asm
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
/* fonte 3x5 original: espaco, 0-9, A-Z, - ! : & + / . */
static const unsigned char font_rows[][5] = {
    {0,0,0,0,0},
    {7,5,5,5,7},
    {2,6,2,2,7},
    {7,1,7,4,7},
    {7,1,3,1,7},
    {5,5,7,1,1},
    {7,4,7,1,7},
    {7,4,7,5,7},
    {7,1,2,2,2},
    {7,5,7,5,7},
    {7,5,7,1,7},
    {2,5,7,5,5},
    {6,5,6,5,6},
    {3,4,4,4,3},
    {6,5,5,5,6},
    {7,4,6,4,7},
    {7,4,6,4,4},
    {3,4,5,5,3},
    {5,5,7,5,5},
    {7,2,2,2,7},
    {1,1,1,5,2},
    {5,5,6,5,5},
    {4,4,4,4,7},
    {5,7,7,5,5},
    {5,7,7,7,5},
    {2,5,5,5,2},
    {6,5,6,4,4},
    {2,5,5,6,3},
    {6,5,6,5,5},
    {3,4,2,1,6},
    {7,2,2,2,2},
    {5,5,5,5,7},
    {5,5,5,5,2},
    {5,5,7,7,5},
    {5,5,2,5,5},
    {5,5,2,2,2},
    {7,1,2,4,7},
    {0,0,7,0,0},
    {2,2,2,0,2},
    {0,2,0,2,0},
    {2,5,2,5,3},
    {0,2,7,2,0},
    {1,1,2,4,4},
    {0,0,0,0,2},
};
static void draw_text(int x, int y, const char *s, unsigned char c, int scale)
{
    int r, col, idx;
    const unsigned char *g;
    for (; *s; s++) {
        if (*s >= 'A' && *s <= 'Z')
            idx = 11 + (*s - 'A');
        else if (*s >= '0' && *s <= '9')
            idx = 1 + (*s - '0');
        else if (*s == ' ')
            idx = 0;
        else if (*s == '-')
            idx = 37;
        else if (*s == '!')
            idx = 38;
        else if (*s == ':')
            idx = 39;
        else if (*s == '&')
            idx = 40;
        else
            idx = 0;
        g = font_rows[idx];
        for (r = 0; r < 5; r++)
            for (col = 0; col < 3; col++)
                if (g[r] & (4 >> col)) {
                    if (scale == 1)
                        rect_fast(x + col, y + r, 1, 1, c);
                    else
                        rect_fast(x + col + col, y + r + r, 2, 2, c);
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

/* blit de jogador 8x9 (2 bytes/linha, mascara+dado), sem espelho */
static void blit_player(int x, int y, const unsigned char *spr);
#asm
_blit_player:
    push ix
    ld ix,0
    add ix,sp
    ld l,(ix+4)         ; spr
    ld h,(ix+5)
    ld (bp_spr),hl
    ld l,(ix+6)         ; y
    ld h,0
    add hl,hl
    add hl,hl
    add hl,hl
    add hl,hl
    add hl,hl
    ld de,$8000
    add hl,de
    ld a,(ix+8)         ; x
    ld b,a
    srl a
    srl a
    ld e,a
    ld d,0
    add hl,de
    ld (bp_dst),hl
    ld a,b
    and 3
    add a,a
    ld (bp_shift),a
    ld a,9
    ld (bp_rows),a
    pop ix
bp_row:
    xor a
    ld (bp_pm),a
    ld (bp_pd),a
    ld (bp_col),a
bp_col_loop:
    xor a
    ld (bp_m),a
    ld (bp_d),a
    ld a,(bp_col)
    cp 2
    jr nc,bp_have
    add a,a
    ld e,a
    ld d,0
    ld hl,(bp_spr)
    add hl,de
    ld a,(hl)
    ld (bp_m),a
    inc hl
    ld a,(hl)
    ld (bp_d),a
bp_have:
    ld a,(bp_shift)
    or a
    jr z,bp_noshift
    ld b,a
    ld a,(bp_m)
    call bp_shr
    ld c,a
    ld a,8
    ld b,a
    ld a,(bp_shift)
    ld c,a
    ld a,b
    sub c
    ld b,a
    ld a,(bp_pm)
    call bp_shl
    ld c,a
    ld a,(bp_shift)
    ld b,a
    ld a,(bp_m)
    call bp_shr
    or c
    ld (bp_om),a
    ld a,8
    ld b,a
    ld a,(bp_shift)
    ld c,a
    ld a,b
    sub c
    ld b,a
    ld a,(bp_pd)
    call bp_shl
    ld c,a
    ld a,(bp_shift)
    ld b,a
    ld a,(bp_d)
    call bp_shr
    or c
    ld (bp_od),a
    jr bp_write
bp_noshift:
    ld a,(bp_m)
    ld (bp_om),a
    ld a,(bp_d)
    ld (bp_od),a
bp_write:
    ld a,(bp_om)
    or a
    jr z,bp_next
    ld hl,(bp_dst)
    ld a,(bp_col)
    ld e,a
    ld d,0
    add hl,de
    ld a,(bp_om)
    cpl
    and (hl)
    ld b,a
    ld a,(bp_od)
    or b
    ld (hl),a
bp_next:
    ld a,(bp_m)
    ld (bp_pm),a
    ld a,(bp_d)
    ld (bp_pd),a
    ld a,(bp_col)
    inc a
    ld (bp_col),a
    cp 3
    jp c,bp_col_loop
    ld hl,(bp_spr)
    ld de,4
    add hl,de
    ld (bp_spr),hl
    ld hl,(bp_dst)
    ld de,32
    add hl,de
    ld (bp_dst),hl
    ld a,(bp_rows)
    dec a
    ld (bp_rows),a
    jp nz,bp_row
    ret
bp_shr:                 ; b = 2, 4 ou 6
    srl a
    srl a
    dec b
    dec b
    ret z
    srl a
    srl a
    dec b
    dec b
    ret z
    srl a
    srl a
    ret
bp_shl:                 ; b = 2, 4 ou 6
    sla a
    sla a
    dec b
    dec b
    ret z
    sla a
    sla a
    dec b
    dec b
    ret z
    sla a
    sla a
    ret
bp_dst: dw 0
bp_spr: dw 0
bp_shift: db 0
bp_rows: db 0
bp_col: db 0
bp_m: db 0
bp_d: db 0
bp_pm: db 0
bp_pd: db 0
bp_om: db 0
bp_od: db 0
#endasm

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
 * Canal A: efeitos. Ruido no canal C: torcida.
 * Mixer 0x5C: IOA saida (bit6=1), IOB entrada (bit7=0), tom A
 * ligado, tons B/C desligados, ruido so no C. A varredura da
 * matriz reescreve este mesmo valor no reg7. */
#define AY_MIXER 0x5C

static int sfx_frames;
static int sfx_kind; /*1 snap 2 pontos 3 tackle 4 turnover 5 chute 6 torcida 7 vitoria*/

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

static const unsigned char sfx_dur[8] = {0, 10, 36, 16, 40, 8, 22, 60};

static void sfx_start(int kind)
{
    sfx_kind = kind;
    sfx_frames = sfx_dur[kind];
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
        ay_tone(0, 60 + sfx_frames * 18, 10);          /* snap/lancamento */
    } else if (sfx_kind == 2) {
        ay_tone(0, 191 - ((36 - sfx_frames) / 9) * 32, 11);
    } else if (sfx_kind == 3) {
        ay_tone(0, 300 - sfx_frames * 8, 11);          /* tackle */
    } else if (sfx_kind == 4) {
        ay_tone(0, 100 + (40 - sfx_frames) * 14, 12);  /* turnover */
    } else if (sfx_kind == 5) {
        ay_tone(0, 700, 12);                           /* chute */
    } else if (sfx_kind == 6) {
        ay_noise(8, 12);                               /* torcida */
        ay_tone(0, 400, 6);
    } else {
        ay_tone(0, 255 - ((60 - sfx_frames) / 12) * 40, 11);
    }
}


/* ---------------- estado exposto (smoke le pelo .map) ---------- */
int score_you, score_cpu;
int quarter, clock_sec;
int down_no, to_go, ball_yard;   /* ball_yard: 0=gol YOU 100=gol CPU */
int possession;                  /* 0 = YOU ataca p/ cima, 1 = CPU */
int phase;                       /* 1 call 2 play 3 pass-wait 4 air
                                    5 kick 6 message 7 over */
int play_type;                   /* 0 run 1 pass 2 kick */
int menu_sel;
int carrier_idx;
int yards_gained;
int touchdowns, field_goals, interceptions, tackles;
int px[11], py[11];              /* 0-4 ataque, 5-10 defesa */
int ball_x, ball_y;
unsigned int rng_state;

static int frame_no;
static int start_yard;
static int msg_timer, msg_next;  /* msg_next 0=call 1=game over */
static const char *msg1, *msg2;
static int cpu_call_timer;
static int throw_timer;
static int ball_tx, ball_ty;
static int kick_kind;            /* 0 field goal, 1 punt */
static int clock_expired;
static int halftime_pending;
static int play_frames;

#define PH_CALL 1
#define PH_PLAY 2
#define PH_PASS 3
#define PH_AIR  4
#define PH_KICK 5
#define PH_MSG  6
#define PH_OVER 7

#define FIELD_X0 14
#define FIELD_X1 114
#define GOAL_TOP 40              /* y da linha de gol da CPU */
#define GOAL_BOT 160             /* y da linha de gol do YOU */

static int yard_to_y(int yard) { return GOAL_BOT - yard * 6 / 5; }
static int y_to_yard(int y) { return (GOAL_BOT - y) * 5 / 6; }
static int atk_dir(void) { return possession == 0 ? -1 : 1; }
static int atk_sign(void) { return possession == 0 ? 1 : -1; }
static int iabs(int v) { return v < 0 ? -v : v; }
static int clampi(int v, int lo, int hi)
{ return v < lo ? lo : v > hi ? hi : v; }

static int rnd100(void)
{
    rng_state = rng_state * 25173U + 13849U;
    return (int)((rng_state >> 8) % 100U);
}

static void mirror_score(void)
{
    *(volatile unsigned char *)0x0123 = (unsigned char)score_you;
    *(volatile unsigned char *)0x0124 = (unsigned char)score_cpu;
}

/* save-under: 12 slots (11 jogadores + bola), 3 bytes x 10 linhas */
#define NSAVE 12
static unsigned char save_buf[NSAVE][30];
static unsigned char save_bx[NSAVE], save_y[NSAVE], save_on[NSAVE];

static void save_under(int slot, int x, int y)
{
    int bx = (x - 1) >> 2, r;
    unsigned char *dst = save_buf[slot];
    const unsigned char *src;
    if (bx < 0) bx = 0;
    if (bx > 28) bx = 28;
    save_bx[slot] = (unsigned char)bx;
    save_y[slot] = (unsigned char)y;
    save_on[slot] = 1;
    src = (const unsigned char *)(0x8000 + y * 32 + bx);
    for (r = 0; r < 10; r++, src += 32, dst += 3) {
        dst[0] = src[0]; dst[1] = src[1]; dst[2] = src[2];
    }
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
    for (r = 0; r < 10; r++, dst += 32, src += 3) {
        dst[0] = src[0]; dst[1] = src[1]; dst[2] = src[2];
    }
}

static void erase_players(void)
{
    int slot;
    for (slot = NSAVE - 1; slot >= 0; slot--)
        restore_under(slot);
}

static unsigned char off_color(void)
{ return possession == 0 ? COL_BLUE : COL_RED; }
static unsigned char def_color(void)
{ return possession == 0 ? COL_RED : COL_BLUE; }

/* jogadores 8x9 originais: capacete amarelo, corpo do time */
static const unsigned char spr_bluea[] = { 0x0F,0x05,0xF0,0x50,0x3F,0x15,0xFC,0x54,0x3F,0x15,0xFC,0x54,0x3F,0x2A,0xFC,0xA8,0xFF,0xAA,0xFF,0xAA,0x3F,0x2A,0xFC,0xA8,0x3F,0x2A,0xFC,0xA8,0x3C,0x28,0x3C,0x28,0xF0,0xA0,0x0F,0x0A };
static const unsigned char spr_blueb[] = { 0x0F,0x05,0xF0,0x50,0x3F,0x15,0xFC,0x54,0x3F,0x15,0xFC,0x54,0x3F,0x2A,0xFC,0xA8,0xFF,0xAA,0xFF,0xAA,0x3F,0x2A,0xFC,0xA8,0x3F,0x2A,0xFC,0xA8,0x0F,0x0A,0xF0,0xA0,0x03,0x02,0xC0,0x80 };
static const unsigned char spr_reda[] = { 0x0F,0x05,0xF0,0x50,0x3F,0x15,0xFC,0x54,0x3F,0x15,0xFC,0x54,0x3F,0x3F,0xFC,0xFC,0xFF,0xFF,0xFF,0xFF,0x3F,0x3F,0xFC,0xFC,0x3F,0x3F,0xFC,0xFC,0x3C,0x3C,0x3C,0x3C,0xF0,0xF0,0x0F,0x0F };
static const unsigned char spr_redb[] = { 0x0F,0x05,0xF0,0x50,0x3F,0x15,0xFC,0x54,0x3F,0x15,0xFC,0x54,0x3F,0x3F,0xFC,0xFC,0xFF,0xFF,0xFF,0xFF,0x3F,0x3F,0xFC,0xFC,0x3F,0x3F,0xFC,0xFC,0x0F,0x0F,0xF0,0xF0,0x03,0x03,0xC0,0xC0 };
static void draw_player(int i)
{
    int x = px[i], y = py[i];
    int blue = i < 5 ? possession == 0 : possession == 1;
    const unsigned char *spr;
    if (blue)
        spr = ((frame_no >> 2) & 1) ? spr_bluea : spr_blueb;
    else
        spr = ((frame_no >> 2) & 1) ? spr_reda : spr_redb;
    save_under(i, x, y);
    blit_player(x, y, spr);
    if (i == carrier_idx && phase != PH_AIR && phase != PH_KICK)
        rect_fast(x + 6, y + 4, 2, 2, COL_YELLOW);   /* bola */
    if (possession == 1 && i == 5 && phase == PH_PLAY)
        rect_fast(x, y, 8, 1, COL_YELLOW);       /* seu defensor */
}

static void draw_players(void)
{
    int i;
    for (i = 0; i < 11; i++)
        draw_player(i);
    if (phase == PH_AIR || phase == PH_KICK) {
        save_under(11, ball_x, ball_y);
        rect_fast(ball_x, ball_y, 3, 3, COL_YELLOW);
        rect_fast(ball_x + 1, ball_y + 1, 1, 1, COL_RED);
    }
}

/* ---------------- campo e HUD ---------------- */
static int hud_you, hud_cpu, hud_q, hud_clock, hud_down, hud_togo,
           hud_ball, hud_poss, hud_drawn;

static void draw_hud(int force)
{
    if (force) {
        rect_fast(0, 0, 128, 24, COL_BLUE);
        draw_text(2, 2, "YOU", COL_YELLOW, 1);
        draw_text(34, 2, "CPU", COL_YELLOW, 1);
        draw_text(66, 2, "Q", COL_YELLOW, 1);
        rect_fast(0, 23, 128, 1, COL_YELLOW);
        hud_you = hud_cpu = hud_q = hud_clock = -1;
        hud_down = hud_togo = hud_ball = hud_poss = -1;
    }
    if (score_you != hud_you) {
        hud_you = score_you;
        rect_fast(18, 2, 12, 5, COL_BLUE);
        draw_num(18, 2, (unsigned int)score_you, 2, COL_YELLOW);
        mirror_score();
    }
    if (score_cpu != hud_cpu) {
        hud_cpu = score_cpu;
        rect_fast(50, 2, 12, 5, COL_BLUE);
        draw_num(50, 2, (unsigned int)score_cpu, 2, COL_YELLOW);
        mirror_score();
    }
    if (quarter != hud_q) {
        hud_q = quarter;
        rect_fast(80, 2, 8, 5, COL_BLUE);
        if (quarter > 4)
            draw_text(80, 2, "OT", COL_YELLOW, 1);
        else
            draw_num(82, 2, (unsigned int)quarter, 1, COL_YELLOW);
    }
    if (clock_sec != hud_clock) {
        hud_clock = clock_sec;
        rect_fast(104, 2, 22, 5, COL_BLUE);
        draw_num(104, 2, (unsigned int)(clock_sec / 60), 1,
                 COL_YELLOW);
        draw_text(108, 2, ":", COL_YELLOW, 1);
        draw_num(112, 2, (unsigned int)(clock_sec % 60), 2,
                 COL_YELLOW);
    }
    if (down_no != hud_down || to_go != hud_togo ||
        ball_yard != hud_ball || possession != hud_poss) {
        int togoal;
        hud_down = down_no; hud_togo = to_go;
        hud_ball = ball_yard; hud_poss = possession;
        rect_fast(0, 10, 128, 11, COL_BLUE);
        draw_text(2, 12, possession == 0 ? "YOU BALL" : "CPU BALL",
                  COL_GREEN, 1);
        draw_text(42, 12, "DOWN", COL_YELLOW, 1);
        draw_num(62, 12, (unsigned int)down_no, 1, COL_YELLOW);
        draw_text(68, 12, "TO GO", COL_GREEN, 1);
        draw_num(90, 12, (unsigned int)to_go, 2, COL_YELLOW);
        togoal = possession == 0 ? 100 - ball_yard : ball_yard;
        draw_text(100, 12, "GOAL", COL_GREEN, 1);
        draw_num(118, 12, (unsigned int)togoal, 2, COL_YELLOW);
    }
}

/* cena inteira: so na troca de fase/posse (nunca por quadro) */
static void draw_field(void)
{
    int yard, y;
    if (!hud_drawn) {
        draw_hud(1);             /* rotulos so na primeira vez */
        hud_drawn = 1;
    }
    rect_fast(0, 24, 128, 168, COL_GREEN);
    /* end zones: CPU em cima (vermelha), YOU embaixo (azul) */
    rect_fast(FIELD_X0, 24, FIELD_X1 - FIELD_X0, 16, COL_RED);
    rect_fast(FIELD_X0, GOAL_BOT, FIELD_X1 - FIELD_X0, 16, COL_BLUE);
    draw_text(20, 29, "CPU", COL_YELLOW, 1);
    draw_text(20, 165, "YOU", COL_YELLOW, 1);
    /* traves */
    rect_fast(56, 25, 1, 6, COL_YELLOW);
    rect_fast(71, 25, 1, 6, COL_YELLOW);
    rect_fast(56, 30, 16, 1, COL_YELLOW);
    rect_fast(56, 169, 1, 6, COL_YELLOW);
    rect_fast(71, 169, 1, 6, COL_YELLOW);
    rect_fast(56, 169, 16, 1, COL_YELLOW);
    /* linhas de jarda a cada 10 + hash marks */
    for (yard = 0; yard <= 100; yard += 10) {
        y = yard_to_y(yard);
        rect_fast(FIELD_X0, y, FIELD_X1 - FIELD_X0, 1, COL_YELLOW);
    }
    for (yard = 5; yard < 100; yard += 5) {
        y = yard_to_y(yard);
        rect_fast(52, y, 4, 1, COL_YELLOW);
        rect_fast(72, y, 4, 1, COL_YELLOW);
    }
    /* laterais */
    rect_fast(FIELD_X0, 24, 1, 152, COL_YELLOW);
    rect_fast(FIELD_X1 - 1, 24, 1, 152, COL_YELLOW);
    /* linha de scrimmage (amarela grossa) e first down (vermelha) */
    y = yard_to_y(ball_yard);
    rect_fast(FIELD_X0, y - 1, FIELD_X1 - FIELD_X0, 1, COL_YELLOW);
    {
        int fd = ball_yard + atk_sign() * to_go;
        if (fd > 0 && fd < 100) {
            rect_fast(FIELD_X0, yard_to_y(fd),
                      FIELD_X1 - FIELD_X0, 1, COL_RED);
        }
    }
    rect_fast(0, 176, 128, 16, COL_BLUE);
}

/* formacao: x e deslocamento em y (sinal = lado do ataque) */
static const signed char form_tab[2][11][2] = {
    {{61,-6},{38,-2},{50,-2},{72,-2},{84,-2},
     {61,13},{40,7},{82,7},{24,19},{98,19},{61,27}},
    {{61,-8},{94,-2},{36,-2},{50,-2},{72,-2},
     {61,13},{40,7},{82,7},{24,19},{98,19},{61,27}}
};

static void formation(void)
{
    int dir = atk_dir();
    int sy = yard_to_y(ball_yard);
    int i, t = play_type == 1 ? 1 : 0;
    carrier_idx = 0;
    for (i = 0; i < 11; i++) {
        px[i] = form_tab[t][i][0];
        py[i] = clampi(sy + dir * form_tab[t][i][1], 26, 166);
    }
    ball_x = px[0] + 5;
    ball_y = py[0] + 4;
}

static void banner(const char *a, const char *b)
{
    rect_fast(18, 76, 92, 34, COL_YELLOW);
    rect_fast(20, 78, 88, 30, COL_BLUE);
    draw_text_c(84, a, COL_YELLOW, 1);
    if (b)
        draw_text_c(94, b, COL_GREEN, 1);
}

static void show_msg(const char *a, const char *b, int next)
{
    msg1 = a; msg2 = b; msg_next = next;
    msg_timer = 55;
    phase = PH_MSG;
    erase_players();
    draw_field();
    draw_players();
    banner(msg1, msg2);
    draw_hud(0);
}

/* ---------------- relogio / quartos ---------------- */
/* devolve 1 se o jogo acabou */
static int advance_quarter(void)
{
    if (quarter < 4) {
        quarter++;
        clock_sec = 120;
        if (quarter == 3)
            halftime_pending = 1;    /* kickoff p/ CPU na prox. chamada */
        return 0;
    }
    if (quarter == 4 && score_you == score_cpu) {
        quarter = 5;                 /* prorrogacao: primeiro pontua */
        clock_sec = 60;
        return 0;
    }
    return 1;
}

static void new_possession(int team, int yard)
{
    possession = team;
    ball_yard = clampi(yard, 1, 99);
    down_no = 1;
    to_go = 10;
}

/* fim de jogada comum (corrida/passe/sack/incompleto/turnover) */
static void resolve_play(int gain, int kind)
{
    /* kind: 0 normal 1 interceptacao 2 incompleto */
    yards_gained = gain;
    if (kind == 1) {
        int at = y_to_yard(py[carrier_idx] + 4);
        interceptions++;
        sfx_start(4);
        if (possession == 0)
            new_possession(1, at >= 99 ? 75 : at);
        else
            new_possession(0, at <= 1 ? 25 : at);
        show_msg("INTERCEPTED!", possession == 0 ? "YOUR BALL"
                 : "CPU BALL", 0);
        return;
    }
    ball_yard += atk_sign() * gain;
    /* touchdown */
    if ((possession == 0 && ball_yard >= 100) ||
        (possession == 1 && ball_yard <= 0)) {
        touchdowns++;
        {
            int scorer = possession;
            if (scorer == 0) score_you += 7; else score_cpu += 7;
        sfx_start(2);
        if (quarter == 5) {
            show_msg("TOUCHDOWN!", "GAME OVER", 1);
            return;
        }
        new_possession(scorer == 0 ? 1 : 0, scorer == 0 ? 75 : 25);
        show_msg("TOUCHDOWN!", scorer == 0 ? "YOU GET 7"
                 : "CPU GETS 7", 0);
        }
        return;
    }
    /* safety: derrubado na propria end zone */
    if ((possession == 0 && ball_yard <= 0) ||
        (possession == 1 && ball_yard >= 100)) {
        if (possession == 0) score_cpu += 2; else score_you += 2;
        sfx_start(4);
        if (quarter == 5) {
            show_msg("SAFETY!", "GAME OVER", 1);
            return;
        }
        new_possession(possession == 0 ? 1 : 0,
                       possession == 0 ? 65 : 35);
        show_msg("SAFETY!", "2 POINTS", 0);
        return;
    }
    ball_yard = clampi(ball_yard, 1, 99);
    if (gain >= to_go) {
        down_no = 1;
        to_go = possession == 0 ? 100 - ball_yard : ball_yard;
        if (to_go > 10)
            to_go = 10;
        sfx_start(1);
        show_msg("FIRST DOWN!", possession == 0 ? "YOU MOVE ON"
                 : "CPU MOVES ON", 0);
        return;
    }
    down_no++;
    to_go -= gain;
    if (down_no > 4) {
        sfx_start(4);
        new_possession(possession == 0 ? 1 : 0, ball_yard);
        show_msg("TURNOVER", possession == 0 ? "YOUR BALL"
                 : "CPU BALL", 0);
        return;
    }
    if (kind == 2)
        show_msg("INCOMPLETE", "NO GAIN", 0);
    else if (gain < 0)
        show_msg("LOSS OF YARDS", "DEFENSE HOLDS", 0);
    else
        show_msg("TACKLED", "NEXT DOWN", 0);
}

static void resolve_kick(void)
{
    if (kick_kind == 1) {                        /* punt */
        int land = ball_yard + atk_sign() * 42;
        sfx_start(5);
        if (possession == 0)
            new_possession(1, land >= 100 ? 75 : land);
        else
            new_possession(0, land <= 0 ? 25 : land);
        show_msg("PUNT", possession == 0 ? "YOUR BALL" : "CPU BALL",
                 0);
        return;
    }
    {
        int dist = (possession == 0 ? 100 - ball_yard : ball_yard)
                   + 17;
        int chance = clampi(115 - dist, 30, 95);
        if (rnd100() < chance) {
            field_goals++;
            if (possession == 0) score_you += 3; else score_cpu += 3;
            sfx_start(2);
            if (quarter == 5) {
                show_msg("FIELD GOAL!", "GAME OVER", 1);
                return;
            }
            new_possession(possession == 0 ? 1 : 0,
                           possession == 0 ? 75 : 25);
            show_msg("FIELD GOAL!", "3 POINTS", 0);
        } else {
            sfx_start(4);
            new_possession(possession == 0 ? 1 : 0, ball_yard);
            show_msg("KICK MISSED", possession == 0 ? "YOUR BALL"
                     : "CPU BALL", 0);
        }
    }
}

/* ---------------- escolha de jogada ---------------- */
static void draw_menu_box(void)
{
    static const char *names[3] = {"RUN", "PASS", "KICK"};
    int i;
    rect_fast(34, 66, 60, 52, COL_YELLOW);
    rect_fast(36, 68, 56, 48, COL_BLUE);
    if (possession == 0) {
        draw_text_c(72, "YOUR PLAY", COL_YELLOW, 1);
        for (i = 0; i < 3; i++) {
            if (i == menu_sel)
                draw_text(44, 84 + i * 10, ">", COL_RED, 1);
            draw_text(52, 84 + i * 10, names[i],
                      i == menu_sel ? COL_YELLOW : COL_GREEN, 1);
        }
        draw_text_c(112, "Q A PICK M GO", COL_GREEN, 1);
    } else {
        draw_text_c(76, "CPU BALL", COL_YELLOW, 1);
        draw_text_c(90, names[play_type], COL_RED, 2);
        draw_text_c(108, "DEFEND!", COL_GREEN, 1);
    }
}

static void draw_call(void)
{
    erase_players();
    draw_field();
    play_type = possession == 0 ? menu_sel : play_type;
    formation();
    draw_players();
    draw_menu_box();
    draw_hud(0);
}

static void cpu_choose(void)
{
    if (down_no == 4) {
        if (ball_yard <= 42)
            play_type = 2;               /* field goal */
        else if (to_go <= 2 && ball_yard < 65)
            play_type = 0;               /* arrisca */
        else
            play_type = 2;               /* punt */
    } else {
        play_type = rnd100() < 45 ? 1 : 0;
    }
}

static void enter_call(void)
{
    phase = PH_CALL;
    if (halftime_pending) {
        halftime_pending = 0;
        possession = 1;
        ball_yard = 75;
        down_no = 1;
        to_go = 10;
    }
    if (possession == 1) {
        cpu_choose();
        cpu_call_timer = 50;
    }
    draw_call();
}

static void snap(void)
{
    clock_sec -= 12;                     /* huddle consome relogio */
    if (clock_sec <= 0) {
        if (advance_quarter()) {
            phase = PH_OVER;
            return;
        }
    }
    start_yard = ball_yard;
    play_frames = 0;
    erase_players();
    draw_field();
    formation();
    draw_players();
    draw_hud(0);
    sfx_start(1);
    if (play_type == 2) {
        kick_kind = (possession == 0 && ball_yard >= 58) ||
                    (possession == 1 && ball_yard <= 42) ? 0 : 1;
        ball_x = px[0] + 2;
        ball_y = py[0];
        ball_tx = 62;
        ball_ty = possession == 0 ? 27 : 170;
        if (kick_kind == 1)
            ball_ty = possession == 0 ? 34 : 163;
        phase = PH_KICK;
    } else if (play_type == 1) {
        throw_timer = 38;                /* CPU lanca sozinho */
        phase = PH_PASS;
    } else {
        phase = PH_PLAY;
    }
}

/* ---------------- movimento ---------------- */
static void move_toward(int i, int tx, int ty, int stepx, int stepy)
{
    if (px[i] < tx) px[i] += stepx;
    else if (px[i] > tx) px[i] -= stepx;
    if (py[i] < ty) py[i] += stepy;
    else if (py[i] > ty) py[i] -= stepy;
}

static int tackled(void)
{
    int i, cx = px[carrier_idx], cy = py[carrier_idx];
    for (i = 5; i < 11; i++) {
        if (possession == 1 && i == 5) {
            if (iabs(px[i] - cx) < 6 && iabs(py[i] - cy) < 8)
                return 1;
        } else if (iabs(px[i] - cx) < 5 && iabs(py[i] - cy) < 7) {
            return 1;
        }
    }
    return 0;
}

static void ai_defense(int target)
{
    int i, tx = px[target], ty = py[target];
    for (i = 5; i < 11; i++) {
        int sx, sy, gx = tx, gy = ty;
        if (possession == 1 && i == 5)
            continue;                    /* esse e voce */
        if (play_type == 1 && phase == PH_PASS && i == 9) {
            gx = px[1]; gy = py[1];
            sx = (play_frames & 1) ? 1 : 0;
            sy = 1;
        } else {
            sx = ((play_frames + i) & 1) ? 1 : 0;
            sy = ((play_frames + i + 1) & 1) ? 1 : 0;
            if (i == 10)
                sy = 1;                  /* safety mais rapido */
        }
        if (px[i] < gx) px[i] += sx;
        else if (px[i] > gx) px[i] -= sx;
        if (py[i] < gy) py[i] += sy;
        else if (py[i] > gy) py[i] -= sy;
    }
}

static void ai_blockers(void)
{
    int i;
    for (i = 2; i < 5; i++) {
        if ((play_frames + i) % 3 == 0)
            py[i] += atk_dir();
        if ((play_frames & 3) == 0)
            move_toward(i, px[carrier_idx], py[i], 1, 0);
        py[i] = clampi(py[i], 26, 166);
    }
    if (play_type == 0 && (play_frames % 3) == 0) {
        py[1] += atk_dir();
        py[1] = clampi(py[1], 26, 166);
    }
}

static void receiver_route(void)
{
    if ((play_frames & 1) == 0)
        py[1] += atk_dir();
    if ((play_frames & 1) == 0 && px[1] > 70)
        px[1]--;
    if ((play_frames & 1) == 0 && px[1] < 52)
        px[1]++;
    py[1] = clampi(py[1], 26, 166);
}

static void cpu_carrier_ai(void)
{
    int i, near_x = -1, near_d = 999;
    py[carrier_idx] += 1;                /* CPU ataca p/ baixo */
    for (i = 5; i < 11; i++) {
        int d = iabs(px[i] - px[carrier_idx]) +
                iabs(py[i] - py[carrier_idx]);
        if (d < near_d) { near_d = d; near_x = px[i]; }
    }
    if (near_d < 22) {
        if (near_x <= px[carrier_idx] && px[carrier_idx] < 100)
            px[carrier_idx]++;
        else if (px[carrier_idx] > 22)
            px[carrier_idx]--;
    } else if ((play_frames & 3) == 0) {
        if (px[carrier_idx] < 58) px[carrier_idx]++;
        else if (px[carrier_idx] > 64) px[carrier_idx]--;
    }
    px[carrier_idx] = clampi(px[carrier_idx], 16, 106);
}

static void player_move(int i, int input)
{
    if (input & MOVE_LEFT) px[i]--;
    if (input & MOVE_RIGHT) px[i]++;
    if (input & MOVE_UP) py[i]--;
    if (input & MOVE_DOWN) py[i]++;
    px[i] = clampi(px[i], 10, 112);
    py[i] = clampi(py[i], 24, 168);
}

/* fim de jogada por posicao do carregador; devolve 1 se acabou */
static int check_play_end(void)
{
    int cyard = y_to_yard(py[carrier_idx] + 4);
    int gain = (cyard - start_yard) * atk_sign();
    if (possession == 0 && cyard >= 100) {
        resolve_play(gain, 0);
        return 1;
    }
    if (possession == 1 && cyard <= 0) {
        resolve_play(gain, 0);
        return 1;
    }
    if (possession == 0 && cyard <= 0) {
        resolve_play(gain, 0);
        return 1;
    }
    if (possession == 1 && cyard >= 100) {
        resolve_play(gain, 0);
        return 1;
    }
    if (px[carrier_idx] <= 15 || px[carrier_idx] >= 107) {
        resolve_play(gain, 0);           /* saiu pela lateral */
        return 1;
    }
    if (play_frames > 25 && tackled()) {
        tackles++;
        sfx_start(3);
        resolve_play(gain, 0);
        return 1;
    }
    if (play_frames > 900) {             /* trava de seguranca */
        resolve_play(gain, 0);
        return 1;
    }
    return 0;
}

static void throw_ball(void)
{
    ball_x = px[0] + 2;
    ball_y = py[0];
    ball_tx = px[1];
    ball_ty = py[1] + atk_dir() * 14;
    ball_ty = clampi(ball_ty, 26, 166);
    phase = PH_AIR;
    sfx_start(1);
}

static void update_air(void)
{
    int i, rd, dd = 999;
    move_toward(1, ball_tx, ball_ty, 1, 1);
    ai_defense(1);
    if (ball_x < ball_tx) ball_x += ball_tx - ball_x > 3 ? 3 : 1;
    else if (ball_x > ball_tx) ball_x -= ball_x - ball_tx > 3 ? 3 : 1;
    if (ball_y < ball_ty) ball_y += ball_ty - ball_y > 3 ? 3 : 1;
    else if (ball_y > ball_ty) ball_y -= ball_y - ball_y > 3 ? 3 : 1;
    if (iabs(ball_x - ball_tx) > 2 || iabs(ball_y - ball_ty) > 2)
        return;
    rd = iabs(px[1] - ball_tx) + iabs(py[1] - ball_ty);
    for (i = 5; i < 11; i++) {
        int d = iabs(px[i] - ball_tx) + iabs(py[i] - ball_ty);
        if (d < dd) dd = d;
    }
    carrier_idx = 1;
    px[1] = clampi(ball_tx, 16, 106);
    py[1] = clampi(ball_ty, 26, 166);
    if (dd < 7 && rnd100() < 35) {
        resolve_play(0, 1);              /* interceptacao */
    } else if (rd < 16) {
        phase = PH_PLAY;                 /* recepcao: agora corre */
        play_frames = 30;
        sfx_start(1);
    } else {
        resolve_play(0, 2);              /* incompleto */
    }
}

static void update_kick(void)
{
    if (ball_x < ball_tx) ball_x++;
    else if (ball_x > ball_tx) ball_x--;
    if (ball_y < ball_ty) ball_y += ball_ty - ball_y > 4 ? 4 : 1;
    else if (ball_y > ball_ty) ball_y -= ball_y - ball_ty > 4 ? 4 : 1;
    if (iabs(ball_x - ball_tx) <= 1 && iabs(ball_y - ball_ty) <= 1)
        resolve_kick();
}

/* ---------------- partida ---------------- */
static int play_game(void)
{
    int prev_input = 0xFFFF;
    unsigned int sec_ticks = ticks;
    unsigned int last_ticks = ticks;
    score_you = 0; score_cpu = 0;
    quarter = 1; clock_sec = 120;
    possession = 0; ball_yard = 25;
    down_no = 1; to_go = 10;
    menu_sel = 0; play_type = 0;
    touchdowns = 0; field_goals = 0;
    interceptions = 0; tackles = 0;
    yards_gained = 0; clock_expired = 0;
    rng_state ^= (unsigned int)(ticks + 0x2545U);
    if (rng_state == 0) rng_state = 0xACE1U;
    enter_call();

    while (phase != PH_OVER) {
        int input = read_input();
        int edge = input & ~prev_input;
        frame_no++;

        /* relogio corre durante a jogada */
        if (phase == PH_PLAY || phase == PH_PASS ||
            phase == PH_AIR || phase == PH_KICK) {
            if (ticks - sec_ticks >= 368U) {
                sec_ticks += 368U;
                clock_sec--;
                if (clock_sec <= 0) {
                    if (quarter < 4) {
                        advance_quarter();
                        draw_hud(0);
                    } else {
                        clock_sec = 0;
                        clock_expired = 1;
                    }
                }
            }
        } else {
            sec_ticks = ticks;
        }

        if (phase == PH_CALL) {
            if (possession == 0) {
                if (edge & MOVE_UP) {
                    menu_sel = menu_sel == 0 ? 2 : menu_sel - 1;
                    draw_menu_box();
                } else if (edge & MOVE_DOWN) {
                    menu_sel = menu_sel == 2 ? 0 : menu_sel + 1;
                    draw_menu_box();
                } else if (edge & MOVE_FIRE) {
                    play_type = menu_sel;
                    snap();
                }
            } else {
                if (--cpu_call_timer <= 0)
                    snap();
            }
        } else if (phase == PH_MSG) {
            if (--msg_timer <= 0 ||
                ((edge & MOVE_FIRE) && msg_timer < 35)) {
                if (msg_next == 1) {
                    phase = PH_OVER;
                    break;
                }
                if (clock_expired) {
                    clock_expired = 0;
                    if (advance_quarter()) {
                        phase = PH_OVER;
                        break;
                    }
                }
                enter_call();
            }
        } else {
            int dt, step;
            erase_players();
            /* compensacao por dt: varios passos de logica por
               quadro desenhado (desenho de 11 jogadores e lento) */
            dt = (int)((ticks - last_ticks) / 12U);
            last_ticks = ticks;
            if (dt < 1) dt = 1;
            if (dt > 5) dt = 5;
            for (step = 0; step < dt; step++) {
                int step_edge = step == 0 ? edge : 0;
                play_frames++;
                if (phase == PH_PLAY) {
                    if (possession == 0)
                        player_move(carrier_idx, input);
                    else {
                        player_move(5, input);
                        cpu_carrier_ai();
                    }
                    ai_defense(carrier_idx);
                    ai_blockers();
                    if (check_play_end())
                        break;
                } else if (phase == PH_PASS) {
                    receiver_route();
                    ai_defense(0);
                    ai_blockers();
                    if (possession == 0) {
                        player_move(0, input);
                        if (step_edge & MOVE_FIRE)
                            throw_ball();
                        else if (play_frames > 25 && tackled()) {
                            tackles++;
                            sfx_start(3);
                            resolve_play((y_to_yard(py[0] + 4) -
                                          start_yard), 0);
                            break;
                        }
                    } else {
                        player_move(5, input);
                        if (--throw_timer <= 0)
                            throw_ball();
                    }
                } else if (phase == PH_AIR) {
                    if (possession == 1)
                        player_move(5, input);
                    update_air();
                    if (phase == PH_MSG)
                        break;
                } else if (phase == PH_KICK) {
                    update_kick();
                    if (phase == PH_MSG)
                        break;
                } else {
                    break;
                }
            }
            if (phase == PH_PLAY || phase == PH_PASS ||
                phase == PH_AIR || phase == PH_KICK) {
                draw_players();
                draw_hud(0);
            }
        }
        if (phase == PH_CALL || phase == PH_MSG)
            last_ticks = ticks;
        prev_input = input;
        sfx_tick(1);
        frame_wait();
    }
    return score_you > score_cpu ? 1 :
           score_you < score_cpu ? 0 : 2;
}

/* ---------------- titulo e fim ---------------- */
static void draw_title(void)
{
    score_you = 0; score_cpu = 0; quarter = 1; clock_sec = 120;
    possession = 0; ball_yard = 50; down_no = 1; to_go = 10;
    play_type = 0; phase = PH_CALL;
    draw_field();
    formation();
    draw_players();
    rect_fast(10, 44, 108, 62, COL_YELLOW);
    rect_fast(12, 46, 104, 58, COL_BLUE);
    draw_text_c(50, "AMERICAN", COL_RED, 2);
    draw_text_c(48, "AMERICAN", COL_YELLOW, 2);
    draw_text_c(64, "FOOTBALL", COL_RED, 2);
    draw_text_c(62, "FOOTBALL", COL_YELLOW, 2);
    draw_text_c(82, "4 DOWNS TO MOVE 10", COL_GREEN, 1);
    draw_text_c(92, "TD 7 - FG 3 - 4 QTRS", COL_YELLOW, 1);
    rect_fast(0, 176, 128, 16, COL_BLUE);
    draw_text_c(178, "MARCELO COELHO SILVA", COL_YELLOW, 1);
    draw_text_c(185, "M KEYS - FIRE JOYSTICK", COL_GREEN, 1);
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
    }
}

static void game_over_screen(int result)
{
    int input, prev = 0xFFFF;
    erase_players();
    draw_field();
    formation();
    draw_players();
    rect_fast(18, 62, 92, 66, COL_YELLOW);
    rect_fast(20, 64, 88, 62, COL_BLUE);
    if (result == 1)
        draw_text_c(70, "YOU WIN!", COL_YELLOW, 2);
    else if (result == 0)
        draw_text_c(70, "CPU WINS", COL_RED, 2);
    else
        draw_text_c(70, "DRAW", COL_YELLOW, 2);
    draw_text(38, 90, "YOU", COL_GREEN, 1);
    draw_num(54, 90, (unsigned int)score_you, 2, COL_YELLOW);
    draw_text(70, 90, "CPU", COL_GREEN, 1);
    draw_num(86, 90, (unsigned int)score_cpu, 2, COL_YELLOW);
    draw_text_c(102, "TOUCHDOWNS", COL_GREEN, 1);
    draw_num(62, 110, (unsigned int)touchdowns, 2, COL_YELLOW);
    draw_text_c(119, "FIRE FOR TITLE", COL_GREEN, 1);
    draw_hud(0);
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
        mirror_score();
        game_over_screen(won);
    }
    return 0;
}
