/*
 * STEAL ALIEN MC-1000 - conversao homebrew para o CCE MC-1000
 * ----------------------------------------------------------------
 * Recriacao ORIGINAL, escrita do zero em C (z88dk, alvo +mc1000),
 * das regras publicamente descritas de Steal Alien (AX-2, ASCII,
 * 1982, NEC PC-6001 Mode 1): roubar o ouro do banco alienigena
 * evitando a captura, cavando buracos no piso onde os aliens
 * ficam presos. Cofre de cinco andares ligados por escadas, seis
 * sacos de ouro por nivel, porta do banco no topo que so abre
 * com todo o ouro, relogio do alarme e aliens que perseguem o
 * ladrao inclusive pelas escadas. Nenhuma ROM foi baixada e
 * nenhum codigo, desenho ou som do original foi copiado: cofres,
 * sprites e sons sao originais, feitos para o hardware do
 * MC-1000. Sequencia 07 do conjunto "Jogos PC 6001 - MC 1000".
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
 *    certo para o cofre noturno: azul do interior do banco,
 *    verde dos aliens e das escadas/cofres, amarelo do ouro e
 *    dos pisos, vermelho do ladrao, da porta e do alarme. O
 *    CSS=1 (buff/ciano/magenta/laranja) tiraria o verde dos
 *    aliens e o azul da noite, as cores que identificam cada
 *    elemento de relance.
 *  - Desenho incremental: cena desenhada uma vez por nivel;
 *    dentro dele so as entidades que mudam sao apagadas
 *    (save-under) e redesenhadas; buracos e ouro repintam so o
 *    pedaco de piso afetado.
 *  - AY-3-8910 direto, reg7 reescrito a cada varredura da matriz.
 *  - Joystick 1 em paralelo a linha Y1 (sobe=I, desce=Q,
 *    esquerda=Y, direita=1, fogo=9). Quem comeca escolhe o modo:
 *    fogo = joystick (Q desce); M/espaco = teclado (Q sobe,
 *    A desce, O/P lados, M/espaco cava buraco). Sem isso Q
 *    geraria sobe+desce e cancelaria.
 *  - IRQ propria de 368 Hz so contando ticks; movimento
 *    compensado por dt (passos por quadro).
 *
 * Controles: O/P ou joystick correr; Q/I/cima sobre a escada
 * sobe, A/baixo desce (O/P no nivel de um piso sai da escada);
 * fogo (M/espaco ou botao) cava um buraco no piso a frente.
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
#define HERO_W      10
#define HERO_H      14
#define NFLOOR      5
#define NLAYOUT     3
#define NGOLD       6
#define NALIEN      5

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
    {'W', {5,5,7,7,5}}, {'X', {5,5,2,5,5}}, {'Z', {7,1,2,4,7}},
    {'/', {1,1,2,4,4}},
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


/* sprites originais (mascara+dados, 2bpp CG6) */
static const unsigned char spr_thief1[] = { 0x00,0x00,0xFF,0x00,0x00,0x00,0x03,0x00,0xFF,0x00,0xC0,0x00,0x03,0x01,0xFF,0x55,0xC0,0x40,0x03,0x01,0xFF,0xAA,0xC0,0x40,0x00,0x00,0xFF,0x55,0x00,0x00,0x0F,0x0F,0xFF,0xFF,0xF0,0xF0,0x3F,0x1F,0xFF,0xFF,0xFC,0xF4,0x3F,0x1F,0xFF,0x55,0xF0,0xF0,0x0F,0x0F,0xFF,0xFF,0xF0,0xF0,0x03,0x01,0xC3,0x41,0xC0,0x40,0x03,0x01,0xC3,0x41,0xC0,0x40,0x0F,0x05,0x00,0x00,0xF0,0x50,0x0F,0x00,0x00,0x00,0x0F,0x00,0x3F,0x00,0x00,0x00,0x0F,0x00 }; /* 12x14 wb=3 */
static const unsigned char spr_thief2[] = { 0x00,0x00,0xFF,0x00,0x00,0x00,0x03,0x00,0xFF,0x00,0xC0,0x00,0x03,0x01,0xFF,0x55,0xC0,0x40,0x03,0x01,0xFF,0xAA,0xC0,0x40,0x00,0x00,0xFF,0x55,0x00,0x00,0x0F,0x0F,0xFF,0xFF,0xF0,0xF0,0x3F,0x1F,0xFF,0xFF,0xFC,0xF4,0x3F,0x1F,0xFF,0x55,0xF0,0xF0,0x0F,0x0F,0xFF,0xFF,0xF0,0xF0,0x00,0x00,0xFF,0x55,0x00,0x00,0x03,0x01,0xC3,0x41,0xC0,0x40,0x00,0x00,0xC3,0x41,0x00,0x00,0x03,0x01,0xC3,0x41,0xC0,0x40,0x0F,0x00,0x00,0x00,0xF0,0x00 }; /* 12x14 wb=3 */
static const unsigned char spr_alien1[] = { 0x0C,0x00,0x00,0x00,0x30,0x00,0x03,0x00,0x00,0x00,0xC0,0x00,0x00,0x00,0xFF,0x00,0x00,0x00,0x0F,0x00,0xFF,0x00,0xF0,0x00,0x0F,0x03,0xFF,0x00,0xF0,0xC0,0x0F,0x00,0xFF,0x00,0xF0,0x00,0x03,0x00,0xFF,0x14,0xC0,0x00,0x3F,0x00,0xFF,0x00,0xFC,0x00,0x33,0x00,0xFF,0x00,0xCC,0x00,0x03,0x00,0xFF,0x00,0xC0,0x00,0x03,0x00,0xC3,0x00,0xC0,0x00,0x0F,0x00,0x00,0x00,0xF0,0x00,0x0F,0x00,0x00,0x00,0xF0,0x00,0x3F,0x00,0x00,0x00,0xFC,0x00 }; /* 12x14 wb=3 */
static const unsigned char spr_alien2[] = { 0x0C,0x00,0x00,0x00,0x30,0x00,0x03,0x00,0x00,0x00,0xC0,0x00,0x00,0x00,0xFF,0x00,0x00,0x00,0x0F,0x00,0xFF,0x00,0xF0,0x00,0x0F,0x03,0xFF,0x00,0xF0,0xC0,0x0F,0x00,0xFF,0x00,0xF0,0x00,0x03,0x00,0xFF,0x14,0xC0,0x00,0x3F,0x00,0xFF,0x00,0xFC,0x00,0x0F,0x00,0xFF,0x00,0xF0,0x00,0x03,0x00,0xFF,0x00,0xC0,0x00,0x00,0x00,0xFF,0x00,0x00,0x00,0x03,0x00,0xC3,0x00,0xC0,0x00,0x00,0x00,0xC3,0x00,0x00,0x00,0x03,0x00,0xC3,0x00,0xC0,0x00 }; /* 12x14 wb=3 */
static const unsigned char spr_gold[] = { 0x00,0x00,0x3C,0x14,0x00,0x00,0x00,0x00,0xFF,0x55,0x00,0x00,0x03,0x03,0xFF,0xFF,0xC0,0xC0,0x0F,0x05,0xFF,0x55,0xF0,0x50,0x3F,0x17,0xFF,0x55,0xFC,0xD4,0x3F,0x15,0xFF,0x55,0xFC,0x54,0x0F,0x05,0xFF,0x55,0xF0,0x50,0x03,0x01,0xFF,0x55,0xC0,0x40 }; /* 12x8 wb=3 */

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
 * Canal A: efeitos. Ruido no canal C: flecha/queda no rio.
 * Mixer 0x5C: IOA saida (bit6=1), IOB entrada (bit7=0), tom A
 * ligado, tons B/C desligados, ruido so no C. A varredura da
 * matriz reescreve este mesmo valor no reg7. */
static int sfx_frames;
static int sfx_kind; /*1 cavar 2 ouro 3 alien preso 4 captura
                        5 piso fecha 6 fuga 7 porta abre*/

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
        ay_tone(0, 60 + sfx_frames * 18, 10);          /* cavar */
    } else if (sfx_kind == 2) {
        ay_tone(0, 191 - ((30 - sfx_frames) / 8) * 32, 11);
    } else if (sfx_kind == 3) {
        ay_tone(0, 500 - sfx_frames * 20, 11);         /* preso */
    } else if (sfx_kind == 4) {
        ay_tone(0, 100 + (40 - sfx_frames) * 14, 12);  /* captura */
    } else if (sfx_kind == 5) {
        ay_tone(0, 700, 12);                           /* piso */
        ay_noise(4, 8);
    } else if (sfx_kind == 6) {
        ay_tone(0, 255 - ((60 - sfx_frames) / 12) * 40, 11);
    } else {
        ay_noise(6, 10);                               /* alarme */
    }
}

/* ---------------- estado exposto (smoke test le pelo .map) ------- */
int hero_x, hero_y;
int level_no;
int layout_no;                  /* 0..2 cofres que se repetem */
unsigned int score;
int lives;
int hero_state;                 /* 0 livre, 1 na escada */
int gold_found, gold_total;
int door_open;
int holes_dug, traps_count, deaths_count, levels_cleared;
int alien_count;
int alien_speed;                /* passos por quadro x10 */
int time_left;                  /* segundos do alarme */
int invuln;
int alien_x[NALIEN], alien_y[NALIEN];
int alien_state[NALIEN];        /* 0 patrulha,1 escada,2 caindo,
                                   3 preso no buraco,4 renascendo */
int hole_timer[NFLOOR][16];     /* quadros ate o piso fechar */

static unsigned int hi_score;
static int facing;
static int hero_vy;
static int grounded;
static int frame_no;
static int drawn_layout;
static int run_anim;
static int rng_state;
static int time_frames;
static int extra_life_at;
static int alien_dir[NALIEN], alien_acc[NALIEN];
static int alien_timer[NALIEN], alien_ignore[NALIEN];
static int gold_x[NGOLD], gold_floor[NGOLD], gold_on[NGOLD];

/* pes de cada andar, do topo (0) ao terreo (4) */
static const unsigned char floor_feet[NFLOOR] = {
    50, 84, 118, 152, 186
};
/* escadas: x da escada entre o andar i e o i+1, por cofre */
static const unsigned char lad_x[NLAYOUT][NFLOOR - 1] = {
    { 88, 24, 88, 24 },
    { 24, 88, 24, 88 },
    { 56, 16, 96, 56 }
};
/* ouro: andar, x -- seis sacos por cofre */
static const unsigned char gold_data[NLAYOUT][NGOLD][2] = {
    { {4,100},{3,16},{2,104},{1,16},{0,16},{2,56} },
    { {4,16},{3,104},{2,16},{1,104},{0,64},{3,56} },
    { {4,104},{3,64},{2,16},{1,56},{0,80},{4,48} }
};
/* aliens: andar, x inicial (os primeiros alien_count entram) */
static const unsigned char alien_data[NLAYOUT][NALIEN][2] = {
    { {0,56},{2,24},{3,88},{1,64},{4,88} },
    { {0,16},{2,88},{3,24},{1,40},{4,64} },
    { {1,16},{2,88},{0,40},{3,16},{4,24} }
};
#define DOOR_X 104

/* save-under: slots 0..4 aliens, 5 ladrao */
#define NSAVE 6
static unsigned char save_mem[336];
static unsigned char *save_buf[NSAVE] = {
    save_mem, save_mem + 56, save_mem + 112,
    save_mem + 168, save_mem + 224, save_mem + 280
};
static unsigned char save_bx[NSAVE], save_y[NSAVE], save_h[NSAVE],
                     save_on[NSAVE];

static void save_under(int slot, int x, int y, int h)
{
    int bx = x >> 2, r;
    unsigned char *dst = save_buf[slot];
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
    const unsigned char *src = save_buf[slot];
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
    if ((int)score >= extra_life_at) {
        extra_life_at += 5000;
        if (lives < 5)
            lives++;
    }
}

static void mirror_score(void)
{
    *(volatile unsigned char *)0x0123 =
        (unsigned char)(score / 100 > 255 ? 255 : score / 100);
    *(volatile unsigned char *)0x0124 =
        (unsigned char)(hi_score / 100 > 255 ? 255 : hi_score / 100);
}

static int floor_of_feet(int feet)
{
    int i;
    for (i = 0; i < NFLOOR; i++)
        if (floor_feet[i] == feet)
            return i;
    return -1;
}

/* ha piso sob o centro cx com os pes em feet? Buraco aberto nao
 * sustenta -- salvo se um alien preso estiver nele (cabeca dele
 * vira ponte). */
static int support_at(int cx, int feet)
{
    int f = floor_of_feet(feet);
    int i;
    if (f < 0)
        return 0;
    if (hole_timer[f][cx >> 3] <= 0)
        return 1;
    for (i = 0; i < alien_count; i++) {
        if (alien_state[i] == 3) {
            if (alien_y[i] + HERO_H - 6 == feet) {
                if ((alien_x[i] + 5) >> 3 == cx >> 3)
                    return 1;
            }
        }
    }
    return 0;
}

static void reset_aliens(void)
{
    int i;
    for (i = 0; i < NALIEN; i++) {
        alien_x[i] = alien_data[layout_no][i][1];
        alien_y[i] = floor_feet[alien_data[layout_no][i][0]] - HERO_H;
        alien_state[i] = 0;
        alien_dir[i] = 1;
        alien_acc[i] = 0;
        alien_timer[i] = 0;
        alien_ignore[i] = 0;
    }
}

static void setup_level(void)
{
    int i, j;
    layout_no = (level_no - 1) % NLAYOUT;
    alien_count = 2 + level_no;
    if (alien_count > NALIEN)
        alien_count = NALIEN;
    alien_speed = 7 + level_no;
    if (alien_speed > 16)
        alien_speed = 16;
    gold_total = NGOLD;
    gold_found = 0;
    door_open = 0;
    for (i = 0; i < NGOLD; i++) {
        gold_floor[i] = gold_data[layout_no][i][0];
        gold_x[i] = gold_data[layout_no][i][1];
        gold_on[i] = 1;
    }
    for (i = 0; i < NFLOOR; i++)
        for (j = 0; j < 16; j++)
            hole_timer[i][j] = 0;
    time_left = 105 - level_no * 5;
    if (time_left < 60)
        time_left = 60;
    time_frames = 0;
    reset_aliens();
}

/* ---------------- HUD e cena ---------------- */
static int hud_score, hud_lives, hud_level, hud_gold, hud_time;

static void draw_hud(int force)
{
    int i;
    if (force) {
        rect_fast(0, 0, 128, HUD_H, COL_BLUE);
        rect_fast(0, HUD_H - 1, 128, 1, COL_GREEN);
        draw_text(2, 2, "PONTOS", COL_GREEN, 1);
        draw_text(2, 8, "OURO", COL_GREEN, 1);
        draw_text(62, 2, "VIDAS", COL_GREEN, 1);
        draw_text(62, 8, "NIVEL", COL_GREEN, 1);
        draw_text(98, 2, "TEMPO", COL_GREEN, 1);
        hud_score = hud_lives = hud_level = hud_gold = -1;
        hud_time = -1;
    }
    if ((int)score != hud_score) {
        hud_score = (int)score;
        rect_fast(28, 2, 20, 5, COL_BLUE);
        draw_num(28, 2, score, 5, COL_YELLOW);
        mirror_score();
    }
    if (gold_found != hud_gold) {
        hud_gold = gold_found;
        rect_fast(20, 8, 16, 5, COL_BLUE);
        draw_num(20, 8, gold_found, 1, COL_YELLOW);
        draw_text(24, 8, "/", COL_GREEN, 1);
        draw_num(28, 8, gold_total, 1, COL_YELLOW);
    }
    if (lives != hud_lives) {
        hud_lives = lives;
        rect_fast(86, 1, 10, 6, COL_BLUE);
        for (i = 0; i < lives; i++) {
            if (i < 5) {
                rect_fast(86 + i * 2, 2, 1, 4, COL_RED);
            }
        }
    }
    if (level_no != hud_level) {
        hud_level = level_no;
        rect_fast(86, 8, 12, 5, COL_BLUE);
        draw_num(86, 8, level_no, 2, COL_YELLOW);
    }
    if (time_left != hud_time) {
        hud_time = time_left;
        rect_fast(104, 8, 16, 5, COL_BLUE);
        draw_num(104, 8, time_left, 3, COL_YELLOW);
    }
}

static void draw_floor_tile(int f, int tile)
{
    int feet = floor_feet[f];
    if (hole_timer[f][tile] > 0) {
        rect_fast(tile * 8, feet, 8, 5, COL_BLUE);
        rect_fast(tile * 8, feet, 1, 5, COL_YELLOW);
        rect_fast(tile * 8 + 7, feet, 1, 5, COL_YELLOW);
    } else {
        rect_fast(tile * 8, feet, 8, 3, COL_YELLOW);
        rect_fast(tile * 8, feet + 3, 8, 2, COL_RED);
    }
}

static void draw_door(void)
{
    int feet = floor_feet[0];
    rect_fast(DOOR_X, feet - 22, 18, 22, COL_RED);
    rect_fast(DOOR_X + 2, feet - 20, 14, 20,
              door_open ? COL_GREEN : COL_BLUE);
    if (door_open) {
        draw_text(DOOR_X + 4, feet - 16, "SAI", COL_YELLOW, 1);
    } else {
        rect_fast(DOOR_X + 7, feet - 12, 4, 5, COL_YELLOW);
        draw_text(DOOR_X + 1, feet - 20, "BANCO", COL_YELLOW, 1);
    }
}

/* cena inteira: so na troca de nivel/renascimento */
static void draw_scene(void)
{
    int i, f, x, y;
    draw_hud(1);
    rect_fast(0, HUD_H, 128, 192 - HUD_H, COL_BLUE);
    /* paredes laterais do cofre e vigas */
    rect_fast(0, HUD_H, 3, 192 - HUD_H, COL_RED);
    rect_fast(125, HUD_H, 3, 192 - HUD_H, COL_RED);
    for (y = HUD_H + 8; y < 192; y += 34) {
        rect_fast(0, y, 3, 2, COL_YELLOW);
        rect_fast(125, y, 3, 2, COL_YELLOW);
    }
    /* cofres e janelas de fundo */
    for (f = 0; f < NFLOOR; f++) {
        int feet = floor_feet[f];
        for (x = 12; x < 120; x += 36) {
            if (f == 0) {
                if (x > 84)
                    continue;           /* lugar da porta */
            }
            rect_fast(x, feet - 24, 14, 12, COL_GREEN);
            rect_fast(x + 2, feet - 22, 10, 8, COL_BLUE);
            rect_fast(x + 6, feet - 19, 2, 2, COL_YELLOW);
        }
    }
    /* pisos: faixa inteira, depois so os buracos abertos */
    for (f = 0; f < NFLOOR; f++) {
        rect_fast(0, floor_feet[f], 128, 3, COL_YELLOW);
        rect_fast(0, floor_feet[f] + 3, 128, 2, COL_RED);
        for (x = 0; x < 16; x++)
            if (hole_timer[f][x] > 0)
                draw_floor_tile(f, x);
    }
    /* escadas */
    for (i = 0; i < NFLOOR - 1; i++) {
        int lx = lad_x[layout_no][i];
        int top = floor_feet[i];
        int bot = floor_feet[i + 1];
        rect_fast(lx, top, 1, bot - top, COL_GREEN);
        rect_fast(lx + 7, top, 1, bot - top, COL_GREEN);
        for (y = top + 3; y < bot; y += 6)
            rect_fast(lx, y, 8, 1, COL_YELLOW);
    }
    /* ouro */
    for (i = 0; i < NGOLD; i++)
        if (gold_on[i])
            blit_sprite(gold_x[i], floor_feet[gold_floor[i]] - 8,
                        3, 8, spr_gold, 0);
    draw_door();
    drawn_layout = layout_no;
}

/* ---------------- entidades: apagar / desenhar ------------------- */
static void erase_entities(void)
{
    int slot;
    for (slot = NSAVE - 1; slot >= 0; slot--)
        restore_under(slot);
}

static void draw_entities(void)
{
    int i, hx;
    for (i = 0; i < alien_count; i++) {
        if (alien_state[i] == 4)
            continue;
        save_under(i, alien_x[i] - 1, alien_y[i], HERO_H);
        if ((frame_no >> 3) & 1)
            blit_sprite(alien_x[i] - 1, alien_y[i], 3, HERO_H,
                        spr_alien1, alien_dir[i] < 0);
        else
            blit_sprite(alien_x[i] - 1, alien_y[i], 3, HERO_H,
                        spr_alien2, alien_dir[i] < 0);
    }
    if (invuln > 0) {
        if ((frame_no >> 2) & 1)
            return;                     /* piscada pos-captura */
    }
    hx = hero_x;
    if (hx < 1) hx = 1;
    if (hx > 117) hx = 117;
    save_under(5, hx - 1, hero_y, HERO_H);
    if (run_anim) {
        if ((frame_no >> 2) & 1)
            blit_sprite(hx - 1, hero_y, 3, HERO_H, spr_thief1,
                        facing < 0);
        else
            blit_sprite(hx - 1, hero_y, 3, HERO_H, spr_thief2,
                        facing < 0);
    } else
        blit_sprite(hx - 1, hero_y, 3, HERO_H, spr_thief2,
                    facing < 0);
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

/* ---------------- buracos no piso ---------------- */
static void update_holes(void)
{
    int f, t, i;
    for (f = 0; f < NFLOOR; f++) {
        for (t = 0; t < 16; t++) {
            if (hole_timer[f][t] <= 0)
                continue;
            hole_timer[f][t]--;
            if (hole_timer[f][t] > 0)
                continue;
            draw_floor_tile(f, t);      /* piso fechou */
            for (i = 0; i < alien_count; i++) {
                if (alien_state[i] == 3) {
                    if (alien_y[i] + HERO_H - 6 == floor_feet[f]) {
                        if ((alien_x[i] + 5) >> 3 == t) {
                            /* fechou com o alien dentro */
                            alien_state[i] = 4;
                            alien_timer[i] = 150;
                            add_score(200);
                            sfx_start(5);
                        }
                    }
                }
            }
        }
    }
}

static void dig_hole(void)
{
    int feet = hero_y + HERO_H;
    int f = floor_of_feet(feet);
    int tile;
    if (f < 0)
        return;
    if (f >= NFLOOR - 1)
        return;                         /* terreo nao se cava */
    tile = ((hero_x + HERO_W / 2) >> 3) + facing;
    if (tile < 1)
        return;
    if (tile > 14)
        return;
    if (hole_timer[f][tile] > 0)
        return;
    if (tile == lad_x[layout_no][f] >> 3)
        return;                         /* nao cava na escada */
    hole_timer[f][tile] = 180;          /* 6 segundos aberto */
    holes_dug++;
    draw_floor_tile(f, tile);
    sfx_start(1);
}

/* ---------------- aliens: perseguicao ----------------
 * Mesmo andar do ladrao: corre atras dele. Outro andar: vai ate
 * a escada que leva na direcao dele e sobe/desce. Pisar num
 * buraco aberto = preso nele por 4 segundos. */
static void alien_step(int i)
{
    int feet = alien_y[i] + HERO_H;
    int f, pf, target, cx, lad, i2;
    if (alien_state[i] == 4) {          /* renascendo */
        if (alien_timer[i] > 0)
            alien_timer[i]--;
        if (alien_timer[i] <= 0) {
            alien_x[i] = (hero_x < 64) ? 104 : 12;
            alien_y[i] = floor_feet[0] - HERO_H;
            alien_state[i] = 0;
        }
        return;
    }
    if (alien_state[i] == 3) {          /* preso no buraco */
        if (alien_timer[i] > 0)
            alien_timer[i]--;
        if (alien_timer[i] <= 0) {
            alien_y[i] -= 6;            /* sai do buraco */
            alien_state[i] = 0;
            alien_ignore[i] = 45;       /* nao recai ja */
        }
        return;
    }
    if (alien_ignore[i] > 0)
        alien_ignore[i]--;
    if (alien_state[i] == 1) {          /* na escada */
        pf = floor_of_feet(hero_y + HERO_H);
        if (pf < 0)
            pf = 2;
        target = floor_feet[pf];
        if (feet < target)
            alien_y[i]++;
        else if (feet > target)
            alien_y[i]--;
        feet = alien_y[i] + HERO_H;
        if (floor_of_feet(feet) >= 0) {
            if (feet == target)
                alien_state[i] = 0;
            else if (pf == floor_of_feet(feet))
                alien_state[i] = 0;
        }
        return;
    }
    f = floor_of_feet(feet);
    if (f < 0) {                        /* caindo */
        alien_state[i] = 2;
        alien_y[i] += 3;
        feet = alien_y[i] + HERO_H;
        for (i2 = 0; i2 < NFLOOR; i2++) {
            if (feet >= floor_feet[i2]) {
                if (feet <= floor_feet[i2] + 3) {
                    if (support_at(alien_x[i] + 5, floor_feet[i2])) {
                        alien_y[i] = floor_feet[i2] - HERO_H;
                        alien_state[i] = 0;
                    }
                }
            }
        }
        if (feet > 196) {
            alien_y[i] = floor_feet[NFLOOR - 1] - HERO_H;
            alien_state[i] = 0;
        }
        return;
    }
    /* caiu num buraco aberto? */
    if (alien_ignore[i] <= 0) {
        if (f < NFLOOR - 1) {
            if (hole_timer[f][(alien_x[i] + 5) >> 3] > 0) {
                alien_state[i] = 3;
                alien_timer[i] = 120;
                alien_y[i] += 6;        /* afunda no piso */
                traps_count++;
                add_score(50);
                sfx_start(3);
                return;
            }
        }
    }
    pf = floor_of_feet(hero_y + HERO_H);
    cx = alien_x[i] + 5;
    if (pf == f) {
        target = hero_x + HERO_W / 2;
    } else if (pf < 0) {
        target = hero_x + HERO_W / 2;
    } else if (pf < f) {
        lad = lad_x[layout_no][f - 1];
        target = lad + 4;
        if (cx >= lad - 1) {
            if (cx <= lad + 9) {
                alien_x[i] = lad - 1;
                alien_state[i] = 1;
                alien_y[i]--;
                return;
            }
        }
    } else {
        lad = lad_x[layout_no][f];
        target = lad + 4;
        if (cx >= lad - 1) {
            if (cx <= lad + 9) {
                alien_x[i] = lad - 1;
                alien_state[i] = 1;
                alien_y[i]++;
                return;
            }
        }
    }
    if (cx < target) {
        alien_x[i]++;
        alien_dir[i] = 1;
    } else if (cx > target) {
        alien_x[i]--;
        alien_dir[i] = -1;
    }
    if (alien_x[i] < 2) alien_x[i] = 2;
    if (alien_x[i] > 116) alien_x[i] = 116;
}

static void update_aliens(void)
{
    int i;
    for (i = 0; i < alien_count; i++) {
        alien_acc[i] += alien_speed;
        while (alien_acc[i] >= 10) {
            alien_acc[i] -= 10;
            alien_step(i);
        }
    }
}

/* ---------------- ladrao ----------------
 * devolve: 0 normal, 1 capturado/tempo, 2 fugiu pelo banco */
static int ladder_at(int cx, int feet, int going_up)
{
    int f = floor_of_feet(feet);
    int lad;
    if (going_up) {
        if (f <= 0)
            return -1;
        lad = lad_x[layout_no][f - 1];
    } else {
        if (f < 0)
            return -1;
        if (f >= NFLOOR - 1)
            return -1;
        lad = lad_x[layout_no][f];
    }
    if (cx >= lad - 2) {
        if (cx <= lad + 10)
            return lad;
    }
    return -1;
}

static int update_hero(int input, int fire_edge)
{
    int cx = hero_x + HERO_W / 2;
    int feet = hero_y + HERO_H;
    int i, lad;
    run_anim = 0;

    if (hero_state == 1) {              /* na escada */
        if (input & MOVE_UP)
            hero_y -= 2;
        if (input & MOVE_DOWN)
            hero_y += 2;
        feet = hero_y + HERO_H;
        if (floor_of_feet(feet) >= 0) {
            if (input & (MOVE_LEFT | MOVE_RIGHT)) {
                hero_state = 0;
                grounded = 1;
                hero_vy = 0;
            }
        }
        /* topo e base das escadas sao os pisos extremos */
        if (feet <= floor_feet[0]) {
            hero_y = floor_feet[0] - HERO_H;
            hero_state = 0;
            grounded = 1;
        }
        if (feet >= floor_feet[NFLOOR - 1]) {
            hero_y = floor_feet[NFLOOR - 1] - HERO_H;
            hero_state = 0;
            grounded = 1;
        }
        return 0;
    }

    if (grounded) {
        if (input & MOVE_UP) {
            lad = ladder_at(cx, feet, 1);
            if (lad >= 0) {
                hero_state = 1;
                hero_x = lad - 1;
                hero_y -= 2;
                return 0;
            }
        }
        if (input & MOVE_DOWN) {
            lad = ladder_at(cx, feet, 0);
            if (lad >= 0) {
                hero_state = 1;
                hero_x = lad - 1;
                hero_y += 2;
                return 0;
            }
        }
        if (fire_edge)
            dig_hole();
    }

    {
        int vx = 0;
        if (input & MOVE_LEFT) { vx = -2; facing = -1; }
        if (input & MOVE_RIGHT) { vx = 2; facing = 1; }
        if (vx != 0) {
            if (grounded)
                run_anim = 1;
        }
        hero_x += vx;
        if (hero_x < 2) hero_x = 2;
        if (hero_x > 116) hero_x = 116;
    }
    cx = hero_x + HERO_W / 2;
    feet = hero_y + HERO_H;

    if (!grounded) {                    /* caindo pelo buraco */
        int prev_feet = feet;
        hero_y += hero_vy;
        if (hero_vy < 6)
            hero_vy++;
        feet = hero_y + HERO_H;
        for (i = 0; i < NFLOOR; i++) {
            if (prev_feet <= floor_feet[i]) {
                if (feet >= floor_feet[i]) {
                    if (support_at(cx, floor_feet[i])) {
                        hero_y = floor_feet[i] - HERO_H;
                        grounded = 1;
                        hero_vy = 0;
                        feet = floor_feet[i];
                        break;
                    }
                }
            }
        }
        if (feet > 196) {
            hero_y = floor_feet[NFLOOR - 1] - HERO_H;
            grounded = 1;
            hero_vy = 0;
            feet = floor_feet[NFLOOR - 1];
        }
    } else {
        if (!support_at(cx, feet)) {    /* piso abriu sob os pes */
            grounded = 0;
            hero_vy = 2;
        }
    }
    feet = hero_y + HERO_H;

    /* ouro */
    for (i = 0; i < NGOLD; i++) {
        if (gold_on[i]) {
            if (boxes_overlap(hero_x, hero_y, HERO_W, HERO_H,
                              gold_x[i],
                              floor_feet[gold_floor[i]] - 8, 10, 8)) {
                gold_on[i] = 0;
                gold_found++;
                add_score(100);
                rect_fast(gold_x[i] - 1,
                          floor_feet[gold_floor[i]] - 8, 12, 8,
                          COL_BLUE);
                sfx_start(2);
                if (gold_found >= gold_total) {
                    if (!door_open) {
                        door_open = 1;
                        draw_door();
                        sfx_start(7);
                    }
                }
            }
        }
    }

    /* fuga pela porta do banco */
    if (door_open) {
        if (feet == floor_feet[0]) {
            if (hero_x + HERO_W >= DOOR_X + 4)
                return 2;
        }
    }

    /* captura */
    if (invuln <= 0) {
        for (i = 0; i < alien_count; i++) {
            if (alien_state[i] == 0) {
                if (boxes_overlap(hero_x + 1, hero_y + 2,
                                  HERO_W - 2, HERO_H - 2,
                                  alien_x[i] + 1, alien_y[i] + 2,
                                  8, HERO_H - 2))
                    return 1;
            } else if (alien_state[i] == 1) {
                if (boxes_overlap(hero_x + 1, hero_y + 2,
                                  HERO_W - 2, HERO_H - 2,
                                  alien_x[i] + 1, alien_y[i] + 2,
                                  8, HERO_H - 2))
                    return 1;
            }
        }
    }
    return 0;
}

static void death_animation(void)
{
    int i;
    sfx_start(4);
    for (i = 0; i < 36; i++) {
        erase_entities();
        if ((i & 3) == 0) {
            if (hero_y > HUD_H + 2)
                hero_y--;
        }
        draw_entities();
        sfx_tick(1);
        frame_wait();
        frame_no++;
    }
    sound_off();
}

static void respawn_hero(void)
{
    hero_x = 8;
    hero_y = floor_feet[NFLOOR - 1] - HERO_H;
    facing = 1;
    hero_vy = 0;
    grounded = 1;
    hero_state = 0;
    invuln = 90;
}

static void play_game(void)
{
    int prev_input = 0xFFFF;

    score = 0;
    lives = 3;
    level_no = 1;
    holes_dug = 0;
    traps_count = 0;
    deaths_count = 0;
    levels_cleared = 0;
    extra_life_at = 5000;
    rng_state = (int)ticks | 1;
    setup_level();
    respawn_hero();
    draw_scene();

    while (lives > 0) {
        int input, dt, step, result = 0;
        unsigned int now = ticks;
        static unsigned int last_ticks;
        dt = (int)((now - last_ticks) / 12U);
        last_ticks = now;
        if (dt < 1) dt = 1;
        if (dt > 3) dt = 3;
        frame_no++;

        if (layout_no != drawn_layout) {
            setup_level();
            draw_scene();
        }
        input = read_input();
        erase_entities();
        for (step = 0; step < dt; step++) {
            int fire_edge = 0;
            if (step == 0) {
                if (input & MOVE_FIRE) {
                    if (!(prev_input & MOVE_FIRE))
                        fire_edge = 1;
                }
            }
            if (result == 0)
                result = update_hero(input, fire_edge);
            update_aliens();
            update_holes();
            if (invuln > 0)
                invuln--;
            time_frames++;
            if (time_frames >= 30) {
                time_frames = 0;
                if (time_left > 0)
                    time_left--;
                if (time_left <= 0) {
                    if (result == 0)
                        result = 1;     /* alarme: tempo acabou */
                }
            }
        }
        prev_input = input;

        if (result == 2) {              /* fugiu com o ouro */
            levels_cleared++;
            add_score(500 + time_left * 10);
            draw_entities();
            draw_hud(0);
            sfx_start(6);
            {
                int i;
                for (i = 0; i < 50; i++) {
                    sfx_tick(1);
                    frame_wait();
                    frame_no++;
                }
            }
            sound_off();
            level_no++;
            setup_level();
            respawn_hero();
            draw_scene();
            prev_input = 0xFFFF;
            continue;
        }
        if (result == 1) {              /* capturado ou alarme */
            lives--;
            deaths_count++;
            draw_hud(0);
            death_animation();
            if (lives <= 0)
                return;
            {
                int i, j;
                for (i = 0; i < NFLOOR; i++)
                    for (j = 0; j < 16; j++)
                        hole_timer[i][j] = 0;
            }
            if (time_left <= 0)
                time_left = 60;
            reset_aliens();
            respawn_hero();
            draw_scene();
            prev_input = 0xFFFF;
            continue;
        }
        draw_entities();
        draw_hud(0);
        sfx_tick(dt);
        frame_wait();
    }
}

/* ---------------- titulo e fim de jogo -------------------------- */
static void draw_title(void)
{
    level_no = 1;
    score = 0;
    lives = 3;
    setup_level();
    respawn_hero();
    invuln = 0;
    draw_scene();
    rect_fast(0, 0, 128, HUD_H, COL_BLUE);
    rect_fast(14, 14, 100, 52, COL_BLUE);
    draw_text_c(18, "STEAL", COL_RED, 3);
    draw_text_c(16, "STEAL", COL_YELLOW, 3);
    draw_text_c(34, "ALIEN", COL_RED, 3);
    draw_text_c(32, "ALIEN", COL_GREEN, 3);
    draw_text_c(52, "MC-1000", COL_YELLOW, 2);
    hero_x = 30;
    hero_y = floor_feet[2] - HERO_H;
    facing = 1;
    grounded = 1;
    hero_state = 0;
    run_anim = 1;
    draw_entities();
    rect_fast(0, 132, 128, 48, COL_BLUE);
    draw_text_c(136, "ROUBE O OURO DO BANCO", COL_YELLOW, 1);
    draw_text_c(145, "FOGO CAVA BURACO NO PISO", COL_GREEN, 1);
    draw_text_c(154, "ALIEN NO BURACO FICA PRESO", COL_GREEN, 1);
    draw_text_c(163, "O P CORRE Q SOBE A DESCE", COL_GREEN, 1);
    if (hi_score > 0) {
        draw_text(30, 172, "RECORDE", COL_GREEN, 1);
        draw_num(62, 172, hi_score, 5, COL_YELLOW);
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
    rect_fast(14, 52, 100, 84, COL_GREEN);
    rect_fast(16, 54, 96, 80, COL_BLUE);
    draw_text_c(64, "FIM DE JOGO", COL_RED, 2);
    draw_text_c(62, "FIM DE JOGO", COL_YELLOW, 2);
    draw_text(26, 86, "PONTOS", COL_GREEN, 1);
    draw_num(54, 86, score, 5, COL_YELLOW);
    draw_text(26, 96, "NIVEIS", COL_GREEN, 1);
    draw_num(54, 96, levels_cleared, 2, COL_YELLOW);
    draw_text(26, 106, "RECORDE", COL_GREEN, 1);
    draw_num(58, 106, hi_score, 5, COL_YELLOW);
    if (score >= hi_score) {
        if (score > 0)
            draw_text_c(118, "NOVO RECORDE!", COL_RED, 1);
    }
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
