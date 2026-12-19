/*
 * TUMBLE BUGS MC-1000 - conversao homebrew para o CCE MC-1000
 * ----------------------------------------------------------
 * Recriacao ORIGINAL, escrita do zero em C (z88dk, alvo +mc1000),
 * inspirada apenas na ideia geral do classico de labirinto
 * (Tumble Bugs, cartucho norte-americano provavel do PC-6001,
 * NEC EUA / Datasoft, a confirmar; listado no manual do Crowley
 * Manor): um inseto come sementes num labirinto deixando um
 * rastro, e besouros cacadores que encontram o rastro passam a
 * segui-lo comendo-o pelo caminho. Nenhuma ROM, codigo, arte,
 * mapa ou som do original foi copiado; labirinto (gerado por
 * algoritmo proprio a cada fase), desenhos, regras e sons sao
 * originais, feitos para o hardware do MC-1000.
 * Sequencia 14 do conjunto "Jogos PC 6001 - MC 1000".
 * Preparado pelo Dr. Marcelo Coelho Silva, advogado OAB-ES 28266.
 *
 * Motor reaproveitado dos portes anteriores (Freeway/H.E.R.O./
 * Pitfall! MC-1000, provados no MAME4droid do Marcelo):
 *  - Modo de jogo do MC-1000: fita principal -subtype=gaming
 *    (TLOAD, origem 0x0100, entrada 0x0200), pagina de variaveis
 *    0x0100-0x01FF reinicializada na partida, placar espelhado em
 *    MC_SCOREA/MC_SCOREB e IRQ da ROM NAO encadeada.
 *  - MC6847 em CG6: 128x192, 4 cores, VRAM em 0x8000, porta
 *    0x80 = 0x98 (CSS=0: verde/amarelo/azul/vermelho). CSS=0 e o
 *    certo aqui: azul e o chao do labirinto, verde sao as
 *    paredes de mato, amarelo sao as sementes e o inseto,
 *    vermelho sao os besouros, o rastro e a fruta. O CSS=1
 *    (buff/ciano/magenta/laranja) tiraria o verde das paredes e
 *    o azul do chao, o contraste que separa caminho de parede.
 *    RG6/HGR (256x192, 2 cores) daria um labirinto mais fino,
 *    mas perderia a cor que distingue semente, rastro, inseto e
 *    cacador de relance; CG6 e claramente melhor aqui.
 *  - Desenho incremental: labirinto desenhado uma vez por fase;
 *    a cada quadro so as casas sob as entidades sao redesenhadas
 *    (parede/caminho/semente/rastro) e as entidades redesenhadas
 *    na posicao nova - nada de apagar a tela toda.
 *  - AY-3-8910 direto, reg7 reescrito a cada varredura da matriz.
 *  - Joystick 1 em paralelo a linha Y1 (sobe=I, desce=Q,
 *    esquerda=Y, direita=1, fogo=9). Quem comeca escolhe o modo:
 *    fogo = joystick (Q desce); M/espaco = teclado (Q sobe,
 *    A desce, O/P lados, M/espaco fogo). Sem isso Q geraria
 *    sobe+desce e cancelaria.
 *  - IRQ propria de 368 Hz so contando ticks; movimento
 *    compensado por dt (passos por quadro).
 *
 * Regras (originais): coma todas as sementes do labirinto para
 * passar de fase (5 fases = vitoria). Cada casa por onde voce
 * passa guarda seu rastro por alguns segundos; besouro que pisa
 * no rastro segue o cheiro mais forte, comendo o rastro, e volta
 * a vagar quando ele acaba - voltar pelo proprio rastro cria
 * pistas falsas. Semente grande nos cantos deixa os besouros
 * verdes e lentos por 6 s: encostar neles assim vale 200.
 * Fogo EMPURRA o besouro a frente por 2 casas e o atordoa
 * (50 pontos, recarga de 1 s). Encostar num besouro normal
 * custa uma vida (3 vidas). Fruta no centro na metade da fase
 * vale 300. Semente 10, semente grande 50, fase limpa 250 x fase.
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

#define HUD_H       22
#define MW          15          /* casas do labirinto */
#define MH          19
#define OX          4           /* origem em pixels: 4+15*8=124 */
#define OY          24          /* 24+19*8=176 */
#define NBEETLE     5
#define LAST_PHASE  5

/* casas do labirinto (maze) */
#define T_PATH  0
#define T_WALL  1
#define T_DOT   2
#define T_POWER 3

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
static const unsigned char spr_player[] = { 0x30,0x10,0x0C,0x04,0x0F,0x05,0xF0,0x50,0x3F,0x1F,0xFC,0xF4,0xFF,0x7D,0xFF,0x7D,0xFF,0x75,0xFF,0x5D,0x3F,0x1F,0xFC,0xF4,0xCF,0x47,0xF3,0xD1,0xC3,0x41,0xC3,0x41 }; /* 8x8 wb=2 */
static const unsigned char spr_beetle[] = { 0x30,0x30,0x0C,0x0C,0x0F,0x0F,0xF0,0xF0,0x3F,0x35,0xFC,0x5C,0xFF,0xFD,0xFF,0x7F,0xFF,0xF5,0xFF,0x5F,0x3F,0x3F,0xFC,0xFC,0xCF,0xCF,0xF3,0xF3,0xC3,0xC3,0xC3,0xC3 }; /* 8x8 wb=2 */
static const unsigned char spr_scared[] = { 0x30,0x00,0x0C,0x00,0x0F,0x00,0xF0,0x00,0x3F,0x05,0xFC,0x50,0xFF,0x01,0xFF,0x40,0xFF,0x05,0xFF,0x50,0x3F,0x00,0xFC,0x00,0xCF,0x00,0xF3,0x00,0xC3,0x00,0xC3,0x00 }; /* 8x8 wb=2 */
static const unsigned char spr_fruit[] = { 0x00,0x00,0xC0,0x00,0x03,0x00,0x00,0x00,0x0F,0x0F,0x3C,0x3C,0x3F,0x3F,0xFC,0xFC,0xFF,0xF7,0xFF,0xDF,0xFF,0xFF,0xFF,0xFF,0x3F,0x3F,0xFC,0xFC,0x0F,0x0F,0xF0,0xF0 }; /* 8x8 wb=2 */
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
 * Canal A: efeitos. Ruido no canal C: empurrao/morte.
 * Mixer 0x5C: IOA saida (bit6=1), IOB entrada (bit7=0), tom A
 * ligado, tons B/C desligados, ruido so no C. A varredura da
 * matriz reescreve este mesmo valor no reg7. */

static int sfx_frames;
static int sfx_kind;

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

/* efeitos originais: 1 semente 2 empurrao 3 besouro comido
 * 4 morte 5 fase limpa 6 fase nova 7 vitoria 8 fruta */
static void sfx_start(int kind)
{
    sfx_kind = kind;
    sfx_frames = (kind == 1) ? 18 : (kind == 2) ? 14 :
                 (kind == 3) ? 20 : (kind == 4) ? 24 :
                 (kind == 5) ? 44 : (kind == 6) ? 36 :
                 (kind == 8) ? 6 : 64;
}

static void sfx_tick(int dt)
{
    if (sfx_frames <= 0)
        return;
    sfx_frames -= dt;
    if (sfx_frames <= 0) {
        ay_tone(0, 0, 0);
        ay_noise(16, 0);
    } else if (sfx_kind == 1) {                 /* sugar: sobe */
        ay_tone(0, 420 - sfx_frames * 18, 11);
        ay_noise(24, 5);
    } else if (sfx_kind == 2) {                 /* arremesso */
        ay_tone(0, 140 + sfx_frames * 22, 10);
        ay_noise(18, 6);
    } else if (sfx_kind == 3) {                 /* impacto */
        ay_noise(6, 13);
        ay_tone(0, 500, 8);
    } else if (sfx_kind == 4) {                 /* dano */
        ay_tone(0, 160 + (24 - sfx_frames) * 16, 12);
    } else if (sfx_kind == 5) {                 /* predio cai */
        ay_noise(10, 12);
        ay_tone(0, 320 - ((44 - sfx_frames) / 6) * 34, 11);
    } else if (sfx_kind == 6) {                 /* fase nova */
        ay_tone(0, 255 - ((36 - sfx_frames) / 9) * 42, 11);
    } else if (sfx_kind == 8) {                 /* tiro */
        ay_tone(0, 90, 9);
    } else {                                    /* vitoria */
        ay_tone(0, 255 - ((64 - sfx_frames) / 10) * 30, 11);
    }
}


/* ---------------- estado exposto (smoke test le pelo .map) ------- */
int player_x, player_y;         /* pixels (canto do sprite 8x8) */
int player_dir;                 /* 0 dir 1 esq 2 baixo 3 cima */
unsigned int score;
int lives;
int phase;                      /* 1..5 */
int dots_left;
int beetle_count;
int eaten_count;                /* sementes comidas */
int push_count;
int death_count;
int beetles_eaten;
int powered_t;                  /* quadros de poder restantes */
int game_state;                 /* 0 titulo 1 jogando 2 fim 3 vitoria */
int beetle_x[NBEETLE], beetle_y[NBEETLE];
unsigned char maze[MW * MH];

static unsigned int hi_score;
static int want_dir;
static int player_acc;
static int beetle_dir[NBEETLE], beetle_acc[NBEETLE];
static int beetle_stun[NBEETLE];
static unsigned char scent[MW * MH];
static int push_cooldown;
static int fruit_on, fruit_done;
static int banner_t;
static int frame_no;
static int rng_state;
static int hud_score, hud_lives, hud_phase, hud_dots;

static const signed char dir_dx[4] = { 1, -1, 0, 0 };
static const signed char dir_dy[4] = { 0, 0, 1, -1 };
static const int spawn_tx[NBEETLE] = { 1, 13, 1, 13, 7 };
static const int spawn_ty[NBEETLE] = { 1, 1, 17, 17, 1 };

static int rnd(int n)
{
    rng_state = rng_state * 75 + 74;
    if (rng_state < 0)
        rng_state = -rng_state;
    return (rng_state >> 4) % n;
}

static int rnd4(void)           /* direcao sem divisao (rapido) */
{
    rng_state = rng_state * 75 + 74;
    if (rng_state < 0)
        rng_state = -rng_state;
    return (rng_state >> 4) & 3;
}

static int iabs(int v)
{
    return v < 0 ? -v : v;
}

static int tile_at(int tx, int ty)
{
    if (tx < 0 || tx >= MW || ty < 0 || ty >= MH)
        return T_WALL;
    return maze[ty * MW + tx];
}

static int walkable(int tx, int ty)
{
    return tile_at(tx, ty) != T_WALL;
}

static void mirror_score(void)
{
    *(volatile unsigned char *)0x0123 =
        (unsigned char)(score / 10 > 255 ? 255 : score / 10);
    *(volatile unsigned char *)0x0124 =
        (unsigned char)(hi_score / 10 > 255 ? 255 : hi_score / 10);
}

/* ---------------- labirinto (geracao original) ------------------- */
/* Salas nas casas impares (7x9), ligadas por corredores: busca em
 * profundidade iterativa com pilha propria; depois alguns aneis
 * sao abertos para nao haver so becos. Semente fixa por fase. */

static void gen_maze(void)
{
    static unsigned char visited[7 * 9];
    static unsigned char stack_x[7 * 9], stack_y[7 * 9];
    int i, sp, cx, cy, nx, ny, d, tries;
    rng_state = 1234 + phase * 3000;
    for (i = 0; i < MW * MH; i++) {
        maze[i] = T_WALL;
        scent[i] = 0;
    }
    for (i = 0; i < 7 * 9; i++)
        visited[i] = 0;
    cx = 0; cy = 0; sp = 0;
    visited[0] = 1;
    maze[1 * MW + 1] = T_PATH;
    for (;;) {
        int found = 0;
        for (tries = 0; tries < 8 && !found; tries++) {
            d = rnd4();
            nx = cx + dir_dx[d];
            ny = cy + dir_dy[d];
            if (nx < 0 || nx >= 7 || ny < 0 || ny >= 9)
                continue;
            if (visited[ny * 7 + nx])
                continue;
            found = 1;
        }
        if (!found) {
            /* procura qualquer vizinho livre antes de voltar */
            for (d = 0; d < 4 && !found; d++) {
                nx = cx + dir_dx[d];
                ny = cy + dir_dy[d];
                if (nx < 0 || nx >= 7 || ny < 0 || ny >= 9)
                    continue;
                if (!visited[ny * 7 + nx])
                    found = 1;
            }
        }
        if (found) {
            stack_x[sp] = (unsigned char)cx;
            stack_y[sp] = (unsigned char)cy;
            sp++;
            maze[(1 + cy * 2 + dir_dy[d]) * MW +
                 (1 + cx * 2 + dir_dx[d])] = T_PATH;
            cx = nx; cy = ny;
            visited[cy * 7 + cx] = 1;
            maze[(1 + cy * 2) * MW + (1 + cx * 2)] = T_PATH;
        } else if (sp > 0) {
            sp--;
            cx = stack_x[sp];
            cy = stack_y[sp];
        } else {
            break;
        }
    }
    /* aneis: abre algumas paredes internas entre dois caminhos */
    for (i = 0; i < 10; i++) {
        int tx = 1 + rnd(MW - 2);
        int ty = 1 + rnd(MH - 2);
        if (maze[ty * MW + tx] == T_WALL &&
            walkable(tx - 1, ty) && walkable(tx + 1, ty))
            maze[ty * MW + tx] = T_PATH;
        tx = 1 + rnd(MW - 2);
        ty = 1 + rnd(MH - 2);
        if (maze[ty * MW + tx] == T_WALL &&
            walkable(tx, ty - 1) && walkable(tx, ty + 1))
            maze[ty * MW + tx] = T_PATH;
    }
    /* centro sempre cruzamento: partida com as 4 saidas abertas */
    maze[9 * MW + 6] = T_PATH;
    maze[9 * MW + 8] = T_PATH;
    maze[8 * MW + 7] = T_PATH;
    maze[10 * MW + 7] = T_PATH;
    /* sementes em todo caminho; grandes nos quatro cantos */
    dots_left = 0;
    for (i = 0; i < MW * MH; i++)
        if (maze[i] == T_PATH) {
            maze[i] = T_DOT;
            dots_left++;
        }
    maze[1 * MW + 1] = T_POWER;
    maze[1 * MW + 13] = T_POWER;
    maze[17 * MW + 1] = T_POWER;
    maze[17 * MW + 13] = T_POWER;
    /* partida do inseto e centro (fruta) sem semente */
    if (maze[9 * MW + 7] == T_DOT) {
        maze[9 * MW + 7] = T_PATH;
        dots_left--;
    }
}

/* ---------------- desenho incremental --------------------------- */

static void draw_tile(int tx, int ty)
{
    int x = OX + tx * 8;
    int y = OY + ty * 8;
    int idx = ty * MW + tx;
    int t = maze[idx];
    if (t == T_WALL) {
        rect_fast(x, y, 8, 8, COL_GREEN);
        if (ty > 0 && maze[idx - MW] != T_WALL)
            rect_fast(x, y, 8, 2, COL_YELLOW);
        if (ty < MH - 1 && maze[idx + MW] != T_WALL)
            rect_fast(x, y + 6, 8, 2, COL_BLUE);
        return;
    }
    rect_fast(x, y, 8, 8, COL_BLUE);
    if (scent[idx] > 40)
        rect_fast(x + 3, y + 3, 2, 2, COL_RED);   /* rastro */
    if (t == T_DOT)
        rect_fast(x + 3, y + 3, 2, 2, COL_YELLOW);
    else if (t == T_POWER) {
        rect_fast(x + 2, y + 2, 4, 4, COL_YELLOW);
        rect_fast(x + 3, y + 3, 2, 2, COL_RED);
    }
    if (fruit_on && tx == 7 && ty == 9)
        blit_sprite(x, y, 2, 8, spr_fruit, 0);
}

static void draw_hud(int force)
{
    if (force) {
        rect_fast(0, 0, 128, HUD_H, COL_BLUE);
        draw_text(2, 2, "PONTOS", COL_GREEN, 1);
        draw_text(2, 10, "VIDAS", COL_GREEN, 1);
        draw_text(76, 2, "FASE", COL_GREEN, 1);
        draw_text(76, 10, "SEMENTES", COL_GREEN, 1);
        rect_fast(0, HUD_H - 2, 128, 2, COL_GREEN);
        hud_score = hud_lives = hud_phase = hud_dots = -1;
    }
    if ((int)score != hud_score) {
        hud_score = (int)score;
        rect_fast(28, 2, 24, 5, COL_BLUE);
        draw_num(28, 2, score, 5, COL_YELLOW);
        mirror_score();
    }
    if (lives != hud_lives) {
        int i;
        hud_lives = lives;
        rect_fast(26, 9, 30, 7, COL_BLUE);
        for (i = 0; i < lives && i < 5; i++)
            blit_sprite(26 + i * 9, 9, 2, 8, spr_player, 0);
    }
    if (phase != hud_phase) {
        hud_phase = phase;
        rect_fast(94, 2, 8, 5, COL_BLUE);
        draw_num(94, 2, (unsigned int)phase, 1, COL_YELLOW);
    }
    if (dots_left != hud_dots) {
        hud_dots = dots_left;
        rect_fast(110, 10, 16, 5, COL_BLUE);
        draw_num(110, 10, (unsigned int)dots_left, 3, COL_YELLOW);
    }
}

static void draw_scene(void)
{
    int tx, ty;
    rect_fast(0, HUD_H, 128, 192 - HUD_H, COL_BLUE);
    for (ty = 0; ty < MH; ty++)
        for (tx = 0; tx < MW; tx++)
            draw_tile(tx, ty);
    rect_fast(0, 178, 128, 14, COL_BLUE);
    draw_text_c(180, "FOGO EMPURRA O BESOURO", COL_YELLOW, 1);
    draw_text_c(186, "DR MARCELO COELHO SILVA", COL_GREEN, 1);
    draw_hud(1);
    draw_hud(0);
}

/* apaga uma entidade redesenhando as casas sob ela (incremental) */
static void erase_entity(int px, int py)
{
    int tx0 = (px - OX) >> 3;
    int ty0 = (py - OY) >> 3;
    int tx1 = (px - OX + 7) >> 3;
    int ty1 = (py - OY + 7) >> 3;
    int tx, ty;
    for (ty = ty0; ty <= ty1; ty++)
        for (tx = tx0; tx <= tx1; tx++)
            if (tx >= 0 && tx < MW && ty >= 0 && ty < MH)
                draw_tile(tx, ty);
}

static void erase_entities(void)
{
    int i;
    for (i = beetle_count - 1; i >= 0; i--)
        erase_entity(beetle_x[i], beetle_y[i]);
    erase_entity(player_x, player_y);
}

static void draw_entities(void)
{
    int i;
    for (i = 0; i < beetle_count; i++) {
        const unsigned char *spr = spr_beetle;
        if (beetle_stun[i] > 0)
            spr = ((frame_no >> 2) & 1) ? spr_scared : spr_beetle;
        else if (powered_t > 0)
            spr = spr_scared;
        blit_sprite(beetle_x[i], beetle_y[i], 2, 8, spr,
                    beetle_dir[i] == 1);
    }
    if (powered_t > 0 && ((frame_no >> 2) & 1))
        blit_sprite(player_x, player_y, 2, 8, spr_scared, 0);
    else
        blit_sprite(player_x, player_y, 2, 8, spr_player,
                    player_dir == 1);
    if (banner_t > 0) {
        rect_fast(34, 84, 60, 16, COL_GREEN);
        rect_fast(36, 86, 56, 12, COL_BLUE);
        draw_text(46, 90, "FASE", COL_YELLOW, 1);
        draw_num(66, 90, (unsigned int)phase, 1, COL_RED);
    }
}

/* ---------------- regras ---------------------------------------- */

static void reset_positions(void)
{
    int i;
    player_x = OX + 7 * 8;
    player_y = OY + 9 * 8;
    player_dir = 0;
    want_dir = 0;
    player_acc = 0;
    powered_t = 0;
    push_cooldown = 0;
    for (i = 0; i < NBEETLE; i++) {
        beetle_x[i] = OX + spawn_tx[i] * 8;
        beetle_y[i] = OY + spawn_ty[i] * 8;
        beetle_dir[i] = (i & 1) ? 1 : 0;
        beetle_acc[i] = 0;
        beetle_stun[i] = 30 + i * 20;   /* saida escalonada */
    }
}

static void setup_phase(void)
{
    beetle_count = 1 + phase;
    if (beetle_count > NBEETLE)
        beetle_count = NBEETLE;
    gen_maze();
    fruit_on = 0;
    fruit_done = 0;
    reset_positions();
    draw_scene();
}

static int aligned(int px, int py, int *tx, int *ty)
{
    if (((px - OX) & 7) != 0 || ((py - OY) & 7) != 0)
        return 0;
    *tx = (px - OX) >> 3;
    *ty = (py - OY) >> 3;
    return 1;
}

static void eat_at_player(void)
{
    int tx, ty, t;
    if (!aligned(player_x, player_y, &tx, &ty))
        return;
    scent[ty * MW + tx] = 220;          /* deixa o rastro */
    t = maze[ty * MW + tx];
    if (t == T_DOT) {
        maze[ty * MW + tx] = T_PATH;
        dots_left--;
        eaten_count++;
        score += 10;
        if ((eaten_count & 7) == 0)
            sfx_start(1);
    } else if (t == T_POWER) {
        maze[ty * MW + tx] = T_PATH;
        dots_left--;
        eaten_count++;
        score += 50;
        powered_t = 180;                /* 6 s a 30 fps */
        sfx_start(3);
    }
    if (fruit_on && tx == 7 && ty == 9) {
        fruit_on = 0;
        score += 300;
        sfx_start(8);
    }
    if (!fruit_on && !fruit_done && dots_left <= 60) {
        fruit_on = 1;
        fruit_done = 1;
    }
}

static void move_player(void)
{
    int tx, ty;
    player_acc += 16;                   /* 1,6 px por passo */
    while (player_acc >= 10) {
        player_acc -= 10;
        if (aligned(player_x, player_y, &tx, &ty)) {
            eat_at_player();
            if (walkable(tx + dir_dx[want_dir],
                         ty + dir_dy[want_dir]))
                player_dir = want_dir;
            if (!walkable(tx + dir_dx[player_dir],
                          ty + dir_dy[player_dir]))
                return;                 /* encostado na parede */
        }
        player_x += dir_dx[player_dir];
        player_y += dir_dy[player_dir];
        eat_at_player();
    }
}

static int beetle_choose(int i, int tx, int ty)
{
    int d, best = -1, best_scent = 0, options = 0;
    int reverse = beetle_dir[i] ^ 1;
    /* cheiro mais forte primeiro (segue o rastro comendo-o) */
    for (d = 0; d < 4; d++) {
        int nx, ny, s;
        if (d == reverse)
            continue;
        nx = tx + dir_dx[d];
        ny = ty + dir_dy[d];
        if (!walkable(nx, ny))
            continue;
        options++;
        s = scent[ny * MW + nx];
        if (s > best_scent) {
            best_scent = s;
            best = d;
        }
    }
    if (best >= 0 && powered_t <= 0)
        return best;
    if (options == 0)
        return reverse;                 /* beco: volta */
    /* sem rastro (ou fugindo): vaga, com vies para o inseto */
    {
        int pick = rnd(options);
        for (d = 0; d < 4; d++) {
            int nx, ny;
            if (d == reverse)
                continue;
            nx = tx + dir_dx[d];
            ny = ty + dir_dy[d];
            if (!walkable(nx, ny))
                continue;
            if (powered_t > 0) {
                /* foge: prefere a casa mais longe do inseto */
                int dist = iabs(nx * 8 + OX - player_x) +
                           iabs(ny * 8 + OY - player_y);
                if (dist > best_scent) {
                    best_scent = dist;
                    best = d;
                }
            } else if (pick-- == 0) {
                return d;
            }
        }
    }
    return best >= 0 ? best : beetle_dir[i];
}

static void move_beetle(int i)
{
    int tx, ty, speed;
    if (beetle_stun[i] > 0) {
        beetle_stun[i]--;
        return;
    }
    speed = 6 + phase;                  /* 0,7..1,1 px/passo */
    if (powered_t > 0)
        speed = 5;
    beetle_acc[i] += speed;
    while (beetle_acc[i] >= 10) {
        beetle_acc[i] -= 10;
        if (aligned(beetle_x[i], beetle_y[i], &tx, &ty)) {
            scent[ty * MW + tx] = 0;    /* come o rastro */
            beetle_dir[i] = beetle_choose(i, tx, ty);
            if (!walkable(tx + dir_dx[beetle_dir[i]],
                          ty + dir_dy[beetle_dir[i]]))
                return;
        }
        beetle_x[i] += dir_dx[beetle_dir[i]];
        beetle_y[i] += dir_dy[beetle_dir[i]];
    }
}

static void try_push(void)
{
    int i;
    if (push_cooldown > 0)
        return;
    push_cooldown = 30;
    for (i = 0; i < beetle_count; i++) {
        int dx = beetle_x[i] - player_x;
        int dy = beetle_y[i] - player_y;
        int ahead = 0, side = 0, tx, ty, step;
        if (player_dir == 0) { ahead = dx; side = iabs(dy); }
        if (player_dir == 1) { ahead = -dx; side = iabs(dy); }
        if (player_dir == 2) { ahead = dy; side = iabs(dx); }
        if (player_dir == 3) { ahead = -dy; side = iabs(dx); }
        if (ahead < 4 || ahead > 14 || side > 5)
            continue;
        /* empurra 2 casas se o caminho estiver livre */
        tx = (beetle_x[i] - OX + 4) >> 3;
        ty = (beetle_y[i] - OY + 4) >> 3;
        for (step = 1; step <= 2; step++)
            if (!walkable(tx + dir_dx[player_dir] * step,
                          ty + dir_dy[player_dir] * step))
                break;
        step--;
        if (step <= 0) {
            beetle_stun[i] = 45;        /* prensado na parede */
        } else {
            beetle_x[i] = OX + (tx + dir_dx[player_dir] * step) * 8;
            beetle_y[i] = OY + (ty + dir_dy[player_dir] * step) * 8;
            beetle_stun[i] = 60;
        }
        push_count++;
        score += 50;
        sfx_start(2);
        return;
    }
}

/* devolve 1 se o inseto morreu neste passo */
static int check_collisions(void)
{
    int i;
    for (i = 0; i < beetle_count; i++) {
        if (iabs(beetle_x[i] - player_x) > 5 ||
            iabs(beetle_y[i] - player_y) > 5)
            continue;
        if (powered_t > 0) {
            beetles_eaten++;
            score += 200;
            beetle_x[i] = OX + spawn_tx[i] * 8;
            beetle_y[i] = OY + spawn_ty[i] * 8;
            beetle_stun[i] = 90;
            sfx_start(3);
        } else if (beetle_stun[i] <= 0) {
            return 1;
        }
    }
    return 0;
}

static void decay_scent(void)
{
    int i;
    if ((frame_no & 7) != 0)
        return;
    for (i = 0; i < MW * MH; i++)
        if (scent[i] > 8)
            scent[i] -= 8;
        else
            scent[i] = 0;
}

/* joga uma partida; devolve 1 = venceu as 5 fases, 0 = sem vidas */
static int play_game(void)
{
    int prev_input = 0xFFFF;
    unsigned int last_ticks = ticks;

    score = 0;
    lives = 3;
    phase = 1;
    eaten_count = push_count = death_count = beetles_eaten = 0;
    banner_t = 0;
    game_state = 1;
    setup_phase();

    while (lives > 0) {
        int input, dt, step, died = 0;
        unsigned int now = ticks;
        dt = (int)((now - last_ticks) / 12U);
        last_ticks = now;
        if (dt < 1) dt = 1;
        if (dt > 3) dt = 3;
        frame_no++;
        input = read_input();
        erase_entities();
        for (step = 0; step < dt && !died; step++) {
            int i;
            int fire_edge = step == 0 &&
                ((input & MOVE_FIRE) && !(prev_input & MOVE_FIRE));
            if (input & MOVE_RIGHT) want_dir = 0;
            if (input & MOVE_LEFT) want_dir = 1;
            if (input & MOVE_DOWN) want_dir = 2;
            if (input & MOVE_UP) want_dir = 3;
            if (fire_edge)
                try_push();
            move_player();
            for (i = 0; i < beetle_count; i++)
                move_beetle(i);
            if (powered_t > 0)
                powered_t--;
            if (push_cooldown > 0)
                push_cooldown--;
            decay_scent();
            if (banner_t > 0) {
                banner_t--;
                if (banner_t == 0) {
                    int btx, bty;
                    for (bty = 7; bty <= 9; bty++)
                        for (btx = 3; btx <= 11; btx++)
                            draw_tile(btx, bty);
                }
            }
            if (dots_left <= 0) {
                score += (unsigned int)(250 * phase);
                sfx_start(5);
                if (phase >= LAST_PHASE) {
                    draw_entities();
                    draw_hud(0);
                    sfx_start(7);
                    for (i = 0; i < 64; i++) {
                        sfx_tick(1);
                        frame_wait();
                        frame_no++;
                    }
                    sound_off();
                    game_state = 3;
                    return 1;
                }
                phase++;
                setup_phase();
                banner_t = 55;
                sfx_start(6);
                break;
            }
            died = check_collisions();
        }
        prev_input = input;
        draw_entities();
        draw_hud(0);
        sfx_tick(dt);
        frame_wait();
        if (died) {
            int i;
            lives--;
            death_count++;
            sfx_start(4);
            for (i = 0; i < 36; i++) {
                sfx_tick(1);
                frame_wait();
                frame_no++;
            }
            sound_off();
            if (lives > 0) {
                int tx, ty;
                for (i = 0; i < MW * MH; i++)
                    scent[i] = 0;
                reset_positions();
                draw_scene();
                for (ty = 0; ty < MH; ty++)
                    for (tx = 0; tx < MW; tx++)
                        (void)tx;
                banner_t = 0;
            }
        }
    }
    game_state = 2;
    return 0;
}

/* ---------------- titulo e fim de jogo -------------------------- */

static void draw_title(void)
{
    phase = 1;
    score = 0;
    lives = 3;
    banner_t = 0;
    setup_phase();
    rect_fast(10, 30, 108, 40, COL_BLUE);
    rect_fast(10, 30, 108, 2, COL_GREEN);
    rect_fast(10, 68, 108, 2, COL_GREEN);
    draw_text_c(38, "TUMBLE", COL_RED, 3);
    draw_text_c(36, "TUMBLE", COL_YELLOW, 3);
    draw_text_c(56, "BUGS", COL_RED, 3);
    draw_text_c(54, "BUGS", COL_YELLOW, 3);
    if (hi_score > 0) {
        rect_fast(30, 72, 68, 9, COL_BLUE);
        draw_text(36, 74, "RECORDE", COL_GREEN, 1);
        draw_num(64, 74, hi_score, 5, COL_YELLOW);
    }
    draw_entities();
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
            rect_fast(8, 84, 112, 7, COL_BLUE);
            if ((frame_no >> 4) & 1)
                draw_text_c(85, "M TECLADO - FOGO JOYSTICK",
                            COL_YELLOW, 1);
        }
    }
}

static void game_over_screen(int won)
{
    int input, prev = 0xFFFF;
    rect_fast(14, 52, 100, 84, COL_GREEN);
    rect_fast(16, 54, 96, 80, COL_BLUE);
    if (won) {
        draw_text_c(64, "VITORIA!", COL_RED, 2);
        draw_text_c(62, "VITORIA!", COL_YELLOW, 2);
    } else {
        draw_text_c(64, "FIM DE JOGO", COL_RED, 2);
        draw_text_c(62, "FIM DE JOGO", COL_YELLOW, 2);
    }
    draw_text(30, 86, "PONTOS", COL_GREEN, 1);
    draw_num(58, 86, score, 5, COL_YELLOW);
    draw_text(30, 96, "FASE", COL_GREEN, 1);
    draw_num(58, 96, (unsigned int)phase, 1, COL_YELLOW);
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
    rng_state = 12345;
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
        if (score > hi_score)
            hi_score = score;
        mirror_score();
        game_over_screen(won);
    }
    return 0;
}
