/*
 * NEURAS MC-1000 - conversao homebrew para o CCE MC-1000
 * -----------------------------------------------------
 * EXIGE ROM B + expansao PL48 (48 KB de RAM). NAO roda na maquina
 * base de 16 KB nem so com a ROM A: o binario passa de 16 KB de
 * proposito, para caber o escopo maior (8 labirintos, busca de
 * caminho BFS dos inimigos, 6 comportamentos, particulas, musica).
 * Conjunto "PC 6001 - PL48 + MC 1000", pedido de Marcelo Coelho
 * Silva em 2026-12-18. Nao publicado ainda.
 *
 * Recriacao ORIGINAL, escrita do zero em C (z88dk, +mc1000), do
 * Neuras homebrew de Inufuto para o NEC PC-6001 (32 KB), a partir
 * das descricoes publicas do jogo: uma mistura de labirinto com
 * jogo da memoria/concentracao -- pegar uma carta com uma letra e
 * arremessa-la na carta igual, enquanto inimigos tentam impedir.
 * Nenhuma ROM foi baixada e nenhum codigo, desenho ou som do
 * original foi copiado: labirintos, sprites, sons e regras de
 * detalhe (combo, estrela bonus, atordoamento, dificuldades) sao
 * originais, feitos para o hardware do MC-1000.
 * Preparado por Marcelo Coelho Silva.
 *
 * Memoria PL48: RAM 0x0000-0xBFFF, mas 0x8000-0x9FFF e a janela
 * comutada da VRAM (bit0 da porta 0x80 = 0 mostra a VRAM). Por
 * isso codigo, dados e BSS ficam abaixo de 0x8000 (conferido no
 *.map) e a VRAM CG6 segue em 0x8000.
 * Motor dos portes provados: modo de jogo/TLOAD, pagina 0x0100
 * reinicializada, placar espelhado, IRQ propria de 368 Hz sem
 * encadear a da ROM, matriz direta pelo AY (reg7 reescrito a cada
 * varredura), modo escolhido por quem comeca (M = teclado, fogo =
 * joystick; nao misturar: Q e o "baixo" do joystick 1), desenho
 * incremental com save-under, temporizacao compensada por dt.
 * Video CG6 128x192, porta 0x80=0x98, CSS=0 (verde/amarelo/azul/
 * vermelho): azul e o piso do labirinto, vermelho as paredes,
 * amarelo as cartas, verde o heroi. CSS=1 (buff/ciano/magenta/
 * laranja) daria piso magenta e tiraria o verde e o vermelho.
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

#define COLS        16
#define ROWS        21
#define TILE        8
#define OX          0
#define OY          16
#define MAXCARD     16
#define MAXEN       6
#define MAXPART     28
#define NSAVE       9       /* heroi + 6 inimigos + carta voando + estrela */
#define SLOT_HERO   0
#define SLOT_EN     1
#define SLOT_THROW  7
#define SLOT_STAR   8

/* direcoes */
#define DIR_RIGHT 0
#define DIR_LEFT  1
#define DIR_DOWN  2
#define DIR_UP    3

/* estados da partida */
#define ST_INTRO  0
#define ST_PLAY   1
#define ST_DEATH  2
#define ST_CLEAR  3
#define ST_OVER   4

/* tipos de inimigo */
#define EN_CHASER   0   /* BFS direto ao heroi */
#define EN_AMBUSH   1   /* BFS ao ponto a frente do heroi */
#define EN_PATROL   2   /* ronda os cantos */
#define EN_WANDER   3   /* vagueia */
#define EN_GUARD    4   /* guarda as cartas */
#define EN_SPEED    5   /* cacador rapido, com pausas */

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
    {'Y', {5,5,2,2,2}}, {'K', {5,5,6,5,5}},
    {'Q', {2,5,5,6,3}}, {'W', {5,5,7,7,5}},
    {'X', {5,5,2,5,5}}, {'Z', {7,1,2,4,7}},
    {':', {0,2,0,2,0}}, {'+', {0,2,7,2,0}},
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

/* ---------------- sprites originais 8x8 (mascara+dados) -------
 * 2 bytes de mascara e 2 de dados intercalados por linha,
 * desenhados por blit em assembly (o desenho pixel a pixel em C
 * era lento demais para o quadro). */
static const unsigned char spr_hero0[] = { 0x0F,0x00,0xF0,0x00,0x3F,0x05,0xFC,0x50,0x3F,0x06,0xFC,0x90,0x3F,0x05,0xFC,0x50,0x0F,0x00,0xF0,0x00,0x33,0x00,0xCC,0x00,0x30,0x00,0x0C,0x00,0xF0,0x00,0x0F,0x00 };
static const unsigned char spr_hero1[] = { 0x0F,0x00,0xF0,0x00,0x3F,0x05,0xFC,0x50,0x3F,0x06,0xFC,0x90,0x3F,0x05,0xFC,0x50,0x0F,0x00,0xF0,0x00,0x0F,0x00,0xF0,0x00,0x30,0x00,0x0C,0x00,0x0C,0x00,0x30,0x00 };
static const unsigned char spr_en0_0[] = { 0xC0,0xC0,0x03,0x03,0x3F,0x3F,0xFC,0xFC,0xFF,0xF7,0xFF,0xDF,0xFF,0xFF,0xFF,0xFF,0x3F,0x3D,0xFC,0x7C,0x0F,0x0F,0xF0,0xF0,0x33,0x33,0xCC,0xCC,0xC0,0xC0,0x03,0x03 };
static const unsigned char spr_en0_1[] = { 0xC0,0xC0,0x03,0x03,0x3F,0x3F,0xFC,0xFC,0xFF,0xF7,0xFF,0xDF,0xFF,0xFF,0xFF,0xFF,0x3F,0x3D,0xFC,0x7C,0x0F,0x0F,0xF0,0xF0,0x0C,0x0C,0x30,0x30,0x30,0x30,0x0C,0x0C };
static const unsigned char spr_en1_0[] = { 0x03,0x01,0xC0,0x40,0x3F,0x15,0xFC,0x54,0xFF,0x5A,0xFF,0xA5,0xFF,0x59,0xFF,0x65,0xFF,0x55,0xFF,0x55,0x33,0x11,0xCC,0x44,0x0C,0x04,0x30,0x10,0x30,0x10,0x0C,0x04 };
static const unsigned char spr_en1_1[] = { 0x03,0x01,0xC0,0x40,0x3F,0x15,0xFC,0x54,0xFF,0x5A,0xFF,0xA5,0xFF,0x59,0xFF,0x65,0xFF,0x55,0xFF,0x55,0x0F,0x05,0xF0,0x50,0x30,0x10,0x0C,0x04,0x0C,0x04,0x30,0x10 };
static const unsigned char spr_en2_0[] = { 0x3F,0x00,0xFC,0x00,0xC0,0x00,0x03,0x00,0xCC,0x00,0x33,0x00,0xC0,0x00,0x03,0x00,0xCF,0x00,0xF3,0x00,0xC0,0x00,0x03,0x00,0x3F,0x00,0xFC,0x00,0x30,0x00,0x0C,0x00 };
static const unsigned char spr_en2_1[] = { 0x3F,0x00,0xFC,0x00,0xC0,0x00,0x03,0x00,0xCC,0x00,0x33,0x00,0xC0,0x00,0x03,0x00,0xCF,0x00,0xF3,0x00,0xC0,0x00,0x03,0x00,0x3F,0x00,0xFC,0x00,0x0C,0x00,0x30,0x00 };
static const unsigned char spr_en3_0[] = { 0x0F,0x05,0xF0,0x50,0x30,0x10,0x0C,0x04,0xCC,0x44,0x33,0x11,0xC0,0x40,0x03,0x01,0xCF,0x4F,0xF3,0xF1,0x30,0x10,0x0C,0x04,0x0F,0x05,0xF0,0x50,0x30,0x10,0x0C,0x04 };
static const unsigned char spr_en3_1[] = { 0x0F,0x05,0xF0,0x50,0x30,0x10,0x0C,0x04,0xCC,0x44,0x33,0x11,0xC0,0x40,0x03,0x01,0xCF,0x4F,0xF3,0xF1,0x30,0x10,0x0C,0x04,0x0F,0x05,0xF0,0x50,0x0C,0x04,0x30,0x10 };
static const unsigned char spr_en4_0[] = { 0x0F,0x0F,0xF0,0xF0,0x3F,0x35,0xFC,0x5C,0xCC,0xCC,0x33,0x33,0xFF,0xFF,0xFF,0xFF,0x33,0x33,0xCC,0xCC,0x3F,0x3F,0xFC,0xFC,0x0C,0x0C,0x30,0x30,0x30,0x30,0x0C,0x0C };
static const unsigned char spr_en4_1[] = { 0x0F,0x0F,0xF0,0xF0,0x3F,0x35,0xFC,0x5C,0xCC,0xCC,0x33,0x33,0xFF,0xFF,0xFF,0xFF,0x33,0x33,0xCC,0xCC,0x3F,0x3F,0xFC,0xFC,0x30,0x30,0x0C,0x0C,0x0C,0x0C,0x30,0x30 };
static const unsigned char spr_en5_0[] = { 0xC0,0x00,0x03,0x00,0x30,0x00,0x0C,0x00,0x0F,0x00,0xF0,0x00,0x3F,0x0F,0xFC,0xF0,0xFF,0x00,0xFF,0x00,0x0C,0x00,0x30,0x00,0x30,0x00,0x0C,0x00,0xC0,0x00,0x03,0x00 };
static const unsigned char spr_en5_1[] = { 0xC0,0x00,0x03,0x00,0x30,0x00,0x0C,0x00,0x0F,0x00,0xF0,0x00,0x3F,0x0F,0xFC,0xF0,0xFF,0x00,0xFF,0x00,0x30,0x00,0x0C,0x00,0x0C,0x00,0x30,0x00,0x30,0x00,0x0C,0x00 };
static const unsigned char spr_stun_t[] = { 0x30,0x10,0x0C,0x04,0x0C,0x04,0x30,0x10,0x03,0x01,0xC0,0x40,0xF3,0x51,0xCF,0x45,0x03,0x01,0xC0,0x40,0x0C,0x04,0x30,0x10,0x30,0x10,0x0C,0x04,0x00,0x00,0x00,0x00 };
static const unsigned char spr_star_t[] = { 0x03,0x01,0xC0,0x40,0x03,0x01,0xC0,0x40,0xFF,0x55,0xFF,0x55,0x3F,0x15,0xFC,0x54,0x0F,0x05,0xF0,0x50,0x3C,0x14,0x3C,0x14,0xF0,0x50,0x0F,0x05,0x00,0x00,0x00,0x00 };
static const unsigned char *spr_hero[2] = { spr_hero0, spr_hero1 };
static const unsigned char *spr_enemy[6][2] = { { spr_en0_0, spr_en0_1 }, { spr_en1_0, spr_en1_1 }, { spr_en2_0, spr_en2_1 }, { spr_en3_0, spr_en3_1 }, { spr_en4_0, spr_en4_1 }, { spr_en5_0, spr_en5_1 } };
#define spr_stun spr_stun_t
#define spr_star spr_star_t

static void blit8(int x, int y, const unsigned char *spr);
#asm
_blit8:
    push ix
    ld ix,0
    add ix,sp
    ld l,(ix+4)         ; spr
    ld h,(ix+5)
    ld (b8_spr),hl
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
    ld (b8_dst),hl
    ld a,b
    and 3
    add a,a
    ld (b8_shift),a
    pop ix
    ld a,8
    ld (b8_rows),a
b8_row:
    ld hl,(b8_spr)
    ld a,(hl)
    ld (b8_m),a
    inc hl
    ld a,(hl)
    ld (b8_d),a
    inc hl
    ld a,(hl)
    ld (b8_m+1),a
    inc hl
    ld a,(hl)
    ld (b8_d+1),a
    inc hl
    ld (b8_spr),hl
    ld hl,b8_m
    ld de,b8_om
    call b8_shift2
    ld hl,b8_d
    ld de,b8_od
    call b8_shift2
    ld hl,(b8_dst)
    ld de,b8_om
    ld bc,b8_od
    ld a,3
    ld (b8_cols),a
b8_merge:
    ld a,(de)
    or a
    jr z,b8_skip
    cpl
    and (hl)
    ld (b8_tmp),a
    ld a,(bc)
    push hl
    ld hl,b8_tmp
    or (hl)
    pop hl
    ld (hl),a
b8_skip:
    inc hl
    inc de
    inc bc
    ld a,(b8_cols)
    dec a
    ld (b8_cols),a
    jr nz,b8_merge
    ld hl,(b8_dst)
    ld de,32
    add hl,de
    ld (b8_dst),hl
    ld a,(b8_rows)
    dec a
    ld (b8_rows),a
    jr nz,b8_row
    ret
; b8_shift2: hl=2 bytes fonte, de=3 bytes destino, shift 0/2/4/6
b8_shift2:
    ld a,(b8_shift)
    or a
    jp z,b8_s0
    cp 2
    jp z,b8_s2
    cp 4
    jp z,b8_s4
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
    ld (b8_tmp),a
    inc hl
    ld a,(hl)
    rlca
    rlca
    and $03
    push hl
    ld hl,b8_tmp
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
b8_s0:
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
b8_s2:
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
    ld (b8_tmp),a
    inc hl
    ld a,(hl)
    rrca
    rrca
    and $3F
    push hl
    ld hl,b8_tmp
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
b8_s4:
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
    ld (b8_tmp),a
    inc hl
    ld a,(hl)
    rrca
    rrca
    rrca
    rrca
    and $0F
    push hl
    ld hl,b8_tmp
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
b8_dst: dw 0
b8_spr: dw 0
b8_shift: db 0
b8_rows: db 0
b8_cols: db 0
b8_tmp: db 0
b8_m: ds 2
b8_d: ds 2
b8_om: ds 3
b8_od: ds 3
#endasm

static void draw_sprite(int x, int y, const unsigned char *spr)
{
    blit8(x, y, spr);
}

/* ---------------- save-under (desenho incremental) ---------------
 * Caixa de 3 bytes x 8 linhas por slot, em assembly (a versao
 * em C era lenta demais com 9 slots por quadro). */
static unsigned char save_pool[NSAVE * 24];
static unsigned char save_bx[NSAVE], save_y[NSAVE], save_on[NSAVE];

static void save_under(int slot, int x, int y);
static void restore_under(int slot);
#asm
_save_under:
    push ix
    ld ix,0
    add ix,sp
    ld a,(ix+4)         ; y
    ld (su_y),a
    ld a,(ix+6)         ; x
    srl a
    srl a
    cp 30
    jr c,su_bxok
    ld a,29
su_bxok:
    ld (su_bx),a
    ld a,(ix+8)         ; slot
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
    ld hl,_save_on
    add hl,de
    ld (hl),1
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
    ld bc,_save_pool
    add hl,bc
    ld a,(su_slot)
    add a,a
    add a,a
    add a,a
    add a,a
    ld e,a
    ld d,0
    add hl,de           ; hl = pool + slot*24
    ld bc,29
    ld (su_sadd),bc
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
    ld bc,_save_pool
    add hl,bc
    ld a,(su_slot)
    add a,a
    add a,a
    add a,a
    add a,a
    ld e,a
    ld d,0
    add hl,de           ; hl = pool + slot*24
    ld bc,0
    ld (su_sadd),bc
    ld bc,29
    ld (su_dadd),bc
su_copy:
    ld a,8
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
su_rows: db 0
su_sadd: dw 0
su_dadd: dw 0
#endasm

#define AY_MIXER 0x5A /* tom A+B, ruido C, IOA saida, IOB entrada */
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
 * Canal A: efeitos. Canal B: linha de baixo. Ruido no C. */
static int sfx_frames;
static int music_on;
static int music_step;
static int game_frame_fwd;
static int sfx_kind; /*1 pegar 2 arremesso 3 par 4 erro 5 atordoar
                        6 morte 7 rodada 8 vida extra 9 estrela */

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
    ay_tone(1, 0, 0);
    ay_noise(16, 0);
    sfx_frames = 0;
}

/* Linha de baixo original (canal B), 64 passos; 0 = pausa. */
static const unsigned int bass_line[64] = {
    321,0,321,0,255,0,321,0, 382,0,382,0,303,0,382,0,
    285,0,285,0,240,0,285,0, 255,0,255,0,321,0,340,0,
    321,0,321,0,255,0,321,0, 382,0,382,0,303,0,428,0,
    340,0,321,0,285,0,255,0, 240,0,255,0,285,0,321,0
};
static void music_tick(void)
{
    unsigned int per;
    if (!music_on) { ay_tone(1, 0, 0); return; }
    if ((game_frame_fwd & 7) != 0)
        return;
    per = bass_line[music_step & 63];
    music_step++;
    if (per)
        ay_tone(1, (int)per, 6);
    else
        ay_tone(1, 0, 0);
}

static void sfx_start(int kind)
{
    static const unsigned char dur[10] =
        {0, 10, 12, 36, 16, 20, 44, 60, 48, 30};
    sfx_kind = kind;
    sfx_frames = dur[kind];
}

static void sfx_tick(int dt)
{
    int t;
    if (sfx_frames <= 0)
        return;
    sfx_frames -= dt;
    if (sfx_frames <= 0) {
        ay_tone(0, 0, 0);
        ay_noise(16, 0);
        return;
    }
    t = sfx_frames;
    if (sfx_kind == 1) {            /* pegar carta: sobe */
        ay_tone(0, 200 - (10 - t) * 12, 10);
    } else if (sfx_kind == 2) {     /* arremesso: assobio */
        ay_tone(0, 120 + (12 - t) * 18, 8);
        ay_noise(20, 5);
    } else if (sfx_kind == 3) {     /* par: arpejo */
        ay_tone(0, 255 - ((36 - t) / 9) * 45, 11);
    } else if (sfx_kind == 4) {     /* erro: grave curto */
        ay_tone(0, 340 + (16 - t) * 10, 10);
    } else if (sfx_kind == 5) {     /* atordoar: ruido */
        ay_noise(8 + (20 - t) / 2, 11);
        ay_tone(0, 160 + (20 - t) * 14, 8);
    } else if (sfx_kind == 6) {     /* morte: desce */
        ay_tone(0, 140 + (44 - t) * 9, 11);
        ay_noise(14, 7);
    } else if (sfx_kind == 7) {     /* rodada limpa: fanfarra */
        ay_tone(0, 255 - ((60 - t) / 12) * 36, 11);
    } else if (sfx_kind == 8) {     /* vida extra */
        ay_tone(0, 191 - ((48 - t) / 12) * 30, 11);
    } else {                        /* estrela */
        ay_tone(0, 127 - ((30 - t) / 10) * 24, 11);
    }
}

/* ---------------- estado exposto (smoke test le pelo.map) ------- */
int hero_x, hero_y, hero_dir;
unsigned int score;
int lives;
int round_no;
int pairs_left;
int carrying;            /* letra 0..7 ou -1 (maos vazias) */
int matches_count;
int throws_count;
int deaths_count;
int stuns_count;
int combo;
int enemies_active;
int enemy_speed;         /* decimos de px por passo do mais rapido */
int game_state;
int difficulty;          /* 0 facil 1 normal 2 dificil */
int time_left;
int cards_on_floor;
unsigned char card_tx[MAXCARD], card_ty[MAXCARD];
unsigned char card_letter[MAXCARD], card_on[MAXCARD];
unsigned char en_x[MAXEN], en_y[MAXEN], en_on[MAXEN];
unsigned char en_type[MAXEN];
int throw_on, throw_x, throw_y, throw_letter;
int star_on, star_x, star_y;

static unsigned int hi_score;
static int game_frame;
static int state_timer;
static int invuln;
static int fire_prev;
static int hero_acc;
static unsigned int rng_state;
static unsigned int next_extra;
static int matches_this_round;
static int star_spawned;
static int hud_dirty;
static int status_dirty;

static unsigned char maze_wall[ROWS][COLS];
static int slot_tx[MAXCARD], slot_ty[MAXCARD], slot_count;
static int hero_spawn_tx, hero_spawn_ty;
static int en_spawn_tx[MAXEN], en_spawn_ty[MAXEN], en_spawn_count;
static int carry_origin_tx, carry_origin_ty;

static signed char en_dir[MAXEN];
static unsigned char en_acc[MAXEN];
static unsigned char en_stun[MAXEN];
static unsigned char en_pause[MAXEN];
static unsigned char en_waypoint[MAXEN];

static int throw_dir;
static int star_timer;

#define MAXPART_L MAXPART
static signed char part_x[MAXPART_L], part_y[MAXPART_L];
static signed char part_vx[MAXPART_L], part_vy[MAXPART_L];
static unsigned char part_life[MAXPART_L], part_col[MAXPART_L];

static const char letter_set[9] = "ABCDEFGH";
static const signed char dir_dx[4] = {1, -1, 0, 0};
static const signed char dir_dy[4] = {0, 0, 1, -1};
static const signed char dir_opp[4] = {1, 0, 3, 2};

/* 8 labirintos originais 16x21: # parede,. piso, C vaga de carta,
 * P nascimento do heroi, E nascimento de inimigo. */
static const char *mazes[8][ROWS] = {
{ "################",
  "#C....#....#..C#",
  "#.....#....#...#",
  "#.##.......##..#",
  "#.##.#####.....#",
  "#....#...#..#..#",
  "#.C..#.#.#..#.C#",
  "#....#.#....#..#",
  "###..#..#####..#",
  "#......E.......#",
  "#.####.P.####..#",
  "#......E.......#",
  "#..#####..#..###",
  "#..#......#....#",
  "#C.#.####.####.#",
  "#..#....#......#",
  "#..####.#.####.#",
  "#.......#....#.#",
  "#.#####...##...#",
  "#C.....E......C#",
  "################" },
{ "################",
  "#C...#......#.C#",
  "#....#..##..#..#",
  "#.##....##.....#",
  "#.##.######.##.#",
  "#..............#",
  "#..####..####..#",
  "#..#..C..C..#..#",
  "#..#........#..#",
  "#..#.##EE##.#..#",
  "#.....#P#......#",
  "#..#.##EE##.#..#",
  "#..#........#..#",
  "#..#..C..C..#..#",
  "#..####..####..#",
  "#..............#",
  "#.##.######.##.#",
  "#.##....##.....#",
  "#....#..##..#..#",
  "#C...#......#.C#",
  "################" },
{ "################",
  "#C..#......#..C#",
  "#...#..##..#...#",
  "#.#....##....#.#",
  "#.#.########.#.#",
  "#.#..........#.#",
  "#.####.##.####.#",
  "#......##......#",
  "#.####....####.#",
  "#....#.EE.#....#",
  "#.C..#..P..#..C#",
  "#....#.EE.#....#",
  "#.####....####.#",
  "#......##......#",
  "#.####.##.####.#",
  "#.#..........#.#",
  "#.#.########.#.#",
  "#.#....##....#.#",
  "#...#..##..#...#",
  "#C..#......#..C#",
  "################" },
{ "################",
  "#C....##....#.C#",
  "#.....##....#..#",
  "#.##.......##..#",
  "#.##.#####.....#",
  "#....#...#..##.#",
  "#....#.#.#.....#",
  "#.##.#.#.#####.#",
  "#....#.#.......#",
  "#..###.EE.###..#",
  "#......P.......#",
  "#..###.EE.###..#",
  "#....#.#.......#",
  "#.##.#.#.#####.#",
  "#....#.#.#.....#",
  "#....#...#..##.#",
  "#.##.#####.....#",
  "#.##.......##..#",
  "#.....##....#..#",
  "#C....##....#.C#",
  "################" },
{ "################",
  "#C.#........#.C#",
  "#..#.######.#..#",
  "#..#.#....#.#..#",
  "#....#.##.#....#",
  "#.##...##...##.#",
  "#.##.######.##.#",
  "#..............#",
  "#..###.EE.###..#",
  "#..#........#..#",
  "#C.#...P....#.C#",
  "#..#........#..#",
  "#..###.EE.###..#",
  "#..............#",
  "#.##.######.##.#",
  "#.##...##...##.#",
  "#....#.##.#....#",
  "#..#.#....#.#..#",
  "#..#.######.#..#",
  "#C.#........#.C#",
  "################" },
{ "################",
  "#C......##....C#",
  "#.####..##..##.#",
  "#.#.....##...#.#",
  "#.#.########.#.#",
  "#.#..........#.#",
  "#.####.##.####.#",
  "#......##......#",
  "####.######.####",
  "#......EE......#",
  "#.####.P..####.#",
  "#......EE......#",
  "####.######.####",
  "#......##......#",
  "#.####.##.####.#",
  "#.#..........#.#",
  "#.#.########.#.#",
  "#.#.....##...#.#",
  "#.####..##..##.#",
  "#C......##....C#",
  "################" },
{ "################",
  "#C...#....#...C#",
  "#....#....#....#",
  "#.##...##...##.#",
  "#....#....#....#",
  "#....######....#",
  "#..............#",
  "#..##..EE..##..#",
  "#..##......##..#",
  "#......##......#",
  "#..##..P...##..#",
  "#......##......#",
  "#..##......##..#",
  "#..##..EE..##..#",
  "#..............#",
  "#....######....#",
  "#....#....#....#",
  "#.##...##...##.#",
  "#....#....#....#",
  "#C...#....#...C#",
  "################" },
{ "################",
  "#C..##......##C#",
  "#...##..##..##.#",
  "#.#.....##...#.#",
  "#.#.########.#.#",
  "#.#..........#.#",
  "#.####.##.####.#",
  "#......##......#",
  "#.####....####.#",
  "#....#.EE.#....#",
  "#.C..#..P..#..C#",
  "#....#.EE.#....#",
  "#.####....####.#",
  "#......##......#",
  "#.####.##.####.#",
  "#.#..........#.#",
  "#.#.########.#.#",
  "#.#.....##...#.#",
  "#...##..##..##.#",
  "#C..##......##C#",
  "################" }
};

static int rnd(int n)
{
    rng_state = rng_state * 25173U + 13849U;
    return (int)((rng_state >> 8) % (unsigned int)n);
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
        next_extra += 10000;
        lives++;
        sfx_start(8);
        hud_dirty = 1;
    }
    mirror_score();
}

/* ---------------- labirinto: leitura e consultas ---------------- */
static void load_maze(int idx)
{
    int x, y;
    slot_count = 0;
    en_spawn_count = 0;
    hero_spawn_tx = 7;
    hero_spawn_ty = 10;
    for (y = 0; y < ROWS; y++)
        for (x = 0; x < COLS; x++) {
            char ch = mazes[idx][y][x];
            maze_wall[y][x] = (ch == '#');
            if (ch == 'C' && slot_count < MAXCARD) {
                slot_tx[slot_count] = x;
                slot_ty[slot_count] = y;
                slot_count++;
            } else if (ch == 'P') {
                hero_spawn_tx = x;
                hero_spawn_ty = y;
            } else if (ch == 'E' && en_spawn_count < MAXEN) {
                en_spawn_tx[en_spawn_count] = x;
                en_spawn_ty[en_spawn_count] = y;
                en_spawn_count++;
            }
        }
}

static int tile_wall(int tx, int ty)
{
    if (tx < 0 || tx >= COLS || ty < 0 || ty >= ROWS)
        return 1;
    return maze_wall[ty][tx] != 0;
}

static unsigned char card_grid[ROWS * COLS]; /* indice+1 ou 0 */

static int card_at(int tx, int ty)
{
    unsigned char v;
    if (tx < 0 || tx >= COLS || ty < 0 || ty >= ROWS)
        return -1;
    v = card_grid[ty * COLS + tx];
    if (v == 0)
        return -1;
    return v - 1;
}

static void card_grid_clear(void)
{
    int i;
    for (i = 0; i < ROWS * COLS; i++)
        card_grid[i] = 0;
}

/* caixa 8x8 encolhida (1..6) cabe no piso? Cartas contam como
 * parede apenas quando solid_cards (maos ocupadas / inimigos). */
static int box_free(int x, int y, int solid_cards)
{
    int tx0 = (x + 1) >> 3, tx1 = (x + 6) >> 3;
    int ty0 = (y - OY + 1) >> 3, ty1 = (y - OY + 6) >> 3;
    int tx, ty;
    if (tx0 < 0 || tx1 >= COLS || ty0 < 0 || ty1 >= ROWS)
        return 0;
    for (ty = ty0; ty <= ty1; ty++)
        for (tx = tx0; tx <= tx1; tx++) {
            if (maze_wall[ty][tx])
                return 0;
            if (solid_cards && card_grid[ty * COLS + tx])
                return 0;
        }
    return 1;
}

static int tile_free_for_enemy(int tx, int ty)
{
    if (tx < 0 || tx >= COLS || ty < 0 || ty >= ROWS)
        return 0;
    if (maze_wall[ty][tx])
        return 0;
    if (card_grid[ty * COLS + tx])
        return 0;
    return 1;
}

/* BFS (busca em largura) a partir do alvo: distancia por casa. */
static unsigned char bfs_qx[ROWS * COLS];
static unsigned char bfs_qy[ROWS * COLS];
static unsigned char bfs_cache[4][ROWS * COLS];
static signed char bfs_cache_tx[4], bfs_cache_ty[4];
static unsigned char bfs_cache_ver[4];
static int bfs_cache_next;
static int cards_version;
static unsigned char *bfs_cur;

static void bfs_from(int tx, int ty)
{
    int head = 0, tail = 0, i, slot;
    unsigned char *bfs_dist;
    for (slot = 0; slot < 4; slot++)
        if (bfs_cache_tx[slot] == tx && bfs_cache_ty[slot] == ty &&
            bfs_cache_ver[slot] == (unsigned char)cards_version) {
            bfs_cur = bfs_cache[slot];
            return;
        }
    slot = bfs_cache_next;
    bfs_cache_next = (bfs_cache_next + 1) & 3;
    bfs_cache_tx[slot] = (signed char)tx;
    bfs_cache_ty[slot] = (signed char)ty;
    bfs_cache_ver[slot] = (unsigned char)cards_version;
    bfs_dist = bfs_cache[slot];
    bfs_cur = bfs_dist;
    for (i = 0; i < ROWS * COLS; i++)
        bfs_dist[i] = 255;
    if (tile_wall(tx, ty))
        return;
    bfs_dist[ty * COLS + tx] = 0;
    bfs_qx[tail] = (unsigned char)tx;
    bfs_qy[tail] = (unsigned char)ty;
    tail++;
    while (head < tail) {
        int cx = bfs_qx[head];
        int cy = bfs_qy[head];
        int cd = bfs_dist[cy * COLS + cx] + 1;
        int d;
        head++;
        for (d = 0; d < 4; d++) {
            int nx = cx + dir_dx[d], ny = cy + dir_dy[d];
            int ni;
            if (nx < 0 || nx >= COLS || ny < 0 || ny >= ROWS)
                continue;
            if (maze_wall[ny][nx] || card_grid[ny * COLS + nx])
                continue;
            ni = ny * COLS + nx;
            if (bfs_dist[ni] != 255)
                continue;
            bfs_dist[ni] = (unsigned char)cd;
            bfs_qx[tail] = (unsigned char)nx;
            bfs_qy[tail] = (unsigned char)ny;
            tail++;
        }
    }
}

/* ---------------- desenho da cena ---------------- */
static void draw_floor_tile(int tx, int ty)
{
    rect_fast(OX + tx * TILE, OY + ty * TILE, TILE, TILE, COL_BLUE);
}

static void draw_card_tile(int tx, int ty, int letter)
{
    int x = OX + tx * TILE, y = OY + ty * TILE;
    char buf[2];
    rect_fast(x, y, TILE, TILE, COL_BLUE);
    rect_fast(x + 1, y, 6, 8, COL_YELLOW);
    plot(x + 1, y, COL_RED);
    plot(x + 6, y, COL_RED);
    plot(x + 1, y + 7, COL_RED);
    plot(x + 6, y + 7, COL_RED);
    buf[0] = letter_set[letter & 7];
    buf[1] = 0;
    draw_text(x + 2, y + 2, buf, COL_BLUE, 1);
}

static void draw_scene(void)
{
    int x, y, i;
    rect_fast(0, 0, 128, 192, COL_BLUE);
    for (y = 0; y < ROWS; y++)
        for (x = 0; x < COLS; x++)
            if (maze_wall[y][x]) {
                rect_fast(OX + x * TILE, OY + y * TILE,
                          TILE, TILE, COL_RED);
                rect_fast(OX + x * TILE, OY + y * TILE,
                          TILE, 2, COL_YELLOW);
                plot(OX + x * TILE + 3, OY + y * TILE + 5,
                     COL_YELLOW);
            }
    for (i = 0; i < MAXCARD; i++)
        if (card_on[i])
            draw_card_tile(card_tx[i], card_ty[i], card_letter[i]);
    hud_dirty = 1;
    status_dirty = 1;
}

static void draw_hud(void)
{
    int i;
    rect_fast(0, 0, 128, 14, COL_BLUE);
    draw_text(2, 2, "PONTOS", COL_GREEN, 1);
    draw_num(28, 2, score, 5, COL_YELLOW);
    draw_text(56, 2, "ROD", COL_GREEN, 1);
    draw_num(70, 2, (unsigned int)round_no, 2, COL_YELLOW);
    draw_text(84, 2, "TEMPO", COL_GREEN, 1);
    draw_num(108, 2, (unsigned int)time_left, 2,
             time_left <= 15 ? COL_RED : COL_YELLOW);
    draw_text(2, 9, "VIDAS", COL_GREEN, 1);
    for (i = 0; i < lives && i < 6; i++)
        rect_fast(26 + i * 6, 9, 4, 4, COL_GREEN);
    draw_text(66, 9, "PARES", COL_GREEN, 1);
    draw_num(90, 9, (unsigned int)pairs_left, 2, COL_YELLOW);
    if (combo > 1) {
        draw_text(104, 9, "X", COL_RED, 1);
        draw_num(110, 9, (unsigned int)combo, 1, COL_RED);
    }
    hud_dirty = 0;
}

static void draw_status(void)
{
    rect_fast(0, 184, 128, 8, COL_BLUE);
    if (carrying >= 0) {
        char buf[2];
        draw_text(2, 186, "CARTA", COL_GREEN, 1);
        rect_fast(26, 184, 8, 8, COL_YELLOW);
        buf[0] = letter_set[carrying & 7];
        buf[1] = 0;
        draw_text(28, 186, buf, COL_BLUE, 1);
        draw_text(38, 186, "FOGO ARREMESSA NA IGUAL", COL_YELLOW, 1);
    } else {
        draw_text(2, 186, "PEGUE UMA CARTA", COL_YELLOW, 1);
        draw_text(74, 186, "RECORDE", COL_GREEN, 1);
        draw_num(104, 186, hi_score, 5, COL_YELLOW);
    }
    status_dirty = 0;
}

static void draw_banner(const char *l1, const char *l2)
{
    rect_fast(14, 78, 100, 34, COL_BLUE);
    rect_fast(14, 78, 100, 2, COL_YELLOW);
    rect_fast(14, 110, 100, 2, COL_YELLOW);
    rect_fast(14, 78, 2, 34, COL_YELLOW);
    rect_fast(112, 78, 2, 34, COL_YELLOW);
    draw_text_c(86, l1, COL_YELLOW, 2);
    if (l2)
        draw_text_c(102, l2, COL_GREEN, 1);
}

/* ---------------- particulas ---------------- */
static int part_alive;

static void spawn_particles(int x, int y, unsigned char col, int n)
{
    int i, done = 0;
    for (i = 0; i < MAXPART_L && done < n; i++) {
        if (part_life[i] == 0) {
            part_x[i] = (signed char)x;
            part_y[i] = (signed char)y;
            part_vx[i] = (signed char)(rnd(5) - 2);
            part_vy[i] = (signed char)(rnd(5) - 2);
            if (part_vx[i] == 0 && part_vy[i] == 0)
                part_vy[i] = -1;
            part_life[i] = (unsigned char)(12 + rnd(14));
            part_col[i] = col;
            part_alive++;
            done++;
        }
    }
}

static void erase_particles(void)
{
    int i;
    if (part_alive == 0)
        return;
    for (i = 0; i < MAXPART_L; i++)
        if (part_life[i] > 0) {
            int tx = part_x[i] >> 3;
            int ty = (part_y[i] - OY) >> 3;
            if (!tile_wall(tx, ty) && card_at(tx, ty) < 0)
                plot(part_x[i], part_y[i], COL_BLUE);
        }
}

static void step_particles(void)
{
    int i;
    if (part_alive == 0)
        return;
    for (i = 0; i < MAXPART_L; i++)
        if (part_life[i] > 0) {
            part_life[i]--;
            if (part_life[i] == 0)
                part_alive--;
            part_x[i] = (signed char)(part_x[i] + part_vx[i]);
            part_y[i] = (signed char)(part_y[i] + part_vy[i]);
            if (part_life[i] > 0 &&
                (part_x[i] < 1 || part_x[i] > 126 ||
                 part_y[i] < OY + 1 || part_y[i] > 182)) {
                part_life[i] = 0;
                part_alive--;
            }
        }
}

static void draw_particles(void)
{
    int i;
    if (part_alive == 0)
        return;
    for (i = 0; i < MAXPART_L; i++)
        if (part_life[i] > 0) {
            int tx = part_x[i] >> 3;
            int ty = (part_y[i] - OY) >> 3;
            if (!tile_wall(tx, ty) && card_at(tx, ty) < 0)
                plot(part_x[i], part_y[i], part_col[i]);
        }
}

/* ---------------- entidades: apagar/desenhar ---------------- */
static void erase_entities(void)
{
    int i;
    restore_under(SLOT_STAR);
    restore_under(SLOT_THROW);
    for (i = MAXEN - 1; i >= 0; i--)
        restore_under(SLOT_EN + i);
    restore_under(SLOT_HERO);
}

static void draw_entities(void)
{
    int i, frame = (game_frame >> 3) & 1;
    if (game_state != ST_DEATH || (game_frame & 4)) {
        if (!(invuln > 0 && (game_frame & 2))) {
            save_under(SLOT_HERO, hero_x, hero_y);
            draw_sprite(hero_x, hero_y, spr_hero[frame]);
            if (carrying >= 0) {
                char buf[2];
                rect_fast(hero_x + 1, hero_y - 7, 6, 7, COL_YELLOW);
                buf[0] = letter_set[carrying & 7];
                buf[1] = 0;
                draw_text(hero_x + 2, hero_y - 6, buf, COL_BLUE, 1);
            }
        }
    }
    for (i = 0; i < MAXEN; i++)
        if (en_on[i]) {
            save_under(SLOT_EN + i, en_x[i], en_y[i]);
            if (en_stun[i] > 0)
                draw_sprite(en_x[i], en_y[i], spr_stun);
            else
                draw_sprite(en_x[i], en_y[i],
                            spr_enemy[en_type[i]][frame]);
        }
    if (throw_on) {
        char buf[2];
        save_under(SLOT_THROW, throw_x, throw_y);
        rect_fast(throw_x + 1, throw_y, 6, 8, COL_YELLOW);
        buf[0] = letter_set[throw_letter & 7];
        buf[1] = 0;
        draw_text(throw_x + 2, throw_y + 2, buf, COL_RED, 1);
    }
    if (star_on && (game_frame & 16) == 0) {
        save_under(SLOT_STAR, star_x, star_y);
        draw_sprite(star_x, star_y, spr_star);
    }
}

/* ---------------- rodada: montagem ---------------- */
static int floor_neighbors(int tx, int ty)
{
    int d, n = 0;
    for (d = 0; d < 4; d++)
        if (!tile_wall(tx + dir_dx[d], ty + dir_dy[d]))
            n++;
    return n;
}

static int place_card_at(int letter, int tx, int ty)
{
    int i;
    for (i = 0; i < MAXCARD; i++)
        if (!card_on[i]) {
            card_on[i] = 1;
            card_tx[i] = (unsigned char)tx;
            card_ty[i] = (unsigned char)ty;
            card_letter[i] = (unsigned char)letter;
            card_grid[ty * COLS + tx] = (unsigned char)(i + 1);
            cards_on_floor++;
            cards_version++;
            return 1;
        }
    return 0;
}

/* acha casa livre para uma carta voltar ao chao perto de (cx,cy) */
static int drop_card_near(int letter, int cx, int cy)
{
    int r, tx, ty;
    for (r = 0; r < 12; r++)
        for (ty = cy - r; ty <= cy + r; ty++)
            for (tx = cx - r; tx <= cx + r; tx++) {
                int adx = tx - cx, ady = ty - cy;
                if (adx < 0) adx = -adx;
                if (ady < 0) ady = -ady;
                if (adx + ady != r)
                    continue;
                if (tile_wall(tx, ty) || card_at(tx, ty) >= 0)
                    continue;
                if (tx == (hero_x >> 3) &&
                    ty == ((hero_y - OY) >> 3))
                    continue;
                if (place_card_at(letter, tx, ty)) {
                    draw_card_tile(tx, ty, letter);
                    return 1;
                }
            }
    return 0;
}

static const unsigned char type_order[6] =
    { EN_CHASER, EN_WANDER, EN_AMBUSH, EN_PATROL, EN_GUARD,
      EN_SPEED };
static const signed char corner_tx[4] = {1, 14, 14, 1};
static const signed char corner_ty[4] = {1, 1, 19, 19};

static void reset_enemies(void)
{
    int i;
    for (i = 0; i < MAXEN; i++) {
        int tx, ty;
        en_on[i] = (i < enemies_active);
        en_stun[i] = 0;
        en_pause[i] = (unsigned char)(60 + i * 30);
        en_acc[i] = 0;
        en_dir[i] = DIR_LEFT;
        en_waypoint[i] = (unsigned char)(i & 3);
        en_type[i] = type_order[(i + round_no - 1) % 6];
        if (i < en_spawn_count) {
            tx = en_spawn_tx[i];
            ty = en_spawn_ty[i];
        } else {
            tx = corner_tx[i & 3];
            ty = corner_ty[i & 3];
            while (tile_wall(tx, ty) && tx < 14)
                tx++;
            while (tile_wall(tx, ty) && ty < 19)
                ty++;
        }
        en_x[i] = (unsigned char)(OX + tx * TILE);
        en_y[i] = (unsigned char)(OY + ty * TILE);
    }
}

static int need_redraw;
static char banner1[16];
static char banner2[24];

static void set_banner(const char *l1, const char *l2)
{
    int i;
    for (i = 0; l1[i] && i < 15; i++)
        banner1[i] = l1[i];
    banner1[i] = 0;
    for (i = 0; l2 && l2[i] && i < 23; i++)
        banner2[i] = l2[i];
    banner2[i] = 0;
    need_redraw = 1;
}

static void setup_round(void)
{
    int i, j, pairs, cand_count = 0;
    static unsigned char cand_tx[ROWS * COLS];
    static unsigned char cand_ty[ROWS * COLS];
    static unsigned char letters[MAXCARD];

    load_maze((round_no - 1) % 8);
    pairs = 4 + (round_no - 1) / 2;
    if (pairs > 8) pairs = 8;
    pairs_left = pairs;
    matches_this_round = 0;
    star_spawned = 0;
    star_on = 0;
    throw_on = 0;
    carrying = -1;
    combo = 1;
    for (i = 0; i < MAXCARD; i++)
        card_on[i] = 0;
    card_grid_clear();
    cards_on_floor = 0;
    cards_version++;
    for (i = 0; i < MAXPART_L; i++)
        part_life[i] = 0;
    part_alive = 0;

    hero_x = OX + hero_spawn_tx * TILE;
    hero_y = OY + hero_spawn_ty * TILE;
    hero_dir = DIR_RIGHT;
    hero_acc = 0;
    invuln = 180;       /* os inimigos nascem perto do centro */

    /* casas candidatas: piso aberto, longe do heroi e dos
     * nascimentos dos inimigos */
    {
        int tx, ty;
        for (ty = 1; ty < ROWS - 1; ty++)
            for (tx = 1; tx < COLS - 1; tx++) {
                int dx = tx - hero_spawn_tx;
                int dy = ty - hero_spawn_ty;
                if (tile_wall(tx, ty))
                    continue;
                if (floor_neighbors(tx, ty) < 3)
                    continue;
                if (dx < 0) dx = -dx;
                if (dy < 0) dy = -dy;
                if (dx + dy < 4)
                    continue;
                cand_tx[cand_count] = (unsigned char)tx;
                cand_ty[cand_count] = (unsigned char)ty;
                cand_count++;
            }
    }
    for (i = cand_count - 1; i > 0; i--) {
        int k = rnd(i + 1);
        unsigned char t;
        t = cand_tx[i]; cand_tx[i] = cand_tx[k]; cand_tx[k] = t;
        t = cand_ty[i]; cand_ty[i] = cand_ty[k]; cand_ty[k] = t;
    }
    for (i = 0; i < pairs; i++) {
        letters[i * 2] = (unsigned char)i;
        letters[i * 2 + 1] = (unsigned char)i;
    }
    for (i = pairs * 2 - 1; i > 0; i--) {
        int k = rnd(i + 1);
        unsigned char t = letters[i];
        letters[i] = letters[k];
        letters[k] = t;
    }
    /* coloca com espacamento minimo de 2 casas; relaxa se faltar */
    {
        int placed = 0, min_gap = 3;
        while (placed < pairs * 2 && min_gap >= 1) {
            for (i = 0; i < cand_count && placed < pairs * 2; i++) {
                int ok = 1;
                if (card_at(cand_tx[i], cand_ty[i]) >= 0)
                    continue;
                for (j = 0; j < MAXCARD; j++)
                    if (card_on[j]) {
                        int dx = cand_tx[i] - card_tx[j];
                        int dy = cand_ty[i] - card_ty[j];
                        if (dx < 0) dx = -dx;
                        if (dy < 0) dy = -dy;
                        if (dx + dy < min_gap)
                            ok = 0;
                    }
                if (ok) {
                    place_card_at(letters[placed],
                                  cand_tx[i], cand_ty[i]);
                    placed++;
                }
            }
            min_gap--;
        }
    }

    enemies_active = 2 + (round_no - 1) / 2 + difficulty;
    if (enemies_active > MAXEN) enemies_active = MAXEN;
    enemy_speed = 5 + difficulty + (round_no - 1) / 3;
    if (enemy_speed > 8) enemy_speed = 8;
    reset_enemies();

    time_left = 99 - difficulty * 10 - (round_no - 1) * 2;
    if (time_left < 45) time_left = 45;

    game_state = ST_INTRO;
    state_timer = 75;
    {
        char l1[16];
        int k = 0;
        const char *pre = "RODADA ";
        while (pre[k]) { l1[k] = pre[k]; k++; }
        if (round_no >= 10)
            l1[k++] = (char)('0' + round_no / 10);
        l1[k++] = (char)('0' + round_no % 10);
        l1[k] = 0;
        set_banner(l1, "ACHE OS PARES DE LETRAS");
    }
    draw_scene();
    draw_banner(banner1, banner2);
    need_redraw = 0;
    hud_dirty = 1;
    status_dirty = 1;
}

/* ---------------- jogabilidade ---------------- */
static int hero_tx(void) { return (hero_x + 4) >> 3; }
static int hero_ty(void) { return (hero_y - OY + 4) >> 3; }

static void start_death(const char *why)
{
    if (game_state != ST_PLAY)
        return;
    lives--;
    deaths_count++;
    combo = 1;
    sfx_start(6);
    spawn_particles(hero_x + 4, hero_y + 4, COL_YELLOW, 14);
    /* cartas na mao ou voando voltam ao chao */
    if (carrying >= 0) {
        drop_card_near(carrying, carry_origin_tx, carry_origin_ty);
        carrying = -1;
    }
    if (throw_on) {
        throw_on = 0;
        drop_card_near(throw_letter, carry_origin_tx,
                       carry_origin_ty);
    }
    game_state = ST_DEATH;
    state_timer = 80;
    set_banner("AI!", why);
    hud_dirty = 1;
    status_dirty = 1;
}

static void respawn_hero(void)
{
    hero_x = OX + hero_spawn_tx * TILE;
    hero_y = OY + hero_spawn_ty * TILE;
    hero_dir = DIR_RIGHT;
    invuln = 100;
    reset_enemies();
    game_state = ST_PLAY;
    need_redraw = 1;
}

static void round_cleared(void)
{
    int bonus = 500 + time_left * 10;
    add_score(bonus);
    sfx_start(7);
    spawn_particles(hero_x + 4, hero_y + 4, COL_GREEN, 18);
    game_state = ST_CLEAR;
    state_timer = 100;
    set_banner("RODADA LIMPA!", "BONUS DE TEMPO SOMADO");
    hud_dirty = 1;
}

static void spawn_star(void)
{
    int tries;
    for (tries = 0; tries < 60; tries++) {
        int tx = 1 + rnd(COLS - 2);
        int ty = 1 + rnd(ROWS - 2);
        int dx = tx - hero_tx(), dy = ty - hero_ty();
        if (tile_wall(tx, ty) || card_at(tx, ty) >= 0)
            continue;
        if (dx < 0) dx = -dx;
        if (dy < 0) dy = -dy;
        if (dx + dy < 5)
            continue;
        star_x = OX + tx * TILE;
        star_y = OY + ty * TILE;
        star_on = 1;
        star_timer = 320;
        return;
    }
}

static void land_thrown(int tx, int ty, int missed)
{
    throw_on = 0;
    if (tx == hero_tx() && ty == hero_ty()) {
        carrying = throw_letter;    /* volta para a mao */
        status_dirty = 1;
        if (missed) {
            combo = 1;
            hud_dirty = 1;
        }
        return;
    }
    if (!drop_card_near(throw_letter, tx, ty)) {
        carrying = throw_letter;
        status_dirty = 1;
    }
    if (missed) {
        combo = 1;
        hud_dirty = 1;
    }
}

static void step_throw(void)
{
    int sub;
    if (!throw_on)
        return;
    for (sub = 0; sub < 3 && throw_on; sub++) {
        int cx, cy, tx, ty, ci, i;
        throw_x += dir_dx[throw_dir];
        throw_y += dir_dy[throw_dir];
        cx = throw_x + 4;
        cy = throw_y + 4;
        tx = cx >> 3;
        ty = (cy - OY) >> 3;
        /* inimigo atingido: atordoa */
        for (i = 0; i < MAXEN; i++)
            if (en_on[i] && en_stun[i] == 0) {
                int dx = cx - (en_x[i] + 4);
                int dy = cy - (en_y[i] + 4);
                if (dx < 0) dx = -dx;
                if (dy < 0) dy = -dy;
                if (dx < 6 && dy < 6) {
                    en_stun[i] = 160;
                    stuns_count++;
                    add_score(50);
                    sfx_start(5);
                    spawn_particles(cx, cy, COL_YELLOW, 8);
                    land_thrown(tx - dir_dx[throw_dir],
                                ty - dir_dy[throw_dir], 0);
                    return;
                }
            }
        if (tile_wall(tx, ty)) {
            land_thrown(tx - dir_dx[throw_dir],
                        ty - dir_dy[throw_dir], 0);
            sfx_start(4);
            return;
        }
        ci = card_at(tx, ty);
        if (ci >= 0) {
            if (card_letter[ci] == throw_letter) {
                /* par! as duas somem */
                card_on[ci] = 0;
                card_grid[ty * COLS + tx] = 0;
                cards_on_floor--;
                cards_version++;
                draw_floor_tile(tx, ty);
                throw_on = 0;
                pairs_left--;
                matches_count++;
                matches_this_round++;
                add_score(200 * combo);
                if (combo < 5)
                    combo++;
                sfx_start(3);
                spawn_particles(cx, cy, COL_YELLOW, 14);
                hud_dirty = 1;
                if (matches_this_round == 2 && !star_spawned) {
                    star_spawned = 1;
                    spawn_star();
                }
                if (pairs_left <= 0)
                    round_cleared();
            } else {
                sfx_start(4);
                land_thrown(tx - dir_dx[throw_dir],
                            ty - dir_dy[throw_dir], 1);
            }
            return;
        }
    }
}

static void try_move_hero(int dir)
{
    int nx = hero_x + dir_dx[dir];
    int ny = hero_y + dir_dy[dir];
    int solid = carrying >= 0;
    if (box_free(nx, ny, solid)) {
        hero_x = nx;
        hero_y = ny;
        return;
    }
    /* ajuda de curva: alinha com a casa vizinha se estiver perto */
    if (dir == DIR_LEFT || dir == DIR_RIGHT) {
        int aligned = ((hero_y - OY + 4) >> 3) * TILE + OY;
        if (aligned != hero_y &&
            box_free(nx, aligned, solid)) {
            hero_x = nx;
            hero_y = aligned;
        }
    } else {
        int aligned = ((hero_x + 4) >> 3) * TILE + OX;
        if (aligned != hero_x &&
            box_free(aligned, ny, solid)) {
            hero_x = aligned;
            hero_y = ny;
        }
    }
}

static void step_hero(int input)
{
    int dir = -1;
    if (input & MOVE_UP) dir = DIR_UP;
    else if (input & MOVE_DOWN) dir = DIR_DOWN;
    else if (input & MOVE_LEFT) dir = DIR_LEFT;
    else if (input & MOVE_RIGHT) dir = DIR_RIGHT;
    /* mantem a direcao atual se ela continua apertada */
    if (hero_dir == DIR_UP && (input & MOVE_UP)) dir = DIR_UP;
    else if (hero_dir == DIR_DOWN && (input & MOVE_DOWN))
        dir = DIR_DOWN;
    else if (hero_dir == DIR_LEFT && (input & MOVE_LEFT))
        dir = DIR_LEFT;
    else if (hero_dir == DIR_RIGHT && (input & MOVE_RIGHT))
        dir = DIR_RIGHT;

    if (dir >= 0) {
        hero_dir = dir;
        hero_acc += 13;
        while (hero_acc >= 10) {
            hero_acc -= 10;
            try_move_hero(dir);
        }
    } else {
        hero_acc = 0;
    }

    /* pegar carta */
    if (carrying < 0) {
        int ci = card_at(hero_tx(), hero_ty());
        if (ci >= 0) {
            carrying = card_letter[ci];
            carry_origin_tx = card_tx[ci];
            carry_origin_ty = card_ty[ci];
            card_on[ci] = 0;
            card_grid[carry_origin_ty * COLS + carry_origin_tx] = 0;
            cards_on_floor--;
            cards_version++;
            draw_floor_tile(carry_origin_tx, carry_origin_ty);
            sfx_start(1);
            status_dirty = 1;
        }
    }
    /* estrela bonus */
    if (star_on && hero_tx() == (star_x >> 3) &&
        hero_ty() == ((star_y - OY) >> 3)) {
        star_on = 0;
        add_score(300);
        sfx_start(9);
        spawn_particles(hero_x + 4, hero_y + 4, COL_YELLOW, 12);
        hud_dirty = 1;
    }
    /* arremessar */
    if ((input & MOVE_FIRE) && !fire_prev &&
        carrying >= 0 && !throw_on) {
        throw_on = 1;
        throw_x = hero_x;
        throw_y = hero_y;
        throw_dir = hero_dir;
        throw_letter = carrying;
        carrying = -1;
        throws_count++;
        sfx_start(2);
        status_dirty = 1;
    }
}

static int enemy_speed_of(int i)
{
    int s = enemy_speed;
    if (en_type[i] == EN_SPEED) s += 2;
    if (en_type[i] == EN_GUARD) s -= 1;
    if (en_type[i] == EN_WANDER) s -= 1;
    if (en_type[i] == EN_PATROL) s -= 1;
    if (s < 3) s = 3;
    if (s > 10) s = 10;
    return s;
}

static void enemy_choose_dir(int i)
{
    int tx = en_x[i] >> 3;
    int ty = (en_y[i] - OY) >> 3;
    int cands[4], nc = 0, d;
    int target_tx = hero_tx(), target_ty = hero_ty();
    int use_bfs = 1;

    if (en_type[i] == EN_AMBUSH) {
        target_tx += dir_dx[hero_dir] * 4;
        target_ty += dir_dy[hero_dir] * 4;
        if (target_tx < 1) target_tx = 1;
        if (target_tx > COLS - 2) target_tx = COLS - 2;
        if (target_ty < 1) target_ty = 1;
        if (target_ty > ROWS - 2) target_ty = ROWS - 2;
        if (tile_wall(target_tx, target_ty)) {
            target_tx = hero_tx();
            target_ty = hero_ty();
        }
    } else if (en_type[i] == EN_PATROL) {
        target_tx = corner_tx[en_waypoint[i]];
        target_ty = corner_ty[en_waypoint[i]];
        if (tx == target_tx && ty == target_ty) {
            en_waypoint[i] =
                (unsigned char)((en_waypoint[i] + 1) & 3);
            target_tx = corner_tx[en_waypoint[i]];
            target_ty = corner_ty[en_waypoint[i]];
        }
        while (tile_wall(target_tx, target_ty) &&
               target_tx < COLS - 2)
            target_tx++;
    } else if (en_type[i] == EN_GUARD) {
        int best = 999, j;
        target_tx = tx;
        target_ty = ty;
        for (j = 0; j < MAXCARD; j++)
            if (card_on[j]) {
                int dx = card_tx[j] - tx;
                int dy = card_ty[j] - ty;
                int dist;
                if (dx < 0) dx = -dx;
                if (dy < 0) dy = -dy;
                dist = dx + dy;
                if (dist < best) {
                    best = dist;
                    target_tx = card_tx[j];
                    target_ty = card_ty[j];
                }
            }
        if (best <= 1)
            use_bfs = 0;    /* ja guarda: vagueia em volta */
    } else if (en_type[i] == EN_WANDER) {
        use_bfs = 0;
    }

    for (d = 0; d < 4; d++)
        if (tile_free_for_enemy(tx + dir_dx[d],
                                ty + dir_dy[d]))
            cands[nc++] = d;
    if (nc == 0)
        return;
    /* evita voltar, salvo beco sem saida */
    if (nc > 1) {
        int kept[4], nk = 0;
        for (d = 0; d < nc; d++)
            if (cands[d] != dir_opp[en_dir[i]])
                kept[nk++] = cands[d];
        if (nk > 0) {
            for (d = 0; d < nk; d++)
                cands[d] = kept[d];
            nc = nk;
        }
    }
    if (!use_bfs || rnd(9) == 0) {
        en_dir[i] = (signed char)cands[rnd(nc)];
        return;
    }
    bfs_from(target_tx, target_ty);
    {
        int best_dir = cands[0], best_dist = 999;
        for (d = 0; d < nc; d++) {
            int nx = tx + dir_dx[cands[d]];
            int ny = ty + dir_dy[cands[d]];
            int dist = bfs_cur[ny * COLS + nx];
            if (dist < best_dist) {
                best_dist = dist;
                best_dir = cands[d];
            }
        }
        en_dir[i] = (signed char)best_dir;
    }
}

static void step_enemy(int i)
{
    int steps;
    if (!en_on[i])
        return;
    if (en_stun[i] > 0) {
        en_stun[i]--;
        return;
    }
    if (en_pause[i] > 0) {
        en_pause[i]--;
        return;
    }
    if (en_type[i] == EN_SPEED &&
        (game_frame + i * 37) % 200 == 199)
        en_pause[i] = 32;
    en_acc[i] = (unsigned char)(en_acc[i] + enemy_speed_of(i));
    steps = 0;
    while (en_acc[i] >= 10 && steps < 2) {
        int nx, ny;
        en_acc[i] = (unsigned char)(en_acc[i] - 10);
        steps++;
        if ((en_x[i] & 7) == 0 && ((en_y[i] - OY) & 7) == 0)
            enemy_choose_dir(i);
        nx = en_x[i] + dir_dx[en_dir[i]];
        ny = en_y[i] + dir_dy[en_dir[i]];
        if (box_free(nx, ny, 1)) {
            en_x[i] = (unsigned char)nx;
            en_y[i] = (unsigned char)ny;
        } else {
            /* carta pousou no caminho: volta e redecide */
            en_dir[i] = dir_opp[en_dir[i]];
            nx = en_x[i] + dir_dx[en_dir[i]];
            ny = en_y[i] + dir_dy[en_dir[i]];
            if (box_free(nx, ny, 1)) {
                en_x[i] = (unsigned char)nx;
                en_y[i] = (unsigned char)ny;
            }
        }
    }
    /* contato com o heroi */
    if (game_state == ST_PLAY && invuln == 0) {
        int dx = (hero_x + 4) - (en_x[i] + 4);
        int dy = (hero_y + 4) - (en_y[i] + 4);
        if (dx < 0) dx = -dx;
        if (dy < 0) dy = -dy;
        if (dx < 6 && dy < 6)
            start_death("UM INIMIGO PEGOU VOCE");
    }
}

static int finished;

static void step_game(int input)
{
    int i;
    game_frame++;
    game_frame_fwd = game_frame;
    if (game_state == ST_INTRO || game_state == ST_CLEAR ||
        game_state == ST_DEATH) {
        step_particles();
        if (--state_timer <= 0) {
            if (game_state == ST_INTRO) {
                game_state = ST_PLAY;
                need_redraw = 1;
            } else if (game_state == ST_CLEAR) {
                round_no++;
                setup_round();
            } else {
                if (lives <= 0) {
                    game_state = ST_OVER;
                    finished = 1;
                } else {
                    respawn_hero();
                }
            }
        }
        fire_prev = (input & MOVE_FIRE) != 0;
        return;
    }
    if (invuln > 0)
        invuln--;
    if ((game_frame % 30) == 0 && time_left > 0) {
        time_left--;
        hud_dirty = 1;
        if (time_left <= 0) {
            start_death("O TEMPO ACABOU");
            fire_prev = (input & MOVE_FIRE) != 0;
            return;
        }
    }
    if (star_on && --star_timer <= 0)
        star_on = 0;
    step_hero(input);
    step_throw();
    for (i = 0; i < MAXEN && game_state == ST_PLAY; i++)
        step_enemy(i);
    step_particles();
    fire_prev = (input & MOVE_FIRE) != 0;
}

static void play_game(void)
{
    unsigned int last_ticks = ticks;
    score = 0;
    lives = 3;
    round_no = 1;
    matches_count = 0;
    throws_count = 0;
    deaths_count = 0;
    stuns_count = 0;
    next_extra = 10000;
    fire_prev = 1;          /* o fogo que comecou nao arremessa */
    finished = 0;
    music_on = 1;
    setup_round();
    draw_entities();
    draw_hud();
    draw_status();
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
        erase_particles();
        erase_entities();
        for (step = 0; step < dt && !finished; step++)
            step_game(input);
        if (need_redraw) {
            need_redraw = 0;
            draw_scene();
            if (game_state == ST_INTRO ||
                game_state == ST_CLEAR ||
                game_state == ST_DEATH)
                draw_banner(banner1, banner2);
        }
        draw_entities();
        draw_particles();
        if (hud_dirty)
            draw_hud();
        if (status_dirty)
            draw_status();
        music_tick();
        sfx_tick(dt);
        frame_wait();
    }
    music_on = 0;
    sound_off();
}

/* ---------------- titulo e fim de jogo ---------------- */
static void draw_difficulty(void)
{
    static const char *names[3] = { "FACIL", "NORMAL", "DIFICIL" };
    rect_fast(78, 134, 36, 7, COL_BLUE);
    draw_text(78, 134, names[difficulty],
              difficulty == 2 ? COL_RED : COL_YELLOW, 1);
}

static void draw_title(void)
{
    int i;
    rect_fast(0, 0, 128, 192, COL_BLUE);
    rect_fast(0, 0, 128, 8, COL_RED);
    rect_fast(0, 0, 128, 2, COL_YELLOW);
    rect_fast(0, 184, 128, 8, COL_RED);
    rect_fast(0, 184, 128, 2, COL_YELLOW);
    rect_fast(0, 8, 8, 176, COL_RED);
    rect_fast(120, 8, 8, 176, COL_RED);
    draw_text_c(24, "NEURAS", COL_RED, 3);
    draw_text_c(22, "NEURAS", COL_YELLOW, 3);
    draw_text_c(46, "LABIRINTO DA MEMORIA", COL_GREEN, 1);
    for (i = 0; i < 8; i++)
        draw_card_tile(4 + i, 8, i);
    draw_sprite(24, 88, spr_hero[0]);
    for (i = 0; i < 6; i++)
        draw_sprite(40 + i * 12, 88, spr_enemy[i][0]);
    draw_text_c(104, "PEGUE A CARTA E ARREMESSE", COL_YELLOW, 1);
    draw_text_c(112, "NA CARTA DA MESMA LETRA", COL_YELLOW, 1);
    draw_text_c(122, "FUJA DOS INIMIGOS", COL_GREEN, 1);
    draw_text(30, 134, "DIFICULDADE", COL_GREEN, 1);
    draw_difficulty();
    draw_text_c(146, "O P MUDA - M COMECA", COL_GREEN, 1);
    draw_text_c(156, "OU FOGO DO JOYSTICK", COL_GREEN, 1);
    draw_text(34, 168, "RECORDE", COL_GREEN, 1);
    draw_num(66, 168, hi_score, 5, COL_YELLOW);
}

static void title_screen(void)
{
    int prev = 0xFF;
    music_on = 0;
    sound_off();
    draw_title();
    for (;;) {
        int input = read_input();
        rng_state += 97U;       /* semente pelo tempo de espera */
        if ((input & MOVE_LEFT) && !(prev & MOVE_LEFT)) {
            if (difficulty > 0)
                difficulty--;
            draw_difficulty();
        }
        if ((input & MOVE_RIGHT) && !(prev & MOVE_RIGHT)) {
            if (difficulty < 2)
                difficulty++;
            draw_difficulty();
        }
        if (input_fire_key && !(prev & MOVE_FIRE)) {
            control_joystick_mode = 0;
            return;
        }
        if (input_fire_joy && !(prev & MOVE_FIRE)) {
            control_joystick_mode = 1;
            return;
        }
        prev = input;
        game_frame++;
        game_frame_fwd = game_frame;
        frame_wait();
    }
}

static void game_over_screen(void)
{
    int prev = 0xFF;
    static const char *lbl[5] =
        { "PONTOS", "RODADA", "PARES", "ATORDOADOS", "RECORDE" };
    unsigned int val[5];
    int i;
    val[0] = score;
    val[1] = (unsigned int)round_no;
    val[2] = (unsigned int)matches_count;
    val[3] = (unsigned int)stuns_count;
    val[4] = hi_score;
    rect_fast(0, 0, 128, 192, COL_BLUE);
    draw_text_c(40, "FIM DE JOGO", COL_RED, 2);
    draw_text_c(38, "FIM DE JOGO", COL_YELLOW, 2);
    for (i = 0; i < 5; i++) {
        draw_text(26, 72 + i * 12, lbl[i], COL_GREEN, 1);
        draw_num(74, 72 + i * 12, val[i], i == 1 ? 2 : 5,
                 COL_YELLOW);
    }
    if (score >= hi_score && score > 0)
        draw_text_c(140, "NOVO RECORDE!", COL_RED, 1);
    draw_text_c(156, "FOGO VOLTA", COL_GREEN, 1);
    for (;;) {
        int input = read_input();
        if ((input & MOVE_FIRE) && !(prev & MOVE_FIRE))
            return;
        prev = input;
        game_frame++;
        game_frame_fwd = game_frame;
        frame_wait();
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
    hi_score = 0;
    difficulty = 1;
    rng_state = 0xACE1U;
    game_frame = 0;
    game_frame_fwd = 0;
    control_joystick_mode = 0;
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
