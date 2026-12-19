/*
 * MAZY MC-1000 - conversao homebrew para o CCE MC-1000
 * ---------------------------------------------------
 * Recriacao ORIGINAL, escrita do zero em C (z88dk, alvo +mc1000),
 * inspirada apenas na descricao publica do homebrew de PC-6001
 * (Mazy, de Inufuto, marcado PC-6001(16K), Page 2, versao de
 * 23/02/2020): labirinto em que se acha a saida, pega-se a faca
 * e atira-se nos monstros. Nenhuma ROM, codigo, arte, mapa ou
 * som do original foi copiado nem baixado; labirintos (gerados
 * por regra, com semente), desenhos, regras e sons sao
 * originais, feitos para o hardware do MC-1000.
 * Sequencia 14 do conjunto "Jogos PC 6001 - MC 1000".
 * Preparado pelo Dr. Marcelo Coelho Silva, advogado OAB-ES 28266.
 *
 * Motor reaproveitado dos portes anteriores (Freeway/H.E.R.O./
 * Pitfall!/God Hurricane MC-1000, provados no MAME4droid):
 *  - Modo de jogo do MC-1000: fita principal -subtype=gaming
 *    (TLOAD, origem 0x0100, entrada 0x0200), pagina de variaveis
 *    0x0100-0x01FF reinicializada na partida, placar espelhado em
 *    MC_SCOREA/MC_SCOREB e IRQ da ROM NAO encadeada.
 *  - MC6847 em CG6: 128x192, 4 cores, VRAM em 0x8000, porta
 *    0x80 = 0x98 (CSS=0: verde/amarelo/azul/vermelho). CG6 e o
 *    certo aqui (e nao o RG6/HGR 256x192 de 2 cores): o
 *    labirinto de 15x21 casas de 8x8 ja e legivel em 128 px e a
 *    cor separa de relance parede (azul), chao (verde), heroi e
 *    faca (amarelos) e monstros e porta (vermelhos); em RG6 tudo
 *    viraria o mesmo tom e a faca sumiria no meio das paredes.
 *    CSS=0 da o verde do chao e o azul das paredes; o CSS=1
 *    (buff/ciano/magenta/laranja) tiraria os dois.
 *  - Desenho incremental: labirinto desenhado uma vez por fase
 *    (casa da faca/porta redesenhada quando muda); entidades
 *    apagadas com save-under e redesenhadas onde estao - nada
 *    de apagar a tela toda a cada quadro.
 *  - AY-3-8910 direto, reg7 reescrito a cada varredura da matriz.
 *  - Joystick 1 em paralelo a linha Y1 (sobe=I, desce=Q,
 *    esquerda=Y, direita=1, fogo=9). Quem comeca escolhe o modo:
 *    fogo = joystick (Q desce); M/espaco = teclado (Q sobe,
 *    A desce, O/P lados, M/espaco fogo). Sem isso Q geraria
 *    sobe+desce e cancelaria.
 *  - IRQ propria de 368 Hz so contando ticks; movimento
 *    compensado por dt (passos por quadro).
 *
 * Regras (originais): atravesse o labirinto, pegue a FACA
 * (+3 facas de arremesso, maximo 5; outra faca surge em outro
 * canto para recarregar) e arremesse nos monstros que
 * perseguem voce (100 pontos cada). A porta de saida fica
 * TRANCADA enquanto houver monstro vivo; ao matar o ultimo ela
 * se abre - chegue nela para passar de fase (bonus 250 x fase
 * e +1 vida, maximo 5). Sao 5 fases, com mais monstros e mais
 * rapidos; tocar num monstro custa 1 vida (comeca com 3) e
 * devolve voce ao inicio da fase, invulneravel por instantes.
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
#define GW          15          /* casas do labirinto: 15x21 */
#define GH          21
#define OX          4           /* origem do labirinto na tela */
#define OY          20
#define NMON        6
#define NPROJ       2
#define LAST_PHASE  5
#define EXIT_TX     13
#define EXIT_TY     19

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
/* fonte 3x5 original, indexada por (caractere - 32): busca
 * linear de glifo no sccz80 custava segundos por tela */
static const unsigned char font_rows[59][5] = {
    {0,0,0,0,0}, /*   */
    {2,2,2,0,2}, /* ! */
    {0,0,0,0,0}, /* " */
    {0,0,0,0,0}, /* # */
    {0,0,0,0,0}, /* $ */
    {0,0,0,0,0}, /* % */
    {0,0,0,0,0}, /* & */
    {0,0,0,0,0}, /* ' */
    {0,0,0,0,0}, /* ( */
    {0,0,0,0,0}, /* ) */
    {0,0,0,0,0}, /* ? */
    {0,0,0,0,0}, /* + */
    {0,0,0,0,0}, /* , */
    {0,0,7,0,0}, /* - */
    {0,0,0,0,0}, /* . */
    {0,0,0,0,0}, /* ? */
    {7,5,5,5,7}, /* 0 */
    {2,6,2,2,7}, /* 1 */
    {7,1,7,4,7}, /* 2 */
    {7,1,3,1,7}, /* 3 */
    {5,5,7,1,1}, /* 4 */
    {7,4,7,1,7}, /* 5 */
    {7,4,7,5,7}, /* 6 */
    {7,1,2,2,2}, /* 7 */
    {7,5,7,5,7}, /* 8 */
    {7,5,7,1,7}, /* 9 */
    {0,2,0,2,0}, /* : */
    {0,0,0,0,0}, /* ; */
    {0,0,0,0,0}, /* < */
    {0,0,0,0,0}, /* = */
    {0,0,0,0,0}, /* > */
    {0,0,0,0,0}, /* ? */
    {0,0,0,0,0}, /* @ */
    {2,5,7,5,5}, /* A */
    {6,5,6,5,6}, /* B */
    {3,4,4,4,3}, /* C */
    {6,5,5,5,6}, /* D */
    {7,4,6,4,7}, /* E */
    {7,4,6,4,4}, /* F */
    {3,4,5,5,3}, /* G */
    {5,5,7,5,5}, /* H */
    {7,2,2,2,7}, /* I */
    {7,1,1,5,2}, /* J */
    {5,5,6,5,5}, /* K */
    {4,4,4,4,7}, /* L */
    {5,7,5,5,5}, /* M */
    {5,7,7,7,5}, /* N */
    {2,5,5,5,2}, /* O */
    {6,5,6,4,4}, /* P */
    {2,5,5,6,3}, /* Q */
    {6,5,6,5,5}, /* R */
    {3,4,2,1,6}, /* S */
    {7,2,2,2,2}, /* T */
    {5,5,5,5,7}, /* U */
    {5,5,5,5,2}, /* V */
    {5,5,7,7,5}, /* W */
    {5,5,2,5,5}, /* X */
    {5,5,2,2,2}, /* Y */
    {7,1,2,4,7}, /* Z */
};

static void draw_text(int x, int y, const char *s, unsigned char c, int scale)
{
    int r, col;
    const unsigned char *g;
    for (; *s; s++) {
        if (*s < 32 || *s > 90)
            g = font_rows[0];
        else
            g = font_rows[*s - 32];
        for (r = 0; r < 5; r++)
            for (col = 0; col < 3; col++)
                if (g[r] & (4 >> col)) {
                    if (scale == 1)
                        plot(x + col, y + r, c);
                    else if (scale == 2)
                        rect_fast(x + col + col, y + r + r, 2, 2, c);
                    else if (scale == 4)
                        rect_fast(x + col * 4, y + r * 4, 4, 4, c);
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
/* sprites originais 8x8 (wb=2): pares mascara/dado 2bpp */
static const unsigned char spr_player[] = { 0x30,0x10,0x0C,0x04,0x3F,0x15,0xFC,0x54,0x3F,0x19,0xFC,0x64,0x3F,0x15,0xFC,0x54,0x0F,0x05,0xF0,0x50,0x3F,0x1F,0xFC,0xF4,0x3F,0x1D,0xFC,0x74,0x0C,0x04,0x30,0x10 }; /* 8x8 wb=2 */
static const unsigned char spr_monster[] = { 0x30,0x30,0x0C,0x0C,0x3F,0x3F,0xFC,0xFC,0x3F,0x37,0xFC,0xDC,0x3F,0x3F,0xFC,0xFC,0x3F,0x3D,0xFC,0x7C,0x3F,0x3F,0xFC,0xFC,0x33,0x33,0xCC,0xCC,0xC3,0xC3,0xC3,0xC3 }; /* 8x8 wb=2 */
static const unsigned char spr_knife[] = { 0x00,0x00,0x0F,0x05,0x00,0x00,0x3F,0x15,0x00,0x00,0xF0,0x50,0x03,0x01,0xC0,0x40,0x0F,0x0F,0x00,0x00,0x3C,0x3C,0x00,0x00,0xF0,0xF0,0x00,0x00,0xC0,0xC0,0x00,0x00 }; /* 8x8 wb=2 */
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
 * Canal A: efeitos. Ruido no canal C: impactos.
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

/* efeitos originais: 1 pegar faca 2 arremessar 3 monstro morre
 * 4 dano 5 saida abre 6 fase nova 7 vitoria 8 faca na parede */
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
    } else if (sfx_kind == 1) {                 /* pegar faca: sobe */
        ay_tone(0, 420 - sfx_frames * 18, 11);
        ay_noise(24, 5);
    } else if (sfx_kind == 2) {                 /* arremesso */
        ay_tone(0, 140 + sfx_frames * 22, 10);
        ay_noise(18, 6);
    } else if (sfx_kind == 3) {                 /* monstro morre */
        ay_noise(6, 13);
        ay_tone(0, 500, 8);
    } else if (sfx_kind == 4) {                 /* dano */
        ay_tone(0, 160 + (24 - sfx_frames) * 16, 12);
    } else if (sfx_kind == 5) {                 /* saida abre */
        ay_noise(10, 12);
        ay_tone(0, 320 - ((44 - sfx_frames) / 6) * 34, 11);
    } else if (sfx_kind == 6) {                 /* fase nova */
        ay_tone(0, 255 - ((36 - sfx_frames) / 9) * 42, 11);
    } else if (sfx_kind == 8) {                 /* faca na parede */
        ay_tone(0, 90, 9);
    } else {                                    /* vitoria */
        ay_tone(0, 255 - ((64 - sfx_frames) / 10) * 30, 11);
    }
}

/* ---------------- estado exposto (smoke test le pelo .map) ------- */
int player_x, player_y;         /* canto do sprite 8x8 */
unsigned int score;
int lives;
int phase;                      /* 1..5 */
int knives;                     /* facas de arremesso na mao */
int monsters_left;
int exit_unlocked;
int kill_count;
int pickup_count;
int throw_count;
int death_count;
int game_state;                 /* 0 titulo 1 jogando 2 fim 3 vitoria */
int facing;                     /* 0 dir 1 esq 2 cima 3 baixo */
int invuln;
int knife_x, knife_y;           /* faca no chao (pixels) */
int exit_x, exit_y;             /* porta de saida (pixels) */
int mon_x[NMON], mon_y[NMON], mon_on[NMON];
unsigned char maze_grid[GW * GH];       /* 1 = parede */

static unsigned int hi_score;
static int base_seed;
static int rng_state;
static int frame_no;
static int banner_t;            /* aviso na tela */
static int banner_kind;         /* 0 fase nova, 1 saida aberta */
static int banner_drawn;
static int knife_tx, knife_ty;
static int mon_dx[NMON], mon_dy[NMON], mon_acc[NMON];
static int proj_x[NPROJ], proj_y[NPROJ];
static int proj_dx[NPROJ], proj_dy[NPROJ], proj_on[NPROJ];
static int fire_cool;
static int expl_x, expl_y, expl_t;
static int phase_clear;
static int locked_hint_cool;

static const signed char dir_dx[4] = { 1, -1, 0, 0 };
static const signed char dir_dy[4] = { 0, 0, -1, 1 };

static int rnd(int n)
{
    rng_state = rng_state * 75 + 74;
    if (rng_state < 0)
        rng_state = -rng_state;
    return (rng_state >> 4) % n;
}

static int iabs(int v)
{
    return v < 0 ? -v : v;
}

/* save-under: slots 0 heroi, 1..6 monstros, 7..8 facas voando,
 * 9 explosao */
#define NSAVE 10
static unsigned char buf_ent[7][24];
static unsigned char buf_proj[NPROJ][24]; /* 7x7, wb<=3 */
static unsigned char buf_expl[80];
static unsigned char *save_buf[NSAVE];
static unsigned char save_bx[NSAVE], save_wb[NSAVE];
static unsigned char save_y[NSAVE], save_h[NSAVE], save_on[NSAVE];

/* copia wb bytes por linha, h linhas, com passos de origem/destino
 * (LDIR em assembly: o memcpy do sccz80 por linha e lento demais
 * para o save-under das entidades) */
static void copy_rows(unsigned char *dst, const unsigned char *src,
                      int wb, int h, int src_stride, int dst_stride);
#asm
_copy_rows:
    push ix
    ld ix,0
    add ix,sp
    ld a,(ix+4)         ; dst_stride (avanco total por linha)
    ld (cr_ds),a
    ld a,(ix+6)         ; src_stride
    ld (cr_ss),a
    ld a,(ix+8)         ; h
    ld (cr_h),a
    ld a,(ix+10)        ; wb
    ld (cr_wb),a
    ld l,(ix+12)        ; src
    ld h,(ix+13)
    ld e,(ix+14)        ; dst
    ld d,(ix+15)
    pop ix
cr_row:
    ld a,(cr_wb)
    ld c,a
    ld b,0
    push hl
    push de
    ldir
    pop de
    pop hl
    ld a,(cr_ss)
    ld c,a
    ld b,0
    add hl,bc
    ld a,(cr_ds)
    ld c,a
    ld b,0
    ex de,hl
    add hl,bc
    ex de,hl
    ld a,(cr_h)
    dec a
    ld (cr_h),a
    jr nz,cr_row
    ret
cr_wb: db 0
cr_h: db 0
cr_ss: db 0
cr_ds: db 0
#endasm

static void save_under(int slot, int x, int y, int w, int h)
{
    int bx = x >> 2;
    int bx2 = (x + w - 1) >> 2;
    int r;
    unsigned char *dst = save_buf[slot];
    const unsigned char *src;
    if (bx < 0) bx = 0;
    if (bx2 > 31) bx2 = 31;
    if (y < 0) { h += y; y = 0; }
    if (y + h > 192) h = 192 - y;
    if (h <= 0 || bx2 < bx) {
        save_on[slot] = 0;
        return;
    }
    save_bx[slot] = (unsigned char)bx;
    save_wb[slot] = (unsigned char)(bx2 - bx + 1);
    save_y[slot] = (unsigned char)y;
    save_h[slot] = (unsigned char)h;
    save_on[slot] = 1;
    src = (const unsigned char *)(0x8000 + y * 32 + bx);
    copy_rows(dst, src, save_wb[slot], h, 32, save_wb[slot]);
    (void)r;
}

static void restore_under(int slot)
{
    int r;
    unsigned char *dst;
    const unsigned char *src = save_buf[slot];
    if (!save_on[slot])
        return;
    save_on[slot] = 0;
    dst = (unsigned char *)(0x8000 + save_y[slot] * 32 + save_bx[slot]);
    copy_rows(dst, src, save_wb[slot], save_h[slot],
              save_wb[slot], 32);
    (void)r;
}

static void mirror_score(void)
{
    *(volatile unsigned char *)0x0123 =
        (unsigned char)(score / 10 > 255 ? 255 : score / 10);
    *(volatile unsigned char *)0x0124 =
        (unsigned char)(hi_score / 10 > 255 ? 255 : hi_score / 10);
}

/* ---------------- labirinto (gerado, original) ------------------- */

static int tile_wall(int tx, int ty)
{
    if (tx < 0 || tx >= GW || ty < 0 || ty >= GH)
        return 1;
    return maze_grid[ty * GW + tx] != 0;
}

/* caixa 6x6 dentro do sprite 8x8 bate em parede? */
static int box_hits_wall(int x, int y)
{
    int x1 = x + 1, y1 = y + 1, x2 = x + 6, y2 = y + 6;
    if (tile_wall((x1 - OX) >> 3, (y1 - OY) >> 3)) return 1;
    if (tile_wall((x2 - OX) >> 3, (y1 - OY) >> 3)) return 1;
    if (tile_wall((x1 - OX) >> 3, (y2 - OY) >> 3)) return 1;
    if (tile_wall((x2 - OX) >> 3, (y2 - OY) >> 3)) return 1;
    return 0;
}

static void gen_maze(void)
{
    /* salas nas casas impares (7x10), escavadas por pilha;
     * depois alguns atalhos sao abertos para dar voltas */
    static unsigned char stack_tx[80], stack_ty[80];
    int i, sp, tx, ty, knocked, attempts;
    rng_state = base_seed + phase * 7919;
    if (rng_state < 0)
        rng_state = -rng_state;
    for (i = 0; i < GW * GH; i++)
        maze_grid[i] = 1;
    tx = 1; ty = 1;
    maze_grid[ty * GW + tx] = 0;
    sp = 0;
    for (;;) {
        int opts[4], nopts = 0, d, nx, ny;
        for (d = 0; d < 4; d++) {
            nx = tx + dir_dx[d] * 2;
            ny = ty + dir_dy[d] * 2;
            if (nx >= 1 && nx < GW - 1 && ny >= 1 && ny < GH - 1 &&
                maze_grid[ny * GW + nx])
                opts[nopts++] = d;
        }
        if (nopts == 0) {
            if (sp == 0)
                break;
            sp--;
            tx = stack_tx[sp];
            ty = stack_ty[sp];
            continue;
        }
        d = opts[rnd(nopts)];
        maze_grid[(ty + dir_dy[d]) * GW + tx + dir_dx[d]] = 0;
        tx += dir_dx[d] * 2;
        ty += dir_dy[d] * 2;
        maze_grid[ty * GW + tx] = 0;
        stack_tx[sp] = (unsigned char)tx;
        stack_ty[sp] = (unsigned char)ty;
        sp++;
    }
    knocked = 0;
    attempts = 0;
    while (knocked < 7 && attempts < 60) {
        int horiz;
        attempts++;
        tx = 1 + rnd(GW - 2);
        ty = 1 + rnd(GH - 2);
        if (!maze_grid[ty * GW + tx])
            continue;
        horiz = 0;
        if (!tile_wall(tx - 1, ty) && !tile_wall(tx + 1, ty))
            horiz = 1;
        if (horiz || (!tile_wall(tx, ty - 1) && !tile_wall(tx, ty + 1))) {
            maze_grid[ty * GW + tx] = 0;
            knocked++;
        }
    }
}

static int place_tx, place_ty;

/* sorteia uma sala longe de (ax,ay) e fora da saida */
static void place_far(int ax, int ay, int min_dist)
{
    int tries;
    place_tx = 13;
    place_ty = 1;
    for (tries = 0; tries < 80; tries++) {
        int tx = 1 + rnd(7) * 2;
        int ty = 1 + rnd(10) * 2;
        if (tx == EXIT_TX && ty == EXIT_TY)
            continue;
        if (iabs(tx - ax) + iabs(ty - ay) < min_dist)
            continue;
        place_tx = tx;
        place_ty = ty;
        return;
    }
}

static void place_knife(void)
{
    place_far((player_x + 4 - OX) >> 3, (player_y + 4 - OY) >> 3, 6);
    knife_tx = place_tx;
    knife_ty = place_ty;
    knife_x = OX + knife_tx * 8;
    knife_y = OY + knife_ty * 8;
}

/* ---------------- cena (desenhada uma vez por fase) ------------- */

static void draw_tile(int tx, int ty)
{
    int x = OX + tx * 8;
    int y = OY + ty * 8;
    if (tile_wall(tx, ty)) {
        rect_fast(x, y, 8, 8, COL_BLUE);
        rect_fast(x, y, 8, 1, COL_YELLOW);
        plot(x + ((tx + ty) & 1 ? 2 : 5), y + 4, COL_GREEN);
        return;
    }
    rect_fast(x, y, 8, 8, COL_GREEN);
    if (tx == EXIT_TX && ty == EXIT_TY) {
        /* porta: vermelha trancada, miolo amarelo quando aberta */
        rect_fast(x, y, 8, 8, COL_RED);
        rect_fast(x + 1, y + 1, 6, 7, exit_unlocked ? COL_YELLOW : COL_BLUE);
        if (!exit_unlocked) {
            rect_fast(x + 2, y + 1, 1, 7, COL_YELLOW);
            rect_fast(x + 5, y + 1, 1, 7, COL_YELLOW);
            rect_fast(x + 3, y + 3, 2, 2, COL_RED);
        } else {
            rect_fast(x + 3, y + 3, 2, 5, COL_GREEN);
        }
    } else if (tx == knife_tx && ty == knife_ty) {
        blit_sprite(x, y, 2, 8, spr_knife, 0);
    }
}

static int hud_score, hud_lives, hud_phase, hud_knives, hud_mon, hud_exit;

static void draw_hud(int force)
{
    if (force) {
        rect_fast(0, 0, 128, HUD_H, COL_BLUE);
        rect_fast(0, HUD_H - 1, 128, 1, COL_GREEN);
        draw_text(2, 2, "PONTOS", COL_GREEN, 1);
        draw_text(56, 2, "FASE", COL_GREEN, 1);
        draw_text(84, 2, "VIDAS", COL_GREEN, 1);
        draw_text(2, 8, "FACAS", COL_GREEN, 1);
        draw_text(36, 8, "MONSTROS", COL_GREEN, 1);
        draw_text(82, 8, "SAIDA", COL_GREEN, 1);
        hud_score = hud_lives = hud_phase = -1;
        hud_knives = hud_mon = hud_exit = -1;
    }
    if ((int)score != hud_score) {
        hud_score = (int)score;
        rect_fast(28, 2, 20, 5, COL_BLUE);
        draw_num(28, 2, score, 5, COL_YELLOW);
        mirror_score();
    }
    if (phase != hud_phase) {
        hud_phase = phase;
        rect_fast(74, 2, 4, 5, COL_BLUE);
        draw_num(74, 2, (unsigned int)phase, 1, COL_YELLOW);
    }
    if (lives != hud_lives) {
        hud_lives = lives;
        rect_fast(106, 2, 4, 5, COL_BLUE);
        draw_num(106, 2, (unsigned int)(lives < 0 ? 0 : lives), 1,
                 COL_YELLOW);
    }
    if (knives != hud_knives) {
        hud_knives = knives;
        rect_fast(24, 8, 4, 5, COL_BLUE);
        draw_num(24, 8, (unsigned int)knives, 1, COL_YELLOW);
    }
    if (monsters_left != hud_mon) {
        hud_mon = monsters_left;
        rect_fast(70, 8, 4, 5, COL_BLUE);
        draw_num(70, 8, (unsigned int)monsters_left, 1, COL_RED);
    }
    if (exit_unlocked != hud_exit) {
        hud_exit = exit_unlocked;
        rect_fast(104, 8, 12, 5, COL_BLUE);
        draw_text(104, 8, exit_unlocked ? "OK" : "--",
                  exit_unlocked ? COL_YELLOW : COL_RED, 1);
    }
}

/* grade do labirinto por escrita direta na VRAM, com ponteiro
 * incremental (315 chamadas de rect_fast/plot e multiplicacoes
 * do sccz80 levariam segundos) */
static void draw_maze(void)
{
    unsigned char *row_p = (unsigned char *)(0x8000 + OY * 32 + (OX >> 2));
    int tx, ty;
    for (ty = 0; ty < GH; ty++) {
        unsigned char *p = row_p;
        for (tx = 0; tx < GW; tx++) {
            if (tile_wall(tx, ty)) {
                p[0] = p[1] = 0x55;             /* topo amarelo */
                p[32] = p[33] = 0xAA;           /* corpo azul */
                p[64] = p[65] = 0xAA;
                p[96] = p[97] = 0xAA;
                p[128] = p[129] = 0xAA;
                p[160] = p[161] = 0xAA;
                p[192] = p[193] = 0xAA;
                p[224] = p[225] = 0xAA;
                p[128 + ((tx + ty) & 1)] = 0x8A; /* junta do tijolo */
            } else {
                p[0] = p[1] = 0x00;             /* chao verde */
                p[32] = p[33] = 0x00;
                p[64] = p[65] = 0x00;
                p[96] = p[97] = 0x00;
                p[128] = p[129] = 0x00;
                p[160] = p[161] = 0x00;
                p[192] = p[193] = 0x00;
                p[224] = p[225] = 0x00;
                if (((tx + ty) & 1) == 0)
                    p[128] = 0x08;              /* pontinho no chao */
            }
            p += 2;
        }
        row_p += 256;
    }
    draw_tile(EXIT_TX, EXIT_TY);
    draw_tile(knife_tx, knife_ty);
}

static void draw_scene(void)
{
    int i;
    rect_fast(0, HUD_H, 128, 192 - HUD_H, COL_BLUE);
    draw_maze();
    draw_hud(1);
    draw_hud(0);
    for (i = 0; i < NSAVE; i++)
        save_on[i] = 0;
}

/* ---------------- entidades: apagar / desenhar ------------------ */

static void erase_entities(void)
{
    int i;
    restore_under(9);
    for (i = NPROJ - 1; i >= 0; i--)
        restore_under(7 + i);
    for (i = NMON - 1; i >= 0; i--)
        restore_under(1 + i);
    restore_under(0);
}

static void draw_entities(void)
{
    int i;
    if (game_state != 1 || invuln <= 0 || (frame_no & 2) == 0) {
        save_under(0, player_x, player_y, 8, 8);
        blit_sprite(player_x, player_y, 2, 8, spr_player,
                    facing == 1);
    }
    for (i = 0; i < NMON; i++) {
        if (!mon_on[i])
            continue;
        save_under(1 + i, mon_x[i], mon_y[i], 8, 8);
        blit_sprite(mon_x[i], mon_y[i], 2, 8, spr_monster,
                    mon_dx[i] < 0);
    }
    for (i = 0; i < NPROJ; i++) {
        if (!proj_on[i])
            continue;
        save_under(7 + i, proj_x[i] - 3, proj_y[i] - 3, 7, 7);
        if (proj_dx[i] != 0) {
            rect_fast(proj_x[i] - 3, proj_y[i], 6, 2, COL_YELLOW);
            rect_fast(proj_dx[i] > 0 ? proj_x[i] - 3 : proj_x[i] + 1,
                      proj_y[i], 2, 2, COL_RED);
        } else {
            rect_fast(proj_x[i], proj_y[i] - 3, 2, 6, COL_YELLOW);
            rect_fast(proj_x[i],
                      proj_dy[i] > 0 ? proj_y[i] - 3 : proj_y[i] + 1,
                      2, 2, COL_RED);
        }
    }
    if (expl_t > 0) {
        int r = expl_t > 6 ? 6 : expl_t;
        save_under(9, expl_x - 6, expl_y - 6, 13, 13);
        rect_fast(expl_x - r, expl_y - 1, r * 2, 3, COL_RED);
        rect_fast(expl_x - 1, expl_y - r, 3, r * 2, COL_YELLOW);
    }
    if (banner_t > 0 && !banner_drawn) {
        banner_drawn = 1;
        rect_fast(24, 84, 80, 18, COL_RED);
        rect_fast(26, 86, 76, 14, COL_BLUE);
        if (banner_kind == 1) {
            draw_text_c(91, "SAIDA ABERTA!", COL_YELLOW, 1);
        } else {
            draw_text(48, 91, "FASE", COL_YELLOW, 1);
            draw_num(66, 91, (unsigned int)phase, 1, COL_RED);
        }
    }
}

/* ---------------- regras ---------------------------------------- */

static void setup_phase(void)
{
    int i, count;
    gen_maze();
    player_x = OX + 8;
    player_y = OY + 8;
    facing = 0;
    invuln = 0;
    exit_unlocked = 0;
    exit_x = OX + EXIT_TX * 8;
    exit_y = OY + EXIT_TY * 8;
    place_knife();
    count = 2 + phase;
    if (count > NMON)
        count = NMON;
    monsters_left = count;
    for (i = 0; i < NMON; i++) {
        mon_on[i] = i < count;
        mon_dx[i] = 0;
        mon_dy[i] = 0;
        mon_acc[i] = 0;
        if (mon_on[i]) {
            place_far(1, 1, 7);
            mon_x[i] = OX + place_tx * 8;
            mon_y[i] = OY + place_ty * 8;
        }
    }
    for (i = 0; i < NPROJ; i++)
        proj_on[i] = 0;
    expl_t = 0;
    banner_drawn = 0;
    phase_clear = 0;
    fire_cool = 0;
    locked_hint_cool = 0;
    draw_scene();
}

static void throw_knife(void)
{
    int i;
    if (knives <= 0 || fire_cool > 0)
        return;
    for (i = 0; i < NPROJ; i++) {
        if (!proj_on[i]) {
            proj_on[i] = 1;
            proj_dx[i] = dir_dx[facing];
            proj_dy[i] = dir_dy[facing];
            proj_x[i] = player_x + 4 + proj_dx[i] * 5;
            proj_y[i] = player_y + 4 + proj_dy[i] * 5;
            knives--;
            throw_count++;
            fire_cool = 10;
            sfx_start(2);
            return;
        }
    }
}

static void kill_monster(int i)
{
    mon_on[i] = 0;
    monsters_left--;
    kill_count++;
    score += 100;
    expl_x = mon_x[i] + 4;
    expl_y = mon_y[i] + 4;
    expl_t = 10;
    if (monsters_left <= 0) {
        monsters_left = 0;
        exit_unlocked = 1;
        draw_tile(EXIT_TX, EXIT_TY);
        banner_kind = 1;
        banner_t = 60;
        banner_drawn = 0;
        sfx_start(5);
    } else {
        sfx_start(3);
    }
}

static void update_projectiles(void)
{
    int i, s, m;
    for (i = 0; i < NPROJ; i++) {
        if (!proj_on[i])
            continue;
        for (s = 0; s < 3 && proj_on[i]; s++) {
            proj_x[i] += proj_dx[i];
            proj_y[i] += proj_dy[i];
            if (tile_wall((proj_x[i] - OX) >> 3,
                          (proj_y[i] - OY) >> 3)) {
                proj_on[i] = 0;
                sfx_start(8);
                break;
            }
            for (m = 0; m < NMON; m++) {
                if (!mon_on[m])
                    continue;
                if (proj_x[i] >= mon_x[m] && proj_x[i] < mon_x[m] + 8 &&
                    proj_y[i] >= mon_y[m] && proj_y[i] < mon_y[m] + 8) {
                    proj_on[i] = 0;
                    kill_monster(m);
                    break;
                }
            }
        }
    }
}

static void monster_choose(int i)
{
    int tx = (mon_x[i] - OX) >> 3;
    int ty = (mon_y[i] - OY) >> 3;
    int ptx = (player_x + 4 - OX) >> 3;
    int pty = (player_y + 4 - OY) >> 3;
    int d, best = -1, best_cost = 999, any = 0;
    for (d = 0; d < 4; d++) {
        int nx = tx + dir_dx[d];
        int ny = ty + dir_dy[d];
        int cost;
        if (tile_wall(nx, ny))
            continue;
        any = 1;
        if (dir_dx[d] == -mon_dx[i] && dir_dy[d] == -mon_dy[i] &&
            (mon_dx[i] != 0 || mon_dy[i] != 0))
            continue;               /* nao volta, se houver saida */
        cost = iabs(nx - ptx) + iabs(ny - pty) + rnd(3);
        if (cost < best_cost) {
            best_cost = cost;
            best = d;
        }
    }
    if (best < 0 && any) {          /* beco: volta */
        mon_dx[i] = -mon_dx[i];
        mon_dy[i] = -mon_dy[i];
        return;
    }
    if (best >= 0) {
        mon_dx[i] = dir_dx[best];
        mon_dy[i] = dir_dy[best];
    }
}

static void update_monsters(void)
{
    int i;
    int speed_num = phase <= 2 ? 2 : phase <= 4 ? 3 : 4;
    for (i = 0; i < NMON; i++) {
        if (!mon_on[i])
            continue;
        mon_acc[i] += speed_num;
        while (mon_acc[i] >= 4) {
            int nx, ny;
            mon_acc[i] -= 4;
            if (((mon_x[i] - OX) & 7) == 0 &&
                ((mon_y[i] - OY) & 7) == 0)
                monster_choose(i);
            nx = mon_x[i] + mon_dx[i];
            ny = mon_y[i] + mon_dy[i];
            if (box_hits_wall(nx, ny)) {
                mon_dx[i] = -mon_dx[i];
                mon_dy[i] = -mon_dy[i];
            } else {
                mon_x[i] = nx;
                mon_y[i] = ny;
            }
        }
    }
}

static void player_die(void)
{
    lives--;
    death_count++;
    expl_x = player_x + 4;
    expl_y = player_y + 4;
    expl_t = 12;
    sfx_start(4);
    if (lives > 0) {
        player_x = OX + 8;
        player_y = OY + 8;
        facing = 0;
        invuln = 90;
    }
}

static void update_player(int input, int fire_edge)
{
    int nx = player_x, ny = player_y;
    int ptx, pty, i;
    if (input & MOVE_LEFT) {
        facing = 1;
        nx--;
    } else if (input & MOVE_RIGHT) {
        facing = 0;
        nx++;
    }
    if (input & MOVE_UP) {
        facing = 2;
        ny--;
    } else if (input & MOVE_DOWN) {
        facing = 3;
        ny++;
    }
    if (nx != player_x && !box_hits_wall(nx, player_y))
        player_x = nx;
    if (ny != player_y && !box_hits_wall(player_x, ny))
        player_y = ny;
    if (fire_edge)
        throw_knife();
    ptx = (player_x + 4 - OX) >> 3;
    pty = (player_y + 4 - OY) >> 3;
    if (ptx == knife_tx && pty == knife_ty) {
        int old_tx = knife_tx, old_ty = knife_ty;
        knives += 3;
        if (knives > 5)
            knives = 5;
        score += 10;
        pickup_count++;
        sfx_start(1);
        place_knife();
        draw_tile(old_tx, old_ty);
        draw_tile(knife_tx, knife_ty);
    }
    if (ptx == EXIT_TX && pty == EXIT_TY) {
        if (exit_unlocked) {
            phase_clear = 1;
        } else if (locked_hint_cool <= 0) {
            locked_hint_cool = 90;
            sfx_start(8);
        }
    }
    if (invuln <= 0) {
        for (i = 0; i < NMON; i++) {
            if (!mon_on[i])
                continue;
            if (iabs(mon_x[i] - player_x) < 6 &&
                iabs(mon_y[i] - player_y) < 6) {
                player_die();
                break;
            }
        }
    }
}

/* joga uma partida; devolve 1 = venceu as 5 fases, 0 = sem vidas */
static int play_game(void)
{
    int prev_input = 0xFFFF;
    unsigned int last_ticks = ticks;

    score = 0;
    lives = 3;
    phase = 1;
    knives = 0;
    kill_count = pickup_count = throw_count = death_count = 0;
    base_seed = 977 + (int)(ticks & 0x3FF);
    banner_kind = 0;
    banner_t = 55;
    game_state = 1;
    setup_phase();

    while (lives > 0) {
        int input, dt, step;
        unsigned int now = ticks;
        dt = (int)((now - last_ticks) / 12U);
        last_ticks = now;
        if (dt < 1) dt = 1;
        if (dt > 3) dt = 3;
        frame_no++;
        input = read_input();
        erase_entities();
        for (step = 0; step < dt; step++) {
            int fire_edge = step == 0 &&
                ((input & MOVE_FIRE) && !(prev_input & MOVE_FIRE));
            update_player(input, fire_edge);
            update_projectiles();
            update_monsters();
            if (expl_t > 0)
                expl_t--;
            if (invuln > 0)
                invuln--;
            if (fire_cool > 0)
                fire_cool--;
            if (locked_hint_cool > 0)
                locked_hint_cool--;
            if (banner_t > 0) {
                banner_t--;
                if (banner_t == 0) {
                    banner_drawn = 0;
                    draw_maze();
                }
            }
            if (phase_clear) {
                score += (unsigned int)(250 * phase);
                if (phase >= LAST_PHASE) {
                    draw_entities();
                    draw_hud(0);
                    sfx_start(7);
                    {
                        int i;
                        for (i = 0; i < 64; i++) {
                            sfx_tick(1);
                            frame_wait();
                            frame_no++;
                        }
                    }
                    sound_off();
                    game_state = 3;
                    return 1;
                }
                phase++;
                if (lives < 5)
                    lives++;
                banner_kind = 0;
                banner_t = 55;
                sfx_start(6);
                setup_phase();
                break;
            }
            if (lives <= 0)
                break;
        }
        prev_input = input;
        draw_entities();
        draw_hud(0);
        sfx_tick(dt);
        frame_wait();
    }
    game_state = 2;
    {
        int i;
        for (i = 0; i < 36; i++) {
            sfx_tick(1);
            frame_wait();
            frame_no++;
        }
    }
    sound_off();
    return 0;
}

/* ---------------- titulo e fim de jogo -------------------------- */

static void draw_title(void)
{
    phase = 1;
    score = 0;
    lives = 3;
    knives = 0;
    base_seed = 4242;
    banner_t = 0;
    setup_phase();
    rect_fast(14, 54, 100, 62, COL_RED);
    rect_fast(16, 56, 96, 58, COL_BLUE);
    /* MAZY com M largo desenhado a mao (o M 3x5 lia "HAZY") */
    {
        static const unsigned char m_rect[5][4] = {
            {0, 0, 3, 15}, {12, 0, 3, 15}, {3, 3, 3, 3},
            {6, 6, 3, 3}, {9, 3, 3, 3}
        };
        int i;
        for (i = 0; i < 5; i++) {
            rect_fast(38 + m_rect[i][0], 66 + m_rect[i][1],
                      m_rect[i][2], m_rect[i][3], COL_RED);
            rect_fast(38 + m_rect[i][0], 64 + m_rect[i][1],
                      m_rect[i][2], m_rect[i][3], COL_YELLOW);
        }
    }
    draw_text(56, 66, "AZY", COL_RED, 3);
    draw_text(56, 64, "AZY", COL_YELLOW, 3);
    draw_text_c(86, "O LABIRINTO", COL_GREEN, 1);
    draw_text_c(95, "PEGUE A FACA", COL_YELLOW, 1);
    rect_fast(0, 174, 128, 18, COL_BLUE);
    if (hi_score > 0) {
        draw_text(34, 176, "RECORDE", COL_GREEN, 1);
        draw_num(62, 176, hi_score, 5, COL_YELLOW);
    } else {
        draw_text_c(176, "MATE OS MONSTROS E SAIA", COL_YELLOW, 1);
    }
    draw_text_c(184, "DR MARCELO COELHO SILVA", COL_GREEN, 1);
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
            rect_fast(18, 104, 92, 7, COL_BLUE);
            if ((frame_no >> 4) & 1)
                draw_text_c(105, "M TECLADO FOGO JOY",
                            COL_YELLOW, 1);
        }
    }
}

static void game_over_screen(int won)
{
    int input, prev = 0xFFFF;
    rect_fast(14, 62, 100, 84, COL_GREEN);
    rect_fast(16, 64, 96, 80, COL_BLUE);
    if (won) {
        draw_text_c(74, "VITORIA!", COL_RED, 2);
        draw_text_c(72, "VITORIA!", COL_YELLOW, 2);
    } else {
        draw_text_c(74, "FIM DE JOGO", COL_RED, 2);
        draw_text_c(72, "FIM DE JOGO", COL_YELLOW, 2);
    }
    draw_text(30, 96, "PONTOS", COL_GREEN, 1);
    draw_num(58, 96, score, 5, COL_YELLOW);
    draw_text(30, 106, "FASE", COL_GREEN, 1);
    draw_num(58, 106, (unsigned int)phase, 1, COL_YELLOW);
    draw_text(30, 116, "RECORDE", COL_GREEN, 1);
    draw_num(62, 116, hi_score, 5, COL_YELLOW);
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
    int won, i;
    hi_score = 0;
    rng_state = 12345;
    for (i = 0; i < 7; i++)
        save_buf[i] = buf_ent[i];
    for (i = 0; i < NPROJ; i++)
        save_buf[7 + i] = buf_proj[i];
    save_buf[9] = buf_expl;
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
