/*
 * SPACE ENEMY MC-1000 - conversao homebrew para o CCE MC-1000
 * ------------------------------------------------------------
 * Recriacao original, escrita do zero em C (z88dk, alvo +mc1000),
 * inspirada no Space Enemy da ASCII (AX-6, 1982) para o NEC
 * PC-6001 em Mode 1: tiro espacial em que a nave defende a base
 * de ondas de inimigos que mergulham e atiram. Nenhuma ROM,
 * codigo, desenho ou som do original foi copiado; sprites, sons
 * e regras de detalhe sao originais. Sequencia 10 do conjunto
 * "Jogos PC 6001 - MC 1000", pedido de Marcelo Coelho Silva em
 * 2026-12-18. Nao confundir com o Space Enemy avulso em Mode 4.
 * Preparado pelo Dr. Marcelo Coelho Silva, advogado OAB-ES 28266.
 *
 * Identidade propria no conjunto (diferente dos Invaders): a
 * formacao nao marcha de lado descendo degrau a degrau nem ha
 * escudos erodiveis. Ela paira balancando no topo e os inimigos
 * se desprendem um a um em mergulhos curvos, atirando mirado
 * durante a descida: o mergulho de passagem puxa para cima e
 * volta ao seu lugar na formacao; o mergulho kamikaze (piscando
 * em vermelho) mira uma das tres cupulas da base e bate nela.
 * A nave tem dois tiros simultaneos, move-se tambem na vertical
 * numa faixa de defesa e perde o jogo se as tres cupulas cairem,
 * mesmo com vidas sobrando.
 *
 * Motor reaproveitado dos portes anteriores (Freeway/H.E.R.O./
 * Pitfall! MC-1000, provados no MAME4droid do Marcelo):
 *  - Modo de jogo do MC-1000: fita principal -subtype=gaming
 *    (TLOAD, origem 0x0100, entrada 0x0200), pagina de variaveis
 *    0x0100-0x01FF reinicializada na partida, placar espelhado em
 *    MC_SCOREA/MC_SCOREB (pontos/10) e IRQ da ROM NAO encadeada.
 *  - MC6847 em CG6: 128x192, 4 cores, VRAM em 0x8000, porta
 *    0x80 = 0x98 (CSS=0: verde/amarelo/azul/vermelho). CSS=0 e o
 *    certo aqui: o azul faz o espaco (o CG6 nao tem preto), o
 *    verde e a nave e os batedores, o amarelo sao os cacadores e
 *    as cupulas da base e o vermelho sao os comandantes, o
 *    kamikaze piscante e o perigo. O CSS=1 (buff/ciano/magenta/
 *    laranja) daria espaco magenta e tiraria verde e vermelho.
 *  - Desenho incremental com save-under: a cena (estrelas, solo,
 *    cupulas, HUD) e desenhada uma vez por onda/transicao; nave
 *    e inimigos guardam os bytes da VRAM sob si antes de desenhar
 *    e os restauram ao apagar, na ordem inversa do desenho; os
 *    tiros, finos, apagam pela propria caixa. Nada de apagar a
 *    tela toda a cada quadro.
 *  - AY-3-8910 direto, reg7 reescrito a cada varredura da matriz.
 *  - Joystick 1 em paralelo a linha Y1 (sobe=I, desce=Q,
 *    esquerda=Y, direita=1, fogo=9). Quem comeca escolhe o modo:
 *    fogo = joystick (Q desce); M/espaco = teclado (O/P lados,
 *    Q sobe, A desce, M/espaco atira). Sem isso Q geraria
 *    sobe+desce e cancelaria.
 *  - IRQ propria de 368 Hz so contando ticks; movimento
 *    compensado por dt (passos por quadro).
 */

#include <stdint.h>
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
#define MAXE        18
#define MAXPB       2
#define MAXEB       6
#define NSAVE       19          /* nave + 18 inimigos */
#define SLOT_SHIP   0
#define SLOT_EN     1
#define DOME_Y      172
#define GROUND_Y    186
#define SHIP_MIN_Y  138
#define SHIP_MAX_Y  162

/* estados do inimigo */
#define EN_DEAD     0
#define EN_FORM     1
#define EN_DIVE     2
#define EN_RETURN   3
#define EN_BOOM     4

/* estados da partida */
#define ST_PREPARE  0
#define ST_PLAY     1
#define ST_DEATH    2
#define ST_CLEAR    3
#define ST_OVER     4

static void plot(int x, int y, unsigned char c);
static void rect_fast(int x, int y, int w, int h, unsigned char c);

/* plot/rect_fast em assembly, reaproveitados do Freeway v2 */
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
    {'J', {1,1,1,5,2}}, {'L', {4,4,4,4,7}},
    {'M', {5,7,7,5,5}}, {'N', {5,7,7,7,5}}, {'O', {2,5,5,5,2}},
    {'P', {6,5,6,4,4}}, {'R', {6,5,6,5,5}},
    {'S', {3,4,2,1,6}}, {'T', {7,2,2,2,2}}, {'U', {5,5,5,5,7}},
    {'V', {5,5,5,5,2}}, 
    {'Y', {5,5,2,2,2}}, 
    {'-', {0,0,7,0,0}}, {'!', {2,2,2,0,2}}, 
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
    int n = 0;
    while (s[n])
        n++;
    return n * 4 * scale - scale;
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
        unsigned int q = 0;
        while (value >= 10) {
            value -= 10;
            q++;
        }
        buf[i] = (char)('0' + value);
        value = q;
    }
    buf[digits] = 0;
    draw_text(x, y, buf, c, 1);
}

/* ---------------- sprites originais 12x8 (mascara+dados) ------- */
static const unsigned char spr_ship[] = { 0x00,0x00,0x3C,0x14,0x00,0x00,0x00,0x00,0x3C,0x14,0x00,0x00,0x00,0x00,0xFF,0x41,0x00,0x00,0x00,0x00,0xFF,0x00,0x00,0x00,0x0F,0x00,0xFF,0x00,0xF0,0x00,0x3F,0x01,0xFF,0x00,0xFC,0x40,0xFF,0x00,0xFF,0x00,0xFF,0x00,0xC3,0xC0,0x00,0x00,0xC3,0x03 }; /* 12x8 wb=3 */
static const unsigned char spr_scout1[] = { 0xC0,0x00,0x00,0x00,0x03,0x00,0x30,0x00,0xFF,0x00,0x0C,0x00,0x0F,0x00,0xFF,0x00,0xF0,0x00,0x3F,0x03,0xFF,0x00,0xFC,0xC0,0xFF,0x00,0xFF,0x00,0xFF,0x00,0x3C,0x00,0xFF,0x00,0x3C,0x00,0x0C,0x00,0x00,0x00,0x30,0x00,0x30,0x00,0x00,0x00,0x0C,0x00 }; /* 12x8 wb=3 */
static const unsigned char spr_fighter1[] = { 0xC0,0x40,0x00,0x00,0x03,0x01,0xF0,0x50,0xFF,0x55,0x0F,0x05,0x3F,0x15,0xFF,0x55,0xFC,0x54,0xFF,0x5D,0xFF,0x55,0xFF,0x75,0x3F,0x15,0xFF,0x55,0xFC,0x54,0x0F,0x05,0x3C,0x14,0xF0,0x50,0x30,0x10,0xC3,0x41,0x0C,0x04,0xC0,0x40,0x00,0x00,0x03,0x01 }; /* 12x8 wb=3 */
static const unsigned char spr_commander1[] = { 0xCC,0xCC,0xFF,0xFF,0x33,0x33,0xF3,0xF3,0xFF,0xFF,0xCF,0xCF,0x3F,0x3F,0xFF,0xFF,0xFC,0xFC,0xFF,0xF7,0xFF,0xFF,0xFF,0xDF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0x3C,0x3C,0xFF,0xFF,0x3C,0x3C,0x0C,0x0C,0x00,0x00,0x30,0x30,0x30,0x30,0x00,0x00,0x0C,0x0C }; /* 12x8 wb=3 */
static const unsigned char spr_boom[] = { 0xC3,0x41,0x3C,0x14,0xC3,0x41,0x33,0x11,0xFF,0xFF,0xCC,0x44,0x0F,0x07,0xFF,0xD7,0xF0,0xD0,0xFF,0x5D,0xFF,0x55,0xFF,0x75,0xFF,0x5D,0xFF,0x55,0xFF,0x75,0x0F,0x07,0xFF,0xD7,0xF0,0xD0,0x33,0x11,0xFF,0xFF,0xCC,0x44,0xC3,0x41,0x3C,0x14,0xC3,0x41 }; /* 12x8 wb=3 */
static void blit_sprite(int x, int y, int wb, int h,
                        const unsigned char *spr, int mirror);
/* blit especializado 12x8 (wb=3, h=8, sem espelho): shifts de
 * 0/2/4/6 bits desenrolados com rrca/rlca+mascara, sem laco de
 * deslocamento por byte (o generico dos portes anteriores era
 * lento demais com 18 inimigos por quadro). */
#asm
_blit_sprite:
    push ix
    ld ix,0
    add ix,sp
    ld l,(ix+6)         ; spr
    ld h,(ix+7)
    ld (bs_spr),hl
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
    ld a,8
    ld (bs_rows),a
bs_row:
    ; linha do sprite: m0 d0 m1 d1 m2 d2 (intercalado)
    ld hl,(bs_spr)
    ld a,(hl)
    ld (bs_m),a
    inc hl
    ld a,(hl)
    ld (bs_d),a
    inc hl
    ld a,(hl)
    ld (bs_m+1),a
    inc hl
    ld a,(hl)
    ld (bs_d+1),a
    inc hl
    ld a,(hl)
    ld (bs_m+2),a
    inc hl
    ld a,(hl)
    ld (bs_d+2),a
    inc hl
    ld (bs_spr),hl
    ld hl,bs_m
    ld de,bs_om
    call bs_shift3
    ld hl,bs_d
    ld de,bs_od
    call bs_shift3
    ld hl,(bs_dst)
    ld de,bs_om
    ld bc,bs_od
    ld a,4
    ld (bs_cols),a
bs_merge:
    ld a,(de)
    or a
    jr z,bs_skip
    cpl
    and (hl)
    ld (bs_tmp),a
    ld a,(bc)
    push hl
    ld hl,bs_tmp
    or (hl)
    pop hl
    ld (hl),a
bs_skip:
    inc hl
    inc de
    inc bc
    ld a,(bs_cols)
    dec a
    ld (bs_cols),a
    jr nz,bs_merge
    ld hl,(bs_dst)
    ld de,32
    add hl,de
    ld (bs_dst),hl
    ld a,(bs_rows)
    dec a
    ld (bs_rows),a
    jr nz,bs_row
    ret
; bs_shift3: hl=3 bytes fonte, de=4 bytes destino, bs_shift=0/2/4/6
bs_shift3:
    ld a,(bs_shift)
    or a
    jp z,bs_s0
    cp 2
    jp z,bs_s2
    cp 4
    jp z,bs_s4
    ; shift 6: out0=a>>6 out1=a<<2|b>>6 out2=b<<2|c>>6 out3=c<<2
    ld a,(hl)
    rlca
    rlca
    and $03
    ld (de),a
    inc de
    ld a,(hl)
    rlca
    rlca
    and $FC
    ld (bs_tmp),a
    inc hl
    ld a,(hl)
    rlca
    rlca
    and $03
    push hl
    ld hl,bs_tmp
    or (hl)
    pop hl
    ld (de),a
    inc de
    ld a,(hl)
    rlca
    rlca
    and $FC
    ld (bs_tmp),a
    inc hl
    ld a,(hl)
    rlca
    rlca
    and $03
    push hl
    ld hl,bs_tmp
    or (hl)
    pop hl
    ld (de),a
    inc de
    ld a,(hl)
    rlca
    rlca
    and $FC
    ld (de),a
    ret
bs_s0:
    ld a,(hl)
    ld (de),a
    inc hl
    inc de
    ld a,(hl)
    ld (de),a
    inc hl
    inc de
    ld a,(hl)
    ld (de),a
    inc de
    xor a
    ld (de),a
    ret
bs_s2:
    ld a,(hl)
    rrca
    rrca
    and $3F
    ld (de),a
    inc de
    ld a,(hl)
    rlca
    rlca
    and $C0
    ld (bs_tmp),a
    inc hl
    ld a,(hl)
    rrca
    rrca
    and $3F
    push hl
    ld hl,bs_tmp
    or (hl)
    pop hl
    ld (de),a
    inc de
    ld a,(hl)
    rlca
    rlca
    and $C0
    ld (bs_tmp),a
    inc hl
    ld a,(hl)
    rrca
    rrca
    and $3F
    push hl
    ld hl,bs_tmp
    or (hl)
    pop hl
    ld (de),a
    inc de
    ld a,(hl)
    rlca
    rlca
    and $C0
    ld (de),a
    ret
bs_s4:
    ld a,(hl)
    rrca
    rrca
    rrca
    rrca
    and $0F
    ld (de),a
    inc de
    ld a,(hl)
    rlca
    rlca
    rlca
    rlca
    and $F0
    ld (bs_tmp),a
    inc hl
    ld a,(hl)
    rrca
    rrca
    rrca
    rrca
    and $0F
    push hl
    ld hl,bs_tmp
    or (hl)
    pop hl
    ld (de),a
    inc de
    ld a,(hl)
    rlca
    rlca
    rlca
    rlca
    and $F0
    ld (bs_tmp),a
    inc hl
    ld a,(hl)
    rrca
    rrca
    rrca
    rrca
    and $0F
    push hl
    ld hl,bs_tmp
    or (hl)
    pop hl
    ld (de),a
    inc de
    ld a,(hl)
    rlca
    rlca
    rlca
    rlca
    and $F0
    ld (de),a
    ret
bs_dst: dw 0
bs_spr: dw 0
bs_shift: db 0
bs_rows: db 0
bs_cols: db 0
bs_tmp: db 0
bs_m: ds 3
bs_d: ds 3
bs_om: ds 4
bs_od: ds 4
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
static int sfx_kind; /*1 tiro 2 explosao 3 mergulho 4 impacto
                       5 onda completa 6 vida extra*/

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
    int chan;
    ay_write(7, AY_MIXER);
    for (chan = 0; chan < 3; chan++)
        ay_tone(chan, 0, 0);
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
    if (kind == 1 && sfx_kind == 2 && sfx_frames > 4)
        return;                     /* nao corta a explosao */
    static const unsigned char dur[7] = {0, 7, 26, 28, 34, 60, 48};
    sfx_kind = kind;
    sfx_frames = dur[kind];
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
        ay_tone(0, 90 + (7 - sfx_frames) * 55, 10);    /* tiro */
    } else if (sfx_kind == 2) {
        ay_noise(6 + (26 - sfx_frames) / 3, 13);       /* explosao */
        ay_tone(0, 220 + (26 - sfx_frames) * 16, 7);
    } else if (sfx_kind == 3) {
        int ph = (28 - sfx_frames) & 7;                /* sirene */
        ay_tone(0, ph < 4 ? 340 - ph * 45 : 160 + (ph - 4) * 45, 9);
    } else if (sfx_kind == 4) {
        ay_noise(10, 13);                              /* impacto */
        ay_tone(0, 140 + (34 - sfx_frames) * 12, 11);
    } else if (sfx_kind == 5) {
        ay_tone(0, 255 - ((60 - sfx_frames) / 12) * 40, 11);
    } else {
        ay_tone(0, 191 - ((48 - sfx_frames) / 12) * 32, 11);
    }
}

/* ---------------- estado exposto (smoke test le pelo .map) ------- */
int ship_x, ship_y;
unsigned int score;
int lives;
int wave;
int enemies_alive;
int divers_count;
int kills;
int shots_fired;
int dives_count;
int enemy_shots_fired;
int base_hp_total;
int base_destroyed;
unsigned char en_state[MAXE];
signed char en_x[MAXE];
unsigned char en_y[MAXE];
unsigned char en_kami[MAXE];
signed char dome_hp[3];
unsigned char eb_on[MAXEB];
signed char eb_x[MAXEB];
unsigned char eb_y[MAXEB];

static unsigned int hi_score;
static int game_frame;
static signed char game_state;
static signed char state_timer;
static signed char invuln;
static signed char fire_cool;
static unsigned char dive_timer;
static unsigned char form_fire_timer;
static unsigned int next_extra;
static unsigned int rng_state;

static unsigned char en_type[MAXE];
static signed char en_vx[MAXE];
static signed char en_vy[MAXE];
static signed char en_timer[MAXE];
static signed char en_slot_x[MAXE];
static unsigned char en_slot_y[MAXE];
static signed char en_target_x[MAXE];
static unsigned char en_pull_y[MAXE];
static unsigned char pb_on[MAXPB];
static unsigned char pb_x[MAXPB];
static unsigned char pb_y[MAXPB];
static signed char eb_vx[MAXEB];
static signed char eb_vy[MAXEB];

static const int dome_x[3] = { 10, 52, 94 };
/* balanco da formacao: seno aproximado, periodo 32 */
static const signed char sway_tab[32] = {
    0,1,2,3,4,5,5,6,6,6,5,5,4,3,2,1,
    0,-1,-2,-3,-4,-5,-5,-6,-6,-6,-5,-5,-4,-3,-2,-1
};

static int rnd(int n)
{
    int r;
    rng_state = rng_state * 25173U + 13849U;
    r = (int)((rng_state >> 8) & 127);
    while (r >= n)
        r -= n;
    return r;
}

static int sway(void)
{
    return sway_tab[(game_frame >> 2) & 31];
}

static void mirror_score(void)
{
    unsigned int a = 0, b = 0, v = score;
    while (v >= 10) { v -= 10; a++; }
    v = hi_score;
    while (v >= 10) { v -= 10; b++; }
    *(volatile unsigned char *)0x0123 =
        (unsigned char)(a > 255 ? 255 : a);
    *(volatile unsigned char *)0x0124 =
        (unsigned char)(b > 255 ? 255 : b);
}

static void add_score(int pts)
{
    score += (unsigned int)pts;
    if (score >= next_extra) {
        next_extra += 5000;
        lives++;
        sfx_start(6);
    }
    mirror_score();
}

/* ---------------- save-under (desenho incremental) --------------- */
static unsigned char save_pool[NSAVE * 32];
static unsigned char save_bx[NSAVE], save_y[NSAVE], save_h[NSAVE],
                     save_on[NSAVE];

static void save_under(int slot, int x, int y, int h);
static void restore_under(int slot);
/* save/restore-under em assembly (a versao em C custava 562
 * bytes e era lenta com 19 slots): copia 4 bytes x h linhas
 * entre a VRAM e o pool do slot. */
#asm
_save_under:
    push ix
    ld ix,0
    add ix,sp
    ld a,(ix+4)         ; h
    ld (su_h),a
    ld a,(ix+6)         ; y
    ld (su_y),a
    ld a,(ix+8)         ; x
    srl a
    srl a
    cp 29
    jr c,su_bxok
    ld a,28
su_bxok:
    ld (su_bx),a
    ld a,(ix+10)        ; slot
    ld (su_slot),a
    pop ix
    ld e,a
    ld d,0
    ld hl,_save_bx
    add hl,de
    ld a,(su_bx)
    ld (hl),a
    ld hl,_save_y
    add hl,de
    ld a,(su_y)
    ld (hl),a
    ld hl,_save_h
    add hl,de
    ld a,(su_h)
    ld (hl),a
    ld hl,_save_on
    add hl,de
    ld (hl),1
    ; src = $8000 + y*32 + bx ; dst = pool + slot*32
    ld a,(su_y)
    ld l,a
    ld h,0
    add hl,hl
    add hl,hl
    add hl,hl
    add hl,hl
    add hl,hl
    ld de,$8000
    add hl,de
    ld a,(su_bx)
    ld e,a
    ld d,0
    add hl,de
    ex de,hl            ; de = src (VRAM)
    ld a,(su_slot)
    ld l,a
    ld h,0
    add hl,hl
    add hl,hl
    add hl,hl
    add hl,hl
    add hl,hl
    ld bc,_save_pool
    add hl,bc           ; hl = dst (pool)
    ld bc,28
    ld (su_sadd),bc     ; src (VRAM) salta 28 apos 4 bytes
    ld bc,0
    ld (su_dadd),bc
    ex de,hl            ; hl=src, de=dst
    jp su_copy
_restore_under:
    push ix
    ld ix,0
    add ix,sp
    ld a,(ix+4)         ; slot
    ld (su_slot),a
    pop ix
    ld e,a
    ld d,0
    ld hl,_save_on
    add hl,de
    ld a,(hl)
    or a
    ret z
    ld (hl),0
    ld hl,_save_h
    add hl,de
    ld a,(hl)
    ld (su_h),a
    ld hl,_save_y
    add hl,de
    ld a,(hl)
    ld l,a
    ld h,0
    add hl,hl
    add hl,hl
    add hl,hl
    add hl,hl
    add hl,hl
    ld bc,$8000
    add hl,bc
    push hl
    ld a,(su_slot)
    ld e,a
    ld d,0
    ld hl,_save_bx
    add hl,de
    ld a,(hl)
    ld e,a
    ld d,0
    pop hl
    add hl,de
    ex de,hl            ; de = dst (VRAM)
    ld a,(su_slot)
    ld l,a
    ld h,0
    add hl,hl
    add hl,hl
    add hl,hl
    add hl,hl
    add hl,hl
    ld bc,_save_pool
    add hl,bc           ; hl = src (pool)
    ld bc,0
    ld (su_sadd),bc
    ld bc,28
    ld (su_dadd),bc
su_copy:
    ld a,(su_h)
    ld (su_rows),a
su_row:
    ld a,(hl)
    ld (de),a
    inc hl
    inc de
    ld a,(hl)
    ld (de),a
    inc hl
    inc de
    ld a,(hl)
    ld (de),a
    inc hl
    inc de
    ld a,(hl)
    ld (de),a
    inc hl
    inc de
    push de
    ld de,(su_sadd)
    add hl,de
    pop de
    push hl
    ld hl,(su_dadd)
    add hl,de
    ex de,hl
    pop hl
    ld a,(su_rows)
    dec a
    ld (su_rows),a
    jr nz,su_row
    ret
su_slot: db 0
su_bx: db 0
su_y: db 0
su_h: db 0
su_rows: db 0
su_sadd: dw 0
su_dadd: dw 0
#endasm


static void draw_domes(void);

static signed char drawn_sway;
static signed char drawn_bob;

static int bob(void)
{
    return (game_frame >> 4) & 1;
}

/* Apaga so quem vai mudar de posicao/aparencia: a formacao
 * estavel (mesmo balanco) fica desenhada; mergulhadores,
 * retornando, explosoes e a nave apagam sempre. Transicoes
 * durante o passo (mergulho, explosao) restauram o slot na
 * hora, e draw_entities redesenha quem estiver sem save-under. */
static void erase_entities(int force)
{
    int i;
    int form_stale = force || sway() != drawn_sway ||
                     bob() != drawn_bob;
    restore_under(SLOT_SHIP);
    for (i = MAXE - 1; i >= 0; i--)
        if (form_stale || en_state[i] != EN_FORM)
            restore_under(SLOT_EN + i);
    /* tiros: apagam pela propria caixa (fundo azul do espaco);
     * tiro inimigo baixo pode ter tocado a cupula: redesenha */
    for (i = 0; i < MAXEB; i++)
        if (eb_on[i]) {
            rect_fast(eb_x[i], eb_y[i], 2, 5, COL_BLUE);
            if (eb_y[i] > 158)
                draw_domes();
        }
    for (i = 0; i < MAXPB; i++)
        if (pb_on[i])
            rect_fast(pb_x[i], pb_y[i], 2, 6, COL_BLUE);
}

/* ---------------- cena: estrelas, solo, cupulas, HUD ------------ */
static int hud_score, hud_wave, hud_base, hud_lives;

static void draw_dome(int d)
{
    int x = dome_x[d];
    int hp = dome_hp[d];
    int i;
    rect_fast(x - 2, DOME_Y - 4, 28, 18, COL_BLUE);
    if (hp <= 0) {                  /* escombros */
        rect_fast(x, GROUND_Y - 3, 24, 3, COL_RED);
        rect_fast(x + 3, GROUND_Y - 5, 6, 2, COL_RED);
        rect_fast(x + 14, GROUND_Y - 4, 5, 1, COL_YELLOW);
        return;
    }
    if (hp >= 3)
        rect_fast(x + 6, DOME_Y, 12, 2, COL_YELLOW);
    if (hp >= 2)
        rect_fast(x + 3, DOME_Y + 2, 18, 2, COL_YELLOW);
    rect_fast(x + 1, DOME_Y + 4, 22, 3, COL_YELLOW);
    rect_fast(x, DOME_Y + 7, 24, 7, COL_YELLOW);
    rect_fast(x + 9, DOME_Y + 8, 6, 6, COL_BLUE);   /* porta */
    rect_fast(x + 4, DOME_Y + 5, 3, 2, COL_GREEN);  /* janela */
    rect_fast(x + 17, DOME_Y + 5, 3, 2, COL_GREEN);
    if (hp <= 2) {                  /* rachaduras */
        rect_fast(x + 7, DOME_Y + 3, 2, 4, COL_RED);
        rect_fast(x + 15, DOME_Y + 6, 2, 4, COL_RED);
    }
    if (hp == 1) {
        rect_fast(x + 2, DOME_Y + 9, 5, 2, COL_RED);
        rect_fast(x + 18, DOME_Y + 10, 4, 2, COL_RED);
    }
    for (i = 0; i < 4; i++)         /* pips de integridade */
        rect_fast(x + 3 + i * 5, DOME_Y - 4, 3, 2,
                  i < hp ? COL_GREEN : COL_RED);
}

static void draw_domes(void)
{
    int d;
    for (d = 0; d < 3; d++)
        draw_dome(d);
}

static void hud_seg(int x, const char *lbl, int val)
{
    rect_fast(x, 0, 32, 12, COL_BLUE);
    draw_text(x + 2, 3, lbl, COL_GREEN, 1);
    draw_num(x + 20, 3, (unsigned int)val, 2, COL_YELLOW);
}

static void draw_hud(int force)
{
    int i;
    if (force || (int)score != hud_score) {
        hud_score = (int)score;
        rect_fast(0, 0, 26, 12, COL_BLUE);
        draw_num(2, 3, score, 5, COL_YELLOW);
    }
    if (force || wave != hud_wave) {
        hud_wave = wave;
        hud_seg(28, "ONDA", wave);
    }
    if (force || base_hp_total != hud_base) {
        hud_base = base_hp_total;
        hud_seg(58, "BASE", base_hp_total);
    }
    if (force || lives != hud_lives) {
        hud_lives = lives;
        rect_fast(92, 0, 36, 12, COL_BLUE);
        for (i = 0; i < lives && i < 4; i++) {
            int x = 94 + i * 9;
            rect_fast(x + 3, 2, 2, 3, COL_YELLOW);
            rect_fast(x, 5, 8, 3, COL_GREEN);
            rect_fast(x, 8, 2, 2, COL_RED);
            rect_fast(x + 6, 8, 2, 2, COL_RED);
        }
    }
    if (force)
        rect_fast(0, HUD_H - 1, 128, 1, COL_GREEN);
}

static void draw_scene(void)
{
    int i;
    unsigned int s = 0xACE1U;
    rect_fast(0, 0, 128, 192, COL_BLUE);
    for (i = 0; i < 70; i++) {      /* estrelas deterministicas */
        int x, y;
        s = s * 25173U + 13849U;
        x = (int)((s >> 8) & 127);
        s = s * 25173U + 13849U;
        y = HUD_H + 2 + (int)((s >> 8) % 150);
        plot(x, y, (i & 3) == 0 ? COL_YELLOW : COL_GREEN);
    }
    rect_fast(0, GROUND_Y, 128, 6, COL_GREEN);
    rect_fast(0, GROUND_Y, 128, 1, COL_YELLOW);
    draw_domes();
    hud_score = hud_wave = hud_base = hud_lives = -1;
    draw_hud(1);
}

static void draw_banner(const char *line1, const char *line2)
{
    rect_fast(14, 78, 100, 36, COL_GREEN);
    rect_fast(16, 80, 96, 32, COL_BLUE);
    draw_text_c(86, line1, COL_YELLOW, 2);
    if (line2)
        draw_text_c(102, line2, COL_GREEN, 1);
}

/* ---------------- desenho das entidades (save-under) ------------ */
static const unsigned char *enemy_sprite(int i)
{
    static const unsigned char *by_type[3] = {
        spr_scout1, spr_fighter1, spr_commander1
    };
    if (en_state[i] == EN_BOOM)
        return spr_boom;
    if (en_kami[i] && en_state[i] == EN_DIVE && (game_frame & 2))
        return spr_commander1;
    return by_type[en_type[i]];
}

static void draw_entities(void)
{
    int i;
    for (i = 0; i < MAXPB; i++)
        if (pb_on[i]) {
            rect_fast(pb_x[i], pb_y[i], 2, 6, COL_YELLOW);
        }
    for (i = 0; i < MAXEB; i++)
        if (eb_on[i]) {
            rect_fast(eb_x[i], eb_y[i], 2, 5, COL_RED);
        }
    for (i = 0; i < MAXE; i++)
        if (en_state[i] != EN_DEAD && !save_on[SLOT_EN + i]) {
            save_under(SLOT_EN + i, en_x[i], en_y[i], 8);
            blit_sprite(en_x[i], en_y[i], 3, 8, enemy_sprite(i), 0);
        }
    drawn_sway = (signed char)sway();
    drawn_bob = (signed char)bob();
    if (game_state == ST_DEATH) {
        save_under(SLOT_SHIP, ship_x, ship_y, 8);
        blit_sprite(ship_x, ship_y, 3, 8, spr_boom, 0);
    } else if (invuln <= 0 || (game_frame & 2)) {
        save_under(SLOT_SHIP, ship_x, ship_y, 8);
        blit_sprite(ship_x, ship_y, 3, 8, spr_ship, 0);
    }
}

/* ---------------- onda / formacao ------------------------------- */
static void setup_wave(void)
{
    int r, c, i = 0;
    for (r = 0; r < 3; r++)
        for (c = 0; c < 6; c++, i++) {
            en_state[i] = EN_FORM;
            en_type[i] = r == 0 ? 2 : r == 1 ? 1 : 0;
            en_slot_x[i] = 14 + c * 18;
            en_slot_y[i] = 30 + r * 15;
            en_x[i] = en_slot_x[i];
            en_y[i] = en_slot_y[i];
            en_kami[i] = 0;
            en_vx[i] = 0;
            en_vy[i] = 0;
            en_timer[i] = 0;
        }
    for (i = 0; i < MAXPB; i++) pb_on[i] = 0;
    for (i = 0; i < MAXEB; i++) eb_on[i] = 0;
    dive_timer = 75;
    form_fire_timer = 90;
    fire_cool = 0;
}

static void recount(void)
{
    int i;
    enemies_alive = 0;
    divers_count = 0;
    for (i = 0; i < MAXE; i++) {
        if (en_state[i] == EN_FORM || en_state[i] == EN_DIVE ||
            en_state[i] == EN_RETURN)
            enemies_alive++;
        if (en_state[i] == EN_DIVE)
            divers_count++;
    }
    base_hp_total = dome_hp[0] + dome_hp[1] + dome_hp[2];
}

static int dome_at(int cx)
{
    int d;
    for (d = 0; d < 3; d++)
        if (cx >= dome_x[d] - 2 && cx < dome_x[d] + 26)
            return d;
    return -1;
}

static void damage_dome(int d, int dmg)
{
    if (d < 0 || dome_hp[d] <= 0)
        return;
    dome_hp[d] -= dmg;
    if (dome_hp[d] < 0)
        dome_hp[d] = 0;
    draw_domes();
    sfx_start(4);
}

static void enemy_boom(int i)
{
    restore_under(SLOT_EN + i);
    en_state[i] = EN_BOOM;
    en_timer[i] = 16;
    en_kami[i] = 0;
}

static int enemy_points(int i)
{
    int base = en_type[i] == 2 ? 60 : en_type[i] == 1 ? 40 : 30;
    if (en_state[i] == EN_DIVE || en_state[i] == EN_RETURN)
        return base * 2;
    return base;
}

static void fire_enemy_bullet(int x, int y, int vx, int vy)
{
    int i;
    for (i = 0; i < MAXEB; i++)
        if (!eb_on[i]) {
            eb_on[i] = 1;
            eb_x[i] = x;
            eb_y[i] = y;
            eb_vx[i] = vx;
            eb_vy[i] = vy;
            enemy_shots_fired++;
            return;
        }
}

static void start_dive(int i)
{
    int kami_pct = 18 + wave * 4;
    if (kami_pct > 45)
        kami_pct = 45;
    restore_under(SLOT_EN + i);
    en_state[i] = EN_DIVE;
    en_kami[i] = rnd(100) < kami_pct ? 1 : 0;
    en_vx[i] = en_x[i] < 58 ? 1 : -1;
    en_vy[i] = 1;
    en_timer[i] = 18 + rnd(24);
    en_pull_y[i] = 124 + rnd(26);
    if (en_kami[i]) {
        int d = rnd(3);
        int tries = 0;
        while (dome_hp[d] <= 0 && tries < 3) {
            d = (d + 1) % 3;
            tries++;
        }
        en_target_x[i] = dome_x[d] + 12;
    } else {
        en_target_x[i] = ship_x + 6;
    }
    dives_count++;
    sfx_start(3);
}

static int pick_form(void)
{
    int i, tries;
    for (tries = 0; tries < 16; tries++) {
        i = rnd(MAXE);
        if (en_state[i] == EN_FORM)
            return i;
    }
    return -1;
}

static void schedule_dives(void)
{
    int max_divers = 1 + wave / 2;
    int interval = 135 - wave * 13;
    int pick;
    if (max_divers > 4)
        max_divers = 4;
    if (enemies_alive <= 6)
        max_divers = 4;
    if (interval < 42)
        interval = 42;
    if (enemies_alive <= 6 && interval > 36)
        interval = 36;
    if (dive_timer > 0) {
        dive_timer--;
        if (dive_timer > 0)
            return;
    }
    dive_timer = (unsigned char)interval;
    if (divers_count >= max_divers)
        return;
    pick = pick_form();
    if (pick >= 0)
        start_dive(pick);
}

static void formation_fire(void)
{
    int pick;
    int interval = 115 - wave * 9;
    if (interval < 48)
        interval = 48;
    if (form_fire_timer > 0) {
        form_fire_timer--;
        if (form_fire_timer > 0)
            return;
    }
    form_fire_timer = (unsigned char)interval;
    pick = pick_form();
    if (pick >= 0)
        fire_enemy_bullet(en_x[pick] + 5, en_y[pick] + 8, 0,
                          wave >= 4 ? 3 : 2);
}

/* ---------------- passo de jogo (1/30 s) ------------------------ */
static void ship_hit(void)
{
    if (invuln > 0 || game_state != ST_PLAY)
        return;
    game_state = ST_DEATH;
    state_timer = 48;
    sfx_start(4);
}

static void update_enemies(void)
{
    int i;
    for (i = 0; i < MAXE; i++) {
        int cx;
        if (en_state[i] == EN_DEAD)
            continue;
        if (en_state[i] == EN_BOOM) {
            if (--en_timer[i] <= 0)
                en_state[i] = EN_DEAD;
            continue;
        }
        if (en_state[i] == EN_FORM) {
            en_x[i] = en_slot_x[i] + sway();
            en_y[i] = en_slot_y[i] + ((game_frame >> 4) & 1);
            continue;
        }
        if (en_state[i] == EN_RETURN) {
            int tx = en_slot_x[i] + sway();
            int ty = en_slot_y[i];
            if (en_x[i] < tx - 1) en_x[i] += 2;
            else if (en_x[i] > tx + 1) en_x[i] -= 2;
            else en_x[i] = tx;
            if (en_y[i] < ty - 1) en_y[i] += 2;
            else if (en_y[i] > ty + 1) en_y[i] -= 2;
            else en_y[i] = ty;
            if (en_x[i] == tx && en_y[i] == ty)
                en_state[i] = EN_FORM;
            continue;
        }
        /* EN_DIVE: mergulho curvo mirado */
        if ((game_frame & 1) == 0) {
            cx = en_x[i] + 6;
            if (cx < en_target_x[i] - 4 && en_vx[i] < 2)
                en_vx[i]++;
            else if (cx > en_target_x[i] + 4 && en_vx[i] > -2)
                en_vx[i]--;
        }
        en_vy[i] = en_y[i] < (en_kami[i] ? 52 : 66) ? 1 :
                   en_y[i] < (en_kami[i] ? 96 : 112) ? 2 : 3;
        en_x[i] += en_vx[i];
        en_y[i] += en_vy[i];
        if (en_x[i] < 0) { en_x[i] = 0; en_vx[i] = 1; }
        if (en_x[i] > 116) { en_x[i] = 116; en_vx[i] = -1; }
        if (--en_timer[i] <= 0 && en_y[i] < 148) {
            int vx = 0;
            cx = en_x[i] + 6;
            if (ship_x + 6 < cx - 14) vx = -1;
            else if (ship_x + 6 > cx + 14) vx = 1;
            fire_enemy_bullet(cx - 1, en_y[i] + 8, vx,
                              wave >= 3 ? 3 : 2);
            if (!en_kami[i])
                en_target_x[i] = ship_x + 6;
            en_timer[i] = 58 + rnd(42) - wave * 3;
            if (en_timer[i] < 34)
                en_timer[i] = 34;
        }
        /* colisao com a nave */
        if (game_state == ST_PLAY &&
            en_x[i] + 10 > ship_x && en_x[i] + 2 < ship_x + 12 &&
            en_y[i] + 7 > ship_y && en_y[i] < ship_y + 8) {
            enemy_boom(i);
            sfx_start(2);
            ship_hit();
            continue;
        }
        if (!en_kami[i] && en_y[i] >= en_pull_y[i]) {
            en_state[i] = EN_RETURN;    /* puxa para cima e volta */
            continue;
        }
        if (en_y[i] >= DOME_Y - 8) {    /* kamikaze bate na base */
            int d = dome_at(en_x[i] + 6);
            en_y[i] = DOME_Y - 8;
            enemy_boom(i);
            if (d >= 0 && dome_hp[d] > 0)
                damage_dome(d, 2);
            else
                sfx_start(2);
            continue;
        }
    }
}

static void update_bullets(void)
{
    int i, j;
    for (i = 0; i < MAXPB; i++) {
        if (!pb_on[i])
            continue;
        pb_y[i] -= 4;
        if (pb_y[i] < HUD_H + 2) {
            pb_on[i] = 0;
            continue;
        }
        for (j = 0; j < MAXE; j++) {
            if (en_state[j] == EN_DEAD || en_state[j] == EN_BOOM)
                continue;
            if (pb_x[i] + 2 > en_x[j] && pb_x[i] < en_x[j] + 12 &&
                pb_y[i] < en_y[j] + 8 && pb_y[i] + 6 > en_y[j]) {
                pb_on[i] = 0;
                add_score(enemy_points(j));
                kills++;
                enemy_boom(j);
                sfx_start(2);
                break;
            }
        }
    }
    for (i = 0; i < MAXEB; i++) {
        int d;
        if (!eb_on[i])
            continue;
        eb_x[i] += eb_vx[i];
        eb_y[i] += eb_vy[i];
        if (eb_x[i] < 0 || eb_x[i] > 126 || eb_y[i] >= GROUND_Y) {
            eb_on[i] = 0;
            continue;
        }
        if (game_state == ST_PLAY && invuln <= 0 &&
            eb_x[i] + 2 > ship_x + 2 && eb_x[i] < ship_x + 10 &&
            eb_y[i] + 5 > ship_y && eb_y[i] < ship_y + 8) {
            eb_on[i] = 0;
            ship_hit();
            continue;
        }
        if (eb_y[i] + 5 >= DOME_Y) {
            d = dome_at(eb_x[i] + 1);
            if (d >= 0 && dome_hp[d] > 0) {
                eb_on[i] = 0;
                damage_dome(d, 1);
            }
        }
    }
}

static void update_ship(int input)
{
    int i;
    if (input & MOVE_LEFT) ship_x -= 2;
    if (input & MOVE_RIGHT) ship_x += 2;
    if (input & MOVE_UP) ship_y -= 2;
    if (input & MOVE_DOWN) ship_y += 2;
    if (ship_x < 2) ship_x = 2;
    if (ship_x > 114) ship_x = 114;
    if (ship_y < SHIP_MIN_Y) ship_y = SHIP_MIN_Y;
    if (ship_y > SHIP_MAX_Y) ship_y = SHIP_MAX_Y;
    if (fire_cool > 0)
        fire_cool--;
    if ((input & MOVE_FIRE) && fire_cool <= 0) {
        for (i = 0; i < MAXPB; i++)
            if (!pb_on[i]) {
                pb_on[i] = 1;
                pb_x[i] = ship_x + 5;
                pb_y[i] = ship_y - 6;
                shots_fired++;
                fire_cool = 8;
                sfx_start(1);
                break;
            }
    }
}

/* ---------------- partida: maquina de estados ------------------- */
static signed char need_redraw;
static signed char banner_kind; /*0 nenhum 1 prepare 2 salva 3 caiu*/
static signed char finished;

static void tick_booms(void)
{
    int i;
    for (i = 0; i < MAXE; i++)
        if (en_state[i] == EN_BOOM && --en_timer[i] <= 0)
            en_state[i] = EN_DEAD;
}

static void to_state(int st, int timer, int banner)
{
    game_state = st;
    state_timer = timer;
    banner_kind = banner;
    need_redraw = 1;
}

static void step_game(int input)
{
    int i;
    game_frame++;
    recount();
    if (game_state == ST_PREPARE) {
        update_ship(input);
        update_enemies();
        update_bullets();
        if (invuln > 0)
            invuln--;
        if (--state_timer <= 0)
            to_state(ST_PLAY, 0, 0);
        return;
    }
    if (game_state == ST_PLAY) {
        update_ship(input);
        schedule_dives();
        formation_fire();
        update_enemies();
        update_bullets();
        recount();
        if (invuln > 0)
            invuln--;
        if (game_state == ST_PLAY && base_hp_total <= 0) {
            base_destroyed = 1;
            sfx_start(4);
            to_state(ST_OVER, 80, 3);
        } else if (game_state == ST_PLAY && enemies_alive <= 0) {
            add_score(base_hp_total * 50 + wave * 100);
            sfx_start(5);
            to_state(ST_CLEAR, 80, 2);
        }
        return;
    }
    if (game_state == ST_DEATH) {
        tick_booms();
        if (base_hp_total <= 0) {
            base_destroyed = 1;
            to_state(ST_OVER, 80, 3);
            return;
        }
        if (--state_timer <= 0) {
            lives--;
            if (lives <= 0) {
                to_state(ST_OVER, 40, 0);
            } else {
                ship_x = 58;
                ship_y = 156;
                invuln = 90;
                for (i = 0; i < MAXPB; i++) pb_on[i] = 0;
                for (i = 0; i < MAXEB; i++) eb_on[i] = 0;
                for (i = 0; i < MAXE; i++)
                    if (en_state[i] == EN_DIVE) {
                        en_state[i] = EN_RETURN;
                        en_kami[i] = 0;
                    }
                recount();
                to_state(ST_PLAY, 0, 0);
            }
        }
        return;
    }
    if (game_state == ST_CLEAR) {
        tick_booms();
        if (--state_timer <= 0) {
            wave++;
            for (i = 0; i < 3; i++)
                if (dome_hp[i] > 0 && dome_hp[i] < 4)
                    dome_hp[i]++;   /* reparo parcial entre ondas */
            setup_wave();
            invuln = 60;
            recount();
            to_state(ST_PREPARE, 60, 1);
        }
        return;
    }
    /* ST_OVER */
    tick_booms();
    if (--state_timer <= 0)
        finished = 1;
}

static int play_game(void)
{
    unsigned int last_ticks = ticks;
    int i;
    score = 0;
    lives = 3;
    wave = 1;
    kills = 0;
    shots_fired = 0;
    dives_count = 0;
    enemy_shots_fired = 0;
    base_destroyed = 0;
    next_extra = 5000;
    ship_x = 58;
    ship_y = 156;
    invuln = 0;
    rng_state = (ticks * 40503U) ^ 0x9E37U;
    if (rng_state == 0)
        rng_state = 0xACE1U;
    for (i = 0; i < 3; i++)
        dome_hp[i] = 4;
    for (i = 0; i < NSAVE; i++) save_on[i] = 0;
    drawn_sway = 99;
    drawn_bob = 99;
    setup_wave();
    recount();
    mirror_score();
    game_state = ST_PREPARE;
    state_timer = 60;
    banner_kind = 1;
    need_redraw = 0;
    finished = 0;
    draw_scene();
    draw_banner("PREPARE-SE", "DEFENDA AS CUPULAS");
    draw_entities();
    while (!finished) {
        int input, dt, step;
        unsigned int now = ticks;
        dt = 0;
        while ((int)(now - last_ticks) >= 12) {
            last_ticks += 12;
            dt++;
        }
        if (dt > 0)
            last_ticks = now;
        if (dt < 1) dt = 1;
        if (dt > 3) dt = 3;
        input = read_input();
        erase_entities(0);
        for (step = 0; step < dt && !finished; step++)
            step_game(input);
        if (need_redraw) {
            need_redraw = 0;
            erase_entities(1);
            draw_scene();
            if (banner_kind) {
                static const char *b1[4] = {
                    "", "PREPARE-SE", "BASE SALVA!", "BASE CAIU!"
                };
                static const char *b2[4] = {
                    "", "DEFENDA AS CUPULAS", "BONUS DA BASE",
                    "CUPULAS CAIRAM"
                };
                draw_banner(b1[banner_kind], b2[banner_kind]);
            }
        }
        draw_entities();
        draw_hud(0);
        sfx_tick(dt);
        frame_wait();
    }
    sound_off();
    return base_destroyed;
}

/* ---------------- titulo e fim de jogo -------------------------- */
static void draw_title_enemies(void)
{
    static const unsigned char *spr[3] = {
        spr_commander1, spr_fighter1, spr_scout1
    };
    static const char *txt[3] = {
        "60 / 120 MERGULHO", "40 / 80 MERGULHO", "30 / 60 MERGULHO"
    };
    static const unsigned char col[3] = {
        COL_RED, COL_YELLOW, COL_GREEN
    };
    int i;
    rect_fast(24, 62, 88, 50, COL_BLUE);
    for (i = 0; i < 3; i++) {
        blit_sprite(28, 64 + i * 16, 3, 8, spr[i], 0);
        draw_text(46, 66 + i * 16, txt[i], col[i], 1);
    }
}

static void title_screen(void)
{
    int input, prev = 0xFFFF;
    int i;
    score = 0;
    lives = 3;
    wave = 1;
    base_destroyed = 0;
    ship_x = 58;
    ship_y = 156;
    invuln = 0;
    game_state = ST_PREPARE;
    for (i = 0; i < 3; i++)
        dome_hp[i] = 4;
    for (i = 0; i < NSAVE; i++) save_on[i] = 0;
    drawn_sway = 99;
    drawn_bob = 99;
    setup_wave();
    recount();
    draw_scene();
    for (i = 0; i < 2; i++) {
        draw_text_c(20 + i * 18, i ? "ENEMY" : "SPACE", COL_RED, 3);
        draw_text_c(18 + i * 18, i ? "ENEMY" : "SPACE",
                    COL_YELLOW, 3);
    }
    draw_text_c(54, "DEFENDA AS CUPULAS", COL_GREEN, 1);
    draw_title_enemies();
    draw_text_c(116, "O P MOVE  Q A SOBE DESCE", COL_GREEN, 1);
    draw_text_c(124, "M ATIRA - 2 TIROS", COL_GREEN, 1);
    draw_text_c(134, "MARCELO COELHO SILVA", COL_YELLOW, 1);
    blit_sprite(ship_x, ship_y, 3, 8, spr_ship, 0);
    for (;;) {
        input = read_input();
        if ((input & MOVE_FIRE) && !(prev & MOVE_FIRE)) {
            control_joystick_mode = input_fire_joy && !input_fire_key;
            return;
        }
        prev = input;
        frame_wait();
        game_frame++;
        if ((game_frame & 15) == 0)
            draw_title_enemies();
        if ((game_frame & 15) == 0) {
            rect_fast(8, 144, 112, 7, COL_BLUE);
            if ((game_frame >> 4) & 1)
                draw_text_c(145, "M TECLADO - FOGO JOYSTICK",
                            COL_YELLOW, 1);
        }
    }
}

static void game_over_screen(int base_fell)
{
    int input, prev = 0xFFFF;
    rect_fast(14, 52, 100, 84, COL_GREEN);
    rect_fast(16, 54, 96, 80, COL_BLUE);
    if (base_fell) {
        draw_text_c(64, "BASE CAIU!", COL_RED, 2);
        draw_text_c(62, "BASE CAIU!", COL_YELLOW, 2);
    } else {
        draw_text_c(64, "FIM DE JOGO", COL_RED, 2);
        draw_text_c(62, "FIM DE JOGO", COL_YELLOW, 2);
    }
    {
        static const char *lbl[3] = { "PONTOS", "ONDA", "RECORDE" };
        unsigned int val[3];
        int i;
        val[0] = score;
        val[1] = (unsigned int)wave;
        val[2] = hi_score;
        for (i = 0; i < 3; i++) {
            draw_text(30, 86 + i * 10, lbl[i], COL_GREEN, 1);
            draw_num(62, 86 + i * 10, val[i], i == 1 ? 2 : 5,
                     COL_YELLOW);
        }
    }
    if (score >= hi_score && score > 0)
        draw_text_c(118, "NOVO RECORDE!", COL_RED, 1);
    draw_text_c(126, "FOGO VOLTA", COL_GREEN, 1);
    for (;;) {
        input = read_input();
        if ((input & MOVE_FIRE) && !(prev & MOVE_FIRE))
            return;
        prev = input;
        frame_wait();
        game_frame++;
    }
}

/* ---------------- modo de jogo e partida ------------------------ */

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
    int base_fell;
    hi_score = 0;
    game_frame = 0;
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
        base_fell = play_game();
        if (score > hi_score)
            hi_score = score;
        mirror_score();
        game_over_screen(base_fell);
    }
    return 0;
}
