/*
 * SHOOTING INVADERS MC-1000 - conversao para o CCE MC-1000
 * ---------------------------------------------------------
 * Sequencia 03 do conjunto "Jogos PC 6001 - MC 1000", pedido de
 * Marcelo Coelho Silva em 2026-12-18. Shooting Invaders (PonyCa,
 * NEC PC-6001 Mode 1) e um clone de Space Invaders; esta e uma
 * implementacao ORIGINAL, escrita do zero em C (z88dk, alvo
 * +mc1000) a partir das regras classicas publicas do genero:
 * formacao de invasores que marcha, desce e acelera conforme e
 * dizimada, escudos destrutiveis, canhao com um tiro por vez,
 * bombas inimigas, nave-mae bonus, vidas, vida extra e ondas.
 * Nenhuma ROM, codigo, desenho ou som do original foi copiado;
 * sprites, sons e textos sao originais, feitos para o MC-1000.
 * Preparado pelo Dr. Marcelo Coelho Silva, advogado OAB-ES 28266.
 *
 * Motor reaproveitado dos portes anteriores (Freeway/H.E.R.O./
 * Pitfall! MC-1000, provados no MAME4droid do Marcelo):
 *  - Modo de jogo do MC-1000: fita principal -subtype=gaming
 *    (TLOAD, origem 0x0100, entrada 0x0200), pagina de variaveis
 *    0x0100-0x01FF reinicializada na partida, placar espelhado em
 *    MC_SCOREA/MC_SCOREB (em dezenas) e IRQ da ROM NAO encadeada.
 *  - MC6847 em CG6: 128x192, 4 cores, VRAM em 0x8000, porta
 *    0x80 = 0x98 (CSS=0: verde/amarelo/azul/vermelho). CSS=0 e o
 *    certo aqui: azul e o espaco/fundo, verde sao o canhao, os
 *    escudos e a fileira de baixo, amarelo sao o tiro e as
 *    fileiras do meio, vermelho sao a fileira de cima, as bombas
 *    e a nave-mae. O CSS=1 (buff/ciano/magenta/laranja) nao tem
 *    verde nem vermelho e daria fundo magenta ou ciano.
 *  - Desenho incremental: campo desenhado uma vez por onda; a
 *    formacao so e apagada/redesenhada no passo dela e as
 *    entidades moveis sao apagadas na posicao velha e desenhadas
 *    na nova - nada de apagar a tela toda a cada quadro.
 *  - AY-3-8910 direto, reg7 reescrito a cada varredura da matriz.
 *  - Joystick 1 em paralelo a linha Y1 (sobe=I, desce=Q,
 *    esquerda=Y, direita=1, fogo=9). Quem comeca escolhe o modo:
 *    fogo = joystick; M/espaco = teclado (O/P lados, M/espaco
 *    atira). Sem isso o Q (baixo do joystick) confundiria.
 *  - IRQ propria de 368 Hz so contando ticks; movimento
 *    compensado por dt (passos por quadro).
 *
 * Controles: esquerda/direita move o canhao; fogo atira.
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
#define COLS        8
#define ROWS        5
#define INV_W       10
#define INV_H       7
#define INV_DX      13
#define INV_DY      11
#define NSHIELD     4
#define SH_COLS     8
#define SH_ROWS     6
#define SHIELD_Y    142
#define CANNON_Y    168
#define GROUND_Y    182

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
    {'L', {4,4,4,4,7}},
    {'M', {5,7,7,5,5}}, {'N', {5,7,7,7,5}}, {'O', {2,5,5,5,2}},
    {'P', {6,5,6,4,4}}, {'Q', {2,5,5,6,3}}, {'R', {6,5,6,5,5}},
    {'S', {3,4,2,1,6}}, {'T', {7,2,2,2,2}}, {'V', {5,5,5,5,2}}, {'Y', {5,5,2,2,2}}, {'-', {0,0,7,0,0}}, {'!', {2,2,2,0,2}}, {'U', {5,5,5,5,7}}, {':', {0,2,0,2,0}},
    {'B', {6,5,6,5,6}}, {'J', {7,1,1,5,2}},
    {'K', {5,6,4,6,5}}, {'W', {5,5,7,7,5}},
    {'X', {5,5,2,5,5}}, {'Z', {7,1,2,4,7}}, {'=', {0,7,0,7,0}},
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

static void blit_sprite(int x, int y, int wb, int h,
                        const unsigned char *spr, int mirror);
#asm
_blit_sprite:
    push ix
    ld ix,0
    add ix,sp
    ld a,(ix+4)         ; mirror
    ld (bs_mirror),a
    ld l,(ix+6)         ; spr
    ld h,(ix+7)
    ld (bs_spr),hl
    ld a,(ix+8)         ; h
    ld (bs_h),a
    ld a,(ix+10)        ; wb
    ld (bs_wb),a
    ld l,(ix+12)        ; y
    ld h,0
    add hl,hl
    add hl,hl
    add hl,hl
    add hl,hl
    add hl,hl
    ld de,$8000
    add hl,de
    ld a,(ix+14)        ; x
    ld b,a
    srl a
    srl a
    ld e,a
    ld d,0
    add hl,de
    ld (bs_dst),hl
    ld a,b
    and 3
    add a,a
    ld (bs_shift),a
    pop ix
bs_row:
    xor a
    ld (bs_pm),a
    ld (bs_pd),a
    ld (bs_col),a
bs_col_loop:
    xor a
    ld (bs_m),a
    ld (bs_d),a
    ld a,(bs_col)
    ld b,a
    ld a,(bs_wb)
    cp b
    jr z,bs_have
    jr c,bs_have
    ld a,(bs_mirror)
    or a
    jr z,bs_idx_ok
    ld a,(bs_wb)
    dec a
    sub b
    ld b,a
bs_idx_ok:
    ld a,b
    add a,a
    ld e,a
    ld d,0
    ld hl,(bs_spr)
    add hl,de
    ld a,(hl)
    ld (bs_m),a
    inc hl
    ld a,(hl)
    ld (bs_d),a
    ld a,(bs_mirror)
    or a
    jr z,bs_have
    ld a,(bs_m)
    call bs_mirror_byte
    ld (bs_m),a
    ld a,(bs_d)
    call bs_mirror_byte
    ld (bs_d),a
bs_have:
    ld a,(bs_shift)
    or a
    jr z,bs_noshift
    ld b,a
    ld a,(bs_m)
    call bs_shr
    ld c,a
    ld a,(bs_shift)
    ld b,a
    ld a,8
    sub b
    ld b,a
    ld a,(bs_pm)
    call bs_shl
    or c
    ld (bs_om),a
    ld a,(bs_shift)
    ld b,a
    ld a,(bs_d)
    call bs_shr
    ld c,a
    ld a,(bs_shift)
    ld b,a
    ld a,8
    sub b
    ld b,a
    ld a,(bs_pd)
    call bs_shl
    or c
    ld (bs_od),a
    jr bs_write
bs_noshift:
    ld a,(bs_m)
    ld (bs_om),a
    ld a,(bs_d)
    ld (bs_od),a
bs_write:
    ld a,(bs_om)
    or a
    jr z,bs_next
    ld hl,(bs_dst)
    ld a,(bs_col)
    ld e,a
    ld d,0
    add hl,de
    ld a,(bs_om)
    cpl
    and (hl)
    ld b,a
    ld a,(bs_od)
    or b
    ld (hl),a
bs_next:
    ld a,(bs_m)
    ld (bs_pm),a
    ld a,(bs_d)
    ld (bs_pd),a
    ld a,(bs_col)
    inc a
    ld (bs_col),a
    ld b,a
    ld a,(bs_wb)
    cp b
    jp nc,bs_col_loop
    ld hl,(bs_spr)
    ld a,(bs_wb)
    add a,a
    ld e,a
    ld d,0
    add hl,de
    ld (bs_spr),hl
    ld hl,(bs_dst)
    ld de,32
    add hl,de
    ld (bs_dst),hl
    ld a,(bs_h)
    dec a
    ld (bs_h),a
    jp nz,bs_row
    ret
bs_mirror_byte:
    ld b,a
    srl a
    srl a
    and $33
    ld c,a
    ld a,b
    sla a
    sla a
    and $CC
    or c
    rlca
    rlca
    rlca
    rlca
    ret
bs_shr:
    srl a
    djnz bs_shr
    ret
bs_shl:
    sla a
    djnz bs_shl
    ret
bs_dst: dw 0
bs_spr: dw 0
bs_wb: db 0
bs_h: db 0
bs_shift: db 0
bs_mirror: db 0
bs_col: db 0
bs_m: db 0
bs_d: db 0
bs_pm: db 0
bs_pd: db 0
bs_om: db 0
bs_od: db 0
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
 * Canal A: efeitos. Ruido no canal C: explosoes.
 * Mixer 0x5C: IOA saida (bit6=1), IOB entrada (bit7=0), tom A
 * ligado, tons B/C desligados, ruido so no C. A varredura da
 * matriz reescreve este mesmo valor no reg7. */
static int sfx_frames;
static int sfx_kind; /*1 tiro 2 invasor 3 explosao 4 nave-mae
                        5 bonus/onda 6 passo da formacao*/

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
    /* o passo da formacao nao atropela efeito mais importante */
    if (kind == 6 && sfx_frames > 3)
        return;
    sfx_kind = kind;
    if (kind == 1) sfx_frames = 8;
    else if (kind == 2) sfx_frames = 12;
    else if (kind == 3) sfx_frames = 36;
    else if (kind == 4) sfx_frames = 24;
    else if (kind == 5) sfx_frames = 48;
    else sfx_frames = 4;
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
        ay_tone(0, 90 + sfx_frames * 22, 10);          /* tiro */
    } else if (sfx_kind == 2) {
        ay_tone(0, 420 - sfx_frames * 24, 11);         /* invasor */
        ay_noise(10, 7);
    } else if (sfx_kind == 3) {
        ay_noise(6, 13);                               /* explosao */
        ay_tone(0, 160 + (36 - sfx_frames) * 10, 9);
    } else if (sfx_kind == 4) {
        ay_tone(0, (sfx_frames & 4) ? 190 : 285, 11);  /* nave-mae */
    } else if (sfx_kind == 5) {
        ay_tone(0, 255 - ((48 - sfx_frames) / 12) * 42, 11);
    } else {
        ay_tone(0, (sfx_frames & 2) ? 760 : 940, 9);   /* passo */
    }
}

/* ---------------- estado exposto (smoke test le pelo .map) ------- */
int cannon_x;
unsigned int score;
int lives;
int wave;
int invaders_alive;
int form_x, form_y, form_dir;
int form_interval;
int step_count;
int descend_count;
int shots_count;
int kills_count;
int deaths_count;
int shield_cells;
int bullet_active, bullet_x, bullet_y;
int bombs_active;
int bomb_x[4], bomb_y[4], bomb_on[4];
int mothership_active, mothership_x, mothership_y;
int invaded;
unsigned char invader_alive[ROWS * COLS];

static unsigned int hi_score;
static int frame_no;
static int inv_frame;            /* quadro de animacao 0/1 */
static int form_timer;
static int bomb_timer;
static int mother_timer;
static int mother_dir;
static int invuln;
static int extra_given;
static unsigned int rng_state;
static int expl_x, expl_y, expl_timer;
static unsigned char shield[NSHIELD][SH_ROWS * SH_COLS];

/* sprites originais no formato mascara/dados do blit (2 bits/px) */
static const unsigned char spr_inv[6][42] = {
    { 0x03, 0x03, 0xFC, 0xFC, 0x00, 0x00, 0x0F, 0x0F, 0xFF, 0xFF, 0x00, 0x00, 0x3C, 0x3C, 0xF3, 0xF3, 0xC0, 0xC0, 0xFF, 0xFF, 0xFF, 0xFF, 0xF0, 0xF0, 0xF3, 0xF3, 0xFC, 0xFC, 0xF0, 0xF0, 0xCC, 0xCC, 0x03, 0x03, 0x30, 0x30, 0x03, 0x03, 0x0C, 0x0C, 0x00, 0x00 },
    { 0x03, 0x03, 0xFC, 0xFC, 0x00, 0x00, 0x0F, 0x0F, 0xFF, 0xFF, 0x00, 0x00, 0x3C, 0x3C, 0xF3, 0xF3, 0xC0, 0xC0, 0xFF, 0xFF, 0xFF, 0xFF, 0xF0, 0xF0, 0x3F, 0x3F, 0xFF, 0xFF, 0xC0, 0xC0, 0x0C, 0x0C, 0xF3, 0xF3, 0x00, 0x00, 0x30, 0x30, 0x00, 0x00, 0xC0, 0xC0 },
    { 0xC3, 0x41, 0xFC, 0x54, 0x30, 0x10, 0xF3, 0x51, 0xFC, 0x54, 0xF0, 0x50, 0xFF, 0x55, 0xFF, 0x55, 0xF0, 0x50, 0xF3, 0x51, 0xFC, 0x54, 0xF0, 0x50, 0xFF, 0x55, 0xFF, 0x55, 0xF0, 0x50, 0x0F, 0x05, 0x0F, 0x05, 0x00, 0x00, 0x3C, 0x14, 0x03, 0x01, 0xC0, 0x40 },
    { 0xC3, 0x41, 0xFC, 0x54, 0x30, 0x10, 0xF3, 0x51, 0xFC, 0x54, 0xF0, 0x50, 0xFF, 0x55, 0xFF, 0x55, 0xF0, 0x50, 0xF3, 0x51, 0xFC, 0x54, 0xF0, 0x50, 0xFF, 0x55, 0xFF, 0x55, 0xF0, 0x50, 0x3C, 0x14, 0xF3, 0x51, 0xC0, 0x40, 0xC0, 0x40, 0x00, 0x00, 0x30, 0x10 },
    { 0x0F, 0x00, 0xFF, 0x00, 0x00, 0x00, 0xFF, 0x00, 0xFF, 0x00, 0xF0, 0x00, 0xF3, 0x00, 0xFC, 0x00, 0xF0, 0x00, 0xFF, 0x00, 0xFF, 0x00, 0xF0, 0x00, 0x3C, 0x00, 0xF3, 0x00, 0xC0, 0x00, 0xF0, 0x00, 0x00, 0x00, 0xF0, 0x00, 0xCC, 0x00, 0x03, 0x00, 0x30, 0x00 },
    { 0x0F, 0x00, 0xFF, 0x00, 0x00, 0x00, 0xFF, 0x00, 0xFF, 0x00, 0xF0, 0x00, 0xF3, 0x00, 0xFC, 0x00, 0xF0, 0x00, 0xFF, 0x00, 0xFF, 0x00, 0xF0, 0x00, 0x0F, 0x00, 0xFF, 0x00, 0x00, 0x00, 0x3C, 0x00, 0xF3, 0x00, 0xC0, 0x00, 0xF0, 0x00, 0x00, 0x00, 0xF0, 0x00 }
};
static const unsigned char spr_cannon[] = { 0x00, 0x00, 0x3C, 0x14, 0x00, 0x00, 0x00, 0x00, 0x3C, 0x14, 0x00, 0x00, 0x00, 0x00, 0xFF, 0x00, 0x00, 0x00, 0x00, 0x00, 0xFF, 0x00, 0x00, 0x00, 0x3F, 0x00, 0xFF, 0x00, 0xFC, 0x00, 0xFF, 0x00, 0xFF, 0x00, 0xFF, 0x00, 0xFF, 0x00, 0xFF, 0x00, 0xFF, 0x00, 0xFF, 0x00, 0xFF, 0x00, 0xFF, 0x00 };
static const unsigned char spr_mother[] = { 0x00, 0x00, 0xFF, 0xFF, 0xF0, 0xF0, 0x00, 0x00, 0x0F, 0x0F, 0xFF, 0xFF, 0xFF, 0xFF, 0x00, 0x00, 0x3C, 0x3C, 0xF0, 0xF0, 0xF3, 0xF3, 0xC0, 0xC0, 0xFF, 0xFF, 0xFF, 0xF5, 0xFF, 0xFF, 0xF0, 0xF0, 0x3F, 0x3F, 0xFF, 0xFF, 0xFF, 0xFF, 0xC0, 0xC0, 0x0F, 0x0F, 0x0F, 0x0F, 0x0F, 0x0F, 0x00, 0x00 };
static const int inv_score[3] = {30, 20, 10};
static const int shield_x[NSHIELD] = {8, 40, 72, 104};
/* forma inicial do escudo: 8x6 celulas de 2x2 px, com arco */
static const unsigned char shield_shape[SH_ROWS] = {
    0x7E, 0xFF, 0xFF, 0xE7, 0xC3, 0xC3
};

static unsigned int rnd(void)
{
    rng_state = rng_state * 25173U + 13849U;
    return (rng_state >> 8) & 0xFFU;
}

static int inv_type(int row)
{
    if (row == 0) return 0;
    if (row <= 2) return 1;
    return 2;
}

static void draw_invader(int row, int col)
{
    blit_sprite(form_x + col * INV_DX, form_y + row * INV_DY,
                3, INV_H, spr_inv[inv_type(row) * 2 + inv_frame], 0);
}

static void erase_invader_at(int row, int col, int fx, int fy)
{
    rect_fast(fx + col * INV_DX, fy + row * INV_DY,
              INV_W, INV_H, COL_BLUE);
}

static void draw_formation(void)
{
    int r, c;
    for (r = 0; r < ROWS; r++)
        for (c = 0; c < COLS; c++)
            if (invader_alive[r * COLS + c])
                draw_invader(r, c);
}

/* apaga a caixa envolvente da formacao viva (um rect_fast so);
 * as estrelas dentro da caixa somem, como ja sumiam no passo */
static void erase_formation_at(int fx, int fy)
{
    int r, c, min_c, max_c, min_r, max_r;
    min_c = COLS - 1; max_c = 0; min_r = ROWS - 1; max_r = 0;
    for (r = 0; r < ROWS; r++)
        for (c = 0; c < COLS; c++)
            if (invader_alive[r * COLS + c]) {
                if (c < min_c) min_c = c;
                if (c > max_c) max_c = c;
                if (r < min_r) min_r = r;
                if (r > max_r) max_r = r;
            }
    if (max_c < min_c)
        return;
    rect_fast(fx + min_c * INV_DX, fy + min_r * INV_DY,
              (max_c - min_c) * INV_DX + INV_W,
              (max_r - min_r) * INV_DY + INV_H, COL_BLUE);
}

static void draw_shield(int s)
{
    int r, c;
    rect_fast(shield_x[s], SHIELD_Y, SH_COLS * 2, SH_ROWS * 2,
              COL_BLUE);
    for (r = 0; r < SH_ROWS; r++) {
        int start = -1;
        for (c = 0; c <= SH_COLS; c++) {
            int on = 0;
            if (c < SH_COLS && shield[s][r * SH_COLS + c])
                on = 1;
            if (on && start < 0)
                start = c;
            if (!on && start >= 0) {
                rect_fast(shield_x[s] + start * 2, SHIELD_Y + r * 2,
                          (c - start) * 2, 2, COL_GREEN);
                start = -1;
            }
        }
    }
}

static void draw_shields(void)
{
    int s;
    for (s = 0; s < NSHIELD; s++)
        draw_shield(s);
}

static void draw_cannon(void)
{
    if (invuln > 0 && (frame_no & 4))
        return;                     /* piscando ao renascer */
    blit_sprite(cannon_x, CANNON_Y, 3, 8, spr_cannon, 0);
}

static void erase_cannon_at(int x)
{
    rect_fast(x, CANNON_Y, 12, 8, COL_BLUE);
}

static void mirror_score(void)
{
    /* placar espelhado em MC_SCOREA/MC_SCOREB, em dezenas */
    *(volatile unsigned char *)0x0123 =
        (unsigned char)(score / 10 > 255 ? 255 : score / 10);
    *(volatile unsigned char *)0x0124 =
        (unsigned char)(hi_score / 10 > 255 ? 255 : hi_score / 10);
}

static int hud_score, hud_lives, hud_wave;

static void draw_hud(int force)
{
    int i;
    if (force) {
        rect_fast(0, 0, 128, HUD_H, COL_BLUE);
        rect_fast(0, HUD_H - 1, 128, 1, COL_GREEN);
        draw_text(2, 2, "PONTOS", COL_GREEN, 1);
        draw_text(62, 2, "RECORDE", COL_GREEN, 1);
        draw_text(2, 8, "VIDAS", COL_GREEN, 1);
        draw_text(62, 8, "ONDA", COL_GREEN, 1);
        hud_score = hud_lives = hud_wave = -1;
        draw_num(92, 2, hi_score, 5, COL_YELLOW);
    }
    if ((int)score != hud_score) {
        hud_score = (int)score;
        rect_fast(28, 2, 20, 5, COL_BLUE);
        draw_num(28, 2, score, 5, COL_YELLOW);
        mirror_score();
    }
    if (lives != hud_lives) {
        hud_lives = lives;
        rect_fast(24, 7, 36, 6, COL_BLUE);
        for (i = 0; i < lives && i < 6; i++) {
            rect_fast(24 + i * 6, 9, 4, 2, COL_GREEN);
            rect_fast(25 + i * 6, 7, 2, 2, COL_YELLOW);
        }
    }
    if (wave != hud_wave) {
        hud_wave = wave;
        rect_fast(82, 8, 12, 5, COL_BLUE);
        draw_num(82, 8, (unsigned int)wave, 2, COL_YELLOW);
    }
}

static void draw_stars(void)
{
    int i;
    for (i = 0; i < 56; i++) {
        int x = (i * 37 + 11) % 128;
        int y = 16 + (i * 53 + 7) % 162;
        if (y >= SHIELD_Y - 2 && y < CANNON_Y + 10)
            continue;
        plot(x, y, (i & 3) == 0 ? COL_YELLOW : COL_GREEN);
    }
}

static void draw_field(void)
{
    rect_fast(0, HUD_H, 128, 192 - HUD_H, COL_BLUE);
    draw_stars();
    rect_fast(0, GROUND_Y, 128, 2, COL_GREEN);
    draw_shields();
    draw_formation();
    draw_cannon();
    draw_hud(1);
}

static void setup_shields(void)
{
    int s, r, c;
    shield_cells = 0;
    for (s = 0; s < NSHIELD; s++)
        for (r = 0; r < SH_ROWS; r++)
            for (c = 0; c < SH_COLS; c++) {
                int on = 0;
                if (shield_shape[r] & (0x80 >> c))
                    on = 1;
                shield[s][r * SH_COLS + c] = (unsigned char)on;
                if (on)
                    shield_cells++;
            }
}

static void setup_wave(void)
{
    int i, drop;
    for (i = 0; i < ROWS * COLS; i++)
        invader_alive[i] = 1;
    invaders_alive = ROWS * COLS;
    form_x = 13;
    drop = (wave - 1) * 6;
    if (drop > 18) drop = 18;
    form_y = 26 + drop;
    form_dir = 1;
    inv_frame = 0;
    form_timer = 10;
    bomb_timer = 70;
    mother_timer = 600;
    mothership_active = 0;
    bullet_active = 0;
    bombs_active = 0;
    for (i = 0; i < 4; i++)
        bomb_on[i] = 0;
    expl_timer = 0;
    setup_shields();
}

/* corroi o escudo em volta do ponto (px,py); 1 se acertou celula */
static int erode_shield(int px, int py)
{
    int s, cx, cy, dx, dy, hit;
    hit = 0;
    for (s = 0; s < NSHIELD; s++) {
        if (px < shield_x[s] || px >= shield_x[s] + SH_COLS * 2)
            continue;
        if (py < SHIELD_Y || py >= SHIELD_Y + SH_ROWS * 2)
            continue;
        cx = (px - shield_x[s]) / 2;
        cy = (py - SHIELD_Y) / 2;
        if (!shield[s][cy * SH_COLS + cx])
            return 0;
        for (dy = -1; dy <= 1; dy++)
            for (dx = -1; dx <= 1; dx++) {
                int nx = cx + dx, ny = cy + dy;
                if (dx != 0 && dy != 0)
                    continue;       /* cruz: sem os cantos */
                if (nx < 0 || nx >= SH_COLS ||
                    ny < 0 || ny >= SH_ROWS)
                    continue;
                if (shield[s][ny * SH_COLS + nx]) {
                    shield[s][ny * SH_COLS + nx] = 0;
                    shield_cells--;
                }
            }
        hit = 1;
        draw_shield(s);
        return hit;
    }
    return 0;
}

/* invasores descendo por cima dos escudos vao comendo as celulas */
static void invaders_eat_shields(void)
{
    int r, c, s, cx, cy;
    for (r = 0; r < ROWS; r++)
        for (c = 0; c < COLS; c++) {
            int ix, iy;
            if (!invader_alive[r * COLS + c])
                continue;
            ix = form_x + c * INV_DX;
            iy = form_y + r * INV_DY;
            if (iy + INV_H <= SHIELD_Y ||
                iy >= SHIELD_Y + SH_ROWS * 2)
                continue;
            for (s = 0; s < NSHIELD; s++) {
                int changed = 0;
                if (ix + INV_W <= shield_x[s] ||
                    ix >= shield_x[s] + SH_COLS * 2)
                    continue;
                for (cy = 0; cy < SH_ROWS; cy++)
                    for (cx = 0; cx < SH_COLS; cx++) {
                        int px = shield_x[s] + cx * 2;
                        int py = SHIELD_Y + cy * 2;
                        if (px + 2 > ix && px < ix + INV_W &&
                            py + 2 > iy && py < iy + INV_H &&
                            shield[s][cy * SH_COLS + cx]) {
                            shield[s][cy * SH_COLS + cx] = 0;
                            shield_cells--;
                            changed = 1;
                        }
                    }
                if (changed)
                    draw_shield(s);
            }
        }
}

static void add_score(int pts)
{
    score += (unsigned int)pts;
    if (score >= 1500 && !extra_given) {
        extra_given = 1;
        if (lives < 6)
            lives++;
        sfx_start(5);
    }
}

static int formation_interval(void)
{
    int iv;
    if (invaders_alive <= 1)
        return 1;                   /* o ultimo voa */
    if (invaders_alive <= 4)
        return 2;
    iv = 3 + invaders_alive / 5 - (wave - 1);
    if (iv < 2) iv = 2;
    if (iv > 12) iv = 12;
    return iv;
}

/* um passo da formacao; 1 se invadiu ate o canhao */
static int step_formation(void)
{
    int r, c, min_col, max_col, bottom;
    min_col = COLS - 1;
    max_col = 0;
    bottom = form_y;
    for (r = 0; r < ROWS; r++)
        for (c = 0; c < COLS; c++)
            if (invader_alive[r * COLS + c]) {
                if (c < min_col) min_col = c;
                if (c > max_col) max_col = c;
                if (form_y + r * INV_DY + INV_H > bottom)
                    bottom = form_y + r * INV_DY + INV_H;
            }
    erase_formation_at(form_x, form_y);
    if ((form_dir > 0 &&
         form_x + max_col * INV_DX + INV_W + 2 > 124) ||
        (form_dir < 0 && form_x + min_col * INV_DX - 2 < 4)) {
        form_y += 6;
        form_dir = -form_dir;
        descend_count++;
        bottom += 6;
    } else {
        form_x += form_dir * 2;
    }
    inv_frame ^= 1;
    step_count++;
    form_interval = formation_interval();
    draw_formation();
    invaders_eat_shields();
    if (form_y + ROWS * INV_DY > SHIELD_Y)
        draw_shields();     /* a caixa apagada pode ter pego escudo */
    sfx_start(6);
    if (bottom >= CANNON_Y - 4)
        return 1;
    return 0;
}

static int max_bombs(void)
{
    int n = 2;
    if (wave >= 2) n++;
    if (wave >= 4) n++;
    return n;
}

static void spawn_bomb(void)
{
    int i, tries;
    if (bombs_active >= max_bombs())
        return;
    for (tries = 0; tries < 12; tries++) {
        int idx = (int)(rnd() % (ROWS * COLS));
        int col, row;
        if (!invader_alive[idx])
            continue;
        col = idx % COLS;
        row = ROWS - 1;
        while (row >= 0 && !invader_alive[row * COLS + col])
            row--;
        if (row < 0)
            continue;
        for (i = 0; i < 4; i++)
            if (!bomb_on[i]) {
                bomb_on[i] = 1;
                bomb_x[i] = form_x + col * INV_DX + 4;
                bomb_y[i] = form_y + row * INV_DY + INV_H + 1;
                bombs_active++;
                return;
            }
        return;
    }
}

static void kill_bomb(int i)
{
    if (bomb_on[i]) {
        bomb_on[i] = 0;
        bombs_active--;
    }
}

/* apaga as entidades moveis na posicao atual (antes de atualizar) */
static void erase_dynamics(void)
{
    int i;
    erase_cannon_at(cannon_x);
    if (bullet_active)
        rect_fast(bullet_x, bullet_y, 2, 6, COL_BLUE);
    for (i = 0; i < 4; i++)
        if (bomb_on[i])
            rect_fast(bomb_x[i] - 1, bomb_y[i], 4, 7, COL_BLUE);
    if (mothership_active)
        rect_fast(mothership_x, mothership_y, 14, 6, COL_BLUE);
    if (expl_timer > 0)
        rect_fast(expl_x, expl_y, 12, 8, COL_BLUE);
}

static void draw_dynamics(void)
{
    int i;
    if (expl_timer > 0) {
        rect_fast(expl_x + 1, expl_y + 3, 10, 2, COL_YELLOW);
        rect_fast(expl_x + 5, expl_y, 2, 8, COL_RED);
        plot(expl_x, expl_y, COL_RED);
        plot(expl_x + 11, expl_y, COL_RED);
        plot(expl_x, expl_y + 7, COL_RED);
        plot(expl_x + 11, expl_y + 7, COL_RED);
    }
    if (mothership_active)
        blit_sprite(mothership_x, mothership_y, 4, 6, spr_mother, 0);
    for (i = 0; i < 4; i++)
        if (bomb_on[i]) {
            int wig = ((frame_no >> 1) + i) & 3;
            int bx = bomb_x[i];
            if (wig == 1) bx++;
            if (wig == 3) bx--;
            rect_fast(bx, bomb_y[i], 2, 3, COL_RED);
            rect_fast(bx - 1, bomb_y[i] + 3, 2, 2, COL_YELLOW);
            rect_fast(bx, bomb_y[i] + 5, 2, 2, COL_RED);
        }
    if (bullet_active)
        rect_fast(bullet_x, bullet_y, 2, 6, COL_YELLOW);
    draw_cannon();
}

/* tiro do jogador subindo de old_y ate bullet_y (varredura) */
static int bullet_hits(void)
{
    int r, c, i, top, bot;
    top = bullet_y;
    bot = bullet_y + 6;
    /* nave-mae */
    if (mothership_active &&
        bullet_x + 2 > mothership_x &&
        bullet_x < mothership_x + 14 &&
        top < mothership_y + 6 && bot > mothership_y) {
        int pts = 50 + (int)((shots_count * 37) % 6) * 50;
        expl_x = mothership_x;
        expl_y = mothership_y;
        expl_timer = 14;
        mothership_active = 0;
        mother_timer = 750 + (int)(rnd() % 450);
        add_score(pts);
        sfx_start(4);
        return 1;
    }
    /* invasor */
    for (r = 0; r < ROWS; r++)
        for (c = 0; c < COLS; c++) {
            int ix, iy;
            if (!invader_alive[r * COLS + c])
                continue;
            ix = form_x + c * INV_DX;
            iy = form_y + r * INV_DY;
            if (bullet_x + 2 > ix && bullet_x < ix + INV_W &&
                top < iy + INV_H && bot > iy) {
                invader_alive[r * COLS + c] = 0;
                invaders_alive--;
                kills_count++;
                erase_invader_at(r, c, form_x, form_y);
                expl_x = ix;
                expl_y = iy;
                expl_timer = 10;
                add_score(inv_score[inv_type(r)]);
                sfx_start(2);
                return 1;
            }
        }
    /* bomba inimiga: os dois se anulam */
    for (i = 0; i < 4; i++)
        if (bomb_on[i] &&
            bullet_x + 2 > bomb_x[i] - 1 &&
            bullet_x < bomb_x[i] + 3 &&
            top < bomb_y[i] + 7 && bot > bomb_y[i]) {
            rect_fast(bomb_x[i] - 1, bomb_y[i], 4, 7, COL_BLUE);
            kill_bomb(i);
            sfx_start(2);
            return 1;
        }
    /* escudo: testa a ponta e o corpo do tiro */
    if (erode_shield(bullet_x, top) ||
        erode_shield(bullet_x + 1, top + 3))
        return 1;
    return 0;
}

/* atualiza um passo; 0 segue, 1 canhao atingido, 2 onda limpa,
 * 3 invasao chegou ao canhao */
static int update_game(int input)
{
    int i;
    if (expl_timer > 0)
        expl_timer--;
    if (invuln > 0)
        invuln--;

    /* canhao */
    if (input & MOVE_LEFT)
        cannon_x -= 2;
    if (input & MOVE_RIGHT)
        cannon_x += 2;
    if (cannon_x < 2) cannon_x = 2;
    if (cannon_x > 114) cannon_x = 114;

    /* tiro (um por vez, como no classico) */
    if ((input & MOVE_FIRE) && !bullet_active) {
        bullet_active = 1;
        bullet_x = cannon_x + 5;
        bullet_y = CANNON_Y - 7;
        shots_count++;
        sfx_start(1);
    }
    if (bullet_active) {
        bullet_y -= 4;
        if (bullet_y < HUD_H + 2) {
            bullet_active = 0;
        } else if (bullet_hits()) {
            bullet_active = 0;
            if (invaders_alive <= 0)
                return 2;
        }
    }

    /* formacao */
    form_timer--;
    if (form_timer <= 0) {
        form_timer = formation_interval();
        if (step_formation())
            return 3;
    }

    /* bombas */
    bomb_timer--;
    if (bomb_timer <= 0) {
        int iv = 52 - wave * 4 - (ROWS * COLS - invaders_alive) / 3;
        if (iv < 16) iv = 16;
        bomb_timer = iv;
        spawn_bomb();
    }
    for (i = 0; i < 4; i++) {
        int speed;
        if (!bomb_on[i])
            continue;
        speed = 2;
        if (wave >= 3) speed = 3;
        bomb_y[i] += speed;
        if (bomb_y[i] > GROUND_Y - 6) {
            kill_bomb(i);
            continue;
        }
        if (erode_shield(bomb_x[i], bomb_y[i] + 6) ||
            erode_shield(bomb_x[i] + 1, bomb_y[i] + 4)) {
            kill_bomb(i);
            continue;
        }
        if (invuln <= 0 &&
            bomb_x[i] + 2 > cannon_x &&
            bomb_x[i] < cannon_x + 12 &&
            bomb_y[i] + 7 >= CANNON_Y &&
            bomb_y[i] < CANNON_Y + 8) {
            kill_bomb(i);
            return 1;
        }
    }

    /* nave-mae bonus */
    if (mothership_active) {
        mothership_x += mother_dir;
        if (mothership_x < -14 || mothership_x > 128) {
            mothership_active = 0;
            mother_timer = 750 + (int)(rnd() % 450);
        }
    } else {
        mother_timer--;
        if (mother_timer <= 0 && invaders_alive > 4) {
            mothership_active = 1;
            mothership_y = HUD_H + 3;
            if (rnd() & 1) {
                mother_dir = 1;
                mothership_x = -13;
            } else {
                mother_dir = -1;
                mothership_x = 127;
            }
            sfx_start(4);
        }
    }
    return 0;
}

static void death_animation(void)
{
    int i;
    sfx_start(3);
    for (i = 0; i < 42; i++) {
        erase_cannon_at(cannon_x);
        rect_fast(cannon_x - 2, CANNON_Y - 4, 16, 12, COL_BLUE);
        if (i & 4) {
            rect_fast(cannon_x, CANNON_Y + 2, 12, 3, COL_RED);
            rect_fast(cannon_x + 4, CANNON_Y - 3, 4, 10, COL_YELLOW);
        } else {
            rect_fast(cannon_x + 1, CANNON_Y, 10, 6, COL_YELLOW);
            plot(cannon_x - 1, CANNON_Y - 2, COL_RED);
            plot(cannon_x + 12, CANNON_Y - 2, COL_RED);
        }
        sfx_tick(1);
        frame_wait();
        frame_no++;
    }
    rect_fast(cannon_x - 2, CANNON_Y - 4, 16, 12, COL_BLUE);
    sound_off();
}

/* joga uma partida; devolve 0 = fim (vidas ou invasao) */
static int play_game(void)
{
    unsigned int last_ticks = ticks;
    score = 0;
    lives = 3;
    wave = 1;
    shots_count = 0;
    kills_count = 0;
    deaths_count = 0;
    step_count = 0;
    descend_count = 0;
    invaded = 0;
    extra_given = 0;
    invuln = 0;
    cannon_x = 58;
    rng_state = (unsigned int)(ticks + 0x2545U);
    setup_wave();
    draw_field();

    while (lives > 0) {
        int input, dt, step, result = 0;
        unsigned int now = ticks;
        dt = (int)((now - last_ticks) / 12U);
        last_ticks = now;
        if (dt < 1) dt = 1;
        if (dt > 3) dt = 3;
        frame_no++;
        input = read_input();
        erase_dynamics();
        for (step = 0; step < dt && result == 0; step++)
            result = update_game(input);
        if (result == 1) {                  /* canhao atingido */
            int i;
            bullet_active = 0;
            for (i = 0; i < 4; i++)
                if (bomb_on[i]) {
                    rect_fast(bomb_x[i] - 1, bomb_y[i], 4, 7,
                              COL_BLUE);
                    kill_bomb(i);
                }
            if (mothership_active)
                rect_fast(mothership_x, mothership_y, 14, 6,
                          COL_BLUE);
            expl_timer = 0;
            deaths_count++;
            lives--;
            draw_hud(0);
            death_animation();
            if (lives <= 0)
                return 0;
            cannon_x = 58;
            invuln = 75;
            bomb_timer = 60;
            draw_cannon();
            draw_hud(0);
            last_ticks = ticks;
            continue;
        }
        if (result == 2) {                  /* onda limpa */
            int i;
            draw_dynamics();
            draw_hud(0);
            sfx_start(5);
            for (i = 0; i < 50; i++) {
                sfx_tick(1);
                frame_wait();
                frame_no++;
            }
            sound_off();
            wave++;
            cannon_x = 58;
            invuln = 45;
            setup_wave();
            draw_field();
            last_ticks = ticks;
            continue;
        }
        if (result == 3) {                  /* invasao */
            invaded = 1;
            draw_dynamics();
            draw_hud(0);
            sfx_start(3);
            {
                int i;
                for (i = 0; i < 42; i++) {
                    sfx_tick(1);
                    frame_wait();
                    frame_no++;
                }
            }
            sound_off();
            return 0;
        }
        draw_dynamics();
        draw_hud(0);
        sfx_tick(dt);
        frame_wait();
    }
    return 0;
}

/* ---------------- titulo e fim de jogo -------------------------- */
static void draw_title(void)
{
    int r;
    rect_fast(0, 0, 128, 192, COL_BLUE);
    draw_stars();
    draw_text_c(16, "SHOOTING", COL_RED, 3);
    draw_text_c(14, "SHOOTING", COL_YELLOW, 3);
    draw_text_c(34, "INVADERS", COL_RED, 3);
    draw_text_c(32, "INVADERS", COL_GREEN, 3);
    draw_text_c(54, "PC-6001 - MC-1000", COL_YELLOW, 1);
    form_x = 24;
    form_y = 66;
    inv_frame = 0;
    for (r = 0; r < 3; r++) {
        blit_sprite(34, 66 + r * 13, 3, INV_H, spr_inv[r * 2], 0);
        draw_text(52, 67 + r * 13, "=", COL_YELLOW, 1);
        draw_num(58, 67 + r * 13, (unsigned int)inv_score[r], 2,
                 COL_YELLOW);
        draw_text(68, 67 + r * 13, "PONTOS", COL_GREEN, 1);
    }
    setup_shields();
    draw_shields();
    cannon_x = 58;
    invuln = 0;
    draw_cannon();
    rect_fast(0, GROUND_Y, 128, 2, COL_GREEN);
    draw_text_c(112, "NAVE-MAE = BONUS", COL_RED, 1);
    draw_text_c(122, "O P MOVE - M ATIRA", COL_GREEN, 1);
    draw_text_c(132, "VIDA EXTRA AOS 1500", COL_GREEN, 1);
    if (hi_score > 0) {
        draw_text(36, 186, "RECORDE", COL_GREEN, 1);
        draw_num(66, 186, hi_score, 5, COL_YELLOW);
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
        if ((frame_no % 18) == 0) {     /* anima os exemplos */
            int r;
            inv_frame ^= 1;
            for (r = 0; r < 3; r++) {
                rect_fast(34, 66 + r * 13, INV_W, INV_H, COL_BLUE);
                blit_sprite(34, 66 + r * 13, 3, INV_H,
                            spr_inv[r * 2 + inv_frame], 0);
            }
        }
        if ((frame_no & 15) == 0) {
            rect_fast(8, 172, 112, 7, COL_BLUE);
            if ((frame_no >> 4) & 1)
                draw_text_c(173, "M TECLADO - FOGO JOYSTICK",
                            COL_YELLOW, 1);
        }
    }
}

static void game_over_screen(void)
{
    int input, prev = 0xFFFF;
    rect_fast(14, 52, 100, 84, COL_GREEN);
    rect_fast(16, 54, 96, 80, COL_BLUE);
    if (invaded) {
        draw_text_c(64, "INVASAO!", COL_RED, 2);
        draw_text_c(62, "INVASAO!", COL_YELLOW, 2);
    } else {
        draw_text_c(64, "FIM DE JOGO", COL_RED, 2);
        draw_text_c(62, "FIM DE JOGO", COL_YELLOW, 2);
    }
    draw_text(30, 86, "PONTOS", COL_GREEN, 1);
    draw_num(58, 86, score, 5, COL_YELLOW);
    draw_text(30, 96, "ONDA", COL_GREEN, 1);
    draw_num(58, 96, (unsigned int)wave, 2, COL_YELLOW);
    draw_text(30, 106, "RECORDE", COL_GREEN, 1);
    draw_num(62, 106, hi_score, 5, COL_YELLOW);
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
