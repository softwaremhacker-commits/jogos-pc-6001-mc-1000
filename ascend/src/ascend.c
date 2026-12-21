/*
 * ASCEND MC-1000 - conversao homebrew para o CCE MC-1000
 * ----------------------------------------------------------------
 * EXIGE ROM B + expansao PL48 (48 KB de RAM): nao roda no
 * MC-1000 base de 16 KB nem so com a ROM A. Conjunto
 * "PC 6001 - PL48 + MC 1000", pedido de Marcelo Coelho Silva
 * em 2026-12-18. Nao publicado.
 *
 * Recriacao ORIGINAL, escrita do zero em C (z88dk, alvo +mc1000),
 * das regras publicamente descritas de Ascend (homebrew de
 * Inufuto para o NEC PC-6001, fita de 32K Page 2): plataforma
 * na veia de Donkey Kong - subir pelas escadas ate a porta no
 * topo de cada fase, desviando de fantasmas que patrulham os
 * andares (mortais ao toque, nao usam escadas) e de bolas de
 * fogo vermelhas que descem do topo usando as escadas. Blocos
 * espalhados podem ser empurrados para cima pulando de baixo
 * deles, virando barreira para os fantasmas no andar acima.
 * De vez em quando aparece um "!" que da bonus e
 * invencibilidade temporaria. Ha limite de tempo por fase e
 * chegar rapido ao topo rende mais pontos. Sao dez fases de
 * traçado diferente; depois elas se repetem mais rapidas.
 * Nenhuma ROM foi baixada e nenhum codigo, desenho, traçado
 * ou som do original foi copiado: fases, sprites e sons sao
 * originais, feitos para o hardware do MC-1000.
 * Credito: Preparado por Marcelo Coelho Silva.
 *
 * Motor reaproveitado dos portes provados (Freeway/H.E.R.O./
 * Pitfall!/Canyon Climber MC-1000):
 *  - Modo de jogo do MC-1000: fita principal -subtype=gaming
 *    (TLOAD, origem 0x0100, entrada 0x0200), pagina de
 *    variaveis 0x0100-0x01FF reinicializada na partida, placar
 *    espelhado em MC_SCOREA/MC_SCOREB e IRQ da ROM NAO
 *    encadeada. Codigo/dados/BSS abaixo de 0x8000 (janela da
 *    VRAM), dentro dos 48 KB da PL48.
 *  - MC6847 em CG6: 128x192, 4 cores, VRAM em 0x8000, porta
 *    0x80 = 0x98 (CSS=0: verde/amarelo/azul/vermelho). CG6 e
 *    o certo aqui (e nao o RG6/HGR 256x192 em 2 cores): a
 *    torre pede cor para separar de relance fundo azul,
 *    andares, escadas verdes, blocos amarelos, fantasmas e
 *    fogo vermelho. CSS=1 (buff/ciano/magenta/laranja) daria
 *    fundo magenta e tiraria o verde das escadas e o vermelho
 *    do fogo, as cores que marcam caminho e perigo.
 *  - Desenho incremental: cena uma vez por fase; dentro da
 *    fase so as entidades que mudam sao apagadas (save-under)
 *    e redesenhadas. Bloco empurrado redesenha so o bloco.
 *  - AY-3-8910 direto, reg7 reescrito a cada varredura da
 *    matriz; efeitos no canal A, linha de baixo no canal B,
 *    ruido no canal C.
 *  - Joystick 1 em paralelo a linha Y1 (sobe=I, desce=Q,
 *    esquerda=Y, direita=1, fogo=9). Quem comeca escolhe o
 *    modo: fogo = joystick (Q desce); M/espaco = teclado
 *    (Q sobe/pula, A desce, O/P lados, M/espaco pula).
 *  - IRQ propria de 368 Hz so contando ticks; movimento
 *    compensado por dt.
 *
 * Controles: O/P ou joystick correr; Q/I/cima sobre a escada
 * sobe, A/baixo desce; fora da escada Q/cima ou fogo pula -
 * pule de baixo de um bloco para empurra-lo ao andar acima.
 * Chegar a porta do topo vence a fase.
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
#define NSTAGE      10
#define NFLOOR      6
#define NGAP        6
#define NGHOST      4
#define NFIRE       3
#define NBLOCK      3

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
    {'B', {6,5,6,5,6}}, {'J', {7,1,1,5,2}}, {'K', {5,5,6,5,5}}, {'W', {5,5,7,7,5}}, {'X', {5,5,2,5,5}}, {'Z', {7,1,2,4,7}},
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
static const unsigned char spr_hero_run1[] = { 0x03,0x01,0xFF,0x55,0xC0,0x40,0x0F,0x05,0xFF,0x55,0xF0,0x50,0x00,0x00,0xFF,0x55,0x00,0x00,0x00,0x00,0xFF,0x7D,0x00,0x00,0x03,0x03,0xFF,0xFF,0xC0,0xC0,0x0F,0x0F,0xFF,0xFF,0xF0,0xF0,0x0C,0x04,0xFF,0xFF,0x30,0x10,0x00,0x00,0xFF,0xFF,0x00,0x00,0x03,0x00,0xFF,0x00,0xC0,0x00,0x03,0x00,0xC3,0x00,0xC0,0x00,0x0F,0x00,0x00,0x00,0xF0,0x00,0x0F,0x00,0x00,0x00,0x3C,0x00,0x3F,0x00,0x00,0x00,0x0F,0x00,0x3F,0x3F,0x00,0x00,0x3F,0x3F }; /* 12x14 wb=3 */
static const unsigned char spr_hero_run2[] = { 0x03,0x01,0xFF,0x55,0xC0,0x40,0x0F,0x05,0xFF,0x55,0xF0,0x50,0x00,0x00,0xFF,0x55,0x00,0x00,0x00,0x00,0xFF,0x7D,0x00,0x00,0x03,0x03,0xFF,0xFF,0xC0,0xC0,0x0F,0x0F,0xFF,0xFF,0xF0,0xF0,0x0C,0x04,0xFF,0xFF,0x30,0x10,0x00,0x00,0xFF,0xFF,0x00,0x00,0x03,0x00,0xFF,0x00,0xC0,0x00,0x00,0x00,0xFF,0x00,0x00,0x00,0x03,0x00,0xC3,0x00,0xC0,0x00,0x03,0x00,0xC3,0x00,0xC0,0x00,0x03,0x00,0xC3,0x00,0xC0,0x00,0x0F,0x0F,0xC3,0xC3,0xF0,0xF0 }; /* 12x14 wb=3 */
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
 * Canal A: efeitos. Canal B: linha de baixo original.
 * Ruido no canal C: fogo/morte. Mixer 0x5C: IOA saida
 * (bit6=1), IOB entrada (bit7=0), tons A/B ligados, tom C
 * desligado, ruido so no C. A varredura da matriz reescreve
 * este mesmo valor no reg7. */
static int sfx_frames;
static int sfx_kind; /*1 pulo 2 bonus 3 bloco 4 morte 5 banir
                        6 fase vencida 7 fogo nasce 8 tempo*/
static int music_on;
static int music_step;
static int music_timer;
static const unsigned int bass_line[32] = {
    382, 0, 382, 0, 286, 0, 382, 0,
    340, 0, 340, 0, 255, 0, 340, 0,
    382, 0, 382, 0, 286, 0, 382, 0,
    227, 0, 255, 0, 286, 0, 191, 0
};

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
    music_on = 1;
    music_step = 0;
    music_timer = 0;
}

static void sound_off(void)
{
    ay_tone(0, 0, 0);
    ay_tone(1, 0, 0);
    ay_noise(16, 0);
    sfx_frames = 0;
}

static void sfx_start(int kind)
{
    sfx_kind = kind;
    if (kind == 1) sfx_frames = 10;
    else if (kind == 2) sfx_frames = 30;
    else if (kind == 3) sfx_frames = 14;
    else if (kind == 4) sfx_frames = 40;
    else if (kind == 5) sfx_frames = 18;
    else if (kind == 6) sfx_frames = 60;
    else if (kind == 7) sfx_frames = 12;
    else sfx_frames = 20;
}

static void sfx_tick(int dt)
{
    if (music_on) {
        music_timer -= dt;
        if (music_timer <= 0) {
            unsigned int p;
            music_timer = 7;
            p = bass_line[music_step & 31];
            music_step++;
            if (p)
                ay_tone(1, (int)p, 6);
            else
                ay_tone(1, 0, 0);
        }
    }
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
        ay_tone(0, 420 - sfx_frames * 22, 12);         /* bloco */
        ay_noise(10, 6);
    } else if (sfx_kind == 4) {
        ay_tone(0, 100 + (40 - sfx_frames) * 14, 12);  /* morte */
    } else if (sfx_kind == 5) {
        ay_tone(0, 140 + sfx_frames * 16, 11);         /* banir */
    } else if (sfx_kind == 6) {
        ay_tone(0, 255 - ((60 - sfx_frames) / 12) * 40, 11);
    } else if (sfx_kind == 7) {
        ay_noise(6, 9);                                /* fogo */
    } else {
        ay_tone(0, 340, 11);                           /* tempo */
    }
}

/* ---------------- estado exposto (smoke test le pelo.map) ------- */
int hero_x, hero_y;
int stage_no;                   /* 0..9 */
int level_no;                   /* volta completa = nivel + 1 */
unsigned int score;
int lives;
int hero_state;                 /* 0 livre, 1 na escada */
int jumps_count;
int deaths_count;
int stages_cleared;
int blocks_pushed;
int ghosts_banished;
int bonuses_found;
int hazard_speed;               /* passos de perigo/quadro x10 */
int time_left;                  /* segundos da fase */
int invuln;                     /* piscada pos-renascimento */
int invincible;                 /* quadros do "!" */
int ghost_x[NGHOST], ghost_floor[NGHOST], ghost_on[NGHOST];
int fire_x[NFIRE], fire_y[NFIRE], fire_floor[NFIRE], fire_on[NFIRE];
int block_x[NBLOCK], block_floor[NBLOCK];
int bonus_on, bonus_x, bonus_floor;

static unsigned int hi_score;
static unsigned int next_extra;
static int facing;
static int hero_vy;
static int air_vx;
static int grounded;
static int frame_no;
static int drawn_stage;
static int best_feet;
static int run_anim;
static int rng_state;
static int fire_timer, bonus_timer, bonus_life;
static int ghost_dir[NGHOST], ghost_respawn[NGHOST];
static int fire_state[NFIRE];   /* 0 anda, 1 desce escada */
static int fire_target[NFIRE];  /* x da escada-alvo */
static int goal_x;
static int start_x;
static int time_frames;
static int ladder_top, ladder_bot;

static const unsigned char floor_feet[NFLOOR] = {
    186, 158, 130, 102, 74, 46
};
static const char *stage_names[NSTAGE] = {
    "TORRE", "GALERIA", "ARCOS", "ESCADAS", "ABOBADA",
    "MIRANTE", "GALERIA ALTA", "CAMPANARIO", "TORRE NORTE",
    "CUME"
};
/* escadas por fase: interfaces 0..4, duas por interface (x) */
static const unsigned char lad_data[NSTAGE][5][2] = {
    { { 16,88 }, { 52,104 }, { 24,72 }, { 60,96 }, { 32,84 } },
    { { 59,18 }, { 31,83 }, { 67,107 }, { 39,95 }, { 23,99 } },
    { { 38,94 }, { 74,21 }, { 46,106 }, { 30,73 }, { 66,29 } },
    { { 81,32 }, { 53,20 }, { 37,84 }, { 73,40 }, { 45,105 } },
    { { 60,91 }, { 44,95 }, { 80,14 }, { 52,19 }, { 88,43 } },
    { { 51,106 }, { 87,25 }, { 59,90 }, { 95,54 }, { 67,102 } },
    { { 94,36 }, { 66,101 }, { 102,65 }, { 74,16 }, { 58,20 } },
    { { 73,15 }, { 12,76 }, { 81,27 }, { 65,31 }, { 101,47 } },
    { { 19,87 }, { 88,38 }, { 72,42 }, { 108,58 }, { 80,26 } },
    { { 95,49 }, { 79,53 }, { 18,106 }, { 87,37 }, { 26,98 } },
};
/* vaos nos andares 1..4: x, largura (largura 0 = andar inteiro) */
static const unsigned char gap_data[NSTAGE][6][2] = {
    { { 0,0 }, { 0,0 }, { 36,20 }, { 0,0 }, { 68,20 }, { 0,0 } },
    { { 0,0 }, { 96,24 }, { 36,20 }, { 0,0 }, { 0,0 }, { 0,0 } },
    { { 0,0 }, { 52,20 }, { 0,0 }, { 0,0 }, { 96,20 }, { 0,0 } },
    { { 0,0 }, { 96,28 }, { 0,0 }, { 20,20 }, { 52,24 }, { 0,0 } },
    { { 0,0 }, { 0,0 }, { 20,20 }, { 96,24 }, { 68,20 }, { 0,0 } },
    { { 0,0 }, { 68,20 }, { 36,24 }, { 36,20 }, { 20,28 }, { 0,0 } },
    { { 0,0 }, { 0,0 }, { 84,20 }, { 36,28 }, { 0,0 }, { 0,0 } },
    { { 0,0 }, { 20,20 }, { 52,28 }, { 0,0 }, { 84,20 }, { 0,0 } },
    { { 0,0 }, { 96,28 }, { 0,0 }, { 84,20 }, { 36,24 }, { 0,0 } },
    { { 0,0 }, { 0,0 }, { 36,20 }, { 52,24 }, { 52,20 }, { 0,0 } },
};
/* blocos por fase: andar, x */
static const unsigned char blk_data[NSTAGE][NBLOCK][2] = {
    { { 1,70 }, { 3,46 }, { 2,30 } },
    { { 2,14 }, { 4,6 }, { 3,14 } },
    { { 3,6 }, { 1,6 }, { 4,14 } },
    { { 4,6 }, { 2,110 }, { 1,6 } },
    { { 1,78 }, { 3,38 }, { 1,110 } },
    { { 2,110 }, { 4,6 }, { 2,6 } },
    { { 4,102 }, { 1,22 }, { 4,38 } },
    { { 4,14 }, { 2,110 }, { 1,30 } },
    { { 1,54 }, { 3,22 }, { 2,102 } },
    { { 4,6 }, { 1,110 }, { 1,14 } },
};
/* fantasmas por fase: andar, x, direcao (0 esquerda, 1 direita) */
static const unsigned char gst_data[NSTAGE][NGHOST][3] = {
    { { 1,16,0 }, { 3,48,1 }, { 5,80,0 }, { 2,104,1 } },
    { { 2,6,0 }, { 4,80,1 }, { 1,6,0 }, { 3,16,1 } },
    { { 3,80,0 }, { 5,104,1 }, { 2,16,0 }, { 4,48,1 } },
    { { 4,104,0 }, { 1,16,1 }, { 3,48,0 }, { 5,80,1 } },
    { { 5,16,0 }, { 2,48,1 }, { 4,6,0 }, { 1,104,1 } },
    { { 1,48,0 }, { 3,80,1 }, { 5,104,0 }, { 2,16,1 } },
    { { 2,6,0 }, { 4,104,1 }, { 1,16,0 }, { 3,6,1 } },
    { { 3,104,0 }, { 5,16,1 }, { 2,6,0 }, { 4,6,1 } },
    { { 4,16,0 }, { 1,48,1 }, { 3,6,0 }, { 5,104,1 } },
    { { 5,48,0 }, { 2,80,1 }, { 4,104,0 }, { 1,16,1 } },
};

static int ghost_count(void)
{
    int n = 2 + stage_no / 3 + (level_no - 1);
    if (n > NGHOST)
        n = NGHOST;
    return n;
}

/* save-under: bytes da VRAM sob cada entidade, restaurados ao
 * apagar (desenho incremental). Slots: 0-3 fantasmas,
 * 4-6 fogo, 7 heroi, 8 "!" */
#define NSAVE 9
static unsigned char save_mem[576];
static unsigned char *save_buf[NSAVE] = {
    save_mem, save_mem + 64, save_mem + 128, save_mem + 192,
    save_mem + 256, save_mem + 320, save_mem + 384,
    save_mem + 448, save_mem + 512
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
    if (score >= next_extra) {
        next_extra += 10000U;
        if (lives < 6)
            lives++;
        sfx_start(2);
    }
}

static void mirror_score(void)
{
    *(volatile unsigned char *)0x0123 =
        (unsigned char)(score / 100 > 255 ? 255 : score / 100);
    *(volatile unsigned char *)0x0124 =
        (unsigned char)(hi_score / 100 > 255 ? 255 : hi_score / 100);
}

static int in_gap(int floor_no, int cx)
{
    int gx = gap_data[stage_no][floor_no][0];
    int gw = gap_data[stage_no][floor_no][1];
    if (gw == 0)
        return 0;
    if (cx >= gx) {
        if (cx < gx + gw)
            return 1;
    }
    return 0;
}

static void setup_stage(void)
{
    int i;
    for (i = 0; i < NGHOST; i++) {
        ghost_floor[i] = gst_data[stage_no][i][0];
        ghost_x[i] = gst_data[stage_no][i][1];
        ghost_dir[i] = gst_data[stage_no][i][2] ? 1 : -1;
        ghost_on[i] = i < ghost_count() ? 1 : 0;
        ghost_respawn[i] = 0;
    }
    for (i = 0; i < NBLOCK; i++) {
        block_floor[i] = blk_data[stage_no][i][0];
        block_x[i] = blk_data[stage_no][i][1];
    }
    for (i = 0; i < NFIRE; i++) {
        fire_on[i] = 0;
        fire_y[i] = -16;
        fire_floor[i] = 5;
        fire_state[i] = 0;
        fire_target[i] = -1;
    }
    bonus_on = 0;
    bonus_timer = 360;                  /* "!" apos ~12 s */
    bonus_life = 0;
    fire_timer = 300 - stage_no * 12 - (level_no - 1) * 40;
    if (fire_timer < 120)
        fire_timer = 120;
    goal_x = (stage_no & 1) ? 6 : 108;
    start_x = (stage_no & 1) ? 108 : 8;
    best_feet = floor_feet[0];
    time_left = 80 - stage_no * 3 - (level_no - 1) * 8;
    if (time_left < 45)
        time_left = 45;
    time_frames = 0;
    hazard_speed = 8 + stage_no + (level_no - 1) * 4;
    if (hazard_speed > 22)
        hazard_speed = 22;
}

/* apoio: andar (fora do vao) ou topo de bloco, com pes em feet */
static int support_at(int cx, int feet)
{
    int i;
    for (i = 0; i < NFLOOR; i++) {
        if (floor_feet[i] == feet) {
            if (!in_gap(i, cx))
                return 1;
        }
    }
    for (i = 0; i < NBLOCK; i++) {
        if (floor_feet[block_floor[i]] - 10 == feet) {
            if (cx >= block_x[i]) {
                if (cx < block_x[i] + 12)
                    return 1;
            }
        }
    }
    return 0;
}

/* ---------------- HUD e cena ---------------- */
static int hud_score, hud_lives, hud_stage, hud_level, hud_time;

static void draw_hud(int force)
{
    int i;
    if (force) {
        rect_fast(0, 0, 128, HUD_H, COL_BLUE);
        rect_fast(0, HUD_H - 1, 128, 1, COL_GREEN);
        draw_text(2, 2, "PONTOS", COL_GREEN, 1);
        draw_text(2, 8, "FASE", COL_GREEN, 1);
        draw_text(62, 2, "VIDAS", COL_GREEN, 1);
        draw_text(62, 8, "TEMPO", COL_GREEN, 1);
        hud_score = hud_lives = hud_stage = hud_level = -1;
        hud_time = -1;
    }
    if ((int)score != hud_score) {
        hud_score = (int)score;
        rect_fast(28, 2, 20, 5, COL_BLUE);
        draw_num(28, 2, score, 5, COL_YELLOW);
        mirror_score();
    }
    if (stage_no != hud_stage || level_no != hud_level) {
        hud_stage = stage_no;
        hud_level = level_no;
        rect_fast(20, 8, 36, 5, COL_BLUE);
        draw_num(20, 8, (unsigned int)(stage_no + 1), 2, COL_YELLOW);
        draw_text(30, 8, "NIVEL", COL_GREEN, 1);
        draw_num(52, 8, (unsigned int)level_no, 1, COL_YELLOW);
    }
    if (lives != hud_lives) {
        hud_lives = lives;
        rect_fast(86, 1, 36, 6, COL_BLUE);
        for (i = 0; i < lives; i++) {
            if (i < 6) {
                rect_fast(86 + i * 6, 2, 4, 2, COL_YELLOW);
                rect_fast(86 + i * 6, 4, 4, 2, COL_RED);
            }
        }
    }
    if (time_left != hud_time) {
        hud_time = time_left;
        rect_fast(86, 8, 36, 5, COL_BLUE);
        draw_num(86, 8, (unsigned int)time_left, 3,
                 time_left <= 10 ? COL_RED : COL_YELLOW);
        rect_fast(100, 9, time_left / 3 > 22 ? 22 : time_left / 3,
                  3, time_left <= 10 ? COL_RED : COL_GREEN);
    }
}

static void draw_block(int i)
{
    int x = block_x[i];
    int y = floor_feet[block_floor[i]] - 10;
    rect_fast(x, y, 12, 10, COL_YELLOW);
    rect_fast(x, y, 12, 2, COL_RED);
    rect_fast(x, y + 8, 12, 2, COL_RED);
    rect_fast(x + 5, y + 2, 2, 6, COL_RED);
    rect_fast(x + 2, y + 4, 8, 2, COL_RED);
}

static void erase_block_area(int x, int floor_no)
{
    int y = floor_feet[floor_no] - 10;
    int px;
    rect_fast(x - 1, y, 14, 10, COL_BLUE);
    /* repoe escada que passe atras, se houver */
    for (px = 0; px < 5; px++) {
        int k;
        for (k = 0; k < 2; k++) {
            int lx = lad_data[stage_no][px][k];
            int lt = floor_feet[px + 1];
            int lb = floor_feet[px];
            if (lx + 8 > x - 1 && lx < x + 13) {
                int yy;
                if (lb > y && lt < y + 10) {
                    rect_fast(lx, y, 1, 10, COL_GREEN);
                    rect_fast(lx + 7, y, 1, 10, COL_GREEN);
                    for (yy = y + 2; yy < y + 10; yy += 6)
                        rect_fast(lx, yy, 8, 1, COL_YELLOW);
                }
            }
        }
    }
}

/* cena inteira: so na troca de fase (transicao) */
static void draw_scene(void)
{
    int i, k, x, y;
    static const unsigned char plat_col[3] = {
        COL_RED, COL_YELLOW, COL_GREEN
    };
    unsigned char pc = plat_col[stage_no % 3];
    draw_hud(1);
    rect_fast(0, HUD_H, 128, 192 - HUD_H, COL_BLUE);    /* fundo */
    /* paredes laterais da torre com janelas */
    rect_fast(0, HUD_H, 4, 192 - HUD_H, COL_RED);
    rect_fast(124, HUD_H, 4, 192 - HUD_H, COL_RED);
    for (y = 24; y < 186; y += 28) {
        rect_fast(1, y, 2, 6, COL_YELLOW);
        rect_fast(125, y + 12, 2, 6, COL_YELLOW);
    }
    /* janelas decorativas alinhadas, variando por fase */
    for (i = 0; i < 12; i++) {
        x = 12 + (i % 6) * 18 + (stage_no & 1) * 4;
        y = 22 + (i / 6) * 84 + (stage_no % 3) * 6;
        rect_fast(x, y, 5, 7, COL_GREEN);
        rect_fast(x + 1, y + 1, 3, 5, COL_YELLOW);
    }
    /* escadas */
    for (i = 0; i < 5; i++) {
        for (k = 0; k < 2; k++) {
            int lx = lad_data[stage_no][i][k];
            int lt = floor_feet[i + 1];
            int lb = floor_feet[i];
            rect_fast(lx, lt, 1, lb - lt, COL_GREEN);
            rect_fast(lx + 7, lt, 1, lb - lt, COL_GREEN);
            for (y = lt + 3; y < lb; y += 6)
                rect_fast(lx, y, 8, 1, COL_YELLOW);
        }
    }
    /* andares (com vaos) */
    for (i = 0; i < NFLOOR; i++) {
        int pf = floor_feet[i];
        int gx = gap_data[stage_no][i][0];
        int gw = gap_data[stage_no][i][1];
        if (gw == 0) {
            rect_fast(0, pf, 128, 3, pc);
            rect_fast(0, pf + 3, 128, 2, COL_RED);
        } else {
            rect_fast(0, pf, gx, 3, pc);
            rect_fast(0, pf + 3, gx, 2, COL_RED);
            rect_fast(gx + gw, pf, 128 - gx - gw, 3, pc);
            rect_fast(gx + gw, pf + 3, 128 - gx - gw, 2, COL_RED);
            rect_fast(gx - 2, pf, 2, 7, COL_YELLOW);
            rect_fast(gx + gw, pf, 2, 7, COL_YELLOW);
        }
        for (x = 6; x < 124; x += 16)
            if (!in_gap(i, x))
                rect_fast(x, pf + 5, 2, 3, COL_RED);
    }
    /* blocos */
    for (i = 0; i < NBLOCK; i++)
        draw_block(i);
    /* porta do topo */
    rect_fast(goal_x, floor_feet[5] - 20, 14, 20, COL_GREEN);
    rect_fast(goal_x + 2, floor_feet[5] - 18, 10, 18, COL_BLUE);
    rect_fast(goal_x + 2, floor_feet[5] - 18, 10, 3, COL_YELLOW);
    draw_text(goal_x + 4, floor_feet[5] - 13, "!", COL_YELLOW, 2);
    rect_fast(goal_x + 9, floor_feet[5] - 7, 2, 2, COL_YELLOW);
    drawn_stage = stage_no;
}

/* ---------------- entidades: apagar / desenhar ------------------- */
static void erase_entities(void)
{
    int slot;
    for (slot = NSAVE - 1; slot >= 0; slot--)
        restore_under(slot);
}

static void draw_ghost(int x, int feet, int dir, int frame)
{
    int y = feet - 14;
    unsigned char body = (frame & 8) ? COL_YELLOW : COL_GREEN;
    rect_fast(x + 2, y, 8, 3, body);
    rect_fast(x, y + 3, 12, 8, body);
    rect_fast(x, y + 11, 3, 3, body);
    rect_fast(x + 5, y + 11, 2, 3, body);
    rect_fast(x + 9, y + 11, 3, 3, body);
    if (dir > 0) {
        rect_fast(x + 7, y + 4, 2, 3, COL_BLUE);
        rect_fast(x + 3, y + 4, 2, 3, COL_BLUE);
    } else {
        rect_fast(x + 3, y + 4, 2, 3, COL_BLUE);
        rect_fast(x + 7, y + 4, 2, 3, COL_BLUE);
    }
    rect_fast(x + 4, y + 8, 4, 2, COL_RED);
}

static void draw_fire(int x, int y, int frame)
{
    rect_fast(x + 2, y, 6, 3, COL_RED);
    rect_fast(x, y + 3, 10, 5, COL_RED);
    rect_fast(x + 2, y + 8, 6, 2, COL_RED);
    rect_fast(x + 3, y + 3, 4, 4, COL_YELLOW);
    if (frame & 4)
        rect_fast(x + 4, y - 2, 2, 2, COL_YELLOW);
    else
        rect_fast(x + 1, y - 1, 2, 2, COL_YELLOW);
}

static void draw_entities(void)
{
    int i, hx;
    for (i = 0; i < NGHOST; i++)
        if (ghost_on[i]) {
            int feet = floor_feet[ghost_floor[i]];
            save_under(i, ghost_x[i] - 1, feet - 14, 14);
            draw_ghost(ghost_x[i], feet, ghost_dir[i], frame_no);
        }
    for (i = 0; i < NFIRE; i++)
        if (fire_on[i]) {
            if (fire_y[i] >= HUD_H) {
                save_under(4 + i, fire_x[i] - 1, fire_y[i] - 2, 12);
                draw_fire(fire_x[i], fire_y[i], frame_no);
            }
        }
    if (bonus_on) {
        int feet = floor_feet[bonus_floor];
        save_under(8, bonus_x - 1, feet - 14, 14);
        if ((frame_no >> 2) & 1)
            draw_text(bonus_x, feet - 13, "!", COL_RED, 2);
        else
            draw_text(bonus_x, feet - 13, "!", COL_YELLOW, 2);
    }
    if (invuln > 0) {
        if ((frame_no >> 2) & 1)
            return;                         /* piscada */
    }
    hx = hero_x;
    if (hx < 1) hx = 1;
    if (hx > 117) hx = 117;
    save_under(7, hx - 2, hero_y - 2, HERO_H + 2);
    if (invincible > 0) {
        unsigned char halo = (frame_no & 4) ? COL_YELLOW : COL_RED;
        rect_fast(hx - 2, hero_y - 2, 14, 2, halo);
        rect_fast(hx - 2, hero_y + HERO_H - 1, 14, 1, halo);
    }
    if (hero_state == 1)
        blit_sprite(hx - 1, hero_y, 3, HERO_H, spr_hero_run2,
                    (frame_no >> 3) & 1);
    else if (!grounded)
        blit_sprite(hx - 1, hero_y, 3, HERO_H, spr_hero_run1,
                    facing < 0);
    else if (run_anim) {
        if ((frame_no >> 2) & 1)
            blit_sprite(hx - 1, hero_y, 3, HERO_H, spr_hero_run1,
                        facing < 0);
        else
            blit_sprite(hx - 1, hero_y, 3, HERO_H, spr_hero_run2,
                        facing < 0);
    } else
        blit_sprite(hx - 1, hero_y, 3, HERO_H, spr_hero_run2,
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

/* ---------------- perigos ---------------- */
static int block_at(int floor_no, int x, int w)
{
    int i;
    for (i = 0; i < NBLOCK; i++) {
        if (block_floor[i] == floor_no) {
            if (x < block_x[i] + 12) {
                if (block_x[i] < x + w)
                    return i;
            }
        }
    }
    return -1;
}

static void update_ghosts(void)
{
    int i;
    for (i = 0; i < NGHOST; i++) {
        int nx, cx;
        if (!ghost_on[i]) {
            if (ghost_respawn[i] > 0) {
                ghost_respawn[i]--;
                if (ghost_respawn[i] == 0 &&
                    i < ghost_count()) {
                    ghost_floor[i] = gst_data[stage_no][i][0];
                    ghost_x[i] = gst_data[stage_no][i][1];
                    ghost_on[i] = 1;
                }
            }
            continue;
        }
        nx = ghost_x[i] + ghost_dir[i];
        cx = nx + 6;
        /* vira na parede, no vao e no bloco (barreira) */
        if (nx < 4 || nx > 112 || in_gap(ghost_floor[i], cx) ||
            block_at(ghost_floor[i], nx + 1, 10) >= 0) {
            ghost_dir[i] = -ghost_dir[i];
            nx = ghost_x[i] + ghost_dir[i];
            cx = nx + 6;
            if (nx < 4 || nx > 112 ||
                in_gap(ghost_floor[i], cx) ||
                block_at(ghost_floor[i], nx + 1, 10) >= 0)
                continue;               /* encurralado: fica */
        }
        ghost_x[i] = nx;
    }
}

static void spawn_fire(void)
{
    int i;
    for (i = 0; i < NFIRE; i++)
        if (!fire_on[i]) {
            fire_on[i] = 1;
            fire_floor[i] = 5;
            fire_state[i] = 0;
            fire_x[i] = hero_x < 64 ? 104 : 12;
            fire_y[i] = floor_feet[5] - 10;
            fire_target[i] = -1;
            sfx_start(7);
            return;
        }
}

static void update_fires(void)
{
    int i;
    for (i = 0; i < NFIRE; i++) {
        int cx;
        if (!fire_on[i])
            continue;
        cx = fire_x[i] + 5;
        if (fire_state[i] == 1) {       /* descendo a escada */
            fire_y[i] += 2;
            if (fire_y[i] + 10 >= floor_feet[fire_floor[i]]) {
                fire_y[i] = floor_feet[fire_floor[i]] - 10;
                fire_state[i] = 0;
                fire_target[i] = -1;
            }
            continue;
        }
        if (fire_floor[i] == 0) {       /* no chao: sai de cena */
            fire_x[i] += cx < 64 ? -2 : 2;
            if (fire_x[i] < 2 || fire_x[i] > 116)
                fire_on[i] = 0;
            continue;
        }
        if (fire_target[i] < 0) {       /* escolhe a escada abaixo */
            int a = lad_data[stage_no][fire_floor[i] - 1][0];
            int b = lad_data[stage_no][fire_floor[i] - 1][1];
            int da = cx > a + 4 ? cx - a - 4 : a + 4 - cx;
            int db = cx > b + 4 ? cx - b - 4 : b + 4 - cx;
            fire_target[i] = da <= db ? a : b;
        }
        if (cx < fire_target[i] + 4)
            fire_x[i] += 2;
        else if (cx > fire_target[i] + 4)
            fire_x[i] -= 2;
        if (fire_x[i] + 5 >= fire_target[i] + 2 &&
            fire_x[i] + 5 <= fire_target[i] + 6) {
            fire_x[i] = fire_target[i] - 1;
            fire_floor[i]--;
            fire_state[i] = 1;
        }
        if (fire_x[i] < 4) fire_x[i] = 4;
        if (fire_x[i] > 114) fire_x[i] = 114;
    }
}

static void spawn_bonus(void)
{
    int tries;
    for (tries = 0; tries < 12; tries++) {
        int f = 1 + rnd(5);
        int x = 10 + rnd(100);
        if (!in_gap(f, x + 4)) {
            bonus_on = 1;
            bonus_floor = f;
            bonus_x = x;
            bonus_life = 240;           /* ~8 s na tela */
            return;
        }
    }
    bonus_timer = 180;
}

static void update_hazards(void)
{
    /* ritmo: hazard_speed/10 passos por quadro, em media */
    if ((frame_no * hazard_speed / 10) ==
        ((frame_no - 1) * hazard_speed / 10))
        return;
    update_ghosts();
    update_fires();
    if (fire_timer > 0)
        fire_timer--;
    else {
        int base = 420 - stage_no * 24 - (level_no - 1) * 60;
        if (base < 180)
            base = 180;
        fire_timer = base + rnd(120);
        spawn_fire();
    }
    if (bonus_on) {
        if (bonus_life > 0)
            bonus_life--;
        else {
            bonus_on = 0;
            bonus_timer = 420;
        }
    } else if (bonus_timer > 0) {
        bonus_timer--;
        if (bonus_timer == 0)
            spawn_bonus();
    }
}

/* ---------------- heroi ----------------
 * devolve: 0 normal, 1 morreu, 2 venceu a fase, 3 tempo acabou */
static int ladder_at(int cx, int feet, int going_up)
{
    int i, k;
    for (i = 0; i < 5; i++) {
        int lb = floor_feet[i];
        int lt = floor_feet[i + 1];
        if (going_up ? feet != lb : feet != lt)
            continue;
        for (k = 0; k < 2; k++) {
            int lx = lad_data[stage_no][i][k];
            if (cx >= lx - 2) {
                if (cx <= lx + 10) {
                    ladder_top = lt;
                    ladder_bot = lb;
                    return lx;
                }
            }
        }
    }
    return -1;
}

static int hero_floor_of(int feet)
{
    int i;
    for (i = 0; i < NFLOOR; i++)
        if (floor_feet[i] == feet)
            return i;
    return -1;
}

/* empurra bloco de baixo: bloco no andar f sobe para f+1 */
static int try_push_block(int cx, int plat_floor)
{
    int i;
    if (plat_floor < 1 || plat_floor > 4)
        return 0;
    for (i = 0; i < NBLOCK; i++) {
        if (block_floor[i] != plat_floor)
            continue;
        if (cx < block_x[i] - 2 || cx > block_x[i] + 14)
            continue;
        if (in_gap(plat_floor + 1, block_x[i] + 6))
            return 0;
        if (block_at(plat_floor + 1, block_x[i], 12) >= 0)
            return 0;
        erase_block_area(block_x[i], plat_floor);
        block_floor[i] = plat_floor + 1;
        draw_block(i);
        blocks_pushed++;
        add_score(50);
        sfx_start(3);
        return 1;
    }
    return 0;
}

static int update_hero(int input, int jump_edge)
{
    int cx = hero_x + HERO_W / 2;
    int feet = hero_y + HERO_H;
    int i, lad;
    run_anim = 0;

    if (hero_state == 1) {                      /* na escada */
        if (input & MOVE_UP)
            hero_y -= 2;
        if (input & MOVE_DOWN)
            hero_y += 2;
        feet = hero_y + HERO_H;
        if (feet <= ladder_top) {
            hero_y = ladder_top - HERO_H;
            hero_state = 0;
            grounded = 1;
            hero_vy = 0;
            return 0;
        }
        if (feet >= ladder_bot) {
            hero_y = ladder_bot - HERO_H;
            hero_state = 0;
            grounded = 1;
            hero_vy = 0;
            return 0;
        }
        if (jump_edge) {
            if (input & MOVE_FIRE) {            /* pula da escada */
                hero_state = 0;
                grounded = 0;
                hero_vy = -5;
                air_vx = 0;
                if (input & MOVE_LEFT) air_vx = -3;
                if (input & MOVE_RIGHT) air_vx = 3;
                jumps_count++;
                sfx_start(1);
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
    }

    /* horizontal */
    {
        int vx = 0;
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
        if (hero_x < 4) hero_x = 4;
        if (hero_x > 114) hero_x = 114;
        /* bloco no mesmo andar e solido de lado */
        feet = hero_y + HERO_H;
        i = hero_floor_of(feet);
        if (i >= 0 && grounded) {
            int b = block_at(i, hero_x + 1, HERO_W - 2);
            if (b >= 0) {
                if (vx > 0)
                    hero_x = block_x[b] - HERO_W + 1;
                else if (vx < 0)
                    hero_x = block_x[b] + 11;
            }
        }
    }
    cx = hero_x + HERO_W / 2;
    feet = hero_y + HERO_H;

    /* pulo (fora da escada) */
    if (jump_edge) {
        if (grounded) {
            grounded = 0;
            hero_vy = -7;
            air_vx = 0;
            if (input & MOVE_RIGHT) air_vx = 3;
            if (input & MOVE_LEFT) air_vx = -3;
            jumps_count++;
            sfx_start(1);
        }
    }

    if (!grounded) {
        int prev_feet = feet;
        int prev_head = hero_y;
        hero_y += hero_vy;
        if ((frame_no & 1) == 0) {
            if (hero_vy < 6)
                hero_vy++;
        }
        feet = hero_y + HERO_H;
        if (hero_vy >= 0) {                     /* pouso */
            for (i = 0; i < NFLOOR; i++) {
                int pf = floor_feet[i];
                if (prev_feet <= pf) {
                    if (feet >= pf) {
                        if (!in_gap(i, cx)) {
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
            if (!grounded) {                    /* topo do bloco */
                for (i = 0; i < NBLOCK; i++) {
                    int top = floor_feet[block_floor[i]] - 10;
                    if (prev_feet <= top) {
                        if (feet >= top) {
                            if (cx >= block_x[i]) {
                                if (cx < block_x[i] + 12) {
                                    hero_y = top - HERO_H;
                                    grounded = 1;
                                    hero_vy = 0;
                                    air_vx = 0;
                                    feet = top;
                                    break;
                                }
                            }
                        }
                    }
                }
            }
        } else {                                /* teto do andar */
            for (i = 1; i < NFLOOR; i++) {
                int pf = floor_feet[i];
                if (prev_head >= pf + 2) {
                    if (hero_y < pf + 2) {
                        if (!in_gap(i, cx)) {
                            hero_y = pf + 2;
                            hero_vy = 1;
                            try_push_block(cx, i);
                            break;
                        }
                    }
                }
            }
        }
    } else {
        if (!support_at(cx, feet)) {            /* saiu da borda */
            grounded = 0;
            hero_vy = 1;
            air_vx = 0;
        }
    }
    feet = hero_y + HERO_H;
    if (feet > 196)
        return 1;

    /* pontos por altura: cada andar novo vale 50 */
    if (feet < best_feet - 24) {
        best_feet = feet;
        add_score(50);
    }

    /* "!" de bonus e invencibilidade */
    if (bonus_on) {
        if (boxes_overlap(hero_x, hero_y, HERO_W, HERO_H,
                          bonus_x, floor_feet[bonus_floor] - 14,
                          8, 14)) {
            bonus_on = 0;
            bonus_timer = 600;
            bonuses_found++;
            invincible = 240;                   /* ~8 s */
            add_score(300);
            sfx_start(2);
        }
    }

    /* porta do topo: venceu a fase */
    if (grounded) {
        if (feet == floor_feet[5]) {
            if (boxes_overlap(hero_x, hero_y, HERO_W, HERO_H,
                              goal_x, floor_feet[5] - 20, 14, 20))
                return 2;
        }
    }

    /* fantasmas e fogo: matam, ou sao banidos se invencivel */
    for (i = 0; i < NGHOST; i++) {
        if (ghost_on[i]) {
            if (boxes_overlap(hero_x + 1, hero_y + 2,
                              HERO_W - 2, HERO_H - 2,
                              ghost_x[i] + 1,
                              floor_feet[ghost_floor[i]] - 13,
                              10, 13)) {
                if (invincible > 0) {
                    ghost_on[i] = 0;
                    ghost_respawn[i] = 360;
                    ghosts_banished++;
                    add_score(200);
                    sfx_start(5);
                } else if (invuln <= 0)
                    return 1;
            }
        }
    }
    for (i = 0; i < NFIRE; i++) {
        if (fire_on[i]) {
            if (boxes_overlap(hero_x + 1, hero_y + 1,
                              HERO_W - 2, HERO_H - 2,
                              fire_x[i] + 1, fire_y[i] + 1, 8, 8)) {
                if (invincible > 0) {
                    fire_on[i] = 0;
                    ghosts_banished++;
                    add_score(200);
                    sfx_start(5);
                } else if (invuln <= 0)
                    return 1;
            }
        }
    }
    return 0;
}

static void death_animation(void)
{
    int i;
    music_on = 0;
    sfx_start(4);
    for (i = 0; i < 36; i++) {
        erase_entities();
        if (hero_y < 172)
            hero_y++;
        draw_entities();
        sfx_tick(1);
        frame_wait();
        frame_no++;
    }
    sound_off();
    music_on = 1;
}

static void respawn(int keep_best)
{
    int bf = best_feet;
    setup_stage();
    hero_x = start_x;
    hero_y = floor_feet[0] - HERO_H;
    facing = start_x < 64 ? 1 : -1;
    hero_vy = 0;
    air_vx = 0;
    grounded = 1;
    hero_state = 0;
    invuln = 90;
    invincible = 0;
    if (keep_best) {
        if (bf < best_feet)
            best_feet = bf;     /* altura ja pontuada nao repete */
    }
    draw_scene();
}

static void stage_intro(void)
{
    int i;
    draw_scene();
    erase_entities();
    draw_entities();
    rect_fast(14, 78, 100, 34, COL_GREEN);
    rect_fast(16, 80, 96, 30, COL_BLUE);
    draw_text(28, 84, "FASE", COL_GREEN, 1);
    draw_num(48, 84, (unsigned int)(stage_no + 1), 2, COL_YELLOW);
    draw_text(60, 84, "DE 10", COL_GREEN, 1);
    draw_text_c(92, stage_names[stage_no], COL_YELLOW, 1);
    draw_text_c(101, "SUBA ATE A PORTA", COL_GREEN, 1);
    for (i = 0; i < 36; i++) {
        sfx_tick(1);
        frame_wait();
        frame_no++;
    }
    draw_scene();
}

/* joga uma partida; devolve quando acabam as vidas */
static void play_game(void)
{
    int prev_input = 0xFFFF;

    score = 0;
    lives = 3;
    level_no = 1;
    stage_no = 0;
    jumps_count = 0;
    deaths_count = 0;
    stages_cleared = 0;
    blocks_pushed = 0;
    ghosts_banished = 0;
    bonuses_found = 0;
    next_extra = 10000U;
    rng_state = (int)ticks | 1;
    setup_stage();
    respawn(0);
    stage_intro();

    while (lives > 0) {
        int input, dt, step, result = 0;
        unsigned int now = ticks;
        static unsigned int last_ticks;
        dt = (int)((now - last_ticks) / 12U);
        last_ticks = now;
        if (dt < 1) dt = 1;
        if (dt > 3) dt = 3;
        frame_no++;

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
            update_hazards();
            if (invuln > 0)
                invuln--;
            if (invincible > 0)
                invincible--;
            time_frames++;
            if (time_frames >= 30) {
                time_frames = 0;
                if (time_left > 0)
                    time_left--;
                if (time_left == 10)
                    sfx_start(8);
                if (time_left <= 0 && result == 0)
                    result = 3;
            }
        }
        prev_input = input;

        if (result == 2) {                      /* venceu a fase */
            stages_cleared++;
            add_score(500 + time_left * 10);
            draw_entities();
            draw_hud(0);
            music_on = 0;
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
            music_on = 1;
            stage_no++;
            if (stage_no >= NSTAGE) {
                stage_no = 0;
                level_no++;
            }
            setup_stage();
            respawn(0);
            stage_intro();
            prev_input = 0xFFFF;
            continue;
        }
        if (result == 1 || result == 3) {       /* morreu/tempo */
            lives--;
            deaths_count++;
            draw_hud(0);
            death_animation();
            if (lives <= 0)
                return;
            respawn(1);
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
    stage_no = 0;
    level_no = 1;
    score = 0;
    lives = 3;
    setup_stage();
    draw_scene();
    rect_fast(0, 0, 128, HUD_H, COL_BLUE);
    rect_fast(16, 14, 96, 44, COL_BLUE);
    draw_text_c(18, "ASCEND", COL_RED, 3);
    draw_text_c(16, "ASCEND", COL_YELLOW, 3);
    draw_text(8, 36, "MC-1000 PL48", COL_YELLOW, 2);
    hero_x = 56;
    hero_y = floor_feet[2] - HERO_H;
    facing = 1;
    grounded = 1;
    hero_state = 0;
    invuln = 0;
    invincible = 0;
    run_anim = 1;
    draw_entities();
    rect_fast(0, 132, 128, 48, COL_BLUE);
    draw_text_c(136, "SUBA ATE A PORTA DO TOPO", COL_YELLOW, 1);
    draw_text_c(145, "FANTASMAS E FOGO MATAM", COL_GREEN, 1);
    draw_text_c(154, "PULE DE BAIXO DO BLOCO", COL_GREEN, 1);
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
                if (input_fire_joy) {
                    if (!input_fire_key)
                        control_joystick_mode = 1;
                    else
                        control_joystick_mode = 0;
                } else
                    control_joystick_mode = 0;
                return;
            }
        }
        prev = input;
        frame_wait();
        frame_no++;
        if ((frame_no & 3) == 0) {      /* anima fantasmas */
            erase_entities();
            update_ghosts();
            draw_entities();
        }
        sfx_tick(1);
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
    music_on = 0;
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
            if (!(prev & MOVE_FIRE)) {
                music_on = 1;
                return;
            }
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
