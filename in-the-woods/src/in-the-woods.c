/*
 * IN THE WOODS MC-1000 - conversao homebrew para o CCE MC-1000
 * ------------------------------------------------------------
 * Recriacao ORIGINAL, escrita do zero em C (z88dk, alvo +mc1000),
 * inspirada na mecanica documentada de In the Woods (AX-2,
 * ASCII, 1982, NEC PC-6001 Mode 1): coletar os diamantes na
 * floresta antes da meia-noite evitando as arvores mortais.
 * Nenhuma ROM, codigo, desenho ou som do original foi copiado;
 * floresta, sprites, regras de detalhe e sons sao originais,
 * feitos para o hardware do MC-1000.
 * Sequencia 07 do conjunto "Jogos PC 6001 - MC 1000".
 * Credito: Preparado pelo Dr. Marcelo Coelho Silva, advogado
 * OAB-ES 28266.
 *
 * Motor reaproveitado dos portes anteriores (Freeway/H.E.R.O./
 * Pitfall! MC-1000, provados no MAME4droid do Marcelo):
 *  - Modo de jogo do MC-1000: fita principal -subtype=gaming
 *    (TLOAD, origem 0x0100, entrada 0x0200), pagina de variaveis
 *    0x0100-0x01FF reinicializada na partida, placar espelhado em
 *    MC_SCOREA/MC_SCOREB e IRQ da ROM NAO encadeada.
 *  - MC6847 em CG6: 128x192, 4 cores, VRAM em 0x8000, porta
 *    0x80 = 0x98 (CSS=0: verde/amarelo/azul/vermelho). CSS=0 e o
 *    certo aqui: verde da floresta, azul da noite, amarelo dos
 *    diamantes e da lua, vermelho das arvores mortais e da
 *    cabana. O CSS=1 (buff/ciano/magenta/laranja) nao tem verde
 *    nem azul: a floresta noturna sumiria.
 *  - Desenho incremental: cena desenhada uma vez por noite;
 *    dentro dela so heroi e coruja sao apagados (save-under) e
 *    redesenhados, diamante coletado e apagado no lugar e o HUD
 *    so repinta quando muda. Nada de apagar a tela toda.
 *  - AY-3-8910 direto, reg7 reescrito a cada varredura da matriz.
 *  - Joystick 1 em paralelo a linha Y1 (sobe=I, desce=Q,
 *    esquerda=Y, direita=1, fogo=9). Quem comeca escolhe o modo:
 *    fogo = joystick (Q desce); M/espaco = teclado (Q/I sobe,
 *    A desce, O/P lados). Sem isso Q geraria sobe+desce.
 *  - IRQ propria de 368 Hz so contando ticks; relogio da noite
 *    contado pelos ticks.
 *
 * Regras desta versao: a noite comeca as 18:00 e a meia-noite
 * encerra a partida. Colete todos os diamantes da floresta e
 * chegue a cabana (canto superior direito) antes das 00:00.
 * Arvores verdes bloqueiam o caminho; arvores vermelhas sao
 * mortais ao toque; a coruja patrulha e tambem mata. 3 vidas;
 * cada noite seguinte tem mais diamantes, mais arvores mortais
 * e o relogio anda mais depressa.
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

#define HUD_H   16
#define COLS    16              /* grade 16x21 de celulas 8x8 */
#define ROWS    21
#define CELL_EMPTY 0
#define CELL_TREE  1
#define CELL_DEAD  2            /* arvore mortal (vermelha) */
#define CELL_GEM   3
#define CELL_CABIN 4
#define MAX_GEMS 20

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
    {'B', {6,5,6,5,6}}, {'J', {7,1,1,5,2}}, {'K', {5,5,6,5,5}},
    {'W', {5,5,7,7,5}}, {'X', {5,5,2,5,5}}, {'Z', {7,1,2,4,7}},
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

static const unsigned char spr_hero1[] = { 0x0F,0x05,0xF0,0x50,0x3F,0x15,0xFC,0x54,0x3F,0x1F,0xFC,0xF4,0x0F,0x05,0xF0,0x50,0x3F,0x3F,0xFC,0xFC,0xFF,0xDF,0xFF,0xF7,0x3F,0x3F,0xFC,0xFC,0x0C,0x04,0x30,0x10,0x3C,0x14,0x3C,0x14,0xF0,0x50,0x0F,0x05 }; /* 8x10 wb=2 */
static const unsigned char spr_hero2[] = { 0x0F,0x05,0xF0,0x50,0x3F,0x15,0xFC,0x54,0x3F,0x1F,0xFC,0xF4,0x0F,0x05,0xF0,0x50,0x3F,0x3F,0xFC,0xFC,0xFF,0xDF,0xFF,0xF7,0x3F,0x3F,0xFC,0xFC,0x0C,0x04,0x30,0x10,0x0F,0x05,0xF0,0x50,0x3C,0x14,0x3C,0x14 }; /* 8x10 wb=2 */
static const unsigned char spr_owl1[] = { 0xF0,0xF0,0x0F,0x0F,0xFF,0xD5,0xFF,0x57,0xFF,0x59,0xFF,0x65,0xFF,0x55,0xFF,0x55,0x3F,0x15,0xFC,0x54,0x0C,0x04,0x30,0x10 }; /* 8x6 wb=2 */
static const unsigned char spr_owl2[] = { 0x00,0x00,0x00,0x00,0xFF,0xD5,0xFF,0x57,0xFF,0x59,0xFF,0x65,0xFF,0x55,0xFF,0x55,0x3F,0x15,0xFC,0x54,0x0C,0x04,0x30,0x10 }; /* 8x6 wb=2 */
static const unsigned char spr_gem[] = { 0x03,0x01,0xC0,0x40,0x0F,0x05,0xF0,0x50,0x3F,0x16,0xFC,0x54,0xFF,0x55,0xFF,0x55,0x3F,0x15,0xFC,0x54,0x0F,0x05,0xF0,0x50,0x03,0x01,0xC0,0x40,0x00,0x00,0x00,0x00 }; /* 8x8 wb=2 */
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
 * Canal A: efeitos. Ruido no canal C: respingo/queda.
 * Mixer 0x5C: IOA saida (bit6=1), IOB entrada (bit7=0), tom A
 * ligado, tons B/C desligados, ruido so no C. A varredura da
 * matriz reescreve este mesmo valor no reg7. */
#define AY_MIXER 0x5C

static int sfx_frames;
static int sfx_kind; /*1 pulo 2 tesouro 3 tombo 4 morte 5 tronco 6 respingo 7 vitoria*/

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
    sfx_frames = (kind == 1) ? 10 : (kind == 2) ? 36 :
                 (kind == 3) ? 16 : (kind == 4) ? 40 :
                 (kind == 5) ? 8 : (kind == 6) ? 22 : 60;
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
        ay_tone(0, 60 + sfx_frames * 18, 10);          /* pulo */
    } else if (sfx_kind == 2) {
        ay_tone(0, 191 - ((36 - sfx_frames) / 9) * 32, 11);
    } else if (sfx_kind == 3) {
        ay_tone(0, 300 - sfx_frames * 8, 11);          /* tombo */
    } else if (sfx_kind == 4) {
        ay_tone(0, 100 + (40 - sfx_frames) * 14, 12);  /* morte */
    } else if (sfx_kind == 5) {
        ay_tone(0, 700, 12);                           /* tronco */
    } else if (sfx_kind == 6) {
        ay_noise(8, 12);                               /* respingo */
        ay_tone(0, 400, 6);
    } else {
        ay_tone(0, 255 - ((60 - sfx_frames) / 12) * 40, 11);
    }
}


/* ---------------- estado exposto (smoke test le pelo .map) ------- */
int hero_x, hero_y;
unsigned int score;
int lives;
int level_no;
int diamonds_found;
int diamonds_total;
int time_min;                   /* minutos do dia: 1080=18:00 */
int game_state;                 /* 0 titulo 1 jogando 2 fim */
int deaths_count;
int owl_x, owl_y;

static unsigned int hi_score;
static int facing, run_anim, frame_no, invuln;
static unsigned char grid[COLS * ROWS];
static int gem_x[MAX_GEMS], gem_y[MAX_GEMS], gem_on[MAX_GEMS];
static int owl_dir, owl_on;
static int hud_score, hud_lives, hud_min, hud_gems, hud_moon;
static unsigned int rng_state;

static unsigned int rnd(void)
{
    rng_state = rng_state * 25173U + 13849U;
    return (rng_state >> 8) & 0xFF;
}

/* save-under: heroi (slot 0, 10 linhas) e coruja (slot 1, 6) */
#define NSAVE 2
static unsigned char buf_hero[44], buf_owl[28];
static unsigned char *save_buf[NSAVE] = { buf_hero, buf_owl };
static unsigned char save_bx[NSAVE], save_y[NSAVE], save_h[NSAVE],
                     save_on[NSAVE];

static void save_under(int slot, int x, int y, int h)
{
    int bx = x >> 2, r;
    unsigned char *dst = save_buf[slot];
    const unsigned char *src;
    if (bx < 0) bx = 0;
    if (bx > 28) bx = 28;
    save_bx[slot] = bx; save_y[slot] = y;
    save_h[slot] = h; save_on[slot] = 1;
    src = (const unsigned char *)(0x8000 + y * 32 + bx);
    for (r = 0; r < h; r++, src += 32, dst += 4)
        memcpy(dst, src, 4);
}

static void restore_under(int slot)
{
    int r;
    unsigned char *dst;
    const unsigned char *src = save_buf[slot];
    if (!save_on[slot]) return;
    save_on[slot] = 0;
    dst = (unsigned char *)(0x8000 + save_y[slot] * 32 + save_bx[slot]);
    for (r = 0; r < save_h[slot]; r++, dst += 32, src += 4)
        memcpy(dst, src, 4);
}

static void mirror_score(void)
{
    unsigned int v = score / 100;
    if (v > 255) v = 255;
    *(volatile unsigned char *)0x0123 = (unsigned char)v;  /* MC_SCOREA */
    *(volatile unsigned char *)0x0124 =
        (unsigned char)diamonds_found;                     /* MC_SCOREB */
}

/* ---------------- floresta da noite ----------------
 * Corredores livres a cada 4 colunas/linhas garantem caminho;
 * entre eles, arvores por sorteio deterministico da noite.
 * Parte das arvores junto aos corredores vira arvore mortal. */
static int cell_at(int cx, int cy)
{
    if (cx < 0 || cy < 0 || cx >= COLS || cy >= ROWS) return CELL_TREE;
    return grid[cy * COLS + cx];
}

static void setup_level(void)
{
    int x, y, i, placed, tries, dead_want, dead_done;
    rng_state = 0x2A41U + (unsigned int)level_no * 977U;
    for (y = 0; y < ROWS; y++)
        for (x = 0; x < COLS; x++) {
            unsigned char c = CELL_EMPTY;
            if (x == 0 || y == 0 || x == COLS - 1 || y == ROWS - 1)
                c = CELL_TREE;
            else if ((x % 4) != 1 && (y % 4) != 1 && rnd() < 150)
                c = CELL_TREE;
            grid[y * COLS + x] = c;
        }
    /* cabana no canto superior direito (2x2), largada embaixo a
     * esquerda; arredores livres */
    grid[1 * COLS + 13] = CELL_CABIN; grid[1 * COLS + 14] = CELL_CABIN;
    grid[2 * COLS + 13] = CELL_CABIN; grid[2 * COLS + 14] = CELL_CABIN;
    grid[3 * COLS + 13] = CELL_EMPTY; grid[3 * COLS + 14] = CELL_EMPTY;
    grid[19 * COLS + 1] = CELL_EMPTY; grid[19 * COLS + 2] = CELL_EMPTY;
    grid[18 * COLS + 1] = CELL_EMPTY;
    /* arvores mortais: sorteadas entre as arvores internas */
    dead_want = 3 + level_no * 2;
    if (dead_want > 14) dead_want = 14;
    dead_done = 0; tries = 0;
    while (dead_done < dead_want && tries < 600) {
        tries++;
        x = 1 + (rnd() % 14); y = 1 + (rnd() % 19);
        if (grid[y * COLS + x] == CELL_TREE) {
            grid[y * COLS + x] = CELL_DEAD;
            dead_done++;
        }
    }
    /* diamantes em celulas livres, longe da largada */
    diamonds_total = 6 + level_no * 2;
    if (diamonds_total > MAX_GEMS) diamonds_total = MAX_GEMS;
    diamonds_found = 0;
    placed = 0; tries = 0;
    while (placed < diamonds_total && tries < 900) {
        tries++;
        x = 1 + (rnd() % 14); y = 1 + (rnd() % 19);
        if (grid[y * COLS + x] != CELL_EMPTY) continue;
        if (x <= 2 && y >= 18) continue;
        grid[y * COLS + x] = CELL_GEM;
        gem_x[placed] = x; gem_y[placed] = y; gem_on[placed] = 1;
        placed++;
    }
    diamonds_total = placed;
    hero_x = 9; hero_y = HUD_H + 19 * 8 - 1;
    facing = 1; invuln = 90;
    owl_on = 1; owl_x = 60; owl_y = HUD_H + 9 * 8 + 1; owl_dir = 1;
    time_min = 18 * 60;
    (void)i;
}

/* ---------------- desenho da cena (uma vez por noite) ------------ */
static void draw_tree(int px, int py, int dead)
{
    unsigned char canopy = dead ? COL_RED : COL_GREEN;
    rect_fast(px + 2, py, 4, 2, canopy);
    rect_fast(px, py + 2, 8, 5, canopy);
    rect_fast(px + 3, py + 7, 2, 1, dead ? COL_YELLOW : COL_RED);
    if (dead) {                 /* olhos na arvore mortal */
        plot(px + 2, py + 3, COL_YELLOW);
        plot(px + 5, py + 3, COL_YELLOW);
    } else {
        plot(px + 2, py + 2, COL_YELLOW);
        plot(px + 5, py + 4, COL_BLUE);
    }
}

static void draw_cabin(void)
{
    int px = 13 * 8, py = HUD_H + 8;
    rect_fast(px, py + 6, 16, 10, COL_RED);          /* paredes */
    rect_fast(px - 1, py + 4, 18, 3, COL_YELLOW);    /* telhado */
    rect_fast(px + 2, py + 1, 12, 3, COL_YELLOW);
    rect_fast(px + 6, py + 9, 4, 7, COL_BLUE);       /* porta */
    rect_fast(px + 1, py + 8, 3, 3, COL_YELLOW);     /* janela acesa */
    rect_fast(px + 12, py + 8, 3, 3, COL_YELLOW);
}

static void draw_scene(void)
{
    int x, y;
    memset((void *)0x8000, 0xAA, 6144);              /* noite azul */
    /* estrelas deterministicas no chao da floresta */
    rng_state = 0x77U + (unsigned int)level_no * 31U;
    for (x = 0; x < 50; x++)
        plot(rnd() & 127, HUD_H + (rnd() % 168), COL_YELLOW);
    for (y = 0; y < ROWS; y++)
        for (x = 0; x < COLS; x++) {
            int c = grid[y * COLS + x];
            if (c == CELL_TREE) draw_tree(x * 8, HUD_H + y * 8, 0);
            else if (c == CELL_DEAD) draw_tree(x * 8, HUD_H + y * 8, 1);
            else if (c == CELL_GEM)
                blit_sprite(x * 8, HUD_H + y * 8, 2, 8, spr_gem, 0);
        }
    draw_cabin();
    hud_score = -1; hud_lives = -1; hud_min = -1;
    hud_gems = -1; hud_moon = -1;
}

static void draw_hud(void)
{
    int moon_x;
    if (hud_score != (int)score || hud_lives != lives ||
        hud_gems != diamonds_found) {
        rect_fast(0, 0, 128, 8, COL_BLUE);
        draw_num(2, 1, score, 5, COL_YELLOW);
        draw_text(26, 1, "NOITE", COL_GREEN, 1);
        draw_num(48, 1, (unsigned int)level_no, 1, COL_YELLOW);
        blit_sprite(56, 0, 2, 8, spr_gem, 0);
        draw_num(66, 1, (unsigned int)diamonds_found, 2, COL_YELLOW);
        draw_text(76, 1, "DE", COL_GREEN, 1);
        draw_num(86, 1, (unsigned int)diamonds_total, 2, COL_YELLOW);
        draw_text(98, 1, "VIDAS", COL_GREEN, 1);
        draw_num(120, 1, (unsigned int)lives, 1, COL_RED);
        hud_score = (int)score; hud_lives = lives;
        hud_gems = diamonds_found;
    }
    if (hud_min != time_min) {
        int hh = time_min / 60, mm = time_min % 60;
        rect_fast(0, 8, 44, 8, COL_BLUE);
        draw_num(2, 9, (unsigned int)hh, 2, COL_YELLOW);
        draw_text(11, 9, ":", COL_YELLOW, 1);
        draw_num(15, 9, (unsigned int)mm, 2, COL_YELLOW);
        draw_text(26, 9, "MEIA NOITE 00", COL_RED, 1);
        hud_min = time_min;
    }
    moon_x = 100 + (time_min - 1080) * 24 / 360;
    if (moon_x != hud_moon) {
        rect_fast(98, 8, 30, 8, COL_BLUE);
        rect_fast(moon_x, 9, 5, 5, COL_YELLOW);      /* lua andando */
        plot(moon_x + 4, 9, COL_BLUE);
        hud_moon = moon_x;
    }
}

/* ---------------- entidades (incremental, save-under) ------------ */
static void erase_entities(void)
{
    restore_under(1);
    restore_under(0);
}

static void draw_entities(void)
{
    if (owl_on) {
        save_under(1, owl_x, owl_y, 6);
        blit_sprite(owl_x, owl_y, 2, 6,
                    (frame_no & 8) ? spr_owl2 : spr_owl1,
                    owl_dir < 0);
    }
    if (invuln > 0 && (frame_no & 4)) {
        save_on[0] = 0;         /* pisca: nao desenha o heroi */
        return;
    }
    save_under(0, hero_x, hero_y, 10);
    blit_sprite(hero_x, hero_y, 2, 10,
                (run_anim & 4) ? spr_hero2 : spr_hero1, facing < 0);
}

/* caixa do heroi (6x9) encosta em celula solida/mortal? */
static int hero_hits(int nx, int ny, int want_dead)
{
    /* colisao pelos pes (vista de cima): uma linha de celulas */
    int cx0 = (nx + 1) >> 3, cx1 = (nx + 6) >> 3;
    int cy = (ny + 8 - HUD_H) >> 3;
    int cx;
    {
        for (cx = cx0; cx <= cx1; cx++) {
            int c = cell_at(cx, cy);
            if (want_dead) {
                if (c == CELL_DEAD) return 1;
            } else if (c == CELL_TREE ||
                       (c == CELL_DEAD && invuln > 0)) {
                /* arvore mortal nao bloqueia: encostar mata
                 * (so vira parede durante a invulnerabilidade) */
                return 1;
            }
        }
    }
    return 0;
}

static int boxes_overlap(int x1, int y1, int w1, int h1,
                         int x2, int y2, int w2, int h2)
{
    return x1 < x2 + w2 && x2 < x1 + w1 &&
           y1 < y2 + h2 && y2 < y1 + h1;
}

static void add_score(int points)
{
    score += (unsigned int)points;
    mirror_score();
}

/* devolve: 0 segue, 1 morreu, 2 noite completa, 3 meia-noite */
static int update_play(int input, int dt_frames)
{
    int i, step;
    for (step = 0; step < dt_frames; step++) {
        int nx = hero_x, ny = hero_y;
        if (input & MOVE_LEFT)  { nx--; facing = -1; }
        if (input & MOVE_RIGHT) { nx++; facing = 1; }
        if (nx != hero_x && !hero_hits(nx, hero_y, 0)) {
            hero_x = nx; run_anim++;
        }
        if (input & MOVE_UP)   ny--;
        if (input & MOVE_DOWN) ny++;
        if (ny != hero_y && !hero_hits(hero_x, ny, 0)) {
            hero_y = ny; run_anim++;
        }
        if (hero_x < 8) hero_x = 8;
        if (hero_x > 112) hero_x = 112;
        if (hero_y < HUD_H + 8) hero_y = HUD_H + 8;
        if (hero_y > HUD_H + 20 * 8 - 2) hero_y = HUD_H + 20 * 8 - 2;
    }
    /* coruja patrulha na horizontal, vira nas arvores/bordas */
    if (owl_on && (frame_no & 1) == 0) {
        int nx = owl_x + owl_dir;
        int cx = (nx + 4) >> 3, cy = (owl_y + 3 - HUD_H) >> 3;
        int c = cell_at(cx, cy);
        if (nx < 10 || nx > 110 || c == CELL_TREE || c == CELL_DEAD)
            owl_dir = -owl_dir;
        else
            owl_x = nx;
    }
    if (invuln > 0) invuln--;
    /* diamantes */
    for (i = 0; i < diamonds_total; i++) {
        if (!gem_on[i]) continue;
        if (boxes_overlap(hero_x, hero_y, 8, 10,
                          gem_x[i] * 8, HUD_H + gem_y[i] * 8, 8, 8)) {
            gem_on[i] = 0;
            grid[gem_y[i] * COLS + gem_x[i]] = CELL_EMPTY;
            diamonds_found++;
            add_score(100);
            sfx_start(2);
            erase_entities();
            rect_fast(gem_x[i] * 8, HUD_H + gem_y[i] * 8, 8, 8,
                      COL_BLUE);
            draw_entities();
        }
    }
    /* cabana: so abre com todos os diamantes */
    if (diamonds_found >= diamonds_total &&
        boxes_overlap(hero_x, hero_y, 8, 10, 13 * 8, HUD_H + 8, 16, 16))
        return 2;
    /* morte: arvore mortal encostada ou coruja */
    if (invuln <= 0) {
        if (hero_hits(hero_x, hero_y, 1)) return 1;
        if (owl_on && boxes_overlap(hero_x + 1, hero_y + 1, 6, 8,
                                    owl_x, owl_y, 8, 6))
            return 1;
    }
    return 0;
}

static void death_pause(void)
{
    int i;
    sfx_start(4);
    for (i = 0; i < 45; i++) {
        erase_entities();
        if (i & 4) draw_entities();
        else { save_on[0] = 0; save_on[1] = 0; }
        sfx_tick(1);
        frame_wait(); frame_no++;
    }
    erase_entities();
}

/* devolve 1 se venceu a noite, 0 se a partida acabou */
static int play_level(void)
{
    unsigned int last_tick = ticks;
    int sec_acc = 0;
    setup_level();
    draw_scene();
    draw_hud();
    draw_entities();
    mirror_score();
    for (;;) {
        int input = read_input();
        unsigned int now = ticks;
        int dt = (int)(now - last_tick) / 12;   /* quadros de 30fps */
        int result;
        last_tick = now;
        if (dt < 1) dt = 1;
        if (dt > 3) dt = 3;
        erase_entities();
        result = update_play(input, dt);
        draw_entities();
        draw_hud();
        sfx_tick(dt);
        /* relogio: 2 min de jogo por segundo real na noite 1,
         * mais depressa nas seguintes; 18:00 -> 00:00 */
        sec_acc += dt;
        if (sec_acc >= 30) {
            sec_acc -= 30;
            time_min += 1 + level_no;
            if (time_min >= 24 * 60) {
                time_min = 24 * 60;
                draw_hud();
                sfx_start(4);
                return 0;               /* meia-noite: acabou */
            }
        }
        if (result == 2) {
            int bonus = (24 * 60 - time_min) * 2;
            add_score(bonus);
            sfx_start(7);
            return 1;
        }
        if (result == 1) {
            deaths_count++;
            lives--;
            death_pause();
            if (lives <= 0) return 0;
            hero_x = 9; hero_y = HUD_H + 19 * 8 - 1;
            invuln = 120;
            draw_entities();
        }
        frame_wait();
        frame_no++;
    }
}

/* ---------------- titulo e fim de jogo -------------------------- */
static void draw_title(void)
{
    level_no = 1;
    score = 0; lives = 3;
    setup_level();
    draw_scene();
    rect_fast(14, 30, 100, 26, COL_BLUE);
    draw_text_c(36, "IN THE", COL_RED, 2);
    draw_text_c(34, "IN THE", COL_YELLOW, 2);
    rect_fast(8, 58, 112, 26, COL_BLUE);
    draw_text_c(64, "WOODS", COL_RED, 3);
    draw_text_c(62, "WOODS", COL_YELLOW, 3);
    hero_x = 56; hero_y = HUD_H + 12 * 8; facing = 1; invuln = 0;
    draw_entities();
    rect_fast(4, 132, 120, 44, COL_BLUE);
    draw_text_c(136, "PEGUE OS DIAMANTES", COL_YELLOW, 1);
    draw_text_c(144, "ANTES DA MEIA NOITE", COL_YELLOW, 1);
    draw_text_c(152, "ARVORES VERMELHAS MATAM", COL_RED, 1);
    draw_text_c(160, "DEPOIS CORRA A CABANA", COL_GREEN, 1);
    draw_text_c(168, "MARCELO COELHO SILVA", COL_GREEN, 1);
    if (hi_score > 0) {
        draw_text(30, 180, "RECORDE", COL_GREEN, 1);
        draw_num(62, 180, hi_score, 5, COL_YELLOW);
    }
}

static void title_screen(void)
{
    int input, prev = 0xFFFF;
    game_state = 0;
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
        if ((frame_no & 3) == 0) {      /* coruja voa no titulo */
            erase_entities();
            owl_x += owl_dir * 2;
            if (owl_x < 12 || owl_x > 108) owl_dir = -owl_dir;
            draw_entities();
        }
        if ((frame_no & 15) == 0) {
            rect_fast(8, 182, 112, 7, COL_BLUE);
            if ((frame_no >> 4) & 1)
                draw_text_c(183, "M TECLADO - FOGO JOYSTICK",
                            COL_YELLOW, 1);
        }
    }
}

static void game_over_screen(void)
{
    int input, prev = 0xFFFF;
    game_state = 2;
    rect_fast(14, 52, 100, 84, COL_GREEN);
    rect_fast(16, 54, 96, 80, COL_BLUE);
    if (time_min >= 24 * 60) {
        draw_text_c(62, "MEIA NOITE!", COL_RED, 2);
        draw_text_c(60, "MEIA NOITE!", COL_YELLOW, 2);
    } else {
        draw_text_c(64, "FIM DE JOGO", COL_RED, 2);
        draw_text_c(62, "FIM DE JOGO", COL_YELLOW, 2);
    }
    draw_text(30, 86, "PONTOS", COL_GREEN, 1);
    draw_num(58, 86, score, 5, COL_YELLOW);
    draw_text(30, 96, "NOITES", COL_GREEN, 1);
    draw_num(58, 96, (unsigned int)(level_no - 1), 2, COL_YELLOW);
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

static void night_done_screen(void)
{
    int i;
    rect_fast(14, 70, 100, 44, COL_GREEN);
    rect_fast(16, 72, 96, 40, COL_BLUE);
    draw_text_c(80, "NOITE COMPLETA!", COL_YELLOW, 1);
    draw_text(34, 92, "PONTOS", COL_GREEN, 1);
    draw_num(62, 92, score, 5, COL_YELLOW);
    for (i = 0; i < 90; i++) {
        sfx_tick(1);
        frame_wait(); frame_no++;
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
        score = 0; lives = 3; level_no = 1; deaths_count = 0;
        game_state = 1;
        for (;;) {
            won = play_level();
            if (!won)
                break;
            level_no++;
            night_done_screen();
        }
        if (score > hi_score)
            hi_score = score;
        mirror_score();
        game_over_screen();
    }
    return 0;
}
