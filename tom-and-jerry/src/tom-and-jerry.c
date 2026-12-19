/*
 * TOM AND JERRY MC-1000 - conversao homebrew para o CCE MC-1000
 * --------------------------------------------------------------
 * Recriacao ORIGINAL, escrita do zero em C (z88dk, alvo +mc1000),
 * a partir da descricao do jogo de revista japonesa para o
 * PC-6001 (Micom Basic, dez/1984, Mode 1 Page 2): Tom move-se em
 * 8 direcoes, come os ratos que saem das tocas, arma ratoeiras
 * com o espaco e perde se 5 ratos estiverem juntos na tela.
 * Nenhum codigo, grafico, texto ou som do original foi copiado;
 * desenhos, sala, regras de apoio (queijo-isca, niveis, sofa,
 * mesa, estante) e sons sao originais, feitos para o MC-1000.
 * Sequencia 11 do conjunto "Jogos PC 6001 - MC 1000".
 * Credito: Preparado pelo Dr. Marcelo Coelho Silva,
 * advogado OAB-ES 28266.
 *
 * Motor provado dos portes anteriores (Freeway/H.E.R.O./Pitfall!
 * MC-1000, testados no MAME4droid do Marcelo):
 *  - Modo de jogo do MC-1000: fita principal -subtype=gaming
 *    (TLOAD, origem 0x0100, entrada 0x0200), pagina de variaveis
 *    0x0100-0x01FF reinicializada na partida, placar espelhado em
 *    MC_SCOREA/MC_SCOREB (pontos/10) e IRQ da ROM NAO encadeada.
 *  - MC6847 em CG6: 128x192, 4 cores, VRAM em 0x8000, porta
 *    0x80 = 0x98 (CSS=0: verde/amarelo/azul/vermelho). CSS=0 e o
 *    certo aqui: azul e o Tom e as paredes, amarelo e o
 *    assoalho e o queijo, vermelho e o tapete, as ratoeiras e
 *    os ratos, verde sao a mesa, a estante e o HUD. O CSS=1
 *    (buff/ciano/magenta/laranja) tiraria o azul do gato e o
 *    verde dos moveis.
 *  - Desenho incremental: sala desenhada uma vez; Tom e ratos
 *    com save-under (bytes da VRAM sob o sprite guardados antes
 *    de desenhar e restaurados ao apagar), ratoeiras e queijo
 *    redesenhados/repintados so nas suas caixas. Nada de apagar
 *    a tela toda a cada quadro.
 *  - AY-3-8910 direto, reg7 reescrito a cada varredura da matriz.
 *  - Joystick 1 em paralelo a linha Y1 (sobe=I, desce=Q,
 *    esquerda=Y, direita=1, fogo=9). Quem comeca escolhe o modo:
 *    fogo = joystick (Q desce); M/espaco = teclado (Q sobe,
 *    A desce, O/P lados, espaco/M arma ratoeira). Diagonais
 *    combinam os dois eixos: 8 direcoes nos dois modos.
 *  - IRQ propria de 368 Hz so contando ticks; movimento
 *    compensado por dt (passos por quadro).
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
    {'A', {2,5,7,5,5}}, {'B', {6,5,6,5,6}}, {'J', {7,1,1,5,2}},
    {'K', {5,5,6,5,5}}, {'W', {5,5,7,7,5}}, {'X', {5,5,2,5,5}},
    {'Z', {7,1,2,4,7}}, {'/', {1,1,2,4,4}}, {'*', {5,2,7,2,5}}, {'C', {3,4,4,4,3}},
    {'D', {6,5,5,5,6}}, {'E', {7,4,6,4,7}}, {'F', {7,4,6,4,4}},
    {'G', {3,4,5,5,3}}, {'H', {5,5,7,5,5}}, {'I', {7,2,2,2,7}},
    {'L', {4,4,4,4,7}},
    {'M', {5,7,7,5,5}}, {'N', {5,7,7,7,5}}, {'O', {2,5,5,5,2}},
    {'P', {6,5,6,4,4}}, {'Q', {2,5,5,6,3}}, {'R', {6,5,6,5,5}},
    {'S', {3,4,2,1,6}}, {'T', {7,2,2,2,2}}, {'V', {5,5,5,5,2}}, {'Y', {5,5,2,2,2}}, {'-', {0,0,7,0,0}}, {'!', {2,2,2,0,2}}, {'U', {5,5,5,5,7}}, {':', {0,2,0,2,0}},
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


/* ---------------- sprites originais (mapas proprios) --- */
static const unsigned char spr_tom1[] = { 0x30,0x20,0x00,0x00,0xC0,0x80,0x3C,0x28,0x03,0x02,0xC0,0x80,0x3F,0x2A,0xFF,0xAA,0xC0,0x80,0xFF,0xA5,0xFF,0xA5,0xF0,0xA0,0xFF,0xAA,0xFF,0xFA,0xF0,0xA0,0x3F,0x29,0xFF,0x56,0xC0,0x80,0x0F,0x0F,0xFF,0xFF,0x00,0x00,0x3F,0x2A,0xFF,0xAA,0xCC,0x88,0xFF,0xA9,0xFF,0x56,0xFC,0xA8,0xFF,0xA9,0xFF,0x56,0xCC,0x88,0x3F,0x29,0xFF,0x56,0xC3,0x82,0x3C,0x28,0x03,0x02,0xC0,0x80 }; /* 12x12 wb=3 */
static const unsigned char spr_tom2[] = { 0x30,0x20,0x00,0x00,0xC0,0x80,0x3C,0x28,0x03,0x02,0xC0,0x80,0x3F,0x2A,0xFF,0xAA,0xC0,0x80,0xFF,0xA5,0xFF,0xA5,0xF0,0xA0,0xFF,0xAA,0xFF,0xFA,0xF0,0xA0,0x3F,0x29,0xFF,0x56,0xC0,0x80,0x0F,0x0F,0xFF,0xFF,0x00,0x00,0x3F,0x2A,0xFF,0xAA,0xC0,0x80,0xFF,0xA9,0xFF,0x56,0xF3,0xA2,0xFF,0xA9,0xFF,0x56,0xFC,0xA8,0x3F,0x29,0xFF,0x56,0xC0,0x80,0x3C,0x28,0x03,0x02,0xCC,0x88 }; /* 12x12 wb=3 */
static const unsigned char spr_mouse[] = { 0x00,0x00,0x3C,0x3C,0x00,0x00,0x00,0x00,0xFF,0xD7,0x00,0x00,0x03,0x03,0xFF,0xFF,0xF0,0xF0,0x3F,0x3F,0xFF,0xFF,0xFF,0xEF,0xFF,0x7D,0xFF,0x57,0xFF,0xFF,0x3F,0x3F,0xFF,0xFF,0xF0,0xF0,0x0F,0x0F,0x03,0x03,0xC0,0xC0,0x0F,0x05,0x03,0x01,0xC0,0x40 }; /* 12x8 wb=3 */
static const unsigned char spr_cheese[] = { 0x00,0x00,0xF0,0xF0,0x00,0x00,0x03,0x03,0xFC,0x5C,0x00,0x00,0x0F,0x0D,0xFF,0x57,0x00,0x00,0x3F,0x35,0xFF,0x95,0xF0,0x70,0xFF,0xD5,0xFF,0x56,0xFC,0x5C,0xFF,0xD9,0xFF,0x55,0xFC,0x5C,0xFF,0xD5,0xFF,0x55,0xFC,0x5C,0x3F,0x3F,0xFF,0xFF,0xF0,0xF0 }; /* 12x8 wb=3 */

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
 * Canal A: efeitos. Ruido no canal C: estalo da ratoeira.
 * Mixer 0x5C: IOA saida, IOB entrada, tom A ligado, ruido no C.
 * A varredura da matriz reescreve este mesmo valor no reg7. */
static int sfx_frames;
static int sfx_kind; /*1 come 2 ratoeira 3 guincho 4 atordoado
                        5 queijo 6 fim 7 nivel*/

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
    if (kind == 1) sfx_frames = 12;
    else if (kind == 2) sfx_frames = 14;
    else if (kind == 3) sfx_frames = 8;
    else if (kind == 4) sfx_frames = 30;
    else if (kind == 5) sfx_frames = 18;
    else if (kind == 6) sfx_frames = 70;
    else sfx_frames = 36;
}

static void sfx_tick(int dt)
{
    if (sfx_frames <= 0)
        return;
    sfx_frames -= dt;
    if (sfx_frames <= 0) {
        ay_tone(0, 0, 0);
        ay_noise(16, 0);
    } else if (sfx_kind == 1) {          /* nhac: descida rapida */
        ay_tone(0, 90 + sfx_frames * 22, 12);
    } else if (sfx_kind == 2) {          /* estalo da ratoeira */
        ay_noise(4, 13);
        ay_tone(0, 500, 8);
    } else if (sfx_kind == 3) {          /* guincho do rato novo */
        ay_tone(0, 70, 9);
    } else if (sfx_kind == 4) {          /* Tom atordoado */
        ay_tone(0, 240 + ((sfx_frames >> 2) & 1) * 160, 11);
    } else if (sfx_kind == 5) {          /* queijo */
        ay_tone(0, 220 - ((18 - sfx_frames) / 6) * 45, 11);
    } else if (sfx_kind == 6) {          /* fim: descida longa */
        ay_tone(0, 140 + (70 - sfx_frames) * 7, 12);
    } else {                             /* nivel novo */
        ay_tone(0, 255 - ((36 - sfx_frames) / 9) * 42, 11);
    }
}

/* ---------------- estado exposto (smoke test le pelo .map) ------- */
int tom_x, tom_y;
unsigned int score;
int mice_alive;
int eaten;
int traps_active;
int traps_placed;
int level;
int game_state;                 /* 0 titulo 1 jogando 2 fim */
int spawn_in;                   /* quadros ate o proximo rato */
int cheese_on, cheese_x, cheese_y;
int stun;
int mouse_x[5], mouse_y[5], mouse_on[5];
int trap_x[3], trap_y[3], trap_on[3];

static unsigned int hi_score;
static int facing_x, facing_y;
static int frame_no;
static int trap_arm[3];
static int trap_cooldown;
static int cheese_in;
static int mouse_dx[5], mouse_dy[5], mouse_timer[5], mouse_boost[5];
static unsigned int rng_state;

static unsigned int rnd(void)
{
    rng_state = rng_state * 25173U + 13849U;
    return (rng_state >> 8) & 0xFF;
}

static int boxes_overlap(int x1, int y1, int w1, int h1,
                         int x2, int y2, int w2, int h2)
{
    if (x1 >= x2 + w2) return 0;
    if (x2 >= x1 + w1) return 0;
    if (y1 >= y2 + h2) return 0;
    if (y2 >= y1 + h1) return 0;
    return 1;
}

/* moveis que bloqueiam Tom e ratos: mesa, sofa e estante */
static const int obstacle[3][4] = {
    {48, 52, 32, 16},           /* mesa */
    {12, 132, 28, 20},          /* sofa */
    {92, 132, 24, 16}           /* estante */
};

static int blocked(int x, int y, int w, int h)
{
    int i;
    if (x < 6 || y < 22 || x + w > 122 || y + h > 186)
        return 1;
    for (i = 0; i < 3; i++)
        if (boxes_overlap(x, y, w, h, obstacle[i][0], obstacle[i][1],
                          obstacle[i][2], obstacle[i][3]))
            return 1;
    return 0;
}

/* fundo estatico: fonte unica da verdade p/ repintar caixas */
static unsigned char bg_color_at(int x, int y)
{
    if (y < 16)
        return COL_BLUE;                        /* HUD */
    if (x < 4 || x >= 124 || y < 20 || y >= 188)
        return COL_BLUE;                        /* paredes */
    /* tocas nos cantos */
    if (y >= 24 && y < 36 && x >= 4 && x < 16)
        return COL_BLUE;
    if (y >= 24 && y < 36 && x >= 112 && x < 124)
        return COL_BLUE;
    if (y >= 164 && y < 176 && x >= 4 && x < 16)
        return COL_BLUE;
    if (y >= 164 && y < 176 && x >= 112 && x < 124)
        return COL_BLUE;
    /* mesa verde com borda vermelha */
    if (x >= 48 && x < 80 && y >= 52 && y < 68) {
        if (x < 50 || x >= 78 || y < 54 || y >= 66)
            return COL_RED;
        return COL_GREEN;
    }
    /* sofa azul com almofadas verdes */
    if (x >= 12 && x < 40 && y >= 132 && y < 152) {
        if ((x % 14) < 2 || y >= 148)
            return COL_GREEN;
        return COL_BLUE;
    }
    /* estante verde com livros vermelhos */
    if (x >= 92 && x < 116 && y >= 132 && y < 148) {
        if ((x % 6) < 2)
            return COL_RED;
        return COL_GREEN;
    }
    /* tapete vermelho com borda amarela (caminhavel) */
    if (x >= 44 && x < 84 && y >= 96 && y < 124) {
        if (x < 47 || x >= 81 || y < 99 || y >= 121)
            return COL_YELLOW;
        return COL_RED;
    }
    /* assoalho amarelo com tabuas */
    if (((y - 20) % 12) == 0)
        return COL_GREEN;
    return COL_YELLOW;
}

static void repaint_box(int x, int y, int w, int h)
{
    int px, py;
    for (py = y; py < y + h; py++)
        for (px = x; px < x + w; px++)
            plot(px, py, bg_color_at(px, py));
}

static void mirror_score(void)
{
    unsigned int v = score / 10;
    unsigned int hv = hi_score / 10;
    *(volatile unsigned char *)0x0123 =
        (unsigned char)(v > 255 ? 255 : v);
    *(volatile unsigned char *)0x0124 =
        (unsigned char)(hv > 255 ? 255 : hv);
}

static int hud_score, hud_mice, hud_level, hud_eaten, hud_traps;

static void draw_hud(int force)
{
    if (force) {
        rect_fast(0, 0, 128, 16, COL_BLUE);
        rect_fast(0, 15, 128, 1, COL_GREEN);
        draw_text(2, 2, "PONTOS", COL_GREEN, 1);
        draw_text(2, 9, "RATOS", COL_GREEN, 1);
        draw_text(56, 2, "NIVEL", COL_GREEN, 1);
        draw_text(56, 9, "COMIDOS", COL_GREEN, 1);
        draw_text(100, 2, "ARMAD", COL_GREEN, 1);
        hud_score = hud_mice = hud_level = hud_eaten = -1;
        hud_traps = -1;
    }
    if ((int)score != hud_score) {
        hud_score = (int)score;
        rect_fast(28, 2, 20, 5, COL_BLUE);
        draw_num(28, 2, score, 5, COL_YELLOW);
        mirror_score();
    }
    if (mice_alive != hud_mice) {
        hud_mice = mice_alive;
        rect_fast(26, 9, 16, 5, COL_BLUE);
        draw_num(26, 9, (unsigned int)mice_alive, 1,
                 mice_alive >= 4 ? COL_RED : COL_YELLOW);
        draw_text(31, 9, "/5", COL_GREEN, 1);
    }
    if (level != hud_level) {
        hud_level = level;
        rect_fast(80, 2, 8, 5, COL_BLUE);
        draw_num(80, 2, (unsigned int)level, 2, COL_YELLOW);
    }
    if (eaten != hud_eaten) {
        hud_eaten = eaten;
        rect_fast(86, 9, 12, 5, COL_BLUE);
        draw_num(86, 9, (unsigned int)eaten, 3, COL_YELLOW);
    }
    if (traps_active != hud_traps) {
        int i;
        hud_traps = traps_active;
        rect_fast(100, 9, 24, 5, COL_BLUE);
        for (i = 0; i < 3 - traps_active; i++)
            rect_fast(102 + i * 8, 10, 6, 3, COL_RED);
    }
}

static void draw_scene(void)
{
    int y;
    draw_hud(1);
    rect_fast(0, 16, 128, 176, COL_BLUE);       /* paredes */
    rect_fast(4, 20, 120, 168, COL_YELLOW);     /* assoalho */
    for (y = 20; y < 188; y += 12)
        rect_fast(4, y, 120, 1, COL_GREEN);     /* tabuas */
    rect_fast(44, 96, 40, 28, COL_YELLOW);      /* tapete */
    rect_fast(47, 99, 34, 22, COL_RED);
    rect_fast(48, 52, 32, 16, COL_RED);         /* mesa */
    rect_fast(50, 54, 28, 12, COL_GREEN);
    rect_fast(12, 132, 28, 20, COL_BLUE);       /* sofa */
    {
        int x;
        for (x = 12; x < 40; x += 14)
            rect_fast(x, 132, 2, 20, COL_GREEN);
        rect_fast(12, 148, 28, 4, COL_GREEN);
        rect_fast(92, 132, 24, 16, COL_GREEN);  /* estante */
        for (x = 92; x < 116; x += 6)
            rect_fast(x, 132, 2, 16, COL_RED);
    }
    rect_fast(4, 24, 12, 12, COL_BLUE);         /* tocas */
    rect_fast(112, 24, 12, 12, COL_BLUE);
    rect_fast(4, 164, 12, 12, COL_BLUE);
    rect_fast(112, 164, 12, 12, COL_BLUE);
    draw_text(6, 27, "O", COL_YELLOW, 1);
    draw_text(114, 27, "O", COL_YELLOW, 1);
    draw_text(6, 167, "O", COL_YELLOW, 1);
    draw_text(114, 167, "O", COL_YELLOW, 1);
}

/* save-under: bytes da VRAM sob cada entidade (Tom + 5 ratos) */
#define NSAVE 6
static unsigned char save_data[NSAVE][56];
static unsigned char save_bx[NSAVE], save_y[NSAVE], save_h[NSAVE],
                     save_on[NSAVE];

static void save_under(int slot, int x, int y, int h)
{
    int bx = (x - 1) >> 2, r;
    unsigned char *dst = save_data[slot];
    const unsigned char *src;
    if (bx < 0) bx = 0;
    if (bx > 28) bx = 28;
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
    const unsigned char *src = save_data[slot];
    if (!save_on[slot])
        return;
    save_on[slot] = 0;
    dst = (unsigned char *)(0x8000 + save_y[slot] * 32 +
                            save_bx[slot]);
    for (r = 0; r < save_h[slot]; r++, dst += 32, src += 4)
        memcpy(dst, src, 4);
}

static void erase_entities(void)
{
    int slot;
    for (slot = NSAVE - 1; slot >= 0; slot--)
        restore_under(slot);
}

static void draw_trap(int i)
{
    /* ratoeira: base amarela, arco vermelho (azul enquanto arma) */
    unsigned char arc = trap_arm[i] > 0 ? COL_BLUE : COL_RED;
    int x = trap_x[i], y = trap_y[i];
    rect_fast(x, y + 4, 12, 2, COL_YELLOW);
    rect_fast(x + 1, y, 10, 1, arc);
    rect_fast(x, y + 1, 1, 3, arc);
    rect_fast(x + 11, y + 1, 1, 3, arc);
    plot(x + 5, y + 3, COL_RED);                /* isca */
    plot(x + 6, y + 3, COL_RED);
}

static void draw_entities(void)
{
    int i;
    if (cheese_on)
        blit_sprite(cheese_x, cheese_y, 3, 8, spr_cheese, 0);
    for (i = 0; i < 3; i++)
        if (trap_on[i])
            draw_trap(i);
    for (i = 0; i < 5; i++)
        if (mouse_on[i]) {
            save_under(1 + i, mouse_x[i], mouse_y[i], 8);
            blit_sprite(mouse_x[i], mouse_y[i], 3, 8, spr_mouse,
                        mouse_dx[i] < 0);
        }
    if (stun > 0 && ((frame_no >> 2) & 1)) {
        /* pisca atordoado: so as estrelas */
        draw_text(tom_x, tom_y - 6, "* *", COL_RED, 1);
        return;
    }
    save_under(0, tom_x, tom_y, 12);
    blit_sprite(tom_x, tom_y, 3, 12,
                ((frame_no >> 3) & 1) ? spr_tom2 : spr_tom1,
                facing_x < 0);
}

static void add_score(int points)
{
    score += (unsigned int)points;
    if (score > 60000U)
        score = 60000U;
}

static int count_mice(void)
{
    int i, n = 0;
    for (i = 0; i < 5; i++)
        if (mouse_on[i])
            n++;
    return n;
}

static void spawn_mouse(void)
{
    static const int holes[4][2] = {
        {18, 26}, {98, 26}, {18, 166}, {98, 166}
    };
    int i, h = (int)(rnd() & 3);
    for (i = 0; i < 5; i++)
        if (!mouse_on[i]) {
            mouse_on[i] = 1;
            mouse_x[i] = holes[h][0];
            mouse_y[i] = holes[h][1];
            mouse_dx[i] = h & 1 ? -1 : 1;
            mouse_dy[i] = h & 2 ? -1 : 1;
            mouse_timer[i] = 30 + (int)(rnd() & 31);
            mouse_boost[i] = 0;
            break;
        }
    mice_alive = count_mice();
}

static int spawn_interval(void)
{
    int v = 210 - level * 18;
    return v < 75 ? 75 : v;
}

static void place_trap(void)
{
    int i, x, y;
    if (traps_active >= 3 || trap_cooldown > 0 || stun > 0)
        return;
    x = tom_x + facing_x * 13;
    y = tom_y + 3 + facing_y * 11;
    if (x < 6) x = 6;
    if (x > 110) x = 110;
    if (y < 22) y = 22;
    if (y > 180) y = 180;
    if (blocked(x, y, 12, 6))
        return;
    for (i = 0; i < 3; i++)
        if (trap_on[i] &&
            boxes_overlap(x, y, 12, 6, trap_x[i], trap_y[i], 12, 6))
            return;
    for (i = 0; i < 3; i++)
        if (!trap_on[i]) {
            trap_on[i] = 1;
            trap_x[i] = x;
            trap_y[i] = y;
            trap_arm[i] = 25;           /* arma apos Tom sair */
            traps_active++;
            traps_placed++;
            trap_cooldown = 15;
            sfx_start(5);
            return;
        }
}

static void remove_trap(int i)
{
    trap_on[i] = 0;
    traps_active--;
    repaint_box(trap_x[i], trap_y[i], 12, 6);
}

static void mouse_caught(int i, int points, int kind)
{
    mouse_on[i] = 0;
    mice_alive = count_mice();
    eaten++;
    add_score(points);
    sfx_start(kind);
    if (level < 1 + eaten / 8) {
        level = 1 + eaten / 8;
        sfx_start(7);
    }
}

static void update_mouse(int i)
{
    int dx, dy, steps, s;
    int cx = mouse_x[i] + 6, cy = mouse_y[i] + 4;
    int tx = tom_x + 6, ty = tom_y + 6;
    int near_tom = cx > tx - 30 && cx < tx + 30 &&
                   cy > ty - 30 && cy < ty + 30;
    if (mouse_boost[i] > 0)
        mouse_boost[i]--;
    if (near_tom && stun <= 0) {                /* foge do Tom */
        mouse_dx[i] = cx >= tx ? 1 : -1;
        mouse_dy[i] = cy >= ty ? 1 : -1;
        if (cx > tx - 8 && cx < tx + 8)
            mouse_dx[i] = 0;
        if (cy > ty - 8 && cy < ty + 8)
            mouse_dy[i] = 0;
    } else if (cheese_on) {                     /* vai ao queijo */
        mouse_dx[i] = cheese_x + 6 > cx ? 1 :
                      cheese_x + 6 < cx ? -1 : 0;
        mouse_dy[i] = cheese_y + 4 > cy ? 1 :
                      cheese_y + 4 < cy ? -1 : 0;
    } else {
        if (--mouse_timer[i] <= 0) {
            mouse_timer[i] = 25 + (int)(rnd() & 31);
            mouse_dx[i] = (int)(rnd() % 3) - 1;
            mouse_dy[i] = (int)(rnd() % 3) - 1;
        }
    }
    steps = 1;
    if (mouse_boost[i] > 0 && (frame_no & 1))
        steps = 2;
    if (level >= 4 && (frame_no % 3) == 0)
        steps = 2;
    for (s = 0; s < steps; s++) {
        dx = mouse_dx[i];
        dy = mouse_dy[i];
        if (dx != 0 && !blocked(mouse_x[i] + dx, mouse_y[i], 12, 8))
            mouse_x[i] += dx;
        else if (dx != 0)
            mouse_dx[i] = -dx;
        if (dy != 0 && !blocked(mouse_x[i], mouse_y[i] + dy, 12, 8))
            mouse_y[i] += dy;
        else if (dy != 0)
            mouse_dy[i] = -dy;
    }
}

/* devolve 1 quando o 5o rato aparece (fim de jogo) */
static int update_game(int input, int fire_edge)
{
    int i, dx = 0, dy = 0;

    if (trap_cooldown > 0)
        trap_cooldown--;
    for (i = 0; i < 3; i++)
        if (trap_on[i] && trap_arm[i] > 0)
            trap_arm[i]--;

    /* Tom: 8 direcoes (diagonais combinando os eixos) */
    if (stun > 0) {
        stun--;
    } else {
        if (input & MOVE_LEFT) dx = -1;
        if (input & MOVE_RIGHT) dx = 1;
        if (input & MOVE_UP) dy = -1;
        if (input & MOVE_DOWN) dy = 1;
        if (dx != 0 || dy != 0) {
            facing_x = dx;
            facing_y = dy;
        }
        if (dx != 0) {
            int step = dy != 0 ? 1 : 2;
            if (!blocked(tom_x + dx * step, tom_y, 12, 12))
                tom_x += dx * step;
            else if (!blocked(tom_x + dx, tom_y, 12, 12))
                tom_x += dx;
        }
        if (dy != 0) {
            int step = dx != 0 ? 1 : 2;
            if (!blocked(tom_x, tom_y + dy * step, 12, 12))
                tom_y += dy * step;
            else if (!blocked(tom_x, tom_y + dy, 12, 12))
                tom_y += dy;
        }
        if (fire_edge)
            place_trap();
    }

    for (i = 0; i < 5; i++)
        if (mouse_on[i])
            update_mouse(i);

    /* Tom come o rato encostando nele */
    if (stun <= 0)
        for (i = 0; i < 5; i++)
            if (mouse_on[i] &&
                boxes_overlap(tom_x + 1, tom_y + 1, 10, 10,
                              mouse_x[i] + 1, mouse_y[i] + 1, 10, 6))
                mouse_caught(i, 100, 1);

    /* ratoeiras armadas pegam ratos (e atordoam o Tom) */
    for (i = 0; i < 3; i++) {
        int j;
        if (!trap_on[i] || trap_arm[i] > 0)
            continue;
        for (j = 0; j < 5; j++)
            if (mouse_on[j] &&
                boxes_overlap(trap_x[i] + 2, trap_y[i], 8, 6,
                              mouse_x[j] + 2, mouse_y[j] + 1, 8, 6)) {
                remove_trap(i);
                mouse_caught(j, 150, 2);
                break;
            }
        if (trap_on[i] && stun <= 0 &&
            boxes_overlap(trap_x[i] + 2, trap_y[i], 8, 6,
                          tom_x + 2, tom_y + 6, 8, 6)) {
            remove_trap(i);
            stun = 45;
            sfx_start(4);
        }
    }

    /* queijo: isca que atrai os ratos */
    if (cheese_on) {
        if (boxes_overlap(tom_x, tom_y, 12, 12,
                          cheese_x, cheese_y, 12, 8)) {
            cheese_on = 0;
            cheese_in = 360 + (int)(rnd() & 127);
            repaint_box(cheese_x, cheese_y, 12, 8);
            add_score(50);
            sfx_start(5);
        } else {
            for (i = 0; i < 5; i++)
                if (mouse_on[i] &&
                    boxes_overlap(mouse_x[i], mouse_y[i], 12, 8,
                                  cheese_x, cheese_y, 12, 8)) {
                    cheese_on = 0;
                    cheese_in = 360 + (int)(rnd() & 127);
                    repaint_box(cheese_x, cheese_y, 12, 8);
                    mouse_boost[i] = 240;   /* rato veloz! */
                    sfx_start(3);
                    break;
                }
        }
    } else if (--cheese_in <= 0) {
        int tries;
        for (tries = 0; tries < 12; tries++) {
            cheese_x = 10 + (int)(rnd() % 100);
            cheese_y = 26 + (int)(rnd() % 140);
            if (!blocked(cheese_x, cheese_y, 12, 8)) {
                cheese_on = 1;
                break;
            }
        }
        if (!cheese_on)
            cheese_in = 60;
    }

    /* novos ratos saem das tocas; o 5o junto encerra a partida */
    if (--spawn_in <= 0) {
        spawn_mouse();
        spawn_in = spawn_interval();
        if (mice_alive >= 5)
            return 1;
        sfx_start(3);
    }
    mice_alive = count_mice();
    return 0;
}

static void play_game(void)
{
    int prev_input = 0xFFFF;
    unsigned int last_ticks = ticks;
    int i;

    score = 0;
    eaten = 0;
    level = 1;
    traps_active = 0;
    traps_placed = 0;
    trap_cooldown = 0;
    stun = 0;
    cheese_on = 0;
    cheese_in = 300;
    tom_x = 58;
    tom_y = 104;
    facing_x = 1;
    facing_y = 0;
    for (i = 0; i < 5; i++)
        mouse_on[i] = 0;
    for (i = 0; i < 3; i++)
        trap_on[i] = 0;
    rng_state = (unsigned int)(ticks * 7U + 12345U);
    spawn_mouse();                      /* primeiro rato */
    spawn_in = spawn_interval();
    game_state = 1;
    draw_scene();

    for (;;) {
        int input, dt, step, over = 0;
        unsigned int now = ticks;
        dt = (int)((now - last_ticks) / 12U);
        last_ticks = now;
        if (dt < 1) dt = 1;
        if (dt > 3) dt = 3;
        frame_no++;
        input = read_input();
        erase_entities();
        if (cheese_on)
            repaint_box(cheese_x, cheese_y, 12, 8);
        for (step = 0; step < dt && !over; step++) {
            int fire_edge = step == 0 &&
                ((input & MOVE_FIRE) && !(prev_input & MOVE_FIRE));
            over = update_game(input, fire_edge);
        }
        prev_input = input;
        draw_entities();
        draw_hud(0);
        sfx_tick(dt);
        frame_wait();
        if (over) {
            int k;
            game_state = 2;
            sfx_start(6);
            for (k = 0; k < 80; k++) {
                sfx_tick(1);
                frame_wait();
                frame_no++;
            }
            sound_off();
            return;
        }
    }
}

static void draw_title(void)
{
    int i;
    score = 0; eaten = 0; level = 1; mice_alive = 1;
    traps_active = 0; cheese_on = 0; stun = 0;
    for (i = 0; i < 3; i++)
        trap_on[i] = 0;
    for (i = 0; i < 5; i++)
        mouse_on[i] = 0;
    draw_scene();
    rect_fast(6, 34, 116, 92, COL_GREEN);
    rect_fast(6, 34, 116, 2, COL_RED);
    rect_fast(6, 124, 116, 2, COL_RED);
    draw_text_c(42, "TOM AND", COL_RED, 3);
    draw_text_c(40, "TOM AND", COL_YELLOW, 3);
    draw_text_c(60, "JERRY", COL_RED, 3);
    draw_text_c(58, "JERRY", COL_YELLOW, 3);
    tom_x = 30; tom_y = 82; facing_x = 1;
    mouse_on[0] = 1; mouse_x[0] = 82; mouse_y[0] = 86;
    mouse_dx[0] = 1;
    trap_on[0] = 1; trap_x[0] = 56; trap_y[0] = 88; trap_arm[0] = 0;
    traps_active = 1;
    draw_entities();
    mouse_on[0] = 0; trap_on[0] = 0; traps_active = 0;
    memset(save_on, 0, sizeof(save_on));
    draw_text_c(104, "COME OS RATOS", COL_BLUE, 1);
    draw_text_c(112, "5 JUNTOS: FIM DE JOGO", COL_RED, 1);
    rect_fast(6, 132, 116, 48, COL_BLUE);
    draw_text_c(138, "Q A O P: 8 DIRECOES", COL_GREEN, 1);
    draw_text_c(148, "ESPACO: RATOEIRA", COL_GREEN, 1);
    draw_text_c(158, "MARCELO COELHO SILVA", COL_YELLOW, 1);
    if (hi_score > 0) {
        draw_text(34, 168, "RECORDE", COL_GREEN, 1);
        draw_num(66, 168, hi_score, 5, COL_YELLOW);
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
    rect_fast(14, 58, 100, 76, COL_RED);
    rect_fast(16, 60, 96, 72, COL_BLUE);
    draw_text_c(68, "5 RATOS!", COL_RED, 2);
    draw_text_c(66, "5 RATOS!", COL_YELLOW, 2);
    draw_text(30, 90, "PONTOS", COL_GREEN, 1);
    draw_num(58, 90, score, 5, COL_YELLOW);
    draw_text(30, 100, "COMIDOS", COL_GREEN, 1);
    draw_num(62, 100, (unsigned int)eaten, 3, COL_YELLOW);
    draw_text(30, 110, "RECORDE", COL_GREEN, 1);
    draw_num(62, 110, hi_score, 5, COL_YELLOW);
    if (score >= hi_score && score > 0)
        draw_text_c(120, "NOVO RECORDE!", COL_RED, 1);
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
