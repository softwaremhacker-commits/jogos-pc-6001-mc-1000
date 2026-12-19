/*
 * SPACE SATAN 1 MC-1000 - conversao homebrew para o CCE MC-1000
 * --------------------------------------------------------------
 * Recriacao ORIGINAL, escrita do zero em C (z88dk, alvo +mc1000),
 * inspirada no classico espacial Space Satan 1 (PC-6000 Note
 * No.1, ASCII, 1983, Mode 1): a nave defende a superficie contra
 * ondas de demonios espaciais que descem em formacao, atiram
 * bolas de fogo e mergulham sobre a nave; a cada 4 ondas surge
 * o chefe, um demonio gigante que cospe fogo em leque e invoca
 * diabretes. A nave tem tiro rapido e bomba de area limitada.
 * Nenhuma ROM foi baixada e nenhum codigo, desenho ou som do
 * original foi copiado: sprites, chefe, sons e regras de
 * pontuacao sao originais, feitos para o hardware do MC-1000.
 * Sequencia 11 do conjunto "Jogos PC 6001 - MC 1000".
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
 *    certo para o espaco infernal: azul e o ceu profundo,
 *    vermelho sao os demonios e o solo do planeta, amarelo sao
 *    a nave, os tiros e os olhos, verde sao o casco e detalhes.
 *    O CSS=1 (buff/ciano/magenta/laranja) daria ceu magenta e
 *    tiraria o vermelho, a cor dos demonios.
 *  - Desenho incremental: cena (ceu, estrelas, solo) desenhada
 *    uma vez por onda; dentro da onda so as entidades que se
 *    movem sao apagadas (save-under: bytes da VRAM sob o sprite
 *    guardados antes de desenhar e restaurados ao apagar, na
 *    ordem inversa do desenho) e redesenhadas.
 *  - AY-3-8910 direto, reg7 reescrito a cada varredura da matriz.
 *  - Joystick 1 em paralelo a linha Y1 (sobe=I, desce=Q,
 *    esquerda=Y, direita=1, fogo=9). Quem comeca escolhe o modo:
 *    fogo = joystick; M/espaco = teclado (O/P move, M/espaco
 *    atira, Q/I solta a bomba). Sem isso Q geraria sobe+desce.
 *  - IRQ propria de 368 Hz so contando ticks; movimento
 *    compensado por dt (passos por quadro).
 *
 * Controles: esquerda/direita move a nave; fogo atira; cima
 * (Q/I ou joystick para cima) lanca a bomba e, apertando de
 * novo, detona no ar.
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
#define GROUND_Y    184
#define SHIP_Y      170
#define SHIP_W      12
#define SHIP_H      8
#define DEM_W       12
#define DEM_H       8
#define COLS        5
#define ROWS        2
#define NDEM        10
#define NSHOT       3
#define NFIRE       3
#define BOSS_W      36
#define BOSS_H      18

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
struct glyph { char ch; unsigned int rows; };
/* linhas 3x5 empacotadas: 3 bits por linha */
static const struct glyph font[] = {
    {' ', 0x0000},
    {'0', 0x7B6F},
    {'1', 0x2C97},
    {'2', 0x73E7},
    {'3', 0x72CF},
    {'4', 0x5BC9},
    {'5', 0x79CF},
    {'6', 0x79EF},
    {'7', 0x7292},
    {'8', 0x7BEF},
    {'9', 0x7BCF},
    {'A', 0x2BED},
    {'C', 0x3923},
    {'D', 0x6B6E},
    {'E', 0x79A7},
    {'F', 0x79A4},
    {'G', 0x396B},
    {'H', 0x5BED},
    {'I', 0x7497},
    {'L', 0x4927},
    {'M', 0x5FED},
    {'N', 0x5FFD},
    {'O', 0x2B6A},
    {'P', 0x6BA4},
    {'Q', 0x2B73},
    {'R', 0x6BAD},
    {'S', 0x388E},
    {'T', 0x7492},
    {'V', 0x5B6A},
    {'-', 0x01C0},
    {'!', 0x2482},
    {'U', 0x5B6F},
    {'B', 0x6BAE},
    {'J', 0x726A},
    {0, 0x0000}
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
                if ((g->rows >> (12 - r * 3)) & (4 >> col)) {
                    if (scale == 1)
                        plot(x + col, y + r, c);
                    else
                        rect_fast(x + col * scale, y + r * scale,
                             scale, scale, c);
                }
        x += 4 * scale;
    }
}

static void draw_text_c(int y, const char *s, unsigned char c, int scale)
{
    int n = 0;
    while (s[n])
        n++;
    draw_text((128 - (n * 4 * scale - scale)) / 2, y, s, c, scale);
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


/* ---------------- sprites originais 12 px ---------------- */
static const unsigned char spr_ship[] = { 0x00,0x00,0x3C,0x14,0x00,0x00,0x00,0x00,0xFF,0x55,0x00,0x00,0x00,0x00,0xFF,0x41,0x00,0x00,0x03,0x01,0xFF,0x00,0xC0,0x40,0x0F,0x05,0xFF,0x00,0xF0,0x50,0x3F,0x34,0xFF,0x00,0xFC,0x1C,0xFF,0xF5,0xFF,0x14,0xFF,0x5F,0xCF,0xCD,0x00,0x00,0xF3,0x73 }; /* 12x8 wb=3 */
static const unsigned char spr_imp[] = { 0xC0,0xC0,0x00,0x00,0x03,0x03,0xF0,0xF0,0x00,0x00,0x0F,0x0F,0x3F,0x3F,0x00,0x00,0xFC,0xFC,0x0F,0x0F,0xFF,0xFF,0xF0,0xF0,0x3F,0x3D,0xFF,0xFF,0xFC,0x7C,0x3F,0x3F,0xFF,0xFF,0xFC,0xFC,0x0C,0x0C,0xFF,0x7D,0x30,0x30,0x03,0x03,0xFF,0xFF,0xC0,0xC0 }; /* 12x8 wb=3 */
static const unsigned char spr_bat[] = { 0xF0,0xF0,0x00,0x00,0x0F,0x0F,0xFC,0xFC,0xC3,0xC3,0x3F,0x3F,0x3F,0x3F,0xFF,0xFF,0xFC,0xFC,0x0F,0x0F,0xFF,0x7D,0xF0,0xF0,0x03,0x03,0xFF,0xFF,0xC0,0xC0,0x0F,0x0F,0xFF,0xD7,0xF0,0xF0,0x03,0x01,0x00,0x00,0xC0,0x40,0x0F,0x0F,0x3C,0x3C,0xF0,0xF0 }; /* 12x8 wb=3 */
static const unsigned char spr_brute[] = { 0xF0,0x50,0x00,0x00,0x0F,0x05,0xFC,0x54,0x00,0x00,0x3F,0x15,0x3F,0x17,0xFF,0xFF,0xFC,0xD4,0x0F,0x0F,0xFF,0x7D,0xF0,0xF0,0x3F,0x3F,0xFF,0xFF,0xFC,0xFC,0xFF,0xFF,0xFF,0xD7,0xFF,0xFF,0xF3,0xF3,0xFF,0xD7,0xCF,0xCF,0x3F,0x3F,0xFF,0xFF,0xFC,0xFC }; /* 12x8 wb=3 */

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
    input_fire_joy = (y1 & 0x20) ? 1 : 0; /* fogo ou 9 */
    if (input_fire_joy) input |= MOVE_FIRE;
    if (scan_line(0x7F) & 0x02) input |= MOVE_LEFT;    /* O */
    if (scan_line(0xFE) & 0x04) input |= MOVE_RIGHT;   /* P */
    input_fire_key = 0;
    if (scan_line(0xDF) & 0x02) {                      /* M */
        input |= MOVE_FIRE;
        input_fire_key = 1;
    }
    if (scan_line(0xEF) & 0x08) {                      /* espaco */
        input |= MOVE_FIRE;
        input_fire_key = 1;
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

static int frame_no;

static void wait_frame(void)
{
    frame_wait();
    frame_no++;
}

/* ---------------- som (AY-3-8910) ----------------
 * Canal A: efeitos. Ruido no canal C: explosoes.
 * Mixer 0x5C: IOA saida (bit6=1), IOB entrada (bit7=0), tom A
 * ligado, tons B/C desligados, ruido so no C. A varredura da
 * matriz reescreve este mesmo valor no reg7. */
static signed char sfx_frames;
static unsigned char sfx_total;
static unsigned char sfx_kind; /*1 tiro 2 explosao 3 demonio 4 morte nave
                       5 bomba 6 chefe atingido 7 onda limpa
                       8 vida extra*/
/* quadros, periodo inicial/4, passo/quadro, ruido
 * (periodo, volume), volume do tom */
static const unsigned char sfx_tab[8][6] = {
    {6, 22, 0, 0, 0, 9},       /* tiro: passo 60 (ver tick) */
    {26, 73, 8, 10, 13, 8},    /* explosao */
    {10, 30, 30, 6, 7, 11},    /* demonio */
    {44, 30, 16, 14, 10, 12},  /* morte da nave */
    {14, 175, 216, 0, 0, 10},  /* bomba (passo -40) */
    {8, 45, 0, 0, 0, 12},      /* chefe atingido */
    {48, 63, 253, 0, 0, 11},   /* onda limpa (passo -3) */
    {36, 47, 254, 0, 0, 11}    /* vida extra (passo -2) */
};

static void ay_write(unsigned char reg, unsigned char val)
{
    z80_outp(0x20, reg);
    z80_outp(0x60, val);
}

static void ay_tone(int period, int vol)
{
    ay_write(0, (unsigned char)(period & 0xFF));
    ay_write(1, (unsigned char)((period >> 8) & 0x0F));
    ay_write(8, (unsigned char)vol);
}

static void ay_noise(int period, int vol)
{
    ay_write(6, (unsigned char)(period & 0x1F));
    ay_write(10, (unsigned char)vol);
}

static void ay_init(void)
{
    ay_write(7, AY_MIXER);
    ay_tone(0, 0);
    ay_write(9, 0);
    ay_write(10, 0);
    ay_noise(16, 0);
    sfx_frames = 0;
}

static void sound_off(void)
{
    ay_tone(0, 0);
    ay_noise(16, 0);
    sfx_frames = 0;
}

static void sfx_start(int kind)
{
    sfx_kind = kind;
    sfx_total = sfx_tab[kind - 1][0];
    sfx_frames = sfx_total;
}

static void sfx_tick(int dt)
{
    const unsigned char *t;
    int elapsed;
    if (sfx_frames <= 0)
        return;
    sfx_frames -= dt;
    if (sfx_frames <= 0) {
        ay_tone(0, 0);
        ay_noise(16, 0);
        return;
    }
    t = sfx_tab[sfx_kind - 1];
    elapsed = sfx_total - sfx_frames;
    ay_tone((t[1] << 2) +
            elapsed * (sfx_kind == 1 ? 60 : (signed char)t[2]),
            t[5]);
    if (t[4] > 0)
        ay_noise(t[3], t[4]);
}

/* ---------------- estado exposto (smoke test le pelo .map) ------- */
int ship_x;
unsigned int score;
int lives;
int wave;
int bombs;
int demons_alive;
int boss_active;
int boss_hp;
int boss_x, boss_y;
int form_x, form_y;
int shots_fired;
int bombs_used;
int kills;
int game_state;                 /* 0 titulo 1 jogando 2 fim */

static unsigned int hi_score;
static int step_no;
static unsigned char invuln;
static unsigned char ship_hidden;
static unsigned char fire_cool;
static signed char form_dir;
static unsigned char form_timer;
static unsigned char wave_total;
static unsigned char enemy_fire_timer;
static unsigned char dive_timer;
static signed char boss_dir;
static unsigned char boss_fire_timer;
static unsigned char boss_summon_timer;
static unsigned char boss_flash;
static unsigned char boss_drawn;
static unsigned char boss_dx;
static unsigned char boss_dy;
static unsigned char boss_dwing;
static unsigned char boss_dflash;
static int next_extra;
static unsigned int rng_state;

static unsigned char dem_alive[NDEM];
static unsigned char dem_hp[NDEM];
static unsigned char dem_type[NDEM]; /* 0 diabrete 1 morcego 2 brutamontes */
static unsigned char dem_diving[NDEM];
static unsigned char dem_summoned[NDEM];
static unsigned char dem_x[NDEM];
static unsigned char dem_y[NDEM];
static signed char dem_vx[NDEM];
static signed char dem_vy[NDEM];
static unsigned char dem_drawn[NDEM];
static unsigned char dem_dx[NDEM];
static unsigned char dem_dy[NDEM];

static unsigned char shot_on[NSHOT];
static unsigned char shot_x[NSHOT];
static unsigned char shot_y[NSHOT];
static unsigned char efire_on[NFIRE];
static unsigned char efire_x[NFIRE];
static unsigned char efire_y[NFIRE];
static signed char efire_vx[NFIRE];
static unsigned char efire_vy[NFIRE];
static unsigned char bomb_on;
static int bomb_x, bomb_y;
static unsigned char expl_on;
static int expl_cx, expl_cy, expl_r, expl_t;

static int rand_next(void)
{
    rng_state = rng_state * 25173U + 13849U;
    return (int)((rng_state >> 8) & 0x7FFF);
}

static int boxes_overlap(int x1, int y1, int w1, int h1,
                         int x2, int y2, int w2, int h2)
{
    return x1 < x2 + w2 && x2 < x1 + w1 &&
           y1 < y2 + h2 && y2 < y1 + h1;
}

static unsigned char cap100(unsigned int v)
{
    v /= 100;
    return (unsigned char)(v > 255 ? 255 : v);
}

static void mirror_score(void)
{
    *(volatile unsigned char *)0x0123 = cap100(score);
    *(volatile unsigned char *)0x0124 = cap100(hi_score);
}

static void add_score(int points)
{
    score += (unsigned int)points;
    if (score > 60000U)
        score = 60000U;
    if ((int)score >= next_extra) {
        next_extra += 5000;
        if (lives < 6)
            lives++;
        sfx_start(8);
    }
    mirror_score();
}

/* save-under: bytes da VRAM sob cada entidade, restaurados ao
 * apagar na ordem inversa do desenho (desenho incremental) */
#define SLOT_DEM  0
#define SLOT_BOSS 10
#define SLOT_SHIP 11
#define SLOT_SHOT 12
#define SLOT_FIRE 15
#define SLOT_BOMB 18
#define SLOT_EXPL 19
#define NSAVE 20
static unsigned char buf_ship[36], buf_boss[180], buf_dem[320],
                     buf_shot[36], buf_fire[36], buf_bomb[16],
                     buf_expl[60];
static unsigned char *save_buf[NSAVE] = {
    buf_dem + 0,
    buf_dem + 32,
    buf_dem + 64,
    buf_dem + 96,
    buf_dem + 128,
    buf_dem + 160,
    buf_dem + 192,
    buf_dem + 224,
    buf_dem + 256,
    buf_dem + 288,
    buf_boss, buf_ship,
    buf_shot, buf_shot + 12, buf_shot + 24,
    buf_fire, buf_fire + 12, buf_fire + 24,
    buf_bomb, buf_expl
};
static unsigned char save_bx[NSAVE], save_y[NSAVE], save_h[NSAVE],
                     save_wb[NSAVE]; /* save_h 0 = slot desligado */

static void copy_bytes(unsigned char *dst, const unsigned char *src,
                       int n);
#asm
_copy_bytes:
    push ix
    ld ix,0
    add ix,sp
    ld c,(ix+4)         ; n
    ld b,(ix+5)
    ld l,(ix+6)         ; src
    ld h,(ix+7)
    ld e,(ix+8)         ; dst
    ld d,(ix+9)
    ldir
    pop ix
    ret
#endasm

static void save_under(int slot, int x, int y, int wb, int h)
{
    int bx = x >> 2;
    unsigned char *dst = save_buf[slot];
    const unsigned char *src;
    if (bx < 0) bx = 0;
    if (bx > 32 - wb) bx = 32 - wb;
    if (y < 0) y = 0;
    if (y > 192 - h) y = 192 - h;
    save_bx[slot] = (unsigned char)bx;
    save_y[slot] = (unsigned char)y;
    save_h[slot] = (unsigned char)h;
    save_wb[slot] = (unsigned char)wb;
    src = (const unsigned char *)(0x8000 + y * 32 + bx);
    while (h--) {
        copy_bytes(dst, src, wb);
        src += 32;
        dst += wb;
    }
}

static void restore_under(int slot)
{
    int h = save_h[slot];
    int wb = save_wb[slot];
    unsigned char *dst;
    const unsigned char *src = save_buf[slot];
    if (!h)
        return;
    save_h[slot] = 0;
    dst = (unsigned char *)(0x8000 + save_y[slot] * 32 +
                            save_bx[slot]);
    while (h--) {
        copy_bytes(dst, src, wb);
        dst += 32;
        src += wb;
    }
}

/* ---------------- cena e HUD ---------------- */
static void draw_stars(void)
{
    int i, x = 11, r = 7, cyc = 0;
    for (i = 0; i < 72; i++) {
        plot(x, HUD_H + 2 + r, cyc == 0 ? COL_YELLOW : COL_GREEN);
        if (cyc == 0 && (i & 8))
            plot(x + 1, HUD_H + 2 + r, COL_YELLOW);
        if (++cyc == 3) cyc = 0;
        x += 37;
        if (x >= 128) x -= 128;
        r += 53;
        if (r >= GROUND_Y - HUD_H - 4) r -= GROUND_Y - HUD_H - 4;
    }
}

static void draw_ground(void)
{
    int i;
    rect_fast(0, GROUND_Y, 128, 192 - GROUND_Y, COL_RED);
    rect_fast(0, GROUND_Y, 128, 1, COL_GREEN);
    for (i = 6; i < 120; i += 29)
        rect_fast(i, GROUND_Y + 3 + (i & 1), 5, 1, COL_YELLOW);
}

static int hud_score, hud_boss_hp;
static signed char hud_wave, hud_lives, hud_bombs, hud_boss_shown;

static void hud_num(int x, int y, unsigned int v, int digits)
{
    rect_fast(x, y, digits * 4, 5, COL_BLUE);
    draw_num(x, y, v, digits, COL_YELLOW);
}

static void draw_hud(int force)
{
    int i;
    if (force) {
        rect_fast(0, 0, 128, HUD_H, COL_BLUE);
        rect_fast(0, HUD_H - 1, 128, 1, COL_GREEN);
        {
            static const unsigned char lab_xy[4][2] = {
                {2, 1}, {54, 1}, {84, 1}, {2, 8}
            };
            static const char *lab[4] = {
                "PONTOS", "ONDA", "VIDAS", "BOMBAS"
            };
            for (i = 0; i < 4; i++)
                draw_text(lab_xy[i][0], lab_xy[i][1], lab[i],
                          COL_GREEN, 1);
        }
        hud_score = hud_wave = hud_lives = hud_bombs = -1;
        hud_boss_hp = -1;
        hud_boss_shown = 0;
    }
    if ((int)score != hud_score) {
        hud_score = (int)score;
        hud_num(28, 1, score, 5);
        mirror_score();
    }
    if (wave != hud_wave) {
        hud_wave = wave;
        hud_num(72, 1, (unsigned int)wave, 2);
    }
    if (lives != hud_lives) {
        hud_lives = lives;
        rect_fast(106, 1, 22, 5, COL_BLUE);
        for (i = 0; i < lives && i < 3; i++) {
            rect_fast(107 + i * 7, 2, 4, 2, COL_YELLOW);
            rect_fast(107 + i * 7, 4, 4, 2, COL_GREEN);
        }
        if (lives > 3)
            draw_num(120, 1, (unsigned int)lives, 1, COL_YELLOW);
    }
    if (bombs != hud_bombs) {
        hud_bombs = bombs;
        rect_fast(28, 8, 30, 5, COL_BLUE);
        for (i = 0; i < bombs && i < 5; i++) {
            rect_fast(29 + i * 6, 9, 3, 3, COL_YELLOW);
            plot(30 + i * 6, 8, COL_RED);
        }
    }
    if (boss_active) {
        if (!hud_boss_shown || boss_hp != hud_boss_hp) {
            int w;
            hud_boss_shown = 1;
            hud_boss_hp = boss_hp;
            rect_fast(62, 8, 66, 5, COL_BLUE);
            draw_text(62, 8, "CHEFE", COL_RED, 1);
            rect_fast(84, 8, 42, 5, COL_GREEN);
            w = boss_hp * 2;
            if (w < 0) w = 0;
            if (w > 40) w = 40;
            rect_fast(85, 9, w, 3, COL_RED);
        }
    } else if (hud_boss_shown || force) {
        hud_boss_shown = 0;
        hud_boss_hp = -1;
        rect_fast(62, 8, 66, 5, COL_BLUE);
        draw_text(62, 8, "RECORDE", COL_GREEN, 1);
        draw_num(94, 8, hi_score, 5, COL_YELLOW);
    }
}

static void draw_bg(int top)
{
    memset(save_h, 0, sizeof(save_h));
    memset(dem_drawn, 0, sizeof(dem_drawn));
    boss_drawn = 0;
    rect_fast(0, top, 128, GROUND_Y - top, COL_BLUE);
    draw_stars();
    draw_ground();
}

/* cena inteira: so na troca de onda/transicao */
static void draw_scene(void)
{
    draw_bg(HUD_H);
    draw_hud(1);
}

/* ---------------- chefe (desenho procedural original) ------------ */
/* retangulos do chefe: dx,dy,w,h,cor (4=corpo, 5=asa) */
static const unsigned char boss_rects[][5] = {
    {0,7,8,3,5}, {1,10,7,3,5}, {2,13,6,3,5}, {28,7,8,3,5},
    {28,10,7,3,5}, {28,13,6,3,5},
    {6,4,3,3,1}, {5,2,3,3,1}, {4,0,3,3,1},
    {27,4,3,3,1}, {28,2,3,3,1}, {29,0,3,3,1},
    {9,3,18,4,4}, {7,7,22,10,4}, {9,13,18,4,4},
    {4,9,4,3,4}, {28,9,4,3,4}, {17,5,2,2,0},
    {10,8,6,1,0}, {20,8,6,1,0},
    {11,9,4,3,1}, {21,9,4,3,1}, {12,10,2,2,2}, {22,10,2,2,2},
    {17,12,2,3,1},
    {12,15,12,3,2}, {13,15,2,3,1}, {21,15,2,3,1},
    {16,16,2,2,1}, {18,16,2,2,1}
};

static void draw_boss_at(int x, int y, int flash, int wing)
{
    unsigned char body = flash ? COL_YELLOW : COL_RED;
    unsigned int i;
    for (i = 0; i < sizeof(boss_rects) / 5; i++) {
        const unsigned char *r = boss_rects[i];
        unsigned char c = r[4] == 4 ? body :
                          r[4] == 5 ? COL_GREEN : r[4];
        rect_fast(x + r[0], y + r[1] + (r[4] == 5 ? wing : 0),
                  r[2], r[3], c);
    }
}

/* ---------------- entidades: apagar / desenhar ------------------- */
static const unsigned char *dem_sprites[3] = {
    spr_imp, spr_bat, spr_brute
};

/* desenho na ordem dos slots; apagar na ordem inversa.
 * Demonio parado nao e apagado nem redesenhado: so quando muda
 * de posicao ou morre. Os projeteis/nave por cima restauram o
 * fundo com o
 * demonio via save-under deles. */
static void erase_entities(void)
{
    int i;
    restore_under(SLOT_EXPL);
    restore_under(SLOT_BOMB);
    for (i = NFIRE - 1; i >= 0; i--)
        restore_under(SLOT_FIRE + i);
    for (i = NSHOT - 1; i >= 0; i--)
        restore_under(SLOT_SHOT + i);
    restore_under(SLOT_SHIP);
    if (boss_drawn &&
        (!boss_active || boss_x != boss_dx || boss_y != boss_dy ||
         (((step_no >> 3) & 1) ? 2 : 0) != boss_dwing ||
         (boss_flash > 0 ? 1 : 0) != boss_dflash)) {
        restore_under(SLOT_BOSS);
        boss_drawn = 0;
    }
    for (i = NDEM - 1; i >= 0; i--) {
        if (dem_drawn[i] &&
            (!dem_alive[i] || dem_x[i] != dem_dx[i] ||
             dem_y[i] != dem_dy[i])) {
            restore_under(SLOT_DEM + i);
            dem_drawn[i] = 0;
        }
    }
}

static void draw_entities(void)
{
    int i;
    for (i = 0; i < NDEM; i++) {
        if (!dem_alive[i] || dem_drawn[i])
            continue;
        save_under(SLOT_DEM + i, dem_x[i] - 1, dem_y[i], 4, DEM_H);
        blit_sprite(dem_x[i], dem_y[i], 3, DEM_H,
                    dem_sprites[dem_type[i]], 0);
        dem_drawn[i] = 1;
        dem_dx[i] = dem_x[i];
        dem_dy[i] = dem_y[i];
    }
    if (boss_active && !boss_drawn) {
        save_under(SLOT_BOSS, boss_x - 2, boss_y, 10, BOSS_H);
        draw_boss_at(boss_x, boss_y, boss_flash > 0,
                     ((step_no >> 3) & 1) ? 2 : 0);
        boss_drawn = 1;
        boss_dx = (unsigned char)boss_x;
        boss_dy = (unsigned char)boss_y;
        boss_dwing = (unsigned char)(((step_no >> 3) & 1) ? 2 : 0);
        boss_dflash = boss_flash > 0 ? 1 : 0;
    }
    if (!ship_hidden &&
        !(invuln > 0 && ((step_no >> 2) & 1))) {
        int flame = 1;
        save_under(SLOT_SHIP, ship_x - 1, SHIP_Y, 4, 9);
        blit_sprite(ship_x, SHIP_Y, 3, SHIP_H, spr_ship, 0);
        rect_fast(ship_x + 5, SHIP_Y + SHIP_H, 2, flame, COL_RED);
        rect_fast(ship_x + 5, SHIP_Y + SHIP_H, 2, 1, COL_YELLOW);
    }
    for (i = 0; i < NSHOT; i++) {
        if (!shot_on[i])
            continue;
        save_under(SLOT_SHOT + i, shot_x[i] - 1, shot_y[i], 2, 6);
        rect_fast(shot_x[i], shot_y[i], 2, 6, COL_YELLOW);
        rect_fast(shot_x[i], shot_y[i], 2, 2, COL_GREEN);
    }
    for (i = 0; i < NFIRE; i++) {
        if (!efire_on[i])
            continue;
        save_under(SLOT_FIRE + i, efire_x[i] - 1, efire_y[i], 2, 6);
        rect_fast(efire_x[i], efire_y[i], 3, 4, COL_RED);
        rect_fast(efire_x[i] + 1, efire_y[i] + 1, 1, 4, COL_YELLOW);
        plot(efire_x[i] + 1, efire_y[i] - 1, COL_YELLOW);
    }
    if (bomb_on) {
        save_under(SLOT_BOMB, bomb_x - 1, bomb_y, 2, 8);
        rect_fast(bomb_x, bomb_y + 2, 4, 4, COL_YELLOW);
        rect_fast(bomb_x + 1, bomb_y + 3, 2, 2, COL_RED);
        plot(bomb_x + 2, bomb_y, COL_GREEN);
        plot(bomb_x + 3, bomb_y + 1, COL_GREEN);
    }
    if (expl_on) {
        int r = expl_r;
        int d = r * 3 / 4;
        unsigned char c1 = (expl_t & 1) ? COL_RED : COL_YELLOW;
        unsigned char c2 = (expl_t & 1) ? COL_YELLOW : COL_RED;
        save_under(SLOT_EXPL, expl_cx - 10, expl_cy - 6, 5, 12);
        rect_fast(expl_cx - r, expl_cy - 1, r * 2, 3, c1);
        rect_fast(expl_cx - 1, expl_cy - r, 3, r * 2, c1);
        rect_fast(expl_cx - d - 1, expl_cy - d - 1, 3, 3, c2);
        rect_fast(expl_cx + d - 1, expl_cy - d - 1, 3, 3, c2);
        rect_fast(expl_cx - d - 1, expl_cy + d - 1, 3, 3, c2);
        rect_fast(expl_cx + d - 1, expl_cy + d - 1, 3, 3, c2);
        rect_fast(expl_cx - 3, expl_cy - 3, 6, 6, c2);
    }
}

/* ---------------- ondas ---------------- */
static void clear_projectiles(void)
{
    int i;
    for (i = 0; i < NSHOT; i++)
        shot_on[i] = 0;
    for (i = 0; i < NFIRE; i++)
        efire_on[i] = 0;
    bomb_on = 0;
    expl_on = 0;
    fire_cool = 0;
}

static void setup_wave(void)
{
    int i, row, col;
    clear_projectiles();
    for (i = 0; i < NDEM; i++) {
        dem_alive[i] = 0;
        dem_diving[i] = 0;
        dem_summoned[i] = 0;
        dem_drawn[i] = 0;
    }
    demons_alive = 0;
    boss_active = 0;
    boss_flash = 0;
    enemy_fire_timer = 50;
    dive_timer = 160;
    if ((wave & 3) == 0) {              /* onda do chefe */
        boss_active = 1;
        boss_hp = 18 + wave;
        boss_x = 46;
        boss_y = 24;
        boss_dir = 1;
        boss_fire_timer = 70;
        boss_summon_timer = 130;
        wave_total = 0;
        return;
    }
    form_x = 22;
    form_y = 26;
    form_dir = 1;
    form_timer = 6;
    i = 0;
    for (row = 0; row < ROWS; row++) {
        int x = form_x;
        for (col = 0; col < COLS; col++, i++, x += 18) {
            dem_alive[i] = 1;
            dem_type[i] = row == 0 ? (wave >= 3 ? 2 : 1) : 0;
            dem_hp[i] = dem_type[i] == 2 ? 2 : 1;
            dem_x[i] = (unsigned char)x;
            dem_y[i] = (unsigned char)(form_y + row * 15);
            demons_alive++;
        }
    }
    wave_total = demons_alive;
}

static void spawn_fire(int x, int y, int vx, int vy)
{
    int i;
    for (i = 0; i < NFIRE; i++) {
        if (!efire_on[i]) {
            efire_on[i] = 1;
            efire_x[i] = x;
            efire_y[i] = y;
            efire_vx[i] = vx;
            efire_vy[i] = vy;
            return;
        }
    }
}

static int random_demon(void)
{
    int tries, i;
    for (tries = 0; tries < 8; tries++) {
        i = rand_next() % NDEM;
        if (dem_alive[i])
            return i;
    }
    return -1;
}

static void kill_demon(int i, int award)
{
    dem_alive[i] = 0;
    dem_diving[i] = 0;
    if (demons_alive > 0)
        demons_alive--;
    kills++;
    if (award)
        add_score(dem_type[i] == 2 ? 30 :
                  dem_type[i] == 1 ? 20 : 10);
}

static void kill_all_demons(void)
{
    int i;
    for (i = 0; i < NDEM; i++)
        if (dem_alive[i])
            kill_demon(i, 1);
    demons_alive = 0;
}

static void start_explosion(int cx, int cy)
{
    expl_on = 1;
    expl_cx = cx;
    expl_cy = cy;
    expl_r = 4;
    expl_t = 0;
}

static void detonate_bomb(void)
{
    int i, dx, dy;
    bomb_on = 0;
    start_explosion(bomb_x + 2, bomb_y + 3);
    sfx_start(2);
    for (i = 0; i < NDEM; i++) {
        if (!dem_alive[i])
            continue;
        dx = dem_x[i] + 6 - expl_cx;
        dy = dem_y[i] + 5 - expl_cy;
        if (dx < 0) dx = -dx;
        if (dy < 0) dy = -dy;
        if (dx <= 20 && dy <= 20)
            kill_demon(i, 1);
    }
    if (boss_active) {
        dx = boss_x + BOSS_W / 2 - expl_cx;
        dy = boss_y + BOSS_H / 2 - expl_cy;
        if (dx < 0) dx = -dx;
        if (dy < 0) dy = -dy;
        if (dx <= 32 && dy <= 32) {
            boss_hp -= 6;
            boss_flash = 6;
            if (boss_hp <= 0) {
                boss_active = 0;
                add_score(500 + wave * 50);
                kill_all_demons();
            }
        }
    }
}

static int hit_demon(int x, int y, int w, int h)
{
    int j;
    for (j = 0; j < NDEM; j++)
        if (dem_alive[j] &&
            boxes_overlap(x, y, w, h, dem_x[j], dem_y[j],
                          DEM_W, DEM_H))
            return j;
    return -1;
}

/* devolve 1 se a nave morreu neste passo */
static int update_game(int input, int bomb_edge)
{
    int i, j;
    step_no++;
    if (invuln > 0)
        invuln--;
    if (fire_cool > 0)
        fire_cool--;
    if (boss_flash > 0)
        boss_flash--;
    if (expl_on) {
        expl_t++;
        if (expl_r < 6)
            expl_r += 2;
        if (expl_t > 12)
            expl_on = 0;
    }

    /* nave */
    if (input & MOVE_LEFT)
        ship_x -= 3;
    if (input & MOVE_RIGHT)
        ship_x += 3;
    if (ship_x < 0) ship_x = 0;
    if (ship_x > 128 - SHIP_W) ship_x = 128 - SHIP_W;

    /* tiro */
    if ((input & MOVE_FIRE) && fire_cool == 0) {
        for (i = 0; i < NSHOT; i++) {
            if (!shot_on[i]) {
                shot_on[i] = 1;
                shot_x[i] = ship_x + 5;
                shot_y[i] = SHIP_Y - 6;
                shots_fired++;
                fire_cool = 7;
                sfx_start(1);
                break;
            }
        }
    }
    /* bomba: lanca ou detona no ar */
    if (bomb_edge) {
        if (bomb_on) {
            detonate_bomb();
        } else if (bombs > 0) {
            bombs--;
            bombs_used++;
            bomb_on = 1;
            bomb_x = ship_x + 4;
            bomb_y = SHIP_Y - 8;
            sfx_start(5);
        }
    }

    /* formacao */
    if (!boss_active && demons_alive > 0) {
        int period = 16 - wave * 2 - ((wave_total - demons_alive) >> 1);
        if (period < 2) period = 2;
        if (--form_timer <= 0) {
            form_timer = period;
            form_x += form_dir * 4;
            if (form_x >= 42 && form_dir > 0) {
                form_dir = -1;
                form_y += 10;
            } else if (form_x <= 2 && form_dir < 0) {
                form_dir = 1;
                form_y += 10;
            }
        }
    }
    for (i = 0; i < NDEM; i++) {
        if (!dem_alive[i])
            continue;
        if (dem_diving[i]) {
            int nx = dem_x[i] + dem_vx[i];
            if (nx < 0) nx = 0;
            if (nx > 128 - DEM_W) nx = 128 - DEM_W;
            dem_x[i] = (unsigned char)nx;
            dem_y[i] += dem_vy[i];
            if ((step_no & 15) == 0) {
                int want = ship_x + 6 > dem_x[i] + 6 ? 1 :
                           ship_x + 6 < dem_x[i] + 6 ? -1 : 0;
                if (dem_vx[i] < want) dem_vx[i]++;
                if (dem_vx[i] > want) dem_vx[i]--;
            }
            if (dem_y[i] + DEM_H >= GROUND_Y) {
                if (dem_summoned[i]) {
                    kill_demon(i, 0);
                } else {
                    dem_diving[i] = 0;  /* volta a formacao */
                }
                continue;
            }
        } else if (!dem_summoned[i]) {
            dem_x[i] = form_x + (i % COLS) * 18;
            dem_y[i] = form_y + (i / COLS) * 15;
        }
    }

    /* mergulho (onda 2+) */
    if (!boss_active && wave >= 2 && demons_alive > 0) {
        if (--dive_timer <= 0) {
            dive_timer = 190 - wave * 12;
            if (dive_timer < 70) dive_timer = 70;
            i = random_demon();
            if (i >= 0 && !dem_diving[i]) {
                dem_diving[i] = 1;
                dem_vx[i] = ship_x > dem_x[i] ? 1 : -1;
                dem_vy[i] = wave >= 5 ? 3 : 2;
            }
        }
    }

    /* fogo dos demonios */
    if (demons_alive > 0 && --enemy_fire_timer <= 0) {
        enemy_fire_timer = 46 - wave * 3;
        if (enemy_fire_timer < 16) enemy_fire_timer = 16;
        i = random_demon();
        if (i >= 0)
            spawn_fire(dem_x[i] + 5, dem_y[i] + DEM_H,
                       rand_next() % 3 - 1,
                       wave >= 6 && (rand_next() & 1) ? 3 : 2);
    }

    /* chefe */
    if (boss_active) {
        if ((step_no & 1) == 0)
            boss_x += boss_dir;
        if (boss_x <= 2) { boss_x = 2; boss_dir = 1; }
        if (boss_x >= 128 - BOSS_W - 2) {
            boss_x = 128 - BOSS_W - 2;
            boss_dir = -1;
        }
        boss_y = 24 + ((step_no >> 4) & 3);
        if (--boss_fire_timer <= 0) {
            boss_fire_timer = 54 - wave;
            if (boss_fire_timer < 26) boss_fire_timer = 26;
            {
                int vx;
                for (vx = -1; vx <= 1; vx++)
                    spawn_fire(boss_x + 16, boss_y + BOSS_H, vx,
                               vx == 0 ? 3 : 2);
            }
        }
        if (--boss_summon_timer <= 0) {
            boss_summon_timer = 150;
            if (demons_alive < 4) {
                for (i = 0; i < NDEM; i++) {
                    if (!dem_alive[i]) {
                        dem_alive[i] = 1;
                        dem_drawn[i] = 0;
                        dem_type[i] = 0;
                        dem_hp[i] = 1;
                        dem_summoned[i] = 1;
                        dem_diving[i] = 1;
                        dem_x[i] = (unsigned char)(boss_x + 12);
                        dem_y[i] = (unsigned char)(boss_y + BOSS_H);
                        dem_vx[i] = ship_x > dem_x[i] ? 1 : -1;
                        dem_vy[i] = 2;
                        demons_alive++;
                        break;
                    }
                }
            }
        }
    }

    /* projeteis da nave */
    for (i = 0; i < NSHOT; i++) {
        if (!shot_on[i])
            continue;
        shot_y[i] -= 7;
        if (shot_y[i] < HUD_H) {
            shot_on[i] = 0;
            continue;
        }
        if (boss_active &&
            boxes_overlap(shot_x[i], shot_y[i], 2, 6,
                          boss_x + 4, boss_y, BOSS_W - 8, BOSS_H)) {
            shot_on[i] = 0;
            boss_hp--;
            boss_flash = 4;
            sfx_start(6);
            if (boss_hp <= 0) {
                boss_active = 0;
                start_explosion(boss_x + BOSS_W / 2,
                                boss_y + BOSS_H / 2);
                sfx_start(2);
                add_score(500 + wave * 50);
                kill_all_demons();
            }
            continue;
        }
        j = hit_demon(shot_x[i], shot_y[i], 2, 6);
        if (j >= 0) {
            shot_on[i] = 0;
            dem_hp[j]--;
            if (dem_hp[j] <= 0) {
                kill_demon(j, 1);
                sfx_start(3);
            } else {
                sfx_start(6);
            }
        }
    }
    if (bomb_on) {
        bomb_y -= 5;
        if (bomb_y <= HUD_H + 8) {
            detonate_bomb();
        } else if (boss_active &&
                   boxes_overlap(bomb_x, bomb_y, 4, 6,
                                 boss_x, boss_y, BOSS_W, BOSS_H)) {
            detonate_bomb();
        } else if (hit_demon(bomb_x, bomb_y, 4, 6) >= 0) {
            detonate_bomb();
        }
    }

    /* fogo inimigo e colisoes com a nave */
    for (i = 0; i < NFIRE; i++) {
        if (!efire_on[i])
            continue;
        {
            int nx = efire_x[i] + efire_vx[i];
            efire_y[i] += efire_vy[i];
            if (efire_y[i] >= GROUND_Y || nx < 0 || nx > 125) {
                efire_on[i] = 0;
                continue;
            }
            efire_x[i] = (unsigned char)nx;
        }
        if (invuln == 0 &&
            boxes_overlap(efire_x[i], efire_y[i], 3, 5,
                          ship_x + 2, SHIP_Y + 1, SHIP_W - 4,
                          SHIP_H - 1))
            return 1;
    }
    for (i = 0; i < NDEM; i++) {
        if (!dem_alive[i])
            continue;
        if (!dem_diving[i] && !boss_active &&
            dem_y[i] + DEM_H >= SHIP_Y)
            return 1;                   /* invasao: formacao desceu */
        if (invuln == 0 &&
            boxes_overlap(dem_x[i] + 1, dem_y[i] + 1,
                          DEM_W - 2, DEM_H - 2,
                          ship_x + 1, SHIP_Y, SHIP_W - 2, SHIP_H))
            return 1;
    }
    return 0;
}

/* ---------------- faixa entre ondas ---------------- */
static void banner(const char *s, int kind)
{
    int i;
    rect_fast(2, 78, 124, 22, COL_GREEN);
    rect_fast(4, 80, 120, 18, COL_BLUE);
    draw_text_c(86, s, COL_YELLOW, 2);
    if (kind > 0)
        sfx_start(kind);
    for (i = 0; i < 45; i++) {
        sfx_tick(1);
        wait_frame();
    }
    sound_off();
}

static void play_game(void)
{
    int prev_input = 0xFFFF;
    unsigned int last_ticks = ticks;

    game_state = 1;
    score = 0;
    lives = 3;
    wave = 1;
    bombs = 3;
    shots_fired = 0;
    bombs_used = 0;
    kills = 0;
    next_extra = 5000;
    ship_x = 58;
    invuln = 0;
    ship_hidden = 0;
    rng_state = (unsigned int)(ticks ^ 0xACE1U);
    setup_wave();
    draw_scene();
    draw_entities();
    banner("ONDA 1", 0);
    draw_scene();
    last_ticks = ticks;

    while (lives > 0) {
        int input, dt, step, result = 0;
        unsigned int now = ticks;
        dt = (int)((now - last_ticks) / 12U);
        last_ticks = now;
        if (dt < 1) dt = 1;
        if (dt > 3) dt = 3;
        frame_no++;

        input = read_input();
        for (step = 0; step < dt && result == 0; step++) {
            int bomb_edge = step == 0 &&
                (input & MOVE_UP) && !(prev_input & MOVE_UP) ? 1 : 0;
            result = update_game(input, bomb_edge);
        }
        prev_input = input;

        if (result == 1) {              /* nave destruida */
            int i;
            lives--;
            ship_hidden = 1;
            clear_projectiles();
            start_explosion(ship_x + 6, SHIP_Y + 4);
            sfx_start(4);
            for (i = 0; i < 22; i++) {
                erase_entities();
                expl_t++;
                if (expl_r < 6)
                    expl_r += 2;
                draw_entities();
                draw_hud(0);
                sfx_tick(1);
                wait_frame();
            }
            sound_off();
            expl_on = 0;
            ship_hidden = 0;
            if (lives <= 0)
                break;
            ship_x = 58;
            invuln = 90;
            if (!boss_active)
                form_y = 26;            /* formacao recua */
            clear_projectiles();
            draw_scene();
            prev_input = 0xFFFF;
            last_ticks = ticks;
            continue;
        }
        if (!boss_active && demons_alive == 0) {  /* onda limpa */
            add_score(100 * wave);
            wave++;
            if (bombs < 5)
                bombs++;
            erase_entities();
            draw_entities();
            draw_hud(0);
            banner((wave & 3) == 0 ? "O CHEFE CHEGOU!"
                                   : "ONDA LIMPA!", 7);
            setup_wave();
            ship_x = 58;
            invuln = 45;
            draw_scene();
            prev_input = 0xFFFF;
            last_ticks = ticks;
            continue;
        }
        erase_entities();
        draw_entities();
        draw_hud(0);
        sfx_tick(dt);
        frame_wait();
    }
    sound_off();
    game_state = 2;
}

/* ---------------- titulo e fim de jogo -------------------------- */
struct text_line { unsigned char y, col, scale; const char *s; };
static const struct text_line title_lines[] = {
    {14, COL_RED, 3, "SPACE"}, {12, COL_YELLOW, 3, "SPACE"},
    {34, COL_RED, 3, "SATAN"}, {32, COL_YELLOW, 3, "SATAN"},
    {52, COL_GREEN, 1, "PARTE 1 - MC-1000"},
    {132, COL_GREEN, 1, "O P MOVE  M TIRO  Q BOMBA"},
    {142, COL_GREEN, 1, "BOMBA DE NOVO DETONA NO AR"},
    {152, COL_YELLOW, 1, "MARCELO COELHO SILVA"}
};

static void draw_lines(const struct text_line *lines, int n)
{
    int i;
    for (i = 0; i < n; i++)
        draw_text_c(lines[i].y, lines[i].s, lines[i].col,
                    lines[i].scale);
}

static void draw_title(void)
{
    draw_bg(0);
    draw_lines(title_lines, 8);
    draw_boss_at(46, 62, 0, 0);
    {
        int i;
        for (i = 0; i < 3; i++)
            blit_sprite(20 + i * 38, 96, 3, DEM_H,
                        dem_sprites[2 - i], 0);
    }
    blit_sprite(58, 116, 3, SHIP_H, spr_ship, 0);
    if (hi_score > 0) {
        draw_text(34, 162, "RECORDE", COL_GREEN, 1);
        draw_num(66, 162, hi_score, 5, COL_YELLOW);
    }
}

static int wait_fire(int blink)
{
    int input, prev = 0xFFFF;
    for (;;) {
        input = read_input();
        if ((input & MOVE_FIRE) && !(prev & MOVE_FIRE))
            return input_fire_joy && !input_fire_key ? 1 : 0;
        prev = input;
        wait_frame();
        if (blink && (frame_no & 15) == 0) {
            rect_fast(8, 174, 112, 7, COL_BLUE);
            if ((frame_no >> 4) & 1)
                draw_text_c(175, "M TECLADO - FOGO JOYSTICK",
                            COL_YELLOW, 1);
        }
    }
}

static void title_screen(void)
{
    game_state = 0;
    draw_title();
    control_joystick_mode = wait_fire(1);
}

static void game_over_screen(void)
{
    static const struct text_line over_lines[] = {
        {64, COL_RED, 2, "FIM DE JOGO"},
        {62, COL_YELLOW, 2, "FIM DE JOGO"},
        {126, COL_GREEN, 1, "FOGO VOLTA"}
    };
    static const unsigned char lab_y[3] = {86, 96, 106};
    static const char *lab[3] = {"PONTOS", "ONDA", "RECORDE"};
    int i;
    rect_fast(14, 52, 100, 84, COL_GREEN);
    rect_fast(16, 54, 96, 80, COL_BLUE);
    draw_lines(over_lines, 3);
    for (i = 0; i < 3; i++)
        draw_text(30, lab_y[i], lab[i], COL_GREEN, 1);
    {
        unsigned int vals[3];
        vals[0] = score;
        vals[1] = (unsigned int)wave;
        vals[2] = hi_score;
        for (i = 0; i < 3; i++)
            draw_num(i == 2 ? 62 : 58, lab_y[i], vals[i],
                     i == 1 ? 2 : 5, COL_YELLOW);
    }
    if (score >= hi_score && score > 0)
        draw_text_c(118, "NOVO RECORDE!", COL_RED, 1);
    wait_fire(0);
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
    /* deslocamento na pagina 0x0100 e valor; o resto fica 0xFF
     * (musica/shape/teclas desligados) */
    static const unsigned char init_tab[][2] = {
        {0x04, 0x01}, {0x05, 0x01}, {0x06, 0x00},   /* PLAY/HEAD */
        {0x09, 0x0B}, {0x0A, 0x01},                 /* RCRDPT */
        {0x20, 0xC9}, {0x23, 0x00}, {0x24, 0x00},   /* JOB/SCORE */
        {0x30, 0xC9},                               /* JOBM */
        {0x39, 0x00}, {0x42, 0x00}, {0x4B, 0x00}, {0x5E, 0x00},
        {0x63, 0x00}, {0x64, 0x80},                 /* DSNAM */
        {0x65, 0x00}, {0x66, 0x82}                  /* DENAM */
    };
    volatile unsigned char *page = (volatile unsigned char *)0x0100;
    unsigned int i;
    for (i = 0; i < 256; i++)
        page[i] = 0xFF;
    for (i = 0; i < sizeof(init_tab) / 2; i++)
        page[init_tab[i][0]] = init_tab[i][1];
    for (i = 0; i < 16; i++)
        page[0x0B + i] = 0;             /* RECORD */
}

int main(void)
{
    hi_score = 0;
    __asm__("\tdi\n");
    gaming_mode_init();
    memset(save_h, 0, sizeof(save_h));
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
