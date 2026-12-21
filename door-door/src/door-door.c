/*
 * DOOR DOOR MC-1000 - conversao homebrew para o CCE MC-1000
 * ----------------------------------------------------------------
 * Recriacao ORIGINAL, escrita do zero em C (z88dk, alvo +mc1000),
 * das regras publicamente descritas do classico Door Door
 * (Enix, 1983; versao NEC PC-6001 Mode 2/32 KB): Chun corre
 * pelas plataformas e escadas de uma tela e prende os
 * alienigenas atras de portas de correr - abre a porta passando
 * pelo lado da macaneta, atrai os bichos para dentro (eles so
 * entram no sentido contrario ao da abertura) e fecha antes que
 * saiam; porta com bicho preso fica selada para sempre. Quatro
 * tipos de alienigena com perseguicao deterministica (dois
 * diretos, um de caminho torto pelas escadas e um que pula
 * junto com o heroi), doces que aparecem e somem, bombas e
 * pregos letais, 40 fases originais e vida extra por pontos.
 * Nenhuma ROM foi baixada e nenhum codigo, desenho ou som do
 * original foi copiado: fases, sprites e sons sao originais,
 * feitos para o hardware do MC-1000. Conjunto
 * "PC 6001 - PL48 + MC 1000", pedido de Marcelo Coelho Silva
 * em 2026-12-18.
 * Credito: Preparado por Marcelo Coelho Silva.
 *
 * EXIGE ROM B + EXPANSAO PL48 (48 KB): o binario passa dos
 * 16 KB da maquina base (codigo + tabelas das 40 fases) e o
 * BSS termina acima de 0x3FFF, na RAM da PL48 (0x4000-0xBFFF),
 * mas abaixo da janela de VRAM (0x8000). Sem a PL48 nao carrega
 * direito; com ela, sempre 48 KB, sem guarda de 16 KB.
 *
 * Motor reaproveitado dos portes provados (Freeway/H.E.R.O./
 * Pitfall!/Canyon Climber MC-1000):
 *  - Modo de jogo do MC-1000: fita principal -subtype=gaming
 *    (TLOAD, origem 0x0100, entrada 0x0200), pagina de variaveis
 *    0x0100-0x01FF reinicializada na partida, placar espelhado em
 *    MC_SCOREA/MC_SCOREB e IRQ da ROM NAO encadeada.
 *  - MC6847 em CG6: 128x192, 4 cores, VRAM em 0x8000, porta
 *    0x80 = 0x98 (CSS=0: verde/amarelo/azul/vermelho). CSS=0 e o
 *    certo aqui: fundo azul de parede, plataformas e batentes
 *    amarelos, folhas das portas vermelhas, escadas e macanetas
 *    verdes - a cor separa porta, escada e perigo de relance.
 *    O CSS=1 (buff/ciano/magenta/laranja) daria fundo magenta e
 *    tiraria o verde das escadas e o azul da parede.
 *  - Desenho incremental: cena desenhada uma vez por fase;
 *    dentro da fase so as entidades que mudam sao apagadas
 *    (save-under) e redesenhadas, e a porta so e repintada
 *    quando a folha corre ou o estado muda.
 *  - AY-3-8910 direto, reg7 reescrito a cada varredura da matriz.
 *  - Joystick 1 em paralelo a linha Y1 (sobe=I, desce=Q,
 *    esquerda=Y, direita=1, fogo=9). Quem comeca escolhe o modo:
 *    fogo = joystick (Q desce); M/espaco = teclado (Q sobe/pula,
 *    A desce, O/P lados, M/espaco pula). Sem isso Q geraria
 *    sobe+desce e cancelaria.
 *  - IRQ propria de 368 Hz so contando ticks; movimento
 *    compensado por dt (passos por quadro).
 *
 * Controles: O/P ou joystick correr (passar pela porta abre e
 * fecha); Q/I/cima sobre a escada sobe, A/baixo desce; fora da
 * escada Q/cima ou fogo pula por cima dos alienigenas.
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
#define ALIEN_H     12
#define NSTAGE      40
#define NFLOOR      5
#define NLAD        8
#define MAXDOOR     5
#define MAXALIEN    6
#define NHAZ        3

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
static const unsigned char spr_hero1[] = { 0x00,0x00,0xFF,0x00,0x00,0x00,0x0F,0x00,0xFF,0x00,0xF0,0x00,0x3F,0x00,0xFF,0x00,0xFC,0x00,0x03,0x01,0xFF,0x55,0xC0,0x40,0x0F,0x05,0xFF,0x96,0xF0,0x50,0x0F,0x05,0xFF,0x55,0xF0,0x50,0x03,0x01,0xFF,0x7D,0xC0,0x40,0x0F,0x00,0xFF,0x00,0xF0,0x00,0x3F,0x00,0xFF,0x00,0xFC,0x00,0x3C,0x00,0xFF,0x55,0x3C,0x00,0x00,0x00,0xFF,0x55,0x00,0x00,0x03,0x01,0xC3,0x41,0xC0,0x40,0x0F,0x05,0x00,0x00,0xF0,0x50,0x3F,0x3F,0x00,0x00,0xFC,0xFC }; /* 12x14 wb=3 */
static const unsigned char spr_hero2[] = { 0x00,0x00,0xFF,0x00,0x00,0x00,0x0F,0x00,0xFF,0x00,0xF0,0x00,0x3F,0x00,0xFF,0x00,0xFC,0x00,0x03,0x01,0xFF,0x55,0xC0,0x40,0x0F,0x05,0xFF,0x96,0xF0,0x50,0x0F,0x05,0xFF,0x55,0xF0,0x50,0x03,0x01,0xFF,0x7D,0xC0,0x40,0x0F,0x00,0xFF,0x00,0xF0,0x00,0x3F,0x00,0xFF,0x00,0xFC,0x00,0x3C,0x00,0xFF,0x55,0x3C,0x00,0x00,0x00,0xFF,0x55,0x00,0x00,0x00,0x00,0xFF,0x55,0x00,0x00,0x03,0x01,0xC3,0x41,0xC0,0x40,0x0F,0x0F,0xC3,0xC3,0xF0,0xF0 }; /* 12x14 wb=3 */
static const unsigned char spr_alien0[] = { 0x00,0x00,0x3C,0x14,0x00,0x00,0x00,0x00,0xC3,0x41,0x00,0x00,0x03,0x03,0xFF,0xFF,0xC0,0xC0,0x0F,0x0F,0xFF,0xFF,0xF0,0xF0,0x3F,0x35,0xFF,0xFF,0xFC,0x5C,0x3F,0x36,0xFF,0xFF,0xFC,0x9C,0x3F,0x3F,0xFF,0xFF,0xFC,0xFC,0x0F,0x0F,0xFF,0x55,0xF0,0xF0,0x0F,0x0F,0xFF,0x7D,0xF0,0xF0,0x03,0x03,0xFF,0xFF,0xC0,0xC0,0x0F,0x0F,0xC3,0xC3,0xF0,0xF0,0x3F,0x3F,0x00,0x00,0xFC,0xFC }; /* 12x12 wb=3 */
static const unsigned char spr_alien1[] = { 0x0C,0x00,0x00,0x00,0x30,0x00,0x03,0x00,0x00,0x00,0xC0,0x00,0x03,0x00,0xFF,0x00,0xC0,0x00,0x0F,0x00,0xFF,0x00,0xF0,0x00,0x0F,0x01,0xFF,0x41,0xF0,0x40,0x0F,0x01,0xFF,0x82,0xF0,0x40,0x0F,0x00,0xFF,0x00,0xF0,0x00,0x03,0x00,0xFF,0x3C,0xC0,0x00,0x0F,0x00,0xFF,0x00,0xF0,0x00,0x0F,0x00,0x3C,0x00,0xF0,0x00,0x0F,0x00,0x00,0x00,0xF0,0x00,0x3F,0x00,0x00,0x00,0xFC,0x00 }; /* 12x12 wb=3 */
static const unsigned char spr_alien2[] = { 0x3C,0x3C,0x00,0x00,0x3C,0x3C,0x3F,0x3F,0x00,0x00,0xFC,0xFC,0x0F,0x05,0xFF,0x55,0xF0,0x50,0x3F,0x15,0xFF,0x55,0xFC,0x54,0x3F,0x1A,0xFF,0x55,0xFC,0xA4,0x3F,0x19,0xFF,0x55,0xFC,0x64,0x3F,0x15,0xFF,0x55,0xFC,0x54,0x0F,0x05,0xFF,0x7D,0xF0,0x50,0x03,0x01,0xFF,0x55,0xC0,0x40,0x0F,0x05,0x3C,0x14,0xF0,0x50,0x0F,0x05,0x00,0x00,0xF0,0x50,0x3F,0x15,0x00,0x00,0xFC,0x54 }; /* 12x12 wb=3 */
static const unsigned char spr_alien3[] = { 0x00,0x00,0xC3,0x00,0x00,0x00,0x00,0x00,0x3C,0x00,0x00,0x00,0x03,0x03,0xFF,0xFF,0xC0,0xC0,0x0F,0x0F,0xFF,0xFF,0xF0,0xF0,0x3F,0x35,0xFF,0xFF,0xFC,0x5C,0x3F,0x37,0xFF,0xFF,0xFC,0xDC,0x3F,0x3F,0xFF,0xFF,0xFC,0xFC,0x0F,0x0F,0xFF,0x00,0xF0,0xF0,0x03,0x03,0xFF,0xFF,0xC0,0xC0,0x0F,0x00,0x3C,0x00,0xF0,0x00,0x3C,0x00,0x3C,0x00,0x3C,0x00,0xFC,0x00,0x00,0x00,0x3F,0x00 }; /* 12x12 wb=3 */
static const unsigned char spr_candy[] = { 0x3C,0x3C,0x00,0x00,0x3C,0x3C,0x3F,0x3F,0x00,0x00,0xFC,0xFC,0x0F,0x0F,0xFF,0x55,0xF0,0xF0,0x03,0x01,0xFF,0xFF,0xC0,0x40,0x03,0x01,0xFF,0xFF,0xC0,0x40,0x0F,0x0F,0xFF,0x55,0xF0,0xF0,0x3F,0x3F,0x00,0x00,0xFC,0xFC,0x3C,0x3C,0x00,0x00,0x3C,0x3C }; /* 12x8 wb=3 */
static const unsigned char spr_bomb[] = { 0x00,0x00,0x0F,0x05,0x00,0x00,0x00,0x00,0x30,0x10,0x00,0x00,0x00,0x00,0xF0,0x00,0x00,0x00,0x03,0x02,0xFF,0xAA,0xC0,0x80,0x0F,0x0A,0xFF,0xAA,0xF0,0xA0,0x3F,0x29,0xFF,0x6A,0xFC,0xA8,0x3F,0x26,0xFF,0xAA,0xFC,0xA8,0x3F,0x2A,0xFF,0xAA,0xFC,0xA8,0x0F,0x0A,0xFF,0xAA,0xF0,0xA0,0x03,0x02,0xFF,0xAA,0xC0,0x80 }; /* 12x10 wb=3 */
static const unsigned char spr_nail[] = { 0x3F,0x15,0xFC,0x54,0x3F,0x15,0xFC,0x54,0x0F,0x0A,0xF0,0xA0,0x03,0x02,0xC0,0x80,0x03,0x02,0xC0,0x80,0x03,0x02,0xC0,0x80,0x03,0x02,0xC0,0x80,0x03,0x02,0xC0,0x80,0x03,0x02,0xC0,0x80,0x03,0x02,0xC0,0x80 }; /* 8x10 wb=2 */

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

/* padroes de plataformas: [padrao][andar 0..4]{x,largura} */
static const unsigned char plat_pat[8][NFLOOR][2] = {
    { {0,128}, {8,112}, {8,112}, {8,112}, {16,96} },
    { {0,128}, {0,96}, {32,96}, {0,96}, {32,96} },
    { {0,128}, {32,96}, {0,96}, {32,96}, {0,96} },
    { {0,128}, {16,96}, {16,96}, {16,96}, {16,96} },
    { {0,128}, {24,80}, {24,80}, {24,80}, {40,48} },
    { {0,128}, {0,80}, {48,80}, {0,80}, {48,80} },
    { {0,96}, {16,96}, {16,96}, {16,96}, {32,64} },
    { {32,96}, {16,96}, {0,96}, {16,96}, {32,64} }
};
/* fase: padrao de plataformas, n. de alienigenas, heroi x, andar */
static const unsigned char stage_data[NSTAGE][4] = {
    { 0, 2, 8, 0 },
    { 1, 2, 8, 0 },
    { 2, 2, 8, 0 },
    { 3, 2, 8, 0 },
    { 4, 2, 8, 0 },
    { 5, 2, 8, 0 },
    { 6, 3, 8, 0 },
    { 7, 3, 40, 0 },
    { 0, 3, 8, 0 },
    { 1, 3, 8, 0 },
    { 2, 3, 8, 0 },
    { 3, 3, 8, 0 },
    { 4, 4, 8, 0 },
    { 5, 4, 8, 0 },
    { 6, 4, 8, 0 },
    { 7, 4, 40, 0 },
    { 5, 4, 8, 0 },
    { 7, 4, 40, 0 },
    { 3, 5, 8, 0 },
    { 6, 5, 8, 0 },
    { 3, 5, 8, 0 },
    { 5, 5, 8, 0 },
    { 3, 5, 8, 0 },
    { 6, 5, 8, 0 },
    { 7, 6, 40, 0 },
    { 2, 6, 8, 0 },
    { 2, 6, 8, 0 },
    { 1, 6, 8, 0 },
    { 0, 6, 8, 0 },
    { 3, 6, 8, 0 },
    { 1, 6, 8, 0 },
    { 2, 6, 8, 0 },
    { 0, 6, 8, 0 },
    { 7, 6, 40, 0 },
    { 1, 6, 8, 0 },
    { 4, 6, 8, 0 },
    { 2, 6, 8, 0 },
    { 6, 6, 8, 0 },
    { 6, 6, 8, 0 },
    { 6, 6, 8, 0 }
};
/* escadas: 2 por vao entre andares (255 = sem escada) */
static const unsigned char lad_data[NSTAGE][NLAD] = {
    { 24, 72, 40, 80, 80, 112, 40, 80 },
    { 32, 72, 40, 72, 40, 72, 40, 72 },
    { 56, 88, 32, 72, 32, 64, 40, 88 },
    { 24, 80, 40, 80, 16, 64, 56, 96 },
    { 24, 96, 48, 96, 32, 88, 40, 72 },
    { 16, 56, 72, 255, 48, 255, 56, 255 },
    { 24, 80, 32, 72, 104, 255, 56, 88 },
    { 40, 96, 72, 255, 32, 64, 64, 255 },
    { 16, 80, 24, 255, 48, 104, 48, 255 },
    { 40, 72, 40, 72, 40, 72, 32, 64 },
    { 32, 96, 32, 80, 56, 88, 56, 88 },
    { 32, 88, 16, 64, 24, 72, 24, 96 },
    { 64, 255, 32, 80, 40, 72, 56, 255 },
    { 40, 255, 72, 255, 48, 255, 56, 255 },
    { 32, 80, 104, 255, 56, 104, 40, 88 },
    { 64, 255, 56, 88, 40, 88, 40, 72 },
    { 16, 48, 48, 255, 72, 255, 72, 255 },
    { 56, 88, 48, 88, 24, 88, 32, 80 },
    { 40, 96, 40, 88, 48, 255, 48, 255 },
    { 24, 72, 24, 255, 16, 96, 32, 88 },
    { 24, 255, 40, 72, 64, 96, 32, 96 },
    { 40, 72, 72, 255, 56, 255, 56, 255 },
    { 48, 255, 56, 104, 40, 96, 88, 255 },
    { 48, 80, 64, 255, 48, 104, 40, 255 },
    { 64, 96, 40, 72, 64, 255, 56, 88 },
    { 64, 96, 32, 72, 48, 88, 56, 255 },
    { 48, 88, 32, 88, 40, 80, 40, 88 },
    { 32, 80, 48, 255, 56, 88, 56, 88 },
    { 16, 48, 8, 255, 48, 96, 24, 88 },
    { 48, 96, 64, 104, 32, 88, 56, 88 },
    { 56, 255, 40, 72, 56, 88, 40, 72 },
    { 64, 96, 32, 64, 72, 255, 40, 255 },
    { 56, 96, 16, 255, 72, 255, 32, 88 },
    { 40, 88, 16, 56, 24, 72, 48, 88 },
    { 24, 80, 56, 255, 32, 88, 40, 80 },
    { 64, 255, 32, 255, 72, 255, 56, 255 },
    { 32, 80, 48, 255, 32, 80, 32, 64 },
    { 16, 72, 48, 80, 24, 72, 64, 255 },
    { 32, 80, 48, 88, 40, 255, 32, 72 },
    { 32, 88, 24, 56, 72, 104, 32, 72 }
};
/* portas: andar, x (255 = sem porta), macaneta+1
 * (0 = esquerda, 1 = dos dois lados, 2 = direita) */
static const unsigned char door_data[NSTAGE][MAXDOOR][3] = {
    { {3,24,2}, {2,12,2}, {0,255,1}, {0,255,1}, {0,255,1} },
    { {2,56,0}, {1,56,1}, {0,255,1}, {0,255,1}, {0,255,1} },
    { {2,4,1}, {4,24,2}, {0,255,1}, {0,255,1}, {0,255,1} },
    { {4,24,2}, {1,64,0}, {0,255,1}, {0,255,1}, {0,255,1} },
    { {2,72,2}, {4,56,1}, {0,255,1}, {0,255,1}, {0,255,1} },
    { {0,76,2}, {4,84,1}, {0,255,1}, {0,255,1}, {0,255,1} },
    { {2,48,2}, {1,48,0}, {0,255,1}, {0,255,1}, {0,255,1} },
    { {4,40,0}, {0,72,1}, {0,255,1}, {0,255,1}, {0,255,1} },
    { {4,68,2}, {0,48,0}, {1,64,1}, {0,255,1}, {0,255,1} },
    { {2,92,1}, {3,12,2}, {1,8,2}, {0,255,1}, {0,255,1} },
    { {0,68,2}, {2,8,2}, {4,36,0}, {0,255,1}, {0,255,1} },
    { {3,52,0}, {2,44,1}, {1,48,1}, {0,255,1}, {0,255,1} },
    { {0,108,2}, {2,56,2}, {0,48,0}, {0,255,1}, {0,255,1} },
    { {1,20,1}, {3,8,2}, {0,80,0}, {0,255,1}, {0,255,1} },
    { {1,52,2}, {2,76,1}, {3,24,1}, {0,255,1}, {0,255,1} },
    { {0,108,0}, {3,20,0}, {4,56,1}, {0,255,1}, {0,255,1} },
    { {4,96,1}, {3,12,1}, {2,100,1}, {0,64,0}, {0,255,1} },
    { {1,20,2}, {3,56,0}, {4,60,1}, {2,4,2}, {0,255,1} },
    { {4,88,0}, {0,76,2}, {1,72,2}, {3,72,1}, {0,255,1} },
    { {0,40,1}, {3,72,0}, {2,40,0}, {1,48,1}, {0,255,1} },
    { {2,24,2}, {4,72,2}, {0,56,2}, {1,88,0}, {0,255,1} },
    { {2,88,0}, {3,32,1}, {0,56,1}, {3,4,0}, {0,255,1} },
    { {0,100,1}, {3,64,2}, {4,68,2}, {0,64,2}, {0,255,1} },
    { {2,28,0}, {1,20,2}, {0,64,2}, {4,68,2}, {0,255,1} },
    { {3,20,0}, {2,24,0}, {1,24,1}, {4,72,2}, {4,36,1} },
    { {0,44,0}, {4,4,1}, {3,108,0}, {1,48,2}, {4,36,1} },
    { {0,64,1}, {4,16,0}, {4,72,1}, {1,72,0}, {3,56,2} },
    { {0,100,1}, {0,48,2}, {4,104,1}, {3,36,2}, {2,104,2} },
    { {4,64,2}, {1,100,1}, {2,28,0}, {2,68,0}, {0,64,0} },
    { {4,20,2}, {1,24,1}, {0,72,2}, {4,72,0}, {1,80,0} },
    { {1,8,1}, {2,108,0}, {3,24,0}, {4,92,0}, {0,96,0} },
    { {4,12,1}, {3,100,2}, {4,60,0}, {3,56,1}, {1,48,1} },
    { {2,40,0}, {0,36,1}, {1,72,0}, {4,56,0}, {3,12,2} },
    { {1,72,1}, {0,64,2}, {0,108,0}, {4,68,1}, {2,40,0} },
    { {1,40,1}, {0,52,1}, {4,60,1}, {4,100,1}, {0,100,0} },
    { {0,44,2}, {1,48,0}, {2,56,0}, {0,80,2}, {1,84,0} },
    { {2,64,1}, {3,96,2}, {0,96,1}, {2,8,1}, {0,48,0} },
    { {3,44,1}, {4,48,0}, {0,40,2}, {3,92,2}, {1,32,1} },
    { {4,52,0}, {2,20,2}, {2,72,0}, {0,56,1}, {3,56,1} },
    { {4,56,1}, {2,88,1}, {0,60,0}, {3,88,1}, {2,40,1} }
};
/* alienigenas: tipo, andar, x */
static const unsigned char alien_data[NSTAGE][MAXALIEN][3] = {
    { {0,1,36}, {1,1,92}, {0,0,0}, {0,0,0}, {0,0,0}, {0,0,0} },
    { {1,3,60}, {0,3,20}, {0,0,0}, {0,0,0}, {0,0,0}, {0,0,0} },
    { {0,1,96}, {1,2,76}, {0,0,0}, {0,0,0}, {0,0,0}, {0,0,0} },
    { {0,4,84}, {1,4,48}, {0,0,0}, {0,0,0}, {0,0,0}, {0,0,0} },
    { {1,1,72}, {2,0,56}, {0,0,0}, {0,0,0}, {0,0,0}, {0,0,0} },
    { {2,4,104}, {0,1,12}, {0,0,0}, {0,0,0}, {0,0,0}, {0,0,0} },
    { {0,2,28}, {1,0,56}, {2,4,60}, {0,0,0}, {0,0,0}, {0,0,0} },
    { {3,3,40}, {0,1,60}, {1,1,88}, {0,0,0}, {0,0,0}, {0,0,0} },
    { {0,2,48}, {1,4,40}, {2,3,88}, {0,0,0}, {0,0,0}, {0,0,0} },
    { {1,3,76}, {2,2,68}, {3,3,36}, {0,0,0}, {0,0,0}, {0,0,0} },
    { {2,3,44}, {3,2,24}, {0,3,80}, {0,0,0}, {0,0,0}, {0,0,0} },
    { {3,4,40}, {0,2,84}, {1,0,72}, {0,0,0}, {0,0,0}, {0,0,0} },
    { {0,3,60}, {1,0,76}, {2,3,28}, {3,2,28}, {0,0,0}, {0,0,0} },
    { {1,1,44}, {2,2,88}, {3,4,64}, {0,4,88}, {0,0,0}, {0,0,0} },
    { {2,4,60}, {3,2,56}, {0,1,20}, {1,1,88}, {0,0,0}, {0,0,0} },
    { {3,1,24}, {0,4,40}, {1,2,36}, {2,1,60}, {0,0,0}, {0,0,0} },
    { {0,4,56}, {1,0,80}, {2,2,68}, {3,0,104}, {0,0,0}, {0,0,0} },
    { {1,3,88}, {2,2,40}, {3,1,84}, {0,0,104}, {0,0,0}, {0,0,0} },
    { {2,2,20}, {3,4,60}, {0,2,60}, {1,3,92}, {2,1,32}, {0,0,0} },
    { {3,4,76}, {0,1,76}, {1,4,40}, {2,3,40}, {3,2,60}, {0,0,0} },
    { {0,4,36}, {1,2,76}, {2,1,36}, {3,3,88}, {0,3,68}, {0,0,0} },
    { {1,1,16}, {2,1,48}, {3,4,64}, {0,3,56}, {1,4,104}, {0,0,0} },
    { {2,2,68}, {3,2,48}, {0,2,20}, {1,1,32}, {2,3,36}, {0,0,0} },
    { {3,1,76}, {0,2,60}, {1,1,56}, {2,3,84}, {3,2,88}, {0,0,0} },
    { {0,3,88}, {1,3,48}, {2,2,72}, {3,2,40}, {0,1,80}, {1,2,4} },
    { {1,2,72}, {2,4,56}, {3,2,52}, {0,1,88}, {1,3,52}, {2,3,88} },
    { {2,3,100}, {3,2,48}, {0,4,36}, {1,2,12}, {2,2,68}, {3,0,96} },
    { {3,4,52}, {0,4,76}, {1,2,64}, {2,3,20}, {3,1,48}, {0,1,24} },
    { {0,4,84}, {1,3,88}, {2,2,52}, {3,2,84}, {0,0,80}, {1,1,60} },
    { {1,1,52}, {2,3,88}, {3,2,32}, {0,3,68}, {1,2,92}, {2,4,36} },
    { {2,1,56}, {3,2,40}, {0,1,28}, {1,3,8}, {2,2,92}, {3,3,72} },
    { {3,0,64}, {0,4,28}, {1,2,32}, {2,2,4}, {3,4,76}, {0,1,80} },
    { {0,1,96}, {1,0,104}, {2,3,100}, {3,1,24}, {0,1,56}, {1,2,88} },
    { {1,2,72}, {2,0,92}, {3,3,20}, {0,2,4}, {1,3,56}, {2,4,48} },
    { {2,2,64}, {3,2,92}, {0,1,76}, {1,3,48}, {2,3,68}, {3,1,16} },
    { {3,4,52}, {0,2,36}, {1,1,64}, {2,0,104}, {3,3,76}, {0,0,64} },
    { {0,2,24}, {1,4,24}, {2,1,80}, {3,4,64}, {0,3,60}, {1,4,4} },
    { {1,3,68}, {2,2,88}, {3,1,52}, {0,2,52}, {1,0,64}, {2,1,72} },
    { {2,1,92}, {3,1,68}, {0,1,20}, {1,3,88}, {2,0,76}, {3,3,20} },
    { {3,3,72}, {0,1,88}, {1,1,60}, {2,3,20}, {3,4,76}, {0,2,60} }
};
/* perigos fixos: tipo (0 nenhum, 1 bomba, 2 prego), andar, x */
static const unsigned char hazard_data[NSTAGE][NHAZ][3] = {
    { {0,0,0}, {0,0,0}, {0,0,0} },
    { {0,0,0}, {0,0,0}, {0,0,0} },
    { {0,0,0}, {0,0,0}, {0,0,0} },
    { {0,0,0}, {0,0,0}, {0,0,0} },
    { {2,1,76}, {0,0,0}, {0,0,0} },
    { {2,3,24}, {0,0,0}, {0,0,0} },
    { {1,0,48}, {0,0,0}, {0,0,0} },
    { {1,3,88}, {0,0,0}, {0,0,0} },
    { {2,3,28}, {0,0,0}, {0,0,0} },
    { {2,0,92}, {0,0,0}, {0,0,0} },
    { {1,1,60}, {0,0,0}, {0,0,0} },
    { {1,4,68}, {0,0,0}, {0,0,0} },
    { {1,0,80}, {2,0,80}, {0,0,0} },
    { {1,2,96}, {2,4,84}, {0,0,0} },
    { {2,0,48}, {2,0,64}, {0,0,0} },
    { {1,1,28}, {2,0,88}, {0,0,0} },
    { {2,3,32}, {1,3,48}, {0,0,0} },
    { {1,2,64}, {1,0,104}, {0,0,0} },
    { {2,4,68}, {1,4,68}, {0,0,0} },
    { {2,2,72}, {2,2,64}, {0,0,0} },
    { {2,3,48}, {1,0,100}, {0,0,0} },
    { {2,4,92}, {1,4,88}, {0,0,0} },
    { {1,4,48}, {2,4,44}, {0,0,0} },
    { {1,3,64}, {1,2,88}, {0,0,0} },
    { {2,3,40}, {2,0,80}, {2,0,80} },
    { {1,0,80}, {2,0,80}, {2,0,80} },
    { {1,1,104}, {2,3,104}, {2,3,104} },
    { {1,2,72}, {1,3,8}, {1,3,8} },
    { {1,3,64}, {2,1,72}, {2,1,76} },
    { {2,3,72}, {1,3,72}, {1,2,48} },
    { {2,0,76}, {1,0,72}, {2,4,56} },
    { {2,0,80}, {1,2,12}, {1,2,16} },
    { {2,2,88}, {1,1,40}, {2,0,80} },
    { {0,0,0}, {0,0,0}, {0,0,0} },
    { {1,3,16}, {2,3,16}, {2,3,12} },
    { {1,3,36}, {2,3,40}, {1,3,36} },
    { {1,1,100}, {2,3,48}, {2,4,16} },
    { {0,0,0}, {0,0,0}, {0,0,0} },
    { {2,3,88}, {2,1,64}, {2,3,88} },
    { {1,3,52}, {1,1,72}, {2,3,56} }
};

/* ---------------- som (AY-3-8910) ----------------
 * Canal A: efeitos. Ruido no canal C: porta batendo/morte.
 * Mixer 0x5C: IOA saida (bit6=1), IOB entrada (bit7=0), tom A
 * ligado, tons B/C desligados, ruido so no C. A varredura da
 * matriz reescreve este mesmo valor no reg7. */
static int sfx_frames;
static int sfx_kind; /*1 pulo 2 doce 3 porta 4 morte 5 prendeu
                        6 fase vencida 7 engoliu/vida extra
                        8 porta fechando*/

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
    else if (kind == 3) sfx_frames = 16;
    else if (kind == 4) sfx_frames = 40;
    else if (kind == 5) sfx_frames = 36;
    else if (kind == 6) sfx_frames = 60;
    else if (kind == 7) sfx_frames = 14;
    else sfx_frames = 12;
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
        ay_tone(0, 191 - ((30 - sfx_frames) / 8) * 32, 11);
    } else if (sfx_kind == 3) {
        ay_tone(0, 420 - sfx_frames * 16, 10);         /* porta */
        ay_noise(10, 5);
    } else if (sfx_kind == 4) {
        ay_tone(0, 100 + (40 - sfx_frames) * 14, 12);  /* morte */
        ay_noise(8, 7);
    } else if (sfx_kind == 5) {
        ay_tone(0, 255 - ((36 - sfx_frames) / 9) * 42, 12);
    } else if (sfx_kind == 6) {
        ay_tone(0, 255 - ((60 - sfx_frames) / 12) * 40, 11);
    } else if (sfx_kind == 7) {
        ay_tone(0, 140 + sfx_frames * 22, 11);         /* engoliu */
    } else {
        ay_tone(0, 180 + sfx_frames * 30, 10);         /* fechando */
        ay_noise(6, 6);
    }
}

/* ---------------- estado exposto (smoke test le pelo.map) ------- */
int hero_x, hero_y;
int stage_no;                   /* fase 1..40 */
int level_no;                   /* volta completa = nivel + 1 */
unsigned int score;
int lives;
int hero_state;                 /* 0 livre, 1 na escada */
int jumps_count;
int deaths_count;
int stages_cleared;
int trapped_count;              /* presos nesta fase */
int aliens_total;               /* alienigenas desta fase */
int doors_opened;
int doors_sealed;
int candy_found;
int invuln;
int lad_x[NLAD];
int door_x[MAXDOOR], door_floor[MAXDOOR], door_handle[MAXDOOR];
int door_state[MAXDOOR];        /*0 fechada 1 abrindo 2 aberta
                                  3 fechando 4 selada*/
int door_prog[MAXDOOR];         /* 0..8 abertura */
int door_inside[MAXDOOR];
int alien_x[MAXALIEN], alien_y[MAXALIEN], alien_type[MAXALIEN];
int alien_state[MAXALIEN];      /*0 ativo 1 dentro da porta 2 fora*/
int alien_dir[MAXALIEN];
int hazard_kind[NHAZ], hazard_floor[NHAZ], hazard_x[NHAZ];
int candy_on, candy_x, candy_feet, candy_kind;

static unsigned int hi_score;
static unsigned int next_extra;
static int facing;
static int hero_vy;
static int air_vx;
static int grounded;
static int frame_no;
static int drawn_stage;
static int run_anim;
static int rng_state;
static int stage_clear_pending;
static int otapyon_jump_pending;
static int candy_timer, candy_next;
static int door_dirty[MAXDOOR];
static int alien_vy[MAXALIEN];
static int alien_grounded[MAXALIEN];
static int alien_ladder[MAXALIEN];
static int alien_climb_dir[MAXALIEN];
static int alien_door[MAXALIEN];
static int alien_timer[MAXALIEN];
static int alien_phase[MAXALIEN];

static const unsigned char floor_feet[NFLOOR] = {
    186, 152, 118, 84, 50
};
/* pontos por prender 1..6 de uma vez / por doce 0..5 */
static const unsigned int trap_points[6] = {
    100, 500, 1000, 3000, 5000, 10000
};
static const unsigned int candy_points[6] = {
    100, 500, 1000, 3000, 5000, 10000
};

static int rnd(int n)
{
    rng_state = rng_state * 25173 + 13849;
    return ((rng_state >> 8) & 0x7FFF) % n;
}

static void add_score(unsigned int points)
{
    score = (unsigned int)(score + points);
    if (score > 60000U)
        score = 60000U;
    if (score >= next_extra) {
        lives++;
        if (next_extra == 10000U)
            next_extra = 30000U;
        else
            next_extra = (unsigned int)(next_extra + 20000U);
        sfx_start(7);
    }
}

static void mirror_score(void)
{
    *(volatile unsigned char *)0x0123 =
        (unsigned char)(score / 100 > 255 ? 255 : score / 100);
    *(volatile unsigned char *)0x0124 =
        (unsigned char)(hi_score / 100 > 255 ? 255 : hi_score / 100);
}

static int plat_x(int floor_no)
{
    return plat_pat[stage_data[stage_no - 1][0]][floor_no][0];
}

static int plat_w(int floor_no)
{
    return plat_pat[stage_data[stage_no - 1][0]][floor_no][1];
}

static int support_at(int cx, int feet)
{
    int f;
    for (f = 0; f < NFLOOR; f++) {
        if (floor_feet[f] == feet) {
            if (cx >= plat_x(f)) {
                if (cx < plat_x(f) + plat_w(f))
                    return 1;
            }
            return 0;
        }
    }
    return 0;
}

static int floor_of_feet(int feet)
{
    int f, best = 0, best_d = 999;
    for (f = 0; f < NFLOOR; f++) {
        int d = feet - floor_feet[f];
        if (d < 0)
            d = -d;
        if (d < best_d) {
            best_d = d;
            best = f;
        }
    }
    return best;
}

static void setup_stage(void)
{
    int i, si = stage_no - 1;
    aliens_total = stage_data[si][1];
    for (i = 0; i < NLAD; i++)
        lad_x[i] = lad_data[si][i];
    for (i = 0; i < MAXDOOR; i++) {
        door_floor[i] = door_data[si][i][0];
        door_x[i] = door_data[si][i][1];
        door_handle[i] = (int)door_data[si][i][2] - 1;
        door_state[i] = 0;
        door_prog[i] = 0;
        door_inside[i] = 0;
        door_dirty[i] = 0;
    }
    for (i = 0; i < MAXALIEN; i++) {
        alien_type[i] = alien_data[si][i][0];
        alien_x[i] = alien_data[si][i][2];
        alien_y[i] = floor_feet[alien_data[si][i][1]] - ALIEN_H;
        alien_state[i] = i < aliens_total ? 0 : 2;
        alien_dir[i] = alien_x[i] > 64 ? -1 : 1;
        alien_vy[i] = 0;
        alien_grounded[i] = 1;
        alien_ladder[i] = -1;
        alien_climb_dir[i] = 0;
        alien_door[i] = -1;
        alien_timer[i] = 0;
        alien_phase[i] = i * 3;
    }
    for (i = 0; i < NHAZ; i++) {
        hazard_kind[i] = hazard_data[si][i][0];
        hazard_floor[i] = hazard_data[si][i][1];
        hazard_x[i] = hazard_data[si][i][2];
    }
    hero_x = stage_data[si][2];
    hero_y = floor_feet[stage_data[si][3]] - HERO_H;
    facing = 1;
    hero_vy = 0;
    air_vx = 0;
    grounded = 1;
    hero_state = 0;
    invuln = 75;
    trapped_count = 0;
    stage_clear_pending = 0;
    otapyon_jump_pending = 0;
    candy_on = 0;
    candy_timer = 0;
    candy_next = 420 + rnd(300);
    drawn_stage = stage_no;
}

/* save-under: bytes da VRAM sob cada entidade, restaurados ao
 * apagar (desenho incremental). Slots: 0 heroi, 1-6
 * alienigenas, 7 doce. */
#define NSAVE 8
static unsigned char save_mem[NSAVE * 56];
static unsigned char save_bx[NSAVE], save_y[NSAVE], save_h[NSAVE],
                     save_on[NSAVE];

static void save_under(int slot, int x, int y, int h)
{
    int bx = x >> 2, r;
    unsigned char *dst = save_mem + slot * 56;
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
    const unsigned char *src = save_mem + slot * 56;
    if (!save_on[slot])
        return;
    save_on[slot] = 0;
    dst = (unsigned char *)(0x8000 + save_y[slot] * 32 +
                            save_bx[slot]);
    for (r = 0; r < save_h[slot]; r++, dst += 32, src += 4)
        memcpy(dst, src, 4);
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

/* ---------------- HUD, portas e cena ---------------- */
static int hud_score, hud_lives, hud_stage, hud_left, hud_level;

static void draw_hud(int force)
{
    int i, left;
    if (force) {
        rect_fast(0, 0, 128, HUD_H, COL_BLUE);
        rect_fast(0, HUD_H - 1, 128, 1, COL_GREEN);
        draw_text(2, 2, "PONTOS", COL_GREEN, 1);
        draw_text(62, 2, "VIDAS", COL_GREEN, 1);
        draw_text(2, 8, "FASE", COL_GREEN, 1);
        draw_text(40, 8, "RESTAM", COL_GREEN, 1);
        draw_text(84, 8, "NIVEL", COL_GREEN, 1);
        hud_score = hud_lives = hud_stage = hud_left = -1;
        hud_level = -1;
    }
    if ((int)score != hud_score) {
        hud_score = (int)score;
        rect_fast(28, 2, 20, 5, COL_BLUE);
        draw_num(28, 2, score, 5, COL_YELLOW);
        mirror_score();
    }
    if (lives != hud_lives) {
        hud_lives = lives;
        rect_fast(86, 1, 40, 6, COL_BLUE);
        for (i = 0; i < lives; i++) {
            if (i < 6) {
                rect_fast(86 + i * 6, 2, 4, 2, COL_GREEN);
                rect_fast(86 + i * 6, 4, 4, 2, COL_YELLOW);
            }
        }
    }
    if (stage_no != hud_stage) {
        hud_stage = stage_no;
        rect_fast(20, 8, 8, 5, COL_BLUE);
        draw_num(20, 8, (unsigned int)stage_no, 2, COL_YELLOW);
    }
    left = aliens_total - trapped_count;
    if (left != hud_left) {
        hud_left = left;
        rect_fast(66, 8, 8, 5, COL_BLUE);
        draw_num(66, 8, (unsigned int)left, 1, COL_YELLOW);
    }
    if (level_no != hud_level) {
        hud_level = level_no;
        rect_fast(106, 8, 8, 5, COL_BLUE);
        draw_num(106, 8, (unsigned int)level_no, 2, COL_YELLOW);
    }
}

/* desenha uma porta (12x22) sobre o fundo ja limpo */
static void draw_door(int i)
{
    int x = door_x[i];
    int feet = floor_feet[door_floor[i]];
    int top = feet - 22;
    int panel_w, k;
    rect_fast(x, top, 2, 22, COL_YELLOW);          /* batentes */
    rect_fast(x + 10, top, 2, 22, COL_YELLOW);
    rect_fast(x, top, 12, 3, COL_YELLOW);          /* verga */
    rect_fast(x + 2, top + 3, 8, 19, COL_BLUE);    /* interior */
    if (door_state[i] == 4) {                      /* selada */
        rect_fast(x + 2, top + 3, 8, 19, COL_RED);
        for (k = 0; k < 8; k++) {
            plot(x + 2 + k, top + 5 + k * 2, COL_GREEN);
            plot(x + 9 - k, top + 5 + k * 2, COL_GREEN);
        }
        rect_fast(x + 3, top + 7, 2, 2, COL_YELLOW);  /* olhos */
        rect_fast(x + 7, top + 7, 2, 2, COL_YELLOW);
        return;
    }
    panel_w = 8 - door_prog[i];                    /* folha corre */
    if (panel_w > 0) {
        rect_fast(x + 2, top + 3, panel_w, 19, COL_RED);
        rect_fast(x + 2, top + 9, panel_w, 2, COL_YELLOW);
        rect_fast(x + 2, top + 16, panel_w, 2, COL_YELLOW);
    }
    if (door_inside[i] > 0) {                      /* olhos dentro */
        rect_fast(x + 4, top + 7, 2, 2, COL_YELLOW);
        rect_fast(x + 8, top + 7, 2, 2, COL_YELLOW);
    }
    /* macaneta: lado de onde se abre a porta */
    if (door_handle[i] <= 0)
        rect_fast(x + 1, top + 12, 2, 3, COL_GREEN);
    if (door_handle[i] >= 0)
        rect_fast(x + 9, top + 12, 2, 3, COL_GREEN);
}

static void redraw_door(int i)
{
    int feet = floor_feet[door_floor[i]];
    rect_fast(door_x[i] - 1, feet - 22, 14, 22, COL_BLUE);
    draw_door(i);
    door_dirty[i] = 0;
}

/* cena inteira: so na troca de fase (transicao) */
static void draw_scene(void)
{
    int i, f, x, y;
    draw_hud(1);
    rect_fast(0, HUD_H, 128, 192 - HUD_H, COL_BLUE);     /* fundo */
    for (y = 26; y < 186; y += 17)                       /* tijolos */
        for (x = 4 + ((y >> 4) & 1) * 8; x < 124; x += 16)
            rect_fast(x, y, 6, 1, COL_GREEN);
    /* escadas (atras das plataformas) */
    for (i = 0; i < NLAD; i++) {
        int lx = lad_x[i];
        int lb, lt;
        if (lx == 255)
            continue;
        lb = floor_feet[i >> 1];
        lt = floor_feet[(i >> 1) + 1];
        rect_fast(lx, lt, 1, lb - lt, COL_GREEN);
        rect_fast(lx + 7, lt, 1, lb - lt, COL_GREEN);
        for (y = lt + 3; y < lb; y += 6)
            rect_fast(lx, y, 8, 1, COL_YELLOW);
    }
    /* plataformas */
    for (f = 0; f < NFLOOR; f++) {
        int px = plat_x(f), pw = plat_w(f), pf = floor_feet[f];
        rect_fast(px, pf, pw, 3, COL_YELLOW);
        rect_fast(px, pf + 3, pw, 2, COL_RED);
        for (x = px + 4; x < px + pw - 2; x += 12)
            rect_fast(x, pf + 5, 2, 4, COL_RED);
    }
    /* portas e perigos fixos */
    for (i = 0; i < MAXDOOR; i++)
        if (door_x[i] != 255)
            draw_door(i);
    for (i = 0; i < NHAZ; i++) {
        int feet = floor_feet[hazard_floor[i]];
        if (hazard_kind[i] == 1)
            blit_sprite(hazard_x[i], feet - 10, 3, 10, spr_bomb, 0);
        else if (hazard_kind[i] == 2)
            blit_sprite(hazard_x[i], feet - 10, 2, 10, spr_nail, 0);
    }
}

/* ---------------- entidades: apagar / desenhar ------------------- */
static void erase_entities(void)
{
    int slot;
    for (slot = NSAVE - 1; slot >= 0; slot--)
        restore_under(slot);
}

static const unsigned char *alien_sprite(int type)
{
    if (type == 0) return spr_alien0;
    if (type == 1) return spr_alien1;
    if (type == 2) return spr_alien2;
    return spr_alien3;
}

static void draw_entities(void)
{
    int i, hx;
    if (candy_on) {
        int blink = 0;
        if (candy_timer < 90) {
            if ((frame_no >> 2) & 1)
                blink = 1;
        }
        if (!blink) {
            save_under(7, candy_x - 1, candy_feet - 8, 8);
            blit_sprite(candy_x, candy_feet - 8, 3, 8, spr_candy, 0);
            rect_fast(candy_x + 4, candy_feet - 6, 4, 4,
                      (unsigned char)(candy_kind & 3));
        }
    }
    for (i = 0; i < MAXALIEN; i++) {
        if (alien_state[i] != 0)
            continue;
        save_under(1 + i, alien_x[i] - 1, alien_y[i], ALIEN_H);
        blit_sprite(alien_x[i], alien_y[i], 3, ALIEN_H,
                    alien_sprite(alien_type[i]), alien_dir[i] < 0);
    }
    if (invuln > 0) {
        if ((frame_no >> 2) & 1)
            return;                         /* piscada ao renascer */
    }
    hx = hero_x;
    if (hx < 1) hx = 1;
    if (hx > 117) hx = 117;
    save_under(0, hx - 1, hero_y, HERO_H);
    if (hero_state == 1)
        blit_sprite(hx - 1, hero_y, 3, HERO_H, spr_hero2,
                    (frame_no >> 3) & 1);
    else if (!grounded)
        blit_sprite(hx - 1, hero_y, 3, HERO_H, spr_hero1,
                    facing < 0);
    else if (run_anim) {
        if ((frame_no >> 2) & 1)
            blit_sprite(hx - 1, hero_y, 3, HERO_H, spr_hero1,
                        facing < 0);
        else
            blit_sprite(hx - 1, hero_y, 3, HERO_H, spr_hero2,
                        facing < 0);
    } else
        blit_sprite(hx - 1, hero_y, 3, HERO_H, spr_hero2,
                    facing < 0);
}

/* ---------------- portas: abrir, fechar, prender ----------------- */
/* sentido em que o heroi abre a porta i (0 se ainda nao sabe) */
static int door_open_dir(int i)
{
    if (door_handle[i] < 0)
        return 1;       /* macaneta a esquerda: abre p/ direita */
    if (door_handle[i] > 0)
        return -1;      /* macaneta a direita: abre p/ esquerda */
    return 0;           /* dos dois lados */
}

static void hero_cross_door(int prev_cx, int cx, int feet)
{
    int i;
    for (i = 0; i < MAXDOOR; i++) {
        int center, dir = 0, open_dir;
        if (door_x[i] == 255)
            continue;
        if (floor_feet[door_floor[i]] != feet)
            continue;
        if (door_state[i] == 4)
            continue;                       /* selada nao reabre */
        center = door_x[i] + 6;
        if (prev_cx < center) {
            if (cx >= center)
                dir = 1;
        } else if (prev_cx > center) {
            if (cx <= center)
                dir = -1;
        }
        if (dir == 0)
            continue;
        open_dir = door_open_dir(i);
        if (open_dir == 0) {
            /* porta dos dois lados vira de um lado so */
            door_handle[i] = -dir;
            open_dir = dir;
            door_dirty[i] = 1;
        }
        if (dir == open_dir) {
            if (door_state[i] == 0) {
                door_state[i] = 1;
                doors_opened++;
                door_dirty[i] = 1;
                sfx_start(3);
            } else if (door_state[i] == 3) {
                door_state[i] = 1;          /* reabre fechando */
                door_dirty[i] = 1;
                sfx_start(3);
            }
        } else {
            if (door_state[i] == 2) {
                door_state[i] = 3;
                door_dirty[i] = 1;
                sfx_start(8);
            } else if (door_state[i] == 1) {
                door_state[i] = 3;
                door_dirty[i] = 1;
                sfx_start(8);
            }
        }
    }
}

static void update_doors(void)
{
    int i, j;
    for (i = 0; i < MAXDOOR; i++) {
        if (door_x[i] == 255)
            continue;
        if (door_state[i] == 1) {
            if (door_prog[i] < 8) {
                door_prog[i]++;
                door_dirty[i] = 1;
            }
            if (door_prog[i] >= 8)
                door_state[i] = 2;
        } else if (door_state[i] == 3) {
            if (door_prog[i] > 0) {
                door_prog[i]--;
                door_dirty[i] = 1;
            }
            if (door_prog[i] <= 0) {
                if (door_inside[i] > 0) {
                    int n = door_inside[i];
                    door_state[i] = 4;      /* selada p/ sempre */
                    doors_sealed++;
                    trapped_count += n;
                    door_inside[i] = 0;
                    for (j = 0; j < MAXALIEN; j++) {
                        if (alien_state[j] == 1) {
                            if (alien_door[j] == i)
                                alien_state[j] = 2;
                        }
                    }
                    add_score(trap_points[n - 1]);
                    sfx_start(5);
                    door_dirty[i] = 1;
                    if (trapped_count >= aliens_total)
                        stage_clear_pending = 1;
                } else {
                    door_state[i] = 0;      /* fechou vazia */
                    door_dirty[i] = 1;
                }
            }
        }
    }
}

/* alienigena cruzando a porta aberta no sentido de entrada
 * (contrario ao de abertura) entra e fica la dentro um tempo */
static void alien_cross_door(int a, int prev_cx, int cx, int feet)
{
    int i;
    for (i = 0; i < MAXDOOR; i++) {
        int center, dir = 0, entry_dir;
        if (door_x[i] == 255)
            continue;
        if (door_state[i] != 2)
            continue;                       /* so porta bem aberta */
        if (floor_feet[door_floor[i]] != feet)
            continue;
        center = door_x[i] + 6;
        if (prev_cx < center) {
            if (cx >= center)
                dir = 1;
        } else if (prev_cx > center) {
            if (cx <= center)
                dir = -1;
        }
        entry_dir = -door_open_dir(i);
        if (dir == entry_dir) {
            if (dir != 0) {
                alien_state[a] = 1;
                alien_door[a] = i;
                alien_timer[a] = 110;
                door_inside[i]++;
                door_dirty[i] = 1;
                sfx_start(7);
                return;
            }
        }
    }
}

/* ---------------- alienigenas ---------------- */
static int aliens_remaining(void)
{
    int i, n = 0;
    for (i = 0; i < MAXALIEN; i++)
        if (alien_state[i] != 2)
            n++;
    return n;
}

static int alien_speed(int a)
{
    int sp = 10 + stage_no / 6 + (level_no - 1) * 2;
    if (alien_type[a] == 2)
        sp -= 1;
    if (alien_type[a] == 3)
        sp += 1;
    if (aliens_remaining() <= 1)
        sp = 16;                    /* o ultimo acelera */
    if (sp > 17)
        sp = 17;
    return sp;
}

/* escada do vao gap (liga o andar gap ao gap+1) p/ o alienigena */
static int choose_ladder(int a, int gap)
{
    int i0 = gap * 2, i1 = gap * 2 + 1;
    int cx = alien_x[a] + 6;
    int hero_cx = hero_x + HERO_W / 2;
    if (lad_x[i0] == 255)
        return i1;
    if (lad_x[i1] == 255)
        return i0;
    if (alien_type[a] == 2) {
        /* Invekun: caminho torto, escada longe do heroi */
        int d0 = lad_x[i0] + 4 - hero_cx;
        int d1 = lad_x[i1] + 4 - hero_cx;
        if (d0 < 0) d0 = -d0;
        if (d1 < 0) d1 = -d1;
        return d0 > d1 ? i0 : i1;
    }
    {
        int d0 = lad_x[i0] + 4 - cx;
        int d1 = lad_x[i1] + 4 - cx;
        if (d0 < 0) d0 = -d0;
        if (d1 < 0) d1 = -d1;
        return d0 < d1 ? i0 : i1;
    }
}

static void update_alien(int a)
{
    int cx, feet, hero_cx, hero_floor, floor_no;
    if (alien_state[a] == 2)
        return;
    if (alien_state[a] == 1) {              /* dentro da porta */
        int d = alien_door[a];
        if (alien_timer[a] > 0)
            alien_timer[a]--;
        if (alien_timer[a] <= 0) {
            if (door_state[d] == 2) {       /* sai pelo outro lado */
                int entry_dir = -door_open_dir(d);
                alien_state[a] = 0;
                alien_x[a] = door_x[d] + 6 - 6 + entry_dir * 4;
                alien_y[a] = floor_feet[door_floor[d]] - ALIEN_H;
                alien_dir[a] = entry_dir;
                alien_grounded[a] = 1;
                alien_ladder[a] = -1;
                alien_vy[a] = 0;
                door_inside[d]--;
                door_dirty[d] = 1;
            }
        }
        return;
    }

    hero_cx = hero_x + HERO_W / 2;
    feet = alien_y[a] + ALIEN_H;
    cx = alien_x[a] + 6;

    if (alien_ladder[a] >= 0) {             /* subindo/descendo */
        int gap = alien_ladder[a] >> 1;
        int target = alien_climb_dir[a] < 0 ?
            floor_feet[gap + 1] : floor_feet[gap];
        alien_y[a] += alien_climb_dir[a];
        feet = alien_y[a] + ALIEN_H;
        if (alien_climb_dir[a] < 0) {
            if (feet <= target) {
                alien_y[a] = target - ALIEN_H;
                alien_ladder[a] = -1;
                alien_grounded[a] = 1;
            }
        } else {
            if (feet >= target) {
                alien_y[a] = target - ALIEN_H;
                alien_ladder[a] = -1;
                alien_grounded[a] = 1;
            }
        }
        return;
    }

    if (!alien_grounded[a]) {               /* caindo/pulando */
        int prev_feet = feet, f;
        alien_phase[a] += alien_speed(a);
        while (alien_phase[a] >= 10) {
            alien_phase[a] -= 10;
            alien_x[a] += alien_dir[a];
        }
        if (alien_x[a] < 0) alien_x[a] = 0;
        if (alien_x[a] > 116) alien_x[a] = 116;
        alien_y[a] += alien_vy[a];
        if ((frame_no & 1) == 0) {
            if (alien_vy[a] < 6)
                alien_vy[a]++;
        }
        feet = alien_y[a] + ALIEN_H;
        cx = alien_x[a] + 6;
        if (alien_vy[a] >= 0) {
            for (f = 0; f < NFLOOR; f++) {
                int pf = floor_feet[f];
                if (prev_feet <= pf) {
                    if (feet >= pf) {
                        if (support_at(cx, pf)) {
                            alien_y[a] = pf - ALIEN_H;
                            alien_grounded[a] = 1;
                            alien_vy[a] = 0;
                            break;
                        }
                    }
                }
            }
        }
        if (feet > 200) {                   /* caiu no vao: volta */
            alien_x[a] = 8 + rnd(100);
            alien_y[a] = floor_feet[4] - ALIEN_H;
            alien_vy[a] = 0;
        }
        return;
    }

    /* no chao: decide o rumo (perseguicao deterministica) */
    floor_no = floor_of_feet(feet);
    hero_floor = floor_of_feet(hero_y + HERO_H);
    if (alien_type[a] == 3) {
        if (otapyon_jump_pending) {         /* Otapyon pula junto */
            alien_grounded[a] = 0;
            alien_vy[a] = -6;
            return;
        }
    }
    if (floor_no != hero_floor) {
        int gap = floor_no < hero_floor ? floor_no : floor_no - 1;
        int lad = choose_ladder(a, gap);
        int lad_cx = lad_x[lad] + 4;
        if (cx >= lad_cx - 2) {
            if (cx <= lad_cx + 2) {
                alien_x[a] = lad_cx - 6;
                alien_ladder[a] = lad;
                alien_climb_dir[a] = floor_no < hero_floor ? -1 : 1;
                alien_grounded[a] = 0;
                return;
            }
        }
        alien_dir[a] = lad_cx > cx ? 1 : -1;
    } else {
        if (hero_cx > cx + 1)
            alien_dir[a] = 1;
        else if (hero_cx < cx - 1)
            alien_dir[a] = -1;
    }

    {
        int prev_cx = cx;
        alien_phase[a] += alien_speed(a);
        while (alien_phase[a] >= 10) {
            alien_phase[a] -= 10;
            alien_x[a] += alien_dir[a];
        }
        if (alien_x[a] < 0) alien_x[a] = 0;
        if (alien_x[a] > 116) alien_x[a] = 116;
        cx = alien_x[a] + 6;
        alien_cross_door(a, prev_cx, cx, feet);
        if (alien_state[a] != 0)
            return;
        if (!support_at(cx, feet)) {        /* saiu da borda */
            alien_grounded[a] = 0;
            alien_vy[a] = 1;
        }
    }
}

static void update_aliens(void)
{
    int a;
    for (a = 0; a < MAXALIEN; a++)
        update_alien(a);
    otapyon_jump_pending = 0;
}

/* ---------------- doce que aparece e some ---------------- */
static void update_candy(void)
{
    if (candy_on) {
        candy_timer--;
        if (candy_timer <= 0) {
            candy_on = 0;
            candy_next = 500 + rnd(400);
        }
        return;
    }
    if (candy_next > 0) {
        candy_next--;
        return;
    }
    {
        int f = rnd(NFLOOR);
        int px = plat_x(f), pw = plat_w(f);
        int roll = rnd(100);
        candy_feet = floor_feet[f];
        candy_x = px + 4 + rnd(pw - 16);
        if (roll < 50) candy_kind = 0;
        else if (roll < 75) candy_kind = 1;
        else if (roll < 88) candy_kind = 2;
        else if (roll < 96) candy_kind = 3;
        else if (roll < 99) candy_kind = 4;
        else candy_kind = 5;
        candy_on = 1;
        candy_timer = 600;
    }
}

/* ---------------- heroi ----------------
 * devolve: 0 normal, 1 morreu */
static int ladder_at(int cx, int feet, int going_up)
{
    int i;
    for (i = 0; i < NLAD; i++) {
        int lx = lad_x[i];
        int lb, lt;
        if (lx == 255)
            continue;
        lb = floor_feet[i >> 1];
        lt = floor_feet[(i >> 1) + 1];
        if (cx >= lx - 2) {
            if (cx <= lx + 10) {
                if (going_up) {
                    if (feet == lb)
                        return i;
                } else {
                    if (feet == lt)
                        return i;
                }
            }
        }
    }
    return -1;
}

static int update_hero(int input, int jump_edge)
{
    int cx = hero_x + HERO_W / 2;
    int feet = hero_y + HERO_H;
    int i, lad;
    run_anim = 0;

    if (hero_state == 1) {                  /* na escada */
        lad = -1;
        for (i = 0; i < NLAD; i++) {
            if (lad_x[i] == hero_x + 1)
                lad = i;
        }
        if (lad < 0) {
            hero_state = 0;
            grounded = 0;
            hero_vy = 1;
            return 0;
        }
        if (input & MOVE_UP)
            hero_y -= 2;
        if (input & MOVE_DOWN)
            hero_y += 2;
        feet = hero_y + HERO_H;
        if (feet <= floor_feet[(lad >> 1) + 1]) {
            hero_y = floor_feet[(lad >> 1) + 1] - HERO_H;
            hero_state = 0;
            grounded = 1;
            hero_vy = 0;
        } else if (feet >= floor_feet[lad >> 1]) {
            hero_y = floor_feet[lad >> 1] - HERO_H;
            hero_state = 0;
            grounded = 1;
            hero_vy = 0;
        } else if (jump_edge) {
            if (input & MOVE_FIRE) {        /* pula da escada */
                hero_state = 0;
                grounded = 0;
                hero_vy = -5;
                air_vx = 0;
                if (input & MOVE_LEFT) air_vx = -2;
                if (input & MOVE_RIGHT) air_vx = 2;
                jumps_count++;
                otapyon_jump_pending = 1;
                sfx_start(1);
            }
        } else if (input & (MOVE_LEFT | MOVE_RIGHT)) {
            if (support_at(cx, feet)) {     /* sai de lado */
                hero_state = 0;
                grounded = 1;
                hero_vy = 0;
            }
        }
        return 0;
    }

    /* entrar na escada: cima no pe dela, baixo no topo dela */
    if (grounded) {
        if (input & MOVE_UP) {
            lad = ladder_at(cx, feet, 1);
            if (lad >= 0) {
                hero_state = 1;
                hero_x = lad_x[lad] - 1;
                hero_y -= 2;
                return 0;
            }
        }
        if (input & MOVE_DOWN) {
            lad = ladder_at(cx, feet, 0);
            if (lad >= 0) {
                hero_state = 1;
                hero_x = lad_x[lad] - 1;
                hero_y += 2;
                return 0;
            }
        }
    }

    /* horizontal (cruzando a porta abre/fecha, no chao) */
    {
        int vx = 0;
        int prev_cx = cx;
        if (input & MOVE_LEFT) { vx = -2; facing = -1; }
        if (input & MOVE_RIGHT) { vx = 2; facing = 1; }
        if (!grounded) {
            if (vx == 0)
                vx = air_vx;
        }
        if (vx != 0) {
            if (grounded)
                run_anim = 1;
        }
        hero_x += vx;
        if (hero_x < 0) hero_x = 0;
        if (hero_x > 118) hero_x = 118;
        cx = hero_x + HERO_W / 2;
        if (grounded)
            hero_cross_door(prev_cx, cx, feet);
    }
    feet = hero_y + HERO_H;

    /* pulo (fora da escada): por cima dos alienigenas */
    if (jump_edge) {
        if (grounded) {
            grounded = 0;
            hero_vy = -6;
            air_vx = 0;
            if (input & MOVE_RIGHT) air_vx = 2;
            if (input & MOVE_LEFT) air_vx = -2;
            jumps_count++;
            otapyon_jump_pending = 1;
            sfx_start(1);
        }
    }

    if (!grounded) {
        int prev_feet = feet;
        int prev_head = hero_y;
        int f;
        hero_y += hero_vy;
        if ((frame_no & 1) == 0) {
            if (hero_vy < 6)
                hero_vy++;
        }
        feet = hero_y + HERO_H;
        if (hero_vy >= 0) {                 /* pouso */
            for (f = 0; f < NFLOOR; f++) {
                int pf = floor_feet[f];
                if (prev_feet <= pf) {
                    if (feet >= pf) {
                        if (support_at(cx, pf)) {
                            hero_y = pf - HERO_H;
                            grounded = 1;
                            hero_vy = 0;
                            air_vx = 0;
                            feet = pf;
                            break;
                        }
                    }
                }
            }
        } else {                            /* teto da plataforma */
            for (f = 0; f < NFLOOR; f++) {
                int pf = floor_feet[f];
                if (prev_head >= pf + 5) {
                    if (hero_y < pf + 5) {
                        if (cx >= plat_x(f)) {
                            if (cx < plat_x(f) + plat_w(f)) {
                                hero_y = pf + 5;
                                hero_vy = 1;
                                break;
                            }
                        }
                    }
                }
            }
        }
    } else {
        if (!support_at(cx, feet)) {        /* saiu da borda */
            grounded = 0;
            hero_vy = 1;
            air_vx = 0;
        }
    }
    feet = hero_y + HERO_H;
    if (feet > 196)
        return 1;                           /* caiu no vao */

    /* doce */
    if (candy_on) {
        if (boxes_overlap(hero_x, hero_y, HERO_W, HERO_H,
                          candy_x, candy_feet - 8, 12, 8)) {
            candy_on = 0;
            candy_next = 500 + rnd(400);
            candy_found++;
            add_score(candy_points[candy_kind]);
            sfx_start(2);
        }
    }

    if (invuln <= 0) {
        /* alienigena encostou: morreu (pule por cima) */
        for (i = 0; i < MAXALIEN; i++) {
            if (alien_state[i] == 0) {
                if (boxes_overlap(hero_x + 1, hero_y + 2,
                                  HERO_W - 2, HERO_H - 2,
                                  alien_x[i] + 1, alien_y[i] + 1,
                                  10, ALIEN_H - 1))
                    return 1;
            }
        }
        /* bomba e prego tambem matam */
        for (i = 0; i < NHAZ; i++) {
            int hfeet = floor_feet[hazard_floor[i]];
            if (hazard_kind[i] == 1) {
                if (boxes_overlap(hero_x + 1, hero_y + 2,
                                  HERO_W - 2, HERO_H - 2,
                                  hazard_x[i] + 1, hfeet - 10,
                                  10, 10))
                    return 1;
            } else if (hazard_kind[i] == 2) {
                if (boxes_overlap(hero_x + 1, hero_y + 2,
                                  HERO_W - 2, HERO_H - 2,
                                  hazard_x[i] + 1, hfeet - 10,
                                  6, 10))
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
        if (hero_y < 178)
            hero_y++;
        draw_entities();
        sfx_tick(1);
        frame_wait();
        frame_no++;
    }
    sound_off();
}

/* joga uma partida; devolve quando acabam as vidas */
static void play_game(void)
{
    int prev_input = 0xFFFF;
    static unsigned int last_ticks;

    score = 0;
    lives = 3;
    level_no = 1;
    stage_no = 1;
    jumps_count = 0;
    deaths_count = 0;
    stages_cleared = 0;
    doors_opened = 0;
    doors_sealed = 0;
    candy_found = 0;
    next_extra = 10000U;
    rng_state = (int)ticks | 1;
    setup_stage();
    draw_scene();
    last_ticks = ticks;

    while (lives > 0) {
        int input, dt, step, result = 0, i;
        unsigned int now = ticks;
        dt = (int)((now - last_ticks) / 12U);
        last_ticks = now;
        if (dt < 1) dt = 1;
        if (dt > 3) dt = 3;
        frame_no++;
        if (frame_no > 30000)
            frame_no = 0;

        if (stage_no != drawn_stage) {  /* poke/transicao externa */
            setup_stage();
            draw_scene();
        }
        input = read_input();
        erase_entities();
        for (step = 0; step < dt; step++) {
            int jump_edge = 0;
            if (step == 0) {
                if (input & (MOVE_UP | MOVE_FIRE)) {
                    if (!(prev_input & (MOVE_UP | MOVE_FIRE)))
                        jump_edge = 1;
                }
            }
            if (result == 0)
                result = update_hero(input, jump_edge);
            update_aliens();
            update_doors();
            update_candy();
            if (invuln > 0)
                invuln--;
        }
        prev_input = input;
        for (i = 0; i < MAXDOOR; i++)
            if (door_dirty[i])
                redraw_door(i);

        if (stage_clear_pending) {          /* todos presos */
            stages_cleared++;
            draw_entities();
            draw_hud(0);
            sfx_start(6);
            {
                int k;
                for (k = 0; k < 50; k++) {
                    sfx_tick(1);
                    frame_wait();
                    frame_no++;
                }
            }
            sound_off();
            stage_no++;
            if (stage_no > NSTAGE) {
                stage_no = 1;
                level_no++;
            }
            setup_stage();
            draw_scene();
            prev_input = 0xFFFF;
            continue;
        }
        if (result == 1) {                  /* morreu */
            lives--;
            deaths_count++;
            draw_hud(0);
            death_animation();
            if (lives <= 0)
                return;
            setup_stage();      /* fase recomeca, portas de novo */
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
    stage_no = 1;
    level_no = 1;
    score = 0;
    lives = 3;
    setup_stage();
    invuln = 0;
    draw_scene();
    rect_fast(0, 0, 128, HUD_H, COL_BLUE);
    rect_fast(10, 14, 108, 50, COL_BLUE);
    draw_text_c(18, "DOOR DOOR", COL_RED, 3);
    draw_text_c(16, "DOOR DOOR", COL_YELLOW, 3);
    draw_text_c(38, "MC-1000 PL48", COL_GREEN, 2);
    draw_text_c(52, "ROM B + 48 KB", COL_YELLOW, 1);
    /* uma porta aberta de amostra, com olhos dentro */
    door_state[0] = 2;
    door_prog[0] = 8;
    door_inside[0] = 1;
    redraw_door(0);
    draw_entities();
    rect_fast(0, 128, 128, 52, COL_BLUE);
    draw_text_c(131, "PRENDA OS ALIENIGENAS", COL_YELLOW, 1);
    draw_text_c(140, "ATRAS DAS PORTAS", COL_YELLOW, 1);
    draw_text_c(149, "MACANETA INDICA O LADO", COL_GREEN, 1);
    draw_text_c(158, "O P CORRE Q SOBE A DESCE", COL_GREEN, 1);
    draw_text_c(167, "40 FASES - PULE OS BICHOS", COL_GREEN, 1);
    if (hi_score > 0) {
        draw_text(30, 176, "RECORDE", COL_GREEN, 1);
        draw_num(62, 176, hi_score, 5, COL_YELLOW);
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
            rect_fast(8, 179, 112, 7, COL_BLUE);
            if ((frame_no >> 4) & 1)
                draw_text_c(180, "M TECLADO - FOGO JOYSTICK",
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
    draw_text(26, 96, "FASES", COL_GREEN, 1);
    draw_num(54, 96, (unsigned int)stages_cleared, 2, COL_YELLOW);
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
