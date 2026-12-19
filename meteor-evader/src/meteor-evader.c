/*
 * METEOR EVADER MC-1000 - conversao homebrew para o CCE MC-1000
 * -----------------------------------------------------------------
 * Recriacao ORIGINAL, escrita do zero em C (z88dk, alvo +mc1000),
 * inspirada apenas na descricao publica do cartucho norte-
 * americano PC-6001A de acao/desvio de meteoros. Nenhuma ROM,
 * codigo, arte ou som do original foi copiado; desenhos, regras,
 * sons e textos sao originais, feitos para o hardware do
 * MC-1000. Sequencia 13 do conjunto "Jogos PC 6001 - MC 1000".
 * Credito: Preparado pelo Dr. Marcelo Coelho Silva, advogado
 * OAB-ES 28266.
 *
 * A nave defende a base no rodape de uma chuva de meteoros que
 * caem em diagonal com rastro de fogo: desviar nos dois eixos e
 * atirar para cima. Meteoro grande aguenta 3 tiros, medio 2 e
 * pequeno 1 (e o pequeno e mais rapido). O ESCUDO absorve
 * batidas (25) e meteoros que atingem a base (10); a ENERGIA
 * alimenta o canhao (5 por tiro) e regenera sozinha. Capsulas
 * de reparo caem de alguns meteoros abatidos e restauram
 * escudo e energia. Cada onda tem uma cota de meteoros, mais
 * rapida e densa que a anterior; fechar a onda da bonus e
 * reparo parcial. Escudo zerado custa uma nave.
 *
 * Motor reaproveitado dos portes anteriores (Freeway/H.E.R.O./
 * Pitfall! MC-1000, provados no MAME4droid do Marcelo):
 *  - Modo de jogo do MC-1000: fita principal -subtype=gaming
 *    (TLOAD, origem 0x0100, entrada 0x0200), pagina de variaveis
 *    0x0100-0x01FF reinicializada na partida, placar espelhado em
 *    MC_SCOREA/MC_SCOREB (pontos/100) e IRQ da ROM NAO encadeada.
 *  - MC6847 em CG6: 128x192, 4 cores, VRAM em 0x8000, porta
 *    0x80 = 0x98 (CSS=0: verde/amarelo/azul/vermelho). CSS=0 e o
 *    certo aqui: azul e o espaco, vermelho os meteoros em chamas
 *    e o perigo, amarelo a nave, os tiros e o nucleo quente,
 *    verde o HUD, a base e as capsulas. O CSS=1
 *    (buff/ciano/magenta/laranja) tiraria o azul do espaco e o
 *    vermelho do perigo; o RG6 (256x192, 2 cores) tiraria a
 *    leitura por cor meteoro/nave/capsula, entao nao houve
 *    duvida real: CG6 direto, sem segunda imagem.
 *  - Desenho incremental com save-under: fundo (espaco, estrelas
 *    e base) desenhado uma vez; a cada quadro so as entidades
 *    sao apagadas (bytes sob cada sprite restaurados, ordem
 *    inversa) e redesenhadas (salvando o fundo de todas antes
 *    de desenhar qualquer uma). Nada de apagar a tela toda.
 *  - AY-3-8910 direto, reg7 reescrito a cada varredura da matriz.
 *  - Joystick 1 em paralelo a linha Y1 (sobe=I, desce=Q,
 *    esquerda=Y, direita=1, fogo=9). Quem comeca escolhe o modo:
 *    fogo = joystick; M/espaco = teclado (O/P lados, Q sobe,
 *    A desce, M/espaco atira).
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
    {'A', {2,5,7,5,5}}, {'B', {6,5,6,5,6}},
    {'J', {7,1,1,5,2}}, {'K', {5,5,6,5,5}},
    {'W', {5,5,7,7,5}}, {'X', {5,5,2,5,5}}, {'Z', {7,1,2,4,7}}, {'C', {3,4,4,4,3}},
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
    char buf[8];
    int i;
    for (i = digits - 1; i >= 0; i--) {
        buf[i] = (char)('0' + value % 10);
        value /= 10;
    }
    buf[digits] = 0;
    draw_text(x, y, buf, c, 1);
}


/* ---------------- sprites originais (mascara+dados) ------- */
static const unsigned char spr_ship[] = { 0x00,0x00,0x3C,0x14,0x00,0x00,0x00,0x00,0xFF,0x41,0x00,0x00,0x00,0x00,0xFF,0x41,0x00,0x00,0x03,0x01,0xFF,0x00,0xC0,0x40,0x0F,0x05,0xFF,0x3D,0xC0,0x40,0x3F,0x15,0xFF,0x00,0xFC,0x54,0xFF,0x54,0xFF,0x55,0xFF,0x15,0xFF,0x45,0xFF,0x00,0xFF,0x51,0xF0,0x50,0xFF,0x55,0x0F,0x05,0xC0,0xC0,0x3C,0x14,0x03,0x03 }; /* 12x10 wb=3 */
static const unsigned char spr_met_big1[] = { 0x00,0x00,0xFF,0xFF,0x00,0x00,0x0F,0x0F,0xFF,0x55,0xF0,0xF0,0x3F,0x37,0xFF,0xFF,0xFC,0xDC,0x3F,0x3F,0xFF,0xC3,0xFC,0xFC,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xDF,0xFF,0xFF,0xFF,0xF7,0xFF,0xFF,0xFF,0xD7,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xCF,0x3F,0x3F,0xFF,0xFF,0xFC,0xFC,0x3F,0x1F,0xFF,0xFF,0xFC,0xF4,0x0F,0x0F,0xFF,0x55,0xF0,0xF0,0x00,0x00,0xFF,0xFF,0x00,0x00 }; /* 12x12 wb=3 */
static const unsigned char spr_met_big2[] = { 0x03,0x03,0xFF,0xFF,0xC0,0xC0,0x0F,0x0F,0xFF,0xFF,0xF0,0x70,0x3F,0x3C,0xFF,0x3F,0xFC,0xFC,0x3F,0x3F,0xFF,0xFD,0xFC,0x7C,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xF7,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xF0,0xFF,0xFF,0xFF,0xDF,0xFF,0xFF,0xFF,0xF7,0xFF,0xFF,0xFF,0x5F,0xFF,0xFF,0x3F,0x3F,0xFF,0xFF,0xFC,0xFC,0x0F,0x0D,0xFF,0xFF,0xF0,0x70,0x03,0x03,0xFF,0xFF,0xC0,0xC0 }; /* 12x12 wb=3 */
static const unsigned char spr_met_med1[] = { 0x0F,0x0F,0xF0,0xF0,0x3F,0x35,0xFC,0xFC,0xFF,0xFF,0xFF,0xF3,0xFF,0xFF,0xFF,0xFF,0xFF,0xDF,0xFF,0xF7,0xFF,0xFD,0xFF,0x7F,0x3F,0x3F,0xFC,0xFC,0x0F,0x0F,0xF0,0xF0 }; /* 8x8 wb=2 */
static const unsigned char spr_met_med2[] = { 0x0F,0x0F,0xF0,0xF0,0x3F,0x3F,0xFC,0xDC,0xFF,0xCF,0xFF,0xFF,0xFF,0xFF,0xFF,0x5F,0xFF,0xFF,0xFF,0xFF,0xFF,0xDF,0xFF,0xF3,0x3F,0x3D,0xFC,0x7C,0x0F,0x0F,0xF0,0xF0 }; /* 8x8 wb=2 */
static const unsigned char spr_met_small[] = { 0x3F,0x3F,0xC0,0xC0,0xFF,0xD7,0xF0,0xF0,0xFF,0xFF,0xF0,0xF0,0xFF,0xFF,0xF0,0x70,0x3F,0x3F,0xC0,0xC0,0x0F,0x0F,0x00,0x00 }; /* 6x6 wb=2 */
static const unsigned char spr_capsule[] = { 0x0F,0x00,0xF0,0x00,0x3F,0x05,0xFC,0x50,0xFF,0x10,0xFF,0x04,0xFF,0x11,0xFF,0x44,0xFF,0x11,0xFF,0x44,0xFF,0x10,0xFF,0x04,0x3F,0x05,0xFC,0x50,0x0F,0x00,0xF0,0x00 }; /* 8x8 wb=2 */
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
 * Canal A: efeitos. Ruido no canal C: explosao/motor.
 * Mixer 0x5C: IOA saida (bit6=1), IOB entrada (bit7=0), tom A
 * ligado, tons B/C desligados, ruido so no C. A varredura da
 * matriz reescreve este mesmo valor no reg7. */
#define AY_MIXER 0x5C

static int sfx_frames;
static int sfx_kind; /*1 tiro 2 capsula 3 abatido 4 morte 5 impacto 6 explosao 7 onda/extra*/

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
        ay_tone(0, 60 + sfx_frames * 18, 10);          /* tiro */
    } else if (sfx_kind == 2) {
        ay_tone(0, 191 - ((36 - sfx_frames) / 9) * 32, 11);
    } else if (sfx_kind == 3) {
        ay_tone(0, 300 - sfx_frames * 8, 11);          /* meteoro abatido */
    } else if (sfx_kind == 4) {
        ay_tone(0, 100 + (40 - sfx_frames) * 14, 12);  /* nave perdida */
    } else if (sfx_kind == 5) {
        ay_tone(0, 700, 12);                           /* impacto */
    } else if (sfx_kind == 6) {
        ay_noise(8, 12);                               /* explosao */
        ay_tone(0, 400, 6);
    } else {
        ay_tone(0, 255 - ((60 - sfx_frames) / 12) * 40, 11);
    }
}


/* ---------------- estado exposto (smoke test le pelo .map) ------- */
int ship_x, ship_y;             /* canto superior esquerdo da nave */
unsigned int score;
int lives;
int wave;
int shield;                     /* 0..100 */
int energy;                     /* 0..100, tiro consome e regenera */
int kills_count;
int passed_count;               /* meteoros que atingiram a base */
int hits_taken;
int deaths_count;
int shots_fired;
int capsules_taken;
int meteors_alive;
int wave_left;                  /* meteoros ainda por nascer na onda */
int invuln;
int met_x[10], met_y[10], met_on[10], met_size[10], met_hp[10];
int cap_on, cap_x, cap_y;

static unsigned int hi_score;
static int frame_no;
static int fire_cool;
static int spawn_timer;
static int death_timer;
static int banner_timer;
static int base_flash;
static int moving;
static int next_extra;
static unsigned int rng_state;
int met_fx[10], met_fy[10], met_vx[10], met_vy[10]; /* *16 */
static int bul_x[6], bul_y[6], bul_on[6];
static int star_x[36], star_y[36];
static int hud_score, hud_lives, hud_wave, hud_shield, hud_energy,
           hud_left;

#define PLAY_TOP 26
#define NMET 10
#define NBUL 6
#define SHIP_W 12
#define SHIP_H 10

/* save-under: 0 nave, 1-10 meteoros (com rastro), 11-16 tiros,
 * 17 capsula. Salva TODOS antes de desenhar qualquer um (fundo
 * limpo) e restaura na ordem inversa ao apagar. */
#define NSAVE 18
static unsigned char buf_ship[80], buf_met[1000], buf_bul[72],
                     buf_cap[24];
static unsigned char *save_buf[NSAVE] = {
    buf_ship,
    buf_met, buf_met + 100, buf_met + 200, buf_met + 300,
    buf_met + 400, buf_met + 500, buf_met + 600, buf_met + 700,
    buf_met + 800, buf_met + 900,
    buf_bul, buf_bul + 12, buf_bul + 24, buf_bul + 36,
    buf_bul + 48, buf_bul + 60,
    buf_cap
};
static unsigned char save_bx[NSAVE], save_y[NSAVE], save_bw[NSAVE],
                     save_h[NSAVE], save_on[NSAVE];

static void save_under(int slot, int x, int y, int bw, int h)
{
    int bx = x >> 2, r;
    unsigned char *dst = save_buf[slot];
    const unsigned char *src;
    if (bx < 0) bx = 0;
    if (bx > 32 - bw) bx = 32 - bw;
    if (y < 0) y = 0;
    if (y > 192 - h) y = 192 - h;
    save_bx[slot] = (unsigned char)bx;
    save_y[slot] = (unsigned char)y;
    save_bw[slot] = (unsigned char)bw;
    save_h[slot] = (unsigned char)h;
    save_on[slot] = 1;
    src = (const unsigned char *)(0x8000 + y * 32 + bx);
    for (r = 0; r < h; r++, src += 32, dst += bw)
        memcpy(dst, src, bw);
}

static void restore_under(int slot)
{
    int r;
    unsigned char *dst;
    const unsigned char *src = save_buf[slot];
    if (!save_on[slot])
        return;
    save_on[slot] = 0;
    dst = (unsigned char *)(0x8000 + save_y[slot] * 32 +
                            save_bx[slot]);
    for (r = 0; r < save_h[slot]; r++, dst += 32, src += save_bw[slot])
        memcpy(dst, src, save_bw[slot]);
}

static void erase_entities(void)
{
    int i;
    for (i = NSAVE - 1; i >= 0; i--)
        restore_under(i);
}

static unsigned int rnd(void)
{
    rng_state = rng_state * 25173U + 13849U;
    return (rng_state >> 8) & 0xFF;
}

#define MC_SCOREA  ((volatile unsigned char *)0x0123)
#define MC_SCOREB  ((volatile unsigned char *)0x0124)

static void mirror_score(void)
{
    unsigned int s = score / 100;
    *MC_SCOREA = (unsigned char)(s & 0xFF);
    *MC_SCOREB = (unsigned char)((s >> 8) & 0xFF);
}

static void add_score(int points)
{
    score += (unsigned int)points;
    if ((int)score >= next_extra) {
        next_extra += 8000;
        if (lives < 9)
            lives++;
        sfx_start(7);
    }
    mirror_score();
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

static int met_dim(int size)
{
    if (size == 3) return 12;
    if (size == 2) return 8;
    return 6;
}

/* ---------------- fundo: espaco azul, estrelas, base ------------ */
static void init_stars(void)
{
    int i;
    for (i = 0; i < 36; i++) {
        star_x[i] = (int)rnd() & 127;
        star_y[i] = PLAY_TOP + ((int)rnd() % 158);
    }
}

static void draw_stars(void)
{
    int i;
    for (i = 0; i < 36; i++)
        plot(star_x[i], star_y[i],
             (i & 3) == 0 ? COL_YELLOW : COL_GREEN);
}

static void draw_base(void)
{
    int i;
    rect_fast(0, 188, 128, 4, base_flash > 0 ? COL_RED : COL_GREEN);
    for (i = 0; i < 8; i++)
        rect_fast(4 + i * 16, 185, 6, 3, COL_YELLOW);
}

static void draw_background(void)
{
    rect_fast(0, 0, 128, 192, COL_BLUE);
    rect_fast(0, 0, 128, 24, COL_GREEN);
    rect_fast(0, 24, 128, 2, COL_YELLOW);
    draw_text(2, 2, "PONTOS", COL_BLUE, 1);
    draw_text(66, 2, "ONDA", COL_BLUE, 1);
    draw_text(2, 10, "ESC", COL_BLUE, 1);
    draw_text(52, 10, "ENE", COL_BLUE, 1);
    draw_text(98, 10, "REST", COL_BLUE, 1);
    draw_text(2, 17, "RECORDE", COL_BLUE, 1);
    hud_score = -1; hud_lives = -1; hud_wave = -1;
    hud_shield = -1; hud_energy = -1; hud_left = -1;
    draw_stars();
    draw_base();
}

static void draw_bar(int x, int y, int value, unsigned char c)
{
    int w = value * 30 / 100;
    rect_fast(x, y, 30, 5, COL_BLUE);
    if (w > 0)
        rect_fast(x, y, w, 5, c);
}

static void draw_hud(void)
{
    int i, left;
    if (hud_score != (int)score) {
        hud_score = (int)score;
        rect_fast(28, 2, 26, 5, COL_GREEN);
        draw_num(28, 2, score, 6, COL_YELLOW);
        rect_fast(32, 17, 26, 5, COL_GREEN);
        draw_num(32, 17, hi_score, 6, COL_BLUE);
    }
    if (hud_wave != wave) {
        hud_wave = wave;
        rect_fast(84, 2, 10, 5, COL_GREEN);
        draw_num(84, 2, (unsigned int)wave, 2, COL_YELLOW);
    }
    if (hud_lives != lives) {
        hud_lives = lives;
        rect_fast(100, 1, 27, 7, COL_GREEN);
        for (i = 0; i < lives && i < 5; i++)
            rect_fast(100 + i * 5, 3, 3, 3, COL_RED);
    }
    if (hud_shield != shield) {
        hud_shield = shield;
        draw_bar(16, 10, shield,
                 shield > 30 ? COL_YELLOW : COL_RED);
    }
    if (hud_energy != energy) {
        hud_energy = energy;
        draw_bar(66, 10, energy, COL_BLUE);
        rect_fast(66, 10, energy * 30 / 100, 1, COL_YELLOW);
    }
    left = wave_left + meteors_alive;
    if (hud_left != left) {
        hud_left = left;
        rect_fast(114, 10, 14, 5, COL_GREEN);
        draw_num(114, 10, (unsigned int)left, 2, COL_YELLOW);
    }
}

/* ---------------- desenho das entidades ------------------------- */
static void draw_entities(void)
{
    int i, dim, cx, t, blink;
    /* salva o fundo de todos antes de desenhar qualquer um */
    if (cap_on)
        save_under(17, cap_x, cap_y, 3, 8);
    for (i = 0; i < NMET; i++)
        if (met_on[i])
            save_under(1 + i, met_x[i] - 4, met_y[i] - 8, 5,
                       met_dim(met_size[i]) + 8);
    for (i = 0; i < NBUL; i++)
        if (bul_on[i])
            save_under(11 + i, bul_x[i] - 1, bul_y[i] - 1, 2, 6);
    save_under(0, ship_x - 3, ship_y - 3, 5, 16);

    if (cap_on)
        blit_sprite(cap_x, cap_y, 2, 8, spr_capsule, 0);
    for (i = 0; i < NMET; i++) {
        int alt;
        if (!met_on[i])
            continue;
        dim = met_dim(met_size[i]);
        cx = met_x[i] + dim / 2;
        /* rastro de fogo atras do meteoro (para cima) */
        for (t = 1; t <= 3; t++)
            plot(cx - (met_vx[i] * t) / 6, met_y[i] - t * 2,
                 ((frame_no >> 1) ^ t) & 1 ? COL_RED : COL_YELLOW);
        alt = ((frame_no >> 3) ^ i) & 1;
        if (met_size[i] == 3)
            blit_sprite(met_x[i], met_y[i], 3, 12,
                        alt ? spr_met_big2 : spr_met_big1, 0);
        else if (met_size[i] == 2)
            blit_sprite(met_x[i], met_y[i], 2, 8,
                        alt ? spr_met_med2 : spr_met_med1, 0);
        else
            blit_sprite(met_x[i], met_y[i], 2, 6,
                        spr_met_small, 0);
        if (met_hp[i] < met_size[i])    /* ja rachado pelo tiro */
            plot(cx, met_y[i] + dim / 2, COL_YELLOW);
    }
    for (i = 0; i < NBUL; i++)
        if (bul_on[i])
            rect_fast(bul_x[i], bul_y[i], 2, 4, COL_YELLOW);
    blink = invuln > 0 && ((frame_no >> 2) & 1);
    if (death_timer == 0 && !blink) {
        if (invuln > 0) {               /* anel do escudo */
            plot(ship_x - 2, ship_y - 2, COL_GREEN);
            plot(ship_x + 13, ship_y - 2, COL_GREEN);
            plot(ship_x - 2, ship_y + 11, COL_GREEN);
            plot(ship_x + 13, ship_y + 11, COL_GREEN);
            rect_fast(ship_x + 2, ship_y - 2, 8, 1, COL_GREEN);
        }
        blit_sprite(ship_x, ship_y, 3, SHIP_H, spr_ship, 0);
        if (moving || (frame_no & 2))
            rect_fast(ship_x + 5, ship_y + SHIP_H, 2,
                      (frame_no & 2) ? 3 : 2,
                      (frame_no & 2) ? COL_RED : COL_YELLOW);
    }
}

/* ---------------- mundo: chuva de meteoros ---------------------- */
static void spawn_meteor(void)
{
    int i, roll;
    for (i = 0; i < NMET; i++) {
        if (met_on[i])
            continue;
        roll = (int)rnd() % 100;
        met_size[i] = roll < 22 ? 3 : roll < 58 ? 2 : 1;
        met_hp[i] = met_size[i];
        met_fx[i] = (2 + ((int)rnd() % 112)) * 16;
        met_fy[i] = PLAY_TOP * 16;
        met_vx[i] = ((int)rnd() % 21) - 10;
        met_vy[i] = 16 + wave * 3 + ((int)rnd() % 14) +
                    (met_size[i] == 1 ? 8 : 0);
        if (met_vy[i] > 52) met_vy[i] = 52;
        met_x[i] = met_fx[i] >> 4;
        met_y[i] = met_fy[i] >> 4;
        met_on[i] = 1;
        return;
    }
}

static void start_wave(void)
{
    wave_left = 10 + wave * 4;
    spawn_timer = 36;
    banner_timer = 70;
}

static void damage_shield(int amount)
{
    shield -= amount;
    if (shield <= 0 && death_timer == 0) {
        shield = 0;
        deaths_count++;
        death_timer = 42;
        moving = 0;
        sfx_start(4);
    }
}

static void kill_meteor(int j, int by_shot)
{
    met_on[j] = 0;
    if (!by_shot)
        return;
    kills_count++;
    add_score(met_size[j] == 3 ? 150 :
              met_size[j] == 2 ? 100 : 50);
    sfx_start(met_size[j] == 3 ? 6 : 3);
    if (!cap_on && (int)rnd() < 34) {   /* capsula de reparo */
        cap_on = 1;
        cap_x = met_x[j];
        cap_y = met_y[j];
        if (cap_x > 120) cap_x = 120;
    }
}

static void update_world(int input)
{
    int i, j, dim, interval;
    moving = 0;
    if (base_flash > 0) {
        base_flash--;
        if (base_flash == 0)
            draw_base();
    }
    if (death_timer > 0) {
        death_timer--;
        if (death_timer == 0) {
            lives--;
            if (lives > 0) {
                for (i = 0; i < NMET; i++) met_on[i] = 0;
                for (i = 0; i < NBUL; i++) bul_on[i] = 0;
                ship_x = 58; ship_y = 164;
                shield = 100; energy = 100; invuln = 120;
                spawn_timer = 50;
            }
        }
    } else {
        /* nave livre nos dois eixos: desviar e metade do jogo */
        if (input & MOVE_LEFT)  { ship_x -= 2; moving = 1; }
        if (input & MOVE_RIGHT) { ship_x += 2; moving = 1; }
        if (input & MOVE_UP)    { ship_y -= 2; moving = 1; }
        if (input & MOVE_DOWN)  { ship_y += 2; moving = 1; }
        if (ship_x < 1) ship_x = 1;
        if (ship_x > 115) ship_x = 115;
        if (ship_y < PLAY_TOP + 2) ship_y = PLAY_TOP + 2;
        if (ship_y > 174) ship_y = 174;
        /* energia regenera; cada tiro custa 5 */
        if ((frame_no & 1) == 0 && energy < 100)
            energy++;
        if (fire_cool > 0) fire_cool--;
        if ((input & MOVE_FIRE) && fire_cool == 0 && energy >= 5) {
            for (i = 0; i < NBUL; i++)
                if (!bul_on[i]) {
                    bul_on[i] = 1;
                    bul_x[i] = ship_x + 5;
                    bul_y[i] = ship_y - 5;
                    energy -= 5;
                    shots_fired++;
                    fire_cool = 7;
                    sfx_start(1);
                    break;
                }
        }
    }
    if (invuln > 0) invuln--;

    /* nascimento dos meteoros da onda */
    if (wave_left > 0 && death_timer == 0) {
        if (spawn_timer > 0)
            spawn_timer--;
        else {
            spawn_meteor();
            wave_left--;
            interval = 46 - wave * 4;
            if (interval < 13) interval = 13;
            spawn_timer = interval + ((int)rnd() % 12);
        }
    }
    /* meteoros caem em diagonal, ricocheteiam nas laterais */
    for (i = 0; i < NMET; i++) {
        if (!met_on[i])
            continue;
        dim = met_dim(met_size[i]);
        met_fx[i] += met_vx[i];
        met_fy[i] += met_vy[i];
        if (met_fx[i] < 0) {
            met_fx[i] = 0;
            met_vx[i] = -met_vx[i];
        }
        if (met_fx[i] > (128 - dim) * 16) {
            met_fx[i] = (128 - dim) * 16;
            met_vx[i] = -met_vx[i];
        }
        met_x[i] = met_fx[i] >> 4;
        met_y[i] = met_fy[i] >> 4;
        if (met_y[i] > 186 - dim) {     /* atingiu a base */
            met_on[i] = 0;
            passed_count++;
            base_flash = 12;
            draw_base();
            sfx_start(5);
            damage_shield(10);
        }
    }
    /* capsula desce devagar */
    if (cap_on) {
        if ((frame_no & 1) == 0)
            cap_y++;
        if (cap_y > 182)
            cap_on = 0;
        else if (death_timer == 0 &&
                 boxes_overlap(ship_x, ship_y, SHIP_W, SHIP_H,
                               cap_x, cap_y, 8, 8)) {
            cap_on = 0;
            capsules_taken++;
            shield += 35;
            if (shield > 100) shield = 100;
            energy += 60;
            if (energy > 100) energy = 100;
            add_score(100);
            sfx_start(2);
        }
    }
    /* tiros sobem */
    for (i = 0; i < NBUL; i++) {
        if (!bul_on[i])
            continue;
        bul_y[i] -= 6;
        if (bul_y[i] < PLAY_TOP)
            bul_on[i] = 0;
    }
    /* tiro x meteoro: grande aguenta 3, medio 2, pequeno 1 */
    for (i = 0; i < NBUL; i++) {
        if (!bul_on[i])
            continue;
        for (j = 0; j < NMET; j++) {
            if (!met_on[j])
                continue;
            dim = met_dim(met_size[j]);
            if (boxes_overlap(bul_x[i], bul_y[i], 2, 4,
                              met_x[j], met_y[j], dim, dim)) {
                bul_on[i] = 0;
                met_hp[j]--;
                if (met_hp[j] <= 0)
                    kill_meteor(j, 1);
                else
                    sfx_start(5);
                break;
            }
        }
    }
    /* nave x meteoro: o escudo absorve, com invulnerabilidade */
    if (death_timer == 0 && invuln == 0) {
        for (i = 0; i < NMET; i++) {
            if (!met_on[i])
                continue;
            dim = met_dim(met_size[i]);
            if (boxes_overlap(ship_x + 2, ship_y + 1,
                              SHIP_W - 4, SHIP_H - 2,
                              met_x[i] + 1, met_y[i] + 1,
                              dim - 2, dim - 2)) {
                kill_meteor(i, 0);
                hits_taken++;
                invuln = 90;
                sfx_start(6);
                damage_shield(25);
                break;
            }
        }
    }
    /* reconta vivos e fecha a onda */
    meteors_alive = 0;
    for (i = 0; i < NMET; i++)
        if (met_on[i])
            meteors_alive++;
    if (wave_left == 0 && meteors_alive == 0 &&
        death_timer == 0 && lives > 0) {
        add_score(200 + wave * 50);
        shield += 20;
        if (shield > 100) shield = 100;
        wave++;
        sfx_start(7);
        start_wave();
    }
}

static void draw_banner(void)
{
    if (banner_timer > 0) {
        banner_timer--;
        if (banner_timer == 0) {
            rect_fast(24, 84, 80, 18, COL_BLUE);
            draw_stars();
        } else if (banner_timer == 69) {
            rect_fast(24, 84, 80, 18, COL_GREEN);
            draw_text(34, 88, "ONDA", COL_BLUE, 2);
            draw_num(72, 88, (unsigned int)wave, 2, COL_YELLOW);
            draw_text_c(97, "CHUVA DE METEOROS", COL_YELLOW, 1);
        }
    }
}

static void draw_explosion(void)
{
    int r;
    if (death_timer == 0)
        return;
    r = (42 - death_timer) / 3;
    if (r > 12) r = 12;
    rect_fast(ship_x + 6 - r, ship_y + 4, r * 2, 2, COL_RED);
    rect_fast(ship_x + 5, ship_y + 5 - r, 2, r * 2, COL_YELLOW);
    rect_fast(ship_x + 6 - r, ship_y + 5 - r, 3, 3, COL_YELLOW);
    rect_fast(ship_x + 4 + r, ship_y + 3 + r, 3, 3, COL_RED);
}

static int play_game(void)
{
    int i, input, dt, step;
    unsigned int prev_ticks;
    score = 0;
    lives = 3;
    wave = 1;
    shield = 100;
    energy = 100;
    next_extra = 8000;
    kills_count = 0;
    passed_count = 0;
    hits_taken = 0;
    deaths_count = 0;
    shots_fired = 0;
    capsules_taken = 0;
    meteors_alive = 0;
    cap_on = 0;
    death_timer = 0;
    base_flash = 0;
    fire_cool = 0;
    invuln = 60;
    moving = 0;
    ship_x = 58;
    ship_y = 164;
    rng_state ^= ticks + 0x4D45U;
    for (i = 0; i < NMET; i++) met_on[i] = 0;
    for (i = 0; i < NBUL; i++) bul_on[i] = 0;
    for (i = 0; i < NSAVE; i++) save_on[i] = 0;
    mirror_score();
    start_wave();
    init_stars();
    draw_background();
    draw_hud();
    draw_entities();
    prev_ticks = ticks;
    while (lives > 0) {
        input = read_input();
        frame_wait();
        dt = (int)(ticks - prev_ticks) / 12;
        prev_ticks = ticks;
        if (dt < 1) dt = 1;
        if (dt > 3) dt = 3;
        erase_entities();
        if (death_timer > 0) {
            rect_fast(ship_x - 8, ship_y - 9, 28, 28, COL_BLUE);
            draw_stars();
            draw_base();
        }
        for (step = 0; step < dt; step++) {
            frame_no++;
            update_world(input);
            if (lives <= 0)
                break;
        }
        draw_hud();
        draw_banner();
        draw_entities();
        draw_explosion();
        sfx_tick(dt);
        if (sfx_frames <= 0)
            ay_noise(24, moving ? 4 : 0);
    }
    sound_off();
    return 0;
}

/* ---------------- titulo e fim de jogo -------------------------- */
static void draw_title(void)
{
    score = 0; lives = 3; wave = 1; shield = 100; energy = 100;
    wave_left = 14; meteors_alive = 0;
    cap_on = 0; death_timer = 0; invuln = 0; moving = 0;
    ship_x = 58; ship_y = 150;
    init_stars();
    draw_background();
    draw_hud();
    draw_text_c(34, "METEOR", COL_RED, 3);
    draw_text_c(32, "METEOR", COL_YELLOW, 3);
    draw_text_c(50, "EVADER", COL_RED, 3);
    draw_text_c(48, "EVADER", COL_YELLOW, 3);
    draw_text_c(68, "MC-1000", COL_GREEN, 2);
    blit_sprite(14, 92, 3, 12, spr_met_big1, 0);
    blit_sprite(56, 84, 2, 8, spr_met_med1, 0);
    blit_sprite(96, 96, 2, 6, spr_met_small, 0);
    blit_sprite(104, 78, 3, 12, spr_met_big2, 0);
    blit_sprite(28, 112, 2, 8, spr_capsule, 0);
    draw_entities();
    draw_text_c(168, "DESVIE E ATIRE NOS METEOROS", COL_YELLOW, 1);
    draw_text_c(176, "ESCUDO E ENERGIA SAO A VIDA", COL_GREEN, 1);
    if (hi_score > 0) {
        draw_text(34, 130, "RECORDE", COL_GREEN, 1);
        draw_num(66, 130, hi_score, 6, COL_YELLOW);
    }
}

static void title_screen(void)
{
    int i, input, prev = 0xFFFF;
    for (i = 0; i < NMET; i++) met_on[i] = 0;
    for (i = 0; i < NBUL; i++) bul_on[i] = 0;
    for (i = 0; i < NSAVE; i++) save_on[i] = 0;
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
            rect_fast(8, 184, 112, 5, COL_BLUE);
            draw_base();
            if ((frame_no >> 4) & 1)
                draw_text_c(184, "M TECLADO - FOGO JOYSTICK",
                            COL_YELLOW, 1);
        }
    }
}

static void game_over_screen(void)
{
    int input, prev = 0xFFFF;
    rect_fast(14, 52, 100, 92, COL_GREEN);
    rect_fast(16, 54, 96, 88, COL_BLUE);
    draw_text_c(64, "FIM DE JOGO", COL_RED, 2);
    draw_text_c(62, "FIM DE JOGO", COL_YELLOW, 2);
    draw_text(28, 86, "PONTOS", COL_GREEN, 1);
    draw_num(58, 86, score, 6, COL_YELLOW);
    draw_text(28, 96, "ONDA", COL_GREEN, 1);
    draw_num(58, 96, (unsigned int)wave, 2, COL_YELLOW);
    draw_text(28, 106, "ABATIDOS", COL_GREEN, 1);
    draw_num(66, 106, (unsigned int)kills_count, 3, COL_YELLOW);
    draw_text(28, 116, "RECORDE", COL_GREEN, 1);
    draw_num(62, 116, hi_score, 6, COL_YELLOW);
    if (score >= hi_score && score > 0)
        draw_text_c(128, "NOVO RECORDE!", COL_RED, 1);
    draw_text_c(136, "FOGO VOLTA", COL_GREEN, 1);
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
#define MC_SCOREA2 ((volatile unsigned char *)0x0123)
#define MC_SCOREB2 ((volatile unsigned char *)0x0124)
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
    *MC_SCOREA2 = 0;
    *MC_SCOREB2 = 0;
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
    rng_state = 0xBEEFU;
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
